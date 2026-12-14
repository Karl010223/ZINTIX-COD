// Offset-Autoupdater mit Ed25519-Signaturpruefung.
// Profil wird nur angewendet wenn die Signatur zum einkompilierten Public Key passt.
// Nutzt Windows BCrypt (nativ, kein externer Crypto-Code).
#pragma once
#include "ConfigSync.h"  // http_get, njson
#include "../SDK/CodSDK.h"
#include "../Dumper/PatternScan.h"
#include "../Dumper/OffsetDumper.h"
#include "../Dumper/SelfDump.h"
#include <fstream>
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")

namespace offsetsync {

// --- Ed25519 Public Key (vom Schlüsselpaar, NICHT der private!) ---
static constexpr uint8_t SIGNING_KEY[32] = {
    0x3f, 0xe7, 0x34, 0x1d, 0x38, 0x59, 0x58, 0x78,
    0xad, 0x1f, 0xa0, 0xe3, 0x00, 0x01, 0x90, 0x63,
    0xce, 0x4a, 0x24, 0x49, 0x2f, 0x4d, 0x7a, 0x13,
    0x47, 0x7e, 0xe3, 0xf9, 0x5f, 0x77, 0x31, 0xf9
};

// Worker-URL
inline char g_profil_url[512] = "https://profil.zintixdma.com/profil";
inline char g_upload_token[256] = "";  // PUT-Token (Schreiben)
inline char g_read_token[256] = "";    // GET-Token (Lesen)
inline char g_launcher[16] = "steam";

// Tokens aus zintix_tokens.ini laden (neben der .exe, NICHT im Repo)
// Format: read_token=abc123\nupload_token=def456
inline void load_tokens() {
    // Pfad relativ zur EXE, nicht CWD
    char ini_path[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, ini_path, MAX_PATH);
    char* sl = strrchr(ini_path, '\\');
    if (sl) *(sl + 1) = '\0';
    strcat_s(ini_path, "zintix_tokens.ini");
    FILE* f = nullptr;
    fopen_s(&f, ini_path, "r");
    if (!f) { printf("[OFFSET] zintix_tokens.ini nicht gefunden — kein Auth\n"); return; }
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        // Zeilenumbruch weg
        char* nl = strchr(line, '\n'); if (nl) *nl = '\0';
        nl = strchr(line, '\r'); if (nl) *nl = '\0';
        if (strncmp(line, "read_token=", 11) == 0)
            strncpy(g_read_token, line + 11, sizeof(g_read_token) - 1);
        else if (strncmp(line, "upload_token=", 13) == 0)
            strncpy(g_upload_token, line + 13, sizeof(g_upload_token) - 1);
        else if (strncmp(line, "launcher=", 9) == 0)
            strncpy(g_launcher, line + 9, sizeof(g_launcher) - 1);
    }
    fclose(f);
    printf("[OFFSET] Tokens geladen (read=%s upload=%s)\n",
        g_read_token[0] ? "ja" : "nein", g_upload_token[0] ? "ja" : "nein");
}

// Status
inline bool g_applied = false;
inline char g_status[256] = "nicht geladen";

// --- Hex-Hilfsfunktionen ---

inline void to_hex(uint32_t v, char* dst, int n) { snprintf(dst, n, "0x%x", v); }

inline bool from_hex(const std::string& hex, uint8_t* out, size_t out_len) {
    if (hex.size() != out_len * 2) return false;
    for (size_t i = 0; i < out_len; i++) {
        unsigned int b;
        if (sscanf(hex.c_str() + i * 2, "%02x", &b) != 1) return false;
        out[i] = (uint8_t)b;
    }
    return true;
}

// --- Ed25519-Verifikation via Windows BCrypt ---

inline bool verify_ed25519(const uint8_t* pub_key, const uint8_t* msg, size_t msg_len,
    const uint8_t* sig, size_t sig_len)
{
    if (sig_len != 64) return false;

    BCRYPT_ALG_HANDLE alg = nullptr;
    // "Ed25519" ist der BCrypt-Algorithmusname fuer Ed25519 (ab Win10 1903)
    if (BCryptOpenAlgorithmProvider(&alg, L"Ed25519", nullptr, 0) != 0) {
        printf("[OFFSET] Ed25519 nicht verfuegbar (Windows zu alt?)\n");
        return false;
    }

    // Ed25519 Public Key Blob: BCRYPT_ECCKEY_BLOB Header + 32 Byte Key
    // BCRYPT_EDDSA_PUBLIC_GENERIC_MAGIC = 0x50444445 ('EDDP')
    struct {
        BCRYPT_ECCKEY_BLOB hdr;
        uint8_t key[32];
    } blob = {};
    blob.hdr.dwMagic = 0x50444445; // BCRYPT_EDDSA_PUBLIC_GENERIC_MAGIC
    blob.hdr.cbKey = 32;
    memcpy(blob.key, pub_key, 32);

    BCRYPT_KEY_HANDLE key_handle = nullptr;
    bool ok = false;

    NTSTATUS st = BCryptImportKeyPair(alg, nullptr, BCRYPT_ECCPUBLIC_BLOB, &key_handle,
        (PUCHAR)&blob, sizeof(blob), 0);
    if (st != 0) {
        printf("[OFFSET] Ed25519 Key-Import fehlgeschlagen (0x%08lX)\n", st);
        BCryptCloseAlgorithmProvider(alg, 0);
        return false;
    }
    if (key_handle)
    {
        ok = BCryptVerifySignature(key_handle, nullptr,
            (PUCHAR)msg, (ULONG)msg_len,
            (PUCHAR)sig, (ULONG)sig_len, 0) == 0;
        BCryptDestroyKey(key_handle);
    }

    BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

// --- Signatur aus HTTP-Antwort pruefen ---

inline bool verify_profile(const std::string& body, const std::string& sig_hex) {
    if (sig_hex.empty() || sig_hex.size() != 128) {
        printf("[OFFSET] Keine oder ungueltige Signatur\n");
        return false;
    }
    uint8_t sig[64];
    if (!from_hex(sig_hex, sig, 64)) {
        printf("[OFFSET] Signatur-Hex ungueltig\n");
        return false;
    }
    bool ok = verify_ed25519(SIGNING_KEY, (const uint8_t*)body.c_str(), body.size(), sig, 64);
    if (!ok) printf("[OFFSET] SIGNATUR UNGUELTIG — Profil wird verworfen\n");
    else printf("[OFFSET] Signatur OK\n");
    return ok;
}

// --- HTTP GET mit Response-Header (erweitert cfgsync::http_get) ---

struct HttpResponse {
    std::string body;
    std::string signature; // X-Signature Header
    int status = 0;
};

inline HttpResponse http_get_signed(const char* url) {
    HttpResponse r;
    std::string surl(url);
    bool ssl = surl.rfind("https://", 0) == 0;
    std::string rest = surl.substr(ssl ? 8 : 7);
    std::string host, path;
    auto sl = rest.find('/');
    if (sl != std::string::npos) { host = rest.substr(0, sl); path = rest.substr(sl); }
    else { host = rest; path = "/"; }

    wchar_t whost[256] = {}, wpath[512] = {};
    MultiByteToWideChar(CP_UTF8, 0, host.c_str(), -1, whost, 255);
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, wpath, 511);

    HINTERNET ses = WinHttpOpen(L"ZintixSync/3.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!ses) return r;
    HINTERNET con = WinHttpConnect(ses, whost, ssl ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT, 0);
    if (!con) { WinHttpCloseHandle(ses); return r; }
    HINTERNET req = WinHttpOpenRequest(con, L"GET", wpath, nullptr, nullptr, nullptr, ssl ? WINHTTP_FLAG_SECURE : 0);
    if (!req) { WinHttpCloseHandle(con); WinHttpCloseHandle(ses); return r; }
    // Lesetoken mitsenden
    if (g_read_token[0]) {
        char hdr[512];
        snprintf(hdr, sizeof(hdr), "Authorization: Bearer %s", g_read_token);
        wchar_t whdr[512] = {};
        MultiByteToWideChar(CP_UTF8, 0, hdr, -1, whdr, 511);
        WinHttpAddRequestHeaders(req, whdr, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
    }

    if (!WinHttpSendRequest(req, nullptr, 0, nullptr, 0, 0, 0) ||
        !WinHttpReceiveResponse(req, nullptr)) {
        WinHttpCloseHandle(req); WinHttpCloseHandle(con); WinHttpCloseHandle(ses); return r;
    }

    // Status
    DWORD st = 0, sz = sizeof(st);
    WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &st, &sz, nullptr);
    r.status = (int)st;

    // X-Signature Header lesen
    wchar_t sig_buf[256] = {};
    DWORD sig_sz = sizeof(sig_buf);
    if (WinHttpQueryHeaders(req, WINHTTP_QUERY_CUSTOM, L"X-Signature", sig_buf, &sig_sz, nullptr)) {
        char sig_a[256] = {};
        WideCharToMultiByte(CP_UTF8, 0, sig_buf, -1, sig_a, 255, nullptr, nullptr);
        r.signature = sig_a;
    }

    // Body
    char buf[4096]; DWORD rd = 0;
    while (WinHttpReadData(req, buf, sizeof(buf), &rd) && rd > 0) { r.body.append(buf, rd); rd = 0; }
    WinHttpCloseHandle(req); WinHttpCloseHandle(con); WinHttpCloseHandle(ses);
    return r;
}

// --- Offset-Parser ---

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

inline bool apply_offsets(const njson& profile) {
    const njson* o = nullptr;
    if (profile.contains("offsets") && profile["offsets"].is_object()) o = &profile["offsets"];
    else if (profile.contains("globals") && profile["globals"].is_object()) o = &profile["globals"];
    else return false;

    // 0 ist gueltig ("Funktion aus"), fehlende Felder kommen als jp()=0 UND key fehlt im json
    auto set = [&o](uintptr_t& dst, uintptr_t v, const char* key) {
        if (o->contains(key)) dst = v;
    };

    set(cod::globals::ref_def,            jp(*o, "ref_def_ptr"), "ref_def_ptr");
    if (!o->contains("ref_def_ptr") && o->contains("ref_def"))
        set(cod::globals::ref_def,        jp(*o, "ref_def"), "ref_def");
    set(cod::globals::name_array,         jp(*o, "name_array"), "name_array");
    set(cod::globals::camera_base,        jp(*o, "camera_base"), "camera_base");
    set(cod::globals::game_mode,          jp(*o, "game_mode"), "game_mode");
    set(cod::globals::weapon_definitions, jp(*o, "weapon_definitions"), "weapon_definitions");
    set(cod::globals::loot_ptr,           jp(*o, "loot_ptr"), "loot_ptr");
    set(cod::globals::distribute,         jp(*o, "distribute"), "distribute");
    set(cod::camera::base, jp(*o, "camera_base"), "camera_base");
    set(cod::camera::pos,  jp(*o, "camera_pos"), "camera_pos");
    set(cod::local::visible_client_bits, jp(*o, "visible_client_bits"), "visible_client_bits");
    set(cod::local::scoreboard,          jp(*o, "scoreboard"), "scoreboard");
    set(cod::local::scoreboard_size,     jp(*o, "scoreboardsize"), "scoreboardsize");
    set(cod::player::size,  jp(*o, "Player.size"), "Player.size");
    set(cod::player::valid, jp(*o, "Player.valid"), "Player.valid");
    set(cod::player::pos,   jp(*o, "Player.pos"), "Player.pos");
    set(cod::player::team,  jp(*o, "Player.team"), "Player.team");
    set(cod::player::stance,jp(*o, "Player.stance"), "Player.stance");
    set(cod::bone::base_pos,  jp(*o, "Bone.bone_base"), "Bone.bone_base");
    set(cod::bone::size,      jp(*o, "Bone.size"), "Bone.size");
    set(cod::bone::offset,    jp(*o, "Bone.offset"), "Bone.offset");
    return true;
}

// --- HTTP PUT ---

inline bool http_put(const char* url, const char* token, const std::string& body) {
    std::string surl(url);
    bool ssl = surl.rfind("https://", 0) == 0;
    std::string rest = surl.substr(ssl ? 8 : 7);
    std::string host, path;
    auto sl = rest.find('/');
    if (sl != std::string::npos) { host = rest.substr(0, sl); path = rest.substr(sl); }
    else { host = rest; path = "/"; }

    wchar_t whost[256] = {}, wpath[512] = {};
    MultiByteToWideChar(CP_UTF8, 0, host.c_str(), -1, whost, 255);
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, wpath, 511);

    HINTERNET ses = WinHttpOpen(L"ZintixSync/3.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!ses) return false;
    HINTERNET con = WinHttpConnect(ses, whost, ssl ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT, 0);
    if (!con) { WinHttpCloseHandle(ses); return false; }
    HINTERNET req = WinHttpOpenRequest(con, L"PUT", wpath, nullptr, nullptr, nullptr, ssl ? WINHTTP_FLAG_SECURE : 0);
    if (!req) { WinHttpCloseHandle(con); WinHttpCloseHandle(ses); return false; }

    char hdr[512];
    snprintf(hdr, sizeof(hdr), "Authorization: Bearer %s\r\nContent-Type: application/json", token);
    wchar_t whdr[512] = {};
    MultiByteToWideChar(CP_UTF8, 0, hdr, -1, whdr, 511);
    WinHttpAddRequestHeaders(req, whdr, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);

    bool ok = WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
        (LPVOID)body.c_str(), (DWORD)body.size(), (DWORD)body.size(), 0)
        && WinHttpReceiveResponse(req, nullptr);

    DWORD status = 0; DWORD sz = sizeof(status);
    WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &sz, nullptr);
    WinHttpCloseHandle(req); WinHttpCloseHandle(con); WinHttpCloseHandle(ses);
    return ok && status == 200;
}

// --- Consensus API: Community-verified offsets ---

inline bool consensus_submit(uint32_t pe_ts, const std::string& offsets_json, const char* hwid) {
    char ts_hex[32]; snprintf(ts_hex, sizeof(ts_hex), "0x%08X", pe_ts);
    std::string body = "{\"pe_timestamp\":\"";
    body += ts_hex;
    body += "\",\"offsets_json\":";
    body += offsets_json;
    body += ",\"hwid\":\"";
    body += hwid;
    body += "\"}";
    char resp[2048] = {};
    bool ok = false;
    // Use cloudcfg-style POST to zintixdma.com
    HINTERNET ses = WinHttpOpen(L"ZintixCOD/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!ses) return false;
    HINTERNET con = WinHttpConnect(ses, L"zintixdma.com", 443, 0);
    if (!con) { WinHttpCloseHandle(ses); return false; }
    HINTERNET req = WinHttpOpenRequest(con, L"POST", L"/api/offsets/submit", nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE);
    if (!req) { WinHttpCloseHandle(con); WinHttpCloseHandle(ses); return false; }
    const wchar_t* hdrs = L"Content-Type: application/json\r\n";
    BOOL sent = WinHttpSendRequest(req, hdrs, -1, (void*)body.c_str(), (DWORD)body.size(), (DWORD)body.size(), 0);
    if (sent && WinHttpReceiveResponse(req, nullptr)) {
        DWORD rd = 0;
        WinHttpReadData(req, resp, sizeof(resp) - 1, &rd);
        resp[rd] = '\0';
        ok = rd > 0 && strstr(resp, "\"ok\":true") != nullptr;
    }
    WinHttpCloseHandle(req); WinHttpCloseHandle(con); WinHttpCloseHandle(ses);
    if (ok) printf("[OFFSET] Consensus-Submit OK\n");
    else printf("[OFFSET] Consensus-Submit fehlgeschlagen\n");
    return ok;
}

inline bool consensus_fetch(uint32_t pe_ts) {
    wchar_t path[256];
    char ts_hex[32]; snprintf(ts_hex, sizeof(ts_hex), "0x%08X", pe_ts);
    swprintf(path, 256, L"/api/offsets/latest?ts=%hs", ts_hex);
    char resp[16384] = {};
    HINTERNET ses = WinHttpOpen(L"ZintixCOD/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!ses) return false;
    HINTERNET con = WinHttpConnect(ses, L"zintixdma.com", 443, 0);
    if (!con) { WinHttpCloseHandle(ses); return false; }
    HINTERNET req = WinHttpOpenRequest(con, L"GET", path, nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE);
    if (!req) { WinHttpCloseHandle(con); WinHttpCloseHandle(ses); return false; }
    BOOL sent = WinHttpSendRequest(req, nullptr, 0, nullptr, 0, 0, 0);
    if (!sent || !WinHttpReceiveResponse(req, nullptr)) {
        WinHttpCloseHandle(req); WinHttpCloseHandle(con); WinHttpCloseHandle(ses); return false;
    }
    DWORD rd = 0;
    WinHttpReadData(req, resp, sizeof(resp) - 1, &rd);
    resp[rd] = '\0';
    WinHttpCloseHandle(req); WinHttpCloseHandle(con); WinHttpCloseHandle(ses);
    if (rd == 0 || !strstr(resp, "\"found\":true")) return false;

    // Parse consensus offsets and apply
    njson j;
    try { j = njson::parse(resp); } catch (...) { return false; }
    if (!j.contains("offsets") || !j["offsets"].is_object()) return false;
    njson profile;
    profile["offsets"] = j["offsets"];
    if (apply_offsets(profile)) {
        int conf = j.contains("confirmations") ? j["confirmations"].get<int>() : 0;
        printf("[OFFSET] Consensus-Offsets geladen (%d Bestaetigungen)\n", conf);
        return true;
    }
    return false;
}

// --- EXE Version Check ---

inline char g_update_version[32] = "";
inline char g_update_url[512] = "";
inline bool g_update_available = false;

inline void check_exe_update(const char* current_version) {
    wchar_t path[256];
    swprintf(path, 256, L"/api/update?v=%hs&product=cod", current_version);
    char resp[2048] = {};
    HINTERNET ses = WinHttpOpen(L"ZintixCOD/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!ses) return;
    HINTERNET con = WinHttpConnect(ses, L"zintixdma.com", 443, 0);
    if (!con) { WinHttpCloseHandle(ses); return; }
    HINTERNET req = WinHttpOpenRequest(con, L"GET", path, nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE);
    if (!req) { WinHttpCloseHandle(con); WinHttpCloseHandle(ses); return; }
    BOOL sent = WinHttpSendRequest(req, nullptr, 0, nullptr, 0, 0, 0);
    if (!sent || !WinHttpReceiveResponse(req, nullptr)) {
        WinHttpCloseHandle(req); WinHttpCloseHandle(con); WinHttpCloseHandle(ses); return;
    }
    DWORD rd = 0;
    WinHttpReadData(req, resp, sizeof(resp) - 1, &rd);
    resp[rd] = '\0';
    WinHttpCloseHandle(req); WinHttpCloseHandle(con); WinHttpCloseHandle(ses);
    if (rd == 0) return;
    njson j;
    try { j = njson::parse(resp); } catch (...) { return; }
    if (j.contains("update") && j["update"].is_boolean() && j["update"].get<bool>()) {
        g_update_available = true;
        if (j.contains("version") && j["version"].is_string())
            strncpy(g_update_version, j["version"].get<std::string>().c_str(), sizeof(g_update_version) - 1);
        if (j.contains("url") && j["url"].is_string())
            strncpy(g_update_url, j["url"].get<std::string>().c_str(), sizeof(g_update_url) - 1);
        printf("[UPDATE] Neue Version verfuegbar: %s\n", g_update_version);
    }
}

// --- Dump -> JSON ---

inline std::string dump_to_profile_json(const dumper::DumpResult& res) {
    njson profile;
    profile["format"] = 1;
    profile["game"] = "cod";
    profile["launcher"] = std::string(g_launcher);
    char stamp[32]; snprintf(stamp, sizeof(stamp), "0x%08X", res.pe.timestamp);
    profile["pe_stamp"] = stamp;
    profile["shape"] = std::string("auto_") + stamp;
    profile["version"] = 1;
    profile["note"] = "auto-dump by zintix tool";
    njson offsets;
    for (auto& g : res.globals) {
        if (g.found) {
            char hex[32]; snprintf(hex, sizeof(hex), "0x%llX", (unsigned long long)g.value);
            offsets[g.name] = hex;
        }
    }
    profile["offsets"] = offsets;
    return profile.dump(2);
}

// --- Hauptfunktion ---

inline bool fetch_and_apply(cod::ReadFn fn, void* ctx, uint64_t base) {
    load_tokens();
    dumper::PeInfo pe{};
    if (!dumper::parse_pe(fn, ctx, base, pe) || pe.timestamp == 0) {
        snprintf(g_status, sizeof(g_status), "PE-Header nicht lesbar");
        return false;
    }
    if (pe.timestamp == cod::globals::timestamp && g_applied) {
        snprintf(g_status, sizeof(g_status), "Build 0x%08X — Offsets aktuell", pe.timestamp);
        return true;
    }

    char stamp_hex[32];
    to_hex(pe.timestamp, stamp_hex, sizeof(stamp_hex));
    char url[1024];
    snprintf(url, sizeof(url), "%s/%s/%s", g_profil_url, stamp_hex, g_launcher);

    // 1. Profil vom Worker holen
    printf("[OFFSET] GET %s\n", url);
    auto resp = http_get_signed(url);

    if (resp.status == 200 && !resp.body.empty()) {
        // 2. Signatur pruefen
        if (!verify_profile(resp.body, resp.signature)) {
            snprintf(g_status, sizeof(g_status), "Build 0x%08X — Signatur ungueltig, verworfen", pe.timestamp);
            printf("[OFFSET] %s\n", g_status);
            // NICHT anwenden — weiter zum Dump
        } else {
            // 3. Signatur OK — Offsets anwenden
            njson profile;
            bool parse_ok = false;
            try { profile = njson::parse(resp.body); parse_ok = true; } catch (...) {}
            if (!parse_ok) { /* weiter zum dump */ }
            else
            if (apply_offsets(profile)) {
                cod::globals::timestamp = pe.timestamp;
                g_applied = true;
                int ver = 0;
                if (profile.contains("version") && profile["version"].is_number())
                    ver = profile["version"].get<int>();
                snprintf(g_status, sizeof(g_status), "Build 0x%08X v%d — signiert + geladen", pe.timestamp, ver);
                printf("[OFFSET] %s\n", g_status);
                return true;
            }
        }
    }

    // 4. Consensus-Offsets versuchen (community-verifiziert, ohne Signatur)
    printf("[OFFSET] Pruefe Consensus-Offsets...\n");
    if (consensus_fetch(pe.timestamp)) {
        cod::globals::timestamp = pe.timestamp;
        g_applied = true;
        snprintf(g_status, sizeof(g_status), "Build 0x%08X — Consensus-Offsets geladen", pe.timestamp);
        printf("[OFFSET] %s\n", g_status);
        return true;
    }

    // 5. Kein Profil und kein Consensus — SelfDump: Spielmodul abziehen
    //    und an den Server schicken (der erzeugt daraus die Offsets)
    printf("[OFFSET] Starte SelfDump (Hintergrund)...\n");
    {
        // SelfDump-ReadFn Adapter: von cod::ReadFn auf SelfDump::ReadFn
        static cod::ReadFn s_fn = fn;
        static void* s_ctx = ctx;
        SelfDump::ReadFn leser = [](uint64_t addr, void* buf, size_t size) -> bool {
            return s_fn(s_ctx, addr, buf, size);
        };

        char dump_file[MAX_PATH];
        snprintf(dump_file, sizeof(dump_file), "zintix_dump_%08X.vydump", pe.timestamp);

        static std::atomic<bool> cancel{false};
        SelfDump::Options opt; // Defaults: 3 passes, 4s delay, 4MB chunks, 32MB blocks

        auto log_fn = [](const std::string& line) {
            printf("[DUMP] %s\n", line.c_str());
        };

        // Dump im Hintergrund starten (blockiert ~60s, nicht im Render-Thread)
        static uint32_t s_stamp = pe.timestamp;
        static char s_dump_file[MAX_PATH];
        strncpy_s(s_dump_file, dump_file, sizeof(s_dump_file) - 1);

        std::thread([=]() {
            SelfDump::Result r = SelfDump::CreateDump(
                base, s_stamp, s_dump_file, leser, opt, &cancel, log_fn);

            if (!r.ok) {
                printf("[DUMP] Fehlgeschlagen: %s\n", r.error.c_str());
                return;
            }
            printf("[DUMP] Fertig: %llu MB, %d leere Seiten von %d, SHA %s\n",
                (unsigned long long)(r.compressedSize >> 20),
                r.zeroPagesFinal, r.totalPages, r.sha256.substr(0, 12).c_str());

            // Upload an Server (R2 bucket via Worker)
            if (g_upload_token[0] != '\0') {
                // Datei lesen und hochladen
                std::ifstream f(s_dump_file, std::ios::binary);
                if (f.is_open()) {
                    std::string data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
                    f.close();
                    char up_url[1024];
                    char stamp_hex[32];
                    to_hex(s_stamp, stamp_hex, sizeof(stamp_hex));
                    snprintf(up_url, sizeof(up_url), "%s/dump/%s/%s", g_profil_url, stamp_hex, g_launcher);
                    printf("[DUMP] Upload %llu MB an %s...\n", (unsigned long long)(data.size() >> 20), up_url);
                    if (http_put(up_url, g_upload_token, data))
                        printf("[DUMP] Upload OK\n");
                    else
                        printf("[DUMP] Upload fehlgeschlagen\n");
                }
            }
        }).detach();
    }

    // Kompilierte Offsets verwenden während der Dump im Hintergrund läuft
    snprintf(g_status, sizeof(g_status), "Build 0x%08X — kompilierte Offsets + Dump laeuft", pe.timestamp);
    printf("[OFFSET] %s\n", g_status);
    return false;
}

} // namespace offsetsync
