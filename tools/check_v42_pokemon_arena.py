#!/usr/bin/env python3
"""v4.2.0 Pokemon-Style Dinosaur Arena Battle checks (local, no CI)."""
import json, os, re, struct, subprocess, hashlib, glob
from collections import Counter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
fails = []
def ok(name, cond, detail=""):
    print(("  [PASS] " if cond else "  [FAIL] ") + name + ((" (" + detail + ")") if detail else ""))
    if not cond: fails.append(name)

def rd(p): return open(os.path.join(ROOT, p), encoding="utf-8", errors="replace").read()

print("=== v4.2.0 POKEMON-STYLE DINO ARENA ===")
gh = rd("src/gameplay.h"); gc = rd("src/gameplay.cpp"); cw = rd("src/city_world.cpp"); cwh = rd("src/city_world.h")
hud = rd("src/hud.cpp"); rr = rd("src/renderer.cpp"); sv = rd("src/save_system.cpp")

shim = "/tmp/winshim"
if os.path.isdir(shim):
    def errs(srcroot, f):
        out = subprocess.run(["clang++", "-std=c++20", "-fsyntax-only", "-ferror-limit=0", "-I"+shim, "-I"+os.path.join(srcroot,"src"), "-I"+os.path.join(ROOT,"third_party"), os.path.join(srcroot,"src",f)], capture_output=True, text=True).stderr
        return sorted(re.sub(r"^[^:]*:\d+:\d+: ", "", l) for l in out.splitlines() if "error:" in l)
    base = "/workspace/v42-arena/backup"
    for f in ["gameplay.cpp", "city_world.cpp", "hud.cpp", "renderer.cpp", "save_system.cpp"]:
        cur = errs(ROOT, f)
        b = errs(base, f)
        extra = Counter(cur) - Counter(b)
        ok("clang_syntax_" + f, not extra, ("new errors: %s" % dict(extra)) if extra else "no new errors vs pre-change baseline (shim-header noise only)")
else:
    print("  [INFO] /tmp/winshim not present; skipped clang syntax check")

for f in ["src/gameplay.cpp", "src/gameplay.h", "src/city_world.cpp", "src/hud.cpp", "src/renderer.cpp", "src/save_system.cpp"]:
    t2 = re.sub(r"//.*", "", rd(f))
    ok("brace_balance_" + os.path.basename(f), t2.count("{") == t2.count("}"), "%d vs %d" % (t2.count("{"), t2.count("}")))

ok("mode_select_menu_enum", "ArenaModeSelect" in gh and "TrainerPrep" in gh and "PokemonBattle" in gh)
ok("entry_opens_mode_select", gc.count("OpenArenaModeSelect(p, audio)") >= 3, str(gc.count("OpenArenaModeSelect(p, audio)")))
ok("classic_setup_menu_intact", "BATTLE ARENA - PICK MODE & FIGHT!" in hud and "StartOrJoinInstancedArena(p, MAX_LOCAL_PLAYERS, audio);" in gc)
ok("classic_menu_reachable_from_selector", "p.menu = MenuMode::ArenaSetup;" in gc)
ok("trainer_prep_rows", "DINO TRAINER PREP / LOADOUT" in hud)
ok("four_move_bar", "PHYSICAL ATTACK" in hud and "GUARD / POWER UP" in hud and "X: SWITCH DINO" in hud)
ok("pvp_and_rival", "pk.pvp = trainers.size() >= 2;" in gc and "PkRivalName" in gc)

data = json.load(open(os.path.join(ROOT, "assets/data/pokemon_arena.json")))
pl = data["platforms"]
cx = pl["arenaInstanceCenter"][0]; R = pl["arenaRadius"]
wx = pl["west"]["center"][0]; ex = pl["east"]["center"][0]
hx = pl["west"]["halfX"]; hz = pl["west"]["halfZ"]
ok("platforms_opposite_sides", abs((cx - wx) - (ex - cx)) < 0.01 and wx < cx < ex, "west %s, east %s" % (wx, ex))
ok("platforms_inside_arena_radius", max(abs(wx - cx), abs(ex - cx)) + hx < R, "outer edge %.1f < %s" % (abs(wx-cx)+hx, R))
ok("platforms_clear_center_floor", abs(wx - cx) - hx > 20.0, "inner edge %.1f m from center" % (abs(wx-cx)-hx))
eg = pl["exitGate"]
ok("platforms_clear_south_exit_gate", abs(eg[2] - pl["west"]["center"][2]) > hz + 6.0)
ok("platforms_raised", pl["west"]["deckY"] >= 3.5)
ok("platforms_only_in_pokemon_battle", "if (!gp.pk.active) return;" in cw and "DrawPokemonArenaBattle" in cwh)
ok("platform_stairs_railings_lights", "Stairway on the outer side" in cw and "Railings on the arena-facing edge" in cw and "Stadium light poles" in cw)
ok("battle_camera_frames_platforms", "gp.pk.active && p.pkInBattle" in rr)
dwx = pl["dinoFloorWest"][0]; dex = pl["dinoFloorEast"][0]
ok("dinos_face_off_between_platforms", wx + hx < dwx < cx < dex < ex - hx)

species = json.load(open(os.path.join(ROOT, "assets/data/dinosaurs.json")))["species"]
missing = []
for s in species:
    mk = os.path.splitext(os.path.basename(s["model"]))[0]
    for t in (1, 2, 3):
        p = os.path.join(ROOT, "assets/models", "dino_armor_%s_t%d.glb" % (mk, t))
        if not os.path.exists(p): missing.append(os.path.basename(p))
ok("armor_models_cover_all_15_species", not missing, ("missing: " + ",".join(missing)) if missing else "%d species x 3 tiers" % len(species))
def bounds(p):
    # World-space bounds: apply glTF node transforms (some dino models carry a
    # Norm_* parent node with translation/scale, so raw accessor bounds differ).
    b = open(p, "rb").read(); l = struct.unpack("<I", b[12:16])[0]; j = json.loads(b[20:20+l])
    nodes = j.get("nodes", [])
    parent = {}
    for i, n in enumerate(nodes):
        for c in n.get("children", []):
            parent[c] = i
    def mul(A, B):
        return [[sum(A[r][k] * B[k][c] for k in range(4)) for c in range(4)] for r in range(4)]
    def local(n):
        if "matrix" in n:
            m = n["matrix"]
            return [[m[c * 4 + r] for c in range(4)] for r in range(4)]
        tx, ty, tz = n.get("translation", [0, 0, 0])
        x, y, z, w = n.get("rotation", [0, 0, 0, 1])
        sx, sy, sz = n.get("scale", [1, 1, 1])
        R = [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
             [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
             [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]
        S = [sx, sy, sz]
        M = [[R[r][c] * S[c] for c in range(3)] + [[tx, ty, tz][r]] for r in range(3)]
        M.append([0, 0, 0, 1])
        return M
    def world(i):
        M = local(nodes[i])
        while i in parent:
            i = parent[i]
            M = mul(local(nodes[i]), M)
        return M
    mn = [1e9]*3; mx = [-1e9]*3
    mesh_nodes = [(i, n["mesh"]) for i, n in enumerate(nodes) if "mesh" in n]
    if not mesh_nodes:
        mesh_nodes = [(None, mi) for mi in range(len(j["meshes"]))]
    for ni, mi in mesh_nodes:
        M = world(ni) if ni is not None else [[1 if r == c else 0 for c in range(4)] for r in range(4)]
        for pr in j["meshes"][mi]["primitives"]:
            a = j["accessors"][pr["attributes"]["POSITION"]]
            for cx in (a["min"][0], a["max"][0]):
                for cy in (a["min"][1], a["max"][1]):
                    for cz in (a["min"][2], a["max"][2]):
                        v = [cx, cy, cz, 1]
                        for i in range(3):
                            wv = sum(M[i][k] * v[k] for k in range(4))
                            mn[i] = min(mn[i], wv); mx[i] = max(mx[i], wv)
    return mn, mx, j
bad = []
for s in species:
    mk = os.path.splitext(os.path.basename(s["model"]))[0]
    dmn, dmx, _ = bounds(os.path.join(ROOT, "assets", s["model"]))
    for t in (1, 2, 3):
        p = os.path.join(ROOT, "assets/models", "dino_armor_%s_t%d.glb" % (mk, t))
        if not os.path.exists(p): continue
        mn, mx, j = bounds(p)
        if mn[1] < -0.05 or mx[0] > dmx[0] + 0.6 or mn[0] < dmn[0] - 0.6 or mx[2] > dmx[2] + 0.6 or mn[2] < dmn[2] - 0.6:
            bad.append(os.path.basename(p))
        if not j.get("images"): bad.append(os.path.basename(p) + " (no texture)")
ok("armor_fitted_within_dino_bounds_and_textured", not bad, ",".join(bad))
ok("armor_drawn_with_dino_transform", "it->second->Draw(ctx, objectCB, boneCB, w," in cw)
ok("mounted_weapons_drawn", "Dino-mounted weapon on the armored back" in cw)
ok("weapon_projectile_fx", "pk.proj.active" in cw and "PkProjectile" in gh)
ok("armor_tiers_four", len(data["armorTiers"]) == 4 and len(data["mountedWeapons"]) == 4)

for fld in data["saveFields"]:
    ok("save_field_" + fld, ('"' + fld + '"') in sv)

man = json.load(open(os.path.join(ROOT, "content-manifest.json")))
mp = {f["path"]: f for f in man["files"]}
need = ["data/pokemon_arena.json"] + sorted(os.path.relpath(p, os.path.join(ROOT, "assets")) for p in glob.glob(os.path.join(ROOT, "assets/models/dino_armor_*.glb")))
miss = [n for n in need if n not in mp]
ok("manifest_lists_new_files", not miss, ",".join(miss))
badhash = []
for n in need:
    if n in mp:
        b = open(os.path.join(ROOT, "assets", n), "rb").read()
        if hashlib.sha256(b).hexdigest() != mp[n]["sha256"] or len(b) != mp[n]["size"]: badhash.append(n)
ok("manifest_hashes_match", not badhash, ",".join(badhash))
stale = []
for n, f in mp.items():
    p = os.path.join(ROOT, "assets", n)
    if os.path.exists(p):
        b = open(p, "rb").read()
        if hashlib.sha256(b).hexdigest() != f["sha256"]: stale.append(n)
ok("manifest_all_hashes_current", not stale, ",".join(stale))

ok("companion_stance_tag_right_aligned", "compTag" in hud and "compAvail - tagW" in hud)
ok("v42_citizens_preserved", "m_citizenModels[6]" in cwh and all(os.path.exists(os.path.join(ROOT, "assets/models", c)) for c in ["citizen_male_casual_01.glb", "officer_male_police_01.glb"]))

print()
print("SUMMARY: " + ("ALL PASSED" if not fails else "%d FAILED: " % len(fails) + ", ".join(fails)))
