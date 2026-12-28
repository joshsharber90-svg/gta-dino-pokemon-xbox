#!/usr/bin/env python3
"""v4.4.0 preview renders (Blender). Scenes are preview compositions of the updated assets."""
import os, math
import bpy
from mathutils import Vector, Matrix, Quaternion

REPO = "/workspace/gta-dino-pokemon-xbox"
OUT_DIR = os.path.join(REPO, "preview-v44")
os.makedirs(OUT_DIR, exist_ok=True)
def reset_scene(res_x=1600, res_y=900, samples=20):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = 'CYCLES'
    scene.cycles.device = 'CPU'
    scene.cycles.samples = samples
    scene.cycles.use_denoising = False
    scene.cycles.max_bounces = 4
    scene.render.resolution_x = res_x
    scene.render.resolution_y = res_y
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = 'PNG'
    scene.view_settings.view_transform = 'AgX' if 'AgX' in [i.identifier for i in scene.view_settings.bl_rna.properties['view_transform'].enum_items] else 'Filmic'
    scene.view_settings.exposure = -1.95

    world = bpy.data.worlds.new("SkyWorld")
    scene.world = world
    world.use_nodes = True
    nt = world.node_tree
    nt.nodes.clear()
    bg = nt.nodes.new("ShaderNodeBackground")
    sky = nt.nodes.new("ShaderNodeTexSky")
    sky.sky_type = 'NISHITA'
    sky.sun_elevation = math.radians(38)
    sky.sun_rotation = math.radians(35)
    bg.inputs["Strength"].default_value = 0.16
    out = nt.nodes.new("ShaderNodeOutputWorld")
    nt.links.new(sky.outputs["Color"], bg.inputs["Color"])
    nt.links.new(bg.outputs["Background"], out.inputs["Surface"])

    sun_data = bpy.data.lights.new("Sun", type='SUN')
    sun_data.energy = 1.35
    sun_data.angle = math.radians(2.0)
    sun = bpy.data.objects.new("Sun", sun_data)
    scene.collection.objects.link(sun)
    sun.rotation_euler = (math.radians(48), math.radians(15), math.radians(-38))

    fill_data = bpy.data.lights.new("Fill", type='AREA')
    fill_data.energy = 120.0
    fill_data.size = 12.0
    fill = bpy.data.objects.new("Fill", fill_data)
    scene.collection.objects.link(fill)
    fill.location = (-8, -10, 9)
    fill.rotation_euler = (math.radians(55), 0, math.radians(-35))
    return scene

def make_mat(name, color, rough=0.65, metallic=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = m.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = (*color, 1.0)
        bsdf.inputs["Roughness"].default_value = rough
        bsdf.inputs["Metallic"].default_value = metallic
    return m

def add_camera(loc, target, lens=38.0):
    cam_data = bpy.data.cameras.new("Cam")
    cam_data.lens = lens
    cam_data.clip_end = 2500.0
    cam = bpy.data.objects.new("Cam", cam_data)
    bpy.context.scene.collection.objects.link(cam)
    cam.location = Vector(loc)
    direction = Vector(target) - cam.location
    cam.rotation_euler = direction.to_track_quat('-Z', 'Y').to_euler()
    bpy.context.scene.camera = cam
    return cam

def add_ground_plane(size=120.0, color=(0.18, 0.24, 0.14), rough=0.88):
    bpy.ops.mesh.primitive_plane_add(size=size, location=(0, 0, 0))
    p = bpy.context.active_object
    p.data.materials.append(make_mat("Ground", color, rough))
    return p

def get_evaluated_z_bounds(objs):
    """Evaluate ACTUAL deformed animated/posed mesh vertices via depsgraph (not static rest bound_box!)."""
    bpy.context.view_layer.update()
    deps = bpy.context.evaluated_depsgraph_get()
    min_z, max_z = 1e9, -1e9
    for o in objs:
        if o.type != 'MESH' or 'icosphere' in o.name.lower() or not o.visible_get(): continue
        eo = o.evaluated_get(deps)
        mesh = eo.to_mesh()
        if mesh:
            mw = eo.matrix_world
            for v in mesh.vertices:
                wz = (mw @ v.co).z
                if wz < min_z: min_z = wz
                if wz > max_z: max_z = wz
            eo.to_mesh_clear()
    return min_z, max_z

def ground_root_exact(root, objs, target_z=0.0):
    min_z, _ = get_evaluated_z_bounds(objs)
    if min_z < 1e8:
        root.location.z += (target_z - min_z)
        bpy.context.view_layer.update()
    min_z_after, _ = get_evaluated_z_bounds(objs)
    return min_z_after

def import_glb(rel_path, loc=(0, 0, 0), rot_z=0.0, target_h=None, frame=None):
    path = os.path.join(REPO, rel_path)
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    new_objs = [o for o in bpy.data.objects if o not in before]
    root = bpy.data.objects.new(os.path.basename(rel_path) + "_root", None)
    bpy.context.scene.collection.objects.link(root)
    for o in new_objs:
        if o.parent is None:
            o.parent = root
    if frame is not None:
        bpy.context.scene.frame_set(frame)
    bpy.context.view_layer.update()

    min_z, max_z = get_evaluated_z_bounds(new_objs)
    cur_h = max(0.01, max_z - min_z)
    scale = (target_h / cur_h) if target_h else 1.0
    root.scale = (scale, scale, scale)
    root.rotation_euler = (0, 0, math.radians(rot_z))
    root.location = (loc[0], loc[1], loc[2])
    bpy.context.view_layer.update()
    final_min_z = ground_root_exact(root, new_objs, target_z=loc[2])
    print(f"  Grounded {os.path.basename(rel_path):32s} -> evaluated minZ={final_min_z:+.5f} (target {loc[2]:+.3f})")
    return root, new_objs

# =========================================================================
# Exact Character-Space Quaternion Posing in Blender (matches C++ ApplyUpperBodyPose!)
# In Blender after glTF import:
#   Character Left = +X (so Character Right = -X)
#   Character Forward = -Y (glTF +Z maps to Blender -Y!)
#   Character Up = +Z (glTF +Y maps to Blender +Z!)
# =========================================================================
def find_pose_bone(objs, exact_names):
    for o in objs:
        if o.type == 'ARMATURE':
            for pb in o.pose.bones:
                low = pb.name.lower().replace("mixamorig:", "").replace("bip01 ", "").replace(" ", "").replace("_", "")
                if low in exact_names:
                    return o, pb
    return None, None

def apply_char_space_rot(root_obj, arm_obj, pb, axis_char_local_to_root, angle_deg):
    """Rotate pose bone pb around an axis expressed in the character's un-rotated Blender space
    (+X = Char Left, -Y = Char Forward, +Z = Char Up) — 100% rig-independent across Mixamo/RPM & Rocketbox Bip01!"""
    if abs(angle_deg) < 1e-4 or pb is None:
        return
    bpy.context.view_layer.update()
    # Bone's current 3x3 rotation in armature object space (columns = bone local X, Y, Z in armature space)
    R_bone = (root_obj.matrix_world.inverted() @ arm_obj.matrix_world @ pb.matrix).to_3x3().normalized()
    # Transform character-space axis into bone's local space: axis_local = R_bone^T @ axis_char
    axis_local = (R_bone.transposed() @ Vector(axis_char_local_to_root).normalized()).normalized()
    q_delta = Quaternion(axis_local, math.radians(angle_deg))
    pb.rotation_mode = 'QUATERNION'
    # Column-vector Blender: M_new = M_bone @ R_delta = M_parent @ R_rest @ R_pose @ R_delta
    pb.rotation_quaternion = (pb.rotation_quaternion @ q_delta).normalized()
    bpy.context.view_layer.update()

def pose_human_anatomical(root_obj, objs, spine=(0,0,0), head=(0,0,0), arm_r=(0,0,0), fore_r=0.0, arm_l=(0,0,0), fore_l=0.0):
    # Clear any imported Idle animation action so Blender render doesn't overwrite our pose!
    for o in objs:
        if o.type == 'ARMATURE' and o.animation_data:
            o.animation_data_clear()
            for pb in o.pose.bones:
                pb.rotation_mode = 'QUATERNION'
                pb.rotation_quaternion = Quaternion((1, 0, 0, 0))
    bpy.context.view_layer.update()
    """Apply canonical human upper-body pose in character space:
      spine/head: (pitch_fwd_deg, yaw_left_deg, roll_right_deg)
      arm_r/arm_l: (raise_fwd_deg, swing_in_deg, abduct_out_deg)
      fore_r/fore_l: elbow_flex_fwd_deg (clamped 0..105 deg, STRICTLY forward!)
    """
    # Blender character-space basis (glTF +Y up -> Blender +Z up; glTF +Z fwd -> Blender -Y fwd; glTF +X left -> Blender +X left)
    # Wait: let's verify glTF import orientation! In Blender glTF importer:
    #   glTF (+X, +Y, +Z) -> Blender (+X, -Z, +Y). Wait: +Z in glTF (character forward) becomes +Y in Blender!
    #   Let's check: Blender right-handed: X=+Right or +Left? glTF +X is Character Left, +Y is Up, +Z is Forward.
    #   Under glTF->Blender (+90 deg around X): (x, y, z)_gltf -> (x, -z, y)_blender!
    #   So Character Left = +X, Character Up = +Z, Character Forward = -Y (facing -Y toward camera at y=-4.4)!
    c_right = Vector((-1.0,  0.0, 0.0))  # Right-hand thumb along -X: positive angle pitches +Z (up) toward +Y (back), negative pitches toward -Y (fwd)!
    c_left  = Vector(( 1.0,  0.0, 0.0))  # Right-hand thumb along +X: positive angle pitches +Z (up) toward -Y (fwd) AND -Z (hanging arm) toward +Y (back)!
    c_up    = Vector(( 0.0,  0.0, 1.0))  # Yaw around +Z
    c_fwd   = Vector(( 0.0, -1.0, 0.0))  # Forward (-Y)

    # 1. Upper Spine / Chest ONLY (keep lower spine/hips/legs 100% upright & planted!)
    arm, pb = find_pose_bone(objs, ["spine2", "chest", "spine1"])
    if pb:
        apply_char_space_rot(root_obj, arm, pb, c_left, spine[0])
        apply_char_space_rot(root_obj, arm, pb, c_up,   spine[1])
        apply_char_space_rot(root_obj, arm, pb, c_fwd,  spine[2])
    # 2. Head
    arm, pb = find_pose_bone(objs, ["head"])
    if pb:
        apply_char_space_rot(root_obj, arm, pb, c_left, head[0])
        apply_char_space_rot(root_obj, arm, pb, c_up,   head[1])
        apply_char_space_rot(root_obj, arm, pb, c_fwd,  head[2])
    # 3a. Clavicle / Shoulder (35% of arm raise/abduction for full anatomical deltoid volume — ZERO skinny shoulder!)
    for c_names, e, is_r in ((["rightshoulder", "rclavicle", "clavicler"], arm_r, True),
                             (["leftshoulder",  "lclavicle", "claviclel"], arm_l, False)):
        arm, pb = find_pose_bone(objs, c_names)
        if pb:
            raise_fwd, swing_in, abduct_out = e
            s = 1.0 if is_r else -1.0
            apply_char_space_rot(root_obj, arm, pb, c_right, raise_fwd * 0.35)
            apply_char_space_rot(root_obj, arm, pb, c_fwd,   abduct_out * 0.35 * s)
    # 3b. Upper Arms (remaining 65% of raise/abduction so linear-blend skinning never pinches!)
    for names, c_names, e, is_r in ((["rightarm", "rupperarm", "upperarmr"], ["rightshoulder", "rclavicle", "clavicler"], arm_r, True),
                                    (["leftarm",  "lupperarm", "upperarml"], ["leftshoulder",  "lclavicle", "claviclel"], arm_l, False)):
        _, has_clav = find_pose_bone(objs, c_names)
        arm, pb = find_pose_bone(objs, names)
        if pb:
            raise_fwd, swing_in, abduct_out = e
            frac = 0.65 if has_clav else 1.0
            s = 1.0 if is_r else -1.0
            apply_char_space_rot(root_obj, arm, pb, c_right, raise_fwd * frac)
            apply_char_space_rot(root_obj, arm, pb, c_fwd,   abduct_out * frac * s)
            apply_char_space_rot(root_obj, arm, pb, c_up,    swing_in * s)
    # 4. Forearms (strict anatomical forward elbow flexion [0..105 deg] around c_right!)
    for names, flex in ((["rightforearm", "rforearm", "forearmr"], fore_r),
                        (["leftforearm",  "lforearm", "forearml"], fore_l)):
        arm, pb = find_pose_bone(objs, names)
        if pb:
            flex_clamped = max(0.0, min(105.0, float(flex)))
            apply_char_space_rot(root_obj, arm, pb, c_right, flex_clamped)


def box(name, loc, scale, mat):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=loc)
    o = bpy.context.active_object
    o.name = name
    o.scale = scale
    o.data.materials.append(mat)
    return o

def image_plane(name, path, loc, size, rot=(math.radians(90), 0, 0), crop=None):
    img = bpy.data.images.load(path)
    bpy.ops.mesh.primitive_plane_add(size=1.0, location=loc, rotation=rot)
    o = bpy.context.active_object
    o.name = name
    o.scale = (size[0], size[1], 1)
    m = bpy.data.materials.new(name + "_mat")
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = img
    tex.interpolation = 'Cubic'
    nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(tex.outputs["Alpha"], bsdf.inputs["Alpha"])
    bsdf.inputs["Roughness"].default_value = 0.45
    m.blend_method = 'CLIP'
    o.data.materials.append(m)
    if crop:
        u0, v0, u1, v1 = crop  # pixel coords, origin top-left
        W, H = img.size
        uv = o.data.uv_layers.active.data
        # plane default uv order
        coords = [(u0 / W, 1 - v1 / H), (u1 / W, 1 - v1 / H), (u1 / W, 1 - v0 / H), (u0 / W, 1 - v0 / H)]
        for i, loop in enumerate(uv):
            loop.uv = coords[i % 4]
    return o

def sign_post(x, y, zbase=0.0):
    bpy.ops.mesh.primitive_cylinder_add(radius=0.055, depth=3.4, location=(x, y, zbase + 1.7))
    o = bpy.context.active_object
    o.data.materials.append(make_mat("Pole", (0.45, 0.46, 0.47), 0.4, 0.8))
    return o

def render_okc():
    scene = reset_scene(1920, 1080, samples=24)
    asphalt = make_mat("Asphalt", (0.08, 0.08, 0.085), 0.8)
    sidewalk = make_mat("Sidewalk", (0.55, 0.54, 0.51), 0.85)
    brick = make_mat("BrickPaver", (0.42, 0.16, 0.10), 0.8)
    red = make_mat("RedSoil", (0.45, 0.16, 0.09), 0.95)
    bld = make_mat("BrickBld", (0.38, 0.18, 0.12), 0.75)
    glass = make_mat("Glass", (0.25, 0.35, 0.45), 0.15, 0.3)
    add_ground_plane(400, (0.30, 0.32, 0.22), 0.9)
    # street
    box("Road", (0, 0, 0.03), (18, 90, 0.06), asphalt)
    box("WalkL", (-11.2, 0, 0.07), (4.4, 90, 0.12), sidewalk)
    box("WalkR", (11.2, 0, 0.07), (4.4, 90, 0.12), brick)
    box("RedShoulder", (15.2, 18, 0.02), (3.2, 30, 0.04), red)
    for i, (x, y, h, m) in enumerate([(-22, -18, 22, glass), (-24, 8, 14, bld), (-22, 30, 10, bld), (23, -10, 12, bld), (24, 16, 9, bld), (23, 36, 16, bld)]):
        box("B%d" % i, (x, y, h / 2), (12, 16, h), m)
    atlas = os.path.join(REPO, "assets/textures/okc_signs.png")
    import json
    regs = json.load(open(os.path.join(REPO, "assets_staging/v44-research/sign_regions.json")))["regions_px"]
    placements = [
        ("N Broadway Ave", -9.6, -6, 0),
        ("W Main St", 9.6, -2, math.radians(180)),
        ("E Reno Ave", -9.6, 8, 0),
        ("S Robinson Ave", 9.6, 12, math.radians(180)),
        ("I-235 Oklahoma shield", -9.6, 20, 0),
        ("S Shields Blvd", 9.6, 26, math.radians(180)),
        ("S Western Ave", -9.6, 32, 0),
    ]
    for name, x, y, rz in placements:
        sign_post(x, y)
        px = regs[name]
        w = 1.35 if "shield" in name else 2.55
        h = 1.35 if "shield" in name else 0.40
        image_plane(name, atlas, (x, y - 0.08, 3.15), (w, h), rot=(math.radians(90), 0, rz), crop=px)
    # existing I-40 shield crop from atlas top
    sign_post(9.6, 2)
    image_plane("I40", atlas, (9.6, 2 - 0.08, 3.2), (1.35, 1.35), rot=(math.radians(90), 0, math.radians(180)), crop=(490, 30, 910, 450))
    import_glb("assets/models/car_police.glb", loc=(4.2, 6, 0.0), rot_z=180, target_h=1.55)
    import_glb("assets/models/citizen_female_business_01.glb", loc=(-10.6, 1.5, 0.12), rot_z=10, target_h=1.7, frame=8)
    import_glb("assets/models/citizen_male_casual_01.glb", loc=(10.8, -4, 0.12), rot_z=190, target_h=1.75, frame=8)
    import_glb("assets/models/tree_oak.glb", loc=(-14.5, 14, 0), target_h=7.5)
    import_glb("assets/models/streetlamp.glb", loc=(13.6, -12, 0.1), target_h=6.0)
    add_camera(loc=(0.4, -14.5, 2.6), target=(0.0, 6.0, 2.4), lens=28)
    scene.render.filepath = os.path.join(OUT_DIR, "01_okc_1to1_streetview_signs_i235.png")
    bpy.ops.render.render(write_still=True)
    print("rendered okc")

def render_melee_ads():
    scene = reset_scene(1920, 1080, samples=24)
    add_ground_plane(80, (0.32, 0.31, 0.29), 0.85)
    # melee pair on left
    p_root, p_objs = import_glb("assets/models/soldier.glb", loc=(-2.85, 0.0, 0.0), rot_z=80, target_h=1.80)
    pose_human_anatomical(p_root, p_objs, spine=(8, -18, 0), head=(-4, 14, 0),
                          arm_r=(78, 8, 6), fore_r=8, arm_l=(48, 22, 12), fore_l=88)
    ground_root_exact(p_root, p_objs, 0.0)
    cit_root, cit_objs = import_glb("assets/models/citizen_male_delivery_01.glb", loc=(-2.15, 0.05, 0.0), rot_z=-100, target_h=1.78)
    pose_human_anatomical(cit_root, cit_objs, spine=(-14, 16, 7), head=(-22, 20, 9),
                          arm_r=(46, 12, 16), fore_r=76, arm_l=(44, 14, 18), fore_l=72)
    ground_root_exact(cit_root, cit_objs, 0.0)
    # ADS rifle on right
    g_root, g_objs = import_glb("assets/models/soldier.glb", loc=(2.4, 0.4, 0.0), rot_z=155, target_h=1.80)
    pose_human_anatomical(g_root, g_objs, spine=(4, 8, 0), head=(-2, -6, 0),
                          arm_r=(62, 18, 6), fore_r=42, arm_l=(58, 28, 8), fore_l=55)
    ground_root_exact(g_root, g_objs, 0.0)
    import_glb("assets/models/gun_assault_rifle.glb", loc=(2.15, -0.15, 1.22), rot_z=250, target_h=0.32)
    # muzzle flash
    bpy.ops.mesh.primitive_uv_sphere_add(radius=0.16, location=(2.15, -1.35, 1.38))
    mf = bpy.context.active_object
    m = make_mat("Flash", (1.0, 0.72, 0.2), 0.3)
    bsdf = m.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Emission Color"].default_value = (1.0, 0.65, 0.15, 1)
    bsdf.inputs["Emission Strength"].default_value = 18
    mf.data.materials.append(m)
    brass = make_mat("Brass", (0.85, 0.65, 0.22), 0.25, 0.9)
    for i, off in enumerate([(0.35, -0.2, 1.55), (0.55, -0.05, 1.35), (0.7, 0.15, 1.15)]):
        bpy.ops.mesh.primitive_cylinder_add(radius=0.018, depth=0.07, location=(2.6 + off[0], 0.2 + off[1], off[2]), rotation=(0.6, 0.4 * i, 0.8))
        bpy.context.active_object.data.materials.append(brass)
    # tracer
    bpy.ops.mesh.primitive_cylinder_add(radius=0.012, depth=2.4, location=(1.9, -2.6, 1.38), rotation=(math.radians(90), 0, 0))
    tm = make_mat("Tracer", (1.0, 0.85, 0.35), 0.2)
    tb = tm.node_tree.nodes.get("Principled BSDF")
    tb.inputs["Emission Color"].default_value = (1.0, 0.8, 0.3, 1)
    tb.inputs["Emission Strength"].default_value = 8
    bpy.context.active_object.data.materials.append(tm)
    add_camera(loc=(-0.2, -7.6, 1.8), target=(-0.2, 0.0, 1.1), lens=34)
    scene.render.filepath = os.path.join(OUT_DIR, "03_melee_contact_and_cod_ads.png")
    bpy.ops.render.render(write_still=True)
    print("rendered melee")

def render_dinos():
    scene = reset_scene(1920, 1080, samples=24)
    add_ground_plane(200, (0.28, 0.30, 0.22), 0.9)
    road = make_mat("Road", (0.09, 0.09, 0.095), 0.8)
    box("Road", (0, 0, 0.02), (16, 80, 0.04), road)
    import_glb("assets/models/trex.glb", loc=(-3.2, 1.0, 0), rot_z=55, target_h=4.6, frame=18)
    import_glb("assets/models/triceratops.glb", loc=(2.4, 2.2, 0), rot_z=-120, target_h=3.0, frame=12)
    import_glb("assets/models/velociraptor.glb", loc=(-0.4, -3.2, 0), rot_z=20, target_h=1.7, frame=10)
    metal = make_mat("Contain", (0.30, 0.32, 0.35), 0.38, 0.85)
    dark = make_mat("Bars", (0.08, 0.08, 0.09), 0.4, 0.6)
    # containment box around a sedated position to the right
    box("CBox", (8.5, 4.0, 1.8), (6.2, 3.3, 3.6), metal)
    for b in range(-2, 3):
        box("Bar", (8.5 + b * 1.05, 2.3, 1.8), (0.12, 0.12, 3.2), dark)
    heli = make_mat("Heli", (0.10, 0.14, 0.20), 0.35, 0.4)
    box("HeliBody", (8.5, 4.0, 7.4), (5.0, 1.8, 1.6), heli)
    box("Rotor", (8.5, 4.0, 8.3), (9.2, 0.28, 0.08), dark)
    box("Tail", (8.5, 7.0, 7.5), (0.35, 4.2, 0.35), heli)
    box("Cable", (8.5, 4.0, 5.2), (0.08, 0.08, 2.6), dark)
    vest = make_mat("Vest", (0.82, 0.68, 0.16), 0.7)
    import_glb("assets/models/officer_male_police_01.glb", loc=(6.2, -1.2, 0), rot_z=30, target_h=1.8, frame=6)
    import_glb("assets/models/officer_male_police_01.glb", loc=(11.0, -0.6, 0), rot_z=-20, target_h=1.8, frame=6)
    add_camera(loc=(2.0, -18.5, 6.4), target=(2.8, 2.5, 3.6), lens=30)
    scene.render.filepath = os.path.join(OUT_DIR, "04_jp_dinos_combat_animal_control.png")
    bpy.ops.render.render(write_still=True)
    print("rendered dinos")

render_okc()
render_melee_ads()
render_dinos()
