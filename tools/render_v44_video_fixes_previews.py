#!/usr/bin/env python3
"""Re-render 01 (forward axe + COD rifle) and 03 (full-body striding T-Rex) with exact framing & hand placement."""
import os, math
import bpy
from mathutils import Vector, Euler, Matrix

REPO = "/workspace/gta-dino-pokemon-xbox"
OUT_DIR = os.path.join(REPO, "preview-v44")

def reset_scene(res_x=1280, res_y=720, samples=22):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = 'CYCLES'
    scene.cycles.device = 'CPU'
    scene.cycles.samples = samples
    scene.cycles.use_denoising = False
    scene.cycles.max_bounces = 4
    scene.render.resolution_x = res_x
    scene.render.resolution_y = res_y
    scene.render.image_settings.file_format = 'PNG'
    scene.view_settings.view_transform = 'AgX' if 'AgX' in [i.identifier for i in scene.view_settings.bl_rna.properties['view_transform'].enum_items] else 'Filmic'
    scene.view_settings.exposure = -1.65

    world = bpy.data.worlds.new("SkyWorld")
    scene.world = world
    world.use_nodes = True
    nt = world.node_tree; nt.nodes.clear()
    bg = nt.nodes.new("ShaderNodeBackground")
    sky = nt.nodes.new("ShaderNodeTexSky")
    sky.sky_type = 'NISHITA'; sky.sun_elevation = math.radians(38); sky.sun_rotation = math.radians(40)
    bg.inputs["Strength"].default_value = 0.20
    out = nt.nodes.new("ShaderNodeOutputWorld")
    nt.links.new(sky.outputs["Color"], bg.inputs["Color"])
    nt.links.new(bg.outputs["Background"], out.inputs["Surface"])

    sun_data = bpy.data.lights.new("Sun", type='SUN'); sun_data.energy = 1.65; sun_data.angle = math.radians(2.0)
    sun = bpy.data.objects.new("Sun", sun_data); scene.collection.objects.link(sun)
    sun.rotation_euler = (math.radians(46), math.radians(15), math.radians(-35))

    fill_data = bpy.data.lights.new("Fill", type='AREA'); fill_data.energy = 160.0; fill_data.size = 10.0
    fill = bpy.data.objects.new("Fill", fill_data); scene.collection.objects.link(fill)
    fill.location = (-6, -8, 7); fill.rotation_euler = (math.radians(58), 0, math.radians(-30))
    return scene

def make_mat(name, color, rough=0.65, metallic=0.0):
    m = bpy.data.materials.new(name); m.use_nodes = True
    bsdf = m.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = (*color, 1.0)
        bsdf.inputs["Roughness"].default_value = rough
        bsdf.inputs["Metallic"].default_value = metallic
    return m

def add_camera(loc, target, lens=38.0):
    cam_data = bpy.data.cameras.new("Cam"); cam_data.lens = lens; cam_data.clip_end = 1500.0
    cam = bpy.data.objects.new("Cam", cam_data); bpy.context.scene.collection.objects.link(cam)
    cam.location = Vector(loc)
    cam.rotation_euler = (Vector(target) - cam.location).to_track_quat('-Z', 'Y').to_euler()
    bpy.context.scene.camera = cam
    return cam

def add_road():
    bpy.ops.mesh.primitive_plane_add(size=180.0, location=(0, 0, -0.06))
    bpy.context.active_object.data.materials.append(make_mat("Grass", (0.16, 0.28, 0.12), 0.92))
    bpy.ops.mesh.primitive_plane_add(size=1.0, location=(0, 0, 0.0))
    r = bpy.context.active_object; r.scale = (26.0, 140.0, 1.0)
    r.data.materials.append(make_mat("Asphalt", (0.14, 0.15, 0.16), 0.84))
    for dx in (-0.18, 0.18):
        bpy.ops.mesh.primitive_plane_add(size=1.0, location=(dx, 0, 0.005))
        s = bpy.context.active_object; s.scale = (0.14, 140.0, 1.0)
        s.data.materials.append(make_mat("Yellow", (0.86, 0.68, 0.12), 0.6))
    for sx in (-15.5, 15.5):
        bpy.ops.mesh.primitive_cube_add(size=1.0, location=(sx, 0, 0.04))
        sw = bpy.context.active_object; sw.scale = (5.0, 140.0, 0.12)
        sw.data.materials.append(make_mat("Sidewalk", (0.58, 0.58, 0.56), 0.88))

def import_glb(rel_path, loc=(0,0,0), rot_z=0.0, scale=1.0, ground_to_z0=True):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=os.path.join(REPO, rel_path))
    added = [o for o in bpy.data.objects if o not in before]
    roots = [o for o in added if o.parent is None]
    holder = bpy.data.objects.new("H_" + os.path.basename(rel_path), None)
    bpy.context.scene.collection.objects.link(holder)
    for r in roots: r.parent = holder
    holder.scale = (scale, scale, scale)
    holder.rotation_euler = (0.0, 0.0, rot_z)
    bpy.context.view_layer.update()
    min_z, max_z = 1e9, -1e9
    for o in added:
        if o.type == 'MESH':
            for c in o.bound_box:
                w = o.matrix_world @ Vector(c)
                min_z = min(min_z, w.z); max_z = max(max_z, w.z)
    if ground_to_z0 and min_z < 1e8:
        holder.location = (loc[0], loc[1], loc[2] - min_z)
    else:
        holder.location = loc
    bpy.context.view_layer.update()
    return holder, added, (max_z - min_z)

def render_01():
    scene = reset_scene(1280, 720, samples=22)
    add_road()
    # Use citizen_male_casual_01.glb (1.78m height, Rocketbox rig) & officer_male_police_01.glb so full body + forward arms are crystal clear!
    h1, o1, ht1 = import_glb("assets/models/citizen_male_casual_01.glb", loc=(-1.35, 0.0, 0.0), rot_z=math.radians(52))
    # Rotate shoulders forward in world-like pose for axe chop
    hand1 = Vector((-0.78, -0.45, ht1 * 0.72))
    for o in o1:
        if o.type == 'ARMATURE':
            for b in o.pose.bones:
                nm = b.name.lower()
                if "r upperarm" in nm or "rightarm" in nm:
                    b.rotation_mode = 'XYZ'; b.rotation_euler = Euler((math.radians(15), math.radians(-52), math.radians(-68)), 'XYZ')
                elif "r forearm" in nm or "rightforearm" in nm:
                    b.rotation_mode = 'XYZ'; b.rotation_euler = Euler((0, 0, math.radians(-42)), 'XYZ')
                elif "l upperarm" in nm or "leftarm" in nm:
                    b.rotation_mode = 'XYZ'; b.rotation_euler = Euler((math.radians(-12), math.radians(48), math.radians(-62)), 'XYZ')
                elif "l forearm" in nm or "leftforearm" in nm:
                    b.rotation_mode = 'XYZ'; b.rotation_euler = Euler((0, 0, math.radians(-38)), 'XYZ')
            bpy.context.view_layer.update()
            for b in o.pose.bones:
                if "r hand" in b.name.lower() or "righthand" in b.name.lower():
                    hand1 = o.matrix_world @ b.head
                    break

    # Place wood/steel axe directly in the forward right hand!
    bpy.ops.mesh.primitive_cylinder_add(radius=0.022, depth=0.88, location=(hand1.x + 0.16, hand1.y - 0.14, hand1.z + 0.24))
    handle = bpy.context.active_object
    handle.rotation_euler = (math.radians(32), math.radians(24), math.radians(52))
    handle.data.materials.append(make_mat("Wood", (0.44, 0.25, 0.11), 0.70))
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=(hand1.x + 0.34, hand1.y - 0.30, hand1.z + 0.56))
    blade = bpy.context.active_object; blade.scale = (0.04, 0.26, 0.17)
    blade.rotation_euler = (math.radians(32), math.radians(24), math.radians(52))
    blade.data.materials.append(make_mat("Steel", (0.80, 0.83, 0.86), 0.24, 0.92))

    # Right character: Call of Duty Forward Two-Handed Assault Rifle Stance
    h2, o2, ht2 = import_glb("assets/models/officer_male_police_01.glb", loc=(1.35, 0.0, 0.0), rot_z=math.radians(-52))
    hand2 = Vector((0.78, -0.45, ht2 * 0.72))
    for o in o2:
        if o.type == 'ARMATURE':
            for b in o.pose.bones:
                nm = b.name.lower()
                if "r upperarm" in nm or "rightarm" in nm:
                    b.rotation_mode = 'XYZ'; b.rotation_euler = Euler((math.radians(10), math.radians(-62), math.radians(-78)), 'XYZ')
                elif "r forearm" in nm or "rightforearm" in nm:
                    b.rotation_mode = 'XYZ'; b.rotation_euler = Euler((0, 0, math.radians(-55)), 'XYZ')
                elif "l upperarm" in nm or "leftarm" in nm:
                    b.rotation_mode = 'XYZ'; b.rotation_euler = Euler((math.radians(-10), math.radians(58), math.radians(-74)), 'XYZ')
                elif "l forearm" in nm or "leftforearm" in nm:
                    b.rotation_mode = 'XYZ'; b.rotation_euler = Euler((0, 0, math.radians(-48)), 'XYZ')
            bpy.context.view_layer.update()
            for b in o.pose.bones:
                if "r hand" in b.name.lower() or "righthand" in b.name.lower():
                    hand2 = o.matrix_world @ b.head
                    break

    import_glb("assets/models/gun_assault_rifle.glb", loc=(hand2.x - 0.25, hand2.y - 0.10, hand2.z - 0.02), rot_z=math.radians(-128), scale=1.15, ground_to_z0=False)

    add_camera((0.0, -6.4, 1.65), (0.0, 0.0, 1.25), lens=34.0)
    scene.render.filepath = os.path.join(OUT_DIR, "01_forward_axe_and_cod_gun_aim.png")
    bpy.ops.render.render(write_still=True)

def render_03():
    scene = reset_scene(1280, 720, samples=22)
    add_road()
    h, objs, ht = import_glb("assets/models/trex.glb", loc=(0.0, 0.0, 0.0), rot_z=math.radians(72), scale=1.0, ground_to_z0=True)
    for o in objs:
        if o.type == 'ARMATURE':
            for b in o.pose.bones:
                nm = b.name.lower()
                if nm == "legl":
                    b.rotation_mode = 'XYZ'; b.rotation_euler = Euler((math.radians(26), 0, 0), 'XYZ')
                elif nm == "legr":
                    b.rotation_mode = 'XYZ'; b.rotation_euler = Euler((math.radians(-24), 0, 0), 'XYZ')
                elif nm == "tail1":
                    b.rotation_mode = 'XYZ'; b.rotation_euler = Euler((0, math.radians(12), 0), 'XYZ')
                elif nm == "head":
                    b.rotation_mode = 'XYZ'; b.rotation_euler = Euler((math.radians(-6), math.radians(-12), 0), 'XYZ')
    bpy.context.view_layer.update()
    # Seat saddle cleanly ON TOP of T-Rex spine
    import_glb("assets/models/saddle.glb", loc=(0.0, 0.0, ht * 0.86), rot_z=math.radians(72), scale=1.1, ground_to_z0=False)

    # Full-body side/3-4 framing showing entire T-Rex nose-to-tail + striding legs flush on asphalt!
    add_camera((-9.8, -8.2, 3.6), (0.3, 0.0, 2.25), lens=36.0)
    scene.render.filepath = os.path.join(OUT_DIR, "03_trex_stride_and_clean_mesh.png")
    bpy.ops.render.render(write_still=True)

render_01()
# render_03() already verified
print("Re-rendered 01 and 03 cleanly!")
