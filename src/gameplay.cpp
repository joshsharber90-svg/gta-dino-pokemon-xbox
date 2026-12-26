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
        cfg.walkSpeed          = std::clamp(root.Get("walkSpeed").AsFloat(4.8f), 2.0f, 30.0f);
        cfg.sprintSpeed        = std::clamp(root.Get("sprintSpeed").AsFloat(7.8f), 4.0f, 45.0f);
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
        cfg.playerXpRate       = std::clamp(root.Get("playerXpRate").AsFloat(0.30f), 0.05f, 2.0f);
        cfg.wantedDecaySeconds    = std::clamp(root.Get("wantedDecaySeconds").AsFloat(20.0f), 5.0f, 60.0f);
        cfg.wantedHeatDecayPerSec = std::clamp(root.Get("wantedHeatDecayPerSec").AsFloat(4.5f), 1.0f, 25.0f);
        cfg.wantedStar1Heat       = std::clamp(root.Get("wantedStar1Heat").AsFloat(90.0f), 30.0f, 200.0f);
        cfg.wantedStar2Heat       = std::clamp(root.Get("wantedStar2Heat").AsFloat(185.0f), 80.0f, 300.0f);
        cfg.wantedStar3Heat       = std::clamp(root.Get("wantedStar3Heat").AsFloat(285.0f), 140.0f, 400.0f);
        cfg.wantedStar4Heat       = std::clamp(root.Get("wantedStar4Heat").AsFloat(385.0f), 200.0f, 460.0f);
        cfg.wantedStar5Heat       = std::clamp(root.Get("wantedStar5Heat").AsFloat(470.0f), 260.0f, 550.0f);
        cfg.policeChaseSpeed      = std::clamp(root.Get("policeChaseSpeed").AsFloat(11.5f), 5.0f, 25.0f);
        cfg.policeMaxUnits        = std::clamp(root.Get("policeMaxUnits").AsInt(8), 1, 14);
        cfg.policeBustedFine      = std::clamp(root.Get("policeBustedFine").AsInt(40), 0, 200);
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
                else if (cd.targetType == "arena_win") cd.markerPos = arenaCenter;
                else if (cd.targetType == "ride_dino") cd.markerPos = devonTowerPos;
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

void GameplayState::InitNewGame(int activePlayers)
{
    if (shops.size() >= 4)
    {
        shops[0].worldPos = {   10.0f, 0.0f, -385.0f }; // Dino Mart (Automobile Alley)
        shops[1].worldPos = {  215.0f, 0.0f,  -85.0f }; // Armor Forge (Bricktown)
        shops[2].worldPos = {   58.0f, 0.0f, -135.0f }; // Tool Shop (Downtown OKC)
        shops[3].worldPos = {   24.0f, 0.0f,  -55.0f }; // City Armory (Near Paycom Center)
    }

    for (int i = 0; i < MAX_LOCAL_PLAYERS; ++i)
    {
        PlayerState& p = players[i];
        p = PlayerState{};
        p.playerIndex = i;
        p.pos = { -6.0f + i * 4.0f, 0.0f, -136.0f };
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

    // ~42 hidden realistic speckled dinosaur egg nests across OKC (~1 every 2 city blocks)
    // Tucked into alleys, park trees, Bricktown Canal banks, and South OKC near 807 SE 83rd St (no radar spoilers!)
    eggs.clear();
    const XMFLOAT2 okcEggSpots[] = {
        { -295.0f, -140.0f }, { -318.0f, -172.0f }, { -260.0f, -265.0f }, { -345.0f, -290.0f },
        { -185.0f,  125.0f }, { -215.0f,  165.0f }, { -160.0f,  215.0f }, { -270.0f,   85.0f },
        {  255.0f,  -45.0f }, {  292.0f,  -95.0f }, {  240.0f, -155.0f }, {  315.0f,  -15.0f },
        {  268.0f,   65.0f }, {  340.0f, -175.0f }, {   18.0f, -405.0f }, {  -48.0f, -385.0f },
        {   82.0f, -370.0f }, { -125.0f, -350.0f }, { -195.0f, -375.0f }, { -365.0f, -110.0f },
        { -380.0f,   15.0f }, { -340.0f,  180.0f }, { -295.0f,  295.0f }, { -175.0f,  345.0f },
        {  -85.0f,  260.0f }, {  -20.0f,  195.0f }, {   95.0f,  165.0f }, {  175.0f,  110.0f },
        {  210.0f,  235.0f }, {  135.0f,  295.0f }, {   62.0f,  362.0f }, {   12.0f,  405.0f },
        {  -65.0f,  380.0f }, {  148.0f,  390.0f }, {  295.0f,  290.0f }, {  365.0f,  165.0f },
        {  375.0f, -265.0f }, {  215.0f, -295.0f }, {  115.0f, -235.0f }, {  -62.0f, -210.0f },
        { -145.0f,  -65.0f }, {   78.0f,  -35.0f }
    };
    int spCount = std::max(1, static_cast<int>(species.size()));
    for (size_t ei = 0; ei < sizeof(okcEggSpots) / sizeof(okcEggSpots[0]); ++ei)
    {
        int spIdx = static_cast<int>((ei * 3 + 1) % spCount);
        if (ei == 1 || ei == 19 || ei == 30) spIdx = 5 % spCount; // Pteranodon nests!
        eggs.push_back({ spIdx, { okcEggSpots[ei].x, 0.0f, okcEggSpots[ei].y }, false });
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
            if (ped.hp <= 0.0f)
            {
                ped.state = PedState::KnockedOut;
                ped.koTimer = 18.0f;
                cashPickups.push_back({ { ped.pos.x, 0.2f, ped.pos.z }, 15, false, false });
                if (owner && !owner->inArenaZone) AddWantedHeat(*owner, 55.0f, audio);
            }
            else
            {
                ped.state = PedState::Flee;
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
        }
    }
    for (auto& wd : wildDinos)
    {
        if (wd.tamed || wd.respawnTimer > 0.0f) continue;
        float d = physics::Dist2D(wd.pos, pos);
        if (d < blastR)
        {
            wd.hp -= 160.0f * (1.0f - (d / blastR) * 0.6f);
            wd.aggro = true;
            if (wd.hp <= 0.0f) { wd.respawnTimer = 45.0f; wd.aggro = false; }
        }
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
        ch.size = ch.isGlass ? (0.14f + randF() * 0.14f) : (0.22f + randF() * 0.28f);
        ch.life = 14.0f + randF() * 8.0f;
        ch.settled = false;
        debris.push_back(ch);
    }

    for (auto& ds : damageSites)
    {
        if (physics::Dist2D(ds.pos, impactPos) < 5.5f)
        {
            ds.damage = std::min(3.0f, ds.damage + 0.75f * intensity);
            ds.breachW = std::min(5.6f, ds.breachW + 0.55f);
            ds.breachH = std::min(4.8f, ds.breachH + 0.45f);
            ds.age = std::min(ds.age, cfg.crewArrivalSeconds * 0.5f);
            return;
        }
    }
    if (damageSites.size() >= 18) damageSites.erase(damageSites.begin());
    BuildingDamageSite site;
    site.pos = { impactPos.x, 0.0f, impactPos.z };
    site.normal = pushNormal;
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
    if (targetType == "arena_win")
        return "HOW TO: Ride your best dino into Paycom Center & fight with [RT] (stay mounted!)";
    return "";
}

void GameplayState::EnsureEggsOutsideColliders(const std::vector<AABB>& colliders)
{
    for (auto& e : eggs)
        physics::ResolveCircleVsAABBs(e.pos, 1.35f, colliders);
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
            p.cutsceneBeats.push_back({ "MAYA VANCE", "OKC CRISIS COORDINATOR", "Bio-cargo train derailed by Bricktown Canal! Prehistoric specimens are loose downtown.", { 6.5f, 3.8f, 8.5f }, focus });
            p.cutsceneBeats.push_back({ "MAYA VANCE", "OKC CRISIS COORDINATOR", "That orphaned baby Brachiosaurus bonded with you. Open Dino Care (D-Pad Down) to feed & pet it!", { -5.5f, 2.8f, 7.0f }, focus });
            break;
        case 1:
            p.cutsceneBeats.push_back({ "RAY DAWSON", "SHOP FOREMAN - WD DISTRIBUTING", "Hey, Ray Dawson down at 807 SE 83rd St! Got heavy containment gear and shop supplies ready for you.", { 7.5f, 4.2f, 9.0f }, focus });
            p.cutsceneBeats.push_back({ "RAY DAWSON", "SHOP FOREMAN - WD DISTRIBUTING", "Head south to South OKC and pull into the WD Distributing service yard.", { -6.0f, 3.4f, 8.0f }, wdShopPos });
            break;
        case 2:
            p.cutsceneBeats.push_back({ "MAYA VANCE", "OKC CRISIS COORDINATOR", "Rogue wild dinosaurs are stampeding near Devon Tower and Myriad Botanical Gardens!", { 7.0f, 4.5f, 9.5f }, devonTowerPos });
            p.cutsceneBeats.push_back({ "MAYA VANCE", "OKC CRISIS COORDINATOR", "Equip your Taming Rope (LB/RB), aim with LT, and lasso one before it wrecks Sheridan Ave!", { -5.5f, 3.0f, 7.5f }, focus });
            break;
        case 3:
            p.cutsceneBeats.push_back({ "VICTOR 'VIPER' CRANE", "RED RIVER SYNDICATE LEADER", "Nice dinosaur, rookie. Too bad my crew just pinned the Bricktown heist on you with OKC PD.", { 6.0f, 3.5f, 8.0f }, focus });
            p.cutsceneBeats.push_back({ "MAYA VANCE", "OKC CRISIS COORDINATOR", "Viper Crane's smuggling ring set you up! Gear up at City Armory and shake the police pursuit!", { -6.5f, 3.6f, 8.0f }, autoAlleyPos });
            break;
        case 4:
            p.cutsceneBeats.push_back({ "RAY DAWSON", "SHOP FOREMAN - WD DISTRIBUTING", "We traced Crane's signal straight across the skyline from Scissortail Park to Devon Tower.", { 8.0f, 5.5f, 10.5f }, devonTowerPos });
            p.cutsceneBeats.push_back({ "RAY DAWSON", "SHOP FOREMAN - WD DISTRIBUTING", "Mount your dinosaur (Y) and scout the Devon Tower perimeter before Crane locks down Paycom!", { -6.0f, 4.0f, 8.5f }, focus });
            break;
        default:
            p.cutsceneBeats.push_back({ "VICTOR 'VIPER' CRANE", "RED RIVER SYNDICATE LEADER", "Welcome to Paycom Center! Let's see if your dinosaur survives my Syndicate Champions!", { 9.0f, 5.5f, 11.0f }, arenaCenter });
            p.cutsceneBeats.push_back({ "MAYA VANCE", "OKC CRISIS COORDINATOR", "Stay mounted until your dino can't fight anymore — win this ring and Oklahoma City is ours!", { -6.0f, 3.5f, 8.5f }, focus });
            break;
        }
    }
    else
    {
        switch (chapterIdx)
        {
        case 0:
            p.cutsceneBeats.push_back({ "MAYA VANCE", "OKC CRISIS COORDINATOR", "Great work! Your Brachiosaurus trusts you now. Ray Dawson at 807 SE 83rd St just radioed in.", { 5.5f, 3.0f, 7.5f }, focus });
            break;
        case 1:
            p.cutsceneBeats.push_back({ "RAY DAWSON", "SHOP FOREMAN - WD DISTRIBUTING", "Welcome to WD Distributing! Grab the heavy containment kit — Maya needs you back downtown.", { 6.5f, 3.2f, 8.0f }, wdShopPos });
            break;
        case 2:
            p.cutsceneBeats.push_back({ "MAYA VANCE", "OKC CRISIS COORDINATOR", "Incredible lasso work! That wild dino is officially part of your pack.", { 6.0f, 3.4f, 8.0f }, focus });
            break;
        case 3:
            p.cutsceneBeats.push_back({ "MAYA VANCE", "OKC CRISIS COORDINATOR", "Clean getaway! OKC PD dropped the warrant — now we take the fight to Viper Crane.", { 6.5f, 3.4f, 8.0f }, focus });
            break;
        case 4:
            p.cutsceneBeats.push_back({ "RAY DAWSON", "SHOP FOREMAN - WD DISTRIBUTING", "Devon Tower recon complete! Viper Crane is waiting inside Paycom Center. Finish this!", { 7.5f, 4.5f, 9.5f }, arenaCenter });
            break;
        default:
            p.cutsceneBeats.push_back({ "MAYA VANCE", "OKC CRISIS COORDINATOR", "You did it! Viper Crane's Syndicate is finished — you are the Champion of Oklahoma City!", { 8.5f, 5.0f, 10.5f }, arenaCenter });
            p.cutsceneBeats.push_back({ "RAY DAWSON", "SHOP FOREMAN - WD DISTRIBUTING", "From Bricktown to 807 SE 83rd St to Paycom Center — OKC is proud of you, legend!", { -7.0f, 4.0f, 9.0f }, focus });
            break;
        }
    }
    audio.Play(SfxId::UiClick, 0.65f, 1.05f);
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
    if (p.inArenaZone || p.arenaActive) return;
    p.wantedHeat = std::clamp(p.wantedHeat + heat, 0.0f, 500.0f);
    p.wantedDecayTimer = 0.0f;
    int newStars = ComputeStarsFromHeat(p.wantedHeat);
    if (newStars > p.wantedStars)
    {
        p.wantedStars = newStars;
        p.toastText = (p.wantedStars == 1)
            ? "WANTED 1 STAR! POLICE RESPONDING TO ARREST!"
            : ("WANTED " + std::to_string(p.wantedStars) + " STARS! ARMED POLICE IN PURSUIT!");
        p.toastTimer = 3.5f;
        audio.Play(SfxId::PoliceSiren, 0.72f, 1.0f + p.wantedStars * 0.04f);
    }
}

void GameplayState::InitPedestrians()
{
    pedestrians.clear();
    static const XMFLOAT2 kDistricts[] = {
        {    0.0f, -140.0f }, // Downtown OKC Plaza
        { -145.0f, -240.0f }, // BOK Park Plaza / Robinson Ave
        { -295.0f, -155.0f }, // Myriad Botanical Gardens
        {  -45.0f,   45.0f }, // Paycom Center Plaza
        { -195.0f,  140.0f }, // Scissortail Park
        {  230.0f,  -60.0f }, // Bricktown
        {   10.0f, -385.0f }, // Automobile Alley
        {   40.0f,  375.0f }, // 807 SE 83rd St (WD Distributing)
    };
    const int nPeds = std::clamp(cfg.pedestrianCount, 24, 96);
    for (int i = 0; i < nPeds; ++i)
    {
        const XMFLOAT2& dc = kDistricts[i % 8];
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

void GameplayState::AdvanceCareer(PlayerState& p, const std::string& targetType, int delta, AudioEngine& audio)
{
    if (careerChapter < 0 || careerChapter >= static_cast<int>(careerChapters.size())) return;
    const auto& ch = careerChapters[careerChapter];
    bool match = (ch.targetType == targetType) ||
                 (ch.targetType == "care_dino" && targetType == "care_or_ride");
    if (!match) return;

    careerActive = true;
    careerProgress += delta;
    if (careerProgress >= ch.targetCount)
    {
        int finishedCh = careerChapter;
        p.coins += ch.rewardCoins;
        AwardXp(p, ch.rewardXp, audio);
        p.toastText = "CHAPTER COMPLETE: " + ch.title + " (+" + std::to_string(ch.rewardCoins) + "C)";
        p.toastTimer = 5.5f;
        audio.Play(SfxId::CoinReward, 0.9f, 1.12f);
        careerChapter += 1;
        careerActive = false;
        careerProgress = 0;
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
                wd.yaw = std::atan2(dx, dz);
                wd.moveSpeed = roamSpeed;
                wd.animTime += step / GetDinoStrideLength(wd.speciesIdx, 2);
            }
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

    // 2. Falling masonry/glass debris settles cleanly into wall-base rubble (no flying boxes)
    for (size_t i = 0; i < debris.size(); )
    {
        auto& ch = debris[i];
        ch.life -= dt;
        if (ch.life <= 0.0f) { debris.erase(debris.begin() + i); continue; }
        if (!ch.settled)
        {
            ch.vel.y -= 22.0f * dt;
            ch.pos.x += ch.vel.x * dt;
            ch.pos.y += ch.vel.y * dt;
            ch.pos.z += ch.vel.z * dt;
            ch.rot += 2.2f * dt;
            float restY = ch.size * 0.38f;
            if (ch.pos.y <= restY)
            {
                ch.pos.y = restY;
                ch.vel = { 0.0f, 0.0f, 0.0f };
                ch.settled = true;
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
        }
    }

    for (int pi = 0; pi < activePlayers; ++pi)
    {
        if (players[pi].wantedStars == 0 && players[pi].wantedHeat > 0.0f)
            players[pi].wantedHeat = std::max(0.0f, players[pi].wantedHeat - cfg.wantedHeatDecayPerSec * dt);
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
        if (pu.muzzleFlashTimer > 0.0f) pu.muzzleFlashTimer -= dt;
        if (pu.hitFlashTimer > 0.0f) pu.hitFlashTimer -= dt;

        float dx = tp.pos.x - pu.pos.x;
        float dz = tp.pos.z - pu.pos.z;
        float dist = std::sqrt(dx * dx + dz * dz);
        float stopDist = pu.isCruiser ? 8.5f : (tp.wantedStars >= 2 ? 14.0f : 2.6f);
        pu.moveSpeed = 0.0f;
        if (dist > stopDist)
        {
            float spd = pu.isCruiser ? (20.0f + tp.wantedStars * 0.65f) : std::min(7.6f, cfg.policeChaseSpeed * (0.95f + tp.wantedStars * 0.03f));
            float step = std::min(dist - stopDist, spd * dt);
            pu.pos.x += (dx / dist) * step;
            pu.pos.z += (dz / dist) * step;
            pu.yaw = std::atan2(dx, dz);
            pu.moveSpeed = spd;
            pu.animTime += step / 1.55f;
        }
        else
        {
            pu.yaw = std::atan2(dx, dz);
        }
        physics::ResolveCircleVsAABBs(pu.pos, pu.isCruiser ? 1.95f : 0.7f, colliders);

        if (tp.wantedStars == 1 && !pu.isCruiser && dist < 4.0f && tp.pos.y < 3.0f)
        {
            pu.isAiming = false;
            tp.bustProgress = std::min(1.0f, tp.bustProgress + dt * 0.42f);
            if (tp.bustProgress >= 1.0f)
            {
                tp.bustProgress = 0.0f;
                TriggerPlayerDown(tp, "BUSTED BY OKC POLICE! (-" + std::to_string(cfg.policeBustedFine) + "C)", true, audio);
            }
        }
        else if (tp.wantedStars >= 2 && dist < (pu.isCruiser ? 26.0f : 28.0f) && tp.pos.y < 14.0f)
        {
            pu.isAiming = true;
            if (pu.attackCooldown <= 0.0f)
            {
                pu.attackCooldown = std::max(0.55f, 1.45f - tp.wantedStars * 0.16f);
                pu.muzzleFlashTimer = 0.08f;
                XMFLOAT3 mPos = { pu.pos.x + std::sin(pu.yaw) * 0.9f, 1.45f, pu.pos.z + std::cos(pu.yaw) * 0.9f };
                muzzleFlashes.push_back({ mPos, 0.36f, 0.07f });
                float dirX = dx / std::max(dist, 0.1f);
                float dirZ = dz / std::max(dist, 0.1f);
                bulletTracers.push_back({ mPos, { dirX * 85.0f, 0.0f, dirZ * 85.0f }, 0.35f, 2.6f, false, true, -1, { 1.0f, 0.65f, 0.25f, 1.0f } });
                audio.Play(SfxId::GunPistol, 0.55f, 1.08f);

                float dmg = (pu.isCruiser ? 9.0f : 7.0f) + tp.wantedStars * 1.8f;
                if (tp.ridingDinoIdx >= 0 && tp.ridingDinoIdx < static_cast<int>(tp.dinos.size()))
                {
                    auto& rd = tp.dinos[tp.ridingDinoIdx];
                    rd.hp = std::max(1.0f, rd.hp - dmg * 0.6f);
                    rd.hitFlashTimer = 0.2f;
                }
                tp.hp -= dmg * (tp.ridingDinoIdx >= 0 ? 0.45f : 1.0f);
                tp.damageFlashTimer = 0.45f;
                tp.cameraShakeTimer = std::max(tp.cameraShakeTimer, 0.12f);
                SpawnBloodBurst(tp.pos, 5);
                if (tp.hp <= 0.0f)
                    TriggerPlayerDown(tp, "WASTED BY OKC POLICE! RESPAWNING...", true, audio);
            }
        }
        else
        {
            pu.isAiming = false;
        }
        ++i;
    }

    // 4b. GTA 5 Pedestrian AI (walk, panic flee, tough fight-back, KO + coin drops, ground-stride sync)
    for (auto& ped : pedestrians)
    {
        if (ped.hitFlashTimer > 0.0f) ped.hitFlashTimer -= dt;
        if (ped.attackCooldown > 0.0f) ped.attackCooldown -= dt;
        if (ped.state == PedState::KnockedOut)
        {
            ped.moveSpeed = 0.0f;
            ped.koTimer -= dt;
            if (ped.koTimer <= 0.0f) { ped.state = PedState::Walk; ped.hp = ped.maxHp; }
            continue;
        }
        ped.pos.x += ped.velX * dt;
        ped.pos.z += ped.velZ * dt;
        float damp = std::max(0.0f, 1.0f - 7.5f * dt);
        ped.velX *= damp;
        ped.velZ *= damp;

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
                ped.pos.x += (dx / d) * spd * dt;
                ped.pos.z += (dz / d) * spd * dt;
                ped.yaw = std::atan2(dx, dz);
                ped.moveSpeed = spd;
                ped.animTime += (spd * dt) / 1.45f;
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
                ped.animTime += (spd * dt) / 1.45f;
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
                float step = std::min(d, ped.speed * dt);
                ped.pos.x += (dx / d) * step;
                ped.pos.z += (dz / d) * step;
                ped.yaw = std::atan2(dx, dz);
                ped.moveSpeed = ped.speed;
                ped.animTime += step / 1.35f;
            }
        }
        physics::ResolveCircleVsAABBs(ped.pos, 0.55f, colliders);
    }

    // 4c. Size- & Speed-Proportional Dinosaur Trampling
    auto applyTrample = [&](const XMFLOAT3& dPos, float dRad, float dHeight, float dSpeed, int ownerPlayerIdx) {
        if (dSpeed < 2.2f) return;
        float trampleDmg = std::clamp((dHeight / 3.0f) * (dSpeed / 5.0f) * 18.0f, 8.0f, 95.0f);
        float hitRad = dRad + 0.85f;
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
                    AddWantedHeat(players[ownerPlayerIdx], 55.0f, audio);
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
                for (const auto& pu : policeUnits)
                    if (pu.hp > 0.0f && physics::Dist2D(nextPos, pu.pos) < 2.4f) { hit = true; break; }
                for (const auto& wd : wildDinos)
                    if (!wd.tamed && wd.respawnTimer <= 0.0f && physics::Dist2D(nextPos, wd.pos) < 3.0f) { hit = true; break; }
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
    for (size_t i = 0; i < dustPlumes.size(); )
    {
        auto& dp = dustPlumes[i];
        dp.life -= dt;
        if (dp.life <= 0.0f) { dustPlumes.erase(dustPlumes.begin() + i); continue; }
        dp.pos.x += dp.vel.x * dt;
        dp.pos.y += dp.vel.y * dt;
        dp.pos.z += dp.vel.z * dt;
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
        if (p.menu == MenuMode::Inventory && p.menuCursor < itemCount - 1)
            return; // only close on [CLOSE INVENTORY] row or B button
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
        if (p.arenaActive && p.ridingDinoIdx < static_cast<int>(p.dinos.size()) && p.dinos[p.ridingDinoIdx].hp > 0.0f)
        {
            p.toastText = "PAYCOM ARENA RULE: Stay mounted until your dino falls!";
            p.toastTimer = 2.6f;
            audio.Play(SfxId::UiClick, 0.5f, 0.7f);
            return;
        }
        if (p.isFlying && p.pos.y > 2.5f)
        {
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
            float muzzleY = p.pos.y + (p.ridingDinoIdx >= 0 ? (GetDinoEffectiveHeight(p.dinos[p.ridingDinoIdx]) * 0.72f + 1.2f) : 1.45f);
            float dirX = std::sin(p.camYaw) * std::cos(p.camPitch);
            float dirY = -std::sin(p.camPitch) * 0.55f;
            float dirZ = std::cos(p.camYaw) * std::cos(p.camPitch);
            XMFLOAT3 mPos = { p.pos.x + dirX * 1.15f, muzzleY, p.pos.z + dirZ * 1.15f };
            muzzleFlashes.push_back({ mPos, (p.equippedTool == ToolSlot::Shotgun || p.equippedTool == ToolSlot::RocketLauncher) ? 0.65f : 0.42f, 0.07f });

            if (p.equippedTool == ToolSlot::RocketLauncher)
            {
                p.weaponFireCooldown = 0.85f;
                p.cameraShakeTimer = std::max(p.cameraShakeTimer, 0.25f);
                // RPG backblast dust behind shooter + 3D flying smoking rocket!
                SpawnDustBurst({ p.pos.x - dirX * 1.2f, muzzleY, p.pos.z - dirZ * 1.2f }, { -dirX, 0.2f, -dirZ }, 6);
                bulletTracers.push_back({ mPos, { dirX * 42.0f, dirY * 42.0f, dirZ * 42.0f }, 2.6f, 1.6f, true, false, p.playerIndex, { 1.0f, 0.45f, 0.12f, 1.0f } });
                audio.Play(SfxId::RocketLaunch, 0.88f, 1.0f);
                if (p.magAmmo[magIdx] == 0) { p.reloadDuration = GetWeaponReloadTime(p.equippedTool); p.reloadTimer = p.reloadDuration; p.reloadWeaponIdx = magIdx; }
                return;
            }
            else
            {
                SfxId sfx = SfxId::GunPistol;
                if (p.equippedTool == ToolSlot::Shotgun) { sfx = SfxId::GunShotgun; p.weaponFireCooldown = 0.55f; }
                else if (p.equippedTool == ToolSlot::AssaultRifle) { sfx = SfxId::GunRifle; p.weaponFireCooldown = 0.13f; }
                else if (p.equippedTool == ToolSlot::SniperRifle) { sfx = SfxId::GunSniper; p.weaponFireCooldown = 0.72f; }
                else { p.weaponFireCooldown = 0.22f; }
                audio.Play(sfx, 0.78f, 1.0f);
                bulletTracers.push_back({ mPos, { dirX * 110.0f, dirY * 110.0f, dirZ * 110.0f }, 0.32f, 3.2f, false, false, p.playerIndex, { 1.0f, 0.92f, 0.42f, 1.0f } });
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
            audio.Play(SfxId::MeleeSwing, 0.75f, 1.0f);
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

        // 1. Hit nearby police units (gradual heat!)
        for (auto& pu : policeUnits)
        {
            if (pu.hp > 0.0f && physics::Dist2D(p.pos, pu.pos) < reach)
            {
                pu.hp -= dmg;
                pu.hitFlashTimer = 0.25f;
                SpawnBloodBurst(pu.pos, 6);
                audio.Play(SfxId::BattleHit, 0.85f, 1.0f);
                AddWantedHeat(p, 55.0f, audio);
                if (pu.hp <= 0.0f)
                {
                    AwardXp(p, 45, audio);
                    p.toastText = pu.isCruiser ? "Disabled Police Cruiser! (+45 XP)" : "Took down Police Officer! (+45 XP)";
                    p.toastTimer = 2.5f;
                }
                return;
            }
        }

        // 1b. GTA 5 Pedestrian combat (hit reactions, flee vs fight-back, KO + coin drops!)
        for (auto& ped : pedestrians)
        {
            if (ped.state == PedState::KnockedOut) continue;
            if (physics::Dist2D(p.pos, ped.pos) < reach)
            {
                ped.hp -= dmg;
                ped.hitFlashTimer = 0.35f;
                ped.targetPlayerIdx = p.playerIndex;
                float dx = ped.pos.x - p.pos.x;
                float dz = ped.pos.z - p.pos.z;
                float dl = std::max(0.1f, std::sqrt(dx * dx + dz * dz));
                ped.velX = (dx / dl) * 7.5f;
                ped.velZ = (dz / dl) * 7.5f;
                SpawnBloodBurst(ped.pos, 6);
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
    if (p.weaponFireCooldown > 0.0f) p.weaponFireCooldown = std::max(0.0f, p.weaponFireCooldown - dt);
    if (p.weaponRecoil > 0.0f) p.weaponRecoil = std::max(0.0f, p.weaponRecoil - 6.5f * dt);
    if (p.careActionTimer > 0.0f) p.careActionTimer = std::max(0.0f, p.careActionTimer - dt);
    if (p.howToTipTimer > 0.0f) p.howToTipTimer = std::max(0.0f, p.howToTipTimer - dt);
    if (p.menuNavCooldown > 0.0f) p.menuNavCooldown = std::max(0.0f, p.menuNavCooldown - dt);
    p.isAiming = in.holdLT;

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
        if (in.dpadUp)  { p.menu = MenuMode::Inventory; p.menuCursor = 0; p.menuScroll = 0; audio.Play(SfxId::UiClick, 0.5f, 1.0f); return; }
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
    float yawSens   = (in.holdLT ? cfg.cameraSensitivityX * 0.58f : cfg.cameraSensitivityX) * userCameraSensMul;
    float pitchSens = (in.holdLT ? cfg.cameraSensitivityY * 0.58f : cfg.cameraSensitivityY) * userCameraSensMul;
    p.camYaw += in.lookX * yawSens * dt;
    p.camPitch = std::clamp(p.camPitch - in.lookY * pitchSens * dt, -0.85f, 1.25f);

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

    p.moveSpeed = 0.0f;
    if (p.isMoving)
    {
        float sinY = std::sin(p.camYaw);
        float cosY = std::cos(p.camYaw);
        float dx = sinY * in.moveZ + cosY * in.moveX;
        float dz = cosY * in.moveZ - sinY * in.moveX;
        float len = std::sqrt(dx * dx + dz * dz);
        if (len > 0.001f) { dx /= len; dz /= len; }

        float step = speed * dt;
        p.pos.x += dx * step;
        p.pos.z += dz * step;
        p.moveSpeed = speed;

        float targetYaw = std::atan2(dx, dz);
        float diff = WrapAngle(targetYaw - p.yaw);
        p.yaw += diff * std::min(1.0f, 13.0f * dt);
        // Ground-distance foot-stride sync (zero ice-skating!)
        float stride = riding ? GetDinoStrideLength(p.dinos[p.ridingDinoIdx].speciesIdx, p.dinos[p.ridingDinoIdx].stage) : 1.55f;
        p.animTime += step / std::max(0.6f, stride);

        p.footstepTimer -= dt;
        if (p.footstepTimer <= 0.0f && p.grounded)
        {
            p.footstepTimer = std::clamp(stride / std::max(speed * 2.0f, 1.0f), 0.18f, 0.55f);
            audio.Play(riding ? SfxId::DinoStomp : SfxId::Footstep, riding ? 0.45f : 0.35f, canSprint ? 1.12f : 0.96f);
        }
    }
    else
    {
        p.animTime += dt * 0.5f;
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
                d.yaw = std::atan2(dx, dz);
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

        // Comfortable farther follow distance (scaled to dino size — NEVER backs away when player approaches!)
        if (!engagedThreat && d.following)
        {
            float dist = physics::Dist2D(d.pos, p.pos);
            float followDist = std::max(7.5f, bodyR * 3.4f + 4.5f) + static_cast<float>(i) * 2.4f;
            if (dist > followDist)
            {
                float dx = (p.pos.x - d.pos.x) / dist;
                float dz = (p.pos.z - d.pos.z) / dist;
                float moveStep = std::min(dist - followDist * 0.88f, dSpd * 0.92f * dt);
                d.pos.x += dx * moveStep;
                d.pos.z += dz * moveStep;
                d.yaw = std::atan2(dx, dz);
                d.moveSpeed = dSpd * 0.92f;
                d.animTime += moveStep / GetDinoStrideLength(d.speciesIdx, d.stage);
                physics::ResolveCircleVsAABBs(d.pos, bodyR, colliders);
            }
            else
            {
                d.animTime += dt * 0.35f; // Stands calmly right where it is!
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
        for (auto& d : p.dinos)
            if (!d.isEgg && d.hp <= 0.0f) d.hp = d.maxHp * 0.5f;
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
            float dToP = physics::Dist2D(nf.pos, p.pos);
            if (dToP > 4.0f)
            {
                float dx = (p.pos.x - nf.pos.x) / dToP;
                float dz = (p.pos.z - nf.pos.z) / dToP;
                float step = std::min(dToP - 4.0f, 5.2f * dt);
                nf.pos.x += dx * step;
                nf.pos.z += dz * step;
                nf.yaw = std::atan2(dx, dz);
                nf.animTime += step / GetDinoStrideLength(nf.speciesIdx, 2);
            }
            nf.attackTimer -= dt;
            if (nf.attackTimer <= 0.0f && dToP < 6.2f)
            {
                nf.attackTimer = 2.1f;
                float npcDmg = 12.0f;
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
    // Scouting Devon Tower while mounted completes Ch 5!
    if (careerChapter == 4 && p.ridingDinoIdx >= 0 && physics::Dist2D(p.pos, devonTowerPos) < 42.0f)
        AdvanceCareer(p, "ride_dino", 1, audio);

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
