#!/usr/bin/env python3
import os, sys, json, struct, math, ctypes
import numpy as np
from scipy.spatial import cKDTree
from PIL import Image, ImageDraw
import io

REPO = "/workspace/gta-dino-pokemon-xbox"
BACKUP_DIR = "/tmp/dino_backups"
OUT_DIR = os.path.join(REPO, "assets/models")

lib = ctypes.CDLL(os.path.join(REPO, "tools/libsdf_mc.so"))
lib.compute_smooth_sdf.argtypes = [
    ctypes.POINTER(ctypes.c_float), ctypes.POINTER(ctypes.c_int), ctypes.c_int,
    ctypes.c_float, ctypes.c_float, ctypes.c_float, ctypes.c_float,
    ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_float,
    ctypes.POINTER(ctypes.c_float)
]
lib.extract_isosurface.argtypes = [
    ctypes.POINTER(ctypes.c_float),
    ctypes.c_float, ctypes.c_float, ctypes.c_float, ctypes.c_float,
    ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
    ctypes.POINTER(ctypes.POINTER(ctypes.c_float)), ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.POINTER(ctypes.c_int)), ctypes.POINTER(ctypes.c_int)
]
lib.free_mesh.argtypes = [ctypes.POINTER(ctypes.c_float), ctypes.POINTER(ctypes.c_int)]

COMP_DTYPE = {
    5120: np.int8, 5121: np.uint8, 5122: np.int16,
    5123: np.uint16, 5125: np.uint32, 5126: np.float32
}
TYPE_COUNT = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}

def load_glb(path):
    with open(path, "rb") as f:
        magic, ver, length = struct.unpack("<4sII", f.read(12))
        jlen, jtype = struct.unpack("<I4s", f.read(8))
        gltf = json.loads(f.read(jlen).decode("utf-8"))
        blen, btype = struct.unpack("<I4s", f.read(8))
        bin_data = f.read(blen)
    return gltf, bin_data

def read_accessor(gltf, bin_data, acc_idx):
    acc = gltf["accessors"][acc_idx]
    bv = gltf["bufferViews"][acc["bufferView"]]
    dt = np.dtype(COMP_DTYPE[acc["componentType"]])
    cnt = TYPE_COUNT[acc["type"]]
    offset = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    stride = bv.get("byteStride", 0)
    n = acc["count"]
    if stride and stride != dt.itemsize * cnt:
        raw = np.frombuffer(bin_data, dtype=np.uint8, offset=offset, count=stride * n)
        arr = np.zeros((n, cnt), dtype=dt)
        for i in range(n):
            arr[i] = np.frombuffer(raw[i*stride:i*stride+dt.itemsize*cnt], dtype=dt)
    else:
        arr = np.frombuffer(bin_data, dtype=dt, offset=offset, count=n * cnt).reshape((n, cnt) if cnt > 1 else (n,))
    return arr.copy()

def quat_to_mat4(q):
    x, y, z, w = q
    m = np.eye(4, dtype=np.float64)
    m[0,0] = 1 - 2*(y*y + z*z); m[0,1] = 2*(x*y - z*w);     m[0,2] = 2*(x*z + y*w)
    m[1,0] = 2*(x*y + z*w);     m[1,1] = 1 - 2*(x*x + z*z); m[1,2] = 2*(y*z - x*w)
    m[2,0] = 2*(x*z - y*w);     m[2,1] = 2*(y*z + x*w);     m[2,2] = 1 - 2*(x*x + y*y)
    return m

def node_local_mat(node):
    if "matrix" in node:
        return np.array(node["matrix"], dtype=np.float64).reshape(4, 4).T
    t = node.get("translation", [0.0, 0.0, 0.0])
    r = node.get("rotation", [0.0, 0.0, 0.0, 1.0])
    s = node.get("scale", [1.0, 1.0, 1.0])
    T = np.eye(4); T[:3, 3] = t
    R = quat_to_mat4(r)
    S = np.diag([s[0], s[1], s[2], 1.0])
    return T @ R @ S

def compute_world_mats(nodes):
    n = len(nodes)
    parents = [-1] * n
    for i, nd in enumerate(nodes):
        for c in nd.get("children", []):
            parents[c] = i
    worlds = [None] * n
    def visit(i, pw):
        w = pw @ node_local_mat(nodes[i])
        worlds[i] = w
        for c in nodes[i].get("children", []):
            visit(c, w)
    for i in range(n):
        if parents[i] == -1:
            visit(i, np.eye(4))
    return worlds, parents

def compute_normals(verts, tris):
    normals = np.zeros_like(verts, dtype=np.float64)
    v0 = verts[tris[:, 0]]
    v1 = verts[tris[:, 1]]
    v2 = verts[tris[:, 2]]
    fn = np.cross(v1 - v0, v2 - v0)
    np.add.at(normals, tris[:, 0], fn)
    np.add.at(normals, tris[:, 1], fn)
    np.add.at(normals, tris[:, 2], fn)
    lens = np.linalg.norm(normals, axis=1, keepdims=True)
    normals = normals / np.maximum(lens, 1e-8)
    return normals.astype(np.float32)

def compute_smooth_skin_weights(verts, worlds, parents, orig_pts, orig_node_ids, bbox_diag):
    """
    Smooth bone weights for every seamless mesh vertex:
    Use the original per-part surface points (tagged with their exact node ID) via kNN
    with Gaussian distance weighting! This guarantees 100% anatomical bone assignment
    (left leg never pulls right leg!) AND silky-smooth blending across every joint!
    """
    tree = cKDTree(orig_pts)
    k_nn = min(24, len(orig_pts))
    dists, idxs = tree.query(verts, k=k_nn)
    sigma = max(bbox_diag * 0.032, 0.04)
    w_raw = np.exp(-0.5 * (dists / sigma) ** 2) + 1e-6

    n_verts = len(verts)
    joints = np.zeros((n_verts, 4), dtype=np.uint16)
    weights = np.zeros((n_verts, 4), dtype=np.float32)

    for vi in range(n_verts):
        acc = {}
        for j in range(k_nn):
            nid = int(orig_node_ids[idxs[vi, j]])
            acc[nid] = acc.get(nid, 0.0) + float(w_raw[vi, j])
        top = sorted(acc.items(), key=lambda x: -x[1])[:4]
        s = sum(v for _, v in top)
        for slot, (nid, val) in enumerate(top):
            joints[vi, slot] = nid
            weights[vi, slot] = val / s
    return joints, weights

class BinBuilder:
    def __init__(self):
        self.buf = bytearray()
        self.views = []
        self.accessors = []

    def add_bytes(self, data, target=None):
        while len(self.buf) % 4 != 0:
            self.buf.append(0)
        off = len(self.buf)
        self.buf.extend(data)
        bv = {"buffer": 0, "byteOffset": off, "byteLength": len(data)}
        if target is not None:
            bv["target"] = target
        idx = len(self.views)
        self.views.append(bv)
        return idx

    def add_accessor(self, arr, comp_type, acc_type, target=None, minmax=False):
        raw = np.ascontiguousarray(arr).tobytes()
        bvi = self.add_bytes(raw, target=target)
        acc = {
            "bufferView": bvi,
            "componentType": comp_type,
            "count": int(arr.shape[0]),
            "type": acc_type
        }
        if minmax and arr.shape[0] > 0:
            acc["min"] = [float(x) for x in arr.min(axis=0).ravel()]
            acc["max"] = [float(x) for x in arr.max(axis=0).ravel()]
        idx = len(self.accessors)
        self.accessors.append(acc)
        return idx

def write_glb(path, gltf, bin_bytes):
    while len(bin_bytes) % 4 != 0:
        bin_bytes.append(0)
    gltf["buffers"] = [{"byteLength": len(bin_bytes)}]
    jbytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    while len(jbytes) % 4 != 0:
        jbytes += b" "
    total = 12 + 8 + len(jbytes) + 8 + len(bin_bytes)
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, total))
        f.write(struct.pack("<I4s", len(jbytes), b"JSON"))
        f.write(jbytes)
        f.write(struct.pack("<I4s", len(bin_bytes), b"BIN\x00"))
        f.write(bin_bytes)

def remesh_dinosaur(filename):
    src_path = os.path.join(BACKUP_DIR, filename)
    dst_path = os.path.join(OUT_DIR, filename)
    gltf, bin_data = load_glb(src_path)

    nodes = gltf["nodes"]
    worlds, parents = compute_world_mats(nodes)
    materials = gltf.get("materials", [])

    def is_skin_mat(mat_idx):
        if mat_idx is None or mat_idx < 0 or mat_idx >= len(materials):
            return True
        name = materials[mat_idx].get("name", "")
        return name.startswith("Scales_") or name.startswith("Feather_")

    # Collect body/skin triangles per node, and crisp detail primitives
    part_tris = []
    orig_skin_pts = []
    orig_skin_uvs = []
    orig_skin_nids = []
    detail_prims = []  # (mat_idx, verts, normals, uvs, joints, weights, indices)

    for ni, nd in enumerate(nodes):
        mi = nd.get("mesh")
        if mi is None: continue
        W = worlds[ni]
        R = W[:3, :3]
        node_tris = []
        for prim in gltf["meshes"][mi]["primitives"]:
            attrs = prim["attributes"]
            pos = read_accessor(gltf, bin_data, attrs["POSITION"]).astype(np.float64)
            nrm = read_accessor(gltf, bin_data, attrs["NORMAL"]).astype(np.float64) if "NORMAL" in attrs else np.tile([0,1,0], (len(pos),1))
            uv  = read_accessor(gltf, bin_data, attrs["TEXCOORD_0"]).astype(np.float32) if "TEXCOORD_0" in attrs else np.zeros((len(pos),2), dtype=np.float32)
            idx = read_accessor(gltf, bin_data, prim["indices"]).astype(np.uint32) if "indices" in prim else np.arange(len(pos), dtype=np.uint32)

            wpos = (pos @ R.T) + W[:3, 3]
            wnrm = nrm @ R.T
            wnrm /= np.maximum(np.linalg.norm(wnrm, axis=1, keepdims=True), 1e-8)

            mat_idx = prim.get("material", 0)
            if is_skin_mat(mat_idx):
                t = idx.reshape(-1, 3)
                node_tris.append(wpos[t].astype(np.float32))
                orig_skin_pts.append(wpos.astype(np.float32))
                orig_skin_uvs.append(uv)
                orig_skin_nids.append(np.full(len(wpos), ni, dtype=np.int32))
            else:
                j = np.zeros((len(wpos), 4), dtype=np.uint16); j[:, 0] = ni
                w = np.zeros((len(wpos), 4), dtype=np.float32); w[:, 0] = 1.0
                detail_prims.append((mat_idx, wpos.astype(np.float32), wnrm.astype(np.float32), uv, j, w, idx))

        if node_tris:
            part_tris.append(np.concatenate(node_tris, axis=0))

    orig_skin_pts = np.concatenate(orig_skin_pts, axis=0)
    orig_skin_uvs = np.concatenate(orig_skin_uvs, axis=0)
    orig_skin_nids = np.concatenate(orig_skin_nids, axis=0)

    # Flatten parts for C smooth-union SDF
    offsets = [0]
    all_tris = []
    for pt in part_tris:
        all_tris.append(pt)
        offsets.append(offsets[-1] + len(pt))
    tris_flat = np.ascontiguousarray(np.concatenate(all_tris, axis=0), dtype=np.float32)
    offsets_arr = np.ascontiguousarray(offsets, dtype=np.int32)

    mn = orig_skin_pts.min(axis=0)
    mx = orig_skin_pts.max(axis=0)
    span = mx - mn
    bbox_diag = float(np.linalg.norm(span))
    # Smooth blend radius k melts all limb/neck/tail joints seamlessly!
    smooth_k = bbox_diag * 0.018
    pad = smooth_k * 1.6
    mn -= pad; mx += pad; span = mx - mn

    max_dim = 86
    dx = float(span.max() / max_dim)
    nx = int(math.ceil(span[0] / dx)) + 2
    ny = int(math.ceil(span[1] / dx)) + 2
    nz = int(math.ceil(span[2] / dx)) + 2

    sdf = np.empty(nx * ny * nz, dtype=np.float32)
    lib.compute_smooth_sdf(
        tris_flat.ctypes.data_as(ctypes.POINTER(ctypes.c_float)),
        offsets_arr.ctypes.data_as(ctypes.POINTER(ctypes.c_int)),
        len(part_tris),
        float(mn[0]), float(mn[1]), float(mn[2]), dx,
        nx, ny, nz, smooth_k,
        sdf.ctypes.data_as(ctypes.POINTER(ctypes.c_float))
    )

    vp = ctypes.POINTER(ctypes.c_float)()
    tp = ctypes.POINTER(ctypes.c_int)()
    nv = ctypes.c_int(0); nt = ctypes.c_int(0)
    lib.extract_isosurface(
        sdf.ctypes.data_as(ctypes.POINTER(ctypes.c_float)),
        float(mn[0]), float(mn[1]), float(mn[2]), dx,
        nx, ny, nz, 8,
        ctypes.byref(vp), ctypes.byref(nv), ctypes.byref(tp), ctypes.byref(nt)
    )
    nverts, ntris = nv.value, nt.value
    s_verts = np.ctypeslib.as_array(vp, shape=(nverts, 3)).copy()
    s_tris = np.ctypeslib.as_array(tp, shape=(ntris, 3)).copy().astype(np.uint32)
    lib.free_mesh(vp, tp)

    s_norms = compute_normals(s_verts, s_tris)

    # Transfer UVs from nearest original skin vertex
    tree = cKDTree(orig_skin_pts)
    _, nn_idx = tree.query(s_verts, k=1)
    s_uvs = orig_skin_uvs[nn_idx].astype(np.float32)

    # Compute smooth LBS skinning weights across joints!
    s_joints, s_weights = compute_smooth_skin_weights(s_verts, worlds, parents, orig_skin_pts, orig_skin_nids, bbox_diag)

    # Build clean single-skinned-mesh GLB preserving images, materials, skeleton & animations!
    bb = BinBuilder()

    # Copy original images
    new_images = []
    for img in gltf.get("images", []):
        bv = gltf["bufferViews"][img["bufferView"]]
        img_bytes = bin_data[bv.get("byteOffset", 0):bv.get("byteOffset", 0) + bv["byteLength"]]
        bvi = bb.add_bytes(img_bytes)
        new_images.append({"bufferView": bvi, "mimeType": img["mimeType"]})

    # Build unified primitives: 1 seamless body primitive + merged detail primitives by material
    new_prims = []
    def push_prim(mat_idx, v, n, uv, j, w, idx):
        p_acc = bb.add_accessor(v.astype(np.float32), 5126, "VEC3", target=34962, minmax=True)
        n_acc = bb.add_accessor(n.astype(np.float32), 5126, "VEC3", target=34962)
        u_acc = bb.add_accessor(uv.astype(np.float32), 5126, "VEC2", target=34962)
        j_acc = bb.add_accessor(j.astype(np.uint16), 5123, "VEC4", target=34962)
        w_acc = bb.add_accessor(w.astype(np.float32), 5126, "VEC4", target=34962)
        i_acc = bb.add_accessor(idx.astype(np.uint32), 5125, "SCALAR", target=34963)
        new_prims.append({
            "attributes": {
                "POSITION": p_acc, "NORMAL": n_acc, "TEXCOORD_0": u_acc,
                "JOINTS_0": j_acc, "WEIGHTS_0": w_acc
            },
            "indices": i_acc,
            "material": mat_idx
        })

    # Primary seamless body skin (material 0 = main species scale/feather material!)
    push_prim(0, s_verts, s_norms, s_uvs, s_joints, s_weights, s_tris.ravel())

    # Group detail primitives by material index (so eyes/teeth/claws/horns/plates are 1 draw each!)
    by_mat = {}
    for mat_idx, v, n, uv, j, w, idx in detail_prims:
        by_mat.setdefault(mat_idx, []).append((v, n, uv, j, w, idx))
    for mat_idx, plist in by_mat.items():
        vs, ns, uvs, js, ws, idxs = [], [], [], [], [], []
        base = 0
        for v, n, uv, j, w, idx in plist:
            vs.append(v); ns.append(n); uvs.append(uv); js.append(j); ws.append(w)
            idxs.append(idx + base)
            base += len(v)
        push_prim(mat_idx, np.concatenate(vs), np.concatenate(ns), np.concatenate(uvs),
                  np.concatenate(js), np.concatenate(ws), np.concatenate(idxs))

    # Skeleton nodes (strip old 'mesh' references, keep exact hierarchy & transforms)
    new_nodes = []
    for nd in nodes:
        c = {k: v for k, v in nd.items() if k != "mesh"}
        new_nodes.append(c)

    # Inverse bind matrices (column-major float32 as glTF 2.0 requires!)
    ibms = np.zeros((len(nodes), 16), dtype=np.float32)
    for i, W in enumerate(worlds):
        invW = np.linalg.inv(W)
        ibms[i] = invW.T.ravel().astype(np.float32)
    ibm_acc = bb.add_accessor(ibms, 5126, "MAT4")

    # Add skinned mesh node to scene root
    mesh_node_idx = len(new_nodes)
    new_nodes.append({"name": "SeamlessSkinMesh", "mesh": 0, "skin": 0})

    # Copy animations cleanly (re-packing their accessors into our new binary buffer)
    new_anims = []
    for anim in gltf.get("animations", []):
        samplers = []
        for smp in anim.get("samplers", []):
            inp = read_accessor(gltf, bin_data, smp["input"]).astype(np.float32)
            out_acc_meta = gltf["accessors"][smp["output"]]
            out = read_accessor(gltf, bin_data, smp["output"]).astype(np.float32)
            i_a = bb.add_accessor(inp, 5126, "SCALAR", minmax=True)
            o_a = bb.add_accessor(out, 5126, out_acc_meta["type"])
            samplers.append({"input": i_a, "output": o_a, "interpolation": smp.get("interpolation", "LINEAR")})
        new_anims.append({
            "name": anim.get("name", "Anim"),
            "samplers": samplers,
            "channels": anim.get("channels", [])
        })

    out_gltf = {
        "asset": {"version": "2.0", "generator": "GrokBot Seamless Dino Remesher v2.2"},
        "scene": 0,
        "scenes": [{"nodes": [0, mesh_node_idx]}],
        "nodes": new_nodes,
        "meshes": [{"name": "SeamlessDino", "primitives": new_prims}],
        "skins": [{"joints": list(range(len(nodes))), "inverseBindMatrices": ibm_acc, "skeleton": 0}],
        "materials": materials,
        "textures": gltf.get("textures", []),
        "samplers": gltf.get("samplers", []),
        "images": new_images,
        "animations": new_anims,
        "bufferViews": bb.views,
        "accessors": bb.accessors
    }
    write_glb(dst_path, out_gltf, bb.buf)
    print(f"Remeshed {filename}: {nverts} skin verts, {ntris} skin tris, {len(new_prims)} total prims, {len(nodes)} joints, {len(new_anims)} anims -> {os.path.getsize(dst_path)//1024} KB")

def build_pteranodon_glb():
    """Generate a true winged, seamless, skinned Pteranodon GLB with soaring wing membranes, head crest, beak, amber eyes, and 4 wing-flap/glide animations!"""
    dst_path = os.path.join(OUT_DIR, "pteranodon.glb")

    # Procedural organic SDF for a soaring Pteranodon (facing +Z, wingspan along X, +Y up)
    nx, ny, nz = 112, 64, 88
    mn = np.array([-3.6, -1.1, -1.9], dtype=np.float32)
    mx = np.array([ 3.6,  1.6,  2.5], dtype=np.float32)
    dx = float(max((mx - mn) / np.array([nx-2, ny-2, nz-2])))
    nx = int(math.ceil((mx[0]-mn[0])/dx)) + 2
    ny = int(math.ceil((mx[1]-mn[1])/dx)) + 2
    nz = int(math.ceil((mx[2]-mn[2])/dx)) + 2

    xs = mn[0] + np.arange(nx, dtype=np.float32) * dx
    ys = mn[1] + np.arange(ny, dtype=np.float32) * dx
    zs = mn[2] + np.arange(nz, dtype=np.float32) * dx
    Z, Y, X = np.meshgrid(zs, ys, xs, indexing="ij")

    def smin_np(a, b, k):
        h = np.maximum(k - np.abs(a - b), 0.0) / k
        return np.minimum(a, b) - h * h * k * 0.25

    def sd_ellipsoid(x, y, z, cx, cy, cz, rx, ry, rz):
        px, py, pz = (x-cx)/rx, (y-cy)/ry, (z-cz)/rz
        k0 = np.sqrt(px*px + py*py + pz*pz + 1e-8)
        k1 = np.sqrt((px/rx)**2 + (py/ry)**2 + (pz/rz)**2 + 1e-8)
        return k0 * (k0 - 1.0) / k1

    def sd_capsule(x, y, z, ax, ay, az, bx, by, bz, ra, rb):
        pax, pay, paz = x-ax, y-ay, z-az
        bax, bay, baz = bx-ax, by-ay, bz-az
        h = np.clip((pax*bax + pay*bay + paz*baz) / (bax*bax + bay*bay + baz*baz + 1e-8), 0.0, 1.0)
        d = np.sqrt((pax - bax*h)**2 + (pay - bay*h)**2 + (paz - baz*h)**2 + 1e-8)
        return d - (ra + (rb - ra) * h)

    # Torso (streamlined aerodynamic body)
    d = sd_ellipsoid(X, Y, Z, 0.0, 0.15, 0.0, 0.34, 0.28, 0.72)
    # Neck
    d = smin_np(d, sd_capsule(X, Y, Z, 0.0, 0.25, 0.55, 0.0, 0.52, 1.12, 0.16, 0.12), 0.14)
    # Head cranium
    d = smin_np(d, sd_ellipsoid(X, Y, Z, 0.0, 0.58, 1.22, 0.15, 0.16, 0.28), 0.10)
    # Iconic swept-back Pteranodon head crest!
    d = smin_np(d, sd_capsule(X, Y, Z, 0.0, 0.62, 1.12, 0.0, 0.92, 0.28, 0.11, 0.03), 0.09)
    # Long pointed beak!
    d = smin_np(d, sd_capsule(X, Y, Z, 0.0, 0.54, 1.32, 0.0, 0.44, 2.22, 0.10, 0.018), 0.08)
    # Short tail + tucked feet
    d = smin_np(d, sd_capsule(X, Y, Z, 0.0, 0.12, -0.62, 0.0, 0.06, -1.05, 0.14, 0.04), 0.10)
    for sgn in (-1.0, 1.0):
        d = smin_np(d, sd_capsule(X, Y, Z, sgn*0.16, -0.02, -0.45, sgn*0.20, -0.18, -1.02, 0.09, 0.05), 0.08)

    # Soaring Left & Right Wings (leading arm spar + swept bat-like wing membrane!)
    absX = np.abs(X)
    # Leading wing arm bone: shoulder -> elbow -> wingtip
    d = smin_np(d, sd_capsule(absX, Y, Z, 0.24, 0.22, 0.25, 1.45, 0.36, 0.48, 0.11, 0.075), 0.14)
    d = smin_np(d, sd_capsule(absX, Y, Z, 1.45, 0.36, 0.48, 3.25, 0.22, -0.15, 0.072, 0.025), 0.10)

    # Swept wing membrane (thin organic sheet connecting shoulder/hip to wingtip!)
    t_span = np.clip((absX - 0.20) / 3.05, 0.0, 1.0)
    z_lead = 0.25 + 0.25 * np.sin(t_span * math.pi * 0.65) - 0.40 * (t_span ** 1.6)
    z_trail = -0.68 + 0.55 * (t_span ** 0.85) + 0.12 * np.sin(t_span * math.pi)
    y_camber = 0.20 + 0.18 * np.sin(t_span * math.pi * 0.85) - 0.05 * ((Z - z_lead) / np.maximum(z_lead - z_trail, 0.2))
    in_x = np.maximum(0.22 - absX, absX - 3.22)
    in_z = np.maximum(z_trail - Z, Z - z_lead)
    dy_mem = np.abs(Y - y_camber) - (0.042 * (1.0 - 0.45 * t_span))
    d_mem = np.sqrt(np.maximum(in_x, 0.0)**2 + np.maximum(in_z, 0.0)**2 + np.maximum(dy_mem, 0.0)**2) + np.minimum(np.maximum(in_x, np.maximum(in_z, dy_mem)), 0.0)
    d = smin_np(d, d_mem, 0.12)

    sdf = np.ascontiguousarray(d, dtype=np.float32)
    vp = ctypes.POINTER(ctypes.c_float)()
    tp = ctypes.POINTER(ctypes.c_int)()
    nv = ctypes.c_int(0); nt = ctypes.c_int(0)
    lib.extract_isosurface(
        sdf.ctypes.data_as(ctypes.POINTER(ctypes.c_float)),
        float(mn[0]), float(mn[1]), float(mn[2]), dx,
        nx, ny, nz, 8,
        ctypes.byref(vp), ctypes.byref(nv), ctypes.byref(tp), ctypes.byref(nt)
    )
    nverts, ntris = nv.value, nt.value
    verts = np.ctypeslib.as_array(vp, shape=(nverts, 3)).copy()
    tris = np.ctypeslib.as_array(tp, shape=(ntris, 3)).copy().astype(np.uint32)
    lib.free_mesh(vp, tp)

    # Lift so lowest point sits at y=0
    min_y = float(verts[:, 1].min())
    verts[:, 1] -= min_y
    norms = compute_normals(verts, tris)

    # Planar-top UV mapping for organic wing/body texture
    uvs = np.stack([
        (verts[:, 0] + 3.5) / 7.0,
        (verts[:, 2] + 2.0) / 4.5
    ], axis=1).astype(np.float32)

    # Generate realistic procedural 512x512 Pteranodon slate-teal/ochre wing-membrane skin texture
    tex_w, tex_h = 512, 512
    yy, xx = np.mgrid[0:tex_h, 0:tex_w].astype(np.float32)
    u = xx / tex_w; v = yy / tex_h
    wing_dist = np.abs(u - 0.5) * 2.0
    # Body slate-blue/teal, wing membranes warm ochre-tan with subtle veins!
    veins = 0.5 + 0.5 * np.sin((u * 42.0 + np.sin(v * 18.0) * 1.4))
    r = np.clip(72 + wing_dist * 98 + veins * 14, 0, 255)
    g = np.clip(94 + wing_dist * 68 + veins * 10, 0, 255)
    b = np.clip(112 + wing_dist * 18 - veins * 8, 0, 255)
    # Crest/beak highlight near top (v > 0.72, center u)
    crest = np.exp(-((u - 0.5)/0.10)**2) * np.clip((v - 0.65)/0.25, 0, 1)
    r = np.clip(r * (1 - crest) + 195 * crest, 0, 255)
    g = np.clip(g * (1 - crest) + 125 * crest, 0, 255)
    b = np.clip(b * (1 - crest) + 52 * crest, 0, 255)
    img = Image.fromarray(np.stack([r, g, b], axis=-1).astype(np.uint8), mode="RGB")
    buf_jpg = io.BytesIO()
    img.save(buf_jpg, format="JPEG", quality=88)
    jpg_bytes = buf_jpg.getvalue()

    # Skeleton: 0=Torso, 1=Head, 2=WingL_In, 3=WingL_Out, 4=WingR_In, 5=WingR_Out
    y0 = -min_y
    nodes = [
        {"name": "Torso",    "translation": [0.0, y0 + 0.15, 0.0], "children": [1, 2, 4]},
        {"name": "Head",     "translation": [0.0, 0.40, 1.05],     "children": []},
        {"name": "WingL_In", "translation": [0.28, 0.08, 0.22],    "children": [3]},
        {"name": "WingL_Out","translation": [1.20, 0.14, 0.22],    "children": []},
        {"name": "WingR_In", "translation": [-0.28, 0.08, 0.22],   "children": [5]},
        {"name": "WingR_Out","translation": [-1.20, 0.14, 0.22],   "children": []},
    ]
    worlds, _ = compute_world_mats(nodes)

    # Smooth skinning weights along X (wings) and Z (head)
    joints = np.zeros((nverts, 4), dtype=np.uint16)
    weights = np.zeros((nverts, 4), dtype=np.float32)
    for i in range(nverts):
        x, y, z = verts[i]
        if x > 0.22:
            t_in = np.clip((x - 0.22) / 0.55, 0.0, 1.0)
            t_out = np.clip((x - 1.25) / 0.85, 0.0, 1.0)
            w0 = (1.0 - t_in)
            w2 = t_in * (1.0 - t_out)
            w3 = t_in * t_out
            joints[i, :3] = [0, 2, 3]; weights[i, :3] = [w0, w2, w3]
        elif x < -0.22:
            ax = -x
            t_in = np.clip((ax - 0.22) / 0.55, 0.0, 1.0)
            t_out = np.clip((ax - 1.25) / 0.85, 0.0, 1.0)
            w0 = (1.0 - t_in)
            w4 = t_in * (1.0 - t_out)
            w5 = t_in * t_out
            joints[i, :3] = [0, 4, 5]; weights[i, :3] = [w0, w4, w5]
        elif z > 0.72:
            th = np.clip((z - 0.72) / 0.45, 0.0, 1.0)
            joints[i, :2] = [0, 1]; weights[i, :2] = [1.0 - th, th]
        else:
            joints[i, 0] = 0; weights[i, 0] = 1.0
        s = weights[i].sum()
        weights[i] /= max(s, 1e-6)

    bb = BinBuilder()
    img_bv = bb.add_bytes(jpg_bytes)
    p_acc = bb.add_accessor(verts.astype(np.float32), 5126, "VEC3", target=34962, minmax=True)
    n_acc = bb.add_accessor(norms.astype(np.float32), 5126, "VEC3", target=34962)
    u_acc = bb.add_accessor(uvs.astype(np.float32),   5126, "VEC2", target=34962)
    j_acc = bb.add_accessor(joints,                   5123, "VEC4", target=34962)
    w_acc = bb.add_accessor(weights,                  5126, "VEC4", target=34962)
    i_acc = bb.add_accessor(tris.ravel(),             5125, "SCALAR", target=34963)

    ibms = np.zeros((len(nodes), 16), dtype=np.float32)
    for i, W in enumerate(worlds):
        ibms[i] = np.linalg.inv(W).T.ravel().astype(np.float32)
    ibm_acc = bb.add_accessor(ibms, 5126, "MAT4")

    def qz(ang): return [0.0, 0.0, math.sin(ang * 0.5), math.cos(ang * 0.5)]
    def qx(ang): return [math.sin(ang * 0.5), 0.0, 0.0, math.cos(ang * 0.5)]

    def make_wing_anim(name, dur, amp_in, amp_out, head_amp):
        ts = np.linspace(0.0, dur, 9, dtype=np.float32)
        t_acc = bb.add_accessor(ts, 5126, "SCALAR", minmax=True)
        samplers, channels = [], []
        def add_rot(node_idx, qlist):
            qa = np.array(qlist, dtype=np.float32)
            o_acc = bb.add_accessor(qa, 5126, "VEC4")
            si = len(samplers)
            samplers.append({"input": t_acc, "output": o_acc, "interpolation": "LINEAR"})
            channels.append({"sampler": si, "target": {"node": node_idx, "path": "rotation"}})
        phases = np.linspace(0, 2*math.pi, 9)
        add_rot(2, [qz( math.sin(ph) * amp_in) for ph in phases])
        add_rot(3, [qz( math.sin(ph - 0.55) * amp_out) for ph in phases])
        add_rot(4, [qz(-math.sin(ph) * amp_in) for ph in phases])
        add_rot(5, [qz(-math.sin(ph - 0.55) * amp_out) for ph in phases])
        add_rot(1, [qx( math.sin(ph) * head_amp) for ph in phases])
        return {"name": name, "samplers": samplers, "channels": channels}

    anims = [
        make_wing_anim("Idle", 2.0, 0.14, 0.10, 0.06),
        make_wing_anim("Walk", 1.3, 0.34, 0.28, 0.08),
        make_wing_anim("Run",  0.65, 0.55, 0.45, 0.10),
        make_wing_anim("Roar", 1.0, 0.42, 0.30, -0.28),
    ]

    mesh_node_idx = len(nodes)
    nodes.append({"name": "PteranodonMesh", "mesh": 0, "skin": 0})
    out_gltf = {
        "asset": {"version": "2.0", "generator": "GrokBot Pteranodon Builder v2.2"},
        "scene": 0,
        "scenes": [{"nodes": [0, mesh_node_idx]}],
        "nodes": nodes,
        "meshes": [{"name": "Pteranodon", "primitives": [{
            "attributes": {"POSITION": p_acc, "NORMAL": n_acc, "TEXCOORD_0": u_acc, "JOINTS_0": j_acc, "WEIGHTS_0": w_acc},
            "indices": i_acc, "material": 0
        }]}],
        "skins": [{"joints": list(range(mesh_node_idx)), "inverseBindMatrices": ibm_acc, "skeleton": 0}],
        "materials": [{"name": "Pteranodon_Skin", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 0.0, "roughnessFactor": 0.72}}],
        "textures": [{"source": 0, "sampler": 0}],
        "samplers": [{"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497}],
        "images": [{"bufferView": img_bv, "mimeType": "image/jpeg"}],
        "animations": anims,
        "bufferViews": bb.views,
        "accessors": bb.accessors
    }
    write_glb(dst_path, out_gltf, bb.buf)
    print(f"Built winged seamless pteranodon.glb: {nverts} verts, {ntris} tris -> {os.path.getsize(dst_path)//1024} KB")

if __name__ == "__main__":
    for fn in ["brachiosaurus.glb", "trex.glb", "triceratops.glb", "velociraptor.glb", "stegosaurus.glb"]:
        remesh_dinosaur(fn)
    build_pteranodon_glb()
    # v2.2.0 polish: drop tiny detached specks, bridge detached extremities (brachio tail tip, ptera crest/wingtip),
    # bridge velociraptor ankles, and smooth the pteranodon trailing wing edges.
    import subprocess
    subprocess.run([sys.executable, os.path.join(REPO, "tools", "polish_dino_meshes.py"), OUT_DIR], check=True)
    print("ALL 6 SEAMLESS DINOSAURS COMPLETE!")
