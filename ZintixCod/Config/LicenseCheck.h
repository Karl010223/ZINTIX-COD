// LicenseCheck: GUI Key-Eingabe beim ersten Start, danach lokal gespeichert.
// Ohne gueltigen Key startet der Cheat nicht.
#pragma once
#include <Windows.h>
#include <winhttp.h>
#include <cstdio>
#include <cstring>
#include <shellapi.h>
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "msimg32.lib")

namespace license {

inline char g_key[128] = "";
inline char g_status[256] = "";
inline bool g_valid = false;
inline char g_keyfile[MAX_PATH] = {};

// Shop URL — hier deinen SellAuth/Shop-Link eintragen
inline const char* SHOP_URL = "https://zintixdma.mysellauth.com";

inline void init_keyfile_path() {
    GetModuleFileNameA(nullptr, g_keyfile, MAX_PATH);
    char* slash = strrchr(g_keyfile, '\\');
    if (slash) *(slash + 1) = '\0';
    strcat_s(g_keyfile, ".zintix_license");
}

inline bool load_saved_key() {
    init_keyfile_path();
    FILE* f = nullptr;
    fopen_s(&f, g_keyfile, "r");
    if (!f) return false;
    char line[128] = {};
    if (fgets(line, sizeof(line), f)) {
        size_t len = strlen(line);
        while (len > 0 && (line[len-1] == '\n' || line[len-1] == '\r')) line[--len] = '\0';
        if (len > 4) strncpy_s(g_key, line, sizeof(g_key) - 1);
    }
    fclose(f);
    return g_key[0] != '\0';
}

inline void save_key() {
    FILE* f = nullptr;
    fopen_s(&f, g_keyfile, "w");
    if (f) { fprintf(f, "%s\n", g_key); fclose(f); }
}

inline void delete_saved_key() {
    DeleteFileA(g_keyfile);
    g_key[0] = '\0';
}

// HWID
inline void get_hwid(char* buf, int maxlen) {
    DWORD serial = 0;
    GetVolumeInformationA("C:\\", nullptr, 0, &serial, nullptr, nullptr, nullptr, 0);
    char computer[MAX_COMPUTERNAME_LENGTH + 1] = {};
    DWORD csize = sizeof(computer);
    GetComputerNameA(computer, &csize);
    snprintf(buf, maxlen, "%08X-%s", serial, computer);
}

// KeyAuth API
inline const char* KA_NAME = "ZINTIX-COD-DMA";
inline const char* KA_OWNERID = "xAiyLBT4ny";
inline const char* KA_VERSION = "1.0";

// KeyAuth Session-ID (wird bei init vergeben)
inline char g_ka_session[65] = "";

// KeyAuth HTTP POST Helper
inline bool ka_post(const char* body, char* resp, int resp_max) {
    HINTERNET ses = WinHttpOpen(L"ZintixCOD/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!ses) return false;
    HINTERNET con = WinHttpConnect(ses, L"keyauth.win", 443, 0);
    if (!con) { WinHttpCloseHandle(ses); return false; }
    HINTERNET req = WinHttpOpenRequest(con, L"POST", L"/api/1.2/", nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE);
    if (!req) { WinHttpCloseHandle(con); WinHttpCloseHandle(ses); return false; }
    const wchar_t* hdrs = L"Content-Type: application/x-www-form-urlencoded\r\n";
    BOOL ok = WinHttpSendRequest(req, hdrs, -1, (void*)body, (DWORD)strlen(body), (DWORD)strlen(body), 0);
    if (!ok || !WinHttpReceiveResponse(req, nullptr)) {
        WinHttpCloseHandle(req); WinHttpCloseHandle(con); WinHttpCloseHandle(ses); return false;
    }
    DWORD total = 0;
    while (true) {
        DWORD rd = 0;
        if (!WinHttpReadData(req, resp + total, (DWORD)(resp_max - 1 - total), &rd) || rd == 0) break;
        total += rd;
    }
    resp[total] = '\0';
    WinHttpCloseHandle(req); WinHttpCloseHandle(con); WinHttpCloseHandle(ses);
    return total > 0;
}

// URL-encode helper
inline void url_encode(const char* src, char* dst, int maxlen) {
    int j = 0;
    for (int i = 0; src[i] && j < maxlen - 4; i++) {
        char c = src[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~')
            dst[j++] = c;
        else { snprintf(dst + j, 4, "%%%02X", (unsigned char)c); j += 3; }
    }
    dst[j] = '\0';
}

// KeyAuth: Init Session
inline bool ka_init() {
    char body[512];
    snprintf(body, sizeof(body), "type=init&name=%s&ownerid=%s&ver=%s", KA_NAME, KA_OWNERID, KA_VERSION);
    char resp[2048] = {};
    if (!ka_post(body, resp, sizeof(resp))) return false;
    // Parse sessionid from response: "sessionid":"xxxxx"
    const char* sid = strstr(resp, "\"sessionid\":\"");
    if (!sid) {
        printf("[KEYAUTH] Init fehlgeschlagen: %s\n", resp);
        return false;
    }
    sid += 13;
    const char* end = strchr(sid, '"');
    if (!end) return false;
    size_t len = end - sid; if (len > 64) len = 64;
    memcpy(g_ka_session, sid, len); g_ka_session[len] = '\0';
    printf("[KEYAUTH] Session: %s\n", g_ka_session);
    return true;
}

// API-Pruefung via KeyAuth
inline bool verify_key() {
    // 1. Init session
    if (!ka_init()) {
        snprintf(g_status, sizeof(g_status), "KeyAuth Server nicht erreichbar");
        return false;
    }

    // 2. HWID
    char hwid[128] = {};
    get_hwid(hwid, sizeof(hwid));
    char hwid_enc[256] = {};
    url_encode(hwid, hwid_enc, sizeof(hwid_enc));
    char key_enc[256] = {};
    url_encode(g_key, key_enc, sizeof(key_enc));

    // 3. License request
    char body[1024];
    snprintf(body, sizeof(body), "type=license&key=%s&hwid=%s&sessionid=%s&name=%s&ownerid=%s",
        key_enc, hwid_enc, g_ka_session, KA_NAME, KA_OWNERID);

    char resp[4096] = {};
    if (!ka_post(body, resp, sizeof(resp))) {
        snprintf(g_status, sizeof(g_status), "KeyAuth Server nicht erreichbar");
        return false;
    }

    printf("[KEYAUTH] Response: %.200s\n", resp);

    // 4. Parse response
    if (strstr(resp, "\"success\":true")) {
        g_valid = true;
        // Parse expiry: "subscription":"xxxxx" contains expiry as unix timestamp in "timeleft"
        const char* tl = strstr(resp, "\"timeleft\":\"");
        if (tl) {
            tl += 12;
            long long secs = atoll(tl);
            if (secs > 0) {
                time_t t = time(nullptr) + (time_t)secs;
                struct tm tm = {};
                localtime_s(&tm, &t);
                char datestr[32];
                strftime(datestr, sizeof(datestr), "%d.%m.%Y", &tm);
                snprintf(g_status, sizeof(g_status), "Lizenz aktiv bis %s", datestr);
            } else {
                snprintf(g_status, sizeof(g_status), "Lizenz aktiv (Lifetime)");
            }
        } else {
            snprintf(g_status, sizeof(g_status), "Lizenz aktiv");
        }
        return true;
    }

    // Error handling
    const char* msg = strstr(resp, "\"message\":\"");
    if (msg) {
        msg += 11;
        const char* end = strchr(msg, '"');
        char m[128] = {};
        if (end) { size_t len = end - msg; if (len > 127) len = 127; memcpy(m, msg, len); m[len] = '\0'; }
        // KeyAuth error messages → deutsch
        if (strstr(m, "not found") || strstr(m, "does not exist"))
            snprintf(g_status, sizeof(g_status), "Key nicht gefunden");
        else if (strstr(m, "expired"))
            snprintf(g_status, sizeof(g_status), "Lizenz abgelaufen");
        else if (strstr(m, "banned") || strstr(m, "blacklisted"))
            snprintf(g_status, sizeof(g_status), "Lizenz gesperrt");
        else if (strstr(m, "HWID") || strstr(m, "hwid") || strstr(m, "hardware"))
            snprintf(g_status, sizeof(g_status), "HWID stimmt nicht (anderes Geraet)");
        else if (strstr(m, "used"))
            snprintf(g_status, sizeof(g_status), "Key wurde bereits aktiviert");
        else
            snprintf(g_status, sizeof(g_status), "%s", m);
    } else {
        snprintf(g_status, sizeof(g_status), "Key ungueltig");
    }
    return false;
}

// ═══════════════════════════════════════════════════════════
// Win32 GUI Login-Fenster
// ═══════════════════════════════════════════════════════════

#define IDC_KEY_INPUT   1001
#define IDC_BTN_LOGIN   1002
#define IDC_BTN_SHOP    1003
#define IDC_STATUS_TEXT  1004
#define IDC_BTN_PASTE   1005

inline HWND g_dlg_hwnd = nullptr;
inline HWND g_input_hwnd = nullptr;
inline HWND g_status_hwnd = nullptr;
inline HWND g_login_btn = nullptr;
inline HBRUSH g_bg_brush = nullptr;
inline HBRUSH g_input_brush = nullptr;
inline HBRUSH g_card_brush = nullptr;
inline HFONT g_font = nullptr;
inline HFONT g_font_title = nullptr;
inline HFONT g_font_small = nullptr;
inline bool g_dlg_result = false;
inline bool g_dlg_running = true;
inline bool g_status_ok = false; // fuer Status-Farbe (gruen/rot)

inline void paint_gradient(HDC hdc, RECT rc) {
    if (rc.bottom <= rc.top) return;
    // GradientFill statt Pen-pro-Zeile (kein GDI Leak)
    TRIVERTEX v[2] = {};
    v[0].x = rc.left; v[0].y = rc.top;
    v[0].Red = 6*256; v[0].Green = 10*256; v[0].Blue = 20*256; v[0].Alpha = 0;
    v[1].x = rc.right; v[1].y = rc.bottom;
    v[1].Red = 10*256; v[1].Green = 18*256; v[1].Blue = 36*256; v[1].Alpha = 0;
    GRADIENT_RECT gr = { 0, 1 };
    GradientFill(hdc, v, 2, &gr, 1, GRADIENT_FILL_RECT_V);
}

inline LRESULT CALLBACK LicWndProc(HWND hw, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        // Fonts
        g_font = CreateFontA(15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        g_font_title = CreateFontA(24, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        g_font_small = CreateFontA(12, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        g_bg_brush = CreateSolidBrush(RGB(8, 12, 22));
        g_input_brush = CreateSolidBrush(RGB(14, 22, 40));
        g_card_brush = CreateSolidBrush(RGB(12, 19, 34));

        int cx = 420, cy = 380;
        int x0 = 35; // left margin

        // Title: ZINTIX
        HWND ht = CreateWindowA("STATIC", "ZINTIX", WS_CHILD | WS_VISIBLE | SS_CENTER,
            0, 30, cx, 30, hw, nullptr, nullptr, nullptr);
        SendMessage(ht, WM_SETFONT, (WPARAM)g_font_title, TRUE);

        // Subtitle
        HWND hs = CreateWindowA("STATIC", "Call of Duty · License", WS_CHILD | WS_VISIBLE | SS_CENTER,
            0, 58, cx, 18, hw, nullptr, nullptr, nullptr);
        SendMessage(hs, WM_SETFONT, (WPARAM)g_font_small, TRUE);

        // Label
        HWND hl = CreateWindowA("STATIC", "LIZENZ-KEY", WS_CHILD | WS_VISIBLE,
            x0, 110, 200, 16, hw, nullptr, nullptr, nullptr);
        SendMessage(hl, WM_SETFONT, (WPARAM)g_font_small, TRUE);

        // Input
        g_input_hwnd = CreateWindowExA(0, "EDIT", "",
            WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL | ES_UPPERCASE,
            x0, 130, cx - 70 - x0, 32, hw, (HMENU)IDC_KEY_INPUT, nullptr, nullptr);
        SendMessage(g_input_hwnd, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageA(g_input_hwnd, EM_SETCUEBANNER, TRUE, (LPARAM)L"ZNTX-COD-XXXX-XXXX-XXXX-XXXX");

        // Paste button
        HWND hpaste = CreateWindowA("BUTTON", "Paste", WS_CHILD | WS_VISIBLE | BS_FLAT,
            cx - 70 + x0 + 5, 130, 55, 32, hw, (HMENU)IDC_BTN_PASTE, nullptr, nullptr);
        SendMessage(hpaste, WM_SETFONT, (WPARAM)g_font_small, TRUE);

        // Status text
        g_status_hwnd = CreateWindowA("STATIC", "", WS_CHILD | WS_VISIBLE,
            x0, 172, cx - 2*x0, 36, hw, (HMENU)IDC_STATUS_TEXT, nullptr, nullptr);
        SendMessage(g_status_hwnd, WM_SETFONT, (WPARAM)g_font_small, TRUE);

        // Login button
        g_login_btn = CreateWindowA("BUTTON", "  Anmelden  ", WS_CHILD | WS_VISIBLE | BS_FLAT,
            x0, 220, cx - 2*x0, 38, hw, (HMENU)IDC_BTN_LOGIN, nullptr, nullptr);
        SendMessage(g_login_btn, WM_SETFONT, (WPARAM)g_font, TRUE);

        // Separator line (fake with static)
        HWND hsep = CreateWindowA("STATIC", "", WS_CHILD | WS_VISIBLE | SS_ETCHEDHORZ,
            x0, 275, cx - 2*x0, 1, hw, nullptr, nullptr, nullptr);

        // "Noch keinen Key?" text
        HWND hnokey = CreateWindowA("STATIC", "Noch keinen Key?", WS_CHILD | WS_VISIBLE | SS_CENTER,
            0, 290, cx, 16, hw, nullptr, nullptr, nullptr);
        SendMessage(hnokey, WM_SETFONT, (WPARAM)g_font_small, TRUE);

        // Shop button
        HWND hshop = CreateWindowA("BUTTON", "  Key kaufen  ", WS_CHILD | WS_VISIBLE | BS_FLAT,
            x0 + 80, 315, cx - 2*x0 - 160, 34, hw, (HMENU)IDC_BTN_SHOP, nullptr, nullptr);
        SendMessage(hshop, WM_SETFONT, (WPARAM)g_font, TRUE);

        SetFocus(g_input_hwnd);
        return 0;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hw, &ps);
        paint_gradient(hdc, ps.rcPaint);
        EndPaint(hw, &ps);
        return 0;
    }

    case WM_ERASEBKGND:
        return 1; // gradient in WM_PAINT

    case WM_CTLCOLORSTATIC: {
        HDC hdc = (HDC)wp;
        SetBkMode(hdc, TRANSPARENT);
        HWND ctrl = (HWND)lp;
        // Title = blau
        char cls[32] = {};
        GetClassNameA(ctrl, cls, sizeof(cls));
        LONG_PTR id = GetWindowLongPtrA(ctrl, GWLP_ID);
        if (id == IDC_STATUS_TEXT) {
            SetTextColor(hdc, g_status_ok ? RGB(34, 197, 94) : RGB(239, 68, 68));
        } else {
            // Check if title by position
            RECT rc; GetWindowRect(ctrl, &rc);
            POINT pt = { rc.left, rc.top }; ScreenToClient(hw, &pt);
            if (pt.y < 60) SetTextColor(hdc, RGB(80, 170, 255)); // blau titel
            else if (pt.y < 80) SetTextColor(hdc, RGB(100, 116, 139)); // grau subtitle
            else if (pt.y > 280) SetTextColor(hdc, RGB(100, 116, 139)); // grau "noch keinen key"
            else SetTextColor(hdc, RGB(160, 180, 210)); // label
        }
        return (LRESULT)g_bg_brush;
    }

    case WM_CTLCOLOREDIT: {
        HDC hdc = (HDC)wp;
        SetBkColor(hdc, RGB(14, 22, 40));
        SetTextColor(hdc, RGB(220, 230, 245));
        return (LRESULT)g_input_brush;
    }

    case WM_CTLCOLORBTN: {
        HDC hdc = (HDC)wp;
        SetBkMode(hdc, TRANSPARENT);
        return (LRESULT)g_bg_brush;
    }

    case WM_COMMAND:
        if (LOWORD(wp) == IDC_BTN_LOGIN) {
            char key[128] = {};
            GetWindowTextA(g_input_hwnd, key, sizeof(key));
            size_t len = strlen(key);
            while (len > 0 && (key[len-1] == ' ' || key[len-1] == '\n')) key[--len] = '\0';
            if (len < 4) {
                SetWindowTextA(g_status_hwnd, "Bitte Key eingeben.");
                return 0;
            }
            strncpy_s(g_key, key, sizeof(g_key) - 1);
            EnableWindow(g_login_btn, FALSE);
            SetWindowTextA(g_login_btn, "Pruefe...");
            SetWindowTextA(g_status_hwnd, "Verbinde mit Server...");

            if (verify_key()) {
                g_status_ok = true;
                SetWindowTextA(g_status_hwnd, g_status);
                InvalidateRect(g_status_hwnd, nullptr, TRUE); // Status-Farbe updaten
                g_dlg_result = true;
                g_dlg_running = false;
                save_key();
                DestroyWindow(hw);
            } else {
                g_status_ok = false;
                SetWindowTextA(g_status_hwnd, g_status);
                InvalidateRect(g_status_hwnd, nullptr, TRUE);
                EnableWindow(g_login_btn, TRUE);
                SetWindowTextA(g_login_btn, "  Anmelden  ");
                SetWindowTextA(g_input_hwnd, "");
                SetFocus(g_input_hwnd);
            }
            return 0;
        }
        if (LOWORD(wp) == IDC_BTN_SHOP) {
            ShellExecuteA(nullptr, "open", SHOP_URL, nullptr, nullptr, SW_SHOWNORMAL);
            return 0;
        }
        if (LOWORD(wp) == IDC_BTN_PASTE) {
            if (OpenClipboard(hw)) {
                HANDLE h = GetClipboardData(CF_TEXT);
                if (h) {
                    const char* clip = (const char*)GlobalLock(h);
                    if (clip) SetWindowTextA(g_input_hwnd, clip);
                    GlobalUnlock(h);
                }
                CloseClipboard();
            }
            return 0;
        }
        // Enter key in input
        if (LOWORD(wp) == IDC_KEY_INPUT && HIWORD(wp) == EN_CHANGE) return 0;
        break;

    case WM_KEYDOWN:
        if (wp == VK_RETURN) SendMessage(hw, WM_COMMAND, IDC_BTN_LOGIN, 0);
        if (wp == VK_ESCAPE) { g_dlg_running = false; DestroyWindow(hw); }
        return 0;

    case WM_DESTROY:
        if (g_font) { DeleteObject(g_font); g_font = nullptr; }
        if (g_font_title) { DeleteObject(g_font_title); g_font_title = nullptr; }
        if (g_font_small) { DeleteObject(g_font_small); g_font_small = nullptr; }
        if (g_bg_brush) { DeleteObject(g_bg_brush); g_bg_brush = nullptr; }
        if (g_input_brush) { DeleteObject(g_input_brush); g_input_brush = nullptr; }
        if (g_card_brush) { DeleteObject(g_card_brush); g_card_brush = nullptr; }
        g_dlg_running = false;
        PostQuitMessage(0);
        return 0;

    case WM_CLOSE:
        g_dlg_running = false;
        DestroyWindow(hw);
        return 0;
    }
    return DefWindowProcA(hw, msg, wp, lp);
}

inline bool show_login_window() {
    WNDCLASSEXA wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = LicWndProc;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = "ZintixLicense";
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassExA(&wc);

    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = GetSystemMetrics(SM_CYSCREEN);
    int ww = 420, wh = 380;

    g_dlg_result = false;
    g_dlg_running = true;

    g_dlg_hwnd = CreateWindowExA(
        WS_EX_TOPMOST,
        "ZintixLicense", "ZINTIX License",
        WS_POPUP | WS_VISIBLE | WS_BORDER,
        (sw - ww) / 2, (sh - wh) / 2, ww, wh,
        nullptr, nullptr, wc.hInstance, nullptr);

    if (!g_dlg_hwnd) return false;

    // Enter-Key im Edit-Feld abfangen
    MSG msg;
    while (g_dlg_running && GetMessage(&msg, nullptr, 0, 0)) {
        // Enter -> Login
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
            SendMessage(g_dlg_hwnd, WM_COMMAND, IDC_BTN_LOGIN, 0);
            continue;
        }
        if (!IsDialogMessage(g_dlg_hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }

    UnregisterClassA("ZintixLicense", wc.hInstance);
    return g_dlg_result;
}

// ═══════════════════════════════════════════════════════════
// Hauptfunktion
// ═══════════════════════════════════════════════════════════

inline bool verify() {
    // 1. Gespeicherten Key versuchen
    if (load_saved_key()) {
        printf("[LICENSE] Gespeicherter Key gefunden\n");
        if (verify_key()) {
            printf("[LICENSE] OK — %s\n", g_status);
            return true;
        }
        printf("[LICENSE] Gespeicherter Key ungueltig: %s\n", g_status);
        delete_saved_key();
    }

    // 2. GUI Login-Fenster anzeigen
    printf("[LICENSE] Warte auf Key-Eingabe...\n");
    if (show_login_window()) {
        printf("[LICENSE] OK — %s\n", g_status);
        return true;
    }

    snprintf(g_status, sizeof(g_status), "Login abgebrochen");
    return false;
}

} // namespace license
