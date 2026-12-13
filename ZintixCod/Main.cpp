// Zintix COD: DMA ESP + Aimbot mit DirectX11 Overlay und ImGui Menu.
// Overlay ist transparent, klickbar nur wenn Menu offen (INSERT).
#include <Windows.h>
#include <dwmapi.h>
#include <d3d11.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <thread>
#include <atomic>
#include <mutex>
#include <string>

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
#include "ESP/Aimbot.h"
#include "ESP/AimDevice.h"
#include "ESP/ConfigSync.h"
#include "UI/zintix_menu.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

// --- DMA context ---
namespace {

struct Ctx { VMM_HANDLE h = nullptr; DWORD pid = 0; };

bool ReadMem(void* c, std::uint64_t addr, void* dst, std::size_t size)
{
    auto* x = static_cast<Ctx*>(c);
    if (!x || !x->h || !dst || !size || addr < 0x10000 || addr > 0x7FFFFFFFFFFFull) return false;
    DWORD n = 0;
    return VMMDLL_MemReadEx(x->h, x->pid, addr, static_cast<PBYTE>(dst), static_cast<DWORD>(size),
        &n, VMMDLL_FLAG_NOCACHE) && n == size;
}

// globals
Ctx             g_ctx{};
std::uint64_t   g_base = 0;
std::uint64_t   g_peb = 0;
esp::EspState   g_state{};       // ESP-Thread schreibt hier
esp::EspState   g_render_state{}; // Render-Thread liest hier (Kopie)
cod::CullTracker g_tracker(0);
std::atomic<bool> g_running{true};
bool            g_menu_open = true;

// overlay
HWND                    g_hwnd = nullptr;
ID3D11Device*           g_device = nullptr;
ID3D11DeviceContext*    g_devctx = nullptr;
IDXGISwapChain*         g_swap = nullptr;
ID3D11RenderTargetView* g_rtv = nullptr;

} // namespace

// --- DMA verbinden ---
bool dma_connect(const char* proc)
{
    printf("[DMA] Versuche Verbindung zu %s...\n", proc);
    zx::i_dma_state = 1; // verbindet

    // Falls VMM schon offen, schliessen
    if (g_ctx.h) { VMMDLL_Close(g_ctx.h); g_ctx.h = nullptr; }
    g_ctx.pid = 0; g_base = 0; g_peb = 0;

    LPSTR args[] = { (LPSTR)"", (LPSTR)"-device", (LPSTR)"fpga://algo=0" };
    g_ctx.h = VMMDLL_Initialize(3, args);
    if (!g_ctx.h) {
        printf("[DMA] VMM konnte nicht gestartet werden (Karte/Treiber?)\n");
        zx::i_dma_state = 0; return false;
    }
    printf("[DMA] VMM verbunden\n");

    if (!VMMDLL_PidGetFromName(g_ctx.h, const_cast<LPSTR>(proc), &g_ctx.pid) || !g_ctx.pid) {
        printf("[DMA] Prozess %s nicht gefunden\n", proc);
        zx::i_dma_state = 0; return false;
    }
    printf("[DMA] PID=%lu\n", g_ctx.pid);

    PVMMDLL_MAP_MODULEENTRY mod = nullptr;
    if (!VMMDLL_Map_GetModuleFromNameU(g_ctx.h, g_ctx.pid, const_cast<LPSTR>(proc), &mod, 0) || !mod) {
        printf("[DMA] Hauptmodul nicht gefunden\n");
        zx::i_dma_state = 0; return false;
    }
    g_base = mod->vaBase;
    VMMDLL_MemFree(mod);

    VMMDLL_PROCESS_INFORMATION info{};
    SIZE_T cb = sizeof(info);
    info.magic = VMMDLL_PROCESS_INFORMATION_MAGIC;
    info.wVersion = VMMDLL_PROCESS_INFORMATION_VERSION;
    if (!VMMDLL_ProcessGetInformation(g_ctx.h, g_ctx.pid, &info, &cb)) {
        printf("[DMA] Prozess-Info fehlgeschlagen\n");
        zx::i_dma_state = 0; return false;
    }
    g_peb = info.win.vaPEB;

    // Build-Check
    const auto lfanew = cod::rd<std::uint32_t>(ReadMem, &g_ctx, g_base + 0x3C);
    const auto stamp  = cod::rd<std::uint32_t>(ReadMem, &g_ctx, g_base + lfanew + 8);
    printf("[DMA] Verbunden: pid=%lu base=0x%llX peb=0x%llX build=0x%08X (erwartet=0x%08llX)\n",
        g_ctx.pid, (unsigned long long)g_base, (unsigned long long)g_peb,
        stamp, (unsigned long long)cod::globals::timestamp);

    // Test-Read: client_info decrypten
    const auto ci_test = cod::decrypt_client_info(ReadMem, &g_ctx, g_base, g_peb);
    printf("[DMA] Test decrypt_client_info = 0x%llX %s\n",
        (unsigned long long)ci_test, cod::is_heap(ci_test) ? "OK" : "FEHLGESCHLAGEN");

    zx::i_dma_state = 2;
    return true;
}

// --- Overlay erstellen ---
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp)) return 0;
    if (msg == WM_DESTROY) { PostQuitMessage(0); return 0; }
    // Klick: wenn Menu offen = klickbar, sonst click-through
    if (msg == WM_NCHITTEST) {
        return g_menu_open ? HTCLIENT : HTTRANSPARENT;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

bool create_overlay(int x, int y, int w, int h)
{
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"ZintixOverlay";
    RegisterClassExW(&wc);

    // NUR WS_EX_TOPMOST + WS_EX_NOACTIVATE. KEIN WS_EX_LAYERED!
    // Transparenz kommt NUR von DwmExtendFrameIntoClientArea + Clear(0,0,0,0)
    g_hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        L"ZintixOverlay", L"Zintix", WS_POPUP,
        x, y, w, h, nullptr, nullptr, wc.hInstance, nullptr);
    if (!g_hwnd) return false;

    // DWM macht per-pixel alpha (KEIN SetLayeredWindowAttributes!)
    MARGINS margins = { -1, -1, -1, -1 };
    DwmExtendFrameIntoClientArea(g_hwnd, &margins);

    // streamproof
    if (zx::b_overlay_streamproof) {
        typedef BOOL(WINAPI* SWDA)(HWND, DWORD);
        auto fn = (SWDA)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowDisplayAffinity");
        if (fn) fn(g_hwnd, 0x11);
    }

    // DirectX 11
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = w;
    sd.BufferDesc.Height = h;
    sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM; // BGRA fuer DWM Kompatibilitaet
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = g_hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    D3D_FEATURE_LEVEL fl;
    if (FAILED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, &sd, &g_swap, &g_device, &fl, &g_devctx))) {
        printf("[ERROR] D3D11 init fehlgeschlagen\n");
        return false;
    }

    ID3D11Texture2D* back = nullptr;
    g_swap->GetBuffer(0, IID_PPV_ARGS(&back));
    g_device->CreateRenderTargetView(back, nullptr, &g_rtv);
    back->Release();

    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
    UpdateWindow(g_hwnd);
    return true;
}

// --- ESP init ---
void init_esp()
{
    g_state.fn = ReadMem;
    g_state.ctx = &g_ctx;
    g_state.base = g_base;
    g_state.peb = g_peb;
    g_state.tracker = &g_tracker;
}

// --- Aimbot ausfuehren ---
void run_aimbot()
{
    if (!zx::b_aimbot || !g_state.valid) return;
    if (!(GetAsyncKeyState(aim::aim_vk()) & 0x8000)) return;

    const auto target = aim::find_target(g_state);
    if (target.slot < 0) return;

    const float cx = static_cast<float>(g_state.refdef.width) * 0.5f;
    const float cy = static_cast<float>(g_state.refdef.height) * 0.5f;
    float dx = target.screen_x - cx;
    float dy = target.screen_y - cy;

    // smoothing
    const float smooth = static_cast<float>(zx::i_smooth) * 0.01f;
    if (smooth > 0.01f) {
        const float factor = 1.0f / (1.0f + smooth * 10.0f);
        dx *= factor;
        dy *= factor;
    }

    // aim speed
    const float speed = static_cast<float>(zx::i_aimspeed) * 0.01f;
    dx *= speed;
    dy *= speed;

    aim::send_move(dx, dy);
}

// --- Monitor-Enumeration ---
struct MonitorInfo { HMONITOR hmon; RECT rc; int idx; };
MonitorInfo g_monitors[8];
int g_monitor_count = 0;
BOOL CALLBACK MonitorEnumProc(HMONITOR hmon, HDC, LPRECT rc, LPARAM) {
    if (g_monitor_count < 8) {
        g_monitors[g_monitor_count] = { hmon, *rc, g_monitor_count };
        g_monitor_count++;
    }
    return TRUE;
}

// --- Main ---
int main(int, char**)
{
    // Console fuer Debug-Output
    AllocConsole();
    FILE* dummy = nullptr;
    freopen_s(&dummy, "CONOUT$", "w", stdout);
    printf("=== ZINTIX COD ===\n");

    // WICHTIG: Status auf 0 setzen (Defaults in zintix_menu.h sind falsch!)
    zx::i_dma_state = 0;     // NICHT verbunden
    zx::i_aimdev_state = 0;  // NICHT verbunden

    // Monitore
    EnumDisplayMonitors(nullptr, nullptr, MonitorEnumProc, 0);
    printf("[MONITOR] %d Monitore:\n", g_monitor_count);
    for (int i = 0; i < g_monitor_count; i++)
        printf("  [%d] %dx%d at (%d,%d)\n", i,
            g_monitors[i].rc.right - g_monitors[i].rc.left,
            g_monitors[i].rc.bottom - g_monitors[i].rc.top,
            g_monitors[i].rc.left, g_monitors[i].rc.top);

    // Monitor waehlen
    int mon_idx = 0;
    if (g_monitor_count > 1 && zx::i_overlay_monitor < g_monitor_count)
        mon_idx = zx::i_overlay_monitor;
    if (g_monitor_count == 0) {
        // Fallback: Primaer-Monitor
        g_monitors[0].rc = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
        g_monitor_count = 1;
    }
    const RECT& mr = g_monitors[mon_idx].rc;
    const int screen_x = mr.left;
    const int screen_y = mr.top;
    const int screen_w = mr.right - mr.left;
    const int screen_h = mr.bottom - mr.top;
    printf("[MONITOR] Overlay: Monitor %d, %dx%d at (%d,%d)\n", mon_idx, screen_w, screen_h, screen_x, screen_y);

    // DMA SYNCHRON verbinden (erster Versuch, blockiert kurz)
    printf("[DMA] Erster Verbindungsversuch...\n");
    dma_connect("cod.exe");

    // DMA Reconnect-Thread (fuer spaeter, wenn Spiel neustartet)
    std::thread dma_thread([] {
        while (g_running) {
            Sleep(zx::i_dma_retry * 1000);
            if (zx::i_dma_state != 2) {
                dma_connect("cod.exe");
            }
        }
    });
    dma_thread.detach();

    // Overlay
    if (!create_overlay(screen_x, screen_y, screen_w, screen_h)) {
        printf("[ERROR] Overlay konnte nicht erstellt werden\n");
        MessageBoxW(nullptr, L"Overlay konnte nicht erstellt werden", L"Zintix", MB_ICONERROR);
        return 1;
    }
    printf("[OVERLAY] Erstellt\n");

    // ImGui
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    ImGui_ImplWin32_Init(g_hwnd);
    ImGui_ImplDX11_Init(g_device, g_devctx);
    zx::ApplyStyle();
    printf("[IMGUI] Initialisiert\n");

    // Aim device (im Hintergrund)
    std::thread aim_thread([] {
        while (g_running) {
            if (zx::i_aimdev != 4 && zx::i_aimdev_state != 2) {
                if (aim::connect_device())
                    zx::i_aimdev_state = 2;
                else
                    zx::i_aimdev_state = 0;
            }
            Sleep(3000);
        }
    });
    aim_thread.detach();

    // Config sync
    cfgsync::start();

    // === ESP/DMA-READ THREAD ===
    // Zwei Geschwindigkeiten:
    //   - Camera: jeden Zyklus (~5 DMA reads, schnell)
    //   - Decrypt: nur alle 2s (~20 reads, langsam)
    //   - Spieler: jeden Zyklus (~1000 reads, langsam aber noetig)
    // Sleep(10) = max 100Hz fuer Camera-Updates
    std::thread esp_thread([] {
        printf("[ESP-THREAD] Gestartet (Batch=%d)\n", esp::BATCH_SIZE);
        while (g_running) {
            if (zx::i_dma_state == 2 && g_base && g_peb) {
                init_esp();

                // 1. Decrypt (nur alle 2s, schnell wenn gecacht)
                esp::update_decrypt(g_state);

                // 2. Camera + lokale Position (IMMER, ~5 reads, <10ms)
                esp::update_camera(g_state);

                // 3. State-Kopie fuer Render (SOFORT nach Camera update!)
                {
                    std::lock_guard<std::mutex> lock(esp::g_swap_mutex);
                    g_render_state = g_state;
                }

                // 4. Spieler-Batch: nur 10 Slots pro Zyklus (~60 reads, <30ms)
                esp::update_players_batch(g_state);

                // 5. Aimbot
                run_aimbot();

                // Debug
                static DWORD lp = 0; DWORD n = GetTickCount();
                if (n - lp > 5000) { lp = n;
                    printf("[ESP] valid=%d lpos=(%.0f,%.0f,%.0f) local=%d team=%d players=%d cursor=%d\n",
                        g_state.valid,
                        g_state.local_pos.x, g_state.local_pos.y, g_state.local_pos.z,
                        g_state.local_index, g_state.local_team,
                        esp::g_player_count, esp::g_scan_cursor);
                }
            }
            Sleep(5); // 5ms pause zwischen batches
        }
        printf("[ESP-THREAD] Beendet\n");
    });
    esp_thread.detach();

    printf("[MAIN] Loop gestartet. INSERT = Menu toggle\n");

    // === MAIN LOOP ===
    MSG msg{};
    while (g_running) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { g_running = false; break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!g_running) break;

        // Menu toggle (INSERT)
        if (GetAsyncKeyState(zx::key_menu) & 1) {
            g_menu_open = !g_menu_open;
            if (g_menu_open) {
                // Klickbar machen: TRANSPARENT entfernen, Fokus holen
                SetWindowLongW(g_hwnd, GWL_EXSTYLE,
                    GetWindowLongW(g_hwnd, GWL_EXSTYLE) & ~WS_EX_TRANSPARENT & ~WS_EX_NOACTIVATE);
                SetForegroundWindow(g_hwnd);
                SetFocus(g_hwnd);
            } else {
                // Click-through: TRANSPARENT + NOACTIVATE
                SetWindowLongW(g_hwnd, GWL_EXSTYLE,
                    GetWindowLongW(g_hwnd, GWL_EXSTYLE) | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE);
            }
            printf("[MENU] %s\n", g_menu_open ? "OFFEN" : "ZU");
        }
        ImGui::GetIO().MouseDrawCursor = g_menu_open;

        // ESP + Aimbot laufen vom DMA-Thread (kein DMA im Render-Thread!)

        // --- RENDER ---
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        // ESP Overlay (immer zeichnen fuer Status)
        {
            ImGui::SetNextWindowPos(ImVec2(0, 0));
            ImGui::SetNextWindowSize(ImVec2(static_cast<float>(screen_w), static_cast<float>(screen_h)));
            ImGui::Begin("##esp", nullptr,
                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground);
            ImDrawList* dl = ImGui::GetWindowDrawList();

            // TEST: feste rote Box in der Mitte — IMMER sichtbar wenn Rendering funktioniert
            dl->AddRect(ImVec2(screen_w/2.0f - 50, screen_h/2.0f - 70),
                        ImVec2(screen_w/2.0f + 50, screen_h/2.0f + 70),
                        IM_COL32(255, 0, 0, 255), 0, 0, 2.0f);
            dl->AddText(ImVec2(screen_w/2.0f - 40, screen_h/2.0f + 75),
                        IM_COL32(255, 0, 0, 255), "TEST BOX");

            // Render-State Kopie (thread-safe lesen)
            esp::EspState rs;
            {
                std::lock_guard<std::mutex> lock(esp::g_swap_mutex);
                rs = g_render_state;
            }

            // ESP (aus stabilem Render-State + Double-Buffer Players)
            if (rs.valid) {
                esp::render_frame(rs, dl);
            }

            // Status oben links
            float sy = 10.0f;
            if (zx::b_watermark) {
                esp::draw_text_shadow(dl, 10.0f, sy, IM_COL32(47, 155, 255, 180), "ZINTIX");
                sy += 18.0f;
            }
            if (zx::b_show_fps) {
                char buf[16]; snprintf(buf, sizeof(buf), "%.0f FPS", io.Framerate);
                esp::draw_text_shadow(dl, 10.0f, sy, IM_COL32(180, 180, 180, 180), buf);
                sy += 18.0f;
            }
            {
                const char* dma_txt[] = { "DMA: Getrennt", "DMA: Verbindet...", "DMA: Verbunden" };
                ImU32 dma_col[] = { IM_COL32(255, 80, 80, 200), IM_COL32(255, 200, 50, 200), IM_COL32(50, 255, 100, 200) };
                int ds = zx::i_dma_state; if (ds < 0) ds = 0; if (ds > 2) ds = 2;
                esp::draw_text_shadow(dl, 10.0f, sy, dma_col[ds], dma_txt[ds]);
                sy += 18.0f;
                char buf[128];
                snprintf(buf, sizeof(buf), "ESP: %s | players=%d | lpos=(%.0f,%.0f,%.0f)",
                    rs.valid ? "OK" : "WARTET", esp::g_player_count,
                    rs.local_pos.x, rs.local_pos.y, rs.local_pos.z);
                esp::draw_text_shadow(dl, 10.0f, sy,
                    rs.valid ? IM_COL32(50, 255, 100, 200) : IM_COL32(255, 200, 50, 200), buf);
            }
            ImGui::End();
        }

        // Menu
        if (g_menu_open) {
            zx::Render();
        }

        ImGui::Render();
        const float clear[4] = { 0.0f, 0.0f, 0.0f, 0.0f }; // transparent!
        g_devctx->OMSetRenderTargets(1, &g_rtv, nullptr);
        g_devctx->ClearRenderTargetView(g_rtv, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_swap->Present(1, 0); // VSync AN fuer stabiles Rendering

        // Overlay immer oben halten
        static DWORD last_topmost = 0;
        DWORD tn = GetTickCount();
        if (tn - last_topmost > 1000) {
            last_topmost = tn;
            SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
    }

    // Cleanup
    printf("[ZINTIX] Beende...\n");
    cfgsync::stop();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    if (g_rtv) g_rtv->Release();
    if (g_swap) g_swap->Release();
    if (g_devctx) g_devctx->Release();
    if (g_device) g_device->Release();
    if (g_ctx.h) VMMDLL_Close(g_ctx.h);
    DestroyWindow(g_hwnd);
    return 0;
}
