// Zintix COD: Probe (Schritt 1).  Verbindet per DMA, findet das Spiel und gibt aus, ob die
// Offsets und die Entschluesselung aus dem Export zum laufenden Build passen.  Noch kein ESP.
#include <Windows.h>
#include <cstdio>
#include <cstdarg>
#include <cstdint>
#include <string>
#include "vmmdll.h"
#include "CodSDK.h"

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
		Sleep(1000);
	}
	Log("Fertig. Bitte cod-probe.log schicken.");
	VMMDLL_Close(ctx.h);
	return 0;
}
