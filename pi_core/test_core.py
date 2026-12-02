"""python3 -m unittest test_core  (runs against the fake analyzer, no hardware)"""

import json
import os
import tempfile
import threading
import time
import unittest
import urllib.error
import urllib.request
from http.server import ThreadingHTTPServer

import bia
import db as dbmod
import mfbia_core
import proto


class Composition(unittest.TestCase):
    def test_janssen_muscle(self):
        c = bia.composition(True, 22, 170, 65, 500, -45)
        # 0.401*170^2/500 + 3.825 - 0.071*22 + 5.102
        self.assertAlmostEqual(c["muscle"], 30.55, places=1)
        self.assertLess(c["muscle"], c["ffm"])

    def test_finger_scale_maps_to_wrist_ankle(self):
        wa = bia.composition(True, 22, 170, 65, 500, -45, "wrist_ankle")
        ff = bia.composition(True, 22, 170, 65, 800, -72, "finger", finger_scale=0.625)
        self.assertEqual((ff["ffm"], ff["muscle"]), (wa["ffm"], wa["muscle"]))
        self.assertEqual(ff["placement"], "finger")

    def test_lu2016_hand_to_hand_alternative(self):
        c = bia.composition(True, 30, 170, 70, 600, 0, "finger", finger_scale=0.625)
        # 0.537*170^2/600 - 0.126*30 + 0.217*70 + 18.235, on unscaled |Z|
        self.assertAlmostEqual(c["alt"]["lu2016"]["ffm"], 55.51, places=2)
        self.assertNotIn("lu2016", bia.composition(True, 30, 170, 70, 600, 0, "wrist_ankle")["alt"])

    def test_hand_grip_uses_sun2003_unscaled(self):
        c = bia.composition(True, 30, 170, 70, 500, -50, "hand", finger_scale=0.625)
        wa = bia.composition(True, 30, 170, 70, 500, -50, "wrist_ankle")
        self.assertEqual((c["ffm"], c["tbw"]), (wa["ffm"], wa["tbw"]))  # finger_scale not applied
        self.assertIn("lu2016", c["alt"])
        self.assertIn("kyle2001", c["alt"])

    def test_sun2003_main_with_kyle_backup(self):
        c = bia.composition(True, 30, 170, 70, 500, -50, "wrist_ankle")
        # Sun 2003 male: -10.68 + 0.65*57.8 + 0.26*70 + 0.02*500 ; TBW 1.20 + 0.45*57.8 + 0.18*70
        self.assertAlmostEqual(c["ffm"], 55.09, places=2)
        self.assertAlmostEqual(c["tbw"], 39.81, places=2)
        self.assertTrue(c["formula"].startswith("sun2003"))
        # Kyle 2001: -4.104 + 0.518*57.8 + 0.231*70 + 0.130*50 + 4.229
        self.assertAlmostEqual(c["alt"]["kyle2001"]["ffm"], 52.74, places=2)
        # Deurenberg 1991: 0.34*57.8 + 15.34*1.7 + 0.273*70 - 0.127*30 + 4.56 - 12.44
        self.assertAlmostEqual(c["alt"]["deurenberg1991"]["ffm"], 53.15, places=2)
        # finger readings use the scaled R for every wrist-ankle equation
        f = bia.composition(True, 30, 170, 70, 800, -80, "finger", finger_scale=0.625)
        self.assertEqual(f["alt"]["kyle2001"], c["alt"]["kyle2001"])
        self.assertEqual(f["ffm"], c["ffm"])

    def test_old_database_gets_new_columns(self):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "old.db")
            import sqlite3
            c = sqlite3.connect(path)
            c.executescript(dbmod.SCHEMA.replace(",\n    muscle REAL,\n    placement TEXT", ""))
            c.close()
            new = dbmod.Db(path)
            cols = [r["name"] for r in new.c.execute("PRAGMA table_info(measurements)")]
            new.c.close()
            self.assertIn("muscle", cols)
            self.assertIn("placement", cols)


class Proto(unittest.TestCase):
    def test_crc8_check_value(self):
        self.assertEqual(proto.crc8(b"123456789"), 0xF4)  # CRC-8/SMBUS check value

    def test_reader_resyncs_after_noise_and_bad_crc(self):
        good = proto.frame(0x81, b"\x01\x02")
        bad = bytearray(proto.frame(0x82, b"\x05"))
        bad[-1] ^= 0xFF
        r = proto.Reader()
        out = r.feed(b"\x00\x13" + bytes(bad) + good[:3])
        out += r.feed(good[3:])
        self.assertEqual(out, [(0x81, b"\x01\x02")])


class Backend(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        core = mfbia_core.Core(dbmod.Db(os.path.join(cls.dir.name, "t.db")), True, cls.dir.name)
        cls.srv = ThreadingHTTPServer(("127.0.0.1", 0), mfbia_core.make_handler(core))
        threading.Thread(target=cls.srv.serve_forever, daemon=True).start()
        cls.base = f"http://127.0.0.1:{cls.srv.server_port}"

    @classmethod
    def tearDownClass(cls):
        cls.srv.shutdown()
        cls.dir.cleanup()

    def call(self, path, body=None):
        req = urllib.request.Request(self.base + path, data=None if body is None else json.dumps(body).encode(),
                                     method="GET" if body is None else "POST")
        with urllib.request.urlopen(req, timeout=30) as r:
            return json.loads(r.read())

    def wait_scan(self):
        for _ in range(200):
            s = self.call("/scan")
            if s["state"] != "running":
                return s
            time.sleep(0.05)
        self.fail("scan did not finish")

    def test_full_flow(self):
        self.assertTrue(self.call("/connect", {})["ok"])
        c = self.call("/contact", {})
        self.assertEqual([p["status"] for p in c["points"]], ["ok"] * 3)

        cal = self.call("/calibrate", {})
        self.assertFalse(cal["passed"])  # fake reads 3 % high at 100 kHz
        self.assertEqual([p["pass"] for p in cal["points"]], [True, True, False])
        self.call("/calibrate/apply", {})
        self.assertTrue(self.call("/calibrate", {})["passed"])
        self.assertTrue(self.call("/status")["cal_ok"])

        subj = {"name": "Alex Morgan", "male": True, "age": 22, "height_cm": 180, "weight_kg": 75,
                "placement": "wrist_ankle"}
        with self.assertRaises(urllib.error.HTTPError):  # 400: unknown placement
            self.call("/scan", dict(subj, placement="toes"))
        self.assertTrue(self.call("/scan", subj)["ok"])
        s = self.wait_scan()
        self.assertEqual(s["state"], "done", s.get("error"))
        rec = s["record"]
        self.assertTrue(5 < rec["body_fat"] < 50)
        self.assertAlmostEqual(rec["bmi"], 23.15, places=1)
        self.assertEqual(rec["placement"], "wrist_ankle")
        self.assertTrue(0 < rec["muscle"] < rec["ffm"])
        self.assertEqual(len(rec["points"]), 3)

        self.assertTrue(self.call("/records", {})["ok"])
        self.call("/records", {})  # saving twice must not duplicate
        recs = self.call("/records?name=Alex%20Morgan")["records"]
        self.assertEqual(len(recs), 1)
        self.assertAlmostEqual(recs[0]["points"][1]["r"], rec["points"][1]["r"], places=2)
        self.assertEqual((recs[0]["muscle"], recs[0]["placement"]), (rec["muscle"], "wrist_ankle"))
        path = self.call("/export?name=Alex%20Morgan")["path"]
        with open(path) as fh:
            self.assertEqual(len(fh.read().strip().splitlines()), 2)

    def test_cancel(self):
        self.call("/connect", {})
        self.call("/scan", {"name": "B", "male": False, "age": 30, "height_cm": 165, "weight_kg": 60})
        time.sleep(0.3)
        self.call("/scan/cancel", {})
        self.assertEqual(self.wait_scan()["state"], "cancelled")
        self.assertTrue(self.call("/contact", {})["ok"])  # device usable again

    def test_settings_roundtrip(self):
        s = self.call("/settings", {"freq_on": [False, False, True], "dark": True})
        self.assertEqual(s["freq_on"], [False, True, True])  # 50 kHz stays on
        self.assertTrue(self.call("/settings")["dark"])
        self.call("/settings", {"freq_on": [True, True, True], "dark": False})

    def test_ref_ohm_setting(self):
        self.call("/connect", {})
        self.assertEqual(self.call("/settings", {"ref_ohm": 980})["ref_ohm"], 980)
        try:
            cal = self.call("/calibrate", {})  # fake load is 1000 ohm, so about +2 %
            self.assertAlmostEqual(cal["points"][0]["err_pct"], 2.04, delta=0.2)
        finally:
            self.call("/settings", {"ref_ohm": 1000})


if __name__ == "__main__":
    unittest.main()
