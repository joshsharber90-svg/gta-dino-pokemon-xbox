#!/usr/bin/env python3
"""
v3.1.0 Photorealistic CC0 MakeHuman (hm08) Character with Real 3D Tailored Clothing & Layered Hair
- Keeps MakeHuman hm08 (CC0 1.0) sculpted face, eyes, ears, neck, and 5-finger hands with fingernails
- Hides covered torso/leg/foot body faces underneath real 3D draped garments (ZERO saw-tooth seams, ZERO poke-through!)
- Real 3D Tailored Casual Jacket: relaxed torso shell, folded bottom hem, crisp rolled collar, front zip placket,
  full-length sleeves with smooth shoulder caps & crisp rolled wrist cuffs
- Real 3D Straight-Leg Denim Jeans: waist/hip yoke + relaxed straight pant legs with subtle fabric folds & stacked cuffs
- Snug 3D Leather Belt + Brushed Steel Buckle (flush with waist, ZERO floating!)
- Real 3D Lace-Up Leather Work Boots with lugged outsoles
- Multi-Layered Tousled 3D Short Hair (tapered under-layer + 56 sculpted overlapping hair locks, natural side-part & matte PBR!)
- Exact 15-joint skeleton, smooth deformation weights, 5 animations (Idle, Walk, Run, Ride, TPose), HumanAppearance materials!
"""
import io, json, math, os, struct, urllib.request
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_PATH = os.path.join(ROOT, "assets", "models", "soldier.glb")
CACHE_DIR = "/tmp/mh_cc0"
os.makedirs(CACHE_DIR, exist_ok=True)

MH_BASE_URL = "https://raw.githubusercontent.com/makehumancommunity/makehuman/master/makehuman/data"
REQUIRED_FILES = {
    "base.obj":          f"{MH_BASE_URL}/3dobjs/base.obj",
    "male_young.target": f"{MH_BASE_URL}/targets/macrodetails/caucasian-male-young.target",
}
for fname, url in REQUIRED_FILES.items():
    fpath = os.path.join(CACHE_DIR, fname)
    if not os.path.exists(fpath) or os.path.getsize(fpath) < 1000:
        urllib.request.urlretrieve(url, fpath)

def encode_png(arr):
    im = Image.fromarray(arr)
    buf = io.BytesIO()
    im.save(buf, format="PNG", optimize=True)
    return buf.getvalue()

def height_to_normal(h, strength=2.0):
    gy, gx = np.gradient(h.astype(np.float32))
    nx = -gx * strength; ny = -gy * strength; nz = np.ones_like(h, dtype=np.float32)
    l = np.sqrt(nx*nx + ny*ny + nz*nz) + 1e-6
    return np.clip(np.stack([(nx/l)*0.5+0.5, (ny/l)*0.5+0.5, (nz/l)*0.5+0.5], axis=-1) * 255.0, 0, 255).astype(np.uint8)

def load_obj_with_groups(path):
    verts, uvs = [], []
    groups = {}
    cur_g = "default"
    for line in open(path):
        if line.startswith("v "):
            p = line.split()
            verts.append([float(p[1]), float(p[2]), float(p[3])])
        elif line.startswith("vt "):
            p = line.split()
            uvs.append([float(p[1]), 1.0 - float(p[2])])
        elif line.startswith("g "):
            cur_g = line.strip().split()[1]
            groups.setdefault(cur_g, [])
        elif line.startswith("f "):
            toks = line.strip().split()[1:]
            face = []
            for t in toks:
                ps = t.split("/")
                vi = int(ps[0]) - 1
                ti = int(ps[1]) - 1 if len(ps) > 1 and ps[1] else 0
                face.append((vi, ti))
            groups.setdefault(cur_g, []).append(face)
    return np.array(verts, dtype=np.float64), np.array(uvs, dtype=np.float64), groups

def compute_vertex_normals(pos, tris):
    nrm = np.zeros_like(pos, dtype=np.float64)
    v0, v1, v2 = pos[tris[:, 0]], pos[tris[:, 1]], pos[tris[:, 2]]
    fn = np.cross(v1 - v0, v2 - v0)
    np.add.at(nrm, tris[:, 0], fn)
    np.add.at(nrm, tris[:, 1], fn)
    np.add.at(nrm, tris[:, 2], fn)
    lens = np.linalg.norm(nrm, axis=1, keepdims=True)
    return (nrm / np.maximum(lens, 1e-8)).astype(np.float32)

# ==============================================================================
# 1. LOAD CC0 MAKEHUMAN hm08 + MALE_YOUNG MORPH TARGET
# ==============================================================================
raw_v, raw_uv, groups = load_obj_with_groups(os.path.join(CACHE_DIR, "base.obj"))
for line in open(os.path.join(CACHE_DIR, "male_young.target")):
    s = line.strip()
    if not s or s.startswith("#"): continue
    ps = s.split()
    if len(ps) == 4:
        idx = int(ps[0])
        if 0 <= idx < len(raw_v):
            raw_v[idx, 0] += float(ps[1]) * 0.90
            raw_v[idx, 1] += float(ps[2]) * 0.90
            raw_v[idx, 2] += float(ps[3]) * 0.90

body_faces = groups["body"]
body_vids = sorted({vi for f in body_faces for (vi, _) in f})
bv_raw = raw_v[body_vids]
y_min_raw, y_max_raw = bv_raw[:, 1].min(), bv_raw[:, 1].max()
SCALE = 1.78 / (y_max_raw - y_min_raw)

verts_m = np.zeros_like(raw_v)
verts_m[:, 0] = raw_v[:, 0] * SCALE
verts_m[:, 1] = (raw_v[:, 1] - y_min_raw) * SCALE
verts_m[:, 2] = raw_v[:, 2] * SCALE

def joint_center(gname):
    ids = list({vi for f in groups[gname] for (vi, _) in f})
    return verts_m[ids].mean(axis=0)

J_APOSE = [
    ("Hips",       -1, joint_center("joint-pelvis")),       # 0
    ("Spine",       0, joint_center("joint-spine-3")),      # 1
    ("Chest",       1, joint_center("joint-spine-1")),      # 2
    ("Neck",        2, joint_center("joint-neck")),         # 3
    ("Head",        3, joint_center("joint-head")),         # 4
    ("UpperArmL",   2, joint_center("joint-l-shoulder")),   # 5
    ("ForearmL",    5, joint_center("joint-l-elbow")),      # 6
    ("UpperArmR",   2, joint_center("joint-r-shoulder")),   # 7
    ("ForearmR",    7, joint_center("joint-r-elbow")),      # 8
    ("ThighL",      0, joint_center("joint-l-upper-leg")),  # 9
    ("ShinL",       9, joint_center("joint-l-knee")),       # 10
    ("FootL",      10, joint_center("joint-l-ankle")),      # 11
    ("ThighR",      0, joint_center("joint-r-upper-leg")),  # 12
    ("ShinR",      12, joint_center("joint-r-knee")),       # 13
    ("FootR",      13, joint_center("joint-r-ankle")),      # 14
]
l_hand_pos = joint_center("joint-l-hand")
r_hand_pos = joint_center("joint-r-hand")
l_eye_pos  = joint_center("joint-l-eye")
r_eye_pos  = joint_center("joint-r-eye")
neck_pos   = J_APOSE[3][2]
head_pos   = J_APOSE[4][2]

# ==============================================================================
# 2. GENERATE PBR TEXTURES (1:1 UV-BAKED SKIN, EYES, HAIR, JACKET, DENIM, LEATHER)
# ==============================================================================
def make_pbr_textures():
    tex = {}
    rng = np.random.default_rng(2026)

    # 1. 1024x1024 1:1 UV-Baked Photographic Skin PBR
    ssz = 1024
    pores = rng.normal(0.5, 0.06, (ssz, ssz)).astype(np.float32)
    for _ in range(2):
        pores = (np.roll(pores, 1, 0) + np.roll(pores, -1, 0) + np.roll(pores, 1, 1) + np.roll(pores, -1, 1) + pores*2.0) / 6.0
    lum = np.clip(0.95 + (pores - 0.5) * 0.07, 0.88, 1.0)
    skin_rgb = np.stack([lum * 1.02, lum * 0.99, lum * 0.95], axis=-1)

    ov_brow = Image.new("L", (ssz, ssz), 0)
    ov_lip  = Image.new("L", (ssz, ssz), 0)
    ov_ao   = Image.new("L", (ssz, ssz), 0)
    db, dl, da = ImageDraw.Draw(ov_brow), ImageDraw.Draw(ov_lip), ImageDraw.Draw(ov_ao)

    for f in body_faces:
        vids = [vi for (vi, _) in f]
        p = verts_m[vids].mean(axis=0)
        x, y, z = p
        if y < 1.56 or z < 0.06: continue
        poly = [(raw_uv[ti][0] * ssz, raw_uv[ti][1] * ssz) for (_, ti) in f]
        us = [pt[0] for pt in poly]; vs = [pt[1] for pt in poly]
        if max(us) - min(us) > ssz * 0.15 or max(vs) - min(vs) > ssz * 0.15: continue

        if 0.013 < abs(x) < 0.050 and z > 0.116:
            arch_y = 1.689 + 0.0045 * math.sin(((abs(x) - 0.013) / 0.037) * math.pi)
            if abs(y - arch_y) < 0.0042:
                db.polygon(poly, fill=230)
        if abs(x) < 0.023 and 1.601 < y < 1.614 and z > 0.123:
            dl.polygon(poly, fill=180)
        if (0.014 < abs(x) < 0.048 and 1.656 < y < 1.678 and z > 0.115) or (abs(x) < 0.016 and 1.622 < y < 1.630 and z > 0.125):
            da.polygon(poly, fill=115)

    b_mask = np.array(ov_brow.filter(ImageFilter.GaussianBlur(radius=3.2)), dtype=np.float32) / 255.0
    l_mask = np.array(ov_lip.filter(ImageFilter.GaussianBlur(radius=4.5)),  dtype=np.float32) / 255.0
    a_mask = np.array(ov_ao.filter(ImageFilter.GaussianBlur(radius=6.0)),   dtype=np.float32) / 255.0

    brow_col = np.array([0.22, 0.15, 0.10], dtype=np.float32)
    lip_col  = np.array([0.84, 0.59, 0.53], dtype=np.float32)
    skin_rgb = skin_rgb * (1.0 - a_mask[..., None] * 0.16)
    skin_rgb = skin_rgb * (1.0 - l_mask[..., None] * 0.50) + lip_col[None, None, :] * (l_mask[..., None] * 0.50)
    skin_rgb = skin_rgb * (1.0 - b_mask[..., None] * 0.84) + brow_col[None, None, :] * (b_mask[..., None] * 0.84)

    sk_alb = np.clip(skin_rgb * 255.0, 0, 255).astype(np.uint8)
    sk_nrm = height_to_normal(pores, strength=0.65)
    sk_mr = np.zeros((ssz, ssz, 3), dtype=np.uint8)
    sk_mr[..., 1] = np.clip((0.66 + (0.5 - pores) * 0.10) * 255.0, 152, 202).astype(np.uint8)
    tex["skin"] = (encode_png(sk_alb), encode_png(sk_nrm), encode_png(sk_mr))

    # 2. Photographic Eye Texture (256x256)
    esz = 256
    ey, ex = np.mgrid[0:esz, 0:esz].astype(np.float32)
    dx = (ex - esz * 0.5) / (esz * 0.5); dy = (ey - esz * 0.5) / (esz * 0.5)
    rad = np.sqrt(dx*dx + dy*dy); ang = np.arctan2(dy, dx)
    ir = np.zeros((esz, esz, 3), dtype=np.float32)
    scl_shade = np.clip(0.95 - 0.16 * np.clip(rad - 0.48, 0.0, 1.0), 0.72, 0.96)
    ir[..., 0] = scl_shade; ir[..., 1] = scl_shade * 0.985; ir[..., 2] = scl_shade * 0.965
    in_iris = rad < 0.44; rn = rad / 0.44
    fibers = 0.5 + 0.24 * np.sin(ang * 36.0 + rn * 6.0) + 0.16 * np.sin(ang * 67.0 - rn * 9.0) + 0.10 * np.cos(ang * 17.0)
    limbal = np.clip((rn - 0.78) / 0.22, 0.0, 1.0); collar = np.exp(-((rn - 0.42) / 0.15) ** 2)
    ir[in_iris, 0] = np.clip((0.30 + fibers * 0.22 + collar * 0.16) * (1.0 - limbal * 0.76), 0.04, 0.80)[in_iris]
    ir[in_iris, 1] = np.clip((0.23 + fibers * 0.17 + collar * 0.11) * (1.0 - limbal * 0.78), 0.03, 0.66)[in_iris]
    ir[in_iris, 2] = np.clip((0.14 + fibers * 0.11) * (1.0 - limbal * 0.80), 0.02, 0.48)[in_iris]
    ir[rad < 0.16] = [0.02, 0.02, 0.025]
    glint = np.exp(-(((dx + 0.09)**2 + (dy + 0.11)**2) / (0.045**2)))
    ir = np.clip(ir + glint[..., None] * 0.82, 0.0, 1.0)
    tex["eye"] = encode_png((ir * 255.0).astype(np.uint8))

    # 3. Fine Natural Hair-Strand PBR (512x512, matte!)
    sz = 512
    yy, xx = np.mgrid[0:sz, 0:sz].astype(np.float32)
    strands = (np.sin(xx * (2*math.pi / 3.2) + np.sin(yy * (2*math.pi / 64.0)) * 2.4) * 0.36 +
               np.sin(xx * (2*math.pi / 7.0) + np.cos(yy * (2*math.pi / 48.0)) * 1.6) * 0.26 +
               rng.normal(0.0, 0.07, (sz, sz)))
    h_hair = 0.5 + strands * 0.45
    h_lum = np.clip(0.80 + strands * 0.28, 0.46, 1.0)
    hr_alb = np.clip(np.stack([h_lum, h_lum * 0.98, h_lum * 0.96], axis=-1) * 255.0, 0, 255).astype(np.uint8)
    hr_nrm = height_to_normal(h_hair, strength=3.4)
    hr_mr = np.zeros((sz, sz, 3), dtype=np.uint8)
    hr_mr[..., 1] = np.clip((0.80 - strands * 0.10) * 255.0, 175, 235).astype(np.uint8)
    tex["hair"] = (encode_png(hr_alb), encode_png(hr_nrm), encode_png(hr_mr))

    # 4. Woven Heavy Cotton/Canvas Jacket PBR (512x512)
    warp = np.sin(xx * (2*math.pi / 3.5)) * 0.5 + 0.5
    weft = np.sin(yy * (2*math.pi / 3.5)) * 0.5 + 0.5
    twill = np.sin((xx + yy * 0.60) * (2*math.pi / 4.5)) * 0.5 + 0.5
    folds = 0.09 * np.sin(yy * (2*math.pi / 85.0) + np.sin(xx * (2*math.pi / 110.0)) * 1.8)
    h_jac = 0.40 * twill + 0.22 * warp + 0.18 * weft + folds + rng.normal(0.0, 0.025, (sz, sz))
    j_lum = np.clip(0.88 + (h_jac - 0.48) * 0.24, 0.68, 1.0)
    jc_alb = np.clip(np.stack([j_lum, j_lum, j_lum], axis=-1) * 255.0, 0, 255).astype(np.uint8)
    jc_nrm = height_to_normal(h_jac, strength=2.2)
    jc_mr = np.zeros((sz, sz, 3), dtype=np.uint8)
    jc_mr[..., 1] = np.clip((0.90 + (0.5 - h_jac) * 0.08) * 255.0, 208, 250).astype(np.uint8)
    tex["jacket"] = (encode_png(jc_alb), encode_png(jc_nrm), encode_png(jc_mr))

    # 5. Diagonal Denim Twill Jeans PBR (512x512)
    d_twill = np.sin((xx * 1.0 + yy * 0.72) * (2*math.pi / 3.6)) * 0.5 + 0.5
    d_slub = np.sin(yy * (2*math.pi / 18.0)) * 0.12 + rng.normal(0.0, 0.03, (sz, sz))
    d_fold = 0.08 * np.sin(yy * (2*math.pi / 72.0) + np.sin(xx * (2*math.pi / 140.0)) * 1.3)
    h_den = 0.54 * d_twill + 0.22 * d_slub + d_fold
    d_lum = np.clip(0.86 + (h_den - 0.45) * 0.24, 0.64, 1.0)
    dn_alb = np.clip(np.stack([d_lum * 0.98, d_lum * 0.99, d_lum], axis=-1) * 255.0, 0, 255).astype(np.uint8)
    dn_nrm = height_to_normal(h_den, strength=2.2)
    dn_mr = np.zeros((sz, sz, 3), dtype=np.uint8)
    dn_mr[..., 1] = np.clip((0.88 + (0.5 - h_den) * 0.10) * 255.0, 202, 248).astype(np.uint8)
    tex["denim"] = (encode_png(dn_alb), encode_png(dn_nrm), encode_png(dn_mr))

    # 6. Pebbled Leather (Boots & Belt) PBR (256x256)
    lsz = 256
    lp = rng.normal(0.5, 0.10, (lsz, lsz)).astype(np.float32)
    lp = (np.roll(lp, 1, 0) + np.roll(lp, -1, 0) + np.roll(lp, 1, 1) + np.roll(lp, -1, 1) + lp*2) / 6.0
    l_lum = np.clip(0.84 + (lp - 0.5) * 0.20, 0.64, 1.0)
    lt_alb = np.clip(np.stack([l_lum, l_lum * 0.98, l_lum * 0.95], axis=-1) * 255.0, 0, 255).astype(np.uint8)
    lt_nrm = height_to_normal(lp, strength=2.2)
    lt_mr = np.zeros((lsz, lsz, 3), dtype=np.uint8)
    lt_mr[..., 1] = np.clip((0.52 + (0.5 - lp) * 0.14) * 255.0, 105, 175).astype(np.uint8)
    tex["leather"] = (encode_png(lt_alb), encode_png(lt_nrm), encode_png(lt_mr))

    return tex

TEX = make_pbr_textures()


# ==============================================================================
# 3. SMOOTH 15-JOINT WEIGHTS & RELAXED STANDING BIND POSE
# ==============================================================================
def seg_t_dist(pts, a, b):
    ab = b - a
    ab2 = max(1e-8, float(np.dot(ab, ab)))
    t = np.clip(np.sum((pts - a) * ab, axis=1) / ab2, 0.0, 1.0)
    proj = a + t[:, None] * ab
    return t, np.linalg.norm(pts - proj, axis=1)

def compute_hm08_weights(pts):
    n = len(pts)
    ji = np.zeros((n, 4), dtype=np.uint16)
    jw = np.zeros((n, 4), dtype=np.float32)
    sh_l, el_l = J_APOSE[5][2], J_APOSE[6][2]
    sh_r, el_r = J_APOSE[7][2], J_APOSE[8][2]
    kn_l, an_l = J_APOSE[10][2], J_APOSE[11][2]
    kn_r, an_r = J_APOSE[13][2], J_APOSE[14][2]

    t_ual, d_ual = seg_t_dist(pts, sh_l, el_l)
    t_fal, d_fal = seg_t_dist(pts, el_l, l_hand_pos + (l_hand_pos - el_l) * 0.85)
    t_uar, d_uar = seg_t_dist(pts, sh_r, el_r)
    t_far, d_far = seg_t_dist(pts, el_r, r_hand_pos + (r_hand_pos - el_r) * 0.85)

    for i in range(n):
        x, y, z = pts[i]
        if x > sh_l[0] - 0.030 and 0.96 < y < 1.54 and min(d_ual[i], d_fal[i]) < 0.16:
            if d_fal[i] < d_ual[i] * 0.95 or t_ual[i] > 0.88:
                b = float(np.clip((t_ual[i] - 0.72) / 0.28, 0.0, 1.0)) if d_ual[i] < d_fal[i] * 1.15 else 1.0
                b = b * b * (3.0 - 2.0 * b)
                ji[i, 0], jw[i, 0] = 6, b; ji[i, 1], jw[i, 1] = 5, 1.0 - b
            else:
                b = float(np.clip((x - (sh_l[0] - 0.030)) / 0.095, 0.0, 1.0))
                b = b * b * (3.0 - 2.0 * b)
                ji[i, 0], jw[i, 0] = 5, b; ji[i, 1], jw[i, 1] = 2, 1.0 - b
        elif x < sh_r[0] + 0.030 and 0.96 < y < 1.54 and min(d_uar[i], d_far[i]) < 0.16:
            if d_far[i] < d_uar[i] * 0.95 or t_uar[i] > 0.88:
                b = float(np.clip((t_uar[i] - 0.72) / 0.28, 0.0, 1.0)) if d_uar[i] < d_far[i] * 1.15 else 1.0
                b = b * b * (3.0 - 2.0 * b)
                ji[i, 0], jw[i, 0] = 8, b; ji[i, 1], jw[i, 1] = 7, 1.0 - b
            else:
                b = float(np.clip(((sh_r[0] + 0.030) - x) / 0.095, 0.0, 1.0))
                b = b * b * (3.0 - 2.0 * b)
                ji[i, 0], jw[i, 0] = 7, b; ji[i, 1], jw[i, 1] = 2, 1.0 - b
        elif y < 0.96:
            is_left = (x >= 0.0)
            j_th, j_sh, j_ft = (9, 10, 11) if is_left else (12, 13, 14)
            kn_y, an_y = (kn_l[1], an_l[1]) if is_left else (kn_r[1], an_r[1])
            if y < an_y + 0.04:
                b = float(np.clip((y - (an_y - 0.02)) / 0.06, 0.0, 1.0)); b = b*b*(3-2*b)
                ji[i, 0], jw[i, 0] = j_ft, 1.0 - b; ji[i, 1], jw[i, 1] = j_sh, b
            elif y < kn_y + 0.06:
                b = float(np.clip((y - (kn_y - 0.05)) / 0.11, 0.0, 1.0)); b = b*b*(3-2*b)
                ji[i, 0], jw[i, 0] = j_sh, 1.0 - b; ji[i, 1], jw[i, 1] = j_th, b
            elif y < 0.86:
                ji[i, 0], jw[i, 0] = j_th, 1.0
            else:
                b = float(np.clip((y - 0.84) / 0.12, 0.0, 1.0)); b = b*b*(3-2*b)
                ji[i, 0], jw[i, 0] = j_th, 1.0 - b; ji[i, 1], jw[i, 1] = 0, b
        elif y >= head_pos[1] - 0.045:
            ji[i, 0], jw[i, 0] = 4, 1.0
        elif y >= neck_pos[1] - 0.03:
            b = float(np.clip((y - (neck_pos[1] - 0.03)) / 0.085, 0.0, 1.0)); b = b*b*(3-2*b)
            ji[i, 0], jw[i, 0] = 3, 1.0 - b; ji[i, 1], jw[i, 1] = 4, b
        elif y >= J_APOSE[2][2][1]:
            b = float(np.clip((y - J_APOSE[2][2][1]) / max(0.05, (neck_pos[1]-0.03) - J_APOSE[2][2][1]), 0.0, 1.0)); b = b*b*(3-2*b)
            ji[i, 0], jw[i, 0] = 2, 1.0 - b; ji[i, 1], jw[i, 1] = 3, b
        elif y >= J_APOSE[1][2][1]:
            b = float(np.clip((y - J_APOSE[1][2][1]) / max(0.05, J_APOSE[2][2][1] - J_APOSE[1][2][1]), 0.0, 1.0)); b = b*b*(3-2*b)
            ji[i, 0], jw[i, 0] = 1, 1.0 - b; ji[i, 1], jw[i, 1] = 2, b
        else:
            b = float(np.clip((y - 0.96) / max(0.05, J_APOSE[1][2][1] - 0.96), 0.0, 1.0)); b = b*b*(3-2*b)
            ji[i, 0], jw[i, 0] = 0, 1.0 - b; ji[i, 1], jw[i, 1] = 1, b

    jw = jw / np.maximum(np.sum(jw, axis=1, keepdims=True), 1e-6)
    return ji, jw

def euler_mat(rx, ry, rz):
    cx, sx = math.cos(rx), math.sin(rx)
    cy, sy = math.cos(ry), math.sin(ry)
    cz, sz = math.cos(rz), math.sin(rz)
    return np.array([[cz,-sz,0],[sz,cz,0],[0,0,1]]) @ np.array([[cy,0,sy],[0,1,0],[-sy,0,cy]]) @ np.array([[1,0,0],[0,cx,-sx],[0,sx,cx]])

REST_ROTS = {
    5:  (0.04, 0.0, -0.56),
    6:  (0.08, 0.0, -0.10),
    7:  (0.04, 0.0, +0.56),
    8:  (0.08, 0.0, +0.10),
    9:  (0.0,  0.0, -0.075),
    12: (0.0,  0.0, +0.075),
}

n_j = len(J_APOSE)
world_R = [np.eye(3) for _ in range(n_j)]
world_T = [np.zeros(3) for _ in range(n_j)]
skin_M  = [np.eye(4) for _ in range(n_j)]
for j in range(n_j):
    _, par, wpos = J_APOSE[j]
    lr = euler_mat(*REST_ROTS.get(j, (0.0, 0.0, 0.0)))
    if par < 0:
        world_R[j] = lr; world_T[j] = wpos.copy()
    else:
        rel = wpos - J_APOSE[par][2]
        world_R[j] = world_R[par] @ lr
        world_T[j] = world_T[par] + world_R[par] @ rel
    M = np.eye(4); M[:3, :3] = world_R[j]; M[:3, 3] = world_T[j] - world_R[j] @ wpos
    skin_M[j] = M

def apply_lbs_rest(pts, ji, jw):
    out = np.zeros_like(pts, dtype=np.float64)
    pts_h = np.concatenate([pts, np.ones((len(pts), 1))], axis=1)
    for k in range(4):
        wk = jw[:, k]; mask = wk > 1e-6
        if not np.any(mask): continue
        for j in np.unique(ji[mask, k]):
            m2 = mask & (ji[:, k] == j)
            out[m2] += (pts_h[m2] @ skin_M[j].T)[:, :3] * wk[m2, None]
    return out

body_ji_all, body_jw_all = compute_hm08_weights(verts_m)
verts_stand = apply_lbs_rest(verts_m, body_ji_all, body_jw_all)
y_floor = float(verts_stand[body_vids, 1].min())
verts_stand[:, 1] -= y_floor
JOINTS = [(name, par, (float(world_T[j][0]), float(world_T[j][1] - y_floor), float(world_T[j][2])))
          for j, (name, par, _) in enumerate(J_APOSE)]

l_eye_s = l_eye_pos.copy(); l_eye_s[1] -= y_floor
r_eye_s = r_eye_pos.copy(); r_eye_s[1] -= y_floor
head_s  = np.array(JOINTS[4][2])
neck_s  = np.array(JOINTS[3][2])

# Exact standing hand & wrist positions (transform via forearm skin_M)
l_hand_s = (skin_M[6][:3, :3] @ l_hand_pos + skin_M[6][:3, 3]); l_hand_s[1] -= y_floor
r_hand_s = (skin_M[8][:3, :3] @ r_hand_pos + skin_M[8][:3, 3]); r_hand_s[1] -= y_floor
print("ForearmR -> r_hand_s local offset:", np.round(r_hand_s - np.array(JOINTS[8][2]), 4))

# ==============================================================================
# 4. VISIBLE SKIN ONLY (HEAD/NECK + WRISTS/HANDS -> ZERO POKE-THROUGH!)
# ==============================================================================
el_l_a, el_r_a = J_APOSE[6][2], J_APOSE[8][2]
t_fal_all, d_fal_all = seg_t_dist(verts_m, el_l_a, l_hand_pos)
t_far_all, d_far_all = seg_t_dist(verts_m, el_r_a, r_hand_pos)

visible_skin_faces = []
for f in body_faces:
    vids = [vi for (vi, _) in f]
    p_a = verts_m[vids].mean(axis=0)
    x, y, z = p_a
    # Head + Neck extending cleanly 3cm inside the 3D jacket collar (no gap!)
    neck_r = math.hypot(x, z - neck_pos[2])
    if y >= 1.55 or (y >= 1.445 and abs(x) < 0.076):
        visible_skin_faces.append(f); continue
    # Hands + Wrists extending cleanly 4cm inside the 3D sleeve cuffs (no gap!)
    if abs(x) > 0.42 and y < 1.20:
        visible_skin_faces.append(f); continue
    if x > 0.28 and t_fal_all[vids].mean() > 0.68 and d_fal_all[vids].mean() < 0.14:
        visible_skin_faces.append(f); continue
    if x < -0.28 and t_far_all[vids].mean() > 0.68 and d_far_all[vids].mean() < 0.14:
        visible_skin_faces.append(f); continue

def build_prim_from_faces(faces, v_arr, uv_arr, ji_arr, jw_arr, uv_scale=1.0):
    vmap = {}
    pos, uv, ji, jw, tris = [], [], [], [], []
    for f in faces:
        idxs = []
        for (vi, ti) in f:
            key = (vi, ti)
            if key not in vmap:
                vmap[key] = len(pos)
                pos.append(v_arr[vi].copy())
                uv.append(uv_arr[ti] * uv_scale if ti < len(uv_arr) else np.array([0.5, 0.5]))
                ji.append(ji_arr[vi]); jw.append(jw_arr[vi])
            idxs.append(vmap[key])
        if len(idxs) == 4:
            tris.append([idxs[0], idxs[1], idxs[2]]); tris.append([idxs[0], idxs[2], idxs[3]])
        elif len(idxs) == 3:
            tris.append([idxs[0], idxs[1], idxs[2]])
    pos = np.array(pos, dtype=np.float32); uv = np.array(uv, dtype=np.float32)
    ji = np.array(ji, dtype=np.uint16); jw = np.array(jw, dtype=np.float32); tris = np.array(tris, dtype=np.uint32)
    return pos, compute_vertex_normals(pos, tris), uv, tris, ji, jw

# ==============================================================================
# 5. REAL 3D TAILORED GARMENTS (STRAIGHT CLEAN HEMS/CUFFS, RELAXED DRAPE!)
# ==============================================================================
def ensure_outward_tube(pos, tri, center_per_vert):
    v0, v1, v2 = pos[tri[:, 0]], pos[tri[:, 1]], pos[tri[:, 2]]
    out = v0 - center_per_vert[tri[:, 0]]
    if float(np.sum(np.einsum("ij,ij->i", out, np.cross(v1 - v0, v2 - v0)))) < 0:
        tri = tri[:, [0, 2, 1]]
    return tri

def build_loft_with_weights(ring_pts, ring_centers, ring_ji, ring_jw, u_scale=3.0, v_scale=2.5):
    nr, ns = ring_pts.shape[0], ring_pts.shape[1]
    pos = ring_pts.reshape(-1, 3).astype(np.float32)
    ctr = ring_centers.reshape(-1, 3).astype(np.float32)
    ji  = ring_ji.reshape(-1, 4).astype(np.uint16)
    jw  = ring_jw.reshape(-1, 4).astype(np.float32)
    uv  = np.zeros((nr, ns, 2), dtype=np.float32)
    for ri in range(nr):
        v = (ri / max(1, nr - 1)) * v_scale
        for si in range(ns):
            uv[ri, si] = [(si / (ns - 1)) * u_scale, v]
    uv = uv.reshape(-1, 2)
    tris = []
    for ri in range(nr - 1):
        for si in range(ns - 1):
            a = ri*ns+si; b = a+1; c = (ri+1)*ns+si; d = c+1
            tris.append([a, b, c]); tris.append([b, d, c])
    tri = ensure_outward_tube(pos, np.array(tris, dtype=np.uint32), ctr)
    nrm = compute_vertex_normals(pos, tri)
    return pos, nrm, uv, tri, ji, jw

def concat_prims(plist):
    ap, an, au, at, aj, aw = [], [], [], [], [], []
    off = 0
    for p, n, u, t, j, w in plist:
        ap.append(p); an.append(n); au.append(u); at.append(t + off); aj.append(j); aw.append(w)
        off += len(p)
    return (np.concatenate(ap, 0), np.concatenate(an, 0), np.concatenate(au, 0),
            np.concatenate(at, 0), np.concatenate(aj, 0), np.concatenate(aw, 0))

# Measure exact hm08 torso cross-sections (excluding arms via A-pose |x| < 0.22!)
torso_mask = (np.abs(verts_m[:, 0]) < 0.215) & (verts_stand[:, 1] > 0.78) & (verts_stand[:, 1] < 1.52)
torso_v = verts_stand[torso_mask]

def measure_torso_slice(y_val, half_h=0.030):
    sl = torso_v[(torso_v[:, 1] >= y_val - half_h) & (torso_v[:, 1] <= y_val + half_h)]
    if len(sl) < 12:
        sl = torso_v[np.argsort(np.abs(torso_v[:, 1] - y_val))[:40]]
    zc = 0.5 * (float(np.percentile(sl[:, 2], 3)) + float(np.percentile(sl[:, 2], 97)))
    rx = float(np.percentile(np.abs(sl[:, 0]), 98))
    rz = 0.5 * (float(np.percentile(sl[:, 2], 98)) - float(np.percentile(sl[:, 2], 2)))
    return zc, rx, rz

def spine_weights_for_y(y):
    y0, y1, y2, y3 = JOINTS[0][2][1], JOINTS[1][2][1], JOINTS[2][2][1], JOINTS[3][2][1]
    if y <= y0 + 0.02:
        return [0, 0, 0, 0], [1.0, 0, 0, 0]
    elif y <= y1:
        b = (y - (y0 + 0.02)) / max(0.04, y1 - (y0 + 0.02)); b = b*b*(3-2*b)
        return [0, 1, 0, 0], [1.0 - b, b, 0, 0]
    elif y <= y2:
        b = (y - y1) / max(0.04, y2 - y1); b = b*b*(3-2*b)
        return [1, 2, 0, 0], [1.0 - b, b, 0, 0]
    elif y <= y3 - 0.02:
        b = (y - y2) / max(0.04, (y3 - 0.02) - y2); b = b*b*(3-2*b)
        return [2, 3, 0, 0], [1.0 - b, b, 0, 0]
    else:
        return [2, 3, 0, 0], [0.70, 0.30, 0, 0]

# --- 5A. 3D TAILORED CASUAL JACKET TORSO + CRISP ROLLED COLLAR + FOLDED BOTTOM HEM ---
def make_3d_jacket_torso():
    # Relaxed, straight-cut casual jacket profile (y from 0.875 folded bottom hem up to 1.495 rolled collar!)
    ys = [
        0.885, 0.875, 0.882, 0.905, 0.94, 0.98, 1.03, 1.08, 1.13, 1.18,
        1.23, 1.28, 1.33, 1.37, 1.405, 1.432, 1.452, 1.468, 1.486, 1.494, 1.482
    ]
    segs = 48
    nr = len(ys)
    ring_pts = np.zeros((nr, segs + 1, 3), dtype=np.float64)
    ring_ctr = np.zeros((nr, segs + 1, 3), dtype=np.float64)
    ring_ji  = np.zeros((nr, segs + 1, 4), dtype=np.uint16)
    ring_jw  = np.zeros((nr, segs + 1, 4), dtype=np.float32)

    # Measure smooth base chest/waist radii so jacket hangs straight like real canvas (NOT hourglass spandex!)
    zc_w, rx_w, rz_w = measure_torso_slice(0.95)
    zc_c, rx_c, rz_c = measure_torso_slice(1.30)
    # Exact neck cross-section (strictly |x| < 0.085 so shoulders are excluded!)
    nk_v = verts_stand[(verts_stand[:, 1] > 1.46) & (verts_stand[:, 1] < 1.52) & (np.abs(verts_stand[:, 0]) < 0.085)]
    zc_n = float(0.5 * (np.percentile(nk_v[:, 2], 2) + np.percentile(nk_v[:, 2], 98)))
    rx_n = float(np.percentile(np.abs(nk_v[:, 0]), 98))
    rz_n = float(0.5 * (np.percentile(nk_v[:, 2], 98) - np.percentile(nk_v[:, 2], 2)))

    for ri, y in enumerate(ys):
        zc_s, rx_s, rz_s = measure_torso_slice(min(1.47, max(0.90, y)))
        if ri == 0:
            # Inner tucked bottom hem lip (gives crisp 3D cloth thickness!)
            rx, rz, zc = max(rx_w, rx_s) + 0.008, max(rz_w, rz_s) + 0.008, zc_s
        elif ri <= 13:
            # Relaxed jacket body (blends straight down from chest -> waist with +22..28mm fabric ease!)
            t_up = max(0.0, min(1.0, (y - 0.875) / (1.37 - 0.875)))
            rx = max(rx_s + 0.022, rx_w * (1 - t_up) + rx_c * t_up + 0.025)
            rz = max(rz_s + 0.022, rz_w * (1 - t_up) + rz_c * t_up + 0.024)
            # Subtle waist ease (real jacket drapes over waist & belt cleanly!)
            if y < 1.15:
                rx += 0.008 * (1.0 - (y - 0.875) / 0.275)
                rz += 0.008 * (1.0 - (y - 0.875) / 0.275)
            zc = zc_s + 0.003
        elif ri <= 17:
            # Smooth anatomical sloped shoulder yoke tapering cleanly into the neck collar!
            t_sh = (ri - 13) / 4.0
            t_e = t_sh ** 1.45
            rx = (rx_c + 0.022) * (1.0 - t_e) + (rx_n + 0.016) * t_e
            rz = (rz_c + 0.020) * (1.0 - t_e) + (rz_n + 0.016) * t_e
            zc = zc_c * (1.0 - t_e) + zc_n * t_e
        elif ri == 18:
            # Crisp snug ribbed collar outer edge
            rx, rz, zc = rx_n + 0.014, rz_n + 0.014, zc_n + 0.001
        elif ri == 19:
            # Rounded collar top edge
            rx, rz, zc = rx_n + 0.010, rz_n + 0.010, zc_n + 0.001
        else:
            # Inner tucked collar lip (clean 3D thickness hugging neck!)
            rx, rz, zc = rx_n - 0.002, rz_n - 0.002, zc_n + 0.001

        ji_r, jw_r = spine_weights_for_y(y)
        for si in range(segs + 1):
            a = (si / segs) * 2.0 * math.pi
            ca, sa = math.cos(a), math.sin(a)
            # Squircle cross-section + subtle natural vertical fabric drape folds (NOT vacuum-sealed!)
            sq = 1.0 + 0.045 * (math.cos(4.0 * a))
            fold = 0.0
            if 1 <= ri <= 15:
                fold = (0.0032 * math.sin(a * 7.0 + y * 10.0) + 0.0022 * math.cos(a * 11.0 - y * 14.0))
                # Subtle crisp front zipper placket ridge at +Z (a = pi/2)
                if sa > 0.94:
                    fold += 0.0045 * ((sa - 0.94) / 0.06)
            x_p = ca * (rx * sq + fold)
            z_p = zc + sa * (rz * sq + fold)
            # Slight natural front collar scoop at the throat (+Z)
            y_p = y
            if ri >= 17 and sa > 0.0:
                y_p -= 0.016 * (sa ** 1.6)
            ring_pts[ri, si] = [x_p, y_p, z_p]
            ring_ctr[ri, si] = [0.0, y_p, zc]
            ring_ji[ri, si]  = ji_r
            ring_jw[ri, si]  = jw_r

    return build_loft_with_weights(ring_pts, ring_ctr, ring_ji, ring_jw, u_scale=3.5, v_scale=2.5)

# --- 5B. 3D TAILORED FULL-LENGTH SLEEVES WITH SMOOTH SHOULDER CAPS & CRISP ROLLED WRIST CUFFS ---
def make_3d_sleeve(side=+1):
    # side = +1 (Left: joints 5=UpperArmL, 6=ForearmL), -1 (Right: joints 7=UpperArmR, 8=ForearmR)
    j_ua, j_fa = (5, 6) if side > 0 else (7, 8)
    sh = np.array(JOINTS[j_ua][2])
    el = np.array(JOINTS[j_fa][2])
    ha = l_hand_s if side > 0 else r_hand_s
    # Wrist cuff sits cleanly 3.5cm above hand center!
    wr = el + (ha - el) * 0.85

    # Build smooth 22-ring centerline from inside shoulder deltoid -> elbow -> wrist cuff -> inner cuff lip
    pts_c = []
    rads  = []
    t_vals = []
    # 0..10: shoulder cap (t=0..1 along sh -> el)
    # 11..19: forearm (t=1..2 along el -> wr)
    # 20..21: rolled cuff edge & inner tucked cuff lip
    sh_in = sh + np.array([-side * 0.026, -0.010, 0.0])
    for i in range(11):
        u = i / 10.0
        p = sh_in * (1.0 - u) + el * u
        # Relaxed tailored sleeve radius: full shoulder cap (0.080m) tapering gently to elbow (0.064m)
        r = (0.048 + 0.024 * math.sin(min(1.0, u * 3.5) * math.pi * 0.5)) * (1.0 - u * 0.14)
        pts_c.append(p); rads.append(r); t_vals.append(u)
    for i in range(1, 10):
        u = i / 9.0
        p = el * (1.0 - u) + wr * u
        # Forearm tapers gently to a crisp 0.048m cuff
        r = 0.064 * (1.0 - u) + 0.049 * u
        pts_c.append(p); rads.append(r); t_vals.append(1.0 + u)
    # Crisp rolled cuff thickness!
    ax_end = (wr - el) / max(1e-6, np.linalg.norm(wr - el))
    pts_c.append(wr + ax_end * 0.006); rads.append(0.047); t_vals.append(2.0)
    pts_c.append(wr - ax_end * 0.012); rads.append(0.034); t_vals.append(2.0)

    nr = len(pts_c)
    segs = 28
    ring_pts = np.zeros((nr, segs + 1, 3), dtype=np.float64)
    ring_ctr = np.zeros((nr, segs + 1, 3), dtype=np.float64)
    ring_ji  = np.zeros((nr, segs + 1, 4), dtype=np.uint16)
    ring_jw  = np.zeros((nr, segs + 1, 4), dtype=np.float32)

    for ri in range(nr):
        c = pts_c[ri]
        if ri == 0: tang = pts_c[1] - pts_c[0]
        elif ri == nr - 1: tang = pts_c[ri - 1] - pts_c[ri - 2]
        else: tang = pts_c[ri + 1] - pts_c[ri - 1]
        tang = tang / max(1e-6, np.linalg.norm(tang))
        ref = np.array([0.0, 0.0, 1.0]) if abs(tang[2]) < 0.9 else np.array([1.0, 0.0, 0.0])
        u_ax = np.cross(tang, ref); u_ax /= np.linalg.norm(u_ax)
        v_ax = np.cross(tang, u_ax)

        tv = t_vals[ri]
        # Smooth deformation weights: shoulder seam blends Chest(2)->UpperArm, elbow blends UpperArm->Forearm!
        if tv < 0.30:
            b = tv / 0.30; b = b*b*(3-2*b)
            ji_r, jw_r = [2, j_ua, 0, 0], [1.0 - b, b, 0, 0]
        elif tv < 0.80:
            ji_r, jw_r = [j_ua, 0, 0, 0], [1.0, 0, 0, 0]
        elif tv < 1.25:
            b = (tv - 0.80) / 0.45; b = b*b*(3-2*b)
            ji_r, jw_r = [j_ua, j_fa, 0, 0], [1.0 - b, b, 0, 0]
        else:
            ji_r, jw_r = [j_fa, 0, 0, 0], [1.0, 0, 0, 0]

        for si in range(segs + 1):
            a = (si / segs) * 2.0 * math.pi
            # Subtle realistic fabric crease near elbow!
            crease = 0.0028 * math.sin(a * 5.0 + tv * 9.0) * math.exp(-((tv - 1.0) / 0.35)**2)
            r = rads[ri] + crease
            p = c + (u_ax * math.cos(a) + v_ax * math.sin(a)) * r
            ring_pts[ri, si] = p
            ring_ctr[ri, si] = c
            ring_ji[ri, si]  = ji_r
            ring_jw[ri, si]  = jw_r

    return build_loft_with_weights(ring_pts, ring_ctr, ring_ji, ring_jw, u_scale=2.2, v_scale=2.8)

# --- 5C. 3D TAILORED STRAIGHT-LEG DENIM JEANS (HIP YOKE + TWO STRAIGHT PANT LEGS) ---
def make_3d_jeans():
    # 1. Hip / Pelvis Yoke (y = 0.945 waistband down to 0.775 upper-thigh overlap)
    ys_hip = [0.945, 0.920, 0.890, 0.855, 0.820, 0.785]
    segs_h = 44
    nr = len(ys_hip)
    r_pts = np.zeros((nr, segs_h + 1, 3), dtype=np.float64)
    r_ctr = np.zeros((nr, segs_h + 1, 3), dtype=np.float64)
    r_ji  = np.zeros((nr, segs_h + 1, 4), dtype=np.uint16)
    r_jw  = np.zeros((nr, segs_h + 1, 4), dtype=np.float32)

    for ri, y in enumerate(ys_hip):
        zc_s, rx_s, rz_s = measure_torso_slice(y, half_h=0.035)
        rx = rx_s + 0.017
        rz = rz_s + 0.017
        for si in range(segs_h + 1):
            a = (si / segs_h) * 2.0 * math.pi
            ca, sa = math.cos(a), math.sin(a)
            sq = 1.0 + 0.035 * math.cos(4.0 * a)
            x_p = ca * rx * sq
            z_p = zc_s + sa * rz * sq
            r_pts[ri, si] = [x_p, y, z_p]
            r_ctr[ri, si] = [0.0, y, zc_s]
            # Smooth hip -> thigh blend on lower pelvis yoke
            if y > 0.86:
                r_ji[ri, si] = [0, 0, 0, 0]; r_jw[ri, si] = [1.0, 0, 0, 0]
            else:
                j_th = 9 if x_p >= 0.0 else 12
                b = (0.86 - y) / 0.08
                r_ji[ri, si] = [0, j_th, 0, 0]; r_jw[ri, si] = [1.0 - b * 0.6, b * 0.6, 0, 0]

    hip_prim = build_loft_with_weights(r_pts, r_ctr, r_ji, r_jw, u_scale=3.2, v_scale=1.2)

    # 2. Straight-Leg Denim Pant Tubes (Left & Right, y = 0.845 down to 0.075 stacked cuff over boot!)
    leg_prims = [hip_prim]
    for side in (+1, -1):
        j_th, j_sh, j_ft = (9, 10, 11) if side > 0 else (12, 13, 14)
        th = np.array(JOINTS[j_th][2])
        kn = np.array(JOINTS[j_sh][2])
        an = np.array(JOINTS[j_ft][2])

        ys_leg = list(np.linspace(0.905, 0.078, 22)) + [0.072, 0.088]
        segs_l = 32
        nl = len(ys_leg)
        lp = np.zeros((nl, segs_l + 1, 3), dtype=np.float64)
        lc = np.zeros((nl, segs_l + 1, 3), dtype=np.float64)
        lji = np.zeros((nl, segs_l + 1, 4), dtype=np.uint16)
        ljw = np.zeros((nl, segs_l + 1, 4), dtype=np.float32)

        for ri, y in enumerate(ys_leg):
            if y >= kn[1]:
                u = max(0.0, min(1.0, (th[1] - y) / max(0.05, th[1] - kn[1])))
                cx = th[0] * (1.0 - u) + kn[0] * u
                cz = th[2] * (1.0 - u) + kn[2] * u
                rx = 0.106 * (1.0 - u) + 0.085 * u
                rz = 0.108 * (1.0 - u) + 0.086 * u
            else:
                u = max(0.0, min(1.0, (kn[1] - y) / max(0.05, kn[1] - an[1])))
                cx = kn[0] * (1.0 - u) + an[0] * u
                cz = kn[2] * (1.0 - u) + an[2] * u
                rx = 0.085 * (1.0 - u) + 0.074 * u
                rz = 0.086 * (1.0 - u) + 0.076 * u
            if ri == nl - 1:
                rx *= 0.80; rz *= 0.80

            if y >= 0.80:
                b = max(0.0, min(1.0, (y - 0.80) / 0.10)); b = b*b*(3-2*b)
                ji_r, jw_r = [j_th, 0, 0, 0], [1.0 - b, b, 0, 0]
            elif y >= kn[1] + 0.06:
                ji_r, jw_r = [j_th, 0, 0, 0], [1.0, 0, 0, 0]
            elif y >= kn[1] - 0.06:
                b = (kn[1] + 0.06 - y) / 0.12; b = b*b*(3-2*b)
                ji_r, jw_r = [j_th, j_sh, 0, 0], [1.0 - b, b, 0, 0]
            elif y >= an[1] + 0.03:
                ji_r, jw_r = [j_sh, 0, 0, 0], [1.0, 0, 0, 0]
            else:
                b = max(0.0, min(1.0, (an[1] + 0.03 - y) / 0.06))
                ji_r, jw_r = [j_sh, j_ft, 0, 0], [1.0 - b * 0.35, b * 0.35, 0, 0]

            for si in range(segs_l + 1):
                a = (si / segs_l) * 2.0 * math.pi
                stack = 0.0030 * math.sin(y * 36.0 + a * 3.0) * math.exp(-((y - 0.14) / 0.08)**2)
                kfold = 0.0024 * math.sin(y * 28.0 - a * 2.0) * math.exp(-((y - kn[1]) / 0.09)**2)
                x_loc = math.cos(a) * (rx + stack + kfold)
                z_loc = math.sin(a) * (rz + stack + kfold)
                xw = cx + x_loc
                if side > 0 and xw < 0.003: xw = 0.003 + (xw - 0.003) * 0.15
                if side < 0 and xw > -0.003: xw = -0.003 + (xw + 0.003) * 0.15
                lp[ri, si] = [xw, y, cz + z_loc]
                lc[ri, si] = [cx, y, cz]
                lji[ri, si] = ji_r; ljw[ri, si] = jw_r

        leg_prims.append(build_loft_with_weights(lp, lc, lji, ljw, u_scale=2.2, v_scale=3.2))
    return concat_prims(leg_prims)

def make_3d_boots():
    boot_prims = []
    for side in (+1, -1):
        j_sh, j_ft = (10, 11) if side > 0 else (13, 14)
        an = np.array(JOINTS[j_ft][2])
        f_mask = (verts_stand[:, 1] < 0.14) & ((verts_stand[:, 0] > 0.01) if side > 0 else (verts_stand[:, 0] < -0.01))
        fv = verts_stand[f_mask]
        cx = float(np.median(fv[:, 0]))
        z_heel = float(np.percentile(fv[:, 2], 1)) - 0.014
        z_toe  = float(np.percentile(fv[:, 2], 99)) + 0.016
        half_w = 0.5 * (float(np.percentile(fv[:, 0], 99)) - float(np.percentile(fv[:, 0], 1))) + 0.012

        rings = [
            (0.000, z_heel + 0.004, z_toe - 0.004, half_w * 0.96),
            (0.008, z_heel,         z_toe,         half_w * 1.03),
            (0.024, z_heel,         z_toe,         half_w * 1.03),
            (0.036, z_heel + 0.003, z_toe - 0.004, half_w * 0.98),
            (0.058, z_heel + 0.005, z_toe - 0.028, half_w * 0.95),
            (0.082, z_heel + 0.008, an[2] + 0.085, half_w * 0.88),
            (0.115, an[2] - 0.062,  an[2] + 0.068, half_w * 0.84),
            (0.150, an[2] - 0.060,  an[2] + 0.064, half_w * 0.82),
        ]
        segs = 28
        nr = len(rings)
        bp = np.zeros((nr, segs + 1, 3), dtype=np.float64)
        bc = np.zeros((nr, segs + 1, 3), dtype=np.float64)
        bji = np.zeros((nr, segs + 1, 4), dtype=np.uint16)
        bjw = np.zeros((nr, segs + 1, 4), dtype=np.float32)

        for ri, (y, zb, zf, rx) in enumerate(rings):
            zc = 0.5 * (zb + zf); rz = 0.5 * (zf - zb)
            ji_r, jw_r = ([j_ft, 0, 0, 0], [1.0, 0, 0, 0]) if y < 0.09 else ([j_ft, j_sh, 0, 0], [0.65, 0.35, 0, 0])
            for si in range(segs + 1):
                a = (si / segs) * 2.0 * math.pi
                ca, sa = math.cos(a), math.sin(a)
                w_mod = 1.0 + 0.08 * sa
                bp[ri, si] = [cx + ca * rx * w_mod, y, zc + sa * rz]
                bc[ri, si] = [cx, y, zc]
                bji[ri, si] = ji_r; bjw[ri, si] = jw_r
        boot_prims.append(build_loft_with_weights(bp, bc, bji, bjw, u_scale=2.0, v_scale=1.5))
    return concat_prims(boot_prims)

def make_3d_belt():
    zc_w, rx_w, rz_w = measure_torso_slice(0.92, half_h=0.030)
    rx = rx_w + 0.023; rz = rz_w + 0.023
    ys = [0.892, 0.896, 0.928, 0.932]
    rs = [0.97,  1.00,  1.00,  0.97]
    segs = 44; nr = len(ys)
    bp = np.zeros((nr, segs + 1, 3), dtype=np.float64)
    bc = np.zeros((nr, segs + 1, 3), dtype=np.float64)
    bji = np.zeros((nr, segs + 1, 4), dtype=np.uint16)
    bjw = np.zeros((nr, segs + 1, 4), dtype=np.float32)
    for ri, (y, k) in enumerate(zip(ys, rs)):
        for si in range(segs + 1):
            a = (si / segs) * 2.0 * math.pi
            ca, sa = math.cos(a), math.sin(a)
            sq = 1.0 + 0.042 * math.cos(4.0 * a)
            buckle = 0.006 if (sa > 0.96 and 1 <= ri <= 2) else 0.0
            bp[ri, si] = [ca * rx * sq * k, y, zc_w + sa * (rz * sq * k + buckle)]
            bc[ri, si] = [0.0, y, zc_w]
            bji[ri, si] = [0, 0, 0, 0]; bjw[ri, si] = [1.0, 0, 0, 0]
    return build_loft_with_weights(bp, bc, bji, bjw, u_scale=4.0, v_scale=0.5)

def make_layered_hair():
    head_v = verts_stand[(verts_stand[:, 1] > 1.60) & (np.abs(verts_stand[:, 0]) < 0.12)]
    cx, cy = 0.0, 1.688
    cz = float(np.median(head_v[:, 2])) - 0.008
    rel = head_v - np.array([cx, cy, cz])
    r_head = np.linalg.norm(rel, axis=1)
    d_head = rel / np.maximum(r_head[:, None], 1e-6)

    def skull_r(ray):
        dots = d_head @ ray
        w = np.exp(np.maximum(dots - dots.max(), -0.35) * 42.0) * (dots > 0.90)
        return float(np.sum(w * r_head) / max(1e-6, np.sum(w)))

    parts = []
    # 1. Close-fitting tapered under-layer
    nu, nv = 48, 18
    pos, uv, tri = [], [], []
    for iv in range(nv + 1):
        t = iv / nv
        for iu in range(nu + 1):
            u = iu / nu; az = u * 2.0 * math.pi; sa, ca = math.sin(az), math.cos(az)
            front_k, back_k, side_k = max(0.0, sa), max(0.0, -sa), abs(ca)
            el_edge = (0.62 * (front_k ** 1.05) + 0.08 * max(0.0, sa) * max(0.0, ca)
                       + 0.28 * (side_k ** 1.5) * (1.0 - back_k * 0.65)
                       - 0.58 * (back_k ** 1.15))
            el = (math.pi * 0.495) * (1.0 - t) + el_edge * t
            ray = np.array([math.cos(el) * ca, math.sin(el), math.cos(el) * sa])
            rs = skull_r(ray)
            taper = math.sin(min(1.0, (1.0 - t) * 3.0) * math.pi * 0.5) if t > 0.65 else 1.0
            r_final = rs + 0.001 + (0.007 * (1.0 - 0.5 * t) + 0.0018 * math.sin(az * 28.0 + t * 9.0)) * taper
            pos.append(np.array([cx, cy, cz]) + ray * r_final)
            uv.append([u * 4.0, t * 2.5])
    stride = nu + 1
    for iv in range(nv):
        for iu in range(nu):
            a = iv*stride+iu; b = a+1; c = (iv+1)*stride+iu; d = c+1
            tri.append([a, b, c]); tri.append([b, d, c])
    pos = np.array(pos, dtype=np.float32); uv = np.array(uv, dtype=np.float32); tri = np.array(tri, dtype=np.uint32)
    v0, v1, v2 = pos[tri[:, 0]], pos[tri[:, 1]], pos[tri[:, 2]]
    if float(np.sum(np.einsum("ij,ij->i", v0 - np.array([cx, cy, cz]), np.cross(v1 - v0, v2 - v0)))) < 0:
        tri = tri[:, [0, 2, 1]]
    nrm = compute_vertex_normals(pos, tri)
    ji = np.zeros((len(pos), 4), dtype=np.uint16); ji[:, 0] = 4
    jw = np.zeros((len(pos), 4), dtype=np.float32); jw[:, 0] = 1.0
    parts.append((pos, nrm, uv, tri, ji, jw))

    # 2. 52 Overlapping Sculpted Hair Locks conformed cleanly onto skull (ZERO floating ear strands!)
    rng = np.random.default_rng(77)
    def add_hair_lock(az0, el0, az1, el1, width, thick, lift):
        ns = 8; nw = 4
        lp, luv, ltri = [], [], []
        for i in range(ns + 1):
            s = i / ns
            az = az0 * (1.0 - s) + az1 * s + 0.03 * math.sin(s * math.pi)
            el = el0 * (1.0 - s) + el1 * s + 0.02 * math.sin(s * math.pi)
            ray = np.array([math.cos(el) * math.cos(az), math.sin(el), math.cos(el) * math.sin(az)])
            ray /= np.linalg.norm(ray)
            rs = skull_r(ray)
            up_v = np.array([0.0, 1.0, 0.0]) if abs(ray[1]) < 0.92 else np.array([0.0, 0.0, 1.0])
            tan_w = np.cross(ray, up_v); tan_w /= max(1e-6, np.linalg.norm(tan_w))
            w_s = width * math.sin(max(0.08, min(0.98, s * 0.86 + 0.10)) * math.pi) * (1.0 - 0.50 * (s ** 2.0))
            side_damp = 0.28 + 0.72 * max(0.0, ray[1])
            h_s = (lift * 0.50 * math.sin(s * math.pi) + thick * 0.60 * (1.0 - 0.92 * (s ** 1.6))) * side_damp
            base_p = np.array([cx, cy, cz]) + ray * (rs + 0.0012 + h_s)
            for j in range(nw + 1):
                q = (j / nw) * 2.0 - 1.0
                ridge = (1.0 - q * q) * thick * 0.75 * side_damp
                lp.append(base_p + tan_w * (q * w_s) + ray * ridge)
                luv.append([j / nw * 0.6, s * 1.4])
        st = nw + 1
        for i in range(ns):
            for j in range(nw):
                a = i*st+j; b = a+1; c = (i+1)*st+j; d = c+1
                ltri.append([a, b, c]); ltri.append([b, d, c])
        lp = np.array(lp, dtype=np.float32); luv = np.array(luv, dtype=np.float32); ltri = np.array(ltri, dtype=np.uint32)
        v0, v1, v2 = lp[ltri[:, 0]], lp[ltri[:, 1]], lp[ltri[:, 2]]
        if float(np.sum(np.einsum("ij,ij->i", v0 - np.array([cx, cy, cz]), np.cross(v1 - v0, v2 - v0)))) < 0:
            ltri = ltri[:, [0, 2, 1]]
        lnrm = compute_vertex_normals(lp, ltri)
        lji = np.zeros((len(lp), 4), dtype=np.uint16); lji[:, 0] = 4
        ljw = np.zeros((len(lp), 4), dtype=np.float32); ljw[:, 0] = 1.0
        parts.append((lp, lnrm, luv, ltri, lji, ljw))

    for k in range(18):
        u = k / 17.0
        az0 = math.pi * (0.28 + 0.48 * u) + float(rng.uniform(-0.04, 0.04))
        az1 = az0 - 0.16 - 0.08 * u + float(rng.uniform(-0.04, 0.04))
        el0 = 1.28 + float(rng.uniform(-0.08, 0.08))
        el1 = 0.56 + 0.10 * abs(u - 0.45) + float(rng.uniform(-0.04, 0.05))
        add_hair_lock(az0, el0, az1, el1, width=0.017, thick=0.0080, lift=0.009 + float(rng.uniform(0.0, 0.005)))

    for k in range(18):
        az0 = float(rng.uniform(0, 2 * math.pi))
        az1 = az0 + float(rng.uniform(-0.28, 0.12))
        el0 = float(rng.uniform(1.15, 1.48))
        el1 = float(rng.uniform(0.55, 0.98))
        add_hair_lock(az0, el0, az1, el1, width=0.019, thick=0.0075, lift=0.010 + float(rng.uniform(0.0, 0.004)))

    for k in range(16):
        u = k / 15.0
        az0 = -math.pi * (0.14 + 0.72 * u)
        az1 = az0 + float(rng.uniform(-0.06, 0.06))
        el0 = 0.95 + float(rng.uniform(-0.12, 0.22))
        el1 = -0.26 + 0.46 * abs(u - 0.5) + float(rng.uniform(-0.04, 0.04))
        add_hair_lock(az0, el0, az1, el1, width=0.018, thick=0.0065, lift=0.005 + float(rng.uniform(0.0, 0.003)))

    return concat_prims(parts)

def make_eye_sphere(center, radius=0.0132, segs_u=24, segs_v=16):
    cx, cy, cz = center
    pos, uv, tri = [], [], []
    for iv in range(segs_v + 1):
        v = iv / segs_v; phi = (v - 0.5) * math.pi; cp, sp = math.cos(phi), math.sin(phi)
        for iu in range(segs_u + 1):
            u = iu / segs_u; th = u * 2.0 * math.pi
            x = radius * cp * math.cos(th); y = radius * sp; z = radius * cp * math.sin(th)
            pos.append([cx + x, cy + y, cz + z])
            if z > 0: uu = 0.5 + x / (radius * 1.45); vv = 0.5 - y / (radius * 1.45)
            else:     uu, vv = 0.04, 0.04
            uv.append([max(0.01, min(0.99, uu)), max(0.01, min(0.99, vv))])
    stride = segs_u + 1
    for iv in range(segs_v):
        for iu in range(segs_u):
            a = iv*stride+iu; b = a+1; c = (iv+1)*stride+iu; d = c+1
            tri.append([a, b, c]); tri.append([b, d, c])
    pos = np.array(pos, dtype=np.float32); uv = np.array(uv, dtype=np.float32); tri = np.array(tri, dtype=np.uint32)
    v0, v1, v2 = pos[tri[:, 0]], pos[tri[:, 1]], pos[tri[:, 2]]
    if float(np.sum(np.einsum("ij,ij->i", v0 - np.array([cx, cy, cz]), np.cross(v1 - v0, v2 - v0)))) < 0:
        tri = tri[:, [0, 2, 1]]
    nrm = compute_vertex_normals(pos, tri)
    ji = np.zeros((len(pos), 4), dtype=np.uint16); ji[:, 0] = 4
    jw = np.zeros((len(pos), 4), dtype=np.float32); jw[:, 0] = 1.0
    return pos, nrm, uv, tri, ji, jw

eye_l = make_eye_sphere((l_eye_s[0], l_eye_s[1], l_eye_s[2] + 0.0015), radius=0.0132)
eye_r = make_eye_sphere((r_eye_s[0], r_eye_s[1], r_eye_s[2] + 0.0015), radius=0.0132)

prim_data = {
    0: build_prim_from_faces(visible_skin_faces, verts_stand, raw_uv, body_ji_all, body_jw_all, uv_scale=1.0),
    1: make_layered_hair(),
    2: concat_prims([eye_l, eye_r]),
    3: concat_prims([make_3d_jacket_torso(), make_3d_sleeve(+1), make_3d_sleeve(-1)]),
    4: make_3d_jeans(),
    5: make_3d_boots(),
    6: make_3d_belt(),
}

def euler_to_quat(rx, ry, rz):
    cx, sx_ = math.cos(rx*0.5), math.sin(rx*0.5)
    cy, sy_ = math.cos(ry*0.5), math.sin(ry*0.5)
    cz, sz_ = math.cos(rz*0.5), math.sin(rz*0.5)
    return (sx_*cy*cz - cx*sy_*sz_, cx*sy_*cz + sx_*cy*sz_, cx*cy*sz_ - sx_*sy_*cz, cx*cy*cz + sx_*sy_*sz_)

def build_anim(name, dur, n_keys, pose_fn):
    times = [dur * i / (n_keys - 1) for i in range(n_keys)]
    rot_tracks = {j: [] for j in range(len(JOINTS))}
    hips_trans = []
    hip_base = JOINTS[0][2]
    for k in range(n_keys):
        tn = k / (n_keys - 1)
        rots, hoff = pose_fn(tn)
        hips_trans.append((hip_base[0]+hoff[0], hip_base[1]+hoff[1], hip_base[2]+hoff[2]))
        for j in range(len(JOINTS)):
            rot_tracks[j].append(euler_to_quat(*rots.get(j, (0.0, 0.0, 0.0))))
    return name, times, rot_tracks, hips_trans

def idle_pose(tn):
    s, c = math.sin(tn*2*math.pi), math.cos(tn*2*math.pi)
    return ({1:(0.015*s,0.015*c,0), 2:(0.022*s,-0.015*c,0), 4:(-0.016*s,0.035*c,0),
             5:(0.04+0.02*s,0,0.03), 6:(0.12+0.02*c,0,0), 7:(0.04-0.02*s,0,-0.03), 8:(0.12-0.02*c,0,0)}, (0,0.006*s,0))

def _smooth_pos(x): return 0.5 * (x + math.sqrt(x * x + 0.06))
def _foot_sole_y(hip_y, thigh_rx, shin_rx):
    l_th = JOINTS[9][2][1] - JOINTS[10][2][1]
    l_sh = JOINTS[10][2][1] - JOINTS[11][2][1]
    y_knee = (hip_y - (JOINTS[0][2][1] - JOINTS[9][2][1])) - l_th * math.cos(thigh_rx)
    y_ankle = y_knee - l_sh * math.cos(thigh_rx + shin_rx)
    return y_ankle - JOINTS[11][2][1]

def walk_pose(tn):
    ph = tn*2*math.pi; s, c = math.sin(ph), math.cos(ph)
    tl = 0.44*s; sl = -0.52*_smooth_pos(-c) - 0.12*_smooth_pos(-s)
    tr = -0.44*s; sr = -0.52*_smooth_pos(c) - 0.12*_smooth_pos(s)
    hy = -min(_foot_sole_y(JOINTS[0][2][1], tl, sl), _foot_sole_y(JOINTS[0][2][1], tr, sr))
    return ({0:(0.02,-0.08*s,0.03*c), 1:(0.03,0.07*s,-0.02*c), 2:(0.02,0.09*s,-0.02*c), 4:(-0.02,-0.07*s,0),
             5:(-0.34*s,0,0.04), 6:(0.24+0.20*max(0,-s),0,0), 7:(0.34*s,0,-0.04), 8:(0.24+0.20*max(0,s),0,0),
             9:(tl,0,0), 10:(sl,0,0), 11:(-0.18*sl-0.10*s,0,0), 12:(tr,0,0), 13:(sr,0,0), 14:(-0.18*sr+0.10*s,0,0)}, (0,hy,0))

def run_pose(tn):
    ph = tn*2*math.pi; s, c = math.sin(ph), math.cos(ph)
    tl = 0.78*s+0.08; sl = -1.06*_smooth_pos(-c) - 0.18*_smooth_pos(-s)
    tr = -0.78*s+0.08; sr = -1.06*_smooth_pos(c) - 0.18*_smooth_pos(s)
    hy = -min(_foot_sole_y(JOINTS[0][2][1], tl, sl), _foot_sole_y(JOINTS[0][2][1], tr, sr))
    return ({0:(-0.12,-0.12*s,0.04*c), 1:(-0.08,0.10*s,-0.02*c), 2:(-0.05,0.12*s,-0.02*c), 4:(0.18,-0.08*s,0),
             5:(-0.74*s+0.10,0,0.06), 6:(0.95+0.20*max(0,-s),0,0), 7:(0.74*s+0.10,0,-0.06), 8:(0.95+0.20*max(0,s),0,0),
             9:(tl,0,0), 10:(sl,0,0), 11:(-0.15*sl-0.12*s,0,0), 12:(tr,0,0), 13:(sr,0,0), 14:(-0.15*sr+0.12*s,0,0)}, (0,hy,0))

def ride_pose(tn):
    s = math.sin(tn*2*math.pi)
    return ({0:(-0.06,0,0), 1:(-0.10+0.02*s,0,0), 2:(-0.08+0.02*s,0,0), 4:(0.16,0,0),
             5:(0.62,-0.14,0.08), 6:(0.54,0,0), 7:(0.62,0.14,-0.08), 8:(0.54,0,0),
             9:(0.92,0,0.30), 10:(-0.88,0,0), 11:(0.18,0,0), 12:(0.92,0,-0.30), 13:(-0.88,0,0), 14:(0.18,0,0)}, (0,-0.16+0.015*s,0))

def tpose(tn): return ({}, (0,0,0))

ANIMATIONS = [
    build_anim("Idle", 2.40, 33, idle_pose), build_anim("Walk", 0.88, 33, walk_pose),
    build_anim("Run", 0.56, 33, run_pose),   build_anim("Ride", 0.80, 17, ride_pose),
    build_anim("TPose", 0.50, 3, tpose),
]

bin_data = bytearray()
buffer_views, accessors, images, textures = [], [], [], []
def pad4(b):
    rem = len(b) % 4
    if rem: b.extend(b"\x00" * (4 - rem))

def add_image_tex(png_bytes):
    pad4(bin_data); off = len(bin_data); bin_data.extend(png_bytes)
    bv = len(buffer_views); buffer_views.append({"buffer": 0, "byteOffset": off, "byteLength": len(png_bytes)})
    ii = len(images); images.append({"bufferView": bv, "mimeType": "image/png"})
    ti = len(textures); textures.append({"source": ii, "sampler": 0})
    return ti

def add_acc(arr, comp_type, acc_type, target=None, include_minmax=False):
    pad4(bin_data); raw = arr.tobytes(); off = len(bin_data); bin_data.extend(raw)
    bv = len(buffer_views); bvo = {"buffer": 0, "byteOffset": off, "byteLength": len(raw)}
    if target is not None: bvo["target"] = target
    buffer_views.append(bvo)
    acc = {"bufferView": bv, "componentType": comp_type, "count": len(arr), "type": acc_type}
    if include_minmax:
        acc["min"] = [float(np.min(arr))] if arr.ndim == 1 else [float(x) for x in np.min(arr, axis=0)]
        acc["max"] = [float(np.max(arr))] if arr.ndim == 1 else [float(x) for x in np.max(arr, axis=0)]
    idx = len(accessors); accessors.append(acc); return idx

t_skn_a, t_skn_n, t_skn_r = [add_image_tex(b) for b in TEX["skin"]]
t_eye_a                   = add_image_tex(TEX["eye"])
t_hir_a, t_hir_n, t_hir_r = [add_image_tex(b) for b in TEX["hair"]]
t_jac_a, t_jac_n, t_jac_r = [add_image_tex(b) for b in TEX["jacket"]]
t_den_a, t_den_n, t_den_r = [add_image_tex(b) for b in TEX["denim"]]
t_lth_a, t_lth_n, t_lth_r = [add_image_tex(b) for b in TEX["leather"]]

materials = [
    {"name": "human_skin",   "pbrMetallicRoughness": {"baseColorFactor": [0.90, 0.72, 0.58, 1.0], "metallicFactor": 0.0, "roughnessFactor": 0.66,
                              "baseColorTexture": {"index": t_skn_a}, "metallicRoughnessTexture": {"index": t_skn_r}}, "normalTexture": {"index": t_skn_n, "scale": 0.28}},
    {"name": "human_hair",   "pbrMetallicRoughness": {"baseColorFactor": [0.18, 0.115, 0.072, 1.0], "metallicFactor": 0.02, "roughnessFactor": 0.80,
                              "baseColorTexture": {"index": t_hir_a}, "metallicRoughnessTexture": {"index": t_hir_r}}, "normalTexture": {"index": t_hir_n, "scale": 0.95}},
    {"name": "human_eyes",   "pbrMetallicRoughness": {"baseColorFactor": [1.0, 1.0, 1.0, 1.0], "metallicFactor": 0.02, "roughnessFactor": 0.06,
                              "baseColorTexture": {"index": t_eye_a}}},
    {"name": "human_jacket", "pbrMetallicRoughness": {"baseColorFactor": [0.22, 0.26, 0.31, 1.0], "metallicFactor": 0.0, "roughnessFactor": 0.90,
                              "baseColorTexture": {"index": t_jac_a}, "metallicRoughnessTexture": {"index": t_jac_r}}, "normalTexture": {"index": t_jac_n, "scale": 0.65}},
    {"name": "human_pants",  "pbrMetallicRoughness": {"baseColorFactor": [0.17, 0.26, 0.40, 1.0], "metallicFactor": 0.0, "roughnessFactor": 0.88,
                              "baseColorTexture": {"index": t_den_a}, "metallicRoughnessTexture": {"index": t_den_r}}, "normalTexture": {"index": t_den_n, "scale": 0.72}},
    {"name": "human_shoes",  "pbrMetallicRoughness": {"baseColorFactor": [0.20, 0.14, 0.10, 1.0], "metallicFactor": 0.05, "roughnessFactor": 0.54,
                              "baseColorTexture": {"index": t_lth_a}, "metallicRoughnessTexture": {"index": t_lth_r}}, "normalTexture": {"index": t_lth_n, "scale": 0.82}},
    {"name": "human_belt",   "pbrMetallicRoughness": {"baseColorFactor": [0.24, 0.15, 0.09, 1.0], "metallicFactor": 0.12, "roughnessFactor": 0.46,
                              "baseColorTexture": {"index": t_lth_a}, "metallicRoughnessTexture": {"index": t_lth_r}}, "normalTexture": {"index": t_lth_n, "scale": 0.75}},
]

primitives = []
total_tris = 0
for mat_idx in range(7):
    pos, nrm, uv, tri, ji, jw = prim_data[mat_idx]
    total_tris += len(tri)
    primitives.append({
        "attributes": {
            "POSITION":   add_acc(pos, 5126, "VEC3", 34962, True),
            "NORMAL":     add_acc(nrm, 5126, "VEC3", 34962),
            "TEXCOORD_0": add_acc(uv,  5126, "VEC2", 34962),
            "JOINTS_0":   add_acc(ji,  5123, "VEC4", 34962),
            "WEIGHTS_0":  add_acc(jw,  5126, "VEC4", 34962),
        },
        "indices": add_acc(tri.reshape(-1), 5125, "SCALAR", 34963),
        "material": mat_idx,
    })

nodes = []
children_map = {i: [] for i in range(len(JOINTS))}
for i, (_, parent, _) in enumerate(JOINTS):
    if parent >= 0: children_map[parent].append(i)
for i, (jname, parent, wpos) in enumerate(JOINTS):
    t_rel = wpos if parent < 0 else (wpos[0]-JOINTS[parent][2][0], wpos[1]-JOINTS[parent][2][1], wpos[2]-JOINTS[parent][2][2])
    nd = {"name": jname, "translation": [float(t_rel[0]), float(t_rel[1]), float(t_rel[2])], "rotation": [0.0, 0.0, 0.0, 1.0]}
    if children_map[i]: nd["children"] = children_map[i]
    nodes.append(nd)
nodes.append({"name": "HumanMeshNode", "mesh": 0, "skin": 0})

ibms = []
for (_, _, wpos) in JOINTS:
    m = np.eye(4, dtype=np.float32); m[3, 0] = -wpos[0]; m[3, 1] = -wpos[1]; m[3, 2] = -wpos[2]
    ibms.append(m.reshape(16))
ibm_acc = add_acc(np.array(ibms, dtype=np.float32), 5126, "MAT4")

gltf_anims = []
for aname, times, rot_tracks, hips_trans in ANIMATIONS:
    t_acc = add_acc(np.array(times, dtype=np.float32), 5126, "SCALAR", include_minmax=True)
    samplers, channels = [], []
    ht_acc = add_acc(np.array(hips_trans, dtype=np.float32), 5126, "VEC3")
    samplers.append({"input": t_acc, "interpolation": "LINEAR", "output": ht_acc})
    channels.append({"sampler": 0, "target": {"node": 0, "path": "translation"}})
    for j in range(len(JOINTS)):
        r_acc = add_acc(np.array(rot_tracks[j], dtype=np.float32), 5126, "VEC4")
        samplers.append({"input": t_acc, "interpolation": "LINEAR", "output": r_acc})
        channels.append({"sampler": len(samplers) - 1, "target": {"node": j, "path": "rotation"}})
    gltf_anims.append({"name": aname, "samplers": samplers, "channels": channels})

pad4(bin_data)
gltf = {
    "asset": {"version": "2.0", "generator": "GtaDinoPokemon-v3.1.4-MakeHuman-CC0-Tailored3D"},
    "scene": 0, "scenes": [{"nodes": [0, 15]}], "nodes": nodes,
    "skins": [{"inverseBindMatrices": ibm_acc, "joints": list(range(len(JOINTS))), "skeleton": 0}],
    "meshes": [{"name": "MakeHumanCC0Tailored", "primitives": primitives}],
    "materials": materials,
    "samplers": [{"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497}],
    "images": images, "textures": textures, "animations": gltf_anims,
    "buffers": [{"byteLength": len(bin_data)}], "bufferViews": buffer_views, "accessors": accessors,
}
js = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
while len(js) % 4 != 0: js += b" "
total = 12 + 8 + len(js) + 8 + len(bin_data)
with open(OUT_PATH, "wb") as f:
    f.write(struct.pack("<III", 0x46546C67, 2, total))
    f.write(struct.pack("<II", len(js), 0x4E4F534A))
    f.write(js)
    f.write(struct.pack("<II", len(bin_data), 0x004E4942))
    f.write(bin_data)

print(f"Saved v3.1.4 MakeHuman CC0 Tailored soldier.glb: {os.path.getsize(OUT_PATH)//1024} KB, {total_tris} tris, {len(images)} embedded PNGs, {len(gltf_anims)} anims")
