#include "SelfDump.h"
#include "Sha256.h"            // OffsetProfile::Sha256Hex

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <compressapi.h>
#pragma comment(lib, "Cabinet.lib")

#include <chrono>
#include <cstring>
#include <fstream>
#include <memory>
#include <thread>
#include <vector>

namespace SelfDump {

namespace {

constexpr size_t kPage = 4096;
constexpr uint32_t kAlgorithm = COMPRESS_ALGORITHM_XPRESS_HUFF;
constexpr char kMagic[8] = { 'V', 'Y', 'D', 'U', 'M', 'P', '0', '1' };

bool PageIsZero(const uint8_t* p, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (p[i]) {
            return false;
        }
    }
    return true;
}

void Log(const LogFn& log, const std::string& s) {
    if (log) {
        log(s);
    }
}

bool Cancelled(std::atomic<bool>* cancel) {
    return cancel && cancel->load(std::memory_order_acquire);
}

// Liest [base, base+size) in Stuecken. Rueckgabe: Zahl der Stuecke, die
// die Lesefunktion als unvollstaendig gemeldet hat (nur zur Diagnose).
uint32_t ReadAll(uint64_t base, uint8_t* out, size_t size, size_t chunk, const ReadFn& read,
                 std::atomic<bool>* cancel) {
    uint32_t failed = 0;
    for (size_t off = 0; off < size; off += chunk) {
        if (Cancelled(cancel)) {
            return failed;
        }
        const size_t n = (size - off < chunk) ? (size - off) : chunk;
        if (!read(base + off, out + off, n)) {
            failed++;
        }
    }
    return failed;
}

// Liest nur die noch leeren Seiten erneut. Gibt die Zahl der Seiten zurueck,
// die danach Inhalt haben.
uint32_t RereadZeroPages(uint64_t base, uint8_t* out, size_t size, const ReadFn& read,
                         std::atomic<bool>* cancel) {
    uint32_t filled = 0;
    std::vector<uint8_t> tmp(kPage);
    for (size_t off = 0; off < size; off += kPage) {
        if (Cancelled(cancel)) {
            return filled;
        }
        const size_t n = (size - off < kPage) ? (size - off) : kPage;
        if (!PageIsZero(out + off, n)) {
            continue;
        }
        std::memset(tmp.data(), 0, kPage);
        read(base + off, tmp.data(), n);
        if (!PageIsZero(tmp.data(), n)) {
            std::memcpy(out + off, tmp.data(), n);
            filled++;
        }
    }
    return filled;
}

struct FileCloser {
    HANDLE h = INVALID_HANDLE_VALUE;
    ~FileCloser() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
};

bool WriteAll(HANDLE h, const void* data, size_t size) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    while (size) {
        const DWORD n = size > (1u << 30) ? (1u << 30) : static_cast<DWORD>(size);
        DWORD written = 0;
        if (!WriteFile(h, p, n, &written, nullptr) || written == 0) {
            return false;
        }
        p += written;
        size -= written;
    }
    return true;
}

bool FileSha256(const std::string& path, std::string& sha, uint64_t& size) {
    std::ifstream f(path, std::ios::binary);
    if (!f.is_open()) {
        return false;
    }
    // Die Datei ist einige hundert MB; einmal einlesen ist fuer den
    // einmaligen Abzug vertretbar (Sha256Hex arbeitet auf einem Puffer).
    std::string all((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    size = all.size();
    sha = OffsetProfile::Sha256Hex(all);
    return !sha.empty();
}

} // namespace

uint32_t CountZeroPages(const uint8_t* data, size_t size) {
    uint32_t zero = 0;
    for (size_t off = 0; off < size; off += kPage) {
        const size_t n = (size - off < kPage) ? (size - off) : kPage;
        if (PageIsZero(data + off, n)) {
            zero++;
        }
    }
    return zero;
}

bool RewriteSectionsRawEqualsRva(uint8_t* image, size_t size, std::string& err) {
    if (size < sizeof(IMAGE_DOS_HEADER)) {
        err = "Abbild zu klein";
        return false;
    }
    const IMAGE_DOS_HEADER* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0
        || static_cast<size_t>(dos->e_lfanew) + sizeof(IMAGE_NT_HEADERS64) > size) {
        err = "kein PE (MZ/e_lfanew)";
        return false;
    }
    IMAGE_NT_HEADERS64* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        err = "kein PE32+";
        return false;
    }
    IMAGE_SECTION_HEADER* sec = reinterpret_cast<IMAGE_SECTION_HEADER*>(
        image + dos->e_lfanew + FIELD_OFFSET(IMAGE_NT_HEADERS64, OptionalHeader)
        + nt->FileHeader.SizeOfOptionalHeader);
    const size_t secEnd = reinterpret_cast<uint8_t*>(sec + nt->FileHeader.NumberOfSections) - image;
    if (secEnd > size) {
        err = "Sektionstabelle ausserhalb des Abbilds";
        return false;
    }
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++) {
        sec->PointerToRawData = sec->VirtualAddress;
        sec->SizeOfRawData = sec->Misc.VirtualSize;
    }
    // Debug-Verzeichnis wie DumpGameModule, aber nur wenn es im Abbild liegt.
    const IMAGE_DATA_DIRECTORY& dd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
    if (dd.VirtualAddress && dd.VirtualAddress + sizeof(IMAGE_DEBUG_DIRECTORY) <= size) {
        IMAGE_DEBUG_DIRECTORY* dbg = reinterpret_cast<IMAGE_DEBUG_DIRECTORY*>(image + dd.VirtualAddress);
        dbg->PointerToRawData = dbg->AddressOfRawData;
    }
    return true;
}

bool WriteContainer(const uint8_t* data, size_t size, uint32_t blockBytes,
                    const std::string& outFile, uint64_t& compressedSize, std::string& err) {
    compressedSize = 0;
    if (!blockBytes) {
        err = "blockBytes = 0";
        return false;
    }
    COMPRESSOR_HANDLE comp = nullptr;
    if (!CreateCompressor(kAlgorithm, nullptr, &comp)) {
        err = "CreateCompressor " + std::to_string(GetLastError());
        return false;
    }
    struct CompCloser { COMPRESSOR_HANDLE h; ~CompCloser() { if (h) CloseCompressor(h); } } cc { comp };

    FileCloser f;
    f.h = CreateFileA(outFile.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f.h == INVALID_HANDLE_VALUE) {
        err = "Datei nicht anlegbar: " + outFile;
        return false;
    }

    const uint64_t blockCount = size ? (size + blockBytes - 1) / blockBytes : 0;
    uint8_t header[8 + 4 + 4 + 8 + 8];
    std::memcpy(header, kMagic, 8);
    std::memcpy(header + 8, &kAlgorithm, 4);
    std::memcpy(header + 12, &blockBytes, 4);
    const uint64_t rawSize = size;
    std::memcpy(header + 16, &rawSize, 8);
    std::memcpy(header + 24, &blockCount, 8);
    if (!WriteAll(f.h, header, sizeof(header))) {
        err = "Schreibfehler (Kopf)";
        return false;
    }
    compressedSize = sizeof(header);

    std::vector<uint8_t> out;
    for (uint64_t b = 0; b < blockCount; b++) {
        const size_t off = static_cast<size_t>(b * blockBytes);
        const size_t rawLen = (size - off < blockBytes) ? (size - off) : blockBytes;
        // Platz: bei unkomprimierbaren Daten kann die Ausgabe etwas groesser
        // sein als die Eingabe.
        out.resize(rawLen + rawLen / 4 + 65536);
        SIZE_T compLen = 0;
        if (!Compress(comp, const_cast<uint8_t*>(data + off), rawLen, out.data(), out.size(), &compLen)) {
            err = "Compress " + std::to_string(GetLastError());
            return false;
        }
        const uint32_t rl = static_cast<uint32_t>(rawLen);
        const uint32_t cl = static_cast<uint32_t>(compLen);
        if (!WriteAll(f.h, &rl, 4) || !WriteAll(f.h, &cl, 4) || !WriteAll(f.h, out.data(), compLen)) {
            err = "Schreibfehler (Block)";
            return false;
        }
        compressedSize += 8 + compLen;
    }
    return true;
}

Result CreateDump(uint64_t base, uint32_t expectedStamp, const std::string& outFile,
                  const ReadFn& read, const Options& opt, std::atomic<bool>* cancel,
                  const LogFn& log) {
    Result r;
    const auto t0 = std::chrono::steady_clock::now();

    // Kopf lesen: Stempel und Groesse.
    IMAGE_DOS_HEADER dos {};
    if (!read(base, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE
        || dos.e_lfanew <= 0 || dos.e_lfanew > 0x1000) {
        r.error = "DOS-Kopf nicht lesbar";
        return r;
    }
    IMAGE_NT_HEADERS64 nt {};
    if (!read(base + dos.e_lfanew, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE
        || nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        r.error = "NT-Kopf nicht lesbar";
        return r;
    }
    r.peStamp = nt.FileHeader.TimeDateStamp;
    if (expectedStamp && r.peStamp != expectedStamp) {
        r.error = "PE-Stempel passt nicht (Spiel neu gestartet?)";
        return r;
    }
    const uint64_t sizeOfImage = nt.OptionalHeader.SizeOfImage;
    if (sizeOfImage < 0x10000 || sizeOfImage > opt.maxImageBytes) {
        r.error = "SizeOfImage unplausibel";
        return r;
    }
    r.rawSize = sizeOfImage;
    r.totalPages = static_cast<uint32_t>((sizeOfImage + kPage - 1) / kPage);
    Log(log, "SelfDump: image " + std::to_string(sizeOfImage / 1048576) + " MB, "
             + std::to_string(r.totalPages) + " pages");

    std::unique_ptr<uint8_t[]> image;
    try {
        image.reset(new uint8_t[static_cast<size_t>(sizeOfImage)]);
    } catch (...) {
        r.error = "kein Speicher fuer das Abbild";
        return r;
    }
    std::memset(image.get(), 0, static_cast<size_t>(sizeOfImage));

    const uint32_t failedChunks = ReadAll(base, image.get(), static_cast<size_t>(sizeOfImage),
                                          opt.chunkBytes, read, cancel);
    if (Cancelled(cancel)) {
        r.error = "abgebrochen";
        return r;
    }
    r.zeroPagesFirstPass = CountZeroPages(image.get(), static_cast<size_t>(sizeOfImage));
    Log(log, "SelfDump: pass 1 done, " + std::to_string(r.zeroPagesFirstPass) + " empty pages, "
             + std::to_string(failedChunks) + " partial chunks");

    uint32_t zero = r.zeroPagesFirstPass;
    for (uint32_t pass = 2; pass <= opt.passes && zero > 0; pass++) {
        for (uint32_t waited = 0; waited < opt.passDelayMs && !Cancelled(cancel); waited += 100) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        if (Cancelled(cancel)) {
            r.error = "abgebrochen";
            return r;
        }
        // Der Stempel muss noch derselbe sein - sonst wurde das Spiel
        // neu gestartet und die Basis gehoert zu einem anderen Prozess.
        IMAGE_NT_HEADERS64 nt2 {};
        if (!read(base + dos.e_lfanew, &nt2, sizeof(nt2)) || nt2.FileHeader.TimeDateStamp != r.peStamp) {
            r.error = "Spielprozess hat sich waehrend des Abzugs geaendert";
            return r;
        }
        const uint32_t filled = RereadZeroPages(base, image.get(), static_cast<size_t>(sizeOfImage), read, cancel);
        zero -= filled;
        Log(log, "SelfDump: pass " + std::to_string(pass) + " filled " + std::to_string(filled)
                 + " pages, " + std::to_string(zero) + " still empty");
    }
    r.zeroPagesFinal = zero;

    std::string err;
    if (!RewriteSectionsRawEqualsRva(image.get(), static_cast<size_t>(sizeOfImage), err)) {
        r.error = "Sektionen: " + err;
        return r;
    }
    if (!WriteContainer(image.get(), static_cast<size_t>(sizeOfImage), opt.blockBytes, outFile,
                        r.compressedSize, err)) {
        r.error = "Container: " + err;
        DeleteFileA(outFile.c_str());
        return r;
    }
    image.reset();

    uint64_t fileSize = 0;
    if (!FileSha256(outFile, r.sha256, fileSize) || fileSize != r.compressedSize) {
        r.error = "Container nicht pruefbar";
        return r;
    }
    r.file = outFile;
    r.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    r.ok = true;
    Log(log, "SelfDump: container " + std::to_string(r.compressedSize / 1048576) + " MB, sha "
             + r.sha256.substr(0, 16) + "..., " + std::to_string(static_cast<int>(r.seconds)) + " s");
    return r;
}

} // namespace SelfDump
