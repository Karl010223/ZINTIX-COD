// Config: Einstellungen in zintix_config.ini speichern/laden.
// Datei liegt neben der .exe — NICHT im Repo.
#pragma once
#include <Windows.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>

namespace config {

inline char g_path[MAX_PATH] = {};

inline void init_path() {
    if (g_path[0]) return;
    // Config in %APPDATA%\ZINTIX\ damit sie bei ZIP-Updates erhalten bleibt
    char appdata[MAX_PATH] = {};
    if (GetEnvironmentVariableA("APPDATA", appdata, MAX_PATH) > 0) {
        snprintf(g_path, MAX_PATH, "%s\\ZINTIX", appdata);
        CreateDirectoryA(g_path, nullptr); // erstellen falls nicht da
        snprintf(g_path, MAX_PATH, "%s\\ZINTIX\\ZintixCod_config.ini", appdata);
    } else {
        // Fallback: neben der EXE
        GetModuleFileNameA(nullptr, g_path, MAX_PATH);
        char* dot = strrchr(g_path, '.');
        if (dot) *dot = '\0';
        strcat_s(g_path, "_config.ini");
    }
}

// --- Writer ---
inline FILE* g_fp = nullptr;
inline void begin_save() {
    init_path();
    fopen_s(&g_fp, g_path, "w");
    if (!g_fp) { printf("[CFG] Kann %s nicht schreiben\n", g_path); return; }
    fprintf(g_fp, "; ZINTIX COD Config — automatisch generiert\n");
}
inline void save_bool(const char* key, bool v) { if (g_fp) fprintf(g_fp, "%s=%d\n", key, v ? 1 : 0); }
inline void save_int(const char* key, int v)   { if (g_fp) fprintf(g_fp, "%s=%d\n", key, v); }
inline void save_float(const char* key, float v) { if (g_fp) fprintf(g_fp, "%s=%.6f\n", key, v); }
inline void save_col(const char* key, float c[4]) {
    if (g_fp) fprintf(g_fp, "%s=%.3f,%.3f,%.3f,%.3f\n", key, c[0], c[1], c[2], c[3]);
}
inline void save_str(const char* key, const char* v) { if (g_fp) fprintf(g_fp, "%s=%s\n", key, v); }
inline void end_save() { if (g_fp) { fclose(g_fp); g_fp = nullptr; printf("[CFG] Gespeichert: %s\n", g_path); } }

// --- Reader ---
struct Entry { char key[64]; char val[256]; };
inline Entry g_entries[256];
inline int g_entry_count = 0;

inline bool load() {
    init_path();
    g_entry_count = 0;
    FILE* f = nullptr;
    fopen_s(&f, g_path, "r");
    if (!f) { printf("[CFG] %s nicht gefunden — Standardwerte\n", g_path); return false; }
    char line[320];
    while (fgets(line, sizeof(line), f) && g_entry_count < 256) {
        if (line[0] == ';' || line[0] == '#' || line[0] == '\n') continue;
        char* eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        auto& e = g_entries[g_entry_count++];
        strncpy_s(e.key, line, 63);
        // val: trim newline
        char* v = eq + 1;
        size_t vlen = strlen(v);
        while (vlen > 0 && (v[vlen-1] == '\n' || v[vlen-1] == '\r')) v[--vlen] = '\0';
        strncpy_s(e.val, v, 255);
    }
    fclose(f);
    printf("[CFG] %d Einstellungen geladen aus %s\n", g_entry_count, g_path);
    return true;
}

inline const char* find(const char* key) {
    for (int i = 0; i < g_entry_count; ++i)
        if (_stricmp(g_entries[i].key, key) == 0) return g_entries[i].val;
    return nullptr;
}
inline void load_bool(const char* key, bool& v) { auto s = find(key); if (s) v = (atoi(s) != 0); }
inline void load_int(const char* key, int& v)   { auto s = find(key); if (s) v = atoi(s); }
inline void load_float(const char* key, float& v) { auto s = find(key); if (s) v = (float)atof(s); }
inline void load_col(const char* key, float c[4]) {
    auto s = find(key);
    if (s) sscanf_s(s, "%f,%f,%f,%f", &c[0], &c[1], &c[2], &c[3]);
}
inline void load_str(const char* key, char* dst, int maxlen) {
    auto s = find(key); if (s) strncpy_s(dst, maxlen, s, maxlen - 1);
}

} // namespace config
