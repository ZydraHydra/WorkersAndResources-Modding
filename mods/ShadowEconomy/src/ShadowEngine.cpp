#include "ShadowEngine.hpp"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <mini/ini.h>
#include <windows.h>

namespace ShadowEconomy
{

namespace
{

constexpr uint32_t kSaveMagic = 0x44414853; // 'SHAD'
constexpr uint32_t kSaveVersion = 3;
constexpr float kDaysPerYear = 365.0f;
constexpr uint16_t kMaxVirtualFleetPerKingpin = 10;

std::string WideToUtf8(const std::wstring& w)
{
    if (w.empty())
    {
        return {};
    }
    int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0)
    {
        return {};
    }
    std::string out(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), out.data(), len, nullptr, nullptr);
    return out;
}

float DistSq2D(float ax, float az, float bx, float bz)
{
    const float dx = ax - bx;
    const float dz = az - bz;
    return dx * dx + dz * dz;
}

uint32_t DeterministicMix(uint32_t a, uint32_t b)
{
    uint32_t x = a ^ (b * 0x9E3779B9u);
    x ^= x >> 16;
    x *= 0x85EBCA6Bu;
    x ^= x >> 13;
    x *= 0xC2B2AE35u;
    x ^= x >> 16;
    return x;
}

uint64_t CellKey(int32_t cx, int32_t cz)
{
    return (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) |
           static_cast<uint64_t>(static_cast<uint32_t>(cz));
}

struct SpatialGrid
{
    float cellSize = 600.0f;
    std::unordered_map<uint64_t, std::vector<size_t>> cells;

    explicit SpatialGrid(float cs) : cellSize(std::max(50.0f, cs)) {}

    void Insert(float x, float z, size_t itemIdx)
    {
        const int32_t cx = static_cast<int32_t>(std::floor(x / cellSize));
        const int32_t cz = static_cast<int32_t>(std::floor(z / cellSize));
        cells[CellKey(cx, cz)].push_back(itemIdx);
    }

    template <typename Fn>
    bool AnyWithinRadius(float x, float z, float radius, const std::vector<BuildingView>& buildings, Fn&& pred) const
    {
        if (cells.empty())
        {
            return false;
        }
        const int32_t span = static_cast<int32_t>(std::ceil(radius / cellSize));
        const int32_t cx0 = static_cast<int32_t>(std::floor(x / cellSize));
        const int32_t cz0 = static_cast<int32_t>(std::floor(z / cellSize));
        const float rSq = radius * radius;

        for (int32_t dx = -span; dx <= span; ++dx)
        {
            for (int32_t dz = -span; dz <= span; ++dz)
            {
                auto it = cells.find(CellKey(cx0 + dx, cz0 + dz));
                if (it == cells.end())
                {
                    continue;
                }
                for (size_t idx : it->second)
                {
                    const BuildingView& b = buildings[idx];
                    if (DistSq2D(x, z, b.x, b.z) <= rSq && pred(idx, b))
                    {
                        return true;
                    }
                }
            }
        }
        return false;
    }
};

} // namespace

void ShadowEngine::ResetConfigToDefaults()
{
    const int32_t preservedDirective = m_config.directive;
    m_config = ShadowConfig{};
    m_config.directive = preservedDirective; // Purely controlled by in-game research
}

bool ShadowEngine::LoadConfig(const std::wstring& iniPath)
{
    const std::string utf8Path = WideToUtf8(iniPath);
    mINI::INIFile file(utf8Path);
    mINI::INIStructure ini;
    if (!file.read(ini))
    {
        ResetConfigToDefaults();
        SaveConfig(iniPath);
        return false;
    }

    auto readInt = [&](const char* sec, const char* key, int32_t def)
    {
        if (!ini.has(sec) || !ini[sec].has(key))
        {
            return def;
        }
        try
        {
            return static_cast<int32_t>(std::stol(ini[sec][key]));
        }
        catch (...)
        {
            return def;
        }
    };

    auto readBool = [&](const char* sec, const char* key, bool def)
    {
        if (!ini.has(sec) || !ini[sec].has(key))
        {
            return def;
        }
        const std::string& v = ini[sec][key];
        return v == "1" || v == "true" || v == "True" || v == "TRUE";
    };

    auto readFloat = [&](const char* sec, const char* key, float def)
    {
        if (!ini.has(sec) || !ini[sec].has(key))
        {
            return def;
        }
        try
        {
            return std::stof(ini[sec][key]);
        }
        catch (...)
        {
            return def;
        }
    };

    auto readDouble = [&](const char* sec, const char* key, double def)
    {
        if (!ini.has(sec) || !ini[sec].has(key))
        {
            return def;
        }
        try
        {
            return std::stod(ini[sec][key]);
        }
        catch (...)
        {
            return def;
        }
    };

    m_config.enabled = readBool("General", "enabled", m_config.enabled);
    m_config.debugLogging = readBool("General", "debug_logging", m_config.debugLogging);
    m_config.rolloverIntervalDays = std::max(1, readInt("General", "rollover_interval_days", m_config.rolloverIntervalDays));

    m_config.initialNetworkPct = std::clamp(readFloat("Network", "initial_network_pct", m_config.initialNetworkPct), 0.0f, 100.0f);
    m_config.skimmingRatePct = std::clamp(readFloat("Network", "skimming_rate_pct", m_config.skimmingRatePct), 0.1f, 50.0f);
    m_config.policeCoverageRadius = std::max(50.0f, readFloat("Network", "police_coverage_radius", m_config.policeCoverageRadius));
    m_config.skimmingRangeM = std::max(100.0f, readFloat("Network", "skimming_range_m", m_config.skimmingRangeM));
    m_config.taskforceDailyRub = std::max(0.0, readDouble("Network", "taskforce_daily_rub", m_config.taskforceDailyRub));

    m_config.minVehicleIdleDays = std::max(1, readInt("Vehicles", "min_vehicle_idle_days", m_config.minVehicleIdleDays));
    m_config.forgedPaperFeeUsd = std::max(0, readInt("Vehicles", "forged_paper_fee_usd", m_config.forgedPaperFeeUsd));

    m_config.bribeLeverageProgressPct =
        std::clamp(readFloat("Enforcement", "bribe_leverage_progress_pct", m_config.bribeLeverageProgressPct), 1.0f, 99.0f);
    m_config.bribeLoyaltyThreshold =
        std::clamp(readFloat("Enforcement", "bribe_loyalty_threshold", m_config.bribeLoyaltyThreshold), 0.0f, 100.0f);
    m_config.jailbreakLoyaltyThreshold =
        std::clamp(readFloat("Enforcement", "jailbreak_loyalty_threshold", m_config.jailbreakLoyaltyThreshold), 0.0f, 100.0f);
    m_config.jailbreakCostUsd = std::max(100, readInt("Enforcement", "jailbreak_cost_usd", m_config.jailbreakCostUsd));

    return true;
}

bool ShadowEngine::SaveConfig(const std::wstring& iniPath) const
{
    mINI::INIStructure ini;
    ini["General"]["enabled"] = m_config.enabled ? "true" : "false";
    ini["General"]["debug_logging"] = m_config.debugLogging ? "true" : "false";
    ini["General"]["rollover_interval_days"] = std::to_string(m_config.rolloverIntervalDays);

    ini["Network"]["initial_network_pct"] = std::to_string(m_config.initialNetworkPct);
    ini["Network"]["skimming_rate_pct"] = std::to_string(m_config.skimmingRatePct);
    ini["Network"]["police_coverage_radius"] = std::to_string(m_config.policeCoverageRadius);
    ini["Network"]["skimming_range_m"] = std::to_string(m_config.skimmingRangeM);
    ini["Network"]["taskforce_daily_rub"] = std::to_string(m_config.taskforceDailyRub);

    ini["Vehicles"]["min_vehicle_idle_days"] = std::to_string(m_config.minVehicleIdleDays);
    ini["Vehicles"]["forged_paper_fee_usd"] = std::to_string(m_config.forgedPaperFeeUsd);

    ini["Enforcement"]["bribe_leverage_progress_pct"] = std::to_string(m_config.bribeLeverageProgressPct);
    ini["Enforcement"]["bribe_loyalty_threshold"] = std::to_string(m_config.bribeLoyaltyThreshold);
    ini["Enforcement"]["jailbreak_loyalty_threshold"] = std::to_string(m_config.jailbreakLoyaltyThreshold);
    ini["Enforcement"]["jailbreak_cost_usd"] = std::to_string(m_config.jailbreakCostUsd);

    mINI::INIFile file(WideToUtf8(iniPath));
    return file.generate(ini, true);
}

void ShadowEngine::ResetState()
{
    m_stats = ShadowStats{};
    m_criminals.clear();
    m_chopShopLedger.clear();
    m_idleVehicleDays.clear();
    m_lastHeistAlertDay = -100;
    m_lastGlobalCarBuyDay = -100;
    m_lastCarPurchaseDay.clear();
    m_debugLogs.clear();
}

void ShadowEngine::LogDebug(const char* fmt, ...)
{
    if (!m_config.debugLogging || !fmt)
    {
        return;
    }
    char buf[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    m_debugLogs.emplace_back(buf);
}

std::vector<std::string> ShadowEngine::TakeDebugLogs()
{
    std::vector<std::string> out;
    out.swap(m_debugLogs);
    return out;
}

std::vector<CriminalSummary> ShadowEngine::GetTopCriminals(size_t maxCount) const
{
    std::vector<CriminalSummary> list;
    list.reserve(m_criminals.size());
    for (const auto& [citIdx, rec] : m_criminals)
    {
        CriminalSummary s{};
        s.citizenIndex = citIdx;
        s.tier = static_cast<int32_t>(GetTier(rec.swissBankUsd));
        s.usd = rec.swissBankUsd;
        s.stashUnits = rec.stashUnits;
        s.fleetSize = rec.virtualFleetSize;
        s.sanitationCamo = rec.sanitationCamoTrucks;
        s.inPrison = rec.wasInPrison;
        s.lastActivityDay = rec.lastActivityDay;
        list.push_back(s);
    }
    const size_t limit = (std::min)(maxCount, list.size());
    std::partial_sort(
        list.begin(),
        list.begin() + static_cast<ptrdiff_t>(limit),
        list.end(),
        [](const CriminalSummary& a, const CriminalSummary& b)
        {
            if (a.usd != b.usd)
            {
                return a.usd > b.usd;
            }
            return a.citizenIndex < b.citizenIndex;
        });
    list.resize(limit);
    return list;
}

bool ShadowEngine::SaveState(const std::wstring& binPath) const
{
    std::error_code ec;
    const std::filesystem::path target(binPath);
    if (target.has_parent_path())
    {
        std::filesystem::create_directories(target.parent_path(), ec);
    }

    const std::wstring tmpPath = binPath + L".tmp";
    FILE* f = _wfopen(tmpPath.c_str(), L"wb");
    if (!f)
    {
        return false;
    }

    auto writePod = [&](const auto& val) -> bool
    {
        return std::fwrite(&val, sizeof(val), 1, f) == 1;
    };

    bool ok = true;
    ok = ok && writePod(kSaveMagic);
    ok = ok && writePod(kSaveVersion);
    ok = ok && writePod(m_stats);

    const uint32_t crimCount = static_cast<uint32_t>(m_criminals.size());
    ok = ok && writePod(crimCount);
    for (const auto& [idx, rec] : m_criminals)
    {
        ok = ok && writePod(rec);
    }

    const uint32_t ledgerCount = static_cast<uint32_t>(m_chopShopLedger.size());
    ok = ok && writePod(ledgerCount);
    for (const auto& entry : m_chopShopLedger)
    {
        ok = ok && writePod(entry);
    }

    const uint32_t idleCount = static_cast<uint32_t>(m_idleVehicleDays.size());
    ok = ok && writePod(idleCount);
    for (const auto& [vehIdx, days] : m_idleVehicleDays)
    {
        ok = ok && writePod(vehIdx);
        ok = ok && writePod(days);
    }

    std::fflush(f);
    std::fclose(f);

    if (!ok)
    {
        DeleteFileW(tmpPath.c_str());
        return false;
    }

    if (!MoveFileExW(tmpPath.c_str(), binPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        DeleteFileW(tmpPath.c_str());
        return false;
    }
    return true;
}

bool ShadowEngine::LoadState(const std::wstring& binPath)
{
    FILE* f = _wfopen(binPath.c_str(), L"rb");
    if (!f)
    {
        return false;
    }

    auto readPod = [&](auto& val) -> bool
    {
        return std::fread(&val, sizeof(val), 1, f) == 1;
    };

    uint32_t magic = 0;
    uint32_t version = 0;
    if (!readPod(magic) || !readPod(version) || magic != kSaveMagic || version != kSaveVersion)
    {
        std::fclose(f);
        return false;
    }

    ShadowStats stats{};
    if (!readPod(stats))
    {
        std::fclose(f);
        return false;
    }

    uint32_t crimCount = 0;
    if (!readPod(crimCount) || crimCount > 2000000u)
    {
        std::fclose(f);
        return false;
    }

    std::unordered_map<uint32_t, CriminalRecord> criminals;
    criminals.reserve(crimCount);
    for (uint32_t i = 0; i < crimCount; ++i)
    {
        CriminalRecord rec{};
        if (!readPod(rec))
        {
            std::fclose(f);
            return false;
        }
        rec.lastHandle = nullptr; // Runtime pointer invalid across sessions; rebound on first tick
        criminals[rec.citizenIndex] = rec;
    }

    uint32_t ledgerCount = 0;
    if (!readPod(ledgerCount) || ledgerCount > 100000u)
    {
        std::fclose(f);
        return false;
    }

    std::vector<ChopShopEntry> ledger(ledgerCount);
    for (uint32_t i = 0; i < ledgerCount; ++i)
    {
        if (!readPod(ledger[i]))
        {
            std::fclose(f);
            return false;
        }
    }

    uint32_t idleCount = 0;
    if (!readPod(idleCount) || idleCount > 500000u)
    {
        std::fclose(f);
        return false;
    }

    std::unordered_map<uint32_t, int32_t> idleMap;
    idleMap.reserve(idleCount);
    for (uint32_t i = 0; i < idleCount; ++i)
    {
        uint32_t vehIdx = 0;
        int32_t days = 0;
        if (!readPod(vehIdx) || !readPod(days))
        {
            std::fclose(f);
            return false;
        }
        idleMap[vehIdx] = days;
    }

    std::fclose(f);

    m_stats = stats;
    m_criminals = std::move(criminals);
    m_chopShopLedger = std::move(ledger);
    m_idleVehicleDays = std::move(idleMap);
    UpdateStatsCounters();
    return true;
}

CriminalTier ShadowEngine::GetTier(double swissBankUsd)
{
    if (swissBankUsd >= 15000.0)
    {
        return CriminalTier::SmugglerKingpin;
    }
    if (swissBankUsd >= 5000.0)
    {
        return CriminalTier::SyndicateLieutenant;
    }
    if (swissBankUsd >= 1000.0)
    {
        return CriminalTier::LogisticsFence;
    }
    if (swissBankUsd >= 250.0)
    {
        return CriminalTier::Speculator;
    }
    return CriminalTier::PettyPilferer;
}

void ShadowEngine::ApplyBalancePreset(ShadowConfig& cfg, BalancePreset preset)
{
    switch (preset)
    {
    case BalancePreset::Light:
        cfg.initialNetworkPct = 4.0f;
        cfg.skimmingRatePct = 2.0f;
        cfg.policeCoverageRadius = 800.0f;
        cfg.skimmingRangeM = 900.0f;
        cfg.taskforceDailyRub = 75.0;
        cfg.minVehicleIdleDays = 30;
        cfg.forgedPaperFeeUsd = 200;
        cfg.bribeLeverageProgressPct = 65.0f;
        cfg.bribeLoyaltyThreshold = 35.0f;
        cfg.jailbreakLoyaltyThreshold = 45.0f;
        cfg.jailbreakCostUsd = 4000;
        break;
    case BalancePreset::Hardcore:
        cfg.initialNetworkPct = 15.0f;
        cfg.skimmingRatePct = 6.0f;
        cfg.policeCoverageRadius = 500.0f;
        cfg.skimmingRangeM = 1500.0f;
        cfg.taskforceDailyRub = 220.0;
        cfg.minVehicleIdleDays = 10;
        cfg.forgedPaperFeeUsd = 100;
        cfg.bribeLeverageProgressPct = 40.0f;
        cfg.bribeLoyaltyThreshold = 55.0f;
        cfg.jailbreakLoyaltyThreshold = 65.0f;
        cfg.jailbreakCostUsd = 2000;
        break;
    case BalancePreset::Chaos:
        cfg.initialNetworkPct = 25.0f;
        cfg.skimmingRatePct = 10.0f;
        cfg.policeCoverageRadius = 400.0f;
        cfg.skimmingRangeM = 2000.0f;
        cfg.taskforceDailyRub = 300.0;
        cfg.minVehicleIdleDays = 5;
        cfg.forgedPaperFeeUsd = 75;
        cfg.bribeLeverageProgressPct = 30.0f;
        cfg.bribeLoyaltyThreshold = 65.0f;
        cfg.jailbreakLoyaltyThreshold = 75.0f;
        cfg.jailbreakCostUsd = 1500;
        break;
    case BalancePreset::Standard:
    default:
        cfg.initialNetworkPct = 8.0f;
        cfg.skimmingRatePct = 3.5f;
        cfg.policeCoverageRadius = 650.0f;
        cfg.skimmingRangeM = 1100.0f;
        cfg.taskforceDailyRub = 120.0;
        cfg.minVehicleIdleDays = 21;
        cfg.forgedPaperFeeUsd = 150;
        cfg.bribeLeverageProgressPct = 55.0f;
        cfg.bribeLoyaltyThreshold = 45.0f;
        cfg.jailbreakLoyaltyThreshold = 55.0f;
        cfg.jailbreakCostUsd = 3000;
        break;
    }
}

uint64_t ShadowEngine::ComputeNameHash(const int32_t nameIds[3])
{
    uint64_t h = 14695981039346656037ull;
    for (int i = 0; i < 3; ++i)
    {
        const uint64_t v = static_cast<uint32_t>(nameIds[i]);
        h ^= v;
        h *= 1099511628211ull;
    }
    return h;
}

double ShadowEngine::ComputeBirthEpochDays(int32_t currentDay, float ageYears)
{
    return static_cast<double>(currentDay) - static_cast<double>(ageYears) * static_cast<double>(kDaysPerYear);
}

bool ShadowEngine::IsVehicleSafeForChopShop(const VehicleView& v)
{
    if (v.isPersonalCar || !v.isIdle || v.hasAssignedLine || v.parkedBuilding == nullptr)
    {
        return false;
    }
    switch (v.parkedBuildingTypeId)
    {
    case BuildingTypeId::ConstructionOffice:
    case BuildingTypeId::ConstructionOfficeRail:
    case BuildingTypeId::RoadDepot:
    case BuildingTypeId::TechnicalOffice:
    case BuildingTypeId::Scrapyard:
    case BuildingTypeId::Factory:
    case BuildingTypeId::Storage:
    case BuildingTypeId::Parking:
    case BuildingTypeId::CarDealer:
    case BuildingTypeId::CustomHouse:
        return true;
    default:
        return false;
    }
}

bool ShadowEngine::IsBureaucratWorkplace(int32_t buildingTypeId)
{
    switch (buildingTypeId)
    {
    case BuildingTypeId::CityHall:
    case BuildingTypeId::CourtHouse:
    case BuildingTypeId::SecretPolice:
    case BuildingTypeId::PoliceStation:
        return true;
    default:
        return false;
    }
}

int32_t ShadowEngine::BribeCostForSeverity(int32_t severity)
{
    if (severity >= 5)
    {
        return 2500;
    }
    if (severity == 4)
    {
        return 750;
    }
    return 200;
}

int32_t ShadowEngine::SyncDirectiveFromResearch(int32_t& prevMask, bool tolDone, bool polDone, bool taskDone)
{
    const int32_t curMask = (tolDone ? 1 : 0) | (polDone ? 2 : 0) | (taskDone ? 4 : 0);
    if (curMask == 0)
    {
        prevMask = 0;
        return 0;
    }

    int32_t winner = -1;
    if (prevMask < 0)
    {
        if (m_config.directive >= 0 && m_config.directive <= 2 && (curMask & (1 << m_config.directive)))
        {
            winner = m_config.directive;
        }
        else
        {
            for (int32_t d = 2; d >= 0; --d)
            {
                if (curMask & (1 << d))
                {
                    winner = d;
                    break;
                }
            }
        }
    }
    else
    {
        const int32_t newlyRisen = curMask & ~prevMask;
        if (newlyRisen != 0)
        {
            for (int32_t d = 2; d >= 0; --d)
            {
                if (newlyRisen & (1 << d))
                {
                    winner = d;
                    break;
                }
            }
        }
        else if (curMask & (curMask - 1))
        {
            if (m_config.directive >= 0 && m_config.directive <= 2 && (curMask & (1 << m_config.directive)))
            {
                winner = m_config.directive;
            }
            else
            {
                for (int32_t d = 2; d >= 0; --d)
                {
                    if (curMask & (1 << d))
                    {
                        winner = d;
                        break;
                    }
                }
            }
        }
    }

    if (winner >= 0)
    {
        m_config.directive = winner;
        const int32_t winnerBit = (1 << winner);
        prevMask = winnerBit;
        return curMask & ~winnerBit;
    }

    prevMask = curMask;
    return 0;
}

ShadowEngine::SnapshotIndex ShadowEngine::BuildIndex(const WorldSnapshot& snap)
{
    SnapshotIndex idx;
    uint32_t maxCitIdx = 0;
    for (const auto& c : snap.citizens)
    {
        if (c.index > maxCitIdx)
        {
            maxCitIdx = c.index;
        }
    }
    if (!snap.citizens.empty() && maxCitIdx < 2000000u)
    {
        idx.citizenPosByIndex.assign(static_cast<size_t>(maxCitIdx) + 1u, -1);
        idx.citizenPosByPtr.reserve(snap.citizens.size());
        for (size_t i = 0; i < snap.citizens.size(); ++i)
        {
            idx.citizenPosByIndex[snap.citizens[i].index] = static_cast<int32_t>(i);
            if (snap.citizens[i].handle != nullptr)
            {
                idx.citizenPosByPtr[snap.citizens[i].handle] = i;
            }
        }
    }

    idx.buildingPosByPtr.reserve(snap.buildings.size());
    for (size_t i = 0; i < snap.buildings.size(); ++i)
    {
        if (snap.buildings[i].handle != nullptr)
        {
            idx.buildingPosByPtr[snap.buildings[i].handle] = i;
        }
    }
    return idx;
}

const CitizenView* ShadowEngine::FindCitizenByIdx(
    const WorldSnapshot& snap,
    const SnapshotIndex& idx,
    uint32_t citIndex)
{
    if (citIndex >= idx.citizenPosByIndex.size())
    {
        return nullptr;
    }
    const int32_t pos = idx.citizenPosByIndex[citIndex];
    if (pos < 0 || static_cast<size_t>(pos) >= snap.citizens.size())
    {
        return nullptr;
    }
    return &snap.citizens[static_cast<size_t>(pos)];
}

void ShadowEngine::ProcessDailyTick(int32_t currentDay, IShadowWorld& world, bool force)
{
    if (!m_config.enabled)
    {
        return;
    }

    if (!force && m_stats.lastProcessedDay >= 0)
    {
        const int32_t delta = currentDay - m_stats.lastProcessedDay;
        if (delta < m_config.rolloverIntervalDays)
        {
            return;
        }
    }

    WorldSnapshot snap;
    snap.currentDay = currentDay;
    snap.citizens = world.GetCitizens();
    snap.buildings = world.GetBuildings();
    snap.vehicles = world.GetVehicles();
    snap.vehicleTypes = world.GetVehicleTypes();
    snap.crimes = world.GetActiveCrimes();

    const auto batch = ComputeDailyMutations(snap, force);
    ApplyMutations(batch, world);
}

void ShadowEngine::ProcessActiveCrimes(IShadowWorld& world)
{
    if (!m_config.enabled)
    {
        return;
    }

    const auto crimes = world.GetActiveCrimes();
    if (crimes.empty())
    {
        return;
    }

    WorldSnapshot snap;
    snap.currentDay = m_stats.lastProcessedDay;
    snap.citizens = world.GetCitizens();
    snap.buildings = world.GetBuildings();
    snap.crimes = crimes;

    const auto batch = ComputeCrimeMutations(snap);
    ApplyMutations(batch, world);
}

void ShadowEngine::ApplyMutations(const std::vector<ShadowMutation>& batch, IShadowWorld& world)
{
    for (const auto& m : batch)
    {
        switch (m.type)
        {
        case MutationType::EnrichCitizen:
            world.ApplyCitizenEnrichment(m.targetHandle, m.f1, m.f2, m.b1, m.f3);
            break;
        case MutationType::DeductBuildingGoods:
            world.DeductBuildingGoods(m.targetHandle, m.f1);
            break;
        case MutationType::StripVehicleToZeroCondition:
            world.StripVehicleToZeroCondition(m.targetHandle, m.f1);
            break;
        case MutationType::DestroyVehicleUncredited:
            if (!world.DestroyVehicleUncredited(m.targetHandle) && m.b1)
            {
                world.StripVehicleToZeroCondition(m.targetHandle);
            }
            break;
        case MutationType::SpawnPersonalCar:
            world.SpawnPersonalCarForCitizen(m.targetHandle, m.i1, m.f1, m.secondaryHandle);
            break;
        case MutationType::DismissCrimeCase:
            world.DismissCrimeCase(m.targetHandle);
            break;
        case MutationType::ReleasePrisoner:
            world.ReleasePrisoner(m.targetHandle);
            break;
        case MutationType::ImpoundPersonalCar:
            world.ImpoundPersonalCar(m.targetHandle);
            break;
        case MutationType::RegisterCrimeEvent:
            world.RegisterCrimeEvent(m.targetHandle, m.secondaryHandle, m.i1);
            break;
        case MutationType::DeductTreasuryRub:
            world.DeductTreasuryRub(m.d1);
            break;
        case MutationType::CreditTreasuryUsd:
            world.CreditTreasuryUsd(m.d1);
            break;
        case MutationType::PushHudAlert:
            world.PushHudAlert(m.title.c_str(), m.body.c_str(), m.f1, m.f2, m.i1);
            break;
        }
    }
}

std::vector<ShadowMutation> ShadowEngine::ComputeDailyMutations(const WorldSnapshot& snap, bool force)
{
    std::vector<ShadowMutation> out;
    if (!m_config.enabled)
    {
        return out;
    }

    if (!force && m_stats.lastProcessedDay >= 0)
    {
        const int32_t delta = snap.currentDay - m_stats.lastProcessedDay;
        if (delta < m_config.rolloverIntervalDays)
        {
            return out;
        }
    }

    m_stats.lastProcessedDay = snap.currentDay;
    ++m_stats.totalTicks;

    if (m_config.directive == static_cast<int32_t>(MinistryDirective::AntiSmugglingTaskforce) &&
        m_config.taskforceDailyRub > 0.0)
    {
        ShadowMutation m{};
        m.type = MutationType::DeductTreasuryRub;
        m.d1 = m_config.taskforceDailyRub;
        out.push_back(std::move(m));
    }

    const SnapshotIndex idx = BuildIndex(snap);
    PurgeRecycledSlots(snap, idx, out);
    EnrollCohort(snap.currentDay, snap);
    EmitSkimmingAndNeeds(snap.currentDay, snap, idx, out);
    EmitIdleVehicles(snap, idx, out);
    EmitCarTrafficking(snap, idx, out);
    EmitActiveCrimeMutations(snap, idx, out);
    EmitPrisoners(snap, idx, out);
    UpdateStatsCounters();
    return out;
}

std::vector<ShadowMutation> ShadowEngine::ComputeCrimeMutations(const WorldSnapshot& snap)
{
    std::vector<ShadowMutation> out;
    if (!m_config.enabled || snap.crimes.empty())
    {
        return out;
    }
    const SnapshotIndex idx = BuildIndex(snap);
    EmitActiveCrimeMutations(snap, idx, out);
    return out;
}

void ShadowEngine::UpdateStatsCounters()
{
    m_stats.activeCriminals = static_cast<uint64_t>(m_criminals.size());
    m_stats.chopShopCount = static_cast<uint64_t>(m_chopShopLedger.size());
    m_stats.trackedIdleVehicles = static_cast<uint64_t>(m_idleVehicleDays.size());
    m_stats.totalVirtualFleet = 0;
    m_stats.tierCounts.fill(0);
    for (const auto& [idx, rec] : m_criminals)
    {
        m_stats.totalVirtualFleet += rec.virtualFleetSize;
        const int t = static_cast<int>(GetTier(rec.swissBankUsd));
        if (t >= 1 && t <= 5)
        {
            ++m_stats.tierCounts[static_cast<size_t>(t - 1)];
        }
    }
}

void ShadowEngine::PurgeRecycledSlots(
    const WorldSnapshot& snap,
    const SnapshotIndex& idx,
    std::vector<ShadowMutation>& out)
{
    std::unordered_map<uint32_t, CriminalRecord> rebound;
    rebound.reserve(m_criminals.size());
    double totalSeizedUsd = 0.0;

    auto seize25Pct = [&](const CriminalRecord& rec)
    {
        const double totalAssets =
            std::max(0.0, rec.swissBankUsd) + static_cast<double>(std::max(0.0f, rec.stashUnits)) * 35.0;
        if (totalAssets > 0.0)
        {
            totalSeizedUsd += totalAssets * 0.25;
        }
    };

    for (auto& [oldIdx, rec] : m_criminals)
    {
        const CitizenView* c = nullptr;

        // 1. Track living Citizen* handle across person_vector shifts (erase / swap-and-pop)
        if (rec.lastHandle != nullptr)
        {
            auto pIt = idx.citizenPosByPtr.find(rec.lastHandle);
            if (pIt != idx.citizenPosByPtr.end())
            {
                c = &snap.citizens[pIt->second];
            }
        }
        else
        {
            // Loaded from sidecar: try saved index first, then fallback to (nameHash, age) match
            const CitizenView* byIdx = FindCitizenByIdx(snap, idx, oldIdx);
            if (byIdx && ComputeNameHash(byIdx->nameIds) == rec.nameHash &&
                (byIdx->age + 0.1f >= rec.lastAgeYears) && ((byIdx->age - rec.lastAgeYears) <= 5.0f))
            {
                c = byIdx;
            }
            else
            {
                for (const auto& cand : snap.citizens)
                {
                    if (ComputeNameHash(cand.nameIds) == rec.nameHash &&
                        (cand.age + 0.1f >= rec.lastAgeYears) && ((cand.age - rec.lastAgeYears) <= 5.0f))
                    {
                        c = &cand;
                        break;
                    }
                }
            }
        }

        if (!c)
        {
            seize25Pct(rec);
            ++m_stats.purgedRecycledSlots;
            ++m_stats.purgedMissing;
            continue;
        }

        const uint64_t curNameHash = ComputeNameHash(c->nameIds);
        const bool sameName = (curNameHash == rec.nameHash);
        const bool plausibleAge =
            (c->age + 0.1f >= rec.lastAgeYears) && ((c->age - rec.lastAgeYears) <= 5.0f);

        if (!sameName || !plausibleAge || !c->isAdult)
        {
            seize25Pct(rec);
            if (!sameName) ++m_stats.purgedName;
            else if (!plausibleAge) ++m_stats.purgedAge;
            else ++m_stats.purgedNotAdult;
            ++m_stats.purgedRecycledSlots;
            continue;
        }

        rec.citizenIndex = c->index;
        rec.lastAgeYears = c->age;
        rec.lastHandle = c->handle;
        rebound[c->index] = rec;
    }

    if (totalSeizedUsd >= 1.0)
    {
        ShadowMutation cm{};
        cm.type = MutationType::CreditTreasuryUsd;
        cm.d1 = totalSeizedUsd;
        out.push_back(std::move(cm));
        LogDebug("Day %d: State seized $%.0f (25%% of purged criminal assets)", snap.currentDay, totalSeizedUsd);
    }

    m_criminals = std::move(rebound);
}

void ShadowEngine::EnrollCohort(int32_t currentDay, const WorldSnapshot& snap)
{
    if (m_config.initialNetworkPct <= 0.0f || snap.citizens.empty())
    {
        return;
    }

    auto computeCrisisStress = [](const CitizenView& c) -> float
    {
        const float hungerStress = (c.food < 0.55f) ? (0.55f - c.food) * 2.5f : 0.0f;
        const float happyStress = (c.happiness < 0.60f) ? (0.60f - c.happiness) * 1.5f : 0.0f;
        const float jobStress = (!c.hasJob && c.age < 60.0f) ? 0.25f : 0.0f;
        return hungerStress + happyStress + jobStress;
    };

    size_t adultCount = 0;
    double totalCrisisStress = 0.0;
    for (const auto& c : snap.citizens)
    {
        if (c.isAdult && c.hasHome)
        {
            ++adultCount;
            totalCrisisStress += static_cast<double>(computeCrisisStress(c));
        }
    }
    if (adultCount == 0)
    {
        return;
    }

    float effectivePct = m_config.initialNetworkPct;
    if (m_config.initialNetworkPct < 99.0f)
    {
        const float avgCrisis = static_cast<float>(totalCrisisStress / static_cast<double>(adultCount));
        const float crisisMultiplier = std::clamp(0.35f + avgCrisis * 2.0f, 0.35f, 2.50f);
        effectivePct = std::clamp(m_config.initialNetworkPct * crisisMultiplier, 1.0f, 50.0f);
    }

    const size_t targetCount =
        static_cast<size_t>(std::ceil(static_cast<double>(adultCount) * (effectivePct / 100.0)));
    if (m_criminals.size() >= targetCount)
    {
        return;
    }

    std::vector<std::pair<float, const CitizenView*>> candidates;
    candidates.reserve(adultCount);
    for (const auto& c : snap.citizens)
    {
        if (!c.isAdult || !c.hasHome || m_criminals.contains(c.index))
        {
            continue;
        }
        const float recruitScore =
            computeCrisisStress(c) + (1.0f - c.loyalty) * 0.8f + c.criminality * 1.5f;
        candidates.emplace_back(recruitScore, &c);
    }

    std::sort(
        candidates.begin(),
        candidates.end(),
        [](const auto& a, const auto& b) { return a.first > b.first; });

    for (const auto& [score, c] : candidates)
    {
        if (m_criminals.size() >= targetCount)
        {
            break;
        }
        if (m_stats.totalTicks > 1 && c->age < 22.0f)
        {
            if ((DeterministicMix(c->index, static_cast<uint32_t>(currentDay)) % 100u) >= 50u)
            {
                continue;
            }
        }

        CriminalRecord rec{};
        rec.citizenIndex = c->index;
        rec.lastAgeYears = c->age;
        rec.nameHash = ComputeNameHash(c->nameIds);
        rec.speedBits = c->speedBits;
        rec.lastHandle = c->handle;
        rec.lastActivityDay = currentDay;
        m_criminals[c->index] = rec;
    }
}

void ShadowEngine::EmitSkimmingAndNeeds(
    int32_t currentDay,
    const WorldSnapshot& snap,
    const SnapshotIndex& idx,
    std::vector<ShadowMutation>& out)
{
    SpatialGrid policeGrid(m_config.policeCoverageRadius);
    SpatialGrid hotelGrid(m_config.skimmingRangeM);
    SpatialGrid targetGrid(m_config.skimmingRangeM * 0.5f);

    std::vector<size_t> targetIndices;
    std::vector<float> targetRemainingTonnes(snap.buildings.size(), 0.0f);
    std::vector<uint8_t> targetPoliced(snap.buildings.size(), 0);

    for (size_t i = 0; i < snap.buildings.size(); ++i)
    {
        const BuildingView& b = snap.buildings[i];
        if ((b.typeId == BuildingTypeId::PoliceStation || b.typeId == BuildingTypeId::SecretPolice) &&
            b.workerCount > 0)
        {
            policeGrid.Insert(b.x, b.z, i);
        }
        if (b.typeId == BuildingTypeId::Hotel && b.isTouristHotelActive)
        {
            hotelGrid.Insert(b.x, b.z, i);
        }
        if (b.storedTonnes > 0.1f &&
            (b.typeId == BuildingTypeId::Shop || b.typeId == BuildingTypeId::Storage ||
             b.typeId == BuildingTypeId::Factory))
        {
            targetRemainingTonnes[i] = b.storedTonnes;
            targetIndices.push_back(i);
            targetGrid.Insert(b.x, b.z, i);
        }
    }

    // Precompute police deterrence once per eligible target (O(Buildings) instead of O(Criminals * Buildings * Police))
    for (size_t tIdx : targetIndices)
    {
        const BuildingView& tb = snap.buildings[tIdx];
        const bool policed = policeGrid.AnyWithinRadius(
            tb.x,
            tb.z,
            m_config.policeCoverageRadius,
            snap.buildings,
            [](size_t, const BuildingView&) { return true; });
        targetPoliced[tIdx] = policed ? 1 : 0;
    }

    const float directiveMult =
        (m_config.directive == static_cast<int32_t>(MinistryDirective::CorruptTolerance))
            ? 1.35f
            : ((m_config.directive == static_cast<int32_t>(MinistryDirective::AntiSmugglingTaskforce)) ? 0.55f : 1.0f);

    bool hasBigHeist = false;
    float bestHeistTonnes = 0.0f;
    float bestHeistX = 0.0f;
    float bestHeistZ = 0.0f;
    bool bestHeistCamo = false;

    for (auto& [citIdx, rec] : m_criminals)
    {
        const CitizenView* cit = FindCitizenByIdx(snap, idx, citIdx);
        if (!cit || cit->inPrison)
        {
            continue;
        }

        const CriminalTier tier = GetTier(rec.swissBankUsd);

        // When life is good (well-fed, happy, employed, loyal), casual Tier 1-2 pilferers lay low;
        // only hardened criminals (Tier 3+) and ideological outcasts (loyalty < 45%) stay active.
        const bool lifeIsGood =
            (cit->food >= 0.75f && cit->happiness >= 0.75f && cit->health >= 0.75f && cit->hasJob);
        if (lifeIsGood && tier < CriminalTier::LogisticsFence && cit->loyalty >= 0.45f)
        {
            continue;
        }

        // Tier 5 Kingpins reinvest excess Swiss USD into a virtual smuggling fleet so operations snowball
        if (tier == CriminalTier::SmugglerKingpin && rec.virtualFleetSize < kMaxVirtualFleetPerKingpin)
        {
            const double reserveThreshold = 15500.0 + static_cast<double>(rec.virtualFleetSize) * 1500.0;
            const double truckCost = 500.0 + static_cast<double>(rec.virtualFleetSize) * 250.0;
            if (rec.swissBankUsd >= reserveThreshold && (rec.swissBankUsd - truckCost) >= 15000.0)
            {
                rec.swissBankUsd -= truckCost;
                ++rec.virtualFleetSize;
                LogDebug(
                    "Day %d: Kingpin #%u bought virtual fleet truck #%u for $%.0f (bank=$%.0f)",
                    currentDay,
                    citIdx,
                    static_cast<unsigned>(rec.virtualFleetSize),
                    truckCost,
                    rec.swissBankUsd);
            }
        }

        const BuildingView* homeBld = nullptr;
        if (cit->homeBuilding != nullptr)
        {
            auto hIt = idx.buildingPosByPtr.find(cit->homeBuilding);
            if (hIt != idx.buildingPosByPtr.end())
            {
                homeBld = &snap.buildings[hIt->second];
            }
        }

        if (homeBld != nullptr && !targetIndices.empty())
        {
            const float carRange = cit->hasPersonalCar ? (m_config.skimmingRangeM * 2.5f) : m_config.skimmingRangeM;
            const float effectiveRange = carRange + static_cast<float>(rec.virtualFleetSize) * 1500.0f;
            size_t chosenTargetIdx = SIZE_MAX;
            targetGrid.AnyWithinRadius(
                homeBld->x,
                homeBld->z,
                effectiveRange,
                snap.buildings,
                [&](size_t bIdx, const BuildingView& t)
                {
                    if (targetRemainingTonnes[bIdx] <= 0.1f)
                    {
                        return false;
                    }
                    if (t.typeId == BuildingTypeId::Factory && tier < CriminalTier::LogisticsFence)
                    {
                        return false;
                    }
                    chosenTargetIdx = bIdx;
                    return true;
                });

            if (chosenTargetIdx != SIZE_MAX)
            {
                const BuildingView& target = snap.buildings[chosenTargetIdx];
                const bool policed = (targetPoliced[chosenTargetIdx] != 0);
                const float policeMult =
                    policed ? ((m_config.directive == static_cast<int32_t>(MinistryDirective::AntiSmugglingTaskforce))
                                   ? 0.15f
                                   : 0.25f)
                            : 1.0f;

                const float tierScale = 0.5f + 0.5f * static_cast<float>(static_cast<int32_t>(tier));
                const float fleetScale = 1.0f + 1.0f * static_cast<float>(rec.virtualFleetSize);
                const float maxStockCap =
                    (rec.virtualFleetSize > 0)
                        ? std::min(0.60f, 0.15f + 0.05f * static_cast<float>(rec.virtualFleetSize))
                        : 0.10f;
                const float skimmedTonnes =
                    std::min(targetRemainingTonnes[chosenTargetIdx] * maxStockCap,
                             (m_config.skimmingRatePct / 100.0f) * tierScale * fleetScale * directiveMult *
                                 policeMult * 10.0f);

                if (skimmedTonnes > 0.01f)
                {
                    targetRemainingTonnes[chosenTargetIdx] -= skimmedTonnes;

                    ShadowMutation dm{};
                    dm.type = MutationType::DeductBuildingGoods;
                    dm.targetHandle = target.handle;
                    dm.f1 = skimmedTonnes;
                    out.push_back(std::move(dm));

                    rec.stashUnits += skimmedTonnes * 2.0f;
                    double usdEarned = static_cast<double>(skimmedTonnes) * (80.0 + 40.0 * static_cast<int>(tier));

                    bool hotelLaunderBonus = false;
                    if (tier >= CriminalTier::LogisticsFence)
                    {
                        hotelLaunderBonus = hotelGrid.AnyWithinRadius(
                            homeBld->x,
                            homeBld->z,
                            m_config.skimmingRangeM,
                            snap.buildings,
                            [](size_t, const BuildingView&) { return true; });
                    }
                    if (hotelLaunderBonus || (tier >= CriminalTier::LogisticsFence && cit->hasWesternTies))
                    {
                        usdEarned *= 1.25;
                    }

                    rec.swissBankUsd += usdEarned;
                    m_stats.totalSkimmedUsd += usdEarned;
                    rec.lastActivityDay = currentDay;

                    if (rec.virtualFleetSize > 0 && skimmedTonnes >= 3.5f &&
                        (currentDay - m_lastHeistAlertDay) >= 30 && skimmedTonnes > bestHeistTonnes)
                    {
                        hasBigHeist = true;
                        bestHeistTonnes = skimmedTonnes;
                        bestHeistX = target.x;
                        bestHeistZ = target.z;
                        bestHeistCamo = (rec.sanitationCamoTrucks > 0);
                    }

                    const uint32_t roll = DeterministicMix(citIdx, static_cast<uint32_t>(currentDay)) % 100u;
                    const uint32_t fleetHeat = static_cast<uint32_t>(rec.virtualFleetSize);
                    const uint32_t camoReduction =
                        std::min<uint32_t>(fleetHeat + 4u, static_cast<uint32_t>(rec.sanitationCamoTrucks) * 2u);
                    const uint32_t rawHeat = (policed ? 12u : 4u) + fleetHeat;
                    const uint32_t crimeChance =
                        (rawHeat > camoReduction + 1u) ? (rawHeat - camoReduction) : 1u;
                    if (roll < crimeChance)
                    {
                        ShadowMutation cm{};
                        cm.type = MutationType::RegisterCrimeEvent;
                        cm.targetHandle = cit->handle;
                        cm.secondaryHandle = target.handle;
                        cm.citizenIndex = cit->index;
                        cm.citizenNameHash = rec.nameHash;
                        cm.i1 = (tier >= CriminalTier::SyndicateLieutenant) ? 5
                                : ((tier >= CriminalTier::Speculator) ? 4 : 3);
                        out.push_back(std::move(cm));
                    }
                }
            }
        }

        if (rec.stashUnits >= 1.0f)
        {
            rec.stashUnits -= 1.0f;
            ShadowMutation em{};
            em.type = MutationType::EnrichCitizen;
            em.targetHandle = cit->handle;
            em.citizenIndex = cit->index;
            em.citizenNameHash = rec.nameHash;
            em.f1 = 0.03f;
            em.f2 = 0.01f;
            em.f3 = 0.0f;
            em.b1 = true;
            out.push_back(std::move(em));
        }

        // Fence excess stockpiled goods above 5 units so stashes stay realistic and feed USD liquidity
        if (rec.stashUnits > 5.0f)
        {
            const float excess = rec.stashUnits - 5.0f;
            const float fenced = std::min(excess, std::max(1.0f, excess * 0.25f));
            rec.stashUnits -= fenced;
            double fenceUsd = static_cast<double>(fenced) * 35.0;
            if (tier >= CriminalTier::LogisticsFence && cit->hasWesternTies)
            {
                fenceUsd *= 1.25;
            }
            rec.swissBankUsd += fenceUsd;
            m_stats.totalSkimmedUsd += fenceUsd;
        }
    }

    if (hasBigHeist)
    {
        m_lastHeistAlertDay = currentDay;
        ShadowMutation am{};
        am.type = MutationType::PushHudAlert;
        am.title = L"Major Smuggling Heist";
        am.body = bestHeistCamo
                      ? L"A syndicate fleet disguised as municipal sanitation raided a major facility."
                      : L"An organized smuggling fleet raided a major storage or border facility.";
        am.f1 = bestHeistX;
        am.f2 = bestHeistZ;
        am.i1 = 2;
        out.push_back(std::move(am));
    }
}

void ShadowEngine::EmitIdleVehicles(
    const WorldSnapshot& snap,
    const SnapshotIndex& idx,
    std::vector<ShadowMutation>& out)
{
    std::unordered_map<uint32_t, int32_t> nextIdleDays;
    nextIdleDays.reserve(snap.vehicles.size() / 4 + 16);
    std::vector<const VehicleView*> eligibleVehicles;

    for (const auto& v : snap.vehicles)
    {
        if (!IsVehicleSafeForChopShop(v))
        {
            continue;
        }
        auto prevIt = m_idleVehicleDays.find(v.index);
        const int32_t prev = (prevIt != m_idleVehicleDays.end()) ? prevIt->second : 0;
        const int32_t days = prev + m_config.rolloverIntervalDays;
        nextIdleDays[v.index] = days;
        if (days >= m_config.minVehicleIdleDays && v.wearRatio < 0.99f)
        {
            eligibleVehicles.push_back(&v);
        }
    }
    m_idleVehicleDays = std::move(nextIdleDays);

    if (eligibleVehicles.empty())
    {
        return;
    }

    size_t goodCondCount = 0;
    float minWear = 1.0f;
    float maxWear = 0.0f;
    for (const auto* ev : eligibleVehicles)
    {
        if (ev->wearRatio < 0.33f)
        {
            ++goodCondCount;
        }
        minWear = std::min(minWear, ev->wearRatio);
        maxWear = std::max(maxWear, ev->wearRatio);
    }
    LogDebug(
        "Day %d: IdleVeh tracked=%zu eligible=%zu (<33%% wear=%zu, wearRange=%.2f..%.2f)",
        snap.currentDay,
        m_idleVehicleDays.size(),
        eligibleVehicles.size(),
        goodCondCount,
        minWear,
        maxWear);

    std::vector<uint8_t> consumed(eligibleVehicles.size(), 0);
    size_t consumedCount = 0;
    for (auto& [citIdx, rec] : m_criminals)
    {
        if (consumedCount >= eligibleVehicles.size())
        {
            break;
        }
        const CitizenView* cit = FindCitizenByIdx(snap, idx, citIdx);
        if (!cit || cit->inPrison)
        {
            continue;
        }
        const CriminalTier tier = GetTier(rec.swissBankUsd);
        if (tier < CriminalTier::LogisticsFence)
        {
            continue;
        }
        if ((DeterministicMix(citIdx, static_cast<uint32_t>(snap.currentDay) ^ 0xA5A5u) % 5u) != 0u)
        {
            continue;
        }

        auto emitVehicleAlert = [&](const VehicleView* v, const wchar_t* title, const wchar_t* body)
        {
            float alertX = 0.0f;
            float alertZ = 0.0f;
            if (v && v->parkedBuilding != nullptr)
            {
                auto bIt = idx.buildingPosByPtr.find(v->parkedBuilding);
                if (bIt != idx.buildingPosByPtr.end())
                {
                    alertX = snap.buildings[bIt->second].x;
                    alertZ = snap.buildings[bIt->second].z;
                }
            }
            ShadowMutation am{};
            am.type = MutationType::PushHudAlert;
            am.title = title;
            am.body = body;
            am.f1 = alertX;
            am.f2 = alertZ;
            am.i1 = 2;
            out.push_back(std::move(am));
        };

        const bool isStripOnly = (tier == CriminalTier::LogisticsFence);
        size_t chosenVehIdx = SIZE_MAX;
        for (size_t i = 0; i < eligibleVehicles.size(); ++i)
        {
            if (consumed[i])
            {
                continue;
            }
            if (isStripOnly && eligibleVehicles[i]->wearRatio >= 0.33f)
            {
                continue;
            }
            chosenVehIdx = i;
            break;
        }
        if (chosenVehIdx == SIZE_MAX)
        {
            continue;
        }
        consumed[chosenVehIdx] = 1;
        ++consumedCount;
        const VehicleView* targetVeh = eligibleVehicles[chosenVehIdx];
        if (isStripOnly)
        {
            const uint32_t stripLevel =
                DeterministicMix(citIdx, static_cast<uint32_t>(snap.currentDay) ^ targetVeh->index) % 3u;
            const float targetWearRatio = (stripLevel == 0u) ? 0.50f : ((stripLevel == 1u) ? 0.75f : 1.0f);
            const double stripShare = (stripLevel == 0u) ? 0.40 : ((stripLevel == 1u) ? 0.65 : 0.90);

            ShadowMutation sm{};
            sm.type = MutationType::StripVehicleToZeroCondition;
            sm.targetHandle = targetVeh->handle;
            sm.f1 = targetWearRatio;
            out.push_back(std::move(sm));

            const double scrapPrice = std::max(10.0, static_cast<double>(snap.scrapMetalUsdPerTonne));
            const double vehWeight = std::clamp(static_cast<double>(targetVeh->weightTonnes), 0.5, 250.0);
            const double partsUsd = std::max(50.0, scrapPrice * vehWeight * stripShare);
            rec.swissBankUsd += partsUsd;
            m_stats.totalSkimmedUsd += partsUsd;
            ++m_stats.totalVehiclesStripped;
            LogDebug(
                "Day %d: Fence #%u stripped veh #%u (bldType=%d, weight=%.1ft, scrap=$%.0f/t, prevWear=%.0f%% -> targetWear=%.0f%%) for $%.0f (bank=$%.0f)",
                snap.currentDay,
                citIdx,
                targetVeh->index,
                targetVeh->parkedBuildingTypeId,
                vehWeight,
                scrapPrice,
                targetVeh->wearRatio * 100.0f,
                targetWearRatio * 100.0f,
                partsUsd,
                rec.swissBankUsd);

            const wchar_t* stripBody =
                (stripLevel == 0u)
                    ? L"An idle vehicle had parts stripped\n(50% wear and tear)."
                    : ((stripLevel == 1u)
                           ? L"An idle vehicle was heavily stripped\n(75% wear and tear)."
                           : L"An idle vehicle was gutted for parts\n(100% wear and tear).");
            emitVehicleAlert(targetVeh, L"Vehicle Stripped", stripBody);

            ShadowMutation cm{};
            cm.type = MutationType::RegisterCrimeEvent;
            cm.targetHandle = cit->handle;
            cm.secondaryHandle = targetVeh->parkedBuilding;
            cm.i1 = 4;
            out.push_back(std::move(cm));
        }
        else
        {
            // Attempt whole uncredited destruction (ApplyMutations strips to 0% if fallback needed)
            ShadowMutation dm{};
            dm.type = MutationType::DestroyVehicleUncredited;
            dm.targetHandle = targetVeh->handle;
            dm.b1 = true;
            out.push_back(std::move(dm));

            bool convertedToFleet = false;
            if (targetVeh->canBePersonalCar)
            {
                ChopShopEntry entry{};
                entry.vehicleTypeId = targetVeh->typeId;
                entry.conditionWear = targetVeh->wearRatio;
                entry.usdValue = std::max(400, targetVeh->costUsd);
                entry.sellerCitizenIndex = citIdx;
                m_chopShopLedger.push_back(entry);
            }
            else
            {
                const uint16_t fleetCap =
                    (tier == CriminalTier::SmugglerKingpin) ? kMaxVirtualFleetPerKingpin : 3u;
                const bool isRoadTransportUtility =
                    (targetVeh->parkedBuildingTypeId == BuildingTypeId::RoadDepot ||
                     targetVeh->parkedBuildingTypeId == BuildingTypeId::TechnicalOffice ||
                     targetVeh->parkedBuildingTypeId == BuildingTypeId::ConstructionOffice ||
                     targetVeh->parkedBuildingTypeId == BuildingTypeId::Scrapyard ||
                     targetVeh->parkedBuildingTypeId == BuildingTypeId::Factory ||
                     targetVeh->parkedBuildingTypeId == BuildingTypeId::Storage);
                if (isRoadTransportUtility && rec.virtualFleetSize < fleetCap)
                {
                    ++rec.virtualFleetSize;
                    convertedToFleet = true;
                    if (targetVeh->parkedBuildingTypeId == BuildingTypeId::TechnicalOffice &&
                        rec.sanitationCamoTrucks < 255u)
                    {
                        ++rec.sanitationCamoTrucks;
                    }
                    LogDebug(
                        "Day %d: #%u hijacked veh #%u (bldType=%d) -> virtual fleet=%u (camo=%u)",
                        snap.currentDay,
                        citIdx,
                        targetVeh->index,
                        targetVeh->parkedBuildingTypeId,
                        static_cast<unsigned>(rec.virtualFleetSize),
                        static_cast<unsigned>(rec.sanitationCamoTrucks));
                }
                else
                {
                    // Virtually export stolen special/rail/surplus machinery at condition-scaled stolen discount
                    const float conditionFactor = std::clamp(1.0f - targetVeh->wearRatio, 0.10f, 1.0f);
                    const double exportUsd =
                        std::max(100.0, static_cast<double>(targetVeh->costUsd) * 0.30 *
                                            static_cast<double>(conditionFactor));
                    rec.swissBankUsd += exportUsd;
                    m_stats.totalSkimmedUsd += exportUsd;
                    LogDebug(
                        "Day %d: #%u exported stolen veh #%u (bldType=%d, wear=%.2f) for $%.0f (bank=$%.0f)",
                        snap.currentDay,
                        citIdx,
                        targetVeh->index,
                        targetVeh->parkedBuildingTypeId,
                        targetVeh->wearRatio,
                        exportUsd,
                        rec.swissBankUsd);
                }
            }
            ++m_stats.totalVehiclesStolen;

            emitVehicleAlert(
                targetVeh,
                L"Vehicle Stolen",
                targetVeh->canBePersonalCar
                    ? L"An idle vehicle was stolen by the underground syndicate for chop-shop fencing."
                    : (convertedToFleet
                           ? L"An idle vehicle was hijacked and absorbed into a syndicate smuggling fleet."
                           : L"An idle vehicle was stolen and smuggled across the border."));

            ShadowMutation cm{};
            cm.type = MutationType::RegisterCrimeEvent;
            cm.targetHandle = cit->handle;
            cm.secondaryHandle = targetVeh->parkedBuilding;
            cm.i1 = 5;
            out.push_back(std::move(cm));
        }
    }
}

void ShadowEngine::EmitCarTrafficking(
    const WorldSnapshot& snap,
    const SnapshotIndex& idx,
    std::vector<ShadowMutation>& out)
{
    if ((snap.currentDay - m_lastGlobalCarBuyDay) < 5)
    {
        return;
    }

    const CitizenView* corruptOfficial = nullptr;
    for (const auto& c : snap.citizens)
    {
        if (c.isAdult && !c.inPrison && c.loyalty < 0.50f && IsBureaucratWorkplace(c.workBuildingTypeId))
        {
            corruptOfficial = &c;
            break;
        }
    }

    std::vector<const VehicleTypeView*> westernLuxuryCars;
    std::vector<const VehicleTypeView*> greyMarketCars;
    for (const auto& vt : snap.vehicleTypes)
    {
        if (vt.isRoadPersonalCar && vt.costUsd >= 500)
        {
            greyMarketCars.push_back(&vt);
            if (vt.isWesternOrigin && vt.costUsd >= 1500)
            {
                westernLuxuryCars.push_back(&vt);
            }
        }
    }

    // Pre-filter parking lots with an open slot once (O(Buildings)) instead of per-criminal
    std::vector<const BuildingView*> freeParkingLots;
    for (const auto& b : snap.buildings)
    {
        if (b.typeId == BuildingTypeId::Parking && b.hasFreeParkingSlot)
        {
            freeParkingLots.push_back(&b);
        }
    }

    // Criminals circumvent parking lot loyalty/worker/education limiters: any nearby Parking Lot
    // with a physically open slot within 450m of home qualifies.
    auto findAccessibleParking = [&](const CitizenView& buyer) -> void*
    {
        if (buyer.hasFreeParkingAtHome && buyer.homeBuilding != nullptr)
        {
            return buyer.homeBuilding;
        }
        if (!buyer.homeBuilding || freeParkingLots.empty())
        {
            return nullptr;
        }
        auto hIt = idx.buildingPosByPtr.find(buyer.homeBuilding);
        if (hIt == idx.buildingPosByPtr.end())
        {
            return nullptr;
        }
        const BuildingView& home = snap.buildings[hIt->second];
        constexpr float kMaxWalkSq = 450.0f * 450.0f;
        for (const BuildingView* b : freeParkingLots)
        {
            if (DistSq2D(home.x, home.z, b->x, b->z) <= kMaxWalkSq)
            {
                return b->handle;
            }
        }
        return nullptr;
    };

    auto pickCarForBuyer = [](const std::vector<const VehicleTypeView*>& pool,
                              uint32_t citIdx,
                              int32_t day,
                              double maxAffordablePrice) -> const VehicleTypeView*
    {
        if (pool.empty())
        {
            return nullptr;
        }
        const size_t start = static_cast<size_t>(
            DeterministicMix(citIdx, static_cast<uint32_t>(day) ^ 0x434152u) % pool.size());
        for (size_t offset = 0; offset < pool.size(); ++offset)
        {
            const VehicleTypeView* cand = pool[(start + offset) % pool.size()];
            if (static_cast<double>(cand->costUsd) <= maxAffordablePrice)
            {
                return cand;
            }
        }
        return nullptr;
    };

    int32_t carsPurchasedToday = 0;

    // 1. Kingpin personal Western imports (at 1.5x reserve, exact player USD price; max 1 car/day)
    if (!westernLuxuryCars.empty())
    {
        for (auto& [citIdx, rec] : m_criminals)
        {
            if (carsPurchasedToday >= 1)
            {
                break;
            }
            if (GetTier(rec.swissBankUsd) < CriminalTier::SmugglerKingpin)
            {
                continue;
            }
            const CitizenView* buyer = FindCitizenByIdx(snap, idx, citIdx);
            if (!buyer || buyer->inPrison || buyer->hasPersonalCar)
            {
                continue;
            }
            auto cdIt = m_lastCarPurchaseDay.find(citIdx);
            if (cdIt != m_lastCarPurchaseDay.end() && (snap.currentDay - cdIt->second) < 30)
            {
                continue;
            }
            void* parkingBld = findAccessibleParking(*buyer);
            if (!parkingBld)
            {
                continue;
            }
            const VehicleTypeView* chosenCar =
                pickCarForBuyer(westernLuxuryCars, citIdx, snap.currentDay, rec.swissBankUsd / 1.5);
            if (chosenCar != nullptr)
            {
                const double price = static_cast<double>(chosenCar->costUsd);
                ShadowMutation sp{};
                sp.type = MutationType::SpawnPersonalCar;
                sp.targetHandle = buyer->handle;
                sp.secondaryHandle = parkingBld;
                sp.i1 = chosenCar->typeId;
                sp.f1 = 0.0f;
                out.push_back(std::move(sp));
                rec.swissBankUsd -= price;
                ++m_stats.totalCarsFenced;
                ++carsPurchasedToday;
                m_lastGlobalCarBuyDay = snap.currentDay;
                m_lastCarPurchaseDay[citIdx] = snap.currentDay;
                LogDebug(
                    "Day %d: Kingpin #%u imported Western luxury car (type=%d) for $%.0f",
                    snap.currentDay,
                    citIdx,
                    chosenCar->typeId,
                    price);
            }
        }
    }

    if (corruptOfficial == nullptr)
    {
        return;
    }

    // 2. Chop-shop ledger sales or grey-market personal car purchases via corrupt bureaucrat
    for (auto& [citIdx, rec] : m_criminals)
    {
        if (carsPurchasedToday >= 1)
        {
            break;
        }
        const CriminalTier tier = GetTier(rec.swissBankUsd);
        if (tier < CriminalTier::Speculator || tier > CriminalTier::SyndicateLieutenant)
        {
            continue;
        }
        const CitizenView* buyer = FindCitizenByIdx(snap, idx, citIdx);
        if (!buyer || buyer->inPrison || buyer->hasPersonalCar)
        {
            continue;
        }
        auto cdIt = m_lastCarPurchaseDay.find(citIdx);
        if (cdIt != m_lastCarPurchaseDay.end() && (snap.currentDay - cdIt->second) < 30)
        {
            continue;
        }
        void* parkingBld = findAccessibleParking(*buyer);
        if (!parkingBld)
        {
            continue;
        }

        if (!m_chopShopLedger.empty())
        {
            const ChopShopEntry entry = m_chopShopLedger.back();
            const double fencePrice = std::max(100.0, static_cast<double>(entry.usdValue) * 0.45);
            const double totalCost = fencePrice + static_cast<double>(m_config.forgedPaperFeeUsd);
            if (rec.swissBankUsd >= totalCost)
            {
                ShadowMutation sp{};
                sp.type = MutationType::SpawnPersonalCar;
                sp.targetHandle = buyer->handle;
                sp.secondaryHandle = parkingBld;
                sp.i1 = entry.vehicleTypeId;
                sp.f1 = entry.conditionWear;
                out.push_back(std::move(sp));

                ShadowMutation em{};
                em.type = MutationType::EnrichCitizen;
                em.targetHandle = corruptOfficial->handle;
                em.f1 = 0.03f;
                em.f2 = 0.0f;
                em.f3 = -0.01f;
                em.b1 = true;
                out.push_back(std::move(em));

                rec.swissBankUsd -= totalCost;
                if (m_criminals.contains(entry.sellerCitizenIndex))
                {
                    m_criminals[entry.sellerCitizenIndex].swissBankUsd += fencePrice;
                }
                m_chopShopLedger.pop_back();
                ++m_stats.totalCarsFenced;
                ++carsPurchasedToday;
                m_lastGlobalCarBuyDay = snap.currentDay;
                m_lastCarPurchaseDay[citIdx] = snap.currentDay;
                LogDebug(
                    "Day %d: #%u bought fenced car (type=%d) via corrupt official for $%.0f",
                    snap.currentDay,
                    citIdx,
                    entry.vehicleTypeId,
                    totalCost);
            }
        }
        else if (!greyMarketCars.empty() && tier >= CriminalTier::LogisticsFence)
        {
            const double maxCarBudget = (rec.swissBankUsd / 1.5) - static_cast<double>(m_config.forgedPaperFeeUsd);
            const VehicleTypeView* chosenCar =
                pickCarForBuyer(greyMarketCars, citIdx, snap.currentDay, maxCarBudget);
            if (chosenCar != nullptr)
            {
                const double carPrice = static_cast<double>(chosenCar->costUsd);
                const double totalCost = carPrice + static_cast<double>(m_config.forgedPaperFeeUsd);
                ShadowMutation sp{};
                sp.type = MutationType::SpawnPersonalCar;
                sp.targetHandle = buyer->handle;
                sp.secondaryHandle = parkingBld;
                sp.i1 = chosenCar->typeId;
                sp.f1 = 0.15f;
                out.push_back(std::move(sp));

                ShadowMutation em{};
                em.type = MutationType::EnrichCitizen;
                em.targetHandle = corruptOfficial->handle;
                em.f1 = 0.03f;
                em.f2 = 0.0f;
                em.f3 = -0.01f;
                em.b1 = true;
                out.push_back(std::move(em));

                rec.swissBankUsd -= totalCost;
                ++m_stats.totalCarsFenced;
                ++carsPurchasedToday;
                m_lastGlobalCarBuyDay = snap.currentDay;
                m_lastCarPurchaseDay[citIdx] = snap.currentDay;
                LogDebug(
                    "Day %d: #%u bought grey-market car (type=%d) via corrupt official for $%.0f",
                    snap.currentDay,
                    citIdx,
                    chosenCar->typeId,
                    totalCost);
            }
        }
    }
}

void ShadowEngine::EmitActiveCrimeMutations(
    const WorldSnapshot& snap,
    const SnapshotIndex& idx,
    std::vector<ShadowMutation>& out)
{
    if (snap.crimes.empty())
    {
        return;
    }

    const float leverageThreshold = m_config.bribeLeverageProgressPct / 100.0f;
    float loyaltyThreshold = m_config.bribeLoyaltyThreshold / 100.0f;
    if (m_config.directive == static_cast<int32_t>(MinistryDirective::AntiSmugglingTaskforce))
    {
        loyaltyThreshold *= 0.6f;
    }
    else if (m_config.directive == static_cast<int32_t>(MinistryDirective::CorruptTolerance))
    {
        loyaltyThreshold = std::min(0.85f, loyaltyThreshold * 1.25f);
    }

    // Build small map from police station / courthouse / secret police -> one disloyal official ONCE
    std::unordered_map<void*, const CitizenView*> corruptOfficerByStation;
    for (const auto& c : snap.citizens)
    {
        const bool isLawWorkplace =
            (c.workBuildingTypeId == BuildingTypeId::PoliceStation ||
             c.workBuildingTypeId == BuildingTypeId::CourtHouse ||
             c.workBuildingTypeId == BuildingTypeId::SecretPolice);
        if (c.workBuilding != nullptr && isLawWorkplace &&
            c.loyalty < loyaltyThreshold && !corruptOfficerByStation.contains(c.workBuilding))
        {
            corruptOfficerByStation[c.workBuilding] = &c;
        }
    }

    for (const auto& cr : snap.crimes)
    {
        if (cr.investigationProgress < leverageThreshold)
        {
            continue;
        }
        auto sIt = idx.citizenPosByPtr.find(cr.suspectCitizen);
        if (sIt == idx.citizenPosByPtr.end())
        {
            continue;
        }
        const CitizenView& suspect = snap.citizens[sIt->second];
        auto recIt = m_criminals.find(suspect.index);
        if (recIt == m_criminals.end() || recIt->second.swissBankUsd <= 0.0)
        {
            continue;
        }

        auto bIt = idx.buildingPosByPtr.find(cr.policeOrCourtBuilding);
        if (bIt == idx.buildingPosByPtr.end())
        {
            continue;
        }
        const BuildingView& station = snap.buildings[bIt->second];
        if (station.workerCount <= 0)
        {
            continue;
        }

        auto offIt = corruptOfficerByStation.find(station.handle);
        if (offIt == corruptOfficerByStation.end())
        {
            continue;
        }

        const double bribeCost = static_cast<double>(BribeCostForSeverity(cr.severity));
        if (recIt->second.swissBankUsd >= bribeCost)
        {
            ShadowMutation dm{};
            dm.type = MutationType::DismissCrimeCase;
            dm.targetHandle = cr.handle;
            out.push_back(std::move(dm));

            ShadowMutation em{};
            em.type = MutationType::EnrichCitizen;
            em.targetHandle = offIt->second->handle;
            em.f1 = 0.03f;
            em.f2 = 0.0f;
            em.f3 = -0.015f;
            em.b1 = true;
            out.push_back(std::move(em));

            recIt->second.swissBankUsd -= bribeCost;
            m_stats.totalBribesUsd += bribeCost;
            LogDebug(
                "Day %d: #%u bribed officer for $%.0f (sev=%d, bank=$%.0f)",
                snap.currentDay,
                suspect.index,
                bribeCost,
                cr.severity,
                recIt->second.swissBankUsd);
        }
    }
}

void ShadowEngine::EmitPrisoners(
    const WorldSnapshot& snap,
    const SnapshotIndex& idx,
    std::vector<ShadowMutation>& out)
{
    const float jailbreakLoyaltyMax = m_config.jailbreakLoyaltyThreshold / 100.0f;
    std::unordered_map<void*, int32_t> totalGuardsByPrison;
    std::unordered_map<void*, int32_t> disloyalGuardsByPrison;
    for (const auto& c : snap.citizens)
    {
        if (c.workBuilding != nullptr && c.workBuildingTypeId == BuildingTypeId::Prison)
        {
            ++totalGuardsByPrison[c.workBuilding];
            if (c.loyalty < jailbreakLoyaltyMax)
            {
                ++disloyalGuardsByPrison[c.workBuilding];
            }
        }
    }

    const BuildingView* bribablePrison = nullptr;
    for (const auto& b : snap.buildings)
    {
        if (b.typeId == BuildingTypeId::Prison && b.workerCount > 0)
        {
            const int32_t seenGuards = totalGuardsByPrison[b.handle];
            if (seenGuards > 0)
            {
                const int32_t requiredDisloyal = std::min<int32_t>(3, seenGuards);
                if (disloyalGuardsByPrison[b.handle] >= requiredDisloyal)
                {
                    bribablePrison = &b;
                    break;
                }
            }
            else if (b.avgWorkerLoyalty < jailbreakLoyaltyMax)
            {
                bribablePrison = &b;
                break;
            }
        }
    }

    for (auto& [citIdx, rec] : m_criminals)
    {
        const CitizenView* cit = FindCitizenByIdx(snap, idx, citIdx);
        if (!cit)
        {
            continue;
        }

        if (cit->inPrison && !rec.wasInPrison)
        {
            rec.stashUnits = 0.0f;
            rec.swissBankUsd *= 0.5;
            rec.virtualFleetSize = static_cast<uint16_t>(rec.virtualFleetSize / 2u);
            if (rec.sanitationCamoTrucks > rec.virtualFleetSize)
            {
                rec.sanitationCamoTrucks = static_cast<uint8_t>(rec.virtualFleetSize);
            }
            if (cit->hasPersonalCar)
            {
                ShadowMutation im{};
                im.type = MutationType::ImpoundPersonalCar;
                im.targetHandle = cit->handle;
                out.push_back(std::move(im));
            }
            rec.wasInPrison = true;
            LogDebug(
                "Day %d: #%u imprisoned -> forfeited 50%% bank (now $%.0f), fleet=%u",
                snap.currentDay,
                citIdx,
                rec.swissBankUsd,
                static_cast<unsigned>(rec.virtualFleetSize));
        }
        else if (!cit->inPrison)
        {
            rec.wasInPrison = false;
        }

        if (cit->inPrison && GetTier(rec.swissBankUsd) == CriminalTier::SmugglerKingpin &&
            rec.swissBankUsd >= static_cast<double>(m_config.jailbreakCostUsd) && bribablePrison != nullptr)
        {
            ShadowMutation rm{};
            rm.type = MutationType::ReleasePrisoner;
            rm.targetHandle = cit->handle;
            out.push_back(std::move(rm));

            ShadowMutation am{};
            am.type = MutationType::PushHudAlert;
            am.title = L"Prison Jailbreak!";
            am.body = L"A smuggler kingpin bribed corrupt prison guards and escaped custody.";
            am.f1 = bribablePrison->x;
            am.f2 = bribablePrison->z;
            am.i1 = 1;
            out.push_back(std::move(am));

            rec.swissBankUsd -= static_cast<double>(m_config.jailbreakCostUsd);
            rec.wasInPrison = false;
            ++m_stats.totalJailbreaks;
        }
    }
}

} // namespace ShadowEconomy
