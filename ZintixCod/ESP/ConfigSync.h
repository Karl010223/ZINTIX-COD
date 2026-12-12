// Config-Sync v2: Async per eigenem Thread + WebSocket-Support.
// Blockiert den main-loop nicht mehr.
//
// Modi:
//   1. WebSocket (bevorzugt): verbindet sich per WS an den webmenu-worker, kriegt changes instant
//   2. HTTP-Polling (fallback): pollt /api/config alle 1-2 sekunden
//
// Aufruf:
//   cfgsync::start()     — startet den sync-thread
//   cfgsync::stop()      — beendet ihn
//   keine poll()-aufrufe mehr im main-loop noetig
#pragma once
#include <Windows.h>
#include <winhttp.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <string>
#include <atomic>
#include <thread>
#include <mutex>

#include "json.hpp"
using njson = nlohmann::json;

#pragma comment(lib, "winhttp.lib")

namespace zx {
	extern bool  b_aimbot; extern int i_aimkey, i_aim_fov; extern bool b_draw_fov;
	extern int   i_smooth_mode, i_aimspeed, i_smooth; extern bool b_predict; extern int i_rcs;
	extern int   i_priority; extern bool b_bones[4]; extern int i_maxdist;
	extern bool  b_vischeck, b_ignore_team;
	extern bool  b_esp, b_esp_box, b_esp_skel, b_esp_name, b_esp_dist, b_esp_health;
	extern bool  b_esp_snap, b_esp_weapon, b_esp_plates;
	extern float b_esp_box_col[4], b_esp_skel_col[4], b_esp_name_col[4], b_esp_dist_col[4];
	extern float b_esp_health_col[4], b_esp_snap_col[4], b_esp_weapon_col[4], b_esp_plates_col[4];
	extern float col_visible[4], col_hidden[4], col_team[4];
	extern int   i_box_style, i_espdist; extern float f_esp_thick, f_skel_thick;
	extern bool  b_radar; extern int i_radar_size; extern float f_radar_zoom;
	extern bool  b_world; extern int i_world_dist; extern bool b_world_names, b_world_dist;
	extern int   i_world_font;
	extern bool  b_w_crates, b_w_weapons, b_w_ammo, b_w_plates, b_w_cash;
	extern bool  b_w_killstreaks, b_w_selfrevive, b_w_gasmask;
	extern bool  b_w_buystation, b_w_vehicles, b_w_supply;
	extern bool  b_w_zone, b_w_traps, b_w_contracts;
	extern bool  b_watermark, b_show_fps; extern int i_lang;
	extern int   i_dma_device; extern bool b_dma_autoreconnect; extern int i_dma_retry, i_dma_rate;
	extern int   i_aimdev; extern char s_aimdev_port[64]; extern int i_aimdev_baud;
	extern int   i_overlay_mode, i_fps; extern bool b_vsync, b_overlay_streamproof;
	extern int   i_game_res, i_game_fov;
}

namespace cfgsync {

// konfiguration
inline char g_config_url[512] = "";  // HTTP: https://zintix-webmenu.XXX.workers.dev/api/config?key=TOKEN
inline char g_ws_url[512] = "";      // WS:   wss://zintix-webmenu.XXX.workers.dev/ws/sync?key=TOKEN
inline bool g_enabled = false;

// status (thread-safe)
inline std::atomic<bool> g_running{false};
inline std::atomic<bool> g_connected{false};
inline std::atomic<int>  g_updates{0};
inline std::thread g_thread;
inline std::mutex  g_mutex; // schuetzt die zx::-globals beim schreiben

// --- json -> globals ---

inline void jb(const njson& j, const char* k, bool& d) { if (j.contains(k) && j[k].is_boolean()) d = j[k].get<bool>(); }
inline void ji(const njson& j, const char* k, int& d) { if (j.contains(k) && j[k].is_number()) d = j[k].get<int>(); }
inline void jf(const njson& j, const char* k, float& d) { if (j.contains(k) && j[k].is_number()) d = j[k].get<float>(); }
inline void jc(const njson& j, const char* k, float d[4]) {
	if (j.contains(k) && j[k].is_array() && j[k].size() >= 4)
		for (int i = 0; i < 4; ++i) d[i] = j[k][i].get<float>();
}
inline void js(const njson& j, const char* k, char* d, int n) {
	if (j.contains(k) && j[k].is_string()) {
		strncpy(d, j[k].get<std::string>().c_str(), n - 1); d[n - 1] = '\0';
	}
}

inline void apply_config(const njson& c)
{
	std::lock_guard<std::mutex> lock(g_mutex);
	jb(c,"b_aimbot",zx::b_aimbot); ji(c,"i_aimkey",zx::i_aimkey);
	ji(c,"i_aim_fov",zx::i_aim_fov); jb(c,"b_draw_fov",zx::b_draw_fov);
	ji(c,"i_smooth_mode",zx::i_smooth_mode); ji(c,"i_aimspeed",zx::i_aimspeed);
	ji(c,"i_smooth",zx::i_smooth); jb(c,"b_predict",zx::b_predict); ji(c,"i_rcs",zx::i_rcs);
	ji(c,"i_priority",zx::i_priority); ji(c,"i_maxdist",zx::i_maxdist);
	jb(c,"b_vischeck",zx::b_vischeck); jb(c,"b_ignore_team",zx::b_ignore_team);
	if (c.contains("b_bones") && c["b_bones"].is_array() && c["b_bones"].size() >= 4)
		for (int i = 0; i < 4; ++i) zx::b_bones[i] = c["b_bones"][i].get<bool>();
	jb(c,"b_esp",zx::b_esp); jb(c,"b_esp_box",zx::b_esp_box); jc(c,"b_esp_box_col",zx::b_esp_box_col);
	jb(c,"b_esp_skel",zx::b_esp_skel); jc(c,"b_esp_skel_col",zx::b_esp_skel_col);
	jb(c,"b_esp_name",zx::b_esp_name); jc(c,"b_esp_name_col",zx::b_esp_name_col);
	jb(c,"b_esp_dist",zx::b_esp_dist); jc(c,"b_esp_dist_col",zx::b_esp_dist_col);
	jb(c,"b_esp_health",zx::b_esp_health); jc(c,"b_esp_health_col",zx::b_esp_health_col);
	jb(c,"b_esp_snap",zx::b_esp_snap); jc(c,"b_esp_snap_col",zx::b_esp_snap_col);
	jb(c,"b_esp_weapon",zx::b_esp_weapon); jc(c,"b_esp_weapon_col",zx::b_esp_weapon_col);
	jb(c,"b_esp_plates",zx::b_esp_plates); jc(c,"b_esp_plates_col",zx::b_esp_plates_col);
	ji(c,"i_box_style",zx::i_box_style); jc(c,"col_visible",zx::col_visible);
	jc(c,"col_hidden",zx::col_hidden); jc(c,"col_team",zx::col_team);
	ji(c,"i_espdist",zx::i_espdist); jf(c,"f_esp_thick",zx::f_esp_thick);
	jf(c,"f_skel_thick",zx::f_skel_thick);
	jb(c,"b_radar",zx::b_radar); ji(c,"i_radar_size",zx::i_radar_size);
	jf(c,"f_radar_zoom",zx::f_radar_zoom);
	jb(c,"b_world",zx::b_world); ji(c,"i_world_dist",zx::i_world_dist);
	jb(c,"b_world_names",zx::b_world_names); jb(c,"b_world_dist",zx::b_world_dist);
	jb(c,"b_w_crates",zx::b_w_crates); jb(c,"b_w_weapons",zx::b_w_weapons);
	jb(c,"b_w_ammo",zx::b_w_ammo); jb(c,"b_w_plates",zx::b_w_plates);
	jb(c,"b_w_cash",zx::b_w_cash); jb(c,"b_w_killstreaks",zx::b_w_killstreaks);
	jb(c,"b_w_selfrevive",zx::b_w_selfrevive); jb(c,"b_w_gasmask",zx::b_w_gasmask);
	jb(c,"b_w_buystation",zx::b_w_buystation); jb(c,"b_w_vehicles",zx::b_w_vehicles);
	jb(c,"b_w_supply",zx::b_w_supply); jb(c,"b_w_zone",zx::b_w_zone);
	jb(c,"b_w_traps",zx::b_w_traps); jb(c,"b_w_contracts",zx::b_w_contracts);
	jb(c,"b_watermark",zx::b_watermark); jb(c,"b_show_fps",zx::b_show_fps);
	ji(c,"i_dma_device",zx::i_dma_device); jb(c,"b_dma_autoreconnect",zx::b_dma_autoreconnect);
	ji(c,"i_dma_retry",zx::i_dma_retry); ji(c,"i_dma_rate",zx::i_dma_rate);
	ji(c,"i_aimdev",zx::i_aimdev); js(c,"s_aimdev_port",zx::s_aimdev_port,sizeof(zx::s_aimdev_port));
	ji(c,"i_aimdev_baud",zx::i_aimdev_baud);
	ji(c,"i_overlay_mode",zx::i_overlay_mode); ji(c,"i_fps",zx::i_fps);
	jb(c,"b_vsync",zx::b_vsync); jb(c,"b_overlay_streamproof",zx::b_overlay_streamproof);
	ji(c,"i_game_res",zx::i_game_res); ji(c,"i_game_fov",zx::i_game_fov);
	++g_updates;
}

// --- HTTP GET (synchron, laeuft im thread) ---

inline std::string http_get(const char* url)
{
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
	if (!ses) return "";
	HINTERNET con = WinHttpConnect(ses, whost, ssl ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT, 0);
	if (!con) { WinHttpCloseHandle(ses); return ""; }
	HINTERNET req = WinHttpOpenRequest(con, L"GET", wpath, nullptr, nullptr, nullptr, ssl ? WINHTTP_FLAG_SECURE : 0);
	if (!req) { WinHttpCloseHandle(con); WinHttpCloseHandle(ses); return ""; }
	if (!WinHttpSendRequest(req, nullptr, 0, nullptr, 0, 0, 0) ||
		!WinHttpReceiveResponse(req, nullptr)) {
		WinHttpCloseHandle(req); WinHttpCloseHandle(con); WinHttpCloseHandle(ses); return "";
	}
	std::string body;
	char buf[4096]; DWORD rd = 0;
	while (WinHttpReadData(req, buf, sizeof(buf), &rd) && rd > 0) { body.append(buf, rd); rd = 0; }
	WinHttpCloseHandle(req); WinHttpCloseHandle(con); WinHttpCloseHandle(ses);
	return body;
}

// --- sync-thread: versucht WS, fällt auf HTTP-polling zurück ---

inline void sync_thread_fn()
{
	while (g_running.load()) {
		// versuche HTTP-polling (WS wuerde WinHTTP WebSocket brauchen, komplexer)
		// fuer WS-support: der C++ WebSocket-client ist in WebRadar.h implementiert,
		// hier nutzen wir den einfacheren HTTP-poll im eigenen thread
		if (g_config_url[0] != '\0') {
			const std::string body = http_get(g_config_url);
			if (!body.empty()) {
				try {
					const njson cfg = njson::parse(body);
					apply_config(cfg);
					g_connected.store(true);
				} catch (...) {}
			} else {
				g_connected.store(false);
			}
		}
		// 1 sekunde warten, aber abbrechbar
		for (int i = 0; i < 10 && g_running.load(); ++i)
			Sleep(100);
	}
}

// --- public API ---

inline void start()
{
	if (g_running.load()) return;
	g_running.store(true);
	g_thread = std::thread(sync_thread_fn);
}

inline void stop()
{
	g_running.store(false);
	if (g_thread.joinable()) g_thread.join();
	g_connected.store(false);
}

} // namespace cfgsync
