#!/usr/bin/env python3
"""v4.2.0 local checks: Rocketbox citizens, OKCPD officer texture, OKC sign UVs, packaging."""
import json, os, struct, sys
import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, "/workspace/v42-work")
from skin_sim import Model, acc

fails = []
def ok(name, cond, detail=""):
    print(("  [PASS] " if cond else "  [FAIL] ") + name + ((" (" + detail + ")") if detail else ""))
    if not cond:
        fails.append(name)

CITIZENS = [
    "citizen_male_casual_01.glb",
    "citizen_female_casual_01.glb",
    "citizen_female_business_01.glb",
    "citizen_male_construction_01.glb",
    "citizen_male_delivery_01.glb",
    "officer_male_police_01.glb",
]

def glb_json(path):
    b = open(path, "rb").read()
    n = struct.unpack("<I", b[12:16])[0]
    return json.loads(b[20:20+n]), b

print("=== v4.2.0 CITIZENS & OKC SIGNS ===")
max_bones = 96
hdr = open(os.path.join(ROOT, "src/d3d_types.h")).read()
import re
m = re.search(r"MAX_BONES\s*=\s*(\d+)", hdr)
if m:
    max_bones = int(m.group(1))
hlsl = open(os.path.join(ROOT, "assets/shaders/pbr.hlsl")).read()
mh = re.search(r"gBones\[(\d+)\]", hlsl)
ok("max_bones_cpp_hlsl_match", mh and int(mh.group(1)) == max_bones, f"cpp={max_bones} hlsl={mh.group(1) if mh else '?'}")

total = 0
for name in CITIZENS:
    path = os.path.join(ROOT, "assets/models", name)
    ok(name + "_exists", os.path.exists(path))
    if not os.path.exists(path):
        continue
    total += os.path.getsize(path)
    model = Model(path)
    nodes = len(model.nodes)
    joints = len(model.j["skins"][0]["joints"])
    ok(name + "_bones_within_MAX_BONES", nodes <= max_bones and joints <= max_bones, f"nodes={nodes} joints={joints} MAX_BONES={max_bones}")
    anims = sorted(a["name"] for a in model.j.get("animations", []))
    ok(name + "_clips_idle_walk_run", anims == ["idle", "run", "walk"], str(anims))
    maxj = 0
    bad = 0
    nv = 0
    for mesh in model.j["meshes"]:
        for p in mesh["primitives"]:
            J = acc(model.j, model.bin, p["attributes"]["JOINTS_0"])
            Wt = acc(model.j, model.bin, p["attributes"]["WEIGHTS_0"])
            maxj = max(maxj, int(J.max()))
            bad += int((np.abs(Wt.sum(1) - 1.0) > 0.02).sum())
            nv += len(Wt)
    ok(name + "_joint_indices_and_weights", maxj < max_bones and bad == 0, f"maxJoint={maxj} badWeights={bad}/{nv}")

    names = [n.get("name") for n in model.nodes]
    for clip in ["idle", "walk", "run"]:
        a = [an for an in model.j["animations"] if an["name"] == clip][0]
        dur = max(acc(model.j, model.bin, s["input"]).ravel()[-1] for s in a["samplers"])
        # Mean toe direction over the clip. A single run frame can point the toe backward
        # while the foot is plantarflexed; soldier.glb does the same and still faces +Z.
        dz = []
        for fi in range(16):
            W = model.pose(a, dur * fi / 16)
            foot = W[names.index("Bip01 L Foot")][:3, 3]
            toe = W[names.index("Bip01 L Toe0")][:3, 3]
            dz.append((toe - foot)[2])
        mean_dz = float(np.mean(dz))
        ok(name + "_" + clip + "_faces_+Z", mean_dz > 0.02, f"mean toe-foot z={mean_dz:+.3f}")
        soles = []
        N = 90
        for fi in range(N):
            W = model.pose(a, dur * fi / N)
            ys = []
            for ni, nd in enumerate(model.nodes):
                if "mesh" not in nd or "skin" not in nd:
                    continue
                for prim in model.j["meshes"][nd["mesh"]]["primitives"]:
                    wp, _, _ = model.skin(W, prim, ni)
                    ys.append(wp[:, 1].min())
            soles.append(min(ys) * 100.0)
        s = np.array(soles)
        plants = [s[i] for i in range(N) if s[i] <= s[i-1] and s[i] <= s[(i+1) % N] and s[i] < s.min() + 1.6]
        plo, phi = float(min(plants)), float(max(plants))
        ok(name + "_" + clip + "_stance_soles_grounded", plo >= -0.5 and phi <= 0.8, f"plants {plo:.2f}..{phi:.2f} cm")

    # height
    W = model.pose(None, 0)
    ys = []
    for ni, nd in enumerate(model.nodes):
        if "mesh" not in nd or "skin" not in nd:
            continue
        for prim in model.j["meshes"][nd["mesh"]]["primitives"]:
            wp, _, _ = model.skin(W, prim, ni)
            ys += [float(wp[:, 1].min()), float(wp[:, 1].max())]
    h = max(ys) - min(ys)
    ok(name + "_human_height", 1.65 <= h <= 1.90, f"{h:.3f} m")

    # hair alpha kept as mask, not blend (blend is skipped by opaque pedestrian pass)
    modes = [mat.get("alphaMode", "OPAQUE") for mat in model.j.get("materials", [])]
    ok(name + "_no_blend_alpha", "BLEND" not in modes, str(modes))

ok("six_citizens_total_size_15_to_28MB", 15_000_000 <= total <= 28_000_000, f"{total} bytes ({total/1e6:.2f} MB)")

# officer uniform navy + patch present
off = os.path.join(ROOT, "assets/models/officer_male_police_01.glb")
j, b = glb_json(off)
n = struct.unpack("<I", b[12:16])[0]
bl = struct.unpack("<I", b[20+n:24+n])[0]
bin_ = b[28+n:28+n+bl]
body = None
for im in j["images"]:
    if im.get("name") == "m220_body_color":
        bv = j["bufferViews"][im["bufferView"]]
        o = bv.get("byteOffset", 0)
        import io
        body = np.asarray(Image.open(io.BytesIO(bin_[o:o+bv["byteLength"]])).convert("RGB")).astype(int)
ok("officer_body_texture_present", body is not None)
if body is not None:
    # shirt sample near upper chest area of atlas, scaled if texture resized
    h, w = body.shape[:2]
    sx = w / 2048.0
    sy = h / 2048.0
    sample = body[int(200*sy), int(1000*sx)]
    ok("officer_uniform_dark_navy", sample[2] > sample[0] and sample.mean() < 80, f"sample RGB {tuple(int(x) for x in sample)}")
    # yellow patch border pixels
    yellow = (body[..., 0] > 170) & (body[..., 1] > 140) & (body[..., 2] < 90)
    ok("officer_okcpd_patch_yellow_border", int(yellow.sum()) > 80, f"yellow px={int(yellow.sum())}")

# packaging
vcx = open(os.path.join(ROOT, "GtaDinoPokemonXbox.vcxproj")).read()
ok("vcxproj_assets_wildcard", 'assets\\**\\*.*' in vcx or "assets\**\*.*" in vcx)
man = open(os.path.join(ROOT, "Package.appxmanifest")).read()
ok("manifest_version_4_2_0_0", 'Version="4.2.0.0"' in man)
cm = json.load(open(os.path.join(ROOT, "content-manifest.json")))
paths = {f["path"] for f in cm["files"]}
for name in CITIZENS:
    ok("content_manifest_" + name, ("models/" + name) in paths)
ok("content_manifest_okc_signs", "textures/okc_signs.png" in paths)

# engine wiring
cw = open(os.path.join(ROOT, "src/city_world.cpp")).read()
ch = open(os.path.join(ROOT, "src/city_world.h")).read()
ok("engine_loads_six_citizens", all(n in cw for n in CITIZENS))
ok("engine_citizen_array", "m_citizenModels[6]" in ch)
ok("engine_peds_use_civilians", "pedIdx % 5" in cw)
ok("engine_officer_model", "m_citizenModels[5]" in cw)
ok("engine_construction_model", "m_citizenModels[3]" in cw)
ok("soldier_still_player", 'models/soldier.glb' in cw)

# signs
atlas = Image.open(os.path.join(ROOT, "assets/textures/okc_signs.png"))
ok("okc_signs_atlas_2048x1536", atlas.size == (2048, 1536), str(atlas.size))
ok("sign_uvs_explicit", "v4.2.0: explicit atlas UVs" in cw)
ok("sign_alpha_cutoff", "m.alphaCutoff = 0.40f" in cw)
for label in ["SE 83rd St", "S Eastern Ave", "W Reno Ave", "E Sheridan Ave", "N Robinson Ave", "Mickey Mantle Dr", "I-35", "I-40", "I-240"]:
    ok("sign_label_" + label.replace(" ", "_"), label in cw)
ok("old_grid_uv_removed", "col * 0.25f" not in cw)

print(f"\nSUMMARY: {len(fails)} FAILED" if fails else "\nSUMMARY: ALL PASSED")
if fails:
    print("failed:", ", ".join(fails))
    sys.exit(1)
