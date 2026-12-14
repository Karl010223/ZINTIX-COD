#pragma once
// ── Selbstabzug (Stufe 2, 13.10.2026) ───────────────────────────────────────
// Nach einem Spiel-Update kennt niemand den neuen Build. Die erste Kunden-EXE,
// die ihn sieht, liest das Spielmodul ueber die DMA-Karte selbst aus und
// schickt es (komprimiert) an den Server - der Build-PC erzeugt daraus das
// Profil. Der User muss dafuer kein Spiel mehr offen haben.
//
// Was hier liegt, ist die reine Mechanik: Abbild lesen, leere Seiten
// nachlesen, Sektionen auf raw == RVA umschreiben (so erwartet es die
// Dumper-Kette, vgl. DMAInterface::DumpGameModule), blockweise komprimieren
// (Windows Compression API, XPRESS_HUFF, keine Fremdbibliothek) und in einen
// Container schreiben. Wann das laeuft und wohin es geht, entscheidet
// ProfileService; den Upload macht ProfileClient.
//
// Container "VYDUMP01" (little endian):
//   char magic[8] = "VYDUMP01"
//   u32  algorithm   (4 = COMPRESS_ALGORITHM_XPRESS_HUFF)
//   u32  blockSize   (Rohbytes je Block, letzter Block kuerzer)
//   u64  rawSize
//   u64  blockCount
//   je Block: u32 rawLen, u32 compLen, u8 data[compLen]
// Decoder auf dem Build-PC: tools\vydump.py (ctypes auf Cabinet.dll).
//
// Die Lesefunktion ist injizierbar, damit der Pruefstand ohne DMA laeuft.
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>

namespace SelfDump {

using ReadFn = std::function<bool(uint64_t address, void* buffer, size_t size)>;
using LogFn = std::function<void(const std::string& line)>;

struct Options {
    uint32_t passes = 3;            // Nachlese-Durchgaenge fuer leere Seiten
    uint32_t passDelayMs = 4000;    // Pause zwischen den Durchgaengen
    uint32_t chunkBytes = 4u << 20; // Lesegroesse je DMA-Aufruf
    uint32_t blockBytes = 32u << 20;// Rohbytes je Kompressionsblock
    uint64_t maxImageBytes = 1ull << 30;
};

struct Result {
    bool ok = false;
    std::string error;
    std::string file;               // Container-Datei
    uint64_t rawSize = 0;           // SizeOfImage
    uint64_t compressedSize = 0;    // Dateigroesse des Containers
    std::string sha256;             // ueber die Container-Datei
    uint32_t peStamp = 0;
    uint32_t totalPages = 0;
    uint32_t zeroPagesFirstPass = 0;
    uint32_t zeroPagesFinal = 0;
    double seconds = 0.0;
};

// Liest das Abbild an `base`, prueft den PE-Stempel gegen `expectedStamp`
// (0 = nicht pruefen), schreibt den Container nach `outFile`.
// `cancel` darf nullptr sein. Blockiert; auf einem eigenen Thread aufrufen.
Result CreateDump(uint64_t base, uint32_t expectedStamp, const std::string& outFile,
                  const ReadFn& read, const Options& opt, std::atomic<bool>* cancel,
                  const LogFn& log);

// Teilschritte, einzeln pruefbar.
// Sektions-Header auf raw == RVA umschreiben (wie DumpGameModule). false, wenn
// das Abbild kein PE32+ ist.
bool RewriteSectionsRawEqualsRva(uint8_t* image, size_t size, std::string& err);
// Blockweise komprimieren und Container schreiben.
bool WriteContainer(const uint8_t* data, size_t size, uint32_t blockBytes,
                    const std::string& outFile, uint64_t& compressedSize, std::string& err);
// Anzahl komplett leerer 4-KiB-Seiten.
uint32_t CountZeroPages(const uint8_t* data, size_t size);

} // namespace SelfDump
