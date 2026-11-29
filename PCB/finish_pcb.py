#!/usr/bin/env python3
"""After Freerouting: import BIA_FrontEnd.ses (if the board has no tracks yet), relax the
minimum track width to 0.15 mm (router neck-downs at fine-pitch pads), make the F.Cu GND pour
connect pads solidly, refill zones.  Run: python3 finish_pcb.py && kicad-cli pcb drc BIA_FrontEnd.kicad_pcb"""
import json, os
import pcbnew

HERE = os.path.dirname(os.path.abspath(__file__))
PCB, PRO, SES = (os.path.join(HERE, f'BIA_FrontEnd.{e}') for e in ('kicad_pcb', 'kicad_pro', 'ses'))

pro = json.load(open(PRO))
pro['board']['design_settings']['rules']['min_track_width'] = 0.15  # shortcut: neck-downs ok for any 0.127 mm fab
for c in pro['net_settings']['classes']:
    c['clearance'] = 0.2  # 5 V needs no more than the default; router used 0.2
json.dump(pro, open(PRO, 'w'), indent=2)

b = pcbnew.LoadBoard(PCB)
assert pcbnew.ImportSpecctraSES(b, SES)  # replaces all tracks/vias (keeps the locked fan-out), so re-runs are clean
# Hand routes for what the autorouter left open (board coordinates, mm from the top-left corner).
# shortcut: tied to the current BIA_FrontEnd.ses geometry; DRC catches it if a re-route moves things.
HAND = [('+3V3A', 0.3, [(66.325, 34.25), (62.0, 34.25), (62.0, 36.775)])]  # VDDA pin 13 -> C16, over ADC_BODY's end
OX, OY = 100.0, 50.0
for net, w, pts in HAND:
    for (x1, y1), (x2, y2) in zip(pts, pts[1:]):
        tr = pcbnew.PCB_TRACK(b)
        tr.SetStart(pcbnew.VECTOR2I(pcbnew.FromMM(OX + x1), pcbnew.FromMM(OY + y1)))
        tr.SetEnd(pcbnew.VECTOR2I(pcbnew.FromMM(OX + x2), pcbnew.FromMM(OY + y2)))
        tr.SetWidth(pcbnew.FromMM(w)); tr.SetLayer(pcbnew.F_Cu); tr.SetNet(b.FindNet(net)); b.Add(tr)

# Remove redundant loops the router left (e.g. a +3V3 ring that sealed C14's GND pad off from
# the pour): per net keep a shortest-first spanning forest of the tracks, drop segments closing a loop.
parent = {}
def find(k):
    while parent.setdefault(k, k) != k:
        parent[k] = parent[parent[k]]; k = parent[k]
    return k
def node(pt, net, layer):
    for pad in b.GetPads():
        if pad.GetNetCode() == net and pad.HitTest(pt) and pad.IsOnLayer(layer):
            return ('pad', pad.m_Uuid.AsString())
    return ('pt', net, pt.x, pt.y)
vias = {(v.GetPosition().x, v.GetPosition().y) for v in b.GetTracks() if v.GetClass() == 'PCB_VIA'}
segs = sorted((t for t in b.GetTracks() if t.GetClass() == 'PCB_TRACK' and t.GetNetname() != 'GND'), key=lambda t: t.GetLength())
dropped = 0
for tr in segs:
    a_, b_ = (node(p, tr.GetNetCode(), tr.GetLayer()) for p in (tr.GetStart(), tr.GetEnd()))
    ra, rb = find(a_), find(b_)
    if ra == rb and not tr.IsLocked():
        b.Remove(tr); dropped += 1
    else:
        parent[ra] = rb
print(f'removed {dropped} redundant loop segments')

for z in b.Zones():
    if z.GetLayer() == pcbnew.F_Cu:
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_FULL)
pcbnew.ZONE_FILLER(b).Fill(b.Zones())

# GND stitching: a via on a 3 mm grid wherever it fits inside BOTH layers' GND fill. Ties every
# top-pour fragment to the bottom plane and keeps the return path short under the analog section.
MM = pcbnew.FromMM
gnd = b.FindNet('GND')
def shrunk(margin):  # fill polygons already keep net clearance; shrinking by the via radius keeps the via inside
    out = []
    for z in b.Zones():
        f = pcbnew.SHAPE_POLY_SET(z.GetFilledPolysList(z.GetLayer()))
        f.Deflate(MM(margin), pcbnew.CORNER_STRATEGY_ROUND_ALL_CORNERS, MM(0.005))
        out.append(f)
    return out
fills = shrunk(0.55)
def add_via(pt):
    v = pcbnew.PCB_VIA(b); v.SetPosition(pt); v.SetWidth(MM(0.6)); v.SetDrill(MM(0.3)); v.SetNet(gnd); b.Add(v)
    vias.append(pt)

vias, trapped = [], []
bb = b.GetBoardEdgesBoundingBox()
for x in range(bb.GetLeft() + MM(3), bb.GetRight(), MM(6)):
    for y in range(bb.GetTop() + MM(3), bb.GetBottom(), MM(6)):
        pt = pcbnew.VECTOR2I(x, y)
        if all(f.Contains(pt) for f in fills):
            add_via(pt)
# every top-pour fragment still without a via gets one, so no copper is left floating
tight = shrunk(0.31)
itop = [z.GetLayer() for z in b.Zones()].index(pcbnew.F_Cu)
top = pcbnew.SHAPE_POLY_SET(list(b.Zones())[itop].GetFilledPolysList(pcbnew.F_Cu))
for i in range(top.OutlineCount()):
    isl = pcbnew.SHAPE_POLY_SET(); isl.AddOutline(top.Outline(i))
    if any(isl.Contains(v) for v in vias):
        continue
    ib = isl.BBox()
    pt = next((pcbnew.VECTOR2I(x, y) for x in range(ib.GetLeft(), ib.GetRight() + 1, MM(0.25))
               for y in range(ib.GetTop(), ib.GetBottom() + 1, MM(0.25))
               if isl.Contains(pcbnew.VECTOR2I(x, y)) and all(f.Contains(pcbnew.VECTOR2I(x, y)) for f in tight)), None)
    if pt:
        add_via(pt)
    else:
        trapped.append((ib, isl))

# A fragment with no room for a via is boxed in by other nets' tracks: drop nearby segments whose
# removal keeps their net fully connected, then refill so the pour reaches the pad.
def pieces(net):
    par = {}
    def f(k):
        while par.setdefault(k, k) != k:
            k = par[k]
        return k
    items = [t for t in b.GetTracks() if t.GetNetCode() == net]
    pads = [p for p in b.GetPads() if p.GetNetCode() == net]
    for p in pads:
        f(('pad', p.m_Uuid.AsString()))
    for t in items:
        ends = [t.GetStart(), t.GetEnd()] if t.GetClass() == 'PCB_TRACK' else [t.GetPosition()]
        keys = []
        for pt in ends:
            hit = [p for p in pads if p.HitTest(pt)]
            keys.append(('pad', hit[0].m_Uuid.AsString()) if hit else ('pt', pt.x, pt.y))
        for k in keys[1:]:
            par[f(keys[0])] = f(k)
    return len({f(('pad', p.m_Uuid.AsString())) for p in pads})
for ib, isl in trapped:
    ib.Inflate(MM(1.0))
    near = [t for t in b.GetTracks() if t.GetClass() == 'PCB_TRACK' and not t.IsLocked()
            and t.GetNetname() != 'GND' and ib.Intersects(t.GetBoundingBox())]
    for tr in sorted(near, key=lambda t: -t.GetLength()):
        net, before = tr.GetNetCode(), pieces(tr.GetNetCode())
        b.Remove(tr)
        if pieces(net) != before:
            b.Add(tr)
        else:
            print('freed trapped pour: removed a redundant', tr.GetNetname(), 'segment')
    pcbnew.ZONE_FILLER(b).Fill(b.Zones())
    # still sealed: last resort, via in the centre of the GND pad it holds (fine for an 0603 cap)
    pad = next((p for p in b.GetPads() if p.GetNetname() == 'GND' and isl.Contains(p.GetPosition())), None)
    if pad and not any(isl.Contains(v) for v in vias):
        add_via(pad.GetPosition())
        print('via-in-pad on', pad.GetParentFootprint().GetReference(), 'pad', pad.GetNumber())
n = len(vias)
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
pcbnew.SaveBoard(PCB, b)
print(f'{n} GND stitching vias')
