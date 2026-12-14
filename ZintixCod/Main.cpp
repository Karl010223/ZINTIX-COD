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

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "vmm.lib")
#pragma comment(lib, "leechcore.lib")
#pragma comment(lib, "FTD3XX.lib")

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
    cod::Vec3 bones[7]; // 0=pelvis,1=tummy,2=mid,3=chest,4=neck,5=head,6=helmet
    bool has_bones;
};

struct FrameSnap {
    PlayerSnap players[cod::kMaxSlots];
    int player_count;
    cod::RefDef refdef;
    cod::Vec3 cam_pos;
    float cam_yaw;
    int local_idx, local_team;
    bool valid;
};

static FrameSnap g_snap[2]{};
static std::atomic<int> g_front{0};

// ===== DMA THREAD =====
static void dma_thread_fn()
{
    printf("[DMA-Thread] Gestartet\n");
    std::uint64_t ci = 0, cb = 0;
    DWORD last_decrypt = 0;

    while (g_running) {
        int back = 1 - g_front.load(std::memory_order_acquire);
        auto& snap = g_snap[back];
        snap.valid = false;
        DWORD now = GetTickCount();

        // Decrypt (alle 500ms)
        if (now - last_decrypt > 500 || !ci) {
            ci = cod::decrypt_client_info(dma_read, nullptr, g_base, g_peb);
            if (cod::is_heap(ci)) {
                cb = cod::decrypt_client_base(dma_read, nullptr, g_base, g_peb, ci);
                last_decrypt = now;
            }
        }
        if (!cod::is_heap(ci) || !cod::is_heap(cb)) { Sleep(10); continue; }

        // RefDef
        auto rp = cod::get_refdef_ptr(dma_read, nullptr, g_base);
        if (cod::is_heap(rp)) {
            auto rd = cod::rd<cod::RefDef>(dma_read, nullptr, rp);
            if (rd.width > 0 && rd.height > 0) snap.refdef = rd;
        }

        // Camera
        snap.cam_pos = {}; snap.cam_yaw = 0;
        auto camBase = cod::rd<std::uint64_t>(dma_read, nullptr, g_base + cod::camera::base);
        if (camBase != 0 && cod::is_heap(camBase)) {
            auto cam = cod::rd<cod::Vec3>(dma_read, nullptr, camBase + cod::camera::pos);
            if (cod::plausible_pos(cam)) snap.cam_pos = cam;
            snap.cam_yaw = cod::rd<cod::Vec2>(dma_read, nullptr, camBase + cod::camera::angles).y;
        }

        // Local
        snap.local_idx = cod::read_local_index(dma_read, nullptr, ci);
        snap.local_team = 0;
        if (snap.local_idx >= 0 && snap.local_idx < cod::kMaxSlots) {
            auto lp = cb + (std::uint64_t)snap.local_idx * cod::player::size;
            snap.local_team = cod::rd<std::uint8_t>(dma_read, nullptr, lp + cod::player::team);
            if (!cod::plausible_pos(snap.cam_pos)) {
                auto pp = cod::rd<std::uint64_t>(dma_read, nullptr, lp + cod::player::pos);
                if (cod::is_heap(pp)) {
                    auto pos = cod::rd<cod::Vec3>(dma_read, nullptr, pp + cod::player::pos_data);
                    if (cod::plausible_pos(pos)) { pos.z += 60.0f; snap.cam_pos = pos; }
                }
            }
        }

        // Bone base (decrypt, cached mit ci/cb)
        auto bone_base = cod::decrypt_bone_base(dma_read, nullptr, g_base, g_peb);

        // Name array
        auto na_base = cod::rd<std::uint64_t>(dma_read, nullptr, g_base + cod::name_array::ptr);

        // === Spieler (Scatter-Read: 2 Batches statt ~3000 einzelne Reads) ===
        snap.player_count = 0;

        // --- Phase 1: valid + team + pos_ptr fuer alle Slots in einem Scatter ---
        struct SlotData { uint8_t valid; uint8_t team; uint64_t pos_ptr; int32_t name_idx; };
        SlotData slots[cod::kMaxSlots] = {};

        auto scatter1 = VMMDLL_Scatter_Initialize(g_vmm, g_pid, VMMDLL_FLAG_NOCACHE);
        if (scatter1) {
            for (int i = 0; i < cod::kMaxSlots; ++i) {
                if (i == snap.local_idx) continue;
                auto pa = cb + (std::uint64_t)i * cod::player::size;
                VMMDLL_Scatter_PrepareEx(scatter1, pa + cod::player::valid, 1, (PBYTE)&slots[i].valid, nullptr);
                VMMDLL_Scatter_PrepareEx(scatter1, pa + cod::player::team, 1, (PBYTE)&slots[i].team, nullptr);
                VMMDLL_Scatter_PrepareEx(scatter1, pa + cod::player::pos, 8, (PBYTE)&slots[i].pos_ptr, nullptr);
                VMMDLL_Scatter_PrepareEx(scatter1, pa + cod::player::name_index, 4, (PBYTE)&slots[i].name_idx, nullptr);
            }
            VMMDLL_Scatter_ExecuteRead(scatter1);
            VMMDLL_Scatter_CloseHandle(scatter1);
        }

        // --- Phase 2: pos + name + health + bones nur fuer gueltige Spieler ---
        // erst pos_ptrs sammeln, dann scatter
        struct ValidSlot { int idx; uint64_t pa; uint64_t pos_ptr; };
        ValidSlot valid_slots[cod::kMaxSlots];
        int valid_count = 0;

        for (int i = 0; i < cod::kMaxSlots; ++i) {
            snap.players[i].valid = false;
            if (i == snap.local_idx) continue;
            if (!slots[i].valid) continue;
            if (slots[i].team == snap.local_team && slots[i].team != 0 && zx::b_ignore_team) continue;
            if (!cod::is_heap(slots[i].pos_ptr)) continue;
            valid_slots[valid_count++] = { i, cb + (std::uint64_t)i * cod::player::size, slots[i].pos_ptr };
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

        auto scatter2 = VMMDLL_Scatter_Initialize(g_vmm, g_pid, VMMDLL_FLAG_NOCACHE);
        if (scatter2) {
            for (int v = 0; v < valid_count; ++v) {
                auto& vs = valid_slots[v];
                int i = vs.idx;
                VMMDLL_Scatter_PrepareEx(scatter2, vs.pos_ptr + cod::player::pos_data, 12, (PBYTE)&details[i].pos, nullptr);
                if (cod::is_heap(na_base) && slots[i].name_idx >= 0 && slots[i].name_idx < 1000) {
                    auto ne = na_base + (uint64_t)slots[i].name_idx * cod::name_array::size;
                    VMMDLL_Scatter_PrepareEx(scatter2, ne + cod::name_array::entry_health, 4, (PBYTE)&details[i].health, nullptr);
                    VMMDLL_Scatter_PrepareEx(scatter2, ne + cod::name_array::entry_name, 36, (PBYTE)details[i].name, nullptr);
                    details[i].health_read = true;
                }
                if (cod::is_heap(bone_base)) {
                    auto bp = bone_base + (uint64_t)i * cod::bone::size;
                    VMMDLL_Scatter_PrepareEx(scatter2, bp + cod::bone::offset, 8, (PBYTE)&details[i].bone_mtx, nullptr);
                }
            }
            VMMDLL_Scatter_ExecuteRead(scatter2);
            VMMDLL_Scatter_CloseHandle(scatter2);
        }

        // --- Phase 3: Bone-Positionen (braucht die mtx-Pointer aus Phase 2) ---
        struct BoneRaw { float x, y, z; };
        BoneRaw bone_raw[cod::kMaxSlots][7] = {};
        static const uint32_t logical_bone_ids[] = { cod::bone::pelvis, cod::bone::tummy, cod::bone::mid,
            cod::bone::chest, cod::bone::neck, cod::bone::head, cod::bone::helmet };

        // Bone-Indices einmal auflösen (get_bone_index entschlüsselt den echten Matrix-Index)
        static uint16_t resolved_bones[7] = {};
        static bool bones_resolved = false;
        if (!bones_resolved) {
            for (int b = 0; b < 7; ++b)
                resolved_bones[b] = cod::get_bone_index(dma_read, nullptr, g_base, logical_bone_ids[b]);
            bones_resolved = true;
            printf("[DMA] Bone-Indices: ");
            for (int b = 0; b < 7; ++b) printf("%d->%d ", logical_bone_ids[b], resolved_bones[b]);
            printf("\n");
        }

        auto scatter3 = VMMDLL_Scatter_Initialize(g_vmm, g_pid, VMMDLL_FLAG_NOCACHE);
        bool has_bone_scatter = false;
        if (scatter3) {
            for (int v = 0; v < valid_count; ++v) {
                int i = valid_slots[v].idx;
                auto mtx = details[i].bone_mtx;
                if (!cod::is_heap(mtx)) continue;
                for (int b = 0; b < 7; ++b) {
                    auto entry = mtx + (uint64_t)resolved_bones[b] * 0x20;
                    VMMDLL_Scatter_PrepareEx(scatter3, entry + 0x0C, 4, (PBYTE)&bone_raw[i][b].x, nullptr);
                    VMMDLL_Scatter_PrepareEx(scatter3, entry + 0x1C, 4, (PBYTE)&bone_raw[i][b].y, nullptr);
                    VMMDLL_Scatter_PrepareEx(scatter3, entry + 0x2C, 4, (PBYTE)&bone_raw[i][b].z, nullptr);
                    has_bone_scatter = true;
                }
            }
            if (has_bone_scatter) VMMDLL_Scatter_ExecuteRead(scatter3);
            VMMDLL_Scatter_CloseHandle(scatter3);
        }

        // --- Ergebnis zusammenbauen ---
        for (int v = 0; v < valid_count; ++v) {
            int i = valid_slots[v].idx;
            auto& pl = snap.players[i];
            auto& d = details[i];
            if (!cod::plausible_pos(d.pos)) continue;
            if (d.health_read && d.health <= 0) continue; // tot
            float dist = cod::plausible_pos(snap.cam_pos) ? cod::dist_m(snap.cam_pos, d.pos) : 0;
            if (dist > (float)zx::i_espdist || dist < 1.0f) continue;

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

            // Bones
            pl.has_bones = false;
            if (cod::is_heap(d.bone_mtx)) {
                bool any = false;
                for (int b = 0; b < 7; ++b) {
                    auto& br = bone_raw[i][b];
                    if (std::fabs(br.x) < 200 && std::fabs(br.y) < 200 && std::fabs(br.z) < 200) {
                        pl.bones[b] = { d.pos.x + br.x, d.pos.y + br.y, d.pos.z + br.z };
                        any = true;
                    } else {
                        float frac[] = { 0.0f, 0.15f, 0.3f, 0.5f, 0.7f, 0.9f, 1.0f };
                        pl.bones[b] = { d.pos.x, d.pos.y, d.pos.z + 70.0f * frac[b] };
                    }
                }
                pl.has_bones = any;
                if (any) pl.head_pos = pl.bones[5];
            }

            ++snap.player_count;
        }

        if (cod::plausible_pos(snap.cam_pos) && snap.refdef.width > 0) snap.valid = true;
        g_front.store(back, std::memory_order_release);
    }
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
    if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
    if (m == WM_NCHITTEST) return g_menu ? HTCLIENT : HTTRANSPARENT;
    return DefWindowProcW(h, m, w, l);
}

int main(int, char**)
{
    AllocConsole();
    FILE* f = nullptr; freopen_s(&f, "CONOUT$", "w", stdout);
    printf("=== ZINTIX COD ===\n");
    dllextract::extract_all(); // DLLs aus EXE extrahieren falls noetig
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
    printf("[LICENSE] Pruefe Lizenz...\n");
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

    printf("[DMA] Verbinde...\n");
    LPSTR args[] = { (LPSTR)"", (LPSTR)"-device", (LPSTR)"fpga://algo=0" };
    g_vmm = VMMDLL_Initialize(3, args);
    if (!g_vmm) { printf("[DMA] FEHLER\n"); return 1; }
    if (!VMMDLL_PidGetFromName(g_vmm, (LPSTR)"cod.exe", &g_pid) || !g_pid) { printf("[DMA] cod.exe nicht gefunden\n"); return 1; }
    PVMMDLL_MAP_MODULEENTRY mod = nullptr;
    VMMDLL_Map_GetModuleFromNameU(g_vmm, g_pid, (LPSTR)"cod.exe", &mod, 0);
    if (!mod) { printf("[DMA] Modul-Fehler\n"); return 1; }
    g_base = mod->vaBase; VMMDLL_MemFree(mod);
    VMMDLL_PROCESS_INFORMATION pi{}; SIZE_T cb = sizeof(pi);
    pi.magic = VMMDLL_PROCESS_INFORMATION_MAGIC; pi.wVersion = VMMDLL_PROCESS_INFORMATION_VERSION;
    VMMDLL_ProcessGetInformation(g_vmm, g_pid, &pi, &cb);
    g_peb = pi.win.vaPEB;
    printf("[DMA] OK pid=%lu base=0x%llX\n", g_pid, (unsigned long long)g_base);
    zx::i_dma_state = 2;

    // EXE-Update-Check (async, blockiert nicht)
    printf("[UPDATE] Pruefe auf neue Version...\n");
    offsetsync::check_exe_update(zx::ZINTIX_VERSION);

    // Offset-Autoupdate
    printf("[OFFSET] Starte Autoupdater...\n");
    if (offsetsync::fetch_and_apply(dma_read, nullptr, g_base)) {
        printf("[OFFSET] === %s ===\n", offsetsync::g_status);
    } else {
        printf("[OFFSET] === %s — verwende kompilierte Offsets ===\n", offsetsync::g_status);
    }

    // Aim-Device: IMMER auto-detect beim Start (ueberschreibt Config)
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
    if (FAILED(hr) || !g_swap || !g_dev || !g_ctx) { printf("[DX11] FEHLER: 0x%08lX\n", hr); return 1; }
    ID3D11Texture2D* bb = nullptr; g_swap->GetBuffer(0, IID_PPV_ARGS(&bb));
    g_dev->CreateRenderTargetView(bb, nullptr, &g_rtv); bb->Release();
    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);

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
    printf("[READY] INSERT = Menu\n");

    std::thread dma_thr(dma_thread_fn);

    MSG msg{};
    while (true) {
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

        const auto snap = g_snap[g_front.load(std::memory_order_acquire)]; // Kopie, nicht Referenz (race safety)
        do_aimbot(snap);

        ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImVec2((float)g_screen_w, (float)g_screen_h));
        ImGui::Begin("##e", nullptr,
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground);
        ImDrawList* dl = ImGui::GetWindowDrawList();

        if (snap.valid && zx::b_esp) {
            const cod::Vec3& org = snap.cam_pos;
            const float scx = (float)g_screen_w * 0.5f, scy = (float)g_screen_h * 0.5f;

            // FOV circle
            if (zx::b_draw_fov && zx::b_aimbot) {
                const float sfov = (snap.refdef.fov.x > 0.01f) ? atanf(snap.refdef.fov.x) * 2.0f * 57.2957795f : 90.0f;
                float r = ((float)zx::i_aim_fov / sfov) * ((float)g_screen_w * 0.5f);
                dl->AddCircle(ImVec2(scx, scy), r, IM_COL32(255, 255, 255, 50), 64);
            }

            int drawn = 0;
            for (int i = 0; i < cod::kMaxSlots; ++i) {
                const auto& pl = snap.players[i];
                if (!pl.valid) continue;

                esp::Vec2i sf{}, sh{};
                if (!esp::w2s_cam(snap.refdef, org, pl.pos, sf)) continue;
                if (!esp::w2s_cam(snap.refdef, org, pl.head_pos, sh)) continue;

                float bh = sf.y - sh.y;
                if (bh < 0) { bh = -bh; esp::Vec2i t = sf; sf = sh; sh = t; }

                bool is_tm = (pl.team == snap.local_team && pl.team != 0);
                ImU32 col = is_tm ? esp::col4(zx::col_team) : esp::col4(zx::col_visible);

                if (bh >= 2.0f && zx::b_esp_box) {
                    float bw = bh * 0.42f;
                    esp::Box2D box = { sh.x - bw*0.5f, sh.y, bw, bh, true };
                    if (zx::i_box_style == 0) esp::draw_box_2d(dl, box, col, zx::f_esp_thick);
                    else esp::draw_box_corner(dl, box, col, zx::f_esp_thick);
                    if (zx::b_esp_health) esp::draw_healthbar(dl, box, pl.health, 150);
                } else {
                    dl->AddCircleFilled(ImVec2(sf.x, sf.y), 3.0f, col);
                }

                if (zx::b_esp_name && pl.name[0])
                    esp::draw_text_shadow(dl, sh.x + 6, sh.y - 14, esp::col4(zx::b_esp_name_col), pl.name);
                if (zx::b_esp_dist) {
                    char db[16]; snprintf(db, sizeof(db), "%.0fm", pl.dist);
                    esp::draw_text_shadow(dl, sf.x + 6, sf.y - 6, esp::col4(zx::b_esp_dist_col), db);
                }
                if (zx::b_esp_snap)
                    dl->AddLine(ImVec2(scx, (float)g_screen_h), ImVec2(sf.x, sf.y), esp::col4(zx::b_esp_snap_col), 1.0f);

                // Skeleton
                if (zx::b_esp_skel && pl.has_bones) {
                    ImU32 skel_col = esp::col4(zx::b_esp_skel_col);
                    // Bone-Verbindungen: pelvis->tummy->mid->chest->neck->head->helmet
                    static const int links[][2] = {{0,1},{1,2},{2,3},{3,4},{4,5},{5,6}};
                    for (auto& lk : links) {
                        esp::Vec2i sa{}, sb{};
                        if (esp::w2s_cam(snap.refdef, org, pl.bones[lk[0]], sa) &&
                            esp::w2s_cam(snap.refdef, org, pl.bones[lk[1]], sb)) {
                            dl->AddLine(ImVec2(sa.x, sa.y), ImVec2(sb.x, sb.y), IM_COL32(0,0,0,100), zx::f_skel_thick + 1);
                            dl->AddLine(ImVec2(sa.x, sa.y), ImVec2(sb.x, sb.y), skel_col, zx::f_skel_thick);
                        }
                    }
                }

                ++drawn;
            }

            if (zx::b_radar) {
                // Radar automatisch an Minimap-Position angepasst (COD/Warzone)
                // Minimap oben links, skaliert mit Aufloesung
                const float scale = (float)g_screen_h / 1080.0f;
                const float map_size = 164.0f * scale; // Minimap-Groesse
                const float map_x = 30.0f * scale;     // Minimap X-Offset
                const float map_y = 44.0f * scale;     // Minimap Y-Offset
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
        }

        ImGui::End();
        if (g_menu) zx::Render();
        cloudcfg::tick();
        if (zx::g_save_local_pending) { config::save_all(); zx::g_save_local_pending = false; }
        ImGui::Render();
        float clr[4] = {0,0,0,0};
        g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
        g_ctx->ClearRenderTargetView(g_rtv, clr);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_swap->Present(0, 0);
        Sleep(1); // Frame-Limiter: ohne das 100% CPU auf einem Kern

        static DWORD lt = 0; DWORD now = GetTickCount();
        if (now - lt > 2000) { lt = now; SetWindowPos(g_hwnd, HWND_TOPMOST, 0,0,0,0, SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE); }
    }

done:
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
