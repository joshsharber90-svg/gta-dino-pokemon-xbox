# GTA Dinosaur Pokemon — Asset Library Roadmap

Last updated: Sunday, Dec 27, 2026 (weekly asset & voice builder, first run).

This roadmap tracks the staged asset library. Weekly batches are staged under `assets_staging/weekly-YYYY-MM-DD/` and are integrated into `assets/` only after Josh reviews the previews.

## Current in-game library (`assets/`)

- **Dinosaurs (13):** trex, triceratops, velociraptor, stegosaurus, brachiosaurus, diplodocus, allosaurus, carnotaurus, dilophosaurus, pachycephalosaurus, pteranodon, quetzalcoatlus, dino_egg.
- **Vehicles (12):** car_concept, car_hatchback, car_minivan, car_muscle, car_offroad, car_pickup, car_police, car_sedan, car_streetcoupe, car_suv, car_van, car_wagon.
- **Humans (1):** soldier.glb (Mixamo/Three.js example, MIT).
- **Weapons (5):** gun_pistol, gun_shotgun, gun_assault_rifle, gun_sniper_rifle, gun_rocket_launcher.
- **Props (13):** bench, bush, cafe_set, hvac_unit, hydrant, planter_box, potted_plant, saddle, streetlamp, trashcan, tree_oak, tree_pine, plus guns above counted separately.
- **Textures:** PBR sets (diff/nor/rough) for asphalt, bark, brick, concrete, foliage, grass, limestone, metal_corrugated, paver, red_soil, siding. OKC images: okc_ground, okc_police_decal, okc_roadmap, okc_satellite, okc_signs, okc_storefronts, road_labels. Also sky_equirect, smoke_puff, contact_shadow, ui_font.
- **Audio:** 20 SFX WAVs. **No voice lines yet.**

## Staged, awaiting review

- `assets_staging/weekly-2026-12-27/`: 6 rigged Rocketbox citizens with idle/walk/run mocap, plus the OKC sign atlas v2. See that folder's README.md.

## Rotation categories

1. **Vehicles:** unique, detailed, artist-made cars, trucks, and OKC-relevant fleet (police black-and-white, pickups, work trucks).
2. **Jurassic Park-grade dinosaurs:** higher-detail sculpts, PBR skin, and correct walk, run, and wing-flap animation.
3. **Rigged humans with mocap:** diverse citizens, police, workers; walk, run, idle, flee, phone, talk; no clipping.
4. **Movement and object interaction:** enter and exit vehicles, open doors, pick up and swing tools, sit, climb curbs, dinosaur and object contact.
5. **Photoreal surface textures:** mundane surfaces at 2K PBR (curbs, sidewalks, cracked asphalt, gravel, weeds, road paint, manholes, rust).
6. **Voice lines and cutscenes:** 44.1 kHz voice lines, plus scripts for a 5-chapter OKC story cutscene.

## Weekly log

### Week of Dec 27, 2026 — rigged humans (completed, staged)
- 6 MIT Microsoft Rocketbox rigged adult humans converted to engine-friendly GLB with retargeted idle, walk, and run mocap: male casual, female casual, female business, male construction, male delivery, male police officer.
- OKC pass: reference notes for street blades, Oklahoma interstate shields, I-40 guide signs, Bricktown canal, OKCPD black cruiser livery, and the 2024 Oklahoma plate. Staged `okc_street_signs_atlas_v2.png`.

### Next week (queued) — week of Jan 3, 2027 — photoreal surface textures + OKC police/plate correction
- **Batch:** 2K CC0 PBR upgrades from Poly Haven / ambientCG for surfaces not yet in the library: curb and sidewalk concrete, cracked asphalt, gravel, dry grass and weeds, road paint and manhole covers, rusty metal. Each gets diff/nor/rough, plus AO where available.
- **OKC pass:** a corrected OKCPD cruiser livery texture (solid black, white "Police" lettering, city seal on the front door) and a 2024 Oklahoma plate texture (red star-46 flag design, "Imagine That"), based on verified references. Also a Street View check of SE 83rd St if a browser is available.
- **Following rotation after that:** more rigged humans (higher detail if a reachable source exists), then unique vehicles, then JP-grade dinosaur upgrades, then voice lines and cutscene scripts.

## v4.4.0 focused research & integration pass (Dec 27, 2026, after v4.3.0)

Status: integrated locally, previews in `preview-v44/`. Not pushed and not compiled for Xbox, pending Josh's review of the previews.

### OKC street-by-street Street View checklist
Priority corridor: Downtown -> Bricktown -> I-40/I-35 -> SE 83rd St.

- [x] Downtown Robinson Ave & Reno Ave (Street View ref: streetcar rails, painted street name, mast arms, Devon skyline)
- [x] Bricktown Mickey Mantle Dr & E Sheridan Ave (red brick paving, warehouse fronts, canal railing)
- [x] I-40 elevated crosstown and Oklahoma I-40 shield
- [x] SE 83rd St at WD Distributing (painted SE 83rd legend, red-dirt shoulders, low industrial buildings)
- [x] OSM verification of real street names and I-35 / I-40 / I-235 / I-240 refs and ramp destinations
- [x] Added I-235 Oklahoma shield and blades: N Broadway Ave, S Walker Ave, W Main St, S Shields Blvd, S Western Ave, S Santa Fe Ave, S Robinson Ave, E Reno Ave
- [x] OKCPD side livery updated to solid black with white "Police"; plates updated to 2024 red star-46 "Imagine That" style
- [ ] Downtown Broadway & Main St hand match
- [ ] Bricktown canal walk along S Oklahoma Ave / Mickey Mantle Dr hand match
- [ ] I-35 / I-40 interchange and off-ramp sign gantries
- [ ] I-240 & Shields Blvd
- [ ] Remaining citywide streets, one week at a time

### Pokemon battle & creature-upgrading checklist
- [x] Official 18-type chart with dual types (0x, 0.25x, 0.5x, 1x, 2x, 4x)
- [x] STAB 1.5x
- [x] 4-move PP tracking
- [x] Physical vs Special damage using the official damage formula
- [x] Stat stages -6..+6 (Guard raises Defense and Attack)
- [x] Status: burn, paralysis, poison, sleep, freeze, plus end-of-turn chip
- [x] Critical hits 1/24 at 1.5x
- [x] Catch formula using HP (rope capture can fail)
- [x] IV (0-31) and EV (252/510) stored and saved
- [x] Level-up move learning messages and evolutions at LV 8 / 18 / 32
- [ ] Held items, abilities, weather in battle, multi-hit moves
- [ ] Wild Pokemon-style encounter catching UI (current catch is rope/tranq taming)

### Melee, gunplay, dinosaurs
- [x] Melee hit-stop, strike contact alignment, directional head/torso reaction, uppercut stagger/knockback; legs stay planted
- [x] ADS FOV tighter on rifle/pistol, recoil pitch kick, stronger brass ejection
- [x] Dino skin roughness driven by authored normal maps for a wetter scale sheen
- [x] Dino-vs-dino moves: jaw lunge, tail whip, charge, stomp, dust, camera shake, roar
- [x] Carnivore-only hunts of the nearest person (player or NPC, same closest-person rule)
- [x] Animal Control response: approach, tranquilizer darts, metal containment box, helicopter airlift, occasional fight-back
- [ ] New dinosaur species models (still reusing existing sculpts for Spinosaurus, Ankylosaurus, Parasaurolophus)
- [ ] Dedicated helicopter and containment-box models instead of box proxies
- [ ] Mocap punch clips with hand-to-face IK

### Queued for next Sunday
- Street View hand-match of the next 4-8 blocks listed above.
- New CC0 dinosaur species if a licensed sculpt is reachable.
- Helicopter / containment box artist models.
- After Josh approves previews: compile Xbox build and send to Game Reviewer.
