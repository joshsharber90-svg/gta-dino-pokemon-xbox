#include "save_system.h"
#include "asset_resolver.h"
#include "mini_json.h"
#include <algorithm>

// v2.2.0 save schema. Saves written before v2.2.0 (no "saveSchema" or < 230) are ignored so every
// player starts fresh at the beginning when v2.2.0.0 is installed.
static constexpr int kSaveSchemaVersion = 240;

bool SaveSystem::Save(const std::string& savePath, const GameplayState& gp, float timeOfDay)
{
    mjson::Value root = mjson::Value::Obj();
    root["version"] = mjson::Value::Str("2.4.0.0");
    root["saveSchema"] = mjson::Value::Num(kSaveSchemaVersion);
    root["careerChapter"] = mjson::Value::Num(gp.careerChapter);
    root["careerActive"] = mjson::Value::Bool(gp.careerActive);
    root["careerProgress"] = mjson::Value::Num(gp.careerProgress);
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

        mjson::Value dinosArr = mjson::Value::Arr();
        for (const auto& d : p.dinos)
        {
            mjson::Value dd = mjson::Value::Obj();
            dd["speciesIdx"] = mjson::Value::Num(d.speciesIdx);
            dd["stage"] = mjson::Value::Num(d.stage);
            dd["xp"] = mjson::Value::Num(d.xp);
            dd["hp"] = mjson::Value::Num(d.hp);
            dd["maxHp"] = mjson::Value::Num(d.maxHp);
            dd["hunger"] = mjson::Value::Num(d.hunger);
            dd["rest"] = mjson::Value::Num(d.rest);
            dd["armorTier"] = mjson::Value::Num(d.armorTier);
            dd["isEgg"] = mjson::Value::Bool(d.isEgg);
            dd["following"] = mjson::Value::Bool(d.following);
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

    return AssetResolver::WriteTextFileAtomic(savePath, mjson::Serialize(root));
}

bool SaveSystem::Load(const std::string& savePath, GameplayState& gp, float& outTimeOfDay)
{
    std::string raw;
    if (!AssetResolver::ReadTextFile(savePath, raw)) return false;
    mjson::Value root;
    if (!mjson::Parse(raw, root) || !root.IsObject()) return false;

    if (root.Get("saveSchema").AsInt(0) < kSaveSchemaVersion)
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
                    d.armorTier = std::clamp(dd.Get("armorTier").AsInt(0), 0, 3);
                    d.isEgg = dd.Get("isEgg").AsBool(false);
                    d.following = dd.Get("following").AsBool(true);
                    d.pos = { dd.Get("x").AsFloat(p.pos.x + 3.0f), 0.0f, dd.Get("z").AsFloat(p.pos.z) };
                    p.dinos.push_back(d);
                }
                p.activeDinoIdx = 0;
            }
        }
    }

    gp.careerChapter = std::clamp(root.Get("careerChapter").AsInt(0), 0, std::max(0, static_cast<int>(gp.careerChapters.size())));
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
    return true;
}
