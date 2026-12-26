#!/usr/bin/env python3
"""
v3.0.0 Photorealistic Multi-Material Sculpted Vehicles (6 Distinct .glb Classes)
Fixes v2.5.0 greenhouse occlusion: lower sculpted body stops at waistline, with
separate painted roof cap, A/B/C pillars, REAL transparent tinted glass windows
showing dark cabin interior (dashboard, steering wheel, seats), chrome grille slats,
recessed LED headlights & taillights, license plates, side mirrors, door handles,
and 24-segment rounded tires with 5-spoke silver alloy rims & brake rotors!
"""
import json, math, os, struct

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_DIR = os.path.join(ROOT, "assets", "models")

class GlbBuilder:
    def __init__(self):
        self.materials = []
        self.prims = {}

    def add_material(self, name, base_color, metallic=0.0, roughness=0.5, emissive=None, alpha_blend=False):
        mat = {
            "name": name,
            "pbrMetallicRoughness": {
                "baseColorFactor": base_color,
                "metallicFactor": metallic,
                "roughnessFactor": roughness,
            },
            "doubleSided": alpha_blend,
        }
        if emissive is not None:
            mat["emissiveFactor"] = emissive
        if alpha_blend:
            mat["alphaMode"] = "BLEND"
        idx = len(self.materials)
        self.materials.append(mat)
        self.prims[idx] = {"pos": [], "nrm": [], "uv": [], "idx": []}
        return idx

    def _p(self, m): return self.prims[m]

    def add_loft(self, mat_idx, rings, cap_start=True, cap_end=True):
        p = self._p(mat_idx)
        n_rings = len(rings); n_pts = len(rings[0])
        base = len(p["pos"])
        for ri, ring in enumerate(rings):
            v = ri / max(1, n_rings - 1)
            for pi, (x, y, z) in enumerate(ring):
                p["pos"].append((x, y, z))
                p["nrm"].append((0.0, 0.0, 0.0))
                p["uv"].append((pi / max(1, n_pts - 1), v))
        new_tris = []
        for ri in range(n_rings - 1):
            r0 = base + ri * n_pts; r1 = base + (ri + 1) * n_pts
            for pi in range(n_pts):
                pn = (pi + 1) % n_pts
                new_tris.append((r0 + pi, r1 + pn, r1 + pi))
                new_tris.append((r0 + pi, r0 + pn, r1 + pn))
        if cap_start:
            cx = sum(v[0] for v in rings[0]) / n_pts
            cy = sum(v[1] for v in rings[0]) / n_pts
            cz = sum(v[2] for v in rings[0]) / n_pts
            ci = len(p["pos"]); p["pos"].append((cx, cy, cz)); p["nrm"].append((0.0, 0.0, -1.0)); p["uv"].append((0.5, 0.5))
            for pi in range(n_pts): new_tris.append((ci, base + pi, base + (pi + 1) % n_pts))
        if cap_end:
            last = base + (n_rings - 1) * n_pts
            cx = sum(v[0] for v in rings[-1]) / n_pts
            cy = sum(v[1] for v in rings[-1]) / n_pts
            cz = sum(v[2] for v in rings[-1]) / n_pts
            ci = len(p["pos"]); p["pos"].append((cx, cy, cz)); p["nrm"].append((0.0, 0.0, 1.0)); p["uv"].append((0.5, 0.5))
            for pi in range(n_pts): new_tris.append((ci, last + (pi + 1) % n_pts, last + pi))
        acc = [[0.0, 0.0, 0.0] for _ in range(len(p["pos"]))]
        for a, b, c in new_tris:
            p["idx"].extend([a, b, c])
            pa, pb, pc = p["pos"][a], p["pos"][b], p["pos"][c]
            e1 = (pb[0]-pa[0], pb[1]-pa[1], pb[2]-pa[2])
            e2 = (pc[0]-pa[0], pc[1]-pa[1], pc[2]-pa[2])
            nx = e1[1]*e2[2] - e1[2]*e2[1]; ny = e1[2]*e2[0] - e1[0]*e2[2]; nz = e1[0]*e2[1] - e1[1]*e2[0]
            for vi in (a, b, c): acc[vi][0] += nx; acc[vi][1] += ny; acc[vi][2] += nz
        for vi in range(base, len(p["pos"])):
            nx, ny, nz = acc[vi]; l = math.sqrt(nx*nx + ny*ny + nz*nz)
            p["nrm"][vi] = (nx/l, ny/l, nz/l) if l > 1e-6 else (0.0, 1.0, 0.0)

    def add_box(self, mat_idx, cx, cy, cz, sx, sy, sz):
        p = self._p(mat_idx)
        hx, hy, hz = sx*0.5, sy*0.5, sz*0.5
        faces = [
            ((0,0,1),  [(-hx,-hy, hz),( hx,-hy, hz),( hx, hy, hz),(-hx, hy, hz)]),
            ((0,0,-1), [( hx,-hy,-hz),(-hx,-hy,-hz),(-hx, hy,-hz),( hx, hy,-hz)]),
            ((1,0,0),  [( hx,-hy, hz),( hx,-hy,-hz),( hx, hy,-hz),( hx, hy, hz)]),
            ((-1,0,0), [(-hx,-hy,-hz),(-hx,-hy, hz),(-hx, hy, hz),(-hx, hy,-hz)]),
            ((0,1,0),  [(-hx, hy, hz),( hx, hy, hz),( hx, hy,-hz),(-hx, hy,-hz)]),
            ((0,-1,0), [(-hx,-hy,-hz),( hx,-hy,-hz),( hx,-hy, hz),(-hx,-hy, hz)]),
        ]
        uvs = [(0,1),(1,1),(1,0),(0,0)]
        for nrm, verts in faces:
            b = len(p["pos"])
            for (vx,vy,vz), uv in zip(verts, uvs):
                p["pos"].append((cx+vx, cy+vy, cz+vz)); p["nrm"].append(nrm); p["uv"].append(uv)
            p["idx"].extend([b, b+1, b+2, b, b+2, b+3])

    def add_pillar(self, mat_idx, p0, p1, r=0.042):
        # Angled structural A/B/C roof pillar bar connecting p0 -> p1
        dx, dy, dz = p1[0]-p0[0], p1[1]-p0[1], p1[2]-p0[2]
        L = math.sqrt(dx*dx + dy*dy + dz*dz)
        if L < 1e-4: return
        ux, uy, uz = dx/L, dy/L, dz/L
        # Perpendicular axes
        ax, ay, az = (1,0,0) if abs(ux) < 0.8 else (0,0,1)
        t1x = uy*az - uz*ay; t1y = uz*ax - ux*az; t1z = ux*ay - uy*ax
        tl = math.sqrt(t1x*t1x + t1y*t1y + t1z*t1z) + 1e-6
        t1 = (t1x/tl, t1y/tl, t1z/tl)
        t2 = (uy*t1[2] - uz*t1[1], uz*t1[0] - ux*t1[2], ux*t1[1] - uy*t1[0])
        rings = []
        for pt in (p0, p1):
            ring = []
            for k in range(6):
                a = k * math.pi / 3.0
                ca, sa = math.cos(a)*r, math.sin(a)*r
                ring.append((pt[0] + ca*t1[0] + sa*t2[0], pt[1] + ca*t1[1] + sa*t2[1], pt[2] + ca*t1[2] + sa*t2[2]))
            rings.append(ring)
        self.add_loft(mat_idx, rings, cap_start=True, cap_end=True)

    def add_wheel(self, tire_mat, rim_mat, rotor_mat, cx, cy, cz, radius, width, segs=24):
        p = self._p(tire_mat)
        hw = width * 0.5
        sign = 1.0 if cx > 0 else -1.0
        b = len(p["pos"])
        # Rounded sidewall tire tread profile (4 rings across width!)
        profile = [(-hw, radius*0.92), (-hw*0.78, radius), (hw*0.78, radius), (hw, radius*0.92)]
        for rx_off, rr in profile:
            for i in range(segs):
                a = 2.0 * math.pi * i / segs
                ca, sa = math.cos(a), math.sin(a)
                p["pos"].append((cx + rx_off, cy + ca * rr, cz + sa * rr))
                p["nrm"].append((0.0, ca, sa))
                p["uv"].append((i / segs, (rx_off + hw) / width))
        for ri in range(len(profile) - 1):
            r0 = b + ri * segs; r1 = b + (ri + 1) * segs
            for i in range(segs):
                inext = (i + 1) % segs
                p["idx"].extend([r0+i, r1+i, r1+inext, r0+i, r1+inext, r0+inext])
        # Sidewall discs
        for side in (-1.0, 1.0):
            ci = len(p["pos"]); p["pos"].append((cx + side*hw, cy, cz)); p["nrm"].append((side,0,0)); p["uv"].append((0.5,0.5))
            rb = len(p["pos"])
            for i in range(segs):
                a = 2.0 * math.pi * i / segs
                p["pos"].append((cx + side*hw, cy + math.cos(a)*radius*0.92, cz + math.sin(a)*radius*0.92))
                p["nrm"].append((side,0,0)); p["uv"].append((0.5+0.5*math.cos(a), 0.5+0.5*math.sin(a)))
            for i in range(segs):
                inext = (i + 1) % segs
                if side > 0: p["idx"].extend([ci, rb+i, rb+inext])
                else:        p["idx"].extend([ci, rb+inext, rb+i])
        # Brake rotor disc slightly recessed
        pr = self._p(rotor_mat)
        rot_r = radius * 0.48; rot_x = cx + sign * (hw * 0.55)
        ci = len(pr["pos"]); pr["pos"].append((rot_x, cy, cz)); pr["nrm"].append((sign,0,0)); pr["uv"].append((0.5,0.5))
        rb = len(pr["pos"])
        for i in range(16):
            a = 2.0 * math.pi * i / 16
            pr["pos"].append((rot_x, cy + math.cos(a)*rot_r, cz + math.sin(a)*rot_r))
            pr["nrm"].append((sign,0,0)); pr["uv"].append((0.5,0.5))
        for i in range(16):
            inext = (i + 1) % 16
            if sign > 0: pr["idx"].extend([ci, rb+i, rb+inext])
            else:        pr["idx"].extend([ci, rb+inext, rb+i])
        # Outer alloy rim ring + hub + 5 clean sculpted spokes
        rim_r = radius * 0.64; rim_x = cx + sign * (hw * 0.92)
        self.add_box(rim_mat, rim_x, cy, cz, 0.05, radius*0.24, radius*0.24)
        for s in range(5):
            a = 2.0 * math.pi * s / 5.0
            ca, sa = math.cos(a), math.sin(a)
            p0 = (rim_x, cy, cz)
            p1 = (rim_x, cy + ca * rim_r, cz + sa * rim_r)
            self.add_pillar(rim_mat, p0, p1, r=radius*0.065)
        # Outer alloy rim lip ring
        for i in range(16):
            a0 = 2.0 * math.pi * i / 16; a1 = 2.0 * math.pi * ((i+1)%16) / 16
            p0 = (rim_x, cy + math.cos(a0)*rim_r, cz + math.sin(a0)*rim_r)
            p1 = (rim_x, cy + math.cos(a1)*rim_r, cz + math.sin(a1)*rim_r)
            self.add_pillar(rim_mat, p0, p1, r=radius*0.045)

    def save(self, path):
        blob = bytearray(); bvs = []; accs = []; gltf_prims = []
        def append_buf(raw, target):
            while len(blob) % 4: blob.append(0)
            off = len(blob); blob.extend(raw)
            bv_i = len(bvs); bvs.append({"buffer": 0, "byteOffset": off, "byteLength": len(raw), "target": target})
            return bv_i
        for mi, p in self.prims.items():
            if not p["idx"]: continue
            n = len(p["pos"])
            xs = [v[0] for v in p["pos"]]; ys = [v[1] for v in p["pos"]]; zs = [v[2] for v in p["pos"]]
            p_raw = struct.pack(f"<{n*3}f", *[c for v in p["pos"] for c in v])
            n_raw = struct.pack(f"<{n*3}f", *[c for v in p["nrm"] for c in v])
            u_raw = struct.pack(f"<{n*2}f", *[c for v in p["uv"]  for c in v])
            i_raw = struct.pack(f"<{len(p['idx'])}I", *p["idx"])
            a_p = len(accs); accs.append({"bufferView": append_buf(p_raw, 34962), "componentType": 5126, "count": n, "type": "VEC3", "min": [min(xs),min(ys),min(zs)], "max": [max(xs),max(ys),max(zs)]})
            a_n = len(accs); accs.append({"bufferView": append_buf(n_raw, 34962), "componentType": 5126, "count": n, "type": "VEC3"})
            a_u = len(accs); accs.append({"bufferView": append_buf(u_raw, 34962), "componentType": 5126, "count": n, "type": "VEC2"})
            a_i = len(accs); accs.append({"bufferView": append_buf(i_raw, 34963), "componentType": 5125, "count": len(p["idx"]), "type": "SCALAR"})
            gltf_prims.append({"attributes": {"POSITION": a_p, "NORMAL": a_n, "TEXCOORD_0": a_u}, "indices": a_i, "material": mi})
        while len(blob) % 4: blob.append(0)
        gltf = {
            "asset": {"version": "2.0", "generator": "GtaDinoPokemonXbox v3.0 Multi-Material Cars"},
            "scene": 0, "scenes": [{"nodes": [0]}],
            "nodes": [{"name": "CarRoot", "mesh": 0}],
            "meshes": [{"name": "CarMesh", "primitives": gltf_prims}],
            "materials": self.materials,
            "accessors": accs, "bufferViews": bvs,
            "buffers": [{"byteLength": len(blob)}],
        }
        jb = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
        while len(jb) % 4: jb += b" "
        tot = 12 + 8 + len(jb) + 8 + len(blob)
        with open(path, "wb") as f:
            f.write(struct.pack("<III", 0x46546C67, 2, tot))
            f.write(struct.pack("<II", len(jb), 0x4E4F534A)); f.write(jb)
            f.write(struct.pack("<II", len(blob), 0x004E4942)); f.write(blob)

def make_lower_ring(z, y_bot, y_belt, w_bot, w_belt):
    # Sculpted lower body cross-section (stops cleanly at waistline y_belt so greenhouse glass is 100% visible!)
    ym = y_bot + (y_belt - y_bot) * 0.52
    wm = w_belt * 1.035  # subtle muscular door flare
    return [
        (-w_bot,  y_bot,  z),
        ( w_bot,  y_bot,  z),
        ( wm,     ym,     z),
        ( w_belt, y_belt, z),
        ( w_belt*0.62, y_belt + 0.03, z),
        (-w_belt*0.62, y_belt + 0.03, z),
        (-w_belt, y_belt, z),
        (-wm,     ym,     z),
    ]

def make_greenhouse_ring(z, y_belt, y_top, w_belt, w_top):
    ym = (y_belt + y_top) * 0.5
    wm = (w_belt + w_top) * 0.52
    return [
        (-w_belt, y_belt, z),
        ( w_belt, y_belt, z),
        ( wm,     ym,     z),
        ( w_top,  y_top,  z),
        (-w_top,  y_top,  z),
        (-wm,     ym,     z),
    ]

def build_v30_car(out_name, lower_secs, cabin_z0, cabin_z1, roof_z0, roof_z1, y_belt, y_roof, w_belt, w_roof,
                  wheels, wheel_r, wheel_w, is_police=False, has_spoiler=False, has_roof_rails=False, has_bed_liner=False):
    b = GlbBuilder()
    # IMPORTANT: BodyPaint is the ONLY material multiplied by runtime bodyColor tint!
    m_paint    = b.add_material("BodyPaint",    [0.92, 0.93, 0.95, 1.0], metallic=0.42, roughness=0.22)
    m_dark     = b.add_material("DarkTrim",     [0.08, 0.085, 0.095, 1.0], metallic=0.20, roughness=0.58)
    m_interior = b.add_material("InteriorDark", [0.11, 0.115, 0.125, 1.0], metallic=0.05, roughness=0.82)
    m_glass    = b.add_material("TintedGlass",  [0.07, 0.11, 0.15, 0.64], metallic=0.25, roughness=0.05, alpha_blend=True)
    m_chrome   = b.add_material("ChromeTrim",   [0.88, 0.90, 0.93, 1.0], metallic=0.94, roughness=0.14)
    m_tire     = b.add_material("RubberTire",   [0.07, 0.07, 0.075, 1.0], metallic=0.02, roughness=0.88)
    m_rotor    = b.add_material("BrakeRotor",   [0.52, 0.54, 0.56, 1.0], metallic=0.85, roughness=0.35)
    m_head     = b.add_material("HeadLED",      [1.00, 0.98, 0.92, 1.0], metallic=0.10, roughness=0.08, emissive=[0.95, 0.93, 0.85])
    m_tail     = b.add_material("TailLED",      [0.96, 0.06, 0.05, 1.0], metallic=0.10, roughness=0.12, emissive=[0.92, 0.06, 0.04])
    m_plate    = b.add_material("LicensePlate", [0.92, 0.94, 0.96, 1.0], metallic=0.08, roughness=0.38)
    m_white    = b.add_material("PoliceWhite",  [0.95, 0.96, 0.98, 1.0], metallic=0.45, roughness=0.22)
    m_redbar   = b.add_material("SirenRed",     [1.00, 0.05, 0.05, 1.0], metallic=0.15, roughness=0.12, emissive=[1.0, 0.05, 0.05])
    m_bluebar  = b.add_material("SirenBlue",    [0.06, 0.40, 1.00, 1.0], metallic=0.15, roughness=0.12, emissive=[0.06, 0.38, 1.0])

    body_mat = m_dark if is_police else m_paint

    # 1. Sculpted Lower Body Loft (stops cleanly at waistline!)
    b.add_loft(body_mat, [make_lower_ring(*s) for s in lower_secs], cap_start=True, cap_end=True)

    # 2. Visible Cabin Interior (seats, headrests, dashboard, steering wheel) inside the greenhouse!
    cz_mid = (cabin_z0 + cabin_z1) * 0.5
    b.add_box(m_interior, 0.0, y_belt + 0.06, cabin_z1 - 0.25, w_belt * 1.48, 0.24, 0.38)  # dashboard
    b.add_box(m_dark,    -w_belt * 0.38, y_belt + 0.16, cabin_z1 - 0.45, 0.26, 0.26, 0.06)  # steering wheel
    for sx in (-0.36, 0.36):
        b.add_box(m_interior, sx * w_belt, y_belt + 0.16, cz_mid - 0.08, 0.44, 0.40, 0.18)  # front seat backs
        b.add_box(m_interior, sx * w_belt, y_belt + 0.38, cz_mid - 0.12, 0.22, 0.14, 0.12)  # headrests
    if (cabin_z1 - cabin_z0) > 1.65:
        b.add_box(m_interior, 0.0, y_belt + 0.14, cabin_z0 + 0.32, w_belt * 1.38, 0.36, 0.22)  # rear bench

    # 3. Painted Roof Cap + Structural A/B/C Pillars!
    roof_mat = m_white if is_police else body_mat
    roof_len = max(0.45, roof_z1 - roof_z0)
    roof_cz = (roof_z0 + roof_z1) * 0.5
    b.add_box(roof_mat, 0.0, y_roof, roof_cz, w_roof * 2.02, 0.065, roof_len)
    for sx in (-1.0, 1.0):
        # A-pillar (front windshield frame)
        b.add_pillar(body_mat, (sx * w_belt * 0.92, y_belt, cabin_z1), (sx * w_roof * 0.96, y_roof - 0.01, roof_z1), r=0.044)
        # C-pillar (rear window frame)
        b.add_pillar(body_mat, (sx * w_belt * 0.92, y_belt, cabin_z0), (sx * w_roof * 0.96, y_roof - 0.01, roof_z0), r=0.052)
        # B-pillar (center door divider)
        if (cabin_z1 - cabin_z0) > 1.55:
            b.add_pillar(m_dark, (sx * w_belt * 0.93, y_belt, cz_mid), (sx * w_roof * 0.97, y_roof - 0.01, cz_mid), r=0.036)

    # 4. REAL Reflective Transparent Tinted Glass Greenhouse (windshield, side windows, rear glass!)
    g_rings = [
        make_greenhouse_ring(cabin_z0 + 0.02, y_belt, y_belt + 0.06, w_belt * 0.90, w_belt * 0.86),
        make_greenhouse_ring(roof_z0,         y_belt, y_roof - 0.02, w_belt * 0.91, w_roof * 0.94),
        make_greenhouse_ring(roof_z1,         y_belt, y_roof - 0.02, w_belt * 0.91, w_roof * 0.94),
        make_greenhouse_ring(cabin_z1 - 0.02, y_belt, y_belt + 0.06, w_belt * 0.90, w_belt * 0.86),
    ]
    b.add_loft(m_glass, g_rings, cap_start=True, cap_end=True)

    # 5. Front Grille, Chrome Slats, LED Headlights, Taillights, License Plates, Mirrors & Door Handles
    front_s = lower_secs[-1]; rear_s = lower_secs[0]
    fz, fy_bot, fy_belt, fw = front_s[0], front_s[1], front_s[2], front_s[4]
    rz, ry_bot, ry_belt, rw = rear_s[0],  rear_s[1],  rear_s[2],  rear_s[4]

    # Front bumper lower splitter + grille surround + 3 chrome slats
    b.add_box(m_dark, 0.0, fy_bot + 0.08, fz + 0.03, fw * 1.88, 0.14, 0.12)
    b.add_box(m_dark, 0.0, fy_belt * 0.72, fz + 0.03, fw * 1.06, 0.24, 0.07)
    for dy in (-0.06, 0.0, 0.06):
        b.add_box(m_chrome, 0.0, fy_belt * 0.72 + dy, fz + 0.06, fw * 0.94, 0.022, 0.03)
    # Front & Rear License Plates
    b.add_box(m_plate, 0.0, fy_bot + 0.20, fz + 0.07, 0.34, 0.16, 0.02)
    b.add_box(m_plate, 0.0, ry_bot + 0.28, rz - 0.06, 0.34, 0.16, 0.02)
    # Headlights + Taillights + Side Mirrors + Door Handles
    for sx in (-1.0, 1.0):
        # Dark recessed headlight housing + glowing LED DRL bar
        b.add_box(m_dark, sx * fw * 0.72, fy_belt * 0.86, fz + 0.01, 0.42, 0.14, 0.08)
        b.add_box(m_head, sx * fw * 0.72, fy_belt * 0.86, fz + 0.04, 0.36, 0.09, 0.05)
        # Recessed wrap-around red LED taillights
        b.add_box(m_dark, sx * rw * 0.70, ry_belt * 0.88, rz - 0.01, 0.48, 0.15, 0.08)
        b.add_box(m_tail, sx * rw * 0.70, ry_belt * 0.88, rz - 0.04, 0.42, 0.10, 0.05)
        # Side mirrors on stalks
        b.add_box(m_dark,   sx * (w_belt + 0.05), y_belt + 0.04, cabin_z1 - 0.28, 0.10, 0.04, 0.06)
        b.add_box(body_mat, sx * (w_belt + 0.14), y_belt + 0.08, cabin_z1 - 0.30, 0.18, 0.10, 0.14)
        # Chrome door handles
        b.add_box(m_chrome, sx * (w_belt + 0.03), y_belt - 0.10, cz_mid + 0.12, 0.04, 0.04, 0.16)
        if (cabin_z1 - cabin_z0) > 1.55:
            b.add_box(m_chrome, sx * (w_belt + 0.03), y_belt - 0.10, cz_mid - 0.62, 0.04, 0.04, 0.16)
    # Rear bumper diffuser + dual chrome exhaust tips
    b.add_box(m_dark, 0.0, ry_bot + 0.09, rz - 0.03, rw * 1.65, 0.16, 0.10)
    for sx in (-0.56, 0.56):
        b.add_box(m_chrome, sx, ry_bot + 0.08, rz - 0.08, 0.13, 0.09, 0.12)

    if is_police:
        b.add_box(m_white, 0.0, y_belt * 0.68, cz_mid, w_belt * 2.04, y_belt * 0.58, (cabin_z1 - cabin_z0) * 0.85)
        # Heavy push bumper
        b.add_box(m_dark, -0.46, fy_bot + 0.36, fz + 0.16, 0.09, 0.52, 0.14)
        b.add_box(m_dark,  0.46, fy_bot + 0.36, fz + 0.16, 0.09, 0.52, 0.14)
        b.add_box(m_dark,  0.00, fy_bot + 0.48, fz + 0.18, 1.02, 0.08, 0.09)
        b.add_box(m_dark,  0.00, fy_bot + 0.22, fz + 0.18, 1.02, 0.08, 0.09)
        # Roof LED lightbar
        b.add_box(m_dark,    0.00, y_roof + 0.06, roof_cz + 0.10, 1.18, 0.07, 0.22)
        b.add_box(m_redbar, -0.32, y_roof + 0.10, roof_cz + 0.10, 0.46, 0.09, 0.20)
        b.add_box(m_bluebar, 0.32, y_roof + 0.10, roof_cz + 0.10, 0.46, 0.09, 0.20)

    if has_spoiler:
        b.add_box(m_dark,  0.00, ry_belt + 0.18, rz + 0.16, rw * 1.76, 0.05, 0.22)
        b.add_box(m_dark, -0.54, ry_belt + 0.09, rz + 0.16, 0.06, 0.16, 0.14)
        b.add_box(m_dark,  0.54, ry_belt + 0.09, rz + 0.16, 0.06, 0.16, 0.14)

    if has_roof_rails:
        for sx in (-w_roof * 0.82, w_roof * 0.82):
            b.add_box(m_chrome, sx, y_roof + 0.06, roof_cz, 0.05, 0.05, roof_len * 0.92)

    if has_bed_liner:
        b.add_box(m_dark, 0.0, y_belt - 0.06, -1.48, 1.66, 0.08, 1.68)

    # 6. Four 24-segment rounded tires + brake rotors + 5-spoke silver alloy rims!
    for (wx, wz) in wheels:
        b.add_wheel(m_tire, m_chrome, m_rotor, wx, wheel_r, wz, wheel_r, wheel_w, segs=24)

    out_path = os.path.join(OUT_DIR, out_name)
    b.save(out_path)
    print(f"Saved v3.0 Multi-Material {out_name}: {os.path.getsize(out_path)//1024} KB")

# 1. Sedan
build_v30_car("car_sedan.glb",
    lower_secs=[(-2.24,0.24,0.88,0.82,0.90), (-1.80,0.21,0.94,0.90,0.96), (-0.80,0.21,0.94,0.92,0.98),
                ( 0.85,0.21,0.92,0.92,0.97), ( 1.68,0.21,0.84,0.90,0.95), ( 2.24,0.24,0.68,0.80,0.88)],
    cabin_z0=-1.32, cabin_z1=0.92, roof_z0=-0.76, roof_z1=0.38, y_belt=0.93, y_roof=1.44, w_belt=0.96, w_roof=0.72,
    wheels=[(-0.90,1.36),(0.90,1.36),(-0.90,-1.36),(0.90,-1.36)], wheel_r=0.36, wheel_w=0.25)

# 2. Muscle Car
build_v30_car("car_muscle.glb",
    lower_secs=[(-2.30,0.21,0.90,0.90,0.98), (-1.78,0.19,0.95,0.96,1.04), (-0.70,0.19,0.95,0.96,1.03),
                ( 0.85,0.19,0.93,0.96,1.02), ( 1.74,0.19,0.88,0.95,1.01), ( 2.34,0.22,0.72,0.86,0.94)],
    cabin_z0=-1.26, cabin_z1=0.86, roof_z0=-0.62, roof_z1=0.28, y_belt=0.94, y_roof=1.36, w_belt=1.01, w_roof=0.74,
    wheels=[(-0.95,1.40),(0.95,1.40),(-0.96,-1.36),(0.96,-1.36)], wheel_r=0.37, wheel_w=0.28, has_spoiler=True)

# 3. SUV
build_v30_car("car_suv.glb",
    lower_secs=[(-2.32,0.34,1.08,0.92,1.02), (-1.85,0.32,1.12,0.98,1.06), (-0.50,0.32,1.12,0.98,1.06),
                ( 0.92,0.32,1.10,0.98,1.05), ( 1.76,0.32,1.02,0.95,1.02), ( 2.32,0.34,0.84,0.88,0.96)],
    cabin_z0=-2.08, cabin_z1=0.98, roof_z0=-1.82, roof_z1=0.45, y_belt=1.11, y_roof=1.80, w_belt=1.04, w_roof=0.82,
    wheels=[(-0.96,1.44),(0.96,1.44),(-0.96,-1.44),(0.96,-1.44)], wheel_r=0.44, wheel_w=0.29, has_roof_rails=True)

# 4. Pickup Truck
build_v30_car("car_pickup.glb",
    lower_secs=[(-2.48,0.38,1.10,0.94,1.04), (-1.80,0.36,1.12,0.98,1.06), (-0.55,0.36,1.12,0.98,1.06),
                ( 0.98,0.36,1.10,0.98,1.06), ( 1.85,0.36,1.04,0.96,1.04), ( 2.46,0.38,0.88,0.90,0.98)],
    cabin_z0=-0.52, cabin_z1=1.02, roof_z0=-0.42, roof_z1=0.52, y_belt=1.11, y_roof=1.84, w_belt=1.04, w_roof=0.82,
    wheels=[(-0.98,1.56),(0.98,1.56),(-0.98,-1.52),(0.98,-1.52)], wheel_r=0.46, wheel_w=0.31, has_bed_liner=True)

# 5. Sports Concept Coupe
build_v30_car("car_concept.glb",
    lower_secs=[(-2.26,0.16,0.82,0.92,1.02), (-1.75,0.15,0.86,0.98,1.06), (-0.60,0.15,0.86,0.98,1.06),
                ( 0.85,0.15,0.82,0.98,1.05), ( 1.72,0.15,0.72,0.94,1.01), ( 2.30,0.17,0.56,0.84,0.92)],
    cabin_z0=-1.18, cabin_z1=0.82, roof_z0=-0.58, roof_z1=0.22, y_belt=0.85, y_roof=1.22, w_belt=1.03, w_roof=0.70,
    wheels=[(-0.98,1.38),(0.98,1.38),(-0.99,-1.34),(0.99,-1.34)], wheel_r=0.36, wheel_w=0.30, has_spoiler=True)

# 6. OKC Police Interceptor
build_v30_car("car_police.glb",
    lower_secs=[(-2.28,0.24,0.90,0.86,0.94), (-1.82,0.22,0.96,0.94,1.00), (-0.75,0.22,0.96,0.95,1.01),
                ( 0.88,0.22,0.94,0.95,1.00), ( 1.72,0.22,0.86,0.92,0.98), ( 2.28,0.24,0.70,0.84,0.92)],
    cabin_z0=-1.36, cabin_z1=0.94, roof_z0=-0.82, roof_z1=0.40, y_belt=0.95, y_roof=1.46, w_belt=0.99, w_roof=0.74,
    wheels=[(-0.92,1.40),(0.92,1.40),(-0.92,-1.38),(0.92,-1.38)], wheel_r=0.38, wheel_w=0.26, is_police=True)
