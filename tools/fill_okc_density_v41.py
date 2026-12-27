#!/usr/bin/env python3
import json, math, random

path = "assets/data/okc_layout.json"
data = json.load(open(path))
blds = data["buildings"]
orig_count = len(blds)
print(f"Original buildings: {orig_count}")

# Existing landmark exclusion circles (x, z, radius)
lm = data.get("landmarks", {})
exclusions = [
    (-412.5, -457.5, 52.0),  # Devon Tower
    (-295.0, -155.0, 56.0),  # Myriad Botanical Gardens
    (-195.0,  140.0, 68.0),  # Scissortail Park
    (-195.0,  195.0, 32.0),  # Scissortail Promenade
    ( -45.0,   45.0, 58.0),  # Paycom Arena
    ( 272.0,  -60.0, 48.0),  # Bricktown Canal center
    ( 272.0, -130.0, 36.0),  # Bricktown Canal north
    ( 272.0,   10.0, 36.0),  # Bricktown Canal south
    (   0.0,  580.0, 52.0),  # WD Distributing
]

def near_road(x, z, hw, hd):
    # Major roads every 90m: road half-width = 13m + 3m sidewalk clearance = 16m
    for r in range(-720, 721, 90):
        if abs(x - r) < 16.5 + hw:
            return True
        if abs(z - r) < 16.5 + hd:
            return True
    # Elevated I-40 at z = 125 (half-width 15m + clearance)
    if abs(z - 125.0) < 22.0 + hd:
        return True
    return False

def overlaps_existing(x, z, hw, hd):
    for ex, ez, er in exclusions:
        if math.hypot(x - ex, z - ez) < er + max(hw, hd):
            return True
    for b in blds:
        if abs(x - b["x"]) < (hw + b["w"] * 0.5 + 3.5) and abs(z - b["z"]) < (hd + b["d"] * 0.5 + 3.5):
            return True
    return False

rng = random.Random(4100)
added = 0
# Scan every 90m city block interior within [-540..450] x [-540..450]
for bx0 in range(-540, 450, 90):
    for bz0 in range(-540, 450, 90):
        cx = bx0 + 45.0
        cz = bz0 + 45.0
        # Count existing buildings in this block
        in_block = sum(1 for b in blds if bx0 < b["x"] < bx0 + 90 and bz0 < b["z"] < bz0 + 90)
        if in_block >= 4:
            continue
        dist_center = math.hypot(cx + 150.0, cz + 120.0)
        # Try 4 quadrant lots inside each barren block
        offsets = [(-17.0, -17.0), (17.0, -17.0), (-17.0, 17.0), (17.0, 17.0)]
        for ox, oz in offsets:
            x = cx + ox + rng.uniform(-2.0, 2.0)
            z = cz + oz + rng.uniform(-2.0, 2.0)
            if dist_center < 280.0:
                # Downtown / Midtown commercial & brick mid-rise
                w = round(rng.uniform(14.0, 22.0), 1)
                d = round(rng.uniform(14.0, 22.0), 1)
                h = round(rng.uniform(12.0, 34.0), 1)
                mat = rng.choice(["brick", "limestone", "concrete", "glass", "bronze"])
                roof = "flat"
                name = rng.choice(["OKC Midtown Offices", "Bricktown Lofts", "Sheridan Commercial", "OKC Plaza Building"])
            elif dist_center < 460.0:
                # Neighborhood commercial strip / residential
                w = round(rng.uniform(11.0, 17.0), 1)
                d = round(rng.uniform(11.0, 16.0), 1)
                h = round(rng.uniform(6.5, 13.0), 1)
                mat = rng.choice(["house", "brick", "limestone", "house"])
                roof = "pitched" if mat == "house" else "flat"
                name = "OKC Neighborhood Home" if mat == "house" else "OKC Local Shop"
            else:
                # Outer OKC residential & light industrial
                w = round(rng.uniform(10.0, 15.0), 1)
                d = round(rng.uniform(10.0, 14.0), 1)
                h = round(rng.uniform(5.8, 9.5), 1)
                mat = rng.choice(["house", "house", "metal", "brick"])
                roof = "pitched" if mat == "house" else "flat"
                name = "OKC Residence" if mat == "house" else "OKC Service Warehouse"

            if near_road(x, z, w * 0.5, d * 0.5):
                continue
            if overlaps_existing(x, z, w * 0.5, d * 0.5):
                continue

            blds.append({
                "x": round(x, 1),
                "z": round(z, 1),
                "w": w,
                "d": d,
                "h": h,
                "mat": mat,
                "roof": roof,
                "name": name,
            })
            added += 1

data["buildings"] = blds
with open(path, "w") as f:
    json.dump(data, f, indent=2)
print(f"Added {added} realistic OKC infill buildings -> total={len(blds)}")
