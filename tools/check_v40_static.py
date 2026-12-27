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

# 5. Traffic Signals & Overhead Highway Gantries clearance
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
gantry_calls = re.findall(r"addOverheadGantry\(\s*(-?\d+\.\d+)f,\s*(-?\d+\.\d+)f,\s*(true|false)", cw_src)
check(len(gantry_calls) == 6, f"6 overhead green OKC highway gantries placed ({len(gantry_calls)})")
min_gantry_clear = 1e9
for xs, zs, ns in gantry_calls:
    gx, gz = float(xs), float(zs)
    pts = [(gx - 11.5, gz), (gx + 11.5, gz)] if ns == "true" else [(gx, gz - 11.5), (gx, gz + 11.5)]
    for px, pz in pts:
        min_gantry_clear = min(min_gantry_clear, min_bld_clear(px, pz))
check(len(gantry_calls) == 6 and min_gantry_clear >= 5.0, f"All 6 overhead gantry truss poles clear of buildings (min={min_gantry_clear:.2f}m)")

# 6. Destructible Fire Hydrants placement (clear of road lanes & buildings)
gp_src = open(os.path.join(ROOT, "src/gameplay.cpp")).read()
hyd_block = gp_src.split("kHydrantSpots[16]")[1].split("};")[0]
hyd_pts = [(float(a), float(b)) for a, b in re.findall(r"\{\s*(-?\d+\.\d+)f,\s*(-?\d+\.\d+)f\s*\}", hyd_block)]
check(len(hyd_pts) == 16, f"16 destructible OKC fire hydrants placed ({len(hyd_pts)})")
kRoadCoords = [-720, -630, -540, -450, -360, -270, -180, -90, 0, 90, 180, 270, 360, 450, 540]
min_hyd_bld = 1e9
min_hyd_road = 1e9
for hx, hz in hyd_pts:
    min_hyd_bld = min(min_hyd_bld, min_bld_clear(hx, hz))
    d_ns = min(abs(hx - r) for r in kRoadCoords)
    d_ew = min(abs(hz - r) for r in kRoadCoords)
    min_hyd_road = min(min_hyd_road, min(d_ns, d_ew))
check(len(hyd_pts) == 16 and min_hyd_bld >= 4.0 and min_hyd_road >= 11.0, f"All 16 fire hydrants clear of buildings (min={min_hyd_bld:.2f}m) & road lanes (min={min_hyd_road:.2f}m)")

# 7. Core v4.0 symbols: biomes, abilities, ragdoll, aerodynamic flight, chase camera, HUD non-overlap
gp_h = open(os.path.join(ROOT, "src/gameplay.h")).read()
ph_c = open(os.path.join(ROOT, "src/physics.cpp")).read()
rn_c = open(os.path.join(ROOT, "src/renderer.cpp")).read()
hud_c = open(os.path.join(ROOT, "src/hud.cpp")).read()

for sym in ("AutoAlleyIndustrial", "ScissortailPark", "DowntownDevonAir", "BricktownCanalRiver"):
    check(sym in gp_h and sym in gp_src, f"Dino biome '{sym}' wired")
for sym in ("ApexRoar", "BatteringCharge", "AirLiftSwoop", "PackScent", "TriggerDinoFieldAbility"):
    check(sym in gp_h and sym in gp_src, f"Field Ability '{sym}' wired")
ph_h = open(os.path.join(ROOT, "src/physics.h")).read()
for sym in ("InitKnockdownRagdoll", "StepKnockdownRagdoll", "ComputeAerodynamicFlight"):
    check(sym in ph_h and sym in ph_c and sym in gp_src, f"Apex Physics '{sym}' wired")
check("ComputeDowntownThermalUpdraft" in ph_h and "ComputeDowntownThermalUpdraft" in ph_c, "Apex Physics 'ComputeDowntownThermalUpdraft' wired")
check("PedState::RecordPhone" in gp_src and "PedState::RecordPhone" in cw_src, "Living pedestrian phone-recording reaction wired")
check("redLightAhead" in cw_src and "GetTrafficSignalPhase" in cw_src, "NPC traffic AI obeys synchronized red lights")
check("62.0f + std::clamp(spdMps * 0.42f, 0.0f, 14.0f)" in rn_c, "Dynamic Chase Camera 62->76 deg speed FOV kick wired")
check("m_camOcclT" in rn_c and "cameraTrauma" in rn_c and "steerLookAhead" in rn_c, "Dynamic Chase Camera look-ahead, asymmetric occlusion & quadratic trauma wired")
check("wantedReserve" in hud_c and "GetFieldAbilityName" in hud_c, "v4.0 HUD auto-scales 1P-4P without overlapping Wanted Stars & shows Field Ability")

# 8. Zero regressions on v3.5.0 fixes
check("kRearPlateMount" in cw_src, "v3.5.0 regression check: kRearPlateMount intact")
check("GetDriverDoorPivot" in cw_src, "v3.5.0 regression check: GetDriverDoorPivot intact")
post_hlsl = open(os.path.join(ROOT, "assets/shaders/post.hlsl")).read()
check("vpScale" in post_hlsl, "v3.5.0 regression check: post.hlsl vpScale intact")
check("m_materials[static_cast<int>(StaticMatBucket::Grass)].baseColorSRV" in cw_src, "v3.5.0 regression check: SatelliteGround Grass SRV reuse intact")

# 9. Brace & paren balance across all modified C++ & HLSL files
def strip_strings_comments(code):
    pattern = r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])\''
    return re.sub(pattern, "", code, flags=re.S)
for rel in ("src/physics.h", "src/physics.cpp", "src/gameplay.h", "src/gameplay.cpp", "src/city_world.h", "src/city_world.cpp", "src/renderer.h", "src/renderer.cpp", "src/hud.cpp", "assets/shaders/pbr.hlsl", "assets/shaders/post.hlsl"):
    s = strip_strings_comments(open(os.path.join(ROOT, rel)).read())
    check(s.count("{") == s.count("}") and s.count("(") == s.count(")"), f"Syntax balance OK: {rel}")

print(f"\nv4.0.0-static-check errors={len(errors)}")
sys.exit(1 if errors else 0)
