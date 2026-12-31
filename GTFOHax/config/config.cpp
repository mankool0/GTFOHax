#include "globals.h" // first: the game's types clash with macros from the standard headers
#include "config.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include "esp.h"
#include "player.h"
#include "aimbot.h"
#include "helpers.h"
#include "savefile.h"
#include "i18n/i18n.h"

using json = nlohmann::json;
namespace fs = std::filesystem;

namespace
{
    constexpr const char* PRESET_NAMES[ESP::PRESET_COUNT] = { "Own", "Combat", "Stealth", "Loot", "Everything" }; // in saves

    // How each kind of value is stored. Decode returns false if the JSON doesn't hold one, and keeps the parts
    // of value that are missing from it.

    json Encode(bool value) { return value; }
    json Encode(int value) { return value; }
    json Encode(float value) { return value; }
    json Encode(const std::string& value) { return value; }
    json Encode(Aimbot::MagicBulletDirection value) { return (int)value; }
    json Encode(Aimbot::EnemyPriority value) { return (int)value; }
    json Encode(LabelLayout::Overlap value) { return (int)value; }
    json Encode(ESP::ZoneFilter::Area value) { return (int)value; }
    json Encode(ESP::ZoneFilter::Outside value) { return (int)value; }
    json Encode(ESP::Preset value) { return (int)value; }
    json Encode(const KeyBind& value) { return json::object({ {"KeyCode", (int)value.getKeyCode()} }); }
    json Encode(const KeyBindToggle& value) { return json::object({ {"KeyCode", (int)value.getKeyCode()}, {"ToggledOn", value.isToggled()} }); }
    json Encode(const ImVec4& value) { return json::object({ {"X", value.x}, {"Y", value.y}, {"Z", value.z}, {"W", value.w} }); }

    bool Decode(const json& j, bool& value)
    {
        if (!j.is_boolean())
            return false;
        value = j.get<bool>();
        return true;
    }

    bool Decode(const json& j, int& value)
    {
        if (!j.is_number())
            return false;
        double number = j.get<double>();
        if (!(number >= INT_MIN && number <= INT_MAX))
            return false;
        value = (int)number;
        return true;
    }

    bool Decode(const json& j, float& value)
    {
        if (!j.is_number() || !std::isfinite(j.get<float>()))
            return false;
        value = j.get<float>();
        return true;
    }

    bool Decode(const json& j, std::string& value)
    {
        if (!j.is_string())
            return false;
        value = j.get<std::string>();
        return true;
    }

    template <typename T>
    bool DecodeEnum(const json& j, T& value, int last)
    {
        int number;
        if (!Decode(j, number) || number < 0 || number > last)
            return false;
        value = (T)number;
        return true;
    }
    bool Decode(const json& j, Aimbot::MagicBulletDirection& value) { return DecodeEnum(j, value, Aimbot::FromPlayer); }
    bool Decode(const json& j, Aimbot::EnemyPriority& value) { return DecodeEnum(j, value, Aimbot::FOV); }
    bool Decode(const json& j, LabelLayout::Overlap& value) { return DecodeEnum(j, value, (int)LabelLayout::Overlap::Move); }
    bool Decode(const json& j, ESP::ZoneFilter::Area& value) { return DecodeEnum(j, value, (int)ESP::ZoneFilter::Area::Doors); }
    bool Decode(const json& j, ESP::ZoneFilter::Outside& value) { return DecodeEnum(j, value, (int)ESP::ZoneFilter::Outside::Hide); }
    bool Decode(const json& j, ESP::Preset& value) { return DecodeEnum(j, value, (int)ESP::PRESET_COUNT - 1); }

    template <typename T>
    bool DecodeMember(const json& j, const char* key, T& value)
    {
        auto it = j.find(key);
        return it == j.end() || Decode(*it, value);
    }

    bool Decode(const json& j, KeyBind& value)
    {
        int code = value.getKeyCode();
        if (!j.is_object() || !DecodeMember(j, "KeyCode", code) || code < 0 || code >= KeyBind::MAX)
            return false;
        value.setKeyCode((KeyBind::KeyCode)code);
        return true;
    }

    bool Decode(const json& j, KeyBindToggle& value)
    {
        return Decode(j, static_cast<KeyBind&>(value)) && DecodeMember(j, "ToggledOn", value.toggledOn);
    }

    bool Decode(const json& j, ImVec4& value)
    {
        return j.is_object() && DecodeMember(j, "X", value.x) && DecodeMember(j, "Y", value.y)
            && DecodeMember(j, "Z", value.z) && DecodeMember(j, "W", value.w);
    }

    // Other threads may be reading the setting, and its key may be waiting to be rebound
    template <typename T>
    void Assign(T& setting, const T& value) { setting = value; }
    void Assign(KeyBind& setting, const KeyBind& value) { setting.setKeyCode(value.getKeyCode()); }
    void Assign(KeyBindToggle& setting, const KeyBindToggle& value)
    {
        setting.setKeyCode(value.getKeyCode());
        setting.toggledOn = value.toggledOn;
    }

    // Stores the current settings
    struct Writer
    {
        json& doc;

        template <typename T>
        void operator()(const char* key, const T& setting) { doc[key] = Encode(setting); }

        template <typename F>
        void Object(const std::string& key, F describe)
        {
            json child = json::object();
            Writer writer{ child };
            describe(writer);
            doc[key] = std::move(child);
        }
    };

    // Goes through the settings in a save. Missing and invalid ones get their default, so nothing is left over
    // from the save that was used before.
    struct Reader
    {
        const json* doc; // nullptr if this part is missing
        const json& defaults;
        bool apply; // or only look for problems
        std::vector<std::string>& problems;
        std::string path;

        template <typename T>
        void operator()(const char* key, T& setting)
        {
            T value = setting;
            Decode(defaults.at(key), value);
            if (doc && doc->contains(key))
            {
                T saved = value;
                if (Decode(doc->at(key), saved))
                    value = saved;
                else
                    problems.push_back(path + key);
            }
            if (apply)
                Assign(setting, value);
        }

        template <typename F>
        void Object(const std::string& key, F describe) { Object(key, defaults.at(key), describe); }

        template <typename F>
        void Object(const std::string& key, const json& childDefaults, F describe)
        {
            const json* child = nullptr;
            if (doc && doc->contains(key))
            {
                if (doc->at(key).is_object())
                    child = &doc->at(key);
                else
                    problems.push_back(path + key);
            }
            Reader reader{ child, childDefaults, apply, problems, path + key + "." };
            describe(reader);
        }
    };

    // The parts of the settings that every ESP preset has its own values for are described separately

    template <typename V>
    void DescribePresetItem(V& v, ESP::WorldESPItem& item)
    {
        v("Enabled", item.enabled);
        v("RenderDistance", item.renderDistance);
        v("Priority", item.priority);
        v("AnyZone", item.anyZone);
    }

    template <typename V>
    void DescribeWorldItem(V& v, ESP::WorldESPItem& item)
    {
        DescribePresetItem(v, item);
        v("RenderColor", item.renderColor);
    }

    void DescribeWorldItems(Writer& v)
    {
        for (auto& [code, item] : ESP::espItemsMap)
            v.Object(code, [item](Writer& v) { DescribeWorldItem(v, *item); });
    }

    void DescribeWorldItems(Reader& v)
    {
        // A save can have items we don't list in the menu, and they are shown too
        if (v.apply)
        {
            std::erase_if(ESP::espItemsMap, [&v](const auto& entry) {
                if (ESP::espItems.contains(entry.first) || (v.doc && v.doc->contains(entry.first)))
                    return false;
                delete entry.second;
                return true;
            });
            if (v.doc)
                for (auto& [code, item] : v.doc->items())
                    if (!ESP::espItemsMap.contains(code))
                        ESP::espItemsMap[code] = new ESP::WorldESPItem();
        }

        ESP::WorldESPItem defaultItem;
        json defaults = json::object();
        Writer writer{ defaults };
        DescribeWorldItem(writer, defaultItem);

        auto describe = [&](const std::string& code, ESP::WorldESPItem& item) {
            defaults["Priority"] = ESP::GetDefaultPriority(code);
            defaults["AnyZone"] = ESP::IsObjectiveItem(code);
            v.Object(code, defaults, [&item](Reader& v) { DescribeWorldItem(v, item); });
            if (v.apply)
                item.outlineColor = defaultItem.outlineColor;
        };
        for (auto& [code, item] : ESP::espItemsMap)
            describe(code, *item);
        if (!v.apply && v.doc)
            for (auto& [code, item] : v.doc->items())
                if (!ESP::espItemsMap.contains(code))
                    describe(code, defaultItem);
    }

    template <typename V>
    void DescribeParts(V& v, ESP::EnemyParts& parts)
    {
        v("Box", parts.box);
        v("HealthBar", parts.healthBar);
        v("Skeleton", parts.skeleton);
        v("Name", parts.name);
        v("Type", parts.type);
        v("Health", parts.health);
        v("Distance", parts.distance);
        v("Dot", parts.dot);
    }

    template <typename V>
    void DescribeGroups(V& v, ESP::GroupSettings& settings)
    {
        v("Enabled", settings.enabled);
        v("Radius", settings.radius);
        v("MinSize", settings.minSize);
        v("StartDistance", settings.startDistance);
        v("SameType", settings.sameType);
        v("ExpandAimedAt", settings.expandAimedAt);
        v("SeparatePriority", settings.separatePriority);
    }

    template <typename V>
    void DescribeZoneFilter(V& v, ESP::ZoneFilter& settings)
    {
        v("Area", settings.area);
        v("MaxDoors", settings.maxDoors);
        v("Outside", settings.outside);
        v("Opacity", settings.opacity);
    }

    template <typename V>
    void DescribeDeclutter(V& v, ESP::Declutter& settings)
    {
        v("ShortEnemyLabels", settings.shortEnemyLabels);
        v("ShortItemLabels", settings.shortItemLabels);
        v("ItemDots", settings.itemDots);
        v("ItemDotDistance", settings.itemDotDistance);
        v("ItemNamePriority", settings.itemNamePriority);
        v("Focus", settings.focus);
        v("FocusRadius", settings.focusRadius);
        v.Object("FocusParts", [&](V& v) { DescribeParts(v, settings.focusParts); });
        v("Fade", settings.fade);
        v("MinOpacity", settings.minOpacity);
        v("ScaleText", settings.scaleText);
        v("MinTextSize", settings.minTextSize);
        v("MaxTextSize", settings.maxTextSize);
        v("FadeStart", settings.fadeStart);
        v("FadeEnd", settings.fadeEnd);
        v.Object("EnemyGroups", [&](V& v) { DescribeGroups(v, settings.enemyGroups); });
        v.Object("ItemGroups", [&](V& v) { DescribeGroups(v, settings.itemGroups); });
        v.Object("EnemyZones", [&](V& v) { DescribeZoneFilter(v, settings.enemyZones); });
        v.Object("ItemZones", [&](V& v) { DescribeZoneFilter(v, settings.itemZones); });
        v("WeaklingAnyZone", settings.enemyAnyZone[0]);
        v("StandardAnyZone", settings.enemyAnyZone[1]);
        v("SpecialAnyZone", settings.enemyAnyZone[2]);
        v("MiniBossAnyZone", settings.enemyAnyZone[3]);
        v("BossAnyZone", settings.enemyAnyZone[4]);
        v("ScoutAnyZone", settings.scoutAnyZone);
        v("AwakeAnyZone", settings.awakeAnyZone);
        v("Overlap", settings.overlap);
        v("MaxLabelMove", settings.maxLabelMove);
        v("LabelLines", settings.labelLines);
        v("HiddenDots", settings.hiddenDots);
        v("LimitLabels", settings.limitLabels);
        v("MaxLabels", settings.maxLabels);
        v("WeaklingPriority", settings.enemyPriorities[0]);
        v("StandardPriority", settings.enemyPriorities[1]);
        v("SpecialPriority", settings.enemyPriorities[2]);
        v("MiniBossPriority", settings.enemyPriorities[3]);
        v("BossPriority", settings.enemyPriorities[4]);
        v("LockedBoost", settings.lockedBoost);
        v("AimedAtBoost", settings.aimedAtBoost);
        v("AwakeBoost", settings.awakeBoost);
        v("ScoutBoost", settings.scoutBoost);
        v("CloseBoost", settings.closeBoost);
    }

    template <typename V>
    void DescribePresetSection(V& v, ESP::AgentESPSection& section)
    {
        v("Show", section.show);
        v("HealthBarText", section.healthBarText);
        v("HealthBarTextFull", section.healthBarTextFull);
        v("ShowInfo", section.showInfo);
        v("RenderDistance", section.renderDistance);
        v("DetailByDistance", section.detailByDistance);
        v("NearDistance", section.nearDistance);
        v("MidDistance", section.midDistance);
        v.Object("Near", [&](V& v) { DescribeParts(v, section.nearParts); });
        v.Object("Mid", [&](V& v) { DescribeParts(v, section.midParts); });
        v.Object("Far", [&](V& v) { DescribeParts(v, section.farParts); });
    }

    template <typename V>
    void DescribeAgentSection(V& v, ESP::AgentESPSection& section)
    {
        DescribePresetSection(v, section);
        v("BoxesColor", section.boxesColor);
        v("BoxesOutlineColor", section.boxesOutlineColor);
        v("HealthBarThickness", section.healthBarThickness);
        v("HealthBarTextColor", section.healthBarTextColor);
        v("HealthBarTextOutlineColor", section.healthBarTextOutlineColor);
        v("TextColor", section.textColor);
        v("TextOutlineColor", section.textOutlineColor);
        v("SkeletonColor", section.skeletonColor);
        v("SkeletonThickness", section.skeletonThickness);
    }

    template <typename V>
    void DescribeThreatColors(V& v, ESP::ThreatColors& settings)
    {
        v("Enabled", settings.enabled);
        v("Sleeping", settings.colors[(size_t)ESP::Threat::Sleeping]);
        v("Awake", settings.colors[(size_t)ESP::Threat::Awake]);
        v("Scout", settings.colors[(size_t)ESP::Threat::Scout]);
        v("Boss", settings.colors[(size_t)ESP::Threat::Boss]);
        v("Texts", settings.texts);
        v("Boxes", settings.boxes);
        v("Skeletons", settings.skeletons);
        v("HiddenBrightness", settings.hiddenBrightness);
    }

    ESP::Preset activePreset = ESP::Preset::Own;

    // Everything about the presets except their settings
    template <typename V>
    void DescribePresetOptions(V& v)
    {
        v("ActivePreset", activePreset);
        v("CyclePresetsKey", Config::cyclePresetsKey);
        v("RevealKey", Config::revealKey);
        v.Object("PresetsInCycle", [](V& v) {
            for (size_t i = 0; i < ESP::PRESET_COUNT; i++)
                v(PRESET_NAMES[i], Config::presetsInCycle[i]);
        });
    }

    template <typename V>
    void DescribeAimbot(V& v, Aimbot::Settings& settings)
    {
        v("ToggleKey", settings.toggleKey);
        v("HoldOnly", settings.holdOnly);
        v("HoldKey", settings.holdKey);
        v("SilentAim", settings.silentAim);
        v("MagicBullet", settings.magicBullet);
        v("MagicBulletDirection", settings.magicBulletDirection);
        v("MagicBulletOffset", settings.magicBulletOffset);
        v("HitGhostEnabled", settings.hitGhostEnabled);
        v("HitGhostDuration", settings.hitGhostDuration);
        v("HitGhostColor", settings.hitGhostColor);
        v("HitGhostThickness", settings.hitGhostThickness);
        v("BulletRayEnabled", settings.bulletRayEnabled);
        v("BulletRayDuration", settings.bulletRayDuration);
        v("BulletRayColor", settings.bulletRayColor);
        v("BulletRayThickness", settings.bulletRayThickness);
        v("TargetHighlight", settings.targetHighlight);
        v("TargetHighlightColor", settings.targetHighlightColor);
        v("TargetHighlightMarker", settings.targetHighlightMarker);
        v("HitPointMarker", settings.hitPointMarker);
        v("HitPointSize", settings.hitPointSize);
        v("HitPointThickness", settings.hitPointThickness);
        v("HitPointWeakspotColor", settings.hitPointWeakspotColor);
        v("HitPointNormalColor", settings.hitPointNormalColor);
        v("HitPointArmorColor", settings.hitPointArmorColor);
        v("VisibleOnly", settings.visibleOnly);
        v("AimAtArmor", settings.aimAtArmor);
        v("MaxDistance", settings.maxDistance);
        v("Smoothing", settings.smoothing);
        v("AimFOV", settings.aimFov);
        v("AimFOVColor", settings.aimFovColor);
        v("RenderFOV", settings.renderFOV);
        v("Priority", settings.priority);
    }

    // Every setting in a save, except the settings of the presets that aren't used right now. Writer and Reader both use
    // this list, so a new setting only has to be added here.
    template <typename V>
    void DescribeSettings(V& v)
    {
        v("Watermark", G::watermark);
        v("WatermarkCorner", G::watermarkCorner);
        v("GodmodeToggleKey", Player::godmodeToggleKey);
        v("InfiAmmoToggleKey", Player::infiAmmoToggleKey);
        v("GlueInstantToggleKey", Player::glueInstantToggleKey);
        v("InstaHackToggleKey", Player::instaHackToggleKey);
        v("InstantScanToggleKey", Player::instantScanToggleKey);
        v("SoloScanToggleKey", Player::soloScanToggleKey);
        v("AutoScanToggleKey", Player::autoScanToggleKey);
        v("FullAutoToggleKey", Player::fullAutoToggleKey);
        v("NoRecoilToggleKey", Player::noRecoilToggleKey);
        v("NoSpreadToggleKey", Player::noSpreadToggleKey);
        v("NoShakeToggleKey", Player::noShakeToggleKey);
        v("NoFogToggleKey", Player::noFogToggleKey);
        v("FullBrightToggleKey", Player::fullBrightToggleKey);
        v("SpeedModToggleKey", Player::speedModToggleKey);
        v("SpeedMulti", Player::speedMulti);
        v("FullBrightRange", Player::fullBrightRange);
        v("FullBrightIntensity", Player::fullBrightIntensity);
        v("FullBrightAngle", Player::fullBrightAngle);
        v("FullBrightColor", Player::fullBrightColor);
        v("OutgoingDamageToggleKey", Player::outgoingDamageToggleKey);
        v("OutgoingDamageMulti", Player::outgoingDamageMulti);
        v("LocalDamageToggleKey", Player::localDamageToggleKey);
        v("LocalDamageMulti", Player::localDamageMulti);
        v("TeamDamageToggleKey", Player::teamDamageToggleKey);
        v("TeamDamageMulti", Player::teamDamageMulti);
        v("ForceWeakspotToggleKey", Player::forceWeakspotToggleKey);
        v("TurretDamageToggleKey", Player::turretDamageToggleKey);
        v("TurretDamageMulti", Player::turretDamageMulti);
        v("TurretLocalOnly", Player::turretLocalOnly);
        v("GiveHealthKey", Player::giveHealthKey);
        v("GiveDisinKey", Player::giveDisinKey);
        v("GiveAmmoKey", Player::giveAmmoKey);
        v("AutoSelfReviveToggleKey", Player::autoSelfReviveToggleKey);
        v("SelfReviveKey", Player::selfReviveKey);
        v("FullHpReviveToggleKey", Player::fullHpReviveToggleKey);

        v("WorldESPToggleKey", ESP::worldESPToggleKey);
        v.Object("WorldESP", [](V& v) { DescribeWorldItems(v); });

        v.Object("EnemyESP", [](V& v) {
            v("ToggleKey", ESP::enemyESP.toggleKey);
            v.Object("VisibleSection", [](V& v) { DescribeAgentSection(v, ESP::enemyESP.visibleSec); });
            v.Object("NonVisibleSection", [](V& v) { DescribeAgentSection(v, ESP::enemyESP.nonVisibleSec); });
        });

        v.Object("Declutter", [](V& v) { DescribeDeclutter(v, ESP::declutter); });
        v.Object("ThreatColors", [](V& v) { DescribeThreatColors(v, ESP::threatColors); });
        DescribePresetOptions(v);

        v.Object("EnemyAimbot", [](V& v) { DescribeAimbot(v, Aimbot::settings); });
    }

    // The keys that were in every save up to version 1
    template <typename V>
    void DescribeMenuKeys(V& v)
    {
        v("MenuKey", G::menuKey);
        v("UnloadKey", G::unloadKey);
    }

    std::string active;

    // What all saves have in common
    template <typename V>
    void DescribeShared(V& v)
    {
        DescribeMenuKeys(v);
        v("CycleSavesKey", Config::cycleKey);
        v("LastSave", active);
    }

    // The settings that are different in each ESP preset, in the same places as in a save
    template <typename V, typename Items>
    void DescribePreset(V& v, Items& items, ESP::AgentESPSection& visibleSec, ESP::AgentESPSection& nonVisibleSec, ESP::Declutter& declutter)
    {
        v.Object("WorldESP", [&](V& v) {
            for (auto& [code, item] : items)
                v.Object(code, [&](V& v) {
                    if constexpr (std::is_pointer_v<typename Items::mapped_type>)
                        DescribePresetItem(v, *item);
                    else
                        DescribePresetItem(v, item);
                });
        });
        v.Object("EnemyESP", [&](V& v) {
            v.Object("VisibleSection", [&](V& v) { DescribePresetSection(v, visibleSec); });
            v.Object("NonVisibleSection", [&](V& v) { DescribePresetSection(v, nonVisibleSec); });
        });
        v.Object("Declutter", [&](V& v) { DescribeDeclutter(v, declutter); });
    }

    template <typename V>
    void DescribePreset(V& v, ESP::PresetSettings& settings)
    {
        DescribePreset(v, settings.items, settings.visibleSec, settings.nonVisibleSec, settings.declutter);
    }

    template <typename V>
    void DescribeShownPreset(V& v)
    {
        DescribePreset(v, ESP::espItemsMap, ESP::enemyESP.visibleSec, ESP::enemyESP.nonVisibleSec, ESP::declutter);
    }

    // The preset that the ESP settings belong to right now. It's not the active one while the reveal key is down.
    ESP::Preset shownPreset = ESP::Preset::Own;
    std::array<json, ESP::PRESET_COUNT> presets; // out of date for the shown one
    std::array<json, ESP::PRESET_COUNT> builtInPresets;

    json PresetSnapshot(ESP::Preset preset)
    {
        if (preset != shownPreset)
            return presets[(size_t)preset];
        json doc = json::object();
        Writer writer{ doc };
        DescribeShownPreset(writer);
        return doc;
    }

    void ReplaceShownPreset(const json& doc)
    {
        std::vector<std::string> problems;
        Reader reader{ &doc, doc, true, problems };
        DescribeShownPreset(reader);
    }

    void ShowPreset(ESP::Preset preset)
    {
        if (preset == shownPreset)
            return;
        presets[(size_t)shownPreset] = PresetSnapshot(shownPreset);
        ReplaceShownPreset(presets[(size_t)preset]);
        shownPreset = preset;
    }

    void UpdateBuiltInPresets()
    {
        for (size_t i = 0; i < ESP::PRESET_COUNT; i++)
        {
            ESP::PresetSettings settings = ESP::GetBuiltInPreset((ESP::Preset)i);
            builtInPresets[i] = json::object();
            Writer writer{ builtInPresets[i] };
            DescribePreset(writer, settings);
        }
    }

    // The settings of a save are the user's own ones, whatever preset is active. The presets are only in it if they
    // were changed.
    json Snapshot()
    {
        json doc = json::object({ {"Version", SaveFile::CURRENT_VERSION} });
        Writer writer{ doc };
        DescribeSettings(writer);
        if (shownPreset != ESP::Preset::Own)
            doc.merge_patch(presets[(size_t)ESP::Preset::Own]);

        json& changed = doc["Presets"] = json::object();
        for (size_t i = 1; i < ESP::PRESET_COUNT; i++)
            if (json preset = PresetSnapshot((ESP::Preset)i); preset != builtInPresets[i])
                changed[PRESET_NAMES[i]] = std::move(preset);
        return doc;
    }

    // Returns the settings of all presets in a save, with the built-in ones where they are missing
    std::array<json, ESP::PRESET_COUNT> ReadPresets(const json& doc, std::vector<std::string>& problems)
    {
        std::array<json, ESP::PRESET_COUNT> result;
        json allDefaults = json::object();
        for (size_t i = 1; i < ESP::PRESET_COUNT; i++)
            allDefaults[PRESET_NAMES[i]] = builtInPresets[i];
        const json parentDefaults = json::object({ {"Presets", allDefaults} });
        Reader reader{ &doc, parentDefaults, true, problems };
        reader.Object("Presets", [&](Reader& v) {
            for (size_t i = 1; i < ESP::PRESET_COUNT; i++)
                v.Object(PRESET_NAMES[i], [&](Reader& v) {
                    ESP::PresetSettings settings;
                    for (const auto& [code, unused] : ESP::espItemsMap)
                        settings.items[code];
                    DescribePreset(v, settings);
                    result[i] = json::object();
                    Writer writer{ result[i] };
                    DescribePreset(writer, settings);
                });
        });
        return result;
    }

    json SharedSnapshot()
    {
        json doc = json::object({ {"Version", SaveFile::CURRENT_VERSION} });
        Writer writer{ doc };
        DescribeShared(writer);
        return doc;
    }

    fs::path baseDir;
    json defaults;       // for what is missing in a save, so that the ESP looks the same as before in old ones
    json newSave;        // the settings of a new one
    json sharedDefaults;
    json savedSettings;  // what the active save holds, to notice unsaved changes
    json savedShared;
    bool sharedReadOnly = false; // it holds something we would lose: a newer version wrote it, or we can't read it
    bool sharedFailed = false;

    fs::path SavesDir() { return baseDir / "GTFOHax-saves"; }
    fs::path SharedPath() { return baseDir / "GTFOHax-shared.json"; }

    fs::path PathOf(const std::string& name)
    {
        return name.empty() ? baseDir / G::configPath : SavesDir() / SaveFile::ToPath(name + ".json");
    }

    void AddNotice(const char* key, std::vector<std::string> args = {})
    {
        Config::notices.push_back({ { key, std::move(args) } });
    }

    bool Exists(const fs::path& path)
    {
        std::error_code error;
        return fs::exists(path, error);
    }

    // Where the user finds a file, relative to the game folder
    std::string DisplayPath(const fs::path& path)
    {
        return SaveFile::ToUtf8(path.lexically_relative(baseDir));
    }

    std::vector<std::string> FindProblems(const json& doc)
    {
        std::vector<std::string> problems;
        Reader reader{ &doc, defaults, false, problems };
        DescribeSettings(reader);
        ReadPresets(doc, problems);
        return problems;
    }

    void Apply(const json& doc)
    {
        std::vector<std::string> problems;
        Reader reader{ &doc, defaults, true, problems };
        DescribeSettings(reader);
        shownPreset = ESP::Preset::Own;
        UpdateBuiltInPresets(); // the items may be different ones now
        presets = ReadPresets(doc, problems);
        ShowPreset(activePreset);
    }

    void SetActive(const std::string& name)
    {
        active = name;
        savedSettings = Snapshot();
    }

    bool SaveShared()
    {
        savedShared = SharedSnapshot();
        if (sharedReadOnly)
            return true;
        sharedFailed = !SaveFile::Write(SharedPath(), savedShared);
        return !sharedFailed;
    }

    void LoadShared()
    {
        SaveFile::Contents contents = SaveFile::Read(SharedPath());
        if (contents.status == SaveFile::Status::Ok || contents.status == SaveFile::Status::Newer)
        {
            std::vector<std::string> problems;
            Reader reader{ &contents.doc, sharedDefaults, true, problems };
            DescribeShared(reader);
            for (const std::string& problem : problems)
                il2cppi_log_write("Invalid value in " + DisplayPath(SharedPath()) + ": " + problem);
            if (!active.empty() && !SaveFile::IsValidName(active))
                active.clear();
        }
        sharedReadOnly = contents.status == SaveFile::Status::Newer || contents.status == SaveFile::Status::Unreadable;
        if (contents.status == SaveFile::Status::Damaged)
            SaveFile::Backup(SharedPath(), contents.bytes, SaveFile::DAMAGED_KIND);
        savedShared = SharedSnapshot();
    }

    // Replaces an old save with its converted version. Returns the backup, or an empty path if it failed, in
    // which case the save wasn't changed.
    fs::path ReplaceOldSave(const fs::path& path, const SaveFile::Contents& old, const json& converted)
    {
        fs::path backup = SaveFile::Backup(path, old.bytes, SaveFile::OldVersionKind(old.version));
        if (backup.empty() || !SaveFile::Write(path, converted))
            return {};
        il2cppi_log_write("Updated " + DisplayPath(path) + " from version " + std::to_string(old.version) + " to " + std::to_string(SaveFile::CURRENT_VERSION) + ", the original is in " + DisplayPath(backup));
        return backup;
    }

    // If it returns false, the settings and the active save are still the same as before
    bool LoadSave(const std::string& name, bool startup)
    {
        const fs::path path = PathOf(name);
        SaveFile::Contents contents = SaveFile::Read(path);
        switch (contents.status)
        {
        case SaveFile::Status::Ok:
            break;
        case SaveFile::Status::Missing:
            if (name.empty()) // a new install
            {
                Apply(newSave);
                SetActive(name);
                return true;
            }
            AddNotice("notice_save_missing", { name });
            return false;
        case SaveFile::Status::Newer:
            AddNotice("notice_save_newer", { name });
            return false;
        default:
            AddNotice("notice_save_damaged", { name });
            return false;
        }

        const bool old = contents.version < SaveFile::CURRENT_VERSION;
        json doc = contents.doc;
        try
        {
            SaveFile::Convert(doc, contents.version);
        }
        catch (const std::exception& e)
        {
            il2cppi_log_write("Failed to update " + DisplayPath(path) + " from version " + std::to_string(contents.version) + ": " + e.what());
            AddNotice("notice_update_failed");
            return false;
        }

        std::vector<std::string> problems = FindProblems(doc);

        // An older version of the mod only knows the Default save, so its keys are the ones the user expects
        bool keysSaved = true;
        if (contents.version == 1 && ((startup && name.empty()) || !Exists(SharedPath())))
        {
            Reader reader{ &contents.doc, sharedDefaults, true, problems };
            DescribeMenuKeys(reader);
            keysSaved = SaveShared();
        }

        for (const std::string& problem : problems)
            il2cppi_log_write("Invalid value in " + DisplayPath(path) + ", using the default: " + problem);

        if (old)
        {
            fs::path backup;
            if (problems.empty() && keysSaved)
                backup = ReplaceOldSave(path, contents, doc);
            if (!backup.empty())
                Config::notices.push_back({ { "notice_updated", { DisplayPath(backup) } }, backup, path });
            else
                AddNotice("notice_update_failed");
        }
        else if (!problems.empty())
            AddNotice("notice_save_partly_damaged", { name });

        Apply(doc);
        SetActive(name);
        return true;
    }

    // Whatever is in the file now that we would lose is backed up first
    bool SaveTo(const std::string& name)
    {
        const fs::path path = PathOf(name);
        SaveFile::Contents old = SaveFile::Read(path);
        if (old.status == SaveFile::Status::Newer)
        {
            AddNotice("notice_save_newer", { name });
            return false;
        }

        std::string backupKind;
        if (old.status == SaveFile::Status::Damaged)
            backupKind = SaveFile::DAMAGED_KIND;
        else if (old.status == SaveFile::Status::Ok && old.version < SaveFile::CURRENT_VERSION)
            backupKind = SaveFile::OldVersionKind(old.version);
        else if (old.status == SaveFile::Status::Ok && !FindProblems(old.doc).empty())
            backupKind = SaveFile::DAMAGED_KIND;

        bool saved = old.status != SaveFile::Status::Unreadable
            && (backupKind.empty() || !SaveFile::Backup(path, old.bytes, backupKind).empty())
            && SaveFile::Write(path, Snapshot());
        if (saved && sharedFailed)
            saved = SaveShared();
        if (!saved)
            AddNotice("notice_save_failed", { name });
        return saved;
    }

    bool CreateSavesDir()
    {
        std::error_code error;
        fs::create_directories(SavesDir(), error);
        if (error)
            il2cppi_log_write("Failed to create " + DisplayPath(SavesDir()) + ": " + error.message());
        return !error;
    }

    void RemoveToggles(json& doc)
    {
        if (!doc.is_object())
            return;
        doc.erase("ToggledOn");
        doc.erase("ActivePreset");
        for (auto& child : doc)
            RemoveToggles(child);
    }

    using Clock = std::chrono::steady_clock;
    Config::Toast toast;

    void ShowToast(const char* key, std::vector<std::string> args, bool confirm = false)
    {
        const bool replaced = Config::GetToast() != nullptr;
        const Clock::time_point now = Clock::now();
        toast = { { key, std::move(args) }, confirm, replaced, now, now + std::chrono::seconds(confirm ? 5 : 3) };
    }

    void SwitchToNextSave()
    {
        // Toggles don't count: they change all the time while playing, and only the menu can ask
        const bool confirmed = Config::GetToast() && toast.confirm && toast.message.args[0] == active;
        if (!confirmed && Config::HasUnsavedChanges(true))
        {
            ShowToast("toast_unsaved_changes", { active, Config::cycleKey.toString() }, true);
            return;
        }

        std::vector<std::string> names = Config::List();
        names.insert(names.begin(), "");
        size_t current = std::find(names.begin(), names.end(), active) - names.begin();
        // Skips the ones that can't be loaded
        for (size_t i = 1; i <= names.size(); i++)
        {
            const std::string& name = names[(current + i) % names.size()];
            if (name != active && LoadSave(name, false))
            {
                ShowToast("toast_save_loaded", { name });
                return;
            }
        }
        ShowToast("toast_no_other_saves", {});
    }

    void SwitchToNextPreset()
    {
        for (size_t i = 1; i < ESP::PRESET_COUNT; i++)
        {
            const size_t next = ((size_t)activePreset + i) % ESP::PRESET_COUNT;
            if (!Config::presetsInCycle[next])
                continue;
            Config::SwitchPreset((ESP::Preset)next);
            break;
        }
        ShowToast("toast_preset", { I18N::T(Config::GetPresetKey(activePreset)) });
    }
}

namespace Config
{
    std::deque<Notice> notices;
    KeyBind cycleKey;
    KeyBind cyclePresetsKey;
    KeyBind revealKey;
    std::array<bool, ESP::PRESET_COUNT> presetsInCycle = { true, true, true, true, true };

    void Load()
    {
        try
        {
            baseDir = fs::current_path();
            UpdateBuiltInPresets();
            defaults = Snapshot();
            ESP::UseSuggestedDeclutter();
            ESP::threatColors.enabled = true;
            newSave = Snapshot();
            Apply(defaults);
            sharedDefaults = SharedSnapshot();
            LoadShared();

            std::string name = active;
            if (!name.empty() && !Exists(PathOf(name)))
            {
                il2cppi_log_write("The last used save, " + name + ", doesn't exist anymore. Loading the Default save.");
                name.clear();
            }
            // If it can't be loaded, keep the default settings. Saving won't overwrite anything that isn't backed up.
            if (!LoadSave(name, true))
                SetActive(name);
        }
        catch (const std::exception& e)
        {
            il2cppi_log_write(std::string("Failed to load the settings: ") + e.what());
        }
    }

    void UpdateInput()
    {
        if (cyclePresetsKey.isPressed() && !cyclePresetsKey.isWaiting())
            SwitchToNextPreset();
        // In the menu, it has to be clear which settings are changed
        const bool reveal = revealKey.isDown() && !revealKey.isWaiting() && !G::showMenu;
        ShowPreset(reveal ? ESP::Preset::Everything : activePreset);

        if (cycleKey.isPressed() && !cycleKey.isWaiting())
            SwitchToNextSave();

        // The shared settings are saved as soon as they change
        if (!G::menuKey.isWaiting() && !G::unloadKey.isWaiting() && !cycleKey.isWaiting())
        {
            static KeyBind menuKey, unloadKey, cycle;
            static std::string lastActive;
            static bool first = true;
            if (first || !(menuKey == G::menuKey) || !(unloadKey == G::unloadKey) || !(cycle == cycleKey) || lastActive != active)
            {
                first = false;
                menuKey = G::menuKey;
                unloadKey = G::unloadKey;
                cycle = cycleKey;
                lastActive = active;
                if (SharedSnapshot() != savedShared && !SaveShared())
                    AddNotice("notice_shared_failed");
            }
        }
    }

    ESP::Preset ActivePreset()
    {
        return activePreset;
    }

    void SwitchPreset(ESP::Preset preset)
    {
        activePreset = preset;
        ShowPreset(preset);
    }

    bool IsPresetChanged()
    {
        return PresetSnapshot(activePreset) != builtInPresets[(size_t)activePreset];
    }

    void ResetPreset()
    {
        ShowPreset(activePreset);
        ReplaceShownPreset(builtInPresets[(size_t)activePreset]);
    }

    const char* GetPresetKey(ESP::Preset preset)
    {
        static constexpr const char* keys[ESP::PRESET_COUNT] = { "preset_own", "preset_combat", "preset_stealth", "preset_loot", "preset_everything" };
        return keys[(size_t)preset];
    }

    std::string Format(const Message& message)
    {
        const std::string text = I18N::T(message.key);
        std::string result;
        for (size_t i = 0; i < text.size(); i++)
        {
            const size_t arg = i + 2 < text.size() ? text[i + 1] - '0' : 0;
            if (text[i] == '{' && i + 2 < text.size() && text[i + 2] == '}' && arg < message.args.size())
            {
                result += message.args[arg].empty() ? I18N::T("config_default_save") : message.args[arg];
                i += 2;
            }
            else
                result += text[i];
        }
        return result;
    }

    const Toast* GetToast()
    {
        return Clock::now() < toast.end ? &toast : nullptr;
    }

    const std::string& Active()
    {
        return active;
    }

    std::vector<std::string> List()
    {
        return SaveFile::ListNames(SavesDir());
    }

    bool HasUnsavedChanges(bool ignoreToggles)
    {
        json current = Snapshot();
        if (!ignoreToggles)
            return current != savedSettings;
        json saved = savedSettings;
        RemoveToggles(current);
        RemoveToggles(saved);
        return current != saved;
    }

    const char* CheckName(const std::string& name, const std::string& ownName)
    {
        if (!SaveFile::IsValidName(name))
            return "config_name_invalid";
        if (!ownName.empty() && SaveFile::SameName(name, ownName))
            return nullptr;
        // Whatever language it is shown in, the Default save is called this in our texts
        if (SaveFile::SameName(name, "Default") || SaveFile::SameName(name, I18N::T("config_default_save")) || Exists(PathOf(name)))
            return "config_name_taken";
        return nullptr;
    }

    std::string SuggestName(const std::string& base)
    {
        const std::string start = base.empty() ? I18N::T("config_default_save") : base;
        for (int i = 2; i < 100; i++)
        {
            std::string name = start + " " + std::to_string(i);
            if (!CheckName(name))
                return name;
        }
        return "";
    }

    bool Save()
    {
        if (!active.empty())
            CreateSavesDir();
        if (!SaveTo(active))
            return false;
        SetActive(active);
        return true;
    }

    bool Switch(const std::string& name)
    {
        return LoadSave(name, false);
    }

    bool Create(const std::string& name, bool useDefaults)
    {
        const json doc = useDefaults ? newSave : Snapshot();
        if (CheckName(name) || !CreateSavesDir() || !SaveFile::WriteBytes(PathOf(name), doc.dump(4) + "\n", false))
        {
            AddNotice("notice_save_failed", { name });
            return false;
        }
        if (useDefaults)
            Apply(doc);
        SetActive(name);
        return true;
    }

    bool Duplicate(const std::string& name, const std::string& newName)
    {
        SaveFile::Contents contents = SaveFile::Read(PathOf(name));
        if (contents.status == SaveFile::Status::Missing && name.empty()) // never saved
            contents.bytes = newSave.dump(4) + "\n";
        else if (contents.status == SaveFile::Status::Missing || contents.status == SaveFile::Status::Unreadable)
        {
            AddNotice("notice_save_failed", { newName });
            return false;
        }

        // An old save is copied as it is and converted when it's loaded
        if (CheckName(newName) || !CreateSavesDir() || !SaveFile::WriteBytes(PathOf(newName), contents.bytes, false))
        {
            AddNotice("notice_save_failed", { newName });
            return false;
        }
        return true;
    }

    bool Rename(const std::string& name, const std::string& newName)
    {
        if (name.empty() || CheckName(newName, name) || !MoveFileExW(PathOf(name).wstring().c_str(), PathOf(newName).wstring().c_str(), MOVEFILE_WRITE_THROUGH))
        {
            il2cppi_log_write("Failed to rename the save " + name + " to " + newName + " (Windows error " + std::to_string(GetLastError()) + ")");
            AddNotice("notice_rename_failed", { name });
            return false;
        }
        if (active == name)
            active = newName;
        return true;
    }

    bool Delete(const std::string& name)
    {
        if (name.empty() || !DeleteFileW(PathOf(name).wstring().c_str()))
        {
            il2cppi_log_write("Failed to delete the save " + name + " (Windows error " + std::to_string(GetLastError()) + ")");
            AddNotice("notice_delete_failed", { name });
            return false;
        }
        if (active == name && !LoadSave("", false))
            SetActive("");
        return true;
    }

    void RestoreBackup(const Notice& notice)
    {
        SaveFile::Contents backup = SaveFile::Read(notice.backup);
        bool restored = backup.status == SaveFile::Status::Ok && SaveFile::WriteBytes(notice.original, backup.bytes, true);
        AddNotice(restored ? "notice_restored" : "notice_restore_failed", { DisplayPath(notice.backup) });
    }
}
