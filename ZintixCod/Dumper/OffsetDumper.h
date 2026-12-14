// Warzone Offset Dumper — findet globals, decrypt-RVAs und struct-offsets ueber DMA.
// Nutzt stabile Code-Patterns die mehrere Game-Updates ueberleben.
//
// Strategie:
//   1) .text section scannen nach Referenz-Patterns (LEA, MOV mit RIP-relative)
//   2) RIP-relative Adressen aufloesen → globals
//   3) Decrypt-Funktionen finden und Switch-Table extrahieren
//   4) Alles als C++ header oder JSON ausgeben
#pragma once
#include "PatternScan.h"
#include <cstdio>
#include <cstdint>
#include <string>
#include <vector>
#include <map>

namespace dumper {

struct FoundOffset {
    std::string name;
    uint64_t value;      // RVA from base
    uint64_t abs_addr;   // absolute VA (for reference)
    bool found;
};

struct DumpResult {
    PeInfo pe;
    std::vector<FoundOffset> globals;
    std::vector<FoundOffset> decrypt_rvas;
    // Raw bytes of decrypt functions for manual analysis
    struct DecryptFunc {
        std::string name;
        uint64_t addr;
        std::vector<uint8_t> bytes; // first 4KB of function
    };
    std::vector<DecryptFunc> decrypt_funcs;
};

// ---- Bekannte stabile Patterns ----
// Diese Patterns nutzen Instruktions-Strukturen die sich selten aendern.
// Wenn sie brechen: neue Patterns aus IDA/Ghidra extrahieren.

// shortcut: patterns sind build-spezifisch, muessen bei major engine changes aktualisiert werden
struct SigDef {
    const char* name;
    const char* pattern;
    int rip_disp_offset; // offset zum displacement innerhalb der instruction
    int rip_instr_len;   // gesamte instruction laenge
    int extra;           // zusaetzlicher offset nach resolve
};

// --- Standard CoD/IW Engine Patterns ---
// Diese zielen auf bekannte Code-Muster in der IW-Engine.
// "48 8D 05" = LEA rax,[rip+...]  — haeufig fuer globale Referenzen
// "48 8B 05" = MOV rax,[rip+...]  — fuer Pointer-Loads
// "4C 8D 05" = LEA r8,[rip+...]
//
// Die Patterns unten sind generisch gehalten. Wenn ein Pattern nicht trifft,
// kann der User es in signatures.json ueberschreiben.

inline const std::vector<SigDef>& get_global_sigs() {
    // shortcut: diese patterns kommen aus gaengigen UC/GH posts fuer IW9,
    // muessen bei grossen engine-updates angepasst werden
    static const std::vector<SigDef> sigs = {
        // client_info_enc: Zugriff auf den verschluesselten client_info pointer
        // Pattern: mov rax,[rip+XXXXXXXX]; test rax,rax; je ...
        {"client_info_enc", "48 8B 05 ? ? ? ? 48 85 C0 0F 84 ? ? ? ? 48 8D 0D", 3, 7, 0},

        // name_array: lea rax,[rip+XXXXXXXX] in der name_array init funktion
        {"name_array", "48 8D 05 ? ? ? ? 48 03 C1 8B 04 10", 3, 7, 0},

        // ref_def: der RefDef pointer wird ueber eine encrypted 3-key Struktur geladen
        // Pattern: lea rcx,[rip+XXXXXXXX]; mov eax,[rcx]; xor eax,...
        {"ref_def", "48 8D 0D ? ? ? ? 8B 01 35", 3, 7, 0},

        // camera_base: lea rax,[rip+XXXXXXXX] nahe GetPlayerViewOrigin
        {"camera_base", "48 8D 05 ? ? ? ? 48 03 C2 F3 0F 10", 3, 7, 0},

        // game_mode: lea/mov zum gamemode string pointer
        {"game_mode", "48 8D 0D ? ? ? ? E8 ? ? ? ? 48 85 C0 74 ? 80 38 00", 3, 7, 0},

        // weapon_definitions: lea nahe BG_GetWeaponDef
        {"weapon_definitions", "4C 8D 05 ? ? ? ? 46 8B 04 C0", 3, 7, 0},

        // loot_ptr: fuer World-ESP
        {"loot_ptr", "48 8B 05 ? ? ? ? 48 85 C0 74 ? 44 0F B7", 3, 7, 0},

        // distribute: mov [rip+XXXXXXXX] in der distribute-funktion
        {"distribute", "48 89 05 ? ? ? ? 48 8D 05 ? ? ? ? 48 89 05 ? ? ? ? C6 05", 3, 7, 0},

        // visible_client_bits: Referenz in der vis-check Funktion
        // wird relativ zu client_info aufgeloest, nicht global
    };
    return sigs;
}

inline const std::vector<SigDef>& get_decrypt_sigs() {
    // Patterns die den Anfang der Decrypt-Stubs finden
    static const std::vector<SigDef> sigs = {
        // decrypt_client_info stub: typischerweise hat einen bestimmten Funktions-Prolog
        // gefolgt von MOV rbx,[rip+XXX] (laden des encrypted pointers)
        {"stub_client_info", "48 89 5C 24 ? 48 89 6C 24 ? 48 89 74 24 ? 57 48 83 EC ? 65 48 8B 04 25 ? 00 00 00 48 8B E9", 0, 0, 0},

        // decrypt_client_base stub: aehnlicher Prolog, aber nach dem switch
        {"stub_client_base", "48 89 5C 24 ? 48 89 6C 24 ? 48 89 74 24 ? 57 41 56 41 57 48 83 EC ? 65 48 8B 04 25 ? 00 00 00 4C 8B F1", 0, 0, 0},

        // decrypt_bone_base stub:
        {"stub_bone_base", "48 89 5C 24 ? 48 89 6C 24 ? 56 57 41 56 48 83 EC ? 65 48 8B 04 25 ? 00 00 00", 0, 0, 0},
    };
    return sigs;
}

// ---- Haupt-Dump-Funktion ----

inline DumpResult dump_offsets(ReadFn fn, void* ctx, uint64_t base) {
    DumpResult result = {};

    // 1) PE parsen
    if (!parse_pe(fn, ctx, base, result.pe)) {
        fprintf(stderr, "[!] PE-Header konnte nicht gelesen werden\n");
        return result;
    }
    printf("[+] PE timestamp: 0x%08X  SizeOfImage: 0x%X\n", result.pe.timestamp, result.pe.image_size);
    // Alle executable sections ausgeben
    for (int s = 0; s < result.pe.exec_count; s++)
        printf("[+] %s: 0x%llX (0x%X bytes)\n", result.pe.exec_sections[s].name,
            (unsigned long long)result.pe.exec_sections[s].start, result.pe.exec_sections[s].size);
    if (result.pe.rdata_start)
        printf("[+] .rdata: 0x%llX (0x%X bytes)\n", (unsigned long long)result.pe.rdata_start, result.pe.rdata_size);

    // Helper: scannt alle executable sections nach einem pattern
    auto scan_all_exec = [&](const Pattern& pat) -> uint64_t {
        for (int s = 0; s < result.pe.exec_count; s++) {
            uint64_t hit = scan(fn, ctx, result.pe.exec_sections[s].start, result.pe.exec_sections[s].size, pat);
            if (hit) return hit;
        }
        return 0;
    };

    // 2) Globale Offsets scannen (alle executable sections)
    printf("\n--- Globale Offsets ---\n");
    for (auto& sig : get_global_sigs()) {
        Pattern pat = Pattern::from_ida(sig.pattern);
        uint64_t hit = scan_all_exec(pat);

        FoundOffset fo = {sig.name, 0, 0, false};
        if (hit) {
            if (sig.rip_disp_offset > 0) {
                uint64_t resolved = resolve_rip(fn, ctx, hit, sig.rip_disp_offset, sig.rip_instr_len);
                fo.abs_addr = resolved + sig.extra;
                fo.value = fo.abs_addr - base;
            } else {
                fo.abs_addr = hit;
                fo.value = hit - base;
            }
            fo.found = true;
            printf("[+] %-25s = 0x%llX  (RVA 0x%llX)\n", sig.name, (unsigned long long)fo.abs_addr, (unsigned long long)fo.value);
        } else {
            printf("[-] %-25s = NICHT GEFUNDEN\n", sig.name);
        }
        result.globals.push_back(fo);
    }

    // 3) Decrypt-Stubs scannen (alle executable sections)
    printf("\n--- Decrypt Stubs ---\n");
    for (auto& sig : get_decrypt_sigs()) {
        Pattern pat = Pattern::from_ida(sig.pattern);
        uint64_t hit = scan_all_exec(pat);

        FoundOffset fo = {sig.name, 0, 0, false};
        if (hit) {
            fo.abs_addr = hit;
            fo.value = hit - base;
            fo.found = true;
            printf("[+] %-25s = 0x%llX  (RVA 0x%llX)\n", sig.name, (unsigned long long)fo.abs_addr, (unsigned long long)fo.value);

            DumpResult::DecryptFunc df;
            df.name = sig.name;
            df.addr = hit;
            df.bytes.resize(4096);
            fn(ctx, hit, df.bytes.data(), df.bytes.size());
            result.decrypt_funcs.push_back(df);
        } else {
            printf("[-] %-25s = NICHT GEFUNDEN\n", sig.name);
        }
        result.decrypt_rvas.push_back(fo);
    }

    // Auch in .rdata scannen falls noch was fehlt
    for (auto& fo : result.globals) {
        if (!fo.found && result.pe.rdata_size > 0) {
            for (auto& sig : get_global_sigs()) {
                if (fo.name != sig.name) continue;
                Pattern pat = Pattern::from_ida(sig.pattern);
                uint64_t hit = scan(fn, ctx, result.pe.rdata_start, result.pe.rdata_size, pat);
                if (hit && sig.rip_disp_offset > 0) {
                    uint64_t resolved = resolve_rip(fn, ctx, hit, sig.rip_disp_offset, sig.rip_instr_len);
                    fo.abs_addr = resolved + sig.extra;
                    fo.value = fo.abs_addr - base;
                    fo.found = true;
                    printf("[+] %-25s = 0x%llX  (RVA 0x%llX) [.rdata]\n", sig.name, (unsigned long long)fo.abs_addr, (unsigned long long)fo.value);
                }
            }
        }
    }

    return result;
}

// ---- Output: C++ Header ----

inline std::string format_header(const DumpResult& res) {
    char buf[256];
    std::string out;
    out += "// Auto-generated by Zintix Dumper\n";
    out += "// PE timestamp: ";
    snprintf(buf, sizeof(buf), "0x%08X", res.pe.timestamp);
    out += buf;
    out += "\n#pragma once\n#include <cstdint>\n\nnamespace cod_dumped {\n\n";

    out += "struct globals {\n";
    snprintf(buf, sizeof(buf), "    inline static constexpr uintptr_t timestamp = 0x%08X;\n", res.pe.timestamp);
    out += buf;
    for (auto& g : res.globals) {
        if (g.found) {
            snprintf(buf, sizeof(buf), "    inline static constexpr uintptr_t %-25s = 0x%llX;\n", g.name.c_str(), (unsigned long long)g.value);
        } else {
            snprintf(buf, sizeof(buf), "    // NICHT GEFUNDEN: %s\n", g.name.c_str());
        }
        out += buf;
    }
    out += "};\n\n";

    out += "struct decrypt_rva {\n";
    for (auto& d : res.decrypt_rvas) {
        if (d.found) {
            snprintf(buf, sizeof(buf), "    inline static constexpr uintptr_t %-25s = 0x%llX;\n", d.name.c_str(), (unsigned long long)d.value);
        } else {
            snprintf(buf, sizeof(buf), "    // NICHT GEFUNDEN: %s\n", d.name.c_str());
        }
        out += buf;
    }
    out += "};\n\n";

    out += "} // namespace cod_dumped\n";
    return out;
}

// ---- Output: Hex-Dump der Decrypt-Funktionen ----
// Fuer manuelles Reverse-Engineering in IDA/Ghidra oder zum Posten.

inline std::string format_decrypt_hexdump(const DumpResult& res) {
    std::string out;
    char buf[128];

    for (auto& df : res.decrypt_funcs) {
        snprintf(buf, sizeof(buf), "\n=== %s @ RVA 0x%llX ===\n", df.name.c_str(), (unsigned long long)(df.addr - res.pe.base));
        out += buf;

        // Dump bis zum ersten 0xCC (int3) oder maximal 2KB
        size_t end = df.bytes.size();
        // Finde Ende: Suche nach 0xCC 0xCC (function padding)
        for (size_t i = 16; i < df.bytes.size() - 1; i++) {
            if (df.bytes[i] == 0xCC && df.bytes[i+1] == 0xCC) {
                end = i;
                break;
            }
        }
        if (end > 2048) end = 2048;

        for (size_t i = 0; i < end; i += 16) {
            snprintf(buf, sizeof(buf), "%04X: ", (unsigned)(i));
            out += buf;
            for (size_t j = i; j < i + 16 && j < end; j++) {
                snprintf(buf, sizeof(buf), "%02X ", df.bytes[j]);
                out += buf;
            }
            out += "\n";
        }
        snprintf(buf, sizeof(buf), "(%zu bytes)\n", end);
        out += buf;
    }
    return out;
}

// ---- Mini x86-64 Disassembler fuer Decrypt-Routinen ----
// Erkennt nur die relevanten Instruktionen in CoD decrypt-funktionen
// und gibt pseudo-C++ aus. Nicht vollstaendig — reicht fuer die typischen
// XOR/SHR/SHL/IMUL/ADD/SUB/NOT/BSWAP/ROL Chains.

struct DisasmOp {
    enum Type {
        MOV_REG_REG, MOV_REG_MEM, MOV_REG_IMM, LEA_REG_RIP,
        XOR_REG_REG, SHR_REG_IMM, SHL_REG_IMM,
        ADD_REG_REG, SUB_REG_REG, IMUL_REG_REG, IMUL_REG_MEM,
        NOT_REG, BSWAP_REG, ROL_REG_IMM, ROR_REG_IMM,
        MOV_REG_MEM_RIP, // mov reg,[rip+disp]
        SWITCH_CASE, RET,
        UNKNOWN
    };
    Type type;
    int dst_reg;    // 0=rax..15=r15
    int src_reg;
    uint64_t imm;
    uint8_t raw[16];
    int raw_len;
};

// shortcut: minimal disassembler, nur fuer decrypt pattern-matching.
// bei unbekannten instructions wird UNKNOWN ausgegeben und der user muss manuell schauen.

inline const char* reg_name(int r) {
    static const char* names[] = {
        "rax","rcx","rdx","rbx","rsp","rbp","rsi","rdi",
        "r8","r9","r10","r11","r12","r13","r14","r15"
    };
    return (r >= 0 && r < 16) ? names[r] : "???";
}

} // namespace dumper
