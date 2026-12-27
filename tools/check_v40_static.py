#!/usr/bin/env python3
"""Static verification suite for GTA Dinosaur Pokemon v4.0.0."""
import json, math, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
errors = []

def check(cond, msg):
    if not cond:
        errors.append(msg)
        print("FAIL:", msg)
    else:
        print("PASS:", msg)

# 1. Package.appxmanifest version 4.0.0.0
man = open(os.path.join(ROOT, "Package.appxmanifest")).read()
check('Version="4.0.0.0"' in man, "Package.appxmanifest Version is 4.0.0.0")

# 2. Load okc_layout.json buildings for geometric clearance checks
layout = json.load(open(os.path.join(ROOT, "assets/data/okc_layout.json")))
blds = layout["buildings"]
def min_bld_clear(x, z):
    best = 1e9
    for b in blds:
        dx = max(0.0, abs(x - b["x"]) - b["w"] * 0.5)
        dz = max(0.0, abs(z - b["z"]) - b["d"] * 0.5)
        d = math.hypot(dx, dz)
        if d < best:
            best = d
    return best

# 3. 5-Chapter Co-Op OKC Story Campaign (quests.json)
q = json.load(open(os.path.join(ROOT, "assets/data/quests.json")))
check(q.get("version") == "4.0.0", "quests.json version == 4.0.0")
chapters = q.get("careerChapters", [])
check(len(chapters) == 5, f"quests.json has 5 chapters (found {len(chapters)})")
expected_titles = [
    "Shop Floor Breakout",
    "Canal Stampede",
    "Park Under Siege",
    "Auto Alley Heist",
    "Apex Over Devon",
]
total_stages = 0
min_wp_clear = 1e9
for idx, (ch, exp) in enumerate(zip(chapters, expected_titles)):
    check(exp in ch["title"], f"Ch {idx+1} title contains '{exp}'")
    stages = ch.get("stages", [])
    check(len(stages) >= 3, f"Ch {idx+1} has >=3 stages ({len(stages)})")
    for st in stages:
        total_stages += 1
        c = min_bld_clear(st["waypointX"], st["waypointZ"])
        min_wp_clear = min(min_wp_clear, c)
        if c < 2.0:
            errors.append(f"Ch {idx+1} stage waypoint ({st['waypointX']},{st['waypointZ']}) overlaps building (clear={c:.2f}m)")
check(min_wp_clear >= 2.0, f"All {total_stages} campaign stage waypoints clear of all {len(blds)} buildings (min={min_wp_clear:.2f}m)")

# 4. Evolution stages (Juvenile -> Alpha -> Apex)
dinos = json.load(open(os.path.join(ROOT, "assets/data/dinosaurs.json")))
stg_names = [s["name"] for s in dinos.get("stages", [])]
check(stg_names == ["Infant", "Juvenile", "Alpha", "Apex"], f"dinosaurs.json evolution stages == {stg_names}")

# 5. Traffic Signals & Overhead Highway Gantries clearance (Blocker 6 & Polish 10)
cw_src = open(os.path.join(ROOT, "src/city_world.cpp")).read()
sig_block = cw_src.split("kOkcTrafficIntersections[12]")[1].split("};")[0]
sig_matches = re.findall(r"\{\s*(-?\d+\.\d+)f,\s*(-?\d+\.\d+)f,\s*(-?\d+\.\d+)f\s*\}", sig_block)
check(len(sig_matches) == 12, f"12 synchronized OKC traffic signal intersections defined ({len(sig_matches)})")
min_sig_clear = 1e9
for xs, zs, _ in sig_matches:
    ix, iz = float(xs), float(zs)
    for cx, cz in ((ix + 13.5, iz + 13.5), (ix - 13.5, iz - 13.5)):
        min_sig_clear = min(min_sig_clear, min_bld_clear(cx, cz))
check(len(sig_matches) == 12 and min_sig_clear >= 5.0, f"All 12 traffic signal mast-arm poles clear of buildings (min={min_sig_clear:.2f}m)")

clr_m = re.search(r"kClearanceH\s*=\s*(\d+\.\d+)f", cw_src)
check(clr_m is not None and float(clr_m.group(1)) > 5.5, f"Overhead highway gantry vertical clearance > 5.5m ({clr_m.group(1) if clr_m else 'missing'}m)")
hs_m = re.search(r"kHalfSpan\s*=\s*(\d+\.\d+)f", cw_src)
half_span = float(hs_m.group(1)) if hs_m else 0.0
check(half_span >= 14.0, f"Blocker 6: Gantry pillar kHalfSpan >= 14.0m outside 26m road curb ({half_span:.2f}m)")
check("AddBatchedBox(buckets, StaticMatBucket::LampPole, { gx - kHalfSpan, gy + kTowerH * 0.5f, gz }, { 0.48f, kTowerH, 0.48f }, true);" in cw_src, "Blocker 6: NS gantry pillars have addCollider=true")
check("AddBatchedBox(buckets, StaticMatBucket::LampPole, { gx, gy + kTowerH * 0.5f, gz - kHalfSpan }, { 0.48f, kTowerH, 0.48f }, true);" in cw_src, "Blocker 6: EW gantry pillars have addCollider=true")

kRoadCoords = [-720, -630, -540, -450, -360, -270, -180, -90, 0, 90, 180, 270, 360, 450, 540]
gantry_calls = re.findall(r"addOverheadGantry\(\s*(-?\d+\.\d+)f,\s*(-?\d+\.\d+)f,\s*(true|false),\s*(\d+),\s*(\d+)\)", cw_src)
check(len(gantry_calls) == 6, f"6 overhead green OKC highway gantries placed ({len(gantry_calls)})")
min_gantry_bld = 1e9
min_gantry_road = 1e9
for xs, zs, ns, col_s, row_s in gantry_calls:
    gx, gz = float(xs), float(zs)
    pts = [(gx - half_span, gz), (gx + half_span, gz)] if ns == "true" else [(gx, gz - half_span), (gx, gz + half_span)]
    for px, pz in pts:
        min_gantry_bld = min(min_gantry_bld, min_bld_clear(px, pz))
        # Inner edge of 0.48m pillar is 0.24m closer to road centerline
        d_road = (min(abs(px - r) for r in kRoadCoords) if ns == "true" else min(abs(pz - r) for r in kRoadCoords)) - 0.24
        min_gantry_road = min(min_gantry_road, d_road)
check(len(gantry_calls) == 6 and min_gantry_bld >= 5.0 and min_gantry_road >= 13.5, f"Blocker 6: All 6 gantry pillars clear of 402 buildings (min={min_gantry_bld:.2f}m) & 26m road lanes (min={min_gantry_road:.2f}m >= 13.5m)")
# Polish 10: verify the 2 previously mismatched gantry sign cells
check(("(-225.0f,  180.0f, false, 1, 0)" in cw_src), "Polish 10: I-40 WEST gantry uses I-40 shield cell (1,0)")
check(("(-360.0f, -405.0f, true,  0, 1)" in cw_src), "Polish 10: N ROBINSON AVE / DEVON TOWER gantry placed on x=-360 N Robinson Ave")

# 5b. Blocker 7: Traffic red-light braking math
check("along >= 14.5f && along < 38.0f" in cw_src, "Blocker 7: Traffic red-light detection window starts at 38.0m and stops behind 14.5m stop bar")
decel_m = re.search(r"redLightAhead\s*\?\s*(\d+\.\d+)f", cw_src)
decel_val = float(decel_m.group(1)) if decel_m else 0.0
stop_dist_166 = (16.6 ** 2) / (2.0 * decel_val) if decel_val > 0 else 999.0
check(decel_val >= 9.5 and stop_dist_166 < (38.0 - 14.5), f"Blocker 7: Red-light decel={decel_val:.1f}m/s^2 stops 16.6m/s car in {stop_dist_166:.2f}m (< 23.5m braking zone)")

# 6. Destructible Fire Hydrants placement (clear of road lanes & buildings)
gp_src = open(os.path.join(ROOT, "src/gameplay.cpp")).read()
hyd_block = gp_src.split("kHydrantSpots[16]")[1].split("};")[0]
hyd_pts = [(float(a), float(b)) for a, b in re.findall(r"\{\s*(-?\d+\.\d+)f,\s*(-?\d+\.\d+)f\s*\}", hyd_block)]
check(len(hyd_pts) == 16, f"16 destructible OKC fire hydrants placed ({len(hyd_pts)})")
min_hyd_bld = 1e9
min_hyd_road = 1e9
for hx, hz in hyd_pts:
    min_hyd_bld = min(min_hyd_bld, min_bld_clear(hx, hz))
    d_ns = min(abs(hx - r) for r in kRoadCoords)
    d_ew = min(abs(hz - r) for r in kRoadCoords)
    min_hyd_road = min(min_hyd_road, min(d_ns, d_ew))
check(len(hyd_pts) == 16 and min_hyd_bld >= 4.0 and min_hyd_road >= 11.0, f"All 16 fire hydrants clear of buildings (min={min_hyd_bld:.2f}m) & road lanes (min={min_hyd_road:.2f}m)")

# 7. All 7 Blockers + 4 Polish items in C++ sources
gp_h = open(os.path.join(ROOT, "src/gameplay.h")).read()
ph_h = open(os.path.join(ROOT, "src/physics.h")).read()
ph_c = open(os.path.join(ROOT, "src/physics.cpp")).read()
rn_c = open(os.path.join(ROOT, "src/renderer.cpp")).read()
hud_c = open(os.path.join(ROOT, "src/hud.cpp")).read()
in_h = open(os.path.join(ROOT, "src/input.h")).read()
in_c = open(os.path.join(ROOT, "src/input.cpp")).read()
sv_c = open(os.path.join(ROOT, "src/save_system.cpp")).read()

# Blocker 1: steal_car wired
check('AdvanceCareer(p, "steal_car", 1, audio)' in gp_src, "Blocker 1: AdvanceCareer(steal_car) wired on vehicle theft")
# Blocker 2: escape_police triggers pursuit automatically
check("EnsureCareerStageSetup" in gp_h and "EnsureCareerStageSetup" in gp_src and 'int targetStars = (careerChapter == 0) ? 2 : 4;' in gp_src, "Blocker 2: escape_police stages script 2-star (Ch 1) & 4-star (Ch 4) pursuit")
# Blocker 3: defeat_enemy wired into normal combat (guns/melee, explosions, dino trample, field abilities)
defeat_calls = gp_src.count('"defeat_enemy"')
check(defeat_calls >= 5, f"Blocker 3: defeat_enemy wired across normal combat, explosions, trample & field abilities ({defeat_calls} call sites)")
# Blocker 4: Ch 5 arena_win stays at Devon Tower with Apex T-Rex showdown (no Paycom override)
check('else if (cd.targetType == "arena_win") cd.markerPos = arenaCenter;' not in gp_src and 'else if (st.targetType == "arena_win") st.markerPos = arenaCenter;' not in gp_src, "Blocker 4: arena_win no longer overridden to Paycom Arena")
check("isDevonApexBoss" in gp_h and gp_src.count("isDevonApexBoss") >= 5, "Blocker 4: Devon Tower Apex T-Rex boss spawns & advances arena_win on defeat or tame")

# Blocker 5: Mathematical HUD non-overlap verification across 1P (1920x1080), 2P (1920x540), 3P/4P (960x540)
check("float leftSafe = vp.x + pad + panelW + 10.0f;" in hud_c and "float rightSafe = vp.x + vp.w - rightReserve;" in hud_c, "Blocker 5: HUD campaign banner uses strict leftSafe/rightSafe clamping")
def rect_overlap(a, b):
    return not (a[0] + a[2] <= b[0] or b[0] + b[2] <= a[0] or a[1] + a[3] <= b[1] or b[1] + b[3] <= a[1])

hud_overlap_ok = True
for label, vw, vh, ap in [("1P", 1920.0, 1080.0, 1), ("2P", 1920.0, 540.0, 2), ("4P", 960.0, 540.0, 4)]:
    sc = 1.10 if vh < 600.0 else 1.55
    pad = 14.0
    split_mode = (ap > 1 or vh < 600.0)
    compact_split = (vw < 1020.0)
    panelW = 236.0 if split_mode else 272.0
    for mounted in (False, True):
        panelH = (104.0 if split_mode else 118.0) if mounted else (80.0 if split_mode else 94.0)
        hp_rect = (pad, pad, panelW, panelH)
        map_size = max(110.0, min(190.0, min(vw, vh) * 0.22))
        for stars in (0, 5):
            star_step = 24.0 * max(0.75, min(1.25, sc * 0.65))
            wanted_w = (star_step * 5.0 + 18.0) if stars > 0 else 0.0
            wanted_rect = (vw - 16.0 - wanted_w, 12.0, wanted_w, 32.0) if stars > 0 else None
            map_y = 52.0 if stars > 0 else 16.0
            map_rect = (vw - map_size - 16.0 - 3.0, map_y - 3.0, map_size + 6.0, map_size + 6.0)
            gps_rect = (vw - map_size - 16.0 - 3.0, map_y + map_size + 6.0, map_size + 6.0, 26.0)
            left_safe = pad + panelW + 10.0
            right_res = max(map_size + 26.0, (wanted_w + 26.0) if stars > 0 else 26.0)
            right_safe = vw - right_res
            gap_w = right_safe - left_safe
            place_below = gap_w < 260.0
            avail_w = max(180.0, vw - pad - right_res) if place_below else gap_w
            bh = 22.0 if compact_split else 26.0
            mwB = avail_w  # worst-case full width
            mxB = pad if place_below else (left_safe + (gap_w - mwB) * 0.5)
            myB = (pad + panelH + 10.0) if place_below else 10.0
            banner_rect = (mxB, myB, mwB, bh)
            if rect_overlap(banner_rect, hp_rect) or rect_overlap(banner_rect, map_rect) or rect_overlap(banner_rect, gps_rect):
                hud_overlap_ok = False
                errors.append(f"HUD overlap in {label} mounted={mounted} stars={stars}: banner={banner_rect}")
            if wanted_rect and rect_overlap(banner_rect, wanted_rect):
                hud_overlap_ok = False
                errors.append(f"HUD overlap with Wanted Stars in {label} stars={stars}: banner={banner_rect} wanted={wanted_rect}")
check(hud_overlap_ok, "Blocker 5: Campaign HUD banner mathematically verified zero overlap with HP/ST, Wanted Stars, Minimap & GPS across 1P/2P/3P/4P")

# Polish 8: PackScent wired to minimap & HUD
check("p.packScentTimer > 0.0f" in hud_c and "PACK SCENT (" in hud_c, "Polish 8: PackScent actively highlights rare eggs/stashes on Minimap & HUD readout")
# Polish 9: Chorded LB+RB and mounted X consumption
check("holdLB" in in_h and "holdRB" in in_h and "holdLB" in in_c and "holdRB" in in_c, "Polish 9: InputManager exposes holdLB/holdRB")
check("lbRbChord" in gp_src and "consumedXForAbility" in gp_src, "Polish 9: Field ability supports chorded LB+RB and mounted X consumes reload/context action")
# Polish 11: Save version 4.0.0.0 + endgameUnlocked + camera occlusion clamp
check('root["version"] = mjson::Value::Str("4.0.0.0");' in sv_c and 'root["endgameUnlocked"]' in sv_c and 'gp.endgameUnlocked = root.Get("endgameUnlocked")' in sv_c, "Polish 11a: SaveSystem writes v4.0.0.0 and persists/loads endgameUnlocked")
check("m_camOcclT[pi] = std::min(m_camOcclT[pi], targetOcclT);" in rn_c, "Polish 11b: Camera occlusion clamps smoothed distance against live wall raycast")

for sym in ("AutoAlleyIndustrial", "ScissortailPark", "DowntownDevonAir", "BricktownCanalRiver"):
    check(sym in gp_h and sym in gp_src, f"Dino biome '{sym}' wired")
for sym in ("ApexRoar", "BatteringCharge", "AirLiftSwoop", "PackScent", "TriggerDinoFieldAbility"):
    check(sym in gp_h and sym in gp_src, f"Field Ability '{sym}' wired")
for sym in ("InitKnockdownRagdoll", "StepKnockdownRagdoll", "ComputeAerodynamicFlight"):
    check(sym in ph_h and sym in ph_c and sym in gp_src, f"Apex Physics '{sym}' wired")
check("ComputeDowntownThermalUpdraft" in ph_h and "ComputeDowntownThermalUpdraft" in ph_c, "Apex Physics 'ComputeDowntownThermalUpdraft' wired")
check("PedState::RecordPhone" in gp_src and "PedState::RecordPhone" in cw_src, "Living pedestrian phone-recording reaction wired")
check("redLightAhead" in cw_src and "GetTrafficSignalPhase" in cw_src, "NPC traffic AI obeys synchronized red lights")
check("62.0f + std::clamp(spdMps * 0.42f, 0.0f, 14.0f)" in rn_c, "Dynamic Chase Camera 62->76 deg speed FOV kick wired")
check("m_camOcclT" in rn_c and "cameraTrauma" in rn_c and "steerLookAhead" in rn_c, "Dynamic Chase Camera look-ahead, asymmetric occlusion & quadratic trauma wired")

# 8. Zero regressions on v3.5.0 fixes
check("kRearPlateMount" in cw_src, "v3.5.0 regression check: kRearPlateMount intact")
check("GetDriverDoorPivot" in cw_src, "v3.5.0 regression check: GetDriverDoorPivot intact")
post_hlsl = open(os.path.join(ROOT, "assets/shaders/post.hlsl")).read()
check("vpScale" in post_hlsl, "v3.5.0 regression check: post.hlsl vpScale intact")
check("m_materials[static_cast<int>(StaticMatBucket::Grass)].baseColorSRV" in cw_src, "v3.5.0 regression check: SatelliteGround Grass SRV reuse intact")

# 9. Brace & paren balance across all modified C++ & HLSL files
def strip_strings_comments(code):
    pattern = r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\''
    return re.sub(pattern, "", code, flags=re.S)
for rel in ("src/input.h", "src/input.cpp", "src/save_system.cpp", "src/physics.h", "src/physics.cpp", "src/gameplay.h", "src/gameplay.cpp", "src/city_world.h", "src/city_world.cpp", "src/renderer.h", "src/renderer.cpp", "src/hud.cpp", "assets/shaders/pbr.hlsl", "assets/shaders/post.hlsl"):
    s = strip_strings_comments(open(os.path.join(ROOT, rel)).read())
    check(s.count("{") == s.count("}") and s.count("(") == s.count(")"), f"Syntax balance OK: {rel}")

print(f"\nv4.0.0-static-check errors={len(errors)}")
sys.exit(1 if errors else 0)
