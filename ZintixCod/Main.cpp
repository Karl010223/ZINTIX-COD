// Zintix COD: Einfachster ESP — alles in einem Thread, kein Multithreading.
// Langsam aber FUNKTIONIERT. Optimierung kommt spaeter.
#include <Windows.h>
#include <dwmapi.h>
#include <d3d11.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cmath>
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

// DMA read
static bool dma_read(void* c, std::uint64_t addr, void* dst, std::size_t size)
{
    (void)c;
    if (!g_vmm || !dst || !size || addr < 0x10000 || addr > 0x7FFFFFFFFFFFull) return false;
    DWORD n = 0;
    return VMMDLL_MemReadEx(g_vmm, g_pid, addr, (PBYTE)dst, (DWORD)size, &n, VMMDLL_FLAG_NOCACHE) && n == size;
}

// Cached player data
struct PlayerData {
    bool valid; int team; cod::Vec3 pos; float dist; char name[37]; int health;
};
static PlayerData g_players[155]{};
static int g_player_count = 0;

// Cached state
static std::uint64_t g_ci = 0, g_cb = 0;
static cod::RefDef g_refdef{};
static cod::Vec3 g_local_pos{};
static int g_local_idx = -1, g_local_team = 0;
static bool g_esp_valid = false;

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
    printf("=== ZINTIX COD (Simple Mode) ===\n");

    zx::i_dma_state = 0;
    zx::i_aimdev_state = 0;

    // Monitor
    g_screen_w = GetSystemMetrics(SM_CXSCREEN);
    g_screen_h = GetSystemMetrics(SM_CYSCREEN);
    // Zweiter Monitor wenn vorhanden
    int sx = 0, sy = 0;
    if (GetSystemMetrics(SM_CMONITORS) > 1) {
        sx = g_screen_w; // rechts vom primaeren
        g_screen_w = 1920; g_screen_h = 1080; // annehmen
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
    printf("[READY] INSERT = Menu\n");

    // === MAIN LOOP — alles in einem Thread ===
    DWORD last_decrypt = 0;
    MSG msg{};
    while (true) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) goto done;
            TranslateMessage(&msg); DispatchMessageW(&msg);
        }

        // Menu toggle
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

        // ===== DMA READS (alles hier, kein Threading) =====
        DWORD now = GetTickCount();
        g_esp_valid = false;

        // Decrypt (alle 2s)
        if (now - last_decrypt > 2000 || !g_ci) {
            g_ci = cod::decrypt_client_info(dma_read, nullptr, g_base, g_peb);
            if (cod::is_heap(g_ci)) {
                g_cb = cod::decrypt_client_base(dma_read, nullptr, g_base, g_peb, g_ci);
                last_decrypt = now;
            }
        }

        if (cod::is_heap(g_ci) && cod::is_heap(g_cb)) {
            // RefDef
            auto rp = cod::get_refdef_ptr(dma_read, nullptr, g_base);
            if (cod::is_heap(rp)) {
                auto rd = cod::rd<cod::RefDef>(dma_read, nullptr, rp);
                if (rd.width > 0 && rd.height > 0) g_refdef = rd;
            }

            // Camera position (direkt aus camera_base, mit Sprung-Filter)
            auto camPtr = cod::rd<std::uint64_t>(dma_read, nullptr, g_base + cod::camera::base);
            if (cod::is_heap(camPtr)) {
                auto cam = cod::read_camera_pos(dma_read, nullptr, camPtr);
                if (cod::plausible_pos(cam)) {
                    // Sprung-Filter: wenn > 500 Zoll (12m) pro Frame, verwerfen
                    float dx = cam.x - g_local_pos.x, dy = cam.y - g_local_pos.y, dz = cam.z - g_local_pos.z;
                    float jump = dx*dx + dy*dy + dz*dz;
                    if (!cod::plausible_pos(g_local_pos) || jump < 500.0f*500.0f) {
                        g_local_pos = cam; // Camera als Origin benutzen
                    }
                }
            }

            // Local index + team
            g_local_idx = cod::read_local_index(dma_read, nullptr, g_ci);
            if (g_local_idx >= 0 && g_local_idx < 155) {
                auto lp = g_cb + (std::uint64_t)g_local_idx * cod::player::size;
                g_local_team = cod::rd<std::uint8_t>(dma_read, nullptr, lp + cod::player::team);
            }

            // Spieler lesen (NUR 20 pro Frame fuer Speed!)
            static int cursor = 0;
            const int BATCH = 20;
            for (int i = 0; i < BATCH && cursor < 155; ++i, ++cursor) {
                auto& pl = g_players[cursor];
                pl.valid = false;
                if (cursor == g_local_idx) continue;

                auto pa = g_cb + (std::uint64_t)cursor * cod::player::size;
                if (!cod::rd<std::uint8_t>(dma_read, nullptr, pa + cod::player::valid)) continue;

                int team = cod::rd<std::uint8_t>(dma_read, nullptr, pa + cod::player::team);
                if (team == g_local_team && team != 0 && zx::b_ignore_team) continue;

                auto pp = cod::rd<std::uint64_t>(dma_read, nullptr, pa + cod::player::pos);
                if (!cod::is_heap(pp)) continue;
                auto pos = cod::rd<cod::Vec3>(dma_read, nullptr, pp + cod::player::pos_data);
                if (!cod::plausible_pos(pos)) continue;

                float dist = cod::plausible_pos(g_local_pos) ? cod::dist_m(g_local_pos, pos) : 0;
                if (dist > (float)zx::i_espdist || dist < 1.0f) continue;

                pl.valid = true;
                pl.team = team;
                pl.pos = pos;
                pl.dist = dist;
                pl.health = 100;
            }
            if (cursor >= 155) {
                cursor = 0;
                g_player_count = 0;
                for (auto& p : g_players) if (p.valid) ++g_player_count;
            }

            if (cod::plausible_pos(g_local_pos) && g_refdef.width > 0) g_esp_valid = true;
        }

        // ===== RENDER =====
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImVec2((float)g_screen_w, (float)g_screen_h));
        ImGui::Begin("##e", nullptr,
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground);
        ImDrawList* dl = ImGui::GetWindowDrawList();

        // CROSSHAIR: gruenes Kreuz in der Mitte — muss auf dem Spiel-Fadenkreuz liegen!
        // Wenn es NICHT auf dem Fadenkreuz liegt, ist das Overlay verschoben.
        float cx = g_screen_w / 2.0f, cy = g_screen_h / 2.0f;
        dl->AddLine(ImVec2(cx - 10, cy), ImVec2(cx + 10, cy), IM_COL32(0, 255, 0, 200), 1.0f);
        dl->AddLine(ImVec2(cx, cy - 10), ImVec2(cx, cy + 10), IM_COL32(0, 255, 0, 200), 1.0f);

        // Status: alle Achsen + RefDef viewOrg + Camera pos
        char st[512];
        snprintf(st, sizeof(st), "cam=(%.0f,%.0f,%.0f) refOrg=(%.0f,%.0f,%.0f) fov=(%.2f,%.2f) p=%d",
            g_local_pos.x, g_local_pos.y, g_local_pos.z,
            g_refdef.viewOrg.x, g_refdef.viewOrg.y, g_refdef.viewOrg.z,
            g_refdef.fov.x, g_refdef.fov.y, g_player_count);
        dl->AddText(ImVec2(11, 11), IM_COL32(0, 0, 0, 200), st);
        dl->AddText(ImVec2(10, 10), IM_COL32(47, 155, 255, 255), st);

        char st2[512];
        snprintf(st2, sizeof(st2), "a0=(%.3f,%.3f,%.3f) a1=(%.3f,%.3f,%.3f) a2=(%.3f,%.3f,%.3f)",
            g_refdef.axis[0].x, g_refdef.axis[0].y, g_refdef.axis[0].z,
            g_refdef.axis[1].x, g_refdef.axis[1].y, g_refdef.axis[1].z,
            g_refdef.axis[2].x, g_refdef.axis[2].y, g_refdef.axis[2].z);
        dl->AddText(ImVec2(11, 31), IM_COL32(0, 0, 0, 200), st2);
        dl->AddText(ImVec2(10, 30), IM_COL32(47, 155, 255, 255), st2);

        // ESP zeichnen
        if (g_esp_valid) {
            // Benutze RefDef viewOrg als Kamera-Origin wenn plausibel (Standard CoD)
            cod::Vec3 origin = g_local_pos;
            if (cod::plausible_pos(g_refdef.viewOrg)) origin = g_refdef.viewOrg;
            int drawn = 0;

            for (int i = 0; i < 155; ++i) {
                auto& pl = g_players[i];
                if (!pl.valid) continue;

                cod::Vec3 head = pl.pos; head.z += 70.0f;

                esp::Vec2i sf{}, sh{};
                if (!esp::w2s_cam(g_refdef, origin, pl.pos, sf)) continue;
                if (!esp::w2s_cam(g_refdef, origin, head, sh)) continue;

                float bh = sf.y - sh.y;
                if (bh < 0) { bh = -bh; esp::Vec2i t = sf; sf = sh; sh = t; }

                ImU32 col = IM_COL32(255, 50, 50, 255); // rot = feind
                if (pl.team == g_local_team && pl.team != 0)
                    col = IM_COL32(50, 255, 100, 255); // gruen = team

                // Log erster Spieler zur Diagnose (nur alle 2s)
                static DWORD last_log = 0;
                if (drawn == 0 && now - last_log > 2000) {
                    last_log = now;
                    printf("[W2S] origin=(%.0f,%.0f,%.0f) player=(%.0f,%.0f,%.0f) scr=(%.0f,%.0f) dist=%.0fm\n",
                        origin.x, origin.y, origin.z, pl.pos.x, pl.pos.y, pl.pos.z, sf.x, sf.y, pl.dist);
                    printf("      a0=(%.3f,%.3f,%.3f) a1=(%.3f,%.3f,%.3f) a2=(%.3f,%.3f,%.3f)\n",
                        g_refdef.axis[0].x, g_refdef.axis[0].y, g_refdef.axis[0].z,
                        g_refdef.axis[1].x, g_refdef.axis[1].y, g_refdef.axis[1].z,
                        g_refdef.axis[2].x, g_refdef.axis[2].y, g_refdef.axis[2].z);
                }

                // Punkt IMMER
                dl->AddCircleFilled(ImVec2(sf.x, sf.y), 4.0f, col);

                // Distanz
                char db[16]; snprintf(db, sizeof(db), "%.0fm", pl.dist);
                dl->AddText(ImVec2(sf.x + 6, sf.y - 6), IM_COL32(220, 220, 220, 220), db);

                // Box wenn nah genug
                if (bh >= 2.0f) {
                    float bw = bh * 0.42f;
                    dl->AddRect(ImVec2(sh.x - bw/2, sh.y), ImVec2(sh.x + bw/2, sf.y), col, 0, 0, 1.5f);
                }
                ++drawn;
            }

            snprintf(st, sizeof(st), "drawn=%d", drawn);
            dl->AddText(ImVec2(10, (float)g_screen_h - 20), IM_COL32(255, 255, 0, 255), st);
        }

        ImGui::End();

        if (g_menu) zx::Render();

        ImGui::Render();
        float clr[4] = { 0, 0, 0, 0 };
        g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
        g_ctx->ClearRenderTargetView(g_rtv, clr);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_swap->Present(1, 0);

        // Topmost halten
        static DWORD lt = 0;
        if (now - lt > 2000) { lt = now; SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE); }
    }

done:
    ImGui_ImplDX11_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext();
    if (g_rtv) g_rtv->Release(); if (g_swap) g_swap->Release();
    if (g_ctx) g_ctx->Release(); if (g_dev) g_dev->Release();
    if (g_vmm) VMMDLL_Close(g_vmm);
    return 0;
}
