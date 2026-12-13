// Zintix COD: ESP mit DMA-Thread (Rendering blockiert nicht).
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
#include "ESP/OffsetSync.h"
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

// DMA read
static bool dma_read(void* c, std::uint64_t addr, void* dst, std::size_t size)
{
    (void)c;
    if (!g_vmm || !dst || !size || addr < 0x10000 || addr > 0x7FFFFFFFFFFFull) return false;
    DWORD n = 0;
    return VMMDLL_MemReadEx(g_vmm, g_pid, addr, (PBYTE)dst, (DWORD)size, &n, VMMDLL_FLAG_NOCACHE) && n == size;
}

// ===== Double-Buffer: DMA schreibt in back, Render liest front =====
struct PlayerData {
    bool valid; int team; cod::Vec3 pos; float dist; int health;
};

struct EspSnapshot {
    PlayerData players[155];
    int player_count;
    cod::RefDef refdef;
    cod::Vec3 cam_pos;
    int local_idx, local_team;
    bool valid;
};

static EspSnapshot g_snap[2]{}; // double buffer
static std::atomic<int> g_front{0};  // render liest g_snap[g_front]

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

        if (!cod::is_heap(ci) || !cod::is_heap(cb)) {
            Sleep(10);
            continue;
        }

        // RefDef
        auto rp = cod::get_refdef_ptr(dma_read, nullptr, g_base);
        if (cod::is_heap(rp)) {
            auto rd = cod::rd<cod::RefDef>(dma_read, nullptr, rp);
            if (rd.width > 0 && rd.height > 0) snap.refdef = rd;
        }

        // Camera
        snap.cam_pos = {};
        auto camBase = cod::rd<std::uint64_t>(dma_read, nullptr, g_base + cod::camera::base);
        if (camBase != 0 && cod::is_heap(camBase)) {
            auto cam = cod::rd<cod::Vec3>(dma_read, nullptr, camBase + cod::camera::pos);
            if (cod::plausible_pos(cam)) snap.cam_pos = cam;
        }

        // Local index + team
        snap.local_idx = cod::read_local_index(dma_read, nullptr, ci);
        snap.local_team = 0;
        if (snap.local_idx >= 0 && snap.local_idx < 155) {
            auto lp = cb + (std::uint64_t)snap.local_idx * cod::player::size;
            snap.local_team = cod::rd<std::uint8_t>(dma_read, nullptr, lp + cod::player::team);

            // Camera fallback
            if (!cod::plausible_pos(snap.cam_pos)) {
                auto pp = cod::rd<std::uint64_t>(dma_read, nullptr, lp + cod::player::pos);
                if (cod::is_heap(pp)) {
                    auto pos = cod::rd<cod::Vec3>(dma_read, nullptr, pp + cod::player::pos_data);
                    if (cod::plausible_pos(pos)) { pos.z += 60.0f; snap.cam_pos = pos; }
                }
            }
        }

        // Alle Spieler lesen
        snap.player_count = 0;
        for (int i = 0; i < 155; ++i) {
            auto& pl = snap.players[i];
            pl.valid = false;
            if (i == snap.local_idx) continue;

            auto pa = cb + (std::uint64_t)i * cod::player::size;
            if (!cod::rd<std::uint8_t>(dma_read, nullptr, pa + cod::player::valid)) continue;

            int team = cod::rd<std::uint8_t>(dma_read, nullptr, pa + cod::player::team);
            if (team == snap.local_team && team != 0 && zx::b_ignore_team) continue;

            auto pp = cod::rd<std::uint64_t>(dma_read, nullptr, pa + cod::player::pos);
            if (!cod::is_heap(pp)) continue;
            auto pos = cod::rd<cod::Vec3>(dma_read, nullptr, pp + cod::player::pos_data);
            if (!cod::plausible_pos(pos)) continue;

            float dist = cod::plausible_pos(snap.cam_pos) ? cod::dist_m(snap.cam_pos, pos) : 0;
            if (dist > (float)zx::i_espdist || dist < 1.0f) continue;

            pl.valid = true;
            pl.team = team;
            pl.pos = pos;
            pl.dist = dist;
            pl.health = 100;
            ++snap.player_count;
        }

        if (cod::plausible_pos(snap.cam_pos) && snap.refdef.width > 0) snap.valid = true;

        // Swap: render sieht jetzt den neuen Snapshot
        g_front.store(back, std::memory_order_release);
        // kein Sleep — sofort naechsten Scan starten
    }
    printf("[DMA-Thread] Beendet\n");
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

    zx::i_dma_state = 0;
    zx::i_aimdev_state = 0;

    // Monitor
    g_screen_w = GetSystemMetrics(SM_CXSCREEN);
    g_screen_h = GetSystemMetrics(SM_CYSCREEN);
    int sx = 0, sy = 0;
    if (GetSystemMetrics(SM_CMONITORS) > 1) {
        sx = g_screen_w;
        g_screen_w = 1920; g_screen_h = 1080;
    }
    printf("[MONITOR] Overlay: %dx%d at (%d,%d)\n", g_screen_w, g_screen_h, sx, sy);

    // DMA
    printf("[DMA] Verbinde...\n");
    LPSTR args[] = { (LPSTR)"", (LPSTR)"-device", (LPSTR)"fpga://algo=0" };
    g_vmm = VMMDLL_Initialize(3, args);
    if (!g_vmm) { printf("[DMA] FEHLER: VMM init\n"); return 1; }
    if (!VMMDLL_PidGetFromName(g_vmm, (LPSTR)"cod.exe", &g_pid) || !g_pid) {
        printf("[DMA] FEHLER: cod.exe nicht gefunden\n"); return 1;
    }
    PVMMDLL_MAP_MODULEENTRY mod = nullptr;
    VMMDLL_Map_GetModuleFromNameU(g_vmm, g_pid, (LPSTR)"cod.exe", &mod, 0);
    if (!mod) { printf("[DMA] FEHLER: Modul\n"); return 1; }
    g_base = mod->vaBase; VMMDLL_MemFree(mod);
    VMMDLL_PROCESS_INFORMATION pi{}; SIZE_T cb = sizeof(pi);
    pi.magic = VMMDLL_PROCESS_INFORMATION_MAGIC; pi.wVersion = VMMDLL_PROCESS_INFORMATION_VERSION;
    VMMDLL_ProcessGetInformation(g_vmm, g_pid, &pi, &cb);
    g_peb = pi.win.vaPEB;
    printf("[DMA] OK: pid=%lu base=0x%llX peb=0x%llX\n", g_pid, (unsigned long long)g_base, (unsigned long long)g_peb);
    zx::i_dma_state = 2;

    // Offset-Autoupdate: PE-Stamp lesen, Profil vom Worker holen, Offsets anwenden
    if (offsetsync::fetch_and_apply(dma_read, nullptr, g_base)) {
        printf("[OFFSET] %s\n", offsetsync::g_status);
    } else {
        printf("[OFFSET] %s — verwende kompilierte Offsets\n", offsetsync::g_status);
    }

    // Overlay
    WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr); wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"ZX";
    RegisterClassExW(&wc);
    g_hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"ZX", L"", WS_POPUP,
        sx, sy, g_screen_w, g_screen_h, nullptr, nullptr, wc.hInstance, nullptr);
    MARGINS mg = { -1,-1,-1,-1 }; DwmExtendFrameIntoClientArea(g_hwnd, &mg);

    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2; sd.BufferDesc.Width = g_screen_w; sd.BufferDesc.Height = g_screen_h;
    sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.OutputWindow = g_hwnd;
    sd.SampleDesc.Count = 1; sd.Windowed = TRUE; sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    D3D_FEATURE_LEVEL fl;
    D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, &sd, &g_swap, &g_dev, &fl, &g_ctx);
    ID3D11Texture2D* bb = nullptr;
    g_swap->GetBuffer(0, IID_PPV_ARGS(&bb));
    g_dev->CreateRenderTargetView(bb, nullptr, &g_rtv); bb->Release();
    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);

    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui_ImplWin32_Init(g_hwnd);
    ImGui_ImplDX11_Init(g_dev, g_ctx);
    zx::ApplyStyle();
    esp::g_overlay_w = g_screen_w;
    esp::g_overlay_h = g_screen_h;
    printf("[READY] INSERT = Menu | Overlay=%dx%d\n", g_screen_w, g_screen_h);

    // DMA-Thread starten
    std::thread dma_thr(dma_thread_fn);

    // ===== RENDER LOOP (kein DMA hier!) =====
    MSG msg{};
    while (true) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) goto done;
            TranslateMessage(&msg); DispatchMessageW(&msg);
        }

        if (GetAsyncKeyState(zx::key_menu) & 1) {
            g_menu = !g_menu;
            LONG ex = GetWindowLongW(g_hwnd, GWL_EXSTYLE);
            if (g_menu) {
                SetWindowLongW(g_hwnd, GWL_EXSTYLE, ex & ~WS_EX_TRANSPARENT & ~WS_EX_NOACTIVATE);
                SetForegroundWindow(g_hwnd); SetFocus(g_hwnd);
            } else {
                SetWindowLongW(g_hwnd, GWL_EXSTYLE, ex | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE);
            }
        }
        ImGui::GetIO().MouseDrawCursor = g_menu;

        // ===== RENDER (liest nur vom Snapshot, kein DMA) =====
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImVec2((float)g_screen_w, (float)g_screen_h));
        ImGui::Begin("##e", nullptr,
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground);
        ImDrawList* dl = ImGui::GetWindowDrawList();

        // Snapshot lesen (lock-free)
        const auto& snap = g_snap[g_front.load(std::memory_order_acquire)];

        char st[128];
        snprintf(st, sizeof(st), "ZINTIX | %d players", snap.player_count);
        dl->AddText(ImVec2(11, 11), IM_COL32(0, 0, 0, 180), st);
        dl->AddText(ImVec2(10, 10), IM_COL32(47, 155, 255, 220), st);

        if (snap.valid) {
            const cod::Vec3& origin = snap.cam_pos;
            int drawn = 0;

            for (int i = 0; i < 155; ++i) {
                const auto& pl = snap.players[i];
                if (!pl.valid) continue;

                cod::Vec3 head = pl.pos; head.z += 70.0f;

                esp::Vec2i sf{}, sh{};
                if (!esp::w2s_cam(snap.refdef, origin, pl.pos, sf)) continue;
                if (!esp::w2s_cam(snap.refdef, origin, head, sh)) continue;

                float bh = sf.y - sh.y;
                if (bh < 0) { bh = -bh; esp::Vec2i t = sf; sf = sh; sh = t; }

                ImU32 col = IM_COL32(255, 50, 50, 255);
                if (pl.team == snap.local_team && pl.team != 0)
                    col = IM_COL32(50, 255, 100, 255);

                dl->AddCircleFilled(ImVec2(sf.x, sf.y), 4.0f, col);

                char db[16]; snprintf(db, sizeof(db), "%.0fm", pl.dist);
                dl->AddText(ImVec2(sf.x + 6, sf.y - 6), IM_COL32(220, 220, 220, 220), db);

                if (bh >= 2.0f) {
                    float bw = bh * 0.42f;
                    dl->AddRect(ImVec2(sh.x - bw/2, sh.y), ImVec2(sh.x + bw/2, sf.y), col, 0, 0, 1.5f);
                }
                ++drawn;
            }
        }

        ImGui::End();
        if (g_menu) zx::Render();

        ImGui::Render();
        float clr[4] = { 0, 0, 0, 0 };
        g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
        g_ctx->ClearRenderTargetView(g_rtv, clr);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_swap->Present(0, 0); // VSync aus = max FPS

        // Topmost halten
        static DWORD lt = 0;
        DWORD now = GetTickCount();
        if (now - lt > 2000) { lt = now; SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE); }
    }

done:
    g_running = false;
    if (dma_thr.joinable()) dma_thr.join();
    ImGui_ImplDX11_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext();
    if (g_rtv) g_rtv->Release(); if (g_swap) g_swap->Release();
    if (g_ctx) g_ctx->Release(); if (g_dev) g_dev->Release();
    if (g_vmm) VMMDLL_Close(g_vmm);
    return 0;
}
