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
	auto line = [&](float x1, float y1, float x2, float y2) {
		dl->AddLine(ImVec2(x1, y1), ImVec2(x2, y2), IM_COL32(0, 0, 0, 100), thick + 1.0f);
		dl->AddLine(ImVec2(x1, y1), ImVec2(x2, y2), col, thick);
	};
	line(c.tl.x, c.tl.y, c.tl.x + c.len, c.tl.y);
	line(c.tl.x, c.tl.y, c.tl.x, c.tl.y + c.len);
	line(c.tr.x, c.tr.y, c.tr.x - c.len, c.tr.y);
	line(c.tr.x, c.tr.y, c.tr.x, c.tr.y + c.len);
	line(c.bl.x, c.bl.y, c.bl.x + c.len, c.bl.y);
	line(c.bl.x, c.bl.y, c.bl.x, c.bl.y - c.len);
	line(c.br.x, c.br.y, c.br.x - c.len, c.br.y);
	line(c.br.x, c.br.y, c.br.x, c.br.y - c.len);
}

inline void draw_box_3d(ImDrawList* dl, const cod::RefDef& ref,
	const cod::Vec3& pos, float height, float width_half, ImU32 col, float thick)
{
	// 8 ecken des 3D-quaders
	const float wh = width_half;
	cod::Vec3 corners[8] = {
		{ pos.x - wh, pos.y - wh, pos.z },
		{ pos.x + wh, pos.y - wh, pos.z },
		{ pos.x + wh, pos.y + wh, pos.z },
		{ pos.x - wh, pos.y + wh, pos.z },
		{ pos.x - wh, pos.y - wh, pos.z + height },
		{ pos.x + wh, pos.y - wh, pos.z + height },
		{ pos.x + wh, pos.y + wh, pos.z + height },
		{ pos.x - wh, pos.y + wh, pos.z + height },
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
	// unten
	line3d(0, 1); line3d(1, 2); line3d(2, 3); line3d(3, 0);
	// oben
	line3d(4, 5); line3d(5, 6); line3d(6, 7); line3d(7, 4);
	// pfeiler
	line3d(0, 4); line3d(1, 5); line3d(2, 6); line3d(3, 7);
}

inline void draw_healthbar(ImDrawList* dl, const Box2D& b, int hp, int max_hp)
{
	if (max_hp <= 0) max_hp = 100;
	const float frac = static_cast<float>(hp < 0 ? 0 : (hp > max_hp ? max_hp : hp))
		/ static_cast<float>(max_hp);
	const float bar_w = 3.0f;
	const float x = b.x - bar_w - 3.0f;
	const float h = b.h * frac;
	// hintergrund
	dl->AddRectFilled(ImVec2(x - 1, b.y - 1), ImVec2(x + bar_w + 1, b.y + b.h + 1), IM_COL32(0, 0, 0, 160));
	// farbe: gruen -> gelb -> rot
	ImU32 hp_col;
	if (frac > 0.5f)
		hp_col = IM_COL32(static_cast<int>((1.0f - frac) * 2.0f * 255), 255, 0, 255);
	else
		hp_col = IM_COL32(255, static_cast<int>(frac * 2.0f * 255), 0, 255);
	dl->AddRectFilled(ImVec2(x, b.y + b.h - h), ImVec2(x + bar_w, b.y + b.h), hp_col);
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

// text mit schatten fuer lesbarkeit
inline void draw_text_shadow(ImDrawList* dl, float x, float y, ImU32 col, const char* text)
{
	dl->AddText(ImVec2(x + 1, y + 1), IM_COL32(0, 0, 0, 180), text);
	dl->AddText(ImVec2(x, y), col, text);
}

// bone-links fuer skeleton
inline constexpr int kSkelPairs[][2] = {
	{ cod::bone::head,   cod::bone::neck },
	{ cod::bone::neck,   cod::bone::chest },
	{ cod::bone::chest,  cod::bone::pelvis },
};
inline constexpr int kSkelPairCount = 3;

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
			dl->AddLine(ImVec2(sa.x, sa.y), ImVec2(sb.x, sb.y), IM_COL32(0, 0, 0, 100), thick + 1.0f);
			dl->AddLine(ImVec2(sa.x, sa.y), ImVec2(sb.x, sb.y), col, thick);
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
	dl->AddCircle(ImVec2(cx, cy), radius, IM_COL32(255, 255, 255, 60), 64, 1.0f);
}

// --- radar ---

inline void draw_radar_bg(ImDrawList* dl, float rx, float ry, float rr)
{
	dl->AddCircleFilled(ImVec2(rx, ry), rr, IM_COL32(10, 20, 35, 200));
	dl->AddCircle(ImVec2(rx, ry), rr, IM_COL32(47, 155, 255, 100), 64, 1.0f);
	// ringe
	dl->AddCircle(ImVec2(rx, ry), rr * 0.5f, IM_COL32(255, 255, 255, 15), 48, 0.5f);
	// kreuz
	dl->AddLine(ImVec2(rx - rr, ry), ImVec2(rx + rr, ry), IM_COL32(255, 255, 255, 25));
	dl->AddLine(ImVec2(rx, ry - rr), ImVec2(rx, ry + rr), IM_COL32(255, 255, 255, 25));
	// eigener punkt
	dl->AddCircleFilled(ImVec2(rx, ry), 3.0f, IM_COL32(47, 155, 255, 255));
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
	const float d = std::sqrt(rx * rx + ry * ry);
	if (d > radar_r - 4.0f) {
		const float s = (radar_r - 4.0f) / d;
		rx *= s; ry *= s;
	}
	dl->AddCircleFilled(ImVec2(radar_x + rx, radar_y + ry), vis ? 4.0f : 3.0f, col);
}

// --- world ESP: loot und world-objekte ---

inline void render_world(const struct EspState& s, ImDrawList* dl)
{
	if (!zx::b_world) return;
	const std::uint64_t loot_base = s.base + cod::loot::ptr;
	const float max_dist = static_cast<float>(zx::i_world_dist);

	// loot-loop: iteriere ueber die loot-tabelle
	// jeder eintrag ist loot::size gross, pos bei loot::pos, valid bei loot::valid1/valid2
	for (int i = 0; i < 4096; ++i) {
		const std::uint64_t entry = loot_base + static_cast<std::uint64_t>(i) * cod::loot::size;

		// valid-checks
		const auto v1 = cod::rd<std::uint8_t>(s.fn, s.ctx, entry + cod::loot::valid1);
		const auto v2 = cod::rd<std::uint8_t>(s.fn, s.ctx, entry + cod::loot::valid2);
		if (!v1 && !v2) continue;

		const auto pos = cod::rd<cod::Vec3>(s.fn, s.ctx, entry + cod::loot::pos);
		if (!cod::plausible_pos(pos)) continue;

		const float dist = cod::dist_m(s.camera, pos);
		if (dist > max_dist) continue;

		Vec2i screen{};
		if (!w2s(s.refdef, pos, screen)) continue;

		// supply-drop check
		const auto is_supply = cod::rd<std::uint8_t>(s.fn, s.ctx, entry + cod::loot::valid_supply);

		// bestimme typ anhand der flags und zeichne
		// vereinfacht: alles was valid ist wird als loot-punkt gezeichnet
		// die feinere klassifikation kommt ueber weapon_definitions oder item-typ-feld
		const char* label = nullptr;
		const float* item_col = nullptr;

		if (is_supply && zx::b_w_supply) {
			label = "Supply"; item_col = zx::b_w_supply_col;
		} else if (zx::b_w_crates) {
			label = "Loot"; item_col = zx::b_w_crates_col;
		} else {
			continue;
		}

		if (!label || !item_col) continue;

		const ImU32 ic = col4(item_col);

		// punkt
		dl->AddCircleFilled(ImVec2(screen.x, screen.y), 3.0f, ic);

		// label
		if (zx::b_world_names) {
			draw_text_shadow(dl, screen.x + 6.0f, screen.y - 6.0f, ic, label);
		}

		// distanz
		if (zx::b_world_dist) {
			char buf[16];
			snprintf(buf, sizeof(buf), "%.0fm", dist);
			draw_text_shadow(dl, screen.x + 6.0f, screen.y + 6.0f, IM_COL32(180, 180, 180, 200), buf);
		}
	}
}

// --- state ---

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
	cod::Vec3     camera{};
	float         camera_yaw = 0.0f;
	int           local_index = -1;
	int           local_team = 0;
	bool          valid = false;
};

// einmal pro frame: dekryptiert alle basis-pointer
inline void update_state(EspState& s)
{
	s.valid = false;
	if (!s.fn || !s.base || !s.peb) return;

	s.client_info = cod::decrypt_client_info(s.fn, s.ctx, s.base, s.peb);
	if (!cod::is_heap(s.client_info)) return;

	s.client_base = cod::decrypt_client_base(s.fn, s.ctx, s.base, s.peb, s.client_info);
	if (!cod::is_heap(s.client_base)) return;

	s.bone_base = cod::decrypt_bone_base(s.fn, s.ctx, s.base, s.peb);

	const std::uint64_t rd = cod::get_refdef_ptr(s.fn, s.ctx, s.base);
	if (!cod::is_heap(rd)) return;
	s.refdef = cod::rd<cod::RefDef>(s.fn, s.ctx, rd);
	if (s.refdef.width <= 0 || s.refdef.height <= 0) return;

	s.camera = cod::decrypt_camera_origin(s.fn, s.ctx, s.base + cod::camera::base);
	if (!cod::plausible_pos(s.camera))
		s.camera = cod::rd<cod::Vec3>(s.fn, s.ctx, s.base + cod::camera::base + 0x1F4);

	const cod::Vec2 angles = cod::rd<cod::Vec2>(s.fn, s.ctx,
		s.base + cod::camera::base + cod::camera::angles_b);
	s.camera_yaw = angles.y;

	s.local_index = cod::rd<std::int32_t>(s.fn, s.ctx, s.client_info + cod::local::index);

	// lokales team einmal lesen
	if (s.local_index >= 0 && s.local_index < cod::kMaxSlots) {
		const std::uint64_t lp = s.client_base
			+ static_cast<std::uint64_t>(s.local_index) * cod::player::size;
		s.local_team = cod::rd<std::int32_t>(s.fn, s.ctx, lp + cod::player::team);
	} else {
		s.local_team = 0;
	}

	s.valid = true;
}

// --- haupt-render: alle spieler ---

inline void render_players(const EspState& s, ImDrawList* dl)
{
	if (!s.valid || !zx::b_esp) return;

	const std::uint64_t now = GetTickCount64();
	const float screen_cx = static_cast<float>(s.refdef.width)  * 0.5f;
	const float screen_cy = static_cast<float>(s.refdef.height) * 0.5f;

	// radar
	const float radar_x = 20.0f + static_cast<float>(zx::i_radar_size) * 0.5f;
	const float radar_y = 20.0f + static_cast<float>(zx::i_radar_size) * 0.5f;
	const float radar_r = static_cast<float>(zx::i_radar_size) * 0.5f;
	if (zx::b_radar)
		draw_radar_bg(dl, radar_x, radar_y, radar_r);

	// fov-kreis
	draw_fov_circle(dl, s.refdef);

	for (int slot = 0; slot < cod::kMaxSlots; ++slot) {
		if (slot == s.local_index) continue;

		const std::uint64_t p = s.client_base + static_cast<std::uint64_t>(slot) * cod::player::size;

		if (!cod::rd<std::uint32_t>(s.fn, s.ctx, p + cod::player::valid)) {
			if (s.tracker) s.tracker->Forget(slot);
			continue;
		}

		// alive-check ueber name_array
		const std::uint64_t name_entry = s.base + cod::name_array::ptr
			+ static_cast<std::uint64_t>(slot) * cod::name_array::size;
		const int alive = cod::rd<std::int32_t>(s.fn, s.ctx, name_entry + cod::name_array::entry_alive);
		if (alive == 0) continue; // toter spieler: nicht zeichnen

		// team
		const auto team = cod::rd<std::int32_t>(s.fn, s.ctx, p + cod::player::team);
		const bool is_teammate = (team == s.local_team && team != 0);
		if (is_teammate && zx::b_ignore_team) continue;

		// position: pointer-indirektion oder direkt
		const auto pos_ptr = cod::rd<std::uint64_t>(s.fn, s.ctx, p + cod::player::pos);
		const auto pos_direct = cod::rd<cod::Vec3>(s.fn, s.ctx, p + cod::player::pos);
		cod::Vec3 pos_indirect{};
		if (cod::is_heap(pos_ptr))
			pos_indirect = cod::rd<cod::Vec3>(s.fn, s.ctx, pos_ptr + cod::player::pos_data);
		const cod::Vec3& pos = cod::plausible_pos(pos_indirect) ? pos_indirect : pos_direct;
		if (!cod::plausible_pos(pos)) continue;

		const float dist = cod::dist_m(s.camera, pos);
		if (dist > static_cast<float>(zx::i_espdist)) continue;

		// server-culling: stale-erkennung
		float alpha = 1.0f;
		if (s.tracker) {
			const auto info = s.tracker->Update(slot, pos, now);
			if (info.stale) {
				alpha = 0.3f;
				if (info.ageMs > 10000) continue; // >10s eingefroren = server hat aufgehoert zu streamen
			}
		}

		// sichtbarkeit
		const bool vis = is_visible(s.fn, s.ctx, s.client_info, slot);

		// vis-check filter
		if (zx::b_vischeck && !vis && !is_teammate) continue;

		// farbe
		const float* base_col = is_teammate ? zx::col_team : (vis ? zx::col_visible : zx::col_hidden);
		const ImU32 box_col  = col4a(base_col, alpha);

		// stance fuer box-hoehe
		const auto stance_val = cod::rd<std::uint8_t>(s.fn, s.ctx, p + cod::player::stance);
		const float height = stance_height(stance_val);

		cod::Vec3 head_pos = pos;
		head_pos.z += height;

		// W2S
		Vec2i screen_pos{};
		if (!w2s(s.refdef, pos, screen_pos)) continue;

		const Box2D box = calc_box(s.refdef, head_pos, pos);
		if (!box.valid) continue;

		// --- box ---
		if (zx::b_esp_box) {
			switch (zx::i_box_style) {
				case 0: draw_box_2d(dl, box, box_col, zx::f_esp_thick); break;
				case 1: draw_box_corner(dl, box, box_col, zx::f_esp_thick); break;
				case 2: draw_box_3d(dl, s.refdef, pos, height, 12.0f, box_col, zx::f_esp_thick); break;
			}
		}

		// --- skeleton ---
		if (zx::b_esp_skel && cod::is_heap(s.bone_base)) {
			draw_skeleton(dl, s.fn, s.ctx, s.refdef, s.bone_base, slot, pos,
				col4a(zx::b_esp_skel_col, alpha), zx::f_skel_thick);
		}

		// --- healthbar ---
		if (zx::b_esp_health) {
			const int hp = cod::rd<std::int32_t>(s.fn, s.ctx, name_entry + cod::name_array::entry_health);
			draw_healthbar(dl, box, hp, 100);
		}

		// --- plates ---
		if (zx::b_esp_plates) {
			// plates: aus dem player-health bereich, normalerweise health / 50 ueber 100
			// vereinfacht: lese health, plates = (health - 100) / 50, capped bei 3
			const int hp = cod::rd<std::int32_t>(s.fn, s.ctx, name_entry + cod::name_array::entry_health);
			const int plates = hp > 100 ? (hp - 100) / 50 : 0;
			draw_plates(dl, box, plates > 3 ? 3 : plates, col4a(zx::b_esp_plates_col, alpha));
		}

		// text unter der box
		float text_y = box.y + box.h + 2.0f;
		const float text_x = box.x + box.w * 0.5f;

		// --- name ---
		if (zx::b_esp_name) {
			char name[33] = {};
			s.fn(s.ctx, name_entry + cod::name_array::entry_name, name, 32);
			for (char& c : name) if (c && (c < 32 || c > 126)) c = '?';
			if (name[0]) {
				const ImVec2 ts = ImGui::CalcTextSize(name);
				draw_text_shadow(dl, text_x - ts.x * 0.5f, text_y, col4a(zx::b_esp_name_col, alpha), name);
				text_y += ts.y + 1.0f;
			}
		}

		// --- distanz ---
		if (zx::b_esp_dist) {
			char buf[16];
			snprintf(buf, sizeof(buf), "%.0fm", dist);
			const ImVec2 ts = ImGui::CalcTextSize(buf);
			draw_text_shadow(dl, text_x - ts.x * 0.5f, text_y, col4a(zx::b_esp_dist_col, alpha), buf);
			text_y += ts.y + 1.0f;
		}

		// --- weapon ---
		if (zx::b_esp_weapon) {
			char wname[32] = {};
			get_weapon_name(s.fn, s.ctx, s.base, p, wname, sizeof(wname));
			if (wname[0]) {
				const ImVec2 ts = ImGui::CalcTextSize(wname);
				draw_text_shadow(dl, text_x - ts.x * 0.5f, text_y, col4a(zx::b_esp_weapon_col, alpha), wname);
				text_y += ts.y + 1.0f;
			}
		}

		// --- snaplines ---
		if (zx::b_esp_snap) {
			dl->AddLine(
				ImVec2(screen_cx, static_cast<float>(s.refdef.height)),
				ImVec2(screen_pos.x, screen_pos.y),
				col4a(zx::b_esp_snap_col, alpha), 1.0f);
		}

		// --- radar dot ---
		if (zx::b_radar) {
			const ImU32 radar_col = is_teammate
				? col4a(zx::col_team, alpha)
				: (vis ? col4a(zx::col_visible, alpha) : col4a(zx::col_hidden, alpha));
			draw_radar_dot(dl, s.camera, s.camera_yaw, pos,
				radar_x, radar_y, radar_r, zx::f_radar_zoom * 100.0f,
				radar_col, vis);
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
