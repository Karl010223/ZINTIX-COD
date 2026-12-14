// LicenseCheck: Key aus zintix_tokens.ini lesen, gegen API pruefen.
// Ohne gueltigen Key startet der Cheat nicht.
#pragma once
#include <Windows.h>
#include <winhttp.h>
#include <cstdio>
#include <cstring>
#pragma comment(lib, "winhttp.lib")

namespace license {

inline char g_key[128] = "";
inline char g_status[256] = "";
inline bool g_valid = false;

// Key aus zintix_tokens.ini laden
inline void load_key() {
    char path[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    char* slash = strrchr(path, '\\');
    if (slash) *(slash + 1) = '\0';
    strcat_s(path, "zintix_tokens.ini");

    FILE* f = nullptr;
    fopen_s(&f, path, "r");
    if (!f) {
        snprintf(g_status, sizeof(g_status), "zintix_tokens.ini nicht gefunden");
        return;
    }
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        // license_key=ZNTX-COD-XXXX-...
        if (strncmp(line, "license_key=", 12) == 0) {
            char* val = line + 12;
            size_t len = strlen(val);
            while (len > 0 && (val[len-1] == '\n' || val[len-1] == '\r')) val[--len] = '\0';
            strncpy_s(g_key, val, sizeof(g_key) - 1);
        }
    }
    fclose(f);
}

// HWID generieren (Volume Serial der System-Platte)
inline void get_hwid(char* buf, int maxlen) {
    DWORD serial = 0;
    GetVolumeInformationA("C:\\", nullptr, 0, &serial, nullptr, nullptr, nullptr, 0);
    char computer[MAX_COMPUTERNAME_LENGTH + 1] = {};
    DWORD csize = sizeof(computer);
    GetComputerNameA(computer, &csize);
    snprintf(buf, maxlen, "%08X-%s", serial, computer);
}

// Key gegen API pruefen
inline bool verify() {
    load_key();
    if (g_key[0] == '\0') {
        snprintf(g_status, sizeof(g_status), "Kein license_key in zintix_tokens.ini");
        return false;
    }

    char hwid[128] = {};
    get_hwid(hwid, sizeof(hwid));
    printf("[LICENSE] Key: %s...%s\n",
        strlen(g_key) > 8 ? "****" : "",
        strlen(g_key) > 4 ? g_key + strlen(g_key) - 4 : g_key);
    printf("[LICENSE] HWID: %s\n", hwid);

    // JSON body bauen
    char body[512];
    snprintf(body, sizeof(body), "{\"key\":\"%s\",\"device\":\"%s\",\"product\":\"cod\"}", g_key, hwid);

    // HTTPS POST an zintixdma.com/api/verify
    HINTERNET ses = WinHttpOpen(L"ZintixCOD/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!ses) { snprintf(g_status, sizeof(g_status), "WinHTTP init fehlgeschlagen"); return false; }

    HINTERNET con = WinHttpConnect(ses, L"zintixdma.com", 443, 0);
    if (!con) { WinHttpCloseHandle(ses); snprintf(g_status, sizeof(g_status), "Verbindung fehlgeschlagen"); return false; }

    HINTERNET req = WinHttpOpenRequest(con, L"POST", L"/api/verify", nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE);
    if (!req) { WinHttpCloseHandle(con); WinHttpCloseHandle(ses); snprintf(g_status, sizeof(g_status), "Request fehlgeschlagen"); return false; }

    const wchar_t* hdrs = L"Content-Type: application/json\r\n";
    BOOL ok = WinHttpSendRequest(req, hdrs, -1, (void*)body, (DWORD)strlen(body), (DWORD)strlen(body), 0);
    if (!ok || !WinHttpReceiveResponse(req, nullptr)) {
        WinHttpCloseHandle(req); WinHttpCloseHandle(con); WinHttpCloseHandle(ses);
        snprintf(g_status, sizeof(g_status), "Server nicht erreichbar");
        return false;
    }

    DWORD status_code = 0, sz = sizeof(status_code);
    WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status_code, &sz, nullptr);

    char resp[1024] = {};
    DWORD rd = 0;
    WinHttpReadData(req, resp, sizeof(resp) - 1, &rd);
    WinHttpCloseHandle(req); WinHttpCloseHandle(con); WinHttpCloseHandle(ses);

    // Parse response: {"valid":true/false,"reason":"...","expires":...}
    if (strstr(resp, "\"valid\":true")) {
        g_valid = true;
        // Parse expires
        const char* exp = strstr(resp, "\"expires\":");
        if (exp) {
            long long ts = 0;
            sscanf(exp, "\"expires\":%lld", &ts);
            if (ts > 0) {
                time_t t = (time_t)ts;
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
        printf("[LICENSE] OK — %s\n", g_status);
        return true;
    }

    // Parse error reason
    const char* reason = strstr(resp, "\"reason\":\"");
    if (reason) {
        reason += 10;
        const char* end = strchr(reason, '"');
        char r[64] = {};
        if (end) strncpy_s(r, reason, end - reason);

        if (strcmp(r, "unknown") == 0) snprintf(g_status, sizeof(g_status), "Key nicht gefunden");
        else if (strcmp(r, "revoked") == 0) snprintf(g_status, sizeof(g_status), "Lizenz gesperrt");
        else if (strcmp(r, "expired") == 0) snprintf(g_status, sizeof(g_status), "Lizenz abgelaufen");
        else if (strcmp(r, "wrong_product") == 0) snprintf(g_status, sizeof(g_status), "Key ist fuer ein anderes Produkt");
        else if (strcmp(r, "other_device") == 0) snprintf(g_status, sizeof(g_status), "Max. Geraeteanzahl erreicht (HWID-Lock)");
        else snprintf(g_status, sizeof(g_status), "Key ungueltig: %s", r);
    } else {
        snprintf(g_status, sizeof(g_status), "Key ungueltig (HTTP %lu)", status_code);
    }
    printf("[LICENSE] ABGELEHNT — %s\n", g_status);
    return false;
}

} // namespace license
