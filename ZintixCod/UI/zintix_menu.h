// ═══════════════════════════════════════════════════════════════════
//  Zintix — generiert mit Zintix Studio
//  Benötigt Dear ImGui 1.91+ und C++17.  Aufruf:
//      zx::ApplyStyle();   // einmal nach ImGui::CreateContext()
//      zx::Render();       // jeden Frame zwischen NewFrame() und Render()
//  Schrift: "Inter" in 12.5px laden, z.B.
//      io.Fonts->AddFontFromFileTTF("Inter-Regular.ttf", 14.5f);
// ═══════════════════════════════════════════════════════════════════
#pragma once
#include "imgui.h"
#include <cstdio>
#include <cstring>
#include <cfloat>
#include <type_traits>
#include <Windows.h>

namespace zx {

    // ── Version ──
    inline const char* ZINTIX_VERSION = "1.0.0";

    // ── Sprache (0 = Deutsch, 1 = English) — umschaltbar oben rechts im Menü ──
    inline int g_lang = 0;
    inline const char* T(const char* de, const char* en) { return g_lang ? en : de; }

    // ── Einstellungen ───────────────────────────────────────────
    inline bool  b_aimbot = true;
    inline int   i_aimkey = 0;
    inline const char* const i_aimkey_items[] = { "Rechte Maustaste", "Linke Maustaste", "Maus 4", "Maus 5", "Shift" };
    inline int   i_aim_fov = 60;
    inline bool  b_draw_fov = true;
    inline int   i_priority = 0;
    inline const char* const i_priority_items[] = { "Nächste zum Fadenkreuz", "Nächste Distanz", "Wenigste HP" };
    inline bool  b_bones[4] = { true, false, false, false };
    inline const char* const b_bones_items[] = { "Kopf", "Hals", "Brust", "Becken" };
    inline int   i_maxdist = 300;
    inline bool  b_vischeck = true;
    inline bool  b_ignore_team = true;

    // ── Waffen-Profile (pro Kategorie eigene Aimbot-Settings) ──
    enum WeaponCat { WC_AR = 0, WC_SMG, WC_LMG, WC_SNIPER, WC_SHOTGUN, WC_PISTOL, WC_COUNT };
    inline const char* const weapon_cat_names[] = { "AR", "SMG", "LMG", "Sniper", "Shotgun", "Pistol" };
    struct WeaponProfile {
        int   smooth;         // Smoothness 1-100
        int   reaction;       // Reaktionszeit ms (0-200)
        float predict;        // Prediction-Staerke 0.0-2.0
        int   rcs;            // Recoil Control 0-100
        int   speed;          // Aim Speed 0-100
    };
    inline WeaponProfile weapon_profiles[WC_COUNT] = {
        { 35, 50, 1.0f, 50, 65 },  // AR: mittel
        { 25, 30, 0.8f, 40, 75 },  // SMG: schneller, weniger smooth
        { 40, 60, 1.2f, 60, 55 },  // LMG: langsamer, mehr recoil control
        { 50, 80, 1.5f, 30, 45 },  // Sniper: sehr smooth, hohe prediction
        { 15, 20, 0.5f, 20, 85 },  // Shotgun: schnell, wenig prediction
        { 30, 40, 0.7f, 35, 70 },  // Pistol: mittel-schnell
    };
    inline int i_active_weapon = WC_AR; // aktuell aktive Waffe (wird spaeter automatisch erkannt)

    // Aktives Profil (Shortcut fuer Aimbot-Code)
    inline WeaponProfile& active_wp() { return weapon_profiles[i_active_weapon]; }

    // ── Sensitivitaet ──
    inline float f_game_sens = 5.0f;       // Game-Sensi (1-20, COD default 5)
    inline float f_game_ads_mult = 1.0f;   // ADS-Multiplikator (0.5-1.5)
    inline bool  b_sens_synced = false;     // true wenn aus Game ausgelesen
    inline float f_sens_factor = 1.0f;     // berechneter Faktor fuer Aimbot

    inline void calc_sens_factor() {
        // Aimbot-Geschwindigkeit wird mit Sensi-Faktor skaliert
        // Referenz: Sensi 5 = Faktor 1.0
        f_sens_factor = 5.0f / (f_game_sens > 0.1f ? f_game_sens : 5.0f);
    }

    // Legacy-Kompatibilitaet (liest aus aktivem Profil)
    inline int   i_smooth_mode = 0;
    inline const char* const i_smooth_mode_items[] = { "Advanced", "Basic", "Aim path" };
    inline float f_curve[25] = {};
    // Diese werden jetzt aus active_wp() gelesen, bleiben fuer alten Code
    inline int   i_aimspeed = 65;
    inline int   i_smooth = 35;
    inline bool  b_predict = true;
    inline int   i_rcs = 50;
    inline bool  b_esp = true;
    inline bool  b_esp_box = true;
    inline float b_esp_box_col[4] = { 0.184f, 0.608f, 1.0f, 1.0f };
    inline bool  b_esp_skel = true;
    inline float b_esp_skel_col[4] = { 0.918f, 0.953f, 1.0f, 1.0f };
    inline bool  b_esp_name = true;
    inline float b_esp_name_col[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    inline bool  b_esp_dist = true;
    inline float b_esp_dist_col[4] = { 0.604f, 0.671f, 0.761f, 1.0f };
    inline bool  b_esp_health = true;
    inline float b_esp_health_col[4] = { 0.29f, 0.871f, 0.502f, 1.0f };
    inline bool  b_esp_snap = false;
    inline float b_esp_snap_col[4] = { 0.184f, 0.608f, 1.0f, 1.0f };
    inline bool  b_esp_weapon = true;
    inline float b_esp_weapon_col[4] = { 0.812f, 0.89f, 0.984f, 1.0f };
    inline bool  b_esp_plates = true;
    inline float b_esp_plates_col[4] = { 0.376f, 0.647f, 0.98f, 1.0f };
    inline int   i_box_style = 1;
    inline const char* const i_box_style_items[] = { "2D", "Corner", "Filled", "3D" };
    inline float col_visible[4] = { 0.184f, 0.608f, 1.0f, 1.0f };
    inline float col_hidden[4] = { 0.937f, 0.267f, 0.267f, 1.0f };
    inline float col_team[4] = { 0.29f, 0.871f, 0.502f, 1.0f };
    inline int   i_espdist = 500;
    inline float f_esp_thick = 1.5f;
    inline float f_skel_thick = 1.5f;
    // ESP layout: free offsets from box center (normalized to box_h=1.0)
    // positive x = right, positive y = down
    inline float f_name_ox = 0.0f,  f_name_oy = -0.12f;   // above head centered
    inline float f_dist_ox = 0.0f,  f_dist_oy = 1.06f;    // below feet centered
    inline float f_weapon_ox = 0.0f, f_weapon_oy = 1.15f;  // below distance
    inline float f_health_ox = -0.30f, f_health_oy = 0.5f; // left of box
    inline bool  b_esp_head_dot = true;
    inline bool  b_radar = true;
    inline int   i_radar_size = 220;
    inline float f_radar_zoom = 1.5f;
    inline bool  b_world = true;
    inline int   i_world_dist = 250;
    inline bool  b_world_names = true;
    inline bool  b_world_dist = true;
    inline int   i_world_font = 12;
    // Loot-Filter: Raritaeten
    inline int   i_loot_rarity = 0; // 0=Alle, 1=Common+, 2=Rare+, 3=Epic+, 4=Legendary only
    inline const char* const i_loot_rarity_items[] = { "Alle", "Common+", "Rare+", "Epic+", "Legendary" };
    inline bool  b_loot_weapons_only = false; // nur Waffen anzeigen (keine Munition/Cash/Platten)
    inline bool  b_w_crates = true;
    inline float b_w_crates_col[4] = { 0.984f, 0.749f, 0.141f, 1.0f };
    inline bool  b_w_weapons = true;
    inline float b_w_weapons_col[4] = { 0.937f, 0.267f, 0.267f, 1.0f };
    inline bool  b_w_ammo = true;
    inline float b_w_ammo_col[4] = { 0.988f, 0.647f, 0.647f, 1.0f };
    inline bool  b_w_plates = true;
    inline float b_w_plates_col[4] = { 0.376f, 0.647f, 0.98f, 1.0f };
    inline bool  b_w_cash = true;
    inline float b_w_cash_col[4] = { 0.29f, 0.871f, 0.502f, 1.0f };
    inline bool  b_w_killstreaks = true;
    inline float b_w_killstreaks_col[4] = { 0.976f, 0.451f, 0.086f, 1.0f };
    inline bool  b_w_selfrevive = true;
    inline float b_w_selfrevive_col[4] = { 0.639f, 0.902f, 0.208f, 1.0f };
    inline bool  b_w_gasmask = false;
    inline float b_w_gasmask_col[4] = { 0.604f, 0.671f, 0.761f, 1.0f };
    inline bool  b_w_buystation = true;
    inline float b_w_buystation_col[4] = { 0.133f, 0.827f, 0.933f, 1.0f };
    inline bool  b_w_vehicles = true;
    inline float b_w_vehicles_col[4] = { 0.918f, 0.953f, 1.0f, 1.0f };
    inline bool  b_w_supply = true;
    inline float b_w_supply_col[4] = { 0.98f, 0.8f, 0.082f, 1.0f };
    inline bool  b_w_zone = true;
    inline float b_w_zone_col[4] = { 0.937f, 0.267f, 0.267f, 1.0f };
    inline bool  b_w_traps = true;
    inline float b_w_traps_col[4] = { 0.957f, 0.247f, 0.369f, 1.0f };
    inline bool  b_w_contracts = false;
    inline float b_w_contracts_col[4] = { 0.91f, 0.475f, 0.976f, 1.0f };
    inline int   key_menu = 0x2D; // INSERT
    inline bool  b_watermark = true;
    inline bool  b_show_fps = false;
    inline int   i_lang = 0;
    inline const char* const i_lang_items[] = { "Deutsch", "English" };
    inline float col_accent[4] = { 0.184f, 0.608f, 1.0f, 1.0f };
    inline int   i_dma_state = 2; // 0 = rot, 1 = gelb, 2 = grün
    inline const char* const i_dma_state_text[] = { "Getrennt", "Verbindet…", "Verbunden" };
    inline int   i_dma_device = 0;
    inline const char* const i_dma_device_items[] = { "Automatisch", "Captain DMA", "Screamer", "LeetDMA", "Sonstiges" };
    inline bool  b_dma_autoreconnect = true;
    inline int   i_dma_retry = 5;
    inline int   i_dma_rate = 240;
    inline int   i_aimdev_state = 1; // 0 = rot, 1 = gelb, 2 = grün
    inline const char* const i_aimdev_state_text[] = { "Nicht gefunden", "Verbindet…", "Verbunden" };
    inline int   i_aimdev = 0;
    inline const char* const i_aimdev_items[] = { "KMBox B+", "KMBox Net", "Makcu", "Arduino (Serial)", "Keins", "Makcu Controller", "Auto-Detect" };
    inline char  s_aimdev_port[64] = "COM3";
    inline int   i_aimdev_baud = 0;
    inline float f_makcu_strength = 1.0f; // Makcu Controller: Pixel->Zaehler (0.5=sanft, 2.0=aggressiv)
    inline const char* const i_aimdev_baud_items[] = { "115200", "4000000", "9600" };
    inline int   i_overlay_monitor = 1;
    // Dynamisch gefuellt beim Start aus EnumDisplayMonitors
    inline const char* i_overlay_monitor_items_dyn[8] = { "Monitor 1", "Monitor 2", "Monitor 3", "Monitor 4", "Monitor 5", "Monitor 6", "Monitor 7", "Monitor 8" };
    inline int   i_overlay_monitor_count = 2;
    inline int   i_overlay_mode = 0;
    inline const char* const i_overlay_mode_items[] = { "Fuser", "2. Monitor", "Fenster" };
    inline int   i_fps = 144;
    inline bool  b_vsync = false;
    inline bool  b_overlay_streamproof = true;
    inline int   i_game_res = 1;
    inline const char* const i_game_res_items[] = { "2560×1440", "1920×1080", "1680×1050", "1280×960 (Stretched)" };
    inline int   i_game_fov = 90;
    inline int   i_profile = 0;
    inline const char* const i_profile_items[] = { "Default", "Legit", "Rage", "Custom" };
    inline char  s_cfgname[64] = "my_config";
    // Cloud-Config-Share
    inline char  g_share_id[16] = "";       // letzte Share-ID
    inline bool  g_share_pending = false;   // Config-Upload angefordert
    inline char  s_load_id[16] = "";        // ID zum Laden eingeben
    inline bool  g_load_pending = false;    // Config-Load angefordert
    inline char  g_load_status[128] = "";   // Status-Text nach Load
    inline bool  g_save_local_pending = false; // Lokal-Speichern angefordert
    inline bool  g_license_valid = false;
    inline char  g_license_status[256] = "Nicht geprueft";

    // ── Theme-Farben für eigene Widgets ─────────────────────────
    inline ImU32 ColAccent  = IM_COL32(80, 170, 255, 255);
    inline ImU32 ColAccent2 = IM_COL32(40, 130, 240, 255);
    inline ImU32 ColAccentGlow = IM_COL32(80, 170, 255, 40);  // subtiler Glow
    inline ImU32 ColTrack   = IM_COL32(25, 35, 55, 255);
    inline ImU32 ColKnob    = IM_COL32(240, 245, 255, 255);
    inline ImU32 ColOff     = IM_COL32(35, 50, 75, 255);
    inline ImU32 ColCheck   = IM_COL32(4, 12, 24, 255);
    inline ImU32 ColText3   = IM_COL32(130, 155, 185, 255);
    inline ImU32 ColTabOn   = IM_COL32(120, 195, 255, 255);
    inline ImU32 ColButton  = IM_COL32(20, 35, 60, 255);
    inline ImU32 ColNav     = IM_COL32(8, 14, 28, 255);
    inline ImU32 ColGlass   = IM_COL32(15, 25, 50, 180);     // glass card background
    inline ImU32 ColGlassBorder = IM_COL32(60, 90, 140, 80); // glass card border
    inline ImU32 ColGlassHi = IM_COL32(80, 130, 200, 20);    // top highlight
    inline float TrackH = 5.0f, Knob = 15.0f;
    inline ImFont* g_font_title = nullptr;

    // ── Stil (Glass UI) ─────────────────────────────────────────
    inline void ApplyStyle() {
        ImGuiStyle& s = ImGui::GetStyle();
        // Weiche, runde Formen
        s.WindowRounding = 16.0f; s.ChildRounding = 12.0f; s.FrameRounding = 8.0f;
        s.PopupRounding = 10.0f; s.GrabRounding = 8.0f; s.ScrollbarRounding = 12.0f; s.TabRounding = 8.0f;
        s.WindowBorderSize = 1.0f; s.ChildBorderSize = 1.0f; s.FrameBorderSize = 0.0f; s.PopupBorderSize = 1.0f;
        s.WindowPadding = ImVec2(20.0f, 20.0f); s.FramePadding = ImVec2(12.0f, 9.0f);
        s.ItemSpacing = ImVec2(10.0f, 6.0f); s.ItemInnerSpacing = ImVec2(8.0f, 6.0f);
        s.GrabMinSize = 15.0f; s.ScrollbarSize = 8.0f; s.WindowTitleAlign = ImVec2(0.5f, 0.5f);
        s.Alpha = 1.0f;
        ImVec4* c = s.Colors;
        // Haupt-Hintergrund: sehr dunkel, leicht transparent fuer Glass
        c[ImGuiCol_WindowBg]             = ImVec4(0.020f, 0.035f, 0.075f, 0.95f);
        // Cards: Glass-Effekt (semi-transparent, heller als Window)
        c[ImGuiCol_ChildBg]              = ImVec4(0.055f, 0.085f, 0.155f, 0.70f);
        c[ImGuiCol_PopupBg]              = ImVec4(0.040f, 0.065f, 0.130f, 0.95f);
        // Borders: subtil, Glass-artig
        c[ImGuiCol_Border]               = ImVec4(0.200f, 0.300f, 0.500f, 0.30f);
        c[ImGuiCol_BorderShadow]         = ImVec4(0, 0, 0, 0);
        // Text: hell und klar
        c[ImGuiCol_Text]                 = ImVec4(0.850f, 0.900f, 0.960f, 1.0f);
        c[ImGuiCol_TextDisabled]         = ImVec4(0.450f, 0.520f, 0.620f, 1.0f);
        // Frames: dunkel, leicht transparent
        c[ImGuiCol_FrameBg]              = ImVec4(0.030f, 0.060f, 0.120f, 0.80f);
        c[ImGuiCol_FrameBgHovered]       = ImVec4(0.060f, 0.100f, 0.180f, 0.85f);
        c[ImGuiCol_FrameBgActive]        = ImVec4(0.080f, 0.130f, 0.220f, 0.90f);
        c[ImGuiCol_TitleBg]              = ImVec4(0.025f, 0.045f, 0.095f, 0.95f);
        c[ImGuiCol_TitleBgActive]        = ImVec4(0.025f, 0.045f, 0.095f, 0.95f);
        c[ImGuiCol_MenuBarBg]            = ImVec4(0.025f, 0.045f, 0.095f, 0.90f);
        c[ImGuiCol_ScrollbarBg]          = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_ScrollbarGrab]        = ImVec4(0.200f, 0.300f, 0.450f, 0.50f);
        c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.300f, 0.400f, 0.550f, 0.60f);
        c[ImGuiCol_ScrollbarGrabActive]  = ImVec4(0.314f, 0.667f, 1.0f, 0.80f);
        c[ImGuiCol_CheckMark]            = ImVec4(0.314f, 0.667f, 1.0f, 1.0f);
        c[ImGuiCol_SliderGrab]           = ImVec4(0.940f, 0.960f, 1.0f, 1.0f);
        c[ImGuiCol_SliderGrabActive]     = ImVec4(0.314f, 0.667f, 1.0f, 1.0f);
        // Buttons: Glass-artig
        c[ImGuiCol_Button]               = ImVec4(0.060f, 0.110f, 0.200f, 0.60f);
        c[ImGuiCol_ButtonHovered]        = ImVec4(0.100f, 0.170f, 0.280f, 0.75f);
        c[ImGuiCol_ButtonActive]         = ImVec4(0.314f, 0.667f, 1.0f, 0.45f);
        c[ImGuiCol_Header]               = ImVec4(0.314f, 0.667f, 1.0f, 0.12f);
        c[ImGuiCol_HeaderHovered]        = ImVec4(0.314f, 0.667f, 1.0f, 0.20f);
        c[ImGuiCol_HeaderActive]         = ImVec4(0.314f, 0.667f, 1.0f, 0.30f);
        c[ImGuiCol_Separator]            = ImVec4(0.200f, 0.300f, 0.500f, 0.25f);
        c[ImGuiCol_SeparatorHovered]     = ImVec4(0.314f, 0.667f, 1.0f, 0.50f);
        c[ImGuiCol_SeparatorActive]      = ImVec4(0.314f, 0.667f, 1.0f, 0.90f);
        c[ImGuiCol_Tab]                  = ImVec4(0.030f, 0.055f, 0.110f, 0.70f);
        c[ImGuiCol_TabHovered]           = ImVec4(0.060f, 0.110f, 0.200f, 0.80f);
        c[ImGuiCol_TabSelected]          = ImVec4(0.060f, 0.110f, 0.200f, 0.80f);
        c[ImGuiCol_TabSelectedOverline]  = ImVec4(0.314f, 0.667f, 1.0f, 1.0f);
        c[ImGuiCol_PlotLines]            = ImVec4(0.314f, 0.667f, 1.0f, 1.0f);
        c[ImGuiCol_PlotHistogram]        = ImVec4(0.314f, 0.667f, 1.0f, 0.80f);
        c[ImGuiCol_TextSelectedBg]       = ImVec4(0.314f, 0.667f, 1.0f, 0.30f);
    }

    // ── Widgets ─────────────────────────────────────────────────
    inline void Label(const char* text) { ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(text); }
    inline void RightAlign(float w) { ImGui::SameLine(); ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - w); }
    inline void Tip(const char* t) { if (t && t[0] && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", t); }

    inline bool Check(const char* label, bool* v, const char* tip = nullptr) {
        Label(label); RightAlign(ImGui::GetFrameHeight());
        ImGui::PushID(label); const bool r = ImGui::Checkbox("##v", v); ImGui::PopID(); Tip(tip); return r;
    }
    inline bool Toggle(const char* label, bool* v, const char* tip = nullptr) {
        Label(label);
        const float h = ImGui::GetFrameHeight() * 0.72f, w = h * 1.8f;
        RightAlign(w); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (ImGui::GetFrameHeight() - h) * 0.5f);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushID(label); const bool r = ImGui::InvisibleButton("##v", ImVec2(w, h)); ImGui::PopID(); Tip(tip);
        if (r) *v = !*v;
        ImDrawList* dl = ImGui::GetWindowDrawList(); const float k = h * 0.5f - 2.0f;
        const float cx = *v ? p.x + w - k - 2.0f : p.x + k + 2.0f;
        const float cy = p.y + h * 0.5f;
        // Glow hinter aktivem Toggle
        if (*v) dl->AddRectFilled(ImVec2(p.x - 3, p.y - 3), ImVec2(p.x + w + 3, p.y + h + 3), ColAccentGlow, h * 0.5f + 3);
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), *v ? ColAccent : ColOff, h * 0.5f);
        // Knob mit leichtem Schatten
        dl->AddCircleFilled(ImVec2(cx, cy + 1.0f), k, IM_COL32(0,0,0,40));
        dl->AddCircleFilled(ImVec2(cx, cy), k, ColKnob);
        return r;
    }
    template <typename T>
    inline bool Slider(const char* label, T* v, T mn, T mx, const char* fmt, const char* tip = nullptr) {
        char buf[64]; snprintf(buf, sizeof(buf), fmt, *v);
        Label(label); RightAlign(ImGui::CalcTextSize(buf).x); ImGui::TextDisabled("%s", buf);
        const float w = ImGui::GetContentRegionAvail().x, h = (Knob > TrackH ? Knob : TrackH) + 6.0f;
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushID(label); ImGui::InvisibleButton("##v", ImVec2(w, h)); ImGui::PopID(); Tip(tip);
        bool changed = false;
        const float x0 = p.x + Knob * 0.5f, x1 = p.x + w - Knob * 0.5f;
        if (ImGui::IsItemActive()) {
            float t = (ImGui::GetIO().MousePos.x - x0) / (x1 - x0); t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
            const T nv = (T)(mn + (mx - mn) * t + (std::is_integral<T>::value ? 0.5f : 0.0f));
            if (nv != *v) { *v = nv; changed = true; }
        }
        const float t = (float)(*v - mn) / (float)(mx - mn), y = p.y + h * 0.5f, xk = x0 + (x1 - x0) * t;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        // Track
        dl->AddRectFilled(ImVec2(x0, y - TrackH * 0.5f), ImVec2(x1, y + TrackH * 0.5f), ColTrack, TrackH);
        // Filled portion mit Gradient
        dl->AddRectFilledMultiColor(ImVec2(x0, y - TrackH * 0.5f), ImVec2(xk, y + TrackH * 0.5f), ColAccent, ColAccent2, ColAccent2, ColAccent);
        // Glow um den Knob
        dl->AddCircleFilled(ImVec2(xk, y), Knob * 0.75f, ColAccentGlow);
        // Knob mit Schatten
        dl->AddCircleFilled(ImVec2(xk, y + 1.0f), Knob * 0.5f, IM_COL32(0,0,0,35));
        dl->AddCircleFilled(ImVec2(xk, y), Knob * 0.5f, ColKnob);
        return changed;
    }
    inline bool CheckColor(const char* label, bool* v, float* col, const char* tip = nullptr) {
        const float fh = ImGui::GetFrameHeight();
        Label(label); RightAlign(fh * 2.0f + 8.0f); ImGui::PushID(label);
        ImGui::ColorEdit4("##c", col, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel | ImGuiColorEditFlags_AlphaPreview);
        ImGui::SameLine(0.0f, 8.0f);
        const bool r = ImGui::Checkbox("##v", v);
        ImGui::PopID(); Tip(tip); return r;
    }
    inline bool Combo(const char* label, int* v, const char* const items[], int n, const char* tip = nullptr) {
        const float w = ImGui::GetContentRegionAvail().x * 0.46f;
        Label(label); RightAlign(w); ImGui::SetNextItemWidth(w);
        ImGui::PushID(label); const bool r = ImGui::Combo("##v", v, items, n); ImGui::PopID(); Tip(tip); return r;
    }
    inline void MultiCombo(const char* label, bool* v, const char* const items[], int n, const char* tip = nullptr) {
        char pv[128] = "";
        for (int i = 0; i < n; i++) if (v[i]) { if (pv[0]) strncat(pv, ", ", sizeof(pv) - strlen(pv) - 1); strncat(pv, items[i], sizeof(pv) - strlen(pv) - 1); }
        const float w = ImGui::GetContentRegionAvail().x * 0.46f;
        Label(label); RightAlign(w); ImGui::SetNextItemWidth(w); ImGui::PushID(label);
        if (ImGui::BeginCombo("##v", pv[0] ? pv : "Keine")) {
            for (int i = 0; i < n; i++) ImGui::Selectable(items[i], &v[i], ImGuiSelectableFlags_NoAutoClosePopups);
            ImGui::EndCombo();
        }
        ImGui::PopID(); Tip(tip);
    }
    inline bool Segment(const char* id, int* v, const char* const items[], int n) {
        bool changed = false; ImGui::PushID(id);
        const float w = (ImGui::GetContentRegionAvail().x - 4.0f * (n - 1)) / n;
        for (int i = 0; i < n; i++) {
            if (i) ImGui::SameLine(0.0f, 4.0f);
            const bool sel = *v == i;
            ImGui::PushStyleColor(ImGuiCol_Button, sel ? ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered) : ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
            if (ImGui::Button(items[i], ImVec2(w, 0.0f))) { *v = i; changed = true; }
            ImGui::PopStyleColor();
        }
        ImGui::PopID(); return changed;
    }
    inline bool Color(const char* label, float* col, const char* tip = nullptr) {
        Label(label); RightAlign(34.0f); ImGui::PushID(label);
        const bool r = ImGui::ColorEdit4("##v", col, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel | ImGuiColorEditFlags_AlphaPreview);
        ImGui::PopID(); Tip(tip); return r;
    }
    inline const char* KeyName(int vk) {
        static char b[16];
        switch (vk) {
            case 0x01: return "LMB"; case 0x02: return "RMB"; case 0x04: return "MMB"; case 0x05: return "MOUSE4"; case 0x06: return "MOUSE5";
            case 0x10: return "SHIFT"; case 0x11: return "CTRL"; case 0x12: return "ALT"; case 0x14: return "CAPS"; case 0x20: return "SPACE";
            case 0x2D: return "INSERT"; case 0x2E: return "DELETE"; case 0x24: return "HOME"; case 0x23: return "END"; case 0x09: return "TAB";
        }
        if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) { b[0] = (char)vk; b[1] = 0; return b; }
        if (vk >= 0x70 && vk <= 0x7B) { snprintf(b, sizeof(b), "F%d", vk - 0x6F); return b; }
        snprintf(b, sizeof(b), "0x%02X", vk); return b;
    }
    inline bool Keybind(const char* label, int* vk, const char* tip = nullptr) {
        static const char* waiting = nullptr;
        const bool wait = waiting == label;
        const char* txt = wait ? "..." : KeyName(*vk);
        const float w = ImGui::CalcTextSize(txt).x + 26.0f;
        Label(label); RightAlign(w); ImGui::PushID(label);
        if (ImGui::Button(txt, ImVec2(w, 0.0f))) { waiting = label; for (int k = 1; k < 0xFF; k++) GetAsyncKeyState(k); }
        ImGui::PopID(); Tip(tip);
        if (wait) for (int k = 0x02; k < 0xFF; k++) if (GetAsyncKeyState(k) & 1) { if (k != 0x1B) *vk = k; waiting = nullptr; return true; }
        return false;
    }
    inline bool Input(const char* label, char* buf, size_t size, const char* tip = nullptr) {
        const float w = ImGui::GetContentRegionAvail().x * 0.46f;
        Label(label); RightAlign(w); ImGui::SetNextItemWidth(w);
        ImGui::PushID(label); const bool r = ImGui::InputText("##v", buf, size); ImGui::PopID(); Tip(tip); return r;
    }
    inline bool Button(const char* label, int style = 0) {
        if (style == 1) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.45f, 0.85f, 0.65f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.25f, 0.55f, 0.95f, 0.80f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.97f, 1.0f, 1.0f));
        }
        if (style == 2) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.12f, 0.12f, 0.50f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.70f, 0.15f, 0.15f, 0.65f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.70f, 0.70f, 1.0f));
        }
        const bool r = ImGui::Button(label, ImVec2(-FLT_MIN, 0.0f));
        if (style) ImGui::PopStyleColor(3);
        return r;
    }
    inline bool BeginCard(const char* id, const char* title) {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(ColGlass));
        ImGui::PushStyleColor(ImGuiCol_Border, ImGui::ColorConvertU32ToFloat4(ColGlassBorder));
        const bool open = ImGui::BeginChild(id, ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
        // Glass highlight: helle Linie oben
        ImVec2 p = ImGui::GetWindowPos();
        float w = ImGui::GetWindowWidth();
        ImGui::GetWindowDrawList()->AddRectFilledMultiColor(
            p, ImVec2(p.x + w, p.y + 2.0f),
            ColGlassHi, ColGlassHi, IM_COL32(0,0,0,0), IM_COL32(0,0,0,0));
        if (title && title[0]) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.72f, 0.92f, 1.0f));
            ImGui::TextUnformatted(title);
            ImGui::PopStyleColor();
            ImGui::Spacing();
        }
        return open;
    }
    inline void EndCard() { ImGui::EndChild(); ImGui::PopStyleColor(2); }
    inline void Status(const char* label, int state, const char* text) {
        static const ImU32 cols[3] = { IM_COL32(239, 68, 68, 255), IM_COL32(245, 158, 11, 255), IM_COL32(34, 197, 94, 255) };
        const ImU32 c = cols[state < 0 ? 0 : (state > 2 ? 2 : state)];
        Label(label); RightAlign(ImGui::CalcTextSize(text).x + 18.0f);
        const ImVec2 p = ImGui::GetCursorScreenPos(); const float h = ImGui::GetFrameHeight();
        ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(p.x + 5.0f, p.y + h * 0.5f), 4.0f, c);
        ImGui::SetCursorScreenPos(ImVec2(p.x + 16.0f, p.y)); ImGui::AlignTextToFramePadding();
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(c)); ImGui::TextUnformatted(text); ImGui::PopStyleColor();
    }
    inline bool LangButton(const char* t, bool on) {
        ImGui::PushStyleColor(ImGuiCol_Button, on ? ImGui::ColorConvertU32ToFloat4(ColAccent) : ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, on ? ImGui::ColorConvertU32ToFloat4(ColAccent) : ImGui::GetStyleColorVec4(ImGuiCol_FrameBgHovered));
        const bool r = ImGui::Button(t, ImVec2(36.0f, 0.0f));
        ImGui::PopStyleColor(2); return r;
    }
    inline bool TabButton(const char* label, bool active, float width = 0.0f) {
        const ImVec2 sz(width > 0.0f ? width : ImGui::CalcTextSize(label).x + 28.0f, ImGui::GetFrameHeight() + 8.0f);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const bool r = ImGui::InvisibleButton(label, sz);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        bool hov = ImGui::IsItemHovered();
        // Hover-Hintergrund
        if (hov && !active) dl->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), IM_COL32(50, 90, 150, 25), 6.0f);
        // Aktive Unterstreichung mit Glow
        if (active) {
            dl->AddRectFilled(ImVec2(p.x + 6.0f, p.y + sz.y - 2.5f), ImVec2(p.x + sz.x - 6.0f, p.y + sz.y), ColAccent, 2.0f);
            dl->AddRectFilled(ImVec2(p.x + 6.0f, p.y + sz.y - 6.0f), ImVec2(p.x + sz.x - 6.0f, p.y + sz.y + 2.0f), ColAccentGlow, 4.0f);
        }
        const ImVec2 ts = ImGui::CalcTextSize(label);
        dl->AddText(ImVec2(p.x + (sz.x - ts.x) * 0.5f, p.y + (sz.y - ts.y) * 0.5f), active ? ColTabOn : (hov ? IM_COL32(180, 210, 240, 255) : ColText3), label);
        return r;
    }

    // ── Tab: Aimbot ────────────────────────────────────────────
    inline void Tab0() {
        if (ImGui::BeginTable("##cols0", 2, ImGuiTableFlags_None)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            BeginCard("##c0_0_0", T("Aktivierung", "Activation"));
            Check(T("Aimbot aktiv", "Aimbot enabled"), &b_aimbot);
            { const char* it[] = { T("Rechte Maustaste", "Right mouse"), T("Linke Maustaste", "Left mouse"), T("Maus 4", "Mouse 4"), T("Maus 5", "Mouse 5"), "Shift" }; Combo(T("Aim-Taste", "Aim key"), &i_aimkey, it, IM_ARRAYSIZE(it)); }
            Slider<int>("FOV", &i_aim_fov, 1, 180, "%d °");
            Check(T("FOV-Kreis anzeigen", "Show FOV circle"), &b_draw_fov);
            EndCard();
            BeginCard("##c0_0_1", T("Ziel", "Target"));
            { const char* it[] = { T("Nächste zum Fadenkreuz", "Closest to crosshair"), T("Nächste Distanz", "Closest distance"), T("Wenigste HP", "Lowest HP") }; Combo(T("Priorität", "Priority"), &i_priority, it, IM_ARRAYSIZE(it)); }
            { const char* it[] = { T("Kopf", "Head"), T("Hals", "Neck"), T("Brust", "Chest"), T("Becken", "Pelvis") }; MultiCombo(T("Ziel-Knochen", "Target bones"), b_bones, it, IM_ARRAYSIZE(it)); }
            Slider<int>(T("Max. Distanz", "Max distance"), &i_maxdist, 0, 1000, "%d m");
            Check(T("Nur sichtbare Ziele", "Visible targets only"), &b_vischeck);
            Check(T("Teammates ignorieren", "Ignore teammates"), &b_ignore_team);
            EndCard();
            ImGui::TableSetColumnIndex(1);
            // Waffen-Profile: "Alle" + Tabs pro Waffen-Kategorie
            BeginCard("##c0_1_0", T("Waffen-Profile", "Weapon profiles"));
            {
                // Tabs: Alle | AR | SMG | LMG | Sniper | Shotgun | Pistol
                static int wcat = -1; // -1 = Alle
                if (TabButton(T("Alle", "All"), wcat == -1, 40.0f)) wcat = -1;
                for (int w = 0; w < WC_COUNT; w++) {
                    ImGui::SameLine(0.0f, 2.0f);
                    if (TabButton(weapon_cat_names[w], wcat == w, 48.0f)) wcat = w;
                }
                ImGui::Spacing();

                if (wcat == -1) {
                    // "Alle" — aendert alle Waffen gleichzeitig
                    static WeaponProfile all_wp = { 35, 50, 1.0f, 50, 65 };
                    bool changed = false;
                    changed |= Slider<int>("Smoothness", &all_wp.smooth, 1, 100, "%d%%",
                        T("Fuer alle Waffen gleich", "Same for all weapons"));
                    changed |= Slider<int>(T("Reaktionszeit", "Reaction time"), &all_wp.reaction, 0, 200, "%d ms");
                    changed |= Slider<float>("Prediction", &all_wp.predict, 0.0f, 2.0f, "%.1f x");
                    changed |= Slider<int>("Recoil Control", &all_wp.rcs, 0, 100, "%d%%");
                    changed |= Slider<int>("Aim Speed", &all_wp.speed, 0, 100, "%d%%");
                    if (changed) {
                        for (int w = 0; w < WC_COUNT; w++) weapon_profiles[w] = all_wp;
                    }
                } else {
                    i_active_weapon = wcat;
                    auto& wp = weapon_profiles[wcat];
                    Slider<int>("Smoothness", &wp.smooth, 1, 100, "%d%%",
                        T("Wie weich der Aim gleitet (hoch = legit)", "How smooth the aim glides"));
                    Slider<int>(T("Reaktionszeit", "Reaction time"), &wp.reaction, 0, 200, "%d ms",
                        T("Verzoegerung bevor Aim startet", "Delay before aim starts"));
                    Slider<float>("Prediction", &wp.predict, 0.0f, 2.0f, "%.1f x",
                        T("Wie weit bei schnellen Gegnern vorgezielt wird", "How far to lead fast-moving targets"));
                    Slider<int>("Recoil Control", &wp.rcs, 0, 100, "%d%%",
                        T("Rueckstoss-Kompensation", "Recoil compensation"));
                    Slider<int>("Aim Speed", &wp.speed, 0, 100, "%d%%",
                        T("Geschwindigkeit der Aim-Bewegung", "Speed of aim movement"));
                }
            }
            EndCard();
            BeginCard("##c0_1_sens", T("Sensitivitaet", "Sensitivity"));
            {
                if (b_sens_synced) {
                    Status(T("Sensi-Sync", "Sens sync"), 2, T("Aus Game ausgelesen", "Read from game"));
                } else {
                    Status(T("Sensi-Sync", "Sens sync"), 0, T("Manuell", "Manual"));
                }
                bool sens_changed = false;
                sens_changed |= Slider<float>(T("Game-Sensi", "Game sens"), &f_game_sens, 1.0f, 20.0f, "%.1f",
                    T("Deine Maus-Sensitivitaet im Spiel", "Your in-game mouse sensitivity"));
                sens_changed |= Slider<float>(T("ADS-Multiplikator", "ADS multiplier"), &f_game_ads_mult, 0.3f, 1.5f, "%.2f x",
                    T("Multiplikator beim Zielen (ADS)", "Multiplier when aiming down sights"));
                if (sens_changed) calc_sens_factor();
                ImGui::TextDisabled("Faktor: %.2f x", f_sens_factor);
                if (Button(T("Aus Game auslesen", "Read from game"), 1)) {
                    // shortcut: Sensi-Offset noch nicht vorhanden (braucht Vyper-Dumper)
                    // Wenn Offset da: liest cl_sensitivity aus Game-Memory
                    b_sens_synced = false; // wird true wenn Offset verfuegbar
                    ImGui::TextDisabled("%s", T("Offset fuer Sensi noch nicht verfuegbar", "Sens offset not yet available"));
                }
            }
            EndCard();
            // Aktive Werte aus Profil in Legacy-Variablen synchronisieren
            { auto& wp = active_wp(); i_smooth = wp.smooth; i_rcs = wp.rcs; i_aimspeed = wp.speed; }
            ImGui::EndTable();
        }
    }

    // ── ESP-Vorschau: Drag & Drop Positionierung ──────────────
    // Jedes Label (Name, Distanz, Waffe, Health) kann mit der Maus verschoben werden.
    // Offsets sind relativ zur Box-Mitte, normalisiert auf box_h.

    inline int g_drag_id = -1; // welches label wird gerade gezogen (-1=keins)

    // Hilfsfunktion: outlined text zeichnen (wie im renderer)
    inline void prev_text(ImDrawList* dl, float x, float y, ImU32 col, const char* txt) {
        const ImU32 bg = IM_COL32(0, 0, 0, 200);
        dl->AddText(ImVec2(x - 1, y), bg, txt);
        dl->AddText(ImVec2(x + 1, y), bg, txt);
        dl->AddText(ImVec2(x, y - 1), bg, txt);
        dl->AddText(ImVec2(x, y + 1), bg, txt);
        dl->AddText(ImVec2(x, y), col, txt);
    }

    // Ein draggable Label: returns true wenn gerade gehovered
    // Default-Offsets fuer Rechtsklick-Reset
    static constexpr float DEF_NAME_OX = 0.0f,  DEF_NAME_OY = -0.12f;
    static constexpr float DEF_DIST_OX = 0.0f,  DEF_DIST_OY = 1.06f;
    static constexpr float DEF_WEAPON_OX = 0.0f, DEF_WEAPON_OY = 1.15f;
    static constexpr float DEF_HEALTH_OX = -0.30f, DEF_HEALTH_OY = 0.5f;

    inline bool DragLabel(ImDrawList* dl, int id, const char* txt, ImU32 col,
        float& ox, float& oy, float def_ox, float def_oy,
        float cx, float head_y, float box_h,
        const ImVec2& area_min, const ImVec2& area_max)
    {
        const ImVec2 sz = ImGui::CalcTextSize(txt);
        float px = cx + ox * box_h - sz.x * 0.5f;
        float py = head_y + oy * box_h - sz.y * 0.5f;

        const ImVec2 mouse = ImGui::GetMousePos();
        bool hovered = mouse.x >= px - 4 && mouse.x <= px + sz.x + 4 &&
                       mouse.y >= py - 4 && mouse.y <= py + sz.y + 4;

        // Rechtsklick = Reset dieses Element
        if (hovered && ImGui::IsMouseClicked(1)) { ox = def_ox; oy = def_oy; }

        // Drag-Logik
        if (hovered && ImGui::IsMouseClicked(0) && g_drag_id == -1) g_drag_id = id;
        if (g_drag_id == id) {
            if (ImGui::IsMouseDown(0)) {
                const ImVec2 delta = ImGui::GetIO().MouseDelta;
                ox += delta.x / box_h;
                oy += delta.y / box_h;
                float lim = 0.9f;
                if (ox < -lim) ox = -lim; if (ox > lim) ox = lim;
                if (oy < -0.3f) oy = -0.3f; if (oy > 1.5f) oy = 1.5f;
                hovered = true;
            } else {
                g_drag_id = -1;
            }
        }

        // Draw: highlight wenn hovered/dragging
        if (hovered || g_drag_id == id) {
            dl->AddRectFilled(ImVec2(px - 3, py - 2), ImVec2(px + sz.x + 3, py + sz.y + 2),
                IM_COL32(255, 255, 255, 20), 3.0f);
            dl->AddRect(ImVec2(px - 3, py - 2), ImVec2(px + sz.x + 3, py + sz.y + 2),
                IM_COL32(255, 255, 255, 60), 3.0f, 0, 0.5f);
        }
        prev_text(dl, px, py, col, txt);
        return hovered;
    }

    // Health-Bar draggable (horizontal only)
    inline bool DragHealthBar(ImDrawList* dl, float& ox, float& oy,
        float cx, float head_y, float box_h, float box_w)
    {
        const float bar_w = 2.5f;
        const float bar_h = box_h * 0.72f;
        float px = cx + ox * box_h - bar_w * 0.5f;
        float py = head_y + (oy - 0.36f) * box_h;

        const ImVec2 mouse = ImGui::GetMousePos();
        bool hovered = mouse.x >= px - 6 && mouse.x <= px + bar_w + 6 &&
                       mouse.y >= py - 4 && mouse.y <= py + bar_h + 4;

        // Rechtsklick = Reset
        if (hovered && ImGui::IsMouseClicked(1)) { ox = DEF_HEALTH_OX; oy = DEF_HEALTH_OY; }

        if (hovered && ImGui::IsMouseClicked(0) && g_drag_id == -1) g_drag_id = 99;
        if (g_drag_id == 99) {
            if (ImGui::IsMouseDown(0)) {
                const ImVec2 delta = ImGui::GetIO().MouseDelta;
                ox += delta.x / box_h;
                oy += delta.y / box_h;
                if (ox < -0.8f) ox = -0.8f; if (ox > 0.8f) ox = 0.8f;
                if (oy < 0.1f) oy = 0.1f; if (oy > 0.9f) oy = 0.9f;
                hovered = true;
            } else {
                g_drag_id = -1;
            }
        }

        // Highlight
        if (hovered || g_drag_id == 99) {
            dl->AddRect(ImVec2(px - 4, py - 2), ImVec2(px + bar_w + 4, py + bar_h + 2),
                IM_COL32(255, 255, 255, 60), 3.0f, 0, 0.5f);
        }

        // Background
        dl->AddRectFilled(ImVec2(px - 1, py - 1), ImVec2(px + bar_w + 1, py + bar_h + 1),
            IM_COL32(0, 0, 0, 200), 1.5f);
        // Gradient bar
        dl->AddRectFilledMultiColor(ImVec2(px, py + bar_h * 0.28f), ImVec2(px + bar_w, py + bar_h),
            IM_COL32(100, 255, 50, 255), IM_COL32(100, 255, 50, 255),
            IM_COL32(180, 255, 50, 255), IM_COL32(180, 255, 50, 255));
        return hovered;
    }

    inline void DrawEspPreview(ImDrawList* dl, ImVec2 area_min, ImVec2 area_max) {
        const float avail_w = area_max.x - area_min.x;
        const float avail_h = area_max.y - area_min.y;
        const float cx = area_min.x + avail_w * 0.5f;
        const float box_h = avail_h * 0.65f;
        const float box_w = box_h * 0.42f;
        const float head_y = area_min.y + (avail_h - box_h) * 0.35f;
        const float feet_y = head_y + box_h;
        const float box_x = cx - box_w * 0.5f;

        const ImU32 col_main = ImGui::ColorConvertFloat4ToU32(ImVec4(col_visible[0], col_visible[1], col_visible[2], col_visible[3]));
        const ImU32 col_name_c = ImGui::ColorConvertFloat4ToU32(ImVec4(b_esp_name_col[0], b_esp_name_col[1], b_esp_name_col[2], b_esp_name_col[3]));
        const ImU32 col_skel = ImGui::ColorConvertFloat4ToU32(ImVec4(b_esp_skel_col[0], b_esp_skel_col[1], b_esp_skel_col[2], b_esp_skel_col[3]));
        const ImU32 col_weap = ImGui::ColorConvertFloat4ToU32(ImVec4(b_esp_weapon_col[0], b_esp_weapon_col[1], b_esp_weapon_col[2], b_esp_weapon_col[3]));

        // --- Ghost-Player im Hintergrund (weiter weg, kleiner, halbtransparent) ---
        {
            const float gs = 0.4f; // 40% Groesse
            const float gcx = area_min.x + avail_w * 0.78f;
            const float gbh = box_h * gs;
            const float gbw = gbh * 0.42f;
            const float ghy = head_y + box_h * (1.0f - gs) * 0.7f;
            const float gfy = ghy + gbh;
            const ImU32 gcol = IM_COL32((int)(col_hidden[0] * 255), (int)(col_hidden[1] * 255), (int)(col_hidden[2] * 255), 100);
            // ghost box (corner style, faded)
            if (b_esp_box) {
                float gl = (gbw < gbh ? gbw : gbh) * 0.25f;
                ImU32 gbg = IM_COL32(0, 0, 0, 60);
                dl->AddLine(ImVec2(gcx - gbw * 0.5f, ghy), ImVec2(gcx - gbw * 0.5f + gl, ghy), gbg, 2.0f);
                dl->AddLine(ImVec2(gcx - gbw * 0.5f, ghy), ImVec2(gcx - gbw * 0.5f, ghy + gl), gbg, 2.0f);
                dl->AddLine(ImVec2(gcx + gbw * 0.5f, ghy), ImVec2(gcx + gbw * 0.5f - gl, ghy), gbg, 2.0f);
                dl->AddLine(ImVec2(gcx + gbw * 0.5f, ghy), ImVec2(gcx + gbw * 0.5f, ghy + gl), gbg, 2.0f);
                dl->AddLine(ImVec2(gcx - gbw * 0.5f, gfy), ImVec2(gcx - gbw * 0.5f + gl, gfy), gbg, 2.0f);
                dl->AddLine(ImVec2(gcx - gbw * 0.5f, gfy), ImVec2(gcx - gbw * 0.5f, gfy - gl), gbg, 2.0f);
                dl->AddLine(ImVec2(gcx + gbw * 0.5f, gfy), ImVec2(gcx + gbw * 0.5f - gl, gfy), gbg, 2.0f);
                dl->AddLine(ImVec2(gcx + gbw * 0.5f, gfy), ImVec2(gcx + gbw * 0.5f, gfy - gl), gbg, 2.0f);
                dl->AddLine(ImVec2(gcx - gbw * 0.5f, ghy), ImVec2(gcx - gbw * 0.5f + gl, ghy), gcol, 1.0f);
                dl->AddLine(ImVec2(gcx - gbw * 0.5f, ghy), ImVec2(gcx - gbw * 0.5f, ghy + gl), gcol, 1.0f);
                dl->AddLine(ImVec2(gcx + gbw * 0.5f, ghy), ImVec2(gcx + gbw * 0.5f - gl, ghy), gcol, 1.0f);
                dl->AddLine(ImVec2(gcx + gbw * 0.5f, ghy), ImVec2(gcx + gbw * 0.5f, ghy + gl), gcol, 1.0f);
                dl->AddLine(ImVec2(gcx - gbw * 0.5f, gfy), ImVec2(gcx - gbw * 0.5f + gl, gfy), gcol, 1.0f);
                dl->AddLine(ImVec2(gcx - gbw * 0.5f, gfy), ImVec2(gcx - gbw * 0.5f, gfy - gl), gcol, 1.0f);
                dl->AddLine(ImVec2(gcx + gbw * 0.5f, gfy), ImVec2(gcx + gbw * 0.5f - gl, gfy), gcol, 1.0f);
                dl->AddLine(ImVec2(gcx + gbw * 0.5f, gfy), ImVec2(gcx + gbw * 0.5f, gfy - gl), gcol, 1.0f);
            }
            // ghost healthbar
            if (b_esp_health) {
                float ghx = gcx + f_health_ox * gbh - 1.0f;
                float ghy2 = ghy + (f_health_oy - 0.36f) * gbh;
                float ghh = gbh * 0.5f;
                dl->AddRectFilled(ImVec2(ghx, ghy2), ImVec2(ghx + 2, ghy2 + ghh), IM_COL32(0, 0, 0, 80), 1.0f);
                dl->AddRectFilled(ImVec2(ghx, ghy2 + ghh * 0.4f), ImVec2(ghx + 2, ghy2 + ghh), IM_COL32(255, 80, 50, 100));
            }
            // ghost labels (not draggable, just show position)
            auto ghost_text = [&](const char* txt, ImU32 tc, float gox, float goy) {
                const ImVec2 sz = ImGui::CalcTextSize(txt);
                float tx = gcx + gox * gbh - sz.x * 0.5f;
                float ty = ghy + goy * gbh - sz.y * 0.5f;
                dl->AddText(ImVec2(tx, ty), IM_COL32(0, 0, 0, 80), txt);
                dl->AddText(ImVec2(tx + 0.5f, ty + 0.5f), (tc & 0x00FFFFFF) | 0x50000000, txt);
            };
            if (b_esp_name) ghost_text("Enemy_Far", IM_COL32(207, 228, 255, 255), f_name_ox, f_name_oy);
            if (b_esp_dist) ghost_text("187m", IM_COL32(200, 200, 200, 255), f_dist_ox, f_dist_oy);
            // "187m" distance label below ghost
            prev_text(dl, gcx - 10, gfy + 6, IM_COL32(255, 255, 255, 30), "187m");
        }

        // --- Snapline (main player) ---
        if (b_esp_snap) {
            ImU32 sc = ImGui::ColorConvertFloat4ToU32(ImVec4(b_esp_snap_col[0], b_esp_snap_col[1], b_esp_snap_col[2], 0.5f));
            dl->AddLine(ImVec2(cx, area_max.y), ImVec2(cx, feet_y), IM_COL32(0, 0, 0, 30), 2.0f);
            dl->AddLine(ImVec2(cx, area_max.y), ImVec2(cx, feet_y), sc, 1.0f);
        }

        // --- Box ---
        if (b_esp_box) {
            auto draw_corner = [&]() {
                float l = (box_w < box_h ? box_w : box_h) * 0.25f;
                ImU32 obg = IM_COL32(0, 0, 0, 160);
                float ot = f_esp_thick + 1.5f;
                dl->AddLine(ImVec2(box_x, head_y), ImVec2(box_x + l, head_y), obg, ot);
                dl->AddLine(ImVec2(box_x, head_y), ImVec2(box_x, head_y + l), obg, ot);
                dl->AddLine(ImVec2(box_x + box_w, head_y), ImVec2(box_x + box_w - l, head_y), obg, ot);
                dl->AddLine(ImVec2(box_x + box_w, head_y), ImVec2(box_x + box_w, head_y + l), obg, ot);
                dl->AddLine(ImVec2(box_x, feet_y), ImVec2(box_x + l, feet_y), obg, ot);
                dl->AddLine(ImVec2(box_x, feet_y), ImVec2(box_x, feet_y - l), obg, ot);
                dl->AddLine(ImVec2(box_x + box_w, feet_y), ImVec2(box_x + box_w - l, feet_y), obg, ot);
                dl->AddLine(ImVec2(box_x + box_w, feet_y), ImVec2(box_x + box_w, feet_y - l), obg, ot);
                dl->AddLine(ImVec2(box_x, head_y), ImVec2(box_x + l, head_y), col_main, f_esp_thick);
                dl->AddLine(ImVec2(box_x, head_y), ImVec2(box_x, head_y + l), col_main, f_esp_thick);
                dl->AddLine(ImVec2(box_x + box_w, head_y), ImVec2(box_x + box_w - l, head_y), col_main, f_esp_thick);
                dl->AddLine(ImVec2(box_x + box_w, head_y), ImVec2(box_x + box_w, head_y + l), col_main, f_esp_thick);
                dl->AddLine(ImVec2(box_x, feet_y), ImVec2(box_x + l, feet_y), col_main, f_esp_thick);
                dl->AddLine(ImVec2(box_x, feet_y), ImVec2(box_x, feet_y - l), col_main, f_esp_thick);
                dl->AddLine(ImVec2(box_x + box_w, feet_y), ImVec2(box_x + box_w - l, feet_y), col_main, f_esp_thick);
                dl->AddLine(ImVec2(box_x + box_w, feet_y), ImVec2(box_x + box_w, feet_y - l), col_main, f_esp_thick);
            };
            switch (i_box_style) {
                case 0:
                    dl->AddRect(ImVec2(box_x - 1, head_y - 1), ImVec2(box_x + box_w + 1, feet_y + 1), IM_COL32(0,0,0,160), 0, 0, f_esp_thick);
                    dl->AddRect(ImVec2(box_x, head_y), ImVec2(box_x + box_w, feet_y), col_main, 0, 0, f_esp_thick);
                    break;
                case 1: draw_corner(); break;
                case 2:
                    dl->AddRectFilled(ImVec2(box_x, head_y), ImVec2(box_x + box_w, feet_y),
                        ImGui::ColorConvertFloat4ToU32(ImVec4(col_visible[0], col_visible[1], col_visible[2], 0.1f)), 1.0f);
                    draw_corner(); break;
                default: draw_corner(); break;
            }
        }

        // --- Skeleton ---
        if (b_esp_skel) {
            float ny = head_y + box_h * 0.08f, cy2 = head_y + box_h * 0.28f, py = head_y + box_h * 0.52f;
            float lsx = cx - box_w * 0.35f, rsx = cx + box_w * 0.35f;
            auto sl = [&](float x1, float y1, float x2, float y2) {
                dl->AddLine(ImVec2(x1,y1), ImVec2(x2,y2), IM_COL32(0,0,0,120), f_skel_thick + 1.2f);
                dl->AddLine(ImVec2(x1,y1), ImVec2(x2,y2), col_skel, f_skel_thick);
            };
            sl(cx, head_y + 6, cx, ny); sl(cx, ny, cx, cy2); sl(cx, cy2, cx, py);
            sl(cx, ny, lsx, ny + 4); sl(lsx, ny + 4, lsx - 8, cy2 + 10); sl(lsx - 8, cy2 + 10, lsx - 10, py - 2);
            sl(cx, ny, rsx, ny + 4); sl(rsx, ny + 4, rsx + 8, cy2 + 10); sl(rsx + 8, cy2 + 10, rsx + 10, py - 2);
            float ho = box_w * 0.18f, ko = box_w * 0.12f, ao = box_w * 0.15f;
            float ky = head_y + box_h * 0.75f;
            sl(cx, py, cx - ho, py + 4); sl(cx - ho, py + 4, cx - ko, ky); sl(cx - ko, ky, cx - ao, feet_y);
            sl(cx, py, cx + ho, py + 4); sl(cx + ho, py + 4, cx + ko, ky); sl(cx + ko, ky, cx + ao, feet_y);
            if (b_esp_head_dot) {
                dl->AddCircle(ImVec2(cx, head_y), 6.0f, IM_COL32(0,0,0,120), 16, f_skel_thick + 1.2f);
                dl->AddCircle(ImVec2(cx, head_y), 6.0f, col_skel, 16, f_skel_thick);
            }
        }

        // --- Draggable Labels (Rechtsklick = Reset einzelnes Element) ---
        if (b_esp_health) DragHealthBar(dl, f_health_ox, f_health_oy, cx, head_y, box_h, box_w);
        if (b_esp_name)   DragLabel(dl, 0, "Player_XYZ", col_name_c, f_name_ox, f_name_oy, DEF_NAME_OX, DEF_NAME_OY, cx, head_y, box_h, area_min, area_max);
        if (b_esp_dist)   DragLabel(dl, 1, "42m", IM_COL32(200, 200, 200, 230), f_dist_ox, f_dist_oy, DEF_DIST_OX, DEF_DIST_OY, cx, head_y, box_h, area_min, area_max);
        if (b_esp_weapon) DragLabel(dl, 2, "M4A1", col_weap, f_weapon_ox, f_weapon_oy, DEF_WEAPON_OX, DEF_WEAPON_OY, cx, head_y, box_h, area_min, area_max);
    }

    // ── Tab: Visuals ───────────────────────────────────────────
    inline void Tab1() {
        // ESP-Vorschau oben (volle Breite) mit Drag & Drop
        BeginCard("##esp_preview", T("ESP-Vorschau — Elemente mit Maus verschieben", "ESP Preview — drag elements with mouse"));
        {
            const float avail = ImGui::GetContentRegionAvail().x;
            const float preview_h = 260.0f;
            const ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::InvisibleButton("##preview_area", ImVec2(avail, preview_h));
            ImDrawList* dl = ImGui::GetWindowDrawList();
            // dark background
            dl->AddRectFilled(p, ImVec2(p.x + avail, p.y + preview_h), IM_COL32(8, 12, 22, 220), 6.0f);
            dl->AddRect(p, ImVec2(p.x + avail, p.y + preview_h), IM_COL32(30, 50, 80, 100), 6.0f);
            // hint text
            const char* hint = T("Links ziehen  |  Rechtsklick = Reset", "Left drag to move  |  Right-click = reset");
            const ImVec2 hs = ImGui::CalcTextSize(hint);
            dl->AddText(ImVec2(p.x + (avail - hs.x) * 0.5f, p.y + preview_h - 18), IM_COL32(255, 255, 255, 40), hint);
            // draw preview
            DrawEspPreview(dl, ImVec2(p.x + 10, p.y + 10), ImVec2(p.x + avail - 10, p.y + preview_h - 24));
        }
        EndCard();

        if (ImGui::BeginTable("##cols1", 2, ImGuiTableFlags_None)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            BeginCard("##c1_0_0", T("Spieler-ESP", "Player ESP"));
            Check(T("ESP aktiv", "ESP enabled"), &b_esp);
            CheckColor("Box", &b_esp_box, b_esp_box_col);
            CheckColor("Skeleton", &b_esp_skel, b_esp_skel_col);
            Check(T("Kopf-Kreis", "Head circle"), &b_esp_head_dot);
            CheckColor("Name", &b_esp_name, b_esp_name_col);
            CheckColor(T("Distanz", "Distance"), &b_esp_dist, b_esp_dist_col);
            CheckColor("Health-Bar", &b_esp_health, b_esp_health_col);
            CheckColor("Snaplines", &b_esp_snap, b_esp_snap_col);
            CheckColor(T("Waffe", "Weapon"), &b_esp_weapon, b_esp_weapon_col);
            CheckColor(T("Platten / Rüstung", "Plates / armor"), &b_esp_plates, b_esp_plates_col);
            EndCard();
            ImGui::TableSetColumnIndex(1);
            BeginCard("##c1_1_0", T("Stil", "Style"));
            Label(T("Box-Stil", "Box style")); Segment("##i_box_style", &i_box_style, i_box_style_items, IM_ARRAYSIZE(i_box_style_items));
            Color(T("Sichtbar", "Visible"), col_visible);
            Color(T("Nicht sichtbar", "Not visible"), col_hidden);
            Color("Team", col_team);
            Slider<int>(T("Render-Distanz", "Render distance"), &i_espdist, 0, 1000, "%d m");
            Slider<float>(T("Linienstärke", "Line thickness"), &f_esp_thick, 0.5f, 4.0f, "%.1f px");
            Slider<float>(T("Skeleton-Dicke", "Skeleton thickness"), &f_skel_thick, 0.5f, 5.0f, "%.1f px");
            if (ImGui::Button(T("Layout zuruecksetzen", "Reset layout"), ImVec2(-1, 0))) {
                f_name_ox = 0.0f; f_name_oy = -0.12f;
                f_dist_ox = 0.0f; f_dist_oy = 1.06f;
                f_weapon_ox = 0.0f; f_weapon_oy = 1.15f;
                f_health_ox = -0.30f; f_health_oy = 0.5f;
            }
            EndCard();
            BeginCard("##c1_1_1", "Radar");
            Check(T("Minimap-Overlay", "Minimap overlay"), &b_radar,
                T("Zeigt Spieler auf der Minimap", "Shows players on minimap"));
            ImGui::TextDisabled("%s", T("Passt sich automatisch an die Game-Minimap an", "Auto-fits to game minimap"));
            Slider<float>(T("Radar-Zoom", "Radar zoom"), &f_radar_zoom, 0.5f, 4.0f, "%.1f x");
            EndCard();
            ImGui::EndTable();
        }
    }

    // ── Tab: World ESP ─────────────────────────────────────────
    inline void Tab2() {
        if (ImGui::BeginTable("##cols2", 2, ImGuiTableFlags_None)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            BeginCard("##c2_0_0", T("World-ESP", "World ESP"));
            Check(T("World-ESP aktiv", "World ESP enabled"), &b_world);
            Slider<int>(T("Max. Distanz", "Max distance"), &i_world_dist, 10, 1000, "%d m");
            Check(T("Item-Namen", "Item names"), &b_world_names);
            Check(T("Distanz anzeigen", "Show distance"), &b_world_dist);
            Slider<int>(T("Textgröße", "Text size"), &i_world_font, 8, 20, "%d px");
            EndCard();
            BeginCard("##c2_0_f", T("Loot-Filter", "Loot filter"));
            { const char* it[] = { T("Alle", "All"), "Common+", "Rare+", "Epic+", "Legendary" };
              Combo(T("Min. Raritaet", "Min. rarity"), &i_loot_rarity, it, IM_ARRAYSIZE(it),
                T("Zeigt nur Items ab dieser Raritaet", "Shows only items of this rarity or higher")); }
            Check(T("Nur Waffen", "Weapons only"), &b_loot_weapons_only,
                T("Versteckt Munition, Cash, Platten etc.", "Hides ammo, cash, plates etc."));
            EndCard();
            BeginCard("##c2_0_1", T("Welt", "World"));
            CheckColor(T("Kaufstationen", "Buy stations"), &b_w_buystation, b_w_buystation_col);
            CheckColor(T("Fahrzeuge", "Vehicles"), &b_w_vehicles, b_w_vehicles_col);
            CheckColor("Supply Drops", &b_w_supply, b_w_supply_col);
            CheckColor(T("Gas / Zone", "Gas / zone"), &b_w_zone, b_w_zone_col);
            CheckColor(T("Claymores & Fallen", "Claymores & traps"), &b_w_traps, b_w_traps_col);
            CheckColor(T("Aufträge (Contracts)", "Contracts"), &b_w_contracts, b_w_contracts_col);
            EndCard();
            ImGui::TableSetColumnIndex(1);
            BeginCard("##c2_1_0", "Loot");
            CheckColor(T("Loot-Kisten", "Loot crates"), &b_w_crates, b_w_crates_col);
            CheckColor(T("Waffen", "Weapons"), &b_w_weapons, b_w_weapons_col);
            CheckColor(T("Munition", "Ammo"), &b_w_ammo, b_w_ammo_col);
            CheckColor(T("Rüstungsplatten", "Armor plates"), &b_w_plates, b_w_plates_col);
            CheckColor(T("Bargeld", "Cash"), &b_w_cash, b_w_cash_col);
            CheckColor("Killstreaks", &b_w_killstreaks, b_w_killstreaks_col);
            CheckColor("Self-Revive", &b_w_selfrevive, b_w_selfrevive_col);
            CheckColor(T("Gasmasken", "Gas masks"), &b_w_gasmask, b_w_gasmask_col);
            EndCard();
            ImGui::EndTable();
        }
    }

    // ── Tab: Miscellaneous ─────────────────────────────────────
    inline void Tab3() {
        // Update-Banner (gelb, volle Breite)
        if (offsetsync::g_update_available) {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.9f, 0.7f, 0.1f, 0.15f));
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.9f, 0.7f, 0.1f, 0.5f));
            ImGui::BeginChild("##update_banner", ImVec2(0, 52), true);
            ImGui::TextColored(ImVec4(1.f, 0.85f, 0.2f, 1.f), "  %s %s %s!",
                T("Update verfuegbar:", "Update available:"), "v", offsetsync::g_update_version);
            ImGui::SameLine(ImGui::GetWindowWidth() - 130);
            if (ImGui::Button(T("Herunterladen", "Download"), ImVec2(120, 28))) {
                ShellExecuteA(nullptr, "open", offsetsync::g_update_url, nullptr, nullptr, SW_SHOWNORMAL);
            }
            ImGui::EndChild();
            ImGui::PopStyleColor(2);
            ImGui::Spacing();
        }
        if (ImGui::BeginTable("##cols3", 2, ImGuiTableFlags_None)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            BeginCard("##c3_0_0", "Interface");
            Keybind(T("Menü-Taste", "Menu key"), &key_menu);
            Check("Watermark", &b_watermark);
            Check(T("FPS-Anzeige", "FPS counter"), &b_show_fps);
            EndCard();
            BeginCard("##c3_0_1", T("Web-Tools", "Web Tools"));
            ImGui::TextDisabled("%s", T("Oeffnet im Browser auf deinem Handy oder 2. Monitor", "Opens in your browser on phone or 2nd monitor"));
            if (Button("WebRadar", 1)) {
                ShellExecuteA(nullptr, "open", "https://zintixdma.com/radar", nullptr, nullptr, SW_SHOWNORMAL);
            }
            if (Button("WebMenu", 1)) {
                ShellExecuteA(nullptr, "open", "https://zintixdma.com/menu", nullptr, nullptr, SW_SHOWNORMAL);
            }
            EndCard();
            ImGui::TableSetColumnIndex(1);
            BeginCard("##c3_1_0", T("Sprache & Theme", "Language & theme"));
            Combo(T("Sprache", "Language"), &i_lang, i_lang_items, IM_ARRAYSIZE(i_lang_items));
            Color(T("Akzentfarbe", "Accent color"), col_accent);
            EndCard();
            ImGui::EndTable();
        }
    }

    // ── Tab: DMA ───────────────────────────────────────────────
    inline void Tab4() {
        if (ImGui::BeginTable("##cols4", 2, ImGuiTableFlags_None)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            BeginCard("##c4_0_0", T("DMA-Verbindung", "DMA connection"));
            { const char* tx[] = { T("Getrennt", "Disconnected"), T("Verbindet…", "Connecting…"), T("Verbunden", "Connected") }; Status("DMA Status", i_dma_state, tx[i_dma_state < 0 ? 0 : (i_dma_state > 2 ? 2 : i_dma_state)]); }
            { const char* it[] = { T("Automatisch", "Automatic"), "Captain DMA", "Screamer", "LeetDMA", T("Sonstiges", "Other") }; Combo(T("FPGA-Gerät", "FPGA device"), &i_dma_device, it, IM_ARRAYSIZE(it)); }
            Check("Auto-Reconnect", &b_dma_autoreconnect, T("Verbindet automatisch neu, wenn sie abbricht", "Reconnects automatically when it drops"));
            Slider<int>(T("Reconnect-Intervall", "Reconnect interval"), &i_dma_retry, 1, 30, "%d s");
            Slider<int>("Update-Rate", &i_dma_rate, 30, 500, "%d Hz");
            if (Button(T("DMA neu verbinden", "Reconnect DMA"), 1)) { /* TODO: Aktion */ }
            EndCard();
            BeginCard("##c4_0_1", "Overlay");
            Combo(T("Bildschirm", "Monitor"), &i_overlay_monitor, i_overlay_monitor_items_dyn, i_overlay_monitor_count);
            Label(T("Overlay-Modus", "Overlay mode")); { const char* it[] = { "Fuser", "2. Monitor", T("Fenster", "Window") }; Segment("##i_overlay_mode", &i_overlay_mode, it, IM_ARRAYSIZE(it)); }
            Slider<int>("Overlay FPS", &i_fps, 30, 360, "%d");
            Check("VSync", &b_vsync);
            Check("Streamproof", &b_overlay_streamproof);
            EndCard();
            ImGui::TableSetColumnIndex(1);
            BeginCard("##c4_1_0", T("Aim-Device", "Aim device"));
            { const char* tx[] = { T("Nicht gefunden", "Not found"), T("Verbindet…", "Connecting…"), T("Verbunden", "Connected") }; Status("Device Status", i_aimdev_state, tx[i_aimdev_state < 0 ? 0 : (i_aimdev_state > 2 ? 2 : i_aimdev_state)]); }
            // Auto-Detect: zeigt nur was erkannt wurde
            { char devinfo[128]; snprintf(devinfo, sizeof(devinfo), "%s  (%s)", i_aimdev_items[i_aimdev < 0 ? 4 : (i_aimdev > 6 ? 4 : i_aimdev)], s_aimdev_port[0] ? s_aimdev_port : "-"); ImGui::TextDisabled("%s", devinfo); }
            if (i_aimdev == 5) Slider<float>("Stick Strength", &f_makcu_strength, 0.3f, 3.0f, "%.1f");
            EndCard();
            BeginCard("##c4_1_1", T("Spiel-Auflösung", "Game resolution"));
            Combo(T("Auflösung", "Resolution"), &i_game_res, i_game_res_items, IM_ARRAYSIZE(i_game_res_items));
            Slider<int>("In-Game FOV", &i_game_fov, 60, 120, "%d °");
            EndCard();
            ImGui::EndTable();
        }
    }

    // ── Tab: Configuration ─────────────────────────────────────
    inline void Tab5() {
        if (ImGui::BeginTable("##cols5", 2, ImGuiTableFlags_None)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            BeginCard("##c5_0_0", "Profile");
            Combo("Profil", &i_profile, i_profile_items, IM_ARRAYSIZE(i_profile_items));
            Input(T("Config-Name", "Config name"), s_cfgname, sizeof(s_cfgname));
            if (Button(T("Lokal speichern", "Save local"), 1)) {
                g_save_local_pending = true;
            }
            EndCard();
            BeginCard("##c5_0_1", T("Cloud-Configs", "Cloud configs"));
            ImGui::TextDisabled("%s", T("Teile deine Config mit anderen Spielern", "Share your config with other players"));
            // Share: Config hochladen
            if (Button(T("Config teilen (Share-ID)", "Share config (get ID)"), 1)) {
                g_share_pending = true;
                // HTTP POST wird in Main-Loop gemacht (nicht im UI-Thread blockieren)
            }
            if (g_share_id[0]) {
                ImGui::Spacing();
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.314f, 0.667f, 1.0f, 1.0f));
                char share_txt[64]; snprintf(share_txt, sizeof(share_txt), "Share-ID: %s", g_share_id);
                ImGui::TextUnformatted(share_txt);
                ImGui::PopStyleColor();
                ImGui::TextDisabled("%s", T("Andere geben diese ID ein um deine Config zu laden", "Others enter this ID to load your config"));
            }
            ImGui::Spacing();
            // Load: Config per ID laden
            Input(T("Share-ID eingeben", "Enter share ID"), s_load_id, sizeof(s_load_id));
            if (Button(T("Config laden (von ID)", "Load config (from ID)"))) {
                g_load_pending = true;
            }
            if (g_load_status[0]) ImGui::TextDisabled("%s", g_load_status);
            EndCard();
            ImGui::TableSetColumnIndex(1);
            BeginCard("##c5_1_0", "Info");
            ImGui::TextDisabled("%s", "ZINTIX · Call of Duty");
            Status(T("Lizenz", "License"), g_license_valid ? 2 : 0, g_license_status);
            if (Button(T("Dashboard oeffnen", "Open Dashboard"), 1)) {
                ShellExecuteA(nullptr, "open", "https://zintixdma.com/dashboard", nullptr, nullptr, SW_SHOWNORMAL);
            }
            if (Button("Unload", 2)) { /* TODO: Aktion */ }
            EndCard();
            ImGui::EndTable();
        }
    }

    // ── Menü ────────────────────────────────────────────────────
    inline void Render() {
        static int tab = 0;
        const char* const tabs[] = { "Aimbot", "Visuals", T("World-ESP", "World ESP"), "Misc", "DMA", "Config" };
        ImGui::SetNextWindowSize(ImVec2(1020.0f, 640.0f), ImGuiCond_FirstUseEver);
        ImGui::Begin("Zintix", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoResize);

        // --- Header mit Logo und Tabs ---
        ImDrawList* wdl = ImGui::GetWindowDrawList();
        ImVec2 wp = ImGui::GetWindowPos();
        float ww = ImGui::GetWindowWidth();
        // Subtiler Gradient oben (Glass-Highlight)
        wdl->AddRectFilledMultiColor(wp, ImVec2(wp.x + ww, wp.y + 50),
            IM_COL32(40, 80, 160, 25), IM_COL32(20, 50, 120, 15),
            IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));

        // Logo
        if (g_font_title) ImGui::PushFont(g_font_title);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.314f, 0.667f, 1.0f, 1.0f));
        ImGui::TextUnformatted("ZINTIX");
        ImGui::PopStyleColor();
        if (g_font_title) ImGui::PopFont();

        // Tabs
        for (int i = 0; i < IM_ARRAYSIZE(tabs); i++) { ImGui::SameLine(); if (TabButton(tabs[i], tab == i)) tab = i; }
        ImGui::SameLine(ImGui::GetWindowWidth() - 92.0f); if (LangButton("DE", g_lang == 0)) g_lang = 0;
        ImGui::SameLine(0.0f, 4.0f); if (LangButton("EN", g_lang == 1)) g_lang = 1;

        // Separator: subtile Linie statt harter Trennung
        ImVec2 sp = ImGui::GetCursorScreenPos();
        wdl->AddRectFilledMultiColor(ImVec2(sp.x, sp.y), ImVec2(sp.x + ww - 40, sp.y + 1),
            IM_COL32(80, 150, 255, 60), IM_COL32(40, 80, 160, 20),
            IM_COL32(40, 80, 160, 20), IM_COL32(80, 150, 255, 60));
        ImGui::Dummy(ImVec2(0, 6));

        ImGui::BeginChild("##content", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None);
        // Tab-Titel
        if (g_font_title) ImGui::PushFont(g_font_title);
        ImGui::TextUnformatted(tabs[tab]);
        if (g_font_title) ImGui::PopFont();
        ImGui::Spacing();
        switch (tab) {
            case 0: Tab0(); break;
            case 1: Tab1(); break;
            case 2: Tab2(); break;
            case 3: Tab3(); break;
            case 4: Tab4(); break;
            case 5: Tab5(); break;
        }
        ImGui::EndChild();
        ImGui::End();
    }

} // namespace zx
