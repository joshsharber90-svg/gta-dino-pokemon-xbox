#!/usr/bin/env python3
"""Generate 5 sculpted, subdivided, modern 3D vehicle GLBs for GTA Dinosaur Pokemon v2.5.0:
  - car_sedan.glb   (Modern Daily 4-Door Fastback Sedan)
  - car_muscle.glb  (Modern Widebody Muscle Car)
  - car_suv.glb     (Modern Full-Size SUV)
  - car_pickup.glb  (Modern Oklahoma Crew-Cab Pickup Truck)
  - car_police.glb  (Modern OKC Police Interceptor Cruiser)
Every mesh is smoothly lofted & subdivided so GPU exact-point-of-impact crumple deformation bends real curved sheet metal!
"""
import json, math, os, struct

OUT_DIR = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets", "models")

class GlbBuilder:
    def __init__(self):
        self.materials = []
        self.prims = {}  # mat_idx -> {'pos':[], 'nrm':[], 'uv':[], 'idx':[]}

    def add_material(self, name, base_color, metallic=0.0, roughness=0.5, emissive=None):
        mat = {
            "name": name,
            "pbrMetallicRoughness": {
                "baseColorFactor": list(base_color),
                "metallicFactor": float(metallic),
                "roughnessFactor": float(roughness),
            },
            "doubleSided": False,
        }
        if emissive:
            mat["emissiveFactor"] = list(emissive)
        idx = len(self.materials)
        self.materials.append(mat)
        self.prims[idx] = {"pos": [], "nrm": [], "uv": [], "idx": []}
        return idx

    def _p(self, mat_idx):
        return self.prims[mat_idx]

    def add_loft(self, mat_idx, rings, cap_start=True, cap_end=True, smooth=True):
        """Loft a list of closed 3D rings [(x,y,z), ...] with identical vertex count."""
        p = self._p(mat_idx)
        n_rings = len(rings)
        m = len(rings[0])
        base = len(p["pos"])
        # Compute smooth normals per ring vertex
        grid_nrm = [[(0.0, 1.0, 0.0) for _ in range(m)] for _ in range(n_rings)]
        for ri in range(n_rings):
            for vi in range(m):
                pt = rings[ri][vi]
                p_prev = rings[ri][(vi - 1) % m]
                p_next = rings[ri][(vi + 1) % m]
                tx = p_next[0] - p_prev[0]
                ty = p_next[1] - p_prev[1]
                tz = p_next[2] - p_prev[2]
                r0 = rings[max(0, ri - 1)][vi]
                r1 = rings[min(n_rings - 1, ri + 1)][vi]
                sx = r1[0] - r0[0]
                sy = r1[1] - r0[1]
                sz = r1[2] - r0[2]
                # Cross product (tangent_ring x tangent_long)
                nx = ty * sz - tz * sy
                ny = tz * sx - tx * sz
                nz = tx * sy - ty * sx
                l = math.sqrt(nx*nx + ny*ny + nz*nz)
                if l < 1e-6:
                    nx, ny, nz = 0.0, 1.0, 0.0
                else:
                    nx, ny, nz = nx/l, ny/l, nz/l
                grid_nrm[ri][vi] = (nx, ny, nz)

        for ri in range(n_rings):
            v_coord = ri / max(1, n_rings - 1)
            for vi in range(m):
                u_coord = vi / float(m)
                p["pos"].append(rings[ri][vi])
                p["nrm"].append(grid_nrm[ri][vi])
                p["uv"].append((u_coord, v_coord))

        for ri in range(n_rings - 1):
            for vi in range(m):
                vn = (vi + 1) % m
                a = base + ri * m + vi
                b = base + ri * m + vn
                c = base + (ri + 1) * m + vn
                d = base + (ri + 1) * m + vi
                p["idx"].extend([a, b, c, a, c, d])

        if cap_start:
            ring = rings[0]
            cx = sum(q[0] for q in ring) / m
            cy = sum(q[1] for q in ring) / m
            cz = sum(q[2] for q in ring) / m
            c_idx = len(p["pos"])
            p["pos"].append((cx, cy, cz))
            p["nrm"].append((0.0, 0.0, -1.0))
            p["uv"].append((0.5, 0.5))
            ring_base = len(p["pos"])
            for vi in range(m):
                p["pos"].append(ring[vi])
                p["nrm"].append((0.0, 0.0, -1.0))
                p["uv"].append((0.5, 0.5))
            for vi in range(m):
                vn = (vi + 1) % m
                p["idx"].extend([c_idx, ring_base + vn, ring_base + vi])

        if cap_end:
            ring = rings[-1]
            cx = sum(q[0] for q in ring) / m
            cy = sum(q[1] for q in ring) / m
            cz = sum(q[2] for q in ring) / m
            c_idx = len(p["pos"])
            p["pos"].append((cx, cy, cz))
            p["nrm"].append((0.0, 0.0, 1.0))
            p["uv"].append((0.5, 0.5))
            ring_base = len(p["pos"])
            for vi in range(m):
                p["pos"].append(ring[vi])
                p["nrm"].append((0.0, 0.0, 1.0))
                p["uv"].append((0.5, 0.5))
            for vi in range(m):
                vn = (vi + 1) % m
                p["idx"].extend([c_idx, ring_base + vi, ring_base + vn])

    def add_box(self, mat_idx, cx, cy, cz, sx, sy, sz, bevel=0.0):
        """Subdivided beveled box (2x2x2 subdivisions so GPU crumple bends it smoothly)."""
        hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
        p = self._p(mat_idx)
        faces = [
            (( 0, 0, 1), (1,0,0), (0,1,0)),
            (( 0, 0,-1), (-1,0,0),(0,1,0)),
            (( 1, 0, 0), (0,0,-1),(0,1,0)),
            ((-1, 0, 0), (0,0,1), (0,1,0)),
            (( 0, 1, 0), (1,0,0), (0,0,-1)),
            (( 0,-1, 0), (1,0,0), (0,0,1)),
        ]
        segs = 2
        for nrm, ux, uy in faces:
            base = len(p["pos"])
            for iy in range(segs + 1):
                fy = (iy / segs) * 2.0 - 1.0
                for ix in range(segs + 1):
                    fx = (ix / segs) * 2.0 - 1.0
                    px = cx + (nrm[0] + ux[0]*fx + uy[0]*fy) * hx
                    py = cy + (nrm[1] + ux[1]*fx + uy[1]*fy) * hy
                    pz = cz + (nrm[2] + ux[2]*fx + uy[2]*fy) * hz
                    p["pos"].append((px, py, pz))
                    p["nrm"].append(nrm)
                    p["uv"].append((ix/segs, iy/segs))
            for iy in range(segs):
                for ix in range(segs):
                    a = base + iy*(segs+1) + ix
                    b = a + 1
                    c = a + (segs+1) + 1
                    d = a + (segs+1)
                    p["idx"].extend([a, b, c, a, c, d])

    def add_wheel(self, tire_mat, rim_mat, cx, cy, cz, radius, width, segs=20):
        """Real 20-segment cylindrical tire + recessed 5-spoke metallic alloy rim!"""
        hw = width * 0.5
        # Tire cylinder along X axis
        p = self._p(tire_mat)
        # Outer tread + chamfered sidewalls
        profile = [
            (-hw, radius * 0.62),
            (-hw, radius * 0.90),
            (-hw * 0.86, radius),
            ( hw * 0.86, radius),
            ( hw, radius * 0.90),
            ( hw, radius * 0.62),
        ]
        base = len(p["pos"])
        for pi_idx, (ox, rr) in enumerate(profile):
            for si in range(segs):
                ang = (si / segs) * 2.0 * math.pi
                py = cy + math.cos(ang) * rr
                pz = cz + math.sin(ang) * rr
                px = cx + ox
                if pi_idx in (0, 1):
                    nx, ny, nz = -0.8, math.cos(ang)*0.6, math.sin(ang)*0.6
                elif pi_idx in (4, 5):
                    nx, ny, nz = 0.8, math.cos(ang)*0.6, math.sin(ang)*0.6
                else:
                    nx, ny, nz = 0.0, math.cos(ang), math.sin(ang)
                l = math.sqrt(nx*nx + ny*ny + nz*nz)
                p["pos"].append((px, py, pz))
                p["nrm"].append((nx/l, ny/l, nz/l))
                p["uv"].append((si/segs, pi_idx / 5.0))
        for pi_idx in range(len(profile) - 1):
            for si in range(segs):
                sn = (si + 1) % segs
                a = base + pi_idx * segs + si
                b = base + pi_idx * segs + sn
                c = base + (pi_idx + 1) * segs + sn
                d = base + (pi_idx + 1) * segs + si
                p["idx"].extend([a, b, c, a, c, d])

        # Alloy rim dish + 5 spokes on outer face
        sign = 1.0 if cx >= 0 else -1.0
        pr = self._p(rim_mat)
        rim_r = radius * 0.64
        rim_x = cx + sign * (hw * 0.78)
        hub_x = cx + sign * (hw * 0.90)
        # Rim disc
        c_idx = len(pr["pos"])
        pr["pos"].append((hub_x, cy, cz))
        pr["nrm"].append((sign, 0.0, 0.0))
        pr["uv"].append((0.5, 0.5))
        r_base = len(pr["pos"])
        for si in range(segs):
            ang = (si / segs) * 2.0 * math.pi
            pr["pos"].append((rim_x, cy + math.cos(ang) * rim_r, cz + math.sin(ang) * rim_r))
            pr["nrm"].append((sign * 0.9, math.cos(ang) * 0.3, math.sin(ang) * 0.3))
            pr["uv"].append((0.5 + 0.5*math.cos(ang), 0.5 + 0.5*math.sin(ang)))
        for si in range(segs):
            sn = (si + 1) % segs
            if sign > 0:
                pr["idx"].extend([c_idx, r_base + sn, r_base + si])
            else:
                pr["idx"].extend([c_idx, r_base + si, r_base + sn])
        # 5 sculptural alloy spokes
        for sp in range(5):
            ang = (sp / 5.0) * 2.0 * math.pi
            sy_c = cy + math.cos(ang) * (rim_r * 0.52)
            sz_c = cz + math.sin(ang) * (rim_r * 0.52)
            self.add_box(rim_mat, cx + sign * (hw * 0.88), sy_c, sz_c, 0.05, 0.07 + abs(math.cos(ang))*rim_r*0.75, 0.07 + abs(math.sin(ang))*rim_r*0.75)

    def save(self, path):
        bin_chunks = []
        buffer_views = []
        accessors = []
        gltf_prims = []

        def append_buf(raw, target):
            while len(raw) % 4 != 0:
                raw += b"\x00"
            offset = sum(len(c) for c in bin_chunks)
            bin_chunks.append(raw)
            bv_idx = len(buffer_views)
            buffer_views.append({"buffer": 0, "byteOffset": offset, "byteLength": len(raw), "target": target})
            return bv_idx

        for mat_idx, p in self.prims.items():
            if not p["idx"]:
                continue
            pos_raw = b"".join(struct.pack("<fff", *v) for v in p["pos"])
            nrm_raw = b"".join(struct.pack("<fff", *v) for v in p["nrm"])
            uv_raw  = b"".join(struct.pack("<ff",  *v) for v in p["uv"])
            idx_raw = b"".join(struct.pack("<I", i) for i in p["idx"])

            bv_pos = append_buf(pos_raw, 34962)
            bv_nrm = append_buf(nrm_raw, 34962)
            bv_uv  = append_buf(uv_raw,  34962)
            bv_idx = append_buf(idx_raw, 34963)

            xs = [v[0] for v in p["pos"]]
            ys = [v[1] for v in p["pos"]]
            zs = [v[2] for v in p["pos"]]
            n_v = len(p["pos"])

            acc_pos = len(accessors)
            accessors.append({"bufferView": bv_pos, "componentType": 5126, "count": n_v, "type": "VEC3",
                              "min": [min(xs), min(ys), min(zs)], "max": [max(xs), max(ys), max(zs)]})
            acc_nrm = len(accessors)
            accessors.append({"bufferView": bv_nrm, "componentType": 5126, "count": n_v, "type": "VEC3"})
            acc_uv = len(accessors)
            accessors.append({"bufferView": bv_uv, "componentType": 5126, "count": n_v, "type": "VEC2"})
            acc_idx = len(accessors)
            accessors.append({"bufferView": bv_idx, "componentType": 5125, "count": len(p["idx"]), "type": "SCALAR"})

            gltf_prims.append({
                "attributes": {"POSITION": acc_pos, "NORMAL": acc_nrm, "TEXCOORD_0": acc_uv},
                "indices": acc_idx,
                "material": mat_idx,
            })

        bin_data = b"".join(bin_chunks)
        gltf = {
            "asset": {"version": "2.0", "generator": "GTA-Dino-Pokemon v2.5 Modern Car Sculptor"},
            "scene": 0,
            "scenes": [{"nodes": [0]}],
            "nodes": [{"name": "CarRoot", "mesh": 0}],
            "meshes": [{"name": "CarMesh", "primitives": gltf_prims}],
            "materials": self.materials,
            "bufferViews": buffer_views,
            "accessors": accessors,
            "buffers": [{"byteLength": len(bin_data)}],
        }
        j_bytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
        while len(j_bytes) % 4 != 0:
            j_bytes += b" "
        total_len = 12 + 8 + len(j_bytes) + 8 + len(bin_data)
        with open(path, "wb") as f:
            f.write(struct.pack("<III", 0x46546C67, 2, total_len))
            f.write(struct.pack("<II", len(j_bytes), 0x4E4F534A))
            f.write(j_bytes)
            f.write(struct.pack("<II", len(bin_data), 0x004E4942))
            f.write(bin_data)


def make_body_ring(z, y_bot, y_belt, y_top, w_bot, w_belt, w_top):
    """Smooth 12-point contoured car cross-section ring (CCW looking from +Z -> outward normals)."""
    # Rounded beveled shoulder & rocker profile
    y_mid_lo = y_bot + (y_belt - y_bot) * 0.35
    y_mid_hi = y_belt + (y_top - y_belt) * 0.55
    w_mid_lo = w_bot * 0.96 + w_belt * 0.04
    w_mid_hi = w_belt * 0.45 + w_top * 0.55
    return [
        ( 0.0,       y_bot,    z),
        ( w_bot*0.72,y_bot+0.02, z),
        ( w_mid_lo,  y_mid_lo, z),
        ( w_belt,    y_belt,   z),
        ( w_mid_hi,  y_mid_hi, z),
        ( w_top,     y_top,    z),
        ( 0.0,       y_top+0.02, z),
        (-w_top,     y_top,    z),
        (-w_mid_hi,  y_mid_hi, z),
        (-w_belt,    y_belt,   z),
        (-w_mid_lo,  y_mid_lo, z),
        (-w_bot*0.72,y_bot+0.02, z),
    ]


def build_sculpted_car(out_name, sections, glass_sections, wheels, wheel_r, wheel_w,
                       is_police=False, has_spoiler=False, has_roof_rails=False, has_bed_liner=False):
    b = GlbBuilder()
    # Body paint is white baseColorFactor so runtime tintMul colors every car cleanly!
    m_paint   = b.add_material("BodyPaint",  [0.95, 0.95, 0.97, 1.0], metallic=0.62, roughness=0.22)
    m_dark    = b.add_material("DarkTrim",   [0.09, 0.10, 0.12, 1.0], metallic=0.25, roughness=0.55)
    m_glass   = b.add_material("TintedGlass",[0.10, 0.16, 0.22, 1.0], metallic=0.30, roughness=0.07)
    m_chrome  = b.add_material("AlloyRim",   [0.84, 0.86, 0.90, 1.0], metallic=0.92, roughness=0.18)
    m_tire    = b.add_material("RubberTire", [0.08, 0.08, 0.09, 1.0], metallic=0.02, roughness=0.88)
    m_head    = b.add_material("HeadLED",    [1.00, 0.98, 0.90, 1.0], metallic=0.10, roughness=0.12, emissive=[0.95, 0.92, 0.82])
    m_tail    = b.add_material("TailLED",    [0.95, 0.08, 0.06, 1.0], metallic=0.10, roughness=0.15, emissive=[0.90, 0.08, 0.06])
    m_white   = b.add_material("PoliceWhite",[0.94, 0.95, 0.97, 1.0], metallic=0.45, roughness=0.24)
    m_redbar  = b.add_material("SirenRed",   [1.00, 0.06, 0.06, 1.0], metallic=0.15, roughness=0.15, emissive=[1.0, 0.05, 0.05])
    m_bluebar = b.add_material("SirenBlue",  [0.08, 0.42, 1.00, 1.0], metallic=0.15, roughness=0.15, emissive=[0.08, 0.40, 1.0])

    # 1. Main sculpted body loft (back -Z to front +Z)
    body_rings = [make_body_ring(*s) for s in sections]
    b.add_loft(m_dark if is_police else m_paint, body_rings, cap_start=True, cap_end=True)

    # Police white doors + roof panel
    if is_police:
        b.add_box(m_white, 0.0, 0.68, -0.05, 1.94, 0.56, 1.85)
        b.add_box(m_white, 0.0, 1.38, -0.15, 1.32, 0.10, 1.65)
        # Heavy front steel push-bumper
        b.add_box(m_dark, -0.46, 0.58, 2.34, 0.10, 0.52, 0.16)
        b.add_box(m_dark,  0.46, 0.58, 2.34, 0.10, 0.52, 0.16)
        b.add_box(m_dark,  0.00, 0.72, 2.36, 1.02, 0.09, 0.10)
        b.add_box(m_dark,  0.00, 0.44, 2.36, 1.02, 0.09, 0.10)
        # Sculpted roof LED lightbar
        b.add_box(m_dark,    0.00, 1.46, -0.15, 1.18, 0.08, 0.24)
        b.add_box(m_redbar, -0.32, 1.50, -0.15, 0.48, 0.10, 0.22)
        b.add_box(m_bluebar, 0.32, 1.50, -0.15, 0.48, 0.10, 0.22)

    # 2. Recessed Tinted Greenhouse Glass (sloped windshield, side windows, rear window)
    if glass_sections:
        g_rings = [make_body_ring(*s) for s in glass_sections]
        b.add_loft(m_glass, g_rings, cap_start=True, cap_end=True)

    # 3. Sculpted modern grille, front splitter, LED DRL headlights & wrap-around taillights
    front_s = sections[-1]
    rear_s  = sections[0]
    fz, fw, fy_belt = front_s[0], front_s[5], front_s[2]
    rz, rw, ry_belt = rear_s[0],  rear_s[5],  rear_s[2]

    # Front grille + lower intake
    b.add_box(m_dark, 0.0, fy_belt * 0.72, fz + 0.02, fw * 1.12, 0.28, 0.08)
    b.add_box(m_chrome, 0.0, fy_belt * 0.74, fz + 0.04, fw * 0.86, 0.04, 0.04)
    # Modern sleek LED DRL headlights
    for sx in (-1.0, 1.0):
        b.add_box(m_head, sx * fw * 0.74, fy_belt * 0.86, fz + 0.01, 0.38, 0.11, 0.08)
        b.add_box(m_tail, sx * rw * 0.72, ry_belt * 0.88, rz - 0.01, 0.44, 0.12, 0.08)
        # Sculpted aerodynamic side mirrors
        b.add_box(m_dark if is_police else m_paint, sx * (fw + 0.12), fy_belt + 0.10, 0.52, 0.20, 0.11, 0.16)
    # Rear diffuser + dual chrome exhaust tips
    b.add_box(m_dark, 0.0, rear_s[1] + 0.08, rz - 0.02, rw * 1.45, 0.16, 0.08)
    for sx in (-0.55, 0.55):
        b.add_box(m_chrome, sx, rear_s[1] + 0.07, rz - 0.05, 0.14, 0.09, 0.10)

    if has_spoiler:
        b.add_box(m_dark, 0.0, rear_s[3] + 0.14, rz + 0.18, rw * 1.72, 0.05, 0.22)
        b.add_box(m_dark, -0.52, rear_s[3] + 0.07, rz + 0.18, 0.06, 0.14, 0.14)
        b.add_box(m_dark,  0.52, rear_s[3] + 0.07, rz + 0.18, 0.06, 0.14, 0.14)

    if has_roof_rails:
        for sx in (-0.58, 0.58):
            b.add_box(m_chrome, sx, 1.80, -0.25, 0.06, 0.06, 2.30)

    if has_bed_liner:
        # Dark textured open pickup truck bed liner recessed into the rear!
        b.add_box(m_dark, 0.0, 0.96, -1.42, 1.66, 0.08, 1.72)

    # 4. Four real 20-segment round tires + 5-spoke alloy rims
    for (wx, wz) in wheels:
        b.add_wheel(m_tire, m_chrome, wx, wheel_r, wz, wheel_r, wheel_w, segs=20)

    out_path = os.path.join(OUT_DIR, out_name)
    b.save(out_path)
    print(f"Generated {out_name}: {os.path.getsize(out_path):,} bytes")


# 1. MODERN DAILY SEDAN (sleek 4-door fastback)
build_sculpted_car(
    "car_sedan.glb",
    sections=[
        # (z, y_bot, y_belt, y_top, w_bot, w_belt, w_top)
        (-2.22, 0.26, 0.84, 0.96, 0.82, 0.90, 0.78),
        (-1.85, 0.22, 0.92, 1.04, 0.90, 0.96, 0.82),
        (-1.25, 0.22, 0.94, 1.36, 0.92, 0.98, 0.72),
        (-0.55, 0.22, 0.94, 1.44, 0.92, 0.98, 0.70),
        ( 0.35, 0.22, 0.93, 1.42, 0.92, 0.98, 0.70),
        ( 0.95, 0.22, 0.91, 1.02, 0.92, 0.97, 0.84),
        ( 1.65, 0.22, 0.84, 0.94, 0.90, 0.95, 0.82),
        ( 2.24, 0.24, 0.66, 0.76, 0.80, 0.88, 0.76),
    ],
    glass_sections=[
        (-1.30, 0.94, 1.12, 1.34, 0.84, 0.80, 0.68),
        (-0.55, 0.94, 1.18, 1.41, 0.86, 0.81, 0.67),
        ( 0.35, 0.94, 1.18, 1.39, 0.86, 0.81, 0.67),
        ( 0.92, 0.92, 1.02, 1.08, 0.84, 0.80, 0.74),
    ],
    wheels=[(-0.90, 1.36), (0.90, 1.36), (-0.90, -1.36), (0.90, -1.36)],
    wheel_r=0.36, wheel_w=0.25,
)

# 2. MODERN MUSCLE CAR (wide aggressive hood, fastback roofline, rear spoiler)
build_sculpted_car(
    "car_muscle.glb",
    sections=[
        (-2.28, 0.22, 0.88, 0.98, 0.90, 0.98, 0.86),
        (-1.80, 0.20, 0.94, 1.04, 0.96, 1.04, 0.88),
        (-1.15, 0.20, 0.95, 1.30, 0.96, 1.03, 0.74),
        (-0.45, 0.20, 0.94, 1.36, 0.96, 1.02, 0.72),
        ( 0.28, 0.20, 0.93, 1.34, 0.96, 1.02, 0.72),
        ( 0.88, 0.20, 0.92, 1.04, 0.96, 1.02, 0.88),
        ( 1.72, 0.20, 0.88, 0.98, 0.95, 1.01, 0.88),
        ( 2.32, 0.22, 0.70, 0.80, 0.86, 0.94, 0.82),
    ],
    glass_sections=[
        (-1.25, 0.94, 1.10, 1.28, 0.88, 0.82, 0.70),
        (-0.45, 0.94, 1.14, 1.33, 0.88, 0.82, 0.69),
        ( 0.28, 0.94, 1.14, 1.31, 0.88, 0.82, 0.69),
        ( 0.86, 0.92, 1.00, 1.05, 0.86, 0.82, 0.76),
    ],
    wheels=[(-0.95, 1.40), (0.95, 1.40), (-0.96, -1.36), (0.96, -1.36)],
    wheel_r=0.37, wheel_w=0.28, has_spoiler=True,
)

# 3. MODERN FULL-SIZE SUV (Tahoe / Expedition tall sleek stance + roof rails)
build_sculpted_car(
    "car_suv.glb",
    sections=[
        (-2.36, 0.34, 1.05, 1.72, 0.92, 1.02, 0.80),
        (-1.85, 0.32, 1.08, 1.78, 0.96, 1.04, 0.80),
        (-0.85, 0.32, 1.08, 1.80, 0.96, 1.04, 0.80),
        ( 0.45, 0.32, 1.08, 1.78, 0.96, 1.04, 0.79),
        ( 1.08, 0.32, 1.06, 1.20, 0.96, 1.04, 0.92),
        ( 1.82, 0.32, 1.02, 1.14, 0.94, 1.02, 0.90),
        ( 2.38, 0.36, 0.86, 0.98, 0.86, 0.95, 0.84),
    ],
    glass_sections=[
        (-2.22, 1.08, 1.38, 1.68, 0.92, 0.88, 0.76),
        (-0.85, 1.08, 1.42, 1.74, 0.94, 0.90, 0.77),
        ( 0.45, 1.08, 1.42, 1.72, 0.94, 0.90, 0.76),
        ( 1.05, 1.06, 1.16, 1.22, 0.92, 0.88, 0.82),
    ],
    wheels=[(-0.98, 1.46), (0.98, 1.46), (-0.98, -1.46), (0.98, -1.46)],
    wheel_r=0.43, wheel_w=0.30, has_roof_rails=True,
)

# 4. MODERN OKLAHOMA CREW-CAB PICKUP TRUCK (F-150 / Silverado style with open bed!)
build_sculpted_car(
    "car_pickup.glb",
    sections=[
        (-2.46, 0.40, 1.12, 1.18, 0.94, 1.04, 0.96),
        (-1.45, 0.38, 1.14, 1.20, 0.96, 1.05, 0.98),
        (-0.58, 0.38, 1.14, 1.22, 0.96, 1.05, 0.98),
        (-0.46, 0.38, 1.14, 1.82, 0.96, 1.05, 0.82),
        ( 0.62, 0.38, 1.14, 1.80, 0.96, 1.05, 0.81),
        ( 1.22, 0.38, 1.12, 1.24, 0.96, 1.05, 0.94),
        ( 1.95, 0.38, 1.08, 1.20, 0.95, 1.04, 0.92),
        ( 2.48, 0.42, 0.92, 1.04, 0.88, 0.98, 0.88),
    ],
    glass_sections=[
        (-0.42, 1.14, 1.46, 1.76, 0.94, 0.90, 0.78),
        ( 0.60, 1.14, 1.46, 1.75, 0.94, 0.90, 0.78),
        ( 1.18, 1.12, 1.22, 1.28, 0.92, 0.88, 0.82),
    ],
    wheels=[(-1.00, 1.54), (1.00, 1.54), (-1.00, -1.52), (1.00, -1.52)],
    wheel_r=0.45, wheel_w=0.32, has_bed_liner=True,
)

# 5. MODERN OKC POLICE INTERCEPTOR CRUISER (black-and-white, push bumper, roof LED lightbar)
build_sculpted_car(
    "car_police.glb",
    sections=[
        (-2.26, 0.24, 0.86, 0.98, 0.86, 0.94, 0.82),
        (-1.82, 0.22, 0.94, 1.05, 0.92, 0.98, 0.84),
        (-1.20, 0.22, 0.95, 1.38, 0.92, 0.99, 0.73),
        (-0.45, 0.22, 0.95, 1.44, 0.92, 0.99, 0.71),
        ( 0.38, 0.22, 0.94, 1.42, 0.92, 0.99, 0.71),
        ( 0.96, 0.22, 0.92, 1.04, 0.92, 0.98, 0.85),
        ( 1.70, 0.22, 0.86, 0.96, 0.91, 0.96, 0.84),
        ( 2.28, 0.24, 0.68, 0.78, 0.82, 0.90, 0.78),
    ],
    glass_sections=[
        (-1.24, 0.95, 1.14, 1.35, 0.85, 0.80, 0.68),
        (-0.45, 0.95, 1.18, 1.41, 0.86, 0.81, 0.68),
        ( 0.38, 0.95, 1.18, 1.39, 0.86, 0.81, 0.68),
        ( 0.94, 0.93, 1.02, 1.08, 0.84, 0.80, 0.74),
    ],
    wheels=[(-0.92, 1.38), (0.92, 1.38), (-0.92, -1.38), (0.92, -1.38)],
    wheel_r=0.37, wheel_w=0.26, is_police=True,
)

# 6. MODERN EXOTIC SPORTS COUPE (low-slung aero supercar replacing bloated 213k-tri mesh!)
build_sculpted_car(
    "car_concept.glb",
    sections=[
        # (z, y_bot, y_belt, y_top, w_bot, w_belt, w_top)
        (-2.26, 0.18, 0.80, 0.88, 0.94, 1.04, 0.88),
        (-1.75, 0.16, 0.88, 0.98, 1.00, 1.08, 0.86),
        (-1.05, 0.16, 0.88, 1.18, 1.00, 1.07, 0.68),
        (-0.30, 0.16, 0.86, 1.24, 1.00, 1.06, 0.66),
        ( 0.40, 0.16, 0.84, 1.20, 0.99, 1.05, 0.66),
        ( 0.98, 0.16, 0.80, 0.90, 0.98, 1.04, 0.84),
        ( 1.74, 0.16, 0.72, 0.80, 0.94, 1.00, 0.82),
        ( 2.30, 0.18, 0.56, 0.64, 0.84, 0.92, 0.76),
    ],
    glass_sections=[
        (-1.12, 0.88, 1.02, 1.16, 0.86, 0.78, 0.64),
        (-0.30, 0.86, 1.04, 1.21, 0.88, 0.79, 0.63),
        ( 0.40, 0.84, 1.02, 1.17, 0.87, 0.78, 0.63),
        ( 0.96, 0.80, 0.88, 0.92, 0.84, 0.78, 0.70),
    ],
    wheels=[(-0.98, 1.38), (0.98, 1.38), (-0.99, -1.36), (0.99, -1.36)],
    wheel_r=0.36, wheel_w=0.30, has_spoiler=True,
)
