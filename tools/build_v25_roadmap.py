#!/usr/bin/env python3
"""
Generate v2.5.0 Expanded Oklahoma City Vector Roadmap (assets/textures/okc_roadmap.jpg)
Aligned 1:1 with World Map, Minimap, and 3P Radar bounds:
  X in [-1150.0, +1150.0] (span 2300.0 m)
  Z in [-1450.0,  +720.0] (span 2170.0 m)
"""
import json, math, os
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LAYOUT_PATH = os.path.join(ROOT, "assets", "data", "okc_layout.json")
ROADMAP_OUT = os.path.join(ROOT, "assets", "textures", "okc_roadmap.jpg")
PREV_DIR    = os.path.join(ROOT, "preview")
os.makedirs(PREV_DIR, exist_ok=True)

SIZE = 2048
MIN_X, MAX_X = -1150.0, 1150.0
MIN_Z, MAX_Z = -1450.0,  720.0
SPAN_X = MAX_X - MIN_X  # 2300.0
SPAN_Z = MAX_Z - MIN_Z  # 2170.0

def w2p(x, z):
    u = (x - MIN_X) / SPAN_X
    v = (z - MIN_Z) / SPAN_Z
    return (u * SIZE, v * SIZE)

def load_font(sz, bold=True):
    paths = [
        "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf" if bold else "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
    ]
    for p in paths:
        if os.path.exists(p):
            return ImageFont.truetype(p, sz)
    return ImageFont.load_default()

with open(LAYOUT_PATH, "r", encoding="utf-8") as f:
    buildings = json.load(f).get("buildings", [])

BG_LAND    = (241, 243, 244)
OUTER_LAND = (232, 236, 232)
PARK_GREEN = (195, 236, 178)
PARK_DARK  = (164, 218, 146)
WATER_BLUE = (148, 204, 250)
WATER_EDGE = (116, 178, 234)
BLDG_FILL  = (216, 222, 230)
BLDG_EDGE  = (182, 190, 204)
ROAD_CASE  = (194, 200, 210)
ROAD_WHITE = (255, 255, 255)
HWY_CASE   = (214, 140, 32)
HWY_FILL   = (254, 212, 98)
TEXT_DARK  = (38, 46, 58)
TEXT_HALO  = (255, 255, 255)

img = Image.new("RGB", (SIZE, SIZE), OUTER_LAND)
draw = ImageDraw.Draw(img)

# Downtown core highlight (-750..+750)
x0, y0 = w2p(-750, -750)
x1, y1 = w2p(750, 720)
draw.rectangle([x0, y0, x1, y1], fill=BG_LAND)

# Parks & greenbelts across expanded OKC
parks = [
    (-457.5, -232.5, 130, 120),   # Myriad Botanical Gardens
    (-292.5,  195.0, 170, 140),   # Scissortail Park
    (-480.0,  560.0, 280, 160),   # Capitol Hill / South Park
    ( 495.0,  560.0, 250, 160),   # SE OKC Park
    (-620.0, -980.0, 380, 280),   # Heritage Hills / Paseo Greenbelt
    ( 180.0, -1120.0, 260, 220),  # Oklahoma State Capitol Grounds
    (-860.0,  220.0, 220, 180),   # Wheeler District Riverfront Park
]
for cx, cz, w, d in parks:
    px0, py0 = w2p(cx - w/2, cz - d/2)
    px1, py1 = w2p(cx + w/2, cz + d/2)
    draw.rounded_rectangle([px0, py0, px1, py1], radius=12, fill=PARK_GREEN, outline=PARK_DARK, width=2)

# Oklahoma River sweeping E-W around z = +245m
river_pts = []
for rx in range(-1150, 1180, 60):
    rz = 245.0 + 18.0 * math.sin(rx * 0.0032)
    river_pts.append(w2p(rx, rz))
draw.line(river_pts, fill=WATER_EDGE, width=42, joint="curve")
draw.line(river_pts, fill=WATER_BLUE, width=34, joint="curve")

# Bricktown Canal + Myriad & Scissortail Ponds
for cx, cz, w, d in [
    (272.0, -60.0, 22, 220),
    (-305.0, -145.0, 48, 28),
    (-213.0,  128.0, 42, 26),
]:
    px0, py0 = w2p(cx - w/2, cz - d/2)
    px1, py1 = w2p(cx + w/2, cz + d/2)
    draw.rounded_rectangle([px0, py0, px1, py1], radius=6, fill=WATER_BLUE, outline=WATER_EDGE, width=2)

# All 334 OSM Building Footprints
for b in buildings:
    bx, bz, bw, bd = b["x"], b["z"], b["w"], b["d"]
    px0, py0 = w2p(bx - bw/2, bz - bd/2)
    px1, py1 = w2p(bx + bw/2, bz + bd/2)
    draw.rectangle([px0, py0, px1, py1], fill=BLDG_FILL, outline=BLDG_EDGE, width=1)

# Landmark Special Footprints
# Devon Tower (-412.5, -457.5)
px0, py0 = w2p(-412.5 - 34, -457.5 - 34); px1, py1 = w2p(-412.5 + 34, -457.5 + 34)
draw.rectangle([px0, py0, px1, py1], fill=(182, 206, 232), outline=(112, 146, 186), width=3)
# Paycom Center Arena (-45, 45)
px0, py0 = w2p(-45 - 46, 45 - 46); px1, py1 = w2p(-45 + 46, 45 + 46)
draw.ellipse([px0, py0, px1, py1], fill=(246, 214, 174), outline=(202, 132, 54), width=3)
# WD Distributing (40, 375)
px0, py0 = w2p(40 - 44, 375 - 34); px1, py1 = w2p(40 + 44, 375 + 34)
draw.rectangle([px0, py0, px1, py1], fill=(236, 210, 192), outline=(186, 108, 64), width=3)
# Oklahoma State Capitol (180, -1120)
px0, py0 = w2p(180 - 48, -1120 - 38); px1, py1 = w2p(180 + 48, -1120 + 38)
draw.rectangle([px0, py0, px1, py1], fill=(238, 232, 216), outline=(168, 152, 118), width=3)
# OKC Customs Garage (260, 180)
px0, py0 = w2p(260 - 24, 180 - 18); px1, py1 = w2p(260 + 24, 180 + 18)
draw.rectangle([px0, py0, px1, py1], fill=(214, 224, 238), outline=(72, 118, 188), width=2)
# 3 Dealership Lots
for dx, dz in [(90, -450), (90, 450), (-90, 450)]:
    px0, py0 = w2p(dx - 24, dz - 18); px1, py1 = w2p(dx + 24, dz + 18)
    draw.rectangle([px0, py0, px1, py1], fill=(224, 226, 232), outline=(140, 148, 162), width=2)

# Local grid streets across expanded OKC
for s in range(-1080, 1150, 180):
    px, _ = w2p(s, 0)
    draw.line([px, 0, px, SIZE], fill=(214, 219, 226), width=8)
    draw.line([px, 0, px, SIZE], fill=(252, 253, 254), width=5)
for s in range(-1350, 720, 180):
    _, py = w2p(0, s)
    draw.line([0, py, SIZE, py], fill=(214, 219, 226), width=8)
    draw.line([0, py, SIZE, py], fill=(252, 253, 254), width=5)

# Major OKC Arterials
AVENUES_X = [-540.0, -360.0, -180.0, 0.0, 180.0, 360.0, 540.0]
AVENUES_Z = [-1120.0, -900.0, -540.0, -360.0, -180.0, 0.0, 180.0, 360.0, 540.0]

for ax in AVENUES_X:
    px, _ = w2p(ax, 0)
    is_hwy = (ax == 180.0)
    draw.line([px, 0, px, SIZE], fill=HWY_CASE if is_hwy else ROAD_CASE, width=22 if is_hwy else 16)
    draw.line([px, 0, px, SIZE], fill=HWY_FILL if is_hwy else ROAD_WHITE, width=16 if is_hwy else 11)

for az in AVENUES_Z:
    _, py = w2p(0, az)
    is_hwy = (az == 540.0)
    draw.line([0, py, SIZE, py], fill=HWY_CASE if is_hwy else ROAD_CASE, width=20 if is_hwy else 15)
    draw.line([0, py, SIZE, py], fill=HWY_FILL if is_hwy else ROAD_WHITE, width=14 if is_hwy else 10)

# Elevated I-40 Crosstown Expressway at z = +125m (x = -1150..+1150) + 4 real exit ramps!
_, py_i40 = w2p(0, 125.0)
draw.line([0, py_i40, SIZE, py_i40], fill=HWY_CASE, width=28)
draw.line([0, py_i40, SIZE, py_i40], fill=HWY_FILL, width=20)
for ex in (-360.0, -180.0, 0.0, 180.0):
    rx0, ry0 = w2p(ex + 14.0, 125.0)
    rx1, ry1 = w2p(ex + 14.0, 182.0)
    draw.line([rx0, ry0, rx1, ry1], fill=HWY_CASE, width=12)
    draw.line([rx0, ry0, rx1, ry1], fill=HWY_FILL, width=7)

f_street = load_font(15, bold=True)
f_dist   = load_font(20, bold=True)
f_shield = load_font(14, bold=True)

def draw_halo_text(x, y, text, font, fill=TEXT_DARK, halo=TEXT_HALO):
    for ox in (-2, -1, 0, 1, 2):
        for oy in (-2, -1, 0, 1, 2):
            if ox == 0 and oy == 0: continue
            draw.text((x + ox, y + oy), text, font=font, fill=halo, anchor="mm")
    draw.text((x, y), text, font=font, fill=fill, anchor="mm")

# E-W Street labels
for wz, name in [
    (-1120.0, "NE 23RD ST (CAPITOL)"),
    (-900.0,  "NW 23RD ST"),
    (-540.0,  "NW 10TH ST"),
    (-360.0,  "W MAIN ST"),
    (-180.0,  "W SHERIDAN AVE"),
    (0.0,     "W RENO AVE"),
    (125.0,   "I-40 CROSSTOWN EXPY"),
    (360.0,   "SW 29TH ST / SE 83RD"),
    (540.0,   "I-240 CORRIDOR"),
]:
    px, py = w2p(-580.0 if wz != 125.0 else -640.0, wz)
    draw_halo_text(px, py, name, f_street)
    px2, py2 = w2p(580.0, wz)
    draw_halo_text(px2, py2, name, f_street)

# District watermarks
for wx, wz, label, col in [
    (-360.0,  -450.0, "DOWNTOWN OKC", (82, 102, 128)),
    ( 440.0,  -120.0, "BRICKTOWN", (126, 84, 68)),
    (  40.0,  -620.0, "AUTOMOBILE ALLEY", (92, 98, 114)),
    (-290.0,   195.0, "SCISSORTAIL PARK", (52, 114, 52)),
    (-450.0,  -230.0, "MYRIAD GARDENS", (52, 114, 52)),
    ( 180.0, -1240.0, "OKLAHOMA STATE CAPITOL", (118, 96, 56)),
    (-620.0,  -980.0, "HERITAGE HILLS / PASEO", (74, 104, 72)),
    (-860.0,   220.0, "WHEELER DISTRICT", (68, 102, 124)),
    (-480.0,   480.0, "CAPITOL HILL", (102, 86, 76)),
    (  60.0,   430.0, "SOUTH OKC • WD DISTRIBUTING", (118, 84, 62)),
]:
    px, py = w2p(wx, wz)
    draw_halo_text(px, py, label, f_dist, fill=col, halo=(248, 249, 250))

# Interstate shields (I-40, I-35, I-240)
for wx, wz, tag in [
    (-260, 125, "I-40"), (420, 125, "I-40"),
    (180, -300, "I-35"), (180, 320, "I-35"),
    (-200, 540, "I-240"), (420, 540, "I-240"),
]:
    px, py = w2p(wx, wz)
    draw.rounded_rectangle([px - 24, py - 14, px + 24, py + 14], radius=6, fill=(32, 92, 178), outline=(255, 255, 255), width=2)
    draw.rectangle([px - 22, py - 12, px + 22, py - 6], fill=(208, 42, 42))
    draw.text((px, py + 3), tag, font=f_shield, fill=(255, 255, 255), anchor="mm")

img.save(ROADMAP_OUT, "JPEG", quality=93, progressive=False, optimize=True)
img.resize((1024, 1024), Image.LANCZOS).save(os.path.join(PREV_DIR, "preview_v25_map.png"))
print(f"Saved {ROADMAP_OUT}: {os.path.getsize(ROADMAP_OUT):,} bytes (bounds X:[{MIN_X},{MAX_X}] Z:[{MIN_Z},{MAX_Z}])")
