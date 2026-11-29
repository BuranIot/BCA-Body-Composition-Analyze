# BIA front end: KiCad project

Open `BIA_FrontEnd.kicad_pro` in KiCad 10. Everything is on one flat A1 sheet, `BIA_FrontEnd.kicad_sch`, divided into POWER / MCU / ANALOG blocks. Only stock KiCad library symbols are used, so there is no project symbol library.

Drawn with real wires: the four power blocks (Input 5 V, Pi out, LDO +3V3, ferrite +3V3A; linked by +5V / +3V3 power symbols) and analog blocks 1 (VMID), 2 (DAC filter + buffer), 3 (Howland), 6 (INA body-voltage channel, identical V+/V- input chains) and 7 (current channel). Their positions are in the `*_DRAW` tables in `gen_bia.py`. Everything else, plus any net that leaves a block, uses net labels and power symbols. The generator splits wires at T-points and adds junction dots, and `check_netlist.py` confirms the drawn wiring matches the intended connections.
**The schematic is now edited by hand in KiCad. Do not re-run `gen_bia.py`: it would overwrite your edits (merged power symbols, 0805 footprints).** `gen_bia.py` built the first version and still holds the pin tables. `intended_nets.json` plus `check_netlist.py` still check the connectivity.

Verify after every edit:
```
kicad-cli sch erc --severity-all BIA_FrontEnd.kicad_sch                         # result: 0 violations
kicad-cli sch export netlist -o BIA_FrontEnd.net BIA_FrontEnd.kicad_sch && python3 check_netlist.py   # result: 0 mismatches
```

## Pinout verification
| Part | Source | Result |
|---|---|---|
| STM32G431KBT6 LQFP32 | DS12589 Rev 6 (`datasheet/DS_stm32g431c6.pdf`), Fig. 6 + Table 13 | All used pins match: VDD 1/17, PF0-OSC_IN 2, PF1-OSC_OUT 3, PG10-NRST 4, PA0 5 (ADC12_IN1), PA1 6 (ADC12_IN2), PA4 9 (DAC1_OUT1), VSSA 14, VDDA/VREF+ 15, VSS 16/32, PA9 19 (USART1_TX), PA10 20 (USART1_RX), PA13 23 (SWDIO), PA14 24 (SWCLK), PB8-BOOT0 31. The generator asserts these against the KiCad `STM32G431KBTx` symbol. |
| MCP6022 SOIC-8 | MCP6021/2/3/4 DS21685B, package types | 1 VOUTA, 2 VINA-, 3 VINA+, 4 VSS, 5 VINB+, 6 VINB-, 7 VOUTB, 8 VDD. Matches the KiCad symbol. |
| AMS1117-3.3 SOT-223 | AMS1117 datasheet (downloaded from advanced-monolithic.com) | 1 GND/ADJ, 2 VOUT, 3 VIN, tab = VOUT. Matches the KiCad symbol and the SOT-223-3_TabPin2 footprint. |
| **AD8226 SOIC-8** | **Not verified.** The `datasheet/` folder has the AD8428 (a different part: fixed G=2000, ±4 V minimum supply), and analog.com timed out. | Drawn with the stock `Amplifier_Instrumentation:AD8421BRZ` symbol (value AD8226BRZ): 1 -IN, 2 RG, 3 RG, 4 +IN, 5 -VS, 6 REF, 7 OUT, 8 +VS. **Check this against the AD8226 datasheet before layout.** |
| BAT54S | KiCad library only | 1 A, 2 K, 3 COM. Check against the vendor datasheet you buy from. |

## Decisions for you
1. **Pi supply drop:** the D1 Schottky (SS54) drops about 0.45 V at 3 A, so the Pi gets about 4.5 V and will report under-voltage. A P-MOSFET ideal-diode reverse protection, or feeding J3 before D1, avoids this. Size F1 (PTC) and FB1 for the real Pi current.
2. **Howland compliance:** at 200 µA, VA swings 2·I·(Zbody + Zelectrodes + Rref). With about 1.6 V of headroom on 3.3 V, the total load must stay below about 4 kΩ, so Zbody + Zelectrodes must be below about 3 kΩ. Dry or small electrodes at 5 kHz can exceed this. Options: lower the current at 5 kHz, or use gel electrodes.
3. **R8 (47k, VL to VMID) was added and is not in your spec.** Without it the Howland source has no DC load (C35/C36 block DC), so any DAC/VMID offset integrates and VA saturates. Accuracy is not affected, because current is measured through Rref. Firmware should still trim the DAC DC level to VMID, because the offset × 47k eats compliance.
4. **R17 = 4.99k (E96)** instead of 5k, so G = 3.004 vs the INA's 2.984. Calibrate the gain ratio in software.
5. **C33** (Howland compensation, DNP) is placed across R4, VA to HW_N. Move or tune it after measuring.
6. **Input clamps D3/D4** are BAT54S, the same part as the ADC clamps. KiCad's BAV99 pin naming was ambiguous. Use BAV199 if the leakage × 1 MΩ offset matters to you (it is DC only, so the DFT ignores it).
7. **AD8226 on 3.3 V:** check the input/output range plot at Vs = 3.3 V, G = 3, REF = 1.65 V. Also check CMRR at 100 kHz.
8. **C4 22 µF tantalum:** the AMS1117 datasheet specifies 22 µF solid tantalum for stability. A ceramic part only works if your AMS1117 vendor allows it.
9. Choose the crystal's CL, then set C18/C19 (currently 20 pF).
10. **SWD pin order (J4)** is 3V3/SWCLK/GND/SWDIO/NRST. Match it to your probe.

## Assumptions
- KiCad 10 file format (`20260306`), tested with kicad-cli 10.0.7.
- `+3V3A` and `+5V_PI` use the stock `+3V3` / `+5V` power symbols with the Value changed. KiCad takes the net name from the Value, and the netlist check confirms they are separate nets.
- The "U3" mentioned in the power section was read as INA1. The LDO is U4 and the MCU is U5.
- MCU is the STM32G431KBT6 (LQFP32, 0.8 mm pitch), replacing the F103RCT6. Decoupling follows DS12589 Fig. 16: 100 nF on each VDD (pins 1, 17) + 4.7 µF; VDDA/VREF+ (one pin on LQFP32, pin 15) from +3V3A with 10 nF + 1 µF + 100 nF. There is no VBAT pin on LQFP32.
- BOOT0 is on PB8 (pin 31), pulled down by R20. This only works while the nSWBOOT0 option bit is 1 (factory default). NRST is PG10 (pin 4), kept as NRST (factory default).
- Firmware notes for the G4: ADC channels are ADC12_IN1 (PA0) and ADC12_IN2 (PA1), not IN0/IN1 as on the F103. Turn off the UCPD dead-battery pull-downs (PWR_CR3.UCPD1_DBDIS = 1), because PA9/PA10 (the UART) control them on PB4/PB6. Both pins are unused here, so this only matters if you use them.
- D2 is a unidirectional SMBJ5.0A drawn with a zener symbol (K = +5V).
- J2 is a 4-pin 5.08 mm screw terminal. The patient caps are 10 µF 0603 X5R 10 V (watch the DC-bias derating).
- All signal connections use local net labels (including DAC_OUT, ADC_BODY, ADC_CUR). Power nets use power symbols. PWR_FLAGs are on +5V, GND, +5V_PI and +3V3A. +3V3 is driven by the LDO output pin, so it needs no flag.
- Unused MCU pins have no-connect flags.

## PCB (`BIA_FrontEnd.kicad_pcb`)
Generated by `gen_pcb.py` from the exported netlist (`python3 gen_pcb.py`). It is a 2-layer board, 100 × 80 mm, with 4× M3 holes and all parts on the top side.
- **Placement by module**, each with a labelled silkscreen outline so the board can be assembled and tested module by module:
  - **Along the top:** 5V IN, LDO 3V3, 3V3A filter, and PI 5V (left edge).
  - **Analog band above the J2 electrode terminal:** HOWLAND + I-SENSE (U2), BODY VOLTAGE (INA1), VMID + DAC BUF (U1). Each has the IC on the left, its 0603 parts on a 5 × 4 mm grid in schematic order, and the SOT-23 clamps in a row below.
  - **MCU:** every decoupling cap is in line with its own VDD/VBAT/VDDA pin, and C20/R20 sit beside NRST/BOOT0. XTAL is to the left of PF0/PF1, and PATIENT (C35, C36, Rref) is beside J2.
  - **Where to edit:** `FIXED` and `MODULES` in `gen_pcb.py`.
- **Net classes** are stored in `.kicad_pro`: Power5V 1.5 mm (+5V, +5V_PI, VIN_RAW, VIN_F; the Pi draws up to about 3 A), Rail3V3 0.5 mm, GND 0.5 mm, Default 0.25 mm / 0.2 mm clearance.
- **Ground:** GND zones fill both layers. Keep B.Cu as unbroken as possible under the analog section.
- **Routing:** the current board (G431) is **placed but not routed**. The F103 board is kept in `backup/BIA_FrontEnd.f103.kicad_pcb`. The earlier route used Freerouting 2.4.1 and was finished by `finish_pcb.py`.
  The workflow: `python3 gen_pcb.py` → `java -jar ~/.kicad-mcp/freerouting.jar -de BIA_FrontEnd.dsn -do BIA_FrontEnd.ses --gui.enabled=false -mp 30` → `python3 finish_pcb.py` → `kicad-cli pcb drc BIA_FrontEnd.kicad_pcb`.
  `finish_pcb.py` does the following:
  - imports the `.ses`
  - sets the minimum track width to 0.15 mm, because the router necks traces down to about 0.19 mm at fine-pitch pads
  - makes the top GND pour connect pads solidly
  - adds one hand route (`HAND` in `finish_pcb.py`). It was written for the old F103 VDDA pin 13 and is **stale since the G431 change: delete or redo it before the next run.**
  - removes redundant track loops
  - adds GND stitching vias on a 6 mm grid plus one per isolated top-pour fragment. C14's GND pad gets a via-in-pad.
- **Locked GND fan-out under U5** (`FANOUT` in `gen_pcb.py`, off by default while laying out by hand): each VSS pin gets a stub and a via to the bottom plane. This was needed on the 0.5 mm LQFP64. It is probably not needed on the 0.8 mm LQFP32, so try routing without it first.
- **Footprints come from the schematic.** Rs and Cs are 0805 `_HandSolder`. D1/D2/F1/FB1/FB2/C4/D3–D6/Y1 use the standard footprints. The placer keeps 1.0 mm between courtyards, snaps to a 0.5 mm grid and keeps passives horizontal where they fit. Hand-placed parts in `FIXED` (e.g. the 5 V input block) keep their exact positions.
- **Review before fab:**
  - The bottom plane is cut by a few traces, including some under the analog section. Move those to the top where you can.
  - The crystal and NRST traces are routed rather than kept short and direct.
  - Hand-route the analog front end for symmetry: the Howland feedback, the INA inputs, and the matched ADC channels.
- Footprints are linked to the schematic symbols, so "Update PCB from Schematic" works. Note that re-running `gen_pcb.py` rebuilds the board and **discards manual layout work.**
