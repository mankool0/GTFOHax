#pragma once
#include <chrono>
#include <deque>
#include <filesystem>
#include <string>
#include <vector>
#include "InputUtil.h"
#include "presets.h"

// Saves are named files with all settings. The empty name is the Default save, GTFOHax.json; the others are in
// the GTFOHax-saves folder. The menu keys and the last used save are the same for all of them and are kept in
// GTFOHax-shared.json.
//
// Load runs before the hooks are created. Everything else has to be called on the render thread: that is the
// only one that uses the world ESP map, and the settings other threads read are only ever changed in place.
namespace Config
{
    // Translated when it is shown, because saves are loaded before there is a language
    struct Message
    {
        const char* key;
        std::vector<std::string> args; // replace {0}, {1}... An empty one is the Default save.
    };

    // Shown as a popup the next time the menu is open
    struct Notice
    {
        Message message;
        // Set if the popup should offer to put this backup back
        std::filesystem::path backup;
        std::filesystem::path original;
    };

    // A short message shown over the game
    struct Toast
    {
        Message message; // {0} is the name of a save or a preset
        bool confirm = false; // the next save key has to be pressed again before the end
        bool replaced = false; // there was one on screen already
        std::chrono::steady_clock::time_point start, end;
    };

    extern std::deque<Notice> notices;
    extern KeyBind cycleKey;

    // The ESP presets are part of the save
    extern KeyBind cyclePresetsKey;
    extern KeyBind revealKey; // shows the Everything preset while it's down
    extern std::array<bool, ESP::PRESET_COUNT> presetsInCycle;

    void Load();
    void UpdateInput();

    ESP::Preset ActivePreset();
    // Changes to the ESP settings are kept in the preset that was active
    void SwitchPreset(ESP::Preset preset);
    bool IsPresetChanged(); // whether the active one differs from the built-in one
    void ResetPreset();
    const char* GetPresetKey(ESP::Preset preset); // of its translated name

    std::string Format(const Message& message);
    // The one to show right now, or nullptr
    const Toast* GetToast();

    const std::string& Active();
    // Without the Default save
    std::vector<std::string> List();
    bool HasUnsavedChanges(bool ignoreToggles = false);

    // Returns what is wrong with a name for a new save, or nullptr. ownName is the save being renamed.
    const char* CheckName(const std::string& name, const std::string& ownName = "");
    std::string SuggestName(const std::string& base);

    // These return false and add a notice if they fail
    bool Save();
    bool Switch(const std::string& name);
    bool Create(const std::string& name, bool useDefaults);
    bool Duplicate(const std::string& name, const std::string& newName);
    bool Rename(const std::string& name, const std::string& newName);
    bool Delete(const std::string& name);
    void RestoreBackup(const Notice& notice);
}
