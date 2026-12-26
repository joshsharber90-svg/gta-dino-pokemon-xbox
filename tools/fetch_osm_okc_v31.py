#!/usr/bin/env python3
"""Fetch real OpenStreetMap building footprints & heights for Downtown OKC, Bricktown,
and South OKC around WD Distributing (807 SE 83rd St), then generate an authentic,
road-clearance-verified assets/data/okc_layout.json."""
import json, math, urllib.request, urllib.parse, random

ROADS = [-654.8,-540.5,-450.4,-360.4,-271.0,-180.2,-90.8,0.0,89.4,179.4,269.5,359.6,449.0,539.8,653.3]
MARGIN = 19.0  # slightly safer than 18.0m check_road_clearance margin

def fetch_overpass(bbox, limit=350):
    s, w, n, e = bbox
    q = f'[out:json][timeout:25];way["building"]({s},{w},{n},{e});out body geom {limit};'
    req = urllib.request.Request(
        "https://overpass-api.de/api/interpreter",
        data=("data=" + urllib.parse.quote(q)).encode("utf-8"),
        headers={"Accept": "application/json", "User-Agent": "GtaDinoPokemonOKC/3.1"}
    )
    with urllib.request.urlopen(req, timeout=30) as resp:
        return json.loads(resp.read().decode("utf-8")).get("elements", [])

def way_to_footprint(el, ref_lat, ref_lon):
    b = el.get("bounds")
    if not b:
        return None
    lat_m = 111132.0
    lon_m = 111320.0 * math.cos(math.radians(ref_lat))
    cx = ((b["minlon"] + b["maxlon"]) * 0.5 - ref_lon) * lon_m
    cz = -(((b["minlat"] + b["maxlat"]) * 0.5 - ref_lat) * lat_m)  # +Z is South in game map (Downtown is -Z, South OKC is +Z)
    w = max(6.0, (b["maxlon"] - b["minlon"]) * lon_m)
    d = max(6.0, (b["maxlat"] - b["minlat"]) * lat_m)
    tags = el.get("tags", {})
    name = tags.get("name", "")
    btype = tags.get("building", "yes")
    levels = None
    if "height" in tags:
        try:
            h = float(str(tags["height"]).replace("m", "").strip().split()[0])
        except Exception:
            h = None
    else:
        h = None
    if h is None and "building:levels" in tags:
        try:
            levels = float(str(tags["building:levels"]).split(";")[0])
            h = levels * 3.6
        except Exception:
            pass
    return {"cx": cx, "cz": cz, "w": w, "d": d, "h": h, "name": name, "btype": btype, "tags": tags}

print("Querying Overpass API for Downtown OKC, Bricktown, and South OKC (807 SE 83rd St)...")
dt_els = fetch_overpass((35.4625, -97.5235, 35.4745, -97.5095), 300)
bt_els = fetch_overpass((35.4625, -97.5095, 35.4705, -97.5005), 180)
wd_els = fetch_overpass((35.3785, -97.5045, 35.3885, -97.4905), 320)
print(f"Fetched OSM ways: Downtown={len(dt_els)}, Bricktown={len(bt_els)}, SouthOKC/WD={len(wd_els)}")

# Inspect WD Distributing real building at 35.383092, -97.497297
wd_near = []
for el in wd_els:
    fp = way_to_footprint(el, 35.383092, -97.497297)
    if fp and math.hypot(fp["cx"], fp["cz"]) < 90:
        wd_near.append(fp)
print(f"Real OSM buildings within 90m of 807 SE 83rd St: {len(wd_near)}")
for fp in sorted(wd_near, key=lambda r: math.hypot(r["cx"], r["cz"]))[:6]:
    print(f"  dist={math.hypot(fp['cx'],fp['cz']):.1f}m w={fp['w']:.1f} d={fp['d']:.1f} h={fp['h']} type={fp['btype']} name={fp['name']}")

def clears_roads(x, z, w, d):
    if abs(x) + w/2 > 715 or abs(z) + d/2 > 715:
        return False
    for a in ROADS:
        if abs(x - a) < w/2 + MARGIN or abs(z - a) < d/2 + MARGIN:
            return False
    if abs(z - 125.0) < d/2 + 18.0:  # I-40 clearance
        return False
    return True

def snap_to_nearest_block(x, z, w, d):
    # Find enclosing block between consecutive ROADS values
    def fit_axis(val, size):
        for i in range(len(ROADS) - 1):
            lo = ROADS[i] + MARGIN
            hi = ROADS[i+1] - MARGIN
            if hi - lo < 8.0:
                continue
            if ROADS[i] <= val <= ROADS[i+1]:
                s = min(size, hi - lo - 1.0)
                c = max(lo + s/2, min(hi - s/2, val))
                return c, s
        return None, None
    nx, nw = fit_axis(x, w)
    nz, nd = fit_axis(z, d)
    if nx is None or nz is None:
        return None
    # Also avoid I-40 band (z in [125-18, 125+18])
    if abs(nz - 125.0) < nd/2 + 18.0:
        return None
    return nx, nz, nw, nd

def overlaps_existing(x, z, w, d, existing, pad=2.2):
    for b in existing:
        if abs(x - b["x"]) < (w + b["w"]) * 0.5 + pad and abs(z - b["z"]) < (d + b["d"]) * 0.5 + pad:
            return True
    return False

# Landmark exclusion zones (so buildings never collide with Paycom Arena, Devon Tower, Myriad, Scissortail, WD shop, Auto Alley)
EXCLUSIONS = [
    (-67.5, 67.5, 82.0),    # Paycom Arena
    (-412.5, -457.5, 52.0), # Devon Tower
    (-457.5, -232.5, 58.0), # Myriad Gardens
    (-292.5, 210.0, 62.0),  # Scissortail Park
    (60.0, 562.5, 36.0),    # WD Distributing (modest real-life footprint!)
    (15.0, -615.0, 42.0),   # Auto Alley
    (408.0, -90.0, 26.0),   # Bricktown Canal center
]

def in_exclusion(x, z, w, d):
    rad = math.hypot(w, d) * 0.45
    for ex, ez, er in EXCLUSIONS:
        if math.hypot(x - ex, z - ez) < er + rad * 0.5:
            return True
    return False

buildings = []
rng = random.Random(310405)

def try_add(x, z, w, d, h, mat, style, name="", roof="flat"):
    w = max(7.0, min(w, 54.0))
    d = max(7.0, min(d, 54.0))
    fitted = snap_to_nearest_block(x, z, w, d)
    if not fitted:
        return False
    nx, nz, nw, nd = fitted
    if not clears_roads(nx, nz, nw, nd):
        return False
    if in_exclusion(nx, nz, nw, nd):
        return False
    if overlaps_existing(nx, nz, nw, nd, buildings, pad=2.5):
        return False
    buildings.append({
        "x": round(nx, 2),
        "z": round(nz, 2),
        "w": round(nw, 2),
        "d": round(nd, 2),
        "h": round(h, 2),
        "mat": mat,
        "style": style,
        "roof": roof,
        "name": name
    })
    return True

# 1. Downtown OKC real OSM buildings (mapped to Downtown zone: x in [-640..170], z in [-640..80])
# Center of Downtown OSM: (35.4685, -97.5165) -> game (-225, -360)
for el in dt_els:
    fp = way_to_footprint(el, 35.4685, -97.5165)
    if not fp: continue
    gx = -225.0 + fp["cx"] * 0.72
    gz = -360.0 + fp["cz"] * 0.72
    if gx > 170 or gz > 80: continue
    nm = fp["name"]
    h = fp["h"]
    if h is None:
        # Authentic OKC downtown mix: some tall towers near core, mid-rise limestone/concrete around edges
        dist_core = math.hypot(gx + 220, gz + 410)
        if dist_core < 220:
            h = rng.choice([28, 36, 48, 62, 84, 110]) * rng.uniform(0.9, 1.1)
        else:
            h = rng.choice([12, 16, 22, 28, 34]) * rng.uniform(0.9, 1.1)
    h = max(8.0, min(h, 165.0))
    if "Devon" in nm: continue  # Devon Tower is hand-crafted landmark
    if h >= 55:
        mat, style = rng.choice([("glass", "glass_tower"), ("bronze", "bronze_tower"), ("limestone", "limestone_tower")])
    elif h >= 24:
        mat, style = rng.choice([("limestone", "limestone_midrise"), ("concrete", "office_midrise"), ("glass", "glass_midrise"), ("bronze", "bronze_tower")])
    else:
        mat, style = rng.choice([("brick", "commercial_brick"), ("limestone", "limestone_midrise"), ("concrete", "commercial_strip")])
    try_add(gx, gz, fp["w"] * 0.80, fp["d"] * 0.80, h, mat, style, nm, "flat")

# 2. Bricktown real OSM historic red-brick warehouses (mapped to x in [190..640], z in [-520..80])
# Center of Bricktown OSM: (35.4665, -97.5050) -> game (380, -140)
for el in bt_els:
    fp = way_to_footprint(el, 35.4665, -97.5050)
    if not fp: continue
    gx = 380.0 + fp["cx"] * 0.78
    gz = -140.0 + fp["cz"] * 0.78
    if gx < 185 or gz > 85: continue
    h = fp["h"] if fp["h"] is not None else rng.uniform(11.5, 21.0)
    h = max(8.5, min(h, 28.0))
    mat, style = rng.choice([("brick", "bricktown_warehouse"), ("brick", "bricktown_warehouse"), ("brick", "commercial_brick"), ("limestone", "bricktown_loft")])
    try_add(gx, gz, fp["w"] * 0.82, fp["d"] * 0.82, h, mat, style, fp["name"], "flat")

# 3. South OKC & WD Distributing neighborhood real OSM industrial warehouses + single-story Oklahoma houses
# Center of South OKC OSM: (35.383092, -97.497297) -> game (60, 562.5)
for el in wd_els:
    fp = way_to_footprint(el, 35.383092, -97.497297)
    if not fp: continue
    gx = 60.0 + fp["cx"] * 0.95
    gz = 562.5 + fp["cz"] * 0.95
    if gz < 190: continue
    bt = fp["btype"]
    area = fp["w"] * fp["d"]
    if bt in ("industrial", "warehouse", "commercial", "retail") or area > 380:
        h = fp["h"] if fp["h"] is not None else rng.uniform(5.8, 9.2)
        h = max(5.2, min(h, 12.5))
        mat = rng.choice(["metal", "metal", "concrete", "brick"])
        style = "metal_warehouse" if mat == "metal" else "commercial_strip"
        roof = "gabled_low" if mat == "metal" else "flat"
    else:
        # Authentic single-story Oklahoma residential house with pitched roof!
        h = fp["h"] if fp["h"] is not None else rng.uniform(4.2, 5.8)
        h = max(4.0, min(h, 7.2))
        mat = rng.choice(["house", "house", "brick"])
        style = "okc_house"
        roof = "pitched"
    try_add(gx, gz, fp["w"] * 0.92, fp["d"] * 0.92, h, mat, style, fp["name"], roof)

# 4. Fill remaining South OKC & West/East suburban blocks with authentic OKC low-rise warehouses, strip shops, & pitched-roof houses
# so no quadrant feels empty while keeping real OKC scale & district identity!
block_centers = []
for i in range(len(ROADS) - 1):
    cx = 0.5 * (ROADS[i] + ROADS[i+1])
    for j in range(len(ROADS) - 1):
        cz = 0.5 * (ROADS[j] + ROADS[j+1])
        if abs(cz - 125.0) < 35.0: continue
        block_centers.append((cx, cz))

rng.shuffle(block_centers)
for cx, cz in block_centers:
    # Check how many buildings already sit in this block
    cnt = sum(1 for b in buildings if abs(b["x"] - cx) < 36 and abs(b["z"] - cz) < 36)
    if cnt >= 2: continue
    if cz > 195.0:
        # South OKC (around I-240 / SE 83rd St / WD Distributing): low-rise metal warehouses + single-story pitched-roof houses
        if abs(cx - 60.0) < 280.0 and cz > 360.0:
            # Industrial / shop corridor near WD Distributing
            for off in [(-14, -10), (14, 12)]:
                w = rng.uniform(16.0, 26.0); d = rng.uniform(12.0, 20.0); h = rng.uniform(5.8, 8.8)
                mat = rng.choice(["metal", "metal", "concrete"])
                try_add(cx + off[0], cz + off[1], w, d, h, mat, "metal_warehouse", "", "gabled_low")
        else:
            # Single-story pitched-roof Oklahoma neighborhood homes (3-4 small homes per block)
            for off in [(-14, -13), (14, -13), (-14, 13), (14, 13)]:
                w = rng.uniform(11.0, 16.0); d = rng.uniform(9.5, 13.5); h = rng.uniform(4.2, 5.6)
                mat = rng.choice(["house", "house", "brick"])
                try_add(cx + off[0], cz + off[1], w, d, h, mat, "okc_house", "", "pitched")
    elif cx > 195.0 and cz < 90.0:
        # Bricktown / Deep Deuce: 3-5 story red brick warehouses & lofts
        for off in [(-12, 0), (13, 0)]:
            w = rng.uniform(16.0, 22.0); d = rng.uniform(18.0, 32.0); h = rng.uniform(12.0, 22.0)
            mat = rng.choice(["brick", "brick", "limestone"])
            try_add(cx + off[0], cz + off[1], w, d, h, mat, "bricktown_warehouse", "", "flat")
    elif cz < 90.0:
        # Downtown / Midtown OKC: varied limestone, glass, bronze, and brick mid-rise/high-rise
        dist_core = math.hypot(cx + 220, cz + 410)
        if dist_core < 250:
            w = rng.uniform(22.0, 36.0); d = rng.uniform(22.0, 36.0)
            h = rng.choice([34, 46, 62, 78, 96])
            mat, style = rng.choice([("glass", "glass_tower"), ("limestone", "limestone_tower"), ("bronze", "bronze_tower")])
            try_add(cx, cz, w, d, h, mat, style, "", "flat")
        else:
            for off in [(-13, -8), (13, 10)]:
                w = rng.uniform(14.0, 22.0); d = rng.uniform(14.0, 22.0); h = rng.uniform(10.0, 26.0)
                mat, style = rng.choice([("limestone", "limestone_midrise"), ("brick", "commercial_brick"), ("concrete", "commercial_strip")])
                try_add(cx + off[0], cz + off[1], w, d, h, mat, style, "", "flat")

# Keep existing metadata (halfExtent, wdCoords, landmarks)
orig = json.load(open("assets/data/okc_layout.json"))
orig["buildings"] = buildings
with open("assets/data/okc_layout.json", "w") as f:
    json.dump(orig, f, indent=2)

# Stats
by_mat = {}
by_roof = {}
for b in buildings:
    by_mat[b["mat"]] = by_mat.get(b["mat"], 0) + 1
    by_roof[b["roof"]] = by_roof.get(b["roof"], 0) + 1
print(f"WROTE assets/data/okc_layout.json with {len(buildings)} authentic OKC buildings!")
print("By material:", by_mat)
print("By roof:", by_roof)
