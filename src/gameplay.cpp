#include "gameplay.h"
#include "mini_json.h"
#include "physics.h"
#include <algorithm>
#include <array>
#include <queue>
#include <chrono>
#include <cmath>

namespace {
// v4.3.0: True 1:1 uncompressed Oklahoma City road grid (15 N-S & 15 E-W streets, ~135m real OKC blocks)
static constexpr const float (&kOkcRoads1to1)[15] = physics::kOkcRoadCoords;
static bool IsOnPavedRoadOrLot(float x, float z)
{
    for (float r : kOkcRoads1to1)
    {
        if (std::fabs(x - r) <= 14.5f || std::fabs(z - r) <= 14.5f) return true;
    }
    if (x >= -1100.0f && x <= 1100.0f && z >= 108.0f && z <= 142.0f) return true;
    if (std::fabs(x) < 120.0f && std::fabs(z) < 120.0f) return true;
    return false;
}
static float NearestOkcRoadCoord(float v)
{
    float best = kOkcRoads1to1[0], bestD = std::fabs(v - best);
    for (int i = 1; i < 15; ++i)
    {
        float d = std::fabs(v - kOkcRoads1to1[i]);
        if (d < bestD) { bestD = d; best = kOkcRoads1to1[i]; }
    }
    return best;
}
// Same support the player stands on, plus low walkable platforms/terraces (tops within 3.2 m of terrain)
// so pedestrians are not left at y=0 underneath raised plazas. Tall building roofs are ignored.
float HumanSupportY(const XMFLOAT3& pos, float radius, const std::vector<AABB>& colliders)
{
    float surf = physics::GetSurfaceHeight(pos.x, pos.z, pos.y);
    float roof = physics::GetRoofSupportY(pos, radius, std::max(pos.y, surf), colliders);
    float best = std::max(surf, roof);
    float terrain = physics::GetTerrainHeight(pos.x, pos.z);
    float pad = std::max(0.15f, radius * 0.65f);
    for (const auto& b : colliders)
    {
        if (b.maxPt.y <= best + 0.01f) continue;
        if (b.maxPt.y > terrain + 3.2f) continue;
        if (b.maxPt.y < terrain + 0.04f) continue;
        if (pos.x + pad >= b.minPt.x && pos.x - pad <= b.maxPt.x &&
            pos.z + pad >= b.minPt.z && pos.z - pad <= b.maxPt.z)
            best = b.maxPt.y;
    }
    return best;
}
}

static SfxId GetSpeciesRoarSfx(const DinoSpeciesDef& sp)
{
    if (sp.canFly) return SfxId::DinoScreechFlyer;
    if (sp.id == "velociraptor" || sp.id == "dilophosaurus") return SfxId::DinoChirpRaptor;
    if (!sp.isPredator) return SfxId::DinoBellowHerbivore;
    return SfxId::DinoRoarLarge;
}

static void SmoothDinoYaw(float& yaw, float targetYaw, float turnSpeed, float dt)
{
    float diff = targetYaw - yaw;
    while (diff > 3.14159265f) diff -= 6.28318530f;
    while (diff < -3.14159265f) diff += 6.28318530f;
    yaw += diff * std::min(1.0f, turnSpeed * dt);
}

static float WrapAngle(float a)
{
    while (a > 3.14159265f) a -= 6.2831853f;
    while (a < -3.14159265f) a += 6.2831853f;
    return a;
}

const char* GameplayState::GetToolName(ToolSlot s)
{
    switch (s)
    {
    case ToolSlot::Axe: return "Wood Axe";
    case ToolSlot::Pickaxe: return "Mining Pick";
    case ToolSlot::TamingRope: return "Taming Rope";
    case ToolSlot::TranqBow: return "Tranq Bow";
    case ToolSlot::HandsRoar: return "Roar / Hands";
    case ToolSlot::Sword: return "Steel Sword";
    case ToolSlot::Pistol: return "Combat Pistol";
    case ToolSlot::Shotgun: return "Pump Shotgun";
    case ToolSlot::AssaultRifle: return "Assault Rifle";
    case ToolSlot::SniperRifle: return "Sniper Rifle";
    case ToolSlot::RocketLauncher: return "Rocket Launcher";
    default: return "Tool";
    }
}

bool GameplayState::LoadData(const AssetResolver& resolver)
{
    stages.clear();
    species.clear();
    shops.clear();
    quests.clear();

    // 0. Wi-Fi hot-reloadable Game Config (assets/data/game_config.json)
    std::string raw;
    mjson::Value root;
    cfg = GameConfig{};
    if (AssetResolver::ReadTextFile(resolver.Resolve("data/game_config.json"), raw) && mjson::Parse(raw, root))
    {
        cfg.walkSpeed          = std::clamp(root.Get("walkSpeed").AsFloat(4.8f), 2.0f, 30.0f);
        cfg.sprintSpeed        = std::clamp(root.Get("sprintSpeed").AsFloat(7.8f), 4.0f, 45.0f);
        cfg.dinoRideSpeed      = std::clamp(root.Get("dinoRideSpeed").AsFloat(17.5f), 5.0f, 45.0f);
        cfg.jumpSpeed          = std::clamp(root.Get("jumpSpeed").AsFloat(8.4f), 3.0f, 22.0f);
        cfg.flightSpeed        = std::clamp(root.Get("flightSpeed").AsFloat(24.0f), 8.0f, 50.0f);
        cfg.flightClimbSpeed   = std::clamp(root.Get("flightClimbSpeed").AsFloat(12.0f), 4.0f, 30.0f);
        cfg.flightMaxAltitude  = std::clamp(root.Get("flightMaxAltitude").AsFloat(340.0f), 30.0f, 400.0f);
        cfg.cameraSensitivityX = std::clamp(root.Get("cameraSensitivityX").AsFloat(2.55f), 0.5f, 6.0f);
        cfg.cameraSensitivityY = std::clamp(root.Get("cameraSensitivityY").AsFloat(1.90f), 0.5f, 5.0f);
        cfg.aimFov             = std::clamp(root.Get("aimFov").AsFloat(46.0f), 25.0f, 70.0f);
        cfg.deadzone           = std::clamp(root.Get("deadzone").AsFloat(0.15f), 0.05f, 0.35f);
        cfg.cityGridHalfExtent = std::clamp(root.Get("cityGridHalfExtent").AsFloat(1150.0f), 400.0f, 1600.0f);
        cfg.wildDinoCount      = std::clamp(root.Get("wildDinoCount").AsInt(6), 1, 20);
        cfg.predatorAggroRange = std::clamp(root.Get("predatorAggroRange").AsFloat(34.0f), 10.0f, 90.0f);
        cfg.predatorChaseSpeed = std::clamp(root.Get("predatorChaseSpeed").AsFloat(11.2f), 4.0f, 24.0f);
        cfg.trafficCount       = std::clamp(root.Get("trafficCount").AsInt(36), 0, 48);
        cfg.pedestrianCount    = std::clamp(root.Get("pedestrianCount").AsInt(160), 0, 200);
        cfg.dayLengthSeconds   = std::clamp(root.Get("dayLengthSeconds").AsFloat(600.0f), 60.0f, 3600.0f);
        cfg.dinoCrashMinSpeed  = std::clamp(root.Get("dinoCrashMinSpeed").AsFloat(7.5f), 1.0f, 30.0f);
        cfg.buildingMaxHp      = std::clamp(root.Get("buildingMaxHp").AsFloat(100.0f), 20.0f, 500.0f);
        cfg.crewArrivalSeconds = std::clamp(root.Get("crewArrivalSeconds").AsFloat(15.0f), 3.0f, 60.0f);
        cfg.crewRepairSeconds  = std::clamp(root.Get("crewRepairSeconds").AsFloat(22.0f), 5.0f, 120.0f);
        cfg.sunIntensity       = std::clamp(root.Get("sunIntensity").AsFloat(1.0f), 0.3f, 2.5f);
        cfg.ambientIntensity   = std::clamp(root.Get("ambientIntensity").AsFloat(1.0f), 0.3f, 2.5f);
        cfg.bloomStrength      = std::clamp(root.Get("bloomStrength").AsFloat(0.24f), 0.0f, 1.0f);
        cfg.exposure           = std::clamp(root.Get("exposure").AsFloat(1.05f), 0.4f, 2.2f);
        cfg.hungerDrainRate    = std::clamp(root.Get("hungerDrainRate").AsFloat(0.18f), 0.0f, 2.0f);
        cfg.restDrainRate      = std::clamp(root.Get("restDrainRate").AsFloat(0.12f), 0.0f, 2.0f);
        cfg.agingRate          = std::clamp(root.Get("agingRate").AsFloat(0.15f), 0.1f, 10.0f);
        cfg.xpMultiplier       = std::clamp(root.Get("xpMultiplier").AsFloat(1.0f), 0.25f, 5.0f);
        cfg.playerXpRate       = std::clamp(root.Get("playerXpRate").AsFloat(0.30f), 0.05f, 2.0f);
        cfg.wantedDecaySeconds    = std::clamp(root.Get("wantedDecaySeconds").AsFloat(20.0f), 5.0f, 60.0f);
        cfg.wantedHeatDecayPerSec = std::clamp(root.Get("wantedHeatDecayPerSec").AsFloat(4.5f), 1.0f, 25.0f);
        cfg.wantedStar1Heat       = std::clamp(root.Get("wantedStar1Heat").AsFloat(90.0f), 30.0f, 200.0f);
        cfg.wantedStar2Heat       = std::clamp(root.Get("wantedStar2Heat").AsFloat(185.0f), 80.0f, 300.0f);
        cfg.wantedStar3Heat       = std::clamp(root.Get("wantedStar3Heat").AsFloat(285.0f), 140.0f, 400.0f);
        cfg.wantedStar4Heat       = std::clamp(root.Get("wantedStar4Heat").AsFloat(385.0f), 200.0f, 460.0f);
        cfg.wantedStar5Heat       = std::clamp(root.Get("wantedStar5Heat").AsFloat(470.0f), 260.0f, 550.0f);
        cfg.policeChaseSpeed      = std::clamp(root.Get("policeChaseSpeed").AsFloat(5.8f), 4.0f, 25.0f);
        cfg.policeMaxUnits        = std::clamp(root.Get("policeMaxUnits").AsInt(8), 1, 14);
        cfg.policeBustedFine      = std::clamp(root.Get("policeBustedFine").AsInt(40), 0, 200);
        cfg.policeAccuracy        = std::clamp(root.Get("policeAccuracy").AsFloat(0.52f), 0.25f, 1.0f);
        cfg.healthRegenDelay      = std::clamp(root.Get("healthRegenDelay").AsFloat(12.0f), 2.0f, 30.0f);
        cfg.playerHealthRegenRate = std::clamp(root.Get("playerHealthRegenRate").AsFloat(0.85f), 0.0f, 10.0f);
        cfg.dinoHealthRegenRate   = std::clamp(root.Get("dinoHealthRegenRate").AsFloat(0.80f), 0.0f, 10.0f);
        cfg.dinoReviveBaseCost    = std::clamp(root.Get("dinoReviveBaseCost").AsInt(150), 25, 2000);
        cfg.dinoRevivePerLevelCost = std::clamp(root.Get("dinoRevivePerLevelCost").AsInt(25), 0, 500);
        cfg.goreEffects           = root.Get("goreEffects").AsBool(true);
    }
    userGoreEffects = cfg.goreEffects;

    // 1. Dinosaurs
    if (AssetResolver::ReadTextFile(resolver.Resolve("data/dinosaurs.json"), raw) && mjson::Parse(raw, root))
    {
        const auto& stArr = root.Get("stages");
        if (stArr.IsArray())
        {
            for (const auto& s : stArr.aVal)
            {
                EvolutionStageDef def;
                def.name = s.Get("name").AsString("Adult");
                def.scaleMul = s.Get("scaleMul").AsFloat(1.0f);
                def.hpMul = s.Get("hpMul").AsFloat(1.0f);
                def.dmgMul = s.Get("dmgMul").AsFloat(1.0f);
                def.xpRequired = s.Get("xpRequired").AsInt(0);
                def.rideable = s.Get("rideable").AsBool(false);
                stages.push_back(def);
            }
        }
        const auto& spArr = root.Get("species");
        if (spArr.IsArray())
        {
            for (const auto& sp : spArr.aVal)
            {
                DinoSpeciesDef d;
                d.id = sp.Get("id").AsString();
                d.name = sp.Get("name").AsString();
                d.modelRelPath = sp.Get("model").AsString("models/trex.glb");
                d.targetHeight = sp.Get("targetHeight").AsFloat(3.0f);
                d.baseHp = sp.Get("baseHp").AsFloat(180.0f);
                d.baseDamage = sp.Get("baseDamage").AsFloat(30.0f);
                d.baseSpeed = sp.Get("baseSpeed").AsFloat(8.5f);
                d.strideLength = sp.Get("strideLength").AsFloat(std::clamp(d.targetHeight * 0.65f, 1.6f, 5.8f));
                bool defaultPred = (d.id == "trex" || d.id == "velociraptor" || d.id == "spinosaurus" ||
                                    d.id == "dilophosaurus" || d.id == "carnotaurus" || d.id == "allosaurus");
                d.isPredator = sp.Get("predator").AsBool(defaultPred);
                d.canFly        = sp.Get("canFly").AsBool(d.id == "pteranodon" || d.id == "quetzalcoatlus");
                d.saddleOffsetY = sp.Get("saddleOffsetY").AsFloat(2.2f);
                d.saddleScale = std::clamp(sp.Get("saddleScale").AsFloat(1.0f), 0.35f, 2.5f);
                d.saddleOffsetZ = sp.Get("saddleOffsetZ").AsFloat(0.0f);
                d.roarPitch = sp.Get("roarPitch").AsFloat(1.0f);
                const auto& tint = sp.Get("tint");
                if (tint.IsArray() && tint.aVal.size() >= 3)
                    d.tint = { tint.aVal[0].AsFloat(1), tint.aVal[1].AsFloat(1), tint.aVal[2].AsFloat(1) };
                const auto& arm = sp.Get("armorTiers");
                if (arm.IsArray())
                {
                    for (const auto& a : arm.aVal) d.armorTiers.push_back(a.AsString());
                }
                while (d.armorTiers.size() < 4) d.armorTiers.push_back("Armor Tier");
                species.push_back(std::move(d));
            }
        }
    }

    // Fallbacks if JSON missing
    if (stages.empty())
    {
        stages = {
            { "Infant",   0.38f, 0.55f, 0.50f, 0,   false },
            { "Juvenile", 0.65f, 0.85f, 0.80f, 100, false },
            { "Adult",    1.00f, 1.25f, 1.20f, 300, true  },
            { "Apex",     1.18f, 1.75f, 1.65f, 700, true  }
        };
    }
    if (species.empty())
    {
        DinoSpeciesDef br;
        br.id = "brachiosaurus"; br.name = "Brachiosaurus"; br.modelRelPath = "models/brachiosaurus.glb";
        br.targetHeight = 12.4f; br.baseHp = 260; br.baseDamage = 28; br.baseSpeed = 6.2f; br.roarPitch = 0.62f;
        br.armorTiers = { "None", "Harness", "Iron Barding", "Titan Plate" };
        species.push_back(br);
    }

    // 2. Shops (4 corners around Central Park: Dino Mart, Armor Forge, Tool Shop, City Armory!)
    XMFLOAT3 shopLocations[4] = {
        { -20.0f, 0.0f,  22.0f }, // Dino Mart
        {  22.0f, 0.0f,  22.0f }, // Armor Forge
        { -20.0f, 0.0f, -22.0f }, // Tool & Saddle Shop
        {  22.0f, 0.0f, -22.0f }  // City Armory (Weapons!)
    };
    if (AssetResolver::ReadTextFile(resolver.Resolve("data/shops.json"), raw) && mjson::Parse(raw, root))
    {
        const auto& arr = root.Get("shops");
        if (arr.IsArray())
        {
            for (size_t i = 0; i < arr.aVal.size(); ++i)
            {
                const auto& s = arr.aVal[i];
                ShopDef sd;
                sd.id = s.Get("id").AsString();
                sd.name = s.Get("name").AsString("Shop");
                sd.worldPos = shopLocations[i % 4];
                const auto& items = s.Get("items");
                if (items.IsArray())
                {
                    for (const auto& it : items.aVal)
                    {
                        ShopItemDef si;
                        si.id = it.Get("id").AsString();
                        si.name = it.Get("name").AsString();
                        si.price = it.Get("price").AsInt(25);
                        si.qty = it.Get("qty").AsInt(1);
                        si.kind = it.Get("kind").AsString();
                        sd.items.push_back(std::move(si));
                    }
                }
                shops.push_back(std::move(sd));
            }
        }
    }

    // 3. Quests & Sequential 6-Chapter Oklahoma City Career Storyline
    careerChapters.clear();
    if (AssetResolver::ReadTextFile(resolver.Resolve("data/quests.json"), raw) && mjson::Parse(raw, root))
    {
        const auto& arr = root.Get("sideQuests").IsArray() ? root.Get("sideQuests") : root.Get("quests");
        if (arr.IsArray())
        {
            for (const auto& q : arr.aVal)
            {
                QuestDef qd;
                qd.id = q.Get("id").AsString();
                qd.title = q.Get("title").AsString();
                qd.description = q.Get("objective").AsString(q.Get("description").AsString());
                qd.targetType = q.Get("targetType").AsString();
                qd.targetCount = q.Get("targetCount").AsInt(1);
                qd.rewardCoins = q.Get("rewardCoins").AsInt(50);
                qd.rewardXp = q.Get("rewardXp").AsInt(50);
                quests.push_back(std::move(qd));
            }
        }
        const auto& carr = root.Get("careerChapters").IsArray() ? root.Get("careerChapters") : root.Get("career");
        if (carr.IsArray())
        {
            for (size_t ci = 0; ci < carr.aVal.size(); ++ci)
            {
                const auto& c = carr.aVal[ci];
                CareerChapterDef cd;
                cd.id = c.Get("id").AsString("ch" + std::to_string(ci + 1));
                cd.title = c.Get("title").AsString();
                cd.objective = c.Get("objective").AsString();
                cd.targetType = c.Get("targetType").AsString();
                cd.targetCount = c.Get("targetCount").AsInt(1);
                cd.rewardCoins = c.Get("rewardCoins").AsInt(150);
                cd.rewardXp = c.Get("rewardXp").AsInt(200);
                cd.speaker = c.Get("speaker").AsString("MAYA VANCE");
                const auto& mp = c.Get("markerPos");
                if (mp.IsArray() && mp.aVal.size() >= 3)
                    cd.markerPos = { mp.aVal[0].AsFloat(0), mp.aVal[1].AsFloat(0), mp.aVal[2].AsFloat(0) };
                else
                    cd.markerPos = { c.Get("waypointX").AsFloat(0.0f), 0.0f, c.Get("waypointZ").AsFloat(0.0f) };
                if (cd.targetType == "visit_wd") cd.markerPos = wdShopPos;
                else if (cd.targetType == "ride_dino") cd.markerPos = devonTowerPos;
                const auto& stArr = c.Get("stages");
                if (stArr.IsArray())
                {
                    for (const auto& sv : stArr.aVal)
                    {
                        CareerStageDef st;
                        st.objective   = sv.Get("objective").AsString(cd.objective);
                        st.targetType  = sv.Get("targetType").AsString(cd.targetType);
                        st.targetCount = std::max(1, sv.Get("targetCount").AsInt(1));
                        st.markerPos   = { sv.Get("waypointX").AsFloat(cd.markerPos.x), 0.0f, sv.Get("waypointZ").AsFloat(cd.markerPos.z) };
                        st.speaker     = sv.Get("speaker").AsString(cd.speaker);
                        st.dialogue    = sv.Get("dialogue").AsString(st.objective);
                        if (st.targetType == "visit_wd") st.markerPos = wdShopPos;
                        cd.stages.push_back(std::move(st));
                    }
                }
                if (cd.stages.empty())
                    cd.stages.push_back({ cd.objective, cd.targetType, cd.targetCount, cd.markerPos, cd.speaker, cd.objective });
                careerChapters.push_back(std::move(cd));
            }
        }
    }
    if (careerChapters.empty())
    {
        careerChapters = {
            { "ch1", "Ch 1: Breakout in Bricktown", "Bond with your baby Brachiosaurus (D-Pad Down: Feed & Pet)", "care_dino", 2, bricktownPos, 150, 240, "MAYA VANCE" },
            { "ch2", "Ch 2: Supply Run to 807 SE 83rd St", "Meet Ray Dawson at WD Distributing (807 SE 83rd St)", "visit_wd", 1, wdShopPos, 240, 360, "RAY DAWSON" },
            { "ch3", "Ch 3: Wild Pack on Sheridan", "Lasso a wild dinosaur near Devon Tower & Myriad Gardens", "tame_dino", 1, myriadPos, 350, 500, "MAYA VANCE" },
            { "ch4", "Ch 4: Framed by the Syndicate", "Gear up at City Armory & escape an OKC Police Pursuit", "escape_police", 1, autoAlleyPos, 480, 650, "VIPER CRANE" },
            { "ch5", "Ch 5: Skies Over Devon Tower", "Mount a dinosaur (Y) & scout from Scissortail to Devon Tower", "ride_dino", 1, devonTowerPos, 600, 820, "RAY DAWSON" },
            { "ch6", "Ch 6: Showdown at Paycom Center", "Storm Paycom Center & defeat Viper Crane's Syndicate Champion!", "arena_win", 1, arenaCenter, 1500, 1500, "VIPER CRANE" }
        };
    }
    questProgress.assign(quests.size(), QuestProgress{});
    return true;
}

int GameplayState::GetDinoReviveCost(const OwnedDino& d) const
{
    int dinoLvl = d.stage * 3 + (d.xp / 100);
    return cfg.dinoReviveBaseCost + dinoLvl * cfg.dinoRevivePerLevelCost;
}

void GameplayState::InitVehicles()
{
    vehicles.clear();
    static const XMFLOAT4 kCarColors[10] = {
        { 0.86f, 0.16f, 0.14f, 1.0f },
        { 0.16f, 0.44f, 0.86f, 1.0f },
        { 0.94f, 0.74f, 0.14f, 1.0f },
        { 0.92f, 0.93f, 0.95f, 1.0f },
        { 0.18f, 0.66f, 0.34f, 1.0f },
        { 0.88f, 0.42f, 0.12f, 1.0f },
        { 0.22f, 0.24f, 0.28f, 1.0f },
        { 0.62f, 0.22f, 0.74f, 1.0f },
        { 0.74f, 0.76f, 0.80f, 1.0f },
        { 0.12f, 0.58f, 0.66f, 1.0f }
    };
    // v3.2.0: Dense multi-lane OKC avenue traffic across Downtown, Bricktown, Paycom, Scissortail, Broadway & Classen!
    // v4.3.0: Multi-lane traffic aligned 1:1 with uncompressed OKC real-world avenues (zero off-road grass spawns!)
    const std::vector<std::vector<XMFLOAT2>> routes = {
        { { -270.3f, -540.6f }, {  269.1f, -540.6f }, {  269.1f,  269.1f }, { -270.3f,  269.1f } },
        { { -276.3f,  269.1f }, {  275.1f,  269.1f }, {  275.1f, -540.6f }, { -276.3f, -540.6f } },
        { { -136.2f, -406.5f }, {  134.1f, -406.5f }, {  134.1f,  134.1f }, { -136.2f,  134.1f } },
        { { -142.2f,  134.1f }, {  140.1f,  134.1f }, {  140.1f, -406.5f }, { -142.2f, -406.5f } },
        { { -540.6f, -270.3f }, {  539.4f, -270.3f }, {  539.4f,  539.4f }, { -540.6f,  539.4f } },
        { {  545.4f,  539.4f }, { -546.6f,  539.4f }, { -546.6f, -270.3f }, {  545.4f, -270.3f } },
        { { -406.5f, -406.5f }, {  404.3f, -406.5f }, {  404.3f,  404.3f }, { -406.5f,  404.3f } },
        { {  410.3f,  404.3f }, { -412.5f,  404.3f }, { -412.5f, -406.5f }, {  410.3f, -406.5f } },
        { { -810.8f, -810.8f }, {  809.7f, -810.8f }, {  809.7f,  809.7f }, { -810.8f,  809.7f } },
        { {  815.7f,  809.7f }, { -816.8f,  809.7f }, { -816.8f, -810.8f }, {  815.7f, -810.8f } },
        { {    0.0f, -810.8f }, {    0.0f,  809.7f }, {  269.1f,  809.7f }, {  269.1f, -810.8f } },
        { {    6.0f,  809.7f }, {    6.0f, -810.8f }, { -270.3f, -810.8f }, { -270.3f,  809.7f } },
        { {  269.1f, -540.6f }, {  539.4f, -540.6f }, {  539.4f,  134.1f }, {  269.1f,  134.1f } },
        { { -540.6f, -540.6f }, { -136.2f, -540.6f }, { -136.2f,  269.1f }, { -540.6f,  269.1f } },
    };
    int count = std::clamp(std::max(cfg.trafficCount, 160), 32, 180);
    for (int i = 0; i < count; ++i)
    {
        WorldVehicle v;
        v.waypoints = routes[i % routes.size()];
        v.nextWp = (i / routes.size()) % v.waypoints.size();
        size_t prev = (v.nextWp + v.waypoints.size() - 1) % v.waypoints.size();
        float t = 0.12f + 0.14f * static_cast<float>(i % 6);
        v.pos = {
            v.waypoints[prev].x + (v.waypoints[v.nextWp].x - v.waypoints[prev].x) * t,
            0.0f,
            v.waypoints[prev].y + (v.waypoints[v.nextWp].y - v.waypoints[prev].y) * t
        };
        v.yaw = std::atan2(v.waypoints[v.nextWp].x - v.pos.x, v.waypoints[v.nextWp].y - v.pos.z);
        static const VehicleKind kTrafficKinds[11] = { VehicleKind::Sedan, VehicleKind::PickupTruck, VehicleKind::SUV, VehicleKind::MuscleCar, VehicleKind::SportsCoupe, VehicleKind::Hatchback, VehicleKind::StationWagon, VehicleKind::DeliveryVan, VehicleKind::Minivan, VehicleKind::StreetCoupe, VehicleKind::OffRoad4x4 };
        v.kind = kTrafficKinds[i % 11];
        switch (v.kind)
        {
        case VehicleKind::SportsCoupe: v.maxSpeed = 58.0f; v.accelRate = 38.0f; v.turnRate = 2.95f; v.mass = 1.00f; v.maxHp = 100.0f; v.halfW = 0.96f; v.halfL = 2.22f; break;
        case VehicleKind::MuscleCar:   v.maxSpeed = 52.0f; v.accelRate = 34.0f; v.turnRate = 2.65f; v.mass = 1.25f; v.maxHp = 120.0f; v.halfW = 1.02f; v.halfL = 2.30f; break;
        case VehicleKind::SUV:         v.maxSpeed = 38.0f; v.accelRate = 24.0f; v.turnRate = 2.15f; v.mass = 1.85f; v.maxHp = 150.0f; v.halfW = 1.04f; v.halfL = 2.38f; break;
        case VehicleKind::PickupTruck: v.maxSpeed = 37.0f; v.accelRate = 23.0f; v.turnRate = 2.05f; v.mass = 2.15f; v.maxHp = 170.0f; v.halfW = 1.05f; v.halfL = 2.48f; break;
        case VehicleKind::StreetCoupe: v.maxSpeed = 54.0f; v.accelRate = 36.0f; v.turnRate = 2.85f; v.mass = 1.08f; v.maxHp = 110.0f; v.halfW = 0.96f; v.halfL = 2.22f; break;
        case VehicleKind::Hatchback:   v.maxSpeed = 42.0f; v.accelRate = 28.0f; v.turnRate = 2.75f; v.mass = 0.95f; v.maxHp = 105.0f; v.halfW = 0.92f; v.halfL = 2.08f; break;
        case VehicleKind::StationWagon:v.maxSpeed = 40.0f; v.accelRate = 26.0f; v.turnRate = 2.35f; v.mass = 1.35f; v.maxHp = 130.0f; v.halfW = 0.98f; v.halfL = 2.36f; break;
        case VehicleKind::DeliveryVan: v.maxSpeed = 34.0f; v.accelRate = 21.0f; v.turnRate = 1.95f; v.mass = 2.30f; v.maxHp = 185.0f; v.halfW = 1.06f; v.halfL = 2.52f; break;
        case VehicleKind::Minivan:     v.maxSpeed = 36.0f; v.accelRate = 23.0f; v.turnRate = 2.15f; v.mass = 1.65f; v.maxHp = 145.0f; v.halfW = 1.02f; v.halfL = 2.44f; break;
        case VehicleKind::OffRoad4x4:  v.maxSpeed = 40.0f; v.accelRate = 26.0f; v.turnRate = 2.30f; v.mass = 2.00f; v.maxHp = 175.0f; v.halfW = 1.06f; v.halfL = 2.42f; break;
        default:                       v.maxSpeed = 42.0f; v.accelRate = 27.0f; v.turnRate = 2.45f; v.mass = 1.15f; v.maxHp = 115.0f; v.halfW = 0.98f; v.halfL = 2.24f; break;
        }
        v.hp = v.maxHp;
        v.speed = std::min(16.0f, v.maxSpeed * 0.45f);
        v.tint = kCarColors[i % 10];
        v.isPolice = false;
        v.parked = false;
        vehicles.push_back(std::move(v));
    }
    // Parked stealable cars around 1.5x OKC (right near spawn, WD Distributing, Paycom, Bricktown, Auto Alley, Devon)
    // v3.2.0: Dense roadside curb & parking-lot cars across Downtown, Bricktown, Paycom, Scissortail, Auto Alley & WD Distributing
    const XMFLOAT3 parkedSpots[] = {
        {  -20.0f, 0.0f, -195.0f }, {  -32.0f, 0.0f, -195.0f }, {   18.0f, 0.0f, -195.0f }, // Sheridan Ave curbs
        {   42.0f, 0.0f,  532.0f }, {   54.0f, 0.0f,  532.0f }, {   78.0f, 0.0f,  532.0f }, // WD Distributing lot
        {  -24.0f, 0.0f,   18.0f }, {  -38.0f, 0.0f,   18.0f }, {  -52.0f, 0.0f,   18.0f }, // Paycom Center & Police Cruiser
        {  345.0f, 0.0f, -118.0f }, {  345.0f, 0.0f, -104.0f }, {  345.0f, 0.0f,  -88.0f }, // Bricktown east curb
        {  215.0f, 0.0f,  -82.0f }, {  228.0f, 0.0f,  -82.0f }, {  242.0f, 0.0f,  -82.0f }, // Bricktown Sheridan Ave
        {   28.0f, 0.0f, -592.0f }, {   28.0f, 0.0f, -578.0f }, {   28.0f, 0.0f, -564.0f }, // Automobile Alley
        { -348.0f, 0.0f, -390.0f }, { -348.0f, 0.0f, -374.0f }, { -348.0f, 0.0f, -358.0f }, // Devon Tower curb
        { -135.0f, 0.0f, -172.0f }, { -120.0f, 0.0f, -172.0f }, { -105.0f, 0.0f, -172.0f }, // Main St Downtown
        {   12.0f, 0.0f, -102.0f }, {   12.0f, 0.0f, -118.0f }, {   12.0f, 0.0f, -134.0f }, // Broadway Ave
        { -188.0f, 0.0f,  102.0f }, { -188.0f, 0.0f,  118.0f }, { -188.0f, 0.0f,  134.0f }, // Scissortail Park curb
        { -282.0f, 0.0f, -172.0f }, { -268.0f, 0.0f, -172.0f }, {  102.0f, 0.0f,  -82.0f }, // Myriad Gardens & Reno
        {  102.0f, 0.0f,  -66.0f }, {  102.0f, 0.0f,  -50.0f }, {  -78.0f, 0.0f,  -82.0f }, // Reno Ave / Downtown core
    };
    for (size_t i = 0; i < sizeof(parkedSpots)/sizeof(parkedSpots[0]); ++i)
    {
        WorldVehicle v;
        v.pos = parkedSpots[i];
        v.yaw = (i % 2 == 0) ? 1.57f : 0.0f;
        static const VehicleKind kParkedKinds[12] = { VehicleKind::MuscleCar, VehicleKind::PickupTruck, VehicleKind::SUV, VehicleKind::PoliceInterceptor, VehicleKind::SportsCoupe, VehicleKind::Sedan, VehicleKind::Hatchback, VehicleKind::StationWagon, VehicleKind::DeliveryVan, VehicleKind::Minivan, VehicleKind::StreetCoupe, VehicleKind::OffRoad4x4 };
        v.kind = (i == 3) ? VehicleKind::PoliceInterceptor : kParkedKinds[i % 12];
        v.isPolice = (v.kind == VehicleKind::PoliceInterceptor);
        switch (v.kind)
        {
        case VehicleKind::SportsCoupe:       v.maxSpeed = 58.0f; v.accelRate = 38.0f; v.turnRate = 2.95f; v.mass = 1.00f; v.maxHp = 100.0f; v.halfW = 0.96f; v.halfL = 2.22f; break;
        case VehicleKind::MuscleCar:         v.maxSpeed = 52.0f; v.accelRate = 34.0f; v.turnRate = 2.65f; v.mass = 1.25f; v.maxHp = 120.0f; v.halfW = 1.02f; v.halfL = 2.30f; break;
        case VehicleKind::PoliceInterceptor: v.maxSpeed = 48.0f; v.accelRate = 32.0f; v.turnRate = 2.65f; v.mass = 1.45f; v.maxHp = 140.0f; v.halfW = 0.99f; v.halfL = 2.28f; break;
        case VehicleKind::SUV:               v.maxSpeed = 38.0f; v.accelRate = 24.0f; v.turnRate = 2.15f; v.mass = 1.85f; v.maxHp = 150.0f; v.halfW = 1.04f; v.halfL = 2.38f; break;
        case VehicleKind::PickupTruck:       v.maxSpeed = 37.0f; v.accelRate = 23.0f; v.turnRate = 2.05f; v.mass = 2.15f; v.maxHp = 170.0f; v.halfW = 1.05f; v.halfL = 2.48f; break;
        default:                             v.maxSpeed = 42.0f; v.accelRate = 27.0f; v.turnRate = 2.45f; v.mass = 1.15f; v.maxHp = 115.0f; v.halfW = 0.98f; v.halfL = 2.24f; break;
        }
        v.hp = v.maxHp;
        v.speed = 0.0f;
        v.tint = kCarColors[(i + 3) % 10];
        v.parked = true;
        if (v.isPolice) v.tint = { 0.10f, 0.12f, 0.16f, 1.0f };
        vehicles.push_back(std::move(v));
    }
    // v4.1.0: Additional parked cars lining the 19 downtown/commercial asphalt parking lots & curbs
    // (strictly >36m from initial player spawn so cars never pop in right in front of players!)
    {
        const float (&kLotRoads)[15] = physics::kOkcRoadCoords;
        static const VehicleKind kLotKinds[10] = {
            VehicleKind::Sedan, VehicleKind::SUV, VehicleKind::PickupTruck, VehicleKind::Hatchback,
            VehicleKind::MuscleCar, VehicleKind::StreetCoupe, VehicleKind::Minivan,
            VehicleKind::StationWagon, VehicleKind::DeliveryVan, VehicleKind::OffRoad4x4
        };
        int lotCarIdx = 0;
        for (int ix = 0; ix < 14; ++ix)
        {
            for (int iz = 0; iz < 14; ++iz)
            {
                float x0 = kLotRoads[ix] + physics::kSidewalkOuterHalf, x1 = kLotRoads[ix + 1] - physics::kSidewalkOuterHalf;
                float z0 = kLotRoads[iz] + physics::kSidewalkOuterHalf, z1 = kLotRoads[iz + 1] - physics::kSidewalkOuterHalf;
                float bw = x1 - x0, bd = z1 - z0;
                if (bw <= 44.0f || bd <= 44.0f) continue;
                float cx = 0.5f * (x0 + x1), cz = 0.5f * (z0 + z1);
                if (std::fabs(cz - 125.0f) < 28.0f || std::fabs(cz - physics::kOklahomaRiverZ) < 28.0f) continue;
                if (((ix + iz) & 1) != 0) continue;
                if (std::hypot(cx + 140.0f, cz + 110.0f) >= 320.0f) continue;
                float lotW = bw * 0.42f, lotD = bd * 0.36f;
                float lx = cx + bw * 0.18f, lz = cz + bd * 0.20f;
                for (int s = 0; s < 3; ++s)
                {
                    float px = lx - lotW * 0.28f + s * (lotW * 0.28f);
                    float pz = lz + ((s & 1) ? -lotD * 0.20f : lotD * 0.20f);
                    if (std::hypot(px - 0.0f, pz - (-190.0f)) < 36.0f) continue;
                    WorldVehicle v;
                    v.pos = { px, physics::GetTerrainHeight(px, pz), pz };
                    v.yaw = (s & 1) ? 0.0f : 3.14159f;
                    v.kind = kLotKinds[lotCarIdx % 10];
                    v.maxHp = 135.0f;
                    v.hp = v.maxHp;
                    v.maxSpeed = 24.0f;
                    v.speed = 0.0f;
                    v.tint = kCarColors[(lotCarIdx * 3 + 1) % 10];
                    v.parked = true;
                    v.isPolice = false;
                    vehicles.push_back(std::move(v));
                    lotCarIdx++;
                }
            }
        }
    }

    medkitPickups.clear();
    const XMFLOAT3 medSpots[] = {
        {  -26.0f, 0.0f, -210.0f }, // Downtown Clinic near spawn
        {   24.0f, 0.0f,  542.0f }, // WD Distributing First Aid
        { -114.0f, 0.0f,   67.5f }, // Paycom Center Med Station
        { -292.5f, 0.0f,  176.0f }, // Scissortail Park Pavilion
        { -442.0f, 0.0f, -232.5f }, // Myriad Gardens
        {  368.0f, 0.0f,  -82.0f }, // Bricktown Canal First Aid
        {   26.0f, 0.0f, -565.0f }, // Automobile Alley
    };
    for (const auto& mp : medSpots)
        medkitPickups.push_back({ mp, false, 0.0f });
}

void GameplayState::StartOrJoinInstancedArena(PlayerState& p, int activePlayers, AudioEngine& audio)
{
    if (!p.inInstancedArena)
        p.preArenaPos = { arenaCenter.x + arenaRadius + 10.0f, 0.0f, arenaCenter.z };
    p.inInstancedArena = true;
    p.arenaActive = true;
    p.menu = MenuMode::None;
    p.drivingVehicleIdx = -1;

    if (!p.dinos.empty())
    {
        int bestIdx = -1;
        int ai = std::clamp(p.activeDinoIdx, 0, static_cast<int>(p.dinos.size()) - 1);
        if (!p.dinos[ai].isEgg && !p.dinos[ai].knockedOut && p.dinos[ai].hp > 0.0f) bestIdx = ai;
        else
        {
            for (size_t di = 0; di < p.dinos.size(); ++di)
                if (!p.dinos[di].isEgg && !p.dinos[di].knockedOut && p.dinos[di].hp > 0.0f) { bestIdx = static_cast<int>(di); break; }
        }
        if (bestIdx >= 0) { p.ridingDinoIdx = bestIdx; p.activeDinoIdx = bestIdx; }
    }

    int existingHost = -1;
    for (int oi = 0; oi < activePlayers; ++oi)
    {
        if (oi != p.playerIndex && players[oi].arenaActive && players[oi].inInstancedArena)
        {
            existingHost = oi;
            break;
        }
    }

    p.inArenaZone = true;
    float ringAng = 1.57079f + static_cast<float>(p.playerIndex) * 0.55f;
    float spawnR = 24.0f;
    p.pos = { ARENA_INST_X + std::cos(ringAng) * spawnR, 0.0f, ARENA_INST_Z + std::sin(ringAng) * spawnR };
    p.yaw = std::atan2(ARENA_INST_X - p.pos.x, ARENA_INST_Z - p.pos.z);
    p.camYaw = p.yaw;
    p.velX = 0.0f; p.velZ = 0.0f; p.velY = 0.0f;
    p.grounded = true;
    p.isFlying = false;
    p.climbing = false;
    p.swimming = false;
    p.wasAirborneOnFoot = false;
    if (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()))
    {
        p.dinos[p.ridingDinoIdx].pos = p.pos;
        p.dinos[p.ridingDinoIdx].yaw = p.yaw;
    }

    if (existingHost >= 0)
    {
        p.arenaBattleType = players[existingHost].arenaBattleType;
        p.arenaNpcs = players[existingHost].arenaNpcs;
        p.arenaNpcHp = players[existingHost].arenaNpcHp;
        p.arenaNpcMaxHp = players[existingHost].arenaNpcMaxHp;
        p.toastText = "JOINED LIVE PAYCOM ARENA MATCH! Stay mounted until your dino falls!";
        p.toastTimer = 4.0f;
        audio.Play(SfxId::DinoRoar, 0.85f, 1.0f);
        return;
    }

    p.arenaNpcs.clear();
    if (p.arenaBattleType == 1)
    {
        p.arenaNpcHp = 0.0f;
        p.arenaNpcMaxHp = 0.0f;
        p.hp = p.maxHp;
        for (int oi = 0; oi < activePlayers; ++oi)
        {
            if (oi == p.playerIndex) continue;
            PlayerState& o = players[oi];
            if (o.inArenaZone || o.menu == MenuMode::ArenaSetup)
                StartOrJoinInstancedArena(o, activePlayers, audio);
        }
        p.toastText = "PAYCOM STADIUM PVP STARTED! Fight inside the Coliseum!";
        p.toastTimer = 4.0f;
    }
    else
    {
        int npcSp = std::clamp(p.arenaNpcSpeciesIdx, 0, std::max(0, static_cast<int>(species.size()) - 1));
        int cnt = std::clamp(p.arenaNpcCount, 1, 6);
        float totalMaxHp = 0.0f;
        for (int ni = 0; ni < cnt; ++ni)
        {
            ArenaNpcFighter nf;
            nf.speciesIdx = (ni == 0) ? npcSp : ((npcSp + ni) % std::max(1, static_cast<int>(species.size())));
            float spread = (cnt > 1) ? ((static_cast<float>(ni) / static_cast<float>(cnt - 1)) - 0.5f) * 1.45f : 0.0f;
            float ang = -1.57079f + spread;
            float dist = 20.0f + (ni % 2) * 6.0f;
            nf.pos = { ARENA_INST_X + std::cos(ang) * dist, 0.0f, ARENA_INST_Z + std::sin(ang) * dist };
            nf.yaw = std::atan2(p.pos.x - nf.pos.x, p.pos.z - nf.pos.z);
            static const float kDiffHp[4] = { 0.80f, 1.00f, 1.30f, 1.65f };
            nf.maxHp = (species.empty() ? 220.0f : species[nf.speciesIdx].baseHp * 1.15f) * kDiffHp[std::clamp(p.arenaDifficulty, 0, 3)];
            nf.hp = nf.maxHp;
            nf.attackTimer = 1.5f + ni * 0.35f;
            totalMaxHp += nf.maxHp;
            p.arenaNpcs.push_back(nf);
        }
        p.arenaNpcMaxHp = totalMaxHp;
        p.arenaNpcHp = totalMaxHp;
        p.arenaNpcPos = p.arenaNpcs[0].pos;
        p.toastText = "PAYCOM COLISEUM BATTLE! (" + std::to_string(cnt) + " Challengers - Stay Mounted!)";
        p.toastTimer = 4.2f;
    }
    audio.Play(SfxId::DinoRoar, 0.9f, 0.95f);
}

void GameplayState::EnterInterior(PlayerState& p, int slot, const std::string& name, const XMFLOAT3& returnPos, AudioEngine& audio)
{
    if (slot < 0 || slot > 9) return;
    if (p.drivingVehicleIdx >= 0 && p.drivingVehicleIdx < static_cast<int>(vehicles.size()))
    {
        vehicles[p.drivingVehicleIdx].driverPlayerIdx = -1;
        p.drivingVehicleIdx = -1;
    }
    p.ridingDinoIdx = -1; p.isFlying = false; p.climbing = false; p.swimming = false;
    p.interiorReturnPos = returnPos;
    p.inInteriorSlot = slot;
    p.inInteriorName = name;
    if (slot < static_cast<int>(houses.size())) p.activeHouseIdx = slot;
    float hz = static_cast<float>(slot) * HOUSE_INST_Z_STEP;
    p.pos = { HOUSE_INST_X, 0.0f, hz + 3.0f };
    p.velY = 0.0f; p.velX = 0.0f; p.velZ = 0.0f;
    p.yaw = 3.14159f; p.camYaw = 3.14159f;
    p.doorCooldown = 1.4f; p.doorPushTimer = 0.45f;
    p.toastText = (slot < 5)
        ? ("ENTERED " + name + " - Walk to the Steel Safe to store gear!")
        : ("ENTERED " + name + " - Walk back through the door to exit.");
    p.toastTimer = 3.5f;
    audio.Play(SfxId::UiClick, 0.65f, 1.05f);
}

void GameplayState::ExitInterior(PlayerState& p, AudioEngine& audio)
{
    if (p.inInteriorSlot < 0) return;
    std::string nm = p.inInteriorName.empty() ? "BUILDING" : p.inInteriorName;
    p.inInteriorSlot = -1; p.inInteriorName.clear(); p.menu = MenuMode::None;
    float gy = physics::GetTerrainHeight(p.interiorReturnPos.x, p.interiorReturnPos.z);
    p.pos = { p.interiorReturnPos.x, gy, p.interiorReturnPos.z };
    p.velY = 0.0f; p.velX = 0.0f; p.velZ = 0.0f;
    p.doorCooldown = 1.5f; p.doorPushTimer = 0.45f;
    p.toastText = "EXITED " + nm + " - Back in Oklahoma City!";
    p.toastTimer = 2.4f;
    audio.Play(SfxId::UiClick, 0.60f, 0.92f);
}

void GameplayState::RestoreBenchedPokemonDinos(PlayerState& p)
{
    // Benched Pokemon-battle party members are parked at y = -60 m. Put any of them
    // back on the city ground next to where the trainer entered the arena.
    const float rx = p.preArenaPos.x + 3.0f;
    const float rz = p.preArenaPos.z + 2.0f;
    const float gy = physics::GetTerrainHeight(rx, rz);
    int slot = 0;
    for (auto& d : p.dinos)
    {
        if (d.pos.y < -20.0f)
        {
            d.pos = { rx + 1.2f * static_cast<float>(slot % 3), gy, rz + 1.2f * static_cast<float>(slot / 3) };
            d.moveSpeed = 0.0f;
            ++slot;
        }
    }
}

void GameplayState::ExitInstancedArena(PlayerState& p)
{
    if (p.pkInBattle)
    {
        p.pkInBattle = false;
        p.pkSide = -1;
        p.pkPauseReturn = MenuMode::None;
        RemoveRentalDinos(p);
        bool anyPk = false;
        for (const auto& o : players) if (&o != &p && o.pkInBattle) anyPk = true;
        if (!anyPk) pk.active = false;
    }
    // Unconditional: no dino owned by p may stay stranded underground after leaving the arena,
    // even if pkInBattle was already cleared by the caller.
    RestoreBenchedPokemonDinos(p);
    if (!p.inInstancedArena && !p.arenaActive) return;
    p.inInstancedArena = false;
    p.inArenaZone = false;
    p.arenaActive = false;
    p.arenaNpcs.clear();
    p.arenaReentryCooldown = 3.5f;
    float exitOffset = (static_cast<float>(p.playerIndex) - 1.5f) * 3.0f;
    p.pos = { arenaCenter.x + exitOffset, 0.0f, arenaCenter.z + arenaRadius + 16.0f };
    p.velX = 0.0f; p.velZ = 0.0f; p.velY = 0.0f;
    p.grounded = true;
    p.isFlying = false;
    p.climbing = false;
    p.swimming = false;
    p.wasAirborneOnFoot = false;
    p.fallPeakY = 0.0f;
    p.yaw = 0.0f;
    p.camYaw = 0.0f;
    for (auto& d : p.dinos)
        if (!d.isEgg && d.hp <= 0.0f) d.hp = d.maxHp * 0.5f;
    if (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()))
    {
        p.dinos[p.ridingDinoIdx].pos = p.pos;
        p.dinos[p.ridingDinoIdx].yaw = p.yaw;
    }
}

const CareerStageDef* GameplayState::GetActiveCareerStage() const
{
    if (careerChapter < 0 || careerChapter >= static_cast<int>(careerChapters.size())) return nullptr;
    const auto& ch = careerChapters[careerChapter];
    if (ch.stages.empty()) return nullptr;
    int si = std::clamp(careerStage, 0, static_cast<int>(ch.stages.size()) - 1);
    return &ch.stages[si];
}

bool GameplayState::GetWaterSurfaceY(float x, float z, float& outWaterY) const
{
    // v4.5.0: All 5 OKC water basins use terrain-relative surface height so walking into water ALWAYS triggers wading/swimming!
    const float gY = physics::GetTerrainHeight(x, z);
    // 1. Bricktown Canal (bricktownPos, 16m x 210m)
    if (std::fabs(x - bricktownPos.x) <= 8.0f && std::fabs(z - bricktownPos.z) <= 105.0f)
    { outWaterY = gY + 0.16f; return true; }
    // 2. Myriad Botanical Gardens Pond
    if (std::fabs(x - myriadPos.x) <= 19.0f && std::fabs(z - (myriadPos.z + 10.0f)) <= 11.0f)
    { outWaterY = gY + 0.18f; return true; }
    // 3. Scissortail Park Pond
    if (std::fabs(x - (scissortailPos.x - 18.0f)) <= 16.0f && std::fabs(z - (scissortailPos.z - 12.0f)) <= 10.0f)
    { outWaterY = gY + 0.16f; return true; }
    // 4. Oklahoma River (E-W mid-block corridor, bridges carry the N-S 1:1 roads across)
    if (std::fabs(x) <= 710.0f && std::fabs(z - physics::kOklahomaRiverZ) <= physics::kOklahomaRiverHalfW)
    {
        bool onBridge = false;
        for (float rc : physics::kOkcRoadCoords) if (std::fabs(x - rc) <= 8.0f) { onBridge = true; break; }
        if (!onBridge) { outWaterY = gY + 0.12f; return true; }
    }
    // 5. Bricktown density canal (N-S mid-block corridor)
    if (std::fabs(x - physics::kBricktownCanalX) <= physics::kBricktownCanalHalfW &&
        std::fabs(z - physics::kBricktownCanalZ) <= physics::kBricktownCanalHalfLen)
    { outWaterY = gY + 0.12f; return true; }
    return false;
}

int GameplayState::DrawRandomEggSpecies()
{
    int spCount = std::max(1, static_cast<int>(species.size()));
    if (!eggRngSeeded)
    {
        std::random_device rd;
        uint64_t tSeed = static_cast<uint64_t>(std::chrono::high_resolution_clock::now().time_since_epoch().count());
        uint32_t s = rd() ^ static_cast<uint32_t>(tSeed) ^ static_cast<uint32_t>(tSeed >> 32);
        eggRng.seed(s);
        eggRngSeeded = true;
    }
    if (eggSpeciesBag.empty())
    {
        eggSpeciesBag.clear();
        for (int i = 0; i < spCount; ++i)
        {
            eggSpeciesBag.push_back(i);
            // Ground species appear 2x per bag while flying species appear 1x (rarer, still 100% guaranteed!)
            if (i < static_cast<int>(species.size()) && !species[i].canFly)
                eggSpeciesBag.push_back(i);
        }
        std::shuffle(eggSpeciesBag.begin(), eggSpeciesBag.end(), eggRng);
    }
    int chosen = eggSpeciesBag.back();
    eggSpeciesBag.pop_back();
    return std::clamp(chosen, 0, spCount - 1);
}


// ============================================================================
// v3.0 realistic physics calibration (docs/realistic_physics_calibration.md)
// ============================================================================
struct VehTune
{
    float a0;          // launch acceleration m/s^2 (from 0-60 target)
    float brakeDecel;  // m/s^2
    float peakLatG;    // dry peak lateral g
    float ssf;         // static stability factor
    float rollGrad;    // deg per g
    float wheelbase;   // m
    float cdA;         // Cd * frontal area
    float massKg;
    float driveFront;  // driven axle load fraction for traction limit
    float suspHz;      // suspension natural frequency
    float zeta;        // damping ratio
    // CRASH3 / Campbell coefficients (m/s and 1/s): front, rear, side
    float b0f, b1f, b0r, b1r, b0s, b1s;
    float topSpeed;    // m/s real class top speed (v3.3.0: fixed field order to match initializers!)
};

static const VehTune& GetVehTune(VehicleKind k, bool isPolice)
{
    // v4.4.0: GTA V-Style Grounded Vehicle Weight & Momentum Specs (real 0-60 mph, 60-0 m braking, critically-damped zeta ~0.80, true massKg!)
    //                                  a0     brake   latG   ssf    roll  wb     cdA    kg      drvF   hz    zeta  b0f    b1f    b0r    b1r    b0s    b1s    topSpd
    static const VehTune kSedan   = {  4.55f,  8.40f, 0.88f, 1.40f, 4.6f, 2.80f, 0.66f, 1720.f, 0.72f, 1.35f, 0.80f, 1.78f, 23.7f, 1.90f, 20.4f, 0.95f, 29.2f, 52.0f };
    static const VehTune kPickup  = {  3.65f,  7.50f, 0.80f, 1.22f, 5.6f, 3.70f, 0.98f, 2480.f, 0.65f, 1.15f, 0.82f, 1.59f, 19.5f, 1.57f, 26.1f, 0.88f, 17.7f, 46.5f };
    static const VehTune kSUV     = {  3.90f,  7.80f, 0.82f, 1.20f, 5.8f, 2.95f, 0.96f, 2350.f, 0.80f, 1.15f, 0.82f, 1.69f, 20.7f, 1.67f, 27.8f, 0.92f, 18.5f, 49.0f };
    static const VehTune kSports  = {  7.45f,  9.80f, 1.08f, 1.60f, 2.8f, 2.55f, 0.60f, 1450.f, 0.85f, 1.75f, 0.82f, 1.64f, 23.2f, 1.67f, 20.0f, 1.05f, 27.3f, 66.0f };
    static const VehTune kMuscle  = {  5.90f,  8.60f, 0.94f, 1.45f, 4.2f, 2.95f, 0.70f, 1850.f, 0.60f, 1.45f, 0.78f, 1.57f, 22.2f, 1.59f, 19.1f, 0.99f, 25.7f, 60.0f };
    static const VehTune kPolice  = {  5.75f,  9.00f, 0.98f, 1.40f, 3.8f, 3.05f, 0.72f, 1780.f, 0.82f, 1.45f, 0.80f, 1.70f, 20.7f, 1.75f, 17.4f, 1.06f, 29.0f, 58.0f };
    static const VehTune kHatch   = {  4.35f,  8.50f, 0.88f, 1.38f, 4.5f, 2.60f, 0.65f, 1420.f, 0.78f, 1.35f, 0.80f, 1.62f, 25.4f, 1.64f, 24.0f, 1.01f, 26.9f, 48.0f };
    static const VehTune kWagon   = {  4.45f,  8.30f, 0.86f, 1.40f, 4.7f, 2.85f, 0.72f, 1780.f, 0.82f, 1.30f, 0.80f, 1.70f, 22.6f, 1.81f, 19.5f, 0.93f, 28.6f, 51.0f };
    static const VehTune kVan     = {  3.15f,  7.00f, 0.75f, 1.12f, 6.4f, 3.60f, 1.15f, 3400.f, 0.65f, 1.05f, 0.84f, 1.67f, 28.3f, 1.51f, 27.1f, 0.97f, 26.4f, 42.0f };
    static const VehTune kMinivan = {  3.80f,  7.70f, 0.82f, 1.24f, 5.4f, 3.05f, 0.88f, 2150.f, 0.75f, 1.20f, 0.82f, 1.72f, 29.6f, 1.67f, 27.7f, 0.84f, 26.9f, 47.0f };
    static const VehTune kStreet  = {  7.10f,  9.50f, 1.05f, 1.50f, 3.0f, 2.70f, 0.62f, 1480.f, 0.82f, 1.65f, 0.80f, 1.67f, 23.6f, 1.70f, 20.4f, 1.06f, 27.7f, 63.0f };
    static const VehTune kOffroad = {  3.85f,  7.60f, 0.82f, 1.15f, 6.0f, 2.95f, 1.06f, 2320.f, 0.85f, 1.15f, 0.82f, 1.64f, 26.4f, 1.59f, 26.4f, 0.81f, 28.4f, 46.0f };
    if (isPolice || k == VehicleKind::PoliceInterceptor) return kPolice;
    switch (k)
    {
    case VehicleKind::PickupTruck:  return kPickup;
    case VehicleKind::SUV:          return kSUV;
    case VehicleKind::SportsCoupe:  return kSports;
    case VehicleKind::MuscleCar:    return kMuscle;
    case VehicleKind::Hatchback:    return kHatch;
    case VehicleKind::StationWagon: return kWagon;
    case VehicleKind::DeliveryVan:  return kVan;
    case VehicleKind::Minivan:      return kMinivan;
    case VehicleKind::StreetCoupe:  return kStreet;
    case VehicleKind::OffRoad4x4:   return kOffroad;
    default:                        return kSedan;
    }
}

// Pacejka-lite normalized lateral force. B=10, C=1.3, E=0.97 -> peak near 8 deg slip.
static float PacejkaLat(float slip, float D, float B, float C, float E)
{
    float bx = B * slip;
    return D * std::sin(C * std::atan(bx - E * (bx - std::atan(bx))));
}

// Speed-dependent coefficient of restitution: ~0.46 at 2 mph, ~0.30 at 5 mph, ~0.12 at 20 mph, ~0.06 at 40 mph.
static float CrashRestitution(float closingSpeed)
{
    return 0.05f + 0.55f * std::exp(-std::max(0.0f, closingSpeed) / 3.0f);
}

static constexpr float kDeg2Rad = 0.01745329252f;

void GameplayState::ApplyVehiclePressurePointImpact(
    WorldVehicle& v,
    const XMFLOAT3& contactWorld,
    const XMFLOAT2& impulseXZ,
    float impactSpeed,
    float attackerMass,
    AudioEngine& audio,
    float extraHpDamage)
{
    float mass = std::max(0.6f, v.mass);
    float rx = contactWorld.x - v.pos.x;
    float rz = contactWorld.z - v.pos.z;
    float ry = contactWorld.y - v.pos.y;

    // Transform exact contact point & impulse direction into vehicle local space!
    float cs = std::cos(v.yaw), sn = std::sin(v.yaw);
    float localX =  rx * cs - rz * sn;
    float localZ =  rx * sn + rz * cs;
    float localY =  std::clamp(ry, 0.25f, 1.55f);
    XMFLOAT3 lPos = { std::clamp(localX, -v.halfW, v.halfW), localY, std::clamp(localZ, -v.halfL, v.halfL) };

    float iLen = std::max(0.01f, std::sqrt(impulseXZ.x * impulseXZ.x + impulseXZ.y * impulseXZ.y));
    float ldx =  (impulseXZ.x / iLen) * cs - (impulseXZ.y / iLen) * sn;
    float ldz =  (impulseXZ.x / iLen) * sn + (impulseXZ.y / iLen) * cs;
    float ldLen = std::max(0.01f, std::sqrt(ldx * ldx + ldz * ldz));
    XMFLOAT3 lDir = { ldx / ldLen, -0.10f, ldz / ldLen };

    // v4.5.0: Inelastic mass-weighted bump impulse + immediate tire-contact lateral damping (ZERO ice-sliding!)
    float massRatio = std::clamp(attackerMass / mass, 0.20f, 2.2f);
    float impScale = 0.55f; // Inelastic body absorption (~0.28 restitution feel)
    v.shoveVelX = std::clamp(v.shoveVelX + (impulseXZ.x * massRatio * impScale) / mass, -9.5f, 9.5f);
    v.shoveVelZ = std::clamp(v.shoveVelZ + (impulseXZ.y * massRatio * impScale) / mass, -9.5f, 9.5f);
    v.velX += (impulseXZ.x * massRatio * impScale) / (mass * 1.65f);
    v.velZ += (impulseXZ.y * massRatio * impScale) / (mass * 1.65f);
    // Damp lateral tire slip immediately on bump so cars feel heavy & grounded instead of gliding sideways like ice
    {
        float fX = std::sin(v.yaw), fZ = std::cos(v.yaw);
        float rX = std::cos(v.yaw), rZ = -std::sin(v.yaw);
        float vFwd = v.velX * fX + v.velZ * fZ;
        float vLat = (v.velX * rX + v.velZ * rZ) * 0.42f;
        v.velX = fX * vFwd + rX * vLat;
        v.velZ = fZ * vFwd + rZ * vLat;
        v.speed = vFwd;
    }
    float torqueY = (rx * impulseXZ.y - rz * impulseXZ.x) * (massRatio / (mass * 3.0f));
    v.angVelY = std::clamp(v.angVelY + torqueY, -1.85f, 1.85f);

    // Stamp exact continuous 3D impact into GPU crumple-zone impact list (accumulating nearby hits!)
    float newRad   = std::clamp(0.45f + attackerMass * 0.28f + impactSpeed * 0.025f, 0.45f, 1.85f);
    // CRASH3 / Campbell crush: C = max(0, (EBS - b0) / b1), per class and per zone (SAE 960897 stiffness).
    const VehTune& tune = GetVehTune(v.kind, v.isPolice);
    float nx0 = localX / std::max(0.45f, v.halfW);
    float nz0 = localZ / std::max(0.85f, v.halfL);
    int zone = 0; // 0 front, 1 rear, 2 side
    if (std::fabs(nx0) > std::fabs(nz0) && std::fabs(nx0) > 0.55f) zone = 2;
    else if (nz0 < 0.0f) zone = 1;
    float cb0 = (zone == 2) ? tune.b0s : (zone == 1 ? tune.b0r : tune.b0f);
    float cb1 = (zone == 2) ? tune.b1s : (zone == 1 ? tune.b1r : tune.b1f);
    // Rigid walls/buildings (heavy attacker) -> EBS = closing speed; car-vs-car shares energy by mass.
    float ebs = impactSpeed;
    if (attackerMass < 2.0f) ebs = impactSpeed * std::max(0.2f, attackerMass) / (std::max(0.2f, mass) + std::max(0.2f, attackerMass));
    float newDepth = std::max(0.0f, (ebs - cb0) / std::max(1.0f, cb1));
    bool cornerHit = (std::fabs(nx0) > 0.45f && std::fabs(nz0) > 0.45f);
    if (cornerHit) newDepth *= 1.35f + 0.25f * std::clamp((std::min(std::fabs(nx0), std::fabs(nz0)) - 0.45f) / 0.55f, 0.0f, 1.0f);
    newDepth *= std::clamp(0.85f + 0.15f * massRatio, 0.85f, 1.2f);
    newDepth = std::min(newDepth, zone == 2 ? v.halfW * 0.75f : v.halfL * 0.55f);
    if (impactSpeed < 2.2f) newDepth = std::min(newDepth, 0.015f); // <=5 mph bumper contact: scuff only
    float mphImpact = impactSpeed * 2.23694f;
    int mergedIdx = -1;
    for (int i = 0; i < v.impactCount; ++i)
    {
        float ddx = v.impacts[i].localPos.x - lPos.x;
        float ddy = v.impacts[i].localPos.y - lPos.y;
        float ddz = v.impacts[i].localPos.z - lPos.z;
        if (std::sqrt(ddx * ddx + ddy * ddy + ddz * ddz) < 0.55f) { mergedIdx = i; break; }
    }
    if (mergedIdx >= 0)
    {
        float prevD = v.impacts[mergedIdx].depth;
        v.impacts[mergedIdx].depth  = std::min(1.0f, std::sqrt(prevD * prevD + newDepth * newDepth * 0.72f)); // energy-combined crush
        v.impacts[mergedIdx].radius = std::min(1.55f, std::max(v.impacts[mergedIdx].radius, newRad));
    }
    else if (v.impactCount < MAX_CAR_IMPACTS)
    {
        v.impacts[v.impactCount++] = { lPos, lDir, newRad, newDepth };
    }
    else
    {
        // Replace shallowest existing dent
        int shallowIdx = 0;
        for (int i = 1; i < MAX_CAR_IMPACTS; ++i)
            if (v.impacts[i].depth < v.impacts[shallowIdx].depth) shallowIdx = i;
        v.impacts[shallowIdx] = { lPos, lDir, newRad, newDepth };
    }

    // Track zone indicators + progressive Vehicle HP!
    float nx = localX / std::max(0.45f, v.halfW);
    float nz = localZ / std::max(0.85f, v.halfL);
    float dmgAdd = std::clamp((impactSpeed - 2.0f) * 0.048f * massRatio, 0.06f, 0.55f);
    if (nz >  0.32f) v.dmgFront = std::min(1.0f, v.dmgFront + dmgAdd);
    if (nz < -0.32f) v.dmgRear  = std::min(1.0f, v.dmgRear  + dmgAdd);
    if (nx >  0.32f) v.dmgRight = std::min(1.0f, v.dmgRight + dmgAdd);
    if (nx < -0.32f) v.dmgLeft  = std::min(1.0f, v.dmgLeft  + dmgAdd);
    if (ry >  1.15f) v.dmgRoof  = std::min(1.0f, v.dmgRoof  + dmgAdd);

    // v3.0 staged crash signatures
    if (zone == 0)
    {
        v.frontCrush = std::max(v.frontCrush, newDepth);
        if (mphImpact >= 25.0f) v.hoodBuckle = std::max(v.hoodBuckle, std::clamp((v.frontCrush - 0.30f) / 0.45f, 0.0f, 1.0f));
        if (mphImpact >= 30.0f || v.hoodBuckle > 0.5f) v.windshieldCrack = std::max(v.windshieldCrack, std::clamp((mphImpact - 28.0f) / 22.0f, 0.15f, 1.0f));
        if (v.frontCrush > 0.35f) v.steamTimer = std::max(v.steamTimer, 18.0f + 20.0f * std::clamp((v.frontCrush - 0.35f) / 0.5f, 0.0f, 1.0f));
    }
    if (newDepth > 0.45f && mphImpact >= 20.0f)
    {
        // Wheel nearest the impact gets pushed back: camber/axle bend up to ~12 deg
        bool frontEnd = (localZ >= 0.0f);
        bool rightSide = (localX >= 0.0f);
        int wi = (frontEnd ? 0 : 2) + (rightSide ? 1 : 0);
        if (zone != 2 || cornerHit || std::fabs(nz0) > 0.45f)
            v.wheelBend[wi] = std::max(v.wheelBend[wi], std::clamp((newDepth - 0.45f) * 0.35f, 0.0f, 0.21f));
    }
    // Tall vehicles can be tripped into a rollover by a hard side hit
    if (zone == 2 && mphImpact >= 30.0f && tune.ssf < 1.30f && std::fabs(v.rollOver) < 0.05f && !v.rolledOver)
    {
        v.rollOverVel = std::max(v.rollOverVel, std::clamp((mphImpact - 28.0f) * 0.06f, 0.4f, 2.6f));
        v.rollOverDir = (nx0 > 0.0f) ? 1.0f : -1.0f;
    }

    if (!v.wrecked)
    {
        // Energy-based damage (~v^2), zero below the 5 mph bumper threshold
        float eOver = std::max(0.0f, impactSpeed * impactSpeed - 2.2f * 2.2f);
        float hpLoss = extraHpDamage + std::clamp(eOver * 0.052f * massRatio, 0.0f, 70.0f);
        v.hp = std::max(0.0f, v.hp - hpLoss);
        if (v.hp < v.maxHp * 0.40f) v.smokeLevel = std::max(v.smokeLevel, 0.5f);
        if (v.hp <= v.maxHp * 0.20f && (v.dmgFront > 0.35f || v.frontCrush > 0.35f) && v.fireStage < 2) v.fireStage = 2;
        if (v.hp <= v.maxHp * 0.15f && v.burnTimer <= 0.0f)
        {
            v.fireStage = 3;
            v.burnTimer = 2.8f;
            if (v.driverPlayerIdx >= 0 && v.driverPlayerIdx < MAX_LOCAL_PLAYERS)
            {
                players[v.driverPlayerIdx].toastText = "VEHICLE ON FIRE - BAIL OUT! [Y]";
                players[v.driverPlayerIdx].toastTimer = 3.0f;
            }
        }
    }

    v.impactFxTimer = 0.45f;
    v.lastImpactPos = contactWorld;
    float ix = impulseXZ.x / iLen, iz = impulseXZ.y / iLen;
    for (int s = 0; s < 5; ++s)
    {
        float jitter = (static_cast<float>(s) - 2.0f) * 1.1f;
        impactSparks.push_back({
            { contactWorld.x, std::max(0.55f, contactWorld.y), contactWorld.z },
            { ix * 4.5f - iz * jitter, 2.5f + s * 0.65f, iz * 4.5f + ix * jitter },
            0.14f, 0.32f, { 1.0f, 0.80f, 0.30f, 1.0f }
        });
    }
    dustPlumes.push_back({ { contactWorld.x, std::max(0.7f, contactWorld.y), contactWorld.z }, { ix * 1.2f, 1.8f, iz * 1.2f }, 0.95f, 1.1f });
    // Speed-scaled ejected parts (bumper covers, lenses, glass): 0 below 15 mph, 2-4 at 20-45, 6-10 at 50+
    int partCount = (mphImpact < 15.0f) ? 0 : (mphImpact < 20.0f ? 1 : (mphImpact < 50.0f ? 2 + static_cast<int>((mphImpact - 20.0f) / 15.0f) : 6 + static_cast<int>(std::min(4.0f, (mphImpact - 50.0f) / 5.0f))));
    for (int s = 0; s < partCount; ++s)
    {
        if (debris.size() >= 170) debris.erase(debris.begin());
        float f = 0.30f + 0.30f * static_cast<float>((s * 37) % 10) / 9.0f;
        float side = (static_cast<float>((s * 53) % 11) / 10.0f - 0.5f) * 0.9f;
        DebrisChunk ch;
        ch.pos = { contactWorld.x + ix * 0.3f, std::max(0.5f, contactWorld.y + 0.1f * static_cast<float>(s % 3)), contactWorld.z + iz * 0.3f };
        ch.vel = { ix * impactSpeed * f - iz * side * impactSpeed * 0.25f, 1.6f + 0.35f * static_cast<float>(s % 4), iz * impactSpeed * f + ix * side * impactSpeed * 0.25f };
        ch.rot = static_cast<float>(s) * 0.9f;
        ch.isGlass = (s % 3 == 0) || (v.windshieldCrack > 0.5f && s % 2 == 0);
        ch.isBrick = false;
        ch.size = ch.isGlass ? 0.12f : 0.22f;
        ch.life = 9.0f;
        ch.settled = false;
        ch.hazardActive = false;
        ch.mass = ch.isGlass ? 0.2f : 0.6f;
        debris.push_back(ch);
    }
    audio.Play(SfxId::BattleHit, std::clamp(0.55f + dmgAdd * 0.7f, 0.5f, 0.95f), 0.72f);
}

static bool RayVsLocalAABB(const XMFLOAT3& ro, const XMFLOAT3& rd, const XMFLOAT3& bmin, const XMFLOAT3& bmax, float maxT, float& outT)
{
    float tmin = 0.0f, tmax = maxT;
    const float o[3] = { ro.x, ro.y, ro.z };
    const float d[3] = { rd.x, rd.y, rd.z };
    const float mn[3] = { bmin.x, bmin.y, bmin.z };
    const float mx[3] = { bmax.x, bmax.y, bmax.z };
    for (int a = 0; a < 3; ++a)
    {
        if (std::fabs(d[a]) < 1e-6f)
        {
            if (o[a] < mn[a] || o[a] > mx[a]) return false;
        }
        else
        {
            float inv = 1.0f / d[a];
            float t1 = (mn[a] - o[a]) * inv;
            float t2 = (mx[a] - o[a]) * inv;
            if (t1 > t2) std::swap(t1, t2);
            tmin = std::max(tmin, t1);
            tmax = std::min(tmax, t2);
            if (tmin > tmax) return false;
        }
    }
    outT = tmin;
    return true;
}

bool GameplayState::EvaluateBulletVsOccupiedVehicle(
    WorldVehicle& v,
    const XMFLOAT3& shotOrigin,
    const XMFLOAT3& shotDir,
    float maxDist,
    float bulletDmg,
    AudioEngine& audio,
    bool& outHitDriver)
{
    outHitDriver = false;
    // Transform bullet ray into vehicle local space!
    float dx = shotOrigin.x - v.pos.x, dy = shotOrigin.y - v.pos.y, dz = shotOrigin.z - v.pos.z;
    float cs = std::cos(v.yaw), sn = std::sin(v.yaw);
    XMFLOAT3 ro = {  dx * cs - dz * sn, dy,  dx * sn + dz * cs };
    XMFLOAT3 rd = {  shotDir.x * cs - shotDir.z * sn, shotDir.y, shotDir.x * sn + shotDir.z * cs };

    float tOuter = 1e9f, tEngine = 1e9f, tDriver = 1e9f, tDriverDoor = 1e9f, tPassSide = 1e9f;
    bool hitOuter = RayVsLocalAABB(ro, rd, { -v.halfW, 0.18f, -v.halfL }, { v.halfW, 1.68f, v.halfL }, maxDist, tOuter);
    if (!hitOuter) return false;

    // 1. Solid steel engine block (0% penetration!)
    bool hitEngine = RayVsLocalAABB(ro, rd, { -v.halfW * 0.88f, 0.22f, 0.72f }, { v.halfW * 0.88f, 1.08f, v.halfL }, maxDist, tEngine);
    // 2. Opposite/passenger side + interior seat block (multi-layer = 0% penetration!)
    bool hitPassLayer = RayVsLocalAABB(ro, rd, { 0.05f, 0.25f, -0.85f }, { v.halfW, 1.25f, 0.65f }, maxDist, tPassSide);
    // 3. Single thin driver-side door sheet metal (partial ~40% penetration!)
    bool hitDriverDoor = RayVsLocalAABB(ro, rd, { -v.halfW - 0.05f, 0.35f, -0.55f }, { -v.halfW + 0.16f, 0.96f, 0.55f }, maxDist, tDriverDoor);
    // 4. Seated driver head/torso hitbox inside cabin
    bool hitDriver = RayVsLocalAABB(ro, rd, { -0.66f, 0.84f, -0.36f }, { -0.04f, 1.56f, 0.36f }, maxDist, tDriver);

    XMFLOAT3 hitWorld = { shotOrigin.x + shotDir.x * tOuter, shotOrigin.y + shotDir.y * tOuter, shotOrigin.z + shotDir.z * tOuter };
    // Engine block or multi-layer passenger side blocks bullet completely -> car HP + dent only!
    if ((hitEngine && (!hitDriver || tEngine <= tDriver + 0.05f)) || (hitPassLayer && (!hitDriver || tPassSide <= tDriver + 0.05f)))
    {
        float carDmg = hitEngine ? (bulletDmg * 1.45f) : (bulletDmg * 0.85f);
        ApplyVehiclePressurePointImpact(v, hitWorld, { shotDir.x * 1.2f, shotDir.z * 1.2f }, 5.5f, 0.25f, audio, carDmg);
        return true;
    }
    if (hitDriver)
    {
        // Check if single thin driver-side door was hit before driver hitbox (40% punch-through!)
        if (hitDriverDoor && tDriverDoor < tDriver)
        {
            static uint32_t sDoorRng = 135792468u;
            sDoorRng = sDoorRng * 1664525u + 1013904223u;
            float roll = static_cast<float>(sDoorRng & 0xFFFFu) / 65535.0f;
            ApplyVehiclePressurePointImpact(v, hitWorld, { shotDir.x * 0.8f, shotDir.z * 0.8f }, 4.5f, 0.2f, audio, bulletDmg * 0.75f);
            outHitDriver = (roll < 0.40f); // 40% punch-through at reduced damage, 60% stopped by door!
            return true;
        }
        // Direct window/windshield trajectory -> 100% penetration into driver!
        ApplyVehiclePressurePointImpact(v, hitWorld, { shotDir.x * 0.5f, shotDir.z * 0.5f }, 4.0f, 0.15f, audio, bulletDmg * 0.35f);
        outHitDriver = true;
        return true;
    }
    // Hit outer car body (trunk/fender/bumper) missing driver -> car damage only!
    ApplyVehiclePressurePointImpact(v, hitWorld, { shotDir.x * 0.9f, shotDir.z * 0.9f }, 4.5f, 0.2f, audio, bulletDmg * 0.90f);
    return true;
}

static constexpr int kNumHiddenEggSpots = 64;
static const XMFLOAT2 kOkcHiddenEggSpots[kNumHiddenEggSpots] = {
    // v3.1.0 audit fix: every spot verified >= 4 m from all 402 okc_layout.json building footprints
    // and >= 16 m from every one of the 15 road centerlines (road width 26 m), and outside water.
    {  -328.0f,  -164.0f }, {  -287.0f,  -287.0f }, {  -344.0f,  -308.0f }, {  -244.0f,  -118.0f },
    {  -152.8f,  -242.4f }, {   -73.5f,  -152.9f }, {  -217.0f,   -61.0f }, {  -335.0f,   -42.0f },
    {  -154.0f,   -74.0f }, {   -74.0f,  -296.0f }, {  -253.2f,  -214.8f }, {  -423.0f,  -223.6f },
    {   292.0f,   -62.0f }, {   253.0f,  -160.0f }, {   286.0f,    73.0f }, {   225.0f,   -26.0f },
    {   340.6f,  -119.6f }, {   378.0f,   -46.0f }, {   340.6f,    57.6f }, {   242.0f,  -228.0f },
    {   343.0f,  -251.0f }, {   424.0f,    26.0f }, {   286.0f,  -114.0f }, {   336.0f,   112.0f },
    {  -154.0f,   249.0f }, {  -423.0f,    23.7f }, {  -313.0f,   328.6f }, {   -72.0f,   294.0f },
    {  -234.0f,   218.0f }, {  -115.3f,   204.8f }, {  -253.6f,   287.4f }, {   -56.2f,   225.5f },
    {  -340.0f,   158.0f }, {  -200.0f,   339.0f }, {  -212.0f,   112.0f }, {  -292.0f,   106.0f },
    {   118.0f,   114.0f }, {    43.7f,   117.3f }, {   -56.3f,   117.3f }, {   208.0f,   118.0f },
    {  -386.0f,   114.0f }, {   312.0f,   112.0f }, {    38.0f,  -432.0f }, {   108.4f,  -390.0f },
    {  -253.2f,  -377.8f }, {   -48.6f,  -469.9f }, {   150.7f,  -336.2f }, {  -119.1f,  -383.5f },
    {  -320.0f,  -434.0f }, {    48.0f,  -518.0f }, {   242.0f,  -318.0f }, {   -74.0f,  -512.0f },
    {   160.0f,  -467.0f }, {  -434.0f,  -380.0f }, {   236.0f,   252.0f }, {    68.5f,   387.5f },
    {   161.0f,   433.0f }, {   387.5f,   205.3f }, {   -28.0f,   384.0f }, {   109.0f,   340.0f },
    {  -107.0f,   433.0f }, {   218.0f,   380.0f }, {   309.0f,   286.0f }, {    24.0f,   465.0f },
};

int GameplayState::PickFreshEggSpot(const std::vector<int>& excludeSpots)
{
    std::vector<int> candidates;
    candidates.reserve(kNumHiddenEggSpots);
    for (int i = 0; i < kNumHiddenEggSpots; ++i)
    {
        bool blocked = false;
        for (int ex : excludeSpots) if (ex == i) { blocked = true; break; }
        if (!blocked)
            for (int r : recentEggSpots) if (r == i) { blocked = true; break; }
        if (!blocked) candidates.push_back(i);
    }
    if (candidates.empty())
    {
        // Only after rotating through nearly all 64 hiding spots, clear oldest half of history
        if (recentEggSpots.size() > 16)
            recentEggSpots.erase(recentEggSpots.begin(), recentEggSpots.begin() + recentEggSpots.size() / 2);
        else
            recentEggSpots.clear();
        for (int i = 0; i < kNumHiddenEggSpots; ++i)
        {
            bool blocked = false;
            for (int ex : excludeSpots) if (ex == i) { blocked = true; break; }
            if (!blocked) candidates.push_back(i);
        }
    }
    int chosen = candidates.empty() ? 0 : candidates[eggRng() % candidates.size()];
    recentEggSpots.push_back(chosen);
    while (recentEggSpots.size() > 48) recentEggSpots.erase(recentEggSpots.begin());
    return chosen;
}

void GameplayState::InitNewGame(int activePlayers)
{
    if (shops.size() >= 4)
    {
        shops[0].worldPos = {   15.0f, 0.0f, -577.5f }; // Dino Mart (Automobile Alley)
        shops[1].worldPos = {  322.5f, 0.0f, -127.5f }; // Armor Forge (Bricktown)
        shops[2].worldPos = {   87.0f, 0.0f, -202.5f }; // Tool Shop (Downtown OKC)
        shops[3].worldPos = {   36.0f, 0.0f,  -82.5f }; // City Armory (Near Paycom Center)
    }

    for (int i = 0; i < MAX_LOCAL_PLAYERS; ++i)
    {
        PlayerState& p = players[i];
        p = PlayerState{};
        p.playerIndex = i;
        p.pos = { -9.0f + i * 4.0f, 0.0f, -204.0f };
        const int defSkins[4]   = { 2, 1, 4, 3 };
        const int defHairs[4]   = { 0, 1, 1, 2 };
        const int defJackets[4] = { 0, 1, 2, 5 }; // P1 Red, P2 Blue, P3 Green, P4 Gold
        const int defPants[4]   = { 0, 1, 2, 6 };
        p.skinIdx = defSkins[i % 4];
        p.hairIdx = defHairs[i % 4];
        p.jacketIdx = defJackets[i % 4];
        p.pantsIdx = defPants[i % 4];
        p.hatStyle = 0;
        p.yaw = 3.14159f;
        p.camYaw = 3.14159f;
        p.camPitch = 0.24f;

        // Starter Brachiosaurus egg (hatches in 8s or instantly via Care menu!)
        OwnedDino starter;
        starter.speciesIdx = 0; // Brachiosaurus
        starter.stage = 0;
        starter.isEgg = true;
        starter.hatchTimer = 8.0f;
        starter.pos = { p.pos.x + 4.0f + i * 1.6f, 0.0f, p.pos.z + 4.5f };
        starter.maxHp = GetDinoEffectiveMaxHp(starter);
        starter.hp = starter.maxHp;
        p.dinos.push_back(starter);
        p.activeDinoIdx = 0;
        p.toastText = "Free Roam Ready! Gold Marker = Career | D-Pad Up:Inv Down:Care";
        p.toastTimer = 6.5f;
    }

    careerChapter = 0;
    careerActive = false;
    careerProgress = 0;
    debris.clear();
    damageSites.clear();
    policeUnits.clear();
    bloodParticles.clear();
    bloodDecals.clear();
    dustPlumes.clear();
    bulletTracers.clear();
    muzzleFlashes.clear();
    impactSparks.clear();
    explosions.clear();

    // Hidden Cash Stashes in city alleys AND on skyscraper rooftops (rewarding Pteranodon flight!)
    cashPickups.clear();
    cashPickups.push_back({ { -26.0f, 30.2f,  52.0f }, 125, false, true }); // Rooftop stash 1
    cashPickups.push_back({ {  74.0f, 34.2f, -22.0f }, 150, false, true }); // Rooftop stash 2
    cashPickups.push_back({ {  16.0f, 32.2f, -54.0f }, 135, false, true }); // Rooftop stash 3
    cashPickups.push_back({ { -74.0f, 28.2f,  18.0f }, 110, false, true }); // Rooftop stash 4
    cashPickups.push_back({ { -42.0f,  0.4f,  36.0f },  75, false, true }); // Alley stash 1
    cashPickups.push_back({ {  62.0f,  0.4f, -38.0f },  85, false, true }); // Alley stash 2
    cashPickups.push_back({ { 152.0f,  0.4f, 128.0f },  95, false, true }); // Bricktown stash
    cashPickups.push_back({ { wdShopPos.x + 14.0f, 0.4f, wdShopPos.z + 18.0f }, 150, false, true }); // 807 SE 83rd St (WD Distributing) stash!

    // v4.0.0: Wild Dinosaur Biome Territories across real Oklahoma City districts!
    wildDinos.clear();
    struct WildSeed { int sp; float x, z, rad, ph; DinoBiome biome; };
    // v4.4.0: Curated 10-dinosaur wild OKC distribution (~38% trimmed, >= 140 m apart, ZERO clustering!)
    std::vector<WildSeed> seeds = {
        // Biome 1: Auto Alley / Industrial SE 83rd (spaced > 400m apart)
        {  3,   45.0f, -610.0f, 26.0f, 0.4f, DinoBiome::AutoAlleyIndustrial }, // Velociraptor (North Auto Alley)
        {  9,  210.0f,  585.0f, 24.0f, 2.9f, DinoBiome::AutoAlleyIndustrial }, // Dilophosaurus (SE 83rd Industrial)
        // Biome 2: Scissortail Park & Southwest Meadows (spaced > 175m apart)
        {  2, -310.0f,  215.0f, 26.0f, 0.9f, DinoBiome::ScissortailPark },     // Triceratops (Scissortail Great Lawn)
        {  4, -520.0f,  310.0f, 24.0f, 3.6f, DinoBiome::ScissortailPark },     // Stegosaurus (Southwest Park)
        {  7, -150.0f,  480.0f, 22.0f, 2.2f, DinoBiome::ScissortailPark },     // Ankylosaurus (South River Meadow)
        // Biome 3: Downtown OKC / Devon / Midtown (spaced > 200m apart)
        {  5, -455.0f, -235.0f, 32.0f, 0.5f, DinoBiome::DowntownDevonAir },    // Pteranodon (Myriad Gardens sky)
        { 14, -220.0f, -490.0f, 34.0f, 2.1f, DinoBiome::DowntownDevonAir },    // Quetzalcoatlus (Midtown skyline)
        {  1, -485.0f, -520.0f, 26.0f, 1.2f, DinoBiome::DowntownDevonAir },    // Apex T-Rex (West Devon Perimeter)
        // Biome 4: Bricktown Canal / East Oklahoma River (spaced > 220m apart)
        {  6,  465.0f,  -95.0f, 26.0f, 0.8f, DinoBiome::BricktownCanalRiver }, // Spinosaurus (East Bricktown)
        { 10,  220.0f,  265.0f, 26.0f, 4.3f, DinoBiome::BricktownCanalRiver }  // Carnotaurus (Oklahoma River Corridor)
    };
    for (const auto& s : seeds)
    {
        WildDino wd;
        wd.biome = s.biome;
        wd.speciesIdx = s.sp % static_cast<int>(species.size());
        wd.home = { s.x, s.z };
        wd.pos = { s.x + s.rad, physics::GetTerrainHeight(s.x + s.rad, s.z), s.z };
        wd.orbitRadius = s.rad;
        wd.phase = s.ph;
        wd.hp = species[wd.speciesIdx].baseHp;
        wildDinos.push_back(wd);
    }
    InitDestructibleHydrants();

    // v2.5: 21 well-spaced hidden dinosaur egg nests across OKC (half of v2.4)
    // Fisher-Yates shuffled 15-species bag guarantees ALL 15 species appear at least once!
    eggs.clear();
    eggSpeciesBag.clear();
    careerStage = 0;
    careerStageSetupKey = -1;
    // v3.0: 21 active concealed egg nests drawn from a 64-spot city-wide hidden pool with 48-spot anti-repeat history!
    const size_t numActiveEggs = 21;
    (void)DrawRandomEggSpecies(); // seed eggRng
    eggSpeciesBag.clear();        // reset so first 15 spots cover all 15 species 100%!
    eggs.resize(numActiveEggs);
    std::vector<int> usedNow;
    usedNow.reserve(numActiveEggs);
    for (size_t i = 0; i < numActiveEggs; ++i)
    {
        int spot = PickFreshEggSpot(usedNow);
        usedNow.push_back(spot);
        int spIdx = DrawRandomEggSpecies();
        const XMFLOAT2& pt = kOkcHiddenEggSpots[spot];
        eggs[i] = { spIdx, { pt.x, physics::GetTerrainHeight(pt.x, pt.y), pt.y }, false, 0.0f, spot };
    }
    InitPedestrians();

    // Gatherable trees & mineral nodes across central park & outer parks
    resources.clear();
    XMFLOAT2 treePts[] = {
        { 14.0f, 14.0f }, { -14.0f, 14.0f }, { 14.0f, -14.0f }, { -14.0f, -14.0f },
        { 38.0f, 26.0f }, { 52.0f, 24.0f },  { 132.0f, 132.0f }, { -132.0f, 132.0f },
        { 134.0f, -134.0f }, { -175.0f, 16.0f }, { 216.0f, 12.0f }
    };
    for (auto& pt : treePts)
        resources.push_back({ false, { pt.x, 0.0f, pt.y }, 4, 0.0f });

    XMFLOAT2 orePts[] = {
        { 40.0f, 44.0f }, { 56.0f, 34.0f }, { -36.0f, -30.0f }, { -52.0f, -40.0f },
        { 36.0f, -44.0f }, { 150.0f, -148.0f }, { -150.0f, 148.0f }, { 226.0f, -10.0f }
    };
    for (auto& pt : orePts)
        resources.push_back({ true, { pt.x, 0.0f, pt.y }, 4, 0.0f });

    // Scale tree/ore positions by 1.5x to match expanded OKC city & ground to rolling terrain
    for (size_t ri = 0; ri < resources.size(); ++ri)
    {
        resources[ri].pos.x *= 1.5f;
        resources[ri].pos.z *= 1.5f;
        resources[ri].pos.y = physics::GetTerrainHeight(resources[ri].pos.x, resources[ri].pos.z);
        resources[ri].treeHeight = 6.8f + static_cast<float>((ri * 17) % 10) * 0.48f;
        resources[ri].seed = static_cast<uint32_t>(ri + 1) * 2654435761u;
        resources[ri].falling = false;
        resources[ri].leanAngle = 0.0f;
        resources[ri].shakeTimer = 0.0f;
    }
    woodLogPickups.clear();
    shellCasings.clear();
    InitVehicles();
    SpawnAutoAlleyDealershipCars();
    // v3.4.0: Populate 64 breakable median bushes along OKC avenues (shatter into leaves on impact, zero car snagging!)
    breakableBushes.clear();
    static const float kMedX[4] = { -180.0f, 0.0f, 90.0f, 180.0f };
    static const float kMedZ[8] = { -315.0f, -225.0f, -135.0f, -45.0f, 45.0f, 135.0f, 225.0f, 315.0f };
    for (int mx = 0; mx < 4; ++mx)
    {
        for (int mz = 0; mz < 8; ++mz)
        {
            for (int side = 0; side < 2; ++side)
            {
                BreakableBush bb;
                float bx = kMedX[mx] + (side == 0 ? -9.5f : 9.5f);
                float bz = kMedZ[mz] + (side == 0 ? -6.0f : 6.0f);
                bb.pos = { bx, physics::GetTerrainHeight(bx, bz), bz };
                bb.radius = 1.05f;
                bb.scale = 0.88f + 0.24f * static_cast<float>((mx * 7 + mz * 3 + side) % 4) * 0.33f;
                bb.broken = false;
                bb.respawnTimer = 0.0f;
                breakableBushes.push_back(bb);
            }
        }
    }
    InitBuyableHouses();
    EnsurePlayerCount(activePlayers);
}

void GameplayState::EnsurePlayerCount(int activePlayers)
{
    lastActivePlayers = std::clamp(activePlayers, 1, static_cast<int>(MAX_LOCAL_PLAYERS));
    for (int i = 0; i < MAX_LOCAL_PLAYERS; ++i)
        players[i].playerIndex = i;
}

float GameplayState::GetDinoEffectiveHeight(const OwnedDino& d) const
{
    int sp = std::clamp(d.speciesIdx, 0, static_cast<int>(species.size()) - 1);
    int st = std::clamp(d.stage, 0, static_cast<int>(stages.size()) - 1);
    return species[sp].targetHeight * stages[st].scaleMul;
}

float GameplayState::GetDinoEffectiveDamage(const OwnedDino& d) const
{
    int sp = std::clamp(d.speciesIdx, 0, static_cast<int>(species.size()) - 1);
    int st = std::clamp(d.stage, 0, static_cast<int>(stages.size()) - 1);
    float armorBonus = 1.0f + d.armorTier * 0.12f;
    return species[sp].baseDamage * stages[st].dmgMul * armorBonus * GetDinoAttackMult(d);
}

float GameplayState::GetDinoEffectiveMaxHp(const OwnedDino& d) const
{
    int sp = std::clamp(d.speciesIdx, 0, static_cast<int>(species.size()) - 1);
    int st = std::clamp(d.stage, 0, static_cast<int>(stages.size()) - 1);
    float armorBonus = 1.0f + d.armorTier * 0.22f;
    return species[sp].baseHp * stages[st].hpMul * armorBonus * GetDinoHpMult(d);
}

XMFLOAT3 GameplayState::GetDinoSaddleWorldPos(const OwnedDino& d) const
{
    if (species.empty()) return { d.pos.x, d.pos.y + 2.2f, d.pos.z };
    int spIdx = std::clamp(d.speciesIdx, 0, static_cast<int>(species.size()) - 1);
    float scaleMul = 1.0f;
    if (!stages.empty())
        scaleMul = stages[std::clamp(d.stage, 0, static_cast<int>(stages.size()) - 1)].scaleMul;
    float sy = species[spIdx].saddleOffsetY * scaleMul;
    float sz = species[spIdx].saddleOffsetZ * scaleMul;
    return {
        d.pos.x + std::sin(d.yaw) * sz,
        d.pos.y + sy,
        d.pos.z + std::cos(d.yaw) * sz
    };
}

XMFLOAT3 GameplayState::GetDinoSaddleWorldPos(const OwnedDino& d, float bankRoll, float bankPitch, float liftY) const
{
    XMFLOAT3 base = GetDinoSaddleWorldPos(d);
    // Local saddle offset relative to the dinosaur origin, then banked with the body.
    float lx = 0.0f;
    float ly = (base.y - d.pos.y) + liftY;
    float lz = (base.x - d.pos.x) * std::sin(d.yaw) + (base.z - d.pos.z) * std::cos(d.yaw);
    // Roll about Z, then pitch about X (matches XMMatrixRotationZ * XMMatrixRotationX).
    float cr = std::cos(bankRoll), sr = std::sin(bankRoll);
    float rx = lx * cr - ly * sr;
    float ry = lx * sr + ly * cr;
    float rz = lz;
    float cp = std::cos(bankPitch), sp = std::sin(bankPitch);
    float px = rx;
    float py = ry * cp - rz * sp;
    float pz = ry * sp + rz * cp;
    float cy = std::cos(d.yaw), syw = std::sin(d.yaw);
    return {
        d.pos.x + px * cy + pz * syw,
        d.pos.y + py,
        d.pos.z - px * syw + pz * cy
    };
}

int GameplayState::GetWeaponMagIndex(ToolSlot s)
{
    switch (s)
    {
    case ToolSlot::Pistol:         return 0;
    case ToolSlot::Shotgun:        return 1;
    case ToolSlot::AssaultRifle:   return 2;
    case ToolSlot::SniperRifle:    return 3;
    case ToolSlot::RocketLauncher: return 4;
    default: return -1;
    }
}

int GameplayState::GetWeaponMagSize(ToolSlot s)
{
    switch (s)
    {
    case ToolSlot::Pistol:         return 12;
    case ToolSlot::Shotgun:        return 6;
    case ToolSlot::AssaultRifle:   return 30;
    case ToolSlot::SniperRifle:    return 5;
    case ToolSlot::RocketLauncher: return 1;
    default: return 0;
    }
}

float GameplayState::GetWeaponReloadTime(ToolSlot s)
{
    switch (s)
    {
    case ToolSlot::Pistol:         return 1.3f;
    case ToolSlot::Shotgun:        return 2.0f;
    case ToolSlot::AssaultRifle:   return 1.8f;
    case ToolSlot::SniperRifle:    return 2.2f;
    case ToolSlot::RocketLauncher: return 2.8f;
    default: return 1.5f;
    }
}

float GameplayState::GetDinoBodyRadius(int speciesIdx, int stage) const
{
    if (species.empty()) return 1.5f;
    int sp = std::clamp(speciesIdx, 0, static_cast<int>(species.size()) - 1);
    float scaleMul = 1.0f;
    if (!stages.empty())
        scaleMul = stages[std::clamp(stage, 0, static_cast<int>(stages.size()) - 1)].scaleMul;
    float h = species[sp].targetHeight * scaleMul;
    return std::clamp(h * 0.32f, 0.95f, 3.4f);
}

float GameplayState::GetDinoStrideLength(int speciesIdx, int stage) const
{
    if (species.empty()) return 3.0f;
    int sp = std::clamp(speciesIdx, 0, static_cast<int>(species.size()) - 1);
    float scaleMul = 1.0f;
    if (!stages.empty())
        scaleMul = stages[std::clamp(stage, 0, static_cast<int>(stages.size()) - 1)].scaleMul;
    return std::max(0.8f, species[sp].strideLength * scaleMul);
}

int GameplayState::ComputeStarsFromHeat(float heat) const
{
    if (heat >= cfg.wantedStar5Heat) return 5;
    if (heat >= cfg.wantedStar4Heat) return 4;
    if (heat >= cfg.wantedStar3Heat) return 3;
    if (heat >= cfg.wantedStar2Heat) return 2;
    if (heat >= cfg.wantedStar1Heat) return 1;
    return 0;
}

void GameplayState::SpawnImpactSparks(const XMFLOAT3& pos, const XMFLOAT3& normal, int count, const XMFLOAT4& color)
{
    static uint32_t sRng = 0x77A1C35u;
    auto randF = [&]() {
        sRng = sRng * 1664525u + 1013904223u;
        return static_cast<float>((sRng >> 8) & 0xFFFFu) / 65535.0f;
    };
    for (int i = 0; i < count; ++i)
    {
        if (impactSparks.size() >= 180) impactSparks.erase(impactSparks.begin());
        ImpactSpark sp;
        sp.pos = pos;
        sp.vel = {
            normal.x * (2.5f + randF() * 6.0f) + (randF() - 0.5f) * 6.5f,
            1.4f + randF() * 5.2f,
            normal.z * (2.5f + randF() * 6.0f) + (randF() - 0.5f) * 6.5f
        };
        sp.size = 0.10f + randF() * 0.14f;
        sp.life = 0.25f + randF() * 0.30f;
        sp.color = color;
        impactSparks.push_back(sp);
    }
}

void GameplayState::SpawnDustBurst(const XMFLOAT3& pos, const XMFLOAT3& normal, int count)
{
    static uint32_t sRng = 0x55B2D41u;
    auto randF = [&]() {
        sRng = sRng * 1664525u + 1013904223u;
        return static_cast<float>((sRng >> 8) & 0xFFFFu) / 65535.0f;
    };
    for (int i = 0; i < count; ++i)
    {
        if (dustPlumes.size() >= 120) dustPlumes.erase(dustPlumes.begin());
        DustPlume dp;
        dp.pos = {
            pos.x + normal.x * (0.4f + randF() * 0.8f) + (randF() - 0.5f) * 1.6f,
            std::max(0.45f, pos.y + (randF() - 0.4f) * 1.6f),
            pos.z + normal.z * (0.4f + randF() * 0.8f) + (randF() - 0.5f) * 1.6f
        };
        dp.vel = {
            normal.x * (0.7f + randF() * 1.4f) + (randF() - 0.5f) * 1.2f,
            0.9f + randF() * 1.6f,
            normal.z * (0.7f + randF() * 1.4f) + (randF() - 0.5f) * 1.2f
        };
        dp.size = 0.65f + randF() * 0.85f;
        dp.maxLife = 1.8f + randF() * 1.4f;
        dp.life = dp.maxLife;
        dustPlumes.push_back(dp);
    }
}

void GameplayState::TriggerRpgExplosion(const XMFLOAT3& pos, const XMFLOAT3& normal, int ownerPlayerIdx, AudioEngine& audio)
{
    audio.Play(SfxId::Explosion, 1.0f, 0.92f);
    if (explosions.size() >= 12) explosions.erase(explosions.begin());
    explosions.push_back({ pos, 0.0f, 1.25f, 13.5f });

    SpawnDustBurst(pos, normal, 12);
    SpawnImpactSparks(pos, normal, 24, { 1.0f, 0.58f, 0.12f, 1.0f });

    PlayerState* owner = (ownerPlayerIdx >= 0 && ownerPlayerIdx < MAX_LOCAL_PLAYERS) ? &players[ownerPlayerIdx] : nullptr;
    TriggerBuildingImpact({ pos.x, 0.0f, pos.z }, normal, 1.65f, owner, audio, std::clamp(pos.y, 1.6f, 6.5f));

    for (int pi = 0; pi < MAX_LOCAL_PLAYERS; ++pi)
    {
        float d = physics::Dist2D(players[pi].pos, pos);
        if (d < 38.0f)
            players[pi].cameraShakeTimer = std::max(players[pi].cameraShakeTimer, 0.68f * (1.0f - d / 40.0f));
    }

    const float blastR = 14.0f;
    for (auto& ped : pedestrians)
    {
        if (ped.state == PedState::KnockedOut) continue;
        float d = physics::Dist2D(ped.pos, pos);
        if (d < blastR)
        {
            float falloff = 1.0f - (d / blastR) * 0.65f;
            ped.hp -= 165.0f * falloff;
            ped.hitFlashTimer = 0.25f;
            float nx = (d > 0.1f) ? (ped.pos.x - pos.x) / d : 1.0f;
            float nz = (d > 0.1f) ? (ped.pos.z - pos.z) / d : 0.0f;
            ped.velX += nx * 16.0f * falloff;
            ped.velZ += nz * 16.0f * falloff;
            SpawnBloodBurst(ped.pos, 6);
            ped.velY = 3.8f + 3.2f * falloff;
            ped.knockPitch = 1.50f;
            physics::InitKnockdownRagdoll(ped.ragdoll, ped.velX, ped.velZ, ped.velY);
            if (owner) owner->cameraTrauma = std::min(1.0f, owner->cameraTrauma + 0.65f);
            if (ped.hp <= 0.0f)
            {
                ped.state = PedState::KnockedOut;
                ped.koTimer = 18.0f;
                cashPickups.push_back({ { ped.pos.x, 0.2f, ped.pos.z }, 15, false, false });
                if (owner && !owner->inArenaZone) AddWantedHeat(*owner, 55.0f, audio);
            }
            else
            {
                // v3.2.0: Surviving pedestrians are visibly knocked back & flat to the ground before recovering!
                ped.state = PedState::KnockedDown;
                ped.knockdownTimer = 3.4f + 1.8f * falloff;
                ped.targetPlayerIdx = ownerPlayerIdx;
                ped.stateTimer = 14.0f;
            }
        }
    }
    for (auto& pu : policeUnits)
    {
        if (pu.hp <= 0.0f) continue;
        float d = physics::Dist2D(pu.pos, pos);
        if (d < blastR)
        {
            pu.hp -= 175.0f * (1.0f - (d / blastR) * 0.6f);
            pu.hitFlashTimer = 0.25f;
            if (owner && !owner->inArenaZone) AddWantedHeat(*owner, 75.0f, audio);
            if (pu.hp <= 0.0f && owner) AdvanceCareer(*owner, "defeat_enemy", 1, audio);
        }
    }
    for (auto& wd : wildDinos)
    {
        if (wd.tamed || wd.respawnTimer > 0.0f) continue;
        float d = physics::Dist2D(wd.pos, pos);
        if (d < blastR)
        {
            float falloff = 1.0f - (d / blastR) * 0.55f;
            wd.hp -= 165.0f * falloff;
            wd.hitFlashTimer = 0.30f;
            wd.staggerTimer = 0.55f;
            wd.aggro = true;
            SpawnBloodBurst({ wd.pos.x, wd.pos.y + 1.2f, wd.pos.z }, 8);
            if (wd.hp <= 0.0f)
            {
                wd.respawnTimer = 45.0f;
                wd.aggro = false;
                if (owner)
                {
                    owner->coins += 65;
                    AwardXp(*owner, 70, audio);
                    if (wd.isDevonApexBoss) AdvanceCareer(*owner, "arena_win", 1, audio);
                    owner->toastText = "Defeated wild " + species[wd.speciesIdx].name + "! +65 Coins";
                    owner->toastTimer = 3.0f;
                }
            }
        }
    }
    // v3.2.0: Explosions visibly damage, crumple, shove & wreck vehicles within blast radius!
    for (auto& v : vehicles)
    {
        float d = physics::Dist2D(v.pos, pos);
        if (d < blastR)
        {
            float falloff = 1.0f - (d / blastR) * 0.60f;
            float nx = (d > 0.1f) ? (v.pos.x - pos.x) / d : 1.0f;
            float nz = (d > 0.1f) ? (v.pos.z - pos.z) / d : 0.0f;
            XMFLOAT3 hitPt = { v.pos.x - nx * v.halfW * 0.8f, v.pos.y + 0.85f, v.pos.z - nz * v.halfL * 0.5f };
            ApplyVehiclePressurePointImpact(v, hitPt, { nx * 12.0f * falloff, nz * 12.0f * falloff }, 18.0f * falloff, 1.8f, audio);
            v.hp = std::max(0.0f, v.hp - 145.0f * falloff);
            // v4.5.0: Real radial RPG blast knockback + vertical vehicle lift & roll kick!
            v.shoveVelX += nx * 16.5f * falloff;
            v.shoveVelZ += nz * 16.5f * falloff;
            v.velX += nx * 11.5f * falloff;
            v.velZ += nz * 11.5f * falloff;
            v.suspAirVel = std::max(v.suspAirVel, 4.8f * falloff);
            v.airborne = true;
            v.rollOverVel = std::max(v.rollOverVel, 1.15f * falloff);
            v.rollOverDir = (nx >= 0.0f) ? 1.0f : -1.0f;
            v.smokeTimer = std::max(v.smokeTimer, 8.0f);
            v.smokeLevel = std::max(v.smokeLevel, 0.75f);
            if (v.hp <= 0.0f && !v.wrecked)
            {
                v.wrecked = true;
                v.onFire = true;
                v.fireStage = 3;
                v.fireTimer = 14.0f;
                v.burnTimer = 22.0f;
            }
            else if (v.hp < v.maxHp * 0.45f)
            {
                v.onFire = true;
                v.fireStage = std::max(v.fireStage, 2);
                v.fireTimer = std::max(v.fireTimer, 8.0f);
            }
            if (owner && !owner->inArenaZone) AddWantedHeat(*owner, 45.0f, audio);
        }
    }
    // v3.2.0: Explosions damage nearby trees/rocks and knock down street props!
    for (auto& r : resources)
    {
        if (r.remaining > 0 && physics::Dist2D(r.pos, pos) < blastR * 0.85f)
        {
            r.shakeTimer = 0.55f;
            r.remaining = std::max(0, r.remaining - 2);
            if (r.remaining <= 0) { r.respawnTimer = 45.0f; r.falling = !r.isMineral; r.fallYaw = std::atan2(r.pos.x - pos.x, r.pos.z - pos.z); }
        }
    }
    if (knockedProps.size() < 96)
    {
        knockedProps.push_back({ pos, std::atan2(normal.x, normal.z), 1.45f });
    }
    if (owner && owner->arenaActive)
    {
        for (auto& nf : owner->arenaNpcs)
        {
            if (nf.hp <= 0.0f) continue;
            float d = physics::Dist2D(nf.pos, pos);
            if (d < blastR) nf.hp = std::max(0.0f, nf.hp - 150.0f * (1.0f - (d / blastR) * 0.55f));
        }
    }
}

void GameplayState::DamageDestructibleBuildingAt(
    const XMFLOAT3& hitPos,
    const XMFLOAT3& hitNormal,
    float damage,
    float hitHeight,
    PlayerState* attacker,
    AudioEngine& audio)
{
    if (damage <= 0.0f || destructibleBuildings.empty()) return;
    int bestIdx = -1;
    float bestDist = 4.5f;
    for (size_t i = 0; i < destructibleBuildings.size(); ++i)
    {
        const auto& b = destructibleBuildings[i];
        if (b.collapsing || b.collapsed || b.warningTimer > 0.0f) continue;
        float dx = std::max(0.0f, std::fabs(hitPos.x - b.center.x) - b.width * 0.5f);
        float dz = std::max(0.0f, std::fabs(hitPos.z - b.center.z) - b.depth * 0.5f);
        float d = std::sqrt(dx * dx + dz * dz);
        if (d < bestDist) { bestDist = d; bestIdx = static_cast<int>(i); }
    }
    if (bestIdx < 0) return;

    auto& b = destructibleBuildings[bestIdx];
    b.hp = std::max(0.0f, b.hp - damage);
    float pct = (b.maxHp > 1.0f) ? (b.hp / b.maxHp) : 0.0f;
    int newStage = (pct <= 0.0f) ? 4 : (pct <= 0.25f ? 3 : (pct <= 0.50f ? 2 : (pct <= 0.75f ? 1 : 0)));

    if (newStage > b.damageStage && newStage < 4)
    {
        b.damageStage = newStage;
        XMFLOAT3 burstP = { hitPos.x, std::clamp(hitHeight, 2.0f, b.height * 0.75f), hitPos.z };
        SpawnDustBurst(burstP, hitNormal, 10 + newStage * 4);
        audio.Play(SfxId::Explosion, 0.55f + newStage * 0.12f, 0.72f);
        if (attacker)
        {
            const char* lbl = (newStage == 1) ? "CRACKING!" : ((newStage == 2) ? "HEAVY STRUCTURAL DAMAGE!" : "CRITICAL - COLLAPSING SOON!");
            attacker->toastText = "BUILDING INTEGRITY " + std::to_string(static_cast<int>(pct * 100.0f)) + "% (" + lbl + ")";
            attacker->toastTimer = 2.6f;
        }
    }
    else if (attacker && b.hp > 0.0f && damage >= 35.0f)
    {
        attacker->toastText = "BUILDING INTEGRITY: " + std::to_string(static_cast<int>(pct * 100.0f)) + "%";
        attacker->toastTimer = 1.6f;
    }

    if (b.hp <= 0.0f && b.warningTimer <= 0.0f && !b.collapsing && !b.collapsed)
    {
        // 1.5s structural groan & rumble warning so anyone underneath has a split second to run clear!
        b.damageStage = 4;
        b.warningTimer = 1.50f;
        // Fall toward the damaged support side (opposite the outward hit normal)
        {
            float fl = std::sqrt(hitNormal.x * hitNormal.x + hitNormal.z * hitNormal.z);
            if (fl > 0.05f) { b.fallDirX = -hitNormal.x / fl; b.fallDirZ = -hitNormal.z / fl; b.toppleMode = true; }
            else { b.fallDirX = 0.0f; b.fallDirZ = 1.0f; b.toppleMode = false; }
            b.collapseTiltX = 0.0f; b.collapseTiltZ = 0.0f;
            b.collapseTiltNow = 0.0f; b.collapseDrop = 0.0f; b.collapseTime = 0.0f;
            b.dustSurgeDone = false; b.floorsDropped = 0;
        }
        audio.Play(SfxId::Explosion, 1.0f, 0.52f);
        for (int pi = 0; pi < MAX_LOCAL_PLAYERS; ++pi)
        {
            if (physics::Dist2D(players[pi].pos, b.center) < 55.0f)
            {
                players[pi].cameraShakeTimer = std::max(players[pi].cameraShakeTimer, 1.6f);
                players[pi].toastText = "BUILDING COLLAPSING! GET CLEAR OF FALLING DEBRIS!";
                players[pi].toastTimer = 3.2f;
            }
        }
        if (attacker)
            attacker->xp += 120;
    }
}

void GameplayState::TriggerBuildingImpact(
    const XMFLOAT3& impactPos,
    const XMFLOAT3& pushNormal,
    float intensity,
    PlayerState* shaker,
    AudioEngine& audio,
    float hitHeight)
{
    audio.Play(SfxId::MineralStrike, std::clamp(0.85f * intensity, 0.45f, 1.0f), 0.70f);
    audio.Play(SfxId::BattleHit, std::clamp(0.85f * intensity, 0.50f, 1.0f), 0.62f);

    if (shaker)
    {
        shaker->cameraShakeTimer = std::max(shaker->cameraShakeTimer, 0.34f);
        shaker->recoilVelX = pushNormal.x * (7.2f * intensity);
        shaker->recoilVelZ = pushNormal.z * (7.2f * intensity);
        if (!shaker->inArenaZone)
            AddWantedHeat(*shaker, 45.0f * std::clamp(intensity, 0.5f, 1.5f), audio);
    }

    XMFLOAT3 breachCenter = { impactPos.x, std::clamp(hitHeight, 1.4f, 8.0f), impactPos.z };
    SpawnDustBurst(breachCenter, pushNormal, 7);

    static uint32_t sRng = 0x1234567u;
    auto randF = [&]() {
        sRng = sRng * 1664525u + 1013904223u;
        return static_cast<float>((sRng >> 8) & 0xFFFFu) / 65535.0f;
    };
    const int count = 11;
    for (int i = 0; i < count; ++i)
    {
        if (debris.size() >= 140) debris.erase(debris.begin());
        DebrisChunk ch;
        float tanX = -pushNormal.z;
        float tanZ =  pushNormal.x;
        float lat = (randF() - 0.5f) * 2.6f;
        ch.pos = {
            impactPos.x + pushNormal.x * (0.25f + randF() * 0.35f) + tanX * lat,
            std::max(0.8f, breachCenter.y + (randF() - 0.45f) * 2.0f),
            impactPos.z + pushNormal.z * (0.25f + randF() * 0.35f) + tanZ * lat
        };
        ch.vel = {
            pushNormal.x * (0.35f + randF() * 0.65f) + tanX * (randF() - 0.5f) * 0.55f,
            -0.55f - randF() * 1.15f,
            pushNormal.z * (0.35f + randF() * 0.65f) + tanZ * (randF() - 0.5f) * 0.55f
        };
        ch.rot = randF() * 6.28f;
        ch.isGlass = (i % 4 == 0);
        ch.isBrick = !ch.isGlass && ((i & 1) == 0);
        ch.size = ch.isGlass ? (0.14f + randF() * 0.14f) : (0.24f + randF() * 0.34f);
        ch.life = 16.0f + randF() * 10.0f;
        ch.settled = false;
        ch.hazardActive = !ch.isGlass && (intensity >= 0.45f);
        ch.mass = ch.isGlass ? 0.2f : (0.65f + randF() * 1.35f * std::clamp(intensity, 0.5f, 2.0f));
        debris.push_back(ch);
    }

    // Apply structural HP damage to the exact hit building (progressive collapse!)
    DamageDestructibleBuildingAt(impactPos, pushNormal, intensity * 155.0f, hitHeight, shaker, audio);

    for (auto& ds : damageSites)
    {
        if (physics::Dist2D(ds.pos, impactPos) < 5.5f)
        {
            ds.damage = std::min(4.5f, ds.damage + 0.85f * intensity);
            ds.breachW = std::min(8.5f, ds.breachW + 0.65f);
            ds.breachH = std::min(7.2f, ds.breachH + 0.55f);
            ds.age = std::min(ds.age, cfg.crewArrivalSeconds * 0.5f);
            return;
        }
    }
    // v4.4.0: ONLY create a BuildingDamageSite if an actual building AABB wall is within 3.2 m!
    // Prevents RPG road/grass explosions from spawning a giant vertical gray concrete wall in the street!
    float bestWallDistSq = 3.2f * 3.2f;
    XMFLOAT3 snappedPos = impactPos;
    XMFLOAT3 snappedNrm = pushNormal;
    bool hitActualBuildingWall = false;
    for (const auto& b : destructibleBuildings)
    {
        if (b.height < 1.8f || b.collapsed) continue;
        float cx = std::clamp(impactPos.x, b.center.x - b.width * 0.5f, b.center.x + b.width * 0.5f);
        float cz = std::clamp(impactPos.z, b.center.z - b.depth * 0.5f, b.center.z + b.depth * 0.5f);
        float dx = impactPos.x - cx;
        float dz = impactPos.z - cz;
        float d2 = dx * dx + dz * dz;
        if (d2 < bestWallDistSq)
        {
            bestWallDistSq = d2;
            hitActualBuildingWall = true;
            snappedPos = { cx, physics::GetSurfaceHeight(cx, cz, 0.0f), cz };
            float dl = std::sqrt(d2);
            if (dl > 1e-4f) snappedNrm = { dx / dl, 0.0f, dz / dl };
        }
    }
    if (!hitActualBuildingWall) return;

    if (damageSites.size() >= 18) damageSites.erase(damageSites.begin());
    BuildingDamageSite site;
    site.pos = snappedPos;
    site.normal = snappedNrm;
    site.hitHeight = breachCenter.y;
    site.breachW = 2.6f + 0.6f * intensity;
    site.breachH = 2.2f + 0.5f * intensity;
    site.damage = std::clamp(0.85f * intensity, 0.7f, 1.5f);
    site.age = 0.0f;
    site.crewDispatched = false;
    site.isBrick = (impactPos.x > 160.0f) || ((static_cast<int>(std::fabs(impactPos.x + impactPos.z)) & 1) == 0);
    damageSites.push_back(site);
}

void GameplayState::AwardXp(PlayerState& p, int xpGain, AudioEngine& audio)
{
    int scaled = std::max(1, static_cast<int>(std::lround(static_cast<float>(xpGain) * cfg.xpMultiplier * cfg.playerXpRate)));
    p.xp += scaled;
    auto xpForLevel = [](int lvl) { return 140 + lvl * 95 + lvl * lvl * 18; };
    while (p.xp >= xpForLevel(p.level))
    {
        p.xp -= xpForLevel(p.level);
        p.level += 1;
        p.maxHp = 120.0f + (p.level - 1) * 14.0f;
        p.hp = p.maxHp;
        p.toastText = "LEVEL UP! Player Level " + std::to_string(p.level);
        p.toastTimer = 4.0f;
        audio.Play(SfxId::EggHatch, 0.7f, 1.15f);
    }
}

const char* GameplayState::GetCareerHowToTip(const std::string& targetType)
{
    if (targetType == "care_dino" || targetType == "care_or_ride")
        return "HOW TO: Press [D-PAD DOWN] for Dino Care -> Feed & Pet your dinosaur!";
    if (targetType == "visit_wd")
        return "HOW TO: Press [VIEW / D-PAD LEFT] for OKC Map -> Head south to 807 SE 83rd St (WD)!";
    if (targetType == "tame_dino")
        return "HOW TO: Press [LB/RB] for Taming Rope, hold [LT] to aim & [RT] to lasso!";
    if (targetType == "escape_police")
        return "HOW TO: Buy a firearm at City Armory [X], then break sightlines from OKC Police!";
    if (targetType == "ride_dino")
        return "HOW TO: Walk up to a grown dino & press [Y] to Ride ([LS] Sprint, [RS] Camera)!";
    if (targetType == "field_ability")
        return "HOW TO: Press [X] while riding a dino (or [LB+RB] together) to unleash its Field Ability!";
    if (targetType == "sky_patrol")
        return "HOW TO: Mount a Pteranodon [Y], hold [A] to climb into downtown thermals & fly to the marker!";
    if (targetType == "steal_car")
        return "HOW TO: Approach a car in Auto Alley & press [Y] to boost it!";
    if (targetType == "defeat_enemy")
        return "HOW TO: Use weapons [RT] or dino attacks to repel Syndicate threats in the park!";
    if (targetType == "arena_win")
        return "HOW TO: Ride your best dino into Paycom Center & fight with [RT] (stay mounted!)";
    return "";
}

void GameplayState::EnsureEggsOutsideColliders(const std::vector<AABB>& colliders)
{
    // v3.1.0 audit fix: keep EVERY egg off ALL 15 OKC roads (same centerlines as CityWorld,
    // width 26 m -> half-width 13 m) with >= 16 m clearance from each centerline, outside every
    // building collider (>= 4 m), and out of water. Pushing off one road can land on a crossing
    // road or inside a building, so iterate until stable.
    const float (&kRoads)[15] = physics::kOkcRoadCoords; // v4.3.0 fix: 1:1 road grid (single source of truth)
    constexpr float kEggRoadClear = 16.0f;
    constexpr float kEggBuildingClear = 4.0f;
    auto pushOffRoads = [&](XMFLOAT3& p) {
        for (float av : kRoads)
        {
            float dx = p.x - av;
            if (std::fabs(dx) < kEggRoadClear)
                p.x = av + ((dx >= 0.0f) ? kEggRoadClear + 0.5f : -(kEggRoadClear + 0.5f));
            float dz = p.z - av;
            if (std::fabs(dz) < kEggRoadClear)
                p.z = av + ((dz >= 0.0f) ? kEggRoadClear + 0.5f : -(kEggRoadClear + 0.5f));
        }
    };
    auto insideBuilding = [&](const XMFLOAT3& p) {
        for (const auto& b : colliders)
        {
            if (p.y >= b.maxPt.y - 0.65f) continue;
            float cx = std::clamp(p.x, b.minPt.x, b.maxPt.x);
            float cz = std::clamp(p.z, b.minPt.z, b.maxPt.z);
            float dx = p.x - cx, dz = p.z - cz;
            if (dx * dx + dz * dz < kEggBuildingClear * kEggBuildingClear - 0.01f) return true;
        }
        return false;
    };
    auto onRoad = [&](const XMFLOAT3& p) {
        for (float av : kRoads)
            if (std::fabs(p.x - av) < kEggRoadClear - 0.01f || std::fabs(p.z - av) < kEggRoadClear - 0.01f) return true;
        return false;
    };
    for (auto& e : eggs)
    {
        for (int pass = 0; pass < 8; ++pass)
        {
            pushOffRoads(e.pos);
            physics::ResolveCircleVsAABBs(e.pos, kEggBuildingClear, colliders);
            float wy = 0.0f;
            if (GetWaterSurfaceY(e.pos.x, e.pos.z, wy))
            {
                // Step sideways out of the canal / pond.
                e.pos.x += 12.0f;
            }
            if (!onRoad(e.pos) && !insideBuilding(e.pos)) break;
        }
        if (onRoad(e.pos) || insideBuilding(e.pos))
        {
            // Fallback: spiral search for a clean outdoor spot near the current position.
            const XMFLOAT3 origin = e.pos;
            bool found = false;
            for (int ring = 1; ring <= 40 && !found; ++ring)
            {
                for (int k = 0; k < 16 && !found; ++k)
                {
                    float a = static_cast<float>(k) * 0.3926991f;
                    XMFLOAT3 c = { origin.x + std::cos(a) * ring * 2.0f, origin.y, origin.z + std::sin(a) * ring * 2.0f };
                    float wy = 0.0f;
                    if (!onRoad(c) && !insideBuilding(c) && !GetWaterSurfaceY(c.x, c.z, wy)) { e.pos = c; found = true; }
                }
            }
        }
        e.pos.y = physics::GetTerrainHeight(e.pos.x, e.pos.z);
    }
}

void GameplayState::StartMissionCutscene(PlayerState& p, int chapterIdx, bool isOutro, AudioEngine& audio)
{
    if (chapterIdx < 0 || chapterIdx >= static_cast<int>(careerChapters.size())) return;
    p.inCutscene = true;
    p.cutsceneChapter = chapterIdx;
    p.cutsceneIsOutro = isOutro;
    p.cutsceneBeatIdx = 0;
    p.cutsceneTimer = 0.0f;
    p.cutsceneBeats.clear();
    p.menu = MenuMode::None;

    XMFLOAT3 focus = p.pos;
    if (!isOutro)
    {
        switch (chapterIdx)
        {
        case 0:
            p.cutsceneBeats.push_back({ "RAY DAWSON", "WD DISTRIBUTING - 807 SE 83RD ST", "A Helix-OKC cryo-truck just flipped outside the WD Distributing shop floor on SE 83rd St!", { 6.5f, 3.8f, 8.5f }, wdShopPos });
            p.cutsceneBeats.push_back({ "MAYA VANCE", "OKC CRISIS COORDINATOR", "Rescue that hatchling Raptor, bond with it in Dino Care (D-Pad Down), and lose the 2-star patrol back to your garage!", { -5.5f, 3.0f, 7.2f }, focus });
            break;
        case 1:
            p.cutsceneBeats.push_back({ "MAYA VANCE", "OKC CRISIS COORDINATOR", "Wild Triceratops and Spinosaurus are stampeding right along Bricktown Canal!", { 7.5f, 4.2f, 9.0f }, bricktownPos });
            p.cutsceneBeats.push_back({ "RAY DAWSON", "WD DISTRIBUTING - SE 83RD ST", "Tame a heavyweight mount and unleash its Field Ability (X mounted / LB+RB) to smash the Syndicate blockade!", { -6.0f, 3.4f, 8.0f }, focus });
            break;
        case 2:
            p.cutsceneBeats.push_back({ "MAYA VANCE", "OKC CRISIS COORDINATOR", "Syndicate raiders are hitting the herbivore sanctuary at Scissortail Park & Myriad Gardens!", { 7.2f, 4.5f, 9.5f }, scissortailPos });
            p.cutsceneBeats.push_back({ "RAY DAWSON", "WD DISTRIBUTING - SE 83RD ST", "Hold the park waves with your co-op squad, then ride a Pteranodon into the downtown thermals to down their cargo drone!", { -5.8f, 3.6f, 8.0f }, myriadPos });
            break;
        case 3:
            p.cutsceneBeats.push_back({ "RAY DAWSON", "WD DISTRIBUTING - SE 83RD ST", "Viper Crane parked an armored Muscle Car carrying the DNA stabilizer on Broadway in Auto Alley.", { 6.5f, 3.5f, 8.2f }, autoAlleyPos });
            p.cutsceneBeats.push_back({ "MAYA VANCE", "OKC CRISIS COORDINATOR", "Boost the car, survive the 4-star rain-slicked pursuit through Midtown, and lose the police chopper downtown!", { -6.2f, 3.6f, 8.0f }, focus });
            break;
        default:
            p.cutsceneBeats.push_back({ "VICTOR 'VIPER' CRANE", "HELIX-OKC SYNDICATE", "Welcome to Devon Tower, rookie. My rooftop lab just awakened the Apex T-Rex of Oklahoma City!", { 9.0f, 6.0f, 11.5f }, devonTowerPos });
            p.cutsceneBeats.push_back({ "MAYA VANCE", "OKC CRISIS COORDINATOR", "Bring your ground & air dino squad! Shut down the Devon Plaza generators and defeat or tame the Apex Tyrant!", { -6.5f, 4.0f, 8.5f }, focus });
            break;
        }
    }
    else
    {
        switch (chapterIdx)
        {
        case 0:
            p.cutsceneBeats.push_back({ "RAY DAWSON", "WD DISTRIBUTING - SE 83RD ST", "Clean escape! Your Raptor is safe in the garage. Maya just spotted a stampede down at Bricktown Canal!", { 5.8f, 3.1f, 7.6f }, focus });
            break;
        case 1:
            p.cutsceneBeats.push_back({ "MAYA VANCE", "OKC CRISIS COORDINATOR", "Blockade smashed! Bricktown is clear — head west to Scissortail Park before Syndicate raiders overrun the herd!", { 6.5f, 3.4f, 8.0f }, bricktownPos });
            break;
        case 2:
            p.cutsceneBeats.push_back({ "MAYA VANCE", "OKC CRISIS COORDINATOR", "Cargo drone is down and Scissortail Park is safe! Ray tracked Crane's armored Muscle Car to Auto Alley.", { 6.5f, 3.6f, 8.2f }, scissortailPos });
            break;
        case 3:
            p.cutsceneBeats.push_back({ "RAY DAWSON", "WD DISTRIBUTING - SE 83RD ST", "We've got the DNA stabilizer and shook the chopper! One last push: Devon Tower!", { 6.5f, 3.4f, 8.0f }, devonTowerPos });
            break;
        default:
            p.cutsceneBeats.push_back({ "MAYA VANCE", "OKC CRISIS COORDINATOR", "Helix-OKC is shut down and the Apex T-Rex bows to your squad! Oklahoma City is yours — Free-Roam Endgame unlocked!", { 8.5f, 4.8f, 10.5f }, devonTowerPos });
            break;
        }
    }
    audio.Play(SfxId::UiClick, 0.7f, 1.0f);
}

int GameplayState::ScaleDinoGrowthXp(int xpGain) const
{
    // Dinosaur growth is XP-driven; cfg.agingRate (game_config.json, Wi-Fi tunable) scales every dino XP gain.
    if (xpGain <= 0) return xpGain;
    return std::max(1, static_cast<int>(std::lround(static_cast<float>(xpGain) * cfg.agingRate * cfg.xpMultiplier)));
}

void GameplayState::AwardDinoXp(PlayerState& p, OwnedDino& d, int xpGain, AudioEngine& audio)
{
    d.xp += ScaleDinoGrowthXp(xpGain);
    int maxStage = static_cast<int>(stages.size()) - 1;
    while (d.stage < maxStage && d.xp >= stages[d.stage + 1].xpRequired)
    {
        d.stage += 1;
        d.maxHp = GetDinoEffectiveMaxHp(d);
        d.hp = d.maxHp;
        p.toastText = species[d.speciesIdx].name + " evolved to " + stages[d.stage].name + "!";
        p.toastTimer = 4.5f;
        audio.Play(SfxId::DinoRoar, 0.75f, species[d.speciesIdx].roarPitch);
    }
}

void GameplayState::AdvanceQuest(PlayerState& p, const std::string& targetType, int delta, AudioEngine& audio)
{
    for (size_t i = 0; i < quests.size() && i < questProgress.size(); ++i)
    {
        if (questProgress[i].completed) continue;
        bool match = (quests[i].targetType == targetType) ||
                     (quests[i].targetType == "gather" && targetType == "harvest");
        if (match)
        {
            questProgress[i].count += delta;
            if (questProgress[i].count >= quests[i].targetCount)
            {
                questProgress[i].completed = true;
                p.coins += quests[i].rewardCoins;
                AwardXp(p, quests[i].rewardXp, audio);
                p.toastText = "QUEST COMPLETE: " + quests[i].title + " (+" + std::to_string(quests[i].rewardCoins) + "C)";
                p.toastTimer = 4.5f;
                audio.Play(SfxId::CoinReward, 0.8f, 1.0f);
            }
        }
        break; // Strictly sequential: must complete quests in order!
    }
}

void GameplayState::SpawnBloodBurst(const XMFLOAT3& pos, int count)
{
    if (!userGoreEffects) return;
    static uint32_t bRng = 0x9E3779B9u;
    auto rf = [&]() { bRng = bRng * 1664525u + 1013904223u; return static_cast<float>((bRng >> 8) & 0xFFFFu) / 65535.0f; };
    for (int i = 0; i < count; ++i)
    {
        if (bloodParticles.size() >= 140) bloodParticles.erase(bloodParticles.begin());
        BloodParticle bp;
        bp.pos = { pos.x + (rf() - 0.5f) * 0.5f, pos.y + 0.9f + rf() * 0.8f, pos.z + (rf() - 0.5f) * 0.5f };
        bp.vel = { (rf() - 0.5f) * 6.5f, 2.2f + rf() * 4.5f, (rf() - 0.5f) * 6.5f };
        bp.size = 0.11f + rf() * 0.14f;
        bp.life = 0.65f + rf() * 0.55f;
        bloodParticles.push_back(bp);
    }
    if (bloodDecals.size() >= 40) bloodDecals.erase(bloodDecals.begin());
    BloodDecal bd;
    bd.pos = { pos.x + (rf() - 0.5f) * 0.4f, 0.03f, pos.z + (rf() - 0.5f) * 0.4f };
    bd.radius = 0.55f + rf() * 0.65f;
    bd.life = 20.0f;
    bloodDecals.push_back(bd);
}

void GameplayState::TriggerPlayerDown(PlayerState& p, const std::string& banner, bool bustedFine, AudioEngine& audio)
{
    if (p.respawnTimer > 0.0f) return;
    // v4.3.0: Clean GTA BUSTED / WASTED flow — eject from vehicle, clear stolen car & cops, smooth fade, clean OKCPD text!
    bool isArrest = bustedFine || (banner.find("BUSTED") != std::string::npos);
    p.respawnWasBusted = isArrest;
    if (isArrest)
    {
        int fine = std::min(p.coins, cfg.policeBustedFine);
        p.coins -= fine;
        p.respawnBanner = "BUSTED  -  FINED BY OKCPD: $" + std::to_string(fine);
        p.toastText = "FINED BY OKCPD: $" + std::to_string(fine);
        p.toastTimer = 4.0f;
        if (p.drivingVehicleIdx >= 0 && p.drivingVehicleIdx < static_cast<int>(vehicles.size()))
        {
            auto& dv = vehicles[p.drivingVehicleIdx];
            dv.driverPlayerIdx = -1;
            dv.velX = 0.0f; dv.velZ = 0.0f; dv.speed = 0.0f;
            dv.parked = true;
        }
        p.drivingVehicleIdx = -1;
        for (size_t pi2 = 0; pi2 < policeUnits.size(); )
        {
            if (policeUnits[pi2].targetPlayerIdx == p.playerIndex)
                policeUnits.erase(policeUnits.begin() + pi2);
            else ++pi2;
        }
    }
    else
    {
        p.respawnBanner = banner;
        if (p.drivingVehicleIdx >= 0 && p.drivingVehicleIdx < static_cast<int>(vehicles.size()))
            vehicles[p.drivingVehicleIdx].driverPlayerIdx = -1;
        p.drivingVehicleIdx = -1;
    }
    p.respawnWasArena = p.inArenaZone || p.arenaActive;
    p.respawnTimer = 2.6f;
    p.respawnFadeAlpha = 0.0f;
    p.bustProgress = 0.0f;
    p.hp = 0.0f;
    p.wantedStars = 0;
    p.wantedHeat = 0.0f;
    p.wantedDecayTimer = 0.0f;
    p.arenaActive = false;
    p.arenaNpcs.clear();
    p.ridingDinoIdx = -1;
    p.isFlying = false;
    p.hasParachute = false;
    p.parachuteOpen = false;
    p.menu = MenuMode::None;
    p.wastedFlag = true;
    audio.Play(SfxId::WastedSting, 0.96f, 1.0f);
}

void GameplayState::AddWantedHeat(PlayerState& p, float heat, AudioEngine& audio)
{
    if (p.inArenaZone || p.arenaActive || p.inInteriorSlot >= 0) return;
    if (p.wantedStars == 0)
    {
        // v4.3.0: Authentic GTA V witness-based wanted system with real line-of-sight check!
        float copSenseR = (heat >= 55.0f) ? 75.0f : 52.0f;
        float pedSenseR = (heat >= 55.0f) ? 40.0f : 28.0f;
        bool witnessed = (heat >= 75.0f);
        auto hasClearLOS = [&](const XMFLOAT3& from, const XMFLOAT3& to) -> bool {
            float dx = to.x - from.x, dz = to.z - from.z;
            float dist = std::sqrt(dx * dx + dz * dz);
            if (dist < 1.5f) return true;
            XMFLOAT3 eye = { from.x, from.y + 1.55f, from.z };
            XMFLOAT3 dir = { dx / dist, 0.0f, dz / dist };
            // Ray-vs-building AABB occlusion check against city buildings (no witness through walls!)
            for (const auto& b : destructibleBuildings)
            {
                if (b.collapsed) continue;
                float hw = b.width * 0.5f, hd = b.depth * 0.5f;
                float tmin = 0.0f, tmax = dist - 0.8f;
                auto slab = [&](float o, float d, float mn, float mx) -> bool {
                    if (std::fabs(d) < 1e-6f) return (o >= mn && o <= mx);
                    float inv = 1.0f / d;
                    float t1 = (mn - o) * inv, t2 = (mx - o) * inv;
                    if (t1 > t2) std::swap(t1, t2);
                    tmin = std::max(tmin, t1); tmax = std::min(tmax, t2);
                    return tmin <= tmax;
                };
                if (slab(eye.x, dir.x, b.center.x - hw, b.center.x + hw) &&
                    slab(eye.z, dir.z, b.center.z - hd, b.center.z + hd))
                    return false;
            }
            return true;
        };
        if (!witnessed)
        {
            for (const auto& pu : policeUnits)
                if (pu.hp > 0.0f && physics::Dist2D(pu.pos, p.pos) <= copSenseR && hasClearLOS(pu.pos, p.pos)) { witnessed = true; break; }
        }
        if (!witnessed)
        {
            for (const auto& ped : pedestrians)
                if (ped.state != PedState::KnockedOut && ped.insideTimer <= 0.0f && physics::Dist2D(ped.pos, p.pos) <= pedSenseR && hasClearLOS(ped.pos, p.pos)) { witnessed = true; break; }
        }
        if (!witnessed) return;
    }
    // v3.2.0 FIX: derive star heat caps directly from cfg.wantedStar1Heat..wantedStar5Heat
    // (previously hardcoded 38/88 < wantedStar1Heat=90, permanently blocking 1-star pursuits!).
    // v4.4.0: Gradual Wanted Star progression — stars climb slowly as player commits more crimes (never jump 0 -> 2+ stars in one act!)
    const float starCaps[6] = {
        0.0f,
        cfg.wantedStar1Heat + 20.0f,
        cfg.wantedStar2Heat + 20.0f,
        cfg.wantedStar3Heat + 25.0f,
        cfg.wantedStar4Heat + 30.0f,
        std::max(cfg.wantedStar5Heat + 40.0f, 640.0f)
    };
    int maxAllowedStars = std::min(5, p.wantedStars + 1);
    float gain = (p.wantedStars == 0)
        ? std::clamp(heat * 0.85f, 12.0f, cfg.wantedStar1Heat + 2.0f)
        : std::clamp(heat * 0.52f, 8.0f, 62.0f);
    p.wantedHeat = std::clamp(std::min(p.wantedHeat + gain, starCaps[maxAllowedStars]), 0.0f, 640.0f);
    p.wantedDecayTimer = 0.0f;
    if (p.wantedStars >= 1 && heat >= 35.0f) p.lethalAuthorized = true;
    int newStars = std::min(maxAllowedStars, ComputeStarsFromHeat(p.wantedHeat));
    if (newStars > p.wantedStars)
    {
        p.wantedStars = newStars;
        if (p.wantedStars >= 2) p.lethalAuthorized = true;
        p.toastText = (p.wantedStars == 1 && !p.lethalAuthorized)
            ? "WANTED 1 STAR! POLICE IN PURSUIT - STOP OR RUN!"
            : ("WANTED " + std::to_string(p.wantedStars) + " STARS! ARMED POLICE IN PURSUIT!");
        p.toastTimer = 3.5f;
        audio.Play(SfxId::PoliceSiren, 0.72f, 1.0f + p.wantedStars * 0.04f);
    }
}

void GameplayState::InitPedestrians()
{
    pedestrians.clear();
    // v3.2.0: Dense, bustling OKC pedestrian population across 16 key districts & intersections!
    static const XMFLOAT2 kDistricts[] = {
        {    0.0f, -140.0f }, // Downtown OKC Plaza (Main & Broadway)
        {  -45.0f, -165.0f }, // Sheridan Ave Downtown Sidewalks
        {   45.0f, -130.0f }, // Reno Ave & Broadway
        { -145.0f, -240.0f }, // BOK Park Plaza / Robinson Ave
        { -295.0f, -155.0f }, // Myriad Botanical Gardens
        {  -45.0f,   45.0f }, // Paycom Center Plaza
        {  -15.0f,   18.0f }, // Paycom South / Reno Intersection
        { -195.0f,  140.0f }, // Scissortail Park Promenade
        { -155.0f,  125.0f }, // Scissortail East Lawn & Sidewalk
        {  230.0f,  -60.0f }, // Bricktown Canal & Storefronts
        {  275.0f,  -95.0f }, // Bricktown Entertainment Plaza
        {   10.0f, -385.0f }, // Automobile Alley / N Broadway
        {  -95.0f, -340.0f }, // Midtown / Classen Sidewalks
        { -235.0f, -280.0f }, // Devon Tower / Arts District
        {  145.0f, -220.0f }, // Deep Deuce Sidewalks
        {   40.0f,  375.0f }, // 807 SE 83rd St (WD Distributing)
    };
    const int nPeds = std::clamp(std::max(cfg.pedestrianCount, 360), 96, 420);
    for (int i = 0; i < nPeds; ++i)
    {
        const XMFLOAT2& dc = kDistricts[i % 16];
        float ox = static_cast<float>((i * 37) % 52) - 26.0f;
        float oz = static_cast<float>((i * 53) % 52) - 26.0f;
        float half = 16.0f + (i % 4) * 6.0f;
        Pedestrian ped;
        ped.pos = { dc.x + ox, 0.0f, dc.y + oz };
        ped.speed = 1.65f + (i % 5) * 0.16f;
        ped.maxHp = 55.0f + (i % 4) * 8.0f;
        ped.hp = ped.maxHp;
        ped.tough = ((i % 3) == 0);
        ped.skinIdx = i % 6;
        ped.hairIdx = (i * 2) % 7;
        ped.jacketIdx = (i * 3) % 10;
        ped.pantsIdx = (i * 5) % 8;
        ped.waypoints = {
            { dc.x + ox - half, dc.y + oz - half },
            { dc.x + ox + half, dc.y + oz - half },
            { dc.x + ox + half, dc.y + oz + half },
            { dc.x + ox - half, dc.y + oz + half },
        };
        ped.nextWp = static_cast<size_t>(i % 4);
        pedestrians.push_back(std::move(ped));
    }

    // v3.0: Celebrities scattered through OKC (The Jackson 5, Tech N9ne, and 14 iconic stars!)
    struct CelebDef {
        const char* name;
        const char* line;
        float x, z, roamHalf;
        int hatStyle;
        XMFLOAT4 skin, hair, jacket, pants, shoes;
    };
    static const CelebDef kCelebs[] = {
        // The Jackson 5 — grouped together in Scissortail Park promenade in coordinated retro stage outfits!
        { "Michael Jackson (Jackson 5)", "Michael Jackson: 'Hee-hee! ABC, easy as 1-2-3 in OKC!'",
          -294.5f, 218.0f, 10.0f, 4, {0.56f,0.38f,0.26f,1}, {0.06f,0.05f,0.05f,1}, {0.82f,0.12f,0.16f,1}, {0.94f,0.94f,0.92f,1}, {0.10f,0.10f,0.12f,1} },
        { "Jackie Jackson (Jackson 5)",  "Jackie Jackson: 'The Jackson 5 are tearing up Scissortail Park!'",
          -296.0f, 221.0f, 10.0f, 4, {0.48f,0.31f,0.21f,1}, {0.06f,0.05f,0.05f,1}, {0.48f,0.16f,0.74f,1}, {0.94f,0.94f,0.92f,1}, {0.10f,0.10f,0.12f,1} },
        { "Tito Jackson (Jackson 5)",    "Tito Jackson: 'Keep that funky guitar groove rolling, OKC!'",
          -295.0f, 221.0f, 10.0f, 4, {0.45f,0.29f,0.19f,1}, {0.06f,0.05f,0.05f,1}, {0.10f,0.62f,0.66f,1}, {0.94f,0.94f,0.92f,1}, {0.10f,0.10f,0.12f,1} },
        { "Jermaine Jackson (Jackson 5)","Jermaine Jackson: 'Nothing beats harmonies and dinosaurs!'",
          -294.5f, 225.0f, 10.0f, 4, {0.50f,0.33f,0.22f,1}, {0.06f,0.05f,0.05f,1}, {0.90f,0.44f,0.10f,1}, {0.94f,0.94f,0.92f,1}, {0.10f,0.10f,0.12f,1} },
        { "Marlon Jackson (Jackson 5)",  "Marlon Jackson: 'Dancing right past a T-Rex — only in Oklahoma City!'",
          -294.5f, 224.0f, 10.0f, 4, {0.52f,0.35f,0.23f,1}, {0.06f,0.05f,0.05f,1}, {0.14f,0.64f,0.32f,1}, {0.94f,0.94f,0.92f,1}, {0.10f,0.10f,0.12f,1} },
        // Tech N9ne — Paycom Center Plaza in signature red & black Strange Music outfit!
        { "Tech N9ne", "Tech N9ne: 'CHA! Strange Music in the 405! Watch out for them Raptors!'",
          -42.0f, 48.0f, 16.0f, 1, {0.52f,0.35f,0.24f,1}, {0.08f,0.07f,0.07f,1}, {0.82f,0.08f,0.10f,1}, {0.10f,0.10f,0.12f,1}, {0.75f,0.10f,0.12f,1} },
        // 14 Iconic Celebrities scattered across OKC districts
        { "Shai Gilgeous-Alexander", "SGA: 'Thunder Up! Smooth handles even with dinos on the court!'",
          -52.0f, 38.0f, 16.0f, 1, {0.48f,0.32f,0.21f,1}, {0.07f,0.06f,0.06f,1}, {0.08f,0.46f,0.82f,1}, {0.14f,0.16f,0.22f,1}, {0.92f,0.92f,0.94f,1} },
        { "Russell Westbrook", "Russell Westbrook: 'Why Not?! Triple-double energy all over OKC!'",
          -36.0f, 36.0f, 16.0f, 0, {0.46f,0.30f,0.20f,1}, {0.07f,0.06f,0.06f,1}, {0.92f,0.36f,0.10f,1}, {0.12f,0.22f,0.44f,1}, {0.92f,0.92f,0.94f,1} },
        { "Blake Shelton", "Blake Shelton: 'Welcome to Oklahoma, y'all! Grab a cold one in Bricktown!'",
          207.3f, -71.0f, 4.0f, 3, {0.90f,0.73f,0.60f,1}, {0.26f,0.20f,0.15f,1}, {0.28f,0.36f,0.22f,1}, {0.18f,0.28f,0.44f,1}, {0.32f,0.20f,0.12f,1} },
        { "Garth Brooks", "Garth Brooks: 'I got friends in low places... and a T-Rex on Main St!'",
          45.8f, -159.8f, 10.0f, 3, {0.91f,0.74f,0.61f,1}, {0.22f,0.16f,0.12f,1}, {0.14f,0.14f,0.16f,1}, {0.16f,0.24f,0.38f,1}, {0.24f,0.16f,0.10f,1} },
        { "Reba McEntire", "Reba McEntire: 'Fancy meeting you here in Myriad Gardens, sugar!'",
          -290.6f, -152.9f, 3.0f, 0, {0.94f,0.79f,0.68f,1}, {0.72f,0.22f,0.10f,1}, {0.58f,0.12f,0.22f,1}, {0.14f,0.14f,0.18f,1}, {0.28f,0.16f,0.12f,1} },
        { "Snoop Dogg", "Snoop Dogg: 'Fo shizzle! Cruisin' Bricktown Canal with a chill Brachiosaurus!'",
          245.0f, -66.0f, 4.0f, 2, {0.42f,0.27f,0.18f,1}, {0.06f,0.06f,0.06f,1}, {0.12f,0.36f,0.78f,1}, {0.12f,0.36f,0.78f,1}, {0.92f,0.82f,0.22f,1} },
        { "Eminem", "Eminem: 'Snap back to reality — oh, there goes a Velociraptor!'",
          26.2f, -381.0f, 12.0f, 1, {0.94f,0.80f,0.69f,1}, {0.18f,0.14f,0.10f,1}, {0.18f,0.19f,0.22f,1}, {0.16f,0.17f,0.20f,1}, {0.88f,0.88f,0.90f,1} },
        { "Post Malone", "Post Malone: 'Whoa, that dino is sick! Let's grab tacos in Bricktown!'",
          208.2f, -71.9f, 3.0f, 3, {0.92f,0.77f,0.65f,1}, {0.22f,0.16f,0.11f,1}, {0.78f,0.70f,0.56f,1}, {0.20f,0.28f,0.42f,1}, {0.36f,0.24f,0.14f,1} },
        { "Taylor Swift", "Taylor Swift: 'Are you ready for it? OKC's wildest Dino Era!'",
          -219.5f, 222.6f, 18.0f, 0, {0.95f,0.82f,0.72f,1}, {0.86f,0.74f,0.44f,1}, {0.16f,0.22f,0.52f,1}, {0.16f,0.22f,0.52f,1}, {0.85f,0.85f,0.88f,1} },
        { "Dwayne The Rock Johnson", "The Rock: 'Can you smell what OKC is cookin'?! Stay swole!'",
          -25.5f, -159.9f, 10.0f, 0, {0.74f,0.54f,0.40f,1}, {0.10f,0.09f,0.08f,1}, {0.12f,0.13f,0.15f,1}, {0.18f,0.22f,0.28f,1}, {0.14f,0.14f,0.16f,1} },
        { "Keanu Reeves", "Keanu Reeves: 'Whoa... you're breathtaking! And so is that Stegosaurus.'",
          -153.9f, -248.5f, 4.0f, 0, {0.90f,0.74f,0.62f,1}, {0.09f,0.08f,0.08f,1}, {0.10f,0.10f,0.12f,1}, {0.10f,0.10f,0.12f,1}, {0.08f,0.08f,0.10f,1} },
        { "Willie Nelson", "Willie Nelson: 'On the road again — right through Oklahoma City!'",
          -297.0f, -158.0f, 8.0f, 3, {0.88f,0.70f,0.57f,1}, {0.74f,0.72f,0.68f,1}, {0.24f,0.36f,0.54f,1}, {0.18f,0.26f,0.40f,1}, {0.32f,0.22f,0.14f,1} },
        { "Dolly Parton", "Dolly Parton: 'Working 9 to 5 and taming dinosaurs in Oklahoma!'",
          -110.2f, 108.1f, 12.0f, 0, {0.95f,0.82f,0.72f,1}, {0.92f,0.82f,0.52f,1}, {0.88f,0.34f,0.58f,1}, {0.92f,0.90f,0.92f,1}, {0.90f,0.88f,0.90f,1} },
        { "Travis Kelce", "Travis Kelce: 'Alright nah! Shoutout to WD Distributing in South OKC!'",
          64.6f, 380.5f, 10.0f, 1, {0.90f,0.73f,0.60f,1}, {0.24f,0.18f,0.12f,1}, {0.80f,0.12f,0.14f,1}, {0.16f,0.18f,0.24f,1}, {0.92f,0.82f,0.18f,1} },
    };
    for (size_t ci = 0; ci < std::size(kCelebs); ++ci)
    {
        const auto& cd = kCelebs[ci];
        Pedestrian ped;
        ped.pos = { cd.x, physics::GetTerrainHeight(cd.x, cd.z), cd.z };
        ped.speed = (ci < 5) ? 1.45f : 1.75f;
        ped.maxHp = 120.0f; ped.hp = 120.0f; ped.tough = true;
        ped.isCelebrity = true; ped.celebName = cd.name; ped.celebLine = cd.line;
        ped.celebHatStyle = cd.hatStyle; ped.celebCustomColors = true;
        ped.celebSkin = cd.skin; ped.celebHair = cd.hair; ped.celebJacket = cd.jacket;
        ped.celebPants = cd.pants; ped.celebShoes = cd.shoes;
        float h = cd.roamHalf;
        ped.waypoints = { {cd.x-h, cd.z-h}, {cd.x+h, cd.z-h}, {cd.x+h, cd.z+h}, {cd.x-h, cd.z+h} };
        ped.nextWp = ci % 4;
        pedestrians.push_back(std::move(ped));
    }
}

void GameplayState::SeparateDinosaurs(int activePlayers, const std::vector<AABB>& colliders)
{
    struct DinoRef { XMFLOAT3* pos; float radius; bool isAirborne; };
    std::vector<DinoRef> refs;
    refs.reserve(32);

    for (int pi = 0; pi < activePlayers; ++pi)
    {
        auto& p = players[pi];
        for (size_t di = 0; di < p.dinos.size(); ++di)
        {
            auto& d = p.dinos[di];
            if (d.isEgg || d.hp <= 0.0f) continue;
            bool air = (static_cast<int>(di) == p.ridingDinoIdx && p.isFlying && d.pos.y > 1.5f);
            refs.push_back({ &d.pos, GetDinoBodyRadius(d.speciesIdx, d.stage), air });
        }
    }
    for (auto& wd : wildDinos)
    {
        if (wd.tamed || wd.respawnTimer > 0.0f) continue;
        refs.push_back({ &wd.pos, GetDinoBodyRadius(wd.speciesIdx, 2), false });
    }

    for (int iter = 0; iter < 3; ++iter)
    {
        for (size_t i = 0; i < refs.size(); ++i)
        {
            if (refs[i].isAirborne) continue;
            for (size_t j = i + 1; j < refs.size(); ++j)
            {
                if (refs[j].isAirborne) continue;
                float dx = refs[j].pos->x - refs[i].pos->x;
                float dz = refs[j].pos->z - refs[i].pos->z;
                float minDist = refs[i].radius + refs[j].radius + 0.35f;
                float d2 = dx * dx + dz * dz;
                if (d2 < minDist * minDist)
                {
                    float dist = std::sqrt(std::max(d2, 1e-6f));
                    float nx = (dist > 0.001f) ? (dx / dist) : 1.0f;
                    float nz = (dist > 0.001f) ? (dz / dist) : 0.0f;
                    float push = (minDist - dist) * 0.52f;
                    refs[i].pos->x -= nx * push;
                    refs[i].pos->z -= nz * push;
                    refs[j].pos->x += nx * push;
                    refs[j].pos->z += nz * push;
                }
            }
        }
        for (auto& r : refs)
        {
            if (r.isAirborne) continue;
            physics::ResolveCircleVsAABBs(*r.pos, r.radius, colliders);
            r.pos->x = std::clamp(r.pos->x, -cfg.cityGridHalfExtent, cfg.cityGridHalfExtent);
            r.pos->z = std::clamp(r.pos->z, -cfg.cityGridHalfExtent, cfg.cityGridHalfExtent);
        }
    }

    for (int pi = 0; pi < activePlayers; ++pi)
    {
        auto& p = players[pi];
        if (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()) && !p.isFlying)
        {
            p.pos.x = p.dinos[p.ridingDinoIdx].pos.x;
            p.pos.z = p.dinos[p.ridingDinoIdx].pos.z;
        }
    }
}

void GameplayState::EnsureCareerStageSetup(PlayerState& p, AudioEngine& audio)
{
    const CareerStageDef* st = GetActiveCareerStage();
    if (!st) return;
    int key = careerChapter * 16 + careerStage;
    if (key == careerStageSetupKey) return;
    careerStageSetupKey = key;

    if (st->targetType == "escape_police")
    {
        int targetStars = (careerChapter == 0) ? 2 : 4;
        if (p.wantedStars < targetStars)
        {
            p.wantedStars = targetStars;
            p.wantedHeat = std::max(p.wantedHeat, targetStars * 50.0f);
            p.wantedDecayTimer = 0.0f;
            p.bustProgress = 0.0f;
            p.lethalAuthorized = (targetStars >= 2);
            audio.Play(SfxId::PoliceSiren, 0.85f, 1.05f);
        }
        int existing = 0;
        for (const auto& u : policeUnits)
            if (u.hp > 0.0f && u.targetPlayerIdx == p.playerIndex) ++existing;
        int wantSpawn = std::max(0, 2 - existing);
        for (int k = 0; k < wantSpawn; ++k)
        {
            PoliceUnit pu;
            pu.isCruiser = true;
            pu.targetPlayerIdx = p.playerIndex;
            float ang = p.yaw + (k == 0 ? 2.4f : -2.4f);
            float dist = 48.0f + k * 14.0f;
            pu.pos = { p.pos.x + std::sin(ang) * dist, 0.0f, p.pos.z + std::cos(ang) * dist };
            pu.yaw = std::atan2(p.pos.x - pu.pos.x, p.pos.z - pu.pos.z);
            pu.hp = 150.0f;
            pu.sirenPhase = k * 1.9f;
            pu.tactic = (k == 0) ? 0 : 3;
            policeUnits.push_back(pu);
        }
    }
    else if (st->targetType == "defeat_enemy")
    {
        int nearby = 0;
        for (const auto& u : policeUnits)
            if (u.hp > 0.0f && physics::Dist2D(u.pos, st->markerPos) < 120.0f) ++nearby;
        for (int k = nearby; k < 3; ++k)
        {
            PoliceUnit pu;
            pu.isCruiser = false;
            pu.targetPlayerIdx = p.playerIndex;
            float ang = k * 2.094f;
            pu.pos = { st->markerPos.x + std::cos(ang) * 14.0f, 0.0f, st->markerPos.z + std::sin(ang) * 14.0f };
            pu.yaw = std::atan2(p.pos.x - pu.pos.x, p.pos.z - pu.pos.z);
            pu.hp = 80.0f;
            pu.sirenPhase = k * 1.3f;
            policeUnits.push_back(pu);
        }
    }
    else if (st->targetType == "arena_win" && careerChapter == 4)
    {
        bool hasBoss = false;
        for (auto& wd : wildDinos)
        {
            if (wd.isDevonApexBoss && !wd.tamed && wd.respawnTimer <= 0.0f)
            {
                hasBoss = true;
                break;
            }
        }
        if (!hasBoss)
        {
            WildDino boss;
            boss.biome = DinoBiome::DowntownDevonAir;
            boss.speciesIdx = (species.size() > 1) ? 1 : 0; // Tyrannosaurus Rex
            boss.pos = { st->markerPos.x, 0.0f, st->markerPos.z };
            boss.home = { st->markerPos.x, st->markerPos.z };
            boss.orbitRadius = 26.0f;
            boss.hp = 420.0f;
            boss.aggro = true;
            boss.targetPlayerIdx = p.playerIndex;
            boss.isDevonApexBoss = true;
            wildDinos.push_back(boss);
        }
        p.toastText = "APEX T-REX AT DEVON TOWER PLAZA! DEFEAT OR TAME IT!";
        p.toastTimer = 5.0f;
        audio.Play(SfxId::DinoRoar, 0.95f, 0.65f);
    }
}

void GameplayState::AdvanceCareer(PlayerState& p, const std::string& targetType, int delta, AudioEngine& audio)
{
    if (careerChapter < 0 || careerChapter >= static_cast<int>(careerChapters.size())) return;
    const auto& ch = careerChapters[careerChapter];
    const CareerStageDef* st = GetActiveCareerStage();
    const std::string& wantType = st ? st->targetType : ch.targetType;
    int wantCount = st ? st->targetCount : ch.targetCount;
    bool match = (wantType == targetType) ||
                 (wantType == "care_dino" && targetType == "care_or_ride");
    if (!match) return;

    careerActive = true;
    careerProgress += delta;
    if (careerProgress >= wantCount)
    {
        careerProgress = 0;
        if (st && careerStage + 1 < static_cast<int>(ch.stages.size()))
        {
            careerStage += 1;
            const auto& nextSt = ch.stages[careerStage];
            p.toastText = nextSt.speaker + ": " + nextSt.dialogue;
            p.toastTimer = 5.2f;
            audio.Play(SfxId::UiClick, 0.85f, 1.25f);
            EnsureCareerStageSetup(p, audio);
            return;
        }
        int finishedCh = careerChapter;
        p.coins += ch.rewardCoins;
        AwardXp(p, ch.rewardXp, audio);
        p.toastText = "CHAPTER COMPLETE: " + ch.title + " (+" + std::to_string(ch.rewardCoins) + "C)";
        p.toastTimer = 5.5f;
        audio.Play(SfxId::CoinReward, 0.9f, 1.12f);
        careerChapter += 1;
        careerStage = 0;
        careerActive = false;
        careerProgress = 0;
        if (careerChapter >= static_cast<int>(careerChapters.size()))
        {
            endgameUnlocked = true;
            p.toastText = "OKC SAVED! FREE-ROAM ENDGAME UNLOCKED (+1500C)";
            p.toastTimer = 6.5f;
        }
        StartMissionCutscene(p, finishedCh, true, audio);
    }
}

void GameplayState::UpdateWorldGameplay(
    float dt,
    float totalTime,
    int activePlayers,
    const std::vector<AABB>& colliders,
    AudioEngine& audio)
{
    worldSimTime = totalTime;
    // v4.4.0 brief melee hit-stop: freeze the simulation for a few frames on a connecting punch
    if (hitStopTimer > 0.0f)
    {
        hitStopTimer = std::max(0.0f, hitStopTimer - dt);
        dt *= 0.08f;
    }
    // v3.4.0: 8m Spatial Hash Grid broadphase (<0.15ms rebuild per tick; eliminates O(N^2) tangling!)
    if (!bldGridBuilt || buildingMeshDirty)
        RebuildBuildingGrid(colliders);
    pedGrid.Clear();
    for (size_t pi = 0; pi < pedestrians.size(); ++pi)
    {
        if (pedestrians[pi].state == PedState::KnockedOut || pedestrians[pi].insideTimer > 0.0f) continue;
        pedGrid.InsertPoint(static_cast<int>(pi), pedestrians[pi].pos.x, pedestrians[pi].pos.z, 0.65f);
    }
    vehGrid.Clear();
    for (size_t vi = 0; vi < vehicles.size(); ++vi)
    {
        vehGrid.InsertPoint(static_cast<int>(vi), vehicles[vi].pos.x, vehicles[vi].pos.z, std::max(vehicles[vi].halfW, vehicles[vi].halfL) + 0.5f);
    }

    // v4.0.0: Destructible OKC fire hydrants with pressurized water geyser columns!
    UpdateDestructibleHydrants(dt, activePlayers, audio);

    // v3.4.0: Breakable median bushes — shatter into green leafy debris on vehicle impact with ZERO car snagging!
    for (auto& bush : breakableBushes)
    {
        if (bush.broken)
        {
            bush.respawnTimer -= dt;
            if (bush.respawnTimer <= 0.0f) bush.broken = false;
            continue;
        }
        static thread_local std::vector<int> nearVehs;
        vehGrid.QueryRadius(bush.pos.x, bush.pos.z, bush.radius + 2.6f, nearVehs);
        for (int vi : nearVehs)
        {
            if (vi < 0 || vi >= static_cast<int>(vehicles.size())) continue;
            auto& v = vehicles[static_cast<size_t>(vi)];
            float spd = std::sqrt(v.velX * v.velX + v.velZ * v.velZ);
            if (spd < 3.2f && std::fabs(v.speed) < 3.2f) continue;
            float dx = v.pos.x - bush.pos.x, dz = v.pos.z - bush.pos.z;
            float hitR = bush.radius + std::max(v.halfW, 1.0f);
            if (dx * dx + dz * dz < hitR * hitR)
            {
                bush.broken = true;
                bush.respawnTimer = 45.0f;
                // Keep 98.5% vehicle momentum — zero snagging or bounce!
                v.velX *= 0.985f; v.velZ *= 0.985f; v.speed *= 0.985f;
                for (int li = 0; li < 12; ++li)
                {
                    if (debris.size() >= 220) break;
                    float ang = static_cast<float>(li) * 0.5236f + totalTime * 3.1f;
                    DebrisChunk leaf;
                    leaf.pos = { bush.pos.x + std::cos(ang) * 0.45f, bush.pos.y + 0.55f + (li % 3) * 0.25f, bush.pos.z + std::sin(ang) * 0.45f };
                    leaf.vel = { v.velX * 0.45f + std::cos(ang) * (2.6f + (li % 4) * 0.7f), 2.8f + (li % 3) * 1.1f, v.velZ * 0.45f + std::sin(ang) * (2.6f + (li % 4) * 0.7f) };
                    leaf.rot = ang;
                    leaf.size = 0.24f + (li % 3) * 0.06f;
                    leaf.life = 2.2f + (li % 3) * 0.35f;
                    leaf.isBrick = false;
                    leaf.isGlass = false;
                    leaf.isLeaf = true;
                    leaf.hazardActive = false;
                    leaf.isBuildingCollapse = false;
                    leaf.mass = 0.12f;
                    debris.push_back(leaf);
                }
                audio.Play(SfxId::BushCrunch, 0.72f, 0.92f + (static_cast<int>(totalTime * 10.0f) % 5) * 0.04f);
                break;
            }
        }
    }

    // v4.3.0: True-to-life OKC Dynamic Proximity-Streaming Pool (pedestrians + multi-lane traffic)!
    if (activePlayers > 0)
    {
        static uint32_t sStreamIdx = 0;
        const auto& anchorP = players[sStreamIdx % static_cast<uint32_t>(activePlayers)];
        if (!anchorP.inInstancedArena && anchorP.inInteriorSlot < 0)
        {
            int recycledPeds = 0;
            for (size_t pi2 = 0; pi2 < pedestrians.size() && recycledPeds < 4; ++pi2)
            {
                size_t idx = (sStreamIdx * 7u + pi2) % pedestrians.size();
                auto& ped = pedestrians[idx];
                if (ped.state == PedState::Fight || ped.isCelebrity) continue;
                float minD = 1e9f;
                for (int ap = 0; ap < activePlayers; ++ap) minD = std::min(minD, physics::Dist2D(ped.pos, players[ap].pos));
                if (minD > 280.0f)
                {
                    float ang = static_cast<float>((idx * 53 + sStreamIdx * 17) % 360) * 0.017453f;
                    float rad = 65.0f + static_cast<float>((idx * 29) % 135);
                    float rx = std::clamp(anchorP.pos.x + std::cos(ang) * rad, WORLD_MIN_X + 40.0f, WORLD_MAX_X - 40.0f);
                    float rz = std::clamp(anchorP.pos.z + std::sin(ang) * rad, WORLD_MIN_Z + 40.0f, WORLD_MAX_Z - 40.0f);
                    float nearR = NearestOkcRoadCoord((idx & 1) ? rx : rz);
                    float side = ((idx & 2) ? 15.6f : -15.6f);
                    if (idx & 1) rx = nearR + side; else rz = nearR + side;
                    ped.pos = { rx, physics::GetTerrainHeight(rx, rz), rz };
                    ped.state = PedState::Walk;
                    ped.waypoints = {
                        { rx, rz }, { rx + ((idx & 1) ? 0.0f : 60.0f), rz + ((idx & 1) ? 60.0f : 0.0f) },
                        { rx, rz }, { rx - ((idx & 1) ? 0.0f : 60.0f), rz - ((idx & 1) ? 60.0f : 0.0f) }
                    };
                    ped.nextWp = 1;
                    ++recycledPeds;
                }
            }
            int recycledCars = 0;
            for (size_t vi2 = 0; vi2 < vehicles.size() && recycledCars < 2; ++vi2)
            {
                size_t idx = (sStreamIdx * 5u + vi2) % vehicles.size();
                auto& vv = vehicles[idx];
                if (vv.driverPlayerIdx >= 0 || vv.parked || vv.wrecked) continue;
                float minD = 1e9f;
                for (int ap = 0; ap < activePlayers; ++ap) minD = std::min(minD, physics::Dist2D(vv.pos, players[ap].pos));
                if (minD > 320.0f)
                {
                    bool alongZ = ((idx & 1) != 0);
                    float roadC = NearestOkcRoadCoord(alongZ ? anchorP.pos.x : anchorP.pos.z);
                    float dirSign = ((idx & 2) ? 1.0f : -1.0f);
                    float laneOff = dirSign * 4.5f;
                    float alongOff = (110.0f + static_cast<float>((idx * 37) % 130)) * ((idx & 4) ? 1.0f : -1.0f);
                    float vx = alongZ ? (roadC + laneOff) : std::clamp(anchorP.pos.x + alongOff, WORLD_MIN_X + 50.0f, WORLD_MAX_X - 50.0f);
                    float vz = alongZ ? std::clamp(anchorP.pos.z + alongOff, WORLD_MIN_Z + 50.0f, WORLD_MAX_Z - 50.0f) : (roadC + laneOff);
                    vv.pos = { vx, physics::GetSurfaceHeight(vx, vz, 0.0f), vz };
                    vv.yaw = alongZ ? (dirSign > 0.0f ? 0.0f : 3.14159f) : (dirSign > 0.0f ? 1.5708f : -1.5708f);
                    vv.velX = std::sin(vv.yaw) * 10.0f;
                    vv.velZ = std::cos(vv.yaw) * 10.0f;
                    vv.speed = 10.0f;
                    // v4.4.0: Rebuild clean 4-corner on-road loop strictly along physics::kOkcRoadCoords so recycled cars NEVER cut across grass!
                    int rIdx = 7;
                    for (int ri = 0; ri < 15; ++ri)
                        if (std::fabs(physics::kOkcRoadCoords[ri] - roadC) < 1.0f) { rIdx = ri; break; }
                    int rIdx2 = (rIdx + 2 < 15) ? (rIdx + 2) : (rIdx - 2);
                    float roadC2 = physics::kOkcRoadCoords[std::clamp(rIdx2, 0, 14)];
                    float spanMin = physics::kOkcRoadCoords[2];
                    float spanMax = physics::kOkcRoadCoords[12];
                    if (alongZ)
                    {
                        float zA = (dirSign > 0.0f) ? spanMax : spanMin;
                        float zB = (dirSign > 0.0f) ? spanMin : spanMax;
                        vv.waypoints = { { roadC + laneOff, zA }, { roadC2 + laneOff, zA }, { roadC2 - laneOff, zB }, { roadC - laneOff, zB } };
                    }
                    else
                    {
                        float xA = (dirSign > 0.0f) ? spanMax : spanMin;
                        float xB = (dirSign > 0.0f) ? spanMin : spanMax;
                        vv.waypoints = { { xA, roadC + laneOff }, { xA, roadC2 + laneOff }, { xB, roadC2 - laneOff }, { xB, roadC - laneOff } };
                    }
                    vv.nextWp = 0;
                    ++recycledCars;
                }
            }
        }
        ++sStreamIdx;
    }

    // 1. Wild Dinosaurs: Predators detect/roar/chase/attack nearby players; Herbivores roam peacefully.
    // ALL wild dinosaurs enforce solid Multi-Sphere Chain vs building & vehicle OBB collision!
    for (auto& wd : wildDinos)
    {
        if (wd.tamed) continue;
        if (wd.respawnTimer > 0.0f)
        {
            wd.respawnTimer -= dt;
            if (wd.respawnTimer <= 0.0f)
            {
                int sp = std::clamp(wd.speciesIdx, 0, static_cast<int>(species.size()) - 1);
                wd.hp = species[sp].baseHp;
                wd.pos = { wd.home.x + wd.orbitRadius, 0.0f, wd.home.y };
                wd.aggro = false;
            }
            continue;
        }
        if (wd.roarCooldown > 0.0f) wd.roarCooldown -= dt;
        if (wd.attackCooldown > 0.0f) wd.attackCooldown -= dt;

        int spIdx = std::clamp(wd.speciesIdx, 0, static_cast<int>(species.size()) - 1);
        const auto& sp = species[spIdx];
        float bodyRad = GetDinoBodyRadius(spIdx, 2);

        // Predator detection & chase AI
        int nearestP = -1;
        float nearestDist = 1e9f;
        if (sp.isPredator)
        {
            for (int pi = 0; pi < activePlayers; ++pi)
            {
                if (players[pi].inCutscene || players[pi].inInstancedArena || players[pi].respawnTimer > 0.0f) continue;
                float d = physics::Dist2D(wd.pos, players[pi].pos);
                if (d < nearestDist) { nearestDist = d; nearestP = pi; }
            }
            if (!wd.aggro && nearestP >= 0 && nearestDist < cfg.predatorAggroRange)
            {
                wd.aggro = true;
                wd.targetPlayerIdx = nearestP;
                if (wd.roarCooldown <= 0.0f)
                {
                    wd.roarCooldown = 8.0f;
                    audio.Play(SfxId::DinoRoar, 0.9f, sp.roarPitch);
                    players[nearestP].toastText = "WATCH OUT! Wild " + sp.name + " is chasing you!";
                    players[nearestP].toastTimer = 3.5f;
                }
            }
            else if (wd.aggro && (nearestP < 0 || nearestDist > 58.0f))
            {
                wd.aggro = false;
                wd.targetPlayerIdx = -1;
            }
        }

        XMFLOAT3 prevPos = wd.pos;
        if (wd.aggro && nearestP >= 0)
        {
            PlayerState& targetP = players[nearestP];
            float dx = targetP.pos.x - wd.pos.x;
            float dz = targetP.pos.z - wd.pos.z;
            float dist = std::sqrt(dx * dx + dz * dz);
            if (dist > 3.2f)
            {
                float chaseSpeed = std::clamp(sp.baseSpeed * 0.62f, 7.5f, cfg.predatorChaseSpeed);
                wd.pos.x += (dx / dist) * chaseSpeed * dt;
                wd.pos.z += (dz / dist) * chaseSpeed * dt;
                SmoothDinoYaw(wd.yaw, std::atan2(dx, dz), 6.5f, dt);
            }
            else if (wd.attackCooldown <= 0.0f)
            {
                // v4.5.0: Telegraphed 0.75s roar + jaw-lunge windup before bite lands (NEVER silent instant death!)
                if (wd.biteWindupTimer <= 0.0f)
                {
                    wd.biteWindupTimer = 0.75f;
                    wd.combatMove = 0;
                    wd.combatMoveTimer = 0.75f;
                    audio.Play(SfxId::DinoRoar, 0.82f, sp.roarPitch * 1.05f);
                }
                else
                {
                    wd.biteWindupTimer -= dt;
                    if (wd.biteWindupTimer <= 0.0f && dist <= 3.6f)
                    {
                        wd.attackCooldown = 2.15f;
                        float biteDmg = 16.0f;
                        if (targetP.ridingDinoIdx >= 0 && targetP.ridingDinoIdx < static_cast<int>(targetP.dinos.size()))
                        {
                            auto& rd = targetP.dinos[targetP.ridingDinoIdx];
                            rd.hp = std::max(5.0f, rd.hp - biteDmg);
                        }
                        else
                        {
                            targetP.hp -= biteDmg;
                            targetP.damageFlashTimer = 0.55f;
                            SpawnBloodBurst(targetP.pos, 8);
                            if (targetP.hp <= 0.0f)
                                TriggerPlayerDown(targetP, "KNOCKED OUT BY PREDATOR! RESPAWNING...", false, audio);
                        }
                        targetP.cameraShakeTimer = std::max(targetP.cameraShakeTimer, 0.24f);
                        targetP.toastText = "Bitten by wild " + sp.name + "! Fight back (RT) or Sprint (LS)!";
                        targetP.toastTimer = 2.2f;
                        audio.Play(SfxId::BattleHit, 0.8f, 0.9f);
                    }
                }
            }
            float chasedDist = physics::Dist2D(prevPos, wd.pos);
            if (chasedDist > 0.001f)
                wd.animTime += chasedDist / GetDinoStrideLength(wd.speciesIdx, 2);
        }
        else
        {
            float roamSpeed = std::clamp(sp.baseSpeed * 0.24f, 2.5f, 5.0f);
            float ang = totalTime * (roamSpeed / std::max(wd.orbitRadius, 4.0f)) + wd.phase;
            float targetX = wd.home.x + std::cos(ang) * wd.orbitRadius;
            float targetZ = wd.home.y + std::sin(ang) * wd.orbitRadius;
            float dx = targetX - wd.pos.x;
            float dz = targetZ - wd.pos.z;
            float d = std::sqrt(dx * dx + dz * dz);
            wd.moveSpeed = 0.0f;
            if (d > 0.05f)
            {
                float step = std::min(d, roamSpeed * dt);
                wd.pos.x += (dx / d) * step;
                wd.pos.z += (dz / d) * step;
                SmoothDinoYaw(wd.yaw, std::atan2(dx, dz), 6.5f, dt);
                wd.moveSpeed = roamSpeed;
                wd.animTime += step / GetDinoStrideLength(wd.speciesIdx, 2);
            }
        }

        // v4.4.0: Active pairwise anti-clustering separation so wild dinosaurs NEVER stand together in clumps!
        {
            const bool isCarn = IsSpeciesCarnivore(wd.speciesIdx);
            const float minSep = isCarn ? 48.0f : 38.0f; // v4.5.0: break up motionless dino clusters across OKC
            for (const auto& owd : wildDinos)
            {
                if (&owd == &wd || owd.tamed || owd.respawnTimer > 0.0f || owd.hp <= 0.0f) continue;
                float sdx = wd.pos.x - owd.pos.x;
                float sdz = wd.pos.z - owd.pos.z;
                float sd = std::sqrt(sdx * sdx + sdz * sdz);
                if (sd > 0.05f && sd < minSep)
                {
                    float push = ((minSep - sd) / minSep) * 4.5f * dt;
                    wd.pos.x += (sdx / sd) * push;
                    wd.pos.z += (sdz / sd) * push;
                }
            }
        }
        // Solid circle-vs-AABB building collision for every wild dino!
        XMFLOAT3 beforeCol = wd.pos;
        physics::ResolveDinoChainVsAABBs(wd.pos, wd.yaw, std::clamp(sp.targetHeight / 3.0f, 0.7f, 2.4f), sp.canFly, wd.animTime, colliders, &bldGrid);
        {
            static thread_local std::vector<int> dinoVehs;
            vehGrid.QueryRadius(wd.pos.x, wd.pos.z, bodyRad + 4.5f, dinoVehs);
            for (int vi : dinoVehs)
            {
                if (vi < 0 || vi >= static_cast<int>(vehicles.size())) continue;
                auto& vv = vehicles[static_cast<size_t>(vi)];
                XMFLOAT2 dn = { 0.0f, 0.0f };
                float dpen = 0.0f;
                if (physics::ResolveDinoChainVsOBB(wd.pos, wd.yaw, std::clamp(sp.targetHeight / 3.0f, 0.7f, 2.4f), sp.canFly, wd.animTime, vv.pos, vv.yaw, vv.halfW, vv.halfL, &dn, &dpen))
                {
                    // v4.3.0: Solid bidirectional Vehicle-vs-Dino collision across ALL 15 species!
                    float dinoInvM = std::clamp(1.0f / std::max(sp.targetHeight * 1.4f, 1.5f), 0.10f, 0.65f);
                    float vehInvM  = 1.0f / std::max(vv.mass, 0.8f);
                    float vSpd = std::sqrt(vv.velX * vv.velX + vv.velZ * vv.velZ);
                    float wdVx = 0.0f, wdVz = 0.0f;
                    physics::SolveImpulseSeparation(wd.pos, wdVx, wdVz, dinoInvM, vv.pos, vv.velX, vv.velZ, vehInvM, dn, dpen, 0.25f);
                    vv.speed = vv.velX * std::sin(vv.yaw) + vv.velZ * std::cos(vv.yaw);
                    if (vSpd > 5.0f && vv.crashCooldown <= 0.0f)
                    {
                        vv.crashCooldown = 0.40f;
                        vv.velX *= 0.45f; vv.velZ *= 0.45f; vv.speed *= 0.45f;
                        wd.staggerTimer = std::max(wd.staggerTimer, 0.55f);
                        audio.Play(SfxId::CarCrash, std::clamp(0.45f + vSpd * 0.025f, 0.45f, 0.90f), 0.92f);
                        SpawnImpactSparks({ (wd.pos.x + vv.pos.x) * 0.5f, wd.pos.y + 0.9f, (wd.pos.z + vv.pos.z) * 0.5f }, { -dn.x, 0.5f, -dn.y }, 8, { 1.0f, 0.82f, 0.35f, 1.0f });
                    }
                }
            }
        }
        float pushX = wd.pos.x - beforeCol.x;
        float pushZ = wd.pos.z - beforeCol.z;
        float pushLen = std::sqrt(pushX * pushX + pushZ * pushZ);
        if (wd.aggro && pushLen > 0.08f && wd.roarCooldown < 6.5f)
        {
            XMFLOAT3 nrm = { pushX / pushLen, 0.0f, pushZ / pushLen };
            XMFLOAT3 hitPt = { wd.pos.x - nrm.x * bodyRad, 0.0f, wd.pos.z - nrm.z * bodyRad };
            TriggerBuildingImpact(hitPt, nrm, 0.85f, nullptr, audio);
            wd.roarCooldown = 7.0f; // throttle predator wall-smash debris
        }
        (void)prevPos;
    }

    // 2. Falling masonry/glass debris settles cleanly into wall-base rubble (no flying boxes)
    for (size_t i = 0; i < debris.size(); )
    {
        auto& ch = debris[i];
        ch.life -= dt;
        if (ch.life <= 0.0f) { debris.erase(debris.begin() + i); continue; }
        if (!ch.settled)
        {
            ch.vel.y -= 14.5f * dt; // punchy heavy concrete gravity
            ch.pos.x += ch.vel.x * dt;
            ch.pos.y += ch.vel.y * dt;
            ch.pos.z += ch.vel.z * dt;
            ch.rot += 2.2f * dt;
            // v4.3.0: STRICT falling-debris hazard guard — ONLY heavy collapsing building masonry (NEVER leaves/trees/scenery!) can hurt!
            if (ch.hazardActive && ch.isBuildingCollapse && !ch.isLeaf && ch.mass >= 1.5f && ch.vel.y < -3.5f)
            {
                float hitR = ch.size + 0.78f;
                float impactDmg = (11.0f + ch.mass * 22.0f) * std::clamp(-ch.vel.y * 0.13f, 0.5f, 2.2f);
                for (int pi = 0; pi < MAX_LOCAL_PLAYERS; ++pi)
                {
                    auto& pl = players[pi];
                    if (pl.respawnTimer > 0.0f || pl.drivingVehicleIdx >= 0) continue;
                    if (physics::Dist2D(pl.pos, ch.pos) < hitR && ch.pos.y >= pl.pos.y && ch.pos.y <= pl.pos.y + 2.2f)
                    {
                        pl.hp = std::max(0.0f, pl.hp - impactDmg);
                        pl.timeSinceLastDamage = 0.0f;
                        pl.damageFlashTimer = 0.45f;
                        pl.cameraShakeTimer = std::max(pl.cameraShakeTimer, 0.35f);
                        audio.Play(SfxId::BattleHit, 0.85f, 0.72f);
                        ch.hazardActive = false;
                        if (pl.hp <= 0.0f)
                            TriggerPlayerDown(pl, "CRUSHED BY FALLING DEBRIS!", false, audio);
                        else { pl.toastText = "HIT BY FALLING DEBRIS! -" + std::to_string(static_cast<int>(impactDmg)) + " HP"; pl.toastTimer = 1.8f; }
                        break;
                    }
                }
                if (ch.hazardActive)
                {
                    for (auto& v : vehicles)
                    {
                        if (v.wrecked) continue;
                        if (physics::Dist2D(v.pos, ch.pos) < hitR + 1.6f && ch.pos.y <= v.pos.y + 2.2f)
                        {
                            v.hp = std::max(0.0f, v.hp - impactDmg * 0.85f);
                            ch.hazardActive = false;
                            audio.Play(SfxId::MineralStrike, 0.7f, 0.8f);
                            break;
                        }
                    }
                }
                if (ch.hazardActive)
                {
                    for (auto& ped : pedestrians)
                    {
                        if (ped.state == PedState::KnockedOut) continue;
                        if (physics::Dist2D(ped.pos, ch.pos) < hitR && ch.pos.y <= ped.pos.y + 2.0f)
                        {
                            ped.hp = std::max(0.0f, ped.hp - impactDmg);
                            if (ped.hp <= 0.0f) ped.state = PedState::KnockedOut;
                            ch.hazardActive = false;
                            break;
                        }
                    }
                }
                if (ch.hazardActive)
                {
                    for (auto& wd : wildDinos)
                    {
                        if (wd.tamed || wd.hp <= 0.0f) continue;
                        if (physics::Dist2D(wd.pos, ch.pos) < hitR + 1.45f && ch.pos.y >= wd.pos.y && ch.pos.y <= wd.pos.y + 3.6f)
                        {
                            wd.hp = std::max(0.0f, wd.hp - impactDmg * 1.15f);
                            wd.staggerTimer = std::max(wd.staggerTimer, 0.55f);
                            float kdx = wd.pos.x - ch.pos.x, kdz = wd.pos.z - ch.pos.z;
                            float klen = std::max(0.1f, std::sqrt(kdx * kdx + kdz * kdz));
                            wd.pos.x += (kdx / klen) * 0.65f;
                            wd.pos.z += (kdz / klen) * 0.65f;
                            audio.Play(SfxId::BattleHit, 0.78f, 0.68f);
                            if (wd.hp <= 0.0f) { wd.respawnTimer = 45.0f; wd.aggro = false; }
                            ch.hazardActive = false;
                            break;
                        }
                    }
                }
                if (ch.hazardActive)
                {
                    for (int pi = 0; pi < MAX_LOCAL_PLAYERS && ch.hazardActive; ++pi)
                    {
                        auto& pl = players[pi];
                        for (size_t di = 0; di < pl.dinos.size(); ++di)
                        {
                            auto& od = pl.dinos[di];
                            if (od.isEgg || od.knockedOut || od.hp <= 0.0f) continue;
                            if (physics::Dist2D(od.pos, ch.pos) < hitR + 1.35f && ch.pos.y >= od.pos.y && ch.pos.y <= od.pos.y + 3.4f)
                            {
                                od.hp = std::max(0.0f, od.hp - impactDmg * 0.95f);
                                od.hitFlashTimer = 0.25f;
                                od.timeSinceLastDamage = 0.0f;
                                float kdx = od.pos.x - ch.pos.x, kdz = od.pos.z - ch.pos.z;
                                float klen = std::max(0.1f, std::sqrt(kdx * kdx + kdz * kdz));
                                od.pos.x += (kdx / klen) * 0.55f;
                                od.pos.z += (kdz / klen) * 0.55f;
                                audio.Play(SfxId::BattleHit, 0.78f, 0.70f);
                                if (od.hp <= 0.0f)
                                {
                                    od.knockedOut = true;
                                    if (pl.ridingDinoIdx == static_cast<int>(di)) { pl.ridingDinoIdx = -1; pl.isFlying = false; }
                                    pl.toastText = species[od.speciesIdx].name + " CRUSHED BY DEBRIS! Revive in Dino Care!";
                                    pl.toastTimer = 4.0f;
                                }
                                ch.hazardActive = false;
                                break;
                            }
                        }
                    }
                }
            }
            float restY = physics::GetSurfaceHeight(ch.pos.x, ch.pos.z, ch.pos.y) + ch.size * 0.38f;
            if (ch.pos.y <= restY)
            {
                ch.pos.y = restY;
                float eB = ch.isGlass ? 0.30f : 0.20f;
                if (ch.bounces < 2 && -ch.vel.y > 1.6f)
                {
                    // Bounce once or twice, then slide/roll to rest
                    ch.vel.y = -ch.vel.y * eB;
                    ch.vel.x *= 0.55f;
                    ch.vel.z *= 0.55f;
                    ch.bounces++;
                    if (!ch.isGlass && dustPlumes.size() < 200 && ch.mass > 1.0f)
                    {
                        DustPlume bp;
                        bp.pos = { ch.pos.x, restY + 0.2f, ch.pos.z };
                        bp.vel = { 0.0f, 0.6f, 0.0f };
                        bp.size = 0.5f + ch.size; bp.maxLife = 2.5f; bp.life = bp.maxLife;
                        dustPlumes.push_back(bp);
                    }
                }
                else
                {
                    ch.vel = { 0.0f, 0.0f, 0.0f };
                    ch.settled = true;
                }
            }
        }
        ++i;
    }

    // 3. Construction Repair Crews: arrive ~15s after impact, set up cones/barriers, walk up & repair building!
    for (size_t i = 0; i < damageSites.size(); )
    {
        auto& ds = damageSites[i];
        ds.age += dt;
        if (!ds.crewDispatched && ds.age >= cfg.crewArrivalSeconds)
        {
            ds.crewDispatched = true;
            float tx = -ds.normal.z;
            float tz = ds.normal.x;
            for (int wi = 0; wi < 3; ++wi)
            {
                float lat = (wi - 1) * 1.4f;
                ds.workers[wi].targetPos = { ds.pos.x + ds.normal.x * 2.1f + tx * lat, 0.0f, ds.pos.z + ds.normal.z * 2.1f + tz * lat };
                ds.workers[wi].pos = { ds.pos.x + ds.normal.x * 11.5f + tx * (lat * 1.5f), 0.0f, ds.pos.z + ds.normal.z * 11.5f + tz * (lat * 1.5f) };
                ds.workers[wi].yaw = std::atan2(-ds.normal.x, -ds.normal.z);
                ds.workers[wi].animTime = wi * 0.7f;
            }
        }
        if (ds.crewDispatched)
        {
            bool allArrived = true;
            for (int wi = 0; wi < 3; ++wi)
            {
                auto& wk = ds.workers[wi];
                float dx = wk.targetPos.x - wk.pos.x;
                float dz = wk.targetPos.z - wk.pos.z;
                float dist = std::sqrt(dx * dx + dz * dz);
                if (dist > 0.25f)
                {
                    allArrived = false;
                    float step = std::min(dist, 3.2f * dt);
                    wk.pos.x += (dx / dist) * step;
                    wk.pos.z += (dz / dist) * step;
                    wk.yaw = std::atan2(dx, dz);
                    wk.animTime += dt * 1.1f;
                }
                else
                {
                    // Face the damaged building wall and animate repairing!
                    wk.yaw = std::atan2(-ds.normal.x, -ds.normal.z);
                    wk.animTime += dt * 0.85f;
                }
            }
            if (allArrived)
            {
                ds.damage -= (1.0f / std::max(cfg.crewRepairSeconds, 5.0f)) * dt;
            }
        }
        if (ds.damage <= 0.0f)
        {
            damageSites.erase(damageSites.begin() + i);
            continue;
        }
        ++i;
    }

    // 3a. v2.5 CRITICAL FIX: Dismounted Flying Dinosaurs land smoothly on rooftops or ground & fold wings (NEVER freeze midair or drift away!)
    for (int pi = 0; pi < activePlayers; ++pi)
    {
        auto& pl = players[pi];
        for (size_t di = 0; di < pl.dinos.size(); ++di)
        {
            if (static_cast<int>(di) == pl.ridingDinoIdx) continue;
            auto& d = pl.dinos[di];
            if (d.isEgg || d.speciesIdx < 0 || d.speciesIdx >= static_cast<int>(species.size())) continue;
            bool isFlyer = species[d.speciesIdx].canFly;
            // v4.1.0: ALWAYS integrate downward gravity for ALL dismounted dinosaurs (ground AND flyers) so none ever float mid-air!
            float landY = physics::GetSurfaceHeight(d.pos.x, d.pos.z, d.pos.y);
            for (const auto& ab : colliders)
            {
                if (d.pos.x >= ab.minPt.x - 0.8f && d.pos.x <= ab.maxPt.x + 0.8f &&
                    d.pos.z >= ab.minPt.z - 0.8f && d.pos.z <= ab.maxPt.z + 0.8f &&
                    ab.maxPt.y <= d.pos.y + 1.5f)
                {
                    landY = std::max(landY, ab.maxPt.y);
                }
            }
            if (d.pos.y > landY + 0.08f)
            {
                float fallRate = isFlyer ? 6.5f : 16.5f; // Ground dinos fall smoothly under full gravity; flyers glide down
                d.pos.y = std::max(landY, d.pos.y - fallRate * dt);
            }
            else
            {
                d.pos.y = landY;
                if (isFlyer && physics::Dist2D(d.pos, pl.pos) < 24.0f) d.moveSpeed = 0.0f;
            }
        }
    }

    // 3b. v2.5 Ambient pedestrians enter & exit nearby OKC storefront/office doorways!
    if (!buildingDoors.empty())
    {
        for (size_t piIdx = 0; piIdx < pedestrians.size(); ++piIdx)
        {
            auto& ped = pedestrians[piIdx];
            if (ped.insideTimer > 0.0f)
            {
                ped.insideTimer -= dt;
                if (ped.insideTimer <= 0.0f)
                {
                    size_t di = (piIdx * 7 + static_cast<size_t>(totalTime * 3.0f)) % buildingDoors.size();
                    ped.pos = buildingDoors[di].exitPos;
                    ped.pos.y = physics::GetTerrainHeight(ped.pos.x, ped.pos.z);
                    ped.yaw = 0.0f;
                }
                continue;
            }
            if (ped.state != PedState::Walk) continue;
            for (size_t bi = 0; bi < buildingDoors.size(); bi += 3)
            {
                if (physics::Dist2D(ped.pos, buildingDoors[bi].doorPos) < 2.2f)
                {
                    ped.insideTimer = 9.0f + static_cast<float>(bi % 8);
                    ped.pos = { -9999.0f, -50.0f, -9999.0f };
                    break;
                }
            }
        }
    }

    // 3c. v2.5 Personal Owned Vehicle Home Respawn + Rolling Terrain/I-40 grounding!
    for (auto& v : vehicles)
    {
        // v3.0 spring-damper suspension + airborne ballistics (replaces hard ground snap)
        const VehTune& st = GetVehTune(v.kind, v.isPolice);
        float gY = physics::GetSurfaceHeight(v.pos.x, v.pos.z, v.pos.y);
        if (!v.rideInit)
        {
            v.rideInit = true;
            v.rideGroundY = gY;
            v.prevGroundY = gY;
            v.pos.y = gY;
        }
        float sdt = std::clamp(dt, 0.0f, 0.05f);
        float fxv = std::sin(v.yaw), fzv = std::cos(v.yaw);
        float rxv = std::cos(v.yaw), rzv = -std::sin(v.yaw);
        float wb = st.wheelbase * 0.5f;
        float hF = physics::GetSurfaceHeight(v.pos.x + fxv * wb, v.pos.z + fzv * wb, v.pos.y);
        float hR = physics::GetSurfaceHeight(v.pos.x - fxv * wb, v.pos.z - fzv * wb, v.pos.y);
        float tp = std::atan2(hR - hF, st.wheelbase); // nose up when rear is higher -> pitch sign handled below
        v.terrainPitch += (std::clamp(tp, -0.35f, 0.35f) - v.terrainPitch) * std::min(1.0f, 10.0f * sdt);

        if (!v.airborne)
        {
            // Ground drop rate under the car (crest of a ramp/hill unloads the suspension)
            float groundVel = (gY - v.prevGroundY) / std::max(sdt, 0.001f);
            float wn = 6.2831853f * st.suspHz;
            // Wheel hop input: sudden upward step (curb) compresses suspension
            float step = gY - v.rideGroundY;
            if (step > 0.02f) v.suspHeaveVel -= std::min(step, 0.35f) * wn * 0.9f;
            v.rideGroundY = gY;
            int sub = 3;
            float h = sdt / sub;
            for (int i = 0; i < sub; ++i)
            {
                float acc = -wn * wn * v.suspHeave - 2.0f * st.zeta * wn * v.suspHeaveVel;
                v.suspHeaveVel += acc * h;
                v.suspHeave += v.suspHeaveVel * h;
            }
            v.suspHeave = std::clamp(v.suspHeave, -0.16f, 0.12f);
            // Launch off a crest: ground falling away faster than gravity pulls the car down
            float spd = std::sqrt(v.velX * v.velX + v.velZ * v.velZ);
            if (groundVel < -1.8f && spd > 12.0f && step < -0.08f)
            {
                v.airborne = true;
                v.suspAirVel = std::clamp(-groundVel * 0.16f, 0.0f, 2.2f); // v4.4.0: weighty GTA-style crest settle
                v.pos.y = v.rideGroundY - step;
            }
            else
            {
                v.pos.y = gY;
            }
            // Curb / side-slope trip rollover for tall, low-SSF vehicles
            float latSpd = std::fabs(v.velX * rxv + v.velZ * rzv);
            float sideStepL = physics::GetSurfaceHeight(v.pos.x - rxv * 1.1f, v.pos.z - rzv * 1.1f, v.pos.y);
            float sideStepR = physics::GetSurfaceHeight(v.pos.x + rxv * 1.1f, v.pos.z + rzv * 1.1f, v.pos.y);
            float sideSlope = std::fabs(sideStepR - sideStepL);
            float latGnow = std::fabs(v.latAccel) / 9.81f;
            bool tripped = (sideSlope > 0.14f && latSpd > 3.0f) || (std::fabs(step) > 0.12f && latSpd > 4.0f);
            if (tripped && latGnow > 0.55f * 0.90f * st.ssf && st.ssf < 1.30f && !v.rolledOver && std::fabs(v.rollOver) < 0.05f)
            {
                v.rollOverVel = std::max(v.rollOverVel, 1.2f + latSpd * 0.15f);
                v.rollOverDir = (v.latAccel > 0.0f) ? -1.0f : 1.0f;
            }
        }
        else
        {
            v.suspAirVel -= 9.81f * sdt;
            v.pos.y += v.suspAirVel * sdt;
            if (v.pos.y <= gY)
            {
                v.pos.y = gY;
                // Landing compression
                v.suspHeaveVel = std::max(-3.5f, v.suspAirVel * 0.8f);
                v.suspHeave = -0.04f;
                v.suspAirVel = 0.0f;
                v.airborne = false;
                v.rideGroundY = gY;
            }
        }
        v.prevGroundY = gY;

        // v4.1.0: Strong roll damping + automatic self-righting past 35 deg (0.61 rad) so cars NEVER flip wildly or stay upside down!
        if (v.rollOverVel > 0.0f || std::fabs(v.rollOver) > 0.001f)
        {
            v.rollOverVel = std::clamp(v.rollOverVel, 0.0f, 1.6f);
            v.rollOver += v.rollOverDir * v.rollOverVel * sdt;
            v.rollOverVel = std::max(0.0f, v.rollOverVel - 4.8f * sdt);
            v.rollOver = std::clamp(v.rollOver, -0.61f, 0.61f); // Max 35 deg tilt
            v.rolledOver = false;
            if (std::fabs(v.rollOver) > 0.12f)
            {
                // v4.5.0: Prevent tilted/overturned cars from spinning like tops or sinking into asphalt!
                v.yawRate *= std::max(0.0f, 1.0f - 8.0f * sdt);
                v.angVelY *= std::max(0.0f, 1.0f - 8.0f * sdt);
                v.pos.y = std::max(v.pos.y, physics::GetSurfaceHeight(v.pos.x, v.pos.z, v.pos.y));
            }
            if (v.rollOverVel <= 0.05f || std::fabs(v.rollOver) >= 0.55f)
            {
                v.rollOver *= std::max(0.0f, 1.0f - 6.5f * sdt);
                if (std::fabs(v.rollOver) < 0.01f) { v.rollOver = 0.0f; v.rollOverVel = 0.0f; }
            }
        }

        // Steam -> smoke timers
        if (v.steamTimer > 0.0f) v.steamTimer = std::max(0.0f, v.steamTimer - dt);
        if (!v.isOwned || !v.wrecked || v.ownerPlayerIdx < 0 || v.ownerPlayerIdx >= activePlayers) continue;
        int ownedHouse = -1;
        for (size_t hi = 0; hi < houses.size(); ++hi)
            if (houses[hi].ownerPlayerIdx == v.ownerPlayerIdx) { ownedHouse = static_cast<int>(hi); break; }
        if (ownedHouse < 0) continue;
        if (v.ownedRespawnTimer <= 0.0f) v.ownedRespawnTimer = 6.0f;
        v.ownedRespawnTimer -= dt;
        if (v.ownedRespawnTimer <= 0.0f)
        {
            const auto& hh = houses[ownedHouse];
            v.wrecked = false; v.onFire = false; v.fireTimer = 0.0f;
            v.hp = v.maxHp; v.impactCount = 0; v.speed = 0.0f; v.velX = 0.0f; v.velZ = 0.0f;
            float rx = hh.pos.x + 6.5f, rz = hh.pos.z + 5.5f;
            v.pos = { rx, physics::GetTerrainHeight(rx, rz), rz };
            v.yaw = hh.yaw;
            players[v.ownerPlayerIdx].toastText = "Your Personal Vehicle (with all mods!) was delivered to " + hh.name + "!";
            players[v.ownerPlayerIdx].toastTimer = 4.2f;
            audio.Play(SfxId::CoinReward, 0.55f, 1.15f);
        }
    }

    // 4a. Ambient Patrolling OKC Police (3 cruisers + 3 beat officers peacefully patrolling at 0★!)
    {
        int patrolCount = 0;
        for (const auto& pu : policeUnits) if (pu.isPatrolling) ++patrolCount;
        if (patrolCount < 6 && static_cast<int>(policeUnits.size()) < cfg.policeMaxUnits * 2)
        {
            // v4.3.0 fix: patrol cruisers spawn on 1:1 road centerlines (physics::kOkcRoadCoords)
            static const XMFLOAT3 kPatrolSpawns[6] = {
                {    0.0f, 0.0f, -270.3f }, {  269.1f, 0.0f,    0.0f }, { -270.3f, 0.0f,  269.1f },
                { -136.2f, 0.0f, -406.5f }, {  134.1f, 0.0f,  269.1f }, {    0.0f, 0.0f, -810.8f }
            };
            PoliceUnit pu;
            pu.isPatrolling = true; pu.targetPlayerIdx = -1;
            pu.isCruiser = (patrolCount < 3);
            pu.pos = kPatrolSpawns[patrolCount % 6];
            pu.pos.y = physics::GetSurfaceHeight(pu.pos.x, pu.pos.z, pu.pos.y);
            pu.yaw = static_cast<float>(patrolCount) * 1.57f;
            pu.hp = pu.isCruiser ? 150.0f : 80.0f;
            policeUnits.push_back(pu);
        }
    }

    // 4b. GTA Wanted Stars & Police Chase AI
    for (int pi = 0; pi < activePlayers; ++pi)
    {
        PlayerState& p = players[pi];
        if (p.wantedStars <= 0) { p.pursuitResistTimer = 0.0f; p.lethalAuthorized = false; continue; }

        int existing = 0;
        bool anyClose = false;
        for (const auto& pu : policeUnits)
        {
            if (pu.targetPlayerIdx == pi)
            {
                ++existing;
                float pd = physics::Dist2D(pu.pos, p.pos);
                if (pd < (pu.isCruiser ? 68.0f : 52.0f))
                {
                    // Check building line-of-sight so ducking behind OKC blocks lets players break pursuit!
                    bool blocked = false;
                    const int steps = 6;
                    for (int s = 1; s < steps && !blocked; ++s)
                    {
                        float f = static_cast<float>(s) / static_cast<float>(steps);
                        float sx = pu.pos.x + (p.pos.x - pu.pos.x) * f;
                        float sz = pu.pos.z + (p.pos.z - pu.pos.z) * f;
                        for (const auto& ab : colliders)
                        {
                            if (ab.maxPt.y > 2.2f && sx > ab.minPt.x && sx < ab.maxPt.x && sz > ab.minPt.z && sz < ab.maxPt.z)
                            { blocked = true; break; }
                        }
                    }
                    if (!blocked || pd < 18.0f) anyClose = true;
                }
            }
        }

        // v4.4.0: Progressive Police Response per Star (1★=1 cruiser/2 units, 2★=2/4, 3★=3/6, 4★=4/8, 5★=5/10!)
        static const int kStarCaps[6] = { 0, 2, 4, 6, 8, 10 };
        static const int kCruiserCaps[6] = { 0, 1, 2, 3, 4, 5 };
        int desired = std::min(std::max(cfg.policeMaxUnits, 10), kStarCaps[std::clamp(p.wantedStars, 0, 5)]);
        int existingCruisers = 0;
        for (const auto& u : policeUnits) if (u.hp > 0.0f && u.targetPlayerIdx == pi && u.isCruiser) ++existingCruisers;
        (void)existingCruisers;
        if (policeWaveTimer > 0.0f) policeWaveTimer = std::max(0.0f, policeWaveTimer - dt);
        if (existing < desired && policeWaveTimer <= 0.0f && static_cast<int>(policeUnits.size()) < cfg.policeMaxUnits * 2)
        {
            policeWaveTimer = (existing == 0) ? 2.5f : (6.0f + static_cast<float>((existing * 17) % 30) * 0.1f);
            PoliceUnit pu;
            pu.targetPlayerIdx = pi;
            pu.isCruiser = (existingCruisers < kCruiserCaps[std::clamp(p.wantedStars, 0, 5)]);
            pu.aimTimer = 1.1f;
            pu.burstLeft = 2;
            // Exact 15 real OKC arterial road coordinates matching CityWorld & okc_layout.json
            static const float kRoadCoords[15] = { // v4.3.0 fix: 1:1 road grid == physics::kOkcRoadCoords
                physics::kOkcRoadCoords[0], physics::kOkcRoadCoords[1], physics::kOkcRoadCoords[2], physics::kOkcRoadCoords[3], physics::kOkcRoadCoords[4],
                physics::kOkcRoadCoords[5], physics::kOkcRoadCoords[6], physics::kOkcRoadCoords[7], physics::kOkcRoadCoords[8], physics::kOkcRoadCoords[9],
                physics::kOkcRoadCoords[10], physics::kOkcRoadCoords[11], physics::kOkcRoadCoords[12], physics::kOkcRoadCoords[13], physics::kOkcRoadCoords[14] };
            // v4.1.0: Grounded road-only police spawning: >=48m from ALL players, y=groundY, verified clear of buildings, vehicles & other police
            float sx = 0.0f, sz = 0.0f;
            float spawnRad = pu.isCruiser ? 2.4f : 0.85f;
            bool foundClear = false;
            for (int attempt = 0; attempt < 12 && !foundClear; ++attempt)
            {
                float ang = static_cast<float>(existing + attempt) * 0.5236f + totalTime * 0.25f;
                float dist = 75.0f + static_cast<float>(((existing + attempt) * 19) % 55); // 75..130m away on road
                float cx = std::clamp(p.pos.x + std::cos(ang) * dist, -1000.0f, 1000.0f);
                float cz = std::clamp(p.pos.z + std::sin(ang) * dist, -1000.0f, 1000.0f);
                if (((existing + attempt) & 1) == 0)
                {
                    float bestR = kRoadCoords[0];
                    for (float r : kRoadCoords) if (std::fabs(r - cx) < std::fabs(bestR - cx)) bestR = r;
                    cx = bestR + 4.0f; // Right-hand drivable road lane
                }
                else
                {
                    float bestR = kRoadCoords[0];
                    for (float r : kRoadCoords) if (std::fabs(r - cz) < std::fabs(bestR - cz)) bestR = r;
                    cz = bestR + 4.0f;
                }
                if (std::fabs(cz - physics::kOklahomaRiverZ) < 22.0f) continue; // Keep clear of Oklahoma River water
                if (std::fabs(cx - physics::kBricktownCanalX) < 10.0f && std::fabs(cz - physics::kBricktownCanalZ) < physics::kBricktownCanalHalfLen + 5.0f) continue; // Keep clear of Bricktown Canal water
                bool tooClose = false;
                for (int opi = 0; opi < activePlayers; ++opi)
                    if (physics::Dist2D({ cx, 0.0f, cz }, players[opi].pos) < 48.0f) { tooClose = true; break; }
                if (tooClose) continue;
                bool blocked = false;
                for (const auto& ab : colliders)
                {
                    if (ab.maxPt.y < 1.0f) continue;
                    if (cx + spawnRad > ab.minPt.x && cx - spawnRad < ab.maxPt.x &&
                        cz + spawnRad > ab.minPt.z && cz - spawnRad < ab.maxPt.z)
                    { blocked = true; break; }
                }
                if (!blocked)
                {
                    for (const auto& vv : vehicles)
                        if (!vv.wrecked && physics::Dist2D({ cx, 0.0f, cz }, vv.pos) < 6.0f) { blocked = true; break; }
                }
                if (!blocked)
                {
                    for (const auto& opu : policeUnits)
                        if (opu.hp > 0.0f && physics::Dist2D({ cx, 0.0f, cz }, opu.pos) < 6.0f) { blocked = true; break; }
                }
                if (!blocked) { sx = cx; sz = cz; foundClear = true; }
            }
            if (!foundClear) continue; // Never spawn on top of player if no clear road spot found!
            float spawnGroundY = physics::GetSurfaceHeight(sx, sz, 0.0f);
            pu.pos = { sx, spawnGroundY, sz };
            pu.yaw = std::atan2(p.pos.x - pu.pos.x, p.pos.z - pu.pos.z);
            physics::ResolveCircleVsAABBs(pu.pos, pu.isCruiser ? 1.95f : 0.65f, colliders);
            bool postTooClose = false;
            for (int opi = 0; opi < activePlayers; ++opi)
                if (physics::Dist2D(pu.pos, players[opi].pos) < 48.0f) { postTooClose = true; break; }
            if (postTooClose) continue; // Re-verified >=48m after AABB pushout!
            if (std::fabs(pu.pos.z - physics::kOklahomaRiverZ) < 22.0f) continue; // Re-verified clear of Oklahoma River after AABB pushout!
            if (std::fabs(pu.pos.x - physics::kBricktownCanalX) < 10.0f && std::fabs(pu.pos.z - physics::kBricktownCanalZ) < physics::kBricktownCanalHalfLen + 5.0f) continue; // Re-verified clear of Bricktown Canal after AABB pushout!
            pu.pos.y = physics::GetSurfaceHeight(pu.pos.x, pu.pos.z, pu.pos.y);
            pu.hp = pu.isCruiser ? 150.0f : 80.0f;
            pu.sirenPhase = existing * 1.7f;
            // v3.4.0: Assign 5-star tactical role (0=Pursue, 1=FlankLeft, 2=FlankRight, 3=InterceptCutoff, 4=PitManeuver, 5=Roadblock)
            if (pu.isCruiser)
            {
                if (p.wantedStars >= 3 && (existing % 4 == 3)) pu.tactic = 5;
                else if (existing % 4 == 1) pu.tactic = 3;
                else if (existing % 4 == 2) pu.tactic = (p.wantedStars >= 2) ? 4 : 1;
                else pu.tactic = (existing == 0) ? 0 : 2;
            }
            policeUnits.push_back(pu);
            ++existing;
        }

        // Lose the cops if player breaks distance for wantedDecaySeconds!
        if (!anyClose)
        {
            p.wantedDecayTimer += dt;
            p.bustProgress = std::max(0.0f, p.bustProgress - dt * 0.6f);
            if (p.wantedDecayTimer >= cfg.wantedDecaySeconds)
            {
                int bonus = p.wantedStars * 50;
                p.coins += bonus;
                p.wantedStars = 0;
                p.wantedHeat = 0.0f;
                p.wantedDecayTimer = 0.0f;
                p.bustProgress = 0.0f;
                AdvanceCareer(p, "escape_police", 1, audio);
                p.toastText = "CLEAN GETAWAY! +" + std::to_string(bonus) + " Coins Bonus!";
                p.toastTimer = 4.0f;
                audio.Play(SfxId::CoinReward, 0.75f, 1.15f);
                policeUnits.erase(std::remove_if(policeUnits.begin(), policeUnits.end(),
                    [pi](const PoliceUnit& u) { return u.targetPlayerIdx == pi; }), policeUnits.end());
            }
        }
        else
        {
            p.wantedDecayTimer = std::max(0.0f, p.wantedDecayTimer - dt * 2.0f);
            if (p.wantedStars == 1 && !p.lethalAuthorized)
            {
                p.pursuitResistTimer += dt;
                if (p.pursuitResistTimer >= 22.0f)
                {
                    p.lethalAuthorized = true;
                    p.wantedStars = 2;
                    p.wantedHeat = std::max(p.wantedHeat, 65.0f);
                    p.toastText = "EVADING ARREST! WANTED 2 STARS - LETHAL FORCE AUTHORIZED!";
                    p.toastTimer = 3.8f;
                    audio.Play(SfxId::PoliceSiren, 0.78f, 1.08f);
                }
            }
        }
    }

    for (int pi = 0; pi < activePlayers; ++pi)
    {
        if (players[pi].wantedStars == 0 && players[pi].wantedHeat > 0.0f)
            players[pi].wantedHeat = std::max(0.0f, players[pi].wantedHeat - cfg.wantedHeatDecayPerSec * dt);
    }

    // v3.2.0 audit fix: foot officers dispatched by cruisers are queued here and appended only
    // after the loop, so push_back can never reallocate policeUnits while `pu` references it.
    std::vector<PoliceUnit> pendingOfficers;
    for (size_t i = 0; i < policeUnits.size(); )
    {
        auto& pu = policeUnits[i];
        if (pu.hp <= 0.0f) { policeUnits.erase(policeUnits.begin() + i); continue; }
        if (pu.pitCooldown > 0.0f) pu.pitCooldown = std::max(0.0f, pu.pitCooldown - dt);
        pu.pos.y = physics::GetSurfaceHeight(pu.pos.x, pu.pos.z, pu.pos.y);
        if (pu.isPatrolling)
        {
            for (int pi = 0; pi < activePlayers; ++pi)
            {
                if (players[pi].wantedStars > 0 && physics::Dist2D(pu.pos, players[pi].pos) < 145.0f)
                { pu.isPatrolling = false; pu.targetPlayerIdx = pi; break; }
            }
            if (pu.isPatrolling)
            {
                float spd = pu.isCruiser ? 11.0f : 2.4f;
                pu.moveSpeed = spd; pu.animTime += dt * std::clamp(spd / 1.65f, 0.35f, 1.35f); // v4.5.0: real human walk cadence
                pu.pos.x += std::sin(pu.yaw) * spd * dt;
                pu.pos.z += std::cos(pu.yaw) * spd * dt;
                if (pu.pos.x < WORLD_MIN_X + 30.0f || pu.pos.x > WORLD_MAX_X - 30.0f || pu.pos.z < WORLD_MIN_Z + 30.0f || pu.pos.z > WORLD_MAX_Z - 30.0f)
                    pu.yaw += 1.5708f;
                physics::ResolveCircleVsAABBs(pu.pos, pu.isCruiser ? 1.85f : 0.65f, colliders);
                ++i; continue;
            }
        }
        if (pu.targetPlayerIdx < 0 || pu.targetPlayerIdx >= activePlayers || players[pu.targetPlayerIdx].wantedStars <= 0)
        {
            policeUnits.erase(policeUnits.begin() + i);
            continue;
        }
        PlayerState& tp = players[pu.targetPlayerIdx];
        pu.sirenPhase += dt * 9.5f;
        if (pu.attackCooldown > 0.0f) pu.attackCooldown -= dt;
        if (pu.muzzleFlashTimer > 0.0f) pu.muzzleFlashTimer -= dt;
        if (pu.hitFlashTimer > 0.0f) pu.hitFlashTimer -= dt;
        if (pu.hitReactTimer > 0.0f) pu.hitReactTimer = std::max(0.0f, pu.hitReactTimer - dt);
        if (pu.staggerTimer > 0.0f)
        {
            pu.staggerTimer = std::max(0.0f, pu.staggerTimer - dt);
            if (!pu.isCruiser)
            {
                pu.pos.x += pu.velX * dt;
                pu.pos.z += pu.velZ * dt;
                pu.velX *= std::exp(-6.5f * dt);
                pu.velZ *= std::exp(-6.5f * dt);
                pu.pos.y = physics::GetSurfaceHeight(pu.pos.x, pu.pos.z, pu.pos.y);
                physics::ResolveCircleVsAABBs(pu.pos, 0.55f, colliders);
            }
        }

        float dx = tp.pos.x - pu.pos.x;
        float dz = tp.pos.z - pu.pos.z;
        float dist = std::sqrt(dx * dx + dz * dz);

        // v3.4.0: Dynamic wail -> urgent yelp siren alternation as cruiser closes within 45m!
        pu.yelpMode = (pu.isCruiser && dist < 45.0f);
        if (pu.isCruiser && dist < 75.0f)
        {
            float prevPhase = pu.sirenPhase - dt * 9.5f;
            float period = pu.yelpMode ? 4.8f : 8.2f;
            if (std::floor(pu.sirenPhase / period) > std::floor(prevPhase / period))
            {
                float vol = std::clamp(1.0f - dist / 78.0f, 0.14f, 0.52f);
                audio.Play(pu.yelpMode ? SfxId::PoliceSirenYelp : SfxId::PoliceSiren, vol, 0.96f + (i % 3) * 0.04f);
            }
        }

        // v3.4.0: Compute tactical pursuit aim point (Flank, Intersection Cutoff, PIT Maneuver, or 3+ Star Roadblock!)
        float tpVx = tp.velX, tpVz = tp.velZ;
        if (tp.drivingVehicleIdx >= 0 && tp.drivingVehicleIdx < static_cast<int>(vehicles.size()))
        {
            tpVx = vehicles[tp.drivingVehicleIdx].velX;
            tpVz = vehicles[tp.drivingVehicleIdx].velZ;
        }
        float aimX = tp.pos.x, aimZ = tp.pos.z;
        float tpSpd = std::sqrt(tpVx * tpVx + tpVz * tpVz);
        if (pu.isCruiser)
        {
            float fxT = (tpSpd > 1.5f) ? (tpVx / tpSpd) : std::sin(tp.yaw);
            float fzT = (tpSpd > 1.5f) ? (tpVz / tpSpd) : std::cos(tp.yaw);
            float rxT = fzT, rzT = -fxT;
            if (pu.tactic == 1) { aimX += rxT * 6.5f - fxT * 2.0f; aimZ += rzT * 6.5f - fzT * 2.0f; }
            else if (pu.tactic == 2) { aimX -= rxT * 6.5f + fxT * 2.0f; aimZ -= rzT * 6.5f + fzT * 2.0f; }
            else if (pu.tactic == 3) { float lead = std::clamp(dist * 0.45f, 12.0f, 38.0f); aimX += fxT * lead; aimZ += fzT * lead; }
            else if (pu.tactic == 4) { aimX += rxT * 2.6f - fxT * 2.4f; aimZ += rzT * 2.6f - fzT * 2.4f; }
            else if (pu.tactic == 5 && dist > 22.0f) { aimX += fxT * 34.0f + rxT * ((i & 1) ? 4.2f : -4.2f); aimZ += fzT * 34.0f + rzT * ((i & 1) ? 4.2f : -4.2f); }
        }
        float adx = aimX - pu.pos.x;
        float adz = aimZ - pu.pos.z;
        float aimDist = std::sqrt(adx * adx + adz * adz);

        bool suspectOnFoot = (tp.drivingVehicleIdx < 0);
        float stopDist = pu.isCruiser ? (suspectOnFoot ? 22.0f : ((pu.tactic == 4) ? 3.2f : 8.2f)) : (tp.wantedStars >= 2 ? 14.0f : 2.6f);
        pu.moveSpeed = 0.0f;
        XMFLOAT3 puOldPos = pu.pos;
        float puRad = pu.isCruiser ? 1.95f : 0.65f;
        if (aimDist > stopDist && !(pu.tactic == 5 && dist < 38.0f))
        {
            float spd = pu.isCruiser ? (25.0f + tp.wantedStars * 1.4f + (pu.tactic == 4 ? 3.0f : 0.0f)) : std::min(7.8f, std::max(cfg.policeChaseSpeed, 6.2f) * (0.98f + tp.wantedStars * 0.04f));
            float step = std::min(aimDist - stopDist, spd * dt);
            // v3.2.0 + v3.4.0: Obstacle-avoiding multi-ray steering around building colliders
            float baseYaw = std::atan2(adx, adz);
            float probeDist = pu.isCruiser ? 5.5f : 2.6f;
            static const float kProbeOffs[7] = { 0.0f, 0.55f, -0.55f, 1.10f, -1.10f, 1.65f, -1.65f };
            float steerYaw = baseYaw;
            auto pathClear = [&](float testYaw) {
                float tx = pu.pos.x + std::sin(testYaw) * probeDist;
                float tz = pu.pos.z + std::cos(testYaw) * probeDist;
                for (const auto& ab : colliders)
                {
                    if (ab.maxPt.y < 1.0f) continue;
                    if (tx + puRad > ab.minPt.x && tx - puRad < ab.maxPt.x && tz + puRad > ab.minPt.z && tz - puRad < ab.maxPt.z)
                        return false;
                }
                return true;
            };
            for (float off : kProbeOffs)
            {
                if (pathClear(baseYaw + off)) { steerYaw = baseYaw + off; break; }
            }
            // v4.1.0: Smooth Ackermann speed-dependent turning (no instant center-pivot yaw snap!)
            float maxTurnRate = pu.isCruiser ? std::clamp(2.2f + spd * 0.055f, 2.0f, 3.8f) : 9.0f;
            pu.yaw += WrapAngle(steerYaw - pu.yaw) * std::min(1.0f, maxTurnRate * dt);
            pu.pos.x += std::sin(pu.yaw) * step;
            pu.pos.z += std::cos(pu.yaw) * step;
            pu.pos.y = physics::GetTerrainHeight(pu.pos.x, pu.pos.z);
            pu.moveSpeed = spd;
            pu.animTime += dt * std::clamp((pu.moveSpeed / 2.85f) * 0.78f, 0.30f, 1.55f); // v4.5.0: synced run cadence (no fast-forward!)
        }
        else
        {
            float faceYaw = std::atan2(dx, dz);
            pu.yaw += WrapAngle(faceYaw - pu.yaw) * std::min(1.0f, (pu.isCruiser ? 3.2f : 8.5f) * dt);
            // v4.4.0: Cruisers exit & dispatch 2 foot officers (driver + partner) to chase on-foot suspects!
            if (pu.isCruiser && !pu.dispatchedOfficer && static_cast<int>(policeUnits.size() + pendingOfficers.size()) < std::max(cfg.policeMaxUnits, 10) * 2)
            {
                pu.dispatchedOfficer = true;
                pu.doorOpenAngle = 1.08f;
                audio.Play(SfxId::CarDoorOpen, 0.55f, 1.0f);
                for (int oi = 0; oi < 2; ++oi)
                {
                    PoliceUnit foot;
                    foot.isCruiser = false;
                    foot.isPatrolling = false;
                    foot.targetPlayerIdx = pu.targetPlayerIdx;
                    float sideSign = (oi == 0) ? 1.0f : -1.0f;
                    float sideX = std::cos(pu.yaw) * 2.35f * sideSign;
                    float sideZ = -std::sin(pu.yaw) * 2.35f * sideSign;
                    foot.pos = { pu.pos.x + sideX, physics::GetSurfaceHeight(pu.pos.x + sideX, pu.pos.z + sideZ, pu.pos.y), pu.pos.z + sideZ };
                    physics::ResolveCircleVsAABBs(foot.pos, 0.65f, colliders);
                    foot.yaw = std::atan2(dx, dz);
                    foot.hp = 85.0f;
                    foot.aimTimer = 0.85f + oi * 0.25f;
                    foot.burstLeft = 2;
                    pendingOfficers.push_back(foot);
                }
            }
        }
        physics::ResolveSweptCircleVsAABBs(puOldPos, pu.pos, puRad, colliders);
        if (pu.isCruiser)
        {
            for (size_t j = 0; j < i; ++j)
            {
                auto& op = policeUnits[j];
                if (!op.isCruiser || op.hp <= 0.0f) continue;
                float cdx = pu.pos.x - op.pos.x, cdz = pu.pos.z - op.pos.z;
                float cd = std::sqrt(cdx * cdx + cdz * cdz);
                if (cd > 0.05f && cd < 4.6f)
                {
                    float push = (4.6f - cd) * 0.5f;
                    pu.pos.x += (cdx / cd) * push; pu.pos.z += (cdz / cd) * push;
                    op.pos.x -= (cdx / cd) * push; op.pos.z -= (cdz / cd) * push;
                    pu.moveSpeed *= 0.72f; op.moveSpeed *= 0.72f;
                }
            }
        }

        // v3.4.0: Active Police Cruiser OBB collision vs traffic, player cars (with lateral PIT kick), and other cruisers!
        if (pu.isCruiser)
        {
            float invDt = 1.0f / std::max(dt, 0.005f);
            pu.velX = (pu.pos.x - puOldPos.x) * invDt;
            pu.velZ = (pu.pos.z - puOldPos.z) * invDt;
            constexpr float kCruiserHalfW = 1.02f;
            constexpr float kCruiserHalfL = 2.38f;
            constexpr float kCruiserInvMass = 1.0f / 1.45f;

            static thread_local std::vector<int> nearCruiserVehs;
            vehGrid.QueryRadius(pu.pos.x, pu.pos.z, 8.0f, nearCruiserVehs);
            for (int vi : nearCruiserVehs)
            {
                if (vi < 0 || vi >= static_cast<int>(vehicles.size())) continue;
                auto& ov = vehicles[static_cast<size_t>(vi)];
                XMFLOAT2 n = { 0.0f, 0.0f };
                float pen = 0.0f;
                if (physics::ResolveOBBVsOBB(pu.pos, pu.yaw, kCruiserHalfW, kCruiserHalfL, ov.pos, ov.yaw, ov.halfW, ov.halfL, n, pen))
                {
                    float relVx = pu.velX - ov.velX;
                    float relVz = pu.velZ - ov.velZ;
                    float relSpd = std::sqrt(relVx * relVx + relVz * relVz);
                    physics::SolveImpulseSeparation(pu.pos, pu.velX, pu.velZ, kCruiserInvMass,
                                                    ov.pos, ov.velX, ov.velZ, 1.0f / std::max(ov.mass, 0.5f), n, pen, 0.22f);
                    if (ov.driverPlayerIdx >= 0 && ov.driverPlayerIdx < activePlayers)
                    {
                        // Real lateral PIT / Intercept / Roadblock impulse & yaw kick on player car contact!
                        float ovRx = std::cos(ov.yaw), ovRz = -std::sin(ov.yaw);
                        float latPush = -(n.x * ovRx + n.y * ovRz);
                        float pushSign = (latPush >= 0.0f) ? 1.0f : -1.0f;
                        if (pu.pitCooldown <= 0.0f && (pu.tactic == 4 || pu.tactic == 3 || pu.tactic == 5) && std::fabs(ov.speed) > 4.5f)
                        {
                            // v4.5.0: Realistic PIT maneuver with 3.8s cooldown (cops never endlessly ram a slow/stopped car until it explodes!)
                            pu.pitCooldown = 3.8f;
                            float pitForce = (pu.tactic == 4) ? 2.6f : 1.6f;
                            float blend = std::min(1.0f, dt * 5.0f + 0.16f);
                            ov.velX += ovRx * pushSign * pitForce * blend;
                            ov.velZ += ovRz * pushSign * pitForce * blend;
                            ov.yawRate = std::clamp(ov.yawRate + pushSign * ((pu.tactic == 4) ? 0.85f : 0.48f), -1.75f, 1.75f);
                        }
                        if (std::fabs(ov.speed) < 3.5f)
                        {
                            // Back off / brake instead of grinding into a stopped player car
                            pu.moveSpeed *= 0.25f;
                            pu.velX *= 0.25f; pu.velZ *= 0.25f;
                        }
                        players[ov.driverPlayerIdx].pos = ov.pos;
                        if (relSpd > 3.5f)
                            players[ov.driverPlayerIdx].cameraShakeTimer = std::max(players[ov.driverPlayerIdx].cameraShakeTimer, 0.24f);
                        if (relSpd > 5.0f && ov.crashCooldown <= 0.0f)
                        {
                            ov.crashCooldown = 0.45f;
                            ov.smokeTimer = std::max(ov.smokeTimer, 3.5f);
                            XMFLOAT3 hitPt = { (pu.pos.x + ov.pos.x) * 0.5f, 0.85f, (pu.pos.z + ov.pos.z) * 0.5f };
                            audio.Play(SfxId::CarCrash, std::clamp(0.45f + relSpd * 0.03f, 0.45f, 0.95f), 0.95f);
                            ApplyVehiclePressurePointImpact(ov, hitPt, { -n.x * relSpd * 0.35f, -n.y * relSpd * 0.35f }, relSpd, 1.8f, audio);
                        }
                    }
                    ov.speed = ov.velX * std::sin(ov.yaw) + ov.velZ * std::cos(ov.yaw);
                }
            }

            // Cruiser-vs-cruiser OBB separation so police cruisers never stack inside each other
            for (size_t j = 0; j < i; ++j)
            {
                auto& otherPu = policeUnits[j];
                if (!otherPu.isCruiser) continue;
                if (std::fabs(pu.pos.x - otherPu.pos.x) > 6.0f || std::fabs(pu.pos.z - otherPu.pos.z) > 6.0f) continue;
                XMFLOAT2 cn = { 0.0f, 0.0f };
                float cpen = 0.0f;
                if (physics::ResolveOBBVsOBB(pu.pos, pu.yaw, kCruiserHalfW, kCruiserHalfL, otherPu.pos, otherPu.yaw, kCruiserHalfW, kCruiserHalfL, cn, cpen))
                {
                    physics::SolveImpulseSeparation(pu.pos, pu.velX, pu.velZ, kCruiserInvMass,
                                                    otherPu.pos, otherPu.velX, otherPu.velZ, kCruiserInvMass, cn, cpen, 0.15f);
                }
            }
            physics::ResolveCircleVsAABBs(pu.pos, puRad, colliders);
        }

        // v4.3.0: NEVER bust the player while on foot moving, dodging, swinging, punching, or fighting back!
        const bool playerInStoppedCar = (tp.drivingVehicleIdx >= 0 && tp.drivingVehicleIdx < static_cast<int>(vehicles.size())
            && std::fabs(vehicles[tp.drivingVehicleIdx].speed) < 1.5f);
        const bool playerFightingOrMoving = (tp.drivingVehicleIdx < 0) &&
            (tp.moveSpeed > 1.2f || tp.swingAnimTimer > 0.0f || tp.punchComboTimer > 0.0f || tp.isAiming || tp.weaponFireCooldown > 0.0f);
        const bool canBustNow = (pu.staggerTimer <= 0.0f && pu.hitReactTimer <= 0.0f) &&
            (playerInStoppedCar || (tp.drivingVehicleIdx < 0 && !playerFightingOrMoving && tp.moveSpeed < 0.6f));
        if (tp.wantedStars == 1 && !pu.isCruiser && dist < 3.6f && tp.pos.y < 3.0f && canBustNow)
        {
            pu.isAiming = false;
            tp.bustProgress = std::min(1.0f, tp.bustProgress + dt * 0.36f);
            if (tp.bustProgress >= 1.0f)
            {
                tp.bustProgress = 0.0f;
                TriggerPlayerDown(tp, "BUSTED", true, audio);
            }
        }
        else if (playerFightingOrMoving && tp.bustProgress > 0.0f)
        {
            tp.bustProgress = std::max(0.0f, tp.bustProgress - dt * 1.4f);
        }
        else if ((tp.wantedStars >= 2 || tp.lethalAuthorized) && dist < (pu.isCruiser ? 28.0f : 30.0f) && tp.pos.y < 14.0f)
        {
            pu.isAiming = true;
            // v2.5: Back-and-forth aim-up telegraph (0.9-1.3s), 1-2 shot burst, then 1.8-2.6s reposition/reload pause!
            if (pu.repositionTimer > 0.0f)
            {
                pu.repositionTimer = std::max(0.0f, pu.repositionTimer - dt);
                // Side-step reposition while reloading
                float strafeDir = ((i & 1) == 0) ? 1.0f : -1.0f;
                pu.pos.x += (-dz / std::max(dist, 0.1f)) * strafeDir * 2.2f * dt;
                pu.pos.z += ( dx / std::max(dist, 0.1f)) * strafeDir * 2.2f * dt;
            }
            else if (pu.aimTimer > 0.0f)
            {
                pu.aimTimer = std::max(0.0f, pu.aimTimer - dt);
            }
            else if (pu.attackCooldown <= 0.0f)
            {
                pu.attackCooldown = 0.38f;
                pu.burstLeft = std::max(0, pu.burstLeft - 1);
                if (pu.burstLeft <= 0)
                {
                    pu.repositionTimer = 1.8f + static_cast<float>((i * 13) % 9) * 0.1f; // 1.8..2.6s
                    pu.aimTimer = 0.9f + static_cast<float>((i * 7) % 5) * 0.1f;         // 0.9..1.3s
                    pu.burstLeft = (tp.wantedStars >= 4) ? 2 : 1;
                }
                pu.muzzleFlashTimer = 0.08f;
                XMFLOAT3 mPos = { pu.pos.x + std::sin(pu.yaw) * 0.9f, 1.45f, pu.pos.z + std::cos(pu.yaw) * 0.9f };
                muzzleFlashes.push_back({ mPos, 0.36f, 0.07f });
                float dirX = dx / std::max(dist, 0.1f);
                float dirZ = dz / std::max(dist, 0.1f);
                float dirY = ((tp.pos.y + 1.25f) - mPos.y) / std::max(dist, 1.0f);
                float dLen3 = std::max(0.01f, std::sqrt(dirX * dirX + dirY * dirY + dirZ * dirZ));
                XMFLOAT3 shotDir3 = { dirX / dLen3, dirY / dLen3, dirZ / dLen3 };
                float wallT = dist;
                XMFLOAT3 wallHit{}, wallNrm{};
                bool blockedByWall = physics::RaycastAABBs(mPos, { dirX, 0.0f, dirZ }, dist - 0.5f, colliders, wallT, wallHit, wallNrm);
                // v4.4.0: Real-world officer-involved shooting accuracy curve (2008 RAND NYPD & 2019 Dallas PD studies)
                static uint32_t sCopRng = 987654321u;
                sCopRng = sCopRng * 1664525u + 1013904223u;
                float roll = static_cast<float>(sCopRng & 0xFFFFu) / 65535.0f;
                sCopRng = sCopRng * 1664525u + 1013904223u;
                float missYawSign = ((sCopRng & 1u) ? 1.0f : -1.0f);
                float missRand = static_cast<float>((sCopRng >> 8) & 0xFFFFu) / 65535.0f;
                const float elevDiff = std::fabs((tp.pos.y + 1.25f) - mPos.y);
                const float elevAngle = std::atan2(elevDiff, std::max(dist, 1.0f));
                const bool activeGunfight = (tp.weaponFireCooldown > 0.0f || tp.isAiming || tp.isSprinting || tp.moveSpeed > 5.0f);
                const bool steepRooftop = (elevDiff > 3.5f || elevAngle > 0.32f);
                float realHitProb = 0.035f;
                if (steepRooftop || dist > 30.0f)
                    realHitProb = 0.035f; // Extreme range (>30m) or steep rooftop/tall-dino angle: ~2-5%
                else if (dist > 15.0f)
                    realHitProb = activeGunfight ? 0.055f : 0.085f; // Long range (15-30m): ~5-10%
                else if (dist > 6.5f)
                    realHitProb = activeGunfight ? 0.11f : 0.19f;   // Mid range (6.5-15m / 7-16 yds): ~15-23% (drops ~10% in gunfight)
                else
                    realHitProb = activeGunfight ? 0.20f : 0.36f;   // Close range (<=6.5m / ~7 yds): ~35-37% (drops ~18-22% in gunfight)

                bool shotHits = (!blockedByWall && roll <= realHitProb);
                // Missed rounds physically fly past with realistic spread tracers + wall/ground sparks (never snap to player!)
                float spreadYaw = shotHits ? ((missRand - 0.5f) * 0.025f) : (missYawSign * (0.065f + missRand * (0.14f + dist * 0.004f)));
                float spreadPitch = shotHits ? 0.0f : ((missRand - 0.45f) * (0.10f + (steepRooftop ? 0.12f : 0.0f)));
                float cSp = std::cos(spreadYaw), sSp = std::sin(spreadYaw);
                float tdx = shotDir3.x * cSp - shotDir3.z * sSp;
                float tdz = shotDir3.x * sSp + shotDir3.z * cSp;
                float tdy = std::clamp(shotDir3.y + spreadPitch, -0.65f, 0.75f);
                XMFLOAT3 actualDir = { tdx, tdy, tdz };
                float missWallT = 48.0f;
                XMFLOAT3 missHit{}, missNrm{};
                bool missHitsWall = (!shotHits && !blockedByWall) && physics::RaycastAABBs(mPos, actualDir, 48.0f, colliders, missWallT, missHit, missNrm);
                float tracerLife = blockedByWall ? (wallT / 85.0f) : (missHitsWall ? (missWallT / 85.0f) : 0.42f);
                if (!blockedByWall && dist < 44.0f)
                {
                    bulletTracers.push_back({ mPos, { tdx * 85.0f, tdy * 85.0f, tdz * 85.0f }, tracerLife, 2.6f, false, true, -1, { 1.0f, 0.65f, 0.25f, 1.0f } });
                    float copGunVol = 0.48f * std::clamp(1.0f - dist / 52.0f, 0.14f, 1.0f);
                    audio.Play(SfxId::GunPistol, copGunVol, 1.02f);
                }

                if (blockedByWall)
                {
                    impactSparks.push_back({ wallHit, { wallNrm.x * 4.0f, 3.0f, wallNrm.z * 4.0f }, 0.14f, 0.28f, { 1.0f, 0.85f, 0.45f, 1.0f } });
                    DamageDestructibleBuildingAt(wallHit, wallNrm, 14.0f, wallHit.y, nullptr, audio);
                }
                else if (missHitsWall)
                {
                    impactSparks.push_back({ missHit, { missNrm.x * 3.5f, 2.8f, missNrm.z * 3.5f }, 0.12f, 0.24f, { 1.0f, 0.85f, 0.45f, 1.0f } });
                }
                else
                {
                    float dmg = (pu.isCruiser ? 8.5f : 6.5f) + tp.wantedStars * 1.5f;
                    // v2.5: 3D Local-Space Vehicle Ballistics (engine/chassis stops bullets, single door 40%, glass 100%!)
                    if (tp.drivingVehicleIdx >= 0 && tp.drivingVehicleIdx < static_cast<int>(vehicles.size()))
                    {
                        bool hitDriver = false;
                        if (shotHits && EvaluateBulletVsOccupiedVehicle(vehicles[tp.drivingVehicleIdx], mPos, actualDir, dist + 4.0f, dmg, audio, hitDriver) && hitDriver)
                        {
                            tp.hp -= dmg * 0.75f;
                            tp.timeSinceLastDamage = 0.0f;
                            tp.damageFlashTimer = 0.45f;
                            tp.cameraShakeTimer = std::max(tp.cameraShakeTimer, 0.12f);
                            SpawnBloodBurst(tp.pos, 4);
                            if (tp.hp <= 0.0f)
                                TriggerPlayerDown(tp, "WASTED BY OKC POLICE! RESPAWNING...", true, audio);
                        }
                    }
                    else if (shotHits)
                    {
                        if (tp.ridingDinoIdx >= 0 && tp.ridingDinoIdx < static_cast<int>(tp.dinos.size()))
                        {
                            auto& rd = tp.dinos[tp.ridingDinoIdx];
                            rd.hp = std::max(0.0f, rd.hp - dmg * 0.6f);
                            rd.hitFlashTimer = 0.2f;
                            rd.timeSinceLastDamage = 0.0f;
                            if (rd.hp <= 0.0f)
                            {
                                rd.knockedOut = true;
                                tp.ridingDinoIdx = -1;
                                tp.toastText = species[rd.speciesIdx].name + " KO! Revive ($" + std::to_string(GetDinoReviveCost(rd)) + ") in Dino Care";
                                tp.toastTimer = 4.5f;
                            }
                        }
                        float playerDmg = dmg * (tp.ridingDinoIdx >= 0 ? 0.45f : 1.0f);
                        tp.hp -= playerDmg;
                        tp.timeSinceLastDamage = 0.0f;
                        tp.damageFlashTimer = 0.45f;
                        tp.cameraShakeTimer = std::max(tp.cameraShakeTimer, 0.12f);
                        SpawnBloodBurst(tp.pos, 5);
                        if (tp.hp <= 0.0f)
                            TriggerPlayerDown(tp, "WASTED BY OKC POLICE! RESPAWNING...", true, audio);
                    }
                }
            }
        }
        else
        {
            pu.isAiming = false;
            pu.aimTimer = 1.0f;
        }
        ++i;
    }
    if (!pendingOfficers.empty())
        policeUnits.insert(policeUnits.end(), pendingOfficers.begin(), pendingOfficers.end());

    // v4.1.0: Single global police siren bus (hard cap = 1 voice across all 4 players, 3D distance fade from nearest cruiser)
    {
        bool anyPursuit = false;
        float nearestCruiserDist = 9999.0f;
        for (const auto& pu : policeUnits)
        {
            if (!pu.isCruiser || pu.isPatrolling || pu.hp <= 0.0f) continue;
            for (int pi = 0; pi < activePlayers; ++pi)
            {
                if (players[pi].wantedStars <= 0) continue;
                float d = physics::Dist2D(pu.pos, players[pi].pos);
                if (d < nearestCruiserDist) { nearestCruiserDist = d; anyPursuit = true; }
            }
        }
        bool anyMenuOpen = false;
        for (int pi = 0; pi < activePlayers; ++pi) if (players[pi].menu != MenuMode::None) { anyMenuOpen = true; break; }
        audio.UpdatePoliceSiren(anyPursuit && !anyMenuOpen, anyMenuOpen ? 999.0f : nearestCruiserDist, nearestCruiserDist < 38.0f, dt, anyMenuOpen);
    }

    // 4b. GTA 5 Pedestrian AI (walk, panic flee, tough fight-back, KO + coin drops, ground-stride sync)
    for (auto& ped : pedestrians)
    {
        // v3.2.0 60-FPS optimization: skip AI & collision on distant walking pedestrians (>140m from all players)
        if (ped.state == PedState::Walk)
        {
            bool nearAnyP = false;
            for (int pi = 0; pi < activePlayers; ++pi)
                if (physics::Dist2D(ped.pos, players[pi].pos) < 110.0f) { nearAnyP = true; break; }
            if (!nearAnyP) continue;
        }
        if (ped.hitFlashTimer > 0.0f) ped.hitFlashTimer -= dt;
        if (ped.hitReactTimer > 0.0f) ped.hitReactTimer = std::max(0.0f, ped.hitReactTimer - dt);
        if (ped.staggerTimer > 0.0f) ped.staggerTimer = std::max(0.0f, ped.staggerTimer - dt);
        if (ped.attackCooldown > 0.0f) ped.attackCooldown -= dt;
        if (ped.state == PedState::KnockedOut)
        {
            // v4.5.0: High ground friction (no back-sliding!) + unconditional sidewalk/road grounding (no concrete sinking!)
            ped.pos.x += ped.velX * dt;
            ped.pos.z += ped.velZ * dt;
            float kd = std::max(0.0f, 1.0f - 12.5f * dt);
            ped.velX *= kd; ped.velZ *= kd;
            if (ped.velX * ped.velX + ped.velZ * ped.velZ < 0.04f) { ped.velX = 0.0f; ped.velZ = 0.0f; }
            float koGnd = HumanSupportY(ped.pos, 0.45f, colliders);
            if (ped.velY > 0.0f || ped.pos.y > koGnd + 0.02f)
            {
                ped.velY -= 16.0f * dt;
                ped.pos.y = std::max(koGnd, ped.pos.y + ped.velY * dt);
            }
            else
            {
                ped.pos.y = koGnd;
                ped.velY = 0.0f;
            }
            ped.moveSpeed = 0.0f;
            ped.knockPitch = 1.52f;
            ped.koTimer -= dt;
            if (ped.koTimer <= 0.0f) { ped.state = PedState::Walk; ped.hp = ped.maxHp; ped.knockPitch = 0.0f; }
            continue;
        }
        if (ped.state == PedState::KnockedDown)
        {
            // v4.0.0: Articulated multi-body knockdown ragdoll / spring-collapse with exact ground settling & zero NaNs!
            if (!ped.ragdoll.active)
                physics::InitKnockdownRagdoll(ped.ragdoll, ped.velX, ped.velZ, ped.velY);
            float gndY = HumanSupportY(ped.pos, 0.45f, colliders);
            physics::StepKnockdownRagdoll(ped.ragdoll, ped.pos, ped.velX, ped.velY, ped.velZ, gndY, dt, colliders, &bldGrid);
            ped.moveSpeed = 0.0f;
            ped.knockdownTimer -= dt;
            ped.knockPitch = (ped.knockdownTimer > 0.65f) ? ped.ragdoll.torsoPitch : (ped.ragdoll.torsoPitch * std::max(0.0f, ped.knockdownTimer / 0.65f));
            if (ped.knockdownTimer <= 0.0f)
            {
                ped.knockPitch = 0.0f;
                ped.ragdoll.active = false;
                ped.ragdoll.settled = false;
                ped.state = PedState::Flee;
                ped.stateTimer = 12.0f;
            }
            continue;
        }
        if (ped.state == PedState::RecordPhone)
        {
            // v4.0.0: Living pedestrian reaction — pause & record nearby dinosaur on smartphone (flee instantly on danger!)
            ped.moveSpeed = 0.0f;
            ped.phoneRecordTimer -= dt;
            bool dangerNear = false;
            for (int pi = 0; pi < activePlayers; ++pi)
            {
                if (players[pi].wantedStars >= 2 && physics::Dist2D(ped.pos, players[pi].pos) < 28.0f)
                    dangerNear = true;
            }
            if (dangerNear)
            {
                ped.state = PedState::Flee;
                ped.stateTimer = 10.0f;
                ped.targetPlayerIdx = 0;
            }
            else if (ped.phoneRecordTimer <= 0.0f)
            {
                ped.state = PedState::Walk;
            }
            continue;
        }
        if (ped.celebGreetCooldown > 0.0f) ped.celebGreetCooldown = std::max(0.0f, ped.celebGreetCooldown - dt);
        ped.pos.x += ped.velX * dt;
        ped.pos.z += ped.velZ * dt;
        float damp = std::max(0.0f, 1.0f - 7.5f * dt);
        ped.velX *= damp;
        ped.velZ *= damp;

        // v4.4.0: Realistic panic/flee away from active gunfights, RPG explosions, and attacking carnivorous dinosaurs!
        if (ped.state == PedState::Walk && !ped.isCelebrity)
        {
            bool dangerNear = false;
            XMFLOAT3 dangerPos = { 0, 0, 0 };
            int dangerOwner = 0;
            for (const auto& ex : explosions)
                if (physics::Dist2D(ped.pos, ex.pos) < 38.0f) { dangerNear = true; dangerPos = ex.pos; break; }
            if (!dangerNear && !bulletTracers.empty())
            {
                for (const auto& bt : bulletTracers)
                    if (physics::Dist2D(ped.pos, bt.pos) < 28.0f) { dangerNear = true; dangerPos = bt.pos; break; }
            }
            if (!dangerNear)
            {
                for (const auto& wd : wildDinos)
                    if (!wd.tamed && wd.hp > 0.0f && IsSpeciesCarnivore(wd.speciesIdx) && physics::Dist2D(ped.pos, wd.pos) < 24.0f)
                    { dangerNear = true; dangerPos = wd.pos; break; }
            }
            if (dangerNear)
            {
                ped.state = PedState::Flee;
                ped.stateTimer = 8.0f;
                ped.targetPlayerIdx = dangerOwner;
                ped.yaw = std::atan2(ped.pos.x - dangerPos.x, ped.pos.z - dangerPos.z);
            }
        }
        if (ped.state == PedState::Walk && !ped.isCelebrity && ped.phoneRecordTimer <= -6.0f)
        {
            // v4.0.0: Curious OKC pedestrians pull out phones to record nearby tamed or peaceful dinosaurs!
            bool sawDino = false;
            XMFLOAT3 dinoPos = { 0, 0, 0 };
            for (int pi = 0; pi < activePlayers && !sawDino; ++pi)
            {
                if (players[pi].wantedStars >= 2) continue;
                for (const auto& od : players[pi].dinos)
                {
                    if (!od.isEgg && !od.knockedOut && physics::Dist2D(ped.pos, od.pos) < 13.5f)
                    {
                        sawDino = true; dinoPos = od.pos; break;
                    }
                }
            }
            if (sawDino)
            {
                ped.state = PedState::RecordPhone;
                ped.phoneRecordTimer = 4.5f;
                ped.yaw = std::atan2(dinoPos.x - ped.pos.x, dinoPos.z - ped.pos.z);
                continue;
            }
        }
        else if (ped.state == PedState::Walk && ped.phoneRecordTimer > -8.0f)
        {
            ped.phoneRecordTimer -= dt;
        }
        if (ped.state == PedState::Flee)
        {
            ped.stateTimer -= dt;
            int ti = std::clamp(ped.targetPlayerIdx, 0, activePlayers - 1);
            float dx = ped.pos.x - players[ti].pos.x;
            float dz = ped.pos.z - players[ti].pos.z;
            float d = std::sqrt(dx * dx + dz * dz);
            float spd = 4.6f;
            if (d > 0.1f)
            {
                // v4.4.0: 5-ray building-AABB lookahead steering while fleeing (NEVER run blindly into walls!)
                float baseYaw = std::atan2(dx, dz);
                float steerYaw = baseYaw;
                static const float kPedProbes[5] = { 0.0f, 0.55f, -0.55f, 1.15f, -1.15f };
                static thread_local std::vector<int> nearBldsFlee;
                bldGrid.QueryRadius(ped.pos.x, ped.pos.z, 6.0f, nearBldsFlee);
                for (float off : kPedProbes)
                {
                    float ty = baseYaw + off;
                    float px = ped.pos.x + std::sin(ty) * 2.2f;
                    float pz = ped.pos.z + std::cos(ty) * 2.2f;
                    bool hitWall = false;
                    for (int bIdx : nearBldsFlee)
                    {
                        if (bIdx < 0 || bIdx >= static_cast<int>(colliders.size())) continue;
                        const auto& ab = colliders[static_cast<size_t>(bIdx)];
                        if (ab.maxPt.y >= 1.2f && px + 0.5f > ab.minPt.x && px - 0.5f < ab.maxPt.x && pz + 0.5f > ab.minPt.z && pz - 0.5f < ab.maxPt.z)
                        { hitWall = true; break; }
                    }
                    if (!hitWall) { steerYaw = ty; break; }
                }
                ped.pos.x += std::sin(steerYaw) * spd * dt;
                ped.pos.z += std::cos(steerYaw) * spd * dt;
                ped.yaw = steerYaw;
                ped.moveSpeed = spd;
                ped.animTime += dt * std::clamp((spd / 2.85f) * 0.78f, 0.25f, 1.50f); // v4.5.0: synced flee/run cadence
            }
            if (ped.stateTimer <= 0.0f || d > 42.0f) ped.state = PedState::Walk;
        }
        else if (ped.state == PedState::Fight)
        {
            ped.stateTimer -= dt;
            int ti = std::clamp(ped.targetPlayerIdx, 0, activePlayers - 1);
            PlayerState& tp = players[ti];
            float dx = tp.pos.x - ped.pos.x;
            float dz = tp.pos.z - ped.pos.z;
            float d = std::sqrt(dx * dx + dz * dz);
            if (d > 2.2f)
            {
                float spd = 4.8f;
                ped.pos.x += (dx / d) * spd * dt;
                ped.pos.z += (dz / d) * spd * dt;
                ped.yaw = std::atan2(dx, dz);
                ped.moveSpeed = spd;
                ped.animTime += dt * std::clamp((spd / 2.85f) * 0.78f, 0.25f, 1.50f); // v4.5.0: synced flee/run cadence
            }
            else if (ped.attackCooldown <= 0.0f && tp.pos.y < 2.0f)
            {
                ped.attackCooldown = 1.15f;
                tp.hp -= 8.0f;
                tp.damageFlashTimer = 0.35f;
                audio.Play(SfxId::BattleHit, 0.55f, 1.15f);
                if (tp.hp <= 0.0f)
                    TriggerPlayerDown(tp, "KNOCKED OUT IN STREET FIGHT!", false, audio);
            }
            if (ped.stateTimer <= 0.0f || d > 36.0f) ped.state = PedState::Walk;
        }
        else if (!ped.waypoints.empty())
        {
            const auto& wp = ped.waypoints[ped.nextWp % ped.waypoints.size()];
            float dx = wp.x - ped.pos.x;
            float dz = wp.y - ped.pos.z;
            float d = std::sqrt(dx * dx + dz * dz);
            if (d < 1.2f) { ped.nextWp = (ped.nextWp + 1) % ped.waypoints.size(); }
            else
            {
                // v3.4.0: 2D ORCA local velocity avoidance using 8m Spatial Hash Grid (zero crowd/car tangling!)
                XMFLOAT2 prefVel = { (dx / d) * ped.speed, (dz / d) * ped.speed };
                static thread_local std::vector<int> nearPeds;
                static thread_local std::vector<int> nearCars;
                static thread_local std::vector<physics::OrcaAgent> orcaNb;
                orcaNb.clear();
                pedGrid.QueryRadius(ped.pos.x, ped.pos.z, 4.5f, nearPeds);
                for (int nIdx : nearPeds)
                {
                    if (nIdx < 0 || nIdx >= static_cast<int>(pedestrians.size())) continue;
                    const auto& op = pedestrians[static_cast<size_t>(nIdx)];
                    if (&op == &ped) continue;
                    orcaNb.push_back({ { op.pos.x, op.pos.z }, { std::sin(op.yaw) * op.moveSpeed, std::cos(op.yaw) * op.moveSpeed }, 0.48f, 1.0f });
                    if (orcaNb.size() >= 8) break;
                }
                vehGrid.QueryRadius(ped.pos.x, ped.pos.z, 7.5f, nearCars);
                for (int cIdx : nearCars)
                {
                    if (cIdx < 0 || cIdx >= static_cast<int>(vehicles.size())) continue;
                    const auto& cv = vehicles[static_cast<size_t>(cIdx)];
                    orcaNb.push_back({ { cv.pos.x, cv.pos.z }, { cv.velX, cv.velZ }, std::max(cv.halfW, cv.halfL) + 0.55f, 10.0f });
                }
                physics::OrcaAgent selfA = { { ped.pos.x, ped.pos.z }, { std::sin(ped.yaw) * ped.moveSpeed, std::cos(ped.yaw) * ped.moveSpeed }, 0.46f, 1.0f };
                XMFLOAT2 safeVel = orcaNb.empty() ? prefVel : physics::ComputeOrcaVelocity(selfA, orcaNb, prefVel, ped.speed * 1.15f, 1.4f);
                float safeSpd = std::sqrt(safeVel.x * safeVel.x + safeVel.y * safeVel.y);
                // v4.4.0: 5-ray building-AABB lookahead steering so sidewalk pedestrians NEVER walk into walls!
                if (safeSpd > 0.12f)
                {
                    float baseYaw = std::atan2(safeVel.x, safeVel.y);
                    float steerYaw = baseYaw;
                    static const float kWalkProbes[5] = { 0.0f, 0.55f, -0.55f, 1.15f, -1.15f };
                    static thread_local std::vector<int> nearBldsWalk;
                    bldGrid.QueryRadius(ped.pos.x, ped.pos.z, 6.0f, nearBldsWalk);
                    bool foundClear = false;
                    for (float off : kWalkProbes)
                    {
                        float ty = baseYaw + off;
                        float px = ped.pos.x + std::sin(ty) * 2.1f;
                        float pz = ped.pos.z + std::cos(ty) * 2.1f;
                        bool hitW = false;
                        for (int bIdx : nearBldsWalk)
                        {
                            if (bIdx < 0 || bIdx >= static_cast<int>(colliders.size())) continue;
                            const auto& ab = colliders[static_cast<size_t>(bIdx)];
                            if (ab.maxPt.y >= 1.2f && px + 0.5f > ab.minPt.x && px - 0.5f < ab.maxPt.x && pz + 0.5f > ab.minPt.z && pz - 0.5f < ab.maxPt.z)
                            { hitW = true; break; }
                        }
                        if (!hitW) { steerYaw = ty; foundClear = true; break; }
                    }
                    if (!foundClear) ped.nextWp = (ped.nextWp + 1) % ped.waypoints.size();
                    safeVel.x = std::sin(steerYaw) * safeSpd;
                    safeVel.y = std::cos(steerYaw) * safeSpd;
                    ped.yaw = steerYaw;
                }
                ped.pos.x += safeVel.x * dt;
                ped.pos.z += safeVel.y * dt;
                ped.moveSpeed = safeSpd;
                ped.animTime += dt * std::clamp(safeSpd / std::max(1.55f, ped.gaitStride), 0.20f, 1.35f); // v4.5.0: real sidewalk walk cadence
            }
        }
        physics::ResolveCircleVsAABBsGrid(ped.pos, 0.55f, colliders, &bldGrid);
        if (ped.insideTimer <= 0.0f)
            ped.pos.y = HumanSupportY(ped.pos, 0.45f, colliders);
    }

    // 4c. Size- & Speed-Proportional Dinosaur Trampling
    auto applyTrample = [&](const XMFLOAT3& dPos, float dRad, float dHeight, float dSpeed, int ownerPlayerIdx) {
        if (dSpeed < 5.2f) return;
        float trampleDmg = std::clamp((dHeight / 3.0f) * ((dSpeed - 3.0f) / 5.0f) * 18.0f, 10.0f, 95.0f);
        float hitRad = dRad + 0.18f;
        for (auto& ped : pedestrians)
        {
            if (ped.state == PedState::KnockedOut || ped.hitFlashTimer > 0.05f) continue;
            float dx = ped.pos.x - dPos.x;
            float dz = ped.pos.z - dPos.z;
            float d = std::sqrt(dx * dx + dz * dz);
            if (d < hitRad && d > 0.001f)
            {
                ped.hp -= trampleDmg;
                ped.hitFlashTimer = 0.45f;
                ped.velX = (dx / d) * std::clamp(dSpeed * 1.4f, 6.0f, 18.0f);
                ped.velZ = (dz / d) * std::clamp(dSpeed * 1.4f, 6.0f, 18.0f);
                SpawnBloodBurst(ped.pos, 6);
                audio.Play(SfxId::DinoStomp, 0.65f, 0.9f);
                if (ped.hp <= 0.0f)
                {
                    ped.state = PedState::KnockedOut;
                    ped.koTimer = 28.0f;
                    cashPickups.push_back({ { ped.pos.x, 0.35f, ped.pos.z }, 15, false, false });
                }
                else
                {
                    ped.state = PedState::Flee;
                    ped.stateTimer = 10.0f;
                }
                if (ownerPlayerIdx >= 0 && ownerPlayerIdx < activePlayers)
                    AddWantedHeat(players[ownerPlayerIdx], 35.0f, audio);
            }
        }
        for (auto& pu : policeUnits)
        {
            if (pu.isCruiser || pu.hp <= 0.0f || pu.hitFlashTimer > 0.05f) continue;
            float dx = pu.pos.x - dPos.x;
            float dz = pu.pos.z - dPos.z;
            float d = std::sqrt(dx * dx + dz * dz);
            if (d < hitRad && d > 0.001f)
            {
                pu.hp -= trampleDmg;
                pu.hitFlashTimer = 0.45f;
                pu.pos.x += (dx / d) * 1.8f;
                pu.pos.z += (dz / d) * 1.8f;
                SpawnBloodBurst(pu.pos, 6);
                audio.Play(SfxId::DinoStomp, 0.7f, 0.85f);
                if (ownerPlayerIdx >= 0 && ownerPlayerIdx < activePlayers)
                {
                    AddWantedHeat(players[ownerPlayerIdx], 55.0f, audio);
                    if (pu.hp <= 0.0f) AdvanceCareer(players[ownerPlayerIdx], "defeat_enemy", 1, audio);
                }
            }
        }
        if (ownerPlayerIdx < 0)
        {
            for (int pi = 0; pi < activePlayers; ++pi)
            {
                PlayerState& tp = players[pi];
                if (tp.ridingDinoIdx >= 0 || tp.pos.y > 2.2f || tp.damageFlashTimer > 0.1f || tp.respawnTimer > 0.0f) continue;
                float dx = tp.pos.x - dPos.x;
                float dz = tp.pos.z - dPos.z;
                float d = std::sqrt(dx * dx + dz * dz);
                if (d < hitRad && d > 0.001f)
                {
                    tp.hp -= trampleDmg * 0.75f;
                    tp.damageFlashTimer = 0.55f;
                    tp.cameraShakeTimer = std::max(tp.cameraShakeTimer, 0.25f);
                    tp.recoilVelX = (dx / d) * std::clamp(dSpeed * 1.2f, 5.0f, 15.0f);
                    tp.recoilVelZ = (dz / d) * std::clamp(dSpeed * 1.2f, 5.0f, 15.0f);
                    SpawnBloodBurst(tp.pos, 7);
                    audio.Play(SfxId::DinoStomp, 0.75f, 0.85f);
                    tp.toastText = "TRAMPLED BY WILD DINO!";
                    tp.toastTimer = 2.0f;
                    if (tp.hp <= 0.0f)
                        TriggerPlayerDown(tp, "TRAMPLED BY WILD DINOSAUR!", false, audio);
                }
            }
        }
    };
    for (const auto& wd : wildDinos)
    {
        if (wd.tamed || wd.respawnTimer > 0.0f) continue;
        float r = GetDinoBodyRadius(wd.speciesIdx, 2);
        float h = species[std::clamp(wd.speciesIdx, 0, (int)species.size() - 1)].targetHeight;
        applyTrample(wd.pos, r, h, wd.moveSpeed, -1);
    }
    for (int pi = 0; pi < activePlayers; ++pi)
    {
        const PlayerState& tp = players[pi];
        if (tp.ridingDinoIdx >= 0 && tp.ridingDinoIdx < static_cast<int>(tp.dinos.size()) && !tp.isFlying)
        {
            const auto& rd = tp.dinos[tp.ridingDinoIdx];
            applyTrample(rd.pos, GetDinoBodyRadius(rd.speciesIdx, rd.stage), GetDinoEffectiveHeight(rd), tp.moveSpeed, pi);
        }
    }

    // 4d. Solid Dino-to-Dino & Dino-to-Building separation
    SeparateDinosaurs(activePlayers, colliders);

    // 4e. Bullet Tracers, Flying RPG Rockets, Muzzle Flashes, Dust Plumes, Sparks & Explosions
    for (size_t i = 0; i < bulletTracers.size(); )
    {
        auto& bt = bulletTracers[i];
        bt.life -= dt;
        if (bt.life <= 0.0f) { bulletTracers.erase(bulletTracers.begin() + i); continue; }
        XMFLOAT3 nextPos = { bt.pos.x + bt.vel.x * dt, bt.pos.y + bt.vel.y * dt, bt.pos.z + bt.vel.z * dt };
        if (bt.isRocket)
        {
            if (dustPlumes.size() < 96)
                { DustPlume dp; dp.pos = bt.pos; dp.vel = { 0.0f, 1.1f, 0.0f }; dp.size = 0.35f; dp.life = 0.45f; dustPlumes.push_back(dp); }
            bool hit = (nextPos.y <= 0.2f);
            XMFLOAT3 hitNrm = { 0.0f, 1.0f, 0.0f };
            for (const auto& box : colliders)
            {
                if (nextPos.x >= box.minPt.x && nextPos.x <= box.maxPt.x &&
                    nextPos.z >= box.minPt.z && nextPos.z <= box.maxPt.z &&
                    nextPos.y <= box.maxPt.y)
                {
                    hit = true;
                    float sp = std::max(0.01f, std::sqrt(bt.vel.x * bt.vel.x + bt.vel.z * bt.vel.z));
                    hitNrm = { -bt.vel.x / sp, 0.0f, -bt.vel.z / sp };
                    break;
                }
            }
            if (!hit)
            {
                for (const auto& v : vehicles)
                {
                    if (nextPos.y <= v.pos.y + 2.2f && physics::Dist2D(nextPos, v.pos) < std::max(v.halfW, v.halfL) + 0.55f)
                    { hit = true; break; }
                }
            }
            if (!hit)
            {
                for (const auto& pu : policeUnits)
                    if (pu.hp > 0.0f && physics::Dist2D(nextPos, pu.pos) < 2.4f) { hit = true; break; }
                for (const auto& wd : wildDinos)
                    if (!wd.tamed && wd.respawnTimer <= 0.0f && physics::Dist2D(nextPos, wd.pos) < (GetDinoBodyRadius(wd.speciesIdx, 2) + 1.2f)) { hit = true; break; }
                for (const auto& ped : pedestrians)
                    if (ped.state != PedState::KnockedOut && physics::Dist2D(nextPos, ped.pos) < 1.3f && nextPos.y < ped.pos.y + 2.0f) { hit = true; break; }
            }
            if (hit || bt.life <= 0.05f)
            {
                TriggerRpgExplosion(nextPos, hitNrm, bt.ownerPlayerIdx, audio);
                bulletTracers.erase(bulletTracers.begin() + i);
                continue;
            }
        }
        bt.pos = nextPos;
        ++i;
    }
    for (size_t i = 0; i < muzzleFlashes.size(); )
    {
        muzzleFlashes[i].life -= dt;
        if (muzzleFlashes[i].life <= 0.0f) muzzleFlashes.erase(muzzleFlashes.begin() + i);
        else ++i;
    }
    // 2b. v3.0: Destructible Buildings — 1.5s warning groan, full collapse with lethal debris avalanche, & multi-day construction rebuild!
    {
        static float s_prevBldTod = lastTimeOfDay;
    float dayDelta = lastTimeOfDay - s_prevBldTod;
    s_prevBldTod = lastTimeOfDay;
        if (dayDelta < 0.0f) dayDelta += 1.0f;
        dayDelta = std::clamp(dayDelta, 0.0f, 0.05f);

        static uint32_t sColRng = 0x99F1A23u;
        auto randF = [&]() {
            sColRng = sColRng * 1664525u + 1013904223u;
            return static_cast<float>((sColRng >> 8) & 0xFFFFu) / 65535.0f;
        };

        for (auto& b : destructibleBuildings)
        {
            if (b.warningTimer > 0.0f)
            {
                b.warningTimer -= dt;
                // Warning debris chunks falling from upper cornice during the 1.5s groan
                if (randF() < dt * 7.5f && debris.size() < 160)
                {
                    DebrisChunk ch;
                    ch.pos = { b.center.x + (randF() - 0.5f) * b.width, b.center.y + b.height * (0.55f + randF() * 0.4f), b.center.z + (randF() - 0.5f) * b.depth };
                    ch.vel = { (randF() - 0.5f) * 3.0f, -2.5f, (randF() - 0.5f) * 3.0f };
                    ch.size = 0.35f + randF() * 0.45f; ch.life = 14.0f; ch.isBrick = (b.matKind == 1); ch.hazardActive = true; ch.isBuildingCollapse = true; ch.mass = 1.6f;
                    debris.push_back(ch);
                }
                if (b.warningTimer <= 0.0f)
                {
                    b.warningTimer = 0.0f;
                    b.collapsing = true;
                    b.collapseProgress = 0.0f;
                    b.collapseTime = 0.0f;
                    b.leanDuration = b.toppleMode ? std::clamp(0.2f * std::sqrt(std::max(1.0f, b.height)) * 2.0f, 0.8f, 2.0f) : 0.4f;
                    b.fallDuration = std::sqrt(2.0f * std::max(3.0f, b.height) / (0.70f * 9.81f));
                    b.dustSurgeDone = false;
                    b.floorsDropped = 0;
                    buildingMeshDirty = true; // Remove standing building from static batch!
                    audio.Play(SfxId::Explosion, 1.0f, 0.45f);
                }
            }
            else if (b.collapsing)
            {
                // Staged collapse: accelerating lean toward damaged side, then floor-by-floor drop at ~0.70 g
                b.collapseTime += dt;
                float leanDur = std::max(0.1f, b.leanDuration);
                float tiltMax = (b.toppleMode ? (b.height > 30.0f ? 8.0f : 12.0f) : 3.0f) * 0.0174533f;
                if (b.collapseTime <= leanDur)
                {
                    float u = std::clamp(b.collapseTime / leanDur, 0.0f, 1.0f);
                    b.collapseTiltNow = tiltMax * u * u;
                    b.collapseDrop = 0.0f;
                    b.collapseProgress = 0.0f;
                }
                else
                {
                    float tf = b.collapseTime - leanDur;
                    b.collapseDrop = std::min(b.height, 0.5f * 0.70f * 9.81f * tf * tf);
                    b.collapseProgress = std::clamp(b.collapseDrop / std::max(1.0f, b.height), 0.0f, 1.0f);
                    b.collapseTiltNow = tiltMax * (1.0f - 0.6f * b.collapseProgress);
                    // Floor-by-floor failure: dust jets squirt from each failing floor line
                    int floors = std::max(1, static_cast<int>(std::round(b.height / 3.6f)));
                    int dropped = std::min(floors, static_cast<int>(b.collapseProgress * floors));
                    if (dropped > b.floorsDropped)
                    {
                        b.floorsDropped = dropped;
                        float fy = b.center.y + std::max(0.5f, b.height - b.collapseDrop);
                        for (int j = 0; j < 6 && dustPlumes.size() < 200; ++j)
                        {
                            float ang = (static_cast<float>(j) / 6.0f) * 6.2832f;
                            DustPlume jet;
                            jet.pos = { b.center.x + std::cos(ang) * b.width * 0.5f, fy, b.center.z + std::sin(ang) * b.depth * 0.5f };
                            jet.vel = { std::cos(ang) * 5.0f, 0.3f, std::sin(ang) * 5.0f };
                            jet.size = 1.2f; jet.maxLife = 2.2f; jet.life = jet.maxLife; jet.drag = 1.2f; jet.growth = 1.4f;
                            dustPlumes.push_back(jet);
                        }
                    }
                    // Ground impact: dense outward base surge
                    if (!b.dustSurgeDone && b.collapseProgress >= 0.92f)
                    {
                        b.dustSurgeDone = true;
                        int ring = 28;
                        float surgeSpeed = std::clamp(6.0f + b.height * 0.12f, 6.0f, 12.0f);
                        for (int j = 0; j < ring && dustPlumes.size() < 240; ++j)
                        {
                            float ang = (static_cast<float>(j) / ring) * 6.2832f + randF() * 0.15f;
                            float ex = std::cos(ang), ez = std::sin(ang);
                            float bias = 1.0f + 0.35f * (ex * b.fallDirX + ez * b.fallDirZ);
                            DustPlume sg;
                            sg.pos = { b.center.x + ex * b.width * 0.5f, b.center.y + 1.0f, b.center.z + ez * b.depth * 0.5f };
                            sg.vel = { ex * surgeSpeed * bias, 0.6f + randF() * 0.8f, ez * surgeSpeed * bias };
                            sg.size = 2.2f + randF() * 1.8f;
                            sg.maxLife = 16.0f + randF() * 12.0f; // linger 16-28 s
                            sg.life = sg.maxLife;
                            sg.drag = 0.6f;
                            sg.growth = 1.2f;
                            dustPlumes.push_back(sg);
                        }
                    }
                }
                // Renderer rotates by collapseTiltX about X and collapseTiltZ about Z
                b.collapseTiltX = b.fallDirZ * b.collapseTiltNow;
                b.collapseTiltZ = -b.fallDirX * b.collapseTiltNow;
                // Massive billowing dust clouds & heavy falling debris avalanche around footprint!
                if (randF() < dt * 16.0f && dustPlumes.size() < 140)
                {
                    DustPlume dp;
                    dp.pos = { b.center.x + (randF() - 0.5f) * (b.width + 4.0f), b.center.y + 0.8f + randF() * 4.0f, b.center.z + (randF() - 0.5f) * (b.depth + 4.0f) };
                    dp.vel = { (randF() - 0.5f) * 4.5f, 1.2f + randF() * 2.4f, (randF() - 0.5f) * 4.5f };
                    dp.size = 1.6f + randF() * 2.2f; dp.maxLife = 3.2f; dp.life = dp.maxLife;
                    dustPlumes.push_back(dp);
                }
                if (randF() < dt * 14.0f && debris.size() < 170)
                {
                    DebrisChunk ch;
                    ch.pos = { b.center.x + (randF() - 0.5f) * (b.width + 3.0f), b.center.y + std::max(3.5f, b.height * (1.0f - b.collapseProgress * 0.8f)), b.center.z + (randF() - 0.5f) * (b.depth + 3.0f) };
                    ch.vel = { (randF() - 0.5f) * 5.0f, -4.5f - randF() * 4.0f, (randF() - 0.5f) * 5.0f };
                    ch.size = 0.45f + randF() * 0.65f; ch.life = 16.0f; ch.isBrick = (b.matKind == 1); ch.hazardActive = true; ch.isBuildingCollapse = true; ch.mass = 2.6f;
                    debris.push_back(ch);
                }
                // Lethal crush zone directly under collapsing building footprint (+2.5m fall zone)!
                float halfW = b.width * 0.5f + 2.5f, halfD = b.depth * 0.5f + 2.5f;
                for (int pi = 0; pi < MAX_LOCAL_PLAYERS; ++pi)
                {
                    auto& pl = players[pi];
                    if (pl.respawnTimer > 0.0f) continue;
                    if (std::fabs(pl.pos.x - b.center.x) < halfW && std::fabs(pl.pos.z - b.center.z) < halfD && pl.pos.y < b.center.y + b.height)
                    {
                        float crushDmg = (95.0f + std::min(b.height * 2.5f, 140.0f)) * dt;
                        pl.hp = std::max(0.0f, pl.hp - crushDmg);
                        pl.damageFlashTimer = 0.5f;
                        pl.cameraShakeTimer = std::max(pl.cameraShakeTimer, 0.6f);
                        if (pl.hp <= 0.0f)
                            TriggerPlayerDown(pl, "CRUSHED BY DEBRIS! RESPAWNING...", false, audio);
                    }
                }
                for (auto& v : vehicles)
                {
                    if (!v.wrecked && std::fabs(v.pos.x - b.center.x) < halfW && std::fabs(v.pos.z - b.center.z) < halfD)
                        v.hp = std::max(0.0f, v.hp - 120.0f * dt);
                }
                for (auto& ped : pedestrians)
                {
                    if (ped.state == PedState::KnockedOut) continue;
                    if (std::fabs(ped.pos.x - b.center.x) < halfW && std::fabs(ped.pos.z - b.center.z) < halfD && ped.pos.y < b.center.y + b.height)
                    {
                        ped.hp = std::max(0.0f, ped.hp - 135.0f * dt);
                        if (ped.hp <= 0.0f) ped.state = PedState::KnockedOut;
                    }
                }
                float dinoCrushDmg = (110.0f + std::min(b.height * 2.2f, 130.0f)) * dt;
                for (auto& wd : wildDinos)
                {
                    if (wd.tamed || wd.hp <= 0.0f) continue;
                    if (std::fabs(wd.pos.x - b.center.x) < halfW && std::fabs(wd.pos.z - b.center.z) < halfD && wd.pos.y < b.center.y + b.height)
                    {
                        wd.hp = std::max(0.0f, wd.hp - dinoCrushDmg);
                        wd.staggerTimer = std::max(wd.staggerTimer, 0.45f);
                        float kdx = wd.pos.x - b.center.x, kdz = wd.pos.z - b.center.z;
                        float klen = std::max(0.1f, std::sqrt(kdx * kdx + kdz * kdz));
                        wd.pos.x += (kdx / klen) * 3.5f * dt;
                        wd.pos.z += (kdz / klen) * 3.5f * dt;
                        if (wd.hp <= 0.0f) { wd.respawnTimer = 45.0f; wd.aggro = false; }
                    }
                }
                for (int pi = 0; pi < MAX_LOCAL_PLAYERS; ++pi)
                {
                    auto& pl = players[pi];
                    for (size_t di = 0; di < pl.dinos.size(); ++di)
                    {
                        auto& od = pl.dinos[di];
                        if (od.isEgg || od.knockedOut || od.hp <= 0.0f) continue;
                        if (std::fabs(od.pos.x - b.center.x) < halfW && std::fabs(od.pos.z - b.center.z) < halfD && od.pos.y < b.center.y + b.height)
                        {
                            od.hp = std::max(0.0f, od.hp - dinoCrushDmg);
                            od.hitFlashTimer = 0.35f;
                            od.timeSinceLastDamage = 0.0f;
                            float kdx = od.pos.x - b.center.x, kdz = od.pos.z - b.center.z;
                            float klen = std::max(0.1f, std::sqrt(kdx * kdx + kdz * kdz));
                            od.pos.x += (kdx / klen) * 3.5f * dt;
                            od.pos.z += (kdz / klen) * 3.5f * dt;
                            if (od.hp <= 0.0f)
                            {
                                od.knockedOut = true;
                                if (pl.ridingDinoIdx == static_cast<int>(di)) { pl.ridingDinoIdx = -1; pl.isFlying = false; }
                                pl.toastText = species[od.speciesIdx].name + " CRUSHED IN BUILDING COLLAPSE!";
                                pl.toastTimer = 4.5f;
                            }
                        }
                    }
                }
                if (b.collapseProgress >= 1.0f && b.collapseTime > b.leanDuration)
                {
                    b.collapsing = false;
                    b.collapsed = true;
                    b.rebuildDaysDone = 0.0f;
                    buildingMeshDirty = true; // Lower collider to climbable rubble height!
                }
            }
            else if (b.collapsed)
            {
                // Multi-day construction crew rebuild driven by real in-game day clock (2.5 to 6.5 in-game days)!
                b.rebuildDaysDone += dayDelta;
                if (b.rebuildDaysDone >= b.rebuildDaysTotal)
                {
                    // Construction complete! Restore intact building & gently push anyone on footprint out to sidewalk!
                    b.collapsed = false;
                    b.hp = b.maxHp;
                    b.damageStage = 0;
                    b.collapseProgress = 0.0f;
                    b.rebuildDaysDone = 0.0f;
                    b.justRestored = true;
                    buildingMeshDirty = true;
                    float pushW = b.width * 0.5f + 2.5f, pushD = b.depth * 0.5f + 2.5f;
                    for (int pi = 0; pi < MAX_LOCAL_PLAYERS; ++pi)
                    {
                        auto& pl = players[pi];
                        if (std::fabs(pl.pos.x - b.center.x) < pushW && std::fabs(pl.pos.z - b.center.z) < pushD)
                        {
                            pl.pos.z = b.center.z + pushD + 1.5f;
                            pl.pos.y = physics::GetTerrainHeight(pl.pos.x, pl.pos.z);
                        }
                    }
                    // Clear old wall damage sites on this rebuilt footprint
                    damageSites.erase(std::remove_if(damageSites.begin(), damageSites.end(), [&](const BuildingDamageSite& ds) {
                        return std::fabs(ds.pos.x - b.center.x) < pushW && std::fabs(ds.pos.z - b.center.z) < pushD;
                    }), damageSites.end());
                }
            }
        }
    }



    for (size_t i = 0; i < dustPlumes.size(); )
    {
        auto& dp = dustPlumes[i];
        dp.life -= dt;
        if (dp.life <= 0.0f) { dustPlumes.erase(dustPlumes.begin() + i); continue; }
        dp.pos.x += dp.vel.x * dt;
        dp.pos.y += dp.vel.y * dt;
        dp.pos.z += dp.vel.z * dt;
        if (dp.drag > 0.0f)
        {
            // Collapse dust surge: outward speed decays, billows upward after ~4 s
            float decay = std::exp(-dp.drag * dt);
            dp.vel.x *= decay;
            dp.vel.z *= decay;
            float age = dp.maxLife - dp.life;
            float riseTarget = (age > 3.5f) ? 0.6f : dp.vel.y;
            dp.vel.y += (riseTarget - dp.vel.y) * std::min(1.0f, 1.5f * dt);
            float ageK = std::clamp(age / 5.0f, 0.0f, 1.0f);
            dp.size += dp.growth * (1.0f - 0.6f * ageK) * dt;
        }
        else
            dp.size += 1.6f * dt;
        ++i;
    }
    for (size_t i = 0; i < impactSparks.size(); )
    {
        auto& sp = impactSparks[i];
        sp.life -= dt;
        if (sp.life <= 0.0f) { impactSparks.erase(impactSparks.begin() + i); continue; }
        sp.vel.y -= 16.0f * dt;
        sp.pos.x += sp.vel.x * dt;
        sp.pos.y = std::max(0.05f, sp.pos.y + sp.vel.y * dt);
        sp.pos.z += sp.vel.z * dt;
        ++i;
    }
    for (size_t i = 0; i < explosions.size(); )
    {
        explosions[i].age += dt;
        if (explosions[i].age >= explosions[i].maxAge) explosions.erase(explosions.begin() + i);
        else ++i;
    }

    // 5. Blood particle & ground splatter decal updates
    for (size_t i = 0; i < bloodParticles.size(); )
    {
        auto& bp = bloodParticles[i];
        bp.life -= dt;
        if (bp.life <= 0.0f) { bloodParticles.erase(bloodParticles.begin() + i); continue; }
        bp.vel.y -= 18.0f * dt;
        bp.pos.x += bp.vel.x * dt;
        bp.pos.y = std::max(0.05f, bp.pos.y + bp.vel.y * dt);
        bp.pos.z += bp.vel.z * dt;
        ++i;
    }
    for (size_t i = 0; i < bloodDecals.size(); )
    {
        bloodDecals[i].life -= dt;
        if (bloodDecals[i].life <= 0.0f) { bloodDecals.erase(bloodDecals.begin() + i); continue; }
        ++i;
    }

    for (auto& r : resources)
    {
        if (r.shakeTimer > 0.0f) r.shakeTimer = std::max(0.0f, r.shakeTimer - dt);
        if (r.falling) r.leanAngle = std::min(1.52f, r.leanAngle + (1.1f + r.leanAngle * 2.2f) * dt);
        if (r.remaining <= 0)
        {
            r.respawnTimer -= dt;
            if (r.respawnTimer <= 0.0f) { r.remaining = 4; r.falling = false; r.leanAngle = 0.0f; r.shakeTimer = 0.0f; }
        }
    }

    for (size_t i = 0; i < woodLogPickups.size(); )
    {
        auto& wl = woodLogPickups[i];
        wl.life -= dt;
        if (wl.life <= 0.0f || wl.collected) { woodLogPickups.erase(woodLogPickups.begin() + i); continue; }
        if (wl.pos.y > 0.18f || std::fabs(wl.vel.y) > 0.05f)
        {
            wl.vel.y -= 18.0f * dt;
            wl.pos.x += wl.vel.x * dt; wl.pos.y += wl.vel.y * dt; wl.pos.z += wl.vel.z * dt;
            if (wl.pos.y <= 0.18f) { wl.pos.y = 0.18f; wl.vel.y = -wl.vel.y * 0.25f; wl.vel.x *= 0.45f; wl.vel.z *= 0.45f; if (std::fabs(wl.vel.y) < 0.4f) wl.vel = { 0, 0, 0 }; }
        }
        for (int pi = 0; pi < activePlayers; ++pi)
        {
            if (physics::Dist2D(players[pi].pos, wl.pos) < 2.4f)
            {
                wl.collected = true;
                if (wl.isOre) { players[pi].minerals += 1; players[pi].toastText = "+1 Ore Chunk collected!"; }
                else { players[pi].wood += 1; players[pi].toastText = "+1 Wood Log collected!"; }
                players[pi].toastTimer = 1.6f;
                AwardXp(players[pi], 8, audio);
                audio.Play(SfxId::CoinReward, 0.5f, 1.25f);
                break;
            }
        }
        ++i;
    }

    for (size_t i = 0; i < shellCasings.size(); )
    {
        auto& sc = shellCasings[i];
        sc.life -= dt;
        if (sc.life <= 0.0f) { shellCasings.erase(shellCasings.begin() + i); continue; }
        sc.vel.y -= 16.0f * dt;
        sc.pos.x += sc.vel.x * dt; sc.pos.y += sc.vel.y * dt; sc.pos.z += sc.vel.z * dt;
        sc.rot += 11.0f * dt;
        if (sc.pos.y <= 0.04f) { sc.pos.y = 0.04f; sc.vel.y = -sc.vel.y * 0.3f; sc.vel.x *= 0.55f; sc.vel.z *= 0.55f; }
        ++i;
    }

    for (auto& mk : medkitPickups)
    {
        if (mk.collected) { mk.respawnTimer -= dt; if (mk.respawnTimer <= 0.0f) mk.collected = false; continue; }
        for (int pi = 0; pi < activePlayers; ++pi)
        {
            if (players[pi].respawnTimer > 0.0f) continue;
            if (physics::Dist2D(players[pi].pos, mk.pos) < 2.3f)
            {
                mk.collected = true; mk.respawnTimer = 60.0f;
                players[pi].medkits += 1;
                if (players[pi].hp < players[pi].maxHp)
                {
                    players[pi].hp = std::min(players[pi].maxHp, players[pi].hp + 35.0f);
                    players[pi].healFlashTimer = 0.55f;
                    players[pi].toastText = "MEDKIT PICKUP! +35 HP & +1 Medkit";
                }
                else players[pi].toastText = "+1 MEDKIT (Use in Inventory [D-Pad Up] for +50 HP)";
                players[pi].toastTimer = 2.6f;
                audio.Play(SfxId::CoinReward, 0.7f, 1.3f);
                break;
            }
        }
    }

    // v3.0: Periodic egg respawns pull a fresh species AND relocate to a brand-new concealed hiding spot (48-spot anti-repeat history)!
    for (auto& eg : eggs)
    {
        if (eg.collected && eg.respawnTimer > 0.0f)
        {
            eg.respawnTimer -= dt;
            if (eg.respawnTimer <= 0.0f)
            {
                eg.respawnTimer = 0.0f;
                std::vector<int> activeSpots;
                for (const auto& other : eggs) if (!other.collected && other.spotIndex >= 0) activeSpots.push_back(other.spotIndex);
                if (eg.spotIndex >= 0) activeSpots.push_back(eg.spotIndex);
                int newSpot = PickFreshEggSpot(activeSpots);
                const XMFLOAT2& pt = kOkcHiddenEggSpots[newSpot];
                eg.spotIndex = newSpot;
                eg.pos = { pt.x, physics::GetTerrainHeight(pt.x, pt.y), pt.y };
                eg.collected = false;
                eg.speciesIdx = DrawRandomEggSpecies();
            }
        }
    }

    for (size_t vi = 0; vi < vehicles.size(); ++vi)
    {
        auto& v = vehicles[vi];
        if (v.crashCooldown > 0.0f) v.crashCooldown = std::max(0.0f, v.crashCooldown - dt);
        if (v.smokeTimer > 0.0f) v.smokeTimer = std::max(0.0f, v.smokeTimer - dt);
        if (v.impactFxTimer > 0.0f) v.impactFxTimer = std::max(0.0f, v.impactFxTimer - dt);
        if (v.tireScreechTimer > 0.0f) v.tireScreechTimer = std::max(0.0f, v.tireScreechTimer - dt);

        // Shove & torque-arm yaw spin integration
        if (std::fabs(v.shoveVelX) + std::fabs(v.shoveVelZ) > 0.04f || std::fabs(v.angVelY) > 0.02f)
        {
            XMFLOAT3 oldV = v.pos;
            v.pos.x += v.shoveVelX * dt;
            v.pos.z += v.shoveVelZ * dt;
            v.yaw   += v.angVelY * dt;
            physics::ResolveSweptCircleVsAABBs(oldV, v.pos, 1.65f, colliders);
            float dampV = std::exp(-5.0f * dt);
            v.shoveVelX *= dampV;
            v.shoveVelZ *= dampV;
            v.angVelY   *= std::exp(-5.5f * dt);
        }

        // Progressive Vehicle HP visual feedback: 65-35% radiator steam, 35-15% dark smoke, <=15% fire -> EXPLOSION!
        float hpRatio = v.hp / std::max(1.0f, v.maxHp);
        float hx = v.pos.x + std::sin(v.yaw) * (v.halfL * 0.72f);
        float hz = v.pos.z + std::cos(v.yaw) * (v.halfL * 0.72f);
        if (v.wrecked)
        {
            v.speed = 0.0f; v.velX = 0.0f; v.velZ = 0.0f;
            if (std::fmod(totalTime + static_cast<float>(vi) * 0.31f, 0.45f) < dt)
                dustPlumes.push_back({ { hx, 1.0f, hz }, { 0.0f, 1.5f, 0.0f }, 0.85f, 1.4f });
            continue;
        }
        if (v.burnTimer > 0.0f)
        {
            v.burnTimer -= dt;
            if (std::fmod(totalTime + static_cast<float>(vi) * 0.19f, 0.14f) < dt)
            {
                impactSparks.push_back({ { hx, 1.05f, hz }, { (std::sin(totalTime * 17.0f)) * 1.8f, 3.2f, (std::cos(totalTime * 19.0f)) * 1.8f }, 0.24f, 0.35f, { 1.0f, 0.45f, 0.08f, 1.0f } });
                dustPlumes.push_back({ { hx, 1.15f, hz }, { 0.0f, 2.2f, 0.0f }, 0.90f, 1.1f });
            }
            if (v.burnTimer <= 0.0f)
            {
                v.wrecked = true;
                v.hp = 0.0f;
                v.speed = 0.0f; v.velX = 0.0f; v.velZ = 0.0f;
                if (v.driverPlayerIdx >= 0 && v.driverPlayerIdx < activePlayers)
                {
                    PlayerState& dp = players[v.driverPlayerIdx];
                    dp.drivingVehicleIdx = -1;
                    dp.hp = std::max(0.0f, dp.hp - 75.0f);
                    dp.damageFlashTimer = 0.7f;
                    dp.cameraShakeTimer = 0.65f;
                    if (dp.hp <= 0.0f) TriggerPlayerDown(dp, "VEHICLE EXPLODED! RESPAWNING...", false, audio);
                }
                v.driverPlayerIdx = -1;
                TriggerRpgExplosion({ v.pos.x, 1.0f, v.pos.z }, { 0.0f, 1.0f, 0.0f }, activePlayers, audio);
                continue;
            }
        }
        else if (hpRatio < 0.65f && std::fmod(totalTime + static_cast<float>(vi) * 0.37f, hpRatio < 0.35f ? 0.24f : 0.46f) < dt)
        {
            dustPlumes.push_back({ { hx, 1.02f, hz }, { 0.0f, hpRatio < 0.35f ? 2.0f : 1.3f, 0.0f }, hpRatio < 0.35f ? 0.78f : 0.52f, 1.1f });
        }
        if (v.steamTimer > 0.0f && !v.wrecked && std::fmod(totalTime + static_cast<float>(vi) * 0.23f, 0.12f) < dt && dustPlumes.size() < 220)
        {
            // White wispy radiator steam from the grille after >0.35 m frontal crush
            DustPlume st;
            st.pos = { hx, v.pos.y + 1.05f, hz };
            st.vel = { (std::sin(totalTime * 3.1f + vi)) * 0.3f, 1.6f, (std::cos(totalTime * 2.7f + vi)) * 0.3f };
            st.size = 0.45f; st.maxLife = 1.8f; st.life = st.maxLife;
            dustPlumes.push_back(st);
        }
        if (v.fireStage == 2 && v.burnTimer <= 0.0f && !v.wrecked && std::fmod(totalTime + static_cast<float>(vi) * 0.17f, 0.16f) < dt)
        {
            impactSparks.push_back({ { hx, v.pos.y + 1.0f, hz }, { std::sin(totalTime * 13.0f) * 0.8f, 2.4f, std::cos(totalTime * 11.0f) * 0.8f }, 0.22f, 0.35f, { 1.0f, 0.50f, 0.10f, 1.0f } });
        }

        if (v.isPolice && (v.driverPlayerIdx >= 0 || std::fabs(v.speed) > 1.0f)) v.sirenPhase += dt * 11.0f;
        if (v.driverPlayerIdx >= 0) continue;

        if (v.parked || v.waypoints.empty())
        {
            v.speed *= std::max(0.0f, 1.0f - 4.5f * dt);
            if (std::fabs(v.speed) > 0.05f)
            {
                XMFLOAT3 oldP = v.pos;
                v.pos.x += std::sin(v.yaw) * v.speed * dt;
                v.pos.z += std::cos(v.yaw) * v.speed * dt;
                physics::ResolveSweptCircleVsAABBs(oldP, v.pos, 1.65f, colliders);
            }
            continue;
        }

        // v3.3.0: Skip O(N^2) obstacle & 402-AABB checks on distant AI traffic (>145m from all players) for 60 FPS split-screen!
        bool nearPlayerVeh = false;
        for (int pi = 0; pi < activePlayers; ++pi)
            if (physics::Dist2D(v.pos, players[pi].pos) < 145.0f) { nearPlayerVeh = true; break; }

        bool obstacleAhead = false;
        if (nearPlayerVeh)
        {
            for (int pi = 0; pi < activePlayers; ++pi)
                if (physics::IsInForwardBox(v.pos, v.yaw, 9.5f, 2.2f, players[pi].pos, 1.2f)) obstacleAhead = true;
            if (!obstacleAhead)
                for (const auto& wd : wildDinos)
                    if (!wd.tamed && physics::IsInForwardBox(v.pos, v.yaw, 10.5f, 2.6f, wd.pos, 1.8f)) { obstacleAhead = true; break; }
            float avoidSteerBias = 0.0f;
            if (!obstacleAhead)
            {
                static thread_local std::vector<int> nearVeh;
                vehGrid.QueryRadius(v.pos.x, v.pos.z, 16.0f, nearVeh);
                for (int vj : nearVeh)
                {
                    if (vj < 0 || vj == static_cast<int>(vi) || vj >= static_cast<int>(vehicles.size())) continue;
                    const auto& ov = vehicles[static_cast<size_t>(vj)];
                    if (physics::IsInForwardBox(v.pos, v.yaw, 11.5f, 2.2f, ov.pos, 1.85f))
                    {
                        obstacleAhead = true;
                        float rxC = std::cos(v.yaw), rzC = -std::sin(v.yaw);
                        float side = (ov.pos.x - v.pos.x) * rxC + (ov.pos.z - v.pos.z) * rzC;
                        avoidSteerBias = (side >= 0.0f) ? -0.35f : 0.35f;
                        break;
                    }
                    XMFLOAT2 n = { 0, 0 }; float pen = 0.0f;
                    if (physics::ResolveOBBVsOBB(v.pos, v.yaw, v.halfW, v.halfL, ov.pos, ov.yaw, ov.halfW, ov.halfL, n, pen))
                    {
                        auto& ovMut = vehicles[static_cast<size_t>(vj)];
                        physics::SolveImpulseSeparation(v.pos, v.velX, v.velZ, 1.0f / std::max(GetVehTune(v.kind, v.isPolice).massKg, 800.0f),
                                                        ovMut.pos, ovMut.velX, ovMut.velZ, 1.0f / std::max(GetVehTune(ovMut.kind, ovMut.isPolice).massKg, 800.0f), n, pen, 0.09f);
                    }
                }
            }
            if (avoidSteerBias != 0.0f && v.speed > 1.0f) v.yaw += avoidSteerBias * dt;
        }

        float prevSpd = v.speed;
        float cruiseSpd = std::min(v.maxSpeed * 0.48f, 18.0f);
        float targetSpd = obstacleAhead ? 0.0f : cruiseSpd;
        v.brakingNow = obstacleAhead && (v.speed > 0.6f);
        v.speed += (targetSpd - v.speed) * std::min(1.0f, dt * (obstacleAhead ? 6.5f : 2.6f));
        // v3.3.0: NPC vehicle braking nose-dive & suspension settle (#17)
        float npcAccel = (v.speed - prevSpd) / std::max(dt, 0.005f);
        float targetPitch = std::clamp(-npcAccel * 0.0085f, -0.065f, 0.075f);
        v.bodyPitch += (targetPitch - v.bodyPitch) * std::min(1.0f, 8.0f * dt);

        const XMFLOAT2& wp = v.waypoints[v.nextWp];
        float dx = wp.x - v.pos.x, dz = wp.y - v.pos.z;
        float dist = std::sqrt(dx * dx + dz * dz);
        if (dist < 5.0f) { v.nextWp = (v.nextWp + 1) % v.waypoints.size(); }
        else
        {
            float targetYaw = std::atan2(dx, dz);
            float diff = targetYaw - v.yaw;
            while (diff > 3.14159f) diff -= 6.28318f;
            while (diff < -3.14159f) diff += 6.28318f;
            float yawStep = std::clamp(diff, -2.8f * dt, 2.8f * dt);
            v.yaw += yawStep;
            float targetSteer = std::clamp(diff * 0.85f, -0.52f, 0.52f);
            v.steerAngle += (targetSteer - v.steerAngle) * std::min(1.0f, 9.0f * dt);
            XMFLOAT3 oldP = v.pos;
            v.pos.x += std::sin(v.yaw) * v.speed * dt;
            v.pos.z += std::cos(v.yaw) * v.speed * dt;
            v.wheelSpin += (v.speed / 0.34f) * dt;
            if (nearPlayerVeh)
                physics::ResolveSweptCircleVsAABBs(oldP, v.pos, 1.65f, colliders);
        }
    }

    auto resolveMultiCapsuleDino = [&](XMFLOAT3& entityPos, float entityRad, const XMFLOAT3& dinoPos, float dinoYaw, float dinoH, float dinoSpeed, float& outImpactSpeed) -> bool {
        float bodyR = std::clamp(dinoH * 0.24f, 0.55f, 1.55f);
        float halfLen = std::clamp(dinoH * 0.42f, 0.9f, 3.0f);
        float fx = std::sin(dinoYaw), fz = std::cos(dinoYaw);
        const float offs[3] = { -halfLen * 0.72f, 0.0f, halfLen * 0.78f };
        const float rads[3] = { bodyR * 0.78f, bodyR, bodyR * 0.80f };
        bool hit = false;
        for (int s = 0; s < 3; ++s)
        {
            XMFLOAT3 seg = { dinoPos.x + fx * offs[s], dinoPos.y, dinoPos.z + fz * offs[s] };
            XMFLOAT2 nrm{};
            XMFLOAT3 dummy = seg;
            if (physics::ResolveCircleVsCircle(entityPos, entityRad, dummy, rads[s], 1.0f, 0.0f, &nrm))
            {
                hit = true;
                outImpactSpeed = std::max(outImpactSpeed, dinoSpeed);
            }
        }
        return hit;
    };

    // v3.4.0: Vertical-aware Capsule-vs-Capsule separation via pedGrid (players on roofs/bridges never tangle with street crowds!)
    static thread_local std::vector<int> nearCapPeds;
    for (int a = 0; a < activePlayers; ++a)
    {
        if (players[a].drivingVehicleIdx >= 0 || players[a].ridingDinoIdx >= 0) continue;
        physics::Capsule2D capA{ players[a].pos, 0.42f, 1.75f };
        for (int b = a + 1; b < activePlayers; ++b)
        {
            if (players[b].drivingVehicleIdx >= 0 || players[b].ridingDinoIdx >= 0) continue;
            physics::Capsule2D capB{ players[b].pos, 0.42f, 1.75f };
            if (physics::ResolveCapsuleVsCapsule(capA, players[a].velX, players[a].velZ, 0.5f, capB, players[b].velX, players[b].velZ, 0.5f, 0.08f))
            {
                players[a].pos = capA.base;
                players[b].pos = capB.base;
            }
        }
        pedGrid.QueryRadius(players[a].pos.x, players[a].pos.z, 2.2f, nearCapPeds);
        for (int idx : nearCapPeds)
        {
            if (idx < 0 || idx >= static_cast<int>(pedestrians.size())) continue;
            auto& ped = pedestrians[static_cast<size_t>(idx)];
            if (ped.state == PedState::KnockedOut) continue;
            physics::Capsule2D capPed{ ped.pos, 0.40f, 1.72f };
            if (physics::ResolveCapsuleVsCapsule(capA, players[a].velX, players[a].velZ, 0.45f, capPed, ped.velX, ped.velZ, 0.55f, 0.08f))
            {
                players[a].pos = capA.base;
                ped.pos = capPed.base;
            }
        }
    }
    for (size_t i = 0; i < pedestrians.size(); ++i)
    {
        if (pedestrians[i].state == PedState::KnockedOut) continue;
        physics::Capsule2D capI{ pedestrians[i].pos, 0.38f, 1.72f };
        pedGrid.QueryRadius(pedestrians[i].pos.x, pedestrians[i].pos.z, 1.6f, nearCapPeds);
        for (int idx : nearCapPeds)
        {
            size_t j = static_cast<size_t>(idx);
            if (j <= i || j >= pedestrians.size()) continue;
            if (pedestrians[j].state == PedState::KnockedOut) continue;
            physics::Capsule2D capJ{ pedestrians[j].pos, 0.38f, 1.72f };
            if (physics::ResolveCapsuleVsCapsule(capI, pedestrians[i].velX, pedestrians[i].velZ, 0.5f, capJ, pedestrians[j].velX, pedestrians[j].velZ, 0.5f, 0.06f))
            {
                pedestrians[i].pos = capI.base;
                pedestrians[j].pos = capJ.base;
            }
        }
    }

    for (size_t vi = 0; vi < vehicles.size(); ++vi)
    {
        auto& v = vehicles[vi];
        const float halfW = 1.02f, halfL = 2.35f;
        float absSpd = std::fabs(v.speed);

        for (int pi = 0; pi < activePlayers; ++pi)
        {
            PlayerState& p = players[pi];
            if (p.drivingVehicleIdx == static_cast<int>(vi) || p.ridingDinoIdx >= 0 || std::fabs(p.pos.y - v.pos.y) > 1.6f || p.inInstancedArena) continue;
            XMFLOAT2 nrm{};
            if (physics::ResolveCircleVsOBB(p.pos, 0.42f, v.pos, v.yaw, v.halfW, v.halfL, &nrm))
            {
                // Humans on foot CANNOT push cars (invMass=0): cancel inward human velocity cleanly!
                float vn = p.velX * nrm.x + p.velZ * nrm.y;
                if (vn < 0.0f) { p.velX -= nrm.x * vn; p.velZ -= nrm.y * vn; }
                if (absSpd >= 5.5f && p.damageFlashTimer <= 0.05f && p.respawnTimer <= 0.0f)
                {
                    float dmg = std::clamp((absSpd - 4.0f) * 3.2f, 8.0f, 45.0f);
                    p.hp -= dmg; p.timeSinceLastDamage = 0.0f; p.damageFlashTimer = 0.5f;
                    p.recoilVelX = nrm.x * std::min(14.0f, absSpd * 1.1f);
                    p.recoilVelZ = nrm.y * std::min(14.0f, absSpd * 1.1f);
                    p.cameraShakeTimer = std::max(p.cameraShakeTimer, 0.28f);
                    audio.Play(SfxId::BattleHit, 0.75f, 0.85f);
                    if (p.hp <= 0.0f) TriggerPlayerDown(p, "HIT BY TRAFFIC! RESPAWNING...", false, audio);
                }
            }
        }
        for (auto& ped : pedestrians)
        {
            if (ped.state == PedState::KnockedOut) continue;
            XMFLOAT2 nrm{};
            if (physics::ResolveCircleVsOBB(ped.pos, 0.40f, v.pos, v.yaw, halfW, halfL, &nrm))
            {
                if (absSpd >= 5.5f && ped.hitFlashTimer <= 0.05f)
                {
                    float dmg = std::clamp((absSpd - 3.5f) * 5.0f, 12.0f, 85.0f);
                    ped.hp -= dmg; ped.hitFlashTimer = 0.45f;
                    ped.velX = nrm.x * std::min(16.0f, absSpd * 1.25f);
                    ped.velZ = nrm.y * std::min(16.0f, absSpd * 1.25f);
                    SpawnBloodBurst(ped.pos, 6); audio.Play(SfxId::BattleHit, 0.7f, 0.9f);
                    if (ped.hp <= 0.0f) { ped.state = PedState::KnockedOut; ped.koTimer = 28.0f; cashPickups.push_back({ { ped.pos.x, 0.35f, ped.pos.z }, 15, false, false }); }
                    else { ped.state = PedState::Flee; ped.stateTimer = 10.0f; }
                    if (v.driverPlayerIdx >= 0 && v.driverPlayerIdx < activePlayers)
                        AddWantedHeat(players[v.driverPlayerIdx], 40.0f, audio);
                }
            }
        }
        for (size_t vj = vi + 1; vj < vehicles.size(); ++vj)
        {
            auto& v2 = vehicles[vj];
            XMFLOAT2 nrm{};
            float invA = 1.0f / std::max(0.6f, v.mass);
            float invB = 1.0f / std::max(0.6f, v2.mass);
            float invSum = invA + invB;
            if (physics::ResolveCircleVsCircle(v.pos, 1.85f, v2.pos, 1.85f, invA / invSum, invB / invSum, &nrm))
            {
                float relSpd = std::fabs(v.speed) + std::fabs(v2.speed);
                if (relSpd > 4.2f && v.crashCooldown <= 0.0f)
                {
                    v.crashCooldown = 0.50f; v2.crashCooldown = 0.50f;
                    XMFLOAT3 contact = { 0.5f * (v.pos.x + v2.pos.x), 0.78f, 0.5f * (v.pos.z + v2.pos.z) };
                    float impMag = std::clamp(relSpd * 0.55f, 3.0f, 14.0f);
                    ApplyVehiclePressurePointImpact(v,  contact, {  nrm.x * impMag,  nrm.y * impMag }, relSpd, v2.mass, audio);
                    ApplyVehiclePressurePointImpact(v2, contact, { -nrm.x * impMag, -nrm.y * impMag }, relSpd, v.mass,  audio);
                    v.velX *= 0.55f; v.velZ *= 0.55f; v.speed *= 0.55f;
                    v2.velX *= 0.55f; v2.velZ *= 0.55f; v2.speed *= 0.55f;
                }
            }
        }
        for (const auto& wd : wildDinos)
        {
            if (wd.tamed || wd.respawnTimer > 0.0f) continue;
            float imp = 0.0f;
            float dH = species[std::clamp(wd.speciesIdx, 0, (int)species.size() - 1)].targetHeight;
            // v4.5.0: ALL dinosaurs collide solidly with vehicles (zero driving through dino packs!)
            XMFLOAT3 oldV = v.pos;
            if (resolveMultiCapsuleDino(v.pos, 1.65f, wd.pos, wd.yaw, dH, wd.moveSpeed, imp))
            {
                physics::ResolveSweptCircleVsAABBs(oldV, v.pos, 1.65f, colliders);
                float relSpd = std::max(imp, absSpd);
                if (relSpd > 2.8f && v.crashCooldown <= 0.0f)
                {
                    v.crashCooldown = 0.45f;
                    XMFLOAT3 contact = { 0.5f * (v.pos.x + wd.pos.x), std::clamp(dH * 0.35f, 0.55f, 1.45f), 0.5f * (v.pos.z + wd.pos.z) };
                    float dx = v.pos.x - wd.pos.x, dz = v.pos.z - wd.pos.z;
                    float dl = std::max(0.01f, std::sqrt(dx * dx + dz * dz));
                    float dinoMass = std::clamp(dH * 0.55f, 0.7f, 4.5f);
                    float shove = std::clamp(relSpd * 0.75f, 3.5f, 15.0f);
                    ApplyVehiclePressurePointImpact(v, contact, { (dx / dl) * shove, (dz / dl) * shove }, relSpd, dinoMass, audio);
                    v.speed *= 0.52f;
                }
            }
        }
        for (int pi = 0; pi < activePlayers; ++pi)
        {
            for (const auto& d : players[pi].dinos)
            {
                if (d.isEgg || d.knockedOut || d.pos.y > 2.0f) continue;
                float dH = GetDinoEffectiveHeight(d);
                float dSpd = (players[pi].ridingDinoIdx >= 0 && &players[pi].dinos[players[pi].ridingDinoIdx] == &d) ? players[pi].moveSpeed : d.moveSpeed;
                // v4.5.0: ALL owned dinosaurs collide solidly with vehicles!
                float imp = 0.0f;
                XMFLOAT3 oldV = v.pos;
                if (resolveMultiCapsuleDino(v.pos, 1.65f, d.pos, d.yaw, dH, dSpd, imp))
                {
                    physics::ResolveSweptCircleVsAABBs(oldV, v.pos, 1.65f, colliders);
                    float relSpd = std::max(imp, absSpd);
                    if (relSpd > 2.8f && v.crashCooldown <= 0.0f)
                    {
                        v.crashCooldown = 0.45f;
                        XMFLOAT3 contact = { 0.5f * (v.pos.x + d.pos.x), std::clamp(dH * 0.35f, 0.55f, 1.45f), 0.5f * (v.pos.z + d.pos.z) };
                        float dx = v.pos.x - d.pos.x, dz = v.pos.z - d.pos.z;
                        float dl = std::max(0.01f, std::sqrt(dx * dx + dz * dz));
                        float dinoMass = std::clamp(dH * 0.55f, 0.7f, 4.5f);
                        float shove = std::clamp(relSpd * 0.78f, 3.5f, 16.0f);
                        ApplyVehiclePressurePointImpact(v, contact, { (dx / dl) * shove, (dz / dl) * shove }, relSpd, dinoMass, audio);
                        v.speed *= 0.48f;
                    }
                }
            }
        }
    }

    for (int pi = 0; pi < activePlayers; ++pi)
    {
        PlayerState& p = players[pi];
        if (p.ridingDinoIdx >= 0 || p.drivingVehicleIdx >= 0 || p.pos.y > 2.0f || p.inInstancedArena) continue;
        for (const auto& wd : wildDinos)
        {
            if (wd.tamed || wd.respawnTimer > 0.0f) continue;
            float imp = 0.0f;
            float dH = species[std::clamp(wd.speciesIdx, 0, (int)species.size() - 1)].targetHeight;
            resolveMultiCapsuleDino(p.pos, 0.42f, wd.pos, wd.yaw, dH, wd.moveSpeed, imp);
        }
        for (int oi = 0; oi < activePlayers; ++oi)
        {
            for (const auto& d : players[oi].dinos)
            {
                if (d.isEgg || d.knockedOut || d.pos.y > 2.0f) continue;
                float imp = 0.0f;
                resolveMultiCapsuleDino(p.pos, 0.42f, d.pos, d.yaw, GetDinoEffectiveHeight(d), d.moveSpeed, imp);
            }
        }
    }

    // Occasional city incidents (reported on mini-map only!)
    if (incident.active)
    {
        incident.timer -= dt;
        if (incident.timer <= 0.0f)
        {
            incident.active = false;
            incidentCooldown = 35.0f;
        }
    }
    else
    {
        incidentCooldown -= dt;
        if (incidentCooldown <= 0.0f)
        {
            incident.active = true;
            incident.timer = 40.0f;
            static int incToggle = 0;
            if ((incToggle++ & 1) == 0)
            {
                incident.label = "Traffic Jam";
                incident.pos = { 0.0f, 0.0f, -30.0f };
            }
            else
            {
                incident.label = "Storefront Smash";
                incident.pos = { -20.0f, 0.0f, 22.0f };
            }
        }
    }

    // v2.4: Dynamic Oklahoma Weather, Living Wild-Dino Ecosystem & OKC Dino Street Races
    UpdateOklahomaWeather(dt, totalTime, audio);
    UpdateWildDinoEcosystem(dt, totalTime, activePlayers, colliders, audio);
    UpdateCarnivoreHuntsAndContainment(dt, activePlayers, colliders, audio); // v4.4.0
    UpdateDinoRace(dt, activePlayers, colliders, audio);
    UpdatePokemonBattle(dt, activePlayers, audio); // v4.2.0 Pokemon-Style Dino Battle (runs while command menus are open)
}

void GameplayState::HandleMenuInput(
    PlayerState& p,
    const PlayerInputState& in,
    AudioEngine& audio,
    bool& outRequestSave,
    bool& outRequestUpdateCheck,
    bool& outRequestExit,
    bool& outRequestNewGame,
    float& inOutDaySpeed)
{
    if (in.btnB || (p.menu == MenuMode::Pause && in.btnMenu) ||
        (p.menu == MenuMode::WorldMap && in.btnView)) // v4.3.0 fix: D-Pad Left pans the map cursor instead of closing the map
    {
        if (p.menu == MenuMode::Trade) { CancelTrade(audio); return; }
        newGameConfirmArmed = false;
        if (p.menu == MenuMode::Settings || p.menu == MenuMode::Customize) { p.menu = MenuMode::Pause; p.menuCursor = 0; }
        else ResumeFromPauseMenu(p);
        audio.Play(SfxId::UiClick, 0.5f, 0.9f);
        return;
    }

    int itemCount = 1;
    if (p.menu == MenuMode::DinoCare) itemCount = 12;
    else if (p.menu == MenuMode::RaceSetup) itemCount = 4;
    else if (p.menu == MenuMode::HouseStorage) itemCount = 7;
    else if (p.menu == MenuMode::BankAtm) itemCount = 5;
    else if (p.menu == MenuMode::CarModGarage) itemCount = 7;
    else if (p.menu == MenuMode::Trade) itemCount = static_cast<int>(p.dinos.size()) + 7;
    else if (p.menu == MenuMode::Shop && p.activeShopIdx < static_cast<int>(shops.size()))
        itemCount = static_cast<int>(shops[p.activeShopIdx].items.size()) + 1; // +1 for explicit [EXIT SHOP]
    else if (p.menu == MenuMode::ArenaSetup) itemCount = 6;
    else if (p.menu == MenuMode::Pause) itemCount = (p.inInstancedArena || p.inInteriorSlot >= 0) ? 9 : 8;
    else if (p.menu == MenuMode::Settings) itemCount = 5; // + NEW GAME (RESET SAVE)
    else if (p.menu == MenuMode::Customize) itemCount = 6; // Skin, Hair, Jacket, Pants, Hat, Back
    else if (p.menu == MenuMode::Inventory) itemCount = 6 + static_cast<int>(p.dinos.size()) + 1; // items + dinos + [CLOSE]
    else if (p.menu == MenuMode::QuestBoard) itemCount = 1; // explicit [CLOSE]

    if (in.dpadUp || in.stickMenuUp)
    {
        p.menuCursor = (p.menuCursor + itemCount - 1) % itemCount;
        audio.Play(SfxId::UiClick, 0.45f, 1.1f);
    }
    if (in.dpadDown || in.stickMenuDown)
    {
        p.menuCursor = (p.menuCursor + 1) % itemCount;
        audio.Play(SfxId::UiClick, 0.45f, 0.95f);
    }
    if (p.menu == MenuMode::Inventory)
    {
        constexpr int kInvVisibleRows = 6;
        if (p.menuCursor < p.menuScroll) p.menuScroll = p.menuCursor;
        if (p.menuCursor >= p.menuScroll + kInvVisibleRows) p.menuScroll = p.menuCursor - kInvVisibleRows + 1;
        int maxScroll = std::max(0, itemCount - kInvVisibleRows);
        p.menuScroll = std::clamp(p.menuScroll, 0, maxScroll);
    }
    if ((in.dpadUp || in.stickMenuUp || in.dpadDown || in.stickMenuDown) && !(p.menu == MenuMode::Settings && p.menuCursor == 3))
        newGameConfirmArmed = false;

    // In Dino Care, LB/RB or D-Pad Left/Right switches which owned dinosaur is selected
    if (p.menu == MenuMode::Trade && trade.active)
    {
        int side = GetTradeSide(p.playerIndex);
        if (side < 0) { p.menu = MenuMode::None; return; }
        TradeOffer& off = trade.offers[side];
        if (off.dinoMask.size() != p.dinos.size()) off.dinoMask.assign(p.dinos.size(), false);
        int nDinos = static_cast<int>(p.dinos.size());
        int dir = (in.dpadRight || in.stickMenuRight) ? 1 : ((in.dpadLeft || in.stickMenuLeft) ? -1 : 0);
        auto markChanged = [&]() { trade.offers[0].ready = false; trade.offers[1].ready = false; audio.Play(SfxId::UiClick, 0.5f, 1.08f); };
        if (dir != 0)
        {
            if (p.menuCursor == nDinos + 0) { off.coins = std::clamp(off.coins + dir * 25, 0, p.coins); markChanged(); }
            else if (p.menuCursor == nDinos + 1) { off.medkits = std::clamp(off.medkits + dir, 0, p.medkits); markChanged(); }
            else if (p.menuCursor == nDinos + 2) { off.treats = std::clamp(off.treats + dir, 0, p.treats); markChanged(); }
            else if (p.menuCursor == nDinos + 3) { off.wood = std::clamp(off.wood + dir * 5, 0, p.wood); markChanged(); }
            else if (p.menuCursor == nDinos + 4) { off.minerals = std::clamp(off.minerals + dir * 5, 0, p.minerals); markChanged(); }
            return;
        }
        if (in.btnA)
        {
            if (p.menuCursor >= 0 && p.menuCursor < nDinos) { off.dinoMask[p.menuCursor] = !off.dinoMask[p.menuCursor]; markChanged(); }
            else if (p.menuCursor == nDinos + 5) { off.ready = !off.ready; audio.Play(SfxId::UiClick, 0.65f, off.ready ? 1.25f : 0.85f); if (trade.offers[0].ready && trade.offers[1].ready) ExecuteTrade(audio); }
            else if (p.menuCursor == nDinos + 6) CancelTrade(audio);
        }
        return;
    }

    if (p.menu == MenuMode::RaceSetup)
    {
        if (in.btnA) { int c = p.menuCursor; p.menu = MenuMode::None; p.menuCursor = 0; if (c >= 0 && c <= 2) StartDinoRace(c, p.playerIndex, lastActivePlayers, audio); else audio.Play(SfxId::UiClick, 0.5f, 0.9f); }
        return;
    }

    if (p.menu == MenuMode::CarModGarage && p.drivingVehicleIdx >= 0 && p.drivingVehicleIdx < static_cast<int>(vehicles.size()))
    {
        auto& v = vehicles[p.drivingVehicleIdx];
        if (in.btnA)
        {
            static const XMFLOAT4 kPaints[8] = {
                { 0.92f, 0.14f, 0.16f, 1.0f }, { 0.08f, 0.44f, 0.95f, 1.0f }, { 0.96f, 0.56f, 0.06f, 1.0f },
                { 0.12f, 0.72f, 0.36f, 1.0f }, { 0.92f, 0.92f, 0.94f, 1.0f }, { 0.12f, 0.13f, 0.15f, 1.0f },
                { 0.62f, 0.16f, 0.86f, 1.0f }, { 0.92f, 0.78f, 0.22f, 1.0f }
            };
            if (p.menuCursor == 0 && v.engineTier < 3) {
                int cost = (v.engineTier + 1) * 400;
                if (p.coins >= cost) { p.coins -= cost; ++v.engineTier; v.maxSpeed *= 1.12f; v.mass *= 1.08f; p.toastText = "ENGINE TIER " + std::to_string(v.engineTier) + " INSTALLED! (+Speed & Torque)"; audio.Play(SfxId::CoinReward, 0.7f, 1.15f); }
                else p.toastText = "Need " + std::to_string(cost) + " Coins for Engine Upgrade!";
                p.toastTimer = 3.0f;
            } else if (p.menuCursor == 1 && v.turboTier < 3) {
                int cost = (v.turboTier + 1) * 350;
                if (p.coins >= cost) { p.coins -= cost; ++v.turboTier; v.accelRate *= 1.15f; p.toastText = "TURBO TIER " + std::to_string(v.turboTier) + " INSTALLED! (+Acceleration)"; audio.Play(SfxId::CoinReward, 0.7f, 1.2f); }
                else p.toastText = "Need " + std::to_string(cost) + " Coins for Turbo Upgrade!";
                p.toastTimer = 3.0f;
            } else if (p.menuCursor == 2 && v.armorTier < 3) {
                int cost = (v.armorTier + 1) * 400;
                if (p.coins >= cost) { p.coins -= cost; ++v.armorTier; v.maxHp += 40.0f; v.hp = v.maxHp; p.toastText = "ARMOR PLATING TIER " + std::to_string(v.armorTier) + " INSTALLED! (+40 Max HP)"; audio.Play(SfxId::CoinReward, 0.7f, 1.05f); }
                else p.toastText = "Need " + std::to_string(cost) + " Coins for Armor Plating!";
                p.toastTimer = 3.0f;
            } else if (p.menuCursor == 3 && v.tireTier < 3) {
                int cost = (v.tireTier + 1) * 300;
                if (p.coins >= cost) { p.coins -= cost; ++v.tireTier; v.turnRate *= 1.10f; p.toastText = "SPORT TIRES TIER " + std::to_string(v.tireTier) + " INSTALLED! (+Grip & Drift Control)"; audio.Play(SfxId::CoinReward, 0.7f, 1.12f); }
                else p.toastText = "Need " + std::to_string(cost) + " Coins for Sport Tires!";
                p.toastTimer = 3.0f;
            } else if (p.menuCursor == 4) {
                if (p.coins >= 150) { p.coins -= 150; v.paintIdx = (v.paintIdx + 1) % 8; v.tint = kPaints[v.paintIdx]; p.toastText = "CUSTOM METALLIC PAINT APPLIED!"; audio.Play(SfxId::CoinReward, 0.65f, 1.15f); }
                else p.toastText = "Need 150 Coins for Custom Paint!";
                p.toastTimer = 2.6f;
            } else if (p.menuCursor == 5) {
                if (p.coins >= 120) { p.coins -= 120; v.hp = v.maxHp; v.impactCount = 0; v.onFire = false; v.wrecked = false; p.toastText = "FULL BODY & ENGINE REPAIR COMPLETE (0 Dents)!"; audio.Play(SfxId::CoinReward, 0.7f, 1.1f); }
                else p.toastText = "Need 120 Coins for Full Repair!";
                p.toastTimer = 2.6f;
            } else if (p.menuCursor == 6) {
                p.menu = MenuMode::None;
            }
        }
        return;
    }
    if (p.menu == MenuMode::BankAtm)
    {
        if (in.btnA)
        {
            if (p.menuCursor == 0) // Deposit 50C
            {
                int mv = std::min(50, p.coins);
                if (mv > 0) { p.coins -= mv; p.bankBalance += mv; p.toastText = "DEPOSITED " + std::to_string(mv) + "C INTO OKC BANK"; audio.Play(SfxId::CoinReward, 0.6f, 1.15f); }
                else { p.toastText = "No cash in wallet to deposit!"; audio.Play(SfxId::UiClick, 0.5f, 0.8f); }
                p.toastTimer = 2.2f;
            }
            else if (p.menuCursor == 1) // Deposit All
            {
                if (p.coins > 0) { int mv = p.coins; p.coins = 0; p.bankBalance += mv; p.toastText = "DEPOSITED ALL " + std::to_string(mv) + "C INTO OKC BANK"; audio.Play(SfxId::CoinReward, 0.65f, 1.18f); }
                else { p.toastText = "Wallet is empty!"; audio.Play(SfxId::UiClick, 0.5f, 0.8f); }
                p.toastTimer = 2.2f;
            }
            else if (p.menuCursor == 2) // Withdraw 50C (strictly from p.bankBalance!)
            {
                int mv = std::min(50, p.bankBalance);
                if (mv > 0) { p.bankBalance -= mv; p.coins += mv; p.toastText = "WITHDREW " + std::to_string(mv) + "C FROM OKC BANK"; audio.Play(SfxId::CoinReward, 0.6f, 0.95f); }
                else { p.toastText = "INSUFFICIENT BANK BALANCE (0C)!"; audio.Play(SfxId::UiClick, 0.5f, 0.72f); }
                p.toastTimer = 2.2f;
            }
            else if (p.menuCursor == 3) // Withdraw All (strictly from p.bankBalance!)
            {
                if (p.bankBalance > 0) { int mv = p.bankBalance; p.bankBalance = 0; p.coins += mv; p.toastText = "WITHDREW ALL " + std::to_string(mv) + "C FROM OKC BANK"; audio.Play(SfxId::CoinReward, 0.65f, 0.98f); }
                else { p.toastText = "INSUFFICIENT BANK BALANCE (0C)!"; audio.Play(SfxId::UiClick, 0.5f, 0.72f); }
                p.toastTimer = 2.2f;
            }
            else if (p.menuCursor == 4) { p.menu = MenuMode::None; p.menuCursor = 0; audio.Play(SfxId::UiClick, 0.5f, 0.9f); }
        }
        return;
    }

    if (p.menu == MenuMode::HouseStorage && p.activeHouseIdx >= 0 && p.activeHouseIdx < static_cast<int>(houses.size()))
    {
        auto& h = houses[p.activeHouseIdx];
        int dir = (in.dpadRight || in.stickMenuRight) ? 1 : ((in.dpadLeft || in.stickMenuLeft) ? -1 : 0);
        auto xfer = [&](int& pVal, int& hVal, int step) {
            if (dir > 0) { int mv = std::min(step, pVal); pVal -= mv; hVal += mv; }
            else if (dir < 0) { int mv = std::min(step, hVal); hVal -= mv; pVal += mv; }
            audio.Play(SfxId::UiClick, 0.5f, dir > 0 ? 1.15f : 0.92f);
        };
        if (dir != 0)
        {
            if (p.menuCursor == 0) xfer(p.coins, h.storedCoins, 50);
            else if (p.menuCursor == 1) xfer(p.medkits, h.storedMedkits, 1);
            else if (p.menuCursor == 2) xfer(p.treats, h.storedTreats, 1);
            else if (p.menuCursor == 3) xfer(p.wood, h.storedWood, 5);
            else if (p.menuCursor == 4) xfer(p.minerals, h.storedMinerals, 5);
            return;
        }
        if (in.btnA)
        {
            if (p.menuCursor == 5)
            {
                p.hp = p.maxHp; p.stamina = 100.0f; p.healFlashTimer = 0.55f;
                if (!p.dinos.empty()) { auto& ad = p.dinos[std::clamp(p.activeDinoIdx, 0, static_cast<int>(p.dinos.size()) - 1)]; if (!ad.knockedOut) { ad.hp = ad.maxHp; ad.stamina = ad.maxStamina; ad.rest = 100.0f; } }
                p.toastText = "RESTED AT " + h.name + "! Full HP & Stamina!"; p.toastTimer = 3.2f;
                audio.Play(SfxId::EggHatch, 0.7f, 1.1f);
            }
            else if (p.menuCursor == 6) { p.menu = MenuMode::None; p.menuCursor = 0; audio.Play(SfxId::UiClick, 0.5f, 0.9f); }
        }
        return;
    }

    if (p.menu == MenuMode::DinoCare && !p.dinos.empty())
    {
        if (in.dpadLeft || in.btnLB)
        {
            p.activeDinoIdx = (p.activeDinoIdx + static_cast<int>(p.dinos.size()) - 1) % static_cast<int>(p.dinos.size());
            audio.Play(SfxId::UiClick, 0.5f, 1.0f);
        }
        if (in.dpadRight || in.btnRB)
        {
            p.activeDinoIdx = (p.activeDinoIdx + 1) % static_cast<int>(p.dinos.size());
            audio.Play(SfxId::UiClick, 0.5f, 1.0f);
        }
    }

    // Left/Right adjusts ArenaSetup options (Mode, Opponent, NPC Fighters 1..6) smoothly!
    if (p.menu == MenuMode::ArenaSetup && (in.dpadLeft || in.dpadRight || in.stickMenuLeft || in.stickMenuRight))
    {
        int dir = (in.dpadRight || in.stickMenuRight) ? 1 : -1;
        if (p.menuCursor == 0) p.arenaBattleType = (p.arenaBattleType + dir + 3) % 3;
        else if (p.menuCursor == 1 && !species.empty()) p.arenaNpcSpeciesIdx = (p.arenaNpcSpeciesIdx + dir + static_cast<int>(species.size())) % static_cast<int>(species.size());
        else if (p.menuCursor == 2) p.arenaNpcCount = std::clamp(p.arenaNpcCount + dir, 1, 6);
        else if (p.menuCursor == 3) p.arenaDifficulty = (p.arenaDifficulty + dir + 4) % 4;
        audio.Play(SfxId::UiClick, 0.5f, 1.05f);
    }

    // Left/Right adjusts per-player Character Customization live!
    if (p.menu == MenuMode::Customize && (in.dpadLeft || in.dpadRight || in.stickMenuLeft || in.stickMenuRight))
    {
        int dir = (in.dpadRight || in.stickMenuRight) ? 1 : -1;
        if (p.menuCursor == 0) p.skinIdx   = (p.skinIdx   + dir + 6)  % 6;
        else if (p.menuCursor == 1) p.hairIdx   = (p.hairIdx   + dir + 7)  % 7;
        else if (p.menuCursor == 2) p.jacketIdx = (p.jacketIdx + dir + 10) % 10;
        else if (p.menuCursor == 3) p.pantsIdx  = (p.pantsIdx  + dir + 8)  % 8;
        else if (p.menuCursor == 4) p.hatStyle  = (p.hatStyle  + dir + 4)  % 4;
        audio.Play(SfxId::UiClick, 0.5f, 1.08f);
    }

    if (p.menu == MenuMode::WorldMap)
    {
        if (in.btnY) { p.worldMapFullScreen = !p.worldMapFullScreen; audio.Play(SfxId::UiClick, 0.55f, 1.15f); }
        float dtApprox = 1.0f / 60.0f;
        float panSpeed = (620.0f / std::max(0.5f, p.mapZoom)) * dtApprox;
        float dxIn = in.moveX + (in.dpadRight ? 0.85f : 0.0f) - (in.dpadLeft ? 0.85f : 0.0f);
        float dzIn = in.moveZ + (in.dpadDown ? 0.85f : 0.0f) - (in.dpadUp ? 0.85f : 0.0f);
        p.mapPanX = std::clamp(p.mapPanX + dxIn * panSpeed, -1100.0f, 1100.0f);
        p.mapPanZ = std::clamp(p.mapPanZ + dzIn * panSpeed, -1100.0f, 1100.0f);
        if (in.holdRT) p.mapZoom = std::clamp(p.mapZoom + 1.6f * dtApprox, 0.75f, 3.5f);
        if (in.holdLT) p.mapZoom = std::clamp(p.mapZoom - 1.6f * dtApprox, 0.75f, 3.5f);
        if (in.btnA)
        {
            if (p.hasCustomWaypoint && std::fabs(p.customWaypoint.x - p.mapPanX) < 28.0f && std::fabs(p.customWaypoint.z - p.mapPanZ) < 28.0f)
            {
                p.hasCustomWaypoint = false; p.toastText = "GPS Waypoint Cleared"; p.toastTimer = 2.0f;
                audio.Play(SfxId::UiClick, 0.5f, 0.85f);
            }
            else
            {
                p.hasCustomWaypoint = true; p.customWaypoint = { p.mapPanX, physics::GetSurfaceHeight(p.mapPanX, p.mapPanZ, 0.0f), p.mapPanZ };
                p.toastText = "GPS Waypoint Set! (Press X to Teleport)"; p.toastTimer = 2.6f;
                audio.Play(SfxId::CoinReward, 0.6f, 1.2f);
            }
        }
        // v4.3.0 fix: [X] Safe Teleport to the CURRENT map cursor (never a stale previous waypoint);
        // the waypoint is moved to that cursor so the GPS pin matches where you land.
        if (in.btnX)
        {
            float tx = p.mapPanX;
            float tz = p.mapPanZ;
            p.hasCustomWaypoint = true;
            p.customWaypoint = { tx, physics::GetSurfaceHeight(tx, tz, 0.0f), tz };
            tx = std::clamp(tx, -1080.0f, 1080.0f);
            tz = std::clamp(tz, -1080.0f, 1080.0f);
            if (p.pkInBattle) ForfeitPokemonBattle(p, audio); // ends the match cleanly for 2P-4P opponents
            else if (p.inInstancedArena) ExitInstancedArena(p);
            if (p.inInteriorSlot >= 0) ExitInterior(p, audio);
            XMFLOAT3 targetPos = { tx, physics::GetSurfaceHeight(tx, tz, 0.0f), tz };
            std::vector<XMFLOAT3> emptyC; std::vector<float> emptyR;
            XMFLOAT3 safePos = physics::FindSafeClearanceSpot(targetPos, p.yaw, p.drivingVehicleIdx >= 0 ? 2.4f : 0.75f, cachedColliders, &bldGrid, emptyC, emptyR);
            safePos.y = physics::GetSurfaceHeight(safePos.x, safePos.z, 0.0f);
            if (p.drivingVehicleIdx >= 0 && p.drivingVehicleIdx < static_cast<int>(vehicles.size()))
            {
                auto& v = vehicles[static_cast<size_t>(p.drivingVehicleIdx)];
                v.pos = safePos;
                v.velX = 0.0f; v.velZ = 0.0f; v.speed = 0.0f;
                p.pos = safePos;
            }
            else
            {
                p.pos = safePos;
            }
            p.velY = 0.0f;
            p.isFlying = false;
            // Active riding/companion dino automatically follows p.pos cleanly on next frame
            p.respawnFadeAlpha = 0.65f;
            p.menu = MenuMode::None;
            p.toastText = "TELEPORTED TO " + GetOkcDistrictName(safePos.x, safePos.z) + "!";
            p.toastTimer = 3.0f;
            audio.Play(SfxId::CoinReward, 0.75f, 1.35f);
            return;
        }
        return;
    }

    if (!in.btnA) return;

    if (p.menu == MenuMode::Inventory || p.menu == MenuMode::QuestBoard)
    {
        if (p.menu == MenuMode::Inventory && p.menuCursor == 3)
        {
            if (p.medkits > 0)
            {
                if (p.hp >= p.maxHp - 0.5f) { p.toastText = "Health is already full!"; p.toastTimer = 2.0f; }
                else
                {
                    p.medkits -= 1;
                    p.hp = std::min(p.maxHp, p.hp + 50.0f);
                    p.healFlashTimer = 0.65f;
                    p.toastText = "USED MEDKIT! (+50 HP)";
                    p.toastTimer = 2.6f;
                    audio.Play(SfxId::CoinReward, 0.75f, 1.35f);
                }
            }
            else { p.toastText = "No Medkits! Buy at Dino Mart or find green Medkit pickups!"; p.toastTimer = 2.6f; }
            return;
        }
        if (p.menu == MenuMode::Inventory && p.menuCursor < itemCount - 1)
            return;
        p.menu = MenuMode::None;
        p.menuCursor = 0;
        p.menuScroll = 0;
        audio.Play(SfxId::UiClick, 0.5f, 0.9f);
        return;
    }

    if (p.menu == MenuMode::DinoCare && !p.dinos.empty())
    {
        OwnedDino& d = p.dinos[std::clamp(p.activeDinoIdx, 0, static_cast<int>(p.dinos.size()) - 1)];
        if (d.isEgg)
        {
            d.isEgg = false;
            d.hatchTimer = 0.0f;
            p.toastText = species[d.speciesIdx].name + " Hatched!";
            p.toastTimer = 4.0f;
            audio.Play(SfxId::EggHatch, 0.8f, 1.0f);
            AdvanceQuest(p, "care_dino", 1, audio);
            AdvanceCareer(p, "care_or_ride", 1, audio);
            return;
        }
        switch (p.menuCursor)
        {
        case 0: // Feed (+Hunger +HP!)
            if (d.knockedOut) { p.toastText = "Dino is KNOCKED OUT! Use [REVIVE] below first!"; p.toastTimer = 2.8f; break; }
            if (p.treats > 0)
            {
                p.treats -= 1;
                d.hunger = std::min(100.0f, d.hunger + 35.0f);
                d.hp = std::min(d.maxHp, d.hp + 35.0f);
                d.stamina = std::min(d.maxStamina, d.stamina + 30.0f);
                AwardDinoXp(p, d, 45, audio);
                p.toastText = "Fed " + species[d.speciesIdx].name + " (+35 HP, +" + std::to_string(ScaleDinoGrowthXp(45)) + " XP)";
                p.toastTimer = 3.0f;
                AdvanceQuest(p, "care_dino", 1, audio);
                AdvanceCareer(p, "care_or_ride", 1, audio);
                audio.Play(SfxId::CoinReward, 0.55f, 1.1f);
            }
            else { p.toastText = "No Dino Treats! Buy at Dino Mart"; p.toastTimer = 3.0f; }
            break;
        case 1: // Rest (+Rest +Stamina +HP!)
            if (d.knockedOut) { p.toastText = "Dino is KNOCKED OUT! Pay coin fee to REVIVE first!"; p.toastTimer = 2.8f; break; }
            d.rest = 100.0f; d.stamina = d.maxStamina;
            d.hp = std::min(d.maxHp, d.hp + d.maxHp * 0.30f);
            p.toastText = species[d.speciesIdx].name + " rested (+100% Rest & +30% HP)";
            p.toastTimer = 3.0f;
            AdvanceQuest(p, "care_dino", 1, audio);
            audio.Play(SfxId::UiClick, 0.5f, 0.85f);
            break;
        case 2: // Heal OR Paid Revive when knocked out!
            if (d.knockedOut)
            {
                int cost = GetDinoReviveCost(d);
                if (p.coins >= cost)
                {
                    p.coins -= cost; d.knockedOut = false; d.hp = d.maxHp; d.stamina = d.maxStamina;
                    d.pos = { p.pos.x + 3.0f, p.pos.y, p.pos.z + 2.0f };
                    p.healFlashTimer = 0.55f;
                    p.toastText = "REVIVED " + species[d.speciesIdx].name + " (-" + std::to_string(cost) + " Coins)!";
                    p.toastTimer = 3.5f;
                    audio.Play(SfxId::EggHatch, 0.75f, 1.2f);
                }
                else
                {
                    p.toastText = "Need " + std::to_string(cost) + " Coins to revive " + species[d.speciesIdx].name + "!";
                    p.toastTimer = 3.5f;
                    audio.Play(SfxId::UiClick, 0.45f, 0.65f);
                }
            }
            else if (p.medkits > 0)
            {
                p.medkits -= 1; d.hp = d.maxHp;
                p.toastText = species[d.speciesIdx].name + " fully healed!";
                p.toastTimer = 3.0f;
                audio.Play(SfxId::EggHatch, 0.6f, 1.15f);
            }
            else { p.toastText = "No Medkits! Buy at Dino Mart"; p.toastTimer = 3.0f; }
            break;
        case 3: // Pet
            AwardDinoXp(p, d, 25, audio);
            p.toastText = "Petted " + species[d.speciesIdx].name + " (+" + std::to_string(ScaleDinoGrowthXp(25)) + " XP)";
            p.toastTimer = 3.0f;
            AdvanceQuest(p, "care_dino", 1, audio);
            audio.Play(SfxId::DinoRoar, 0.5f, species[d.speciesIdx].roarPitch * 1.15f);
            break;
        case 4: // UPGRADE SPEED (COINS)
        {
            int cost = GetDinoAttrUpgradeCost(d.speedLv);
            if (d.speedLv >= 5) { p.toastText = "SPEED ALREADY MAX (LV 5/5)!"; p.toastTimer = 2.5f; }
            else if (p.coins < cost) { p.toastText = "Need " + std::to_string(cost) + " Coins for Speed Lv " + std::to_string(d.speedLv + 1) + "!"; p.toastTimer = 3.0f; }
            else { p.coins -= cost; d.speedLv++; p.toastText = "SPEED UPGRADED TO LV " + std::to_string(d.speedLv) + "/5!"; p.toastTimer = 3.2f; audio.Play(SfxId::MineralStrike, 0.75f, 1.25f); }
            break;
        }
        case 5: // UPGRADE HEALTH (COINS)
        {
            int cost = GetDinoAttrUpgradeCost(d.hpLv);
            if (d.hpLv >= 5) { p.toastText = "HEALTH ALREADY MAX (LV 5/5)!"; p.toastTimer = 2.5f; }
            else if (p.coins < cost) { p.toastText = "Need " + std::to_string(cost) + " Coins for Health Lv " + std::to_string(d.hpLv + 1) + "!"; p.toastTimer = 3.0f; }
            else { p.coins -= cost; d.hpLv++; float oldM = d.maxHp; d.maxHp = species[d.speciesIdx].baseHp * (0.55f + 0.35f * d.stage) * GetDinoHpMult(d); d.hp = std::min(d.maxHp, d.hp + std::max(25.0f, d.maxHp - oldM)); p.toastText = "HEALTH UPGRADED TO LV " + std::to_string(d.hpLv) + "/5!"; p.toastTimer = 3.2f; audio.Play(SfxId::MineralStrike, 0.75f, 1.25f); }
            break;
        }
        case 6: // UPGRADE ATTACK (COINS)
        {
            int cost = GetDinoAttrUpgradeCost(d.attackLv);
            if (d.attackLv >= 5) { p.toastText = "ATTACK ALREADY MAX (LV 5/5)!"; p.toastTimer = 2.5f; }
            else if (p.coins < cost) { p.toastText = "Need " + std::to_string(cost) + " Coins for Attack Lv " + std::to_string(d.attackLv + 1) + "!"; p.toastTimer = 3.0f; }
            else { p.coins -= cost; d.attackLv++; p.toastText = "ATTACK UPGRADED TO LV " + std::to_string(d.attackLv) + "/5!"; p.toastTimer = 3.2f; audio.Play(SfxId::MineralStrike, 0.75f, 1.25f); }
            break;
        }
        case 7: // UPGRADE STAMINA (COINS)
        {
            int cost = GetDinoAttrUpgradeCost(d.staminaLv);
            if (d.staminaLv >= 5) { p.toastText = "STAMINA ALREADY MAX (LV 5/5)!"; p.toastTimer = 2.5f; }
            else if (p.coins < cost) { p.toastText = "Need " + std::to_string(cost) + " Coins for Stamina Lv " + std::to_string(d.staminaLv + 1) + "!"; p.toastTimer = 3.0f; }
            else { p.coins -= cost; d.staminaLv++; d.maxStamina = 100.0f * GetDinoStaminaMult(d); d.stamina = d.maxStamina; p.toastText = "STAMINA UPGRADED TO LV " + std::to_string(d.staminaLv) + "/5!"; p.toastTimer = 3.2f; audio.Play(SfxId::MineralStrike, 0.75f, 1.25f); }
            break;
        }
        case 8: // UPGRADE ARMOR TIER 1..5 (COINS)
        {
            int cost = GetDinoArmorUpgradeCost(d.armorTier);
            if (d.armorTier >= 5) { p.toastText = "APEX GOLD ARMOR ALREADY MAX!"; p.toastTimer = 2.5f; }
            else if (p.coins < cost) { p.toastText = "Need " + std::to_string(cost) + " Coins for " + std::string(GetArmorTierName(d.armorTier + 1)) + " Armor!"; p.toastTimer = 3.0f; }
            else { p.coins -= cost; d.armorTier++; float oldM = d.maxHp; d.maxHp = species[d.speciesIdx].baseHp * (0.55f + 0.35f * d.stage) * GetDinoHpMult(d); d.hp = std::min(d.maxHp, d.hp + std::max(30.0f, d.maxHp - oldM)); p.toastText = std::string("FORGED ") + GetArmorTierName(d.armorTier) + " ARMOR!"; p.toastTimer = 3.5f; audio.Play(SfxId::MineralStrike, 0.85f, 1.35f); }
            break;
        }
        case 9:
            d.following = !d.following;
            if (d.following) d.pos = { p.pos.x - std::sin(p.yaw) * 4.5f, 0.0f, p.pos.z - std::cos(p.yaw) * 4.5f };
            p.toastText = d.following ? "Dino Following (Calm)" : "Dino Staying Put"; p.toastTimer = 2.5f;
            audio.Play(SfxId::UiClick, 0.5f, 1.0f);
            break;
        case 10:
        {
            if (lastActivePlayers < 2)
            {
                p.toastText = "Multiplayer required to trade (connect P2 controller)!";
                p.toastTimer = 3.0f;
                audio.Play(SfxId::UiClick, 0.5f, 0.7f);
            }
            else if (p.arenaActive || race.active)
            {
                p.toastText = "Finish match before trading!";
                p.toastTimer = 2.5f;
            }
            else
            {
                int partner = (p.playerIndex + 1) % lastActivePlayers;
                StartTrade(p.playerIndex, partner, audio);
            }
            break;
        }
        case 11:
            p.menu = MenuMode::None; p.menuCursor = 0; audio.Play(SfxId::UiClick, 0.5f, 0.9f);
            break;
        }
    }
    else if (p.menu == MenuMode::Shop && p.activeShopIdx < static_cast<int>(shops.size()))
    {
        const auto& shop = shops[p.activeShopIdx];
        if (p.menuCursor == static_cast<int>(shop.items.size()))
        {
            p.menu = MenuMode::None;
            p.menuCursor = 0;
            audio.Play(SfxId::UiClick, 0.5f, 0.9f);
        }
        else if (p.menuCursor >= 0 && p.menuCursor < static_cast<int>(shop.items.size()))
        {
            const auto& it = shop.items[p.menuCursor];
            if (it.kind == "sell_wood")
            {
                if (p.wood >= it.qty) { p.wood -= it.qty; p.coins += it.qty * 12; p.toastText = "Sold " + std::to_string(it.qty) + " Wood (+" + std::to_string(it.qty * 12) + "C)"; p.toastTimer = 2.5f; audio.Play(SfxId::CoinReward, 0.7f, 1.1f); }
                else { p.toastText = "Need " + std::to_string(it.qty) + " Wood to sell!"; p.toastTimer = 2.0f; }
            }
            else if (it.kind == "sell_mineral")
            {
                if (p.minerals >= it.qty) { p.minerals -= it.qty; p.coins += it.qty * 20; p.toastText = "Sold " + std::to_string(it.qty) + " Minerals (+" + std::to_string(it.qty * 20) + "C)"; p.toastTimer = 2.5f; audio.Play(SfxId::CoinReward, 0.7f, 1.1f); }
                else { p.toastText = "Need " + std::to_string(it.qty) + " Minerals to sell!"; p.toastTimer = 2.0f; }
            }
            else if (p.coins >= it.price)
            {
                p.coins -= it.price;
                if (it.kind == "treat") p.treats += it.qty;
                else if (it.kind == "heal") p.medkits += it.qty;
                else if (it.kind == "rope") p.ropes += it.qty;
                else if (it.kind == "ammo") p.tranqAmmo += it.qty;
                else if (it.kind == "saddle") p.saddles += it.qty;
                else if (it.kind == "armor_1") p.armorTokens[0] += it.qty;
                else if (it.kind == "armor_2") p.armorTokens[1] += it.qty;
                else if (it.kind == "armor_3") p.armorTokens[2] += it.qty;
                else if (it.kind == "axe_up") p.axeTier += 1;
                else if (it.kind == "pick_up") p.pickTier += 1;
                else if (it.kind == "wood") p.wood += it.qty;
                else if (it.kind == "mineral") p.minerals += it.qty;
                else if (it.kind == "wpn_sword")   { p.ownedWeaponsMask |= (1u << static_cast<int>(ToolSlot::Sword)); p.equippedTool = ToolSlot::Sword; }
                else if (it.kind == "wpn_pistol")  { p.ownedWeaponsMask |= (1u << static_cast<int>(ToolSlot::Pistol)); p.equippedTool = ToolSlot::Pistol; }
                else if (it.kind == "wpn_shotgun") { p.ownedWeaponsMask |= (1u << static_cast<int>(ToolSlot::Shotgun)); p.equippedTool = ToolSlot::Shotgun; }
                else if (it.kind == "wpn_rifle")   { p.ownedWeaponsMask |= (1u << static_cast<int>(ToolSlot::AssaultRifle)); p.equippedTool = ToolSlot::AssaultRifle; }
                else if (it.kind == "wpn_sniper")  { p.ownedWeaponsMask |= (1u << static_cast<int>(ToolSlot::SniperRifle)); p.equippedTool = ToolSlot::SniperRifle; }
                else if (it.kind == "wpn_rocket")  { p.ownedWeaponsMask |= (1u << static_cast<int>(ToolSlot::RocketLauncher)); p.equippedTool = ToolSlot::RocketLauncher; }
                p.toastText = "Bought " + it.name;
                p.toastTimer = 3.0f;
                audio.Play(SfxId::CoinReward, 0.7f, 1.05f);
            }
            else
            {
                p.toastText = "Need " + std::to_string(it.price) + " Coins!";
                p.toastTimer = 2.5f;
                audio.Play(SfxId::UiClick, 0.4f, 0.7f);
            }
        }
    }
    else if (p.menu == MenuMode::ArenaSetup)
    {
        if (p.menuCursor == 0) p.arenaBattleType = (p.arenaBattleType + 1) % 3;
        else if (p.menuCursor == 1) p.arenaNpcSpeciesIdx = (p.arenaNpcSpeciesIdx + 1) % static_cast<int>(species.size());
        else if (p.menuCursor == 2) p.arenaNpcCount = (p.arenaNpcCount % 6) + 1;
        else if (p.menuCursor == 3) p.arenaDifficulty = (p.arenaDifficulty + 1) % 4;
        else if (p.menuCursor == 4)
        {
            StartOrJoinInstancedArena(p, MAX_LOCAL_PLAYERS, audio);
            return;
        }
        else if (p.menuCursor == 5)
        {
            p.menu = MenuMode::None;
            return;
        }
        if (false)
        {
            if (false)
            {
                // LOCAL PVP: spawn ZERO NPC opponents. Only participating human players fight.
                p.arenaNpcHp = 0.0f;
                p.arenaNpcMaxHp = 0.0f;
                p.hp = p.maxHp;
                int joined = 0;
                for (int oi = 0; oi < MAX_LOCAL_PLAYERS; ++oi)
                {
                    PlayerState& o = players[oi];
                    if (&o == &p) continue;
                    if (!o.inArenaZone) continue;
                    o.arenaActive = true;
                    o.arenaBattleType = 1;
                    o.hp = o.maxHp;
                    if (o.menu == MenuMode::ArenaSetup) o.menu = MenuMode::None;
                    ++joined;
                }
                p.toastText = (joined > 0)
                    ? "LOCAL PVP STARTED! Fight the other players with RT!"
                    : "LOCAL PVP: waiting for another player to enter the Arena!";
            }
            else
            {
                // VS NPC (0) and MIXED PLAYERS + NPCS (2): spawn visible NPC ~11m in front of player inside the ring!
                int npcSp = std::clamp(p.arenaNpcSpeciesIdx, 0, std::max(0, (int)species.size() - 1));
                p.arenaNpcMaxHp = species.empty() ? 220.0f : species[npcSp].baseHp * 1.15f;
                p.arenaNpcHp = p.arenaNpcMaxHp;
                float spawnX = p.pos.x + std::sin(p.yaw) * 11.0f;
                float spawnZ = p.pos.z + std::cos(p.yaw) * 11.0f;
                float dxC = spawnX - arenaCenter.x, dzC = spawnZ - arenaCenter.z;
                float dC = std::sqrt(dxC * dxC + dzC * dzC);
                float maxR = std::max(4.0f, arenaRadius - 5.0f);
                if (dC > maxR) { spawnX = arenaCenter.x + (dxC / dC) * maxR; spawnZ = arenaCenter.z + (dzC / dC) * maxR; }
                p.arenaNpcPos = { spawnX, 0.0f, spawnZ };
                p.arenaNpcAttackTimer = 1.6f;
                // Spawn 1..6 selectable NPC dinosaur fighters arranged cleanly inside the Colosseum ring!
                int cnt = std::clamp(p.arenaNpcCount, 1, 6);
                for (int ni = 0; ni < cnt; ++ni)
                {
                    ArenaNpcFighter nf;
                    nf.speciesIdx = (ni == 0) ? npcSp : ((npcSp + ni) % std::max(1, (int)species.size()));
                    float ang = p.yaw + (static_cast<float>(ni) - (cnt - 1) * 0.5f) * 0.42f;
                    float dist = 10.5f + (ni % 2) * 3.0f;
                    float nx = p.pos.x + std::sin(ang) * dist;
                    float nz = p.pos.z + std::cos(ang) * dist;
                    float dxA = nx - arenaCenter.x, dzA = nz - arenaCenter.z;
                    float dA = std::sqrt(dxA * dxA + dzA * dzA);
                    if (dA > maxR) { nx = arenaCenter.x + (dxA / dA) * maxR; nz = arenaCenter.z + (dzA / dA) * maxR; }
                    nf.pos = { nx, 0.0f, nz };
                    nf.maxHp = species.empty() ? 220.0f : species[nf.speciesIdx].baseHp * 1.05f;
                    nf.hp = nf.maxHp;
                    nf.attackTimer = 1.4f + ni * 0.35f;
                    p.arenaNpcs.push_back(nf);
                }
                p.arenaNpcMaxHp = p.arenaNpcs.empty() ? 220.0f : p.arenaNpcs[0].maxHp * cnt;
                p.arenaNpcHp = p.arenaNpcMaxHp;
                p.toastText = "ARENA BATTLE (" + std::to_string(cnt) + " NPC" + (cnt > 1 ? "S" : "") + ")! Press RT to Attack!";
                if (p.arenaBattleType == 2)
                {
                    for (int oi = 0; oi < MAX_LOCAL_PLAYERS; ++oi)
                    {
                        PlayerState& o = players[oi];
                        if (&o == &p || !o.inArenaZone) continue;
                        o.arenaActive = true;
                        o.arenaBattleType = 2;
                        o.arenaNpcSpeciesIdx = p.arenaNpcSpeciesIdx;
                        o.arenaNpcMaxHp = p.arenaNpcMaxHp;
                        o.arenaNpcHp = p.arenaNpcHp;
                        o.arenaNpcPos = p.arenaNpcPos;
                        if (o.menu == MenuMode::ArenaSetup) o.menu = MenuMode::None;
                    }
                }
            }
            p.toastTimer = 4.0f;
            audio.Play(SfxId::DinoRoar, 0.85f, species[p.arenaNpcSpeciesIdx].roarPitch);
        }
        else if (p.menuCursor == 4)
        {
            p.menu = MenuMode::None;
        }
    }
    else if (p.menu == MenuMode::Pause)
    {
        int cur = p.menuCursor;
        if (p.inInstancedArena || p.inInteriorSlot >= 0)
        {
            if (cur == 0) { ResumeFromPauseMenu(p); return; }
            if (cur == 1)
            {
                p.menu = MenuMode::None;
                if (p.pkInBattle)
                {
                    ForfeitPokemonBattle(p, audio);
                    return;
                }
                if (p.inInstancedArena)
                {
                    ExitInstancedArena(p);
                    p.toastText = "Left Battle Arena - back at Paycom Center!";
                    p.toastTimer = 3.2f;
                    audio.Play(SfxId::UiClick, 0.7f, 1.0f);
                }
                else ExitInterior(p, audio);
                return;
            }
            cur -= 1;
        }
        if (cur == 0) { ResumeFromPauseMenu(p); }
        else if (cur == 1)
        {
            p.menu = MenuMode::WorldMap;
            p.menuCursor = 0;
            p.mapPanX = std::clamp(p.pos.x, -1100.0f, 1100.0f);
            p.mapPanZ = std::clamp(p.pos.z, -1100.0f, 1100.0f);
            p.mapZoom = 1.0f;
            audio.Play(SfxId::UiClick, 0.55f, 1.1f);
        }
        else if (cur == 2)
        {
            outRequestSave = true;
            p.toastText = "Game Saved to Xbox LocalFolder!";
            p.toastTimer = 3.0f;
            audio.Play(SfxId::CoinReward, 0.6f, 1.0f);
        }
        else if (cur == 3)
        {
            outRequestUpdateCheck = true;
            p.toastText = "Checking Wi-Fi Content Manifest...";
            p.toastTimer = 3.0f;
            audio.Play(SfxId::UiClick, 0.6f, 1.1f);
        }
        else if (cur == 4)
        {
            inOutDaySpeed = (inOutDaySpeed < 1.5f) ? 6.0f : (inOutDaySpeed < 10.0f ? 20.0f : 1.0f);
            p.toastText = "Day/Night Speed: " + std::to_string(static_cast<int>(inOutDaySpeed)) + "x";
            p.toastTimer = 2.5f;
            audio.Play(SfxId::UiClick, 0.6f, 1.0f);
        }
        else if (cur == 5)
        {
            p.menu = MenuMode::Settings;
            p.menuCursor = 0;
            audio.Play(SfxId::UiClick, 0.55f, 1.05f);
        }
        else if (cur == 6)
        {
            p.menu = MenuMode::Customize;
            p.menuCursor = 0;
            audio.Play(SfxId::UiClick, 0.55f, 1.1f);
        }
        else if (cur == 7)
        {
            outRequestSave = true;
            outRequestExit = true;
            p.menu = MenuMode::None;
            audio.Play(SfxId::UiClick, 0.6f, 0.8f);
        }
    }
    else if (p.menu == MenuMode::Customize)
    {
        if (p.menuCursor == 0)      { p.skinIdx   = (p.skinIdx   + 1) % 6;  audio.Play(SfxId::UiClick, 0.55f, 1.08f); }
        else if (p.menuCursor == 1) { p.hairIdx   = (p.hairIdx   + 1) % 7;  audio.Play(SfxId::UiClick, 0.55f, 1.08f); }
        else if (p.menuCursor == 2) { p.jacketIdx = (p.jacketIdx + 1) % 10; audio.Play(SfxId::UiClick, 0.55f, 1.08f); }
        else if (p.menuCursor == 3) { p.pantsIdx  = (p.pantsIdx  + 1) % 8;  audio.Play(SfxId::UiClick, 0.55f, 1.08f); }
        else if (p.menuCursor == 4) { p.hatStyle  = (p.hatStyle  + 1) % 4;  audio.Play(SfxId::UiClick, 0.55f, 1.08f); }
        else if (p.menuCursor == 5)
        {
            p.menu = MenuMode::Pause;
            p.menuCursor = 6 + ((p.inInstancedArena || p.inInteriorSlot >= 0) ? 1 : 0); // CUSTOMIZE CHARACTER row
            outRequestSave = true;
            audio.Play(SfxId::UiClick, 0.5f, 0.9f);
        }
    }
    else if (p.menu == MenuMode::Settings)
    {
        if (p.menuCursor == 0)
        {
            userCameraSensMul += 0.25f;
            if (userCameraSensMul > 2.01f) userCameraSensMul = 0.5f;
            audio.Play(SfxId::UiClick, 0.55f, 1.05f);
        }
        else if (p.menuCursor == 1)
        {
            userSoundVolume += 0.2f;
            if (userSoundVolume > 1.05f) userSoundVolume = 0.0f;
            audio.SetMasterVolume(userSoundVolume);
            audio.Play(SfxId::UiClick, 0.6f, 1.0f);
        }
        else if (p.menuCursor == 2)
        {
            userGoreEffects = !userGoreEffects;
            audio.Play(SfxId::UiClick, 0.55f, userGoreEffects ? 1.1f : 0.85f);
        }
        else if (p.menuCursor == 3) // NEW GAME (RESET SAVE) - press A twice to confirm
        {
            if (!newGameConfirmArmed)
            {
                newGameConfirmArmed = true;
                p.toastText = "Press A again to RESET ALL PLAYERS to the beginning!";
                p.toastTimer = 4.0f;
                audio.Play(SfxId::UiClick, 0.6f, 0.8f);
            }
            else
            {
                newGameConfirmArmed = false;
                outRequestNewGame = true;
                audio.Play(SfxId::CoinReward, 0.7f, 0.9f);
            }
        }
        else if (p.menuCursor == 4)
        {
            newGameConfirmArmed = false;
            p.menu = MenuMode::Pause;
            p.menuCursor = 5 + ((p.inInstancedArena || p.inInteriorSlot >= 0) ? 1 : 0); // SETTINGS row
            audio.Play(SfxId::UiClick, 0.5f, 0.9f);
        }
    }
}

// GTA-style Y button: Mount / Dismount nearest rideable owned dinosaur!
void GameplayState::HandleMountToggle(PlayerState& p, AudioEngine& audio)
{
    if (p.carAnimPhase != 0) return; // Finish the current door entry/exit animation first.
    if (p.drivingVehicleIdx >= 0 && p.drivingVehicleIdx < static_cast<int>(vehicles.size()))
    {
        auto& v = vehicles[p.drivingVehicleIdx];
        // v3.1.0: animated exit — door opens, driver steps out, door closes (no teleport).
        p.carAnimVehicleIdx = p.drivingVehicleIdx;
        p.carAnimPhase = 2;
        p.carAnimTimer = 0.0f;
        audio.Play(SfxId::CarDoorOpen, 0.85f, 1.0f);
        p.carDoorCloseSfxDone = false;
        p.drivingVehicleIdx = -1;
        p.isFlying = false; p.flightRoll = 0.0f; p.flightPitch = 0.0f; p.glideBlend = 0.0f; p.flapAmp = 0.0f;
        p.velY = 0.0f; p.grounded = true; p.climbing = false; p.swimming = false;
        p.toastText = v.isPolice ? "Exited OKC Police Cruiser" : "Exited Vehicle";
        p.toastTimer = 1.8f;
        audio.Play(SfxId::UiClick, 0.55f, 0.9f);
        return;
    }
    if (p.ridingDinoIdx >= 0)
    {
        if (p.arenaActive && p.ridingDinoIdx < static_cast<int>(p.dinos.size()) && p.dinos[p.ridingDinoIdx].hp > 0.0f)
        {
            p.toastText = "PAYCOM ARENA RULE: Stay mounted until your dino falls!";
            p.toastTimer = 2.6f;
            audio.Play(SfxId::UiClick, 0.5f, 0.7f);
            return;
        }
        float curGroundY = physics::GetSurfaceHeight(p.pos.x, p.pos.z, p.pos.y);
        const bool bailedMidAir = (p.isFlying && p.pos.y > curGroundY + 3.2f);
        if (bailedMidAir)
        {
            // v4.5.0: Jump off a flying dinosaur mid-air with an automatic parachute you can pop open anytime!
            p.ridingDinoIdx = -1;
            p.isFlying = false;
            p.flightRoll = 0.0f;
            p.flightPitch = 0.0f;
            p.glideBlend = 0.0f;
            p.flapAmp = 0.0f;
            p.climbing = false;
            p.swimming = false;
            p.grounded = false;
            p.wasAirborneOnFoot = true;
            p.fallPeakY = p.pos.y;
            p.hasParachute = true;
            p.parachuteOpen = false;
            p.velY = std::max(p.velY, -1.5f);
            p.toastText = "Bailed out! Press [A] anytime to open Parachute!";
            p.toastTimer = 3.2f;
            audio.Play(SfxId::DinoWingFlap, 0.72f, 1.15f);
            return;
        }
        p.ridingDinoIdx = -1;
        p.isFlying = false;
        p.flightRoll = 0.0f;
        p.flightPitch = 0.0f;
        p.glideBlend = 0.0f;
        p.flapAmp = 0.0f;
        p.climbing = false;
        p.swimming = false;
        // v3.4.0: 8-slot spiral safe-dismount clearance sweep (never clips into walls, roofs, or cars!)
        {
            std::vector<XMFLOAT3> obsC;
            std::vector<float> obsR;
            for (const auto& vv : vehicles) { obsC.push_back(vv.pos); obsR.push_back(std::max(vv.halfW, vv.halfL) + 0.4f); }
            p.pos = physics::FindSafeClearanceSpot(p.pos, p.yaw, 0.55f, cachedColliders, &bldGrid, obsC, obsR);
        }
        float disGroundY = physics::GetSurfaceHeight(p.pos.x, p.pos.z, p.pos.y);
        if (p.pos.y <= disGroundY + 3.5f) { p.pos.y = disGroundY; p.velY = 0.0f; p.grounded = true; }
        else { p.grounded = false; p.velY = std::min(p.velY, 0.0f); }
        p.toastText = "Dismounted Dinosaur";
        p.toastTimer = 2.0f;
        audio.Play(SfxId::UiClick, 0.5f, 0.9f);
        return;
    }

    if (!p.inInstancedArena)
    {
        int bestCar = -1; float bestCarD = 4.6f;
        for (size_t vi = 0; vi < vehicles.size(); ++vi)
        {
            if (vehicles[vi].driverPlayerIdx >= 0) continue;
            float d = physics::Dist2D(p.pos, vehicles[vi].pos);
            if (d < bestCarD) { bestCarD = d; bestCar = static_cast<int>(vi); }
        }
        if (bestCar >= 0 && !vehicles[bestCar].wrecked)
        {
            auto& v = vehicles[bestCar];
            v.driverPlayerIdx = p.playerIndex; v.parked = false;
            // v3.1.0: animated entry — walk to the driver door, open it, step in, door closes.
            p.carAnimVehicleIdx = bestCar;
            p.carAnimPhase = 1;
            p.carAnimTimer = 0.0f;
            p.carDoorCloseSfxDone = false;
            audio.Play(SfxId::CarDoorOpen, 0.85f, 1.0f);
            if (v.ownedByPlayer)
            {
                p.toastText = "Driving your vehicle! [RT] Gas [LT] Brake [A] Drift [B] Horn [Y] Exit";
                p.toastTimer = 2.6f;
            }
            else if (v.forSale)
            {
                v.forSale = false;
                p.toastText = "STOLE DEALERSHIP CAR OFF AUTO ALLEY LOT! Police alerted!";
                p.toastTimer = 3.5f;
                AddWantedHeat(p, 75.0f, audio);
                AdvanceCareer(p, "steal_car", 1, audio);
            }
            else
            {
                p.toastText = v.isPolice
                    ? "STOLE OKC POLICE CRUISER! [RT] Gas [LT] Brake [A] Drift [B] Horn [Y] Exit"
                    : "STOLE CAR! [RT] Gas [LT] Brake [A] Drift [B] Horn [Y] Exit";
                p.toastTimer = 3.2f;
                AddWantedHeat(p, v.isPolice ? 115.0f : 48.0f, audio);
                AdvanceCareer(p, "steal_car", 1, audio);
            }
            audio.Play(SfxId::UiClick, 0.7f, 1.15f);
            return;
        }
    }

    int bestIdx = -1;
    float bestDist = 8.5f;
    for (size_t i = 0; i < p.dinos.size(); ++i)
    {
        const auto& d = p.dinos[i];
        if (d.isEgg || d.knockedOut) continue;
        float dist = physics::Dist2D(p.pos, d.pos);
        if (dist < bestDist) { bestDist = dist; bestIdx = static_cast<int>(i); }
    }
    if (bestIdx < 0)
    {
        // v2.4: Leap onto a nearby Wild Dinosaur for Bareback Rodeo Taming!
        int bestWild = -1;
        float bestWildD = 12.5f;
        for (size_t wi = 0; wi < wildDinos.size(); ++wi)
        {
            const auto& wd = wildDinos[wi];
            if (wd.tamed || wd.respawnTimer > 0.0f) continue;
            float maxR = (wd.ropedTimer > 0.0f) ? 12.5f : 9.5f;
            float dist = physics::Dist2D(p.pos, wd.pos);
            if (dist < maxR && dist < bestWildD) { bestWildD = dist; bestWild = static_cast<int>(wi); }
        }
        bool alreadyRodeoed = false;
        for (int oi = 0; oi < MAX_LOCAL_PLAYERS; ++oi)
            if (oi != p.playerIndex && players[oi].tamingWildIdx == bestWild) { alreadyRodeoed = true; break; }
        if (bestWild >= 0 && !p.inInstancedArena)
        {
            // v4.5.0: Strict Taming Lock — players can ONLY ride dinosaurs they have tamed and own!
            const auto& wd = wildDinos[bestWild];
            const auto& sp = species[std::clamp(wd.speciesIdx, 0, static_cast<int>(species.size()) - 1)];
            p.toastText = "Catch or tame this wild " + sp.name + " first! (Use Lasso or Tranq)";
            p.toastTimer = 3.2f;
            audio.Play(SfxId::UiClick, 0.5f, 0.72f);
            return;
        }
        // Check if near another player's owned dinosaur -> deny mounting
        for (int oi = 0; oi < MAX_LOCAL_PLAYERS; ++oi)
        {
            if (oi == p.playerIndex) continue;
            for (const auto& od : players[oi].dinos)
            {
                if (od.isEgg || od.knockedOut) continue;
                if (physics::Dist2D(p.pos, od.pos) < 8.5f)
                {
                    p.toastText = "You can only ride dinosaurs you own!";
                    p.toastTimer = 2.8f;
                    audio.Play(SfxId::UiClick, 0.5f, 0.72f);
                    return;
                }
            }
        }
        p.toastText = "Walk up to a Car or your own Tamed Dino and press [Y]!";
        p.toastTimer = 2.4f;
        return;
    }
    auto& d = p.dinos[bestIdx];
    bool rideable = !stages.empty() && stages[std::clamp(d.stage, 0, static_cast<int>(stages.size()) - 1)].rideable;
    if (rideable || d.stage >= 2 || p.saddles > 0)
    {
        p.ridingDinoIdx = bestIdx;
        p.activeDinoIdx = bestIdx;
        p.toastText = "Riding " + species[d.speciesIdx].name + " ([Y] Dismount, [LS] Sprint)";
        p.toastTimer = 3.0f;
        AdvanceCareer(p, "care_or_ride", 1, audio);
        AdvanceCareer(p, "ride_dino", 1, audio);
        audio.Play(SfxId::DinoRoar, 0.65f, species[d.speciesIdx].roarPitch);
    }
    else
    {
        p.toastText = "Grow dino in D-Pad Down Care menu to ride!";
        p.toastTimer = 3.0f;
    }
}

void GameplayState::HandleContextAction(PlayerState& p, AudioEngine& audio)
{
    int magIdx = GetWeaponMagIndex(p.equippedTool);
    if (p.promptKind == PromptKind::None && magIdx >= 0 && p.reloadTimer <= 0.0f && p.magAmmo[magIdx] < GetWeaponMagSize(p.equippedTool))
    {
        p.reloadDuration = GetWeaponReloadTime(p.equippedTool);
        p.reloadTimer = p.reloadDuration;
        p.reloadWeaponIdx = magIdx;
        p.toastText = std::string("RELOADING ") + GetToolName(p.equippedTool) + "...";
        p.toastTimer = 1.6f;
        audio.Play(SfxId::ReloadClick, 0.7f, 1.0f);
        return;
    }

    switch (p.promptKind)
    {
    case PromptKind::GreetCelebrity:
        if (p.promptTargetIdx >= 0 && p.promptTargetIdx < static_cast<int>(pedestrians.size()))
        {
            auto& ped = pedestrians[p.promptTargetIdx];
            if (ped.isCelebrity)
            {
                ped.yaw = std::atan2(p.pos.x - ped.pos.x, p.pos.z - ped.pos.z);
                if (ped.celebGreetCooldown <= 0.0f)
                {
                    ped.celebGreetCooldown = 30.0f;
                    p.coins += 35;
                    AwardXp(p, 25, audio);
                    p.toastText = ped.celebLine + " (+35 Coins Autograph Bonus!)";
                    audio.Play(SfxId::CoinReward, 0.80f, 1.15f);
                }
                else
                {
                    p.toastText = ped.celebLine;
                    audio.Play(SfxId::UiClick, 0.65f, 1.15f);
                }
                p.toastTimer = 4.5f;
            }
        }
        break;
    case PromptKind::PickupEgg:
        if (p.promptTargetIdx >= 0 && p.promptTargetIdx < static_cast<int>(eggs.size()) && !eggs[p.promptTargetIdx].collected)
        {
            auto& eg = eggs[p.promptTargetIdx];
            eg.collected = true;
            eg.respawnTimer = 180.0f;
            OwnedDino nd;
            nd.speciesIdx = eg.speciesIdx;
            nd.stage = 0;
            nd.isEgg = true;
            nd.hatchTimer = 6.0f;
            nd.pos = p.pos;
            nd.maxHp = GetDinoEffectiveMaxHp(nd);
            nd.hp = nd.maxHp;
            p.dinos.push_back(nd);
            p.activeDinoIdx = static_cast<int>(p.dinos.size()) - 1;
            p.toastText = "Collected " + species[eg.speciesIdx].name + " Egg";
            p.toastTimer = 4.0f;
            audio.Play(SfxId::EggHatch, 0.75f, 1.05f);
        }
        break;
    case PromptKind::MountDino:
        HandleMountToggle(p, audio);
        break;
    case PromptKind::OpenShop:
        p.activeShopIdx = std::clamp(p.promptTargetIdx, 0, std::max(0, static_cast<int>(shops.size()) - 1));
        p.menu = MenuMode::Shop;
        p.menuCursor = 0;
        audio.Play(SfxId::UiClick, 0.55f, 1.05f);
        break;
    case PromptKind::OpenQuestBoard:
        p.menu = MenuMode::QuestBoard;
        p.menuCursor = 0;
        audio.Play(SfxId::UiClick, 0.55f, 1.05f);
        break;
    case PromptKind::BuildHouse:
        if (p.houseLevel < 3)
        {
            int needW = (p.houseLevel + 1) * 4;
            int needM = (p.houseLevel + 1) * 2;
            if (p.wood >= needW && p.minerals >= needM)
            {
                p.wood -= needW;
                p.minerals -= needM;
                p.houseLevel += 1;
                AwardXp(p, 90, audio);
                AdvanceQuest(p, "house_level", 1, audio);
                AdvanceCareer(p, "house_level", 1, audio);
                p.toastText = "Player House Upgraded to Stage " + std::to_string(p.houseLevel) + "!";
                p.toastTimer = 4.0f;
                audio.Play(SfxId::EggHatch, 0.75f, 0.95f);
            }
            else
            {
                p.toastText = "Need " + std::to_string(needW) + " Wood & " + std::to_string(needM) + " Minerals";
                p.toastTimer = 3.5f;
            }
        }
        break;
    case PromptKind::EnterArena:
        OpenArenaModeSelect(p, audio);
        for (int oi = 0; oi < MAX_LOCAL_PLAYERS; ++oi)
        {
            if (&players[oi] != &p && players[oi].arenaActive && players[oi].inArenaZone)
            {
                p.arenaBattleType = players[oi].arenaBattleType;
                p.arenaNpcSpeciesIdx = players[oi].arenaNpcSpeciesIdx;
                break;
            }
        }
        audio.Play(SfxId::UiClick, 0.6f, 1.0f);
        break;
    case PromptKind::CareerMission:
        if (careerChapter >= 0 && careerChapter < static_cast<int>(careerChapters.size()))
        {
            careerActive = true;
            const auto& ch = careerChapters[careerChapter];
            p.toastText = ch.title + ": " + ch.objective;
            p.toastTimer = 5.5f;
            audio.Play(SfxId::CoinReward, 0.65f, 1.05f);
        }
        break;
    case PromptKind::BuyOrOpenHouse:
        if (p.promptTargetIdx >= 0 && p.promptTargetIdx < static_cast<int>(houses.size()))
        {
            auto& h = houses[p.promptTargetIdx];
            if (h.ownerPlayerIdx < 0)
            {
                if (p.coins >= h.price)
                {
                    p.coins -= h.price;
                    h.ownerPlayerIdx = p.playerIndex;
                    audio.Play(SfxId::CoinReward, 0.85f, 1.15f);
                    EnterInterior(p, p.promptTargetIdx, h.name, { h.pos.x, 0.0f, h.pos.z + 4.8f }, audio);
                    p.toastText = "BOUGHT " + h.name + "! Home Safe & Personal Car Respawn unlocked!";
                    p.toastTimer = 4.5f;
                }
                else
                {
                    p.toastText = "Need " + std::to_string(h.price) + " Coins to buy " + h.name + "!";
                    p.toastTimer = 3.0f;
                    audio.Play(SfxId::UiClick, 0.5f, 0.75f);
                }
            }
            else if (h.ownerPlayerIdx == p.playerIndex)
            {
                EnterInterior(p, p.promptTargetIdx, h.name, { h.pos.x, 0.0f, h.pos.z + 4.8f }, audio);
            }
            else
            {
                p.toastText = h.name + " is owned by P" + std::to_string(h.ownerPlayerIdx + 1) + "!";
                p.toastTimer = 2.5f;
            }
        }
        break;
    case PromptKind::BuyDealershipCar:
        if (p.promptTargetIdx >= 0 && p.promptTargetIdx < static_cast<int>(vehicles.size()))
        {
            auto& v = vehicles[p.promptTargetIdx];
            if (v.forSale && v.driverPlayerIdx < 0)
            {
                if (p.coins >= v.salePrice)
                {
                    p.coins -= v.salePrice;
                    v.forSale = false;
                    v.isOwned = true;
                    v.ownerPlayerIdx = p.playerIndex;
                    bool hasHome = false;
                    for (const auto& hh : houses) if (hh.ownerPlayerIdx == p.playerIndex) { hasHome = true; break; }
                    v.ownedByPlayer = true;
                    v.driverPlayerIdx = p.playerIndex;
                    v.parked = false;
                    p.carAnimVehicleIdx = p.promptTargetIdx;
                    p.carAnimPhase = 1;
                    p.carAnimTimer = 0.0f;
                    p.carDoorCloseSfxDone = false;
                    audio.Play(SfxId::CarDoorOpen, 0.85f, 1.0f);
                    p.toastText = hasHome
                        ? "BOUGHT PERSONAL CAR (CLEAN TITLE)! Marked on map & respawns repaired at home!"
                        : "BOUGHT PERSONAL CAR (CLEAN TITLE)! Tip: Buy a house for free home respawn!";
                    p.toastTimer = 4.5f;
                    audio.Play(SfxId::CoinReward, 0.85f, 1.2f);
                }
                else
                {
                    p.toastText = "Need " + std::to_string(v.salePrice) + " Coins to buy (or press [Y] to steal)!";
                    p.toastTimer = 3.0f;
                    audio.Play(SfxId::UiClick, 0.5f, 0.75f);
                }
            }
        }
        break;
    case PromptKind::EnterDinoRace:
        if (!race.active)
        {
            p.menu = MenuMode::RaceSetup;
            p.menuCursor = 0;
            audio.Play(SfxId::UiClick, 0.6f, 1.1f);
        }
        break;
    case PromptKind::ExitArena:
        ExitInstancedArena(p);
        p.toastText = "Left Battle Arena - back at Paycom Center!";
        p.toastTimer = 3.2f;
        audio.Play(SfxId::UiClick, 0.7f, 1.0f);
        break;
    case PromptKind::HouseSafe:
        if (p.inInteriorSlot >= 0 && p.inInteriorSlot < static_cast<int>(houses.size()))
        { p.activeHouseIdx = p.inInteriorSlot; p.menu = MenuMode::HouseStorage; p.menuCursor = 0; audio.Play(SfxId::UiClick, 0.65f, 1.15f); }
        break;
    case PromptKind::InteriorInteract:
        if (p.inInteriorSlot == 5) { p.activeShopIdx = 2; p.menu = MenuMode::Shop; p.menuCursor = 0; audio.Play(SfxId::UiClick, 0.6f, 1.1f); }
        else if (p.inInteriorSlot == 6) { p.menu = MenuMode::BankAtm; p.menuCursor = 0; audio.Play(SfxId::UiClick, 0.65f, 1.1f); }
        else if (p.inInteriorSlot == 7) {
            if (p.coins >= 25) { p.coins -= 25; p.hp = std::min(p.maxHp, p.hp + 45.0f); p.toastText = "OKC DINER MEAL: +45 HP (-25C)!"; audio.Play(SfxId::CoinReward, 0.6f, 1.15f); }
            else { p.toastText = "Need 25 Coins for a Diner Meal!"; audio.Play(SfxId::UiClick, 0.5f, 0.8f); }
            p.toastTimer = 2.6f;
        }
        else if (p.inInteriorSlot == 8) { p.wood += 3; p.minerals += 2; p.toastText = "WAREHOUSE SUPPLY CRATE: +3 WOOD, +2 MINERALS!"; p.toastTimer = 2.6f; audio.Play(SfxId::TreeChop, 0.6f, 1.05f); }
        else if (p.inInteriorSlot == 9) { p.medkits += 1; p.toastText = "AUTO SHOWROOM TOOL CHEST: +1 MEDKIT!"; p.toastTimer = 2.6f; audio.Play(SfxId::CoinReward, 0.6f, 1.05f); }
        break;
    case PromptKind::OpenModGarage:
        if (p.drivingVehicleIdx >= 0) { p.menu = MenuMode::CarModGarage; p.menuCursor = 0; audio.Play(SfxId::UiClick, 0.7f, 1.1f); }
        else { p.toastText = "Drive a car into OKC Customs Garage to upgrade it!"; p.toastTimer = 3.0f; }
        break;
    default:
        break;
    }
}

bool GameplayState::TryArenaPvpAttack(PlayerState& attacker, float dmg, AudioEngine& audio)
{
    const float reach = (attacker.ridingDinoIdx >= 0) ? 7.5f : 4.5f;
    PlayerState* best = nullptr;
    float bestD = reach;
    for (int oi = 0; oi < MAX_LOCAL_PLAYERS; ++oi)
    {
        PlayerState& o = players[oi];
        if (&o == &attacker) continue;
        if (!o.arenaActive || o.arenaBattleType == 0) continue; // must be a participating PVP/MIXED human
        if (!o.inArenaZone) continue;
        float d = physics::Dist2D(attacker.pos, o.pos);
        if (d <= bestD) { bestD = d; best = &o; }
    }
    if (!best) return false;

    audio.Play(SfxId::BattleHit, 0.85f, 1.0f);
    best->hp -= dmg;
    best->damageFlashTimer = 0.55f;
    SpawnBloodBurst(best->pos, 10);
    best->toastText = "Hit by Player " + std::to_string(attacker.playerIndex + 1) + "! HP " + std::to_string((int)std::max(0.0f, best->hp));
    best->toastTimer = 1.2f;

    if (best->hp <= 0.0f)
    {
        // Knocked out of this arena battle
        best->arenaActive = false;
        best->hp = best->maxHp;
        best->toastText = "KNOCKED OUT by Player " + std::to_string(attacker.playerIndex + 1) + "!";
        best->toastTimer = 4.0f;

        // Win condition: no other participating human opponents remain standing.
        int remaining = 0;
        for (int oi = 0; oi < MAX_LOCAL_PLAYERS; ++oi)
        {
            const PlayerState& o = players[oi];
            if (&o == &attacker) continue;
            if (o.arenaActive && o.arenaBattleType != 0 && o.inArenaZone) ++remaining;
        }
        bool npcStillUp = (attacker.arenaBattleType == 2 && attacker.arenaNpcHp > 0.0f);
        if (remaining == 0 && !npcStillUp)
        {
            attacker.arenaActive = false;
            attacker.coins += 120;
            AwardXp(attacker, 110, audio);
            AdvanceQuest(attacker, "arena_win", 1, audio);
            attacker.toastText = "PVP VICTORY! Last player standing! +120 Coins";
            attacker.toastTimer = 5.0f;
            audio.Play(SfxId::CoinReward, 0.85f, 1.05f);
        }
        else
        {
            attacker.toastText = "Knocked out Player " + std::to_string(best->playerIndex + 1) + "!";
            attacker.toastTimer = 3.0f;
        }
    }
    return true;
}


// v3.2.0 audit fix: build the aim ray from the same camera eye -> look-at target that
// Renderer computes (renderer.cpp third-person camera), so the center-screen white dot
// reticle and p.aimHitPoint coincide. Mirrors rightOff / lazy offset, heightBoost, camDist,
// camera modes, first-person, mounted and driving cameras.
void GameplayState::ComputePlayerAimRay(PlayerState& p, bool holdLT, const std::vector<AABB>& colliders, bool advanceCameraState)
{
    const bool mounted = (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()));
    const bool driving = (p.drivingVehicleIdx >= 0);
    const bool aimingNow = holdLT && !driving && !p.climbing && !p.swimming;

    const float fX = std::sin(p.camYaw) * std::cos(p.camPitch);
    const float fY = -std::sin(p.camPitch);
    const float fZ = std::cos(p.camYaw) * std::cos(p.camPitch);
    XMFLOAT3 eye = { p.pos.x, p.pos.y + (mounted ? 2.6f : 1.65f), p.pos.z };
    XMFLOAT3 dir = { fX, fY, fZ };

    if (!p.inCutscene)
    {
        float rawSpeedMps = p.moveSpeed;
        if (driving && p.drivingVehicleIdx < static_cast<int>(vehicles.size()))
        {
            const auto& dv = vehicles[p.drivingVehicleIdx];
            rawSpeedMps = std::sqrt(dv.velX * dv.velX + dv.velZ * dv.velZ);
        }
        else if (mounted)
        {
            rawSpeedMps = std::max(p.moveSpeed, p.dinos[p.ridingDinoIdx].moveSpeed);
        }
        if (advanceCameraState)
            p.aimCamSmoothSpeed += (rawSpeedMps - p.aimCamSmoothSpeed) * 0.14f;
        const float spdMps = p.aimCamSmoothSpeed;
        const float speedPullback = std::clamp(std::max(0.0f, spdMps - 2.5f) * 0.055f, 0.0f, 3.2f);

        static const float kFootDist[4] = { 7.6f, 11.2f, 4.3f, 0.20f };
        static const float kRideScale[4] = { 1.35f, 1.85f, 0.85f, 0.0f };
        const int cm = std::clamp(p.cameraMode, 0, 3);
        const bool isFP = (cm == 3);

        float camDist = 7.4f;
        XMFLOAT3 target = { p.pos.x, p.pos.y + 1.75f, p.pos.z };
        XMFLOAT3 desiredCam = target;
        if (mounted)
        {
            XMFLOAT3 seat = GetDinoSaddleWorldPos(p.dinos[p.ridingDinoIdx]);
            const auto& rSp = species[std::clamp(p.dinos[p.ridingDinoIdx].speciesIdx, 0, static_cast<int>(species.size()) - 1)];
            target = { seat.x, seat.y + (rSp.canFly ? 1.95f : 1.45f), seat.z };
            float baseRide = std::clamp((rSp.canFly ? 10.8f : 8.4f) + (seat.y - p.pos.y) * 1.25f, rSp.canFly ? 11.4f : 9.2f, 19.5f);
            camDist = isFP ? 0.20f : (aimingNow ? baseRide * 0.60f : (baseRide * kRideScale[cm] + speedPullback * 0.85f));
        }
        else if (driving)
        {
            float baseCarDist = (cm == 0) ? 7.2f : ((cm == 1) ? 10.2f : 5.0f);
            camDist = isFP ? 0.20f : (baseCarDist + speedPullback);
            target = { p.pos.x, p.pos.y + 1.55f, p.pos.z };
        }
        else
        {
            camDist = isFP ? 0.20f : (aimingNow ? 3.2f : (kFootDist[cm] + speedPullback * 0.55f));
        }

        float useYaw = p.camYaw;
        if (isFP)
        {
            desiredCam = { target.x, target.y + 0.14f, target.z };
            target = {
                desiredCam.x + std::sin(p.camYaw) * std::cos(p.camPitch) * 12.0f,
                desiredCam.y - std::sin(p.camPitch) * 12.0f,
                desiredCam.z + std::cos(p.camYaw) * std::cos(p.camPitch) * 12.0f
            };
        }
        else
        {
            float rightOff = 0.0f;
            float heightBoost = 1.05f;
            if (driving)
            {
                // v4.4.0: GTA V chase camera momentum — smoothly lags behind hard acceleration & drifts toward lateral slip vector!
                const auto& dv = vehicles[p.drivingVehicleIdx];
                float slipCamOff = std::clamp(dv.lateralVel * -0.075f, -0.85f, 0.85f);
                if (advanceCameraState)
                    p.aimCamLazyOffset += (slipCamOff - p.aimCamLazyOffset) * 0.14f;
                rightOff = p.aimCamLazyOffset;
                camDist += std::clamp(dv.longAccelSm * 0.09f, -0.45f, 0.85f);
                heightBoost = 1.18f;
            }
            else if (!mounted)
            {
                float targetOff = aimingNow ? 0.72f : 0.52f;
                float lateralDrift = aimingNow ? 0.0f : std::clamp((p.velX * std::cos(p.camYaw) - p.velZ * std::sin(p.camYaw)) * -0.055f, -0.32f, 0.32f);
                if (advanceCameraState)
                    p.aimCamLazyOffset += ((targetOff + lateralDrift) - p.aimCamLazyOffset) * (aimingNow ? 0.24f : 0.10f);
                rightOff = p.aimCamLazyOffset;
                heightBoost = aimingNow ? 0.34f : 0.92f;
                if (aimingNow) camDist = 2.55f;
            }
            const float rxC = std::cos(useYaw);
            const float rzC = -std::sin(useYaw);
            target.x += rxC * rightOff;
            target.z += rzC * rightOff;
            desiredCam = {
                target.x - std::sin(useYaw) * std::cos(p.camPitch) * camDist,
                target.y + std::sin(p.camPitch) * camDist + heightBoost,
                target.z - std::cos(useYaw) * std::cos(p.camPitch) * camDist
            };
        }

        // Camera collision pulls the eye along the target->camera segment (direction preserved
        // unless the eye height is floored at 0.8 m, which the clamp also applies).
        XMFLOAT3 camPos = physics::ClampCameraAgainstAABBs(target, desiredCam, colliders);
        XMFLOAT3 d = { target.x - camPos.x, target.y - camPos.y, target.z - camPos.z };
        const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        if (len > 1e-4f)
        {
            eye = camPos;
            dir = { d.x / len, d.y / len, d.z / len };
        }
    }

    p.aimRayOrigin = eye;
    p.aimRayDir = dir;
    float hitT = 135.0f; XMFLOAT3 wHit{}, wNrm{};
    if (physics::RaycastAABBs(eye, dir, 135.0f, colliders, hitT, wHit, wNrm)) p.aimHitPoint = wHit;
    else p.aimHitPoint = { eye.x + dir.x * 135.0f, std::max(0.1f, eye.y + dir.y * 135.0f), eye.z + dir.z * 135.0f };
    p.aimWorldTarget = p.aimHitPoint;
    p.aimTargetValid = true;
}

void GameplayState::HandleToolOrAttack(PlayerState& p, AudioEngine& audio)
{
    p.attackFlash = 0.25f;

    // Riding a dinosaur -> allow MOUNTED SHOOTING with firearms, or Dino Roar / Battle Attack with melee/hands!
    bool holdingFirearm = (GetWeaponMagIndex(p.equippedTool) >= 0);
    if (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()) && !holdingFirearm)
    {
        auto& d = p.dinos[p.ridingDinoIdx];
        audio.Play(SfxId::DinoRoar, 0.8f, species[d.speciesIdx].roarPitch);
        if (p.arenaActive && p.arenaPlayerAttackCooldown <= 0.0f && (p.arenaBattleType == 1 || p.arenaBattleType == 2))
        {
            float dmg = GetDinoEffectiveDamage(d);
            bool hitHuman = TryArenaPvpAttack(p, dmg, audio);
            p.arenaPlayerAttackCooldown = 0.75f;
            if (p.arenaBattleType == 1 || hitHuman || !p.arenaActive) return;
        }
        if (p.arenaActive && p.arenaBattleType != 1 && p.arenaPlayerAttackCooldown <= 0.0f)
        {
            float dmg = GetDinoEffectiveDamage(d);
            if (!p.arenaNpcs.empty())
            {
                // Hit nearest alive NPC fighter in the ring!
                int bi = -1; float bd = 1e9f;
                for (size_t ni = 0; ni < p.arenaNpcs.size(); ++ni)
                {
                    if (p.arenaNpcs[ni].hp <= 0.0f) continue;
                    float dist = physics::Dist2D(p.pos, p.arenaNpcs[ni].pos);
                    if (dist < bd) { bd = dist; bi = static_cast<int>(ni); }
                }
                if (bi >= 0)
                {
                    p.arenaNpcs[bi].hp = std::max(0.0f, p.arenaNpcs[bi].hp - dmg);
                    SpawnBloodBurst(p.arenaNpcs[bi].pos, 10);
                }
                float sumHp = 0.0f;
                for (const auto& nf : p.arenaNpcs) sumHp += std::max(0.0f, nf.hp);
                p.arenaNpcHp = sumHp;
            }
            else
            {
                p.arenaNpcHp -= dmg;
                SpawnBloodBurst(p.arenaNpcPos, 10);
            }
            if (p.arenaBattleType == 2)
            {
                for (int oi = 0; oi < MAX_LOCAL_PLAYERS; ++oi)
                    if (players[oi].arenaActive && players[oi].arenaBattleType == 2)
                        players[oi].arenaNpcHp = p.arenaNpcHp;
            }
            p.arenaPlayerAttackCooldown = 0.75f;
            audio.Play(SfxId::BattleHit, 0.85f, 0.95f);
            if (p.arenaNpcHp <= 0.0f)
            {
                if (p.arenaBattleType == 2)
                    for (int oi = 0; oi < MAX_LOCAL_PLAYERS; ++oi)
                        if (players[oi].arenaActive && players[oi].arenaBattleType == 2) players[oi].arenaActive = false;
                ExitInstancedArena(p);
                p.coins += 120;
                AwardXp(p, 110, audio);
                AwardDinoXp(p, d, 140, audio);
                AdvanceQuest(p, "arena_win", 1, audio);
                AdvanceCareer(p, "arena_win", 1, audio);
                p.toastText = "ARENA VICTORY! +120 Coins & +" + std::to_string(ScaleDinoGrowthXp(140)) + " Dino XP!";
                p.toastTimer = 5.0f;
                audio.Play(SfxId::CoinReward, 0.85f, 1.05f);
            }
        }
        return;
    }

    // In Arena on foot, LOCAL PVP / MIXED -> Attack other human players
    if (p.arenaActive && (p.arenaBattleType == 1 || p.arenaBattleType == 2) && p.arenaPlayerAttackCooldown <= 0.0f)
    {
        float dmg = 26.0f + p.level * 5.0f;
        bool hitHuman = TryArenaPvpAttack(p, dmg, audio);
        p.arenaPlayerAttackCooldown = 0.65f;
        if (p.arenaBattleType == 1 || hitHuman || !p.arenaActive) return;
    }

    // In Arena on foot -> Attack NPC opponent (VS NPC / MIXED only)
    if (p.arenaActive && p.arenaBattleType != 1 && p.arenaPlayerAttackCooldown <= 0.0f)
    {
        float dmg = 28.0f + p.level * 5.0f;
        if (p.equippedTool == ToolSlot::Sword) dmg = 52.0f + p.level * 7.0f;
        else if (p.equippedTool == ToolSlot::Pistol) dmg = 40.0f + p.level * 5.0f;
        else if (p.equippedTool == ToolSlot::Shotgun) dmg = 85.0f + p.level * 8.0f;
        else if (p.equippedTool == ToolSlot::AssaultRifle) dmg = 48.0f + p.level * 6.0f;
        else if (p.equippedTool == ToolSlot::SniperRifle) dmg = 120.0f + p.level * 10.0f;
        else if (p.equippedTool == ToolSlot::RocketLauncher) dmg = 155.0f + p.level * 12.0f;
        if (!p.arenaNpcs.empty())
        {
            int bi = -1; float bd = 1e9f;
            for (size_t ni = 0; ni < p.arenaNpcs.size(); ++ni)
            {
                if (p.arenaNpcs[ni].hp <= 0.0f) continue;
                float dist = physics::Dist2D(p.pos, p.arenaNpcs[ni].pos);
                if (dist < bd) { bd = dist; bi = static_cast<int>(ni); }
            }
            if (bi >= 0)
            {
                p.arenaNpcs[bi].hp = std::max(0.0f, p.arenaNpcs[bi].hp - dmg);
                SpawnBloodBurst(p.arenaNpcs[bi].pos, 10);
            }
            float sumHp = 0.0f;
            for (const auto& nf : p.arenaNpcs) sumHp += std::max(0.0f, nf.hp);
            p.arenaNpcHp = sumHp;
        }
        else
        {
            p.arenaNpcHp -= dmg;
            SpawnBloodBurst(p.arenaNpcPos, 10);
        }
        if (p.arenaBattleType == 2)
        {
            for (int oi = 0; oi < MAX_LOCAL_PLAYERS; ++oi)
                if (players[oi].arenaActive && players[oi].arenaBattleType == 2)
                    players[oi].arenaNpcHp = p.arenaNpcHp;
        }
        p.arenaPlayerAttackCooldown = 0.65f;
        audio.Play(SfxId::BattleHit, 0.8f, 1.05f);
        if (p.arenaNpcHp <= 0.0f)
        {
            if (p.arenaBattleType == 2)
                for (int oi = 0; oi < MAX_LOCAL_PLAYERS; ++oi)
                    if (players[oi].arenaActive && players[oi].arenaBattleType == 2) players[oi].arenaActive = false;
            ExitInstancedArena(p);
            p.coins += 120;
            AwardXp(p, 110, audio);
            AdvanceQuest(p, "arena_win", 1, audio);
            AdvanceCareer(p, "arena_win", 1, audio);
            p.toastText = "ARENA VICTORY! +120 Coins & +110 XP!";
            p.toastTimer = 5.0f;
            audio.Play(SfxId::CoinReward, 0.85f, 1.05f);
        }
        return;
    }

    if (p.equippedTool == ToolSlot::Axe || p.equippedTool == ToolSlot::Pickaxe)
    {
        bool wantMineral = (p.equippedTool == ToolSlot::Pickaxe);
        p.swingAnimKind = wantMineral ? 2 : 1;
        p.swingAnimDuration = 0.44f;
        p.swingAnimTimer = p.swingAnimDuration;
        for (auto& r : resources)
        {
            if (r.remaining > 0 && r.isMineral == wantMineral && physics::Dist2D(p.pos, r.pos) < 5.5f)
            {
                p.yaw = std::atan2(r.pos.x - p.pos.x, r.pos.z - p.pos.z);
                r.remaining -= 1;
                r.shakeTimer = 0.38f;
                XMFLOAT3 impPt = { r.pos.x + (p.pos.x - r.pos.x) * 0.25f, wantMineral ? 0.85f : 1.35f, r.pos.z + (p.pos.z - r.pos.z) * 0.25f };
                XMFLOAT4 chipCol = wantMineral ? XMFLOAT4{ 1.0f, 0.86f, 0.32f, 1.0f } : XMFLOAT4{ 0.62f, 0.42f, 0.22f, 1.0f };
                for (int k = 0; k < 10; ++k)
                {
                    float a = static_cast<float>(k) * 0.628f + p.yaw;
                    float sp = 2.8f + (k % 3) * 1.4f;
                    impactSparks.push_back({ impPt, { std::cos(a) * sp, 2.5f + (k % 4) * 1.1f, std::sin(a) * sp }, wantMineral ? 0.14f : 0.18f, 0.55f, chipCol });
                }
                if (r.remaining <= 0)
                {
                    r.respawnTimer = 45.0f;
                    r.falling = !wantMineral;
                    r.fallYaw = p.yaw;
                    for (int li = 0; li < 3; ++li)
                    {
                        float la = p.yaw + (li - 1) * 0.9f;
                        woodLogPickups.push_back({
                            { r.pos.x + std::sin(la) * 1.2f, 1.0f, r.pos.z + std::cos(la) * 1.2f },
                            { std::sin(la) * 3.8f, 4.5f + li * 0.6f, std::cos(la) * 3.8f },
                            la, 45.0f, false, wantMineral
                        });
                    }
                    p.cameraShakeTimer = std::max(p.cameraShakeTimer, 0.18f);
                }
                else r.leanAngle = std::min(0.22f, (4 - r.remaining) * 0.055f);

                int gain = wantMineral ? p.pickTier : p.axeTier;
                if (wantMineral) { p.minerals += gain; audio.Play(SfxId::MineralStrike, 0.8f, 1.0f); }
                else { p.wood += gain; audio.Play(SfxId::TreeChop, 0.8f, 1.0f); }
                AwardXp(p, 18, audio);
                AdvanceQuest(p, "harvest", gain, audio);
                p.toastText = (r.remaining <= 0 && !wantMineral)
                    ? ("TIMBER! +" + std::to_string(gain) + " Wood (Collect dropped logs!)")
                    : ("+" + std::to_string(gain) + (wantMineral ? " Minerals" : " Wood"));
                p.toastTimer = 2.2f;
                return;
            }
        }
        audio.Play(wantMineral ? SfxId::MineralStrike : SfxId::TreeChop, 0.35f, 0.9f);
    }
    else if (p.equippedTool == ToolSlot::TamingRope)
    {
        if (p.ropes <= 0) { p.toastText = "Out of Taming Ropes! Buy at Dino Mart"; p.toastTimer = 2.5f; return; }
        audio.Play(SfxId::LassoThrow, 0.75f, 1.0f);
        for (auto& wd : wildDinos)
        {
            if (!wd.tamed && physics::Dist2D(p.pos, wd.pos) < 12.0f)
            {
                wd.tameProgress += 55.0f;
                if (wd.tameProgress >= 100.0f)
                {
                    // v4.4.0 Pokemon catch formula decides whether the rope capture holds.
                    float catchP = PkCatchChance(wd.hp, std::max(wd.hp, 1.0f) + 40.0f, 120, 1.0f, 0);
                    static unsigned int sCatchRng = 0x1234567u;
                    sCatchRng = sCatchRng * 1664525u + 1013904223u;
                    if ((sCatchRng >> 8) % 1000u > static_cast<unsigned int>(std::max(0.35f, catchP) * 1000.0f))
                    {
                        wd.tameProgress = 62.0f;
                        p.toastText = "THE DINOSAUR BROKE FREE OF THE ROPE!";
                        p.toastTimer = 2.2f;
                        return;
                    }
                    wd.tamed = true;
                    p.ropes -= 1;
                    OwnedDino nd;
                    nd.speciesIdx = wd.speciesIdx;
                    nd.stage = 2; // Wild grown dino starts Adult & rideable!
                    nd.ivHp = static_cast<int>((sCatchRng >> 3) % 32u); nd.ivAtk = static_cast<int>((sCatchRng >> 8) % 32u);
                    nd.ivDef = static_cast<int>((sCatchRng >> 13) % 32u); nd.ivSpA = static_cast<int>((sCatchRng >> 18) % 32u);
                    nd.ivSpD = static_cast<int>((sCatchRng >> 7) % 32u); nd.ivSpe = static_cast<int>((sCatchRng >> 21) % 32u);
                    nd.xp = 320;
                    nd.pos = wd.pos;
                    nd.maxHp = GetDinoEffectiveMaxHp(nd);
                    nd.hp = nd.maxHp;
                    p.dinos.push_back(nd);
                    p.activeDinoIdx = static_cast<int>(p.dinos.size()) - 1;
                    AwardXp(p, 95, audio);
                    AdvanceQuest(p, "tame_dino", 1, audio);
                    AdvanceCareer(p, "tame_dino", 1, audio);
                    if (wd.isDevonApexBoss) AdvanceCareer(p, "arena_win", 1, audio);
                    if (species[wd.speciesIdx].isPredator) AdvanceCareer(p, "predator_handle", 1, audio);
                    p.toastText = "Tamed wild " + species[wd.speciesIdx].name + " (Adult)!";
                    p.toastTimer = 4.5f;
                    audio.Play(SfxId::DinoRoar, 0.8f, species[wd.speciesIdx].roarPitch);
                }
                else
                {
                    wd.ropedTimer = 14.0f;
                    p.toastText = "Lassoed " + species[wd.speciesIdx].name + "! Throw a Dino Ball [RB] to tame first!";
                    p.toastTimer = 3.2f;
                }
                return;
            }
        }
    }
    else if (p.equippedTool == ToolSlot::TranqBow)
    {
        if (p.tranqAmmo > 0)
        {
            p.tranqAmmo -= 1;
            audio.Play(SfxId::LassoThrow, 0.6f, 1.35f);
            for (auto& wd : wildDinos)
            {
                if (!wd.tamed && physics::Dist2D(p.pos, wd.pos) < 20.0f)
                {
                    wd.tameProgress += 40.0f;
                    p.toastText = "Tranq hit " + species[wd.speciesIdx].name + " (+40% tame)";
                    p.toastTimer = 2.5f;
                    return;
                }
            }
        }
    }
    else
    {
        // Free-roam & mounted combat (RT): magazine ammo + unlimited reload + realistic gunfire & flying RPG!
        int magIdx = GetWeaponMagIndex(p.equippedTool);
        if (magIdx >= 0)
        {
            if (p.reloadTimer > 0.0f) return;
            if (p.weaponFireCooldown > 0.0f) return;
            if (p.magAmmo[magIdx] <= 0)
            {
                p.reloadDuration = GetWeaponReloadTime(p.equippedTool);
                p.reloadTimer = p.reloadDuration;
                p.reloadWeaponIdx = magIdx;
                p.toastText = std::string("RELOADING ") + GetToolName(p.equippedTool) + "...";
                p.toastTimer = 1.6f;
                audio.Play(SfxId::ReloadClick, 0.7f, 1.0f);
                return;
            }
            p.magAmmo[magIdx] -= 1;
            p.weaponRecoil = 1.0f;
            // v4.4.0 Call of Duty recoil kick: muzzle climbs, stronger from the hip, recovers via look smoothing
            p.camPitch = std::clamp(p.camPitch + (p.isAiming ? 0.018f : 0.032f) * ((p.equippedTool == ToolSlot::Shotgun || p.equippedTool == ToolSlot::SniperRifle) ? 1.8f : 1.0f), -0.85f, 1.25f);
            p.yaw = p.camYaw;
            float muzzleY = p.pos.y + (p.ridingDinoIdx >= 0 ? (GetDinoEffectiveHeight(p.dinos[p.ridingDinoIdx]) * 0.72f + 1.25f) : 1.48f);
            float rightX = std::cos(p.camYaw), rightZ = -std::sin(p.camYaw);
            XMFLOAT3 mPos = { p.pos.x + std::sin(p.camYaw) * 0.95f + rightX * 0.24f, muzzleY, p.pos.z + std::cos(p.camYaw) * 0.95f + rightZ * 0.24f };
            XMFLOAT3 aimTarget = p.aimHitPoint;
            float dx = aimTarget.x - mPos.x, dy = aimTarget.y - mPos.y, dz = aimTarget.z - mPos.z;
            float dLen = std::max(0.01f, std::sqrt(dx * dx + dy * dy + dz * dz));
            float dirX = dx / dLen, dirY = dy / dLen, dirZ = dz / dLen;
            muzzleFlashes.push_back({ mPos, (p.equippedTool == ToolSlot::Shotgun || p.equippedTool == ToolSlot::RocketLauncher) ? 0.68f : 0.44f, 0.075f });

            if (p.equippedTool != ToolSlot::RocketLauncher)
            {
                shellCasings.push_back({
                    { mPos.x - dirX * 0.35f, mPos.y + 0.04f, mPos.z - dirZ * 0.35f },
                    { rightX * 4.1f - dirX * 1.1f, 3.4f, rightZ * 4.1f - dirZ * 1.1f }, // v4.4.0 brass shell ejection to the right
                    0.0f, 3.0f
                });
            }

            if (p.equippedTool == ToolSlot::RocketLauncher)
            {
                p.weaponFireCooldown = 0.85f;
                p.cameraShakeTimer = std::max(p.cameraShakeTimer, 0.26f);
                SpawnDustBurst({ p.pos.x - dirX * 1.2f, muzzleY, p.pos.z - dirZ * 1.2f }, { -dirX, 0.2f, -dirZ }, 6);
                bulletTracers.push_back({ mPos, { dirX * 46.0f, dirY * 46.0f, dirZ * 46.0f }, 2.6f, 1.6f, true, false, p.playerIndex, { 1.0f, 0.45f, 0.12f, 1.0f } });
                audio.Play(SfxId::RocketLaunch, 0.88f, 1.0f);
                if (p.magAmmo[magIdx] == 0) { p.reloadDuration = GetWeaponReloadTime(p.equippedTool); p.reloadTimer = p.reloadDuration; p.reloadWeaponIdx = magIdx; }
                return;
            }
            else
            {
                SfxId sfx = SfxId::GunPistol;
                int pellets = 1;
                if (p.equippedTool == ToolSlot::Shotgun) { sfx = SfxId::GunShotgun; p.weaponFireCooldown = 0.55f; pellets = 5; }
                else if (p.equippedTool == ToolSlot::AssaultRifle) { sfx = SfxId::GunRifle; p.weaponFireCooldown = 0.13f; }
                else if (p.equippedTool == ToolSlot::SniperRifle) { sfx = SfxId::GunSniper; p.weaponFireCooldown = 0.72f; }
                else { p.weaponFireCooldown = 0.22f; }
                audio.Play(sfx, 0.78f, 1.0f);
                float travelTime = std::clamp(dLen / 120.0f, 0.04f, 0.35f);
                for (int pe = 0; pe < pellets; ++pe)
                {
                    float sp = (pellets > 1) ? ((pe - 2) * 0.045f) : 0.0f;
                    bulletTracers.push_back({ mPos, { (dirX + rightX * sp) * 120.0f, (dirY + ((pe % 2 == 0) ? sp * 0.4f : -sp * 0.4f)) * 120.0f, (dirZ + rightZ * sp) * 120.0f }, travelTime, 3.2f, false, false, p.playerIndex, { 1.0f, 0.92f, 0.42f, 1.0f } });
                }
                impactSparks.push_back({ aimTarget, { -dirX * 3.5f, 2.8f, -dirZ * 3.5f }, 0.14f, 0.28f, { 1.0f, 0.85f, 0.35f, 1.0f } });
                if (p.magAmmo[magIdx] == 0)
                {
                    p.reloadDuration = GetWeaponReloadTime(p.equippedTool);
                    p.reloadTimer = p.reloadDuration;
                    p.reloadWeaponIdx = magIdx;
                    audio.Play(SfxId::ReloadClick, 0.6f, 0.95f);
                }
            }
        }
        else if (p.equippedTool == ToolSlot::Sword)
        {
            p.swingAnimKind = 3; p.swingAnimDuration = 0.38f; p.swingAnimTimer = p.swingAnimDuration;
            audio.Play(SfxId::MeleeSwing, 0.78f, 1.0f);
        }
        else if (p.equippedTool == ToolSlot::HandsRoar)
        {
            p.punchCombo = (p.punchComboTimer > 0.0f) ? ((p.punchCombo + 1) % 3) : 0;
            p.punchComboTimer = 0.95f;
            p.swingAnimKind = 4 + p.punchCombo;
            p.swingAnimDuration = (p.punchCombo == 2) ? 0.42f : 0.30f;
            p.swingAnimTimer = p.swingAnimDuration;
            p.recoilVelX += std::sin(p.yaw) * ((p.punchCombo == 2) ? 4.2f : 2.4f);
            p.recoilVelZ += std::cos(p.yaw) * ((p.punchCombo == 2) ? 4.2f : 2.4f);
            audio.Play(SfxId::MeleeSwing, 0.70f, 1.15f - p.punchCombo * 0.12f);
        }

        float reach = 5.5f;
        float dmg = 32.0f + p.level * 5.0f;
        switch (p.equippedTool)
        {
        case ToolSlot::Sword:          reach = 5.5f;  dmg = 52.0f + p.level * 7.0f; break;
        case ToolSlot::Pistol:         reach = 30.0f; dmg = 38.0f + p.level * 5.0f; break;
        case ToolSlot::Shotgun:        reach = 15.0f; dmg = 85.0f + p.level * 8.0f; break;
        case ToolSlot::AssaultRifle:   reach = 42.0f; dmg = 48.0f + p.level * 6.0f; break;
        case ToolSlot::SniperRifle:    reach = 90.0f; dmg = 125.0f + p.level * 10.0f; break;
        default: break;
        }
        if (magIdx >= 0)
        {
            // Firearm hit tests start at the camera eye (behind the player), so extend the reach by
            // the camera-to-player distance to keep the same effective weapon range.
            const float camBack = std::sqrt((p.pos.x - p.aimRayOrigin.x) * (p.pos.x - p.aimRayOrigin.x) +
                                            (p.pos.y - p.aimRayOrigin.y) * (p.pos.y - p.aimRayOrigin.y) +
                                            (p.pos.z - p.aimRayOrigin.z) * (p.pos.z - p.aimRayOrigin.z));
            reach += std::min(camBack, 25.0f);
        }

        // v3.2.0: True 3D aim-ray closest-hit raycast for firearms (fixes guns never reaching dinosaurs,
        // vehicles, buildings, or world props because an off-axis pedestrian returned early!).
        float rayOriginY = p.pos.y + (p.ridingDinoIdx >= 0 ? (GetDinoEffectiveHeight(p.dinos[p.ridingDinoIdx]) * 0.72f + 1.25f) : 1.48f);
        XMFLOAT3 rOrig = { p.pos.x, rayOriginY, p.pos.z };
        float rdx = p.aimHitPoint.x - rOrig.x;
        float rdy = p.aimHitPoint.y - rOrig.y;
        float rdz = p.aimHitPoint.z - rOrig.z;
        float rLen = std::sqrt(rdx * rdx + rdy * rdy + rdz * rdz);
        if (rLen < 0.1f) { rdx = std::sin(p.camYaw); rdy = -std::sin(p.camPitch); rdz = std::cos(p.camYaw); rLen = 1.0f; }
        rdx /= rLen; rdy /= rLen; rdz /= rLen;
        // v3.2.0 audit fix: firearms test hits along the camera aim ray itself (the line under the
        // center-dot reticle) instead of the player-center -> aimHitPoint line, which converged on
        // the reticle only at the far hit and drifted off it for targets in between.
        if (magIdx >= 0)
        {
            const float aLen = std::sqrt(p.aimRayDir.x * p.aimRayDir.x + p.aimRayDir.y * p.aimRayDir.y + p.aimRayDir.z * p.aimRayDir.z);
            if (aLen > 0.01f)
            {
                rOrig = p.aimRayOrigin;
                rdx = p.aimRayDir.x / aLen; rdy = p.aimRayDir.y / aLen; rdz = p.aimRayDir.z / aLen;
            }
        }

        auto rayCylinderHit = [&](const XMFLOAT3& c, float rad, float height, float maxD, float& outT) -> bool {
            if (magIdx < 0)
            {
                float d2 = physics::Dist2D(p.pos, c);
                if (d2 < maxD) { outT = d2; return true; }
                return false;
            }
            float ox = c.x - rOrig.x, oz = c.z - rOrig.z;
            float horizLen = std::max(0.001f, std::sqrt(rdx * rdx + rdz * rdz));
            float proj = (ox * rdx + oz * rdz) / horizLen;
            if (proj < 0.2f || proj > maxD) return false;
            float px = rOrig.x + rdx * (proj / horizLen);
            float py = rOrig.y + rdy * (proj / horizLen);
            float pz = rOrig.z + rdz * (proj / horizLen);
            float d2 = std::sqrt((px - c.x) * (px - c.x) + (pz - c.z) * (pz - c.z));
            if (d2 <= rad && py >= c.y - 0.5f && py <= c.y + height + 0.65f)
            {
                outT = proj / horizLen;
                return true;
            }
            return false;
        };

        enum class HitKind { None, Dino, Police, Ped, Player, Vehicle, Building, Resource };
        HitKind bestKind = HitKind::None;
        int bestIdx = -1;
        float bestT = reach;
        XMFLOAT3 bestPt = p.aimHitPoint;
        XMFLOAT3 bestNrm = { -rdx, 0.2f, -rdz };

        // A. Wild Dinosaurs (accurate species radius & height capsule)
        for (size_t wi = 0; wi < wildDinos.size(); ++wi)
        {
            const auto& wd = wildDinos[wi];
            if (wd.tamed || wd.respawnTimer > 0.0f) continue;
            float dRad = std::max(1.35f, GetDinoBodyRadius(wd.speciesIdx, 2) * 1.15f);
            float dH = (wd.speciesIdx >= 0 && wd.speciesIdx < static_cast<int>(species.size())) ? std::max(1.8f, species[wd.speciesIdx].targetHeight * 1.1f) : 2.6f;
            float tHit = 0.0f;
            if (rayCylinderHit(wd.pos, dRad, dH, bestT, tHit))
            {
                bestT = tHit; bestKind = HitKind::Dino; bestIdx = static_cast<int>(wi);
                bestPt = { rOrig.x + rdx * tHit, rOrig.y + rdy * tHit, rOrig.z + rdz * tHit };
            }
        }
        // B. Police Units
        for (size_t piU = 0; piU < policeUnits.size(); ++piU)
        {
            const auto& pu = policeUnits[piU];
            if (pu.hp <= 0.0f) continue;
            float tHit = 0.0f;
            if (rayCylinderHit(pu.pos, pu.isCruiser ? 2.1f : 0.95f, pu.isCruiser ? 2.0f : 2.0f, bestT, tHit))
            {
                bestT = tHit; bestKind = HitKind::Police; bestIdx = static_cast<int>(piU);
                bestPt = { rOrig.x + rdx * tHit, rOrig.y + rdy * tHit, rOrig.z + rdz * tHit };
            }
        }
        // C. Pedestrians
        for (size_t peI = 0; peI < pedestrians.size(); ++peI)
        {
            const auto& ped = pedestrians[peI];
            if (ped.state == PedState::KnockedOut) continue;
            float tHit = 0.0f;
            if (rayCylinderHit(ped.pos, 0.85f, 1.95f, bestT, tHit))
            {
                bestT = tHit; bestKind = HitKind::Ped; bestIdx = static_cast<int>(peI);
                bestPt = { rOrig.x + rdx * tHit, rOrig.y + rdy * tHit, rOrig.z + rdz * tHit };
            }
        }
        // D. PvP Players outside Arena
        if (!p.inArenaZone)
        {
            for (int oi = 0; oi < MAX_LOCAL_PLAYERS; ++oi)
            {
                if (&players[oi] == &p || players[oi].inArenaZone) continue;
                float tHit = 0.0f;
                if (rayCylinderHit(players[oi].pos, 0.95f, 2.0f, bestT, tHit))
                {
                    bestT = tHit; bestKind = HitKind::Player; bestIdx = oi;
                    bestPt = { rOrig.x + rdx * tHit, rOrig.y + rdy * tHit, rOrig.z + rdz * tHit };
                }
            }
        }
        // E. Vehicles (firearms deal real HP damage, crumple denting, sparks/fire, and explosive wreck!)
        if (magIdx >= 0)
        {
            for (size_t vi = 0; vi < vehicles.size(); ++vi)
            {
                const auto& v = vehicles[vi];
                if (v.driverPlayerIdx == p.playerIndex) continue;
                float tHit = 0.0f;
                if (rayCylinderHit(v.pos, std::max(v.halfW, v.halfL) + 0.25f, 2.1f, bestT, tHit))
                {
                    bestT = tHit; bestKind = HitKind::Vehicle; bestIdx = static_cast<int>(vi);
                    bestPt = { rOrig.x + rdx * tHit, rOrig.y + rdy * tHit, rOrig.z + rdz * tHit };
                }
            }
            // F. Destructible Buildings (guns chip & damage walls, spawning sparks, dust & scorch/breach!)
            for (size_t bi = 0; bi < destructibleBuildings.size(); ++bi)
            {
                const auto& b = destructibleBuildings[bi];
                if (b.collapsed) continue;
                float minX = b.center.x - b.width * 0.5f, maxX = b.center.x + b.width * 0.5f;
                float minZ = b.center.z - b.depth * 0.5f, maxZ = b.center.z + b.depth * 0.5f;
                float minY = b.center.y, maxY = b.center.y + b.height;
                float tmin = 0.0f, tmax = bestT;
                auto slab = [&](float ro, float rd, float bmin, float bmax) {
                    if (std::fabs(rd) < 1e-5f) return (ro >= bmin && ro <= bmax);
                    float inv = 1.0f / rd;
                    float t1 = (bmin - ro) * inv, t2 = (bmax - ro) * inv;
                    if (t1 > t2) std::swap(t1, t2);
                    tmin = std::max(tmin, t1); tmax = std::min(tmax, t2);
                    return tmin <= tmax;
                };
                if (slab(rOrig.x, rdx, minX, maxX) && slab(rOrig.y, rdy, minY, maxY) && slab(rOrig.z, rdz, minZ, maxZ) && tmin > 0.2f && tmin < bestT)
                {
                    bestT = tmin; bestKind = HitKind::Building; bestIdx = static_cast<int>(bi);
                    bestPt = { rOrig.x + rdx * tmin, rOrig.y + rdy * tmin, rOrig.z + rdz * tmin };
                    float nx = (std::fabs(bestPt.x - minX) < 0.15f) ? -1.0f : ((std::fabs(bestPt.x - maxX) < 0.15f) ? 1.0f : 0.0f);
                    float nz = (std::fabs(bestPt.z - minZ) < 0.15f) ? -1.0f : ((std::fabs(bestPt.z - maxZ) < 0.15f) ? 1.0f : 0.0f);
                    bestNrm = (nx != 0.0f || nz != 0.0f) ? XMFLOAT3{ nx, 0.0f, nz } : XMFLOAT3{ -rdx, 0.0f, -rdz };
                }
            }
            // G. World Resources (trees/rocks)
            for (size_t ri = 0; ri < resources.size(); ++ri)
            {
                const auto& r = resources[ri];
                if (r.remaining <= 0) continue;
                float tHit = 0.0f;
                if (rayCylinderHit(r.pos, 1.15f, r.isMineral ? 1.8f : r.treeHeight, bestT, tHit))
                {
                    bestT = tHit; bestKind = HitKind::Resource; bestIdx = static_cast<int>(ri);
                    bestPt = { rOrig.x + rdx * tHit, rOrig.y + rdy * tHit, rOrig.z + rdz * tHit };
                }
            }
        }

        if (bestKind == HitKind::Dino && bestIdx >= 0)
        {
            auto& wd = wildDinos[bestIdx];
            wd.hp -= dmg;
            wd.hitFlashTimer = 0.28f;
            wd.staggerTimer = 0.35f;
            wd.aggro = true;
            wd.targetPlayerIdx = p.playerIndex;
            SpawnBloodBurst(bestPt, 8);
            SpawnDustBurst(bestPt, bestNrm, 4);
            audio.Play(SfxId::BattleHit, 0.88f, 0.95f);
            if (wd.hp <= 0.0f)
            {
                wd.respawnTimer = 45.0f;
                wd.aggro = false;
                p.coins += 65;
                AwardXp(p, 70, audio);
                AdvanceCareer(p, "predator_handle", 1, audio);
                if (wd.isDevonApexBoss) AdvanceCareer(p, "arena_win", 1, audio);
                p.toastText = "Defeated wild " + species[wd.speciesIdx].name + "! +65 Coins";
                p.toastTimer = 3.5f;
                audio.Play(SfxId::CoinReward, 0.8f, 1.1f);
            }
            else
            {
                p.toastText = "Hit wild " + species[wd.speciesIdx].name + " (HP " + std::to_string((int)wd.hp) + ")";
                p.toastTimer = 1.5f;
            }
            return;
        }
        else if (bestKind == HitKind::Police && bestIdx >= 0)
        {
            auto& pu = policeUnits[bestIdx];
            pu.hp -= dmg;
            pu.hitFlashTimer = 0.35f;
            pu.hitReactTimer = 0.45f;
            pu.hitReactDir = ((p.punchCombo % 2) == 0) ? 1.0f : -1.0f;
            pu.staggerTimer = 0.65f;
            if (p.equippedTool == ToolSlot::HandsRoar)
            {
                hitStopTimer = std::max(hitStopTimer, (p.punchCombo == 2) ? 0.085f : 0.055f);
                p.meleeContactAlign = 1.0f;
                float side = ((pu.pos.x - p.pos.x) * std::cos(p.yaw) - (pu.pos.z - p.pos.z) * std::sin(p.yaw));
                pu.hitReactDir = (side >= 0.0f) ? 1.0f : -1.0f;
            }
            pu.attackCooldown = std::max(pu.attackCooldown, 0.65f);
            p.bustProgress = 0.0f;
            float kdx = pu.pos.x - p.pos.x, kdz = pu.pos.z - p.pos.z;
            float kdl = std::max(0.1f, std::sqrt(kdx * kdx + kdz * kdz));
            pu.velX = (kdx / kdl) * 7.8f;
            pu.velZ = (kdz / kdl) * 7.8f;
            SpawnImpactSparks(bestPt, { kdx / kdl, 0.45f, kdz / kdl }, 7, { 1.0f, 0.90f, 0.55f, 1.0f });
            SpawnBloodBurst(bestPt, 6);
            audio.Play(SfxId::BattleHit, 0.90f, 0.96f);
            AddWantedHeat(p, 55.0f, audio);
            if (pu.hp <= 0.0f)
            {
                AwardXp(p, 45, audio);
                AdvanceCareer(p, "defeat_enemy", 1, audio);
                p.toastText = pu.isCruiser ? "Disabled Police Cruiser! (+45 XP)" : "Took down Police Officer! (+45 XP)";
                p.toastTimer = 2.5f;
            }
            return;
        }
        else if (bestKind == HitKind::Ped && bestIdx >= 0)
        {
            auto& ped = pedestrians[bestIdx];
            ped.hp -= dmg;
            ped.hitFlashTimer = 0.35f;
            ped.hitReactTimer = 0.45f;
            ped.hitReactDir = ((p.punchCombo % 2) == 0) ? 1.0f : -1.0f;
            ped.staggerTimer = 0.55f;
            if (p.equippedTool == ToolSlot::HandsRoar)
            {
                // v4.4.0 strike-target contact alignment + brief hit-stop + directional reaction
                hitStopTimer = std::max(hitStopTimer, (p.punchCombo == 2) ? 0.085f : 0.055f);
                p.meleeContactAlign = 1.0f;
                float side = ((ped.pos.x - p.pos.x) * std::cos(p.yaw) - (ped.pos.z - p.pos.z) * std::sin(p.yaw));
                ped.hitReactDir = (side >= 0.0f) ? 1.0f : -1.0f;
                if (p.punchCombo == 2 && ped.hp > 0.0f)
                {
                    ped.staggerTimer = 1.05f;
                    ped.velX *= 1.45f; ped.velZ *= 1.45f;
                }
            }
            ped.targetPlayerIdx = p.playerIndex;
            float dx = ped.pos.x - p.pos.x, dz = ped.pos.z - p.pos.z;
            float dl = std::max(0.1f, std::sqrt(dx * dx + dz * dz));
            ped.velX = (dx / dl) * 7.5f;
            ped.velZ = (dz / dl) * 7.5f;
            SpawnBloodBurst(bestPt, 6);
            audio.Play(SfxId::BattleHit, 0.72f, 1.05f);
            AddWantedHeat(p, 35.0f, audio);
            if (ped.hp <= 0.0f)
            {
                ped.state = PedState::KnockedOut;
                ped.koTimer = 30.0f;
                cashPickups.push_back({ { ped.pos.x, 0.35f, ped.pos.z }, 20, false, false });
                p.toastText = "KNOCKED OUT PEDESTRIAN! (Dropped Cash)";
                p.toastTimer = 2.0f;
            }
            else
            {
                ped.state = ped.tough ? PedState::Fight : PedState::Flee;
                ped.stateTimer = 14.0f;
            }
            return;
        }
        else if (bestKind == HitKind::Player && bestIdx >= 0)
        {
            PlayerState& o = players[bestIdx];
            o.hp = std::max(10.0f, o.hp - dmg * 0.65f);
            o.toastText = "Attacked by P" + std::to_string(p.playerIndex + 1) + "!";
            o.toastTimer = 1.8f;
            audio.Play(SfxId::BattleHit, 0.8f, 1.05f);
            AddWantedHeat(p, 35.0f, audio);
            return;
        }
        else if (bestKind == HitKind::Vehicle && bestIdx >= 0)
        {
            auto& v = vehicles[bestIdx];
            v.hp = std::max(0.0f, v.hp - dmg * 0.55f);
            ApplyVehiclePressurePointImpact(v, bestPt, { rdx * 4.5f, rdz * 4.5f }, std::clamp(dmg * 0.14f, 4.0f, 14.0f), 0.75f, audio);
            SpawnImpactSparks(bestPt, bestNrm, 10, { 1.0f, 0.82f, 0.25f, 1.0f });
            v.smokeTimer = std::max(v.smokeTimer, 4.0f);
            if (v.hp < v.maxHp * 0.45f) { v.onFire = true; v.fireStage = std::max(v.fireStage, 2); v.fireTimer = std::max(v.fireTimer, 6.0f); }
            if (v.hp <= 0.0f && !v.wrecked)
            {
                v.wrecked = true; v.onFire = true; v.fireStage = 3; v.burnTimer = 20.0f;
                TriggerRpgExplosion({ v.pos.x, v.pos.y + 0.9f, v.pos.z }, { 0.0f, 1.0f, 0.0f }, p.playerIndex, audio);
            }
            if (!p.inArenaZone) AddWantedHeat(p, 25.0f, audio);
            return;
        }
        else if (bestKind == HitKind::Building && bestIdx >= 0)
        {
            float bIntensity = std::clamp(dmg / 110.0f, 0.28f, 0.85f);
            SpawnImpactSparks(bestPt, bestNrm, 8, { 0.95f, 0.88f, 0.65f, 1.0f });
            TriggerBuildingImpact({ bestPt.x, 0.0f, bestPt.z }, bestNrm, bIntensity, &p, audio, bestPt.y);
            return;
        }
        else if (bestKind == HitKind::Resource && bestIdx >= 0)
        {
            auto& r = resources[bestIdx];
            r.shakeTimer = 0.35f;
            r.remaining = std::max(0, r.remaining - 1);
            SpawnImpactSparks(bestPt, bestNrm, 8, r.isMineral ? XMFLOAT4{ 1.0f, 0.86f, 0.32f, 1.0f } : XMFLOAT4{ 0.62f, 0.42f, 0.22f, 1.0f });
            if (r.remaining <= 0) { r.respawnTimer = 45.0f; r.falling = !r.isMineral; r.fallYaw = p.yaw; }
            return;
        }
        // Causing street chaos outside Arena (roaring/attacking on busy city streets) can draw 1-star police attention!
        if (!p.inArenaZone && p.ridingDinoIdx >= 0)
            AddWantedHeat(p, 0.55f, audio);
        float pitch = (!p.dinos.empty()) ? species[p.dinos[p.activeDinoIdx].speciesIdx].roarPitch : 1.0f;
        audio.Play(SfxId::DinoRoar, 0.7f, pitch);
    }
}

void GameplayState::UpdateLookAtPrompt(PlayerState& p, const XMFLOAT3& camPos, const XMFLOAT3& camFwd)
{
    p.promptKind = PromptKind::None;
    p.promptText.clear();
    p.promptTargetIdx = -1;

    if (p.ridingDinoIdx >= 0) return;

    float bestDist = 1e9f;
    auto consider = [&](PromptKind kind, const std::string& text, const XMFLOAT3& pos, int idx, float maxDist) {
        float d = physics::Dist2D(p.pos, pos);
        if (d < maxDist && d < bestDist && physics::IsLookingAt(camPos, camFwd, { pos.x, pos.y + 1.2f, pos.z }, maxDist + 8.0f, 0.68f))
        {
            bestDist = d;
            p.promptKind = kind;
            p.promptText = text;
            p.promptWorldPos = { pos.x, pos.y + 1.8f, pos.z };
            p.promptTargetIdx = idx;
        }
    };

    for (size_t i = 0; i < pedestrians.size(); ++i)
    {
        const auto& ped = pedestrians[i];
        if (ped.isCelebrity && ped.state != PedState::KnockedOut)
            consider(PromptKind::GreetCelebrity, "[A] Say Hi: " + ped.celebName, ped.pos, static_cast<int>(i), 7.5f);
    }
    for (size_t i = 0; i < eggs.size(); ++i)
    {
        if (!eggs[i].collected)
            consider(PromptKind::PickupEgg, "[X] Pick up " + species[eggs[i].speciesIdx].name + " Egg", eggs[i].pos, (int)i, 5.5f);
    }
    for (size_t i = 0; i < p.dinos.size(); ++i)
    {
        const auto& d = p.dinos[i];
        if (!d.isEgg && !d.knockedOut && d.hp > 0.0f)
            consider(PromptKind::MountDino, "[Y] Ride " + species[d.speciesIdx].name, d.pos, (int)i, 7.5f);
    }
    for (size_t i = 0; i < shops.size(); ++i)
    {
        consider(PromptKind::OpenShop, "[X] Enter " + shops[i].name, shops[i].worldPos, (int)i, 8.0f);
    }
    for (int i = 0; i < 2; ++i)
    {
        consider(PromptKind::OpenQuestBoard, "[X] Open Quest Board", questBoardPos[i], i, 6.5f);
    }
    if (p.houseLevel < 3)
    {
        consider(PromptKind::BuildHouse, "[X] Upgrade House (Stage " + std::to_string(p.houseLevel + 1) + ")", housePlotPos, 0, 8.5f);
    }
    if (p.inInstancedArena)
    {
        XMFLOAT3 exitGatePos = { ARENA_INST_X, 0.0f, ARENA_INST_Z + ARENA_INST_RADIUS - 5.0f };
        if (physics::Dist2D(p.pos, exitGatePos) < 12.0f)
        {
            p.promptKind = PromptKind::ExitArena;
            p.promptText = "[X] LEAVE BATTLE ARENA";
            p.promptWorldPos = { exitGatePos.x, 2.8f, exitGatePos.z };
            p.promptTargetIdx = 0;
        }
    }
    else if (p.inArenaZone && !p.arenaActive && p.promptKind == PromptKind::None)
    {
        p.promptKind = PromptKind::EnterArena;
        p.promptText = "[X] START ARENA BATTLE";
        p.promptWorldPos = { p.pos.x, p.pos.y + 2.4f, p.pos.z };
        p.promptTargetIdx = 0;
    }
    if (careerChapter >= 0 && careerChapter < static_cast<int>(careerChapters.size()))
    {
        const auto& ch = careerChapters[careerChapter];
        consider(PromptKind::CareerMission, "[X] " + ch.title, ch.markerPos, careerChapter, 8.5f);
    }

    // v2.4: Buyable OKC Houses & Home Stash (proximity OR look-at so porches are effortless to use!)
    for (size_t hi = 0; hi < houses.size(); ++hi)
    {
        const auto& h = houses[hi];
        float d = physics::Dist2D(p.pos, h.pos);
        if (d < 12.5f && d < bestDist &&
            (d < 8.5f || physics::IsLookingAt(camPos, camFwd, { h.pos.x, h.pos.y + 1.8f, h.pos.z }, 20.0f, 0.55f)))
        {
            bestDist = d;
            p.promptKind = PromptKind::BuyOrOpenHouse;
            if (h.ownerPlayerIdx == p.playerIndex) continue;
            p.promptText = (h.ownerPlayerIdx < 0)
                ? ("[X] BUY " + h.name + " (" + std::to_string(h.price) + "C) [LOCKED]")
                : (h.name + " (LOCKED - OWNED BY P" + std::to_string(h.ownerPlayerIdx + 1) + ")");
            p.promptWorldPos = { h.pos.x, h.pos.y + 2.4f, h.pos.z };
            p.promptTargetIdx = static_cast<int>(hi);
        }
    }

    // v2.5: OKC Customs Car Mod Garage (drive-in bay at x=260, z=180!)
    if (p.drivingVehicleIdx >= 0 && physics::Dist2D(p.pos, { 260.0f, 0.0f, 180.0f }) < 11.0f)
        consider(PromptKind::OpenModGarage, "[X] OKC CUSTOMS MOD GARAGE (UPGRADE / PAINT / REPAIR)", { 260.0f, 2.0f, 180.0f }, 0, 11.5f);

    // v2.5: Inside Walkable Interior -> Home Safe / Store Counter / ATM / Diner / Supply Crate!
    if (p.inInteriorSlot >= 0 && p.inInteriorSlot <= 9)
    {
        float hz = static_cast<float>(p.inInteriorSlot) * HOUSE_INST_Z_STEP;
        XMFLOAT3 spotPos = { HOUSE_INST_X - 3.6f, 0.0f, hz - 3.6f };
        if (p.inInteriorSlot < static_cast<int>(houses.size()))
            consider(PromptKind::HouseSafe, "[X] OPEN HOME SAFE (" + houses[p.inInteriorSlot].name + ")", spotPos, p.inInteriorSlot, 3.2f);
        else
        {
            static const char* kIntPrompts[5] = {
                "[X] BROWSE STORE COUNTER",
                "[X] USE OKC BANK ATM (DEPOSIT / WITHDRAW)",
                "[X] ORDER DINER MEAL (+45 HP / 25C)",
                "[X] CHECK SUPPLY CRATE (+WOOD/MINERALS)",
                "[X] AUTO SHOWROOM TOOL CHEST (+MEDKIT)"
            };
            consider(PromptKind::InteriorInteract, kIntPrompts[std::clamp(p.inInteriorSlot - 5, 0, 4)], { HOUSE_INST_X, 0.0f, hz - 3.4f }, p.inInteriorSlot, 3.4f);
        }
    }

    // v2.4: Real OKC Dealership Lot Cars (Speed/Power/Armor stats shown!)
    for (size_t vi = 0; vi < vehicles.size(); ++vi)
    {
        const auto& v = vehicles[vi];
        if (!v.forSale || v.driverPlayerIdx >= 0) continue;
        float d = physics::Dist2D(p.pos, v.pos);
        if (d < 6.5f && d < bestDist)
        {
            bestDist = d;
            p.promptKind = PromptKind::BuyDealershipCar;
            p.promptText = "[X] BUY (" + std::to_string(v.salePrice) + "C | SPD:" + std::to_string((int)v.maxSpeed) + " PWR:" + std::to_string((int)(v.mass * 50.0f)) + " HP:" + std::to_string((int)v.maxHp) + ") / [Y] STEAL";
            p.promptWorldPos = { v.pos.x, v.pos.y + 2.0f, v.pos.z };
            p.promptTargetIdx = static_cast<int>(vi);
        }
    }

    // v2.4: OKC Dino Street Race Start Arch
    if (!race.active)
    {
        float dRace = physics::Dist2D(p.pos, raceStartPos);
        if (dRace < 14.0f && dRace < bestDist)
        {
            bestDist = dRace;
            p.promptKind = PromptKind::EnterDinoRace;
            p.promptText = "[X] START OKC DINO STREET RACE";
            p.promptWorldPos = { raceStartPos.x, 3.0f, raceStartPos.z };
            p.promptTargetIdx = 0;
        }
    }

    // v2.4: Wild Dinosaur Bareback Rodeo Taming Prompt
    if (p.promptKind == PromptKind::None)
    {
        for (size_t wi = 0; wi < wildDinos.size(); ++wi)
        {
            const auto& wd = wildDinos[wi];
            if (wd.tamed || wd.respawnTimer > 0.0f) continue;
            float maxR = (wd.ropedTimer > 0.0f) ? 12.5f : 9.5f;
            float d = physics::Dist2D(p.pos, wd.pos);
            if (d < maxR && d < bestDist)
            {
                bestDist = d;
                const auto& sp = species[std::clamp(wd.speciesIdx, 0, static_cast<int>(species.size()) - 1)];
                p.promptKind = PromptKind::TameWildDino;
                p.promptText = "[RB] THROW DINO BALL TO TAME " + sp.name;
                p.promptWorldPos = { wd.pos.x, wd.pos.y + sp.targetHeight * 0.75f, wd.pos.z };
                p.promptTargetIdx = static_cast<int>(wi);
            }
        }
    }
}

void GameplayState::UpdatePlayer(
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
    float& inOutDaySpeed)
{
    PlayerState& p = players[pIdx];
    if (p.toastTimer > 0.0f) p.toastTimer -= dt;
    if (p.respawnTimer <= 0.0f) p.wastedFlag = false;
    UpdatePlayerGpsRoute(p, dt);
    if (p.attackFlash > 0.0f) p.attackFlash -= dt;
    if (p.dodgeTimer > 0.0f) p.dodgeTimer -= dt;
    if (p.cameraShakeTimer > 0.0f) p.cameraShakeTimer = std::max(0.0f, p.cameraShakeTimer - dt);
    if (p.damageFlashTimer > 0.0f) p.damageFlashTimer = std::max(0.0f, p.damageFlashTimer - dt);
    if (p.healFlashTimer > 0.0f) p.healFlashTimer = std::max(0.0f, p.healFlashTimer - dt);
    if (p.swingAnimTimer > 0.0f) p.swingAnimTimer = std::max(0.0f, p.swingAnimTimer - dt);
    if (p.punchComboTimer > 0.0f) p.punchComboTimer = std::max(0.0f, p.punchComboTimer - dt);
    if (p.meleeContactAlign > 0.0f) p.meleeContactAlign = std::max(0.0f, p.meleeContactAlign - dt * 3.2f);
    p.adsBlend += ((p.isAiming ? 1.0f : 0.0f) - p.adsBlend) * std::min(1.0f, dt * 12.0f);
    if (p.staggerTimer > 0.0f) p.staggerTimer = std::max(0.0f, p.staggerTimer - dt);
    if (p.arenaReentryCooldown > 0.0f) p.arenaReentryCooldown = std::max(0.0f, p.arenaReentryCooldown - dt);
    if (p.parkourRollTimer > 0.0f) p.parkourRollTimer = std::max(0.0f, p.parkourRollTimer - dt);
    if (p.ledgeGrabTimer > 0.0f) p.ledgeGrabTimer = std::max(0.0f, p.ledgeGrabTimer - dt);
    p.timeSinceLastDamage += dt;
    if (!p.arenaActive && p.respawnTimer <= 0.0f && p.timeSinceLastDamage >= cfg.healthRegenDelay && p.hp > 0.0f && p.hp < p.maxHp)
        p.hp = std::min(p.maxHp, p.hp + cfg.playerHealthRegenRate * dt);
    if (p.arenaPlayerAttackCooldown > 0.0f) p.arenaPlayerAttackCooldown -= dt;
    if (p.weaponFireCooldown > 0.0f) p.weaponFireCooldown = std::max(0.0f, p.weaponFireCooldown - dt);
    if (p.weaponRecoil > 0.0f) p.weaponRecoil = std::max(0.0f, p.weaponRecoil - 6.5f * dt);
    if (p.careActionTimer > 0.0f) p.careActionTimer = std::max(0.0f, p.careActionTimer - dt);
    if (p.howToTipTimer > 0.0f) p.howToTipTimer = std::max(0.0f, p.howToTipTimer - dt);
    if (p.menuNavCooldown > 0.0f) p.menuNavCooldown = std::max(0.0f, p.menuNavCooldown - dt);
    p.isAiming = in.holdLT && (p.drivingVehicleIdx < 0) && !p.climbing && !p.swimming;

    // Unlimited magazine reload timer
    if (p.reloadTimer > 0.0f)
    {
        p.reloadTimer -= dt;
        if (p.reloadTimer <= 0.0f)
        {
            p.reloadTimer = 0.0f;
            if (p.reloadWeaponIdx >= 0 && p.reloadWeaponIdx < 5)
            {
                ToolSlot ts = static_cast<ToolSlot>(static_cast<int>(ToolSlot::Pistol) + p.reloadWeaponIdx);
                p.magAmmo[p.reloadWeaponIdx] = GetWeaponMagSize(ts);
            }
            p.reloadWeaponIdx = -1;
            audio.Play(SfxId::ReloadClick, 0.7f, 1.2f);
        }
    }

    // Per-player mission-only cinematic letterbox cutscene (isolated to this viewport!)
    if (p.inCutscene)
    {
        p.cutsceneTimer += dt;
        if (in.btnB)
        {
            p.inCutscene = false;
            p.cutsceneBeats.clear();
            audio.Play(SfxId::UiClick, 0.5f, 0.9f);
        }
        else if (in.btnA || (p.cutsceneTimer > 7.5f))
        {
            p.cutsceneBeatIdx += 1;
            p.cutsceneTimer = 0.0f;
            audio.Play(SfxId::UiClick, 0.5f, 1.1f);
            if (p.cutsceneBeatIdx >= static_cast<int>(p.cutsceneBeats.size()))
            {
                p.inCutscene = false;
                p.cutsceneBeats.clear();
            }
        }
        return;
    }

    if (p.respawnTimer <= 0.0f && p.respawnFadeAlpha > 0.0f)
        p.respawnFadeAlpha = std::max(0.0f, p.respawnFadeAlpha - dt * 1.8f);

    if (p.respawnTimer > 0.0f)
    {
        p.respawnTimer -= dt;
        if (p.respawnTimer < 0.85f)
            p.respawnFadeAlpha = std::clamp(1.0f - (p.respawnTimer / 0.85f), 0.0f, 1.0f);
        if (p.respawnTimer <= 0.0f)
        {
            p.respawnTimer = 0.0f;
            p.respawnFadeAlpha = 1.0f;
            p.hp = p.maxHp;
            p.stamina = 100.0f;
            p.drivingVehicleIdx = -1;
            p.ridingDinoIdx = -1;
            if (p.respawnWasBusted)
            {
                float sx = -118.0f + p.playerIndex * 2.2f, sz = -118.0f;
                p.pos = { sx, physics::GetTerrainHeight(sx, sz), sz };
                p.respawnWasBusted = false;
            }
            else if (p.respawnWasArena || p.inInstancedArena)
            {
                p.inInstancedArena = false;
                p.inArenaZone = false;
                p.arenaActive = false;
                p.arenaNpcs.clear();
                p.arenaReentryCooldown = 3.5f;
                float sx = arenaCenter.x, sz = arenaCenter.z + arenaRadius + 16.0f;
                p.pos = { sx, physics::GetTerrainHeight(sx, sz), sz };
            }
            else if (p.houseLevel >= 1)
            {
                float sx = housePlotPos.x, sz = housePlotPos.z - 6.0f;
                p.pos = { sx, physics::GetTerrainHeight(sx, sz), sz };
            }
            else
            {
                float sx = -3.0f + p.playerIndex * 2.5f, sz = 18.0f;
                p.pos = { sx, physics::GetTerrainHeight(sx, sz), sz };
            }
            p.respawnBanner.clear();
        }
        return;
    }

    // GTA / CoD Menu toggles: Menu = Pause, View / D-Pad Left = Full-City Map, D-Pad Up = Inventory, D-Pad Down = Dino Care
    if (p.menu == MenuMode::None)
    {
        if (in.btnMenu) { p.menu = MenuMode::Pause; p.menuCursor = 0; audio.Play(SfxId::UiClick, 0.5f, 1.0f); return; }
        if (in.btnView || in.dpadLeft) { p.menu = MenuMode::WorldMap; p.menuCursor = 0; p.mapPanX = std::clamp(p.pos.x, -1100.0f, 1100.0f); p.mapPanZ = std::clamp(p.pos.z, -1100.0f, 1100.0f); p.mapZoom = 1.15f; audio.Play(SfxId::UiClick, 0.5f, 1.05f); return; }
        if (in.dpadUp)  { p.menu = MenuMode::Inventory; p.menuCursor = 0; p.menuScroll = 0; audio.Play(SfxId::UiClick, 0.5f, 1.0f); return; }
        if (in.dpadDown){ p.menu = MenuMode::DinoCare; p.menuCursor = 0; audio.Play(SfxId::UiClick, 0.5f, 1.0f); return; }
    }
    else
    {
        if (p.menu == MenuMode::ArenaModeSelect || p.menu == MenuMode::TrainerPrep || p.menu == MenuMode::PokemonBattle ||
            p.menu == MenuMode::PokemonSwitch || p.menu == MenuMode::PokemonBetween)
        {
            HandlePokemonMenuInput(p, in, audio);
            return;
        }
        HandleMenuInput(p, in, audio, outRequestSave, outRequestUpdateCheck, outRequestExit, outRequestNewGame, inOutDaySpeed);
        return;
    }

    // Cycle equipped owned tool/weapon (LB / RB, skipping unowned Armory weapons!)
    auto cycleTool = [&](int dir) {
        int total = static_cast<int>(ToolSlot::Count);
        int cur = static_cast<int>(p.equippedTool);
        for (int step = 1; step <= total; ++step)
        {
            int cand = (cur + dir * step + total) % total;
            if ((p.ownedWeaponsMask & (1u << cand)) != 0)
            {
                p.equippedTool = static_cast<ToolSlot>(cand);
                break;
            }
        }
    };
    // v4.0.0: Decay Dino Field Ability cooldowns, Pack Scent & quadratic camera trauma
    if (p.fieldAbilityCooldown > 0.0f)    p.fieldAbilityCooldown = std::max(0.0f, p.fieldAbilityCooldown - dt);
    if (p.fieldAbilityActiveTimer > 0.0f) p.fieldAbilityActiveTimer = std::max(0.0f, p.fieldAbilityActiveTimer - dt);
    if (p.packScentTimer > 0.0f)          p.packScentTimer = std::max(0.0f, p.packScentTimer - dt);
    if (p.cameraTrauma > 0.0f)            p.cameraTrauma = std::max(0.0f, p.cameraTrauma - 1.35f * dt);
    p.steerLookAhead += (std::clamp(in.moveX * 0.95f, -0.95f, 0.95f) - p.steerLookAhead) * std::min(1.0f, 5.0f * dt);

    // Trigger active Dino Field Ability via chorded [LB+RB] OR [X] while mounted on a dino (when not interacting with a prompt)
    bool lbRbChord = (in.holdLB && in.btnRB) || (in.holdRB && in.btnLB) || (in.btnLB && in.btnRB);
    bool mountedXAbility = (in.btnX && p.ridingDinoIdx >= 0 && p.promptKind == PromptKind::None);
    bool trigFieldAbility = (lbRbChord || mountedXAbility);
    bool consumedXForAbility = false;
    if (trigFieldAbility && !p.dinos.empty())
    {
        TriggerDinoFieldAbility(p, lastActivePlayers, colliders, audio);
        if (mountedXAbility) consumedXForAbility = true;
    }
    else
    {
        if (in.btnLB) { cycleTool(-1); audio.Play(SfxId::UiClick, 0.45f, 0.95f); }
        if (in.btnRB) { cycleTool(+1); audio.Play(SfxId::UiClick, 0.45f, 1.05f); }
    }

    // RS click: 4-mode camera perspective cycle (WIDE / FAR / CLOSE / FIRST-PERSON)
    if (in.btnRS)
    {
        p.cameraMode = (p.cameraMode + 1) % 4;
        static const char* kCamNames[4] = { "WIDE", "FAR", "CLOSE", "FIRST-PERSON" };
        p.toastText = std::string("CAMERA: ") + kCamNames[p.cameraMode];
        p.toastTimer = 1.8f;
        audio.Play(SfxId::UiClick, 0.5f, 1.15f);
    }

    // D-Pad Right: Quick Dino Commands (PROTECT ME / STAY HERE / RUN AWAY / ATTACK TARGET)
    if (in.dpadRight && !p.dinos.empty())
    {
        int di = std::clamp(p.activeDinoIdx, 0, static_cast<int>(p.dinos.size()) - 1);
        auto& d = p.dinos[di];
        d.command = (d.command + 1) % 4;
        d.following = (d.command != 1);
        static const char* kCmdNames[4] = { "PROTECT ME", "STAY HERE", "RUN AWAY / FLEE!", "ATTACK TARGET!" };
        p.toastText = species[d.speciesIdx].name + " CMD: " + kCmdNames[d.command];
        p.toastTimer = 2.6f;
        audio.Play(d.command == 3 ? SfxId::DinoRoar : SfxId::UiClick, 0.65f, 1.05f);
    }

    // Full 360-degree free-orbit lookaround & wide vertical pitch!
    float yawSens   = (p.isAiming ? cfg.cameraSensitivityX * 0.58f : cfg.cameraSensitivityX) * userCameraSensMul;
    float pitchSens = (p.isAiming ? cfg.cameraSensitivityY * 0.58f : cfg.cameraSensitivityY) * userCameraSensMul;
    if (p.drivingVehicleIdx < 0)
    {
        p.camYaw += in.lookX * yawSens * dt;
        p.rearLookOffset = 0.0f;
    }
    p.camPitch = std::clamp(p.camPitch - in.lookY * pitchSens * dt, -0.85f, 1.25f);

    // v3.2.0 audit fix: aim ray follows the rendered third-person camera (over-the-shoulder LT aim
    // and right-offset hip camera), not the unshifted player centerline.
    ComputePlayerAimRay(p, in.holdLT, colliders, true);

    // v2.4: Active Bareback Rodeo Taming Mini-Game!
    if (p.tamingWildIdx >= 0)
    {
        if (UpdateBarebackTaming(p, in, dt, totalTime, colliders, audio))
            return;
    }

    // v3.1.0: Smooth animated car door entry/exit (no instant teleport!)
    if (p.carAnimPhase != 0)
    {
        if (p.carAnimVehicleIdx < 0 || p.carAnimVehicleIdx >= static_cast<int>(vehicles.size()) || vehicles[p.carAnimVehicleIdx].wrecked)
        {
            // v3.1.0 audit fix: a wreck mid-entry/exit must release the driver lock, otherwise
            // driverPlayerIdx stays set and nobody can ever enter this vehicle again.
            if (p.carAnimVehicleIdx >= 0 && p.carAnimVehicleIdx < static_cast<int>(vehicles.size()))
            {
                auto& wv = vehicles[p.carAnimVehicleIdx];
                if (wv.driverPlayerIdx == p.playerIndex) { wv.driverPlayerIdx = -1; wv.parked = true; }
                wv.driverDoorAngle = 0.0f;
            }
            p.carAnimPhase = 0; p.carAnimVehicleIdx = -1;
        }
        else
        {
            auto& v = vehicles[p.carAnimVehicleIdx];
            v.velX *= std::exp(-6.0f * dt); v.velZ *= std::exp(-6.0f * dt); v.speed *= std::exp(-6.0f * dt);
            float fx = std::sin(v.yaw), fz = std::cos(v.yaw);
            float rx = std::cos(v.yaw), rz = -std::sin(v.yaw);
            XMFLOAT3 doorOut = { v.pos.x - rx * (v.halfW + 0.72f) + fx * 0.14f, v.pos.y, v.pos.z - rz * (v.halfW + 0.72f) + fz * 0.14f };
            XMFLOAT3 seatIn  = { v.pos.x - rx * (v.halfW * 0.42f) + fx * 0.08f, v.pos.y + 0.08f, v.pos.z - rz * (v.halfW * 0.42f) + fz * 0.08f };
            doorOut.y = physics::GetSurfaceHeight(doorOut.x, doorOut.z, v.pos.y);

            p.carAnimTimer += dt;
            if (p.carAnimPhase == 1)
            {
                const float T = 0.76f;
                float t = p.carAnimTimer;
                if (t < 0.28f)
                {
                    float u = std::clamp(t / 0.28f, 0.0f, 1.0f);
                    p.pos.x += (doorOut.x - p.pos.x) * std::min(1.0f, 12.0f * dt);
                    p.pos.z += (doorOut.z - p.pos.z) * std::min(1.0f, 12.0f * dt);
                    p.pos.y = doorOut.y;
                    p.yaw = v.yaw + 1.57079f;
                    v.driverDoorAngle = u * 1.08f;
                    p.isMoving = true; p.moveSpeed = 2.4f; p.animTime += dt * 1.15f;
                }
                else if (t < 0.58f)
                {
                    float u = std::clamp((t - 0.28f) / 0.30f, 0.0f, 1.0f);
                    float sm = u * u * (3.0f - 2.0f * u);
                    p.pos.x = doorOut.x + (seatIn.x - doorOut.x) * sm;
                    p.pos.y = doorOut.y + (seatIn.y - doorOut.y) * sm;
                    p.pos.z = doorOut.z + (seatIn.z - doorOut.z) * sm;
                    p.yaw = v.yaw + (1.0f - sm) * 1.57079f;
                    v.driverDoorAngle = 1.08f;
                    p.isMoving = true; p.moveSpeed = 1.8f; p.animTime += dt;
                }
                else
                {
                    float u = std::clamp((t - 0.58f) / (T - 0.58f), 0.0f, 1.0f);
                    p.pos = seatIn; p.yaw = v.yaw;
                    v.driverDoorAngle = (1.0f - u) * 1.08f;
                    p.isMoving = false; p.moveSpeed = 0.0f;
                    if (!p.carDoorCloseSfxDone && u > 0.35f) { p.carDoorCloseSfxDone = true; audio.Play(SfxId::CarDoorClose, 0.85f, 1.0f); }
                }
                if (t >= T)
                {
                    v.driverDoorAngle = 0.0f;
                    p.drivingVehicleIdx = p.carAnimVehicleIdx;
                    p.carAnimPhase = 0; p.carAnimVehicleIdx = -1;
                    p.pos = v.pos; p.yaw = v.yaw;
                }
            }
            else
            {
                const float T = 0.70f;
                float t = p.carAnimTimer;
                if (t < 0.22f)
                {
                    float u = std::clamp(t / 0.22f, 0.0f, 1.0f);
                    p.pos = seatIn; p.yaw = v.yaw;
                    v.driverDoorAngle = u * 1.08f;
                    p.isMoving = false; p.moveSpeed = 0.0f;
                }
                else if (t < 0.50f)
                {
                    float u = std::clamp((t - 0.22f) / 0.28f, 0.0f, 1.0f);
                    float sm = u * u * (3.0f - 2.0f * u);
                    p.pos.x = seatIn.x + (doorOut.x - seatIn.x) * sm;
                    p.pos.y = seatIn.y + (doorOut.y - seatIn.y) * sm;
                    p.pos.z = seatIn.z + (doorOut.z - seatIn.z) * sm;
                    p.yaw = v.yaw - sm * 1.57079f;
                    v.driverDoorAngle = 1.08f;
                    p.isMoving = true; p.moveSpeed = 2.0f; p.animTime += dt;
                }
                else
                {
                    float u = std::clamp((t - 0.50f) / (T - 0.50f), 0.0f, 1.0f);
                    p.pos = doorOut;
                    v.driverDoorAngle = (1.0f - u) * 1.08f;
                    p.isMoving = false; p.moveSpeed = 0.0f;
                    if (!p.carDoorCloseSfxDone && u > 0.35f) { p.carDoorCloseSfxDone = true; audio.Play(SfxId::CarDoorClose, 0.85f, 1.0f); }
                }
                if (t >= T)
                {
                    v.driverDoorAngle = 0.0f;
                    v.driverPlayerIdx = -1; v.parked = true;
                    p.carAnimPhase = 0; p.carAnimVehicleIdx = -1;
                    // v3.1.0 audit fix: never drop the exiting player inside a building or water.
                    auto exitBlocked = [&](const XMFLOAT3& c) {
                        float wy = 0.0f;
                        if (GetWaterSurfaceY(c.x, c.z, wy)) return true;
                        for (const auto& b : colliders)
                        {
                            if (c.y >= b.maxPt.y - 0.65f) continue;
                            const float r = 0.45f;
                            float cx = std::clamp(c.x, b.minPt.x - r, b.maxPt.x + r);
                            float cz = std::clamp(c.z, b.minPt.z - r, b.maxPt.z + r);
                            float dx = c.x - cx, dz = c.z - cz;
                            if (dx * dx + dz * dz < 1e-6f) return true;
                            // inside expanded box
                            if (c.x > b.minPt.x - r && c.x < b.maxPt.x + r && c.z > b.minPt.z - r && c.z < b.maxPt.z + r) return true;
                        }
                        return false;
                    };
                    XMFLOAT3 exitPos = doorOut;
                    if (exitBlocked(exitPos))
                    {
                        const float side = v.halfW + 0.72f;
                        const float ends = v.halfL + 0.9f;
                        const XMFLOAT3 cands[4] = {
                            { v.pos.x + rx * side, v.pos.y, v.pos.z + rz * side },          // passenger side
                            { v.pos.x - fx * ends, v.pos.y, v.pos.z - fz * ends },          // behind car
                            { v.pos.x + fx * ends, v.pos.y, v.pos.z + fz * ends },          // ahead of car
                            { v.pos.x - rx * (side + 1.6f), v.pos.y, v.pos.z - rz * (side + 1.6f) } // farther driver side
                        };
                        bool placed = false;
                        for (const auto& c : cands)
                        {
                            if (!exitBlocked(c)) { exitPos = c; placed = true; break; }
                        }
                        if (!placed)
                        {
                            for (int ring = 1; ring <= 12 && !placed; ++ring)
                            {
                                for (int k = 0; k < 12 && !placed; ++k)
                                {
                                    float a = static_cast<float>(k) * 0.5235988f;
                                    XMFLOAT3 c = { v.pos.x + std::cos(a) * (side + ring * 0.8f), v.pos.y, v.pos.z + std::sin(a) * (side + ring * 0.8f) };
                                    if (!exitBlocked(c)) { exitPos = c; placed = true; }
                                }
                            }
                        }
                        exitPos.y = physics::GetSurfaceHeight(exitPos.x, exitPos.z, v.pos.y);
                    }
                    p.pos = exitPos; p.grounded = true; p.velY = 0.0f;
                }
            }
            return;
        }
    }

    if (p.drivingVehicleIdx >= 0 && p.drivingVehicleIdx < static_cast<int>(vehicles.size()))
    {
        if (in.btnY) { HandleMountToggle(p, audio); return; }
        auto& v = vehicles[p.drivingVehicleIdx];
        if (v.wrecked) { p.drivingVehicleIdx = -1; v.driverPlayerIdx = -1; return; }
        v.driverDoorAngle *= std::exp(-12.0f * dt);

        const VehTune& tune = GetVehTune(v.kind, v.isPolice);
        float hpRatio = v.hp / std::max(1.0f, v.maxHp);
        float sputterMul = (hpRatio < 0.35f) ? (0.62f + 0.18f * std::sin(totalTime * 19.0f)) : 1.0f;
        float vehMaxSpd = ((v.maxSpeed > 5.0f) ? v.maxSpeed : 27.0f) * (hpRatio < 0.35f ? 0.68f : 1.0f);
        float a0 = tune.a0 * sputterMul * (1.0f + 0.15f * static_cast<float>(std::clamp(v.turboTier, 0, 3))) * (1.0f + 0.06f * static_cast<float>(std::clamp(v.engineTier, 0, 3)));

        bool handbrake = in.holdA || in.btnRB;
        if (in.btnB) audio.Play(SfxId::CarHorn, 0.85f, 1.0f);

        // v4.4.0: True progressive analog Xbox trigger curves (pow 1.35) — gentle squeeze cruises smoothly, full squeeze launches/locks hard!
        float rtRaw = std::clamp(in.triggerRT, 0.0f, 1.0f);
        float ltRaw = std::clamp(in.triggerLT, 0.0f, 1.0f);
        float throttle   = (rtRaw > 0.02f) ? std::pow(rtRaw, 1.35f) : (in.holdRT ? 1.0f : 0.0f);
        float brakePedal = (ltRaw > 0.02f) ? std::pow(ltRaw, 1.35f) : (in.holdLT ? 1.0f : 0.0f);
        float muSurface = 1.0f - 0.28f * std::clamp(weather.wetness, 0.0f, 1.0f);

        float fx = std::sin(v.yaw), fz = std::cos(v.yaw);
        float rx = std::cos(v.yaw), rz = -std::sin(v.yaw);
        float fwdVel = v.velX * fx + v.velZ * fz;
        float latVel = v.velX * rx + v.velZ * rz;
        if (v.velX == 0.0f && v.velZ == 0.0f && std::fabs(v.speed) > 0.01f) fwdVel = v.speed;

        float prevFwd = fwdVel;
        const float mKg = tune.massKg;
        float sgn = (fwdVel >= 0.0f) ? 1.0f : -1.0f;

        float vTop = std::max(tune.topSpeed, vehMaxSpd + 4.0f);
        float Fdrive = 0.0f;
        if (throttle > 0.0f && !v.rolledOver)
        {
            float ratio = std::clamp(fwdVel / vTop, 0.0f, 1.0f);
            Fdrive = throttle * mKg * a0 * std::clamp(1.0f - ratio * ratio, 0.06f, 1.0f);
            float tractionMax = muSurface * tune.driveFront * mKg * 9.81f * 2.25f;
            Fdrive = std::min(Fdrive, tractionMax);
        }
        float Fdrag = 0.5f * 1.225f * tune.cdA * fwdVel * std::fabs(fwdVel);
        float Froll = (std::fabs(fwdVel) > 0.15f) ? 0.013f * mKg * 9.81f * sgn : 0.0f;
        float Fbrake = 0.0f;
        bool reversing = false;
        if (brakePedal > 0.0f)
        {
            if (fwdVel > 0.3f) Fbrake = brakePedal * mKg * tune.brakeDecel * muSurface;
            else { reversing = true; }
        }
        if (handbrake && std::fabs(fwdVel) > 0.3f) Fbrake += mKg * tune.brakeDecel * 0.42f * muSurface;

        float hAhead = physics::GetSurfaceHeight(v.pos.x + fx * 1.2f, v.pos.z + fz * 1.2f, v.pos.y);
        float hBehind = physics::GetSurfaceHeight(v.pos.x - fx * 1.2f, v.pos.z - fz * 1.2f, v.pos.y);
        float slope = std::clamp((hAhead - hBehind) / 2.4f, -0.35f, 0.35f);
        float Fgrade = mKg * 9.81f * slope;

        float Flong = Fdrive - Fdrag - Froll - Fbrake * sgn - Fgrade;
        if (v.airborne) Flong = -Fdrag * 0.3f;
        fwdVel += (Flong / mKg) * dt;
        if (reversing && !v.rolledOver)
            fwdVel = std::max(-12.5f, fwdVel - 5.2f * brakePedal * dt);
        if (throttle <= 0.0f && brakePedal <= 0.0f && std::fabs(fwdVel) < 0.25f && std::fabs(slope) < 0.01f) fwdVel = 0.0f;
        float speedCap = std::max(vehMaxSpd, 28.0f * (hpRatio < 0.35f ? 0.68f : 1.0f));
        if (fwdVel > speedCap) fwdVel = speedCap;
        if (v.rolledOver) { fwdVel *= std::max(0.0f, 1.0f - 2.5f * dt); throttle = 0.0f; }

        float speedMag = std::sqrt(fwdVel * fwdVel + latVel * latVel);

        // v4.4.0: Speed-sensitive GTA V steering — smooth thumbstick ramp, full lock at parking speed, planted at 70+ mph!
        float lockLow = 0.62f; // ~35.5 deg at parking speeds
        float speedFade = 1.0f / (1.0f + 0.0022f * speedMag * speedMag);
        float steerMax = std::clamp(lockLow * speedFade + 0.12f, 0.16f, lockLow);
        // v4.4.0: Progressive analog left-stick steering curve (deadzone 0.06 + pow 1.55) for rock-steady highway lane tweaks & full low-speed lock!
        float steerRaw = std::clamp(in.moveX, -1.0f, 1.0f);
        float steerAbs = std::fabs(steerRaw);
        float steerCmd = (steerAbs > 0.06f) ? std::copysign(std::pow((steerAbs - 0.06f) / 0.94f, 1.55f), steerRaw) : 0.0f;
        float steerTarget = steerCmd * steerMax * (fwdVel >= -0.2f ? 1.0f : -1.0f);
        float steerStep = 4.8f * dt; // weighty steering rack ramp (no arcade twitch!)
        v.steerFiltered += std::clamp(steerTarget - v.steerFiltered, -steerStep, steerStep);
        float steer = v.steerFiltered;
        v.steerAngle = steer * (fwdVel >= -0.2f ? 1.0f : -1.0f);

        float lf = tune.wheelbase * 0.48f, lr = tune.wheelbase * 0.52f;
        float yawRate = v.yawRate;
        float latAccelNow = 0.0f;
        bool allowDrift = (handbrake && speedMag > 5.0f) || (std::fabs(latVel) > 2.2f && speedMag > 8.0f);

        // v4.4.0: True GTA V 2D Momentum & Separate Front/Rear Tire Grip Model
        // ZERO artificial drift-angle cap and ZERO forced auto-save:
        // - Counter-steering + throttle control holds & recovers any drift angle.
        // - Overshooting a turn or failing to counter-steer spins the car all the way around 180° backwards!
        if (speedMag <= 2.2f || v.airborne || v.rolledOver)
        {
            float effWB = tune.wheelbase * 1.02f;
            float kin = (!v.airborne && !v.rolledOver) ? (fwdVel / effWB * std::tan(steer)) : 0.0f;
            yawRate += (kin - yawRate) * std::min(1.0f, 10.0f * dt);
            latVel *= std::exp(-8.0f * dt);
            latAccelNow = yawRate * fwdVel;
            if (v.rolledOver) { yawRate *= std::max(0.0f, 1.0f - 2.5f * dt); }
        }
        else
        {
            const int kSub = 6;
            const float subDt = dt / static_cast<float>(kSub);
            float surfaceGrip = IsOnPavedRoadOrLot(v.pos.x, v.pos.z) ? 1.0f : 0.78f;
            float muPeak = tune.peakLatG * muSurface * surfaceGrip * (1.0f + 0.06f * static_cast<float>(v.tireTier));
            // Real mass-scaled yaw moment of inertia (heavier/longer vehicles rotate slower & carry real rotational momentum!)
            float yawInertia = mKg * (tune.wheelbase * 0.56f) * (tune.wheelbase * 0.56f);
            float cs = std::cos(steer);
            // Rear axle friction ellipse: heavy RWD/muscle throttle or handbrake saturates rear lateral grip!
            float rearDriveFrac = std::clamp(1.0f - tune.driveFront * 0.45f, 0.35f, 0.95f);
            float throttleRearLoad = throttle * rearDriveFrac * std::clamp(1.0f - speedMag / (vTop * 1.1f), 0.15f, 1.0f);
            float rearGripCircle = handbrake ? 0.28f : std::sqrt(std::max(0.24f, 1.0f - 0.72f * throttleRearLoad * throttleRearLoad));

            for (int si = 0; si < kSub; ++si)
            {
                float vLongEff = (fwdVel >= 0.0f) ? std::max(fwdVel, 1.8f) : std::min(fwdVel, -1.8f);
                float slipF = std::atan2(latVel + yawRate * lf, std::fabs(vLongEff)) - (fwdVel >= 0.0f ? steer : -steer);
                float slipR = std::atan2(latVel - yawRate * lr, std::fabs(vLongEff));
                float axEst = v.longAccelSm;
                float hCG = 0.42f + (tune.ssf < 1.25f ? 0.28f : 0.16f);
                float dFz = mKg * axEst * hCG / tune.wheelbase;
                float FzF = std::max(0.18f * mKg * 9.81f, mKg * 9.81f * (lr / tune.wheelbase) - dFz);
                float FzR = std::max(0.18f * mKg * 9.81f, mKg * 9.81f * (lf / tune.wheelbase) + dFz);
                // Pacejka lateral tire forces with post-peak dropoff (C=1.42) so overshooting genuinely loses rear grip!
                float FyF = -PacejkaLat(slipF, muPeak * FzF, 9.5f, 1.42f, 0.96f);
                float FyR = -PacejkaLat(slipR, muPeak * FzR * rearGripCircle, 9.5f, 1.42f, 0.96f);
                float ay = (FyF * cs + FyR) / mKg;
                latAccelNow = ay;
                // True 2D momentum integration (dv_lat/dt = ay - r * v_fwd, dv_fwd/dt = +r * v_lat during spin!)
                float dFwdSpin = yawRate * latVel * subDt;
                fwdVel += dFwdSpin;
                latVel += (ay - yawRate * fwdVel) * subDt;
                // Uncapped rotational momentum from front/rear tire torque imbalance (allows full 180-deg backwards spin-out!)
                float yawTorque = (lf * FyF * cs - lr * FyR);
                yawRate += (yawTorque / yawInertia) * subDt;
                // Subtle natural tire-patch scrub damping only (NO artificial auto-save!)
                yawRate *= std::exp(-0.45f * subDt);
                latVel  *= std::exp(-0.35f * subDt);
                float bend = (v.wheelBend[0] + v.wheelBend[2]) - (v.wheelBend[1] + v.wheelBend[3]);
                yawRate += bend * fwdVel * 0.08f * subDt;
            }
        }
        v.yawRate = yawRate;
        v.yaw += yawRate * dt;

        fx = std::sin(v.yaw); fz = std::cos(v.yaw);
        rx = std::cos(v.yaw); rz = -std::sin(v.yaw);
        v.velX = fx * fwdVel + rx * latVel;
        v.velZ = fz * fwdVel + rz * latVel;
        v.speed = fwdVel;
        v.lateralVel = latVel;
        v.brakingNow = (brakePedal > 0.15f && fwdVel > 0.5f) || handbrake;

        // v3.4.0: 4-wheel raycast ground height sampling for smooth curb/median hopping & pronounced body roll/dive!
        float suspRoll = 0.0f;
        float suspPitch = 0.0f;
        {
            static const float kWX[4] = { -1.0f, 1.0f, -1.0f, 1.0f };
            static const float kWZ[4] = {  1.0f, 1.0f, -1.0f, -1.0f };
            for (int wi = 0; wi < 4; ++wi)
            {
                float wx = v.pos.x + rx * (kWX[wi] * v.halfW * 0.88f) + fx * (kWZ[wi] * v.halfL * 0.72f);
                float wz = v.pos.z + rz * (kWX[wi] * v.halfW * 0.88f) + fz * (kWZ[wi] * v.halfL * 0.72f);
                float wg = physics::GetSurfaceHeight(wx, wz, v.pos.y);
                float targetComp = std::clamp((wg - v.pos.y) * 0.65f, -0.22f, 0.24f);
                v.wheelSusp[wi] += (targetComp - v.wheelSusp[wi]) * std::min(1.0f, 14.0f * dt);
            }
            suspRoll  = ((v.wheelSusp[0] + v.wheelSusp[2]) - (v.wheelSusp[1] + v.wheelSusp[3])) * 0.18f;
            suspPitch = ((v.wheelSusp[0] + v.wheelSusp[1]) - (v.wheelSusp[2] + v.wheelSusp[3])) * 0.14f;
        }

        // v3.4.0: Visible front-end damage state (bumper detached) & continuous grey engine-bay smoke when damaged/crashed!
        if (v.frontCrush > 0.52f || v.hp < v.maxHp * 0.42f) v.bumperDetached = true;
        if ((v.hp < v.maxHp * 0.55f || v.smokeTimer > 0.0f) && !v.wrecked)
        {
            v.engineSmokeCooldown -= dt;
            if (v.engineSmokeCooldown <= 0.0f && dustPlumes.size() < 96)
            {
                v.engineSmokeCooldown = (v.hp < v.maxHp * 0.28f) ? 0.08f : 0.16f;
                DustPlume dp;
                dp.pos = { v.pos.x + fx * (v.halfL * 0.85f), v.pos.y + 1.05f, v.pos.z + fz * (v.halfL * 0.85f) };
                dp.vel = { v.velX * 0.25f, 2.2f, v.velZ * 0.25f };
                dp.size = 0.55f;
                dp.life = 1.15f;
                dp.maxLife = 1.15f;
                dp.drag = 1.2f;
                dp.growth = (v.hp < v.maxHp * 0.28f) ? 1.55f : 1.05f;
                dustPlumes.push_back(dp);
            }
        }
        // Smooth right-stick rear-look offset while driving forward!
        if (std::fabs(in.lookX) > 0.16f)
            p.rearLookOffset = std::clamp(p.rearLookOffset + in.lookX * 2.8f * dt, -3.14159f, 3.14159f);
        else
            p.rearLookOffset *= std::max(0.0f, 1.0f - 5.5f * dt);

        float speedMph = std::sqrt(v.velX * v.velX + v.velZ * v.velZ) * 2.23694f;
        float targetRpm = 850.0f;
        if (fwdVel < -0.5f)
        {
            v.currentGear = -1;
            targetRpm = 1200.0f + speedMph * 175.0f;
        }
        else if (speedMph < 1.2f && throttle < 0.05f)
        {
            v.currentGear = 0;
            targetRpm = 850.0f;
        }
        else
        {
            static const float kGearMax[6] = { 24.0f, 46.0f, 72.0f, 100.0f, 130.0f, 175.0f };
            static const float kGearMin[6] = {  0.0f, 18.0f, 38.0f,  62.0f,  88.0f, 118.0f };
            int g = 1;
            for (int gi = 0; gi < 6; ++gi) { if (speedMph <= kGearMax[gi]) { g = gi + 1; break; } g = 6; }
            v.currentGear = g;
            float gLo = kGearMin[g - 1], gHi = kGearMax[g - 1];
            float gFrac = std::clamp((speedMph - gLo) / std::max(1.0f, gHi - gLo), 0.0f, 1.0f);
            targetRpm = 1350.0f + gFrac * 5350.0f + throttle * 480.0f;
        }
        v.engineRpm += (std::clamp(targetRpm, 820.0f, 7400.0f) - v.engineRpm) * std::min(1.0f, 9.0f * dt);

        float longAccel = (fwdVel - prevFwd) / std::max(dt, 0.005f);
        v.longAccelSm += (longAccel - v.longAccelSm) * std::min(1.0f, 8.0f * dt);
        v.latAccel += (latAccelNow - v.latAccel) * std::min(1.0f, 10.0f * dt);
        // v3.4.0: Unified outward cornering roll, dive/squat pitch & 4-wheel raycast suspension tilt
        float latG = v.latAccel / 9.81f;
        float targetRoll  = std::clamp(-latG * tune.rollGrad * 1.35f * kDeg2Rad + suspRoll, -0.22f, 0.22f);
        float longG = v.longAccelSm / 9.81f;
        float targetPitch = std::clamp(-longG * tune.rollGrad * 0.95f * kDeg2Rad * 0.80f + suspPitch, -0.14f, 0.14f) + v.terrainPitch;
        v.bodyRoll  += (targetRoll  - v.bodyRoll)  * std::min(1.0f, 10.0f * dt);
        v.bodyPitch += (targetPitch - v.bodyPitch) * std::min(1.0f, 10.0f * dt);

        float vSafeS = std::max(std::fabs(fwdVel), 2.5f);
        float slipRrad = std::atan2(latVel - yawRate * lr, vSafeS);
        float slipRdeg = std::fabs(slipRrad) / kDeg2Rad;
        bool hardBrake = in.holdLT && fwdVel > 10.0f;
        bool burnout   = in.holdRT && handbrake && speedMag < 8.0f;
        float slipRaw = (allowDrift || hardBrake) ? std::clamp((slipRdeg - 7.5f) / 14.0f, 0.0f, 1.0f) : 0.0f;
        if (hardBrake || burnout) slipRaw = std::max(slipRaw, 0.78f);
        if (speedMag < 3.0f && !burnout) slipRaw = 0.0f;
        v.slipIntensity = slipRaw;

        // v3.2.0: Visual front-wheel counter-steer during lateral drifts!
        if (v.slipIntensity > 0.22f && fwdVel > 3.0f)
        {
            float counterSteer = std::clamp(-slipRrad * 0.85f, -0.68f, 0.68f);
            v.steerAngle = v.steerAngle * (1.0f - v.slipIntensity * 0.65f) + counterSteer * (v.slipIntensity * 0.65f);
        }

        // v3.2.0: Thick, billowy white tire smoke plumes from both rear tires on lateral slide / burnout!
        if (v.slipIntensity > 0.20f)
        {
            float rearOff = -v.halfL * 0.62f;
            for (int side = -1; side <= 1; side += 2)
            {
                XMFLOAT3 wp = {
                    v.pos.x + fx * rearOff + rx * (v.halfW * 0.82f * side),
                    v.pos.y + 0.12f,
                    v.pos.z + fz * rearOff + rz * (v.halfW * 0.82f * side)
                };
                float skidSurfY = physics::GetSurfaceHeight(wp.x, wp.z, v.pos.y);
                if (std::fmod(totalTime * 34.0f + side * 0.5f, 1.0f) < dt * 34.0f && dustPlumes.size() < 180)
                {
                    dustPlumes.push_back({
                        { wp.x, skidSurfY + 0.30f, wp.z },
                        { -v.velX * 0.10f + rx * side * 0.55f, 1.15f + v.slipIntensity * 1.15f, -v.velZ * 0.10f + rz * side * 0.55f },
                        0.72f + v.slipIntensity * 0.95f,
                        1.45f
                    });
                }
                // v4.3.0: Surface-aware tire marks — ONLY paint black rubber skid marks on paved roads/lots (NEVER on grass!)
                if (IsOnPavedRoadOrLot(wp.x, wp.z) && std::fmod(totalTime * 28.0f + side, 1.0f) < dt * 28.0f)
                {
                    float velYaw = std::atan2(v.velX, v.velZ);
                    if (physics::GetGroundRoadSurfaceLift(wp.x, wp.z) > 0.001f && physics::GetGroundRoadSurfaceLift(wp.x, wp.z) <= physics::kRoadSurfaceLift + 0.005f)
                    {
                        if (skidMarks.size() >= 420) skidMarks.erase(skidMarks.begin());
                        skidMarks.push_back({ { wp.x, skidSurfY + 0.015f, wp.z }, velYaw, std::clamp(speedMag * dt * 2.2f, 0.55f, 1.85f), std::clamp(0.38f + v.slipIntensity * 0.48f, 0.38f, 0.85f) });
                    }
                }
            }
        }

        // v3.2.0: Dynamic damaged driver door swing (centrifugal swing outward on sharp turns/slides!)
        if (p.carAnimPhase == 0 && (v.dmgLeft > 0.25f || v.hp < v.maxHp * 0.65f))
        {
            float centForce = std::clamp(-latG * 1.45f + std::fabs(yawRate) * 0.28f, -0.35f, 1.20f);
            float targetDoor = (centForce > 0.12f) ? std::clamp(centForce * 0.85f, 0.0f, 1.02f) : 0.06f;
            float doorAcc = (targetDoor - v.driverDoorAngle) * 28.0f - v.doorSwingVel * 5.2f;
            v.doorSwingVel += doorAcc * dt;
            v.driverDoorAngle = std::clamp(v.driverDoorAngle + v.doorSwingVel * dt, 0.0f, 1.08f);
        }

        // v3.2.0: Curb/bump suspension vertical compression & underbody spark shower on hard bottom-out/scrape!
        float suspDelta = v.suspHeave - v.prevSuspHeave;
        v.prevSuspHeave = v.suspHeave;
        if ((v.suspHeave < -0.10f || suspDelta < -0.055f) && speedMag > 7.0f)
        {
            XMFLOAT3 sparkPt = { v.pos.x - fx * 0.6f, v.pos.y + 0.14f, v.pos.z - fz * 0.6f };
            // v4.4.0: Removed floating driving sparks during normal driving (sparks only spawn on real high-speed collisions!)
            (void)sparkPt;
        }

        float rpmNorm = std::clamp((v.engineRpm - 850.0f) / 6200.0f, 0.0f, 1.0f);
        audio.UpdateVehicleAudio(true, rpmNorm, throttle, v.slipIntensity, speedMag);

        XMFLOAT3 oldV = v.pos;
        v.pos.x = std::clamp(v.pos.x + v.velX * dt, -cfg.cityGridHalfExtent + 6.0f, cfg.cityGridHalfExtent - 6.0f);
        v.pos.z = std::clamp(v.pos.z + v.velZ * dt, -cfg.cityGridHalfExtent + 6.0f, cfg.cityGridHalfExtent - 6.0f);
        v.wheelSpin += (fwdVel / 0.34f) * dt;
        // v3.2.0: Rear wheels spin rapidly when breaking traction / drifting / burning out!
        float rearSpinMul = (burnout ? 4.2f : (1.0f + v.slipIntensity * 2.4f));
        float rearSpinSpeed = burnout ? 16.0f : fwdVel;
        v.rearWheelSpin += (rearSpinSpeed * rearSpinMul / 0.34f) * dt;

        XMFLOAT3 hitNrm{};
        if (physics::ResolveSweptCircleVsAABBs(oldV, v.pos, 1.75f, colliders, &hitNrm))
        {
            // hitNrm points out of the obstacle toward the car. Closing speed along the normal:
            float vn = v.velX * hitNrm.x + v.velZ * hitNrm.z; // negative = moving into wall
            float closing = std::max(0.0f, -vn);
            if (closing < 0.5f) closing = speedMag * 0.5f;
            if (closing > 2.2f && v.crashCooldown <= 0.0f)
            {
                v.crashCooldown = 0.5f; v.smokeTimer = 5.0f;
                p.cameraShakeTimer = std::max(p.cameraShakeTimer, std::min(0.5f, 0.22f + closing * 0.012f));
                XMFLOAT3 hitPt = { v.pos.x - hitNrm.x * 1.6f, 0.85f, v.pos.z - hitNrm.z * 1.6f };
                audio.Play(SfxId::CarCrash, std::clamp(0.45f + closing * 0.035f, 0.45f, 1.0f), 0.92f + (closing > 14.0f ? -0.10f : 0.05f));
                ApplyVehiclePressurePointImpact(v, hitPt, { hitNrm.x * closing * 0.45f, hitNrm.z * closing * 0.45f }, closing, 2.2f, audio);
                if (closing > 6.5f)
                    TriggerCrashPanic(hitPt, 22.0f);
                if (closing > 7.5f)
                    TriggerBuildingImpact(hitPt, hitNrm, closing > 16.0f ? 1.05f : 0.65f, &p, audio, 1.1f);
            }
            // Speed-dependent restitution: elastic bumper rebound at low speed, plastic stop at high speed
            float eRest = CrashRestitution(closing);
            if (vn < 0.0f)
            {
                float dvn = -(1.0f + eRest) * vn;
                v.velX += hitNrm.x * dvn;
                v.velZ += hitNrm.z * dvn;
            }
            // Tangential scrub
            float vt = v.velX * (-hitNrm.z) + v.velZ * hitNrm.x;
            float scrub = std::min(std::fabs(vt), 0.35f * closing + 0.5f) * (vt > 0 ? 1.0f : -1.0f);
            v.velX -= (-hitNrm.z) * scrub * 0.5f;
            v.velZ -= hitNrm.x * scrub * 0.5f;
            v.speed = v.velX * std::sin(v.yaw) + v.velZ * std::cos(v.yaw);
            v.yawRate *= 0.5f;
        }
        p.pos = v.pos; p.yaw = v.yaw; p.moveSpeed = speedMag; p.isMoving = (speedMag > 0.3f);
        // Smooth velocity-aligned camera follow so drifting looks dramatic and readable!
        float followYaw = (speedMag > 4.0f && fwdVel > 0.0f) ? std::atan2(v.velX * 0.55f + fx * speedMag * 0.45f, v.velZ * 0.55f + fz * speedMag * 0.45f) : v.yaw;
        float camDiff = WrapAngle(followYaw - p.camYaw);
        if (std::fabs(in.lookX) < 0.08f && speedMag > 2.0f) p.camYaw += camDiff * std::min(1.0f, 3.6f * dt);
        return;
    }

    if (p.playerIndex == 0)
        audio.UpdateVehicleAudio(false, 0.0f, 0.0f, 0.0f, 0.0f);

    p.dinoVocalTimer -= dt;
    if (p.dinoVocalTimer <= 0.0f && !species.empty())
    {
        p.dinoVocalTimer = 7.5f + std::fmod(totalTime * 3.7f + p.playerIndex * 2.1f, 6.5f);
        if (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()))
        {
            const auto& sp = species[std::clamp(p.dinos[p.ridingDinoIdx].speciesIdx, 0, static_cast<int>(species.size()) - 1)];
            audio.Play(GetSpeciesRoarSfx(sp), 0.72f, std::clamp(sp.roarPitch, 0.55f, 1.85f));
        }
        else if (p.playerIndex == 0)
        {
            float bestD = 65.0f;
            int bestSp = -1;
            for (const auto& wd : wildDinos)
            {
                if (wd.tamed || wd.respawnTimer > 0.0f) continue;
                float d = physics::Dist2D(p.pos, wd.pos);
                if (d < bestD) { bestD = d; bestSp = wd.speciesIdx; }
            }
            for (const auto& od : p.dinos)
            {
                if (od.isEgg || od.knockedOut) continue;
                float d = physics::Dist2D(p.pos, od.pos);
                if (d < bestD) { bestD = d; bestSp = od.speciesIdx; }
            }
            if (bestSp >= 0 && bestSp < static_cast<int>(species.size()))
            {
                const auto& sp = species[bestSp];
                float vol = std::clamp(0.70f * (1.0f - bestD / 72.0f), 0.16f, 0.70f);
                audio.Play(GetSpeciesRoarSfx(sp), vol, std::clamp(sp.roarPitch, 0.55f, 1.85f));
            }
        }
    }

    bool ridingFlyer = false;
    if (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()))
    {
        int rSp = std::clamp(p.dinos[p.ridingDinoIdx].speciesIdx, 0, static_cast<int>(species.size()) - 1);
        ridingFlyer = species[rSp].canFly;
        if (ridingFlyer && p.isFlying && p.flapAmp > 0.35f)
        {
            float curSin = std::sin(p.flapPhase);
            if (p.lastFlapSin >= 0.0f && curSin < 0.0f)
                audio.Play(SfxId::DinoWingFlap, 0.52f * p.flapAmp, 0.92f + (species[rSp].targetHeight > 2.8f ? -0.14f : 0.08f));
            p.lastFlapSin = curSin;
        }
    }

    float colRadSupport = (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()))
        ? GetDinoBodyRadius(p.dinos[p.ridingDinoIdx].speciesIdx, p.dinos[p.ridingDinoIdx].stage) : 0.45f;
    float supportY = physics::GetRoofSupportY(p.pos, colRadSupport, p.pos.y, colliders);

    if (ridingFlyer)
    {
        // v4.0.0: Full Aerodynamic Pteranodon / Quetzalcoatlus Flight (lift/drag/stall, banking, Devon Tower thermals, auto talon flare!)
        if (in.holdA) { p.isFlying = true; p.grounded = false; }
        physics::AerodynamicFlightInput afi;
        afi.pos = p.pos;
        afi.velX = p.velX;
        afi.velY = p.velY;
        afi.velZ = p.velZ;
        afi.pitch = p.flightPitch;
        afi.roll = p.flightRoll;
        afi.steerX = p.isMoving ? in.moveX : 0.0f;
        afi.throttleZ = in.moveZ;
        afi.groundY = supportY;
        afi.maxClimbSpeed = cfg.flightClimbSpeed;
        afi.maxAltitude = cfg.flightMaxAltitude;
        afi.holdFlap = in.holdA;
        afi.holdDive = in.holdB;
        afi.sprinting = in.sprinting;
        afi.isFlying = p.isFlying;

        physics::AerodynamicFlightOutput afo = physics::ComputeAerodynamicFlight(afi, dt);
        p.velY = afo.velY;
        p.flightPitch = afo.pitch;
        p.flightRoll = afo.roll;
        p.inThermalUpdraft = afo.inThermal;
        p.landingFlareActive = afo.landingFlare;
        if (afo.speedMul != 1.0f && p.isFlying)
        {
            p.velX *= (1.0f + (afo.speedMul - 1.0f) * std::min(1.0f, 3.0f * dt));
            p.velZ *= (1.0f + (afo.speedMul - 1.0f) * std::min(1.0f, 3.0f * dt));
        }

        p.pos.y += p.velY * dt;
        if (p.pos.y > cfg.flightMaxAltitude) { p.pos.y = cfg.flightMaxAltitude; p.velY = std::min(0.0f, p.velY); }
        if (afo.touchdown || (p.pos.y <= supportY + 0.18f && !in.holdA && p.velY <= 1.2f))
        {
            p.pos.y = supportY;
            p.velY = 0.0f;
            p.isFlying = false;
            p.grounded = true;
            p.inThermalUpdraft = false;
            p.landingFlareActive = false;
            p.flightPitch *= 0.5f;
            p.flightRoll  *= 0.5f;
        }
        if (!p.isFlying)
            p.flightPitch += (0.0f - p.flightPitch) * std::min(1.0f, 4.0f * dt);
        // Chapter 3 aerial sky_patrol objective check over Myriad Gardens / Downtown skyline
        if (p.isFlying && p.pos.y > supportY + 12.0f)
        {
            if (const CareerStageDef* st = GetActiveCareerStage())
            {
                if (st->targetType == "sky_patrol" && physics::Dist2D(p.pos, st->markerPos) < 42.0f)
                    AdvanceCareer(p, "sky_patrol", 1, audio);
            }
        }
        if (p.isFlying)
        {
            bool climbingOrBoosting = in.holdA || in.sprinting || (p.velY > 1.2f);
            bool diving = in.holdB || (p.velY < -3.0f);
            float targetGlide = diving ? 0.96f : (climbingOrBoosting ? 0.06f : 0.84f);
            float targetAmp   = diving ? 0.14f : (climbingOrBoosting ? 1.05f : 0.30f);
            float flapFreq    = climbingOrBoosting ? 6.4f : 2.8f;
            p.glideBlend += (targetGlide - p.glideBlend) * std::min(1.0f, 4.2f * dt);
            p.flapAmp    += (targetAmp - p.flapAmp) * std::min(1.0f, 5.0f * dt);
            p.flapPhase  += flapFreq * dt;
        }
        else
        {
            // Grounded ridden flyer stays animated: flap while moving/taking off, folded perch when idle.
            float targetAmp = p.isMoving ? 0.72f : 0.0f;
            float targetGlide = p.isMoving ? 0.15f : 1.0f;
            p.flapAmp += (targetAmp - p.flapAmp) * std::min(1.0f, 5.0f * dt);
            p.glideBlend += (targetGlide - p.glideBlend) * std::min(1.0f, 4.0f * dt);
            p.flapPhase += (p.isMoving ? 5.2f : 1.2f) * dt;
        }
        p.climbing = false; p.swimming = false;
        p.wasAirborneOnFoot = false; p.fallPeakY = p.pos.y;
    }
    else
    {
        p.isFlying = false;
        // Ground mounts bank smoothly into turns instead of snapping upright.
        bool ridingGround = (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()));
        float groundRoll = (ridingGround && p.isMoving) ? std::clamp(-in.moveX * 0.06f, -0.06f, 0.06f) : 0.0f;
        p.flightRoll += (groundRoll - p.flightRoll) * std::min(1.0f, 5.0f * dt);
        p.flightPitch += (0.0f - p.flightPitch) * std::min(1.0f, 4.0f * dt);
        p.glideBlend = 0.0f;
        p.flapAmp = 0.0f;

        // v2.5: SWIMMING IN BRICKTOWN CANAL, MYRIAD & SCISSORTAIL WATER BASINS!
        float waterY = 0.0f;
        bool inWaterBasin = (p.ridingDinoIdx < 0) && GetWaterSurfaceY(p.pos.x, p.pos.z, waterY);
        if (inWaterBasin && p.pos.y <= waterY + 0.15f)
        {
            if (!p.swimming)
            {
                // Landing in water cushions fall damage dramatically!
                if (p.wasAirborneOnFoot && (p.fallPeakY - waterY) > 22.0f)
                {
                    float wDmg = ((p.fallPeakY - waterY) - 22.0f) * 1.4f;
                    p.hp = std::max(5.0f, p.hp - wDmg);
                    p.toastText = "HIGH DIVE SPLASH -" + std::to_string((int)wDmg) + " HP";
                    p.toastTimer = 2.0f;
                }
                p.swimming = true; p.climbing = false; p.grounded = false;
                p.wasAirborneOnFoot = false; p.fallPeakY = waterY;
                dustPlumes.push_back({ { p.pos.x, waterY + 0.1f, p.pos.z }, { 0, 1.4f, 0 }, 0.85f, 0.7f });
                audio.Play(SfxId::Footstep, 0.7f, 0.68f);
            }
            float swimSpd = (in.sprinting && p.stamina > 3.0f) ? 5.0f : 3.2f;
            if (in.sprinting && (std::fabs(in.moveX) + std::fabs(in.moveZ)) > 0.1f)
                p.stamina = std::max(0.0f, p.stamina - 10.0f * dt);
            else
                p.stamina = std::min(100.0f, p.stamina + 14.0f * dt);

            float sinY = std::sin(p.camYaw), cosY = std::cos(p.camYaw);
            float dx = sinY * in.moveZ + cosY * in.moveX;
            float dz = cosY * in.moveZ - sinY * in.moveX;
            float dl = std::sqrt(dx * dx + dz * dz);
            if (dl > 0.05f) { dx /= dl; dz /= dl; }
            float tvx = (dl > 0.05f) ? dx * swimSpd : 0.0f;
            float tvz = (dl > 0.05f) ? dz * swimSpd : 0.0f;
            p.velX += (tvx - p.velX) * std::min(1.0f, 4.5f * dt);
            p.velZ += (tvz - p.velZ) * std::min(1.0f, 4.5f * dt);
            p.pos.x += p.velX * dt; p.pos.z += p.velZ * dt;
            p.moveSpeed = std::sqrt(p.velX * p.velX + p.velZ * p.velZ);
            p.isMoving = (p.moveSpeed > 0.2f);
            p.swimPhase += dt * (2.5f + p.moveSpeed * 1.15f);
            p.pos.y = waterY - 1.10f + std::sin(p.swimPhase * 1.2f) * 0.06f;
            p.velY = 0.0f;
            if (p.moveSpeed > 0.2f)
            {
                float ty = std::atan2(p.velX, p.velZ);
                p.yaw += WrapAngle(ty - p.yaw) * std::min(1.0f, 6.5f * dt);
                p.animTime += dt * 1.8f;
            }
            // Press A near bank edge to mantle cleanly out onto the canal promenade!
            float nextWaterY = 0.0f;
            bool stillInWater = GetWaterSurfaceY(p.pos.x, p.pos.z, nextWaterY);
            if (in.btnA || !stillInWater)
            {
                float aheadWaterY = 0.0f;
                if (!stillInWater || !GetWaterSurfaceY(p.pos.x + std::sin(p.yaw) * 2.2f, p.pos.z + std::cos(p.yaw) * 2.2f, aheadWaterY))
                {
                    p.swimming = false;
                    p.pos.y = std::max(0.0f, supportY);
                    p.pos.x += std::sin(p.yaw) * 0.8f;
                    p.pos.z += std::cos(p.yaw) * 0.8f;
                    p.grounded = true;
                    p.velY = 3.2f;
                }
            }
            return;
        }
        else if (p.swimming)
        {
            p.swimming = false;
            p.pos.y = std::max(0.0f, supportY);
        }

        // v2.5 + v4.1.0: WALL-CLIMBING with strict wall-contact verification (NEVER freezes hovering mid-air off a wall!)
        if (p.climbing && p.ridingDinoIdx < 0)
        {
            float probeX = p.pos.x - p.climbNormal.x * 1.15f;
            float probeZ = p.pos.z - p.climbNormal.z * 1.15f;
            bool wallStillPresent = false;
            for (const auto& ab : colliders)
            {
                if (p.pos.y >= ab.minPt.y - 0.5f && p.pos.y <= ab.maxPt.y + 0.35f &&
                    probeX >= ab.minPt.x - 0.45f && probeX <= ab.maxPt.x + 0.45f &&
                    probeZ >= ab.minPt.z - 0.45f && probeZ <= ab.maxPt.z + 0.45f)
                {
                    wallStillPresent = true;
                    break;
                }
            }
            if (!wallStillPresent)
            {
                p.climbing = false;
                p.grounded = false;
                p.velY = std::min(p.velY, -2.5f);
            }
        }
        if (p.climbing && p.ridingDinoIdx < 0)
        {
            p.stamina = std::max(0.0f, p.stamina - 8.5f * dt);
            // Facing the wall
            p.yaw = std::atan2(-p.climbNormal.x, -p.climbNormal.z);
            float rightX = -p.climbNormal.z, rightZ = p.climbNormal.x;
            float climbVy = in.moveZ * 3.8f;
            float shimmy  = in.moveX * 2.8f;
            p.pos.y += climbVy * dt;
            p.pos.x += rightX * shimmy * dt;
            p.pos.z += rightZ * shimmy * dt;
            p.animTime += (std::fabs(climbVy) + std::fabs(shimmy)) * dt * 0.9f;
            p.moveSpeed = std::fabs(climbVy) + std::fabs(shimmy);
            p.velX = 0.0f; p.velZ = 0.0f; p.velY = 0.0f;
            p.wasAirborneOnFoot = true; p.fallPeakY = p.pos.y;

            // Auto-mantle cleanly onto roof when within 1.0m of top!
            if (p.pos.y >= p.climbTopY - 1.05f && in.moveZ >= -0.1f)
            {
                p.pos.y = p.climbTopY + 0.02f;
                p.pos.x -= p.climbNormal.x * 0.95f;
                p.pos.z -= p.climbNormal.z * 0.95f;
                p.climbing = false;
                p.grounded = true;
                p.ledgeGrabTimer = 0.35f;
                p.wasAirborneOnFoot = false;
                p.fallPeakY = p.pos.y;
                if (p.pos.y >= 8.0f) AdvanceCareer(p, "climb_roof", 1, audio);
                audio.Play(SfxId::Footstep, 0.7f, 1.35f);
                return;
            }
            // Wall-Kick Bounce: pressing A while pushing away kicks off backward/upward!
            if (in.btnA && in.moveZ < -0.25f)
            {
                p.climbing = false;
                p.grounded = false;
                p.velX = p.climbNormal.x * 8.5f;
                p.velZ = p.climbNormal.z * 8.5f;
                p.velY = cfg.jumpSpeed * 1.08f;
                p.yaw  = std::atan2(p.climbNormal.x, p.climbNormal.z);
                audio.Play(SfxId::Footstep, 0.75f, 1.35f);
                return;
            }
            // Detach on B, stamina 0, or reaching ground
            if (in.btnB || p.stamina <= 0.5f || p.pos.y <= supportY + 0.05f)
            {
                p.climbing = false;
                if (p.pos.y <= supportY + 0.05f) { p.pos.y = supportY; p.grounded = true; p.wasAirborneOnFoot = false; }
            }
            return;
        }

        // Jump on A (with Sprint-Momentum Rooftop Long Jump 1.2x carry!)
        if (in.btnA && p.grounded)
        {
            p.velY = (p.ridingDinoIdx >= 0) ? (cfg.jumpSpeed * 1.14f) : cfg.jumpSpeed;
            if (p.ridingDinoIdx < 0 && in.sprinting)
            {
                p.velX *= 1.22f;
                p.velZ *= 1.22f;
                p.velY *= 1.06f;
            }
            p.grounded = false;
            if (p.ridingDinoIdx < 0) { p.wasAirborneOnFoot = true; p.fallPeakY = p.pos.y; }
            audio.Play(SfxId::Footstep, 0.6f, 1.25f);
        }
        // Parkour Landing Roll cue on B while falling!
        if (in.btnB && !p.grounded && p.ridingDinoIdx < 0 && p.velY < -2.0f)
            p.parkourRollTimer = 0.45f;

        // v4.5.0: Open parachute anytime mid-fall with [A]/[X], AND automatic reserve deployment before impact so flying bail-outs ALWAYS land safely (0 fall damage)!
        if (!p.grounded && p.ridingDinoIdx < 0 && p.hasParachute && !p.parachuteOpen)
        {
            const bool manualOpen = (in.btnA || in.btnX) && p.pos.y > supportY + 1.2f;
            const bool autoReserve = (p.velY < -3.0f) && ((p.pos.y - supportY) <= 12.0f || (p.fallPeakY - p.pos.y) >= 3.5f);
            if (manualOpen || autoReserve)
            {
                p.parachuteOpen = true;
                p.velY = std::max(p.velY, -5.6f);
                p.fallPeakY = p.pos.y;
                p.toastText = autoReserve && !manualOpen
                    ? "Auto-Parachute Deployed! Glide with [LS] for a safe landing!"
                    : "Parachute Deployed! Glide with [LS] for a safe landing!";
                p.toastTimer = 2.4f;
                audio.Play(SfxId::DinoWingFlap, 0.80f, 0.90f);
            }
        }

        if (!p.grounded || p.pos.y > supportY)
        {
            if (p.ridingDinoIdx < 0)
            {
                if (!p.wasAirborneOnFoot) { p.wasAirborneOnFoot = true; p.fallPeakY = p.pos.y; }
                else p.fallPeakY = std::max(p.fallPeakY, p.pos.y);
            }
            if (p.parachuteOpen && p.ridingDinoIdx < 0)
            {
                // Crisp, fun descent speed (~5.6 m/s) — just slow enough to guarantee ZERO fall damage on touchdown!
                constexpr float kParachuteSafeDescentMps = -5.6f;
                p.velY += (kParachuteSafeDescentMps - p.velY) * std::min(1.0f, 6.5f * dt);
                p.fallPeakY = p.pos.y;
            }
            else
            {
                p.velY -= 22.0f * dt;
            }
            p.pos.y += p.velY * dt;
            if (p.pos.y <= supportY)
            {
                p.pos.y = supportY;
                const bool landedWithParachute = p.parachuteOpen;
                p.hasParachute = false;
                p.parachuteOpen = false;
                // v2.5 + v4.5.0: Progressive Player Fall Damage (> 4.5m drop on foot; 0 damage if parachute was open!)
                if (!landedWithParachute && p.ridingDinoIdx < 0 && p.wasAirborneOnFoot && p.respawnTimer <= 0.0f)
                {
                    float fallH = p.fallPeakY - p.pos.y;
                    if (fallH > 4.5f)
                    {
                        bool rolled = (p.parkourRollTimer > 0.0f || in.btnB);
                        float dmg = (fallH - 4.5f) * 5.2f * (rolled ? 0.55f : 1.0f);
                        p.hp = std::max(0.0f, p.hp - dmg);
                        p.timeSinceLastDamage = 0.0f;
                        p.damageFlashTimer = 0.48f;
                        p.cameraShakeTimer = std::max(p.cameraShakeTimer, std::min(0.60f, 0.22f + (fallH - 4.5f) * 0.02f));
                        if (rolled) { p.dodgeTimer = 0.35f; p.toastText = "PARKOUR ROLL! FALL DAMAGE -" + std::to_string(static_cast<int>(std::lround(dmg))) + " HP"; }
                        else { p.staggerTimer = 0.35f; p.velX *= 0.25f; p.velZ *= 0.25f; p.toastText = "FALL DAMAGE -" + std::to_string(static_cast<int>(std::lround(dmg))) + " HP"; }
                        p.toastTimer = 2.6f;
                        audio.Play(SfxId::DinoStomp, 0.85f, rolled ? 1.15f : 0.78f);
                        if (p.hp <= 0.0f)
                            TriggerPlayerDown(p, "FELL FROM HEIGHT! RESPAWNING...", false, audio);
                    }
                }
                p.velY = 0.0f;
                p.grounded = true;
                p.wasAirborneOnFoot = false;
                p.fallPeakY = p.pos.y;
            }
        }
        else if (p.ridingDinoIdx < 0)
        {
            p.wasAirborneOnFoot = false;
            p.fallPeakY = p.pos.y;
        }

        // Dodge-roll / crouch burst on B (NEVER exits game!)
        if (in.btnB && p.dodgeTimer <= 0.0f && p.stamina >= 18.0f)
        {
            p.dodgeTimer = 0.28f;
            p.stamina -= 18.0f;
            audio.Play(SfxId::Footstep, 0.7f, 1.3f);
        }
    }

    // Fast responsive GTA/CoD movement (8.8 m/s jog, 14.8 m/s sprint; 15-22 m/s mounted; 24+ m/s flying!)
    float moveMag = std::sqrt(in.moveX * in.moveX + in.moveZ * in.moveZ);
    p.isMoving = (moveMag > 0.05f) || p.isFlying;
    float baseSpeed = cfg.walkSpeed;
    if (p.isFlying)
    {
        float spdMul = (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()))
            ? GetDinoSpeedMult(p.dinos[p.ridingDinoIdx]) : 1.0f;
        baseSpeed = cfg.flightSpeed * spdMul;
    }
    else if (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()))
    {
        const auto& rd = p.dinos[p.ridingDinoIdx];
        baseSpeed = std::max(cfg.dinoRideSpeed * 0.85f, species[rd.speciesIdx].baseSpeed) * GetDinoSpeedMult(rd);
    }

    bool riding = (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()));
    float activeStamina = riding ? p.dinos[p.ridingDinoIdx].stamina : p.stamina;
    bool canSprint = in.sprinting && activeStamina > 2.0f;
    p.isSprinting = canSprint && p.isMoving;
    float sprintMul = p.isFlying ? 1.40f : (riding ? 1.45f : (cfg.sprintSpeed / std::max(cfg.walkSpeed, 1.0f)));
    float speed = canSprint ? (baseSpeed * sprintMul) : baseSpeed;
    if (p.dodgeTimer > 0.0f && !p.isFlying) speed = baseSpeed * 1.75f;

    // Separate Player & Dino Stamina!
    if (riding)
    {
        auto& rd = p.dinos[p.ridingDinoIdx];
        if (canSprint && p.isMoving) rd.stamina = std::max(0.0f, rd.stamina - 14.0f * dt);
        else rd.stamina = std::min(rd.maxStamina, rd.stamina + 22.0f * dt);
        p.stamina = std::min(100.0f, p.stamina + 26.0f * dt);
    }
    else
    {
        if (canSprint && p.isMoving) p.stamina = std::max(0.0f, p.stamina - 15.0f * dt);
        else p.stamina = std::min(100.0f, p.stamina + 26.0f * dt);
    }

    p.pos.x += p.recoilVelX * dt;
    p.pos.z += p.recoilVelZ * dt;
    float damp = std::max(0.0f, 1.0f - 8.5f * dt);
    p.recoilVelX *= damp;
    p.recoilVelZ *= damp;

    // v2.5: Realistic inertia acceleration/deceleration, turn-rate damping, body lean & stride sync!
    float targetVx = 0.0f, targetVz = 0.0f;
    float desiredInputMag = std::clamp(moveMag, 0.0f, 1.0f);
    if (p.staggerTimer > 0.0f) desiredInputMag *= 0.35f;
    if (p.isMoving)
    {
        float sinY = std::sin(p.camYaw);
        float cosY = std::cos(p.camYaw);
        float dx = sinY * in.moveZ + cosY * in.moveX;
        float dz = cosY * in.moveZ - sinY * in.moveX;
        float len = std::sqrt(dx * dx + dz * dz);
        if (len > 0.001f) { dx /= len; dz /= len; }
        else if (p.isFlying) { dx = std::sin(p.yaw); dz = std::cos(p.yaw); desiredInputMag = 0.65f; }
        targetVx = dx * speed * (p.isFlying ? std::max(0.55f, desiredInputMag) : desiredInputMag);
        targetVz = dz * speed * (p.isFlying ? std::max(0.55f, desiredInputMag) : desiredInputMag);
    }

    float accelRate = p.grounded ? 15.0f : 4.2f;
    float decelRate = p.grounded ? 13.5f : 1.5f;
    float turnRate  = 10.5f;
    if (p.isFlying) { accelRate = 8.5f; decelRate = 4.2f; turnRate = 4.4f; }
    else if (riding)
    {
        float dinoH = GetDinoEffectiveHeight(p.dinos[p.ridingDinoIdx]);
        float wf = std::clamp((dinoH - 1.6f) / 8.0f, 0.0f, 1.0f);
        accelRate = 13.0f - wf * 6.8f;
        decelRate = 11.5f - wf * 5.2f;
        turnRate  = 9.8f  - wf * 4.8f;
    }
    float rate = (desiredInputMag > 0.05f || p.isFlying) ? accelRate : decelRate;
    float blendV = std::min(1.0f, rate * dt);
    p.velX += (targetVx - p.velX) * blendV;
    p.velZ += (targetVz - p.velZ) * blendV;

    float actualSpeed = std::sqrt(p.velX * p.velX + p.velZ * p.velZ);
    if (actualSpeed < 0.06f && desiredInputMag <= 0.05f && !p.isFlying) { p.velX = 0.0f; p.velZ = 0.0f; actualSpeed = 0.0f; }
    p.moveSpeed = actualSpeed;
    p.isMoving = (actualSpeed > 0.12f) || p.isFlying;

    float step = actualSpeed * dt;
    p.pos.x += p.velX * dt;
    p.pos.z += p.velZ * dt;

    if (actualSpeed > 0.15f)
    {
        float targetYaw = std::atan2(p.velX, p.velZ);
        float diff = WrapAngle(targetYaw - p.yaw);
        p.yaw += diff * std::min(1.0f, turnRate * dt);
        float targetLean = std::clamp(-diff * (actualSpeed / std::max(speed, 1.0f)) * 0.24f, -0.22f, 0.22f);
        p.turnLean += (targetLean - p.turnLean) * std::min(1.0f, 7.0f * dt);
        // v3.2.0: Smooth forward torso pitch proportional to acceleration (idle -> walk -> jog -> sprint)
        float speedAccel = (actualSpeed - p.prevMoveSpeed) / std::max(dt, 0.005f);
        float targetFwdLean = std::clamp(speedAccel * 0.028f + (actualSpeed / std::max(cfg.sprintSpeed, 1.0f)) * 0.14f, -0.06f, 0.24f);
        p.forwardLean += (targetFwdLean - p.forwardLean) * std::min(1.0f, 8.5f * dt);
        p.prevMoveSpeed = actualSpeed;
        p.isAiming = in.holdLT && (p.drivingVehicleIdx < 0) && !p.climbing && !p.swimming;
        if (p.isAiming) p.yaw = p.camYaw;

        if (riding)
        {
            float stride = GetDinoStrideLength(p.dinos[p.ridingDinoIdx].speciesIdx, p.dinos[p.ridingDinoIdx].stage);
            p.animTime += step / std::max(0.6f, stride);
        }
        else
        {
            // animTime is clip seconds. One cycle is two steps.
            // Run clip 0.700s, ~1.5m/step => 3.0m/cycle, but sprint 7.8 m/s would be ~2.6 cycles/s.
            // Use a 3.7m run cycle so sprint lands near 2.1 cycles/s, inside 1.6-2.2.
            // Walk clip 1.033s, cycle ~1.9m (about 0.95m/step).
            const bool sprinting = p.isSprinting || actualSpeed > 6.2f;
            const float clipDur = sprinting ? 0.700f : 1.033f;
            const float cycleDist = sprinting ? 3.15f : 1.80f;
            p.animTime += dt * clipDur * (actualSpeed / cycleDist);
        }

        p.footstepTimer -= dt;
        if (p.footstepTimer <= 0.0f && p.grounded)
        {
            float stride = riding ? GetDinoStrideLength(p.dinos[p.ridingDinoIdx].speciesIdx, p.dinos[p.ridingDinoIdx].stage) : ((p.isSprinting || actualSpeed > 6.2f) ? 1.85f : 0.95f);
        p.footstepTimer = std::clamp(stride / std::max(actualSpeed * 2.0f, 1.0f), 0.18f, 0.55f);
            audio.Play(riding ? SfxId::DinoStomp : SfxId::Footstep, riding ? 0.45f : 0.35f, canSprint ? 1.12f : 0.96f);
        }
    }
    else
    {
        p.turnLean *= std::max(0.0f, 1.0f - 8.0f * dt);
        p.animTime += dt * 0.5f;
    }

    float colRad = 0.45f;
    if (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()))
    {
        const auto& rd = p.dinos[p.ridingDinoIdx];
        colRad = GetDinoBodyRadius(rd.speciesIdx, rd.stage);
    }

    XMFLOAT3 beforeCol = p.pos;
    XMFLOAT3 sweptNrm = { 0.0f, 0.0f, 1.0f };
    bool hitBuilding = false;
    if (p.inInstancedArena)
    {
        float dx = p.pos.x - ARENA_INST_X, dz = p.pos.z - ARENA_INST_Z;
        float dist = std::sqrt(dx * dx + dz * dz);
        float maxR = ARENA_INST_RADIUS - colRad;
        if (dist > maxR && dist > 0.01f)
        {
            p.pos.x = ARENA_INST_X + (dx / dist) * maxR;
            p.pos.z = ARENA_INST_Z + (dz / dist) * maxR;
        }
    }
    else if (p.inInteriorSlot >= 0)
    {
        if (p.doorCooldown > 0.0f) p.doorCooldown = std::max(0.0f, p.doorCooldown - dt);
        if (p.doorPushTimer > 0.0f) p.doorPushTimer = std::max(0.0f, p.doorPushTimer - dt);
        float hz = static_cast<float>(p.inInteriorSlot) * HOUSE_INST_Z_STEP;
        if (p.doorCooldown <= 0.0f && p.pos.z > hz + 3.70f && std::fabs(p.pos.x - HOUSE_INST_X) < 1.35f)
            ExitInterior(p, audio);
        else
        {
            p.pos.x = std::clamp(p.pos.x, HOUSE_INST_X - 5.2f, HOUSE_INST_X + 5.2f);
            p.pos.z = std::clamp(p.pos.z, hz - 4.2f, hz + 4.2f);
            if (p.pos.y < 0.0f) { p.pos.y = 0.0f; p.velY = 0.0f; p.grounded = true; }
        }
    }
    else
    {
        if (p.doorCooldown > 0.0f) p.doorCooldown = std::max(0.0f, p.doorCooldown - dt);
        if (p.doorPushTimer > 0.0f) p.doorPushTimer = std::max(0.0f, p.doorPushTimer - dt);
        p.pos.x = std::clamp(p.pos.x, WORLD_MIN_X + 4.0f, WORLD_MAX_X - 4.0f);
        p.pos.z = std::clamp(p.pos.z, WORLD_MIN_Z + 4.0f, WORLD_MAX_Z - 4.0f);
        float surfY = physics::GetSurfaceHeight(p.pos.x, p.pos.z, p.pos.y);

        // v3.3.0: Clean rooftop landing & high-speed-only flyer collision (NEVER triggers on slow roof landings or dead/dismounted dinos!)
        if (p.isFlying && p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()))
        {
            auto& fd = p.dinos[p.ridingDinoIdx];
            if (!fd.knockedOut && fd.hp > 0.0f && fd.crashDamageCooldown <= 0.0f)
            {
                float flySpd = std::sqrt(p.velX * p.velX + p.velZ * p.velZ + p.velY * p.velY);
                XMFLOAT3 preCol = p.pos;
                bool hitWall = false;
                for (const auto& ab : colliders)
                {
                    if (p.pos.y >= ab.maxPt.y - 0.85f) continue;
                    if (p.pos.y + 1.2f > ab.minPt.y &&
                        p.pos.x + 1.2f > ab.minPt.x && p.pos.x - 1.2f < ab.maxPt.x &&
                        p.pos.z + 1.2f > ab.minPt.z && p.pos.z - 1.2f < ab.maxPt.z)
                    { hitWall = true; break; }
                }
                bool hardGroundSlam = (p.pos.y <= surfY + 0.35f && p.velY < -14.0f);
                if ((hitWall && flySpd > 14.5f) || hardGroundSlam)
                {
                    fd.crashDamageCooldown = 1.25f;
                    float dmg = std::clamp((flySpd - 13.0f) * 2.4f, 6.0f, 45.0f);
                    fd.hp = std::max(1.0f, fd.hp - dmg);
                    fd.hitFlashTimer = 0.35f;
                    p.hp  = std::max(5.0f, p.hp - dmg * 0.22f);
                    p.cameraShakeTimer = std::max(p.cameraShakeTimer, 0.28f);
                    p.velX *= -0.25f; p.velZ *= -0.25f; p.velY = std::max(1.5f, -p.velY * 0.20f);
                    if (hitWall) { p.pos.x = preCol.x - std::sin(p.yaw) * 1.4f; p.pos.z = preCol.z - std::cos(p.yaw) * 1.4f; }
                    p.toastText = "FLYER IMPACT! -" + std::to_string((int)dmg) + " DINO HP";
                    p.toastTimer = 1.8f;
                    audio.Play(SfxId::BattleHit, 0.72f, 0.82f);
                    if (dmg >= 40.0f && flySpd > 26.0f) { p.isFlying = false; p.ridingDinoIdx = -1; p.flightRoll = 0.0f; p.flightPitch = 0.0f; p.glideBlend = 0.0f; p.flapAmp = 0.0f; p.grounded = false; p.toastText = "HIGH-SPEED CRASH! UNSEATED!"; }
                }
            }
        }

        // v4.1.0: Solid horizontal separation between ridden ground dinosaurs and vehicles/police cruisers (T-Rex never swallows cars!)
        if (riding && !p.isFlying)
        {
            for (auto& vv : vehicles)
            {
                if (vv.wrecked) continue;
                if (std::fabs(p.pos.x - vv.pos.x) > colRad + 5.0f || std::fabs(p.pos.z - vv.pos.z) > colRad + 5.0f) continue;
                physics::ResolveDinoChainVsOBB(p.pos, p.yaw, std::clamp(colRad * 0.85f, 0.7f, 2.4f), false, p.animTime, vv.pos, vv.yaw, vv.halfW, vv.halfL);
            }
            for (auto& pu : policeUnits)
            {
                if (!pu.isCruiser || pu.hp <= 0.0f) continue;
                if (std::fabs(p.pos.x - pu.pos.x) > colRad + 5.0f || std::fabs(p.pos.z - pu.pos.z) > colRad + 5.0f) continue;
                physics::ResolveDinoChainVsOBB(p.pos, p.yaw, std::clamp(colRad * 0.85f, 0.7f, 2.4f), false, p.animTime, pu.pos, pu.yaw, 1.02f, 2.38f);
            }
        }
        // v4.1.0: Always push flying dinosaurs cleanly out of building walls at ANY speed (including slow/hovering & inside-AABB minimum-penetration ejection!)
        if (p.isFlying)
        {
            const float rFly = 2.95f; // Wide wing-safe clearance radius for Pteranodon / Quetzalcoatlus
            for (const auto& ab : colliders)
            {
                if (p.pos.y >= ab.maxPt.y - 0.85f || p.pos.y + 1.2f <= ab.minPt.y) continue;
                bool insideXZ = (p.pos.x >= ab.minPt.x && p.pos.x <= ab.maxPt.x && p.pos.z >= ab.minPt.z && p.pos.z <= ab.maxPt.z);
                if (insideXZ)
                {
                    // Center penetrated inside building AABB: compute shortest exit face and eject immediately + rFly!
                    float dL = p.pos.x - ab.minPt.x;
                    float dR = ab.maxPt.x - p.pos.x;
                    float dB = p.pos.z - ab.minPt.z;
                    float dF = ab.maxPt.z - p.pos.z;
                    float m = std::min(std::min(dL, dR), std::min(dB, dF));
                    if (m == dL)      { p.pos.x = ab.minPt.x - rFly; if (p.velX > 0.0f) p.velX = 0.0f; }
                    else if (m == dR) { p.pos.x = ab.maxPt.x + rFly; if (p.velX < 0.0f) p.velX = 0.0f; }
                    else if (m == dB) { p.pos.z = ab.minPt.z - rFly; if (p.velZ > 0.0f) p.velZ = 0.0f; }
                    else              { p.pos.z = ab.maxPt.z + rFly; if (p.velZ < 0.0f) p.velZ = 0.0f; }
                    continue;
                }
                float cx = std::clamp(p.pos.x, ab.minPt.x, ab.maxPt.x);
                float cz = std::clamp(p.pos.z, ab.minPt.z, ab.maxPt.z);
                float ddx = p.pos.x - cx, ddz = p.pos.z - cz;
                float d2 = ddx * ddx + ddz * ddz;
                if (d2 < rFly * rFly)
                {
                    float d = std::sqrt(std::max(d2, 1e-6f));
                    p.pos.x = cx + (ddx / d) * rFly;
                    p.pos.z = cz + (ddz / d) * rFly;
                }
            }
            // v4.1.0: Secondary vertical roof-ejection fallback if flyer still overlaps ANY building AABB (e.g. narrow <2.95m gap between close houses)
            bool stillOverlapping = false;
            float maxRoofTopY = p.pos.y;
            for (const auto& ab : colliders)
            {
                if (p.pos.y >= ab.maxPt.y - 0.85f || p.pos.y + 1.2f <= ab.minPt.y) continue;
                float cx2 = std::clamp(p.pos.x, ab.minPt.x, ab.maxPt.x);
                float cz2 = std::clamp(p.pos.z, ab.minPt.z, ab.maxPt.z);
                float dx2 = p.pos.x - cx2, dz2 = p.pos.z - cz2;
                if (dx2 * dx2 + dz2 * dz2 < (rFly - 0.15f) * (rFly - 0.15f))
                {
                    stillOverlapping = true;
                    maxRoofTopY = std::max(maxRoofTopY, ab.maxPt.y);
                }
            }
            if (stillOverlapping)
            {
                p.pos.y = maxRoofTopY + 1.8f;
                if (p.velY < 0.0f) p.velY = 0.0f;
            }
            if (p.pos.y < surfY + 0.65f) p.pos.y = surfY + 0.65f;
        }
        float roofSnapY = physics::GetRoofSupportY(p.pos, colRad, p.pos.y, colliders);
        float groundSnapY = std::max(surfY, roofSnapY);
        if (!p.isFlying && !p.climbing && !p.swimming && p.drivingVehicleIdx < 0)
        {
            // v4.1.0: Tight 0.12m ledge threshold so T-Rex / players immediately drop under gravity when stepping off a ledge!
            if (p.grounded && p.pos.y > groundSnapY + 0.12f) { p.grounded = false; p.velY = std::min(p.velY, -1.2f); }
            if (!p.grounded && p.pos.y > groundSnapY + 0.25f && std::fabs(p.velY) < 0.05f) p.velY = -3.5f; // Anti-midair-freeze safeguard
            if (p.grounded) { p.pos.y = groundSnapY; p.velY = 0.0f; }
            else if (p.pos.y <= groundSnapY) { p.pos.y = groundSnapY; p.velY = 0.0f; p.grounded = true; }
        }
        else if (p.pos.y < surfY && !p.swimming) { p.pos.y = surfY; p.velY = 0.0f; p.grounded = true; }
        if (p.doorCooldown <= 0.0f && p.drivingVehicleIdx < 0 && p.ridingDinoIdx < 0 && p.menu == MenuMode::None && !p.climbing && !p.swimming)
        {
            bool entered = false;
            for (size_t hi = 0; hi < houses.size(); ++hi)
            {
                const auto& h = houses[hi];
                if (h.ownerPlayerIdx == p.playerIndex && physics::Dist2D(p.pos, h.pos) < 3.6f)
                { EnterInterior(p, static_cast<int>(hi), h.name, { h.pos.x, physics::GetTerrainHeight(h.pos.x, h.pos.z + 4.8f), h.pos.z + 4.8f }, audio); entered = true; break; }
            }
            if (!entered)
            {
                for (const auto& bd : buildingDoors)
                    if (physics::Dist2D(p.pos, bd.doorPos) < 1.95f)
                    { EnterInterior(p, bd.interiorSlot, bd.name, bd.exitPos, audio); break; }
            }
        }
        XMFLOAT3 prevStepPos = {
            p.pos.x - std::sin(p.yaw) * p.moveSpeed * dt,
            p.pos.y,
            p.pos.z - std::cos(p.yaw) * p.moveSpeed * dt
        };
        hitBuilding = physics::ResolveSweptCircleVsAABBs(prevStepPos, p.pos, colRad, colliders, &sweptNrm);
    }
    float pushX = p.pos.x - beforeCol.x;
    float pushZ = p.pos.z - beforeCol.z;
    float pushLen = hitBuilding ? std::max(0.08f, std::sqrt(pushX * pushX + pushZ * pushZ)) : 0.0f;
    if (hitBuilding && std::sqrt(pushX * pushX + pushZ * pushZ) < 0.01f) { pushX = sweptNrm.x * 0.1f; pushZ = sweptNrm.z * 0.1f; }

    // v2.5: Parkour wall-climb latch, mid-air auto ledge-grab & auto-vault on foot!
    if (hitBuilding && !riding && !p.inInstancedArena && p.stamina > 8.0f)
    {
        // Find top height of the wall/building we just touched
        float wallTopY = 0.0f;
        for (const auto& b : colliders)
        {
            if (p.pos.x >= b.minPt.x - 1.1f && p.pos.x <= b.maxPt.x + 1.1f &&
                p.pos.z >= b.minPt.z - 1.1f && p.pos.z <= b.maxPt.z + 1.1f &&
                b.maxPt.y > p.pos.y + 0.35f)
            {
                wallTopY = std::max(wallTopY, b.maxPt.y);
            }
        }
        if (wallTopY > p.pos.y + 0.4f)
        {
            float remH = wallTopY - p.pos.y;
            if (remH <= 1.85f && (!p.grounded || in.holdA))
            {
                // Auto-vault low obstacle / automatic mid-air ledge grab & mantle!
                p.pos.y = wallTopY + 0.02f;
                p.pos.x -= sweptNrm.x * 0.95f;
                p.pos.z -= sweptNrm.z * 0.95f;
                p.velY = 0.0f; p.grounded = true; p.wasAirborneOnFoot = false; p.fallPeakY = p.pos.y;
                p.ledgeGrabTimer = 0.32f;
                if (p.pos.y >= 8.0f) AdvanceCareer(p, "climb_roof", 1, audio);
                audio.Play(SfxId::Footstep, 0.68f, 1.32f);
            }
            else if (in.holdA && desiredInputMag > 0.2f)
            {
                // Latch onto ANY building/wall to climb!
                p.climbing = true;
                p.climbNormal = sweptNrm;
                p.climbTopY = wallTopY;
                p.velX = 0.0f; p.velZ = 0.0f; p.velY = 0.0f;
                p.grounded = false;
                audio.Play(SfxId::Footstep, 0.6f, 1.18f);
            }
        }
    }

    // Auto-advance multi-stage "reach" career waypoint when arriving within 22m!
    if (const CareerStageDef* st = GetActiveCareerStage())
    {
        if (st->targetType == "reach" && physics::Dist2D(p.pos, st->markerPos) < 22.0f)
            AdvanceCareer(p, "reach", 1, audio);
        else if (st->targetType == "climb_roof" && p.pos.y >= 8.0f)
            AdvanceCareer(p, "climb_roof", 1, audio);
    }

    if (!p.inInstancedArena && !p.arenaActive && p.menu == MenuMode::None && p.pos.y < 4.0f && p.arenaReentryCooldown <= 0.0f)
    {
        float dArena = physics::Dist2D(p.pos, arenaCenter);
        bool wasIn = p.inArenaZone;
        p.inArenaZone = (dArena < arenaRadius * 0.85f);
        if (p.inArenaZone && !wasIn)
        {
            bool anyLive = false;
            for (int oi = 0; oi < MAX_LOCAL_PLAYERS; ++oi)
                if (oi != p.playerIndex && players[oi].arenaActive && players[oi].inInstancedArena) anyLive = true;
            if (anyLive) StartOrJoinInstancedArena(p, MAX_LOCAL_PLAYERS, audio);
            else { OpenArenaModeSelect(p, audio); }
        }
    }

    // Building crash damage hits the DINOSAUR (not the player!), with localized breach & settled base rubble!
    if (p.ridingDinoIdx >= 0 && pushLen > 0.05f && p.isMoving && p.moveSpeed >= cfg.dinoCrashMinSpeed && p.cameraShakeTimer <= 0.05f)
    {
        auto& rd = p.dinos[p.ridingDinoIdx];
        if (rd.crashDamageCooldown <= 0.0f)
        {
            rd.crashDamageCooldown = 1.2f;
            float crashDmg = std::clamp((p.moveSpeed - cfg.dinoCrashMinSpeed + 2.0f) * 3.5f, 6.0f, 28.0f);
            rd.hp = std::max(1.0f, rd.hp - crashDmg);
            rd.hitFlashTimer = 0.35f;
        }
        XMFLOAT3 nrm = { pushX / pushLen, 0.0f, pushZ / pushLen };
        XMFLOAT3 hitPt = { p.pos.x - nrm.x * colRad, 0.0f, p.pos.z - nrm.z * colRad };
        TriggerBuildingImpact(hitPt, nrm, canSprint ? 1.15f : 0.85f, &p, audio, GetDinoEffectiveHeight(rd) * 0.55f);
    }

    // Update owned dinosaurs: hatching, loyal bodyguard AI, Dino Commands (PROTECT/STAY/FLEE/ATTACK), comfortable farther follow!
    for (size_t i = 0; i < p.dinos.size(); ++i)
    {
        auto& d = p.dinos[i];
        if (d.crashDamageCooldown > 0.0f) d.crashDamageCooldown = std::max(0.0f, d.crashDamageCooldown - dt);
        if (d.hitFlashTimer > 0.0f) d.hitFlashTimer = std::max(0.0f, d.hitFlashTimer - dt);
        if (d.attackTimer > 0.0f) d.attackTimer = std::max(0.0f, d.attackTimer - dt);
        if (d.isEgg)
        {
            d.hatchTimer -= dt;
            if (d.hatchTimer <= 0.0f)
            {
                d.isEgg = false;
                p.toastText = species[d.speciesIdx].name + " Egg Hatched!";
                p.toastTimer = 4.0f;
                audio.Play(SfxId::EggHatch, 0.75f, 1.0f);
            }
            continue;
        }
        d.hunger = std::max(0.0f, d.hunger - cfg.hungerDrainRate * dt);
        d.rest = std::max(0.0f, d.rest - cfg.restDrainRate * dt);
        d.timeSinceLastDamage += dt;
        if (d.knockedOut) { d.moveSpeed = 0.0f; continue; }
        if (!p.arenaActive && d.hunger > 25.0f && d.timeSinceLastDamage >= cfg.healthRegenDelay && d.hp > 0.0f && d.hp < d.maxHp)
            d.hp = std::min(d.maxHp, d.hp + cfg.dinoHealthRegenRate * dt);

        if (static_cast<int>(i) == p.ridingDinoIdx)
        {
            d.pos = p.pos;
            d.yaw = p.yaw;
            d.moveSpeed = p.moveSpeed;
            d.animTime = p.animTime;
            continue;
        }

        d.moveSpeed = 0.0f;
        float bodyR = GetDinoBodyRadius(d.speciesIdx, d.stage);
        float dSpd = species[std::clamp(d.speciesIdx, 0, (int)species.size() - 1)].baseSpeed;

        // Command 2: FLEE / RUN AWAY from danger!
        if (d.command == 2)
        {
            XMFLOAT3 danger = p.pos;
            float bestD = 55.0f;
            for (const auto& pu : policeUnits) { float dd = physics::Dist2D(d.pos, pu.pos); if (dd < bestD) { bestD = dd; danger = pu.pos; } }
            for (const auto& wd : wildDinos) { if (!wd.tamed && wd.aggro) { float dd = physics::Dist2D(d.pos, wd.pos); if (dd < bestD) { bestD = dd; danger = wd.pos; } } }
            float distDanger = physics::Dist2D(d.pos, danger);
            if (distDanger < 52.0f)
            {
                float dx = d.pos.x - danger.x;
                float dz = d.pos.z - danger.z;
                float dl = std::max(0.1f, std::sqrt(dx * dx + dz * dz));
                float step = dSpd * 1.15f * dt;
                d.pos.x = std::clamp(d.pos.x + (dx / dl) * step, -cfg.cityGridHalfExtent + 5.0f, cfg.cityGridHalfExtent - 5.0f);
                d.pos.z = std::clamp(d.pos.z + (dz / dl) * step, -cfg.cityGridHalfExtent + 5.0f, cfg.cityGridHalfExtent - 5.0f);
                SmoothDinoYaw(d.yaw, std::atan2(dx, dz), 7.5f, dt);
                d.moveSpeed = dSpd * 1.15f;
                d.animTime += step / GetDinoStrideLength(d.speciesIdx, d.stage);
                physics::ResolveCircleVsAABBs(d.pos, bodyR, colliders);
            }
            continue;
        }

        // Command 1: STAY HERE calmly
        if (d.command == 1)
        {
            d.animTime += dt * 0.35f;
            continue;
        }

        // Command 0 (PROTECT ME) or 3 (ATTACK TARGET): Loyal Bodyguard AI!
        bool engagedThreat = false;
        if (static_cast<int>(i) == p.activeDinoIdx && (d.command == 0 || d.command == 3))
        {
            float aggroRange = (d.command == 3) ? 34.0f : 22.0f;
            XMFLOAT3 targetPos = { 0, 0, 0 };
            int threatKind = 0; // 1=wildDino, 2=police, 3=toughPed
            int threatIdx = -1;
            float bestDist = aggroRange;
            for (size_t wi = 0; wi < wildDinos.size(); ++wi)
            {
                const auto& wd = wildDinos[wi];
                if (wd.tamed || wd.respawnTimer > 0.0f) continue;
                if (!wd.aggro && d.command != 3) continue;
                float dd = physics::Dist2D(p.pos, wd.pos);
                if (dd < bestDist) { bestDist = dd; threatKind = 1; threatIdx = (int)wi; targetPos = wd.pos; }
            }
            for (size_t pi = 0; pi < policeUnits.size(); ++pi)
            {
                const auto& pu = policeUnits[pi];
                if (pu.hp <= 0.0f) continue;
                if (pu.targetPlayerIdx != p.playerIndex && d.command != 3) continue;
                float dd = physics::Dist2D(p.pos, pu.pos);
                if (dd < bestDist) { bestDist = dd; threatKind = 2; threatIdx = (int)pi; targetPos = pu.pos; }
            }
            for (size_t pe = 0; pe < pedestrians.size(); ++pe)
            {
                const auto& ped = pedestrians[pe];
                if (ped.state != PedState::Fight) continue;
                float dd = physics::Dist2D(p.pos, ped.pos);
                if (dd < bestDist) { bestDist = dd; threatKind = 3; threatIdx = (int)pe; targetPos = ped.pos; }
            }

            if (threatKind > 0 && threatIdx >= 0)
            {
                engagedThreat = true;
                float distToT = physics::Dist2D(d.pos, targetPos);
                if (distToT > bodyR + 2.2f)
                {
                    float dx = (targetPos.x - d.pos.x) / distToT;
                    float dz = (targetPos.z - d.pos.z) / distToT;
                    float step = std::min(distToT - (bodyR + 1.8f), dSpd * 1.15f * dt);
                    d.pos.x += dx * step;
                    d.pos.z += dz * step;
                    d.yaw = std::atan2(dx, dz);
                    d.moveSpeed = dSpd * 1.15f;
                    d.animTime += step / GetDinoStrideLength(d.speciesIdx, d.stage);
                    physics::ResolveCircleVsAABBs(d.pos, bodyR, colliders);
                }
                else if (d.attackTimer <= 0.0f)
                {
                    d.attackTimer = 1.25f;
                    float biteDmg = GetDinoEffectiveDamage(d) * 0.72f;
                    audio.Play(SfxId::DinoRoar, 0.7f, species[d.speciesIdx].roarPitch);
                    if (threatKind == 1)
                    {
                        wildDinos[threatIdx].hp -= biteDmg;
                        SpawnBloodBurst(wildDinos[threatIdx].pos, 6);
                        if (wildDinos[threatIdx].hp <= 0.0f) { wildDinos[threatIdx].respawnTimer = 45.0f; wildDinos[threatIdx].aggro = false; AwardDinoXp(p, d, 50, audio); }
                    }
                    else if (threatKind == 2)
                    {
                        policeUnits[threatIdx].hp -= biteDmg;
                        SpawnBloodBurst(policeUnits[threatIdx].pos, 6);
                    }
                    else if (threatKind == 3)
                    {
                        pedestrians[threatIdx].hp -= biteDmg;
                        SpawnBloodBurst(pedestrians[threatIdx].pos, 5);
                        if (pedestrians[threatIdx].hp <= 0.0f) { pedestrians[threatIdx].state = PedState::KnockedOut; pedestrians[threatIdx].koTimer = 30.0f; }
                    }
                }
            }
        }

        // Comfortable farther follow distance (scaled to dino size - NEVER backs away when player approaches!)
        if (!engagedThreat && d.following)
        {
            float dist = physics::Dist2D(d.pos, p.pos);
            float followDist = std::max(7.5f, bodyR * 3.4f + 4.5f) + static_cast<float>(i) * 2.4f;
            if (dist > followDist + 1.8f)
            {
                float dx = (p.pos.x - d.pos.x) / dist;
                float dz = (p.pos.z - d.pos.z) / dist;
                float moveStep = std::min(dist - followDist, dSpd * 0.92f * dt);
                if (moveStep > 0.015f)
                {
                    d.pos.x += dx * moveStep;
                    d.pos.z += dz * moveStep;
                    SmoothDinoYaw(d.yaw, std::atan2(dx, dz), 6.5f, dt);
                    d.moveSpeed = dSpd * 0.92f;
                    d.animTime += moveStep / GetDinoStrideLength(d.speciesIdx, d.stage);
                    physics::ResolveCircleVsAABBs(d.pos, bodyR, colliders);
                }
            }
            else
            {
                d.animTime += dt * 0.35f; // Stands calmly right where it is!
            }
        }
    }

    // Check exterior Paycom Center Battle Arena entry (ONLY when NOT inside the instanced Coliseum!)
    if (!p.inInstancedArena && p.arenaReentryCooldown <= 0.0f)
    {
        bool nowInArena = (physics::Dist2D(p.pos, arenaCenter) < arenaRadius - 2.0f);
        if (nowInArena && !p.inArenaZone)
        {
            p.inArenaZone = true;
            OpenArenaModeSelect(p, audio); // v4.2.0 either/or: Classic vs Pokemon-Style (+ Trainer Prep)
            for (int oi = 0; oi < MAX_LOCAL_PLAYERS; ++oi)
            {
                if (&players[oi] != &p && players[oi].arenaActive && players[oi].inArenaZone)
                {
                    p.arenaBattleType = players[oi].arenaBattleType;
                    p.arenaNpcSpeciesIdx = players[oi].arenaNpcSpeciesIdx;
                    break;
                }
            }
            audio.Play(SfxId::UiClick, 0.65f, 1.0f);
        }
        else if (!nowInArena && p.inArenaZone)
        {
            p.inArenaZone = false;
            p.arenaActive = false;
            for (auto& d : p.dinos)
                if (!d.isEgg && d.hp <= 0.0f) d.hp = d.maxHp * 0.5f;
            if (p.menu == MenuMode::ArenaSetup)
            {
                p.menu = MenuMode::None;
                p.menuCursor = 0;
            }
        }
    }

    // Active Arena NPC Tactical AI (4 Difficulty Levels: ROOKIE, PRO, VETERAN, APEX CHAMPION)
    if (p.arenaActive && p.arenaBattleType != 1)
    {
        int diff = std::clamp(p.arenaDifficulty, 0, 3);
        static const float kDiffSpeed[4] = { 4.8f, 6.0f, 7.2f, 8.6f };
        static const float kDiffCd[4]    = { 2.5f, 1.9f, 1.45f, 1.1f };
        static const float kDiffDmg[4]   = { 9.5f, 12.5f, 16.5f, 21.0f };
        int nBots = static_cast<int>(p.arenaNpcs.size());
        for (int bi = 0; bi < nBots; ++bi)
        {
            auto& nf = p.arenaNpcs[bi];
            if (nf.hp <= 0.0f) continue;
            float dToP = physics::Dist2D(nf.pos, p.pos);
            float dx = (dToP > 0.01f) ? ((p.pos.x - nf.pos.x) / dToP) : 0.0f;
            float dz = (dToP > 0.01f) ? ((p.pos.z - nf.pos.z) / dToP) : 1.0f;
            float sx = -dz, sz = dx;
            float mx = 0.0f, mz = 0.0f, spd = kDiffSpeed[diff];
            if (diff >= 2 && nBots > 1)
            {
                float flankAng = (static_cast<float>(bi) / static_cast<float>(nBots)) * 6.28318f + nf.animTime * (diff == 3 ? 0.55f : 0.32f);
                float flankR = (nf.attackTimer > 0.65f) ? 8.5f : 4.2f;
                float fdx = (p.pos.x + std::cos(flankAng) * flankR) - nf.pos.x;
                float fdz = (p.pos.z + std::sin(flankAng) * flankR) - nf.pos.z;
                float fd = std::sqrt(fdx * fdx + fdz * fdz);
                if (fd > 0.6f) { mx += (fdx / fd) * spd; mz += (fdz / fd) * spd; }
                if (p.swingAnimTimer > 0.05f && dToP < 9.5f) { float ev = (bi % 2 == 0) ? 1.0f : -1.0f; mx += sx * spd * 0.85f * ev; mz += sz * spd * 0.85f * ev; }
            }
            else if (diff == 1)
            {
                float ss = (bi % 2 == 0) ? 1.0f : -1.0f;
                if (nf.hp < nf.maxHp * 0.35f && nf.attackTimer > 0.9f && dToP < 9.0f) { mx = (-dx * 0.7f + sx * 0.7f * ss) * spd; mz = (-dz * 0.7f + sz * 0.7f * ss) * spd; }
                else if (dToP > 5.0f) { mx = (dx * 0.80f + sx * 0.55f * ss) * spd; mz = (dz * 0.80f + sz * 0.55f * ss) * spd; }
            }
            else if (dToP > 4.2f) { mx = dx * spd; mz = dz * spd; }

            float mvLen = std::sqrt(mx * mx + mz * mz);
            if (mvLen > 0.1f)
            {
                float step = std::min(mvLen * dt, spd * dt);
                nf.pos.x += (mx / mvLen) * step; nf.pos.z += (mz / mvLen) * step;
                nf.yaw = std::atan2(dx, dz);
                nf.animTime += step / GetDinoStrideLength(nf.speciesIdx, 2);
            }
            nf.attackTimer -= dt;
            if (nf.attackTimer <= 0.0f && dToP < 6.4f)
            {
                nf.attackTimer = kDiffCd[diff];
                float npcDmg = kDiffDmg[diff];
                if (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()))
                {
                    auto& rd = p.dinos[p.ridingDinoIdx];
                    rd.hp = std::max(0.0f, rd.hp - npcDmg);
                    rd.hitFlashTimer = 0.25f;
                    if (rd.hp <= 0.0f)
                    {
                        p.ridingDinoIdx = -1;
                        p.pos.x += 2.2f;
                        p.toastText = species[rd.speciesIdx].name + " FELL! Finish the Arena fight on foot!";
                        p.toastTimer = 3.5f;
                    }
                }
                else
                {
                    p.hp -= npcDmg;
                    p.damageFlashTimer = 0.5f;
                    SpawnBloodBurst(p.pos, 7);
                    if (p.hp <= 0.0f)
                        TriggerPlayerDown(p, "KNOCKED OUT IN ARENA! RESPAWNING...", false, audio);
                }
                audio.Play(SfxId::BattleHit, 0.65f, 0.85f);
            }
        }
    }

    // Camera forward for look-at prompts
    float camDist = p.isAiming ? 3.2f : 6.2f;
    XMFLOAT3 target = { p.pos.x, p.pos.y + 1.8f, p.pos.z };
    XMFLOAT3 camPos = {
        target.x - std::sin(p.camYaw) * std::cos(p.camPitch) * camDist,
        target.y + std::sin(p.camPitch) * camDist + 0.9f,
        target.z - std::cos(p.camYaw) * std::cos(p.camPitch) * camDist
    };
    XMFLOAT3 camFwd = { target.x - camPos.x, target.y - camPos.y, target.z - camPos.z };
    float fl = std::sqrt(camFwd.x * camFwd.x + camFwd.y * camFwd.y + camFwd.z * camFwd.z);
    if (fl > 0.001f) { camFwd.x /= fl; camFwd.y /= fl; camFwd.z /= fl; }
    UpdateLookAtPrompt(p, camPos, camFwd);

    // Career Mission proximity trigger -> starts mission-only per-player letterbox cutscene + first-time How-To tip!
    if (!careerActive && careerChapter >= 0 && careerChapter < static_cast<int>(careerChapters.size()))
    {
        const auto& ch = careerChapters[careerChapter];
        if (physics::Dist2D(p.pos, ch.markerPos) < 16.0f || (careerChapter == 0 && p.cutsceneChapter < 0))
        {
            careerActive = true;
            StartMissionCutscene(p, careerChapter, false, audio);
            uint32_t tipBit = 1u << (careerChapter & 31);
            if ((p.seenTipsMask & tipBit) == 0u)
            {
                p.seenTipsMask |= tipBit;
                p.howToTipText = GetCareerHowToTip(ch.targetType);
                p.howToTipTimer = 9.0f;
            }
        }
    }
    // Arriving at WD Distributing (807 SE 83rd St) completes Ch 2 supply run!
    if (careerChapter == 1 && physics::Dist2D(p.pos, wdShopPos) < 24.0f)
        AdvanceCareer(p, "visit_wd", 1, audio);
    // Scouting Devon Tower while mounted completes Ch 5 Stage 1!
    if (careerChapter == 4 && p.ridingDinoIdx >= 0 && physics::Dist2D(p.pos, devonTowerPos) < 42.0f)
        AdvanceCareer(p, "ride_dino", 1, audio);
    // Ensure scripted pursuits, Syndicate raiders, and Devon Apex T-Rex spawn cleanly whenever their stage is active!
    if (const CareerStageDef* activeSt = GetActiveCareerStage())
    {
        if (activeSt->targetType == "escape_police" || activeSt->targetType == "defeat_enemy" ||
            (careerChapter == 4 && activeSt->targetType == "arena_win"))
        {
            EnsureCareerStageSetup(p, audio);
        }
    }

    // Auto-collect street coins & glowing rooftop/alley Cash Stashes!
    for (auto& cp : cashPickups)
    {
        if (cp.collected) continue;
        float d2d = physics::Dist2D(p.pos, cp.pos);
        float dy = std::fabs(p.pos.y - cp.pos.y);
        if (d2d < 2.8f && dy < 3.2f)
        {
            cp.collected = true;
            p.coins += cp.value;
            p.toastText = (cp.isStash ? "FOUND CASH STASH! +" : "Picked up +") + std::to_string(cp.value) + " Coins!";
            p.toastTimer = 2.8f;
            audio.Play(SfxId::CoinReward, 0.8f, 1.2f);
        }
    }

    // GTA / CoD Action Bindings: Y = Mount/Dismount, X = Interact, RT = Attack/Tool/Roar
    if (in.btnY) HandleMountToggle(p, audio);
    if ((in.btnX && !consumedXForAbility) || (in.btnA && p.promptKind == PromptKind::GreetCelebrity)) HandleContextAction(p, audio);
    if (in.btnRTClick)
    {
        // Re-cast from the post-movement position the camera will render this frame (no state advance).
        ComputePlayerAimRay(p, in.holdLT, colliders, false);
        HandleToolOrAttack(p, audio);
    }
}


// ============================================================================
// v2.4: Multi-Item / Multi-Dino Split-Screen Trading System
// ============================================================================
void GameplayState::StartTrade(int pA, int pB, AudioEngine& audio)
{
    if (pA < 0 || pA >= MAX_LOCAL_PLAYERS || pB < 0 || pB >= MAX_LOCAL_PLAYERS || pA == pB) return;
    if (players[pA].arenaActive || players[pB].arenaActive || race.active) return;
    trade = TradeSession{}; trade.active = true; trade.pA = pA; trade.pB = pB;
    trade.offers[0].dinoMask.assign(players[pA].dinos.size(), false);
    trade.offers[1].dinoMask.assign(players[pB].dinos.size(), false);
    players[pA].menu = MenuMode::Trade; players[pA].menuCursor = 0;
    players[pB].menu = MenuMode::Trade; players[pB].menuCursor = 0;
    audio.Play(SfxId::UiClick, 0.7f, 1.15f);
    players[pA].toastText = "TRADING WITH P" + std::to_string(pB + 1) + "!"; players[pA].toastTimer = 3.0f;
    players[pB].toastText = "P" + std::to_string(pA + 1) + " OPENED TRADE!"; players[pB].toastTimer = 3.0f;
}

void GameplayState::CancelTrade(AudioEngine& audio)
{
    if (!trade.active) return;
    if (players[trade.pA].menu == MenuMode::Trade) { players[trade.pA].menu = MenuMode::None; players[trade.pA].menuCursor = 0; }
    if (players[trade.pB].menu == MenuMode::Trade) { players[trade.pB].menu = MenuMode::None; players[trade.pB].menuCursor = 0; }
    players[trade.pA].toastText = "TRADE CANCELLED"; players[trade.pA].toastTimer = 2.2f;
    players[trade.pB].toastText = "TRADE CANCELLED"; players[trade.pB].toastTimer = 2.2f;
    trade.active = false;
    audio.Play(SfxId::UiClick, 0.55f, 0.85f);
}

void GameplayState::ExecuteTrade(AudioEngine& audio)
{
    if (!trade.active) return;
    PlayerState& a = players[trade.pA]; PlayerState& b = players[trade.pB];
    TradeOffer& oa = trade.offers[0]; TradeOffer& ob = trade.offers[1];
    oa.coins = std::clamp(oa.coins, 0, a.coins); oa.medkits = std::clamp(oa.medkits, 0, a.medkits);
    oa.treats = std::clamp(oa.treats, 0, a.treats); oa.wood = std::clamp(oa.wood, 0, a.wood); oa.minerals = std::clamp(oa.minerals, 0, a.minerals);
    ob.coins = std::clamp(ob.coins, 0, b.coins); ob.medkits = std::clamp(ob.medkits, 0, b.medkits);
    ob.treats = std::clamp(ob.treats, 0, b.treats); ob.wood = std::clamp(ob.wood, 0, b.wood); ob.minerals = std::clamp(ob.minerals, 0, b.minerals);

    auto splitDinos = [](PlayerState& owner, const std::vector<bool>& mask, std::vector<OwnedDino>& kept, std::vector<OwnedDino>& sent) {
        int newRide = -1;
        for (size_t i = 0; i < owner.dinos.size(); ++i)
        {
            if (i < mask.size() && mask[i]) { if (owner.ridingDinoIdx == static_cast<int>(i)) { owner.ridingDinoIdx = -1; owner.isFlying = false; owner.pos.y = 0.0f; } sent.push_back(owner.dinos[i]); }
            else { if (owner.ridingDinoIdx == static_cast<int>(i)) newRide = static_cast<int>(kept.size()); kept.push_back(owner.dinos[i]); }
        }
        owner.ridingDinoIdx = newRide;
    };
    std::vector<OwnedDino> keptA, sentA, keptB, sentB;
    splitDinos(a, oa.dinoMask, keptA, sentA); splitDinos(b, ob.dinoMask, keptB, sentB);
    for (auto& d : sentB) { d.following = true; d.command = 0; d.pos = { a.pos.x + 2.5f, 0.0f, a.pos.z + 2.5f }; keptA.push_back(d); }
    for (auto& d : sentA) { d.following = true; d.command = 0; d.pos = { b.pos.x + 2.5f, 0.0f, b.pos.z + 2.5f }; keptB.push_back(d); }
    a.dinos = std::move(keptA); b.dinos = std::move(keptB);
    a.activeDinoIdx = a.dinos.empty() ? 0 : std::clamp(a.activeDinoIdx, 0, static_cast<int>(a.dinos.size()) - 1);
    b.activeDinoIdx = b.dinos.empty() ? 0 : std::clamp(b.activeDinoIdx, 0, static_cast<int>(b.dinos.size()) - 1);

    a.coins = a.coins - oa.coins + ob.coins; b.coins = b.coins - ob.coins + oa.coins;
    a.medkits = a.medkits - oa.medkits + ob.medkits; b.medkits = b.medkits - ob.medkits + oa.medkits;
    a.treats = a.treats - oa.treats + ob.treats; b.treats = b.treats - ob.treats + oa.treats;
    a.wood = a.wood - oa.wood + ob.wood; b.wood = b.wood - ob.wood + oa.wood;
    a.minerals = a.minerals - oa.minerals + ob.minerals; b.minerals = b.minerals - ob.minerals + oa.minerals;

    a.menu = MenuMode::None; a.menuCursor = 0; b.menu = MenuMode::None; b.menuCursor = 0;
    trade.active = false;
    audio.Play(SfxId::EggHatch, 0.85f, 1.3f);
    a.toastText = "TRADE COMPLETE WITH P" + std::to_string(b.playerIndex + 1) + "!"; a.toastTimer = 3.5f;
    b.toastText = "TRADE COMPLETE WITH P" + std::to_string(a.playerIndex + 1) + "!"; b.toastTimer = 3.5f;
}

// ============================================================================
// v2.4: OKC Street Dinosaur Racing
// ============================================================================
void GameplayState::StartDinoRace(int mode, int initiatorIdx, int activePlayers, AudioEngine& audio)
{
    race = DinoRaceState{}; race.active = true; race.mode = std::clamp(mode, 0, 2); race.countdown = 3.2f;
    race.checkpoints = {
        // v4.3.0 fix: checkpoints on 1:1 road intersections (physics::kOkcRoadCoords)
        { 0.0f,0.0f,269.1f }, { 0.0f,0.0f,0.0f }, { 0.0f,0.0f,-270.3f },
        { 269.1f,0.0f,-270.3f }, { 404.3f,0.0f,-270.3f }, { 404.3f,0.0f,0.0f },
        { 404.3f,0.0f,269.1f }, { 269.1f,0.0f,269.1f }, { 269.1f,0.0f,404.3f }, { 0.0f,0.0f,269.1f }
    };
    int lane = 0;
    for (int pi = 0; pi < activePlayers; ++pi)
    {
        if (!((pi == initiatorIdx) || (mode != 0 && physics::Dist2D(players[pi].pos, raceStartPos) < 95.0f) || (mode == 1))) continue;
        PlayerState& pl = players[pi];
        race.playerInRace[pi] = true; race.playerCheckpoint[pi] = 1;
        if (pl.drivingVehicleIdx >= 0 && pl.drivingVehicleIdx < static_cast<int>(vehicles.size())) { vehicles[pl.drivingVehicleIdx].driverPlayerIdx = -1; vehicles[pl.drivingVehicleIdx].parked = true; }
        pl.drivingVehicleIdx = -1;
        pl.pos = { raceStartPos.x - 4.5f + lane * 3.2f, 0.0f, raceStartPos.z + 4.0f }; pl.yaw = 3.14159265f;
        if (!pl.dinos.empty()) { int di = std::clamp(pl.activeDinoIdx, 0, static_cast<int>(pl.dinos.size()) - 1); if (!pl.dinos[di].knockedOut && !pl.dinos[di].isEgg) { pl.ridingDinoIdx = di; pl.dinos[di].pos = pl.pos; pl.dinos[di].yaw = pl.yaw; } }
        pl.toastText = "OKC DINO STREET RACE! GET READY..."; pl.toastTimer = 3.0f; ++lane;
    }
    if (mode == 0 || mode == 2)
    {
        int nAi = (mode == 0) ? 3 : 2;
        for (int i = 0; i < nAi; ++i)
        {
            AiRacer ar; ar.speciesIdx = (i + 1) % std::max(1, static_cast<int>(species.size()));
            ar.pos = { raceStartPos.x - 4.5f + (lane + i) * 3.2f, 0.0f, raceStartPos.z + 4.0f };
            ar.yaw = 3.14159265f; ar.speed = 14.5f + static_cast<float>(i) * 1.4f; ar.checkpoint = 1;
            race.aiRacers.push_back(ar);
        }
    }
    audio.Play(SfxId::DinoRoar, 0.85f, 1.15f);
}

int GameplayState::GetPlayerRaceRank(int pi) const
{
    if (!race.active || !race.playerInRace[pi]) return 1;
    if (race.playerFinished[pi]) return race.playerPlace[pi];
    int myCp = race.playerCheckpoint[pi];
    XMFLOAT3 tgt = race.checkpoints[std::clamp(myCp, 0, static_cast<int>(race.checkpoints.size()) - 1)];
    float myDist = physics::Dist2D(players[pi].pos, tgt);
    int ahead = 0;
    for (int oi = 0; oi < MAX_LOCAL_PLAYERS; ++oi)
        if (oi != pi && race.playerInRace[oi] && (race.playerFinished[oi] || race.playerCheckpoint[oi] > myCp || (race.playerCheckpoint[oi] == myCp && physics::Dist2D(players[oi].pos, tgt) < myDist))) ++ahead;
    for (const auto& ar : race.aiRacers)
        if (ar.finished || ar.checkpoint > myCp || (ar.checkpoint == myCp && physics::Dist2D(ar.pos, tgt) < myDist)) ++ahead;
    return ahead + 1;
}

void GameplayState::UpdateDinoRace(float dt, int activePlayers, const std::vector<AABB>& colliders, AudioEngine& audio)
{
    if (race.finishBannerTimer > 0.0f) race.finishBannerTimer = std::max(0.0f, race.finishBannerTimer - dt);
    if (!race.active) return;
    if (race.countdown > 0.0f)
    {
        float prev = race.countdown; race.countdown = std::max(0.0f, race.countdown - dt);
        if (static_cast<int>(std::ceil(prev)) != static_cast<int>(std::ceil(race.countdown))) audio.Play(SfxId::UiClick, 0.75f, race.countdown <= 0.01f ? 1.5f : 1.0f);
        return;
    }
    race.elapsed += dt;
    int totalCps = static_cast<int>(race.checkpoints.size());
    int finishedCount = 0;
    for (int pi = 0; pi < activePlayers; ++pi) if (race.playerInRace[pi] && race.playerFinished[pi]) ++finishedCount;
    for (const auto& ar : race.aiRacers) if (ar.finished) ++finishedCount;

    for (auto& ar : race.aiRacers)
    {
        if (ar.finished) continue;
        XMFLOAT3 tgt = race.checkpoints[std::clamp(ar.checkpoint, 0, totalCps - 1)];
        float dx = tgt.x - ar.pos.x, dz = tgt.z - ar.pos.z, dist = std::sqrt(dx * dx + dz * dz);
        if (dist < 14.0f) { ar.checkpoint++; if (ar.checkpoint >= totalCps) { ar.finished = true; ar.finishTime = race.elapsed; ++finishedCount; } }
        else
        {
            ar.yaw = std::atan2(dx, dz);
            XMFLOAT3 nxt = { ar.pos.x + (dx / dist) * ar.speed * dt, 0.0f, ar.pos.z + (dz / dist) * ar.speed * dt };
            physics::ResolveSweptCircleVsAABBs(ar.pos, nxt, 1.4f, colliders); ar.pos = nxt;
            ar.animTime += (ar.speed / GetDinoStrideLength(ar.speciesIdx, 2)) * dt;
        }
    }
    bool allDone = true;
    static const int kCoins[4] = { 250, 120, 60, 25 }, kXp[4] = { 120, 70, 40, 20 };
    for (int pi = 0; pi < activePlayers; ++pi)
    {
        if (!race.playerInRace[pi] || race.playerFinished[pi]) continue;
        allDone = false;
        XMFLOAT3 tgt = race.checkpoints[std::clamp(race.playerCheckpoint[pi], 0, totalCps - 1)];
        if (physics::Dist2D(players[pi].pos, tgt) < 16.0f)
        {
            race.playerCheckpoint[pi]++; audio.Play(SfxId::EggHatch, 0.65f, 1.3f);
            if (race.playerCheckpoint[pi] >= totalCps)
            {
                race.playerFinished[pi] = true; race.playerFinishTime[pi] = race.elapsed;
                ++finishedCount; race.playerPlace[pi] = finishedCount;
                int idx = std::clamp(finishedCount - 1, 0, 3);
                players[pi].coins += kCoins[idx];
                if (!players[pi].dinos.empty()) AwardDinoXp(players[pi], players[pi].dinos[std::clamp(players[pi].activeDinoIdx, 0, static_cast<int>(players[pi].dinos.size()) - 1)], kXp[idx], audio);
                const char* ps = (finishedCount == 1 ? "1ST" : (finishedCount == 2 ? "2ND" : (finishedCount == 3 ? "3RD" : "4TH")));
                race.finishBanner = "P" + std::to_string(pi + 1) + " FINISHED " + ps + "! +" + std::to_string(kCoins[idx]) + "C  +" + std::to_string(kXp[idx]) + " XP";
                race.finishBannerTimer = 5.5f; players[pi].toastText = race.finishBanner; players[pi].toastTimer = 5.5f;
            }
        }
    }
    if (allDone) race.active = false;
}

// ============================================================================
// v2.4: Auto Alley Motors Dealership & 5 Real Buyable OKC Houses
// ============================================================================
void GameplayState::SpawnAutoAlleyDealershipCars()
{
    struct LotCar { float x, z, yaw; VehicleKind kind; int price; XMFLOAT4 col; float maxSpd, acc, mass, turn, hw, hl, hp; };
    static const LotCar kLots[11] = {
        {  78.0f, -442.0f, 0.35f, VehicleKind::SportsCoupe, 2600, { 0.92f, 0.14f, 0.16f, 1.0f }, 48.0f, 34.0f, 1.05f, 2.95f, 0.96f, 2.22f, 115.0f },
        {  86.0f, -442.0f, 0.35f, VehicleKind::StreetCoupe, 1950, { 0.10f, 0.42f, 0.92f, 1.0f }, 42.0f, 29.5f, 1.08f, 2.80f, 0.96f, 2.22f, 115.0f },
        {  94.0f, -442.0f, 0.35f, VehicleKind::Sedan,        950, { 0.88f, 0.86f, 0.82f, 1.0f }, 30.0f, 21.0f, 1.20f, 2.40f, 0.98f, 2.24f, 125.0f },
        { 102.0f, -442.0f, 0.35f, VehicleKind::SUV,         1500, { 0.16f, 0.20f, 0.25f, 1.0f }, 28.0f, 18.5f, 2.15f, 2.10f, 1.04f, 2.38f, 175.0f },
        {  78.0f,  442.0f, 2.79f, VehicleKind::MuscleCar,   1750, { 0.96f, 0.52f, 0.08f, 1.0f }, 40.0f, 29.0f, 1.35f, 2.60f, 1.02f, 2.30f, 135.0f },
        {  86.0f,  442.0f, 2.79f, VehicleKind::PickupTruck, 1850, { 0.14f, 0.32f, 0.72f, 1.0f }, 27.0f, 18.0f, 2.75f, 2.00f, 1.05f, 2.48f, 220.0f },
        {  94.0f,  442.0f, 2.79f, VehicleKind::PickupTruck, 1350, { 0.78f, 0.14f, 0.14f, 1.0f }, 25.0f, 16.5f, 2.40f, 1.98f, 1.05f, 2.48f, 190.0f },
        { 102.0f,  442.0f, 2.79f, VehicleKind::OffRoad4x4,  1450, { 0.22f, 0.38f, 0.26f, 1.0f }, 29.0f, 20.5f, 2.05f, 2.20f, 1.06f, 2.42f, 180.0f },
        { -98.0f,  442.0f, 2.79f, VehicleKind::Sedan,        650, { 0.72f, 0.76f, 0.80f, 1.0f }, 26.0f, 18.0f, 1.15f, 2.30f, 0.98f, 2.24f, 110.0f },
        { -90.0f,  442.0f, 2.79f, VehicleKind::StationWagon, 950, { 0.42f, 0.16f, 0.18f, 1.0f }, 27.5f, 19.0f, 1.35f, 2.30f, 0.98f, 2.36f, 135.0f },
        { -82.0f,  442.0f, 2.79f, VehicleKind::DeliveryVan,  900, { 0.92f, 0.93f, 0.95f, 1.0f }, 23.5f, 15.0f, 2.30f, 1.88f, 1.06f, 2.52f, 190.0f },
    };
    for (int i = 0; i < 11; ++i)
    {
        WorldVehicle v; v.kind = kLots[i].kind;
        v.pos = { kLots[i].x, physics::GetTerrainHeight(kLots[i].x, kLots[i].z), kLots[i].z }; v.yaw = kLots[i].yaw;
        v.maxSpeed = kLots[i].maxSpd; v.accelRate = kLots[i].acc; v.mass = kLots[i].mass; v.turnRate = kLots[i].turn;
        v.halfW = kLots[i].hw; v.halfL = kLots[i].hl; v.tint = kLots[i].col;
        v.hp = kLots[i].hp; v.maxHp = kLots[i].hp; v.forSale = true; v.salePrice = kLots[i].price;
        vehicles.push_back(v);
    }
}

void GameplayState::InitBuyableHouses()
{
    houses.clear();
    auto mkH = [](const char* nm, float x, float z, float yaw, int pr, XMFLOAT4 c1, XMFLOAT4 c2) -> BuyableHouse {
        return { nm, { x, physics::GetTerrainHeight(x, z), z }, yaw, pr, -1, c1, c2 };
    };
    houses.push_back(mkH("CAPITOL HILL BUNGALOW",   -460.0f,  410.0f, 3.14f, 12000, { 0.88f, 0.84f, 0.74f, 1 }, { 0.34f, 0.24f, 0.18f, 1 }));
    houses.push_back(mkH("SOUTH OKC RANCH HOME",     380.0f,  460.0f, 3.14f, 18000, { 0.82f, 0.56f, 0.44f, 1 }, { 0.28f, 0.22f, 0.20f, 1 }));
    houses.push_back(mkH("DEEP DEUCE TOWNHOME",      320.0f, -480.0f, 0.0f,  25000, { 0.74f, 0.42f, 0.30f, 1 }, { 0.24f, 0.26f, 0.30f, 1 }));
    houses.push_back(mkH("BRICKTOWN CANAL LOFT",     540.0f,  120.0f, 1.57f, 34000, { 0.68f, 0.32f, 0.24f, 1 }, { 0.22f, 0.22f, 0.26f, 1 }));
    houses.push_back(mkH("HERITAGE HILLS ESTATE",   -490.0f, -520.0f, 0.0f,  45000, { 0.94f, 0.92f, 0.86f, 1 }, { 0.18f, 0.22f, 0.28f, 1 }));
}

// ============================================================================
// v2.4: Bareback Bucking / Rodeo Taming Mini-Game!
// ============================================================================
bool GameplayState::UpdateBarebackTaming(PlayerState& p, const PlayerInputState& in, float dt, float totalTime, const std::vector<AABB>& colliders, AudioEngine& audio)
{
    if (p.tamingWildIdx < 0 || p.tamingWildIdx >= static_cast<int>(wildDinos.size())) { p.tamingWildIdx = -1; return false; }
    WildDino& wd = wildDinos[p.tamingWildIdx];
    if (wd.tamed || wd.respawnTimer > 0.0f) { p.tamingWildIdx = -1; return false; }
    const auto& sp = species[std::clamp(wd.speciesIdx, 0, static_cast<int>(species.size()) - 1)];
    bool apex = (sp.baseHp >= 210.0f || sp.canFly);
    float duration = apex ? 13.5f : 8.5f;
    float buckPower = apex ? 1.55f : 1.15f;

    // v2.5: Smooth, weighty 3-phase rodeo bucking (1.0-1.6s phases, ease-in/out, zero twitchy jitter!)
    p.tameBuckTimer -= dt;
    if (p.tameBuckTimer <= 0.0f)
    {
        p.tameBuckTimer = apex ? (1.05f + std::fmod(totalTime * 0.73f, 0.45f)) : (1.20f + std::fmod(totalTime * 0.57f, 0.40f));
        p.tameBuckDir = -p.tameBuckDir; // smooth alternating sweeping swings
        if (std::fabs(p.tameBuckDir) < 0.5f) p.tameBuckDir = 1.0f;
    }

    int rodeoPhase = static_cast<int>(std::fmod(totalTime * 0.68f, 3.0f)); // 0=rear/kick arc, 1=sweeping spin-turn, 2=gallop lunge
    float targetYawRate = (rodeoPhase == 1) ? (p.tameBuckDir * (apex ? 1.55f : 1.18f)) : (p.tameBuckDir * 0.55f);
    wd.yaw += targetYawRate * dt;

    float chargeSpd = (rodeoPhase == 2) ? std::clamp(sp.baseSpeed * 0.85f, 7.5f, 13.5f)
                    : (rodeoPhase == 0) ? std::clamp(sp.baseSpeed * 0.38f, 3.2f, 6.0f)
                                        : std::clamp(sp.baseSpeed * 0.58f, 5.2f, 9.5f);
    XMFLOAT3 nxt = { wd.pos.x + std::sin(wd.yaw) * chargeSpd * dt, 0.0f, wd.pos.z + std::cos(wd.yaw) * chargeSpd * dt };
    physics::ResolveSweptCircleVsAABBs(wd.pos, nxt, std::clamp(sp.targetHeight * 0.35f, 0.9f, 2.2f), colliders);
    // Smooth rhythmic hop arc (~1.1 Hz) during rear-up/kick phase!
    float hopArc = (rodeoPhase == 0) ? (std::max(0.0f, std::sin(totalTime * 6.9f)) * 0.55f) : (std::max(0.0f, std::sin(totalTime * 5.2f)) * 0.18f);
    wd.pos = { nxt.x, hopArc, nxt.z };
    wd.moveSpeed = chargeSpd;
    wd.animTime += (chargeSpd / GetDinoStrideLength(wd.speciesIdx, 2)) * dt;

    // Smooth damped pitch (~±14 deg = 0.24 rad at ~1.1 Hz) & banking roll (~±16 deg = 0.28 rad)
    float targetPitch = (rodeoPhase == 0) ? (0.24f * std::sin(totalTime * 6.9f)) : (0.10f * std::sin(totalTime * 4.5f));
    float targetRoll  = std::clamp(p.tameBalance * 0.28f - targetYawRate * 0.12f, -0.30f, 0.30f);
    wd.buckPitch += (targetPitch - wd.buckPitch) * std::min(1.0f, 6.5f * dt);
    wd.buckRoll  += (targetRoll  - wd.buckRoll)  * std::min(1.0f, 6.5f * dt);

    // Smoothly attach rider bareback with damped counter-lean!
    p.pos = { wd.pos.x, wd.pos.y + sp.saddleOffsetY, wd.pos.z };
    p.yaw += WrapAngle(wd.yaw - p.yaw) * std::min(1.0f, 9.0f * dt);
    p.turnLean += (std::clamp(in.moveX * 0.32f, -0.32f, 0.32f) - p.turnLean) * std::min(1.0f, 8.0f * dt);
    p.isMoving = false;

    // Balance physics: buck force pushes balance; player counter-leans with Left Stick X; LT/A steadies grip for stamina!
    bool gripping = (in.holdLT || in.btnA) && p.stamina > 4.0f;
    if (gripping) p.stamina = std::max(0.0f, p.stamina - 16.0f * dt);
    float gripDamp = gripping ? 0.62f : 1.0f;
    p.tameBalance += (p.tameBuckDir * buckPower * gripDamp + in.moveX * 2.15f) * dt;

    if (std::fabs(p.tameBalance) < 0.65f)
        p.tameProgress += (dt / duration);
    else
        p.tameProgress = std::max(0.0f, p.tameProgress - 0.14f * dt);

    // Bucked off!
    if (std::fabs(p.tameBalance) >= 1.0f || in.btnB)
    {
        p.tamingWildIdx = -1; wd.buckPitch = 0.0f; wd.buckRoll = 0.0f;
        p.pos = { wd.pos.x - std::sin(wd.yaw) * 4.5f, 0.0f, wd.pos.z - std::cos(wd.yaw) * 4.5f };
        p.hp = std::max(5.0f, p.hp - (in.btnB ? 0.0f : 12.0f));
        if (!in.btnB) p.damageFlashTimer = 0.45f;
        p.toastText = in.btnB ? "Jumped off wild " + sp.name : "BUCKED OFF by " + sp.name + "! Keep leaning opposite the arrow!";
        p.toastTimer = 3.2f;
        audio.Play(SfxId::DinoRoar, 0.8f, sp.roarPitch * 0.9f);
        return true;
    }

    // Tamed!
    if (p.tameProgress >= 1.0f)
    {
        wd.tamed = true; wd.buckPitch = 0.0f; wd.buckRoll = 0.0f; wd.respawnTimer = 45.0f;
        OwnedDino od;
        od.speciesIdx = wd.speciesIdx; od.stage = 2; od.xp = 320;
        od.maxHp = GetDinoEffectiveMaxHp(od); od.hp = od.maxHp; od.maxStamina = 100.0f; od.stamina = 100.0f;
        od.pos = wd.pos; od.yaw = wd.yaw; od.following = true;
        p.dinos.push_back(od);
        p.activeDinoIdx = static_cast<int>(p.dinos.size()) - 1;
        p.ridingDinoIdx = p.activeDinoIdx;
        p.tamingWildIdx = -1;
        p.toastText = "TAMED " + sp.name + " BAREBACK! You broke the beast!";
        p.toastTimer = 4.5f;
        AdvanceQuest(p, "tame_dino", 1, audio);
        AdvanceCareer(p, "tame_dino", 1, audio);
        if (wd.isDevonApexBoss) AdvanceCareer(p, "arena_win", 1, audio);
        audio.Play(SfxId::EggHatch, 0.9f, 1.25f);
    }
    return true;
}

// ============================================================================
// v2.4: Living Wild-Dino Ecosystem AI + Clumsy Building Crashes!
// ============================================================================
void GameplayState::UpdateWildDinoEcosystem(float dt, float totalTime, int activePlayers, const std::vector<AABB>& colliders, AudioEngine& audio)
{
    for (size_t i = 0; i < wildDinos.size(); ++i)
    {
        auto& wd = wildDinos[i];
        if (wd.tamed || wd.respawnTimer > 0.0f) continue;
        if (wd.ropedTimer > 0.0f) wd.ropedTimer = std::max(0.0f, wd.ropedTimer - dt);
        if (wd.staggerTimer > 0.0f)
        {
            wd.staggerTimer = std::max(0.0f, wd.staggerTimer - dt);
            wd.moveSpeed = 0.0f;
            wd.buckRoll = 0.18f * std::sin(totalTime * 14.0f) * std::min(1.0f, wd.staggerTimer);
            continue;
        }
        wd.buckRoll *= std::max(0.0f, 1.0f - 5.0f * dt);

        // Skip if a player is currently bareback-taming this dino
        bool beingTamed = false;
        for (int pi = 0; pi < activePlayers; ++pi) if (players[pi].tamingWildIdx == static_cast<int>(i)) { beingTamed = true; break; }
        if (beingTamed) continue;

        bool isCarn = IsSpeciesCarnivore(wd.speciesIdx);
        wd.huntCooldown -= dt;
        if (isCarn && wd.targetWildIdx < 0 && wd.huntCooldown <= 0.0f)
        {
            wd.huntCooldown = 26.0f + static_cast<float>((i * 13) % 19);
            int bestTgt = -1; float bestD = 45.0f;
            for (size_t j = 0; j < wildDinos.size(); ++j)
            {
                if (i == j || wildDinos[j].tamed || wildDinos[j].respawnTimer > 0.0f) continue;
                float d = physics::Dist2D(wd.pos, wildDinos[j].pos);
                float maxR = IsSpeciesCarnivore(wildDinos[j].speciesIdx) ? 28.0f : 45.0f;
                if (d < std::min(bestD, maxR)) { bestD = d; bestTgt = static_cast<int>(j); }
            }
            if (bestTgt >= 0) wd.targetWildIdx = bestTgt;
        }

        if (wd.targetWildIdx >= 0 && wd.targetWildIdx < static_cast<int>(wildDinos.size()))
        {
            auto& tgt = wildDinos[wd.targetWildIdx];
            if (tgt.tamed || tgt.respawnTimer > 0.0f || physics::Dist2D(wd.pos, tgt.pos) > 65.0f)
            {
                wd.targetWildIdx = -1;
            }
            else
            {
                float dx = tgt.pos.x - wd.pos.x, dz = tgt.pos.z - wd.pos.z;
                float dist = std::sqrt(dx * dx + dz * dz);
                float desiredYaw = std::atan2(dx, dz);
                // Clumsy turning inertia for large dinos so they occasionally slam into buildings!
                float maxTurn = IsSpeciesHeavy(wd.speciesIdx) ? 1.35f : 2.6f;
                float diff = std::atan2(std::sin(desiredYaw - wd.yaw), std::cos(desiredYaw - wd.yaw));
                wd.yaw += std::clamp(diff, -maxTurn * dt, maxTurn * dt);

                float spd = (wd.ropedTimer > 0.0f) ? 3.0f : 9.2f;
                XMFLOAT3 rawNext = { wd.pos.x + std::sin(wd.yaw) * spd * dt, 0.0f, wd.pos.z + std::cos(wd.yaw) * spd * dt };
                float rad = IsSpeciesHeavy(wd.speciesIdx) ? 1.8f : 1.0f;
                XMFLOAT3 resPos = rawNext; physics::ResolveSweptCircleVsAABBs(wd.pos, resPos, rad, colliders);
                // Clumsy building wall crash! Stops solidly outside wall + localized damage + 1.2s dizzy stagger!
                if (IsSpeciesHeavy(wd.speciesIdx) && physics::Dist2D(rawNext, resPos) > 0.14f)
                {
                    XMFLOAT3 nrm = { (resPos.x - rawNext.x), 0.0f, (resPos.z - rawNext.z) };
                    float nl = std::sqrt(nrm.x * nrm.x + nrm.z * nrm.z);
                    if (nl > 1e-4f) { nrm.x /= nl; nrm.z /= nl; }
                    TriggerBuildingImpact(resPos, nrm, 0.75f, nullptr, audio, 2.2f);
                    wd.hp = std::max(10.0f, wd.hp - 12.0f);
                    wd.staggerTimer = 1.2f;
                    wd.yaw += 2.1f;
                    for (int pi = 0; pi < activePlayers; ++pi)
                        if (physics::Dist2D(players[pi].pos, resPos) < 42.0f) { audio.Play(SfxId::DinoRoar, 0.65f, 0.72f); break; }
                }
                wd.pos = resPos;
                wd.moveSpeed = spd;
                wd.animTime += (spd / GetDinoStrideLength(wd.speciesIdx, 2)) * dt;

                // Prey reaction: lightweight herbivores bolt away, heavy herbivores counter-attack!
                if (!IsSpeciesCarnivore(tgt.speciesIdx) && dist < 18.0f)
                {
                    if (IsSpeciesHeavy(tgt.speciesIdx)) tgt.targetWildIdx = static_cast<int>(i);
                    else { tgt.yaw = std::atan2(tgt.pos.x - wd.pos.x, tgt.pos.z - wd.pos.z); }
                }
                // Lunge bite when close!
                if (dist < 4.5f)
                {
                    tgt.hp -= 16.0f * dt;
                    if (tgt.hp <= 0.0f) { tgt.respawnTimer = 35.0f; tgt.targetWildIdx = -1; wd.targetWildIdx = -1; }
                }
            }
        }
    }
}

// ============================================================================
// v2.4: Dynamic Oklahoma Weather State Machine (Clear -> PartlyCloudy -> Overcast -> Rain -> Thunderstorm)
// ============================================================================
void GameplayState::UpdateOklahomaWeather(float dt, float totalTime, AudioEngine& audio)
{
    weather.timer -= dt;
    if (weather.timer <= 0.0f)
    {
        // Shift Oklahoma weather every 6..12 real minutes (several shifts per 1-hour in-game day!)
        int h = static_cast<int>(std::fmod(totalTime * 17.3f, 100.0f));
        if (h < 38) weather.kind = WeatherKind::Clear;
        else if (h < 62) weather.kind = WeatherKind::PartlyCloudy;
        else if (h < 78) weather.kind = WeatherKind::Overcast;
        else if (h < 90) weather.kind = WeatherKind::Rain;
        else weather.kind = WeatherKind::Thunderstorm;
        weather.timer = 360.0f + static_cast<float>(h % 360);
    }

    float tgtRain = (weather.kind == WeatherKind::Thunderstorm) ? 1.0f : (weather.kind == WeatherKind::Rain ? 0.65f : 0.0f);
    float tgtOver = (weather.kind == WeatherKind::Thunderstorm) ? 0.92f : (weather.kind == WeatherKind::Rain ? 0.72f : (weather.kind == WeatherKind::Overcast ? 0.55f : (weather.kind == WeatherKind::PartlyCloudy ? 0.22f : 0.0f)));
    float blendRate = 0.08f * dt;
    weather.rainIntensity += (tgtRain - weather.rainIntensity) * std::min(1.0f, blendRate * 2.5f);
    weather.overcast      += (tgtOver - weather.overcast) * std::min(1.0f, blendRate * 2.0f);
    // Roads get glossy wet quickly in rain and dry slowly in Oklahoma sunshine!
    float wetRate = (weather.rainIntensity > 0.1f) ? 0.05f : 0.015f;
    float tgtWet  = (weather.rainIntensity > 0.1f) ? std::min(1.0f, weather.rainIntensity * 1.15f) : 0.0f;
    weather.wetness += (tgtWet - weather.wetness) * std::min(1.0f, wetRate * dt);

    // Periodic Oklahoma thunderstorm lightning flashes & rolling thunder!
    weather.lightningFlash = std::max(0.0f, weather.lightningFlash - 3.6f * dt);
    if (weather.kind == WeatherKind::Thunderstorm && weather.rainIntensity > 0.5f)
    {
        weather.thunderTimer -= dt;
        if (weather.thunderTimer <= 0.0f)
        {
            weather.lightningFlash = 1.0f;
            weather.thunderTimer = 11.0f + std::fmod(totalTime * 5.7f, 14.0f);
            audio.Play(SfxId::DinoRoar, 0.55f, 0.32f); // Deep rolling thunder boom!
        }
    }
}

// ============================================================================
// v3.4.0: 8m Spatial Hash Building Grid, Crash Panic Flee, & Road-Graph A* GPS
// ============================================================================
void GameplayState::RebuildBuildingGrid(const std::vector<AABB>& colliders)
{
    cachedColliders = colliders;
    bldGrid.Clear();
    for (size_t i = 0; i < colliders.size(); ++i)
    {
        if (colliders[i].maxPt.y < 0.8f) continue;
        bldGrid.InsertAABB(static_cast<int>(i), colliders[i]);
    }
    bldGridBuilt = true;
}

void GameplayState::TriggerCrashPanic(const XMFLOAT3& pos, float radius)
{
    static thread_local std::vector<int> nearPeds;
    pedGrid.QueryRadius(pos.x, pos.z, radius, nearPeds);
    for (int idx : nearPeds)
    {
        if (idx < 0 || idx >= static_cast<int>(pedestrians.size())) continue;
        auto& ped = pedestrians[static_cast<size_t>(idx)];
        if (ped.state == PedState::KnockedOut || ped.state == PedState::KnockedDown) continue;
        ped.state = PedState::Flee;
        ped.stateTimer = 7.5f;
        float dx = ped.pos.x - pos.x, dz = ped.pos.z - pos.z;
        if (dx * dx + dz * dz > 0.01f) ped.yaw = std::atan2(dx, dz);
    }
}

void GameplayState::UpdatePlayerGpsRoute(PlayerState& p, float dt)
{
    p.gpsUpdateTimer -= dt;
    if (p.gpsUpdateTimer > 0.0f && !p.gpsPath.empty()) return;
    p.gpsUpdateTimer = 0.35f;

    static const int N = 15;
    // v4.3.0 fix: GPS road graph follows the 1:1 road grid (physics::kOkcRoadCoords)
    static constexpr const float (&kRoadCoords)[N] = physics::kOkcRoadCoords;
    static const char* kNSStreets[N] = {
        "N May Ave", "N Penn Ave", "N Western Ave", "N Classen Blvd", "N Walker Ave",
        "N Hudson Ave", "N Harvey Ave", "N Robinson Ave", "N Broadway Ave", "N Oklahoma Ave",
        "N Walnut Ave", "N Lincoln Blvd", "N Stiles Ave", "N Lottie Ave", "N MLK Ave"
    };
    static const char* kEWStreets[N] = {
        "NW 36th St", "NW 23rd St", "NW 16th St", "NW 10th St", "NW 6th St",
        "NW 4th St", "Main St", "Sheridan Ave", "Reno Ave", "SW 4th St",
        "I-40 Service Rd", "Oklahoma River Blvd", "SW 15th St", "SW 29th St", "SE 83rd St"
    };

    auto nearestIdx = [&](float v) -> int {
        int best = 0;
        float bestD = std::fabs(v - kRoadCoords[0]);
        for (int i = 1; i < N; ++i)
        {
            float d = std::fabs(v - kRoadCoords[i]);
            if (d < bestD) { bestD = d; best = i; }
        }
        return best;
    };

    int sx = nearestIdx(p.pos.x), sz = nearestIdx(p.pos.z);
    float dNS = std::fabs(p.pos.x - kRoadCoords[sx]);
    float dEW = std::fabs(p.pos.z - kRoadCoords[sz]);
    p.currentStreetName = (dNS <= dEW) ? kNSStreets[sx] : kEWStreets[sz];

    bool hasGoal = p.hasCustomWaypoint;
    XMFLOAT3 goalPos = p.customWaypoint;
    if (!hasGoal && careerChapter >= 0 && careerChapter < static_cast<int>(careerChapters.size()))
    {
        hasGoal = true;
        const CareerStageDef* actSt = GetActiveCareerStage();
        goalPos = actSt ? actSt->markerPos : careerChapters[careerChapter].markerPos;
    }
    if (!hasGoal)
    {
        p.gpsPath.clear();
        p.gpsTurnText.clear();
        return;
    }

    int gx = nearestIdx(goalPos.x), gz = nearestIdx(goalPos.z);
    int startNode = sz * N + sx;
    int goalNode  = gz * N + gx;

    constexpr int kNodes = N * N;
    std::array<float, kNodes> gScore;
    std::array<int, kNodes> cameFrom;
    std::array<uint8_t, kNodes> closed;
    gScore.fill(1e9f);
    cameFrom.fill(-1);
    closed.fill(0);

    using PQItem = std::pair<float, int>;
    std::priority_queue<PQItem, std::vector<PQItem>, std::greater<PQItem>> pq;
    auto heuristic = [&](int id) -> float {
        int ix = id % N, iz = id / N;
        return std::fabs(kRoadCoords[ix] - kRoadCoords[gx]) + std::fabs(kRoadCoords[iz] - kRoadCoords[gz]);
    };

    gScore[startNode] = 0.0f;
    pq.push({ heuristic(startNode), startNode });

    static const int kDx[4] = { 1, -1, 0, 0 };
    static const int kDz[4] = { 0, 0, 1, -1 };
    while (!pq.empty())
    {
        int cur = pq.top().second;
        pq.pop();
        if (closed[cur]) continue;
        closed[cur] = 1;
        if (cur == goalNode) break;
        int cx = cur % N, cz = cur / N;
        for (int dir = 0; dir < 4; ++dir)
        {
            int nx = cx + kDx[dir], nz = cz + kDz[dir];
            if (nx < 0 || nx >= N || nz < 0 || nz >= N) continue;
            int nb = nz * N + nx;
            if (closed[nb]) continue;
            float ng = gScore[cur] + std::fabs(kRoadCoords[nx] - kRoadCoords[cx]) + std::fabs(kRoadCoords[nz] - kRoadCoords[cz]);
            if (ng < gScore[nb])
            {
                gScore[nb] = ng;
                cameFrom[nb] = cur;
                pq.push({ ng + heuristic(nb), nb });
            }
        }
    }

    p.gpsPath.clear();
    p.gpsPath.push_back({ p.pos.x, p.pos.z });
    std::vector<int> rev;
    for (int cur = goalNode; cur != -1; cur = cameFrom[cur])
    {
        rev.push_back(cur);
        if (cur == startNode) break;
    }
    for (auto it = rev.rbegin(); it != rev.rend(); ++it)
        p.gpsPath.push_back({ kRoadCoords[*it % N], kRoadCoords[*it / N] });
    p.gpsPath.push_back({ goalPos.x, goalPos.z });

    if (p.gpsPath.size() >= 3)
    {
        XMFLOAT2 a = p.gpsPath[0], b = p.gpsPath[1], c = p.gpsPath[2];
        float seg1x = b.x - a.x, seg1z = b.y - a.y;
        float distM = std::sqrt(seg1x * seg1x + seg1z * seg1z);
        if (distM < 12.0f && p.gpsPath.size() >= 4)
        {
            a = p.gpsPath[1]; b = p.gpsPath[2]; c = p.gpsPath[3];
            seg1x = b.x - a.x; seg1z = b.y - a.y;
            distM = std::sqrt(seg1x * seg1x + seg1z * seg1z);
        }
        int distFt = std::max(30, (static_cast<int>(distM * 3.28084f) / 10) * 10);
        float seg2x = c.x - b.x, seg2z = c.y - b.y;
        float cross = seg1x * seg2z - seg1z * seg2x;
        float dot   = seg1x * seg2x + seg1z * seg2z;
        if (std::fabs(cross) < std::fabs(dot) * 0.25f)
            p.gpsTurnText = "Keep Straight " + std::to_string(distFt) + " ft";
        else if (cross < 0.0f)
            p.gpsTurnText = "Turn Right " + std::to_string(distFt) + " ft";
        else
            p.gpsTurnText = "Turn Left " + std::to_string(distFt) + " ft";
    }
    else
    {
        float dGoal = physics::Dist2D(p.pos, goalPos);
        int distFt = std::max(10, (static_cast<int>(dGoal * 3.28084f) / 10) * 10);
        p.gpsTurnText = (dGoal < 18.0f) ? "Arrived!" : ("Head Straight " + std::to_string(distFt) + " ft");
    }
}

// =========================================================================
// v4.0.0: Dinosaur Active Field Abilities, Traffic Signal Cycle & Destructible Hydrants
// =========================================================================
DinoFieldAbility GameplayState::GetDinoFieldAbility(int speciesIdx) const
{
    if (speciesIdx < 0 || speciesIdx >= static_cast<int>(species.size())) return DinoFieldAbility::None;
    const auto& sp = species[speciesIdx];
    if (sp.canFly) return DinoFieldAbility::AirLiftSwoop;
    if (sp.id == "trex" || sp.id == "spinosaurus" || sp.id == "allosaurus" || sp.id == "carnotaurus")
        return DinoFieldAbility::ApexRoar;
    if (sp.id == "triceratops" || sp.id == "ankylosaurus" || sp.id == "stegosaurus" || sp.id == "pachycephalosaurus" || sp.id == "brachiosaurus" || sp.id == "diplodocus")
        return DinoFieldAbility::BatteringCharge;
    return DinoFieldAbility::PackScent;
}

const char* GameplayState::GetFieldAbilityName(DinoFieldAbility ab)
{
    switch (ab)
    {
    case DinoFieldAbility::ApexRoar:        return "APEX ROAR";
    case DinoFieldAbility::BatteringCharge: return "BATTERING CHARGE";
    case DinoFieldAbility::AirLiftSwoop:    return "AIR-LIFT / DIVE SWOOP";
    case DinoFieldAbility::PackScent:       return "PACK SCENT";
    default:                                return "NONE";
    }
}

void GameplayState::TriggerDinoFieldAbility(PlayerState& p, int activePlayers, const std::vector<AABB>& colliders, AudioEngine& audio)
{
    if (p.dinos.empty() || p.fieldAbilityCooldown > 0.0f) return;
    int di = (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()))
        ? p.ridingDinoIdx
        : std::clamp(p.activeDinoIdx, 0, static_cast<int>(p.dinos.size()) - 1);
    OwnedDino& d = p.dinos[di];
    if (d.isEgg || d.knockedOut) return;

    DinoFieldAbility ab = GetDinoFieldAbility(d.speciesIdx);
    if (ab == DinoFieldAbility::None) return;

    p.activeFieldAbility = ab;
    p.fieldAbilityActiveTimer = 2.2f;
    float evoCdMul = (d.stage >= 3) ? 0.78f : ((d.stage == 2) ? 0.88f : 1.0f);
    p.fieldAbilityMaxCooldown = 8.0f * evoCdMul;
    p.fieldAbilityCooldown = p.fieldAbilityMaxCooldown;
    XMFLOAT3 origin = (p.ridingDinoIdx == di) ? p.pos : d.pos;
    float evoPower = (d.stage >= 3) ? 1.45f : ((d.stage == 2) ? 1.22f : 1.0f);

    if (ab == DinoFieldAbility::ApexRoar)
    {
        // Radial shockwave scattering police, barricades & peds + quadratic camera trauma!
        const float roarR = 22.0f * evoPower;
        p.cameraTrauma = std::min(1.0f, p.cameraTrauma + 0.82f);
        p.cameraShakeTimer = std::max(p.cameraShakeTimer, 0.55f);
        audio.Play(SfxId::DinoRoar, 1.0f, species[d.speciesIdx].roarPitch * 0.88f);
        SpawnDustBurst(origin, { 0, 1, 0 }, 18);
        for (auto& ped : pedestrians)
        {
            if (ped.state == PedState::KnockedOut) continue;
            float dist = physics::Dist2D(ped.pos, origin);
            if (dist < roarR && dist > 0.1f)
            {
                float nx = (ped.pos.x - origin.x) / dist;
                float nz = (ped.pos.z - origin.z) / dist;
                float imp = (1.0f - dist / roarR) * 14.0f * evoPower;
                ped.velX += nx * imp;
                ped.velZ += nz * imp;
                ped.velY = 3.2f;
                ped.state = PedState::KnockedDown;
                ped.knockdownTimer = 3.0f;
                physics::InitKnockdownRagdoll(ped.ragdoll, ped.velX, ped.velZ, ped.velY);
            }
        }
        for (auto& v : vehicles)
        {
            float dist = physics::Dist2D(v.pos, origin);
            if (dist < roarR && dist > 0.1f && v.driverPlayerIdx < 0)
            {
                float nx = (v.pos.x - origin.x) / dist;
                float nz = (v.pos.z - origin.z) / dist;
                float shove = (1.0f - dist / roarR) * 11.0f * evoPower;
                v.velX += nx * shove;
                v.velZ += nz * shove;
            }
        }
        for (auto& pu : policeUnits)
        {
            if (pu.hp <= 0.0f) continue;
            float dist = physics::Dist2D(pu.pos, origin);
            if (dist < roarR)
            {
                pu.hp -= 45.0f * evoPower;
                if (pu.hp <= 0.0f) AdvanceCareer(p, "defeat_enemy", 1, audio);
            }
        }
        for (auto& wd : wildDinos)
        {
            if (wd.tamed || wd.respawnTimer > 0.0f) continue;
            if (physics::Dist2D(wd.pos, origin) < roarR)
            {
                wd.hp -= 65.0f * evoPower;
                wd.hitFlashTimer = 0.30f;
                if (wd.hp <= 0.0f)
                {
                    wd.respawnTimer = 45.0f;
                    wd.aggro = false;
                    if (wd.isDevonApexBoss) AdvanceCareer(p, "arena_win", 1, audio);
                }
            }
        }
        p.toastText = "APEX ROAR! SHOCKWAVE UNLEASHED";
        p.toastTimer = 2.6f;
    }
    else if (ab == DinoFieldAbility::BatteringCharge)
    {
        // High-impulse forward ram smashing destructible hydrants, bushes & roadblocks!
        float dirX = std::sin(p.yaw), dirZ = std::cos(p.yaw);
        p.velX += dirX * 22.0f * evoPower;
        p.velZ += dirZ * 22.0f * evoPower;
        p.cameraTrauma = std::min(1.0f, p.cameraTrauma + 0.58f);
        audio.Play(SfxId::DinoRoar, 0.9f, species[d.speciesIdx].roarPitch);
        SpawnImpactSparks(origin, { dirX, 0.4f, dirZ }, 14, { 1.0f, 0.78f, 0.35f, 1.0f });
        for (auto& h : destructibleHydrants)
        {
            if (!h.broken && physics::Dist2D(h.pos, origin) < 12.0f)
            {
                h.broken = true;
                h.geyserTimer = 18.0f;
                h.respawnTimer = 60.0f;
                h.knockedPos = h.pos;
                h.knockedVel = { dirX * 11.0f, 5.5f, dirZ * 11.0f };
                h.knockedYaw = p.yaw;
            }
        }
        for (auto& pu : policeUnits)
        {
            if (pu.hp <= 0.0f) continue;
            if (physics::Dist2D(pu.pos, origin) < 12.0f)
            {
                pu.hp -= 75.0f * evoPower;
                if (pu.hp <= 0.0f) AdvanceCareer(p, "defeat_enemy", 1, audio);
            }
        }
        p.toastText = "BATTERING CHARGE! BARRICADE SMASH";
        p.toastTimer = 2.6f;
    }
    else if (ab == DinoFieldAbility::AirLiftSwoop)
    {
        // Co-op teammate aerial rescue OR high-speed aerodynamic dive swoop!
        bool rescued = false;
        for (int oi = 0; oi < activePlayers; ++oi)
        {
            if (oi == p.playerIndex) continue;
            if (physics::Dist2D(players[oi].pos, origin) < 20.0f)
            {
                players[oi].pos = { origin.x + 2.2f, origin.y + 0.5f, origin.z };
                players[oi].velY = 6.0f;
                players[oi].toastText = "AIR-LIFT RESCUED BY P" + std::to_string(p.playerIndex + 1) + "!";
                players[oi].toastTimer = 2.8f;
                rescued = true;
                break;
            }
        }
        if (rescued)
        {
            p.toastText = "AIR-LIFT RESCUE COMPLETE!";
        }
        else
        {
            float dirX = std::sin(p.yaw), dirZ = std::cos(p.yaw);
            p.velX += dirX * 26.0f;
            p.velZ += dirZ * 26.0f;
            p.velY = std::min(p.velY, -4.0f);
            p.cameraTrauma = std::min(1.0f, p.cameraTrauma + 0.45f);
            p.toastText = "AERIAL DIVE SWOOP!";
        }
        p.toastTimer = 2.6f;
        audio.Play(SfxId::DinoWingFlap, 0.95f, 1.05f);
    }
    else if (ab == DinoFieldAbility::PackScent)
    {
        p.packScentTimer = 15.0f;
        p.toastText = "PACK SCENT ACTIVE: EGGS & STASHES HIGHLIGHTED (15S)";
        p.toastTimer = 3.2f;
        audio.Play(SfxId::DinoRoar, 0.72f, 1.35f);
    }

    AwardDinoXp(p, d, 35, audio);
    AdvanceCareer(p, "field_ability", 1, audio);
    (void)colliders;
}

GameplayState::SignalPhase GameplayState::GetTrafficSignalPhase(float simTime, float cycleOffset)
{
    float t = std::fmod(std::max(0.0f, simTime + cycleOffset), 18.0f);
    if (t < 7.0f)  return SignalPhase::NSGreen;
    if (t < 9.0f)  return SignalPhase::NSYellow;
    if (t < 16.0f) return SignalPhase::EWGreen;
    return SignalPhase::EWYellow;
}

void GameplayState::InitDestructibleHydrants()
{
    destructibleHydrants.clear();
    waterGeysers.clear();
    // Verified sidewalk curb corners along OKC intersections (clear of road lanes & buildings)
    static const XMFLOAT2 kHydrantSpots[16] = {
        {  14.0f,   14.0f }, { -14.0f,  -14.0f }, {  104.0f,   14.0f }, { -76.0f,   14.0f },
        {  14.0f,  -76.0f }, { -76.0f,  -76.0f }, {  104.0f,  -76.0f }, { 194.0f,  -76.0f },
        { -346.0f, -166.0f }, { -436.0f, -346.0f }, {  14.0f, -526.0f }, { 104.0f,  554.0f },
        { -346.0f,  194.0f }, { 284.0f,  -76.0f }, { -166.0f, -256.0f }, { -76.0f, -346.0f }
    };
    for (const auto& pt : kHydrantSpots)
    {
        DestructibleHydrant dh;
        dh.pos = { pt.x, physics::GetTerrainHeight(pt.x, pt.y), pt.y };
        dh.knockedPos = dh.pos;
        destructibleHydrants.push_back(dh);
    }
}

void GameplayState::UpdateDestructibleHydrants(float dt, int activePlayers, AudioEngine& audio)
{
    static uint32_t hRng = 0x51A7F31Bu;
    auto rf = [&]() { hRng = hRng * 1664525u + 1013904223u; return static_cast<float>((hRng >> 8) & 0xFFFFu) / 65535.0f; };

    for (auto& h : destructibleHydrants)
    {
        if (h.broken)
        {
            if (h.geyserTimer > 0.0f)
            {
                h.geyserTimer = std::max(0.0f, h.geyserTimer - dt);
                // Emit pressurized water geyser column particles
                for (int k = 0; k < 2 && waterGeysers.size() < 180; ++k)
                {
                    WaterGeyserParticle wp;
                    wp.pos = { h.pos.x + (rf() - 0.5f) * 0.22f, h.pos.y + 0.35f, h.pos.z + (rf() - 0.5f) * 0.22f };
                    wp.vel = { (rf() - 0.5f) * 2.4f, 9.5f + rf() * 4.5f, (rf() - 0.5f) * 2.4f };
                    wp.maxLife = 0.72f + rf() * 0.35f;
                    wp.life = wp.maxLife;
                    wp.size = 0.22f + rf() * 0.26f;
                    waterGeysers.push_back(wp);
                }
            }
            // Physics tumble for snapped cast-iron hydrant cap
            float gY = physics::GetTerrainHeight(h.knockedPos.x, h.knockedPos.z);
            h.knockedPos.x += h.knockedVel.x * dt;
            h.knockedPos.z += h.knockedVel.z * dt;
            h.knockedVel.y -= 16.0f * dt;
            h.knockedPos.y += h.knockedVel.y * dt;
            if (h.knockedPos.y <= gY) { h.knockedPos.y = gY; h.knockedVel.y = 0.0f; h.knockedVel.x *= 0.85f; h.knockedVel.z *= 0.85f; }
            h.respawnTimer -= dt;
            if (h.respawnTimer <= 0.0f) { h.broken = false; h.geyserTimer = 0.0f; h.knockedPos = h.pos; }
            continue;
        }

        // Check vehicle or heavy dinosaur impact
        bool hit = false;
        XMFLOAT3 hitVel = { 0, 5.5f, 0 };
        for (const auto& v : vehicles)
        {
            float spd = std::sqrt(v.velX * v.velX + v.velZ * v.velZ);
            if (spd < 4.0f && std::fabs(v.speed) < 4.0f) continue;
            if (physics::Dist2D(v.pos, h.pos) < std::max(v.halfW, 1.0f) + 0.75f)
            {
                hit = true;
                hitVel = { v.velX * 0.65f, 5.8f, v.velZ * 0.65f };
                if (v.driverPlayerIdx >= 0 && v.driverPlayerIdx < MAX_LOCAL_PLAYERS)
                    players[v.driverPlayerIdx].cameraTrauma = std::min(1.0f, players[v.driverPlayerIdx].cameraTrauma + 0.35f);
                break;
            }
        }
        if (!hit)
        {
            for (int pi = 0; pi < activePlayers && !hit; ++pi)
            {
                if (players[pi].ridingDinoIdx >= 0 && players[pi].moveSpeed > 5.0f && physics::Dist2D(players[pi].pos, h.pos) < 1.85f)
                {
                    hit = true;
                    hitVel = { players[pi].velX * 0.7f, 6.2f, players[pi].velZ * 0.7f };
                    players[pi].cameraTrauma = std::min(1.0f, players[pi].cameraTrauma + 0.32f);
                }
            }
        }
        if (hit)
        {
            h.broken = true;
            h.geyserTimer = 18.0f;
            h.respawnTimer = 60.0f;
            h.knockedPos = h.pos;
            h.knockedVel = hitVel;
            h.knockedYaw = std::atan2(hitVel.x, hitVel.z);
            audio.Play(SfxId::CarCrash, 0.72f, 1.25f);
            SpawnImpactSparks(h.pos, { 0, 1, 0 }, 8, { 0.75f, 0.92f, 1.0f, 1.0f });
        }
    }

    // Step water geyser particles
    for (size_t i = 0; i < waterGeysers.size(); )
    {
        auto& wp = waterGeysers[i];
        wp.life -= dt;
        if (wp.life <= 0.0f)
        {
            waterGeysers[i] = waterGeysers.back();
            waterGeysers.pop_back();
            continue;
        }
        wp.vel.y -= 13.5f * dt;
        wp.pos.x += wp.vel.x * dt;
        wp.pos.y += wp.vel.y * dt;
        wp.pos.z += wp.vel.z * dt;
        wp.size += 0.45f * dt;
        ++i;
    }
}

// ===========================================================================
// v4.2.0 Pokemon-Style Dinosaur Arena Battle
// Separate mode alongside the existing Classic Arena Battle. Entered through the
// either/or Arena Mode Select shown when walking into the Paycom Center arena.
// ===========================================================================

static const char* kPkArmorNames[4] = { "NONE", "KEVLAR SADDLE HARNESS", "TACTICAL STEEL PLATING", "HEAVY CARBON-TITANIUM EXO-ARMOR" };
static const int   kPkArmorCost[4] = { 0, 250, 700, 1500 };
static const float kPkArmorDef[4]  = { 0.00f, 0.12f, 0.26f, 0.42f };
static const float kPkArmorHp[4]   = { 0.00f, 0.08f, 0.16f, 0.26f };
static const char* kPkWeaponNames[4] = { "SADDLE RAIL-CANNON", "DUAL TURRET BLASTERS", "SHOCK LANCE", "PLASMA MORTAR" };
static const int   kPkWeaponCost[4] = { 0, 450, 800, 1300 };
static const float kPkWeaponPow[4]  = { 46.0f, 40.0f, 58.0f, 74.0f };
static const int   kPkWeaponPp[4]   = { 6, 8, 5, 3 };
static const int   kPkAbilityCost[4] = { 0, 300, 650, 1100 };
static const char* kPkRivalNames[4] = { "BRICKTOWN ROOKIE DRE", "STOCKYARDS HANDLER MAE", "DEVON TOWER TACTICIAN COLE", "OKC APEX CHAMPION RUTH" };
static const int   kPkRivalLevel[4] = { 4, 10, 18, 28 };
static const int   kPkRivalArmor[4] = { 0, 1, 2, 3 };
static const int   kPkRivalTeamSize[4] = { 2, 2, 3, 3 };

// ============================================================================
// v4.4.0 Official Pokemon battle mechanics for dinosaur battles
// ============================================================================
namespace {
enum PkElem { PK_NORMAL=0, PK_FIRE, PK_WATER, PK_ELECTRIC, PK_GRASS, PK_ICE, PK_FIGHTING, PK_POISON, PK_GROUND, PK_FLYING, PK_PSYCHIC, PK_BUG, PK_ROCK, PK_GHOST, PK_DRAGON, PK_DARK, PK_STEEL, PK_FAIRY };
// Official Gen 6+ type chart, rows = attacking type, columns = defending type. Values are tenths.
static const unsigned char kPkChart[18][18] = {
    /*NORMAL*/   {10,10,10,10,10,10,10,10,10,10,10,10, 5, 0,10,10, 5,10},
    /*FIRE*/     {10, 5, 5,10,20,20,10,10,10,10,10,20, 5,10, 5,10,20,10},
    /*WATER*/    {10,20, 5,10, 5,10,10,10,20,10,10,10,20,10, 5,10,10,10},
    /*ELECTRIC*/ {10,10,20, 5, 5,10,10,10, 0,20,10,10,10,10, 5,10,10,10},
    /*GRASS*/    {10, 5,20,10, 5,10,10, 5,20, 5,10, 5,20,10, 5,10, 5,10},
    /*ICE*/      {10, 5, 5,10,20, 5,10,10,20,20,10,10,10,10,20,10, 5,10},
    /*FIGHTING*/ {20,10,10,10,10,20,10, 5,10, 5, 5, 5,20, 0,10,20,20, 5},
    /*POISON*/   {10,10,10,10,20,10,10, 5, 5,10,10,10, 5, 5,10,10, 0,20},
    /*GROUND*/   {10,20,10,20, 5,10,10,20,10, 0,10, 5,20,10,10,10,20,10},
    /*FLYING*/   {10,10,10, 5,20,10,20,10,10,10,10,20, 5,10,10,10, 5,10},
    /*PSYCHIC*/  {10,10,10,10,10,10,20,20,10,10, 5,10,10,10,10, 0, 5,10},
    /*BUG*/      {10, 5,10,10,20,10, 5, 5,10, 5,20,10,10, 5,10,20, 5, 5},
    /*ROCK*/     {10,20,10,10,10,20, 5,10, 5,20,10,20,10,10,10,10, 5,10},
    /*GHOST*/    { 0,10,10,10,10,10,10,10,10,10,20,10,10,20,10, 5,10,10},
    /*DRAGON*/   {10,10,10,10,10,10,10,10,10,10,10,10,10,10,20,10, 5, 0},
    /*DARK*/     {10,10,10,10,10,10, 5,10,10,10,20,10,10,20,10, 5,10, 5},
    /*STEEL*/    {10, 5, 5, 5,10,20,10,10,10,10,10,10,20,10,10,10, 5,20},
    /*FAIRY*/    {10, 5,10,10,10,10,20, 5,10,10,10,10,10,10,20,20, 5,10},
};
static const int kPkSpeciesTypes[15][2] = {
    {PK_GRASS, PK_GROUND},   // brachiosaurus
    {PK_DRAGON, PK_DARK},    // trex
    {PK_ROCK, PK_GROUND},    // triceratops
    {PK_DARK, PK_NORMAL},    // velociraptor
    {PK_ROCK, PK_GRASS},     // stegosaurus
    {PK_FLYING, PK_ROCK},    // pteranodon
    {PK_WATER, PK_DRAGON},   // spinosaurus
    {PK_ROCK, PK_STEEL},     // ankylosaurus
    {PK_GRASS, PK_NORMAL},   // parasaurolophus
    {PK_POISON, PK_DARK},    // dilophosaurus
    {PK_DRAGON, PK_FIRE},    // carnotaurus
    {PK_ROCK, PK_FIGHTING},  // pachycephalosaurus
    {PK_DRAGON, PK_FIGHTING},// allosaurus
    {PK_GRASS, PK_DRAGON},   // diplodocus
    {PK_FLYING, PK_DRAGON},  // quetzalcoatlus
};
static unsigned int PkRand(PokemonBattleState& b)
{
    b.rngState = b.rngState * 1664525u + 1013904223u;
    return b.rngState >> 8;
}
}

int GameplayState::PkOfficialType1(int speciesIdx) { return kPkSpeciesTypes[std::clamp(speciesIdx, 0, 14)][0]; }
int GameplayState::PkOfficialType2(int speciesIdx) { return kPkSpeciesTypes[std::clamp(speciesIdx, 0, 14)][1]; }

const char* GameplayState::PkOfficialTypeName(int type)
{
    static const char* kN[18] = { "NORMAL","FIRE","WATER","ELECTRIC","GRASS","ICE","FIGHTING","POISON","GROUND","FLYING","PSYCHIC","BUG","ROCK","GHOST","DRAGON","DARK","STEEL","FAIRY" };
    return kN[std::clamp(type, 0, 17)];
}

float GameplayState::PkOfficialEffectiveness(int moveType, int defType)
{
    if (moveType < 0 || moveType > 17 || defType < 0 || defType > 17) return 1.0f;
    return static_cast<float>(kPkChart[moveType][defType]) / 10.0f;
}

float GameplayState::PkDualEffectiveness(int moveType, int defSpecies)
{
    float e = PkOfficialEffectiveness(moveType, PkOfficialType1(defSpecies));
    int t2 = PkOfficialType2(defSpecies);
    if (t2 >= 0 && t2 != PkOfficialType1(defSpecies)) e *= PkOfficialEffectiveness(moveType, t2);
    return e;
}

int GameplayState::PkMoveType(int speciesIdx, int cmd, int abilitySlot) const
{
    if (cmd == 0) return PkOfficialType1(speciesIdx);
    if (cmd == 2) return PK_STEEL;
    if (cmd == 1)
    {
        const char* n = PkAbilityName(speciesIdx, abilitySlot);
        std::string s = n ? n : "";
        if (s.find("FIRE") != std::string::npos) return PK_FIRE;
        if (s.find("THUNDER") != std::string::npos) return PK_ELECTRIC;
        if (s.find("VENOM") != std::string::npos) return PK_POISON;
        if (s.find("SEISMIC") != std::string::npos) return PK_GROUND;
        if (s.find("AERIAL") != std::string::npos) return PK_FLYING;
        if (s.find("TAIL") != std::string::npos) return PK_NORMAL;
        return PK_DRAGON; // PRIMAL CHARGE
    }
    return PK_NORMAL;
}

float GameplayState::PkStageMult(int stage)
{
    stage = std::clamp(stage, -6, 6);
    return stage >= 0 ? (2.0f + stage) / 2.0f : 2.0f / (2.0f - stage);
}

const char* GameplayState::PkStatusName(int status)
{
    static const char* kN[6] = { "", "BRN", "PAR", "PSN", "SLP", "FRZ" };
    return kN[std::clamp(status, 0, 5)];
}

float GameplayState::PkCatchChance(float hp, float maxHp, int catchRate, float ballBonus, int status)
{
    maxHp = std::max(1.0f, maxHp);
    hp = std::clamp(hp, 0.0f, maxHp);
    float statusBonus = 1.0f;
    if (status == 4 || status == 5) statusBonus = 2.5f;
    else if (status == 1 || status == 2 || status == 3) statusBonus = 1.5f;
    float a = (3.0f * maxHp - 2.0f * hp) * static_cast<float>(catchRate) * ballBonus / (3.0f * maxHp) * statusBonus;
    return std::clamp(a / 255.0f, 0.0f, 1.0f);
}

void GameplayState::PkEnsureIvEv(OwnedDino& d) const
{
    auto fixIv = [](int& v) { v = std::clamp(v, 0, 31); };
    fixIv(d.ivHp); fixIv(d.ivAtk); fixIv(d.ivDef); fixIv(d.ivSpA); fixIv(d.ivSpD); fixIv(d.ivSpe);
    auto fixEv = [](int& v) { v = std::clamp(v, 0, 252); };
    fixEv(d.evHp); fixEv(d.evAtk); fixEv(d.evDef); fixEv(d.evSpA); fixEv(d.evSpD); fixEv(d.evSpe);
    int total = d.evHp + d.evAtk + d.evDef + d.evSpA + d.evSpD + d.evSpe;
    if (total > 510)
    {
        int over = total - 510;
        int* evs[6] = { &d.evSpe, &d.evSpD, &d.evSpA, &d.evDef, &d.evAtk, &d.evHp };
        for (int i = 0; i < 6 && over > 0; ++i) { int take = std::min(*evs[i], over); *evs[i] -= take; over -= take; }
    }
}

void GameplayState::PkOnLevelUp(PlayerState& p, OwnedDino& d, int oldLevel, AudioEngine& audio)
{
    if (d.trainerLevel <= oldLevel) return;
    int oldStage = d.stage;
    if (d.trainerLevel >= 32) d.stage = std::max(d.stage, 3);
    else if (d.trainerLevel >= 18) d.stage = std::max(d.stage, 2);
    else if (d.trainerLevel >= 8) d.stage = std::max(d.stage, 1);
    std::string msg = d.trainerLevel > oldLevel ? ("LEVEL UP! LV " + std::to_string(d.trainerLevel)) : "";
    if (d.trainerLevel >= 5 && oldLevel < 5) msg += "  LEARNED NEW MOVE";
    if (d.trainerLevel >= 12 && oldLevel < 12) msg += "  LEARNED NEW MOVE";
    if (d.trainerLevel >= 20 && oldLevel < 20) msg += "  LEARNED NEW MOVE";
    if (d.stage > oldStage && !stages.empty())
        msg += "  EVOLVED INTO " + stages[std::clamp(d.stage, 0, static_cast<int>(stages.size()) - 1)].name + "!";
    p.toastText = msg;
    p.toastTimer = 4.0f;
    if (d.stage > oldStage) audio.Play(SfxId::DinoRoar, 0.9f, 1.0f);
}

static const int   kPkRivalTeams[4][3] = { { 3, 9, 0 }, { 2, 11, 8 }, { 10, 12, 4 }, { 1, 6, 7 } };

const char* GameplayState::PkArmorName(int tier) { return kPkArmorNames[std::clamp(tier, 0, 3)]; }
int GameplayState::PkArmorCost(int tier) { return kPkArmorCost[std::clamp(tier, 0, 3)]; }
const char* GameplayState::PkWeaponName(int slot) { return kPkWeaponNames[std::clamp(slot, 0, 3)]; }
int GameplayState::PkWeaponCost(int slot) { return kPkWeaponCost[std::clamp(slot, 0, 3)]; }
int GameplayState::PkAbilityCost(int slot) { return kPkAbilityCost[std::clamp(slot, 0, 3)]; }
const char* GameplayState::PkRivalName(int idx) { return kPkRivalNames[std::clamp(idx, 0, 3)]; }

// Species index order follows assets/data/dinosaurs.json.
int GameplayState::PkTypeOf(int speciesIdx)
{
    switch (speciesIdx)
    {
    case 1: case 3: case 6: case 9: case 10: case 12: return 0; // PREDATOR
    case 2: case 4: case 7: case 11: return 1;                 // ARMORED
    case 5: case 14: return 2;                                 // FLYER
    case 0: case 13: return 3;                                 // GIANT
    default: return 4;                                         // HERD
    }
}

const char* GameplayState::PkTypeName(int type)
{
    static const char* kT[5] = { "PREDATOR", "ARMORED", "FLYER", "GIANT", "HERD" };
    return kT[std::clamp(type, 0, 4)];
}

float GameplayState::PkTypeEffectiveness(int a, int d)
{
    // PREDATOR > HERD > GIANT > FLYER > ARMORED > PREDATOR
    static const int kBeats[5] = { 4, 0, 1, 2, 3 };
    a = std::clamp(a, 0, 4); d = std::clamp(d, 0, 4);
    if (kBeats[a] == d) return 1.5f;
    if (kBeats[d] == a) return 0.67f;
    return 1.0f;
}

const char* GameplayState::PkAbilityName(int speciesIdx, int slot) const
{
    slot = std::clamp(slot, 0, 3);
    static const char* kPred[4]  = { "PRIMAL CHARGE", "THUNDER ROAR", "TAIL WHIP SHOCKWAVE", "VENOM SPIT" };
    static const char* kArm[4]   = { "SEISMIC STOMP", "PRIMAL CHARGE", "TAIL WHIP SHOCKWAVE", "THUNDER ROAR" };
    static const char* kFlyer[4] = { "AERIAL DIVE", "THUNDER ROAR", "TAIL WHIP SHOCKWAVE", "PRIMAL CHARGE" };
    static const char* kGiant[4] = { "SEISMIC STOMP", "TAIL WHIP SHOCKWAVE", "THUNDER ROAR", "PRIMAL CHARGE" };
    static const char* kHerd[4]  = { "TAIL WHIP SHOCKWAVE", "SEISMIC STOMP", "THUNDER ROAR", "PRIMAL CHARGE" };
    if (speciesIdx == 1 || speciesIdx == 6 || speciesIdx == 10) { static const char* kFire[4] = { "FIRE BREATH", "PRIMAL CHARGE", "THUNDER ROAR", "TAIL WHIP SHOCKWAVE" }; return kFire[slot]; }
    if (speciesIdx == 9) { static const char* kVen[4] = { "VENOM SPIT", "THUNDER ROAR", "PRIMAL CHARGE", "TAIL WHIP SHOCKWAVE" }; return kVen[slot]; }
    switch (PkTypeOf(speciesIdx))
    {
    case 0: return kPred[slot];
    case 1: return kArm[slot];
    case 2: return kFlyer[slot];
    case 3: return kGiant[slot];
    default: return kHerd[slot];
    }
}

void GameplayState::PkComputeStats(const OwnedDino& d, PkBattleDino& out) const
{
    int sp = std::clamp(d.speciesIdx, 0, std::max(0, static_cast<int>(species.size()) - 1));
    float baseHp  = species.empty() ? 180.0f : species[sp].baseHp;
    float baseDmg = species.empty() ? 30.0f : species[sp].baseDamage;
    float baseSpd = species.empty() ? 8.5f : species[sp].baseSpeed;
    int st = std::clamp(d.stage, 0, std::max(0, static_cast<int>(stages.size()) - 1));
    float hpMul  = stages.empty() ? 1.0f : stages[st].hpMul;
    float dmgMul = stages.empty() ? 1.0f : stages[st].dmgMul;
    float lv = static_cast<float>(std::clamp(d.trainerLevel, 1, 50));
    float bond = static_cast<float>(std::clamp(d.bond, 0, 100)) / 100.0f;
    int armor = std::clamp(d.battleArmor, 0, 3);
    out.speciesIdx = sp;
    out.stage = d.stage;
    out.level = static_cast<int>(lv);
    out.bond = d.bond;
    out.armor = armor;
    out.ability = std::clamp(d.abilitySlot, 0, 3);
    out.weapon = std::clamp(d.weaponSlot, 0, 3);
    out.maxHp = (baseHp * hpMul * 0.55f + lv * 7.5f) * (1.0f + kPkArmorHp[armor]) * (1.0f + 0.03f * d.trainHp) * (1.0f + 0.10f * bond) * GetDinoHpMult(d);
    out.hp = out.maxHp;
    out.atk = (baseDmg * dmgMul * 0.60f + lv * 1.9f) * (1.0f + 0.035f * d.trainAtk) * (1.0f + 0.12f * bond) * GetDinoAttackMult(d);
    out.def = (baseHp * 0.10f + lv * 1.5f) * (1.0f + kPkArmorDef[armor]) * (1.0f + 0.035f * d.trainDef);
    out.spd = (baseSpd * 4.0f + lv * 1.2f) * (1.0f + 0.03f * d.trainSpd) * (1.0f + 0.08f * static_cast<float>(std::clamp(d.speedLv, 0, 5)));
    // v4.4.0 IV/EV contribution (official stat formula shape, scaled onto the existing battle stats)
    {
        OwnedDino ivd = d;
        PkEnsureIvEv(ivd);
        auto ivEv = [&](int iv, int ev) { return 1.0f + (static_cast<float>(iv) - 15.0f) * 0.006f + static_cast<float>(ev) / 512.0f * 0.25f; };
        out.maxHp *= ivEv(ivd.ivHp, ivd.evHp);
        out.hp = out.maxHp;
        out.atk *= ivEv(ivd.ivAtk, ivd.evAtk);
        out.def *= ivEv(ivd.ivDef, ivd.evDef);
        out.spd *= ivEv(ivd.ivSpe, ivd.evSpe);
        out.spa = out.atk * 0.92f * ivEv(ivd.ivSpA, ivd.evSpA);
        out.spdDef = out.def * 0.95f * ivEv(ivd.ivSpD, ivd.evSpD);
    }
    out.ppAbility = 10;
    out.ppWeapon = kPkWeaponPp[out.weapon];
    out.ppMove[0] = out.ppMax[0] = 35;
    out.ppMove[1] = out.ppMax[1] = 10;
    out.ppMove[2] = out.ppMax[2] = std::max(1, out.ppWeapon);
    out.ppMove[3] = out.ppMax[3] = 20;
    out.stageAtk = out.stageDef = out.stageSpA = out.stageSpD = out.stageSpe = 0;
    out.status = std::clamp(d.pkStatus, 0, 5);
    out.statusTurns = (out.status == 4) ? 2 : 0;
    out.fainted = false;
    out.guardBuff = 0.0f;
    out.atkBuff = 1.0f;
    out.name = species.empty() ? "DINOSAUR" : species[sp].name;
}

XMFLOAT3 GameplayState::PkPlatformStandPos(int side) const
{
    float sx = (side == 0) ? -1.0f : 1.0f;
    return { ARENA_INST_X + sx * PK_PLATFORM_OFFSET_X, PK_PLATFORM_DECK_Y, ARENA_INST_Z };
}

int GameplayState::PkSideOfPlayer(const PlayerState& p) const
{
    if (!pk.active || !p.pkInBattle) return -1;
    return p.pkSide;
}

void GameplayState::PkEnsureStarterRental(PlayerState& p)
{
    for (const auto& d : p.dinos) if (!d.isEgg) return;
    OwnedDino r;
    r.speciesIdx = 3; // Velociraptor starter rental
    for (size_t i = 0; i < species.size(); ++i) if (species[i].id == "velociraptor") r.speciesIdx = static_cast<int>(i);
    r.stage = 2;
    r.trainerLevel = 5;
    r.isRental = true;
    r.following = false;
    r.pos = p.pos;
    PkBattleDino tmp;
    PkComputeStats(r, tmp);
    r.maxHp = tmp.maxHp; r.hp = r.maxHp;
    p.dinos.push_back(r);
    p.toastText = "STARTER RENTAL VELOCIRAPTOR ADDED! Tame wild dinos around OKC to build your own team.";
    p.toastTimer = 5.0f;
}

void GameplayState::RemoveRentalDinos(PlayerState& p)
{
    p.dinos.erase(std::remove_if(p.dinos.begin(), p.dinos.end(), [](const OwnedDino& d) { return d.isRental; }), p.dinos.end());
    if (p.activeDinoIdx >= static_cast<int>(p.dinos.size())) p.activeDinoIdx = 0;
    if (p.ridingDinoIdx >= static_cast<int>(p.dinos.size())) p.ridingDinoIdx = -1;
    if (p.pkPrepDino >= static_cast<int>(p.dinos.size())) p.pkPrepDino = 0;
}

void GameplayState::OpenArenaModeSelect(PlayerState& p, AudioEngine& audio)
{
    p.menu = MenuMode::ArenaModeSelect;
    p.menuCursor = 0;
    audio.Play(SfxId::UiClick, 0.65f, 1.0f);
}

void GameplayState::OpenTrainerPrep(PlayerState& p, int returnTo, AudioEngine& audio)
{
    PkEnsureStarterRental(p);
    p.menu = MenuMode::TrainerPrep;
    p.menuCursor = 0;
    p.pkPrepReturn = returnTo;
    if (p.pkPrepDino < 0 || p.pkPrepDino >= static_cast<int>(p.dinos.size()) || p.dinos[p.pkPrepDino].isEgg)
    {
        p.pkPrepDino = 0;
        for (size_t i = 0; i < p.dinos.size(); ++i) if (!p.dinos[i].isEgg) { p.pkPrepDino = static_cast<int>(i); break; }
    }
    audio.Play(SfxId::UiClick, 0.6f, 1.05f);
}

static void PkPlaceDinoOnFloor(PkBattleDino& b, int side)
{
    float sx = (side == 0) ? -1.0f : 1.0f;
    b.home = { GameplayState::ARENA_INST_X + sx * GameplayState::PK_DINO_OFFSET_X, 0.0f, GameplayState::ARENA_INST_Z + (side == 0 ? -1.5f : 1.5f) };
    b.pos = b.home;
    b.yaw = (side == 0) ? 1.5707963f : -1.5707963f; // face each other along X
    b.summonFx = 1.0f;
    b.lunge = 0.0f;
}

static void PkPlaceTrainer(PlayerState& p, int side)
{
    XMFLOAT3 stand = { GameplayState::ARENA_INST_X + ((side == 0) ? -GameplayState::PK_PLATFORM_OFFSET_X : GameplayState::PK_PLATFORM_OFFSET_X),
                       GameplayState::PK_PLATFORM_DECK_Y, GameplayState::ARENA_INST_Z };
    p.pos = stand;
    p.yaw = (side == 0) ? 1.5707963f : -1.5707963f;
    p.camYaw = p.yaw;
    p.velX = p.velY = p.velZ = 0.0f;
    p.grounded = true;
    p.isFlying = false;
    p.ridingDinoIdx = -1;
    p.drivingVehicleIdx = -1;
    p.inInstancedArena = true;
    p.inArenaZone = true;
    p.arenaActive = false;
    p.pkInBattle = true;
    p.pkSide = side;
}

void GameplayState::StartPokemonBattle(PlayerState& p, int activePlayers, AudioEngine& audio)
{
    if (pk.active)
    {
        // Battle already running: join as spectator (or take over an AI side between battles).
        if (!p.inInstancedArena) p.preArenaPos = { arenaCenter.x + arenaRadius + 10.0f, 0.0f, arenaCenter.z };
        p.inInstancedArena = true; p.inArenaZone = true; p.pkInBattle = true; p.pkSide = -1;
        p.ridingDinoIdx = -1; p.menu = MenuMode::PokemonBattle; p.menuCursor = 0;
        p.pos = { ARENA_INST_X, 0.0f, ARENA_INST_Z + ARENA_INST_RADIUS - 8.0f };
        p.yaw = 3.14159f; p.camYaw = p.yaw;
        p.toastText = "SPECTATING POKEMON-STYLE DINO BATTLE";
        p.toastTimer = 3.5f;
        return;
    }
    pk = PokemonBattleState{};
    pk.active = true;
    pk.phase = 0;
    pk.timer = 2.6f;

    // Gather local trainers: the starter plus any other local player standing in the arena zone / mode select.
    std::vector<int> trainers;
    trainers.push_back(p.playerIndex);
    for (int oi = 0; oi < std::clamp(activePlayers, 1, MAX_LOCAL_PLAYERS); ++oi)
    {
        if (oi == p.playerIndex) continue;
        PlayerState& o = players[oi];
        if (o.inInstancedArena && o.menu != MenuMode::PokemonBetween && o.menu != MenuMode::TrainerPrep) continue;
        if (o.inArenaZone || o.inInstancedArena || o.menu == MenuMode::ArenaModeSelect || o.menu == MenuMode::ArenaSetup || o.menu == MenuMode::TrainerPrep)
            trainers.push_back(oi);
    }
    pk.pvp = trainers.size() >= 2;

    for (int s = 0; s < 2; ++s)
    {
        pk.sides[s] = PkBattleSide{};
        pk.sides[s].trainerPos = PkPlatformStandPos(s);
        pk.sides[s].trainerYaw = (s == 0) ? 1.5707963f : -1.5707963f;
    }

    for (size_t t = 0; t < trainers.size(); ++t)
    {
        PlayerState& tp = players[trainers[t]];
        if (!tp.inInstancedArena) tp.preArenaPos = { arenaCenter.x + arenaRadius + 10.0f, 0.0f, arenaCenter.z };
        int side = pk.pvp ? static_cast<int>(t % 2) : 0;
        PkEnsureStarterRental(tp);
        PkPlaceTrainer(tp, side);
        tp.menu = MenuMode::PokemonBattle;
        tp.menuCursor = 0;
        if (pk.sides[side].trainerPlayer < 0) pk.sides[side].trainerPlayer = tp.playerIndex;
        pk.sides[side].members.push_back(tp.playerIndex);
        if (pk.sides[side].team.empty())
        {
            for (size_t di = 0; di < tp.dinos.size() && pk.sides[side].team.size() < 6; ++di)
            {
                const OwnedDino& d = tp.dinos[di];
                if (d.isEgg) continue;
                PkBattleDino b;
                PkComputeStats(d, b);
                b.ownerPlayer = tp.playerIndex;
                b.ownedIdx = static_cast<int>(di);
                pk.sides[side].team.push_back(b);
            }
        }
        pk.sides[side].trainerName = "PLAYER " + std::to_string(pk.sides[side].trainerPlayer + 1);
    }

    if (!pk.pvp)
    {
        int rival = std::clamp(p.pkRivalWins, 0, 3);
        pk.rivalIdx = rival;
        PkBattleSide& ai = pk.sides[1];
        ai.trainerPlayer = -1;
        ai.rivalIdx = rival;
        ai.trainerName = PkRivalName(rival);
        int n = kPkRivalTeamSize[rival];
        for (int i = 0; i < n; ++i)
        {
            OwnedDino d;
            d.speciesIdx = std::clamp(kPkRivalTeams[rival][i], 0, std::max(0, static_cast<int>(species.size()) - 1));
            d.stage = 2;
            d.trainerLevel = std::clamp(kPkRivalLevel[rival] + i, 1, 50);
            d.battleArmor = kPkRivalArmor[rival];
            d.abilitySlot = (rival + i) % 4;
            d.weaponSlot = std::clamp(rival, 0, 3);
            d.bond = rival * 12;
            PkBattleDino b;
            PkComputeStats(d, b);
            b.ownerPlayer = -1;
            ai.team.push_back(b);
        }
    }
    for (int s = 0; s < 2; ++s)
    {
        pk.sides[s].active = 0;
        if (!pk.sides[s].team.empty()) PkPlaceDinoOnFloor(pk.sides[s].team[0], s);
    }
    pk.banner = pk.pvp ? "POKEMON-STYLE DINO BATTLE: TRAINER VS TRAINER!" : (std::string("RIVAL ") + PkRivalName(pk.rivalIdx) + " WANTS TO BATTLE!");
    pk.bannerTimer = 2.6f;
    audio.Play(SfxId::DinoRoar, 0.9f, 1.0f);
}

void GameplayState::LeavePokemonBattle(PlayerState& p, AudioEngine& audio)
{
    bool wasIn = p.pkInBattle;
    // Restore benched party dinos BEFORE clearing pkInBattle (ExitInstancedArena also restores unconditionally).
    if (wasIn) RestoreBenchedPokemonDinos(p);
    p.pkInBattle = false;
    p.pkSide = -1;
    p.pkPauseReturn = MenuMode::None;
    RemoveRentalDinos(p);
    if (wasIn || p.inInstancedArena) ExitInstancedArena(p);
    bool anyLeft = false;
    for (auto& o : players) if (o.pkInBattle) anyLeft = true;
    if (!anyLeft) pk.active = false;
    p.toastText = "LEFT POKEMON-STYLE DINO BATTLE - back at Paycom Center!";
    p.toastTimer = 3.0f;
    audio.Play(SfxId::UiClick, 0.6f, 0.9f);
}

void GameplayState::ResumeFromPauseMenu(PlayerState& p)
{
    const MenuMode back = p.pkPauseReturn;
    p.pkPauseReturn = MenuMode::None;
    if (p.pkInBattle && (back == MenuMode::PokemonBattle || back == MenuMode::PokemonSwitch || back == MenuMode::PokemonBetween))
    {
        // Battle state (pk) is untouched by pausing. If the battle ended while paused, land on the post-battle menu.
        if (pk.active && pk.phase == 5) p.menu = MenuMode::PokemonBetween;
        else if (back == MenuMode::PokemonSwitch && !(pk.active && pk.phase == 3)) p.menu = MenuMode::PokemonBattle;
        else p.menu = back;
        p.menuCursor = 0;
        return;
    }
    p.menu = MenuMode::None;
    p.menuCursor = 0;
}

void GameplayState::ForfeitPokemonBattle(PlayerState& p, AudioEngine& audio)
{
    const bool wasFighter = p.pkInBattle && p.pkSide >= 0;
    const bool midBattle = pk.active && pk.phase != 5;
    LeavePokemonBattle(p, audio);
    if (wasFighter && midBattle)
    {
        // A fighting trainer forfeited mid-battle: end the match and send everyone still inside
        // (remaining fighters, teammates and spectators) to the post-battle menu.
        bool anyLeft = false;
        for (auto& o : players) if (o.pkInBattle) anyLeft = true;
        if (anyLeft)
        {
            pk.active = true;
            pk.phase = 5;
            pk.banner = "PLAYER " + std::to_string(p.playerIndex + 1) + " FORFEITED THE BATTLE";
            pk.bannerTimer = 3.0f;
            for (auto& o : players)
            {
                if (!o.pkInBattle) continue;
                if (o.menu == MenuMode::Pause || o.menu == MenuMode::Settings || o.menu == MenuMode::Customize)
                    o.pkPauseReturn = MenuMode::PokemonBetween;
                else { o.menu = MenuMode::PokemonBetween; o.menuCursor = 0; }
            }
        }
    }
    else
    {
        // If no fighting trainer remains inside, release any leftover spectators too.
        bool fighterLeft = false;
        for (const auto& o : players) if (o.pkInBattle && o.pkSide >= 0) fighterLeft = true;
        if (!fighterLeft)
        {
            std::vector<int> specs;
            for (auto& o : players) if (o.pkInBattle) specs.push_back(o.playerIndex);
            for (int i : specs) LeavePokemonBattle(players[i], audio);
            pk.active = false;
        }
    }
    p.toastText = wasFighter && midBattle ? "FORFEITED POKEMON-STYLE DINO BATTLE - back at Paycom Center!" : "LEFT POKEMON-STYLE DINO BATTLE - back at Paycom Center!";
    p.toastTimer = 3.0f;
}

static PkBattleDino* PkActive(PkBattleSide& s)
{
    if (s.team.empty()) return nullptr;
    s.active = std::clamp(s.active, 0, static_cast<int>(s.team.size()) - 1);
    return &s.team[s.active];
}

static bool PkSideHasHealthy(const PkBattleSide& s)
{
    for (const auto& b : s.team) if (!b.fainted && b.hp > 0.0f) return true;
    return false;
}

static void PkSyncOwned(GameplayState& gp)
{
    for (int s = 0; s < 2; ++s)
    {
        PkBattleSide& side = gp.pk.sides[s];
        for (size_t i = 0; i < side.team.size(); ++i)
        {
            PkBattleDino& b = side.team[i];
            if (b.ownerPlayer < 0 || b.ownerPlayer >= MAX_LOCAL_PLAYERS) continue;
            PlayerState& o = gp.players[b.ownerPlayer];
            if (b.ownedIdx < 0 || b.ownedIdx >= static_cast<int>(o.dinos.size())) continue;
            OwnedDino& d = o.dinos[b.ownedIdx];
            bool isActive = (static_cast<int>(i) == side.active) && !b.fainted;
            if (isActive)
            {
                float dir = (s == 0) ? 1.0f : -1.0f;
                d.pos = { b.pos.x + dir * b.lunge * 5.0f, b.pos.y, b.pos.z };
                d.yaw = b.yaw + ((s == 0) ? 1.0f : -1.0f) * b.hitReact * 0.25f;
                d.animTime = b.animTime;
                d.moveSpeed = (b.lunge > 0.05f) ? 4.0f : 0.0f;
                d.hitFlashTimer = std::max(d.hitFlashTimer, b.hitReact * 0.35f);
            }
            else
            {
                // Benched party members wait out of sight beneath the trainer platform.
                d.pos = { side.trainerPos.x, -60.0f, side.trainerPos.z };
                d.moveSpeed = 0.0f;
            }
        }
    }
}

static void PkAwardWin(GameplayState& gp, int winSide, AudioEngine& audio)
{
    PkBattleSide& w = gp.pk.sides[winSide];
    int rival = gp.pk.rivalIdx;
    int coins = gp.pk.pvp ? 300 : (180 + rival * 220);
    int xp = gp.pk.pvp ? 90 : (60 + rival * 55);
    for (int pi : w.members)
    {
        if (pi < 0 || pi >= MAX_LOCAL_PLAYERS) continue;
        PlayerState& p = gp.players[pi];
        p.coins += coins;
        p.pkBattleWins += 1;
        if (!gp.pk.pvp && pi == w.trainerPlayer) p.pkRivalWins = std::min(p.pkRivalWins + 1, 3);
        for (auto& b : w.team)
        {
            if (b.ownerPlayer != pi || b.ownedIdx < 0 || b.ownedIdx >= static_cast<int>(p.dinos.size())) continue;
            OwnedDino& d = p.dinos[b.ownedIdx];
            if (d.isRental) continue;
            int oldLv = d.trainerLevel;
            d.trainerXp += xp;
            while (d.trainerLevel < 50 && d.trainerXp >= gp.PkXpForNextLevel(d.trainerLevel)) { d.trainerXp -= gp.PkXpForNextLevel(d.trainerLevel); d.trainerLevel++; }
            // v4.4.0 EV yield from the defeated opposing team (capped 252 per stat / 510 total)
            for (const auto& foe : gp.pk.sides[1 - winSide].team)
            {
                int t1 = GameplayState::PkOfficialType1(foe.speciesIdx);
                if (t1 == 2 || t1 == 4) d.evHp = std::min(252, d.evHp + 2);
                else if (t1 == 14 || t1 == 15 || t1 == 6) d.evAtk = std::min(252, d.evAtk + 2);
                else if (t1 == 12 || t1 == 16) d.evDef = std::min(252, d.evDef + 2);
                else d.evSpe = std::min(252, d.evSpe + 2);
                if (t1 == 10 || t1 == 3 || t1 == 7) d.evSpA = std::min(252, d.evSpA + 1);
            }
            gp.PkEnsureIvEv(d);
            gp.PkOnLevelUp(p, d, oldLv, audio);
            d.bond = std::min(100, d.bond + 4);
            // Progressive unlocks by battle level
            if (d.trainerLevel >= 6)  d.armorUnlocked = std::max(d.armorUnlocked, 1);
            if (d.trainerLevel >= 14) d.armorUnlocked = std::max(d.armorUnlocked, 2);
            if (d.trainerLevel >= 24) d.armorUnlocked = std::max(d.armorUnlocked, 3);
            if (d.trainerLevel >= 5)  d.abilityMask |= 0x2;
            if (d.trainerLevel >= 12) d.abilityMask |= 0x4;
            if (d.trainerLevel >= 20) d.abilityMask |= 0x8;
            if (d.trainerLevel >= 8)  d.weaponMask |= 0x2;
            if (d.trainerLevel >= 16) d.weaponMask |= 0x4;
            if (d.trainerLevel >= 26) d.weaponMask |= 0x8;
        }
        p.toastText = "VICTORY! +$" + std::to_string(coins) + "  +" + std::to_string(xp) + " DINO XP  BOND UP";
        p.toastTimer = 4.5f;
    }
    audio.Play(SfxId::CoinReward, 0.9f, 1.0f);
}

static float PkMovePower(const GameplayState& gp, const PkBattleDino& b, int cmd)
{
    (void)gp;
    if (cmd == 0) return 34.0f;
    if (cmd == 1) return 52.0f;
    if (cmd == 2) return kPkWeaponPow[std::clamp(b.weapon, 0, 3)];
    return 0.0f;
}

static void PkApplyDamage(GameplayState& gp, int atkSide, int cmd, AudioEngine& audio)
{
    PkBattleDino* a = PkActive(gp.pk.sides[atkSide]);
    PkBattleDino* d = PkActive(gp.pk.sides[1 - atkSide]);
    if (!a || !d) return;
    cmd = std::clamp(cmd, 0, 3);
    if (a->ppMove[cmd] > 0) a->ppMove[cmd]--;

    // Sleep / freeze / paralysis can prevent the move.
    if (a->status == 4)
    {
        if (a->statusTurns > 0) { a->statusTurns--; gp.pk.logLine = a->name + " IS FAST ASLEEP!"; gp.pk.logTimer = 2.0f; return; }
        a->status = 0;
        gp.pk.logLine = a->name + " WOKE UP!";
        gp.pk.logTimer = 1.8f;
    }
    else if (a->status == 5)
    {
        if ((PkRand(gp.pk) % 100) >= 20) { gp.pk.logLine = a->name + " IS FROZEN SOLID!"; gp.pk.logTimer = 2.0f; return; }
        a->status = 0;
        gp.pk.logLine = a->name + " THAWED OUT!";
        gp.pk.logTimer = 1.8f;
    }
    else if (a->status == 2 && (PkRand(gp.pk) % 100) < 25)
    {
        gp.pk.logLine = a->name + " IS PARALYZED! IT CAN'T MOVE!";
        gp.pk.logTimer = 2.0f;
        return;
    }

    if (cmd == 3)
    {
        a->guardBuff = 1.0f;
        a->stageDef = std::min(6, a->stageDef + 1);
        a->stageAtk = std::min(6, a->stageAtk + 1);
        a->atkBuff = std::min(1.6f, a->atkBuff + 0.25f);
        gp.pk.logLine = a->name + " GUARDS AND POWERS UP! DEFENSE ROSE!";
        gp.pk.logTimer = 2.2f;
        audio.Play(SfxId::DinoStomp, 0.7f, 0.8f);
        return;
    }

    const bool special = (cmd == 1 || cmd == 2);
    int moveType = gp.PkMoveType(a->speciesIdx, cmd, a->ability);
    float eff = gp.PkDualEffectiveness(moveType, d->speciesIdx);
    float power = PkMovePower(gp, *a, cmd);
    if (cmd == 0) power = 60.0f;
    if (cmd == 1) power = 80.0f;

    // Critical hits ignore the attacker's negative offensive stages and the defender's positive defensive stages.
    bool crit = (PkRand(gp.pk) % 24u) == 0u;
    float atkStage = special ? GameplayState::PkStageMult(a->stageSpA) : GameplayState::PkStageMult(a->stageAtk);
    float defStage = special ? GameplayState::PkStageMult(d->stageSpD) : GameplayState::PkStageMult(d->stageDef);
    if (crit)
    {
        if ((special ? a->stageSpA : a->stageAtk) < 0) atkStage = 1.0f;
        if ((special ? d->stageSpD : d->stageDef) > 0) defStage = 1.0f;
    }
    float A = (special ? a->spa : a->atk * a->atkBuff) * atkStage;
    float D = std::max(1.0f, (special ? d->spdDef : d->def) * defStage);
    float L = static_cast<float>(std::clamp(a->level, 1, 50));
    // Official damage formula
    float base = std::floor(std::floor(std::floor(2.0f * L / 5.0f + 2.0f) * power * A / D) / 50.0f) + 2.0f;
    float stab = (moveType == GameplayState::PkOfficialType1(a->speciesIdx) || moveType == GameplayState::PkOfficialType2(a->speciesIdx)) ? 1.5f : 1.0f;
    float dmg = base * stab * eff;
    if (crit) dmg *= 1.5f;
    float rnd = 0.85f + static_cast<float>(PkRand(gp.pk) % 16u) / 100.0f;
    dmg *= rnd;
    if (!special && a->status == 1) dmg *= 0.5f; // burn halves physical damage
    if (d->guardBuff > 0.0f) { dmg *= 0.5f; d->guardBuff = 0.0f; }

    std::string label;
    int idmg = 0;
    if (eff <= 0.0f)
    {
        label = "IT DOESN'T AFFECT " + d->name + "!";
        gp.pk.logLine = label;
        gp.pk.logTimer = 2.0f;
    }
    else
    {
        idmg = std::max(1, static_cast<int>(std::floor(dmg)));
        d->hp = std::max(0.0f, d->hp - static_cast<float>(idmg));
        d->hitReact = 1.0f;
        label = (eff >= 2.0f) ? "SUPER EFFECTIVE!" : ((eff < 1.0f) ? "NOT VERY EFFECTIVE" : (crit ? "CRITICAL HIT!" : ""));
        if (crit && eff >= 2.0f) label = "CRITICAL HIT! SUPER EFFECTIVE!";
        if (stab > 1.0f && label.empty()) label = "STAB";
    }
    PkDamageNumber dn;
    dn.pos = { d->pos.x, d->pos.y + 4.0f, d->pos.z };
    dn.amount = idmg;
    dn.life = 1.6f;
    dn.crit = crit;
    dn.label = label;
    gp.pk.dmgNumbers.push_back(dn);
    gp.pk.fxFlash = 1.0f;
    gp.pk.fxPos = d->pos;
    gp.pk.fxKind = cmd;
    gp.pk.camShake = (cmd == 1) ? 0.55f : 0.35f;
    gp.SpawnImpactSparks({ d->pos.x, 2.0f, d->pos.z }, { (atkSide == 0) ? 1.0f : -1.0f, 0.4f, 0.0f }, 14,
        cmd == 2 ? XMFLOAT4{ 0.45f, 0.85f, 1.0f, 1.0f } : (cmd == 1 ? XMFLOAT4{ 1.0f, 0.55f, 0.15f, 1.0f } : XMFLOAT4{ 1.0f, 0.85f, 0.45f, 1.0f }));
    audio.Play(cmd == 2 ? SfxId::GunRifle : SfxId::BattleHit, 0.9f, crit ? 0.85f : 1.0f);
    if (cmd == 1) audio.Play(SfxId::DinoRoar, 0.8f, 0.9f);

    // Secondary status effects from special abilities
    if (cmd == 1 && eff > 0.0f && d->hp > 0.0f && d->status == 0 && (PkRand(gp.pk) % 100u) < 30u)
    {
        int inflict = 0;
        if (moveType == 1) inflict = 1;       // FIRE -> burn
        else if (moveType == 3) inflict = 2;  // ELECTRIC -> paralysis
        else if (moveType == 7) inflict = 3;  // POISON
        else if (moveType == 5) inflict = 5;  // ICE -> freeze
        int d1 = GameplayState::PkOfficialType1(d->speciesIdx), d2 = GameplayState::PkOfficialType2(d->speciesIdx);
        if (inflict == 1 && (d1 == 1 || d2 == 1)) inflict = 0;
        if (inflict == 2 && (d1 == 3 || d2 == 3 || d1 == 8 || d2 == 8)) inflict = 0;
        if (inflict == 3 && (d1 == 7 || d2 == 7 || d1 == 16 || d2 == 16)) inflict = 0;
        if (inflict == 5 && (d1 == 5 || d2 == 5)) inflict = 0;
        if (inflict != 0)
        {
            d->status = inflict;
            d->statusTurns = (inflict == 4) ? 2 : 0;
            gp.pk.logLine = d->name + " WAS " + (inflict == 1 ? "BURNED!" : inflict == 2 ? "PARALYZED!" : inflict == 3 ? "POISONED!" : "FROZEN!");
            gp.pk.logTimer = 2.2f;
        }
    }
    if (d->hp <= 0.0f)
    {
        d->fainted = true;
        d->status = 0;
        gp.pk.logLine = d->name + " FAINTED!";
        gp.pk.logTimer = 2.4f;
    }
}

static void PkEndOfTurnStatus(GameplayState& gp)
{
    for (int s = 0; s < 2; ++s)
    {
        PkBattleDino* b = PkActive(gp.pk.sides[s]);
        if (!b || b->fainted) continue;
        if (b->status == 1 || b->status == 3)
        {
            float frac = (b->status == 1) ? (1.0f / 16.0f) : (1.0f / 8.0f);
            int chip = std::max(1, static_cast<int>(b->maxHp * frac));
            b->hp = std::max(0.0f, b->hp - static_cast<float>(chip));
            gp.pk.logLine = b->name + (b->status == 1 ? " IS HURT BY ITS BURN!" : " IS HURT BY POISON!");
            gp.pk.logTimer = 1.8f;
            if (b->hp <= 0.0f) { b->fainted = true; b->status = 0; }
        }
    }
}

static void PkDoSwitch(GameplayState& gp, int side, int to, AudioEngine& audio)
{
    PkBattleSide& s = gp.pk.sides[side];
    if (to < 0 || to >= static_cast<int>(s.team.size())) return;
    if (s.team[to].fainted || to == s.active) return;
    s.team[s.active].recallFx = 1.0f;
    s.active = to;
    PkPlaceDinoOnFloor(s.team[to], side);
    gp.pk.logLine = s.trainerName + " SENT OUT " + s.team[to].name + "!";
    gp.pk.logTimer = 2.2f;
    audio.Play(SfxId::DinoRoar, 0.85f, 1.05f);
}

static int PkAiChoose(GameplayState& gp, int side)
{
    PkBattleSide& s = gp.pk.sides[side];
    PkBattleDino* a = PkActive(s);
    PkBattleDino* d = PkActive(gp.pk.sides[1 - side]);
    if (!a || !d) return 0;
    int rival = s.rivalIdx;
    if (a->hp < a->maxHp * 0.25f && rival >= 1)
    {
        for (size_t i = 0; i < s.team.size(); ++i)
            if (static_cast<int>(i) != s.active && !s.team[i].fainted && s.team[i].hp > s.team[i].maxHp * 0.5f) { s.pendingSwitch = static_cast<int>(i); return 4; }
    }
    float eff = gp.PkDualEffectiveness(gp.PkMoveType(a->speciesIdx, 1, a->ability), d->speciesIdx);
    if (a->ppMove[2] > 0 && (rival >= 2 || eff < 1.0f)) return 2;
    if (a->ppMove[1] > 0 && (gp.pk.turnCount % 2 == 1 || rival >= 1)) return 1;
    if (a->hp < a->maxHp * 0.35f && a->guardBuff <= 0.0f && rival >= 2) return 3;
    return 0;
}

static void PkBeginExecution(GameplayState& gp)
{
    PokemonBattleState& b = gp.pk;
    // Order by speed (switch goes first)
    int s0 = 0, s1 = 1;
    PkBattleDino* a0 = PkActive(b.sides[0]);
    PkBattleDino* a1 = PkActive(b.sides[1]);
    float sp0 = a0 ? a0->spd : 0.0f, sp1 = a1 ? a1->spd : 0.0f;
    bool sw0 = b.sides[0].pendingCmd == 4, sw1 = b.sides[1].pendingCmd == 4;
    if (sw1 && !sw0) { s0 = 1; s1 = 0; }
    else if (sw0 && !sw1) { s0 = 0; s1 = 1; }
    else if (sp1 > sp0) { s0 = 1; s1 = 0; }
    b.order[0] = s0; b.order[1] = s1;
    b.execIdx = 0;
    b.execStep = 0;
    b.execTimer = 0.0f;
    b.phase = 2;
    b.turnCount++;
}

static void PkCheckFaints(GameplayState& gp, AudioEngine& audio)
{
    PokemonBattleState& b = gp.pk;
    for (int s = 0; s < 2; ++s)
    {
        PkBattleDino* a = PkActive(b.sides[s]);
        if (a && a->fainted)
        {
            if (!PkSideHasHealthy(b.sides[s]))
            {
                b.phase = 4;
                b.timer = 4.0f;
                b.winnerSide = 1 - s;
                b.banner = b.sides[1 - s].trainerName + " WINS THE DINO BATTLE!";
                b.bannerTimer = 4.0f;
                PkAwardWin(gp, 1 - s, audio);
                return;
            }
        }
    }
    for (int s = 0; s < 2; ++s)
    {
        PkBattleDino* a = PkActive(b.sides[s]);
        if (a && a->fainted)
        {
            b.sides[s].forcedSwitch = true;
            if (b.sides[s].trainerPlayer < 0)
            {
                for (size_t i = 0; i < b.sides[s].team.size(); ++i)
                    if (!b.sides[s].team[i].fainted) { PkDoSwitch(gp, s, static_cast<int>(i), audio); break; }
                b.sides[s].forcedSwitch = false;
            }
            else
            {
                for (int pi : b.sides[s].members) { if (pi >= 0 && pi < MAX_LOCAL_PLAYERS) { gp.players[pi].menu = MenuMode::PokemonSwitch; gp.players[pi].menuCursor = 0; } }
            }
        }
    }
}

void GameplayState::UpdatePokemonBattle(float dt, int activePlayers, AudioEngine& audio)
{
    (void)activePlayers;
    if (!pk.active) return;
    if (pk.bannerTimer > 0.0f) pk.bannerTimer -= dt;
    if (pk.logTimer > 0.0f) pk.logTimer -= dt;
    if (pk.camShake > 0.0f) pk.camShake = std::max(0.0f, pk.camShake - dt * 1.6f);
    if (pk.fxFlash > 0.0f) pk.fxFlash = std::max(0.0f, pk.fxFlash - dt * 2.2f);
    for (auto& dn : pk.dmgNumbers) dn.life -= dt;
    pk.dmgNumbers.erase(std::remove_if(pk.dmgNumbers.begin(), pk.dmgNumbers.end(), [](const PkDamageNumber& d) { return d.life <= 0.0f; }), pk.dmgNumbers.end());

    for (int s = 0; s < 2; ++s)
    {
        PkBattleSide& side = pk.sides[s];
        side.trainerAnim += dt;
        if (side.trainerGesture > 0.0f) side.trainerGesture = std::max(0.0f, side.trainerGesture - dt);
        for (auto& b : side.team)
        {
            b.animTime += dt * (b.lunge > 0.05f ? 1.6f : 0.9f);
            if (b.hitReact > 0.0f) b.hitReact = std::max(0.0f, b.hitReact - dt * 2.5f);
            if (b.roarPose > 0.0f) b.roarPose = std::max(0.0f, b.roarPose - dt * 1.2f);
            if (b.summonFx > 0.0f) b.summonFx = std::max(0.0f, b.summonFx - dt * 1.1f);
            if (b.recallFx > 0.0f) b.recallFx = std::max(0.0f, b.recallFx - dt * 1.5f);
            if (b.recoilFx > 0.0f) b.recoilFx = std::max(0.0f, b.recoilFx - dt * 3.0f);
        }
        // Keep trainers planted on their raised platforms.
        for (int pi : side.members)
        {
            if (pi < 0 || pi >= MAX_LOCAL_PLAYERS) continue;
            PlayerState& p = players[pi];
            if (!p.pkInBattle) continue;
            float zOff = (pi == side.trainerPlayer) ? 0.0f : 2.4f * static_cast<float>(pi % 2 == 0 ? 1 : -1);
            p.pos = side.trainerPos;
            p.pos.z += zOff;
            p.yaw = side.trainerYaw;
            p.ridingDinoIdx = -1;
        }
    }

    if (pk.proj.active)
    {
        pk.proj.life -= dt;
        pk.proj.pos.x += pk.proj.vel.x * dt;
        pk.proj.pos.y += pk.proj.vel.y * dt;
        pk.proj.pos.z += pk.proj.vel.z * dt;
        if (pk.proj.life <= 0.0f) pk.proj.active = false;
    }

    if (pk.phase == 0)
    {
        pk.timer -= dt;
        pk.camFocus = 0.0f;
        if (pk.timer <= 0.0f) { pk.phase = 1; pk.logLine = "CHOOSE YOUR MOVE!"; pk.logTimer = 2.0f; }
    }
    else if (pk.phase == 1)
    {
        pk.camFocus += (0.0f - pk.camFocus) * std::min(1.0f, dt * 3.0f);
        for (int s = 0; s < 2; ++s)
        {
            PkBattleSide& side = pk.sides[s];
            if (side.pendingCmd >= 0) continue;
            if (side.trainerPlayer < 0) side.pendingCmd = PkAiChoose(*this, s);
        }
        if (pk.sides[0].pendingCmd >= 0 && pk.sides[1].pendingCmd >= 0) PkBeginExecution(*this);
    }
    else if (pk.phase == 2)
    {
        int s = pk.order[std::clamp(pk.execIdx, 0, 1)];
        PkBattleSide& side = pk.sides[s];
        PkBattleDino* a = PkActive(side);
        int cmd = side.pendingCmd;
        pk.execTimer += dt;
        float focusTarget = (s == 0) ? -0.6f : 0.6f;
        pk.camFocus += (focusTarget - pk.camFocus) * std::min(1.0f, dt * 4.0f);
        bool skip = (!a || a->fainted);
        if (skip)
        {
            pk.execTimer = 99.0f;
        }
        else if (pk.execStep == 0)
        {
            if (pk.execTimer < 0.05f)
            {
                side.trainerGesture = 1.0f;
                if (cmd == 4) PkDoSwitch(*this, s, side.pendingSwitch, audio);
                else if (cmd == 1) { a->roarPose = 1.0f; pk.logLine = a->name + " USED " + PkAbilityName(a->speciesIdx, a->ability) + "!"; pk.logTimer = 2.0f; a->ppAbility = a->ppMove[1]; }
                else if (cmd == 2) { pk.logLine = a->name + " FIRED " + std::string(PkWeaponName(a->weapon)) + "!"; pk.logTimer = 2.0f; a->ppWeapon = a->ppMove[2]; }
                else if (cmd == 0) { pk.logLine = a->name + " USED PHYSICAL ATTACK!"; pk.logTimer = 2.0f; }
            }
            if (cmd == 0 || cmd == 1) a->lunge = std::min(1.0f, pk.execTimer / 0.45f) * (cmd == 0 ? 1.0f : 0.55f);
            if (pk.execTimer >= 0.55f)
            {
                pk.execStep = 1;
                pk.execTimer = 0.0f;
                if (cmd == 2)
                {
                    PkBattleDino* d = PkActive(pk.sides[1 - s]);
                    pk.proj.active = true;
                    pk.proj.kind = a->weapon;
                    pk.proj.targetSide = 1 - s;
                    pk.proj.pos = { a->pos.x, 2.6f, a->pos.z };
                    pk.proj.life = 0.42f;
                    a->recoilFx = 1.0f;
                    if (d)
                    {
                        pk.proj.vel = { (d->pos.x - a->pos.x) / 0.42f, (2.2f - 2.6f) / 0.42f, (d->pos.z - a->pos.z) / 0.42f };
                    }
                    audio.Play(SfxId::RocketLaunch, 0.7f, 1.2f);
                }
                else if (cmd != 4)
                {
                    PkApplyDamage(*this, s, cmd, audio);
                }
            }
        }
        else if (pk.execStep == 1)
        {
            if (cmd == 2 && pk.execTimer >= 0.42f && pk.proj.active == false && pk.execTimer < 0.45f) {}
            if (cmd == 2 && pk.execTimer >= 0.42f)
            {
                // projectile arrived
                static thread_local int lastTurn = -1; (void)lastTurn;
                PkApplyDamage(*this, s, cmd, audio);
                pk.proj.active = false;
                pk.execStep = 2;
                pk.execTimer = 0.0f;
            }
            else if (cmd != 2)
            {
                pk.execStep = 2;
                pk.execTimer = 0.0f;
            }
        }
        else
        {
            if (a) a->lunge = std::max(0.0f, a->lunge - dt * 2.2f);
            if (pk.execTimer >= 0.7f && (!a || a->lunge <= 0.01f))
            {
                pk.execIdx++;
                pk.execStep = 0;
                pk.execTimer = 0.0f;
                bool done = pk.execIdx >= 2;
                for (int q = 0; q < 2; ++q) { PkBattleDino* x = PkActive(pk.sides[q]); if (x && x->fainted) done = true; }
                if (done)
                {
                    PkEndOfTurnStatus(*this);
                    pk.sides[0].pendingCmd = -1; pk.sides[1].pendingCmd = -1;
                    pk.sides[0].pendingSwitch = -1; pk.sides[1].pendingSwitch = -1;
                    pk.phase = 1;
                    PkCheckFaints(*this, audio);
                    if (pk.phase == 1) { pk.logLine = "CHOOSE YOUR MOVE!"; pk.logTimer = 1.6f; }
                }
            }
        }
    }
    else if (pk.phase == 3)
    {
        // forced switch handled via menu; AI already switched
    }
    else if (pk.phase == 4)
    {
        pk.timer -= dt;
        if (pk.timer <= 0.0f)
        {
            pk.phase = 5;
            for (auto& p : players)
            {
                if (!p.pkInBattle) continue; // fighters (pkSide >= 0) and arena spectators (pkSide == -1)
                if (p.menu == MenuMode::Pause || p.menu == MenuMode::Settings || p.menu == MenuMode::Customize)
                {
                    p.pkPauseReturn = MenuMode::PokemonBetween; // resume lands on the post-battle menu
                    continue;
                }
                p.menu = MenuMode::PokemonBetween; p.menuCursor = 0;
            }
        }
    }

    // Forced switch check: if a human side must switch, set phase 3
    if (pk.phase == 1)
    {
        for (int s = 0; s < 2; ++s)
            if (pk.sides[s].forcedSwitch) pk.phase = 3;
    }
    if (pk.phase == 3)
    {
        bool waiting = false;
        for (int s = 0; s < 2; ++s) if (pk.sides[s].forcedSwitch) waiting = true;
        if (!waiting) pk.phase = 1;
    }

    PkSyncOwned(*this);
}


void GameplayState::HandlePokemonMenuInput(PlayerState& p, const PlayerInputState& in, AudioEngine& audio)
{
    bool up = in.dpadUp || in.stickMenuUp;
    bool down = in.dpadDown || in.stickMenuDown;
    bool left = in.dpadLeft || in.stickMenuLeft;
    bool right = in.dpadRight || in.stickMenuRight;

    if (p.menu == MenuMode::ArenaModeSelect)
    {
        const int n = 4; // Classic, Pokemon, Trainer Prep, Close
        if (up)   { p.menuCursor = (p.menuCursor + n - 1) % n; audio.Play(SfxId::UiClick, 0.45f, 1.1f); }
        if (down) { p.menuCursor = (p.menuCursor + 1) % n; audio.Play(SfxId::UiClick, 0.45f, 0.95f); }
        if (in.btnB) { if (!p.pkInBattle) RemoveRentalDinos(p); p.menu = MenuMode::None; p.menuCursor = 0; audio.Play(SfxId::UiClick, 0.5f, 0.9f); return; }
        if (in.btnA)
        {
            if (p.menuCursor == 0)
            {
                // Classic Arena Battle: original setup menu, unchanged (START FIGHT pre-selected).
                if (!p.pkInBattle) RemoveRentalDinos(p); // starter rental never carries into Classic Arena
                p.menu = MenuMode::ArenaSetup;
                p.menuCursor = 4;
                audio.Play(SfxId::UiClick, 0.6f, 1.0f);
            }
            else if (p.menuCursor == 1) StartPokemonBattle(p, lastActivePlayers, audio);
            else if (p.menuCursor == 2) OpenTrainerPrep(p, 0, audio);
            else { if (!p.pkInBattle) RemoveRentalDinos(p); p.menu = MenuMode::None; p.menuCursor = 0; }
        }
        return;
    }

    if (p.menu == MenuMode::TrainerPrep)
    {
        const int n = 8; // dino, drill, feed, armor, ability, weapon, start, back
        if (up)   { p.menuCursor = (p.menuCursor + n - 1) % n; audio.Play(SfxId::UiClick, 0.45f, 1.1f); }
        if (down) { p.menuCursor = (p.menuCursor + 1) % n; audio.Play(SfxId::UiClick, 0.45f, 0.95f); }
        auto back = [&]() {
            if (p.pkPrepReturn == 1 && pk.active) { p.menu = MenuMode::PokemonBetween; p.menuCursor = 0; }
            else if (p.pkPrepReturn == 0 && !p.pkInBattle) { p.menu = MenuMode::ArenaModeSelect; p.menuCursor = 2; }
            else { p.menu = MenuMode::None; p.menuCursor = 0; }
            // Cancelled Trainer Prep without battling: drop the temporary starter rental dino.
            if (!p.pkInBattle) RemoveRentalDinos(p);
            audio.Play(SfxId::UiClick, 0.5f, 0.9f);
        };
        if (in.btnB) { back(); return; }
        if (p.dinos.empty()) { if (in.btnA) back(); return; }
        p.pkPrepDino = std::clamp(p.pkPrepDino, 0, static_cast<int>(p.dinos.size()) - 1);
        OwnedDino& d = p.dinos[p.pkPrepDino];
        int dir = right ? 1 : (left ? -1 : 0);
        if (p.menuCursor == 0 && dir != 0)
        {
            int n2 = static_cast<int>(p.dinos.size());
            for (int k = 0; k < n2; ++k)
            {
                p.pkPrepDino = (p.pkPrepDino + dir + n2) % n2;
                if (!p.dinos[p.pkPrepDino].isEgg) break;
            }
            audio.Play(SfxId::UiClick, 0.5f, 1.0f);
            return;
        }
        if (d.isEgg) return;
        auto toast = [&](const std::string& t) { p.toastText = t; p.toastTimer = 2.6f; };
        if (in.btnA || dir != 0)
        {
            switch (p.menuCursor)
            {
            case 1: // training drill
                if (in.btnA)
                {
                    if (p.coins >= 60)
                    {
                        p.coins -= 60;
                        int which = (d.trainHp + d.trainAtk + d.trainDef + d.trainSpd) % 4;
                        if (which == 0) d.trainHp = std::min(10, d.trainHp + 1);
                        else if (which == 1) d.trainAtk = std::min(10, d.trainAtk + 1);
                        else if (which == 2) d.trainDef = std::min(10, d.trainDef + 1);
                        else d.trainSpd = std::min(10, d.trainSpd + 1);
                        d.bond = std::min(100, d.bond + 3);
                        d.trainerXp += 18;
                        while (d.trainerLevel < 50 && d.trainerXp >= PkXpForNextLevel(d.trainerLevel)) { d.trainerXp -= PkXpForNextLevel(d.trainerLevel); d.trainerLevel++; }
                        toast("TRAINING DRILL DONE! STATS + BOND UP");
                        audio.Play(SfxId::DinoStomp, 0.6f, 1.0f);
                    }
                    else { toast("Need $60 for a training drill"); audio.Play(SfxId::UiClick, 0.4f, 0.7f); }
                }
                break;
            case 2: // feed treat
                if (in.btnA)
                {
                    if (p.treats > 0) { p.treats--; d.bond = std::min(100, d.bond + 6); d.hunger = std::min(100.0f, d.hunger + 20.0f); toast("FED A TREAT! BOND UP"); audio.Play(SfxId::EggHatch, 0.5f, 1.2f); }
                    else { toast("No treats left - buy some at a shop"); }
                }
                break;
            case 3: // armor
            {
                if (dir != 0)
                {
                    d.battleArmor = std::clamp(d.battleArmor + dir, 0, std::min(3, d.armorUnlocked));
                    audio.Play(SfxId::UiClick, 0.5f, 1.0f);
                }
                else if (in.btnA)
                {
                    int next = d.armorUnlocked + 1;
                    if (next > 3) { if (d.battleArmor < 3) d.battleArmor++; toast("ALL ARMOR TIERS UNLOCKED"); }
                    else if (d.trainerLevel < (next == 1 ? 1 : next == 2 ? 10 : 20)) toast(std::string(PkArmorName(next)) + " unlocks at battle Lv " + std::to_string(next == 2 ? 10 : 20));
                    else if (p.coins >= PkArmorCost(next)) { p.coins -= PkArmorCost(next); d.armorUnlocked = next; d.battleArmor = next; toast(std::string("BOUGHT ") + PkArmorName(next)); audio.Play(SfxId::CoinReward, 0.7f, 1.0f); }
                    else toast("Need $" + std::to_string(PkArmorCost(next)) + " for " + PkArmorName(next));
                }
                break;
            }
            case 4: // ability
            {
                if (dir != 0)
                {
                    for (int k = 1; k <= 4; ++k)
                    {
                        int c = (d.abilitySlot + dir * k + 8) % 4;
                        if (d.abilityMask & (1 << c)) { d.abilitySlot = c; break; }
                    }
                    audio.Play(SfxId::UiClick, 0.5f, 1.0f);
                }
                else if (in.btnA)
                {
                    int next = -1;
                    for (int c = 1; c < 4; ++c) if (!(d.abilityMask & (1 << c))) { next = c; break; }
                    if (next < 0) toast("ALL SPECIAL ABILITIES UNLOCKED");
                    else if (p.coins >= PkAbilityCost(next)) { p.coins -= PkAbilityCost(next); d.abilityMask |= (1 << next); d.abilitySlot = next; toast(std::string("LEARNED ") + PkAbilityName(d.speciesIdx, next)); audio.Play(SfxId::CoinReward, 0.7f, 1.0f); }
                    else toast("Need $" + std::to_string(PkAbilityCost(next)));
                }
                break;
            }
            case 5: // weapon
            {
                if (dir != 0)
                {
                    for (int k = 1; k <= 4; ++k)
                    {
                        int c = (d.weaponSlot + dir * k + 8) % 4;
                        if (d.weaponMask & (1 << c)) { d.weaponSlot = c; break; }
                    }
                    audio.Play(SfxId::UiClick, 0.5f, 1.0f);
                }
                else if (in.btnA)
                {
                    int next = -1;
                    for (int c = 1; c < 4; ++c) if (!(d.weaponMask & (1 << c))) { next = c; break; }
                    if (next < 0) toast("ALL MOUNTED WEAPONS UNLOCKED");
                    else if (p.coins >= PkWeaponCost(next)) { p.coins -= PkWeaponCost(next); d.weaponMask |= (1 << next); d.weaponSlot = next; toast(std::string("MOUNTED ") + PkWeaponName(next)); audio.Play(SfxId::CoinReward, 0.7f, 1.0f); }
                    else toast("Need $" + std::to_string(PkWeaponCost(next)));
                }
                break;
            }
            case 6:
                if (in.btnA)
                {
                    if (p.pkInBattle && pk.active)
                    {
                        // Inside a Pokemon session (1P rival or 2P-4P PvP, fighter or spectator):
                        // after a battle ended -> back to the post-battle menu; mid-battle -> back to the battle.
                        if (pk.phase == 5 || p.pkPrepReturn == 1) { p.menu = MenuMode::PokemonBetween; p.menuCursor = 0; }
                        else { p.menu = MenuMode::PokemonBattle; p.menuCursor = 0; }
                        audio.Play(SfxId::UiClick, 0.55f, 1.0f);
                    }
                    else if (p.pkInBattle && !pk.active)
                    {
                        // Session already over: leave cleanly instead of dead-ending.
                        LeavePokemonBattle(p, audio);
                    }
                    else StartPokemonBattle(p, lastActivePlayers, audio);
                }
                break;
            case 7:
                if (in.btnA) back();
                break;
            default: break;
            }
        }
        return;
    }

    if (in.btnMenu && p.menu == MenuMode::PokemonBetween)
    {
        p.pkPauseReturn = p.menu;
        p.menu = MenuMode::Pause;
        p.menuCursor = 0;
        audio.Play(SfxId::UiClick, 0.5f, 1.0f);
        return;
    }

    if (p.menu == MenuMode::PokemonBetween)
    {
        const int n = 4; // prep, next battle, rematch? leave -> 3 rows: prep, next, leave
        if (up)   { p.menuCursor = (p.menuCursor + 3 - 1) % 3; audio.Play(SfxId::UiClick, 0.45f, 1.1f); }
        if (down) { p.menuCursor = (p.menuCursor + 1) % 3; audio.Play(SfxId::UiClick, 0.45f, 0.95f); }
        (void)n;
        if (in.btnB) { LeavePokemonBattle(p, audio); return; }
        if (in.btnA)
        {
            if (p.menuCursor == 0) OpenTrainerPrep(p, 1, audio);
            else if (p.menuCursor == 1)
            {
                // start next battle with refreshed teams
                std::vector<int> members;
                for (auto& o : players) if (o.pkInBattle) members.push_back(o.playerIndex);
                pk.active = false;
                for (auto& o : players) { o.pkInBattle = false; }
                StartPokemonBattle(p, lastActivePlayers, audio);
                for (int pi : members)
                {
                    PlayerState& o = players[pi];
                    if (!o.pkInBattle)
                    {
                        // re-add as spectator if not auto-joined
                        o.pkInBattle = true; o.inInstancedArena = true; o.pkSide = -1;
                        o.menu = MenuMode::PokemonBattle;
                    }
                }
            }
            else LeavePokemonBattle(p, audio);
        }
        return;
    }

    if (in.btnMenu && (p.menu == MenuMode::PokemonBattle || p.menu == MenuMode::PokemonSwitch || p.menu == MenuMode::PokemonBetween))
    {
        p.pkPauseReturn = p.menu;
        p.menu = MenuMode::Pause;
        p.menuCursor = 0;
        audio.Play(SfxId::UiClick, 0.5f, 1.0f);
        return;
    }

    if (p.menu == MenuMode::PokemonSwitch)
    {
        int side = p.pkSide;
        if (!pk.active || side < 0) { p.menu = MenuMode::PokemonBattle; return; }
        PkBattleSide& s = pk.sides[side];
        int n = std::max(1, static_cast<int>(s.team.size()));
        if (up)   { s.switchCursor = (s.switchCursor + n - 1) % n; audio.Play(SfxId::UiClick, 0.45f, 1.1f); }
        if (down) { s.switchCursor = (s.switchCursor + 1) % n; audio.Play(SfxId::UiClick, 0.45f, 0.95f); }
        if (in.btnB && !s.forcedSwitch) { p.menu = MenuMode::PokemonBattle; audio.Play(SfxId::UiClick, 0.5f, 0.9f); return; }
        if (in.btnA)
        {
            int to = s.switchCursor;
            if (to >= 0 && to < static_cast<int>(s.team.size()) && !s.team[to].fainted && (to != s.active || s.forcedSwitch))
            {
                if (s.forcedSwitch)
                {
                    PkDoSwitch(*this, side, to, audio);
                    s.forcedSwitch = false;
                }
                else
                {
                    s.pendingCmd = 4;
                    s.pendingSwitch = to;
                }
                p.menu = MenuMode::PokemonBattle;
            }
            else audio.Play(SfxId::UiClick, 0.4f, 0.7f);
        }
        return;
    }

    if (in.btnMenu && (p.menu == MenuMode::PokemonBattle || p.menu == MenuMode::PokemonSwitch || p.menu == MenuMode::PokemonBetween))
    {
        // MENU: Pause / Forfeit. Remember the Pokemon menu so resuming returns to it with battle state intact.
        p.pkPauseReturn = p.menu;
        p.menu = MenuMode::Pause;
        p.menuCursor = 0;
        audio.Play(SfxId::UiClick, 0.5f, 1.0f);
        return;
    }

    if (p.menu == MenuMode::PokemonBattle)
    {
        if (in.btnB && pk.phase == 5) { p.menu = MenuMode::PokemonBetween; return; }
        int side = p.pkSide;
        if (!pk.active || side < 0) return;
        PkBattleSide& s = pk.sides[side];
        if (pk.phase == 3 && s.forcedSwitch) { p.menu = MenuMode::PokemonSwitch; return; }
        if (pk.phase != 1 || s.pendingCmd >= 0) return;
        if (p.playerIndex != s.trainerPlayer) return; // only the side commander issues commands
        int c = std::clamp(s.cursor, 0, 3);
        int col = c % 2, row = c / 2;
        if (left)  col = 0;
        if (right) col = 1;
        if (up)    row = 0;
        if (down)  row = 1;
        int nc = row * 2 + col;
        if (nc != c) { s.cursor = nc; audio.Play(SfxId::UiClick, 0.45f, 1.05f); }
        if (in.btnX) { p.menu = MenuMode::PokemonSwitch; s.switchCursor = 0; audio.Play(SfxId::UiClick, 0.5f, 1.0f); return; }
        PkBattleDino* a = PkActive(s);
        if (in.btnY) { s.pendingCmd = 3; audio.Play(SfxId::UiClick, 0.6f, 1.0f); return; }
        if (in.btnA)
        {
            int cmd = s.cursor;
            if (a && cmd >= 0 && cmd < 4 && a->ppMove[cmd] <= 0 && cmd != 0) { p.toastText = "No ability PP left!"; p.toastTimer = 1.8f; return; }
                        s.pendingCmd = cmd;
            audio.Play(SfxId::UiClick, 0.6f, 1.1f);
        }
        return;
    }
}

// ============================================================================
// v4.4.0 Carnivore-only open-world hunting of people + Animal Control containment
// Carnivores occasionally hunt the nearest person. Players and NPCs are put in the
// same candidate pool, so a player is chosen only when they are the closest person,
// exactly like any nearby pedestrian. Herbivores never hunt people.
// After a kill, police / Animal Control respond with tranquilizer darts, a heavy
// metal containment box, and a helicopter airlift. Sometimes the dinosaur fights back.
// ============================================================================
void GameplayState::UpdateCarnivoreHuntsAndContainment(float dt, int activePlayers, const std::vector<AABB>& colliders, AudioEngine& audio)
{
    static unsigned int sHuntRng = 0xC0FFEEu;
    auto rnd = [&]() { sHuntRng = sHuntRng * 1664525u + 1013904223u; return (sHuntRng >> 8); };

    for (auto& ped : pedestrians)
    {
        if (ped.eatenTimer > 0.0f)
        {
            ped.eatenTimer -= dt;
            if (ped.eatenTimer <= 0.0f)
            {
                ped.eatenTimer = 0.0f;
                ped.state = PedState::Walk;
                ped.hp = ped.maxHp;
                ped.koTimer = 0.0f;
            }
        }
    }

    for (size_t i = 0; i < wildDinos.size(); ++i)
    {
        WildDino& wd = wildDinos[i];
        if (wd.tamed || wd.respawnTimer > 0.0f || wd.contained) continue;
        if (wd.sedateTimer > 0.0f) { wd.sedateTimer -= dt; wd.moveSpeed = 0.0f; continue; }
        if (!IsSpeciesCarnivore(wd.speciesIdx)) { wd.huntPersonKind = 0; wd.huntPersonIdx = -1; continue; }

        if (wd.combatMoveTimer > 0.0f) wd.combatMoveTimer -= dt;

        // Occasionally start a hunt when a person is nearby and the dino is not already chasing prey.
        wd.huntPersonTimer -= dt;
        if (wd.huntPersonKind == 0 && wd.targetWildIdx < 0 && wd.huntPersonTimer <= 0.0f)
        {
            wd.huntPersonTimer = 9.0f + static_cast<float>(rnd() % 8u);
            if ((rnd() % 100u) < 22u) // occasional, not constant
            {
                int bestKind = 0, bestIdx = -1;
                float bestD = 38.0f;
                for (size_t pi = 0; pi < pedestrians.size(); ++pi)
                {
                    const Pedestrian& ped = pedestrians[pi];
                    if (ped.eatenTimer > 0.0f || ped.state == PedState::KnockedOut || ped.insideTimer > 0.0f) continue;
                    float d = physics::Dist2D(wd.pos, ped.pos);
                    if (d < bestD) { bestD = d; bestKind = 1; bestIdx = static_cast<int>(pi); }
                }
                for (int pl = 0; pl < activePlayers; ++pl)
                {
                    const PlayerState& p = players[pl];
                    if (p.pkInBattle || p.inInstancedArena || p.respawnTimer > 0.0f) continue;
                    float d = physics::Dist2D(wd.pos, p.pos);
                    if (d < bestD) { bestD = d; bestKind = 2; bestIdx = pl; }
                }
                if (bestKind != 0)
                {
                    wd.huntPersonKind = bestKind;
                    wd.huntPersonIdx = bestIdx;
                    wd.aggro = true;
                }
            }
        }

        if (wd.huntPersonKind == 0) continue;

        XMFLOAT3 target = wd.pos;
        bool valid = false;
        if (wd.huntPersonKind == 1 && wd.huntPersonIdx >= 0 && wd.huntPersonIdx < static_cast<int>(pedestrians.size()))
        {
            Pedestrian& ped = pedestrians[wd.huntPersonIdx];
            if (ped.eatenTimer <= 0.0f && ped.state != PedState::KnockedOut) { target = ped.pos; valid = true; }
        }
        else if (wd.huntPersonKind == 2 && wd.huntPersonIdx >= 0 && wd.huntPersonIdx < activePlayers)
        {
            PlayerState& p = players[wd.huntPersonIdx];
            if (!p.pkInBattle && p.respawnTimer <= 0.0f) { target = p.pos; valid = true; }
        }
        float dist = physics::Dist2D(wd.pos, target);
        if (!valid || dist > 60.0f) { wd.huntPersonKind = 0; wd.huntPersonIdx = -1; continue; }

        float dx = target.x - wd.pos.x, dz = target.z - wd.pos.z;
        float desiredYaw = std::atan2(dx, dz);
        float diff = std::atan2(std::sin(desiredYaw - wd.yaw), std::cos(desiredYaw - wd.yaw));
        float maxTurn = IsSpeciesHeavy(wd.speciesIdx) ? 1.6f : 3.0f;
        wd.yaw += std::clamp(diff, -maxTurn * dt, maxTurn * dt);
        float spd = IsSpeciesHeavy(wd.speciesIdx) ? 7.4f : 9.6f;
        XMFLOAT3 next = { wd.pos.x + std::sin(wd.yaw) * spd * dt, wd.pos.y, wd.pos.z + std::cos(wd.yaw) * spd * dt };
        physics::ResolveSweptCircleVsAABBs(wd.pos, next, IsSpeciesHeavy(wd.speciesIdx) ? 1.8f : 1.0f, colliders);
        wd.pos = next;
        wd.moveSpeed = spd;

        float reach = IsSpeciesHeavy(wd.speciesIdx) ? 4.2f : 2.6f;
        if (dist < reach)
        {
            wd.eatTimer = 2.4f;
            wd.combatMove = 0; // jaw lunge grab
            wd.combatMoveTimer = 1.2f;
            if (wd.huntPersonKind == 1)
            {
                Pedestrian& ped = pedestrians[wd.huntPersonIdx];
                ped.state = PedState::KnockedOut;
                ped.hp = 0.0f;
                ped.eatenTimer = 28.0f;
                ped.koTimer = 28.0f;
            }
            else
            {
                PlayerState& p = players[wd.huntPersonIdx];
                p.hp = std::max(0.0f, p.hp - 55.0f);
                p.cameraShakeTimer = std::max(p.cameraShakeTimer, 0.55f);
                if (p.hp <= 0.0f) { TriggerPlayerDown(p, "DEVOURED BY CARNIVORE! RESPAWNING...", false, audio); }
            }
            audio.Play(SfxId::DinoRoarLarge, 1.0f, species.empty() ? 0.8f : species[std::clamp(wd.speciesIdx, 0, static_cast<int>(species.size()) - 1)].roarPitch);
            SpawnDustBurst(wd.pos, { 0.0f, 1.0f, 0.0f }, 10);
            wd.huntPersonKind = 0;
            wd.huntPersonIdx = -1;

            if (!containment.active)
            {
                containment = ContainmentResponse{};
                containment.active = true;
                containment.phase = 0;
                containment.dinoIdx = static_cast<int>(i);
                containment.timer = 0.0f;
                containment.heliY = 55.0f;
                containment.responders = 4;
                containment.pos = wd.pos;
                for (int r = 0; r < 4; ++r)
                {
                    float a = static_cast<float>(r) * 1.5708f + 0.4f;
                    containment.responderPos[r] = { wd.pos.x + std::cos(a) * 26.0f, 0.0f, wd.pos.z + std::sin(a) * 26.0f };
                }
                float nearestPlDist = 9999.0f;
                for (int pl = 0; pl < activePlayers; ++pl)
                {
                    float dPl = physics::Dist2D(players[pl].pos, wd.pos);
                    nearestPlDist = std::min(nearestPlDist, dPl);
                    if (dPl < 85.0f)
                    {
                        players[pl].toastText = "ANIMAL CONTROL DISPATCHED: TRANQUILIZER TEAM EN ROUTE";
                        players[pl].toastTimer = 4.0f;
                    }
                }
                // Distance-gated quiet dispatch cue (NEVER blast a global 4s PoliceSiren one-shot)
                if (nearestPlDist < 85.0f)
                {
                    float atten = 1.0f - (nearestPlDist / 85.0f);
                    audio.Play(SfxId::CarHorn, 0.24f * atten * atten, 1.15f);
                }
            }
        }
    }

    // Dino-vs-dino combat move variety: jaw lunge, tail whip, charge, stomp.
    for (size_t i = 0; i < wildDinos.size(); ++i)
    {
        WildDino& wd = wildDinos[i];
        if (wd.tamed || wd.respawnTimer > 0.0f || wd.targetWildIdx < 0 || wd.targetWildIdx >= static_cast<int>(wildDinos.size())) continue;
        WildDino& tgt = wildDinos[wd.targetWildIdx];
        float dist = physics::Dist2D(wd.pos, tgt.pos);
        if (dist < 6.5f && wd.combatMoveTimer <= 0.0f)
        {
            wd.combatMove = static_cast<int>(rnd() % 4u);
            wd.combatMoveTimer = 1.6f;
            float bonus = (wd.combatMove == 2) ? 10.0f : (wd.combatMove == 3 ? 8.0f : 6.0f);
            tgt.hp -= bonus;
            tgt.staggerTimer = std::max(tgt.staggerTimer, wd.combatMove == 3 ? 0.9f : 0.45f);
            if (wd.combatMove == 1 || wd.combatMove == 2)
            {
                float dx = tgt.pos.x - wd.pos.x, dz = tgt.pos.z - wd.pos.z;
                float dl = std::max(0.1f, std::sqrt(dx * dx + dz * dz));
                tgt.pos.x += dx / dl * 1.6f;
                tgt.pos.z += dz / dl * 1.6f;
            }
            SpawnDustBurst({ tgt.pos.x, tgt.pos.y, tgt.pos.z }, { 0.0f, 1.0f, 0.0f }, wd.combatMove == 3 ? 12 : 6);
            for (int pl = 0; pl < activePlayers; ++pl)
                if (physics::Dist2D(players[pl].pos, wd.pos) < 45.0f)
                    players[pl].cameraShakeTimer = std::max(players[pl].cameraShakeTimer, wd.combatMove == 3 ? 0.42f : 0.22f);
            audio.Play(wd.combatMove == 3 ? SfxId::DinoStomp : SfxId::DinoRoar, 0.8f, 0.85f);
            if (tgt.hp <= 0.0f) { tgt.respawnTimer = 35.0f; tgt.targetWildIdx = -1; wd.targetWildIdx = -1; }
        }
    }

    if (!containment.active) return;
    if (containment.dinoIdx < 0 || containment.dinoIdx >= static_cast<int>(wildDinos.size())) { containment.active = false; return; }
    WildDino& dino = wildDinos[containment.dinoIdx];
    containment.timer += dt;
    containment.pos = dino.pos;

    if (containment.phase == 0)
    {
        // responders run in
        bool arrived = true;
        for (int r = 0; r < 4; ++r)
        {
            if (r >= containment.responders - containment.respondersDown) continue;
            XMFLOAT3& rp = containment.responderPos[r];
            float dx = dino.pos.x - rp.x, dz = dino.pos.z - rp.z;
            float d = std::sqrt(dx * dx + dz * dz);
            if (d > 12.0f)
            {
                arrived = false;
                rp.x += dx / std::max(d, 0.1f) * 6.5f * dt;
                rp.z += dz / std::max(d, 0.1f) * 6.5f * dt;
            }
        }
        containment.heliY = std::max(18.0f, containment.heliY - dt * 6.0f);
        if (arrived || containment.timer > 8.0f) { containment.phase = 1; containment.timer = 0.0f; containment.dartTimer = 0.0f; }
    }
    else if (containment.phase == 1)
    {
        containment.dartTimer -= dt;
        if (containment.dartTimer <= 0.0f)
        {
            containment.dartTimer = 1.3f;
            dino.tranqDarts++;
            audio.Play(SfxId::LassoThrow, 0.55f, 1.5f);
        }
        // Sometimes the dinosaur fights back and takes out responders.
        if (!containment.foughtBack && containment.timer > 2.5f && (rnd() % 1000u) < 6u)
        {
            containment.foughtBack = true;
            containment.phase = 4;
            containment.timer = 0.0f;
            containment.dartTimer = 1.8f;
        }
        if (dino.tranqDarts >= 3 && containment.phase == 1)
        {
            dino.sedateTimer = 14.0f;
            containment.phase = 2;
            containment.timer = 0.0f;
        }
    }
    else if (containment.phase == 4)
    {
        // fight back: dinosaur attacks responders one by one
        if (containment.timer > 1.1f && containment.respondersDown < containment.responders)
        {
            containment.timer = 0.0f;
            containment.respondersDown++;
            dino.combatMove = static_cast<int>(rnd() % 4u);
            dino.combatMoveTimer = 1.0f;
            audio.Play(SfxId::DinoRoarLarge, 0.95f, 0.8f);
            SpawnDustBurst(dino.pos, { 0, 1, 0 }, 8);
        }
        if (containment.respondersDown >= 2)
        {
            // Remaining team fires timed tranquilizer darts (~2.0s apart) so the fight-back plays out over several seconds
            containment.dartTimer -= dt;
            if (containment.dartTimer <= 0.0f)
            {
                containment.dartTimer = 2.0f;
                dino.tranqDarts++;
                float nearestD = 9999.0f;
                for (int pl = 0; pl < activePlayers; ++pl)
                    nearestD = std::min(nearestD, physics::Dist2D(players[pl].pos, dino.pos));
                if (nearestD < 85.0f)
                    audio.Play(SfxId::LassoThrow, 0.45f * (1.0f - nearestD / 85.0f), 1.45f);
                if (dino.tranqDarts >= 5)
                {
                    dino.sedateTimer = 14.0f;
                    containment.phase = 2;
                    containment.timer = 0.0f;
                }
            }
        }
    }
    else if (containment.phase == 2)
    {
        if (containment.timer > 2.2f)
        {
            dino.contained = true;
            containment.phase = 3;
            containment.timer = 0.0f;
        }
    }
    else if (containment.phase == 3)
    {
        containment.boxLift += dt * 4.5f;
        containment.heliY += dt * 5.0f;
        if (containment.boxLift > 48.0f)
        {
            dino.respawnTimer = 40.0f;
            dino.contained = false;
            dino.tranqDarts = 0;
            containment.active = false;
        }
    }
}
