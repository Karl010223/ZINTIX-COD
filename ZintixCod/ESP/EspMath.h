// ESP-Mathematik: W2S, Box-Berechnung, Bone-Positionen.
// Rein mathematisch, keine Render-Abhaengigkeit.
#pragma once
#include "CodSDK.h"
#include <cmath>
#include <cstdint>

namespace esp {

struct Vec2i { float x, y; };

// world_to_screen: RefDef-basierte Projektion.
// axis[0] = viewOrigin, axis[1] = forward, axis[2] = right.
// up wird per cross-product berechnet.
inline bool w2s(const cod::RefDef& ref, const cod::Vec3& world, Vec2i& out)
{
	const cod::Vec3& origin  = ref.axis[0];
	const cod::Vec3& forward = ref.axis[1];
	const cod::Vec3& right   = ref.axis[2];

	// up = forward x right
	const cod::Vec3 up = {
		forward.y * right.z - forward.z * right.y,
		forward.z * right.x - forward.x * right.z,
		forward.x * right.y - forward.y * right.x
	};

	const cod::Vec3 d = {
		world.x - origin.x,
		world.y - origin.y,
		world.z - origin.z
	};

	const float dot_fwd = d.x * forward.x + d.y * forward.y + d.z * forward.z;
	if (dot_fwd < 0.1f) return false;

	const float dot_right = d.x * right.x + d.y * right.y + d.z * right.z;
	const float dot_up    = d.x * up.x    + d.y * up.y    + d.z * up.z;

	const float cx = static_cast<float>(ref.width)  * 0.5f;
	const float cy = static_cast<float>(ref.height) * 0.5f;

	out.x = cx + dot_right * (cx / (ref.fov.x * dot_fwd));
	out.y = cy - dot_up    * (cy / (ref.fov.y * dot_fwd));
	return true;
}

// W2S mit axis_mode: F1 wechselt zwischen 3 Modi.
// axis[2] ist Muell, UP wird immer berechnet.
inline int g_axis_mode_ref = 0; // wird von Main.cpp gesetzt
inline bool w2s_cam(const cod::RefDef& ref, const cod::Vec3& cam, const cod::Vec3& world, Vec2i& out,
	int axis_mode = -1)
{
	if (axis_mode < 0) axis_mode = g_axis_mode_ref;

	cod::Vec3 forward, right, up;

	if (axis_mode == 0) {
		// Mode 0: axis[0]=forward, axis[1]=right
		forward = ref.axis[0];
		right   = ref.axis[1];
	} else if (axis_mode == 1) {
		// Mode 1: axis[0]=forward, RIGHT berechnet aus forward x (0,0,1)
		forward = ref.axis[0];
		float fy = forward.y, fx = forward.x;
		float rlen = std::sqrt(fy*fy + fx*fx);
		if (rlen < 0.001f) return false;
		right = { fy/rlen, -fx/rlen, 0.0f };
	} else {
		// Mode 2: axis[1]=forward, axis[0]=right (vertauscht)
		forward = ref.axis[1];
		right   = ref.axis[0];
	}

	// UP = forward x right
	up = {
		forward.y * right.z - forward.z * right.y,
		forward.z * right.x - forward.x * right.z,
		forward.x * right.y - forward.y * right.x
	};

	const cod::Vec3 d = {
		world.x - cam.x,
		world.y - cam.y,
		world.z - cam.z
	};

	const float dot_fwd = d.x * forward.x + d.y * forward.y + d.z * forward.z;
	if (dot_fwd < 0.1f) return false;

	const float dot_right = d.x * right.x + d.y * right.y + d.z * right.z;
	const float dot_up    = d.x * up.x    + d.y * up.y    + d.z * up.z;

	const float cx = static_cast<float>(ref.width)  * 0.5f;
	const float cy = static_cast<float>(ref.height) * 0.5f;

	out.x = cx + dot_right * (cx / (ref.fov.x * dot_fwd));
	out.y = cy - dot_up    * (cy / (ref.fov.y * dot_fwd));

	if (out.x < -500 || out.x > ref.width + 500 || out.y < -500 || out.y > ref.height + 500)
		return false;

	return true;
}

// bone-position aus bone_base lesen.
// validiert jeden schritt und gibt 0/0/0 zurueck wenn irgendwas nicht stimmt.
// fallback: wenn bone-daten unplausibel sind, wird player_pos + hoehe benutzt.
inline cod::Vec3 get_bone_pos(cod::ReadFn fn, void* ctx, std::uint64_t bone_base,
	int slot, int bone_id, const cod::Vec3& player_pos)
{
	cod::Vec3 pos{};
	if (!bone_base || slot < 0 || slot >= cod::kMaxSlots) return pos;

	const std::uint64_t bone_ptr = bone_base + static_cast<std::uint64_t>(slot) * cod::bone::size;
	if (!cod::is_heap(bone_ptr)) return pos;

	const std::uint64_t mtx = cod::rd<std::uint64_t>(fn, ctx, bone_ptr + cod::bone::base_pos);
	if (!cod::is_heap(mtx)) return pos;

	// CoD bone-matrix: 3x4 column-major pro bone, 0x20 bytes pro eintrag.
	// position ist bei offsets +0x0C (x), +0x1C (y), +0x2C (z) relativ zum eintrag.
	// diese werte sind deltas relativ zur spieler-position.
	const std::uint64_t entry = mtx + static_cast<std::uint64_t>(bone_id) * 0x20;

	const float bx = cod::rd<float>(fn, ctx, entry + 0x0C);
	const float by = cod::rd<float>(fn, ctx, entry + 0x1C);
	const float bz = cod::rd<float>(fn, ctx, entry + 0x2C);

	// plausibilitaet: bone-offsets sollten nicht absurd gross sein (< 200 zoll vom spieler)
	if (std::fabs(bx) > 200.0f || std::fabs(by) > 200.0f || std::fabs(bz) > 200.0f)
		return pos; // unplausibel — caller nutzt stance-basierte hoehe

	pos.x = player_pos.x + bx;
	pos.y = player_pos.y + by;
	pos.z = player_pos.z + bz;

	// finaler check: resultat muss auch plausibel sein
	if (!cod::plausible_pos(pos)) return cod::Vec3{};
	return pos;
}

// bone-position mit automatischem fallback auf stance-hoehe
inline cod::Vec3 get_bone_pos_safe(cod::ReadFn fn, void* ctx, std::uint64_t bone_base,
	int slot, int bone_id, const cod::Vec3& player_pos, float stance_height)
{
	const cod::Vec3 bp = get_bone_pos(fn, ctx, bone_base, slot, bone_id, player_pos);
	if (cod::plausible_pos(bp)) return bp;
	// fallback: spielerposition + hoehe je nach knochen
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

// 2D-box aus kopf- und fuss-position berechnen.
struct Box2D { float x, y, w, h; bool valid; };
inline Box2D calc_box(const cod::RefDef& ref, const cod::Vec3& head, const cod::Vec3& feet)
{
	Vec2i sh{}, sf{};
	if (!w2s(ref, head, sh) || !w2s(ref, feet, sf))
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
