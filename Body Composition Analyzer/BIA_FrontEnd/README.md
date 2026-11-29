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
1. **Pi supply drop:** the D1 Schottky (MBRS320T1G, 3 A 20 V) drops about 0.45 V at 3 A, so the Pi gets about 4.5 V and will report under-voltage. A P-MOSFET ideal-diode reverse protection, or feeding J3 before D1, avoids this. Size F1 (PTC) and FB1 for the real Pi current.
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
- D2 is a unidirectional SMBJ6.8A (check the datasheet: stand-off 5.8 V or 6.8 V depending on maker; either is fine) drawn with a zener symbol (K = +5V).
- J2 is a 4-pin 5.08 mm screw terminal. The patient caps are 10 µF 0603 X5R 10 V (watch the DC-bias derating).
- All signal connections use local net labels (including DAC_OUT, ADC_BODY, ADC_CUR). Power nets use power symbols. PWR_FLAGs are on +5V, GND, +5V_PI and +3V3A. +3V3 is driven by the LDO output pin, so it needs no flag.
- Unused MCU pins have no-connect flags.

## PCB (`BIA_FrontEnd.kicad_pcb`)
A 2-layer board, **65 × 60 mm** (shrunk 2026-11-09 from 80 × 80), with 4× M3 holes in the corners and all parts on the top side. Layout: 5 V power band along the top, MCU on the left (J3/J5/J4 on the left edge, crystal and RESET at the bottom), analog block on the right, J2 on the bottom edge. The 80 × 80 board is in `backup/BIA_FrontEnd.before_shrink.kicad_pcb`. **Do not re-run `gen_pcb.py`; it rebuilds the board from scratch.** The board before this routing pass is in `backup/BIA_FrontEnd.before_reroute.kicad_pcb`.
- **Ground split.** The schematic has two grounds:
  - **GND (digital):** MCU, crystal, reset, connectors, power.
  - **GNDA (analog):** U1, U2, INA1, D3–D6, C5/C6 after FB2, C30–C32, C34, C37–C39, R6.
  - **NT1 (net tie) is the only joint.** It sits at (139.5, 71.4) mm, where ADC_BODY, ADC_CUR and DAC_OUT cross (all within 4 mm) from the analog block to the MCU, so their return currents cross there too.
  - **Pours:** each ground is poured on both layers. GNDA covers the analog block (right and lower right), GND the rest. Stitching vias sit on a 5.08 mm grid, plus one in every top-layer fragment.
  - **Nets that cross the split:** only +3V3 (into FB2), +3V3A (to VDDA), ADC_BODY, ADC_CUR and DAC_OUT. Keep it that way when editing: don't route anything else across the gap.
- **Analog block:** the parts are spread out on a 4 mm row pitch (2026-11-09), in the same groups as the hand placement:
  - Howland column + U2
  - I-sense R16/R17/R18
  - INA1 with R10/R11/R14 + clamps
  - U1 with the VMID divider and DAC RC
  - C35/C36/R9 above the J2 pins
  - Values are on F.Fab; references are on silk.
- **Routing:** Freerouting 2.4.1 (`java -jar ~/.kicad-mcp/freerouting.jar -de x.dsn -do x.ses --gui.enabled=false -mp 40`), imported with `pcbnew.ImportSpecctraSES`. DRC: 0 violations, 0 unconnected, schematic parity OK.
- **Track widths:** every net class is 0.5 mm (Power5V 1.5 mm), with 0.2 mm clearance. Some tracks are narrower where 0.5 mm does not fit beside the 0.8 mm-pitch MCU pins: part of ADC_BODY (~67 mm at 0.3 mm), +3V3A (~46 mm), UART_RX (~15 mm) and one CUR_N segment. The 0.25 mm route is kept in `backup/BIA_FrontEnd.routed_025.kicad_pcb`.
- **Review before fab:** the router chose these paths and they are not hand-tuned. Check the INA input pair (R10/R11 → INA1) for symmetry, and keep the crystal traces short.
