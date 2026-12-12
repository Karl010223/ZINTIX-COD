// Config-Sync: Pollt die Web-Config und uebernimmt die Settings in die zx::-Globals.
// Einmal pro Sekunde, non-blocking per WinHTTP async.
#pragma once
#include <Windows.h>
#include <winhttp.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <string>

// json.hpp fuer das parsen
#include "json.hpp"
using njson = nlohmann::json;

#pragma comment(lib, "winhttp.lib")

// forward: alle zx::-settings die wir ueberschreiben
namespace zx {
	// aimbot
	extern bool  b_aimbot; extern int i_aimkey, i_aim_fov; extern bool b_draw_fov;
	extern int   i_smooth_mode, i_aimspeed, i_smooth; extern bool b_predict; extern int i_rcs;
	extern int   i_priority; extern bool b_bones[4]; extern int i_maxdist;
	extern bool  b_vischeck, b_ignore_team;
	// esp
	extern bool  b_esp, b_esp_box, b_esp_skel, b_esp_name, b_esp_dist, b_esp_health;
	extern bool  b_esp_snap, b_esp_weapon, b_esp_plates;
	extern float b_esp_box_col[4], b_esp_skel_col[4], b_esp_name_col[4], b_esp_dist_col[4];
	extern float b_esp_health_col[4], b_esp_snap_col[4], b_esp_weapon_col[4], b_esp_plates_col[4];
	extern float col_visible[4], col_hidden[4], col_team[4];
	extern int   i_box_style, i_espdist; extern float f_esp_thick, f_skel_thick;
	// radar
	extern bool  b_radar; extern int i_radar_size; extern float f_radar_zoom;
	// world
	extern bool  b_world; extern int i_world_dist; extern bool b_world_names, b_world_dist;
	extern int   i_world_font;
	extern bool  b_w_crates, b_w_weapons, b_w_ammo, b_w_plates, b_w_cash;
	extern bool  b_w_killstreaks, b_w_selfrevive, b_w_gasmask;
	extern bool  b_w_buystation, b_w_vehicles, b_w_supply;
	extern bool  b_w_zone, b_w_traps, b_w_contracts;
	// misc
	extern bool  b_watermark, b_show_fps; extern int i_lang;
	// dma
	extern int   i_dma_device; extern bool b_dma_autoreconnect; extern int i_dma_retry, i_dma_rate;
	// aim device
	extern int   i_aimdev; extern char s_aimdev_port[64]; extern int i_aimdev_baud;
	// overlay
	extern int   i_overlay_mode, i_fps; extern bool b_vsync, b_overlay_streamproof;
	extern int   i_game_res, i_game_fov;
}

namespace cfgsync {

inline char g_config_url[512] = ""; // https://zintix-webmenu.XXX.workers.dev/api/config?key=LIZENZ
inline bool g_enabled = false;
inline std::uint64_t g_last_poll = 0;
inline int g_poll_interval_ms = 1000;

// helper: json-wert in zx-bool schreiben
inline void jbool(const njson& j, const char* key, bool& dst) {
	if (j.contains(key) && j[key].is_boolean()) dst = j[key].get<bool>();
}
inline void jint(const njson& j, const char* key, int& dst) {
	if (j.contains(key) && j[key].is_number()) dst = j[key].get<int>();
}
inline void jfloat(const njson& j, const char* key, float& dst) {
	if (j.contains(key) && j[key].is_number()) dst = j[key].get<float>();
}
inline void jcol(const njson& j, const char* key, float dst[4]) {
	if (j.contains(key) && j[key].is_array() && j[key].size() >= 4) {
		for (int i = 0; i < 4; ++i) dst[i] = j[key][i].get<float>();
	}
}
inline void jstr(const njson& j, const char* key, char* dst, int maxlen) {
	if (j.contains(key) && j[key].is_string()) {
		const std::string s = j[key].get<std::string>();
		strncpy(dst, s.c_str(), maxlen - 1);
		dst[maxlen - 1] = '\0';
	}
}

// config-json in die zx::-globals uebernehmen
inline void apply_config(const njson& c)
{
	// aimbot
	jbool(c, "b_aimbot", zx::b_aimbot);
	jint(c, "i_aimkey", zx::i_aimkey);
	jint(c, "i_aim_fov", zx::i_aim_fov);
	jbool(c, "b_draw_fov", zx::b_draw_fov);
	jint(c, "i_smooth_mode", zx::i_smooth_mode);
	jint(c, "i_aimspeed", zx::i_aimspeed);
	jint(c, "i_smooth", zx::i_smooth);
	jbool(c, "b_predict", zx::b_predict);
	jint(c, "i_rcs", zx::i_rcs);
	jint(c, "i_priority", zx::i_priority);
	jint(c, "i_maxdist", zx::i_maxdist);
	jbool(c, "b_vischeck", zx::b_vischeck);
	jbool(c, "b_ignore_team", zx::b_ignore_team);
	if (c.contains("b_bones") && c["b_bones"].is_array() && c["b_bones"].size() >= 4) {
		for (int i = 0; i < 4; ++i) zx::b_bones[i] = c["b_bones"][i].get<bool>();
	}
	// esp
	jbool(c, "b_esp", zx::b_esp);
	jbool(c, "b_esp_box", zx::b_esp_box);
	jcol(c, "b_esp_box_col", zx::b_esp_box_col);
	jbool(c, "b_esp_skel", zx::b_esp_skel);
	jcol(c, "b_esp_skel_col", zx::b_esp_skel_col);
	jbool(c, "b_esp_name", zx::b_esp_name);
	jcol(c, "b_esp_name_col", zx::b_esp_name_col);
	jbool(c, "b_esp_dist", zx::b_esp_dist);
	jcol(c, "b_esp_dist_col", zx::b_esp_dist_col);
	jbool(c, "b_esp_health", zx::b_esp_health);
	jcol(c, "b_esp_health_col", zx::b_esp_health_col);
	jbool(c, "b_esp_snap", zx::b_esp_snap);
	jcol(c, "b_esp_snap_col", zx::b_esp_snap_col);
	jbool(c, "b_esp_weapon", zx::b_esp_weapon);
	jcol(c, "b_esp_weapon_col", zx::b_esp_weapon_col);
	jbool(c, "b_esp_plates", zx::b_esp_plates);
	jcol(c, "b_esp_plates_col", zx::b_esp_plates_col);
	jint(c, "i_box_style", zx::i_box_style);
	jcol(c, "col_visible", zx::col_visible);
	jcol(c, "col_hidden", zx::col_hidden);
	jcol(c, "col_team", zx::col_team);
	jint(c, "i_espdist", zx::i_espdist);
	jfloat(c, "f_esp_thick", zx::f_esp_thick);
	jfloat(c, "f_skel_thick", zx::f_skel_thick);
	// radar
	jbool(c, "b_radar", zx::b_radar);
	jint(c, "i_radar_size", zx::i_radar_size);
	jfloat(c, "f_radar_zoom", zx::f_radar_zoom);
	// world
	jbool(c, "b_world", zx::b_world);
	jint(c, "i_world_dist", zx::i_world_dist);
	jbool(c, "b_world_names", zx::b_world_names);
	jbool(c, "b_world_dist", zx::b_world_dist);
	jbool(c, "b_w_crates", zx::b_w_crates);
	jbool(c, "b_w_weapons", zx::b_w_weapons);
	jbool(c, "b_w_ammo", zx::b_w_ammo);
	jbool(c, "b_w_plates", zx::b_w_plates);
	jbool(c, "b_w_cash", zx::b_w_cash);
	jbool(c, "b_w_killstreaks", zx::b_w_killstreaks);
	jbool(c, "b_w_selfrevive", zx::b_w_selfrevive);
	jbool(c, "b_w_gasmask", zx::b_w_gasmask);
	jbool(c, "b_w_buystation", zx::b_w_buystation);
	jbool(c, "b_w_vehicles", zx::b_w_vehicles);
	jbool(c, "b_w_supply", zx::b_w_supply);
	jbool(c, "b_w_zone", zx::b_w_zone);
	jbool(c, "b_w_traps", zx::b_w_traps);
	jbool(c, "b_w_contracts", zx::b_w_contracts);
	// misc
	jbool(c, "b_watermark", zx::b_watermark);
	jbool(c, "b_show_fps", zx::b_show_fps);
	// dma
	jint(c, "i_dma_device", zx::i_dma_device);
	jbool(c, "b_dma_autoreconnect", zx::b_dma_autoreconnect);
	jint(c, "i_dma_retry", zx::i_dma_retry);
	jint(c, "i_dma_rate", zx::i_dma_rate);
	// aim device
	jint(c, "i_aimdev", zx::i_aimdev);
	jstr(c, "s_aimdev_port", zx::s_aimdev_port, sizeof(zx::s_aimdev_port));
	jint(c, "i_aimdev_baud", zx::i_aimdev_baud);
	// overlay
	jint(c, "i_overlay_mode", zx::i_overlay_mode);
	jint(c, "i_fps", zx::i_fps);
	jbool(c, "b_vsync", zx::b_vsync);
	jbool(c, "b_overlay_streamproof", zx::b_overlay_streamproof);
	jint(c, "i_game_res", zx::i_game_res);
	jint(c, "i_game_fov", zx::i_game_fov);
}

// synchroner HTTP-GET (wird im hintergrund-thread aufgerufen)
inline std::string http_get(const char* url)
{
	std::string surl(url);
	bool ssl = surl.rfind("https://", 0) == 0;
	std::string rest = surl.substr(ssl ? 8 : 7);
	std::string host, path;
	const auto slash = rest.find('/');
	if (slash != std::string::npos) { host = rest.substr(0, slash); path = rest.substr(slash); }
	else { host = rest; path = "/"; }

	wchar_t whost[256] = {}, wpath[512] = {};
	MultiByteToWideChar(CP_UTF8, 0, host.c_str(), -1, whost, 255);
	MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, wpath, 511);

	HINTERNET ses = WinHttpOpen(L"ZintixSync/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
	if (!ses) return "";
	HINTERNET con = WinHttpConnect(ses, whost, ssl ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT, 0);
	if (!con) { WinHttpCloseHandle(ses); return ""; }
	HINTERNET req = WinHttpOpenRequest(con, L"GET", wpath, nullptr, nullptr, nullptr, ssl ? WINHTTP_FLAG_SECURE : 0);
	if (!req) { WinHttpCloseHandle(con); WinHttpCloseHandle(ses); return ""; }

	if (!WinHttpSendRequest(req, nullptr, 0, nullptr, 0, 0, 0) ||
		!WinHttpReceiveResponse(req, nullptr)) {
		WinHttpCloseHandle(req); WinHttpCloseHandle(con); WinHttpCloseHandle(ses);
		return "";
	}

	std::string body;
	char buf[4096];
	DWORD read = 0;
	while (WinHttpReadData(req, buf, sizeof(buf), &read) && read > 0) {
		body.append(buf, read);
		read = 0;
	}

	WinHttpCloseHandle(req); WinHttpCloseHandle(con); WinHttpCloseHandle(ses);
	return body;
}

// einmal pro frame aufrufen — pollt nur wenn genug zeit vergangen ist
inline void poll()
{
	if (!g_enabled || g_config_url[0] == '\0') return;
	const std::uint64_t now = GetTickCount64();
	if (now - g_last_poll < static_cast<std::uint64_t>(g_poll_interval_ms)) return;
	g_last_poll = now;

	const std::string body = http_get(g_config_url);
	if (body.empty()) return;

	try {
		const njson cfg = njson::parse(body);
		apply_config(cfg);
	} catch (...) {
		// ungültiges json — ignorieren
	}
}

} // namespace cfgsync
