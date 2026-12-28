#!/usr/bin/env python3
"""Ensure ALL non-skinned dinosaur GLBs have exact minY = 0.0000 (feet flush on ground)."""
import os, json, struct
import numpy as np

REPO = "/workspace/gta-dino-pokemon-xbox"
STATIC_DINOS = ["allosaurus", "dilophosaurus", "diplodocus", "pachycephalosaurus", "pteranodon", "quetzalcoatlus"]

for name in STATIC_DINOS:
    path = os.path.join(REPO, "assets/models", f"{name}.glb")
    if not os.path.exists(path): continue
    with open(path, "rb") as f:
        data = bytearray(f.read())
    jlen = struct.unpack_from("<I", data, 12)[0]
    j = json.loads(data[20:20+jlen].decode("utf-8"))
    boff = 20 + jlen
    blen = struct.unpack_from("<I", data, boff)[0]
    bstart = boff + 8

    # First pass: find global minY across all mesh primitives
    min_y = 1e9
    pos_accs = []
    for m in j.get("meshes", []):
        for pr in m["primitives"]:
            ai = pr["attributes"]["POSITION"]
            pos_accs.append(ai)
            acc = j["accessors"][ai]
            bv = j["bufferViews"][acc["bufferView"]]
            off = bstart + bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
            cnt = acc["count"]
            stride = bv.get("byteStride", 12)
            for i in range(cnt):
                y = struct.unpack_from("<f", data, off + i*stride + 4)[0]
                if y < min_y: min_y = y
    if abs(min_y) < 1e-4:
        print(f"[OK] {name:20s} already grounded (minY={min_y:+.5f})")
        continue
    # Shift all POSITION Y coordinates by -min_y and update accessor min/max
    for ai in set(pos_accs):
        acc = j["accessors"][ai]
        bv = j["bufferViews"][acc["bufferView"]]
        off = bstart + bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
        cnt = acc["count"]
        stride = bv.get("byteStride", 12)
        new_min = [1e9, 1e9, 1e9]
        new_max = [-1e9, -1e9, -1e9]
        for i in range(cnt):
            x, y, z = struct.unpack_from("<fff", data, off + i*stride)
            y -= min_y
            struct.pack_into("<f", data, off + i*stride + 4, y)
            for k, v in enumerate((x, y, z)):
                if v < new_min[k]: new_min[k] = float(v)
                if v > new_max[k]: new_max[k] = float(v)
        if "min" in acc: acc["min"] = new_min
        if "max" in acc: acc["max"] = new_max

    new_json = json.dumps(j, separators=(",", ":")).encode("utf-8")
    while len(new_json) % 4 != 0: new_json += b" "
    bin_bytes = bytes(data[bstart:bstart+blen])
    total_len = 12 + 8 + len(new_json) + 8 + len(bin_bytes)
    out = bytearray()
    out += struct.pack("<III", 0x46546C67, 2, total_len)
    out += struct.pack("<II", len(new_json), 0x4E4F534A) + new_json
    out += struct.pack("<II", len(bin_bytes), 0x004E4942) + bin_bytes
    with open(path, "wb") as f:
        f.write(out)
    print(f"[GROUNDED] {name:20s}: shifted Y by {-min_y:+.4f} -> minY=0.0000")
