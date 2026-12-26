import sys, json, struct, math, os

import json, struct
import numpy as np
COMP_DTYPE = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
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
import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree
from collections import defaultdict

MODELS = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets/models")

def write_glb(path, gltf, bin_bytes):
    bin_bytes = bytearray(bin_bytes)
    while len(bin_bytes) % 4 != 0: bin_bytes.append(0)
    gltf["buffers"] = [{"byteLength": len(bin_bytes)}]
    jbytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    while len(jbytes) % 4 != 0: jbytes += b" "
    total = 12 + 8 + len(jbytes) + 8 + len(bin_bytes)
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, total))
        f.write(struct.pack("<I4s", len(jbytes), b"JSON"))
        f.write(jbytes)
        f.write(struct.pack("<I4s", len(bin_bytes), b"BIN\x00"))
        f.write(bin_bytes)

def rebuild(path_in, path_out, edits):
    g, b = load_glb(path_in)
    newbin = bytearray()
    for bvi, bv in enumerate(g["bufferViews"]):
        off = bv.get("byteOffset", 0)
        data = b[off: off + bv["byteLength"]]
        accs = [i for i, a in enumerate(g["accessors"]) if a.get("bufferView") == bvi]
        if len(accs) == 1 and accs[0] in edits:
            a = g["accessors"][accs[0]]
            arr = np.ascontiguousarray(edits[accs[0]])
            assert a.get("byteOffset", 0) == 0
            data = arr.tobytes()
            a["count"] = int(arr.shape[0])
            if "min" in a:
                a2 = arr.reshape(arr.shape[0], -1)
                a["min"] = [float(x) for x in a2.min(axis=0)]
                a["max"] = [float(x) for x in a2.max(axis=0)]
        while len(newbin) % 4 != 0: newbin.append(0)
        bv["byteOffset"] = len(newbin)
        bv["byteLength"] = len(data)
        newbin.extend(data)
    write_glb(path_out, g, newbin)

def comp_labels(pos, idx):
    key = np.round(pos.astype(np.float64), 5)
    uniq, inv = np.unique(key, axis=0, return_inverse=True)
    inv = inv.reshape(-1)
    tri = inv[idx]
    rows = np.concatenate([tri[:, 0], tri[:, 1], tri[:, 2]])
    cols = np.concatenate([tri[:, 1], tri[:, 2], tri[:, 0]])
    n, lab = connected_components(coo_matrix((np.ones(len(rows)), (rows, cols)), shape=(len(uniq),) * 2), directed=False)
    return lab[inv], lab, n

def drop_tiny_components(path, prim_index=0, max_size=16):
    g, b = load_glb(path)
    p = g["meshes"][0]["primitives"][prim_index]
    pos = read_accessor(g, b, p["attributes"]["POSITION"])
    idx = read_accessor(g, b, p["indices"]).reshape(-1, 3)
    vl, lab, n = comp_labels(pos, idx)
    sizes = np.bincount(lab)
    main = int(np.argmax(sizes))
    drop = [c for c in range(n) if c != main and sizes[c] <= max_size]
    keep = ~np.isin(vl[idx[:, 0]], drop)
    new_idx = idx[keep]
    used = np.unique(new_idx)
    remap = -np.ones(len(pos), dtype=np.int64)
    remap[used] = np.arange(len(used))
    edits = {p["indices"]: remap[new_idx].astype(np.uint32).ravel()}
    for k, ai in p["attributes"].items():
        edits[ai] = read_accessor(g, b, ai)[used]
    rebuild(path, path, edits)
    return len(drop), int((~keep).sum()), len(pos), len(used)

def compute_normals(verts, tris):
    normals = np.zeros_like(verts, dtype=np.float64)
    fn = np.cross(verts[tris[:, 1]] - verts[tris[:, 0]], verts[tris[:, 2]] - verts[tris[:, 0]])
    for k in range(3):
        np.add.at(normals, tris[:, k], fn)
    normals /= np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-8)
    return normals

def capsule(a, b, r, segs=14):
    a = np.asarray(a, float); b = np.asarray(b, float)
    axis = b - a; L = np.linalg.norm(axis); axis /= L
    tmp = np.array([0, 1.0, 0]) if abs(axis[1]) < 0.9 else np.array([1.0, 0, 0])
    u = np.cross(axis, tmp); u /= np.linalg.norm(u)
    v = np.cross(axis, u)
    samples = []
    for i in range(1, 4):
        ang = -math.pi / 2 + (math.pi / 2) * i / 4
        samples.append((math.sin(ang) * r, math.cos(ang) * r))
    samples.append((0.0, r))
    samples.append((L, r))
    for i in range(1, 4):
        ang = (math.pi / 2) * i / 4
        samples.append((L + math.sin(ang) * r, math.cos(ang) * r))
    rings_v = []
    for (along, rad) in samples:
        base = a + axis * along
        rings_v.append([base + rad * (math.cos(2*math.pi*s/segs) * u + math.sin(2*math.pi*s/segs) * v) for s in range(segs)])
    V = [a - axis * r]
    for ring in rings_v: V.extend(ring)
    V.append(b + axis * r)
    V = np.array(V)
    T = []
    for s in range(segs):
        sn = (s + 1) % segs
        T.append([0, 1 + sn, 1 + s])
    for ri in range(len(rings_v) - 1):
        b0 = 1 + ri * segs; b1 = b0 + segs
        for s in range(segs):
            sn = (s + 1) % segs
            T.append([b0 + s, b1 + sn, b1 + s])
            T.append([b0 + s, b0 + sn, b1 + sn])
    last = 1 + (len(rings_v) - 1) * segs
    top = len(V) - 1
    for s in range(segs):
        sn = (s + 1) % segs
        T.append([top, last + s, last + sn])
    return V, np.array(T, dtype=np.int64)

def svol(vv, tt):
    return np.einsum('ij,ij->i', vv[tt[:, 0]], np.cross(vv[tt[:, 1]], vv[tt[:, 2]])).sum()

def bridge_raptor_ankles(path):
    g, b = load_glb(path)
    p = g["meshes"][0]["primitives"][0]
    A = p["attributes"]
    pos = read_accessor(g, b, A["POSITION"]).astype(np.float64)
    nrm = read_accessor(g, b, A["NORMAL"])
    uv = read_accessor(g, b, A["TEXCOORD_0"])
    J = read_accessor(g, b, A["JOINTS_0"])
    W = read_accessor(g, b, A["WEIGHTS_0"])
    idx = read_accessor(g, b, p["indices"]).reshape(-1, 3).astype(np.int64)
    vl, lab, n = comp_labels(pos, idx)
    sizes = np.bincount(lab)
    main = int(np.argmax(sizes))
    addV, addT = [], []
    base = len(pos)
    tree = cKDTree(pos)
    for c in range(n):
        if c == main or sizes[c] < 40:
            continue
        foot = pos[vl == c]
        top = foot[foot[:, 1] >= foot[:, 1].max() - 0.012].mean(0)
        sx = np.sign(foot[:, 0].mean())
        leg = pos[(vl == main) & (np.sign(pos[:, 0]) == sx) & (pos[:, 1] < 0.12) & (pos[:, 1] > 0.075) & (np.abs(pos[:, 0]) > 0.05)]
        low = leg[leg[:, 1] <= leg[:, 1].min() + 0.012].mean(0)
        # extend endpoints slightly into each part so the bridge overlaps both
        d = low - top; d /= np.linalg.norm(d)
        V, T = capsule(top - d * 0.006, low + d * 0.006, 0.017)
        addV.append(V); addT.append(T + base); base += len(V)
        print("  bridge comp", c, "from", np.round(top, 3), "to", np.round(low, 3), "verts", len(V))
    if not addV:
        return
    V = np.concatenate(addV); T = np.concatenate(addT)
    if np.sign(svol(V, T - len(pos))) != np.sign(svol(pos, idx)):
        T = T[:, [0, 2, 1]]
        print("  flipped bridge winding to match body")
    _, nn = tree.query(V, k=1)
    N = compute_normals(V, T - len(pos))
    edits = {
        A["POSITION"]: np.concatenate([pos, V]).astype(np.float32),
        A["NORMAL"]: np.concatenate([nrm, N]).astype(nrm.dtype),
        A["TEXCOORD_0"]: np.concatenate([uv, uv[nn]]).astype(uv.dtype),
        A["JOINTS_0"]: np.concatenate([J, J[nn]]).astype(J.dtype),
        A["WEIGHTS_0"]: np.concatenate([W, W[nn]]).astype(W.dtype),
        p["indices"]: np.concatenate([idx, T]).astype(np.uint32).ravel(),
    }
    rebuild(path, path, edits)

def smooth_ptera_trailing_edge(path, bin_w=0.05, band=0.11):
    """Fit a smooth curve through the trailing-edge silhouette (min z per span bin) and pull the
    jagged marching-cubes notches on the rear wing edge onto that curve."""
    g, b = load_glb(path)
    p = g["meshes"][0]["primitives"][0]
    A = p["attributes"]
    pos = read_accessor(g, b, A["POSITION"]).astype(np.float64)
    idx = read_accessor(g, b, p["indices"]).reshape(-1, 3).astype(np.int64)
    P = pos.copy()
    moved_total = 0
    for side in (-1.0, 1.0):
        ax = np.abs(P[:, 0])
        on = (np.sign(P[:, 0]) == side) & (ax > 0.40) & (ax < 3.30)
        if on.sum() < 10:
            continue
        ids = np.where(on)[0]
        nb = int(np.ceil((3.30 - 0.40) / bin_w))
        bins = np.clip(((ax[ids] - 0.40) / bin_w).astype(int), 0, nb - 1)
        zmin = np.full(nb, np.nan)
        for k in range(nb):
            sel = ids[bins == k]
            if len(sel):
                zmin[k] = P[sel, 2].min()
        good = ~np.isnan(zmin)
        xs = np.arange(nb)
        zmin = np.interp(xs, xs[good], zmin[good])
        # smooth the silhouette curve (Gaussian kernel)
        rad = 5
        kx = np.arange(-rad, rad + 1)
        ker = np.exp(-0.5 * (kx / 2.2) ** 2); ker /= ker.sum()
        zpad = np.pad(zmin, rad, mode="edge")
        zsmooth = np.convolve(zpad, ker, mode="valid")
        # trailing edge should not be pushed backward past the smoothed curve; notches are forward (+z) of it
        for i, k in zip(ids, bins):
            depth = P[i, 2] - zmin[k]
            if depth < band:
                w = (1.0 - depth / band) ** 1.5
                # fade near body and tip
                w *= np.clip((ax[i] - 0.40) / 0.20, 0, 1) * np.clip((3.28 - ax[i]) / 0.12, 0, 1)
                target = zsmooth[k] + depth * 0.35  # keep some thickness gradient, remove notches
                P[i, 2] = P[i, 2] + w * (target - P[i, 2])
                moved_total += 1
    print("  ptera trailing edge verts adjusted", moved_total, "max move", round(float(np.abs(P[:, 2] - pos[:, 2]).max()), 4))
    edits = {A["POSITION"]: P.astype(np.float32), A["NORMAL"]: compute_normals(P, idx).astype(np.float32)}
    rebuild(path, path, edits)

def bridge_detached(path, min_size=17):
    """Connect any remaining detached body piece (e.g. brachio tail tip, ptera crest tip / wingtip) to the main body with an overlapping capsule."""
    g, b = load_glb(path)
    p = g["meshes"][0]["primitives"][0]
    A = p["attributes"]
    pos = read_accessor(g, b, A["POSITION"]).astype(np.float64)
    nrm = read_accessor(g, b, A["NORMAL"])
    uv = read_accessor(g, b, A["TEXCOORD_0"])
    J = read_accessor(g, b, A["JOINTS_0"])
    W = read_accessor(g, b, A["WEIGHTS_0"])
    idx = read_accessor(g, b, p["indices"]).reshape(-1, 3).astype(np.int64)
    vl, lab, n = comp_labels(pos, idx)
    sizes = np.bincount(lab)
    main = int(np.argmax(sizes))
    mt = cKDTree(pos[vl == main])
    mainpts = pos[vl == main]
    tree = cKDTree(pos)
    addV, addT = [], []
    base = len(pos)
    diag = np.linalg.norm(pos.max(0) - pos.min(0))
    for c in range(n):
        if c == main or sizes[c] < min_size:
            continue
        pts = pos[vl == c]
        d, j = mt.query(pts)
        k = int(np.argmin(d))
        a = pts[k]; bb = mainpts[j[k]]
        ext = pts.max(0) - pts.min(0)
        r = max(0.6 * float(np.sort(ext)[1]), 0.006)  # match the detached piece's own thickness
        dirv = bb - a; L = np.linalg.norm(dirv); dirv /= max(L, 1e-9)
        V, T = capsule(a - dirv * r * 0.5, bb + dirv * r * 0.5, r, segs=10)
        addV.append(V); addT.append(T + base); base += len(V)
        print("  bridge detached comp", c, "size", sizes[c], "gap", round(float(d[k]), 3), "r", round(r, 4))
    if not addV:
        return
    V = np.concatenate(addV); T = np.concatenate(addT)
    if np.sign(svol(V, T - len(pos))) != np.sign(svol(pos, idx)):
        T = T[:, [0, 2, 1]]
    _, nn = tree.query(V, k=1)
    N = compute_normals(V, T - len(pos))
    edits = {
        A["POSITION"]: np.concatenate([pos, V]).astype(np.float32),
        A["NORMAL"]: np.concatenate([nrm, N]).astype(nrm.dtype),
        A["TEXCOORD_0"]: np.concatenate([uv, uv[nn]]).astype(uv.dtype),
        A["JOINTS_0"]: np.concatenate([J, J[nn]]).astype(J.dtype),
        A["WEIGHTS_0"]: np.concatenate([W, W[nn]]).astype(W.dtype),
        p["indices"]: np.concatenate([idx, T]).astype(np.uint32).ravel(),
    }
    rebuild(path, path, edits)

if __name__ == "__main__":
    src = sys.argv[1] if len(sys.argv) > 1 else MODELS
    for fn in ["brachiosaurus.glb", "trex.glb", "triceratops.glb", "velociraptor.glb", "stegosaurus.glb", "pteranodon.glb"]:
        print(fn, "tiny comps removed (comps, tris, verts before, after):", drop_tiny_components(os.path.join(src, fn)))
    for fn in ["brachiosaurus.glb", "pteranodon.glb"]:
        print(fn, "bridge detached")
        bridge_detached(os.path.join(src, fn))
    print("raptor bridge")
    bridge_raptor_ankles(os.path.join(src, "velociraptor.glb"))
    print("ptera smooth")
    smooth_ptera_trailing_edge(os.path.join(src, "pteranodon.glb"))
