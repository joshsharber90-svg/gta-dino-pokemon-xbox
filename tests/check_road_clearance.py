#!/usr/bin/env python3
import json, sys
bs=json.load(open("assets/data/okc_layout.json"))["buildings"]
roads=[-654.8,-540.5,-450.4,-360.4,-271.0,-180.2,-90.8,0.0,89.4,179.4,269.5,359.6,449.0,539.8,653.3]
margin=18.0
bad=river=i40=0
for b in bs:
    hit=any(abs(b["x"]-a) < b["w"]/2 + margin or abs(b["z"]-a) < b["d"]/2 + margin for a in roads)
    if hit: bad += 1
    if abs(b["z"]-179.4) < b["d"]/2 + margin: river += 1
    if abs(b["z"]-125.0) < b["d"]/2 + 17.0: i40 += 1
print(f"road-clearance buildings={len(bs)} overlaps={bad} oklahoma_river_blvd={river} i40={i40}")
sys.exit(1 if bad or river or i40 else 0)
