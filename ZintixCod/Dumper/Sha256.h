#pragma once
// SelfDump.cpp braucht genau eine Funktion von aussen: OffsetProfile::Sha256Hex.
// Im Vyper-Baum liegt sie in Profile.cpp, die aber die ganze Offset-Welt
// nachzieht (global.h, ProfileFields.h). Deshalb hier eigenstaendig, auf
// bcrypt - keine Fremdbibliothek.
//
// Hast du schon eine SHA-256-Funktion, nimm deine: ersetze einfach den
// Rumpf unten. Erwartet wird Kleinschreibung in Hex, 64 Zeichen.
#include <windows.h>
#include <bcrypt.h>
#include <string>

#pragma comment(lib, "bcrypt.lib")

namespace OffsetProfile {

inline std::string Sha256Hex(const std::string& data) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) {
        return std::string();
    }
    std::string out;
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) == 0) {
        unsigned char digest[32] = {};
        const bool ok =
            BCryptHashData(hash, reinterpret_cast<PUCHAR>(const_cast<char*>(data.data())),
                           static_cast<ULONG>(data.size()), 0) == 0
            && BCryptFinishHash(hash, digest, sizeof(digest), 0) == 0;
        if (ok) {
            static const char* kHex = "0123456789abcdef";
            for (unsigned char c : digest) {
                out += kHex[c >> 4];
                out += kHex[c & 0x0F];
            }
        }
        BCryptDestroyHash(hash);
    }
    BCryptCloseAlgorithmProvider(alg, 0);
    return out;
}

} // namespace OffsetProfile
