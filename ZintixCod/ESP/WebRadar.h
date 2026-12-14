// Web-Radar Client: sendet game-state per WebSocket an den Cloudflare Worker.
// Nutzt WinHTTP WebSocket API (Windows built-in, kein extra dependency).
// Aufruf: einmal pro Frame WebRadar::send_state() mit dem aktuellen EspState.
#pragma once
#include "CodSDK.h"
#include "Entities.h"
#include "Renderer.h"
#include <Windows.h>
#include <winhttp.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>

#pragma comment(lib, "winhttp.lib")

namespace webradar {

// konfiguration — wird aus dem menue gesetzt oder hardcoded
inline char g_url[256] = ""; // "wss://zintix-radar.DEIN-ACCOUNT.workers.dev/ws/feed?key=SECRET"
inline bool g_enabled = false;
inline bool g_connected = false;

// winhttp handles
inline HINTERNET g_session = nullptr;
inline HINTERNET g_connect = nullptr;
inline HINTERNET g_request = nullptr;
inline HINTERNET g_websocket = nullptr;

inline bool connect(const char* url)
{
	disconnect();

	// url parsen: wss://host/path?query
	std::string surl(url);
	bool ssl = surl.rfind("wss://", 0) == 0;
	std::string rest = surl.substr(ssl ? 6 : 5); // nach wss:// oder ws://
	std::string host, path;
	const auto slash = rest.find('/');
	if (slash != std::string::npos) {
		host = rest.substr(0, slash);
		path = rest.substr(slash);
	} else {
		host = rest;
		path = "/";
	}

	// host -> wchar
	wchar_t whost[256] = {};
	MultiByteToWideChar(CP_UTF8, 0, host.c_str(), -1, whost, 255);
	wchar_t wpath[512] = {};
	MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, wpath, 511);

	g_session = WinHttpOpen(L"ZintixRadar/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
	if (!g_session) return false;

	g_connect = WinHttpConnect(g_session, whost, ssl ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT, 0);
	if (!g_connect) { disconnect(); return false; }

	g_request = WinHttpOpenRequest(g_connect, L"GET", wpath, nullptr, nullptr, nullptr,
		ssl ? WINHTTP_FLAG_SECURE : 0);
	if (!g_request) { disconnect(); return false; }

	if (!WinHttpSetOption(g_request, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0)) {
		disconnect(); return false;
	}

	if (!WinHttpSendRequest(g_request, nullptr, 0, nullptr, 0, 0, 0)) {
		disconnect(); return false;
	}

	if (!WinHttpReceiveResponse(g_request, nullptr)) {
		disconnect(); return false;
	}

	g_websocket = WinHttpWebSocketCompleteUpgrade(g_request, 0);
	if (!g_websocket) { disconnect(); return false; }

	// request handle nicht mehr gebraucht nach upgrade
	WinHttpCloseHandle(g_request);
	g_request = nullptr;

	g_connected = true;
	return true;
}

inline void disconnect()
{
	g_connected = false;
	if (g_websocket) { WinHttpWebSocketClose(g_websocket, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, nullptr, 0); WinHttpCloseHandle(g_websocket); g_websocket = nullptr; }
	if (g_request) { WinHttpCloseHandle(g_request); g_request = nullptr; }
	if (g_connect) { WinHttpCloseHandle(g_connect); g_connect = nullptr; }
	if (g_session) { WinHttpCloseHandle(g_session); g_session = nullptr; }
}

// game-state als JSON senden. format passt zum worker-protokoll.
// wird einmal pro frame aufgerufen, aber nur alle ~100ms tatsaechlich gesendet (rate limit).
inline std::uint64_t g_last_send = 0;

inline void send_state(const esp::EspState& s)
{
	if (!g_enabled || !g_connected || !g_websocket || !s.valid) return;

	const std::uint64_t now = GetTickCount64();
	if (now - g_last_send < 100) return; // max 10 updates/s
	g_last_send = now;

	// JSON bauen — kompakt, nur was der viewer braucht
	std::string json = "{\"type\":\"state\",\"data\":{";

	// lokale position
	json += "\"local\":{\"x\":" + std::to_string(s.camera.x) + ",\"y\":" + std::to_string(s.camera.y) + "},";

	// spieler
	json += "\"players\":[";
	bool first = true;
	for (int slot = 0; slot < cod::kMaxSlots; ++slot) {
		if (slot == s.local_index) continue;
		const std::uint64_t p = s.client_base + static_cast<std::uint64_t>(slot) * cod::player::size;
		if (!cod::rd<std::uint8_t>(s.fn, s.ctx, p + cod::player::valid)) continue;

		// name_array: pointer dereferenzieren, name_index statt slot
		const std::uint64_t na_ptr = cod::rd<std::uint64_t>(s.fn, s.ctx, s.base + cod::name_array::ptr);
		const auto name_idx = cod::rd<std::int32_t>(s.fn, s.ctx, p + cod::player::name_index);
		if (!cod::is_heap(na_ptr) || name_idx < 0 || name_idx >= 1000) continue;
		const std::uint64_t ne = na_ptr + static_cast<std::uint64_t>(name_idx) * cod::name_array::size;
		// alive-Check entfernt (entry_alive bei 0x78 unzuverlaessig, health-basiert im Main-Loop)

		// position: pos ist ein pointer auf vec3, kein direkter vec3
		const auto pp = cod::rd<std::uint64_t>(s.fn, s.ctx, p + cod::player::pos);
		if (!cod::is_heap(pp)) continue;
		const cod::Vec3 pos = cod::rd<cod::Vec3>(s.fn, s.ctx, pp + cod::player::pos_data);
		if (!cod::plausible_pos(pos)) continue;

		const float dist = cod::dist_m(s.camera, pos);
		if (dist > 2000.0f) continue; // nur spieler in 2km radius

		// team
		const auto team = static_cast<int>(cod::rd<std::uint8_t>(s.fn, s.ctx, p + cod::player::team));
		const bool tm = (team == s.local_team && team != 0);

		// vis
		const bool vis = esp::is_visible(s.fn, s.ctx, s.client_info, slot);

		// hp
		const int hp = cod::rd<std::int32_t>(s.fn, s.ctx, ne + cod::name_array::entry_health);

		// name
		char name[33] = {};
		s.fn(s.ctx, ne + cod::name_array::entry_name, name, 32);
		for (char& c : name) if (c && (c < 32 || c > 126)) c = '?';
		// json-escape: einfach nicht-ascii rauswerfen
		for (char& c : name) if (c == '"' || c == '\\') c = '_';

		if (!first) json += ',';
		first = false;
		json += "{\"x\":" + std::to_string(pos.x);
		json += ",\"y\":" + std::to_string(pos.y);
		json += ",\"dist\":" + std::to_string(static_cast<int>(dist));
		json += ",\"hp\":" + std::to_string(hp);
		json += ",\"tm\":" + std::string(tm ? "true" : "false");
		json += ",\"vis\":" + std::string(vis ? "true" : "false");
		if (name[0]) json += ",\"name\":\"" + std::string(name) + "\"";
		json += "}";
	}
	json += "]}}";

	// senden
	const auto err = WinHttpWebSocketSend(g_websocket, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,
		(void*)json.c_str(), static_cast<DWORD>(json.size()));
	if (err != ERROR_SUCCESS) {
		// verbindung verloren
		g_connected = false;
	}
}

} // namespace webradar
