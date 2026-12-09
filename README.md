# MFBIA: multi-frequency body composition analyzer

Hand-to-hand bioimpedance meter. An STM32G431 drives a Howland current source through 4 electrodes, measures body and reference voltages with a single-point DFT, and sends the complex impedance over UART to a Raspberry Pi 3. It measures at 5, 50 and 100 kHz. The Pi calibrates, computes body composition, stores results in SQLite and shows them on a 3.5" LVGL touchscreen.

![Block diagram](pic/Screenshot_20261209_145541.png)

## PCB (BIA_FrontEnd Rev A, 65 × 60 mm)

| Layout | 3D |
|---|---|
| ![PCB](pic/PCB.png) | ![PCB 3D](pic/pcb_3dmodel.png) |

## Layout

| Folder | Contents |
|---|---|
| `PCB/` | KiCad schematic and layout, BOM, netlist checks (see `PCB/README.md`) |
| `pi_core/` | `mfbia_core.py`: UART, calibration, formulas, SQLite, JSON API on 127.0.0.1:8080 |
| `lvgl_ui/` | C LVGL touchscreen UI for the ILI9486 LCD |
| `docs/` | Report, slides, BOM, UART protocol (`uart-protocol.md`) |
| `3dmodel/` | STEP models for the enclosure |

## Run on the Pi

```
python3 pi_core/mfbia_core.py            # serial port is chosen from the UI (POST /connect)
python3 pi_core/mfbia_core.py --fake     # simulated STM32, no hardware

cd lvgl_ui && cmake -B build && cmake --build build -j4   # UI -> build/mfbia-ui
sudo sh lvgl_ui/install-service.sh                        # run the UI as a systemd service
```

PC preview of the UI: `cmake -B build-sim -DMFBIA_SIM=ON && cmake --build build-sim -j`.
