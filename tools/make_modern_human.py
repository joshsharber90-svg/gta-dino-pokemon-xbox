#!/usr/bin/env python3
"""
Builds a clean, smooth-shaded, rigged everyday modern GTA-style human character
(assets/models/soldier.glb) with named materials for per-player customization:
  - Human_Skin   (head, nose, ears, neck, hands)
  - Human_Hair   (styled modern hair)
  - Human_Eyes   (eyes & eyebrows)
  - Human_Jacket (everyday street jacket / hoodie torso & sleeves)
  - Human_Pants  (casual denim jeans / pants)
  - Human_Shoes  (modern sneakers)
Height: 1.80m, facing -Z (matches city_world.cpp yaw + PI).
Animations: Idle, Walk, Run, TPose.
"""
import json, math, os, struct
import numpy as np

OUT_PATH = "/workspace/gta-dino-pokemon-xbox/assets/models/soldier.glb"

# ---------------------------------------------------------------------------
# Skeleton (15 joints, Y-up, facing -Z)
# ---------------------------------------------------------------------------
JOINTS = [
    # (name, parent_idx, bind_pos)
    ("Hips",      -1, ( 0.00, 0.94,  0.00)),  # 0
    ("Spine",      0, ( 0.00, 1.12,  0.00)),  # 1
    ("Chest",      1, ( 0.00, 1.34,  0.00)),  # 2
    ("Neck",       2, ( 0.00, 1.49,  0.00)),  # 3
    ("Head",       3, ( 0.00, 1.62,  0.00)),  # 4
    ("UpperArmL",  2, ( 0.21, 1.41,  0.00)),  # 5
    ("ForearmL",   5, ( 0.25, 1.13,  0.01)),  # 6
    ("UpperArmR",  2, (-0.21, 1.41,  0.00)),  # 7
    ("ForearmR",   7, (-0.25, 1.13,  0.01)),  # 8
    ("ThighL",     0, ( 0.10, 0.91,  0.00)),  # 9
    ("ShinL",      9, ( 0.10, 0.50,  0.01)),  # 10
    ("FootL",     10, ( 0.10, 0.09,  0.00)),  # 11
    ("ThighR",     0, (-0.10, 0.91,  0.00)),  # 12
    ("ShinR",     12, (-0.10, 0.50,  0.01)),  # 13
    ("FootR",     13, (-0.10, 0.09,  0.00)),  # 14
]

# ---------------------------------------------------------------------------
# Smooth parametric mesh builders (CCW outward in glTF RH)
# ---------------------------------------------------------------------------
def make_loft(rings, segs=24, cap_bottom=True, cap_top=True, closed_uv=True):
    """
    rings: list of (cx, cy, cz, rx, rz, tilt_x) tuples from bottom to top.
    Returns (pos, nrm, uv, tris).
    """
    verts = []
    uvs = []
    n_rings = len(rings)
    for ri, r in enumerate(rings):
        cx, cy, cz, rx, rz = r[0], r[1], r[2], r[3], r[4]
        tilt = r[5] if len(r) > 5 else 0.0
        v_coord = ri / max(1, n_rings - 1)
        for si in range(segs):
            ang = 2.0 * math.pi * si / segs
            ca, sa = math.cos(ang), math.sin(ang)
            x = cx + rx * ca
            z = cz + rz * sa
            y = cy + tilt * sa
            verts.append([x, y, z])
            uvs.append([si / segs, v_coord])

    tris = []
    for ri in range(n_rings - 1):
        b0 = ri * segs
        b1 = (ri + 1) * segs
        for si in range(segs):
            sn = (si + 1) % segs
            # Outward CCW in RH (Y-up): around +Y, angle goes +X -> +Z, so (b0+si, b1+si, b0+sn)
            # Check: v0=(rx,0,0), v1=(rx,1,0), v2=(0,0,rz) -> (v1-v0)x(v2-v0) = (0,1,0)x(-rx,0,rz) = (rz,0,rx) OUTWARD!
            tris.append([b0 + si, b1 + si, b0 + sn])
            tris.append([b0 + sn, b1 + si, b1 + sn])

    if cap_bottom:
        c = rings[0]
        c_idx = len(verts)
        verts.append([c[0], c[1], c[2]])
        uvs.append([0.5, 0.0])
        for si in range(segs):
            sn = (si + 1) % segs
            tris.append([c_idx, si, sn])
    if cap_top:
        c = rings[-1]
        c_idx = len(verts)
        verts.append([c[0], c[1], c[2]])
        uvs.append([0.5, 1.0])
        b = (n_rings - 1) * segs
        for si in range(segs):
            sn = (si + 1) % segs
            tris.append([c_idx, b + sn, b + si])

    pos = np.array(verts, dtype=np.float32)
    uv = np.array(uvs, dtype=np.float32)
    tri = np.array(tris, dtype=np.uint32)
    nrm = compute_smooth_normals(pos, tri)
    return pos, nrm, uv, tri

def make_ellipsoid(cx, cy, cz, rx, ry, rz, lat=14, lon=22):
    verts = []
    uvs = []
    for i in range(lat + 1):
        phi = math.pi * i / lat  # 0 at top (+Y), pi at bottom (-Y)
        sp, cp = math.sin(phi), math.cos(phi)
        for j in range(lon):
            th = 2.0 * math.pi * j / lon
            ct, st = math.cos(th), math.sin(th)
            verts.append([cx + rx * sp * ct, cy + ry * cp, cz + rz * sp * st])
            uvs.append([j / lon, i / lat])
    tris = []
    for i in range(lat):
        r0 = i * lon
        r1 = (i + 1) * lon
        for j in range(lon):
            jn = (j + 1) % lon
            # phi increases downward (-Y), so r1 is below r0
            tris.append([r0 + j, r0 + jn, r1 + j])
            tris.append([r0 + jn, r1 + jn, r1 + j])
    pos = np.array(verts, dtype=np.float32)
    uv = np.array(uvs, dtype=np.float32)
    tri = np.array(tris, dtype=np.uint32)
    nrm = compute_smooth_normals(pos, tri)
    return pos, nrm, uv, tri

def compute_smooth_normals(pos, tri):
    nrm = np.zeros_like(pos)
    v0 = pos[tri[:, 0]]
    v1 = pos[tri[:, 1]]
    v2 = pos[tri[:, 2]]
    fn = np.cross(v1 - v0, v2 - v0)
    np.add.at(nrm, tri[:, 0], fn)
    np.add.at(nrm, tri[:, 1], fn)
    np.add.at(nrm, tri[:, 2], fn)
    lens = np.linalg.norm(nrm, axis=1, keepdims=True)
    nrm = np.divide(nrm, np.maximum(lens, 1e-8))
    return nrm.astype(np.float32)

def merge_parts(parts):
    """parts: list of (pos, nrm, uv, tri, j_idx, j_w)"""
    ps, ns, us, ts, js, ws = [], [], [], [], [], []
    off = 0
    for p, n, u, t, ji, jw in parts:
        ps.append(p)
        ns.append(n)
        us.append(u)
        ts.append(t + off)
        js.append(ji)
        ws.append(jw)
        off += len(p)
    return (np.vstack(ps), np.vstack(ns), np.vstack(us),
            np.vstack(ts).astype(np.uint32),
            np.vstack(js).astype(np.uint16),
            np.vstack(ws).astype(np.float32))

def rigid_weights(n, joint_id):
    ji = np.zeros((n, 4), dtype=np.uint16)
    jw = np.zeros((n, 4), dtype=np.float32)
    ji[:, 0] = joint_id
    jw[:, 0] = 1.0
    return ji, jw

def blend_y_weights(pos, y0, y1, j0, j1):
    t = np.clip((pos[:, 1] - y0) / max(1e-5, (y1 - y0)), 0.0, 1.0)
    t = t * t * (3.0 - 2.0 * t)  # smoothstep
    n = len(pos)
    ji = np.zeros((n, 4), dtype=np.uint16)
    jw = np.zeros((n, 4), dtype=np.float32)
    ji[:, 0] = j0
    ji[:, 1] = j1
    jw[:, 0] = 1.0 - t
    jw[:, 1] = t
    return ji, jw

def multi_y_weights(pos, stops):
    """stops: sorted list of (y, joint_id)"""
    n = len(pos)
    ji = np.zeros((n, 4), dtype=np.uint16)
    jw = np.zeros((n, 4), dtype=np.float32)
    y = pos[:, 1]
    for k in range(n):
        yk = y[k]
        if yk <= stops[0][0]:
            ji[k, 0] = stops[0][1]; jw[k, 0] = 1.0
        elif yk >= stops[-1][0]:
            ji[k, 0] = stops[-1][1]; jw[k, 0] = 1.0
        else:
            for s in range(len(stops) - 1):
                if stops[s][0] <= yk <= stops[s + 1][0]:
                    t = (yk - stops[s][0]) / max(1e-5, stops[s + 1][0] - stops[s][0])
                    t = t * t * (3.0 - 2.0 * t)
                    ji[k, 0] = stops[s][1]; jw[k, 0] = 1.0 - t
                    ji[k, 1] = stops[s + 1][1]; jw[k, 1] = t
                    break
    return ji, jw

# ---------------------------------------------------------------------------
# Build each named material group
# ---------------------------------------------------------------------------
skin_parts = []
hair_parts = []
eye_parts = []
jacket_parts = []
pants_parts = []
shoe_parts = []

# 1. HUMAN_SKIN: Neck, sculpted Head, Nose, Ears, Hands
# Neck
p, n, u, t = make_loft([
    (0.0, 1.44, 0.00, 0.062, 0.060),
    (0.0, 1.50, 0.00, 0.056, 0.055),
    (0.0, 1.57, 0.00, 0.058, 0.058),
], segs=20)
ji, jw = blend_y_weights(p, 1.45, 1.56, 3, 4)
skin_parts.append((p, n, u, t, ji, jw))

# Sculpted Head (slight jaw taper + rounded cranium)
p, n, u, t = make_loft([
    (0.0, 1.545, -0.015, 0.048, 0.055),  # chin
    (0.0, 1.575, -0.012, 0.074, 0.082),  # jaw
    (0.0, 1.620, -0.006, 0.088, 0.098),  # cheeks
    (0.0, 1.665, -0.002, 0.092, 0.104),  # brow
    (0.0, 1.715,  0.004, 0.090, 0.102),  # forehead/cranium
    (0.0, 1.755,  0.006, 0.074, 0.084),  # upper head
    (0.0, 1.780,  0.006, 0.044, 0.050),  # crown
], segs=26)
skin_parts.append((p, n, u, t, *rigid_weights(len(p), 4)))

# Nose (facing -Z)
p, n, u, t = make_ellipsoid(0.0, 1.628, -0.100, 0.015, 0.022, 0.018, lat=8, lon=12)
skin_parts.append((p, n, u, t, *rigid_weights(len(p), 4)))

# Ears
for sx in (-1.0, 1.0):
    p, n, u, t = make_ellipsoid(sx * 0.092, 1.640, 0.005, 0.014, 0.026, 0.018, lat=8, lon=12)
    skin_parts.append((p, n, u, t, *rigid_weights(len(p), 4)))

# Hands (Left=ForearmL=6, Right=ForearmR=8)
for sx, fj in ((1.0, 6), (-1.0, 8)):
    p, n, u, t = make_ellipsoid(sx * 0.264, 0.855, -0.005, 0.036, 0.058, 0.028, lat=10, lon=14)
    skin_parts.append((p, n, u, t, *rigid_weights(len(p), fj)))

# 2. HUMAN_HAIR: Sleek continuous modern hairstyle (top volume + swept back + bangs, open for face!)
p, n, u, t = make_ellipsoid(0.0, 1.695, 0.016, 0.098, 0.102, 0.108, lat=18, lon=28)
# Carve face opening smoothly on front (-Z) below forehead
for k in range(len(p)):
    x, y, z = p[k]
    if z < -0.015 and y < 1.715:
        fade = min(1.0, (1.715 - y) / 0.09)
        p[k, 2] = z + fade * max(0.0, (-0.015 - z)) * 1.15
n = compute_smooth_normals(p, t)
hair_parts.append((p, n, u, t, *rigid_weights(len(p), 4)))

# Styled front hair sweep across upper forehead
p, n, u, t = make_ellipsoid(0.0, 1.745, -0.048, 0.084, 0.034, 0.052, lat=12, lon=20)
hair_parts.append((p, n, u, t, *rigid_weights(len(p), 4)))

# 3. HUMAN_EYES: Crisp dark eyes + eyebrows (facing -Z)
for sx in (-1.0, 1.0):
    p, n, u, t = make_ellipsoid(sx * 0.034, 1.655, -0.091, 0.013, 0.011, 0.008, lat=8, lon=12)
    eye_parts.append((p, n, u, t, *rigid_weights(len(p), 4)))
    # Eyebrow
    p, n, u, t = make_ellipsoid(sx * 0.035, 1.676, -0.094, 0.022, 0.0055, 0.006, lat=6, lon=10)
    eye_parts.append((p, n, u, t, *rigid_weights(len(p), 4)))

# 4. HUMAN_JACKET: Modern GTA-style everyday jacket / hoodie (torso + collar + both sleeves)
p, n, u, t = make_loft([
    (0.0, 0.78,  0.00, 0.178, 0.126),  # extended hem: overlaps the pelvis so no dark waist/hip gap
    (0.0, 0.87,  0.00, 0.172, 0.122),  # jacket hem cleanly over hips
    (0.0, 0.97,  0.00, 0.162, 0.114),  # waist
    (0.0, 1.12,  0.00, 0.172, 0.120),  # mid torso
    (0.0, 1.28, -0.005, 0.198, 0.130), # chest
    (0.0, 1.38,  0.00, 0.218, 0.122),  # broad shoulders
    (0.0, 1.44,  0.00, 0.180, 0.106),  # rounded trapezius slope
    (0.0, 1.48,  0.00, 0.095, 0.085),  # jacket collar
], segs=30)
ji, jw = multi_y_weights(p, [(0.92, 0), (1.12, 1), (1.35, 2)])
jacket_parts.append((p, n, u, t, ji, jw))

# Left & Right Sleeves (UpperArm -> Forearm, slight natural hang)
for sx, uj, fj in ((1.0, 5, 6), (-1.0, 7, 8)):
    # Smooth rounded deltoid shoulder cap
    p, n, u, t = make_ellipsoid(sx * 0.198, 1.375, 0.0, 0.068, 0.072, 0.068, lat=12, lon=18)
    jacket_parts.append((p, n, u, t, *rigid_weights(len(p), uj)))

    p, n, u, t = make_loft([
        (sx * 0.262, 0.905, -0.004, 0.043, 0.043),  # wrist cuff
        (sx * 0.252, 1.020,  0.004, 0.049, 0.049),  # mid forearm
        (sx * 0.240, 1.135,  0.010, 0.055, 0.055),  # elbow
        (sx * 0.222, 1.265,  0.005, 0.061, 0.061),  # mid bicep
        (sx * 0.202, 1.375,  0.000, 0.064, 0.064),  # shoulder
    ], segs=22)
    ji, jw = blend_y_weights(p, 1.07, 1.20, fj, uj)
    jacket_parts.append((p, n, u, t, ji, jw))

# 5. HUMAN_PANTS: Casual denim jeans / pants (pelvis + left & right legs)
p, n, u, t = make_loft([
    (0.0, 0.82, 0.00, 0.155, 0.106),
    (0.0, 0.89, 0.00, 0.162, 0.112),
    (0.0, 0.95, 0.00, 0.158, 0.110),
    (0.0, 1.02, 0.00, 0.152, 0.106),  # raised waist: tucks up inside the jacket torso
], segs=24)
pants_parts.append((p, n, u, t, *rigid_weights(len(p), 0)))

for sx, tj, sj in ((1.0, 9, 10), (-1.0, 12, 13)):
    p, n, u, t = make_loft([
        (sx * 0.102, 0.100,  0.002, 0.056, 0.058),  # ankle cuff
        (sx * 0.102, 0.300,  0.006, 0.062, 0.064),  # calf
        (sx * 0.102, 0.500,  0.008, 0.068, 0.070),  # knee
        (sx * 0.102, 0.710,  0.004, 0.079, 0.082),  # thigh
        (sx * 0.098, 0.910,  0.000, 0.088, 0.092),  # hip socket
    ], segs=22)
    ji, jw = blend_y_weights(p, 0.43, 0.57, sj, tj)
    pants_parts.append((p, n, u, t, ji, jw))

# 6. HUMAN_SHOES: Modern casual sneakers (toe pointing -Z!)
for sx, foot_j in ((1.0, 11), (-1.0, 14)):
    # Main sneaker body
    p, n, u, t = make_loft([
        (sx * 0.102, 0.000, -0.030, 0.055, 0.125),  # sole bottom
        (sx * 0.102, 0.032, -0.032, 0.057, 0.128),  # midsole
        (sx * 0.102, 0.068, -0.020, 0.054, 0.105),  # upper vamp
        (sx * 0.102, 0.108,  0.002, 0.052, 0.064),  # ankle collar
    ], segs=20)
    shoe_parts.append((p, n, u, t, *rigid_weights(len(p), foot_j)))

# ---------------------------------------------------------------------------
# Animation builder (quaternion rotations around joint pivots)
# ---------------------------------------------------------------------------
def quat_euler_xyz(rx, ry, rz):
    cx, sx = math.cos(rx * 0.5), math.sin(rx * 0.5)
    cy, sy = math.cos(ry * 0.5), math.sin(ry * 0.5)
    cz, sz = math.cos(rz * 0.5), math.sin(rz * 0.5)
    # q = qz * qy * qx
    w = cx*cy*cz + sx*sy*sz
    x = sx*cy*cz - cx*sy*sz
    y = cx*sy*cz + sx*cy*sz
    z = cx*cy*sz - sx*sy*cz
    return [x, y, z, w]

def build_anim(name, duration, n_frames, fn):
    """fn(t_norm) -> dict of joint_idx -> (rot_euler_xyz, opt_trans_offset)"""
    times = np.linspace(0.0, duration, n_frames, dtype=np.float32)
    rot_tracks = {j: [] for j in range(len(JOINTS))}
    hip_trans = []
    for k in range(n_frames):
        tn = k / max(1, n_frames - 1)
        pose = fn(tn)
        for j in range(len(JOINTS)):
            if j in pose:
                rx, ry, rz = pose[j][0]
                rot_tracks[j].append(quat_euler_xyz(rx, ry, rz))
            else:
                rot_tracks[j].append([0.0, 0.0, 0.0, 1.0])
        dy = pose.get(0, ((0,0,0), 0.0))[1]
        bx, by, bz = JOINTS[0][2]
        hip_trans.append([bx, by + dy, bz])
    return name, times, rot_tracks, np.array(hip_trans, dtype=np.float32)

def idle_pose(tn):
    a = 2.0 * math.pi * tn
    return {
        0: ((0.0, 0.0, 0.0), 0.008 * math.sin(a)),
        2: ((0.025 * math.sin(a), 0.0, 0.0), 0.0),
        4: ((0.02 * math.sin(a), 0.06 * math.sin(a * 0.5), 0.0), 0.0),
        5: ((0.03 * math.sin(a), 0.0, -0.05), 0.0),
        7: ((-0.03 * math.sin(a), 0.0, 0.05), 0.0),
        6: ((0.08, 0.0, 0.0), 0.0),
        8: ((0.08, 0.0, 0.0), 0.0),
    }

def _smooth_pos(x):
    # Smooth C2 positive-only bump (eliminates hard kink of max(0, x)!)
    return 0.5 * (x + math.sqrt(x * x + 0.04)) - 0.10

def _foot_sole_y(hip_y, thigh_rx, shin_rx):
    # Exact DirectX LH row-vector FK for leg pointing down (0, -L, 0):
    # v * R_x(rx) -> y' = -L * cos(rx), z' = -L * sin(rx)
    # So rx > 0 swings FORWARD (-Z), rx < 0 bends BACKWARD (+Z)!
    y_hip = hip_y - 0.03
    y_knee = y_hip - 0.41 * math.cos(thigh_rx)
    y_ankle = y_knee - 0.41 * math.cos(thigh_rx + shin_rx)
    return y_ankle - 0.09  # sole bottom offset below ankle joint

def walk_pose(tn):
    a = 2.0 * math.pi * tn
    s = math.sin(a)
    # Smooth C2 natural human gait (DirectX LH: rx > 0 swings FORWARD -Z, rx < 0 bends BACKWARD +Z!)
    # Left leg phase a, Right leg phase a + pi
    thigh_l =  0.46 * math.sin(a)
    thigh_r = -0.46 * math.sin(a)
    # Knee ONLY bends backward (rx <= 0): peaks during swing phase (when leg is passing forward), slight soft bend at heel strike
    knee_l  = -0.05 - 0.72 * max(0.0, 0.5 * (1.0 + math.cos(a - 0.35))) ** 2.2
    knee_r  = -0.05 - 0.72 * max(0.0, 0.5 * (1.0 - math.cos(a - 0.35))) ** 2.2
    # Ankle: heel-strike dorsiflexion (+rx) -> flat stance -> toe-off plantarflexion (-rx)
    foot_l  =  0.14 * math.sin(a + 0.55) - 0.30 * (knee_l + 0.05) * 0.25
    foot_r  = -0.14 * math.sin(a + 0.55) - 0.30 * (knee_r + 0.05) * 0.25
    # Exact stance-foot ground locking: compute lowest sole Y and shift hips so stance foot plants cleanly at y = 0.000!
    min_sole = min(_foot_sole_y(0.94, thigh_l, knee_l), _foot_sole_y(0.94, thigh_r, knee_r))
    dy = -min_sole
    return {
        0:  ((-0.02, -0.05 * s, 0.0), dy),
        1:  ((-0.02,  0.04 * s, 0.0), 0.0),
        2:  ((-0.01,  0.05 * s, 0.0), 0.0),
        # Legs (anatomical forward-pointing knee, backward-folding shin!)
        9:  ((thigh_l, 0.0, 0.0), 0.0),
        10: ((knee_l,  0.0, 0.0), 0.0),
        11: ((foot_l,  0.0, 0.0), 0.0),
        12: ((thigh_r, 0.0, 0.0), 0.0),
        13: ((knee_r,  0.0, 0.0), 0.0),
        14: ((foot_r,  0.0, 0.0), 0.0),
        # Counter-swinging natural arms (elbow bends FORWARD -> positive rx!)
        5:  ((-0.38 * s, 0.0, -0.05), 0.0),
        6:  (( 0.22 + 0.16 * max(0.0, -s), 0.0, 0.0), 0.0),
        7:  (( 0.38 * s, 0.0,  0.05), 0.0),
        8:  (( 0.22 + 0.16 * max(0.0,  s), 0.0, 0.0), 0.0),
    }

def run_pose(tn):
    a = 2.0 * math.pi * tn
    s = math.sin(a)
    # Athletic forward-leaning run (rx > 0 forward -Z, knee rx <= 0 backward +Z!)
    thigh_l =  0.76 * math.sin(a) + 0.08
    thigh_r = -0.76 * math.sin(a) + 0.08
    knee_l  = -0.10 - 1.18 * max(0.0, 0.5 * (1.0 + math.cos(a - 0.40))) ** 1.9
    knee_r  = -0.10 - 1.18 * max(0.0, 0.5 * (1.0 - math.cos(a - 0.40))) ** 1.9
    foot_l  =  0.18 * math.sin(a + 0.50)
    foot_r  = -0.18 * math.sin(a + 0.50)
    min_sole = min(_foot_sole_y(0.94, thigh_l, knee_l), _foot_sole_y(0.94, thigh_r, knee_r))
    # Slight airborne float (+0.035m) only at peak flight, clean plant during stance!
    flight = 0.030 * (abs(math.cos(a)) ** 2)
    dy = -min_sole + flight
    return {
        0:  (( 0.10, -0.08 * s, 0.0), dy),
        1:  (( 0.06,  0.06 * s, 0.0), 0.0),
        2:  (( 0.05,  0.08 * s, 0.0), 0.0),
        4:  ((-0.12,  0.0, 0.0), 0.0),
        # Legs
        9:  ((thigh_l, 0.0, 0.0), 0.0),
        10: ((knee_l,  0.0, 0.0), 0.0),
        11: ((foot_l,  0.0, 0.0), 0.0),
        12: ((thigh_r, 0.0, 0.0), 0.0),
        13: ((knee_r,  0.0, 0.0), 0.0),
        14: ((foot_r,  0.0, 0.0), 0.0),
        # Pumping arms (elbows bent forward +rx!)
        5:  ((-0.72 * s, 0.0, -0.08), 0.0),
        6:  (( 0.92, 0.0, 0.0), 0.0),
        7:  (( 0.72 * s, 0.0,  0.08), 0.0),
        8:  (( 0.92, 0.0, 0.0), 0.0),
    }

def ride_pose(tn):
    a = 2.0 * math.pi * tn
    bob = 0.016 * math.sin(a)
    # DirectX LH facing -Z: +rx pitches thighs FORWARD (-Z), -rx bends knees BACKWARD (+Z)!
    return {
        0: (( 0.06, 0.0, 0.0), -0.38 + bob),
        1: (( 0.05, 0.0, 0.0), 0.0),
        2: (( 0.04, 0.0, 0.0), 0.0),
        4: ((-0.08, 0.0, 0.0), 0.0),
        # Left & right thighs straddling the saddle (pitched forward & splayed outward, knees bent back)
        9:  (( 1.05, 0.0, -0.42), 0.0),
        10: ((-1.22, 0.0,  0.00), 0.0),
        12: (( 1.05, 0.0,  0.42), 0.0),
        13: ((-1.22, 0.0,  0.00), 0.0),
        # Arms forward holding dinosaur reins
        5:  (( 0.72 + 0.04 * math.sin(a), 0.0, -0.14), 0.0),
        6:  (( 0.58, 0.0, 0.0), 0.0),
        7:  (( 0.72 + 0.04 * math.sin(a), 0.0,  0.14), 0.0),
        8:  (( 0.58, 0.0, 0.0), 0.0),
    }

def tpose(tn):
    return {}

ANIMS = [
    build_anim("Idle",  2.40, 33, idle_pose),
    build_anim("Walk",  0.88, 33, walk_pose),
    build_anim("Run",   0.56, 33, run_pose),
    build_anim("Ride",  0.80, 17, ride_pose),
    build_anim("TPose", 0.50, 3,  tpose),
]

# ---------------------------------------------------------------------------
# Pack GLB 2.0
# ---------------------------------------------------------------------------
bin_buf = bytearray()
buffer_views = []
accessors = []

def add_accessor(arr, comp_type, acc_type, target=None, add_minmax=False):
    raw = arr.tobytes()
    while len(bin_buf) % 4 != 0:
        bin_buf.append(0)
    off = len(bin_buf)
    bin_buf.extend(raw)
    bv = {"buffer": 0, "byteOffset": off, "byteLength": len(raw)}
    if target is not None:
        bv["target"] = target
    bv_idx = len(buffer_views)
    buffer_views.append(bv)
    acc = {
        "bufferView": bv_idx,
        "componentType": comp_type,
        "count": len(arr),
        "type": acc_type,
    }
    if add_minmax:
        if arr.ndim == 1:
            acc["min"] = [float(arr.min())]
            acc["max"] = [float(arr.max())]
        else:
            acc["min"] = [float(x) for x in arr.min(axis=0)]
            acc["max"] = [float(x) for x in arr.max(axis=0)]
    acc_idx = len(accessors)
    accessors.append(acc)
    return acc_idx

MATERIALS = [
    ("Human_Skin",   [0.86, 0.67, 0.53, 1.0], 0.0, 0.72),
    ("Human_Hair",   [0.18, 0.12, 0.08, 1.0], 0.0, 0.78),
    ("Human_Eyes",   [0.08, 0.08, 0.10, 1.0], 0.0, 0.25),
    ("Human_Jacket", [0.85, 0.85, 0.88, 1.0], 0.0, 0.80),
    ("Human_Pants",  [0.24, 0.34, 0.50, 1.0], 0.0, 0.86),
    ("Human_Shoes",  [0.88, 0.88, 0.90, 1.0], 0.0, 0.65),
]
MAT_GROUPS = [skin_parts, hair_parts, eye_parts, jacket_parts, pants_parts, shoe_parts]

gltf_materials = []
primitives = []
total_verts = 0
total_tris = 0

for mi, ((mname, col, met, rough), parts) in enumerate(zip(MATERIALS, MAT_GROUPS)):
    gltf_materials.append({
        "name": mname,
        "pbrMetallicRoughness": {
            "baseColorFactor": col,
            "metallicFactor": met,
            "roughnessFactor": rough,
        },
        "doubleSided": False,
    })
    pos, nrm, uv, tri, ji, jw = merge_parts(parts)
    total_verts += len(pos)
    total_tris += len(tri)
    primitives.append({
        "attributes": {
            "POSITION":   add_accessor(pos, 5126, "VEC3", 34962, True),
            "NORMAL":     add_accessor(nrm, 5126, "VEC3", 34962),
            "TEXCOORD_0": add_accessor(uv,  5126, "VEC2", 34962),
            "JOINTS_0":   add_accessor(ji,  5123, "VEC4", 34962),
            "WEIGHTS_0":  add_accessor(jw,  5126, "VEC4", 34962),
        },
        "indices": add_accessor(tri.reshape(-1), 5125, "SCALAR", 34963),
        "material": mi,
    })

# Nodes: 0 = CharacterRoot, 1 = HumanMesh, 2..16 = Joints 0..14
nodes = [
    {"name": "CharacterRoot", "children": [1, 2]},
    {"name": "HumanMesh", "mesh": 0, "skin": 0},
]
joint_node_indices = []
for j_idx, (jname, parent_j, bpos) in enumerate(JOINTS):
    n_idx = 2 + j_idx
    joint_node_indices.append(n_idx)
    if parent_j < 0:
        local_t = list(bpos)
    else:
        pb = JOINTS[parent_j][2]
        local_t = [bpos[0] - pb[0], bpos[1] - pb[1], bpos[2] - pb[2]]
    children = [2 + ci for ci, (_, pj, _) in enumerate(JOINTS) if pj == j_idx]
    node = {"name": jname, "translation": local_t, "rotation": [0.0, 0.0, 0.0, 1.0]}
    if children:
        node["children"] = children
    nodes.append(node)

# Inverse bind matrices (column-major 4x4 in glTF!)
ibms = []
for _, _, bpos in JOINTS:
    m = np.eye(4, dtype=np.float32)
    m[3, 0] = -bpos[0]
    m[3, 1] = -bpos[1]
    m[3, 2] = -bpos[2]
    ibms.append(m.reshape(16))
ibm_acc = add_accessor(np.array(ibms, dtype=np.float32), 5126, "MAT4")

gltf_anims = []
for aname, times, rot_tracks, hip_trans in ANIMS:
    t_acc = add_accessor(times, 5126, "SCALAR", add_minmax=True)
    samplers = []
    channels = []
    # Hip translation
    ht_acc = add_accessor(hip_trans, 5126, "VEC3")
    samplers.append({"input": t_acc, "interpolation": "LINEAR", "output": ht_acc})
    channels.append({"sampler": len(samplers) - 1, "target": {"node": joint_node_indices[0], "path": "translation"}})
    # Joint rotations
    for j_idx in range(len(JOINTS)):
        q_arr = np.array(rot_tracks[j_idx], dtype=np.float32)
        q_acc = add_accessor(q_arr, 5126, "VEC4")
        samplers.append({"input": t_acc, "interpolation": "LINEAR", "output": q_acc})
        channels.append({"sampler": len(samplers) - 1, "target": {"node": joint_node_indices[j_idx], "path": "rotation"}})
    gltf_anims.append({"name": aname, "samplers": samplers, "channels": channels})

while len(bin_buf) % 4 != 0:
    bin_buf.append(0)

gltf = {
    "asset": {"version": "2.0", "generator": "GTA-Dino-Pokemon Modern Human Builder"},
    "scene": 0,
    "scenes": [{"nodes": [0]}],
    "nodes": nodes,
    "meshes": [{"name": "ModernHuman", "primitives": primitives}],
    "skins": [{"name": "HumanRig", "inverseBindMatrices": ibm_acc, "joints": joint_node_indices}],
    "materials": gltf_materials,
    "animations": gltf_anims,
    "buffers": [{"byteLength": len(bin_buf)}],
    "bufferViews": buffer_views,
    "accessors": accessors,
}

json_bytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
while len(json_bytes) % 4 != 0:
    json_bytes += b" "

total_len = 12 + 8 + len(json_bytes) + 8 + len(bin_buf)
with open(OUT_PATH, "wb") as f:
    f.write(struct.pack("<III", 0x46546C67, 2, total_len))
    f.write(struct.pack("<II", len(json_bytes), 0x4E4F534A))
    f.write(json_bytes)
    f.write(struct.pack("<II", len(bin_buf), 0x004E4942))
    f.write(bin_buf)

print(f"Built modern GTA-style human {OUT_PATH}: {total_verts} verts, {total_tris} tris, {len(JOINTS)} joints, {len(ANIMS)} anims -> {total_len//1024} KB")
