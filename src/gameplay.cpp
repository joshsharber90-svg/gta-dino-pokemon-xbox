#include "gameplay.h"
#include "mini_json.h"
#include "physics.h"
#include <algorithm>
#include <cmath>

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
        cfg.walkSpeed          = std::clamp(root.Get("walkSpeed").AsFloat(8.8f), 2.0f, 30.0f);
        cfg.sprintSpeed        = std::clamp(root.Get("sprintSpeed").AsFloat(14.8f), 4.0f, 45.0f);
        cfg.dinoRideSpeed      = std::clamp(root.Get("dinoRideSpeed").AsFloat(17.5f), 5.0f, 45.0f);
        cfg.jumpSpeed          = std::clamp(root.Get("jumpSpeed").AsFloat(8.4f), 3.0f, 22.0f);
        cfg.flightSpeed        = std::clamp(root.Get("flightSpeed").AsFloat(24.0f), 8.0f, 50.0f);
        cfg.flightClimbSpeed   = std::clamp(root.Get("flightClimbSpeed").AsFloat(12.0f), 4.0f, 30.0f);
        cfg.flightMaxAltitude  = std::clamp(root.Get("flightMaxAltitude").AsFloat(120.0f), 30.0f, 250.0f);
        cfg.cameraSensitivityX = std::clamp(root.Get("cameraSensitivityX").AsFloat(2.55f), 0.5f, 6.0f);
        cfg.cameraSensitivityY = std::clamp(root.Get("cameraSensitivityY").AsFloat(1.90f), 0.5f, 5.0f);
        cfg.aimFov             = std::clamp(root.Get("aimFov").AsFloat(46.0f), 25.0f, 70.0f);
        cfg.deadzone           = std::clamp(root.Get("deadzone").AsFloat(0.15f), 0.05f, 0.35f);
        cfg.cityGridHalfExtent = std::clamp(root.Get("cityGridHalfExtent").AsFloat(340.0f), 100.0f, 500.0f);
        cfg.wildDinoCount      = std::clamp(root.Get("wildDinoCount").AsInt(6), 1, 20);
        cfg.predatorAggroRange = std::clamp(root.Get("predatorAggroRange").AsFloat(34.0f), 10.0f, 90.0f);
        cfg.predatorChaseSpeed = std::clamp(root.Get("predatorChaseSpeed").AsFloat(11.2f), 4.0f, 24.0f);
        cfg.trafficCount       = std::clamp(root.Get("trafficCount").AsInt(12), 0, 20);
        cfg.pedestrianCount    = std::clamp(root.Get("pedestrianCount").AsInt(64), 0, 100);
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
        cfg.wantedDecaySeconds = std::clamp(root.Get("wantedDecaySeconds").AsFloat(18.0f), 5.0f, 60.0f);
        cfg.policeChaseSpeed   = std::clamp(root.Get("policeChaseSpeed").AsFloat(11.5f), 5.0f, 25.0f);
        cfg.policeMaxUnits     = std::clamp(root.Get("policeMaxUnits").AsInt(6), 1, 14);
        cfg.policeBustedFine   = std::clamp(root.Get("policeBustedFine").AsInt(40), 0, 200);
        cfg.goreEffects        = root.Get("goreEffects").AsBool(true);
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
                d.baseSpeed = sp.Get("baseSpeed").AsFloat(16.0f);
                bool defaultPred = (d.id == "trex" || d.id == "velociraptor" || d.id == "spinosaurus");
                d.isPredator = sp.Get("predator").AsBool(defaultPred);
                d.canFly        = sp.Get("canFly").AsBool(d.id == "pteranodon");
                d.saddleOffsetY = sp.Get("saddleOffsetY").AsFloat(2.2f);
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

    // 3. Quests & Optional GTA-style Career Chapters
    careerChapters.clear();
    if (AssetResolver::ReadTextFile(resolver.Resolve("data/quests.json"), raw) && mjson::Parse(raw, root))
    {
        const auto& arr = root.Get("quests");
        if (arr.IsArray())
        {
            for (const auto& q : arr.aVal)
            {
                QuestDef qd;
                qd.id = q.Get("id").AsString();
                qd.title = q.Get("title").AsString();
                qd.description = q.Get("description").AsString();
                qd.targetType = q.Get("targetType").AsString();
                qd.targetCount = q.Get("targetCount").AsInt(1);
                qd.rewardCoins = q.Get("rewardCoins").AsInt(50);
                qd.rewardXp = q.Get("rewardXp").AsInt(50);
                quests.push_back(std::move(qd));
            }
        }
        const auto& carr = root.Get("career");
        if (carr.IsArray())
        {
            for (const auto& c : carr.aVal)
            {
                CareerChapterDef cd;
                cd.id = c.Get("id").AsString();
                cd.title = c.Get("title").AsString();
                cd.objective = c.Get("objective").AsString();
                cd.targetType = c.Get("targetType").AsString();
                cd.targetCount = c.Get("targetCount").AsInt(1);
                cd.rewardCoins = c.Get("rewardCoins").AsInt(100);
                cd.rewardXp = c.Get("rewardXp").AsInt(80);
                const auto& mp = c.Get("markerPos");
                if (mp.IsArray() && mp.aVal.size() >= 3)
                    cd.markerPos = { mp.aVal[0].AsFloat(0), mp.aVal[1].AsFloat(0), mp.aVal[2].AsFloat(0) };
                careerChapters.push_back(std::move(cd));
            }
        }
    }
    if (careerChapters.empty())
    {
        careerChapters = {
            { "ch1", "Ch 1: First Hatchling", "Care for or ride your starter dino (D-Pad Down / Y)", "care_or_ride", 1, { 0, 0, 10 }, 100, 80 },
            { "ch2", "Ch 2: Downtown Disturbance", "Calm or defeat a wild predator downtown", "predator_handle", 1, { 0, 0, 112 }, 160, 120 },
            { "ch3", "Ch 3: Resource Run & First Home", "Gather wood/minerals and upgrade your House", "house_level", 1, { 46, 0, 34 }, 180, 140 },
            { "ch4", "Ch 4: Wild Tamer", "Track down and tame a wild dinosaur", "tame_dino", 1, { 140, 0, 140 }, 220, 170 },
            { "ch5", "Ch 5: Colosseum Challenger", "Enter the Battle Arena and win a match", "arena_win", 1, { -68, 0, -68 }, 280, 210 },
            { "ch6", "Ch 6: Apex Champion", "Equip armor and win an Arena Championship", "arena_win", 1, { -68, 0, -68 }, 500, 350 }
        };
    }
    questProgress.assign(quests.size(), QuestProgress{});
    return true;
}

void GameplayState::InitNewGame(int activePlayers)
{
    for (int i = 0; i < MAX_LOCAL_PLAYERS; ++i)
    {
        PlayerState& p = players[i];
        p = PlayerState{};
        p.playerIndex = i;
        p.pos = { -3.0f + i * 2.5f, 0.0f, 18.0f };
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
        starter.pos = { p.pos.x + 2.2f, 0.0f, p.pos.z - 2.0f };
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

    // Hidden Cash Stashes in city alleys AND on skyscraper rooftops (rewarding Pteranodon flight!)
    cashPickups.clear();
    cashPickups.push_back({ { -26.0f, 30.2f,  52.0f }, 125, false, true }); // Rooftop stash 1
    cashPickups.push_back({ {  74.0f, 34.2f, -22.0f }, 150, false, true }); // Rooftop stash 2
    cashPickups.push_back({ {  16.0f, 32.2f, -54.0f }, 135, false, true }); // Rooftop stash 3
    cashPickups.push_back({ { -74.0f, 28.2f,  18.0f }, 110, false, true }); // Rooftop stash 4
    cashPickups.push_back({ { -42.0f,  0.4f,  36.0f },  75, false, true }); // Alley stash 1
    cashPickups.push_back({ {  62.0f,  0.4f, -38.0f },  85, false, true }); // Alley stash 2
    cashPickups.push_back({ { 152.0f,  0.4f, 128.0f },  95, false, true }); // NE Park stash

    // Fewer, well-spaced wild dinosaurs across the 3x expanded 720m city (predators roam outer districts & chase players!)
    wildDinos.clear();
    struct WildSeed { int sp; float x, z, rad, ph; };
    std::vector<WildSeed> seeds = {
        { 2,   10.0f,   -8.0f, 10.0f, 1.3f }, // Triceratops (calm herbivore in Central Park)
        { 1,    6.0f,  112.0f, 16.0f, 0.0f }, // T-Rex (predator in Downtown North!)
        { 3,  112.0f,  -12.0f, 18.0f, 2.4f }, // Velociraptor (predator in Midtown East!)
        { 6,  -48.0f, -130.0f, 18.0f, 2.1f }, // Spinosaurus (predator in South Industrial!)
        { 4,  140.0f,  140.0f, 16.0f, 3.8f }, // Stegosaurus (calm herbivore in NE Park)
        { 8, -140.0f,  140.0f, 16.0f, 5.1f }  // Parasaurolophus (calm herbivore in NW Meadow)
    };
    for (const auto& s : seeds)
    {
        WildDino wd;
        wd.speciesIdx = s.sp % static_cast<int>(species.size());
        wd.home = { s.x, s.z };
        wd.pos = { s.x + s.rad, 0.0f, s.z };
        wd.orbitRadius = s.rad;
        wd.phase = s.ph;
        wd.hp = species[wd.speciesIdx].baseHp;
        wildDinos.push_back(wd);
    }

    // Hidden dinosaur eggs spread across the 3x city
    eggs.clear();
    eggs.push_back({ 1 % (int)species.size(), { -14.0f, 0.0f, -14.0f }, false });
    eggs.push_back({ 2 % (int)species.size(), {  15.0f, 0.0f,  12.0f }, false });
    eggs.push_back({ 3 % (int)species.size(), {  42.0f, 0.0f, -18.0f }, false });
    eggs.push_back({ 4 % (int)species.size(), { 144.0f, 0.0f, 132.0f }, false });
    eggs.push_back({ 6 % (int)species.size(), {-136.0f, 0.0f, 146.0f }, false });
    eggs.push_back({ 7 % (int)species.size(), { 138.0f, 0.0f,-136.0f }, false });
    eggs.push_back({ 5 % (int)species.size(), {   6.0f, 0.0f,  12.0f }, false }); // Pteranodon Egg right in Central Park!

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

    EnsurePlayerCount(activePlayers);
}

void GameplayState::EnsurePlayerCount(int /*activePlayers*/)
{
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
    return species[sp].baseDamage * stages[st].dmgMul * armorBonus;
}

float GameplayState::GetDinoEffectiveMaxHp(const OwnedDino& d) const
{
    int sp = std::clamp(d.speciesIdx, 0, static_cast<int>(species.size()) - 1);
    int st = std::clamp(d.stage, 0, static_cast<int>(stages.size()) - 1);
    float armorBonus = 1.0f + d.armorTier * 0.22f;
    return species[sp].baseHp * stages[st].hpMul * armorBonus;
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

float GameplayState::GetDinoBodyRadius(int speciesIdx, int stage) const
{
    if (species.empty()) return 1.5f;
    int sp = std::clamp(speciesIdx, 0, static_cast<int>(species.size()) - 1);
    float scaleMul = 1.0f;
    if (!stages.empty())
        scaleMul = stages[std::clamp(stage, 0, static_cast<int>(stages.size()) - 1)].scaleMul;
    float h = species[sp].targetHeight * scaleMul;
    return std::clamp(h * 0.36f, 1.05f, 3.2f);
}

void GameplayState::TriggerBuildingImpact(
    const XMFLOAT3& impactPos,
    const XMFLOAT3& pushNormal,
    float intensity,
    PlayerState* shaker,
    AudioEngine& audio)
{
    audio.Play(SfxId::MineralStrike, std::clamp(0.75f * intensity, 0.4f, 1.0f), 0.72f);
    audio.Play(SfxId::BattleHit, std::clamp(0.85f * intensity, 0.5f, 1.0f), 0.65f);

    if (shaker)
    {
        shaker->cameraShakeTimer = std::max(shaker->cameraShakeTimer, 0.36f);
        shaker->recoilVelX = pushNormal.x * (9.5f * intensity);
        shaker->recoilVelZ = pushNormal.z * (9.5f * intensity);
        // Smashing buildings outside the Battle Arena attracts police attention!
        if (!shaker->inArenaZone)
            AddWantedHeat(*shaker, 1.0f, audio);
    }

    // Spawn flying brick/concrete debris chunks
    static uint32_t sRng = 0x1234567u;
    auto randF = [&]() {
        sRng = sRng * 1664525u + 1013904223u;
        return static_cast<float>((sRng >> 8) & 0xFFFFu) / 65535.0f;
    };
    const int count = 12;
    for (int i = 0; i < count; ++i)
    {
        if (debris.size() >= 120) debris.erase(debris.begin());
        DebrisChunk ch;
        float spreadX = (randF() - 0.5f) * 2.2f;
        float spreadZ = (randF() - 0.5f) * 2.2f;
        ch.pos = { impactPos.x + pushNormal.x * 0.6f + spreadX * 0.4f, 1.2f + randF() * 2.2f, impactPos.z + pushNormal.z * 0.6f + spreadZ * 0.4f };
        ch.vel = {
            pushNormal.x * (4.0f + randF() * 6.5f) + spreadX * 3.0f,
            3.5f + randF() * 6.0f,
            pushNormal.z * (4.0f + randF() * 6.5f) + spreadZ * 3.0f
        };
        ch.rot = randF() * 6.28f;
        ch.size = 0.24f + randF() * 0.34f;
        ch.life = 2.6f + randF() * 1.4f;
        ch.isBrick = ((i & 1) == 0);
        debris.push_back(ch);
    }

    // Add or intensify building damage site (construction crew dispatches ~15s later!)
    for (auto& ds : damageSites)
    {
        if (physics::Dist2D(ds.pos, impactPos) < 5.0f)
        {
            ds.damage = std::min(1.0f, ds.damage + 0.35f);
            ds.age = std::min(ds.age, 4.0f); // reset repair timer if smashed again
            return;
        }
    }
    if (damageSites.size() >= 14) damageSites.erase(damageSites.begin());
    BuildingDamageSite site;
    site.pos = { impactPos.x, 0.0f, impactPos.z };
    site.normal = pushNormal;
    site.damage = std::clamp(0.65f + 0.35f * intensity, 0.65f, 1.0f);
    site.age = 0.0f;
    site.crewDispatched = false;
    site.isBrick = (static_cast<int>(std::fabs(impactPos.x + impactPos.z)) % 2 == 0);
    damageSites.push_back(site);

    // Mischief payout: smashing a building drops pickupable street coins (+20-35C)!
    if (cashPickups.size() < 48)
    {
        CashPickup cp;
        cp.pos = { impactPos.x + pushNormal.x * 2.2f, 0.35f, impactPos.z + pushNormal.z * 2.2f };
        cp.value = 25;
        cp.collected = false;
        cp.isStash = false;
        cashPickups.push_back(cp);
    }
}

void GameplayState::AwardXp(PlayerState& p, int xpGain, AudioEngine& audio)
{
    p.xp += xpGain;
    while (p.xp >= p.level * 120)
    {
        p.xp -= p.level * 120;
        p.level += 1;
        p.maxHp = 120.0f + (p.level - 1) * 20.0f;
        p.hp = p.maxHp;
        p.toastText = "LEVEL UP! Player Level " + std::to_string(p.level);
        p.toastTimer = 4.0f;
        audio.Play(SfxId::EggHatch, 0.7f, 1.15f);
    }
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
        if (quests[i].targetType == targetType)
        {
            questProgress[i].count += delta;
            if (questProgress[i].count >= quests[i].targetCount)
            {
                questProgress[i].completed = true;
                p.coins += quests[i].rewardCoins;
                AwardXp(p, quests[i].rewardXp, audio);
                p.toastText = "Quest Complete: " + quests[i].title + " (+" + std::to_string(quests[i].rewardCoins) + " coins)";
                p.toastTimer = 4.5f;
                audio.Play(SfxId::CoinReward, 0.8f, 1.0f);
            }
        }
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
    SpawnBloodBurst(p.pos, 14);
    if (bustedFine)
    {
        int fine = std::min(p.coins, cfg.policeBustedFine);
        p.coins -= fine;
        p.toastText = "BUSTED! -" + std::to_string(fine) + " Coins Fine (All dinos & gear kept)";
        p.toastTimer = 4.5f;
    }
    p.respawnWasArena = p.inArenaZone || p.arenaActive;
    p.respawnBanner = banner;
    p.respawnTimer = 2.5f;
    p.hp = 0.0f;
    p.wantedStars = 0;
    p.wantedHeat = 0.0f;
    p.wantedDecayTimer = 0.0f;
    p.arenaActive = false;
    p.arenaNpcs.clear();
    p.ridingDinoIdx = -1;
    p.isFlying = false;
    p.menu = MenuMode::None;
    audio.Play(SfxId::UiClick, 0.85f, 0.62f);
}

void GameplayState::AddWantedHeat(PlayerState& p, float heat, AudioEngine& audio)
{
    if (p.inArenaZone || p.arenaActive) return; // Sanctioned Battle Arena combat NEVER triggers wanted!
    p.wantedHeat = std::min(5.0f, p.wantedHeat + heat);
    p.wantedDecayTimer = 0.0f;
    int newStars = std::clamp(static_cast<int>(std::floor(p.wantedHeat + 0.01f)), 0, 5);
    if (newStars > p.wantedStars)
    {
        p.wantedStars = newStars;
        p.toastText = "WANTED LEVEL " + std::to_string(p.wantedStars) + " STAR" + (p.wantedStars > 1 ? "S!" : "! Police responding!");
        p.toastTimer = 3.5f;
        audio.Play(SfxId::UiClick, 0.8f, 1.35f);
    }
}

void GameplayState::AdvanceCareer(PlayerState& p, const std::string& targetType, int delta, AudioEngine& audio)
{
    if (careerChapter < 0 || careerChapter >= static_cast<int>(careerChapters.size())) return;
    const auto& ch = careerChapters[careerChapter];
    if (ch.targetType != targetType) return;

    careerActive = true;
    careerProgress += delta;
    if (careerProgress >= ch.targetCount)
    {
        p.coins += ch.rewardCoins;
        AwardXp(p, ch.rewardXp, audio);
        p.toastText = "CAREER COMPLETE: " + ch.title + " (+" + std::to_string(ch.rewardCoins) + "C)";
        p.toastTimer = 5.5f;
        audio.Play(SfxId::CoinReward, 0.9f, 1.12f);
        careerChapter += 1;
        careerActive = false;
        careerProgress = 0;
    }
}

void GameplayState::UpdateWorldGameplay(
    float dt,
    float totalTime,
    int activePlayers,
    const std::vector<AABB>& colliders,
    AudioEngine& audio)
{
    // 1. Wild Dinosaurs: Predators detect/roar/chase/attack nearby players; Herbivores roam peacefully.
    // ALL wild dinosaurs enforce solid circle-vs-AABB building collision!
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
                wd.yaw = std::atan2(dx, dz);
            }
            else if (wd.attackCooldown <= 0.0f)
            {
                wd.attackCooldown = 1.85f;
                float biteDmg = 15.0f;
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
                targetP.cameraShakeTimer = std::max(targetP.cameraShakeTimer, 0.22f);
                targetP.toastText = "Bitten by wild " + sp.name + "! Fight back (RT) or Sprint (LS)!";
                targetP.toastTimer = 2.2f;
                audio.Play(SfxId::BattleHit, 0.8f, 0.9f);
            }
            wd.animTime += dt * 1.45f;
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
            if (d > 0.05f)
            {
                float step = std::min(d, roamSpeed * dt);
                wd.pos.x += (dx / d) * step;
                wd.pos.z += (dz / d) * step;
                wd.yaw = std::atan2(dx, dz);
            }
            wd.animTime += dt;
        }

        // Solid circle-vs-AABB building collision for every wild dino!
        XMFLOAT3 beforeCol = wd.pos;
        physics::ResolveCircleVsAABBs(wd.pos, bodyRad, colliders);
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

    // 2. Flying debris chunk physics
    for (size_t i = 0; i < debris.size(); )
    {
        auto& ch = debris[i];
        ch.life -= dt;
        if (ch.life <= 0.0f) { debris.erase(debris.begin() + i); continue; }
        ch.vel.y -= 20.0f * dt;
        ch.pos.x += ch.vel.x * dt;
        ch.pos.y += ch.vel.y * dt;
        ch.pos.z += ch.vel.z * dt;
        ch.rot += 4.5f * dt;
        if (ch.pos.y < ch.size * 0.4f)
        {
            ch.pos.y = ch.size * 0.4f;
            ch.vel.y = -ch.vel.y * 0.32f;
            ch.vel.x *= 0.65f;
            ch.vel.z *= 0.65f;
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

    // 4. GTA Wanted Stars & Police Chase AI (officers + flashing patrol cruisers!)
    for (int pi = 0; pi < activePlayers; ++pi)
    {
        PlayerState& p = players[pi];
        if (p.wantedStars <= 0) continue;

        int existing = 0;
        bool anyClose = false;
        for (const auto& pu : policeUnits)
        {
            if (pu.targetPlayerIdx == pi)
            {
                ++existing;
                if (physics::Dist2D(pu.pos, p.pos) < 46.0f) anyClose = true;
            }
        }

        // Spawn police officers & patrol cruisers scaling with star level (1-5 stars)
        int desired = std::min(cfg.policeMaxUnits, p.wantedStars + 1);
        while (existing < desired && static_cast<int>(policeUnits.size()) < cfg.policeMaxUnits * 2)
        {
            PoliceUnit pu;
            pu.targetPlayerIdx = pi;
            pu.isCruiser = (p.wantedStars >= 2 && (existing % 2 == 1));
            float ang = static_cast<float>(existing) * 1.45f + totalTime * 0.3f;
            float dist = pu.isCruiser ? 40.0f : 30.0f;
            pu.pos = {
                std::clamp(p.pos.x + std::cos(ang) * dist, -cfg.cityGridHalfExtent + 8.0f, cfg.cityGridHalfExtent - 8.0f),
                0.0f,
                std::clamp(p.pos.z + std::sin(ang) * dist, -cfg.cityGridHalfExtent + 8.0f, cfg.cityGridHalfExtent - 8.0f)
            };
            physics::ResolveCircleVsAABBs(pu.pos, pu.isCruiser ? 1.8f : 0.7f, colliders);
            pu.hp = pu.isCruiser ? 150.0f : 80.0f;
            pu.sirenPhase = existing * 1.7f;
            policeUnits.push_back(pu);
            ++existing;
        }

        // Lose the cops if player breaks distance for wantedDecaySeconds!
        if (!anyClose)
        {
            p.wantedDecayTimer += dt;
            if (p.wantedDecayTimer >= cfg.wantedDecaySeconds)
            {
                int bonus = p.wantedStars * 50;
                p.coins += bonus;
                p.wantedStars = 0;
                p.wantedHeat = 0.0f;
                p.wantedDecayTimer = 0.0f;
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
        }
    }

    for (size_t i = 0; i < policeUnits.size(); )
    {
        auto& pu = policeUnits[i];
        if (pu.targetPlayerIdx < 0 || pu.targetPlayerIdx >= activePlayers || players[pu.targetPlayerIdx].wantedStars <= 0 || pu.hp <= 0.0f)
        {
            policeUnits.erase(policeUnits.begin() + i);
            continue;
        }
        PlayerState& tp = players[pu.targetPlayerIdx];
        pu.sirenPhase += dt * 9.5f;
        if (pu.attackCooldown > 0.0f) pu.attackCooldown -= dt;

        float dx = tp.pos.x - pu.pos.x;
        float dz = tp.pos.z - pu.pos.z;
        float dist = std::sqrt(dx * dx + dz * dz);
        float stopDist = pu.isCruiser ? 5.2f : 3.2f;
        if (dist > stopDist)
        {
            float spd = cfg.policeChaseSpeed * (pu.isCruiser ? 1.15f : 0.88f) * (1.0f + tp.wantedStars * 0.05f);
            pu.pos.x += (dx / dist) * spd * dt;
            pu.pos.z += (dz / dist) * spd * dt;
            pu.yaw = std::atan2(dx, dz);
            pu.animTime += dt * 1.4f;
        }
        physics::ResolveCircleVsAABBs(pu.pos, pu.isCruiser ? 1.85f : 0.7f, colliders);

        if (dist < (pu.isCruiser ? 7.5f : 5.0f) && tp.pos.y < 3.5f && pu.attackCooldown <= 0.0f)
        {
            pu.attackCooldown = std::max(0.85f, 1.8f - tp.wantedStars * 0.15f);
            float dmg = (pu.isCruiser ? 14.0f : 10.0f) + tp.wantedStars * 2.0f;
            tp.hp -= dmg;
            tp.damageFlashTimer = 0.5f;
            tp.cameraShakeTimer = std::max(tp.cameraShakeTimer, 0.18f);
            SpawnBloodBurst(tp.pos, 7);
            audio.Play(SfxId::BattleHit, 0.75f, 1.15f);
            if (tp.hp <= 0.0f)
                TriggerPlayerDown(tp, "BUSTED! RESPAWNING...", true, audio);
        }
        ++i;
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

    // Resource node respawns
    for (auto& r : resources)
    {
        if (r.remaining <= 0)
        {
            r.respawnTimer -= dt;
            if (r.respawnTimer <= 0.0f) r.remaining = 4;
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
        (p.menu == MenuMode::WorldMap && (in.btnView || in.dpadLeft)))
    {
        newGameConfirmArmed = false;
        p.menu = (p.menu == MenuMode::Settings || p.menu == MenuMode::Customize) ? MenuMode::Pause : MenuMode::None;
        p.menuCursor = 0;
        audio.Play(SfxId::UiClick, 0.5f, 0.9f);
        return;
    }

    int itemCount = 1;
    if (p.menu == MenuMode::DinoCare) itemCount = 7; // +1 for explicit [CLOSE]
    else if (p.menu == MenuMode::Shop && p.activeShopIdx < static_cast<int>(shops.size()))
        itemCount = static_cast<int>(shops[p.activeShopIdx].items.size()) + 1; // +1 for explicit [EXIT SHOP]
    else if (p.menu == MenuMode::ArenaSetup) itemCount = 5;
    else if (p.menu == MenuMode::Pause) itemCount = 7; // includes CUSTOMIZE CHARACTER
    else if (p.menu == MenuMode::Settings) itemCount = 5; // + NEW GAME (RESET SAVE)
    else if (p.menu == MenuMode::Customize) itemCount = 6; // Skin, Hair, Jacket, Pants, Hat, Back
    else if (p.menu == MenuMode::Inventory) itemCount = 1; // explicit [CLOSE]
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
    if ((in.dpadUp || in.stickMenuUp || in.dpadDown || in.stickMenuDown) && !(p.menu == MenuMode::Settings && p.menuCursor == 3))
        newGameConfirmArmed = false;

    // In Dino Care, LB/RB or D-Pad Left/Right switches which owned dinosaur is selected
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

    if (!in.btnA) return;

    if (p.menu == MenuMode::Inventory || p.menu == MenuMode::QuestBoard)
    {
        p.menu = MenuMode::None;
        p.menuCursor = 0;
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
        case 0: // Feed
            if (p.treats > 0)
            {
                p.treats -= 1;
                d.hunger = std::min(100.0f, d.hunger + 35.0f);
                AwardDinoXp(p, d, 45, audio);
                p.toastText = "Fed " + species[d.speciesIdx].name + " (+" + std::to_string(ScaleDinoGrowthXp(45)) + " XP)";
                p.toastTimer = 3.0f;
                AdvanceQuest(p, "care_dino", 1, audio);
                AdvanceCareer(p, "care_or_ride", 1, audio);
                audio.Play(SfxId::CoinReward, 0.55f, 1.1f);
            }
            else { p.toastText = "No Dino Treats! Buy at Dino Mart"; p.toastTimer = 3.0f; }
            break;
        case 1: // Rest
            d.rest = 100.0f;
            d.hp = std::min(d.maxHp, d.hp + d.maxHp * 0.25f);
            p.toastText = species[d.speciesIdx].name + " rested (+100% Rest)";
            p.toastTimer = 3.0f;
            AdvanceQuest(p, "care_dino", 1, audio);
            audio.Play(SfxId::UiClick, 0.5f, 0.85f);
            break;
        case 2: // Heal
            if (p.medkits > 0)
            {
                p.medkits -= 1;
                d.hp = d.maxHp;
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
        case 4: // Equip Species Armor
        {
            int nextTier = std::min(3, d.armorTier + 1);
            if (d.armorTier < 3 && p.armorTokens[nextTier - 1] > 0)
            {
                p.armorTokens[nextTier - 1] -= 1;
                d.armorTier = nextTier;
                d.maxHp = GetDinoEffectiveMaxHp(d);
                d.hp = d.maxHp;
                p.toastText = "Equipped " + species[d.speciesIdx].armorTiers[d.armorTier];
                p.toastTimer = 3.5f;
                audio.Play(SfxId::MineralStrike, 0.7f, 1.0f);
            }
            else { p.toastText = "Buy Species Armor at Armor Forge!"; p.toastTimer = 3.0f; }
            break;
        }
        case 5: // Summon / Follow Toggle
            d.following = !d.following;
            if (d.following)
            {
                d.pos = { p.pos.x - std::sin(p.yaw) * 4.5f, 0.0f, p.pos.z - std::cos(p.yaw) * 4.5f };
            }
            p.toastText = d.following ? "Dino Following (Calm)" : "Dino Staying Put";
            p.toastTimer = 2.5f;
            audio.Play(SfxId::UiClick, 0.5f, 1.0f);
            break;
        case 6: // [CLOSE] (OR PRESS B)
            p.menu = MenuMode::None;
            p.menuCursor = 0;
            audio.Play(SfxId::UiClick, 0.5f, 0.9f);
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
        else if (p.menuCursor == 3)
        {
            // Start Battle!
            p.arenaActive = true;
            p.menu = MenuMode::None;
            p.arenaNpcs.clear();
            if (p.arenaBattleType == 1)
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
        if (p.menuCursor == 0) { p.menu = MenuMode::None; }
        else if (p.menuCursor == 1)
        {
            outRequestSave = true;
            p.toastText = "Game Saved to Xbox LocalFolder!";
            p.toastTimer = 3.0f;
            audio.Play(SfxId::CoinReward, 0.6f, 1.0f);
        }
        else if (p.menuCursor == 2)
        {
            outRequestUpdateCheck = true;
            p.toastText = "Checking Wi-Fi Content Manifest...";
            p.toastTimer = 3.0f;
            audio.Play(SfxId::UiClick, 0.6f, 1.1f);
        }
        else if (p.menuCursor == 3)
        {
            inOutDaySpeed = (inOutDaySpeed < 1.5f) ? 6.0f : (inOutDaySpeed < 10.0f ? 20.0f : 1.0f);
            p.toastText = "Day/Night Speed: " + std::to_string(static_cast<int>(inOutDaySpeed)) + "x";
            p.toastTimer = 2.5f;
            audio.Play(SfxId::UiClick, 0.6f, 1.0f);
        }
        else if (p.menuCursor == 4)
        {
            p.menu = MenuMode::Settings;
            p.menuCursor = 0;
            audio.Play(SfxId::UiClick, 0.55f, 1.05f);
        }
        else if (p.menuCursor == 5)
        {
            p.menu = MenuMode::Customize;
            p.menuCursor = 0;
            audio.Play(SfxId::UiClick, 0.55f, 1.1f);
        }
        else if (p.menuCursor == 6)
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
            p.menuCursor = 5;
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
            p.menuCursor = 4;
            audio.Play(SfxId::UiClick, 0.5f, 0.9f);
        }
    }
}

// GTA-style Y button: Mount / Dismount nearest rideable owned dinosaur!
void GameplayState::HandleMountToggle(PlayerState& p, AudioEngine& audio)
{
    if (p.ridingDinoIdx >= 0)
    {
        if (p.isFlying && p.pos.y > 2.5f)
        {
            // Safe auto-glide descent when pressing Y in mid-air
            p.velY = -cfg.flightClimbSpeed * 0.85f;
            p.toastText = "Hold [B] to descend & land safely before dismounting!";
            p.toastTimer = 2.5f;
            return;
        }
        p.ridingDinoIdx = -1;
        p.isFlying = false;
        p.flightRoll = 0.0f;
        p.flightPitch = 0.0f;
        p.pos.x += 2.4f;
        p.toastText = "Dismounted Dinosaur";
        p.toastTimer = 2.0f;
        audio.Play(SfxId::UiClick, 0.5f, 0.9f);
        return;
    }

    int bestIdx = -1;
    float bestDist = 8.5f;
    for (size_t i = 0; i < p.dinos.size(); ++i)
    {
        const auto& d = p.dinos[i];
        if (d.isEgg) continue;
        float dist = physics::Dist2D(p.pos, d.pos);
        if (dist < bestDist) { bestDist = dist; bestIdx = static_cast<int>(i); }
    }
    if (bestIdx < 0)
    {
        p.toastText = "Move closer to a Dinosaur to ride [Y]!";
        p.toastTimer = 2.2f;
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

    switch (p.promptKind)
    {
    case PromptKind::PickupEgg:
        if (p.promptTargetIdx >= 0 && p.promptTargetIdx < static_cast<int>(eggs.size()) && !eggs[p.promptTargetIdx].collected)
        {
            auto& eg = eggs[p.promptTargetIdx];
            eg.collected = true;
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
            p.toastText = "Found " + species[eg.speciesIdx].name + " Egg!";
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
        p.menu = MenuMode::ArenaSetup;
        p.menuCursor = 3; // Pre-select START FIGHT so 1 tap of A starts immediately!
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

void GameplayState::HandleToolOrAttack(PlayerState& p, AudioEngine& audio)
{
    p.attackFlash = 0.25f;

    // Riding a dinosaur -> Dino Roar / Battle Attack
    if (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()))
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
                p.arenaActive = false;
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
            p.arenaActive = false;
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
        for (auto& r : resources)
        {
            if (r.remaining > 0 && r.isMineral == wantMineral && physics::Dist2D(p.pos, r.pos) < 5.5f)
            {
                r.remaining -= 1;
                if (r.remaining <= 0) r.respawnTimer = 45.0f;
                int gain = wantMineral ? p.pickTier : p.axeTier;
                if (wantMineral) { p.minerals += gain; audio.Play(SfxId::MineralStrike, 0.75f, 1.0f); }
                else { p.wood += gain; audio.Play(SfxId::TreeChop, 0.75f, 1.0f); }
                AwardXp(p, 18, audio);
                AdvanceQuest(p, "harvest", gain, audio);
                p.toastText = std::string(wantMineral ? "+" : "+") + std::to_string(gain) + (wantMineral ? " Minerals" : " Wood");
                p.toastTimer = 2.0f;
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
                    wd.tamed = true;
                    p.ropes -= 1;
                    OwnedDino nd;
                    nd.speciesIdx = wd.speciesIdx;
                    nd.stage = 2; // Wild grown dino starts Adult & rideable!
                    nd.xp = 320;
                    nd.pos = wd.pos;
                    nd.maxHp = GetDinoEffectiveMaxHp(nd);
                    nd.hp = nd.maxHp;
                    p.dinos.push_back(nd);
                    p.activeDinoIdx = static_cast<int>(p.dinos.size()) - 1;
                    AwardXp(p, 95, audio);
                    AdvanceQuest(p, "tame_dino", 1, audio);
                    AdvanceCareer(p, "tame_dino", 1, audio);
                    if (species[wd.speciesIdx].isPredator) AdvanceCareer(p, "predator_handle", 1, audio);
                    p.toastText = "Tamed wild " + species[wd.speciesIdx].name + " (Adult)!";
                    p.toastTimer = 4.5f;
                    audio.Play(SfxId::DinoRoar, 0.8f, species[wd.speciesIdx].roarPitch);
                }
                else
                {
                    p.toastText = "Lasso hit " + species[wd.speciesIdx].name + " (55% tamed - throw again!)";
                    p.toastTimer = 2.5f;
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
        // Free-roam combat (RT): weapon-specific range & damage (Sword, Pistol, Shotgun, Rifle, Sniper, Rocket Launcher!)
        float reach = (p.ridingDinoIdx >= 0) ? 8.5f : 5.5f;
        float dmg = (p.ridingDinoIdx >= 0) ? GetDinoEffectiveDamage(p.dinos[p.ridingDinoIdx]) : (32.0f + p.level * 6.0f);
        if (p.ridingDinoIdx < 0)
        {
            switch (p.equippedTool)
            {
            case ToolSlot::Sword:          reach = 5.5f;  dmg = 52.0f + p.level * 7.0f; break;
            case ToolSlot::Pistol:         reach = 26.0f; dmg = 38.0f + p.level * 5.0f; break;
            case ToolSlot::Shotgun:        reach = 13.0f; dmg = 85.0f + p.level * 8.0f; break;
            case ToolSlot::AssaultRifle:   reach = 36.0f; dmg = 48.0f + p.level * 6.0f; break;
            case ToolSlot::SniperRifle:    reach = 85.0f; dmg = 125.0f + p.level * 10.0f; break;
            case ToolSlot::RocketLauncher: reach = 55.0f; dmg = 165.0f + p.level * 12.0f; break;
            default: break;
            }
        }
        // Rocket Launcher splash explosion damages nearby buildings too!
        if (p.ridingDinoIdx < 0 && p.equippedTool == ToolSlot::RocketLauncher)
        {
            XMFLOAT3 blastPos = { p.pos.x + std::sin(p.camYaw) * 14.0f, 0.0f, p.pos.z + std::cos(p.camYaw) * 14.0f };
            XMFLOAT3 nrm = { -std::sin(p.camYaw), 0.0f, -std::cos(p.camYaw) };
            TriggerBuildingImpact(blastPos, nrm, 1.35f, &p, audio);
        }

        // 1. Hit nearby police units (raises wanted level!)
        for (auto& pu : policeUnits)
        {
            if (pu.hp > 0.0f && physics::Dist2D(p.pos, pu.pos) < reach)
            {
                pu.hp -= dmg;
                audio.Play(SfxId::BattleHit, 0.85f, 1.0f);
                AddWantedHeat(p, 0.85f, audio);
                if (pu.hp <= 0.0f)
                {
                    AwardXp(p, 45, audio);
                    p.toastText = pu.isCruiser ? "Disabled Police Cruiser! (+45 XP)" : "Took down Police Officer! (+45 XP)";
                    p.toastTimer = 2.5f;
                }
                return;
            }
        }

        // 2. Free-roam PvP against other players outside Arena (raises wanted level!)
        if (!p.inArenaZone)
        {
            for (int oi = 0; oi < MAX_LOCAL_PLAYERS; ++oi)
            {
                PlayerState& o = players[oi];
                if (&o == &p || o.inArenaZone) continue;
                if (physics::Dist2D(p.pos, o.pos) < reach)
                {
                    o.hp = std::max(10.0f, o.hp - dmg * 0.65f);
                    o.toastText = "Attacked by P" + std::to_string(p.playerIndex + 1) + "!";
                    o.toastTimer = 1.8f;
                    audio.Play(SfxId::BattleHit, 0.8f, 1.05f);
                    AddWantedHeat(p, 1.0f, audio);
                    return;
                }
            }
        }

        // 3. Fighting back against nearby wild predators with RT!
        for (auto& wd : wildDinos)
        {
            if (wd.tamed || wd.respawnTimer > 0.0f) continue;
            if (physics::Dist2D(p.pos, wd.pos) < reach)
            {
                wd.hp -= dmg;
                wd.aggro = true;
                audio.Play(SfxId::BattleHit, 0.85f, 1.0f);
                if (wd.hp <= 0.0f)
                {
                    wd.respawnTimer = 45.0f;
                    wd.aggro = false;
                    p.coins += 65;
                    AwardXp(p, 70, audio);
                    AdvanceCareer(p, "predator_handle", 1, audio);
                    p.toastText = "Calmed wild " + species[wd.speciesIdx].name + "! +65 Coins";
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

    for (size_t i = 0; i < eggs.size(); ++i)
    {
        if (!eggs[i].collected)
            consider(PromptKind::PickupEgg, "[X] Pick up " + species[eggs[i].speciesIdx].name + " Egg", eggs[i].pos, (int)i, 5.5f);
    }
    for (size_t i = 0; i < p.dinos.size(); ++i)
    {
        const auto& d = p.dinos[i];
        if (!d.isEgg)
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
    if (p.inArenaZone && !p.arenaActive && p.promptKind == PromptKind::None)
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
}

void GameplayState::UpdatePlayer(
    int pIdx,
    const PlayerInputState& in,
    float dt,
    float /*totalTime*/,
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
    if (p.attackFlash > 0.0f) p.attackFlash -= dt;
    if (p.dodgeTimer > 0.0f) p.dodgeTimer -= dt;
    if (p.cameraShakeTimer > 0.0f) p.cameraShakeTimer = std::max(0.0f, p.cameraShakeTimer - dt);
    if (p.damageFlashTimer > 0.0f) p.damageFlashTimer = std::max(0.0f, p.damageFlashTimer - dt);
    if (p.arenaPlayerAttackCooldown > 0.0f) p.arenaPlayerAttackCooldown -= dt;

    // 2.5s per-player Death / Busted Respawn Countdown (never pauses other split-screen players!)
    if (p.respawnTimer > 0.0f)
    {
        p.respawnTimer -= dt;
        if (p.respawnTimer <= 0.0f)
        {
            p.respawnTimer = 0.0f;
            p.hp = p.maxHp;
            p.stamina = 100.0f;
            if (p.respawnWasArena)
                p.pos = { arenaCenter.x + arenaRadius + 5.0f, 0.0f, arenaCenter.z };
            else if (p.houseLevel >= 1)
                p.pos = { housePlotPos.x, 0.0f, housePlotPos.z - 6.0f };
            else
                p.pos = { -3.0f + p.playerIndex * 2.5f, 0.0f, 18.0f };
            p.respawnBanner.clear();
        }
        return;
    }

    // GTA / CoD Menu toggles: Menu = Pause, View / D-Pad Left = Full-City Map, D-Pad Up = Inventory, D-Pad Down = Dino Care
    if (p.menu == MenuMode::None)
    {
        if (in.btnMenu) { p.menu = MenuMode::Pause; p.menuCursor = 0; audio.Play(SfxId::UiClick, 0.5f, 1.0f); return; }
        if (in.btnView || in.dpadLeft) { p.menu = MenuMode::WorldMap; p.menuCursor = 0; audio.Play(SfxId::UiClick, 0.5f, 1.05f); return; }
        if (in.dpadUp)  { p.menu = MenuMode::Inventory; p.menuCursor = 0; audio.Play(SfxId::UiClick, 0.5f, 1.0f); return; }
        if (in.dpadDown){ p.menu = MenuMode::DinoCare; p.menuCursor = 0; audio.Play(SfxId::UiClick, 0.5f, 1.0f); return; }
    }
    else
    {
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
    if (in.btnLB) { cycleTool(-1); audio.Play(SfxId::UiClick, 0.45f, 0.95f); }
    if (in.btnRB) { cycleTool(+1); audio.Play(SfxId::UiClick, 0.45f, 1.05f); }

    // Right-stick camera orbit: UN-INVERTED X & Y, crisp CoD/GTA speed (config + Settings scale!)
    float yawSens   = (in.holdLT ? cfg.cameraSensitivityX * 0.58f : cfg.cameraSensitivityX) * userCameraSensMul;
    float pitchSens = (in.holdLT ? cfg.cameraSensitivityY * 0.58f : cfg.cameraSensitivityY) * userCameraSensMul;
    p.camYaw += in.lookX * yawSens * dt;
    p.camPitch = std::clamp(p.camPitch - in.lookY * pitchSens * dt, -0.45f, 1.05f);

    bool ridingFlyer = false;
    if (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()))
    {
        int rSp = std::clamp(p.dinos[p.ridingDinoIdx].speciesIdx, 0, static_cast<int>(species.size()) - 1);
        ridingFlyer = species[rSp].canFly;
    }

    // Compute rooftop/ground support height underneath player (enables landing on skyscrapers!)
    float supportY = 0.0f;
    for (const auto& box : colliders)
    {
        if (p.pos.x >= box.minPt.x - 0.6f && p.pos.x <= box.maxPt.x + 0.6f &&
            p.pos.z >= box.minPt.z - 0.6f && p.pos.z <= box.maxPt.z + 0.6f &&
            box.maxPt.y <= p.pos.y + 0.9f && box.maxPt.y > supportY)
        {
            supportY = box.maxPt.y;
        }
    }

    if (ridingFlyer)
    {
        // Full 3D Pteranodon Flight: A = Flap/Climb, B = Descend/Dive, LS = Aerial Boost!
        if (in.holdA)
        {
            p.isFlying = true;
            p.grounded = false;
            p.velY = std::min(cfg.flightClimbSpeed, p.velY + 28.0f * dt);
            p.flightPitch = std::clamp(p.flightPitch - 1.6f * dt, -0.35f, 0.35f);
        }
        else if (in.holdB)
        {
            p.velY = std::max(-cfg.flightClimbSpeed * 1.25f, p.velY - 32.0f * dt);
            p.flightPitch = std::clamp(p.flightPitch + 1.8f * dt, -0.35f, 0.42f);
        }
        else if (p.isFlying)
        {
            float targetGlide = in.sprinting ? 0.0f : -1.1f;
            p.velY += (targetGlide - p.velY) * std::min(1.0f, 4.0f * dt);
            p.flightPitch *= std::max(0.0f, 1.0f - 5.0f * dt);
        }
        p.pos.y += p.velY * dt;
        if (p.pos.y > cfg.flightMaxAltitude) { p.pos.y = cfg.flightMaxAltitude; p.velY = std::min(0.0f, p.velY); }
        if (p.pos.y <= supportY + 0.02f && !in.holdA)
        {
            p.pos.y = supportY;
            p.velY = 0.0f;
            p.isFlying = false;
            p.grounded = true;
            p.flightRoll = 0.0f;
            p.flightPitch = 0.0f;
        }
        float targetRoll = p.isFlying ? std::clamp(-in.moveX * 0.48f, -0.48f, 0.48f) : 0.0f;
        p.flightRoll += (targetRoll - p.flightRoll) * std::min(1.0f, 7.0f * dt);
    }
    else
    {
        p.isFlying = false;
        p.flightRoll = 0.0f;
        p.flightPitch = 0.0f;

        // Jump on A (GTA / CoD style!)
        if (in.btnA && p.grounded)
        {
            p.velY = (p.ridingDinoIdx >= 0) ? (cfg.jumpSpeed * 1.14f) : cfg.jumpSpeed;
            p.grounded = false;
            audio.Play(SfxId::Footstep, 0.6f, 1.25f);
        }
        if (!p.grounded || p.pos.y > supportY)
        {
            p.velY -= 22.0f * dt;
            p.pos.y += p.velY * dt;
            if (p.pos.y <= supportY)
            {
                p.pos.y = supportY;
                p.velY = 0.0f;
                p.grounded = true;
            }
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
        baseSpeed = cfg.flightSpeed;
    else if (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()))
        baseSpeed = std::max(cfg.dinoRideSpeed * 0.85f, species[p.dinos[p.ridingDinoIdx].speciesIdx].baseSpeed);

    bool canSprint = in.sprinting && p.stamina > 2.0f;
    float sprintMul = p.isFlying ? 1.45f : ((p.ridingDinoIdx >= 0) ? 1.55f : (cfg.sprintSpeed / std::max(cfg.walkSpeed, 1.0f)));
    float speed = canSprint ? (baseSpeed * sprintMul) : baseSpeed;
    if (p.dodgeTimer > 0.0f && !p.isFlying) speed = baseSpeed * 1.95f;

    if (canSprint && p.isMoving) p.stamina = std::max(0.0f, p.stamina - 15.0f * dt);
    else p.stamina = std::min(100.0f, p.stamina + 26.0f * dt);

    // Apply physical recoil from building collisions (decays quickly)
    p.pos.x += p.recoilVelX * dt;
    p.pos.z += p.recoilVelZ * dt;
    float damp = std::max(0.0f, 1.0f - 8.5f * dt);
    p.recoilVelX *= damp;
    p.recoilVelZ *= damp;

    if (p.isMoving)
    {
        float sinY = std::sin(p.camYaw);
        float cosY = std::cos(p.camYaw);
        float dx = sinY * in.moveZ + cosY * in.moveX;
        float dz = cosY * in.moveZ - sinY * in.moveX;
        float len = std::sqrt(dx * dx + dz * dz);
        if (len > 0.001f) { dx /= len; dz /= len; }

        p.pos.x += dx * speed * dt;
        p.pos.z += dz * speed * dt;

        float targetYaw = std::atan2(dx, dz);
        float diff = WrapAngle(targetYaw - p.yaw);
        p.yaw += diff * std::min(1.0f, 13.0f * dt);
        p.animTime += dt * (canSprint ? 1.45f : 1.1f);

        p.footstepTimer -= dt;
        if (p.footstepTimer <= 0.0f && p.grounded)
        {
            p.footstepTimer = canSprint ? 0.24f : 0.36f;
            audio.Play(SfxId::Footstep, 0.35f, canSprint ? 1.18f : 0.96f);
        }
    }
    else
    {
        p.animTime += dt;
    }

    // 3x expanded world bounds (driven by game_config.json!)
    p.pos.x = std::clamp(p.pos.x, -cfg.cityGridHalfExtent, cfg.cityGridHalfExtent);
    p.pos.z = std::clamp(p.pos.z, -cfg.cityGridHalfExtent, cfg.cityGridHalfExtent);

    // Solid building collision using real dinosaur body radius when riding!
    float colRad = 0.65f;
    if (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()))
    {
        const auto& rd = p.dinos[p.ridingDinoIdx];
        colRad = GetDinoBodyRadius(rd.speciesIdx, rd.stage);
    }
    // 3D Building Collision: collide only with buildings taller than current altitude so flyers soar over skyscrapers!
    XMFLOAT3 beforeCol = p.pos;
    if (p.pos.y <= 0.5f)
    {
        physics::ResolveCircleVsAABBs(p.pos, colRad, colliders);
    }
    else
    {
        for (const auto& box : colliders)
        {
            if (p.pos.y >= box.maxPt.y - 0.35f) continue; // flying above this roof!
            float cx = std::clamp(p.pos.x, box.minPt.x, box.maxPt.x);
            float cz = std::clamp(p.pos.z, box.minPt.z, box.maxPt.z);
            float dx = p.pos.x - cx;
            float dz = p.pos.z - cz;
            float d2 = dx * dx + dz * dz;
            if (d2 < colRad * colRad)
            {
                if (d2 > 1e-6f)
                {
                    float d = std::sqrt(d2);
                    p.pos.x = cx + (dx / d) * colRad;
                    p.pos.z = cz + (dz / d) * colRad;
                }
                else
                {
                    // Airborne flyer whose center is inside the building footprint: eject outward horizontally along the nearest face.
                    float left  = p.pos.x - box.minPt.x;
                    float right = box.maxPt.x - p.pos.x;
                    float back  = p.pos.z - box.minPt.z;
                    float front = box.maxPt.z - p.pos.z;
                    float m = std::min(std::min(left, right), std::min(back, front));
                    if (m == left)       p.pos.x = box.minPt.x - colRad;
                    else if (m == right) p.pos.x = box.maxPt.x + colRad;
                    else if (m == back)  p.pos.z = box.minPt.z - colRad;
                    else                 p.pos.z = box.maxPt.z + colRad;
                }
            }
        }
    }
    float pushX = p.pos.x - beforeCol.x;
    float pushZ = p.pos.z - beforeCol.z;
    float pushLen = std::sqrt(pushX * pushX + pushZ * pushZ);

    // Charging/sprinting dinosaur slams into building -> flying debris, cracked wall, SFX, camera shake & recoil!
    if (p.ridingDinoIdx >= 0 && pushLen > 0.05f && p.isMoving && (canSprint || p.dodgeTimer > 0.0f || colRad >= 1.6f) && p.cameraShakeTimer <= 0.05f)
    {
        XMFLOAT3 nrm = { pushX / pushLen, 0.0f, pushZ / pushLen };
        XMFLOAT3 hitPt = { p.pos.x - nrm.x * colRad, 0.0f, p.pos.z - nrm.z * colRad };
        TriggerBuildingImpact(hitPt, nrm, canSprint ? 1.15f : 0.85f, &p, audio);
    }

    // Update owned dinosaurs (hatching, slow hunger/rest drain, calm owner-only follow)
    for (size_t i = 0; i < p.dinos.size(); ++i)
    {
        auto& d = p.dinos[i];
        d.animTime += dt;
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
        // Very slow hunger/rest drain
        d.hunger = std::max(0.0f, d.hunger - 0.18f * dt);
        d.rest = std::max(0.0f, d.rest - 0.12f * dt);

        if (static_cast<int>(i) == p.ridingDinoIdx)
        {
            d.pos = p.pos;
            d.yaw = p.yaw;
        }
        else if (d.following)
        {
            float dist = physics::Dist2D(d.pos, p.pos);
            float followDist = 5.0f + static_cast<float>(i) * 2.2f;
            if (dist > followDist)
            {
                float dx = (p.pos.x - d.pos.x) / dist;
                float dz = (p.pos.z - d.pos.z) / dist;
                float moveStep = std::min(dist - followDist, species[d.speciesIdx].baseSpeed * 0.85f * dt);
                d.pos.x += dx * moveStep;
                d.pos.z += dz * moveStep;
                d.yaw = std::atan2(dx, dz);
                physics::ResolveCircleVsAABBs(d.pos, GetDinoBodyRadius(d.speciesIdx, d.stage), colliders);
            }
        }
    }

    // Check Battle Arena entry (ONLY affects THIS player — never activates for players outside!)
    bool nowInArena = (physics::Dist2D(p.pos, arenaCenter) < arenaRadius - 2.0f);
    if (nowInArena && !p.inArenaZone)
    {
        p.inArenaZone = true;
        p.menu = MenuMode::ArenaSetup;
        p.menuCursor = 3; // Pre-select START FIGHT so 1 tap of A starts fighting immediately!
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
        if (p.menu == MenuMode::ArenaSetup)
        {
            p.menu = MenuMode::None; // walked out of the ring: close Battle Setup for this player only
            p.menuCursor = 0;
        }
    }

    // Active Arena NPC combat AI (supports 1..6 simultaneous NPC fighters!)
    if (p.arenaActive && p.arenaBattleType != 1)
    {
        for (auto& nf : p.arenaNpcs)
        {
            if (nf.hp <= 0.0f) continue;
            nf.animTime += dt * 1.2f;
            float dToP = physics::Dist2D(nf.pos, p.pos);
            if (dToP > 4.0f)
            {
                float dx = (p.pos.x - nf.pos.x) / dToP;
                float dz = (p.pos.z - nf.pos.z) / dToP;
                nf.pos.x += dx * 5.2f * dt;
                nf.pos.z += dz * 5.2f * dt;
                nf.yaw = std::atan2(dx, dz);
            }
            nf.attackTimer -= dt;
            if (nf.attackTimer <= 0.0f && dToP < 6.2f)
            {
                nf.attackTimer = 2.1f;
                float npcDmg = 12.0f;
                if (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()))
                {
                    auto& rd = p.dinos[p.ridingDinoIdx];
                    rd.hp = std::max(1.0f, rd.hp - npcDmg);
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
    float camDist = in.holdLT ? 3.2f : 6.2f;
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

    // Optional Career Mission proximity trigger (walk/ride into gold marker anytime, never forced!)
    if (!careerActive && careerChapter >= 0 && careerChapter < static_cast<int>(careerChapters.size()))
    {
        const auto& ch = careerChapters[careerChapter];
        if (physics::Dist2D(p.pos, ch.markerPos) < 6.0f)
        {
            careerActive = true;
            p.toastText = ch.title + ": " + ch.objective;
            p.toastTimer = 5.5f;
            audio.Play(SfxId::CoinReward, 0.6f, 1.05f);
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
    if (in.btnX) HandleContextAction(p, audio);
    if (in.btnRTClick) HandleToolOrAttack(p, audio);
}
