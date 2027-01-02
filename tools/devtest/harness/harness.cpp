// Test-only automation for running a GTFO host and client on one PC, with no Steam and no internet.
// Loaded by the Steam emulator from steam_settings/load_dlls. Never ship this with the mod.
//
// Everything game-side runs from the GameStateManager.Update hook, i.e. on Unity's main thread.
// The launcher talks to us through files in GTFODEV_DIR:
//   <role>.events   we append one line per event
//   <role>.cmd      the launcher writes one command; we delete the file when we pick it up
//   <role>.alive    rewritten twice a second while the main thread runs
//   lobby           the host writes its lobby id here, the client joins it
// Before windows.h: its macros (ERROR, ERROR_SUCCESS...) break the game's enums
#include "game_api.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "MinHook.h"

using State = app::eGameStateName__Enum;

namespace
{
    std::string Env(const char* name, const char* fallback = "")
    {
        const char* v = std::getenv(name);
        return v && *v ? v : fallback;
    }

    const std::string g_dir = Env("GTFODEV_DIR");
    const std::string g_role = Env("GTFODEV_ROLE");
    const bool g_isHost = g_role == "host";
    const std::string g_modPath = Env("GTFODEV_MOD");
    const int g_rundown = std::atoi(Env("GTFODEV_RUNDOWN", "0").c_str());
    const int g_tier = std::atoi(Env("GTFODEV_TIER", "1").c_str());
    const int g_index = std::atoi(Env("GTFODEV_INDEX", "0").c_str());
    const int g_players = std::atoi(Env("GTFODEV_PLAYERS", "2").c_str());
    const bool g_autoStart = Env("GTFODEV_AUTOSTART", "1") == "1";
    const bool g_godMode = Env("GTFODEV_GOD", "0") == "1";
    const bool g_waits = Env("GTFODEV_WAITS", "0") == "1";
    const int g_seed = std::atoi(Env("GTFODEV_SEED", "0").c_str());

    double Now()
    {
        using namespace std::chrono;
        return duration<double>(steady_clock::now().time_since_epoch()).count();
    }

    void Event(const std::string& line)
    {
        static const double start = Now();
        char stamp[32];
        std::snprintf(stamp, sizeof(stamp), "%8.2f ", Now() - start);
        std::ofstream(g_dir + "/" + g_role + ".events", std::ios::app) << stamp << line << "\n";
    }

    const char* StateName(State s)
    {
        static const char* names[] = { "Inactive", "Startup", "Offline", "FakeLobby", "NoLobby", "Lobby",
            "Generating", "ReadyToStopElevatorRide", "StopElevatorRide", "ReadyToStartLevel", "InLevel",
            "AfterLevel", "Slim", "CaptureRecall", "ExpeditionSuccess", "ExpeditionFail", "ExpeditionAbort" };
        const auto i = static_cast<size_t>(s);
        return i < std::size(names) ? names[i] : "?";
    }

    std::string Str(app::String* s)
    {
        if (!s)
            return "";
        const int len = s->fields.m_stringLength;
        const auto* chars = reinterpret_cast<const wchar_t*>(&s->fields.m_firstChar);
        const int size = WideCharToMultiByte(CP_UTF8, 0, chars, len, nullptr, 0, nullptr, nullptr);
        std::string out(size, '\0');
        WideCharToMultiByte(CP_UTF8, 0, chars, len, out.data(), size, nullptr, nullptr);
        return out;
    }

    app::String* NewStr(const char* s) { return reinterpret_cast<app::String*>(il2cpp_string_new(s)); }

    const Il2CppClass* FindClass(const char* ns, const char* name)
    {
        size_t count = 0;
        const Il2CppAssembly** assemblies = il2cpp_domain_get_assemblies(il2cpp_domain_get(), &count);
        for (size_t i = 0; i < count; i++)
        {
            if (auto* k = il2cpp_class_from_name(il2cpp_assembly_get_image(assemblies[i]), ns, name))
                return k;
        }
        return nullptr;
    }

    // Lists every level in the game data, so the launcher can turn "R8D1" into ids.
    void DumpLevels()
    {
        auto* wrapper = (*app::GameDataBlockBase_1_RundownDataBlock___TypeInfo)->static_fields->Wrapper;
        if (!wrapper || !wrapper->fields._Blocks_k__BackingField)
            return;
        auto* blocks = wrapper->fields._Blocks_k__BackingField;
        std::ofstream out(g_dir + "/levels.tsv");
        for (int i = 0; i < blocks->fields._size; i++)
        {
            auto* block = blocks->fields._items->vector[i];
            app::List_1_GameData_ExpeditionInTierData_* tiers[] = {
                block->fields._TierA_k__BackingField, block->fields._TierB_k__BackingField,
                block->fields._TierC_k__BackingField, block->fields._TierD_k__BackingField,
                block->fields._TierE_k__BackingField };
            for (int t = 0; t < 5; t++)
            {
                for (int e = 0; tiers[t] && e < tiers[t]->fields._size; e++)
                {
                    auto* exp = tiers[t]->fields._items->vector[e];
                    auto* desc = exp->fields._Descriptive_k__BackingField;
                    out << block->fields._._persistentID_k__BackingField << '\t'
                        << Str(block->fields._._name_k__BackingField) << '\t'
                        << t + 1 << '\t' << e << '\t'
                        << (exp->fields._Enabled_k__BackingField ? 1 : 0) << '\t'
                        << (desc ? Str(desc->fields._Prefix_k__BackingField) : "") << '\t'
                        << (desc ? Str(desc->fields._PublicName_k__BackingField) : "") << '\n';
                }
            }
        }
    }

    // The title screen waits for PlayFab, which needs a real Steam ticket, so the login is faked
    void (*oOnTicket)(app::PlayFabManager*, app::GetAuthSessionTicketResponse_t, MethodInfo*);
    void hkOnTicket(app::PlayFabManager*, app::GetAuthSessionTicketResponse_t, MethodInfo*)
    {
        // The original would send the emulator's fake ticket to PlayFab. Never do that.
        Event("login skipped");
    }

    bool (*oTimerData)(app::RundownTimerData**, MethodInfo*);
    bool hkTimerData(app::RundownTimerData**, MethodInfo*)
    {
        // The original throws every frame in the menu without PlayFab's title data
        return false;
    }

    void StubLogin()
    {
        auto* pf = (*app::PlayFabManager__TypeInfo)->static_fields->Current;
        if (!pf || pf->fields.m_entityLoggedIn)
            return;
        pf->fields.m_firstTimePlaying = false;
        pf->fields.m_playerDataLoaded = true;
        pf->fields.m_globalTitleDataLoaded = true;
        pf->fields.m_entityLoggedIn = true;
        Event("login stubbed");
    }

    void EnsureProgression()
    {
        if (app::RundownManager_get_RundownProgressionReady(nullptr))
            return;
        static const Il2CppClass* klass = FindClass("DropServer", "RundownProgression");
        if (!klass)
        {
            static bool once = (Event("RundownProgression class not found"), true);
            return;
        }
        auto* obj = reinterpret_cast<app::RundownProgression*>(il2cpp_object_new(klass));
        app::RundownProgression__ctor(obj, nullptr);
        app::RundownManager_set_RundownProgression(obj, nullptr);
    }

    int CountHumans(bool requireSpawned)
    {
        auto* hub = app::SNet_get_SessionHub(nullptr);
        if (!hub || !hub->fields.PlayersInSession)
            return 0;
        int n = 0;
        auto* players = hub->fields.PlayersInSession;
        for (int i = 0; i < players->fields._size; i++)
        {
            auto* p = players->fields._items->vector[i];
            if (p && !app::SNet_Player_get_IsBot(p, nullptr)
                && (!requireSpawned || app::SNet_Player_get_HasPlayerAgent(p, nullptr)))
                n++;
        }
        return n;
    }

    // Living enemies the client tracks, and how many are close enough for ESP to be busy with them
    std::string EnemyCounts()
    {
        auto* nodes = (*app::StaticUpdateManager__TypeInfo)->static_fields->courseNodes;
        auto* self = app::PlayerManager_2_GetLocalPlayerAgent(nullptr);
        int total = 0, near80 = 0;
        for (int i = 0; nodes && self && i < nodes->fields._size; i++)
        {
            auto* node = nodes->fields._items->vector[i];
            auto* list = node ? node->fields.m_enemiesInNode : nullptr;
            for (int j = 0; list && j < list->fields._size; j++)
            {
                auto* enemy = list->fields._items->vector[j];
                if (!enemy || !enemy->fields.m_alive)
                    continue;
                total++;
                const auto a = enemy->fields._.m_position;
                const auto b = self->fields.m_goodPosition;
                const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
                near80 += dx * dx + dy * dy + dz * dz < 80 * 80;
            }
        }
        return std::to_string(total) + " (" + std::to_string(near80) + " within 80m)";
    }

    uint64_t LobbyId()
    {
        if (!app::SNet_get_IsInLobby(nullptr))
            return 0;
        auto* lobby = app::SNet_get_Lobby(nullptr);
        return lobby && lobby->fields.Identifier ? lobby->fields.Identifier->fields.ID : 0;
    }

    uint64_t ReadLobbyFile()
    {
        uint64_t id = 0;
        std::ifstream(g_dir + "/lobby") >> id;
        return id;
    }

    // Restores the level in place, exactly as a client does when it takes over from a host that left.
    // Only the master can do it.
    int g_recallsLeft = 0;
    void TickRecalls()
    {
        static double next = 0;
        static int done = 0;
        if (g_recallsLeft == 0 || Now() < next || !app::SNet_get_IsMaster(nullptr))
            return;
        next = Now() + 2.5;
        g_recallsLeft--;
        Event("recall " + std::to_string(++done) + ", enemies " + EnemyCounts());
        app::SNet_SyncManager_StartRecallWithAllSyncedPlayers(
            app::SNet_get_Sync(nullptr), app::eBufferType__Enum::RestartLevel, false, nullptr);
        if (g_recallsLeft == 0)
            Event("recalls done");
    }

    // Measures how long frames take, with the frame rate uncapped for as long as that takes
    double g_frameTimesEnd = 0;
    void TickFrameTimes()
    {
        static std::vector<double> times;
        static double last = 0;
        if (g_frameTimesEnd == 0)
            return;
        const double now = Now();
        if (last == 0)
        {
            app::QualitySettings_set_vSyncCount(0, nullptr);
            app::Application_set_targetFrameRate(-1, nullptr);
        }
        else
            times.push_back((now - last) * 1000);
        last = now;
        if (now < g_frameTimesEnd || times.empty())
            return;

        double sum = 0;
        for (double t : times)
            sum += t;
        std::sort(times.begin(), times.end());
        auto at = [](double part) { return times[static_cast<size_t>(part * (times.size() - 1))]; };
        char line[128];
        std::snprintf(line, sizeof(line), "frametimes avg %.2f median %.2f p99 %.2f max %.2f ms, %d frames",
            sum / times.size(), at(0.5), at(0.99), at(1), static_cast<int>(times.size()));
        Event(line);
        times.clear();
        last = g_frameTimesEnd = 0;
    }

    // The state object, if we are in that state
    template <typename T>
    T* CurrentState(State state)
    {
        if (app::GameStateManager_get_CurrentStateName(nullptr) != state)
            return nullptr;
        return reinterpret_cast<T*>(app::GameStateManager_get_CurrentState(nullptr));
    }

    BOOL CALLBACK FindGameWindow(HWND window, LPARAM result)
    {
        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        char name[64] = "";
        GetClassNameA(window, name, sizeof(name));
        if (pid != GetCurrentProcessId() || std::string(name) != "UnityWndClass")
            return TRUE;
        *reinterpret_cast<HWND*>(result) = window;
        return FALSE;
    }

    HWND GameWindow()
    {
        HWND window = nullptr;
        EnumWindows(FindGameWindow, reinterpret_cast<LPARAM>(&window));
        return window;
    }

    // ---- Combat commands: put enemies in front of the player, aim, shoot and see what gets hit ----

    // Where the mod keeps its hit point marker, as offsets into its DLL. Set by the offsets command
    uintptr_t g_markerShownOffset = 0, g_markerPosOffset = 0, g_markerLimbOffset = 0;
    // The direction the scout command found, which spawn and look are relative to
    app::Vector3 g_forward{ 0, 0, 1 };

    constexpr float kDegToRad = 3.14159265f / 180;

    uint8_t* ModBase()
    {
        const auto slash = g_modPath.find_last_of("/\\");
        return reinterpret_cast<uint8_t*>(GetModuleHandleA(g_modPath.substr(slash + 1).c_str()));
    }

    app::LocalPlayerAgent* LocalPlayer()
    {
        return reinterpret_cast<app::LocalPlayerAgent*>(app::PlayerManager_2_GetLocalPlayerAgent(nullptr));
    }

    std::string ToText(const app::Vector3& v)
    {
        char text[96];
        std::snprintf(text, sizeof(text), "%.3f,%.3f,%.3f", v.x, v.y, v.z);
        return text;
    }

    // Pixels from the top left, and the distance from the camera
    std::string ToScreenText(const app::Vector3& v)
    {
        auto* camera = app::Camera_get_main(nullptr);
        if (!camera)
            return "-";
        const auto p = app::Camera_WorldToScreenPoint_1(camera, v, nullptr);
        char text[96];
        std::snprintf(text, sizeof(text), "%.1f,%.1f,z%.2f", p.x, app::Screen_get_height(nullptr) - p.y, p.z);
        return text;
    }

    std::string MarkerText()
    {
        auto* base = ModBase();
        if (!base || !g_markerShownOffset)
            return "marker unknown";
        if (!*reinterpret_cast<bool*>(base + g_markerShownOffset))
            return "marker none";
        const auto pos = *reinterpret_cast<app::Vector3*>(base + g_markerPosOffset);
        return "marker " + ToText(pos) + " screen " + ToScreenText(pos) + " type "
            + std::to_string(*reinterpret_cast<int*>(base + g_markerLimbOffset));
    }

    void (*oBulletDamage)(app::Dam_EnemyDamageLimb*, float, app::Agent*, app::Vector3, app::Vector3, app::Vector3, bool,
        float, float, uint32_t, MethodInfo*);
    app::EnemyAgent* g_lastHit = nullptr; // only compared, it can be gone already
    void hkBulletDamage(app::Dam_EnemyDamageLimb* limb, float damage, app::Agent* source, app::Vector3 pos,
        app::Vector3 dir, app::Vector3 normal, bool allowBonus, float stagger, float precision, uint32_t gear,
        MethodInfo* method)
    {
        Event("HIT " + ToText(pos) + " damage " + std::to_string(damage) + " screen " + ToScreenText(pos) + " type "
            + std::to_string(static_cast<int>(limb->fields.m_type)) + " | " + MarkerText());
        g_lastHit = limb->fields.m_base ? limb->fields.m_base->fields._Owner_k__BackingField : nullptr;
        oBulletDamage(limb, damage, source, pos, dir, normal, allowBonus, stagger, precision, gear, method);
    }

    bool BulletRay(app::Vector3 from, app::Vector3 dir, float maxDist, app::RaycastHit& hit)
    {
        const int mask = (*app::LayerManager__TypeInfo)->static_fields->MASK_BULLETWEAPON_RAY;
        return app::Physics_Raycast_5(from, dir, &hit, maxDist, mask, nullptr);
    }

    // g_forward turned to the right by that many degrees
    app::Vector3 Turned(float yaw)
    {
        const float a = yaw * kDegToRad;
        return { g_forward.x * std::cos(a) + g_forward.z * std::sin(a), 0,
            -g_forward.x * std::sin(a) + g_forward.z * std::cos(a) };
    }

    // Finds the direction with the most free space in front of the player
    void Scout(app::LocalPlayerAgent* player)
    {
        const float maxDist = 40;
        const auto eye = player->fields._.m_eyePosition;
        const app::Vector3 waist{ eye.x, eye.y - 0.9f, eye.z };
        float best = 0;
        for (int yaw = 0; yaw < 360; yaw += 5)
        {
            const app::Vector3 dir{ std::sin(yaw * kDegToRad), 0, std::cos(yaw * kDegToRad) };
            app::RaycastHit high{}, low{};
            const float free = std::min(BulletRay(eye, dir, maxDist, high) ? high.m_Distance : maxDist,
                BulletRay(waist, dir, maxDist, low) ? low.m_Distance : maxDist);
            if (free > best)
            {
                best = free;
                g_forward = dir;
            }
        }
        Event("clear " + std::to_string(best) + " dir " + ToText(g_forward) + " eye " + ToText(eye));
    }

    void Look(app::LocalPlayerAgent* player, float yaw, float pitch)
    {
        auto dir = Turned(yaw);
        dir.y = std::tan(pitch * kDegToRad);
        app::FPSCamera_SetLookDirection(player->fields.m_FPSCamera, dir, nullptr);
    }

    void Spawn(app::LocalPlayerAgent* player, int id, float dist, int mode, float yaw)
    {
        const auto eye = player->fields._.m_eyePosition;
        app::Vector3 pos{ eye.x + g_forward.x * dist, eye.y, eye.z + g_forward.z * dist };
        app::RaycastHit floor{};
        if (BulletRay(pos, { 0, -1, 0 }, 10, floor))
            pos = floor.m_Point;
        else
            pos.y = player->fields._.m_goodPosition.y;
        // Facing the player, then turned by yaw
        const auto away = Turned(yaw);
        auto* enemy = app::EnemyAllocator_SpawnEnemy((*app::EnemyAllocator__TypeInfo)->static_fields->Current, id,
            player->fields._.m_courseNode, static_cast<app::AgentMode__Enum>(mode), pos,
            app::Quaternion_LookRotation_1({ -away.x, 0, -away.z }, nullptr), nullptr, -1, nullptr);
        if (!enemy)
            return Event("spawn FAILED");
        Event("spawned " + Str(app::Object_1_get_name(reinterpret_cast<app::Object_1*>(enemy), nullptr))
            + " at " + ToText(pos));
    }

    // Offline players start without weapons
    void EquipGear(app::InventorySlot__Enum slot, int index)
    {
        if (!(*app::GearManager__TypeInfo)->static_fields->Current->fields.m_offlineSetupDone)
            app::GearManager_SetupGearInOfflineMode(nullptr);
        auto* gear = app::GearManager_GetAllGearForSlot(slot, nullptr);
        const int count = gear ? static_cast<int>(gear->max_length) : 0;
        Event("gear slot " + std::to_string(static_cast<int>(slot)) + " has " + std::to_string(count));
        if (index >= 0 && index < count)
            app::PlayerBackpackManager_EquipLocalGear(gear->vector[index], nullptr);
    }

    void Fire(app::LocalPlayerAgent* player)
    {
        auto* item = player->fields._.Inventory->fields.m_wieldedItem;
        const std::string name = item
            ? il2cpp_class_get_name(il2cpp_object_get_class(reinterpret_cast<Il2CppObject*>(item))) : "nothing";
        Event("fire " + name + " | " + MarkerText());
        if (name == "Shotgun")
            app::Shotgun_Fire(reinterpret_cast<app::Shotgun*>(item), true, nullptr);
        else if (name.find("Weapon") != std::string::npos)
            app::BulletWeapon_Fire(reinterpret_cast<app::BulletWeapon*>(item), true, nullptr);
    }

    // Overwrites bytes in the mod's DLL, to change its settings without going through the menu
    void Poke(uintptr_t offset, const std::string& hex)
    {
        auto* base = ModBase();
        if (!base)
            return Event("poke FAILED, the mod isn't loaded");
        for (size_t i = 0; i + 1 < hex.size(); i += 2)
            base[offset + i / 2] = static_cast<uint8_t>(std::strtoul(hex.substr(i, 2).c_str(), nullptr, 16));
    }

    // Reads what Poke writes
    void Peek(uintptr_t offset, int count)
    {
        auto* base = ModBase();
        if (!base)
            return Event("peek FAILED, the mod isn't loaded");
        std::string bytes;
        for (int i = 0; i < count; i++)
            bytes += (i ? " " : "") + std::to_string(base[offset + i]);
        Event("peek " + bytes);
    }

    void Mouse(int x, int y, const std::string& action)
    {
        const HWND window = GameWindow();
        const LPARAM pos = MAKELPARAM(x, y);
        PostMessageW(window, WM_MOUSEMOVE, 0, pos);
        if (action == "down")
            PostMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, pos);
        else if (action == "up")
            PostMessageW(window, WM_LBUTTONUP, 0, pos);
    }

    std::string HealthText(const char* name, const app::Dam_SyncedDamageBase__Fields& damage)
    {
        char text[160];
        std::snprintf(text, sizeof(text), "%s health %.2f of %.2f", name, damage._Health_k__BackingField, damage._HealthMax_k__BackingField);
        return text;
    }

    // What the mod's features change, as this game sees it
    void Info(app::LocalPlayerAgent* self)
    {
        char line[200];
        auto* fog = app::PreLitVolume_get_Current(nullptr);
        std::snprintf(line, sizeof(line), "info shadows %g fog %g altitude %g chat %d focus %d master %d",
            app::QualitySettings_get_shadowDistance(nullptr), fog ? fog->fields.m_fogDensity : -1.0f,
            fog ? fog->fields.m_densityHeightAltitude : -1.0f, app::PlayerChatManager_get_InChatMode(nullptr),
            static_cast<int>(app::FocusStateManager_get_CurrentState(nullptr)), app::SNet_get_IsMaster(nullptr));
        Event(line);

        auto* players = (*app::PlayerManager_2__TypeInfo)->static_fields->PlayerAgentsInLevel;
        for (int i = 0; players && i < players->fields._size; i++)
        {
            auto* player = players->fields._items->vector[i];
            if (!player || !player->fields.Damage)
                continue;
            auto* owner = app::PlayerAgent_get_Owner(player, nullptr);
            const std::string name = player == reinterpret_cast<app::PlayerAgent*>(self) ? "me"
                : owner && app::SNet_Player_get_IsBot(owner, nullptr) ? "bot" : "other";
            Event("player " + HealthText(name.c_str(), player->fields.Damage->fields._) + " infection "
                + std::to_string(player->fields.Damage->fields.Infection) + " stamina "
                + std::to_string(player->fields.Stamina ? player->fields.Stamina->fields.m_currentStamina : -1)
                + " at " + ToText(player->fields._.m_position));
        }

        auto* nodes = (*app::StaticUpdateManager__TypeInfo)->static_fields->courseNodes;
        int alive = 0;
        for (int i = 0; nodes && i < nodes->fields._size; i++)
        {
            auto* node = nodes->fields._items->vector[i];
            auto* list = node ? node->fields.m_enemiesInNode : nullptr;
            for (int j = 0; list && j < list->fields._size; j++)
            {
                auto* enemy = list->fields._items->vector[j];
                if (!enemy || !enemy->fields.m_alive || !enemy->fields.Damage)
                    continue;
                alive++;
                const auto& damage = enemy->fields.Damage->fields._;
                // The id is the same in every game
                if (enemy == g_lastHit || damage._Health_k__BackingField < damage._HealthMax_k__BackingField)
                    Event(HealthText(((enemy == g_lastHit ? "hit enemy " : "hurt enemy ")
                        + std::to_string(app::Agent_get_GlobalID(reinterpret_cast<app::Agent*>(enemy), nullptr))).c_str(), damage));
            }
        }
        Event("alive enemies " + std::to_string(alive));
    }

    // Fall damage for this player, everybody ("all"), the bots ("bots") or a player slot, which goes through the host
    // like any other
    void Hurt(app::LocalPlayerAgent* self, float amount, const std::string& who)
    {
        auto* players = (*app::PlayerManager_2__TypeInfo)->static_fields->PlayerAgentsInLevel;
        for (int i = 0; players && i < players->fields._size; i++)
        {
            auto* player = players->fields._items->vector[i];
            if (!player || !player->fields.Damage)
                continue;
            auto* owner = app::PlayerAgent_get_Owner(player, nullptr);
            if (who == "all" || (who == "bots" && owner && app::SNet_Player_get_IsBot(owner, nullptr))
                || who == std::to_string(app::PlayerAgent_get_PlayerSlotIndex(player, nullptr))
                || (who.empty() && player == reinterpret_cast<app::PlayerAgent*>(self)))
                app::Dam_SyncedDamageBase_FallDamage(reinterpret_cast<app::Dam_SyncedDamageBase*>(player->fields.Damage), amount, nullptr);
        }
    }

    // Infects this player like fog does
    void Infect(app::LocalPlayerAgent* self, float amount)
    {
        app::pInfection data{};
        data.amount = amount;
        data.mode = app::pInfectionMode__Enum::Add;
        app::Dam_PlayerDamageLocal_ModifyInfection(
            reinterpret_cast<app::Dam_PlayerDamageLocal*>(self->fields._.Damage), data, true, true, nullptr);
    }

    // Looks to the side, and then writes down how far the view is from the scouted direction
    double g_traceEnd = 0;
    void TickTrace()
    {
        static std::string line;
        static double start = 0, next = 0;
        if (g_traceEnd == 0)
            return;
        auto* player = LocalPlayer();
        const double now = Now();
        if (start == 0)
            start = next = now;
        if (player && now >= next && now < g_traceEnd)
        {
            const auto dir = app::FPSCamera_get_Forward(player->fields.m_FPSCamera, nullptr);
            const float flat = std::sqrt(dir.x * dir.x + dir.z * dir.z);
            const float dot = (std::min)(1.0f, (dir.x * g_forward.x + dir.z * g_forward.z) / flat);
            char text[48];
            std::snprintf(text, sizeof(text), " %.0f:%.2f", (now - start) * 1000, std::acos(dot) / kDegToRad);
            line += text;
            next += 0.05;
        }
        if (now < g_traceEnd)
            return;
        Event("trace" + line);
        line.clear();
        start = g_traceEnd = 0;
    }

    // Returns false if it isn't one of these commands
    bool RunCombatCommand(const std::string& cmd)
    {
        std::istringstream in(cmd);
        std::string op;
        in >> op;
        if (op == "offsets")
            in >> std::hex >> g_markerShownOffset >> g_markerPosOffset >> g_markerLimbOffset;
        else if (op == "marker")
            Event(MarkerText());
        else if (op == "poke")
        {
            uintptr_t offset = 0;
            std::string hex;
            if (in >> std::hex >> offset >> hex)
                Poke(offset, hex);
        }
        else if (op == "peek")
        {
            uintptr_t offset = 0;
            int count = 1;
            in >> std::hex >> offset >> std::dec >> count;
            Peek(offset, count);
        }
        else if (op == "mouse")
        {
            int x = 0, y = 0;
            std::string action;
            in >> x >> y >> action;
            Mouse(x, y, action);
        }
        else if (op == "scout" || op == "spawn" || op == "look" || op == "gear" || op == "wield" || op == "fire"
            || op == "info" || op == "hurt" || op == "infect" || op == "trace")
        {
            auto* player = LocalPlayer();
            if (!player)
            {
                Event(op + " FAILED, there is no player yet");
                return true;
            }
            if (op == "scout")
                Scout(player);
            else if (op == "spawn")
            {
                int id = 0, mode = 0;
                float dist = 0, yaw = 0;
                if (in >> id >> dist >> mode)
                {
                    in >> yaw;
                    Spawn(player, id, dist, mode, yaw);
                }
            }
            else if (op == "look")
            {
                float yaw = 0, pitch = 0;
                in >> yaw >> pitch;
                Look(player, yaw, pitch);
            }
            else if (op == "info")
                Info(player);
            else if (op == "hurt")
            {
                float amount = 0;
                std::string who;
                in >> amount >> who;
                Hurt(player, amount, who);
            }
            else if (op == "infect")
            {
                float amount = 0;
                in >> amount;
                Infect(player, amount);
            }
            else if (op == "trace")
            {
                float yaw = 0;
                double seconds = 1;
                in >> yaw >> seconds;
                Look(player, yaw, 0);
                g_traceEnd = Now() + seconds;
            }
            else if (op == "gear")
            {
                int slot = 0, index = 0;
                if (in >> slot >> index)
                    EquipGear(static_cast<app::InventorySlot__Enum>(slot), index);
            }
            else if (op == "wield")
            {
                int slot = 0;
                if (in >> slot)
                    app::PlayerSync_WantsToWieldSlot(player->fields._.Sync, static_cast<app::InventorySlot__Enum>(slot),
                        false, nullptr);
            }
            else
                Fire(player);
        }
        else
            return false;
        return true;
    }

}

#include "features.h"
#include "melee.h"

namespace
{
    void RunCommand(const std::string& cmd)
    {
        Event("command " + cmd);
        if (RunCombatCommand(cmd) || RunFeatureCommand(cmd) || RunMeleeCommand(cmd))
            return;
        if (cmd == "quit")
            app::Application_Quit_1(nullptr);
        else if (cmd == "close")
            // Alt+F4 or the window's close button, which don't go through Application.Quit
            PostMessageW(GameWindow(), WM_CLOSE, 0, 0);
        else if (cmd.rfind("key ", 0) == 0)
        {
            const int key = std::strtol(cmd.c_str() + 4, nullptr, 0);
            PostMessageW(GameWindow(), WM_KEYDOWN, key, 1);
            PostMessageW(GameWindow(), WM_KEYUP, key, 0xC0000001);
        }
        else if (cmd.rfind("resize ", 0) == 0)
        {
            int w = 0, h = 0;
            const bool borderless = cmd.find(" borderless") != std::string::npos;
            if (std::sscanf(cmd.c_str(), "resize %d %d", &w, &h) == 2)
                app::Screen_SetResolution(w, h, borderless ? app::FullScreenMode__Enum::FullScreenWindow
                    : app::FullScreenMode__Enum::Windowed, 0, nullptr);
        }
        else if (cmd.rfind("frametimes ", 0) == 0)
            g_frameTimesEnd = Now() + std::atof(cmd.c_str() + 11);
        else if (cmd == "leave")
            app::SNet_SessionHub_LeaveHub(app::SNet_get_SessionHub(nullptr), false, nullptr);
        else if (cmd == "hosttimeout")
        {
            // Steam reports a peer that stopped answering through P2PSessionConnectFail_t, and the game's
            // handler makes this call. The emulator never sends that callback, so do it here.
            auto* master = app::SNet_get_HasMaster(nullptr) ? app::SNet_get_Master(nullptr) : nullptr;
            if (master && !app::SNet_Player_get_IsLocal(master, nullptr))
            {
                auto* hub = app::SNet_get_SessionHub(nullptr);
                app::SNet_SessionHub_TimeoutPlayer(hub, master->fields.Lookup, nullptr);
                // The game now waits for all other players to lose the host too. The host's bots never
                // do, so take the step MasterManager.Update takes once everyone agrees.
                app::SNet_SessionHub_RemovePlayerFromSession(hub, master, true, nullptr);
            }
        }
        else if (cmd == "eject")
            // What a client runs when the host left and no usable snapshot of the level is available
            app::SNet_MasterManager_ForceExitToLobby(app::SNet_get_MasterManagement(nullptr), nullptr);
        else if (cmd == "start")
        {
            if (auto* lobby = CurrentState<app::GS_Lobby>(State::Lobby))
                app::GS_Lobby_TryStartLevelTrigger(lobby, nullptr);
        }
        else if (cmd == "chat on")
            app::PlayerChatManager_EnterChatMode((*app::PlayerChatManager__TypeInfo)->static_fields->Current, nullptr);
        else if (cmd == "chat off")
            app::PlayerChatManager_ExitChatMode((*app::PlayerChatManager__TypeInfo)->static_fields->Current, nullptr);
        else if (cmd == "terminal on" || cmd == "terminal off")
            // Without a terminal in front of the player, only what the rest of the game sees of it
            app::FocusStateManager_ChangeState(
                cmd == "terminal on" ? app::eFocusState__Enum::ComputerTerminal : app::eFocusState__Enum::FPS, false, nullptr);
        else if (cmd == "fail" || cmd == "win")
        {
            // What the master sends when everyone is down, or out
            if (auto* level = CurrentState<app::GS_InLevel>(State::InLevel))
                app::GS_InLevel_TryEndPlaying(level, cmd == "fail" ? 1 : 2, nullptr);
        }
        else if (cmd == "back")
            // The button that leads to the lobby on the screen after an expedition. Both screens do the same.
            app::CM_PageExpeditionFail_c__Setup_b__13_0(nullptr, 0, nullptr);
        else if (cmd == "checkpoint")
        {
            // What a checkpoint door does. Every player has to do it: a reload only tells the clients to
            // restore their own snapshot, it doesn't send them the host's.
            if (auto* self = app::PlayerManager_2_GetLocalPlayerAgent(nullptr))
            {
                if (app::SNet_get_IsMaster(nullptr))
                    app::CheckpointManager_StoreCheckpoint(self->fields.m_goodPosition, nullptr);
                app::SNet_Capture_CaptureGameState(
                    app::SNet_get_Capture(nullptr), app::eBufferType__Enum::Checkpoint, nullptr);
            }
        }
        else if (cmd == "reload")
            app::CheckpointManager_ReloadCheckpoint(nullptr);
        else if (cmd.rfind("recall ", 0) == 0)
            g_recallsLeft = std::atoi(cmd.c_str() + 7);
        else if (cmd == "mod")
        {
            // A second load would only make Windows count it twice, and the mod couldn't unload itself anymore
            if (ModBase())
                return Event("mod is already loaded");
            Event(LoadLibraryA(g_modPath.c_str()) ? "mod loaded" : "mod FAILED to load");
        }
        else
            Event("unknown command");
    }

    void PollCommands()
    {
        const std::string path = g_dir + "/" + g_role + ".cmd";
        std::string cmd;
        {
            std::ifstream in(path);
            if (!in || !std::getline(in, cmd))
                return;
        }
        DeleteFileA(path.c_str());
        RunCommand(cmd);
    }

    void TickOffline()
    {
        static bool flagsSet = false;
        if (!flagsSet)
        {
            flagsSet = true;
            app::Global_set_ShowStartupScreen(false, nullptr);
            app::Global_set_SkipIntro(!g_waits, nullptr);
            app::Global_set_AllowFullRundown(true, nullptr);
            app::Global_set_FastElevator(!g_waits, nullptr);
            app::Global_set_StartInGodMode(g_godMode, nullptr);
            if (g_rundown)
                app::Global_set_RundownIdToLoad(g_rundown, nullptr);
            Event("dev flags set");
        }
        StubLogin();
        EnsureProgression();
    }

    // ---- What the game makes the player wait for

    void LogChange(const char* name, int value)
    {
        static std::map<std::string, int> last;
        const auto [it, isNew] = last.try_emplace(name, 0);
        if (it->second == value)
            return;
        it->second = value;
        Event("wait " + std::string(name) + " " + std::to_string(value));
    }

    app::MainMenuGuiLayer* MainMenu()
    {
        auto* type = *app::MainMenuGuiLayer__TypeInfo;
        return type && type->static_fields ? type->static_fields->Current : nullptr;
    }

    void TickWaits()
    {
        if (auto* menu = MainMenu())
        {
            // The copies have never accepted the terms. Nobody does so here either: this only opens the next page.
            if (g_waits && menu->fields.m_currentPageEnum == app::eCM_MenuPage__Enum::CMP_EULA)
                app::MainMenuGuiLayer_ChangePage(menu, app::eCM_MenuPage__Enum::CMP_INTRO, false, nullptr);

            LogChange("menu page", static_cast<int>(menu->fields.m_currentPageEnum));
            if (auto* intro = menu->fields.PageIntro)
            {
                LogChange("intro step", static_cast<int>(intro->fields.m_step));
                auto* start = intro->fields.m_buttonStart;
                static bool pressed = false;
                if (g_waits && !pressed && intro->fields.m_step == app::CM_IntroStep__Enum::WaitForInject && start)
                {
                    pressed = true;
                    Event("pressing start");
                    app::CM_PageIntro_EXT_PressInject(intro, 0, nullptr);
                }
            }
            if (auto* page = menu->fields.PageRundownNew)
            {
                LogChange("rundowns shown", page->fields.m_selectionIsRevealed);
                LogChange("levels appearing", page->fields.m_isRevealing);
                LogChange("levels shown", page->fields.m_rundownIsRevealed);
            }
            if (auto* page = menu->fields.PageExpeditionSuccess)
                LogChange("leave button after success", page->fields.m_lobbyButtonVisible);
            if (auto* page = menu->fields.PageExpeditionFail; page && page->fields.m_btnGoToLobby)
            {
                auto* button = reinterpret_cast<app::Component_1*>(page->fields.m_btnGoToLobby);
                LogChange("leave button after failure",
                    app::GameObject_get_activeInHierarchy(app::Component_1_get_gameObject(button, nullptr), nullptr));
            }
        }

        static const auto loadingPriority = reinterpret_cast<int (*)()>(
            il2cpp_resolve_icall("UnityEngine.Application::get_backgroundLoadingPriority"));
        LogChange("loading priority", loadingPriority());

        auto* rideType = *app::ElevatorRide__TypeInfo;
        if (rideType && rideType->static_fields)
        {
            LogChange("strapping in", rideType->static_fields->m_isInPrereleaseSequence);
            if (auto* ride = rideType->static_fields->Current)
                LogChange("elevator state", static_cast<int>(ride->fields.m_currentState));
        }

        auto* factoryType = *app::LG_Factory__TypeInfo;
        auto* factory = factoryType && factoryType->static_fields ? factoryType->static_fields->Current : nullptr;
        static double buildStart = 0;
        static int buildFrames = 0;
        if (factory && factory->fields.m_currentJob)
        {
            if (!buildStart)
                buildStart = Now();
            buildFrames++;
        }
        else if (buildStart)
        {
            char text[96];
            std::snprintf(text, sizeof(text), "wait level built in %.2f s and %d frames", Now() - buildStart, buildFrames);
            Event(text);
            buildStart = 0;
            buildFrames = 0;
        }
    }

    // Picks the rundown in the menu, as a player does. True once its levels are there.
    bool PickRundown()
    {
        auto* menu = MainMenu();
        auto* page = menu ? menu->fields.PageRundownNew : nullptr;
        if (!page || !page->fields.m_rundownSelections)
            return false;

        static double pickAt = 0;
        static bool picked = false;
        if (!picked)
        {
            if (!page->fields.m_selectionIsRevealed)
                return false;
            if (!pickAt)
                pickAt = Now() + 1;
            if (Now() < pickAt)
                return false;
            const std::string key = "Local_" + std::to_string(g_rundown);
            auto* selections = page->fields.m_rundownSelections;
            for (int i = 0; i < selections->fields._size; i++)
            {
                auto* selection = selections->fields._items->vector[i];
                if (!selection || Str(selection->fields._RundownKey_k__BackingField) != key)
                    continue;
                picked = true;
                Event("picking rundown " + key);
                app::CM_RundownSelection_OnBtnPress(selection, nullptr, nullptr);
                return false;
            }
            static bool once = (Event("rundown " + key + " is not in the menu"), true);
            return false;
        }

        static double shownSince = 0;
        if (page->fields.m_isRevealing || !page->fields.m_rundownIsRevealed)
            shownSince = 0;
        else if (!shownSince)
            shownSince = Now();
        return shownSince && Now() - shownSince > 3; // leaves time for a screenshot
    }

    bool g_wasInLobby = false;

    void TickNoLobby()
    {
        static bool dumped = false;
        static double readySince = Now();
        static double nextTry = 0;
        if (!dumped)
        {
            dumped = true;
            DumpLevels();
            Event("menu ready");
        }
        EnsureProgression();
        // Give the menu a moment to finish its own setup
        if (Now() - readySince < 3 || Now() < nextTry)
            return;

        if (g_isHost)
        {
            static bool attempted = false;
            if (attempted || !g_rundown || (g_waits && !PickRundown()))
                return;
            attempted = true;
            app::Global_set_RundownIdToLoad(g_rundown, nullptr);
            Event("creating lobby");
            app::CM_Utils_CreateLobbyAndSelectExpedition(
                static_cast<app::eRundownTier__Enum>(g_tier), g_index, false, false, nullptr);
        }
        else if (!g_wasInLobby)
        {
            const uint64_t id = ReadLobbyFile();
            static int tries = 0;
            if (!id || tries >= 5)
                return;
            tries++;
            nextTry = Now() + 10;
            Event("joining lobby " + std::to_string(id));
            app::CM_Utils_JoinLobby(id, nullptr, nullptr, nullptr);
        }
    }

    void TickLobby()
    {
        g_wasInLobby = true;  // from here on a client that drops out stays out
        if (!g_isHost)
            return;
        static bool announced = false;
        if (const uint64_t id = LobbyId(); id && !announced)
        {
            announced = true;
            std::ofstream(g_dir + "/lobby") << id;
            Event("lobby " + std::to_string(id));
        }

        static double readySince = 0;
        static double nextTry = 0;
        static bool started = false;
        if (!g_autoStart || started)
            return;
        if (CountHumans(true) < g_players)
        {
            readySince = 0;
            return;
        }
        if (readySince == 0)
            readySince = Now();
        if (Now() - readySince < 4 || Now() < nextTry)
            return;
        nextTry = Now() + 2;
        started = app::GS_Lobby_TryStartLevelTrigger(
            reinterpret_cast<app::GS_Lobby*>(app::GameStateManager_get_CurrentState(nullptr)), nullptr);
        Event(started ? "level start accepted" : "level start refused, retrying");
    }

    void Tick()
    {
        const State state = app::GameStateManager_get_CurrentStateName(nullptr);
        static State last = State::Inactive;
        if (state != last)
        {
            Event(std::string("state ") + StateName(state));
            last = state;
        }

        static int lastHumans = -1;
        if (state >= State::NoLobby)
        {
            const int humans = CountHumans(false);
            if (humans != lastHumans)
            {
                Event("humans " + std::to_string(humans));
                lastHumans = humans;
            }
        }

        // Changes when the host leaves and the client takes over the running level
        static std::string lastMaster;
        if (state >= State::NoLobby && app::SNet_get_HasMaster(nullptr))
        {
            auto* master = app::SNet_get_Master(nullptr);
            const std::string name = master ? Str(app::SNet_Player_GetName(master, nullptr)) : "";
            if (!name.empty() && name != lastMaster)
            {
                Event("master " + name);
                lastMaster = name;
            }
        }

        static std::string lastEnemies;
        static double nextCount = 0;
        if (state == State::InLevel && Now() >= nextCount)
        {
            nextCount = Now() + 1;
            const std::string counts = EnemyCounts();
            if (g_recallsLeft == 0 && counts != lastEnemies)
            {
                Event("enemies " + counts);
                lastEnemies = counts;
            }
        }

        // Lets the launcher tell a hung game from a running one
        static double nextBeat = 0;
        if (Now() >= nextBeat)
        {
            nextBeat = Now() + 0.5;
            std::ofstream(g_dir + "/" + g_role + ".alive") << Now();
        }

        static double nextPoll = 0;
        if (Now() >= nextPoll)
        {
            nextPoll = Now() + 0.05;
            PollCommands();
        }

        TickWaits();

        switch (state)
        {
        case State::Offline: TickOffline(); break;
        case State::NoLobby: TickNoLobby(); break;
        case State::Lobby: TickLobby(); break;
        case State::InLevel: TickRecalls(); break;
        default: break;
        }

        static bool modLoaded = g_modPath.empty();
        if (!modLoaded && state >= (g_waits ? State::Offline : State::NoLobby))
        {
            modLoaded = true;
            RunCommand("mod");
        }
    }

    // What is random in a level depends on this, except for the enemies
    void (*oGetSeeds)(app::ExpeditionInTierData*, int32_t*, int32_t*, MethodInfo*);
    void hkGetSeeds(app::ExpeditionInTierData* self, int32_t* hostIDSeed, int32_t* sessionSeed, MethodInfo* method)
    {
        oGetSeeds(self, hostIDSeed, sessionSeed, method);
        if (g_seed)
            *sessionSeed = g_seed;
    }

    void (*oUpdate)(app::GameStateManager*, MethodInfo*);
    void hkUpdate(app::GameStateManager* self, MethodInfo* method)
    {
        // First, because the game leaves its update with an exception when a spawned enemy is broken
        TickFrameTimes();
        TickTrace();
        TickHeld();
        TickRecording();
        TickShake();
        TickMelee();
        TickWatch();
        TickDrift();
        Tick();
        oUpdate(self, method);
    }

    void Install()
    {
        InitGameApi(reinterpret_cast<uintptr_t>(GetModuleHandleW(L"GameAssembly.dll")));
        MH_Initialize();
        const bool ok =
            MH_CreateHook(reinterpret_cast<void*>(app::GameStateManager_Update),
                reinterpret_cast<void*>(&hkUpdate), reinterpret_cast<void**>(&oUpdate)) == MH_OK
            && MH_CreateHook(reinterpret_cast<void*>(app::PlayFabManager_OnGetAuthSessionTicketResponse),
                reinterpret_cast<void*>(&hkOnTicket), reinterpret_cast<void**>(&oOnTicket)) == MH_OK
            && MH_CreateHook(reinterpret_cast<void*>(app::PlayFabManager_TryGetRundownTimerData),
                reinterpret_cast<void*>(&hkTimerData), reinterpret_cast<void**>(&oTimerData)) == MH_OK
            && MH_CreateHook(reinterpret_cast<void*>(app::Dam_EnemyDamageLimb_BulletDamage),
                reinterpret_cast<void*>(&hkBulletDamage), reinterpret_cast<void**>(&oBulletDamage)) == MH_OK
            && MH_CreateHook(reinterpret_cast<void*>(app::ExpeditionInTierData_GetSeeds),
                reinterpret_cast<void*>(&hkGetSeeds), reinterpret_cast<void**>(&oGetSeeds)) == MH_OK
            && InstallFeatureHooks()
            && InstallMeleeHooks()
            && MH_EnableHook(MH_ALL_HOOKS) == MH_OK;
        Event(ok ? "harness loaded" : "harness FAILED to hook");
    }
}

extern "C" BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID)
{
    // Does nothing unless the dev launcher started us
    if (reason == DLL_PROCESS_ATTACH && !g_dir.empty() && !g_role.empty() && GetModuleHandleW(L"GameAssembly.dll"))
    {
        DisableThreadLibraryCalls(module);
        Install();
    }
    return TRUE;
}
