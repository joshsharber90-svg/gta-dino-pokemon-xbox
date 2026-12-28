#!/usr/bin/env python3
"""v4.4.0 OKC sign atlas + police/plate decal update.

- Adds the public-domain Oklahoma I-235 shield look by reusing the existing
  Oklahoma interstate shield artwork (I-35 shield body) and the authentic
  digit glyphs already drawn on the I-240 ('2') and I-35 ('3','5') shields.
- Adds mixed-case OKC street blades (same green/white-border style as the
  existing blades) for real streets verified in OpenStreetMap:
  N Broadway Ave, S Walker Ave, W Main St, S Shields Blvd, S Western Ave,
  S Santa Fe Ave, S Robinson Ave, E Reno Ave.
- Police side livery -> OKCPD 2012+ solid black with large white 'Police'.
- Rear plates -> 2024 Oklahoma 'star 46' red plate style ('Imagine That').
Source shield SVGs: Wikimedia Commons I-235 (OK).svg / I-35 (OK).svg (public domain).
"""
import os, json
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

ROOT = "/workspace/gta-dino-pokemon-xbox"
SRC_ATLAS = "/workspace/v44-backup/okc_signs.png"
SRC_DECAL = "/workspace/v44-backup/okc_police_decal.png"
OUT_ATLAS = os.path.join(ROOT, "assets/textures/okc_signs.png")
OUT_DECAL = os.path.join(ROOT, "assets/textures/okc_police_decal.png")
FONT_BOLD = "/usr/share/fonts/truetype/sand-box/google/Overpass/Overpass-VariableFont_wght.ttf"

def font(size, weight="Bold"):
    f = ImageFont.truetype(FONT_BOLD, size)
    try:
        f.set_variation_by_name(weight)
    except Exception:
        pass
    return f

atlas = Image.open(SRC_ATLAS).convert("RGBA")
A = np.array(atlas)
regions = {}

# ---- I-235 shield -------------------------------------------------------
shield = atlas.crop((40, 30, 460, 450))  # I-35 Oklahoma shield incl. transparent margin
S = np.array(shield).astype(int)
BLUE = np.array([0, 63, 135, 255])
# erase '35' digits (glyph box x 117..379, y 167..347 in atlas -> local -40,-30)
S[167-30-6:347-30+6, 117-40-6:379-40+6] = BLUE
shield = Image.fromarray(S.astype(np.uint8))

def glyph(x0, y0, x1, y1):
    g = atlas.crop((x0, y0, x1 + 1, y1 + 1))
    ga = np.array(g).astype(int)
    # alpha = whiteness of the glyph (keep antialiased edges)
    lum = ga[:, :, :3].min(axis=2)
    alpha = np.clip((lum - 70) * (255.0 / 170.0), 0, 255)
    out = np.zeros_like(ga)
    out[:, :, :3] = 255
    out[:, :, 3] = alpha
    return Image.fromarray(out.astype(np.uint8))

g2 = glyph(1020, 177, 1126, 335)
g3 = glyph(117, 167, 234, 347)
g5 = glyph(262, 170, 379, 347)
target_h = 150
def scaled(g):
    w = int(round(g.width * target_h / g.height))
    return g.resize((w, target_h), Image.LANCZOS)
g2, g3, g5 = scaled(g2), scaled(g3), scaled(g5)
gap = 10
total = g2.width + g3.width + g5.width + 2 * gap
x = (shield.width - total) // 2
y = 150
for g in (g2, g3, g5):
    shield.alpha_composite(g, (x, y))
    x += g.width + gap

# paste shield into free lower-left area
px, py = 60, 1060
atlas.alpha_composite(shield, (px, py))
# shield content bbox inside crop
sa = np.array(shield)[:, :, 3] > 20
ys, xs = np.where(sa)
regions["I-235 Oklahoma shield"] = [px + int(xs.min()), py + int(ys.min()), px + int(xs.max()) + 1, py + int(ys.max()) + 1]

# ---- street blades ------------------------------------------------------
GREEN = (0, 92, 66, 255)
WHITE = (240, 242, 238, 255)
blade_src = atlas.crop((40, 520, 1000, 670))  # existing SE 83rd St blade (960x150)

def make_blade(direction, name, suffix):
    b = blade_src.copy()
    d = ImageDraw.Draw(b)
    # repaint interior green, keep white border + rounded corners
    d.rounded_rectangle((22, 22, b.width - 23, b.height - 23), radius=14, fill=GREEN)
    f_main = font(92, "SemiBold")
    f_small = font(54, "SemiBold")
    parts = []
    if direction:
        parts.append((direction, f_small))
    parts.append((name, f_main))
    if suffix:
        parts.append((suffix, f_small))
    widths = [d.textlength(t, font=f) for t, f in parts]
    spacing = 16
    tw = sum(widths) + spacing * (len(parts) - 1)
    cx = (b.width - tw) / 2
    baseline = 104
    for (t, f), w in zip(parts, widths):
        d.text((cx, baseline), t, font=f, fill=WHITE, anchor="ls")
        cx += w + spacing
    return b

blades = [
    ("N Broadway Ave", "N", "Broadway", "Ave"),
    ("S Walker Ave", "S", "Walker", "Ave"),
    ("W Main St", "W", "Main", "St"),
    ("S Shields Blvd", "S", "Shields", "Blvd"),
    ("S Western Ave", "S", "Western", "Ave"),
    ("S Santa Fe Ave", "S", "Santa Fe", "Ave"),
    ("S Robinson Ave", "S", "Robinson", "Ave"),
    ("E Reno Ave", "E", "Reno", "Ave"),
]
for i, (label, dr, nm, sf) in enumerate(blades):
    bl = make_blade(dr, nm, sf)
    bw, bh = 356, 56  # source blade 960x150 -> keep ~6.4:1 aspect
    bl = bl.resize((bw, bh), Image.LANCZOS)
    bx = 1300 + (i // 4) * 372
    by = 1040 + (i % 4) * 120
    atlas.alpha_composite(bl, (bx, by))
    regions[label] = [bx, by, bx + bw, by + bh]

atlas.save(OUT_ATLAS)
W, H = atlas.size
uv = {k: [round(v[0] / W, 5), round(v[1] / H, 5), round(v[2] / W, 5), round(v[3] / H, 5)] for k, v in regions.items()}
json.dump({"regions_px": regions, "uv": uv}, open(os.path.join(ROOT, "assets_staging/v44-research/sign_regions.json"), "w"), indent=1)
print(json.dumps(uv, indent=1))

# ---- Police livery + 2024 Oklahoma plates -------------------------------
dec = Image.open(SRC_DECAL).convert("RGBA")
DW, DH = dec.size  # 1024x512
d = ImageDraw.Draw(dec)
# Top half (v 0.02..0.49): OKCPD side livery. 2012+ redesign: solid black, large white 'Police'.
d.rectangle((0, 0, DW, DH // 2 - 1), fill=(8, 8, 10, 255))
f_police = font(150, "ExtraBold")
d.text((DW * 0.56, DH * 0.25), "Police", font=f_police, fill=(245, 245, 245, 255), anchor="mm")
# City seal on the upper front quarter of the door: gold ring + star
cx, cy, R = 150, DH * 0.25, 92
d.ellipse((cx - R, cy - R, cx + R, cy + R), fill=(16, 16, 20, 255), outline=(212, 172, 64, 255), width=8)
import math
pts = []
for k in range(10):
    ang = -math.pi / 2 + k * math.pi / 5
    rr = 66 if k % 2 == 0 else 28
    pts.append((cx + rr * math.cos(ang), cy + rr * math.sin(ang)))
d.polygon(pts, fill=(222, 180, 70, 255))
f_seal = font(17, "Bold")
d.text((cx, cy + R + 16), "OKLAHOMA CITY", font=f_seal, fill=(235, 235, 235, 255), anchor="mm")
d.text((DW * 0.56, DH * 0.43), "OKLAHOMA CITY POLICE", font=font(30, "SemiBold"), fill=(200, 200, 205, 255), anchor="mm")

def plate_2024(x0, y0, x1, y1, number, police=False):
    w, h = x1 - x0, y1 - y0
    d.rounded_rectangle((x0, y0, x1, y1), radius=18, fill=(196, 32, 38, 255), outline=(240, 240, 240, 255), width=4)
    # white star with 46 (Oklahoma's first state flag motif)
    sx, sy, sr = x0 + w * 0.13, y0 + h * 0.50, h * 0.27
    pts = []
    for k in range(10):
        ang = -math.pi / 2 + k * math.pi / 5
        rr = sr if k % 2 == 0 else sr * 0.42
        pts.append((sx + rr * math.cos(ang), sy + rr * math.sin(ang)))
    d.polygon(pts, fill=(245, 245, 245, 255))
    d.text((sx, sy + sr * 0.05), "46", font=font(int(h * 0.20), "ExtraBold"), fill=(196, 32, 38, 255), anchor="mm")
    d.text((x0 + w * 0.63, y0 + h * 0.17), "OKLAHOMA", font=font(int(h * 0.17), "Bold"), fill=(255, 255, 255, 255), anchor="mm")
    d.text((x0 + w * 0.63, y0 + h * 0.52), number, font=font(int(h * 0.34), "ExtraBold"), fill=(255, 255, 255, 255), anchor="mm")
    d.text((x0 + w * 0.63, y0 + h * 0.86), "IMAGINE THAT", font=font(int(h * 0.12), "SemiBold"), fill=(255, 232, 232, 255), anchor="mm")

# Bottom-left crop (u 0.02..0.48, v 0.54..0.96) is the rear plate quad.
d.rectangle((0, DH // 2, DW // 2 - 1, DH), fill=(0, 0, 0, 0))
plate_2024(int(0.02 * DW) + 2, int(0.54 * DH) + 2, int(0.48 * DW) - 2, int(0.96 * DH) - 2, "OKC-405")
# Bottom-right: police unit plate
d.rectangle((DW // 2, DH // 2, DW, DH), fill=(0, 0, 0, 0))
plate_2024(int(0.52 * DW) + 2, int(0.54 * DH) + 2, int(0.98 * DW) - 2, int(0.96 * DH) - 2, "OKCPD-9", police=True)
dec.save(OUT_DECAL)
print("decal written", dec.size)
