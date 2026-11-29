# BIA Scan: UART protocol and backend

Raspberry Pi ⇄ STM32G431 analyzer. Firmware 1.0.0, 2026-11-26.

```
 LVGL UI (C)  --HTTP/JSON 127.0.0.1:8080-->  mfbia-core (Python, SQLite)  --UART binary-->  STM32G431
 lvgl_ui/                                    pi_core/                                       Code/Stm32/
```

The STM32 only generates the sine and measures raw V1/V2. The Pi does all the
maths: impedance, calibration correction and body-composition formulas.

## 1. Physical link

- STM32 USART1: PA9 = TX, PA10 = RX. Pi: `/dev/serial0` (GPIO14 TX, GPIO15 RX), common GND.
- 115200 baud, 8 data bits, no parity, 1 stop bit, no flow control.
- On the Pi, run `raspi-config` → Interface Options → Serial Port, set login shell = **No** and hardware = **Yes**.

## 2. Frame

```
| 0xAA | CMD | LEN | PAYLOAD (LEN bytes, 0..255) | CRC8 |
```

| Field | Meaning |
|---|---|
| `0xAA` | start of frame; the receiver resyncs on it after noise |
| `CMD` | command code (tables below) |
| `LEN` | payload length |
| `CRC8` | CRC-8, poly 0x07, init 0x00, no reflection, over `CMD, LEN, PAYLOAD`. Check value: `"123456789"` → `0xF4` |

- All numbers are **little-endian**. `f32` = IEEE-754 single precision.
- **Reply code = CMD | 0x80.** Every command gets exactly one reply or one `0xFF` ERROR. SWEEP is the exception: it sends one reply per frequency.
- A frame with a bad CRC is answered with ERROR `0x01`, if the CMD byte survived.
- While MEASURE, SWEEP, CONTACT or SELF_TEST runs, any command except STOP is answered with ERROR `0x05` (busy).
- Pi timeouts: 0.5 s for simple commands, 3 s for CONTACT, 10 s per frequency for MEASURE and SWEEP.

## 3. Commands

### 0x0_ System
| CMD | Name | Payload → | Reply | Reply payload |
|---|---|---|---|---|
| `0x01` | PING | – | `0x81` | – |
| `0x02` | GET_INFO | – | `0x82` | fw major u8, minor u8, patch u8, hw rev u8, UID 12 B, Rref Ω f32, gain V1 f32, gain V2 f32 (28 B) |
| `0x03` | GET_STATUS | – | `0x83` | state u8 (0 idle, 1 measuring, 2 DAC test), flags u8 (bit0 config loaded from flash, bit1 clipping in last result), last error u8 |
| `0x04` | RESET | – | `0x84` | –, then the MCU reboots and sends EVENT BOOT |
| `0x05` | SELF_TEST | – | `0x85` | result u8 (bit0 VMID 1.485–1.815 V, bit1 DAC sine reaches ADC2, bit2 ADC1 not stuck, bit3 ADC2 not stuck), VMID mV u16 |
| `0x06` | ECHO | any | `0x86` | the same bytes |

### 0x1_ Configuration
| CMD | Name | Payload → | Reply | Reply payload |
|---|---|---|---|---|
| `0x10` | SET_AMPLITUDE | mV p-p u16 (clamped to 50–3000) | `0x90` | applied value u16 |
| `0x11` | GET_AMPLITUDE | – | `0x91` | u16 (default 1612 = ±1000 DAC codes) |
| `0x12` | SET_AVERAGING | blocks u16 (1–1024) | `0x92` | u16 |
| `0x13` | GET_AVERAGING | – | `0x93` | u16 (default 64) |
| `0x14` | SAVE_CONFIG | – | `0x94` | –; amplitude and averaging go to the last flash page (0x0801F800) and are loaded at boot |

### 0x2_ Measurement
| CMD | Name | Payload → | Reply | Reply payload |
|---|---|---|---|---|
| `0x20` | MEASURE | freq Hz u32, blocks u16 (0 = default) | `0xA0` | **RESULT** (22 B) |
| `0x21` | SWEEP | n u8 (1–8), n × freq Hz u32, blocks u16 | `0xA1` × n | index u8, n u8, **RESULT** (22 B), wave n_w u8, sample period ns u32, n_w × i16 V1 samples (n_w ≤ 100) |
| `0x22` | CONTACT | freq Hz u32 | `0xA2` | freq u32, \|V1\| f32, \|V2\| f32, clip u16 (4 blocks, quick) |
| `0x23` | STOP | – | `0xA3` | –; a running MEASURE/SWEEP/CONTACT first answers ERROR `0x07` |
| `0x24` | GET_WAVE | channel u8 (0 = V1, 1 = V2), n u8 (≤ 120) | `0xA4` | channel u8, n u8, sample period ns u32, n × i16 (ADC code − 2048) of the last capture |

**RESULT** (22 bytes): `freq_hz u32` (the frequency actually produced), `V1 re f32`, `V1 im f32`, `V2 re f32`, `V2 im f32`, `clip u16`.
- V1 is the body channel (AD8226, gain 2.984, PA0). V2 is the Rref channel (MCP6022, gain 3.004, PA1). Both are volts amplitude at the ADC pins.
- Each capture is rotated so that V2 has phase 0 before averaging. Only V1/V2 is meaningful.
- `clip` is the number of samples within 8 codes of either ADC rail.

The SWEEP wave lets the Pi draw a live signal: the STM32 stays busy for the whole sweep, so GET_WAVE can't be called in between.

### 0x3_ Debug / bring-up
| CMD | Name | Payload → | Reply | Reply payload |
|---|---|---|---|---|
| `0x30` | DAC_ON | freq Hz u32 | `0xB0` | – (continuous sine on PA4, for the oscilloscope) |
| `0x31` | DAC_OFF | – | `0xB1` | – (stops TIM6; the output holds its last value) |
| `0x32` | READ_ADC | channel u8 (0 = V1, 1 = V2) | `0xB2` | mean of the last capture: mV u16, raw u16 |

### Sent by the STM32 on its own
| CMD | Name | Payload |
|---|---|---|
| `0x7E` | EVENT | code u8: `0x01` BOOT (sent at power-up) |
| `0xFF` | ERROR | failed CMD u8, error code u8 |

### Error codes
| Code | Meaning |
|---|---|
| `0x01` | bad CRC |
| `0x02` | unknown command |
| `0x03` | wrong payload length |
| `0x04` | parameter out of range |
| `0x05` | busy (a measurement is running) |
| `0x06` | ADC overrun (reserved, not raised yet) |
| `0x07` | aborted by STOP |
| `0x08` | hardware fault: capture timeout or flash write failed |

### Frequency range
TIM6 clocks the DAC and both ADCs at **fs = 170 MHz / 106 = 1.6038 MHz**. The sine has N = round(fs / f) points per period, with N between 8 and 400, so **f is 4–200 kHz**. The frequency produced is fs / N; it is returned in RESULT:

| Requested | N | Actual |
|---|---|---|
| 5 kHz | 321 | 4996 Hz |
| 50 kHz | 32 | 50118 Hz |
| 100 kHz | 16 | 100236 Hz |

Each block is one capture of up to 2048 samples per channel, always a whole number of periods so the DFT bin is exact. The first capture after a frequency change is discarded while the signal settles. 64 blocks take about 0.1 s per frequency.

### Examples
| What | Bytes |
|---|---|
| PING | `AA 01 00 15` |
| its reply | `AA 81 00 A3` |
| MEASURE 50 kHz, default blocks | `AA 20 06 50 C3 00 00 00 00 B3` |

## 4. Impedance on the Pi

```
Z = Rref · (V1 / gain_V1) / (V2 / gain_V2) · k(f)
```

- `Rref` and the gains come from GET_INFO.
- `k(f)` is the complex correction per frequency, stored in SQLite (`settings.k`).
- Calibration: measure the 1000 Ω reference; a frequency passes when |error| ≤ 1 % and |phase| ≤ 0.5°. "Apply correction" sets `k ← k · 1000 / Z_measured` for the failed frequencies.
- Contact status: `clip` if clipping, `high_z` if |Z| > 1500 Ω, otherwise `ok`.
- Body composition: Kyle 2001 at 50 kHz (FFM, fat mass, body fat %, TBW = 0.73·FFM, phase angle, BMI). It is illustrative until refitted with `reference_values`.

## 5. Backend HTTP API (`pi_core/mfbia_core.py`)

JSON in and out. On failure: `{"ok": false, "error": "..."}`; 409 = busy, 400 = bad request.

| Method + path | Body / query | Returns |
|---|---|---|
| `GET /status` | – | connected, fw, fake, port, cal_ok, cal_time |
| `POST /connect` | `{port, baud}` (optional, default from settings) | fw, uid |
| `POST /contact` | – | points[3]: freq_hz, r, xc, z, phase, status (`ok`/`high_z`/`clip`/`none`) |
| `POST /scan` | `{name, male, age, height_cm, weight_kg}` | starts a sweep in the background |
| `GET /scan` | – | state (`idle`/`running`/`done`/`error`/`cancelled`), n, ndone, cur, wave[−1..1], wave_freq, error, record |
| `POST /scan/cancel` | – | sends STOP |
| `POST /calibrate` | – | passed, points[3] with err_pct, err_deg, pass |
| `POST /calibrate/apply` | – | new k per frequency |
| `GET /records` | `?name=` (optional) | records, oldest first, each with points[3] |
| `POST /records` | – | saves the last finished scan (once), returns its id |
| `GET /export` | `?name=` (optional) | path of the CSV that was written |
| `GET /settings` · `POST /settings` | `{port, baud, dark, freq_on[3]}` | all settings (50 kHz cannot be disabled) |

## 6. SQLite (`pi_core/mfbia.db`)

| Table | Columns |
|---|---|
| `subjects` | id, name (unique), male, created_at |
| `measurements` | id, subject_id, time, age, height_cm, weight_kg, body_fat, ffm, fat_mass, tbw, phase, bmi, formula, note |
| `impedance` | measurement_id, freq_hz, r, xc, z, phase, status, v1_re, v1_im, v2_re, v2_im, clip |
| `calibrations` | id, time, ref_ohm, passed |
| `cal_points` | calibration_id, freq_hz, meas_r, meas_xc, err_pct, err_deg, passed, k_re, k_im |
| `reference_values` | measurement_id, device, body_fat, ffm, tbw, note (readings from a commercial meter, to fit our own formula) |
| `settings` | key, value (JSON): port, baud, freq_on, dark, k, cal_ok, cal_time |

The raw V1/V2 of every saved scan are kept, so the formula can be refitted later without measuring again.

## 7. Running it

```bash
# PC, no hardware
python3 pi_core/mfbia_core.py --fake          # terminal 1
./lvgl_ui/build-sim/mfbia-sim                 # terminal 2 (from lvgl_ui/)
cd pi_core && python3 -m unittest test_core   # backend tests

# Pi
sudo sh pi_core/install-service.sh            # backend, starts at boot
sudo sh lvgl_ui/install-service.sh /dev/fb1   # UI, starts after the backend
```
