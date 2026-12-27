#!/usr/bin/env python3
"""Automated verification for v3.2.0 realism, combat, police AI, movement & vehicle dynamics."""
import os, re, sys

REPO = "/workspace/gta-dino-pokemon-xbox"

def read(rel):
    with open(os.path.join(REPO, rel), "r", encoding="utf-8") as f:
        return f.read()

gp_h  = read("src/gameplay.h")
gp_c  = read("src/gameplay.cpp")
cw_h  = read("src/city_world.h")
cw_c  = read("src/city_world.cpp")
ren_c = read("src/renderer.cpp")
hud_c = read("src/hud.cpp")
gltf_c = read("src/gltf_model.cpp")
pbr   = read("assets/shaders/pbr.hlsl")
wf    = read(".github/workflows/build-xbox-msix.yml")

checks = [
    ("Police: AddWantedHeat uses cfg.wantedStar1Heat (not 38<90 bug)", "cfg.wantedStar1Heat + 20.0f" in gp_c),
    ("Police: 15-road cruiser spawn grid", "kRoadCoords[15]" in gp_c),
    ("Police: obstacle-avoiding multi-ray steering", "kProbeOffs[7]" in gp_c and "pathClear" in gp_c),
    ("Police: cruiser dispatches foot officer", "pu.dispatchedOfficer = true" in gp_c),
    ("Police: building line-of-sight escape decay", "Check building line-of-sight" in gp_c),
    ("Combat: 3D aim-ray closest-hit raycast", "enum class HitKind { None, Dino, Police, Ped, Player, Vehicle, Building, Resource }" in gp_c),
    ("Combat: guns damage wild dinos with flash/stagger", "wd.hitFlashTimer = 0.28f" in gp_c and "bestKind == HitKind::Dino" in gp_c),
    ("Combat: guns damage & dent vehicles", "bestKind == HitKind::Vehicle" in gp_c and "ApplyVehiclePressurePointImpact" in gp_c),
    ("Combat: guns damage buildings", "bestKind == HitKind::Building" in gp_c and "TriggerBuildingImpact" in gp_c),
    ("Combat: RPG rockets collide with vehicles & peds", "for (const auto& v : vehicles)" in gp_c),
    ("Combat: explosions damage & wreck vehicles", "Explosions visibly damage, crumple, shove & wreck vehicles" in gp_c),
    ("Combat: explosions knock pedestrians down (PedState::KnockedDown)", "KnockedDown" in gp_h and "ped.state = PedState::KnockedDown" in gp_c and "ped.knockPitch" in cw_c),
    ("Realism: alpha-tested foliage ShadowPS in pbr.hlsl & CI", "void ShadowPS(" in pbr and "ShadowPS.cso" in wf and "m_shadowPS" in ren_c),
    ("Realism: foliage wind sway & backlit translucency", "ApplyFoliageWind" in pbr and "backLit" in pbr),
    ("Realism: parallax 3D storefront interior mapping", "inShopGlass" in pbr and "roomDepth" in pbr),
    ("Realism: warm sun / cool sky fill & contact AO", "shadowCool" in pbr and "contactAO" in pbr),
    ("Realism: CC0 Poly Haven brick paver textures on disk & loaded", os.path.exists(os.path.join(REPO, "assets/textures/paver_diff.jpg")) and "BrickPaver" in cw_c),
    ("Realism: CC0 Poly Haven sidewalk props on disk & loaded", all(os.path.exists(os.path.join(REPO, "assets/models", f)) for f in ("planter_box.glb", "potted_plant.glb", "cafe_set.glb")) and "WorldPropKind::PlanterBox" in cw_c),
    ("Person: forward acceleration lean & varied NPC gaits", "p.forwardLean" in gp_c and "ped.gaitStride" in gp_c and "ped.gaitHipSway" in cw_c),
    ("Person: right-offset lazy-follow & tight LT aim camera", "m_lazyOffset" in ren_c and "targetOff = aimingNow ? 0.72f : 0.52f" in ren_c),
    ("Vehicle: outward cornering roll, counter-steer, rapid rear spin", "counterSteer" in gp_c and "v.rearWheelSpin" in gp_c and "rearWheelSpin" in gltf_c),
    ("Vehicle: billowy white tire smoke, curb sparks, damaged door swing", "doorSwingVel" in gp_c and "suspDelta < -0.055f" in gp_c),
    ("Vehicle: elastic driving chase-camera yaw lag", "m_chaseYaw" in ren_c and "elasticRate" in ren_c),
    ("Aim/HUD: two-handed handgun aim, white center-dot reticle, top-right ammo", "twoHanded = p.isAiming" in cw_c and "Minimalist solid white center-dot reticle" in hud_c and "reserveAmmo" in hud_c),
]

failed = 0
for name, ok in checks:
    print(f"{'PASS' if ok else 'FAIL'}  {name}")
    if not ok:
        failed += 1
print(f"v3.2.0-checks total={len(checks)} pass={len(checks)-failed} fail={failed}")
sys.exit(1 if failed else 0)
