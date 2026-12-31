#include "i18n.h"
#include <windows.h>

#if ENABLE_CHINESE
#define ZH(s) , {Language::Chinese, (s)}
#else
#define ZH(s)
#endif

namespace I18N {
    static Language currentLanguage = Language::English;

    const char* LanguageNames[] = {
        "English",
#if ENABLE_CHINESE
        "中文", // Chinese
#endif
    };

    const int LanguageCount = sizeof(LanguageNames) / sizeof(LanguageNames[0]);

    static std::unordered_map<std::string, std::unordered_map<Language, std::string>> translations = {
        {"tab_player", {{Language::English, "Player"} ZH("玩家")}},
        {"tab_esp", {{Language::English, "ESP"} ZH("透视")}},
        {"tab_aimbot", {{Language::English, "Aimbot"} ZH("自瞄")}},
        {"tab_misc", {{Language::English, "Misc"} ZH("杂项")}},
        {"tab_config", {{Language::English, "Config"} ZH("配置")}},
        {"player_godmode", {{Language::English, "Godmode"} ZH("无敌模式")}},
        {"player_infinite_ammo", {{Language::English, "Infinite Ammo"} ZH("无限弹药")}},
        {"player_gluegun_no_cooldown", {{Language::English, "Gluegun No Cooldown"} ZH("胶枪无冷却")}},
        {"player_instant_hack", {{Language::English, "Instant Hack"} ZH("瞬间破解")}},
        {"player_instant_scan", {{Language::English, "Instant Scan"} ZH("瞬间扫描")}},
        {"player_solo_scan", {{Language::English, "Solo Scan"} ZH("单人扫描")}},
        {"player_auto_scan", {{Language::English, "Auto Scan"} ZH("自动扫描")}},
        {"player_full_auto", {{Language::English, "Full Auto"} ZH("全自动射击")}},
        {"player_no_recoil", {{Language::English, "No Recoil"} ZH("无后坐力")}},
        {"player_no_spread", {{Language::English, "No Spread"} ZH("无扩散")}},
        {"player_no_shake", {{Language::English, "No Shake"} ZH("无抖动")}},
        {"player_no_fog", {{Language::English, "No Fog"} ZH("无雾")}},
        {"player_speed_modifier", {{Language::English, "Speed Modifier"} ZH("速度修改")}},
        {"player_speed_multiplier", {{Language::English, "Speed Multiplier"} ZH("速度倍率")}},
        {"player_give_health", {{Language::English, "Give Health"} ZH("给予生命")}},
        {"player_give_disinfection", {{Language::English, "Give Disinfection"} ZH("给予消毒")}},
        {"player_give_ammo", {{Language::English, "Give Ammo"} ZH("给予弹药")}},
        {"player_auto_self_revive", {{Language::English, "Auto Self Revive"} ZH("自动自救")}},
        {"player_self_revive", {{Language::English, "Self Revive"} ZH("自救")}},
        {"player_full_hp_revive", {{Language::English, "Full HP on Revive"} ZH("复活满血")}},
        {"esp_world_esp", {{Language::English, "Item ESP"} ZH("物品透视")}},
        {"esp_enemy_esp", {{Language::English, "Enemy ESP"} ZH("敌人透视")}},
        {"esp_world", {{Language::English, "Items"} ZH("物品")}},
        {"esp_enemy", {{Language::English, "Enemies"} ZH("敌人")}},
        {"esp_2d_boxes", {{Language::English, "2D Boxes"} ZH("2D方框")}},
        {"esp_healthbar", {{Language::English, "Healthbar"} ZH("血条")}},
        {"esp_healthbar_text", {{Language::English, "Health Number"} ZH("血量数字")}},
        {"esp_healthbar_full_text", {{Language::English, "Also at Full Health"} ZH("满血时也显示")}},
        {"esp_bar_thickness", {{Language::English, "Bar Thickness"} ZH("血条厚度")}},
        {"esp_name", {{Language::English, "Name"} ZH("名称")}},
        {"esp_type", {{Language::English, "Type"} ZH("类型")}},
        {"esp_health", {{Language::English, "Health"} ZH("生命值")}},
        {"esp_distance", {{Language::English, "Distance"} ZH("距离")}},
        {"esp_skeleton", {{Language::English, "Skeleton"} ZH("骨骼")}},
        {"esp_render_distance", {{Language::English, "Max Distance"} ZH("最大距离")}},
        {"esp_line_thickness", {{Language::English, "Skeleton Lines"} ZH("骨骼线条粗细")}},
        {"esp_visible", {{Language::English, "Visible"} ZH("可见")}},
        {"esp_non_visible", {{Language::English, "Not Visible"} ZH("不可见")}},
        {"esp_locked", {{Language::English, "LOCKED"} ZH("锁定")}},
        {"esp_no_limit", {{Language::English, "max"} ZH("最大")}},
        {"esp_declutter", {{Language::English, "Less Clutter"} ZH("减少杂乱")}},
        {"esp_show", {{Language::English, "Show"} ZH("显示")}},
        {"esp_texts", {{Language::English, "Texts"} ZH("文字")}},
        {"esp_colors_and_lines", {{Language::English, "Colors and Lines"} ZH("颜色与线条")}},
        {"esp_item_search", {{Language::English, "Search items"} ZH("搜索物品")}},
        {"esp_items_show", {{Language::English, "Show all"} ZH("全部显示")}},
        {"esp_items_hide", {{Language::English, "Hide all"} ZH("全部隐藏")}},
        {"esp_items_show_found", {{Language::English, "Show these"} ZH("显示这些")}},
        {"esp_items_hide_found", {{Language::English, "Hide these"} ZH("隐藏这些")}},
        {"esp_items_none", {{Language::English, "No items found"} ZH("未找到物品")}},
        {"esp_importance", {{Language::English, "Importance"} ZH("重要性")}},
        {"esp_importance_low", {{Language::English, "Low"} ZH("低")}},
        {"esp_importance_normal", {{Language::English, "Normal"} ZH("普通")}},
        {"esp_importance_high", {{Language::English, "High"} ZH("高")}},
        {"esp_importance_help", {{Language::English, "High: always shown with its name. It is never combined with others, dimmed, hidden or only a dot.\n\nLow: the first one to go when there is not enough space for all labels.\n\nIf two are the same, the closer one goes first."} ZH("高：始终显示名称，不会被合并、变暗、隐藏或仅显示为圆点。\n\n低：空间不足以显示所有标签时最先隐藏。\n\n重要性相同时，优先显示较近的。")}},
        {"esp_reveal_key", {{Language::English, "Hold to show everything"} ZH("按住显示全部")}},
        {"esp_reveal_help", {{Language::English, "While you hold it, enemies and items are shown at any distance, and nothing is dimmed, hidden or only a dot. What you turned off stays off."} ZH("按住时显示任意距离的敌人和物品，并且不会变暗、隐藏或仅显示为圆点。已关闭的项目仍不显示。")}},
        {"esp_item_dots", {{Language::English, "Far items as dots"} ZH("远处物品显示为圆点")}},
        {"esp_item_dots_help", {{Language::English, "Items farther away than this are only dots. With \"Details when aiming\" on, aim at one to see its name.\n\nItems with high importance always keep their name."} ZH("超过此距离的物品只显示圆点。开启“瞄准时显示详情”后，瞄准即可查看名称。\n\n重要性为高的物品始终保留名称。")}},
        {"esp_item_dot_distance", {{Language::English, "from %d m"} ZH("%d 米以外")}},
        {"esp_aim_details", {{Language::English, "Details when aiming"} ZH("瞄准时显示详情")}},
        {"esp_aim_details_help", {{Language::English, "Aim at an enemy or item to see everything you turned on for it, even if it is too far away for that or only a dot."} ZH("瞄准敌人或物品时，显示其所有已开启的信息，即使距离过远或仅显示为圆点。")}},
        {"esp_overlap", {{Language::English, "Overlapping labels"} ZH("重叠的标签")}},
        {"esp_overlap_help", {{Language::English, "Move apart: they move up or down until they are readable.\n\nCombine: they become one label, such as 3x Striker. Aim at one of them to see its own label. Bosses, scouts and items with high importance keep their own label."} ZH("分开：标签上下移动，直到可以看清。\n\n合并：合为一个标签，例如 3x Striker。瞄准其中一个可查看它自己的标签。Boss、侦察者和重要性为高的物品保留自己的标签。")}},
        {"esp_overlap_normal", {{Language::English, "Normal"} ZH("正常")}},
        {"esp_overlap_move", {{Language::English, "Move apart"} ZH("分开")}},
        {"esp_overlap_combine", {{Language::English, "Combine"} ZH("合并")}},
        {"esp_out_of_reach", {{Language::English, "Out of reach"} ZH("无法到达")}},
        {"esp_out_of_reach_help", {{Language::English, "Enemies that can't get to you, because a security door or the door to their zone hasn't been opened yet, and the items there. Other doors don't count: enemies break them.\n\nItems with high importance are always shown normally."} ZH("因安全门或其区域的门尚未打开而无法到达你身边的敌人，以及那里的物品。其他门不算在内，因为敌人会破坏它们。\n\n重要性为高的物品始终正常显示。")}},
        {"esp_out_of_reach_normal", {{Language::English, "Normal"} ZH("正常")}},
        {"esp_out_of_reach_dimmed", {{Language::English, "Dimmed"} ZH("变暗")}},
        {"esp_out_of_reach_hidden", {{Language::English, "Hidden"} ZH("隐藏")}},
        {"aimbot_enemy_aimbot", {{Language::English, "Enemy Aimbot"} ZH("敌人自瞄")}},
        {"aimbot_on_hold", {{Language::English, "On Hold"} ZH("按住生效")}},
        {"aimbot_silent_aim", {{Language::English, "Silent Aim"} ZH("静默自瞄")}},
        {"aimbot_magic_bullet", {{Language::English, "Magic Bullet"} ZH("魔法子弹")}},
        {"aimbot_magic_bullet_direction", {{Language::English, "Direction"} ZH("射击方向")}},
        {"aimbot_magic_bullet_dir_above", {{Language::English, "From Above"} ZH("从上方")}},
        {"aimbot_magic_bullet_dir_front", {{Language::English, "From Front"} ZH("从正面")}},
        {"aimbot_magic_bullet_dir_behind", {{Language::English, "From Behind"} ZH("从后方")}},
        {"aimbot_magic_bullet_dir_player", {{Language::English, "From Player"} ZH("从玩家")}},
        {"aimbot_magic_bullet_offset", {{Language::English, "Offset"} ZH("偏移距离")}},
        {"aimbot_hit_ghost", {{Language::English, "Hit Ghost"} ZH("命中残影")}},
        {"aimbot_hit_ghost_duration", {{Language::English, "Duration"} ZH("持续时间")}},
        {"aimbot_hit_ghost_thickness", {{Language::English, "Thickness"} ZH("线条粗细")}},
        {"aimbot_bullet_ray", {{Language::English, "Bullet Ray"} ZH("子弹射线")}},
        {"aimbot_bullet_ray_duration", {{Language::English, "Duration"} ZH("持续时间")}},
        {"aimbot_bullet_ray_thickness", {{Language::English, "Thickness"} ZH("线条粗细")}},
        {"aimbot_target_highlight", {{Language::English, "Highlight Target"} ZH("高亮锁定目标")}},
        {"aimbot_target_marker", {{Language::English, "Show Marker"} ZH("显示标记")}},
        {"aimbot_hit_point_marker", {{Language::English, "Hit Point Marker (X)"} ZH("预期命中点标记 (X)")}},
        {"aimbot_hit_point_weakspot", {{Language::English, "Weakspot"} ZH("弱点")}},
        {"aimbot_hit_point_normal", {{Language::English, "Normal"} ZH("普通")}},
        {"aimbot_hit_point_armor", {{Language::English, "Armor"} ZH("护甲")}},
        {"aimbot_hit_point_size", {{Language::English, "Size"} ZH("大小")}},
        {"aimbot_hit_point_thickness", {{Language::English, "Thickness"} ZH("线条粗细")}},
        {"aimbot_visible_only", {{Language::English, "Visible Only"} ZH("仅可见目标")}},
        {"aimbot_aim_at_armor", {{Language::English, "Aim At Armor"} ZH("瞄准护甲")}},
        {"aimbot_aim_distance", {{Language::English, "Aim Distance"} ZH("自瞄距离")}},
        {"aimbot_smoothing", {{Language::English, "Smoothing"} ZH("平滑度")}},
        {"aimbot_render_fov", {{Language::English, "Render FOV"} ZH("显示视野")}},
        {"aimbot_aim_priority", {{Language::English, "Aim Priority"} ZH("瞄准优先级")}},
        {"aimbot_priority_health", {{Language::English, "Health"} ZH("生命值")}},
        {"aimbot_priority_distance", {{Language::English, "Distance"} ZH("距离")}},
        {"aimbot_priority_fov", {{Language::English, "FOV"} ZH("视野")}},
        {"player_full_bright", {{Language::English, "Full Bright"} ZH("全亮")}},
        {"player_full_bright_range", {{Language::English, "Range"} ZH("范围")}},
        {"player_full_bright_intensity", {{Language::English, "Intensity"} ZH("强度")}},
        {"player_full_bright_angle", {{Language::English, "Angle"} ZH("角度")}},
        {"player_full_bright_color", {{Language::English, "Color"} ZH("颜色")}},
        {"player_damage_multipliers", {{Language::English, "Damage Multipliers"} ZH("伤害倍率")}},
        {"player_damage_enemy", {{Language::English, "Enemy Damage"} ZH("对敌伤害")}},
        {"player_damage_received_self", {{Language::English, "Received (Self)"} ZH("受到伤害(自身)")}},
        {"player_damage_received_team", {{Language::English, "Received (Team/Bot)"} ZH("受到伤害(队友/机器人)")}},
        {"player_force_weakspot", {{Language::English, "Force Weakspot"} ZH("强制弱点")}},
        {"player_turret_damage", {{Language::English, "Turret Damage"} ZH("炮台伤害")}},
        {"player_turret_local_only", {{Language::English, "My Turrets Only"} ZH("仅自己的炮台")}},
        {"misc_toggle_menu_key", {{Language::English, "Toggle Menu Key"} ZH("菜单开关键")}},
        {"misc_unload_menu", {{Language::English, "Unload Menu"} ZH("卸载菜单")}},
        {"misc_key", {{Language::English, "Key"} ZH("按键")}},
        {"misc_watermark", {{Language::English, "Watermark"} ZH("水印")}},
        {"misc_location", {{Language::English, "Location"} ZH("位置")}},
        {"misc_spawn_enemy", {{Language::English, "Spawn Enemy"} ZH("生成敌人")}},
        {"misc_language", {{Language::English, "Language"} ZH("语言")}},
        {"config_save", {{Language::English, "Save"} ZH("保存")}},
        {"config_load", {{Language::English, "Load"} ZH("加载")}},
        {"config_current_save", {{Language::English, "Current save"} ZH("当前存档")}},
        {"config_unsaved", {{Language::English, "(unsaved changes)"} ZH("（有未保存的更改）")}},
        {"config_saves", {{Language::English, "Saves"} ZH("存档列表")}},
        {"config_default_save", {{Language::English, "Default"} ZH("默认")}},
        {"config_new", {{Language::English, "New"} ZH("新建")}},
        {"config_create", {{Language::English, "Create"} ZH("创建")}},
        {"config_title_new", {{Language::English, "New save"} ZH("新建存档")}},
        {"config_title_duplicate", {{Language::English, "Duplicate save"} ZH("复制存档")}},
        {"config_title_rename", {{Language::English, "Rename save"} ZH("重命名存档")}},
        {"config_title_delete", {{Language::English, "Delete save"} ZH("删除存档")}},
        {"config_title_unsaved", {{Language::English, "Unsaved changes"} ZH("未保存的更改")}},
        {"config_rename", {{Language::English, "Rename"} ZH("重命名")}},
        {"config_duplicate", {{Language::English, "Duplicate"} ZH("复制")}},
        {"config_delete", {{Language::English, "Delete"} ZH("删除")}},
        {"config_cancel", {{Language::English, "Cancel"} ZH("取消")}},
        {"config_cycle_key", {{Language::English, "Next Save Key"} ZH("切换存档键")}},
        {"config_name", {{Language::English, "Name"} ZH("名称")}},
        {"config_name_invalid", {{Language::English, "This can't be used as a file name."} ZH("该名称不能用作文件名。")}},
        {"config_name_taken", {{Language::English, "There is already a save with this name."} ZH("已存在同名存档。")}},
        {"config_new_from_current", {{Language::English, "Start with the current settings"} ZH("使用当前设置")}},
        {"config_new_from_defaults", {{Language::English, "Start with the default settings"} ZH("使用默认设置")}},
        {"config_new_loses_changes", {{Language::English, "The unsaved changes to {0} will be lost."} ZH("{0} 中未保存的更改将会丢失。")}},
        {"config_confirm_delete", {{Language::English, "Delete {0}? This can't be undone."} ZH("删除 {0}？此操作无法撤销。")}},
        {"config_confirm_delete_active", {{Language::English, "The Default save will be loaded."} ZH("将会加载默认存档。")}},
        {"config_confirm_switch", {{Language::English, "Save the changes to {0} before switching to {1}?"} ZH("切换到 {1} 之前，是否保存对 {0} 的更改？")}},
        {"config_save_and_switch", {{Language::English, "Save and Switch"} ZH("保存并切换")}},
        {"config_switch_without_saving", {{Language::English, "Switch Without Saving"} ZH("不保存直接切换")}},
        {"config_confirm_reload", {{Language::English, "Discard the unsaved changes to {0} and load it again?"} ZH("放弃对 {0} 未保存的更改并重新加载？")}},
        {"config_discard", {{Language::English, "Discard Changes"} ZH("放弃更改")}},
        {"notice_ok", {{Language::English, "OK"} ZH("确定")}},
        {"notice_restore", {{Language::English, "Restore backup"} ZH("恢复备份")}},
        {"notice_updated", {{Language::English, "Your settings were updated to a new format. A backup of your old settings was saved to {0}."} ZH("您的设置已更新为新格式。旧设置的备份已保存到 {0}。")}},
        {"notice_update_failed", {{Language::English, "Your settings couldn't be updated. Your original settings file was not changed. See GTFOHax.log for details."} ZH("无法更新您的设置。原设置文件未被更改。详情请查看 GTFOHax.log。")}},
        {"notice_restored", {{Language::English, "Your old settings were put back. Use them with an older version of the mod: this version will update them again the next time it loads them."} ZH("旧设置已恢复。请在旧版本中使用：本版本下次加载时会再次更新它们。")}},
        {"notice_restore_failed", {{Language::English, "The backup {0} couldn't be restored. See GTFOHax.log for details."} ZH("无法恢复备份 {0}。详情请查看 GTFOHax.log。")}},
        {"notice_save_newer", {{Language::English, "The save {0} was made by a newer version of the mod, so this version can't load or overwrite it."} ZH("存档 {0} 由更新版本创建，本版本无法加载或覆盖它。")}},
        {"notice_save_damaged", {{Language::English, "The save {0} couldn't be read. The file was not changed. See GTFOHax.log for details."} ZH("无法读取存档 {0}。文件未被更改。详情请查看 GTFOHax.log。")}},
        {"notice_save_partly_damaged", {{Language::English, "Some settings in the save {0} couldn't be read, so their defaults are used. The file was not changed. See GTFOHax.log for details."} ZH("存档 {0} 中的部分设置无法读取，已使用默认值。文件未被更改。详情请查看 GTFOHax.log。")}},
        {"notice_save_missing", {{Language::English, "The save {0} doesn't exist anymore."} ZH("存档 {0} 已不存在。")}},
        {"notice_save_failed", {{Language::English, "The save {0} couldn't be written. See GTFOHax.log for details."} ZH("无法写入存档 {0}。详情请查看 GTFOHax.log。")}},
        {"notice_shared_failed", {{Language::English, "The menu keys and the last used save couldn't be saved. See GTFOHax.log for details."} ZH("无法保存菜单按键和上次使用的存档。详情请查看 GTFOHax.log。")}},
        {"notice_rename_failed", {{Language::English, "The save {0} couldn't be renamed. See GTFOHax.log for details."} ZH("无法重命名存档 {0}。详情请查看 GTFOHax.log。")}},
        {"notice_delete_failed", {{Language::English, "The save {0} couldn't be deleted. See GTFOHax.log for details."} ZH("无法删除存档 {0}。详情请查看 GTFOHax.log。")}},
        {"toast_save_loaded", {{Language::English, "Save: {0}"} ZH("存档：{0}")}},
        {"toast_unsaved_changes", {{Language::English, "{0} has unsaved changes.\nPress {1} again to switch without saving."} ZH("{0} 有未保存的更改。\n再按一次 {1} 将不保存直接切换。")}},
        {"toast_no_other_saves", {{Language::English, "There is no other save to switch to."} ZH("没有其他可切换的存档。")}},
        {"corner_top_left", {{Language::English, "Top-Left"} ZH("左上")}},
        {"corner_top_right", {{Language::English, "Top-Right"} ZH("右上")}},
        {"corner_bottom_left", {{Language::English, "Bottom-Left"} ZH("左下")}},
        {"corner_bottom_right", {{Language::English, "Bottom-Right"} ZH("右下")}},
        {"ingame_weakling", {{Language::English, "Weakling"} ZH("弱小型")}},
        {"ingame_standard", {{Language::English, "Standard"} ZH("标准型")}},
        {"ingame_special", {{Language::English, "Special"} ZH("特殊型")}},
        {"ingame_miniboss", {{Language::English, "MiniBoss"} ZH("小头目")}},
        {"ingame_boss", {{Language::English, "Boss"} ZH("头目")}},
        {"ingame_hp", {{Language::English, "HP"} ZH("生命")}},
        {"ingame_password", {{Language::English, "Password"} ZH("密码")}},
    };

    void Initialize() {
        currentLanguage = Language::English;
    }

    void InitializeAfterFontLoad(bool chineseFontAvailable) {
#if ENABLE_CHINESE
        if (chineseFontAvailable) {
            LANGID langId = GetUserDefaultUILanguage();
            WORD primaryLang = PRIMARYLANGID(langId);
            if (primaryLang == LANG_CHINESE) {
                currentLanguage = Language::Chinese;
            }
        }
#endif
    }

    Language GetCurrentLanguage() {
        return currentLanguage;
    }

    void SetLanguage(Language lang) {
        currentLanguage = lang;
    }

    const char* T(const char* key) {
        auto it = translations.find(key);
        if (it != translations.end()) {
            auto langIt = it->second.find(currentLanguage);
            if (langIt != it->second.end()) {
                return langIt->second.c_str();
            }
        }
        return key;
    }
}
