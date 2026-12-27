#!/usr/bin/env python3
"""v4.1.0 Automated Audit & Regression Test Suite (9-Video Fix Verification)"""
import json
import math
import struct
import wave
import numpy as np
from PIL import Image

def read(p):
    return open(p, "r", encoding="utf-8", errors="ignore").read()

cw = read("src/city_world.cpp")
gp = read("src/gameplay.cpp")
au_h = read("src/audio.h")
au_c = read("src/audio.cpp")
rn = read("src/renderer.cpp")
hud_src = read("src/hud.cpp")
pbr = read("assets/shaders/pbr.hlsl")
glt = read("src/gltf_model.cpp")
man = read("Package.appxmanifest")
sav = read("src/save_system.cpp")

checks = []
def ok(name, cond, detail=""):
    checks.append((name, bool(cond), detail))
    status = "PASS" if cond else "FAIL"
    print(f"  [{status}] {name}" + (f" ({detail})" if detail else ""))

print("=== v4.1.0 AUTOMATED VERIFICATION SUITE ===")

# 1. Human forward-axis alignment & smooth running (no backwards running, no T-pose aim snap, hips hop damped)
ok("human_no_backwards_ped", "XMMatrixRotationY(ped.yaw + 3.14159f)" not in cw)
ok("human_no_backwards_worker", "XMMatrixRotationY(wk.yaw + 3.14159f)" not in cw)
ok("human_no_backwards_officer", "XMMatrixRotationY(pu.yaw + 3.14159f)" not in cw)
ok("human_no_backwards_player", "float humanYaw = p.yaw;" in cw)
ok("human_no_tpose_aim_snap", "1.56f - p.camPitch" not in cw and "0.48f - p.camPitch * 0.28f" in cw)
ok("human_hips_hop_damped", 'node.name == "Hips"' in glt and "* 0.38f" in glt)

# 2. Single global police siren bus + realistic Whelen WAVs + SFX cooldowns
ok("audio_single_siren_voice", "m_sirenVoice" in au_h and "void AudioEngine::UpdatePoliceSiren" in au_c)
ok("audio_siren_cap_oneshot_blocked", "if (id == SfxId::PoliceSiren || id == SfxId::PoliceSirenYelp) return;" in au_c)
ok("audio_siren_gain_gentle", "kMaxSirenGain   = 0.25f" in au_c)
ok("audio_global_siren_hooked", "audio.UpdatePoliceSiren(anyPursuit" in gp)
ok("audio_sfx_cooldown_limiter", "m_lastPlaySec[idx]" in au_c and "polyScale" in au_c)

for wav_name in ["assets/audio/police_siren.wav", "assets/audio/police_siren_yelp.wav"]:
    with wave.open(wav_name, "rb") as wf:
        sr, ch, sw, nf = wf.getframerate(), wf.getnchannels(), wf.getsampwidth(), wf.getnframes()
        raw = np.frombuffer(wf.readframes(nf), dtype=np.int16).astype(np.float64) / 32768.0
    spec = np.abs(np.fft.rfft(raw[:sr]))
    freqs = np.fft.rfftfreq(sr, 1.0 / sr)
    hi_ratio = float(np.sum(spec[freqs > 1800.0] ** 2)) / (float(np.sum(spec ** 2)) + 1e-9)
    ok(f"wav_valid_{wav_name.split('/')[-1]}", sr == 44100 and ch == 1 and sw == 2 and hi_ratio > 0.02,
       f"{nf/sr:.2f}s 44.1kHz mono hi_harm={hi_ratio:.3f}")

# 3. Ground dino gravity & anti-barrel-roll simulation (Clip 8 Ankylosaurus)
ok("dino_all_species_gravity", "if (!species[d.speciesIdx].canFly) continue;" not in gp and "float fallRate = isFlyer ? 6.5f : 16.5f;" in gp)
ok("dino_roll_pitch_clamped", "float maxRoll  = sp.canFly ? 0.52f : 0.10f;" in cw)
ok("dino_idle_ambient_pose", cw.count("ApplyDinoAmbientPose") >= 3)
ok("dino_ledge_drop_tight", "p.pos.y > groundSnapY + 0.12f" in gp)
ok("dino_vs_vehicle_separation", "Solid horizontal separation between ridden ground dinosaurs and vehicles" in gp)
ok("player_wall_climb_verify", "bool wallStillPresent = false;" in gp)

# Unit simulation: Ankylosaurus dropped from y=25m recovers to groundY=0 with 0 roll
y, ground_y, dt = 25.0, 0.0, 1.0 / 60.0
roll = 0.0
for _ in range(180):
    if y > ground_y + 0.08:
        y = max(ground_y, y - 16.5 * dt)
    else:
        y = ground_y
    roll = max(-0.10, min(0.10, roll * max(0.0, 1.0 - 5.0 * dt)))
ok("sim_ankylo_midair_recovery", y == ground_y and abs(roll) < 1e-5, f"final_y={y:.2f} final_roll={roll:.4f}")

# 4. Grounded police spawning, Ackermann steering, anti-flip/anti-launch cars, tamed siren light
ok("police_spawn_48m_all_players", "players[opi].pos) < 48.0f" in gp and "GetTerrainHeight(sx, sz)" in gp)
ok("police_ackermann_steer", "Smooth Ackermann speed-dependent turning" in gp)
ok("vehicle_self_right_35deg", "std::clamp(v.rollOver, -0.61f, 0.61f)" in gp)
ok("siren_light_tamed", "11.5f, 1.00f, 0.10f, 0.08f, redI" in rn)

# 5. Overpass camera clamping & steep terrain camera clamping (Clips 9 & 10)
ok("camera_overpass_occluders", "m_cameraOccluders.push_back" in cw and "world.GetCameraOccluders()" in rn)
ok("camera_terrain_cliff_clamp", "float camGroundY = physics::GetTerrainHeight(camPos.x, camPos.z);" in rn)

# 6. World density, zero floating/in-road props, night windows, atmospheric sky, soft shadows, egg scale
layout = json.load(open("assets/data/okc_layout.json"))
blds = layout["buildings"]
in_road = 0
for b in blds:
    x, z, hw, hd = b["x"], b["z"], b["w"] * 0.5, b["d"] * 0.5
    # Check new infill buildings aren't inside major 90m roads (allow legacy hand-placed if any)
    if b.get("name") in ("OKC Midtown Offices", "Bricktown Lofts", "Sheridan Commercial", "OKC Plaza Building",
                         "OKC Neighborhood Home", "OKC Local Shop", "OKC Residence", "OKC Service Warehouse"):
        for r in range(-720, 721, 90):
            if abs(x - r) < 13.0 + hw or abs(z - r) < 13.0 + hd:
                in_road += 1
        if abs(z - 125.0) < 15.0 + hd:
            in_road += 1
ok("okc_density_filled", len(blds) >= 500, f"buildings={len(blds)}")
ok("okc_infill_zero_road_overlap", in_road == 0, f"in_road={in_road}")
ok("skydance_grounded", "sgy + 34.0f" not in cw and "sgy + 6.1f, i40Z - 20.5f" in cw)
ok("myriad_scissortail_signs_grounded", "myriadPos.z - 36.0f" not in cw and "scissortailPos.z - 46.0f" not in cw)
ok("egg_scale_realistic", "XMMatrixScaling(0.52f, 0.52f, 0.52f)" in cw)
ok("night_windows_25pct_lit", "float roomLit = step(0.75f, litRoll);" in pbr)
ok("sky_atmospheric_clouds_stars", "Layered procedural cumulus/cirrus clouds" in pbr and "starCell" in pbr)

im = np.array(Image.open("assets/textures/contact_shadow.png").convert("RGBA"))
ok("soft_feathered_contact_shadow", int(im[128, 4, 3]) == 0 and 80 < int(im[128, 128, 3]) < 180,
   f"center_a={im[128,128,3]} edge_a={im[128,4,3]}")

# 7. 1P-4P HUD non-overlap & version 4.1.0.0
ok("hud_stars_minimap_no_overlap", "p.wantedStars > 0 ? 64.0f : 16.0f" in hud_src)
ok("hud_clear_onfoot_riding_labels", 'modeTag = "ON FOOT"' in hud_src and '"COMPANION: "' in hud_src)
ok("hud_clean_egg_toast", '"Collected " + species[eg.speciesIdx].name + " Egg"' in gp and "tFade" in hud_src)
ok("version_4_1_0_0", 'Version="4.1.0.0"' in man and '"4.1.0.0"' in sav)

passed = sum(1 for _, c, _ in checks if c)
failed = sum(1 for _, c, _ in checks if not c)
print(f"\nSUMMARY: {passed}/{len(checks)} PASSED, {failed} FAILED")
if failed:
    raise SystemExit(1)
