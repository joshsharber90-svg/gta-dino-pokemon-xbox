#!/usr/bin/env python3
"""
v3.0.0 Real Oklahoma City Aerial Satellite Map & Terrain Builder
Fetches genuine high-resolution Esri World Imagery tiles for:
  1. assets/textures/okc_roadmap.jpg (2048x2048) — World Map & Minimap (X in [-1150,+1150], Z in [-1450,+720])
     Pure aerial satellite imagery with crisp subtle street/district labels and ZERO plain block building rectangles!
  2. assets/textures/okc_satellite.jpg (2048x2048) — 3D Terrain Ground (X,Z in [-750,+750])
"""
import math, os, urllib.request
from io import BytesIO
from concurrent.futures import ThreadPoolExecutor
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROADMAP_OUT = os.path.join(ROOT, "assets", "textures", "okc_roadmap.jpg")
GROUND_OUT  = os.path.join(ROOT, "assets", "textures", "okc_satellite.jpg")
PREV_DIR    = os.path.join(ROOT, "preview-v3")
os.makedirs(PREV_DIR, exist_ok=True)

# World origin anchor matching fetch_okc_map.py:
# Downtown OKC (35.4652, -97.5146) at world X=0, Z=-140
DT_LAT = 35.4652
DT_LON = -97.5146
DT_Z_ORIGIN = -140.0
M_PER_DEG_LAT = 111132.0
M_PER_DEG_LON = 111320.0 * math.cos(math.radians(DT_LAT))

HEADERS = {"User-Agent": "GtaDinoPokemonXbox/3.0 (OKC Satellite Map Builder)"}

def world_to_latlon(wx, wz):
    # +X = East, +Z = South
    lon = DT_LON + (wx / M_PER_DEG_LON)
    lat = DT_LAT - ((wz - DT_Z_ORIGIN) / M_PER_DEG_LAT)
    return lat, lon

def latlon_to_tile_f(lat, lon, zoom):
    n = 2 ** zoom
    xt = (lon + 180.0) / 360.0 * n
    lat_r = math.radians(lat)
    yt = (1.0 - math.asinh(math.tan(lat_r)) / math.pi) / 2.0 * n
    return xt, yt

def fetch_tile(args):
    zoom, tx, ty = args
    url = f"https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/{zoom}/{ty}/{tx}"
    for attempt in range(3):
        try:
            req = urllib.request.Request(url, headers=HEADERS)
            with urllib.request.urlopen(req, timeout=15) as resp:
                return (tx, ty, Image.open(BytesIO(resp.read())).convert("RGB"))
        except Exception as e:
            if attempt == 2:
                raise e

def fetch_sat_rect(lat_n, lon_w, lat_s, lon_e, zoom, out_w, out_h):
    x0f, y0f = latlon_to_tile_f(lat_n, lon_w, zoom)
    x1f, y1f = latlon_to_tile_f(lat_s, lon_e, zoom)
    tx0, tx1 = int(math.floor(x0f)), int(math.floor(x1f))
    ty0, ty1 = int(math.floor(y0f)), int(math.floor(y1f))
    coords = [(zoom, tx, ty) for ty in range(ty0, ty1 + 1) for tx in range(tx0, tx1 + 1)]
    print(f"Fetching {len(coords)} Esri World Imagery tiles at zoom {zoom}...")
    stitched = Image.new("RGB", ((tx1 - tx0 + 1) * 256, (ty1 - ty0 + 1) * 256))
    with ThreadPoolExecutor(max_workers=8) as ex:
        for tx, ty, tile in ex.map(fetch_tile, coords):
            stitched.paste(tile, ((tx - tx0) * 256, (ty - ty0) * 256))
    px0 = (x0f - tx0) * 256.0
    py0 = (y0f - ty0) * 256.0
    px1 = (x1f - tx0) * 256.0
    py1 = (y1f - ty0) * 256.0
    cropped = stitched.crop((px0, py0, px1, py1)).resize((out_w, out_h), Image.LANCZOS)
    return cropped

def load_font(sz, bold=True):
    paths = [
        "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf" if bold else "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
    ]
    for p in paths:
        if os.path.exists(p):
            return ImageFont.truetype(p, sz)
    return ImageFont.load_default()

def draw_halo_text(draw, x, y, text, font, fill=(255, 255, 255), halo=(10, 14, 22)):
    for ox in (-2, -1, 0, 1, 2):
        for oy in (-2, -1, 0, 1, 2):
            if ox == 0 and oy == 0:
                continue
            draw.text((x + ox, y + oy), text, font=font, fill=halo, anchor="mm")
    draw.text((x, y), text, font=font, fill=fill, anchor="mm")

# 1. World Map & Minimap Satellite Imagery: X in [-1150, +1150], Z in [-1450, +720]
lat_n, lon_w = world_to_latlon(-1150.0, -1450.0)
lat_s, lon_e = world_to_latlon( 1150.0,   720.0)
sat_map = fetch_sat_rect(lat_n, lon_w, lat_s, lon_e, zoom=16, out_w=2048, out_h=2048)

# Subtle contrast & sharpness boost so real roads, roofs, trees & parks pop cleanly on Xbox TV!
sat_map = ImageEnhance.Contrast(sat_map).enhance(1.10)
sat_map = ImageEnhance.Color(sat_map).enhance(1.08)
sat_map = ImageEnhance.Sharpness(sat_map).enhance(1.22)

# Overlay ONLY subtle, crisp district & major highway labels (NO plain block building shapes!)
draw = ImageDraw.Draw(sat_map)
MIN_X, MAX_X = -1150.0, 1150.0
MIN_Z, MAX_Z = -1450.0,  720.0
def w2p(x, z):
    return ((x - MIN_X) / (MAX_X - MIN_X) * 2048.0, (z - MIN_Z) / (MAX_Z - MIN_Z) * 2048.0)

f_dist = load_font(28, True)
f_road = load_font(20, True)
districts = [
    ("DOWNTOWN OKC",     -120, -120, (255, 244, 196)),
    ("BRICKTOWN",         340,  -40, (255, 204, 148)),
    ("MIDTOWN",          -180, -540, (226, 242, 255)),
    ("AUTOMOBILE ALLEY",   50, -450, (255, 198, 178)),
    ("SCISSORTAIL PARK", -120,  210, (186, 255, 198)),
    ("WHEELER DISTRICT", -820,  260, (255, 224, 166)),
    ("STATE CAPITOL",     180,-1160, (255, 246, 200)),
    ("SOUTH OKC / SE 83RD", 60, 420, (255, 232, 140)),
]
for label, wx, wz, col in districts:
    px, py = w2p(wx, wz)
    draw_halo_text(draw, px, py, label, f_dist, fill=col)

roads = [
    ("I-40 CROSSTOWN", -460,  110),
    ("I-40 CROSSTOWN",  460,  110),
    ("I-235 / US-77",   540, -520),
    ("N BROADWAY AVE",   10, -280),
    ("ROBINSON AVE",   -175,  -20),
    ("SHERIDAN AVE",   -240,  -95),
    ("RENO AVE",       -240,   45),
    ("NW 10TH ST",     -340, -560),
]
for label, wx, wz in roads:
    px, py = w2p(wx, wz)
    draw_halo_text(draw, px, py, label, f_road, fill=(242, 246, 252))

sat_map.save(ROADMAP_OUT, "JPEG", quality=90, optimize=True)
sat_map.resize((1024, 1024), Image.LANCZOS).save(os.path.join(PREV_DIR, "preview_v30_okc_satellite_map.jpg"), "JPEG", quality=90)
print(f"Saved real satellite World Map -> {ROADMAP_OUT} ({os.path.getsize(ROADMAP_OUT)//1024} KB)")

# 2. High-res 3D Terrain Ground Satellite Imagery: X,Z in [-750, +750]
g_lat_n, g_lon_w = world_to_latlon(-750.0, -750.0)
g_lat_s, g_lon_e = world_to_latlon( 750.0,  750.0)
sat_ground = fetch_sat_rect(g_lat_n, g_lon_w, g_lat_s, g_lon_e, zoom=16, out_w=2048, out_h=2048)
sat_ground = ImageEnhance.Contrast(sat_ground).enhance(1.06)
sat_ground = ImageEnhance.Sharpness(sat_ground).enhance(1.15)
sat_ground.save(GROUND_OUT, "JPEG", quality=88, optimize=True)
print(f"Saved real satellite 3D Ground -> {GROUND_OUT} ({os.path.getsize(GROUND_OUT)//1024} KB)")
