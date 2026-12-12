// ESP-Mathematik: W2S, Box-Berechnung, Bone-Positionen.
// Rein mathematisch, keine Render-Abhaengigkeit.
#pragma once
#include "CodSDK.h"
#include <cmath>
#include <cstdint>

namespace esp {

struct Vec2i { float x, y; };

// world_to_screen: RefDef-basierte Projektion.
// Gibt false zurueck wenn der Punkt hinter der Kamera liegt.
inline bool w2s(const cod::RefDef& ref, const cod::Vec3& world, Vec2i& out)
{
	const cod::Vec3 delta = {
		world.x - ref.axis[0].x,
		world.y - ref.axis[0].y,
		world.z - ref.axis[0].z
	};
	// axis[1] = right, axis[2] = up, axis[0] stored as origin in first slot
	// RefDef layout: axis[0]=viewOrigin, axis[1]=viewAxis[0] (forward), axis[2]=viewAxis[1] (right)
	// But the actual layout from the game: fov.x/y are tan(fov/2) already.
	// viewAxis: [0]=forward [1]=right [2]=up stored after the origin
	// We need to read them correctly from the RefDef struct.
	//
	// RefDef memory:
	//   x, y, width, height  (4 ints = 16 bytes)
	//   fov.x, fov.y         (2 floats = 8 bytes)
	//   pad1[8], pad2[4]     (12 bytes)
	//   axis[0] = viewOrigin (Vec3, 12 bytes)
	//   axis[1] = viewAxis forward (Vec3, 12 bytes)  -- but we only have 3 axes in the struct
	//
	// Looking at how RefDef is used: axis[0..2] represent the 3x3 view matrix rows
	// after the origin. Let's treat them as:
	//   axis[0] = view origin
	//   axis[1] = forward
	//   axis[2] = right
	// But typically in CoD the layout after origin is forward/right/up as separate Vec3s.
	// Since the struct only has 3 Vec3 slots, and the probe reads refdef as-is,
	// we need a proper RefDef with the full view matrix.

	// Standard CoD W2S: project using view vectors from refdef
	// The fov values are tan(halfFov), and axis is [origin, forward, right, up] but
	// our struct only captures 3. For now, derive from the available data.
	// Actually: the common approach reads the full 4x4-equivalent data.
	// Let's use the classic approach: read view origin + 3 axis vectors.
	// Our RefDef has 3 axes which map to: origin, forward, right.
	// We need 'up' too, so we cross-product it.

	// axis[0] = origin, axis[1] = forward, axis[2] = right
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
	if (dot_fwd < 0.1f) return false; // hinter der kamera

	const float dot_right = d.x * right.x + d.y * right.y + d.z * right.z;
	const float dot_up    = d.x * up.x    + d.y * up.y    + d.z * up.z;

	const float cx = static_cast<float>(ref.width)  * 0.5f;
	const float cy = static_cast<float>(ref.height) * 0.5f;

	out.x = cx + dot_right * (cx / (ref.fov.x * dot_fwd));
	out.y = cy - dot_up    * (cy / (ref.fov.y * dot_fwd));
	return true;
}

// bone-position aus bone_base lesen.
// bone_base zeigt auf die bone-matrix-tabelle, slot ist der spieler-index,
// bone_id ist der knochen (head=7, neck=6, chest=5, pelvis=0).
inline cod::Vec3 get_bone_pos(cod::ReadFn fn, void* ctx, std::uint64_t bone_base,
	int slot, int bone_id, const cod::Vec3& player_pos)
{
	cod::Vec3 pos{};
	if (!bone_base) return pos;
	const std::uint64_t bone_ptr = bone_base + static_cast<std::uint64_t>(slot) * cod::bone::size;
	if (!cod::is_heap(bone_ptr)) return pos;

	// base_pos offset inside bone struct gives the matrix base
	const std::uint64_t mtx = cod::rd<std::uint64_t>(fn, ctx, bone_ptr + cod::bone::base_pos);
	if (!cod::is_heap(mtx)) return pos;

	// each bone is a 4x4-ish transform, offset = bone_id * 0x20 (32 bytes: 4 floats per row, 2 rows used)
	const std::uint64_t bone_addr = mtx + static_cast<std::uint64_t>(bone_id) * 0x20 + cod::bone::offset;
	struct BoneData { float m[6]; }; // row0: right.x, up.x, fwd.x, pos.x  row1: right.y, up.y, fwd.y, pos.y
	// actually: standard CoD bone matrix is 3x4 column-major, positions at [3], [7], [11]
	// but typically read as: offset + bone_id * 0x20 gives the 32-byte entry
	// pos.x = *(float*)(entry + 0x0C), pos.y = *(float*)(entry + 0x1C) or similar

	// simplified: read the pos directly from the common layout
	// entry + 0x0C = pos.x component, entry + 0x1C = pos.y, pos.z from base_pos
	// This varies by game version. Standard WZ layout:
	const std::uint64_t entry = mtx + static_cast<std::uint64_t>(bone_id) * 0x20;
	pos.x = player_pos.x + cod::rd<float>(fn, ctx, entry + 0x0C);
	pos.y = player_pos.y + cod::rd<float>(fn, ctx, entry + 0x1C);
	// z is tricky - some versions store it differently
	// common: z offset from bone_base_pos global
	pos.z = player_pos.z + cod::rd<float>(fn, ctx, entry + 0x2C);

	return pos;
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
	const float w = h * 0.42f; // koerper-seitenverhaeltnis
	return { sh.x - w * 0.5f, sh.y, w, h, true };
}

// Corner-box: nur die ecken zeichnen (laenge = 25% der seitenlaenge)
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
