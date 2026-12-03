#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace veb_klangwerk {

struct TrackEntry {
    uint32_t     id          = 0;
    std::string  packId;
    std::string  packName;
    std::string  sourceType;   // "Vanilla", "Workshop", "Local", "Custom"
    std::string  title;        // Display name (filename stem)
    std::string  relPath;      // Path relative to pack music root
    std::string  ext;          // ".xwma" or ".wav"
    std::wstring fullPath;     // Absolute path on disk
    uint64_t     fileSize    = 0;
    uint32_t     durationSec = 0;
    uint32_t     sampleRate  = 0;
    uint16_t     channels    = 0;
    bool         isMenuTrack = false; // Vanilla track1.xwma
};

struct PackInfo {
    std::string           id;
    std::string           displayName;
    std::string           sourceType; // "Vanilla", "Workshop", "Local", "Custom"
    std::wstring          rootDir;
    std::vector<uint32_t> trackIndices;
};

struct ScanResult {
    std::vector<PackInfo>   packs;
    std::vector<TrackEntry> tracks;
    size_t                  skippedVanillaDupes = 0;
};

struct ModConfig;

class MusicScanner {
public:
    static ScanResult scanAll(const ModConfig& cfg);

    static std::wstring getGameDir();
    static std::wstring getAppDataMusicDir();
    static std::wstring getWorkshopContentDir(const std::wstring& gameDir);
};

} // namespace veb_klangwerk
