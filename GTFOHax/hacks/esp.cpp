#include "esp.h"

namespace ESP
{
    std::map<std::string, std::string> espItemsReverse;
    std::map<std::string, WorldESPItem*> espItemsMap;

    KeyBindToggle worldESPToggleKey;

    AgentESP enemyESP;
    Declutter declutter;

    KeyBind revealKey;
    bool revealAll = false;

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
            temp->importance = GetDefaultImportance((*it).first);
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

    Importance GetDefaultImportance(const std::string& itemCode)
    {
        if (IsObjectiveItem(itemCode))
            return Importance::High;
        for (const char* code : { "Ammo Pack", "MediPack", "Tool Refill Pack", "Disinfection Pack", "Terminal" })
            if (itemCode == code)
                return Importance::Normal;
        return espItems.contains(itemCode) ? Importance::Low : Importance::Normal; // artifacts and consumables
    }

    void UpdateInput()
    {
        worldESPToggleKey.handleToggle();
        enemyESP.toggleKey.handleToggle();
        // In the menu, it has to be clear what the settings do
        revealAll = revealKey.isDown() && !revealKey.isWaiting() && !G::showMenu;
    }
}
