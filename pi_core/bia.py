"""Impedance from raw V1/V2 and body composition from impedance."""

import math

FREQS = [5000, 50000, 100000]
PLACEMENTS = ("finger", "wrist_ankle")
CONTACT_MAX_OHM = 1500.0


def impedance(v1, v2, info, k=1 + 0j):
    """Z = Rref * (V1 / gain1) / (V2 / gain2), times the reference correction k."""
    if abs(v2) < 1e-9:
        return complex(float("inf"), 0)
    return info.rref * (v1 / info.gain_v1) / (v2 / info.gain_v2) * k


def point_dict(freq_hz, z, status):
    ok = math.isfinite(z.real)
    return {
        "freq_hz": freq_hz,
        "r": round(z.real, 3) if ok else 0,
        "xc": round(z.imag, 3) if ok else 0,
        "z": round(abs(z), 3) if ok else 0,
        "phase": round(abs(math.degrees(math.atan2(z.imag, z.real))), 3) if ok else 0,
        "status": status,
    }


def status_of(z, clip):
    if clip:
        return "clip"
    if not math.isfinite(abs(z)) or abs(z) > CONTACT_MAX_OHM:
        return "high_z"
    return "ok"


def composition(male, age, height_cm, weight_kg, r50, xc50, placement="wrist_ankle", finger_scale=1.0):
    """Kyle 2001 fat-free mass and Janssen 2000 skeletal muscle, both fitted on
    wrist-ankle R at 50 kHz. Finger-finger readings are scaled to wrist-ankle by
    finger_scale (R_wrist_ankle / R_finger from paired readings of one person).
    shortcut: one scale for everyone; refit against reference_values when there is data."""
    h, w, sex = height_cm, weight_kg, 1 if male else 0
    phase = math.degrees(math.atan2(abs(xc50), r50))  # placement-specific, not scaled
    formula = "kyle2001+janssen2000"
    if placement == "finger":
        r50, xc50 = r50 * finger_scale, xc50 * finger_scale
        formula += f" finger x{finger_scale:.3f}"
    ffm = -4.104 + 0.518 * h * h / r50 + 0.231 * w + 0.130 * abs(xc50) + 4.229 * sex
    ffm = min(max(ffm, 0.0), w)
    fat = w - ffm
    muscle = min(max(0.401 * h * h / r50 + 3.825 * sex - 0.071 * age + 5.102, 0.0), ffm)
    return {
        "formula": formula,
        "placement": placement,
        "muscle": round(muscle, 2),
        "ffm": round(ffm, 2),
        "fat_mass": round(fat, 2),
        "body_fat": round(100 * fat / w, 2),
        "tbw": round(0.73 * ffm, 2),  # lean tissue hydration
        "phase": round(phase, 3),
        "bmi": round(w / (h / 100) ** 2, 2),
    }
