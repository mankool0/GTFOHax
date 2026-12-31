#include "esp.h"

namespace ESP
{
    std::map<std::string, std::string> espItemsReverse;
    std::map<std::string, WorldESPItem*> espItemsMap;

    KeyBindToggle worldESPToggleKey;

    AgentESP enemyESP;
    Declutter declutter;
    ThreatColors threatColors;

    std::vector<WorldPickupItem> worldItems;
    std::vector<WorldArtifactItem> worldArtifacts;
    std::vector<WorldCarryItem> worldCarryItems;
    std::vector<WorldKeyItem> worldKeys;
    std::vector<WorldGenericItem> worldGenerics;
    std::vector<WorldResourceItem> worldResourcePacks;
    std::vector<WorldHSUItem> worldHSUItems;

    std::vector<WorldBulkheadDC> worldBulkheadDCs;
    std::vector<WorldTerminalItem> worldTerminals;

    void Init()
    {
        for (auto it = espItems.begin(); it != espItems.end(); ++it)
        {
            WorldESPItem* temp = new WorldESPItem();
            temp->priority = GetDefaultPriority((*it).first);
            temp->anyZone = IsObjectiveItem((*it).first);
            espItemsMap.insert(std::pair<std::string, WorldESPItem*>((*it).first, temp));

            espItemsReverse.insert(std::pair<std::string, std::string>((*it).second, (*it).first));
        }
    }

    bool IsObjectiveItem(const std::string& itemCode)
    {
        for (const char* code : { "BULKHEAD_KEY", "KEYCARD", "HSU", "Personnel ID", "Partial Decoder", "Cryo Hardcase", "Power Cell", "Cargo Crate",
                 "Cargo Crate High Security", "Collection Case", "DATA_CUBE", "DATA SPHERE", "Hard drive", "Micro Drive", "GLP Hormone", "OSIP Hormone",
                 "Plant Sample", "NEONATE_HSU", "IMPRINTED NEONATE HSU", "MATTER_WAVE_PROJECTOR", "Bulkhead" })
            if (itemCode == code)
                return true;
        return false;
    }

    int GetDefaultPriority(const std::string& itemCode)
    {
        if (IsObjectiveItem(itemCode))
            return 80;
        for (const char* code : { "Ammo Pack", "MediPack", "Tool Refill Pack", "Disinfection Pack" })
            if (itemCode == code)
                return 60;
        if (itemCode == "Terminal")
            return 40;
        if (itemCode.starts_with("artifact_"))
            return 20;
        if (itemCode == "Glow Stick")
            return 10;
        return espItems.contains(itemCode) ? 30 : WorldESPItem().priority; // consumables
    }

    // The parts that are in both, and the dot of the second one
    static EnemyParts Common(const EnemyParts& lhs, const EnemyParts& rhs)
    {
        EnemyParts parts;
        for (bool EnemyParts::* part : { &EnemyParts::box, &EnemyParts::healthBar, &EnemyParts::skeleton, &EnemyParts::name, &EnemyParts::type,
                 &EnemyParts::health, &EnemyParts::distance })
            parts.*part = lhs.*part && rhs.*part;
        parts.dot = rhs.dot;
        return parts;
    }

    void UseSuggestedDeclutter()
    {
        UseSuggestedDeclutter(declutter, enemyESP.visibleSec, enemyESP.nonVisibleSec);
    }

    void UseSuggestedDeclutter(Declutter& declutter, AgentESPSection& visibleSec, AgentESPSection& nonVisibleSec)
    {
        declutter = Declutter();
        declutter.shortEnemyLabels = declutter.shortItemLabels = true;
        declutter.itemDots = true;
        declutter.focus = true;
        declutter.fade = declutter.scaleText = true;
        declutter.enemyGroups.enabled = declutter.itemGroups.enabled = true;
        declutter.enemyZones.area = declutter.itemZones.area = ZoneFilter::Area::Doors;
        declutter.overlap = LabelLayout::Overlap::Move;
        declutter.limitLabels = true;

        for (AgentESPSection* section : { &visibleSec, &nonVisibleSec })
        {
            const AgentESPSection suggested(section->type);
            section->detailByDistance = true;
            section->nearDistance = suggested.nearDistance;
            section->midDistance = suggested.midDistance;
            // What the user doesn't want to see up close isn't added at a distance either
            section->midParts = Common(section->nearParts, suggested.midParts);
            section->farParts = Common(section->nearParts, suggested.farParts);
        }
        declutter.focusParts = visibleSec.nearParts;
    }

    void TurnOffDeclutter()
    {
        declutter.shortEnemyLabels = declutter.shortItemLabels = false;
        declutter.itemDots = false;
        declutter.focus = false;
        declutter.fade = declutter.scaleText = false;
        declutter.enemyGroups.enabled = declutter.itemGroups.enabled = false;
        declutter.enemyZones.area = declutter.itemZones.area = ZoneFilter::Area::Off;
        declutter.overlap = LabelLayout::Overlap::Allow;
        declutter.limitLabels = false;
        enemyESP.visibleSec.detailByDistance = enemyESP.nonVisibleSec.detailByDistance = false;
    }

    void UpdateInput()
    {
        worldESPToggleKey.handleToggle();
        enemyESP.toggleKey.handleToggle();
    }
}
