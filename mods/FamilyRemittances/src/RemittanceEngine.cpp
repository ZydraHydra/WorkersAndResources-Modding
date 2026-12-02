// ============================================================================
// RemittanceEngine.cpp — Westpaket simulation state, policy rules & sidecar I/O
// ============================================================================

#include "RemittanceEngine.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <string>
#include <unordered_set>

#include "mini/ini.h"
#include "wrsr/logger.hpp"

namespace westpaket {

namespace {

constexpr uint32_t kSidecarMagic   = 0x4B415057u; // "WPAK"
constexpr uint32_t kSidecarVersion = 2u;
constexpr uint32_t kMaxSidecarEntries = 2000000u;
constexpr float    kWesternEastPremium = 1.35f; // +35% Western-origin scarcity premium in Eastern market

constexpr int32_t kMonthDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

// Pure-SEH helper: read calendar date (dayOfYear, year) safely without C++ objects.
bool sehReadDate(const EngineBindings& b, int32_t& outDayOfYear, int32_t& outYear) noexcept
{
    if (!b.gameObj) {
        return false;
    }
    __try {
        const int32_t d = *reinterpret_cast<const volatile int32_t*>(b.gameObj + b.offDayOfYear);
        const int32_t y = *reinterpret_cast<const volatile int32_t*>(b.gameObj + b.offYear);
        if (d < 0 || d >= 366 || y < 1800 || y > 3000) {
            return false;
        }
        outDayOfYear = d;
        outYear      = y;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Pure-SEH helper: read Person** vector range safely.
bool sehReadPersonRange(const EngineBindings& b, uintptr_t*& outBegin, uintptr_t*& outEnd) noexcept
{
    if (!b.personVecBeginPtr || !b.personVecEndPtr) {
        return false;
    }
    __try {
        uintptr_t* beg = *reinterpret_cast<uintptr_t* const*>(b.personVecBeginPtr);
        uintptr_t* end = *reinterpret_cast<uintptr_t* const*>(b.personVecEndPtr);
        if (!beg || !end || end < beg) {
            return false;
        }
        const ptrdiff_t count = end - beg;
        if (count < 0 || count > 2000000) {
            return false;
        }
        outBegin = beg;
        outEnd   = end;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

struct PersonSnapshot {
    uint32_t speedBits{0};
    uintptr_t buildingPtr{0};
    float    happiness{0.0f};
    float    health{0.0f};
    float    loyalty{0.0f};
    bool     isCitizen{false};
};

bool sehReadPersonSnapshot(uint8_t* person, const EngineBindings& b, PersonSnapshot& out) noexcept
{
    if (!person) {
        return false;
    }
    __try {
        const int32_t personType     = *reinterpret_cast<const int32_t*>(person + b.offPersonType);
        const uint8_t serviceSuppress = *reinterpret_cast<const uint8_t*>(person + b.offPersonServiceSuppress);
        if (personType != 0 || serviceSuppress != 0) {
            out.isCitizen = false;
            return true;
        }
        out.isCitizen   = true;
        out.speedBits   = *reinterpret_cast<const uint32_t*>(person + b.offPersonSpeedMult);
        out.buildingPtr = *reinterpret_cast<const uintptr_t*>(person + b.offPersonBuilding);
        const float* st = reinterpret_cast<const float*>(person + b.offPersonStatusFloats);
        out.happiness   = st[0];
        out.health      = st[2];
        out.loyalty     = st[3];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

float clamp01(float v) noexcept
{
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

bool isParcelConsumerResource(const char* name) noexcept
{
    if (!name) return false;
    return std::strcmp(name, "food") == 0 ||
           std::strcmp(name, "meat") == 0 ||
           std::strcmp(name, "clothes") == 0 ||
           std::strcmp(name, "eletronics") == 0 ||
           std::strcmp(name, "electronics") == 0;
}

// Pure-SEH helper: apply delivered parcel effects to a single Person*.
void sehApplyDeliveredParcel(uint8_t* person,
                             const EngineBindings& b,
                             float reliefFraction,
                             float happinessDelta,
                             float healthDelta,
                             float loyaltyDelta,
                             float escapeThreshold01,
                             bool& outAtRisk) noexcept
{
    if (!person) return;
    __try {
        float* st = reinterpret_cast<float*>(person + b.offPersonStatusFloats);

        // Satisfy consumer demand buffers (food, meat, clothes, electronics)
        if (reliefFraction > 0.0f) {
            int32_t dCount = *reinterpret_cast<const int32_t*>(person + b.offPersonDemandCount);
            if (dCount > 0 && dCount <= 7) {
                uint8_t* demandsBase = person + b.offPersonDemands;
                for (int32_t i = 0; i < dCount; ++i) {
                    uint8_t* dem = demandsBase + static_cast<size_t>(i) * b.offPersonDemandStride;
                    const char* const* resPtr = reinterpret_cast<const char* const*>(dem + 0x10);
                    const char* resName = *resPtr;
                    if (resName && isParcelConsumerResource(resName)) {
                        float* wanted = reinterpret_cast<float*>(dem + 0x00);
                        if (*wanted > 0.0f) {
                            *wanted = std::max(0.0f, *wanted * (1.0f - reliefFraction));
                        }
                    }
                }
            }
            // Nudge status floats: food [1], clothes [8], electronic [9]
            const float statusNudge = reliefFraction * 0.15f;
            st[1] = clamp01(st[1] + statusNudge);
            st[8] = clamp01(st[8] + statusNudge);
            st[9] = clamp01(st[9] + statusNudge);
        }

        // Happiness, Health, Loyalty
        st[0] = clamp01(st[0] + happinessDelta);
        st[2] = clamp01(st[2] + healthDelta);
        st[3] = clamp01(st[3] + loyaltyDelta);

        // Escape risk when happiness drops below configured threshold
        if (st[0] < escapeThreshold01) {
            outAtRisk = true;
            st[3]     = clamp01(st[3] - 0.005f);
        } else {
            outAtRisk = false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        outAtRisk = false;
    }
}

// Pure-SEH helper: apply confiscation happiness penalty (-4.0%, 0 loyalty decay).
void sehApplyConfiscatedParcel(uint8_t* person,
                               const EngineBindings& b,
                               float happinessPenalty) noexcept
{
    if (!person) return;
    __try {
        float* st = reinterpret_cast<float*>(person + b.offPersonStatusFloats);
        st[0] = clamp01(st[0] - happinessPenalty);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// Pure-SEH helper: credit USD to Republic treasury and economy statistics ledger.
bool sehCreditTreasuryUsd(const EngineBindings& b, double amountUsd) noexcept
{
    if (!b.gameObj || amountUsd == 0.0) {
        return false;
    }
    __try {
        double* usd = reinterpret_cast<double*>(b.gameObj + b.offTreasuryUsd);
        *usd += amountUsd;
        if (b.offLedgerTourismUsd != 0) {
            float* ledgerUsd = reinterpret_cast<float*>(b.gameObj + b.offLedgerTourismUsd);
            *ledgerUsd += static_cast<float>(amountUsd);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Pure-SEH helper: credit RUB to Republic treasury.
bool sehCreditTreasuryRub(const EngineBindings& b, double amountRub) noexcept
{
    if (!b.gameObj || amountRub == 0.0) {
        return false;
    }
    __try {
        double* rub = reinterpret_cast<double*>(b.gameObj + b.offTreasuryRub);
        *rub += amountRub;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Pure-SEH helper: read live world-market sellRub prices for clothes & electronics and compute
// confiscated goods value in RUB with the Western-origin Eastern-market scarcity premium.
double sehComputeSeizedRubValue(const EngineBindings& b, uint32_t confiscatedCount) noexcept
{
    if (confiscatedCount == 0) {
        return 0.0;
    }
    float clothesSellRub     = 750.0f;  // fallback RUB/t if resource_vector unavailable
    float electronicsSellRub = 1600.0f; // fallback RUB/t if resource_vector unavailable

    if (b.resourceVecPtr && b.resStride >= 0x80) {
        __try {
            uint8_t* beg = *reinterpret_cast<uint8_t* const*>(b.resourceVecPtr + 0x00);
            uint8_t* end = *reinterpret_cast<uint8_t* const*>(b.resourceVecPtr + 0x08);
            if (beg && end && end > beg && static_cast<size_t>(end - beg) <= b.resStride * 256ULL) {
                for (uint8_t* rec = beg; rec < end; rec += b.resStride) {
                    const char* name = reinterpret_cast<const char*>(rec);
                    if (std::strcmp(name, "clothes") == 0) {
                        const float p = *reinterpret_cast<const float*>(rec + b.resSellRubOff);
                        if (p > 0.0f && p < 1000000.0f) clothesSellRub = p;
                    } else if (std::strcmp(name, "eletronics") == 0 ||
                               std::strcmp(name, "electronics") == 0) {
                        const float p = *reinterpret_cast<const float*>(rec + b.resSellRubOff);
                        if (p > 0.0f && p < 1000000.0f) electronicsSellRub = p;
                    }
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }

    const double perParcelRub =
        (0.002 * static_cast<double>(clothesSellRub) +
         0.001 * static_cast<double>(electronicsSellRub)) *
        static_cast<double>(kWesternEastPremium);
    return perParcelRub * static_cast<double>(confiscatedCount);
}

} // namespace

RemittanceEngine& RemittanceEngine::get() noexcept
{
    static RemittanceEngine instance;
    return instance;
}

uint64_t RemittanceEngine::nextRand() noexcept
{
    uint64_t z = (m_rngState += 0x9E3779B97F4A7C15ULL);
    z          = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z          = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

float RemittanceEngine::nextRandFloat01() noexcept
{
    return static_cast<float>(nextRand() >> 40) / static_cast<float>(1ULL << 24);
}

void RemittanceEngine::dayOfYearToMonthDay(int32_t dayOfYear, int32_t& outMonth1Based, int32_t& outDay1Based) noexcept
{
    int32_t rem = std::clamp(dayOfYear, 0, 364);
    for (int32_t m = 0; m < 12; ++m) {
        if (rem < kMonthDays[m]) {
            outMonth1Based = m + 1;
            outDay1Based   = rem + 1;
            return;
        }
        rem -= kMonthDays[m];
    }
    outMonth1Based = 12;
    outDay1Based   = 31;
}

RemittanceConfig RemittanceEngine::getConfigSnapshot() const noexcept
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_config;
}

void RemittanceEngine::setConfig(const RemittanceConfig& cfg) noexcept
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_config = cfg;
    m_config.policyMode               = std::clamp(m_config.policyMode, 0, 2);
    m_config.initialTiesPct           = std::clamp(m_config.initialTiesPct, 0.0f, 100.0f);
    m_config.generationalRetentionPct = std::clamp(m_config.generationalRetentionPct, 0.0f, 100.0f);
    m_config.usdPerHouseholdMonth     = std::clamp(m_config.usdPerHouseholdMonth, 0.0f, 500.0f);
    m_config.consumerReliefPct        = std::clamp(m_config.consumerReliefPct, 0.0f, 100.0f);
    m_config.loyaltyDecayPct          = std::clamp(m_config.loyaltyDecayPct, 0.0f, 25.0f);
    m_config.happinessBumpPct         = std::clamp(m_config.happinessBumpPct, 0.0f, 25.0f);
    m_config.healthBumpPct            = std::clamp(m_config.healthBumpPct, 0.0f, 25.0f);
    m_config.escapeHappinessThreshold = std::clamp(m_config.escapeHappinessThreshold, 0.0f, 100.0f);
    m_config.confiscationRatePct      = std::clamp(m_config.confiscationRatePct, 0.0f, 100.0f);
    m_config.confiscationPenaltyPct   = std::clamp(m_config.confiscationPenaltyPct, 0.0f, 25.0f);
}

RemittanceTelemetry RemittanceEngine::getTelemetrySnapshot() const noexcept
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_telemetry;
}

bool RemittanceEngine::loadIni(const std::filesystem::path& iniPath) noexcept
{
    std::lock_guard<std::mutex> lock(m_mutex);
    mINI::INIFile      file(iniPath.string());
    mINI::INIStructure ini;
    if (!file.read(ini)) {
        return false;
    }
    const auto& sec = ini["Westpaket"];
    auto parseF = [&](const char* k, float& dst) {
        if (sec.has(k)) {
            const std::string& val = sec.get(k);
            if (!val.empty()) {
                try { dst = std::stof(val); } catch (...) {}
            }
        }
    };
    auto parseI = [&](const char* k, int32_t& dst) {
        if (sec.has(k)) {
            const std::string& val = sec.get(k);
            if (!val.empty()) {
                try { dst = std::stoi(val); } catch (...) {}
            }
        }
    };

    parseI("policy_mode", m_config.policyMode);
    parseF("initial_ties_pct", m_config.initialTiesPct);
    parseF("generational_retention_pct", m_config.generationalRetentionPct);
    parseF("usd_per_household_month", m_config.usdPerHouseholdMonth);
    parseF("consumer_relief_pct", m_config.consumerReliefPct);
    parseF("loyalty_decay_pct", m_config.loyaltyDecayPct);
    parseF("happiness_bump_pct", m_config.happinessBumpPct);
    parseF("health_bump_pct", m_config.healthBumpPct);
    parseF("escape_happiness_threshold", m_config.escapeHappinessThreshold);
    parseF("confiscation_rate_pct", m_config.confiscationRatePct);
    parseF("confiscation_penalty_pct", m_config.confiscationPenaltyPct);
    return true;
}

bool RemittanceEngine::saveIni(const std::filesystem::path& iniPath) noexcept
{
    RemittanceConfig cfg = getConfigSnapshot();
    std::error_code  ec;
    if (iniPath.has_parent_path()) {
        std::filesystem::create_directories(iniPath.parent_path(), ec);
    }

    std::ofstream out(iniPath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }

    out << "; ============================================================================\n"
        << "; FamilyRemittances.ini — Westpaket (GDR Family Parcels & Intershop)\n"
        << "; ============================================================================\n"
        << "; policy_mode: 0 = Open Intershop, 1 = Standard Monitoring, 2 = Strict Confiscation\n"
        << "[Westpaket]\n"
        << "policy_mode = " << cfg.policyMode << "\n"
        << "initial_ties_pct = " << cfg.initialTiesPct << "\n"
        << "generational_retention_pct = " << cfg.generationalRetentionPct << "\n"
        << "usd_per_household_month = " << cfg.usdPerHouseholdMonth << "\n"
        << "consumer_relief_pct = " << cfg.consumerReliefPct << "\n"
        << "loyalty_decay_pct = " << cfg.loyaltyDecayPct << "\n"
        << "happiness_bump_pct = " << cfg.happinessBumpPct << "\n"
        << "health_bump_pct = " << cfg.healthBumpPct << "\n"
        << "escape_happiness_threshold = " << cfg.escapeHappinessThreshold << "\n"
        << "confiscation_rate_pct = " << cfg.confiscationRatePct << "\n"
        << "confiscation_penalty_pct = " << cfg.confiscationPenaltyPct << "\n";

    return out.good();
}

void RemittanceEngine::resetForNewSession() noexcept
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_citizenTies.clear();
    m_telemetry = RemittanceTelemetry{};
    m_lastMonthKey.store(-1, std::memory_order_release);
}

namespace {
#pragma pack(push, 1)
struct SidecarHeader {
    uint32_t magic;
    uint32_t version;
    int64_t  lastProcessedMonthKey;
    double   cumulativeUsd;
    double   lastMonthUsd;
    uint32_t lastMonthDelivered;
    uint32_t lastMonthConfiscated;
    float    lastMonthAvgLoyaltyDeltaPct;
    uint32_t cyclesExecuted;
    uint32_t entryCount;
    double   cumulativeRub;
    double   lastMonthRub;
};
struct SidecarEntry {
    uint64_t key;
    uint8_t  hasWesternTies;
};
#pragma pack(pop)

// Resolves the sidecar path under %LOCALAPPDATA%\GRML\mod_data\familyremittances\<saveName>\westpaket.bin
// so vanilla save folders and .zip archives inside media_soviet\save\ are NEVER modified.
std::filesystem::path resolveSidecarPath(const std::filesystem::path& saveDir, bool createDir) noexcept
{
    if (saveDir.empty()) {
        return {};
    }
    wchar_t localAppData[MAX_PATH * 2]{};
    const DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData,
                                              static_cast<DWORD>(std::size(localAppData)));
    if (len == 0 || len >= std::size(localAppData)) {
        return {};
    }
    const std::filesystem::path saveName = saveDir.filename();
    if (saveName.empty()) {
        return {};
    }
    const std::filesystem::path sidecarDir =
        std::filesystem::path(localAppData) / L"GRML" / L"mod_data" / L"familyremittances" / saveName;
    if (createDir) {
        std::error_code ec;
        std::filesystem::create_directories(sidecarDir, ec);
    }
    return sidecarDir / L"westpaket.bin";
}
} // namespace

bool RemittanceEngine::loadSidecar(const std::filesystem::path& saveDir) noexcept
{
    resetForNewSession();
    const std::filesystem::path binPath = resolveSidecarPath(saveDir, false);
    if (binPath.empty()) {
        return false;
    }
    std::ifstream in(binPath, std::ios::binary);
    if (!in.is_open()) {
        return false; // Fresh save without westpaket.bin yet
    }

    SidecarHeader hdr{};
    // Support reading v1 headers (without cumulativeRub/lastMonthRub) as well as v2
    const size_t v1Size = offsetof(SidecarHeader, cumulativeRub);
    if (!in.read(reinterpret_cast<char*>(&hdr), v1Size)) {
        return false;
    }
    if (hdr.magic != kSidecarMagic || (hdr.version != 1u && hdr.version != kSidecarVersion) ||
        hdr.entryCount > kMaxSidecarEntries) {
        wrsr::log::warn("westpaket.bin invalid header/version in %ls", binPath.c_str());
        return false;
    }
    if (hdr.version >= 2u) {
        in.read(reinterpret_cast<char*>(&hdr.cumulativeRub), sizeof(SidecarHeader) - v1Size);
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    m_citizenTies.reserve(hdr.entryCount);
    for (uint32_t i = 0; i < hdr.entryCount; ++i) {
        SidecarEntry e{};
        if (!in.read(reinterpret_cast<char*>(&e), sizeof(e))) {
            break;
        }
        m_citizenTies[e.key] = (e.hasWesternTies != 0) ? 1 : 0;
    }

    m_telemetry.lastProcessedMonthKey       = hdr.lastProcessedMonthKey;
    m_telemetry.cumulativeUsd               = hdr.cumulativeUsd;
    m_telemetry.lastMonthUsd                = hdr.lastMonthUsd;
    m_telemetry.cumulativeRub               = hdr.cumulativeRub;
    m_telemetry.lastMonthRub                = hdr.lastMonthRub;
    m_telemetry.lastMonthDelivered          = hdr.lastMonthDelivered;
    m_telemetry.lastMonthConfiscated        = hdr.lastMonthConfiscated;
    m_telemetry.lastMonthAvgLoyaltyDeltaPct = hdr.lastMonthAvgLoyaltyDeltaPct;
    m_telemetry.cyclesExecuted              = hdr.cyclesExecuted;
    m_lastMonthKey.store(hdr.lastProcessedMonthKey, std::memory_order_release);

    wrsr::log::info("Loaded westpaket.bin (%u citizen records, %.2f cumulative USD)",
                    static_cast<unsigned>(m_citizenTies.size()), hdr.cumulativeUsd);
    return true;
}

bool RemittanceEngine::saveSidecar(const std::filesystem::path& saveDir) noexcept
{
    const std::filesystem::path binPath = resolveSidecarPath(saveDir, true);
    if (binPath.empty()) {
        return false;
    }
    std::filesystem::path tmpPath = binPath;
    tmpPath += L".tmp";

    std::lock_guard<std::mutex> lock(m_mutex);
    SidecarHeader hdr{};
    hdr.magic                       = kSidecarMagic;
    hdr.version                     = kSidecarVersion;
    hdr.lastProcessedMonthKey       = m_telemetry.lastProcessedMonthKey;
    hdr.cumulativeUsd               = m_telemetry.cumulativeUsd;
    hdr.lastMonthUsd                = m_telemetry.lastMonthUsd;
    hdr.cumulativeRub               = m_telemetry.cumulativeRub;
    hdr.lastMonthRub                = m_telemetry.lastMonthRub;
    hdr.lastMonthDelivered          = m_telemetry.lastMonthDelivered;
    hdr.lastMonthConfiscated        = m_telemetry.lastMonthConfiscated;
    hdr.lastMonthAvgLoyaltyDeltaPct = m_telemetry.lastMonthAvgLoyaltyDeltaPct;
    hdr.cyclesExecuted              = m_telemetry.cyclesExecuted;
    hdr.entryCount                  = static_cast<uint32_t>(m_citizenTies.size());

    std::ofstream out(tmpPath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }
    out.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    for (const auto& [k, v] : m_citizenTies) {
        SidecarEntry e{k, v};
        out.write(reinterpret_cast<const char*>(&e), sizeof(e));
    }
    out.flush();
    const bool ok = out.good();
    out.close();
    if (!ok) {
        std::error_code ec;
        std::filesystem::remove(tmpPath, ec);
        return false;
    }

    std::error_code ec;
    std::filesystem::rename(tmpPath, binPath, ec);
    if (ec) {
        // Fallback if target exists on older Windows filesystems
        MoveFileExW(tmpPath.c_str(), binPath.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    return true;
}

void RemittanceEngine::onSimStep(const EngineBindings& bindings) noexcept
{
    int32_t dayOfYear = 0;
    int32_t year      = 0;
    if (!sehReadDate(bindings, dayOfYear, year)) {
        return;
    }
    int32_t month1 = 1;
    int32_t day1   = 1;
    dayOfYearToMonthDay(dayOfYear, month1, day1);
    const int64_t monthKey = static_cast<int64_t>(year) * 12 + (month1 - 1);

    // Zero-overhead fast path: return immediately if month has not rolled over
    const int64_t prev = m_lastMonthKey.load(std::memory_order_relaxed);
    if (monthKey == prev) {
        return;
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    if (monthKey == m_lastMonthKey.load(std::memory_order_relaxed)) {
        return;
    }
    // First observation on a fresh game/load initializes baseline month without double-firing
    if (m_lastMonthKey.load(std::memory_order_relaxed) < 0) {
        m_lastMonthKey.store(monthKey, std::memory_order_release);
        m_telemetry.lastProcessedMonthKey = monthKey;
        m_telemetry.currentYear           = year;
        m_telemetry.currentMonth          = month1;
        m_telemetry.currentDay            = day1;
        return;
    }

    executeMonthlyRolloverLocked(bindings, year, month1, day1, monthKey);
}

bool RemittanceEngine::triggerManualCycle(const EngineBindings& bindings) noexcept
{
    int32_t dayOfYear = 0;
    int32_t year      = 0;
    if (!sehReadDate(bindings, dayOfYear, year)) {
        return false;
    }
    int32_t month1 = 1;
    int32_t day1   = 1;
    dayOfYearToMonthDay(dayOfYear, month1, day1);
    const int64_t monthKey = static_cast<int64_t>(year) * 12 + (month1 - 1);

    std::lock_guard<std::mutex> lock(m_mutex);
    executeMonthlyRolloverLocked(bindings, year, month1, day1, monthKey);
    return true;
}

void RemittanceEngine::executeMonthlyRolloverLocked(const EngineBindings& bindings,
                                                    int32_t year,
                                                    int32_t month1Based,
                                                    int32_t day1Based,
                                                    int64_t monthKey) noexcept
{
    uintptr_t* beg = nullptr;
    uintptr_t* end = nullptr;
    if (!sehReadPersonRange(bindings, beg, end)) {
        return;
    }

    const size_t count = static_cast<size_t>(end - beg);
    const RemittanceConfig cfg = m_config;

    // Build set of residential buildings that already house tied citizens (for generational retention)
    std::unordered_set<uintptr_t> tiedHouseholds;
    tiedHouseholds.reserve(m_citizenTies.size() / 2 + 16);

    uint32_t livingCount = 0;
    uint32_t tiedCount   = 0;

    // Pass 1: collect existing tied households
    for (size_t i = 0; i < count; ++i) {
        uint8_t* person = reinterpret_cast<uint8_t*>(beg[i]);
        PersonSnapshot snap{};
        if (!sehReadPersonSnapshot(person, bindings, snap) || !snap.isCitizen) {
            continue;
        }
        const uint64_t key = (static_cast<uint64_t>(i) << 32) | snap.speedBits;
        auto it = m_citizenTies.find(key);
        if (it != m_citizenTies.end() && it->second != 0 && snap.buildingPtr != 0) {
            tiedHouseholds.insert(snap.buildingPtr);
        }
    }

    // Policy multipliers
    const PolicyMode mode = static_cast<PolicyMode>(cfg.policyMode);
    float usdMult         = 1.0f;
    float loyaltyMult     = 1.0f;
    float seizeProb       = 0.0f;
    if (mode == PolicyMode::OpenIntershop) {
        usdMult     = 1.25f;
        loyaltyMult = 1.25f;
    } else if (mode == PolicyMode::StrictConfiscation) {
        seizeProb = cfg.confiscationRatePct / 100.0f;
    }

    const float reliefFrac      = cfg.consumerReliefPct / 100.0f;
    const float happyBump       = cfg.happinessBumpPct / 100.0f;
    const float healthBump      = cfg.healthBumpPct / 100.0f;
    const float loyaltyDecay    = (cfg.loyaltyDecayPct / 100.0f) * loyaltyMult;
    const float escapeThresh    = cfg.escapeHappinessThreshold / 100.0f;
    const float confiscPenalty  = cfg.confiscationPenaltyPct / 100.0f;

    uint32_t deliveredCount   = 0;
    uint32_t confiscatedCount = 0;
    uint32_t atRiskCount      = 0;
    double   monthUsd         = 0.0;
    double   loyaltyDeltaSum  = 0.0;

    // Pass 2: register new citizens and process monthly remittances
    for (size_t i = 0; i < count; ++i) {
        uint8_t* person = reinterpret_cast<uint8_t*>(beg[i]);
        PersonSnapshot snap{};
        if (!sehReadPersonSnapshot(person, bindings, snap) || !snap.isCitizen) {
            continue;
        }
        ++livingCount;

        const uint64_t key = (static_cast<uint64_t>(i) << 32) | snap.speedBits;
        auto it = m_citizenTies.find(key);
        if (it == m_citizenTies.end()) {
            const bool parentHasTies = (snap.buildingPtr != 0) && (tiedHouseholds.count(snap.buildingPtr) > 0);
            const float prob = (parentHasTies ? cfg.generationalRetentionPct : cfg.initialTiesPct) / 100.0f;
            const uint8_t assigned = (nextRandFloat01() < prob) ? 1 : 0;
            it = m_citizenTies.emplace(key, assigned).first;
            if (assigned && snap.buildingPtr != 0) {
                tiedHouseholds.insert(snap.buildingPtr);
            }
        }

        if (it->second == 0) {
            continue;
        }
        ++tiedCount;

        const bool seized = (seizeProb > 0.0f) && (nextRandFloat01() < seizeProb);
        if (seized) {
            ++confiscatedCount;
            sehApplyConfiscatedParcel(person, bindings, confiscPenalty);
            // 0 USD, 0 loyalty decay
        } else {
            ++deliveredCount;
            bool atRisk = false;
            sehApplyDeliveredParcel(person,
                                    bindings,
                                    reliefFrac,
                                    happyBump,
                                    healthBump,
                                    -loyaltyDecay,
                                    escapeThresh,
                                    atRisk);
            if (atRisk) {
                ++atRiskCount;
                loyaltyDeltaSum -= (loyaltyDecay + 0.005f) * 100.0;
            } else {
                loyaltyDeltaSum -= loyaltyDecay * 100.0;
            }
            monthUsd += static_cast<double>(cfg.usdPerHouseholdMonth) * static_cast<double>(usdMult);
        }
    }

    if (monthUsd > 0.0) {
        sehCreditTreasuryUsd(bindings, monthUsd);
    }

    // Mode 2: Convert seized Western parcels into Rubles at live market sellRub + 35% Western-to-East scarcity premium
    double monthRub = 0.0;
    if (confiscatedCount > 0) {
        monthRub = sehComputeSeizedRubValue(bindings, confiscatedCount);
        if (monthRub > 0.0) {
            sehCreditTreasuryRub(bindings, monthRub);
        }
    }

    m_lastMonthKey.store(monthKey, std::memory_order_release);

    m_telemetry.totalLivingCitizens   = livingCount;
    m_telemetry.tiedCitizens          = tiedCount;
    m_telemetry.tiedPopulationPct     = (livingCount > 0)
                                            ? (100.0f * static_cast<float>(tiedCount) / static_cast<float>(livingCount))
                                            : 0.0f;
    m_telemetry.lastMonthUsd          = monthUsd;
    m_telemetry.cumulativeUsd        += monthUsd;
    m_telemetry.lastMonthRub          = monthRub;
    m_telemetry.cumulativeRub        += monthRub;
    m_telemetry.lastMonthDelivered    = deliveredCount;
    m_telemetry.lastMonthConfiscated  = confiscatedCount;
    m_telemetry.lastMonthAvgLoyaltyDeltaPct =
        (tiedCount > 0) ? static_cast<float>(loyaltyDeltaSum / static_cast<double>(tiedCount)) : 0.0f;
    m_telemetry.atRiskEscapeCitizens  = atRiskCount;
    m_telemetry.currentYear           = year;
    m_telemetry.currentMonth          = month1Based;
    m_telemetry.currentDay            = day1Based;
    m_telemetry.lastProcessedMonthKey = monthKey;
    m_telemetry.cyclesExecuted       += 1;
}

} // namespace westpaket
