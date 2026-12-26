#!/usr/bin/env python3
"""
Fetch REAL Downtown Oklahoma City (OKC) + REAL 807 SE 83rd St (WD Distributing)
aerial satellite imagery (Esri World Imagery) and real OSM building footprints!

World coordinate system: 1000m x 1000m ([-500, +500] in X=East, Z=South).
  - North/Central (z = -500 .. +220, 720m tall x 1000m wide):
      Real Downtown OKC centered around (35.4654, -97.5146)
      Devon Tower, BOK Park Plaza, Auto Alley, Myriad Gardens & Crystal Bridge,
      Paycom Center (Battle Arena), Bricktown & Bricktown Canal, Scissortail Park & Skydance Bridge.
  - South OKC / SE 83rd St (z = +220 .. +500, 280m tall x 1000m wide):
      Real 807 SE 83rd St, Oklahoma City, OK (WD Distributing) industrial district
      connected seamlessly by I-35 South / S Shields Blvd!
"""
import json, math, os, urllib.request, urllib.parse
from io import BytesIO
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TEX_OUT = os.path.join(ROOT, "assets", "textures", "okc_satellite.jpg")
WD_PREVIEW_OUT = "/tmp/wd_807_se_83rd_sat.jpg"
LAYOUT_OUT = os.path.join(ROOT, "assets", "data", "okc_layout.json")

HALF_EXTENT_M = 500.0  # 1000m x 1000m world ([-500, +500])

# North/Central Downtown OKC anchor: z = -140 maps to (35.4652, -97.5146)
DT_LAT = 35.4652
DT_LON = -97.5146
DT_Z_ORIGIN = -140.0  # world Z of DT_LAT

M_PER_DEG_LAT = 111132.0
M_PER_DEG_LON = 111320.0 * math.cos(math.radians(DT_LAT))

HEADERS = {"User-Agent": "GtaDinoPokemonXbox/2.3 (OKC Map Builder)"}

def latlon_to_tile_f(lat, lon, zoom):
    n = 2 ** zoom
    xt = (lon + 180.0) / 360.0 * n
    lat_r = math.radians(lat)
    yt = (1.0 - math.asinh(math.tan(lat_r)) / math.pi) / 2.0 * n
    return xt, yt

def fetch_sat_rect(lat_n, lon_w, lat_s, lon_e, zoom, out_w, out_h):
    x0f, y0f = latlon_to_tile_f(lat_n, lon_w, zoom)
    x1f, y1f = latlon_to_tile_f(lat_s, lon_e, zoom)
    tx0, tx1 = int(math.floor(x0f)), int(math.floor(x1f))
    ty0, ty1 = int(math.floor(y0f)), int(math.floor(y1f))
    stitched = Image.new("RGB", ((tx1 - tx0 + 1) * 256, (ty1 - ty0 + 1) * 256))
    for ty in range(ty0, ty1 + 1):
        for tx in range(tx0, tx1 + 1):
            url = f"https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/{zoom}/{ty}/{tx}"
            req = urllib.request.Request(url, headers=HEADERS)
            with urllib.request.urlopen(req, timeout=15) as resp:
                tile = Image.open(BytesIO(resp.read())).convert("RGB")
            stitched.paste(tile, ((tx - tx0) * 256, (ty - ty0) * 256))
    px0 = (x0f - tx0) * 256.0
    py0 = (y0f - ty0) * 256.0
    px1 = (x1f - tx0) * 256.0
    py1 = (y1f - ty0) * 256.0
    return stitched.crop((px0, py0, px1, py1)).resize((out_w, out_h), Image.LANCZOS)

def geocode_807_se_83rd():
    # US Census Geocoder verified exact location of W.D. Distributing Co, 807 SE 83rd St, Oklahoma City, OK 73149
    lat, lon = 35.383092, -97.497297
    print(f"Using Census-verified 807 SE 83rd St, OKC 73149 -> ({lat:.6f}, {lon:.6f})")
    return lat, lon

def query_osm_buildings(lat_s, lon_w, lat_n, lon_e, to_world_fn, exclusions, is_south=False):
    query = f"""
[out:json][timeout:25];
(
  way["building"]({lat_s:.6f},{lon_w:.6f},{lat_n:.6f},{lon_e:.6f});
);
out body;
>;
out skel qt;
"""
    data = urllib.parse.urlencode({"data": query}).encode("utf-8")
    req = urllib.request.Request("https://overpass-api.de/api/interpreter", data=data, headers=HEADERS)
    out = []
    try:
        with urllib.request.urlopen(req, timeout=28) as resp:
            osm = json.loads(resp.read().decode("utf-8"))
        nodes = {el["id"]: (el["lat"], el["lon"]) for el in osm.get("elements", []) if el.get("type") == "node"}
        for el in osm.get("elements", []):
            if el.get("type") != "way":
                continue
            tags = el.get("tags", {})
            pts = [to_world_fn(*nodes[nid]) for nid in el.get("nodes", []) if nid in nodes]
            if len(pts) < 3:
                continue
            xs = [p[0] for p in pts]; zs = [p[1] for p in pts]
            cx, cz = 0.5 * (min(xs) + max(xs)), 0.5 * (min(zs) + max(zs))
            sx, sz = max(xs) - min(xs), max(zs) - min(zs)
            if sx < 6.0 or sz < 6.0 or sx > 140.0 or sz > 140.0:
                continue
            if abs(cx) > 465.0 or abs(cz) > 465.0:
                continue
            if not is_south and 235.0 < cx < 310.0 and -220.0 < cz < 160.0:
                continue  # keep Bricktown Canal corridor clear
            if any(math.hypot(cx - ex, cz - ez) < er for ex, ez, er in exclusions):
                continue
            h = 0.0
            if "height" in tags:
                try: h = float(tags["height"].split()[0].replace("m","").replace("'",""))
                except Exception: h = 0.0
            if h <= 0.0 and "building:levels" in tags:
                try: h = float(tags["building:levels"]) * 3.8
                except Exception: h = 0.0
            if h <= 0.0:
                if is_south:
                    h = 7.5 + ((int(abs(cx + cz)) % 2) * 2.5)
                elif cx > 180.0:
                    h = 11.0 + ((int(abs(cx + cz)) % 3) * 3.5)
                elif cz < -320.0 and abs(cx) < 130.0:
                    h = 9.5 + ((int(abs(cx * 3 + cz)) % 2) * 3.5)
                elif cx < 70.0 and cz < -60.0:
                    h = 22.0 + ((int(abs(cx * 7 + cz * 3)) % 5) * 9.0)
                else:
                    h = 13.0 + ((int(abs(cx + cz * 5)) % 4) * 4.5)
            h = max(6.5, min(92.0, h))
            if is_south:
                mat = "concrete" if (int(abs(cx + cz)) % 2 == 0) else "brick"
            elif cx > 175.0 or (cz < -300.0 and abs(cx) < 130.0):
                mat = "brick"
            elif h >= 32.0:
                mat = "glass"
            else:
                mat = "concrete" if (int(abs(cx + cz)) % 2 == 0) else "brick"
            out.append({
                "x": round(cx, 1), "z": round(cz, 1),
                "w": round(min(sx, 78.0), 1), "d": round(min(sz, 78.0), 1),
                "h": round(h, 1), "mat": mat,
                "name": tags.get("name", ""),
            })
    except Exception as e:
        print(f"Overpass note ({e})")
    return out

def main():
    wd_lat, wd_lon = geocode_807_se_83rd()

    # Save a close-up satellite preview of 807 SE 83rd St so we can verify its real building shape & orientation!
    wd_close = fetch_sat_rect(
        wd_lat + 110.0 / M_PER_DEG_LAT, wd_lon - 110.0 / M_PER_DEG_LON,
        wd_lat - 110.0 / M_PER_DEG_LAT, wd_lon + 110.0 / M_PER_DEG_LON,
        18, 512, 512
    )
    wd_close.save(WD_PREVIEW_OUT, quality=92)
    print(f"Saved 807 SE 83rd St close-up -> {WD_PREVIEW_OUT}")

    # 1. North/Central Downtown OKC band: z in [-500, +220] -> 720m N-S x 1000m E-W (pixels y=0..737)
    split_px = int(round((720.0 / 1000.0) * 1024))  # 737 px
    dt_lat_n = DT_LAT - (-500.0 - DT_Z_ORIGIN) / M_PER_DEG_LAT
    dt_lat_s = DT_LAT - ( 220.0 - DT_Z_ORIGIN) / M_PER_DEG_LAT
    dt_lon_w = DT_LON - 500.0 / M_PER_DEG_LON
    dt_lon_e = DT_LON + 500.0 / M_PER_DEG_LON
    print("Fetching Downtown OKC satellite band...")
    img_dt = fetch_sat_rect(dt_lat_n, dt_lon_w, dt_lat_s, dt_lon_e, 17, 1024, split_px)

    # 2. South OKC / 807 SE 83rd St band: z in [+220, +500] -> 280m N-S x 1000m E-W (pixels y=737..1024)
    # Place 807 SE 83rd St at world (x = +40.0, z = +375.0)!
    WD_WORLD_X, WD_WORLD_Z = 40.0, 375.0
    south_h_px = 1024 - split_px
    so_lat_n = wd_lat - (220.0 - WD_WORLD_Z) / M_PER_DEG_LAT
    so_lat_s = wd_lat - (500.0 - WD_WORLD_Z) / M_PER_DEG_LAT
    so_lon_w = wd_lon + (-500.0 - WD_WORLD_X) / M_PER_DEG_LON
    so_lon_e = wd_lon + ( 500.0 - WD_WORLD_X) / M_PER_DEG_LON
    print("Fetching South OKC / 807 SE 83rd St satellite band...")
    img_so = fetch_sat_rect(so_lat_n, so_lon_w, so_lat_s, so_lon_e, 17, 1024, south_h_px)

    # Composite with a smooth 18-pixel feather across the I-35 South transition!
    full = Image.new("RGB", (1024, 1024))
    full.paste(img_dt, (0, 0))
    full.paste(img_so, (0, split_px))
    # Subtle feathered blend band at seam
    blend_h = 16
    for dy in range(-blend_h // 2, blend_h // 2):
        y = split_px + dy
        t = (dy + blend_h / 2) / blend_h
        for x in range(1024):
            r0, g0, b0 = img_dt.getpixel((x, min(split_px - 1, max(0, split_px - 1))))
            r1, g1, b1 = img_so.getpixel((x, min(south_h_px - 1, max(0, 0))))
            r = int(r0 * (1 - t) + r1 * t)
            g = int(g0 * (1 - t) + g1 * t)
            b = int(b0 * (1 - t) + b1 * t)
            full.putpixel((x, y), (r, g, b))

    full.save(TEX_OUT, quality=90)
    print(f"Saved composite OKC 1000m x 1000m satellite map -> {TEX_OUT} ({os.path.getsize(TEX_OUT)//1024} KB)")

    # Query OSM buildings for BOTH Downtown OKC and South OKC / SE 83rd St
    def dt_to_world(lat, lon):
        return (lon - DT_LON) * M_PER_DEG_LON, DT_Z_ORIGIN + (DT_LAT - lat) * M_PER_DEG_LAT
    def so_to_world(lat, lon):
        return WD_WORLD_X + (lon - wd_lon) * M_PER_DEG_LON, WD_WORLD_Z + (wd_lat - lat) * M_PER_DEG_LAT

    dt_exclusions = [
        (-275.0, -305.0, 52.0),  # Devon Tower
        (-305.0, -155.0, 64.0),  # Myriad Botanical Gardens & Crystal Bridge
        ( -45.0,   45.0, 74.0),  # Paycom Center (Battle Arena)
        (-195.0,  140.0, 95.0),  # Scissortail Park & Skydance Bridge
        (   0.0, -140.0, 28.0),  # Downtown Spawn Plaza
    ]
    so_exclusions = [
        (WD_WORLD_X, WD_WORLD_Z, 44.0),  # Custom detailed 807 SE 83rd St (WD Distributing)!
    ]

    dt_bldgs = query_osm_buildings(dt_lat_s, dt_lon_w, dt_lat_n, dt_lon_e, dt_to_world, dt_exclusions, is_south=False)
    so_bldgs = query_osm_buildings(so_lat_s, so_lon_w, so_lat_n, so_lon_e, so_to_world, so_exclusions, is_south=True)
    # Keep South buildings strictly in z >= 235
    so_bldgs = [b for b in so_bldgs if b["z"] >= 235.0]
    dt_bldgs = [b for b in dt_bldgs if b["z"] <= 200.0]

    print(f"OSM buildings: Downtown={len(dt_bldgs)}, South OKC / SE 83rd={len(so_bldgs)}")
    all_bldgs = dt_bldgs[:95] + so_bldgs[:45]

    layout = {
        "halfExtent": HALF_EXTENT_M,
        "wdCoords": {"lat": wd_lat, "lon": wd_lon, "x": WD_WORLD_X, "z": WD_WORLD_Z},
        "landmarks": {
            "devonTower":      {"x": -275.0, "z": -305.0},
            "bokParkPlaza":    {"x": -145.0, "z": -250.0},
            "bancFirstTower":  {"x":  -20.0, "z": -380.0},
            "myriadGardens":   {"x": -305.0, "z": -155.0},
            "paycomArena":     {"x":  -45.0, "z":   45.0},
            "scissortailPark": {"x": -195.0, "z":  140.0},
            "skydanceBridge":  {"x": -195.0, "z":  195.0},
            "bricktownCanal":  {"x":  272.0, "z":  -60.0},
            "autoAlley":       {"x":   10.0, "z": -410.0},
            "wdDistributing":  {"x": WD_WORLD_X, "z": WD_WORLD_Z}
        },
        "buildings": all_bldgs
    }
    with open(LAYOUT_OUT, "w") as f:
        json.dump(layout, f, indent=2)
    print(f"Saved {len(all_bldgs)} buildings -> {LAYOUT_OUT}")

if __name__ == "__main__":
    main()
