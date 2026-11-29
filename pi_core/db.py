"""SQLite storage: subjects, measurements, impedance points, calibrations,
reference-device readings and settings."""

import json
import sqlite3
import threading
import time

SCHEMA = """
CREATE TABLE IF NOT EXISTS subjects (
    id INTEGER PRIMARY KEY,
    name TEXT NOT NULL UNIQUE,
    male INTEGER NOT NULL,
    created_at INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS measurements (
    id INTEGER PRIMARY KEY,
    subject_id INTEGER NOT NULL REFERENCES subjects(id),
    time INTEGER NOT NULL,
    age INTEGER NOT NULL,
    height_cm REAL NOT NULL,
    weight_kg REAL NOT NULL,
    body_fat REAL, ffm REAL, fat_mass REAL, tbw REAL, phase REAL, bmi REAL,
    formula TEXT,
    note TEXT,
    muscle REAL,
    placement TEXT
);
CREATE TABLE IF NOT EXISTS impedance (
    measurement_id INTEGER NOT NULL REFERENCES measurements(id) ON DELETE CASCADE,
    freq_hz INTEGER NOT NULL,
    r REAL, xc REAL, z REAL, phase REAL, status TEXT,
    v1_re REAL, v1_im REAL, v2_re REAL, v2_im REAL, clip INTEGER,
    PRIMARY KEY (measurement_id, freq_hz)
);
CREATE TABLE IF NOT EXISTS calibrations (
    id INTEGER PRIMARY KEY,
    time INTEGER NOT NULL,
    ref_ohm REAL NOT NULL,
    passed INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS cal_points (
    calibration_id INTEGER NOT NULL REFERENCES calibrations(id) ON DELETE CASCADE,
    freq_hz INTEGER NOT NULL,
    meas_r REAL, meas_xc REAL, err_pct REAL, err_deg REAL, passed INTEGER,
    k_re REAL, k_im REAL,
    PRIMARY KEY (calibration_id, freq_hz)
);
CREATE TABLE IF NOT EXISTS reference_values (
    measurement_id INTEGER NOT NULL REFERENCES measurements(id) ON DELETE CASCADE,
    device TEXT NOT NULL,
    body_fat REAL, ffm REAL, tbw REAL,
    note TEXT
);
CREATE TABLE IF NOT EXISTS settings (
    key TEXT PRIMARY KEY,
    value TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_meas_subject ON measurements(subject_id, time);
"""

DEFAULT_SETTINGS = {
    "port": "/dev/serial0",
    "baud": 115200,
    "freq_on": [True, True, True],
    "dark": False,
    "ref_ohm": 1000.0,
    "finger_scale": 1.0,  # R_wrist_ankle / R_finger, set from paired readings  # measured value of the calibration resistor
    "k": [[1.0, 0.0], [1.0, 0.0], [1.0, 0.0]],  # reference correction per frequency
    "cal_ok": False,
    "cal_time": 0,
}


class Db:
    def __init__(self, path):
        self.c = sqlite3.connect(path, check_same_thread=False)
        self.c.row_factory = sqlite3.Row
        self.c.execute("PRAGMA foreign_keys = ON")
        self.c.executescript(SCHEMA)
        cols = {r["name"] for r in self.c.execute("PRAGMA table_info(measurements)")}
        for col, typ in (("muscle", "REAL"), ("placement", "TEXT")):  # databases from before these columns
            if col not in cols:
                self.c.execute(f"ALTER TABLE measurements ADD COLUMN {col} {typ}")
        self.c.commit()
        self.lock = threading.Lock()

    # ---- settings ----
    def settings(self):
        with self.lock:
            rows = self.c.execute("SELECT key, value FROM settings").fetchall()
        s = dict(DEFAULT_SETTINGS)
        s.update({r["key"]: json.loads(r["value"]) for r in rows})
        return s

    def set_settings(self, **kv):
        with self.lock, self.c:
            self.c.executemany(
                "INSERT INTO settings(key, value) VALUES (?, ?) "
                "ON CONFLICT(key) DO UPDATE SET value = excluded.value",
                [(k, json.dumps(v)) for k, v in kv.items()],
            )

    # ---- measurements ----
    def add_measurement(self, rec, raw):
        """rec: record dict as served by /records; raw: {freq_hz: Point} for V1/V2."""
        with self.lock, self.c:
            cur = self.c.execute(
                "INSERT INTO subjects(name, male, created_at) VALUES (?, ?, ?) "
                "ON CONFLICT(name) DO UPDATE SET male = excluded.male RETURNING id",
                (rec["name"], int(rec["male"]), int(time.time())),
            )
            sid = cur.fetchone()[0]
            cur = self.c.execute(
                "INSERT INTO measurements(subject_id, time, age, height_cm, weight_kg, body_fat, "
                "ffm, fat_mass, tbw, phase, bmi, formula, muscle, placement) VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?)",
                (sid, rec["time"], rec["age"], rec["height_cm"], rec["weight_kg"], rec["body_fat"],
                 rec["ffm"], rec["fat_mass"], rec["tbw"], rec["phase"], rec["bmi"], rec["formula"],
                 rec["muscle"], rec["placement"]),
            )
            mid = cur.lastrowid
            for p in rec["points"]:
                if p["status"] == "none":
                    continue
                pt = raw.get(p["freq_hz"])
                self.c.execute(
                    "INSERT INTO impedance VALUES (?,?,?,?,?,?,?,?,?,?,?,?)",
                    (mid, p["freq_hz"], p["r"], p["xc"], p["z"], p["phase"], p["status"],
                     pt.v1.real if pt else None, pt.v1.imag if pt else None,
                     pt.v2.real if pt else None, pt.v2.imag if pt else None, pt.clip if pt else None),
                )
            return mid

    def records(self, name=None, freqs=()):
        """Oldest first, each with a point per frequency in `freqs` (status 'none' if missing)."""
        q = ("SELECT m.*, s.name, s.male FROM measurements m JOIN subjects s ON s.id = m.subject_id"
             + (" WHERE s.name = ?" if name else "") + " ORDER BY m.time, m.id")
        with self.lock:
            rows = self.c.execute(q, (name,) if name else ()).fetchall()
            pts = {}
            for r in self.c.execute("SELECT * FROM impedance"):
                pts.setdefault(r["measurement_id"], {})[r["freq_hz"]] = r
        out = []
        for r in rows:
            mp = pts.get(r["id"], {})
            points = []
            for f in freqs:
                p = mp.get(f)
                points.append({"freq_hz": f, "r": p["r"], "xc": p["xc"], "z": p["z"], "phase": p["phase"],
                               "status": p["status"]} if p else
                              {"freq_hz": f, "r": 0, "xc": 0, "z": 0, "phase": 0, "status": "none"})
            out.append({
                "id": r["id"], "time": r["time"], "name": r["name"], "male": bool(r["male"]),
                "age": r["age"], "height_cm": r["height_cm"], "weight_kg": r["weight_kg"],
                "body_fat": r["body_fat"], "ffm": r["ffm"], "fat_mass": r["fat_mass"], "tbw": r["tbw"],
                "phase": r["phase"], "bmi": r["bmi"], "formula": r["formula"], "points": points,
                "muscle": r["muscle"], "placement": r["placement"] or "finger",
            })
        return out

    def add_reference(self, measurement_id, device, body_fat=None, ffm=None, tbw=None, note=None):
        with self.lock, self.c:
            self.c.execute("INSERT INTO reference_values VALUES (?,?,?,?,?,?)",
                           (measurement_id, device, body_fat, ffm, tbw, note))

    # ---- calibration ----
    def add_calibration(self, ref_ohm, passed, points):
        """points: dicts with freq_hz, r, xc, err_pct, err_deg, pass, k (complex)."""
        with self.lock, self.c:
            cid = self.c.execute("INSERT INTO calibrations(time, ref_ohm, passed) VALUES (?,?,?)",
                                 (int(time.time()), ref_ohm, int(passed))).lastrowid
            for p in points:
                self.c.execute("INSERT INTO cal_points VALUES (?,?,?,?,?,?,?,?,?)",
                               (cid, p["freq_hz"], p["r"], p["xc"], p["err_pct"], p["err_deg"],
                                int(p["pass"]), p["k"].real, p["k"].imag))
            return cid
