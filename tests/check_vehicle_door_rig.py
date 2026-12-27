#!/usr/bin/env python3
"""Mirror of the vehicle rig in src/gltf_model.cpp: wheel bones 1-4, driver door bone 5.
Verifies every assets/models/car_*.glb binds >0 vertices to bone 5 and has 4 sane wheel pivots."""
import json, struct, sys, glob, os
import numpy as np
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

def load(path):
    d = open(path, 'rb').read()
    length = struct.unpack('<I', d[8:12])[0]
    off = 12; js = None; bn = None
    while off < length:
        cl, ct = struct.unpack('<II', d[off:off+8]); off += 8
        ch = d[off:off+cl]; off += cl
        if ct == 0x4E4F534A: js = json.loads(ch)
        elif ct == 0x004E4942: bn = ch
    return js, bn

CT = {5120: ('b', 1), 5121: ('B', 1), 5122: ('h', 2), 5123: ('H', 2), 5125: ('I', 4), 5126: ('f', 4)}
NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}

def acc(js, bn, i):
    a = js['accessors'][i]; n = NC[a['type']]; fmt, sz = CT[a['componentType']]
    bv = js['bufferViews'][a['bufferView']]
    start = bv.get('byteOffset', 0) + a.get('byteOffset', 0)
    stride = bv.get('byteStride', n * sz)
    out = np.array([struct.unpack('<' + fmt * n, bn[start + k*stride:start + k*stride + n*sz]) for k in range(a['count'])], dtype=np.float64)
    if a.get('normalized'):
        ct = a['componentType']
        if ct == 5120: out = np.maximum(out / 127.0, -1)
        elif ct == 5121: out = out / 255.0
        elif ct == 5122: out = np.maximum(out / 32767.0, -1)
        elif ct == 5123: out = out / 65535.0
    return out

def trs(n):
    if 'matrix' in n:
        return np.array(n['matrix']).reshape(4, 4).T
    M = np.eye(4)
    if 'rotation' in n:
        x, y, z, w = n['rotation']
        M[:3, :3] = [[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)], [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)], [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]]
    if 'scale' in n: M[:3, :3] = M[:3, :3] @ np.diag(n['scale'])
    if 'translation' in n: M[:3, 3] = n['translation']
    return M

def meshes(js, bn):
    nodes = js.get('nodes', [])
    parent = [-1] * len(nodes)
    for i, n in enumerate(nodes):
        for c in n.get('children', []):
            parent[c] = i
    res = []
    def walk(i, P):
        n = nodes[i]; W = P @ trs(n)
        if 'mesh' in n:
            names = []; cur = i; dep = 0
            while cur >= 0 and dep < 4:
                names.append(nodes[cur].get('name', '')); cur = parent[cur]; dep += 1
            full = ' ' + ' '.join(names)
            for prim in js['meshes'][n['mesh']]['primitives']:
                pos = acc(js, bn, prim['attributes']['POSITION'])
                wp = (W @ np.c_[pos, np.ones(len(pos))].T).T[:, :3]
                idx = acc(js, bn, prim['indices']).astype(int).ravel() if 'indices' in prim else np.arange(len(pos))
                mi = prim.get('material', -1)
                mname = js['materials'][mi].get('name', '') if 0 <= mi < len(js.get('materials', [])) else ''
                res.append((full, wp, idx.reshape(-1, 3), mname))
        for c in n.get('children', []):
            walk(c, W)
    for r in js['scenes'][js.get('scene', 0)]['nodes']:
        walk(r, np.eye(4))
    return res

def is_wheel(nm):
    l = nm.lower()
    if any(k in l for k in ('steering', 'steer', 'dash', 'interior', 'cockpit')): return False
    return any(k in l for k in ('wheel', 'tire', 'tyre', '_rim', 'rim_', 'roda'))

CABIN_KEYS = ('seat', 'carpet', 'interior', 'leather', 'dash', 'console', 'cockpit', 'floor', 'carbon_fibre_trim', 'steering')

def is_cabin(node_name, mat_name):
    n = node_name.lower(); m = mat_name.lower()
    return any(k in n or k in m for k in CABIN_KEYS)

def is_door(nm):
    l = nm.lower()
    return any(k in l for k in ('door_fl', 'door_lf', 'door_fr', 'door_rf', 'door.l', 'front_left_door'))

def clip(poly, axis, val, keep_less):
    ins, outs = [], []
    n = len(poly)
    for i in range(n):
        a = poly[i]; b = poly[(i + 1) % n]
        da = a[axis] - val; db = b[axis] - val
        ain = da <= 0 if keep_less else da >= 0
        bin_ = db <= 0 if keep_less else db >= 0
        (ins if ain else outs).append(a)
        if ain != bin_:
            m = a + (b - a) * (da / (da - db))
            ins.append(m); outs.append(m)
    return ins, outs

def check(path):
    js, bn = load(path)
    ms = meshes(js, bn)
    allp = np.vstack([m[1] for m in ms])
    vMn = allp.min(0); vMx = allp.max(0)
    hasW = any(is_wheel(m[0]) for m in ms)
    cabin = []
    W = max(0.2, vMx[0]-vMn[0]); H = max(0.2, vMx[1]-vMn[1]); L = max(0.2, vMx[2]-vMn[2])
    CX = 0.5*(vMn[0]+vMx[0]); CZ = 0.5*(vMn[2]+vMx[2])
    R = min(max(H*0.21, 0.28), 0.42); fZ = CZ + L*0.29; rZ = CZ - L*0.29
    verts = []; bones = []; tris = []; off = 0
    for full, wp, idx, mname in ms:
        nw = is_wheel(full); nd = is_door(full)
        cab = is_cabin(full, mname)
        cabin.extend([cab] * len(wp))
        for p in wp:
            dx = p[0]-CX; dz = p[2]-CZ; dy = p[1]-(vMn[1]+R)
            cyl = (not hasW) and abs(dx) > W*0.34 and p[1] < vMn[1]+R*1.92 and (np.hypot(dy, p[2]-fZ) < R*0.96 or np.hypot(dy, p[2]-rZ) < R*0.96)
            b = 0
            if nw or cyl:
                b = 1 if dx < 0 and dz >= 0 else 2 if dx >= 0 and dz >= 0 else 3 if dx < 0 else 4
            elif nd and p[0] < CX and not cab:
                b = 5
            bones.append(b)
        tris.append(idx + off); off += len(wp); verts.append(wp)
    V = np.vstack(verts); B = np.array(bones); CAB = np.array(cabin, dtype=bool)
    piv = {b: V[B == b].mean(0) if (B == b).any() else None for b in range(1, 5)}
    named = int((B == 5).sum())
    door = named
    cabinDoor = int(CAB[B == 5].sum()) if named else 0
    mode = 'named'
    mixed = 0
    if named == 0:
        mode = 'fallback'
        flZ = piv[1][2] if piv[1] is not None else fZ
        rlZ = piv[3][2] if piv[3] is not None else rZ
        zF = flZ - 0.55; zR = flZ + 0.60*(rlZ - flZ)
        y0 = vMn[1] + H*0.24; y1 = vMn[1] + H*0.93
        xcut = CX - 0.74*(W*0.5)
        planes = [(0, xcut, True), (2, zR, False), (2, zF, True), (1, y0, False), (1, y1, True)]
        door = 0
        for t in np.vstack(tris):
            p = [V[int(i)] for i in t]
            bb = [int(B[int(i)]) for i in t]
            body = all(x == 0 for x in bb) and not any(bool(CAB[int(i)]) for i in t)
            arr = np.array(p)
            ov = body and arr[:, 0].min() <= xcut and arr[:, 2].max() >= zR and arr[:, 2].min() <= zF and arr[:, 1].max() >= y0 and arr[:, 1].min() <= y1
            if not ov:
                continue
            inside = p
            for ax, val, kl in planes:
                if len(inside) < 3: break
                inside, _ = clip(inside, ax, val, kl)
            if len(inside) >= 3:
                door += len(inside)
                if any(bool(CAB[int(i)]) for i in t):
                    cabinDoor += len(inside)
    ok = door > 0 and cabinDoor == 0
    notes = []
    for b in range(1, 5):
        if piv[b] is None:
            ok = False; notes.append(f'wheel {b} missing'); continue
        left = b in (1, 3); front = b in (1, 2)
        if (piv[b][0] < CX) != left: ok = False; notes.append(f'wheel {b} wrong side x={piv[b][0]:.3f}')
        if (piv[b][2] > CZ) != front: ok = False; notes.append(f'wheel {b} wrong end z={piv[b][2]:.3f}')
        if abs(piv[b][0] - CX) < W*0.25: ok = False; notes.append(f'wheel {b} pivot too central')
    if piv[1] is not None and piv[2] is not None and abs(piv[1][2] - piv[2][2]) > 0.25:
        ok = False; notes.append('front axle pivots misaligned')
    ps = ' '.join(f"{n}:{'none' if piv[b] is None else np.round(piv[b], 3).tolist()}" for b, n in [(1, 'FL'), (2, 'FR'), (3, 'RL'), (4, 'RR')])
    print(f"{'OK ' if ok else 'BAD'} {os.path.basename(path):22s} doorBone5={door:5d} ({mode}) cabinInteriorOnDoor={cabinDoor} {ps} {' '.join(notes)}")
    return ok

if __name__ == '__main__':
    files = sorted(glob.glob(os.path.join(ROOT, 'assets/models/car_*.glb')))
    res = [check(f) for f in files]
    print(f'vehicle-door-rig cars={len(files)} pass={sum(res)} fail={len(res)-sum(res)}')
    sys.exit(0 if len(files) == 12 and all(res) else 1)
