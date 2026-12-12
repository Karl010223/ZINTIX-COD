// Zintix Offset Dumper — Standalone Tool
// Verbindet sich via DMA, scannt cod.exe und gibt Offsets aus.
//
// Usage: ZintixDumper.exe [--json] [--hexdump]
//   --json     : Gibt Ergebnisse als JSON aus (fuer tools)
//   --hexdump  : Gibt Hex-Dumps der Decrypt-Funktionen aus
//   (default)  : Gibt C++ Header auf stdout + in Datei aus
//
// Build: Gleiche vmmdll.lib + leechcore.lib wie das Hauptprojekt.

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

// vmmdll header — gleicher Include-Pfad wie Hauptprojekt
#include <vmmdll.h>

#include "PatternScan.h"
#include "OffsetDumper.h"

// ---- DMA Verbindung ----

static VMM_HANDLE g_vmm = nullptr;
static DWORD g_pid = 0;

static bool dma_read(void* ctx, uint64_t addr, void* dst, size_t size) {
    (void)ctx;
    if (!g_vmm || !addr) return false;
    return VMMDLL_MemReadEx(g_vmm, g_pid, addr, (PBYTE)dst, (DWORD)size, nullptr, VMMDLL_FLAG_NOCACHE | VMMDLL_FLAG_ZEROPAD_ON_FAIL);
}

static bool connect_dma() {
    LPCSTR args[] = {(LPCSTR)"", (LPCSTR)"-device", (LPCSTR)"fpga"};
    g_vmm = VMMDLL_Initialize(3, args);
    if (!g_vmm) {
        // Fallback: versuche ohne explizites device
        LPCSTR args2[] = {(LPCSTR)""};
        g_vmm = VMMDLL_Initialize(1, args2);
    }
    return g_vmm != nullptr;
}

static uint64_t find_process(const char* name) {
    DWORD pid = 0;
    if (!g_vmm) return 0;

    // Versuche den Prozess zu finden
    PVMMDLL_PROCESS_INFORMATION pinfo = nullptr;
    DWORD cnt = 0;
    if (VMMDLL_ProcessGetInformationAll(g_vmm, &pinfo, &cnt)) {
        for (DWORD i = 0; i < cnt; i++) {
            if (_stricmp(pinfo[i].szNameLong, name) == 0 || _stricmp(pinfo[i].szName, name) == 0) {
                pid = pinfo[i].dwPID;
                break;
            }
        }
        VMMDLL_MemFree(pinfo);
    }

    if (!pid) {
        // Fallback: PidGetFromName
        VMMDLL_PidGetFromName(g_vmm, (LPSTR)name, &pid);
    }
    return pid;
}

static uint64_t get_base(DWORD pid, const char* module_name) {
    uint64_t base = 0;
    VMMDLL_ProcessGetModuleBaseU(g_vmm, pid, (LPSTR)module_name, &base);
    return base;
}

// ---- Output Helpers ----

static void write_file(const char* filename, const std::string& content) {
    FILE* f = fopen(filename, "w");
    if (f) {
        fwrite(content.c_str(), 1, content.size(), f);
        fclose(f);
        printf("[+] Geschrieben: %s (%zu bytes)\n", filename, content.size());
    } else {
        fprintf(stderr, "[-] Kann %s nicht schreiben\n", filename);
    }
}

static std::string format_json(const dumper::DumpResult& res) {
    std::string out = "{\n";
    char buf[256];

    snprintf(buf, sizeof(buf), "  \"pe_timestamp\": \"0x%08X\",\n", res.pe.timestamp);
    out += buf;
    snprintf(buf, sizeof(buf), "  \"image_size\": \"0x%X\",\n", res.pe.image_size);
    out += buf;

    out += "  \"globals\": {\n";
    bool first = true;
    for (auto& g : res.globals) {
        if (!first) out += ",\n";
        first = false;
        if (g.found) {
            snprintf(buf, sizeof(buf), "    \"%s\": \"0x%llX\"", g.name.c_str(), (unsigned long long)g.value);
        } else {
            snprintf(buf, sizeof(buf), "    \"%s\": null", g.name.c_str());
        }
        out += buf;
    }
    out += "\n  },\n";

    out += "  \"decrypt_rva\": {\n";
    first = true;
    for (auto& d : res.decrypt_rvas) {
        if (!first) out += ",\n";
        first = false;
        if (d.found) {
            snprintf(buf, sizeof(buf), "    \"%s\": \"0x%llX\"", d.name.c_str(), (unsigned long long)d.value);
        } else {
            snprintf(buf, sizeof(buf), "    \"%s\": null", d.name.c_str());
        }
        out += buf;
    }
    out += "\n  }\n}\n";

    return out;
}

// ---- Main ----

int main(int argc, char* argv[]) {
    printf("=== Zintix Offset Dumper ===\n\n");

    bool json_mode = false;
    bool hexdump_mode = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--json") == 0) json_mode = true;
        if (strcmp(argv[i], "--hexdump") == 0) hexdump_mode = true;
    }

    // 1) DMA verbinden
    printf("[~] DMA verbinden...\n");
    if (!connect_dma()) {
        fprintf(stderr, "[-] DMA-Verbindung fehlgeschlagen. FPGA-Geraet angeschlossen?\n");
        return 1;
    }
    printf("[+] DMA verbunden\n");

    // 2) Prozess finden
    const char* proc_names[] = {"cod.exe", "ModernWarfare.exe", "cod_s.exe"};
    for (auto name : proc_names) {
        g_pid = (DWORD)find_process(name);
        if (g_pid) {
            printf("[+] Prozess: %s (PID %u)\n", name, g_pid);
            break;
        }
    }
    if (!g_pid) {
        fprintf(stderr, "[-] cod.exe nicht gefunden. Spiel laeuft?\n");
        VMMDLL_Close(g_vmm);
        return 1;
    }

    // 3) Module-Base holen
    uint64_t base = 0;
    for (auto name : proc_names) {
        base = get_base(g_pid, name);
        if (base) break;
    }
    if (!base) {
        fprintf(stderr, "[-] Module-Base nicht gefunden\n");
        VMMDLL_Close(g_vmm);
        return 1;
    }
    printf("[+] Base: 0x%llX\n\n", (unsigned long long)base);

    // 4) Dumpen
    dumper::DumpResult result = dumper::dump_offsets(dma_read, nullptr, base);

    // 5) Ergebnis zaehlen
    int found = 0, total = 0;
    for (auto& g : result.globals) { total++; if (g.found) found++; }
    for (auto& d : result.decrypt_rvas) { total++; if (d.found) found++; }
    printf("\n[=] %d/%d Offsets gefunden\n\n", found, total);

    // 6) Ausgabe
    if (json_mode) {
        std::string json = format_json(result);
        printf("%s", json.c_str());

        char fname[64];
        snprintf(fname, sizeof(fname), "offsets_0x%08X.json", result.pe.timestamp);
        write_file(fname, json);
    } else {
        std::string header = dumper::format_header(result);
        printf("%s", header.c_str());

        char fname[64];
        snprintf(fname, sizeof(fname), "offsets_0x%08X.h", result.pe.timestamp);
        write_file(fname, header);
    }

    if (hexdump_mode) {
        std::string hexdump = dumper::format_decrypt_hexdump(result);
        printf("%s", hexdump.c_str());

        char fname[64];
        snprintf(fname, sizeof(fname), "decrypt_0x%08X.txt", result.pe.timestamp);
        write_file(fname, hexdump);
    }

    // 7) PEB fuer Referenz ausgeben
    {
        uint64_t peb = 0;
        // PEB aus dem Prozess lesen
        VMMDLL_PROCESS_INFORMATION info = {};
        info.magic = VMMDLL_PROCESS_INFORMATION_MAGIC;
        info.wVersion = VMMDLL_PROCESS_INFORMATION_VERSION;
        SIZE_T cb = sizeof(info);
        if (VMMDLL_ProcessGetInformation(g_vmm, g_pid, &info, &cb)) {
            peb = info.win.vaPEB;
            printf("[i] PEB: 0x%llX\n", (unsigned long long)peb);
        }
    }

    printf("\n[+] Fertig. Dateien im aktuellen Verzeichnis.\n");
    printf("[i] Die Decrypt-Routinen muessen manuell aus dem Hexdump\n");
    printf("    oder mit IDA/Ghidra extrahiert werden (--hexdump Flag).\n");
    printf("[i] Tipp: Hexdump + bekannte Patterns vergleichen,\n");
    printf("    die Switch-Cases folgen dem gleichen Schema.\n");

    VMMDLL_Close(g_vmm);
    return 0;
}
