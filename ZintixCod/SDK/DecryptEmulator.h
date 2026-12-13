// DecryptEmulator: Mini x86-64 Emulator fuer CoD Decrypt-Stubs.
//
// Statt die Decrypt-Routinen zu reversen, lesen wir die Bytes via DMA
// und fuehren sie in einem minimalen CPU-Emulator aus.
// Der Emulator unterstuetzt nur die Instruktionen die in CoD decrypt-code vorkommen.
//
// Usage:
//   DecryptEmulator emu(dma_read, ctx, base, peb);
//   uint64_t client_info = emu.run_decrypt(stub_client_info_rva);
//
#pragma once
// ReadFn kommt aus CodSDK.h (cod::ReadFn)
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <vector>
#include <unordered_map>
#include <intrin.h>

namespace emu {

// ReadFn — gleiche Signatur wie cod::ReadFn
using ReadFn = bool(*)(void* ctx, uint64_t addr, void* dst, size_t size);

// Register indices (x86-64 encoding order)
enum Reg { RAX=0, RCX, RDX, RBX, RSP, RBP, RSI, RDI, R8, R9, R10, R11, R12, R13, R14, R15, REG_COUNT };

static const char* reg_name(int r) {
    static const char* n[] = {"rax","rcx","rdx","rbx","rsp","rbp","rsi","rdi",
                               "r8","r9","r10","r11","r12","r13","r14","r15"};
    return (r >= 0 && r < 16) ? n[r] : "???";
}

// Flags (nur ZF und CF, mehr brauchen die decrypts nicht)
struct Flags {
    bool zf = false;
    bool cf = false;
    bool sf = false;
};

// Einfacher Code-Cache: liest Bloecke von 4KB via DMA und cached sie
class CodeCache {
    ReadFn fn_;
    void* ctx_;
    std::unordered_map<uint64_t, std::vector<uint8_t>> pages_;
    static constexpr size_t PAGE = 4096;
public:
    CodeCache(ReadFn fn, void* ctx) : fn_(fn), ctx_(ctx) {}

    bool read(uint64_t addr, void* dst, size_t len) {
        uint64_t page = addr & ~(PAGE - 1);
        auto it = pages_.find(page);
        if (it == pages_.end()) {
            auto& buf = pages_[page];
            buf.resize(PAGE, 0);
            fn_(ctx_, page, buf.data(), PAGE);
            it = pages_.find(page);
        }
        size_t off = addr - page;
        if (off + len <= PAGE) {
            memcpy(dst, it->second.data() + off, len);
            return true;
        }
        for (size_t i = 0; i < len; i++) {
            uint8_t b;
            if (!read(addr + i, &b, 1)) return false;
            ((uint8_t*)dst)[i] = b;
        }
        return true;
    }

    void clear() { pages_.clear(); }
};

class DecryptEmulator {
    ReadFn fn_;
    void* ctx_;
    uint64_t base_;
    uint64_t peb_;
    CodeCache cache_;
    bool verbose_;

    uint64_t regs_[REG_COUNT]{};
    Flags flags_;
    uint64_t rip_ = 0;

    uint8_t stack_[4096]{};
    static constexpr uint64_t STACK_BASE = 0x7FFE0000ull;

    int insn_count_ = 0;
    static constexpr int MAX_INSNS = 50000;

    bool mem_read(uint64_t addr, void* dst, size_t len) {
        if (addr >= STACK_BASE && addr + len <= STACK_BASE + sizeof(stack_)) {
            memcpy(dst, stack_ + (addr - STACK_BASE), len);
            return true;
        }
        return fn_(ctx_, addr, dst, len);
    }
    bool mem_write(uint64_t addr, const void* src, size_t len) {
        if (addr >= STACK_BASE && addr + len <= STACK_BASE + sizeof(stack_)) {
            memcpy(stack_ + (addr - STACK_BASE), src, len);
            return true;
        }
        return false;
    }

    uint64_t read64(uint64_t addr) { uint64_t v = 0; mem_read(addr, &v, 8); return v; }
    uint32_t read32(uint64_t addr) { uint32_t v = 0; mem_read(addr, &v, 4); return v; }
    uint16_t read16(uint64_t addr) { uint16_t v = 0; mem_read(addr, &v, 2); return v; }

    void set_flags_sub(uint64_t a, uint64_t b) {
        uint64_t r = a - b;
        flags_.zf = (r == 0);
        flags_.cf = (a < b);
        flags_.sf = (int64_t)r < 0;
    }

    bool step() {
        if (insn_count_++ > MAX_INSNS) {
            if (verbose_) printf("[EMU] Max instructions reached at RIP=0x%llX\n", (unsigned long long)rip_);
            return false;
        }
        uint8_t buf[15]{};
        cache_.read(rip_, buf, 15);
        int pos = 0;

        bool gs_prefix = false;
        if (buf[0] == 0x65) { gs_prefix = true; pos = 1; }

        uint8_t rex = 0;
        if ((buf[pos] & 0xF0) == 0x40) { rex = buf[pos]; pos++; }
        bool rex_w = (rex & 0x08) != 0;
        bool rex_r = (rex & 0x04) != 0;
        bool rex_x = (rex & 0x02) != 0;
        bool rex_b = (rex & 0x01) != 0;
        (void)rex_x;

        uint8_t op = buf[pos];

        // gs:[offset] — PEB/TEB access
        if (gs_prefix && (op == 0x8B || op == 0x8D)) {
            uint8_t modrm = buf[pos + 1];
            uint8_t mod = modrm >> 6;
            int reg = ((modrm >> 3) & 7) | (rex_r ? 8 : 0);
            if (mod == 0 && (modrm & 7) == 4) {
                int32_t disp = *(int32_t*)&buf[pos + 3];
                if (op == 0x8B) {
                    if (disp == 0x60) regs_[reg] = peb_;
                    else if (disp == 0x30) regs_[reg] = peb_;
                    else regs_[reg] = 0;
                    if (verbose_) printf("[EMU] %s = gs:[0x%X] = 0x%llX\n", reg_name(reg), disp, (unsigned long long)regs_[reg]);
                }
                rip_ += pos + 7;
                return true;
            }
            if (mod == 0 && (modrm & 7) == 5) {
                int32_t disp = *(int32_t*)&buf[pos + 2];
                if (op == 0x8B) {
                    if (disp == 0x60) regs_[reg] = peb_;
                    else if (disp == 0x30) regs_[reg] = peb_;
                    else regs_[reg] = 0;
                }
                rip_ += pos + 6;
                return true;
            }
        }

        if (op == 0xC3) { rip_ = read64(regs_[RSP]); regs_[RSP] += 8; return false; }
        if (op == 0x90) { rip_ += pos + 1; return true; }
        if (op == 0xCC) { return false; }

        if (op >= 0x50 && op <= 0x57) { int r = (op - 0x50) | (rex_b ? 8 : 0); regs_[RSP] -= 8; mem_write(regs_[RSP], &regs_[r], 8); rip_ += pos + 1; return true; }
        if (op >= 0x58 && op <= 0x5F) { int r = (op - 0x58) | (rex_b ? 8 : 0); regs_[r] = read64(regs_[RSP]); regs_[RSP] += 8; rip_ += pos + 1; return true; }

        if (rex_w && op >= 0xB8 && op <= 0xBF) { int r = (op - 0xB8) | (rex_b ? 8 : 0); regs_[r] = *(uint64_t*)&buf[pos + 1]; rip_ += pos + 9; return true; }
        if (!rex_w && !rex && op >= 0xB8 && op <= 0xBF) { int r = (op - 0xB8); regs_[r] = *(uint32_t*)&buf[pos + 1]; rip_ += pos + 5; return true; }

        if (op == 0x0F && buf[pos + 1] >= 0xC8 && buf[pos + 1] <= 0xCF) { int r = (buf[pos + 1] - 0xC8) | (rex_b ? 8 : 0); regs_[r] = _byteswap_uint64(regs_[r]); rip_ += pos + 2; return true; }

        if (op == 0x0F && buf[pos + 1] == 0xAF) {
            uint8_t modrm = buf[pos + 2]; uint8_t mod = modrm >> 6;
            int reg = ((modrm >> 3) & 7) | (rex_r ? 8 : 0);
            int rm = (modrm & 7) | (rex_b ? 8 : 0);
            if (mod == 3) { regs_[reg] *= regs_[rm]; rip_ += pos + 3; }
            else { uint64_t addr = resolve_modrm(buf + pos + 2, pos + 2, mod, rm, rex_b); regs_[reg] *= read64(addr); rip_ += pos + 3 + (mod == 1 ? 1 : 4) + ((modrm & 7) == 4 ? 1 : 0); }
            return true;
        }

        if (op == 0x0F && buf[pos + 1] >= 0x80 && buf[pos + 1] <= 0x8F) {
            int cc = buf[pos + 1] - 0x80; int32_t disp = *(int32_t*)&buf[pos + 2];
            uint64_t target = rip_ + pos + 6 + disp;
            if (eval_cc(cc)) rip_ = target; else rip_ += pos + 6;
            return true;
        }

        if (op == 0x0F && (buf[pos + 1] == 0xB6 || buf[pos + 1] == 0xB7 || buf[pos + 1] == 0xBE || buf[pos + 1] == 0xBF)) {
            uint8_t op2 = buf[pos + 1]; uint8_t modrm = buf[pos + 2]; uint8_t mod = modrm >> 6;
            int reg = ((modrm >> 3) & 7) | (rex_r ? 8 : 0); int rm = (modrm & 7) | (rex_b ? 8 : 0);
            if (mod == 3) {
                if (op2 == 0xB6) regs_[reg] = (uint8_t)regs_[rm];
                else if (op2 == 0xB7) regs_[reg] = (uint16_t)regs_[rm];
                else if (op2 == 0xBE) regs_[reg] = rex_w ? (uint64_t)(int64_t)(int8_t)regs_[rm] : (uint32_t)(int32_t)(int8_t)regs_[rm];
                else if (op2 == 0xBF) regs_[reg] = rex_w ? (uint64_t)(int64_t)(int16_t)regs_[rm] : (uint32_t)(int32_t)(int16_t)regs_[rm];
                rip_ += pos + 3;
            } else {
                uint64_t addr = resolve_modrm(buf + pos + 2, pos + 2, mod, rm, rex_b);
                if (op2 == 0xB6) { uint8_t v = 0; mem_read(addr, &v, 1); regs_[reg] = v; }
                else if (op2 == 0xB7) { regs_[reg] = read16(addr); }
                else if (op2 == 0xBE) { uint8_t v; mem_read(addr, &v, 1); regs_[reg] = rex_w ? (uint64_t)(int64_t)(int8_t)v : (uint32_t)(int32_t)(int8_t)v; }
                else if (op2 == 0xBF) { int16_t v = (int16_t)read16(addr); regs_[reg] = rex_w ? (uint64_t)(int64_t)v : (uint32_t)(int32_t)v; }
                int extra = (mod == 1 ? 1 : 4) + ((modrm & 7) == 4 ? 1 : 0);
                rip_ += pos + 3 + extra;
            }
            return true;
        }

        uint8_t modrm = buf[pos + 1]; uint8_t mod = modrm >> 6;
        int reg = ((modrm >> 3) & 7) | (rex_r ? 8 : 0); int rm = (modrm & 7) | (rex_b ? 8 : 0);
        bool has_sib = (mod != 3 && (modrm & 7) == 4);
        int disp_size = 0;
        if (mod == 0 && (modrm & 7) == 5) disp_size = 4;
        else if (mod == 1) disp_size = 1;
        else if (mod == 2) disp_size = 4;
        int base_len = pos + 2 + (has_sib ? 1 : 0) + disp_size;

        if (op == 0x8B) {
            if (mod == 3) { regs_[reg] = regs_[rm]; if (!rex_w) regs_[reg] &= 0xFFFFFFFF; }
            else { uint64_t addr = resolve_modrm_full(buf, pos, mod, rm, rex_b, rex_x); regs_[reg] = rex_w ? read64(addr) : read32(addr); }
            rip_ += base_len; return true;
        }
        if (op == 0x89) {
            if (mod == 3) { regs_[rm] = regs_[reg]; if (!rex_w) regs_[rm] &= 0xFFFFFFFF; }
            else { uint64_t addr = resolve_modrm_full(buf, pos, mod, rm, rex_b, rex_x); if (rex_w) mem_write(addr, &regs_[reg], 8); else { uint32_t v = (uint32_t)regs_[reg]; mem_write(addr, &v, 4); } }
            rip_ += base_len; return true;
        }
        if (op == 0x8D) { uint64_t addr = resolve_modrm_full(buf, pos, mod, rm, rex_b, rex_x); regs_[reg] = addr; rip_ += base_len; return true; }

        if (op == 0x31 || op == 0x33) {
            if (mod == 3) { int d = (op == 0x31) ? rm : reg; int s = (op == 0x31) ? reg : rm; regs_[d] ^= regs_[s]; if (!rex_w) regs_[d] &= 0xFFFFFFFF; flags_.zf = (regs_[d] == 0); flags_.sf = (int64_t)regs_[d] < 0; }
            else { uint64_t addr = resolve_modrm_full(buf, pos, mod, rm, rex_b, rex_x); if (op == 0x33) { regs_[reg] ^= read64(addr); } else { uint64_t v = read64(addr) ^ regs_[reg]; mem_write(addr, &v, 8); } }
            rip_ += base_len; return true;
        }
        if (op == 0x01 || op == 0x03) {
            if (mod == 3) { int d = (op == 0x01) ? rm : reg; int s = (op == 0x01) ? reg : rm; regs_[d] += regs_[s]; if (!rex_w) regs_[d] &= 0xFFFFFFFF; }
            else { uint64_t addr = resolve_modrm_full(buf, pos, mod, rm, rex_b, rex_x); if (op == 0x03) regs_[reg] += read64(addr); }
            rip_ += base_len; return true;
        }
        if (op == 0x29 || op == 0x2B) {
            if (mod == 3) { int d = (op == 0x29) ? rm : reg; int s = (op == 0x29) ? reg : rm; regs_[d] -= regs_[s]; if (!rex_w) regs_[d] &= 0xFFFFFFFF; }
            else { uint64_t addr = resolve_modrm_full(buf, pos, mod, rm, rex_b, rex_x); if (op == 0x2B) regs_[reg] -= read64(addr); }
            rip_ += base_len; return true;
        }
        if (op == 0x09 || op == 0x0B) {
            if (mod == 3) { int d = (op == 0x09) ? rm : reg; int s = (op == 0x09) ? reg : rm; regs_[d] |= regs_[s]; if (!rex_w) regs_[d] &= 0xFFFFFFFF; }
            rip_ += base_len; return true;
        }
        if (op == 0x21 || op == 0x23) {
            if (mod == 3) { int d = (op == 0x21) ? rm : reg; int s = (op == 0x21) ? reg : rm; regs_[d] &= regs_[s]; if (!rex_w) regs_[d] &= 0xFFFFFFFF; flags_.zf = (regs_[d] == 0); }
            rip_ += base_len; return true;
        }
        if (op == 0xF7 && (reg & 7) == 2 && mod == 3) { regs_[rm] = ~regs_[rm]; rip_ += base_len; return true; }
        if (op == 0xF7 && (reg & 7) == 3 && mod == 3) { flags_.cf = (regs_[rm] != 0); regs_[rm] = 0 - regs_[rm]; flags_.zf = (regs_[rm] == 0); rip_ += base_len; return true; }
        if (op == 0xF7 && (reg & 7) == 5 && mod == 3) { int64_t hi = 0; regs_[RAX] = (uint64_t)_mul128((int64_t)regs_[RAX], (int64_t)regs_[rm], &hi); regs_[RDX] = (uint64_t)hi; rip_ += base_len; return true; }
        if (op == 0xF7 && (reg & 7) == 4 && mod == 3) { regs_[RAX] = _umul128(regs_[RAX], regs_[rm], &regs_[RDX]); rip_ += base_len; return true; }

        if (op == 0xC1 && mod == 3) {
            uint8_t imm = buf[pos + 2];
            switch (reg & 7) {
            case 0: regs_[rm] = _rotl64(regs_[rm], imm); break;
            case 1: regs_[rm] = _rotr64(regs_[rm], imm); break;
            case 4: regs_[rm] <<= imm; break;
            case 5: regs_[rm] >>= imm; break;
            case 7: regs_[rm] = (uint64_t)((int64_t)regs_[rm] >> imm); break;
            }
            if (!rex_w) regs_[rm] &= 0xFFFFFFFF;
            rip_ += pos + 3; return true;
        }
        if (op == 0xD1 && mod == 3) {
            switch (reg & 7) {
            case 0: regs_[rm] = _rotl64(regs_[rm], 1); break;
            case 1: regs_[rm] = _rotr64(regs_[rm], 1); break;
            case 4: regs_[rm] <<= 1; break;
            case 5: regs_[rm] >>= 1; break;
            case 7: regs_[rm] = (uint64_t)((int64_t)regs_[rm] >> 1); break;
            }
            rip_ += base_len; return true;
        }

        if (op == 0x83 && (reg & 7) == 7 && mod == 3) { int8_t imm = (int8_t)buf[pos + 2]; set_flags_sub(regs_[rm], rex_w ? (uint64_t)(int64_t)imm : (uint32_t)(int32_t)imm); rip_ += pos + 3; return true; }
        if (op == 0x81 && (reg & 7) == 7 && mod == 3) { int32_t imm = *(int32_t*)&buf[pos + 2]; set_flags_sub(regs_[rm], rex_w ? (uint64_t)(int64_t)imm : (uint32_t)imm); rip_ += pos + 6; return true; }
        if (op == 0x39 || op == 0x3B) { if (mod == 3) { if (op == 0x39) set_flags_sub(regs_[rm], regs_[reg]); else set_flags_sub(regs_[reg], regs_[rm]); } rip_ += base_len; return true; }
        if (op == 0x85 && mod == 3) { uint64_t r = regs_[rm] & regs_[reg]; flags_.zf = (r == 0); flags_.sf = (int64_t)r < 0; flags_.cf = false; rip_ += base_len; return true; }
        if (op == 0xF7 && (reg & 7) == 0 && mod == 3) { int32_t imm = *(int32_t*)&buf[pos + 2]; uint64_t r = regs_[rm] & (rex_w ? (uint64_t)(int64_t)imm : (uint32_t)imm); flags_.zf = (r == 0); flags_.sf = (int64_t)r < 0; rip_ += pos + 6; return true; }

        if (op == 0x81 && mod == 3) {
            int32_t imm = *(int32_t*)&buf[pos + 2]; uint64_t v = rex_w ? (uint64_t)(int64_t)imm : (uint32_t)imm;
            switch (reg & 7) {
            case 0: regs_[rm] += v; break; case 1: regs_[rm] |= v; break;
            case 4: regs_[rm] &= v; flags_.zf = (regs_[rm] == 0); break;
            case 5: regs_[rm] -= v; break; case 6: regs_[rm] ^= v; break;
            case 7: set_flags_sub(regs_[rm], v); rip_ += pos + 6; return true;
            }
            if (!rex_w) regs_[rm] &= 0xFFFFFFFF; rip_ += pos + 6; return true;
        }
        if (op == 0x83 && mod == 3) {
            int8_t imm = (int8_t)buf[pos + 2]; uint64_t v = rex_w ? (uint64_t)(int64_t)imm : (uint32_t)(int32_t)imm;
            switch (reg & 7) {
            case 0: regs_[rm] += v; break; case 1: regs_[rm] |= v; break;
            case 4: regs_[rm] &= v; flags_.zf = (regs_[rm] == 0); break;
            case 5: regs_[rm] -= v; break; case 6: regs_[rm] ^= v; break;
            case 7: set_flags_sub(regs_[rm], v); rip_ += pos + 3; return true;
            }
            if (!rex_w) regs_[rm] &= 0xFFFFFFFF; rip_ += pos + 3; return true;
        }

        if (op == 0x69 && mod == 3) { int32_t imm = *(int32_t*)&buf[pos + 2]; regs_[reg] = regs_[rm] * (uint64_t)(int64_t)imm; if (!rex_w) regs_[reg] &= 0xFFFFFFFF; rip_ += pos + 6; return true; }
        if (op == 0x6B && mod == 3) { int8_t imm = (int8_t)buf[pos + 2]; regs_[reg] = regs_[rm] * (uint64_t)(int64_t)imm; if (!rex_w) regs_[reg] &= 0xFFFFFFFF; rip_ += pos + 3; return true; }

        if (op == 0xEB) { rip_ = rip_ + pos + 2 + (int8_t)buf[pos + 1]; return true; }
        if (op == 0xE9) { rip_ = rip_ + pos + 5 + *(int32_t*)&buf[pos + 1]; return true; }
        if (op >= 0x70 && op <= 0x7F) { int cc = op - 0x70; if (eval_cc(cc)) rip_ = rip_ + pos + 2 + (int8_t)buf[pos + 1]; else rip_ += pos + 2; return true; }

        if (op == 0xE8) { uint64_t target = rip_ + pos + 5 + *(int32_t*)&buf[pos + 1]; regs_[RSP] -= 8; uint64_t ret_addr = rip_ + pos + 5; mem_write(regs_[RSP], &ret_addr, 8); rip_ = target; return true; }
        if (op == 0xFF && (reg & 7) == 2) { uint64_t addr = resolve_modrm_full(buf, pos, mod, rm, rex_b, rex_x); uint64_t target = read64(addr); regs_[RSP] -= 8; uint64_t ret_addr = rip_ + base_len; mem_write(regs_[RSP], &ret_addr, 8); rip_ = target; return true; }
        if (op == 0xFF && (reg & 7) == 4) { if (mod == 3) rip_ = regs_[rm]; else { uint64_t addr = resolve_modrm_full(buf, pos, mod, rm, rex_b, rex_x); rip_ = read64(addr); } return true; }
        if (op == 0x87 && mod == 3) { uint64_t tmp = regs_[reg]; regs_[reg] = regs_[rm]; regs_[rm] = tmp; rip_ += base_len; return true; }

        if (verbose_) { printf("[EMU] Unknown insn at RIP=0x%llX: ", (unsigned long long)rip_); for (int i = 0; i < 8; i++) printf("%02X ", buf[i]); printf("\n"); }
        return false;
    }

    bool eval_cc(int cc) {
        switch (cc) {
        case 0x0: return flags_.cf; case 0x1: return !flags_.cf;
        case 0x2: return flags_.cf; case 0x3: return !flags_.cf;
        case 0x4: return flags_.zf; case 0x5: return !flags_.zf;
        case 0x6: return flags_.cf || flags_.zf; case 0x7: return !flags_.cf && !flags_.zf;
        case 0x8: return flags_.sf; case 0x9: return !flags_.sf;
        case 0xC: return flags_.sf != false; case 0xD: return !flags_.sf;
        case 0xE: return flags_.zf || flags_.sf; case 0xF: return !flags_.zf && !flags_.sf;
        default: return false;
        }
    }

    uint64_t resolve_modrm_full(const uint8_t* buf, int pos, uint8_t mod, int rm, bool rb, bool rx) {
        uint8_t modrm = buf[pos + 1]; int actual_rm = (modrm & 7) | (rb ? 8 : 0);
        if (mod == 0 && (modrm & 7) == 5) { int32_t disp = *(int32_t*)&buf[pos + 2]; return rip_ + pos + 2 + 4 + disp; }
        if ((modrm & 7) == 4 && mod != 3) {
            uint8_t sib = buf[pos + 2]; int sib_base = (sib & 7) | (rb ? 8 : 0); int sib_index = ((sib >> 3) & 7) | (rx ? 8 : 0); int scale = 1 << (sib >> 6);
            uint64_t addr = 0;
            if (mod == 0 && (sib & 7) == 5) { int32_t disp = *(int32_t*)&buf[pos + 3]; addr = (uint64_t)(int64_t)disp; } else { addr = regs_[sib_base]; }
            if (sib_index != 4) addr += regs_[sib_index] * scale;
            if (mod == 1) addr += (int8_t)buf[pos + 3]; else if (mod == 2) addr += *(int32_t*)&buf[pos + 3];
            return addr;
        }
        uint64_t addr = regs_[actual_rm];
        if (mod == 1) addr += (int8_t)buf[pos + 2]; else if (mod == 2) addr += *(int32_t*)&buf[pos + 2];
        return addr;
    }

    uint64_t resolve_modrm(const uint8_t* modrm_ptr, int modrm_pos, uint8_t mod, int rm, bool rb) {
        uint64_t addr = regs_[rm];
        if (mod == 1) addr += (int8_t)modrm_ptr[1 + ((rm & 7) == 4 ? 1 : 0)];
        else if (mod == 2) addr += *(int32_t*)&modrm_ptr[1 + ((rm & 7) == 4 ? 1 : 0)];
        return addr;
    }

public:
    DecryptEmulator(ReadFn fn, void* ctx, uint64_t base, uint64_t peb, bool verbose = false)
        : fn_(fn), ctx_(ctx), base_(base), peb_(peb), cache_(fn, ctx), verbose_(verbose) {}

    uint64_t run_decrypt(uint64_t stub_rva, uint64_t encrypted_val = 0) {
        memset(regs_, 0, sizeof(regs_)); memset(stack_, 0, sizeof(stack_));
        flags_ = {}; insn_count_ = 0; cache_.clear();
        regs_[RCX] = base_; regs_[RDX] = encrypted_val; regs_[R8] = encrypted_val;
        regs_[RSP] = STACK_BASE + 2048; regs_[RBP] = regs_[RSP];
        uint64_t ret_magic = 0xDEAD'CAFE'BABE'0000ull;
        regs_[RSP] -= 8; mem_write(regs_[RSP], &ret_magic, 8);
        rip_ = base_ + stub_rva;
        if (verbose_) printf("[EMU] Start: RIP=0x%llX stub_rva=0x%llX enc=0x%llX\n", (unsigned long long)rip_, (unsigned long long)stub_rva, (unsigned long long)encrypted_val);
        while (step()) { if (rip_ == ret_magic) break; }
        if (verbose_) printf("[EMU] Done after %d insns. RAX=0x%llX\n", insn_count_, (unsigned long long)regs_[RAX]);
        return regs_[RAX];
    }

    struct DecryptResult { uint64_t client_info, client_base, bone_base; bool ci_valid, cb_valid, bb_valid; };

    DecryptResult probe_all(uint64_t stub_ci, uint64_t stub_cb, uint64_t stub_bb,
                             uint64_t ci_enc_rva, uint64_t cb_enc_rva, uint64_t bone_enc_rva) {
        DecryptResult res{};
        uint64_t ci_enc = read64(base_ + ci_enc_rva);
        uint64_t bb_enc = read64(base_ + bone_enc_rva);
        res.client_info = run_decrypt(stub_ci, ci_enc);
        res.ci_valid = (res.client_info > 0x10000 && res.client_info < 0x7FFFFFFFFFFFull);
        if (res.ci_valid) {
            uint64_t cb_enc = read64(res.client_info + cb_enc_rva);
            res.client_base = run_decrypt(stub_cb, cb_enc);
            res.cb_valid = (res.client_base > 0x10000 && res.client_base < 0x7FFFFFFFFFFFull);
        }
        res.bone_base = run_decrypt(stub_bb, bb_enc);
        res.bb_valid = (res.bone_base > 0x10000 && res.bone_base < 0x7FFFFFFFFFFFull);
        return res;
    }

    int get_insn_count() const { return insn_count_; }
};

} // namespace emu
