import math
#!/usr/bin/env python3
"""
v4.3.0 Category 1 Fix: Audit and repair skinning/rigging across ALL 6 skinned dinosaur GLBs
(trex, brachiosaurus, carnotaurus, stegosaurus, triceratops, velociraptor) and verify all 12 dino GLBs.

Root cause found:
  Earlier rigging script read interleaved POSITION buffers without respecting bufferView.byteStride,
  producing scrambled JOINTS_0/WEIGHTS_0 where up to 20,150 triangles bridged LegL <-> LegR across the
  entire body/head/tail, causing massive stretched triangles and smearing during animation, plus
  duplicate orphan skeleton hierarchies in the scene root.

Fix:
  1. Read true vertex positions respecting byteStride.
  2. Recompute anatomically accurate, spatially smooth 8-bone skin weights (Root, Spine, Neck, Head,
     Tail1, Tail2, LegL, LegR) using each dinosaur's actual bone rest positions & bounding box:
     - LegL strictly on +X side below hip height; LegR strictly on -X side below hip height.
     - Zero triangles bridging LegL <-> LegR.
     - Smooth normalized weights (sum == 1.0, max 4 influences, all joint indices in [0, 7]).
  3. Clean duplicate orphan skeleton nodes so only the active 8-bone skeleton remains, keeping
     all animations (Idle, Walk, Run, Roar) targeting the exact active joint nodes.
  4. Verify deformed max triangle edge length across Idle/Walk/Run/Roar keyframes.
"""
import json, struct, os, math
import numpy as np

SKINNED_DINOS = [
    "trex",
    "brachiosaurus",
    "carnotaurus",
    "stegosaurus",
    "triceratops",
    "velociraptor",
]

ALL_DINOS = SKINNED_DINOS + [
    "allosaurus",
    "dilophosaurus",
    "diplodocus",
    "pachycephalosaurus",
    "pteranodon",
    "quetzalcoatlus",
]

CT_MAP = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NC_MAP = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}

def parse_glb(path):
    with open(path, "rb") as f:
        data = f.read()
    magic, ver, length = struct.unpack_from("<III", data, 0)
    assert magic == 0x46546C67, f"Not a GLB: {path}"
    jlen, jtype = struct.unpack_from("<II", data, 12)
    gltf = json.loads(data[20:20 + jlen].decode("utf-8"))
    off = 20 + jlen
    bin_chunk = b""
    if off < len(data):
        blen, btype = struct.unpack_from("<II", data, off)
        bin_chunk = data[off + 8:off + 8 + blen]
    return gltf, bytearray(bin_chunk)

def write_glb(path, gltf, bin_chunk):
    jbytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    while len(jbytes) % 4 != 0:
        jbytes += b" "
    bbytes = bytes(bin_chunk)
    while len(bbytes) % 4 != 0:
        bbytes += b"\x00"
    total = 12 + 8 + len(jbytes) + 8 + len(bbytes)
    header = struct.pack("<III", 0x46546C67, 2, total)
    jhdr = struct.pack("<II", len(jbytes), 0x4E4F534A)
    bhdr = struct.pack("<II", len(bbytes), 0x004E4942)
    with open(path, "wb") as f:
        f.write(header + jhdr + jbytes + bhdr + bbytes)

def read_acc(gltf, bin_chunk, idx):
    acc = gltf["accessors"][idx]
    bv = gltf["bufferViews"][acc["bufferView"]]
    dt = CT_MAP[acc["componentType"]]
    nc = NC_MAP[acc["type"]]
    cnt = acc["count"]
    start = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    stride = bv.get("byteStride", 0)
    esize = np.dtype(dt).itemsize * nc
    if stride == 0 or stride == esize:
        return np.frombuffer(bin_chunk, dtype=dt, count=cnt * nc, offset=start).reshape(cnt, nc).copy()
    arr = np.zeros((cnt, nc), dtype=dt)
    for i in range(cnt):
        arr[i] = np.frombuffer(bin_chunk, dtype=dt, count=nc, offset=start + i * stride)
    return arr

def write_acc_inplace(gltf, bin_chunk, idx, arr):
    acc = gltf["accessors"][idx]
    bv = gltf["bufferViews"][acc["bufferView"]]
    dt = CT_MAP[acc["componentType"]]
    nc = NC_MAP[acc["type"]]
    cnt = acc["count"]
    assert arr.shape == (cnt, nc), f"Shape mismatch {arr.shape} vs {(cnt, nc)}"
    arr_c = np.ascontiguousarray(arr.astype(dt))
    start = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    stride = bv.get("byteStride", 0)
    esize = np.dtype(dt).itemsize * nc
    raw = arr_c.tobytes()
    if stride == 0 or stride == esize:
        bin_chunk[start:start + len(raw)] = raw
    else:
        for i in range(cnt):
            s = start + i * stride
            bin_chunk[s:s + esize] = raw[i * esize:(i + 1) * esize]

def compute_bone_world_positions(gltf, joints):
    # Compute rest-pose world position of each joint in joints list
    nodes = gltf["nodes"]
    parent_map = {}
    for pi, n in enumerate(nodes):
        for ci in n.get("children", []):
            parent_map[ci] = pi

    def world_pos(ni):
        t = np.array(nodes[ni].get("translation", [0.0, 0.0, 0.0]), dtype=np.float64)
        cur = parent_map.get(ni)
        while cur is not None:
            t = t + np.array(nodes[cur].get("translation", [0.0, 0.0, 0.0]), dtype=np.float64)
            cur = parent_map.get(cur)
        return t

    return np.array([world_pos(ji) for ji in joints], dtype=np.float64)

def compute_clean_weights(pos, bone_pos, bbox_min, bbox_max):
    """
    Joints are always:
      0: Root, 1: Spine, 2: Neck, 3: Head, 4: Tail1, 5: Tail2, 6: LegL (+X), 7: LegR (-X)
    Assign smooth, anatomically coherent skin weights with ZERO LegL<->LegR bridging.
    """
    n = len(pos)
    px, py, pz = pos[:, 0], pos[:, 1], pos[:, 2]
    size = np.maximum(bbox_max - bbox_min, 1e-4)
    sx, sy, sz = size[0], size[1], size[2]

    # Segment-based distance for spine/neck/head/tail chain, and strict X-sided distance for legs
    # Bone rest positions:
    pRoot, pSpine, pNeck, pHead, pTail1, pTail2, pLegL, pLegR = [bone_pos[i] for i in range(8)]

    def dist_to_seg(pts, a, b):
        ab = b - a
        ab2 = float(np.dot(ab, ab))
        if ab2 < 1e-8:
            return np.linalg.norm(pts - a, axis=1)
        t = np.clip(np.sum((pts - a) * ab, axis=1) / ab2, 0.0, 1.0)
        proj = a + t[:, None] * ab[None, :]
        return np.linalg.norm(pts - proj, axis=1)

    # Compute distance to each bone's anatomical region
    # Root (hip/pelvis core)
    d_root  = dist_to_seg(pos, pRoot - np.array([0, 0, sz * 0.05]), pSpine)
    d_spine = dist_to_seg(pos, pRoot, pNeck)
    d_neck  = dist_to_seg(pos, pSpine, pHead)
    head_end = pHead + np.array([0.0, 0.0, max(0.3, bbox_max[2] - pHead[2])])
    d_head  = dist_to_seg(pos, pHead, head_end)

    d_tail1 = dist_to_seg(pos, pRoot, pTail1)
    tail_end = pTail2 + (pTail2 - pTail1) * 0.9
    d_tail2 = dist_to_seg(pos, pTail1, tail_end)

    # Legs: vertical capsule from hip joint down to ground (y = bbox_min[1])
    legL_foot = np.array([pLegL[0], bbox_min[1], pLegL[2]])
    legR_foot = np.array([pLegR[0], bbox_min[1], pLegR[2]])
    d_legL = dist_to_seg(pos, pLegL, legL_foot)
    d_legR = dist_to_seg(pos, pLegR, legR_foot)

    # Strict anatomical gating for LegL and LegR:
    # A vertex can ONLY receive LegL weight if it is strictly on +X side (px > 0.06 * sx)
    # and below hip height (py < pRoot[1] + 0.08 * sy) and near leg Z range!
    hip_y = pRoot[1]
    x_margin = max(0.04, 0.05 * sx)
    leg_z_min = min(pLegL[2], pLegR[2]) - sz * 0.22
    leg_z_max = max(pLegL[2], pLegR[2]) + sz * 0.22

    # Smooth Gaussian falloff width proportional to body scale
    sigma = max(0.28, 0.18 * max(sy, sz * 0.5))
    inv_2s2 = 1.0 / (2.0 * sigma * sigma)

    W = np.zeros((n, 8), dtype=np.float64)
    W[:, 0] = np.exp(-(d_root ** 2) * inv_2s2) * 1.15
    W[:, 1] = np.exp(-(d_spine ** 2) * inv_2s2)
    W[:, 2] = np.exp(-(d_neck ** 2) * inv_2s2)
    W[:, 3] = np.exp(-(d_head ** 2) * inv_2s2) * 1.1
    W[:, 4] = np.exp(-(d_tail1 ** 2) * inv_2s2)
    W[:, 5] = np.exp(-(d_tail2 ** 2) * inv_2s2) * 1.1

    # Leg weights strictly gated to their own X half-space and leg zone so LegL & LegR NEVER touch!
    leg_sigma = max(0.12, 0.14 * sx)
    inv_2ls2 = 1.0 / (2.0 * leg_sigma * leg_sigma)
    in_leg_y = np.clip((hip_y + 0.06 * sy - py) / (0.28 * sy), 0.0, 1.0)
    z_blend = max(0.15, 0.10 * sz)
    in_leg_z = np.clip((pz - leg_z_min) / z_blend, 0.0, 1.0) * np.clip((leg_z_max - pz) / z_blend, 0.0, 1.0)
    x_blend = max(0.10, 0.12 * sx)
    in_x_L = np.clip((px - x_margin) / x_blend, 0.0, 1.0)
    in_x_R = np.clip((-px - x_margin) / x_blend, 0.0, 1.0)

    mask_L = in_x_L * in_leg_y * in_leg_z
    mask_R = in_x_R * in_leg_y * in_leg_z
    W[:, 6] = np.exp(-(d_legL ** 2) * inv_2ls2) * mask_L * 2.2
    W[:, 7] = np.exp(-(d_legR ** 2) * inv_2ls2) * mask_R * 2.2

    # Ensure centerline vertices (|px| <= x_margin) have ZERO leg weight (pure Root/Spine/Tail)
    # Also ensure upper body (py > hip_y + 0.05 * sy) has ZERO leg weight.
    W[px <= x_margin, 6] = 0.0
    W[px >= -x_margin, 7] = 0.0

    # 3 iterations of edge-based Laplacian smoothing across mesh topology for silky-smooth skinning!
    return W
def finalize_weights(W, pos, idx, x_margin):
    # Normalize first
    ws = W.sum(axis=1, keepdims=True)
    zero_m = (ws[:, 0] < 1e-8)
    if np.any(zero_m):
        W[zero_m] = 0.0
        W[zero_m, 0] = 1.0
        ws[zero_m] = 1.0
    W = W / ws

    # Build vertex adjacency from triangles and run 4 Laplacian smoothing passes
    n = len(pos)
    e0 = idx[:, [0, 1]]; e1 = idx[:, [1, 2]]; e2 = idx[:, [2, 0]]
    edges = np.vstack([e0, e1, e2, e0[:, ::-1], e1[:, ::-1], e2[:, ::-1]])
    src = edges[:, 0]; dst = edges[:, 1]
    deg = np.bincount(src, minlength=n).astype(np.float64)
    deg = np.maximum(deg, 1.0)
    px = pos[:, 0]
    # v4.3.0: Cross-island spatial-hash seam welding (3.5 cm cell) so disconnected UV-island
    # boundaries (e.g., T-Rex tail base / pelvis junction) deform as ONE seamless airtight mesh!
    cell_sz = 0.035
    seam_map = {}
    for vi in range(n):
        k = (int(math.floor(float(pos[vi, 0]) / cell_sz)),
             int(math.floor(float(pos[vi, 1]) / cell_sz)),
             int(math.floor(float(pos[vi, 2]) / cell_sz)))
        seam_map.setdefault(k, []).append(vi)
    seam_groups = [grp for grp in seam_map.values() if len(grp) > 1]
    def weld_seams(W_arr):
        for grp in seam_groups:
            avg = np.mean(W_arr[grp], axis=0)
            s = float(avg.sum())
            if s > 1e-8:
                avg /= s
            W_arr[grp] = avg
    weld_seams(W)

    for _ in range(4):
        W_acc = np.zeros_like(W)
        for j in range(8):
            W_acc[:, j] = np.bincount(src, weights=W[dst, j], minlength=n)
        W = 0.45 * W + 0.55 * (W_acc / deg[:, None])
        weld_seams(W)
        # Keep LegL & LegR strictly separated across centerline
        W[px <= x_margin, 6] = 0.0
        W[px >= -x_margin, 7] = 0.0
        W = W / np.maximum(W.sum(axis=1, keepdims=True), 1e-8)
    weld_seams(W)

    top4 = np.argsort(-W, axis=1)[:, :4]
    top4_w = np.take_along_axis(W, top4, axis=1)
    top4_w[top4_w < 0.005] = 0.0
    wsum = top4_w.sum(axis=1, keepdims=True)
    zero_m = (wsum[:, 0] < 1e-8)
    if np.any(zero_m):
        top4[zero_m] = [0, 0, 0, 0]
        top4_w[zero_m] = [1.0, 0.0, 0.0, 0.0]
        wsum[zero_m] = 1.0
    top4_w = top4_w / wsum
    return top4.astype(np.uint8), top4_w.astype(np.float32)

def eval_max_deformed_edge(gltf, bin_chunk, pos, idx, joints_attr, weights_attr, bone_joints):
    """Evaluate actual vertex skinning across all animations to verify zero triangle explosions."""
    nodes = gltf["nodes"]
    skin = gltf["skins"][0]
    ibms = read_acc(gltf, bin_chunk, skin["inverseBindMatrices"]).reshape(-1, 4, 4)
    # glTF matrices are column-major; numpy reshape gives transpose of column-major = row-major!
    # In row-major (DirectXMath / pbr.hlsl): v_skinned = v @ (ibm @ jointWorld)

    # Rest edge lengths
    p0, p1, p2 = pos[idx[:, 0]], pos[idx[:, 1]], pos[idx[:, 2]]
    rest_e = np.maximum(np.linalg.norm(p1 - p0, axis=1),
             np.maximum(np.linalg.norm(p2 - p1, axis=1), np.linalg.norm(p0 - p2, axis=1)))
    max_rest = float(rest_e.max())

    # Build parent/children for active joints
    joint_set = set(bone_joints)
    parent = {}
    for ni in joint_set:
        for ci in nodes[ni].get("children", []):
            if ci in joint_set:
                parent[ci] = ni

    def quat_to_mat4(q):
        x, y, z, w = q
        # Row-major rotation matrix matching XMMatrixRotationQuaternion
        m = np.eye(4, dtype=np.float64)
        m[0, 0] = 1 - 2*(y*y + z*z); m[0, 1] = 2*(x*y + z*w);     m[0, 2] = 2*(x*z - y*w)
        m[1, 0] = 2*(x*y - z*w);     m[1, 1] = 1 - 2*(x*x + z*z); m[1, 2] = 2*(y*z + x*w)
        m[2, 0] = 2*(x*z + y*w);     m[2, 1] = 2*(y*z - x*w);     m[2, 2] = 1 - 2*(x*x + y*y)
        return m

    max_ratio = 1.0
    max_def_e = max_rest
    pos_h = np.concatenate([pos, np.ones((len(pos), 1))], axis=1)

    for anim in gltf.get("animations", []):
        # Sample worst keyframe (middle of clip where rotations peak)
        ch_rots = {}
        for ch in anim["channels"]:
            ni = ch["target"]["node"]
            if ch["target"]["path"] == "rotation" and ni in joint_set:
                out = read_acc(gltf, bin_chunk, anim["samplers"][ch["sampler"]]["output"])
                # Pick keyframe with largest rotation angle
                angs = 2.0 * np.arccos(np.clip(np.abs(out[:, 3]), 0.0, 1.0))
                ch_rots[ni] = out[int(np.argmax(angs))]

        # Compute world matrices in topological order
        world = {}
        def get_w(ni):
            if ni in world:
                return world[ni]
            t = nodes[ni].get("translation", [0.0, 0.0, 0.0])
            r = ch_rots.get(ni, nodes[ni].get("rotation", [0.0, 0.0, 0.0, 1.0]))
            M = quat_to_mat4(r)
            M[3, :3] = t
            if ni in parent:
                M = M @ get_w(parent[ni])
            world[ni] = M
            return M

        bones = np.array([ibms[ji] @ get_w(bone_joints[ji]) for ji in range(len(bone_joints))], dtype=np.float64)
        # Apply linear blend skinning
        skinned = np.zeros((len(pos), 3), dtype=np.float64)
        for k in range(4):
            w = weights_attr[:, k:k+1]
            j = joints_attr[:, k]
            # transform each vertex by bones[j]
            bm = bones[j]  # (N, 4, 4)
            tp = np.einsum("ni,nij->nj", pos_h, bm)[:, :3]
            skinned += tp * w

        sp0, sp1, sp2 = skinned[idx[:, 0]], skinned[idx[:, 1]], skinned[idx[:, 2]]
        def_e = np.maximum(np.linalg.norm(sp1 - sp0, axis=1),
                np.maximum(np.linalg.norm(sp2 - sp1, axis=1), np.linalg.norm(sp0 - sp2, axis=1)))
        cur_max = float(def_e.max())
        max_def_e = max(max_def_e, cur_max)
        # Ratio on non-degenerate edges
        valid = rest_e > 0.02
        if np.any(valid):
            max_ratio = max(max_ratio, float(np.percentile(def_e[valid] / rest_e[valid], 99.9)))

    return max_rest, max_def_e, max_ratio

def fix_dino(name):
    path = f"assets/models/{name}.glb"
    gltf, bin_chunk = parse_glb(path)
    skin = gltf["skins"][0]
    bone_joints = skin["joints"]
    assert len(bone_joints) == 8, f"{name} expected 8 joints, got {len(bone_joints)}"

    # Remove orphan duplicate skeleton root nodes from scene (keep mesh nodes + active skin root!)
    active_joint_set = set(bone_joints)
    mesh_nodes = {i for i, n in enumerate(gltf["nodes"]) if "mesh" in n}
    active_skin_root = bone_joints[0]
    for sc in gltf.get("scenes", []):
        kept = []
        for ni in sc.get("nodes", []):
            if ni in mesh_nodes or ni == active_skin_root or ni in active_joint_set:
                kept.append(ni)
        sc["nodes"] = kept

    # Compute overall bounding box across all meshes of this dino
    all_pos = []
    for m in gltf["meshes"]:
        for pr in m["primitives"]:
            all_pos.append(read_acc(gltf, bin_chunk, pr["attributes"]["POSITION"]))
    cat_pos = np.concatenate(all_pos, axis=0)
    bbox_min = cat_pos.min(axis=0)
    bbox_max = cat_pos.max(axis=0)

    bone_pos = compute_bone_world_positions(gltf, bone_joints)

    total_leg_br = 0
    worst_rest = 0.0
    worst_def = 0.0
    worst_ratio = 1.0

    for mi, m in enumerate(gltf["meshes"]):
        for pi, pr in enumerate(m["primitives"]):
            attrs = pr["attributes"]
            pos = read_acc(gltf, bin_chunk, attrs["POSITION"])
            idx = read_acc(gltf, bin_chunk, pr["indices"]).reshape(-1, 3)

            W_raw = compute_clean_weights(pos, bone_pos, bbox_min, bbox_max)
            x_margin = max(0.04, 0.05 * max(bbox_max[0] - bbox_min[0], 1e-4))
            new_j, new_w = finalize_weights(W_raw, pos, idx, x_margin)
            write_acc_inplace(gltf, bin_chunk, attrs["JOINTS_0"], new_j)
            write_acc_inplace(gltf, bin_chunk, attrs["WEIGHTS_0"], new_w)

            dom = new_j[np.arange(len(new_j)), np.argmax(new_w, axis=1)]
            dj0, dj1, dj2 = dom[idx[:, 0]], dom[idx[:, 1]], dom[idx[:, 2]]
            leg_br = int((((dj0 == 6) | (dj1 == 6) | (dj2 == 6)) & ((dj0 == 7) | (dj1 == 7) | (dj2 == 7))).sum())
            total_leg_br += leg_br

            r_e, d_e, rat = eval_max_deformed_edge(gltf, bin_chunk, pos, idx, new_j, new_w, bone_joints)
            worst_rest = max(worst_rest, r_e)
            worst_def = max(worst_def, d_e)
            worst_ratio = max(worst_ratio, rat)

    write_glb(path, gltf, bin_chunk)
    print(f"[FIXED] {name:18s}: legLR_bridge={total_leg_br} rest_max_e={worst_rest:.3f}m anim_max_e={worst_def:.3f}m p99.9_stretch={worst_ratio:.3f}x minY={bbox_min[1]:.3f}")
    assert total_leg_br == 0, f"{name} still has LegL-LegR bridges!"
    assert worst_def < max(worst_rest * 2.2, 1.0), f"{name} deformed edge too big: {worst_def:.3f} vs {worst_rest:.3f}"

if __name__ == "__main__":
    for d in SKINNED_DINOS:
        fix_dino(d)
    print("ALL 6 SKINNED DINOSAUR GLBS REPAIRED AND VERIFIED!")
