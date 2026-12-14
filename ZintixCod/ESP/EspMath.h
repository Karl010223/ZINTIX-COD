// ESP-Mathematik: W2S nach Dev-Doku (Build 0x6B0296AE).
// RefDef: 72 Bytes, axis bei 0x24 (forward=0, right=1, up=2).
// Vorzeichen: MINUS (1.0 - x/fov/z), nicht plus.
// fov ist Divisor, kein Winkel — kein tan().
// Camera aus camera_base + camera_pos, vieworg ist Muell.
#pragma once
#include "CodSDK.h"
#include <cmath>
#include <cstdint>

namespace esp {

struct Vec2i { float x, y; };

// Overlay-Groesse (von Main.cpp gesetzt)
inline int g_overlay_w = 1920, g_overlay_h = 1080;

// W2S: axis[0]@0x30 = forward (empirisch bestaetigt), axis[1]@0x3C = UP.
// RIGHT wird aus forward berechnet (axis[2]@0x48 ist Muell).
// Formel nach Dev-Doku: (1.0 - dot/fov/z), MINUS-Vorzeichen.
inline bool w2s_cam(const cod::RefDef& ref, const cod::Vec3& cam, const cod::Vec3& world, Vec2i& out)
{
	if (ref.fov.x == 0.f || ref.fov.y == 0.f) return false;

	const float breite = ref.width  > 0 ? static_cast<float>(ref.width)  : static_cast<float>(g_overlay_w);
	const float hoehe  = ref.height > 0 ? static_cast<float>(ref.height) : static_cast<float>(g_overlay_h);
	if (breite <= 0.f || hoehe <= 0.f) return false;

	const cod::Vec3& fwd = ref.axis[0]; // forward (0x30, horizontal, bestaetigt)

	// RIGHT = forward x (0,0,1) — immer horizontal
	float fy = fwd.y, fx = fwd.x;
	float rlen = std::sqrt(fy*fy + fx*fx);
	if (rlen < 0.001f) return false;
	const cod::Vec3 right = { fy/rlen, -fx/rlen, 0.0f };

	// UP = right x forward (korrekt mit Pitch)
	const cod::Vec3 up = {
		right.y * fwd.z - right.z * fwd.y,
		right.z * fwd.x - right.x * fwd.z,
		right.x * fwd.y - right.y * fwd.x
	};

	const cod::Vec3 lokal = { world.x - cam.x, world.y - cam.y, world.z - cam.z };

	const float z = lokal.x * fwd.x   + lokal.y * fwd.y   + lokal.z * fwd.z;   // FORWARD
	if (z < 0.01f) return false;

	const float x = lokal.x * right.x + lokal.y * right.y + lokal.z * right.z; // RIGHT
	const float y = lokal.x * up.x    + lokal.y * up.y    + lokal.z * up.z;    // UP

	const float zInv = 1.0f / z;
	float sx = (breite * 0.5f) * (1.0f - (x / ref.fov.x * zInv));
	float sy = (hoehe  * 0.5f) * (1.0f - (y / ref.fov.y * zInv));

	if (!std::isfinite(sx) || !std::isfinite(sy)) return false;

	sx *= static_cast<float>(g_overlay_w) / breite;
	sy *= static_cast<float>(g_overlay_h) / hoehe;
	out.x = sx; out.y = sy;

	if (out.x < -500 || out.x > g_overlay_w + 500 || out.y < -500 || out.y > g_overlay_h + 500)
		return false;
	return true;
}

// bone-position aus bone_base lesen.
inline cod::Vec3 get_bone_pos(cod::ReadFn fn, void* ctx, std::uint64_t bone_base,
	int slot, int bone_id, const cod::Vec3& player_pos)
{
	cod::Vec3 pos{};
	if (!bone_base || slot < 0 || slot >= cod::kMaxSlots) return pos;

	const std::uint64_t bone_ptr = bone_base + static_cast<std::uint64_t>(slot) * cod::bone::size;
	if (!cod::is_heap(bone_ptr)) return pos;

	const std::uint64_t mtx = cod::rd<std::uint64_t>(fn, ctx, bone_ptr + cod::bone::offset);
	if (!cod::is_heap(mtx)) return pos;

	// bone_id muss bereits aufgeloest sein (get_bone_index)
	const std::uint64_t entry = mtx + static_cast<std::uint64_t>(bone_id) * 0x20;

	const float bx = cod::rd<float>(fn, ctx, entry + 0x0C);
	const float by = cod::rd<float>(fn, ctx, entry + 0x1C);
	const float bz = cod::rd<float>(fn, ctx, entry + 0x2C);

	if (std::fabs(bx) > 200.0f || std::fabs(by) > 200.0f || std::fabs(bz) > 200.0f)
		return pos;

	pos.x = player_pos.x + bx;
	pos.y = player_pos.y + by;
	pos.z = player_pos.z + bz;

	if (!cod::plausible_pos(pos)) return cod::Vec3{};
	return pos;
}

inline cod::Vec3 get_bone_pos_safe(cod::ReadFn fn, void* ctx, std::uint64_t bone_base,
	int slot, int bone_id, const cod::Vec3& player_pos, float stance_height)
{
	const cod::Vec3 bp = get_bone_pos(fn, ctx, bone_base, slot, bone_id, player_pos);
	if (cod::plausible_pos(bp)) return bp;
	cod::Vec3 fb = player_pos;
	switch (bone_id) {
		case cod::bone::head:   fb.z += stance_height; break;
		case cod::bone::neck:   fb.z += stance_height * 0.9f; break;
		case cod::bone::chest:  fb.z += stance_height * 0.7f; break;
		case cod::bone::pelvis: fb.z += stance_height * 0.4f; break;
		default: fb.z += stance_height * 0.5f; break;
	}
	return fb;
}

struct Box2D { float x, y, w, h; bool valid; };
inline Box2D calc_box(const cod::RefDef& ref, const cod::Vec3& cam, const cod::Vec3& head, const cod::Vec3& feet)
{
	Vec2i sh{}, sf{};
	if (!w2s_cam(ref, cam, head, sh) || !w2s_cam(ref, cam, feet, sf))
		return { 0, 0, 0, 0, false };
	const float h = sf.y - sh.y;
	if (h < 2.0f) return { 0, 0, 0, 0, false };
	const float w = h * 0.42f;
	return { sh.x - w * 0.5f, sh.y, w, h, true };
}

struct Corner { Vec2i tl, tr, bl, br; float len; };
inline Corner calc_corners(const Box2D& b)
{
	const float l = (b.w < b.h ? b.w : b.h) * 0.25f;
	return {
		{ b.x, b.y },
		{ b.x + b.w, b.y },
		{ b.x, b.y + b.h },
		{ b.x + b.w, b.y + b.h },
		l
	};
}

} // namespace esp
