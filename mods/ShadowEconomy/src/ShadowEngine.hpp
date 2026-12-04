#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace ShadowEconomy
{

enum class MinistryDirective : int32_t
{
    CorruptTolerance = 0,
    RoutinePolicing = 1,
    AntiSmugglingTaskforce = 2
};

enum class CriminalTier : int32_t
{
    PettyPilferer = 1,
    Speculator = 2,
    LogisticsFence = 3,
    SyndicateLieutenant = 4,
    SmugglerKingpin = 5
};

enum class BalancePreset : int32_t
{
    Light = 0,
    Standard = 1,
    Hardcore = 2,
    Chaos = 3
};

struct ShadowConfig
{
    bool enabled = true;
    bool debugLogging = false;
    int32_t directive = static_cast<int32_t>(MinistryDirective::RoutinePolicing); // Runtime-only, set via Party HQ Research
    int32_t rolloverIntervalDays = 1;

    float initialNetworkPct = 12.0f;
    float skimmingRatePct = 4.0f;
    float policeCoverageRadius = 600.0f;
    float skimmingRangeM = 1200.0f;
    double taskforceDailyRub = 150.0;

    int32_t minVehicleIdleDays = 14;
    int32_t forgedPaperFeeUsd = 150;

    float bribeLeverageProgressPct = 50.0f;
    float bribeLoyaltyThreshold = 50.0f;
    float jailbreakLoyaltyThreshold = 60.0f;
    int32_t jailbreakCostUsd = 2500;
};

struct CitizenView
{
    uint32_t index = 0;
    void* handle = nullptr;
    int32_t nameIds[3] = {0, 0, 0};
    float age = 25.0f;
    uint32_t speedBits = 0;
    float loyalty = 0.5f;   // 0.0 .. 1.0
    float education = 1.0f; // 0.0 .. 2.0+
    float happiness = 0.7f;
    float food = 0.8f;      // 0.0 .. 1.0
    float health = 0.8f;
    float criminality = 0.0f;
    bool isAdult = true;
    bool hasHome = false;
    bool hasJob = true;
    void* homeBuilding = nullptr;
    void* workBuilding = nullptr;
    int32_t workBuildingTypeId = -1;
    void* currentBuilding = nullptr;
    bool hasPersonalCar = false;
    bool hasFreeParkingAtHome = false;
    bool inPrison = false;
    bool hasWesternTies = false;
};

struct BuildingView
{
    void* handle = nullptr;
    int32_t typeId = -1;
    float x = 0.0f;
    float z = 0.0f;
    int32_t workerCount = 0;
    float avgWorkerLoyalty = 0.5f;
    bool isTouristHotelActive = false;
    float storedTonnes = 0.0f;
    bool hasFreeParkingSlot = false;
};

struct VehicleView
{
    uint32_t index = 0;
    void* handle = nullptr;
    int32_t typeId = -1;
    int32_t costUsd = 0;
    float wearRatio = 0.0f; // 0.0 = brand new, 1.0 = 0% condition
    void* parkedBuilding = nullptr;
    int32_t parkedBuildingTypeId = -1;
    bool isIdle = false;
    bool hasAssignedLine = false;
    bool isPersonalCar = false;
    bool canBePersonalCar = false;
    float weightTonnes = 5.0f;
};

struct VehicleTypeView
{
    int32_t typeId = -1;
    int32_t costUsd = 0;
    bool isRoadPersonalCar = false;
    bool isWesternOrigin = false;
};

struct CrimeCaseView
{
    void* handle = nullptr;
    int32_t severity = 3;              // 3=minor, 4=moderate, 5=major
    float investigationProgress = 0.0f; // 0.0 .. 1.0
    void* suspectCitizen = nullptr;
    void* policeOrCourtBuilding = nullptr;
    void* sceneBuilding = nullptr;
};

struct WorldSnapshot
{
    int32_t currentDay = -1;
    float scrapMetalUsdPerTonne = 80.0f;
    std::vector<CitizenView> citizens;
    std::vector<BuildingView> buildings;
    std::vector<VehicleView> vehicles;
    std::vector<VehicleTypeView> vehicleTypes;
    std::vector<CrimeCaseView> crimes;
};

enum class MutationType : uint8_t
{
    EnrichCitizen,
    DeductBuildingGoods,
    StripVehicleToZeroCondition,
    DestroyVehicleUncredited,
    SpawnPersonalCar,
    DismissCrimeCase,
    ReleasePrisoner,
    ImpoundPersonalCar,
    RegisterCrimeEvent,
    DeductTreasuryRub,
    CreditTreasuryUsd,
    PushHudAlert
};

struct ShadowMutation
{
    MutationType type = MutationType::EnrichCitizen;
    void* targetHandle = nullptr;
    void* secondaryHandle = nullptr;
    uint32_t citizenIndex = 0;
    uint64_t citizenNameHash = 0;
    float f1 = 0.0f;
    float f2 = 0.0f;
    float f3 = 0.0f;
    int32_t i1 = 0;
    double d1 = 0.0;
    bool b1 = false;
    std::wstring title;
    std::wstring body;
};

struct CriminalRecord
{
    uint32_t citizenIndex = 0;
    float lastAgeYears = 0.0f;
    uint64_t nameHash = 0;
    uint32_t speedBits = 0;
    void* lastHandle = nullptr; // Runtime-only Citizen* for tracking across person_vector shifts

    double swissBankUsd = 0.0;
    double bribeBalanceUsd = 0.0;
    float stashUnits = 0.0f;
    uint16_t virtualFleetSize = 0;
    bool wasInPrison = false;
    uint8_t sanitationCamoTrucks = 0;
    int32_t lastActivityDay = 0;
};

struct ChopShopEntry
{
    int32_t vehicleTypeId = -1;
    float conditionWear = 0.5f;
    int32_t usdValue = 0;
    uint32_t sellerCitizenIndex = 0;
};

struct CriminalSummary
{
    uint32_t citizenIndex = 0;
    int32_t tier = 1;
    double usd = 0.0;
    float stashUnits = 0.0f;
    uint16_t fleetSize = 0;
    uint8_t sanitationCamo = 0;
    bool inPrison = false;
    int32_t lastActivityDay = 0;
};

struct ShadowStats
{
    int32_t lastProcessedDay = -1;
    uint64_t totalTicks = 0;
    uint64_t activeCriminals = 0;
    std::array<uint64_t, 5> tierCounts{};
    uint64_t chopShopCount = 0;
    uint64_t trackedIdleVehicles = 0;
    double totalSkimmedUsd = 0.0;
    double totalBribesUsd = 0.0;
    uint64_t totalVehiclesStripped = 0;
    uint64_t totalVehiclesStolen = 0;
    uint64_t totalCarsFenced = 0;
    uint64_t totalVirtualFleet = 0;
    uint64_t totalJailbreaks = 0;
    uint64_t purgedRecycledSlots = 0;
    uint64_t purgedMissing = 0;
    uint64_t purgedName = 0;
    uint64_t purgedAge = 0;
    uint64_t purgedNotAdult = 0;
};

class IShadowWorld
{
public:
    virtual ~IShadowWorld() = default;

    virtual std::vector<CitizenView> GetCitizens() = 0;
    virtual std::vector<BuildingView> GetBuildings() = 0;
    virtual std::vector<VehicleView> GetVehicles() = 0;
    virtual std::vector<VehicleTypeView> GetVehicleTypes() = 0;
    virtual std::vector<CrimeCaseView> GetActiveCrimes() = 0;

    virtual void ApplyCitizenEnrichment(
        void* citizenHandle,
        float deltaHappiness,
        float deltaHealth,
        bool fillNeeds,
        float deltaLoyalty) = 0;

    virtual void DeductBuildingGoods(void* buildingHandle, float tonnes) = 0;
    virtual void StripVehicleToZeroCondition(void* vehicleHandle, float targetWearRatio = 1.0f) = 0;
    virtual bool DestroyVehicleUncredited(void* vehicleHandle) = 0;
    virtual bool SpawnPersonalCarForCitizen(
        void* citizenHandle,
        int32_t vehicleTypeId,
        float wearRatio,
        void* buildingHandle = nullptr) = 0;
    virtual bool DismissCrimeCase(void* crimeHandle) = 0;
    virtual bool ReleasePrisoner(void* citizenHandle) = 0;
    virtual bool ImpoundPersonalCar(void* citizenHandle) = 0;
    virtual void RegisterCrimeEvent(void* citizenHandle, void* buildingHandle, int32_t severity) = 0;
    virtual void DeductTreasuryRub(double amountRub) = 0;
    virtual void CreditTreasuryUsd(double amountUsd) = 0;
    virtual void PushHudAlert(const wchar_t* title, const wchar_t* body, float x, float z, int32_t color) = 0;
};

namespace BuildingTypeId
{
constexpr int32_t Living = 2;
constexpr int32_t Shop = 3;
constexpr int32_t Storage = 5;
constexpr int32_t Factory = 6;
constexpr int32_t ConstructionOffice = 12;
constexpr int32_t RoadDepot = 14;
constexpr int32_t CustomHouse = 20;
constexpr int32_t ConstructionOfficeRail = 28;
constexpr int32_t Parking = 38;
constexpr int32_t CityHall = 39;
constexpr int32_t CarDealer = 41;
constexpr int32_t DistributionOffice = 43;
constexpr int32_t TechnicalOffice = 49;
constexpr int32_t Hotel = 50;
constexpr int32_t DistributionOfficeRail = 52;
constexpr int32_t PoliceStation = 73;
constexpr int32_t CourtHouse = 75;
constexpr int32_t Prison = 76;
constexpr int32_t SecretPolice = 77;
constexpr int32_t RepairOffice = 108;
constexpr int32_t Scrapyard = 109;
} // namespace BuildingTypeId

class ShadowEngine
{
public:
    ShadowEngine() = default;

    ShadowConfig& Config() { return m_config; }
    const ShadowConfig& Config() const { return m_config; }
    const ShadowStats& Stats() const { return m_stats; }

    void ResetConfigToDefaults();
    bool LoadConfig(const std::wstring& iniPath);
    bool SaveConfig(const std::wstring& iniPath) const;

    void ResetState();
    bool SaveState(const std::wstring& binPath) const;
    bool LoadState(const std::wstring& binPath);

    // Synchronous convenience path (used directly by unit tests)
    void ProcessDailyTick(int32_t currentDay, IShadowWorld& world, bool force = false);
    void ProcessActiveCrimes(IShadowWorld& world);

    // Async-friendly compute/apply split (worker thread computes batch, main thread commits cleanly)
    std::vector<ShadowMutation> ComputeDailyMutations(const WorldSnapshot& snap, bool force = false);
    std::vector<ShadowMutation> ComputeCrimeMutations(const WorldSnapshot& snap);
    static void ApplyMutations(const std::vector<ShadowMutation>& batch, IShadowWorld& world);

    // Synchronizes mutually-exclusive in-game Ministry Directive research nodes.
    // Returns a 3-bit mask of directive nodes (bits 0..2) that must be reset to 0.0f.
    int32_t SyncDirectiveFromResearch(int32_t& prevMask, bool tolDone, bool polDone, bool taskDone);

    static CriminalTier GetTier(double swissBankUsd);
    static void ApplyBalancePreset(ShadowConfig& cfg, BalancePreset preset);
    static uint64_t ComputeNameHash(const int32_t nameIds[3]);
    static double ComputeBirthEpochDays(int32_t currentDay, float ageYears);
    static bool IsVehicleSafeForChopShop(const VehicleView& v);

    // Exposed for unit testing & telemetry inspection
    const std::unordered_map<uint32_t, CriminalRecord>& Criminals() const { return m_criminals; }
    const std::vector<ChopShopEntry>& ChopShopLedger() const { return m_chopShopLedger; }
    const std::unordered_map<uint32_t, int32_t>& IdleVehicleDays() const { return m_idleVehicleDays; }
    std::vector<CriminalSummary> GetTopCriminals(size_t maxCount = 50) const;
    std::vector<std::string> TakeDebugLogs();

private:
    struct SnapshotIndex
    {
        std::vector<int32_t> citizenPosByIndex;
        std::unordered_map<void*, size_t> citizenPosByPtr;
        std::unordered_map<void*, size_t> buildingPosByPtr;
    };

    static SnapshotIndex BuildIndex(const WorldSnapshot& snap);
    static const CitizenView* FindCitizenByIdx(const WorldSnapshot& snap, const SnapshotIndex& idx, uint32_t citIndex);

    void PurgeRecycledSlots(
        const WorldSnapshot& snap,
        const SnapshotIndex& idx,
        std::vector<ShadowMutation>& out);
    void EnrollCohort(int32_t currentDay, const WorldSnapshot& snap);
    void EmitSkimmingAndNeeds(
        int32_t currentDay,
        const WorldSnapshot& snap,
        const SnapshotIndex& idx,
        std::vector<ShadowMutation>& out);
    void EmitIdleVehicles(
        const WorldSnapshot& snap,
        const SnapshotIndex& idx,
        std::vector<ShadowMutation>& out);
    void EmitCarTrafficking(
        const WorldSnapshot& snap,
        const SnapshotIndex& idx,
        std::vector<ShadowMutation>& out);
    void EmitActiveCrimeMutations(
        const WorldSnapshot& snap,
        const SnapshotIndex& idx,
        std::vector<ShadowMutation>& out);
    void EmitPrisoners(
        const WorldSnapshot& snap,
        const SnapshotIndex& idx,
        std::vector<ShadowMutation>& out);
    void UpdateStatsCounters();

    static bool IsBureaucratWorkplace(int32_t buildingTypeId);
    static int32_t BribeCostForSeverity(int32_t severity);

    ShadowConfig m_config;
    ShadowStats m_stats;
    std::unordered_map<uint32_t, CriminalRecord> m_criminals;
    std::vector<ChopShopEntry> m_chopShopLedger;
    std::unordered_map<uint32_t, int32_t> m_idleVehicleDays;
    int32_t m_lastHeistAlertDay = -100;
    int32_t m_lastGlobalCarBuyDay = -100;
    std::unordered_map<uint32_t, int32_t> m_lastCarPurchaseDay;
    std::vector<std::string> m_debugLogs;
    void LogDebug(const char* fmt, ...);
};

} // namespace ShadowEconomy
