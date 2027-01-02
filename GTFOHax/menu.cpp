#include "menu.h"
#include "globals.h"
#include "hacks/esp.h"
#include "hacks/player.h"
#include "hacks/enemy.h"
#include "hacks/aimbot.h"
#include "hacks/loading.h"
#include "config/config.h"
#include "ui.h"
#include "menu_style.h"
#include "imgui_internal.h"
#include "i18n/i18n.h"
#include <algorithm>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <cmath>
#include <helpers.h>

// Use functions instead of static arrays to support dynamic translation
const char* GetTab(int index) {
    const char* keys[] = {"tab_player", "tab_esp", "tab_aimbot", "tab_misc", "tab_config"};
    if (index >= 0 && index < 5) return I18N::T(keys[index]);
    return "";
}

const char* GetCorner(int index) {
    const char* keys[] = {"corner_top_left", "corner_top_right", "corner_bottom_left", "corner_bottom_right"};
    if (index >= 0 && index < 4) return I18N::T(keys[index]);
    return "";
}

void RenderWatermark()
{
    if (!G::watermark)
        return;

    ImGuiWindowFlags window_flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
    if (G::watermarkCorner != -1)
    {
        const float PAD = 10.0f;
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImVec2 work_pos = viewport->WorkPos;
        ImVec2 work_size = viewport->WorkSize;
        ImVec2 window_pos, window_pos_pivot;
        window_pos.x = (G::watermarkCorner & 1) ? (work_pos.x + work_size.x - PAD) : (work_pos.x + PAD);
        window_pos.y = (G::watermarkCorner & 2) ? (work_pos.y + work_size.y - PAD) : (work_pos.y + PAD);
        window_pos_pivot.x = (G::watermarkCorner & 1) ? 1.0f : 0.0f;
        window_pos_pivot.y = (G::watermarkCorner & 2) ? 1.0f : 0.0f;
        ImGui::SetNextWindowPos(window_pos, ImGuiCond_Always, window_pos_pivot);
        window_flags |= ImGuiWindowFlags_NoMove;
    }
    // It isn't a part of the menu, so it doesn't change with that one's style
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.06f, 0.06f, 0.06f, 0.35f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.43f, 0.43f, 0.50f, 0.50f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 8.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(32.0f, 32.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::Begin("Watermark", 0, window_flags);
    ImGui::PushFont(G::popupFont, 14.0f);
    static const std::string version = LIBRARY_VERSION;
    static const std::string watermarkText = "UnKnoWnCheaTs.me | mankool | V" + version;
    ImGui::Text(watermarkText.c_str());
    ImGui::PopFont();
    ImGui::End();
    ImGui::PopStyleVar(4);
    ImGui::PopStyleColor(3);
}

static void ColorButton(const char* id, ImVec4& color)
{
    ImGui::ColorEdit4(id, (float*)&color, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
}

template <typename T>
static void EnumCombo(const char* id, T& value, std::initializer_list<std::pair<const char*, T>> choices)
{
    const char* current = "";
    for (const auto& [key, choice] : choices)
        if (choice == value)
            current = I18N::T(key);
    if (!ImGui::BeginCombo(id, current))
        return;
    for (const auto& [key, choice] : choices)
        if (ImGui::Selectable(I18N::T(key), choice == value))
            value = choice;
    ImGui::EndCombo();
}

static void HelpMarker(const char* key)
{
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (!ImGui::BeginItemTooltip())
        return;
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24.0f);
    ImGui::TextUnformatted(I18N::T(key));
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

// Where the hotkeys and values of the Player and Aimbot tabs start. Fits the longest name in both languages.
static float ValueX()
{
    return ImGui::GetFontSize() * 19.0f;
}

static void HotkeyAtValueX(KeyBind& key)
{
    // The button has an empty name in front of it
    ImGui::SameLine(ValueX() - ImGui::GetStyle().ItemSpacing.x);
    ImGui::Hotkey("", key);
}

enum RowFlags
{
    ROW_HELP = 1, // explained by the text with the same name and _help
    ROW_HOST = 2, // only the host's game decides about this
    ROW_HOST_PARTLY = 4, // not about everything. What still works has the same name and _client.
};

static void RowTags(const char* key, int flags)
{
    if (flags & (ROW_HOST | ROW_HOST_PARTLY))
    {
        const bool notHost = G::inLevel && !(*app::SNet__TypeInfo)->static_fields->_IsMaster_k__BackingField;
        ImGui::SameLine();
        ImGui::TextColored(notHost ? ImGui::ColorConvertU32ToFloat4(MenuStyle::TextColor(IM_COL32(255, 153, 51, 255))) : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled), "%s", I18N::T("host_tag"));
        if (flags & ROW_HOST_PARTLY)
            ImGui::SetItemTooltip("%s", I18N::T((std::string(key) + "_client").c_str()));
        else
            ImGui::SetItemTooltip("%s", I18N::T(notHost ? "host_tag_not_host" : "host_tag_help"));
    }
    if (flags & ROW_HELP)
        HelpMarker((std::string(key) + "_help").c_str());
}

static void ToggleRow(const char* key, KeyBindToggle& toggle, int flags = 0)
{
    ImGui::PushID(key);
    ImGui::Checkbox(I18N::T(key), &toggle.toggledOn);
    RowTags(key, flags);
    HotkeyAtValueX(toggle);
    ImGui::PopID();
}

static void ButtonRow(const char* key, KeyBind& hotkey, void (*action)())
{
    ImGui::PushID(key);
    if (ImGui::Button(I18N::T(key)))
        action();
    HotkeyAtValueX(hotkey);
    ImGui::PopID();
}

// The value follows
static void ValueRow(const char* key, int flags = 0)
{
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(I18N::T(key));
    RowTags(key, flags);
    ImGui::SameLine(ValueX());
    ImGui::SetNextItemWidth(-FLT_MIN);
}

static void MultiplierRow(const char* key, KeyBindToggle& toggle, float& value, float min, int flags = 0)
{
    ToggleRow(key, toggle, flags);
    if (!toggle.isToggled())
        return;
    ImGui::Indent();
    ImGui::SliderFloat((std::string("##") + key).c_str(), &value, min, 100.0f);
    ImGui::Unindent();
}

void RenderTabPlayer()
{
    ToggleRow("player_godmode", Player::godmodeToggleKey, ROW_HOST_PARTLY | ROW_HELP);
    ToggleRow("player_infinite_ammo", Player::infiAmmoToggleKey);
    ToggleRow("player_infinite_stamina", Player::infiStaminaToggleKey, ROW_HELP);
    ToggleRow("player_gluegun_no_cooldown", Player::glueInstantToggleKey);
    ToggleRow("player_instant_hack", Player::instaHackToggleKey);
    ToggleRow("player_instant_interact", Player::instantInteractToggleKey, ROW_HELP);
    ToggleRow("player_instant_scan", Player::instantScanToggleKey, ROW_HOST | ROW_HELP);
    ToggleRow("player_solo_scan", Player::soloScanToggleKey, ROW_HOST | ROW_HELP);
    ToggleRow("player_auto_scan", Player::autoScanToggleKey, ROW_HOST | ROW_HELP);
    ToggleRow("player_show_codes", Player::showCodesToggleKey, ROW_HELP);
    ToggleRow("player_full_auto", Player::fullAutoToggleKey);
    ToggleRow("player_instant_melee_charge", Player::instantMeleeChargeToggleKey, ROW_HELP);
    ToggleRow("player_no_recoil", Player::noRecoilToggleKey);
    ToggleRow("player_no_spread", Player::noSpreadToggleKey);
    ToggleRow("player_no_shake", Player::noShakeToggleKey, ROW_HELP);
    ToggleRow("player_no_fog", Player::noFogToggleKey);

    ToggleRow("player_speed_modifier", Player::speedModToggleKey);
    if (Player::speedModToggleKey.toggledOn)
    {
        ImGui::Indent();
        ImGui::SliderFloat(I18N::T("player_speed_multiplier"), &Player::speedMulti, 1.0f, 10.0f, "%.2fx");
        ImGui::Unindent();
    }

    ToggleRow("player_full_bright", Player::fullBrightToggleKey, ROW_HELP);
    if (Player::fullBrightToggleKey.toggledOn)
    {
        ImGui::Indent();
        ImGui::SliderFloat(I18N::T("player_full_bright_intensity"), &Player::fullBrightIntensity, 0.0f, 2.0f);
        ImGui::ColorEdit3(I18N::T("player_full_bright_color"), (float*)&Player::fullBrightColor);
        ImGui::Unindent();
    }

    ImGui::SeparatorText(I18N::T("player_damage_multipliers"));
    MultiplierRow("player_damage_enemy", Player::outgoingDamageToggleKey, Player::outgoingDamageMulti, 0.1f, ROW_HOST);
    MultiplierRow("player_damage_received_self", Player::localDamageToggleKey, Player::localDamageMulti, 0.0f, ROW_HOST);
    MultiplierRow("player_damage_received_team", Player::teamDamageToggleKey, Player::teamDamageMulti, 0.0f, ROW_HOST);
    ToggleRow("player_force_weakspot", Player::forceWeakspotToggleKey, ROW_HELP);
    MultiplierRow("player_turret_damage", Player::turretDamageToggleKey, Player::turretDamageMulti, 0.1f, ROW_HOST);
    if (Player::turretDamageToggleKey.isToggled())
    {
        ImGui::Indent();
        ImGui::Checkbox(I18N::T("player_turret_local_only"), &Player::turretLocalOnly);
        ImGui::Unindent();
    }

    ImGui::Separator();
    ButtonRow("player_give_health", Player::giveHealthKey, Player::GiveLocalHealth);
    ButtonRow("player_give_disinfection", Player::giveDisinKey, Player::GiveLocalDisinfection);
    ButtonRow("player_give_ammo", Player::giveAmmoKey, Player::GiveLocalAmmo);

    ImGui::Separator();
    ToggleRow("player_auto_self_revive", Player::autoSelfReviveToggleKey);
    ButtonRow("player_self_revive", Player::selfReviveKey, Player::SelfRevive);
    ToggleRow("player_full_hp_revive", Player::fullHpReviveToggleKey);
}

// A slider below its name
static void NamedSlider(const char* key, int* value, int min, int max, const char* format = "%d")
{
    ImGui::Text("%s", I18N::T(key));
    ImGui::SetNextItemWidth(-MenuStyle::Scaled(21.0f));
    ImGui::SliderInt((std::string("##") + key).c_str(), value, min, max, format);
}

static void NamedSlider(const char* key, float* value, float min, float max, const char* format)
{
    ImGui::Text("%s", I18N::T(key));
    ImGui::SetNextItemWidth(-MenuStyle::Scaled(21.0f));
    ImGui::SliderFloat((std::string("##") + key).c_str(), value, min, max, format);
}

static constexpr float FEATURE_VALUE_X = 250.0f;

// A switch with its explanation. What belongs to it can follow in the same line, and is disabled while it's off.
static void FeatureSwitch(const char* key, bool& enabled)
{
    ImGui::Checkbox(I18N::T(key), &enabled);
    HelpMarker((std::string(key) + "_help").c_str());
}

static void FeatureSlider(const char* id, const char* formatKey, int& value, int min, int max, bool enabled)
{
    ImGui::SameLine(MenuStyle::Scaled(FEATURE_VALUE_X));
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::BeginDisabled(!enabled);
    ImGui::SliderInt(id, &value, min, max, I18N::T(formatKey), ImGuiSliderFlags_AlwaysClamp);
    ImGui::EndDisabled();
}

// The same without a switch: what follows is always available
static void FeatureName(const char* key)
{
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(I18N::T(key));
    HelpMarker((std::string(key) + "_help").c_str());
    ImGui::SameLine(MenuStyle::Scaled(FEATURE_VALUE_X));
    ImGui::SetNextItemWidth(-FLT_MIN);
}

static constexpr std::pair<const char*, ESP::EnemyPart ESP::AgentESPSection::*> ENEMY_PARTS[] = {
    { "esp_2d_boxes", &ESP::AgentESPSection::box },
    { "esp_healthbar", &ESP::AgentESPSection::healthBar },
    { "esp_skeleton", &ESP::AgentESPSection::skeleton },
    { "esp_name", &ESP::AgentESPSection::name },
    { "esp_type", &ESP::AgentESPSection::type },
    { "esp_health", &ESP::AgentESPSection::health },
    { "esp_distance", &ESP::AgentESPSection::distance },
    { "esp_state", &ESP::AgentESPSection::state },
};

// A switch, and up to which distance it's shown. The end of the slider means that there is no limit.
static void EnemyPartSetting(ESP::EnemyPart& part, int end)
{
    ImGui::Checkbox("##Shown", &part.enabled);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::BeginDisabled(!part.enabled);
    int distance = (std::min)(part.maxDistance, end);
    if (ImGui::SliderInt("##Distance", &distance, 0, end, distance >= end ? I18N::T("esp_no_limit") : "%d m", ImGuiSliderFlags_AlwaysClamp))
        part.maxDistance = distance >= end ? ESP::EnemyPart::NO_LIMIT : distance;
    ImGui::EndDisabled();
}

// A table with the settings of visible enemies next to those of the others
static bool BeginSectionTable(const char* id)
{
    if (!ImGui::BeginTable(id, 3, ImGuiTableFlags_SizingStretchSame))
        return false;
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, MenuStyle::Scaled(140.0f));
    ImGui::TableSetupColumn("Visible");
    ImGui::TableSetupColumn("NonVisible");
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(1);
    ImGui::TextUnformatted(I18N::T("esp_visible"));
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(I18N::T("esp_non_visible"));
    return true;
}

template <typename F>
static void SectionRow(const char* key, F renderSetting, bool hasHelp = false)
{
    ImGui::PushID(key);
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(I18N::T(key));
    if (hasHelp)
        HelpMarker((std::string(key) + "_help").c_str());
    for (ESP::AgentESPSection* section : { &ESP::enemyESP.visibleSec, &ESP::enemyESP.nonVisibleSec })
    {
        ImGui::TableNextColumn();
        ImGui::PushID(section);
        ImGui::SetNextItemWidth(-FLT_MIN);
        renderSetting(*section);
        ImGui::PopID();
    }
    ImGui::PopID();
}

// How the states of an enemy look, the same for visible enemies and the others
static void RenderStateLooks()
{
    constexpr int MAX_PLATE_DISTANCE = 100;

    ImGui::SeparatorText(I18N::T("esp_state"));
    if (!ImGui::BeginTable("States", 3))
        return;
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, MenuStyle::Scaled(140.0f));
    ImGui::TableSetupColumn("Color", ImGuiTableColumnFlags_WidthFixed, MenuStyle::Scaled(80.0f));
    ImGui::TableSetupColumn("Plate", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(1);
    ImGui::TextUnformatted(I18N::T("esp_state_color"));
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(I18N::T("esp_state_plate"));
    HelpMarker("esp_state_plate_help");

    const std::pair<const char*, ESP::StateLook*> looks[] = { { "ingame_asleep", &ESP::enemyESP.asleep }, { "ingame_noticing", &ESP::enemyESP.noticing },
        { "ingame_awake", &ESP::enemyESP.awake }, { "ingame_patrolling", &ESP::enemyESP.patrolling }, { "ingame_feelers", &ESP::enemyESP.feelers },
        { "ingame_screaming", &ESP::enemyESP.screaming } };
    for (const auto& [key, look] : looks)
    {
        ImGui::PushID(key);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(I18N::T(key));
        ImGui::TableNextColumn();
        ColorButton("##Color", look->color);
        ImGui::TableNextColumn();
        EnemyPartSetting(look->plate, MAX_PLATE_DISTANCE);
        ImGui::PopID();
    }
    ImGui::EndTable();
}

static void RenderEnemySettings()
{
    using Section = ESP::AgentESPSection;

    FeatureName("esp_out_of_reach");
    EnumCombo("##OutOfReach", ESP::enemyESP.outOfReach, { { "esp_out_of_reach_normal", ESP::OutOfReach::Normal },
        { "esp_out_of_reach_dimmed", ESP::OutOfReach::Dimmed }, { "esp_out_of_reach_hidden", ESP::OutOfReach::Hidden } });
    FeatureSwitch("esp_aim_details", ESP::enemyESP.aimDetails);

    if (BeginSectionTable("Basics"))
    {
        SectionRow("esp_show", [](Section& section) { ImGui::Checkbox("##Show", &section.show); });
        SectionRow("esp_texts", [](Section& section) { ImGui::Checkbox("##Texts", &section.showInfo); });
        SectionRow("esp_render_distance", [](Section& section) { ImGui::SliderInt("##Distance", &section.renderDistance, 0, 500, "%d m"); });
        // Each of them with how far away it's shown
        for (const auto& [key, part] : ENEMY_PARTS)
            // It can't be more than the distance of the enemies, and stays at the end when that one is changed
            SectionRow(key, [part = part](Section& section) { EnemyPartSetting(section.*part, section.renderDistance); }, part == &Section::state);
        ImGui::EndTable();
    }

    if (ImGui::TreeNode(I18N::T("esp_colors_and_lines")))
    {
        if (BeginSectionTable("Colors"))
        {
            SectionRow("esp_texts", [](Section& section) {
                ColorButton("##Color", section.textColor);
                section.textOutlineColor.w = section.textColor.w;
            });
            SectionRow("esp_2d_boxes", [](Section& section) {
                ColorButton("##Color", section.boxesColor);
                section.boxesOutlineColor.w = section.boxesColor.w;
            });
            SectionRow("esp_skeleton", [](Section& section) { ColorButton("##Color", section.skeletonColor); });
            SectionRow("esp_line_thickness", [](Section& section) { ImGui::SliderFloat("##Thickness", &section.skeletonThickness, 0.0f, 10.0f, "%.1f"); });
            SectionRow("esp_bar_thickness", [](Section& section) { ImGui::SliderInt("##Thickness", &section.healthBarThickness, 1, 20); });
            SectionRow("esp_healthbar_text", [](Section& section) {
                ImGui::Checkbox("##Shown", &section.healthBarText);
                ImGui::SameLine();
                ColorButton("##Color", section.healthBarTextColor);
                section.healthBarTextOutlineColor.w = section.healthBarTextColor.w;
            });
            SectionRow("esp_healthbar_full_text", [](Section& section) {
                ImGui::BeginDisabled(!section.healthBarText);
                ImGui::Checkbox("##Full", &section.healthBarTextFull);
                ImGui::EndDisabled();
            });
            ImGui::EndTable();
        }
        RenderStateLooks();
        ImGui::TreePop();
    }
}

static void RenderItemSettings()
{
    FeatureSwitch("esp_item_dots", ESP::itemDots);
    FeatureSlider("##ItemDotDistance", "esp_item_dot_distance", ESP::itemDotDistance, 10, 250, ESP::itemDots);

    static ImGuiTextFilter search;
    ImGui::SetNextItemWidth(MenuStyle::Scaled(205.0f));
    if (ImGui::InputTextWithHint("##Search", I18N::T("esp_item_search"), search.InputBuf, IM_ARRAYSIZE(search.InputBuf)))
        search.Build();
    // For all items that were found
    ImGui::SameLine();
    const bool enableAll = ImGui::Button(I18N::T(search.IsActive() ? "esp_items_enable_found" : "esp_items_enable"));
    ImGui::SameLine();
    const bool disableAll = ImGui::Button(I18N::T(search.IsActive() ? "esp_items_disable_found" : "esp_items_disable"));

    if (!ImGui::BeginTable("Items", 4, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg))
        return;
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Color");
    ImGui::TableSetupColumn("Distance", ImGuiTableColumnFlags_WidthFixed, MenuStyle::Scaled(110.0f));
    ImGui::TableSetupColumn("AlwaysNamed");
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(2);
    ImGui::TextUnformatted(I18N::T("esp_render_distance"));
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(I18N::T("esp_always_named"));
    HelpMarker("esp_always_named_help");

    bool found = false;
    for (const auto& [name, code] : ESP::espItemsReverse)
    {
        if (!search.PassFilter(name.c_str()))
            continue;
        found = true;
        ESP::WorldESPItem& item = *ESP::espItemsMap[code];
        if (enableAll || disableAll)
            item.enabled = enableAll;

        ImGui::PushID(code.c_str());
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::Checkbox(name.c_str(), &item.enabled);
        ImGui::TableNextColumn();
        ColorButton("##Color", item.renderColor);
        item.outlineColor.w = item.renderColor.w;
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::SliderInt("##Distance", &item.renderDistance, 0, 500, "%d m");
        ImGui::TableNextColumn();
        ImGui::BeginDisabled(!ESP::itemDots);
        ImGui::Checkbox("##AlwaysNamed", &item.alwaysNamed);
        ImGui::EndDisabled();
        ImGui::PopID();
    }
    ImGui::EndTable();
    if (!found)
        ImGui::TextDisabled("%s", I18N::T("esp_items_none"));
}

void RenderTabESP()
{
    for (const auto& [key, toggle] : { std::pair("esp_enemy_esp", &ESP::enemyESP.toggleKey), std::pair("esp_world_esp", &ESP::worldESPToggleKey) })
    {
        ImGui::PushID(key);
        ImGui::Checkbox(I18N::T(key), &toggle->toggledOn);
        ImGui::SameLine();
        ImGui::SetCursorPosX(MenuStyle::Scaled(205.0f));
        ImGui::Hotkey("", *toggle);
        ImGui::PopID();
    }

    ImGui::PushID("Reveal");
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(I18N::T("esp_reveal_key"));
    HelpMarker("esp_reveal_help");
    ImGui::SameLine();
    ImGui::SetCursorPosX(MenuStyle::Scaled(205.0f));
    ImGui::Hotkey("", ESP::revealKey);
    ImGui::PopID();

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(I18N::T("esp_text_size"));
    ImGui::SameLine();
    ImGui::SetCursorPosX(MenuStyle::Scaled(205.0f));
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::SliderInt("##TextSize", &ESP::textSize, ESP::MIN_TEXT_SIZE, ESP::MAX_TEXT_SIZE, "%d px", ImGuiSliderFlags_AlwaysClamp);

    if (ImGui::CollapsingHeader(I18N::T("esp_enemy")))
    {
        ImGui::PushID("Enemies");
        RenderEnemySettings();
        ImGui::PopID();
    }

    if (ImGui::CollapsingHeader(I18N::T("esp_world")))
    {
        ImGui::PushID("Items");
        RenderItemSettings();
        ImGui::PopID();
    }
}

// What is drawn for a shot of the magic bullet
static void RenderShotEffect(const char* key, bool& enabled, ImVec4& color, float& duration, float& thickness)
{
    ImGui::PushID(key);
    ImGui::Checkbox(I18N::T(key), &enabled);
    if (enabled)
    {
        ImGui::SameLine();
        ColorButton("##Color", color);
        ImGui::Indent();
        ValueRow("aimbot_hit_ghost_duration");
        ImGui::SliderFloat("##Duration", &duration, 0.1f, 3.0f, "%.2fs");
        ValueRow("aimbot_hit_ghost_thickness");
        ImGui::SliderFloat("##Thickness", &thickness, 0.5f, 5.0f);
        ImGui::Unindent();
    }
    ImGui::PopID();
}

void RenderTabAimbot()
{
    Aimbot::Settings& settings = Aimbot::settings;
    ToggleRow("aimbot_enemy_aimbot", settings.toggleKey);

    ImGui::PushID("Hold");
    ImGui::Checkbox(I18N::T("aimbot_on_hold"), &settings.holdOnly);
    HelpMarker("aimbot_on_hold_help");
    HotkeyAtValueX(settings.holdKey);
    if (settings.holdOnly && !settings.holdKey.isSet() && !settings.holdKey.isWaiting())
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "%s", I18N::T("aimbot_hold_needs_key"));
    ImGui::PopID();

    Aimbot::AimMode mode = settings.GetMode();
    ValueRow("aimbot_mode", ROW_HELP);
    EnumCombo("##Mode", mode, { { "aimbot_mode_camera", Aimbot::AimMode::MoveCamera },
        { "aimbot_silent_aim", Aimbot::AimMode::Silent }, { "aimbot_magic_bullet", Aimbot::AimMode::MagicBullet } });
    if (mode != settings.GetMode())
        settings.SetMode(mode);

    ImGui::Indent();
    if (mode == Aimbot::AimMode::MoveCamera)
    {
        ValueRow("aimbot_smoothing", ROW_HELP);
        char format[32] = "%.2f";
        if (settings.smoothing > 0.0f)
            snprintf(format, sizeof(format), "%%.2f (%.0f\xC2\xB0/s)", settings.GetTurnSpeed());
        ImGui::SliderFloat("##Smoothing", &settings.smoothing, 0.0f, Aimbot::MAX_SMOOTHING, format);
    }
    else if (mode == Aimbot::AimMode::MagicBullet)
    {
        ValueRow("aimbot_magic_bullet_direction");
        EnumCombo("##Direction", settings.magicBulletDirection, { { "aimbot_magic_bullet_dir_above", Aimbot::FromAbove },
            { "aimbot_magic_bullet_dir_front", Aimbot::FromFront }, { "aimbot_magic_bullet_dir_behind", Aimbot::FromBehind },
            { "aimbot_magic_bullet_dir_player", Aimbot::FromPlayer } });
        ValueRow("aimbot_magic_bullet_offset");
        ImGui::SliderFloat("##Offset", &settings.magicBulletOffset, 0.1f, 3.0f, "%.1fm");
        RenderShotEffect("aimbot_hit_ghost", settings.hitGhostEnabled, settings.hitGhostColor, settings.hitGhostDuration, settings.hitGhostThickness);
        RenderShotEffect("aimbot_bullet_ray", settings.bulletRayEnabled, settings.bulletRayColor, settings.bulletRayDuration, settings.bulletRayThickness);
    }
    ImGui::Unindent();

    ImGui::Separator();
    ImGui::Checkbox(I18N::T("aimbot_visible_only"), &settings.visibleOnly);
    HelpMarker("aimbot_visible_only_help");
    ImGui::Checkbox(I18N::T("aimbot_aim_at_armor"), &settings.aimAtArmor);
    ValueRow("aimbot_aim_distance");
    ImGui::SliderFloat("##Distance", &settings.maxDistance, 0.0f, 500.0f, "%.0f m");
    ValueRow("aimbot_fov", ROW_HELP);
    ImGui::SliderFloat("##FOV", &settings.aimFov, 0.0f, 360.0f, "%.1f");
    ValueRow("aimbot_aim_priority", ROW_HELP);
    EnumCombo("##Priority", settings.priority, { { "aimbot_priority_health", Aimbot::Health },
        { "aimbot_priority_distance", Aimbot::Distance }, { "aimbot_priority_fov", Aimbot::FOV } });

    ImGui::Separator();
    ImGui::Checkbox(I18N::T("aimbot_render_fov"), &settings.renderFOV);
    ImGui::SameLine();
    ColorButton("##FOVColor", settings.aimFovColor);

    ImGui::Checkbox(I18N::T("aimbot_target_highlight"), &settings.targetHighlight);
    HelpMarker("aimbot_target_highlight_help");
    if (settings.targetHighlight)
    {
        ImGui::SameLine();
        ColorButton("##TargetHighlightColor", settings.targetHighlightColor);
        ImGui::SameLine();
        ImGui::Checkbox(I18N::T("aimbot_target_marker"), &settings.targetHighlightMarker);
    }

    // An X where the shot is expected to hit
    ImGui::Checkbox(I18N::T("aimbot_hit_point_marker"), &settings.hitPointMarker);
    if (settings.hitPointMarker)
    {
        ImGui::Indent();
        for (const auto& [key, color] : { std::pair("aimbot_hit_point_weakspot", &settings.hitPointWeakspotColor),
            std::pair("aimbot_hit_point_normal", &settings.hitPointNormalColor), std::pair("aimbot_hit_point_armor", &settings.hitPointArmorColor) })
        {
            ImGui::PushID(key);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(I18N::T(key));
            ImGui::SameLine();
            ColorButton("##Color", *color);
            ImGui::SameLine();
            ImGui::PopID();
        }
        ImGui::NewLine();
        ValueRow("aimbot_hit_point_size");
        ImGui::SliderFloat("##HitPointSize", &settings.hitPointSize, 2.0f, 20.0f, "%.1fpx");
        ValueRow("aimbot_hit_point_thickness");
        ImGui::SliderFloat("##HitPointThickness", &settings.hitPointThickness, 1.0f, 5.0f, "%.1f");
        ImGui::Unindent();
    }
}

void RenderTabMisc()
{
    ImGui::Hotkey(I18N::T("misc_toggle_menu_key"), G::menuKey);
    
    if (ImGui::Button(I18N::T("misc_unload_menu")))
        G::running = false;
    ImGui::SameLine();
    ImGui::Text(I18N::T("misc_key"));
    ImGui::SameLine();
    ImGui::PushID("UnloadMenuKey");
    ImGui::Hotkey("", G::unloadKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("misc_watermark"), &G::watermark);
    
    // Dynamically generate corner options
    const char* cornerItems[4];
    for (int i = 0; i < 4; i++) {
        cornerItems[i] = GetCorner(i);
    }
    // Store concatenated string in local variable to avoid use-after-free with temporaries
    std::string locationLabel = std::string(I18N::T("misc_location")) + "##Watermark";
    ImGui::Combo(locationLabel.c_str(), &G::watermarkCorner, cornerItems, 4);

    ImGui::Separator();
    ImGui::Checkbox(I18N::T("misc_fast_menus"), &Loading::fastMenus);
    HelpMarker("misc_fast_menus_help");
    ImGui::Checkbox(I18N::T("misc_fast_drop"), &Loading::fastDrop);
    HelpMarker("misc_fast_drop_help");

    ImGui::Separator();
#if ENABLE_CHINESE
    int currentLang = static_cast<int>(I18N::GetCurrentLanguage());
    if (G::chineseFontAvailable) {
        if (ImGui::Combo(I18N::T("misc_language"), &currentLang, I18N::LanguageNames, I18N::LanguageCount))
            I18N::SetLanguage(static_cast<I18N::Language>(currentLang));
    } else {
        const char* englishOnly[] = {"English"};
        ImGui::Combo(I18N::T("misc_language"), &currentLang, englishOnly, 1);
    }
    ImGui::Separator();
#endif

    if (ImGui::CollapsingHeader(I18N::T("menu_style")))
    {
        ImGui::PushID("MenuStyle");
        MenuStyle::RenderSettings();
        ImGui::PopID();
        ImGui::Separator();
    }

    static int selectedIndex = 0;
    if (ImGui::BeginCombo("##SpawnEnemyCombo", Enemy::enemyNames[selectedIndex].c_str()))
    {
        for (int i = 0; i < Enemy::enemyNames.size(); ++i)
        {
            const bool isSelected = (selectedIndex == i);
            if (ImGui::Selectable(Enemy::enemyNames[i].c_str(), isSelected))
            {
                selectedIndex = i;
            }
            if (isSelected)
            {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button(I18N::T("misc_spawn_enemy")))
        Enemy::SpawnEnemy(Enemy::enemyIDs[Enemy::enemyNames[selectedIndex]], app::AgentMode__Enum::Hibernate); // TODO: Fix map issue
}

enum class ConfigDialog
{
    None,
    New,
    Duplicate,
    Rename,
    Delete,
    Switch, // the active save has unsaved changes
};

static ConfigDialog configDialog = ConfigDialog::None;
static std::string configDialogSave; // the save it's about
static std::string selectedSave;

static std::string FormatText(const char* key, const std::string& arg)
{
    return Config::Format({ key, { arg } });
}

// The menu's popups and the messages over the game share one look, with text as large as the menu's. All their sizes are
// multiples of a unit.
constexpr ImU32 TEXT_WARNING = IM_COL32(255, 176, 46, 255);
constexpr ImU32 TEXT_ERROR = IM_COL32(255, 128, 112, 255);

// How much of the font size an upper case letter fills. It differs a lot between the fonts we can have.
static float GetCapHeight(ImFont* font)
{
    const ImFontGlyph* glyph = font->GetFontBaked(100.0f)->FindGlyph('H');
    const float height = (glyph->Y1 - glyph->Y0) / 100.0f;
    return height > 0.3f && height < 1.0f ? height : 0.6f;
}

static constexpr float UNIT_CAP_HEIGHT = 0.72f;

static float PopupUnit()
{
    static const float unit = G::defaultFont->LegacySize * GetCapHeight(G::defaultFont) / UNIT_CAP_HEIGHT;
    return MenuStyle::Scaled(std::round(unit));
}

static float PopupFontSize(float unit)
{
    static const float capHeight = GetCapHeight(G::popupFont);
    return std::round(unit * UNIT_CAP_HEIGHT / capHeight);
}

static float TextWidth(const std::string& text)
{
    return ImGui::CalcTextSize(text.c_str()).x;
}

// ImGui also wraps after punctuation, which would split file names. This only does that to words that are longer than
// a line, like Chinese sentences.
static std::vector<std::string> WrapText(const std::string& text, float width)
{
    std::vector<std::string> lines;
    std::string line;
    size_t start = 0;
    while (start < text.size())
    {
        const size_t end = (std::min)(text.find(' ', start + 1), text.size()); // the word includes the space before it
        std::string word = text.substr(start, end - start);
        start = end;
        if (TextWidth(line + word) <= width)
        {
            line += word;
            continue;
        }
        if (!line.empty() && TextWidth(word) <= width)
        {
            lines.push_back(line);
            line = word.substr((std::min)(word.find_first_not_of(' '), word.size()));
            continue;
        }
        line += word;
        while (TextWidth(line) > width)
        {
            const char* begin = line.c_str();
            const size_t fits = ImGui::GetFont()->CalcWordWrapPosition(ImGui::GetFontSize(), begin, begin + line.size(), width) - begin;
            if (fits == 0 || fits >= line.size())
                break;
            lines.push_back(line.substr(0, fits));
            line.erase(0, fits);
        }
    }
    lines.push_back(line);
    return lines;
}

static void Gap(float height)
{
    ImGui::Dummy(ImVec2(0.0f, std::round(height)));
}

static void PopupText(const std::string& text, ImU32 color = ImGui::ColorConvertFloat4ToU32(MenuStyle::settings.colors.text))
{
    const float fontSize = ImGui::GetFontSize();
    const float lineGap = (std::max)(0.0f, std::round(PopupUnit() * 1.45f - fontSize));
    ImGui::PushStyleColor(ImGuiCol_Text, MenuStyle::TextColor(color));
    bool first = true;
    for (const std::string& line : WrapText(text, ImGui::GetContentRegionAvail().x))
    {
        if (!first)
            Gap(lineGap);
        first = false;
        ImGui::TextUnformatted(line.c_str());
    }
    ImGui::PopStyleColor();
}

enum class ButtonStyle
{
    Primary,
    Secondary,
    Destructive,
};

struct PopupButton
{
    const char* label;
    ButtonStyle style;
    bool enabled = true;
};

// A row at the bottom right, with the main action last. Returns the index of the clicked one, or -1.
static int PopupButtons(std::initializer_list<PopupButton> buttons)
{
    const float unit = PopupUnit();
    const float gap = std::round(unit * 0.5f);
    const float available = ImGui::GetContentRegionAvail().x;
    float total = gap * (buttons.size() - 1);
    for (const PopupButton& button : buttons)
        total += std::round((std::max)(unit * 5.5f, TextWidth(button.label) + unit * 1.8f));
    // Long labels can get narrower paddings
    const float shrink = (std::max)(0.0f, std::ceil((total - available) / buttons.size()));

    Gap(unit * 1.25f);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (std::max)(0.0f, available - total));

    int clicked = -1;
    int index = 0;
    for (const PopupButton& button : buttons)
    {
        if (index > 0)
            ImGui::SameLine(0.0f, gap);
        switch (button.style)
        {
        case ButtonStyle::Primary:
            MenuStyle::PushPrimaryButton();
            break;
        case ButtonStyle::Secondary:
            MenuStyle::PushSecondaryButton();
            break;
        case ButtonStyle::Destructive:
            MenuStyle::PushDestructiveButton();
            break;
        }
        ImGui::BeginDisabled(!button.enabled);
        const float width = std::round((std::max)(unit * 5.5f, TextWidth(button.label) + unit * 1.8f)) - shrink;
        if (ImGui::Button(button.label, ImVec2(width, std::round(unit * 2.1f))))
            clicked = index;
        ImGui::EndDisabled();
        ImGui::PopStyleColor(3);
        index++;
    }
    return clicked;
}

static double popupOpenTime = 0.0;

static bool IsConfirmKeyPressed()
{
    return !ImGui::IsWindowAppearing() && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false));
}

static bool IsCancelKeyPressed()
{
    return !ImGui::IsWindowAppearing() && ImGui::IsKeyPressed(ImGuiKey_Escape, false);
}

static void PopPopupStyle()
{
    ImGui::PopStyleVar(5);
    ImGui::PopStyleColor(2);
    ImGui::PopFont();
}

static bool BeginMenuPopup(const char* title, const char* id)
{
    const std::string name = std::string(title) + id;
    if (!ImGui::IsPopupOpen(name.c_str()))
    {
        ImGui::OpenPopup(name.c_str());
        popupOpenTime = ImGui::GetTime();
    }

    const float unit = PopupUnit();
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    ImGui::PushFont(G::popupFont, PopupFontSize(unit));
    const float frameHeightPadding = (std::max)(0.0f, std::round((unit * 2.1f - ImGui::GetFontSize()) / 2));
    ImVec4 background = MenuStyle::settings.colors.background;
    background.w = 0.98f;
    ImGui::PushStyleColor(ImGuiCol_PopupBg, background);
    ImGui::PushStyleColor(ImGuiCol_TitleBg, ImGui::GetColorU32(ImGuiCol_TitleBgActive));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::clamp((float)(ImGui::GetTime() - popupOpenTime) / 0.12f, 0.05f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(std::round(unit * 1.25f), std::round(unit * 1.25f)));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(std::round(unit * 1.25f), frameHeightPadding)); // of the title
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(std::round(unit * 0.5f), 0.0f));

    // The top edge stays where it is when a line of text appears
    const float width = std::round((std::min)(unit * 32.0f, screen.x * 0.9f));
    ImGui::SetNextWindowSize(ImVec2(width, 0.0f));
    ImGui::SetNextWindowPos(ImVec2(std::round((screen.x - width) / 2), std::round(screen.y * 0.34f)));
    if (!ImGui::BeginPopupModal(name.c_str(), NULL, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings))
    {
        PopPopupStyle();
        return false;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(std::round(unit * 0.6f), frameHeightPadding));
    return true;
}

static void EndMenuPopup(bool close)
{
    ImGui::PopStyleVar();
    if (close)
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    PopPopupStyle();
}

static bool IsActiveSave(const std::string& name)
{
    return name == Config::Active();
}

// Returns true if the name was confirmed and used, or the dialog was canceled
static bool RenderNameDialog()
{
    static char nameInput[256];
    static bool useDefaults;
    const float unit = PopupUnit();

    if (ImGui::IsWindowAppearing())
    {
        const std::string suggestion = configDialog == ConfigDialog::New ? "" :
            configDialog == ConfigDialog::Rename ? configDialogSave : Config::SuggestName(configDialogSave);
        snprintf(nameInput, sizeof(nameInput), "%s", suggestion.c_str());
        useDefaults = false;
    }

    const char* problem = Config::CheckName(nameInput, configDialog == ConfigDialog::Rename ? configDialogSave : "");
    const std::string problemText = problem && *nameInput ? I18N::T(problem) : "";
    const float available = ImGui::GetContentRegionAvail().x;
    const bool problemFits = TextWidth(I18N::T("config_name")) + unit + TextWidth(problemText) <= available;

    // The problem is next to the label if possible, so that nothing moves when it appears
    const float left = ImGui::GetCursorPosX();
    PopupText(I18N::T("config_name"), MenuStyle::SecondaryText());
    if (!problemText.empty() && problemFits)
    {
        ImGui::SameLine();
        ImGui::SetCursorPosX(left + available - std::ceil(TextWidth(problemText)));
        ImGui::PushStyleColor(ImGuiCol_Text, MenuStyle::TextColor(TEXT_ERROR));
        ImGui::TextUnformatted(problemText.c_str());
        ImGui::PopStyleColor();
    }
    Gap(unit * 0.35f);
    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputText("##Name", nameInput, sizeof(nameInput), ImGuiInputTextFlags_AutoSelectAll);
    if (!problemText.empty() && !problemFits)
    {
        Gap(unit * 0.35f);
        PopupText(problemText, TEXT_ERROR);
    }

    if (configDialog == ConfigDialog::New)
    {
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, (std::max)(0.0f, std::round((unit * 1.35f - ImGui::GetFontSize()) / 2))));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemInnerSpacing, ImVec2(std::round(unit * 0.6f), 0.0f));
        const float indent = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x;
        Gap(unit);
        if (ImGui::RadioButton(I18N::T("config_new_from_current"), !useDefaults))
            useDefaults = false;
        Gap(unit * 0.45f);
        if (ImGui::RadioButton(I18N::T("config_new_from_defaults"), useDefaults))
            useDefaults = true;
        ImGui::PopStyleVar(2);
        if (useDefaults && Config::HasUnsavedChanges())
        {
            Gap(unit * 0.2f);
            ImGui::Indent(indent);
            PopupText(FormatText("config_new_loses_changes", Config::Active()), TEXT_WARNING);
            ImGui::Unindent(indent);
        }
    }

    // The field may have changed since the check above
    const std::string name = nameInput;
    const bool valid = !Config::CheckName(name, configDialog == ConfigDialog::Rename ? configDialogSave : "");
    const char* confirmKey = configDialog == ConfigDialog::New ? "config_create" : configDialog == ConfigDialog::Rename ? "config_rename" : "config_duplicate";
    const int clicked = PopupButtons({ { I18N::T("config_cancel"), ButtonStyle::Secondary }, { I18N::T(confirmKey), ButtonStyle::Primary, valid } });
    if (clicked == 1 || (valid && IsConfirmKeyPressed()))
    {
        const bool done = configDialog == ConfigDialog::New ? Config::Create(name, useDefaults) :
            configDialog == ConfigDialog::Rename ? Config::Rename(configDialogSave, name) : Config::Duplicate(configDialogSave, name);
        if (done)
            selectedSave = name;
        return true;
    }
    return clicked == 0;
}

static const char* GetConfigDialogTitle()
{
    switch (configDialog)
    {
    case ConfigDialog::New: return I18N::T("config_title_new");
    case ConfigDialog::Duplicate: return I18N::T("config_title_duplicate");
    case ConfigDialog::Rename: return I18N::T("config_title_rename");
    case ConfigDialog::Delete: return I18N::T("config_title_delete");
    default: return I18N::T("config_title_unsaved");
    }
}

static void RenderConfigDialog()
{
    if (configDialog == ConfigDialog::None || !BeginMenuPopup(GetConfigDialogTitle(), "###ConfigDialog"))
        return;

    bool close = false;
    const PopupButton cancel{ I18N::T("config_cancel"), ButtonStyle::Secondary };
    if (configDialog == ConfigDialog::Delete)
    {
        PopupText(FormatText("config_confirm_delete", configDialogSave));
        if (IsActiveSave(configDialogSave))
        {
            Gap(PopupUnit() * 0.4f);
            PopupText(I18N::T("config_confirm_delete_active"), MenuStyle::SecondaryText());
        }
        const int clicked = PopupButtons({ cancel, { I18N::T("config_delete"), ButtonStyle::Destructive } });
        if (clicked == 1 && Config::Delete(configDialogSave))
            selectedSave = Config::Active();
        close = clicked >= 0;
    }
    else if (configDialog == ConfigDialog::Switch && IsActiveSave(configDialogSave))
    {
        PopupText(FormatText("config_confirm_reload", configDialogSave));
        const int clicked = PopupButtons({ cancel, { I18N::T("config_discard"), ButtonStyle::Destructive } });
        if (clicked == 1)
            Config::Switch(configDialogSave);
        close = clicked >= 0;
    }
    else if (configDialog == ConfigDialog::Switch)
    {
        PopupText(Config::Format({ "config_confirm_switch", { Config::Active(), configDialogSave } }));
        const int clicked = PopupButtons({ cancel, { I18N::T("config_switch_without_saving"), ButtonStyle::Secondary }, { I18N::T("config_save_and_switch"), ButtonStyle::Primary } });
        const bool save = clicked == 2 || IsConfirmKeyPressed();
        if (clicked == 1 || (save && Config::Save()))
            Config::Switch(configDialogSave);
        close = save || clicked >= 0;
    }
    else
        close = RenderNameDialog();

    close |= IsCancelKeyPressed();
    if (close)
        configDialog = ConfigDialog::None;
    EndMenuPopup(close);
}

bool IsMenuPopupOpen()
{
    return G::showMenu && (configDialog != ConfigDialog::None || !Config::notices.empty());
}

void CloseMenuPopups()
{
    // Notices are shown again the next time the menu is open
    configDialog = ConfigDialog::None;
    if (!ImGui::GetCurrentContext()->OpenPopupStack.empty())
        ImGui::ClosePopupToLevel(0, false);
}

static void OpenConfigDialog(ConfigDialog dialog, const std::string& save)
{
    configDialog = dialog;
    configDialogSave = save;
}

static void SwitchSave(const std::string& name)
{
    if (Config::HasUnsavedChanges())
        OpenConfigDialog(ConfigDialog::Switch, name);
    else
        Config::Switch(name);
}

static void RenderTabConfig()
{
    // Reading the folder and comparing all settings every frame would be a waste
    static std::vector<std::string> saves;
    static bool unsaved = false;
    static double nextRefresh = 0.0;
    if (ImGui::GetTime() >= nextRefresh)
    {
        saves = Config::List();
        unsaved = Config::HasUnsavedChanges();
        nextRefresh = ImGui::GetTime() + 0.25;
    }

    // Follow the active save when something else changes it, like the hotkey
    static std::optional<std::string> lastActive;
    if (lastActive != Config::Active())
    {
        lastActive = Config::Active();
        selectedSave = Config::Active();
        nextRefresh = 0.0;
    }

    ImGui::Text("%s: %s", I18N::T("config_current_save"), Config::Format({ "{0}", { Config::Active() } }).c_str());
    if (unsaved)
    {
        ImGui::SameLine();
        ImGui::TextUnformatted(I18N::T("config_unsaved"));
    }
    if (ImGui::Button(I18N::T("config_save")))
    {
        Config::Save();
        nextRefresh = 0.0;
    }
    ImGui::SameLine();
    if (ImGui::Button(I18N::T("config_new")))
        OpenConfigDialog(ConfigDialog::New, "");

    ImGui::Separator();
    ImGui::TextUnformatted(I18N::T("config_saves"));
    bool selectedExists = selectedSave.empty();
    if (ImGui::BeginListBox("##Saves", ImVec2(-FLT_MIN, 8 * ImGui::GetTextLineHeightWithSpacing())))
    {
        auto renderSave = [](const std::string& name)
        {
            ImGui::PushID(name.c_str());
            // The ID keeps names with ## in them intact
            if (ImGui::Selectable("##Save", selectedSave == name, ImGuiSelectableFlags_AllowDoubleClick))
            {
                selectedSave = name;
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                    SwitchSave(name);
            }
            ImGui::SameLine();
            ImGui::TextUnformatted(((IsActiveSave(name) ? "> " : "  ") + Config::Format({ "{0}", { name } })).c_str());
            ImGui::PopID();
        };
        renderSave("");
        for (const std::string& name : saves)
        {
            selectedExists |= name == selectedSave;
            renderSave(name);
        }
        ImGui::EndListBox();
    }

    const std::string selected = selectedSave;
    ImGui::BeginDisabled(!selectedExists);
    if (ImGui::Button(I18N::T("config_load")))
        SwitchSave(selected);
    ImGui::SameLine();
    if (ImGui::Button(I18N::T("config_duplicate")))
        OpenConfigDialog(ConfigDialog::Duplicate, selected);
    ImGui::SameLine();
    // The Default save is always there
    ImGui::BeginDisabled(selected.empty());
    if (ImGui::Button(I18N::T("config_rename")))
        OpenConfigDialog(ConfigDialog::Rename, selected);
    ImGui::SameLine();
    if (ImGui::Button(I18N::T("config_delete")))
        OpenConfigDialog(ConfigDialog::Delete, selected);
    ImGui::EndDisabled();
    ImGui::EndDisabled();

    ImGui::Separator();
    ImGui::Hotkey(I18N::T("config_cycle_key"), Config::cycleKey);

    if (configDialog != ConfigDialog::None)
    {
        RenderConfigDialog();
        if (configDialog == ConfigDialog::None)
            nextRefresh = 0.0;
    }
}

static void RenderNotices()
{
    // One popup at a time
    if (Config::notices.empty() || configDialog != ConfigDialog::None || !BeginMenuPopup("GTFO Hax", "###Notice"))
        return;

    const Config::Notice notice = Config::notices.front();
    PopupText(Config::Format(notice.message));

    const PopupButton ok{ I18N::T("notice_ok"), ButtonStyle::Primary };
    bool restore = false;
    bool close = false;
    if (notice.backup.empty())
        close = PopupButtons({ ok }) == 0;
    else
    {
        const int clicked = PopupButtons({ { I18N::T("notice_restore"), ButtonStyle::Secondary }, ok });
        restore = clicked == 0;
        close = clicked >= 0;
    }
    // A key that was already on its way down when the popup appeared shouldn't close it unread
    if (ImGui::GetTime() - popupOpenTime > 0.25)
        close |= IsConfirmKeyPressed() || IsCancelKeyPressed();

    if (close)
        Config::notices.pop_front();
    if (restore)
        Config::RestoreBackup(notice);
    EndMenuPopup(close);
}

// Shortens text to the width, without cutting a UTF-8 character in half
static std::string Ellipsize(std::string text, float width)
{
    if (TextWidth(text) <= width)
        return text;
    while (!text.empty() && TextWidth(text + "...") > width)
    {
        while (text.size() > 1 && (text.back() & 0xC0) == 0x80)
            text.pop_back();
        text.pop_back();
    }
    return text + "...";
}

void RenderToast()
{
    const Config::Toast* toast = Config::GetToast();
    if (!toast)
        return;

    const auto now = std::chrono::steady_clock::now();
    const float age = std::chrono::duration<float>(now - toast->start).count();
    const float left = (std::max)(0.0f, std::chrono::duration<float>(toast->end - now).count());
    const float alpha = (std::min)({ toast->replaced ? 1.0f : age / 0.1f, left / 0.2f, 1.0f });
    auto fade = [alpha](int r, int g, int b, int a) { return IM_COL32(r, g, b, (int)(a * alpha)); };
    const ImU32 white = fade(255, 255, 255, 255);
    const ImU32 gray = fade(200, 200, 200, 255);

    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const float unit = std::round(PopupUnit() * 1.15f);
    ImGui::PushFont(G::popupFont, PopupFontSize(unit));
    const float fontSize = ImGui::GetFontSize();
    const ImVec2 padding(std::round(unit * 1.1f), std::round(unit * 0.6f - (fontSize - unit * 1.2f) / 2));
    const float lineHeight = (std::max)(fontSize, std::round(unit * 1.45f));
    const float maxTextWidth = (std::min)(unit * 34.0f, screen.x * 0.9f) - 2 * padding.x;

    // Only the name gets shortened, so find out how much space the rest of its line leaves
    constexpr char NAME = '\x01';
    struct Line
    {
        std::string before, name, after;
        float width;
    };
    std::vector<Line> lines;
    Config::Message message = toast->message;
    std::string name;
    if (!message.args.empty())
    {
        name = Config::Format({ "{0}", { message.args[0] } });
        message.args[0] = NAME;
    }
    std::istringstream text(Config::Format(message));
    float textWidth = 0.0f;
    for (std::string line; std::getline(text, line);)
    {
        Line parts{ line };
        if (const size_t pos = line.find(NAME); pos != std::string::npos)
        {
            parts.before = line.substr(0, pos);
            parts.after = line.substr(pos + 1);
            parts.name = Ellipsize(name, maxTextWidth - TextWidth(parts.before) - TextWidth(parts.after));
        }
        parts.width = TextWidth(parts.before) + TextWidth(parts.name) + TextWidth(parts.after);
        textWidth = (std::max)(textWidth, parts.width);
        lines.push_back(std::move(parts));
    }

    const float accent = (std::max)(2.0f, std::round(screen.y / 540.0f));
    const float boxWidth = std::ceil(textWidth) + 2 * padding.x;
    const float textHeight = fontSize + lineHeight * (lines.size() - 1);
    const ImVec2 boxMin(std::round((screen.x - boxWidth) / 2), std::round(screen.y * 0.12f));
    const ImVec2 boxMax(boxMin.x + boxWidth, boxMin.y + textHeight + 2 * padding.y + accent);

    // In front of everything, so that ESP labels and the menu can't cover it
    ImDrawList* drawList = ImGui::GetForegroundDrawList();
    drawList->AddRectFilled(boxMin, boxMax, fade(15, 15, 15, 235));
    drawList->AddRect(ImVec2(boxMin.x - 1, boxMin.y - 1), ImVec2(boxMax.x + 1, boxMax.y + 1), fade(0, 0, 0, 140));

    // The bar at the top runs out together with the time. With an orange one, that's the time to press the key again.
    const float remaining = left / std::chrono::duration<float>(toast->end - toast->start).count();
    const ImU32 accentColor = toast->confirm ? fade(255, 176, 46, 255) : fade(66, 150, 250, 255);
    drawList->AddRectFilled(boxMin, ImVec2(boxMax.x, boxMin.y + accent), fade(255, 255, 255, 30));
    drawList->AddRectFilled(boxMin, ImVec2(boxMin.x + boxWidth * remaining, boxMin.y + accent), accentColor);

    for (size_t i = 0; i < lines.size(); i++)
    {
        const Line& line = lines[i];
        // Save: Name | Name has unsaved changes. / Press F7 again...
        const ImU32 color = i > 0 || (!line.name.empty() && !toast->confirm) ? gray : white;
        ImVec2 pos(std::round((screen.x - line.width) / 2), boxMin.y + accent + padding.y + lineHeight * i);
        drawList->AddText(pos, color, line.before.c_str());
        pos.x += TextWidth(line.before);
        drawList->AddText(pos, white, line.name.c_str());
        pos.x += TextWidth(line.name);
        drawList->AddText(pos, color, line.after.c_str());
    }
    ImGui::PopFont();
}

void DrawMenu()
{
    static int page = 0;
    static const int TAB_COUNT = 5;
    static const char* const WINDOW_NAME = "GTFO Hax";

    MenuStyle::Push();
    // As much fits into the window after choosing another size
    static int lastSize = MenuStyle::settings.size;
    if (const ImGuiWindow* window = ImGui::FindWindowByName(WINDOW_NAME); window && lastSize != MenuStyle::settings.size)
    {
        const float factor = (float)MenuStyle::settings.size / lastSize;
        const ImVec2 screen = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowSize(ImVec2((std::min)(std::round(window->SizeFull.x * factor), screen.x), (std::min)(std::round(window->SizeFull.y * factor), screen.y)));
    }
    lastSize = MenuStyle::settings.size;
    ImGui::Begin(WINDOW_NAME);
    const float tabWidth = (ImGui::GetContentRegionAvail().x - (TAB_COUNT - 1) * ImGui::GetStyle().ItemSpacing.x) / TAB_COUNT;
    for (int i = 0; i < TAB_COUNT; i++)
    {
        const char* tabName = GetTab(i);
        if (i == page)
        {
            MenuStyle::PushTabButton();
            ImGui::Button(tabName, ImVec2(tabWidth, 0));
            ImGui::PopStyleColor(3);
        }
        else if (ImGui::Button(tabName, ImVec2(tabWidth, 0)))
            page = i;

        if (i < TAB_COUNT - 1)
            ImGui::SameLine();
    }

    ImGui::Separator();

    switch (page)
    {
    case 0:
        RenderTabPlayer();
        break;
    case 1:
        RenderTabESP();
        break;
    case 2:
        RenderTabAimbot();
        break;
    case 3:
        RenderTabMisc();
        break;
    case 4:
        RenderTabConfig();
        break;
    }

    RenderNotices();

    ImGui::End();
    MenuStyle::Pop();
}
