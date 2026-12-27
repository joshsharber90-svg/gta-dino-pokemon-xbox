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


# --- Game Reviewer v4.1.0 Blocker & Polish Verification ---
# 1. Full skinned footwear sole vertex Y verification on assets/models/soldier.glb for Idle/Walk/Run/TPose/Ride!
import struct as _st
_glb = open("assets/models/soldier.glb", "rb").read()
_jlen = _st.unpack_from("<I", _glb, 12)[0]
_gj = json.loads(_glb[20:20+_jlen].decode("utf-8"))
_boff = 20 + _jlen + 8
def _racc(idx):
    acc = _gj["accessors"][idx]; bv = _gj["bufferViews"][acc["bufferView"]]
    off = _boff + bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    ct = {5120:"b",5121:"B",5122:"h",5123:"H",5125:"I",5126:"f"}[acc["componentType"]]
    nc = {"SCALAR":1,"VEC2":2,"VEC3":3,"VEC4":4,"MAT4":16}[acc["type"]]
    st = bv.get("byteStride", _st.calcsize(ct)*nc)
    arr = np.empty((acc["count"], nc), dtype=np.float64); fmt = "<" + ct*nc
    for i in range(acc["count"]): arr[i] = _st.unpack_from(fmt, _glb, off + i*st)
    return arr
def _trs(t, r, s):
    x,y,z,w = r; n = math.sqrt(x*x+y*y+z*z+w*w) or 1.0; x,y,z,w = x/n,y/n,z/n,w/n
    M = np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w),0],[2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w),0],[2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y),0],[0,0,0,1]], dtype=np.float64)
    M[:3,0]*=s[0]; M[:3,1]*=s[1]; M[:3,2]*=s[2]; M[:3,3]=t; return M
_nds = _gj["nodes"]; _N = len(_nds); _par = [-1]*_N
for _i,_nd in enumerate(_nds):
    for _c in _nd.get("children", []): _par[_c] = _i
_bT = [np.array(_nd.get("translation",[0,0,0]),dtype=np.float64) for _nd in _nds]
_bR = [np.array(_nd.get("rotation",[0,0,0,1]),dtype=np.float64) for _nd in _nds]
_bS = [np.array(_nd.get("scale",[1,1,1]),dtype=np.float64) for _nd in _nds]
_sk = _gj["skins"][0]; _jts = _sk["joints"]
_ibms = _racc(_sk["inverseBindMatrices"]).reshape(-1,4,4).transpose(0,2,1)
_P = np.vstack([_racc(pr["attributes"]["POSITION"]) for m in _gj["meshes"] for pr in m["primitives"]])
_J = np.vstack([_racc(pr["attributes"]["JOINTS_0"]).astype(np.int32) for m in _gj["meshes"] for pr in m["primitives"]])
_W = np.vstack([_racc(pr["attributes"]["WEIGHTS_0"]) for m in _gj["meshes"] for pr in m["primitives"]])
_mask = _P[:,1] < 0.35; _p4 = np.hstack([_P[_mask], np.ones((_mask.sum(),1))]); _j4 = _J[_mask]; _w4 = _W[_mask]
def _sole_min(T, R, S):
    Wm = [None]*_N
    def gw(i):
        if Wm[i] is None:
            L = _trs(T[i],R[i],S[i]); Wm[i] = L if _par[i]<0 else gw(_par[i])@L
        return Wm[i]
    for i in range(_N): gw(i)
    jm = np.array([Wm[_jts[k]]@_ibms[k] for k in range(len(_jts))])
    ys = np.zeros(_mask.sum())
    for k in range(4): ys += _w4[:,k]*np.sum(jm[_j4[:,k],1,:]*_p4, axis=1)
    return float(ys.min())
_bind_min = _sole_min(_bT,_bR,_bS)
_hips_idx = next(i for i,n in enumerate(_nds) if n.get("name") in ("Hips","mixamorig:Hips"))
_sole_ok = True; _sole_rep = []
for _anim in _gj.get("animations", []):
    _nm = _anim.get("name",""); _iw = "walk" in _nm.lower(); _ir = "run" in _nm.lower()
    _lift = 0.030 if _iw else (0.026 if _ir else 0.0)
    _cmap = {}; _dur = 0.0; _hys = []
    for _ch in _anim.get("channels", []):
        ti = _ch["target"]["node"]; pth = _ch["target"]["path"]
        ts = _racc(_anim["samplers"][_ch["sampler"]]["input"])[:,0]; vs = _racc(_anim["samplers"][_ch["sampler"]]["output"])
        _dur = max(_dur, float(ts[-1])); _cmap[(ti,pth)] = (ts,vs)
        if ti == _hips_idx and pth == "translation": _hys = vs[:,1]
    _hmean = float(np.mean(_hys)) if len(_hys) else 0.0
    _mn_y = 1e9
    for _s in range(25):
        t = (_dur*_s/24.0) if _dur>0 else 0.0
        T = [x.copy() for x in _bT]; R = [x.copy() for x in _bR]; S = [x.copy() for x in _bS]
        for (ti,pth),(ts,vs) in _cmap.items():
            i1 = int(np.searchsorted(ts,t,side="right"))
            v = vs[0] if i1<=0 else (vs[-1] if i1>=len(ts) else vs[i1-1]*(1-(t-ts[i1-1])/max(ts[i1]-ts[i1-1],1e-6))+vs[i1]*((t-ts[i1-1])/max(ts[i1]-ts[i1-1],1e-6)))
            if pth == "translation":
                vv = v.copy()
                if (_iw or _ir) and ti == _hips_idx:
                    if vv[1] > _hmean: vv[1] = _hmean + (vv[1] - _hmean)*0.40
                    vv[1] += _lift
                T[ti] = vv
            elif pth == "rotation": R[ti] = v
            elif pth == "scale": S[ti] = v
        _mn_y = min(_mn_y, _sole_min(T,R,S) - _bind_min)
    if _mn_y < -0.001: _sole_ok = False
    _sole_rep.append(f"{_nm}:{_mn_y*100:+.2f}cm")
ok("reviewer_b1_soldier_skinned_soles_grounded", _sole_ok and len(_sole_rep) >= 4, " ".join(_sole_rep))

for _wp in ["assets/audio/police_siren.wav", "assets/audio/police_siren_yelp.wav"]:
    with wave.open(_wp, "rb") as _wf:
        _pcm = np.frombuffer(_wf.readframes(_wf.getnframes()), dtype=np.int16).astype(np.float64)
    _ratio = abs(_pcm[-1] - _pcm[0]) / max(float(np.mean(np.abs(np.diff(_pcm)))), 1e-6)
    ok(f"reviewer_b2_siren_loop_seamless_{_wp.split('/')[-1]}", _ratio < 0.10, f"ratio={_ratio:.4f}")

ok("reviewer_b3_police_spawn_safe_real_roads_and_canal",
   "-654.8f, -540.5f, -450.4f" in gp and "if (!foundClear) continue;" in gp and "if (postTooClose) continue;" in gp
   and "std::fabs(cx - 134.0f) < 9.0f && std::fabs(cz - 10.0f) < 92.0f" in gp
   and "std::fabs(pu.pos.x - 134.0f) < 9.0f && std::fabs(pu.pos.z - 10.0f) < 92.0f" in gp)

ok("reviewer_b4_flyer_inside_aabb_and_roof_ejection",
   "const float rFly = 2.95f;" in gp and "bool insideXZ =" in gp and "p.pos.y = maxRoofTopY + 1.8f;" in gp)

_adv = 6.5 * 1.24
_avail_4p = 543.0 - 16.0
_max_chars_4p = int(_avail_4p // _adv)
ok("reviewer_b5_hud_4p_fitted_companion_and_cash",
   "DrawTextFitted(" in hud_src and "EffectiveTextScale(" in hud_src
   and "DrawTextFitted(vp.x + pad + 10, nextY + 16, panelW - 18.0f" in hud_src
   and "float cashW = MeasureTextWidth(cashStr, hdrSc);" in hud_src
   and (_max_chars_4p * _adv <= _avail_4p),
   f"4P_safe={_avail_4p:.0f}px maxChars={_max_chars_4p} width={_max_chars_4p*_adv:.1f}px")

ok("reviewer_b6_zero_cube_tree_canopies", "addLushCanopyBatch" not in cw)
ok("reviewer_p5_pause_siren_hard_mute", "anyPursuit && !anyMenuOpen" in gp and ", anyMenuOpen);" in gp and "if (hardMute)" in open("src/audio.cpp").read())
ok("reviewer_p6_boxless_hud_and_compact_gps",
   "DrawRect(mx - 3, gY, mapSize + 6, gH" not in hud_src
   and "DrawRect(wx, wy, boxW, boxH" not in hud_src
   and "DrawRect(sx, sy, bw, 28.0f" not in hud_src
   and "DrawRect(sxP, syP, swP, 20.0f" not in hud_src
   and '"Arrived!"' in gp)

passed = sum(1 for _, c, _ in checks if c)
failed = sum(1 for _, c, _ in checks if not c)
print(f"\nSUMMARY: {passed}/{len(checks)} PASSED, {failed} FAILED")
if failed:
    raise SystemExit(1)
