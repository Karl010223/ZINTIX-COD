// Zintix COD: Probe (Schritt 1).  Verbindet per DMA, findet das Spiel und gibt aus, ob die
// Offsets und die Entschluesselung aus dem Export zum laufenden Build passen.  Noch kein ESP.
#include <Windows.h>
#include <cstdio>
#include <cstdarg>
#include <cstdint>
#include <string>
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
	// Debug: zeige was der Emulator liest
	{
		uint64_t dbg_enc = cod::rd<uint64_t>(ReadMem, &ctx, base + cod::decrypt_rva::client_info_enc);
		Log("[DBG] client_info_enc: base+0x%llX = 0x%llX (enc_val=0x%llX)",
			(unsigned long long)cod::decrypt_rva::client_info_enc,
			(unsigned long long)(base + cod::decrypt_rva::client_info_enc),
			(unsigned long long)dbg_enc);
		Log("[DBG] stub_ci=0x%llX stub_cb=0x%llX peb=0x%llX",
			(unsigned long long)cod::decrypt_rva::stub_client_info,
			(unsigned long long)cod::decrypt_rva::stub_client_base,
			(unsigned long long)peb);
		// Teste ob der Stub-Code lesbar ist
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
	Log("Fertig. Bitte cod-probe.log schicken.");
	VMMDLL_Close(ctx.h);
	if (g_log) { fclose(g_log); g_log = nullptr; }
	return 0;
}
