# BIA front end: simulation copy

This folder is a copy of the board project, set up for ngspice. **Do not use it for the PCB.** The board project is `../BIA_FrontEnd`.
Your original copy of this schematic is in `backup/BIA_FrontEnd.before_sim.kicad_sch`.

## Run it
1. Open `BIA_FrontEnd.kicad_sch` and choose **Inspect → Simulator**.
2. Click **Run**. The `.tran` and `.options` text on the sheet (right side, next to V1/V2) is the simulation command.
3. Add signals with **Add Signals** or by clicking nets. Useful ones:
   - `DAC_OUT`: the DAC staircase
   - `VIN_BUF`: after the RC filter and U1B
   - `VA`: the Howland output; watch it against the 0 / 3.3 V rails
   - `RREF_TOP`: current × 1 kΩ, around VMID
   - `ADC_BODY`, `ADC_CUR`: what the ADC sees

## What replaces what
| Part | In the simulation |
|---|---|
| STM32 (U5) | **V1**: DAC1 staircase from `spice/dac_g431.lib`. It updates at 1 MSPS (the buffered DAC1 limit, DS12589 Table 68) with 12-bit codes and 200 ns steps. That gives 10 steps per period at 100 kHz, 20 at 50 kHz and 200 at 5 kHz. |
| Power section | **V2**: 3.3 V on +3V3A. The power chain, MCU support parts, connectors, test pads and C33 (DNP) are set to "Exclude from simulation". |
| J2 electrodes | Body model from `spice/body.lib`, chosen with J2's `Sim.Name` field. `BODY_ARM` has electrode contact impedance plus a Cole tissue model (Re 600 Ω ‖ (Ri 400 Ω + Cm 3.3 nF)). `BODY_R500` is a plain 500 Ω calibration load. |
| U1, U2 | `spice/mcp6022.lib`: two copies of Microchip's MCP6021 model |
| INA1 | `spice/ad8226.cir`: ADI's model, unchanged |
| D3–D6 | `spice/bat54s.lib`: the Zetex BAT54 model from `diodes_schottky-diodes.txt`, used twice for the series pair |

**To change the frequency**, set V1's `Sim.Name` to `DAC_5K`, `DAC_50K` or `DAC_100K`, then edit the `.tran` text to match:
- 5 kHz: `.tran 100n 1.2m 0.6m`
- 50 kHz: `.tran 20n 200u 100u`
- 100 kHz: `.tran 10n 100u 50u`

**To change the amplitude, sample rate or step time**, edit the numbers at the top of `spice/make_dac.py` and run `python3 make_dac.py` in `spice/`.

## Results (ngspice 47, checked 2026-11-08; re-run 2026-11-09 on the final 65 × 60 mm design: same circuit, same results within 0.1 %)
Z is computed as the firmware would: the fundamental of each ADC channel, then (V_body / 2.98) / (V_cur / 3.004) × 1 kΩ.

| Body | f | I pk | VA swing | \|Z\| measured | \|Z\| true | Error | Phase measured | Phase true |
|---|---|---|---|---|---|---|---|---|
| R500 | 5 kHz | 193 µA | 1.10–2.26 V | 500.1 Ω | 500.0 Ω | +0.03 % | −0.4° | 0° |
| R500 | 50 kHz | 186 µA | 1.12–2.23 V | 497.5 Ω | 500.0 Ω | −0.49 % | −4.1° | 0° |
| R500 | 100 kHz | 169 µA | 1.16–2.19 V | 489.4 Ω | 500.0 Ω | −2.1 % | −8.3° | 0° |
| ARM | 5 kHz | 190 µA | 0.73–2.62 V | 597.5 Ω | 597.3 Ω | +0.03 % | −4.0° | −3.5° |
| ARM | 50 kHz | 186 µA | 1.11–2.25 V | 448.4 Ω | 450.9 Ω | −0.57 % | −27.6° | −23.5° |
| ARM | 100 kHz | 169 µA | 1.20–2.16 V | 331.0 Ω | 338.6 Ω | −2.3 % | −32.7° | −24.6° |

What this shows:
- **The excitation is below 200 µA at high frequency** (193 / 186 / 169 µA). The R7/C32 filter (194 kHz) and the DAC's sample-and-hold steps both cut the fundamental. Z is a ratio, so this doesn't hurt accuracy. If you need a true 200 µA, raise the amplitude per frequency in firmware.
- **The two channels don't match in phase** (−4° at 50 kHz, −8° at 100 kHz, with a pure resistor). The AD8226 has less bandwidth than U2B. Calibrate with a precision resistor at each frequency and store a gain and phase correction. With that correction applied, the ARM errors above go away, because the same error shows up in the R500 row.
- **5 kHz with the ARM model uses most of the compliance** (VA 0.73–2.62 V), because the electrode contact impedance is high at low frequency. Dry or small electrodes will clip there.
- **The Howland's DC gain is R8/R1 = 10.** Any DC difference between the DAC midpoint and VMID shows up ×10 on VL (×20 on VA). The firmware must centre the DAC on VMID. Starting the sine anywhere other than mid-code parks the stage on a rail for ~0.2 s (C35/C36 × R8).

## Notes
- `.options rshunt=1e12` puts a 1 TΩ leak on every node. Without it, the node between C35 and C36 has no DC path and the operating point fails.
- The run works in both KiCad's default and PSpice compatibility modes (tested with libngspice).
- The BAT54S and body models are typical values, not measured ones. Fit `BODY_ARM` to your own electrode data when you have it.
