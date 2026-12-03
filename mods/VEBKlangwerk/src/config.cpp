#include "config.hpp"

#include "grml_api.h"
#include "wrsr/string_util.hpp"

#include <mini/ini.h>
#include <windows.h>

#include <algorithm>
#include <filesystem>
#include <sstream>

namespace veb_klangwerk {

namespace {

bool parseBool(const std::string& val, bool fallback)
{
    if (val.empty()) return fallback;
    if (val == "1" || val == "true" || val == "TRUE" || val == "yes") return true;
    if (val == "0" || val == "false" || val == "FALSE" || val == "no") return false;
    return fallback;
}

} // namespace

ConfigManager& ConfigManager::instance()
{
    static ConfigManager inst;
    return inst;
}

void ConfigManager::initialize(const GrmlHostApi* host)
{
    std::wstring defaultIni;
    HMODULE selfMod = nullptr;
    if (GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&ConfigManager::instance),
            &selfMod) && selfMod) {
        wchar_t modPath[MAX_PATH]{};
        if (GetModuleFileNameW(selfMod, modPath, MAX_PATH) > 0) {
            std::filesystem::path p(modPath);
            defaultIni = (p.parent_path() / L"VEBKlangwerk.ini").wstring();
        }
    }

    if (host && host->GetPluginConfigPath) {
        wchar_t outBuf[MAX_PATH]{};
        const wchar_t* defPtr = (!defaultIni.empty() && std::filesystem::exists(defaultIni))
                                    ? defaultIni.c_str()
                                    : nullptr;
        if (host->GetPluginConfigPath("zydrahydra.veb_klangwerk", defPtr, outBuf, MAX_PATH)) {
            configPath_ = outBuf;
        }
    }

    if (configPath_.empty()) {
        configPath_ = defaultIni.empty() ? L"VEBKlangwerk.ini" : defaultIni;
    }

    load();
}

void ConfigManager::load()
{
    if (configPath_.empty()) return;

    mINI::INIFile file(wrsr::wideToUtf8(configPath_));
    mINI::INIStructure ini;
    if (!file.read(ini)) {
        save();
        return;
    }

    if (ini.has("General")) {
        auto& g = ini["General"];
        config_.enabled          = parseBool(g["enabled"], config_.enabled);
        config_.shuffle          = parseBool(g["shuffle"], config_.shuffle);
        config_.includeVanilla   = parseBool(g["include_vanilla"], config_.includeVanilla);
        config_.replaceMenuTrack = parseBool(g["replace_menu_track"], config_.replaceMenuTrack);
        config_.autoScanWorkshop = parseBool(g["auto_scan_workshop"], config_.autoScanWorkshop);
        config_.autoScanAppData  = parseBool(g["auto_scan_appdata"], config_.autoScanAppData);
        config_.skipVanillaDupes = parseBool(g["skip_vanilla_dupes"], config_.skipVanillaDupes);
    }

    config_.extraDirs.clear();
    if (ini.has("Sources")) {
        const std::string raw = ini["Sources"]["extra_dirs"];
        std::stringstream ss(raw);
        std::string item;
        while (std::getline(ss, item, ';')) {
            item = wrsr::trimAscii(item);
            if (!item.empty()) {
                config_.extraDirs.push_back(wrsr::utf8ToWide(item));
            }
        }
    }

    config_.disabledPacks.clear();
    if (ini.has("DisabledPacks")) {
        for (const auto& [key, val] : ini["DisabledPacks"]) {
            if (parseBool(val, false)) {
                config_.disabledPacks.insert(key);
            }
        }
    }
}

void ConfigManager::save()
{
    if (configPath_.empty()) return;

    mINI::INIFile file(wrsr::wideToUtf8(configPath_));
    mINI::INIStructure ini;

    ini["General"]["enabled"]            = config_.enabled ? "1" : "0";
    ini["General"]["shuffle"]            = config_.shuffle ? "1" : "0";
    ini["General"]["include_vanilla"]    = config_.includeVanilla ? "1" : "0";
    ini["General"]["replace_menu_track"] = config_.replaceMenuTrack ? "1" : "0";
    ini["General"]["auto_scan_workshop"] = config_.autoScanWorkshop ? "1" : "0";
    ini["General"]["auto_scan_appdata"]  = config_.autoScanAppData ? "1" : "0";
    ini["General"]["skip_vanilla_dupes"] = config_.skipVanillaDupes ? "1" : "0";

    std::string extraJoined;
    for (size_t i = 0; i < config_.extraDirs.size(); ++i) {
        if (i > 0) extraJoined += ';';
        extraJoined += wrsr::wideToUtf8(config_.extraDirs[i]);
    }
    ini["Sources"]["extra_dirs"] = extraJoined;

    for (const auto& packId : config_.disabledPacks) {
        ini["DisabledPacks"][packId] = "1";
    }

    file.write(ini, true);
}

bool ConfigManager::isPackEnabled(const std::string& packId) const
{
    return config_.disabledPacks.find(packId) == config_.disabledPacks.end();
}

void ConfigManager::setPackEnabled(const std::string& packId, bool enabled)
{
    if (enabled) {
        config_.disabledPacks.erase(packId);
    } else {
        config_.disabledPacks.insert(packId);
    }
}

} // namespace veb_klangwerk
