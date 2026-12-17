// Zintix COD: ESP + Aimbot mit DMA-Thread.
// DMA-Thread: liest Spieler, Camera, Health, Names im Hintergrund.
// Render-Thread: zeichnet ESP + Aimbot aus Snapshot (keine DMA-Reads).
#include <Windows.h>
#include <dwmapi.h>
#include <d3d11.h>
#include <timeapi.h>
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
#pragma comment(lib, "winmm.lib")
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
    // Generation: hochgezählt pro DMA-Zyklus, damit der Render-Thread
    // erkennt wann wirklich neue Daten da sind (für Velocity-Prediction)
    uint32_t gen;
    DWORD stamp;      // GetTickCount beim Schreiben dieses Snaps
};

static FrameSnap g_snap[2]{};
static std::atomic<int> g_front{0};

// --- Stale-Tracker: erkennt eingefrorene Slots (tot / nicht mehr gestreamt) ---
// Zeitbasiert, nicht zyklusbasiert: bei schnellem DMA waeren 5 Zyklen unter
// einer Sekunde — ein Camper wuerde verschwinden. 6 Sekunden Stillstand
// nimmt Leichen raus und laesst jemanden, der eine Ecke haelt, stehen.
struct StaleTracker {
    cod::Vec3 last_pos{};
    DWORD moved_at = 0;     // wann sich die Position zuletzt geaendert hat
    bool seen = false;
    uint8_t jump_rejects = 0; // aufeinanderfolgende Sprung-Filter-Treffer
    static constexpr DWORD kStaleMs = 6000;
    bool is_stale() const { return seen && (GetTickCount() - moved_at) > kStaleMs; }
    void update(const cod::Vec3& pos) {
        const float dx = pos.x - last_pos.x, dy = pos.y - last_pos.y, dz = pos.z - last_pos.z;
        if (!seen || dx*dx + dy*dy + dz*dz > 1.0f) moved_at = GetTickCount();
        last_pos = pos;
        seen = true;
        jump_rejects = 0;
    }
    // true = Position verwerfen. Nach 2 Rejects in Folge wird akzeptiert, sonst
    // bleibt last_pos fuer immer alt und der Spieler ist dauerhaft rausgefiltert
    // (Fahrzeug, Fallschirm, Zipline, Redeploy bewegen sich legitim sehr weit).
    bool reject_jump(const cod::Vec3& pos, float max_units) {
        if (!seen) return false;
        const float dx = pos.x - last_pos.x, dy = pos.y - last_pos.y;
        if (dx*dx + dy*dy <= max_units * max_units) { jump_rejects = 0; return false; }
        if (++jump_rejects >= 2) { jump_rejects = 0; return false; } // echter Teleport
        return true;
    }
    void reset() { seen = false; moved_at = 0; last_pos = {}; jump_rejects = 0; }
};
static StaleTracker g_stale[cod::kMaxSlots]{};

// --- Velocity Prediction: extrapoliert Position zwischen DMA-Updates ---
// WICHTIG: Geschwindigkeit nur bei NEUEM DMA-Snapshot (gen-Wechsel) berechnen.
// Der Render-Thread laeuft ~500 FPS, der DMA-Thread vielleicht 5 — wer jeden
// Render-Frame als Messpunkt nimmt, bekommt entweder 0 oder absurde Werte.
struct PredictPlayer {
    cod::Vec3 dma_pos{};      // Position aus dem letzten DMA-Snapshot
    cod::Vec3 vel{};          // Units pro Sekunde
    cod::Vec3 render_pos{}, render_head{};
    DWORD dma_stamp = 0;      // wann dieser DMA-Snapshot geschrieben wurde
    uint32_t seen_gen = 0;    // welche Generation wir zuletzt verarbeitet haben
    bool active = false;
};
static PredictPlayer g_pred[cod::kMaxSlots]{};

static void update_predictions(const FrameSnap& snap) {
    const DWORD now = GetTickCount();

    // Gemessenen DMA-Abstand mitfuehren und die Extrapolation daran deckeln.
    // Fester Deckel passt nie: zu klein -> Box haengt hinterher, zu gross -> sie
    // schiesst ueber. 2x der gemessene Abstand ueberbrueckt genau eine verpasste
    // Messung und nicht mehr.
    static uint32_t last_gen = 0;
    static DWORD last_stamp = 0;
    static float dma_interval = 0.05f; // Startwert 50ms, regelt sich ein
    if (snap.gen != last_gen) {
        if (last_stamp != 0 && snap.stamp > last_stamp) {
            const float iv = (float)(snap.stamp - last_stamp) / 1000.0f;
            if (iv > 0.001f && iv < 0.5f) dma_interval = dma_interval * 0.8f + iv * 0.2f;
        }
        last_stamp = snap.stamp;
        last_gen = snap.gen;
    }
    float ahead_cap = dma_interval * 2.0f;
    if (ahead_cap < 0.02f) ahead_cap = 0.02f;
    if (ahead_cap > 0.15f) ahead_cap = 0.15f;

    for (int i = 0; i < cod::kMaxSlots; ++i) {
        const auto& pl = snap.players[i];
        auto& pr = g_pred[i];
        if (!pl.valid) { pr.active = false; pr.seen_gen = 0; continue; }

        if (!pr.active) {
            // Erstes Mal gesehen: Position uebernehmen, noch keine Geschwindigkeit
            pr.dma_pos = pl.pos; pr.vel = {};
            pr.dma_stamp = snap.stamp; pr.seen_gen = snap.gen; pr.active = true;
        } else if (snap.gen != pr.seen_gen) {
            // Neuer DMA-Snapshot: jetzt (und NUR jetzt) Geschwindigkeit messen
            const float dt = (float)(snap.stamp - pr.dma_stamp) / 1000.0f;
            if (dt > 0.005f && dt < 1.0f) {
                cod::Vec3 v = { (pl.pos.x - pr.dma_pos.x) / dt,
                                (pl.pos.y - pr.dma_pos.y) / dt,
                                (pl.pos.z - pr.dma_pos.z) / dt };
                // Teleport/Respawn abfangen: >1200 u/s ist kein Laufen
                const float sp2 = v.x*v.x + v.y*v.y + v.z*v.z;
                if (sp2 > 1200.0f*1200.0f) v = {};
                // Richtungswechsel: wenn dot(old_vel, new_vel) < 0 → Spieler hat
                // umgedreht oder gestoppt. Velocity nullen statt durchglaetten,
                // sonst schiesst die Box in die alte Richtung ueber.
                const float dot = pr.vel.x * v.x + pr.vel.y * v.y;
                if (dot < 0.0f) {
                    pr.vel = {}; // hard reset bei Richtungswechsel
                } else {
                    pr.vel.x = pr.vel.x * 0.3f + v.x * 0.7f;
                    pr.vel.y = pr.vel.y * 0.3f + v.y * 0.7f;
                    pr.vel.z = pr.vel.z * 0.3f + v.z * 0.7f;
                }
            } else {
                pr.vel = {};
            }
            pr.dma_pos = pl.pos;
            pr.dma_stamp = snap.stamp;
            pr.seen_gen = snap.gen;
        }

        // Jeden Render-Frame: vom letzten DMA-Stand aus vorwaerts rechnen
        float ahead = (float)(now - pr.dma_stamp) / 1000.0f;
        if (ahead < 0.0f) ahead = 0.0f;
        if (ahead > ahead_cap) ahead = ahead_cap;
        pr.render_pos = { pr.dma_pos.x + pr.vel.x * ahead,
                          pr.dma_pos.y + pr.vel.y * ahead,
                          pr.dma_pos.z + pr.vel.z * ahead };
        // Kopfhoehe aus den echten Daten ableiten statt fest +70: mit Bones stimmt
        // sie in jeder Haltung, ohne Bones bleibt es die Stehend-Naeherung.
        float head_dz = pl.head_pos.z - pl.pos.z;
        if (!(head_dz > 10.0f && head_dz < 90.0f)) head_dz = 70.0f;
        pr.render_head = { pr.render_pos.x, pr.render_pos.y, pr.render_pos.z + head_dz };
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
    std::uint64_t ci = 0, cb = 0, bb = 0;
    DWORD last_decrypt = 0;
    int cycle = 0;
    // Bone-Indices werden einmal pro Session aufgeloest (get_bone_index kostet 2 Reads
    // pro Bone, das Ergebnis ist pro Build stabil). -1 = noch nicht aufgeloest.
    // Reihenfolge passt zu PlayerSnap::bones: [0]=pelvis [3]=chest [4]=neck [5]=head
    int bone_idx_resolved[4] = { -1, -1, -1, -1 };          // pelvis, chest, neck, head
    const uintptr_t bone_raw[4] = { cod::bone::pelvis, cod::bone::chest,
                                    cod::bone::neck,   cod::bone::head };
    const int bone_dst[4] = { 0, 3, 4, 5 };                 // Index in PlayerSnap::bones
    bool bones_online = false;
    uint32_t g_dma_gen = 0;
    DWORD cycle_ms_sum = 0, last_perf_log = GetTickCount();
    int cycle_ms_n = 0;
    DL("[DMA] entering while loop...");

    while (g_running) {
        const DWORD cycle_start = GetTickCount();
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
            // bone_base: inert solange die RVAs in decrypt_bone_base nicht zum Build
            // passen — dann kommt kein Heap-Pointer raus und der ESP faellt auf die
            // +70-Naeherung zurueck. Kein Risiko, nur ein Read alle 2s.
            bb = cod::decrypt_bone_base(safe_read, nullptr, g_base, g_peb);
            if (!cod::is_heap(bb)) bb = 0;
            last_decrypt = now;
            if (cycle < 5) { char b[120]; snprintf(b,sizeof(b),"[DMA]  ci=0x%llX cb=0x%llX bb=0x%llX",
                (unsigned long long)ci,(unsigned long long)cb,(unsigned long long)bb); DL(b); }
        }

        // Bone-Indices einmalig aufloesen, sobald bone_base steht.
        // bone_idx_tried verhindert, dass ein Fehlschlag jeden Zyklus 8 Reads kostet.
        static bool bone_idx_tried = false;
        if (bb && !bone_idx_tried) {
            bone_idx_tried = true;
            bool ok = true;
            for (int k = 0; k < 4; ++k) {
                const uint16_t ri = cod::get_bone_index(safe_read, nullptr, g_base, (uint32_t)bone_raw[k]);
                if (ri == 0 || ri > 0x400) { ok = false; break; } // unplausibel -> Bones aus
                bone_idx_resolved[k] = (int)ri;
            }
            bones_online = ok;
            char b[120]; snprintf(b,sizeof(b),"[DMA]  bone idx: pelvis=%d chest=%d neck=%d head=%d online=%d",
                bone_idx_resolved[0], bone_idx_resolved[1], bone_idx_resolved[2], bone_idx_resolved[3], (int)ok);
            DL(b);
            if (!ok) for (int k = 0; k < 4; ++k) bone_idx_resolved[k] = -1;
        }
        if (!cod::is_heap(ci) || !cod::is_heap(cb)) { if(cycle<5) DL("[DMA]  ci/cb invalid, skip"); Sleep(10); ++cycle; continue; }
        if (cycle < 5) DL("[DMA]  refdef+cam (scatter-paired)...");
        // RefDef + Camera in EINEM Scatter lesen: wenn sie getrennt gelesen werden,
        // aendert das Spiel die Achsen zwischen den Reads → alle Boxen springen beim Drehen.
        snap.cam_pos = {}; snap.cam_yaw = 0;
        {
            // Step 1: beide Pointer in einem Scatter
            cod::Key3 rd_enc{};
            uint64_t camBase_val = 0;
            auto sc_ptr = safe_scatter_init();
            if (sc_ptr) {
                safe_scatter_prep(sc_ptr, g_base + cod::globals::ref_def, 12, (PBYTE)&rd_enc);
                safe_scatter_prep(sc_ptr, g_base + cod::camera::base, 8, (PBYTE)&camBase_val);
                safe_scatter_execute(sc_ptr);
                safe_scatter_close(sc_ptr);
            }

            // RefDef pointer decrypt (reine Mathe, kein DMA)
            uint64_t rp = 0;
            {
                const uint64_t addr = g_base + cod::globals::ref_def;
                const uint64_t a0 = (uint64_t)rd_enc.ref2 ^ addr;
                const uint64_t a4 = (uint64_t)rd_enc.ref2 ^ (addr + 4);
                const uint32_t lower = (uint32_t)((uint32_t)rd_enc.ref0 ^ (uint32_t)(a0 * (a0 + 2)));
                const uint32_t upper = (uint32_t)((uint32_t)rd_enc.ref1 ^ (uint32_t)(a4 * (a4 + 2)));
                const uint64_t p = ((uint64_t)upper << 32) | lower;
                rp = cod::is_heap(p) ? p : 0;
            }

            // Step 2: beide Structs in einem Scatter (gleicher DMA-Moment)
            cod::RefDef rd_val{};
            struct CamBlock { cod::Vec3 pos; cod::Vec2 angles; };
            CamBlock cam_val{};
            bool have_rd = cod::is_heap(rp);
            bool have_cam = (camBase_val != 0 && cod::is_heap(camBase_val));
            if (have_rd || have_cam) {
                auto sc_data = safe_scatter_init();
                if (sc_data) {
                    if (have_rd)
                        safe_scatter_prep(sc_data, rp, (DWORD)sizeof(cod::RefDef), (PBYTE)&rd_val);
                    if (have_cam)
                        safe_scatter_prep(sc_data, camBase_val + cod::camera::pos, (DWORD)sizeof(CamBlock), (PBYTE)&cam_val);
                    safe_scatter_execute(sc_data);
                    safe_scatter_close(sc_data);
                }
            }

            if (rd_val.width > 0 && rd_val.height > 0) snap.refdef = rd_val;
            if (cod::plausible_pos(cam_val.pos)) snap.cam_pos = cam_val.pos;
            snap.cam_yaw = cam_val.angles.y;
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

        // bone_base und name_array werden nicht mehr gelesen: Bone-Indices sind
        // verschluesselt (ungeknackt) und der name_index-Offset stimmt nicht.
        // Beides pro Zyklus zu lesen hat nur DMA-Zeit gekostet.

        if (cycle < 5) DL("[DMA]  scatter1...");
        // === Spieler (Scatter-Read: 2 Batches statt ~3000 einzelne Reads) ===
        snap.player_count = 0;

        // --- Phase 1: valid + team + pos_ptr fuer alle Slots in einem Scatter ---
        struct SlotData { uint8_t valid; uint8_t team; uint64_t pos_ptr; };
        SlotData slots[cod::kMaxSlots] = {};

        // team und pos-Zeiger liegen dicht beieinander (0x88C / 0x8B0): als ein
        // Block lesen statt als zwei Eintraege halbiert die Scatter-Eintraege.
        // Die Offsets sind zur Laufzeit aenderbar (Autoupdate), daher kein constexpr.
        constexpr size_t kTeamPosCap = 256;
        const size_t teampos_len = (cod::player::pos > cod::player::team &&
                                    cod::player::pos - cod::player::team + 8 <= kTeamPosCap)
                                 ? (size_t)(cod::player::pos - cod::player::team) + 8 : 0;
        const size_t pos_in_block = teampos_len ? (size_t)(cod::player::pos - cod::player::team) : 0;
        static uint8_t teampos[cod::kMaxSlots][kTeamPosCap];
        memset(teampos, 0, sizeof(teampos));

        // player::size ist 0x3080 — jeder Slot liegt auf eigenen Pages. Alle 200 Slots
        // jeden Zyklus zu lesen sind ~400 Page-Fetches (~1.6 MB) fuer typisch 20-60
        // belegte Slots. Darum: voller valid-Scan nur alle 8 Zyklen, dazwischen nur
        // die zuletzt belegten. Ein neu gespawnter Spieler kommt max. 8 Zyklen spaeter.
        static bool slot_occupied[cod::kMaxSlots] = {};
        const bool full_scan = (cycle % 8 == 0);

        auto scatter1 = safe_scatter_init();
        if (scatter1) {
            for (int i = 0; i < cod::kMaxSlots; ++i) {
                if (i == snap.local_idx) continue;
                if (!full_scan && !slot_occupied[i]) continue;
                auto pa = cb + (std::uint64_t)i * cod::player::size;
                safe_scatter_prep(scatter1, pa + cod::player::valid, 1, (PBYTE)&slots[i].valid);
                if (teampos_len) {
                    safe_scatter_prep(scatter1, pa + cod::player::team, (DWORD)teampos_len, (PBYTE)teampos[i]);
                } else { // Offsets passen nicht zusammen: getrennt lesen
                    safe_scatter_prep(scatter1, pa + cod::player::team, 1, (PBYTE)&slots[i].team);
                    safe_scatter_prep(scatter1, pa + cod::player::pos, 8, (PBYTE)&slots[i].pos_ptr);
                }
            }
            safe_scatter_execute(scatter1);
            safe_scatter_close(scatter1);
            if (teampos_len) {
                for (int i = 0; i < cod::kMaxSlots; ++i) {
                    if (!full_scan && !slot_occupied[i]) continue;
                    slots[i].team = teampos[i][0];
                    memcpy(&slots[i].pos_ptr, &teampos[i][pos_in_block], 8);
                }
            }
            // Belegung nur im vollen Scan neu setzen; dazwischen darf ein Slot
            // ausfallen (valid=0) ohne dass er bis zum naechsten Scan verschwindet.
            if (full_scan) {
                for (int i = 0; i < cod::kMaxSlots; ++i) slot_occupied[i] = (slots[i].valid != 0);
            }
        }

        // --- Phase 2: Positionen der gueltigen Spieler ---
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

        // Scatter2: Positionen + name_index + stance der gueltigen Spieler
        cod::Vec3 pos_buf[cod::kMaxSlots] = {};
        int32_t nameidx_buf[cod::kMaxSlots];
        uint8_t stance_buf[cod::kMaxSlots] = {};
        for (int i = 0; i < cod::kMaxSlots; ++i) nameidx_buf[i] = -1;
        auto scatter2 = safe_scatter_init();
        if (scatter2) {
            for (int v = 0; v < valid_count; ++v) {
                auto& vs = valid_slots[v];
                safe_scatter_prep(scatter2, vs.pos_ptr + cod::player::pos_data, 12, (PBYTE)&pos_buf[vs.idx]);
                if (cod::player::name_index)
                    safe_scatter_prep(scatter2, vs.pa + cod::player::name_index, 4, (PBYTE)&nameidx_buf[vs.idx]);
                // Inert solange player::stance == 0. Traegst du den Offset ein,
                // greift die Haltungs-Hoehe sofort — ohne weitere Codeaenderung.
                if (cod::player::stance)
                    safe_scatter_prep(scatter2, vs.pa + cod::player::stance, 1, (PBYTE)&stance_buf[vs.idx]);
            }
            safe_scatter_execute(scatter2);
            safe_scatter_close(scatter2);
        }

        // --- Scatter3: Name + Health aus dem name_array ---
        // Bisher hart auf health=150 / name="" gesetzt, dadurch hat die Healthbar nie
        // gezeichnet (sie haengt an pl.name[0]) und Namen nie. name_array::ptr ist
        // unbestaetigt, deshalb wird jeder Eintrag hart validiert und sonst verworfen.
        constexpr size_t kNameEntry = 0xD0;
        static uint8_t name_ent[cod::kMaxSlots][kNameEntry];
        bool have_names = false;
        if (cod::name_array::ptr && cod::name_array::size == kNameEntry) {
            const uint64_t na = cod::rd<uint64_t>(safe_read, nullptr, g_base + cod::name_array::ptr);
            if (cod::is_heap(na)) {
                memset(name_ent, 0, sizeof(name_ent));
                auto scatter3 = safe_scatter_init();
                if (scatter3) {
                    for (int v = 0; v < valid_count; ++v) {
                        const int i = valid_slots[v].idx;
                        const int ni = nameidx_buf[i];
                        if (ni < 0 || ni >= cod::kMaxSlots) continue;
                        safe_scatter_prep(scatter3, na + (uint64_t)ni * kNameEntry,
                                          (DWORD)kNameEntry, (PBYTE)name_ent[i]);
                    }
                    safe_scatter_execute(scatter3);
                    safe_scatter_close(scatter3);
                    have_names = true;
                }
            }
        }

        // --- Ergebnis zusammenbauen ---
        int dbg_bad_pos = 0, dbg_dead = 0, dbg_far = 0;
        for (int v = 0; v < valid_count; ++v) {
            const int i = valid_slots[v].idx;
            auto& pl = snap.players[i];
            const cod::Vec3& p = pos_buf[i];
            if (cycle < 2 && v < 3) {
                char pb[160]; snprintf(pb,sizeof(pb),"[DMA]  raw[%d] pos=(%.1f,%.1f,%.1f) posptr=0x%llX",
                    i, p.x, p.y, p.z, (unsigned long long)valid_slots[v].pos_ptr);
                DL(pb);
            }
            if (!cod::plausible_pos(p)) { dbg_bad_pos++; continue; }
            // Sprung-Filter gegen stale-Pointer-Dereference aus Phase1/Phase2-Race.
            // 400 Units: Fahrzeuge schaffen ~1000 u/s, bei 200ms Zyklus sind das 200.
            // Nach 2 Rejects wird akzeptiert (echter Teleport/Redeploy).
            if (g_stale[i].reject_jump(p, 400.0f)) { dbg_bad_pos++; continue; }
            // Stale-Check: Position eingefroren = tot oder vom Server nicht mehr gestreamt
            g_stale[i].update(p);
            if (g_stale[i].is_stale()) { dbg_dead++; continue; }
            const float dist = cod::plausible_pos(snap.cam_pos) ? cod::dist_m(snap.cam_pos, p) : 0;
            if (dist > (float)zx::i_espdist || dist < 1.0f) { dbg_far++; continue; }

            pl.valid = true;
            pl.team = slots[i].team;
            pl.pos = p;
            // Kopfhoehe: Bones ueberschreiben das spaeter, falls sie stehen.
            // Mit stance-Offset schon hier richtig, sonst Stehend-Naeherung.
            float hz = 70.0f;
            if (cod::player::stance) {
                switch (stance_buf[i]) {
                    case 1: hz = 45.0f; break; // geduckt
                    case 2: hz = 22.0f; break; // liegend
                    default: hz = 70.0f; break; // stehend
                }
            }
            pl.head_pos = { p.x, p.y, p.z + hz };
            pl.dist = dist;
            pl.health = 150;
            pl.name[0] = '\0';
            pl.has_bones = false; // Bone-Matrix verschluesselt, Aimbot nutzt Z-Fallback

            // Name + Health uebernehmen, aber nur wenn der Eintrag sich selbst bestaetigt:
            // entry_index muss zum gelesenen name_index passen, Health in Band 0-250,
            // Name druckbares ASCII. Faellt sonst auf die Defaults oben zurueck.
            if (have_names && nameidx_buf[i] >= 0) {
                const uint8_t* e = name_ent[i];
                int32_t e_idx = 0; memcpy(&e_idx, e + cod::name_array::entry_index, 4);
                int32_t e_hp  = 0; memcpy(&e_hp,  e + cod::name_array::entry_health, 4);
                if (e_idx == nameidx_buf[i] && e_hp >= 0 && e_hp <= 250) {
                    const char* src = (const char*)(e + cod::name_array::entry_name);
                    int n = 0;
                    while (n < 36 && src[n] >= 0x20 && src[n] <= 0x7E) ++n;
                    if (n >= 2 && (n == 36 || src[n] == '\0')) { // sauber terminierter Klartext
                        memcpy(pl.name, src, (size_t)n); pl.name[n] = '\0';
                        pl.health = e_hp;
                    }
                }
            }
            ++snap.player_count;
        }

        // --- Bones: echte Kopf-/Koerperposition statt pos.z + 70 ---
        // Zwei Scatter: erst die Matrix-Zeiger, dann je Bone ein 0x30-Block.
        // Die drei Floats liegen bei +0x0C/+0x1C/+0x2C und sind relativ zu pos.
        // Faellt komplett aus wenn bone_base oder die Indices nicht stehen.
        if (bones_online && bb && valid_count > 0) {
            uint64_t mtx[cod::kMaxSlots] = {};
            auto sc_mtx = safe_scatter_init();
            if (sc_mtx) {
                for (int v = 0; v < valid_count; ++v) {
                    const int i = valid_slots[v].idx;
                    if (!snap.players[i].valid) continue;
                    const uint64_t bp = bb + (uint64_t)i * cod::bone::size;
                    if (!cod::is_heap(bp)) continue;
                    safe_scatter_prep(sc_mtx, bp + cod::bone::offset, 8, (PBYTE)&mtx[i]);
                }
                safe_scatter_execute(sc_mtx);
                safe_scatter_close(sc_mtx);
            }

            static uint8_t bone_blk[cod::kMaxSlots][4][0x30];
            memset(bone_blk, 0, sizeof(bone_blk));
            auto sc_bone = safe_scatter_init();
            if (sc_bone) {
                for (int v = 0; v < valid_count; ++v) {
                    const int i = valid_slots[v].idx;
                    if (!snap.players[i].valid || !cod::is_heap(mtx[i])) continue;
                    for (int k = 0; k < 4; ++k)
                        safe_scatter_prep(sc_bone, mtx[i] + (uint64_t)bone_idx_resolved[k] * 0x20,
                                          0x30, (PBYTE)bone_blk[i][k]);
                }
                safe_scatter_execute(sc_bone);
                safe_scatter_close(sc_bone);
            }

            for (int v = 0; v < valid_count; ++v) {
                const int i = valid_slots[v].idx;
                auto& pl = snap.players[i];
                if (!pl.valid || !cod::is_heap(mtx[i])) continue;
                bool all_ok = true;
                cod::Vec3 got[4];
                for (int k = 0; k < 4 && all_ok; ++k) {
                    float bx, by, bz;
                    memcpy(&bx, bone_blk[i][k] + 0x0C, 4);
                    memcpy(&by, bone_blk[i][k] + 0x1C, 4);
                    memcpy(&bz, bone_blk[i][k] + 0x2C, 4);
                    // Bones sind Offsets zum Spieler-Origin: alles ueber 200 Units
                    // ist Muell (falscher Index oder stale Matrix).
                    if (!std::isfinite(bx) || !std::isfinite(by) || !std::isfinite(bz) ||
                        std::fabs(bx) > 200.0f || std::fabs(by) > 200.0f || std::fabs(bz) > 200.0f) {
                        all_ok = false; break;
                    }
                    got[k] = { pl.pos.x + bx, pl.pos.y + by, pl.pos.z + bz };
                }
                // Kopf muss ueber dem Becken liegen, sonst stimmt die Zuordnung nicht
                if (all_ok && got[3].z > got[0].z + 10.0f) {
                    for (int k = 0; k < 4; ++k) pl.bones[bone_dst[k]] = got[k];
                    pl.head_pos = got[3];
                    pl.has_bones = true;
                }
            }
        }

        // --- World ESP: inkrementell scannen (512 loot + 256 entities pro DMA-Zyklus) ---
        // Vorher: alles auf einmal alle 500ms → 6000+ reads blockieren den Thread 100ms+
        // Jetzt: kleine Haeppchen pro Zyklus, voller Scan in ~8 Zyklen, kein Stall.
        static WorldItem world_build[FrameSnap::MAX_WORLD]{};  // Aufbau-Buffer
        static int world_build_count = 0;
        static int world_loot_cursor = 0;    // 0..4095
        static int world_ent_cursor = 0;     // 0..2047
        static uint64_t world_loot_base_cached = 0;
        static bool world_scan_active = false;
        constexpr int LOOT_CHUNK = 512;
        constexpr int ENT_CHUNK = 256;

        static WorldItem world_cache[FrameSnap::MAX_WORLD]{};
        static int world_cache_count = 0;

        if (zx::b_world && snap.valid) {
            const cod::Vec3& worg = snap.cam_pos;
            const float max_wd = (float)zx::i_world_dist;

            // Neuen Scan starten wenn keiner laeuft
            if (!world_scan_active) {
                world_scan_active = true;
                world_build_count = 0;
                world_loot_cursor = 0;
                world_ent_cursor = 0;
                world_loot_base_cached = cod::rd<uint64_t>(safe_read, nullptr, g_base + cod::loot::ptr);
            }

            // Loot-Chunk scannen
            if (world_loot_cursor < 4096 && cod::is_heap(world_loot_base_cached)) {
                const int end = (world_loot_cursor + LOOT_CHUNK < 4096) ? world_loot_cursor + LOOT_CHUNK : 4096;
                for (int li = world_loot_cursor; li < end && world_build_count < FrameSnap::MAX_WORLD; ++li) {
                    const uint64_t entry = world_loot_base_cached + (uint64_t)li * cod::loot::size;
                    const auto v1 = cod::rd<uint8_t>(safe_read, nullptr, entry + cod::loot::valid1);
                    const auto v2 = cod::rd<uint8_t>(safe_read, nullptr, entry + cod::loot::valid2);
                    if (!v1 && !v2) continue;
                    const auto pos = cod::rd<cod::Vec3>(safe_read, nullptr, entry + cod::loot::pos);
                    if (!cod::plausible_pos(pos)) continue;
                    const float dist = cod::dist_m(worg, pos);
                    if (dist > max_wd) continue;
                    const auto iid = cod::rd<uint16_t>(safe_read, nullptr, entry + 0x240);
                    auto& w = world_build[world_build_count];
                    w.pos = pos; w.dist = dist; w.item_id = iid; w.type = 0;
                    if (iid >= 100)      { strncpy(w.label, "Weapon", 15); if (!zx::b_w_weapons) continue; }
                    else if (iid >= 51 && iid <= 70)  { strncpy(w.label, "Ammo", 15);   if (!zx::b_w_ammo) continue; }
                    else if (iid >= 71 && iid <= 80)  { strncpy(w.label, "Cash", 15);   if (!zx::b_w_cash) continue; }
                    else if (iid >= 1 && iid <= 10)   { strncpy(w.label, "Plates", 15); if (!zx::b_w_plates) continue; }
                    else if (iid >= 11 && iid <= 15)  { strncpy(w.label, "Self-Rev", 15); if (!zx::b_w_selfrevive) continue; }
                    else if (iid >= 16 && iid <= 20)  { strncpy(w.label, "Gas Mask", 15); if (!zx::b_w_gasmask) continue; }
                    else if (iid >= 21 && iid <= 50)  { strncpy(w.label, "Killstreak", 15); if (!zx::b_w_killstreaks) continue; }
                    else { strncpy(w.label, "Loot", 15); if (!zx::b_w_crates) continue; }
                    ++world_build_count;
                }
                world_loot_cursor = end;
            }
            // Entity-Chunk scannen (erst wenn loot fertig)
            else if (world_ent_cursor < 2048) {
                const int end = (world_ent_cursor + ENT_CHUNK < 2048) ? world_ent_cursor + ENT_CHUNK : 2048;
                for (int ei = world_ent_cursor; ei < end && world_build_count < FrameSnap::MAX_WORLD; ++ei) {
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
                    auto& w = world_build[world_build_count];
                    w.pos = pos; w.dist = dist; w.item_id = 0; w.type = wt;
                    strncpy(w.label, wl, 15); w.label[15] = '\0';
                    ++world_build_count;
                }
                world_ent_cursor = end;
            }
            // Scan komplett → in Cache uebernehmen, naechsten Scan starten
            else {
                world_cache_count = world_build_count;
                if (world_build_count > 0)
                    memcpy(world_cache, world_build, sizeof(WorldItem) * world_build_count);
                world_scan_active = false;
            }
        }
        // Immer: cache in snap kopieren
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
        // Generation + Zeitstempel: der Render-Thread erkennt daran neue Daten
        snap.gen = ++g_dma_gen;
        snap.stamp = GetTickCount();
        g_front.store(back, std::memory_order_release);

        // Zyklus-Dauer messen — das sagt uns ob ESP ruckelt weil DMA zu langsam ist
        {
            const DWORD dur = snap.stamp - cycle_start;
            cycle_ms_sum += dur; ++cycle_ms_n;
            if (snap.stamp - last_perf_log > 3000) {
                last_perf_log = snap.stamp;
                char pb[128];
                snprintf(pb, sizeof(pb), "[DMA] Zyklus: %lu ms im Schnitt (%.1f Hz), %d Spieler",
                    (unsigned long)(cycle_ms_sum / (cycle_ms_n ? cycle_ms_n : 1)),
                    1000.0f / (float)(cycle_ms_sum / (cycle_ms_n ? cycle_ms_n : 1) + 1),
                    snap.player_count);
                printf("%s\n", pb);
                if (g_dlog) { fprintf(g_dlog, "%s\n", pb); fflush(g_dlog); }
                cycle_ms_sum = 0; cycle_ms_n = 0;
            }
        }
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

        // Gleiche Basis wie das ESP: vorhergesagte Position, sonst zielt der Aimbot
        // woanders hin als die Box steht.
        const auto& pr = g_pred[i];
        const cod::Vec3 base = pr.active ? pr.render_pos : pl.pos;
        cod::Vec3 target;
        if (pl.has_bones) {
            // Bone-Hoehe relativ zum Origin nehmen und auf die vorhergesagte
            // Position legen — der Bone selbst ist vom letzten DMA-Stand.
            const float bz = pl.bones[bone_snap_idx].z - pl.pos.z;
            target = { base.x, base.y, base.z + ((bz > 5.0f && bz < 90.0f) ? bz : bone_z_fallback) };
        } else {
            target = { base.x, base.y, base.z + bone_z_fallback };
        }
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
    // Windows-Timer auf 1ms: ohne das schlaeft Sleep(1) ~15.6ms (Default-Granularitaet)
    // und deckelt den DMA-Thread auf ~64 Hz, egal wie schnell die Karte ist.
    timeBeginPeriod(1);
    // DMA-Thread darf nicht vom Render-Thread verdraengt werden (nur 2 Kerne).
    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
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
    SetThreadPriority(dma_thr.native_handle(), THREAD_PRIORITY_ABOVE_NORMAL);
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
        // Prediction VOR dem Aimbot und ausserhalb des ESP-Zweigs: sonst zielt der
        // Aimbot auf rohe DMA-Positionen waehrend die Box die vorhergesagte zeigt,
        // und beim ESP-Ausschalten friert dma_stamp ein → Boxen fliegen beim Einschalten weg.
        if (snap.valid) update_predictions(snap);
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
                const auto& pr = g_pred[i];
                if (!pr.active) continue;

                // Benutze vorhergesagte Positionen (velocity prediction)
                esp::Vec2i sf{}, sh{};
                if (!esp::w2s_cam(snap.refdef, org, pr.render_pos, sf)) continue;
                if (!esp::w2s_cam(snap.refdef, org, pr.render_head, sh)) continue;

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

                // Mittelpunkt zwischen Kopf- und Fuss-Projektion: perspektivisch liegen
                // die beiden X nicht uebereinander. Nur sh.x zu nehmen verschiebt die
                // Box seitlich — sichtbar bei Nahdistanz und am Bildschirmrand.
                float box_cx = (sh.x + sf.x) * 0.5f;

                if (bh >= 2.0f) {
                    float bw = bh * 0.42f;
                    esp::Box2D box = { box_cx - bw*0.5f, sh.y, bw, bh, true };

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
                    // Healthbar nur wenn echte Werte vorliegen — sonst steht bei
                    // jedem Gegner ein voller Balken, der nichts aussagt.
                    if (zx::b_esp_health && pl.name[0]) esp::draw_healthbar(dl, box, pl.health, 150);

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

                // Skeleton entfaellt: die Bone-Matrix-Indices sind verschluesselt
                // und ohne den entschluesselten Index kommen nur Muellpositionen
                // heraus. Stattdessen ein Kopfkreis aus der Boxhoehe — der sitzt
                // richtig, weil er nur aus Kopf- und Fusspunkt abgeleitet wird.
                if (zx::b_esp_head_dot && bh >= 12.0f) {
                    const float hr = bh * 0.085f;
                    const ImVec2 hc(box_cx, sh.y + hr);
                    ImU32 hcol = apply_alpha(esp::col4(zx::b_esp_skel_col), da);
                    dl->AddCircle(hc, hr, apply_alpha(IM_COL32(0, 0, 0, 120), da), 16, zx::f_skel_thick + 1.2f);
                    dl->AddCircle(hc, hr, hcol, 16, zx::f_skel_thick);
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
    timeEndPeriod(1);
    return 0;
}
