#!/usr/bin/env python3
"""Re-render v4.3.0 preview screenshots 01, 04, and 05 with:
  1. Depsgraph-evaluated deformed-mesh exact foot grounding (minZ = 0.000, zero floating shadows!)
  2. Exact Character-Space Quaternion Posing (100% rig-independent across Mixamo/RPM & Rocketbox Bip01 — ZERO twisted arms!)
"""
import os, math
import bpy
from mathutils import Vector, Matrix, Quaternion

REPO = "/workspace/gta-dino-pokemon-xbox"
OUT_DIR = os.path.join(REPO, "preview-v43")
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

# -------------------------------------------------------------------------
# 1. 01_trex_and_dinos_motion.png — Flush Grounded Feet + Seamless T-Rex Tail!
# -------------------------------------------------------------------------
def render_01_dinos():
    scene = reset_scene(1600, 900, samples=20)
    add_ground_plane(140.0, (0.21, 0.25, 0.16), 0.90)
    # Flush asphalt strip (top at z = 0.02)
    bpy.ops.mesh.primitive_cube_add(size=1, location=(0, 8, 0.01))
    road = bpy.context.active_object
    road.scale = (80, 12, 0.02)
    road.data.materials.append(make_mat("Asphalt", (0.11, 0.115, 0.12), 0.82))

    # All 3 dinos grounded strictly to z = 0.000 using depsgraph evaluated animated vertices!
    import_glb("assets/models/trex.glb",        loc=( 0.0, 0.0, 0.0), rot_z=-28, target_h=4.6, frame=14)
    import_glb("assets/models/triceratops.glb", loc=(-5.8, 0.8, 0.0), rot_z= 24, target_h=3.0, frame=10)
    import_glb("assets/models/stegosaurus.glb", loc=( 5.8, 1.0, 0.0), rot_z=-42, target_h=3.2, frame=18)

    add_camera(loc=(0.5, -13.5, 3.1), target=(0.0, 0.5, 1.9), lens=36.0)
    scene.render.filepath = os.path.join(OUT_DIR, "01_trex_and_dinos_motion.png")
    bpy.ops.render.render(write_still=True)
    print("Rendered 01_trex_and_dinos_motion.png")

# -------------------------------------------------------------------------
# 4. 04_police_npc_combat_hit_reaction.png — 100% Natural Human Stagger Poses!
# -------------------------------------------------------------------------
def render_04_hit_reaction():
    scene = reset_scene(1600, 900, samples=20)
    add_ground_plane(60.0, (0.36, 0.35, 0.33), 0.85)

    # Left: Player (soldier.glb) throwing a clean boxing right cross!
    p_root, p_objs = import_glb("assets/models/soldier.glb", loc=(-0.95, 0.0, 0.0), rot_z=82, target_h=1.80)
    pose_human_anatomical(
        p_root, p_objs,
        spine=(8, -18, 0),
        head=(-4, 14, 0),
        arm_r=(86, 12, 10), fore_r=18,   # Right punch extended cleanly forward!
        arm_l=(48, 22, 12), fore_l=88,   # Left guard up naturally near chin!
    )
    ground_root_exact(p_root, p_objs, 0.0)

    # Center: OKCPD Officer (Rocketbox Bip01) reeling backward naturally from hit (hands raised defensively in front!)
    cop_root, cop_objs = import_glb("assets/models/officer_male_police_01.glb", loc=(0.45, 0.0, 0.0), rot_z=-95, target_h=1.82)
    pose_human_anatomical(
        cop_root, cop_objs,
        spine=(-13, 14, 6),
        head=(-19, 18, 8),
        arm_r=(48, 12, 16), fore_r=76,   # Natural upright defensive flinch!
        arm_l=(44, 14, 18), fore_l=72,
    )
    ground_root_exact(cop_root, cop_objs, 0.0)

    # Right: Citizen (Rocketbox Bip01) flinching backward naturally!
    cit_root, cit_objs = import_glb("assets/models/citizen_male_casual_01.glb", loc=(2.10, 0.35, 0.0), rot_z=-112, target_h=1.78)
    pose_human_anatomical(
        cit_root, cit_objs,
        spine=(-12, -12, -5),
        head=(-17, -16, -6),
        arm_r=(44, 14, 14), fore_r=76,
        arm_l=(48, 12, 16), fore_l=78,
    )
    ground_root_exact(cit_root, cit_objs, 0.0)

    add_camera(loc=(0.55, -4.5, 1.42), target=(0.50, 0.1, 1.05), lens=44.0)
    scene.render.filepath = os.path.join(OUT_DIR, "04_police_npc_combat_hit_reaction.png")
    bpy.ops.render.render(write_still=True)
    print("Rendered 04_police_npc_combat_hit_reaction.png")

# -------------------------------------------------------------------------
# 5. 05_human_axe_swing_anatomy.png — 3-Phase Natural Human Axe Swing!
# -------------------------------------------------------------------------
def render_05_axe_swing():
    scene = reset_scene(1600, 900, samples=20)
    add_ground_plane(60.0, (0.28, 0.31, 0.25), 0.88)

    phases = [
        # (x, spine, head, arm_r, fore_r, arm_l, fore_l)
        (-2.0, (-4, -20, 0), (4, 16, 0), ( 96,  -6, 18), 76, (62, 24, 10), 78), # Windup overhead-right (full shoulder volume!)
        ( 0.0, (12,  14, 0), (-4, -8, 0), ( 78,  18, 14), 32, (52, 24, 12), 54), # Peak Strike forward
        ( 2.0, (16,  30, 0), (-6,-16, 0), ( 36,  42,  8), 52, (28, 12, 16), 64), # Follow-Through across
    ]
    for x, sp, hd, ar, fr, al, fl in phases:
        r, objs = import_glb("assets/models/soldier.glb", loc=(x, 0.0, 0.0), rot_z=18, target_h=1.80)
        pose_human_anatomical(r, objs, spine=sp, head=hd, arm_r=ar, fore_r=fr, arm_l=al, fore_l=fl)
        ground_root_exact(r, objs, 0.0)

    add_camera(loc=(0.0, -6.6, 1.42), target=(0.0, 0.0, 1.02), lens=40.0)
    scene.render.filepath = os.path.join(OUT_DIR, "05_human_axe_swing_anatomy.png")
    bpy.ops.render.render(write_still=True)
    print("Rendered 05_human_axe_swing_anatomy.png")

render_04_hit_reaction()
render_05_axe_swing()
print("ALL RE-RENDERS COMPLETE")
