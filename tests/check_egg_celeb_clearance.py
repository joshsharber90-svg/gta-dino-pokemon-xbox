#!/usr/bin/env python3
"""Verify hidden egg spots and celebrity spawns / roam squares against all 402 OKC buildings
and all 15 road centerlines (road width 26 m)."""
import json, math, os, re, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
B = json.load(open(os.path.join(ROOT, 'assets/data/okc_layout.json')))['buildings']
src = open(os.path.join(ROOT, 'src/city_world.cpp')).read()
m = re.search(r'const float roads\[\] = \{([^}]*)\}', src)
ROADS = [float(x.strip().rstrip('f')) for x in m.group(1).split(',') if x.strip()]
assert len(ROADS) == 15, ROADS

def bclear(x, z):
    best = 1e9
    for b in B:
        dx = max(abs(x - b['x']) - b['w'] / 2, 0.0)
        dz = max(abs(z - b['z']) - b['d'] / 2, 0.0)
        if dx == 0 and dz == 0:
            return 0.0
        best = min(best, math.hypot(dx, dz))
    return best

def rclear(x, z):
    return min(min(abs(x - a), abs(z - a)) for a in ROADS)

def _const(name):
    ph = open(os.path.join(ROOT, 'src/physics.h')).read()
    mm = re.search(r'\b' + name + r'\s*=\s*(-?[\d.]+)f', ph)
    assert mm, name
    return float(mm.group(1))

# v4.3.0 fix: Oklahoma River + Bricktown density canal corridors from the single source of truth (src/physics.h)
RIVER_Z = _const('kOklahomaRiverZ'); RIVER_HW = _const('kOklahomaRiverHalfW')
CANAL_X = _const('kBricktownCanalX'); CANAL_Z = _const('kBricktownCanalZ')
CANAL_HW = _const('kBricktownCanalHalfW'); CANAL_HL = _const('kBricktownCanalHalfLen')

def water(x, z):
    return ((abs(x - 408.0) <= 7.8 and abs(z + 90.0) <= 104.0) or
            (abs(x + 457.5) <= 18.5 and abs(z + 222.5) <= 10.5) or
            (abs(x + 310.5) <= 15.5 and abs(z - 198.0) <= 9.5) or
            (abs(z - RIVER_Z) <= RIVER_HW + 1.5) or
            (abs(x - CANAL_X) <= CANAL_HW + 4.0 and abs(z - CANAL_Z) <= CANAL_HL + 2.0))

gp = open(os.path.join(ROOT, 'src/gameplay.cpp')).read()
blk = gp[gp.index('kOkcHiddenEggSpots[kNumHiddenEggSpots] = {'):]
blk = blk[:blk.index('};')]
eggs = [(float(a), float(b)) for a, b in re.findall(r'\{\s*(-?[\d.]+)f,\s*(-?[\d.]+)f\s*\}', blk)]
bad = 0
print(f'eggs={len(eggs)} buildings={len(B)} roads={len(ROADS)}')
if len(eggs) != 64:
    bad += 1; print('BAD egg count')
for i, (x, z) in enumerate(eggs):
    bc, rc = bclear(x, z), rclear(x, z)
    if bc < 4.0 or rc < 16.0 or water(x, z):
        bad += 1
        print(f'BAD egg {i} ({x},{z}) buildingClear={bc:.2f} roadClear={rc:.2f} water={water(x, z)}')

blk = gp[gp.index('static const CelebDef kCelebs[] = {'):]
blk = blk[:blk.index('};')]
celebs = [(mm.group(1), float(mm.group(2)), float(mm.group(3)), float(mm.group(4)))
          for mm in re.finditer(r'\{\s*"([^"]+)",\s*"[^"]*",\s*(-?[\d.]+)f,\s*(-?[\d.]+)f,\s*(-?[\d.]+)f', blk)]
print(f'celebrities={len(celebs)}')
for name, x, z, h in celebs:
    corners = [(x - h, z - h), (x + h, z - h), (x + h, z + h), (x - h, z + h)]
    pts = [(x, z)]
    for e in range(4):
        p, q = corners[e], corners[(e + 1) % 4]
        n = max(1, int(math.ceil(math.hypot(q[0] - p[0], q[1] - p[1]) / 0.25)))
        pts += [(p[0] + (q[0] - p[0]) * k / n, p[1] + (q[1] - p[1]) * k / n) for k in range(n + 1)]
    mb = min(bclear(px, pz) for px, pz in pts)
    mr = min(rclear(px, pz) for px, pz in pts)
    wt = any(water(px, pz) for px, pz in pts)
    status = 'OK '
    if mb < 3.0 or mr < 13.0 or wt:
        bad += 1; status = 'BAD'
    print(f'{status} {name:32s} spawn=({x},{z}) roamHalf={h} minBuildingClear={mb:.2f} minRoadClear={mr:.2f} water={wt}')
print(f'egg-celeb-clearance problems={bad}')
sys.exit(1 if bad else 0)
