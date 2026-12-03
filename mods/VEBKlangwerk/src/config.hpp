#pragma once

#include <string>
#include <unordered_set>
#include <vector>

struct GrmlHostApi;

namespace veb_klangwerk {

struct ModConfig {
    bool enabled          = true;
    bool shuffle          = true;
    bool includeVanilla   = true;
    bool replaceMenuTrack = false;
    bool autoScanWorkshop    = true;
    bool autoScanAppData     = true;
    bool skipVanillaDupes    = true;

    std::vector<std::wstring>       extraDirs;
    std::unordered_set<std::string> disabledPacks;
};

class ConfigManager {
public:
    static ConfigManager& instance();

    void initialize(const GrmlHostApi* host);
    void load();
    void save();

    ModConfig&       data() noexcept { return config_; }
    const ModConfig& data() const noexcept { return config_; }

    bool isPackEnabled(const std::string& packId) const;
    void setPackEnabled(const std::string& packId, bool enabled);

    const std::wstring& configPath() const noexcept { return configPath_; }

private:
    ConfigManager() = default;

    std::wstring configPath_;
    ModConfig    config_;
};

} // namespace veb_klangwerk
