// LicenseCheck: Key-Eingabe beim ersten Start, danach lokal gespeichert.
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
inline char g_keyfile[MAX_PATH] = {};

// Pfad zur Key-Datei (neben der EXE, versteckt)
inline void init_keyfile_path() {
    GetModuleFileNameA(nullptr, g_keyfile, MAX_PATH);
    char* slash = strrchr(g_keyfile, '\\');
    if (slash) *(slash + 1) = '\0';
    strcat_s(g_keyfile, ".zintix_license");
}

// Key aus lokaler Datei laden (gespeichert nach erstem Login)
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

// Key lokal speichern
inline void save_key() {
    FILE* f = nullptr;
    fopen_s(&f, g_keyfile, "w");
    if (f) { fprintf(f, "%s\n", g_key); fclose(f); }
}

// Key lokal loeschen (bei ungueltigem Key)
inline void delete_saved_key() {
    DeleteFileA(g_keyfile);
    g_key[0] = '\0';
}

// Windows-Dialog: Key vom User abfragen
inline bool ask_key_dialog() {
    // Einfaches InputBox via MessageBox + Clipboard ist Mist.
    // Besser: eigenes kleines Fenster.
    static char input[128] = {};
    input[0] = '\0';

    // Win32 Dialog erstellen
    struct DlgData { char key[128]; bool ok; };
    DlgData dd = { {}, false };

    // Dialog-Template im Speicher erstellen (kein .rc noetig)
    // shortcut: nutze GetOpenFileName-Trick oder einfach Console-Input
    // Console ist eh schon offen — einfach dort abfragen
    printf("\n");
    printf("  ╔══════════════════════════════════════╗\n");
    printf("  ║         ZINTIX COD · LICENSE         ║\n");
    printf("  ╠══════════════════════════════════════╣\n");
    printf("  ║                                      ║\n");
    printf("  ║  Gib deinen Lizenz-Key ein:          ║\n");
    printf("  ║  (Format: ZNTX-COD-XXXX-XXXX-...)   ║\n");
    printf("  ║                                      ║\n");
    printf("  ╚══════════════════════════════════════╝\n");
    printf("\n  Key: ");

    if (fgets(input, sizeof(input), stdin)) {
        size_t len = strlen(input);
        while (len > 0 && (input[len-1] == '\n' || input[len-1] == '\r')) input[--len] = '\0';
        if (len > 4) {
            strncpy_s(g_key, input, sizeof(g_key) - 1);
            return true;
        }
    }
    return false;
}

// HWID generieren
inline void get_hwid(char* buf, int maxlen) {
    DWORD serial = 0;
    GetVolumeInformationA("C:\\", nullptr, 0, &serial, nullptr, nullptr, nullptr, 0);
    char computer[MAX_COMPUTERNAME_LENGTH + 1] = {};
    DWORD csize = sizeof(computer);
    GetComputerNameA(computer, &csize);
    snprintf(buf, maxlen, "%08X-%s", serial, computer);
}

// Key gegen API pruefen
inline bool verify_key() {
    char hwid[128] = {};
    get_hwid(hwid, sizeof(hwid));
    printf("[LICENSE] Pruefe Key ...%s\n", strlen(g_key) > 4 ? g_key + strlen(g_key) - 4 : "");
    printf("[LICENSE] HWID: %s\n", hwid);

    char body[512];
    snprintf(body, sizeof(body), "{\"key\":\"%s\",\"device\":\"%s\",\"product\":\"cod\"}", g_key, hwid);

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

    if (strstr(resp, "\"valid\":true")) {
        g_valid = true;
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
        return true;
    }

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
    return false;
}

// Hauptfunktion: gespeicherten Key laden oder abfragen, dann pruefen
inline bool verify() {
    // 1. Gespeicherten Key versuchen
    if (load_saved_key()) {
        printf("[LICENSE] Gespeicherter Key gefunden\n");
        if (verify_key()) {
            printf("[LICENSE] OK — %s\n", g_status);
            return true;
        }
        // Gespeicherter Key ungueltig — loeschen und neu fragen
        printf("[LICENSE] Gespeicherter Key ungueltig: %s\n", g_status);
        delete_saved_key();
    }

    // 2. Key vom User abfragen (max 3 Versuche)
    for (int attempt = 1; attempt <= 3; ++attempt) {
        printf("\n[LICENSE] Versuch %d/3\n", attempt);
        if (!ask_key_dialog()) {
            snprintf(g_status, sizeof(g_status), "Keine Eingabe");
            continue;
        }
        if (verify_key()) {
            save_key(); // Key lokal speichern fuer naechsten Start
            printf("[LICENSE] OK — %s\n", g_status);
            printf("[LICENSE] Key gespeichert — wird beim naechsten Start automatisch geladen\n");
            return true;
        }
        printf("[LICENSE] %s\n", g_status);
    }

    snprintf(g_status, sizeof(g_status), "Kein gueltiger Key nach 3 Versuchen");
    return false;
}

} // namespace license
