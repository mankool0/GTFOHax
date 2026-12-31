#pragma once
#include "esp.h"
#include <array>

namespace ESP
{
    // Which ESP settings are used. Every preset has its own ones for what is shown, but colors, keys and the switches
    // of the world and enemy ESP are the same for all of them.
    enum class Preset
    {
        Own, // the user's settings, which don't have built-in ones
        Combat,
        Stealth,
        Loot,
        Everything,
    };
    constexpr size_t PRESET_COUNT = 5;

    struct PresetSettings
    {
        std::map<std::string, WorldESPItem> items;
        AgentESPSection visibleSec = AgentESPSection("Visible");
        AgentESPSection nonVisibleSec = AgentESPSection("NonVisible");
        Declutter declutter;
    };

    // What a preset looks like until the user changes it. It has the same items as espItemsMap.
    PresetSettings GetBuiltInPreset(Preset preset);
}
