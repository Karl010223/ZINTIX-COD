// Call of Duty (Warzone) SDK: Build 0x6B0296AE (Steam, 22.11.2026)
// Decrypt: Vyper (ci/cb/bone) — FUNKTIONIEREN
// Player: Dev-Offsets (size/valid/pos/team) — FUNKTIONIEREN
// Camera: direkt, nicht verschluesselt (Dev bestaetigt)
// Health: im name_array Eintrag +0x90, NICHT im Player-Struct (Dev)
// Bones: base_pos=0x16E78 in clientInfo, Zeitstempel-Gate bei +0xDC (Dev)
#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <intrin.h>

namespace cod {

// Build 0x6B0296AE — globals (Vyper, Fremdabzug 03.12.2026)
struct globals {
    inline static constexpr uintptr_t timestamp             = 0x6B0296AE;
    inline static constexpr uintptr_t ref_def               =  0xE7C8828; // Vyper
    inline static constexpr uintptr_t name_array            =  0xE87E168; // Vyper
    inline static constexpr uintptr_t camera_base           =  0xE30ADE0; // Vyper
    inline static constexpr uintptr_t game_mode             =  0xD72B630; // Vyper
    inline static constexpr uintptr_t weapon_definitions    =  0xD18F3CC; // Dumper
    inline static constexpr uintptr_t loot_ptr              =  0xF731B48; // Vyper
    inline static constexpr uintptr_t distribute            =  0xDFEB838; // Dumper
    inline static constexpr uintptr_t lobby_data            =  0xE0DA8F0; // alter Wert, unverifiziert
    inline static constexpr uintptr_t ms_compassSystemArray =  0xE43AAC0; // alter Wert, unverifiziert
};

// Build 0x6B0296AE — decrypt RVAs (Vyper offsets)
struct decrypt_rva {
    inline static constexpr uintptr_t client_info_enc  =  0xE75C8B0; // Vyper: Read<>(base + 0xE75C8B0)
    inline static constexpr uintptr_t client_info_key  =  0xD35966C; // Vyper: xor rcx, [base + 0xD35966C]
    inline static constexpr uintptr_t client_base_enc  =   0x27F398; // Vyper: Read<>(client_info + 0x27F398)
    inline static constexpr uintptr_t client_base_key  =  0xD359688; // Vyper: xor r15, [base + 0xD359688]
    inline static constexpr uintptr_t bone_enc         = 0x12DC6EE8; // Vyper: Read<>(base + 0x12DC6EE8)
    inline static constexpr uintptr_t bone_key         =  0xD35978C; // Vyper: mov r9, [base + 0xD35978C]
    // Build 0x6B0298F1 Decrypt-Stubs (aus PE-Dump, PEB-access pattern scan)
    // 0x96C8EC0: PEB@+0x13, 1-arg dispatcher (client_info)
    // 0x96CDD00: PEB@+0x15, 2-arg dispatcher (client_base)
    // 0x96C8D50: PEB@+0x183, variant
    // 0x96CDB70: PEB@+0x1A5, variant
    // bone_base stub: nicht per PEB-pattern gefunden
    inline static constexpr uintptr_t stub_client_info =  0x96C8EC0;
    inline static constexpr uintptr_t stub_client_base =  0x96CDD00;
    inline static constexpr uintptr_t stub_bone_base   =  0x96CDB70; // variant, muss getestet werden
};

struct camera {
    inline static constexpr uintptr_t base     = 0xE30ADE0; // Vyper
    inline static constexpr uintptr_t pos      =     0x20C; // Dev: direkt, NICHT verschluesselt
    inline static constexpr uintptr_t angles   =     0x218; // Dev: vec2 viewAngles direkt hinter pos (0x20C + 0xC)
};

struct local {
    inline static constexpr uintptr_t index               =  0x138EA0; // Dev: clientInfo+X -> ZEIGER
    inline static constexpr uintptr_t index_pos           =    0x470;  // Dev: *zeiger + 0x470 -> int localIndex
    inline static constexpr uintptr_t visible_client_bits =  0xA8114;  // Vyper
    inline static constexpr uintptr_t recoil              =  0x1AC630; // alter Wert, unverifiziert
    inline static constexpr uintptr_t scoreboard          =  0x11A8A0; // Vyper
    inline static constexpr uintptr_t scoreboard_size     =     0x80;  // Vyper
};

struct player {
    inline static constexpr uintptr_t size         = 0x3080;  // Dev: Schrittweite im Array
    inline static constexpr uintptr_t valid        = 0x10B5;  // Dev: 1 Byte
    inline static constexpr uintptr_t pos          =  0x8B0;  // Dev: 8-Byte ZEIGER auf vec3
    inline static constexpr uintptr_t pos_data     =   0xF8;  // Dev: vec3 liegt bei *pos + 0xF8
    inline static constexpr uintptr_t team         =  0x88C;  // Dev: 1 Byte
    inline static constexpr uintptr_t stance       =      0;  // Dev: nicht verfuegbar fuer diesen Build
    inline static constexpr uintptr_t weapon_index =      0;  // Dev: nicht verfuegbar, Struct umgebaut
    inline static constexpr uintptr_t name_index   = 0x3038;  // Dev: Index in name_array (im Spieler)
};

struct bone {
    inline static constexpr uintptr_t base_pos   = 0x16E78;  // Dev: in clientInfo -> vec3 Grundposition
    inline static constexpr uintptr_t size        =   0x1D8;  // Dev: Schrittweite je DObj-Eintrag
    inline static constexpr uintptr_t offset      =    0xE0;  // Dev: Zeiger in Bildpuffer
    inline static constexpr uintptr_t timestamp   =    0xDC;  // Dev: Bildtakt-Zeitstempel (Frische-Gate)
    inline static constexpr uintptr_t valid_bits  =    0x48;  // Dev: Bitfeld geschriebener Knochen
    inline static constexpr uintptr_t helmet      =      0x8; // Dev
    inline static constexpr uintptr_t head        =      0x7; // Dev
    inline static constexpr uintptr_t neck        =      0x6; // Dev
    inline static constexpr uintptr_t chest       =      0x5; // Dev
    inline static constexpr uintptr_t mid         =      0x4; // Dev
    inline static constexpr uintptr_t tummy       =      0x3; // Dev
    inline static constexpr uintptr_t pelvis      =      0x2; // Dev
};

struct entity {
    inline static constexpr uintptr_t predictedPlayerEntity = 0x1C2858;
    inline static constexpr uintptr_t size                  =   0x720;
    inline static constexpr uintptr_t nextState_number      =   0x1D8;
    inline static constexpr uintptr_t nextState_eType       =   0x1E0;
    inline static constexpr uintptr_t local_pos             =   0x1FC;
    inline static constexpr uintptr_t local_valid           =   0x1F0;
    inline static constexpr uintptr_t local_size            =   0x648;
};

struct name_array {
    inline static constexpr uintptr_t ptr          = 0xE87E168; // Vyper (nicht bestaetigt, im Match testen)
    inline static constexpr uintptr_t pos          =    0x3038; // Dev: Index im Spieler-Struct
    inline static constexpr uintptr_t size         =      0xD0; // Dev: entry_size
    inline static constexpr uintptr_t entry_name   =      0x10; // Dev: char[36] Klartext
    inline static constexpr uintptr_t entry_index  =      0x0C; // Dev: int
    inline static constexpr uintptr_t entry_health =      0x90; // Dev: int32, Band 0-250
    inline static constexpr uintptr_t entry_alive  =      0x78; // Dev: int (prestige in alten Dumps)
};

struct loot {
    inline static constexpr uintptr_t ptr          = 0xF731B48; // Vyper
    inline static constexpr uintptr_t size         =     0x890; // Vyper
    inline static constexpr uintptr_t pos          =     0x178; // Vyper
    inline static constexpr uintptr_t valid1       =     0x878; // Vyper (loot_valid1)
    inline static constexpr uintptr_t valid2       =     0x888; // Vyper (loot_valid2)
    inline static constexpr uintptr_t valid_supply =     0x849;
};

struct lobby {
    inline static constexpr uintptr_t data                    = 0xE0DA8F0; // refscan
    inline static constexpr uintptr_t Party_GetMemberPlatform = 0x30D3460;
    inline static constexpr uintptr_t members                 =    0x20E8;
    inline static constexpr uintptr_t member_size             =     0x160;
    inline static constexpr uintptr_t platform_offset         =     0x15C;
    inline static constexpr uintptr_t getName                 = 0x30D33C0;
};

struct compass {
    inline static constexpr uintptr_t ms_compassSystemArray = 0xE43AAC0;
    inline static constexpr uintptr_t CG_CompassFullToWorld = 0x49A7F00;
    inline static constexpr uintptr_t mapWorldSize          =   0x1088FC;
    inline static constexpr uintptr_t mapUpperLeft          =   0x1D1204;
    inline static constexpr uintptr_t north                 =     0x1C2AC8;
    inline static constexpr uintptr_t GetMapSizeData        = 0x8B3B0A1;
    inline static constexpr uintptr_t currentZoomLevel      =    0xADE0;
    inline static constexpr uintptr_t tacmapMapCenter       =     0x1C70;
    inline static constexpr uintptr_t Minimap_Render        = 0x8E593DA;
    inline static constexpr uintptr_t GetCommonParams       = 0x8D44E70;
};

struct code {
    inline static constexpr uintptr_t GetBonePosition               = 0x3560840;
    inline static constexpr uintptr_t GetBoneIndex                  = 0x3BDA826;
    inline static constexpr uintptr_t CG_Entity_GetPlayerViewOrigin = 0x4BA8530;
    inline static constexpr uintptr_t SightTrace                    = 0x4068D10;
    inline static constexpr uintptr_t ThirdPerson                   = 0x42777B0;
    inline static constexpr uintptr_t CL_IsPlayerTalking            = 0x6FC2D50;
    inline static constexpr uintptr_t BG_GetWeaponClass             = 0x437D2A0;
    inline static constexpr uintptr_t UI_SafeTranslateString        = 0xA4FCE80;
    inline static constexpr uintptr_t CG_GetEntityPose_Math         = 0x7E1C730;
    inline static constexpr uintptr_t g_SnapshotQueue               = 0xF42D330;
    inline static constexpr uintptr_t ClientActive                  = 0x306070C;
    inline static constexpr uintptr_t PlayerValid                   = 0x3077E24;
    inline static constexpr uintptr_t Scoreboard                    = 0x915D9D5;
};

struct Vec2 { float x, y; };
struct Vec3 { float x, y, z; };
struct Key3 { std::int32_t ref0, ref1, ref2; };
// RefDef: 72 Bytes. Vec3Mem = 3 floats OHNE Padding (kein 4. float!).
// axis: forward=0x24, right=0x30, up=0x3C.
// vieworg bei 0x18 ist Muell (Dev: inf/riesenwerte), NICHT benutzen.
struct RefDef {
    std::int32_t x, y, width, height; // 0x00: 16 bytes
    Vec2 fov;                          // 0x10: 8 bytes (direkter Divisor, KEIN tan())
    Vec3 vieworg;                      // 0x18: 12 bytes — NICHT BENUTZEN (Muell)
    Vec3 axis[3];                      // 0x24: [0]=forward, [1]=right, [2]=up
}; // 0x48 = 72 bytes

using ReadFn = bool(*)(void* ctx, std::uint64_t addr, void* dst, std::size_t size);
template <typename T>
inline T rd(ReadFn fn, void* ctx, std::uint64_t a) {
    T v{};
    if (fn && a) fn(ctx, a, &v, sizeof(T));
    return v;
}
inline bool is_heap(std::uint64_t p) {
    return p >= 0x10000ull && p <= 0x00007FFFFFFFFFFFull;
}

inline std::uint64_t get_refdef_ptr(ReadFn fn, void* ctx, std::uint64_t base) {
    if (!base) return 0;
    const std::uint64_t addr = base + globals::ref_def;
    const Key3 enc = rd<Key3>(fn, ctx, addr);
    const std::uint64_t a0 = enc.ref2 ^ addr;
    const std::uint64_t a4 = enc.ref2 ^ (addr + 4);
    const std::uint32_t lower = static_cast<std::uint32_t>(
        static_cast<std::uint32_t>(enc.ref0) ^ static_cast<std::uint32_t>(a0 * (a0 + 2)));
    const std::uint32_t upper = static_cast<std::uint32_t>(
        static_cast<std::uint32_t>(enc.ref1) ^ static_cast<std::uint32_t>(a4 * (a4 + 2)));
    const std::uint64_t p = (static_cast<std::uint64_t>(upper) << 32) | lower;
    return is_heap(p) ? p : 0;
}

// ---- Decrypt-Routinen Build 0x6B0296AE (Vyper) ----
// Aus offsets_mw4_steam_0x6B0296AE.h, angepasst auf DMA ReadFn.
// client_info: kein switch, direkte Arithmetik
// client_base: switch((peb >> 0x1E) & 0xF), 16 cases
// bone_base: switch((~peb >> 0xC) & 0xF), 16 cases

inline std::uint64_t decrypt_client_info(ReadFn fn, void* ctx, std::uint64_t base, std::uint64_t peb)
{
    const std::uint64_t mb = base;
    std::uint64_t rax = mb, rbx = mb, rcx = mb, rdx = mb, rdi = mb;
    rax = rd<std::uint64_t>(fn, ctx, base + 0xE75C8B0);
    if (!rax) return 0;
    rcx = peb;
    rdx = rdi + 0x4B7BA3E5;
    rcx ^= rdx;
    rax -= rcx;
    rcx = 0x6A92536971617EA5ull;
    rax *= rcx;
    rcx = 0;
    rcx = _rotl64(rcx, 0x10);
    rcx ^= rd<std::uint64_t>(fn, ctx, base + 0xD35966C);
    rcx = ~rcx;
    rax *= rd<std::uint64_t>(fn, ctx, rcx + 0x11);
    rcx = rax;
    rcx >>= 0x17;
    rdx = rax;
    rdx >>= 0x2E;
    rdx ^= rcx;
    rcx = 0x2E4FD31E58FDC149ull;
    rax ^= rcx;
    rax ^= rdx;
    rcx = rax;
    rcx >>= 0x7;
    rcx ^= rax;
    rbx = rcx;
    rbx >>= 0xE;
    rbx ^= rcx;
    rcx >>= 0x38;
    rcx ^= rbx;
    rbx >>= 0x1C;
    rbx ^= rcx;
    return rbx;
}

inline std::uint64_t decrypt_client_base(ReadFn fn, void* ctx, std::uint64_t base, std::uint64_t peb, std::uint64_t client_info)
{
    const std::uint64_t mb = base;
    std::uint64_t rax = mb, rbx = mb, rcx = mb, rdx = mb, rbp = mb, rdi = mb, rsi = mb;
    std::uint64_t r8 = mb, r9 = mb, r10 = mb, r11 = mb, r12 = mb, r13 = mb, r14 = mb, r15 = mb;
    rbp = rd<std::uint64_t>(fn, ctx, client_info + 0x27f398);
    if (!rbp) return 0;
    rcx = peb;
    rdx = rcx;
    rdx >>= 0x1E;
    rdx &= 0xF;
    switch (rdx) {
    case 0:
    {
        r15 = 0; r15 = _rotl64(r15, 0x10);
        r15 ^= rd<std::uint64_t>(fn, ctx, base + 0xD359688);
        r15 = _byteswap_uint64(r15); rax = r15;
        r8 = 0x2038C282A9928A93ull;
        r12 = rbp; r12 >>= 0x27; rbp ^= r12;
        r12 = base; rbp += r12;
        r12 = base; rbp ^= r12;
        r12 = 0x49E0769EE2EAA594ull; rbp += r12;
        rbp *= rd<std::uint64_t>(fn, ctx, rax + 0x11);
        rbp *= r8;
        r12 = base; rbp += r12;
        r12 = 0x99F8AF2D7232E36ull; rbp += r12;
        return rbp;
    }
    case 1:
    {
        r15 = 0; r15 = _rotl64(r15, 0x10);
        r15 ^= rd<std::uint64_t>(fn, ctx, base + 0xD359688);
        r15 = _byteswap_uint64(r15); rax = r15;
        r13 += 0x75F656FD; r13 = ~r13;
        rdx = rcx; rdx -= r13;
        r14 = 0xF2D4741942134F83ull;
        rbp *= r14;
        rbp *= rd<std::uint64_t>(fn, ctx, rax + 0x11);
        rbp += rcx;
        r15 = rbp; r15 >>= 0x2; rbp ^= r15;
        r15 = rbp; r15 >>= 0x4; rbp ^= r15;
        r15 = rbp; r15 >>= 0x8; rbp ^= r15;
        r15 = rbp; r15 >>= 0x10; r15 ^= rbp;
        rbp = r15; rbp >>= 0x20; rbp ^= r15;
        r15 = rbp; r15 >>= 0x22; rbp ^= r15;
        rbp += rdx;
        rsi = 0xFAF0CFEB1BB35ABFull; rbp *= rsi;
        r15 = 0x2D5F7EC83039CCC9ull; rbp *= r15;
        return rbp;
    }
    case 2:
    {
        rdx = base + 0x4091; rdx ^= rcx;
        r15 = 0; r15 = _rotl64(r15, 0x10);
        r15 ^= rd<std::uint64_t>(fn, ctx, base + 0xD359688);
        rdx = ~rdx;
        r15 = _byteswap_uint64(r15); rax = r15;
        r11 = 0x2945211A5CBC9C53ull;
        r15 = rbp; r15 >>= 0x1B; rbp ^= r15;
        r15 = rbp; r15 >>= 0x36; rbp ^= r15;
        r15 = 0xF9D0D756ADC523Cull; rbp += r15;
        rbp += r11; rbp ^= rcx;
        rbp *= rd<std::uint64_t>(fn, ctx, rax + 0x11);
        r15 = 0x2A25F6070CB7F517ull; rbp *= r15;
        rbp -= rdx; rbp -= rcx;
        return rbp;
    }
    case 3:
    {
        rdx = r13 + 0x6AC3F1C2; rdx ^= rcx;
        r8 = rcx + r13; r8 += 0x9184;
        r9 = rcx + 1; r11 = base + 0x3E9; r9 *= r11;
        r10 = base + 0x676D; r15 = 0; r15 = _rotl64(r15, 0x10);
        r15 ^= rd<std::uint64_t>(fn, ctx, base + 0xD359688);
        r10 ^= rcx; r15 = _byteswap_uint64(r15); r12 = r15;
        rbp *= rd<std::uint64_t>(fn, ctx, r12 + 0x11);
        rax = 0x84465F647CF6971Full; rbp *= rax;
        rax = 0xE0E578AEBE5E7E68ull; rbp += rax;
        rbp -= rdx; rbp ^= r8;
        rax = rbp; rax >>= 0xF; rbp ^= rax;
        r15 = rbp; r15 >>= 0x1E;
        rax = rbp; rax >>= 0x3C; rax ^= r15; rbp ^= rax;
        rbp += r9; rbp ^= r10;
        return rbp;
    }
    case 4:
    {
        rdx = r13 + 0x5A01D7C0; rdx ^= rcx;
        r15 = 0; r15 = _rotl64(r15, 0x10);
        r15 ^= rd<std::uint64_t>(fn, ctx, base + 0xD359688);
        r15 = _byteswap_uint64(r15); r12 = r15;
        rbp += rdx;
        rbp *= rd<std::uint64_t>(fn, ctx, r12 + 0x11);
        rax = base; rbp -= rax;
        rax = 0x34B4B7B742102403ull; rbp *= rax;
        rax = rbp; rax >>= 0x26; rbp ^= rax;
        rbp += rcx;
        rax = rbp; rax >>= 0x1A; rbp ^= rax;
        rax = rbp; rax >>= 0x34; rbp ^= rax;
        rax = 0xC96562464A80B43Aull; rbp ^= rax;
        return rbp;
    }
    case 5:
    {
        rdx = base + 0xC370;
        r15 = 0; r15 = _rotl64(r15, 0x10);
        r15 ^= rd<std::uint64_t>(fn, ctx, base + 0xD359688);
        r15 = _byteswap_uint64(r15); rdx ^= rcx;
        r8 = r13 + 0x7BA47956; r8 ^= rcx;
        rbp ^= r8; rbp -= rdx;
        rbp *= rd<std::uint64_t>(fn, ctx, r15 + 0x11);
        rax = 0xA7A68AEA7103C3DFull; rbp += rax;
        rax = base; rbp += rax;
        rax = rbp; rax >>= 0x1F; rbp ^= rax;
        rax = rbp; rax >>= 0x3E; rbp ^= rax;
        rax = 0x5A425568AC619166ull; rbp ^= rax;
        rax = 0x27BD7CF12811CFDBull; rbp *= rax;
        return rbp;
    }
    case 6:
    {
        r15 = 0; r15 = _rotl64(r15, 0x10);
        r15 ^= rd<std::uint64_t>(fn, ctx, base + 0xD359688);
        r15 = _byteswap_uint64(r15);
        rdi = 0x10D28CB82D4B6E02ull; r13 = 0xC7130A4BE573A3EAull;
        rsi = 0x35FEBEC6EADF50EBull;
        rax = rbp; rax >>= 0xE; rax ^= rbp;
        rbp >>= 0x38; rbp ^= rax; rax >>= 0x1C; rbp ^= rax;
        rax = rbp; rax >>= 0x17; rbp ^= rax;
        rax = rbp; rax >>= 0x2E; rbp ^= rax;
        rax = base; rbp += rax;
        rbp *= rd<std::uint64_t>(fn, ctx, r15 + 0x11);
        rbp *= rsi; rbp += rdi; rbp ^= r13; rbp -= rcx;
        return rbp;
    }
    case 7:
    {
        rdx = rcx; rdx -= r13;
        r8 = 0x612699A10BC456F5ull; r8 += rdx;
        r13 += 0x27183DAC; r13 ^= rcx; r13 = ~r13;
        r15 = 0; r15 = _rotl64(r15, 0x10);
        r15 ^= rd<std::uint64_t>(fn, ctx, base + 0xD359688);
        r15 = _byteswap_uint64(r15);
        r11 = 0xB55E2905FB6C82B3ull;
        rbp += rcx;
        rax = rbp; rax >>= 0x1E;
        r10 = rbp; r10 >>= 0x3C; r10 ^= rax; r10 ^= rbp;
        r10 += r13;
        r10 *= rd<std::uint64_t>(fn, ctx, r15 + 0x11);
        rbp = r10; rbp *= r11; rbp += r8;
        return rbp;
    }
    case 8:
    {
        r15 = 0; r15 = _rotl64(r15, 0x10);
        r15 ^= rd<std::uint64_t>(fn, ctx, base + 0xD359688);
        r15 = _byteswap_uint64(r15);
        rdx = base + 0xC543; rdx = ~rdx; rdx += rcx;
        rbp -= rcx;
        rax = 0x592371A77BB1CDDEull; rbp += rax;
        rbp ^= rdx;
        rax = rbp; rax >>= 0x1E;
        rsi = rbp; rsi >>= 0x3C; rsi ^= rax; rbp ^= rsi;
        rax = base; rbp -= rax;
        rbp *= rd<std::uint64_t>(fn, ctx, r15 + 0x11);
        rax = 0xEFE8E6F0A1C49101ull; rbp *= rax;
        rax = rbp; rax >>= 0xB; rbp ^= rax;
        rax = rbp; rax >>= 0x16;
        rsi = rbp; rsi >>= 0x2C; rsi ^= rax; rbp ^= rsi;
        return rbp;
    }
    case 9:
    {
        r15 = 0; r15 = _rotl64(r15, 0x10);
        r15 ^= rd<std::uint64_t>(fn, ctx, base + 0xD359688);
        r15 = _byteswap_uint64(r15); r12 = r15;
        rdx = base + 0x9DCE; rdx = ~rdx; rdx *= rcx;
        r10 = 0xBAC3F3593A1B9F1ull;
        rbp ^= rcx;
        rax = rbp; rax >>= 0x23; rbp ^= rax;
        rbp ^= rdx; rbp -= rcx;
        rbp *= rd<std::uint64_t>(fn, ctx, r12 + 0x11);
        rax = base; rbp += rax;
        rax = 0xAF8051E6DBE6BF5Full; rbp *= rax;
        rbp *= r10;
        return rbp;
    }
    case 10:
    {
        rdx = r13 + 0x49FDC981; rdx = ~rdx;
        r15 = 0; r15 = _rotl64(r15, 0x10);
        r15 ^= rd<std::uint64_t>(fn, ctx, base + 0xD359688);
        r15 = _byteswap_uint64(r15);
        rdx -= rcx; r13 += 0x6844AC7B;
        r9 = rcx; r9 -= r13;
        rbp += rcx;
        rbp *= rd<std::uint64_t>(fn, ctx, r15 + 0x11);
        rax = rbp; rax >>= 0xC; rax ^= rbp;
        r12 = rax; r12 >>= 0x18;
        rbp = rax; rbp >>= 0x30; rbp ^= r12; rbp ^= rax;
        rbp += rdx;
        rax = 0x502FE78D3714F4BDull; rbp *= rax;
        rbp ^= r9;
        rax = 0xEDA9D00703DF4D7Cull; rbp += rax;
        return rbp;
    }
    case 11:
    {
        rdx = base + 0x69C8; rdx = ~rdx;
        r9 = base + 0x283C; r9 = ~r9;
        r11 = rcx; r11 = ~r11;
        r13 += 0x49E8C752;
        r15 = 0; r15 = _rotl64(r15, 0x10);
        r15 ^= rd<std::uint64_t>(fn, ctx, base + 0xD359688);
        r15 = _byteswap_uint64(r15); r12 = r15;
        r13 *= r11; rdx -= rcx; r9 -= rcx;
        rsi = 0xE0EF70CB71A2AFC3ull;
        rbp += r9; rbp += rcx; rbp ^= r13;
        rbp *= rd<std::uint64_t>(fn, ctx, r12 + 0x11);
        rbp += rdx; rbp *= rsi;
        rax = rbp; rax >>= 0x4; rax ^= rbp;
        rbp = rax; rbp >>= 0x8; rbp ^= rax;
        rax = rbp; rax >>= 0x10; rbp ^= rax;
        rax = rbp; rax >>= 0x20; rbp ^= rax;
        rax = rbp; rax >>= 0x28; rbp ^= rax;
        return rbp;
    }
    case 12:
    {
        rdx = base + 0xA17D; rdx ^= rcx;
        r13 += 0x6119809F; r13 ^= rcx;
        r15 = 0; r15 = _rotl64(r15, 0x10);
        r15 ^= rd<std::uint64_t>(fn, ctx, base + 0xD359688);
        r15 = _byteswap_uint64(r15);
        r8 = base + 0x48A7; r8 *= rcx;
        rbp += rdx;
        rax = 0xBAD022AE9CD95542ull; rbp ^= rax;
        rax = rbp; rax >>= 0xE; rax ^= rbp;
        rbp = rax; rbp >>= 0x1C; rbp ^= rax;
        rax = rbp; rax >>= 0x38; rax ^= rbp;
        r12 = 0xF43DFDD3F9BCBFC1ull; rax += r12;
        rbp = rax;
        rax = 0xC194CB4526F905ABull; rbp *= rax;
        rbp -= r13; rbp ^= r8;
        rbp *= rd<std::uint64_t>(fn, ctx, r15 + 0x11);
        return rbp;
    }
    case 13:
    {
        r15 = 0; r15 = _rotl64(r15, 0x10);
        r15 ^= rd<std::uint64_t>(fn, ctx, base + 0xD359688);
        r15 = _byteswap_uint64(r15);
        rdx = r13; rdx -= rcx; rdx += 0x5C83;
        r13 += 0x7F4D4090; r13 = ~r13;
        r8 = rcx; r8 -= r13;
        r11 = 0xF07039134149D117ull;
        rbp *= rd<std::uint64_t>(fn, ctx, r15 + 0x11);
        rbp *= r11; rbp ^= r8;
        rax = rbp; rax >>= 0xB; rax ^= rbp;
        r12 = rax; r12 >>= 0x16;
        rbp = rax; rbp >>= 0x2C; rbp ^= r12; rbp ^= rax;
        rax = 0x26A71A09ADC0F783ull; rbp ^= rax;
        rax = rbp; rax >>= 0x1E;
        r12 = rdx; r12 ^= rbp;
        rbp >>= 0x3C; rbp ^= rax; rbp ^= r12;
        return rbp;
    }
    case 14:
    {
        rcx = ~rcx;
        rdx = rcx + r13; rdx += 0x19C30710;
        r15 = 0; r15 = _rotl64(r15, 0x10);
        r15 ^= rd<std::uint64_t>(fn, ctx, base + 0xD359688);
        r15 = _byteswap_uint64(r15); r12 = r15;
        r8 = r13 + 0x3D327DC5; r8 ^= rcx;
        rax = 0x5798923F3C92FD8Bull; rbp *= rax;
        rax = 0xA6720977AC458D61ull; rbp *= rax;
        rax = rbp; rax >>= 0xC; rbp ^= rax;
        rax = rbp; rax >>= 0x18; rbp ^= rax;
        rax = rbp; rax >>= 0x30; rbp ^= rax;
        rax = base; rbp += rax;
        rbp *= rd<std::uint64_t>(fn, ctx, r12 + 0x11);
        rbp -= r8; rbp ^= rdx;
        rax = 0xC1993351D8C890EDull; rbp *= rax;
        return rbp;
    }
    case 15:
    {
        rdx = base + 0xBD9E; rdx ^= rcx; rdx = ~rdx;
        rcx -= r13; rcx += 0xFFFFFFFFFFFFD392ull;
        r15 = 0; r15 = _rotl64(r15, 0x10);
        r15 ^= rd<std::uint64_t>(fn, ctx, base + 0xD359688);
        r15 = _byteswap_uint64(r15);
        r14 = 0xDAB2784A40864B11ull; rsi = 0xDC55FB467201432Bull;
        rbp += rcx; rbp += rdx; rbp *= rsi;
        rax = 0x317B10ECFFF883DBull; rbp ^= rax;
        rbp *= rd<std::uint64_t>(fn, ctx, r15 + 0x11);
        rbp *= r14;
        rax = base; rbp ^= rax;
        rax = rbp; rax >>= 0x1F;
        r9 = rbp; r9 >>= 0x3E; r9 ^= rax; rbp ^= r9;
        return rbp;
    }
    }
    return 0;
}

inline std::uint64_t decrypt_bone_base(ReadFn fn, void* ctx, std::uint64_t base, std::uint64_t peb)
{
    const std::uint64_t mb = base;
    std::uint64_t rax = mb, rbx = mb, rcx = mb, rdx = mb, rbp = mb, rdi = mb, rsi = mb;
    std::uint64_t r8 = mb, r9 = mb, r10 = mb, r11 = mb, r12 = mb, r13 = mb, r14 = mb, r15 = mb;
    r15 = rd<std::uint64_t>(fn, ctx, base + 0x12DC6EE8);
    if (!r15) return 0;
    rdx = peb;
    rcx = rdx; rcx = ~rcx;
    rax = rcx; rax >>= 0xC; rax &= 0xF;
    switch (rax) {
    case 0:
    {
        rax = base;
        rsi = rax + rdx;
        r8 = rax + 0x48759776; r8 ^= rdx; r8 = ~r8;
        r9 = rd<std::uint64_t>(fn, ctx, base + 0xD35978C);
        r10 = rax + 0x6AB0087B; r10 = ~r10; r10 += rdx;
        rdx = r10; rdx = 0 - rdx;
        r11 = 0xFFFFFFFFD2A1A090ull; r11 -= rsi;
        r9 = ~r9;
        rsi = r15; rsi >>= 0x1C; r15 ^= rsi;
        rsi = r15; rsi >>= 0x38; r15 ^= rsi;
        r15 += r11;
        rsi = 0xA37A719472334AD3ull; r15 *= rsi;
        rsi = 0xEF5C2985507565CCull; r15 ^= rsi;
        rsi = 0; rsi = _rotl64(rsi, 0x10);
        r15 += r8; rsi ^= r9;
        r15 *= rd<std::uint64_t>(fn, ctx, rsi + 0xB);
        r15 += rdx;
        return r15;
    }
    case 1:
    {
        rax = base; rcx -= rax; rcx += 0xFFFFFFFFFFFF7DFFull;
        rdx = rd<std::uint64_t>(fn, ctx, base + 0xD35978C); rdx = ~rdx;
        r15 += rcx;
        rsi = 0; rsi = _rotl64(rsi, 0x10); rsi ^= rdx;
        r15 *= rd<std::uint64_t>(fn, ctx, rsi + 0xB);
        r15 += rax;
        rsi = r15; rsi >>= 0xE; rsi ^= r15;
        r15 = rsi; r15 >>= 0x1C; r15 ^= rsi;
        rsi = r15; rsi >>= 0x38; r15 ^= rsi;
        rsi = 0x212615240726B94Cull; r15 ^= rsi;
        rsi = 0x90AA09A4ED5CA60Dull; r15 *= rsi;
        rsi = 0x1F15F9566EEA4529ull; r15 *= rsi;
        rsi = r15; rsi >>= 0x16;
        rbx = r15; rbx >>= 0x2C; rbx ^= rsi; r15 ^= rbx;
        return r15;
    }
    case 2:
    {
        rcx = rd<std::uint64_t>(fn, ctx, base + 0xD35978C); rcx = ~rcx;
        rsi = r15; rsi >>= 0x1D;
        rbx = r15; rbx >>= 0x3A; rbx ^= rsi; r15 ^= rbx;
        rsi = 0x5C7A4BCDD580B87Dull; r15 *= rsi;
        rsi = r15; rsi >>= 0x20; r15 ^= rsi;
        rsi = r15; rsi >>= 0x6; rsi ^= r15;
        rbx = rsi; rbx >>= 0xC; rbx ^= rsi;
        r15 = rbx; r15 >>= 0x18; r15 ^= rbx;
        rsi = r15; rsi >>= 0x30; r15 ^= rsi;
        rsi = r15; rsi >>= 0x13; r15 ^= rsi;
        rsi = r15; rsi >>= 0x26; r15 ^= rsi;
        rsi = r15; rsi >>= 0x1E; r15 ^= rsi;
        rsi = r15; rsi >>= 0x3C; rsi ^= r15;
        rbx = 0; rbx = _rotl64(rbx, 0x10); rbx ^= rcx;
        rsi *= rd<std::uint64_t>(fn, ctx, rbx + 0xB);
        rbx = 0xF53B587B4BC65CA5ull; rsi ^= rbx;
        r15 = rsi;
        return r15;
    }
    case 3:
    {
        rax = base; rdx += rax;
        r8 = rd<std::uint64_t>(fn, ctx, base + 0xD35978C);
        r9 = 0xFFFFFFFFFFFF5DEDull; r9 -= rdx; r8 = ~r8;
        r15 ^= rax;
        rsi = 0x13506C65084F432Full; r15 *= rsi;
        rsi = 0; rsi = _rotl64(rsi, 0x10); rsi ^= r8;
        r15 *= rd<std::uint64_t>(fn, ctx, rsi + 0xB);
        r15 += r9;
        rsi = 0xD571B8280C0F523Aull; r15 ^= rsi;
        rsi = r15; rsi >>= 0x26; r15 ^= rsi;
        rsi = 0xC2D83D540D7B8339ull; r15 *= rsi;
        r15 -= rax;
        return r15;
    }
    case 4:
    {
        rax = rd<std::uint64_t>(fn, ctx, base + 0xD35978C);
        rdx = base;
        r8 = rcx + rdx; r8 += 0x8E1E; rax = ~rax;
        r12 = 0xACF7D04B271F6DD2ull;
        r15 += rcx;
        rsi = 0x3B17E9567F874639ull; r15 *= rsi; r15 += r12;
        rsi = 0; rsi = _rotl64(rsi, 0x10); rsi ^= rax;
        r15 *= rd<std::uint64_t>(fn, ctx, rsi + 0xB);
        rsi = 0x9B4F802C1CD01311ull; r15 ^= rsi;
        rsi = r15; rsi >>= 0x28; r15 ^= rsi;
        r15 += r8;
        rsi = r15; rsi >>= 0x7; r15 ^= rsi;
        rsi = r15; rsi >>= 0xE; r15 ^= rsi;
        rsi = r15; rsi >>= 0x1C;
        rbx = r15; rbx >>= 0x38; rbx ^= rsi; r15 ^= rbx;
        return r15;
    }
    case 5:
    {
        rax = rd<std::uint64_t>(fn, ctx, base + 0xD35978C);
        rdx = base;
        r8 = rdx + 0x25F00F88; r8 = ~r8; r8 *= rcx; rax = ~rax;
        rsi = r15; rsi >>= 0xC; rsi ^= r15;
        r15 = rsi; r15 >>= 0x18; r15 ^= rsi;
        rsi = r15; rsi >>= 0x30; r15 ^= rsi;
        rsi = r15; rsi >>= 0x20; rsi ^= r15; rsi -= rcx; r15 = rsi;
        rsi = 0x5EE9C7C3342CF2B1ull; r15 *= rsi;
        rsi = 0x19D07F026C446F0ull; r15 ^= rsi;
        rsi = 0; rsi = _rotl64(rsi, 0x10);
        r15 += r8; rsi ^= rax;
        r15 *= rd<std::uint64_t>(fn, ctx, rsi + 0xB);
        r15 -= rcx;
        return r15;
    }
    case 6:
    {
        rax = base;
        r8 = rax + rdx; r8 += 0x7E53AC54;
        r10 = rd<std::uint64_t>(fn, ctx, base + 0xD35978C);
        rdx += rax; rdx += 0x9D0F; r10 = ~r10;
        rsi = r15; rsi >>= 0x25; rsi ^= r15;
        rbx = 0xFD4EDCB353CE8409ull; rsi ^= rbx;
        r15 = rsi; r15 ^= rdx;
        rsi = 0; rsi = _rotl64(rsi, 0x10); rsi ^= r10;
        r15 *= rd<std::uint64_t>(fn, ctx, rsi + 0xB);
        rsi = 0xAFA58A1CC675EDA9ull; r15 *= rsi;
        rsi = r15; rsi >>= 0x5; r15 ^= rsi;
        rsi = r15; rsi >>= 0xA; r15 ^= rsi;
        rsi = r15; rsi >>= 0x14; rsi ^= r15;
        r15 = rsi; r15 >>= 0x28; r15 ^= rsi;
        r15 += r8;
        return r15;
    }
    case 7:
    {
        rax = base; rcx += rax; rcx += 0x39A5366A;
        r8 = rax + 0x66329CE9; r8 ^= rdx;
        rdx = 0x22F902ADDB1A390Full; rdx ^= r8;
        r9 = rd<std::uint64_t>(fn, ctx, base + 0xD35978C); r9 = ~r9;
        rsi = 0xF8EFA5B99601C7AEull; r15 += rsi;
        r15 ^= rcx;
        rsi = r15; rsi >>= 0x7; r15 ^= rsi;
        rsi = r15; rsi >>= 0xE; rsi ^= r15;
        r15 = rsi; r15 >>= 0x1C; r15 ^= rsi;
        rsi = r15; rsi >>= 0x38; r15 ^= rsi;
        rsi = r15; rsi >>= 0x17; r15 ^= rsi;
        rsi = r15; rsi >>= 0x2E; rsi ^= r15;
        r15 = 0x3B8C102D73662653ull; rsi *= r15;
        r15 = rsi; r15 ^= rdx;
        rsi = 0; rsi = _rotl64(rsi, 0x10); rsi ^= r9;
        r15 *= rd<std::uint64_t>(fn, ctx, rsi + 0xB);
        return r15;
    }
    case 8:
    {
        rax = base + 0x1CC0; rdx ^= rax;
        r8 = rd<std::uint64_t>(fn, ctx, base + 0xD35978C); r8 = ~r8;
        r15 ^= rcx; r15 ^= rdx;
        rsi = 0xB7AC4F4146F6EF2Bull; r15 *= rsi;
        r15 += rcx;
        rsi = r15; rsi >>= 0x1; r15 ^= rsi;
        rsi = r15; rsi >>= 0x2; rsi ^= r15;
        r15 = rsi; r15 >>= 0x4; r15 ^= rsi;
        rsi = r15; rsi >>= 0x8; r15 ^= rsi;
        rsi = r15; rsi >>= 0x10; r15 ^= rsi;
        rsi = r15; rsi >>= 0x20; r15 ^= rsi;
        r15 ^= rcx;
        rsi = r15; rsi >>= 0x16; r15 ^= rsi;
        rsi = r15; rsi >>= 0x2C; rsi ^= r15;
        rbx = 0; rbx = _rotl64(rbx, 0x10); rbx ^= r8;
        rsi *= rd<std::uint64_t>(fn, ctx, rbx + 0xB);
        return rsi;
    }
    case 9:
    {
        rax = base; rdx += rax; rdx += 0x7137721E;
        r8 = rd<std::uint64_t>(fn, ctx, base + 0xD35978C); r8 = ~r8;
        rsi = 0x5F01D755CE2F2B8Dull; r15 += rsi;
        rsi = 0; rsi = _rotl64(rsi, 0x10); rsi ^= r8;
        r15 *= rd<std::uint64_t>(fn, ctx, rsi + 0xB);
        rsi = 0xD882F9C96EEEDE91ull; r15 *= rsi;
        r15 += rdx; r15 += rcx;
        rsi = 0x9B97129E44CE8AA0ull; r15 ^= rsi;
        rsi = r15; rsi >>= 0x12; rsi ^= r15;
        r15 = rsi; r15 >>= 0x24; r15 ^= rsi;
        r15 += rax;
        return r15;
    }
    case 10:
    {
        r8 = base;
        rax = r8 + 0x32E6A72D; rdx ^= rax;
        rax = rd<std::uint64_t>(fn, ctx, base + 0xD35978C); rax = ~rax;
        rsi = r15; rsi >>= 0x5; rsi ^= r15;
        r15 = rsi; r15 >>= 0xA; r15 ^= rsi;
        rsi = r15; rsi >>= 0x14; rsi ^= r15;
        r15 = rsi; r15 >>= 0x28; r15 ^= rsi;
        rsi = 0x3DC5360D35295420ull; r15 += rsi;
        r15 -= rcx;
        rsi = 0x9218D0F68D761B81ull; r15 ^= rsi;
        rsi = 0xE0388707A75EA387ull; r15 *= rsi;
        rsi = 0; rsi = _rotl64(rsi, 0x10); rsi ^= rax;
        r15 *= rd<std::uint64_t>(fn, ctx, rsi + 0xB);
        r15 += rdx; r15 ^= rcx;
        return r15;
    }
    case 11:
    {
        rax = base;
        rdx = rax + 0x40B42DD1; rdx *= rcx;
        r8 = rd<std::uint64_t>(fn, ctx, base + 0xD35978C); r8 = ~r8;
        r15 ^= rcx;
        rsi = r15; rsi >>= 0x9; r15 ^= rsi;
        rsi = r15; rsi >>= 0x12; r15 ^= rsi;
        rsi = r15; rsi >>= 0x24;
        rbx = r15; rbx >>= 0x27; rbx ^= rsi; r15 ^= rbx;
        r15 ^= rdx;
        rsi = r15; rsi >>= 0x20; r15 ^= rsi;
        rsi = 0xC31BCA9C239A56C9ull; r15 *= rsi;
        rsi = 0; rsi = _rotl64(rsi, 0x10); rsi ^= r8;
        r15 *= rd<std::uint64_t>(fn, ctx, rsi + 0xB);
        r15 += rax;
        return r15;
    }
    case 12:
    {
        rax = base + 0xBFF8; rcx *= rax;
        rax = rd<std::uint64_t>(fn, ctx, base + 0xD35978C); rax = ~rax;
        rdi = base;
        r9 = 0x6E9418BDA3032968ull;
        rsi = 0; rsi = _rotl64(rsi, 0x10); rsi ^= rax;
        r15 *= rd<std::uint64_t>(fn, ctx, rsi + 0xB);
        rsi = r15; rsi >>= 0x20; r15 ^= rsi;
        r15 ^= rdi; r15 += rcx; r15 += rdi; r15 ^= r9;
        rsi = 0x8FEF94A5F679AC9Dull; r15 *= rsi;
        rsi = 0x5A1CF54C022FBE78ull; r15 += rsi;
        return r15;
    }
    case 13:
    {
        rax = base;
        rdx = rax + 0x78A9CF23; rcx *= rdx;
        r8 = rd<std::uint64_t>(fn, ctx, base + 0xD35978C); r8 = ~r8;
        r11 = 0x23D8079453A11252ull; r15 += r11;
        rsi = 0; rsi = _rotl64(rsi, 0x10); rsi ^= r8;
        r15 *= rd<std::uint64_t>(fn, ctx, rsi + 0xB);
        rsi = r15; rsi >>= 0xE; r15 ^= rsi;
        rsi = r15; rbx = r15; rbx >>= 0x26; rbx ^= r15;
        r15 >>= 0x1C; rsi >>= 0x38; rsi ^= r15; rbx ^= rsi;
        r11 = 0x1BE7FAD0A9F8F2A9ull; rbx *= r11;
        r15 = rbx; r15 += rax;
        rsi = 0x5EE2051FE46BD04Full; r15 *= rsi;
        r15 += rcx;
        return r15;
    }
    case 14:
    {
        rax = rd<std::uint64_t>(fn, ctx, base + 0xD35978C);
        rdx = base;
        r8 = rcx + rdx; r8 += 0x6327;
        r9 = base + 0xD704; r9 *= rcx; rax = ~rax;
        rsi = r15; rsi >>= 0xA; rsi ^= r15;
        r15 = rsi; r15 >>= 0x14; r15 ^= rsi;
        rsi = r15; rsi >>= 0x28; rsi ^= r15;
        rbx = 0; rbx = _rotl64(rbx, 0x10); rbx ^= rax;
        rsi *= rd<std::uint64_t>(fn, ctx, rbx + 0xB);
        rsi += r8;
        rbx = 0x7C97B72196C3270Full; rsi ^= rbx;
        rbx = 0xF53F4B7B2D042B57ull; rsi *= rbx;
        r15 = rsi; r15 -= r9;
        rsi = r15; rsi >>= 0x1D; r15 ^= rsi;
        rsi = r15; rsi >>= 0x3A; rsi ^= r15;
        rbx = 0x2F22288443CB2F59ull; rsi *= rbx;
        return rsi;
    }
    case 15:
    {
        rax = rd<std::uint64_t>(fn, ctx, base + 0xD35978C);
        r8 = base + 0x62EF; r8 ^= rdx;
        r9 = base; r10 = r9 + 0x48E1A5C7; r10 = ~r10; r10 *= rdx;
        r8 += rcx; rax = ~rax;
        rsi = r15; rsi >>= 0x26; r15 ^= rsi;
        rsi = 0x99E7FC186F22C709ull; r15 *= rsi;
        r15 -= r9;
        rsi = 0x328A07A0AC0A422Bull; r15 *= rsi;
        r15 ^= r10;
        rsi = 0; rsi = _rotl64(rsi, 0x10); rsi ^= rax;
        r15 *= rd<std::uint64_t>(fn, ctx, rsi + 0xB);
        r15 += r8;
        return r15;
    }
    }
    return 0;
}

inline int probe_client_info_mode(ReadFn fn, void* ctx, std::uint64_t base, std::uint64_t peb)
{
    return is_heap(decrypt_client_info(fn, ctx, base, peb)) ? 0 : -1;
}

// ---- ALTE STEAM decrypts (0x6A6D4AEF) — als Referenz behalten ----
// mode: 0=~peb  1=peb  2=base  3=0  (0 is correct; others for probe only)
inline std::uint64_t decrypt_client_info_mode_OLD(ReadFn fn, void* ctx, std::uint64_t base, std::uint64_t peb, int mode)
{
    if (!base) return 0;
    const std::uint64_t mb = base;
    std::uint64_t rax = mb, rbx = mb, rcx = mb, rdx = mb, r9 = mb;
    rbx = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::client_info_enc);
    if (!rbx)
        return 0;
    r9 = base;
    rax = rbx;
    rax >>= 0x18;
    rcx = 0;
    rax ^= rbx;
    rcx = _rotl64(rcx, 0x10);
    rcx ^= rd<std::uint64_t>(fn, ctx, base + decrypt_rva::client_info_key);
    rbx = rax;
    rbx >>= 0x30;
    rcx = ~rcx;
    rbx ^= rax;
    rax = 0x233F5F4AE79533B1ull;
    rbx *= rax;
    rax = 0x4FF2ED27F19D575Dull;
    if (mode == 0) rdx = ~peb;
    else if (mode == 1) rdx = peb;
    else if (mode == 2) rdx = base;
    else rdx = 0;
    rbx -= rdx;
    rbx += rax;
    rbx ^= r9;
    // Multiplier table: *(~key + 0x19) — must be readable
    const std::uint64_t mul = rd<std::uint64_t>(fn, ctx, rcx + 0x19);
    if (!mul) return 0;
    rbx *= mul;
    return rbx;
}

inline std::uint64_t decrypt_client_info_OLD(ReadFn fn, void* ctx, std::uint64_t base, std::uint64_t peb)
{
    if (!peb) return 0;
    {
        const std::uint64_t p = decrypt_client_info_mode_OLD(fn, ctx, base, peb, 0);
        if (is_heap(p)) return p;
    }
    for (int mode = 1; mode < 4; ++mode) {
        const std::uint64_t p = decrypt_client_info_mode_OLD(fn, ctx, base, peb, mode);
        if (is_heap(p)) return p;
    }
    return 0;
}

inline int probe_client_info_mode_OLD(ReadFn fn, void* ctx, std::uint64_t base, std::uint64_t peb)
{
    for (int mode = 0; mode < 4; ++mode) {
        if (is_heap(decrypt_client_info_mode_OLD(fn, ctx, base, peb, mode)))
            return mode;
    }
    return -1;
}


inline std::uint64_t decrypt_client_base_OLD(ReadFn fn, void* ctx, std::uint64_t base, std::uint64_t peb, std::uint64_t client_info)
{
    const std::uint64_t mb = base;
    std::uint64_t rax = mb, rbx = mb, rcx = mb, rdx = mb, rdi = mb, rsi = mb, r8 = mb, r9 = mb, r10 = mb, r11 = mb, r12 = mb, r13 = mb, r14 = mb, r15 = mb;
    r8 = rd<std::uint64_t>(fn, ctx, client_info + decrypt_rva::client_base_enc);
    if(!r8)
        return r8;
    rbx = peb;         //mov rbx, gs:[rax]
    rax = rbx;         //mov rax, rbx
    rax <<= 0x23;         //shl rax, 0x23
    rax = _byteswap_uint64(rax);         //bswap rax
    rax &= 0xF;
    switch(rax) {
    case 0:
    {
        r10 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::client_base_key);         //mov r10, [0x0000000009D35834]
        rax = base;         //lea rax, [0xFFFFFFFFFC405EDA]
        r8 -= rax;         //sub r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x1E;         //shr rax, 0x1E
        rax ^= r8;         //xor rax, r8
        r8 = rax;         //mov r8, rax
        r8 >>= 0x3C;         //shr r8, 0x3C
        r8 ^= rax;         //xor r8, rax
        rax = base;         //lea rax, [0xFFFFFFFFFC405CBE]
        r8 -= rax;         //sub r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x28;         //shr rax, 0x28
        r8 ^= rax;         //xor r8, rax
        rax = 0;         //and rax, 0xFFFFFFFFC0000000
        rax = _rotl64(rax, 0x10);         //rol rax, 0x10
        rax ^= r10;         //xor rax, r10
        rax = ~rax;         //not rax
        r8 *= rd<std::uint64_t>(fn, ctx, rax + 0x9);         //imul r8, [rax+0x09]
        rax = 0x9CC8E0420ADA280D;         //mov rax, 0x9CC8E0420ADA280D
        rax *= r8;         //imul rax, r8
        rax += rbx;         //add rax, rbx
        r8 = rax;         //mov r8, rax
        r8 >>= 0x11;         //shr r8, 0x11
        r8 ^= rax;         //xor r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x22;         //shr rax, 0x22
        r8 ^= rax;         //xor r8, rax
        return r8;
    }
    case 1:
    {
        r10 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::client_base_key);         //mov r10, [0x0000000009D3539D]
        r15 = base + 0x755F7BDD;         //lea r15, [0x00000000719FD7B8]
        rax = r8;         //mov rax, r8
        rax >>= 0x9;         //shr rax, 0x09
        rax ^= r8;         //xor rax, r8
        r8 = rax;         //mov r8, rax
        r8 >>= 0x12;         //shr r8, 0x12
        r8 ^= rax;         //xor r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x24;         //shr rax, 0x24
        r8 ^= rax;         //xor r8, rax
        r8 ^= rbx;         //xor r8, rbx
        rcx = 0;         //and rcx, 0xFFFFFFFFC0000000
        rcx = _rotl64(rcx, 0x10);         //rol rcx, 0x10
        rcx ^= r10;         //xor rcx, r10
        rcx = ~rcx;         //not rcx
        r8 *= rd<std::uint64_t>(fn, ctx, rcx + 0x9);         //imul r8, [rcx+0x09]
        rcx = base;         //lea rcx, [0xFFFFFFFFFC405841]
        rax = rbx;         //mov rax, rbx
        rax -= rcx;         //sub rax, rcx
        rax += 0xFFFFFFFF9F0CFAED;         //add rax, 0xFFFFFFFF9F0CFAED
        r8 += rax;         //add r8, rax
        rax = 0x40ED86BABDEA8F5B;         //mov rax, 0x40ED86BABDEA8F5B
        r8 *= rax;         //imul r8, rax
        rax = 0xA7798517B7F399EA;         //mov rax, 0xA7798517B7F399EA
        r8 ^= rax;         //xor r8, rax
        rax = r15;         //mov rax, r15
        rax = ~rax;         //not rax
        rax ^= rbx;         //xor rax, rbx
        r8 += rax;         //add r8, rax
        rax = 0x459093E765583ADB;         //mov rax, 0x459093E765583ADB
        r8 *= rax;         //imul r8, rax
        return r8;
    }
    case 2:
    {
        r10 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::client_base_key);         //mov r10, [0x0000000009D34F4F]
        r14 = base + 0xAC81;         //lea r14, [0xFFFFFFFFFC410413]
        rax = 0xE03443781C6DB26D;         //mov rax, 0xE03443781C6DB26D
        r8 *= rax;         //imul r8, rax
        rax = 0x26676A6627BAC50C;         //mov rax, 0x26676A6627BAC50C
        r8 -= rax;         //sub r8, rax
        rax = 0x541ECC7788F37ADE;         //mov rax, 0x541ECC7788F37ADE
        r8 += rax;         //add r8, rax
        r8 += r14;         //add r8, r14
        rax = base + 0x142;         //lea rax, [0xFFFFFFFFFC405492]
        rax = ~rax;         //not rax
        rcx = rbx;         //mov rcx, rbx
        rcx = ~rcx;         //not rcx
        rcx -= rbx;         //sub rcx, rbx
        rcx += rax;         //add rcx, rax
        r8 += rcx;         //add r8, rcx
        rax = r8;         //mov rax, r8
        rax >>= 0x15;         //shr rax, 0x15
        r8 ^= rax;         //xor r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x2A;         //shr rax, 0x2A
        r8 ^= rax;         //xor r8, rax
        rax = base;         //lea rax, [0xFFFFFFFFFC4052F1]
        r8 -= rax;         //sub r8, rax
        rax = 0;         //and rax, 0xFFFFFFFFC0000000
        rax = _rotl64(rax, 0x10);         //rol rax, 0x10
        rax ^= r10;         //xor rax, r10
        rax = ~rax;         //not rax
        r8 *= rd<std::uint64_t>(fn, ctx, rax + 0x9);         //imul r8, [rax+0x09]
        return r8;
    }
    case 3:
    {
        r10 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::client_base_key);         //mov r10, [0x0000000009D34A72]
        r13 = base + 0xF26D;         //lea r13, [0xFFFFFFFFFC414522]
        r8 ^= rbx;         //xor r8, rbx
        rcx = 0;         //and rcx, 0xFFFFFFFFC0000000
        rcx = _rotl64(rcx, 0x10);         //rol rcx, 0x10
        rcx ^= r10;         //xor rcx, r10
        rcx = ~rcx;         //not rcx
        r8 *= rd<std::uint64_t>(fn, ctx, rcx + 0x9);         //imul r8, [rcx+0x09]
        rax = 0x6C5618A3BE4C414;         //mov rax, 0x6C5618A3BE4C414
        r8 -= rax;         //sub r8, rax
        rax = 0xE98709096AD185CC;         //mov rax, 0xE98709096AD185CC
        r8 ^= rax;         //xor r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0xB;         //shr rax, 0x0B
        rax ^= r8;         //xor rax, r8
        r8 = base + 0x5ED318FB;         //lea r8, [0x000000005B136A8B]
        rcx = rax;         //mov rcx, rax
        r8 = ~r8;         //not r8
        r8 *= rbx;         //imul r8, rbx
        rcx >>= 0x16;         //shr rcx, 0x16
        rcx ^= rax;         //xor rcx, rax
        rax = rcx;         //mov rax, rcx
        rax >>= 0x2C;         //shr rax, 0x2C
        r8 ^= rax;         //xor r8, rax
        r8 ^= rcx;         //xor r8, rcx
        rax = 0x22A1571E2E749CB;         //mov rax, 0x22A1571E2E749CB
        r8 *= rax;         //imul r8, rax
        rax = rbx;         //mov rax, rbx
        rax *= r13;         //imul rax, r13
        r8 += rax;         //add r8, rax
        return r8;
    }
    case 4:
    {
        r10 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::client_base_key);         //mov r10, [0x0000000009D345F4]
        r15 = base + 0x72D0A311;         //lea r15, [0x000000006F10F143]
        rax = 0x54EE9012A77B3C0E;         //mov rax, 0x54EE9012A77B3C0E
        r8 ^= rax;         //xor r8, rax
        rax = base;         //lea rax, [0xFFFFFFFFFC4049E1]
        rax += 0x432D;         //add rax, 0x432D
        rax += rbx;         //add rax, rbx
        r8 += rax;         //add r8, rax
        rax = 0xBE6A84FFF3304C3D;         //mov rax, 0xBE6A84FFF3304C3D
        r8 *= rax;         //imul r8, rax
        rax = r8;         //mov rax, r8
        r8 >>= 0x12;         //shr r8, 0x12
        r8 ^= rax;         //xor r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x24;         //shr rax, 0x24
        rax ^= r8;         //xor rax, r8
        r8 = rax;         //mov r8, rax
        r8 >>= 0x7;         //shr r8, 0x07
        r8 ^= rax;         //xor r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0xE;         //shr rax, 0x0E
        r8 ^= rax;         //xor r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x1C;         //shr rax, 0x1C
        rax ^= r8;         //xor rax, r8
        r8 = rax;         //mov r8, rax
        r8 >>= 0x38;         //shr r8, 0x38
        r8 ^= rax;         //xor r8, rax
        rax = 0;         //and rax, 0xFFFFFFFFC0000000
        rax = _rotl64(rax, 0x10);         //rol rax, 0x10
        rax ^= r10;         //xor rax, r10
        rax = ~rax;         //not rax
        r8 *= rd<std::uint64_t>(fn, ctx, rax + 0x9);         //imul r8, [rax+0x09]
        rax = rbx;         //mov rax, rbx
        rax *= r15;         //imul rax, r15
        r8 -= rax;         //sub r8, rax
        rax = 0x598660DAA37ACC99;         //mov rax, 0x598660DAA37ACC99
        r8 ^= rax;         //xor r8, rax
        return r8;
    }
    case 5:
    {
        r10 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::client_base_key);         //mov r10, [0x0000000009D34159]
        rax = 0;         //and rax, 0xFFFFFFFFC0000000
        rax = _rotl64(rax, 0x10);         //rol rax, 0x10
        rax ^= r10;         //xor rax, r10
        rax = ~rax;         //not rax
        r8 *= rd<std::uint64_t>(fn, ctx, rax + 0x9);         //imul r8, [rax+0x09]
        rax = 0xC088FB236BE68165;         //mov rax, 0xC088FB236BE68165
        r8 *= rax;         //imul r8, rax
        rax = r8;         //mov rax, r8
        r8 >>= 0x5;         //shr r8, 0x05
        r8 ^= rax;         //xor r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0xA;         //shr rax, 0x0A
        rax ^= r8;         //xor rax, r8
        r8 = rax;         //mov r8, rax
        r8 >>= 0x14;         //shr r8, 0x14
        r8 ^= rax;         //xor r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x28;         //shr rax, 0x28
        r8 ^= rax;         //xor r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0xB;         //shr rax, 0x0B
        r8 ^= rax;         //xor r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x16;         //shr rax, 0x16
        r8 ^= rax;         //xor r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x2C;         //shr rax, 0x2C
        r8 ^= rax;         //xor r8, rax
        rax = 0xF87FD44152069748;         //mov rax, 0xF87FD44152069748
        r8 ^= rax;         //xor r8, rax
        rax = base;         //lea rax, [0xFFFFFFFFFC404676]
        rax += 0x1079;         //add rax, 0x1079
        rax += rbx;         //add rax, rbx
        r8 ^= rax;         //xor r8, rax
        rcx = base;         //lea rcx, [0xFFFFFFFFFC404857]
        rax = rbx;         //mov rax, rbx
        rax = ~rax;         //not rax
        rax -= rcx;         //sub rax, rcx
        rax += 0xFFFFFFFF968271AB;         //add rax, 0xFFFFFFFF968271AB
        r8 += rax;         //add r8, rax
        return r8;
    }
    case 6:
    {
        r10 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::client_base_key);         //mov r10, [0x0000000009D33CDB]
        r15 = base + 0x1EE2;         //lea r15, [0xFFFFFFFFFC406400]
        rax = 0;         //and rax, 0xFFFFFFFFC0000000
        rax = _rotl64(rax, 0x10);         //rol rax, 0x10
        rax ^= r10;         //xor rax, r10
        rax = ~rax;         //not rax
        r8 *= rd<std::uint64_t>(fn, ctx, rax + 0x9);         //imul r8, [rax+0x09]
        rcx = 0x30DABF93D6E4FB5;         //mov rcx, 0x30DABF93D6E4FB5
        r8 ^= rcx;         //xor r8, rcx
        rax = rbx;         //mov rax, rbx
        rax ^= r15;         //xor rax, r15
        r8 -= rax;         //sub r8, rax
        rax = 0xDB8B0AAFA542904;         //mov rax, 0xDB8B0AAFA542904
        r8 -= rbx;         //sub r8, rbx
        r8 -= rax;         //sub r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x22;         //shr rax, 0x22
        r8 ^= rax;         //xor r8, rax
        rax = 0xDF170407BBE28DB5;         //mov rax, 0xDF170407BBE28DB5
        r8 *= rax;         //imul r8, rax
        rax = r8;         //mov rax, r8
        r8 >>= 0x8;         //shr r8, 0x08
        r8 ^= rax;         //xor r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x10;         //shr rax, 0x10
        r8 ^= rax;         //xor r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x20;         //shr rax, 0x20
        r8 ^= rax;         //xor r8, rax
        return r8;
    }
    case 7:
    {
        r10 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::client_base_key);         //mov r10, [0x0000000009D3389A]
        r15 = base + 0xC177;         //lea r15, [0xFFFFFFFFFC410254]
        rax = 0;         //and rax, 0xFFFFFFFFC0000000
        rax = _rotl64(rax, 0x10);         //rol rax, 0x10
        rax ^= r10;         //xor rax, r10
        rax = ~rax;         //not rax
        r8 *= rd<std::uint64_t>(fn, ctx, rax + 0x9);         //imul r8, [rax+0x09]
        rax = 0x1C4A7DE2E2F8F68F;         //mov rax, 0x1C4A7DE2E2F8F68F
        rcx = 0x378CE09B287B2D41;         //mov rcx, 0x378CE09B287B2D41
        rcx ^= r8;         //xor rcx, r8
        rcx += rax;         //add rcx, rax
        r8 = rcx;         //mov r8, rcx
        r8 >>= 0x23;         //shr r8, 0x23
        r8 ^= rcx;         //xor r8, rcx
        rax = rbx + 0x1;         //lea rax, [rbx+0x01]
        rax *= r15;         //imul rax, r15
        rax += rbx;         //add rax, rbx
        r8 += rax;         //add r8, rax
        rax = 0xEBEA9B8B5714671D;         //mov rax, 0xEBEA9B8B5714671D
        r8 *= rax;         //imul r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0xE;         //shr rax, 0x0E
        rax ^= r8;         //xor rax, r8
        r8 = rax;         //mov r8, rax
        r8 >>= 0x1C;         //shr r8, 0x1C
        r8 ^= rax;         //xor r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x38;         //shr rax, 0x38
        r8 ^= rax;         //xor r8, rax
        return r8;
    }
    case 8:
    {
        r10 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::client_base_key);         //mov r10, [0x0000000009D33359]
        r13 = base + 0x553;         //lea r13, [0xFFFFFFFFFC4040EA]
        r15 = base + 0x88B9;         //lea r15, [0xFFFFFFFFFC40C43F]
        rax = base;         //lea rax, [0xFFFFFFFFFC4039B0]
        r8 ^= rax;         //xor r8, rax
        rax = 0x3169FBDB3B875224;         //mov rax, 0x3169FBDB3B875224
        r8 += rax;         //add r8, rax
        rax = r15;         //mov rax, r15
        rax = ~rax;         //not rax
        rax *= rbx;         //imul rax, rbx
        r8 ^= rax;         //xor r8, rax
        r8 ^= rbx;         //xor r8, rbx
        r8 ^= r13;         //xor r8, r13
        rax = r8;         //mov rax, r8
        rax >>= 0x13;         //shr rax, 0x13
        r8 ^= rax;         //xor r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x26;         //shr rax, 0x26
        r8 ^= rax;         //xor r8, rax
        rcx = 0;         //and rcx, 0xFFFFFFFFC0000000
        rcx = _rotl64(rcx, 0x10);         //rol rcx, 0x10
        rax = 0x49665D7F2AFA3F6B;         //mov rax, 0x49665D7F2AFA3F6B
        r8 *= rax;         //imul r8, rax
        rcx ^= r10;         //xor rcx, r10
        rax = base + 0x11D125F7;         //lea rax, [0x000000000E115EE0]
        rax = ~rax;         //not rax
        rcx = ~rcx;         //not rcx
        rax *= rbx;         //imul rax, rbx
        r8 += rax;         //add r8, rax
        r8 *= rd<std::uint64_t>(fn, ctx, rcx + 0x9);         //imul r8, [rcx+0x09]
        return r8;
    }
    case 9:
    {
        r9 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::client_base_key);         //mov r9, [0x0000000009D32F1C]
        r11 = base + 0x7C81;         //lea r11, [0xFFFFFFFFFC40B3E0]
        rax = rbx;         //mov rax, rbx
        rax *= r11;         //imul rax, r11
        r8 -= rax;         //sub r8, rax
        rax = base;         //lea rax, [0xFFFFFFFFFC403485]
        r8 -= rax;         //sub r8, rax
        rax = rbx;         //mov rax, rbx
        rax -= base;         //sub rax, [rsp+0x70] -- didn't find trace -> use base
        rax += 0xFFFFFFFFFFFF4D38;         //add rax, 0xFFFFFFFFFFFF4D38
        r8 += rax;         //add r8, rax
        rax = 0xB294869EA09D48AA;         //mov rax, 0xB294869EA09D48AA
        r8 ^= rax;         //xor r8, rax
        rax = 0xDA6A9700AB4D27FD;         //mov rax, 0xDA6A9700AB4D27FD
        r8 *= rax;         //imul r8, rax
        rax = 0;         //and rax, 0xFFFFFFFFC0000000
        rax = _rotl64(rax, 0x10);         //rol rax, 0x10
        rax ^= r9;         //xor rax, r9
        rax = ~rax;         //not rax
        r8 *= rd<std::uint64_t>(fn, ctx, rax + 0x9);         //imul r8, [rax+0x09]
        rax = 0x38632CDC13FD78A5;         //mov rax, 0x38632CDC13FD78A5
        r8 += rax;         //add r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x1D;         //shr rax, 0x1D
        rax ^= r8;         //xor rax, r8
        r8 = rax;         //mov r8, rax
        r8 >>= 0x3A;         //shr r8, 0x3A
        r8 ^= rax;         //xor r8, rax
        return r8;
    }
    case 10:
    {
        r10 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::client_base_key);         //mov r10, [0x0000000009D32A01]
        r8 += rbx;         //add r8, rbx
        rax = 0x36164EFD786890C1;         //mov rax, 0x36164EFD786890C1
        r8 *= rax;         //imul r8, rax
        rax = 0x6F993F33D7A49418;         //mov rax, 0x6F993F33D7A49418
        rax += r8;         //add rax, r8
        r8 = rax;         //mov r8, rax
        r8 >>= 0x8;         //shr r8, 0x08
        r8 ^= rax;         //xor r8, rax
        rcx = r8;         //mov rcx, r8
        rcx >>= 0x10;         //shr rcx, 0x10
        rcx ^= r8;         //xor rcx, r8
        rax = 0;         //and rax, 0xFFFFFFFFC0000000
        rax = _rotl64(rax, 0x10);         //rol rax, 0x10
        r8 = rcx;         //mov r8, rcx
        rax ^= r10;         //xor rax, r10
        r8 >>= 0x20;         //shr r8, 0x20
        r8 ^= rcx;         //xor r8, rcx
        rax = ~rax;         //not rax
        r8 *= rd<std::uint64_t>(fn, ctx, rax + 0x9);         //imul r8, [rax+0x09]
        rax = 0xE88B55E25B8B057C;         //mov rax, 0xE88B55E25B8B057C
        r8 ^= rax;         //xor r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x1A;         //shr rax, 0x1A
        rax ^= r8;         //xor rax, r8
        rcx = rax;         //mov rcx, rax
        rcx >>= 0x34;         //shr rcx, 0x34
        rcx ^= rax;         //xor rcx, rax
        rax = rcx;         //mov rax, rcx
        rax >>= 0x4;         //shr rax, 0x04
        rax ^= rcx;         //xor rax, rcx
        rcx = rax;         //mov rcx, rax
        rcx >>= 0x8;         //shr rcx, 0x08
        rcx ^= rax;         //xor rcx, rax
        r8 = rcx;         //mov r8, rcx
        r8 >>= 0x10;         //shr r8, 0x10
        r8 ^= rcx;         //xor r8, rcx
        rax = r8;         //mov rax, r8
        rax >>= 0x20;         //shr rax, 0x20
        r8 ^= rax;         //xor r8, rax
        return r8;
    }
    case 11:
    {
        r10 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::client_base_key);         //mov r10, [0x0000000009D325D4]
        rax = 0;         //and rax, 0xFFFFFFFFC0000000
        rax = _rotl64(rax, 0x10);         //rol rax, 0x10
        rax ^= r10;         //xor rax, r10
        rax = ~rax;         //not rax
        r8 *= rd<std::uint64_t>(fn, ctx, rax + 0x9);         //imul r8, [rax+0x09]
        rax = rbx;         //mov rax, rbx
        std::uint64_t RBP_0xFFFFFFFFFFFFFFB8;
        RBP_0xFFFFFFFFFFFFFFB8 = base + 0xA1FD;         //lea rax, [0xFFFFFFFFFC40D020]
        rax *= RBP_0xFFFFFFFFFFFFFFB8;         //imul rax, [rbp-0x48]
        r8 += rax;         //add r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x26;         //shr rax, 0x26
        r8 ^= rax;         //xor r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0xA;         //shr rax, 0x0A
        r8 ^= rax;         //xor r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x14;         //shr rax, 0x14
        rax ^= r8;         //xor rax, r8
        r8 = rax;         //mov r8, rax
        r8 >>= 0x28;         //shr r8, 0x28
        r8 ^= rax;         //xor r8, rax
        rax = 0xC6A8E21F37CF3675;         //mov rax, 0xC6A8E21F37CF3675
        r8 *= rax;         //imul r8, rax
        rax = base;         //lea rax, [0xFFFFFFFFFC402916]
        rax += rbx;         //add rax, rbx
        r8 -= rax;         //sub r8, rax
        rax = base;         //lea rax, [0xFFFFFFFFFC402A43]
        r8 ^= rax;         //xor r8, rax
        return r8;
    }
    case 12:
    {
        r9 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::client_base_key);         //mov r9, [0x0000000009D3209F]
        rax = 0x5D2901AC55739352;         //mov rax, 0x5D2901AC55739352
        r8 -= rax;         //sub r8, rax
        rax = 0;         //and rax, 0xFFFFFFFFC0000000
        rax = _rotl64(rax, 0x10);         //rol rax, 0x10
        rax ^= r9;         //xor rax, r9
        rax = ~rax;         //not rax
        r8 *= rd<std::uint64_t>(fn, ctx, rax + 0x9);         //imul r8, [rax+0x09]
        rax = base;         //lea rax, [0xFFFFFFFFFC402441]
        r8 += rax;         //add r8, rax
        rax = 0x156D71AB28FBFAFF;         //mov rax, 0x156D71AB28FBFAFF
        r8 *= rax;         //imul r8, rax
        rax = r8;         //mov rax, r8
        r8 >>= 0x27;         //shr r8, 0x27
        r8 ^= rax;         //xor r8, rax
        r8 -= rbx;         //sub r8, rbx
        rax = r8;         //mov rax, r8
        rax >>= 0x17;         //shr rax, 0x17
        r8 ^= rax;         //xor r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x2E;         //shr rax, 0x2E
        r8 ^= rax;         //xor r8, rax
        rax = base;         //lea rax, [0xFFFFFFFFFC4024C3]
        r8 ^= rax;         //xor r8, rax
        return r8;
    }
    case 13:
    {
        r11 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::client_base_key);         //mov r11, [0x0000000009D31B56]
        rax = r8;         //mov rax, r8
        rax >>= 0x1F;         //shr rax, 0x1F
        r8 ^= rax;         //xor r8, rax
        rcx = r8;         //mov rcx, r8
        rax = base;         //lea rax, [0xFFFFFFFFFC401FAF]
        rcx >>= 0x3E;         //shr rcx, 0x3E
        rcx ^= r8;         //xor rcx, r8
        rdx = 0;         //and rdx, 0xFFFFFFFFC0000000
        rdx = _rotl64(rdx, 0x10);         //rol rdx, 0x10
        r8 = rbx;         //mov r8, rbx
        r8 = ~r8;         //not r8
        rdx ^= r11;         //xor rdx, r11
        r8 += rcx;         //add r8, rcx
        rdx = ~rdx;         //not rdx
        r8 -= rax;         //sub r8, rax
        r8 -= 0x6929AFAC;         //sub r8, 0x6929AFAC
        r8 *= rd<std::uint64_t>(fn, ctx, rdx + 0x9);         //imul r8, [rdx+0x09]
        rax = r8;         //mov rax, r8
        rax >>= 0x18;         //shr rax, 0x18
        r8 ^= rax;         //xor r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x30;         //shr rax, 0x30
        r8 ^= rax;         //xor r8, rax
        rax = 0x69651B1AF033619B;         //mov rax, 0x69651B1AF033619B
        r8 += rbx;         //add r8, rbx
        r8 *= rax;         //imul r8, rax
        rax = 0x29BBD1B30DFD9417;         //mov rax, 0x29BBD1B30DFD9417
        r8 *= rax;         //imul r8, rax
        rax = 0xA7B8F15C4FABBB6C;         //mov rax, 0xA7B8F15C4FABBB6C
        r8 ^= rax;         //xor r8, rax
        return r8;
    }
    case 14:
    {
        r10 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::client_base_key);         //mov r10, [0x0000000009D316DA]
        r8 += rbx;         //add r8, rbx
        rax = base + 0x8D0;         //lea rax, [0xFFFFFFFFFC402661]
        rax -= rbx;         //sub rax, rbx
        r8 += rax;         //add r8, rax
        rax = 0xBC0AAA7E98B1663A;         //mov rax, 0xBC0AAA7E98B1663A
        r8 ^= rax;         //xor r8, rax
        rax = 0x54D1F9305B205B45;         //mov rax, 0x54D1F9305B205B45
        r8 *= rax;         //imul r8, rax
        rcx = r8;         //mov rcx, r8
        rcx >>= 0xA;         //shr rcx, 0x0A
        rcx ^= r8;         //xor rcx, r8
        rax = rcx;         //mov rax, rcx
        rax >>= 0x14;         //shr rax, 0x14
        rax ^= rcx;         //xor rax, rcx
        r8 = rax;         //mov r8, rax
        r8 >>= 0x28;         //shr r8, 0x28
        r8 ^= rax;         //xor r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x12;         //shr rax, 0x12
        rax ^= r8;         //xor rax, r8
        r8 = rax;         //mov r8, rax
        r8 >>= 0x24;         //shr r8, 0x24
        r8 ^= rax;         //xor r8, rax
        rax = 0xFFFFFFFFDE23E20A;         //mov rax, 0xFFFFFFFFDE23E20A
        rax -= rbx;         //sub rax, rbx
        rax -= base;         //sub rax, [rsp+0x70] -- didn't find trace -> use base
        r8 += rax;         //add r8, rax
        rax = 0;         //and rax, 0xFFFFFFFFC0000000
        rax = _rotl64(rax, 0x10);         //rol rax, 0x10
        rax ^= r10;         //xor rax, r10
        rax = ~rax;         //not rax
        r8 *= rd<std::uint64_t>(fn, ctx, rax + 0x9);         //imul r8, [rax+0x09]
        return r8;
    }
    case 15:
    {
        r10 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::client_base_key);         //mov r10, [0x0000000009D31256]
        r15 = base + 0x76BB;         //lea r15, [0xFFFFFFFFFC409154]
        rax = 0;         //and rax, 0xFFFFFFFFC0000000
        rax = _rotl64(rax, 0x10);         //rol rax, 0x10
        rax ^= r10;         //xor rax, r10
        rax = ~rax;         //not rax
        rax = rd<std::uint64_t>(fn, ctx, rax + 0x9);         //mov rax, [rax+0x09]
        std::uint64_t RBP_0xFFFFFFFFFFFFFFB0;
        RBP_0xFFFFFFFFFFFFFFB0 = 0x3A27415DA31CA989;         //mov rax, 0x3A27415DA31CA989
        rax *= RBP_0xFFFFFFFFFFFFFFB0;         //imul rax, [rbp-0x50]
        r8 *= rax;         //imul r8, rax
        rax = 0x6F6A3BE0CADE4A54;         //mov rax, 0x6F6A3BE0CADE4A54
        r8 -= rax;         //sub r8, rax
        r8 -= rbx;         //sub r8, rbx
        rcx = r8;         //mov rcx, r8
        rcx >>= 0x13;         //shr rcx, 0x13
        rcx ^= r8;         //xor rcx, r8
        r8 = rbx;         //mov r8, rbx
        r8 = ~r8;         //not r8
        rax = r15;         //mov rax, r15
        rax = ~rax;         //not rax
        r8 *= rax;         //imul r8, rax
        rax = rcx;         //mov rax, rcx
        rax >>= 0x26;         //shr rax, 0x26
        rax ^= rcx;         //xor rax, rcx
        r8 += rax;         //add r8, rax
        rax = r8;         //mov rax, r8
        rax >>= 0x28;         //shr rax, 0x28
        r8 ^= rax;         //xor r8, rax
        rax = 0x3224CE0A9BEB6A6E;         //mov rax, 0x3224CE0A9BEB6A6E
        r8 -= rax;         //sub r8, rax
        return r8;
    }
    }
    return 0;
}
 
inline std::uint64_t decrypt_bone_base_OLD(ReadFn fn, void* ctx, std::uint64_t base, std::uint64_t peb)
{
    const std::uint64_t mb = base;
    std::uint64_t rax = mb, rbx = mb, rcx = mb, rdx = mb, rdi = mb, rsi = mb, r8 = mb, r9 = mb, r10 = mb, r11 = mb, r12 = mb, r13 = mb, r14 = mb, r15 = mb;
    rdx = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::bone_enc);
    if(!rdx)
        return rdx;
    r8 = peb;         //mov r8, gs:[rax]
    rax = r8;         //mov rax, r8
    rax >>= 0x13;         //shr rax, 0x13
    rax &= 0xF;
    switch(rax) {
    case 0:
    {
        r9 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::bone_key);         //mov r9, [0x000000000638DE60]
        rax = base + 0x8C93;         //lea rax, [0xFFFFFFFFF8A671DC]
        rax -= r8;         //sub rax, r8
        rdx ^= rax;         //xor rdx, rax
        rax = rdx;         //mov rax, rdx
        rax >>= 0x15;         //shr rax, 0x15
        rax ^= rdx;         //xor rax, rdx
        rdx = rax;         //mov rdx, rax
        rdx >>= 0x2A;         //shr rdx, 0x2A
        rdx ^= rax;         //xor rdx, rax
        rdx += r8;         //add rdx, r8
        rax = 0;         //and rax, 0xFFFFFFFFC0000000
        rax = _rotl64(rax, 0x10);         //rol rax, 0x10
        rax ^= r9;         //xor rax, r9
        rax = ~rax;         //not rax
        rdx *= rd<std::uint64_t>(fn, ctx, rax + 0x17);         //imul rdx, [rax+0x17]
        rax = base;         //lea rax, [0xFFFFFFFFF8A5E22C]
        rdx ^= rax;         //xor rdx, rax
        rax = 0x860534C8C01FEA7B;         //mov rax, 0x860534C8C01FEA7B
        rdx *= rax;         //imul rdx, rax
        rax = 0xEE334BF3EC572D68;         //mov rax, 0xEE334BF3EC572D68
        rdx ^= rax;         //xor rdx, rax
        return rdx;
    }
    case 1:
    {
        // Steam 0x6A6D4AEF — previous body was a stub (return rdx). Live PEB hits this case.
        r10 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::bone_key);
        r15 = base + 0xDF5D;
        rax = 0;
        rax = _rotl64(rax, 0x10);
        rax ^= r10;
        rax = ~rax;
        rdx *= rd<std::uint64_t>(fn, ctx, rax + 0x17);
        rax = 0x8A4B98169395E686ull;
        rdx ^= rax;
        rax = 0xC3957EB9F84EC5AFull;
        rdx *= rax;
        rax = rdx;
        rax >>= 0xE;
        rax ^= rdx;
        rdx = rax;
        rdx >>= 0x1C;
        rdx ^= rax;
        rax = rdx;
        rax >>= 0x38;
        rdx ^= rax;
        rax = base + 0x31CB;
        rax -= r8;
        rdx += rax;
        rax = rdx;
        rax >>= 0xD;
        rax ^= rdx;
        rcx = rax;
        rcx >>= 0x1A;
        rcx ^= rax;
        rdx = rcx;
        rdx >>= 0x34;
        rdx ^= rcx;
        rax = r15;
        rax = ~rax;
        rdx ^= rax;
        rdx ^= r8;
        return rdx;
    }
    case 2:
    {
        r9 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::bone_key);         //mov r9, [0x000000000638D526]
        rax = 0;         //and rax, 0xFFFFFFFFC0000000
        rax = _rotl64(rax, 0x10);         //rol rax, 0x10
        rax ^= r9;         //xor rax, r9
        rax = ~rax;         //not rax
        rdx *= rd<std::uint64_t>(fn, ctx, rax + 0x17);         //imul rdx, [rax+0x17]
        rax = base + 0x47C2AE1B;         //lea rax, [0x00000000406889E9]
        rax = ~rax;         //not rax
        rax ^= r8;         //xor rax, r8
        rax += r8;         //add rax, r8
        rdx += rax;         //add rdx, rax
        rax = 0x94073D91C803188D;         //mov rax, 0x94073D91C803188D
        rdx ^= rax;         //xor rdx, rax
        rax = 0x2EEA8A0831CE333B;         //mov rax, 0x2EEA8A0831CE333B
        rdx *= rax;         //imul rdx, rax
        rdx += r8;         //add rdx, r8
        rax = rdx;         //mov rax, rdx
        rax >>= 0x13;         //shr rax, 0x13
        rdx ^= rax;         //xor rdx, rax
        rax = rdx;         //mov rax, rdx
        rax >>= 0x26;         //shr rax, 0x26
        rdx ^= rax;         //xor rdx, rax
        rax = 0xD4E2CCE5B7959CA0;         //mov rax, 0xD4E2CCE5B7959CA0
        rdx ^= rax;         //xor rdx, rax
        return rdx;
    }
    case 3:
    {
        r9 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::bone_key);
        r12 = base + 0x114B;
        rax = rdx;
        rax >>= 0x13;
        rax ^= rdx;
        rdx = rax;
        rdx >>= 0x26;
        rdx ^= rax;
        rax = rdx;
        rax >>= 0x24;
        rdx ^= rax;
        rax = 0x764F15DD269101D3ull;
        rdx *= rax;
        rax = 0x34E81942B113C230ull;
        rdx -= rax;
        rax = 0x13805FC46F4FC36Aull;
        rdx += rax;
        rax = r8;
        rax -= base;
        rax += 0xFFFFFFFFFFFF85F3ull;
        rdx += rax;
        rax = 0;
        rax = _rotl64(rax, 0x10);
        rax ^= r9;
        rax = ~rax;
        rdx *= rd<std::uint64_t>(fn, ctx, rax + 0x17);
        rdx ^= r12;
        rdx ^= r8;
        return rdx;
    }
    case 4:
    {
        r9 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::bone_key);
        rax = rdx;
        rax >>= 0x11;
        rdx ^= rax;
        rax = rdx;
        rax >>= 0x22;
        rdx ^= rax;
        rax = 0x2CFB6FB2F3BAD3Cull;
        rdx -= rax;
        rax = 0;
        rax = _rotl64(rax, 0x10);
        rax ^= r9;
        rax = ~rax;
        rdx *= rd<std::uint64_t>(fn, ctx, rax + 0x17);
        rax = 0xEED0F28134CE8447ull;
        rdx *= rax;
        rax = 0x52D4170A67BFFCB2ull;
        rdx ^= rax;
        rax = rdx + r8 * 1;
        rdx = rax;
        rdx >>= 0x16;
        rdx ^= rax;
        rax = rdx;
        rax >>= 0x2C;
        rdx ^= rax;
        rdx ^= r8;
        return rdx;
    }
    case 5:
    {
        r10 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::bone_key);
        r15 = base + 0x19B7DBCB;
        r12 = base + 0x654BDD13;
        rax = r12;
        rax = ~rax;
        ++rax;
        rdx += rax;
        rax = 0x4A2AFA53025C5181ull;
        rdx += r8;
        rdx *= rax;
        rax = rdx;
        rax >>= 0x28;
        rdx ^= rax;
        rax = r8 + r15 * 1;
        rcx = base + 0xA045;
        rcx += r8;
        rcx ^= rax;
        rdx ^= rcx;
        rax = 0x574A3A5B7408079Bull;
        rdx *= rax;
        rax = 0;
        rax = _rotl64(rax, 0x10);
        rax ^= r10;
        rax = ~rax;
        rdx *= rd<std::uint64_t>(fn, ctx, rax + 0x17);
        return rdx;
    }
    case 6:
    {
        r9 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::bone_key);         //mov r9, [0x000000000638C315]
        rax = 0;         //and rax, 0xFFFFFFFFC0000000
        rax = _rotl64(rax, 0x10);         //rol rax, 0x10
        rax ^= r9;         //xor rax, r9
        rax = ~rax;         //not rax
        rdx *= rd<std::uint64_t>(fn, ctx, rax + 0x17);         //imul rdx, [rax+0x17]
        rdx += r8;         //add rdx, r8
        rcx = base + 0x4951;         //lea rcx, [0xFFFFFFFFF8A610AE]
        rax = r8;         //mov rax, r8
        rax *= rcx;         //imul rax, rcx
        rdx += rax;         //add rdx, rax
        rax = r8 + rdx * 1;         //lea rax, [r8+rdx*1]
        r10 = base;         //lea r10, [0xFFFFFFFFF8A5C8BA]
        rcx = r10 + 0x1d37b933;         //lea rcx, [r10+0x1D37B933]
        rcx += rax;         //add rcx, rax
        rdx = rcx;         //mov rdx, rcx
        rdx >>= 0x9;         //shr rdx, 0x09
        rdx ^= rcx;         //xor rdx, rcx
        rax = rdx;         //mov rax, rdx
        rax >>= 0x12;         //shr rax, 0x12
        rax ^= rdx;         //xor rax, rdx
        rcx = rax;         //mov rcx, rax
        rcx >>= 0x24;         //shr rcx, 0x24
        rcx ^= rax;         //xor rcx, rax
        rax = 0x6C2A29044A40E4C7;         //mov rax, 0x6C2A29044A40E4C7
        rcx *= rax;         //imul rcx, rax
        rcx ^= r10;         //xor rcx, r10
        rax = rcx;         //mov rax, rcx
        rax >>= 0x3;         //shr rax, 0x03
        rax ^= rcx;         //xor rax, rcx
        rcx = rax;         //mov rcx, rax
        rcx >>= 0x6;         //shr rcx, 0x06
        rcx ^= rax;         //xor rcx, rax
        rax = rcx;         //mov rax, rcx
        rax >>= 0xC;         //shr rax, 0x0C
        rax ^= rcx;         //xor rax, rcx
        rdx = rax;         //mov rdx, rax
        rdx >>= 0x18;         //shr rdx, 0x18
        rdx ^= rax;         //xor rdx, rax
        rax = rdx;         //mov rax, rdx
        rax >>= 0x30;         //shr rax, 0x30
        rdx ^= rax;         //xor rdx, rax
        return rdx;
    }
    case 7:
    {
        r9 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::bone_key);         //mov r9, [0x000000000638BF07]
        rax = base;         //lea rax, [0xFFFFFFFFF8A5C51C]
        rdx += rax;         //add rdx, rax
        rax = 0x5F80490A38DB3901;         //mov rax, 0x5F80490A38DB3901
        rdx ^= rax;         //xor rdx, rax
        rax = 0x4EC9DC6A5902297D;         //mov rax, 0x4EC9DC6A5902297D
        rdx -= rax;         //sub rdx, rax
        rax = rdx;         //mov rax, rdx
        rax >>= 0x25;         //shr rax, 0x25
        rdx ^= rax;         //xor rdx, rax
        rcx = base + 0xCEFB;         //lea rcx, [0xFFFFFFFFF8A693A6]
        rax = r8;         //mov rax, r8
        rax ^= rcx;         //xor rax, rcx
        rdx += rax;         //add rdx, rax
        rax = 0x92B34BC27C367071;         //mov rax, 0x92B34BC27C367071
        rdx *= rax;         //imul rdx, rax
        rdx -= r8;         //sub rdx, r8
        rax = 0;         //and rax, 0xFFFFFFFFC0000000
        rax = _rotl64(rax, 0x10);         //rol rax, 0x10
        rax ^= r9;         //xor rax, r9
        rax = ~rax;         //not rax
        rdx *= rd<std::uint64_t>(fn, ctx, rax + 0x17);         //imul rdx, [rax+0x17]
        return rdx;
    }
    case 8:
    {
        r10 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::bone_key);
        r13 = base + 0x5723;
        r12 = base + 0xFAB2;
        rax = 0xE62DA6375F493113ull;
        rdx *= rax;
        rax = base;
        rdx -= rax;
        rax = 0;
        rax = _rotl64(rax, 0x10);
        rax ^= r10;
        rax = ~rax;
        rdx *= rd<std::uint64_t>(fn, ctx, rax + 0x17);
        rdx -= r8;
        rax = rdx;
        rax >>= 0xF;
        rdx ^= rax;
        rax = rdx;
        rax >>= 0x1E;
        rdx ^= rax;
        rax = rdx;
        rax >>= 0x3C;
        rdx ^= rax;
        rax = rdx;
        rax >>= 0x3;
        rax ^= rdx;
        rdx = rax;
        rdx >>= 0x6;
        rdx ^= rax;
        rax = rdx;
        rax >>= 0xC;
        rdx ^= rax;
        rax = rdx;
        rax >>= 0x18;
        rax ^= rdx;
        rdx = rax;
        rdx >>= 0x30;
        rdx ^= rax;
        rax = r8 + r12 * 1;
        rdx ^= rax;
        rdx ^= r13;
        rdx ^= r8;
        return rdx;
    }
    case 9:
    {
        r10 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::bone_key);         //mov r10, [0x000000000638B5AA]
        r11 = base + 0x429D;         //lea r11, [0xFFFFFFFFF8A5FFA3]
        r9 = base + 0xF1EC;         //lea r9, [0xFFFFFFFFF8A6AEEB]
        rax = 0;         //and rax, 0xFFFFFFFFC0000000
        rax = _rotl64(rax, 0x10);         //rol rax, 0x10
        rax ^= r10;         //xor rax, r10
        rax = ~rax;         //not rax
        rdx *= rd<std::uint64_t>(fn, ctx, rax + 0x17);         //imul rdx, [rax+0x17]
        rax = r8 + r9 * 1;         //lea rax, [r8+r9*1]
        rcx = r8 + r11 * 1;         //lea rcx, [r8+r11*1]
        rcx += rdx;         //add rcx, rdx
        rcx ^= rax;         //xor rcx, rax
        rax = base + 0x5304B0E6;         //lea rax, [0x000000004BAA6D41]
        rcx ^= rax;         //xor rcx, rax
        rcx ^= r8;         //xor rcx, r8
        rdx = rcx;         //mov rdx, rcx
        rdx >>= 0x22;         //shr rdx, 0x22
        rdx ^= rcx;         //xor rdx, rcx
        rax = 0xEE899EDDAF56550;         //mov rax, 0xEE899EDDAF56550
        rdx ^= rax;         //xor rdx, rax
        rax = rdx;         //mov rax, rdx
        rax >>= 0xE;         //shr rax, 0x0E
        rdx ^= rax;         //xor rdx, rax
        rax = rdx;         //mov rax, rdx
        rax >>= 0x1C;         //shr rax, 0x1C
        rdx ^= rax;         //xor rdx, rax
        rax = rdx;         //mov rax, rdx
        rax >>= 0x38;         //shr rax, 0x38
        rdx ^= rax;         //xor rdx, rax
        rax = 0x39D515C223A57391;         //mov rax, 0x39D515C223A57391
        rdx *= rax;         //imul rdx, rax
        return rdx;
    }
    case 10:
    {
        rax = rdx;         //mov rax, rdx
        rax >>= 0xF;         //shr rax, 0x0F
        rax ^= rdx;         //xor rax, rdx
        rdx = rax;         //mov rdx, rax
        rdx >>= 0x1E;         //shr rdx, 0x1E
        rdx ^= rax;         //xor rdx, rax
        rax = rdx;         //mov rax, rdx
        rax >>= 0x3C;         //shr rax, 0x3C
        rax ^= rdx;         //xor rax, rdx
        rdx = rax;         //mov rdx, rax
        rdx >>= 0x13;         //shr rdx, 0x13
        rdx ^= rax;         //xor rdx, rax
        rax = rdx;         //mov rax, rdx
        rax >>= 0x26;         //shr rax, 0x26
        rdx ^= rax;         //xor rdx, rax
        return rdx;
    }
    case 11:
    {
        r9 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::bone_key);         //mov r9, [0x000000000638ACBD]
        rax = rdx;         //mov rax, rdx
        rax >>= 0x22;         //shr rax, 0x22
        rdx ^= rax;         //xor rdx, rax
        rax = base + 0x67B591A2;         //lea rax, [0x00000000605B437B]
        rax = ~rax;         //not rax
        rax ^= r8;         //xor rax, r8
        rax += r8;         //add rax, r8
        rdx -= rax;         //sub rdx, rax
        rax = 0;         //and rax, 0xFFFFFFFFC0000000
        rax = _rotl64(rax, 0x10);         //rol rax, 0x10
        rax ^= r9;         //xor rax, r9
        rax = ~rax;         //not rax
        rdx *= rd<std::uint64_t>(fn, ctx, rax + 0x17);         //imul rdx, [rax+0x17]
        rdx ^= r8;         //xor rdx, r8
        rax = 0x112AEF7CBA9BEDF1;         //mov rax, 0x112AEF7CBA9BEDF1
        rdx *= rax;         //imul rdx, rax
        rax = 0x792205E77EAA6797;         //mov rax, 0x792205E77EAA6797
        rdx ^= rax;         //xor rdx, rax
        return rdx;
    }
    case 12:
    {
        r9 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::bone_key);         //mov r9, [0x000000000638A90C]
        rax = 0;         //and rax, 0xFFFFFFFFC0000000
        rax = _rotl64(rax, 0x10);         //rol rax, 0x10
        rax ^= r9;         //xor rax, r9
        rax = ~rax;         //not rax
        rdx *= rd<std::uint64_t>(fn, ctx, rax + 0x17);         //imul rdx, [rax+0x17]
        rax = 0x33BF00DD8A073650;         //mov rax, 0x33BF00DD8A073650
        rdx -= rax;         //sub rdx, rax
        rax = rdx;         //mov rax, rdx
        rax >>= 0xA;         //shr rax, 0x0A
        rdx ^= rax;         //xor rdx, rax
        rax = rdx;         //mov rax, rdx
        rax >>= 0x14;         //shr rax, 0x14
        rax ^= rdx;         //xor rax, rdx
        rdx = rax;         //mov rdx, rax
        rdx >>= 0x28;         //shr rdx, 0x28
        rdx ^= rax;         //xor rdx, rax
        rax = base;         //lea rax, [0xFFFFFFFFF8A5AE09]
        rdx ^= rax;         //xor rdx, rax
        rax = base + 0x70E4B3E1;         //lea rax, [0x00000000698A60D2]
        rax = ~rax;         //not rax
        rdx += rax;         //add rdx, rax
        rax = 0x37300D9E69A77B2F;         //mov rax, 0x37300D9E69A77B2F
        rdx *= rax;         //imul rdx, rax
        rdx -= r8;         //sub rdx, r8
        return rdx;
    }
    case 13:
    {
        r9 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::bone_key);         //mov r9, [0x000000000638A53C]
        rax = base + 0x666C9DA0;         //lea rax, [0x000000005F1248CC]
        rax ^= r8;         //xor rax, r8
        rdx -= rax;         //sub rdx, rax
        rax = 0x124569EA4125D98;         //mov rax, 0x124569EA4125D98
        rdx ^= rax;         //xor rdx, rax
        rax = rdx;         //mov rax, rdx
        rax >>= 0x5;         //shr rax, 0x05
        rax ^= rdx;         //xor rax, rdx
        rcx = rax;         //mov rcx, rax
        rcx >>= 0xA;         //shr rcx, 0x0A
        rcx ^= rax;         //xor rcx, rax
        rdx = rcx;         //mov rdx, rcx
        rdx >>= 0x14;         //shr rdx, 0x14
        rdx ^= rcx;         //xor rdx, rcx
        rax = rdx;         //mov rax, rdx
        rax >>= 0x28;         //shr rax, 0x28
        rax ^= rdx;         //xor rax, rdx
        rdx = rax;         //mov rdx, rax
        rdx >>= 0x1A;         //shr rdx, 0x1A
        rdx ^= rax;         //xor rdx, rax
        rax = rdx;         //mov rax, rdx
        rcx = 0;         //and rcx, 0xFFFFFFFFC0000000
        rax >>= 0x34;         //shr rax, 0x34
        rcx = _rotl64(rcx, 0x10);         //rol rcx, 0x10
        rdx ^= rax;         //xor rdx, rax
        rcx ^= r9;         //xor rcx, r9
        rcx = ~rcx;         //not rcx
        rdx *= rd<std::uint64_t>(fn, ctx, rcx + 0x17);         //imul rdx, [rcx+0x17]
        rdx ^= r8;         //xor rdx, r8
        rax = 0xD83F30F92C64DF4F;         //mov rax, 0xD83F30F92C64DF4F
        rdx ^= rax;         //xor rdx, rax
        rax = 0xB69AFD2628432A9D;         //mov rax, 0xB69AFD2628432A9D
        rdx *= rax;         //imul rdx, rax
        return rdx;
    }
    case 14:
    {
        r9 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::bone_key);         //mov r9, [0x000000000638A10A]
        r10 = base + 0xD03A;         //lea r10, [0xFFFFFFFFF8A678A0]
        rax = rdx;         //mov rax, rdx
        rax >>= 0x1B;         //shr rax, 0x1B
        rdx ^= rax;         //xor rdx, rax
        rax = rdx;         //mov rax, rdx
        rcx = 0;         //and rcx, 0xFFFFFFFFC0000000
        rax >>= 0x36;         //shr rax, 0x36
        rcx = _rotl64(rcx, 0x10);         //rol rcx, 0x10
        rdx ^= rax;         //xor rdx, rax
        rcx ^= r9;         //xor rcx, r9
        rcx = ~rcx;         //not rcx
        rdx *= rd<std::uint64_t>(fn, ctx, rcx + 0x17);         //imul rdx, [rcx+0x17]
        rax = 0xDC4274449EFE767B;         //mov rax, 0xDC4274449EFE767B
        rdx ^= rax;         //xor rdx, rax
        rax = rdx;         //mov rax, rdx
        rax >>= 0x6;         //shr rax, 0x06
        rax ^= rdx;         //xor rax, rdx
        rcx = rax;         //mov rcx, rax
        rcx >>= 0xC;         //shr rcx, 0x0C
        rcx ^= rax;         //xor rcx, rax
        rdx = rcx;         //mov rdx, rcx
        rdx >>= 0x18;         //shr rdx, 0x18
        rdx ^= rcx;         //xor rdx, rcx
        rax = rdx;         //mov rax, rdx
        rax >>= 0x30;         //shr rax, 0x30
        rdx ^= rax;         //xor rdx, rax
        rax = base + 0x5113;         //lea rax, [0xFFFFFFFFF8A5F6BD]
        rax ^= r8;         //xor rax, r8
        rdx -= rax;         //sub rdx, rax
        rax = 0x4480AA60A21867F9;         //mov rax, 0x4480AA60A21867F9
        rdx *= rax;         //imul rdx, rax
        rax = r8 + r10 * 1;         //lea rax, [r8+r10*1]
        rdx += rax;         //add rdx, rax
        return rdx;
    }
    case 15:
    {
        r10 = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::bone_key);
        r13 = base + 0x642A39AC;
        r12 = base + 0x6744783A;
        rdx += r8;
        rax = r8;
        rax = ~rax;
        rax ^= r13;
        rdx -= rax;
        rdx ^= r12;
        rdx ^= r8;
        rax = 0;
        rax = _rotl64(rax, 0x10);
        rax ^= r10;
        rax = ~rax;
        rdx *= rd<std::uint64_t>(fn, ctx, rax + 0x17);
        rax = 0x54750E0E4638841Aull;
        rdx += rax;
        rax = 0x17257FE07A931EB4ull;
        rdx ^= rax;
        rax = rdx;
        rax >>= 0x4;
        rdx ^= rax;
        rax = rdx;
        rax >>= 0x8;
        rdx ^= rax;
        rax = rdx;
        rax >>= 0x10;
        rdx ^= rax;
        rax = rdx;
        rax >>= 0x20;
        rdx ^= rax;
        rax = 0x7493CCED6314B08Bull;
        rdx *= rax;
        return rdx;
    }
    }
    return 0;
}
 
inline std::uint16_t get_bone_index(ReadFn fn, void* ctx, std::uint64_t base, std::uint32_t bone_index)
{
    const std::uint64_t mb = base;
    std::uint64_t rax = mb, rbx = mb, rcx = mb, rdx = mb, rdi = mb, rsi = mb, r8 = mb, r9 = mb, r10 = mb, r11 = mb, r12 = mb, r13 = mb, r14 = mb, r15 = mb;
    rbx = bone_index;
    rcx = rbx * 0x13C8;
    rax = 0xCB182C584BD5193;         //mov rax, 0xCB182C584BD5193
    r11 = base;         //lea r11, [0xFFFFFFFFFC4257C1]
    rax = _umul128(rax, rcx, (std::uint64_t*)&rdx);         //mul rcx
    rax = rcx;         //mov rax, rcx
    r10 = 0xD6FB75C08B670E5B;         //mov r10, 0xD6FB75C08B670E5B
    rax -= rdx;         //sub rax, rdx
    rax >>= 0x1;         //shr rax, 0x01
    rax += rdx;         //add rax, rdx
    rax >>= 0xC;         //shr rax, 0x0C
    rax = rax * 0x1E7D;         //imul rax, rax, 0x1E7D
    rcx -= rax;         //sub rcx, rax
    rax = 0x4078E2A8FCDA18EF;         //mov rax, 0x4078E2A8FCDA18EF
    r8 = rcx * 0x1E7D;         //imul r8, rcx, 0x1E7D
    rax = _umul128(rax, r8, (std::uint64_t*)&rdx);         //mul r8
    rdx >>= 0xB;         //shr rdx, 0x0B
    rax = rdx * 0x1FC4;         //imul rax, rdx, 0x1FC4
    r8 -= rax;         //sub r8, rax
    rax = 0xF0F0F0F0F0F0F0F1;         //mov rax, 0xF0F0F0F0F0F0F0F1
    rax = _umul128(rax, r8, (std::uint64_t*)&rdx);         //mul r8
    rax = 0x624DD2F1A9FBE77;         //mov rax, 0x624DD2F1A9FBE77
    rdx >>= 0x6;         //shr rdx, 0x06
    rcx = rdx * 0x44;         //imul rcx, rdx, 0x44
    rax = _umul128(rax, r8, (std::uint64_t*)&rdx);         //mul r8
    rax = r8;         //mov rax, r8
    rax -= rdx;         //sub rax, rdx
    rax >>= 0x1;         //shr rax, 0x01
    rax += rdx;         //add rax, rdx
    rax >>= 0x6;         //shr rax, 0x06
    rcx += rax;         //add rcx, rax
    rax = rcx * 0xFA;         //imul rax, rcx, 0xFA
    rcx = r8 * 0xFC;         //imul rcx, r8, 0xFC
    rcx -= rax;         //sub rcx, rax
    rax = rd<std::uint16_t>(fn, ctx, rcx + r11 * 1 + 0xC51BD00);         //movzx eax, word ptr [rcx+r11*1+0xC51BD00]
    r8 = rax * 0x13C8;         //imul r8, rax, 0x13C8
    rax = r10;         //mov rax, r10
    rax = _umul128(rax, r8, (std::uint64_t*)&rdx);         //mul r8
    rax = r10;         //mov rax, r10
    rdx >>= 0xD;         //shr rdx, 0x0D
    rcx = rdx * 0x261B;         //imul rcx, rdx, 0x261B
    r8 -= rcx;         //sub r8, rcx
    r9 = r8 * 0x2F75;         //imul r9, r8, 0x2F75
    rax = _umul128(rax, r9, (std::uint64_t*)&rdx);         //mul r9
    rdx >>= 0xD;         //shr rdx, 0x0D
    rax = rdx * 0x261B;         //imul rax, rdx, 0x261B
    r9 -= rax;         //sub r9, rax
    rax = 0x8FB823EE08FB823F;         //mov rax, 0x8FB823EE08FB823F
    rax = _umul128(rax, r9, (std::uint64_t*)&rdx);         //mul r9
    rax = 0x579D6EE340579D6F;         //mov rax, 0x579D6EE340579D6F
    rdx >>= 0x5;         //shr rdx, 0x05
    rcx = rdx * 0x39;         //imul rcx, rdx, 0x39
    rax = _umul128(rax, r9, (std::uint64_t*)&rdx);         //mul r9
    rdx >>= 0x6;         //shr rdx, 0x06
    rcx += rdx;         //add rcx, rdx
    rax = rcx * 0x176;         //imul rax, rcx, 0x176
    rcx = r9 * 0x178;         //imul rcx, r9, 0x178
    rcx -= rax;         //sub rcx, rax
    r14 = rd<std::uint16_t>(fn, ctx, rcx + r11 * 1 + 0xC51FF70);         //movsx r14d, word ptr [rcx+r11*1+0xC51FF70]
    return static_cast<std::uint16_t>(r14);
}

// Camera: DIREKT lesen, NICHT verschluesselt in MW4 (Dev bestaetigt)
inline Vec3 read_camera_pos(ReadFn fn, void* ctx, std::uint64_t cam_ptr)
{
    Vec3 p{};
    if (fn && cam_ptr) fn(ctx, cam_ptr + camera::pos, &p, sizeof(p));
    return p;
}
inline Vec2 read_camera_angles(ReadFn fn, void* ctx, std::uint64_t cam_ptr)
{
    Vec2 a{};
    if (fn && cam_ptr) fn(ctx, cam_ptr + camera::angles, &a, sizeof(a));
    return a;
}

// Local index: ZWEI Schritte — Zeiger lesen, dann int bei +0x470 (Dev)
inline int read_local_index(ReadFn fn, void* ctx, std::uint64_t client_info)
{
    if (!fn || !client_info) return -1;
    const auto ptr = rd<std::uint64_t>(fn, ctx, client_info + local::index);
    if (!is_heap(ptr)) return -1;
    return rd<std::int32_t>(fn, ctx, ptr + local::index_pos);
}

// Health: aus name_array Eintrag, NICHT aus Player-Struct (Dev)
inline int read_player_health(ReadFn fn, void* ctx, std::uint64_t base, int name_idx)
{
    if (!fn || !base || name_idx < 0) return 0;
    const auto na = rd<std::uint64_t>(fn, ctx, base + name_array::ptr);
    if (!is_heap(na)) return 0;
    const auto entry = na + static_cast<std::uint64_t>(name_idx) * name_array::size;
    const int hp = rd<std::int32_t>(fn, ctx, entry + name_array::entry_health);
    return (hp >= 0 && hp <= 250) ? hp : 0;
}

} // namespace cod
