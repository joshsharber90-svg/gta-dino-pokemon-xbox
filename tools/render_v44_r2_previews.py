#!/usr/bin/env python3
"""Render Round-2 verification previews for OKC signs (front & back CW winding/UVs) and Animal Control (rigged officers + multi-part helicopter)."""
import math, os, bpy, bmesh
from mathutils import Vector, Euler

REPO = "/workspace/gta-dino-pokemon-xbox"
OUT_DIR = os.path.join(REPO, "preview-v44")
os.makedirs(OUT_DIR, exist_ok=True)

def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE_NEXT" if "BLENDER_EEVEE_NEXT" in [e.identifier for e in bpy.types.RenderSettings.bl_rna.properties['engine'].enum_items] else "BLENDER_EEVEE"
    scene.render.resolution_x = 1280
    scene.render.resolution_y = 720
    scene.render.image_settings.file_format = "PNG"
    world = bpy.data.worlds.new("Sky")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs[0].default_value = (0.48, 0.70, 0.96, 1.0)
        bg.inputs[1].default_value = 1.15
    sun_data = bpy.data.lights.new("Sun", type="SUN")
    sun_data.energy = 3.2
    sun = bpy.data.objects.new("Sun", sun_data)
    sun.rotation_euler = (math.radians(48), math.radians(-18), math.radians(32))
    scene.collection.objects.link(sun)
    return scene

def make_mat(name, color, metallic=0.0, rough=0.5, emit=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = m.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (*color[:3], 1.0)
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = rough
    if emit > 0.0 and "Emission Color" in bsdf.inputs:
        bsdf.inputs["Emission Color"].default_value = (*color[:3], 1.0)
        bsdf.inputs["Emission Strength"].default_value = emit
    return m

def add_box(name, loc, scale, mat, rot=(0,0,0)):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=loc, rotation=rot)
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = scale
    obj.data.materials.append(mat)
    return obj

def dx_to_bl(x, y, z):
    # DirectX (X right, Y up, Z forward) -> Blender (X right, Y forward, Z up)
    return (x, z, y)

# ============================================================
# PREVIEW 04: OKC Signs Front (side=0) & Back (side=1) exact city_world.cpp vertex/UV math
# ============================================================
def render_signs():
    scene = reset_scene()
    asphalt = make_mat("Asphalt", (0.14, 0.14, 0.15), rough=0.85)
    stripe  = make_mat("Stripe", (0.95, 0.80, 0.15), rough=0.5)
    pole    = make_mat("Pole", (0.58, 0.60, 0.62), metallic=0.8, rough=0.35)
    grass   = make_mat("Grass", (0.22, 0.38, 0.16), rough=0.9)

    add_box("Road", dx_to_bl(0, -0.05, 0), (18, 80, 0.1), asphalt)
    add_box("Ground", dx_to_bl(0, -0.12, 0), (120, 120, 0.1), grass)
    add_box("CenterLine", dx_to_bl(0, 0.01, 0), (0.25, 80, 0.02), stripe)

    # Load okc_signs.png with back-face culling enabled (matching D3D11_CULL_BACK!)
    sign_mat = bpy.data.materials.new("OkcSign")
    sign_mat.use_nodes = True
    sign_mat.use_backface_culling = True
    nt = sign_mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(os.path.join(REPO, "assets/textures/okc_signs.png"))
    nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.35

    def add_sign_mesh(name, cx, sy, cz, yaw, u0, v0, u1, v1, hw, hh, nz_abs):
        # EXACT city_world.cpp Blocker 2 formula:
        # local[0..3] = { (+hw*sgn, hh, nz), (-hw*sgn, hh, nz), (-hw*sgn, -hh, nz), (+hw*sgn, -hh, nz) }
        # D3D11 CW (0,1,2) in LH -> Blender CCW (0,2,1) in RH when converting (x,y,z)->(x,z,y)
        c, sn = math.cos(yaw), math.sin(yaw)
        mesh = bpy.data.meshes.new(name)
        verts, faces, uvs_per_loop = [], [], []
        for side in (0, 1):
            nz = nz_abs if side == 0 else -nz_abs
            sgn = 1.0 if side == 0 else -1.0
            local = [
                ( hw * sgn,  hh, nz),
                (-hw * sgn,  hh, nz),
                (-hw * sgn, -hh, nz),
                ( hw * sgn, -hh, nz),
            ]
            uv4 = [(u0, 1.0 - v0), (u1, 1.0 - v0), (u1, 1.0 - v1), (u0, 1.0 - v1)]
            base = len(verts)
            for lx, ly, lz in local:
                wx = cx + lx * c - lz * sn
                wy = sy + ly
                wz = cz + lx * sn + lz * c
                verts.append(dx_to_bl(wx, wy, wz))
            # Outward normal check: side=0 faces +Z (Blender +Y); verify loop winding produces outward normal
            v0b, v1b, v2b = Vector(verts[base]), Vector(verts[base+1]), Vector(verts[base+2])
            n_tri = (v1b - v0b).cross(v2b - v0b)
            expected = Vector(dx_to_bl(-sn * sgn, 0.0, c * sgn))
            if n_tri.dot(expected) > 0:
                faces.append((base, base+1, base+2, base+3))
                uvs_per_loop.extend(uv4)
            else:
                faces.append((base, base+3, base+2, base+1))
                uvs_per_loop.extend([uv4[0], uv4[3], uv4[2], uv4[1]])
        mesh.from_pydata(verts, [], faces)
        uv_layer = mesh.uv_layers.new(name="UVMap")
        for i, uv in enumerate(uvs_per_loop):
            uv_layer.data[i].uv = uv
        obj = bpy.data.objects.new(name, mesh)
        obj.data.materials.append(sign_mat)
        scene.collection.objects.link(obj)

    # Overhead gantry spanning road with I-40 shield (left) + SE 83rd St blade (right) — showing side=0 facing camera
    add_box("GantryL", dx_to_bl(-8.5, 3.8, 0.0), (0.4, 0.4, 7.6), pole)
    add_box("GantryR", dx_to_bl( 8.5, 3.8, 0.0), (0.4, 0.4, 7.6), pole)
    add_box("GantryBeam", dx_to_bl(0.0, 6.8, 0.0), (17.5, 0.45, 0.55), pole)
    add_sign_mesh("I40_Front", -3.8, 6.8, 0.0, 0.0, 0.23926, 0.01953, 0.44434, 0.29297, 1.35, 1.35, 0.28)
    add_sign_mesh("SE83_Front", 2.8, 6.8, 0.0, 0.0, 0.01953, 0.33854, 0.48828, 0.43620, 3.4, 0.72, 0.28)

    # Roadside signposts: LEFT shows side=0 (yaw=0 -> +Z toward camera), RIGHT shows side=1 (yaw=pi -> -Z toward camera)
    add_box("PostL", dx_to_bl(-5.8, 1.9, 5.5), (0.14, 0.14, 3.8), pole)
    add_sign_mesh("I35_Side0", -5.8, 3.5, 5.5, 0.0, 0.01953, 0.01953, 0.22461, 0.29297, 1.15, 1.15, 0.08)

    add_box("PostR", dx_to_bl(5.8, 1.9, 5.5), (0.14, 0.14, 3.8), pole)
    add_sign_mesh("Rob_Side1", 5.8, 3.5, 5.5, math.pi, 0.01953, 0.55208, 0.48828, 0.64974, 2.25, 0.42, 0.08)

    cam_data = bpy.data.cameras.new("Cam")
    cam_data.lens = 34
    cam = bpy.data.objects.new("Cam", cam_data)
    cam.location = dx_to_bl(0.0, 3.6, 15.5)
    direction = Vector(dx_to_bl(0.0, 4.9, 0.0)) - cam.location
    cam.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(cam)
    scene.camera = cam
    scene.render.filepath = os.path.join(OUT_DIR, "04_okc_1to1_streetview_signs_i235.png")
    bpy.ops.render.render(write_still=True)

# ============================================================
# PREVIEW 05: Animal Control Rigged Officers + Multi-Part Helicopter + Steel Cage
# ============================================================
def render_animal_control():
    scene = reset_scene()
    asphalt = make_mat("Asphalt", (0.16, 0.16, 0.17), rough=0.85)
    metal   = make_mat("Metal", (0.28, 0.31, 0.35), metallic=0.85, rough=0.36)
    dark    = make_mat("Dark", (0.08, 0.09, 0.11), metallic=0.65, rough=0.42)
    hbody   = make_mat("HeliBody", (0.11, 0.16, 0.24), metallic=0.55, rough=0.32)
    htrim   = make_mat("HeliTrim", (0.88, 0.72, 0.14), metallic=0.35, rough=0.38)
    glass   = make_mat("Glass", (0.06, 0.12, 0.18), metallic=0.90, rough=0.08)
    rednav  = make_mat("RedNav", (1.0, 0.15, 0.12), emit=4.0)
    grnnav  = make_mat("GrnNav", (0.12, 1.0, 0.28), emit=4.0)
    strobe  = make_mat("Strobe", (1.0, 0.98, 0.92), emit=5.0)

    add_box("Ground", dx_to_bl(0, -0.05, 0), (100, 100, 0.1), asphalt)

    # Containment steel cage on ground
    add_box("CageFloor", dx_to_bl(0, 0.11, 0), (6.4, 3.4, 0.22), metal)
    add_box("CageRoof",  dx_to_bl(0, 3.49, 0), (6.4, 3.4, 0.22), metal)
    for sx in (-3.1, 3.1):
        for sz in (-1.6, 1.6):
            add_box("Post", dx_to_bl(sx, 1.8, sz), (0.22, 0.22, 3.6), metal)
    for bar in range(-2, 3):
        add_box("BarF", dx_to_bl(bar * 1.1, 1.8,  1.62), (0.10, 0.10, 3.3), dark)
        add_box("BarB", dx_to_bl(bar * 1.1, 1.8, -1.62), (0.10, 0.10, 3.3), dark)
    add_box("CageStripe", dx_to_bl(0, 1.8, 0), (6.4, 3.46, 0.16), htrim)

    # Multi-part helicopter hovering at y=9.5m (exact proportions from city_world.cpp)
    hy = 9.2
    add_box("Cabin",     dx_to_bl(0, hy, 0),              (2.10, 4.40, 1.55), hbody)
    add_box("Nose",      dx_to_bl(0, hy - 0.16, 2.65),    (1.78, 1.45, 1.12), hbody)
    add_box("Turbine",   dx_to_bl(0, hy + 0.96, -0.25),   (1.25, 2.60, 0.62), dark)
    add_box("Stripe",    dx_to_bl(0, hy - 0.15, -0.05),   (2.16, 4.20, 0.22), htrim)
    add_box("Canopy",    dx_to_bl(0, hy + 0.22, 2.15),    (1.86, 1.65, 0.88), glass)
    add_box("TailBoom",  dx_to_bl(0, hy + 0.28, -4.40),   (0.48, 4.80, 0.56), hbody)
    add_box("HStab",     dx_to_bl(0, hy + 0.30, -5.60),   (1.90, 0.55, 0.10), htrim)
    add_box("VFin",      dx_to_bl(0, hy + 0.92, -6.55),   (0.14, 0.95, 1.75), hbody)
    add_box("TailR1",    dx_to_bl(0.24, hy + 1.10, -6.65),(0.08, 0.16, 1.65), dark)
    add_box("TailR2",    dx_to_bl(0.24, hy + 1.10, -6.65),(0.08, 1.65, 0.16), dark)
    for sx in (-1.18, 1.18):
        add_box("Skid", dx_to_bl(sx, hy - 1.35, 0.25), (0.12, 4.60, 0.12), dark)
        for sz in (-1.15, 1.35):
            add_box("Strut", dx_to_bl(sx * 0.88, hy - 1.00, sz), (0.10, 0.10, 0.72), dark)
    add_box("Mast",  dx_to_bl(0, hy + 1.48, -0.10), (0.26, 0.26, 0.75), metal)
    add_box("MainR1",dx_to_bl(0, hy + 1.84, -0.10), (10.6, 0.34, 0.06), dark, rot=(0, 0, 0.4))
    add_box("MainR2",dx_to_bl(0, hy + 1.84, -0.10), (0.34, 10.6, 0.06), dark, rot=(0, 0, 0.4))
    add_box("NavL",  dx_to_bl(-1.12, hy - 0.05, 1.60), (0.16, 0.16, 0.16), rednav)
    add_box("NavR",  dx_to_bl( 1.12, hy - 0.05, 1.60), (0.16, 0.16, 0.16), grnnav)
    add_box("NavT",  dx_to_bl( 0.00, hy + 1.86, -6.55),(0.18, 0.18, 0.18), strobe)
    # Steel sling cable from belly winch to cage roof
    add_box("Cable", dx_to_bl(0, (hy - 1.25 + 3.55) * 0.5, 0), (0.10, 0.10, (hy - 1.25) - 3.55), dark)

    # Import rigged officer_male_police_01.glb (3 standing aiming + 1 downed)
    officer_glb = os.path.join(REPO, "assets/models/officer_male_police_01.glb")
    positions = [(-5.8, 3.8, False), (5.5, 4.2, False), (-4.5, -4.5, False), (4.8, -2.5, True)]
    for idx, (ox, oz, downed) in enumerate(positions):
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=officer_glb)
        added = [o for o in bpy.data.objects if o not in before]
        roots = [o for o in added if o.parent is None]
        yaw = math.atan2(-ox, -oz)
        for r in roots:
            r.location = dx_to_bl(ox, 0.24 if downed else 0.0, oz)
            if downed:
                r.rotation_euler = (math.radians(88), 0.0, yaw + 0.6)
            else:
                r.rotation_euler = (0.0, 0.0, yaw)

    cam_data = bpy.data.cameras.new("Cam")
    cam_data.lens = 30
    cam = bpy.data.objects.new("Cam", cam_data)
    cam.location = dx_to_bl(13.5, 6.2, 16.0)
    direction = Vector(dx_to_bl(0.0, 4.8, -0.5)) - cam.location
    cam.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(cam)
    scene.camera = cam
    scene.render.filepath = os.path.join(OUT_DIR, "05_pokemon_battle_and_animal_control.png")
    bpy.ops.render.render(write_still=True)

render_signs()
render_animal_control()
print("Rendered 04 & 05 previews successfully!")
