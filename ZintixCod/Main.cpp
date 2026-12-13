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
	const int localIdx = cod::rd<std::int32_t>(ReadMem, &ctx, clientInfo + cod::local::index);
	constexpr int kSlots = cod::kMaxSlots;
	const char* const labels[5] = { "<100m", "<250m", "<500m", "<1000m", ">=1000m" };
	const float limits[4] = { 100.0f, 250.0f, 500.0f, 1000.0f };
	int bucket[5] = {}, nValid = 0, nPos = 0, shown = 0;
	std::uint64_t maxAge = 0;
	for (int s = 0; s < kSlots; ++s) {
		const std::uint64_t p = clientBase + static_cast<std::uint64_t>(s) * cod::player::size;
		if (!cod::rd<std::uint32_t>(ReadMem, &ctx, p + cod::player::valid)) { trk.Forget(s); continue; }
		++nValid;
		const auto team = cod::rd<std::int32_t>(ReadMem, &ctx, p + cod::player::team);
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
		const auto cam = cod::decrypt_camera_origin(ReadMem, &ctx, base + cod::camera::base);
		const auto raw = cod::rd<cod::Vec3>(ReadMem, &ctx, base + cod::camera::base + 0x1F4);
		Log("    camera: dec=(%.1f %.1f %.1f) raw1F4=(%.1f %.1f %.1f)", cam.x, cam.y, cam.z, raw.x, raw.y, raw.z);
		DumpPlayers(ctx, base, ci, cb2, cod::plausible_pos(cam) ? cam : raw, tracker);
		Sleep(1000);
	}
	// --- Player-Struct-Scanner: findet pos/team/valid/health Offsets ---
	{
		const auto ci = cod::decrypt_client_info(ReadMem, &ctx, base, peb);
		const auto cb = ci && cod::is_heap(ci) ? cod::decrypt_client_base(ReadMem, &ctx, base, peb, ci) : 0;
		if (cod::is_heap(cb)) {
			Log("\n--- Player-Struct Offset Scanner (client_base=0x%llX, size=0x%X) ---",
				(unsigned long long)cb, cod::player::size);
			constexpr uint32_t ps = cod::player::size ? cod::player::size : 0x2EE0;
			// Lese 10 Slots komplett
			std::vector<std::vector<uint8_t>> slots;
			for (int s = 0; s < 155; s++) {
				std::vector<uint8_t> buf(ps, 0);
				ReadMem(&ctx, cb + (uint64_t)s * ps, buf.data(), ps);
				bool has_data = false;
				for (uint32_t i = 0; i < ps && i < 0x200; i += 8)
					if (*(uint64_t*)&buf[i] != 0) { has_data = true; break; }
				if (has_data) slots.push_back(std::move(buf));
			}
			Log("[SCAN] %zu Slots mit Daten", slots.size());

			if (slots.size() >= 5) {
				struct Cnt { int pos, team, valid, hp; };
				std::map<uint32_t, Cnt> counts;
				for (auto& buf : slots) {
					for (uint32_t off = 0; off + 12 < ps; off += 4) {
						auto& c = counts[off];
						float fx = *(float*)&buf[off], fy = *(float*)&buf[off+4], fz = *(float*)&buf[off+8];
						if (fx > -20000 && fx < 20000 && fy > -20000 && fy < 20000 &&
							fz > -2000 && fz < 2000 && (fx != 0 || fy != 0) &&
							fx == fx && fy == fy && fz == fz) c.pos++;
						int32_t iv = *(int32_t*)&buf[off];
						if (iv >= 1 && iv <= 200) c.team++;
						if (iv >= 0 && iv <= 127) c.hp++;
						if (buf[off] == 1 && buf[off+1] == 0 && buf[off+2] == 0 && buf[off+3] == 0) c.valid++;
					}
				}
				int n = (int)slots.size(), min_h = n / 3;
				// Best pos
				uint32_t best_pos = 0; int best_pos_n = 0;
				uint32_t best_team = 0; int best_team_n = 0;
				uint32_t best_valid = 0; int best_valid_n = 0;
				uint32_t best_hp = 0; int best_hp_n = 0;
				for (auto& [off, c] : counts) {
					if (c.pos > best_pos_n && c.pos >= min_h) { best_pos = off; best_pos_n = c.pos; }
					if (c.team > best_team_n && c.team >= min_h && c.team < n) { best_team = off; best_team_n = c.team; }
					if (c.valid > best_valid_n && c.valid >= min_h) { best_valid = off; best_valid_n = c.valid; }
					if (c.hp > best_hp_n && c.hp >= min_h && c.hp < n) { best_hp = off; best_hp_n = c.hp; }
				}
				Log("\n=== BESTE PLAYER-STRUCT OFFSETS ===");
				Log("player::pos    = 0x%04X  (%d/%d)", best_pos, best_pos_n, n);
				Log("player::team   = 0x%04X  (%d/%d)", best_team, best_team_n, n);
				Log("player::valid  = 0x%04X  (%d/%d)", best_valid, best_valid_n, n);
				Log("player::health = 0x%04X  (%d/%d)", best_hp, best_hp_n, n);

				// Top 10 pos Kandidaten
				Log("\n--- Top pos Kandidaten ---");
				std::vector<std::pair<int, uint32_t>> pos_sorted;
				for (auto& [off, c] : counts) if (c.pos >= min_h) pos_sorted.push_back({c.pos, off});
				std::sort(pos_sorted.begin(), pos_sorted.end(), [](auto& a, auto& b) { return a.first > b.first; });
				for (int i = 0; i < 10 && i < (int)pos_sorted.size(); i++) {
					uint32_t o = pos_sorted[i].second;
					// Zeige Beispielwerte vom ersten Slot
					float ex = *(float*)&slots[0][o], ey = *(float*)&slots[0][o+4], ez = *(float*)&slots[0][o+8];
					Log("  0x%04X  (%d/%d)  beispiel=(%.1f, %.1f, %.1f)", o, pos_sorted[i].first, n, ex, ey, ez);
				}
			}
		} else {
			Log("[SCAN] client_base ungueltig, Scanner uebersprungen");
		}
	}

	Log("Fertig. Bitte cod-probe.log schicken.");
	VMMDLL_Close(ctx.h);
	if (g_log) { fclose(g_log); g_log = nullptr; }
	return 0;
}
