"""Self-check: exported KiCad netlist must equal the connections declared in gen_bia.py."""
import json, re, sys
import gen_bia as g
net = open('BIA_FrontEnd.net').read()
got = {}
for n in g.kids(g.kid(g.parse(net), 'nets'), 'net'):
    pins = frozenset(f"{g.uq(g.kid(x, 'ref')[1])}.{g.uq(g.kid(x, 'pin')[1])}" for x in g.kids(n, 'node'))
    got[pins] = g.uq(g.kid(n, 'name')[1])
want = {}
for n, pins in json.load(open('intended_nets.json')).items():
    if n != 'NC':
        want[n] = {p for p in pins if not p.startswith('#')}
bad = 0
gotsets = {frozenset(p for p in k if not p.startswith('#')): v for k, v in got.items()}
for n, pins in want.items():
    if frozenset(pins) not in gotsets:
        bad += 1; print('MISMATCH', n, sorted(pins))
extra = [v for k, v in gotsets.items() if k not in {frozenset(p) for p in want.values()} and len(k) > 1]
print(f'{len(want)} intended nets, {len(got)} netlist nets, {bad} mismatches, unexpected multi-pin nets: {extra}')
bad += len(extra)
sys.exit(1 if bad else 0)
