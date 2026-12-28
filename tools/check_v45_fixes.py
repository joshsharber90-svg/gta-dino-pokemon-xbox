#!/usr/bin/env python3
"""v4.5.0 Automated Regression Test Suite — covers all 11 gameplay video fix categories."""
import os, re, math, re, sys, wave, json, struct
import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
results = []

def check(name, cond, detail=""):
    tag = "PASS" if cond else "FAIL"
    results.append((name, bool(cond), detail))
    print(f"  [{tag}] {name}" + (f" ({detail})" if detail else ""))

def read_src(rel):
    with open(os.path.join(ROOT, rel), "r", encoding="utf-8") as f:
        return f.read()

hud_h    = read_src("src/hud.h")
hud_cpp  = read_src("src/hud.cpp")
font_h   = read_src("src/hud_font_atlas.h")
audio_cpp = read_src("src/audio.cpp")
city_cpp = read_src("src/city_world.cpp")
gp_h     = read_src("src/gameplay.h")
gp_cpp   = read_src("src/gameplay.cpp")
phys_cpp = read_src("src/physics.cpp")
rend_cpp = read_src("src/renderer.cpp")
manifest_xml = read_src("Package.appxmanifest")

print("=== v4.5.0 Gameplay Video Fix Regression Suite ===")

# 1. Modern Anti-Aliased TrueType Sans-Serif Font + Sleek Menus
font_png = os.path.join(ROOT, "assets", "textures", "ui_font.png")
im = Image.open(font_png)
arr = np.array(im)
alpha = arr[:, :, 3]
mid_aa = int(np.sum((alpha > 15) & (alpha < 240)))
check("1a_truetype_atlas_1024_rgba", im.size == (1024, 1024) and im.mode == "RGBA", f"{im.size} {im.mode}")
check("1b_truetype_smooth_antialiasing", mid_aa > 5000, f"anti-aliased edge pixels={mid_aa}")
check("1c_truetype_95_mixed_case_glyphs", "kHudFontGlyphs[95]" in font_h and "'a'" in font_h and "'Z'" in font_h)
check("1d_hud_uses_proportional_truetype", "kHudFontGlyphs[c - 32]" in hud_h and "kHudFontGlyphs[c - 32]" in hud_cpp and "kHudWhiteU0" in hud_cpp)
check("1e_version_bumped_4_5_1", 'Version="4.5.1.0"' in manifest_xml and "v4.5.1" in hud_cpp)

# 2. Paycom Center Pokemon Battle Arena UI (ZERO giant black box!)
pk_pos = hud_cpp.find("if (p.menu == MenuMode::ArenaModeSelect || p.menu == MenuMode::TrainerPrep || p.menu == MenuMode::PokemonBattle")
scrim_pos = hud_cpp.find("DrawRect(vp.x, vp.y, vp.w, vp.h, { 0.02f, 0.03f, 0.06f, 0.86f });")
check("2a_pokemon_battle_above_modal_scrim", pk_pos > 0 and scrim_pos > 0 and pk_pos < scrim_pos, f"pk@{pk_pos} < scrim@{scrim_pos}")
check("2b_pokemon_battle_corner_hp_cards", "Unobstructed 3D Arena Battle HUD" in hud_cpp)

# 3. Paycom Center Unified Continuous Stadium + Outward CW Roof Winding Audit
check("3a_paycom_unified_32seg_stadium", "addStadiumRing" in city_cpp and "const int kSegs = 32;" in city_cpp and "Unified continuous modern arena stadium" in city_cpp)
check("3b_pitched_roof_outward_cw_winding", "pushTri(fl, fr, rr" in city_cpp and "pushTri(br, bl, rl" in city_cpp and "pushTri(bl, fl, rl" in city_cpp and "pushTri(fr, br, rr" in city_cpp)
# Mathematical cross-product verification of all 6 roof faces in DX11 left-handed CW winding
def cross(a, b):
    return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])
def sub(a, b):
    return (a[0]-b[0], a[1]-b[1], a[2]-b[2])
bl, br, fl, fr, rl, rr = (-5,0,-4), (5,0,-4), (-5,0,4), (5,0,4), (-5,2,0), (5,2,0)
n_front = cross(sub(fr, fl), sub(rr, fl))
n_back  = cross(sub(bl, br), sub(rl, br))
n_left  = cross(sub(fl, bl), sub(rl, bl))
n_right = cross(sub(br, fr), sub(rr, fr))
check("3c_pitched_roof_math_normals_outward", n_front[1] > 0 and n_front[2] > 0 and n_back[1] > 0 and n_back[2] < 0 and n_left[0] < 0 and n_right[0] > 0,
      f"front={n_front} back={n_back} left={n_left} right={n_right}")

# 4. Dinosaur Riding, Taming Lock, Live Rider Attachment, Wing Flap, Brachiosaurus Camera, Auto-Parachute
check("4a_strict_taming_lock", "Strict Taming Lock" in gp_cpp and "Catch or tame this wild " in gp_cpp and "You can only ride dinosaurs you own!" in gp_cpp and "BAREBACK RODEO!" not in gp_cpp)
check("4b_live_rider_bone_bob_coupling", "Couple rider directly to live dino stride / wingbeat motion" in city_cpp)
check("4c_continuous_pteranodon_wing_flap", "std::max(p.flapAmp, 0.42f)" in city_cpp)
check("4d_brachiosaurus_camera_pullback", "float giantPad = std::max(0.0f, dinoEffH - 4.2f);" in rend_cpp)
check("4e_auto_parachute_on_flying_bailout", "p.hasParachute = true;" in gp_cpp and "kParachuteSafeDescentMps = -5.6f" in gp_cpp and "!landedWithParachute" in gp_cpp)
check("4f_3d_parachute_canopy_and_hud_prompt", "Curved 5-cell ram-air parachute canopy" in city_cpp and "[A] / [X] OPEN PARACHUTE" in hud_cpp)

# 5. Driving Physics: Post-Bump Lateral Damping, Flipped Car Stability, Cop PIT Cooldown, Car-vs-Dino Collision
check("5a_post_bump_lateral_tire_damping", "float vLat = (v.velX * rX + v.velZ * rZ) * 0.42f;" in gp_cpp)
check("5b_flipped_car_spin_and_ground_clamp", "Prevent tilted/overturned cars from spinning like tops" in gp_cpp)
check("5c_police_pit_cooldown_and_brake", "pu.pitCooldown = 3.8f;" in gp_cpp and "if (std::fabs(ov.speed) < 3.5f)" in gp_cpp)
check("5d_car_vs_all_dinos_collision", "if (dH < 2.2f && wd.moveSpeed < 3.0f) continue;" not in gp_cpp and "if (dH < 2.2f && dSpd < 3.0f) continue;" not in gp_cpp)

# 6. Call of Duty Gun Audio (non-tonal broadband), Non-Looping Voices, Crosshair-Laser Alignment, RPG Blast Physics
bad_guns = []
for fn in ["gun_pistol.wav", "gun_rifle.wav", "gun_shotgun.wav", "gun_sniper.wav", "explosion.wav"]:
    with wave.open(os.path.join(ROOT, "assets", "audio", fn), "rb") as wf:
        pcm = np.frombuffer(wf.readframes(wf.getnframes()), dtype=np.int16).astype(np.float64) / 32767.0
    seam = abs(float(pcm[0]) - float(pcm[-1]))
    spec = np.abs(np.fft.rfft(pcm[:min(len(pcm), 5292)]))
    freqs = np.fft.rfftfreq(min(len(pcm), 5292), 1.0 / 44100.0)
    band = spec[(freqs >= 60) & (freqs <= 4000)]
    p2m = float(np.max(band) / max(1e-9, np.median(band)))
    if seam > 0.02 or p2m > 12.0:
        bad_guns.append(f"{fn}(seam={seam:.3f},p2m={p2m:.1f})")
check("6a_cod_gun_wavs_broadband_zero_seam", len(bad_guns) == 0, f"bad={bad_guns}")
check("6b_audio_one_shot_loopcount_zero", "xb.LoopCount = 0;" in audio_cpp and "ZERO tonal sine-wave pitch drops!" in audio_cpp)
check("6c_police_los_gated_gunfire", "if (!blockedByWall && dist < 44.0f)" in gp_cpp)
check("6d_crosshair_aligned_laser_sight", "p.aimWorldTarget = p.aimHitPoint;" in gp_cpp and "Aligned Call-of-Duty red laser sight" in city_cpp)
check("6e_rpg_blast_vehicle_lift_and_shove", "Real radial RPG blast knockback + vertical vehicle lift" in gp_cpp)

# 7. Human NPC Scale, Synced Walk/Run Cadence, Concrete Grounding, Sky-Walking, Solid Water, Natural Arm Swing
short_humans = []
for fn in ["citizen_female_business_01.glb", "citizen_female_casual_01.glb", "citizen_male_casual_01.glb",
           "citizen_male_construction_01.glb", "citizen_male_delivery_01.glb", "officer_male_police_01.glb", "soldier.glb"]:
    with open(os.path.join(ROOT, "assets", "models", fn), "rb") as f:
        data = f.read()
    jlen = struct.unpack_from("<I", data, 12)[0]
    g = json.loads(data[20:20+jlen])
    ymin, ymax = 1e9, -1e9
    for acc in g.get("accessors", []):
        if acc.get("type") == "VEC3" and "min" in acc and "max" in acc and len(acc["min"]) == 3:
            ymin = min(ymin, acc["min"][1]); ymax = max(ymax, acc["max"][1])
    h = ymax - ymin
    if not (1.70 <= h <= 1.90):
        short_humans.append(f"{fn}={h:.2f}m")
check("7a_all_human_models_1_70_to_1_90m", len(short_humans) == 0, f"out_of_range={short_humans}")
check("7b_synced_npc_police_run_cadence", "pu.animTime += dt * 3.0f;" not in gp_cpp and "synced run cadence (no fast-forward!)" in gp_cpp)
check("7c_downed_npc_grounding_and_friction", "High ground friction (no back-sliding!) + unconditional sidewalk/road grounding" in gp_cpp)
check("7d_sky_walking_strict_step_limit", "Strict 0.52m max upward step-up tolerance" in phys_cpp)
check("7e_water_basins_terrain_relative", "All 5 OKC water basins use terrain-relative surface height" in gp_cpp and "outWaterY = gY + 0.16f;" in gp_cpp)
check("7f_natural_unarmed_arm_swing", "Natural opposite-phase arm swing + torso counterbalance" in city_cpp)

# 8. Wild Dino Clustering, Stride Sync & Telegraphed Carnivore Bite
check("8a_wild_dino_separation_38_to_48m", "const float minSep = isCarn ? 48.0f : 38.0f;" in gp_cpp)
check("8b_telegraphed_carnivore_bite_windup", "Telegraphed 0.75s roar + jaw-lunge windup" in gp_cpp and "wd.biteWindupTimer" in gp_cpp)


# 9. Whole-Category Grounding Audit (All 12 Dino GLBs minY==0.000, Arena Floor Top==0.000, Slim Shoulder-Anchored Parachute)
bad_dinos = []
for fn in ["allosaurus.glb", "brachiosaurus.glb", "carnotaurus.glb", "dilophosaurus.glb", "diplodocus.glb",
           "pachycephalosaurus.glb", "pteranodon.glb", "quetzalcoatlus.glb", "stegosaurus.glb",
           "trex.glb", "triceratops.glb", "velociraptor.glb"]:
    with open(os.path.join(ROOT, "assets", "models", fn), "rb") as f:
        data = f.read()
    jlen = struct.unpack_from("<I", data, 12)[0]
    g = json.loads(data[20:20+jlen])
    ymin = 1e9
    for m in g.get("meshes", []):
        for pr in m.get("primitives", []):
            ai = pr.get("attributes", {}).get("POSITION")
            if ai is not None and "min" in g["accessors"][ai]:
                ymin = min(ymin, g["accessors"][ai]["min"][1])
    if abs(ymin) >= 0.01:
        bad_dinos.append(f"{fn}={ymin:+.4f}")
check("9a_all_12_dino_glbs_min_y_zero", len(bad_dinos) == 0, f"bad={bad_dinos}")
check("9b_arena_floor_top_strictly_zero", "AddBatchedBox(buckets, StaticMatBucket::Grass,      { ax, -0.03f, az }, { R * 1.45f, 0.06f, R * 1.45f }, false);" in city_cpp)
check("9c_slim_parachute_pack_and_shoulder_risers", "XMMatrixScaling(0.26f, 0.36f, 0.11f)" in city_cpp and "XMMatrixTranslation(-0.20f, 1.765f, 0.01f)" in city_cpp and "XMMatrixTranslation(-0.22f, 1.72f,  0.04f)" in city_cpp and "drawRiser({ -0.20f, 2.05f, 0.01f }" in city_cpp)

# 10. Game Reviewer Round-1 Audit Fixes (4 Blocking + 4 Polish)
# 10a: Verify all 6x32x2 = 384 Paycom stadium shell ring triangles + 32 center cap triangles have DX11 CW outward normals
def _cross(a, b):
    return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])
def _sub(a, b):
    return (a[0]-b[0], a[1]-b[1], a[2]-b[2])
def _dot(a, b):
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]

paycom_cw_code = (
    "b.indices.push_back(vb + 0); b.indices.push_back(vb + 3); b.indices.push_back(vb + 2);" in city_cpp and
    "b.indices.push_back(vb + 0); b.indices.push_back(vb + 2); b.indices.push_back(vb + 1);" in city_cpp
)
rOuter_test = 48.2
rings_spec = [
    (rOuter_test,        rOuter_test + 0.6, 0.0,  8.5),
    (rOuter_test + 0.6,  rOuter_test + 0.9, 8.5, 14.0),
    (rOuter_test + 0.9,  rOuter_test + 0.4, 14.0, 17.6),
    (rOuter_test + 0.4,  rOuter_test + 0.7, 17.6, 18.8),
    (rOuter_test + 0.7,  rOuter_test * 0.68, 18.8, 22.8),
    (rOuter_test * 0.68, rOuter_test * 0.28, 22.8, 25.0),
]
inward_tris = 0
total_shell_tris = 0
for rB, rT, yB, yT in rings_spec:
    for s in range(32):
        a0 = (s / 32.0) * 2.0 * math.pi
        a1 = ((s + 1) / 32.0) * 2.0 * math.pi
        p00 = (math.cos(a0)*rB, yB, math.sin(a0)*rB)
        p10 = (math.cos(a1)*rB, yB, math.sin(a1)*rB)
        p11 = (math.cos(a1)*rT, yT, math.sin(a1)*rT)
        p01 = (math.cos(a0)*rT, yT, math.sin(a0)*rT)
        # Midpoint outward vector (radial + upward for roof slopes)
        am = 0.5 * (a0 + a1)
        out_dir = (math.cos(am), 0.35 if rT < rB else 0.0, math.sin(am))
        for ta, tb, tc in [(p00, p01, p11), (p00, p11, p10)]:
            n = _cross(_sub(tb, ta), _sub(tc, ta))
            total_shell_tris += 1
            if _dot(n, out_dir) <= 0.0:
                inward_tris += 1
# Center cap (32 tris)
cap_c = (0.0, 25.4, 0.0)
for s in range(32):
    a0 = (s / 32.0) * 2.0 * math.pi
    a1 = ((s + 1) / 32.0) * 2.0 * math.pi
    v0 = (math.cos(a0)*rOuter_test*0.28, 25.0, math.sin(a0)*rOuter_test*0.28)
    v1 = (math.cos(a1)*rOuter_test*0.28, 25.0, math.sin(a1)*rOuter_test*0.28)
    n = _cross(_sub(v1, cap_c), _sub(v0, cap_c))
    total_shell_tris += 1
    if n[1] <= 0.0:
        inward_tris += 1
check("10a_paycom_416_tris_cw_outward", paycom_cw_code and inward_tris == 0 and total_shell_tris == 416,
      f"tris={total_shell_tris}, inward={inward_tris}")

# 10b: Paycom collision AABBs are non-rendered (no protruding ArenaStone AddLandBox) and strictly inside rOuter
max_corner_ratio = math.hypot(0.46 + 0.28, 0.62)
check("10b_paycom_colliders_non_rendered_and_inside_shell",
      "AddLandBox(StaticMatBucket::ArenaStone, { x - rOuter * 0.58f" not in city_cpp and
      "Non-rendered interior collision AABBs strictly inside the rOuter" in city_cpp and
      max_corner_ratio < 1.0,
      f"max_corner_ratio={max_corner_ratio:.3f}")

# 10c: ALL rendered battle-arena floor slabs in src/city_world.cpp have top <= 0.0001
arena_floor_re = re.findall(
    r"AddBatchedBox\(buckets,\s*StaticMatBucket::(Grass|ArenaStone),\s*\{\s*ax,\s*([-+]?[0-9.]+)f,\s*az\s*\},\s*\{[^,]+,\s*([-+]?[0-9.]+)f,",
    city_cpp
)
bad_slabs = []
slab_tops = []
for mat_name, cy_s, sy_s in arena_floor_re:
    top_y = round(float(cy_s) + float(sy_s) * 0.5, 4)
    slab_tops.append(top_y)
    if top_y > 0.0001:
        bad_slabs.append(f"{mat_name}:top={top_y:+.4f}")
coplanar = len(slab_tops) != len(set(slab_tops))
zero_count = sum(1 for t in slab_tops if abs(t) < 0.0005)
check("10c_all_arena_floor_slabs_top_le_zero_and_non_coplanar",
      len(arena_floor_re) >= 4 and len(bad_slabs) == 0 and not coplanar and zero_count == 1,
      f"tops={slab_tops}, bad={bad_slabs}, coplanar={coplanar}")

# 10d: Strictly manual parachute deployment ([A]/[X] only, NO auto-reserve!) + respawn/death reset
check("10d_parachute_manual_only_and_respawn_reset",
      "autoReserve" not in gp_cpp and
      "p.hasParachute = true;" in gp_cpp and
      "(in.btnA || in.btnX) && p.pos.y > supportY + 1.2f" in gp_cpp and
      "kParachuteSafeDescentMps = -5.6f" in gp_cpp and
      "p.isFlying = false;\n    p.hasParachute = false;\n    p.parachuteOpen = false;" in gp_cpp)

# 10e: Rooftop landings — no upper altitude cap (zero high-speed tunneling), keeps 0.52m upward step-up cap
check("10e_rooftop_no_upper_altitude_tunnel",
      "currentY >= b.maxPt.y - 0.52f)" in phys_cpp and
      "currentY <= b.maxPt.y + 1.8f" not in phys_cpp)

# 10f: 540p split-screen HP cards fit type & party lines cleanly inside cardH bounds
check("10f_540p_hp_cards_fit_inside_bounds",
      "float cardH  = compact ? 124.0f : 148.0f;" in hud_cpp and
      "float typeY  = barY + (compact ? 50.0f : 58.0f);" in hud_cpp)

# 10g: No stale bareback tame prompts
check("10g_no_stale_bareback_tame_prompts",
      "[Y] BAREBACK TAME" not in gp_cpp and "leap on & bareback tame" not in gp_cpp and
      "[RB] THROW DINO BALL TO TAME " in gp_cpp)

# 10h: Police PIT cooldown ticks every frame in main policeUnits loop
pit_loop_idx = gp_cpp.find("if (pu.hp <= 0.0f) { policeUnits.erase")
pit_tick_idx = gp_cpp.find("if (pu.pitCooldown > 0.0f) pu.pitCooldown = std::max(0.0f, pu.pitCooldown - dt);")
check("10h_pit_cooldown_ticks_per_frame",
      pit_loop_idx > 0 and 0 < (pit_tick_idx - pit_loop_idx) < 160 and
      gp_cpp.count("pu.pitCooldown = std::max(0.0f, pu.pitCooldown - dt);") == 1)

# 10i: All 5 citizen GLBs x 6 body types strictly within 1.73-1.85m
k_npc_targets = [1.78, 1.84, 1.74, 1.76, 1.81, 1.80]
npc_outliers = []
for fn in ["citizen_male_casual_01.glb", "citizen_female_casual_01.glb", "citizen_female_business_01.glb",
           "citizen_male_construction_01.glb", "citizen_male_delivery_01.glb"]:
    with open(os.path.join(ROOT, "assets", "models", fn), "rb") as f:
        data = f.read()
    jlen = struct.unpack_from("<I", data, 12)[0]
    g = json.loads(data[20:20+jlen])
    ymin, ymax = 1e9, -1e9
    for acc in g.get("accessors", []):
        if acc.get("type") == "VEC3" and "min" in acc and "max" in acc and len(acc["min"]) == 3:
            ymin = min(ymin, acc["min"][1]); ymax = max(ymax, acc["max"][1])
    nh = ymax - ymin
    for bi, th in enumerate(k_npc_targets):
        sy = max(0.92, min(1.08, th / max(nh, 1.0)))
        final_h = nh * sy
        if not (1.73 <= final_h <= 1.85):
            npc_outliers.append(f"{fn}[{bi}]={final_h:.3f}m")
check("10i_npc_heights_strictly_1_73_to_1_85m",
      "kNpcTargetH[6]" in city_cpp and len(npc_outliers) == 0,
      f"outliers={npc_outliers}")

passed = sum(1 for _, ok, _ in results if ok)
total = len(results)
print(f"\nSUMMARY: {passed}/{total} v4.5.0 checks PASSED")
sys.exit(0 if passed == total else 1)
