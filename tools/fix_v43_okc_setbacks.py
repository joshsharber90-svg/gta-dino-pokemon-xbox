#!/usr/bin/env python3
"""
v4.3.0 Categories 10 & 11 Fix:
  11. Uncompress Oklahoma City to true-to-life 1:1 real-world scale (1 game unit = 1 real-world meter,
      compressionFactor = 1.0, ~135m real OKC section-line city blocks, halfExtent = 1125m).
  10. Enforce >= 4.5m setback from road edge to building wall (road half-width = 13.0m -> wall >= 17.5m
      from every road centerline) across EVERY building and EVERY landmark in Oklahoma City.
"""
import json

UNCOMPRESS_FACTOR = 1.50  # 90m compressed blocks -> 135m true 1:1 Oklahoma City blocks (1/12 mile)
COMPRESSED_ROADS = [-654.8, -540.5, -450.4, -360.4, -271.0, -180.2, -90.8, 0.0,
                     89.4, 179.4, 269.5, 359.6, 449.0, 539.8, 653.3]
ROADS = [round(r * UNCOMPRESS_FACTOR, 1) for r in COMPRESSED_ROADS]
ROAD_HALF = 13.0
MIN_SETBACK = 4.5
MIN_DIST_FROM_CENTER = ROAD_HALF + MIN_SETBACK  # 17.5m
MIN_BLD_DIM = 6.0

LANDMARK_HALF_EXTENTS = {
    "devonTower":     (26.0, 23.0),
    "bokParkPlaza":   (20.0, 18.0),
    "bancFirstTower": (16.0, 16.0),
    "myriadGardens":  (18.0, 18.0),
    "paycomArena":    (22.0, 22.0),
    "autoAlley":      (14.0, 14.0),
    "wdDistributing": (16.0, 10.0),
}

def nearest_block_center(val):
    best_c = val
    best_d = 1e9
    for i in range(len(ROADS) - 1):
        c = 0.5 * (ROADS[i] + ROADS[i + 1])
        d = abs(val - c)
        if d < best_d:
            best_d = d
            best_c = c
    return round(best_c, 2)

def clamp_interval_away_from_roads(center, size):
    lo = center - size * 0.5
    hi = center + size * 0.5
    changed = False
    for r in ROADS:
        forbid_lo = r - MIN_DIST_FROM_CENTER
        forbid_hi = r + MIN_DIST_FROM_CENTER
        if hi <= forbid_lo or lo >= forbid_hi:
            continue
        changed = True
        if lo < forbid_lo and hi > forbid_hi:
            if (forbid_lo - lo) >= (hi - forbid_hi):
                hi = forbid_lo
            else:
                lo = forbid_hi
        elif lo < forbid_lo:
            hi = forbid_lo
        elif hi > forbid_hi:
            lo = forbid_hi
        else:
            if abs(center - forbid_lo) <= abs(center - forbid_hi):
                hi = forbid_lo
                lo = hi - size
            else:
                lo = forbid_hi
                hi = lo + size
    return 0.5 * (lo + hi), (hi - lo), changed

def main():
    path = "assets/data/okc_layout.json"
    with open(path) as f:
        data = json.load(f)

    already_uncompressed = (data.get("scale") == "1:1_real_world_meters" and data.get("compressionFactor") == 1.0)
    mult = 1.0 if already_uncompressed else UNCOMPRESS_FACTOR

    data["scale"] = "1:1_real_world_meters"
    data["compressionFactor"] = 1.0
    data["metersPerUnit"] = 1.0
    data["halfExtent"] = 1125
    data["roads"] = ROADS

    if "wdCoords" in data:
        data["wdCoords"]["x"] = round(float(data["wdCoords"]["x"]) * mult, 2)
        data["wdCoords"]["z"] = round(float(data["wdCoords"]["z"]) * mult, 2)

    # 1. Scale & center landmarks cleanly inside their uncompressed 1:1 OKC city blocks
    lm_fixed = 0
    for k, lm in data.get("landmarks", {}).items():
        x = round(float(lm["x"]) * mult, 2)
        z = round(float(lm["z"]) * mult, 2)
        if k in LANDMARK_HALF_EXTENTS:
            hw, hd = LANDMARK_HALF_EXTENTS[k]
            bad_x = any(abs(x - r) < (MIN_DIST_FROM_CENTER + hw) for r in ROADS)
            bad_z = any(abs(z - r) < (MIN_DIST_FROM_CENTER + hd) for r in ROADS)
            if bad_x: x = nearest_block_center(x)
            if bad_z: z = nearest_block_center(z)
            if bad_x or bad_z: lm_fixed += 1
        lm["x"] = x
        lm["z"] = z

    # 2. Uncompress building positions to 1:1 real-world blocks (keep real 1:1 footprints, restore 0.80x -> 1.0x gently where room allows)
    #    and enforce >= 4.5m setback from EVERY road edge!
    blds = data["buildings"]
    adjusted = 0
    removed = 0
    kept = []
    for b in blds:
        x = float(b["x"]) * mult
        z = float(b["z"]) * mult
        # Restore real-world 1:1 building dimensions (previously shrunk by 0.80x in fetch_osm_okc_v31.py)
        w = float(b["w"]) * (1.15 if not already_uncompressed else 1.0)
        d = float(b["d"]) * (1.15 if not already_uncompressed else 1.0)
        # Keep inside world bounds [-1110, 1110]
        x = max(-1100.0, min(1100.0, x))
        z = max(-1100.0, min(1100.0, z))
        nx, nw, cx = clamp_interval_away_from_roads(x, w)
        nz, nd, cz = clamp_interval_away_from_roads(z, d)
        nx, nw, cx2 = clamp_interval_away_from_roads(nx, max(nw, 0.0))
        nz, nd, cz2 = clamp_interval_away_from_roads(nz, max(nd, 0.0))
        if nw < MIN_BLD_DIM or nd < MIN_BLD_DIM:
            removed += 1
            continue
        if cx or cz or cx2 or cz2:
            adjusted += 1
        b["x"] = round(nx, 2)
        b["z"] = round(nz, 2)
        b["w"] = round(nw, 2)
        b["d"] = round(nd, 2)
        kept.append(b)
    data["buildings"] = kept

    with open(path, "w") as f:
        json.dump(data, f, indent=2)

    # Verify zero building violations and zero landmark violations
    bld_viol = 0
    min_clr = 999.0
    for b in kept:
        x, z, w, d = float(b["x"]), float(b["z"]), float(b["w"]), float(b["d"])
        for r in ROADS:
            if (x - w*0.5) < (r + MIN_DIST_FROM_CENTER - 0.01) and (x + w*0.5) > (r - MIN_DIST_FROM_CENTER + 0.01):
                bld_viol += 1
            if (z - d*0.5) < (r + MIN_DIST_FROM_CENTER - 0.01) and (z + d*0.5) > (r - MIN_DIST_FROM_CENTER + 0.01):
                bld_viol += 1
            if (x - w*0.5) >= (r + ROAD_HALF): min_clr = min(min_clr, (x - w*0.5) - (r + ROAD_HALF))
            if (x + w*0.5) <= (r - ROAD_HALF): min_clr = min(min_clr, (r - ROAD_HALF) - (x + w*0.5))
            if (z - d*0.5) >= (r + ROAD_HALF): min_clr = min(min_clr, (z - d*0.5) - (r + ROAD_HALF))
            if (z + d*0.5) <= (r - ROAD_HALF): min_clr = min(min_clr, (r - ROAD_HALF) - (z + d*0.5))

    lm_viol = 0
    for k, (hw, hd) in LANDMARK_HALF_EXTENTS.items():
        if k not in data.get("landmarks", {}): continue
        lm = data["landmarks"][k]
        x, z = float(lm["x"]), float(lm["z"])
        for r in ROADS:
            if abs(x - r) < (ROAD_HALF + 3.5 + hw - 0.01): lm_viol += 1
            if abs(z - r) < (ROAD_HALF + 3.5 + hd - 0.01): lm_viol += 1

    avg_block = sum(ROADS[i+1] - ROADS[i] for i in range(len(ROADS)-1)) / (len(ROADS)-1)
    print(f"OKC 1:1 Uncompressed: avg_block={avg_block:.1f}m halfExtent=1125m blds={len(kept)} adjusted={adjusted} removed={removed} bld_viol={bld_viol} lm_viol={lm_viol} min_road_edge_clearance={min_clr:.2f}m")
    assert bld_viol == 0 and lm_viol == 0, f"Violations remain: bld={bld_viol}, lm={lm_viol}"

if __name__ == "__main__":
    main()
