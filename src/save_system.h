#pragma once
#include "gameplay.h"
#include <string>

class SaveSystem
{
public:
    static bool Save(const std::string& savePath, const GameplayState& gp, float timeOfDay);
    static bool Load(const std::string& savePath, GameplayState& gp, float& outTimeOfDay);
};
