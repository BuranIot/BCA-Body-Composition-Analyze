#!/usr/bin/env python3
"""Generate the BIA front-end KiCad 10 project (single flat sheet, stock KiCad symbols only).

Plain-Python S-expression writer (no SKiDL/kiutils needed). Symbols are copied
from the installed KiCad libraries and flattened; every pin gets a short stub
and a net label / power symbol / no-connect.  Run:  python3 gen_bia.py
"""
import os, re, uuid, json, sys

LIB = '/usr/share/kicad/symbols'
OUT = os.path.dirname(os.path.abspath(__file__))
PROJ = 'BIA_FrontEnd'
G = 2.54
H = 1.27  # half grid: drawn-block coordinates are in these units

# ---------------------------------------------------------------- s-expr
def parse(text):
    toks = re.findall(r'"(?:\\.|[^"\\])*"|\(|\)|[^\s()"]+', text)
    stack = [[]]
    for t in toks:
        if t == '(':
            stack.append([])
        elif t == ')':
            v = stack.pop(); stack[-1].append(v)
        else:
            stack[-1].append(t)
    return stack[0][0]

def dump(e, ind=0):
    if not isinstance(e, list):
        return e
    if all(not isinstance(x, list) for x in e):
        return '(' + ' '.join(e) + ')'
    pad = '\t' * (ind + 1)
    head = [x for x in e if not isinstance(x, list)]
    body = [x for x in e if isinstance(x, list)]
    return '(' + ' '.join(head) + '\n' + '\n'.join(pad + dump(x, ind + 1) for x in body) + '\n' + '\t' * ind + ')'

def q(s): return '"' + str(s).replace('\\', '\\\\').replace('"', '\\"') + '"'
def uq(s): return s[1:-1] if s.startswith('"') else s
def kids(e, tag): return [x for x in e if isinstance(x, list) and x and x[0] == tag]
def kid(e, tag):
    k = kids(e, tag); return k[0] if k else None
def U(): return str(uuid.uuid4())
def f(v): return ('%.4f' % v).rstrip('0').rstrip('.') if abs(v) > 1e-9 else '0'

def strip(e): return e  # KiCad 10 output: keep every library token

_libcache = {}
def libfile(lib):
    if lib not in _libcache:
        _libcache[lib] = parse(open(f'{LIB}/{lib}.kicad_sym').read())
    return _libcache[lib]

def raw_sym(lib, name):
    for s in kids(libfile(lib), 'symbol'):
        if uq(s[1]) == name: return s
    raise KeyError(f'{lib}:{name}')

def flat_sym(lib, name):
    """Return a flattened copy of the symbol named 'lib:name' (resolves extends)."""
    s = raw_sym(lib, name)
    ext = kid(s, 'extends')
    if ext:
        parent = flat_sym(lib, uq(ext[1]))
        pname = uq(parent[1]).split(':', 1)[1]
        body = [x for x in parent[2:] if not (isinstance(x, list) and x[0] == 'property')]
        props = kids(s, 'property')
        have = {uq(p[1]) for p in props}
        props += [p for p in parent if isinstance(p, list) and p[0] == 'property' and uq(p[1]) == 'ki_locked' and 'ki_locked' not in have]
        # child keeps its own attributes (power, pin_names...) if it defines them
        out = [x for x in s[2:] if isinstance(x, list) and x[0] not in ('extends', 'property', 'symbol')]
        otags = {x[0] for x in out}
        res = ['symbol', q(f'{lib}:{name}')]
        for x in body:
            if isinstance(x, list) and x[0] == 'symbol':
                x = ['symbol', q(uq(x[1]).replace(pname, name, 1))] + x[2:]
                res.append(x)
            elif not (isinstance(x, list) and x[0] in otags):
                res.append(x)
        res[2:2] = out
        # put properties before sub-symbols
        subs = [x for x in res[2:] if isinstance(x, list) and x[0] == 'symbol']
        rest = [x for x in res[2:] if not (isinstance(x, list) and x[0] == 'symbol')]
        return strip(res[:2] + rest + props + subs)
    s = [s[0], q(f'{lib}:{name}')] + s[2:]
    return strip(s)

def sym_pins(sym, unit):
    """pins of a unit: list of dict(num,name,type,x,y,rot) in library coords (y up)."""
    name = uq(sym[1]).split(':', 1)[1]
    out = []
    for sub in kids(sym, 'symbol'):
        m = re.match(re.escape(name) + r'_(\d+)_(\d+)$', uq(sub[1]))
        if not m or int(m.group(2)) not in (0, 1) or int(m.group(1)) not in (0, unit): continue
        for p in kids(sub, 'pin'):
            at = kid(p, 'at')
            out.append(dict(num=uq(kid(p, 'number')[1]), name=uq(kid(p, 'name')[1]), type=p[1],
                            x=float(at[1]), y=float(at[2]), rot=int(float(at[3])) if len(at) > 3 else 0))
    return out

def n_units(sym):
    name = uq(sym[1]).split(':', 1)[1]
    us = [int(re.match(re.escape(name) + r'_(\d+)_', uq(s[1])).group(1)) for s in kids(sym, 'symbol')]
    return max(us) if us else 1

POWER = {'GND': ('power', 'GND'), '+3V3': ('power', '+3V3'), '+5V': ('power', '+5V'),
         '+3V3A': ('power', '+3V3'), '+5V_PI': ('power', '+5V')}  # net name comes from the Value field

# ---------------------------------------------------------------- footprints
FP = dict(R='Resistor_SMD:R_0603_1608Metric_Pad0.98x0.95mm_HandSolder', C='Capacitor_SMD:C_0603_1608Metric_Pad1.08x0.95mm_HandSolder',
          C0805='Capacitor_SMD:C_0805_2012Metric', CP470='Capacitor_SMD:CP_Elec_8x10',
          TANT='Capacitor_Tantalum_SMD:CP_EIA-3528-21_Kemet-B_HandSolder', FB='Inductor_SMD:L_0603_1608Metric_Pad1.05x0.95mm_HandSolder',
          FBPI='Inductor_SMD:L_1206_3216Metric_Pad1.22x1.90mm_HandSolder', PTC='Fuse:Fuse_1812_4532Metric_Pad1.30x3.40mm_HandSolder', SMC='Diode_SMD:D_SMC_Handsoldering',
          SMB='Diode_SMD:D_SMB_Handsoldering', SOT23='Package_TO_SOT_SMD:SOT-23_Handsoldering', SOT223='Package_TO_SOT_SMD:SOT-223-3_TabPin2',
          SOIC8='Package_SO:SOIC-8_3.9x4.9mm_P1.27mm', LQFP32='Package_QFP:LQFP-32_7x7mm_P0.8mm',
          TB2='TerminalBlock_Phoenix:TerminalBlock_Phoenix_MKDS-1,5-2-5.08_1x02_P5.08mm_Horizontal',
          TB4='TerminalBlock_Phoenix:TerminalBlock_Phoenix_MKDS-1,5-4-5.08_1x04_P5.08mm_Horizontal',
          H3='Connector_PinHeader_2.54mm:PinHeader_1x03_P2.54mm_Vertical',
          H5='Connector_PinHeader_2.54mm:PinHeader_1x05_P2.54mm_Vertical',
          XTAL='Crystal:Crystal_SMD_HC49-SD_HandSoldering', SW='Button_Switch_SMD:SW_SPST_TL3342', TP='TestPoint:TestPoint_Pad_D1.5mm')

# ---------------------------------------------------------------- circuit description
# P(ref, 'Lib:Sym', value, footprint, {pin: net}, unit=, rot=, dnp=, notes=)
class P:
    def __init__(s, ref, sym, value, fp, conns, unit=1, rot=None, dnp=False, notes=''):
        s.ref, s.sym, s.value, s.fp, s.conns, s.unit, s.rot, s.dnp, s.notes = ref, sym, value, fp, conns, unit, rot, dnp, notes

def R(ref, val, a, b, notes='', fp='R'): return P(ref, 'Device:R', val, FP[fp], {'1': a, '2': b}, notes=notes)
def C(ref, val, a, b, notes='', fp='C', dnp=False): return P(ref, 'Device:C', val, FP[fp], {'1': a, '2': b}, notes=notes, dnp=dnp)
def CP(ref, val, a, b, fp, notes=''): return P(ref, 'Device:C_Polarized', val, FP[fp], {'1': a, '2': b}, notes=notes)
def TP(ref, net): return P(ref, 'Connector:TestPoint', net, FP['TP'], {'1': net}, notes='Test pad')
# Drawn blocks: parts {(ref, unit): (x, y, rot, pins wired by hand)} in 1.27 mm units; wires are
# polylines of 'REF.pin' or (x, y). Pins not listed as wired get the usual stub + label/power symbol.
IN5V_DRAW = dict(size=(46, 26), parts={
    ('J1', 1): (-4, 14, 180, {'1'}), ('F1', 1): (11, 14, 90, {'1', '2'}), ('D1', 1): (22, 14, 180, {'1', '2'}),
    ('D2', 1): (29, 19, 270, {'1'}), ('C1', 1): (34, 19, 0, {'1'}), ('#FLG01', 1): (37, 10, 0, {'1'})},
    wires=[['J1.1', 'F1.1'], ['F1.2', 'D1.2'], ['D1.1', (42, 14), (42, 10)], [(29, 14), 'D2.1'], [(34, 14), 'C1.1'],
           [(37, 14), '#FLG01.1']],
    labels=[('VIN_RAW', 1, 14), ('VIN_F', 14, 14)],
    pwr=[('+5V', 42, 10)])

PI_DRAW = dict(size=(32, 26), parts={
    ('FB1', 1): (9, 14, 90, {'1', '2'}), ('C2', 1): (14, 19, 0, {'1'}), ('#FLG03', 1): (18, 10, 0, {'1'}),
    ('J3', 1): (28, 14, 0, {'1'})},
    wires=[[(4, 10), (4, 14), 'FB1.1'], ['FB1.2', 'J3.1'], [(14, 14), 'C2.1'], [(18, 14), '#FLG03.1'], [(21, 14), (21, 10)]],
    pwr=[('+5V', 4, 10), ('+5V_PI', 21, 10)])

LDO_DRAW = dict(size=(32, 26), parts={
    ('C3', 1): (7, 19, 0, {'1'}), ('U4', 1): (16, 14, 0, {'2', '3'}), ('C4', 1): (25, 19, 0, {'1'})},
    wires=[[(4, 10), (4, 14), 'U4.3'], [(7, 14), 'C3.1'], ['U4.2', (28, 14), (28, 10)], [(25, 14), 'C4.1']],
    pwr=[('+5V', 4, 10), ('+3V3', 28, 10)])

FB3V3A_DRAW = dict(size=(33, 26), parts={
    ('FB2', 1): (9, 14, 90, {'1', '2'}), ('C5', 1): (16, 19, 0, {'1'}), ('C6', 1): (21, 19, 0, {'1'}),
    ('#FLG04', 1): (25, 10, 0, {'1'})},
    wires=[[(4, 10), (4, 14), 'FB2.1'], ['FB2.2', (29, 14), (29, 10)], [(16, 14), 'C5.1'], [(21, 14), 'C6.1'],
           [(25, 14), '#FLG04.1']],
    pwr=[('+3V3', 4, 10), ('+3V3A', 29, 10)])

power = [
    ('Input 5 V: PTC, reverse Schottky, TVS, bulk', [
        P('J1', 'Connector:Screw_Terminal_01x02', '5V_IN', FP['TB2'], {'1': 'VIN_RAW', '2': 'GND'}, notes='5 V input, 5.08 mm'),
        P('F1', 'Device:Polyfuse', 'PTC 3A hold', FP['PTC'], {'1': 'VIN_RAW', '2': 'VIN_F'}, notes='Size for Pi + board load'),
        P('D1', 'Device:D_Schottky', 'SS54', FP['SMC'], {'1': '+5V', '2': 'VIN_F'}, notes='Reverse-polarity, 5 A Schottky'),
        P('D2', 'Device:D_Zener', 'SMBJ5.0A', FP['SMB'], {'1': '+5V', '2': 'GND'}, notes='Unidirectional TVS (zener symbol: K=+5V)'),
        CP('C1', '470u/10V', '+5V', 'GND', 'CP470', 'Bulk +5V'),
        P('#FLG01', 'power:PWR_FLAG', 'PWR_FLAG', '', {'1': '+5V'}),
        P('#FLG02', 'power:PWR_FLAG', 'PWR_FLAG', '', {'1': 'GND'}),
    ], IN5V_DRAW),
    ('5 V out to Raspberry Pi (own ferrite + bulk, thick traces)', [
        P('FB1', 'Device:FerriteBead_Small', '>=3A ferrite', FP['FBPI'], {'1': '+5V', '2': '+5V_PI'}, notes='High-current bead, DCR < 50 mOhm'),
        CP('C2', '470u/10V', '+5V_PI', 'GND', 'CP470', 'Bulk at Pi connector'),
        P('J3', 'Connector:Screw_Terminal_01x02', '5V_PI', FP['TB2'], {'1': '+5V_PI', '2': 'GND'}, notes='5 V to Raspberry Pi'),
        P('#FLG03', 'power:PWR_FLAG', 'PWR_FLAG', '', {'1': '+5V_PI'}),
    ], PI_DRAW),
    ('LDO +5V -> +3V3 (digital)', [
        P('U4', 'Regulator_Linear:AMS1117-3.3', 'AMS1117-3.3', FP['SOT223'], {'1': 'GND', '2': '+3V3', '3': '+5V'}),
        C('C3', '10u', '+5V', 'GND', 'LDO input, X5R 10 V'),
        CP('C4', '22u', '+3V3', 'GND', 'TANT', 'LDO output, tantalum per AMS1117 datasheet'),
    ], LDO_DRAW),
    ('+3V3 -> ferrite -> +3V3A (analog)', [
        P('FB2', 'Device:FerriteBead_Small', '600R@100MHz', FP['FB'], {'1': '+3V3', '2': '+3V3A'}),
        C('C5', '10u', '+3V3A', 'GND', 'X5R 10 V'),
        C('C6', '100n', '+3V3A', 'GND'),
        P('#FLG04', 'power:PWR_FLAG', 'PWR_FLAG', '', {'1': '+3V3A'}),
    ], FB3V3A_DRAW),
]

mcu_conn = {  # LQFP32 pin numbers, checked against DS12589 Rev 6 Fig. 6 + Table 13
    '1': '+3V3', '2': 'OSC_IN', '3': 'OSC_OUT', '4': 'NRST', '14': 'GND', '15': '+3V3A',
    '5': 'ADC_BODY', '6': 'ADC_CUR', '9': 'DAC_OUT', '19': 'UART_TX', '20': 'UART_RX',
    '23': 'SWDIO', '24': 'SWCLK', '31': 'BOOT0',
    '16': 'GND', '32': 'GND', '17': '+3V3'}
mcu_names = {'1': 'VDD', '2': 'PF0', '3': 'PF1', '4': 'PG10', '14': 'VSSA', '15': 'VDDA', '5': 'PA0', '6': 'PA1',
             '9': 'PA4', '19': 'PA9', '20': 'PA10', '23': 'PA13', '24': 'PA14', '31': 'PB8',
             '16': 'VSS', '32': 'VSS', '17': 'VDD'}

mcu = [
    ('STM32G431KBT6', [P('U5', 'MCU_ST_STM32G4:STM32G431KBTx', 'STM32G431KBT6', FP['LQFP32'], mcu_conn)]),
    ('Decoupling (DS12589 Fig.16: 100n per VDD + 4.7u; VDDA 10n + 1u; VREF+ 100n + 1u, same pin on LQFP32)', [
        C('C10', '100n', '+3V3', 'GND', 'VDD pin 1'), C('C11', '100n', '+3V3', 'GND', 'VDD pin 17'),
        C('C14', '4.7u', '+3V3', 'GND', 'VDD pin 17 bulk'),
        C('C15', '100n', '+3V3A', 'GND', 'VDDA/VREF+ pin 15'),
        C('C16', '10n', '+3V3A', 'GND', 'VDDA/VREF+ pin 15'), C('C17', '1u', '+3V3A', 'GND', 'VDDA/VREF+ pin 15'),
    ]),
    ('8 MHz HSE', [
        P('Y1', 'Device:Crystal', '8MHz', FP['XTAL'], {'1': 'OSC_IN', '2': 'OSC_OUT'}, rot=90, notes='Pick CL, then set C18/C19'),
        C('C18', '20p', 'OSC_IN', 'GND', 'C0G, = 2*(CL - Cstray)'), C('C19', '20p', 'OSC_OUT', 'GND', 'C0G'),
    ]),
    ('Reset / BOOT0', [
        P('SW1', 'Switch:SW_Push', 'RESET', FP['SW'], {'1': 'NRST', '2': 'GND'}),
        C('C20', '100n', 'NRST', 'GND', 'PG10-NRST pin 4 filter'),
        R('R20', '10k', 'BOOT0', 'GND', 'PB8-BOOT0 pin 31 pulldown'),
    ]),
    ('SWD + UART to Pi', [
        P('J4', 'Connector_Generic:Conn_01x05', 'SWD', FP['H5'], {'1': '+3V3', '2': 'SWCLK', '3': 'GND', '4': 'SWDIO', '5': 'NRST'}, notes='1=3V3 2=SWCLK 3=GND 4=SWDIO 5=NRST'),
        P('J5', 'Connector_Generic:Conn_01x03', 'UART_PI', FP['H3'], {'1': 'UART_TX', '2': 'UART_RX', '3': 'GND'}, notes='1=TX(PA9) 2=RX(PA10) 3=GND, 3.3 V logic'),
    ]),
]

def oa(ref, unit, inp, inn, out, value='MCP6022', notes=''):
    pins = {1: ('3', '2', '1'), 2: ('5', '6', '7')}[unit]
    return P(ref, 'Amplifier_Operational:MCP6022', value, FP['SOIC8'], dict(zip(pins, (inp, inn, out))), unit=unit, notes=notes)
def oa_pwr(ref): return P(ref, 'Amplifier_Operational:MCP6022', 'MCP6022', FP['SOIC8'], {'8': '+3V3A', '4': 'GND'}, unit=3)

# BAT54S: 1=A (lower diode, to GND), 2=K (upper diode, to +3V3A), 3=COM (signal)
def bat(ref, net, notes='Schottky clamp to +3V3A/GND'): return P(ref, 'Diode:BAT54S', 'BAT54S', FP['SOT23'], {'1': 'GND', '2': '+3V3A', '3': net}, notes=notes)

VMID_DRAW = dict(size=(44, 26), parts={
    ('R5', 1): (8, 10, 0, {'2'}), ('R6', 1): (8, 19, 0, {'1'}), ('C30', 1): (14, 19, 0, {'1'}),
    ('U1', 1): (30, 16, 0, {'1', '2', '3'})},
    wires=[['R5.2', (8, 14), 'R6.1'], [(8, 14), (14, 14), 'C30.1'], [(14, 14), 'U1.3'],
           ['U1.2', (23, 18), (23, 21), (39, 21), (39, 16)], ['U1.1', (42, 16)]],
    labels=[('VMID_DIV', 15, 14), ('VMID', 42, 16)])

DAC_DRAW = dict(size=(46, 34), parts={
    ('R7', 1): (8, 20, 90, {'2'}), ('C32', 1): (14, 25, 0, {'1'}), ('U1', 2): (28, 22, 0, {'5', '6', '7'}),
    ('TP1', 1): (42, 22, 0, {'1'})},
    wires=[['R7.2', 'U1.5'], [(14, 20), 'C32.1'], ['U1.6', (21, 24), (21, 31), (37, 31), (37, 22)], ['U1.7', 'TP1.1']],
    labels=[('DAC_RC', 15, 20), ('VIN_BUF', 38, 22)])

HOWLAND_DRAW = dict(size=(58, 50), parts={
    ('R1', 1): (20, 18, 90, {'2'}), ('R2', 1): (37, 8, 270, {'1', '2'}), ('R4', 1): (37, 30, 270, {'1', '2'}),
    ('C33', 1): (37, 36, 270, {'1', '2'}), ('R3', 1): (34, 43, 180, {'2'}), ('R8', 1): (26, 25, 0, {'1'}),
    ('U2', 1): (40, 20, 0, {'1', '2', '3'}), ('TP2', 1): (24, 14, 0, {'1'}), ('TP3', 1): (55, 20, 0, {'1'})},
    wires=[['R1.2', 'U2.3'], [(24, 18), 'TP2.1'], [(26, 18), 'R8.1'], [(30, 18), (30, 8), 'R2.2'],
           ['R2.1', (50, 8), (50, 36), 'C33.1'], ['U2.1', (50, 20), 'TP3.1'], ['R4.1', (50, 30)], ['U2.2', 'R3.2']],
    labels=[('VL', 31, 18), ('VA', 51, 20), ('HW_N', 34, 26)])

INA_DRAW = dict(size=(80, 46), parts={
    ('R11', 1): (8, 20, 90, {'2'}), ('R13', 1): (14, 14, 180, {'1'}), ('D4', 1): (28, 6, 0, {'3'}),
    ('R10', 1): (8, 28, 90, {'2'}), ('R12', 1): (14, 34, 0, {'1'}), ('D3', 1): (28, 42, 180, {'3'}),
    ('INA1', 1): (40, 24, 0, {'1', '2', '3', '4', '7'}), ('R14', 1): (30, 24, 180, {'1', '2'}),
    ('R15', 1): (56, 24, 90, {'1', '2'}), ('C38', 1): (64, 29, 0, {'1'}), ('D5', 1): (68, 16, 0, {'3'})},
    wires=[['R11.2', 'INA1.1'], [(14, 20), 'R13.1'], [(28, 20), 'D4.3'],
           ['R10.2', 'INA1.4'], [(14, 28), 'R12.1'], [(28, 28), 'D3.3'],
           ['INA1.2', (32, 22), (32, 21), 'R14.2'], ['INA1.3', (32, 26), (32, 27), 'R14.1'],
           ['INA1.7', 'R15.1'], ['R15.2', (72, 24)], [(64, 24), 'C38.1'], [(68, 24), 'D5.3']],
    labels=[('INA_N', 17, 20), ('INA_P', 17, 28), ('ADC_BODY', 72, 24)])

CUR_DRAW = dict(size=(52, 40), parts={
    ('U2', 2): (20, 20, 0, {'6', '7'}), ('R16', 1): (20, 28, 270, {'1', '2'}), ('R17', 1): (12, 34, 0, {'1'}),
    ('R18', 1): (36, 20, 90, {'1', '2'}), ('C39', 1): (44, 25, 0, {'1'})},
    wires=[['U2.6', (12, 22), 'R17.1'], [(12, 28), 'R16.2'], ['U2.7', 'R18.1'], [(30, 20), (30, 28), 'R16.1'],
           ['R18.2', (49, 20)], [(44, 20), 'C39.1']],
    labels=[('CUR_N', 12, 25), ('CUR_OUT', 30, 24), ('ADC_CUR', 49, 20)])

analog = [
    ('1. VMID = 1.65 V (U1A buffer)', [
        R('R5', '10k', '+3V3A', 'VMID_DIV'), R('R6', '10k', 'VMID_DIV', 'GND'),
        C('C30', '10u', 'VMID_DIV', 'GND', 'X5R'),
        oa('U1', 1, 'VMID_DIV', 'VMID', 'VMID'),
        oa_pwr('U1'), C('C31', '100n', '+3V3A', 'GND', 'U1 pin 8'),
    ], VMID_DRAW),
    ('2. DAC -> RC LPF (fc~194 kHz) -> U1B', [
        R('R7', '1k', 'DAC_OUT', 'DAC_RC'), C('C32', '820p', 'DAC_RC', 'GND', 'C0G'),
        oa('U1', 2, 'DAC_RC', 'VIN_BUF', 'VIN_BUF'),
        TP('TP1', 'VIN_BUF'),
    ], DAC_DRAW),
    ('3. Howland current source (U2A), 200 uA pk = 0.94 V pk / 4.7k', [
        R('R1', '4.7k', 'VIN_BUF', 'VL', '0.1% 25ppm'), R('R2', '4.7k', 'VA', 'VL', '0.1% 25ppm'),
        R('R3', '4.7k', 'VMID', 'HW_N', '0.1% 25ppm'), R('R4', '4.7k', 'VA', 'HW_N', '0.1% 25ppm'),
        C('C33', '10p', 'VA', 'HW_N', 'Compensation, across R4 (tune)', dnp=True),
        R('R8', '47k', 'VL', 'VMID', 'DC bleed: Howland has no DC load through C35/C36'),
        oa('U2', 1, 'VL', 'HW_N', 'VA'),
        oa_pwr('U2'), C('C34', '100n', '+3V3A', 'GND', 'U2 pin 8'),
        TP('TP2', 'VL'), TP('TP3', 'VA'),
    ], HOWLAND_DRAW),
    ('4/5. Patient path + J2 electrodes', [
        C('C35', '10u', 'VL', 'IP_MID', 'X5R >=10 V, series pair = single-fault DC block', fp='C'),
        C('C36', '10u', 'IP_MID', 'ELEC_IP', 'X5R >=10 V', fp='C'),
        P('J2', 'Connector_Generic:Conn_01x04', 'ELECTRODES', FP['TB4'],
          {'1': 'ELEC_IP', '2': 'ELEC_VP', '3': 'ELEC_VN', '4': 'RREF_TOP'}, notes='1=I+ 2=V+ 3=V- 4=I-'),
        R('R9', '1k', 'RREF_TOP', 'VMID', 'Rref 0.1% 25ppm'),
    ]),
    ('6. Body voltage: INA1 AD8226, G = 1+49.4k/24.9k = 2.98', [
        R('R10', '1k', 'ELEC_VP', 'INA_P'), R('R11', '1k', 'ELEC_VN', 'INA_N'),
        R('R12', '1M', 'INA_P', 'VMID'), R('R13', '1M', 'INA_N', 'VMID'),
        'BAV_P', 'BAV_N',
        P('INA1', 'Amplifier_Instrumentation:AD8421BRZ', 'AD8226BRZ', FP['SOIC8'],
          {'4': 'INA_P', '1': 'INA_N', '3': 'RG_A', '2': 'RG_B', '8': '+3V3A', '5': 'GND', '6': 'VMID', '7': 'INA_OUT'},
          notes='AD8421 symbol (same 8-pin assignment); AD8226 PINOUT NOT VERIFIED'),
        R('R14', '24.9k', 'RG_A', 'RG_B', 'RG 0.1%'),
        C('C37', '100n', '+3V3A', 'GND', 'INA1 pin 8'),
        R('R15', '100R', 'INA_OUT', 'ADC_BODY'), C('C38', '1n', 'ADC_BODY', 'GND', 'C0G'),
        'BAT_V',
    ], INA_DRAW),
    ('7. Current channel: U2B, G = 1+10k/4.99k = 3.0', [
        oa('U2', 2, 'RREF_TOP', 'CUR_N', 'CUR_OUT'),
        R('R16', '10k', 'CUR_OUT', 'CUR_N', 'Rf'), R('R17', '4.99k', 'CUR_N', 'VMID', 'Rg (5k requested)'),
        R('R18', '100R', 'CUR_OUT', 'ADC_CUR'), C('C39', '1n', 'ADC_CUR', 'GND', 'C0G'),
        'BAT_I',
    ], CUR_DRAW),
]


# ---------------------------------------------------------------- emit
SYMCACHE = {}
def getsym(libid):
    if libid not in SYMCACHE:
        lib, name = libid.split(':', 1)
        SYMCACHE[libid] = flat_sym(lib, name)
    return SYMCACHE[libid]

def xf(x, y, rot):
    """library (y-up) offset -> sheet offset (y-down) for symbol rotation rot (CCW)."""
    c, s = {0: (1, 0), 90: (0, 1), 180: (-1, 0), 270: (0, -1)}[rot]
    return x * c - y * s, -(x * s + y * c)

OUTDIR = {0: (-1, 0), 90: (0, -1), 180: (1, 0), 270: (0, 1)}  # lib pin angle -> outward dir (lib coords)

class Sheet:
    def __init__(s, name, root_uuid, sheet_uuid):
        s.name, s.root, s.suid, s.items, s.used = name, root_uuid, sheet_uuid, [], set()
        s.pwr_n = 0
        s.segs, s.pinpts, s.pinpos = [], [], {}
        s.netpins = {}  # for self-check

    def text(s, x, y, t, size=2.0):
        s.items.append(['text', q(t), ['exclude_from_sim', 'no'], ['at', f(x), f(y), '0'],
                        ['effects', ['font', ['size', f(size), f(size)], ['bold', 'yes']], ['justify', 'left', 'bottom']], ['uuid', q(U())]])

    def instance(s, libid, ref, value, fp, x, y, rot, unit, dnp=False, notes='', pins=None):
        sym = getsym(libid); s.used.add(libid)
        e = ['symbol', ['lib_id', q(libid)], ['at', f(x), f(y), str(rot)], ['unit', str(unit)], ['body_style', '1'],
             ['exclude_from_sim', 'no'], ['in_bom', 'no' if ref.startswith('#') else 'yes'],
             ['on_board', 'no' if ref.startswith('#') else 'yes'],
             ['in_pos_files', 'no' if ref.startswith('#') else 'yes'], ['dnp', 'yes' if dnp else 'no'],
             # stable UUIDs keep the PCB footprints linked to their symbols across regenerations
             ['uuid', q(U() if ref.startswith('#') else uuid.uuid5(uuid.NAMESPACE_URL, f'bia/{ref}/{unit}'))]]
        for p in kids(sym, 'property'):
            k = uq(p[1]); v = {'Reference': ref, 'Value': value, 'Footprint': fp}.get(k, uq(p[2]))
            if k in ('Description',) or k.startswith('ki_'): continue
            at = kid(p, 'at'); dx, dy = xf(float(at[1]), float(at[2]), rot)
            pr = ['property', q(k), q(v), ['at', f(x + dx), f(y + dy), at[3] if len(at) > 3 else '0'], kid(p, 'effects')]
            if kid(p, 'hide') or k in ('Footprint', 'Datasheet'):
                pr.append(['hide', 'yes'])
            if ref.startswith('#') and k == 'Reference':
                pr[-1] = ['effects', ['font', ['size', '1.27', '1.27']], ['hide', 'yes']]
            e.append(pr)
        if notes:
            e.append(['property', q('Notes'), q(notes), ['at', f(x), f(y), '0'], ['effects', ['font', ['size', '1.27', '1.27']], ['hide', 'yes']]])
        for p in (pins or sym_pins(sym, unit)):
            e.append(['pin', q(p['num']), ['uuid', q(U())]])
        e.append(['instances', ['project', q(PROJ), ['path', q(f'/{s.root}/{s.suid}' if s.suid else f'/{s.root}'),
                                                       ['reference', q(ref)], ['unit', str(unit)]]]])
        s.items.append(e)

    def wire(s, x1, y1, x2, y2):
        assert x1 == x2 or y1 == y2, 'wires must be orthogonal'
        s.segs.append((round(x1, 2), round(y1, 2), round(x2, 2), round(y2, 2)))

    def emit_wires(s):
        """split segments wherever another endpoint or a pin sits on them, then add junction dots."""
        pts = {(a, b) for x1, y1, x2, y2 in s.segs for a, b in ((x1, y1), (x2, y2))} | set(s.pinpts)
        def inside(p, g):
            x1, y1, x2, y2 = g
            return (x1 == x2 == p[0] and min(y1, y2) < p[1] < max(y1, y2)) or (y1 == y2 == p[1] and min(x1, x2) < p[0] < max(x1, x2))
        segs = []
        for g in s.segs:
            cut = sorted([(g[0], g[1]), (g[2], g[3])] + [p for p in pts if inside(p, g)])
            segs += [(a[0], a[1], b[0], b[1]) for a, b in zip(cut, cut[1:])]
        deg = {}
        for x1, y1, x2, y2 in segs:
            for k in ((x1, y1), (x2, y2)): deg[k] = deg.get(k, 0) + 1
        for k in s.pinpts:
            if k in deg: deg[k] += 1
        for x1, y1, x2, y2 in segs:
            s.items.append(['wire', ['pts', ['xy', f(x1), f(y1)], ['xy', f(x2), f(y2)]], ['stroke', ['width', '0'], ['type', 'default']], ['uuid', q(U())]])
        for (x, y), n in deg.items():
            if n >= 3:
                s.items.append(['junction', ['at', f(x), f(y)], ['diameter', '0'], ['color', '0', '0', '0', '0'], ['uuid', q(U())]])

    def attach(s, net, x, y, d):
        """net at stub end (x,y); d = outward direction in sheet coords."""
        if net in POWER:
            lib, nm = POWER[net]; s.pwr_n += 1
            gnd = net == 'GND'
            body = (0, 1) if gnd else (0, -1)  # rot 0 body direction (sheet coords)
            rot = next(r for r in (0, 90, 180, 270) if (lambda c, sn: (round(body[0] * c + body[1] * sn), round(-body[0] * sn + body[1] * c)))(*{0: (1, 0), 90: (0, 1), 180: (-1, 0), 270: (0, -1)}[r]) == d)
            s.instance(f'{lib}:{nm}', f'#PWR{s.name[0]}{s.pwr_n:02d}', net, '', x, y, rot, 1)
        else:
            ang = 180 if d == (-1, 0) else 0
            s.items.append(['label', q(net), ['at', f(x), f(y), str(ang)],
                            ['effects', ['font', ['size', '1.27', '1.27']], ['justify', 'right' if ang == 180 else 'left', 'bottom']], ['uuid', q(U())]])

    def place(s, part, x, y, rot=None, wired=()):
        sym = getsym(part.sym)
        pins = sym_pins(sym, part.unit)
        rot = part.rot if rot is None else rot
        if rot is None:  # 2-pin parts: horizontal unless one side is a rail
            rot = 0 if len(pins) != 2 or any(n in POWER for n in part.conns.values()) else 90
        nums = {p['num'] for p in pins}
        missing = nums - set(part.conns) - ({p['num'] for p in pins if part.ref.startswith('U5')} if part.ref == 'U5' else set())
        if part.ref != 'U5':
            assert not missing, f'{part.ref}: unconnected pins {missing}'
            assert set(part.conns) <= nums, f'{part.ref}: bad pins {set(part.conns) - nums}'
        if part.ref.startswith('#FLG'):
            s.instance(part.sym, part.ref, part.value, '', x, y, 0, 1, pins=pins)
            s.pinpos[f'{part.ref}.1'] = (round(x, 2), round(y, 2)); s.pinpts.append(s.pinpos[f'{part.ref}.1'])
            if '1' not in wired:
                s.attach(part.conns['1'], x, y, (0, 1))
            return
        s.instance(part.sym, part.ref, part.value, part.fp, x, y, rot, part.unit, part.dnp, part.notes, pins)
        done = {}
        for p in pins:
            dx, dy = xf(p['x'], p['y'], rot)
            px, py = round((x + dx) / 1.27) * 1.27, round((y + dy) / 1.27) * 1.27
            key = (round(px, 2), round(py, 2))
            s.pinpos[f"{part.ref}.{p['num']}"] = key; s.pinpts.append(key)
            net = part.conns.get(p['num'], 'NC')
            s.netpins.setdefault(net, []).append(f"{part.ref}.{p['num']}")
            if key in done:  # stacked pins
                assert done[key] == net, f'{part.ref} stacked pin {p["num"]} conflict'
                continue
            done[key] = net
            if net == 'NC':
                s.items.append(['no_connect', ['at', f(px), f(py)], ['uuid', q(U())]]); continue
            if p['num'] in wired:  # drawn block wires this pin explicitly
                continue
            ox, oy = OUTDIR[p['rot'] % 360]
            odx, ody = xf(ox, oy, rot)
            d = (round(odx), round(ody))
            ex, ey = px + d[0] * G, py + d[1] * G
            s.wire(px, py, ex, ey)
            s.attach(net, ex, ey, d)

    def bbox(s, part):
        sym = getsym(part.sym)
        pins = sym_pins(sym, part.unit)
        rot = part.rot if part.rot is not None else (0 if len(pins) != 2 or any(n in POWER for n in part.conns.values()) else 90)
        pts = [xf(p['x'], p['y'], rot) for p in pins]
        xs = [p[0] for p in pts]; ys = [p[1] for p in pts]
        return min(xs) - 3, max(xs) + 3, min(ys) - 9, max(ys) + 9

    def layout(s, blocks, x0=25.4, y0=40.64, pagew=800, colh=150):
        """blocks flow left->right in bands; a tall block splits into sub-columns of <= colh mm."""
        x, y, bandh = x0, y0, 0
        for title, parts, *spec in blocks:
            spec = spec[0] if spec else None
            drawn = [p for p in parts if spec and (p.ref, p.unit) in spec['parts']]
            parts = [p for p in parts if p not in drawn]
            dw, dh = (spec['size'][0] * H + 20.32, spec['size'][1] * H) if spec else (0, 0)
            boxes = [s.bbox(p) for p in parts]
            cols, cur, h = [], [], 0
            for pb in zip(parts, boxes):
                ph = pb[1][3] - pb[1][2] + 5.08
                if cur and h + ph > colh:
                    cols.append(cur); cur, h = [], 0
                cur.append(pb); h += ph
            if cur: cols.append(cur)
            widths = [max(r - l for _, (l, r, t_, b_) in c) + 45.72 for c in cols]
            w = max(dw + sum(widths), len(title) * 2.0)
            if x + w > pagew and x > x0:
                x, y, bandh = x0, y + bandh + 25.4, 0
            s.text(x - 5.08, y - 10.16, title)
            if spec:
                s.draw(spec, drawn, x, y)
                bandh = max(bandh, dh)
            cx = x + dw
            for c, cw in zip(cols, widths):
                cy = y
                for part, (l, r, t_, b_) in c:
                    s.place(part, round((cx - l) / G) * G, round((cy - t_) / G) * G)
                    cy += b_ - t_ + 5.08
                bandh = max(bandh, cy - y)
                cx += cw
            x += w + 10.16
            s.maxx = max(getattr(s, 'maxx', 0), x)
        s.extent = y + bandh

    def draw(s, spec, parts, ox, oy):
        """hand-placed block: coordinates in 1.27 mm units relative to (ox, oy)."""
        ox, oy = round(ox / G) * G, round(oy / G) * G
        P_ = lambda a: s.pinpos[a] if isinstance(a, str) else (round(ox + a[0] * H, 2), round(oy + a[1] * H, 2))
        for part in parts:
            x, y, rot, wired = spec['parts'][(part.ref, part.unit)]
            s.place(part, ox + x * H, oy + y * H, rot, wired)
        for path in spec['wires']:
            pts = [P_(a) for a in path]
            for a, b in zip(pts, pts[1:]):
                assert a[0] == b[0] or a[1] == b[1], (path, a, b)
                s.wire(*a, *b)
        for net, x, y in spec.get('labels', []):
            X, Y = P_((x, y))
            s.items.append(['label', q(net), ['at', f(X), f(Y), '0'],
                            ['effects', ['font', ['size', '1.27', '1.27']], ['justify', 'left', 'bottom']], ['uuid', q(U())]])
        for net, x, y in spec.get('pwr', []):
            s.attach(net, *P_((x, y)), (0, -1) if net != 'GND' else (0, 1))

    def write(s, path, uid, title, root_extra=None):
        s.emit_wires()
        libs = [getsym(l) for l in sorted(s.used)]
        W, Ht = s.maxx, s.extent
        paper = next(n for n, (pw, ph) in [('A3', (420, 297)), ('A2', (594, 420)), ('A1', (841, 594)), ('A0', (1189, 841))]
                     if W < pw - 20 and Ht < ph - 40)
        doc = ['kicad_sch', ['version', '20260306'], ['generator', q('eeschema')], ['generator_version', q('10.0')],
               ['uuid', q(uid)], ['paper', q(paper)],
               ['title_block', ['title', q(title)], ['date', q('2026-11-07')], ['rev', q('A')], ['company', q('BIA analyzer')]],
               ['lib_symbols'] + libs] + s.items + (root_extra or []) + [['embedded_fonts', 'no']]
        open(path, 'w').write(dump(doc) + '\n')


def expand(blocks):
    out = []
    for t, parts, *spec in blocks:
        ps = []
        for p in parts:
            if p == 'BAV_P': p = bat('D3', 'INA_P', 'Input clamp; BAV199 if leakage matters')
            elif p == 'BAV_N': p = bat('D4', 'INA_N', 'Input clamp; BAV199 if leakage matters')
            elif p == 'BAT_V': p = bat('D5', 'ADC_BODY')
            elif p == 'BAT_I': p = bat('D6', 'ADC_CUR')
            ps.append(p)
        out.append((t, ps, *spec))
    return out


def check_mcu():
    sym = getsym('MCU_ST_STM32G4:STM32G431KBTx')
    pins = {p['num']: p['name'] for p in sym_pins(sym, 1)}
    assert len(pins) == 32
    for num, nm in mcu_names.items():
        assert pins[num] == nm, (num, pins[num], nm)
    for num in pins: mcu_conn.setdefault(num, 'NC')
    return pins


def main():
    root_uuid = str(uuid.uuid5(uuid.NAMESPACE_URL, 'bia/root'))
    mcu_pins = check_mcu()
    sh = Sheet('Root', root_uuid, None)
    sh.text(25.4, 15.24, 'BIA front end: 5/50/100 kHz, 200 uA pk, single 3.3 V analog rail, VMID = 1.65 V', 3)
    blocks = [(f'{sec}: {title}', *rest) for sec, bl in (('POWER', power), ('MCU', mcu), ('ANALOG', expand(analog)))
              for title, *rest in bl]
    sh.layout(blocks)
    sh.write(os.path.join(OUT, f'{PROJ}.kicad_sch'), root_uuid, 'BIA front end',
             [['sheet_instances', ['path', q('/'), ['page', q('1')]]]])
    pp = os.path.join(OUT, f'{PROJ}.kicad_pro')
    pro = json.load(open(pp)) if os.path.exists(pp) else {}  # keep board/net-class settings written by gen_pcb.py
    pro.update({'meta': {'filename': f'{PROJ}.kicad_pro', 'version': 3}, 'sheets': [[root_uuid, 'Root']]})
    json.dump(pro, open(pp, 'w'), indent=2)
    json.dump(sh.netpins, open(os.path.join(OUT, 'intended_nets.json'), 'w'), indent=1)
    print('ok; MCU pins verified:', {k: mcu_pins[k] for k in mcu_names})


if __name__ == '__main__':
    main()
