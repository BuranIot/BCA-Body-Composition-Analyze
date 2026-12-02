"""Impedance from raw V1/V2 and body composition from impedance."""

import math

FREQS = [5000, 50000, 100000]
PLACEMENTS = ("finger", "wrist_ankle", "hand")  # same order as PLACE_* in lvgl_ui core_link.h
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
    """Sun 2003 fat-free mass and body water (NHANES III, 12-94 y) with Janssen 2000
    skeletal muscle, all fitted on wrist-ankle R at 50 kHz. Finger readings are scaled
    by finger_scale (R_wrist_ankle / R_finger); hand-grip readings are used as measured.
    Unscaled Sun matched a Galaxy Watch6 Classic within 1 point on one subject (2026-12),
    where Kyle read ~4 high and Lu ~8 low. Kyle 2001 (the previous main formula),
    Deurenberg 1991 and Lu 2016 are returned in "alt" for comparison.
    shortcut: one subject vs a watch; refit against reference_values when there is data."""
    h, w, sex = height_cm, weight_kg, 1 if male else 0
    phase = math.degrees(math.atan2(abs(xc50), r50))  # placement-specific, not scaled
    formula = "sun2003+janssen2000"
    alt = {}
    if placement in ("finger", "hand"):
        alt["lu2016"] = hand_to_hand(male, age, h, w, abs(complex(r50, xc50)))  # raw |Z|, not scaled
    if placement == "finger":
        r50, xc50 = r50 * finger_scale, xc50 * finger_scale
        formula += f" finger x{finger_scale:.3f}"
    ri = h * h / r50
    if male:
        ffm, tbw = -10.68 + 0.65 * ri + 0.26 * w + 0.02 * r50, 1.20 + 0.45 * ri + 0.18 * w
    else:
        ffm, tbw = -9.53 + 0.69 * ri + 0.17 * w + 0.02 * r50, 3.75 + 0.45 * ri + 0.11 * w
    ffm = min(max(ffm, 0.0), w)
    tbw = min(max(tbw, 0.0), ffm)
    muscle = min(max(0.401 * ri + 3.825 * sex - 0.071 * age + 5.102, 0.0), ffm)
    kyle = _fat(-4.104 + 0.518 * ri + 0.231 * w + 0.130 * abs(xc50) + 4.229 * sex, w)
    alt["kyle2001"] = kyle | {"tbw": round(0.73 * kyle["ffm"], 2)}  # lean tissue hydration
    # Deurenberg 1991, Dutch 7-83 y, densitometry reference
    alt["deurenberg1991"] = _fat(0.340 * ri + 15.34 * h / 100 + 0.273 * w - 0.127 * age + 4.56 * sex - 12.44, w)
    fat = w - ffm
    return {
        "alt": alt,
        "formula": formula,
        "placement": placement,
        "muscle": round(muscle, 2),
        "ffm": round(ffm, 2),
        "fat_mass": round(fat, 2),
        "body_fat": round(100 * fat / w, 2),
        "tbw": round(tbw, 2),
        "phase": round(phase, 3),
        "bmi": round(w / (h / 100) ** 2, 2),
    }


def _fat(ffm, w, **extra):
    ffm = min(max(ffm, 0.0), w)
    return {"ffm": round(ffm, 2), "fat_mass": round(w - ffm, 2), "body_fat": round(100 * (w - ffm) / w, 2)} | extra


def hand_to_hand(male, age, height_cm, weight_kg, z50):
    """Alternative FFM from Lu et al. 2016 (Nutrients 8:654, doi 10.3390/nu8100654):
    tetrapolar hand-to-hand |Z| at 50 kHz, DXA reference, Taiwanese adults 17-82 y.
    Palm-grip electrodes, so finger contacts read higher |Z|; validate before trusting it."""
    h, w = height_cm, weight_kg
    if male:
        ffm = 0.537 * h * h / z50 - 0.126 * age + 0.217 * w + 18.235
    else:
        ffm = 0.615 * h * h / z50 - 0.144 * age + 0.132 * w + 16.507
    return _fat(ffm, w)
