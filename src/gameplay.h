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
    float baseSpeed = 8.0f;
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

struct WildDino
{
    int speciesIdx = 0;
    XMFLOAT3 pos = { 0, 0, 0 };
    XMFLOAT2 home = { 0, 0 };
    float yaw = 0.0f;
    float phase = 0.0f;
    float orbitRadius = 12.0f;
    float animTime = 0.0f;
    float tameProgress = 0.0f; // 0..100
    bool  tamed = false;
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

enum class ToolSlot
{
    Axe = 0,
    Pickaxe = 1,
    TamingRope = 2,
    TranqBow = 3,
    HandsRoar = 4,
    Count = 5
};

enum class MenuMode
{
    None = 0,
    Inventory,
    DinoCare,
    Shop,
    QuestBoard,
    ArenaSetup,
    Pause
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
    EnterArena
};

struct PlayerState
{
    int playerIndex = 0;
    XMFLOAT3 pos = { 0, 0, 18.0f };
    float yaw = 3.14159f;
    float camYaw = 3.14159f;
    float camPitch = 0.24f;
    float animTime = 0.0f;
    bool  isMoving = false;
    float footstepTimer = 0.0f;
    float dodgeTimer = 0.0f;
    float attackFlash = 0.0f;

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
    float arenaNpcHp = 220.0f;
    float arenaNpcMaxHp = 220.0f;
    XMFLOAT3 arenaNpcPos = { -68.0f, 0.0f, -68.0f };
    float arenaNpcYaw = 0.0f;
    float arenaNpcAttackTimer = 1.5f;
    float arenaPlayerAttackCooldown = 0.0f;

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
        float& inOutDaySpeed
    );

    void UpdateWorldGameplay(float dt, float totalTime);

    // v2.1 Arena LOCAL PVP / MIXED: melee hit against other participating human players.
    // Returns true if another human opponent was hit.
    bool TryArenaPvpAttack(PlayerState& attacker, float dmg, AudioEngine& audio);

    static const char* GetToolName(ToolSlot s);
    float GetDinoEffectiveHeight(const OwnedDino& d) const;
    float GetDinoEffectiveDamage(const OwnedDino& d) const;
    float GetDinoEffectiveMaxHp(const OwnedDino& d) const;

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

    PlayerState players[MAX_LOCAL_PLAYERS];
    std::vector<WildDino> wildDinos;
    std::vector<EggPickup> eggs;
    std::vector<ResourceNode> resources;
    CityIncident incident;

    float incidentCooldown = 25.0f;

private:
    void AwardXp(PlayerState& p, int xpGain, AudioEngine& audio);
    void AwardDinoXp(PlayerState& p, OwnedDino& d, int xpGain, AudioEngine& audio);
    void AdvanceQuest(PlayerState& p, const std::string& targetType, int delta, AudioEngine& audio);
    void HandleMenuInput(
        PlayerState& p,
        const PlayerInputState& in,
        AudioEngine& audio,
        bool& outRequestSave,
        bool& outRequestUpdateCheck,
        float& inOutDaySpeed
    );
    void HandleContextAction(PlayerState& p, AudioEngine& audio);
    void HandleToolOrAttack(PlayerState& p, AudioEngine& audio);
    void UpdateLookAtPrompt(PlayerState& p, const XMFLOAT3& camPos, const XMFLOAT3& camFwd);
};
