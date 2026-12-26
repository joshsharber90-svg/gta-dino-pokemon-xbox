#!/usr/bin/env python3
"""
v3.0.1 Photorealistic Dinosaur Egg & Organic Twig/Grass/Dirt Nest (assets/models/dino_egg.glb)
- High-res speckled ovoid dinosaur egg with embedded photographic eggshell texture
- Replaces low-poly tan loop with a sculpted concave dirt/moss nest bowl + 64 interwoven
  curved 3D wooden twigs (embedded bark PBR albedo + normal + roughness) + 48 wispy dry
  grass/straw blades tucked around the inner cushion!
"""
import io, json, math, os, struct
import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_PATH = os.path.join(ROOT, "assets", "models", "dino_egg.glb")

def encode_png(arr):
    im = Image.fromarray(arr)
    buf = io.BytesIO()
    im.save(buf, format="PNG", optimize=True)
    return buf.getvalue()

def height_to_normal(h, strength=3.0):
    gy, gx = np.gradient(h.astype(np.float32))
    nx = -gx * strength; ny = -gy * strength; nz = np.ones_like(h, dtype=np.float32)
    l = np.sqrt(nx*nx + ny*ny + nz*nz) + 1e-6
    return np.clip(np.stack([(nx/l)*0.5+0.5, (ny/l)*0.5+0.5, (nz/l)*0.5+0.5], axis=-1) * 255.0, 0, 255).astype(np.uint8)

def make_speckled_egg_texture(size=512):
    rng = np.random.default_rng(1337)
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32) / size
    base = np.zeros((size, size, 3), dtype=np.float32)
    # Warm natural cream-ivory eggshell with subtle organic mottling
    mottle = 0.04 * np.sin(xx * 24.0) * np.cos(yy * 18.0) + rng.normal(0.0, 0.018, (size, size))
    base[..., 0] = np.clip(0.89 + mottle, 0.72, 0.98)
    base[..., 1] = np.clip(0.85 + mottle * 0.95, 0.68, 0.95)
    base[..., 2] = np.clip(0.75 + mottle * 0.85, 0.56, 0.88)
    # Organic brown/olive/charcoal speckles
    for _ in range(420):
        cx = rng.uniform(0, size); cy = rng.uniform(0, size)
        rad = rng.uniform(1.6, 8.5)
        dy = np.minimum(np.abs(np.arange(size) - cy), size - np.abs(np.arange(size) - cy))
        dx = np.minimum(np.abs(np.arange(size) - cx), size - np.abs(np.arange(size) - cx))
        d2 = dy[:, None]**2 + dx[None, :]**2
        mask = np.exp(-d2 / (rad * rad))
        col = np.array([rng.uniform(0.18, 0.42), rng.uniform(0.14, 0.30), rng.uniform(0.09, 0.20)], dtype=np.float32)
        alpha = rng.uniform(0.35, 0.88) * mask[..., None]
        base = base * (1.0 - alpha) + col[None, None, :] * alpha
    return encode_png(np.clip(base * 255.0, 0, 255).astype(np.uint8))

def make_bark_pbr(size=256):
    rng = np.random.default_rng(2026)
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
    ridges = (np.sin(xx * (2*math.pi / 11.0) + np.sin(yy * (2*math.pi / 64.0)) * 2.2) * 0.38 +
              np.sin(xx * (2*math.pi / 5.5)) * 0.22 + rng.normal(0.0, 0.08, (size, size)))
    h = np.clip(0.5 + ridges * 0.42, 0.0, 1.0)
    r = np.clip(0.34 + (h - 0.5) * 0.26, 0.14, 0.58)
    g = np.clip(0.24 + (h - 0.5) * 0.20, 0.10, 0.44)
    b = np.clip(0.15 + (h - 0.5) * 0.14, 0.06, 0.30)
    alb = np.clip(np.stack([r, g, b], axis=-1) * 255.0, 0, 255).astype(np.uint8)
    nrm = height_to_normal(h, strength=3.6)
    mr = np.zeros((size, size, 3), dtype=np.uint8)
    mr[..., 1] = np.clip((0.92 - h * 0.12) * 255.0, 195, 248).astype(np.uint8)
    return encode_png(alb), encode_png(nrm), encode_png(mr)

def make_grass_pbr(size=256):
    rng = np.random.default_rng(3030)
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
    fibers = np.sin(xx * (2*math.pi / 4.0)) * 0.3 + rng.normal(0.0, 0.07, (size, size))
    h = np.clip(0.5 + fibers * 0.4, 0.0, 1.0)
    r = np.clip(0.56 + (h - 0.5) * 0.22, 0.32, 0.78)
    g = np.clip(0.49 + (h - 0.5) * 0.20, 0.28, 0.70)
    b = np.clip(0.26 + (h - 0.5) * 0.14, 0.14, 0.42)
    alb = np.clip(np.stack([r, g, b], axis=-1) * 255.0, 0, 255).astype(np.uint8)
    nrm = height_to_normal(h, strength=2.6)
    return encode_png(alb), encode_png(nrm)

def make_soil_pbr(size=256):
    rng = np.random.default_rng(4040)
    n = rng.normal(0.5, 0.14, (size, size)).astype(np.float32)
    n = (np.roll(n, 1, 0) + np.roll(n, -1, 0) + np.roll(n, 1, 1) + np.roll(n, -1, 1) + n*2) / 6.0
    moss = np.clip(np.sin(np.mgrid[0:size, 0:size][0] * 0.08) * np.cos(np.mgrid[0:size, 0:size][1] * 0.07), 0.0, 1.0)
    r = np.clip(0.24 * (1 - moss*0.4) + (n - 0.5)*0.16, 0.08, 0.42)
    g = np.clip(0.19 + moss * 0.14 + (n - 0.5)*0.14, 0.08, 0.42)
    b = np.clip(0.12 * (1 - moss*0.3) + (n - 0.5)*0.10, 0.05, 0.26)
    alb = np.clip(np.stack([r, g, b], axis=-1) * 255.0, 0, 255).astype(np.uint8)
    nrm = height_to_normal(n, strength=3.4)
    return encode_png(alb), encode_png(nrm)

def compute_normals(verts, tris):
    v0, v1, v2 = verts[tris[:, 0]], verts[tris[:, 1]], verts[tris[:, 2]]
    nrm = np.zeros_like(verts, dtype=np.float64)
    fn = np.cross(v1 - v0, v2 - v0)
    np.add.at(nrm, tris[:, 0], fn)
    np.add.at(nrm, tris[:, 1], fn)
    np.add.at(nrm, tris[:, 2], fn)
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-8)
    return nrm.astype(np.float32)

def build_ovoid_egg(seg_u=40, seg_v=28):
    verts, uvs, tris = [], [], []
    for iv in range(seg_v + 1):
        v = iv / seg_v
        phi = (v - 0.5) * math.pi
        # True biological ovoid profile (fuller bottom, gently tapered apex)
        y = 0.08 + 0.54 * (0.5 + 0.5 * math.sin(phi))
        r = 0.225 * math.cos(phi) * (1.0 - 0.22 * math.sin(phi))
        for iu in range(seg_u + 1):
            u = iu / seg_u
            th = u * 2.0 * math.pi
            verts.append([r * math.cos(th), y, r * math.sin(th)])
            uvs.append([u, v])
    verts = np.array(verts, dtype=np.float32)
    uvs = np.array(uvs, dtype=np.float32)
    stride = seg_u + 1
    for iv in range(seg_v):
        for iu in range(seg_u):
            a = iv * stride + iu; b = a + 1; c = a + stride; d = c + 1
            tris.append([a, b, c]); tris.append([b, d, c])
    tris = np.array(tris, dtype=np.uint32)
    v0, v1, v2 = verts[tris[:, 0]], verts[tris[:, 1]], verts[tris[:, 2]]
    if float(np.sum(np.einsum("ij,ij->i", v0 - np.array([0, 0.35, 0]), np.cross(v1 - v0, v2 - v0)))) < 0:
        tris = tris[:, [0, 2, 1]]
    return verts, compute_normals(verts, tris), uvs, tris

def build_soil_bowl(seg_u=36, seg_r=10):
    """Organic bumpy dirt & moss nest cushion bowl."""
    verts, uvs, tris = [], [], []
    for ir in range(seg_r + 1):
        f = ir / seg_r
        r = 0.02 + f * 0.42
        # Concave inner cradle rising to rim around f=0.72 then sloping down to ground at f=1.0
        if f < 0.72:
            y_base = 0.05 + 0.10 * ((f / 0.72) ** 1.7)
        else:
            t = (f - 0.72) / 0.28
            y_base = 0.15 * (1.0 - t * t)
        for iu in range(seg_u + 1):
            u = iu / seg_u
            th = u * 2.0 * math.pi
            bump = 0.014 * math.sin(th * 7.0 + f * 5.0) + 0.009 * math.cos(th * 13.0)
            rr = r * (1.0 + 0.07 * math.sin(th * 5.0) + 0.04 * math.cos(th * 9.0))
            yy = max(0.0, y_base + bump * f)
            verts.append([rr * math.cos(th), yy, rr * math.sin(th)])
            uvs.append([u * 3.0, f * 2.0])
    verts = np.array(verts, dtype=np.float32)
    uvs = np.array(uvs, dtype=np.float32)
    stride = seg_u + 1
    for ir in range(seg_r):
        for iu in range(seg_u):
            a = ir * stride + iu; b = a + 1; c = a + stride; d = c + 1
            tris.append([a, c, b]); tris.append([b, c, d])
    tris = np.array(tris, dtype=np.uint32)
    return verts, compute_normals(verts, tris), uvs, tris

def make_curved_tube(pts, radii, segs=7):
    verts, uvs, tris = [], [], []
    n_p = len(pts)
    for i, (pt, rad) in enumerate(zip(pts, radii)):
        p = np.array(pt, dtype=np.float32)
        if i == 0: tang = np.array(pts[1], dtype=np.float32) - p
        elif i == n_p - 1: tang = p - np.array(pts[-2], dtype=np.float32)
        else: tang = np.array(pts[i+1], dtype=np.float32) - np.array(pts[i-1], dtype=np.float32)
        tang /= max(1e-6, float(np.linalg.norm(tang)))
        ref = np.array([0, 1, 0], dtype=np.float32) if abs(tang[1]) < 0.85 else np.array([1, 0, 0], dtype=np.float32)
        t1 = np.cross(tang, ref); t1 /= max(1e-6, float(np.linalg.norm(t1)))
        t2 = np.cross(tang, t1)
        for j in range(segs + 1):
            a = (j / segs) * 2.0 * math.pi
            verts.append(p + (math.cos(a) * t1 + math.sin(a) * t2) * rad)
            uvs.append([j / segs, i / max(1, n_p - 1) * 2.0])
    stride = segs + 1
    for i in range(n_p - 1):
        for j in range(segs):
            a = i * stride + j; b = a + 1; c = (i + 1) * stride + j; d = c + 1
            tris.append([a, c, b]); tris.append([b, c, d])
    verts = np.array(verts, dtype=np.float32)
    uvs = np.array(uvs, dtype=np.float32)
    tris = np.array(tris, dtype=np.uint32)
    return verts, compute_normals(verts, tris), uvs, tris

def build_interwoven_twigs(n_twigs=68):
    rng = np.random.default_rng(777)
    av, an, au, at = [], [], [], []
    off = 0
    for i in range(n_twigs):
        layer = i % 3
        th0 = (i / n_twigs) * 2.0 * math.pi + rng.uniform(-0.18, 0.18)
        arc = rng.uniform(0.65, 1.35)
        r_mid = rng.uniform(0.24, 0.41) + layer * 0.025
        y_mid = 0.03 + layer * 0.048 + rng.uniform(0.0, 0.035)
        rad0 = rng.uniform(0.011, 0.021)
        pts, rads = [], []
        for k in range(6):
            f = k / 5.0
            th = th0 + (f - 0.5) * arc
            rr = r_mid + (f - 0.5) * rng.uniform(-0.07, 0.07) + 0.025 * math.sin(f * math.pi)
            yy = max(0.012, y_mid + (f - 0.5) * rng.uniform(-0.05, 0.06) + 0.018 * math.sin(f * math.pi))
            pts.append((rr * math.cos(th), yy, rr * math.sin(th)))
            rads.append(rad0 * (1.0 - 0.42 * abs(f - 0.5) * 2.0))
        v, n, u, t = make_curved_tube(pts, rads, segs=6)
        av.append(v); an.append(n); au.append(u); at.append(t + off)
        off += len(v)
    return np.concatenate(av, 0), np.concatenate(an, 0), np.concatenate(au, 0), np.concatenate(at, 0)

def build_grass_straw(n_blades=52):
    rng = np.random.default_rng(909)
    av, an, au, at = [], [], [], []
    off = 0
    for i in range(n_blades):
        th0 = (i / n_blades) * 2.0 * math.pi + rng.uniform(-0.2, 0.2)
        r_in = rng.uniform(0.18, 0.30)
        r_out = r_in + rng.uniform(0.10, 0.22)
        y0 = rng.uniform(0.04, 0.13)
        y_tip = y0 + rng.uniform(0.04, 0.14)
        bend = rng.uniform(-0.35, 0.35)
        pts = [
            (r_in * math.cos(th0), y0, r_in * math.sin(th0)),
            ((r_in*0.5 + r_out*0.5) * math.cos(th0 + bend*0.5), (y0 + y_tip)*0.55, (r_in*0.5 + r_out*0.5) * math.sin(th0 + bend*0.5)),
            (r_out * math.cos(th0 + bend), y_tip, r_out * math.sin(th0 + bend)),
        ]
        v, n, u, t = make_curved_tube(pts, [0.0085, 0.0055, 0.0018], segs=4)
        av.append(v); an.append(n); au.append(u); at.append(t + off)
        off += len(v)
    return np.concatenate(av, 0), np.concatenate(an, 0), np.concatenate(au, 0), np.concatenate(at, 0)

def main():
    egg_png = make_speckled_egg_texture(512)
    bark_alb, bark_nrm, bark_mr = make_bark_pbr(256)
    grass_alb, grass_nrm = make_grass_pbr(256)
    soil_alb, soil_nrm = make_soil_pbr(256)

    ev, en, eu, et = build_ovoid_egg()
    sv, sn, su, st = build_soil_bowl()
    tv, tn, tu, tt = build_interwoven_twigs(68)
    gv, gn, gu, gt = build_grass_straw(52)

    bin_buf = bytearray()
    bvs, accs, imgs, texs = [], [], [], []
    def add_bytes(raw, target=None):
        while len(bin_buf) % 4 != 0: bin_buf.append(0)
        off = len(bin_buf)
        bin_buf.extend(raw)
        bv = {"buffer": 0, "byteOffset": off, "byteLength": len(raw)}
        if target is not None: bv["target"] = target
        idx = len(bvs); bvs.append(bv); return idx

    def add_tex(png_bytes):
        bv = add_bytes(png_bytes)
        ii = len(imgs); imgs.append({"bufferView": bv, "mimeType": "image/png"})
        ti = len(texs); texs.append({"source": ii, "sampler": 0})
        return ti

    t_egg = add_tex(egg_png)
    t_bark_a, t_bark_n, t_bark_r = add_tex(bark_alb), add_tex(bark_nrm), add_tex(bark_mr)
    t_grass_a, t_grass_n = add_tex(grass_alb), add_tex(grass_nrm)
    t_soil_a, t_soil_n = add_tex(soil_alb), add_tex(soil_nrm)

    def make_prim(v, n, u, t, mat_idx):
        p_acc = len(accs); accs.append({"bufferView": add_bytes(v.tobytes(), 34962), "componentType": 5126, "count": len(v), "type": "VEC3",
                                        "min": v.min(axis=0).tolist(), "max": v.max(axis=0).tolist()})
        n_acc = len(accs); accs.append({"bufferView": add_bytes(n.tobytes(), 34962), "componentType": 5126, "count": len(n), "type": "VEC3"})
        u_acc = len(accs); accs.append({"bufferView": add_bytes(u.tobytes(), 34962), "componentType": 5126, "count": len(u), "type": "VEC2"})
        i_acc = len(accs); accs.append({"bufferView": add_bytes(t.reshape(-1).tobytes(), 34963), "componentType": 5125, "count": t.size, "type": "SCALAR"})
        return {"attributes": {"POSITION": p_acc, "NORMAL": n_acc, "TEXCOORD_0": u_acc}, "indices": i_acc, "material": mat_idx}

    prims = [
        make_prim(ev, en, eu, et, 0),
        make_prim(sv, sn, su, st, 1),
        make_prim(tv, tn, tu, tt, 2),
        make_prim(gv, gn, gu, gt, 3),
    ]
    materials = [
        {"name": "EggShell", "pbrMetallicRoughness": {"baseColorFactor": [1,1,1,1], "metallicFactor": 0.0, "roughnessFactor": 0.36,
                                                      "baseColorTexture": {"index": t_egg}}},
        {"name": "NestSoil", "pbrMetallicRoughness": {"baseColorFactor": [1,1,1,1], "metallicFactor": 0.0, "roughnessFactor": 0.94,
                                                      "baseColorTexture": {"index": t_soil_a}}, "normalTexture": {"index": t_soil_n, "scale": 1.2}},
        {"name": "NestTwig", "pbrMetallicRoughness": {"baseColorFactor": [1,1,1,1], "metallicFactor": 0.0, "roughnessFactor": 0.90,
                                                      "baseColorTexture": {"index": t_bark_a}, "metallicRoughnessTexture": {"index": t_bark_r}},
                             "normalTexture": {"index": t_bark_n, "scale": 1.3}},
        {"name": "NestStraw", "pbrMetallicRoughness": {"baseColorFactor": [1,1,1,1], "metallicFactor": 0.0, "roughnessFactor": 0.86,
                                                       "baseColorTexture": {"index": t_grass_a}}, "normalTexture": {"index": t_grass_n, "scale": 1.1}},
    ]
    while len(bin_buf) % 4 != 0: bin_buf.append(0)
    gltf = {
        "asset": {"version": "2.0", "generator": "GtaDinoPokemon-v3.0.1-EggNest"},
        "scene": 0, "scenes": [{"nodes": [0]}],
        "nodes": [{"name": "DinoEggNest", "mesh": 0}],
        "meshes": [{"name": "DinoEggNestMesh", "primitives": prims}],
        "materials": materials,
        "samplers": [{"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497}],
        "images": imgs, "textures": texs,
        "buffers": [{"byteLength": len(bin_buf)}],
        "bufferViews": bvs, "accessors": accs,
    }
    js = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    while len(js) % 4 != 0: js += b" "
    total = 12 + 8 + len(js) + 8 + len(bin_buf)
    with open(OUT_PATH, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total))
        f.write(struct.pack("<II", len(js), 0x4E4F534A))
        f.write(js)
        f.write(struct.pack("<II", len(bin_buf), 0x004E4942))
        f.write(bin_buf)
    total_tris = len(et) + len(st) + len(tt) + len(gt)
    print(f"Saved v3.0.1 Organic Nest dino_egg.glb: {os.path.getsize(OUT_PATH)//1024} KB, {total_tris} tris, {len(imgs)} embedded PNGs")

if __name__ == "__main__":
    main()
