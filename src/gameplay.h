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
    float baseSpeed = 16.0f;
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
    float hunger = 100.0f; // 0..100, drains slowly
    float rest = 100.0f;   // 0..100, drains slowly
    int   armorTier = 0;   // 0..3
    bool  isEgg = false;
    float hatchTimer = 0.0f;
    bool  following = true;
    XMFLOAT3 pos = { 0, 0, 0 };
    float yaw = 0.0f;
    float animTime = 0.0f;
    float attackTimer = 0.0f;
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
    float tameProgress = 0.0f; // 0..100
    bool  tamed = false;
    // v2.2 Predator AI state
    bool  aggro = false;
    int   targetPlayerIdx = -1;
    float roarCooldown = 0.0f;
    float attackCooldown = 0.0f;
    float hp = 160.0f;
    float respawnTimer = 0.0f;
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
    float size = 0.35f;
    float life = 0.0f;
    bool isBrick = true;
};

struct CrewWorker
{
    XMFLOAT3 pos = { 0, 0, 0 };
    XMFLOAT3 targetPos = { 0, 0, 0 };
    float yaw = 0.0f;
    float animTime = 0.0f;
};

struct PoliceUnit
{
    bool isCruiser = false;
    int targetPlayerIdx = 0;
    XMFLOAT3 pos = { 0, 0, 0 };
    float yaw = 0.0f;
    float animTime = 0.0f;
    float hp = 90.0f;
    float attackCooldown = 0.0f;
    float sirenPhase = 0.0f;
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
    XMFLOAT3 pos = { -68.0f, 0.0f, -68.0f };
    float yaw = 0.0f;
    float hp = 220.0f;
    float maxHp = 220.0f;
    float attackTimer = 1.6f;
    float animTime = 0.0f;
};

struct CashPickup
{
    XMFLOAT3 pos = { 0, 0, 0 };
    int value = 25;
    bool collected = false;
    bool isStash = false; // glowing rooftop / alley cash stash!
};

struct BuildingDamageSite
{
    XMFLOAT3 pos = { 0, 0, 0 };     // impact point on building wall
    XMFLOAT3 normal = { 0, 0, 1 };  // outward push normal from wall
    float damage = 1.0f;            // 1.0 = smashed, heals down to 0.0
    float age = 0.0f;               // seconds since impact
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
    float dinoRideSpeed = 17.5f;
    float jumpSpeed = 8.4f;
    float flightSpeed = 24.0f;
    float flightClimbSpeed = 12.0f;
    float flightMaxAltitude = 120.0f;
    float cameraSensitivityX = 2.55f;
    float cameraSensitivityY = 1.90f;
    float aimFov = 46.0f;
    float deadzone = 0.15f;
    float cityGridHalfExtent = 340.0f;
    int   wildDinoCount = 6;
    float predatorAggroRange = 34.0f;
    float predatorChaseSpeed = 11.2f;
    int   trafficCount = 12;
    int   pedestrianCount = 64;
    float dayLengthSeconds = 600.0f;
    float dinoCrashMinSpeed = 7.5f;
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
    float wantedDecaySeconds = 18.0f;
    float policeChaseSpeed = 11.5f;
    int   policeMaxUnits = 6;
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
    CareerMission
};

struct PlayerState
{
    int playerIndex = 0;
    XMFLOAT3 pos = { 0, 0, 18.0f };
    float velY = 0.0f;
    bool  grounded = true;
    bool  isFlying = false;
    float flightRoll = 0.0f;
    float flightPitch = 0.0f;
    float yaw = 3.14159f;
    float camYaw = 3.14159f;
    float camPitch = 0.24f;
    float animTime = 0.0f;
    bool  isMoving = false;
    float footstepTimer = 0.0f;
    float dodgeTimer = 0.0f;
    float attackFlash = 0.0f;
    float cameraShakeTimer = 0.0f;
    float recoilVelX = 0.0f;
    float recoilVelZ = 0.0f;
    int   wantedStars = 0;       // 0..5 GTA Wanted Level
    float wantedHeat = 0.0f;
    float wantedDecayTimer = 0.0f;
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
    uint32_t ownedWeaponsMask = 0x1Fu; // bits 0..4 starter tools always owned; bits 5..10 buyable at City Armory!

    // Per-player modern human character customization (persisted in savegame.json)
    int skinIdx   = 0; // 0..5: Light, Fair, Tan, Olive, Brown, Deep
    int hairIdx   = 0; // 0..6: Brown, Black, Blonde, Red, Pink, Blue, Silver
    int jacketIdx = 0; // 0..9: Red, Blue, Green, Black, White, Gold, Purple, Orange, Teal, Crimson
    int pantsIdx  = 0; // 0..7: Denim, Black, Khaki, Gray, Olive, Red, Navy, Tan
    int hatStyle  = 0; // 0=None, 1=Baseball Cap, 2=Beanie, 3=Cowboy Hat

    std::vector<OwnedDino> dinos;
    int activeDinoIdx = 0;
    int ridingDinoIdx = -1;

    // Per-player menu state
    MenuMode menu = MenuMode::None;
    int menuCursor = 0;
    int menuScroll = 0;
    int activeShopIdx = 0;

    // Per-player look-at prompt
    PromptKind promptKind = PromptKind::None;
    std::string promptText;
    XMFLOAT3 promptWorldPos = { 0, 0, 0 };
    int promptTargetIdx = -1;

    // Per-player Battle Arena state (strictly isolated to players inside Arena)
    bool inArenaZone = false;
    bool arenaActive = false;
    int  arenaBattleType = 0; // 0=NPC, 1=PvP, 2=Mixed Players+NPC
    int  arenaNpcSpeciesIdx = 1; // T-Rex default opponent
    int  arenaNpcCount = 1;      // 1..6 selectable NPC fighters!
    float arenaNpcHp = 220.0f;
    float arenaNpcMaxHp = 220.0f;
    XMFLOAT3 arenaNpcPos = { -68.0f, 0.0f, -68.0f };
    float arenaNpcYaw = 0.0f;
    float arenaNpcAttackTimer = 1.5f;
    float arenaPlayerAttackCooldown = 0.0f;
    std::vector<ArenaNpcFighter> arenaNpcs;

    // Transient notification per player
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

    // v2.1 Arena LOCAL PVP / MIXED: melee hit against other participating human players.
    // Returns true if another human opponent was hit.
    bool TryArenaPvpAttack(PlayerState& attacker, float dmg, AudioEngine& audio);

    static const char* GetToolName(ToolSlot s);
    float GetDinoEffectiveHeight(const OwnedDino& d) const;
    float GetDinoEffectiveDamage(const OwnedDino& d) const;
    float GetDinoEffectiveMaxHp(const OwnedDino& d) const;
    float GetDinoBodyRadius(int speciesIdx, int stage) const;
    XMFLOAT3 GetDinoSaddleWorldPos(const OwnedDino& d) const;
    void  TriggerBuildingImpact(const XMFLOAT3& impactPos, const XMFLOAT3& pushNormal, float intensity, PlayerState* shaker, AudioEngine& audio);
    void  AddWantedHeat(PlayerState& p, float heat, AudioEngine& audio);
    void  SpawnBloodBurst(const XMFLOAT3& pos, int count);
    void  TriggerPlayerDown(PlayerState& p, const std::string& banner, bool bustedFine, AudioEngine& audio);

    // World landmarks (shared with CityWorld)
    XMFLOAT3 arenaCenter = { -68.0f, 0.0f, -68.0f };
    float    arenaRadius = 24.0f;
    XMFLOAT3 housePlotPos = { 46.0f, 0.0f, 34.0f };
    XMFLOAT3 questBoardPos[2] = { { 10.0f, 0.0f, 16.0f }, { -38.0f, 0.0f, -44.0f } };

    std::vector<EvolutionStageDef> stages;
    std::vector<DinoSpeciesDef> species;
    std::vector<ShopDef> shops;
    std::vector<QuestDef> quests;
    std::vector<QuestProgress> questProgress;

    // Optional GTA-style Career / Campaign Mode (never forces or locks free roam)
    GameConfig cfg;
    float userCameraSensMul = 1.0f; // adjustable in Pause -> Settings (0.5x..2.0x)
    float userSoundVolume = 1.0f;   // adjustable in Pause -> Settings (0%..100%)
    bool  userGoreEffects = true;   // adjustable in Pause -> Settings & game_config.json
    bool  newGameConfirmArmed = false; // Settings -> NEW GAME (RESET SAVE) needs a second A press

    std::vector<CareerChapterDef> careerChapters;
    int  careerChapter = 0;
    bool careerActive = false;
    int  careerProgress = 0;

    PlayerState players[MAX_LOCAL_PLAYERS];
    std::vector<WildDino> wildDinos;
    std::vector<EggPickup> eggs;
    std::vector<ResourceNode> resources;
    std::vector<DebrisChunk> debris;
    std::vector<BuildingDamageSite> damageSites;
    std::vector<PoliceUnit> policeUnits;
    std::vector<CashPickup> cashPickups;
    std::vector<BloodParticle> bloodParticles;
    std::vector<BloodDecal> bloodDecals;
    CityIncident incident;

    float incidentCooldown = 25.0f;

    int  ScaleDinoGrowthXp(int xpGain) const; // dino XP gain after cfg.agingRate * cfg.xpMultiplier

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
