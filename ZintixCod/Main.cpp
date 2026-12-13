// Zintix COD: Probe (Schritt 1).  Verbindet per DMA, findet das Spiel und gibt aus, ob die
// Offsets und die Entschluesselung aus dem Export zum laufenden Build passen.  Noch kein ESP.
#include <Windows.h>
#include <cstdio>
#include <cstdarg>
#include <cstdint>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include "vmmdll.h"
#include "CodSDK.h"
#include "Entities.h"

#pragma comment(lib, "vmm.lib")
#pragma comment(lib, "leechcore.lib")
#pragma comment(lib, "FTD3XX.lib")

namespace {

struct Ctx { VMM_HANDLE h = nullptr; DWORD pid = 0; };

bool ReadMem(void* c, std::uint64_t addr, void* dst, std::size_t size)
{
	auto* x = static_cast<Ctx*>(c);
	if (!dst || !size || addr < 0x10000 || addr > 0x7FFFFFFFFFFFull) return false;
	DWORD n = 0;
	return VMMDLL_MemReadEx(x->h, x->pid, addr, static_cast<PBYTE>(dst), static_cast<DWORD>(size),
		&n, VMMDLL_FLAG_NOCACHE) && n == size;
}

FILE* g_log = nullptr;
void Log(const char* fmt, ...)
{
	char buf[512];
	va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
	std::printf("%s\n", buf);
	if (g_log) { std::fprintf(g_log, "%s\n", buf); std::fflush(g_log); }
}

// Spielerslots lesen und zeigen, was der Server dem Client ueberhaupt streamt.  Die Bedeutung der
// Felder (valid, pos/pos_data, name_array) ist aus dem Export uebernommen und UNGEPRUEFT: beide
// Positions-Lesarten stehen im Log, damit sich zeigt, welche stimmt.
void DumpPlayers(Ctx& ctx, std::uint64_t base, std::uint64_t clientInfo, std::uint64_t clientBase,
	const cod::Vec3& cam, cod::CullTracker& trk)
{
	if (!cod::is_heap(clientBase)) { Log("    spieler: client_base ungueltig, uebersprungen"); return; }
	const std::uint64_t now = GetTickCount64();
	const int localIdx = cod::read_local_index(ReadMem, &ctx, clientInfo);
	constexpr int kSlots = cod::kMaxSlots;
	const char* const labels[5] = { "<100m", "<250m", "<500m", "<1000m", ">=1000m" };
	const float limits[4] = { 100.0f, 250.0f, 500.0f, 1000.0f };
	int bucket[5] = {}, nValid = 0, nPos = 0, shown = 0;
	std::uint64_t maxAge = 0;
	for (int s = 0; s < kSlots; ++s) {
		const std::uint64_t p = clientBase + static_cast<std::uint64_t>(s) * cod::player::size;
		if (!cod::rd<std::uint8_t>(ReadMem, &ctx, p + cod::player::valid)) { trk.Forget(s); continue; }
		++nValid;
		const auto team = cod::rd<std::uint8_t>(ReadMem, &ctx, p + cod::player::team);
		const auto posPtr = cod::rd<std::uint64_t>(ReadMem, &ctx, p + cod::player::pos);
		const auto posA = cod::rd<cod::Vec3>(ReadMem, &ctx, p + cod::player::pos);
		cod::Vec3 posB{};
		if (cod::is_heap(posPtr)) posB = cod::rd<cod::Vec3>(ReadMem, &ctx, posPtr + cod::player::pos_data);
		const cod::Vec3& pos = cod::plausible_pos(posB) ? posB : posA;
		float d = -1.0f;
		std::uint64_t age = 0;
		if (cod::plausible_pos(pos)) {
			++nPos;
			d = cod::dist_m(cam, pos);
			age = trk.Update(s, pos, now).ageMs;
			if (age > maxAge) maxAge = age;
			int b = 0; while (b < 4 && d >= limits[b]) ++b;
			++bucket[b];
		}
		if (shown < 12) {
			const std::uint64_t e = base + cod::name_array::ptr + static_cast<std::uint64_t>(s) * cod::name_array::size;
			char name[33] = {};
			ReadMem(&ctx, e + cod::name_array::entry_name, name, 32);
			for (char& c : name) if (c && (c < 32 || c > 126)) c = '?';
			Log("    slot %3d%s team=%d d=%.0fm age=%llums hp=%d alive=%d posB=%s name=\"%s\"", s, s == localIdx ? " (lokal?)" : "",
				team, d, (unsigned long long)age, cod::rd<std::int32_t>(ReadMem, &ctx, e + cod::name_array::entry_health),
				cod::rd<std::int32_t>(ReadMem, &ctx, e + cod::name_array::entry_alive),
				cod::plausible_pos(posB) ? "ja" : "nein", name);
			++shown;
		}
	}
	Log("    spieler: valid=%d mit_pos=%d lokal_index=%d  %s=%d %s=%d %s=%d %s=%d %s=%d  max_alter=%llums",
		nValid, nPos, localIdx, labels[0], bucket[0], labels[1], bucket[1], labels[2], bucket[2],
		labels[3], bucket[3], labels[4], bucket[4], (unsigned long long)maxAge);
}

} // namespace

int main(int argc, char** argv)
{
	const char* procName = argc > 1 ? argv[1] : "cod.exe";
	fopen_s(&g_log, "cod-probe.log", "w");
	Log("Zintix COD Probe, Prozess: %s", procName);

	LPSTR args[] = { (LPSTR)"", (LPSTR)"-device", (LPSTR)"fpga://algo=0" };
	Ctx ctx;
	ctx.h = VMMDLL_Initialize(3, args);
	if (!ctx.h) { Log("[-] VMM konnte nicht gestartet werden (Karte/Treiber?)"); return 1; }
	Log("[+] VMM verbunden");

	if (!VMMDLL_PidGetFromName(ctx.h, const_cast<LPSTR>(procName), &ctx.pid) || !ctx.pid) {
		Log("[-] Prozess %s nicht gefunden (Spiel gestartet?)", procName); return 2;
	}
	PVMMDLL_MAP_MODULEENTRY mod = nullptr;
	if (!VMMDLL_Map_GetModuleFromNameU(ctx.h, ctx.pid, const_cast<LPSTR>(procName), &mod, 0) || !mod) {
		Log("[-] Hauptmodul nicht gefunden"); return 3;
	}
	const std::uint64_t base = mod->vaBase;
	VMMDLL_MemFree(mod);

	VMMDLL_PROCESS_INFORMATION info{};
	SIZE_T cb = sizeof(info);
	info.magic = VMMDLL_PROCESS_INFORMATION_MAGIC;
	info.wVersion = VMMDLL_PROCESS_INFORMATION_VERSION;
	if (!VMMDLL_ProcessGetInformation(ctx.h, ctx.pid, &info, &cb)) { Log("[-] Prozess-Info fehlgeschlagen"); return 4; }
	const std::uint64_t peb = info.win.vaPEB;
	Log("[+] pid=%lu base=0x%llX peb=0x%llX", ctx.pid, (unsigned long long)base, (unsigned long long)peb);

	// Build-Abgleich: PE-Zeitstempel des laufenden Spiels gegen die Werte aus dem Export.
	const auto lfanew = cod::rd<std::uint32_t>(ReadMem, &ctx, base + 0x3C);
	const auto stamp  = cod::rd<std::uint32_t>(ReadMem, &ctx, base + lfanew + 8);
	const auto size   = cod::rd<std::uint32_t>(ReadMem, &ctx, base + lfanew + 0x50);
	Log("Build: PE-Zeitstempel=0x%08X SizeOfImage=0x%X  (Export: Decrypt 0x6A6D4AEF, globals 0x%08llX) -> %s",
		stamp, size, (unsigned long long)cod::globals::timestamp,
		stamp == 0x6A6D4AEFu ? "passt zum Decrypt-Stand"
		: stamp == cod::globals::timestamp ? "passt zum globals-Stand" : "PASST ZU KEINEM, Offsets veraltet");

	Log("\n--- Decrypt via Emulator ---");
	// Debug: Emulator-Diagnose
	{
		Log("[DBG] stub_ci=0x%llX stub_cb=0x%llX peb=0x%llX",
			(unsigned long long)cod::decrypt_rva::stub_client_info,
			(unsigned long long)cod::decrypt_rva::stub_client_base,
			(unsigned long long)peb);
		uint8_t stub_bytes[8] = {};
		ReadMem(&ctx, base + cod::decrypt_rva::stub_client_info, stub_bytes, 8);
		Log("[DBG] stub_ci bytes: %02X %02X %02X %02X %02X %02X %02X %02X",
			stub_bytes[0], stub_bytes[1], stub_bytes[2], stub_bytes[3],
			stub_bytes[4], stub_bytes[5], stub_bytes[6], stub_bytes[7]);
	}

	cod::CullTracker tracker(0); // Filter aus, bis die Messung die Grenze zeigt
	for (int i = 0; i < 10; ++i) {
		const int mode = cod::probe_client_info_mode(ReadMem, &ctx, base, peb);
		const auto ci = cod::decrypt_client_info(ReadMem, &ctx, base, peb);
		const auto cb2 = ci && cod::is_heap(ci) ? cod::decrypt_client_base(ReadMem, &ctx, base, peb, ci) : 0;
		const auto bb = cod::decrypt_bone_base(ReadMem, &ctx, base, peb);
		const auto rd = cod::get_refdef_ptr(ReadMem, &ctx, base);
		Log("[%d] peb-mode=%d client_info=0x%llX%s client_base=0x%llX%s bone_base=0x%llX%s refdef=0x%llX%s", i, mode,
			(unsigned long long)ci, cod::is_heap(ci) ? "" : " (!)",
			(unsigned long long)cb2, cod::is_heap(cb2) ? "" : " (!)",
			(unsigned long long)bb, cod::is_heap(bb) ? "" : " (!)",
			(unsigned long long)rd, cod::is_heap(rd) ? "" : " (!)");
		if (cod::is_heap(rd)) {
			const auto r = cod::rd<cod::RefDef>(ReadMem, &ctx, rd);
			Log("    refdef: %dx%d fov=%.3f/%.3f", r.width, r.height, r.fov.x, r.fov.y);
		}
		const auto camPtr = cod::rd<std::uint64_t>(ReadMem, &ctx, base + cod::camera::base);
		const auto cam = cod::read_camera_pos(ReadMem, &ctx, camPtr);
		const auto ang = cod::read_camera_angles(ReadMem, &ctx, camPtr);
		Log("    camera: pos=(%.1f %.1f %.1f) angles=(%.1f %.1f) ptr=0x%llX",
			cam.x, cam.y, cam.z, ang.x, ang.y, (unsigned long long)camPtr);
		DumpPlayers(ctx, base, ci, cb2, cam, tracker);
		Sleep(1000);
	}
	// --- DELTA-SCANNER: liest Slots 2x mit Pause, findet was sich AENDERT (=Position) ---
	{
		const auto ci = cod::decrypt_client_info(ReadMem, &ctx, base, peb);
		const auto cb = ci && cod::is_heap(ci) ? cod::decrypt_client_base(ReadMem, &ctx, base, peb, ci) : 0;
		if (!cod::is_heap(cb)) { Log("[DELTA] client_base ungueltig"); goto done; }

		// Teste mehrere struct sizes
		const uint32_t sizes_to_try[] = { 0x2EE0, 0x3080, 0x3058, 0x2D48 };
		for (uint32_t ps : sizes_to_try) {
			Log("\n=== DELTA-SCAN struct_size=0x%X ===", ps);

			// Snapshot 1
			Log("[DELTA] Snapshot 1...");
			std::vector<std::vector<uint8_t>> snap1(155);
			for (int s = 0; s < 155; s++) {
				snap1[s].resize(ps, 0);
				ReadMem(&ctx, cb + (uint64_t)s * ps, snap1[s].data(), ps);
			}

			// Warte 3 Sekunden
			Log("[DELTA] Warte 3 Sekunden (Spieler bewegen sich)...");
			Sleep(3000);

			// Snapshot 2
			Log("[DELTA] Snapshot 2...");
			std::vector<std::vector<uint8_t>> snap2(155);
			for (int s = 0; s < 155; s++) {
				snap2[s].resize(ps, 0);
				ReadMem(&ctx, cb + (uint64_t)s * ps, snap2[s].data(), ps);
			}

			// Vergleiche: finde Offsets wo sich float3-Werte geaendert haben
			std::map<uint32_t, int> pos_changes;  // offset -> wie viele slots hatten float3-Aenderung
			std::map<uint32_t, int> stable_small;  // offset -> wie viele slots haben stabile kleine ints (team)
			std::map<uint32_t, int> is_one;        // offset -> wie viele slots haben int32==1 (valid)
			int active_slots = 0;

			for (int s = 0; s < 155; s++) {
				// Slot hat Daten?
				bool has1 = false, has2 = false;
				for (uint32_t i = 0; i < ps && i < 0x200; i += 8) {
					if (*(uint64_t*)&snap1[s][i] != 0) has1 = true;
					if (*(uint64_t*)&snap2[s][i] != 0) has2 = true;
				}
				if (!has1 || !has2) continue;
				active_slots++;

				for (uint32_t off = 0; off + 12 < ps; off += 4) {
					// POS: float3 die sich zwischen Snapshots geaendert hat
					float f1x = *(float*)&snap1[s][off], f1y = *(float*)&snap1[s][off+4], f1z = *(float*)&snap1[s][off+8];
					float f2x = *(float*)&snap2[s][off], f2y = *(float*)&snap2[s][off+4], f2z = *(float*)&snap2[s][off+8];
					bool plaus1 = f1x > -20000 && f1x < 20000 && f1y > -20000 && f1y < 20000 && f1z > -2000 && f1z < 2000 && f1x == f1x && f1y == f1y;
					bool plaus2 = f2x > -20000 && f2x < 20000 && f2y > -20000 && f2y < 20000 && f2z > -2000 && f2z < 2000 && f2x == f2x && f2y == f2y;
					bool changed = (f1x != f2x || f1y != f2y || f1z != f2z);
					if (plaus1 && plaus2 && changed && (f1x != 0 || f1y != 0)) {
						pos_changes[off]++;
					}

					// TEAM: int32 gleich in beiden Snapshots, Wert 1-200
					int32_t i1 = *(int32_t*)&snap1[s][off], i2 = *(int32_t*)&snap2[s][off];
					if (i1 == i2 && i1 >= 1 && i1 <= 200) stable_small[off]++;

					// VALID: int32 == 1 in beiden
					if (i1 == 1 && i2 == 1) is_one[off]++;
				}
			}
			Log("[DELTA] %d aktive Slots", active_slots);

			// POS: Offsets sortiert nach Anzahl Aenderungen
			Log("\n--- pos (float3 die sich AENDERT) ---");
			std::vector<std::pair<int, uint32_t>> pos_sorted;
			for (auto& [off, cnt] : pos_changes) if (cnt >= 2) pos_sorted.push_back({cnt, off});
			std::sort(pos_sorted.begin(), pos_sorted.end(), [](auto& a, auto& b) { return a.first > b.first; });
			for (int i = 0; i < 15 && i < (int)pos_sorted.size(); i++) {
				uint32_t o = pos_sorted[i].second;
				float ex = *(float*)&snap2[0][o], ey = *(float*)&snap2[0][o+4], ez = *(float*)&snap2[0][o+8];
				Log("  0x%04X  (%d/%d changed)  val=(%.1f, %.1f, %.1f)", o, pos_sorted[i].first, active_slots, ex, ey, ez);
			}

			// TEAM
			Log("\n--- team (stabil 1-200) ---");
			std::vector<std::pair<int, uint32_t>> team_sorted;
			for (auto& [off, cnt] : stable_small) if (cnt >= 3 && cnt < active_slots) team_sorted.push_back({cnt, off});
			std::sort(team_sorted.begin(), team_sorted.end(), [](auto& a, auto& b) { return a.first > b.first; });
			for (int i = 0; i < 10 && i < (int)team_sorted.size(); i++) {
				int32_t ex = *(int32_t*)&snap2[0][team_sorted[i].second];
				Log("  0x%04X  (%d/%d)  val=%d", team_sorted[i].second, team_sorted[i].first, active_slots, ex);
			}

			// VALID
			Log("\n--- valid (==1 stabil) ---");
			std::vector<std::pair<int, uint32_t>> valid_sorted;
			for (auto& [off, cnt] : is_one) if (cnt >= 3) valid_sorted.push_back({cnt, off});
			std::sort(valid_sorted.begin(), valid_sorted.end(), [](auto& a, auto& b) { return a.first > b.first; });
			for (int i = 0; i < 10 && i < (int)valid_sorted.size(); i++)
				Log("  0x%04X  (%d/%d)", valid_sorted[i].second, valid_sorted[i].first, active_slots);

			// Zusammenfassung
			Log("\n=== ERGEBNIS size=0x%X ===", ps);
			if (!pos_sorted.empty()) Log("player::pos    = 0x%04X  (%d slots bewegt)", pos_sorted[0].second, pos_sorted[0].first);
			else Log("player::pos    = NICHT GEFUNDEN (niemand bewegt sich?)");
			if (!team_sorted.empty()) Log("player::team   = 0x%04X  (%d slots)", team_sorted[0].second, team_sorted[0].first);
			if (!valid_sorted.empty()) Log("player::valid  = 0x%04X  (%d slots)", valid_sorted[0].second, valid_sorted[0].first);

			// Wenn pos gefunden, diesen Size nehmen und aufhoeren
			if (!pos_sorted.empty() && pos_sorted[0].first >= 5) {
				Log("\n[+] Struct size 0x%X sieht gut aus, breche ab.", ps);
				break;
			}
		}
	}
	done:

	Log("Fertig. Bitte cod-probe.log schicken.");
	VMMDLL_Close(ctx.h);
	if (g_log) { fclose(g_log); g_log = nullptr; }
	return 0;
}
