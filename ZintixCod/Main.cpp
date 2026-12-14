// Zintix COD: ESP + Aimbot mit DMA-Thread.
// DMA-Thread: liest Spieler, Camera, Health, Names im Hintergrund.
// Render-Thread: zeichnet ESP + Aimbot aus Snapshot (keine DMA-Reads).
#include <Windows.h>
#include <dwmapi.h>
#include <d3d11.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <string>
#include <thread>
#include <atomic>
#include <csignal>
#include <cstdlib>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "vmm.lib")
#pragma comment(lib, "leechcore.lib")
#pragma comment(lib, "FTD3XX.lib")

// Globaler Crash-Handler: zeigt MessageBox statt leise zu schliessen
static LONG WINAPI CrashHandler(EXCEPTION_POINTERS* ep) {
    char msg[256];
    snprintf(msg, sizeof(msg),
        "ZINTIX ist abgestuerzt.\n\nCode: 0x%08X\nAdresse: 0x%llX\n\nBitte melde das im Support.",
        ep->ExceptionRecord->ExceptionCode,
        (unsigned long long)ep->ExceptionRecord->ExceptionAddress);
    MessageBoxA(nullptr, msg, "ZINTIX Crash", MB_OK | MB_ICONERROR | MB_TOPMOST);
    return EXCEPTION_EXECUTE_HANDLER;
}
// Fängt abort()/terminate() ab — VMMDLL kann intern abort() aufrufen
static void AbortHandler(int) {
    MessageBoxA(nullptr, "ZINTIX: abort() wurde aufgerufen.\nVermutlich VMMDLL/LeechCore Fehler.\n\nBitte melde das im Support.",
        "ZINTIX Crash (abort)", MB_OK | MB_ICONERROR | MB_TOPMOST);
    _exit(1);
}
static void TerminateHandler() {
    MessageBoxA(nullptr, "ZINTIX: terminate() wurde aufgerufen.\n\nBitte melde das im Support.",
        "ZINTIX Crash (terminate)", MB_OK | MB_ICONERROR | MB_TOPMOST);
    _exit(1);
}

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "vmmdll.h"
#include "SDK/CodSDK.h"
#include "SDK/Entities.h"
#include "ESP/EspMath.h"
#include "ESP/Renderer.h"
#include "ESP/OffsetSync.h"
#include "Input/MakcuSimple.h"
#include "ESP/AimDevice.h"
#include "Config/ConfigIO.h"
#include "Fonts/InterMediumData.h"
#include "Resources/DllExtractor.h"
#include "Config/LicenseCheck.h"
#include "Config/CloudConfig.h"
#include "UI/zintix_menu.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

// --- Globals ---
static VMM_HANDLE g_vmm = nullptr;
static DWORD g_pid = 0;
static std::uint64_t g_base = 0, g_peb = 0;
static HWND g_hwnd = nullptr;
static ID3D11Device* g_dev = nullptr;
static ID3D11DeviceContext* g_ctx = nullptr;
static IDXGISwapChain* g_swap = nullptr;
static ID3D11RenderTargetView* g_rtv = nullptr;
static bool g_menu = true;
static int g_screen_w = 1920, g_screen_h = 1080;
static std::atomic<bool> g_running{true};

static bool dma_read(void* c, std::uint64_t addr, void* dst, std::size_t size)
{
    (void)c;
    if (!g_vmm || !dst || !size || addr < 0x10000 || addr > 0x7FFFFFFFFFFFull) return false;
    DWORD n = 0;
    return VMMDLL_MemReadEx(g_vmm, g_pid, addr, (PBYTE)dst, (DWORD)size, &n, VMMDLL_FLAG_NOCACHE) && n == size;
}

// ===== Snapshot =====
struct PlayerSnap {
    bool valid;
    int team;
    cod::Vec3 pos;
    cod::Vec3 head_pos;
    float dist;
    int health;
    char name[37];
    // Bones (vorberechnet im DMA-Thread)
    // 0-6: spine (pelvis,tummy,mid,chest,neck,head,helmet)
    // 7-9: left arm (shoulder,elbow,wrist)
    // 10-12: right arm (shoulder,elbow,wrist)
    // 13-15: left leg (hip,knee,ankle)
    // 16-18: right leg (hip,knee,ankle)
    static constexpr int BONE_COUNT = 19;
    cod::Vec3 bones[BONE_COUNT];
    bool has_bones;
};

struct WorldItem {
    cod::Vec3 pos;
    float dist;
    uint16_t item_id;
    uint8_t type; // 0=loot, 1=buy station, 2=vehicle, 3=supply, 4=contract, 5=trap
    char label[16];
};

struct FrameSnap {
    PlayerSnap players[cod::kMaxSlots];
    int player_count;
    // World ESP cache
    static constexpr int MAX_WORLD = 256;
    WorldItem world[MAX_WORLD];
    int world_count;
    // Camera
    cod::RefDef refdef;
    cod::Vec3 cam_pos;
    float cam_yaw;
    int local_idx, local_team;
    bool valid;
};

static FrameSnap g_snap[2]{};
static std::atomic<int> g_front{0};

// --- Stale-Tracker: erkennt tote/eingefrorene Spieler ---
struct StaleTracker {
    cod::Vec3 last_pos{};
    int stale_count = 0; // wie viele Zyklen die Position gleich war
    bool is_stale() const { return stale_count > 5; }
    void update(const cod::Vec3& pos) {
        float dx = pos.x - last_pos.x, dy = pos.y - last_pos.y, dz = pos.z - last_pos.z;
        if (dx*dx + dy*dy + dz*dz < 1.0f) { // weniger als 1 Unit Bewegung
            stale_count++;
        } else {
            stale_count = 0;
        }
        last_pos = pos;
    }
    void reset() { stale_count = 0; last_pos = {}; }
};
static StaleTracker g_stale[cod::kMaxSlots]{};

// --- Interpolation: smooth ESP positions between DMA frames ---
struct LerpPlayer {
    cod::Vec3 pos{}, head_pos{};
    cod::Vec3 bones[PlayerSnap::BONE_COUNT]{};
    bool active = false;
};
static LerpPlayer g_lerp[cod::kMaxSlots]{};

inline cod::Vec3 vec_lerp(const cod::Vec3& a, const cod::Vec3& b, float t) {
    return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t };
}

// Aktualisiert die Lerp-States Richtung aktueller Snap-Positionen
// t = 0.3-0.5 pro Render-Frame ergibt smooth movement
static void update_lerp(const FrameSnap& snap, float t) {
    for (int i = 0; i < cod::kMaxSlots; ++i) {
        const auto& pl = snap.players[i];
        auto& lp = g_lerp[i];
        if (!pl.valid) { lp.active = false; continue; }
        if (!lp.active) {
            // Erster Frame: direkt auf Position setzen (kein Lerp von 0,0,0)
            lp.pos = pl.pos;
            lp.head_pos = pl.head_pos;
            for (int b = 0; b < PlayerSnap::BONE_COUNT; ++b) lp.bones[b] = pl.bones[b];
            lp.active = true;
        } else {
            lp.pos = vec_lerp(lp.pos, pl.pos, t);
            lp.head_pos = vec_lerp(lp.head_pos, pl.head_pos, t);
            if (pl.has_bones) {
                for (int b = 0; b < PlayerSnap::BONE_COUNT; ++b)
                    lp.bones[b] = vec_lerp(lp.bones[b], pl.bones[b], t);
            }
        }
    }
}

// Distance-based alpha: 100% bis 70% der max-dist, dann linear fade auf 0%
inline float dist_alpha(float dist, float max_dist) {
    if (dist < max_dist * 0.7f) return 1.0f;
    return 1.0f - (dist - max_dist * 0.7f) / (max_dist * 0.3f);
}

inline ImU32 apply_alpha(ImU32 col, float a) {
    if (a >= 1.0f) return col;
    int alpha = (int)((float)((col >> 24) & 0xFF) * a);
    return (col & 0x00FFFFFF) | ((ImU32)(alpha < 0 ? 0 : (alpha > 255 ? 255 : alpha)) << 24);
}

// ===== DMA THREAD =====
// SEH-safe DMA read wrapper — fängt ALLE Crashes im DMA-Zyklus ab
static int __declspec(noinline) safe_dma_read(void* ctx, std::uint64_t addr, void* dst, std::size_t size)
{
    __try {
        return dma_read(ctx, addr, dst, size) ? 1 : 0;
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        memset(dst, 0, size);
        return 0;
    }
}

// Wrapper ReadFn die niemals crasht
static bool safe_read(void* ctx, std::uint64_t addr, void* dst, std::size_t size)
{
    return safe_dma_read(ctx, addr, dst, size) != 0;
}

// SEH-safe Scatter wrapper — VMMDLL_Scatter kann crashen bei ungültigen Adressen
static int __declspec(noinline) safe_scatter_execute(VMMDLL_SCATTER_HANDLE h)
{
    __try {
        VMMDLL_Scatter_ExecuteRead(h);
        return 1;
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        printf("[DMA] CRASH in Scatter_ExecuteRead (0x%08X)\n", GetExceptionCode());
        return 0;
    }
}

static void __declspec(noinline) safe_scatter_close(VMMDLL_SCATTER_HANDLE h)
{
    __try {
        VMMDLL_Scatter_CloseHandle(h);
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        printf("[DMA] CRASH in Scatter_Close (0x%08X)\n", GetExceptionCode());
    }
}

static VMMDLL_SCATTER_HANDLE __declspec(noinline) safe_scatter_init()
{
    __try {
        return VMMDLL_Scatter_Initialize(g_vmm, g_pid, VMMDLL_FLAG_NOCACHE);
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        printf("[DMA] CRASH in Scatter_Initialize (0x%08X)\n", GetExceptionCode());
        return nullptr;
    }
}

static void __declspec(noinline) safe_scatter_prep(VMMDLL_SCATTER_HANDLE h, uint64_t addr, DWORD sz, PBYTE dst)
{
    __try {
        VMMDLL_Scatter_PrepareEx(h, addr, sz, dst, nullptr);
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        // PrepareEx crashed — skip this entry silently
    }
}

// File-based DMA logger — global damit kein C++ Objekt in der Funktion
static FILE* g_dlog = nullptr;
static void DL(const char* s) {
    if (g_dlog) { fprintf(g_dlog, "%s\n", s); fflush(g_dlog); }
    printf("%s\n", s);
}

static void dma_thread_fn()
{
    printf("[DMA-Thread] Gestartet\n");
    fopen_s(&g_dlog, "zintix_dma.log", "w");
    DL("[DMA] loop start");
    DL("[DMA] declaring vars...");
    // name_index Probe: hier deklarieren damit Scatter1 drauf zugreifen kann
    static bool name_idx_probed = false;
    static uintptr_t name_idx_offset = cod::player::name_index;
    std::uint64_t ci = 0, cb = 0;
    DWORD last_decrypt = 0;
    int cycle = 0;
    DL("[DMA] entering while loop...");

    while (g_running) {
        if (cycle < 5) {
            char buf[64]; snprintf(buf, sizeof(buf), "[DMA] cycle %d start", cycle);
            DL(buf);
        }
        int back = 1 - g_front.load(std::memory_order_acquire);
        auto& snap = g_snap[back];
        snap.valid = false;
        DWORD now = GetTickCount();

        // Decrypt (alle 2s reicht — ci/cb ändern sich selten)
        if (now - last_decrypt > 2000 || !ci) {
            if (cycle < 5) DL("[DMA]  decrypt_client_info...");
            ci = cod::decrypt_client_info(safe_read, nullptr, g_base, g_peb);
            if (cod::is_heap(ci)) {
                if (cycle < 5) DL("[DMA]  decrypt_client_base...");
                cb = cod::decrypt_client_base(safe_read, nullptr, g_base, g_peb, ci);
            }
            last_decrypt = now;
            if (cycle < 5) { char b[80]; snprintf(b,sizeof(b),"[DMA]  ci=0x%llX cb=0x%llX",(unsigned long long)ci,(unsigned long long)cb); DL(b); }
        }
        if (!cod::is_heap(ci) || !cod::is_heap(cb)) { if(cycle<5) DL("[DMA]  ci/cb invalid, skip"); Sleep(10); ++cycle; continue; }
        if (cycle < 5) DL("[DMA]  refdef...");
        auto rp = cod::get_refdef_ptr(safe_read, nullptr, g_base);
        if (cod::is_heap(rp)) {
            auto rd = cod::rd<cod::RefDef>(safe_read, nullptr, rp);
            if (rd.width > 0 && rd.height > 0) snap.refdef = rd;
        }

        if (cycle < 5) DL("[DMA]  camera...");
        snap.cam_pos = {}; snap.cam_yaw = 0;
        auto camBase = cod::rd<std::uint64_t>(safe_read, nullptr, g_base + cod::camera::base);
        if (camBase != 0 && cod::is_heap(camBase)) {
            auto cam = cod::rd<cod::Vec3>(safe_read, nullptr, camBase + cod::camera::pos);
            if (cod::plausible_pos(cam)) snap.cam_pos = cam;
            snap.cam_yaw = cod::rd<cod::Vec2>(safe_read, nullptr, camBase + cod::camera::angles).y;
        }

        if (cycle < 5) DL("[DMA]  local...");
        snap.local_idx = cod::read_local_index(safe_read, nullptr, ci);
        snap.local_team = 0;
        if (snap.local_idx >= 0 && snap.local_idx < cod::kMaxSlots) {
            auto lp = cb + (std::uint64_t)snap.local_idx * cod::player::size;
            snap.local_team = cod::rd<std::uint8_t>(safe_read, nullptr, lp + cod::player::team);
            if (!cod::plausible_pos(snap.cam_pos)) {
                auto pp = cod::rd<std::uint64_t>(safe_read, nullptr, lp + cod::player::pos);
                if (cod::is_heap(pp)) {
                    auto pos = cod::rd<cod::Vec3>(safe_read, nullptr, pp + cod::player::pos_data);
                    if (cod::plausible_pos(pos)) { pos.z += 60.0f; snap.cam_pos = pos; }
                }
            }
        }

        // Bone base (decrypt)
        auto bone_base = cod::decrypt_bone_base(safe_read, nullptr, g_base, g_peb);

        if (cycle < 5) DL("[DMA]  bone+name...");
        auto na_base = cod::rd<std::uint64_t>(safe_read, nullptr, g_base + cod::name_array::ptr);

        if (cycle < 5) DL("[DMA]  scatter1...");
        // === Spieler (Scatter-Read: 2 Batches statt ~3000 einzelne Reads) ===
        snap.player_count = 0;

        // --- Phase 1: valid + team + pos_ptr fuer alle Slots in einem Scatter ---
        struct SlotData { uint8_t valid; uint8_t team; uint64_t pos_ptr; int32_t name_idx; };
        SlotData slots[cod::kMaxSlots] = {};

        auto scatter1 = safe_scatter_init();
        if (scatter1) {
            for (int i = 0; i < cod::kMaxSlots; ++i) {
                if (i == snap.local_idx) continue;
                auto pa = cb + (std::uint64_t)i * cod::player::size;
                safe_scatter_prep(scatter1, pa + cod::player::valid, 1, (PBYTE)&slots[i].valid);
                safe_scatter_prep(scatter1, pa + cod::player::team, 1, (PBYTE)&slots[i].team);
                safe_scatter_prep(scatter1, pa + cod::player::pos, 8, (PBYTE)&slots[i].pos_ptr);
                safe_scatter_prep(scatter1, pa + name_idx_offset, 4, (PBYTE)&slots[i].name_idx);
            }
            safe_scatter_execute(scatter1);
            safe_scatter_close(scatter1);
        }

        // --- name_index Offset-Probe: einmal beim Start den richtigen Offset suchen ---
        if (!name_idx_probed && cycle == 2) {
            // Suche im Player-Struct nach einem int32 im Bereich 0-200
            // Teste Offsets in der Nähe von 0x3038 und an bekannten Stellen
            static const uintptr_t probe_offsets[] = {
                0x3038, 0x3034, 0x303C, 0x3040, 0x3030, 0x3044, 0x3048, 0x302C,
                0x3050, 0x3058, 0x3060, 0x3020, 0x3028, 0x3068, 0x3070, 0x3078,
                0x3010, 0x3018, 0x3000, 0x2FF8, 0x2FF0, 0x3080, 0x3088, 0x3090,
                // Auch andere bekannte Positionen für name_index in verschiedenen COD-Builds:
                0x1B10, 0x1B14, 0x1B18, 0x1E10, 0x1E14, 0x26D0, 0x26D4,
            };
            int first_valid = -1;
            for (int s = 0; s < cod::kMaxSlots && first_valid < 0; ++s) {
                if (slots[s].valid && s != snap.local_idx) first_valid = s;
            }
            if (first_valid >= 0) {
                uint64_t pa = cb + (uint64_t)first_valid * cod::player::size;
                printf("[PROBE] Suche name_index Offset (Spieler %d bei 0x%llX)...\n", first_valid, (unsigned long long)pa);
                for (auto off : probe_offsets) {
                    int32_t val = 0;
                    safe_read(nullptr, pa + off, &val, 4);
                    if (val >= 0 && val < 200) {
                        printf("[PROBE]  0x%04X = %d  <-- gueltig!\n", (unsigned)off, val);
                        // Prüfe ob der Name im name_array an diesem Index lesbar ist
                        if (cod::is_heap(na_base)) {
                            auto ne = na_base + (uint64_t)val * cod::name_array::size;
                            char test_name[37] = {};
                            safe_read(nullptr, ne + cod::name_array::entry_name, test_name, 36);
                            test_name[36] = '\0';
                            bool has_text = false;
                            for (int c = 0; c < 36 && test_name[c]; ++c)
                                if (test_name[c] >= 'A' && test_name[c] <= 'z') { has_text = true; break; }
                            if (has_text) {
                                printf("[PROBE]  -> Name: '%s' — TREFFER!\n", test_name);
                                name_idx_offset = off;
                                name_idx_probed = true;
                                break;
                            } else {
                                printf("[PROBE]  -> Name leer bei idx %d\n", val);
                            }
                        }
                    }
                }
                if (!name_idx_probed) {
                    printf("[PROBE] Kein gueltiger name_index Offset gefunden, benutze Slot-Index\n");
                    name_idx_probed = true;
                }
            }
        }

        // --- Phase 2: pos + name + health + bones nur fuer gueltige Spieler ---
        struct ValidSlot { int idx; uint64_t pa; uint64_t pos_ptr; };
        ValidSlot valid_slots[cod::kMaxSlots];
        int valid_count = 0;

        int total_valid = 0, filtered_team = 0, filtered_pos = 0;
        for (int i = 0; i < cod::kMaxSlots; ++i) {
            snap.players[i].valid = false;
            if (!slots[i].valid) g_stale[i].reset(); // ungültige Slots resetten
            if (i == snap.local_idx) continue;
            if (!slots[i].valid) continue;
            total_valid++;
            if (slots[i].team == snap.local_team && slots[i].team != 0 && zx::b_ignore_team) { filtered_team++; continue; }
            if (!cod::is_heap(slots[i].pos_ptr)) { filtered_pos++; continue; }
            valid_slots[valid_count++] = { i, cb + (std::uint64_t)i * cod::player::size, slots[i].pos_ptr };
        }
        if (cycle < 5) {
            char fb[128]; snprintf(fb,sizeof(fb),"[DMA]  slots: total_valid=%d team_filtered=%d bad_pos=%d passed=%d local_team=%d",
                total_valid, filtered_team, filtered_pos, valid_count, snap.local_team);
            DL(fb);
        }

        // pos + health + name + bone_ptr in einem Scatter
        struct DetailData {
            cod::Vec3 pos;
            int32_t health;
            bool health_read; // true wenn health aus name_array gelesen wurde
            char name[37];
            uint64_t bone_mtx;
        };
        DetailData details[cod::kMaxSlots] = {};

        auto scatter2 = safe_scatter_init();
        if (scatter2) {
            for (int v = 0; v < valid_count; ++v) {
                auto& vs = valid_slots[v];
                int i = vs.idx;
                safe_scatter_prep(scatter2, vs.pos_ptr + cod::player::pos_data, 12, (PBYTE)&details[i].pos);
                // Name + Health aus name_array lesen
                if (cod::is_heap(na_base)) {
                    int idx = slots[i].name_idx;
                    if (idx < 0 || idx >= 200) idx = i; // Fallback: Slot-Index
                    auto ne = na_base + (uint64_t)idx * cod::name_array::size;
                    safe_scatter_prep(scatter2, ne + cod::name_array::entry_health, 4, (PBYTE)&details[i].health);
                    safe_scatter_prep(scatter2, ne + cod::name_array::entry_name, 36, (PBYTE)details[i].name);
                    details[i].health_read = true;
                }
                if (cod::is_heap(bone_base)) {
                    auto bp = bone_base + (uint64_t)i * cod::bone::size;
                    safe_scatter_prep(scatter2, bp + cod::bone::offset, 8, (PBYTE)&details[i].bone_mtx);
                }
            }
            safe_scatter_execute(scatter2);
            safe_scatter_close(scatter2);
        }

        // --- Phase 3: Bone-Positionen (braucht die mtx-Pointer aus Phase 2) ---
        struct BoneRaw { float x, y, z; };
        BoneRaw bone_raw[cod::kMaxSlots][PlayerSnap::BONE_COUNT] = {};
        static const uint32_t logical_bone_ids[PlayerSnap::BONE_COUNT] = {
            // 0-6: spine
            cod::bone::pelvis, cod::bone::tummy, cod::bone::mid,
            cod::bone::chest, cod::bone::neck, cod::bone::head, cod::bone::helmet,
            // 7-9: left arm
            cod::bone::left_shoulder, cod::bone::left_elbow, cod::bone::left_wrist,
            // 10-12: right arm
            cod::bone::right_shoulder, cod::bone::right_elbow, cod::bone::right_wrist,
            // 13-15: left leg
            cod::bone::left_hip, cod::bone::left_knee, cod::bone::left_ankle,
            // 16-18: right leg
            cod::bone::right_hip, cod::bone::right_knee, cod::bone::right_ankle,
        };

        // Bone-Indices: erst get_bone_index versuchen, dann Fallback auf direkte IDs
        static uint16_t resolved_bones[PlayerSnap::BONE_COUNT] = {};
        static bool bones_resolved = false;
        static int bone_attempts = 0;
        if (!bones_resolved && cod::is_heap(bone_base)) {
            if (bone_attempts < 5) {
                // Versuche verschlüsselte Indices aufzulösen
                bone_attempts++;
                bool all_ok = true;
                for (int b = 0; b < PlayerSnap::BONE_COUNT; ++b) {
                    resolved_bones[b] = cod::get_bone_index(safe_read, nullptr, g_base, logical_bone_ids[b]);
                    if (resolved_bones[b] == 0 && logical_bone_ids[b] != 0) all_ok = false;
                }
                if (all_ok) {
                    bones_resolved = true;
                    printf("[DMA] Bone-Indices resolved (encrypted, %d bones)\n", PlayerSnap::BONE_COUNT);
                }
            }
            if (!bones_resolved && bone_attempts >= 5) {
                // Fallback: direkte IDs benutzen (funktioniert bei vielen Builds)
                for (int b = 0; b < PlayerSnap::BONE_COUNT; ++b)
                    resolved_bones[b] = (uint16_t)logical_bone_ids[b];
                bones_resolved = true;
                printf("[DMA] Bone-Indices: Fallback auf direkte IDs (%d bones)\n", PlayerSnap::BONE_COUNT);
            }
        }

        auto scatter3 = safe_scatter_init();
        bool has_bone_scatter = false;
        if (scatter3) {
            for (int v = 0; v < valid_count; ++v) {
                int i = valid_slots[v].idx;
                auto mtx = details[i].bone_mtx;
                if (!cod::is_heap(mtx)) continue;
                for (int b = 0; b < PlayerSnap::BONE_COUNT; ++b) {
                    auto entry = mtx + (uint64_t)resolved_bones[b] * 0x20;
                    safe_scatter_prep(scatter3, entry + 0x0C, 4, (PBYTE)&bone_raw[i][b].x);
                    safe_scatter_prep(scatter3, entry + 0x1C, 4, (PBYTE)&bone_raw[i][b].y);
                    safe_scatter_prep(scatter3, entry + 0x2C, 4, (PBYTE)&bone_raw[i][b].z);
                    has_bone_scatter = true;
                }
            }
            if (has_bone_scatter) safe_scatter_execute(scatter3);
            safe_scatter_close(scatter3);
        }

        // --- Ergebnis zusammenbauen ---
        int dbg_bad_pos = 0, dbg_dead = 0, dbg_far = 0;
        for (int v = 0; v < valid_count; ++v) {
            int i = valid_slots[v].idx;
            auto& pl = snap.players[i];
            auto& d = details[i];
            if (cycle < 2 && v < 3) {
                char pb[160]; snprintf(pb,sizeof(pb),"[DMA]  raw[%d] pos=(%.1f,%.1f,%.1f) hp=%d hread=%d posptr=0x%llX",
                    i, d.pos.x, d.pos.y, d.pos.z, d.health, d.health_read?1:0, (unsigned long long)valid_slots[v].pos_ptr);
                DL(pb);
            }
            if (!cod::plausible_pos(d.pos)) { dbg_bad_pos++; continue; }
            // Stale-Check: Spieler deren Position eingefroren ist = tot
            g_stale[i].update(d.pos);
            if (g_stale[i].is_stale()) { dbg_dead++; continue; }
            float dist = cod::plausible_pos(snap.cam_pos) ? cod::dist_m(snap.cam_pos, d.pos) : 0;
            if (dist > (float)zx::i_espdist || dist < 1.0f) { dbg_far++; continue; }

            pl.valid = true;
            pl.team = slots[i].team;
            pl.pos = d.pos;
            pl.head_pos = { d.pos.x, d.pos.y, d.pos.z + 70.0f };
            pl.dist = dist;
            pl.health = (d.health > 0 && d.health <= 250) ? d.health : 150;

            d.name[36] = '\0';
            for (int c = 0; d.name[c]; ++c)
                if (d.name[c] < 32 || d.name[c] > 126) { d.name[c] = '\0'; break; }
            memcpy(pl.name, d.name, 37);

            if (cycle < 3 && snap.player_count < 3) {
                char pb[192]; snprintf(pb,sizeof(pb),"[DMA]  player[%d] dist=%.0f hp=%d name='%s' name_idx=%d health_read=%d",
                    i, dist, pl.health, pl.name, slots[i].name_idx, d.health_read?1:0);
                DL(pb);
            }

            // Bones
            pl.has_bones = false;
            if (cod::is_heap(d.bone_mtx)) {
                bool any = false;
                // Spine fallback fractions (indices 0-6)
                static const float spine_frac[] = { 0.0f, 0.15f, 0.3f, 0.5f, 0.7f, 0.9f, 1.0f };
                for (int b = 0; b < PlayerSnap::BONE_COUNT; ++b) {
                    auto& br = bone_raw[i][b];
                    if (std::fabs(br.x) < 200 && std::fabs(br.y) < 200 && std::fabs(br.z) < 200) {
                        pl.bones[b] = { d.pos.x + br.x, d.pos.y + br.y, d.pos.z + br.z };
                        any = true;
                    } else if (b < 7) {
                        pl.bones[b] = { d.pos.x, d.pos.y, d.pos.z + 70.0f * spine_frac[b] };
                    } else {
                        // Limb fallback: use nearest spine bone position
                        int spine_ref = (b <= 12) ? 4 : 0; // arms→neck, legs→pelvis
                        pl.bones[b] = pl.bones[spine_ref];
                    }
                }
                pl.has_bones = any;
                if (any) pl.head_pos = pl.bones[5];
            }

            ++snap.player_count;
        }

        // --- World ESP: nur alle 500ms refreshen (teuer: 6000+ reads) ---
        static DWORD last_world_read = 0;
        static WorldItem world_cache[FrameSnap::MAX_WORLD]{};
        static int world_cache_count = 0;
        const DWORD now_dma = GetTickCount();
        const bool world_refresh = (now_dma - last_world_read >= 500);

        if (world_refresh && zx::b_world && snap.valid) {
            last_world_read = now_dma;
            world_cache_count = 0;
            const cod::Vec3& worg = snap.cam_pos;
            const float max_wd = (float)zx::i_world_dist;

            // Loot-Array lesen (batch: gueltige Items sammeln, dann Positionen lesen)
            const uint64_t loot_base = cod::rd<uint64_t>(safe_read, nullptr, g_base + cod::loot::ptr);
            if (cod::is_heap(loot_base)) {
                for (int li = 0; li < 4096 && world_cache_count < FrameSnap::MAX_WORLD; ++li) {
                    const uint64_t entry = loot_base + (uint64_t)li * cod::loot::size;
                    const auto v1 = cod::rd<uint8_t>(safe_read, nullptr, entry + cod::loot::valid1);
                    const auto v2 = cod::rd<uint8_t>(safe_read, nullptr, entry + cod::loot::valid2);
                    if (!v1 && !v2) continue;
                    const auto pos = cod::rd<cod::Vec3>(safe_read, nullptr, entry + cod::loot::pos);
                    if (!cod::plausible_pos(pos)) continue;
                    const float dist = cod::dist_m(worg, pos);
                    if (dist > max_wd) continue;
                    const auto iid = cod::rd<uint16_t>(safe_read, nullptr, entry + 0x240);
                    auto& w = world_cache[world_cache_count];
                    w.pos = pos; w.dist = dist; w.item_id = iid; w.type = 0;
                    if (iid >= 100)      { strncpy(w.label, "Weapon", 15); if (!zx::b_w_weapons) continue; }
                    else if (iid >= 51 && iid <= 70)  { strncpy(w.label, "Ammo", 15);   if (!zx::b_w_ammo) continue; }
                    else if (iid >= 71 && iid <= 80)  { strncpy(w.label, "Cash", 15);   if (!zx::b_w_cash) continue; }
                    else if (iid >= 1 && iid <= 10)   { strncpy(w.label, "Plates", 15); if (!zx::b_w_plates) continue; }
                    else if (iid >= 11 && iid <= 15)  { strncpy(w.label, "Self-Rev", 15); if (!zx::b_w_selfrevive) continue; }
                    else if (iid >= 16 && iid <= 20)  { strncpy(w.label, "Gas Mask", 15); if (!zx::b_w_gasmask) continue; }
                    else if (iid >= 21 && iid <= 50)  { strncpy(w.label, "Killstreak", 15); if (!zx::b_w_killstreaks) continue; }
                    else { strncpy(w.label, "Loot", 15); if (!zx::b_w_crates) continue; }
                    ++world_cache_count;
                }
            }

            // Entities (buy stations, vehicles, contracts, traps)
            for (int ei = 0; ei < 2048 && world_cache_count < FrameSnap::MAX_WORLD; ++ei) {
                const uint64_t e = g_base + cod::entity::predictedPlayerEntity + (uint64_t)ei * cod::entity::size;
                const auto ev = cod::rd<uint8_t>(safe_read, nullptr, e + cod::entity::local_valid);
                if (!ev) continue;
                const auto et = cod::rd<uint16_t>(safe_read, nullptr, e + cod::entity::nextState_eType);
                uint8_t wt; const char* wl; bool wen;
                switch (et) {
                    case 4:  wt = 1; wl = "Buy Station"; wen = zx::b_w_buystation; break;
                    case 5:  wt = 2; wl = "Vehicle";     wen = zx::b_w_vehicles;    break;
                    case 12: wt = 4; wl = "Contract";    wen = zx::b_w_contracts;   break;
                    case 14: wt = 5; wl = "Trap";        wen = zx::b_w_traps;       break;
                    default: continue;
                }
                if (!wen) continue;
                const auto pos = cod::rd<cod::Vec3>(safe_read, nullptr, e + cod::entity::local_pos);
                if (!cod::plausible_pos(pos)) continue;
                const float dist = cod::dist_m(worg, pos);
                if (dist > max_wd) continue;
                auto& w = world_cache[world_cache_count];
                w.pos = pos; w.dist = dist; w.item_id = 0; w.type = wt;
                strncpy(w.label, wl, 15); w.label[15] = '\0';
                ++world_cache_count;
            }
        }
        // Immer: cache in snap kopieren (auch wenn kein refresh — dann letzten Stand behalten)
        snap.world_count = world_cache_count;
        if (world_cache_count > 0)
            memcpy(snap.world, world_cache, sizeof(WorldItem) * world_cache_count);

        if (cod::plausible_pos(snap.cam_pos) && snap.refdef.width > 0) snap.valid = true;
        if (cycle < 5) {
            char vb[200]; snprintf(vb,sizeof(vb),"[DMA]  valid=%d cam=(%.0f,%.0f,%.0f) refdef=%dx%d slots=%d players=%d (bad_pos=%d dead=%d far=%d)",
                snap.valid, snap.cam_pos.x, snap.cam_pos.y, snap.cam_pos.z,
                snap.refdef.width, snap.refdef.height, valid_count, snap.player_count, dbg_bad_pos, dbg_dead, dbg_far);
            DL(vb);
        }
        g_front.store(back, std::memory_order_release);
        if (cycle < 5) DL("[DMA]  cycle done");
        ++cycle;
        Sleep(1); // DMA-Thread pacing: verhindert 100% CPU, ~1ms reicht
    }
    if (g_dlog) fclose(g_dlog);
}

// ===== AIMBOT =====
static void do_aimbot(const FrameSnap& snap)
{
    if (!zx::b_aimbot || !snap.valid) return;

    int vk;
    switch (zx::i_aimkey) {
        case 0: vk = 0x02; break;
        case 1: vk = 0x01; break;
        case 2: vk = 0x05; break;
        case 3: vk = 0x06; break;
        case 4: vk = 0x10; break;
        default: vk = 0x02;
    }
    if (!(GetAsyncKeyState(vk) & 0x8000)) return;

    const float cx = (float)esp::g_overlay_w * 0.5f;
    const float cy = (float)esp::g_overlay_h * 0.5f;
    // FOV korrekt: aim_fov relativ zum Spiel-FOV
    const float screen_fov = (snap.refdef.fov.x > 0.01f) ? atanf(snap.refdef.fov.x) * 2.0f * 57.2957795f : 90.0f;
    const float fov_px = ((float)zx::i_aim_fov / screen_fov) * ((float)esp::g_overlay_w * 0.5f);

    // Bone-Index: 5=head, 4=neck, 3=chest, 0=pelvis
    int bone_snap_idx = 5; // head default
    if (zx::b_bones[1]) bone_snap_idx = 4; // neck
    else if (zx::b_bones[2]) bone_snap_idx = 3; // chest
    else if (zx::b_bones[3]) bone_snap_idx = 0; // pelvis

    float bone_z_fallback = 70.0f;
    if (bone_snap_idx == 4) bone_z_fallback = 63.0f;
    else if (bone_snap_idx == 3) bone_z_fallback = 49.0f;
    else if (bone_snap_idx == 0) bone_z_fallback = 28.0f;

    float best_d2c = 1e9f;
    float best_sx = 0, best_sy = 0;
    int best_idx = -1;

    for (int i = 0; i < cod::kMaxSlots; ++i) {
        const auto& pl = snap.players[i];
        if (!pl.valid) continue;

        // Echte Bone-Position wenn verfuegbar, sonst Fallback
        cod::Vec3 target = pl.has_bones ? pl.bones[bone_snap_idx]
            : cod::Vec3{ pl.pos.x, pl.pos.y, pl.pos.z + bone_z_fallback };
        esp::Vec2i sp{};
        if (!esp::w2s_cam(snap.refdef, snap.cam_pos, target, sp)) continue;

        float d2c = std::sqrt((sp.x - cx)*(sp.x - cx) + (sp.y - cy)*(sp.y - cy));
        if (d2c > fov_px || d2c >= best_d2c) continue;

        best_d2c = d2c;
        best_sx = sp.x;
        best_sy = sp.y;
        best_idx = i;
    }
    if (best_idx < 0) return;

    if (best_d2c > fov_px) return;

    // Reaktionszeit: warte bevor Aim startet
    auto& wp = zx::active_wp();
    static DWORD aim_start_time = 0;
    static int last_target = -1;
    if (best_idx != last_target) { aim_start_time = GetTickCount(); last_target = best_idx; }
    if (wp.reaction > 0 && (GetTickCount() - aim_start_time) < (DWORD)wp.reaction) return;

    float dx = best_sx - cx;
    float dy = best_sy - cy;

    float speed = (float)wp.speed * 0.01f;
    float smooth = (float)wp.smooth * 0.01f;
    float d = std::sqrt(dx*dx + dy*dy);
    float scale = speed / (1.0f + d * smooth * 0.05f);
    // Sensi-Faktor: skaliert Aimbot-Bewegung an Game-Sensitivitaet
    scale *= zx::f_sens_factor;
    dx *= scale;
    dy *= scale;

    if (std::fabs(dx) > 0.1f || std::fabs(dy) > 0.1f) {
        if (zx::i_aimdev != 4 && aim::send_move(dx, dy)) {
            // Gesendet ueber aim::send_move (KMBox/Makcu/Arduino/Controller)
        } else {
            // Fallback: SendInput
            INPUT inp{};
            inp.type = INPUT_MOUSE;
            inp.mi.dx = (LONG)dx;
            inp.mi.dy = (LONG)dy;
            inp.mi.dwFlags = MOUSEEVENTF_MOVE;
            SendInput(1, &inp, sizeof(INPUT));
        }
    }
}

LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (ImGui_ImplWin32_WndProcHandler(h, m, w, l)) return 0;
    if (m == WM_DESTROY) {
        // Log WARUM das Fenster zerstört wird
        FILE* wlog = nullptr; fopen_s(&wlog, "zintix_wndproc.log", "a");
        if (wlog) { fprintf(wlog, "WM_DESTROY received! hwnd=0x%llX\n", (unsigned long long)h); fflush(wlog); fclose(wlog); }
        printf("[WND] WM_DESTROY received!\n");
        PostQuitMessage(0); return 0;
    }
    if (m == WM_CLOSE) {
        // Jemand versucht das Fenster zu schließen — IGNORIEREN
        FILE* wlog = nullptr; fopen_s(&wlog, "zintix_wndproc.log", "a");
        if (wlog) { fprintf(wlog, "WM_CLOSE BLOCKED! hwnd=0x%llX\n", (unsigned long long)h); fflush(wlog); fclose(wlog); }
        printf("[WND] WM_CLOSE blocked!\n");
        return 0; // NICHT an DefWindowProc weiterleiten (die ruft DestroyWindow auf)
    }
    if (m == WM_NCHITTEST) return g_menu ? HTCLIENT : HTTRANSPARENT;
    return DefWindowProcW(h, m, w, l);
}

int main(int, char**)
{
    SetUnhandledExceptionFilter(CrashHandler);
    signal(SIGABRT, AbortHandler);
    std::set_terminate(TerminateHandler);
    _set_abort_behavior(0, _WRITE_ABORT_MSG); // keine CRT-MessageBox
    AllocConsole();
    FILE* f = nullptr; freopen_s(&f, "CONOUT$", "w", stdout);
    // Crash-Log: schreibt nach JEDEM Step, damit wir die letzte Zeile vor dem Crash sehen
    FILE* clog = nullptr; fopen_s(&clog, "zintix_crash.log", "w");
    auto L = [&clog](const char* step) {
        if (clog) { fprintf(clog, "%s\n", step); fflush(clog); }
        printf("%s\n", step);
    };
    L("=== ZINTIX COD ===");
    L("[STEP] dllextract...");
    dllextract::extract_all();
    L("[STEP] config::load_all...");
    config::load_all();
    zx::i_dma_state = 0; zx::i_aimdev_state = 0;

    // Monitore erkennen
    struct MonInfo { int x, y, w, h; char name[32]; };
    static MonInfo g_monitors[8] = {};
    static int g_mon_count = 0;
    {
        struct EnumCtx { MonInfo* m; int* n; };
        EnumCtx ectx = { g_monitors, &g_mon_count };
        EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR hm, HDC, LPRECT, LPARAM lp) -> BOOL {
            auto* ctx = (EnumCtx*)lp;
            if (*ctx->n >= 8) return TRUE;
            MONITORINFOEXA mi{}; mi.cbSize = sizeof(mi);
            GetMonitorInfoA(hm, &mi);
            auto& m = ctx->m[*ctx->n];
            m.x = mi.rcMonitor.left; m.y = mi.rcMonitor.top;
            m.w = mi.rcMonitor.right - mi.rcMonitor.left;
            m.h = mi.rcMonitor.bottom - mi.rcMonitor.top;
            snprintf(m.name, sizeof(m.name), "Monitor %d (%dx%d)", *ctx->n + 1, m.w, m.h);
            (*ctx->n)++;
            return TRUE;
        }, (LPARAM)&ectx);
        // Monitor-Namen ins Menu uebernehmen
        static char mon_names_buf[8][32] = {};
        static const char* mon_name_ptrs[8] = {};
        for (int i = 0; i < g_mon_count && i < 8; i++) {
            strncpy_s(mon_names_buf[i], g_monitors[i].name, 31);
            mon_name_ptrs[i] = mon_names_buf[i];
        }
        // zx menu items updaten
        for (int i = 0; i < g_mon_count && i < 8; i++)
            zx::i_overlay_monitor_items_dyn[i] = mon_name_ptrs[i];
        zx::i_overlay_monitor_count = g_mon_count;
    }
    // Gewaehlten Monitor benutzen (aus Config oder Default 2. Monitor)
    int mon_idx = zx::i_overlay_monitor;
    if (mon_idx < 0 || mon_idx >= g_mon_count) mon_idx = (g_mon_count > 1) ? 1 : 0;
    int sx = g_monitors[mon_idx].x;
    int sy = g_monitors[mon_idx].y;
    g_screen_w = g_monitors[mon_idx].w;
    g_screen_h = g_monitors[mon_idx].h;
    printf("[MONITOR] %d Monitor(e) erkannt\n", g_mon_count);
    for (int i = 0; i < g_mon_count; i++)
        printf("[MONITOR]   %s at (%d,%d)%s\n", g_monitors[i].name, g_monitors[i].x, g_monitors[i].y, i == mon_idx ? " <-- OVERLAY" : "");
    printf("[MONITOR] Overlay: %dx%d at (%d,%d)\n", g_screen_w, g_screen_h, sx, sy);

    // Lizenz-Check (ohne gueltigen Key kein Start)
    L("[STEP] license::verify...");
    if (!license::verify()) {
        printf("\n========================================\n");
        printf("  LIZENZ UNGUELTIG: %s\n", license::g_status);
        printf("========================================\n");
        printf("\nDruecke ENTER zum Beenden...\n");
        getchar();
        return 1;
    }
    printf("[LICENSE] %s\n", license::g_status);
    zx::g_license_valid = true;
    strncpy_s(zx::g_license_status, license::g_status, sizeof(zx::g_license_status) - 1);

    L("[STEP] VMMDLL_Initialize...");
    LPSTR args[] = { (LPSTR)"", (LPSTR)"-device", (LPSTR)"fpga://algo=0" };
    g_vmm = VMMDLL_Initialize(3, args);
    if (!g_vmm) { L("[DMA] FEHLER: VMMDLL_Initialize failed"); return 1; }
    // Titelprozess zuerst suchen (cod.exe ist bei Steam/BNet nur die HQ-Hülle!)
    // Vyper-Doku: "cod25-cod.exe", "cod26-cod.exe", "sp26-cod.exe" sind das echte Spiel
    // Game Pass: dort IST cod.exe das Spiel
    L("[STEP] Suche Spielprozess...");
    const char* proc_names[] = { "cod25-cod.exe", "cod26-cod.exe", "sp26-cod.exe", "cod.exe" };
    const char* found_proc = nullptr;
    for (auto pn : proc_names) {
        DWORD try_pid = 0;
        if (VMMDLL_PidGetFromName(g_vmm, (LPSTR)pn, &try_pid) && try_pid) {
            g_pid = try_pid;
            found_proc = pn;
            char pb[128]; snprintf(pb, sizeof(pb), "[DMA] Gefunden: %s (PID %lu)", pn, (unsigned long)g_pid);
            L(pb);
            break;
        }
    }
    if (!found_proc) { L("[DMA] Kein COD-Prozess gefunden"); return 1; }

    // Modul mit gleichem Namen laden
    L("[STEP] VMMDLL_Map_GetModuleFromNameU...");
    PVMMDLL_MAP_MODULEENTRY mod = nullptr;
    VMMDLL_Map_GetModuleFromNameU(g_vmm, g_pid, (LPSTR)found_proc, &mod, 0);
    if (!mod) {
        // Fallback: "cod.exe" als Modulname versuchen (manche Builds)
        VMMDLL_Map_GetModuleFromNameU(g_vmm, g_pid, (LPSTR)"cod.exe", &mod, 0);
    }
    if (!mod) { L("[DMA] Modul-Fehler"); return 1; }
    g_base = mod->vaBase; VMMDLL_MemFree(mod);
    L("[STEP] VMMDLL_ProcessGetInformation...");
    VMMDLL_PROCESS_INFORMATION pi{}; SIZE_T cb = sizeof(pi);
    pi.magic = VMMDLL_PROCESS_INFORMATION_MAGIC; pi.wVersion = VMMDLL_PROCESS_INFORMATION_VERSION;
    VMMDLL_ProcessGetInformation(g_vmm, g_pid, &pi, &cb);
    g_peb = pi.win.vaPEB;
    L("[STEP] DMA OK");
    zx::i_dma_state = 2;

    L("[STEP] check_exe_update...");
    offsetsync::check_exe_update(zx::ZINTIX_VERSION);
    L("[STEP] fetch_and_apply offsets + SelfDump...");
    if (offsetsync::fetch_and_apply(safe_read, nullptr, g_base)) {
        L("[OFFSET] Server-Offsets geladen");
    } else {
        L("[OFFSET] Kompilierte Offsets + SelfDump im Hintergrund");
    }

    L("[STEP] aim device auto-detect...");
    {
        char found_port[64] = {};
        int dev = aim::auto_detect_device(found_port, sizeof(found_port));
        if (dev >= 0) {
            zx::i_aimdev = dev;
            snprintf(zx::s_aimdev_port, sizeof(zx::s_aimdev_port), "%s", found_port);
            // Device verbinden ueber aim::connect_device (nutzt richtiges Protokoll pro Device)
            if (aim::connect_device()) {
                printf("[AIM] %s verbunden auf %s\n", zx::i_aimdev_items[dev], found_port);
            } else {
                printf("[AIM] %s erkannt auf %s aber connect fehlgeschlagen\n", zx::i_aimdev_items[dev], found_port);
            }
        } else {
            zx::i_aimdev = 4; // Keins -> SendInput
            zx::i_aimdev_state = 0;
            printf("[AIM] Kein Device erkannt — Aimbot nutzt SendInput\n");
        }
    }

    L("[STEP] creating overlay window...");
    WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr); wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"ZX"; RegisterClassExW(&wc);
    g_hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"ZX", L"", WS_POPUP,
        sx, sy, g_screen_w, g_screen_h, nullptr, nullptr, wc.hInstance, nullptr);
    MARGINS mg = { -1,-1,-1,-1 }; DwmExtendFrameIntoClientArea(g_hwnd, &mg);
    DXGI_SWAP_CHAIN_DESC sd{}; sd.BufferCount = 2;
    sd.BufferDesc.Width = g_screen_w; sd.BufferDesc.Height = g_screen_h;
    sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.OutputWindow = g_hwnd;
    sd.SampleDesc.Count = 1; sd.Windowed = TRUE; sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    D3D_FEATURE_LEVEL fl;
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, &sd, &g_swap, &g_dev, &fl, &g_ctx);
    if (FAILED(hr) || !g_swap || !g_dev || !g_ctx) { L("[DX11] FEHLER"); return 1; }
    L("[STEP] DX11 OK, creating RTV...");
    ID3D11Texture2D* bb = nullptr; g_swap->GetBuffer(0, IID_PPV_ARGS(&bb));
    g_dev->CreateRenderTargetView(bb, nullptr, &g_rtv); bb->Release();
    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
    L("[STEP] ImGui init...");
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); io.IniFilename = nullptr;
    // Inter Font aus eingebettetem Byte-Array laden (keine externe Datei noetig)
    {
        ImFontConfig fc; fc.OversampleH = 3; fc.OversampleV = 2; fc.PixelSnapH = false;
        fc.FontDataOwnedByAtlas = false; // wir besitzen den Speicher, ImGui soll ihn nicht freigeben
        io.Fonts->AddFontFromMemoryTTF((void*)inter_medium_ttf_data, inter_medium_ttf_size, 15.0f, &fc);
        ImFontConfig fc2; fc2.OversampleH = 3; fc2.OversampleV = 2; fc2.PixelSnapH = false;
        fc2.FontDataOwnedByAtlas = false;
        zx::g_font_title = io.Fonts->AddFontFromMemoryTTF((void*)inter_medium_ttf_data, inter_medium_ttf_size, 22.0f, &fc2);
        printf("[UI] Font: Inter-Medium (eingebettet)\n");
    }
    ImGui_ImplWin32_Init(g_hwnd); ImGui_ImplDX11_Init(g_dev, g_ctx);
    // Anti-Aliasing aktivieren
    ImGui::GetStyle().AntiAliasedLines = true;
    ImGui::GetStyle().AntiAliasedFill = true;
    ImGui::GetStyle().AntiAliasedLinesUseTex = true;
    zx::ApplyStyle();
    esp::g_overlay_w = g_screen_w; esp::g_overlay_h = g_screen_h;
    L("[STEP] starting DMA thread...");

    // Message-Queue leeren: KeyAuth/dllextract können WM_QUIT hinterlassen
    {
        MSG drain{};
        int drained = 0;
        while (PeekMessageW(&drain, nullptr, 0, 0, PM_REMOVE)) {
            if (drain.message == WM_QUIT) { drained++; continue; } // WM_QUIT wegwerfen
            TranslateMessage(&drain); DispatchMessageW(&drain);
        }
        if (drained > 0) { char db[64]; snprintf(db,sizeof(db),"[STEP] %d stale WM_QUIT drained from queue", drained); L(db); }
    }

    std::thread dma_thr(dma_thread_fn);
    L("[STEP] DMA thread started, entering render loop...");

    MSG msg{};
    static int frame = 0;
    while (true) {
        if (frame < 3) { char fb[48]; snprintf(fb,sizeof(fb),"[MAIN] frame %d: PeekMessage", frame); L(fb); }
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) goto done;
            TranslateMessage(&msg); DispatchMessageW(&msg);
        }

        // key-down tracking statt & 1 (zuverlaessiger mit 2. PC keyboard)
        static bool menu_key_was_down = false;
        bool menu_key_down = (GetAsyncKeyState(zx::key_menu) & 0x8000) != 0;
        if (menu_key_down && !menu_key_was_down) {
            g_menu = !g_menu;
            LONG ex = GetWindowLongW(g_hwnd, GWL_EXSTYLE);
            if (g_menu) {
                SetWindowLongW(g_hwnd, GWL_EXSTYLE, ex & ~WS_EX_TRANSPARENT & ~WS_EX_NOACTIVATE);
                SetForegroundWindow(g_hwnd); SetFocus(g_hwnd);
            } else {
                SetWindowLongW(g_hwnd, GWL_EXSTYLE, ex | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE);
            }
        }
        menu_key_was_down = menu_key_down;
        ImGui::GetIO().MouseDrawCursor = g_menu;

        if (frame < 3) L("[MAIN] snap copy...");
        const auto snap = g_snap[g_front.load(std::memory_order_acquire)]; // Kopie, nicht Referenz (race safety)
        if (frame < 3) L("[MAIN] aimbot...");
        do_aimbot(snap);

        if (frame < 3) L("[MAIN] ImGui NewFrame...");
        ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImVec2((float)g_screen_w, (float)g_screen_h));
        ImGui::Begin("##e", nullptr,
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->Flags |= ImDrawListFlags_AntiAliasedLines | ImDrawListFlags_AntiAliasedFill;

        if (snap.valid && zx::b_esp) {
            // Kein Lerp: direkte Position, null Lag
            update_lerp(snap, 1.0f);
            const cod::Vec3& org = snap.cam_pos;
            const float scx = (float)g_screen_w * 0.5f, scy = (float)g_screen_h * 0.5f;
            const float max_d = (float)zx::i_espdist;

            // FOV circle (smoothed: verhindert Zucken durch instabilen refdef.fov)
            if (zx::b_draw_fov && zx::b_aimbot) {
                static float smooth_fov_r = 0;
                const float sfov = (snap.refdef.fov.x > 0.01f) ? atanf(snap.refdef.fov.x) * 2.0f * 57.2957795f : 90.0f;
                float target_r = ((float)zx::i_aim_fov / sfov) * ((float)g_screen_w * 0.5f);
                // Clamp auf sinnvollen Bereich
                if (target_r < 10.0f) target_r = 10.0f;
                if (target_r > (float)g_screen_w) target_r = (float)g_screen_w;
                smooth_fov_r = (smooth_fov_r < 1.0f) ? target_r : smooth_fov_r + (target_r - smooth_fov_r) * 0.15f;
                dl->AddCircle(ImVec2(scx, scy), smooth_fov_r, IM_COL32(255, 255, 255, 50), 64);
            }

            for (int i = 0; i < cod::kMaxSlots; ++i) {
                const auto& pl = snap.players[i];
                if (!pl.valid) continue;
                const auto& lp = g_lerp[i];
                if (!lp.active) continue;

                // Benutze interpolierte Positionen statt roher Snap-Daten
                esp::Vec2i sf{}, sh{};
                if (!esp::w2s_cam(snap.refdef, org, lp.pos, sf)) continue;
                if (!esp::w2s_cam(snap.refdef, org, lp.head_pos, sh)) continue;

                float bh = sf.y - sh.y;
                if (bh < 0) { bh = -bh; esp::Vec2i t = sf; sf = sh; sh = t; }

                // Distance fade: ab 70% der max-dist langsam transparent
                const float da = dist_alpha(pl.dist, max_d);
                if (da <= 0.01f) continue;

                bool is_tm = (pl.team == snap.local_team && pl.team != 0);
                const float* base_col = is_tm ? zx::col_team : zx::col_visible;
                ImU32 col = apply_alpha(esp::col4(base_col), da);

                // --- Snaplines ---
                if (zx::b_esp_snap) {
                    dl->AddLine(ImVec2(scx, (float)g_screen_h), ImVec2(sf.x, sf.y),
                        apply_alpha(IM_COL32(0, 0, 0, 40), da), 2.0f);
                    dl->AddLine(ImVec2(scx, (float)g_screen_h), ImVec2(sf.x, sf.y),
                        apply_alpha(esp::col4a(zx::b_esp_snap_col, 0.8f), da), 1.0f);
                }

                float box_cx = sh.x;

                if (bh >= 2.0f) {
                    float bw = bh * 0.42f;
                    esp::Box2D box = { sh.x - bw*0.5f, sh.y, bw, bh, true };

                    // --- Box (alle 4 Styles) ---
                    if (zx::b_esp_box) {
                        switch (zx::i_box_style) {
                            case 0: esp::draw_box_2d(dl, box, col, zx::f_esp_thick); break;
                            case 1: esp::draw_box_corner(dl, box, col, zx::f_esp_thick); break;
                            case 2: // Filled
                                dl->AddRectFilled(ImVec2(box.x, box.y), ImVec2(box.x + box.w, box.y + box.h),
                                    esp::col4a(base_col, 0.12f), 1.0f);
                                esp::draw_box_corner(dl, box, col, zx::f_esp_thick);
                                break;
                            default: // 3D — use cached bones, no live DMA
                                esp::draw_box_corner(dl, box, col, zx::f_esp_thick);
                                break;
                        }
                    }

                    // --- Healthbar (draggable position) ---
                    if (zx::b_esp_health) esp::draw_healthbar(dl, box, pl.health, 150);

                    // --- Text labels (draggable offsets from box center) ---
                    auto draw_ot = [&](const char* txt, ImU32 tc, float ox, float oy) {
                        const ImVec2 sz = ImGui::CalcTextSize(txt);
                        float tx = box_cx + ox * bh - sz.x * 0.5f;
                        float ty = sh.y + oy * bh - sz.y * 0.5f;
                        esp::draw_text_outline(dl, tx, ty, tc, txt);
                    };

                    if (zx::b_esp_name && pl.name[0])
                        draw_ot(pl.name, esp::col4(zx::b_esp_name_col), zx::f_name_ox, zx::f_name_oy);
                    if (zx::b_esp_dist) {
                        char db[16]; snprintf(db, sizeof(db), "%.0fm", pl.dist);
                        draw_ot(db, IM_COL32(200, 200, 200, 230), zx::f_dist_ox, zx::f_dist_oy);
                    }
                    if (zx::b_esp_weapon && pl.name[0]) // weapon name placeholder
                        draw_ot("", esp::col4(zx::b_esp_weapon_col), zx::f_weapon_ox, zx::f_weapon_oy);
                } else {
                    // Far away: dot + text
                    dl->AddCircleFilled(ImVec2(sf.x, sf.y), 3.0f, col);
                    if (zx::b_esp_dist) {
                        char db[16]; snprintf(db, sizeof(db), "%.0fm", pl.dist);
                        esp::draw_text_outline(dl, sf.x + 5, sf.y - 5, IM_COL32(200, 200, 200, 220), db);
                    }
                    if (zx::b_esp_name && pl.name[0])
                        esp::draw_text_outline(dl, sf.x + 5, sf.y + 7, esp::col4(zx::b_esp_name_col), pl.name);
                }

                // --- Full-body Skeleton (19 bones, interpoliert) ---
                if (zx::b_esp_skel && pl.has_bones) {
                    ImU32 skel_col = apply_alpha(esp::col4(zx::b_esp_skel_col), da);
                    ImU32 skel_bg = apply_alpha(IM_COL32(0, 0, 0, 120), da);
                    // Bone links: spine + arms + legs
                    static const int links[][2] = {
                        {0,1},{1,2},{2,3},{3,4},{4,5},{5,6}, // spine
                        {4,7},{7,8},{8,9},     // left arm (neck→shoulder→elbow→wrist)
                        {4,10},{10,11},{11,12}, // right arm
                        {0,13},{13,14},{14,15}, // left leg (pelvis→hip→knee→ankle)
                        {0,16},{16,17},{17,18}, // right leg
                    };
                    for (auto& lk : links) {
                        esp::Vec2i sa{}, sb{};
                        if (esp::w2s_cam(snap.refdef, org, lp.bones[lk[0]], sa) &&
                            esp::w2s_cam(snap.refdef, org, lp.bones[lk[1]], sb)) {
                            dl->AddLine(ImVec2(sa.x, sa.y), ImVec2(sb.x, sb.y), skel_bg, zx::f_skel_thick + 1.2f);
                            dl->AddLine(ImVec2(sa.x, sa.y), ImVec2(sb.x, sb.y), skel_col, zx::f_skel_thick);
                        }
                    }
                    // Head circle
                    if (zx::b_esp_head_dot) {
                        esp::Vec2i hd{}, nk{};
                        if (esp::w2s_cam(snap.refdef, org, lp.bones[5], hd)) {
                            float r = 5.0f;
                            if (esp::w2s_cam(snap.refdef, org, lp.bones[4], nk)) {
                                float dx = hd.x - nk.x, dy = hd.y - nk.y;
                                r = sqrtf(dx*dx + dy*dy) * 0.7f;
                                if (r < 3.0f) r = 3.0f; if (r > 14.0f) r = 14.0f;
                            }
                            dl->AddCircle(ImVec2(hd.x, hd.y), r, skel_bg, 16, zx::f_skel_thick + 1.2f);
                            dl->AddCircle(ImVec2(hd.x, hd.y), r, skel_col, 16, zx::f_skel_thick);
                        }
                    }
                }
            }

            if (zx::b_radar) {
                // Radar oben links, skaliert mit Aufloesung
                const float scale = (float)g_screen_h / 1080.0f;
                const float map_size = 220.0f * scale; // größer als vorher (war 164)
                const float map_x = 20.0f * scale;
                const float map_y = 20.0f * scale;
                float rr = map_size * 0.5f;
                float rx = map_x + rr;
                float ry = map_y + rr;
                esp::draw_radar_bg(dl, rx, ry, rr);
                for (int i = 0; i < cod::kMaxSlots; ++i) {
                    if (!snap.players[i].valid) continue;
                    bool tm = snap.players[i].team == snap.local_team && snap.players[i].team != 0;
                    esp::draw_radar_dot(dl, snap.cam_pos, snap.cam_yaw, snap.players[i].pos,
                        rx, ry, rr, zx::f_radar_zoom*100, tm ? esp::col4(zx::col_team) : esp::col4(zx::col_visible), true);
                }
            }

            // --- World ESP (aus Cache, keine DMA-Reads) ---
            if (zx::b_world) {
                for (int wi = 0; wi < snap.world_count; ++wi) {
                    const auto& w = snap.world[wi];
                    esp::Vec2i ws{};
                    if (!esp::w2s_cam(snap.refdef, org, w.pos, ws)) continue;

                    // Farbe je nach Typ
                    ImU32 wc;
                    switch (w.type) {
                        case 0: // loot — Farbe nach item_id Bereich
                            if (w.item_id >= 100)     wc = esp::col4(zx::b_w_weapons_col);
                            else if (w.item_id >= 51)  wc = esp::col4(zx::b_w_ammo_col);
                            else if (w.item_id >= 1 && w.item_id <= 10)  wc = esp::col4(zx::b_w_plates_col);
                            else if (w.item_id >= 71)  wc = esp::col4(zx::b_w_cash_col);
                            else if (w.item_id >= 21)  wc = esp::col4(zx::b_w_killstreaks_col);
                            else if (w.item_id >= 16)  wc = esp::col4(zx::b_w_gasmask_col);
                            else if (w.item_id >= 11)  wc = esp::col4(zx::b_w_selfrevive_col);
                            else wc = esp::col4(zx::b_w_crates_col);
                            break;
                        case 1: wc = esp::col4(zx::b_w_buystation_col); break;
                        case 2: wc = esp::col4(zx::b_w_vehicles_col); break;
                        case 3: wc = esp::col4(zx::b_w_supply_col); break;
                        case 4: wc = esp::col4(zx::b_w_contracts_col); break;
                        case 5: wc = esp::col4(zx::b_w_traps_col); break;
                        default: wc = IM_COL32(200, 200, 200, 180); break;
                    }

                    // Icon
                    if (w.type == 0 && w.item_id >= 100)
                        dl->AddRectFilled(ImVec2(ws.x - 3, ws.y - 2), ImVec2(ws.x + 3, ws.y + 2), wc);
                    else if (w.type >= 1)  {
                        dl->AddCircleFilled(ImVec2(ws.x, ws.y), 4.0f, wc);
                        dl->AddCircle(ImVec2(ws.x, ws.y), 6.0f, wc, 0, 1.0f);
                    } else
                        dl->AddCircleFilled(ImVec2(ws.x, ws.y), 3.0f, wc);

                    if (zx::b_world_names)
                        esp::draw_text_outline(dl, ws.x + 6.0f, ws.y - 6.0f, wc, w.label);
                    if (zx::b_world_dist) {
                        char db[16]; snprintf(db, sizeof(db), "%.0fm", w.dist);
                        esp::draw_text_outline(dl, ws.x + 6.0f, ws.y + 6.0f, IM_COL32(180, 180, 180, 200), db);
                    }
                }
            }
        }

        if (frame < 3) L("[MAIN] ImGui::End + Render...");
        ImGui::End();
        if (g_menu) zx::Render();
        cloudcfg::tick();
        if (zx::g_save_local_pending) { config::save_all(); zx::g_save_local_pending = false; }
        ImGui::Render();
        if (frame < 3) L("[MAIN] Present...");
        float clr[4] = {0,0,0,0};
        g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
        g_ctx->ClearRenderTargetView(g_rtv, clr);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_swap->Present(0, 0);
        ++frame;
        Sleep(1); // Frame-Limiter: ohne das 100% CPU auf einem Kern

        static DWORD lt = 0; DWORD now = GetTickCount();
        if (now - lt > 2000) { lt = now; SetWindowPos(g_hwnd, HWND_TOPMOST, 0,0,0,0, SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE); }
    }

done:
    if (clog) { fprintf(clog, "[MAIN] shutdown\n"); fclose(clog); }
    config::save_all();
    g_running = false;
    if (dma_thr.joinable()) dma_thr.join();
    ImGui_ImplDX11_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext();
    if (g_rtv) g_rtv->Release(); if (g_swap) g_swap->Release();
    if (g_ctx) g_ctx->Release(); if (g_dev) g_dev->Release();
    aim::disconnect_device();
    if (g_vmm) VMMDLL_Close(g_vmm);
    return 0;
}
