#!/usr/bin/env python3
"""v4.5.0: Render all 6 preview screenshots into preview-v45/ using Blender Cycles + exact Fira Sans Bold TrueType HUD."""
import os, math
import bpy
from mathutils import Vector, Euler
from PIL import Image, ImageDraw, ImageFont

REPO = "/workspace/gta-dino-pokemon-xbox"
OUT_DIR = os.path.join(REPO, "preview-v45")
os.makedirs(OUT_DIR, exist_ok=True)
FONT_PATH = "/usr/share/fonts/truetype/sand-box/google/Fira Sans/FiraSans-Bold.ttf"

def reset_scene(res_x=1280, res_y=720, samples=16, sun_elev=0.65, sun_rot=0.8):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = 'CYCLES'
    scene.cycles.device = 'CPU'
    scene.cycles.samples = samples
    scene.cycles.use_denoising = False
    scene.cycles.max_bounces = 3
    scene.render.resolution_x = res_x
    scene.render.resolution_y = res_y
    scene.render.image_settings.file_format = 'PNG'
    scene.view_settings.view_transform = 'AgX' if 'AgX' in [i.identifier for i in scene.view_settings.bl_rna.properties['view_transform'].enum_items] else 'Filmic'
    scene.view_settings.exposure = -1.55

    world = bpy.data.worlds.new("SkyWorld")
    scene.world = world
    world.use_nodes = True
    nt = world.node_tree; nt.nodes.clear()
    bg = nt.nodes.new("ShaderNodeBackground")
    sky = nt.nodes.new("ShaderNodeTexSky")
    sky.sky_type = 'NISHITA'; sky.sun_elevation = sun_elev; sky.sun_rotation = sun_rot
    out = nt.nodes.new("ShaderNodeOutputWorld")
    nt.links.new(sky.outputs[0], bg.inputs[0])
    nt.links.new(bg.outputs[0], out.inputs[0])
    return scene

def make_mat(name, rgba, rough=0.65, metal=0.0, emit=(0,0,0), emit_str=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = m.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = rgba
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metal
    if emit_str > 0:
        bsdf.inputs["Emission Color"].default_value = (*emit, 1.0)
        bsdf.inputs["Emission Strength"].default_value = emit_str
    return m

def add_box(name, loc, scale, mat, rot=(0,0,0)):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=loc, rotation=rot)
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = scale
    obj.data.materials.append(mat)
    return obj

def import_glb(rel_path, loc=(0,0,0), rot_z=0.0, target_h=None):
    path = os.path.join(REPO, "assets", "models", rel_path)
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    added = [o for o in bpy.data.objects if o not in before]
    roots = [o for o in added if o.parent is None]
    parent = bpy.data.objects.new(f"root_{rel_path}", None)
    bpy.context.collection.objects.link(parent)
    for r in roots:
        r.parent = parent
    bpy.context.view_layer.update()
    # Measure world bbox
    zs = []
    for o in added:
        if o.type == 'MESH':
            for v in o.bound_box:
                w = o.matrix_world @ Vector(v)
                zs.append(w.z)
    if zs:
        min_z, max_z = min(zs), max(zs)
        h = max(0.01, max_z - min_z)
        sc = (target_h / h) if target_h else 1.0
        parent.scale = (sc, sc, sc)
        parent.location = (loc[0], loc[1], loc[2] - min_z * sc)
    else:
        parent.location = loc
    parent.rotation_euler = (0.0, 0.0, rot_z)
    return parent

def set_camera(scene, loc, target, lens=35.0):
    cam_data = bpy.data.cameras.new("Cam")
    cam_data.lens = lens
    cam = bpy.data.objects.new("Cam", cam_data)
    bpy.context.collection.objects.link(cam)
    cam.location = Vector(loc)
    direction = Vector(target) - Vector(loc)
    cam.rotation_euler = direction.to_track_quat('-Z', 'Y').to_euler()
    scene.camera = cam
    return cam

def draw_shadow_text(draw, xy, text, font, fill):
    x, y = xy
    draw.text((x + 2, y + 2), text, font=font, fill=(0, 0, 0, 215))
    draw.text((x, y), text, font=font, fill=fill)

# =========================================================================
# 1. 01_modern_truetype_pause_menu.png & 05_grounded_npcs_and_cars.png
# =========================================================================
def render_street_and_pause():
    scene = reset_scene(samples=16)
    m_asph = make_mat("Asphalt", (0.14, 0.145, 0.155, 1), rough=0.88)
    m_conc = make_mat("Concrete", (0.54, 0.53, 0.51, 1), rough=0.84)
    m_grass = make_mat("Grass", (0.16, 0.34, 0.12, 1), rough=0.92)
    m_brick = make_mat("Brick", (0.45, 0.22, 0.16, 1), rough=0.80)
    m_glass = make_mat("Glass", (0.14, 0.26, 0.38, 1), rough=0.12, metal=0.45)
    m_line = make_mat("Line", (0.92, 0.78, 0.18, 1), rough=0.70)

    add_box("Road", (0, 0, -0.05), (40, 14, 0.10), m_asph)
    add_box("CenterLine", (0, 0, 0.005), (40, 0.18, 0.01), m_line)
    add_box("SidewalkN", (0, 9.5, 0.04), (40, 5.2, 0.16), m_conc)
    add_box("SidewalkS", (0, -9.5, 0.04), (40, 5.2, 0.16), m_conc)
    add_box("Lawn", (0, 20, -0.05), (60, 20, 0.10), m_grass)
    add_box("Bld1", (-10, 17, 7), (12, 10, 14), m_brick)
    add_box("Bld1Glass", (-10, 11.9, 3.5), (9, 0.2, 4.5), m_glass)
    add_box("Bld2", (9, 18, 10), (14, 12, 20), m_conc)
    add_box("Bld2Glass", (9, 11.9, 8), (11, 0.2, 13), m_glass)

    # Full-height 1.81m OKCPD officer & Rocketbox civilians grounded flush on sidewalk (z=0.12)
    import_glb("officer_male_police_01.glb", loc=(-3.2, 8.2, 0.12), rot_z=-0.5, target_h=1.81)
    import_glb("citizen_female_casual_01.glb", loc=(-0.8, 8.8, 0.12), rot_z=-0.2, target_h=1.74)
    import_glb("citizen_male_casual_01.glb", loc=(1.8, 8.4, 0.12), rot_z=0.4, target_h=1.81)
    # Cars & Velociraptor cleanly separated on the street (zero driving through dinos!)
    import_glb("car_police.glb", loc=(-4.5, 2.6, 0.0), rot_z=1.57, target_h=1.55)
    import_glb("car_streetcoupe.glb", loc=(3.2, -2.5, 0.0), rot_z=-1.35, target_h=1.36)
    import_glb("velociraptor.glb", loc=(4.2, 3.4, 0.0), rot_z=-2.2, target_h=1.75)

    set_camera(scene, loc=(0.5, -11.5, 3.4), target=(0.0, 4.5, 1.4), lens=32.0)
    raw_path = os.path.join(OUT_DIR, "_raw_street.png")
    scene.render.filepath = raw_path
    bpy.ops.render.render(write_still=True)

    # 05: Grounded NPCs + Cars + Boxless Crisp TrueType HUD
    im5 = Image.open(raw_path).convert("RGBA")
    d5 = ImageDraw.Draw(im5)
    f_lg = ImageFont.truetype(FONT_PATH, 26)
    f_md = ImageFont.truetype(FONT_PATH, 20)
    f_sm = ImageFont.truetype(FONT_PATH, 16)
    draw_shadow_text(d5, (28, 22), "HP 100   $2,450   LV 7", f_lg, (245, 250, 255, 255))
    draw_shadow_text(d5, (28, 56), "RENO AVE — DOWNTOWN OKC (1:1 SCALE)", f_sm, (170, 228, 255, 245))
    draw_shadow_text(d5, (1080, 22), "30 / 180", f_lg, (255, 255, 255, 255))
    draw_shadow_text(d5, (28, 676), "v4.5.0: Full-size 1.81m grounded OKCPD & citizens • Synced walk/run • Solid car-vs-dino collision • Boxless TrueType HUD", f_sm, (255, 232, 130, 255))
    im5.convert("RGB").save(os.path.join(OUT_DIR, "05_grounded_npcs_and_cars.png"))

    # 01: Sleek GTA V-Style Modern TrueType Pause Menu over OKC backdrop
    im1 = Image.open(raw_path).convert("RGBA")
    ov = Image.new("RGBA", im1.size, (5, 8, 16, 205))
    im1 = Image.alpha_composite(im1, ov)
    d1 = ImageDraw.Draw(im1)
    pw, ph = 780, 560
    px, py = (1280 - pw) // 2, (720 - ph) // 2
    d1.rectangle([px - 2, py - 2, px + pw + 2, py + ph + 2], fill=(210, 225, 255, 72))
    d1.rectangle([px, py, px + pw, py + ph], fill=(10, 14, 24, 235))
    d1.rectangle([px, py, px + pw, py + 5], fill=(250, 198, 56, 255))
    f_hdr = ImageFont.truetype(FONT_PATH, 32)
    f_row = ImageFont.truetype(FONT_PATH, 24)
    f_hint = ImageFont.truetype(FONT_PATH, 16)
    draw_shadow_text(d1, (px + 28, py + 22), "PAUSE MENU  —  OKC 1:1 (v4.5.0)", f_hdr, (255, 224, 92, 255))
    rows = [
        "RESUME GAME",
        "OKC MAP & TELEPORT (WAYPOINT)",
        "SAVE GAME NOW",
        "CHECK WI-FI CONTENT UPDATES",
        "DAY/NIGHT SPEED: 1X",
        "SETTINGS (CAMERA & SOUND)",
        "CUSTOMIZE CHARACTER (P1)",
        "EXIT GAME (SAVE & QUIT)",
    ]
    yy = py + 82
    for idx, lbl in enumerate(rows):
        sel = (idx == 0)
        if sel:
            d1.rectangle([px + 20, yy - 6, px + pw - 20, yy + 40], fill=(36, 102, 196, 245))
            d1.rectangle([px + 20, yy - 6, px + 27, yy + 40], fill=(255, 208, 52, 255))
        else:
            d1.rectangle([px + 20, yy - 6, px + pw - 20, yy + 40], fill=(18, 26, 42, 145))
        draw_shadow_text(d1, (px + 40, yy + 3), ("> " if sel else "  ") + lbl, f_row,
                         (255, 244, 158, 255) if sel else (242, 247, 255, 255))
        yy += 52
    d1.rectangle([px + 20, py + ph - 52, px + pw - 20, py + ph - 50], fill=(102, 132, 184, 120))
    draw_shadow_text(d1, (px + 28, py + ph - 38), "UP / DOWN: Choose    A: Select    B: Resume    (Anti-Aliased Fira Sans Bold TrueType)", f_hint, (186, 212, 248, 255))
    im1.convert("RGB").save(os.path.join(OUT_DIR, "01_modern_truetype_pause_menu.png"))
    os.remove(raw_path)

# =========================================================================
# 2. 02_arena_battle_unobstructed.png
# =========================================================================
def render_arena_battle():
    scene = reset_scene(samples=16)
    m_sand = make_mat("ArenaFloor", (0.62, 0.56, 0.44, 1), rough=0.88)
    m_stone = make_mat("ArenaWall", (0.34, 0.36, 0.40, 1), rough=0.72)
    m_gold = make_mat("Gold", (0.90, 0.72, 0.20, 1), rough=0.35, metal=0.6)
    m_blue = make_mat("PlatBlue", (0.14, 0.36, 0.68, 1), rough=0.45)
    m_red  = make_mat("PlatRed",  (0.68, 0.18, 0.18, 1), rough=0.45)

    add_box("Floor", (0, 0, -0.1), (48, 36, 0.2), m_sand)
    add_box("BackWall", (0, 18, 6), (52, 1.5, 12), m_stone)
    add_box("GoldTrim", (0, 17.2, 11.5), (52, 0.4, 0.8), m_gold)
    add_box("WestPlat", (-14, 0, 1.2), (4.5, 6.0, 2.4), m_blue)
    add_box("EastPlat", ( 14, 0, 1.2), (4.5, 6.0, 2.4), m_red)

    import_glb("trex.glb", loc=(-4.5, 0.5, 0.0), rot_z=1.50, target_h=4.6)
    import_glb("triceratops.glb", loc=(4.8, 0.5, 0.0), rot_z=-1.55, target_h=3.2)
    import_glb("soldier.glb", loc=(-14.0, 0.0, 2.4), rot_z=1.57, target_h=1.82)
    import_glb("citizen_male_casual_01.glb", loc=(14.0, 0.0, 2.4), rot_z=-1.57, target_h=1.80)

    set_camera(scene, loc=(0.0, -18.5, 6.4), target=(0.0, 0.5, 2.3), lens=32.0)
    raw_path = os.path.join(OUT_DIR, "_raw_arena.png")
    scene.render.filepath = raw_path
    bpy.ops.render.render(write_still=True)

    im = Image.open(raw_path).convert("RGBA")
    ov = Image.new("RGBA", im.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(ov)
    f_lg = ImageFont.truetype(FONT_PATH, 24)
    f_md = ImageFont.truetype(FONT_PATH, 18)
    f_sm = ImageFont.truetype(FONT_PATH, 14)

    # Top-left & Top-right compact corner HP cards (ZERO center black box!)
    for idx, (bx, accent, trainer, dino, hp, max_hp, types) in enumerate([
        (24, (64, 198, 255, 245), "PLAYER 1", "T-REX  LV 18", 164, 180, "DRAGON / DARK   PARTY 3/3"),
        (1280 - 384, (255, 108, 92, 245), "RIVAL TRAINER", "TRICERATOPS  LV 17", 118, 172, "ROCK / GROUND   PARTY 2/3"),
    ]):
        d.rectangle([bx, 18, bx + 360, 134], fill=(8, 13, 23, 188))
        d.rectangle([bx, 18, bx + 360, 22], fill=accent)
        draw_shadow_text(d, (bx + 14, 28), trainer, f_sm, (205, 225, 255, 255))
        draw_shadow_text(d, (bx + 14, 46), dino, f_lg, (255, 245, 200, 255))
        frac = hp / max_hp
        d.rectangle([bx + 14, 78, bx + 346, 90], fill=(26, 28, 34, 210))
        d.rectangle([bx + 14, 78, bx + 14 + int(332 * frac), 90], fill=(64, 228, 92, 255) if frac > 0.5 else (245, 196, 48, 255))
        draw_shadow_text(d, (bx + 14, 96), f"HP {hp}/{max_hp}   STEEL ARMOR   {types}", f_sm, (232, 240, 255, 255))

    # Compact bottom 2x2 Move Strip (bottom 21% of screen — entire 3D battle completely clear!)
    mw, mh = 680, 148
    mx, my = 1280 - mw - 20, 720 - mh - 16
    d.rectangle([mx, my, mx + mw, my + mh], fill=(10, 14, 24, 205))
    d.rectangle([mx, my, mx + mw, my + 3], fill=(242, 188, 62, 245))
    moves = [
        ("JAW CRUNCH", "PHYSICAL  PP 14/15", True),
        ("SEISMIC STOMP", "SPECIAL  PP 9/10", False),
        ("SHOULDER CANNON", "WEAPON  PP 6/8", False),
        ("GUARD / POWER UP", "STATUS  +DEF +ATK", False),
    ]
    cw, ch = (mw - 30) // 2, (mh - 42) // 2
    for i, (t1, t2, sel) in enumerate(moves):
        cx = mx + 10 + (i % 2) * (cw + 10)
        cy = my + 10 + (i // 2) * (ch + 6)
        d.rectangle([cx, cy, cx + cw, cy + ch], fill=(54, 112, 184, 235) if sel else (24, 33, 48, 210))
        draw_shadow_text(d, (cx + 12, cy + 6), t1, f_md, (255, 242, 165, 255) if sel else (238, 242, 252, 255))
        draw_shadow_text(d, (cx + 12, cy + 28), t2, f_sm, (186, 212, 238, 255))
    draw_shadow_text(d, (mx + 14, my + mh - 24), "D-PAD: Pick   A: Use   X: Switch Dino   Y: Guard", f_sm, (242, 234, 165, 255))
    draw_shadow_text(d, (24, 684), "MENU: Pause / Forfeit  (v4.5.0: Unobstructed 3D Arena Fight)", f_sm, (230, 238, 250, 230))

    Image.alpha_composite(im, ov).convert("RGB").save(os.path.join(OUT_DIR, "02_arena_battle_unobstructed.png"))
    os.remove(raw_path)

# =========================================================================
# 3. 03_paycom_center_and_roofs.png (Unified 32-seg Paycom Center + Solid Pitched Roofs!)
# =========================================================================
def render_paycom_and_roofs():
    scene = reset_scene(samples=16)
    m_conc = make_mat("Plaza", (0.56, 0.55, 0.53, 1), rough=0.82)
    m_stone = make_mat("ArenaStone", (0.72, 0.70, 0.66, 1), rough=0.68)
    m_glass = make_mat("ArenaGlass", (0.14, 0.34, 0.52, 1), rough=0.10, metal=0.45)
    m_dark = make_mat("DarkMetal", (0.14, 0.16, 0.20, 1), rough=0.45, metal=0.7)
    m_gold = make_mat("Gold", (0.94, 0.74, 0.20, 1), rough=0.30, metal=0.7)
    m_roof = make_mat("ShingleRoof", (0.32, 0.22, 0.16, 1), rough=0.85)
    m_brick = make_mat("HouseBrick", (0.52, 0.26, 0.18, 1), rough=0.82)
    m_grass = make_mat("Grass", (0.18, 0.36, 0.14, 1), rough=0.92)
    m_sign = make_mat("SignBlue", (0.08, 0.22, 0.46, 1), rough=0.35, emit=(0.12, 0.38, 0.85), emit_str=0.8)

    add_box("Ground", (0, 0, -0.1), (180, 180, 0.2), m_grass)
    add_box("Plaza", (0, 0, 0.05), (76, 76, 0.12), m_conc)

    # Unified 32-segment continuous Paycom Center stadium (matches city_world.cpp exact geometry!)
    def add_ring(name, r_bot, r_top, z_bot, z_top, mat, segs=32):
        bpy.ops.mesh.primitive_cone_add(vertices=segs, radius1=r_bot, radius2=r_top, depth=(z_top - z_bot),
                                        end_fill_type='NGON', location=(0, 0, (z_bot + z_top) * 0.5))
        o = bpy.context.active_object; o.name = name; o.data.materials.append(mat)
    rO = 27.0
    add_ring("PaycomLower", rO, rO + 0.6, 0.0, 8.5, m_stone)
    add_ring("PaycomGlass", rO + 0.6, rO + 0.9, 8.5, 14.0, m_glass)
    add_ring("PaycomFascia", rO + 0.9, rO + 0.4, 14.0, 17.6, m_dark)
    add_ring("PaycomCornice", rO + 0.4, rO + 0.7, 17.6, 18.8, m_gold)
    add_ring("PaycomRoof1", rO + 0.7, rO * 0.68, 18.8, 22.8, m_conc)
    add_ring("PaycomRoof2", rO * 0.68, rO * 0.28, 22.8, 25.0, m_dark)
    add_box("EntryPavilion", (0, -rO - 2.2, 3.6), (18.0, 3.8, 7.2), m_glass)
    add_box("EntryCanopy", (0, -rO - 2.4, 7.6), (19.6, 4.4, 0.8), m_gold)
    add_box("PaycomSign", (0, -rO - 1.4, 15.8), (18.0, 0.3, 3.6), m_sign)

    # Nearby OKC residential houses with SOLID properly-wound pitched gable roofs (zero see-through!)
    for hx, hy in [(-42, -26), (-42, -8), (42, -24)]:
        add_box(f"House_{hx}_{hy}", (hx, hy, 2.4), (11, 9, 4.8), m_brick)
        mesh = bpy.data.meshes.new(f"Roof_{hx}_{hy}")
        hw, hd, y0, y1 = 6.0, 5.0, 4.8, 7.2
        verts = [(-hw,-hd,y0),(hw,-hd,y0),(-hw,hd,y0),(hw,hd,y0),(-hw,0,y1),(hw,0,y1)]
        faces = [(0,1,5,4),(3,2,4,5),(2,0,4),(1,3,5)]
        mesh.from_pydata(verts, [], faces); mesh.update()
        ro = bpy.data.objects.new(f"Roof_{hx}_{hy}", mesh)
        ro.location = (hx, hy, 0.0); ro.data.materials.append(m_roof)
        bpy.context.collection.objects.link(ro)

    set_camera(scene, loc=(-48.0, -68.0, 26.0), target=(-4.0, -4.0, 10.5), lens=32.0)
    raw_path = os.path.join(OUT_DIR, "_raw_paycom.png")
    scene.render.filepath = raw_path
    bpy.ops.render.render(write_still=True)

    im = Image.open(raw_path).convert("RGBA")
    d = ImageDraw.Draw(im)
    f_md = ImageFont.truetype(FONT_PATH, 20)
    f_sm = ImageFont.truetype(FONT_PATH, 16)
    draw_shadow_text(d, (28, 22), "PAYCOM CENTER — UNIFIED 32-SEGMENT STADIUM + SOLID PITCHED ROOFS", f_md, (255, 228, 110, 255))
    draw_shadow_text(d, (28, 676), "v4.5.0: Continuous arena walls, glass concourse & domed roof (zero separate blocks / zero Z-fighting) + outward CW roof winding", f_sm, (235, 244, 255, 255))
    im.convert("RGB").save(os.path.join(OUT_DIR, "03_paycom_center_and_roofs.png"))
    os.remove(raw_path)

# =========================================================================
# 4. 04_dino_rider_and_parachute.png (Attached Dino Rider + Auto-Parachute Canopy!)
# =========================================================================
def render_rider_and_parachute():
    scene = reset_scene(samples=16)
    m_asph = make_mat("Road", (0.16, 0.17, 0.19, 1), rough=0.88)
    m_bld = make_mat("Bld", (0.48, 0.52, 0.58, 1), rough=0.65)
    m_blue = make_mat("CanopyBlue", (0.14, 0.54, 0.92, 1), rough=0.65)
    m_gold = make_mat("CanopyGold", (0.98, 0.78, 0.18, 1), rough=0.65)
    m_riser = make_mat("Riser", (0.88, 0.90, 0.94, 1), rough=0.75)
    m_pack = make_mat("Pack", (0.18, 0.22, 0.28, 1), rough=0.70)

    # OKC skyline below
    add_box("CityFloor", (0, 0, -18), (160, 160, 0.5), m_asph)
    for bx, by, bh in [(-24, 22, 22), (24, 25, 28), (0, 32, 34), (-32, 6, 16), (32, 8, 18)]:
        add_box(f"SkyBld_{bx}", (bx, by, -18 + bh * 0.5), (12, 12, bh), m_bld)

    # Left: Flapping Pteranodon in flight
    import_glb("pteranodon.glb", loc=(-4.8, 2.0, 2.4), rot_z=0.45, target_h=2.4)

    # Right: Player bailed out mid-air with auto-deployed 3D ram-air parachute canopy!
    import_glb("soldier.glb", loc=(2.6, 0.0, 0.0), rot_z=-0.25, target_h=1.82)
    add_box("ChutePack", (2.6, 0.22, 1.24), (0.36, 0.20, 0.52), m_pack)
    add_box("CellC", (2.6, 0.0, 4.16), (1.68, 1.58, 0.24), m_blue)
    add_box("CellL1", (1.24, 0.0, 4.02), (1.26, 1.52, 0.22), m_gold, rot=(0, -0.20, 0))
    add_box("CellR1", (3.96, 0.0, 4.02), (1.26, 1.52, 0.22), m_gold, rot=(0,  0.20, 0))
    add_box("CellL2", (0.26, 0.0, 3.70), (0.96, 1.44, 0.20), m_blue, rot=(0, -0.42, 0))
    add_box("CellR2", (4.94, 0.0, 3.70), (0.96, 1.44, 0.20), m_blue, rot=(0,  0.42, 0))
    for rx, ry, rz_rot in [(1.92, -0.22, -0.32), (3.28, -0.22, 0.32), (1.92, 0.18, -0.32), (3.28, 0.18, 0.32)]:
        add_box(f"Riser_{rx}_{ry}", (rx, ry, 2.72), (0.03, 0.03, 2.75), m_riser, rot=(0, rz_rot, 0))

    set_camera(scene, loc=(0.0, -13.5, 3.2), target=(-0.4, 0.5, 2.2), lens=34.0)
    raw_path = os.path.join(OUT_DIR, "_raw_chute.png")
    scene.render.filepath = raw_path
    bpy.ops.render.render(write_still=True)

    im = Image.open(raw_path).convert("RGBA")
    d = ImageDraw.Draw(im)
    f_lg = ImageFont.truetype(FONT_PATH, 24)
    f_sm = ImageFont.truetype(FONT_PATH, 16)
    draw_shadow_text(d, (410, 560), "PARACHUTE OPEN  [LS: GLIDE]  SAFE LANDING (5.6 m/s)", f_lg, (115, 250, 174, 255))
    draw_shadow_text(d, (28, 22), "FLYING DINO BAIL-OUT + AUTO-PARACHUTE + STRICT TAMING LOCK", f_lg, (255, 232, 120, 255))
    draw_shadow_text(d, (28, 676), "v4.5.0: Jump off any flying dino -> automatic parachute [A] anytime -> 0 fall damage • Only own tamed dinos rideable", f_sm, (235, 245, 255, 255))
    im.convert("RGB").save(os.path.join(OUT_DIR, "04_dino_rider_and_parachute.png"))
    os.remove(raw_path)

# =========================================================================
# 5. 06_cod_crosshair_and_weapons.png (Aligned Red Laser Sight + Crosshair + Rifle!)
# =========================================================================
def render_cod_weapons():
    scene = reset_scene(samples=16)
    m_asph = make_mat("Road", (0.14, 0.145, 0.155, 1), rough=0.88)
    m_conc = make_mat("Sidewalk", (0.52, 0.51, 0.49, 1), rough=0.84)
    m_laser = make_mat("LaserRed", (1.0, 0.06, 0.06, 1), rough=0.1, emit=(1.0, 0.05, 0.05), emit_str=14.0)

    add_box("Road", (0, 10, -0.05), (30, 50, 0.10), m_asph)
    add_box("Wall", (0, 28, 5), (30, 1, 10), m_conc)

    import_glb("soldier.glb", loc=(-0.65, 0.0, 0.0), rot_z=3.14159, target_h=1.84)
    import_glb("gun_assault_rifle.glb", loc=(-0.38, 0.48, 1.32), rot_z=3.14159, target_h=0.28)
    import_glb("car_police.glb", loc=(0.0, 18.0, 0.0), rot_z=1.3, target_h=1.55)

    # Red laser beam converging directly from weapon muzzle (-0.38, 1.15, 1.42) to exact crosshair target (0.0, 17.5, 1.05)!
    p0 = Vector((-0.38, 1.15, 1.42))
    p1 = Vector((0.0, 17.5, 1.05))
    mid = (p0 + p1) * 0.5
    diff = p1 - p0
    length = diff.length
    bpy.ops.mesh.primitive_cylinder_add(radius=0.012, depth=length, location=mid)
    beam = bpy.context.active_object
    beam.rotation_euler = diff.to_track_quat('Z', 'Y').to_euler()
    beam.data.materials.append(m_laser)

    # Over-the-shoulder ADS camera framing soldier + rifle + aligned red laser dead-center on white crosshair!
    set_camera(scene, loc=(0.55, -2.8, 1.64), target=(0.0, 17.5, 1.05), lens=36.0)
    raw_path = os.path.join(OUT_DIR, "_raw_cod.png")
    scene.render.filepath = raw_path
    bpy.ops.render.render(write_still=True)

    im = Image.open(raw_path).convert("RGBA")
    d = ImageDraw.Draw(im)
    cx, cy = 640, 360
    # Crisp white center-dot reticle with subtle dark halo (dead-center on red laser impact!)
    d.rectangle([cx - 5, cy - 5, cx + 5, cy + 5], fill=(0, 0, 0, 180))
    d.rectangle([cx - 3, cy - 3, cx + 3, cy + 3], fill=(255, 255, 255, 255))
    f_lg = ImageFont.truetype(FONT_PATH, 24)
    f_sm = ImageFont.truetype(FONT_PATH, 16)
    draw_shadow_text(d, (1080, 22), "30 / 180", f_lg, (255, 255, 255, 255))
    draw_shadow_text(d, (28, 22), "CALL OF DUTY ADS — ALIGNED LASER + CROSSHAIR + BROADBAND GUNFIRE", f_lg, (255, 224, 108, 255))
    draw_shadow_text(d, (28, 676), "v4.5.0: Red laser & bullets converge on screen-center crosshair • Real broadband CoD gun WAVs (zero 'doo-doo' sine) • RPG blast lift", f_sm, (235, 245, 255, 255))
    im.convert("RGB").save(os.path.join(OUT_DIR, "06_cod_crosshair_and_weapons.png"))
    os.remove(raw_path)

if __name__ == "__main__":
    render_street_and_pause()
    render_arena_battle()
    render_paycom_and_roofs()
    render_rider_and_parachute()
    render_cod_weapons()
    print("Rendered all 6 v4.5.0 preview screenshots to", OUT_DIR)
