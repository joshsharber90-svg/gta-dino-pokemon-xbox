#pragma once
#include <algorithm>
#include <cmath>
#include "asset_resolver.h"
#include "audio.h"
#include "d3d_types.h"
#include "physics.h"
#include "input.h"
#include <string>
#include <vector>
#include <random>

struct EvolutionStageDef
{
    std::string name;
    float scaleMul = 1.0f;
    float hpMul = 1.0f;
    float dmgMul = 1.0f;
    int   xpRequired = 0;
    bool  rideable = false;
};

struct DinoSpeciesDef
{
    std::string id;
    std::string name;
    std::string modelRelPath;
    float targetHeight = 3.0f;
    float baseHp = 180.0f;
    float baseDamage = 30.0f;
    float baseSpeed = 8.5f;
    float strideLength = 3.2f; // meters per full walk cycle at scaleMul=1.0
    bool  isPredator = false;
    bool  canFly = false;
    float saddleOffsetY = 2.2f;
    float saddleScale = 1.0f;   // per-species saddle size multiplier from dinosaurs.json
    float saddleOffsetZ = 0.0f;
    float roarPitch = 1.0f;
    XMFLOAT3 tint = { 1.0f, 1.0f, 1.0f };
    std::vector<std::string> armorTiers;
};

struct ShopItemDef
{
    std::string id;
    std::string name;
    int price = 25;
    int qty = 1;
    std::string kind;
};

struct ShopDef
{
    std::string id;
    std::string name;
    XMFLOAT3 worldPos = { 0, 0, 0 };
    std::vector<ShopItemDef> items;
};

struct QuestDef
{
    std::string id;
    std::string title;
    std::string description;
    std::string targetType;
    int targetCount = 1;
    int rewardCoins = 50;
    int rewardXp = 50;
};

struct OwnedDino
{
    int   speciesIdx = 0;
    int   stage = 0;       // 0=Infant, 1=Juvenile, 2=Adult, 3=Apex
    int   xp = 0;
    float hp = 120.0f;
    float maxHp = 120.0f;
    float stamina = 100.0f;
    float maxStamina = 100.0f;
    float hunger = 100.0f; // 0..100, drains slowly
    float rest = 100.0f;   // 0..100, drains slowly
    int   armorTier = 0;   // 0..5 (None, Leather, Iron, Steel, Titanium, Apex Gold)
    int   speedLv = 0;     // 0..5 (+8% speed per level)
    int   hpLv = 0;        // 0..5 (+15% max HP per level)
    int   attackLv = 0;    // 0..5 (+14% attack per level)
    int   staminaLv = 0;   // 0..5 (+15% stamina & regen per level)
    bool  isEgg = false;
    bool  knockedOut = false;
    float hatchTimer = 0.0f;
    bool  following = true;
    int   command = 0; // 0=PROTECT, 1=STAY, 2=FLEE (RUN AWAY), 3=ATTACK
    XMFLOAT3 pos = { 0, 0, 0 };
    float yaw = 0.0f;
    float animTime = 0.0f;
    float moveSpeed = 0.0f;
    float attackTimer = 0.0f;
    float crashDamageCooldown = 0.0f;
    float hitFlashTimer = 0.0f;
    float aimTimer = 0.0f;
    int   burstLeft = 0;
    float repositionTimer = 0.0f;
    float timeSinceLastDamage = 99.0f;
    // v4.2.0 Pokemon-Style Dino Battle: raising / armoring / loadout (persisted in save data)
    int   trainerLevel = 1;     // 1..50 battle level
    int   trainerXp = 0;        // XP toward next battle level
    int   bond = 0;             // 0..100 bond / training boost
    int   battleArmor = 0;      // 0 None, 1 Kevlar Saddle Harness, 2 Tactical Steel Plating, 3 Heavy Carbon-Titanium Exo-Armor
    int   armorUnlocked = 0;    // highest unlocked battle armor tier 0..3
    int   abilitySlot = 0;      // equipped special ability 0..3 (species-tailored list)
    int   abilityMask = 0x1;    // unlocked special abilities
    int   weaponSlot = 0;       // equipped dino-mounted weapon 0..3
    int   weaponMask = 0x1;     // unlocked mounted weapons
    int   trainHp = 0;          // 0..10 drill boosts
    int   trainAtk = 0;
    int   trainDef = 0;
    int   trainSpd = 0;
    bool  isRental = false;     // starter rental dino (never saved)
    // v4.4.0 Pokemon-style IVs (0..31) and EVs (0..252, total <= 510)
    int   ivHp = 15, ivAtk = 15, ivDef = 15, ivSpA = 15, ivSpD = 15, ivSpe = 15;
    int   evHp = 0, evAtk = 0, evDef = 0, evSpA = 0, evSpD = 0, evSpe = 0;
    int   pkStatus = 0;         // persistent field status: 0 none, 1 burn, 2 paralysis, 3 poison, 4 sleep, 5 freeze
};

struct CareerStageDef
{
    std::string objective;
    std::string targetType;
    int targetCount = 1;
    XMFLOAT3 markerPos = { 0, 0, 0 };
    std::string speaker;
    std::string dialogue;
};

struct CareerChapterDef
{
    std::string id;
    std::string title;
    std::string objective;
    std::string targetType;
    int targetCount = 1;
    XMFLOAT3 markerPos = { 0, 0, 0 };
    int rewardCoins = 100;
    int rewardXp = 80;
    std::string speaker;
    std::vector<CareerStageDef> stages;
};

enum class DinoBiome
{
    AutoAlleyIndustrial = 0, // Raptors & Dilophosaurs (Auto Alley / SE 83rd St)
    ScissortailPark,         // Triceratops & Ankylosaurs (Scissortail Park)
    DowntownDevonAir,        // Pteranodons & Quetzalcoatlus (Downtown / Devon Tower)
    BricktownCanalRiver      // Spinosaurus & Carnotaurus (Bricktown Canal / OK River)
};

enum class DinoFieldAbility
{
    None = 0,
    ApexRoar,         // T-Rex / Large Predators: radial shockwave scattering police & barricades
    BatteringCharge,  // Triceratops / Heavy Herbivores: high-impulse forward ram smashing props
    AirLiftSwoop,     // Pteranodon / Quetzalcoatlus: co-op teammate air-lift or dive strike
    PackScent         // Velociraptor / Agile Predators: highlights rare eggs/crates/objectives
};

struct WildDino
{
    DinoBiome biome = DinoBiome::ScissortailPark;
    int speciesIdx = 0;
    XMFLOAT3 pos = { 0, 0, 0 };
    XMFLOAT2 home = { 0, 0 };
    float yaw = 0.0f;
    float phase = 0.0f;
    float orbitRadius = 18.0f;
    float animTime = 0.0f;
    float moveSpeed = 0.0f;
    float tameProgress = 0.0f; // 0..100
    bool  tamed = false;
    bool  aggro = false;
    int   targetPlayerIdx = -1;
    float roarCooldown = 0.0f;
    float attackCooldown = 0.0f;
    float hp = 160.0f;
    float respawnTimer = 0.0f;
    float huntCooldown = 20.0f;
    int   targetWildIdx = -1;
    // v4.4.0 carnivore-only open-world hunting of people (players and NPCs equally)
    int   huntPersonKind = 0;    // 0 none, 1 pedestrian, 2 player
    int   huntPersonIdx = -1;
    float huntPersonTimer = 0.0f;
    float eatTimer = 0.0f;
    int   combatMove = 0;        // 0 jaw lunge, 1 tail whip, 2 charge, 3 stomp
    float combatMoveTimer = 0.0f;
    int   tranqDarts = 0;
    bool  contained = false;
    float sedateTimer = 0.0f;
    float staggerTimer = 0.0f;
    float ropedTimer = 0.0f;
    float buckPitch = 0.0f;
    float buckRoll = 0.0f;
    float biteWindupTimer = 0.0f; // v4.5.0: telegraphed carnivore lunge windup before bite damage
    float hitFlashTimer = 0.0f;
    bool  isDevonApexBoss = false;
};

enum class PedState
{
    Walk = 0,
    Flee,
    Fight,
    KnockedDown,
    KnockedOut,
    RecordPhone
};

struct Pedestrian
{
    XMFLOAT3 pos = { 0, 0, 0 };
    float yaw = 0.0f;
    float speed = 1.85f;
    float moveSpeed = 0.0f;
    float animTime = 0.0f;
    float hp = 65.0f;
    float maxHp = 65.0f;
    bool  tough = false;        // ~35% fight back like GTA 5; ~65% flee in panic!
    PedState state = PedState::Walk;
    int   targetPlayerIdx = -1;
    float stateTimer = 0.0f;
    float insideTimer = 0.0f;
    float attackCooldown = 0.0f;
    float hitFlashTimer = 0.0f;
    float hitReactTimer = 0.0f; // v4.3.0: visible head-snap & torso-recoil flinch
    float hitReactDir = 1.0f;
    float staggerTimer = 0.0f;
    float koTimer = 0.0f;
    float eatenTimer = 0.0f;    // v4.4.0 hidden while a carnivore is eating / after being eaten
    float velX = 0.0f;
    float velZ = 0.0f;
    float velY = 0.0f;
    float knockdownTimer = 0.0f;
    float knockPitch = 0.0f;
    physics::RagdollState ragdoll;
    float phoneRecordTimer = 0.0f;
    float gaitStride = 1.38f;
    float gaitHipSway = 0.06f;
    float gaitPosture = 0.0f;
    std::vector<XMFLOAT2> waypoints;
    size_t nextWp = 0;
    int skinIdx = 0;
    int hairIdx = 0;
    int jacketIdx = 0;
    int pantsIdx = 0;
    bool isCelebrity = false;
    std::string celebName;
    std::string celebLine;
    int celebHatStyle = 0; // 0=none, 1=cap, 2=beanie, 3=cowboy, 4=retro afro
    bool celebCustomColors = false;
    XMFLOAT4 celebSkin   = { 0.88f, 0.70f, 0.56f, 1.0f };
    XMFLOAT4 celebHair   = { 0.16f, 0.11f, 0.08f, 1.0f };
    XMFLOAT4 celebJacket = { 0.22f, 0.26f, 0.31f, 1.0f };
    XMFLOAT4 celebPants  = { 0.17f, 0.26f, 0.40f, 1.0f };
    XMFLOAT4 celebShoes  = { 0.20f, 0.14f, 0.10f, 1.0f };
    float celebGreetCooldown = 0.0f;
};

struct EggPickup
{
    int speciesIdx = 0;
    XMFLOAT3 pos = { 0, 0, 0 };
    bool collected = false;
    float respawnTimer = 0.0f;
    int spotIndex = -1;
};

struct ResourceNode
{
    bool isMineral = false; // false = tree (wood), true = mineral node
    XMFLOAT3 pos = { 0, 0, 0 };
    int remaining = 4;
    float respawnTimer = 0.0f;
    float shakeTimer = 0.0f;
    float leanAngle = 0.0f;  // 0..1.52 rad (falls to ground when chopped!)
    float fallYaw = 0.0f;
    bool  falling = false;
    float treeHeight = 7.8f;
    uint32_t seed = 1;
};

struct WoodLogPickup
{
    XMFLOAT3 pos = { 0, 0, 0 };
    XMFLOAT3 vel = { 0, 0, 0 };
    float yaw = 0.0f;
    float life = 45.0f;
    bool  collected = false;
    bool  isOre = false;
};

struct SkidMark
{
    XMFLOAT3 pos = { 0, 0.035f, 0 };
    float yaw = 0.0f;
    float length = 0.9f;
    float alpha = 0.65f;
};

struct ShellCasing
{
    XMFLOAT3 pos = { 0, 0, 0 };
    XMFLOAT3 vel = { 0, 0, 0 };
    float rot = 0.0f;
    float life = 3.2f;
};

enum class VehicleKind { Sedan = 0, PickupTruck = 1, SUV = 2, SportsCoupe = 3, MuscleCar = 4, BoxTruck = 4, PoliceInterceptor = 5, Hatchback = 6, StationWagon = 7, DeliveryVan = 8, Minivan = 9, StreetCoupe = 10, OffRoad4x4 = 11, Count = 12 };

struct CarImpact
{
    XMFLOAT3 localPos = { 0, 0, 0 };
    XMFLOAT3 localDir = { 0, 0, -1 };
    float radius = 0.85f;
    float depth = 0.0f;
};

struct WorldVehicle
{
    VehicleKind kind = VehicleKind::Sedan;
    float accelRate = 18.0f;
    float mass = 1.0f;
    float turnRate = 2.3f;
    float halfW = 0.96f;
    float halfL = 2.25f;
    bool  forSale = false;
    int   salePrice = 0;
    bool  ownedByPlayer = false;
    XMFLOAT3 pos = { 0, 0, 0 };
    float yaw = 0.0f;
    float speed = 0.0f;
    float maxSpeed = 13.5f;
    float steerAngle = 0.0f;
    float bodyRoll = 0.0f;
    float bodyPitch = 0.0f;
    float velX = 0.0f;
    float velZ = 0.0f;
    float lateralVel = 0.0f;
    float slipIntensity = 0.0f;
    float tireScreechTimer = 0.0f;
    float wheelSpin = 0.0f;
    float rearWheelSpin = 0.0f;
    XMFLOAT4 tint = { 0.85f, 0.22f, 0.20f, 1.0f };
    bool  isPolice = false;
    bool  parked = false;
    // v2.5: Linear shove velocity, angular torque spin & localized pressure-point damage (0..1)
    float shoveVelX = 0.0f;
    float shoveVelZ = 0.0f;
    float angVelY = 0.0f;
    float dmgFront = 0.0f;
    float dmgRear = 0.0f;
    float dmgLeft = 0.0f;
    float dmgRight = 0.0f;
    float dmgRoof = 0.0f;
    float impactFxTimer = 0.0f;
    XMFLOAT3 lastImpactPos = { 0, 0, 0 };
    CarImpact impacts[MAX_CAR_IMPACTS];
    int   impactCount = 0;
    float hp = 120.0f;
    float maxHp = 120.0f;
    float burnTimer = 0.0f;
    bool  wrecked = false;
    float sirenPhase = 0.0f;
    int   driverPlayerIdx = -1; // -1 = NPC or empty, 0..3 = driven by player
    bool  isOwned = false;
    int   ownerPlayerIdx = -1;
    float ownedRespawnTimer = 0.0f;
    bool  onFire = false;
    float fireTimer = 0.0f;
    int   engineTier = 0;
    int   turboTier = 0;
    int   armorTier = 0;
    int   tireTier = 0;
    int   paintIdx = 0;
    float crashCooldown = 0.0f;
    float smokeTimer = 0.0f;
    float engineSmokeCooldown = 0.0f;
    // v3.0 realistic vehicle dynamics (runtime only, not persisted)
    float yawRate = 0.0f;          // rad/s from front/rear tire forces
    float steerFiltered = 0.0f;    // rate-limited road-wheel angle
    float latAccel = 0.0f;         // m/s^2 lateral (for body roll)
    float longAccelSm = 0.0f;      // m/s^2 longitudinal (for dive/squat)
    float suspHeave = 0.0f;        // suspension compression offset (m, negative = compressed)
    float suspHeaveVel = 0.0f;
    float suspAirVel = 0.0f;       // vertical velocity while airborne
    float rideGroundY = 0.0f;      // last ground height under the car
    bool  rideInit = false;
    bool  airborne = false;
    float terrainPitch = 0.0f;
    // v3.1.0: articulated driver door & live automatic transmission state
    float driverDoorAngle = 0.0f;  // 0 = closed, ~1.08 rad = open
    float doorSwingVel = 0.0f;
    float prevSuspHeave = 0.0f;
    float engineRpm = 850.0f;      // live RPM (850..7200)
    int   currentGear = 0;         // -1=R, 0=N, 1..6
    float rollOver = 0.0f;         // rollover angle about longitudinal axis (rad)
    float rollOverVel = 0.0f;
    float rollOverDir = 1.0f;
    bool  rolledOver = false;
    float prevGroundY = 0.0f;
    // v3.0 staged crash damage
    float hoodBuckle = 0.0f;
    float windshieldCrack = 0.0f;
    float wheelBend[4] = { 0.0f, 0.0f, 0.0f, 0.0f }; // FL, FR, RL, RR camber (rad)
    float steamTimer = 0.0f;
    float smokeLevel = 0.0f;
    int   fireStage = 0;           // 0 none, 1 smolder, 2 engine fire, 3 engulfed
    float frontCrush = 0.0f;
    bool  bumperDetached = false;
    float wheelSusp[4] = { 0.0f, 0.0f, 0.0f, 0.0f }; // v3.4.0: 4-wheel raycast suspension compression (FL, FR, RL, RR)
    bool  brakingNow = false;
    std::vector<XMFLOAT2> waypoints;
    size_t nextWp = 0;
};

struct CityIncident
{
    bool active = false;
    std::string label;
    XMFLOAT3 pos = { 0, 0, 0 };
    float timer = 0.0f;
};

struct DebrisChunk
{
    XMFLOAT3 pos = { 0, 0, 0 };
    XMFLOAT3 vel = { 0, 0, 0 };
    float rot = 0.0f;
    float size = 0.30f;
    float life = 0.0f;
    bool isBrick = true;
    bool isGlass = false;
    bool settled = false; // settles into rubble pile at base of wall!
    bool hazardActive = false; // v3.0: falling masonry deals real crush damage!
    float mass = 1.0f;
    int   bounces = 0;
    bool  isLeaf = false; // v3.4.0: green leafy foliage particles from smashed median bushes
    bool  isBuildingCollapse = false; // v4.3.0: ONLY heavy collapsing building masonry can cause crush damage
};

struct BreakableBush
{
    XMFLOAT3 pos = { 0, 0, 0 };
    float radius = 1.05f;
    float scale = 1.0f;
    bool  broken = false;
    float respawnTimer = 0.0f;
};

struct DestructibleBuilding
{
    int id = 0;
    XMFLOAT3 center = { 0, 0, 0 }; // (bx, baseY, bz)
    float width = 16.0f;
    float height = 18.0f;
    float depth = 16.0f;
    uint8_t matKind = 0; // 0=Concrete, 1=Brick, 2=Glass
    float maxHp = 2500.0f;
    float hp = 2500.0f;
    int damageStage = 0;           // 0=intact, 1=<75%, 2=<50%, 3=<25%, 4=warning/collapsing/collapsed/rebuilding
    float warningTimer = 0.0f;     // ~1.5s structural groan & shake warning before collapse!
    bool collapsing = false;
    bool collapsed = false;
    float collapseProgress = 0.0f; // 0..1 downward crumble animation
    float collapseTiltX = 0.0f;
    float collapseTiltZ = 0.0f;
    float rebuildDaysTotal = 3.0f; // 2.5d small, 4.5d mid-rise, 6.5d tower
    float rebuildDaysDone = 0.0f;  // advances with in-game day clock, persisted in save_system!
    int colliderIdx = -1;
    bool justRestored = false;
    // v3.0 staged collapse (runtime)
    float collapseTime = 0.0f;     // seconds since warning ended
    float leanDuration = 0.4f;
    float fallDuration = 2.3f;
    bool  toppleMode = false;
    float fallDirX = 0.0f;         // horizontal unit dir the building falls toward
    float fallDirZ = 1.0f;
    float collapseTiltNow = 0.0f;  // current lean angle (rad)
    float collapseDrop = 0.0f;     // downward displacement of the upper mass (m)
    bool  dustSurgeDone = false;
    int   floorsDropped = 0;
};

struct DustPlume
{
    XMFLOAT3 pos = { 0, 0, 0 };
    XMFLOAT3 vel = { 0, 0, 0 };
    float size = 0.85f;
    float life = 0.0f;
    float maxLife = 2.0f;
    float drag = 0.0f;      // >0: collapse dust surge (exponential slowdown, slow growth)
    float growth = 1.6f;    // m/s size growth
};

struct BulletTracer
{
    XMFLOAT3 pos = { 0, 0, 0 };
    XMFLOAT3 vel = { 0, 0, 0 };
    float life = 0.0f;
    float length = 2.8f;
    bool  isRocket = false;
    bool  fromPolice = false;
    int   ownerPlayerIdx = -1;
    XMFLOAT4 color = { 1.0f, 0.88f, 0.35f, 1.0f };
};

struct MuzzleFlash
{
    XMFLOAT3 pos = { 0, 0, 0 };
    float size = 0.42f;
    float life = 0.06f;
};

struct ExplosionFx
{
    XMFLOAT3 pos = { 0, 0, 0 };
    float age = 0.0f;
    float maxAge = 1.15f;
    float maxRadius = 11.5f;
};

struct ImpactSpark
{
    XMFLOAT3 pos = { 0, 0, 0 };
    XMFLOAT3 vel = { 0, 0, 0 };
    float size = 0.16f;
    float life = 0.0f;
    XMFLOAT4 color = { 1.0f, 0.72f, 0.22f, 1.0f };
};

struct CrewWorker
{
    XMFLOAT3 pos = { 0, 0, 0 };
    XMFLOAT3 targetPos = { 0, 0, 0 };
    float yaw = 0.0f;
    float animTime = 0.0f;
    float moveSpeed = 0.0f;
};

struct PoliceUnit
{
    bool isCruiser = false;
    int targetPlayerIdx = 0;
    XMFLOAT3 pos = { 0, 0, 0 };
    float yaw = 0.0f;
    float animTime = 0.0f;
    float moveSpeed = 0.0f;
    float hp = 95.0f;
    float attackCooldown = 0.0f;
    float sirenPhase = 0.0f;
    float muzzleFlashTimer = 0.0f;
    float hitFlashTimer = 0.0f;
    float hitReactTimer = 0.0f; // v4.3.0: visible hit-flinch / head-snap / stagger on ALL police officers
    float hitReactDir = 1.0f;
    float staggerTimer = 0.0f;
    bool  isAiming = false;
    bool  isPatrolling = false;
    float aimTimer = 0.0f;
    int   burstLeft = 0;
    float reloadPause = 0.0f;
    float repositionTimer = 0.0f;
    bool  dispatchedOfficer = false;
    // v3.4.0: 5-Star GTA tactical police AI (0=Pursue, 1=FlankLeft, 2=FlankRight, 3=InterceptCutoff, 4=PitManeuver, 5=Roadblock)
    int   tactic = 0;
    float doorOpenAngle = 0.0f;
    bool  yelpMode = false;
    float velX = 0.0f;
    float velZ = 0.0f;
    float pitCooldown = 0.0f; // v4.5.0: PIT maneuver cooldown so cops don't endlessly ram cars until explosion
};

struct BloodParticle
{
    XMFLOAT3 pos = { 0, 0, 0 };
    XMFLOAT3 vel = { 0, 0, 0 };
    float size = 0.14f;
    float life = 0.0f;
};

struct BloodDecal
{
    XMFLOAT3 pos = { 0, 0, 0 };
    float radius = 0.65f;
    float life = 18.0f;
};

struct ArenaNpcFighter
{
    int speciesIdx = 1;
    XMFLOAT3 pos = { -45.0f, 0.0f, 45.0f };
    float yaw = 0.0f;
    float hp = 220.0f;
    float maxHp = 220.0f;
    float attackTimer = 1.6f;
    float animTime = 0.0f;
    float moveSpeed = 0.0f;
};

struct CashPickup
{
    XMFLOAT3 pos = { 0, 0, 0 };
    int value = 25;
    bool collected = false;
    bool isStash = false;
};

struct MedkitPickup
{
    XMFLOAT3 pos = { 0, 0, 0 };
    bool collected = false;
    float respawnTimer = 0.0f;
};

struct BuildingDamageSite
{
    XMFLOAT3 pos = { 0, 0, 0 };     // impact point on building wall
    XMFLOAT3 normal = { 0, 0, 1 };  // outward normal from wall face
    float hitHeight = 2.6f;         // height of breach center
    float breachW = 3.2f;
    float breachH = 2.8f;
    float damage = 1.0f;            // 1.0..3.0 progressive damage, heals down to 0.0
    float age = 0.0f;
    bool crewDispatched = false;
    bool isBrick = true;
    CrewWorker workers[3];
};

enum class ToolSlot
{
    Axe = 0,
    Pickaxe = 1,
    TamingRope = 2,
    TranqBow = 3,
    HandsRoar = 4,
    Sword = 5,
    Pistol = 6,
    Shotgun = 7,
    AssaultRifle = 8,
    SniperRifle = 9,
    RocketLauncher = 10,
    Count = 11
};

struct GameConfig
{
    float walkSpeed = 8.8f;
    float sprintSpeed = 14.8f;
    float dinoRideSpeed = 11.5f;
    float jumpSpeed = 8.4f;
    float flightSpeed = 24.0f;
    float flightClimbSpeed = 12.0f;
    float flightMaxAltitude = 340.0f;
    float cameraSensitivityX = 2.55f;
    float cameraSensitivityY = 1.90f;
    float aimFov = 46.0f;
    float deadzone = 0.15f;
    float cityGridHalfExtent = 710.0f;
    int   wildDinoCount = 8;
    float predatorAggroRange = 34.0f;
    float predatorChaseSpeed = 10.5f;
    int   trafficCount = 36;
    int   pedestrianCount = 160;
    float dayLengthSeconds = 3600.0f;
    float dinoCrashMinSpeed = 6.5f;
    float buildingMaxHp = 100.0f;
    float crewArrivalSeconds = 15.0f;
    float crewRepairSeconds = 22.0f;
    float sunIntensity = 1.0f;
    float ambientIntensity = 1.0f;
    float bloomStrength = 0.24f;
    float exposure = 1.05f;
    float hungerDrainRate = 0.18f;
    float restDrainRate = 0.12f;
    float agingRate = 0.15f;
    float xpMultiplier = 1.0f;
    float playerXpRate = 0.30f;
    float wantedDecaySeconds = 20.0f;
    float wantedHeatDecayPerSec = 4.5f;
    float wantedStar1Heat = 90.0f;
    float wantedStar2Heat = 185.0f;
    float wantedStar3Heat = 285.0f;
    float wantedStar4Heat = 385.0f;
    float wantedStar5Heat = 470.0f;
    float policeChaseSpeed = 11.5f;
    int   policeMaxUnits = 8;
    int   policeBustedFine = 40;
    float policeAccuracy = 0.90f; // v2.4: 10% less accurate cops
    float healthRegenDelay = 12.0f;
    float playerHealthRegenRate = 0.85f;
    float dinoHealthRegenRate = 0.80f;
    int   dinoReviveBaseCost = 150;
    int   dinoRevivePerLevelCost = 25;
    float upgradeCostScale = 1.0f;
    bool  goreEffects = true;
};

enum class MenuMode
{
    None = 0,
    Inventory,
    DinoCare,
    Shop,
    QuestBoard,
    ArenaSetup,
    Pause,
    Settings,
    Customize,
    WorldMap,
    BankAtm,
    Trade,
    RaceSetup,
    HouseStorage,
    CarModGarage,
    ArenaModeSelect,   // v4.2.0 either/or: Classic Arena Battle vs Pokemon-Style Dino Battle (+ Trainer Prep)
    TrainerPrep,       // v4.2.0 Dino Trainer Prep / Loadout
    PokemonBattle,     // v4.2.0 Pokemon-style 4-move battle command menu
    PokemonSwitch,     // v4.2.0 switch dino list
    PokemonBetween     // v4.2.0 between-battle menu (prep / next rival / leave)
};

enum class PromptKind
{
    None = 0,
    PickupEgg,
    MountDino,
    DismountDino,
    OpenShop,
    OpenQuestBoard,
    HarvestTree,
    HarvestMineral,
    BuildHouse,
    EnterArena,
    CareerMission,
    WdShopSupply,
    StealCar,
    BuyOrOpenHouse,
    BuyDealershipCar,
    EnterDinoRace,
    TameWildDino,
    ExitArena,
    HouseSafe,
    InteriorInteract,
    OpenModGarage,
    GreetCelebrity
};

struct CutsceneBeat
{
    std::string speaker;
    std::string role;
    std::string line;
    XMFLOAT3 camOffset = { 5.5f, 3.2f, 7.5f };
    XMFLOAT3 lookAt = { 0.0f, 1.8f, 0.0f };
};

struct PlayerState
{
    int playerIndex = 0;
    XMFLOAT3 pos = { 0, 0, -140.0f };
    float velX = 0.0f;
    float velZ = 0.0f;
    float velY = 0.0f;
    bool  grounded = true;
    bool  isFlying = false;
    float flightRoll = 0.0f;
    float flightPitch = 0.0f;
    float turnLean = 0.0f;
    float forwardLean = 0.0f;
    float prevMoveSpeed = 0.0f;
    int   reserveAmmo[6] = { 96, 36, 150, 40, 12, 80 };
    float flapPhase = 0.0f;
    float flapAmp = 0.0f;
    float glideBlend = 0.0f;
    float fallPeakY = 0.0f;
    // v4.5.0: Auto-parachute on flying dino bail-out + crosshair-aligned world aim target
    bool  hasParachute = false;
    bool  parachuteOpen = false;
    XMFLOAT3 aimWorldTarget = { 0, 1.7f, 20.0f };
    bool  aimTargetValid = false;
    bool  wasAirborneOnFoot = false;
    float arenaReentryCooldown = 0.0f;
    bool  climbing = false;
    XMFLOAT3 climbNormal = { 0, 0, 1 };
    float climbTopY = 0.0f;
    float parkourRollTimer = 0.0f;
    float ledgeGrabTimer = 0.0f;
    bool  swimming = false;
    float swimPhase = 0.0f;
    bool  worldMapFullScreen = false;
    int   inInteriorSlot = -1; // 0..4 = Houses, 5..9 = Public OKC Buildings
    std::string inInteriorName;
    XMFLOAT3 interiorReturnPos = { 0.0f, 0.0f, 0.0f };
    float doorCooldown = 0.0f;
    float doorPushTimer = 0.0f;
    float pursuitResistTimer = 0.0f;
    bool  lethalAuthorized = false;
    float yaw = 3.14159f;
    float camYaw = 3.14159f;
    float camPitch = 0.22f;
    int   cameraMode = 0; // 0=WIDE, 1=FAR, 2=CLOSE, 3=FIRST-PERSON (cycled with RS)
    float animTime = 0.0f;
    float moveSpeed = 0.0f;
    bool  isMoving = false;
    bool  isSprinting = false;
    bool  isAiming = false;
    float footstepTimer = 0.0f;
    float dodgeTimer = 0.0f;
    float attackFlash = 0.0f;
    float weaponFireCooldown = 0.0f;
    float weaponRecoil = 0.0f;
    float meleeContactAlign = 0.0f; // v4.4.0 strike-target arm alignment toward opponent
    float adsBlend = 0.0f;          // v4.4.0 smooth ADS blend
    float careActionTimer = 0.0f;
    int   careActionKind = 0; // 1=FeedTreat, 2=PetDino, 3=Pickup/Saddle
    int   magAmmo[5] = { 12, 6, 30, 5, 1 }; // Pistol, Shotgun, Rifle, Sniper, RPG
    float reloadTimer = 0.0f;
    float reloadDuration = 1.5f;
    int   reloadWeaponIdx = -1;
    float cameraShakeTimer = 0.0f;
    float cameraTrauma = 0.0f;          // v4.0.0: quadratic-decay Perlin/sinusoidal impact trauma (0..1)
    float steerLookAhead = 0.0f;        // v4.0.0: subtle dynamic steering look-ahead offset
    float fieldAbilityCooldown = 0.0f;  // v4.0.0: active dino Field Ability cooldown
    float fieldAbilityMaxCooldown = 8.0f;
    float fieldAbilityActiveTimer = 0.0f;
    DinoFieldAbility activeFieldAbility = DinoFieldAbility::None;
    float packScentTimer = 0.0f;        // v4.0.0: Velociraptor Pack Scent beacon highlight timer
    bool  inThermalUpdraft = false;     // v4.0.0: Devon Tower / Downtown aerodynamic thermal updraft
    bool  landingFlareActive = false;   // v4.0.0: Automatic landing talon flare active
    float recoilVelX = 0.0f;
    float recoilVelZ = 0.0f;
    int   wantedStars = 0;       // 0..5 GTA Wanted Level
    float wantedHeat = 0.0f;     // 0..500 gradual heat meter
    float wantedDecayTimer = 0.0f;
    float bustProgress = 0.0f;   // 0..1 police arrest progress bar at 1 star
    float damageFlashTimer = 0.0f;
    float healFlashTimer = 0.0f;
    float timeSinceLastDamage = 99.0f;
    float respawnTimer = 0.0f;
    bool  respawnWasArena = false;
    bool  respawnWasBusted = false;
    float respawnFadeAlpha = 0.0f;
    std::string respawnBanner;

    int   level = 1;
    int   xp = 0;
    float hp = 120.0f;
    float maxHp = 120.0f;
    float stamina = 100.0f;
    int   coins = 150;
    int   bankBalance = 0;

    // Inventory & Saddlebags
    int wood = 4;
    int minerals = 2;
    int treats = 5;
    int medkits = 2;
    int ropes = 3;
    int tranqAmmo = 8;
    int saddles = 1;
    int armorTokens[3] = { 0, 0, 0 };
    int axeTier = 1;
    int pickTier = 1;
    int houseLevel = 0; // 0..3

    ToolSlot equippedTool = ToolSlot::Axe;
    uint32_t ownedWeaponsMask = 0x1Fu;
    uint32_t seenTipsMask = 0u;

    int skinIdx   = 0;
    int hairIdx   = 0;
    int jacketIdx = 0;
    int pantsIdx  = 0;
    int hatStyle  = 0;

    std::vector<OwnedDino> dinos;
    int activeDinoIdx = 0;
    int ridingDinoIdx = -1;
    int drivingVehicleIdx = -1;
    // v3.1.0: animated car door entry/exit (no instant teleport) + dino vocalization timers
    int   carAnimVehicleIdx = -1;
    int   carAnimPhase = 0;        // 0=none, 1=entering, 2=exiting
    float carAnimTimer = 0.0f;
    bool  carDoorCloseSfxDone = false;
    float dinoVocalTimer = 4.0f;
    float lastFlapSin = 0.0f;

    // v2.4 Physical swing / punch combo & true reticle-ray aiming state
    float swingAnimTimer = 0.0f;
    float swingAnimDuration = 0.42f;
    int   swingAnimKind = 0; // 1=AxeChop, 2=Pickaxe, 3=Sword, 4=PunchL, 5=PunchR, 6=Uppercut
    int   punchCombo = 0;
    float punchComboTimer = 0.0f;
    float staggerTimer = 0.0f;
    XMFLOAT3 aimRayOrigin = { 0, 1.7f, 0 };
    XMFLOAT3 aimRayDir    = { 0, 0, 1 };
    XMFLOAT3 aimHitPoint  = { 0, 1.7f, 20.0f };
    // v3.2.0 audit fix: mirrors of the renderer's third-person camera smoothing state so the
    // aim ray is cast from the same over-the-shoulder camera the player sees.
    float aimCamLazyOffset = 0.0f;
    float aimCamSmoothSpeed = 0.0f;

    // v2.4 Interactive Full-Screen Map pan/zoom & custom GPS waypoint
    float mapPanX = 0.0f;
    float mapPanZ = 0.0f;
    float mapZoom = 1.0f;
    bool  hasCustomWaypoint = false;
    XMFLOAT3 customWaypoint = { 0, 0, 0 };

    // v2.4 Oversized Instanced Paycom Center Battle Arena return pos
    bool  inInstancedArena = false;
    XMFLOAT3 preArenaPos = { -45.0f, 0.0f, 8.0f };

    MenuMode menu = MenuMode::None;
    int menuCursor = 0;
    int menuScroll = 0;
    int activeShopIdx = 0;

    PromptKind promptKind = PromptKind::None;
    std::string promptText;
    XMFLOAT3 promptWorldPos = { 0, 0, 0 };
    int promptTargetIdx = -1;

    bool inArenaZone = false;
    bool arenaActive = false;
    int  arenaBattleType = 0;
    int  arenaNpcSpeciesIdx = 1;
    int  arenaNpcCount = 1;
    int  arenaDifficulty = 1; // 0=ROOKIE, 1=PRO, 2=VETERAN, 3=APEX CHAMPION
    int  activeHouseIdx = -1;
    // v2.4: Bareback Bucking / Rodeo Taming!
    int   tamingWildIdx = -1;
    float tameProgress = 0.0f;
    float tameBalance = 0.0f;
    float tameBuckDir = 1.0f;
    float tameBuckTimer = 0.0f;
    float arenaNpcHp = 220.0f;
    float arenaNpcMaxHp = 220.0f;
    XMFLOAT3 arenaNpcPos = { -45.0f, 0.0f, 45.0f };
    float arenaNpcYaw = 0.0f;
    float arenaNpcAttackTimer = 1.5f;
    float arenaPlayerAttackCooldown = 0.0f;
    std::vector<ArenaNpcFighter> arenaNpcs;

    float menuNavCooldown = 0.0f;

    // Mission-only per-player widescreen letterbox cutscene state
    bool inCutscene = false;
    int  cutsceneChapter = -1;
    bool cutsceneIsOutro = false;
    int  cutsceneBeatIdx = 0;
    float cutsceneTimer = 0.0f;
    std::vector<CutsceneBeat> cutsceneBeats;

    // Non-blocking first-time How-To control tip banner
    std::string howToTipText;
    float howToTipTimer = 0.0f;

    std::string toastText;
    float toastTimer = 0.0f;

    // v3.4.0: Road-Graph A* Turn-by-Turn OKC GPS Navigation & Right-Stick Rear-Look
    std::vector<XMFLOAT2> gpsPath;
    std::string gpsTurnText;
    std::string currentStreetName;
    float gpsUpdateTimer = 0.0f;
    float rearLookOffset = 0.0f;
    bool  wastedFlag = false;

    // v4.2.0 Pokemon-Style Dino Battle per-player state
    bool  pkInBattle = false;       // this player is inside the Pokemon-style battle instance
    int   pkSide = -1;              // 0 = west platform trainer, 1 = east platform trainer, -1 = spectator
    int   pkPrepDino = 0;           // Trainer Prep selected party dino
    int   pkPrepReturn = 0;         // 0 = mode select, 1 = between battles, 2 = close to world
    MenuMode pkPauseReturn = MenuMode::None; // v4.2.0 Pokemon menu to restore when resuming from Pause
    int   pkRivalWins = 0;          // progressive OKC rival ladder progress (persisted)
    int   pkBattleWins = 0;         // total Pokemon-style wins (persisted)
};

struct QuestProgress
{
    int count = 0;
    bool completed = false;
};


enum class WeatherKind { Clear = 0, PartlyCloudy = 1, Overcast = 2, Rain = 3, Thunderstorm = 4 };

struct WeatherState
{
    WeatherKind kind = WeatherKind::Clear;
    WeatherKind nextKind = WeatherKind::PartlyCloudy;
    float timer = 360.0f;
    float rainIntensity = 0.0f;
    float wetness = 0.0f;
    float overcast = 0.0f;
    float lightningFlash = 0.0f;
    float thunderTimer = 14.0f;
};

struct TradeOffer
{
    std::vector<bool> dinoMask;
    int coins = 0, medkits = 0, treats = 0, wood = 0, minerals = 0;
    bool ready = false;
};

struct TradeSession
{
    bool active = false;
    int pA = 0, pB = 1;
    TradeOffer offers[2];
};

struct AiRacer
{
    int speciesIdx = 0;
    XMFLOAT3 pos = { 0, 0, 0 };
    float yaw = 0.0f, speed = 15.0f, animTime = 0.0f;
    int checkpoint = 0;
    bool finished = false;
    float finishTime = 0.0f;
};

struct DinoRaceState
{
    bool active = false;
    int mode = 0;
    float countdown = 0.0f, elapsed = 0.0f, finishBannerTimer = 0.0f;
    std::string finishBanner;
    std::vector<XMFLOAT3> checkpoints;
    bool playerInRace[MAX_LOCAL_PLAYERS] = {};
    int playerCheckpoint[MAX_LOCAL_PLAYERS] = {};
    bool playerFinished[MAX_LOCAL_PLAYERS] = {};
    float playerFinishTime[MAX_LOCAL_PLAYERS] = {};
    int playerPlace[MAX_LOCAL_PLAYERS] = {};
    std::vector<AiRacer> aiRacers;
};

struct BuildingDoor
{
    std::string name;
    XMFLOAT3 doorPos = { 0, 0, 0 };
    XMFLOAT3 exitPos = { 0, 0, 0 };
    int interiorSlot = 5; // 5=Retail, 6=OfficeLobby, 7=Diner, 8=Warehouse, 9=Garage
};

struct BuyableHouse
{
    std::string name;
    XMFLOAT3 pos = { 0, 0, 0 };
    float yaw = 0.0f;
    int price = 600;
    int ownerPlayerIdx = -1;
    XMFLOAT4 wallColor = { 0.86f, 0.84f, 0.78f, 1.0f };
    XMFLOAT4 roofColor = { 0.32f, 0.24f, 0.20f, 1.0f };
    int storedCoins = 0, storedMedkits = 0, storedTreats = 0, storedWood = 0, storedMinerals = 0;
};


// ---------------------------------------------------------------------------
// v4.2.0 Pokemon-Style Dinosaur Arena Battle (separate mode alongside Classic Arena)
// ---------------------------------------------------------------------------
struct PkBattleDino
{
    int   ownerPlayer = -1;    // -1 = AI rival
    int   ownedIdx = -1;       // index into owner's dinos (human sides)
    int   speciesIdx = 0;
    int   stage = 2;
    int   level = 1;
    int   bond = 0;
    int   armor = 0;
    int   ability = 0;
    int   weapon = 0;
    float hp = 100.0f;
    float maxHp = 100.0f;
    float atk = 30.0f;
    float def = 20.0f;
    float spd = 10.0f;
    int   ppAbility = 5;
    int   ppWeapon = 4;
    bool  fainted = false;
    float guardBuff = 0.0f;
    float atkBuff = 1.0f;
    // v4.4.0 official Pokemon mechanics
    float spa = 30.0f;
    float spdDef = 20.0f;
    int   stageAtk = 0, stageDef = 0, stageSpA = 0, stageSpD = 0, stageSpe = 0;
    int   status = 0;           // 0 none, 1 burn, 2 paralysis, 3 poison, 4 sleep, 5 freeze
    int   statusTurns = 0;
    int   ppMove[4] = { 35, 10, 6, 20 };
    int   ppMax[4] = { 35, 10, 6, 20 };
    XMFLOAT3 pos = { 0, 0, 0 };
    XMFLOAT3 home = { 0, 0, 0 };
    float yaw = 0.0f;
    float animTime = 0.0f;
    float lunge = 0.0f;
    float hitReact = 0.0f;
    float roarPose = 0.0f;
    float summonFx = 0.0f;
    float recallFx = 0.0f;
    float recoilFx = 0.0f;
    float moveSpeed = 0.0f;
    std::string name;
};

struct PkBattleSide
{
    int   trainerPlayer = -1;  // commander player index, -1 = AI rival trainer
    std::vector<int> members;  // local player indices on this side (commander first)
    std::vector<PkBattleDino> team;
    int   active = 0;
    int   pendingCmd = -1;     // 0..3 move, 4 = switch
    int   pendingSwitch = -1;
    int   cursor = 0;
    int   switchCursor = 0;
    bool  forcedSwitch = false;
    int   rivalIdx = 0;
    std::string trainerName;
    XMFLOAT3 trainerPos = { 0, 0, 0 };
    float trainerYaw = 0.0f;
    float trainerAnim = 0.0f;
    float trainerGesture = 0.0f;
};

struct PkProjectile
{
    bool active = false;
    XMFLOAT3 pos = { 0, 0, 0 };
    XMFLOAT3 vel = { 0, 0, 0 };
    float life = 0.0f;
    int kind = 0;
    int targetSide = 0;
};

struct PkDamageNumber
{
    XMFLOAT3 pos = { 0, 0, 0 };
    int amount = 0;
    float life = 0.0f;
    bool crit = false;
    std::string label;
};

struct PokemonBattleState
{
    bool  active = false;
    int   phase = 0;        // 0 intro, 1 choose, 2 execute, 3 forced switch, 4 result, 5 between battles
    float timer = 0.0f;
    bool  pvp = false;
    int   rivalIdx = 0;
    PkBattleSide sides[2];
    int   order[2] = { 0, 1 };
    int   execIdx = 0;
    int   execStep = 0;
    float execTimer = 0.0f;
    int   turnCount = 0;
    int   winnerSide = -1;
    PkProjectile proj;
    std::vector<PkDamageNumber> dmgNumbers;
    std::string banner;
    float bannerTimer = 0.0f;
    std::string logLine;
    float logTimer = 0.0f;
    float camFocus = 0.0f;  // -1 west dino .. +1 east dino, 0 wide
    float camShake = 0.0f;
    float fxFlash = 0.0f;
    unsigned int rngState = 0x9e3779b9u; // v4.4.0 battle RNG (crits, status, accuracy)
    XMFLOAT3 fxPos = { 0, 0, 0 };
    int   fxKind = 0;
};

class GameplayState
{
public:
    bool LoadData(const AssetResolver& resolver);
    void InitNewGame(int activePlayers);
    void EnsurePlayerCount(int activePlayers);

    void UpdatePlayer(
        int pIdx,
        const PlayerInputState& in,
        float dt,
        float totalTime,
        const std::vector<AABB>& colliders,
        AudioEngine& audio,
        bool& outRequestSave,
        bool& outRequestUpdateCheck,
        bool& outRequestExit,
        bool& outRequestNewGame,
        float& inOutDaySpeed
    );

    void UpdateWorldGameplay(
        float dt,
        float totalTime,
        int activePlayers,
        const std::vector<AABB>& colliders,
        AudioEngine& audio
    );

    bool TryArenaPvpAttack(PlayerState& attacker, float dmg, AudioEngine& audio);
    void StartOrJoinInstancedArena(PlayerState& p, int activePlayers, AudioEngine& audio);
    void ExitInstancedArena(PlayerState& p);
    void EnterInterior(PlayerState& p, int slot, const std::string& name, const XMFLOAT3& returnPos, AudioEngine& audio);
    void ExitInterior(PlayerState& p, AudioEngine& audio);
    int  DrawRandomEggSpecies();
    void ApplyVehiclePressurePointImpact(WorldVehicle& v, const XMFLOAT3& contactWorld, const XMFLOAT2& impulseXZ, float impactSpeed, float attackerMass, AudioEngine& audio, float extraHpDamage = 0.0f);
    bool EvaluateBulletVsOccupiedVehicle(WorldVehicle& v, const XMFLOAT3& shotOrigin, const XMFLOAT3& shotDir, float maxDist, float bulletDmg, AudioEngine& audio, bool& outHitDriver);
    void InitVehicles();
    // v2.4: Progressive accelerating coin upgrade costs, Weather, Trading, Racing, Houses, Bareback Taming & Ecosystem AI!
    int GetDinoAttrUpgradeCost(int currentLv) const
    {
        static const int kCosts[5] = { 150, 400, 1000, 2500, 6000 };
        if (currentLv < 0 || currentLv >= 5) return 0;
        return std::max(50, static_cast<int>(std::lround(kCosts[currentLv] * cfg.upgradeCostScale)));
    }
    int GetDinoArmorUpgradeCost(int currentTier) const
    {
        static const int kCosts[5] = { 250, 700, 1800, 4500, 10000 };
        if (currentTier < 0 || currentTier >= 5) return 0;
        return std::max(100, static_cast<int>(std::lround(kCosts[currentTier] * cfg.upgradeCostScale)));
    }
    static const char* GetArmorTierName(int tier) { static const char* kN[6] = { "NONE", "LEATHER", "IRON", "STEEL", "TITANIUM", "APEX GOLD" }; return kN[std::clamp(tier, 0, 5)]; }
    static const char* GetArenaDifficultyName(int diff) { static const char* kN[4] = { "ROOKIE", "PRO", "VETERAN", "APEX CHAMPION" }; return kN[std::clamp(diff, 0, 3)]; }
    static const char* GetWeatherName(WeatherKind wk) { static const char* kN[5] = { "CLEAR", "PARTLY CLOUDY", "OVERCAST", "RAIN", "STORM" }; return kN[std::clamp(static_cast<int>(wk), 0, 4)]; }
    static std::string GetOkcDistrictName(float x, float z)
    {
        if (x > 160.0f && z > -240.0f && z < 240.0f) return "BRICKTOWN";
        if (z < -260.0f && std::fabs(x) < 340.0f)    return "MIDTOWN / AUTO ALLEY";
        if (z > 240.0f && z < 650.0f && std::fabs(x) < 360.0f) return "SCISSORTAIL / I-40 CORRIDOR";
        if (z >= 650.0f)                              return "SOUTH OKC / SE 83RD";
        if (std::fabs(x) <= 220.0f && std::fabs(z) <= 240.0f)  return "DOWNTOWN OKC";
        if (x < -260.0f)                              return "WEST OKC / WHEELER";
        return "OKLAHOMA CITY";
    }
    static int GetArenaRewardCoins(int diff) { static const int kC[4] = { 150, 350, 750, 1600 }; return kC[std::clamp(diff, 0, 3)]; }
    static int GetArenaRewardXp(int diff)    { static const int kX[4] = {  60, 120, 220,  400 }; return kX[std::clamp(diff, 0, 3)]; }
    bool IsSpeciesCarnivore(int speciesIdx) const
    {
        if (speciesIdx < 0 || speciesIdx >= static_cast<int>(species.size())) return false;
        const std::string& id = species[speciesIdx].id;
        return id == "trex" || id == "velociraptor" || id == "spinosaurus" || id == "dilophosaurus" || id == "carnotaurus" || id == "allosaurus" || id == "pteranodon" || id == "quetzalcoatlus";
    }
    bool IsSpeciesHeavy(int speciesIdx) const
    {
        if (speciesIdx < 0 || speciesIdx >= static_cast<int>(species.size())) return false;
        return species[speciesIdx].targetHeight >= 2.8f;
    }
    float GetDinoSpeedMult(const OwnedDino& d) const   { return 1.0f + 0.08f * static_cast<float>(std::clamp(d.speedLv, 0, 5)); }
    float GetDinoAttackMult(const OwnedDino& d) const  { return 1.0f + 0.14f * static_cast<float>(std::clamp(d.attackLv, 0, 5)) + 0.10f * static_cast<float>(std::clamp(d.armorTier, 0, 5)); }
    float GetDinoStaminaMult(const OwnedDino& d) const { return 1.0f + 0.15f * static_cast<float>(std::clamp(d.staminaLv, 0, 5)); }
    float GetDinoHpMult(const OwnedDino& d) const      { return 1.0f + 0.15f * static_cast<float>(std::clamp(d.hpLv, 0, 5)) + 0.18f * static_cast<float>(std::clamp(d.armorTier, 0, 5)); }
    float GetDinoDamageReduction(const OwnedDino& d) const { return std::clamp(0.10f * static_cast<float>(std::clamp(d.armorTier, 0, 5)), 0.0f, 0.55f); }

    int GetTradeSide(int playerIdx) const { if (!trade.active) return -1; if (trade.pA == playerIdx) return 0; if (trade.pB == playerIdx) return 1; return -1; }
    void StartTrade(int pA, int pB, AudioEngine& audio);
    void CancelTrade(AudioEngine& audio);
    void ExecuteTrade(AudioEngine& audio);
    void StartDinoRace(int mode, int initiatorIdx, int activePlayers, AudioEngine& audio);
    void UpdateDinoRace(float dt, int activePlayers, const std::vector<AABB>& colliders, AudioEngine& audio);
    int GetPlayerRaceRank(int pi) const;
    void InitBuyableHouses();
    void SpawnAutoAlleyDealershipCars();
    void UpdateWildDinoEcosystem(float dt, float totalTime, int activePlayers, const std::vector<AABB>& colliders, AudioEngine& audio);
    bool UpdateBarebackTaming(PlayerState& p, const PlayerInputState& in, float dt, float totalTime, const std::vector<AABB>& colliders, AudioEngine& audio);
    void UpdateOklahomaWeather(float dt, float totalTime, AudioEngine& audio);

    XMFLOAT3 raceStartPos = { 0.0f, 0.0f, 180.0f };
    TradeSession trade;
    DinoRaceState race;
    std::vector<BuyableHouse> houses;
    std::vector<BuildingDoor> buildingDoors;
    WeatherState weather;
    float lastTimeOfDay = 10.5f / 24.0f;
    int   lastActivePlayers = 1;

    int  GetDinoReviveCost(const OwnedDino& d) const;

    static const char* GetToolName(ToolSlot s);
    static const char* GetCareerHowToTip(const std::string& targetType);
    static int   GetWeaponMagIndex(ToolSlot s);
    static int   GetWeaponMagSize(ToolSlot s);
    static float GetWeaponReloadTime(ToolSlot s);
    void  TriggerRpgExplosion(const XMFLOAT3& pos, const XMFLOAT3& normal, int ownerPlayerIdx, AudioEngine& audio);
    float GetDinoEffectiveHeight(const OwnedDino& d) const;
    float GetDinoEffectiveDamage(const OwnedDino& d) const;
    float GetDinoEffectiveMaxHp(const OwnedDino& d) const;
    float GetDinoBodyRadius(int speciesIdx, int stage) const;
    float GetDinoStrideLength(int speciesIdx, int stage) const;
    XMFLOAT3 GetDinoSaddleWorldPos(const OwnedDino& d) const;
    // Saddle point transformed by the ridden dinosaur's bank (roll) and pitch, plus optional ground lift.
    XMFLOAT3 GetDinoSaddleWorldPos(const OwnedDino& d, float bankRoll, float bankPitch, float liftY) const;
    void  TriggerBuildingImpact(const XMFLOAT3& impactPos, const XMFLOAT3& pushNormal, float intensity, PlayerState* shaker, AudioEngine& audio, float hitHeight = 2.6f);
    void  AddWantedHeat(PlayerState& p, float heat, AudioEngine& audio);
    int   ComputeStarsFromHeat(float heat) const;
    void  SpawnBloodBurst(const XMFLOAT3& pos, int count);
    void  SpawnImpactSparks(const XMFLOAT3& pos, const XMFLOAT3& normal, int count, const XMFLOAT4& color);
    void  SpawnDustBurst(const XMFLOAT3& pos, const XMFLOAT3& normal, int count);
    void  TriggerPlayerDown(PlayerState& p, const std::string& banner, bool bustedFine, AudioEngine& audio);
    void  SeparateDinosaurs(int activePlayers, const std::vector<AABB>& colliders);
    void  InitPedestrians();
    void  EnsureEggsOutsideColliders(const std::vector<AABB>& colliders);
    void  StartMissionCutscene(PlayerState& p, int chapterIdx, bool isOutro, AudioEngine& audio);

    // Real Oklahoma City world landmarks (aligned 1:1 with assets/textures/okc_satellite.jpg!)
    XMFLOAT3 arenaCenter     = {  -67.5f, 0.0f,   67.5f }; // Paycom Center (Battle Arena!)
    float    arenaRadius     = 45.0f;
    XMFLOAT3 devonTowerPos   = { -412.5f, 0.0f, -457.5f }; // Devon Energy Center
    XMFLOAT3 myriadPos       = { -457.5f, 0.0f, -232.5f }; // Myriad Botanical Gardens & Crystal Bridge
    XMFLOAT3 scissortailPos  = { -292.5f, 0.0f,  210.0f }; // Scissortail Park & Skydance Bridge
    XMFLOAT3 bricktownPos    = {  408.0f, 0.0f,  -90.0f }; // Bricktown & Bricktown Canal
    XMFLOAT3 autoAlleyPos    = {   15.0f, 0.0f, -615.0f }; // Automobile Alley (Broadway Ave)
    XMFLOAT3 wdShopPos       = {   60.0f, 0.0f,  562.5f }; // 807 SE 83rd St, OKC (WD Distributing!)
    XMFLOAT3 housePlotPos    = {  202.5f, 0.0f, -187.5f }; // Player Home Plot near Downtown/Bricktown
    XMFLOAT3 questBoardPos[2] = { { 18.0f, 0.0f, -192.0f }, { 337.5f, 0.0f, -90.0f } };

    std::vector<EvolutionStageDef> stages;
    std::vector<DinoSpeciesDef> species;
    std::vector<ShopDef> shops;
    std::vector<QuestDef> quests;
    std::vector<QuestProgress> questProgress;

    GameConfig cfg;
    float userCameraSensMul = 1.0f;
    float userSoundVolume = 1.0f;
    bool  userGoreEffects = true;
    bool  newGameConfirmArmed = false;

    std::vector<CareerChapterDef> careerChapters;
    int  careerChapter = 0;
    int  careerStage = 0;
    int  careerStageProgress = 0;
    bool careerActive = false;
    int  careerProgress = 0;
    const CareerStageDef* GetActiveCareerStage() const;
    bool GetWaterSurfaceY(float x, float z, float& outWaterY) const;

    PlayerState players[MAX_LOCAL_PLAYERS];
    std::vector<WildDino> wildDinos;
    // v4.4.0 Animal Control containment response after a carnivore eats someone
    struct ContainmentResponse
    {
        bool  active = false;
        int   phase = 0;       // 0 arrive, 1 tranquilizer darts, 2 containment box, 3 helicopter airlift, 4 fight-back
        int   dinoIdx = -1;
        float timer = 0.0f;
        float heliY = 60.0f;
        float boxLift = 0.0f;
        int   responders = 4;
        int   respondersDown = 0;
        bool  foughtBack = false;
        XMFLOAT3 pos = { 0, 0, 0 };
        XMFLOAT3 responderPos[4] = {};
        float dartTimer = 0.0f;
    };
    ContainmentResponse containment;
    float hitStopTimer = 0.0f; // v4.4.0 brief melee hit-stop
    void UpdateCarnivoreHuntsAndContainment(float dt, int activePlayers, const std::vector<AABB>& colliders, AudioEngine& audio);
    std::vector<Pedestrian> pedestrians;
    std::vector<EggPickup> eggs;
    std::vector<int> recentEggSpots;
    int PickFreshEggSpot(const std::vector<int>& activeSpots);
    struct SavedBuildingState
    {
        int id = -1;
        float hp = 0.0f;
        float maxHp = 0.0f;
        int damageStage = 0;
        bool collapsing = false;
        bool collapsed = false;
        float rebuildDaysDone = 0.0f;
        float rebuildDaysTotal = 0.0f;
    };
    std::vector<DestructibleBuilding> destructibleBuildings;
    std::vector<SavedBuildingState> pendingLoadedBuildings;
    bool buildingMeshDirty = false;
    void DamageDestructibleBuildingAt(const XMFLOAT3& impactPos, const XMFLOAT3& normal, float damageAmount, float hitHeight, PlayerState* attacker, AudioEngine& audio);
    std::mt19937 eggRng;
    std::vector<int> eggSpeciesBag;
    bool eggRngSeeded = false;
    float policeWaveTimer = 0.0f;
    std::vector<ResourceNode> resources;
    std::vector<DebrisChunk> debris;
    std::vector<DustPlume> dustPlumes;
    std::vector<SkidMark> skidMarks;
    std::vector<BulletTracer> bulletTracers;
    std::vector<MuzzleFlash> muzzleFlashes;
    std::vector<ImpactSpark> impactSparks;
    std::vector<WoodLogPickup> woodLogPickups;
    std::vector<ShellCasing> shellCasings;
    std::vector<WorldVehicle> vehicles;
    std::vector<MedkitPickup> medkitPickups;

    // Oversized Instanced Paycom Center Battle Arena (160m x 160m stadium far from city map)
    static constexpr float ARENA_INST_X = 2400.0f;
    static constexpr float ARENA_INST_Z = 0.0f;
    static constexpr float ARENA_INST_RADIUS = 76.0f;
    static constexpr float HOUSE_INST_X      = -2400.0f;
    static constexpr float HOUSE_INST_Z_STEP = 80.0f;
    static constexpr float WORLD_MIN_X = -1150.0f;
    static constexpr float WORLD_MAX_X =  1150.0f;
    static constexpr float WORLD_MIN_Z = -1450.0f;
    static constexpr float WORLD_MAX_Z =   720.0f;
    std::vector<ExplosionFx> explosions;
    std::vector<BuildingDamageSite> damageSites;
    struct KnockedProp { XMFLOAT3 pos = { 0, 0, 0 }; float fallYaw = 0.0f; float fallAngle = 0.0f; };
    std::vector<KnockedProp> knockedProps;
    std::vector<PoliceUnit> policeUnits;
    std::vector<CashPickup> cashPickups;
    std::vector<BloodParticle> bloodParticles;
    std::vector<BloodDecal> bloodDecals;
    CityIncident incident;

    float incidentCooldown = 25.0f;

    // v3.4.0: 8m Spatial Hash Grids (zero O(N^2) tangling!), breakable median bushes & A* GPS
    physics::SpatialHashGrid bldGrid;
    bool bldGridBuilt = false;
    std::vector<AABB> cachedColliders;
    physics::SpatialHashGrid pedGrid;
    physics::SpatialHashGrid vehGrid;
    std::vector<BreakableBush> breakableBushes;

    // v4.0.0: Living OKC City (synchronized 3-color traffic signals, destructible hydrants + water geysers, endgame)
    enum class SignalPhase { NSGreen = 0, NSYellow, EWGreen, EWYellow };
    struct DestructibleHydrant
    {
        XMFLOAT3 pos = { 0, 0, 0 };
        bool     broken = false;
        float    geyserTimer = 0.0f;
        float    respawnTimer = 0.0f;
        float    knockedYaw = 0.0f;
        XMFLOAT3 knockedPos = { 0, 0, 0 };
        XMFLOAT3 knockedVel = { 0, 0, 0 };
    };
    struct WaterGeyserParticle
    {
        XMFLOAT3 pos = { 0, 0, 0 };
        XMFLOAT3 vel = { 0, 0, 0 };
        float    life = 0.0f;
        float    maxLife = 0.9f;
        float    size = 0.35f;
    };
    std::vector<DestructibleHydrant> destructibleHydrants;
    std::vector<WaterGeyserParticle> waterGeysers;
    bool  endgameUnlocked = false;
    int   careerStageSetupKey = -1;
    float worldSimTime = 0.0f;
    void  EnsureCareerStageSetup(PlayerState& p, AudioEngine& audio);

    DinoFieldAbility GetDinoFieldAbility(int speciesIdx) const;
    static const char* GetFieldAbilityName(DinoFieldAbility ab);
    void TriggerDinoFieldAbility(PlayerState& p, int activePlayers, const std::vector<AABB>& colliders, AudioEngine& audio);
    static SignalPhase GetTrafficSignalPhase(float simTime, float cycleOffset = 0.0f);
    void InitDestructibleHydrants();
    void UpdateDestructibleHydrants(float dt, int activePlayers, AudioEngine& audio);

    void RebuildBuildingGrid(const std::vector<AABB>& colliders);
    void TriggerCrashPanic(const XMFLOAT3& pos, float radius);
    void UpdatePlayerGpsRoute(PlayerState& p, float dt);

    int  ScaleDinoGrowthXp(int xpGain) const;

    // v4.2.0 Pokemon-Style Dinosaur Arena Battle
    PokemonBattleState pk;
    static constexpr float PK_PLATFORM_OFFSET_X = 56.0f;  // west/east raised trainer platforms from arena center
    static constexpr float PK_PLATFORM_DECK_Y   = 4.4f;   // deck walking surface height
    static constexpr float PK_PLATFORM_HALF_X   = 4.6f;
    static constexpr float PK_PLATFORM_HALF_Z   = 6.2f;
    static constexpr float PK_DINO_OFFSET_X     = 10.5f;  // active dinos face off on the stadium floor
    void OpenArenaModeSelect(PlayerState& p, AudioEngine& audio);
    void OpenTrainerPrep(PlayerState& p, int returnTo, AudioEngine& audio);
    void StartPokemonBattle(PlayerState& p, int activePlayers, AudioEngine& audio);
    void UpdatePokemonBattle(float dt, int activePlayers, AudioEngine& audio);
    void HandlePokemonMenuInput(PlayerState& p, const PlayerInputState& in, AudioEngine& audio);
    void LeavePokemonBattle(PlayerState& p, AudioEngine& audio);
    void ForfeitPokemonBattle(PlayerState& p, AudioEngine& audio); // v4.2.0 pause-menu forfeit / leave during a Pokemon battle
    void ResumeFromPauseMenu(PlayerState& p);                     // v4.2.0 resume returns to the Pokemon battle menu it paused from
    void RestoreBenchedPokemonDinos(PlayerState& p);              // v4.2.0 bring underground (y=-60) benched party dinos back to city ground
    void RemoveRentalDinos(PlayerState& p);
    int  PkSideOfPlayer(const PlayerState& p) const;
    XMFLOAT3 PkPlatformStandPos(int side) const;
    static const char* PkArmorName(int tier);
    static int PkArmorCost(int tier);
    const char* PkAbilityName(int speciesIdx, int slot) const;
    static const char* PkWeaponName(int slot);
    static int PkWeaponCost(int slot);
    static int PkAbilityCost(int slot);
    static const char* PkRivalName(int idx);
    static int PkTypeOf(int speciesIdx);
    static const char* PkTypeName(int type);
    static float PkTypeEffectiveness(int atkType, int defType);
    // v4.4.0 official dual-type chart
    static int PkOfficialType1(int speciesIdx);
    static int PkOfficialType2(int speciesIdx); // -1 if single type
    static const char* PkOfficialTypeName(int type);
    static float PkOfficialEffectiveness(int moveType, int defType);
    static float PkDualEffectiveness(int moveType, int defSpecies);
    int PkMoveType(int speciesIdx, int cmd, int abilitySlot) const;
    static float PkStageMult(int stage);
    static const char* PkStatusName(int status);
    static float PkCatchChance(float hp, float maxHp, int catchRate, float ballBonus, int status);
    void PkEnsureIvEv(OwnedDino& d) const;
    void PkOnLevelUp(PlayerState& p, OwnedDino& d, int oldLevel, AudioEngine& audio);
    int  PkXpForNextLevel(int level) const { return 40 + level * 22; }
    void PkComputeStats(const OwnedDino& d, PkBattleDino& out) const;
    void PkEnsureStarterRental(PlayerState& p);

private:
    void AwardXp(PlayerState& p, int xpGain, AudioEngine& audio);
    void AwardDinoXp(PlayerState& p, OwnedDino& d, int xpGain, AudioEngine& audio);
    void AdvanceQuest(PlayerState& p, const std::string& targetType, int delta, AudioEngine& audio);
    void AdvanceCareer(PlayerState& p, const std::string& targetType, int delta, AudioEngine& audio);
    void HandleMenuInput(
        PlayerState& p,
        const PlayerInputState& in,
        AudioEngine& audio,
        bool& outRequestSave,
        bool& outRequestUpdateCheck,
        bool& outRequestExit,
        bool& outRequestNewGame,
        float& inOutDaySpeed
    );
    void HandleMountToggle(PlayerState& p, AudioEngine& audio);
    void HandleContextAction(PlayerState& p, AudioEngine& audio);
    void HandleToolOrAttack(PlayerState& p, AudioEngine& audio);
    void ComputePlayerAimRay(PlayerState& p, bool holdLT, const std::vector<AABB>& colliders, bool advanceCameraState);
    void UpdateLookAtPrompt(PlayerState& p, const XMFLOAT3& camPos, const XMFLOAT3& camFwd);

};
