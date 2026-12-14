// Aim-Device: Serial-Kommunikation fuer KMBox, Makcu, Arduino, Makcu Controller.
// Sendet Mausbewegungen ueber COM-Port oder Netzwerk.
// Jedes Device hat sein eigenes Protokoll.
#pragma once
#include <Windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
// MakcuSimple.h wird aus Main.cpp included (Input/MakcuSimple.h)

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
		// COM10+ braucht \\.\-Prefix, COM1-9 funktioniert auch damit
		char full[32] = {};
		if (strncmp(port, "\\\\.\\", 4) != 0)
			snprintf(full, sizeof(full), "\\\\.\\%s", port);
		else
			strncpy(full, port, sizeof(full) - 1);
		handle_ = CreateFileA(full, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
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

// --- auto-detect (SetupAPI, aus ROB-RUN) ---

#include <setupapi.h>
#include <devguid.h>
#pragma comment(lib, "setupapi.lib")

struct PortInfo { char port[16]; char name[256]; };

inline int enum_ports(PortInfo* out, int max_ports)
{
	int count = 0;
	HDEVINFO devices = SetupDiGetClassDevsA(&GUID_DEVCLASS_PORTS, nullptr, nullptr, DIGCF_PRESENT);
	if (devices == INVALID_HANDLE_VALUE) return 0;
	SP_DEVINFO_DATA device{}; device.cbSize = sizeof(device);
	for (DWORD i = 0; SetupDiEnumDeviceInfo(devices, i, &device) && count < max_ports; ++i) {
		char friendly[256] = {}, port[64] = {};
		DWORD size = sizeof(port), type = 0;
		SetupDiGetDeviceRegistryPropertyA(devices, &device, SPDRP_FRIENDLYNAME, nullptr,
			(PBYTE)friendly, sizeof(friendly) - 1, nullptr);
		HKEY key = SetupDiOpenDevRegKey(devices, &device, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ);
		if (key == INVALID_HANDLE_VALUE) continue;
		auto code = RegQueryValueExA(key, "PortName", nullptr, &type, (LPBYTE)port, &size);
		RegCloseKey(key);
		if (code != ERROR_SUCCESS || type != REG_SZ || strncmp(port, "COM", 3) != 0) continue;
		strncpy(out[count].port, port, 15); out[count].port[15] = '\0';
		strncpy(out[count].name, friendly, 255); out[count].name[255] = '\0';
		count++;
	}
	SetupDiDestroyDeviceInfoList(devices);
	return count;
}

inline bool probe_km_version(const char* full_port, int baud)
{
	HANDLE h = CreateFileA(full_port, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
		OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (h == INVALID_HANDLE_VALUE) return false;
	DCB dcb{}; dcb.DCBlength = sizeof(dcb);
	GetCommState(h, &dcb);
	dcb.BaudRate = static_cast<DWORD>(baud);
	dcb.ByteSize = 8; dcb.Parity = NOPARITY; dcb.StopBits = ONESTOPBIT;
	dcb.fDtrControl = DTR_CONTROL_ENABLE;
	SetCommState(h, &dcb);
	COMMTIMEOUTS to{}; to.ReadTotalTimeoutConstant = 300; to.WriteTotalTimeoutConstant = 100;
	SetCommTimeouts(h, &to);
	PurgeComm(h, PURGE_RXCLEAR | PURGE_TXCLEAR);
	const char* cmd = "km.version()\r\n";
	DWORD written = 0;
	WriteFile(h, cmd, (DWORD)strlen(cmd), &written, nullptr);
	char buf[128] = {}; DWORD rd = 0;
	ReadFile(h, buf, sizeof(buf) - 1, &rd, nullptr);
	CloseHandle(h);
	return rd > 0;
}

inline int auto_detect_device(char* found_port, int port_buf_size)
{
	PortInfo ports[32];
	int n = enum_ports(ports, 32);
	printf("[AIM] Auto-Detect: %d COM-Port(s) gefunden\n", n);
	for (int i = 0; i < n; ++i)
		printf("[AIM]   %s: %s\n", ports[i].port, ports[i].name);

	for (int i = 0; i < n; ++i) {
		char upper[256] = {};
		for (int j = 0; j < 255 && ports[i].name[j]; ++j)
			upper[j] = (char)toupper((unsigned char)ports[i].name[j]);
		char full[32]; snprintf(full, sizeof(full), "\\\\.\\%s", ports[i].port);

		if (strstr(upper, "CH343") || strstr(upper, "CP210")) {
			if (probe_km_version(full, 115200) || probe_km_version(full, 4000000)) {
				printf("[AIM] %s: Makcu Controller (%s)\n", ports[i].port, ports[i].name);
				strncpy(found_port, ports[i].port, port_buf_size - 1);
				return 5;
			}
			printf("[AIM] %s: Makcu binaer (%s)\n", ports[i].port, ports[i].name);
			strncpy(found_port, ports[i].port, port_buf_size - 1);
			return 2;
		}
		if (strstr(upper, "CH340")) {
			printf("[AIM] %s: KMBox (%s)\n", ports[i].port, ports[i].name);
			strncpy(found_port, ports[i].port, port_buf_size - 1);
			return 0;
		}
		if (strstr(upper, "ARDUINO") || strstr(upper, "MEGA") || strstr(upper, "UNO")) {
			printf("[AIM] %s: Arduino (%s)\n", ports[i].port, ports[i].name);
			strncpy(found_port, ports[i].port, port_buf_size - 1);
			return 3;
		}
	}
	// fallback: alle USB-serial proben
	for (int i = 0; i < n; ++i) {
		char full[32]; snprintf(full, sizeof(full), "\\\\.\\%s", ports[i].port);
		if (probe_km_version(full, 115200) || probe_km_version(full, 4000000)) {
			printf("[AIM] %s: Device per Probe (%s)\n", ports[i].port, ports[i].name);
			strncpy(found_port, ports[i].port, port_buf_size - 1);
			return 5;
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
