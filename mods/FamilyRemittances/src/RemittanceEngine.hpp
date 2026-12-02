#pragma once
// ============================================================================
// RemittanceEngine.hpp — Westpaket simulation state, policy rules & sidecar I/O
// ============================================================================

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace westpaket {

enum class PolicyMode : int32_t {
    OpenIntershop        = 0, // 100% delivery, 1.25x USD skim, 1.25x loyalty decay
    StandardMonitoring   = 1, // 100% delivery, 1.00x USD skim, 1.00x loyalty decay
    StrictConfiscation   = 2  // 40% seized (0 USD, -4% happiness, 0 decay, +customs goods)
};

struct RemittanceConfig {
    int32_t policyMode{static_cast<int32_t>(PolicyMode::StandardMonitoring)};
    float   initialTiesPct{15.0f};          // 0..100
    float   generationalRetentionPct{75.0f}; // 0..100
    float   usdPerHouseholdMonth{4.50f};    // USD / tied citizen / month
    float   consumerReliefPct{35.0f};       // 0..100 (% of food/meat/clothes/electronics demand)
    float   loyaltyDecayPct{0.8f};          // % points per month (0.8 -> -0.008f)
    float   happinessBumpPct{2.0f};         // % points per month (2.0 -> +0.020f)
    float   healthBumpPct{0.5f};            // % points per month (0.5 -> +0.005f)
    float   escapeHappinessThreshold{45.0f}; // % (45.0 -> 0.45f)
    float   confiscationRatePct{40.0f};     // 0..100 (Mode 2)
    float   confiscationPenaltyPct{4.0f};   // % points happiness penalty on seizure
};

struct RemittanceTelemetry {
    uint32_t totalLivingCitizens{0};
    uint32_t tiedCitizens{0};
    float    tiedPopulationPct{0.0f};
    double   lastMonthUsd{0.0};
    double   cumulativeUsd{0.0};
    double   lastMonthRub{0.0};
    double   cumulativeRub{0.0};
    uint32_t lastMonthDelivered{0};
    uint32_t lastMonthConfiscated{0};
    float    lastMonthAvgLoyaltyDeltaPct{0.0f};
    uint32_t atRiskEscapeCitizens{0};
    int32_t  currentYear{0};
    int32_t  currentMonth{0}; // 1..12
    int32_t  currentDay{0};   // 1..31
    int64_t  lastProcessedMonthKey{-1};
    uint32_t cyclesExecuted{0};
};

// Resolved runtime pointers into SOVIET64.exe (all validated before dereference)
struct EngineBindings {
    uint8_t* gameObj{nullptr};           // player_treasury (g_GameObj)
    uint8_t* personVecBeginPtr{nullptr}; // &std::vector<Person*>::begin
    uint8_t* personVecEndPtr{nullptr};   // &std::vector<Person*>::end
    uint8_t* buildingsVecPtr{nullptr};   // &std::vector<Building*> inside g_GameObj (optional)
    uint8_t* resourceVecPtr{nullptr};    // ResourceVector* {begin, end, cap} (optional)
    uint32_t resStride{0x380};           // sizeof(ResourceRecord) (0x380 on 1.2.x, 0x340 on 1.1.x)
    uint32_t resSellRubOff{0x64};        // ResourceRecord::sellRub offset

    // Struct offsets inside g_GameObj (default 1.2.0.8 / 1.2.0.9)
    uint32_t offTreasuryUsd{0x5A8};
    uint32_t offTreasuryRub{0x5B0};
    uint32_t offDayOfYear{0x5B8};
    uint32_t offYear{0x5BC};
    uint32_t offLedgerTourismUsd{0x11788}; // float "Spending by western tourists" USD (0xA306A8 on 1.2.0.9)

    // Person (0x750 bytes) offsets
    uint32_t offPersonBuilding{0x20};
    uint32_t offPersonSpeedMult{0xA4};
    uint32_t offPersonServiceSuppress{0xC8};
    uint32_t offPersonStatusFloats{0xD8};
    uint32_t offPersonDemandCount{0x110};
    uint32_t offPersonDemands{0x118};
    uint32_t offPersonDemandStride{0x80};
    uint32_t offPersonType{0x71C};

    // Building & storage offsets (for Mode 2 Customs House stockpile)
    uint32_t offBldDesc{0x318};
    uint32_t offDescType{0x368};
    uint32_t offBldStoragesBegin{0x970};
    uint32_t offBldStoragesEnd{0x978};
    uint32_t storageStride{0xE0};
    int32_t  customsBuildingType{20};
};

struct CitizenTieRecord {
    uint64_t key{0};
    uint8_t  hasWesternTies{0};
};

class RemittanceEngine {
public:
    static RemittanceEngine& get() noexcept;

    // Configuration (thread-safe snapshot for simulation, mutable from UI)
    RemittanceConfig getConfigSnapshot() const noexcept;
    void             setConfig(const RemittanceConfig& cfg) noexcept;

    bool loadIni(const std::filesystem::path& iniPath) noexcept;
    bool saveIni(const std::filesystem::path& iniPath) noexcept;

    // Telemetry snapshot for F9 UI
    RemittanceTelemetry getTelemetrySnapshot() const noexcept;

    // Sidecar persistence (<save_dir>/westpaket.bin)
    void resetForNewSession() noexcept;
    bool loadSidecar(const std::filesystem::path& saveDir) noexcept;
    bool saveSidecar(const std::filesystem::path& saveDir) noexcept;

    // Fast hot-path check called from sim_step; runs monthly pass ONLY on month change.
    void onSimStep(const EngineBindings& bindings) noexcept;

    // Manual trigger from F9 Debug button (returns true if executed)
    bool triggerManualCycle(const EngineBindings& bindings) noexcept;

    static void dayOfYearToMonthDay(int32_t dayOfYear, int32_t& outMonth1Based, int32_t& outDay1Based) noexcept;

private:
    RemittanceEngine() = default;

    void executeMonthlyRolloverLocked(const EngineBindings& bindings,
                                      int32_t year,
                                      int32_t month1Based,
                                      int32_t day1Based,
                                      int64_t monthKey) noexcept;

    mutable std::mutex                         m_mutex;
    RemittanceConfig                           m_config{};
    RemittanceTelemetry                        m_telemetry{};
    std::unordered_map<uint64_t, uint8_t>      m_citizenTies; // key -> has_western_ties (0/1)
    std::atomic<int64_t>                       m_lastMonthKey{-1};
    uint64_t                                   m_rngState{0x9E3779B97F4A7C15ULL};

    uint64_t nextRand() noexcept;
    float    nextRandFloat01() noexcept;
};

} // namespace westpaket
