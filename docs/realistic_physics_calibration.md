# Realistic Physics Calibration — GTA Dinosaur Pokemon v3.0.0

Status: engineering/tuning spec only. Written read-only against the tree on Dec 26, 2026. **No \`src/*\` or \`assets/*\` files were modified** (VGM-9 owns \`assets/\` and \`src/city_world.cpp\` during the whole-world asset pass). Apply this after that pass lands.

Units: 1 world unit = 1 m (vehicle half-lengths 2.08–2.52 m match real cars). 1 m/s = 2.23694 mph. g = 9.81 m/s².
Note: debris currently falls at 22 m/s² (\`gameplay.cpp\` ~line 2061), i.e. 2.24 g. Change to 9.81 so falling masonry matches real video.

---

## 0. Sources used

| Topic | Source | What we took |
|---|---|---|
| Crush stiffness | Siddall & Day, SAE 960897 "Updating the vehicle Class Categories" (1996 generic A/B table, reproduced in the FARO/NHTSA stiffness-coefficient sheet) | Class A (lb/in) and B (lb/in²) for front/rear/side of passenger cars classes 1–4, pickups, MPVs, vans |
| Crush ↔ speed model | Campbell / CRASH3 linear force–crush model | b0, b1 derived below from A, B, mass, contact width |
| Restitution | JS Held, "Restitution Modeling for Crush Analysis: Theory and Validation"; SAE 1999-01-0097; SAE 2023-01-0624 | e falls as closing speed rises; low-speed bumper hits rebound strongly, high-speed hits are mostly plastic |
| Crash protocols | IIHS moderate-overlap front (40 mph, 40% overlap); IIHS 5 mph bumper tests | Offset hits crush deeper on one side and induce yaw; ≤5 mph bumper hits should leave little/no structural damage |
| Rollover | NHTSA SSF data (HS-809 868; summary of class ranges) | Cars 1.30–1.50, sports ~1.55+, minivans ~1.24, pickups 1.18–1.27, SUVs 1.13–1.24, full-size vans ~1.12 |
| Body roll | OptimumG "Bar Talk" roll-gradient table | SUV roll gradient roughly 4–8 deg/g; sedans lower; sports cars lowest |
| Tires | Pacejka Magic Formula (standard form) | Peak lateral force near 7–10° slip for road tires, then a gentle fall-off |
| Acceleration | Published 0–60 bands (everyday car/SUV ~7–9 s, quick 5–7 s, sports 3–5 s) | Per-class 0–60 targets |
| Braking | Typical magazine 60–0 distances by class (sports ~100–110 ft, sedans ~120–135 ft, trucks/vans ~140–160 ft) | Per-class brake decel |
| Demolition | Wikipedia "Building implosion"; WHYY on the Queen Lane Apartments implosion (16 stories, ~14 s, 10–11 delays 360–500 ms apart, rubble within footprint ± ~15 ft); Bažant progressive-collapse analysis | Sequenced floor failures, collapse slower than free fall, rubble close to footprint |
| Dust | Reports of large demolition dust clouds spreading hundreds of meters and taking many minutes to settle (e.g. Noida twin-tower demolition coverage) | Ground-hugging outward surge, slow settling |

Where a number below is marked **(derived)**, it was computed from the published stiffness table with the CRASH3 formulas, not copied from a single test.

---

## 1. What is unrealistic today (read-only audit)

### 1.1 Driving — \`src/gameplay.cpp\` ~5498–5605
| # | Current code | Problem |
|---|---|---|
| D1 | \`fwdVel = min(vehMaxSpd, fwdVel + vehAccel*dt)\` with accelRate 14.5–30 | Constant acceleration; sedan 0–60 mph in **1.41 s** (real ~7.6 s), sports 0.89 s (real ~3.5 s). No drag, so top speed is a hard clamp. |
| D2 | Brake: \`fwdVel - 28*dt\` for every class | 2.85 g braking; 60–0 in **12.8 m** (real 32–49 m). Same for a sports coupe and a delivery van. |
| D3 | Coast: \`fwdVel *= 1 - 1.25*dt\` | Linear decay, not rolling resistance + aero drag. |
| D4 | \`steerFactor = clamp(speedMag/6.5, 0, 1)\` | Steering authority **grows** with speed and then stays constant — opposite of real speed-sensitive steering. |
| D5 | \`yawRate = in.moveX * vehTurn * steerFactor\`, vehTurn 1.85–2.85 rad/s | Yaw is imposed directly, not produced by tire forces. No understeer/oversteer balance, no countersteer recovery. |
| D6 | \`latVel *= exp(-latGrip*dt)\`, latGrip 8.5 dry | Linear lateral damping; no slip-angle peak, no saturation. |
| D7 | \`if (|moveX|>0.72 && fwdVel > 0.68*max) latGrip *= 0.42\` | Binary arcade drift trigger based on stick position, not tire slip. |
| D8 | Handbrake adds \`latVel -= moveX*min(9.5, fwdVel*0.35)*dt\` | Scripted tail kick. |
| D9 | \`targetRoll = clamp(-latVel*0.018 - moveX*steerFactor*0.075, ±0.14)\` | Roll driven by stick input and lateral velocity, not lateral G; same for all classes. |
| D10 | \`targetPitch = clamp(-longAccel*0.0032, ±0.075)\` | Same pitch gain for all classes; no suspension dynamics. |
| D11 | \`v.pos.y = GetSurfaceHeight(...)\` (~2308) | Body is glued to the surface: no suspension travel over curbs, hills, I-40 ramp crests; no airborne time. |
| D12 | Wall hit: \`vel *= -0.22\` (~5600) | Constant 0.22 rebound at every speed; crash only registered if speed > 7.5. |
| D13 | Top speeds 23–42 m/s (51–94 mph) | Sedan tops out at 60 mph; fine for streets but class spread is arbitrary. Keep as gameplay caps if desired, but acceleration curve must be real. |

### 1.2 Crash damage — \`ApplyVehiclePressurePointImpact\` (\`gameplay.cpp\` ~632–740)
| # | Current | Problem |
|---|---|---|
| C1 | \`newDepth = clamp((impactSpeed-1.5)*0.022*massRatio, 0.06, 0.42)\` | Linear in speed, capped at 0.42 m. Real crush grows with speed and reaches ~0.6–1.0 m at 45–55 mph. Current: 10 mph 0.065, 35 mph 0.31, 55 mph 0.42 m. |
| C2 | Same depth formula for front, rear, side, all classes | Side structure is much softer than front; trucks/vans differ from cars (see table). |
| C3 | \`hpLoss = clamp((impactSpeed-3)*2.2*massRatio, 0, 38)\` | Linear, capped; no energy (v²) basis. |
| C4 | Fire starts at hp ≤ 15% after fixed \`burnTimer = 2.8 s\` then wreck | No steam → smoke → fire progression tied to front-end damage. |
| C5 | Sparks: 5 sparks at fixed 4.5 m/s; one dust puff | No speed-scaled debris (bumper covers, glass, headlight lenses) and no ejection velocity tied to impact speed. |
| C6 | No hood buckle, windshield crack, wheel camber/axle bend states | Missing the visible medium/high-speed signatures. |
| C7 | Wall rebound fixed −0.22; no rollover logic | Off-center hits spin via torque arm (good) but tall vehicles never roll. |

Shader note (do not edit now; VGM-9 owns \`assets/shaders/pbr.hlsl\`): \`ApplyCarCrumple\` clamps displacement to \`min(halfW*0.58, 0.55)\` m, so even if gameplay stores deeper crush, the visual stops at 0.55 m. Raise to ~1.0 m for front/rear when the shader is free, and keep the cabin-stiffness factor.

### 1.3 Building collapse — \`gameplay.cpp\` ~1290–1355, ~2857–3010; \`city_world.cpp\` ~2002–2025
| # | Current | Problem |
|---|---|---|
| B1 | \`collapseProgress += dt/3.2\` | Fixed 3.2 s for every building regardless of height; linear, constant speed. Real collapse accelerates downward. |
| B2 | Render: \`curH = height*(1 - cp*0.88)\`, whole box scales down with \`sin(cp*85)*0.55\` shake | Building shrinks like a deflating box; no floor-by-floor pancaking, no tilt-over. |
| B3 | \`collapseTiltX/Z = ±0.16\` rad (9°) times progress | Tiny fixed lean; direction from hit normal sign only, not from which support was lost. |
| B4 | Warning 1.5 s with a few cornice chunks | OK as a gameplay tell, but no localized spalling/glass blowout progression at the damaged face. |
| B5 | Dust: random puffs around footprint, \`size += 1.6*dt\`, life 3.2 s | No ground-impact surge; plume does not expand outward along the street or linger. |
| B6 | Debris: spawned with random vel, gravity 22, lands and stops dead (\`vel = 0\`) | No bounce/roll, no ballistic throw from floor impacts; rubble mound is two stacked boxes (\`city_world.cpp\` ~2026). |
| B7 | Crush zone = footprint + 2.5 m, constant DPS | Reasonable, but should follow the tilt direction and the outward debris field. |

---

## 2. Vehicle dynamics spec (apply in \`gameplay.cpp\` driving block)

### 2.1 Per-class parameter table (all 12 classes)

| Class | Mass kg (rel.) | 0–60 mph target | Launch accel a0 m/s² | 60–0 target | Brake decel m/s² (g) | Peak lat g (dry) | SSF | Roll gradient deg/g | CG height m | Wheelbase m | Drive |
|---|---|---|---|---|---|---|---|---|---|---|---|
| Sedan | 1550 (1.15) | 7.6 s | 3.53 | 130 ft / 39.6 m* | 9.08 (0.93) | 0.84 | 1.40 | 4.0 | 0.54 | 2.80 | FWD |
| PickupTruck | 2400 (2.15) | 7.4 s | 3.62 | 145 ft / 44.2 m | 8.14 (0.83) | 0.74 | 1.22 | 5.5 | 0.70 | 3.70 | RWD/4WD |
| SUV | 2100 (1.85) | 7.2 s | 3.73 | 140 ft / 42.7 m | 8.42 (0.86) | 0.78 | 1.20 | 6.0 | 0.68 | 2.95 | AWD |
| SportsCoupe | 1500 (1.00) | 3.5 s | 7.66 | 105 ft / 32.0 m | 11.24 (1.15) | 1.02 | 1.60 | 2.2 | 0.46 | 2.55 | RWD |
| MuscleCar | 1750 (1.25) | 4.4 s | 6.10 | 115 ft / 35.1 m | 10.25 (1.04) | 0.90 | 1.45 | 3.2 | 0.52 | 2.95 | RWD |
| PoliceInterceptor | 1950 (1.45) | 5.6 s | 4.79 | 125 ft / 38.1 m | 9.44 (0.96) | 0.87 | 1.40 | 3.8 | 0.55 | 3.05 | AWD |
| Hatchback | 1300 (0.95) | 8.8 s | 3.05 | 135 ft / 41.1 m | 8.75 (0.89) | 0.82 | 1.38 | 4.2 | 0.55 | 2.60 | FWD |
| StationWagon | 1700 (1.35) | 7.0 s | 3.83 | 132 ft / 40.2 m | 8.95 (0.91) | 0.83 | 1.40 | 4.2 | 0.55 | 2.85 | AWD |
| DeliveryVan | 2600 (2.30) | 10.5 s | 2.55 | 160 ft / 48.8 m | 7.37 (0.75) | 0.70 | 1.12 | 7.0 | 0.80 | 3.60 | RWD |
| Minivan | 2000 (1.65) | 8.2 s | 3.27 | 145 ft / 44.2 m | 8.14 (0.83) | 0.76 | 1.24 | 5.8 | 0.66 | 3.05 | FWD |
| StreetCoupe | 1450 (1.08) | 4.8 s | 5.59 | 112 ft / 34.1 m | 10.55 (1.08) | 0.95 | 1.50 | 2.8 | 0.49 | 2.70 | RWD |
| OffRoad4x4 | 2100 (2.00) | 7.6 s | 3.53 | 150 ft / 45.7 m | 7.87 (0.80) | 0.72 | 1.15 | 6.5 | 0.74 | 2.95 | 4WD |

*Feet and meters are consistent (1 ft = 0.3048 m). Keep existing relative \`mass\` values in \`WorldVehicle\`; the kg column is for crash momentum only.

Current vs target 0–60: Sedan 1.41 → 7.6 s; SportsCoupe 0.89 → 3.5 s; DeliveryVan 1.85 → 10.5 s. Current 60–0: 12.8 m for all → 32–49 m by class.

Top-speed caps: keep current \`maxSpeed\` as street caps if gameplay wants them, but the drag model below will naturally limit speed; set \`vMax\` to real class tops only if open highway stretches exist (sedan ~120 mph, sports ~180 mph).

### 2.2 Longitudinal model (replaces D1–D3)

Engine force falls with speed (power-limited), plus drag and rolling resistance:

\`\`\`
// throttle in [0,1] = RT trigger analog if available, else 1/0
float v = fwdVel;
float Fdrive = throttle * m * a0 * std::clamp(1.0f - (v / vTop) * (v / vTop), 0.05f, 1.0f); // tapers to 0 at top speed
float Fdrag  = 0.5f * 1.225f * Cd * Afrontal * v * std::fabs(v);   // Cd*A: sedan 0.65, SUV/pickup 0.95, van 1.10, sports 0.60
float Froll  = 0.013f * m * 9.81f * (v > 0.2f ? 1.0f : 0.0f);
float Fbrake = brakePedal * m * brakeDecel * muSurface / muDry;    // brakeDecel from table
if (v < 0.6f && brakePedal > 0) { /* reverse: accel 2.0 m/s² up to 11.5 m/s, unchanged cap */ }
float a = (Fdrive - Fdrag - Froll - Fbrake * sign(v)) / m;
fwdVel += a * dt;
\`\`\`
Coast decel at 60 mph for a sedan ≈ drag 0.25 + rolling 0.13 ≈ 0.38 m/s² (real ~0.3–0.5). Remove the \`1 - 1.25*dt\` multiplier.

Grade: add \`-g * sin(slope)\` from the surface normal along the heading (\`GetSurfaceHeight\` samples ±1 m ahead/behind). Climbing the I-40 ramps then costs speed naturally.

Wet surface: \`muDry = 1.0\`, \`muSurface = 1.0 - 0.35*wetness\` (wet asphalt peak ~0.5–0.7 of dry). Apply to braking, drive traction and lateral grip.

Traction limit on launch: \`Fdrive = min(Fdrive, muSurface * drivenAxleLoadFraction * m * g)\` (FWD 0.6, RWD 0.55, AWD 1.0). Muscle/RWD cars then spin the rear tires on launch, which feeds the slip/smoke system.

### 2.3 Steering and yaw (replaces D4–D8) — bicycle model with Pacejka-lite tires

\`\`\`
// Speed-sensitive steering: full lock at parking speed, limited so commanded lateral accel <= ~1.1 * peakLatG
float lockLow = 0.58f;                                   // ~33 deg road-wheel at standstill
float lockSpeed = std::atan(1.1f * peakLatG * 9.81f * wheelbase / std::max(v*v, 1.0f));
float steerMax = std::min(lockLow, lockSpeed + 0.06f);
float steerTarget = in.moveX * steerMax;                 // add input smoothing: rate limit 2.5 rad/s
steerAngle += (steerTarget - steerAngle) * std::min(1.0f, 12.0f * dt);

float vSafe = std::max(std::fabs(fwdVel), 1.5f);
float slipF = std::atan2(latVel + yawRate * lf, vSafe) - steerAngle;   // lf = wheelbase * 0.48
float slipR = std::atan2(latVel - yawRate * lr, vSafe);                // lr = wheelbase * 0.52

// Load transfer
float ax = longAccel;                                                 // + = accelerating
float dFzLong = m * ax * hCG / wheelbase;                             // + moves load rearward
float ayPrev = latAccel;
float FzF = m * 9.81f * (lr / wheelbase) - dFzLong;
float FzR = m * 9.81f * (lf / wheelbase) + dFzLong;

float mu = muSurface * (1.0f - 0.08f * loadRatioExcess);               // tire load sensitivity
float FyF = -PacejkaLat(slipF, mu * FzF, B=10.0f, C=1.30f, E=0.97f);
float FyR = -PacejkaLat(slipR, mu * FzR, B=10.5f, C=1.30f, E=0.97f);
if (handbrake) FyR *= 0.35f;                                          // rear locked -> little lateral force

latVel  += ((FyF * cos(steerAngle) + FyR) / m - yawRate * fwdVel) * dt;
yawRate += ((lf * FyF * cos(steerAngle) - lr * FyR) / Iz) * dt;        // Iz ≈ m * (wheelbase*0.5)^2 * 1.0
yaw     += yawRate * dt;
\`\`\`

Pacejka-lite lateral force (normalized):
\`\`\`
float PacejkaLat(float slip, float D, float B, float C, float E) {
    float x = slip;                       // radians
    return D * std::sin(C * std::atan(B * x - E * (B * x - std::atan(B * x))));
}
\`\`\`
With B=10, C=1.3, E=0.97 the peak sits near **8° slip** (within the real 7–10° band) and force falls gently to ~85–90% of peak by 20–25°, giving progressive, controllable slides instead of the binary 0.42 grip drop.

Countersteer recovery: because yaw comes from front/rear force balance, opposite steering reduces front slip and lets the rear regain grip — no scripted recovery needed. Add a small assist only for gamepad: if \`sign(in.moveX) != sign(slipR)\` and \`|slipR| > 12°\`, allow full countersteer lock (already true since lock depends on speed, not direction).

Remove: \`steerFactor\`, the \`latGrip *= 0.42\` trigger, and the handbrake \`latVel -=\` kick. Handbrake now only cuts rear lateral force and adds rear braking (\`+0.35 * brakeDecel\`).

Low-speed blend: below 2 m/s blend to kinematic steering (\`yawRate = fwdVel/wheelbase * tan(steer)\`) to avoid slip singularities.

Friction circle: scale each tire's available lateral force by \`sqrt(max(0, 1 - (Fx/FxMax)^2))\` so braking in a corner induces understeer and throttle in a RWD corner induces oversteer.

### 2.4 Body roll, pitch, suspension (replaces D9–D11)

\`\`\`
float latG = latAccel / 9.81f;
float targetRoll  = std::clamp(-latG * rollGradDegPerG * DEG2RAD, -0.16f, 0.16f);
float longG = longAccel / 9.81f;
float pitchGrad = rollGradDegPerG * 0.9f;                  // deg per g of dive/squat
float targetPitch = std::clamp(-longG * pitchGrad * DEG2RAD * (1 - antiDiveSquat), -0.10f, 0.10f);
\`\`\`
Expected: sedan at 0.8 g → ~3.2° roll; SUV at 0.75 g → ~4.5°; delivery van at 0.7 g → ~4.9°. Sports coupe at 1.0 g → ~2.2°.

Suspension as a spring-damper on heave, pitch and roll (replaces glued \`pos.y\`):
\`\`\`
// per vehicle: heave z, heaveVel; natural freq 1.3 Hz sedan, 1.1 Hz truck/SUV, 1.8 Hz sports; damping ratio 0.30 street, 0.40 sport
float groundTarget = physics::GetSurfaceHeight(x, z, prevY);
float err = groundTarget - rideY;
heaveVel += (wn*wn * err - 2*zeta*wn * heaveVel) * dt;
rideY    += heaveVel * dt;
// if ground drops faster than gravity can pull the car down -> airborne: integrate ballistic until contact
\`\`\`
Pitch from terrain: sample surface at front and rear axle, \`terrainPitch = atan2(hFront - hRear, wheelbase)\`; the body follows with the same spring-damper. Ramp crests on I-40 then unload the suspension and, at speed, give a brief light/airborne moment with landing compression. Curbs: a step input compresses the suspension ~3–6 cm and rebounds once.

Also remove the cosmetic \`roadBounce = sin(...)*0.018\` in \`city_world.cpp\` ~1566 once real heave exists (VGM-9 file — schedule after their pass).

### 2.5 Rollover
\`\`\`
// quasi-static rollover threshold ~ SSF * g, reduced ~10% by suspension roll
float rollThresholdG = 0.90f * SSF;
if (|latG| > rollThresholdG && (trippedByCurb || sideImpact || onSlope)) begin rollover;
\`\`\`
Delivery vans (1.12), off-road 4x4 (1.15) and SUVs (1.20) can roll in a hard swerve after a curb trip; sports coupes (1.60) essentially never roll on flat road. Roll rotation about the outer tire contact line, energy lost on each roof/side impact (e ≈ 0.2), settle on roof or wheels.

### 2.6 Acceptance checks (vehicle)
- Sedan 0–60 mph: 7.6 s ±0.4; SportsCoupe 3.5 s ±0.3; DeliveryVan 10.5 s ±0.6.
- 60–0: sedan 39.6 m ±3; sports 32 m ±2; delivery van 49 m ±3.
- Steady corner: slip angle rises smoothly; peak grip near 8°; beyond that the car slides progressively.
- Step steer at 60 mph: roll reaches table value within ~0.3 s, settles with ≤1 overshoot.
- Full-lock steering at 70 mph produces at most ~1.1× peak lateral g.

---

## 3. Crash spec (apply in \`ApplyVehiclePressurePointImpact\` and wall collision)

### 3.1 Campbell / CRASH3 crush depth

\`EBS = b0 + b1 * C\`, so \`C = max(0, (EBS - b0) / b1)\`, where EBS is the equivalent barrier speed (closing speed along the contact normal for a rigid wall; for car-to-car use the energy-sharing EBS of each car).

Derived: \`b1 = sqrt(B * L / m)\`, \`b0 = A / sqrt(B * m / L)\`. L = contact width: front/rear ≈ 0.92 × full width; side ≈ 0.55 × full length.

Stiffness classes used (SAE 960897): Sedan/Wagon = passenger class 3; Hatchback = class 1; Sports/Muscle/StreetCoupe = class 2; Police = class 4; Pickup = pickup class 2; SUV = MPV class 2; OffRoad4x4 = MPV class 1; Minivan = van class 1; DeliveryVan = van class 2.

**Frontal residual crush C (m), full-width barrier (derived)**

| Class | b0 m/s | b1 1/s | 10 mph | 15 mph | 25 mph | 35 mph | 45 mph | 55 mph |
|---|---|---|---|---|---|---|---|---|
| Sedan | 1.78 | 23.7 | 0.11 | 0.21 | 0.40 | 0.59 | 0.77 | 0.96 |
| PickupTruck | 1.59 | 19.5 | 0.15 | 0.26 | 0.49 | 0.72 | 0.95 | 1.18 |
| SUV | 1.69 | 20.7 | 0.13 | 0.24 | 0.46 | 0.67 | 0.89 | 1.10 |
| SportsCoupe | 1.64 | 23.2 | 0.12 | 0.22 | 0.41 | 0.60 | 0.80 | 0.99 |
| MuscleCar | 1.57 | 22.2 | 0.13 | 0.23 | 0.43 | 0.64 | 0.84 | 1.04 |
| PoliceInterceptor | 1.70 | 20.7 | 0.13 | 0.24 | 0.46 | 0.67 | 0.89 | 1.10 |
| Hatchback | 1.62 | 25.4 | 0.11 | 0.20 | 0.38 | 0.55 | 0.73 | 0.90 |
| StationWagon | 1.70 | 22.6 | 0.12 | 0.22 | 0.42 | 0.62 | 0.81 | 1.01 |
| DeliveryVan | 1.67 | 28.3 | 0.10 | 0.18 | 0.34 | 0.49 | 0.65 | 0.81 |
| Minivan | 1.72 | 29.6 | 0.09 | 0.17 | 0.32 | 0.47 | 0.62 | 0.77 |
| StreetCoupe | 1.67 | 23.6 | 0.12 | 0.21 | 0.40 | 0.59 | 0.78 | 0.97 |
| OffRoad4x4 | 1.64 | 26.4 | 0.11 | 0.19 | 0.36 | 0.53 | 0.70 | 0.87 |
| **Current game (all)** | – | – | 0.065 | 0.115 | 0.213 | 0.311 | 0.41 | 0.42 (capped) |

**Rear crush (m, derived):** Sedan 0.13 / 0.24 / 0.46 / 0.67 / 0.89 / 1.11 at 10/15/25/35/45/55 mph. Police rear 0.16 / 0.28 / 0.54 / 0.80 / 1.06 / 1.31. Pickup rear is stiffer: 0.11 / 0.20 / 0.37 / 0.54 / 0.71 / 0.88.

**Side crush (m, derived):** Sedan 0.12 / 0.20 / 0.35 / 0.50 / 0.66 / 0.81. Pickup side 0.20 / 0.33 / 0.58 / 0.83 / 1.09 / 1.34 (soft side, tall). SUV side 0.19 / 0.31 / 0.55 / 0.79 / 1.04 / 1.28.

Corner/offset hits (IIHS 40% overlap): the same energy goes into ~40–50% of the width, so local depth ≈ full-width depth × 1.35–1.6 on the struck corner, tapering across the front. Offset also produces yaw (already handled by the torque arm).

Implementation:
\`\`\`
float ebs = closingNormalSpeed * sqrt(mOtherEff / (mSelf + mOtherEff)); // wall: mOtherEff = inf -> ebs = closingNormalSpeed
const CrushCoef& k = crushTable[(int)v.kind][zone];   // zone = Front/Rear/Side from local contact
float depth = std::max(0.0f, (ebs - k.b0) / k.b1);
if (overlapFraction < 0.6f) depth *= 1.0f + (0.6f - overlapFraction) * 1.2f;
depth = std::min(depth, zone == Side ? v.halfW * 0.75f : v.halfL * 0.55f);
\`\`\`
Store depth directly (replace the linear formula). Accumulated hits at the same spot: combine by energy, \`C = sqrt(C1² + C2²)\`-style is acceptable, capped as above.

### 3.2 Restitution (elastic rebound vs plastic crush)
\`\`\`
float e = 0.05f + 0.55f * std::exp(-closingNormalSpeed / 3.0f);   // ~0.46 at 2 mph, ~0.30 at 5 mph, ~0.12 at 20 mph, ~0.06 at 40 mph
separationSpeed = -e * approachSpeed;
\`\`\`
Replace the fixed \`vel *= -0.22\` wall rebound (~5600). Low-speed bumps bounce back noticeably; high-speed hits stop nearly dead with deep crush. Register a damage impact for closing speeds above ~2.2 m/s (5 mph) instead of 7.5, but with near-zero depth below b0.

### 3.3 Damage state machine (new fields on \`WorldVehicle\`)
\`\`\`
float hoodBuckle = 0;       // 0..1 upward kink of hood
float windshieldCrack = 0;  // 0..1
float wheelBend[4] = {};    // camber/toe offset per wheel, radians
float steamTimer = 0;       // radiator steam
float smokeLevel = 0;       // oil/electrical smoke
int   fireStage = 0;        // 0 none, 1 smolder, 2 engine fire, 3 engulfed
float debrisCooldown = 0;
\`\`\`

Speed bands (closing speed along normal):

| Band | Structure | Visible effects |
|---|---|---|
| 0–5 mph | Bumper flex, e high (~0.3–0.5) | No or tiny scuff; no HP loss below ~2.2 m/s; small rebound and suspension dip |
| 5–15 mph | Bumper cover/absorber crush 0.1–0.25 m | Shallow localized dent; headlight lens crack above ~12 mph; no steam |
| 20–45 mph | Crumple zone folds 0.3–0.8 m | Hood buckle begins ~25 mph frontal (\`hoodBuckle = clamp((depthFront - 0.30)/0.45, 0, 1)\`); windshield spiderweb from ~30 mph frontal or when hood buckle > 0.5; radiator steam if front depth > 0.35 m; headlight/mirror detach; wheel pushed back / camber change when front depth > 0.45 m near a corner |
| 50+ mph | Deep crush 0.8–1.2 m, cabin starts to load | Strong hood fold, windshield shattered, axle/camber bend up to ~12°, parts ejected, smoke within seconds, fire possible if front damage high |

Wheel bend: \`wheelBend[corner] = clamp((depthLocal - 0.45) * 0.35, 0, 0.21)\` rad, only for the wheel nearest the impact. Gameplay effect: pull toward bent side \`yawRate += wheelBend * fwdVel * 0.15\`, plus a visible wobble.

Debris ejection: parts leave at \`0.3–0.6 × impact speed\` relative to the struck car, forward/outward along the impact normal, with gravity 9.81 and one bounce (e ≈ 0.3). Count scales with band: 0 below 15 mph, 2–4 at 20–45, 6–10 at 50+.

Steam/smoke/fire progression (replaces fixed 2.8 s burn at 15% HP):
1. Front crush > 0.35 m → white wispy steam from grille (\`smoke_puff.png\`), 10–40 s, fades if not worsened.
2. HP < 40% or second heavy front hit → gray/dark smoke from hood gaps.
3. HP < 20% and engine-bay damage → small flames under hood (\`fireStage 2\`), 8–15 s.
4. Continued burning → engulfed (\`fireStage 3\`) → existing wreck/explosion path.
Keep the existing "BAIL OUT" toast at stage 3.

Off-center yaw: keep torque arm, but scale spin by \`impulse * lever / Iz\` with Iz from the class table, and clamp to ~4 rad/s.

### 3.4 Acceptance checks (crash)
- Sedan into wall at 35 mph: frontal crush 0.55–0.65 m, hood buckled, windshield cracked, steam.
- Same at 10 mph: ~0.1 m dent, visible rebound, no steam.
- Side impact at 30 mph on a pickup: deeper intrusion than the same hit on a sedan.
- 55 mph offset frontal: struck corner deepest, car yaws away from the hit side.

---

## 4. Building collapse spec (\`gameplay.cpp\` collapse update; \`city_world.cpp\` collapse render — after VGM-9)

### 4.1 Timeline
| Phase | Duration | Behavior |
|---|---|---|
| Localized damage | on each hit | Spall chips + dust at hit point; glass blowout on floors at/above hit when stage ≥ 2 |
| Warning | 1.5 s (keep) | Groan, fine dust streams from cracks on the damaged face, small fragments fall from that face |
| Initiation / lean | 0.8–2.0 s | Building leans toward the side whose support failed; tilt accelerates (∝ t²), reaching ~6–12° for topple mode, or a small lean before vertical drop |
| Progressive collapse | height-dependent | Downward motion at ~0.6–0.85 g (use 0.70 g), floor by floor |
| Ground impact | ~0.5 s per floor wave | Outward dust surge |
| Settling | 20–60 s visual | Dust drifts and slowly thins; rubble remains |

Collapse mode by damage location:
- Support lost on one side (hit normal identifies face) → **topple/lean** toward that side, then break up. Travel of top ≈ height × sin(tilt).
- Supports lost across the base / uniform damage → **vertical pancake**.

### 4.2 Timing formulas
\`\`\`
float tFall = std::sqrt(2.0f * b.height / (0.70f * 9.81f));   // 12 m: 1.87 s, 18 m: 2.29 s, 30 m: 2.96 s, 50 m: 3.82 s
float tLean = b.toppleMode ? std::clamp(0.10f * std::sqrt(b.height) * 2.0f, 0.8f, 2.0f) : 0.4f;
// downward displacement during progressive phase: s = 0.5 * 0.70 * g * t^2 (accelerating, not linear)
\`\`\`
Replace \`collapseProgress += dt/3.2\`. Store seconds in new fields \`collapseTime\`, \`collapseDuration\`, and derive progress from them.

Floor sequencing: \`floors = max(1, round(height / 3.6))\`. Each floor fails when the descending mass reaches it; delay between floor failures ≈ floorHeight / currentDescentSpeed, so impacts speed up as the collapse accelerates (demolition delays in real implosions are ~0.36–0.5 s apart, a useful visual rhythm for the first floors).

### 4.3 Tilt
\`\`\`
// direction = toward the damaged support side (opposite the outward hit normal of the damaged face)
float tiltMax = b.toppleMode ? DEG2RAD * (b.height > 30 ? 8.0f : 12.0f) : DEG2RAD * 3.0f;
float u = clamp(leanTime / tLean, 0, 1);
float tilt = tiltMax * u * u;             // accelerating rotation like a falling column
\`\`\`
Replace fixed ±0.16 rad.

### 4.4 Render (\`city_world.cpp\` ~2012–2021)
- Draw the building as stacked floor slabs (or clip the mesh per floor). Intact upper floors descend together; each floor compresses to ~0.35–0.5 m rubble thickness when hit.
- During lean, rotate about the base edge on the damaged side, not the center.
- Remove the uniform \`curH = height*(1 - cp*0.88)\` shrink and the 0.55 m sinusoidal shake; replace shake with small high-frequency jitter only during the warning phase.

### 4.5 Debris
- Gravity 9.81 (change 22.0).
- Chunks from a floor impact get outward velocity 2–6 m/s plus downward speed of the descending mass; larger slabs rotate slowly.
- On landing: bounce with e ≈ 0.15–0.25 for concrete, then slide/roll with friction; spawn a small dust puff at each heavy landing.
- Glass shards: lighter, faster (up to ~8 m/s outward from blowout), no hazard flag unless large.
- Rubble mound: height ≈ 0.10–0.20 × building height for pancake (compacted floors), spread ≈ footprint + 0.3–0.5 × height for topple in the fall direction, otherwise footprint ± ~4–5 m (Queen Lane: within footprint ± ~15 ft). Shape: sloped pile, higher on the side the building fell toward. Replace the two-box mound with 4–7 overlapping low, rotated chunks with sloped tops (real artist-made rubble meshes if available; do not generate with math scripts if that conflicts with the asset rule — flag for VGM-9).

### 4.6 Dust plume (wispy \`smoke_puff.png\`)
Multi-stage:
1. During descent: thin dust jets squirt horizontally from each failing floor line (small, fast, short-lived).
2. Ground impact: dense base surge. Spawn a ring of puffs at the footprint edge with outward velocity 6–12 m/s, low vertical velocity (0.5–1.5 m/s), initial size 2–4 m.
3. Expansion: outward speed decays \`v *= exp(-0.6 t)\`; puff size grows \`+1.2 m/s\` early, slowing later; surge travels ~30–80 m for mid-rise, more for towers.
4. Rise and settle: after ~3–5 s the surge slows and billows upward at 0.4–0.8 m/s; lifetime 15–30 s with alpha fade over the last 40%.
Budget: cap collapse dust at ~120 live puffs; reuse oldest.

### 4.7 Crush zones
- Footprint + 2.5 m as now, plus the topple debris field in the fall direction (length ≈ 0.5 × height).
- Damage proportional to chunk mass × impact speed (already partly there); keep lethal under the footprint during collapse.

### 4.8 Acceptance checks (collapse)
- 18 m building: warning 1.5 s, collapse descent ~2.3 s, accelerating.
- Damaged-side lean visible before the drop.
- Dust surge runs outward along the street after ground impact and lingers > 15 s.
- Rubble is a sloped mound, not stacked boxes; debris bounces once instead of stopping dead.

---

## 5. Implementation order (after VGM-9 finishes)
1. \`gameplay.h\`: add per-vehicle runtime fields (yawRate, heave, rideY, suspension velocities, damage-state fields, collapse timing fields). Save compatibility: default new fields.
2. \`gameplay.cpp\`: longitudinal model + class table; bicycle/Pacejka steering; roll/pitch from G; suspension heave.
3. \`gameplay.cpp\`: CRASH3 crush table, speed-dependent restitution, damage state machine, debris ejection, steam/smoke/fire stages.
4. \`gameplay.cpp\`: collapse timing, lean, debris gravity/bounce, staged dust.
5. \`city_world.cpp\` + shader (after VGM-9): floor-stacked collapse render, rubble mound, crumple clamp raised to ~1.0 m, remove cosmetic road bounce.
6. Run acceptance checks, capture screenshots/video, send to Game Reviewer.

Manual MSIX note: all of the above are C++ changes, so they ship in the single batched manual MSIX. Josh must be told up front and give the go-ahead before any manual MSIX upload.
