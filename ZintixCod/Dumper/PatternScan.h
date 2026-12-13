// DMA-basierter Pattern-Scanner fuer MemProcFS/vmmdll.
// Liest PE-Sektionen ueber DMA und scannt nach Byte-Patterns mit Wildcards.
#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <vector>
#include <string>
#include <functional>

namespace dumper {

// ReadFn: gleiche Signatur wie im SDK
using ReadFn = bool(*)(void* ctx, uint64_t addr, void* dst, size_t size);

// PE-Header Parsing ueber DMA
struct SectionInfo {
    uint64_t start;  // VA
    uint32_t size;
    char name[9];
};

struct PeInfo {
    uint64_t base;
    uint32_t timestamp;
    uint32_t image_size;
    uint64_t text_start;    // VA der .text section (oder erste executable)
    uint32_t text_size;
    uint64_t rdata_start;
    uint32_t rdata_size;
    // Alle executable sections (fuer vollstaendigen scan)
    SectionInfo exec_sections[16];
    int exec_count;
};

inline bool parse_pe(ReadFn fn, void* ctx, uint64_t base, PeInfo& out) {
    out = {};
    out.base = base;
    out.exec_count = 0;
    // DOS header: e_lfanew at +0x3C
    uint32_t e_lfanew = 0;
    if (!fn(ctx, base + 0x3C, &e_lfanew, 4) || e_lfanew > 0x1000) return false;

    uint32_t sig = 0;
    if (!fn(ctx, base + e_lfanew, &sig, 4) || sig != 0x4550) return false; // "PE\0\0"

    // COFF header at e_lfanew+4
    uint64_t coff = base + e_lfanew + 4;
    uint16_t num_sections = 0;
    fn(ctx, coff + 2, &num_sections, 2);
    fn(ctx, coff + 4, &out.timestamp, 4);

    uint16_t opt_size = 0;
    fn(ctx, coff + 16, &opt_size, 2);

    // Optional header
    uint64_t opt = coff + 20;
    fn(ctx, opt + 56, &out.image_size, 4); // SizeOfImage (PE32+)

    // Section headers start after optional header
    uint64_t sec = opt + opt_size;
    for (int i = 0; i < num_sections && i < 64; i++) {
        char name[9] = {};
        fn(ctx, sec, name, 8);
        uint32_t vsize = 0, vaddr = 0, raw_size = 0, characteristics = 0;
        fn(ctx, sec + 8, &vsize, 4);
        fn(ctx, sec + 12, &vaddr, 4);
        fn(ctx, sec + 16, &raw_size, 4);
        fn(ctx, sec + 36, &characteristics, 4);

        if (memcmp(name, ".text", 5) == 0) {
            out.text_start = base + vaddr;
            out.text_size = vsize;
        } else if (memcmp(name, ".rdata", 6) == 0) {
            out.rdata_start = base + vaddr;
            out.rdata_size = vsize;
        }
        // Alle executable sections sammeln (IMAGE_SCN_MEM_EXECUTE = 0x20000000)
        if ((characteristics & 0x20000000) && vsize > 0 && out.exec_count < 16) {
            auto& es = out.exec_sections[out.exec_count++];
            es.start = base + vaddr;
            es.size = vsize;
            memcpy(es.name, name, 8);
            es.name[8] = '\0';
        }
        sec += 40; // IMAGE_SECTION_HEADER size
    }
    // Fallback: wenn .text nicht gefunden, nimm die groesste executable section
    if (out.text_size == 0 && out.exec_count > 0) {
        int largest = 0;
        for (int i = 1; i < out.exec_count; i++)
            if (out.exec_sections[i].size > out.exec_sections[largest].size) largest = i;
        out.text_start = out.exec_sections[largest].start;
        out.text_size = out.exec_sections[largest].size;
    }
    return out.text_size > 0 || out.exec_count > 0;
}

// Pattern: "48 8B 05 ? ? ? ? 48 85 C0" — ? = wildcard
struct Pattern {
    std::vector<uint8_t> bytes;
    std::vector<bool> mask; // true = match, false = wildcard

    static Pattern from_ida(const char* str) {
        Pattern p;
        for (const char* s = str; *s;) {
            while (*s == ' ') s++;
            if (!*s) break;
            if (*s == '?') {
                p.bytes.push_back(0);
                p.mask.push_back(false);
                s++;
                if (*s == '?') s++;
            } else {
                uint8_t b = 0;
                for (int i = 0; i < 2 && *s; i++, s++) {
                    b <<= 4;
                    if (*s >= '0' && *s <= '9') b |= (*s - '0');
                    else if (*s >= 'A' && *s <= 'F') b |= (*s - 'A' + 10);
                    else if (*s >= 'a' && *s <= 'f') b |= (*s - 'a' + 10);
                }
                p.bytes.push_back(b);
                p.mask.push_back(true);
            }
        }
        return p;
    }
};

// Scannt einen Speicherbereich ueber DMA.
// Liest in 64KB-Bloecken mit Overlap fuer pattern-grenz-faelle.
inline uint64_t scan(ReadFn fn, void* ctx, uint64_t start, uint32_t size, const Pattern& pat) {
    if (pat.bytes.empty() || size == 0) return 0;
    const size_t plen = pat.bytes.size();
    constexpr size_t CHUNK = 0x10000; // 64KB
    std::vector<uint8_t> buf(CHUNK + plen);

    for (uint64_t off = 0; off < size; off += CHUNK) {
        size_t to_read = CHUNK + plen;
        if (off + to_read > size) to_read = size - off;
        if (to_read < plen) break;

        if (!fn(ctx, start + off, buf.data(), to_read)) continue;

        for (size_t i = 0; i <= to_read - plen; i++) {
            bool found = true;
            for (size_t j = 0; j < plen; j++) {
                if (pat.mask[j] && buf[i + j] != pat.bytes[j]) {
                    found = false;
                    break;
                }
            }
            if (found) return start + off + i;
        }
    }
    return 0;
}

// Alle Treffer
inline std::vector<uint64_t> scan_all(ReadFn fn, void* ctx, uint64_t start, uint32_t size, const Pattern& pat) {
    std::vector<uint64_t> results;
    if (pat.bytes.empty() || size == 0) return results;
    const size_t plen = pat.bytes.size();
    constexpr size_t CHUNK = 0x10000;
    std::vector<uint8_t> buf(CHUNK + plen);

    for (uint64_t off = 0; off < size; off += CHUNK) {
        size_t to_read = CHUNK + plen;
        if (off + to_read > size) to_read = size - off;
        if (to_read < plen) break;

        if (!fn(ctx, start + off, buf.data(), to_read)) continue;

        for (size_t i = 0; i <= to_read - plen; i++) {
            bool found = true;
            for (size_t j = 0; j < plen; j++) {
                if (pat.mask[j] && buf[i + j] != pat.bytes[j]) {
                    found = false;
                    break;
                }
            }
            if (found) results.push_back(start + off + i);
        }
    }
    return results;
}

// RIP-relative Adresse aufloesen: addr = instruction_addr + instruction_len + *(int32_t*)(instruction_addr + disp_offset)
inline uint64_t resolve_rip(ReadFn fn, void* ctx, uint64_t instr_addr, int disp_offset, int instr_len) {
    int32_t disp = 0;
    fn(ctx, instr_addr + disp_offset, &disp, 4);
    return instr_addr + instr_len + disp;
}

// Liest ein uint64 von einer Adresse
inline uint64_t read_u64(ReadFn fn, void* ctx, uint64_t addr) {
    uint64_t v = 0;
    fn(ctx, addr, &v, 8);
    return v;
}
inline uint32_t read_u32(ReadFn fn, void* ctx, uint64_t addr) {
    uint32_t v = 0;
    fn(ctx, addr, &v, 4);
    return v;
}

} // namespace dumper
