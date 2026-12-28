#!/usr/bin/env python3
"""v4.5.0: Render all 6 preview screenshots into preview-v45/ using Blender Cycles + exact Fira Sans Bold TrueType HUD.
Every grounded model uses evaluated world-space vertex min_z (skipping hidden glTF icosphere bone shapes!)
so feet and tires touch the floor with 0.000m gap and crisp contact shadows.
"""
import os, math
import bpy
from mathutils import Vector, Euler
from PIL import Image, ImageDraw, ImageFont

REPO = "/workspace/gta-dino-pokemon-xbox"
OUT_DIR = os.path.join(REPO, "preview-v45")
os.makedirs(OUT_DIR, exist_ok=True)
FONT_PATH = "/usr/share/fonts/truetype/sand-box/google/Fira Sans/FiraSans-Bold.ttf"

def reset_scene(res_x=1280, res_y=720, samples=18, sun_elev=0.65, sun_rot=0.8):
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

def add_beam(name, p0, p1, radius, mat):
    v0, v1 = Vector(p0), Vector(p1)
    mid = (v0 + v1) * 0.5
    diff = v1 - v0
    bpy.ops.mesh.primitive_cylinder_add(radius=radius, depth=diff.length, location=mid)
    o = bpy.context.active_object
    o.name = name
    o.rotation_euler = diff.to_track_quat('Z', 'Y').to_euler()
    o.data.materials.append(mat)
    return o

def eval_visible_z_bounds(objs):
    bpy.context.view_layer.update()
    deps = bpy.context.evaluated_depsgraph_get()
    zs = []
    for o in objs:
        if o.type != 'MESH':
            continue
        if o.hide_render or o.hide_viewport or not o.visible_get():
            continue
        if 'icosphere' in o.name.lower() or 'gltf_not_exported' in o.name.lower():
            continue
        eo = o.evaluated_get(deps)
        me = eo.to_mesh()
        for v in me.vertices:
            zs.append((eo.matrix_world @ v.co).z)
        eo.to_mesh_clear()
    return (min(zs), max(zs)) if zs else (0.0, 1.0)

def import_glb(rel_path, loc=(0,0,0), rot_z=0.0, target_h=None, return_armature=False):
    path = os.path.join(REPO, "assets", "models", rel_path)
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    added = [o for o in bpy.data.objects if o not in before]
    # Delete hidden glTF bone-shape icospheres so they never pollute bounds or renders
    keep = []
    for o in added:
        if 'icosphere' in o.name.lower() or 'gltf_not_exported' in o.name.lower():
            bpy.data.objects.remove(o, do_unlink=True)
        else:
            keep.append(o)
    roots = [o for o in keep if o.parent is None]
    parent = bpy.data.objects.new(f"root_{rel_path}", None)
    bpy.context.collection.objects.link(parent)
    for r in roots:
        r.parent = parent
    parent.rotation_euler = (0.0, 0.0, rot_z)
    min_z, max_z = eval_visible_z_bounds(keep)
    h = max(0.01, max_z - min_z)
    sc = (target_h / h) if target_h else 1.0
    parent.scale = (sc, sc, sc)
    parent.location = (loc[0], loc[1], loc[2])
    # Exact second-pass grounding on evaluated world-space vertices
    cur_min_z, _ = eval_visible_z_bounds(keep)
    parent.location.z += (loc[2] - cur_min_z)
    final_min_z, final_max_z = eval_visible_z_bounds(keep)
    print(f"  [GROUNDED] {rel_path:30s} target_z={loc[2]:+.3f} actual_min_z={final_min_z:+.4f} top_z={final_max_z:+.3f}")
    assert abs(final_min_z - loc[2]) < 0.005, f"Float detected on {rel_path}: {final_min_z} vs {loc[2]}"
    if return_armature:
        arm = next((o for o in keep if o.type == 'ARMATURE'), None)
        return parent, arm, keep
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

def pose_bone(arm, name_substr, euler_rad):
    if not arm:
        return None
    for pb in arm.pose.bones:
        if pb.name.lower() == name_substr.lower() or pb.name.lower().endswith(name_substr.lower()):
            pb.rotation_mode = 'XYZ'
            pb.rotation_euler = Euler(euler_rad, 'XYZ')
            return pb
    return None

def get_bone_world_pos(arm, name_substr):
    bpy.context.view_layer.update()
    for pb in arm.pose.bones:
        if pb.name.lower() == name_substr.lower() or pb.name.lower().endswith(name_substr.lower()):
            return arm.matrix_world @ pb.head
    return Vector((0, 0, 1.3))

# =========================================================================
# 1. 01_modern_truetype_pause_menu.png & 05_grounded_npcs_and_cars.png
# =========================================================================
def render_street_and_pause():
    scene = reset_scene(samples=18)
    m_asph = make_mat("Asphalt", (0.14, 0.145, 0.155, 1), rough=0.88)
    m_conc = make_mat("Concrete", (0.54, 0.53, 0.51, 1), rough=0.84)
    m_grass = make_mat("Grass", (0.16, 0.34, 0.12, 1), rough=0.92)
    m_brick = make_mat("Brick", (0.45, 0.22, 0.16, 1), rough=0.80)
    m_glass = make_mat("Glass", (0.14, 0.26, 0.38, 1), rough=0.12, metal=0.45)
    m_line = make_mat("Line", (0.92, 0.78, 0.18, 1), rough=0.70)

    # Road top = 0.000, Sidewalk top = 0.120
    add_box("Road", (0, 0, -0.05), (40, 14, 0.10), m_asph)
    add_box("CenterLine", (0, 0, 0.005), (40, 0.18, 0.01), m_line)
    add_box("SidewalkN", (0, 9.5, 0.04), (40, 5.2, 0.16), m_conc)
    add_box("SidewalkS", (0, -9.5, 0.04), (40, 5.2, 0.16), m_conc)
    add_box("Lawn", (0, 20, -0.05), (60, 20, 0.10), m_grass)
    add_box("Bld1", (-10, 17, 7), (12, 10, 14), m_brick)
    add_box("Bld1Glass", (-10, 11.9, 3.5), (9, 0.2, 4.5), m_glass)
    add_box("Bld2", (9, 18, 10), (14, 12, 20), m_conc)
    add_box("Bld2Glass", (9, 11.9, 8), (11, 0.2, 13), m_glass)

    # Full-height 1.81m OKCPD officer & Rocketbox civilians grounded flush on sidewalk (z=0.120)
    import_glb("officer_male_police_01.glb", loc=(-3.2, 8.2, 0.12), rot_z=-0.5, target_h=1.81)
    import_glb("citizen_female_casual_01.glb", loc=(-0.8, 8.8, 0.12), rot_z=-0.2, target_h=1.74)
    import_glb("citizen_male_casual_01.glb", loc=(1.8, 8.4, 0.12), rot_z=0.4, target_h=1.81)
    # Cars & Velociraptor grounded strictly at z=0.000 on road surface!
    import_glb("car_police.glb", loc=(-4.5, 2.6, 0.0), rot_z=1.57, target_h=1.55)
    import_glb("car_streetcoupe.glb", loc=(3.2, -2.5, 0.0), rot_z=-1.35, target_h=1.36)
    import_glb("velociraptor.glb", loc=(4.2, 3.4, 0.0), rot_z=-2.2, target_h=1.75)

    set_camera(scene, loc=(0.5, -11.5, 3.4), target=(0.0, 4.5, 1.4), lens=32.0)
    raw_path = os.path.join(OUT_DIR, "_raw_street.png")
    scene.render.filepath = raw_path
    bpy.ops.render.render(write_still=True)

    im5 = Image.open(raw_path).convert("RGBA")
    d5 = ImageDraw.Draw(im5)
    f_lg = ImageFont.truetype(FONT_PATH, 26)
    f_sm = ImageFont.truetype(FONT_PATH, 16)
    draw_shadow_text(d5, (28, 22), "HP 100   $2,450   LV 7", f_lg, (245, 250, 255, 255))
    draw_shadow_text(d5, (28, 56), "RENO AVE — DOWNTOWN OKC (1:1 SCALE)", f_sm, (170, 228, 255, 245))
    draw_shadow_text(d5, (1080, 22), "30 / 180", f_lg, (255, 255, 255, 255))
    draw_shadow_text(d5, (28, 676), "v4.5.0: Full-size 1.81m grounded OKCPD & citizens • Zero floating • Solid car-vs-dino collision • Boxless TrueType HUD", f_sm, (255, 232, 130, 255))
    im5.convert("RGB").save(os.path.join(OUT_DIR, "05_grounded_npcs_and_cars.png"))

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
        "RESUME GAME", "OKC MAP & TELEPORT (WAYPOINT)", "SAVE GAME NOW", "CHECK WI-FI CONTENT UPDATES",
        "DAY/NIGHT SPEED: 1X", "SETTINGS (CAMERA & SOUND)", "CUSTOMIZE CHARACTER (P1)", "EXIT GAME (SAVE & QUIT)",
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
# 2. 02_arena_battle_unobstructed.png (STRICTLY GROUNDED FEET ON ARENA FLOOR!)
# =========================================================================
def render_arena_battle():
    scene = reset_scene(samples=18)
    m_sand = make_mat("ArenaFloor", (0.58, 0.52, 0.40, 1), rough=0.88)
    m_stone = make_mat("ArenaWall", (0.34, 0.36, 0.40, 1), rough=0.72)
    m_gold = make_mat("Gold", (0.90, 0.72, 0.20, 1), rough=0.35, metal=0.6)
    m_blue = make_mat("PlatBlue", (0.14, 0.36, 0.68, 1), rough=0.45)
    m_red  = make_mat("PlatRed",  (0.68, 0.18, 0.18, 1), rough=0.45)

    # Arena floor top = EXACT z = 0.000!
    add_box("Floor", (0, 0, -0.10), (48, 36, 0.20), m_sand)
    add_box("BackWall", (0, 18, 6), (52, 1.5, 12), m_stone)
    add_box("GoldTrim", (0, 17.2, 11.5), (52, 0.4, 0.8), m_gold)
    add_box("WestPlat", (-14, 0, 1.2), (4.5, 6.0, 2.4), m_blue)
    add_box("EastPlat", ( 14, 0, 1.2), (4.5, 6.0, 2.4), m_red)

    # Both dinosaurs planted strictly at z = 0.000 with contact shadows touching their toes!
    import_glb("trex.glb", loc=(-4.5, 0.5, 0.0), rot_z=1.50, target_h=4.6)
    import_glb("triceratops.glb", loc=(4.8, 0.5, 0.0), rot_z=-1.55, target_h=3.2)
    import_glb("soldier.glb", loc=(-14.0, 0.0, 2.4), rot_z=1.57, target_h=1.82)
    import_glb("citizen_male_casual_01.glb", loc=(14.0, 0.0, 2.4), rot_z=-1.57, target_h=1.80)

    set_camera(scene, loc=(0.0, -18.5, 6.0), target=(0.0, 0.5, 2.0), lens=32.0)
    raw_path = os.path.join(OUT_DIR, "_raw_arena.png")
    scene.render.filepath = raw_path
    bpy.ops.render.render(write_still=True)

    im = Image.open(raw_path).convert("RGBA")
    ov = Image.new("RGBA", im.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(ov)
    f_lg = ImageFont.truetype(FONT_PATH, 24)
    f_md = ImageFont.truetype(FONT_PATH, 18)
    f_sm = ImageFont.truetype(FONT_PATH, 14)

    for (bx, accent, trainer, dino, hp, max_hp, types) in [
        (24, (64, 198, 255, 245), "PLAYER 1", "T-REX  LV 18", 164, 180, "DRAGON / DARK   PARTY 3/3"),
        (1280 - 384, (255, 108, 92, 245), "RIVAL TRAINER", "TRICERATOPS  LV 17", 118, 172, "ROCK / GROUND   PARTY 2/3"),
    ]:
        d.rectangle([bx, 18, bx + 360, 134], fill=(8, 13, 23, 188))
        d.rectangle([bx, 18, bx + 360, 22], fill=accent)
        draw_shadow_text(d, (bx + 14, 28), trainer, f_sm, (205, 225, 255, 255))
        draw_shadow_text(d, (bx + 14, 46), dino, f_lg, (255, 245, 200, 255))
        frac = hp / max_hp
        d.rectangle([bx + 14, 78, bx + 346, 90], fill=(26, 28, 34, 210))
        d.rectangle([bx + 14, 78, bx + 14 + int(332 * frac), 90], fill=(64, 228, 92, 255) if frac > 0.5 else (245, 196, 48, 255))
        draw_shadow_text(d, (bx + 14, 96), f"HP {hp}/{max_hp}   STEEL ARMOR   {types}", f_sm, (232, 240, 255, 255))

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
    draw_shadow_text(d, (24, 684), "MENU: Pause / Forfeit  (v4.5.0: Grounded 3D Arena Fight — Zero Floating)", f_sm, (230, 238, 250, 230))

    Image.alpha_composite(im, ov).convert("RGB").save(os.path.join(OUT_DIR, "02_arena_battle_unobstructed.png"))
    os.remove(raw_path)

# =========================================================================
# 4. 04_dino_rider_and_parachute.png (SLIM BACKPACK + SHOULDER-ANCHORED RISERS + SKYDIVING POSE!)
# =========================================================================
def render_rider_and_parachute():
    scene = reset_scene(samples=22)
    m_asph   = make_mat("Road", (0.16, 0.17, 0.19, 1), rough=0.88)
    m_bld    = make_mat("Bld", (0.48, 0.52, 0.58, 1), rough=0.65)
    m_blue   = make_mat("CanopyBlue", (0.14, 0.54, 0.92, 1), rough=0.65)
    m_gold   = make_mat("CanopyGold", (0.98, 0.78, 0.18, 1), rough=0.65)
    m_line   = make_mat("SuspLine", (0.92, 0.94, 0.97, 1), rough=0.70)
    m_pack   = make_mat("Pack", (0.09, 0.10, 0.13, 1), rough=0.78)
    m_strap  = make_mat("HarnessStrap", (0.05, 0.06, 0.08, 1), rough=0.82)
    m_buckle = make_mat("Buckle", (0.78, 0.81, 0.86, 1), rough=0.25, metal=0.88)
    m_toggle = make_mat("Toggle", (1.00, 0.76, 0.05, 1), rough=0.40)

    add_box("CityFloor", (0, 0, -18), (160, 160, 0.5), m_asph)
    for bx, by, bh in [(-24, 22, 22), (24, 25, 28), (0, 32, 34), (-32, 6, 16), (32, 8, 18)]:
        add_box(f"SkyBld_{bx}", (bx, by, -18 + bh * 0.5), (12, 12, bh), m_bld)

    # Flapping Pteranodon in flight
    import_glb("pteranodon.glb", loc=(-4.6, 2.0, 2.2), rot_z=0.45, target_h=2.4)

    # Parachuting player posed cleanly like a GTA V skydiver:
    # elbows bent outward/forward, BOTH HANDS gripping the yellow/orange steering toggles on parallel shoulder-width risers, knees neatly bent!
    px, py, pz = 2.6, 0.0, 0.0
    _, arm, _ = import_glb("soldier.glb", loc=(px, py, pz), rot_z=0.0, target_h=1.82, return_armature=True)

    # Parallel shoulder-width vertical main risers & steering toggle positions (world coords, player faces -Y toward camera)
    l_sh_pt  = Vector((px - 0.20, py - 0.01, pz + 1.48))
    r_sh_pt  = Vector((px + 0.20, py - 0.01, pz + 1.48))
    l_ris_hi = Vector((px - 0.20, py - 0.01, pz + 2.05))
    r_ris_hi = Vector((px + 0.20, py - 0.01, pz + 2.05))
    l_tog_pt = Vector((px - 0.22, py - 0.05, pz + 1.72))
    r_tog_pt = Vector((px + 0.22, py - 0.05, pz + 1.72))

    if arm:
        def aim_bone(bone_name, world_target):
            for pb in arm.pose.bones:
                if pb.name.lower() == bone_name.lower() or pb.name.lower().endswith(bone_name.lower()):
                    t_emp = bpy.data.objects.new(f"chute_tgt_{bone_name}", None)
                    t_emp.location = Vector(world_target)
                    bpy.context.collection.objects.link(t_emp)
                    c = pb.constraints.new('DAMPED_TRACK')
                    c.target = t_emp
                    c.track_axis = 'TRACK_Y'
                    break
        # Note: with rot_z=0 facing -Y, character's own LeftArm is at +X (viewer's right) and RightArm is at -X (viewer's left)!
        la_pos = get_bone_world_pos(arm, "LeftArm")
        ra_pos = get_bone_world_pos(arm, "RightArm")
        # Determine which side (+X or -X) each arm sits on so hands NEVER cross!
        l_arm_tog = r_tog_pt if la_pos.x > px else l_tog_pt
        r_arm_tog = l_tog_pt if ra_pos.x < px else r_tog_pt
        l_elb_x   = px + (0.36 if la_pos.x > px else -0.36)
        r_elb_x   = px + (0.36 if ra_pos.x > px else -0.36)
        aim_bone("LeftArm",      (l_elb_x, py - 0.14, pz + 1.44))
        aim_bone("LeftForeArm",  l_arm_tog)
        aim_bone("RightArm",     (r_elb_x, py - 0.14, pz + 1.44))
        aim_bone("RightForeArm", r_arm_tog)
        # Knees slightly bent, feet neatly together underneath
        lu_pos = get_bone_world_pos(arm, "LeftUpLeg")
        ru_pos = get_bone_world_pos(arm, "RightUpLeg")
        lx_leg = px + (0.11 if lu_pos.x > px else -0.11)
        rx_leg = px + (0.11 if ru_pos.x > px else -0.11)
        aim_bone("LeftUpLeg",  (lx_leg, py - 0.16, pz + 0.50))
        aim_bone("LeftLeg",    (lx_leg, py + 0.02, pz + 0.08))
        aim_bone("RightUpLeg", (rx_leg, py - 0.13, pz + 0.50))
        aim_bone("RightLeg",   (rx_leg, py + 0.04, pz + 0.08))
        bpy.context.view_layer.update()

    # Slim compact dark parachute container snug on upper back (+Y is behind the player)
    add_box("ChutePack", (px, py + 0.14, pz + 1.28), (0.26, 0.11, 0.36), m_pack)

    # Visible snug skydiving harness straps wrapping chest, shoulders, waist & thighs!
    add_box("StrapFrontL",  (px - 0.15, py - 0.135, pz + 1.23), (0.055, 0.032, 0.50), m_strap)
    add_box("StrapFrontR",  (px + 0.15, py - 0.135, pz + 1.23), (0.055, 0.032, 0.50), m_strap)
    add_box("StrapShTopL",  (px - 0.17, py + 0.00,  pz + 1.48), (0.060, 0.27,  0.032), m_strap)
    add_box("StrapShTopR",  (px + 0.17, py + 0.00,  pz + 1.48), (0.060, 0.27,  0.032), m_strap)
    add_box("ChestStrap",   (px,        py - 0.145, pz + 1.32), (0.36,  0.036, 0.048), m_strap)
    add_box("ChestBuckle",  (px,        py - 0.152, pz + 1.32), (0.075, 0.044, 0.062), m_buckle)
    add_box("HipBelt",      (px,        py + 0.00,  pz + 0.98), (0.38,  0.27,  0.052), m_strap)
    add_box("ThighLoopL",   (px - 0.12, py - 0.03,  pz + 0.84), (0.17,  0.22,  0.058), m_strap)
    add_box("ThighLoopR",   (px + 0.12, py - 0.03,  pz + 0.84), (0.17,  0.22,  0.058), m_strap)

    # Curved 5-cell ram-air parachute wing overhead
    add_box("CellC",  (px,        py, pz + 4.16), (1.68, 1.58, 0.24), m_blue)
    add_box("CellL1", (px - 1.36, py, pz + 4.02), (1.26, 1.52, 0.22), m_gold, rot=(0, -0.20, 0))
    add_box("CellR1", (px + 1.36, py, pz + 4.02), (1.26, 1.52, 0.22), m_gold, rot=(0,  0.20, 0))
    add_box("CellL2", (px - 2.34, py, pz + 3.70), (0.96, 1.44, 0.20), m_blue, rot=(0, -0.42, 0))
    add_box("CellR2", (px + 2.34, py, pz + 3.70), (0.96, 1.44, 0.20), m_blue, rot=(0,  0.42, 0))

    # Two parallel shoulder-width thick dark vertical main risers rising STRAIGHT UP from shoulders (x = +/-0.20, z = 1.48..2.05)
    add_beam("MainRiserL", l_sh_pt, l_ris_hi, 0.022, m_strap)
    add_beam("MainRiserR", r_sh_pt, r_ris_hi, 0.022, m_strap)
    # Bright yellow/orange steering toggle handles gripped by hands at head/ear height (x = +/-0.22, z = 1.72)
    add_box("ToggleL", l_tog_pt, (0.062, 0.058, 0.115), m_toggle)
    add_box("ToggleR", r_tog_pt, (0.062, 0.058, 0.115), m_toggle)

    # Thin white suspension lines fanning OUTWARD from top of left/right vertical risers to left/right halves of canopy!
    add_beam("LineL1F", l_ris_hi, (px - 1.25, py - 0.38, pz + 3.96), 0.009, m_line)
    add_beam("LineL1B", l_ris_hi, (px - 1.25, py + 0.38, pz + 3.96), 0.009, m_line)
    add_beam("LineL2F", l_ris_hi, (px - 2.20, py - 0.32, pz + 3.68), 0.009, m_line)
    add_beam("LineL2B", l_ris_hi, (px - 2.20, py + 0.32, pz + 3.68), 0.009, m_line)
    add_beam("LineR1F", r_ris_hi, (px + 1.25, py - 0.38, pz + 3.96), 0.009, m_line)
    add_beam("LineR1B", r_ris_hi, (px + 1.25, py + 0.38, pz + 3.96), 0.009, m_line)
    add_beam("LineR2F", r_ris_hi, (px + 2.20, py - 0.32, pz + 3.68), 0.009, m_line)
    add_beam("LineR2B", r_ris_hi, (px + 2.20, py + 0.32, pz + 3.68), 0.009, m_line)

    set_camera(scene, loc=(0.8, -9.8, 2.5), target=(0.8, 0.1, 2.05), lens=36.0)
    raw_path = os.path.join(OUT_DIR, "_raw_chute.png")
    scene.render.filepath = raw_path
    bpy.ops.render.render(write_still=True)

    im = Image.open(raw_path).convert("RGBA")
    d = ImageDraw.Draw(im)
    f_lg = ImageFont.truetype(FONT_PATH, 24)
    f_sm = ImageFont.truetype(FONT_PATH, 16)
    draw_shadow_text(d, (390, 560), "PARACHUTE OPEN  [LS: GLIDE]  SAFE LANDING (5.6 m/s)", f_lg, (115, 250, 174, 255))
    draw_shadow_text(d, (28, 22), "FLYING DINO BAIL-OUT + AUTO-PARACHUTE + STRICT TAMING LOCK", f_lg, (255, 232, 120, 255))
    draw_shadow_text(d, (28, 676), "v4.5.0: Full chest/leg harness • Parallel shoulder risers • Hands on steering toggles • 0 fall damage", f_sm, (235, 245, 255, 255))
    im.convert("RGB").save(os.path.join(OUT_DIR, "04_dino_rider_and_parachute.png"))
    os.remove(raw_path)

# =========================================================================
# 5. 06_cod_crosshair_and_weapons.png (RIFLE HELD AT SHOULDER/HANDS — ZERO FLOATING!)
# =========================================================================
def render_cod_weapons():
    scene = reset_scene(samples=18)
    m_asph = make_mat("Road", (0.14, 0.145, 0.155, 1), rough=0.88)
    m_conc = make_mat("Sidewalk", (0.52, 0.51, 0.49, 1), rough=0.84)
    m_laser = make_mat("LaserRed", (1.0, 0.06, 0.06, 1), rough=0.1, emit=(1.0, 0.05, 0.05), emit_str=14.0)

    add_box("Road", (0, 10, -0.05), (30, 50, 0.10), m_asph)
    add_box("Wall", (0, 28, 5), (30, 1, 10), m_conc)

    # Pose soldier in authentic Call of Duty two-handed rifle ADS stance using DAMPED_TRACK bone aiming!
    _, arm, _ = import_glb("soldier.glb", loc=(-0.55, 0.0, 0.0), rot_z=3.14159, target_h=1.84, return_armature=True)
    rifle_loc = (-0.34, 0.38, 1.30)
    if arm:
        # Aim both upper arms & forearms cleanly onto the rifle grip & handguard (zero T-pose!)
        def aim_bone_at(bone_name, world_target):
            for pb in arm.pose.bones:
                if pb.name.lower() == bone_name.lower() or pb.name.lower().endswith(bone_name.lower()):
                    t_emp = bpy.data.objects.new(f"tgt_{bone_name}", None)
                    t_emp.location = Vector(world_target)
                    bpy.context.collection.objects.link(t_emp)
                    c = pb.constraints.new('DAMPED_TRACK')
                    c.target = t_emp
                    c.track_axis = 'TRACK_Y'
                    break
        aim_bone_at("RightArm",     (-0.24, 0.22, 1.24))
        aim_bone_at("RightForeArm", (-0.34, 0.32, 1.38))
        aim_bone_at("LeftArm",      (-0.56, 0.28, 1.24))
        aim_bone_at("LeftForeArm",  (-0.36, 0.58, 1.41))
        bpy.context.view_layer.update()
        r_hand = get_bone_world_pos(arm, "RightHand")
        rifle_loc = (r_hand.x - 0.01, r_hand.y + 0.10, r_hand.z - 0.14)

    import_glb("gun_assault_rifle.glb", loc=rifle_loc, rot_z=3.14159, target_h=0.28)
    import_glb("car_police.glb", loc=(0.0, 18.0, 0.0), rot_z=1.3, target_h=1.55)

    # Red laser beam starts right at the rifle barrel muzzle and converges dead-center onto target!
    p0 = Vector((rifle_loc[0], rifle_loc[1] + 0.38, rifle_loc[2] + 0.19))
    p1 = Vector((0.0, 17.5, 1.05))
    add_beam("LaserBeam", p0, p1, 0.011, m_laser)

    set_camera(scene, loc=(0.45, -2.5, 1.62), target=(0.0, 17.5, 1.05), lens=36.0)
    raw_path = os.path.join(OUT_DIR, "_raw_cod.png")
    scene.render.filepath = raw_path
    bpy.ops.render.render(write_still=True)

    im = Image.open(raw_path).convert("RGBA")
    d = ImageDraw.Draw(im)
    cx, cy = 640, 360
    d.rectangle([cx - 5, cy - 5, cx + 5, cy + 5], fill=(0, 0, 0, 180))
    d.rectangle([cx - 3, cy - 3, cx + 3, cy + 3], fill=(255, 255, 255, 255))
    f_lg = ImageFont.truetype(FONT_PATH, 24)
    f_sm = ImageFont.truetype(FONT_PATH, 16)
    draw_shadow_text(d, (1080, 22), "30 / 180", f_lg, (255, 255, 255, 255))
    draw_shadow_text(d, (28, 22), "CALL OF DUTY ADS — SHOULDERED RIFLE + ALIGNED LASER + CROSSHAIR", f_lg, (255, 224, 108, 255))
    draw_shadow_text(d, (28, 676), "v4.5.0: Two-handed shouldered rifle grip • Red laser converges on center crosshair • Broadband CoD gunfire WAVs", f_sm, (235, 245, 255, 255))
    im.convert("RGB").save(os.path.join(OUT_DIR, "06_cod_crosshair_and_weapons.png"))
    os.remove(raw_path)

if __name__ == "__main__":
    import sys
    if "--only-04" in sys.argv:
        render_rider_and_parachute()
        print("Re-rendered 04_dino_rider_and_parachute.png!")
    else:
        render_street_and_pause()
        render_arena_battle()
        render_rider_and_parachute()
        render_cod_weapons()
        print("Re-rendered grounded v4.5.0 previews (01, 02, 04, 05, 06)!")
