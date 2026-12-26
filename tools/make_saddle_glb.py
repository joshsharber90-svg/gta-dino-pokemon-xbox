#!/usr/bin/env python3
"""Generate sculpted curved leather dinosaur saddle GLB (assets/models/saddle.glb)."""
import json, math, struct, os
import numpy as np

def make_loft(rings, segs=24, cap=True):
    verts, norms, uvs, tris = [], [], [], []
    n_rings = len(rings)
    for ri, ring in enumerate(rings):
        v = ri / max(1, n_rings - 1)
        for si in range(segs):
            u = si / segs
            x, y, z = ring[si]
            verts.append([x, y, z])
            uvs.append([u, v])
    for ri in range(n_rings - 1):
        for si in range(segs):
            sn = (si + 1) % segs
            a = ri * segs + si
            b = ri * segs + sn
            c = (ri + 1) * segs + sn
            d = (ri + 1) * segs + si
            tris.append([a, b, c])
            tris.append([a, c, d])
    if cap and n_rings >= 2:
        for end_ri, flip in [(0, True), (n_rings - 1, False)]:
            ring = rings[end_ri]
            cx = sum(p[0] for p in ring) / segs
            cy = sum(p[1] for p in ring) / segs
            cz = sum(p[2] for p in ring) / segs
            ci = len(verts)
            verts.append([cx, cy, cz])
            uvs.append([0.5, 0.0 if flip else 1.0])
            for si in range(segs):
                sn = (si + 1) % segs
                a = end_ri * segs + si
                b = end_ri * segs + sn
                tris.append([ci, b, a] if flip else [ci, a, b])
    p = np.array(verts, dtype=np.float32)
    t = np.array(tris, dtype=np.uint32)
    u = np.array(uvs, dtype=np.float32)
    n = compute_normals(p, t)
    return p, n, u, t

def compute_normals(p, t):
    n = np.zeros_like(p)
    v0, v1, v2 = p[t[:,0]], p[t[:,1]], p[t[:,2]]
    fn = np.cross(v1 - v0, v2 - v0)
    for k in range(3):
        np.add.at(n, t[:,k], fn)
    ln = np.linalg.norm(n, axis=1, keepdims=True)
    return n / np.maximum(ln, 1e-6)

def make_ellipsoid(cx, cy, cz, rx, ry, rz, lat=10, lon=18):
    verts, uvs, tris = [], [], []
    for i in range(lat + 1):
        phi = math.pi * i / lat
        sp, cp = math.sin(phi), math.cos(phi)
        for j in range(lon + 1):
            th = 2.0 * math.pi * j / lon
            verts.append([cx + rx * sp * math.cos(th), cy + ry * cp, cz + rz * sp * math.sin(th)])
            uvs.append([j / lon, i / lat])
    for i in range(lat):
        for j in range(lon):
            a = i * (lon + 1) + j
            b = a + 1
            c = a + (lon + 1) + 1
            d = a + (lon + 1)
            tris.append([a, d, c])
            tris.append([a, c, b])
    p = np.array(verts, dtype=np.float32)
    t = np.array(tris, dtype=np.uint32)
    u = np.array(uvs, dtype=np.float32)
    return p, compute_normals(p, t), u, t

def make_tube(pts, radii, segs=14):
    rings = []
    for i, (pt, r) in enumerate(zip(pts, radii)):
        p0 = np.array(pt, dtype=np.float64)
        if i == 0: tang = np.array(pts[1]) - p0
        elif i == len(pts) - 1: tang = p0 - np.array(pts[-2])
        else: tang = np.array(pts[i+1]) - np.array(pts[i-1])
        tang = tang / max(1e-6, np.linalg.norm(tang))
        up = np.array([0, 1, 0]) if abs(tang[1]) < 0.9 else np.array([1, 0, 0])
        side = np.cross(up, tang); side /= max(1e-6, np.linalg.norm(side))
        binorm = np.cross(tang, side)
        rx, ry = (r, r) if isinstance(r, (int, float)) else r
        ring = []
        for si in range(segs):
            th = 2.0 * math.pi * si / segs
            v = p0 + side * (rx * math.cos(th)) + binorm * (ry * math.sin(th))
            ring.append(v.tolist())
        rings.append(ring)
    return make_loft(rings, segs=segs, cap=True)

def merge_parts(parts):
    ps, ns, us, ts = [], [], [], []
    off = 0
    for p, n, u, t in parts:
        ps.append(p); ns.append(n); us.append(u); ts.append(t + off)
        off += len(p)
    return np.vstack(ps), np.vstack(ns), np.vstack(us), np.vstack(ts)

leather_main = []   # Warm rich saddle brown leather
leather_trim = []   # Dark espresso stitched leather (skirts, straps, bags)
brass_parts  = []   # Polished metallic brass buckles, rings, stirrups

# 1. Contoured curved leather seat (drapes smoothly over dino spine, dipped center, raised front pommel & rear cantle)
seat_rings = []
n_z = 16
segs = 24
for iz in range(n_z):
    tz = iz / (n_z - 1)  # 0 = rear (-Z), 1 = front (+Z)
    z = -0.58 + tz * 1.16
    # Raised cantle at back (tz near 0), dipped seat in middle, raised pommel at front (tz near 1)
    y_ridge = 0.14 + 0.16 * ((tz - 0.48) ** 2) * 3.8
    if tz > 0.80: y_ridge += 0.12 * ((tz - 0.80) / 0.20) ** 1.6
    if tz < 0.20: y_ridge += 0.14 * ((0.20 - tz) / 0.20) ** 1.5
    half_w = 0.44 * (0.65 + 0.35 * math.sin(math.pi * tz))
    thick = 0.055
    ring = []
    for si in range(segs):
        th = 2.0 * math.pi * si / segs
        # Cross-section: arch draped over dino back
        s = math.cos(th)       # -1..+1 left-right
        top = math.sin(th)     # >0 top surface, <0 underside
        x = s * half_w
        arch_drop = 0.16 * (s * s)
        y = y_ridge - arch_drop + top * thick * (0.85 if top > 0 else 0.55)
        ring.append([x, y, z])
    seat_rings.append(ring)
leather_main.append(make_loft(seat_rings, segs=segs, cap=True))

# Sculpted pommel horn (front +Z) & rounded cantle lip (rear -Z)
leather_main.append(make_ellipsoid(0.0, 0.34,  0.46, 0.16, 0.09, 0.11, lat=10, lon=18))
leather_main.append(make_ellipsoid(0.0, 0.32, -0.50, 0.26, 0.10, 0.10, lat=10, lon=18))

# 2. Draped curved side skirts (left & right)
for sx in (-1.0, 1.0):
    skirt_pts = [
        [sx * 0.34,  0.04, -0.44],
        [sx * 0.45, -0.10, -0.22],
        [sx * 0.48, -0.14,  0.02],
        [sx * 0.45, -0.10,  0.26],
        [sx * 0.34,  0.04,  0.42],
    ]
    leather_trim.append(make_tube(skirt_pts, [(0.045, 0.13), (0.048, 0.17), (0.050, 0.18), (0.048, 0.16), (0.042, 0.12)], segs=14))

# 3. Twin rounded leather saddlebags with flap + brass buckle clasps (rear flanks)
for sx in (-1.0, 1.0):
    leather_trim.append(make_ellipsoid(sx * 0.46, -0.06, -0.34, 0.11, 0.15, 0.18, lat=10, lon=16))
    leather_main.append(make_ellipsoid(sx * 0.48,  0.03, -0.34, 0.10, 0.06, 0.17, lat=8, lon=14))
    # Brass buckle clasp on each saddlebag
    brass_parts.append(make_ellipsoid(sx * 0.57, -0.03, -0.34, 0.022, 0.040, 0.045, lat=8, lon=12))
    # Brass D-ring at front pommel flank
    brass_parts.append(make_ellipsoid(sx * 0.34,  0.14,  0.34, 0.026, 0.036, 0.036, lat=8, lon=12))

# 4. Curved belly girth strap wrapping cleanly under dino torso
girth_pts = []
for i in range(17):
    ang = -0.35 + (math.pi + 0.70) * (i / 16.0)
    girth_pts.append([0.50 * math.cos(ang), -0.04 - 0.56 * math.sin(ang), 0.08])
leather_trim.append(make_tube(girth_pts, [(0.032, 0.065)] * len(girth_pts), segs=12))

# 5. Hanging stirrup leather straps + metallic brass stirrup irons
for sx in (-1.0, 1.0):
    strap_pts = [
        [sx * 0.44,  0.06, 0.06],
        [sx * 0.52, -0.18, 0.06],
        [sx * 0.54, -0.44, 0.06],
    ]
    leather_trim.append(make_tube(strap_pts, [(0.022, 0.038)] * 3, segs=10))
    # Stirrup iron loop
    st_pts = [
        [sx * 0.54, -0.44,  0.06],
        [sx * 0.54, -0.51,  0.13],
        [sx * 0.54, -0.58,  0.11],
        [sx * 0.54, -0.58,  0.01],
        [sx * 0.54, -0.51, -0.01],
        [sx * 0.54, -0.44,  0.06],
    ]
    brass_parts.append(make_tube(st_pts, [0.016] * len(st_pts), segs=8))

# Pack GLB 2.0 with 3 clean PBR materials (SaddleLeather, DarkLeather, BrassHardware)
groups = [
    ("SaddleLeather", [0.46, 0.25, 0.11, 1.0], 0.05, 0.62, merge_parts(leather_main)),
    ("DarkLeather",   [0.24, 0.13, 0.06, 1.0], 0.05, 0.72, merge_parts(leather_trim)),
    ("BrassHardware", [0.85, 0.68, 0.26, 1.0], 0.88, 0.28, merge_parts(brass_parts)),
]

bin_buf = bytearray()
buffer_views = []
accessors = []
materials = []
primitives = []

def append_data(arr, target=None):
    while len(bin_buf) % 4: bin_buf.append(0)
    off = len(bin_buf)
    raw = arr.tobytes()
    bin_buf.extend(raw)
    bv = {"buffer": 0, "byteOffset": off, "byteLength": len(raw)}
    if target is not None: bv["target"] = target
    bvi = len(buffer_views)
    buffer_views.append(bv)
    return bvi

for mi, (name, col, met, rough, (p, n, u, t)) in enumerate(groups):
    materials.append({
        "name": name,
        "pbrMetallicRoughness": {"baseColorFactor": col, "metallicFactor": met, "roughnessFactor": rough}
    })
    bv_p = append_data(p.astype(np.float32), 34962)
    bv_n = append_data(n.astype(np.float32), 34962)
    bv_u = append_data(u.astype(np.float32), 34962)
    bv_i = append_data(t.astype(np.uint32).ravel(), 34963)
    ap = len(accessors); accessors.append({"bufferView": bv_p, "componentType": 5126, "count": len(p), "type": "VEC3", "min": p.min(axis=0).tolist(), "max": p.max(axis=0).tolist()})
    an = len(accessors); accessors.append({"bufferView": bv_n, "componentType": 5126, "count": len(n), "type": "VEC3"})
    au = len(accessors); accessors.append({"bufferView": bv_u, "componentType": 5126, "count": len(u), "type": "VEC2"})
    ai = len(accessors); accessors.append({"bufferView": bv_i, "componentType": 5125, "count": int(t.size), "type": "SCALAR"})
    primitives.append({"attributes": {"POSITION": ap, "NORMAL": an, "TEXCOORD_0": au}, "indices": ai, "material": mi})

gltf = {
    "asset": {"version": "2.0", "generator": "make_saddle_glb.py"},
    "scene": 0,
    "scenes": [{"nodes": [0]}],
    "nodes": [{"name": "DinoSaddle", "mesh": 0}],
    "meshes": [{"name": "DinoSaddleMesh", "primitives": primitives}],
    "materials": materials,
    "buffers": [{"byteLength": len(bin_buf)}],
    "bufferViews": buffer_views,
    "accessors": accessors,
}
jbytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
while len(jbytes) % 4: jbytes += b" "
while len(bin_buf) % 4: bin_buf.append(0)
total = 12 + 8 + len(jbytes) + 8 + len(bin_buf)
out_path = "assets/models/saddle.glb"
with open(out_path, "wb") as f:
    f.write(struct.pack("<III", 0x46546C67, 2, total))
    f.write(struct.pack("<II", len(jbytes), 0x4E4F534A))
    f.write(jbytes)
    f.write(struct.pack("<II", len(bin_buf), 0x004E4942))
    f.write(bin_buf)
total_tris = sum(len(g[4][3]) for g in groups)
print(f"Wrote {out_path} ({total} bytes, {total_tris} tris)")
