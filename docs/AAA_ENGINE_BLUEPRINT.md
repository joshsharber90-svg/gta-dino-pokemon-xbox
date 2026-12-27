# GTA Dinosaur Pokemon — AAA Engine & Design Blueprint (v3.4.0 → v4.0.0)

> **Target Platform:** Xbox Series S (UWP DirectX 11, Feature Level 11_1)  
> **Performance Target:** 1080p 60 FPS (1P–4P Split-Screen)  
> **Hardware Budget:** 5 GB Dev Mode RAM · 2 GB GitHub Release MSIX limit  
> **Current Baseline (`v3.3.0`, commit `7c0e22a`):** 21,690 LOC across 28 C++/HLSL files · 47 MB MSIX (`assets/` = 68 MB: 56 MB models, 12 MB textures, 424 KB audio, 116 KB data)

---

## Executive Summary & Hardware Headroom

Our current `v3.3.0` Xbox build uses only **2.4% of the 2 GB package budget** (47 MB MSIX) and a small fraction of Xbox Series S's **5 GB Dev Mode RAM** (~380 MB estimated working set). Meanwhile, the codebase has a solid DirectX 11 HDR foundation (`R16G16B16A16_FLOAT` render target, 2-cascade CSM, ACES filmic tone mapping, `CarDamageCB` mesh denting, XAudio2), but several core subsystems are still arcade-grade:

| Resource / Subsystem | v3.3.0 Baseline | Xbox Series S Budget | Headroom / Gap |
|---|---|---|---|
| Packaged MSIX Size | 47 MB (49.2 MB raw) | 2,048 MB (2 GB GitHub Release) | **~2,000 MB free** (room for 4K BC7 PBR textures, real audio banks, full-detail glTFs) |
| Working RAM | ~380 MB est. | 5,120 MB (5 GB Dev Mode) | **>4.5 GB free** (room for IBL cubemaps, GTAO buffers, 44.1 kHz audio banks, LOD meshes) |
| Dynamic Lighting (`pbr.hlsl`) | 4 point lights (`gDynLightPosRad[4]`), no IBL cubemap, no SSAO | Clustered/tiled or 16–32 point lights + Prefiltered IBL + GTAO | Big leap in car paint, wet roads, and grounded contact shadows |
| Building Windows (`pbr.hlsl`) | Procedural 2D pane/blind color (`surfaceType == 5`) | Cubemap / Parallax **Interior Mapping** | Zero extra geometry, photorealistic 3D rooms at night & day |
| Collision (`physics.cpp`) | 368 LOC; brute-force $O(N^2)$ ped/veh loops + linear `AABB` scans | **Spatial Hash Grid** + Capsule/OBB/Multi-Sphere + **ORCA** | Eliminates tangling, rooftop spasms, pile-ups, and split-screen CPU spikes |
| Vehicle Physics (`gameplay.cpp`) | Single-point `VehTune` + yaw/speed heuristic | **4-Wheel Raycast Suspension** + **Pacejka** slip curves | Real body roll, brake dive, wet-asphalt hydroplaning, PIT maneuvers |
| Audio (`audio.cpp`) | 424 KB total; 22,050 Hz procedural PCM | 44,100 Hz layered RPM engines, Doppler sirens, foley | Instant AAA weight and immersion |

---

## Pillar 1: Photorealistic Graphics on Xbox Series S (DX11)

### 1.1 Split-Sum Image-Based Lighting (IBL) + Clearcoat Car Paint
- **Current gap:** `pbr.hlsl` samples a single 2D equirectangular sky (`gSkyEquirect`) without roughness-convolved mip levels or a split-sum BRDF LUT. Metallic car paint and glass look flat or plasticky.
- **Upgrade (`renderer.cpp`, `pbr.hlsl`):**
  - Precompute or ship BC6H `.dds` **Irradiance Cubemap** (`32×32×6`) + **Prefiltered Specular Cubemap** (`256×256×6`, 6 mip levels mapped to `roughness * 5.0`) + **2D BRDF LUT** (`256×256 R16G16_FLOAT`) for day, sunset, overcast, and night sky states (blend two cubemaps smoothly during time-of-day transitions).
  - Add a **Clearcoat lobe** (`clearcoat = 1.0`, `clearcoatRoughness = 0.04`) on `Vehicle` materials so car hoods reflect streetlights, sirens, and sky crisply over metallic flake basecoats.
  - **4P Split-Screen Cost:** ~0.25 ms total (3 texture fetches per pixel).

### 1.2 Interior Mapping for Photorealistic 3D Building Windows
- **Current gap:** `pbr.hlsl` (`surfaceType == 5`) draws flat 2D procedural pane colors and blinds.
- **Upgrade (`pbr.hlsl`, `assets/textures/interiors/`):**
  - Implement **Cube-Space / Atlas Interior Mapping** (Joost van Dongen / Unity InteriorMapping ray-box intersection in tangent space). Each window tile casts a single view ray into a virtual 3D room box (`depth = 0.6–1.2`), sampling a `4×4` BC7 room-interior atlas (offices, apartments, retail lobbies, blinds, warm/cool lamps) hashed per floor and window column.
  - Layer exterior glass Fresnel (`F0 = 0.04`) reflecting the prefiltered sky/street cubemap on top of the interior room parallax.
  - **Cost:** Zero extra triangles, ~18 ALU instructions + 1 texture fetch per window pixel.

### 1.3 Wet-Road Rain PBR & Dynamic Siren/Headlight Reflections
- **Current gap:** `gWeatherParams.y` (wetness) exists in `FrameCB`, but roads lack puddle masks, rain ripples, and localized light reflections.
- **Upgrade (`pbr.hlsl`, `renderer.cpp`):**
  - Sample a world-space **Puddle Mask** (low-frequency noise + curb height bias). Inside puddles: clamp roughness to `0.03–0.08`, flatten normal toward `(0, 1, 0)`, add animated concentric **rain-ripple normal rings**, and darken wet asphalt albedo (`albedo *= lerp(1.0, 0.48, porosity * wetness)`).
  - Expand `gDynLightPosRad` from **4 → 24** lights (structured buffer `StructuredBuffer<PointLight>` at `t6`) so police lightbars (alternating red/blue), headlights, brake lights, muzzle flashes, and streetlights all produce crisp specular streaks across wet asphalt.
  - For 1P/2P, optionally enable **Half-Res Screen-Space Reflections (SSR)** on flat road pixels (`normal.y > 0.92 && wetness > 0.25`); in 4P split-screen, automatically fall back to cubemap + analytical lightbar reflections to lock 60 FPS.

### 1.4 Ground-Truth Ambient Occlusion (GTAO) & 3-Cascade Soft Shadows
- **Current gap:** Tires, shoes, curbs, and dinosaur feet lack grounded contact darkening; 2-cascade CSM stretches texels in 4P split-screen.
- **Upgrade (`renderer.cpp`, `post.hlsl`, `pbr.hlsl`):**
  - Add a **Half-Resolution GTAO Compute Pass** (`CS_5_0`, 2 slices × 3 steps + bilateral spatial denoise) reading the depth buffer (`m_depthSRV`) and outputting an `R8_UNORM` AO texture multiplied into indirect diffuse/specular in `CompositePS` or a deferred/forward-prepass slot. Cost: ~0.6 ms at 1080p.
  - Upgrade CSM (`renderer.cpp`) with **Rotated Poisson Disk 8-tap PCF** + receiver-plane depth bias (eliminates shadow acne on steep roofs and peter-panning under tires) and optional 3rd cascade (`0–22 m`, `22–85 m`, `85–260 m`) for 1P/2P.

### 1.5 Atmospheric Height Fog, Skyline Depth & GPU-Instanced Foliage
- **Upgrade (`pbr.hlsl`, `city_world.cpp`):**
  - Replace simple linear distance fog with **Exponential Height Fog + Mie Sun/Moon In-Scattering** so downtown OKC towers (Devon Tower, BancFirst, BOK Park Plaza) layer naturally into atmospheric haze.
  - Use `DrawIndexedInstanced` (`city_world.cpp`) for 3D grass tufts, curbs, streetlights, and distant LOD trees with 3-tier LOD crossfade (screen-door dither) so 4P split-screen stays under 1,200 draw calls per frame.

### 1.6 High-Resolution BC7 / BC5 Textures & CC0 Asset Pipeline
- **Upgrade (`assets/textures/`, `assets/models/`):**
  - Convert PNG/JPEG PBR sets to hardware-compressed **BC7 (albedo/ORM)** and **BC5 (normal maps)** `.dds` with full mipmaps (`texconv`). A 2048×2048 BC7 texture with mips is only **5.3 MB** — we can ship 60+ cinema-grade 2K–4K PBR texture sets (cracked asphalt, OKC red brick, brushed concrete, car interiors, dino scales) for ~350 MB total, still well under 2 GB.
  - Curated CC0 / open-licensed artist sources: **Poly Haven** (2K/4K PBR & HDRIs), **AmbientCG** (asphalt, brick, concrete, foliage), **Sketchfab CC0** (photoscanned cars, props, urban clutter), **Mixamo / Quaternius** (rigged humans & mocap clips).

---

## Pillar 2: Gameplay & Open-World Loop (GTA-Style Police Chases + Dinosaur Pokemon)

### 2.1 Multi-Tier 5-Star Wanted & Tactical Police Pursuit AI
- **Current gap (`gameplay.cpp`):** Police cruisers chase directly toward the player's position and collide as simple circles.
- **Upgrade (`gameplay.cpp`):**
  - **1 Star:** Local OKC patrol unit on foot/cruiser attempts visual lock and arrest (taser/non-lethal; `BUSTED` only on arrest, never on death).
  - **2 Stars:** 2–3 Police Interceptors assign tactical roles via a **Pursuit Coordinator**: *Lead Pursuer* (tailgating), *Flanker* (parallel lane overtake), and *Interceptor* (ahead on road graph).
  - **3 Stars:** **PIT Maneuver** execution (Flanker matches rear-quarter bumper offset and steers inward for 0.6 s), plus **Roadblocks** spawned 120 m ahead on the player's predicted road edge with cruiser barricades and spike strips (punctures tires → sparks + rim driving).
  - **4 Stars:** OKC SWAT BearCat vans + tactical officers taking cover behind doors.
  - **5 Stars:** **Police Helicopter** orbiting at 45 m altitude with volumetric ground searchlight cone, spotlight tracking, and radio callouts; escaping requires breaking line-of-sight outside the cone for 25 seconds (or ducking into a parking garage/alley).

### 2.2 Road-Graph A* Turn-by-Turn GPS & Clean Diegetic HUD
- **Upgrade (`city_world.cpp`, `hud.cpp`):**
  - Build a lightweight **Directed Road Graph** from `okc_layout.json` intersections (nodes = intersections, edges = lanes + speed limits + street names like *SE 83rd St*, *Reno Ave*, *Robinson Ave*, *I-240 Service Rd*).
  - Run fast **A* pathfinding** (<0.1 ms) whenever a mission waypoint or player pin is set; render a glowing **blue GPS route polyline** on the minimap plus a clean upcoming turn cue (`Turn Right · 150 ft · Reno Ave`).
  - Auto-scale HUD density by player count (minimalist corner cluster in 4P split-screen).

### 2.3 Deep Dinosaur-Pokemon Synergy Loop
- **Biome Territories:** Assign distinct wild spawn ecologies across OKC — Raptors & Dilophosaurs in **Auto Alley / Industrial SE 83rd**, Triceratops & Ankylosaurs in **Scissortail Park**, Pteranodons & Quetzalcoatlus nesting atop **Downtown / Devon Tower**, Spinosaurus along the **Bricktown Canal / Oklahoma River**.
- **Taming & Synergy:** Weakening a wild dino below 30% HP or feeding preferred bait raises capture rate; each dino brings an active **Field Ability** (T-Rex *Roar* scatters roadblocks, Triceratops *Charge* smashes barricades, Pteranodon *Air-Lift* rescues co-op teammates from 4-star heat, Velociraptor *Pack Scent* highlights rare eggs/crates).
- **Evolution & Co-op Heists:** Bond XP + Dino Care unlock visual/stat evolutions (Juvenile → Alpha → Apex) and 1–4P split-screen turf defense / convoy heist events.

---

## Pillar 3: 5-Chapter Oklahoma City Storyline (Co-Op Ready, Fun for Josh & Kids)

A cohesive, drop-in 1–4P campaign anchored in real Oklahoma City landmarks (replacing generic fetch chapters in `assets/data/quests.json`):

| Ch | Title | OKC Landmark | Core Gameplay Beat | Boss / Climax |
|---|---|---|---|---|
| **1** | **Shop Floor Breakout** | **WD Distributing / SE 83rd St** | A rogue cryo-truck overturns near SE 83rd St. Rescue a hatchling Raptor, learn driving, Dino Care, and fend off Syndicate scouts. | Escape first 2-star patrol & reach home garage |
| **2** | **Canal Stampede** | **Bricktown & Canal** | Track wild Triceratops and Spinosaurus loose along the Bricktown Canal; tame a heavyweight mount while dodging tourists & news choppers. | Smash through a Syndicate transport blockade |
| **3** | **Park Under Siege** | **Scissortail Park & Myriad Gardens** | Defend the park's dino sanctuary in 1–4P co-op waves; unlock Pteranodon aerial taming and rooftop landing pads. | Sky chase against a Syndicate cargo drone |
| **4** | **Auto Alley Heist** | **Auto Alley & Midtown** | Steal the Syndicate's prototype armored Muscle Car & DNA stabilizer; triggers a full 4-star rain-slicked GTA police chase with PIT maneuvers and roadblocks. | Lose the police helicopter via downtown parking deck |
| **5** | **Apex Over Devon** | **Downtown OKC / Devon Tower** | Ascend downtown with your full dino squad (ground + air co-op) to shut down the rogue Helix-OKC lab and tame or defeat the Apex T-Rex. | Rooftop & street multi-stage finale + Free-Roam Endgame unlock |

---

## Pillar 4: Vehicle, Character & Dinosaur Physics

### 4.1 4-Wheel Raycast Suspension + Pacejka Arcade-Sim Tire Model
- **Current gap (`gameplay.cpp`):** Vehicles use a single center-point velocity/yaw model (`VehTune`) with visual pitch/roll heuristics; cars slide across curbs and lack true weight transfer.
- **Upgrade (`physics.cpp`, `gameplay.cpp`):**
  - Cast **4 downward wheel rays** from each corner mount (`FL, FR, RL, RR`). Compute spring-damper force per wheel: `F_susp = k * compression - c * compressionVel`.
  - Apply **Simplified Pacejka Magic Formula** per wheel: `F_lat = D * sin(C * atan(B * slipAngle))`, scaled by surface grip (`dry asphalt = 1.05`, `wet rain = 0.78`, `puddle = 0.62`, `grass/dirt = 0.68`).
  - Add **handbrake rear-grip drop** (`0.45×`) + subtle **countersteer assist** so drifting through OKC corners feels immediately heroic on an Xbox thumbstick.
  - Real weight transfer automatically produces **nose dive under braking**, **rear squat on launch**, **body roll in corners**, and **airborne nose pitch** off ramps.

### 4.2 Vehicle Damage, Glass Shatter, Sparks & Persistent Skidmarks
- Hook real collision impulse magnitude into existing `CarDamageCB` (`gCarImpactPosRad[8]`), spawn **tempered-glass shard particles** on window impacts, emit **velocity-aligned orange sparks** on metal-vs-metal scrapes, and lay down a ring buffer of **tire skidmark decals** + volumetric tire smoke whenever lateral slip exceeds `0.28 rad`.

### 4.3 Articulated Knockdowns, Aerodynamic Flight & Structural Destruction
- **Characters:** Blend keyframed animations into a 6-body simplified ragdoll/spring-collapse (pelvis, torso, 4 limbs) on car impacts or explosions, settling cleanly against ground height with zero floating.
- **Pteranodon / Quetzalcoatlus:** Replace simple forward-speed flight with **lift + drag + stall envelope** (`Lift ∝ airspeed² × wingAoA`), thermal updrafts around tall downtown towers, banking turn inertia, and automatic **landing gear / talon flare** when approaching any flat rooftop or street below 6 m/s.
- **Buildings:** Replace sink-into-ground boxes with 3-stage structural damage (75% cracked facade + dust puff → 50% exposed rebar/charred interior slab → 0% gravity-driven textured concrete chunks + lingering dust plume + solid rubble AABB collider).

---

## Pillar 5: Realism & Living City Polish (Camera, Audio, Street Life)

### 5.1 Dynamic Chase Camera (`renderer.cpp`)
- **Speed FOV kick:** Smoothly widen FOV from `62°` at idle to `76°` at top speed.
- **Steering look-ahead & turn lag:** Offset camera target laterally into corners so the player sees upcoming traffic/alleyways early.
- **Spring-damped occlusion pull-in:** Sphere-cast (`r = 0.35 m`) from look-target to ideal camera; snap *in* fast (`0.04 s`) on wall hit, ease *out* smoothly (`0.35 s`) so the camera never clips into heads, car roofs, or debris.
- **Impact trauma shake:** Perlin-noise translational + roll trauma decayed quadratically on crashes, explosions, and T-Rex stomps.

### 5.2 Layered 44.1 kHz XAudio2 Engine & City Soundscape (`audio.cpp`)
- Upgrade `SAMPLE_RATE` from `22050` → `44100` Hz and add real `.wav`/ADPCM banks (only ~25–40 MB for full AAA audio):
  - **3-layer RPM engine synth** (idle rumble + mid load + high-RPM exhaust crossfade + turbo blow-off / gear shift pop).
  - **3D Doppler sirens** (wail / yelp / phaser modes) with X3DAudio distance attenuation and low-pass occlusion behind buildings.
  - **Slip-proportional tire screech** (pitched & filtered by `slipAngle` and `wetness`: rubber squeal on dry asphalt, water hiss in rain).
  - **Ambient bed:** Wind, distant highway hum, rain patter on car roof, crowd reactions, and realistic bass-heavy dinosaur vocalizations.

### 5.3 Living OKC Street Life (`city_world.cpp`, `gameplay.cpp`)
- Synchronized traffic lights at major intersections (NPC cars stop on red, yield on turns), crosswalks, concrete highway medians, green overhead OKC exit signs (`I-40`, `Bricktown`, `SE 83rd St`), fire hydrants that burst water jets when hit, and pedestrians who record dinosaurs on phones or sprint away from sirens/gunfire.

---

## Pillar 6: Anti-Tangling Object & Entity Interaction Architecture (CRITICAL)

**Root Cause Today (`src/physics.cpp` & `src/gameplay.cpp`):**
1. `gameplay.cpp:4023–4034` runs $O(N^2)$ nested loops over all pedestrians and vehicles, and every entity linearly scans the entire static `colliders` vector.
2. Collisions resolve by **raw position teleports** (`ResolveCircleVsCircle`, `ResolveCircleVsAABBs`) with no velocity impulse, no penetration slop, and no resting-contact damping — causing two overlapping bodies to fight each other into vibrating spasms.
3. Large dinosaurs use a single bounding circle, so a T-Rex tail or Pteranodon wing clips into walls or traps cars inside the dino's center.
4. Pedestrians and traffic lack predictive local avoidance, so they walk straight into each other and pile up at intersections.

### 6.1 Spatial Hash Grid Broadphase (`src/physics.h` / `src/physics.cpp`)
- Partition the OKC world into a flat **Spatial Hash Grid** (`cellSize = 8.0 m`, power-of-two bucket table with frame-stamped generation counter — zero per-frame heap allocations!).
- Static buildings & props live in a prebuilt **Static Grid** (queried in $O(1)$ per entity); moving humans, cars, and dinos insert into a **Dynamic Grid** once per tick.
- Reduces 300 peds + 100 cars + 60 dinos + 800 static buildings from **~450,000 tests/frame** down to **~2,800 tests/frame** (<0.4 ms on Xbox Series S CPU).

### 6.2 Shape Hierarchy & Collision Layer Masks
Every entity registers a tight, purpose-built collider shape and bitmask (`LAYER_WORLD | LAYER_VEHICLE | LAYER_HUMAN | LAYER_DINO | LAYER_PROP | LAYER_PROJECTILE`):
- **Humans (Players, Peds, Police):** Vertical **Capsule** (`radius = 0.36 m, height = 1.78 m`) — glides cleanly over curbs and stairs.
- **Vehicles:** **Oriented Bounding Box (OBB)** (`halfW, halfH, halfL, yaw/pitch/roll`) + 4 wheel raycasts — accurate bumper-to-bumper and corner-scrape contacts.
- **Dinosaurs:** **Multi-Sphere / Capsule Chain** attached to animated bone transforms (e.g., T-Rex = `Torso + Head + 3 Tail Spheres`; Pteranodon = `Torso + Left Wing Capsule + Right Wing Capsule`). Each bone sphere resolves against buildings and pushes cars/peds cleanly without trapping them at the root pivot.

### 6.3 Swept Continuous Collision + Impulse + Baumgarte Slop Depenetration
- Replace naive teleports with a **2-iteration Sequential Impulse Solver** per fixed `1/60 s` physics step:
  1. Compute exact Minimum Translation Vector `(normal, penetration)`.
  2. Apply **relative velocity impulse** along `normal` (`j = -(1 + e) * v_rel · n / (invMassA + invMassB)`) so cars bounce/deflect realistically instead of sticking.
  3. Apply **Baumgarte positional correction with penetration slop** (`slop = 0.015 m`, `percent = 0.35`): only correct penetration beyond 1.5 cm, and only 35% per sub-step. **Result: zero jitter, zero vibrating spasms, zero exploding piles.**
  4. Fast-moving vehicles and projectiles use **swept sphere/OBB sub-stepping** when `speed * dt > 0.5 * radius` so cars never tunnel through thin walls or props.

### 6.4 ORCA / RVO2 Local Avoidance + Lane-Graph Steering
- **Pedestrians & Ground Dinos:** Run **2D ORCA (Optimal Reciprocal Collision Avoidance)** over neighbors returned by the Spatial Hash Grid (`radius = 6 m`, max 8 neighbors). Agents compute a collision-free preferred velocity half-plane so crowds naturally part around moving cars, walk smoothly around lampposts, and never clump into knots.
- **Traffic Vehicles:** Follow lane splines with a **forward look-ahead ray + IDM (Intelligent Driver Model)** following distance. If a lane is blocked by a dinosaur or wreck for >3 s, cars smoothly merge to an adjacent lane or execute a 3-point turn.

### 6.5 Safe Mount / Dismount & Spawn Clearance Sweeps
- Before spawning any entity or dismounting a player from a car/dinosaur, run `FindSafeClearancePos(preferredPos, capsuleRad, capsuleH)`:
  - Test preferred door/flank offset against Static + Dynamic Spatial Hash Grids.
  - If blocked (e.g., car pinned against a wall), spiral-search 8 radial candidate slots (`left, right, rear, roof/hood, +1.5 m ring`) and pick the first zero-overlap grounded position.
  - **Result:** Players never exit into a building wall, never get wedged between a car and a dinosaur, and never fall through the map.

---

## Prioritized 3-Release Roadmap (v3.4.0 → v4.0.0)

| Release | Focus Theme | Key Deliverables | Effort | Visual / Gameplay Impact |
|---|---|---|---|---|
| **v3.4.0** | **Anti-Tangling + Rain & GTA Chase Overhaul** | Spatial Hash Grid + Capsule/OBB/Multi-Sphere + Baumgarte impulse solver + ORCA crowd avoidance + Safe dismount sweeps; Wet-road rain puddles + 24 dynamic lights (flashing red/blue siren reflections); 4-Wheel raycast suspension + Pacejka grip; 5-Star Police AI (flanking, PIT, roadblocks, chopper); Road-graph A* GPS minimap | Medium–High (2–3 sessions) | **Massive** — Fixes tangling forever + delivers the rain-slicked GTA 6 chase feel |
| **v3.5.0** | **Photorealistic DX11 Graphics & Audio Leap** | Prefiltered IBL cubemaps + BRDF LUT + Clearcoat car paint; Interior Mapping 3D building windows; Half-res GTAO contact shadows + 8-tap Poisson PCF CSM; Atmospheric height fog; 44.1 kHz layered RPM engine audio + Doppler sirens + slip tire screech; 2K/4K BC7/BC5 PBR texture pack (~300 MB) | High (2–3 sessions) | **Massive** — Console-grade photorealism & audio weight |
| **v4.0.0** | **OKC Story Campaign, Living City & Apex Physics** | Full 5-chapter co-op OKC campaign (WD Distributing → Bricktown → Scissortail → Auto Alley → Devon Tower); Wild dino biome territories, field abilities & evolutions; Articulated knockdown ragdolls + aerodynamic Pteranodon flight; Traffic signals, overhead highway signs, destructible hydrants/props & GPU-instanced foliage | High (3–4 sessions) | **Transformative** — Complete replayable AAA open-world experience |

---

*Prepared for Josh Sharber · Grounded in `/workspace/gta-dino-pokemon-xbox` (`v3.3.0`, commit `7c0e22a`).*