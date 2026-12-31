#include "menu.h"
#include "globals.h"
#include "hacks/esp.h"
#include "hacks/player.h"
#include "hacks/enemy.h"
#include "hacks/aimbot.h"
#include "config/config.h"
#include "ui.h"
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
    ImGui::SetNextWindowBgAlpha(0.35f);
    ImGui::Begin("Watermark", 0, window_flags);
    ImGui::PushFont(G::espFont);
    static const std::string version = LIBRARY_VERSION;
    static const std::string watermarkText = "UnKnoWnCheaTs.me | mankool | V" + version;
    ImGui::Text(watermarkText.c_str());
    ImGui::PopFont();
    ImGui::End();
}

void RenderTabPlayer()
{
    ImGui::Checkbox(I18N::T("player_godmode"), &Player::godmodeToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("GodmodeHotkey");
    ImGui::Hotkey("", Player::godmodeToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_infinite_ammo"), &Player::infiAmmoToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("InfiAmmoHotkey");
    ImGui::Hotkey("", Player::infiAmmoToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_gluegun_no_cooldown"), &Player::glueInstantToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("GlueInstantHotKey");
    ImGui::Hotkey("", Player::glueInstantToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_instant_hack"), &Player::instaHackToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("InstaHackHotKey");
    ImGui::Hotkey("", Player::instaHackToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_instant_scan"), &Player::instantScanToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("InstantScanHotKey");
    ImGui::Hotkey("", Player::instantScanToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_solo_scan"), &Player::soloScanToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("SoloScanHotKey");
    ImGui::Hotkey("", Player::soloScanToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_auto_scan"), &Player::autoScanToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("AutoScanHotKey");
    ImGui::Hotkey("", Player::autoScanToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_full_auto"), &Player::fullAutoToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("FullAutoHotKey");
    ImGui::Hotkey("", Player::fullAutoToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_no_recoil"), &Player::noRecoilToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("NoRecoilHotkey");
    ImGui::Hotkey("", Player::noRecoilToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_no_spread"), &Player::noSpreadToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("NoSpreadHotkey");
    ImGui::Hotkey("", Player::noSpreadToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_no_shake"), &Player::noShakeToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("NoShakeHotkey");
    ImGui::Hotkey("", Player::noShakeToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_no_fog"), &Player::noFogToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("NoFogHotkey");
    ImGui::Hotkey("", Player::noFogToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_speed_modifier"), &Player::speedModToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("SpeedModHotkey");
    ImGui::Hotkey("", Player::speedModToggleKey);
    ImGui::PopID();

    if (Player::speedModToggleKey.toggledOn)
    {
        ImGui::Indent();
        ImGui::SliderFloat(I18N::T("player_speed_multiplier"), &Player::speedMulti, 1.0f, 10.0f, "%.2fx");
        ImGui::Unindent();
    }

    ImGui::Checkbox(I18N::T("player_full_bright"), &Player::fullBrightToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("FullBrightHotkey");
    ImGui::Hotkey("", Player::fullBrightToggleKey);
    ImGui::PopID();

    if (Player::fullBrightToggleKey.toggledOn)
    {
        ImGui::Indent();
        ImGui::SliderFloat(I18N::T("player_full_bright_range"), &Player::fullBrightRange, 0.0f, 1000.0f);
        ImGui::SliderFloat(I18N::T("player_full_bright_intensity"), &Player::fullBrightIntensity, 0.0f, 2.0f);
        ImGui::SliderFloat(I18N::T("player_full_bright_angle"), &Player::fullBrightAngle, 0.0f, 360.0f);
        ImGui::ColorEdit4(I18N::T("player_full_bright_color"), (float*)&Player::fullBrightColor);
        ImGui::Unindent();
    }

    ImGui::SeparatorText(I18N::T("player_damage_multipliers"));
    ImGui::Checkbox(I18N::T("player_damage_enemy"), &Player::outgoingDamageToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::PushID("OutgoingDamageHotkey");
    ImGui::Hotkey("", Player::outgoingDamageToggleKey);
    ImGui::PopID();
    if (Player::outgoingDamageToggleKey.isToggled())
    {
        ImGui::Indent();
        ImGui::SliderFloat("##EnemyDmgMulti", &Player::outgoingDamageMulti, 0.1f, 100.0f);
        ImGui::Unindent();
    }
    ImGui::Checkbox(I18N::T("player_damage_received_self"), &Player::localDamageToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::PushID("LocalDamageHotkey");
    ImGui::Hotkey("", Player::localDamageToggleKey);
    ImGui::PopID();
    if (Player::localDamageToggleKey.isToggled())
    {
        ImGui::Indent();
        ImGui::SliderFloat("##SelfDmgMulti", &Player::localDamageMulti, 0.0f, 100.0f);
        ImGui::Unindent();
    }
    ImGui::Checkbox(I18N::T("player_damage_received_team"), &Player::teamDamageToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::PushID("TeamDamageHotkey");
    ImGui::Hotkey("", Player::teamDamageToggleKey);
    ImGui::PopID();
    if (Player::teamDamageToggleKey.isToggled())
    {
        ImGui::Indent();
        ImGui::SliderFloat("##TeamDmgMulti", &Player::teamDamageMulti, 0.0f, 100.0f);
        ImGui::Unindent();
    }
    ImGui::Checkbox(I18N::T("player_force_weakspot"), &Player::forceWeakspotToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::PushID("ForceWeakspotHotkey");
    ImGui::Hotkey("", Player::forceWeakspotToggleKey);
    ImGui::PopID();
    ImGui::Checkbox(I18N::T("player_turret_damage"), &Player::turretDamageToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::PushID("TurretDamageHotkey");
    ImGui::Hotkey("", Player::turretDamageToggleKey);
    ImGui::PopID();
    if (Player::turretDamageToggleKey.isToggled())
    {
        ImGui::Indent();
        ImGui::SliderFloat("##TurretDmgMulti", &Player::turretDamageMulti, 0.1f, 100.0f);
        ImGui::Checkbox(I18N::T("player_turret_local_only"), &Player::turretLocalOnly);
        ImGui::Unindent();
    }

    ImGui::Separator();
    if (ImGui::Button("Give Health"))
    if (ImGui::Button(I18N::T("player_give_health")))
        Player::GiveLocalHealth();
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("GiveHealthHotkey");
    ImGui::Hotkey("", Player::giveHealthKey);
    ImGui::PopID();

    if (ImGui::Button(I18N::T("player_give_disinfection")))
        Player::GiveLocalDisinfection();
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("GiveDisinHotkey");
    ImGui::Hotkey("", Player::giveDisinKey);
    ImGui::PopID();

    if (ImGui::Button(I18N::T("player_give_ammo")))
        Player::GiveLocalAmmo();
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("GiveAmmoHotkey");
    ImGui::Hotkey("", Player::giveAmmoKey);
    ImGui::PopID();

    ImGui::Separator();
    ImGui::PushID("AutoSelfRevive");
    ImGui::Checkbox(I18N::T("player_auto_self_revive"), &Player::autoSelfReviveToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::Hotkey("", Player::autoSelfReviveToggleKey);
    ImGui::PopID();

    if (ImGui::Button(I18N::T("player_self_revive")))
        Player::SelfRevive();
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("SelfReviveHotkey");
    ImGui::Hotkey("", Player::selfReviveKey);
    ImGui::PopID();

    ImGui::PushID("FullHpRevive");
    ImGui::Checkbox(I18N::T("player_full_hp_revive"), &Player::fullHpReviveToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::Hotkey("", Player::fullHpReviveToggleKey);
    ImGui::PopID();
}

// A slider below its name
static void NamedSlider(const char* key, int* value, int min, int max, const char* format = "%d")
{
    ImGui::Text("%s", I18N::T(key));
    ImGui::SetNextItemWidth(-21);
    ImGui::SliderInt((std::string("##") + key).c_str(), value, min, max, format);
}

static void NamedSlider(const char* key, float* value, float min, float max, const char* format)
{
    ImGui::Text("%s", I18N::T(key));
    ImGui::SetNextItemWidth(-21);
    ImGui::SliderFloat((std::string("##") + key).c_str(), value, min, max, format);
}

static void ColorButton(const char* id, ImVec4& color)
{
    ImGui::ColorEdit4(id, (float*)&color, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
}

// A setting in one line, with its name on the left
static void SettingName(const char* key)
{
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(I18N::T(key));
    ImGui::SameLine((std::max)(205.0f, ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + ImGui::GetStyle().ItemSpacing.x));
    ImGui::SetNextItemWidth(-21);
}

static void SliderRow(const char* key, int* value, int min, int max, const char* format = "%d")
{
    SettingName(key);
    ImGui::SliderInt((std::string("##") + key).c_str(), value, min, max, format, ImGuiSliderFlags_AlwaysClamp);
}

static void SliderRow(const char* key, float* value, float min, float max, const char* format)
{
    SettingName(key);
    ImGui::SliderFloat((std::string("##") + key).c_str(), value, min, max, format, ImGuiSliderFlags_AlwaysClamp);
}

// value is from 0 to 1
static void PercentRow(const char* key, float* value, float min)
{
    float percent = *value * 100.0f;
    SettingName(key);
    if (ImGui::SliderFloat((std::string("##") + key).c_str(), &percent, min, 100.0f, "%.0f%%", ImGuiSliderFlags_AlwaysClamp))
        *value = percent / 100.0f;
}

// Two distances where the second one can't be less than the first
static void DistanceRows(const char* fromKey, int* from, const char* toKey, int* to)
{
    SettingName(fromKey);
    if (ImGui::SliderInt((std::string("##") + fromKey).c_str(), from, 0, 500, "%d m", ImGuiSliderFlags_AlwaysClamp))
        *to = (std::max)(*from, *to);
    SettingName(toKey);
    if (ImGui::SliderInt((std::string("##") + toKey).c_str(), to, 0, 500, "%d m", ImGuiSliderFlags_AlwaysClamp))
        *from = (std::min)(*from, *to);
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

// The switch of a feature is next to its name, so it can be seen without opening its options. If this returns true,
// the options and EndFeature have to follow.
static bool BeginFeature(const char* key, bool& enabled)
{
    ImGui::PushID(key);
    ImGui::Checkbox("##Enabled", &enabled);
    ImGui::SameLine();
    if (!ImGui::TreeNodeEx("Options", ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_SpanAvailWidth, "%s", I18N::T(key)))
    {
        ImGui::PopID();
        return false;
    }
    ImGui::BeginDisabled(!enabled);
    return true;
}

static void EndFeature()
{
    ImGui::EndDisabled();
    ImGui::TreePop();
    ImGui::PopID();
}

static constexpr std::pair<const char*, bool ESP::EnemyParts::*> ENEMY_PARTS[] = {
    { "esp_2d_boxes", &ESP::EnemyParts::box },
    { "esp_healthbar", &ESP::EnemyParts::healthBar },
    { "esp_skeleton", &ESP::EnemyParts::skeleton },
    { "esp_name", &ESP::EnemyParts::name },
    { "esp_type", &ESP::EnemyParts::type },
    { "esp_health", &ESP::EnemyParts::health },
    { "esp_distance", &ESP::EnemyParts::distance },
    { "esp_dot", &ESP::EnemyParts::dot },
};

// Checkboxes for what is shown of the enemies in a section, with a column for each distance
static void RenderEnemyParts(const char* titleKey, ESP::AgentESPSection& section, bool showNames)
{
    const std::pair<const char*, ESP::EnemyParts*> allColumns[] = { { "esp_near", &section.nearParts }, { "esp_mid", &section.midParts }, { "esp_far", &section.farParts } };
    const int columns = section.detailByDistance ? 3 : 1;

    ImGui::BeginGroup();
    ImGui::PushID(titleKey);
    if (showNames)
    {
        // Above the checkboxes, not above their names
        float namesWidth = 0.0f;
        for (const auto& [key, part] : ENEMY_PARTS)
            namesWidth = (std::max)(namesWidth, ImGui::CalcTextSize(I18N::T(key)).x);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + namesWidth + ImGui::GetStyle().CellPadding.x * 2.0f);
    }
    ImGui::TextUnformatted(I18N::T(titleKey));
    if (ImGui::BeginTable("Parts", columns + (showNames ? 1 : 0), ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX))
    {
        if (section.detailByDistance)
        {
            ImGui::TableNextRow();
            if (showNames)
                ImGui::TableNextColumn();
            for (const auto& [key, parts] : allColumns)
            {
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(I18N::T(key));
            }
        }
        for (const auto& [key, part] : ENEMY_PARTS)
        {
            ImGui::PushID(key);
            ImGui::TableNextRow();
            if (showNames)
            {
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(I18N::T(key));
            }
            for (int i = 0; i < columns; i++)
            {
                ImGui::TableNextColumn();
                ImGui::PushID(i);
                ImGui::Checkbox("##Shown", &(allColumns[i].second->*part));
                ImGui::PopID();
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::PopID();
    ImGui::EndGroup();
}

// A table with the settings of visible enemies next to those of the others
static bool BeginSectionTable(const char* id)
{
    if (!ImGui::BeginTable(id, 3, ImGuiTableFlags_SizingStretchSame))
        return false;
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 140.0f);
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
static void SectionRow(const char* key, F renderSetting)
{
    ImGui::PushID(key);
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(I18N::T(key));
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

static void RenderEnemySettings()
{
    using Section = ESP::AgentESPSection;
    Section& visible = ESP::enemyESP.visibleSec;
    Section& nonVisible = ESP::enemyESP.nonVisibleSec;

    if (BeginSectionTable("Basics"))
    {
        SectionRow("esp_show", [](Section& section) { ImGui::Checkbox("##Show", &section.show); });
        SectionRow("esp_texts", [](Section& section) { ImGui::Checkbox("##Texts", &section.showInfo); });
        SectionRow("esp_render_distance", [](Section& section) { ImGui::SliderInt("##Distance", &section.renderDistance, 0, 500, "%d m"); });
        ImGui::EndTable();
    }

    if (ImGui::TreeNode(I18N::T("esp_parts")))
    {
        // It's the same for both, although saves could have different ones
        if (ImGui::Checkbox(I18N::T("esp_detail_by_distance"), &visible.detailByDistance))
            nonVisible.detailByDistance = visible.detailByDistance;
        if (visible.detailByDistance)
        {
            const std::pair before(visible.nearDistance, visible.midDistance);
            DistanceRows("esp_near_distance", &visible.nearDistance, "esp_mid_distance", &visible.midDistance);
            if (before != std::pair(visible.nearDistance, visible.midDistance))
            {
                nonVisible.nearDistance = visible.nearDistance;
                nonVisible.midDistance = visible.midDistance;
            }
        }
        RenderEnemyParts("esp_visible", visible, true);
        ImGui::SameLine(0.0f, 24.0f);
        RenderEnemyParts("esp_non_visible", nonVisible, false);
        ImGui::TreePop();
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
        ImGui::TreePop();
    }

    if (ImGui::TreeNode(I18N::T("esp_important_enemies")))
    {
        static constexpr const char* TYPE_KEYS[] = { "ingame_weakling", "ingame_standard", "ingame_special", "ingame_miniboss", "ingame_boss" };
        ESP::Declutter& settings = ESP::declutter;
        for (size_t i = 0; i < settings.importantEnemies.size(); i++)
            ImGui::Checkbox(I18N::T(TYPE_KEYS[i]), &settings.importantEnemies[i]);
        ImGui::Checkbox(I18N::T("esp_scouts"), &settings.importantScouts);
        ImGui::TreePop();
    }
}

static void RenderItemSettings()
{
    static ImGuiTextFilter search;
    ImGui::SetNextItemWidth(205);
    if (ImGui::InputTextWithHint("##Search", I18N::T("esp_item_search"), search.InputBuf, IM_ARRAYSIZE(search.InputBuf)))
        search.Build();
    // For all items that were found
    ImGui::SameLine();
    const bool showAll = ImGui::Button(I18N::T(search.IsActive() ? "esp_items_show_found" : "esp_items_show"));
    ImGui::SameLine();
    const bool hideAll = ImGui::Button(I18N::T(search.IsActive() ? "esp_items_hide_found" : "esp_items_hide"));

    if (!ImGui::BeginTable("Items", 4, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg))
        return;
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Color");
    ImGui::TableSetupColumn("Distance", ImGuiTableColumnFlags_WidthFixed, 110.0f);
    ImGui::TableSetupColumn("Importance", ImGuiTableColumnFlags_WidthFixed, 110.0f);
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(2);
    ImGui::TextUnformatted(I18N::T("esp_render_distance"));
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(I18N::T("esp_importance"));
    HelpMarker("esp_importance_help");

    bool found = false;
    for (const auto& [name, code] : ESP::espItemsReverse)
    {
        if (!search.PassFilter(name.c_str()))
            continue;
        found = true;
        ESP::WorldESPItem& item = *ESP::espItemsMap[code];
        if (showAll || hideAll)
            item.enabled = showAll;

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
        ImGui::SetNextItemWidth(-FLT_MIN);
        EnumCombo("##Importance", item.importance, { { "esp_importance_low", ESP::Importance::Low }, { "esp_importance_normal", ESP::Importance::Normal },
            { "esp_importance_high", ESP::Importance::High } });
        ImGui::PopID();
    }
    ImGui::EndTable();
    if (!found)
        ImGui::TextDisabled("%s", I18N::T("esp_items_none"));
}

static void RenderGroupSettings(const char* key, ESP::GroupSettings& settings)
{
    if (!BeginFeature(key, settings.enabled))
        return;
    SliderRow("esp_group_radius", &settings.radius, 1.0f, 30.0f, "%.0f m");
    SliderRow("esp_group_min_size", &settings.minSize, 2, 20);
    SliderRow("esp_group_start_distance", &settings.startDistance, 0, 500, "%d m");
    ImGui::Checkbox(I18N::T("esp_group_same_type"), &settings.sameType);
    ImGui::Checkbox(I18N::T("esp_group_expand"), &settings.expandAimedAt);
    EndFeature();
}

static void RenderZoneFilter(const char* key, ESP::ZoneFilter& settings, bool* awakeInAnyZone)
{
    using Area = ESP::ZoneFilter::Area;
    using Outside = ESP::ZoneFilter::Outside;
    if (!BeginFeature(key, settings.enabled))
        return;
    SettingName("esp_zone_outside");
    EnumCombo("##Outside", settings.outside, { { "esp_zone_dim", Outside::Dim }, { "esp_zone_dots", Outside::Dots }, { "esp_zone_hide", Outside::Hide } });
    if (settings.outside == Outside::Dim)
        PercentRow("esp_zone_opacity", &settings.opacity, 20.0f);
    SettingName("esp_zone_area");
    EnumCombo("##Area", settings.area, { { "esp_zone_doors", Area::Doors }, { "esp_zone_current", Area::Zone } });
    if (settings.area == Area::Doors)
        SliderRow("esp_zone_max_doors", &settings.maxDoors, 0, 10);
    if (awakeInAnyZone)
        ImGui::Checkbox(I18N::T("esp_zone_awake"), awakeInAnyZone);
    EndFeature();
}

static void RenderDeclutter(ESP::Declutter& settings)
{
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(I18N::T("esp_short_labels"));
    ImGui::SameLine(205);
    ImGui::Checkbox(I18N::T("esp_enemy"), &settings.shortEnemyLabels);
    ImGui::SameLine();
    ImGui::Checkbox(I18N::T("esp_world"), &settings.shortItemLabels);

    RenderGroupSettings("esp_enemy_groups", settings.enemyGroups);
    RenderGroupSettings("esp_item_groups", settings.itemGroups);
    RenderZoneFilter("esp_enemy_zones", settings.enemyZones, &settings.awakeInAnyZone);
    RenderZoneFilter("esp_item_zones", settings.itemZones, nullptr);

    if (BeginFeature("esp_item_dots", settings.itemDots))
    {
        SliderRow("esp_item_dot_distance", &settings.itemDotDistance, 0, 500, "%d m");
        EndFeature();
    }

    if (BeginFeature("esp_scale_text", settings.scaleText))
    {
        SliderRow("esp_max_text_size", &settings.maxTextSize, 8, 32);
        SliderRow("esp_min_text_size", &settings.minTextSize, 8, 32);
        DistanceRows("esp_fade_start", &settings.scaleTextStart, "esp_fade_end", &settings.scaleTextEnd);
        EndFeature();
    }

    if (BeginFeature("esp_fade", settings.fade))
    {
        PercentRow("esp_min_opacity", &settings.minOpacity, 20.0f);
        DistanceRows("esp_fade_start", &settings.fadeStart, "esp_fade_end", &settings.fadeEnd);
        EndFeature();
    }

    if (BeginFeature("esp_overlap", settings.avoidOverlap))
    {
        if (ImGui::RadioButton(I18N::T("esp_overlap_move"), settings.moveLabels))
            settings.moveLabels = true;
        if (ImGui::RadioButton(I18N::T("esp_overlap_hide"), !settings.moveLabels))
            settings.moveLabels = false;
        if (settings.moveLabels)
        {
            SliderRow("esp_max_label_move", &settings.maxLabelMove, 0.0f, 50.0f, "%.0f%%");
            ImGui::Checkbox(I18N::T("esp_label_lines"), &settings.labelLines);
        }
        EndFeature();
    }

    if (BeginFeature("esp_limit_labels", settings.limitLabels))
    {
        SliderRow("esp_max_labels", &settings.maxLabels, 1, 200);
        EndFeature();
    }

    ImGui::Checkbox(I18N::T("esp_hidden_dots"), &settings.hiddenDots);

    if (BeginFeature("esp_focus", settings.focus))
    {
        for (size_t i = 0; i < IM_ARRAYSIZE(ENEMY_PARTS); i++)
        {
            if (i % 2 == 1)
                ImGui::SameLine(205);
            ImGui::Checkbox(I18N::T(ENEMY_PARTS[i].first), &(settings.focusParts.*ENEMY_PARTS[i].second));
        }
        EndFeature();
    }
    // Also used for groups that are shown separately when aimed at
    SliderRow("esp_focus_radius", &settings.focusRadius, 0.0f, 50.0f, "%.0f%%");
}

static void RenderPresets()
{
    const ESP::Preset active = Config::ActivePreset();
    const bool canReset = active != ESP::Preset::Own;
    const float resetWidth = ImGui::CalcTextSize(I18N::T("preset_reset")).x + ImGui::GetStyle().FramePadding.x * 2.0f + ImGui::GetStyle().ItemSpacing.x;
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(I18N::T("preset"));
    HelpMarker("preset_help");
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::SetNextItemWidth(-21 - (canReset ? resetWidth : 0.0f));
    if (ImGui::BeginCombo("##Preset", I18N::T(Config::GetPresetKey(active))))
    {
        for (size_t i = 0; i < ESP::PRESET_COUNT; i++)
            if (ImGui::Selectable(I18N::T(Config::GetPresetKey((ESP::Preset)i)), active == (ESP::Preset)i))
                Config::SwitchPreset((ESP::Preset)i);
        ImGui::EndCombo();
    }
    if (canReset)
    {
        ImGui::SameLine();
        ImGui::BeginDisabled(!Config::IsPresetChanged());
        if (ImGui::Button(I18N::T("preset_reset")))
            Config::ResetPreset();
        ImGui::EndDisabled();
    }

    if (!ImGui::TreeNode(I18N::T("preset_options")))
        return;
    for (const auto& [key, keyBind] : { std::pair("preset_reveal_key", &Config::revealKey), std::pair("preset_cycle_key", &Config::cyclePresetsKey) })
    {
        ImGui::PushID(key);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(I18N::T(key));
        ImGui::SameLine();
        ImGui::SetCursorPosX(205);
        ImGui::Hotkey("", *keyBind);
        ImGui::PopID();
    }
    ImGui::SeparatorText(I18N::T("preset_in_cycle"));
    for (size_t i = 0; i < ESP::PRESET_COUNT; i++)
        ImGui::Checkbox(I18N::T(Config::GetPresetKey((ESP::Preset)i)), &Config::presetsInCycle[i]);
    ImGui::TreePop();
}

void RenderTabESP()
{
    for (const auto& [key, toggle] : { std::pair("esp_enemy_esp", &ESP::enemyESP.toggleKey), std::pair("esp_world_esp", &ESP::worldESPToggleKey) })
    {
        ImGui::PushID(key);
        ImGui::Checkbox(I18N::T(key), &toggle->toggledOn);
        ImGui::SameLine();
        ImGui::SetCursorPosX(160);
        ImGui::Hotkey("", *toggle);
        ImGui::PopID();
    }

    ImGui::PushID("Presets");
    RenderPresets();
    ImGui::PopID();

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

    if (ImGui::CollapsingHeader(I18N::T("esp_declutter")))
    {
        ImGui::PushID("Declutter");
        RenderDeclutter(ESP::declutter);
        ImGui::PopID();
    }
}

void RenderTabAimbot()
{
    ImGui::Checkbox(I18N::T("aimbot_enemy_aimbot"), &Aimbot::settings.toggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::PushID("EnemyAimbotHotkey");
    ImGui::Hotkey("", Aimbot::settings.toggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("aimbot_on_hold"), &Aimbot::settings.holdOnly);
    ImGui::SameLine();
    ImGui::PushID("EnemyAimbotHoldKey");
    ImGui::Hotkey("", Aimbot::settings.holdKey);
    ImGui::PopID();

    // Store concatenated strings in local variables to avoid use-after-free with temporaries
    std::string silentAimLabel = std::string(I18N::T("aimbot_silent_aim")) + "##EnemyAimbot";
    std::string magicBulletLabel = std::string(I18N::T("aimbot_magic_bullet")) + "##EnemyAimbot";
    std::string visibleOnlyLabel = std::string(I18N::T("aimbot_visible_only")) + "##EnemyAimbot";
    std::string aimAtArmorLabel = std::string(I18N::T("aimbot_aim_at_armor")) + "##EnemyAimbot";
    std::string renderFovLabel = std::string(I18N::T("aimbot_render_fov")) + "##EnemyAimbot";
    
    ImGui::Checkbox(silentAimLabel.c_str(), &Aimbot::settings.silentAim);
    ImGui::Checkbox(magicBulletLabel.c_str(), &Aimbot::settings.magicBullet);
    
    // Magic bullet settings (only show when magic bullet is enabled)
    if (Aimbot::settings.magicBullet)
    {
        ImGui::Indent(20.0f);
        
        // Shooting direction selection
        ImGui::Text(I18N::T("aimbot_magic_bullet_direction"));
        ImGui::SameLine();
        int* magicBulletDir = reinterpret_cast<int*>(&Aimbot::settings.magicBulletDirection);
        ImGui::PushItemWidth(150);
        const char* dirItems[] = {
            I18N::T("aimbot_magic_bullet_dir_above"),
            I18N::T("aimbot_magic_bullet_dir_front"),
            I18N::T("aimbot_magic_bullet_dir_behind"),
            I18N::T("aimbot_magic_bullet_dir_player"),
        };
        ImGui::Combo("##MagicBulletDirection", magicBulletDir, dirItems, IM_ARRAYSIZE(dirItems));
        ImGui::PopItemWidth();
        
        // Offset distance
        ImGui::Text(I18N::T("aimbot_magic_bullet_offset"));
        ImGui::SameLine();
        ImGui::PushItemWidth(100);
        ImGui::SliderFloat("##MagicBulletOffset", &Aimbot::settings.magicBulletOffset, 0.1f, 3.0f, "%.1fm");
        ImGui::PopItemWidth();
        
        std::string hitGhostLabel = std::string(I18N::T("aimbot_hit_ghost")) + "##EnemyAimbot";
        ImGui::Checkbox(hitGhostLabel.c_str(), &Aimbot::settings.hitGhostEnabled);
        if (Aimbot::settings.hitGhostEnabled)
        {
            ImGui::SameLine();
            ImGui::ColorEdit4("##HitGhostColor", (float*)&Aimbot::settings.hitGhostColor, 
                ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
            
            ImGui::Text(I18N::T("aimbot_hit_ghost_duration"));
            ImGui::SameLine();
            ImGui::PushItemWidth(100);
            ImGui::SliderFloat("##HitGhostDuration", &Aimbot::settings.hitGhostDuration, 0.1f, 3.0f, "%.2fs");
            ImGui::PopItemWidth();
            
            ImGui::Text(I18N::T("aimbot_hit_ghost_thickness"));
            ImGui::SameLine();
            ImGui::PushItemWidth(100);
            ImGui::SliderFloat("##HitGhostThickness", &Aimbot::settings.hitGhostThickness, 0.5f, 5.0f);
            ImGui::PopItemWidth();
        }
        
        // Bullet ray settings
        std::string bulletRayLabel = std::string(I18N::T("aimbot_bullet_ray")) + "##EnemyAimbot";
        ImGui::Checkbox(bulletRayLabel.c_str(), &Aimbot::settings.bulletRayEnabled);
        if (Aimbot::settings.bulletRayEnabled)
        {
            ImGui::SameLine();
            ImGui::ColorEdit4("##BulletRayColor", (float*)&Aimbot::settings.bulletRayColor, 
                ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
            
            ImGui::Text(I18N::T("aimbot_bullet_ray_duration"));
            ImGui::SameLine();
            ImGui::PushItemWidth(100);
            ImGui::SliderFloat("##BulletRayDuration", &Aimbot::settings.bulletRayDuration, 0.1f, 3.0f, "%.2fs");
            ImGui::PopItemWidth();
            
            ImGui::Text(I18N::T("aimbot_bullet_ray_thickness"));
            ImGui::SameLine();
            ImGui::PushItemWidth(100);
            ImGui::SliderFloat("##BulletRayThickness", &Aimbot::settings.bulletRayThickness, 0.5f, 5.0f);
            ImGui::PopItemWidth();
        }
        ImGui::Unindent(20.0f);
    }
    
    // Target highlight settings (always visible when aimbot enabled)
    std::string targetHighlightLabel = std::string(I18N::T("aimbot_target_highlight")) + "##EnemyAimbot";
    ImGui::Checkbox(targetHighlightLabel.c_str(), &Aimbot::settings.targetHighlight);
    if (Aimbot::settings.targetHighlight)
    {
        ImGui::SameLine();
        ImGui::ColorEdit4("##TargetHighlightColor", (float*)&Aimbot::settings.targetHighlightColor, 
            ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
        ImGui::SameLine();
        std::string targetMarkerLabel = std::string(I18N::T("aimbot_target_marker")) + "##EnemyAimbot";
        ImGui::Checkbox(targetMarkerLabel.c_str(), &Aimbot::settings.targetHighlightMarker);
    }

    // Expected hit point X marker (works for silent aim, magic bullet, and normal aimbot)
    std::string hitPointLabel = std::string(I18N::T("aimbot_hit_point_marker")) + "##EnemyAimbot";
    ImGui::Checkbox(hitPointLabel.c_str(), &Aimbot::settings.hitPointMarker);
    if (Aimbot::settings.hitPointMarker)
    {
        ImGui::Indent(20.0f);

        ImGui::Text(I18N::T("aimbot_hit_point_weakspot"));
        ImGui::SameLine();
        ImGui::ColorEdit4("##HitPointWeakspotColor", (float*)&Aimbot::settings.hitPointWeakspotColor,
            ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
        ImGui::SameLine();
        ImGui::Text(I18N::T("aimbot_hit_point_normal"));
        ImGui::SameLine();
        ImGui::ColorEdit4("##HitPointNormalColor", (float*)&Aimbot::settings.hitPointNormalColor,
            ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
        ImGui::SameLine();
        ImGui::Text(I18N::T("aimbot_hit_point_armor"));
        ImGui::SameLine();
        ImGui::ColorEdit4("##HitPointArmorColor", (float*)&Aimbot::settings.hitPointArmorColor,
            ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);

        ImGui::Text(I18N::T("aimbot_hit_point_size"));
        ImGui::SameLine();
        ImGui::PushItemWidth(100);
        ImGui::SliderFloat("##HitPointSize", &Aimbot::settings.hitPointSize, 2.0f, 20.0f, "%.1fpx");
        ImGui::PopItemWidth();

        ImGui::Text(I18N::T("aimbot_hit_point_thickness"));
        ImGui::SameLine();
        ImGui::PushItemWidth(100);
        ImGui::SliderFloat("##HitPointThickness", &Aimbot::settings.hitPointThickness, 1.0f, 5.0f, "%.1f");
        ImGui::PopItemWidth();

        ImGui::Unindent(20.0f);
    }
    
    ImGui::Checkbox(visibleOnlyLabel.c_str(), &Aimbot::settings.visibleOnly);
    ImGui::Checkbox(aimAtArmorLabel.c_str(), &Aimbot::settings.aimAtArmor);
    
    ImGui::Text(I18N::T("aimbot_aim_distance"));
    ImGui::SameLine();
    ImGui::PushItemWidth(-25);
    ImGui::SliderFloat("##AimDistanceSliderEnemyAimbot", &Aimbot::settings.maxDistance, 0.0f, 500.0f);
    
    ImGui::Text(I18N::T("aimbot_smoothing"));
    ImGui::SameLine();
    ImGui::PushItemWidth(-25);
    ImGui::SliderFloat("##SmoothingSliderEnemyAimbot", &Aimbot::settings.smoothing, 0.0f, 0.999f);
    
    ImGui::Checkbox(renderFovLabel.c_str(), &Aimbot::settings.renderFOV);
    ImGui::SameLine();
    ImGui::PushItemWidth(-25);
    ImGui::SliderFloat("##SliderEnemyAimbotFOV", &Aimbot::settings.aimFov, 0.0f, 360.0f);
    ImGui::SameLine();
    ImGui::ColorEdit4("##EnemyAimbotFOVColor", (float*)&Aimbot::settings.aimFovColor, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
    ImGui::PopItemWidth();

    //int* aimType = reinterpret_cast<int*>(&Aimbot::settings.aimType);
    //ImGui::Text("Aim Type");
    //ImGui::SameLine();
    //ImGui::Combo("##AimTypeEnemyAimbot", aimType, Aimbot::AimTypeItems, IM_ARRAYSIZE(Aimbot::AimTypeItems));
    
    int* aimPriority = reinterpret_cast<int*>(&Aimbot::settings.priority);
    ImGui::Text(I18N::T("aimbot_aim_priority"));
    ImGui::SameLine();
    const char* priorityItems[] = {
        I18N::T("aimbot_priority_health"),
        I18N::T("aimbot_priority_distance"),
        I18N::T("aimbot_priority_fov"),
    };
    ImGui::Combo("##AimPriorityEnemyAimbot", aimPriority, priorityItems, IM_ARRAYSIZE(priorityItems));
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

// The menu's popups and the messages over the game share one look: square windows like the menu's, but larger and
// growing with the screen, because they have to be readable at a glance. All their sizes are multiples of a unit.
constexpr ImU32 TEXT_MAIN = IM_COL32_WHITE;
constexpr ImU32 TEXT_SECONDARY = IM_COL32(190, 190, 190, 255);
constexpr ImU32 TEXT_WARNING = IM_COL32(255, 176, 46, 255);
constexpr ImU32 TEXT_ERROR = IM_COL32(255, 128, 112, 255);

static float PopupUnit()
{
    return std::round(std::clamp(ImGui::GetIO().DisplaySize.y * 0.0175f, 15.0f, 40.0f));
}

// Letters fill a different part of the font size in every font that G::espFont can be. This makes them equally large.
static float PopupFontSize(float unit)
{
    static const float capHeight = []
    {
        const ImFontGlyph* glyph = G::espFont->GetFontBaked(100.0f)->FindGlyph('H');
        const float height = (glyph->Y1 - glyph->Y0) / 100.0f;
        return height > 0.3f && height < 1.0f ? height : 0.6f;
    }();
    return std::round(unit * 0.72f / capHeight);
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

static void PopupText(const std::string& text, ImU32 color = TEXT_MAIN)
{
    const float fontSize = ImGui::GetFontSize();
    const float lineGap = (std::max)(0.0f, std::round(PopupUnit() * 1.45f - fontSize));
    ImGui::PushStyleColor(ImGuiCol_Text, color);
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
            ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(41, 98, 176, 255));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(52, 116, 204, 255));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(33, 82, 150, 255));
            break;
        case ButtonStyle::Secondary:
            ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(255, 255, 255, 26));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(255, 255, 255, 46));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(255, 255, 255, 60));
            break;
        case ButtonStyle::Destructive:
            ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(153, 61, 61, 255));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(179, 71, 71, 255));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(128, 48, 48, 255));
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
    ImGui::PopStyleColor(3);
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

    // ImGui reads this color at the end of the frame, so it can't be pushed
    ImGui::GetStyle().Colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.55f);

    const float unit = PopupUnit();
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    ImGui::PushFont(G::espFont, PopupFontSize(unit));
    const float frameHeightPadding = (std::max)(0.0f, std::round((unit * 2.1f - ImGui::GetFontSize()) / 2));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(15, 15, 15, 250));
    ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(110, 110, 128, 128));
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
    PopupText(I18N::T("config_name"), TEXT_SECONDARY);
    if (!problemText.empty() && problemFits)
    {
        ImGui::SameLine();
        ImGui::SetCursorPosX(left + available - std::ceil(TextWidth(problemText)));
        ImGui::PushStyleColor(ImGuiCol_Text, TEXT_ERROR);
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
            PopupText(I18N::T("config_confirm_delete_active"), TEXT_SECONDARY);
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
    ImGui::PushFont(G::espFont, PopupFontSize(unit));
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

    for (size_t i = 0; i < lines.size(); i++)
    {
        const Line& line = lines[i];
        // Save: Name | Name has unsaved changes. / Press F7 again...
        const ImU32 color = i > 0 || (!line.name.empty() && !toast->confirm) ? gray : white;
        ImVec2 pos(std::round((screen.x - line.width) / 2), boxMin.y + padding.y + lineHeight * i);
        drawList->AddText(pos, color, line.before.c_str());
        pos.x += TextWidth(line.before);
        drawList->AddText(pos, white, line.name.c_str());
        pos.x += TextWidth(line.name);
        drawList->AddText(pos, color, line.after.c_str());
    }

    // It runs out together with the time to press the key again
    const ImVec2 accentMin(boxMin.x, boxMax.y - accent);
    if (toast->confirm)
    {
        const float remaining = left / std::chrono::duration<float>(toast->end - toast->start).count();
        drawList->AddRectFilled(accentMin, boxMax, fade(255, 255, 255, 30));
        drawList->AddRectFilled(accentMin, ImVec2(boxMin.x + boxWidth * remaining, boxMax.y), fade(255, 176, 46, 255));
    }
    else
        drawList->AddRectFilled(accentMin, boxMax, fade(66, 150, 250, 255));
    ImGui::PopFont();
}

void DrawMenu()
{
    static int page = 0;
    static const int TAB_COUNT = 5;

    ImGui::Begin("GTFO Hax");
    for (int i = 0; i < TAB_COUNT; i++)
    {
        const char* tabName = GetTab(i);
        if (i == page)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(7.0f, 0.6f, 0.6f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(7.0f, 0.7f, 0.7f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(7.0f, 0.8f, 0.8f));
            ImGui::Button(tabName, ImVec2(ImGui::GetWindowSize().x / TAB_COUNT - 9, 0));
            ImGui::PopStyleColor(3);
        }
        else if (ImGui::Button(tabName, ImVec2(ImGui::GetWindowSize().x / TAB_COUNT - 9, 0)))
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
}
