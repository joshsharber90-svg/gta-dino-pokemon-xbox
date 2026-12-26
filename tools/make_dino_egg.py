#!/usr/bin/env python3
"""
Generate a realistic tapered ovoid dinosaur egg nestled in a twig-and-dirt nest rim
with an embedded speckled/mottled calcified eggshell texture (assets/models/dino_egg.glb).
100% outward winding (svol > 0 for DX11 LH CW), smooth normals, zero neon glow.
"""
import json, math, os, struct
from io import BytesIO
import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_PATH = os.path.join(ROOT, "assets", "models", "dino_egg.glb")

def make_speckled_texture(size=256):
    rng = np.random.default_rng(2026)
    y, x = np.mgrid[0:size, 0:size].astype(np.float32) / size
    # Subtle calcified mottling
    base = 0.84 + 0.05 * np.sin(x * 18.0) * np.cos(y * 14.0) + 0.03 * np.sin((x + y) * 31.0)
    r = base * 0.96
    g = base * 0.91
    b = base * 0.80
    # Add organic speckles & pores
    for _ in range(420):
        cx = rng.uniform(0, size)
        cy = rng.uniform(0, size)
        rad = rng.uniform(1.2, 5.5)
        dark = rng.uniform(0.32, 0.72)
        dx = np.minimum(np.abs(x * size - cx), size - np.abs(x * size - cx))
        dy = np.minimum(np.abs(y * size - cy), size - np.abs(y * size - cy))
        d2 = (dx * dx + dy * dy) / (rad * rad)
        m = np.clip(1.0 - d2, 0.0, 1.0) ** 1.6
        r = r * (1.0 - m * (1.0 - dark * 0.85))
        g = g * (1.0 - m * (1.0 - dark * 0.78))
        b = b * (1.0 - m * (1.0 - dark * 0.65))
    arr = np.stack([r, g, b], axis=-1)
    arr = np.clip(arr * 255.0, 0, 255).astype(np.uint8)
    buf = BytesIO()
    Image.fromarray(arr, "RGB").save(buf, format="JPEG", quality=88)
    return buf.getvalue()

def build_ovoid_egg(rx=0.27, ry=0.39, seg_u=28, seg_v=20, y_base=0.07):
    verts, norms, uvs, tris = [], [], [], []
    for iv in range(seg_v + 1):
        v = iv / seg_v
        phi = v * math.pi  # 0 (top tip) -> pi (bottom)
        sinp = math.sin(phi)
        cosp = math.cos(phi)
        # Tapered ovoid: narrower at top (+Y), fuller at bottom (-Y)
        taper = 1.0 - 0.24 * cosp
        y = y_base + ry * (1.0 + cosp)
        rad = rx * sinp * taper
        for iu in range(seg_u + 1):
            u = iu / seg_u
            theta = u * 2.0 * math.pi
            x = rad * math.cos(theta)
            z = rad * math.sin(theta)
            verts.append([x, y, z])
            uvs.append([u * 2.0, v * 2.0])
    verts = np.array(verts, dtype=np.float32)
    uvs = np.array(uvs, dtype=np.float32)
    stride = seg_u + 1
    for iv in range(seg_v):
        for iu in range(seg_u):
            a = iv * stride + iu
            b = a + 1
            c = a + stride
            d = c + 1
            if iv > 0:
                tris.append([a, b, c])
            if iv < seg_v - 1:
                tris.append([b, d, c])
    tris = np.array(tris, dtype=np.uint32)
    # Ensure positive signed volume (outward RH CCW = DX11 LH CW!)
    v0, v1, v2 = verts[tris[:, 0]], verts[tris[:, 1]], verts[tris[:, 2]]
    svol = float(np.sum(np.einsum("ij,ij->i", v0, np.cross(v1 - v0, v2 - v0))) / 6.0)
    if svol < 0:
        tris = tris[:, [0, 2, 1]]
        v0, v1, v2 = verts[tris[:, 0]], verts[tris[:, 1]], verts[tris[:, 2]]
    nrm = np.zeros_like(verts, dtype=np.float64)
    fn = np.cross(v1 - v0, v2 - v0)
    np.add.at(nrm, tris[:, 0], fn)
    np.add.at(nrm, tris[:, 1], fn)
    np.add.at(nrm, tris[:, 2], fn)
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-8)
    return verts, nrm.astype(np.float32), uvs, tris

def build_nest_rim(R=0.44, r_tube=0.11, seg_u=24, seg_v=12):
    """Organic twig-and-dirt nest rim resting flush on y=0."""
    verts, uvs, tris = [], [], []
    for iu in range(seg_u + 1):
        u = iu / seg_u
        theta = u * 2.0 * math.pi
        wobble = 1.0 + 0.08 * math.sin(theta * 5.0) + 0.05 * math.cos(theta * 9.0)
        rc = R * wobble
        for iv in range(seg_v + 1):
            v = iv / seg_v
            phi = v * 2.0 * math.pi
            rr = rc + r_tube * 1.15 * math.cos(phi)
            yy = max(0.0, r_tube * 0.72 * (1.0 + math.sin(phi)) * (0.9 + 0.15 * math.sin(theta * 7.0)))
            verts.append([rr * math.cos(theta), yy, rr * math.sin(theta)])
            uvs.append([u * 4.0, v * 2.0])
    verts = np.array(verts, dtype=np.float32)
    uvs = np.array(uvs, dtype=np.float32)
    stride = seg_v + 1
    for iu in range(seg_u):
        for iv in range(seg_v):
            a = iu * stride + iv
            b = a + 1
            c = a + stride
            d = c + 1
            tris.append([a, c, b])
            tris.append([b, c, d])
    tris = np.array(tris, dtype=np.uint32)
    v0, v1, v2 = verts[tris[:, 0]], verts[tris[:, 1]], verts[tris[:, 2]]
    svol = float(np.sum(np.einsum("ij,ij->i", v0, np.cross(v1 - v0, v2 - v0))) / 6.0)
    if svol < 0:
        tris = tris[:, [0, 2, 1]]
        v0, v1, v2 = verts[tris[:, 0]], verts[tris[:, 1]], verts[tris[:, 2]]
    nrm = np.zeros_like(verts, dtype=np.float64)
    fn = np.cross(v1 - v0, v2 - v0)
    np.add.at(nrm, tris[:, 0], fn)
    np.add.at(nrm, tris[:, 1], fn)
    np.add.at(nrm, tris[:, 2], fn)
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-8)
    return verts, nrm.astype(np.float32), uvs, tris

def main():
    tex_bytes = make_speckled_texture(256)
    ev, en, eu, et = build_ovoid_egg()
    nv, nn, nu, nt = build_nest_rim()

    bin_buf = bytearray()
    bvs, accs = [], []
    def add_bytes(raw, target=None):
        while len(bin_buf) % 4 != 0: bin_buf.append(0)
        off = len(bin_buf)
        bin_buf.extend(raw)
        bv = {"buffer": 0, "byteOffset": off, "byteLength": len(raw)}
        if target is not None: bv["target"] = target
        bvs.append(bv)
        return len(bvs) - 1

    def add_acc(arr, comp, typ, target, minmax=False):
        bvi = add_bytes(np.ascontiguousarray(arr).tobytes(), target)
        a = {"bufferView": bvi, "componentType": comp, "count": len(arr), "type": typ}
        if minmax:
            a["min"] = [float(x) for x in arr.min(axis=0)]
            a["max"] = [float(x) for x in arr.max(axis=0)]
        accs.append(a)
        return len(accs) - 1

    img_bv = add_bytes(tex_bytes)
    prims = [
        {
            "attributes": {
                "POSITION": add_acc(ev, 5126, "VEC3", 34962, True),
                "NORMAL":   add_acc(en, 5126, "VEC3", 34962),
                "TEXCOORD_0": add_acc(eu, 5126, "VEC2", 34962),
            },
            "indices": add_acc(et.ravel(), 5125, "SCALAR", 34963),
            "material": 0,
        },
        {
            "attributes": {
                "POSITION": add_acc(nv, 5126, "VEC3", 34962, True),
                "NORMAL":   add_acc(nn, 5126, "VEC3", 34962),
                "TEXCOORD_0": add_acc(nu, 5126, "VEC2", 34962),
            },
            "indices": add_acc(nt.ravel(), 5125, "SCALAR", 34963),
            "material": 1,
        }
    ]

    while len(bin_buf) % 4 != 0: bin_buf.append(0)
    gltf = {
        "asset": {"version": "2.0", "generator": "make_dino_egg.py"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"name": "DinoEggNest", "mesh": 0}],
        "meshes": [{"name": "DinoEggNest", "primitives": prims}],
        "images": [{"bufferView": img_bv, "mimeType": "image/jpeg"}],
        "textures": [{"source": 0}],
        "materials": [
            {
                "name": "EggShell",
                "pbrMetallicRoughness": {
                    "baseColorTexture": {"index": 0},
                    "baseColorFactor": [1.0, 1.0, 1.0, 1.0],
                    "metallicFactor": 0.0,
                    "roughnessFactor": 0.78,
                },
            },
            {
                "name": "TwigNest",
                "pbrMetallicRoughness": {
                    "baseColorFactor": [0.34, 0.24, 0.14, 1.0],
                    "metallicFactor": 0.0,
                    "roughnessFactor": 0.94,
                },
            },
        ],
        "bufferViews": bvs,
        "accessors": accs,
        "buffers": [{"byteLength": len(bin_buf)}],
    }
    jbytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    while len(jbytes) % 4 != 0: jbytes += b" "
    total = 12 + 8 + len(jbytes) + 8 + len(bin_buf)
    with open(OUT_PATH, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total))
        f.write(struct.pack("<II", len(jbytes), 0x4E4F534A) + jbytes)
        f.write(struct.pack("<II", len(bin_buf), 0x004E4942) + bytes(bin_buf))
    print(f"Built realistic dinosaur egg + nest -> {OUT_PATH} ({os.path.getsize(OUT_PATH)//1024} KB, egg tris={len(et)}, nest tris={len(nt)})")

if __name__ == "__main__":
    main()
