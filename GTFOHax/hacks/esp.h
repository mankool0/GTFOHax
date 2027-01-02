#pragma once
#include "InputUtil.h"
#include "globals.h"
#include "i18n/i18n.h"
#include <map>

namespace ESP
{
    static std::map<std::string, std::string> espItems = {
        { "Ammo Pack", "Ammo Pack" },
        { "artifact_muted", "Artifact - Muted" },
        { "artifact_bold", "Artifact - Bold" },
        { "artifact_aggressive", "Artifact - Aggressive" },
        { "Bulkhead", "Bulkhead" },
        { "BULKHEAD_KEY", "Bulkhead Key" },
        { "Cargo Crate", "Cargo Crate" },
        { "Cargo Crate High Security", "Cargo Crate HISEC" },
        { "Collection Case", "Collection Case" },
        { "Cryo Hardcase", "Cryogenic Case" },
        { "C-Foam Grenade", "C-Foam Grenade" },
        { "C-Foam Tripmine", "C-Foam Trip Mine" },
        { "DATA_CUBE", "Data Cube" },
        { "DATA SPHERE", "Data Sphere" },
        { "Disinfection Pack", "Disinfection Pack" },
        { "Explosive Trip Mine", "Explosive Trip Mine" },
        { "Fog Repeller", "Fog Repeller" },
        { "Fog Repeller Turbine", "Fog Repeller Turbine" },
        { "Glow Stick", "Glow Stick" },
        { "GLP Hormone", "GLP Canister" },
        { "Hard drive", "Hard Drive" },
        { "HSU", "HSU" },
        { "I2-LP Syringe", "I2-LP Syringe"},
        { "IIx Syringe", "IIx Syringe"},
        { "IMPRINTED NEONATE HSU", "Imprinted Neonate HSU" },
        { "KEYCARD", "Keycard" },
        { "Lock Melter", "Lock Melter" },
        { "Long Range Flashlight", "Long Range Flashlight" },
        { "MATTER_WAVE_PROJECTOR", "Matter Wave Projector" },
        { "MediPack", "MediPack" },
        { "Micro Drive", "Micro Drive" },
        { "NEONATE_HSU", "Neonate HSU" },
        { "OSIP Hormone", "OSIP Hormone" },
        { "Partial Decoder", "Partial Decoder" },
        { "Personnel ID", "Personnel ID" },
        { "Plant Sample", "Plant Sample" },
        { "Power Cell", "Power Cell" },
        { "Security Door", "Security Door" },
        { "Terminal", "Terminal" },
        { "Tool Refill Pack", "Tool Refill Pack" },
    };

    struct WorldESPItem
    {
        bool enabled = false;
        int renderDistance = 250;
        ImVec4 renderColor = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
        ImVec4 outlineColor = ImVec4(0.0f, 0.0f, 0.0f, 1.0f);
        bool alwaysNamed = false; // also if far items are only dots
    };

    // True while the wrapped Unity object is still alive (op_Implicit also catches
    // destroyed-but-not-yet-GC'd objects), checked before we dereference it in update().
    template <typename T>
    inline bool IsUnityObjectAlive(T* obj)
    {
        return obj && app::Object_1_op_Implicit(reinterpret_cast<app::Object_1*>(obj), NULL);
    }

    struct WorldPickupItem
    {
        app::LG_PickupItem_Sync* pickupItem;
        app::pPickupItemState state;
        float distance;

        WorldPickupItem(app::LG_PickupItem_Sync* pickupItem, float distance = -1.0f)
        {
            this->pickupItem = pickupItem;
            this->distance = distance;
        }

        void update()
        {
            this->state = app::LG_PickupItem_Sync_GetCurrentState(this->pickupItem, NULL);
            this->distance = app::Vector3_Distance(this->state.placement.position, G::localPlayer->fields.m_goodPosition, NULL);
        }

        bool alive() const
        {
            return IsUnityObjectAlive(pickupItem);
        }

        bool operator>(const WorldPickupItem& rhs) const
        {
            return this->distance > rhs.distance;
        }
    };

    struct WorldArtifactItem
    {
        app::ArtifactPickup_Core* artifactItem;
        app::LG_PickupItem_Sync* pickupItem;
        app::pPickupItemState state;
        float distance;

        WorldArtifactItem(app::ArtifactPickup_Core* artifactItem, float distance = -1.0f)
        {
            this->artifactItem = artifactItem;
            this->distance = distance;
        }

        void update()
        {
            this->pickupItem = reinterpret_cast<app::LG_PickupItem_Sync*>(artifactItem->fields.m_sync);
            this->state = app::LG_PickupItem_Sync_GetCurrentState(this->pickupItem, NULL);
            this->distance = app::Vector3_Distance(this->state.placement.position, G::localPlayer->fields.m_goodPosition, NULL);
        }

        bool alive() const
        {
            return IsUnityObjectAlive(artifactItem) && artifactItem->fields.m_sync;
        }

        bool operator>(const WorldArtifactItem& rhs) const
        {
            return this->distance > rhs.distance;
        }
    };

    struct WorldCarryItem
    {
        app::CarryItemPickup_Core* carryItem;
        app::LG_PickupItem_Sync* pickupItem;
        app::pPickupItemState state;
        float distance;

        WorldCarryItem(app::CarryItemPickup_Core* carryItem, float distance = -1.0f)
        {
            this->carryItem = carryItem;
            this->distance = distance;
        }

        void update()
        {
            this->pickupItem = reinterpret_cast<app::LG_PickupItem_Sync*>(carryItem->fields.m_sync);
            this->state = app::LG_PickupItem_Sync_GetCurrentState(this->pickupItem, NULL);
            this->distance = app::Vector3_Distance(this->state.placement.position, G::localPlayer->fields.m_goodPosition, NULL);
        }

        bool alive() const
        {
            return IsUnityObjectAlive(carryItem) && carryItem->fields.m_sync;
        }

        bool operator>(const WorldCarryItem& rhs) const
        {
            return this->distance > rhs.distance;
        }
    };

    struct WorldKeyItem
    {
        app::KeyItemPickup_Core* keyItem;
        app::LG_PickupItem_Sync* pickupItem;
        app::pPickupItemState state;
        float distance;

        WorldKeyItem(app::KeyItemPickup_Core* keyItem, float distance = -1.0f)
        {
            this->keyItem = keyItem;
            this->distance = distance;
        }
        
        void update()
        {
            this->pickupItem = reinterpret_cast<app::LG_PickupItem_Sync*>(keyItem->fields.m_sync);
            this->state = app::LG_PickupItem_Sync_GetCurrentState(this->pickupItem, NULL);
            this->distance = app::Vector3_Distance(this->state.placement.position, G::localPlayer->fields.m_goodPosition, NULL);
        }

        bool alive() const
        {
            return IsUnityObjectAlive(keyItem) && keyItem->fields.m_sync;
        }

        bool operator>(const WorldKeyItem& rhs) const
        {
            return this->distance > rhs.distance;
        }
    };

    struct WorldGenericItem
    {
        app::GenericSmallPickupItem_Core* genericItem;
        app::LG_PickupItem_Sync* pickupItem;
        app::pPickupItemState state;
        float distance;

        WorldGenericItem(app::GenericSmallPickupItem_Core* genericItem, float distance = -1.0f)
        {
            this->genericItem = genericItem;
            this->distance = distance;
        }
        
        void update()
        {
            this->pickupItem = reinterpret_cast<app::LG_PickupItem_Sync*>(genericItem->fields.m_sync);
            this->state = app::LG_PickupItem_Sync_GetCurrentState(this->pickupItem, NULL);
            this->distance = app::Vector3_Distance(this->state.placement.position, G::localPlayer->fields.m_goodPosition, NULL);
        }

        bool alive() const
        {
            return IsUnityObjectAlive(genericItem) && genericItem->fields.m_sync;
        }

        bool operator>(const WorldGenericItem& rhs) const
        {
            return this->distance > rhs.distance;
        }
    };

    struct WorldResourceItem
    {
        app::ResourcePackPickup* resourceItem;
        app::LG_PickupItem_Sync* pickupItem;
        app::pPickupItemState state;
        float distance;
        
        WorldResourceItem(app::ResourcePackPickup* resourceItem, float distance = -1.0f)
        {
            this->resourceItem = resourceItem;
            this->distance = distance;
        }
        
        void update()
        {
            this->pickupItem = reinterpret_cast<app::LG_PickupItem_Sync*>(resourceItem->fields.m_sync);
            this->state = app::LG_PickupItem_Sync_GetCurrentState(this->pickupItem, NULL);
            this->distance = app::Vector3_Distance(this->state.placement.position, G::localPlayer->fields.m_goodPosition, NULL);
        }

        bool alive() const
        {
            return IsUnityObjectAlive(resourceItem) && resourceItem->fields.m_sync;
        }

        bool operator>(const WorldResourceItem& rhs) const
        {
            return this->distance > rhs.distance;
        }
    };

    struct WorldTerminalItem
    {
        app::LG_ComputerTerminal* terminalItem;
        float distance;

        WorldTerminalItem(app::LG_ComputerTerminal* terminalItem, float distance = -1.0f)
        {
            this->terminalItem = terminalItem;
            this->distance = distance;
        }

        void update()
        {
            this->distance = app::Vector3_Distance(terminalItem->fields.m_position, G::localPlayer->fields.m_goodPosition, NULL);
        }

        bool alive() const
        {
            return IsUnityObjectAlive(terminalItem);
        }

        bool operator>(const WorldTerminalItem& rhs) const
        {
            return this->distance > rhs.distance;
        }
    };

    struct WorldHSUItem
    {
        app::LG_HSU* hsuItem;
        app::LG_GenericTerminalItem* terminalItem;
        app::Vector3 position;
        float distance;

        WorldHSUItem(app::LG_HSU* hsuItem)
        {
            this->hsuItem = hsuItem;
        }

        void update()
        {
            this->terminalItem = reinterpret_cast<app::LG_GenericTerminalItem*>(hsuItem->fields.m_terminalItem);
            this->position = app::LG_GenericTerminalItem_get_LocatorBeaconPosition(this->terminalItem, NULL);
            this->distance = app::Vector3_Distance(this->position, G::localPlayer->fields.m_goodPosition, NULL);
        }

        bool alive() const
        {
            return IsUnityObjectAlive(hsuItem) && hsuItem->fields.m_terminalItem;
        }

        bool operator>(const WorldHSUItem& rhs) const
        {
            return this->distance > rhs.distance;
        }
    };

    struct WorldBulkheadDC
    {
        app::LG_BulkheadDoorController_Core* bulkheadDC;
        app::LG_GenericTerminalItem* terminalItem;
        app::Vector3 position;
        float distance;

        WorldBulkheadDC(app::LG_BulkheadDoorController_Core* bulkheadDC)
        {
            this->bulkheadDC = bulkheadDC;
        }

        void update()
        {
            this->terminalItem = reinterpret_cast<app::LG_GenericTerminalItem*>(bulkheadDC->fields.m_terminalItem);
            this->position = app::LG_GenericTerminalItem_get_LocatorBeaconPosition(this->terminalItem, NULL);
            this->distance = app::Vector3_Distance(this->position, G::localPlayer->fields.m_goodPosition, NULL);
        }

        bool alive() const
        {
            return IsUnityObjectAlive(bulkheadDC) && bulkheadDC->fields.m_terminalItem;
        }

        bool operator>(const WorldBulkheadDC& rhs) const
        {
            return this->distance > rhs.distance;
        }
    };

    // The texts are only made again when one of the values in State changes
    struct WorldSecurityDoor
    {
        struct State
        {
            app::eDoorStatus__Enum status = app::eDoorStatus__Enum::None;
            const void* key = nullptr;
            const void* generator = nullptr;
            const void* bulkheadDC = nullptr;
            const void* puzzle = nullptr;
            bool puzzleSolved = false;
            bool checkpoint = false;
            bool enemiesBehind = false;
            I18N::Language language = I18N::Language::English;

            bool operator==(const State&) const = default;
        };

        app::LG_SecurityDoor* door;
        app::Vector3 position{};
        float distance = -1.0f;
        State state;
        std::string name; // where it leads
        std::string need; // what it takes to open it

        WorldSecurityDoor(app::LG_SecurityDoor* door)
        {
            this->door = door;
        }

        void update();

        bool alive() const
        {
            return IsUnityObjectAlive(door) && door->fields.m_locks;
        }

        bool isOpen() const
        {
            return state.status == app::eDoorStatus__Enum::Open || state.status == app::eDoorStatus__Enum::Destroyed;
        }

        bool operator>(const WorldSecurityDoor& rhs) const
        {
            return this->distance > rhs.distance;
        }
    };

    // Something that is shown of an enemy
    struct EnemyPart
    {
        static constexpr int NO_LIMIT = 500; // it's shown as far away as the enemy is

        bool enabled = true;
        int maxDistance = NO_LIMIT;

        bool IsShownAt(float enemyDistance) const
        {
            return enabled && (maxDistance >= NO_LIMIT || enemyDistance <= maxDistance);
        }
    };

    struct AgentESPSection
    {
        bool show = true;
        
        ImVec4 boxesColor = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
        ImVec4 boxesOutlineColor = ImVec4(0.0f, 0.0f, 0.0f, 1.0f);

        int healthBarThickness = 3;
        bool healthBarText = true;
        bool healthBarTextFull = true;
        ImVec4 healthBarTextColor = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
        ImVec4 healthBarTextOutlineColor = ImVec4(0.0f, 0.0f, 0.0f, 1.0f);
        
        bool showInfo = true; // all texts except the one at the health bar
        ImVec4 textColor = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
        ImVec4 textOutlineColor = ImVec4(0.0f, 0.0f, 0.0f, 1.0f);
        
        int renderDistance = 250;

        ImVec4 skeletonColor = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
        float skeletonThickness = 1.0f;

        EnemyPart box;
        EnemyPart healthBar;
        EnemyPart skeleton = { .maxDistance = 250 };
        EnemyPart name;
        EnemyPart type;
        EnemyPart health;
        EnemyPart distance;
        EnemyPart state = { .enabled = false }; // asleep, noticing somebody, awake, or what a scout does
    };

    // How one of these states looks
    struct StateLook
    {
        ImVec4 color;    // of the plate behind the text, or of the text where there is no plate
        EnemyPart plate; // for what has to be seen without reading it
    };

    // What happens to enemies that can't reach the player
    enum class OutOfReach
    {
        Normal,
        Dimmed,
        Hidden,
    };

    struct AgentESP
    {
        KeyBindToggle toggleKey;
        OutOfReach outOfReach = OutOfReach::Normal;
        bool aimDetails = false; // what is aimed at shows everything that is turned on, at any distance
        AgentESPSection visibleSec;
        AgentESPSection nonVisibleSec;

        StateLook asleep = { ImColor(130, 190, 255), { .enabled = false } };
        // All sleeping enemies nearby do this every few seconds, even behind walls. The game itself shows their glow up to
        // this distance, so the plates don't distract from the ones that matter.
        StateLook noticing = { ImColor(255, 220, 0), { .maxDistance = 16 } };
        StateLook awake = { ImColor(255, 150, 60), { .enabled = false } };
        StateLook patrolling = { ImColor(130, 190, 255), { .enabled = false } };
        StateLook feelers = { ImColor(255, 220, 0) };
        StateLook screaming = { ImColor(255, 70, 50) };
    };

    extern std::map<std::string, std::string> espItemsReverse;
    extern std::map<std::string, WorldESPItem*> espItemsMap;

    extern KeyBindToggle worldESPToggleKey;
    extern bool itemDots; // far items are only dots
    extern int itemDotDistance;
    constexpr int MIN_TEXT_SIZE = 10;
    constexpr int MAX_TEXT_SIZE = 28;
    extern int textSize; // for enemies and items
    extern AgentESP enemyESP;

    // While it's down, everything that is turned on is shown, at any distance and without what makes less of it visible
    extern KeyBind revealKey;
    extern bool revealAll;

    extern std::vector<WorldPickupItem> worldItems;
    extern std::vector<WorldArtifactItem> worldArtifacts;
    extern std::vector<WorldCarryItem> worldCarryItems;
    extern std::vector<WorldKeyItem> worldKeys;
    extern std::vector<WorldGenericItem> worldGenerics;
    extern std::vector<WorldResourceItem> worldResourcePacks;
    extern std::vector<WorldHSUItem> worldHSUItems;

    extern std::vector<WorldBulkheadDC> worldBulkheadDCs;
    extern std::vector<WorldSecurityDoor> worldSecurityDoors;
    extern std::vector<WorldTerminalItem> worldTerminals;

    void Init();
    bool IsObjectiveItem(const std::string& itemCode); // needed to finish the level
    void UpdateInput();
}
