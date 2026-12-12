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

    // ── Sprache (0 = Deutsch, 1 = English) — umschaltbar oben rechts im Menü ──
    inline int g_lang = 0;
    inline const char* T(const char* de, const char* en) { return g_lang ? en : de; }

    // ── Einstellungen ───────────────────────────────────────────
    inline bool  b_aimbot = true;
    inline int   i_aimkey = 0;
    inline const char* const i_aimkey_items[] = { "Rechte Maustaste", "Linke Maustaste", "Maus 4", "Maus 5", "Shift" };
    inline int   i_aim_fov = 60;
    inline bool  b_draw_fov = true;
    inline int   i_smooth_mode = 0;
    inline const char* const i_smooth_mode_items[] = { "Advanced", "Basic", "Aim path" };
    inline float f_curve[25] = {};
    inline int   i_aimspeed = 65;
    inline int   i_smooth = 35;
    inline bool  b_predict = true;
    inline int   i_rcs = 50;
    inline int   i_priority = 0;
    inline const char* const i_priority_items[] = { "Nächste zum Fadenkreuz", "Nächste Distanz", "Wenigste HP" };
    inline bool  b_bones[4] = { true, false, false, false };
    inline const char* const b_bones_items[] = { "Kopf", "Hals", "Brust", "Becken" };
    inline int   i_maxdist = 300;
    inline bool  b_vischeck = true;
    inline bool  b_ignore_team = true;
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
    inline const char* const i_box_style_items[] = { "2D", "Corner", "3D" };
    inline float col_visible[4] = { 0.184f, 0.608f, 1.0f, 1.0f };
    inline float col_hidden[4] = { 0.937f, 0.267f, 0.267f, 1.0f };
    inline float col_team[4] = { 0.29f, 0.871f, 0.502f, 1.0f };
    inline int   i_espdist = 500;
    inline float f_esp_thick = 1.5f;
    inline float f_skel_thick = 1.5f;
    inline bool  b_radar = true;
    inline int   i_radar_size = 220;
    inline float f_radar_zoom = 1.5f;
    inline bool  b_world = true;
    inline int   i_world_dist = 250;
    inline bool  b_world_names = true;
    inline bool  b_world_dist = true;
    inline int   i_world_font = 12;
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
    inline const char* const i_aimdev_items[] = { "KMBox B+", "KMBox Net", "Makcu", "Arduino (Serial)", "Keins" };
    inline char  s_aimdev_port[64] = "COM3";
    inline int   i_aimdev_baud = 0;
    inline const char* const i_aimdev_baud_items[] = { "115200", "4000000", "9600" };
    inline int   i_overlay_monitor = 1;
    inline const char* const i_overlay_monitor_items[] = { "Monitor 1 (2560×1440)", "Monitor 2 (1920×1080)", "Monitor 3 (1920×1080)" };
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

    // ── Theme-Farben für eigene Widgets ─────────────────────────
    inline ImU32 ColAccent  = IM_COL32(47, 155, 255, 255);
    inline ImU32 ColAccent2 = IM_COL32(22, 133, 229, 255);
    inline ImU32 ColTrack   = IM_COL32(31, 48, 73, 255);
    inline ImU32 ColKnob    = IM_COL32(234, 243, 255, 255);
    inline ImU32 ColOff     = IM_COL32(43, 68, 102, 255);
    inline ImU32 ColCheck   = IM_COL32(4, 16, 31, 255);
    inline ImU32 ColText3   = IM_COL32(127, 147, 173, 255);
    inline ImU32 ColTabOn   = IM_COL32(93, 177, 255, 255);
    inline ImU32 ColButton  = IM_COL32(19, 35, 60, 255);
    inline ImU32 ColNav     = IM_COL32(11, 20, 35, 255);
    inline float TrackH = 4.0f, Knob = 14.0f;

    // ── Stil ────────────────────────────────────────────────────
    inline void ApplyStyle() {
        ImGuiStyle& s = ImGui::GetStyle();
        s.WindowRounding = 12.0f; s.ChildRounding = 10.0f; s.FrameRounding = 7.0f;
        s.PopupRounding = 7.0f; s.GrabRounding = 7.0f; s.ScrollbarRounding = 12.0f; s.TabRounding = 7.0f;
        s.WindowBorderSize = 1.0f; s.ChildBorderSize = 1.0f; s.FrameBorderSize = 1.0f; s.PopupBorderSize = 1.0f;
        s.WindowPadding = ImVec2(18.0f, 18.0f); s.FramePadding = ImVec2(11.0f, 8.0f);
        s.ItemSpacing = ImVec2(9.0f, 4.0f); s.ItemInnerSpacing = ImVec2(8.0f, 6.0f);
        s.GrabMinSize = 14.0f; s.ScrollbarSize = 10.0f; s.WindowTitleAlign = ImVec2(0.5f, 0.5f);
        ImVec4* c = s.Colors;
        c[ImGuiCol_WindowBg]             = ImVec4(0.027f, 0.051f, 0.102f, 1.0f);
        c[ImGuiCol_ChildBg]              = ImVec4(0.059f, 0.102f, 0.173f, 1.0f);
        c[ImGuiCol_PopupBg]              = ImVec4(0.059f, 0.102f, 0.173f, 1.0f);
        c[ImGuiCol_Border]               = ImVec4(0.122f, 0.188f, 0.286f, 1.0f);
        c[ImGuiCol_BorderShadow]         = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_Text]                 = ImVec4(0.765f, 0.831f, 0.918f, 1.0f);
        c[ImGuiCol_TextDisabled]         = ImVec4(0.498f, 0.576f, 0.678f, 1.0f);
        c[ImGuiCol_FrameBg]              = ImVec4(0.043f, 0.082f, 0.149f, 1.0f);
        c[ImGuiCol_FrameBgHovered]       = ImVec4(0.094f, 0.133f, 0.2f, 1.0f);
        c[ImGuiCol_FrameBgActive]        = ImVec4(0.129f, 0.169f, 0.235f, 1.0f);
        c[ImGuiCol_TitleBg]              = ImVec4(0.043f, 0.078f, 0.137f, 1.0f);
        c[ImGuiCol_TitleBgActive]        = ImVec4(0.043f, 0.078f, 0.137f, 1.0f);
        c[ImGuiCol_MenuBarBg]            = ImVec4(0.043f, 0.078f, 0.137f, 1.0f);
        c[ImGuiCol_ScrollbarBg]          = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_ScrollbarGrab]        = ImVec4(0.169f, 0.267f, 0.4f, 1.0f);
        c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.243f, 0.337f, 0.459f, 1.0f);
        c[ImGuiCol_ScrollbarGrabActive]  = ImVec4(0.184f, 0.608f, 1.0f, 1.0f);
        c[ImGuiCol_CheckMark]            = ImVec4(0.184f, 0.608f, 1.0f, 1.0f);
        c[ImGuiCol_SliderGrab]           = ImVec4(0.918f, 0.953f, 1.0f, 1.0f);
        c[ImGuiCol_SliderGrabActive]     = ImVec4(0.184f, 0.608f, 1.0f, 1.0f);
        c[ImGuiCol_Button]               = ImVec4(0.075f, 0.137f, 0.235f, 1.0f);
        c[ImGuiCol_ButtonHovered]        = ImVec4(0.141f, 0.204f, 0.298f, 1.0f);
        c[ImGuiCol_ButtonActive]         = ImVec4(0.184f, 0.608f, 1.0f, 0.55f);
        c[ImGuiCol_Header]               = ImVec4(0.184f, 0.608f, 1.0f, 0.18f);
        c[ImGuiCol_HeaderHovered]        = ImVec4(0.184f, 0.608f, 1.0f, 0.26f);
        c[ImGuiCol_HeaderActive]         = ImVec4(0.184f, 0.608f, 1.0f, 0.34f);
        c[ImGuiCol_Separator]            = ImVec4(0.122f, 0.188f, 0.286f, 1.0f);
        c[ImGuiCol_SeparatorHovered]     = ImVec4(0.184f, 0.608f, 1.0f, 0.6f);
        c[ImGuiCol_SeparatorActive]      = ImVec4(0.184f, 0.608f, 1.0f, 1.0f);
        c[ImGuiCol_Tab]                  = ImVec4(0.043f, 0.078f, 0.137f, 1.0f);
        c[ImGuiCol_TabHovered]           = ImVec4(0.075f, 0.137f, 0.235f, 1.0f);
        c[ImGuiCol_TabSelected]          = ImVec4(0.075f, 0.137f, 0.235f, 1.0f);
        c[ImGuiCol_TabSelectedOverline]  = ImVec4(0.184f, 0.608f, 1.0f, 1.0f);
        c[ImGuiCol_PlotLines]            = ImVec4(0.184f, 0.608f, 1.0f, 1.0f);
        c[ImGuiCol_PlotHistogram]        = ImVec4(0.184f, 0.608f, 1.0f, 1.0f);
        c[ImGuiCol_TextSelectedBg]       = ImVec4(0.184f, 0.608f, 1.0f, 0.35f);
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
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), *v ? ColAccent : ColOff, h * 0.5f);
        dl->AddCircleFilled(ImVec2(*v ? p.x + w - k - 2.0f : p.x + k + 2.0f, p.y + h * 0.5f), k, ColKnob);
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
        dl->AddRectFilled(ImVec2(x0, y - TrackH * 0.5f), ImVec2(x1, y + TrackH * 0.5f), ColTrack, TrackH);
        dl->AddRectFilledMultiColor(ImVec2(x0, y - TrackH * 0.5f), ImVec2(xk, y + TrackH * 0.5f), ColAccent, ColAccent2, ColAccent2, ColAccent);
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
        size_t pos = 0;
        for (int i = 0; i < n && pos < sizeof(pv) - 1; i++) {
            if (!v[i]) continue;
            if (pos > 0 && pos + 2 < sizeof(pv) - 1) { pv[pos++] = ','; pv[pos++] = ' '; pv[pos] = '\0'; }
            const size_t left = sizeof(pv) - 1 - pos, len = strlen(items[i]);
            const size_t cp = len < left ? len : left;
            memcpy(pv + pos, items[i], cp); pos += cp; pv[pos] = '\0';
        }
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
        static ImGuiID waiting_id = 0;
        const ImGuiID cur_id = ImGui::GetID(label);
        const bool wait = waiting_id == cur_id;
        const char* txt = wait ? "..." : KeyName(*vk);
        const float w = ImGui::CalcTextSize(txt).x + 26.0f;
        Label(label); RightAlign(w); ImGui::PushID(label);
        if (ImGui::Button(txt, ImVec2(w, 0.0f))) { waiting_id = cur_id; for (int k = 1; k < 0xFF; k++) GetAsyncKeyState(k); }
        ImGui::PopID(); Tip(tip);
        if (wait) for (int k = 0x02; k < 0xFF; k++) if (GetAsyncKeyState(k) & 1) { if (k != 0x1B) *vk = k; waiting_id = 0; return true; }
        return false;
    }
    inline bool Input(const char* label, char* buf, size_t size, const char* tip = nullptr) {
        const float w = ImGui::GetContentRegionAvail().x * 0.46f;
        Label(label); RightAlign(w); ImGui::SetNextItemWidth(w);
        ImGui::PushID(label); const bool r = ImGui::InputText("##v", buf, size); ImGui::PopID(); Tip(tip); return r;
    }
    inline bool Button(const char* label, int style = 0) {
        if (style == 1) { ImGui::PushStyleColor(ImGuiCol_Button, ImGui::ColorConvertU32ToFloat4(ColAccent)); ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(ColCheck)); }
        if (style == 2) { ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.15f, 0.15f, 0.55f)); ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.99f, 0.65f, 0.65f, 1.0f)); }
        const bool r = ImGui::Button(label, ImVec2(-FLT_MIN, 0.0f));
        if (style) ImGui::PopStyleColor(2);
        return r;
    }
    inline bool BeginCard(const char* id, const char* title) {
        const bool open = ImGui::BeginChild(id, ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
        if (title && title[0]) { ImGui::TextUnformatted(title); ImGui::Spacing(); }
        return open;
    }
    inline void EndCard() { ImGui::EndChild(); }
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
        const ImVec2 sz(width > 0.0f ? width : ImGui::CalcTextSize(label).x + 26.0f, ImGui::GetFrameHeight() + 8.0f);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const bool r = ImGui::InvisibleButton(label, sz);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if (active) dl->AddRectFilled(ImVec2(p.x + 8.0f, p.y + sz.y - 3.0f), ImVec2(p.x + sz.x - 8.0f, p.y + sz.y), ColAccent, 2.0f);
        const ImVec2 ts = ImGui::CalcTextSize(label);
        dl->AddText(ImVec2(p.x + (sz.x - ts.x) * 0.5f, p.y + (sz.y - ts.y) * 0.5f), active ? ColTabOn : ColText3, label);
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
            BeginCard("##c0_1_0", "Smoothing");
            Segment("##i_smooth_mode", &i_smooth_mode, i_smooth_mode_items, IM_ARRAYSIZE(i_smooth_mode_items));
            ImGui::TextDisabled("%s", "Curve preview"); ImGui::PlotLines("##f_curve", f_curve, IM_ARRAYSIZE(f_curve), 0, nullptr, -1.0f, 1.0f, ImVec2(-FLT_MIN, 92.0f));
            Slider<int>("Aim Speed", &i_aimspeed, 0, 100, "%d%%");
            Slider<int>("Smoothness", &i_smooth, 1, 100, "%d%%");
            Check("Prediction", &b_predict);
            Slider<int>("Recoil Control", &i_rcs, 0, 100, "%d%%");
            EndCard();
            ImGui::EndTable();
        }
    }

    // ── Tab: Visuals ───────────────────────────────────────────
    inline void Tab1() {
        if (ImGui::BeginTable("##cols1", 2, ImGuiTableFlags_None)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            BeginCard("##c1_0_0", T("Spieler-ESP", "Player ESP"));
            Check(T("ESP aktiv", "ESP enabled"), &b_esp);
            CheckColor("Box", &b_esp_box, b_esp_box_col);
            CheckColor("Skeleton", &b_esp_skel, b_esp_skel_col);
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
            EndCard();
            BeginCard("##c1_1_1", "Radar");
            Check("2D-Radar", &b_radar);
            Slider<int>(T("Radar-Größe", "Radar size"), &i_radar_size, 120, 400, "%d px");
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
        if (ImGui::BeginTable("##cols3", 2, ImGuiTableFlags_None)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            BeginCard("##c3_0_0", "Interface");
            Keybind(T("Menü-Taste", "Menu key"), &key_menu);
            Check("Watermark", &b_watermark);
            Check(T("FPS-Anzeige", "FPS counter"), &b_show_fps);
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
            Combo(T("Bildschirm", "Monitor"), &i_overlay_monitor, i_overlay_monitor_items, IM_ARRAYSIZE(i_overlay_monitor_items));
            Label(T("Overlay-Modus", "Overlay mode")); { const char* it[] = { "Fuser", "2. Monitor", T("Fenster", "Window") }; Segment("##i_overlay_mode", &i_overlay_mode, it, IM_ARRAYSIZE(it)); }
            Slider<int>("Overlay FPS", &i_fps, 30, 360, "%d");
            Check("VSync", &b_vsync);
            Check("Streamproof", &b_overlay_streamproof);
            EndCard();
            ImGui::TableSetColumnIndex(1);
            BeginCard("##c4_1_0", T("Aim-Device", "Aim device"));
            { const char* tx[] = { T("Nicht gefunden", "Not found"), T("Verbindet…", "Connecting…"), T("Verbunden", "Connected") }; Status("Device Status", i_aimdev_state, tx[i_aimdev_state < 0 ? 0 : (i_aimdev_state > 2 ? 2 : i_aimdev_state)]); }
            { const char* it[] = { "KMBox B+", "KMBox Net", "Makcu", "Arduino (Serial)", T("Keins", "None") }; Combo("Aim Device", &i_aimdev, it, IM_ARRAYSIZE(it)); }
            Input(T("COM-Port / IP", "COM port / IP"), s_aimdev_port, sizeof(s_aimdev_port));
            Combo("Baudrate", &i_aimdev_baud, i_aimdev_baud_items, IM_ARRAYSIZE(i_aimdev_baud_items));
            if (Button(T("Device verbinden", "Connect device"))) { /* TODO: Aktion */ }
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
            if (Button(T("Config speichern", "Save config"), 1)) { /* TODO: Aktion */ }
            if (Button(T("Config laden", "Load config"))) { /* TODO: Aktion */ }
            EndCard();
            ImGui::TableSetColumnIndex(1);
            BeginCard("##c5_1_0", "Info");
            ImGui::TextDisabled("%s", "Zintix · Call of Duty · Build 1.0");
            Label(T("Lizenz", "License")); ImGui::ProgressBar(0.72f, ImVec2(-FLT_MIN, 6.0f), "");
            if (Button("Unload", 2)) { /* TODO: Aktion */ }
            EndCard();
            ImGui::EndTable();
        }
    }

    // ── Menü ────────────────────────────────────────────────────
    inline void Render() {
        static int tab = 0;
        const char* const tabs[] = { "Aimbot", "Visuals", T("World-ESP", "World ESP"), "Miscellaneous", "DMA", "Configuration" };
        ImGui::SetNextWindowSize(ImVec2(1000.0f, 620.0f), ImGuiCond_FirstUseEver);
        ImGui::Begin("Zintix", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar);
        ImGui::TextUnformatted("[ZX]  Zintix");
        for (int i = 0; i < IM_ARRAYSIZE(tabs); i++) { ImGui::SameLine(); if (TabButton(tabs[i], tab == i)) tab = i; }
        ImGui::SameLine(ImGui::GetWindowWidth() - 92.0f); if (LangButton("DE", g_lang == 0)) g_lang = 0;
        ImGui::SameLine(0.0f, 4.0f); if (LangButton("EN", g_lang == 1)) g_lang = 1;
        ImGui::Separator();
        ImGui::BeginChild("##content", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None);
        ImGui::SetWindowFontScale(1.5f); ImGui::TextUnformatted(tabs[tab]); ImGui::SetWindowFontScale(1.0f); ImGui::Spacing();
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
