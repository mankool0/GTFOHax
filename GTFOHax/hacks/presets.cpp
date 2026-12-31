#include "presets.h"

namespace ESP
{
    PresetSettings GetBuiltInPreset(Preset preset)
    {
        PresetSettings settings;
        const auto isSupply = [](const std::string& code) {
            return code == "Ammo Pack" || code == "MediPack" || code == "Tool Refill Pack" || code == "Disinfection Pack";
        };
        for (const auto& [code, unused] : espItemsMap)
        {
            WorldESPItem& item = settings.items[code];
            item.priority = GetDefaultPriority(code);
            item.anyZone = IsObjectiveItem(code);
            switch (preset)
            {
            case Preset::Combat:
                item.enabled = isSupply(code);
                item.renderDistance = 40;
                break;
            case Preset::Stealth:
                item.enabled = isSupply(code) || IsObjectiveItem(code) || code == "Terminal";
                item.renderDistance = 60;
                break;
            case Preset::Loot:
                item.enabled = true;
                break;
            case Preset::Everything:
                item.enabled = true;
                item.renderDistance = 500;
                break;
            default:
                break;
            }
        }
        if (preset == Preset::Own)
            return settings;

        Declutter& declutter = settings.declutter;
        AgentESPSection* const sections[] = { &settings.visibleSec, &settings.nonVisibleSec };
        for (AgentESPSection* section : sections)
        {
            switch (preset)
            {
            case Preset::Combat:
                section->renderDistance = 150;
                break;
            case Preset::Stealth:
                section->renderDistance = 120;
                section->nearParts = { .box = false, .healthBar = false, .type = false, .health = false };
                break;
            case Preset::Loot:
                section->renderDistance = 60;
                section->nearParts = { .box = false, .healthBar = false, .type = false, .health = false };
                break;
            default:
                section->renderDistance = 500;
                break;
            }
        }
        UseSuggestedDeclutter(declutter, settings.visibleSec, settings.nonVisibleSec);
        if (preset == Preset::Loot)
            declutter.itemDotDistance = 100;
        if (preset == Preset::Everything)
        {
            declutter.itemDots = false;
            declutter.limitLabels = false;
            declutter.enemyZones.area = declutter.itemZones.area = ZoneFilter::Area::Off;
        }
        return settings;
    }
}
