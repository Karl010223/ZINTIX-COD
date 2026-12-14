// ConfigIO: alle zx:: Settings speichern und laden.
#pragma once
#include "ConfigFile.h"
#include "../UI/zintix_menu.h"

namespace config {

inline void save_all() {
    begin_save();
    if (!g_fp) return;

    // Sprache
    save_int("lang", zx::g_lang);

    // Sensitivitaet
    save_float("game_sens", zx::f_game_sens);
    save_float("game_ads_mult", zx::f_game_ads_mult);

    // Aimbot
    save_bool("aimbot", zx::b_aimbot);
    save_int("aimkey", zx::i_aimkey);
    save_int("aim_fov", zx::i_aim_fov);
    save_bool("draw_fov", zx::b_draw_fov);
    save_int("smooth_mode", zx::i_smooth_mode);
    save_int("aimspeed", zx::i_aimspeed);
    save_int("smooth", zx::i_smooth);
    save_bool("predict", zx::b_predict);
    save_int("rcs", zx::i_rcs);
    save_int("priority", zx::i_priority);
    save_bool("bone_head", zx::b_bones[0]);
    save_bool("bone_neck", zx::b_bones[1]);
    save_bool("bone_chest", zx::b_bones[2]);
    save_bool("bone_pelvis", zx::b_bones[3]);
    save_int("maxdist", zx::i_maxdist);
    save_bool("vischeck", zx::b_vischeck);
    save_bool("ignore_team", zx::b_ignore_team);
    save_int("active_weapon", zx::i_active_weapon);

    // Waffen-Profile
    for (int w = 0; w < zx::WC_COUNT; w++) {
        char k[32];
        snprintf(k, sizeof(k), "wp%d_smooth", w);    save_int(k, zx::weapon_profiles[w].smooth);
        snprintf(k, sizeof(k), "wp%d_reaction", w);   save_int(k, zx::weapon_profiles[w].reaction);
        snprintf(k, sizeof(k), "wp%d_predict", w);    save_float(k, zx::weapon_profiles[w].predict);
        snprintf(k, sizeof(k), "wp%d_rcs", w);        save_int(k, zx::weapon_profiles[w].rcs);
        snprintf(k, sizeof(k), "wp%d_speed", w);      save_int(k, zx::weapon_profiles[w].speed);
    }

    // ESP
    save_bool("esp", zx::b_esp);
    save_bool("esp_box", zx::b_esp_box);
    save_col("esp_box_col", zx::b_esp_box_col);
    save_bool("esp_skel", zx::b_esp_skel);
    save_col("esp_skel_col", zx::b_esp_skel_col);
    save_bool("esp_name", zx::b_esp_name);
    save_col("esp_name_col", zx::b_esp_name_col);
    save_bool("esp_dist", zx::b_esp_dist);
    save_col("esp_dist_col", zx::b_esp_dist_col);
    save_bool("esp_health", zx::b_esp_health);
    save_col("esp_health_col", zx::b_esp_health_col);
    save_bool("esp_snap", zx::b_esp_snap);
    save_col("esp_snap_col", zx::b_esp_snap_col);
    save_bool("esp_weapon", zx::b_esp_weapon);
    save_col("esp_weapon_col", zx::b_esp_weapon_col);
    save_bool("esp_plates", zx::b_esp_plates);
    save_col("esp_plates_col", zx::b_esp_plates_col);
    save_int("box_style", zx::i_box_style);
    save_col("col_visible", zx::col_visible);
    save_col("col_hidden", zx::col_hidden);
    save_col("col_team", zx::col_team);
    save_int("espdist", zx::i_espdist);
    save_float("esp_thick", zx::f_esp_thick);
    save_float("skel_thick", zx::f_skel_thick);
    save_float("name_ox", zx::f_name_ox);
    save_float("name_oy", zx::f_name_oy);
    save_float("dist_ox", zx::f_dist_ox);
    save_float("dist_oy", zx::f_dist_oy);
    save_float("weapon_ox", zx::f_weapon_ox);
    save_float("weapon_oy", zx::f_weapon_oy);
    save_float("health_ox", zx::f_health_ox);
    save_float("health_oy", zx::f_health_oy);
    save_bool("head_dot", zx::b_esp_head_dot);

    // Radar
    save_bool("radar", zx::b_radar);
    save_int("radar_size", zx::i_radar_size);
    save_float("radar_zoom", zx::f_radar_zoom);

    // World ESP + Loot-Filter
    save_bool("world", zx::b_world);
    save_int("world_dist", zx::i_world_dist);
    save_int("loot_rarity", zx::i_loot_rarity);
    save_bool("loot_weapons_only", zx::b_loot_weapons_only);
    save_bool("world_names", zx::b_world_names);
    save_bool("world_dist_label", zx::b_world_dist);
    save_int("world_font", zx::i_world_font);
    save_bool("w_crates", zx::b_w_crates);
    save_col("w_crates_col", zx::b_w_crates_col);
    save_bool("w_weapons", zx::b_w_weapons);
    save_col("w_weapons_col", zx::b_w_weapons_col);
    save_bool("w_ammo", zx::b_w_ammo);
    save_col("w_ammo_col", zx::b_w_ammo_col);
    save_bool("w_plates", zx::b_w_plates);
    save_col("w_plates_col", zx::b_w_plates_col);
    save_bool("w_cash", zx::b_w_cash);
    save_col("w_cash_col", zx::b_w_cash_col);
    save_bool("w_killstreaks", zx::b_w_killstreaks);
    save_col("w_killstreaks_col", zx::b_w_killstreaks_col);
    save_bool("w_selfrevive", zx::b_w_selfrevive);
    save_col("w_selfrevive_col", zx::b_w_selfrevive_col);
    save_bool("w_gasmask", zx::b_w_gasmask);
    save_col("w_gasmask_col", zx::b_w_gasmask_col);
    save_bool("w_buystation", zx::b_w_buystation);
    save_col("w_buystation_col", zx::b_w_buystation_col);
    save_bool("w_vehicles", zx::b_w_vehicles);
    save_col("w_vehicles_col", zx::b_w_vehicles_col);
    save_bool("w_supply", zx::b_w_supply);
    save_col("w_supply_col", zx::b_w_supply_col);
    save_bool("w_zone", zx::b_w_zone);
    save_col("w_zone_col", zx::b_w_zone_col);
    save_bool("w_traps", zx::b_w_traps);
    save_col("w_traps_col", zx::b_w_traps_col);
    save_bool("w_contracts", zx::b_w_contracts);
    save_col("w_contracts_col", zx::b_w_contracts_col);

    // Misc
    save_bool("watermark", zx::b_watermark);
    save_bool("show_fps", zx::b_show_fps);
    save_col("col_accent", zx::col_accent);

    // Aim device
    save_int("aimdev", zx::i_aimdev);
    save_str("aimdev_port", zx::s_aimdev_port);
    save_int("aimdev_baud", zx::i_aimdev_baud);
    save_float("makcu_strength", zx::f_makcu_strength);

    // DMA
    save_int("dma_device", zx::i_dma_device);
    save_bool("dma_autoreconnect", zx::b_dma_autoreconnect);
    save_int("dma_retry", zx::i_dma_retry);
    save_int("dma_rate", zx::i_dma_rate);
    save_int("overlay_monitor", zx::i_overlay_monitor);
    save_int("overlay_mode", zx::i_overlay_mode);
    save_int("fps", zx::i_fps);
    save_bool("vsync", zx::b_vsync);
    save_bool("streamproof", zx::b_overlay_streamproof);

    end_save();
}

inline void load_all() {
    if (!load()) return;

    // Sprache
    load_int("lang", zx::g_lang);

    // Aimbot
    // Sensitivitaet
    load_float("game_sens", zx::f_game_sens);
    load_float("game_ads_mult", zx::f_game_ads_mult);
    zx::calc_sens_factor();

    load_bool("aimbot", zx::b_aimbot);
    load_int("aimkey", zx::i_aimkey);
    load_int("aim_fov", zx::i_aim_fov);
    load_bool("draw_fov", zx::b_draw_fov);
    load_int("smooth_mode", zx::i_smooth_mode);
    load_int("aimspeed", zx::i_aimspeed);
    load_int("smooth", zx::i_smooth);
    load_bool("predict", zx::b_predict);
    load_int("rcs", zx::i_rcs);
    load_int("priority", zx::i_priority);
    load_bool("bone_head", zx::b_bones[0]);
    load_bool("bone_neck", zx::b_bones[1]);
    load_bool("bone_chest", zx::b_bones[2]);
    load_bool("bone_pelvis", zx::b_bones[3]);
    load_int("maxdist", zx::i_maxdist);
    load_bool("vischeck", zx::b_vischeck);
    load_bool("ignore_team", zx::b_ignore_team);
    load_int("active_weapon", zx::i_active_weapon);
    if (zx::i_active_weapon < 0 || zx::i_active_weapon >= zx::WC_COUNT) zx::i_active_weapon = 0;

    // Waffen-Profile
    for (int w = 0; w < zx::WC_COUNT; w++) {
        char k[32];
        snprintf(k, sizeof(k), "wp%d_smooth", w);    load_int(k, zx::weapon_profiles[w].smooth);
        snprintf(k, sizeof(k), "wp%d_reaction", w);   load_int(k, zx::weapon_profiles[w].reaction);
        snprintf(k, sizeof(k), "wp%d_predict", w);    load_float(k, zx::weapon_profiles[w].predict);
        snprintf(k, sizeof(k), "wp%d_rcs", w);        load_int(k, zx::weapon_profiles[w].rcs);
        snprintf(k, sizeof(k), "wp%d_speed", w);      load_int(k, zx::weapon_profiles[w].speed);
    }

    // ESP
    load_bool("esp", zx::b_esp);
    load_bool("esp_box", zx::b_esp_box);
    load_col("esp_box_col", zx::b_esp_box_col);
    load_bool("esp_skel", zx::b_esp_skel);
    load_col("esp_skel_col", zx::b_esp_skel_col);
    load_bool("esp_name", zx::b_esp_name);
    load_col("esp_name_col", zx::b_esp_name_col);
    load_bool("esp_dist", zx::b_esp_dist);
    load_col("esp_dist_col", zx::b_esp_dist_col);
    load_bool("esp_health", zx::b_esp_health);
    load_col("esp_health_col", zx::b_esp_health_col);
    load_bool("esp_snap", zx::b_esp_snap);
    load_col("esp_snap_col", zx::b_esp_snap_col);
    load_bool("esp_weapon", zx::b_esp_weapon);
    load_col("esp_weapon_col", zx::b_esp_weapon_col);
    load_bool("esp_plates", zx::b_esp_plates);
    load_col("esp_plates_col", zx::b_esp_plates_col);
    load_int("box_style", zx::i_box_style);
    load_col("col_visible", zx::col_visible);
    load_col("col_hidden", zx::col_hidden);
    load_col("col_team", zx::col_team);
    load_int("espdist", zx::i_espdist);
    load_float("esp_thick", zx::f_esp_thick);
    load_float("skel_thick", zx::f_skel_thick);
    load_float("name_ox", zx::f_name_ox);
    load_float("name_oy", zx::f_name_oy);
    load_float("dist_ox", zx::f_dist_ox);
    load_float("dist_oy", zx::f_dist_oy);
    load_float("weapon_ox", zx::f_weapon_ox);
    load_float("weapon_oy", zx::f_weapon_oy);
    load_float("health_ox", zx::f_health_ox);
    load_float("health_oy", zx::f_health_oy);
    load_bool("head_dot", zx::b_esp_head_dot);

    // Radar
    load_bool("radar", zx::b_radar);
    load_int("radar_size", zx::i_radar_size);
    load_float("radar_zoom", zx::f_radar_zoom);

    // World ESP
    load_bool("world", zx::b_world);
    load_int("world_dist", zx::i_world_dist);
    load_int("loot_rarity", zx::i_loot_rarity);
    load_bool("loot_weapons_only", zx::b_loot_weapons_only);
    load_bool("world_names", zx::b_world_names);
    load_bool("world_dist_label", zx::b_world_dist);
    load_int("world_font", zx::i_world_font);
    load_bool("w_crates", zx::b_w_crates);
    load_col("w_crates_col", zx::b_w_crates_col);
    load_bool("w_weapons", zx::b_w_weapons);
    load_col("w_weapons_col", zx::b_w_weapons_col);
    load_bool("w_ammo", zx::b_w_ammo);
    load_col("w_ammo_col", zx::b_w_ammo_col);
    load_bool("w_plates", zx::b_w_plates);
    load_col("w_plates_col", zx::b_w_plates_col);
    load_bool("w_cash", zx::b_w_cash);
    load_col("w_cash_col", zx::b_w_cash_col);
    load_bool("w_killstreaks", zx::b_w_killstreaks);
    load_col("w_killstreaks_col", zx::b_w_killstreaks_col);
    load_bool("w_selfrevive", zx::b_w_selfrevive);
    load_col("w_selfrevive_col", zx::b_w_selfrevive_col);
    load_bool("w_gasmask", zx::b_w_gasmask);
    load_col("w_gasmask_col", zx::b_w_gasmask_col);
    load_bool("w_buystation", zx::b_w_buystation);
    load_col("w_buystation_col", zx::b_w_buystation_col);
    load_bool("w_vehicles", zx::b_w_vehicles);
    load_col("w_vehicles_col", zx::b_w_vehicles_col);
    load_bool("w_supply", zx::b_w_supply);
    load_col("w_supply_col", zx::b_w_supply_col);
    load_bool("w_zone", zx::b_w_zone);
    load_col("w_zone_col", zx::b_w_zone_col);
    load_bool("w_traps", zx::b_w_traps);
    load_col("w_traps_col", zx::b_w_traps_col);
    load_bool("w_contracts", zx::b_w_contracts);
    load_col("w_contracts_col", zx::b_w_contracts_col);

    // Misc
    load_bool("watermark", zx::b_watermark);
    load_bool("show_fps", zx::b_show_fps);
    load_col("col_accent", zx::col_accent);

    // Aim device
    load_int("aimdev", zx::i_aimdev);
    load_str("aimdev_port", zx::s_aimdev_port, sizeof(zx::s_aimdev_port));
    load_int("aimdev_baud", zx::i_aimdev_baud);
    load_float("makcu_strength", zx::f_makcu_strength);

    // DMA
    load_int("dma_device", zx::i_dma_device);
    load_bool("dma_autoreconnect", zx::b_dma_autoreconnect);
    load_int("dma_retry", zx::i_dma_retry);
    load_int("dma_rate", zx::i_dma_rate);
    load_int("overlay_monitor", zx::i_overlay_monitor);
    load_int("overlay_mode", zx::i_overlay_mode);
    load_int("fps", zx::i_fps);
    load_bool("vsync", zx::b_vsync);
    load_bool("streamproof", zx::b_overlay_streamproof);
}

} // namespace config
