// Offset-Autoupdater: liest PE-Stamp per DMA, holt Profil vom Worker, wendet Offsets an.
// Wenn kein Profil vorhanden: Dumper laufen lassen, Profil hochladen, lokal anwenden.
// Nutzt cfgsync::http_get (WinHTTP), json.hpp, dumper::dump_offsets — alles schon im Projekt.
// Aufruf: offsetsync::fetch_and_apply(dma_read, nullptr, base) nach DMA-Init.
#pragma once
#include "ConfigSync.h"  // http_get, njson
#include "../SDK/CodSDK.h"
#include "../Dumper/PatternScan.h" // parse_pe
#include "../Dumper/OffsetDumper.h" // dump_offsets

namespace offsetsync {

// Worker-URL
inline char g_profil_url[512] = "https://profil.zintixdma.com/profil";
inline char g_upload_token[256] = ""; // PUT-Token, leer = kein Upload
inline char g_launcher[16] = "steam";

// Status
inline bool g_applied = false;
inline char g_status[256] = "nicht geladen";

inline void to_hex(uint32_t v, char* dst, int n) {
    snprintf(dst, n, "0x%x", v);
}

// offset aus json lesen (hex-string oder int)
inline uintptr_t jp(const njson& j, const char* key) {
    if (!j.contains(key)) return 0;
    const auto& v = j[key];
    if (v.is_string()) {
        const std::string s = v.get<std::string>();
        if (s == "platzhalter" || s.empty()) return 0;
        return (uintptr_t)strtoull(s.c_str(), nullptr, 0);
    }
    if (v.is_number_unsigned()) return v.get<uintptr_t>();
    if (v.is_number_integer()) return (uintptr_t)v.get<int64_t>();
    return 0;
}

// offsets aus profil-json auf die cod::-structs schreiben
inline bool apply_offsets(const njson& profile) {
    // profil vom kollegen: offsets unter "offsets"
    // eigener dump: offsets unter "globals"
    const njson* o = nullptr;
    if (profile.contains("offsets") && profile["offsets"].is_object())
        o = &profile["offsets"];
    else if (profile.contains("globals") && profile["globals"].is_object())
        o = &profile["globals"];
    else return false;

    auto set = [](uintptr_t& dst, uintptr_t v) { if (v != 0) dst = v; };

    // globals — beide Namensformen (Kollegenprofil und eigener Dump)
    set(cod::globals::ref_def,            jp(*o, "ref_def_ptr"));
    if (cod::globals::ref_def == 0xE7C8828) // fallback auf dump-name
        set(cod::globals::ref_def,        jp(*o, "ref_def"));
    set(cod::globals::name_array,         jp(*o, "name_array"));
    set(cod::globals::camera_base,        jp(*o, "camera_base"));
    set(cod::globals::game_mode,          jp(*o, "game_mode"));
    set(cod::globals::weapon_definitions, jp(*o, "weapon_definitions"));
    set(cod::globals::loot_ptr,           jp(*o, "loot_ptr"));
    set(cod::globals::distribute,         jp(*o, "distribute"));

    set(cod::camera::base, jp(*o, "camera_base"));
    set(cod::camera::pos,  jp(*o, "camera_pos"));

    set(cod::local::visible_client_bits, jp(*o, "visible_client_bits"));
    set(cod::local::scoreboard,          jp(*o, "scoreboard"));
    set(cod::local::scoreboard_size,     jp(*o, "scoreboardsize"));

    set(cod::player::size,  jp(*o, "Player.size"));
    set(cod::player::valid, jp(*o, "Player.valid"));
    set(cod::player::pos,   jp(*o, "Player.pos"));
    set(cod::player::team,  jp(*o, "Player.team"));
    set(cod::player::stance,jp(*o, "Player.stance"));

    set(cod::bone::base_pos,  jp(*o, "Bone.bone_base"));
    set(cod::bone::size,      jp(*o, "Bone.size"));
    set(cod::bone::offset,    jp(*o, "Bone.offset"));

    return true;
}

// --- HTTP PUT (fuer Profil-Upload) ---

inline bool http_put(const char* url, const char* token, const std::string& body) {
    std::string surl(url);
    bool ssl = surl.rfind("https://", 0) == 0;
    std::string rest = surl.substr(ssl ? 8 : 7);
    std::string host, path;
    const auto sl = rest.find('/');
    if (sl != std::string::npos) { host = rest.substr(0, sl); path = rest.substr(sl); }
    else { host = rest; path = "/"; }

    wchar_t whost[256] = {}, wpath[512] = {};
    MultiByteToWideChar(CP_UTF8, 0, host.c_str(), -1, whost, 255);
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, wpath, 511);

    HINTERNET ses = WinHttpOpen(L"ZintixSync/2.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!ses) return false;
    HINTERNET con = WinHttpConnect(ses, whost, ssl ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT, 0);
    if (!con) { WinHttpCloseHandle(ses); return false; }
    HINTERNET req = WinHttpOpenRequest(con, L"PUT", wpath, nullptr, nullptr, nullptr, ssl ? WINHTTP_FLAG_SECURE : 0);
    if (!req) { WinHttpCloseHandle(con); WinHttpCloseHandle(ses); return false; }

    // Auth + Content-Type Header
    char auth_hdr[512];
    snprintf(auth_hdr, sizeof(auth_hdr), "Authorization: Bearer %s\r\nContent-Type: application/json", token);
    wchar_t wauth[512] = {};
    MultiByteToWideChar(CP_UTF8, 0, auth_hdr, -1, wauth, 511);
    WinHttpAddRequestHeaders(req, wauth, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);

    bool ok = WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
        (LPVOID)body.c_str(), (DWORD)body.size(), (DWORD)body.size(), 0)
        && WinHttpReceiveResponse(req, nullptr);

    // Status pruefen
    DWORD status = 0; DWORD sz = sizeof(status);
    WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        nullptr, &status, &sz, nullptr);

    WinHttpCloseHandle(req); WinHttpCloseHandle(con); WinHttpCloseHandle(ses);
    return ok && status == 200;
}

// --- DumpResult -> Profil-JSON (Kollegenformat) ---

inline std::string dump_to_profile_json(const dumper::DumpResult& res) {
    njson profile;
    profile["format"] = 1;
    profile["game"] = "cod";
    profile["launcher"] = std::string(g_launcher);

    char stamp[32];
    snprintf(stamp, sizeof(stamp), "0x%08X", res.pe.timestamp);
    profile["pe_stamp"] = stamp;
    profile["shape"] = std::string("auto_") + stamp;
    profile["version"] = 1;
    profile["note"] = "auto-dump by zintix tool";

    njson offsets;
    for (auto& g : res.globals) {
        if (g.found) {
            char hex[32];
            snprintf(hex, sizeof(hex), "0x%llX", (unsigned long long)g.value);
            offsets[g.name] = hex;
        }
    }
    profile["offsets"] = offsets;

    return profile.dump(2);
}

// --- Hauptfunktion ---

inline bool fetch_and_apply(cod::ReadFn fn, void* ctx, uint64_t base) {
    // 1. PE-Stamp per DMA lesen
    dumper::PeInfo pe{};
    if (!dumper::parse_pe(fn, ctx, base, pe) || pe.timestamp == 0) {
        snprintf(g_status, sizeof(g_status), "PE-Header nicht lesbar");
        return false;
    }

    // 2. Schon geladen?
    if (pe.timestamp == cod::globals::timestamp && g_applied) {
        snprintf(g_status, sizeof(g_status), "Build 0x%08X — Offsets aktuell", pe.timestamp);
        return true;
    }

    // 3. Profil vom Worker holen
    char stamp_hex[32];
    to_hex(pe.timestamp, stamp_hex, sizeof(stamp_hex));
    char url[1024];
    snprintf(url, sizeof(url), "%s/%s/%s", g_profil_url, stamp_hex, g_launcher);

    printf("[OFFSET] Lade Profil: %s\n", url);
    std::string body = cfgsync::http_get(url);

    // 4. Profil da? -> anwenden
    if (!body.empty()) {
        njson profile;
        try { profile = njson::parse(body); }
        catch (...) {
            printf("[OFFSET] JSON-Fehler beim Parsen\n");
            body.clear(); // fallthrough zum Dump
        }
        if (!body.empty()) {
            if (apply_offsets(profile)) {
                cod::globals::timestamp = pe.timestamp;
                g_applied = true;
                int ver = 0;
                if (profile.contains("version") && profile["version"].is_number())
                    ver = profile["version"].get<int>();
                snprintf(g_status, sizeof(g_status), "Build 0x%08X v%d — Offsets vom Server", pe.timestamp, ver);
                printf("[OFFSET] %s\n", g_status);
                return true;
            }
        }
    }

    // 5. Kein Profil -> selber dumpen
    printf("[OFFSET] Kein Profil vorhanden — starte Autodump...\n");
    dumper::DumpResult dump = dumper::dump_offsets(fn, ctx, base);

    int found = 0;
    for (auto& g : dump.globals) if (g.found) found++;
    if (found == 0) {
        snprintf(g_status, sizeof(g_status), "Build 0x%08X — Dump fehlgeschlagen (0 Offsets)", pe.timestamp);
        printf("[OFFSET] %s\n", g_status);
        return false;
    }
    printf("[OFFSET] Dump: %d Offsets gefunden\n", found);

    // 6. Dump als Profil-JSON formatieren
    std::string profile_json = dump_to_profile_json(dump);

    // 7. Profil hochladen (wenn Token vorhanden)
    if (g_upload_token[0] != '\0') {
        printf("[OFFSET] Lade Profil hoch...\n");
        if (http_put(url, g_upload_token, profile_json)) {
            printf("[OFFSET] Profil hochgeladen — naechster Start bekommt es direkt\n");
        } else {
            printf("[OFFSET] Upload fehlgeschlagen (Token? Netzwerk?)\n");
        }
    } else {
        printf("[OFFSET] Kein Upload-Token — Profil nur lokal\n");
    }

    // 8. Lokal anwenden
    njson profile;
    try { profile = njson::parse(profile_json); } catch (...) { return false; }

    if (apply_offsets(profile)) {
        cod::globals::timestamp = pe.timestamp;
        g_applied = true;
        snprintf(g_status, sizeof(g_status), "Build 0x%08X — Offsets aus Autodump (%d gefunden)", pe.timestamp, found);
        printf("[OFFSET] %s\n", g_status);
        return true;
    }

    return false;
}

} // namespace offsetsync
