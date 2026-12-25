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
    default: return "Tool";
    }
}

bool GameplayState::LoadData(const AssetResolver& resolver)
{
    stages.clear();
    species.clear();
    shops.clear();
    quests.clear();

    // 1. Dinosaurs
    std::string raw;
    mjson::Value root;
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
                d.baseSpeed = sp.Get("baseSpeed").AsFloat(8.0f);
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

    // 2. Shops
    XMFLOAT3 shopLocations[3] = {
        { -20.0f, 0.0f, 22.0f },  // Dino Mart
        {  22.0f, 0.0f, 22.0f },  // Armor Forge
        { -20.0f, 0.0f, -22.0f }  // Tool & Saddle Shop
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
                sd.worldPos = shopLocations[i % 3];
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

    // 3. Quests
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
        p.toastText = "Starter Brachiosaurus Egg + Kit Ready! Press Y for Dino Care";
        p.toastTimer = 6.0f;
    }

    // Wild roaming dinosaurs across Dinosaur Park Plaza & outer avenues
    wildDinos.clear();
    struct WildSeed { int sp; float x, z, rad, ph; };
    std::vector<WildSeed> seeds = {
        { 1,  -8.0f, -6.0f, 11.0f, 0.0f },  // T-Rex
        { 2,  10.0f, -8.0f,  9.5f, 1.3f },  // Triceratops
        { 3,  -4.0f,  4.0f,  8.5f, 2.4f },  // Velociraptor
        { 4,   6.0f,  8.0f,  9.0f, 3.8f },  // Stegosaurus
        { 5, -12.0f, 10.0f, 13.0f, 0.7f },  // Pteranodon
        { 6,  34.0f, -34.0f, 12.0f, 2.1f }, // Spinosaurus
        { 7, -34.0f,  34.0f, 10.0f, 4.2f }, // Ankylosaurus
        { 8,  32.0f,  -8.0f, 11.0f, 5.1f }  // Parasaurolophus
    };
    for (const auto& s : seeds)
    {
        WildDino wd;
        wd.speciesIdx = s.sp % static_cast<int>(species.size());
        wd.home = { s.x, s.z };
        wd.pos = { s.x + s.rad, 0.0f, s.z };
        wd.orbitRadius = s.rad;
        wd.phase = s.ph;
        wildDinos.push_back(wd);
    }

    // Hidden dinosaur eggs around the city
    eggs.clear();
    eggs.push_back({ 1 % (int)species.size(), { -14.0f, 0.0f, -14.0f }, false });
    eggs.push_back({ 2 % (int)species.size(), {  15.0f, 0.0f,  12.0f }, false });
    eggs.push_back({ 3 % (int)species.size(), {  42.0f, 0.0f, -18.0f }, false });
    eggs.push_back({ 4 % (int)species.size(), { -44.0f, 0.0f,  16.0f }, false });
    eggs.push_back({ 6 % (int)species.size(), {  48.0f, 0.0f,  46.0f }, false });

    // Gatherable trees & mineral nodes
    resources.clear();
    XMFLOAT2 treePts[] = {
        { 14.0f, 14.0f }, { -14.0f, 14.0f }, { 14.0f, -14.0f }, { -14.0f, -14.0f },
        { 38.0f, 26.0f }, { 52.0f, 24.0f },  { 54.0f, 40.0f },  { -42.0f, 42.0f }
    };
    for (auto& pt : treePts)
        resources.push_back({ false, { pt.x, 0.0f, pt.y }, 4, 0.0f });

    XMFLOAT2 orePts[] = {
        { 40.0f, 44.0f }, { 56.0f, 34.0f }, { -36.0f, -30.0f }, { -52.0f, -40.0f }, { 36.0f, -44.0f }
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

void GameplayState::AwardDinoXp(PlayerState& p, OwnedDino& d, int xpGain, AudioEngine& audio)
{
    d.xp += xpGain;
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

void GameplayState::UpdateWorldGameplay(float dt, float totalTime)
{
    // Wild dinosaurs orbit peacefully in park & avenues
    for (auto& wd : wildDinos)
    {
        if (wd.tamed) continue;
        int sp = std::clamp(wd.speciesIdx, 0, static_cast<int>(species.size()) - 1);
        float speed = species[sp].baseSpeed * 0.35f;
        float ang = totalTime * (speed / std::max(wd.orbitRadius, 3.0f)) + wd.phase;
        float nx = wd.home.x + std::cos(ang) * wd.orbitRadius;
        float nz = wd.home.y + std::sin(ang) * wd.orbitRadius;
        wd.yaw = std::atan2(nx - wd.pos.x, nz - wd.pos.z);
        wd.pos.x = nx;
        wd.pos.z = nz;
        wd.animTime += dt;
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
    float& inOutDaySpeed)
{
    if (in.btnB || (p.menu == MenuMode::Pause && in.btnMenu) ||
        (p.menu == MenuMode::Inventory && in.btnX) ||
        (p.menu == MenuMode::DinoCare && in.btnY))
    {
        p.menu = MenuMode::None;
        audio.Play(SfxId::UiClick, 0.5f, 0.9f);
        return;
    }

    int itemCount = 1;
    if (p.menu == MenuMode::DinoCare) itemCount = 6;
    else if (p.menu == MenuMode::Shop && p.activeShopIdx < static_cast<int>(shops.size()))
        itemCount = static_cast<int>(shops[p.activeShopIdx].items.size());
    else if (p.menu == MenuMode::ArenaSetup) itemCount = 4;
    else if (p.menu == MenuMode::Pause) itemCount = 4;
    else if (p.menu == MenuMode::Inventory) itemCount = 5;
    else if (p.menu == MenuMode::QuestBoard) itemCount = std::max(1, static_cast<int>(quests.size()));

    if (in.dpadUp)
    {
        p.menuCursor = (p.menuCursor + itemCount - 1) % itemCount;
        audio.Play(SfxId::UiClick, 0.45f, 1.1f);
    }
    if (in.dpadDown)
    {
        p.menuCursor = (p.menuCursor + 1) % itemCount;
        audio.Play(SfxId::UiClick, 0.45f, 0.95f);
    }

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

    if (!in.btnA) return;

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
                p.toastText = "Fed " + species[d.speciesIdx].name + " (+45 XP)";
                p.toastTimer = 3.0f;
                AdvanceQuest(p, "care_dino", 1, audio);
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
            p.toastText = "Petted " + species[d.speciesIdx].name + " (+25 XP)";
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
        }
    }
    else if (p.menu == MenuMode::Shop && p.activeShopIdx < static_cast<int>(shops.size()))
    {
        const auto& shop = shops[p.activeShopIdx];
        if (p.menuCursor >= 0 && p.menuCursor < static_cast<int>(shop.items.size()))
        {
            const auto& it = shop.items[p.menuCursor];
            if (p.coins >= it.price)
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
        else if (p.menuCursor == 2)
        {
            // Start Battle!
            p.arenaActive = true;
            p.menu = MenuMode::None;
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
                // VS NPC (0) and MIXED PLAYERS + NPCS (2): spawn the NPC opponent.
                int npcSp = std::clamp(p.arenaNpcSpeciesIdx, 0, std::max(0, (int)species.size() - 1));
                p.arenaNpcMaxHp = species.empty() ? 220.0f : species[npcSp].baseHp * 1.15f;
                p.arenaNpcHp = p.arenaNpcMaxHp;
                p.arenaNpcPos = { arenaCenter.x + 8.0f, 0.0f, arenaCenter.z - 8.0f };
                p.arenaNpcAttackTimer = 1.6f;
                p.toastText = "ARENA BATTLE STARTED! Use RT to Attack/Roar!";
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
        else if (p.menuCursor == 3)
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
    }
}

void GameplayState::HandleContextAction(PlayerState& p, AudioEngine& audio)
{
    if (p.ridingDinoIdx >= 0)
    {
        p.ridingDinoIdx = -1;
        p.pos.x += 2.2f;
        p.toastText = "Dismounted Dinosaur";
        p.toastTimer = 2.0f;
        audio.Play(SfxId::UiClick, 0.5f, 0.9f);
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
        if (p.promptTargetIdx >= 0 && p.promptTargetIdx < static_cast<int>(p.dinos.size()))
        {
            auto& d = p.dinos[p.promptTargetIdx];
            if (!d.isEgg && stages[std::clamp(d.stage, 0, (int)stages.size() - 1)].rideable)
            {
                if (p.saddles > 0 || d.stage >= 2)
                {
                    p.ridingDinoIdx = p.promptTargetIdx;
                    p.activeDinoIdx = p.promptTargetIdx;
                    p.toastText = "Riding " + species[d.speciesIdx].name + " (Y still opens Care!)";
                    p.toastTimer = 3.0f;
                    audio.Play(SfxId::DinoRoar, 0.65f, species[d.speciesIdx].roarPitch);
                }
            }
            else
            {
                p.toastText = "Grow to Adult stage in Y Care menu to ride!";
                p.toastTimer = 3.0f;
            }
        }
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
        p.menuCursor = 0;
        audio.Play(SfxId::UiClick, 0.6f, 1.0f);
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
            p.arenaNpcHp -= dmg;
            p.arenaPlayerAttackCooldown = 0.75f;
            audio.Play(SfxId::BattleHit, 0.85f, 0.95f);
            if (p.arenaNpcHp <= 0.0f)
            {
                p.arenaActive = false;
                p.coins += 120;
                AwardXp(p, 110, audio);
                AwardDinoXp(p, d, 140, audio);
                AdvanceQuest(p, "arena_win", 1, audio);
                p.toastText = "ARENA VICTORY! +120 Coins & +140 Dino XP!";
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
        float dmg = 26.0f + p.level * 5.0f;
        p.arenaNpcHp -= dmg;
        p.arenaPlayerAttackCooldown = 0.65f;
        audio.Play(SfxId::BattleHit, 0.8f, 1.05f);
        if (p.arenaNpcHp <= 0.0f)
        {
            p.arenaActive = false;
            p.coins += 120;
            AwardXp(p, 110, audio);
            AdvanceQuest(p, "arena_win", 1, audio);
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
            consider(PromptKind::PickupEgg, "[A] Pick up " + species[eggs[i].speciesIdx].name + " Egg", eggs[i].pos, (int)i, 5.0f);
    }
    for (size_t i = 0; i < p.dinos.size(); ++i)
    {
        const auto& d = p.dinos[i];
        if (!d.isEgg)
            consider(PromptKind::MountDino, "[A] Ride " + species[d.speciesIdx].name, d.pos, (int)i, 6.5f);
    }
    for (size_t i = 0; i < shops.size(); ++i)
    {
        consider(PromptKind::OpenShop, "[A] Enter " + shops[i].name, shops[i].worldPos, (int)i, 7.5f);
    }
    for (int i = 0; i < 2; ++i)
    {
        consider(PromptKind::OpenQuestBoard, "[A] Open Quest Board", questBoardPos[i], i, 6.0f);
    }
    if (p.houseLevel < 3)
    {
        consider(PromptKind::BuildHouse, "[A] Upgrade House (Stage " + std::to_string(p.houseLevel + 1) + ")", housePlotPos, 0, 8.0f);
    }
    if (p.inArenaZone && !p.arenaActive)
    {
        consider(PromptKind::EnterArena, "[A] Battle Arena Setup", arenaCenter, 0, 26.0f);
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
    float& inOutDaySpeed)
{
    PlayerState& p = players[pIdx];
    if (p.toastTimer > 0.0f) p.toastTimer -= dt;
    if (p.attackFlash > 0.0f) p.attackFlash -= dt;
    if (p.dodgeTimer > 0.0f) p.dodgeTimer -= dt;
    if (p.arenaPlayerAttackCooldown > 0.0f) p.arenaPlayerAttackCooldown -= dt;

    // Menu toggles
    if (p.menu == MenuMode::None)
    {
        if (in.btnMenu) { p.menu = MenuMode::Pause; p.menuCursor = 0; audio.Play(SfxId::UiClick, 0.5f, 1.0f); return; }
        if (in.btnX) { p.menu = MenuMode::Inventory; p.menuCursor = 0; audio.Play(SfxId::UiClick, 0.5f, 1.0f); return; }
        if (in.btnY) { p.menu = MenuMode::DinoCare; p.menuCursor = 0; audio.Play(SfxId::UiClick, 0.5f, 1.0f); return; }
    }
    else
    {
        HandleMenuInput(p, in, audio, outRequestSave, outRequestUpdateCheck, inOutDaySpeed);
        return;
    }

    // Cycle equipped tool/weapon (LB / RB)
    if (in.btnLB)
    {
        int s = (static_cast<int>(p.equippedTool) + static_cast<int>(ToolSlot::Count) - 1) % static_cast<int>(ToolSlot::Count);
        p.equippedTool = static_cast<ToolSlot>(s);
        audio.Play(SfxId::UiClick, 0.45f, 0.95f);
    }
    if (in.btnRB)
    {
        int s = (static_cast<int>(p.equippedTool) + 1) % static_cast<int>(ToolSlot::Count);
        p.equippedTool = static_cast<ToolSlot>(s);
        audio.Play(SfxId::UiClick, 0.45f, 1.05f);
    }

    // Right-stick camera orbit: UN-INVERTED X AND UN-INVERTED Y!
    // Pushing stick UP (lookY > 0) decreases camPitch -> lowers camera behind player -> tilts view UPWARD.
    p.camYaw += in.lookX * 2.2f * dt;
    p.camPitch = std::clamp(p.camPitch - in.lookY * 1.7f * dt, -0.45f, 1.05f);

    // Dodge-roll on B
    if (in.btnB && p.dodgeTimer <= 0.0f && p.stamina >= 20.0f)
    {
        p.dodgeTimer = 0.28f;
        p.stamina -= 20.0f;
        audio.Play(SfxId::Footstep, 0.7f, 1.3f);
    }

    // Movement (Left Stick, un-inverted relative to camera yaw)
    float moveMag = std::sqrt(in.moveX * in.moveX + in.moveZ * in.moveZ);
    p.isMoving = (moveMag > 0.05f);
    float baseSpeed = 5.4f;
    if (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()))
        baseSpeed = species[p.dinos[p.ridingDinoIdx].speciesIdx].baseSpeed;

    bool canSprint = in.sprinting && p.stamina > 2.0f;
    float speed = canSprint ? (baseSpeed * 1.65f) : baseSpeed;
    if (p.dodgeTimer > 0.0f) speed = baseSpeed * 2.1f;

    if (canSprint && p.isMoving) p.stamina = std::max(0.0f, p.stamina - 18.0f * dt);
    else p.stamina = std::min(100.0f, p.stamina + 22.0f * dt);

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
        p.pos.x = std::clamp(p.pos.x, -112.0f, 112.0f);
        p.pos.z = std::clamp(p.pos.z, -112.0f, 112.0f);

        float targetYaw = std::atan2(dx, dz);
        float diff = WrapAngle(targetYaw - p.yaw);
        p.yaw += diff * std::min(1.0f, 11.0f * dt);
        p.animTime += dt * (canSprint ? 1.35f : 1.0f);

        p.footstepTimer -= dt;
        if (p.footstepTimer <= 0.0f)
        {
            p.footstepTimer = canSprint ? 0.28f : 0.42f;
            audio.Play(SfxId::Footstep, 0.35f, canSprint ? 1.15f : 0.95f);
        }
    }
    else
    {
        p.animTime += dt;
    }

    physics::ResolveCircleVsAABBs(p.pos, (p.ridingDinoIdx >= 0) ? 1.4f : 0.65f, colliders);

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
                physics::ResolveCircleVsAABBs(d.pos, 1.1f, colliders);
            }
        }
    }

    // Check Battle Arena entry (ONLY affects THIS player — never activates for players outside!)
    bool nowInArena = (physics::Dist2D(p.pos, arenaCenter) < arenaRadius - 2.0f);
    if (nowInArena && !p.inArenaZone)
    {
        p.inArenaZone = true;
        p.menu = MenuMode::ArenaSetup;
        p.menuCursor = 0;
        audio.Play(SfxId::UiClick, 0.65f, 1.0f);
    }
    else if (!nowInArena && p.inArenaZone)
    {
        p.inArenaZone = false;
        p.arenaActive = false;
    }

    // Active Arena NPC combat AI (never runs in LOCAL PVP: no NPC exists there)
    if (p.arenaActive && p.arenaBattleType != 1)
    {
        float dToP = physics::Dist2D(p.arenaNpcPos, p.pos);
        if (dToP > 4.2f)
        {
            float dx = (p.pos.x - p.arenaNpcPos.x) / dToP;
            float dz = (p.pos.z - p.arenaNpcPos.z) / dToP;
            p.arenaNpcPos.x += dx * 4.5f * dt;
            p.arenaNpcPos.z += dz * 4.5f * dt;
            p.arenaNpcYaw = std::atan2(dx, dz);
        }
        p.arenaNpcAttackTimer -= dt;
        if (p.arenaNpcAttackTimer <= 0.0f && dToP < 6.5f)
        {
            p.arenaNpcAttackTimer = 2.0f;
            float npcDmg = 14.0f;
            if (p.ridingDinoIdx >= 0)
            {
                auto& rd = p.dinos[p.ridingDinoIdx];
                rd.hp = std::max(1.0f, rd.hp - npcDmg);
            }
            else
            {
                p.hp = std::max(1.0f, p.hp - npcDmg);
            }
            audio.Play(SfxId::BattleHit, 0.65f, 0.85f);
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

    // Context action (A) and Tool/Weapon/Roar (RT)
    if (in.btnA) HandleContextAction(p, audio);
    if (in.btnRTClick) HandleToolOrAttack(p, audio);
}
