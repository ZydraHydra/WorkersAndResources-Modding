#include "music_scanner.hpp"
#include "audio_decoder.hpp"
#include "config.hpp"

#include "wrsr/string_util.hpp"
#include "wrsr/zip_reader.hpp"

#include <shlobj.h>
#include <windows.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace fs = std::filesystem;

namespace veb_klangwerk {

namespace {

bool isSupportedAudioExt(const fs::path& p, std::string& outExt)
{
    if (!p.has_extension()) return false;
    std::string ext = wrsr::toLowerAscii(wrsr::wideToUtf8(p.extension().wstring()));
    if (ext == ".xwma" || ext == ".wav" || ext == ".mp3" || ext == ".ogg") {
        outExt = std::move(ext);
        return true;
    }
    return false;
}

std::string readWorkshopTitle(const fs::path& itemDir, const std::string& fallbackId)
{
    const fs::path cfgPath = itemDir / L"workshopconfig.ini";
    std::error_code ec;
    if (fs::exists(cfgPath, ec)) {
        std::ifstream in(cfgPath, std::ios::binary);
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const std::string trimmed = wrsr::trimAscii(line);
            if (trimmed.empty()) continue;

            // Support both "$ITEM_NAME \"Title\"" (WRSR workshopconfig.ini) and "key=value"
            std::string key;
            std::string val;
            const size_t eq = trimmed.find('=');
            if (eq != std::string::npos) {
                key = wrsr::toLowerAscii(wrsr::trimAscii(trimmed.substr(0, eq)));
                val = wrsr::trimAscii(trimmed.substr(eq + 1));
            } else {
                const size_t sp = trimmed.find_first_of(" \t");
                if (sp == std::string::npos) continue;
                key = wrsr::toLowerAscii(trimmed.substr(0, sp));
                val = wrsr::trimAscii(trimmed.substr(sp + 1));
            }

            if (key == "$item_name" || key == "$item_title" || key == "$title" || key == "title") {
                if (val.size() >= 2 && val.front() == '"' && val.back() == '"') {
                    val = val.substr(1, val.size() - 2);
                }
                if (!val.empty()) {
                    return val;
                }
            }
        }
    }
    return "Workshop #" + fallbackId;
}

bool containsIgnoreCase(std::string_view haystack, std::string_view needle)
{
    const std::string h = wrsr::toLowerAscii(haystack);
    return h.find(needle) != std::string::npos;
}

// Finds all "music" directories inside a Workshop / WIP mod folder (up to depth 4),
// skipping "uninstall" / "backup" folders used for manual mod uninstallers.
std::vector<fs::path> findWorkshopMusicDirs(const fs::path& itemDir)
{
    std::vector<fs::path> found;
    std::error_code       ec;

    for (fs::recursive_directory_iterator it(itemDir, fs::directory_options::skip_permission_denied, ec), end;
         it != end && !ec;
         it.increment(ec)) {
        if (!it->is_directory(ec)) continue;
        if (it.depth() > 3) {
            it.disable_recursion_pending();
            continue;
        }

        const std::string dirName = wrsr::toLowerAscii(wrsr::wideToUtf8(it->path().filename().wstring()));
        if (containsIgnoreCase(dirName, "uninstall") || containsIgnoreCase(dirName, "backup")) {
            it.disable_recursion_pending();
            continue;
        }

        if (dirName == "music") {
            found.push_back(it->path());
            it.disable_recursion_pending();
        }
    }

    std::sort(found.begin(), found.end());
    return found;
}

std::string deriveSubPackLabel(const fs::path& itemDir, const fs::path& musicDir)
{
    std::error_code ec;
    const fs::path  rel = fs::relative(musicDir, itemDir, ec);
    if (ec || rel.empty()) return {};

    std::vector<std::string> parts;
    for (const auto& p : rel) {
        const std::string s = wrsr::wideToUtf8(p.wstring());
        const std::string l = wrsr::toLowerAscii(s);
        if (l == "music" || l == "media_soviet" || l == ".") continue;
        parts.push_back(s);
    }
    if (parts.empty()) return {};
    return parts.front();
}

std::wstring getZipCacheBaseDir()
{
    wchar_t* localAppData = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &localAppData)) && localAppData) {
        fs::path p = fs::path(localAppData) / L"GRML" / L"cache" / L"veb_klangwerk";
        CoTaskMemFree(localAppData);
        return p.wstring();
    }
    return {};
}

uint64_t computeFileFnv1a64(const fs::path& p)
{
    std::ifstream in(p, std::ios::binary);
    if (!in) return 0;

    uint64_t hash = 14695981039346656037ull;
    std::array<char, 65536> buf{};
    while (in) {
        in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        const std::streamsize n = in.gcount();
        for (std::streamsize i = 0; i < n; ++i) {
            hash ^= static_cast<unsigned char>(buf[static_cast<size_t>(i)]);
            hash *= 1099511628211ull;
        }
    }
    return hash;
}

struct VanillaHashIndex {
    // Map fileSize -> list of vanilla track paths (lazily hashed) + cached hashes
    std::unordered_map<uint64_t, std::vector<fs::path>>    bySize;
    std::unordered_map<uint64_t, std::vector<uint64_t>>    hashedBySize;

    void addVanillaTrack(uint64_t size, const fs::path& p)
    {
        bySize[size].push_back(p);
    }

    bool isVanillaDuplicate(uint64_t size, const fs::path& candidate)
    {
        auto itSize = bySize.find(size);
        if (itSize == bySize.end()) return false;

        auto& hashes = hashedBySize[size];
        if (hashes.empty()) {
            hashes.reserve(itSize->second.size());
            for (const auto& vp : itSize->second) {
                hashes.push_back(computeFileFnv1a64(vp));
            }
        }

        const uint64_t candHash = computeFileFnv1a64(candidate);
        for (uint64_t vh : hashes) {
            if (vh == candHash) return true;
        }
        return false;
    }
};

void readAudioHeaderInfo(const fs::path& p,
                         uint32_t& outDurSec,
                         uint32_t& outSampleRate,
                         uint16_t& outChannels)
{
    outDurSec     = 0;
    outSampleRate = 0;
    outChannels   = 0;

    std::ifstream in(p, std::ios::binary);
    if (!in) return;

    char riff[12]{};
    in.read(riff, 12);
    if (in.gcount() < 12 || std::memcmp(riff, "RIFF", 4) != 0) return;

    uint32_t avgBytesPerSec = 0;
    uint32_t dataSize       = 0;
    uint32_t dpdsLast       = 0;

    for (int iter = 0; iter < 32; ++iter) {
        char chdr[8]{};
        in.read(chdr, 8);
        if (in.gcount() < 8) break;

        uint32_t csz = 0;
        std::memcpy(&csz, chdr + 4, 4);

        if (std::memcmp(chdr, "fmt ", 4) == 0 && csz >= 16) {
            uint8_t fmt[16]{};
            in.read(reinterpret_cast<char*>(fmt), 16);
            if (in.gcount() == 16) {
                std::memcpy(&outChannels, fmt + 2, 2);
                std::memcpy(&outSampleRate, fmt + 4, 4);
                std::memcpy(&avgBytesPerSec, fmt + 8, 4);
            }
            if (csz > 16) in.seekg(static_cast<std::streamoff>(csz - 16), std::ios::cur);
        } else if (std::memcmp(chdr, "dpds", 4) == 0 && csz >= 4) {
            if (csz > 4) in.seekg(static_cast<std::streamoff>(csz - 4), std::ios::cur);
            in.read(reinterpret_cast<char*>(&dpdsLast), 4);
        } else if (std::memcmp(chdr, "data", 4) == 0) {
            dataSize = csz;
            break;
        } else {
            in.seekg(static_cast<std::streamoff>(csz), std::ios::cur);
        }

        if (csz & 1u) in.seekg(1, std::ios::cur);
    }

    if (dpdsLast > 0 && outSampleRate > 0 && outChannels > 0) {
        const uint64_t pcmBytesPerSec = static_cast<uint64_t>(outSampleRate) * outChannels * 2ull;
        if (pcmBytesPerSec > 0) {
            outDurSec = static_cast<uint32_t>(dpdsLast / pcmBytesPerSec);
        }
    } else if (dataSize > 0 && avgBytesPerSec > 0) {
        outDurSec = dataSize / avgBytesPerSec;
    }
}

bool naturalLess(std::string_view a, std::string_view b)
{
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        const unsigned char ca = static_cast<unsigned char>(a[i]);
        const unsigned char cb = static_cast<unsigned char>(b[j]);
        if (std::isdigit(ca) && std::isdigit(cb)) {
            uint64_t na = 0, nb = 0;
            while (i < a.size() && std::isdigit(static_cast<unsigned char>(a[i]))) {
                na = na * 10 + static_cast<uint64_t>(a[i++] - '0');
            }
            while (j < b.size() && std::isdigit(static_cast<unsigned char>(b[j]))) {
                nb = nb * 10 + static_cast<uint64_t>(b[j++] - '0');
            }
            if (na != nb) return na < nb;
        } else {
            const int la = std::tolower(ca);
            const int lb = std::tolower(cb);
            if (la != lb) return la < lb;
            ++i;
            ++j;
        }
    }
    return a.size() < b.size();
}

void scanMusicDirectory(const fs::path& musicDir,
                        const std::string& packId,
                        const std::string& packName,
                        const std::string& sourceType,
                        bool isVanillaPack,
                        VanillaHashIndex* vanillaIndex,
                        bool skipVanillaDupes,
                        ScanResult& out)
{
    std::error_code ec;
    if (!fs::exists(musicDir, ec) || !fs::is_directory(musicDir, ec)) return;

    PackInfo pack;
    pack.id          = packId;
    pack.displayName = packName;
    pack.sourceType  = sourceType;
    pack.rootDir     = musicDir.wstring();

    std::vector<TrackEntry> found;
    for (fs::recursive_directory_iterator it(musicDir, fs::directory_options::skip_permission_denied, ec), end;
         it != end && !ec;
         it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;

        std::string ext;
        if (!isSupportedAudioExt(it->path(), ext)) continue;

        const fs::path rel = fs::relative(it->path(), musicDir, ec);
        if (ec) continue;

        const uint64_t fsize = static_cast<uint64_t>(it->file_size(ec));
        if (isVanillaPack && vanillaIndex) {
            vanillaIndex->addVanillaTrack(fsize, it->path());
        } else if (!isVanillaPack && skipVanillaDupes && vanillaIndex &&
                   vanillaIndex->isVanillaDuplicate(fsize, it->path())) {
            ++out.skippedVanillaDupes;
            continue;
        }

        std::string relUtf8  = wrsr::wideToUtf8(rel.generic_wstring());
        std::string stemUtf8 = wrsr::wideToUtf8(it->path().stem().wstring());

        TrackEntry entry;
        entry.packId     = packId;
        entry.packName   = packName;
        entry.sourceType = sourceType;
        entry.title      = stemUtf8;
        entry.relPath    = relUtf8;
        entry.ext        = ext;
        entry.fullPath   = it->path().wstring();
        entry.fileSize   = fsize;
        if (ext == ".mp3" || ext == ".ogg") {
            AudioDecoder::probeInfo(it->path(), entry.durationSec, entry.sampleRate, entry.channels);
        } else {
            readAudioHeaderInfo(it->path(), entry.durationSec, entry.sampleRate, entry.channels);
        }
        if (entry.durationSec == 0) {
            continue;
        }
        if (isVanillaPack) {
            const std::string lowerRel = wrsr::toLowerAscii(relUtf8);
            if (lowerRel == "track1.xwma" || lowerRel == "track1.wav") {
                entry.isMenuTrack = true;
            }
        }
        found.push_back(std::move(entry));
    }

    if (found.empty()) return;

    std::sort(found.begin(), found.end(), [](const TrackEntry& a, const TrackEntry& b) {
        return naturalLess(a.relPath, b.relPath);
    });

    for (auto& entry : found) {
        entry.id = static_cast<uint32_t>(out.tracks.size());
        pack.trackIndices.push_back(entry.id);
        out.tracks.push_back(std::move(entry));
    }

    out.packs.push_back(std::move(pack));
}

void scanZipPacksInDir(const fs::path& rootDir,
                       const std::string& packPrefix,
                       const std::string& displayPrefix,
                       const std::string& sourceType,
                       const fs::path& cacheBase,
                       VanillaHashIndex* vanillaIndex,
                       bool skipVanillaDupes,
                       ScanResult& out)
{
    if (cacheBase.empty()) return;
    std::error_code ec;
    if (!fs::exists(rootDir, ec) || !fs::is_directory(rootDir, ec)) return;

    std::vector<fs::path> zips;
    for (fs::recursive_directory_iterator it(rootDir, fs::directory_options::skip_permission_denied, ec), end;
         it != end && !ec;
         it.increment(ec)) {
        if (it.depth() > 2) {
            it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(ec)) continue;
        const std::string ext = wrsr::toLowerAscii(wrsr::wideToUtf8(it->path().extension().wstring()));
        if (ext == ".zip") {
            zips.push_back(it->path());
        }
    }
    std::sort(zips.begin(), zips.end());

    for (size_t zi = 0; zi < zips.size(); ++zi) {
        // Header-only Central Directory check (<64KB) — skips non-music ZIPs immediately
        if (wrsr::zip::countMusicEntries(zips[zi].wstring()) == 0) continue;

        const std::string stem     = wrsr::wideToUtf8(zips[zi].stem().wstring());
        const std::string packId   = packPrefix + "_zip_" + std::to_string(zi) + "_" + stem;
        const std::string packName = displayPrefix.empty() ? (stem + " [ZIP]") : (displayPrefix + " (" + stem + ".zip)");
        const fs::path    cacheDir = cacheBase / wrsr::utf8ToWide(packId);

        if (wrsr::zip::extractMusicEntries(zips[zi].wstring(), cacheDir.wstring())) {
            scanMusicDirectory(cacheDir, packId, packName, sourceType,
                               false, vanillaIndex, skipVanillaDupes, out);
        }
    }
}

} // namespace

std::wstring MusicScanner::getGameDir()
{
    wchar_t exePath[MAX_PATH]{};
    if (GetModuleFileNameW(nullptr, exePath, MAX_PATH) == 0) return {};
    return fs::path(exePath).parent_path().wstring();
}

std::wstring MusicScanner::getAppDataMusicDir()
{
    wchar_t* localAppData = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &localAppData)) && localAppData) {
        fs::path p = fs::path(localAppData) / L"GRML" / L"music";
        CoTaskMemFree(localAppData);
        std::error_code ec;
        fs::create_directories(p, ec);
        return p.wstring();
    }
    return {};
}

std::wstring MusicScanner::getWorkshopContentDir(const std::wstring& gameDir)
{
    if (gameDir.empty()) return {};
    std::error_code ec;
    // Standard Steam layout: <steamapps>/common/SovietRepublic -> <steamapps>/workshop/content/784150
    fs::path steamapps = fs::path(gameDir).parent_path().parent_path();
    fs::path ws = steamapps / L"workshop" / L"content" / L"784150";
    if (fs::exists(ws, ec) && fs::is_directory(ws, ec)) {
        return ws.wstring();
    }
    return {};
}

ScanResult MusicScanner::scanAll(const ModConfig& cfg)
{
    ScanResult       result;
    VanillaHashIndex vanillaIndex;
    const fs::path   gameDir   = getGameDir();
    const fs::path   cacheBase = getZipCacheBaseDir();
    std::error_code  ec;

    // 1. Vanilla & extra files in <gameDir>/media_soviet/Music
    if (!gameDir.empty()) {
        fs::path vanillaMusic = gameDir / L"media_soviet" / L"Music";
        scanMusicDirectory(vanillaMusic, "vanilla", "Vanilla Soundtrack", "Vanilla",
                           true, &vanillaIndex, false, result);
    }

    // 2. Local user music folder (%LOCALAPPDATA%/GRML/music)
    if (cfg.autoScanAppData) {
        const fs::path appMusic = getAppDataMusicDir();
        if (!appMusic.empty()) {
            scanMusicDirectory(appMusic, "local_grml", "GRML Custom Music", "Local",
                               false, &vanillaIndex, cfg.skipVanillaDupes, result);
            scanZipPacksInDir(appMusic, "local_grml", "", "Local", cacheBase,
                              &vanillaIndex, cfg.skipVanillaDupes, result);
        }
    }

    // 3. Steam Workshop music mods (collision-free per Workshop item)
    if (cfg.autoScanWorkshop && !gameDir.empty()) {
        const fs::path wsRoot = getWorkshopContentDir(gameDir);
        if (!wsRoot.empty()) {
            std::vector<fs::path> itemDirs;
            for (const auto& entry : fs::directory_iterator(wsRoot, fs::directory_options::skip_permission_denied, ec)) {
                if (entry.is_directory(ec)) {
                    itemDirs.push_back(entry.path());
                }
            }
            std::sort(itemDirs.begin(), itemDirs.end());

            for (const auto& itemDir : itemDirs) {
                const std::string itemId = wrsr::wideToUtf8(itemDir.filename().wstring());
                const std::string title  = readWorkshopTitle(itemDir, itemId);
                const auto        dirs   = findWorkshopMusicDirs(itemDir);

                for (size_t di = 0; di < dirs.size(); ++di) {
                    const std::string subLabel = (dirs.size() > 1) ? deriveSubPackLabel(itemDir, dirs[di]) : std::string{};
                    const std::string packId   = (dirs.size() > 1)
                                                     ? ("ws_" + itemId + "_" + std::to_string(di))
                                                     : ("ws_" + itemId);
                    const std::string packName = subLabel.empty() ? title : (title + " (" + subLabel + ")");
                    scanMusicDirectory(dirs[di], packId, packName, "Workshop",
                                       false, &vanillaIndex, cfg.skipVanillaDupes, result);
                }

                scanZipPacksInDir(itemDir, "ws_" + itemId, title, "Workshop", cacheBase,
                                  &vanillaIndex, cfg.skipVanillaDupes, result);
            }
        }

        // Also check workshop_wip
        const fs::path wipRoot = gameDir / L"media_soviet" / L"workshop_wip";
        if (fs::exists(wipRoot, ec) && fs::is_directory(wipRoot, ec)) {
            for (const auto& entry : fs::directory_iterator(wipRoot, fs::directory_options::skip_permission_denied, ec)) {
                if (!entry.is_directory(ec)) continue;
                const std::string name = wrsr::wideToUtf8(entry.path().filename().wstring());
                const auto        dirs = findWorkshopMusicDirs(entry.path());

                for (size_t di = 0; di < dirs.size(); ++di) {
                    const std::string subLabel = (dirs.size() > 1) ? deriveSubPackLabel(entry.path(), dirs[di]) : std::string{};
                    const std::string packId   = (dirs.size() > 1)
                                                     ? ("wip_" + name + "_" + std::to_string(di))
                                                     : ("wip_" + name);
                    const std::string packName = subLabel.empty() ? ("WIP: " + name) : ("WIP: " + name + " (" + subLabel + ")");
                    scanMusicDirectory(dirs[di], packId, packName, "Workshop",
                                       false, &vanillaIndex, cfg.skipVanillaDupes, result);
                }

                scanZipPacksInDir(entry.path(), "wip_" + name, "WIP: " + name, "Workshop", cacheBase,
                                  &vanillaIndex, cfg.skipVanillaDupes, result);
            }
        }
    }

    // 4. Extra user-configured directories
    for (size_t i = 0; i < cfg.extraDirs.size(); ++i) {
        const fs::path p(cfg.extraDirs[i]);
        const std::string packId = "custom_" + std::to_string(i);
        const std::string name   = wrsr::wideToUtf8(p.filename().wstring());
        scanMusicDirectory(p, packId, name.empty() ? packId : name, "Custom",
                           false, &vanillaIndex, cfg.skipVanillaDupes, result);
        scanZipPacksInDir(p, packId, name.empty() ? packId : name, "Custom", cacheBase,
                          &vanillaIndex, cfg.skipVanillaDupes, result);
    }

    return result;
}

} // namespace veb_klangwerk
