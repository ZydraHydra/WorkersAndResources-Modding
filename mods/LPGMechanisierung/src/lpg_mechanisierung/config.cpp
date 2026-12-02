#include "config.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <string>

#include "mini/ini.h"
#include "wrsr/logger.hpp"

namespace lpg
{

namespace
{

bool parseBool(const std::string& s, bool fallback) noexcept
{
    if (s.empty())
        return fallback;
    std::string low;
    low.reserve(s.size());
    for (unsigned char c : s)
    {
        low.push_back(static_cast<char>(std::tolower(c)));
    }
    if (low == "1" || low == "true" || low == "yes" || low == "on")
        return true;
    if (low == "0" || low == "false" || low == "no" || low == "off")
        return false;
    return fallback;
}

int32_t parseIntClamped(const std::string& s, int32_t fallback, int32_t lo, int32_t hi) noexcept
{
    if (s.empty())
        return fallback;
    char*      end = nullptr;
    const long val = std::strtol(s.c_str(), &end, 10);
    if (end == s.c_str())
        return fallback;
    return std::clamp(static_cast<int32_t>(val), lo, hi);
}

} // namespace

Config& Config::get() noexcept
{
    static Config instance;
    return instance;
}

bool Config::load(const std::filesystem::path& iniPath) noexcept
{
    m_iniPath = iniPath;

    std::ifstream ifs(iniPath, std::ios::binary);
    if (!ifs.is_open())
    {
        syncToUi();
        return false;
    }

    mINI::INIStructure ini;
    std::string        content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    ifs.close();

    // Parse from temp or mINI::INIFile via wide path is not in mINI directly,
    // so parse line-by-line or write/read via INIFile if ASCII; simple [settings] parser is UTF-8 safe.
    std::string currentSection;
    size_t      pos = 0;
    while (pos < content.size())
    {
        size_t eol = content.find('\n', pos);
        if (eol == std::string::npos)
            eol = content.size();
        std::string line = content.substr(pos, eol - pos);
        pos              = eol + 1;

        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
            line.pop_back();
        size_t start = 0;
        while (start < line.size() && (line[start] == ' ' || line[start] == '\t'))
            ++start;
        line = line.substr(start);

        if (line.empty() || line[0] == ';' || line[0] == '#')
            continue;
        if (line.front() == '[' && line.back() == ']')
        {
            currentSection = line.substr(1, line.size() - 2);
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        std::string key = line.substr(0, eq);
        std::string val = line.substr(eq + 1);
        while (!key.empty() && (key.back() == ' ' || key.back() == '\t'))
            key.pop_back();
        size_t vs = 0;
        while (vs < val.size() && (val[vs] == ' ' || val[vs] == '\t'))
            ++vs;
        val = val.substr(vs);

        if (currentSection == "settings")
        {
            ini["settings"][key] = val;
        }
    }

    if (ini.has("settings"))
    {
        auto& sec = ini["settings"];
        if (sec.has("enabled"))
            m_enabled.store(parseBool(sec["enabled"], true), std::memory_order_relaxed);
        if (sec.has("scan_on_save_load"))
            m_scanOnSaveLoad.store(parseBool(sec["scan_on_save_load"], true), std::memory_order_relaxed);
        if (sec.has("scan_interval_sec"))
            m_scanIntervalSec.store(parseIntClamped(sec["scan_interval_sec"], 10, 1, 120), std::memory_order_relaxed);
    }

    syncToUi();
    return true;
}

bool Config::save(const std::filesystem::path& iniPath) noexcept
{
    m_iniPath = iniPath;
    return saveCurrent();
}

bool Config::saveCurrent() noexcept
{
    if (m_iniPath.empty())
        return false;

    std::error_code ec;
    if (m_iniPath.has_parent_path())
    {
        std::filesystem::create_directories(m_iniPath.parent_path(), ec);
    }

    std::ofstream ofs(m_iniPath, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open())
    {
        wrsr::log::warn("LPGMechanisierung: failed to write INI to %ls", m_iniPath.c_str());
        return false;
    }

    ofs << "[settings]\n"
        << "enabled = " << (isEnabled() ? "true" : "false") << "\n"
        << "scan_on_save_load = " << (scanOnSaveLoad() ? "true" : "false") << "\n"
        << "scan_interval_sec = " << scanIntervalSec() << "\n";
    return ofs.good();
}

void Config::syncFromUi() noexcept
{
    m_enabled.store(uiEnabled != 0, std::memory_order_relaxed);
    m_scanOnSaveLoad.store(uiScanOnSaveLoad != 0, std::memory_order_relaxed);
    const int32_t sec = std::clamp(uiScanIntervalInt, 1, 120);
    m_scanIntervalSec.store(sec, std::memory_order_relaxed);
    uiScanIntervalFloat = static_cast<float>(sec);
}

void Config::syncToUi() noexcept
{
    uiEnabled           = isEnabled() ? 1 : 0;
    uiScanOnSaveLoad    = scanOnSaveLoad() ? 1 : 0;
    uiScanIntervalInt   = scanIntervalSec();
    uiScanIntervalFloat = static_cast<float>(uiScanIntervalInt);
}

void Config::setEnabled(bool v) noexcept
{
    m_enabled.store(v, std::memory_order_relaxed);
    uiEnabled = v ? 1 : 0;
}

void Config::setScanOnSaveLoad(bool v) noexcept
{
    m_scanOnSaveLoad.store(v, std::memory_order_relaxed);
    uiScanOnSaveLoad = v ? 1 : 0;
}

void Config::setScanIntervalSec(int32_t sec) noexcept
{
    const int32_t clamped = std::clamp(sec, 1, 120);
    m_scanIntervalSec.store(clamped, std::memory_order_relaxed);
    uiScanIntervalInt   = clamped;
    uiScanIntervalFloat = static_cast<float>(clamped);
}

} // namespace lpg
