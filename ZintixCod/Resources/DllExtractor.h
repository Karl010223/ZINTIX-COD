// DllExtractor: eingebettete DLLs beim Start neben die EXE extrahieren.
// Nur wenn die Datei noch nicht existiert oder kleiner als erwartet ist.
#pragma once
#include <Windows.h>
#include <cstdio>
#include "resource_ids.h"

namespace dllextract {

inline bool extract_resource(int resource_id, const char* filename) {
    // Pfad neben der EXE
    char path[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    char* slash = strrchr(path, '\\');
    if (slash) *(slash + 1) = '\0';
    strcat_s(path, filename);

    // Pruefen ob schon da
    HANDLE hf = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (hf != INVALID_HANDLE_VALUE) {
        DWORD size = GetFileSize(hf, nullptr);
        CloseHandle(hf);
        if (size > 1024) return true; // existiert und ist nicht leer
    }

    // Aus Ressource laden
    HRSRC res = FindResourceA(nullptr, MAKEINTRESOURCEA(resource_id), RT_RCDATA);
    if (!res) { printf("[DLL] Ressource %d nicht gefunden\n", resource_id); return false; }
    HGLOBAL mem = LoadResource(nullptr, res);
    if (!mem) return false;
    void* data = LockResource(mem);
    DWORD size = SizeofResource(nullptr, res);
    if (!data || size == 0) return false;

    // Schreiben
    hf = CreateFileA(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf == INVALID_HANDLE_VALUE) {
        printf("[DLL] Kann %s nicht schreiben\n", path);
        return false;
    }
    DWORD written = 0;
    WriteFile(hf, data, size, &written, nullptr);
    CloseHandle(hf);
    printf("[DLL] Extrahiert: %s (%lu KB)\n", filename, size / 1024);
    return written == size;
}

inline void extract_all() {
    extract_resource(IDR_VMM_DLL,   "vmm.dll");
    extract_resource(IDR_LEECHCORE, "leechcore.dll");
    extract_resource(IDR_FTD3XX,    "FTD3XX.dll");
}

} // namespace dllextract
