#include "wrsr/zip_reader.hpp"
#include "wrsr/string_util.hpp"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace wrsr::zip {

namespace {

[[nodiscard]] uint16_t readU16(const uint8_t* p) noexcept
{
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

[[nodiscard]] uint32_t readU32(const uint8_t* p) noexcept
{
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

struct ZipEntryMeta {
    std::string name;
    uint16_t    method{0};
    uint32_t    compSize{0};
    uint32_t    uncompSize{0};
    uint32_t    localHeaderOffset{0};
};

bool readRange(HANDLE hFile, uint64_t offset, void* dst, size_t len) noexcept
{
    LARGE_INTEGER li{};
    li.QuadPart = static_cast<LONGLONG>(offset);
    if (!SetFilePointerEx(hFile, li, nullptr, FILE_BEGIN)) return false;

    auto*  out       = static_cast<uint8_t*>(dst);
    size_t totalRead = 0;
    while (totalRead < len) {
        const DWORD chunk = static_cast<DWORD>((std::min)(len - totalRead, size_t{64 * 1024 * 1024}));
        DWORD       got   = 0;
        if (!ReadFile(hFile, out + totalRead, chunk, &got, nullptr) || got == 0) {
            return false;
        }
        totalRead += got;
    }
    return true;
}

// Reads ONLY the EOCD tail (<= 65557 bytes) and Central Directory from `hFile`.
bool readCentralDirectoryStreaming(HANDLE                     hFile,
                                   uint64_t                   fileSize,
                                   std::vector<ZipEntryMeta>& outEntries)
{
    if (fileSize < 22) return false;

    const size_t tailSize = static_cast<size_t>((std::min)(fileSize, uint64_t{65557}));
    const uint64_t tailOff = fileSize - tailSize;
    std::vector<uint8_t> tail(tailSize);
    if (!readRange(hFile, tailOff, tail.data(), tailSize)) return false;

    size_t eocdInTail = SIZE_MAX;
    for (size_t i = tailSize - 22;; --i) {
        if (tail[i] == 0x50 && tail[i + 1] == 0x4B && tail[i + 2] == 0x05 && tail[i + 3] == 0x06) {
            const uint16_t commentLen = readU16(tail.data() + i + 20);
            if (i + 22 + commentLen == tailSize) {
                eocdInTail = i;
                break;
            }
        }
        if (i == 0) break;
    }
    if (eocdInTail == SIZE_MAX) return false;

    const uint16_t totalEntries = readU16(tail.data() + eocdInTail + 10);
    const uint32_t cdSize       = readU32(tail.data() + eocdInTail + 12);
    const uint32_t cdOffset     = readU32(tail.data() + eocdInTail + 16);
    const uint64_t eocdAbs      = tailOff + eocdInTail;
    if (static_cast<uint64_t>(cdOffset) + cdSize > eocdAbs || cdSize > 64u * 1024u * 1024u) {
        return false;
    }

    std::vector<uint8_t> cd(cdSize);
    if (!readRange(hFile, cdOffset, cd.data(), cdSize)) return false;

    outEntries.reserve(totalEntries);
    size_t pos = 0;
    while (pos + 46 <= cdSize) {
        if (readU32(cd.data() + pos) != 0x02014B50u) break;

        const uint16_t method   = readU16(cd.data() + pos + 10);
        const uint32_t compSize = readU32(cd.data() + pos + 20);
        const uint32_t uncompSz = readU32(cd.data() + pos + 24);
        const uint16_t nameLen  = readU16(cd.data() + pos + 28);
        const uint16_t extraLen = readU16(cd.data() + pos + 30);
        const uint16_t commLen  = readU16(cd.data() + pos + 32);
        const uint32_t localOff = readU32(cd.data() + pos + 42);

        if (pos + 46 + nameLen + extraLen + commLen > cdSize) break;

        ZipEntryMeta meta;
        meta.name.assign(reinterpret_cast<const char*>(cd.data() + pos + 46), nameLen);
        meta.method            = method;
        meta.compSize          = compSize;
        meta.uncompSize        = uncompSz;
        meta.localHeaderOffset = localOff;
        outEntries.push_back(std::move(meta));

        pos += 46 + nameLen + extraLen + commLen;
    }
    return !outEntries.empty();
}

bool isMusicEntry(const std::string& rawName, std::wstring& outRelWide)
{
    if (rawName.empty() || rawName.back() == '/' || rawName.back() == '\\') return false;

    std::string norm = rawName;
    for (char& c : norm) {
        if (c == '\\') c = '/';
    }
    const std::string lower = wrsr::toLowerAscii(norm);

    if (lower.find("uninstall") != std::string::npos ||
        lower.find("backup") != std::string::npos) {
        return false;
    }

    const bool isXwma = (lower.size() >= 5 && lower.compare(lower.size() - 5, 5, ".xwma") == 0);
    const bool isMp3  = (lower.size() >= 4 && lower.compare(lower.size() - 4, 4, ".mp3") == 0);
    const bool isOgg  = (lower.size() >= 4 && lower.compare(lower.size() - 4, 4, ".ogg") == 0);
    const bool isWav  = (lower.size() >= 4 && lower.compare(lower.size() - 4, 4, ".wav") == 0);
    if (!isXwma && !isMp3 && !isOgg && !isWav) return false;

    // .wav files in building/vehicle mods are SFX unless inside a music/ folder
    if (isWav && lower.find("/music/") == std::string::npos && lower.rfind("music/", 0) != 0) {
        return false;
    }

    // Sanitize relative path (strip leading slashes and ..)
    std::string clean;
    for (size_t i = 0; i < norm.size(); ++i) {
        if (i + 1 < norm.size() && norm[i] == '.' && norm[i + 1] == '.') continue;
        clean.push_back(norm[i] == '/' ? '\\' : norm[i]);
    }
    while (!clean.empty() && clean.front() == '\\') clean.erase(clean.begin());
    if (clean.empty()) return false;

    outRelWide = wrsr::utf8ToWide(clean);
    return !outRelWide.empty();
}

struct BitReader {
    const uint8_t* data;
    size_t         size;
    size_t         bytePos{0};
    uint32_t       bitBuf{0};
    int            bitCount{0};

    bool ensure(int n) noexcept
    {
        while (bitCount < n) {
            if (bytePos >= size) return false;
            bitBuf |= static_cast<uint32_t>(data[bytePos++]) << bitCount;
            bitCount += 8;
        }
        return true;
    }

    bool readBits(int n, uint32_t& out) noexcept
    {
        if (n == 0) {
            out = 0;
            return true;
        }
        if (!ensure(n)) return false;
        out = bitBuf & ((1u << n) - 1u);
        bitBuf >>= n;
        bitCount -= n;
        return true;
    }

    void alignToByte() noexcept
    {
        const int discard = bitCount & 7;
        bitBuf >>= discard;
        bitCount -= discard;
    }
};

struct HuffTable {
    static constexpr int kMaxBits = 15;
    std::array<uint16_t, kMaxBits + 1> counts{};
    std::vector<uint16_t>              symbols;

    bool build(const uint8_t* lengths, size_t numSyms)
    {
        counts.fill(0);
        for (size_t i = 0; i < numSyms; ++i) {
            if (lengths[i] > kMaxBits) return false;
            ++counts[lengths[i]];
        }
        if (counts[0] == numSyms) {
            symbols.clear();
            return true;
        }
        std::array<uint16_t, kMaxBits + 1> offsets{};
        uint16_t                           total = 0;
        for (int b = 1; b <= kMaxBits; ++b) {
            offsets[b] = total;
            total      = static_cast<uint16_t>(total + counts[b]);
        }
        symbols.resize(total);
        for (size_t i = 0; i < numSyms; ++i) {
            if (lengths[i] != 0) {
                symbols[offsets[lengths[i]]++] = static_cast<uint16_t>(i);
            }
        }
        return true;
    }

    bool decode(BitReader& br, uint16_t& outSym) const noexcept
    {
        int      code  = 0;
        int      first = 0;
        int      index = 0;
        uint32_t bit   = 0;
        for (int len = 1; len <= kMaxBits; ++len) {
            if (!br.readBits(1, bit)) return false;
            code |= static_cast<int>(bit);
            const int count = counts[len];
            if (code - count < first) {
                outSym = symbols[static_cast<size_t>(index + (code - first))];
                return true;
            }
            index += count;
            first += count;
            first <<= 1;
            code <<= 1;
        }
        return false;
    }
};

bool inflateDeflate(const uint8_t* src, size_t srcLen, size_t expectedOutLen, std::vector<uint8_t>& out)
{
    static constexpr uint16_t kLenBase[29] = {
        3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
    };
    static constexpr uint8_t kLenExtra[29] = {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
        3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
    };
    static constexpr uint16_t kDistBase[30] = {
        1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
        257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
    };
    static constexpr uint8_t kDistExtra[30] = {
        0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
        7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
    };
    static constexpr uint8_t kCodeOrder[19] = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
    };

    out.clear();
    out.reserve(expectedOutLen);
    BitReader br{src, srcLen};

    uint32_t bfinal = 0;
    do {
        uint32_t btype = 0;
        if (!br.readBits(1, bfinal) || !br.readBits(2, btype)) return false;

        if (btype == 0) {
            br.alignToByte();
            if (br.bytePos + 4 > br.size) return false;
            const uint16_t len  = readU16(br.data + br.bytePos);
            const uint16_t nlen = readU16(br.data + br.bytePos + 2);
            br.bytePos += 4;
            if (static_cast<uint16_t>(len ^ 0xFFFFu) != nlen || br.bytePos + len > br.size) return false;
            out.insert(out.end(), br.data + br.bytePos, br.data + br.bytePos + len);
            br.bytePos += len;
        } else if (btype == 1 || btype == 2) {
            HuffTable litTable;
            HuffTable distTable;
            if (btype == 1) {
                std::array<uint8_t, 288> litLens{};
                for (size_t i = 0; i <= 143; ++i) litLens[i] = 8;
                for (size_t i = 144; i <= 255; ++i) litLens[i] = 9;
                for (size_t i = 256; i <= 279; ++i) litLens[i] = 7;
                for (size_t i = 280; i <= 287; ++i) litLens[i] = 8;
                std::array<uint8_t, 32> distLens{};
                distLens.fill(5);
                if (!litTable.build(litLens.data(), 288) || !distTable.build(distLens.data(), 32)) return false;
            } else {
                uint32_t hlit = 0, hdist = 0, hclen = 0;
                if (!br.readBits(5, hlit) || !br.readBits(5, hdist) || !br.readBits(4, hclen)) return false;
                const size_t numLit  = hlit + 257;
                const size_t numDist = hdist + 1;
                const size_t numCode = hclen + 4;
                if (numLit > 286 || numDist > 30) return false;

                std::array<uint8_t, 19> codeLens{};
                for (size_t i = 0; i < numCode; ++i) {
                    uint32_t v = 0;
                    if (!br.readBits(3, v)) return false;
                    codeLens[kCodeOrder[i]] = static_cast<uint8_t>(v);
                }
                HuffTable codeTable;
                if (!codeTable.build(codeLens.data(), 19)) return false;

                std::vector<uint8_t> allLens(numLit + numDist, 0);
                size_t idx = 0;
                while (idx < allLens.size()) {
                    uint16_t sym = 0;
                    if (!codeTable.decode(br, sym)) return false;
                    if (sym < 16) {
                        allLens[idx++] = static_cast<uint8_t>(sym);
                    } else {
                        uint32_t rep = 0;
                        uint8_t  val = 0;
                        if (sym == 16) {
                            if (idx == 0 || !br.readBits(2, rep)) return false;
                            rep += 3;
                            val = allLens[idx - 1];
                        } else if (sym == 17) {
                            if (!br.readBits(3, rep)) return false;
                            rep += 3;
                        } else {
                            if (!br.readBits(7, rep)) return false;
                            rep += 11;
                        }
                        if (idx + rep > allLens.size()) return false;
                        for (uint32_t r = 0; r < rep; ++r) allLens[idx++] = val;
                    }
                }
                if (!litTable.build(allLens.data(), numLit) ||
                    !distTable.build(allLens.data() + numLit, numDist)) return false;
            }

            for (;;) {
                uint16_t sym = 0;
                if (!litTable.decode(br, sym)) return false;
                if (sym < 256) {
                    out.push_back(static_cast<uint8_t>(sym));
                } else if (sym == 256) {
                    break;
                } else {
                    const size_t lIdx = sym - 257;
                    if (lIdx >= 29) return false;
                    uint32_t extra = 0;
                    if (!br.readBits(kLenExtra[lIdx], extra)) return false;
                    const size_t matchLen = kLenBase[lIdx] + extra;

                    uint16_t dSym = 0;
                    if (!distTable.decode(br, dSym) || dSym >= 30) return false;
                    uint32_t dExtra = 0;
                    if (!br.readBits(kDistExtra[dSym], dExtra)) return false;
                    const size_t dist = kDistBase[dSym] + dExtra;
                    if (dist == 0 || dist > out.size()) return false;
                    for (size_t k = 0; k < matchLen; ++k) {
                        out.push_back(out[out.size() - dist]);
                    }
                }
            }
        } else {
            return false;
        }
    } while (!bfinal);

    return true;
}

void ensureDirRecursive(const std::wstring& dir)
{
    if (dir.empty()) return;
    const DWORD attrs = GetFileAttributesW(dir.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) return;
    const size_t slash = dir.find_last_of(L"\\/");
    if (slash != std::wstring::npos) {
        ensureDirRecursive(dir.substr(0, slash));
    }
    CreateDirectoryW(dir.c_str(), nullptr);
}

bool writeWholeFile(const std::wstring& path, const uint8_t* data, size_t len)
{
    const size_t slash = path.find_last_of(L"\\/");
    if (slash != std::wstring::npos) {
        ensureDirRecursive(path.substr(0, slash));
    }
    HANDLE hFile = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return false;

    size_t writtenTotal = 0;
    while (writtenTotal < len) {
        const DWORD chunk = static_cast<DWORD>((std::min)(len - writtenTotal, size_t{64 * 1024 * 1024}));
        DWORD       wrote = 0;
        if (!WriteFile(hFile, data + writtenTotal, chunk, &wrote, nullptr)) {
            CloseHandle(hFile);
            return false;
        }
        writtenTotal += wrote;
    }
    CloseHandle(hFile);
    return true;
}

} // namespace

size_t countMusicEntries(const std::wstring& zipPath)
{
    HANDLE hFile = CreateFileW(zipPath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return 0;

    LARGE_INTEGER fsz{};
    const bool    szOk = GetFileSizeEx(hFile, &fsz) && fsz.QuadPart >= 22;
    std::vector<ZipEntryMeta> entries;
    if (szOk) {
        readCentralDirectoryStreaming(hFile, static_cast<uint64_t>(fsz.QuadPart), entries);
    }
    CloseHandle(hFile);

    size_t count = 0;
    std::wstring dummy;
    for (const auto& e : entries) {
        if (isMusicEntry(e.name, dummy)) ++count;
    }
    return count;
}

bool extractMusicEntries(const std::wstring& zipPath, const std::wstring& cacheDir)
{
    HANDLE hFile = CreateFileW(zipPath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER fsz{};
    FILETIME      ft{};
    if (!GetFileSizeEx(hFile, &fsz) || fsz.QuadPart < 22 || !GetFileTime(hFile, nullptr, nullptr, &ft)) {
        CloseHandle(hFile);
        return false;
    }

    const uint64_t curSize  = static_cast<uint64_t>(fsz.QuadPart);
    const uint64_t curMtime = (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;

    char expectedStamp[64]{};
    std::snprintf(expectedStamp, sizeof(expectedStamp), "%llu:%llu",
                  static_cast<unsigned long long>(curSize),
                  static_cast<unsigned long long>(curMtime));

    const std::wstring stampPath = cacheDir + L"\\.cache_stamp";
    {
        HANDLE hStamp = CreateFileW(stampPath.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                    nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hStamp != INVALID_HANDLE_VALUE) {
            char  buf[64]{};
            DWORD got = 0;
            ReadFile(hStamp, buf, sizeof(buf) - 1, &got, nullptr);
            CloseHandle(hStamp);
            if (std::string_view(buf, got) == expectedStamp) {
                CloseHandle(hFile);
                return true;
            }
        }
    }

    std::vector<ZipEntryMeta> entries;
    if (!readCentralDirectoryStreaming(hFile, curSize, entries)) {
        CloseHandle(hFile);
        return false;
    }

    bool anyExtracted = false;
    std::vector<uint8_t> compBuf;
    std::vector<uint8_t> uncompBuf;

    for (const auto& e : entries) {
        std::wstring relWide;
        if (!isMusicEntry(e.name, relWide)) continue;

        if (static_cast<uint64_t>(e.localHeaderOffset) + 30 > curSize) continue;
        uint8_t lfh[30]{};
        if (!readRange(hFile, e.localHeaderOffset, lfh, 30)) continue;
        if (readU32(lfh) != 0x04034B50u) continue;

        const uint16_t lNameLen  = readU16(lfh + 26);
        const uint16_t lExtraLen = readU16(lfh + 28);
        const uint64_t dataOff   = static_cast<uint64_t>(e.localHeaderOffset) + 30 + lNameLen + lExtraLen;
        if (dataOff + e.compSize > curSize) continue;

        compBuf.resize(e.compSize);
        if (e.compSize > 0 && !readRange(hFile, dataOff, compBuf.data(), e.compSize)) continue;

        const std::wstring destPath = cacheDir + L"\\" + relWide;
        if (e.method == 0) {
            if (writeWholeFile(destPath, compBuf.data(), compBuf.size())) {
                anyExtracted = true;
            }
        } else if (e.method == 8) {
            if (inflateDeflate(compBuf.data(), compBuf.size(), e.uncompSize, uncompBuf) &&
                writeWholeFile(destPath, uncompBuf.data(), uncompBuf.size())) {
                anyExtracted = true;
            }
        }
    }

    CloseHandle(hFile);

    if (anyExtracted) {
        writeWholeFile(stampPath,
                       reinterpret_cast<const uint8_t*>(expectedStamp),
                       std::strlen(expectedStamp));
    }
    return anyExtracted;
}

} // namespace wrsr::zip
