#!/usr/bin/env python3
"""
Fix stretched multi-island UVs on seamless Marching-Tetrahedra dinosaur GLBs.
Replaces prim-0 TEXCOORD_0 with clean per-dominant-axis box-projected UVs
(splitting vertices only along axis-change seams so EVERY triangle has continuous,
distortion-free UVs and valid orthonormal tangents, eliminating the Voronoi/Swiss-cheese
normal-map artifact while preserving 100% of smooth normals, skinning weights,
animations, detail primitives, and outward winding).
"""
import struct, json, os, numpy as np

MODELS_DIR = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets", "models")

def read_glb(path):
    with open(path, "rb") as f:
        data = f.read()
    jlen = struct.unpack_from("<I", data, 12)[0]
    gltf = json.loads(data[20:20+jlen])
    bin_off = 20 + jlen + 8
    bin_data = data[bin_off:]
    return gltf, bin_data

def read_acc(gltf, bin_data, idx):
    a = gltf["accessors"][idx]
    bv = gltf["bufferViews"][a["bufferView"]]
    off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
    ct = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}[a["componentType"]]
    nc = {"SCALAR":1, "VEC2":2, "VEC3":3, "VEC4":4, "MAT4":16}[a["type"]]
    arr = np.frombuffer(bin_data, dtype=ct, count=a["count"]*nc, offset=off).copy()
    return arr.reshape(-1, nc) if nc > 1 else arr

def rebuild_glb(gltf, bin_data, out_path, edits):
    """Rebuild GLB replacing specified accessor indices with new numpy arrays."""
    out_buf = bytearray()
    new_bvs = []
    # Map old bufferView -> bytes, except accessor-owned views that are edited
    edited_bvs = set()
    for acc_idx in edits:
        edited_bvs.add(gltf["accessors"][acc_idx]["bufferView"])

    # Copy all non-edited bufferViews verbatim
    bv_map = {}
    for i, bv in enumerate(gltf["bufferViews"]):
        if i in edited_bvs:
            continue
        while len(out_buf) % 4 != 0:
            out_buf.append(0)
        off = len(out_buf)
        src_off = bv.get("byteOffset", 0)
        raw = bin_data[src_off:src_off + bv["byteLength"]]
        out_buf.extend(raw)
        nbv = dict(bv)
        nbv["buffer"] = 0
        nbv["byteOffset"] = off
        nbv["byteLength"] = len(raw)
        bv_map[i] = len(new_bvs)
        new_bvs.append(nbv)

    # Update references for images and unedited accessors
    for img in gltf.get("images", []):
        if "bufferView" in img and img["bufferView"] in bv_map:
            img["bufferView"] = bv_map[img["bufferView"]]
    for ai, acc in enumerate(gltf["accessors"]):
        if ai not in edits and "bufferView" in acc and acc["bufferView"] in bv_map:
            acc["bufferView"] = bv_map[acc["bufferView"]]

    # Append edited accessors cleanly
    for ai, arr in edits.items():
        acc = gltf["accessors"][ai]
        old_bv = gltf["bufferViews"][acc["bufferView"]]
        arr = np.ascontiguousarray(arr)
        raw = arr.tobytes()
        while len(out_buf) % 4 != 0:
            out_buf.append(0)
        off = len(out_buf)
        out_buf.extend(raw)
        nbv = {"buffer": 0, "byteOffset": off, "byteLength": len(raw)}
        if "target" in old_bv:
            nbv["target"] = old_bv["target"]
        new_bvi = len(new_bvs)
        new_bvs.append(nbv)
        acc["bufferView"] = new_bvi
        acc["byteOffset"] = 0
        acc["count"] = int(arr.shape[0])
        if acc["type"] == "VEC3" and "min" in acc:
            acc["min"] = [float(x) for x in arr.min(axis=0)]
            acc["max"] = [float(x) for x in arr.max(axis=0)]

    while len(out_buf) % 4 != 0:
        out_buf.append(0)
    gltf["bufferViews"] = new_bvs
    gltf["buffers"] = [{"byteLength": len(out_buf)}]

    jbytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    while len(jbytes) % 4 != 0:
        jbytes += b" "
    total_len = 12 + 8 + len(jbytes) + 8 + len(out_buf)
    header = struct.pack("<III", 0x46546C67, 2, total_len)
    jchunk = struct.pack("<II", len(jbytes), 0x4E4F534A) + jbytes
    bchunk = struct.pack("<II", len(out_buf), 0x004E4942) + bytes(out_buf)
    with open(out_path, "wb") as f:
        f.write(header + jchunk + bchunk)

def fix_prim0_uvs(fn, uv_scale_per_meter=0.85):
    path = os.path.join(MODELS_DIR, fn)
    gltf, bin_data = read_glb(path)
    p = gltf["meshes"][0]["primitives"][0]
    A = p["attributes"]

    pos = read_acc(gltf, bin_data, A["POSITION"]).astype(np.float32)
    nrm = read_acc(gltf, bin_data, A["NORMAL"]).astype(np.float32)
    J   = read_acc(gltf, bin_data, A["JOINTS_0"])
    W   = read_acc(gltf, bin_data, A["WEIGHTS_0"]).astype(np.float32)
    idx = read_acc(gltf, bin_data, p["indices"]).reshape(-1, 3).astype(np.uint32)

    # Normalize scale by model height so tiny velociraptor and giant brachiosaurus get proportional scale size!
    H = float(pos[:, 1].max() - pos[:, 1].min())
    s = uv_scale_per_meter * (4.0 / max(H, 0.5))

    # Face dominant axis (0=X, 1=Y, 2=Z) from triangle geometric normal
    v0, v1, v2 = pos[idx[:, 0]], pos[idx[:, 1]], pos[idx[:, 2]]
    fnrm = np.cross(v1 - v0, v2 - v0)
    axis = np.argmax(np.abs(fnrm), axis=1)  # (T,) in {0, 1, 2}

    # Split vertices only by (old_vert_idx, axis) so every triangle lives in one smooth planar chart!
    new_pos = []
    new_nrm = []
    new_uv  = []
    new_J   = []
    new_W   = []
    vmap = {}
    new_idx = np.empty_like(idx)

    for ti in range(len(idx)):
        ax = int(axis[ti])
        for k in range(3):
            vi = int(idx[ti, k])
            key = (vi, ax)
            nvi = vmap.get(key)
            if nvi is None:
                nvi = len(new_pos)
                vmap[key] = nvi
                px, py, pz = float(pos[vi, 0]), float(pos[vi, 1]), float(pos[vi, 2])
                if ax == 0:   # X-facing -> project (Z, Y)
                    u, v = pz * s, py * s
                elif ax == 1: # Y-facing -> project (X, Z)
                    u, v = px * s, pz * s
                else:         # Z-facing -> project (X, Y)
                    u, v = px * s, py * s
                new_pos.append(pos[vi])
                new_nrm.append(nrm[vi])
                new_uv.append((u, v))
                new_J.append(J[vi])
                new_W.append(W[vi])
            new_idx[ti, k] = nvi

    new_pos = np.asarray(new_pos, dtype=np.float32)
    new_nrm = np.asarray(new_nrm, dtype=np.float32)
    new_uv  = np.asarray(new_uv,  dtype=np.float32)
    new_J   = np.asarray(new_J,   dtype=J.dtype)
    new_W   = np.asarray(new_W,   dtype=np.float32)

    # Verify UV continuity & winding
    duv01 = np.linalg.norm(new_uv[new_idx[:,1]] - new_uv[new_idx[:,0]], axis=1)
    duv12 = np.linalg.norm(new_uv[new_idx[:,2]] - new_uv[new_idx[:,1]], axis=1)
    duv20 = np.linalg.norm(new_uv[new_idx[:,0]] - new_uv[new_idx[:,2]], axis=1)
    max_duv = float(np.maximum(duv01, np.maximum(duv12, duv20)).max())
    svol = float(np.sum(np.einsum("ij,ij->i", new_pos[new_idx[:,0]], np.cross(new_pos[new_idx[:,1]]-new_pos[new_idx[:,0]], new_pos[new_idx[:,2]]-new_pos[new_idx[:,0]]))) / 6.0)

    edits = {
        A["POSITION"]: new_pos,
        A["NORMAL"]: new_nrm,
        A["TEXCOORD_0"]: new_uv,
        A["JOINTS_0"]: new_J,
        A["WEIGHTS_0"]: new_W,
        p["indices"]: new_idx.ravel().astype(np.uint32),
    }
    # If TANGENT existed, remove it so gltf_model.cpp cleanly recomputes orthonormal tangents
    if "TANGENT" in A:
        del A["TANGENT"]

    rebuild_glb(gltf, bin_data, path, edits)
    print(f"Fixed {fn:20s}: verts {len(pos)} -> {len(new_pos)}, tris={len(new_idx)}, svol={svol:.2f}, max_duv={max_duv:.4f}")

if __name__ == "__main__":
    for fn in ["brachiosaurus.glb", "trex.glb", "triceratops.glb", "stegosaurus.glb", "velociraptor.glb"]:
        fix_prim0_uvs(fn)
