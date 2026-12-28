#include "save_system.h"
#include "asset_resolver.h"
#include "mini_json.h"
#include "physics.h"
#include <algorithm>

// v2.2.0 save schema. Saves written before v2.2.0 (no "saveSchema" or < 230) are ignored so every
// player starts fresh at the beginning when v2.2.0.0 is installed.
static constexpr int kSaveSchemaVersion = 300;
static constexpr int kMinCompatSaveSchema = 240;

bool SaveSystem::Save(const std::string& savePath, const GameplayState& gp, float timeOfDay)
{
    mjson::Value root = mjson::Value::Obj();
    root["version"] = mjson::Value::Str("4.1.0.0");
    root["saveSchema"] = mjson::Value::Num(kSaveSchemaVersion);
    root["careerChapter"] = mjson::Value::Num(gp.careerChapter);
    root["careerStage"] = mjson::Value::Num(gp.careerStage);
    root["careerStageProgress"] = mjson::Value::Num(gp.careerStageProgress);
    root["careerActive"] = mjson::Value::Bool(gp.careerActive);
    root["careerProgress"] = mjson::Value::Num(gp.careerProgress);
    root["endgameUnlocked"] = mjson::Value::Bool(gp.endgameUnlocked);
    root["timeOfDay"] = mjson::Value::Num(timeOfDay);

    mjson::Value playersArr = mjson::Value::Arr();
    for (int i = 0; i < MAX_LOCAL_PLAYERS; ++i)
    {
        const auto& p = gp.players[i];
        mjson::Value po = mjson::Value::Obj();
        po["x"] = mjson::Value::Num(p.pos.x);
        po["y"] = mjson::Value::Num(p.pos.y);
        po["z"] = mjson::Value::Num(p.pos.z);
        po["yaw"] = mjson::Value::Num(p.yaw);
        po["level"] = mjson::Value::Num(p.level);
        po["xp"] = mjson::Value::Num(p.xp);
        po["hp"] = mjson::Value::Num(p.hp);
        po["maxHp"] = mjson::Value::Num(p.maxHp);
        po["coins"] = mjson::Value::Num(p.coins);
        po["bankBalance"] = mjson::Value::Num(p.bankBalance);
        po["wood"] = mjson::Value::Num(p.wood);
        po["minerals"] = mjson::Value::Num(p.minerals);
        po["treats"] = mjson::Value::Num(p.treats);
        po["medkits"] = mjson::Value::Num(p.medkits);
        po["ropes"] = mjson::Value::Num(p.ropes);
        po["tranqAmmo"] = mjson::Value::Num(p.tranqAmmo);
        po["saddles"] = mjson::Value::Num(p.saddles);
        po["armor0"] = mjson::Value::Num(p.armorTokens[0]);
        po["armor1"] = mjson::Value::Num(p.armorTokens[1]);
        po["armor2"] = mjson::Value::Num(p.armorTokens[2]);
        po["axeTier"] = mjson::Value::Num(p.axeTier);
        po["pickTier"] = mjson::Value::Num(p.pickTier);
        po["houseLevel"] = mjson::Value::Num(p.houseLevel);
        po["ownedWeaponsMask"] = mjson::Value::Num(static_cast<double>(p.ownedWeaponsMask));
        po["skinIdx"]   = mjson::Value::Num(p.skinIdx);
        po["hairIdx"]   = mjson::Value::Num(p.hairIdx);
        po["jacketIdx"] = mjson::Value::Num(p.jacketIdx);
        po["pantsIdx"]  = mjson::Value::Num(p.pantsIdx);
        po["hatStyle"]  = mjson::Value::Num(p.hatStyle);
        po["pkRivalWins"] = mjson::Value::Num(p.pkRivalWins);
        po["pkBattleWins"] = mjson::Value::Num(p.pkBattleWins);

        mjson::Value dinosArr = mjson::Value::Arr();
        for (const auto& d : p.dinos)
        {
            if (d.isRental) continue; // v4.2.0 starter rental dinos are never persisted
            mjson::Value dd = mjson::Value::Obj();
            dd["speciesIdx"] = mjson::Value::Num(d.speciesIdx);
            dd["stage"] = mjson::Value::Num(d.stage);
            dd["xp"] = mjson::Value::Num(d.xp);
            dd["hp"] = mjson::Value::Num(d.hp);
            dd["maxHp"] = mjson::Value::Num(d.maxHp);
            dd["hunger"] = mjson::Value::Num(d.hunger);
            dd["rest"] = mjson::Value::Num(d.rest);
            dd["armorTier"] = mjson::Value::Num(d.armorTier);
            dd["speedLv"] = mjson::Value::Num(d.speedLv);
            dd["hpLv"] = mjson::Value::Num(d.hpLv);
            dd["attackLv"] = mjson::Value::Num(d.attackLv);
            dd["staminaLv"] = mjson::Value::Num(d.staminaLv);
            dd["maxStamina"] = mjson::Value::Num(d.maxStamina);
            dd["isEgg"] = mjson::Value::Bool(d.isEgg);
            dd["following"] = mjson::Value::Bool(d.following);
            if (!d.isRental)
            {
                dd["trainerLevel"] = mjson::Value::Num(d.trainerLevel);
                dd["trainerXp"] = mjson::Value::Num(d.trainerXp);
                dd["bond"] = mjson::Value::Num(d.bond);
                dd["battleArmor"] = mjson::Value::Num(d.battleArmor);
                dd["armorUnlocked"] = mjson::Value::Num(d.armorUnlocked);
                dd["abilitySlot"] = mjson::Value::Num(d.abilitySlot);
                dd["abilityMask"] = mjson::Value::Num(d.abilityMask);
                dd["weaponSlot"] = mjson::Value::Num(d.weaponSlot);
                dd["weaponMask"] = mjson::Value::Num(d.weaponMask);
                dd["trainHp"] = mjson::Value::Num(d.trainHp);
                dd["trainAtk"] = mjson::Value::Num(d.trainAtk);
                dd["trainDef"] = mjson::Value::Num(d.trainDef);
                dd["trainSpd"] = mjson::Value::Num(d.trainSpd);
                dd["ivHp"] = mjson::Value::Num(d.ivHp); dd["ivAtk"] = mjson::Value::Num(d.ivAtk); dd["ivDef"] = mjson::Value::Num(d.ivDef);
                dd["ivSpA"] = mjson::Value::Num(d.ivSpA); dd["ivSpD"] = mjson::Value::Num(d.ivSpD); dd["ivSpe"] = mjson::Value::Num(d.ivSpe);
                dd["evHp"] = mjson::Value::Num(d.evHp); dd["evAtk"] = mjson::Value::Num(d.evAtk); dd["evDef"] = mjson::Value::Num(d.evDef);
                dd["evSpA"] = mjson::Value::Num(d.evSpA); dd["evSpD"] = mjson::Value::Num(d.evSpD); dd["evSpe"] = mjson::Value::Num(d.evSpe);
            }
            dd["x"] = mjson::Value::Num(d.pos.x);
            dd["z"] = mjson::Value::Num(d.pos.z);
            dinosArr.Push(std::move(dd));
        }
        po["dinos"] = std::move(dinosArr);
        playersArr.Push(std::move(po));
    }
    root["players"] = std::move(playersArr);

    mjson::Value qArr = mjson::Value::Arr();
    for (const auto& qp : gp.questProgress)
    {
        mjson::Value qo = mjson::Value::Obj();
        qo["count"] = mjson::Value::Num(qp.count);
        qo["completed"] = mjson::Value::Bool(qp.completed);
        qArr.Push(std::move(qo));
    }
    root["quests"] = std::move(qArr);

    mjson::Value hArr = mjson::Value::Arr();
    for (const auto& h : gp.houses)
    {
        mjson::Value ho = mjson::Value::Obj();
        ho["ownerPlayerIdx"] = mjson::Value::Num(h.ownerPlayerIdx);
        ho["storedCoins"]    = mjson::Value::Num(h.storedCoins);
        ho["storedMedkits"]  = mjson::Value::Num(h.storedMedkits);
        ho["storedTreats"]   = mjson::Value::Num(h.storedTreats);
        ho["storedWood"]     = mjson::Value::Num(h.storedWood);
        ho["storedMinerals"] = mjson::Value::Num(h.storedMinerals);
        hArr.Push(std::move(ho));
    }
    root["houses"] = std::move(hArr);

    mjson::Value vArr = mjson::Value::Arr();
    for (size_t vi = 0; vi < gp.vehicles.size(); ++vi)
    {
        const auto& v = gp.vehicles[vi];
        if (!v.ownedByPlayer && !v.isOwned) continue;
        mjson::Value vo = mjson::Value::Obj();
        vo["idx"]            = mjson::Value::Num(static_cast<int>(vi));
        vo["kind"]           = mjson::Value::Num(static_cast<int>(v.kind));
        vo["isOwned"]        = mjson::Value::Bool(true);
        vo["ownedByPlayer"]  = mjson::Value::Bool(true);
        vo["ownerPlayerIdx"] = mjson::Value::Num(v.ownerPlayerIdx >= 0 ? v.ownerPlayerIdx : 0);
        vo["x"]              = mjson::Value::Num(v.pos.x);
        vo["z"]              = mjson::Value::Num(v.pos.z);
        vo["yaw"]            = mjson::Value::Num(v.yaw);
        vo["engineTier"]     = mjson::Value::Num(v.engineTier);
        vo["turboTier"]      = mjson::Value::Num(v.turboTier);
        vo["armorTier"]      = mjson::Value::Num(v.armorTier);
        vo["tireTier"]       = mjson::Value::Num(v.tireTier);
        vo["paintIdx"]       = mjson::Value::Num(v.paintIdx);
        vo["maxSpeed"]       = mjson::Value::Num(v.maxSpeed);
        vo["accelRate"]      = mjson::Value::Num(v.accelRate);
        vo["mass"]           = mjson::Value::Num(v.mass);
        vo["turnRate"]       = mjson::Value::Num(v.turnRate);
        vo["maxHp"]          = mjson::Value::Num(v.maxHp);
        vo["hp"]             = mjson::Value::Num(v.hp);
        vo["tintR"]          = mjson::Value::Num(v.tint.x);
        vo["tintG"]          = mjson::Value::Num(v.tint.y);
        vo["tintB"]          = mjson::Value::Num(v.tint.z);
        vArr.Push(std::move(vo));
    }
    root["ownedVehicles"] = std::move(vArr);

    // v3.0: Persist egg anti-repeat history (up to 48 recent spots)
    mjson::Value eggArr = mjson::Value::Arr();
    for (int spotIdx : gp.recentEggSpots)
        eggArr.Push(mjson::Value::Num(spotIdx));
    root["recentEggSpots"] = std::move(eggArr);

    // v3.0: Persist damaged, collapsed & rebuilding OKC buildings (multi-day construction progress)
    mjson::Value dbArr = mjson::Value::Arr();
    for (const auto& b : gp.destructibleBuildings)
    {
        if (b.hp >= b.maxHp - 0.5f && !b.collapsing && !b.collapsed && b.rebuildDaysDone <= 0.0f)
            continue;
        mjson::Value bo = mjson::Value::Obj();
        bo["id"]               = mjson::Value::Num(b.id);
        bo["hp"]               = mjson::Value::Num(b.hp);
        bo["maxHp"]            = mjson::Value::Num(b.maxHp);
        bo["damageStage"]      = mjson::Value::Num(b.damageStage);
        bo["collapsing"]       = mjson::Value::Bool(b.collapsing);
        bo["collapsed"]        = mjson::Value::Bool(b.collapsed);
        bo["rebuildDaysDone"]  = mjson::Value::Num(b.rebuildDaysDone);
        bo["rebuildDaysTotal"] = mjson::Value::Num(b.rebuildDaysTotal);
        dbArr.Push(std::move(bo));
    }
    root["destructibleBuildings"] = std::move(dbArr);

    return AssetResolver::WriteTextFileAtomic(savePath, mjson::Serialize(root));
}

bool SaveSystem::Load(const std::string& savePath, GameplayState& gp, float& outTimeOfDay)
{
    std::string raw;
    if (!AssetResolver::ReadTextFile(savePath, raw)) return false;
    mjson::Value root;
    if (!mjson::Parse(raw, root) || !root.IsObject()) return false;

    if (root.Get("saveSchema").AsInt(0) < kMinCompatSaveSchema)
        return false; // older save: keep the fresh InitNewGame state (Chapter 1, starter kit, baby Brachiosaurus egg)

    outTimeOfDay = root.Get("timeOfDay").AsFloat(0.32f);

    const auto& pArr = root.Get("players");
    if (pArr.IsArray())
    {
        for (size_t i = 0; i < pArr.aVal.size() && i < MAX_LOCAL_PLAYERS; ++i)
        {
            const auto& po = pArr.aVal[i];
            auto& p = gp.players[i];
            p.pos.x = po.Get("x").AsFloat(p.pos.x);
            p.pos.y = po.Get("y").AsFloat(0.0f);
            p.pos.z = po.Get("z").AsFloat(p.pos.z);
            p.yaw = po.Get("yaw").AsFloat(p.yaw);
            p.level = std::max(1, po.Get("level").AsInt(1));
            p.xp = std::max(0, po.Get("xp").AsInt(0));
            p.hp = po.Get("hp").AsFloat(120.0f);
            p.maxHp = po.Get("maxHp").AsFloat(120.0f);
            p.coins = po.Get("coins").AsInt(150);
            p.bankBalance = std::max(0, po.Get("bankBalance").AsInt(0));
            p.wood = po.Get("wood").AsInt(4);
            p.minerals = po.Get("minerals").AsInt(2);
            p.treats = po.Get("treats").AsInt(5);
            p.medkits = po.Get("medkits").AsInt(2);
            p.ropes = po.Get("ropes").AsInt(3);
            p.tranqAmmo = po.Get("tranqAmmo").AsInt(8);
            p.saddles = po.Get("saddles").AsInt(1);
            p.armorTokens[0] = po.Get("armor0").AsInt(0);
            p.armorTokens[1] = po.Get("armor1").AsInt(0);
            p.armorTokens[2] = po.Get("armor2").AsInt(0);
            p.axeTier = std::max(1, po.Get("axeTier").AsInt(1));
            p.pickTier = std::max(1, po.Get("pickTier").AsInt(1));
            p.houseLevel = std::clamp(po.Get("houseLevel").AsInt(0), 0, 3);
            p.ownedWeaponsMask = static_cast<uint32_t>(po.Get("ownedWeaponsMask").AsInt(0x1F)) | 0x1Fu;
            p.skinIdx   = std::clamp(po.Get("skinIdx").AsInt(p.skinIdx), 0, 5);
            p.hairIdx   = std::clamp(po.Get("hairIdx").AsInt(p.hairIdx), 0, 6);
            p.jacketIdx = std::clamp(po.Get("jacketIdx").AsInt(p.jacketIdx), 0, 9);
            p.pantsIdx  = std::clamp(po.Get("pantsIdx").AsInt(p.pantsIdx), 0, 7);
            p.hatStyle  = std::clamp(po.Get("hatStyle").AsInt(p.hatStyle), 0, 3);
            p.pkRivalWins = std::clamp(po.Get("pkRivalWins").AsInt(0), 0, 3);
            p.pkBattleWins = std::max(0, po.Get("pkBattleWins").AsInt(0));

            const auto& dArr = po.Get("dinos");
            if (dArr.IsArray() && !dArr.aVal.empty())
            {
                p.dinos.clear();
                for (const auto& dd : dArr.aVal)
                {
                    OwnedDino d;
                    d.speciesIdx = std::clamp(dd.Get("speciesIdx").AsInt(0), 0, std::max(0, (int)gp.species.size() - 1));
                    d.stage = std::clamp(dd.Get("stage").AsInt(0), 0, 3);
                    d.xp = dd.Get("xp").AsInt(0);
                    d.hp = dd.Get("hp").AsFloat(120.0f);
                    d.maxHp = dd.Get("maxHp").AsFloat(120.0f);
                    d.hunger = dd.Get("hunger").AsFloat(100.0f);
                    d.rest = dd.Get("rest").AsFloat(100.0f);
                    d.armorTier = std::clamp(dd.Get("armorTier").AsInt(0), 0, 5);
                    d.speedLv   = std::clamp(dd.Get("speedLv").AsInt(0), 0, 5);
                    d.hpLv      = std::clamp(dd.Get("hpLv").AsInt(0), 0, 5);
                    d.attackLv  = std::clamp(dd.Get("attackLv").AsInt(0), 0, 5);
                    d.staminaLv = std::clamp(dd.Get("staminaLv").AsInt(0), 0, 5);
                    d.maxStamina = std::max(100.0f, dd.Get("maxStamina").AsFloat(100.0f * gp.GetDinoStaminaMult(d)));
                    d.stamina    = d.maxStamina;
                    d.isEgg = dd.Get("isEgg").AsBool(false);
                    d.following = dd.Get("following").AsBool(true);
                    d.trainerLevel = std::clamp(dd.Get("trainerLevel").AsInt(1), 1, 50);
                    d.trainerXp = std::max(0, dd.Get("trainerXp").AsInt(0));
                    d.bond = std::clamp(dd.Get("bond").AsInt(0), 0, 100);
                    d.battleArmor = std::clamp(dd.Get("battleArmor").AsInt(0), 0, 3);
                    d.armorUnlocked = std::clamp(dd.Get("armorUnlocked").AsInt(0), 0, 3);
                    d.battleArmor = std::min(d.battleArmor, d.armorUnlocked);
                    d.abilitySlot = std::clamp(dd.Get("abilitySlot").AsInt(0), 0, 3);
                    d.abilityMask = dd.Get("abilityMask").AsInt(1) | 0x1;
                    d.weaponSlot = std::clamp(dd.Get("weaponSlot").AsInt(0), 0, 3);
                    d.weaponMask = dd.Get("weaponMask").AsInt(1) | 0x1;
                    d.trainHp = std::clamp(dd.Get("trainHp").AsInt(0), 0, 10);
                    d.trainAtk = std::clamp(dd.Get("trainAtk").AsInt(0), 0, 10);
                    d.trainDef = std::clamp(dd.Get("trainDef").AsInt(0), 0, 10);
                    d.trainSpd = std::clamp(dd.Get("trainSpd").AsInt(0), 0, 10);
                    d.ivHp = std::clamp(dd.Get("ivHp").AsInt(15), 0, 31); d.ivAtk = std::clamp(dd.Get("ivAtk").AsInt(15), 0, 31);
                    d.ivDef = std::clamp(dd.Get("ivDef").AsInt(15), 0, 31); d.ivSpA = std::clamp(dd.Get("ivSpA").AsInt(15), 0, 31);
                    d.ivSpD = std::clamp(dd.Get("ivSpD").AsInt(15), 0, 31); d.ivSpe = std::clamp(dd.Get("ivSpe").AsInt(15), 0, 31);
                    d.evHp = std::clamp(dd.Get("evHp").AsInt(0), 0, 252); d.evAtk = std::clamp(dd.Get("evAtk").AsInt(0), 0, 252);
                    d.evDef = std::clamp(dd.Get("evDef").AsInt(0), 0, 252); d.evSpA = std::clamp(dd.Get("evSpA").AsInt(0), 0, 252);
                    d.evSpD = std::clamp(dd.Get("evSpD").AsInt(0), 0, 252); d.evSpe = std::clamp(dd.Get("evSpe").AsInt(0), 0, 252);
                    d.pos = { dd.Get("x").AsFloat(p.pos.x + 3.0f), 0.0f, dd.Get("z").AsFloat(p.pos.z) };
                    p.dinos.push_back(d);
                }
                p.activeDinoIdx = 0;
            }
        }
    }

    gp.careerChapter = std::clamp(root.Get("careerChapter").AsInt(0), 0, std::max(0, static_cast<int>(gp.careerChapters.size())));
    gp.careerStage = std::max(0, root.Get("careerStage").AsInt(0));
    gp.careerStageProgress = std::max(0, root.Get("careerStageProgress").AsInt(0));
    gp.endgameUnlocked = root.Get("endgameUnlocked").AsBool(false);
    gp.careerStageSetupKey = -1;
    gp.careerActive = root.Get("careerActive").AsBool(false);
    gp.careerProgress = std::max(0, root.Get("careerProgress").AsInt(0));

    const auto& qArr = root.Get("quests");
    if (qArr.IsArray())
    {
        for (size_t i = 0; i < qArr.aVal.size() && i < gp.questProgress.size(); ++i)
        {
            gp.questProgress[i].count = qArr.aVal[i].Get("count").AsInt(0);
            gp.questProgress[i].completed = qArr.aVal[i].Get("completed").AsBool(false);
        }
    }
    const auto& hArr = root.Get("houses");
    if (hArr.IsArray())
    {
        for (size_t i = 0; i < hArr.aVal.size() && i < gp.houses.size(); ++i)
        {
            const auto& ho = hArr.aVal[i];
            gp.houses[i].ownerPlayerIdx = std::clamp(ho.Get("ownerPlayerIdx").AsInt(-1), -1, static_cast<int>(MAX_LOCAL_PLAYERS) - 1);
            gp.houses[i].storedCoins    = std::max(0, ho.Get("storedCoins").AsInt(0));
            gp.houses[i].storedMedkits  = std::max(0, ho.Get("storedMedkits").AsInt(0));
            gp.houses[i].storedTreats   = std::max(0, ho.Get("storedTreats").AsInt(0));
            gp.houses[i].storedWood     = std::max(0, ho.Get("storedWood").AsInt(0));
            gp.houses[i].storedMinerals = std::max(0, ho.Get("storedMinerals").AsInt(0));
        }
    }

    const auto& vArr = root.Get("ownedVehicles");
    if (vArr.IsArray())
    {
        for (const auto& vo : vArr.aVal)
        {
            int idx = vo.Get("idx").AsInt(-1);
            if (idx >= 0 && idx < static_cast<int>(gp.vehicles.size()))
            {
                auto& v = gp.vehicles[idx];
                v.ownedByPlayer  = true;
                v.isOwned        = true;
                v.ownerPlayerIdx = std::clamp(vo.Get("ownerPlayerIdx").AsInt(0), 0, static_cast<int>(MAX_LOCAL_PLAYERS) - 1);
                v.forSale        = false;
                v.pos.x          = vo.Get("x").AsFloat(v.pos.x);
                v.pos.z          = vo.Get("z").AsFloat(v.pos.z);
                v.pos.y          = physics::GetTerrainHeight(v.pos.x, v.pos.z);
                v.yaw            = vo.Get("yaw").AsFloat(v.yaw);
                v.engineTier     = std::clamp(vo.Get("engineTier").AsInt(v.engineTier), 0, 5);
                v.turboTier      = std::clamp(vo.Get("turboTier").AsInt(v.turboTier), 0, 5);
                v.armorTier      = std::clamp(vo.Get("armorTier").AsInt(v.armorTier), 0, 5);
                v.tireTier       = std::clamp(vo.Get("tireTier").AsInt(v.tireTier), 0, 5);
                v.paintIdx       = std::clamp(vo.Get("paintIdx").AsInt(v.paintIdx), 0, 12);
                v.maxSpeed       = std::max(6.0f, vo.Get("maxSpeed").AsFloat(v.maxSpeed));
                v.accelRate      = std::max(6.0f, vo.Get("accelRate").AsFloat(v.accelRate));
                v.mass           = std::max(0.6f, vo.Get("mass").AsFloat(v.mass));
                v.turnRate       = std::max(1.0f, vo.Get("turnRate").AsFloat(v.turnRate));
                v.maxHp          = std::max(60.0f, vo.Get("maxHp").AsFloat(v.maxHp));
                v.hp             = std::clamp(vo.Get("hp").AsFloat(v.maxHp), 10.0f, v.maxHp);
                v.tint.x         = std::clamp(vo.Get("tintR").AsFloat(v.tint.x), 0.0f, 1.5f);
                v.tint.y         = std::clamp(vo.Get("tintG").AsFloat(v.tint.y), 0.0f, 1.5f);
                v.tint.z         = std::clamp(vo.Get("tintB").AsFloat(v.tint.z), 0.0f, 1.5f);
            }
        }
    }

    // v3.0: Restore egg anti-repeat history (backward-compatible with schema 240/250)
    const auto& eggArr = root.Get("recentEggSpots");
    if (eggArr.IsArray())
    {
        gp.recentEggSpots.clear();
        for (size_t i = 0; i < eggArr.aVal.size() && gp.recentEggSpots.size() < 48; ++i)
        {
            int idx = eggArr.aVal[i].AsInt(-1);
            if (idx >= 0 && idx < 64)
                gp.recentEggSpots.push_back(idx);
        }
    }

    // v3.0: Restore building destruction & multi-day construction progress
    const auto& dbArr = root.Get("destructibleBuildings");
    if (dbArr.IsArray())
    {
        gp.pendingLoadedBuildings.clear();
        bool anyMeshChange = false;
        for (size_t i = 0; i < dbArr.aVal.size(); ++i)
        {
            const auto& bo = dbArr.aVal[i];
            GameplayState::SavedBuildingState s;
            s.id = bo.Get("id").AsInt(-1);
            if (s.id < 0) continue;
            s.hp = std::max(0.0f, bo.Get("hp").AsFloat(0.0f));
            s.maxHp = std::max(100.0f, bo.Get("maxHp").AsFloat(2500.0f));
            s.damageStage = std::clamp(bo.Get("damageStage").AsInt(0), 0, 4);
            s.collapsing = bo.Get("collapsing").AsBool(false);
            s.collapsed = bo.Get("collapsed").AsBool(false);
            s.rebuildDaysDone = std::max(0.0f, bo.Get("rebuildDaysDone").AsFloat(0.0f));
            s.rebuildDaysTotal = std::max(0.5f, bo.Get("rebuildDaysTotal").AsFloat(4.5f));
            if (gp.destructibleBuildings.empty())
            {
                gp.pendingLoadedBuildings.push_back(s);
            }
            else if (s.id < static_cast<int>(gp.destructibleBuildings.size()))
            {
                auto& db = gp.destructibleBuildings[s.id];
                db.hp = std::clamp(s.hp, 0.0f, db.maxHp);
                db.damageStage = s.damageStage;
                db.collapsed = s.collapsed || s.collapsing;
                db.collapsing = false;
                db.collapseProgress = db.collapsed ? 1.0f : 0.0f;
                if (s.rebuildDaysTotal > 0.5f) db.rebuildDaysTotal = s.rebuildDaysTotal;
                db.rebuildDaysDone = std::clamp(s.rebuildDaysDone, 0.0f, db.rebuildDaysTotal);
                if (db.collapsed) anyMeshChange = true;
            }
        }
        if (anyMeshChange) gp.buildingMeshDirty = true;
    }

    return true;
}
