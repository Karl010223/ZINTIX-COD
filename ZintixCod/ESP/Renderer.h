// ESP-Renderer: Spieler-Loop mit Server-Culling-Awareness, alle ESP-Elemente.
// Zeichnet ueber ImGui-DrawList (overlay). Kein eigener Fenster-Code.
//
// Server-Culling: der WZ-Server streamt nur Spieler in Reichweite.
// Ferne Spieler haben eine eingefrorene oder 0/0/0-Position.
// Der CullTracker erkennt das am Alter der letzten Positionsaenderung.
// Stale Spieler werden entweder gar nicht oder mit reduzierter Opazitaet gezeichnet.
#pragma once
#include "CodSDK.h"
#include "Entities.h"
#include "EspMath.h"
#include "imgui.h"
#include <cstdio>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <mutex>
#include <atomic>

// forward: settings aus zintix_menu.h (globals)
// alle inline-variablen die der renderer braucht
namespace zx {
	// aimbot
	extern bool  b_aimbot;
	extern int   i_aim_fov;
	extern bool  b_draw_fov;
	// player esp
	extern bool  b_esp, b_esp_box, b_esp_skel, b_esp_name, b_esp_dist, b_esp_health;
	extern bool  b_esp_snap, b_esp_weapon, b_esp_plates;
	extern float b_esp_box_col[4], b_esp_skel_col[4], b_esp_name_col[4], b_esp_dist_col[4];
	extern float b_esp_health_col[4], b_esp_snap_col[4], b_esp_weapon_col[4], b_esp_plates_col[4];
	extern float col_visible[4], col_hidden[4], col_team[4];
	extern int   i_box_style, i_espdist;
	extern float f_esp_thick, f_skel_thick;
	extern int   i_name_pos, i_dist_pos, i_health_pos;
	extern bool  b_esp_head_dot;
	extern bool  b_vischeck, b_ignore_team;
	// radar
	extern bool  b_radar;
	extern int   i_radar_size;
	extern float f_radar_zoom;
	// world esp
	extern bool  b_world;
	extern int   i_world_dist;
	extern bool  b_world_names, b_world_dist;
	extern int   i_world_font;
	extern bool  b_w_crates, b_w_weapons, b_w_ammo, b_w_plates, b_w_cash;
	extern bool  b_w_killstreaks, b_w_selfrevive, b_w_gasmask;
	extern bool  b_w_buystation, b_w_vehicles, b_w_supply;
	extern bool  b_w_zone, b_w_traps, b_w_contracts;
	extern float b_w_crates_col[4], b_w_weapons_col[4], b_w_ammo_col[4], b_w_plates_col[4];
	extern float b_w_cash_col[4], b_w_killstreaks_col[4], b_w_selfrevive_col[4];
	extern float b_w_gasmask_col[4], b_w_buystation_col[4], b_w_vehicles_col[4];
	extern float b_w_supply_col[4], b_w_zone_col[4], b_w_traps_col[4], b_w_contracts_col[4];
}

namespace esp {

// --- helpers ---

inline ImU32 col4(const float c[4]) { return ImGui::ColorConvertFloat4ToU32(ImVec4(c[0], c[1], c[2], c[3])); }
inline ImU32 col4a(const float c[4], float a) { return ImGui::ColorConvertFloat4ToU32(ImVec4(c[0], c[1], c[2], c[3] * a)); }

// globale kamera-position (ueberlebt einzelne fehlgeschlagene reads)
// atomarer copy: render-thread liest snapshot, esp-thread schreibt per store()
inline std::atomic<float> g_w2s_cam_x{}, g_w2s_cam_y{}, g_w2s_cam_z{};
inline void store_w2s_camera(const cod::Vec3& c) {
	g_w2s_cam_x.store(c.x, std::memory_order_relaxed);
	g_w2s_cam_y.store(c.y, std::memory_order_relaxed);
	g_w2s_cam_z.store(c.z, std::memory_order_release);
}
inline cod::Vec3 load_w2s_camera() {
	float z = g_w2s_cam_z.load(std::memory_order_acquire);
	return { g_w2s_cam_x.load(std::memory_order_relaxed),
	         g_w2s_cam_y.load(std::memory_order_relaxed), z };
}

// w2s wrapper: 3-arg version fuer draw-funktionen die keine cam bekommen
inline bool w2s(const cod::RefDef& ref, const cod::Vec3& world, Vec2i& out) {
	const cod::Vec3 cam = load_w2s_camera();
	return w2s_cam(ref, cam, world, out);
}

// vis-check: liest das bit aus visible_client_bits (1 = sichtbar fuer den lokalen spieler)
inline bool is_visible(cod::ReadFn fn, void* ctx, std::uint64_t client_info, int slot)
{
	if (!client_info || slot < 0 || slot >= cod::kMaxSlots) return false;
	const std::uint64_t base_addr = client_info + cod::local::visible_client_bits;
	const int byte_idx = slot / 8;
	const int bit_idx  = slot % 8;
	const std::uint8_t byte = cod::rd<std::uint8_t>(fn, ctx, base_addr + byte_idx);
	return (byte >> bit_idx) & 1;
}

// waffen-name aus weapon_definitions
inline void get_weapon_name(cod::ReadFn fn, void* ctx, std::uint64_t base,
	std::uint64_t player_addr, char* out, int out_size)
{
	out[0] = '\0';
	if (!cod::globals::weapon_definitions) return; // UNBEKANNT fuer diesen Build
	const auto widx = cod::rd<std::uint16_t>(fn, ctx, player_addr + cod::player::weapon_index);
	if (widx == 0 || widx > 2000) return;
	const std::uint64_t defs = base + cod::globals::weapon_definitions;
	const std::uint64_t entry = cod::rd<std::uint64_t>(fn, ctx, defs + static_cast<std::uint64_t>(widx) * 8);
	if (!cod::is_heap(entry)) return;
	fn(ctx, entry, out, out_size - 1);
	out[out_size - 1] = '\0';
	for (int i = 0; out[i]; ++i) {
		if (out[i] < 32 || out[i] > 126) { out[i] = '\0'; break; }
	}
}

// stance-hoehe in zoll
inline float stance_height(std::uint8_t stance)
{
	switch (stance) {
		case 0: return 70.0f;  // stehend
		case 1: return 50.0f;  // hockend
		case 2: return 20.0f;  // liegend
		default: return 70.0f;
	}
}

// --- drawing ---

inline void draw_box_2d(ImDrawList* dl, const Box2D& b, ImU32 col, float thick)
{
	// outline fuer lesbarkeit
	dl->AddRect(ImVec2(b.x - 1, b.y - 1), ImVec2(b.x + b.w + 1, b.y + b.h + 1), IM_COL32(0, 0, 0, 100), 0.0f, 0, thick);
	dl->AddRect(ImVec2(b.x, b.y), ImVec2(b.x + b.w, b.y + b.h), col, 0.0f, 0, thick);
}

inline void draw_box_corner(ImDrawList* dl, const Box2D& b, ImU32 col, float thick)
{
	const Corner c = calc_corners(b);
	const ImU32 bg = IM_COL32(0, 0, 0, 160);
	// draw all shadow lines first (single pass = no overlap artifacts)
	const float ot = thick + 1.5f;
	dl->AddLine(ImVec2(c.tl.x, c.tl.y), ImVec2(c.tl.x + c.len, c.tl.y), bg, ot);
	dl->AddLine(ImVec2(c.tl.x, c.tl.y), ImVec2(c.tl.x, c.tl.y + c.len), bg, ot);
	dl->AddLine(ImVec2(c.tr.x, c.tr.y), ImVec2(c.tr.x - c.len, c.tr.y), bg, ot);
	dl->AddLine(ImVec2(c.tr.x, c.tr.y), ImVec2(c.tr.x, c.tr.y + c.len), bg, ot);
	dl->AddLine(ImVec2(c.bl.x, c.bl.y), ImVec2(c.bl.x + c.len, c.bl.y), bg, ot);
	dl->AddLine(ImVec2(c.bl.x, c.bl.y), ImVec2(c.bl.x, c.bl.y - c.len), bg, ot);
	dl->AddLine(ImVec2(c.br.x, c.br.y), ImVec2(c.br.x - c.len, c.br.y), bg, ot);
	dl->AddLine(ImVec2(c.br.x, c.br.y), ImVec2(c.br.x, c.br.y - c.len), bg, ot);
	// then all color lines (clean, no double-draw)
	dl->AddLine(ImVec2(c.tl.x, c.tl.y), ImVec2(c.tl.x + c.len, c.tl.y), col, thick);
	dl->AddLine(ImVec2(c.tl.x, c.tl.y), ImVec2(c.tl.x, c.tl.y + c.len), col, thick);
	dl->AddLine(ImVec2(c.tr.x, c.tr.y), ImVec2(c.tr.x - c.len, c.tr.y), col, thick);
	dl->AddLine(ImVec2(c.tr.x, c.tr.y), ImVec2(c.tr.x, c.tr.y + c.len), col, thick);
	dl->AddLine(ImVec2(c.bl.x, c.bl.y), ImVec2(c.bl.x + c.len, c.bl.y), col, thick);
	dl->AddLine(ImVec2(c.bl.x, c.bl.y), ImVec2(c.bl.x, c.bl.y - c.len), col, thick);
	dl->AddLine(ImVec2(c.br.x, c.br.y), ImVec2(c.br.x - c.len, c.br.y), col, thick);
	dl->AddLine(ImVec2(c.br.x, c.br.y), ImVec2(c.br.x, c.br.y - c.len), col, thick);
}

// body-fitted 3D-box: benutzt bone-positionen (kopf, becken) fuer die vertikale,
// und berechnet die breite proportional zur hoehe. wenn bones fehlen, fallback auf stance.
inline void draw_box_3d(ImDrawList* dl, const cod::RefDef& ref,
	cod::ReadFn fn, void* ctx, std::uint64_t bone_base,
	int slot, const cod::Vec3& pos, float stance_h, ImU32 col, float thick)
{
	// bone-basierte eckpunkte: kopf oben, becken mitte, fuesse unten
	cod::Vec3 head = get_bone_pos_safe(fn, ctx, bone_base, slot, cod::bone::head, pos, stance_h);
	cod::Vec3 pelvis = get_bone_pos_safe(fn, ctx, bone_base, slot, cod::bone::pelvis, pos, stance_h);
	cod::Vec3 feet = pos; // fuesse = spielerposition

	// breite: 30% der koerperhoehe (zoll), mindestens 10
	const float body_h = head.z - feet.z;
	const float wh = (body_h > 10.0f ? body_h * 0.15f : 5.0f);

	cod::Vec3 corners[8] = {
		{ feet.x - wh, feet.y - wh, feet.z },
		{ feet.x + wh, feet.y - wh, feet.z },
		{ feet.x + wh, feet.y + wh, feet.z },
		{ feet.x - wh, feet.y + wh, feet.z },
		{ head.x - wh, head.y - wh, head.z },
		{ head.x + wh, head.y - wh, head.z },
		{ head.x + wh, head.y + wh, head.z },
		{ head.x - wh, head.y + wh, head.z },
	};
	Vec2i pts[8];
	bool ok[8];
	for (int i = 0; i < 8; ++i)
		ok[i] = w2s(ref, corners[i], pts[i]);

	auto line3d = [&](int a, int b2) {
		if (ok[a] && ok[b2]) {
			dl->AddLine(ImVec2(pts[a].x, pts[a].y), ImVec2(pts[b2].x, pts[b2].y), IM_COL32(0, 0, 0, 80), thick);
			dl->AddLine(ImVec2(pts[a].x, pts[a].y), ImVec2(pts[b2].x, pts[b2].y), col, thick * 0.7f);
		}
	};
	line3d(0, 1); line3d(1, 2); line3d(2, 3); line3d(3, 0);
	line3d(4, 5); line3d(5, 6); line3d(6, 7); line3d(7, 4);
	line3d(0, 4); line3d(1, 5); line3d(2, 6); line3d(3, 7);
}

inline void draw_healthbar(ImDrawList* dl, const Box2D& b, int hp, int max_hp)
{
	if (max_hp <= 0) max_hp = 100;
	const float frac = static_cast<float>(hp < 0 ? 0 : (hp > max_hp ? max_hp : hp))
		/ static_cast<float>(max_hp);
	const float bar_w = 2.5f;
	const float x = (zx::i_health_pos == 0) ? (b.x - bar_w - 4.0f) : (b.x + b.w + 4.0f);
	const float h = b.h * frac;
	// background with rounded rect (1px outline)
	dl->AddRectFilled(ImVec2(x - 1, b.y - 1), ImVec2(x + bar_w + 1, b.y + b.h + 1), IM_COL32(0, 0, 0, 200), 1.5f);
	// gradient: green at top -> yellow at mid -> red at bottom
	ImU32 col_top, col_bot;
	if (frac > 0.5f) {
		col_top = IM_COL32(50, 255, 50, 255);
		col_bot = IM_COL32(static_cast<int>(255 - (frac - 0.5f) * 2.f * 205), 255, 50, 255);
	} else {
		col_top = IM_COL32(255, static_cast<int>(frac * 2.f * 255), 30, 255);
		col_bot = IM_COL32(255, static_cast<int>(frac * 2.f * 180), 30, 255);
	}
	const float bar_top = b.y + b.h - h;
	dl->AddRectFilledMultiColor(ImVec2(x, bar_top), ImVec2(x + bar_w, b.y + b.h),
		col_top, col_top, col_bot, col_bot);
}

// platten-anzeige: kleine blaue rechtecke rechts neben der box
inline void draw_plates(ImDrawList* dl, const Box2D& b, int plates, ImU32 col)
{
	if (plates <= 0) return;
	const float pw = 3.0f, ph = 6.0f, gap = 2.0f;
	const float x = b.x + b.w + 3.0f;
	for (int i = 0; i < plates && i < 3; ++i) {
		const float y = b.y + b.h - static_cast<float>(i + 1) * (ph + gap);
		dl->AddRectFilled(ImVec2(x, y), ImVec2(x + pw, y + ph), col);
	}
}

// text mit 4-dir outline fuer pixel-perfect lesbarkeit (blur.gg style)
inline void draw_text_outline(ImDrawList* dl, float x, float y, ImU32 col, const char* text)
{
	const ImU32 bg = IM_COL32(0, 0, 0, 220);
	dl->AddText(ImVec2(x - 1, y), bg, text);
	dl->AddText(ImVec2(x + 1, y), bg, text);
	dl->AddText(ImVec2(x, y - 1), bg, text);
	dl->AddText(ImVec2(x, y + 1), bg, text);
	dl->AddText(ImVec2(x, y), col, text);
}

// zentrierter text (horizontal)
inline void draw_text_centered(ImDrawList* dl, float cx, float y, ImU32 col, const char* text)
{
	const ImVec2 sz = ImGui::CalcTextSize(text);
	draw_text_outline(dl, cx - sz.x * 0.5f, y, col, text);
}

// legacy alias
inline void draw_text_shadow(ImDrawList* dl, float x, float y, ImU32 col, const char* text)
{
	draw_text_outline(dl, x, y, col, text);
}

// bone-links fuer full-body skeleton (blur.gg style)
inline constexpr int kSkelPairs[][2] = {
	// spine
	{ cod::bone::head,          cod::bone::neck },
	{ cod::bone::neck,          cod::bone::chest },
	{ cod::bone::chest,         cod::bone::pelvis },
	// left arm
	{ cod::bone::neck,          cod::bone::left_shoulder },
	{ cod::bone::left_shoulder, cod::bone::left_elbow },
	{ cod::bone::left_elbow,    cod::bone::left_wrist },
	// right arm
	{ cod::bone::neck,          cod::bone::right_shoulder },
	{ cod::bone::right_shoulder,cod::bone::right_elbow },
	{ cod::bone::right_elbow,   cod::bone::right_wrist },
	// left leg
	{ cod::bone::pelvis,        cod::bone::left_hip },
	{ cod::bone::left_hip,      cod::bone::left_knee },
	{ cod::bone::left_knee,     cod::bone::left_ankle },
	// right leg
	{ cod::bone::pelvis,        cod::bone::right_hip },
	{ cod::bone::right_hip,     cod::bone::right_knee },
	{ cod::bone::right_knee,    cod::bone::right_ankle },
};
inline constexpr int kSkelPairCount = 15;

inline void draw_skeleton(ImDrawList* dl, cod::ReadFn fn, void* ctx,
	const cod::RefDef& ref, std::uint64_t bone_base, int slot,
	const cod::Vec3& player_pos, ImU32 col, float thick)
{
	for (int i = 0; i < kSkelPairCount; ++i) {
		const cod::Vec3 a = get_bone_pos(fn, ctx, bone_base, slot, kSkelPairs[i][0], player_pos);
		const cod::Vec3 b = get_bone_pos(fn, ctx, bone_base, slot, kSkelPairs[i][1], player_pos);
		if (!cod::plausible_pos(a) || !cod::plausible_pos(b)) continue;
		Vec2i sa{}, sb{};
		if (w2s(ref, a, sa) && w2s(ref, b, sb)) {
			dl->AddLine(ImVec2(sa.x, sa.y), ImVec2(sb.x, sb.y), IM_COL32(0, 0, 0, 120), thick + 1.2f);
			dl->AddLine(ImVec2(sa.x, sa.y), ImVec2(sb.x, sb.y), col, thick);
		}
	}
	// head circle (small ring at head bone, configurable)
	if (!zx::b_esp_head_dot) return;
	const cod::Vec3 head = get_bone_pos(fn, ctx, bone_base, slot, cod::bone::head, player_pos);
	if (cod::plausible_pos(head)) {
		Vec2i sh{};
		if (w2s(ref, head, sh)) {
			// radius proportional to distance (smaller when far)
			const cod::Vec3 neck = get_bone_pos(fn, ctx, bone_base, slot, cod::bone::neck, player_pos);
			float r = 5.0f;
			if (cod::plausible_pos(neck)) {
				Vec2i sn{};
				if (w2s(ref, neck, sn)) {
					r = std::sqrt((sh.x - sn.x) * (sh.x - sn.x) + (sh.y - sn.y) * (sh.y - sn.y)) * 0.7f;
					if (r < 3.0f) r = 3.0f;
					if (r > 14.0f) r = 14.0f;
				}
			}
			dl->AddCircle(ImVec2(sh.x, sh.y), r, IM_COL32(0, 0, 0, 120), 16, thick + 1.2f);
			dl->AddCircle(ImVec2(sh.x, sh.y), r, col, 16, thick);
		}
	}
}

// --- FOV-kreis ---

inline void draw_fov_circle(ImDrawList* dl, const cod::RefDef& ref)
{
	if (!zx::b_draw_fov || !zx::b_aimbot) return;
	const float cx = static_cast<float>(ref.width)  * 0.5f;
	const float cy = static_cast<float>(ref.height) * 0.5f;
	// fov in pixel: fov-grad / screen-fov * bildschirmbreite/2
	const float screen_fov_deg = std::atan(ref.fov.x) * 2.0f * (180.0f / 3.14159265f);
	const float radius = (static_cast<float>(zx::i_aim_fov) / screen_fov_deg) * cx;
	dl->AddCircle(ImVec2(cx, cy), radius, IM_COL32(0, 0, 0, 40), 64, 2.0f);
	dl->AddCircle(ImVec2(cx, cy), radius, IM_COL32(255, 255, 255, 50), 64, 1.0f);
}

// --- radar ---

inline void draw_radar_bg(ImDrawList* dl, float rx, float ry, float rr)
{
	// Viereckig + transparent (fuer Overlay auf Game-Minimap)
	dl->AddRectFilled(ImVec2(rx - rr, ry - rr), ImVec2(rx + rr, ry + rr), IM_COL32(5, 10, 20, 80), 4.0f);
	dl->AddRect(ImVec2(rx - rr, ry - rr), ImVec2(rx + rr, ry + rr), IM_COL32(47, 155, 255, 50), 4.0f, 0, 1.0f);
	// Fadenkreuz
	dl->AddLine(ImVec2(rx - rr, ry), ImVec2(rx + rr, ry), IM_COL32(255, 255, 255, 15));
	dl->AddLine(ImVec2(rx, ry - rr), ImVec2(rx, ry + rr), IM_COL32(255, 255, 255, 15));
	// Eigener Punkt
	dl->AddCircleFilled(ImVec2(rx, ry), 2.5f, IM_COL32(47, 155, 255, 200));
}

inline void draw_radar_dot(ImDrawList* dl, const cod::Vec3& cam, float cam_yaw,
	const cod::Vec3& target, float radar_x, float radar_y, float radar_r, float zoom,
	ImU32 col, bool vis)
{
	const float dx = (target.x - cam.x) * 0.0254f;
	const float dy = (target.y - cam.y) * 0.0254f;
	const float yaw = cam_yaw * (3.14159265f / 180.0f);
	const float sin_y = std::sin(-yaw), cos_y = std::cos(-yaw);
	float rx = dx * cos_y - dy * sin_y;
	float ry = dx * sin_y + dy * cos_y;
	rx /= zoom; ry /= zoom;
	// Clamp auf Quadrat statt Kreis
	const float lim = radar_r - 4.0f;
	if (rx > lim) rx = lim; if (rx < -lim) rx = -lim;
	if (ry > lim) ry = lim; if (ry < -lim) ry = -lim;
	dl->AddCircleFilled(ImVec2(radar_x + rx, radar_y + ry), vis ? 4.0f : 3.0f, col);
}

// --- Player-Cache: Double-Buffer (ESP schreibt A, Render liest B, dann swap) ---

struct CachedPlayer {
	bool          active = false;
	int           team = 0;
	cod::Vec3     pos{};
	float         dist = 0;
	int           health = 100;
	char          name[37] = {};
	bool          visible = false;
};

inline CachedPlayer g_players_buf[2][cod::kMaxSlots]{};
inline int g_player_count_buf[2] = {};
inline int g_write_idx = 0;
inline int g_read_idx = 1;
inline std::mutex g_swap_mutex;
inline DWORD g_last_player_update = 0;

inline CachedPlayer* g_players = g_players_buf[1];
inline int g_player_count = 0;

inline void swap_player_buffers() {
	std::lock_guard<std::mutex> lock(g_swap_mutex);
	g_read_idx = g_write_idx;
	g_write_idx = 1 - g_write_idx;
	g_players = g_players_buf[g_read_idx];
	g_player_count = g_player_count_buf[g_read_idx];
}

// --- state (muss vor render-funktionen stehen) ---

struct EspState {
	cod::ReadFn   fn = nullptr;
	void*         ctx = nullptr;
	std::uint64_t base = 0;
	std::uint64_t peb = 0;
	cod::CullTracker* tracker = nullptr;
	std::uint64_t client_info = 0;
	std::uint64_t client_base = 0;
	std::uint64_t bone_base = 0;
	cod::RefDef   refdef{};
	cod::Vec3     camera{};      // aus camera_base (kann instabil sein)
	cod::Vec3     local_pos{};   // aus player array (stabil, fuer W2S origin)
	float         camera_yaw = 0.0f;
	int           local_index = -1;
	int           local_team = 0;
	bool          valid = false;
};

// Cache fuer stabile Werte (ueberlebt einzelne fehlgeschlagene Reads)
inline cod::Vec3 g_last_camera{};
inline int g_last_local_index = -1;
inline int g_last_local_team = 0;
inline int g_fail_count = 0;

// SCHNELL: Camera + RefDef + lokale Spielerposition (~10 DMA reads, <10ms)
inline cod::Vec3 g_last_local_pos{};

inline void update_camera(EspState& s)
{
	if (!s.fn || !s.base) return;

	// RefDef (brauchen wir fuer W2S axis + fov)
	const auto rd_ptr = cod::get_refdef_ptr(s.fn, s.ctx, s.base);
	if (cod::is_heap(rd_ptr)) {
		const auto rd = cod::rd<cod::RefDef>(s.fn, s.ctx, rd_ptr);
		if (rd.width > 0 && rd.height > 0) s.refdef = rd;
	}

	// Camera angles (fuer Radar Yaw)
	const auto camPtr = cod::rd<std::uint64_t>(s.fn, s.ctx, s.base + cod::camera::base);
	if (cod::is_heap(camPtr)) {
		s.camera_yaw = cod::read_camera_angles(s.fn, s.ctx, camPtr).y;
		// Camera pos auch lesen (fuer Fallback)
		const auto c = cod::read_camera_pos(s.fn, s.ctx, camPtr);
		if (cod::plausible_pos(c)) { s.camera = c; g_last_camera = c; store_w2s_camera(c); }
	}

	// LOKALE SPIELERPOSITION (stabil! Springt nicht wie camera_base)
	// Das ist unsere W2S-Origin — gleiche Lesung wie fuer andere Spieler
	if (s.client_base && s.local_index >= 0 && s.local_index < cod::kMaxSlots) {
		const auto lp = s.client_base + static_cast<std::uint64_t>(s.local_index) * cod::player::size;
		const auto pp = cod::rd<std::uint64_t>(s.fn, s.ctx, lp + cod::player::pos);
		if (cod::is_heap(pp)) {
			const auto pos = cod::rd<cod::Vec3>(s.fn, s.ctx, pp + cod::player::pos_data);
			if (cod::plausible_pos(pos)) {
				// Augenhoehe: pos + 60 Zoll (ca. 1.5m)
				s.local_pos = { pos.x, pos.y, pos.z + 60.0f };
				g_last_local_pos = s.local_pos;
			}
		}
	}
	if (!cod::plausible_pos(s.local_pos)) s.local_pos = g_last_local_pos;
}

// LANGSAM: Decrypt + Local (~20 reads, nur alle 2s noetig)
inline DWORD g_last_decrypt = 0;
inline void update_decrypt(EspState& s)
{
	if (!s.fn || !s.base || !s.peb) { s.valid = false; return; }
	const DWORD now = GetTickCount();
	if ((now - g_last_decrypt < 2000) && s.valid) return;

	const auto ci = cod::decrypt_client_info(s.fn, s.ctx, s.base, s.peb);
	if (!cod::is_heap(ci)) return;
	const auto cb = cod::decrypt_client_base(s.fn, s.ctx, s.base, s.peb, ci);
	if (!cod::is_heap(cb)) return;

	s.client_info = ci;
	s.client_base = cb;
	s.bone_base = cod::decrypt_bone_base(s.fn, s.ctx, s.base, s.peb);
	g_last_decrypt = now;

	int li = cod::read_local_index(s.fn, s.ctx, ci);
	if (li >= 0) g_last_local_index = li; else li = g_last_local_index;
	int lt = g_last_local_team;
	if (li >= 0 && li < cod::kMaxSlots) {
		const int t = cod::rd<std::uint8_t>(s.fn, s.ctx,
			cb + static_cast<std::uint64_t>(li) * cod::player::size + cod::player::team);
		if (t > 0) { lt = t; g_last_local_team = t; }
	}
	s.local_index = li;
	s.local_team = lt;
	// valid wenn wir entweder camera oder local_pos haben
	if (cod::plausible_pos(s.local_pos) || cod::plausible_pos(s.camera)) s.valid = true;
}

// INKREMENTELLES Scannen: nur BATCH_SIZE Spieler pro Aufruf, nicht alle auf einmal.
// So bleibt der Thread frei fuer Camera-Updates zwischen den Batches.
inline constexpr int BATCH_SIZE = 10;
inline int g_scan_cursor = 0; // aktueller Scan-Startpunkt

inline void update_players_batch(const EspState& s)
{
	if (!s.valid || !s.client_base) return;

	CachedPlayer* buf = g_players_buf[g_write_idx];
	const cod::Vec3& org = cod::plausible_pos(s.local_pos) ? s.local_pos : s.camera;

	// Nur BATCH_SIZE Slots pro Aufruf scannen
	const int start = g_scan_cursor;
	const int end = (start + BATCH_SIZE < cod::kMaxSlots) ? start + BATCH_SIZE : cod::kMaxSlots;

	for (int slot = start; slot < end; ++slot) {
		buf[slot].active = false;
		if (slot == s.local_index) continue;

		const auto p = s.client_base + static_cast<std::uint64_t>(slot) * cod::player::size;
		if (!cod::rd<std::uint8_t>(s.fn, s.ctx, p + cod::player::valid)) continue;

		const int team = static_cast<int>(cod::rd<std::uint8_t>(s.fn, s.ctx, p + cod::player::team));
		if (team == s.local_team && team != 0 && zx::b_ignore_team) continue;

		const auto pp = cod::rd<std::uint64_t>(s.fn, s.ctx, p + cod::player::pos);
		if (!cod::is_heap(pp)) continue;
		const auto pos = cod::rd<cod::Vec3>(s.fn, s.ctx, pp + cod::player::pos_data);
		if (!cod::plausible_pos(pos)) continue;

		const float dist = cod::dist_m(org, pos);
		if (dist > static_cast<float>(zx::i_espdist) || dist < 1.0f) continue;

		buf[slot].team = team;
		buf[slot].pos = pos;
		buf[slot].dist = dist;
		buf[slot].visible = true;
		buf[slot].health = 100;
		buf[slot].name[0] = '\0';
		buf[slot].active = true;
	}

	g_scan_cursor = end;

	// Wenn komplett durchgescannt: swap buffers + Zaehler updaten + cursor reset
	if (g_scan_cursor >= cod::kMaxSlots) {
		g_scan_cursor = 0;
		int count = 0;
		for (int i = 0; i < cod::kMaxSlots; ++i)
			if (buf[i].active) ++count;
		g_player_count_buf[g_write_idx] = count;
		swap_player_buffers();
	}
}

// forward-declare fuer render_world
inline void render_entities(const EspState& s, ImDrawList* dl);

// --- world ESP: loot und world-objekte ---

// loot-typ klassifikation ueber weapon_definitions index und item-flags.
// weapon_index < 100 = equipment/special, 100-800 = waffen, etc.
// die genauen grenzen haengen vom build ab, aber die grundstruktur ist stabil.
enum class LootType {
	kUnknown, kCrate, kWeapon, kAmmo, kPlates, kCash,
	kKillstreak, kSelfRevive, kGasmask, kSupply
};

struct LootInfo { LootType type; const char* label; const float* col; bool enabled; };

inline LootInfo classify_loot(cod::ReadFn fn, void* ctx, std::uint64_t base, std::uint64_t entry)
{
	const auto is_supply = cod::rd<std::uint8_t>(fn, ctx, entry + cod::loot::valid_supply);
	if (is_supply)
		return { LootType::kSupply, "Supply", zx::b_w_supply_col, zx::b_w_supply };

	// item-typ: lese den weapon_index aus dem loot-eintrag.
	// im loot-struct liegt bei offset 0x240 typischerweise der item-typ/weapon-index.
	const auto item_id = cod::rd<std::uint16_t>(fn, ctx, entry + 0x240);

	// klassifikation nach ID-bereichen (WZ-typisch):
	// - 0: ungueltig
	// - 1-50: equipment (plates, gas mask, self-revive, killstreaks)
	// - 51-99: ammo, cash, field upgrades
	// - 100-800: waffen
	// - 800+: spezial-items
	// fallback: unbekannte items als loot-kiste

	if (item_id == 0) {
		return { LootType::kCrate, "Loot", zx::b_w_crates_col, zx::b_w_crates };
	}

	// ammo-bereich: typischerweise IDs 51-70
	if (item_id >= 51 && item_id <= 70)
		return { LootType::kAmmo, "Ammo", zx::b_w_ammo_col, zx::b_w_ammo };

	// cash: IDs 71-80
	if (item_id >= 71 && item_id <= 80)
		return { LootType::kCash, "Cash", zx::b_w_cash_col, zx::b_w_cash };

	// plates: IDs 1-10
	if (item_id >= 1 && item_id <= 10)
		return { LootType::kPlates, "Plates", zx::b_w_plates_col, zx::b_w_plates };

	// self-revive: IDs 11-15
	if (item_id >= 11 && item_id <= 15)
		return { LootType::kSelfRevive, "Self-Rev", zx::b_w_selfrevive_col, zx::b_w_selfrevive };

	// gas mask: IDs 16-20
	if (item_id >= 16 && item_id <= 20)
		return { LootType::kGasmask, "Gas Mask", zx::b_w_gasmask_col, zx::b_w_gasmask };

	// killstreaks: IDs 21-50
	if (item_id >= 21 && item_id <= 50)
		return { LootType::kKillstreak, "Killstreak", zx::b_w_killstreaks_col, zx::b_w_killstreaks };

	// waffen: IDs 100+
	if (item_id >= 100) {
		// versuche waffen-namen zu lesen
		return { LootType::kWeapon, "Weapon", zx::b_w_weapons_col, zx::b_w_weapons };
	}

	return { LootType::kCrate, "Loot", zx::b_w_crates_col, zx::b_w_crates };
}

inline void render_world(const EspState& s, ImDrawList* dl)
{
	if (!zx::b_world) return;
	const std::uint64_t loot_base = cod::rd<std::uint64_t>(s.fn, s.ctx, s.base + cod::loot::ptr);
	if (!cod::is_heap(loot_base)) return;
	const float max_dist = static_cast<float>(zx::i_world_dist);

	for (int i = 0; i < 4096; ++i) {
		const std::uint64_t entry = loot_base + static_cast<std::uint64_t>(i) * cod::loot::size;

		const auto v1 = cod::rd<std::uint8_t>(s.fn, s.ctx, entry + cod::loot::valid1);
		const auto v2 = cod::rd<std::uint8_t>(s.fn, s.ctx, entry + cod::loot::valid2);
		if (!v1 && !v2) continue;

		const auto pos = cod::rd<cod::Vec3>(s.fn, s.ctx, entry + cod::loot::pos);
		if (!cod::plausible_pos(pos)) continue;

		const cod::Vec3& worg = cod::plausible_pos(s.local_pos) ? s.local_pos : s.camera;
		const float dist = cod::dist_m(worg, pos);
		if (dist > max_dist) continue;

		Vec2i screen{};
		if (!w2s(s.refdef, pos, screen)) continue;

		const LootInfo info = classify_loot(s.fn, s.ctx, s.base, entry);
		if (!info.enabled || !info.col) continue;

		const ImU32 ic = col4(info.col);

		// icon: verschiedene formen je nach typ
		switch (info.type) {
			case LootType::kWeapon:
				dl->AddRectFilled(ImVec2(screen.x - 3, screen.y - 2), ImVec2(screen.x + 3, screen.y + 2), ic);
				break;
			case LootType::kPlates:
			case LootType::kGasmask:
				dl->AddRect(ImVec2(screen.x - 3, screen.y - 3), ImVec2(screen.x + 3, screen.y + 3), ic, 0, 0, 1.5f);
				break;
			case LootType::kSupply:
				dl->AddTriangleFilled(
					ImVec2(screen.x, screen.y - 5), ImVec2(screen.x - 4, screen.y + 3), ImVec2(screen.x + 4, screen.y + 3), ic);
				break;
			default:
				dl->AddCircleFilled(ImVec2(screen.x, screen.y), 3.0f, ic);
				break;
		}

		if (zx::b_world_names)
			draw_text_shadow(dl, screen.x + 6.0f, screen.y - 6.0f, ic, info.label);

		if (zx::b_world_dist) {
			char buf[16];
			snprintf(buf, sizeof(buf), "%.0fm", dist);
			draw_text_shadow(dl, screen.x + 6.0f, screen.y + 6.0f, IM_COL32(180, 180, 180, 200), buf);
		}
	}

	// entity-basierte world-objekte: fahrzeuge, buy stations, zone, traps, contracts
	// diese kommen aus der entity-tabelle, nicht aus dem loot-array
	render_entities(s, dl);
}

// entity-loop fuer welt-objekte die nicht im loot-array stehen
inline void render_entities(const EspState& s, ImDrawList* dl)
{
	const float max_dist = static_cast<float>(zx::i_world_dist);

	for (int i = 0; i < 2048; ++i) {
		const std::uint64_t e = s.base + cod::entity::predictedPlayerEntity
			+ static_cast<std::uint64_t>(i) * cod::entity::size;

		const auto valid = cod::rd<std::uint8_t>(s.fn, s.ctx, e + cod::entity::local_valid);
		if (!valid) continue;

		const auto etype = cod::rd<std::uint16_t>(s.fn, s.ctx, e + cod::entity::nextState_eType);

		// entity-typen:
		// 4 = buy station, 5 = vehicle, 12 = contract, 14 = trap/claymore
		const char* label = nullptr;
		const float* ecol = nullptr;
		bool enabled = false;

		switch (etype) {
			case 4:
				label = "Buy Station"; ecol = zx::b_w_buystation_col; enabled = zx::b_w_buystation;
				break;
			case 5:
				label = "Vehicle"; ecol = zx::b_w_vehicles_col; enabled = zx::b_w_vehicles;
				break;
			case 12:
				label = "Contract"; ecol = zx::b_w_contracts_col; enabled = zx::b_w_contracts;
				break;
			case 14:
				label = "Trap"; ecol = zx::b_w_traps_col; enabled = zx::b_w_traps;
				break;
			default:
				continue;
		}

		if (!enabled || !ecol) continue;

		const auto pos = cod::rd<cod::Vec3>(s.fn, s.ctx, e + cod::entity::local_pos);
		if (!cod::plausible_pos(pos)) continue;

		const cod::Vec3& worg = cod::plausible_pos(s.local_pos) ? s.local_pos : s.camera;
		const float dist = cod::dist_m(worg, pos);
		if (dist > max_dist) continue;

		Vec2i screen{};
		if (!w2s(s.refdef, pos, screen)) continue;

		const ImU32 ic = col4(ecol);
		dl->AddCircleFilled(ImVec2(screen.x, screen.y), 4.0f, ic);
		dl->AddCircle(ImVec2(screen.x, screen.y), 6.0f, ic, 0, 1.0f);

		if (zx::b_world_names)
			draw_text_shadow(dl, screen.x + 8.0f, screen.y - 6.0f, ic, label);

		if (zx::b_world_dist) {
			char buf[16];
			snprintf(buf, sizeof(buf), "%.0fm", dist);
			draw_text_shadow(dl, screen.x + 8.0f, screen.y + 6.0f, IM_COL32(180, 180, 180, 200), buf);
		}
	}
}

// --- haupt-render: aus Cache zeichnen (KEINE DMA-Reads!) ---

inline void render_players(const EspState& s, ImDrawList* dl)
{
	if (!s.valid || !zx::b_esp) return;

	const float screen_cx = static_cast<float>(s.refdef.width)  * 0.5f;
	const float screen_cy = static_cast<float>(s.refdef.height) * 0.5f;

	// radar
	const float radar_x = 20.0f + static_cast<float>(zx::i_radar_size) * 0.5f;
	const float radar_y = 20.0f + static_cast<float>(zx::i_radar_size) * 0.5f;
	const float radar_r = static_cast<float>(zx::i_radar_size) * 0.5f;
	if (zx::b_radar)
		draw_radar_bg(dl, radar_x, radar_y, radar_r);

	draw_fov_circle(dl, s.refdef);

	int drawn = 0;
	int active_count = 0;

	const cod::Vec3& origin = cod::plausible_pos(s.local_pos) ? s.local_pos : s.camera;

	for (int slot = 0; slot < cod::kMaxSlots; ++slot) {
		const auto& cp = g_players[slot];
		if (!cp.active) continue;
		++active_count;

		// farbe
		const bool is_tm = (cp.team == s.local_team && cp.team != 0);
		const float* base_col = is_tm ? zx::col_team : (cp.visible ? zx::col_visible : zx::col_hidden);
		const ImU32 box_col = col4(base_col);

		cod::Vec3 head_pos = cp.pos;
		head_pos.z += 70.0f;

		// W2S
		Vec2i screen_feet{}, screen_head{};
		bool feet_ok = w2s_cam(s.refdef, origin, cp.pos, screen_feet);
		bool head_ok = w2s_cam(s.refdef, origin, head_pos, screen_head);
		if (!feet_ok || !head_ok) continue;

		// Box-Hoehe: abs()
		float box_h = screen_feet.y - screen_head.y;
		if (box_h < 0) {
			box_h = -box_h;
			Vec2i tmp = screen_feet; screen_feet = screen_head; screen_head = tmp;
		}

		++drawn;

		// Box nur wenn nah genug fuer > 2px
		const float box_w = box_h * 0.42f;
		const float box_cx = screen_head.x; // center x of box

		if (box_h >= 2.0f) {
			const Box2D box = { screen_head.x - box_w * 0.5f, screen_head.y, box_w, box_h, true };
			if (zx::b_esp_box) {
				switch (zx::i_box_style) {
					case 0: draw_box_2d(dl, box, box_col, zx::f_esp_thick); break;
					case 1: draw_box_corner(dl, box, box_col, zx::f_esp_thick); break;
					case 2: // filled + corner
						dl->AddRectFilled(ImVec2(box.x, box.y), ImVec2(box.x + box.w, box.y + box.h),
							col4a(base_col, 0.12f), 1.0f);
						draw_box_corner(dl, box, box_col, zx::f_esp_thick);
						break;
					case 3: // 3D box
						draw_box_3d(dl, s.refdef, s.fn, s.ctx, s.bone_base,
							slot, cp.pos, stance_height(0), box_col, zx::f_esp_thick);
						break;
				}
			}

			if (zx::b_esp_health) draw_healthbar(dl, box, cp.health, 150);

			// --- positioned text helper ---
			// pos: 0=above, 1=left, 2=right, 3=below
			float label_top = static_cast<float>(screen_head.y);
			float label_bot = static_cast<float>(screen_feet.y);

			auto draw_pos_text = [&](const char* txt, ImU32 tc, int pos) {
				const ImVec2 sz = ImGui::CalcTextSize(txt);
				float tx, ty;
				switch (pos) {
					case 0: tx = box_cx - sz.x * 0.5f; ty = label_top - sz.y - 2.0f; label_top -= sz.y + 2.0f; break;
					case 1: tx = box.x - sz.x - 5.0f; ty = label_top; label_top += sz.y + 2.0f; break;
					case 2: tx = box.x + box.w + 5.0f; ty = label_top; label_top += sz.y + 2.0f; break;
					default: tx = box_cx - sz.x * 0.5f; ty = label_bot + 3.0f; label_bot += sz.y + 3.0f; break;
				}
				draw_text_outline(dl, tx, ty, tc, txt);
			};

			if (zx::b_esp_name && cp.name[0])
				draw_pos_text(cp.name, col4(zx::b_esp_name_col), zx::i_name_pos);
			if (zx::b_esp_dist) {
				char buf[16]; snprintf(buf, sizeof(buf), "%.0fm", cp.dist);
				draw_pos_text(buf, IM_COL32(200, 200, 200, 230), zx::i_dist_pos);
			}
		} else {
			// far away: dot + distance
			dl->AddCircleFilled(ImVec2(screen_feet.x, screen_feet.y), 3.0f, box_col);
			if (zx::b_esp_dist) {
				char buf[16]; snprintf(buf, sizeof(buf), "%.0fm", cp.dist);
				draw_text_outline(dl, screen_feet.x + 5.0f, screen_feet.y - 5.0f,
					IM_COL32(200, 200, 200, 220), buf);
			}
			if (zx::b_esp_name && cp.name[0]) {
				draw_text_outline(dl, screen_feet.x + 5.0f, screen_feet.y + 7.0f,
					col4(zx::b_esp_name_col), cp.name);
			}
		}

		// --- snaplines with gradient fade ---
		if (zx::b_esp_snap) {
			const ImU32 snap_top = col4a(zx::b_esp_snap_col, 0.8f);
			const ImU32 snap_bot = col4a(zx::b_esp_snap_col, 0.08f);
			const ImVec2 p1(screen_cx, static_cast<float>(s.refdef.height));
			const ImVec2 p2(static_cast<float>(screen_feet.x), static_cast<float>(screen_feet.y));
			// gradient via two triangles (bottom opaque, top transparent)
			dl->AddLine(p1, p2, IM_COL32(0, 0, 0, 40), 2.0f); // shadow
			dl->PathLineTo(p1);
			dl->PathLineTo(p2);
			dl->PathStroke(snap_top, 0, 1.0f);
		}

		// --- radar ---
		if (zx::b_radar) {
			draw_radar_dot(dl, s.camera, s.camera_yaw, cp.pos,
				radar_x, radar_y, radar_r, zx::f_radar_zoom * 100.0f,
				col4(base_col), cp.visible);
		}
	}

}

// --- komplett-render: spieler + world ---

inline void render_frame(const EspState& s, ImDrawList* dl)
{
	if (!s.valid) return;
	render_players(s, dl);
	render_world(s, dl);
}

} // namespace esp
