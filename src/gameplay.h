#pragma once
#include "asset_resolver.h"
#include "audio.h"
#include "d3d_types.h"
#include "input.h"
#include <string>
#include <vector>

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
    int   armorTier = 0;   // 0..3
    bool  isEgg = false;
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
};

struct WildDino
{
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
};

enum class PedState
{
    Walk = 0,
    Flee,
    Fight,
    KnockedOut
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
    float attackCooldown = 0.0f;
    float hitFlashTimer = 0.0f;
    float koTimer = 0.0f;
    float velX = 0.0f;
    float velZ = 0.0f;
    std::vector<XMFLOAT2> waypoints;
    size_t nextWp = 0;
    int skinIdx = 0;
    int hairIdx = 0;
    int jacketIdx = 0;
    int pantsIdx = 0;
};

struct EggPickup
{
    int speciesIdx = 0;
    XMFLOAT3 pos = { 0, 0, 0 };
    bool collected = false;
};

struct ResourceNode
{
    bool isMineral = false; // false = tree (wood), true = mineral node
    XMFLOAT3 pos = { 0, 0, 0 };
    int remaining = 4;
    float respawnTimer = 0.0f;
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
};

struct DustPlume
{
    XMFLOAT3 pos = { 0, 0, 0 };
    XMFLOAT3 vel = { 0, 0, 0 };
    float size = 0.85f;
    float life = 0.0f;
    float maxLife = 2.0f;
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
    bool  isAiming = false;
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
    float flightMaxAltitude = 140.0f;
    float cameraSensitivityX = 2.55f;
    float cameraSensitivityY = 1.90f;
    float aimFov = 46.0f;
    float deadzone = 0.15f;
    float cityGridHalfExtent = 470.0f;
    int   wildDinoCount = 8;
    float predatorAggroRange = 34.0f;
    float predatorChaseSpeed = 10.5f;
    int   trafficCount = 14;
    int   pedestrianCount = 64;
    float dayLengthSeconds = 600.0f;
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
    WorldMap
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
    WdShopSupply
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
    float velY = 0.0f;
    bool  grounded = true;
    bool  isFlying = false;
    float flightRoll = 0.0f;
    float flightPitch = 0.0f;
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
    float careActionTimer = 0.0f;
    int   careActionKind = 0; // 1=FeedTreat, 2=PetDino, 3=Pickup/Saddle
    int   magAmmo[5] = { 12, 6, 30, 5, 1 }; // Pistol, Shotgun, Rifle, Sniper, RPG
    float reloadTimer = 0.0f;
    float reloadDuration = 1.5f;
    int   reloadWeaponIdx = -1;
    float cameraShakeTimer = 0.0f;
    float recoilVelX = 0.0f;
    float recoilVelZ = 0.0f;
    int   wantedStars = 0;       // 0..5 GTA Wanted Level
    float wantedHeat = 0.0f;     // 0..500 gradual heat meter
    float wantedDecayTimer = 0.0f;
    float bustProgress = 0.0f;   // 0..1 police arrest progress bar at 1 star
    float damageFlashTimer = 0.0f;
    float respawnTimer = 0.0f;
    bool  respawnWasArena = false;
    std::string respawnBanner;

    int   level = 1;
    int   xp = 0;
    float hp = 120.0f;
    float maxHp = 120.0f;
    float stamina = 100.0f;
    int   coins = 150;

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
};

struct QuestProgress
{
    int count = 0;
    bool completed = false;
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
    XMFLOAT3 arenaCenter     = {  -45.0f, 0.0f,   45.0f }; // Paycom Center (Battle Arena!)
    float    arenaRadius     = 30.0f;
    XMFLOAT3 devonTowerPos   = { -275.0f, 0.0f, -305.0f }; // Devon Energy Center
    XMFLOAT3 myriadPos       = { -305.0f, 0.0f, -155.0f }; // Myriad Botanical Gardens & Crystal Bridge
    XMFLOAT3 scissortailPos  = { -195.0f, 0.0f,  140.0f }; // Scissortail Park & Skydance Bridge
    XMFLOAT3 bricktownPos    = {  272.0f, 0.0f,  -60.0f }; // Bricktown & Bricktown Canal
    XMFLOAT3 autoAlleyPos    = {   10.0f, 0.0f, -410.0f }; // Automobile Alley (Broadway Ave)
    XMFLOAT3 wdShopPos       = {   40.0f, 0.0f,  375.0f }; // 807 SE 83rd St, OKC (WD Distributing!)
    XMFLOAT3 housePlotPos    = {  135.0f, 0.0f, -125.0f }; // Player Home Plot near Downtown/Bricktown
    XMFLOAT3 questBoardPos[2] = { { 12.0f, 0.0f, -128.0f }, { 225.0f, 0.0f, -60.0f } };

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
    bool careerActive = false;
    int  careerProgress = 0;

    PlayerState players[MAX_LOCAL_PLAYERS];
    std::vector<WildDino> wildDinos;
    std::vector<Pedestrian> pedestrians;
    std::vector<EggPickup> eggs;
    std::vector<ResourceNode> resources;
    std::vector<DebrisChunk> debris;
    std::vector<DustPlume> dustPlumes;
    std::vector<BulletTracer> bulletTracers;
    std::vector<MuzzleFlash> muzzleFlashes;
    std::vector<ImpactSpark> impactSparks;
    std::vector<ExplosionFx> explosions;
    std::vector<BuildingDamageSite> damageSites;
    std::vector<PoliceUnit> policeUnits;
    std::vector<CashPickup> cashPickups;
    std::vector<BloodParticle> bloodParticles;
    std::vector<BloodDecal> bloodDecals;
    CityIncident incident;

    float incidentCooldown = 25.0f;

    int  ScaleDinoGrowthXp(int xpGain) const;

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
    void UpdateLookAtPrompt(PlayerState& p, const XMFLOAT3& camPos, const XMFLOAT3& camFwd);
};
