// Aim-Device: Serial-Kommunikation fuer KMBox, Makcu, Arduino, Makcu Controller.
// Sendet Mausbewegungen ueber COM-Port oder Netzwerk.
// Jedes Device hat sein eigenes Protokoll.
#pragma once
#include <Windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include "MakcuSimple.h"

namespace zx {
	extern int   i_aimdev;        // 0=KMBox B+, 1=KMBox Net, 2=Makcu, 3=Arduino, 4=Keins, 5=Makcu Controller
	extern float f_makcu_strength; // Makcu Controller: Pixel->Zaehler Staerke (0.5-2.0)
	extern char  s_aimdev_port[64];
	extern int   i_aimdev_baud;   // 0=115200, 1=4000000, 2=9600
	extern int   i_aimdev_state;  // 0=rot, 1=gelb, 2=gruen
}

namespace aim {

// baudrate aus dem index
inline int baud_from_index(int idx)
{
	switch (idx) {
		case 0: return 115200;
		case 1: return 4000000;
		case 2: return 9600;
		default: return 115200;
	}
}

// serial-handle (lazy init, persistent)
class SerialDevice {
public:
	bool open(const char* port, int baud)
	{
		close();
		handle_ = CreateFileA(port, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
			OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (handle_ == INVALID_HANDLE_VALUE) return false;

		DCB dcb{};
		dcb.DCBlength = sizeof(dcb);
		if (!GetCommState(handle_, &dcb)) { close(); return false; }
		dcb.BaudRate = static_cast<DWORD>(baud);
		dcb.ByteSize = 8;
		dcb.Parity   = NOPARITY;
		dcb.StopBits = ONESTOPBIT;
		dcb.fDtrControl = DTR_CONTROL_ENABLE;
		if (!SetCommState(handle_, &dcb)) { close(); return false; }

		COMMTIMEOUTS to{};
		to.ReadTotalTimeoutConstant = 50;
		to.WriteTotalTimeoutConstant = 50;
		SetCommTimeouts(handle_, &to);

		connected_ = true;
		return true;
	}

	void close()
	{
		if (handle_ != INVALID_HANDLE_VALUE) {
			CloseHandle(handle_);
			handle_ = INVALID_HANDLE_VALUE;
		}
		connected_ = false;
	}

	bool send(const void* data, int len)
	{
		if (!connected_) return false;
		DWORD written = 0;
		return WriteFile(handle_, data, static_cast<DWORD>(len), &written, nullptr) && written == static_cast<DWORD>(len);
	}

	bool is_connected() const { return connected_; }
	~SerialDevice() { close(); }

private:
	HANDLE handle_ = INVALID_HANDLE_VALUE;
	bool connected_ = false;
};

inline SerialDevice g_serial;

// --- device-spezifische protokolle ---

// KMBox B+: sendet 10-byte pakete: [0xAA, cmd, dx_lo, dx_hi, dy_lo, dy_hi, 0, 0, 0, checksum]
inline bool send_kmbox_bplus(float dx, float dy)
{
	const std::int16_t ix = static_cast<std::int16_t>(dx);
	const std::int16_t iy = static_cast<std::int16_t>(dy);
	std::uint8_t pkt[10] = {};
	pkt[0] = 0xAA;
	pkt[1] = 0x01; // move command
	pkt[2] = static_cast<std::uint8_t>(ix & 0xFF);
	pkt[3] = static_cast<std::uint8_t>((ix >> 8) & 0xFF);
	pkt[4] = static_cast<std::uint8_t>(iy & 0xFF);
	pkt[5] = static_cast<std::uint8_t>((iy >> 8) & 0xFF);
	std::uint8_t sum = 0;
	for (int i = 0; i < 9; ++i) sum += pkt[i];
	pkt[9] = sum;
	return g_serial.send(pkt, 10);
}

// KMBox Net: UDP-basiert. sendet json-aehnliches paket an IP:port.
// vereinfacht: nutzt den serial-port als IP:port string und sendet per UDP.
inline bool send_kmbox_net(float dx, float dy)
{
	// KMBox Net protokoll: "km.move(dx,dy)\r\n"
	char buf[64];
	snprintf(buf, sizeof(buf), "km.move(%d,%d)\r\n",
		static_cast<int>(dx), static_cast<int>(dy));
	return g_serial.send(buf, static_cast<int>(strlen(buf)));
}

// Makcu: aehnlich wie KMBox, 8-byte pakete
inline bool send_makcu(float dx, float dy)
{
	const std::int16_t ix = static_cast<std::int16_t>(dx);
	const std::int16_t iy = static_cast<std::int16_t>(dy);
	std::uint8_t pkt[8] = {};
	pkt[0] = 0x5A; // header
	pkt[1] = 0x01; // move
	pkt[2] = static_cast<std::uint8_t>(ix & 0xFF);
	pkt[3] = static_cast<std::uint8_t>((ix >> 8) & 0xFF);
	pkt[4] = static_cast<std::uint8_t>(iy & 0xFF);
	pkt[5] = static_cast<std::uint8_t>((iy >> 8) & 0xFF);
	pkt[6] = 0;
	pkt[7] = static_cast<std::uint8_t>(pkt[0] ^ pkt[1] ^ pkt[2] ^ pkt[3] ^ pkt[4] ^ pkt[5]);
	return g_serial.send(pkt, 8);
}

// Arduino: einfaches text-protokoll "M dx dy\n"
inline bool send_arduino(float dx, float dy)
{
	char buf[32];
	snprintf(buf, sizeof(buf), "M %d %d\n",
		static_cast<int>(dx), static_cast<int>(dy));
	return g_serial.send(buf, static_cast<int>(strlen(buf)));
}

// Makcu Controller: km.move() Textprotokoll mit Pixel-zu-Zaehler-Umrechnung + Dithering
inline bool send_makcu_controller(float dx, float dy)
{
	int cx, cy;
	makcu::pixel_to_counts(dx, dy, zx::f_makcu_strength, cx, cy);
	if (cx == 0 && cy == 0) return true;
	return makcu::move(cx, cy);
}

// --- auto-detect ---

// probe: port oeffnen, daten senden, antwort lesen, port schliessen
inline int probe_port(const char* port, int baud, const void* send_data, int send_len,
	void* recv_buf, int recv_max, int wait_ms = 100)
{
	HANDLE h = CreateFileA(port, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
		OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (h == INVALID_HANDLE_VALUE) return -1;

	DCB dcb{}; dcb.DCBlength = sizeof(dcb);
	GetCommState(h, &dcb);
	dcb.BaudRate = static_cast<DWORD>(baud);
	dcb.ByteSize = 8; dcb.Parity = NOPARITY; dcb.StopBits = ONESTOPBIT;
	dcb.fDtrControl = DTR_CONTROL_ENABLE;
	SetCommState(h, &dcb);

	COMMTIMEOUTS to{}; to.ReadTotalTimeoutConstant = static_cast<DWORD>(wait_ms);
	to.WriteTotalTimeoutConstant = 50;
	SetCommTimeouts(h, &to);

	// flush
	PurgeComm(h, PURGE_RXCLEAR | PURGE_TXCLEAR);

	DWORD written = 0;
	if (send_data && send_len > 0)
		WriteFile(h, send_data, static_cast<DWORD>(send_len), &written, nullptr);

	DWORD rd = 0;
	ReadFile(h, recv_buf, static_cast<DWORD>(recv_max), &rd, nullptr);
	CloseHandle(h);
	return static_cast<int>(rd);
}

// erkennt welches device an einem port haengt, gibt device-typ zurueck (0-5) oder -1
inline int identify_device(const char* port)
{
	uint8_t buf[64] = {};

	// 1. KMBox B+: status-paket senden (0xAA 0x00 + 7 nullen + checksum=0xAA)
	{
		uint8_t pkt[10] = { 0xAA, 0x00, 0,0,0,0,0,0,0, 0xAA };
		int n = probe_port(port, 115200, pkt, 10, buf, sizeof(buf), 150);
		if (n >= 2 && buf[0] == 0xAA) {
			printf("[AIM] %s: KMBox B+ erkannt\n", port);
			return 0;
		}
	}

	// 2. Makcu (binaer): header 0x5A, status query
	{
		uint8_t pkt[8] = { 0x5A, 0x00, 0,0,0,0,0, 0x5A };
		int n = probe_port(port, 115200, pkt, 8, buf, sizeof(buf), 150);
		if (n >= 2 && buf[0] == 0x5A) {
			printf("[AIM] %s: Makcu erkannt\n", port);
			return 2;
		}
	}

	// 3. Makcu Controller (text): km.move(0,0) senden, pruefen ob port antwortet ohne fehler
	{
		const char* cmd = "km.move(0,0)\r\n";
		int n = probe_port(port, 115200, cmd, (int)strlen(cmd), buf, sizeof(buf), 200);
		// makcu controller antwortet normalerweise nicht auf move, aber akzeptiert es ohne fehler
		// zweiter versuch: km.version() oder aehnlich
		const char* ver = "km.version()\r\n";
		n = probe_port(port, 115200, ver, (int)strlen(ver), buf, sizeof(buf), 200);
		if (n > 0) {
			// irgendeine textantwort = makcu controller oder kmbox net
			buf[n < 63 ? n : 63] = '\0';
			if (strstr((char*)buf, "km") || strstr((char*)buf, "makcu") || strstr((char*)buf, "Makcu") || n >= 2) {
				printf("[AIM] %s: Makcu Controller erkannt (%d bytes: %.32s)\n", port, n, (char*)buf);
				return 5;
			}
		}
	}

	// 4. Arduino: "?\n" senden, arduino antwortet typischerweise mit text
	{
		const char* cmd = "?\n";
		int n = probe_port(port, 9600, cmd, 2, buf, sizeof(buf), 300);
		if (n > 0) {
			printf("[AIM] %s: Arduino erkannt (%d bytes)\n", port, n);
			return 3;
		}
		// nochmal mit 115200
		n = probe_port(port, 115200, cmd, 2, buf, sizeof(buf), 300);
		if (n > 0) {
			printf("[AIM] %s: Arduino erkannt @ 115200 (%d bytes)\n", port, n);
			zx::i_aimdev_baud = 0; // 115200
			return 3;
		}
	}

	return -1;
}

// scannt COM3-COM20, identifiziert das erste erkannte device
inline int auto_detect_device(char* found_port, int port_buf_size)
{
	printf("[AIM] Auto-Detect: scanne COM3-COM20...\n");
	for (int i = 3; i <= 20; ++i) {
		char port[32];
		snprintf(port, sizeof(port), "\\\\.\\COM%d", i);

		// port erreichbar?
		HANDLE h = CreateFileA(port, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
			OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (h == INVALID_HANDLE_VALUE) continue;
		CloseHandle(h);

		printf("[AIM] COM%d gefunden, identifiziere...\n", i);
		int dev = identify_device(port);
		if (dev >= 0) {
			snprintf(found_port, port_buf_size, "COM%d", i);
			return dev;
		}
	}
	printf("[AIM] Kein Device erkannt\n");
	return -1;
}

// --- haupt-interface ---

inline bool connect_device()
{
	// Auto-Detect: i_aimdev == 6
	if (zx::i_aimdev == 6) {
		zx::i_aimdev_state = 1;
		char port[64] = {};
		int dev = auto_detect_device(port, sizeof(port));
		if (dev < 0) {
			printf("[AIM] Auto-Detect: nichts gefunden\n");
			zx::i_aimdev_state = 0;
			return false;
		}
		// gefundenes device uebernehmen
		zx::i_aimdev = dev;
		strncpy(zx::s_aimdev_port, port, sizeof(zx::s_aimdev_port) - 1);
		printf("[AIM] Auto-Detect: Device %d auf %s\n", dev, port);
		// fall through zum normalen connect
	}

	if (zx::i_aimdev == 4) { // keins
		zx::i_aimdev_state = 0;
		return false;
	}
	// Makcu Controller: eigene connect-logik
	if (zx::i_aimdev == 5) {
		zx::i_aimdev_state = 1;
		if (makcu::connect(zx::s_aimdev_port[0] ? zx::s_aimdev_port : nullptr)) {
			zx::i_aimdev_state = 2;
			return true;
		}
		printf("[AIM] Makcu Controller: %s\n", makcu::g_error);
		zx::i_aimdev_state = 0;
		return false;
	}
	zx::i_aimdev_state = 1;
	const int baud = baud_from_index(zx::i_aimdev_baud);
	if (!g_serial.open(zx::s_aimdev_port, baud)) {
		zx::i_aimdev_state = 0;
		return false;
	}
	zx::i_aimdev_state = 2;
	return true;
}

inline void disconnect_device()
{
	if (zx::i_aimdev == 5) makcu::disconnect();
	else g_serial.close();
	zx::i_aimdev_state = 0;
}

// sende mausbewegung ueber das aktive device
inline bool send_move(float dx, float dy)
{
	if (dx == 0.0f && dy == 0.0f) return true;

	if (zx::i_aimdev == 5) {
		if (!makcu::g_connected) return false;
		return send_makcu_controller(dx, dy);
	}

	if (!g_serial.is_connected()) return false;

	switch (zx::i_aimdev) {
		case 0: return send_kmbox_bplus(dx, dy);
		case 1: return send_kmbox_net(dx, dy);
		case 2: return send_makcu(dx, dy);
		case 3: return send_arduino(dx, dy);
		default: return false;
	}
}

} // namespace aim
