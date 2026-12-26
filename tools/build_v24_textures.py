#!/usr/bin/env python3
"""
Generate v2.4.0 Oklahoma City textures (all 2048x2048 baseline RGB JPEG):
  1. assets/textures/okc_ground.jpg      - Clean 3D world ground (asphalt, lane markings, crosswalks, curbs, parks, canal, WD yard; ZERO text!)
  2. assets/textures/okc_roadmap.jpg     - Crisp Google-Maps-style vector roadmap (white/amber roads, 334 building footprints, parks, water, crisp street names!)
  3. assets/textures/okc_storefronts.jpg - 4x12 (48) high-contrast real OKC storefront signboards & landmark marquees!
"""
import json, math, os, random
from PIL import Image, ImageDraw, ImageFont, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LAYOUT_PATH = os.path.join(ROOT, "assets", "data", "okc_layout.json")
GROUND_OUT  = os.path.join(ROOT, "assets", "textures", "okc_ground.jpg")
ROADMAP_OUT = os.path.join(ROOT, "assets", "textures", "okc_roadmap.jpg")
SIGNS_OUT   = os.path.join(ROOT, "assets", "textures", "okc_storefronts.jpg")
PREV_DIR    = os.path.join(ROOT, "preview")
os.makedirs(PREV_DIR, exist_ok=True)

SIZE = 2048
HALF = 750.0  # [-750, +750] (1.5x real-world OKC scale)

def w2p(x, z):
    return ((x + HALF) / (2.0 * HALF) * SIZE, (z + HALF) / (2.0 * HALF) * SIZE)

def m2p(m):
    return m / (2.0 * HALF) * SIZE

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
    layout = json.load(f)

buildings = layout.get("buildings", [])
AVENUES = [-540.0, -360.0, -180.0, 0.0, 180.0, 360.0, 540.0]

# Street names aligned 1:1 with OKC avenues
NS_STREETS = {
    -540.0: "N HUDSON AVE",
    -360.0: "N ROBINSON AVE",
    -180.0: "N BROADWAY AVE",
       0.0: "E K GAYLORD BLVD",
     180.0: "S SHIELDS BLVD / I-35",
     360.0: "S OKLAHOMA AVE",
     540.0: "MICKEY MANTLE DR",
}
EW_STREETS = {
    -540.0: "NW 4TH ST (AUTO ALLEY)",
    -360.0: "W MAIN ST",
    -180.0: "W SHERIDAN AVE",
       0.0: "W RENO AVE",
     180.0: "SW 4TH ST / I-40",
     360.0: "I-40 CROSSTOWN EXPY",
     540.0: "SE 83RD ST (WD DIST.)",
}

# ============================================================================
# 1. CLEAN 3D WORLD GROUND TEXTURE (okc_ground.jpg) — ZERO TEXT!
# ============================================================================
def build_ground():
    rng = random.Random(2401)
    img = Image.new("RGB", (SIZE, SIZE), (132, 134, 130))  # concrete city base
    draw = ImageDraw.Draw(img)

    # Subtle concrete block grid & urban lots
    for gx in range(-720, 720, 90):
        for gz in range(-720, 720, 90):
            tone = rng.randint(120, 140)
            x0, y0 = w2p(gx, gz)
            x1, y1 = w2p(gx + 90, gz + 90)
            draw.rectangle([x0, y0, x1, y1], fill=(tone, tone + 1, tone - 2))

    # Rich green parks: Myriad Botanical Gardens (-305, -155) & Scissortail Park (-195, 140)
    def draw_park(cx, cz, w, d):
        x0, y0 = w2p(cx - w/2, cz - d/2)
        x1, y1 = w2p(cx + w/2, cz + d/2)
        draw.rectangle([x0, y0, x1, y1], fill=(74, 128, 66))
        # Soft lawn stripes & pathways
        for i in range(6):
            sx0 = x0 + (x1 - x0) * (i / 6.0)
            sx1 = x0 + (x1 - x0) * ((i + 0.5) / 6.0)
            draw.rectangle([sx0, y0, sx1, y1], fill=(68, 120, 60))
        # Park walking paths
        px, py = w2p(cx, cz)
        draw.line([x0 + 8, py, x1 - 8, py], fill=(176, 172, 160), width=6)
        draw.line([px, y0 + 8, px, y1 - 8], fill=(176, 172, 160), width=6)

    draw_park(-457.5, -232.5, 126, 117)
    draw_park(-292.5, 210, 162, 150)
    # South OKC grassy verges around SE 83rd St
    draw_park(-480, 585, 270, 165)
    draw_park(495, 585, 240, 165)

    # Bricktown Canal (272, -60) & Myriad/Scissortail Ponds
    def draw_water(cx, cz, w, d):
        x0, y0 = w2p(cx - w/2, cz - d/2)
        x1, y1 = w2p(cx + w/2, cz + d/2)
        draw.rectangle([x0 - 4, y0 - 4, x1 + 4, y1 + 4], fill=(168, 164, 154))  # stone bank
        draw.rectangle([x0, y0, x1, y1], fill=(42, 104, 142))
        draw.rectangle([x0 + 3, y0 + 3, x1 - 3, y1 - 3], fill=(52, 122, 162))

    draw_water(408, -90, 27, 322)
    draw_water(-457.5, -217.5, 57, 33)
    draw_water(-319.5, 192, 48, 30)

    # WD Distributing Industrial Concrete & Asphalt Yard (40, 375)
    x0, y0 = w2p(60 - 54, 562.5 - 48)
    x1, y1 = w2p(60 + 54, 562.5 + 48)
    draw.rectangle([x0, y0, x1, y1], fill=(148, 148, 146))
    draw.rectangle([x0 + 6, y0 + 6, x1 - 6, y1 - 6], outline=(110, 110, 108), width=3)

    # Paycom Center Plaza (-45, 45)
    x0, y0 = w2p(-67.5 - 57, 67.5 - 57)
    x1, y1 = w2p(-67.5 + 57, 67.5 + 57)
    draw.rectangle([x0, y0, x1, y1], fill=(154, 150, 144))

    # Crisp Sidewalks & Dark Asphalt Road Corridors along all 7x7 OKC avenues
    road_half_m = 13.5
    sw_half_m = 18.5
    road_px = m2p(road_half_m)
    sw_px = m2p(sw_half_m)

    # Sidewalk border first
    for av in AVENUES:
        p = w2p(av, av)[0]
        draw.rectangle([0, p - sw_px, SIZE, p + sw_px], fill=(166, 165, 160))
        draw.rectangle([p - sw_px, 0, p + sw_px, SIZE], fill=(166, 165, 160))

    # Asphalt road surface
    for av in AVENUES:
        p = w2p(av, av)[0]
        draw.rectangle([0, p - road_px, SIZE, p + road_px], fill=(56, 58, 62))
        draw.rectangle([p - road_px, 0, p + road_px, SIZE], fill=(56, 58, 62))

    # Curb dark edge lines
    for av in AVENUES:
        p = w2p(av, av)[0]
        draw.line([0, p - road_px, SIZE, p - road_px], fill=(38, 40, 44), width=2)
        draw.line([0, p + road_px, SIZE, p + road_px], fill=(38, 40, 44), width=2)
        draw.line([p - road_px, 0, p - road_px, SIZE], fill=(38, 40, 44), width=2)
        draw.line([p + road_px, 0, p + road_px, SIZE], fill=(38, 40, 44), width=2)

    # Double yellow centerlines & white lane dashes + crosswalks at intersections
    for av in AVENUES:
        p = w2p(av, av)[0]
        # Dashed white lane lines
        for d in range(0, SIZE, 28):
            draw.line([d, p - road_px * 0.5, d + 12, p - road_px * 0.5], fill=(208, 210, 214), width=1)
            draw.line([d, p + road_px * 0.5, d + 12, p + road_px * 0.5], fill=(208, 210, 214), width=1)
            draw.line([p - road_px * 0.5, d, p - road_px * 0.5, d + 12], fill=(208, 210, 214), width=1)
            draw.line([p + road_px * 0.5, d, p + road_px * 0.5, d + 12], fill=(208, 210, 214), width=1)
        # Double yellow centerlines
        draw.line([0, p - 2, SIZE, p - 2], fill=(224, 182, 48), width=2)
        draw.line([0, p + 2, SIZE, p + 2], fill=(224, 182, 48), width=2)
        draw.line([p - 2, 0, p - 2, SIZE], fill=(224, 182, 48), width=2)
        draw.line([p + 2, 0, p + 2, SIZE], fill=(224, 182, 48), width=2)

    # Clean intersections + crosswalk zebra stripes
    for ax in AVENUES:
        for az in AVENUES:
            ix, iz = w2p(ax, az)
            draw.rectangle([ix - road_px, iz - road_px, ix + road_px, iz + road_px], fill=(58, 60, 64))
            # Crosswalk stripes on all 4 approaches
            for off in (-road_px - 6, road_px + 2):
                for s in range(-int(road_px) + 3, int(road_px) - 2, 6):
                    draw.rectangle([ix + s, iz + off, ix + s + 3, iz + off + 4], fill=(228, 228, 224))
                    draw.rectangle([ix + off, iz + s, ix + off + 4, iz + s + 3], fill=(228, 228, 224))

    # Subtle building foundation pads (shadowed concrete pads under every building)
    for b in buildings:
        bx, bz = b["x"], b["z"]
        bw, bd = b["w"], b["d"]
        x0, y0 = w2p(bx - bw/2 - 1.2, bz - bd/2 - 1.2)
        x1, y1 = w2p(bx + bw/2 + 1.2, bz + bd/2 + 1.2)
        draw.rectangle([x0, y0, x1, y1], fill=(108, 110, 112))

    # Fine surface grain (no text!)
    img.save(GROUND_OUT, "JPEG", quality=92, progressive=False, optimize=True)
    img.resize((1024, 1024), Image.LANCZOS).save(os.path.join(PREV_DIR, "preview_v24_ground.png"))
    print("Saved", GROUND_OUT, os.path.getsize(GROUND_OUT))

# ============================================================================
# 2. CRISP GOOGLE-MAPS-STYLE VECTOR ROADMAP (okc_roadmap.jpg)
# ============================================================================
def build_roadmap():
    # Classic Google Maps palette
    BG_LAND    = (241, 243, 244)
    PARK_GREEN = (195, 236, 178)
    PARK_DARK  = (168, 222, 150)
    WATER_BLUE = (156, 208, 250)
    WATER_EDGE = (126, 186, 238)
    BLDG_FILL  = (218, 223, 230)
    BLDG_EDGE  = (186, 194, 206)
    ROAD_CASE  = (196, 202, 212)
    ROAD_WHITE = (255, 255, 255)
    HWY_CASE   = (218, 148, 38)
    HWY_FILL   = (254, 214, 104)
    TEXT_DARK  = (42, 50, 62)
    TEXT_HALO  = (255, 255, 255)

    img = Image.new("RGB", (SIZE, SIZE), BG_LAND)
    draw = ImageDraw.Draw(img)

    # Parks
    for cx, cz, w, d in [
        (-457.5, -232.5, 129, 120),
        (-292.5, 210, 168, 156),
        (-480, 585, 277, 172),
        (495, 585, 247, 172),
    ]:
        x0, y0 = w2p(cx - w/2, cz - d/2)
        x1, y1 = w2p(cx + w/2, cz + d/2)
        draw.rounded_rectangle([x0, y0, x1, y1], radius=14, fill=PARK_GREEN, outline=PARK_DARK, width=2)

    # Water (Bricktown Canal + Myriad & Scissortail Ponds)
    for cx, cz, w, d in [
        (408, -90, 30, 330),
        (-457.5, -217.5, 57, 33),
        (-319.5, 192, 48, 30),
    ]:
        x0, y0 = w2p(cx - w/2, cz - d/2)
        x1, y1 = w2p(cx + w/2, cz + d/2)
        draw.rounded_rectangle([x0, y0, x1, y1], radius=8, fill=WATER_BLUE, outline=WATER_EDGE, width=2)

    # All 334 OSM Building Footprints (crisp Google Maps vector blocks)
    for b in buildings:
        bx, bz, bw, bd = b["x"], b["z"], b["w"], b["d"]
        x0, y0 = w2p(bx - bw/2, bz - bd/2)
        x1, y1 = w2p(bx + bw/2, bz + bd/2)
        draw.rectangle([x0, y0, x1, y1], fill=BLDG_FILL, outline=BLDG_EDGE, width=2)

    # Landmark Special Footprints
    # Devon Tower
    x0, y0 = w2p(-412.5 - 33, -457.5 - 33); x1, y1 = w2p(-412.5 + 33, -457.5 + 33)
    draw.rectangle([x0, y0, x1, y1], fill=(188, 210, 232), outline=(120, 152, 188), width=3)
    # Paycom Center Arena
    x0, y0 = w2p(-67.5 - 48, 67.5 - 48); x1, y1 = w2p(-67.5 + 48, 67.5 + 48)
    draw.ellipse([x0, y0, x1, y1], fill=(246, 216, 178), outline=(202, 134, 58), width=4)
    # WD Distributing (807 SE 83rd St)
    x0, y0 = w2p(60 - 45, 562.5 - 36); x1, y1 = w2p(60 + 45, 562.5 + 36)
    draw.rectangle([x0, y0, x1, y1], fill=(236, 214, 198), outline=(186, 110, 68), width=3)

    # Secondary local grid streets (subtle thin white lines)
    for s in range(-630, 720, 90):
        if s in AVENUES:
            continue
        p = w2p(s, s)[0]
        draw.line([0, p, SIZE, p], fill=(214, 219, 226), width=10)
        draw.line([0, p, SIZE, p], fill=(252, 253, 254), width=6)
        draw.line([p, 0, p, SIZE], fill=(214, 219, 226), width=10)
        draw.line([p, 0, p, SIZE], fill=(252, 253, 254), width=6)

    # Major OKC Avenues & Highways (white arterials + amber I-40 / I-35 highways)
    HIGHWAY_Z = {360.0}  # I-40 Crosstown Expy
    HIGHWAY_X = {180.0}  # S Shields / I-35 Corridor

    # Casings first
    for av in AVENUES:
        p = w2p(av, av)[0]
        c_ew = HWY_CASE if av in HIGHWAY_Z else ROAD_CASE
        c_ns = HWY_CASE if av in HIGHWAY_X else ROAD_CASE
        w_ew = 32 if av in HIGHWAY_Z else 26
        w_ns = 32 if av in HIGHWAY_X else 26
        draw.line([0, p, SIZE, p], fill=c_ew, width=w_ew)
        draw.line([p, 0, p, SIZE], fill=c_ns, width=w_ns)

    # Inner road fills
    for av in AVENUES:
        p = w2p(av, av)[0]
        f_ew = HWY_FILL if av in HIGHWAY_Z else ROAD_WHITE
        f_ns = HWY_FILL if av in HIGHWAY_X else ROAD_WHITE
        w_ew = 24 if av in HIGHWAY_Z else 20
        w_ns = 24 if av in HIGHWAY_X else 20
        draw.line([0, p, SIZE, p], fill=f_ew, width=w_ew)
        draw.line([p, 0, p, SIZE], fill=f_ns, width=w_ns)

    # Crisp street name labels with white halo (Google Maps style!)
    f_street = load_font(17, bold=True)
    f_dist   = load_font(22, bold=True)

    def draw_halo_text(x, y, text, font, fill=TEXT_DARK, halo=TEXT_HALO):
        for ox in (-2, -1, 0, 1, 2):
            for oy in (-2, -1, 0, 1, 2):
                if ox == 0 and oy == 0: continue
                draw.text((x + ox, y + oy), text, font=font, fill=halo, anchor="mm")
        draw.text((x, y), text, font=font, fill=fill, anchor="mm")

    # E-W street names at two X positions
    for av, name in EW_STREETS.items():
        py = w2p(0, av)[1]
        for wx in (-450.0, 270.0):
            px = w2p(wx, av)[0]
            draw_halo_text(px, py, name, f_street)

    # N-S street names rendered vertically along the road
    for av, name in NS_STREETS.items():
        px = w2p(av, 0)[0]
        for wz in (-450.0, 270.0):
            py = w2p(av, wz)[1]
            # Render rotated text pill
            tmp = Image.new("RGBA", (320, 44), (0, 0, 0, 0))
            td = ImageDraw.Draw(tmp)
            for ox in (-2, 0, 2):
                for oy in (-2, 0, 2):
                    if ox or oy:
                        td.text((160 + ox, 22 + oy), name, font=f_street, fill=(255, 255, 255, 240), anchor="mm")
            td.text((160, 22), name, font=f_street, fill=(42, 50, 62, 255), anchor="mm")
            rot = tmp.rotate(90, expand=True)
            img.paste(rot, (int(px - rot.width // 2), int(py - rot.height // 2)), rot)

    # District watermarks (subtle Google Maps neighborhood labels)
    for wx, wz, label, col in [
        (-427.5, -517.5, "DOWNTOWN OKC", (90, 108, 130)),
        (472.5, -232.5, "BRICKTOWN", (128, 86, 70)),
        (22.5, -667.5, "AUTOMOBILE ALLEY", (96, 102, 118)),
        (-292.5, 247.5, "SCISSORTAIL PARK", (56, 118, 56)),
        (-457.5, -270, "MYRIAD GARDENS", (56, 118, 56)),
        (60, 637.5, "SOUTH OKC • SE 83RD ST", (118, 88, 68)),
    ]:
        px, py = w2p(wx, wz)
        draw_halo_text(px, py, label, f_dist, fill=col, halo=(248, 249, 250))

    # Interstate shields (I-40, I-35)
    f_shield = load_font(16, bold=True)
    for wx, wz, tag in [(-90, 360, "I-40"), (450, 360, "I-40"), (180, -90, "I-35"), (180, 450, "I-35")]:
        px, py = w2p(wx, wz)
        draw.rounded_rectangle([px - 24, py - 14, px + 24, py + 14], radius=6, fill=(32, 92, 178), outline=(255, 255, 255), width=2)
        draw.rectangle([px - 22, py - 12, px + 22, py - 6], fill=(208, 42, 42))
        draw.text((px, py + 3), tag, font=f_shield, fill=(255, 255, 255), anchor="mm")

    img.save(ROADMAP_OUT, "JPEG", quality=93, progressive=False, optimize=True)
    img.resize((1024, 1024), Image.LANCZOS).save(os.path.join(PREV_DIR, "preview_v24_map.png"))
    print("Saved", ROADMAP_OUT, os.path.getsize(ROADMAP_OUT))

# ============================================================================
# 3. 4x12 REAL OKC STOREFRONT SIGNBOARD ATLAS (okc_storefronts.jpg)
# ============================================================================
def build_storefronts():
    COLS, ROWS = 4, 12
    CW, CH = SIZE // COLS, SIZE // ROWS  # 512 x 170
    img = Image.new("RGB", (SIZE, SIZE), (24, 28, 36))
    draw = ImageDraw.Draw(img)

    # (Title, Subtitle, BG RGB, Border RGB, Text RGB, Accent RGB)
    SIGNS = [
        ("WD DISTRIBUTING", "807 SE 83RD ST • INDUSTRIAL SUPPLY", (18, 34, 68), (238, 178, 44), (255, 255, 255), (218, 48, 38)),
        ("PAYCOM CENTER", "OKC BATTLE ARENA • ENTER TO FIGHT", (14, 46, 98), (0, 178, 238), (255, 255, 255), (242, 118, 34)),
        ("DEVON ENERGY CENTER", "333 W SHERIDAN AVE • DOWNTOWN OKC", (22, 36, 52), (168, 198, 224), (246, 250, 255), (84, 152, 212)),
        ("OKC CITY ARMORY", "WEAPONS • AMMO • TACTICAL GEAR", (38, 22, 22), (238, 86, 54), (255, 238, 218), (216, 52, 36)),
        ("DINO VET & FEED", "DINO MART • TREATS • ROPES • MEDS", (18, 66, 48), (118, 224, 138), (255, 255, 255), (242, 198, 62)),
        ("BRICKTOWN ARMOR FORGE", "SPECIES ARMOR • SADDLES • UPGRADES", (62, 34, 18), (242, 178, 56), (255, 246, 224), (212, 102, 32)),
        ("TOOL & SADDLE SHOP", "AXES • PICKAXES • RIDING SADDLES", (28, 48, 72), (242, 196, 68), (255, 255, 255), (68, 168, 226)),
        ("QUEST BOARD HQ", "OKC CONTRACTS • BOUNTIES • REWARDS", (56, 38, 16), (248, 206, 78), (255, 248, 220), (196, 134, 38)),
        ("OKC POLICE DEPT", "DOWNTOWN PRECINCT • EMERGENCY 911", (14, 26, 56), (68, 148, 248), (255, 255, 255), (226, 48, 48)),
        ("MYRIAD BOTANICAL", "CRYSTAL BRIDGE • GARDENS", (24, 78, 54), (168, 232, 158), (255, 255, 255), (78, 188, 118)),
        ("SCISSORTAIL PARK", "DOWNTOWN OKLAHOMA CITY", (28, 86, 48), (246, 212, 92), (255, 255, 255), (96, 196, 108)),
        ("BOK PARK PLAZA", "499 W SHERIDAN AVE", (24, 42, 68), (186, 208, 232), (255, 255, 255), (218, 62, 48)),
        ("BANCFIRST TOWER", "100 N BROADWAY AVE", (18, 48, 88), (228, 186, 72), (255, 255, 255), (52, 128, 208)),
        ("OMNI OKLAHOMA CITY", "HOTEL & CONVENTION CENTER", (32, 32, 38), (218, 188, 118), (255, 250, 240), (184, 148, 82)),
        ("OKC HOUSE PLOT", "BUILD & UPGRADE YOUR HOME", (46, 68, 44), (242, 206, 98), (255, 255, 255), (128, 196, 96)),
        ("AUTOMOBILE ALLEY", "HISTORIC N BROADWAY DISTRICT", (142, 26, 32), (250, 218, 96), (255, 255, 255), (238, 168, 42)),
        ("BRICKTOWN BREWERY", "CRAFT BEER & KITCHEN • OKC", (102, 34, 24), (238, 182, 72), (255, 246, 226), (196, 68, 36)),
        ("MICKEY MANTLE'S", "STEAKHOUSE • BRICKTOWN OKC", (24, 20, 22), (218, 178, 88), (255, 248, 230), (156, 34, 34)),
        ("HARKINS THEATRES", "BRICKTOWN 16 • CINEMA", (148, 22, 28), (252, 218, 76), (255, 255, 255), (244, 172, 36)),
        ("FUZZY'S TACO SHOP", "BAJA TACOS • BRICKTOWN", (22, 108, 138), (248, 206, 68), (255, 255, 255), (236, 92, 42)),
        ("ABUELO'S MEXICAN", "FOOD CONCEPTS • OKLAHOMA CITY", (118, 46, 22), (244, 192, 78), (255, 248, 232), (48, 138, 82)),
        ("HUDSONS PUBLIC HOUSE", "FOOD & SPIRITS • BRICKTOWN", (28, 42, 34), (218, 186, 108), (255, 250, 236), (168, 118, 52)),
        ("WHISKEY CHICKS", "BRICKTOWN BAR & GRILL", (68, 24, 32), (244, 186, 72), (255, 244, 228), (218, 72, 48)),
        ("HOOTERS BRICKTOWN", "WINGS • SPORTS • OKC", (218, 94, 22), (255, 255, 255), (255, 255, 255), (42, 28, 20)),
        ("THE JOINERY", "GATHER • WORK • BRICKTOWN", (36, 44, 52), (196, 168, 118), (255, 255, 255), (162, 128, 74)),
        ("EXHIBIT C GALLERY", "NATIVE ART & MARKET • OKC", (48, 32, 58), (232, 182, 92), (255, 250, 242), (186, 96, 62)),
        ("PEACHWAVE", "FROZEN YOGURT & GELATO", (236, 112, 78), (255, 244, 222), (255, 255, 255), (96, 188, 112)),
        ("COLCORD HOTEL", "HISTORIC DOWNTOWN OKC • EST 1910", (26, 30, 42), (216, 188, 118), (255, 250, 236), (164, 134, 78)),
        ("WYNDHAM GRAND", "OKLAHOMA CITY DOWNTOWN", (16, 52, 96), (196, 218, 242), (255, 255, 255), (218, 178, 72)),
        ("HOLIDAY INN EXPRESS", "DOWNTOWN OKC - BRICKTOWN", (18, 86, 52), (196, 238, 198), (255, 255, 255), (36, 132, 208)),
        ("ROBINSON PLAZA", "OFFICES & RETAIL • DOWNTOWN", (38, 46, 58), (188, 202, 218), (255, 255, 255), (112, 152, 196)),
        ("RED PRIME STEAK", "AUTOMOBILE ALLEY • OKC", (128, 18, 24), (242, 206, 138), (255, 255, 255), (42, 18, 20)),
        ("PACKARD'S", "NEW AMERICAN KITCHEN", (34, 48, 46), (232, 196, 128), (255, 252, 242), (196, 118, 56)),
        ("IGUANA MEXICAN GRILL", "AUTO ALLEY • OKLAHOMA CITY", (28, 108, 56), (248, 196, 54), (255, 255, 255), (218, 62, 42)),
        ("COFFEE SLINGERS", "ROASTERS • N BROADWAY", (48, 34, 26), (228, 186, 128), (255, 248, 236), (186, 118, 58)),
        ("S&B'S BURGER JOINT", "BURGERS • SHAKES • AUTO ALLEY", (168, 32, 36), (250, 224, 96), (255, 255, 255), (36, 148, 188)),
        ("PRAIRIE ARTISAN ALES", "OKC TAPROOM • 8TH ST", (34, 34, 46), (238, 126, 182), (255, 255, 255), (92, 204, 218)),
        ("FACTORY OBSCURA", "MIX-TAPE • IMMERSIVE ART", (72, 24, 112), (252, 206, 62), (255, 255, 255), (236, 68, 152)),
        ("BROADWAY 10", "BAR & CHOPHOUSE • AUTO ALLEY", (24, 28, 36), (218, 178, 92), (255, 250, 238), (168, 48, 38)),
        ("BASS PRO SHOPS", "OUTDOOR WORLD • BRICKTOWN", (42, 62, 32), (238, 186, 54), (255, 248, 222), (186, 84, 32)),
        ("TEXADELPHIA", "CHEESESTEAKS • BRICKTOWN", (142, 38, 28), (246, 214, 118), (255, 255, 255), (42, 82, 138)),
        ("SONIC HQ", "AMERICA'S DRIVE-IN • BRICKTOWN", (20, 62, 142), (248, 204, 42), (255, 255, 255), (218, 36, 42)),
        ("PARK HOUSE", "EVENT CENTER • MYRIAD GARDENS", (36, 68, 56), (216, 232, 198), (255, 255, 255), (156, 196, 128)),
        ("DEVON AUDITORIUM", "PERFORMING ARTS • DOWNTOWN", (26, 42, 66), (178, 208, 236), (255, 255, 255), (92, 152, 208)),
        ("SUNSET INN & SUITES", "SOUTH OKC • I-35 CORRIDOR", (128, 54, 32), (252, 198, 86), (255, 250, 236), (218, 112, 42)),
        ("MILLER JACKSON BLDG", "HISTORIC BRICKTOWN LOFTS", (78, 42, 32), (222, 194, 148), (255, 248, 238), (156, 92, 56)),
        ("CITY CENTER PARKING", "PUBLIC GARAGE • DOWNTOWN OKC", (24, 68, 128), (255, 255, 255), (255, 255, 255), (242, 196, 48)),
        ("OKC MARKET & DELI", "FRESH COFFEE • SNACKS • OPEN 24H", (32, 78, 52), (246, 212, 92), (255, 255, 255), (218, 72, 46)),
    ]

    f_title = load_font(38, bold=True)
    f_title_sm = load_font(31, bold=True)
    f_sub = load_font(19, bold=True)

    for idx, (title, sub, bg, border, fg, accent) in enumerate(SIGNS):
        col = idx % COLS
        row = idx // COLS
        x0, y0 = col * CW, row * CH
        x1, y1 = x0 + CW, y0 + CH

        draw.rectangle([x0 + 4, y0 + 4, x1 - 4, y1 - 4], fill=bg, outline=border, width=6)
        # Top accent stripe
        draw.rectangle([x0 + 10, y0 + 10, x1 - 10, y0 + 24], fill=accent)
        # Fit title font
        ft = f_title if len(title) <= 17 else f_title_sm
        draw.text((x0 + CW // 2, y0 + 74), title, font=ft, fill=fg, anchor="mm")
        draw.text((x0 + CW // 2, y0 + 128), sub, font=f_sub, fill=border, anchor="mm")

    img.save(SIGNS_OUT, "JPEG", quality=92, progressive=False, optimize=True)
    img.resize((1024, 1024), Image.LANCZOS).save(os.path.join(PREV_DIR, "preview_v24_storefronts.png"))
    print("Saved", SIGNS_OUT, os.path.getsize(SIGNS_OUT))

if __name__ == "__main__":
    build_ground()
    build_roadmap()
    build_storefronts()
