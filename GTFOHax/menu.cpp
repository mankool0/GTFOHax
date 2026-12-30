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
#include "utils/math.h"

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

ImVec2 RenderESPText(ImVec2 drawPos, ImU32 color, ImU32 outlineColor, std::string text, bool centered = true, bool swapHeight = false)
{
    ImGui::PushFont(G::espFont);
    ImVec2 textSize = ImGui::CalcTextSize(text.c_str());
    float horizOffset = centered ? textSize.x / 2 : 0.0f;
    float vertOffset = swapHeight ? textSize.y : 0.0f;
    ImGui::GetBackgroundDrawList()->AddText(ImVec2(drawPos.x - horizOffset + 1, drawPos.y - vertOffset + 1), outlineColor, text.c_str());
    ImGui::GetBackgroundDrawList()->AddText(ImVec2(drawPos.x - horizOffset - 1, drawPos.y - vertOffset - 1), outlineColor, text.c_str());
    ImGui::GetBackgroundDrawList()->AddText(ImVec2(drawPos.x - horizOffset + 1, drawPos.y - vertOffset - 1), outlineColor, text.c_str());
    ImGui::GetBackgroundDrawList()->AddText(ImVec2(drawPos.x - horizOffset - 1, drawPos.y - vertOffset + 1), outlineColor, text.c_str());
    ImGui::GetBackgroundDrawList()->AddText(ImVec2(drawPos.x - horizOffset, drawPos.y - vertOffset), color, text.c_str());
    ImGui::PopFont();

    return textSize;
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

void RenderAgentESPSection(ESP::AgentESPSection& section)
{
    // Store concatenated strings in local variables to avoid use-after-free with temporaries
    const std::string& type = section.type;
    
    std::string enabledLabel = std::string(I18N::T("esp_enabled")) + "##EnemyCheckbox" + type;
    ImGui::Checkbox(enabledLabel.c_str(), &section.show);

    if (ImGui::TreeNode(I18N::T("esp_boxes")))
    {
        std::string boxesLabel = std::string(I18N::T("esp_2d_boxes")) + "##Enemy" + type;
        std::string boxesColorId = "##EnemyBoxesColor" + type;
        ImGui::Checkbox(boxesLabel.c_str(), &section.showBoxes);
        ImGui::SameLine();
        ImGui::ColorEdit4(boxesColorId.c_str(), (float*)&section.boxesColor, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
        section.boxesOutlineColor.w = section.boxesColor.w;

        std::string healthBarLabel = std::string(I18N::T("esp_healthbar")) + "##Enemy" + type;
        std::string healthBarThicknessId = "##SliderEnemyHealthBarThickness" + type;
        ImGui::Checkbox(healthBarLabel.c_str(), &section.showHealthBar);
        ImGui::Text(I18N::T("esp_bar_thickness"));
        ImGui::PushItemWidth(-21);
        ImGui::SliderInt(healthBarThicknessId.c_str(), &section.healthBarThickness, 1, 20);

        std::string healthBarTextLabel = std::string(I18N::T("esp_healthbar_text")) + "##Enemy" + type;
        std::string healthBarTextColorId = "##EnemyHealthBarTextColor" + type;
        std::string healthBarFullTextLabel = std::string(I18N::T("esp_healthbar_full_text")) + "##Enemy" + type;
        ImGui::Checkbox(healthBarTextLabel.c_str(), &section.healthBarText);
        ImGui::SameLine();
        ImGui::ColorEdit4(healthBarTextColorId.c_str(), (float*)&section.healthBarTextColor, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
        section.healthBarTextOutlineColor.w = section.healthBarTextColor.w;
        ImGui::Checkbox(healthBarFullTextLabel.c_str(), &section.healthBarTextFull);
        
        ImGui::TreePop();
    }

    if (ImGui::TreeNode(I18N::T("esp_enemy_info")))
    {
        std::string infoEnabledLabel = std::string(I18N::T("esp_enabled")) + "##EnemyInfo" + type;
        std::string textColorId = "##EnemyTextColor" + type;
        ImGui::Checkbox(infoEnabledLabel.c_str(), &section.showInfo);
        ImGui::SameLine();
        ImGui::ColorEdit4(textColorId.c_str(), (float*)&section.textColor, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
        section.textOutlineColor.w = section.textColor.w;
                
        std::string nameLabel = std::string(I18N::T("esp_name")) + "##EnemyName" + type;
        std::string typeLabel = std::string(I18N::T("esp_type")) + "##EnemyType" + type;
        std::string healthLabel = std::string(I18N::T("esp_health")) + "##EnemyHealth" + type;
        std::string distanceLabel = std::string(I18N::T("esp_distance")) + "##EnemyDistance" + type;
        ImGui::Checkbox(nameLabel.c_str(), &section.showName);
        ImGui::Checkbox(typeLabel.c_str(), &section.showType);
        ImGui::Checkbox(healthLabel.c_str(), &section.showHealth);
        ImGui::Checkbox(distanceLabel.c_str(), &section.showDistance);

        ImGui::TreePop();
    }

    if (ImGui::TreeNode(I18N::T("esp_skeleton")))
    {
        std::string skeletonEnabledLabel = std::string(I18N::T("esp_enabled")) + "##EnemySkeleton" + type;
        std::string skeletonColorId = "##EnemySkeletonColor" + type;
        std::string skeletonDistanceId = "##SliderEnemySkeletonDistance" + type;
        std::string skeletonThicknessId = "##SliderEnemySkeletonThickness" + type;
        ImGui::Checkbox(skeletonEnabledLabel.c_str(), &section.showSkeleton);
        ImGui::SameLine();
        ImGui::ColorEdit4(skeletonColorId.c_str(), (float*)&section.skeletonColor, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);

        ImGui::Text(I18N::T("esp_render_distance"));
        ImGui::PushItemWidth(-21);
        ImGui::SliderInt(skeletonDistanceId.c_str(), &section.skeletonRenderDistance, 0, 500);

        ImGui::Text(I18N::T("esp_line_thickness"));
        ImGui::PushItemWidth(-21);
        ImGui::SliderFloat(skeletonThicknessId.c_str(), &section.skeletonThickness, 0.0f, 10.0f);

        ImGui::TreePop();
    }

    ImGui::Text(I18N::T("esp_render_distance"));
    ImGui::PushItemWidth(-21);
    std::string renderDistanceId = "##SliderEnemyDistance" + type;
    ImGui::SliderInt(renderDistanceId.c_str(), &section.renderDistance, 0, 500);
}

void RenderTabESP()
{
    ImGui::Checkbox(I18N::T("esp_world_esp"), &ESP::worldESPToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("WorldESPHotkey");
    ImGui::Hotkey("", ESP::worldESPToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("esp_enemy_esp"), &ESP::enemyESP.toggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("EnemyESPHotkey");
    ImGui::Hotkey("", ESP::enemyESP.toggleKey);
    ImGui::PopID();

    if (ImGui::CollapsingHeader(I18N::T("esp_world")))
    {
        ImGui::SetCursorPosX(205);
        ImGui::Text(I18N::T("esp_render_distance"));

        
        for (auto it = ESP::espItemsReverse.begin(); it != ESP::espItemsReverse.end(); ++it)
        {
            std::string name = (*it).first;
            std::string code = (*it).second;
            ESP::WorldESPItem* itemSetting = ESP::espItemsMap[code];
            ImGui::Text(name.c_str());
            ImGui::SameLine();
            ImGui::SetCursorPosX(177);
            ImGui::Checkbox(("##Checkbox" + name).c_str(), &itemSetting->enabled);
            ImGui::SameLine();
            ImGui::PushItemWidth(-25);
            ImGui::SliderInt(("##Slider" + name).c_str(), &itemSetting->renderDistance, 0, 500);
            ImGui::SameLine();
            ImGui::ColorEdit4(("##Color" + name).c_str(), (float*)&itemSetting->renderColor, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
            itemSetting->outlineColor.w = itemSetting->renderColor.w;
        }
    }
    
    if (ImGui::CollapsingHeader(I18N::T("esp_enemy")))
    {
        // TODO: Add options to show different enemy types:
        //Weakling = 0x00000000,
        //Standard = 0x00000001,
        //Special = 0x00000002,
        //MiniBoss = 0x00000003,
        //Boss = 0x00000004,

        if (ImGui::TreeNode(I18N::T("esp_visible")))
        {
            RenderAgentESPSection(ESP::enemyESP.visibleSec);
            ImGui::TreePop();
        }

        if (ImGui::TreeNode(I18N::T("esp_non_visible")))
        {
            RenderAgentESPSection(ESP::enemyESP.nonVisibleSec);
            ImGui::TreePop();
        }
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

        ImGui::SameLine();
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
        const size_t end = std::min(text.find(' ', start + 1), text.size()); // the word includes the space before it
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
            line = word.substr(std::min(word.find_first_not_of(' '), word.size()));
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
    const float lineGap = std::max(0.0f, std::round(PopupUnit() * 1.45f - fontSize));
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
        total += std::round(std::max(unit * 5.5f, TextWidth(button.label) + unit * 1.8f));
    // Long labels can get narrower paddings
    const float shrink = std::max(0.0f, std::ceil((total - available) / buttons.size()));

    Gap(unit * 1.25f);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, available - total));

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
        const float width = std::round(std::max(unit * 5.5f, TextWidth(button.label) + unit * 1.8f)) - shrink;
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
    const float frameHeightPadding = std::max(0.0f, std::round((unit * 2.1f - ImGui::GetFontSize()) / 2));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(15, 15, 15, 250));
    ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(110, 110, 128, 128));
    ImGui::PushStyleColor(ImGuiCol_TitleBg, ImGui::GetColorU32(ImGuiCol_TitleBgActive));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::clamp((float)(ImGui::GetTime() - popupOpenTime) / 0.12f, 0.05f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(std::round(unit * 1.25f), std::round(unit * 1.25f)));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(std::round(unit * 1.25f), frameHeightPadding)); // of the title
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(std::round(unit * 0.5f), 0.0f));

    // The top edge stays where it is when a line of text appears
    const float width = std::round(std::min(unit * 32.0f, screen.x * 0.9f));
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
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, std::max(0.0f, std::round((unit * 1.35f - ImGui::GetFontSize()) / 2))));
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
    const float left = std::max(0.0f, std::chrono::duration<float>(toast->end - now).count());
    const float alpha = std::min({ toast->replaced ? 1.0f : age / 0.1f, left / 0.2f, 1.0f });
    auto fade = [alpha](int r, int g, int b, int a) { return IM_COL32(r, g, b, (int)(a * alpha)); };
    const ImU32 white = fade(255, 255, 255, 255);
    const ImU32 gray = fade(200, 200, 200, 255);

    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const float unit = std::round(PopupUnit() * 1.15f);
    ImGui::PushFont(G::espFont, PopupFontSize(unit));
    const float fontSize = ImGui::GetFontSize();
    const ImVec2 padding(std::round(unit * 1.1f), std::round(unit * 0.6f - (fontSize - unit * 1.2f) / 2));
    const float lineHeight = std::max(fontSize, std::round(unit * 1.45f));
    const float maxTextWidth = std::min(unit * 34.0f, screen.x * 0.9f) - 2 * padding.x;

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
        textWidth = std::max(textWidth, parts.width);
        lines.push_back(std::move(parts));
    }

    const float accent = std::max(2.0f, std::round(screen.y / 540.0f));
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

void RenderPickupItem(app::LG_PickupItem_Sync* pickupItem, app::pPickupItemState itemState, float distance, std::string itemCode, std::string terminalKey)
{
    static std::vector<std::string> nonexistantItems;

    if (itemState.status != app::ePickupItemStatus__Enum::PlacedInLevel)
        return;

    if (!G::mainCamera || (itemState.placement.position.x == 0.0f && itemState.placement.position.y == 0.0f && itemState.placement.position.z == 0.0f))
        return;

    ImVec2 w2sPos;
    if (!Math::WorldToScreen(itemState.placement.position, w2sPos))
        return;

    std::string itemName = il2cppi_to_string(pickupItem->fields.item->fields._PublicName_k__BackingField);
    if (itemName == "NEONATE HSU")
        itemName = "NEONATE_HSU";
    else if (itemName == "GLP Hormone mk 2")
        itemName = "GLP Hormone";

    if (itemCode.empty())
        itemCode = itemName;

    if (itemCode == "BACKUP_DATA_CUBE")
        itemCode = "DATA_CUBE";

    auto it = ESP::espItemsMap.find(itemCode);
    if (it == ESP::espItemsMap.end())
    {
        if (std::find(nonexistantItems.begin(), nonexistantItems.end(), itemName) == nonexistantItems.end())
        {
            nonexistantItems.push_back(itemName);
            std::string error = "ERROR: " + itemName + " does not exist in espItemsMap. Please report this.";
            il2cppi_log_write(error);
        }
#ifdef _DEBUG
        std::string espStr = itemName + " [" + std::to_string(llround(distance)) + "m]";
        ImU32 color = ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        ImU32 outlineColor = ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
        RenderESPText(w2sPos, color, outlineColor, espStr);
#endif // _DEBUG
        return;
    }

    auto espItemSetting = it->second;

    if (!espItemSetting->enabled || distance > espItemSetting->renderDistance)
        return;

    if (itemCode == "Partial Decoder" || itemCode == "Personnel ID")
        itemName = itemCode;
    else if (!terminalKey.empty())
        itemName = terminalKey;
    std::string espStr = itemName + " [" + std::to_string(llround(distance)) + "m]";

    ImU32 color = ImGui::GetColorU32(espItemSetting->renderColor);
    ImU32 outlineColor = ImGui::GetColorU32(espItemSetting->outlineColor);
    RenderESPText(w2sPos, color, outlineColor, espStr);
}

void RenderWorldItems()
{
    G::worldItemsMtx.lock();
    for (std::vector<ESP::WorldPickupItem>::iterator it = ESP::worldItems.begin(); it != ESP::worldItems.end(); ++it)
    {
        RenderPickupItem((*it).pickupItem, (*it).state, (*it).distance, "", "");
    }
    G::worldItemsMtx.unlock();
}

void RenderArtifacts()
{
    G::worldArtifMtx.lock();
    for (std::vector<ESP::WorldArtifactItem>::iterator it = ESP::worldArtifacts.begin(); it != ESP::worldArtifacts.end(); ++it)
    {
        if ((*it).pickupItem == nullptr) {
            continue;
        }

        std::string itemCode;
        switch ((*it).artifactItem->fields.m_artifactCategory)
        {
            case app::ArtifactCategory__Enum::Common:
                itemCode = "artifact_muted";
                break;
            case app::ArtifactCategory__Enum::Uncommon:
                itemCode = "artifact_bold";
                break;
            case app::ArtifactCategory__Enum::Rare:
                itemCode = "artifact_aggressive";
                break;
            case app::ArtifactCategory__Enum::_COUNT:
                // Should never happen, but we don't want to continue if it's invalid
                return;
        }

        RenderPickupItem((*it).pickupItem, (*it).state, (*it).distance, itemCode, ESP::espItems[itemCode]);
    }
    G::worldArtifMtx.unlock();
}

void RenderCarryItems()
{
    G::worldCarryMtx.lock();
    for (std::vector<ESP::WorldCarryItem>::iterator it = ESP::worldCarryItems.begin(); it != ESP::worldCarryItems.end(); ++it)
    {
        if ((*it).pickupItem == nullptr) {
            continue;
        }
        RenderPickupItem((*it).pickupItem, (*it).state, (*it).distance, "", il2cppi_to_string((*it).carryItem->fields.m_itemKey));
    }
    G::worldCarryMtx.unlock();
}

void RenderKeys()
{
    G::worldKeyMtx.lock();
    for (std::vector<ESP::WorldKeyItem>::iterator it = ESP::worldKeys.begin(); it != ESP::worldKeys.end(); ++it)
    {
        if ((*it).pickupItem == nullptr) {
            continue;
        }
        std::string keyName = il2cppi_to_string((*it).keyItem->fields.m_keyItem->fields.m_keyName);
        std::string terminalName = keyName + "_" + std::to_string((*it).keyItem->fields.m_keyItem->fields.m_keyNum);
        if (keyName.find("KEY_") != std::string::npos)
            keyName = "KEYCARD";
        RenderPickupItem((*it).pickupItem, (*it).state, (*it).distance, keyName, terminalName);
    }
    G::worldKeyMtx.unlock();
}

void RenderGenerics()
{
    G::worldGenericMtx.lock();
    for (std::vector<ESP::WorldGenericItem>::iterator it = ESP::worldGenerics.begin(); it != ESP::worldGenerics.end(); ++it)
    {
        if ((*it).pickupItem == nullptr) {
            continue;
        }
        std::string itemKey = (*it).genericItem->fields.m_itemKey != NULL ? il2cppi_to_string((*it).genericItem->fields.m_itemKey) : "";
        switch ((*it).genericItem->fields.m_type)
        {
            case app::eSmallGenericPickupType__Enum::Generic:
                RenderPickupItem((*it).pickupItem, (*it).state, (*it).distance, "", itemKey);
                break;
            case app::eSmallGenericPickupType__Enum::Personnel_Id:
                RenderPickupItem((*it).pickupItem, (*it).state, (*it).distance, "Personnel ID", itemKey);
                break;
        }
    }
    G::worldGenericMtx.unlock();
}

void RenderResourcePacks()
{
    G::worldResourcePackMtx.lock();
    for (std::vector<ESP::WorldResourceItem>::iterator it = ESP::worldResourcePacks.begin(); it != ESP::worldResourcePacks.end(); ++it)
    {
        if ((*it).pickupItem == nullptr) {
            continue;
        }
        RenderPickupItem((*it).pickupItem, (*it).state, (*it).distance, "", il2cppi_to_string((*it).resourceItem->fields.m_itemKey));
    }
    G::worldResourcePackMtx.unlock();
}

void RenderTerminals()
{
    auto espTerminalSetting = ESP::espItemsMap["Terminal"];
    if (!espTerminalSetting->enabled)
        return;

    G::worldTerminalsMtx.lock();
    for (std::vector<ESP::WorldTerminalItem>::iterator it = ESP::worldTerminals.begin(); it != ESP::worldTerminals.end(); ++it)
    {
        if (!G::mainCamera || ((*it).terminalItem->fields.m_position.x == 0.0f && (*it).terminalItem->fields.m_position.y == 0.0f && (*it).terminalItem->fields.m_position.z == 0.0f))
            continue;

        if ((*it).distance > espTerminalSetting->renderDistance)
            continue;

        ImVec2 w2sPos;
        if (!Math::WorldToScreen((*it).terminalItem->fields.m_position, w2sPos))
            continue;

        std::string terminalName = il2cppi_to_string((*it).terminalItem->fields._ItemKey_k__BackingField);
        std::string terminalPass = (*it).terminalItem->fields._IsPasswordProtected_k__BackingField ? "\n" + std::string(I18N::T("ingame_password")) + ": " + il2cppi_to_string((*it).terminalItem->fields.m_password) : "";
        std::string espStr = terminalName + " [" + std::to_string(llround((*it).distance)) + "m]" + terminalPass;

        ImU32 color = ImGui::GetColorU32(espTerminalSetting->renderColor);
        ImU32 outlineColor = ImGui::GetColorU32(espTerminalSetting->outlineColor);
        RenderESPText(w2sPos, color, outlineColor, espStr);
    }
    G::worldTerminalsMtx.unlock();
}

void RenderHSUs()
{
    auto espHSUSetting = ESP::espItemsMap["HSU"];
    if (!espHSUSetting->enabled)
        return;

    G::worldHSUMtx.lock();
    for (std::vector<ESP::WorldHSUItem>::iterator it = ESP::worldHSUItems.begin(); it != ESP::worldHSUItems.end(); ++it)
    {
        if (!G::mainCamera || !(*it).hsuItem->fields.m_isWardenObjective || ((*it).position.x == 0.0f && (*it).position.y == 0.0f && (*it).position.z == 0.0f))
            continue;

        if ((*it).distance > espHSUSetting->renderDistance)
            continue;

        ImVec2 w2sPos;
        if (!Math::WorldToScreen((*it).position, w2sPos))
            continue;

        std::string espStr = il2cppi_to_string((*it).hsuItem->fields.m_itemKey) + " [" + std::to_string(llround((*it).distance)) + "m]";

        ImU32 color = ImGui::GetColorU32(espHSUSetting->renderColor);
        ImU32 outlineColor = ImGui::GetColorU32(espHSUSetting->outlineColor);
        RenderESPText(w2sPos, color, outlineColor, espStr);
    }
    G::worldHSUMtx.unlock();
}

void RenderBulkheads()
{
    auto espBulkheadSetting = ESP::espItemsMap["Bulkhead"];
    if (!espBulkheadSetting->enabled)
        return;

    G::worldBulkheadMtx.lock();
    for (std::vector<ESP::WorldBulkheadDC>::iterator it = ESP::worldBulkheadDCs.begin(); it != ESP::worldBulkheadDCs.end(); ++it)
    {
        if (!G::mainCamera || ((*it).position.x == 0.0f && (*it).position.y == 0.0f && (*it).position.z == 0.0f))
            continue;

        if ((*it).distance > espBulkheadSetting->renderDistance)
            continue;

        ImVec2 w2sPos;
        if (!Math::WorldToScreen((*it).position, w2sPos))
            continue;

        std::string espStr = il2cppi_to_string((*it).bulkheadDC->fields.m_itemKey) + " [" + std::to_string(llround((*it).distance)) + "m]";

        ImU32 color = ImGui::GetColorU32(espBulkheadSetting->renderColor);
        ImU32 outlineColor = ImGui::GetColorU32(espBulkheadSetting->outlineColor);
        RenderESPText(w2sPos, color, outlineColor, espStr);
    }
    G::worldBulkheadMtx.unlock();
}

void RenderWorldESP()
{
    RenderWorldItems();
    RenderResourcePacks();
    RenderArtifacts();
    RenderTerminals();
    RenderKeys();
    RenderGenerics();
    RenderCarryItems();
    RenderHSUs();
    RenderBulkheads();
}

void DrawBone(ImU32 color, Enemy::EnemyInfo* info, app::HumanBodyBones__Enum startBone, app::HumanBodyBones__Enum endBone, float thickness)
{
    int startIdx = static_cast<int>(startBone);
    int endIdx = static_cast<int>(endBone);
    
    if (startIdx < 0 || startIdx >= 64 || endIdx < 0 || endIdx >= 64) return;
    if (!info->hasBone[startIdx] || !info->hasBone[endIdx]) return;

    ImVec2 drawPosStart, drawPosEnd;
    
    if (info->screenPositionsValid[startIdx])
        drawPosStart = info->screenPositions[startIdx];
    else {
        if (!Math::WorldToScreen(info->bones[startIdx].position, drawPosStart)) return;
        info->screenPositions[startIdx] = drawPosStart;
        info->screenPositionsValid[startIdx] = true;
    }

    if (info->screenPositionsValid[endIdx])
        drawPosEnd = info->screenPositions[endIdx];
    else {
        if (!Math::WorldToScreen(info->bones[endIdx].position, drawPosEnd)) return;
        info->screenPositions[endIdx] = drawPosEnd;
        info->screenPositionsValid[endIdx] = true;
    }

    ImGui::GetBackgroundDrawList()->AddLine(drawPosStart, drawPosEnd, color, thickness);
}

void DrawSkeleton(Enemy::EnemyInfo* fullInfo)
{
    for (const auto& boneGroup : Enemy::skeletonBones)
    { 
        app::HumanBodyBones__Enum prevBoneType = (app::HumanBodyBones__Enum)-1;
        for (const auto& curBoneType : boneGroup)
        {
            if (prevBoneType == (app::HumanBodyBones__Enum)-1)
            {
                prevBoneType = curBoneType;
                continue;
            }
            
            const Enemy::Bone* prevBone = fullInfo->getBone(prevBoneType);
            const Enemy::Bone* curBone = fullInfo->getBone(curBoneType);
            
            if (!prevBone || !curBone) continue;

            bool isVisible = prevBone->visible || curBone->visible;
            auto& espSec = isVisible ? ESP::enemyESP.visibleSec : ESP::enemyESP.nonVisibleSec;

            if (espSec.showSkeleton && fullInfo->distance <= espSec.skeletonRenderDistance)
            {
                DrawBone(ImGui::GetColorU32(espSec.skeletonColor), fullInfo, prevBoneType, curBoneType, espSec.skeletonThickness);
            }

            prevBoneType = curBoneType;
        }
    }
}

void RenderEnemyAgent(Enemy::EnemyInfo* enemyInfo, ESP::AgentESPSection* espSettings)
{
    if (enemyInfo->distance > espSettings->renderDistance)
        return;

    // Check if this enemy is the current aimbot target
    bool isLockedTarget = Aimbot::settings.targetHighlight && 
                          Aimbot::settings.toggleKey.isToggled() &&
                          Aimbot::IsLockedTarget(enemyInfo->enemyAgent);

    const Enemy::Bone* headBone = enemyInfo->useFallback ? &enemyInfo->fallbackBone : enemyInfo->getBone(app::HumanBodyBones__Enum::Head);
    if (!headBone) return;

    ImVec2 w2sHead;
    if (!Math::WorldToScreen(headBone->position, w2sHead))
        return;

    ImVec2 min = w2sHead, max = w2sHead;
    bool valid = true;
    
    if (!enemyInfo->useFallback)
    {
        min.y = min.x = (std::numeric_limits<float>::max)();
        max.y = max.x = -(std::numeric_limits<float>::max)();

        int validBones = 0;
        for (int i = 0; i < 64; i++)
        {
            if (!enemyInfo->hasBone[i]) continue;
            
            ImVec2 curPos;
            if (enemyInfo->screenPositionsValid[i])
                curPos = enemyInfo->screenPositions[i];
            else {
                if (!Math::WorldToScreen(enemyInfo->bones[i].position, curPos)) {
                    continue; // Skip this bone for bounding box, but keep the enemy
                }
                enemyInfo->screenPositions[i] = curPos;
                enemyInfo->screenPositionsValid[i] = true;
            }
            min.x = (std::min)(min.x, curPos.x);
            min.y = (std::min)(min.y, curPos.y);
            max.x = (std::max)(max.x, curPos.x);
            max.y = (std::max)(max.y, curPos.y);
            validBones++;
        }
        if (validBones == 0) valid = false;
    }

    if (espSettings->showBoxes && !enemyInfo->useFallback && valid)
    {    
        ImU32 boxColor = isLockedTarget ? ImGui::GetColorU32(Aimbot::settings.targetHighlightColor) 
                                        : ImGui::GetColorU32(espSettings->boxesColor);
        ImU32 outlineColor = ImGui::GetColorU32(espSettings->boxesOutlineColor);
        
        ImGui::GetBackgroundDrawList()->AddRect(ImVec2{ min.x - 1.0f, min.y - 1.0f }, ImVec2{ max.x + 1.0f, max.y + 1.0f }, outlineColor);
        ImGui::GetBackgroundDrawList()->AddRect(ImVec2{ min.x + 1.0f, min.y + 1.0f }, ImVec2{ max.x - 1.0f, max.y - 1.0f }, outlineColor);
        ImGui::GetBackgroundDrawList()->AddRect(min, max, boxColor);
    }



    auto enemyDamage = reinterpret_cast<app::Dam_SyncedDamageBase*>(enemyInfo->enemyAgent->fields.Damage);
    std::string enemyHealth = std::to_string(llround(enemyDamage->fields._Health_k__BackingField));
    if (espSettings->showHealthBar && !enemyInfo->useFallback && valid)
    {
        float health = enemyDamage->fields._Health_k__BackingField;
        float healthMax = enemyDamage->fields._HealthMax_k__BackingField;
        float healthRatio = health / healthMax;

        float maxHeight = max.y - min.y;
        float barWidth = espSettings->healthBarThickness + 4.0f;
        ImVec2 barTopRight = { min.x - 2, min.y };
        ImVec2 barBotLeft = { min.x - barWidth, min.y + maxHeight };


        ImVec2 healthBotLeft = { barBotLeft.x + 1, barBotLeft.y };
        float healthHeight = (maxHeight - 2) * healthRatio;
        ImVec2 healthTopRight = { barTopRight.x - 1, healthBotLeft.y - healthHeight - 2.0f};
        ImVec4 healthColor = { (std::min)((2.0f * (100 - (healthRatio * 100.0f))) / 100.0f, 1.0f),
            (std::min)((2.0f * (healthRatio * 100.0f)) / 100.0f, 1.0f),
            0.0f, 1.0f };

        ImGui::GetBackgroundDrawList()->AddRect(barBotLeft, barTopRight, IM_COL32_BLACK); //Draw healthbar outline
        ImGui::GetBackgroundDrawList()->AddRectFilled(healthBotLeft, healthTopRight, ImGui::GetColorU32(healthColor)); //Draw healthbar

        if (espSettings->healthBarText && !(healthRatio == 1.0f && !espSettings->healthBarTextFull))
            RenderESPText(ImVec2(healthTopRight.x - (espSettings->healthBarThickness / 2), healthTopRight.y), ImGui::GetColorU32(espSettings->healthBarTextColor), ImGui::GetColorU32(espSettings->healthBarTextOutlineColor), enemyHealth, true, true);
    }

    if (espSettings->showInfo)
    {
        
        std::string enemyName = "";
        if (espSettings->showName)
        {
            enemyName = std::string(enemyInfo->enemyObjectName);
            auto gPrefabIndex = enemyName.find("GeneratedPrefab");
            if (gPrefabIndex != std::string::npos)
            {
                enemyName = enemyName.substr(0, gPrefabIndex);
                std::replace(enemyName.begin(), enemyName.end(), '_', ' ');
                enemyName.erase(enemyName.find_last_not_of(' ') + 1);
            }
        }

        std::string enemyType = "";
        if (espSettings->showType)
        {
            switch (enemyInfo->enemyAgent->fields.EnemyData->fields._EnemyType_k__BackingField)
            {
            case app::eEnemyType__Enum::Weakling:
                enemyType = I18N::T("ingame_weakling");
                break;
            case app::eEnemyType__Enum::Standard:
                enemyType = I18N::T("ingame_standard");
                break;
            case app::eEnemyType__Enum::Special:
                enemyType = I18N::T("ingame_special");
                break;
            case app::eEnemyType__Enum::MiniBoss:
                enemyType = I18N::T("ingame_miniboss");
                break;
            case app::eEnemyType__Enum::Boss:
                enemyType = I18N::T("ingame_boss");
                break;
            }
        }

        ImU32 color = ImGui::GetColorU32(espSettings->textColor);
        ImU32 outlineColor = ImGui::GetColorU32(espSettings->textOutlineColor);

        float center = (min.x + max.x) / 2.0f;
        ImVec2 topCenter = { center, min.y };
        ImVec2 bottomCenter = { center, max.y };
        
        // Calculate text positions from top of box upward
        float currentY = topCenter.y;
        
        ImVec2 typeTextSize = ImVec2();
        if (espSettings->showType)
        {
            typeTextSize = RenderESPText(ImVec2(topCenter.x, currentY), color, outlineColor, enemyType, true, true);
            currentY -= typeTextSize.y;
        }
        if (espSettings->showName)
        {
            ImVec2 nameTextSize = RenderESPText(ImVec2(topCenter.x, currentY), color, outlineColor, enemyName, true, true);
            currentY -= nameTextSize.y;
        }
        
        // Show [LOCKED] marker above everything else
        if (isLockedTarget && Aimbot::settings.targetHighlightMarker)
        {
            ImU32 lockedColor = ImGui::GetColorU32(Aimbot::settings.targetHighlightColor);
            RenderESPText(ImVec2(topCenter.x, currentY), lockedColor, outlineColor, 
                std::string("[") + I18N::T("esp_locked") + "]", true, true);
        }


        ImVec2 distanceTextSize = ImVec2();
        if (espSettings->showDistance)
            distanceTextSize = RenderESPText(bottomCenter, color, outlineColor, "[" + std::to_string(llround(enemyInfo->distance)) + "m]", true, false);
        if (espSettings->showHealth)
            RenderESPText(ImVec2(bottomCenter.x, bottomCenter.y + distanceTextSize.y), color, outlineColor, std::string(I18N::T("ingame_hp")) + ": " + enemyHealth, true, false);

    }

    DrawSkeleton(enemyInfo);
}

void RenderEnemyESP()
{
    auto enemiesSnap = Enemy::enemiesReady.load();
    if (!enemiesSnap || enemiesSnap->empty()) return;

    // Use a temporary vector of pointers for sorting to avoid copying shared_ptrs
    static std::vector<Enemy::EnemyInfo*> sortedEnemies;
    sortedEnemies.clear();
    sortedEnemies.reserve(enemiesSnap->size());

    for (auto& enemy : *enemiesSnap)
        sortedEnemies.push_back(enemy.get());

    // Sorting by distance ensures enemies further away are drawn first (if we cared about transparency)
    std::sort(sortedEnemies.begin(), sortedEnemies.end(), [](Enemy::EnemyInfo* lhs, Enemy::EnemyInfo* rhs) {
        return lhs->distance > rhs->distance;
    });

    for (auto enemyInfo : sortedEnemies)
    {
        if (!G::mainCamera || !(enemyInfo->enemyAgent->fields.m_alive))
            continue;

        if (enemyInfo->visible && ESP::enemyESP.visibleSec.show)
            RenderEnemyAgent(enemyInfo, &ESP::enemyESP.visibleSec);
        else if (!enemyInfo->visible && ESP::enemyESP.nonVisibleSec.show)
            RenderEnemyAgent(enemyInfo, &ESP::enemyESP.nonVisibleSec);
    }
}

void RenderAimbotESP()
{
    if (Aimbot::settings.renderFOV && G::cameraFov > 1.0f && G::cameraAspect > 0.1f)
    {
        float vertFOV = G::cameraFov;
        float vFOVRad = (float)ANG_RAD(vertFOV);
        float camHeight = tanf(vFOVRad * 0.5f);
        float camAspect = G::cameraAspect;
        float hFOVRad = atanf(camHeight * camAspect) * 2.0f;

        float radAimbotFOV = (float)ANG_RAD(Aimbot::settings.aimFov);
        float circleRadius = (tanf(radAimbotFOV / 2.0f) / tanf(hFOVRad / 2.0f)) * (G::screenWidth / 2.0f);
        ImGui::GetBackgroundDrawList()->AddCircle({ G::screenWidth / 2.0f, G::screenHeight / 2.0f }, circleRadius, ImGui::GetColorU32(Aimbot::settings.aimFovColor));
    }

    if (Aimbot::settings.hitPointMarker)
    {
        app::Vector3 hitWorldPos{};
        app::eLimbDamageType__Enum hitLimbType = app::eLimbDamageType__Enum::Normal;
        if (Aimbot::GetExpectedHitPoint(hitWorldPos, hitLimbType))
        {
            ImVec2 hitScreenPos;
            if (Math::WorldToScreen(hitWorldPos, hitScreenPos))
            {
                ImVec4 colorVec = Aimbot::settings.hitPointNormalColor;
                if (hitLimbType == app::eLimbDamageType__Enum::Weakspot)
                    colorVec = Aimbot::settings.hitPointWeakspotColor;
                else if (hitLimbType == app::eLimbDamageType__Enum::Armor)
                    colorVec = Aimbot::settings.hitPointArmorColor;

                const float half = Aimbot::settings.hitPointSize;
                const float thickness = Aimbot::settings.hitPointThickness;
                const ImU32 color = ImGui::GetColorU32(colorVec);
                const ImU32 outlineColor = IM_COL32(0, 0, 0, static_cast<int>(colorVec.w * 220.0f));

                ImDrawList* drawList = ImGui::GetBackgroundDrawList();
                const ImVec2 p1(hitScreenPos.x - half, hitScreenPos.y - half);
                const ImVec2 p2(hitScreenPos.x + half, hitScreenPos.y + half);
                const ImVec2 p3(hitScreenPos.x - half, hitScreenPos.y + half);
                const ImVec2 p4(hitScreenPos.x + half, hitScreenPos.y - half);

                drawList->AddLine(p1, p2, outlineColor, thickness + 2.0f);
                drawList->AddLine(p3, p4, outlineColor, thickness + 2.0f);
                drawList->AddLine(p1, p2, color, thickness);
                drawList->AddLine(p3, p4, color, thickness);
            }
        }
    }
}

void RenderESP()
{
    std::shared_lock<std::shared_mutex> levelLock(G::levelMtx);

    // All Unity main-thread-only queries (GameState, Camera, Screen, FOV) are cached in
    // hkLocalPlayerAgent_Update so RenderESP stays crash-safe on D3D12 / FrameGen pacing threads.
    if (!G::inLevel || !G::localPlayer || !G::mainCamera)
        return;

    if (G::screenWidth <= 0 || G::screenHeight <= 0)
        return;

    {
        std::lock_guard<std::mutex> lock(G::matrixMtx);
        G::renderViewMatrix = G::viewMatrix;
    }

    if (ESP::enemyESP.toggleKey.isToggled())
        RenderEnemyESP();
    if (ESP::worldESPToggleKey.isToggled())
        RenderWorldESP();
    if (Aimbot::settings.toggleKey.isToggled())
    {
        RenderAimbotESP();
        Aimbot::RenderHitGhosts();   // Render magic bullet hit ghost effects
        Aimbot::RenderBulletRays();  // Render magic bullet trajectory rays
    }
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
