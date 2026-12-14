// Aimbot: Zielauswahl, Smoothing, Prediction, Recoil-Kompensation.
// Berechnet nur den aim-delta — die Mausbewegung selbst geht ueber
// ein externes Device (KMBox, Arduino) oder Maus-Simulation.
#pragma once
#include "CodSDK.h"
#include "Entities.h"
#include "EspMath.h"
#include "Renderer.h"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace zx {
	extern bool  b_aimbot;
	extern int   i_aimkey;
	extern int   i_aim_fov;
	extern int   i_smooth_mode;
	extern float f_curve[25];
	extern int   i_aimspeed;
	extern int   i_smooth;
	extern bool  b_predict;
	extern int   i_rcs;
	extern int   i_priority;
	extern bool  b_bones[4];
	extern int   i_maxdist;
	extern bool  b_vischeck, b_ignore_team;
}

namespace aim {

// vk-codes fuer aim-tasten
inline int aim_vk()
{
	switch (zx::i_aimkey) {
		case 0: return 0x02; // rmb
		case 1: return 0x01; // lmb
		case 2: return 0x05; // mouse4
		case 3: return 0x06; // mouse5
		case 4: return 0x10; // shift
		default: return 0x02;
	}
}

// bone-index aus der einstellung (b_bones[4]: head, neck, chest, pelvis)
// gibt den ersten aktiven zurueck, default head
inline int target_bone()
{
	if (zx::b_bones[0]) return cod::bone::head;
	if (zx::b_bones[1]) return cod::bone::neck;
	if (zx::b_bones[2]) return cod::bone::chest;
	if (zx::b_bones[3]) return cod::bone::pelvis;
	return cod::bone::head;
}

struct AimTarget {
	int   slot = -1;
	float screen_x = 0, screen_y = 0; // ziel auf dem bildschirm
	float dist_to_cross = 0;           // pixel-distanz zum fadenkreuz
	float world_dist = 0;              // meter
	int   hp = 100;
	bool  visible = false;
	cod::Vec3 pos{};                   // 3D-position des ziel-knochens
	cod::Vec3 velocity{};              // geschaetzte geschwindigkeit (fuer prediction)
};

// letzte bekannte positionen fuer prediction
struct PredictionState {
	cod::Vec3 last_pos[cod::kMaxSlots]{};
	std::uint64_t last_time[cod::kMaxSlots]{};
};
inline PredictionState g_pred{};

inline cod::Vec3 estimate_velocity(int slot, const cod::Vec3& pos, std::uint64_t now)
{
	cod::Vec3 vel{};
	auto& lp = g_pred.last_pos[slot];
	auto& lt = g_pred.last_time[slot];
	if (lt > 0 && now > lt) {
		const float dt = static_cast<float>(now - lt) * 0.001f; // ms -> s
		if (dt > 0.001f && dt < 1.0f) {
			vel.x = (pos.x - lp.x) / dt;
			vel.y = (pos.y - lp.y) / dt;
			vel.z = (pos.z - lp.z) / dt;
		}
	}
	lp = pos;
	lt = now;
	return vel;
}

// zielauswahl: bester spieler nach prioritaet
inline AimTarget find_target(const esp::EspState& s)
{
	AimTarget best{};
	best.dist_to_cross = 1e9f;
	best.world_dist = 1e9f;
	best.hp = 99999;

	if (!s.valid) return best;

	const float cx = static_cast<float>(s.refdef.width)  * 0.5f;
	const float cy = static_cast<float>(s.refdef.height) * 0.5f;
	// FOV in Pixel: aim_fov relativ zum Spiel-FOV auf halbe Bildschirmbreite
	const float screen_fov = atanf(s.refdef.fov.x) * 2.0f * 57.2957795f;
	const float fov_px = (screen_fov > 1.0f)
		? (static_cast<float>(zx::i_aim_fov) / screen_fov) * (static_cast<float>(s.refdef.width) * 0.5f)
		: static_cast<float>(zx::i_aim_fov) * 3.0f;
	const std::uint64_t now = GetTickCount64();
	const int bone_id = target_bone();

	// name_array einmal lesen
	const auto na_base = cod::rd<std::uint64_t>(s.fn, s.ctx, s.base + cod::name_array::ptr);

	for (int slot = 0; slot < cod::kMaxSlots; ++slot) {
		if (slot == s.local_index) continue;

		const std::uint64_t p = s.client_base + static_cast<std::uint64_t>(slot) * cod::player::size;
		if (!cod::rd<std::uint8_t>(s.fn, s.ctx, p + cod::player::valid)) continue;

		// name_entry via name_index
		const auto name_idx = cod::rd<std::int32_t>(s.fn, s.ctx, p + cod::player::name_index);
		const std::uint64_t ne = (cod::is_heap(na_base) && name_idx >= 0 && name_idx < 1000)
			? na_base + static_cast<std::uint64_t>(name_idx) * cod::name_array::size : 0;
		// alive: health-basiert statt entry_alive (0x78 unzuverlaessig)
		const int health = ne ? cod::rd<std::int32_t>(s.fn, s.ctx, ne + cod::name_array::entry_health) : 150;
		if (ne && health <= 0) continue;

		// team (1 Byte!)
		const auto team = static_cast<int>(cod::rd<std::uint8_t>(s.fn, s.ctx, p + cod::player::team));
		if (team == s.local_team && team != 0 && zx::b_ignore_team) continue;

		// position: pos ist ein POINTER
		const auto pos_ptr = cod::rd<std::uint64_t>(s.fn, s.ctx, p + cod::player::pos);
		cod::Vec3 pos{};
		if (cod::is_heap(pos_ptr))
			pos = cod::rd<cod::Vec3>(s.fn, s.ctx, pos_ptr + cod::player::pos_data);
		if (!cod::plausible_pos(pos)) continue;

		const float wdist = cod::dist_m(s.camera, pos);
		if (wdist > static_cast<float>(zx::i_maxdist)) continue;

		// vis-check (visible_client_bits Offset unverifiziert — vorerst immer true)
		const bool vis = true; // esp::is_visible(s.fn, s.ctx, s.client_info, slot);

		// ziel-position: pos + hoehe fuer gewaehlten knochen (stance nicht verfuegbar)
		cod::Vec3 bone_pos = pos;
		switch (bone_id) {
			case cod::bone::head:   bone_pos.z += 70.0f; break;
			case cod::bone::neck:   bone_pos.z += 63.0f; break;
			case cod::bone::chest:  bone_pos.z += 49.0f; break;
			case cod::bone::pelvis: bone_pos.z += 28.0f; break;
			default:                bone_pos.z += 49.0f; break;
		}

		// prediction
		cod::Vec3 target_pos = bone_pos;
		cod::Vec3 vel{};
		if (zx::b_predict) {
			vel = estimate_velocity(slot, pos, now);
			// predict einen frame voraus (ca. 16ms bei 60fps, skaliert mit distanz)
			const float pred_time = wdist * 0.001f; // grobe schaetzung
			target_pos.x += vel.x * pred_time;
			target_pos.y += vel.y * pred_time;
			target_pos.z += vel.z * pred_time;
		}

		// W2S: gleicher origin wie ESP (local_pos bevorzugt, camera als fallback)
		const cod::Vec3& aim_origin = cod::plausible_pos(s.local_pos) ? s.local_pos : s.camera;
		esp::Vec2i sp{};
		if (!esp::w2s_cam(s.refdef, aim_origin, target_pos, sp)) continue;

		const float d2c = std::sqrt((sp.x - cx) * (sp.x - cx) + (sp.y - cy) * (sp.y - cy));
		if (d2c > fov_px) continue; // ausserhalb des aim-fov

		// hp (aus name_array, 0 wenn kein name_entry)
		const int hp = ne ? cod::rd<std::int32_t>(s.fn, s.ctx, ne + cod::name_array::entry_health) : 100;

		// prioritaet
		bool better = false;
		switch (zx::i_priority) {
			case 0: better = d2c < best.dist_to_cross; break; // naechste zum fadenkreuz
			case 1: better = wdist < best.world_dist; break;  // naechste distanz
			case 2: better = hp < best.hp; break;             // wenigste hp
			default: better = d2c < best.dist_to_cross; break;
		}

		if (better) {
			best.slot = slot;
			best.screen_x = sp.x;
			best.screen_y = sp.y;
			best.dist_to_cross = d2c;
			best.world_dist = wdist;
			best.hp = hp;
			best.visible = vis;
			best.pos = target_pos;
			best.velocity = vel;
		}
	}

	return best;
}

// smoothing: berechnet den maus-delta (pixel) fuer diesen frame
struct AimDelta { float dx, dy; bool has_target; };

inline AimDelta calc_delta(const esp::EspState& s, const AimTarget& tgt)
{
	if (tgt.slot < 0) return { 0, 0, false };

	const float cx = static_cast<float>(s.refdef.width)  * 0.5f;
	const float cy = static_cast<float>(s.refdef.height) * 0.5f;
	float dx = tgt.screen_x - cx;
	float dy = tgt.screen_y - cy;

	// recoil-kompensation
	if (zx::i_rcs > 0) {
		const cod::Vec2 recoil = cod::rd<cod::Vec2>(s.fn, s.ctx,
			s.client_info + cod::local::recoil);
		const float rcs_fac = static_cast<float>(zx::i_rcs) * 0.01f;
		// recoil ist in grad, umrechnen in pixel
		const float px_per_deg = cx / (std::atan(s.refdef.fov.x) * (180.0f / 3.14159265f));
		dx -= recoil.x * px_per_deg * rcs_fac;
		dy += recoil.y * px_per_deg * rcs_fac; // y invertiert
	}

	// smoothing
	const float smooth_fac = static_cast<float>(zx::i_smooth) * 0.01f;
	const float speed_fac  = static_cast<float>(zx::i_aimspeed) * 0.01f;

	switch (zx::i_smooth_mode) {
		case 0: { // advanced: distanz-basiert, mehr smooth bei grossen deltas
			const float d = std::sqrt(dx * dx + dy * dy);
			const float scale = speed_fac / (1.0f + d * smooth_fac * 0.05f);
			dx *= scale;
			dy *= scale;
			break;
		}
		case 1: { // basic: linearer faktor
			const float s2 = speed_fac * (1.0f - smooth_fac * 0.5f);
			dx *= s2;
			dy *= s2;
			break;
		}
		case 2: { // aim path: kurven-basiert (f_curve)
			const float d = std::sqrt(dx * dx + dy * dy);
			if (d > 0.1f) {
				// normalisierte distanz 0..1 auf die kurve mappen
				const float t = d / (static_cast<float>(s.refdef.width) * 0.5f);
				const float ti = t < 1.0f ? t : 1.0f;
				const int idx = static_cast<int>(ti * 24.0f);
				const float curve_val = (idx >= 0 && idx < 25) ? zx::f_curve[idx] : 0.5f;
				const float scale = speed_fac * (0.1f + curve_val * 0.9f);
				dx *= scale;
				dy *= scale;
			}
			break;
		}
	}

	return { dx, dy, true };
}

} // namespace aim
