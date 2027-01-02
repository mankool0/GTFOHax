#include "i18n.h"
#include <windows.h>

#if ENABLE_CHINESE
#define ZH(s) , {Language::Chinese, (s)}
#else
#define ZH(s)
#endif

namespace I18N {
    static Language currentLanguage = Language::English;
    std::string chosenLanguage;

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
        {"player_infinite_stamina", {{Language::English, "Infinite Stamina"} ZH("无限体力")}},
        {"player_gluegun_no_cooldown", {{Language::English, "Gluegun No Cooldown"} ZH("胶枪无冷却")}},
        {"player_instant_hack", {{Language::English, "Instant Hack"} ZH("瞬间破解")}},
        {"player_instant_interact", {{Language::English, "Instant Interactions"} ZH("瞬间交互")}},
        {"player_instant_scan", {{Language::English, "Instant Scan"} ZH("瞬间扫描")}},
        {"player_solo_scan", {{Language::English, "Solo Scan"} ZH("单人扫描")}},
        {"player_auto_scan", {{Language::English, "Auto Scan"} ZH("自动扫描")}},
        {"player_show_codes", {{Language::English, "Show Codes"} ZH("显示验证码")}},
        {"player_full_auto", {{Language::English, "Full Auto"} ZH("全自动射击")}},
        {"player_instant_melee_charge", {{Language::English, "Instant Melee Charge"} ZH("近战瞬间蓄力")}},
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
        {"esp_healthbar_text", {{Language::English, "Healthbar Number"} ZH("血条数字")}},
        {"esp_healthbar_full_text", {{Language::English, "Number at Full HP"} ZH("满血时显示数字")}},
        {"esp_bar_thickness", {{Language::English, "Healthbar Thickness"} ZH("血条厚度")}},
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
        {"esp_show", {{Language::English, "Show"} ZH("显示")}},
        {"esp_texts", {{Language::English, "Texts"} ZH("文字")}},
        {"esp_colors_and_lines", {{Language::English, "Colors and Lines"} ZH("颜色与线条")}},
        {"esp_item_search", {{Language::English, "Search items"} ZH("搜索物品")}},
        {"esp_items_enable", {{Language::English, "Enable all"} ZH("全部启用")}},
        {"esp_items_disable", {{Language::English, "Disable all"} ZH("全部禁用")}},
        {"esp_items_enable_found", {{Language::English, "Enable shown"} ZH("启用筛选结果")}},
        {"esp_items_disable_found", {{Language::English, "Disable shown"} ZH("禁用筛选结果")}},
        {"esp_items_none", {{Language::English, "No items found"} ZH("未找到物品")}},
        {"esp_reveal_key", {{Language::English, "Hold to show everything"} ZH("按住显示全部")}},
        {"esp_reveal_help", {{Language::English, "While you hold it, enemies and items are shown at any distance, and nothing is dimmed, hidden or only a dot. What you turned off stays off."} ZH("按住时显示任意距离的敌人和物品，并且不会变暗、隐藏或仅显示为圆点。已关闭的项目仍不显示。")}},
        {"esp_text_size", {{Language::English, "Text Size"} ZH("文字大小")}},
        {"esp_item_dots", {{Language::English, "Far items as dots"} ZH("远处物品显示为圆点")}},
        {"esp_item_dots_help", {{Language::English, "Items farther away than this are only dots. Aim at one to see its name."} ZH("超过此距离的物品只显示圆点。瞄准即可查看名称。")}},
        {"esp_always_named", {{Language::English, "Always Named"} ZH("始终显示名称")}},
        {"esp_always_named_help", {{Language::English, "Shown with its name at any distance, even if far items are dots."} ZH("即使远处物品显示为圆点，也始终显示名称。")}},
        {"esp_item_dot_distance", {{Language::English, "from %d m"} ZH("%d 米以外")}},
        {"esp_aim_details", {{Language::English, "Details when aiming"} ZH("瞄准时显示详情")}},
        {"esp_aim_details_help", {{Language::English, "Aim at an enemy to see everything you turned on for it, even if it is too far away for that. The aimbot's target always shows it."} ZH("瞄准敌人时，显示其所有已开启的信息，即使距离过远。自瞄锁定的目标始终显示。")}},
        {"esp_out_of_reach", {{Language::English, "Out of reach"} ZH("无法到达")}},
        {"esp_out_of_reach_help", {{Language::English, "Enemies that can't get to you, because a security door or the door to their zone hasn't been opened yet. Other doors don't count: enemies break them."} ZH("因安全门或其区域的门尚未打开而无法到达你身边的敌人。其他门不算在内，因为敌人会破坏它们。")}},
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
        {"aimbot_fov", {{Language::English, "Aim FOV"} ZH("自瞄范围")}},
        {"aimbot_fov_help", {{Language::English, "Only enemies inside this circle around the crosshair are targeted. The number is how wide it is, in degrees."} ZH("只瞄准准星周围此圆圈内的敌人。数值为圆圈的角度。")}},
        {"aimbot_render_fov", {{Language::English, "Show FOV Circle"} ZH("显示自瞄范围")}},
        {"aimbot_mode", {{Language::English, "Aim Mode"} ZH("瞄准方式")}},
        {"aimbot_mode_help", {{Language::English, "Move Camera turns your view to the target.\nSilent Aim leaves your view alone and redirects your shots.\nMagic Bullet also fires them from right next to the target."} ZH("移动镜头：将你的视角转向目标。\n静默自瞄：视角不变，只改变子弹方向。\n魔法子弹：并从目标旁边发射子弹。")}},
        {"aimbot_mode_camera", {{Language::English, "Move Camera"} ZH("移动镜头")}},
        {"aimbot_on_hold_help", {{Language::English, "Only aims while the key is held, and keeps the same target until you release it, the target dies or it can't be hit."} ZH("仅在按住按键时瞄准，并锁定同一目标，直到松开按键、目标死亡或无法命中。")}},
        {"aimbot_hold_needs_key", {{Language::English, "Set a key, or it never aims."} ZH("请设置按键，否则不会瞄准。")}},
        {"aimbot_smoothing_help", {{Language::English, "How slowly your view turns to the target, always at the same speed. 0 is instant."} ZH("视角转向目标的快慢，转速恒定。0 为瞬间。")}},
        {"aimbot_visible_only_help", {{Language::English, "Only aims at enemies you can see. Turn it off to shoot through walls with Magic Bullet."} ZH("只瞄准看得见的敌人。关闭后可用魔法子弹穿墙射击。")}},
        {"aimbot_target_highlight_help", {{Language::English, "Part of the Enemy ESP, so that has to be on too."} ZH("属于敌人透视，因此也需要开启敌人透视。")}},
        {"aimbot_aim_priority_help", {{Language::English, "Health needs a host who uses this mod. Otherwise the game doesn't tell you how hurt enemies are."} ZH("“生命值”需要房主也使用本模组，否则游戏不会告知敌人的受伤情况。")}},
        {"aimbot_aim_priority", {{Language::English, "Aim Priority"} ZH("瞄准优先级")}},
        {"aimbot_priority_health", {{Language::English, "Health"} ZH("生命值")}},
        {"aimbot_priority_distance", {{Language::English, "Distance"} ZH("距离")}},
        {"aimbot_priority_fov", {{Language::English, "FOV"} ZH("视野")}},
        {"host_tag", {{Language::English, "(Host)"} ZH("(房主)")}},
        {"host_tag_help", {{Language::English, "Only works if you are the host."} ZH("仅当你是房主时有效。")}},
        {"host_tag_not_host", {{Language::English, "You aren't the host, so this does nothing."} ZH("你不是房主，因此无效。")}},
        {"player_godmode_client", {{Language::English, "If you aren't the host, this only protects you from infection."} ZH("如果你不是房主，则只能防止感染。")}},
        {"player_godmode_help", {{Language::English, "You take no damage and get no infection. To protect the others too, set Received (Team/Bot) to 0."} ZH("你不会受到伤害或感染。要同时保护其他人，请将“受到伤害(队友/机器人)”设为 0。")}},
        {"player_infinite_stamina_help", {{Language::English, "You never get tired, so you always sprint and charge melee weapons at full speed."} ZH("你永远不会疲劳，始终以全速冲刺和蓄力近战武器。")}},
        {"player_instant_interact_help", {{Language::English, "Reviving, picking up, opening, inserting and placing things, and using packs, take one press instead of holding the key. Locks have Instant Hack."} ZH("救援、拾取、打开、插入、放置物品以及使用补给包只需按一下，无需按住。锁请使用“瞬间破解”。")}},
        {"player_instant_scan_help", {{Language::English, "A scan finishes as soon as enough players are in it."} ZH("扫描区内人数足够时立即完成扫描。")}},
        {"player_solo_scan_help", {{Language::English, "One player is enough for scans that need the whole team."} ZH("需要全队的扫描只需一名玩家。")}},
        {"player_show_codes_help", {{Language::English, "Shows the code a reactor or uplink is waiting for, and the password of a locked terminal while you use it."} ZH("显示反应堆或上行链路正在等待输入的验证码，以及你正在使用的上锁终端的密码。")}},
        {"codes_reactor", {{Language::English, "Reactor code"} ZH("反应堆验证码")}},
        {"codes_uplink", {{Language::English, "Uplink code"} ZH("上行链路验证码")}},
        {"codes_password", {{Language::English, "Password"} ZH("密码")}},
        {"player_auto_scan_help", {{Language::English, "You count as inside a scan wherever you are. Doesn't change scans that need an object."} ZH("无论身在何处都视为在扫描区内。不影响需要物品的扫描。")}},
        {"player_instant_melee_charge_help", {{Language::English, "A charged melee attack has full power as soon as the charge starts.\nHold the attack button until you hear that it's charged (0.2 seconds), then let go. A short click is still a light attack."} ZH("近战蓄力攻击一开始蓄力就达到最大威力。\n按住攻击键约 0.2 秒，听到蓄力完成的声音后松开即可。短按仍为轻攻击。")}},
        {"player_no_shake_help", {{Language::English, "Your view doesn't shake from damage, melee hits, explosions, the elevator or anything else in the level.\nFor the kick of your weapons, use No Recoil."} ZH("受到伤害、近战命中、爆炸、电梯或关卡中的其他原因都不会再使视角抖动。\n武器的后坐力请使用“无后坐力”。")}},
        {"player_full_bright_help", {{Language::English, "Lights up everything evenly. Only you can see it.\nFog still hides what is behind it, so use No Fog too."} ZH("均匀照亮一切。仅自己可见。\n雾仍会遮挡后面的东西，可同时开启“无雾”。")}},
        {"player_force_weakspot_help", {{Language::English, "Hits anywhere count as hits on the enemy's best weakspot. If it has none, they do 3 times the damage."} ZH("命中任何部位都视为命中敌人的最佳弱点。没有弱点时造成 3 倍伤害。")}},
        {"player_full_bright", {{Language::English, "Full Bright"} ZH("全亮")}},
        {"player_full_bright_intensity", {{Language::English, "Intensity"} ZH("强度")}},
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
        {"misc_fast_menus", {{Language::English, "Skip Menu Animations"} ZH("跳过菜单动画")}},
        {"misc_fast_menus_help", {{Language::English, "The intro, the rundowns with their levels and the lobby show up at once. After an expedition, you can leave right away."} ZH("开场、任务列表及其关卡和大厅立即显示。任务结束后可立即离开。")}},
        {"misc_fast_drop", {{Language::English, "Fast Level Loading"} ZH("快速加载关卡")}},
        {"misc_fast_drop_help", {{Language::English, "You aren't strapped in first, the level loads faster, and the elevator arrives as soon as it's done. The frame rate is lower until then. In a lobby, it still waits until the others have loaded too."} ZH("跳过固定座椅的过程，关卡加载更快，完成后电梯立即到达。加载期间帧数会降低。多人游戏时仍需等待其他玩家加载完成。")}},
        {"menu_style", {{Language::English, "Menu Style"} ZH("菜单外观")}},
        {"menu_theme", {{Language::English, "Theme"} ZH("主题")}},
        {"menu_theme_classic", {{Language::English, "Classic"} ZH("经典")}},
        {"menu_theme_gray", {{Language::English, "Gray"} ZH("灰色")}},
        {"menu_theme_light", {{Language::English, "Light"} ZH("浅色")}},
        {"menu_theme_custom", {{Language::English, "Custom"} ZH("自定义")}},
        {"menu_color_background", {{Language::English, "Background"} ZH("背景")}},
        {"menu_color_text", {{Language::English, "Text"} ZH("文字")}},
        {"menu_color_accent", {{Language::English, "Buttons"} ZH("按钮")}},
        {"menu_color_fields", {{Language::English, "Fields"} ZH("输入框")}},
        {"menu_color_title", {{Language::English, "Title Bar"} ZH("标题栏")}},
        {"menu_color_tab", {{Language::English, "Open Tab"} ZH("当前标签")}},
        {"menu_size", {{Language::English, "Size"} ZH("大小")}},
        {"menu_rounding", {{Language::English, "Rounded Corners"} ZH("圆角")}},
        {"menu_style_reset", {{Language::English, "Reset Style"} ZH("重置外观")}},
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
        {"toast_on", {{Language::English, "{0}: On"} ZH("{0}：开")}},
        {"toast_off", {{Language::English, "{0}: Off"} ZH("{0}：关")}},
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
            const bool chinese = chosenLanguage.empty() ? PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE
                : chosenLanguage == "Chinese";
            currentLanguage = chinese ? Language::Chinese : Language::English;
        }
#endif
    }

    Language GetCurrentLanguage() {
        return currentLanguage;
    }

    void SetLanguage(Language lang) {
        currentLanguage = lang;
        chosenLanguage = lang == Language::English ? "English" : "Chinese";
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
