#!/usr/bin/env python3
"""
v3.0.1 Photorealistic Curved Multi-Material PBR Vehicles (6 Distinct .glb Classes)
- Smooth Catmull-Rom curved automotive body sculpting (14-pt rounded cross-sections, 20 longitudinal stations)
- 6 genuinely distinct modern silhouettes:
  1. car_sedan.glb   : Executive 4-door sedan (curved hood, sleek arched roofline, wraparound LEDs)
  2. car_muscle.glb  : Widebody American muscle coupe (long power-bulge hood, fastback rear, quad exhausts, spoiler)
  3. car_suv.glb     : Full-size luxury 3-row SUV (tall bold grille, muscular flared arches, roof rails, higher stance)
  4. car_pickup.glb  : 4-door Crew-Cab pickup truck (tall chrome-bar grille, distinct crew cab, RECESSED open truck bed + tailgate)
  5. car_concept.glb : Low-slung mid-engine exotic supercar (low sculpted nose, side intakes, teardrop canopy, rear wing & diffuser)
  6. car_police.glb  : OKC Police Interceptor (two-tone black & white doors/roof with OKC badge texture, push-bar, roof LED lightbar, A-pillar spotlight)
- Embedded high-res PNG PBR textures (albedo + normal + metallicRoughness) in EVERY GLB!
- Clean recessed wheel arches strictly above rocker sill -> ZERO dark crescent artifact below tires!
"""
import io, json, math, os, struct
import numpy as np
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_DIR = os.path.join(ROOT, "assets", "models")

def encode_png(arr):
    im = Image.fromarray(arr)
    buf = io.BytesIO()
    im.save(buf, format="PNG", optimize=True)
    return buf.getvalue()

def height_to_normal(h, strength=2.4):
    gy, gx = np.gradient(h.astype(np.float32))
    nx = -gx * strength
    ny = -gy * strength
    nz = np.ones_like(h, dtype=np.float32)
    l = np.sqrt(nx*nx + ny*ny + nz*nz) + 1e-6
    nrm = np.stack([(nx/l)*0.5+0.5, (ny/l)*0.5+0.5, (nz/l)*0.5+0.5], axis=-1)
    return np.clip(nrm * 255.0, 0, 255).astype(np.uint8)

def make_car_textures():
    tex = {}
    sz = 256
    rng = np.random.default_rng(101)
    yy, xx = np.mgrid[0:sz, 0:sz].astype(np.float32)

    # 1. Metallic Clearcoat Automotive Paint (neutral bright white-silver so runtime BodyPaint tintMul works cleanly!)
    flake = rng.normal(0.0, 0.018, (sz, sz)).astype(np.float32)
    h = np.ones((sz, sz), dtype=np.float32) * 0.5 + flake * 0.35
    for seam_v in (0.28, 0.52, 0.74):
        d = np.abs((yy / sz) - seam_v)
        h -= 0.18 * np.exp(-(d * sz / 1.4) ** 2)
    alb_lum = np.clip(0.95 + flake * 0.65 - np.maximum(0.0, 0.48 - h) * 0.55, 0.78, 1.0)
    paint_alb = np.clip(np.stack([alb_lum, alb_lum, alb_lum], axis=-1) * 255.0, 0, 255).astype(np.uint8)
    paint_nrm = height_to_normal(h, strength=2.2)
    paint_mr = np.zeros((sz, sz, 3), dtype=np.uint8)
    paint_mr[..., 1] = np.clip((0.18 + np.abs(flake) * 1.4) * 255.0, 28, 85).astype(np.uint8)
    paint_mr[..., 2] = np.clip((0.62 + flake * 1.2) * 255.0, 120, 190).astype(np.uint8)
    tex["paint"] = (encode_png(paint_alb), encode_png(paint_nrm), encode_png(paint_mr))

    # 2. DarkTrim / Honeycomb Grille Mesh
    gx = (xx % 16.0) / 16.0
    gy = ((yy + (xx // 16.0) * 8.0) % 16.0) / 16.0
    dist_hex = np.minimum(np.abs(gx - 0.5), np.abs(gy - 0.5))
    mesh_h = np.clip((dist_hex - 0.18) * 3.5, 0.0, 1.0)
    trim_lum = np.clip(0.11 + mesh_h * 0.09 + rng.normal(0.0, 0.01, (sz, sz)), 0.06, 0.25)
    trim_alb = np.clip(np.stack([trim_lum, trim_lum * 1.02, trim_lum * 1.06], axis=-1) * 255.0, 0, 255).astype(np.uint8)
    trim_nrm = height_to_normal(mesh_h, strength=3.2)
    trim_mr = np.zeros((sz, sz, 3), dtype=np.uint8)
    trim_mr[..., 1] = np.clip((0.46 + (1.0 - mesh_h) * 0.22) * 255.0, 90, 200).astype(np.uint8)
    trim_mr[..., 2] = 55
    tex["trim"] = (encode_png(trim_alb), encode_png(trim_nrm), encode_png(trim_mr))

    # 3. RubberTire (realistic tread blocks + sidewall ribbing)
    tread_u = np.sin(xx * (2.0 * math.pi / 14.0)) * 0.5 + 0.5
    tread_v = np.sin((yy + np.abs(xx - sz * 0.5) * 0.45) * (2.0 * math.pi / 18.0)) * 0.5 + 0.5
    groove = np.where((np.abs(xx - sz * 0.35) < 4.5) | (np.abs(xx - sz * 0.65) < 4.5), 0.15, 1.0)
    tire_h = (0.55 * tread_u + 0.45 * tread_v) * groove + rng.normal(0.0, 0.04, (sz, sz))
    tire_lum = np.clip(0.075 + tire_h * 0.065, 0.04, 0.18)
    tire_alb = np.clip(np.stack([tire_lum, tire_lum, tire_lum * 1.04], axis=-1) * 255.0, 0, 255).astype(np.uint8)
    tire_nrm = height_to_normal(tire_h, strength=4.0)
    tire_mr = np.zeros((sz, sz, 3), dtype=np.uint8)
    tire_mr[..., 1] = np.clip((0.86 - tire_h * 0.12) * 255.0, 175, 240).astype(np.uint8)
    tire_mr[..., 2] = 8
    tex["tire"] = (encode_png(tire_alb), encode_png(tire_nrm), encode_png(tire_mr))

    # 4. Brushed Alloy Rim / Chrome Trim
    ang_grain = np.sin(xx * (2.0 * math.pi / 6.0)) * 0.03 + rng.normal(0.0, 0.015, (sz, sz))
    rim_lum = np.clip(0.84 + ang_grain, 0.72, 0.96)
    rim_alb = np.clip(np.stack([rim_lum * 0.98, rim_lum * 0.99, rim_lum], axis=-1) * 255.0, 0, 255).astype(np.uint8)
    rim_nrm = height_to_normal(ang_grain, strength=1.5)
    rim_mr = np.zeros((sz, sz, 3), dtype=np.uint8)
    rim_mr[..., 1] = 48
    rim_mr[..., 2] = 238
    tex["chrome"] = (encode_png(rim_alb), encode_png(rim_nrm), encode_png(rim_mr))

    # 5. Multi-Projector LED Headlight Lens
    im_h = Image.new("RGB", (256, 128), (18, 22, 28))
    dr = ImageDraw.Draw(im_h)
    dr.rounded_rectangle([6, 6, 250, 122], radius=14, fill=(32, 38, 46), outline=(140, 155, 175), width=3)
    for cx in (82, 174):
        dr.ellipse([cx - 34, 24, cx + 34, 92], fill=(220, 232, 250), outline=(170, 195, 225), width=4)
        dr.ellipse([cx - 22, 36, cx + 22, 80], fill=(255, 254, 246))
    dr.rounded_rectangle([14, 96, 242, 114], radius=7, fill=(255, 255, 252))
    dr.rounded_rectangle([226, 20, 244, 110], radius=6, fill=(255, 245, 210))
    tex["headled"] = encode_png(np.array(im_h, dtype=np.uint8))

    # 6. Modern Red LED Taillight Lens
    im_t = Image.new("RGB", (256, 128), (42, 6, 8))
    dr = ImageDraw.Draw(im_t)
    dr.rounded_rectangle([6, 6, 250, 122], radius=14, fill=(85, 10, 12), outline=(180, 30, 30), width=3)
    dr.rounded_rectangle([16, 18, 240, 44], radius=9, fill=(255, 38, 28))
    dr.rounded_rectangle([16, 84, 240, 110], radius=9, fill=(255, 32, 24))
    dr.rounded_rectangle([24, 52, 168, 76], radius=6, fill=(235, 65, 30))
    dr.rounded_rectangle([178, 52, 236, 76], radius=6, fill=(245, 242, 235))
    tex["tailled"] = encode_png(np.array(im_t, dtype=np.uint8))

    # 7. Real Oklahoma License Plate ("OKLAHOMA • OKC 405")
    im_p = Image.new("RGB", (256, 128), (236, 242, 248))
    dr = ImageDraw.Draw(im_p)
    dr.rectangle([0, 0, 256, 34], fill=(28, 92, 165))
    dr.rectangle([0, 102, 256, 128], fill=(195, 72, 42))
    dr.rectangle([4, 4, 251, 123], outline=(40, 52, 68), width=4)
    dr.text((78, 10), "OKLAHOMA", fill=(255, 255, 255))
    for i, ch in enumerate("OKC-405"):
        x0 = 22 + i * 31
        dr.rectangle([x0, 44, x0 + 22, 92], fill=(24, 42, 78))
        dr.text((x0 + 6, 60), ch, fill=(250, 252, 255))
    tex["plate"] = encode_png(np.array(im_p, dtype=np.uint8))

    # 8. Stitched Dark Leather Interior
    leath = rng.normal(0.5, 0.09, (128, 128)).astype(np.float32)
    leath = (np.roll(leath, 1, 0) + np.roll(leath, -1, 0) + np.roll(leath, 1, 1) + np.roll(leath, -1, 1) + leath*2) / 6.0
    i_lum = np.clip(0.11 + (leath - 0.5) * 0.08, 0.06, 0.20)
    int_alb = np.clip(np.stack([i_lum, i_lum * 1.01, i_lum * 1.04], axis=-1) * 255.0, 0, 255).astype(np.uint8)
    int_nrm = height_to_normal(leath, strength=1.8)
    tex["interior"] = (encode_png(int_alb), encode_png(int_nrm))

    # 9. OKC Police White Door Livery
    im_pol = Image.new("RGB", (256, 256), (242, 245, 249))
    dr = ImageDraw.Draw(im_pol)
    dr.rectangle([0, 140, 256, 166], fill=(18, 42, 96))
    dr.rectangle([0, 166, 256, 178], fill=(214, 172, 48))
    dr.polygon([(128, 56), (156, 72), (148, 118), (128, 132), (108, 118), (100, 72)], fill=(214, 172, 48), outline=(22, 42, 88))
    dr.text((92, 146), "OKC POLICE", fill=(255, 255, 255))
    tex["police_white"] = encode_png(np.array(im_pol, dtype=np.uint8))

    return tex

CAR_TEX = make_car_textures()


def catmull_rom(p0, p1, p2, p3, t):
    t2 = t * t
    t3 = t2 * t
    return 0.5 * ((2.0 * p1) + (-p0 + p2) * t + (2.0*p0 - 5.0*p1 + 4.0*p2 - p3) * t2 + (-p0 + 3.0*p1 - 3.0*p2 + p3) * t3)

def sample_profile(pts, n_samples=22):
    arr = np.array(pts, dtype=np.float64)
    m = len(arr)
    out = []
    for i in range(n_samples):
        u = i / max(1, n_samples - 1) * (m - 1)
        seg = min(m - 2, int(u))
        t = u - seg
        p0 = arr[max(0, seg - 1)]
        p1 = arr[seg]
        p2 = arr[min(m - 1, seg + 1)]
        p3 = arr[min(m - 1, seg + 2)]
        val = catmull_rom(p0, p1, p2, p3, t)
        out.append(tuple(float(x) for x in val))
    return out


class GlbBuilder:
    def __init__(self):
        self.materials = []
        self.prims = {}
        self.images = []
        self.textures = []

    def _add_png(self, png_bytes):
        img_idx = len(self.images)
        self.images.append(png_bytes)
        tex_idx = len(self.textures)
        self.textures.append({"source": img_idx, "sampler": 0})
        return tex_idx

    def add_material(self, name, base_color, metallic=0.0, roughness=0.5, emissive=None, alpha_blend=False,
                     albedo_png=None, normal_png=None, mr_png=None):
        pbr = {
            "baseColorFactor": base_color,
            "metallicFactor": metallic,
            "roughnessFactor": roughness,
        }
        if albedo_png is not None:
            pbr["baseColorTexture"] = {"index": self._add_png(albedo_png)}
        if mr_png is not None:
            pbr["metallicRoughnessTexture"] = {"index": self._add_png(mr_png)}
        mat = {
            "name": name,
            "pbrMetallicRoughness": pbr,
            "doubleSided": alpha_blend,
        }
        if normal_png is not None:
            mat["normalTexture"] = {"index": self._add_png(normal_png), "scale": 1.0}
        if emissive is not None:
            mat["emissiveFactor"] = emissive
        if alpha_blend:
            mat["alphaMode"] = "BLEND"
        idx = len(self.materials)
        self.materials.append(mat)
        self.prims[idx] = {"pos": [], "nrm": [], "uv": [], "idx": []}
        return idx

    def _p(self, m): return self.prims[m]

    def add_loft(self, mat_idx, rings, cap_start=True, cap_end=True, uv_scale=(1.0, 1.0)):
        p = self._p(mat_idx)
        n_rings = len(rings); n_pts = len(rings[0])
        base = len(p["pos"])
        for ri, ring in enumerate(rings):
            v = (ri / max(1, n_rings - 1)) * uv_scale[1]
            for pi, (x, y, z) in enumerate(ring):
                p["pos"].append((x, y, z))
                p["nrm"].append((0.0, 0.0, 0.0))
                p["uv"].append(((pi / max(1, n_pts - 1)) * uv_scale[0], v))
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

    def add_rounded_box(self, mat_idx, cx, cy, cz, sx, sy, sz, bevel=0.03):
        hx, hy, hz = sx*0.5, sy*0.5, sz*0.5
        bv = min(bevel, hx*0.35, hy*0.35, hz*0.35)
        rings = []
        for z_off, s_xy in [(-hz, 0.86), (-hz + bv, 1.0), (hz - bv, 1.0), (hz, 0.86)]:
            w = hx * s_xy; h = hy * s_xy
            rings.append([
                (cx - w*0.82, cy - h,      cz + z_off),
                (cx + w*0.82, cy - h,      cz + z_off),
                (cx + w,      cy - h*0.65, cz + z_off),
                (cx + w,      cy + h*0.65, cz + z_off),
                (cx + w*0.82, cy + h,      cz + z_off),
                (cx - w*0.82, cy + h,      cz + z_off),
                (cx - w,      cy + h*0.65, cz + z_off),
                (cx - w,      cy - h*0.65, cz + z_off),
            ])
        self.add_loft(mat_idx, rings, cap_start=True, cap_end=True)

    def add_pillar(self, mat_idx, p0, p1, r=0.044):
        dx, dy, dz = p1[0]-p0[0], p1[1]-p0[1], p1[2]-p0[2]
        L = math.sqrt(dx*dx + dy*dy + dz*dz)
        if L < 1e-4: return
        ux, uy, uz = dx/L, dy/L, dz/L
        ax, ay, az = (1,0,0) if abs(ux) < 0.8 else (0,0,1)
        t1x = uy*az - uz*ay; t1y = uz*ax - ux*az; t1z = ux*ay - uy*ax
        tl = math.sqrt(t1x*t1x + t1y*t1y + t1z*t1z) + 1e-6
        t1x, t1y, t1z = t1x/tl, t1y/tl, t1z/tl
        t2x = uy*t1z - uz*t1y; t2y = uz*t1x - ux*t1z; t2z = ux*t1y - uy*t1x
        rings = []
        for f in (0.0, 0.5, 1.0):
            cx = p0[0]+dx*f; cy = p0[1]+dy*f; cz = p0[2]+dz*f
            ring = []
            for k in range(8):
                a = k * math.pi * 2.0 / 8.0
                ca, sa = math.cos(a)*r, math.sin(a)*r
                ring.append((cx + t1x*ca + t2x*sa, cy + t1y*ca + t2y*sa, cz + t1z*ca + t2z*sa))
            rings.append(ring)
        self.add_loft(mat_idx, rings, cap_start=True, cap_end=True)

    def add_wheel_arch_trim(self, mat_idx, wx, wy, wz, arch_r, width, y_min_clip):
        """Thin dark fender-lip eyebrow strictly OUTSIDE tire radius (never covers tire/rim, ZERO below-tire crescent!)."""
        sign = 1.0 if wx > 0 else -1.0
        segs = 16
        r_in  = arch_r - 0.025
        r_out = arch_r + 0.032
        in_x  = wx - sign * (width * 0.18)
        out_x = wx + sign * (width * 0.44)
        rings = []
        for i in range(segs + 1):
            a = math.radians(12.0 + (156.0 * i / segs))
            ca, sa = math.cos(a), math.sin(a)
            cy_in  = max(y_min_clip, wy + sa * r_in)
            cy_out = max(y_min_clip, wy + sa * r_out)
            cz_in  = wz + ca * r_in
            cz_out = wz + ca * r_out
            if sign > 0:
                rings.append([(in_x, cy_in, cz_in), (in_x, cy_out, cz_out), (out_x, cy_out, cz_out), (out_x, cy_in, cz_in)])
            else:
                rings.append([(in_x, cy_in, cz_in), (out_x, cy_in, cz_in), (out_x, cy_out, cz_out), (in_x, cy_out, cz_out)])
        self.add_loft(mat_idx, rings, cap_start=True, cap_end=True)

    def add_wheel(self, m_tire, m_rim, m_rotor, m_caliper, wx, wy, wz, radius, width, segs=28):
        hw = width * 0.5
        rim_r = radius * 0.64
        sign = 1.0 if wx > 0 else -1.0
        profile = [
            (-hw*0.86, rim_r*0.98),
            (-hw*1.02, rim_r*1.12),
            (-hw*0.98, radius*0.94),
            (-hw*0.76, radius*1.00),
            ( 0.0,     radius*1.01),
            ( hw*0.76, radius*1.00),
            ( hw*0.98, radius*0.94),
            ( hw*1.02, rim_r*1.12),
            ( hw*0.86, rim_r*0.98),
        ]
        p = self._p(m_tire)
        base = len(p["pos"])
        n_pr = len(profile)
        for s in range(segs + 1):
            a = (s / segs) * 2.0 * math.pi
            ca, sa = math.cos(a), math.sin(a)
            for pi_idx, (xo, rr) in enumerate(profile):
                px = wx + xo
                py = max(0.0, wy + sa * rr)
                pz = wz + ca * rr
                ny = sa; nz = ca; nx = (xo / hw) * 0.38 if rr < radius * 0.96 else 0.0
                nl = math.sqrt(nx*nx + ny*ny + nz*nz) + 1e-6
                p["pos"].append((px, py, pz))
                p["nrm"].append((nx/nl, ny/nl, nz/nl))
                p["uv"].append((pi_idx / max(1, n_pr - 1), (s / segs) * 4.0))
        for s in range(segs):
            r0 = base + s * n_pr
            r1 = base + (s + 1) * n_pr
            for k in range(n_pr - 1):
                p["idx"].extend([r0 + k, r1 + k, r1 + k + 1, r0 + k, r1 + k + 1, r0 + k + 1])

        lip_rings = []
        for xo, rr in [(-hw*0.60, rim_r*0.92), (sign*hw*0.42, rim_r*0.96), (sign*hw*0.58, rim_r*1.00), (sign*hw*0.54, rim_r*0.88)]:
            ring = []
            for s in range(segs):
                a = (s / segs) * 2.0 * math.pi
                ring.append((wx + xo, wy + math.sin(a)*rr, wz + math.cos(a)*rr))
            lip_rings.append(ring)
        self.add_loft(m_rim, lip_rings, cap_start=False, cap_end=False)

        rotor_x = wx + sign * (hw * 0.14)
        self.add_box(m_rotor, rotor_x, wy, wz, 0.028, rim_r * 1.48, rim_r * 1.48)
        self.add_box(m_caliper, rotor_x + sign * 0.02, wy + rim_r * 0.18, wz - rim_r * 0.52, 0.055, rim_r * 0.42, rim_r * 0.24)

        face_x = wx + sign * (hw * 0.48)
        self.add_rounded_box(m_rim, face_x, wy, wz, 0.05, rim_r * 0.34, rim_r * 0.34, bevel=0.012)
        for sp in range(5):
            for delta in (-0.11, 0.11):
                a = sp * (2.0 * math.pi / 5.0) + delta
                p0 = (face_x, wy + math.sin(a) * rim_r * 0.16, wz + math.cos(a) * rim_r * 0.16)
                p1 = (face_x - sign * 0.02, wy + math.sin(a) * rim_r * 0.92, wz + math.cos(a) * rim_r * 0.92)
                self.add_pillar(m_rim, p0, p1, r=radius * 0.042)

    def save(self, out_path):
        bin_chunks = []
        buffer_views = []
        accessors = []
        primitives = []

        def pad4(b):
            r = len(b) % 4
            return b + (b"\x00" * (4 - r) if r else b"")

        def add_bv(raw_bytes, target=None):
            off = sum(len(c) for c in bin_chunks)
            padded = pad4(raw_bytes)
            bin_chunks.append(padded)
            bv = {"buffer": 0, "byteOffset": off, "byteLength": len(raw_bytes)}
            if target is not None: bv["target"] = target
            idx = len(buffer_views)
            buffer_views.append(bv)
            return idx

        gltf_images = []
        for png_bytes in self.images:
            bv_idx = add_bv(png_bytes)
            gltf_images.append({"bufferView": bv_idx, "mimeType": "image/png"})

        for mat_idx, p in self.prims.items():
            if not p["idx"]: continue
            pos_b = struct.pack(f"<{len(p['pos'])*3}f", *[c for v in p["pos"] for c in v])
            nrm_b = struct.pack(f"<{len(p['nrm'])*3}f", *[c for v in p["nrm"] for c in v])
            uv_b  = struct.pack(f"<{len(p['uv'])*2}f",  *[c for v in p["uv"]  for c in v])
            idx_b = struct.pack(f"<{len(p['idx'])}I", *p["idx"])

            xs = [v[0] for v in p["pos"]]; ys = [v[1] for v in p["pos"]]; zs = [v[2] for v in p["pos"]]
            pos_acc = len(accessors)
            accessors.append({"bufferView": add_bv(pos_b, 34962), "componentType": 5126, "count": len(p["pos"]), "type": "VEC3",
                              "min": [min(xs), min(ys), min(zs)], "max": [max(xs), max(ys), max(zs)]})
            nrm_acc = len(accessors)
            accessors.append({"bufferView": add_bv(nrm_b, 34962), "componentType": 5126, "count": len(p["nrm"]), "type": "VEC3"})
            uv_acc = len(accessors)
            accessors.append({"bufferView": add_bv(uv_b, 34962), "componentType": 5126, "count": len(p["uv"]), "type": "VEC2"})
            idx_acc = len(accessors)
            accessors.append({"bufferView": add_bv(idx_b, 34963), "componentType": 5125, "count": len(p["idx"]), "type": "SCALAR"})

            primitives.append({"attributes": {"POSITION": pos_acc, "NORMAL": nrm_acc, "TEXCOORD_0": uv_acc},
                               "indices": idx_acc, "material": mat_idx})

        bin_data = b"".join(bin_chunks)
        gltf = {
            "asset": {"version": "2.0", "generator": "GtaDinoPokemon-v3.0.1-PBR-Vehicles"},
            "scene": 0,
            "scenes": [{"nodes": [0]}],
            "nodes": [{"mesh": 0, "name": "VehicleRoot"}],
            "meshes": [{"name": "VehicleMesh", "primitives": primitives}],
            "materials": self.materials,
            "samplers": [{"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497}],
            "images": gltf_images,
            "textures": self.textures,
            "buffers": [{"byteLength": len(bin_data)}],
            "bufferViews": buffer_views,
            "accessors": accessors,
        }
        js = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
        if len(js) % 4: js += b" " * (4 - len(js) % 4)
        total = 12 + 8 + len(js) + 8 + len(bin_data)
        with open(out_path, "wb") as f:
            f.write(struct.pack("<III", 0x46546C67, 2, total))
            f.write(struct.pack("<II", len(js), 0x4E4F534A))
            f.write(js)
            f.write(struct.pack("<II", len(bin_data), 0x004E4942))
            f.write(bin_data)
        return sum(len(p["idx"]) // 3 for p in self.prims.values())


def make_curved_lower_ring(z, y_bot, y_belt, w_bot, w_belt, crown=0.055):
    h = max(0.18, y_belt - y_bot)
    y1 = y_bot + h * 0.14
    y2 = y_bot + h * 0.42
    y3 = y_bot + h * 0.76
    w_mid = max(w_bot, w_belt) * 1.045
    w_hi  = w_belt * 1.02
    return [
        (-w_bot * 0.78, y_bot,                z),
        ( w_bot * 0.78, y_bot,                z),
        ( w_bot * 1.00, y1,                   z),
        ( w_mid,        y2,                   z),
        ( w_hi,         y3,                   z),
        ( w_belt * 0.96, y_belt,              z),
        ( w_belt * 0.68, y_belt + crown*0.68, z),
        ( w_belt * 0.28, y_belt + crown,      z),
        (-w_belt * 0.28, y_belt + crown,      z),
        (-w_belt * 0.68, y_belt + crown*0.68, z),
        (-w_belt * 0.96, y_belt,              z),
        (-w_hi,         y3,                   z),
        (-w_mid,        y2,                   z),
        (-w_bot * 1.00, y1,                   z),
    ]

def make_curved_greenhouse_ring(z, y_belt, y_top, w_belt, w_top):
    h = max(0.05, y_top - y_belt)
    y1 = y_belt + h * 0.38
    y2 = y_belt + h * 0.74
    w1 = w_belt * 0.94 + (w_top - w_belt) * 0.28
    w2 = w_belt * 0.94 + (w_top - w_belt) * 0.68
    return [
        (-w_belt * 0.92, y_belt, z),
        ( w_belt * 0.92, y_belt, z),
        ( w1,            y1,     z),
        ( w2,            y2,     z),
        ( w_top * 0.94,  y_top,  z),
        ( w_top * 0.45,  y_top + 0.025, z),
        (-w_top * 0.45,  y_top + 0.025, z),
        (-w_top * 0.94,  y_top,  z),
        (-w2,            y2,     z),
        (-w1,            y1,     z),
    ]


def build_v30_car(out_name, lower_ctrl, cabin_z0, cabin_z1, roof_z0, roof_z1, y_belt, y_roof, w_belt, w_roof,
                  wheels, wheel_r, wheel_w, style="sedan"):
    b = GlbBuilder()
    is_police = (style == "police")

    m_paint    = b.add_material("BodyPaint",    [0.95, 0.96, 0.98, 1.0], metallic=0.68, roughness=0.20,
                                albedo_png=CAR_TEX["paint"][0], normal_png=CAR_TEX["paint"][1], mr_png=CAR_TEX["paint"][2])
    m_dark     = b.add_material("DarkTrim",     [0.85, 0.85, 0.88, 1.0], metallic=0.24, roughness=0.52,
                                albedo_png=CAR_TEX["trim"][0], normal_png=CAR_TEX["trim"][1], mr_png=CAR_TEX["trim"][2])
    m_interior = b.add_material("InteriorDark", [0.90, 0.90, 0.92, 1.0], metallic=0.05, roughness=0.82,
                                albedo_png=CAR_TEX["interior"][0], normal_png=CAR_TEX["interior"][1])
    m_glass    = b.add_material("TintedGlass",  [0.06, 0.10, 0.15, 0.56], metallic=0.28, roughness=0.04, alpha_blend=True)
    m_chrome   = b.add_material("ChromeTrim",   [0.96, 0.97, 0.99, 1.0], metallic=0.94, roughness=0.16,
                                albedo_png=CAR_TEX["chrome"][0], normal_png=CAR_TEX["chrome"][1], mr_png=CAR_TEX["chrome"][2])
    m_tire     = b.add_material("RubberTire",   [0.95, 0.95, 0.95, 1.0], metallic=0.03, roughness=0.86,
                                albedo_png=CAR_TEX["tire"][0], normal_png=CAR_TEX["tire"][1], mr_png=CAR_TEX["tire"][2])
    m_rotor    = b.add_material("BrakeRotor",   [0.62, 0.64, 0.67, 1.0], metallic=0.86, roughness=0.32)
    m_caliper  = b.add_material("SirenRed",     [0.86, 0.12, 0.10, 1.0], metallic=0.38, roughness=0.28)
    m_head     = b.add_material("HeadLED",      [1.00, 1.00, 1.00, 1.0], metallic=0.08, roughness=0.08,
                                emissive=[0.78, 0.80, 0.82], albedo_png=CAR_TEX["headled"])
    m_tail     = b.add_material("TailLED",      [1.00, 1.00, 1.00, 1.0], metallic=0.08, roughness=0.12,
                                emissive=[0.72, 0.08, 0.06], albedo_png=CAR_TEX["tailled"])
    m_plate    = b.add_material("LicensePlate", [1.00, 1.00, 1.00, 1.0], metallic=0.06, roughness=0.35,
                                albedo_png=CAR_TEX["plate"])
    m_white    = b.add_material("PoliceWhite",  [1.00, 1.00, 1.00, 1.0], metallic=0.45, roughness=0.20,
                                albedo_png=CAR_TEX["police_white"], normal_png=CAR_TEX["paint"][1])
    m_roofwhite = b.add_material("PoliceRoofWhite", [0.96, 0.97, 0.99, 1.0], metallic=0.52, roughness=0.18,
                                 albedo_png=CAR_TEX["paint"][0], normal_png=CAR_TEX["paint"][1], mr_png=CAR_TEX["paint"][2])
    m_redbar   = b.add_material("SirenRed",     [1.00, 0.06, 0.06, 1.0], metallic=0.15, roughness=0.10, emissive=[1.0, 0.05, 0.05])
    m_bluebar  = b.add_material("SirenBlue",    [0.06, 0.42, 1.00, 1.0], metallic=0.15, roughness=0.10, emissive=[0.06, 0.40, 1.0])

    m_polblack = b.add_material("DarkTrim",     [0.06, 0.07, 0.09, 1.0], metallic=0.68, roughness=0.18,
                                albedo_png=CAR_TEX["paint"][0], normal_png=CAR_TEX["paint"][1], mr_png=CAR_TEX["paint"][2])
    body_mat = m_polblack if is_police else m_paint

    sampled = sample_profile(lower_ctrl, n_samples=20)
    b.add_loft(body_mat, [make_curved_lower_ring(*s) for s in sampled], cap_start=True, cap_end=True, uv_scale=(2.0, 2.0))

    if style == "pickup":
        bed_z0 = lower_ctrl[0][0] + 0.14
        bed_z1 = cabin_z0 - 0.08
        bed_cz = (bed_z0 + bed_z1) * 0.5
        bed_len = max(0.8, bed_z1 - bed_z0)
        b.add_box(m_dark, 0.0, y_belt - 0.02, bed_cz, w_belt * 1.56, 0.06, bed_len)
        for sx in (-1.0, 1.0):
            b.add_rounded_box(m_dark, sx * w_belt * 0.88, y_belt + 0.04, bed_cz, 0.13, 0.07, bed_len + 0.08, bevel=0.02)
        b.add_rounded_box(m_dark, 0.0, y_belt + 0.04, bed_z0 - 0.02, w_belt * 1.80, 0.07, 0.12, bevel=0.02)

    cz_mid = (cabin_z0 + cabin_z1) * 0.5
    b.add_rounded_box(m_interior, 0.0, y_belt + 0.08, cabin_z1 - 0.28, w_belt * 1.48, 0.22, 0.38, bevel=0.04)
    b.add_rounded_box(m_dark,    -w_belt * 0.36, y_belt + 0.18, cabin_z1 - 0.46, 0.28, 0.28, 0.05, bevel=0.02)
    for sx in (-0.36, 0.36):
        b.add_rounded_box(m_interior, sx * w_belt, y_belt + 0.17, cz_mid - 0.06, 0.44, 0.42, 0.18, bevel=0.04)
        b.add_rounded_box(m_interior, sx * w_belt, y_belt + 0.40, cz_mid - 0.10, 0.22, 0.15, 0.11, bevel=0.03)
    if (cabin_z1 - cabin_z0) > 1.55:
        b.add_rounded_box(m_interior, 0.0, y_belt + 0.15, cabin_z0 + 0.34, w_belt * 1.42, 0.36, 0.22, bevel=0.04)

    roof_mat = m_roofwhite if is_police else body_mat
    roof_rings = []
    for f, z_r in [(0.0, roof_z0), (0.25, roof_z0 + (roof_z1-roof_z0)*0.25),
                   (0.75, roof_z0 + (roof_z1-roof_z0)*0.75), (1.0, roof_z1)]:
        arch = math.sin(f * math.pi) * 0.035
        wr = w_roof * (0.98 + 0.03 * math.sin(f * math.pi))
        roof_rings.append([
            (-wr,       y_roof - 0.02 + arch, z_r),
            ( wr,       y_roof - 0.02 + arch, z_r),
            ( wr*0.86,  y_roof + 0.04 + arch, z_r),
            ( 0.0,      y_roof + 0.065 + arch, z_r),
            (-wr*0.86,  y_roof + 0.04 + arch, z_r),
        ])
    b.add_loft(roof_mat, roof_rings, cap_start=True, cap_end=True)

    for sx in (-1.0, 1.0):
        b.add_pillar(body_mat, (sx * w_belt * 0.87, y_belt + 0.01, cabin_z1 - 0.04), (sx * w_roof * 0.90, y_roof - 0.018, roof_z1 - 0.03), r=0.032)
        b.add_pillar(body_mat, (sx * w_belt * 0.87, y_belt + 0.01, cabin_z0 + 0.04), (sx * w_roof * 0.90, y_roof - 0.018, roof_z0 + 0.03), r=0.040)
        if (cabin_z1 - cabin_z0) > 1.45:
            b.add_pillar(m_dark, (sx * w_belt * 0.89, y_belt + 0.01, cz_mid), (sx * w_roof * 0.92, y_roof - 0.010, cz_mid), r=0.028)
        if style == "suv":
            z_c = (cz_mid + cabin_z0) * 0.52
            b.add_pillar(m_dark, (sx * w_belt * 0.89, y_belt + 0.01, z_c), (sx * w_roof * 0.92, y_roof - 0.012, z_c), r=0.028)

    g_rings = [
        make_curved_greenhouse_ring(cabin_z0 + 0.03, y_belt + 0.02, y_belt + 0.09, w_belt * 0.90, w_belt * 0.85),
        make_curved_greenhouse_ring(roof_z0 + 0.02,  y_belt + 0.02, y_roof - 0.01, w_belt * 0.91, w_roof * 0.95),
        make_curved_greenhouse_ring(cz_mid,          y_belt + 0.02, y_roof + 0.01, w_belt * 0.92, w_roof * 0.96),
        make_curved_greenhouse_ring(roof_z1 - 0.02,  y_belt + 0.02, y_roof - 0.01, w_belt * 0.91, w_roof * 0.95),
        make_curved_greenhouse_ring(cabin_z1 - 0.03, y_belt + 0.02, y_belt + 0.09, w_belt * 0.90, w_belt * 0.85),
    ]
    b.add_loft(m_glass, g_rings, cap_start=True, cap_end=True)

    front_s = lower_ctrl[-1]; rear_s = lower_ctrl[0]
    fz, fy_bot, fy_belt, fw = front_s[0], front_s[1], front_s[2], front_s[4]
    rz, ry_bot, ry_belt, rw = rear_s[0],  rear_s[1],  rear_s[2],  rear_s[4]

    b.add_rounded_box(m_dark, 0.0, fy_bot + 0.075, fz + 0.012, fw * 1.44, 0.10, 0.09, bevel=0.025)
    grille_h = 0.34 if style in ("suv", "pickup") else 0.24
    grille_y = fy_bot + (fy_belt - fy_bot) * 0.56
    b.add_rounded_box(m_dark, 0.0, grille_y, fz + 0.04, fw * 1.08, grille_h, 0.08, bevel=0.02)
    b.add_rounded_box(m_chrome, 0.0, grille_y + grille_h*0.48, fz + 0.07, fw * 1.10, 0.028, 0.035, bevel=0.01)
    b.add_rounded_box(m_chrome, 0.0, grille_y - grille_h*0.48, fz + 0.07, fw * 1.04, 0.028, 0.035, bevel=0.01)
    for dy in (-grille_h*0.20, 0.0, grille_h*0.20):
        b.add_box(m_chrome, 0.0, grille_y + dy, fz + 0.075, fw * 0.96, 0.022, 0.025)

    b.add_box(m_plate, 0.0, fy_bot + 0.18, fz + 0.095, 0.36, 0.18, 0.018)
    b.add_box(m_plate, 0.0, ry_bot + 0.28, rz - 0.075, 0.36, 0.18, 0.018)

    hl_y = fy_bot + (fy_belt - fy_bot) * 0.78
    tl_y = ry_bot + (ry_belt - ry_bot) * 0.78
    for sx in (-1.0, 1.0):
        b.add_rounded_box(m_dark, sx * fw * 0.72, hl_y, fz + 0.01, 0.44, 0.15, 0.09, bevel=0.02)
        b.add_box(m_head,         sx * fw * 0.72, hl_y, fz + 0.055, 0.39, 0.115, 0.025)
        b.add_rounded_box(m_dark, sx * rw * 0.68, tl_y, rz - 0.01, 0.50, 0.16, 0.09, bevel=0.02)
        b.add_box(m_tail,         sx * rw * 0.68, tl_y, rz - 0.055, 0.45, 0.12, 0.025)
        b.add_box(m_dark,             sx * (w_belt + 0.04), y_belt + 0.05, cabin_z1 - 0.28, 0.11, 0.04, 0.06)
        b.add_rounded_box(body_mat,   sx * (w_belt + 0.14), y_belt + 0.09, cabin_z1 - 0.30, 0.19, 0.11, 0.15, bevel=0.03)
        b.add_rounded_box(m_chrome, sx * (w_belt + 0.035), y_belt - 0.10, cz_mid + 0.14, 0.035, 0.038, 0.17, bevel=0.01)
        if (cabin_z1 - cabin_z0) > 1.50:
            b.add_rounded_box(m_chrome, sx * (w_belt + 0.035), y_belt - 0.10, cz_mid - 0.62, 0.035, 0.038, 0.17, bevel=0.01)

    if style in ("muscle", "concept"):
        b.add_box(m_tail, 0.0, tl_y, rz - 0.052, rw * 1.12, 0.055, 0.02)

    b.add_rounded_box(m_dark, 0.0, ry_bot + 0.09, rz - 0.04, rw * 1.68, 0.16, 0.12, bevel=0.03)
    ex_xs = (-0.64, -0.48, 0.48, 0.64) if style in ("muscle", "concept") else (-0.56, 0.56)
    for sx in ex_xs:
        b.add_rounded_box(m_chrome, sx, ry_bot + 0.09, rz - 0.09, 0.11, 0.08, 0.13, bevel=0.02)

    if style == "muscle":
        b.add_rounded_box(body_mat, 0.0, y_belt + 0.06, 1.42, 0.72, 0.07, 1.15, bevel=0.03)
        b.add_rounded_box(m_dark,   0.0, ry_belt + 0.15, rz + 0.18, rw * 1.82, 0.055, 0.22, bevel=0.02)
        for sx in (-0.56, 0.56):
            b.add_box(m_dark, sx, ry_belt + 0.07, rz + 0.18, 0.06, 0.14, 0.14)
    elif style == "concept":
        for sx in (-1.0, 1.0):
            b.add_rounded_box(m_dark, sx * (w_belt + 0.015), y_belt * 0.64, -0.58, 0.07, 0.34, 0.62, bevel=0.02)
        b.add_rounded_box(m_dark, 0.0, ry_belt + 0.22, rz + 0.20, rw * 1.86, 0.05, 0.26, bevel=0.02)
        for sx in (-0.62, 0.62):
            b.add_box(m_dark, sx, ry_belt + 0.10, rz + 0.20, 0.05, 0.22, 0.16)
    elif style == "suv":
        roof_cz = (roof_z0 + roof_z1) * 0.5
        roof_len = roof_z1 - roof_z0
        for sx in (-w_roof * 0.84, w_roof * 0.84):
            b.add_rounded_box(m_chrome, sx, y_roof + 0.08, roof_cz, 0.055, 0.05, roof_len * 0.90, bevel=0.015)
        for sx in (-1.0, 1.0):
            b.add_rounded_box(m_dark, sx * (w_belt * 0.98), 0.30, 0.0, 0.14, 0.06, 1.85, bevel=0.02)
    elif style == "pickup":
        for sx in (-1.0, 1.0):
            b.add_rounded_box(m_chrome, sx * (w_belt * 0.99), 0.34, 0.20, 0.14, 0.065, 1.75, bevel=0.02)
    elif style == "police":
        roof_cz = (roof_z0 + roof_z1) * 0.5
        for sx in (-1.0, 1.0):
            b.add_rounded_box(m_white, sx * (w_belt + 0.025), y_belt * 0.63, cz_mid, 0.045, (y_belt - 0.28) * 0.72, (cabin_z1 - cabin_z0) * 0.78, bevel=0.01)
        b.add_rounded_box(m_dark, -0.46, fy_bot + 0.36, fz + 0.16, 0.09, 0.52, 0.14, bevel=0.02)
        b.add_rounded_box(m_dark,  0.46, fy_bot + 0.36, fz + 0.16, 0.09, 0.52, 0.14, bevel=0.02)
        b.add_rounded_box(m_dark,  0.00, fy_bot + 0.48, fz + 0.19, 1.04, 0.075, 0.09, bevel=0.02)
        b.add_rounded_box(m_dark,  0.00, fy_bot + 0.22, fz + 0.19, 1.04, 0.075, 0.09, bevel=0.02)
        b.add_rounded_box(m_dark,    0.00, y_roof + 0.07, roof_cz + 0.10, 1.20, 0.065, 0.22, bevel=0.02)
        b.add_rounded_box(m_redbar, -0.33, y_roof + 0.11, roof_cz + 0.10, 0.48, 0.095, 0.20, bevel=0.02)
        b.add_rounded_box(m_bluebar, 0.33, y_roof + 0.11, roof_cz + 0.10, 0.48, 0.095, 0.20, bevel=0.02)
        b.add_rounded_box(m_dark, -w_belt * 0.96, y_belt + 0.20, cabin_z1 - 0.16, 0.14, 0.14, 0.16, bevel=0.04)

    min_sill_y = min(s[1] for s in lower_ctrl)
    for (wx_raw, wz) in wheels:
        sign_w = 1.0 if wx_raw > 0 else -1.0
        wx = sign_w * (max(abs(wx_raw), w_belt * 0.99) + 0.03)
        b.add_wheel_arch_trim(m_polblack, wx, wheel_r, wz, wheel_r + 0.055, wheel_w, y_min_clip=max(min_sill_y, wheel_r * 0.55))
        b.add_wheel(m_tire, m_chrome, m_rotor, m_caliper, wx, wheel_r, wz, wheel_r, wheel_w, segs=28)

    out_path = os.path.join(OUT_DIR, out_name)
    tris = b.save(out_path)
    print(f"Saved v3.0.1 PBR {out_name}: {os.path.getsize(out_path)//1024} KB, {tris} tris, {len(b.images)} embedded PNGs")


build_v30_car("car_sedan.glb",
    lower_ctrl=[
        (-2.26, 0.25, 0.88, 0.78, 0.88, 0.04), (-1.82, 0.21, 0.94, 0.90, 0.96, 0.05),
        (-0.82, 0.21, 0.94, 0.92, 0.98, 0.04), ( 0.86, 0.21, 0.92, 0.92, 0.97, 0.05),
        ( 1.66, 0.21, 0.86, 0.90, 0.95, 0.07), ( 2.12, 0.23, 0.76, 0.84, 0.90, 0.06),
        ( 2.28, 0.26, 0.66, 0.74, 0.82, 0.04),
    ],
    cabin_z0=-1.34, cabin_z1=0.90, roof_z0=-0.76, roof_z1=0.34, y_belt=0.93, y_roof=1.44, w_belt=0.96, w_roof=0.73,
    wheels=[(-0.90, 1.38), (0.90, 1.38), (-0.90, -1.36), (0.90, -1.36)], wheel_r=0.36, wheel_w=0.25, style="sedan")

build_v30_car("car_muscle.glb",
    lower_ctrl=[
        (-2.32, 0.22, 0.92, 0.86, 0.96, 0.04), (-1.76, 0.19, 0.97, 0.98, 1.06, 0.05),
        (-0.68, 0.19, 0.95, 0.97, 1.04, 0.04), ( 0.84, 0.19, 0.94, 0.96, 1.02, 0.06),
        ( 1.78, 0.20, 0.90, 0.94, 1.00, 0.08), ( 2.22, 0.22, 0.82, 0.86, 0.94, 0.06),
        ( 2.36, 0.24, 0.72, 0.78, 0.86, 0.04),
    ],
    cabin_z0=-1.30, cabin_z1=0.78, roof_z0=-0.62, roof_z1=0.22, y_belt=0.94, y_roof=1.35, w_belt=1.02, w_roof=0.74,
    wheels=[(-0.96, 1.42), (0.96, 1.42), (-0.98, -1.36), (0.98, -1.36)], wheel_r=0.37, wheel_w=0.28, style="muscle")

build_v30_car("car_suv.glb",
    lower_ctrl=[
        (-2.36, 0.36, 1.12, 0.90, 1.00, 0.04), (-1.84, 0.34, 1.14, 0.98, 1.06, 0.04),
        (-0.48, 0.34, 1.14, 0.98, 1.06, 0.04), ( 0.94, 0.34, 1.12, 0.98, 1.05, 0.05),
        ( 1.82, 0.34, 1.08, 0.95, 1.02, 0.06), ( 2.22, 0.36, 1.02, 0.90, 0.96, 0.05),
        ( 2.36, 0.38, 0.94, 0.82, 0.90, 0.03),
    ],
    cabin_z0=-2.12, cabin_z1=0.98, roof_z0=-1.86, roof_z1=0.46, y_belt=1.13, y_roof=1.82, w_belt=1.04, w_roof=0.84,
    wheels=[(-0.96, 1.44), (0.96, 1.44), (-0.96, -1.44), (0.96, -1.44)], wheel_r=0.43, wheel_w=0.29, style="suv")

build_v30_car("car_pickup.glb",
    lower_ctrl=[
        (-2.52, 0.40, 1.12, 0.92, 1.02, 0.03), (-1.82, 0.38, 1.13, 0.98, 1.06, 0.03),
        (-0.52, 0.38, 1.13, 0.98, 1.06, 0.03), ( 1.02, 0.38, 1.12, 0.98, 1.06, 0.05),
        ( 1.92, 0.38, 1.10, 0.96, 1.04, 0.06), ( 2.34, 0.40, 1.04, 0.90, 0.98, 0.05),
        ( 2.48, 0.42, 0.96, 0.84, 0.92, 0.03),
    ],
    cabin_z0=-0.62, cabin_z1=1.04, roof_z0=-0.50, roof_z1=0.56, y_belt=1.12, y_roof=1.86, w_belt=1.04, w_roof=0.84,
    wheels=[(-0.98, 1.58), (0.98, 1.58), (-0.98, -1.52), (0.98, -1.52)], wheel_r=0.45, wheel_w=0.31, style="pickup")

build_v30_car("car_concept.glb",
    lower_ctrl=[
        (-2.28, 0.16, 0.86, 0.90, 1.02, 0.04), (-1.72, 0.15, 0.90, 1.00, 1.08, 0.05),
        (-0.58, 0.15, 0.88, 0.99, 1.07, 0.04), ( 0.82, 0.15, 0.82, 0.98, 1.05, 0.05),
        ( 1.66, 0.15, 0.72, 0.94, 1.00, 0.06), ( 2.12, 0.16, 0.60, 0.84, 0.92, 0.05),
        ( 2.32, 0.18, 0.50, 0.72, 0.82, 0.03),
    ],
    cabin_z0=-1.18, cabin_z1=0.82, roof_z0=-0.54, roof_z1=0.18, y_belt=0.85, y_roof=1.20, w_belt=1.04, w_roof=0.68,
    wheels=[(-0.98, 1.38), (0.98, 1.38), (-1.00, -1.34), (1.00, -1.34)], wheel_r=0.36, wheel_w=0.30, style="concept")

build_v30_car("car_police.glb",
    lower_ctrl=[
        (-2.30, 0.25, 0.90, 0.82, 0.92, 0.04), (-1.82, 0.22, 0.96, 0.94, 1.00, 0.05),
        (-0.76, 0.22, 0.96, 0.95, 1.01, 0.04), ( 0.88, 0.22, 0.94, 0.95, 1.00, 0.05),
        ( 1.72, 0.22, 0.88, 0.92, 0.98, 0.07), ( 2.16, 0.24, 0.78, 0.86, 0.92, 0.06),
        ( 2.30, 0.26, 0.68, 0.76, 0.84, 0.04),
    ],
    cabin_z0=-1.36, cabin_z1=0.94, roof_z0=-0.82, roof_z1=0.38, y_belt=0.95, y_roof=1.46, w_belt=0.99, w_roof=0.75,
    wheels=[(-0.92, 1.40), (0.92, 1.40), (-0.92, -1.38), (0.92, -1.38)], wheel_r=0.38, wheel_w=0.26, style="police")
