#!/usr/bin/env python3
"""
v3.2.0 Real Artist-Made CC0 12-Vehicle Importer (assets/models/car_*.glb)
- Sources: kayquer/rally-cars-low-poly-3d-models (CC0 1.0 Public Domain) — 12 distinct real artist-made car GLBs:
  0. car_sedan.glb       <- rally_sedan_granito.glb          (4.65m Sedan)
  1. car_pickup.glb      <- rally_pickup_obsidiana.glb       (5.25m Pickup Truck)
  2. car_suv.glb         <- rally_suv_aracati.glb            (4.85m SUV)
  3. car_concept.glb     <- rally_convertible_fornalha.glb   (4.55m Exotic Open-Top Roadster)
  4. car_muscle.glb      <- rally_coupe_basalto.glb          (4.60m Muscle Coupe)
  5. car_police.glb      <- rally_sedan_trovao.glb           (4.75m OKC Police Cruiser)
  6. car_hatchback.glb   <- street_hatchback_brigadeiro.glb  (4.20m Clean Street Hatchback)
  7. car_wagon.glb       <- street_wagon_rapadura.glb        (4.75m Clean Street Station Wagon)
  8. car_van.glb         <- rally_van_cafune.glb             (5.10m OKC Delivery Van)
  9. car_minivan.glb     <- street_minivan_pudim.glb         (4.95m Clean Street Minivan)
 10. car_streetcoupe.glb <- street_coupe_dengo.glb           (4.50m Clean Street GT Coupe)
 11. car_offroad.glb     <- rally_suv_caatinga.glb           (4.90m 4x4 Off-Road Trail SUV)
- Normalizes every car to exact engine conventions: +Z forward, centered in X/Z, tires grounded at y = 0.0,
  maps Body/Paint material to BodyPaint (for dynamic per-car color tinting in city_world.cpp!) and Glass to TintedGlass!
"""
import json, struct, math, urllib.request
from pathlib import Path
import numpy as np

OUT_DIR = Path("assets/models")
CACHE_DIR = Path("/tmp/cc0_cars")
CACHE_DIR.mkdir(parents=True, exist_ok=True)

KAY_URL = "https://raw.githubusercontent.com/kayquer/rally-cars-low-poly-3d-models/main/models"
CAR_MAP = [
    ("car_sedan.glb",       "rally_sedan_granito.glb",         4.65, False),
    ("car_pickup.glb",      "rally_pickup_obsidiana.glb",      5.25, False),
    ("car_suv.glb",         "rally_suv_aracati.glb",           4.85, False),
    ("car_concept.glb",     "rally_convertible_fornalha.glb",  4.55, False),
    ("car_muscle.glb",      "rally_coupe_basalto.glb",         4.60, False),
    ("car_police.glb",      "rally_sedan_trovao.glb",          4.75, True),
    ("car_hatchback.glb",   "street_hatchback_brigadeiro.glb", 4.20, False),
    ("car_wagon.glb",       "street_wagon_rapadura.glb",       4.75, False),
    ("car_van.glb",         "rally_van_cafune.glb",            5.10, False),
    ("car_minivan.glb",     "street_minivan_pudim.glb",        4.95, False),
    ("car_streetcoupe.glb", "street_coupe_dengo.glb",          4.50, False),
    ("car_offroad.glb",     "rally_suv_caatinga.glb",          4.90, False),
]

def load_glb(path):
    raw = Path(path).read_bytes()
    jl = struct.unpack_from("<I", raw, 12)[0]
    g = json.loads(raw[20:20+jl])
    bo = 20 + jl
    bl = struct.unpack_from("<I", raw, bo)[0]
    return g, bytearray(raw[bo+8:bo+8+bl])

def save_glb(path, g, b):
    j = json.dumps(g, separators=(",", ":")).encode()
    while len(j) % 4: j += b" "
    while len(b) % 4: b.append(0)
    total = 12 + 8 + len(j) + 8 + len(b)
    hdr = struct.pack("<3I", 0x46546C67, 2, total)
    out = hdr + struct.pack("<2I", len(j), 0x4E4F534A) + j + struct.pack("<2I", len(b), 0x004E4942) + bytes(b)
    Path(path).write_bytes(out)
    return len(out)

def node_local_mat(n):
    if "matrix" in n:
        return np.array(n["matrix"], dtype=np.float64).reshape(4, 4).T
    t = n.get("translation", [0.0, 0.0, 0.0])
    r = n.get("rotation", [0.0, 0.0, 0.0, 1.0])
    s = n.get("scale", [1.0, 1.0, 1.0])
    x, y, z, w = r
    R = np.array([
        [1-2*(y*y+z*z), 2*(x*y-z*w),   2*(x*z+y*w),   0],
        [2*(x*y+z*w),   1-2*(x*x+z*z), 2*(y*z-x*w),   0],
        [2*(x*z-y*w),   2*(y*z+x*w),   1-2*(x*x+y*y), 0],
        [0, 0, 0, 1],
    ], dtype=np.float64)
    S = np.diag([s[0], s[1], s[2], 1.0])
    T = np.eye(4); T[0,3], T[1,3], T[2,3] = t
    return T @ R @ S

def compute_world_bounds(g, b):
    nodes = g.get("nodes", [])
    parent = {}
    for i, n in enumerate(nodes):
        for ch in n.get("children", []):
            parent[ch] = i
    world = [None] * len(nodes)
    def get_w(i):
        if world[i] is not None: return world[i]
        M = node_local_mat(nodes[i])
        world[i] = (get_w(parent[i]) @ M) if i in parent else M
        return world[i]
    mins = np.array([1e9, 1e9, 1e9])
    maxs = np.array([-1e9, -1e9, -1e9])
    tris = 0
    for i, n in enumerate(nodes):
        if "mesh" not in n: continue
        W = get_w(i)
        mesh = g["meshes"][n["mesh"]]
        for prim in mesh["primitives"]:
            if "indices" in prim:
                tris += g["accessors"][prim["indices"]]["count"] // 3
            acc = g["accessors"][prim["attributes"]["POSITION"]]
            bv = g["bufferViews"][acc["bufferView"]]
            off = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
            cnt = acc["count"]
            pts = np.frombuffer(b, dtype=np.float32, count=cnt*3, offset=off).reshape(cnt, 3)
            pts_h = np.hstack([pts, np.ones((cnt, 1), dtype=np.float32)])
            wpts = (pts_h @ W.T)[:, :3]
            mins = np.minimum(mins, wpts.min(axis=0))
            maxs = np.maximum(maxs, wpts.max(axis=0))
    return mins, maxs, tris

for out_name, src_file, target_len, is_police in CAR_MAP:
    src_path = CACHE_DIR / src_file
    if not src_path.exists():
        urllib.request.urlretrieve(f"{KAY_URL}/{src_file}", src_path)
    g, b = load_glb(src_path)
    mins, maxs, tris = compute_world_bounds(g, b)
    ext = maxs - mins
    rot_y = 0.0
    if ext[0] > ext[2] * 1.15:
        rot_y = math.pi * 0.5
        cur_len = ext[0]
    else:
        cur_len = ext[2]
    scale = target_len / max(cur_len, 1e-4)
    cx = 0.5 * (mins[0] + maxs[0])
    cz = 0.5 * (mins[2] + maxs[2])
    ymin = mins[1]

    c, s_ang = math.cos(rot_y), math.sin(rot_y)
    rcx = c * cx + s_ang * cz
    rcz = -s_ang * cx + c * cz

    scene_idx = g.get("scene", 0)
    old_roots = list(g["scenes"][scene_idx]["nodes"])
    root_node = {
        "name": f"Normalized_{out_name.replace('.glb','')}",
        "children": old_roots,
        "translation": [float(-rcx * scale), float(-ymin * scale), float(-rcz * scale)],
        "rotation": [0.0, float(math.sin(rot_y * 0.5)), 0.0, float(math.cos(rot_y * 0.5))],
        "scale": [float(scale), float(scale), float(scale)],
    }
    root_idx = len(g["nodes"])
    g["nodes"].append(root_node)
    g["scenes"][scene_idx]["nodes"] = [root_idx]

    for m in g.get("materials", []):
        mn = m.get("name", "")
        ml = mn.lower()
        pbr = m.setdefault("pbrMetallicRoughness", {})
        if any(k in ml for k in ("body", "paint", "primary", "chassis", "car_")):
            if is_police:
                m["name"] = "DarkTrim"
                pbr["baseColorFactor"] = [0.08, 0.09, 0.11, 1.0]
                pbr["metallicFactor"] = 0.35
                pbr["roughnessFactor"] = 0.28
            else:
                m["name"] = "BodyPaint"
                pbr["metallicFactor"] = max(pbr.get("metallicFactor", 0.3), 0.35)
                pbr["roughnessFactor"] = min(pbr.get("roughnessFactor", 0.35), 0.30)
        elif any(k in ml for k in ("secondary", "stripe", "decal", "accent")) and is_police:
            m["name"] = "PoliceWhite"
            pbr["baseColorFactor"] = [0.95, 0.96, 0.98, 1.0]
            pbr["roughnessFactor"] = 0.30
        elif any(k in ml for k in ("glass", "window", "windshield")):
            m["name"] = "TintedGlass"
            pbr["baseColorFactor"] = [0.10, 0.14, 0.20, 0.58]
            pbr["roughnessFactor"] = 0.06
            pbr["metallicFactor"] = 0.10
            m["alphaMode"] = "BLEND"
        elif any(k in ml for k in ("chrome", "metal", "rim", "wheel")):
            m["name"] = "ChromeTrim"
        elif any(k in ml for k in ("tire", "rubber", "black")):
            m["name"] = "RubberTire"

    sz = save_glb(OUT_DIR / out_name, g, b)
    print(f"Imported CC0 {out_name:20s} <- {src_file:32s} | {sz//1024:4d} KB | tris={tris:5d} | len={target_len:.2f}m")
