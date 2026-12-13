// Minimale Makcu Controller-FW Integration.
// Sendet km.move(dx,dy) ueber COM-Port an den Makcu.
// Die Firmware macht daraus eine rechte-Stick-Auslenkung.
#pragma once
#include <Windows.h>
#include <cstdio>
#include <cstdint>
#include <cmath>
#include <atomic>
#include <thread>

namespace makcu {

inline HANDLE g_port = INVALID_HANDLE_VALUE;
inline std::atomic<bool> g_connected{false};
inline char g_error[128] = {};

// COM-Port oeffnen (z.B. "COM3", oder "" fuer Auto-Detect)
inline bool connect(const char* port_name = "")
{
    if (g_connected) return true;

    char port[32] = {};
    if (port_name && port_name[0]) {
        snprintf(port, sizeof(port), "\\\\.\\%s", port_name);
    } else {
        // Auto-detect: COM3-COM20 durchprobieren
        for (int i = 3; i <= 20; ++i) {
            snprintf(port, sizeof(port), "\\\\.\\COM%d", i);
            HANDLE h = CreateFileA(port, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                OPEN_EXISTING, 0, nullptr);
            if (h != INVALID_HANDLE_VALUE) {
                CloseHandle(h);
                printf("[MAKCU] Auto-detect: %s\n", port);
                break;
            }
            port[0] = '\0';
        }
        if (!port[0]) {
            snprintf(g_error, sizeof(g_error), "Kein COM-Port gefunden (COM3-COM20)");
            return false;
        }
    }

    g_port = CreateFileA(port, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
        OPEN_EXISTING, 0, nullptr);
    if (g_port == INVALID_HANDLE_VALUE) {
        snprintf(g_error, sizeof(g_error), "Kann %s nicht oeffnen", port);
        return false;
    }

    // Serial konfigurieren: 115200 8N1
    DCB dcb{}; dcb.DCBlength = sizeof(dcb);
    GetCommState(g_port, &dcb);
    dcb.BaudRate = 115200;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    SetCommState(g_port, &dcb);

    COMMTIMEOUTS to{}; to.WriteTotalTimeoutConstant = 50;
    to.ReadTotalTimeoutConstant = 10;
    SetCommTimeouts(g_port, &to);

    g_connected = true;
    printf("[MAKCU] Verbunden: %s @ 115200\n", port);
    return true;
}

inline void disconnect()
{
    if (g_port != INVALID_HANDLE_VALUE) {
        CloseHandle(g_port);
        g_port = INVALID_HANDLE_VALUE;
    }
    g_connected = false;
}

// km.move(dx, dy) senden — dx/dy sind Zaehler (nicht Pixel!)
// Die Firmware rechnet: Stick = 5046 * Summe^0.40 (max 32767)
// Kleinste Stufe = 1 Zaehler ≈ 15% Auslenkung
inline bool move(int dx, int dy)
{
    if (!g_connected || g_port == INVALID_HANDLE_VALUE) return false;

    char cmd[48];
    int n = snprintf(cmd, sizeof(cmd), "km.move(%d,%d)\r\n", dx, dy);
    if (n <= 0) return false;

    DWORD written = 0;
    return WriteFile(g_port, cmd, (DWORD)n, &written, nullptr) && written == (DWORD)n;
}

// Pixel-Delta in Makcu-Zaehler umrechnen.
// Die Firmware: stick = 5046 * count^0.40, also count = (stick/5046)^(1/0.40)
// Wir wollen einen bestimmten Stick-Wert pro Pixel Fehler (aim_strength).
// Vereinfacht: count ≈ (pixel_delta * strength)
// strength 0.5-2.0 ist ein guter Bereich, default 1.0
inline void pixel_to_counts(float px, float py, float strength, int& cx, int& cy)
{
    // Skalierung: 1 Pixel Fehler = strength Zaehler
    float fx = px * strength;
    float fy = py * strength;

    // Runden mit Fehlerrueckfuehrung (Dithering fuer sub-Zaehler Praezision)
    static float err_x = 0, err_y = 0;
    fx += err_x;
    fy += err_y;
    cx = (int)std::round(fx);
    cy = (int)std::round(fy);
    err_x = fx - (float)cx;
    err_y = fy - (float)cy;

    // Clamp auf vernuenftigen Bereich
    if (cx > 50) cx = 50; if (cx < -50) cx = -50;
    if (cy > 50) cy = 50; if (cy < -50) cy = -50;
}

} // namespace makcu
