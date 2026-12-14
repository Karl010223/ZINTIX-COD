// CloudConfig: Config teilen und laden per Share-ID.
// API: zintixdma.com/api/config/save, /load, /top
#pragma once
#include <Windows.h>
#include <winhttp.h>
#include <cstdio>
#include <cstring>
#include "../UI/zintix_menu.h"
#include "ConfigFile.h"
#pragma comment(lib, "winhttp.lib")

namespace cloudcfg {

// HTTP POST/GET helper (blocking, fuer Background-Thread)
inline bool http_post(const wchar_t* path, const char* body, char* resp, int resp_max) {
    HINTERNET ses = WinHttpOpen(L"ZintixCOD/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!ses) return false;
    HINTERNET con = WinHttpConnect(ses, L"zintixdma.com", 443, 0);
    if (!con) { WinHttpCloseHandle(ses); return false; }
    HINTERNET req = WinHttpOpenRequest(con, L"POST", path, nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE);
    if (!req) { WinHttpCloseHandle(con); WinHttpCloseHandle(ses); return false; }
    const wchar_t* hdrs = L"Content-Type: application/json\r\n";
    BOOL ok = WinHttpSendRequest(req, hdrs, -1, (void*)body, (DWORD)strlen(body), (DWORD)strlen(body), 0);
    if (!ok || !WinHttpReceiveResponse(req, nullptr)) { WinHttpCloseHandle(req); WinHttpCloseHandle(con); WinHttpCloseHandle(ses); return false; }
    DWORD rd = 0;
    WinHttpReadData(req, resp, (DWORD)(resp_max - 1), &rd);
    resp[rd] = '\0';
    WinHttpCloseHandle(req); WinHttpCloseHandle(con); WinHttpCloseHandle(ses);
    return rd > 0;
}

inline bool http_get(const wchar_t* path, char* resp, int resp_max) {
    HINTERNET ses = WinHttpOpen(L"ZintixCOD/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!ses) return false;
    HINTERNET con = WinHttpConnect(ses, L"zintixdma.com", 443, 0);
    if (!con) { WinHttpCloseHandle(ses); return false; }
    HINTERNET req = WinHttpOpenRequest(con, L"GET", path, nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE);
    if (!req) { WinHttpCloseHandle(con); WinHttpCloseHandle(ses); return false; }
    BOOL ok = WinHttpSendRequest(req, nullptr, 0, nullptr, 0, 0, 0);
    if (!ok || !WinHttpReceiveResponse(req, nullptr)) { WinHttpCloseHandle(req); WinHttpCloseHandle(con); WinHttpCloseHandle(ses); return false; }
    DWORD rd = 0;
    WinHttpReadData(req, resp, (DWORD)(resp_max - 1), &rd);
    resp[rd] = '\0';
    WinHttpCloseHandle(req); WinHttpCloseHandle(con); WinHttpCloseHandle(ses);
    return rd > 0;
}

// Config als JSON String bauen (alle relevanten Settings)
inline void build_settings_json(char* buf, int maxlen) {
    snprintf(buf, maxlen,
        "{\"aim_fov\":%d,\"smooth\":%d,\"speed\":%d,\"rcs\":%d,"
        "\"predict\":%.1f,\"reaction\":%d,"
        "\"priority\":%d,\"bone_head\":%d,\"bone_neck\":%d,\"bone_chest\":%d,\"bone_pelvis\":%d,"
        "\"esp_box\":%d,\"esp_skel\":%d,\"esp_name\":%d,\"esp_dist\":%d,\"esp_health\":%d,"
        "\"box_style\":%d,\"esp_thick\":%.1f,\"skel_thick\":%.1f,"
        "\"radar\":%d,\"radar_zoom\":%.1f,"
        "\"game_sens\":%.1f,\"ads_mult\":%.2f,"
        "\"loot_rarity\":%d,\"weapons_only\":%d,"
        "\"wp_ar\":{\"s\":%d,\"r\":%d,\"p\":%.1f,\"c\":%d,\"sp\":%d},"
        "\"wp_smg\":{\"s\":%d,\"r\":%d,\"p\":%.1f,\"c\":%d,\"sp\":%d},"
        "\"wp_lmg\":{\"s\":%d,\"r\":%d,\"p\":%.1f,\"c\":%d,\"sp\":%d},"
        "\"wp_sniper\":{\"s\":%d,\"r\":%d,\"p\":%.1f,\"c\":%d,\"sp\":%d},"
        "\"wp_shotgun\":{\"s\":%d,\"r\":%d,\"p\":%.1f,\"c\":%d,\"sp\":%d},"
        "\"wp_pistol\":{\"s\":%d,\"r\":%d,\"p\":%.1f,\"c\":%d,\"sp\":%d},"
        "\"name_ox\":%.3f,\"name_oy\":%.3f,\"dist_ox\":%.3f,\"dist_oy\":%.3f,"
        "\"weapon_ox\":%.3f,\"weapon_oy\":%.3f,\"health_ox\":%.3f,\"health_oy\":%.3f,"
        "\"head_dot\":%d}",
        zx::i_aim_fov, zx::i_smooth, zx::i_aimspeed, zx::i_rcs,
        zx::active_wp().predict, zx::active_wp().reaction,
        zx::i_priority, zx::b_bones[0], zx::b_bones[1], zx::b_bones[2], zx::b_bones[3],
        zx::b_esp_box, zx::b_esp_skel, zx::b_esp_name, zx::b_esp_dist, zx::b_esp_health,
        zx::i_box_style, zx::f_esp_thick, zx::f_skel_thick,
        zx::b_radar, zx::f_radar_zoom,
        zx::f_game_sens, zx::f_game_ads_mult,
        zx::i_loot_rarity, zx::b_loot_weapons_only,
        zx::weapon_profiles[0].smooth, zx::weapon_profiles[0].reaction, zx::weapon_profiles[0].predict, zx::weapon_profiles[0].rcs, zx::weapon_profiles[0].speed,
        zx::weapon_profiles[1].smooth, zx::weapon_profiles[1].reaction, zx::weapon_profiles[1].predict, zx::weapon_profiles[1].rcs, zx::weapon_profiles[1].speed,
        zx::weapon_profiles[2].smooth, zx::weapon_profiles[2].reaction, zx::weapon_profiles[2].predict, zx::weapon_profiles[2].rcs, zx::weapon_profiles[2].speed,
        zx::weapon_profiles[3].smooth, zx::weapon_profiles[3].reaction, zx::weapon_profiles[3].predict, zx::weapon_profiles[3].rcs, zx::weapon_profiles[3].speed,
        zx::weapon_profiles[4].smooth, zx::weapon_profiles[4].reaction, zx::weapon_profiles[4].predict, zx::weapon_profiles[4].rcs, zx::weapon_profiles[4].speed,
        zx::weapon_profiles[5].smooth, zx::weapon_profiles[5].reaction, zx::weapon_profiles[5].predict, zx::weapon_profiles[5].rcs, zx::weapon_profiles[5].speed,
        zx::f_name_ox, zx::f_name_oy, zx::f_dist_ox, zx::f_dist_oy,
        zx::f_weapon_ox, zx::f_weapon_oy, zx::f_health_ox, zx::f_health_oy,
        (int)zx::b_esp_head_dot
    );
}

// Config hochladen → Share-ID bekommen
inline void share_config() {
    char settings[3072] = {};
    build_settings_json(settings, sizeof(settings));
    // JSON body mit name + author + settings
    char body[3584];
    // JSON-safe name
    char safe_name[72] = {};
    { int j = 0; for (int i = 0; zx::s_cfgname[i] && j < 70; i++) { if (zx::s_cfgname[i] == '"') safe_name[j++] = '\\'; safe_name[j++] = zx::s_cfgname[i]; } }
    snprintf(body, sizeof(body), "{\"name\":\"%s\",\"author\":\"User\",\"settings\":%s}", safe_name, settings);

    char resp[512] = {};
    if (http_post(L"/api/config/save", body, resp, sizeof(resp))) {
        // Parse ID from {"id":"XXXXXX",...}
        const char* idp = strstr(resp, "\"id\":\"");
        if (idp) {
            idp += 6;
            const char* end = strchr(idp, '"');
            if (end && (end - idp) < 15) {
                memcpy(zx::g_share_id, idp, end - idp);
                zx::g_share_id[end - idp] = '\0';
                printf("[CFG] Config geteilt: %s\n", zx::g_share_id);
            }
        }
    } else {
        snprintf(zx::g_share_id, sizeof(zx::g_share_id), "FEHLER");
    }
    zx::g_share_pending = false;
}

// Mini JSON int/float parser helper
inline int jint(const char* json, const char* key, int def) {
    char search[64]; snprintf(search, sizeof(search), "\"%s\":", key);
    const char* p = strstr(json, search);
    if (!p) return def;
    return atoi(p + strlen(search));
}
inline float jfloat(const char* json, const char* key, float def) {
    char search[64]; snprintf(search, sizeof(search), "\"%s\":", key);
    const char* p = strstr(json, search);
    if (!p) return def;
    return (float)atof(p + strlen(search));
}

// Waffen-Profil aus JSON-Sub-Object laden
inline void load_wp(const char* json, const char* prefix, zx::WeaponProfile& wp) {
    char k[32];
    snprintf(k, sizeof(k), "%s\":{\"s\":", prefix);
    const char* p = strstr(json, k);
    if (!p) return;
    p += strlen(k);
    wp.smooth = atoi(p);
    const char* r = strstr(p, "\"r\":"); if (r) wp.reaction = atoi(r + 4);
    const char* pr = strstr(p, "\"p\":"); if (pr) wp.predict = (float)atof(pr + 4);
    const char* c = strstr(p, "\"c\":"); if (c) wp.rcs = atoi(c + 4);
    const char* sp = strstr(p, "\"sp\":"); if (sp) wp.speed = atoi(sp + 5);
}

// Config per ID laden
inline void load_config(const char* id) {
    wchar_t path[128];
    swprintf(path, 128, L"/api/config/load?id=%hs", id);
    char resp[4096] = {};
    if (!http_get(path, resp, sizeof(resp))) {
        snprintf(zx::g_load_status, sizeof(zx::g_load_status), "Server nicht erreichbar");
        zx::g_load_pending = false;
        return;
    }
    if (strstr(resp, "\"error\"")) {
        snprintf(zx::g_load_status, sizeof(zx::g_load_status), "Config nicht gefunden");
        zx::g_load_pending = false;
        return;
    }

    // Settings parsen und anwenden
    const char* s = strstr(resp, "\"settings\":");
    if (!s) { snprintf(zx::g_load_status, sizeof(zx::g_load_status), "Ungueltige Config"); zx::g_load_pending = false; return; }

    zx::i_aim_fov = jint(s, "aim_fov", zx::i_aim_fov);
    zx::i_priority = jint(s, "priority", zx::i_priority);
    // bones: parse als einzelne Keys statt Array (Array-Parsing mit atoi geht kaputt)
    zx::b_bones[0] = jint(s, "bone_head", zx::b_bones[0]);
    zx::b_bones[1] = jint(s, "bone_neck", zx::b_bones[1]);
    zx::b_bones[2] = jint(s, "bone_chest", zx::b_bones[2]);
    zx::b_bones[3] = jint(s, "bone_pelvis", zx::b_bones[3]);
    zx::b_esp_box = jint(s, "esp_box", zx::b_esp_box);
    zx::b_esp_skel = jint(s, "esp_skel", zx::b_esp_skel);
    zx::b_esp_name = jint(s, "esp_name", zx::b_esp_name);
    zx::b_esp_dist = jint(s, "esp_dist", zx::b_esp_dist);
    zx::b_esp_health = jint(s, "esp_health", zx::b_esp_health);
    zx::i_box_style = jint(s, "box_style", zx::i_box_style);
    zx::f_esp_thick = jfloat(s, "esp_thick", zx::f_esp_thick);
    zx::f_skel_thick = jfloat(s, "skel_thick", zx::f_skel_thick);
    zx::b_radar = jint(s, "radar", zx::b_radar);
    zx::f_radar_zoom = jfloat(s, "radar_zoom", zx::f_radar_zoom);
    zx::f_game_sens = jfloat(s, "game_sens", zx::f_game_sens);
    zx::f_game_ads_mult = jfloat(s, "ads_mult", zx::f_game_ads_mult);
    zx::calc_sens_factor();
    zx::i_loot_rarity = jint(s, "loot_rarity", zx::i_loot_rarity);
    zx::b_loot_weapons_only = jint(s, "weapons_only", zx::b_loot_weapons_only);
    // ESP layout offsets (drag-drop positions)
    zx::f_name_ox = jfloat(s, "name_ox", zx::f_name_ox);
    zx::f_name_oy = jfloat(s, "name_oy", zx::f_name_oy);
    zx::f_dist_ox = jfloat(s, "dist_ox", zx::f_dist_ox);
    zx::f_dist_oy = jfloat(s, "dist_oy", zx::f_dist_oy);
    zx::f_weapon_ox = jfloat(s, "weapon_ox", zx::f_weapon_ox);
    zx::f_weapon_oy = jfloat(s, "weapon_oy", zx::f_weapon_oy);
    zx::f_health_ox = jfloat(s, "health_ox", zx::f_health_ox);
    zx::f_health_oy = jfloat(s, "health_oy", zx::f_health_oy);
    zx::b_esp_head_dot = jint(s, "head_dot", zx::b_esp_head_dot);

    // Waffen-Profile
    load_wp(s, "wp_ar", zx::weapon_profiles[0]);
    load_wp(s, "wp_smg", zx::weapon_profiles[1]);
    load_wp(s, "wp_lmg", zx::weapon_profiles[2]);
    load_wp(s, "wp_sniper", zx::weapon_profiles[3]);
    load_wp(s, "wp_shotgun", zx::weapon_profiles[4]);
    load_wp(s, "wp_pistol", zx::weapon_profiles[5]);

    // Name parsen
    const char* np = strstr(resp, "\"name\":\"");
    if (np) {
        np += 8;
        const char* ne = strchr(np, '"');
        if (ne) {
            size_t len = ne - np; if (len > 63) len = 63;
            memcpy(zx::s_cfgname, np, len); zx::s_cfgname[len] = '\0';
        }
    }

    int loads = jint(resp, "loads", 0);
    snprintf(zx::g_load_status, sizeof(zx::g_load_status), "Config \"%s\" geladen (%d x verwendet)", zx::s_cfgname, loads);
    printf("[CFG] Cloud-Config geladen: %s (%s)\n", id, zx::s_cfgname);
    zx::g_load_pending = false;
}

// Tick: in der Render-Loop aufrufen, verarbeitet pending requests
inline void tick() {
    if (zx::g_share_pending) share_config();
    if (zx::g_load_pending) load_config(zx::s_load_id);
}

} // namespace cloudcfg
