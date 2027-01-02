#include "esp.h"
#include "config/config.h"

namespace ESP
{
    std::map<std::string, std::string> espItemsReverse;
    std::map<std::string, WorldESPItem*> espItemsMap;

    KeyBindToggle worldESPToggleKey;

    bool itemDots = false;
    int itemDotDistance = 60;
    int textSize = 14;

    AgentESP enemyESP;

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
    std::vector<WorldSecurityDoor> worldSecurityDoors;
    std::vector<WorldTerminalItem> worldTerminals;

    void Init()
    {
        for (auto it = espItems.begin(); it != espItems.end(); ++it)
        {
            WorldESPItem* temp = new WorldESPItem();
            temp->alwaysNamed = IsObjectiveItem((*it).first);
            espItemsMap.insert(std::pair<std::string, WorldESPItem*>((*it).first, temp));

            espItemsReverse.insert(std::pair<std::string, std::string>((*it).second, (*it).first));
        }
    }

    bool IsObjectiveItem(const std::string& itemCode)
    {
        for (const char* code : { "BULKHEAD_KEY", "KEYCARD", "HSU", "Personnel ID", "Partial Decoder", "Cryo Hardcase", "Power Cell", "Cargo Crate",
                 "Cargo Crate High Security", "Collection Case", "DATA_CUBE", "DATA SPHERE", "Hard drive", "Micro Drive", "GLP Hormone", "OSIP Hormone",
                 "Plant Sample", "NEONATE_HSU", "IMPRINTED NEONATE HSU", "MATTER_WAVE_PROJECTOR", "Bulkhead", "Security Door" })
            if (itemCode == code)
                return true;
        return false;
    }

    void UpdateInput()
    {
        Config::HandleToggle(worldESPToggleKey, "esp_world_esp");
        Config::HandleToggle(enemyESP.toggleKey, "esp_enemy_esp");
        // In the menu, it has to be clear what the settings do
        revealAll = revealKey.isDown() && !revealKey.isWaiting() && !G::showMenu;
    }
}
