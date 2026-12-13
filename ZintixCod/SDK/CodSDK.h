// Call of Duty (Warzone) SDK — CLEAN SLATE
// Alle Offsets auf 0 bis vom Dumper/Probe verifiziert.
// Build: wird vom Dumper gesetzt.
#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <intrin.h>
#include "DecryptEmulator.h"

namespace cod {

// ============================================================
// OFFSETS — alle 0 bis verifiziert
// ============================================================

struct globals {
    inline static constexpr uintptr_t timestamp             = 0x6B0296AE;
    inline static constexpr uintptr_t ref_def               =  0xC6968B8; // Dumper
    inline static constexpr uintptr_t name_array            =         0; // nicht gefunden
    inline static constexpr uintptr_t camera_base           =  0xC3D1CF0; // Dumper
    inline static constexpr uintptr_t game_mode             = 0x120B8138; // Dumper
    inline static constexpr uintptr_t weapon_definitions    =  0xC69DAA4; // Dumper
    inline static constexpr uintptr_t loot_ptr              =  0xE3C8600; // Dumper
    inline static constexpr uintptr_t distribute            =  0xDFEB838; // Dumper
    inline static constexpr uintptr_t lobby_data            =  0xD72C198; // Dumper
    inline static constexpr uintptr_t ms_compassSystemArray =         0; // nicht gefunden
};

struct decrypt_rva {
    inline static constexpr uintptr_t client_info_enc  = 0x11DC50F8; // Dumper PEB-Scanner
    inline static constexpr uintptr_t client_info_key  =         0;
    inline static constexpr uintptr_t client_base_enc  = 0x11DC5140; // Dumper PEB-Scanner
    inline static constexpr uintptr_t client_base_key  =         0;
    inline static constexpr uintptr_t bone_enc         = 0x11DC50F8; // gleich wie ci, prufen
    inline static constexpr uintptr_t bone_key         =         0;
    inline static constexpr uintptr_t stub_client_info =  0x94F6940; // Dumper PEB-Scanner
    inline static constexpr uintptr_t stub_client_base =  0x94F7730; // Dumper PEB-Scanner
    inline static constexpr uintptr_t stub_bone_base   =  0x94F6940; // gleich wie ci, prufen
};

struct camera {
    inline static constexpr uintptr_t base     = 0xC3D1CF0; // = globals::camera_base
    inline static constexpr uintptr_t pos      = 0x20C;
    inline static constexpr uintptr_t pos_enc  = 0x160;
    inline static constexpr uintptr_t pos_key  = 0x16C;
    inline static constexpr uintptr_t angles_a = 0x1E8;
    inline static constexpr uintptr_t angles_b = 0x200;
    inline static constexpr uintptr_t angles_c = 0x208;
};

struct local {
    inline static constexpr uintptr_t index               = 0;
    inline static constexpr uintptr_t index_pos           = 0x470;
    inline static constexpr uintptr_t visible_client_bits = 0;
    inline static constexpr uintptr_t recoil              = 0;
    inline static constexpr uintptr_t scoreboard          = 0;
    inline static constexpr uintptr_t scoreboard_size     = 0x80;
};

struct player {
    inline static constexpr uintptr_t size         = 0x2EE0; // Dumper: 7109 refs
    inline static constexpr uintptr_t valid        =      0; // Probe: nicht gefunden
    inline static constexpr uintptr_t pos          =  0x358; // Probe: 30/64 slots
    inline static constexpr uintptr_t pos_data     =   0xF8;
    inline static constexpr uintptr_t team         =      0; // Probe: nicht gefunden
    inline static constexpr uintptr_t stance       =      0;
    inline static constexpr uintptr_t weapon_index =      0;
    inline static constexpr uintptr_t weapon_obj   =      0;
    inline static constexpr uintptr_t usercmd      =      0;
    inline static constexpr uintptr_t health       =  0x52C; // Probe: 58/64 slots
};

struct bone {
    inline static constexpr uintptr_t base_pos = 0;
    inline static constexpr uintptr_t size     = 0x1D8; // Dumper: 1784 refs
    inline static constexpr uintptr_t offset   = 0xE0;
    inline static constexpr uintptr_t head     = 0x7;
    inline static constexpr uintptr_t neck     = 0x6;
    inline static constexpr uintptr_t chest    = 0x5;
    inline static constexpr uintptr_t pelvis   = 0x0;
};

struct entity {
    inline static constexpr uintptr_t predictedPlayerEntity = 0;
    inline static constexpr uintptr_t size                  = 0x7D0; // Dumper: 11234 refs
    inline static constexpr uintptr_t nextState_number      = 0x1D8;
    inline static constexpr uintptr_t nextState_eType       = 0x1E0;
    inline static constexpr uintptr_t local_pos             = 0x1FC;
    inline static constexpr uintptr_t local_valid           = 0x1F0;
    inline static constexpr uintptr_t local_size            = 0x648;
};

struct name_array {
    inline static constexpr uintptr_t ptr          = 0;
    inline static constexpr uintptr_t pos          = 0x3038;
    inline static constexpr uintptr_t size         = 0xD0; // Dumper: 684 refs
    inline static constexpr uintptr_t entry_name   = 0x10;
    inline static constexpr uintptr_t entry_health = 0x90;
    inline static constexpr uintptr_t entry_alive  = 0x78;
};

struct loot {
    inline static constexpr uintptr_t ptr          = 0;
    inline static constexpr uintptr_t size         = 0x890; // Dumper: 233 refs
    inline static constexpr uintptr_t pos          = 0x178;
    inline static constexpr uintptr_t valid1       = 0x878;
    inline static constexpr uintptr_t valid2       = 0x888;
    inline static constexpr uintptr_t valid_supply = 0x849;
};

struct lobby {
    inline static constexpr uintptr_t data                    = 0;
    inline static constexpr uintptr_t Party_GetMemberPlatform = 0;
    inline static constexpr uintptr_t members                 = 0x20E8;
    inline static constexpr uintptr_t member_size             = 0x160;
    inline static constexpr uintptr_t platform_offset         = 0x15C;
    inline static constexpr uintptr_t getName                 = 0;
};

struct compass {
    inline static constexpr uintptr_t ms_compassSystemArray = 0;
    inline static constexpr uintptr_t CG_CompassFullToWorld = 0;
    inline static constexpr uintptr_t mapWorldSize          = 0x1088FC;
    inline static constexpr uintptr_t mapUpperLeft          = 0x1D1204;
    inline static constexpr uintptr_t north                 = 0x1C2AC8;
    inline static constexpr uintptr_t GetMapSizeData        = 0;
    inline static constexpr uintptr_t currentZoomLevel      = 0xADE0;
    inline static constexpr uintptr_t tacmapMapCenter       = 0x1C70;
    inline static constexpr uintptr_t Minimap_Render        = 0;
    inline static constexpr uintptr_t GetCommonParams       = 0;
};

struct code {
    inline static constexpr uintptr_t GetBonePosition               = 0;
    inline static constexpr uintptr_t GetBoneIndex                  = 0;
    inline static constexpr uintptr_t CG_Entity_GetPlayerViewOrigin = 0;
    inline static constexpr uintptr_t SightTrace                    = 0;
    inline static constexpr uintptr_t ThirdPerson                   = 0;
    inline static constexpr uintptr_t CL_IsPlayerTalking            = 0;
    inline static constexpr uintptr_t BG_GetWeaponClass             = 0;
    inline static constexpr uintptr_t UI_SafeTranslateString        = 0;
    inline static constexpr uintptr_t CG_GetEntityPose_Math         = 0;
    inline static constexpr uintptr_t g_SnapshotQueue               = 0;
    inline static constexpr uintptr_t ClientActive                  = 0;
    inline static constexpr uintptr_t PlayerValid                   = 0;
    inline static constexpr uintptr_t Scoreboard                    = 0;
};

// ============================================================
// TYPEN + HELPERS
// ============================================================

struct Vec2 { float x, y; };
struct Vec3 { float x, y, z; };
struct Key3 { std::int32_t ref0, ref1, ref2; };
struct RefDef {
    std::int32_t x, y, width, height;
    Vec2 fov;
    char pad1[8];
    char pad2[4];
    Vec3 axis[3];
};

using ReadFn = bool(*)(void* ctx, std::uint64_t addr, void* dst, std::size_t size);
template <typename T>
inline T rd(ReadFn fn, void* ctx, std::uint64_t a) {
    T v{};
    if (fn && a) fn(ctx, a, &v, sizeof(T));
    return v;
}
inline bool is_heap(std::uint64_t p) {
    return p > 0x10000 && p < 0x7FFFFFFFFFFFull;
}

inline std::uint64_t get_refdef_ptr(ReadFn fn, void* ctx, std::uint64_t base) {
    if (!globals::ref_def) return 0;
    auto enc = rd<std::uint32_t>(fn, ctx, base + globals::ref_def);
    auto key = rd<std::uint32_t>(fn, ctx, base + globals::ref_def + 4);
    auto p = rd<std::uint64_t>(fn, ctx, base + globals::ref_def + 16);
    if (!p) return 0;
    return p ^ ((std::uint64_t)(enc ^ key) | ((std::uint64_t)(enc ^ key) << 32));
}

// ============================================================
// DECRYPT — via Emulator (fuehrt Game-Stubs direkt via DMA aus)
// ============================================================

inline std::uint64_t decrypt_client_info(ReadFn fn, void* ctx, std::uint64_t base, std::uint64_t peb)
{
    if (!decrypt_rva::stub_client_info || !decrypt_rva::client_info_enc) return 0;
    std::uint64_t enc = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::client_info_enc);
    printf("[EMU-DBG] ci: base=0x%llX enc_rva=0x%llX enc_val=0x%llX stub=0x%llX peb=0x%llX\n",
        (unsigned long long)base, (unsigned long long)decrypt_rva::client_info_enc,
        (unsigned long long)enc, (unsigned long long)decrypt_rva::stub_client_info,
        (unsigned long long)peb);
    if (!enc) return 0;
    emu::DecryptEmulator e(fn, ctx, base, peb, true);
    auto r = e.run_decrypt(decrypt_rva::stub_client_info, enc);
    printf("[EMU-DBG] ci: result=0x%llX insns=%d\n", (unsigned long long)r, e.get_insn_count());
    return r;
}

inline std::uint64_t decrypt_client_base(ReadFn fn, void* ctx, std::uint64_t base, std::uint64_t peb, std::uint64_t client_info)
{
    if (!decrypt_rva::stub_client_base || !decrypt_rva::client_base_enc || !client_info) return 0;
    emu::DecryptEmulator e(fn, ctx, base, peb);
    std::uint64_t enc = rd<std::uint64_t>(fn, ctx, client_info + decrypt_rva::client_base_enc);
    if (!enc) return 0;
    return e.run_decrypt(decrypt_rva::stub_client_base, enc);
}

inline std::uint64_t decrypt_bone_base(ReadFn fn, void* ctx, std::uint64_t base, std::uint64_t peb)
{
    if (!decrypt_rva::stub_bone_base || !decrypt_rva::bone_enc) return 0;
    emu::DecryptEmulator e(fn, ctx, base, peb);
    std::uint64_t enc = rd<std::uint64_t>(fn, ctx, base + decrypt_rva::bone_enc);
    if (!enc) return 0;
    return e.run_decrypt(decrypt_rva::stub_bone_base, enc);
}

inline int probe_client_info_mode(ReadFn fn, void* ctx, std::uint64_t base, std::uint64_t peb)
{
    return is_heap(decrypt_client_info(fn, ctx, base, peb)) ? 0 : -1;
}

// Camera origin decrypt (Key3-style per-float XOR)
inline Vec3 decrypt_camera_origin(ReadFn fn, void* ctx, std::uint64_t camera_base)
{
    Vec3 origin{};
    if (!fn || !camera_base) return origin;
    std::uint32_t enc[3]{};
    if (!fn(ctx, camera_base + camera::pos_enc, enc, sizeof(enc)))
        return origin;
    const std::uint32_t key = rd<std::uint32_t>(fn, ctx, camera_base + camera::pos_key);
    float* c = &origin.x;
    for (int j = 0; j < 3; ++j) {
        const std::uint32_t t = static_cast<std::uint32_t>(
            camera_base + camera::pos_enc + 4u * static_cast<std::uint32_t>(j)) ^ key;
        const std::uint32_t d = enc[j] ^ (t * (t + 2u));
        std::memcpy(&c[j], &d, sizeof(float));
    }
    return origin;
}

} // namespace cod
