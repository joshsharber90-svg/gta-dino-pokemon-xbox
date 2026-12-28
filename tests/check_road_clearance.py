#!/usr/bin/env python3
"""Verify every okc_layout.json building keeps clear of the 1:1 OKC road grid.
Roads are read from the single source of truth, physics::kOkcRoadCoords in src/physics.h."""
import json, os, re, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
bs = json.load(open(os.path.join(ROOT, "assets/data/okc_layout.json")))["buildings"]
ph = open(os.path.join(ROOT, "src/physics.h")).read()
m = re.search(r'kOkcRoadCoords\[15\]\s*=\s*\{([^}]*)\}', ph)
roads = [float(x.strip().rstrip('f')) for x in m.group(1).split(',') if x.strip()]
assert len(roads) == 15, roads
hw = float(re.search(r'kRoadHalfWidth\s*=\s*([\d.]+)f', ph).group(1))
margin = hw + 4.5  # road half-width + required 4.5 m building setback
river_blvd = 269.1  # 1:1 Oklahoma River Blvd (E-W road)
bad = river = i40 = 0
for b in bs:
    hit = any(abs(b["x"] - a) < b["w"] / 2 + margin or abs(b["z"] - a) < b["d"] / 2 + margin for a in roads)
    if hit: bad += 1
    if abs(b["z"] - river_blvd) < b["d"] / 2 + margin: river += 1
    if abs(b["z"] - 125.0) < b["d"] / 2 + 17.0: i40 += 1
print(f"road-clearance roads={roads} buildings={len(bs)} overlaps={bad} oklahoma_river_blvd={river} i40={i40}")
sys.exit(1 if bad or river or i40 else 0)
