#!/usr/bin/env python3
"""mfbia-core: owns the UART to the STM32, calibration, formulas and the
SQLite database; serves JSON to the LVGL UI on 127.0.0.1:8080.

    python3 mfbia_core.py [--fake] [--db mfbia.db] [--listen 127.0.0.1:8080]

Endpoints (JSON in, JSON out; errors are {"ok": false, "error": "..."}):
    GET  /status            connection, firmware, calibration state
    POST /connect           {port, baud} open the serial port and PING it
    POST /contact           quick reading at each enabled frequency
    POST /scan              {name, male, age, height_cm, weight_kg, placement: finger|wrist_ankle|hand} start a sweep
    GET  /scan              progress, live wave, then the result or error
    POST /scan/cancel       STOP the sweep
    POST /calibrate         measure the 1 kohm reference
    POST /calibrate/apply   store the correction from the last failed check
    GET  /records?name=     saved measurements, oldest first
    POST /records           save the last finished scan
    GET  /export?name=      write a CSV, returns its path
    GET  /settings, POST /settings
"""

import argparse
import contextlib
import csv
import json
import math
import os
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

import bia
import db as dbmod
from stm32 import Aborted, DeviceError, Stm32

TOL_PCT, TOL_DEG = 1.0, 0.5
SCAN_BLOCKS = 64


class Busy(Exception):
    pass


class Core:
    def __init__(self, database, fake, export_dir):
        self.db = database
        self.fake = fake
        self.export_dir = export_dir
        self.dev = None
        self.info = None
        self.uart = threading.Lock()  # one device operation at a time
        self.scan = {"state": "idle"}
        self.scan_lock = threading.Lock()
        self.last_result = None  # (record dict, raw points) of the last finished scan
        self.last_saved = False
        self.last_cal = None

    # ---- helpers ----
    def freqs(self):
        on = self.db.settings()["freq_on"]
        on[1] = True  # the formulas need 50 kHz
        return [f for f, en in zip(bia.FREQS, on) if en]

    def k(self, f):
        re, im = self.db.settings()["k"][bia.FREQS.index(f)]
        return complex(re, im)

    def device(self):
        if self.dev is None:
            s = self.db.settings()
            self.connect(s["port"], s["baud"])
        return self.dev

    def drop_device(self):
        if self.dev:
            self.dev.close()
        self.dev = None

    def acquire(self):
        if not self.uart.acquire(timeout=0.2):
            raise Busy("A measurement is running")

    @contextlib.contextmanager
    def locked(self):
        self.acquire()
        try:
            yield
        finally:
            self.uart.release()

    # ---- connection ----
    def connect(self, port, baud):
        self.drop_device()
        if self.fake:
            import fake

            if not hasattr(self, "fake_dev"):
                self.fake_dev = fake.FakeStm32()
            dev = Stm32(self.fake_dev)
        else:
            dev = Stm32.open(port, baud)
        try:
            dev.ping()
            self.info = dev.info()
        except DeviceError:
            dev.close()
            raise
        self.dev = dev
        return self.info

    def status(self):
        s = self.db.settings()
        return {"ok": True, "connected": self.dev is not None, "fw": self.info.fw if self.info else "",
                "fake": self.fake, "port": s["port"], "cal_ok": s["cal_ok"], "cal_time": s["cal_time"]}

    # ---- contact ----
    def contact(self):
        with self.locked():
            dev = self.device()
            pts = []
            for f in bia.FREQS:
                if f not in self.freqs():
                    pts.append(bia.point_dict(f, 0j, "none"))
                    continue
                _, v1, v2, clip = dev.contact(f)
                z = bia.impedance(complex(v1, 0), complex(v2, 0), self.info, abs(self.k(f)))
                pts.append(bia.point_dict(f, z, bia.status_of(z, clip)))
        return {"ok": True, "points": pts}

    # ---- scan ----
    def start_scan(self, subj):
        for key in ("name", "male", "age", "height_cm", "weight_kg"):
            if key not in subj:
                raise ValueError(f"missing {key}")
        if subj.setdefault("placement", "finger") not in bia.PLACEMENTS:
            raise ValueError("placement must be one of " + ", ".join(bia.PLACEMENTS))
        with self.scan_lock:
            if self.scan["state"] == "running":
                raise Busy("A scan is already running")
            self.acquire()  # released by the worker when it ends
            freqs = self.freqs()
            self.scan = {"state": "running", "n": len(freqs), "ndone": 0, "cur": bia.FREQS.index(freqs[0]),
                         "wave": [], "wave_freq": -1, "error": "", "record": None}
        threading.Thread(target=self._scan_worker, args=(subj, freqs), daemon=True).start()

    def _scan_worker(self, subj, freqs):
        raw, pts = {}, {}
        try:
            dev = self.device()

            def on_point(i, p):
                z = bia.impedance(p.v1, p.v2, self.info, self.k(freqs[i]))
                st = bia.status_of(z, p.clip)
                raw[freqs[i]], pts[freqs[i]] = p, bia.point_dict(freqs[i], z, st)
                peak = max((abs(x) for x in p.wave), default=0) or 1
                with self.scan_lock:
                    self.scan.update(ndone=i + 1, wave=[round(x / peak, 3) for x in p.wave],
                                     wave_freq=bia.FREQS.index(freqs[i]))
                    if i + 1 < len(freqs):
                        self.scan["cur"] = bia.FREQS.index(freqs[i + 1])
                if st != "ok":
                    dev.stop()
                    raise DeviceError("Signal clipped" if st == "clip" else
                                      f"Electrode contact lost (|Z| {pts[freqs[i]]['z']:.0f} ohm)")

            dev.sweep(freqs, SCAN_BLOCKS, on_point)
            p50 = pts[50000]
            rec = {"id": 0, "time": int(time.time()), "name": subj["name"], "male": bool(subj["male"]),
                   "age": int(subj["age"]), "height_cm": float(subj["height_cm"]),
                   "weight_kg": float(subj["weight_kg"])}
            rec.update(bia.composition(rec["male"], rec["age"], rec["height_cm"], rec["weight_kg"],
                                       p50["r"], p50["xc"], subj["placement"],
                                       self.db.settings()["finger_scale"]))
            rec["points"] = [pts.get(f, bia.point_dict(f, 0j, "none")) for f in bia.FREQS]
            self.last_result, self.last_saved = (rec, raw), False
            final = {"state": "done", "record": rec}
        except Aborted:
            final = {"state": "cancelled"}
        except DeviceError as e:
            if str(e).startswith("No response"):
                self.drop_device()
            final = {"state": "error", "error": str(e)}
        except Exception as e:  # keep the UI informed instead of hanging in "running"
            final = {"state": "error", "error": f"Internal error: {e}"}
        finally:
            self.uart.release()
        with self.scan_lock:
            self.scan.update(final, cur=-1)

    def scan_state(self):
        with self.scan_lock:
            return dict(self.scan, ok=True)

    def cancel_scan(self):
        with self.scan_lock:
            running = self.scan["state"] == "running"
        if running and self.dev:
            self.dev.stop()
        return {"ok": True}

    # ---- calibration ----
    def calibrate(self):
        with self.locked():
            dev = self.device()
            freqs = self.freqs()
            if self.fake:
                self.fake_dev.load = "ref"
            try:
                points = dev.sweep(freqs, SCAN_BLOCKS)
            finally:
                if self.fake:
                    self.fake_dev.load = "body"
        ref = self.db.settings()["ref_ohm"]
        out, cal_points, all_pass = [], [], True
        for f in bia.FREQS:
            if f not in freqs:
                out.append(dict(bia.point_dict(f, 0j, "none"), err_pct=0, err_deg=0, **{"pass": True}))
                continue
            p = points[freqs.index(f)]
            z = bia.impedance(p.v1, p.v2, self.info, self.k(f))
            err_pct = (abs(z) - ref) / ref * 100
            err_deg = math.degrees(math.atan2(z.imag, z.real))
            ok = abs(err_pct) <= TOL_PCT and abs(err_deg) <= TOL_DEG and not p.clip
            all_pass &= ok
            d = dict(bia.point_dict(f, z, bia.status_of(z, p.clip)), err_pct=round(err_pct, 3),
                     err_deg=round(err_deg, 3), **{"pass": ok})
            out.append(d)
            cal_points.append(dict(d, k=self.k(f), ref_ohm=ref))
        self.db.add_calibration(ref, all_pass, cal_points)
        self.db.set_settings(cal_ok=all_pass, cal_time=int(time.time()))
        self.last_cal = cal_points
        return {"ok": True, "passed": all_pass, "points": out}

    def apply_correction(self):
        if not self.last_cal:
            raise ValueError("Run a calibration check first")
        k = self.db.settings()["k"]
        for p in self.last_cal:
            z = complex(p["r"], p["xc"])
            if p["pass"] or abs(z) < 1:
                continue
            i = bia.FREQS.index(p["freq_hz"])
            new = complex(*k[i]) * p["ref_ohm"] / z  # z already includes the old k
            k[i] = [new.real, new.imag]
        self.db.set_settings(k=k)
        return {"ok": True, "k": k}

    # ---- records ----
    def save_last(self):
        if not self.last_result:
            raise ValueError("No finished scan to save")
        rec, raw = self.last_result
        if not self.last_saved:
            rec["id"] = self.db.add_measurement(rec, raw)
            self.last_saved = True
        return {"ok": True, "id": rec["id"]}

    def export(self, name):
        stamp = time.strftime("%Y%m%d-%H%M%S")
        safe = "".join(c if c.isalnum() else "_" for c in (name or "all"))
        path = os.path.join(self.export_dir, f"export-{safe}-{stamp}.csv")
        with open(path, "w", newline="") as fh:
            w = csv.writer(fh)
            head = ["date", "name", "sex", "age", "height_cm", "weight_kg", "placement", "body_fat_pct",
                    "ffm_kg", "fat_mass_kg", "muscle_kg", "tbw_l", "phase_deg", "bmi", "formula"]
            for f in bia.FREQS:
                head += [f"r{f // 1000}", f"xc{f // 1000}"]
            w.writerow(head)
            for r in self.db.records(name, bia.FREQS):
                row = [time.strftime("%Y-%m-%d %H:%M", time.localtime(r["time"])), r["name"],
                       "M" if r["male"] else "F", r["age"], r["height_cm"], r["weight_kg"], r["placement"],
                       r["body_fat"], r["ffm"], r["fat_mass"], r["muscle"], r["tbw"], r["phase"], r["bmi"],
                       r["formula"]]
                for p in r["points"]:
                    row += [p["r"], p["xc"]]
                w.writerow(row)
        return {"ok": True, "path": os.path.abspath(path)}

    def set_settings(self, body):
        s = {}
        if "port" in body:
            s["port"] = str(body["port"])
        if "baud" in body:
            s["baud"] = int(body["baud"])
        if "dark" in body:
            s["dark"] = bool(body["dark"])
        if "ref_ohm" in body:
            ref = float(body["ref_ohm"])
            if not 10 <= ref <= 100000:
                raise ValueError("ref_ohm must be 10..100000 ohm")
            s["ref_ohm"] = ref
        if "finger_scale" in body:
            k = float(body["finger_scale"])
            if not 0.2 <= k <= 2:
                raise ValueError("finger_scale must be 0.2..2")
            s["finger_scale"] = k
        if "freq_on" in body:
            on = [bool(x) for x in body["freq_on"]][:len(bia.FREQS)]
            if len(on) != len(bia.FREQS):
                raise ValueError("freq_on needs one flag per frequency")
            on[1] = True
            s["freq_on"] = on
        self.db.set_settings(**s)
        return dict(self.db.settings(), ok=True)


def make_handler(core):
    class Handler(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.0"

        def log_message(self, fmt, *args):
            pass  # quiet; errors still go to stderr via send()

        def send(self, obj, code=200):
            data = json.dumps(obj, ensure_ascii=False).encode()
            self.send_response(code)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)

        def body(self):
            n = int(self.headers.get("Content-Length") or 0)
            if not n:
                return {}
            return json.loads(self.rfile.read(n))

        def route(self, method):
            u = urlparse(self.path)
            q = {k: v[0] for k, v in parse_qs(u.query).items()}
            key = (method, u.path)
            try:
                if key == ("GET", "/status"):
                    return self.send(core.status())
                if key == ("POST", "/connect"):
                    b = self.body()
                    s = core.db.settings()
                    with core.locked():
                        info = core.connect(b.get("port", s["port"]), int(b.get("baud", s["baud"])))
                    return self.send({"ok": True, "fw": info.fw, "uid": info.uid})
                if key == ("POST", "/contact"):
                    return self.send(core.contact())
                if key == ("POST", "/scan"):
                    core.start_scan(self.body())
                    return self.send({"ok": True})
                if key == ("GET", "/scan"):
                    return self.send(core.scan_state())
                if key == ("POST", "/scan/cancel"):
                    return self.send(core.cancel_scan())
                if key == ("POST", "/calibrate"):
                    return self.send(core.calibrate())
                if key == ("POST", "/calibrate/apply"):
                    return self.send(core.apply_correction())
                if key == ("GET", "/records"):
                    return self.send({"ok": True, "records": core.db.records(q.get("name"), bia.FREQS)})
                if key == ("POST", "/records"):
                    return self.send(core.save_last())
                if key == ("GET", "/export"):
                    return self.send(core.export(q.get("name")))
                if key == ("GET", "/settings"):
                    return self.send(dict(core.db.settings(), ok=True))
                if key == ("POST", "/settings"):
                    return self.send(core.set_settings(self.body()))
                return self.send({"ok": False, "error": "not found"}, 404)
            except Busy as e:
                return self.send({"ok": False, "error": str(e)}, 409)
            except DeviceError as e:
                if str(e).startswith("No response"):
                    core.drop_device()
                return self.send({"ok": False, "error": str(e)})
            except (ValueError, KeyError, json.JSONDecodeError) as e:
                return self.send({"ok": False, "error": str(e)}, 400)

        def do_GET(self):
            self.route("GET")

        def do_POST(self):
            self.route("POST")

    return Handler


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--fake", action="store_true", help="simulated STM32, no serial port")
    ap.add_argument("--db", default="mfbia.db")
    ap.add_argument("--export-dir", default=".")
    ap.add_argument("--listen", default="127.0.0.1:8080")
    a = ap.parse_args()
    host, port = a.listen.rsplit(":", 1)
    core = Core(dbmod.Db(a.db), a.fake, a.export_dir)
    srv = ThreadingHTTPServer((host, int(port)), make_handler(core))
    print(f"mfbia-core on http://{a.listen}{' (fake analyzer)' if a.fake else ''}", flush=True)
    srv.serve_forever()


if __name__ == "__main__":
    main()
