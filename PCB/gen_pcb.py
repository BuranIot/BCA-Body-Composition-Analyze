#!/usr/bin/env python3
"""Build the 2-layer BIA board from BIA_FrontEnd.net with KiCad's pcbnew API.

Places anchors (connectors, ICs) by hand and passives greedily next to what they
connect to, adds the outline, mounting holes, net classes and GND planes on both
layers, then exports a Specctra DSN for autorouting.  Routing is NOT done here.
Run: python3 gen_bia.py && kicad-cli sch export netlist -o BIA_FrontEnd.net BIA_FrontEnd.kicad_sch && python3 gen_pcb.py
"""
import json, math, os, re, sys
import pcbnew
from gen_bia import parse, kids, kid, uq

HERE = os.path.dirname(os.path.abspath(__file__))
PCB = os.path.join(HERE, 'BIA_FrontEnd.kicad_pcb')
PRO = os.path.join(HERE, 'BIA_FrontEnd.kicad_pro')
FPDIR = '/usr/share/kicad/footprints'
W, Hb = 100.0, 80.0          # board size, mm
OX, OY = 100.0, 50.0         # board top-left on the page
MM = pcbnew.FromMM
V = lambda x, y: pcbnew.VECTOR2I(MM(OX + x), MM(OY + y))

# Fixed parts: ref -> (x, y, rotation) in board mm. Connectors on the edges, power modules
# along the top, MCU on the right. Analog modules are laid out by MODULES below.
FIXED = {
    'J1': (6.17, 16.05, 90), 'J3': (8, 36, 90), 'J2': (34, 74, 180),
    'J4': (96, 18, 0), 'J5': (96, 47, 0), 'SW1': (84, 7, 0),
    'F1': (16.5, 16, 0), 'D1': (26.5, 16, 180), 'D2': (17.5, 10, 180), 'C1': (30, 7, 90),  # 5 V input (user layout)
    'U4': (47, 8, 0), 'C3': (44, 15, 0), 'C4': (50.5, 15, 0),                      # LDO
    'FB2': (59, 5, 0), 'C5': (59, 9, 0), 'C6': (59, 13, 0),                        # +3V3A filter
    'FB1': (18, 28, 0), 'C2': (20, 36, 0),                                         # Pi 5 V out
    'U5': (75, 29, 0), 'Y1': (59.5, 29, 90), 'C18': (52.5, 25, 0), 'C19': (52.5, 33, 0),  # MCU, crystal
    'C35': (46, 74, 0), 'C36': (51, 74, 0), 'R9': (56, 74, 0),                     # patient path by J2
}
# Silkscreen outline + label per module (assembly by module)
BOXES = [('5V IN', ['F1', 'D1', 'D2', 'C1']), ('LDO 3V3', ['U4', 'C3', 'C4']), ('3V3A', ['FB2', 'C5', 'C6']),
         ('PI 5V', ['FB1', 'C2']), ('XTAL', ['Y1', 'C18', 'C19']), ('PATIENT', ['C35', 'C36', 'R9'])]
# Analog modules, left to right in one band: (label, IC, small parts in schematic order, grid columns,
# larger parts (SOT-23 clamps), columns for those)
MODULES = [
    ('HOWLAND + I-SENSE  U2', 'U2', ['R1', 'R2', 'R3', 'R4', 'C33', 'R8', 'C34', 'TP2', 'TP3', 'R16', 'R17', 'R18', 'C39'], 4, ['D6'], 1),
    ('BODY VOLTAGE  INA1', 'INA1', ['R10', 'R11', 'R12', 'R13', 'R14', 'C37', 'R15', 'C38'], 3, ['D3', 'D4', 'D5'], 2),
    ('VMID + DAC BUF  U1', 'U1', ['R5', 'R6', 'C30', 'C31', 'R7', 'C32', 'TP1'], 3, [], 1),
]
BAND_Y = 43.0            # top of the analog band
CELL = (5.0, 4.0)        # grid pitch for 0603 / test pads (4 mm rows leave room for the reference text)
BIG = (7.0, 6.0)         # pitch for SOT-23 clamps
# MCU support parts sit in line with their pin (Notes give the pin for decoupling caps)
MCU_PIN = {'C20': '4', 'R20': '31'}
HOLES = [(3.5, 3.5), (W - 3.5, 3.5), (3.5, Hb - 3.5), (W - 3.5, Hb - 3.5)]
FANOUT = False  # locked GND fan-out under U5 for the autorouter; off while laying out by hand
GAP = 0.5      # half the free space kept between courtyards (1.0 mm: what the 0805 parts on the 5 mm grid leave)
POWER_NETS = {'GND', '+3V3', '+3V3A', '+5V', '+5V_PI'}

NETCLASSES = [  # name, track, clearance, via dia, via drill, net patterns
    ('Default', 0.25, 0.2, 0.6, 0.3, []),
    ('Power5V', 1.5, 0.2, 0.8, 0.4, ['+5V', '+5V_PI', '/VIN_RAW', '/VIN_F']),  # Pi current: up to ~3 A
    ('Rail3V3', 0.3, 0.2, 0.6, 0.3, ['+3V3', '+3V3A']),
    ('GND', 0.5, 0.2, 0.6, 0.3, ['GND']),
]


def read_netlist(path):
    n = parse(open(path).read())
    comps = []
    for c in kids(kid(n, 'components'), 'comp'):
        ref = uq(kid(c, 'ref')[1])
        fp = uq(kid(c, 'footprint')[1])
        ts = kid(c, 'tstamps')
        props = {uq(kid(p, 'name')[1]): (uq(kid(p, 'value')[1]) if kid(p, 'value') else '') for p in kids(c, 'property')}
        comps.append(dict(ref=ref, value=uq(kid(c, 'value')[1]), fp=fp, uuid=uq(ts[1]),
                          dnp='dnp' in props, notes=props.get('Notes', '')))
    nets = {}
    for net in kids(kid(n, 'nets'), 'net'):
        name = uq(kid(net, 'name')[1])
        for nd in kids(net, 'node'):
            nets[(uq(kid(nd, 'ref')[1]), uq(kid(nd, 'pin')[1]))] = name
    return comps, nets


def bbox(fp, margin=GAP):
    bb = fp.GetCourtyard(pcbnew.F_CrtYd).BBox() if fp.GetCourtyard(pcbnew.F_CrtYd).OutlineCount() else fp.GetBoundingBox(False)
    return (pcbnew.ToMM(bb.GetLeft()) - OX - margin, pcbnew.ToMM(bb.GetTop()) - OY - margin,
            pcbnew.ToMM(bb.GetRight()) - OX + margin, pcbnew.ToMM(bb.GetBottom()) - OY + margin)


def overlaps(a, b):
    return a[0] < b[2] and b[0] < a[2] and a[1] < b[3] and b[1] < a[3]


def main():
    comps, pinnet = read_netlist(os.path.join(HERE, 'BIA_FrontEnd.net'))
    board = pcbnew.NewBoard(PCB)
    board.GetDesignSettings().SetCopperLayerCount(2)

    netinfo = {}
    for name in sorted(set(pinnet.values())):
        if name.startswith('unconnected-'):
            continue
        ni = pcbnew.NETINFO_ITEM(board, name)
        board.Add(ni)
        netinfo[name] = ni

    fps = {}
    for c in comps:
        lib, name = c['fp'].split(':')
        fp = pcbnew.FootprintLoad(f'{FPDIR}/{lib}.pretty', name)
        assert fp, c['fp']
        fp.SetFPID(pcbnew.LIB_ID(lib, name))
        fp.SetReference(c['ref']); fp.SetValue(c['value'])
        fp.SetPath(pcbnew.KIID_PATH(f"/{c['uuid']}"))  # link to schematic symbol
        if c['dnp']:
            fp.SetDNP(True)
        for pad in fp.Pads():
            net = pinnet.get((c['ref'], pad.GetNumber()))
            if net in netinfo:
                pad.SetNet(netinfo[net])
        board.Add(fp)
        fps[c['ref']] = (fp, c)

    # ---- placement
    placed, boxes = [], []
    for hx, hy in HOLES:
        placed.append((hx - 3.5, hy - 3.5, hx + 3.5, hy + 3.5))

    def put(ref, x, y, rot=0, check=True, exact=False):
        fp = fps[ref][0]
        fp.SetOrientationDegrees(rot); fp.SetPosition(V(x, y) if exact else V(round(x * 2) / 2, round(y * 2) / 2))
        b = bbox(fp)
        if check:
            r = bbox(fp, 0)  # real courtyard must stay on the board
            assert r[0] >= 0 and r[1] >= 0 and r[2] <= W and r[3] <= Hb, f'{ref} off board {r}'
            # exact (hand-placed) parts only need courtyards that don't touch; generated ones keep the GAP
            hit = [p for p in placed if (overlaps(r, tuple(v + d for v, d in zip(p, (GAP, GAP, -GAP, -GAP)))) if exact else overlaps(b, p))]
            assert not hit, f'{ref} at {x},{y} bbox {b} overlaps {hit}'
        placed.append(b)
        return b

    for ref, (x, y, rot) in FIXED.items():
        put(ref, x, y, rot, exact=True)
    done = set(FIXED)

    # analog modules: IC on the left, small parts in a grid, clamps in rows below the grid
    x0 = 3.0
    for label, ic, small, cols, big, bcols in MODULES:
        icw = 7.5 + 2 * GAP
        rows = math.ceil(len(small) / cols)
        brows = math.ceil(len(big) / bcols) if big else 0
        h = max(5.5 + 2 * GAP, rows * CELL[1] + brows * BIG[1])
        gx = x0 + icw + 0.5
        bb = [put(ic, x0 + icw / 2, BAND_Y + h / 2)]
        for i, ref in enumerate(small):
            bb.append(put(ref, gx + (i % cols + 0.5) * CELL[0], BAND_Y + (i // cols + 0.5) * CELL[1]))
        for i, ref in enumerate(big):
            bb.append(put(ref, gx + (i % bcols + 0.5) * BIG[0], BAND_Y + rows * CELL[1] + (i // bcols + 0.5) * BIG[1]))
        boxes.append((label, [ic, *small, *big]))
        done |= {ic, *small, *big}
        x0 = max(b[2] for b in bb) + 2.0

    # MCU support parts: in line with their pin, axis perpendicular to that side, sliding along it if taken
    u5 = fps['U5'][0]
    cx, cy = pcbnew.ToMM(u5.GetPosition().x) - OX, pcbnew.ToMM(u5.GetPosition().y) - OY
    for c in comps:
        ref = c['ref']
        m = re.search(r'(?:VDD\S*|VBAT|VDDA) pin (\d+)', c['notes'])
        pin = MCU_PIN.get(ref) or (m.group(1) if m else None)
        if ref in done or not pin:
            continue
        pad = next(p for p in u5.Pads() if p.GetNumber() == pin)
        px, py = pcbnew.ToMM(pad.GetPosition().x) - OX, pcbnew.ToMM(pad.GetPosition().y) - OY
        horiz = abs(px - cx) > abs(py - cy)            # pad on the left/right side
        nx, ny = ((1 if px > cx else -1), 0) if horiz else (0, (1 if py > cy else -1))
        rot = 0 if horiz else 90
        for out in (4.5, 8.0):
            for k in (0, 1, -1, 2, -2, 3, -3, 4, -4):
                x = px + nx * out + (0 if horiz else k * 3.5)
                y = py + ny * out + (k * 3.5 if horiz else 0)
                fp = fps[ref][0]; fp.SetOrientationDegrees(rot); fp.SetPosition(V(round(x * 2) / 2, round(y * 2) / 2))
                b = bbox(fp)
                if not any(overlaps(b, p) for p in placed) and b[0] > 0.5 and b[1] > 0.5 and b[2] < W - 0.5 and b[3] < Hb - 0.5:
                    placed.append(b); done.add(ref); break
            if ref in done:
                break
        assert ref in done, f'no room for {ref} next to U5 pin {pin}'
    boxes.append(('MCU', [r for r in done if r == 'U5' or MCU_PIN.get(r) or
                          re.search(r'(?:VDD\S*|VBAT|VDDA) pin', fps[r][1]['notes'])]))
    boxes += BOXES

    # reference text that would fall off the board edge goes above the part instead
    for ref, (fp, _) in fps.items():
        tb = fp.Reference().GetBoundingBox()
        if pcbnew.ToMM(tb.GetBottom()) - OY > Hb - 0.5 or pcbnew.ToMM(tb.GetTop()) - OY < 0.5:
            b = bbox(fp, 0)
            fp.Reference().SetTextAngleDegrees(0)
            fp.Reference().SetPosition(V((b[0] + b[2]) / 2, b[1] - 1.0))

    def outline(ref):  # courtyard plus reference text, so module outlines never cut a label
        fp = fps[ref][0]
        c, tb = bbox(fp, 0), fp.Reference().GetBoundingBox()
        return (min(c[0], pcbnew.ToMM(tb.GetLeft()) - OX), min(c[1], pcbnew.ToMM(tb.GetTop()) - OY),
                max(c[2], pcbnew.ToMM(tb.GetRight()) - OX), max(c[3], pcbnew.ToMM(tb.GetBottom()) - OY))
    left = [c['ref'] for c in comps if c['ref'] not in done]
    assert not left, f'parts without a place: {left}'

    # module outlines + labels on the silkscreen
    for label, refs in boxes:
        bb = [outline(r) for r in refs]
        x1, y1 = min(b[0] for b in bb) - 0.3, min(b[1] for b in bb) - 0.3
        x2, y2 = max(b[2] for b in bb) + 0.3, max(b[3] for b in bb) + 0.3
        r = pcbnew.PCB_SHAPE(board, pcbnew.SHAPE_T_RECTANGLE)
        r.SetLayer(pcbnew.F_SilkS); r.SetWidth(MM(0.12)); r.SetStart(V(x1, y1)); r.SetEnd(V(x2, y2))
        board.Add(r)
        tx = pcbnew.PCB_TEXT(board)
        tx.SetText(label); tx.SetLayer(pcbnew.F_SilkS); tx.SetTextSize(pcbnew.VECTOR2I(MM(0.9), MM(0.9)))
        tx.SetTextThickness(MM(0.15)); tx.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_LEFT)
        tx.SetPosition(V(x1 + 0.3, y1 - 0.8))
        board.Add(tx)

    # ---- GND fan-out under U5: each VSS pin is boxed in by its VDD neighbour, so the pour
    # cannot reach it. Short inward stub + via to the B.Cu plane, locked so the router keeps them.
    u5 = fps['U5'][0]
    c = u5.GetPosition()
    for pad in (u5.Pads() if FANOUT else []):
        if pad.GetNetname() != 'GND':
            continue
        p = pad.GetPosition()
        dx, dy = c.x - p.x, c.y - p.y
        ux, uy = (1 if dx > 0 else -1, 0) if abs(dx) > abs(dy) else (0, 1 if dy > 0 else -1)
        end = pcbnew.VECTOR2I(p.x + ux * MM(1.9), p.y + uy * MM(1.9))
        tr = pcbnew.PCB_TRACK(board); tr.SetStart(p); tr.SetEnd(end); tr.SetWidth(MM(0.3))
        tr.SetLayer(pcbnew.F_Cu); tr.SetNet(netinfo['GND']); tr.SetLocked(True); board.Add(tr)
        via = pcbnew.PCB_VIA(board); via.SetPosition(end); via.SetWidth(MM(0.6)); via.SetDrill(MM(0.3))
        via.SetNet(netinfo['GND']); via.SetLocked(True); board.Add(via)

    # ---- mounting holes (board-only, not in schematic/BOM)
    for i, (hx, hy) in enumerate(HOLES):
        h = pcbnew.FootprintLoad(f'{FPDIR}/MountingHole.pretty', 'MountingHole_3.2mm_M3')
        h.SetReference(f'H{i + 1}'); h.SetPosition(V(hx, hy))
        h.SetAttributes(h.GetAttributes() | pcbnew.FP_BOARD_ONLY | pcbnew.FP_EXCLUDE_FROM_BOM | pcbnew.FP_EXCLUDE_FROM_POS_FILES)
        board.Add(h)

    # ---- outline
    edge = pcbnew.PCB_SHAPE(board, pcbnew.SHAPE_T_RECTANGLE)
    edge.SetLayer(pcbnew.Edge_Cuts); edge.SetWidth(MM(0.1))
    edge.SetStart(V(0, 0)); edge.SetEnd(V(W, Hb))
    board.Add(edge)

    # ---- GND planes, both layers (bottom = unbroken reference plane as far as routing allows)
    for layer, prio in ((pcbnew.B_Cu, 0), (pcbnew.F_Cu, 1)):
        z = pcbnew.ZONE(board)
        z.SetLayer(layer); z.SetNet(netinfo['GND']); z.SetAssignedPriority(prio)
        z.SetLocalClearance(MM(0.3)); z.SetMinThickness(MM(0.25))
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
        ol = z.Outline(); ol.NewOutline()
        for x, y in ((0.5, 0.5), (W - 0.5, 0.5), (W - 0.5, Hb - 0.5), (0.5, Hb - 0.5)):
            ol.Append(V(x, y))
        board.Add(z)

    # ---- silkscreen title
    txt = pcbnew.PCB_TEXT(board)
    txt.SetText('BIA front end rev A'); txt.SetLayer(pcbnew.F_SilkS)
    txt.SetPosition(V(72, 76)); txt.SetTextSize(pcbnew.VECTOR2I(MM(1.5), MM(1.5)))
    board.Add(txt)

    pcbnew.SaveBoard(PCB, board)

    # ---- net classes + rules into the project file (KiCad keeps them there)
    pro = json.load(open(PRO))
    pro.setdefault('boards', [])
    classes = []
    for i, (name, tw, cl, vd, vdr, _) in enumerate(NETCLASSES):
        classes.append({'name': name, 'track_width': tw, 'clearance': cl, 'via_diameter': vd, 'via_drill': vdr,
                        'microvia_diameter': 0.3, 'microvia_drill': 0.1, 'diff_pair_width': 0.2, 'diff_pair_gap': 0.25,
                        'diff_pair_via_gap': 0.25, 'bus_width': 12, 'wire_width': 6, 'line_style': 0,
                        'pcb_color': 'rgba(0, 0, 0, 0.000)', 'schematic_color': 'rgba(0, 0, 0, 0.000)',
                        'priority': 2147483647 if name == 'Default' else i, 'tuning_profile': ''})
    pro['net_settings'] = {'classes': classes, 'meta': {'version': 5}, 'net_colors': {}, 'netclass_assignments': {},
                           'netclass_patterns': [{'netclass': n, 'pattern': p} for n, *_, pats in NETCLASSES for p in pats]}
    json.dump(pro, open(PRO, 'w'), indent=2)

    # reload so the net classes apply, fill planes, export DSN for the autorouter
    board = pcbnew.LoadBoard(PCB)
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    pcbnew.SaveBoard(PCB, board)
    assert pcbnew.ExportSpecctraDSN(board, os.path.join(HERE, 'BIA_FrontEnd.dsn'))
    dsn = open(os.path.join(HERE, 'BIA_FrontEnd.dsn')).read()
    assert '(class Power5V' in dsn and '(class Rail3V3' in dsn, 'net classes missing from DSN: power would route at 0.2 mm'
    print(f'placed {len(fps)} footprints + {len(HOLES)} holes on {W:g} x {Hb:g} mm, 2 layers; DSN exported')


if __name__ == '__main__':
    main()
