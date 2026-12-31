#pragma once
#include "InputUtil.h"
#include "globals.h"
#include "label_layout.h"
#include "rooms.h"
#include <map>
#include <array>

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
        { "Terminal", "Terminal" },
        { "Tool Refill Pack", "Tool Refill Pack" },
    };

    struct WorldESPItem
    {
        bool enabled = false;
        int renderDistance = 250;
        ImVec4 renderColor = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
        ImVec4 outlineColor = ImVec4(0.0f, 0.0f, 0.0f, 1.0f);
        int priority = 50; // 0 to 100, for when there isn't enough space for all labels
        bool anyZone = false; // the zone filter ignores it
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
        Rooms::Location location;

        WorldPickupItem(app::LG_PickupItem_Sync* pickupItem, float distance = -1.0f)
        {
            this->pickupItem = pickupItem;
            this->distance = distance;
        }

        void update()
        {
            this->state = app::LG_PickupItem_Sync_GetCurrentState(this->pickupItem, NULL);
            this->distance = app::Vector3_Distance(this->state.placement.position, G::localPlayer->fields.m_goodPosition, NULL);
            this->location = Rooms::GetLocation(this->state.placement.node);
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
        Rooms::Location location;
        int room = -1;
        bool isRoomSearched = false;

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
            // The game doesn't tell the artifact its room
            if (!this->isRoomSearched && Rooms::IsReady())
            {
                this->room = Rooms::FindRoom(this->state.placement.position);
                this->isRoomSearched = true;
            }
            this->location = Rooms::GetLocation(this->room);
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
        Rooms::Location location;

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
            this->location = Rooms::GetLocation(this->state.placement.node);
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
        Rooms::Location location;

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
            this->location = Rooms::GetLocation(this->state.placement.node);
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
        Rooms::Location location;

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
            this->location = Rooms::GetLocation(this->state.placement.node);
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
        Rooms::Location location;
        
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
            this->location = Rooms::GetLocation(this->state.placement.node);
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
        Rooms::Location location;

        WorldTerminalItem(app::LG_ComputerTerminal* terminalItem, float distance = -1.0f)
        {
            this->terminalItem = terminalItem;
            this->distance = distance;
        }

        void update()
        {
            this->distance = app::Vector3_Distance(terminalItem->fields.m_position, G::localPlayer->fields.m_goodPosition, NULL);
            this->location = Rooms::GetLocation(reinterpret_cast<app::LG_GenericTerminalItem*>(terminalItem->fields.m_terminalItem));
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
        Rooms::Location location;

        WorldHSUItem(app::LG_HSU* hsuItem)
        {
            this->hsuItem = hsuItem;
        }

        void update()
        {
            this->terminalItem = reinterpret_cast<app::LG_GenericTerminalItem*>(hsuItem->fields.m_terminalItem);
            this->position = app::LG_GenericTerminalItem_get_LocatorBeaconPosition(this->terminalItem, NULL);
            this->distance = app::Vector3_Distance(this->position, G::localPlayer->fields.m_goodPosition, NULL);
            this->location = Rooms::GetLocation(this->terminalItem);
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
        Rooms::Location location;

        WorldBulkheadDC(app::LG_BulkheadDoorController_Core* bulkheadDC)
        {
            this->bulkheadDC = bulkheadDC;
        }

        void update()
        {
            this->terminalItem = reinterpret_cast<app::LG_GenericTerminalItem*>(bulkheadDC->fields.m_terminalItem);
            this->position = app::LG_GenericTerminalItem_get_LocatorBeaconPosition(this->terminalItem, NULL);
            this->distance = app::Vector3_Distance(this->position, G::localPlayer->fields.m_goodPosition, NULL);
            this->location = Rooms::GetLocation(this->terminalItem);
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

    // What is shown of an enemy
    struct EnemyParts
    {
        bool box = true;
        bool healthBar = true;
        bool skeleton = true;
        bool name = true;
        bool type = true;
        bool health = true;
        bool distance = true;
        bool dot = false;
    };

    struct AgentESPSection
    {
        std::string type;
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

        // If this is off, the near parts are shown at any distance
        bool detailByDistance = false;
        int nearDistance = 25; // up to here it's near
        int midDistance = 60;
        EnemyParts nearParts;
        EnemyParts midParts = { .box = false, .type = false, .health = false };
        EnemyParts farParts = { .box = false, .healthBar = false, .skeleton = false, .type = false, .health = false, .dot = true };

        const EnemyParts& PartsAt(float distance) const
        {
            if (!detailByDistance || distance <= nearDistance)
                return nearParts;
            return distance <= midDistance ? midParts : farParts;
        }

        AgentESPSection(std::string type)
        {
            this->type = type;
        }
    };

    struct AgentESP
    {
        KeyBindToggle toggleKey;
        AgentESPSection visibleSec = AgentESPSection("Visible");
        AgentESPSection nonVisibleSec = AgentESPSection("NonVisible");
    };

    // One label for several things that are close together
    struct GroupSettings
    {
        bool enabled = false;
        float radius = 0.0f;   // how far they can be from the middle, in meters
        int minSize = 0;
        int startDistance = 0; // closer ones aren't grouped
        bool sameType = false; // only things with the same name
        bool expandAimedAt = true;
        int separatePriority = 70; // what is this important isn't grouped
    };

    // From the least to the most dangerous one
    enum class Threat
    {
        Sleeping,
        Awake,
        Scout,
        Boss,
    };

    // Colors that show how dangerous an enemy is, instead of the ones for visible and not visible enemies
    struct ThreatColors
    {
        bool enabled = false;
        std::array<ImVec4, 4> colors = { ImVec4(0.55f, 0.8f, 1.0f, 1.0f), ImVec4(1.0f, 0.35f, 0.25f, 1.0f), ImVec4(1.0f, 0.85f, 0.2f, 1.0f),
            ImVec4(0.9f, 0.45f, 1.0f, 1.0f) }; // for each Threat
        bool texts = true;
        bool boxes = true;
        bool skeletons = true;
        float hiddenBrightness = 0.8f; // of enemies that aren't visible
    };

    // Shows less of what is in other parts of the level
    struct ZoneFilter
    {
        enum class Area
        {
            Off,
            Zone,  // the player's one
            Doors, // everything that is at most maxDoors away
        };
        enum class Outside // what happens to everything else
        {
            Dim,
            Dots,
            Hide,
        };

        Area area = Area::Off;
        int maxDoors = 1;
        Outside outside = Outside::Dim;
        float opacity = 0.35f;

        bool IsOutside(const Rooms::Location& location) const
        {
            if (!location.known)
                return false;
            return (area == Area::Zone && !location.sameZone) || (area == Area::Doors && location.doors > maxDoors);
        }
    };

    // Everything that makes a crowded screen readable. All of it is off by default.
    struct Declutter
    {
        bool shortEnemyLabels = false; // "Striker 111m"
        bool shortItemLabels = false;

        bool itemDots = false; // far items are only dots
        int itemDotDistance = 60;
        int itemNamePriority = 70; // items this important keep their label

        // What is closest to the crosshair, and the aimbot's target, are shown in full detail at any distance
        bool focus = false;
        float focusRadius = 8.0f; // in percent of the screen height
        EnemyParts focusParts;

        bool fade = false;
        float minOpacity = 0.75f;
        bool scaleText = false;
        int minTextSize = 14;
        int maxTextSize = 16;
        int fadeStart = 25; // full opacity and size up to here
        int fadeEnd = 120;

        GroupSettings enemyGroups = { .radius = 8.0f, .minSize = 2, .startDistance = 30 };
        GroupSettings itemGroups = { .radius = 4.0f, .minSize = 2, .startDistance = 10 };

        ZoneFilter enemyZones;
        std::array<bool, 5> enemyAnyZone = { false, false, false, false, true }; // the types that the filter ignores
        bool scoutAnyZone = true;
        bool awakeAnyZone = true;
        ZoneFilter itemZones;

        LabelLayout::Overlap overlap = LabelLayout::Overlap::Allow;
        float maxLabelMove = 25.0f; // in percent of the screen height
        bool labelLines = true;     // from moved labels to what they belong to
        bool hiddenDots = true;     // where a label is hidden or part of a group, and nothing else is shown
        bool limitLabels = false;
        int maxLabels = 30;

        std::array<int, 5> enemyPriorities = { 30, 50, 60, 75, 90 }; // for each eEnemyType
        int lockedBoost = 100;
        int aimedAtBoost = 50;
        int awakeBoost = 20;
        int scoutBoost = 30;
        int closeBoost = 50; // right next to the player, and less the farther away it is
    };

    extern std::map<std::string, std::string> espItemsReverse;
    extern std::map<std::string, WorldESPItem*> espItemsMap;

    extern KeyBindToggle worldESPToggleKey;
    extern AgentESP enemyESP;
    extern Declutter declutter;
    extern ThreatColors threatColors;

    extern std::vector<WorldPickupItem> worldItems;
    extern std::vector<WorldArtifactItem> worldArtifacts;
    extern std::vector<WorldCarryItem> worldCarryItems;
    extern std::vector<WorldKeyItem> worldKeys;
    extern std::vector<WorldGenericItem> worldGenerics;
    extern std::vector<WorldResourceItem> worldResourcePacks;
    extern std::vector<WorldHSUItem> worldHSUItems;

    extern std::vector<WorldBulkheadDC> worldBulkheadDCs;
    extern std::vector<WorldTerminalItem> worldTerminals;

    void Init();
    int GetDefaultPriority(const std::string& itemCode);
    bool IsObjectiveItem(const std::string& itemCode); // needed to finish the level
    // Turns the declutter features on, with settings that work well in crowded levels. What is shown of near enemies
    // stays the same, so turning them off again brings back the old look.
    void UseSuggestedDeclutter();
    void UseSuggestedDeclutter(Declutter& declutter, AgentESPSection& visibleSec, AgentESPSection& nonVisibleSec);
    // Turns them off, but keeps their settings
    void TurnOffDeclutter();
    void UpdateInput();
}
