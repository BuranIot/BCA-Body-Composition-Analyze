# BOM - BIA front end

Generated from the schematic (`kicad-cli sch export bom`).

| Ref | Qty | Value | Footprint | Notes |
|---|---|---|---|---|
| C1 | 1 | 470u/10V | CP_Elec_8x10 | Bulk +5V |
| C2 | 1 | 470u/10V | CP_Elec_8x10 | Bulk at Pi connector |
| C3 | 1 | 10u | C_0805_2012Metric_Pad1.18x1.45mm_HandSolder | LDO input, X5R 10 V |
| C4 | 1 | 22u | CP_EIA-3528-21_Kemet-B | LDO output, tantalum per AMS1117 datasheet |
| C5 | 1 | 10u | C_0805_2012Metric_Pad1.18x1.45mm_HandSolder | X5R 10 V |
| C6 | 1 | 100n | C_0805_2012Metric_Pad1.18x1.45mm_HandSolder |  |
| C10 | 1 | 100n | C_0805_2012Metric_Pad1.18x1.45mm_HandSolder | VDD pin 1 |
| C11 | 1 | 100n | C_0805_2012Metric_Pad1.18x1.45mm_HandSolder | VDD pin 17 |
| C14 | 1 | 4.7u | C_0805_2012Metric_Pad1.18x1.45mm_HandSolder | VDD pin 17 bulk |
| C15 | 1 | 100n | C_0805_2012Metric_Pad1.18x1.45mm_HandSolder | VDDA/VREF+ pin 15 |
| C16 | 1 | 10n | C_0805_2012Metric_Pad1.18x1.45mm_HandSolder | VDDA/VREF+ pin 15 |
| C17 | 1 | 1u | C_0805_2012Metric_Pad1.18x1.45mm_HandSolder | VDDA/VREF+ pin 15 |
| C18 | 1 | 20p | C_0805_2012Metric_Pad1.18x1.45mm_HandSolder | C0G, = 2*(CL - Cstray) |
| C19 | 1 | 20p | C_0805_2012Metric_Pad1.18x1.45mm_HandSolder | C0G |
| C20 | 1 | 100n | C_0805_2012Metric_Pad1.18x1.45mm_HandSolder | PG10-NRST pin 4 filter |
| C30 | 1 | 10u | C_0805_2012Metric_Pad1.18x1.45mm_HandSolder | X5R |
| C31 | 1 | 100n | C_0805_2012Metric_Pad1.18x1.45mm_HandSolder | U1 pin 8 |
| C32 | 1 | 820p | C_0805_2012Metric_Pad1.18x1.45mm_HandSolder | C0G |
| C33 | 1 | 10p (DNP) | C_0805_2012Metric_Pad1.18x1.45mm_HandSolder | Compensation, across R4 (tune) |
| C34 | 1 | 100n | C_0805_2012Metric_Pad1.18x1.45mm_HandSolder | U2 pin 8 |
| C35 | 1 | 10u | C_0805_2012Metric_Pad1.18x1.45mm_HandSolder | X5R >=10 V, series pair = single-fault DC block |
| C36 | 1 | 10u | C_0805_2012Metric_Pad1.18x1.45mm_HandSolder | X5R >=10 V |
| C37 | 1 | 100n | C_0805_2012Metric_Pad1.18x1.45mm_HandSolder | INA1 pin 8 |
| C38 | 1 | 1n | C_0805_2012Metric_Pad1.18x1.45mm_HandSolder | C0G |
| C39 | 1 | 1n | C_0805_2012Metric_Pad1.18x1.45mm_HandSolder | C0G |
| D1 | 1 | MBRS320T1G | D_SMC | Reverse-polarity, 3 A 20 V Schottky |
| D2 | 1 | SMBJ6.8A | D_SMB | Unidirectional TVS (zener symbol: K=+5V) |
| D3 | 1 | BAT54S | SOT-23 | Input clamp; BAV199 if leakage matters |
| D4 | 1 | BAT54S | SOT-23 | Input clamp; BAV199 if leakage matters |
| D5 | 1 | BAT54S | SOT-23 | Schottky clamp to +3V3A/GND |
| D6 | 1 | BAT54S | SOT-23 | Schottky clamp to +3V3A/GND |
| F1 | 1 | PTC 3A hold | Fuse_1812_4532Metric | Size for Pi + board load |
| FB1 | 1 | >=3A ferrite | L_1206_3216Metric | High-current bead, DCR < 50 mOhm |
| FB2 | 1 | 600R@100MHz | L_0603_1608Metric |  |
| INA1 | 1 | AD8226BRZ | SOIC-8_3.9x4.9mm_P1.27mm | AD8421 symbol (same 8-pin assignment); AD8226 PINOUT NOT VERIFIED |
| J1 | 1 | 5V_IN | TerminalBlock_Phoenix_MKDS-1,5-2-5.08_1x02_P5.08mm_Horizontal | 5 V input, 5.08 mm |
| J2 | 1 | ELECTRODES | TerminalBlock_Phoenix_MKDS-1,5-4-5.08_1x04_P5.08mm_Horizontal | 1=I+ 2=V+ 3=V- 4=I- |
| J3 | 1 | 5V_PI | TerminalBlock_Phoenix_MKDS-1,5-2-5.08_1x02_P5.08mm_Horizontal | 5 V to Raspberry Pi |
| J4 | 1 | SWD | PinHeader_1x05_P2.54mm_Vertical | 1=3V3 2=SWCLK 3=GND 4=SWDIO 5=NRST |
| J5 | 1 | UART_PI | PinHeader_1x03_P2.54mm_Vertical | 1=TX(PA9) 2=RX(PA10) 3=GND, 3.3 V logic |
| R1 | 1 | 4.7k | R_0805_2012Metric_Pad1.20x1.40mm_HandSolder | 0.1% 25ppm |
| R2 | 1 | 4.7k | R_0805_2012Metric_Pad1.20x1.40mm_HandSolder | 0.1% 25ppm |
| R3 | 1 | 4.7k | R_0805_2012Metric_Pad1.20x1.40mm_HandSolder | 0.1% 25ppm |
| R4 | 1 | 4.7k | R_0805_2012Metric_Pad1.20x1.40mm_HandSolder | 0.1% 25ppm |
| R5 | 1 | 10k | R_0805_2012Metric_Pad1.20x1.40mm_HandSolder |  |
| R6 | 1 | 10k | R_0805_2012Metric_Pad1.20x1.40mm_HandSolder |  |
| R7 | 1 | 1k | R_0805_2012Metric_Pad1.20x1.40mm_HandSolder |  |
| R8 | 1 | 47k | R_0805_2012Metric_Pad1.20x1.40mm_HandSolder | DC bleed: Howland has no DC load through C35/C36 |
| R9 | 1 | 1k | R_0805_2012Metric_Pad1.20x1.40mm_HandSolder | Rref 0.1% 25ppm |
| R10 | 1 | 1k | R_0805_2012Metric_Pad1.20x1.40mm_HandSolder |  |
| R11 | 1 | 1k | R_0805_2012Metric_Pad1.20x1.40mm_HandSolder |  |
| R12 | 1 | 1M | R_0805_2012Metric_Pad1.20x1.40mm_HandSolder |  |
| R13 | 1 | 1M | R_0805_2012Metric_Pad1.20x1.40mm_HandSolder |  |
| R14 | 1 | 24.9k | R_0805_2012Metric_Pad1.20x1.40mm_HandSolder | RG 0.1% |
| R15 | 1 | 100R | R_0805_2012Metric_Pad1.20x1.40mm_HandSolder |  |
| R16 | 1 | 10k | R_0805_2012Metric_Pad1.20x1.40mm_HandSolder | Rf |
| R17 | 1 | 4.99k | R_0805_2012Metric_Pad1.20x1.40mm_HandSolder | Rg (5k requested) |
| R18 | 1 | 100R | R_0805_2012Metric_Pad1.20x1.40mm_HandSolder |  |
| R20 | 1 | 10k | R_0805_2012Metric_Pad1.20x1.40mm_HandSolder | PB8-BOOT0 pin 31 pulldown |
| SW1 | 1 | RESET | SW_SPST_TL3342 |  |
| TP1 | 1 | VIN_BUF | TestPoint_Pad_D1.5mm | Test pad |
| TP2 | 1 | VL | TestPoint_Pad_D1.5mm | Test pad |
| TP3 | 1 | VA | TestPoint_Pad_D1.5mm | Test pad |
| U1 | 1 | MCP6022 | SOIC-8_3.9x4.9mm_P1.27mm |  |
| U2 | 1 | MCP6022 | SOIC-8_3.9x4.9mm_P1.27mm |  |
| U4 | 1 | AMS1117-3.3 | SOT-223-3_TabPin2 |  |
| U5 | 1 | STM32G431KBT6 | LQFP-32_7x7mm_P0.8mm |  |
| Y1 | 1 | 8MHz | Crystal_SMD_HC49-SD | Pick CL, then set C18/C19 |
