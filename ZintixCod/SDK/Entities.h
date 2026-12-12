// Entity-Hilfen fuer Warzone mit Server-Culling.  Ohne Windows-Abhaengigkeit, damit sie testbar bleibt.
//
// Server-Culling heisst: der Client bekommt vom Server nur Spieler in Reichweite und Sicht.
// Ferne Spieler fehlen oder behalten eine alte Position.  Wo diese Grenze liegt und wie ein
// ungestreamter Eintrag aussieht, ist UNGEMESSEN: die Probe loggt dazu Distanz-Buckets und
// das Alter der Position.  Bis dahin filtert nichts (staleMs = 0).
#pragma once
#include "CodSDK.h"
#include <cmath>
#include <cstdint>
#include <array>

namespace cod {

inline constexpr int kMaxSlots = 200;

inline bool finite3(const Vec3& v)
{
	return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// Weltkoordinaten sind plausibel, wenn sie endlich, nicht 0/0/0 und nicht absurd gross sind.
inline bool plausible_pos(const Vec3& v)
{
	if (!finite3(v)) return false;
	if (v.x == 0.0f && v.y == 0.0f && v.z == 0.0f) return false;
	return std::fabs(v.x) < 1.0e6f && std::fabs(v.y) < 1.0e6f && std::fabs(v.z) < 1.0e6f;
}

// CoD rechnet in Zoll.
inline float dist_m(const Vec3& a, const Vec3& b)
{
	const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
	return std::sqrt(dx * dx + dy * dy + dz * dz) * 0.0254f;
}

// Merkt pro Spielerslot, wann sich die Position zuletzt geaendert hat.  Ein ungestreamter
// Eintrag friert dort ein; ein stehender Spieler tut das aber auch, deshalb bleibt der
// Filter aus, bis die Messung zeigt, ob das Alter die beiden Faelle trennt.
class CullTracker {
public:
	explicit CullTracker(std::uint64_t staleMs = 0) : staleMs_(staleMs) {}

	struct Info { std::uint64_t ageMs; bool stale; };

	Info Update(int slot, const Vec3& pos, std::uint64_t nowMs)
	{
		if (slot < 0 || slot >= kMaxSlots) return { 0, false };
		auto& e = slots_[slot];
		const bool fresh = e.lastMoveMs == 0 || std::fabs(pos.x - e.pos.x) > 0.01f
			|| std::fabs(pos.y - e.pos.y) > 0.01f || std::fabs(pos.z - e.pos.z) > 0.01f;
		if (fresh) { e.pos = pos; e.lastMoveMs = nowMs; }
		const std::uint64_t age = nowMs - e.lastMoveMs;
		return { age, staleMs_ != 0 && age > staleMs_ };
	}

	// Slot ungueltig geworden (tot, weg, Culling): beim Wiederauftauchen von vorn zaehlen.
	void Forget(int slot) { if (slot >= 0 && slot < kMaxSlots) slots_[slot] = {}; }

private:
	struct Entry { Vec3 pos{}; std::uint64_t lastMoveMs = 0; };
	std::array<Entry, kMaxSlots> slots_{};
	std::uint64_t staleMs_;
};

} // namespace cod
