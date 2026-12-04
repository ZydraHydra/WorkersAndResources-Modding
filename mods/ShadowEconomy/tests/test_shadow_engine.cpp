#include "ShadowEngine.hpp"
#include "test_harness.hpp"

#include <cstdio>
#include <filesystem>

using namespace ShadowEconomy;

namespace
{

class MockShadowWorld : public IShadowWorld
{
public:
    std::vector<CitizenView> citizens;
    std::vector<BuildingView> buildings;
    std::vector<VehicleView> vehicles;
    std::vector<VehicleTypeView> vehicleTypes;
    std::vector<CrimeCaseView> crimes;

    bool allowUncreditedDestroy = true;
    int enrichedCalls = 0;
    void* lastEnrichedCitizen = nullptr;
    float deductedGoodsTotal = 0.0f;
    int strippedCount = 0;
    int destroyedCount = 0;
    int spawnedCars = 0;
    int32_t lastSpawnedTypeId = -1;
    float lastSpawnedWear = -1.0f;
    int dismissedCrimes = 0;
    int releasedPrisoners = 0;
    int impoundedCars = 0;
    int registeredCrimes = 0;
    double deductedTreasuryRub = 0.0;
    int hudAlerts = 0;
    int jailbreakAlerts = 0;

    std::vector<CitizenView> GetCitizens() override { return citizens; }
    std::vector<BuildingView> GetBuildings() override { return buildings; }
    std::vector<VehicleView> GetVehicles() override { return vehicles; }
    std::vector<VehicleTypeView> GetVehicleTypes() override { return vehicleTypes; }
    std::vector<CrimeCaseView> GetActiveCrimes() override { return crimes; }

    void ApplyCitizenEnrichment(
        void* citizenHandle,
        float deltaHappiness,
        float /*deltaHealth*/,
        bool /*fillNeeds*/,
        float deltaLoyalty) override
    {
        ++enrichedCalls;
        lastEnrichedCitizen = citizenHandle;
        for (auto& c : citizens)
        {
            if (c.handle == citizenHandle)
            {
                c.happiness += deltaHappiness;
                c.loyalty += deltaLoyalty;
            }
        }
    }

    void DeductBuildingGoods(void* buildingHandle, float tonnes) override
    {
        deductedGoodsTotal += tonnes;
        for (auto& b : buildings)
        {
            if (b.handle == buildingHandle)
            {
                b.storedTonnes = std::max(0.0f, b.storedTonnes - tonnes);
            }
        }
    }

    void StripVehicleToZeroCondition(void* vehicleHandle, float targetWearRatio = 1.0f) override
    {
        ++strippedCount;
        for (auto& v : vehicles)
        {
            if (v.handle == vehicleHandle)
            {
                v.wearRatio = std::max(v.wearRatio, targetWearRatio);
            }
        }
    }

    bool DestroyVehicleUncredited(void* vehicleHandle) override
    {
        if (!allowUncreditedDestroy)
        {
            return false;
        }
        ++destroyedCount;
        std::erase_if(vehicles, [&](const VehicleView& v) { return v.handle == vehicleHandle; });
        return true;
    }

    bool SpawnPersonalCarForCitizen(
        void* citizenHandle,
        int32_t vehicleTypeId,
        float wearRatio,
        void* /*buildingHandle*/ = nullptr) override
    {
        ++spawnedCars;
        lastSpawnedTypeId = vehicleTypeId;
        lastSpawnedWear = wearRatio;
        for (auto& c : citizens)
        {
            if (c.handle == citizenHandle)
            {
                c.hasPersonalCar = true;
                c.hasFreeParkingAtHome = false;
            }
        }
        return true;
    }

    bool DismissCrimeCase(void* crimeHandle) override
    {
        ++dismissedCrimes;
        std::erase_if(crimes, [&](const CrimeCaseView& cr) { return cr.handle == crimeHandle; });
        return true;
    }

    bool ReleasePrisoner(void* citizenHandle) override
    {
        ++releasedPrisoners;
        for (auto& c : citizens)
        {
            if (c.handle == citizenHandle)
            {
                c.inPrison = false;
            }
        }
        return true;
    }

    bool ImpoundPersonalCar(void* citizenHandle) override
    {
        ++impoundedCars;
        for (auto& c : citizens)
        {
            if (c.handle == citizenHandle)
            {
                c.hasPersonalCar = false;
            }
        }
        return true;
    }

    void RegisterCrimeEvent(void* /*citizenHandle*/, void* /*buildingHandle*/, int32_t /*severity*/) override
    {
        ++registeredCrimes;
    }

    void DeductTreasuryRub(double amountRub) override
    {
        deductedTreasuryRub += amountRub;
    }

    void CreditTreasuryUsd(double amountUsd) override
    {
        creditedTreasuryUsd += amountUsd;
    }

    double creditedTreasuryUsd = 0.0;

    void PushHudAlert(const wchar_t* title, const wchar_t* /*body*/, float /*x*/, float /*z*/, int32_t /*color*/) override
    {
        ++hudAlerts;
        if (title && std::wcsstr(title, L"Jailbreak") != nullptr)
        {
            ++jailbreakAlerts;
        }
    }
};

void* PtrId(uintptr_t v)
{
    return reinterpret_cast<void*>(v);
}

CitizenView MakeCitizen(uint32_t idx, float loyalty = 0.25f, float age = 30.0f)
{
    CitizenView c{};
    c.index = idx;
    c.handle = PtrId(0x10000 + idx);
    c.nameIds[0] = 30000 + static_cast<int32_t>(idx);
    c.nameIds[1] = 31000 + static_cast<int32_t>(idx);
    c.nameIds[2] = 32000 + static_cast<int32_t>(idx);
    c.age = age;
    c.speedBits = 0x3F800000u;
    c.loyalty = loyalty;
    c.criminality = 0.5f;
    c.isAdult = true;
    c.hasHome = true;
    c.homeBuilding = PtrId(0x2000);
    return c;
}

} // namespace

TEST_CASE(ConfigLoadSaveAndReset)
{
    const auto tmpIni = std::filesystem::temp_directory_path() / "shadow_test_cfg.ini";
    std::filesystem::remove(tmpIni);

    ShadowEngine engine;
    engine.Config().directive = 2;
    engine.Config().minVehicleIdleDays = 21;
    engine.Config().forgedPaperFeeUsd = 300;
    EXPECT_TRUE(engine.SaveConfig(tmpIni.wstring()));

    ShadowEngine loaded;
    EXPECT_TRUE(loaded.LoadConfig(tmpIni.wstring()));
    EXPECT_EQ(loaded.Config().directive, 1); // directive is pure research, never read from INI
    EXPECT_EQ(loaded.Config().minVehicleIdleDays, 21);
    EXPECT_EQ(loaded.Config().forgedPaperFeeUsd, 300);

    loaded.ResetConfigToDefaults();
    EXPECT_EQ(loaded.Config().directive, 1);
    EXPECT_EQ(loaded.Config().minVehicleIdleDays, 14);
    EXPECT_EQ(loaded.Config().forgedPaperFeeUsd, 150);

    // Partial/legacy INI preserves valid user keys, ignores removed keys (like directive), and defaults missing ones
    {
        FILE* oldF = _wfopen(tmpIni.c_str(), L"w");
        EXPECT_TRUE(oldF != nullptr);
        std::fputs("[General]\nenabled = true\ndirective = 2\n[Vehicles]\nmin_vehicle_idle_days = 99\n", oldF);
        std::fclose(oldF);
    }
    ShadowEngine migrated;
    EXPECT_TRUE(migrated.LoadConfig(tmpIni.wstring()));
    EXPECT_EQ(migrated.Config().minVehicleIdleDays, 99);
    EXPECT_EQ(migrated.Config().forgedPaperFeeUsd, 150); // missing key uses default
    EXPECT_EQ(migrated.Config().directive, 1);           // directive is pure research, ignored in INI

    std::filesystem::remove(tmpIni);
}

TEST_CASE(SaltedIdentityPurgeOnSlotRecycling)
{
    MockShadowWorld world;
    BuildingView home{PtrId(0x2000), BuildingTypeId::Living, 100.0f, 100.0f, 0, 0.5f, false, 0.0f};
    BuildingView shop{PtrId(0x2001), BuildingTypeId::Shop, 150.0f, 150.0f, 5, 0.5f, false, 50.0f};
    world.buildings = {home, shop};

    for (uint32_t i = 0; i < 10; ++i)
    {
        world.citizens.push_back(MakeCitizen(i, i == 0 ? 0.05f : 0.90f, 30.0f));
    }

    ShadowEngine engine;
    engine.Config().initialNetworkPct = 10.0f; // 1 criminal (index 0)
    engine.ProcessDailyTick(100, world);
    EXPECT_EQ(engine.Criminals().size(), 1u);
    EXPECT_TRUE(engine.Criminals().contains(0));

    // Recycle slot 0: new citizen with different name IDs & age
    world.citizens[0].nameIds[0] = 30999;
    world.citizens[0].age = 18.0f;
    world.citizens[0].loyalty = 0.95f;
    engine.ProcessDailyTick(101, world);

    EXPECT_EQ(engine.Stats().purgedRecycledSlots, 1u);
    EXPECT_TRUE(world.creditedTreasuryUsd > 0.0);
}

TEST_CASE(SpatialSkimmingAndPoliceDeterrence)
{
    MockShadowWorld unpolicedWorld;
    unpolicedWorld.buildings = {
        {PtrId(0x2000), BuildingTypeId::Living, 0.0f, 0.0f, 0, 0.5f, false, 0.0f},
        {PtrId(0x2001), BuildingTypeId::Shop, 300.0f, 0.0f, 4, 0.5f, false, 100.0f},
    };
    unpolicedWorld.citizens = {MakeCitizen(1, 0.10f)};

    ShadowEngine e1;
    e1.Config().initialNetworkPct = 100.0f;
    e1.ProcessDailyTick(10, unpolicedWorld);
    const double unpolicedUsd = e1.Stats().totalSkimmedUsd;
    EXPECT_TRUE(unpolicedUsd > 0.0);

    MockShadowWorld policedWorld = unpolicedWorld;
    policedWorld.buildings.push_back(
        {PtrId(0x2002), BuildingTypeId::PoliceStation, 350.0f, 0.0f, 10, 0.8f, false, 0.0f});

    ShadowEngine e2;
    e2.Config().initialNetworkPct = 100.0f;
    e2.ProcessDailyTick(10, policedWorld);
    const double policedUsd = e2.Stats().totalSkimmedUsd;

    // Staffed police within 600m must suppress skimming by >= 75%
    EXPECT_TRUE(policedUsd <= unpolicedUsd * 0.26);
}

TEST_CASE(IdleVehicleSafetyFilterAndChopShop)
{
    MockShadowWorld world;
    world.buildings = {
        {PtrId(0x2000), BuildingTypeId::Living, 0.0f, 0.0f, 0, 0.5f, false, 0.0f},
        {PtrId(0x3000), BuildingTypeId::ConstructionOffice, 50.0f, 50.0f, 0, 0.5f, false, 0.0f},
    };
    world.citizens = {MakeCitizen(1, 0.10f)};

    // Vehicle 1: active on a line -> MUST NEVER BE TOUCHED
    VehicleView activeVeh{1, PtrId(0x4001), 5, 2000, 0.1f, PtrId(0x3000), BuildingTypeId::ConstructionOffice, true, true, false};
    // Vehicle 2: idle in CO, no line -> eligible after 14 days
    VehicleView idleVeh{2, PtrId(0x4002), 7, 2500, 0.2f, PtrId(0x3000), BuildingTypeId::ConstructionOffice, true, false, false};
    // Vehicle 3: idle in Technical Office, no line -> also eligible
    VehicleView techVeh{3, PtrId(0x4003), 8, 2500, 0.2f, PtrId(0x3001), BuildingTypeId::TechnicalOffice, true, false, false};
    // Vehicle 4: idle unowned vehicle in Car Factory / Vehicle Storage / Parking / Car Dealer lot -> also eligible
    VehicleView factoryVeh{4, PtrId(0x4004), 9, 3000, 0.0f, PtrId(0x3002), BuildingTypeId::Factory, true, false, false};
    VehicleView parkingVeh{5, PtrId(0x4005), 10, 3500, 0.0f, PtrId(0x3003), BuildingTypeId::Parking, true, false, false, true};
    VehicleView dealerVeh{6, PtrId(0x4006), 11, 3500, 0.0f, PtrId(0x3004), BuildingTypeId::CarDealer, true, false, false, true};
    VehicleView customsVeh{7, PtrId(0x4007), 12, 3500, 0.0f, PtrId(0x3005), BuildingTypeId::CustomHouse, true, false, false, true};
    EXPECT_TRUE(ShadowEngine::IsVehicleSafeForChopShop(techVeh));
    EXPECT_TRUE(ShadowEngine::IsVehicleSafeForChopShop(factoryVeh));
    EXPECT_TRUE(ShadowEngine::IsVehicleSafeForChopShop(parkingVeh));
    EXPECT_TRUE(ShadowEngine::IsVehicleSafeForChopShop(dealerVeh));
    EXPECT_TRUE(ShadowEngine::IsVehicleSafeForChopShop(customsVeh));
    EXPECT_TRUE(!ShadowEngine::IsVehicleSafeForChopShop(activeVeh));
    world.vehicles = {activeVeh, idleVeh};

    ShadowEngine engine;
    engine.Config().initialNetworkPct = 100.0f;
    engine.Config().minVehicleIdleDays = 14;

    // Seed citizen 1 as Tier 4 by running days or direct config; simulate 13 days first
    for (int day = 1; day <= 13; ++day)
    {
        engine.ProcessDailyTick(day, world);
    }
    EXPECT_EQ(world.strippedCount, 0);
    EXPECT_EQ(world.destroyedCount, 0);

    // Ensure citizen 1 reaches Tier 3+ via big shop skim, then hit day 14..20
    world.buildings.push_back({PtrId(0x2001), BuildingTypeId::Shop, 10.0f, 10.0f, 2, 0.5f, false, 5000.0f});
    engine.Config().skimmingRatePct = 50.0f;
    for (int day = 14; day <= 30; ++day)
    {
        engine.ProcessDailyTick(day, world);
    }

    // Active line vehicle must still exist untouched; idle vehicle was stripped or stolen
    EXPECT_TRUE(world.vehicles.size() >= 1u);
    EXPECT_EQ(world.vehicles[0].index, 1u);
    EXPECT_TRUE(world.strippedCount + world.destroyedCount >= 1);

    // Stripping is gated to vehicles with < 33% wear and tear
    MockShadowWorld wornWorld;
    wornWorld.buildings = {
        {PtrId(0x2000), BuildingTypeId::Living, 0.0f, 0.0f, 0, 0.5f, false, 0.0f},
        {PtrId(0x2001), BuildingTypeId::Shop, 10.0f, 10.0f, 2, 0.5f, false, 5000.0f},
        {PtrId(0x3000), BuildingTypeId::RoadDepot, 25.0f, 25.0f, 0, 0.5f, false, 0.0f},
    };
    wornWorld.citizens = {MakeCitizen(1, 0.10f)};
    VehicleView wornVeh{99, PtrId(0x4099), 7, 2500, 0.40f, PtrId(0x3000), BuildingTypeId::RoadDepot, true, false, false};
    wornWorld.vehicles = {wornVeh};
    ShadowEngine wornEngine;
    wornEngine.Config().initialNetworkPct = 100.0f;
    wornEngine.Config().minVehicleIdleDays = 1;
    wornEngine.Config().skimmingRatePct = 50.0f;
    for (int day = 1; day <= 30; ++day)
    {
        wornEngine.ProcessDailyTick(day, wornWorld);
        if (!wornEngine.GetTopCriminals(1).empty() && wornEngine.GetTopCriminals(1)[0].tier == 3)
        {
            break;
        }
    }
    EXPECT_TRUE(!wornEngine.GetTopCriminals(1).empty() && wornEngine.GetTopCriminals(1)[0].tier == 3);
    // Keep citizen at Tier 3 across 10 days; wornVeh (40% >= 33%) must never be stripped
    wornWorld.buildings[1].storedTonnes = 0.0f;
    for (int day = 31; day <= 40; ++day)
    {
        wornEngine.ProcessDailyTick(day, wornWorld);
    }
    EXPECT_EQ(wornWorld.strippedCount, 0);
}

TEST_CASE(CompetenceGatedPoliceBribery)
{
    MockShadowWorld world;
    BuildingView station{PtrId(0x5000), BuildingTypeId::PoliceStation, 0.0f, 0.0f, 4, 0.20f, false, 0.0f};
    world.buildings = {
        {PtrId(0x2000), BuildingTypeId::Living, 0.0f, 0.0f, 0, 0.5f, false, 0.0f},
        {PtrId(0x2001), BuildingTypeId::Shop, 20.0f, 20.0f, 2, 0.5f, false, 1000.0f},
        station,
    };

    CitizenView suspect = MakeCitizen(1, 0.10f);
    CitizenView officer = MakeCitizen(2, 0.20f);
    officer.workBuilding = station.handle;
    officer.workBuildingTypeId = BuildingTypeId::PoliceStation;
    world.citizens = {suspect, officer};

    ShadowEngine engine;
    engine.Config().initialNetworkPct = 100.0f;
    engine.Config().skimmingRatePct = 50.0f;
    // Build up suspect's Swiss bank USD
    for (int d = 1; d <= 10; ++d)
    {
        engine.ProcessDailyTick(d, world);
    }

    // Crime at 30% progress -> MUST NOT bribe yet (< 50% leverage)
    world.crimes = {{PtrId(0x9001), 4, 0.30f, suspect.handle, station.handle, nullptr}};
    engine.ProcessActiveCrimes(world);
    EXPECT_EQ(world.dismissedCrimes, 0);
    EXPECT_EQ(world.crimes.size(), 1u);

    // Crime reaches 55% progress with disloyal officer -> MUST bribe ($750) & dismiss
    world.crimes[0].investigationProgress = 0.55f;
    engine.ProcessActiveCrimes(world);
    EXPECT_EQ(world.dismissedCrimes, 1);
    EXPECT_EQ(world.crimes.size(), 0u);
    EXPECT_NEAR(engine.Stats().totalBribesUsd, 750.0, 0.01);
}

TEST_CASE(CorruptBureaucratGatekeeperAndParkingGate)
{
    MockShadowWorld world;
    BuildingView home{PtrId(0x2000), BuildingTypeId::Living, 0.0f, 0.0f, 0, 0.5f, false, 0.0f};
    BuildingView shop{PtrId(0x2001), BuildingTypeId::Shop, 10.0f, 10.0f, 2, 0.5f, false, 5000.0f};
    BuildingView co{PtrId(0x3000), BuildingTypeId::ConstructionOffice, 20.0f, 20.0f, 0, 0.5f, false, 0.0f};
    world.buildings = {home, shop, co};

    CitizenView criminal = MakeCitizen(1, 0.10f);
    criminal.hasFreeParkingAtHome = false; // No parking yet!
    world.citizens = {criminal};

    // Give an idle vehicle to steal once Tier 4 is reached
    world.vehicles = {{10, PtrId(0x4010), 42, 2000, 0.15f, co.handle, BuildingTypeId::ConstructionOffice, true, false, false}};
    world.vehicleTypes = {{42, 2000, true, true}};

    ShadowEngine engine;
    engine.Config().initialNetworkPct = 100.0f;
    engine.Config().skimmingRatePct = 50.0f;
    engine.Config().minVehicleIdleDays = 1;
    // Run until Tier 4+ steals the vehicle into chopShopLedger
    for (int d = 1; d <= 35 && engine.ChopShopLedger().empty(); ++d)
    {
        engine.ProcessDailyTick(d, world);
    }

    // Even if Kingpin/buyer has cash, without parking or corrupt official, chop-shop fencing waits
    // Now add parking + corrupt City Hall official
    world.citizens[0].hasFreeParkingAtHome = true;
    CitizenView official = MakeCitizen(2, 0.15f);
    official.workBuilding = PtrId(0x6000);
    official.workBuildingTypeId = BuildingTypeId::CityHall;
    world.citizens.push_back(official);

    // Run another tick -> Kingpin Western import or Chop-Shop fencing should spawn a car
    engine.ProcessDailyTick(40, world);
    EXPECT_TRUE(world.spawnedCars >= 1);
}

TEST_CASE(PrisonForfeitureAndTier5Jailbreak)
{
    MockShadowWorld world;
    BuildingView prison{PtrId(0x7000), BuildingTypeId::Prison, 50.0f, 50.0f, 6, 0.30f, false, 0.0f};
    world.buildings = {
        {PtrId(0x2000), BuildingTypeId::Living, 0.0f, 0.0f, 0, 0.5f, false, 0.0f},
        {PtrId(0x2001), BuildingTypeId::Shop, 10.0f, 10.0f, 2, 0.5f, false, 20000.0f},
        prison,
    };
    CitizenView kingpin = MakeCitizen(1, 0.05f);
    kingpin.hasPersonalCar = true;
    world.citizens = {kingpin};

    ShadowEngine engine;
    engine.Config().initialNetworkPct = 100.0f;
    engine.Config().skimmingRatePct = 50.0f;
    // Accumulate >= $35,000 so after 50% forfeiture, still Tier 5 (>= $15,000) & >= $2,500
    for (int d = 1; d <= 60; ++d)
    {
        engine.ProcessDailyTick(d, world);
    }
    EXPECT_TRUE(engine.Criminals().at(1).swissBankUsd >= 35000.0);

    // Incarcerate kingpin
    world.citizens[0].inPrison = true;
    engine.ProcessDailyTick(61, world);

    // Should impound personal car, forfeit 50% USD, AND trigger Tier 5 jailbreak + HUD alert!
    EXPECT_EQ(world.impoundedCars, 1);
    EXPECT_EQ(world.releasedPrisoners, 1);
    EXPECT_EQ(world.jailbreakAlerts, 1);
    EXPECT_EQ(engine.Stats().totalJailbreaks, 1u);
}

TEST_CASE(BinarySidecarSaveLoadRoundTrip)
{
    const auto tmpBin = std::filesystem::temp_directory_path() / "shadow_test_state.bin";
    std::filesystem::remove(tmpBin);

    MockShadowWorld world;
    world.buildings = {
        {PtrId(0x2000), BuildingTypeId::Living, 0.0f, 0.0f, 0, 0.5f, false, 0.0f},
        {PtrId(0x2001), BuildingTypeId::Shop, 10.0f, 10.0f, 2, 0.5f, false, 1000.0f},
    };
    world.citizens = {MakeCitizen(1, 0.10f)};

    ShadowEngine engine;
    engine.Config().initialNetworkPct = 100.0f;
    engine.ProcessDailyTick(50, world);
    EXPECT_TRUE(engine.SaveState(tmpBin.wstring()));

    ShadowEngine restored;
    EXPECT_TRUE(restored.LoadState(tmpBin.wstring()));
    EXPECT_EQ(restored.Stats().lastProcessedDay, 50);
    EXPECT_EQ(restored.Criminals().size(), engine.Criminals().size());
    EXPECT_NEAR(restored.Stats().totalSkimmedUsd, engine.Stats().totalSkimmedUsd, 0.001);

    std::filesystem::remove(tmpBin);
}

TEST_CASE(MinistryDirectiveResearchSync)
{
    ShadowEngine engine;
    int32_t mask = -1;

    // Initial state: no directive researched -> keeps default (1)
    EXPECT_EQ(engine.SyncDirectiveFromResearch(mask, false, false, false), 0);
    EXPECT_EQ(engine.Config().directive, 1);
    EXPECT_EQ(mask, 0);

    // Player researches Directive 2 (Anti-Smuggling Taskforce)
    EXPECT_EQ(engine.SyncDirectiveFromResearch(mask, false, false, true), 0);
    EXPECT_EQ(engine.Config().directive, 2);
    EXPECT_EQ(mask, 4);

    // Player later researches Directive 0 (Corrupt Tolerance) -> must reset bit 2 (4)
    const int32_t toReset = engine.SyncDirectiveFromResearch(mask, true, false, true);
    EXPECT_EQ(toReset, 4);
    EXPECT_EQ(engine.Config().directive, 0);
    EXPECT_EQ(mask, 1);
}

TEST_CASE(AsyncMutationComputeAndBoundedApply)
{
    MockShadowWorld world;
    world.buildings = {
        {PtrId(0x2000), BuildingTypeId::Living, 0.0f, 0.0f, 0, 0.5f, false, 0.0f},
        {PtrId(0x2001), BuildingTypeId::Shop, 100.0f, 100.0f, 4, 0.5f, false, 500.0f},
        {PtrId(0x3000), BuildingTypeId::ConstructionOffice, 50.0f, 50.0f, 0, 0.5f, false, 0.0f},
    };
    world.citizens = {MakeCitizen(1, 0.10f), MakeCitizen(2, 0.15f)};
    world.vehicles = {
        {1, PtrId(0x4001), 7, 2500, 0.1f, PtrId(0x3000), BuildingTypeId::ConstructionOffice, true, false, false}};

    WorldSnapshot snap;
    snap.currentDay = 10;
    snap.citizens = world.citizens;
    snap.buildings = world.buildings;
    snap.vehicles = world.vehicles;

    ShadowEngine engine;
    engine.Config().initialNetworkPct = 100.0f;
    engine.Config().skimmingRatePct = 10.0f; // yields >= 1.0 stash_unit on first tick to trigger enrichment
    const auto batch = engine.ComputeDailyMutations(snap);
    EXPECT_TRUE(!batch.empty());
    EXPECT_EQ(engine.Stats().activeCriminals, 2u);
    EXPECT_EQ(engine.Stats().trackedIdleVehicles, 1u);
    EXPECT_EQ(engine.Stats().tierCounts[0] + engine.Stats().tierCounts[1] + engine.Stats().tierCounts[2] +
                  engine.Stats().tierCounts[3] + engine.Stats().tierCounts[4],
              2u);

    // Apply in 2 bounded chunks (simulating rate-limited main-thread commit)
    const size_t half = batch.size() / 2;
    std::vector<ShadowMutation> part1(batch.begin(), batch.begin() + static_cast<ptrdiff_t>(half));
    std::vector<ShadowMutation> part2(batch.begin() + static_cast<ptrdiff_t>(half), batch.end());
    ShadowEngine::ApplyMutations(part1, world);
    ShadowEngine::ApplyMutations(part2, world);
    EXPECT_TRUE(world.deductedGoodsTotal > 0.0f);
    EXPECT_TRUE(world.enrichedCalls >= 1);
}

TEST_CASE(LargeScaleSpatialGridPerformance)
{
    WorldSnapshot snap;
    snap.currentDay = 1;
    snap.buildings.reserve(1000);
    for (int i = 0; i < 650; ++i)
    {
        snap.buildings.push_back({PtrId(0x100000 + i), BuildingTypeId::Living, static_cast<float>((i % 40) * 200), static_cast<float>((i / 40) * 200), 0, 0.5f, false, 0.0f});
    }
    for (int i = 0; i < 325; ++i)
    {
        snap.buildings.push_back({PtrId(0x200000 + i), BuildingTypeId::Shop, static_cast<float>((i % 25) * 320), static_cast<float>((i / 25) * 320), 4, 0.5f, false, 200.0f});
    }
    for (int i = 0; i < 25; ++i)
    {
        snap.buildings.push_back({PtrId(0x300000 + i), BuildingTypeId::PoliceStation, static_cast<float>((i % 5) * 1500), static_cast<float>((i / 5) * 1500), 10, 0.7f, false, 0.0f});
    }

    snap.citizens.reserve(20000);
    for (uint32_t i = 0; i < 20000; ++i)
    {
        CitizenView c = MakeCitizen(i, static_cast<float>(i % 100) / 100.0f);
        c.homeBuilding = snap.buildings[i % 650].handle;
        snap.citizens.push_back(c);
    }

    ShadowEngine engine;
    const auto batch = engine.ComputeDailyMutations(snap);
    // Happy, well-fed, employed population scales below base 12% (only outcasts/hardened criminals)
    EXPECT_TRUE(engine.Stats().activeCriminals >= 800u && engine.Stats().activeCriminals <= 1200u);
    EXPECT_TRUE(!batch.empty());
}

TEST_CASE(HardshipSpikesCrimeAndGoodTimesSuppressIt)
{
    auto makePop = [](float food, float happiness, bool hasJob)
    {
        WorldSnapshot s;
        s.currentDay = 1;
        s.buildings = {
            {PtrId(0x2000), BuildingTypeId::Living, 0.0f, 0.0f, 0, 0.5f, false, 0.0f},
            {PtrId(0x2001), BuildingTypeId::Shop, 100.0f, 0.0f, 4, 0.5f, false, 5000.0f},
        };
        for (uint32_t i = 0; i < 100; ++i)
        {
            CitizenView c = MakeCitizen(i, 0.65f);
            c.food = food;
            c.happiness = happiness;
            c.hasJob = hasJob;
            s.citizens.push_back(c);
        }
        return s;
    };

    ShadowEngine goodEngine;
    const auto goodSnap = makePop(0.90f, 0.85f, true);
    goodEngine.ComputeDailyMutations(goodSnap);

    ShadowEngine crisisEngine;
    const auto crisisSnap = makePop(0.15f, 0.25f, false);
    crisisEngine.ComputeDailyMutations(crisisSnap);

    // Starving + unemployed crisis must recruit substantially more criminals than prosperous times
    EXPECT_TRUE(crisisEngine.Stats().activeCriminals >= goodEngine.Stats().activeCriminals * 3u);
    EXPECT_TRUE(goodEngine.Stats().totalSkimmedUsd < 1.0); // Loyal, well-fed, employed Tier 1s lay low
    EXPECT_TRUE(crisisEngine.Stats().totalSkimmedUsd > 100.0);
}

TEST_CASE(KingpinVirtualFleetSnowball)
{
    MockShadowWorld world;
    // Nearby shop lets Kingpin build initial wealth; distant warehouse at 2,500m is initially out of foot range (1,200m)
    world.buildings = {
        {PtrId(0x2000), BuildingTypeId::Living, 0.0f, 0.0f, 0, 0.5f, false, 0.0f},
        {PtrId(0x2001), BuildingTypeId::Shop, 100.0f, 0.0f, 4, 0.5f, false, 50000.0f},
        {PtrId(0x2002), BuildingTypeId::Storage, 2500.0f, 0.0f, 0, 0.5f, false, 50000.0f},
    };
    world.citizens = {MakeCitizen(1, 0.05f)};

    ShadowEngine engine;
    engine.Config().initialNetworkPct = 100.0f;
    engine.Config().skimmingRatePct = 50.0f;

    // Accumulate wealth past $18,000 so Kingpin buys virtual smuggling trucks
    for (int d = 1; d <= 20; ++d)
    {
        engine.ProcessDailyTick(d, world);
    }
    const uint16_t fleet = engine.Criminals().at(1).virtualFleetSize;
    EXPECT_TRUE(fleet >= 1);
    EXPECT_EQ(engine.Stats().totalVirtualFleet, static_cast<uint64_t>(fleet));

    // Remove nearby shop; Kingpin's virtual fleet (+1,500m/truck) must now reach the distant warehouse at 2,500m!
    world.buildings[1].storedTonnes = 0.0f;
    const double beforeUsd = engine.Stats().totalSkimmedUsd;
    const float beforeRemoteTonnes = world.buildings[2].storedTonnes;
    engine.ProcessDailyTick(21, world);

    EXPECT_TRUE(world.buildings[2].storedTonnes < beforeRemoteTonnes);
    EXPECT_TRUE(engine.Stats().totalSkimmedUsd > beforeUsd);
}

TEST_CASE(CriminalCircumventsParkingLimiterWhenSlotOpen)
{
    MockShadowWorld world;
    BuildingView home{PtrId(0x2000), BuildingTypeId::Living, 0.0f, 0.0f, 0, 0.5f, false, 0.0f, false};
    BuildingView shop{PtrId(0x2001), BuildingTypeId::Shop, 10.0f, 10.0f, 2, 0.5f, false, 5000.0f, false};
    // Parking lot within 450m has a free physical slot, even though citizen's own hasFreeParkingAtHome is false
    BuildingView parking{PtrId(0x2002), BuildingTypeId::Parking, 200.0f, 0.0f, 0, 0.5f, false, 0.0f, true};
    world.buildings = {home, shop, parking};

    CitizenView kingpin = MakeCitizen(1, 0.05f);
    kingpin.hasFreeParkingAtHome = false;
    world.citizens = {kingpin};
    world.vehicleTypes = {{42, 2000, true, true}};

    ShadowEngine engine;
    engine.Config().initialNetworkPct = 100.0f;
    engine.Config().skimmingRatePct = 50.0f;
    for (int d = 1; d <= 30 && world.spawnedCars == 0; ++d)
    {
        engine.ProcessDailyTick(d, world);
    }
    EXPECT_TRUE(world.spawnedCars >= 1);
}

TEST_CASE(NonPersonalVehiclesExportOrConvertToSanitationFleet)
{
    MockShadowWorld world;
    BuildingView home{PtrId(0x2000), BuildingTypeId::Living, 0.0f, 0.0f, 0, 0.5f, false, 0.0f, false};
    BuildingView shop{PtrId(0x2001), BuildingTypeId::Shop, 10.0f, 10.0f, 2, 0.5f, false, 15000.0f, false};
    BuildingView techOffice{PtrId(0x2002), BuildingTypeId::TechnicalOffice, 30.0f, 0.0f, 0, 0.5f, false, 0.0f, false};
    BuildingView railCo{PtrId(0x2003), BuildingTypeId::ConstructionOfficeRail, 40.0f, 0.0f, 0, 0.5f, false, 0.0f, false};
    world.buildings = {home, shop, techOffice, railCo};

    // Citizen 0 = Tier 4+ thief, Citizen 1 = Speculator buyer who must NOT receive a garbage truck as personal car
    world.citizens = {MakeCitizen(0, 0.05f), MakeCitizen(1, 0.25f)};
    // Vehicle 1: garbage truck in Technical Office (not personal car)
    VehicleView garbageTruck{1, PtrId(0x4001), 99, 10000, 0.1f, PtrId(0x2002), BuildingTypeId::TechnicalOffice, true, false, false, false};
    // Vehicle 2: rail track builder in Rail CO (not personal car, special rail equipment -> virtual export)
    VehicleView railBuilder{2, PtrId(0x4002), 100, 20000, 0.5f, PtrId(0x2003), BuildingTypeId::ConstructionOfficeRail, true, false, false, false};
    world.vehicles = {garbageTruck, railBuilder};

    ShadowEngine engine;
    engine.Config().initialNetworkPct = 100.0f;
    engine.Config().minVehicleIdleDays = 15;
    engine.Config().skimmingRatePct = 50.0f;

    for (int d = 1; d <= 30; ++d)
    {
        engine.ProcessDailyTick(d, world);
    }

    // Must never put non-personal trucks/rail equipment into chop-shop personal-car ledger
    EXPECT_EQ(engine.ChopShopLedger().size(), 0u);
    EXPECT_EQ(world.spawnedCars, 0);
    // Technical office truck converted into sanitation-camouflaged virtual fleet
    EXPECT_TRUE(engine.Stats().totalVirtualFleet >= 1u);
    const uint32_t totalSanitationCamo =
        engine.Criminals().at(0).sanitationCamoTrucks + engine.Criminals().at(1).sanitationCamoTrucks;
    EXPECT_TRUE(totalSanitationCamo >= 1u);
    // Rail vehicle was stolen and virtually exported for condition-scaled USD (< retail $20,000)
    EXPECT_TRUE(engine.Stats().totalVehiclesStolen >= 1u);
}

int main()
{
    return ShadowTest::RunAll();
}
