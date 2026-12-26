import json, math, re

with open("assets/data/okc_layout.json") as f:
    blds_raw = json.load(f).get("buildings", [])

with open("src/gameplay.cpp") as f:
    gp_txt = f.read()

idx = gp_txt.index("kOkcHiddenEggSpots[kNumHiddenEggSpots]")
end = gp_txt.index("};", idx)
block = gp_txt[idx:end]
pairs = re.findall(r"\{\s*([-\d.]+)f\s*,\s*([-\d.]+)f\s*\}", block)
spots = [(float(x), float(z)) for x, z in pairs]
print(f"Parsed {len(spots)} egg spots")

avenues = [-540.0, -360.0, -180.0, 0.0, 180.0, 360.0, 540.0]
arenaCenter = (-67.5, 67.5); arenaRadius = 45.0
wdShopPos = (60.0, 562.5)
devonPos = (-412.5, -457.5)
officePos = (0.0, -204.0)

all_blds = []
active_blds = []
for bv in blds_raw:
    bx, bz = float(bv.get("x", 0)), float(bv.get("z", 0))
    bw = max(10.0, min(96.0, float(bv.get("w", 22))))
    bd = max(10.0, min(96.0, float(bv.get("d", 22))))
    bh = max(9.0, min(195.0, float(bv.get("h", 20))))
    all_blds.append((bx, bz, bw, bd, bh))
    if math.hypot(bx - arenaCenter[0], bz - arenaCenter[1]) < arenaRadius + 22.0: continue
    if math.hypot(bx - wdShopPos[0], bz - wdShopPos[1]) < 52.0: continue
    if math.hypot(bx - devonPos[0], bz - devonPos[1]) < 48.0: continue
    if math.hypot(bx - officePos[0], bz - officePos[1]) < 34.0: continue
    active_blds.append((bx, bz, bw, bd, bh))

print(f"Total JSON buildings: {len(all_blds)}, Active city_world buildings: {len(active_blds)}")

def check_spot(x, z, bld_margin=3.0, road_margin=19.0):
    for (bx, bz, bw, bd, bh) in all_blds:
        if abs(x - bx) <= bw * 0.5 + bld_margin and abs(z - bz) <= bd * 0.5 + bld_margin:
            return "BLD"
    for a in avenues:
        if abs(x - a) < road_margin or abs(z - a) < road_margin:
            return "ROAD"
    if math.hypot(x - arenaCenter[0], z - arenaCenter[1]) < arenaRadius + 10.0: return "LANDMARK"
    if math.hypot(x - devonPos[0], z - devonPos[1]) < 42.0: return "LANDMARK"
    if math.hypot(x - wdShopPos[0], z - wdShopPos[1]) < 36.0: return "LANDMARK"
    if math.hypot(x - officePos[0], z - officePos[1]) < 26.0: return "LANDMARK"
    if abs(x) > 660 or abs(z) > 660: return "OOB"
    return "OK"

bad_bld, bad_road = [], []
for i, (x, z) in enumerate(spots):
    r = check_spot(x, z, bld_margin=0.0, road_margin=14.5)
    if r == "BLD": bad_bld.append(i)
    elif r == "ROAD": bad_road.append(i)
print("Current check: BLD=", bad_bld, "ROAD=", bad_road)

new_spots = list(spots)
relocated = []
for i, (x, z) in enumerate(spots):
    if check_spot(x, z, bld_margin=3.0, road_margin=19.0) == "OK":
        continue
    best = None
    best_d = 1e9
    for r in range(4, 110, 2):
        for ang_deg in range(0, 360, 10):
            ang = math.radians(ang_deg)
            cx = round(x + math.cos(ang) * r)
            cz = round(z + math.sin(ang) * r)
            if check_spot(cx, cz, bld_margin=3.5, road_margin=19.5) != "OK":
                continue
            if any(j != i and math.hypot(cx - ox, cz - oz) < 16.0 for j, (ox, oz) in enumerate(new_spots)):
                continue
            d = math.hypot(cx - x, cz - z)
            if d < best_d:
                best_d = d
                best = (float(cx), float(cz))
        if best is not None:
            break
    assert best is not None, f"Could not relocate spot {i}"
    relocated.append((i, (x, z), best))
    new_spots[i] = best

print(f"Relocated {len(relocated)} spots (strict >=3.0m bld, >=19.0m road, >=16m spacing).")
fails = [i for i, (x, z) in enumerate(new_spots) if check_spot(x, z, bld_margin=3.0, road_margin=19.0) != "OK"]
print("Final fails (must be 0):", len(fails))

print("=== NEW C++ ARRAY ===")
for row in range(0, 64, 4):
    chunk = ", ".join(f"{{ {new_spots[k][0]:6.1f}f, {new_spots[k][1]:6.1f}f }}" for k in range(row, row + 4))
    print(f"    {chunk},")

print()
print("=== BUILDING HP & REBUILD-DAY DISTRIBUTION (all 334 JSON / active) ===")
def calc_bld(vol):
    if vol < 26000.0:
        t = max(0.0, min(1.0, (vol - 13000.0) / 13000.0))
        hp = 1600.0 + t * 1200.0
        days = 2.5
    elif vol < 52000.0:
        t = max(0.0, min(1.0, (vol - 26000.0) / 26000.0))
        hp = 3800.0 + t * 7200.0
        days = 4.5
    else:
        t = max(0.0, min(1.0, (vol - 52000.0) / 240000.0))
        hp = 12000.0 + (t ** 0.78) * 26000.0
        days = 6.5
    return max(1600.0, min(38000.0, hp)), days

bands = {2.5: [], 4.5: [], 6.5: []}
for (_, _, bw, bd, bh) in active_blds:
    hp, d = calc_bld(bw * bd * bh)
    bands[d].append(hp)
for d in [2.5, 4.5, 6.5]:
    arr = bands[d]
    print(f"  {d} days: count={len(arr):3d}, HP min={min(arr):.0f}, median={sorted(arr)[len(arr)//2]:.0f}, max={max(arr):.0f}")
