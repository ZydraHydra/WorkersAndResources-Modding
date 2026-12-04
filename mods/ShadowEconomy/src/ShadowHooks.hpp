#pragma once

#include "ShadowEngine.hpp"
#include "grml_api.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <windows.h>

namespace ShadowEconomy
{

struct HookRuntimeStatus
{
    bool offsetsResolved = false;
    bool simStepHooked = false;
    bool fopenHooked = false;
    bool createFileWHooked = false;
    bool getStringHooked = false;
    bool saveCallbacksRegistered = false;
    bool familyRemittancesDetected = false;
    bool inGame = false;
    bool crimeAndJusticeEnabled = true;
    uint32_t resolvedOptionalCount = 0;
    uint32_t totalOptionalCount = 0;
    uint32_t researchNodesFound = 0;
    std::string activeSaveName;

    // Live pipeline & diagnostic counters (shown in collapsible Dev / Debug)
    uint32_t lastSnapCitizens = 0;
    uint32_t lastSnapBuildings = 0;
    uint32_t lastSnapSkimTargets = 0;
    uint32_t lastSnapVehicles = 0;
    uint32_t lastSnapCrimes = 0;
    uint32_t pendingMutations = 0;
    double lastCaptureMs = 0.0;
    double lastWorkerMs = 0.0;
    double lastCommitMs = 0.0;
    double peakSimStepMs = 0.0;
    uint32_t pipeStage = 0; // 0=Idle, 1=CapBld, 2=CapCit, 3=CapVeh, 4=Computing, 5=Committing
};

struct ShadowAlertEntry
{
    int32_t day = 0;
    std::string title;
    std::string body;
};

class ShadowRuntime
{
public:
    static ShadowRuntime& Instance();

    void Initialize(const GrmlHostApi* host);
    void Shutdown();

    ShadowConfig GetConfigCopy() const;
    void UpdateConfig(const ShadowConfig& cfg);
    ShadowStats GetStatsCopy() const;
    std::vector<CriminalSummary> GetTopCriminalsCopy() const;
    HookRuntimeStatus GetStatusCopy() const;

    void SaveConfigToIni();
    void ResetConfigToDefaults();
    void TriggerManualDailyTick();
    void PushUiAlert(const wchar_t* title, const wchar_t* body);
    std::vector<ShadowAlertEntry> GetRecentAlertsCopy() const;

    const std::wstring& IniPath() const { return m_iniPath; }

private:
    enum class PipeStage : uint32_t
    {
        Idle = 0,
        CapturingBuildings = 1,
        CapturingCitizens = 2,
        CapturingVehicles = 3,
        Computing = 4,
        Committing = 5
    };

    ShadowRuntime() = default;

    static void GRML_CALL OnPostScan(void* userData);
    static void GRML_CALL OnSaveLoad(const wchar_t* saveDir, void* userData);
    static void GRML_CALL OnSaveUnload(const wchar_t* saveDir, void* userData);
    static void GRML_CALL OnSaveWrite(const wchar_t* saveDir, void* userData);

    static void __fastcall HookedSimStep(void* worldPtr, float dt);
    static FILE* __cdecl HookedFopen(const char* filename, const char* mode);
    static HANDLE WINAPI HookedCreateFileW(
        LPCWSTR lpFileName,
        DWORD dwDesiredAccess,
        DWORD dwShareMode,
        LPSECURITY_ATTRIBUTES lpSecurityAttributes,
        DWORD dwCreationDisposition,
        DWORD dwFlagsAndAttributes,
        HANDLE hTemplateFile);
    static const wchar_t* __fastcall HookedGetString(void* selfPtr, int32_t stringId);

    void StartWorkerThread();
    void StopWorkerThread();
    void WorkerThreadMain(std::stop_token st);

    void InstallResearchHooks();
    void SyncInGameResearchDirectives();
    void AdvancePipeline(void* worldPtr, int32_t currentDay);
    void ResetSessionState(bool clearSidecarAndName);
    void ApplySaveLoadFromDir(const wchar_t* saveDir);
    void ConsumeDeferredSaveLoad();
    void ClearStagingAndCommitOnSimThread();

    std::wstring BuildSidecarPath(const wchar_t* saveDir) const;

    const GrmlHostApi* m_host = nullptr;
    mutable std::mutex m_engineMutex;
    ShadowEngine m_engine;
    HookRuntimeStatus m_status;
    std::wstring m_iniPath;
    std::wstring m_pluginDir;
    std::wstring m_currentSidecarPath;

    using SimStepFn = void(__fastcall*)(void* worldPtr, float dt);
    using FopenFn = FILE*(__cdecl*)(const char* filename, const char* mode);
    using CreateFileWFn = HANDLE(WINAPI*)(
        LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
    using GetStringFn = const wchar_t*(__fastcall*)(void* selfPtr, int32_t stringId);

    SimStepFn m_origSimStep = nullptr;
    FopenFn m_origFopen = nullptr;
    CreateFileWFn m_origCreateFileW = nullptr;
    GetStringFn m_origGetString = nullptr;

    uintptr_t m_addrInGameFlag = 0;
    uintptr_t m_addrGameDateDay = 0;
    uintptr_t m_addrPersonVector = 0;
    uintptr_t m_addrBuildingsVector = 0;
    uintptr_t m_offWorldVehicles = 0;
    uintptr_t m_addrPlayerTreasury = 0;
    uintptr_t m_addrWorldCrimeCasesOff = 0;
    uintptr_t m_addrCrimeCommit = 0;
    uintptr_t m_addrCrimeDeleteCase = 0;
    uintptr_t m_addrDiscardVehicleUncredited = 0;
    uintptr_t m_addrDrainVehDeleteQueue = 0;
    uintptr_t m_addrCreateVehicle = 0;
    uintptr_t m_addrPersonalCarAssign = 0;
    uintptr_t m_addrDetachPersonalCar = 0;
    uintptr_t m_addrNotifMsgInit = 0;
    uintptr_t m_addrNotifRebuildPopups = 0;
    uintptr_t m_addrGameOperatorNew = 0;
    uintptr_t m_addrNotifVecInsert = 0;
    uintptr_t m_offWorldNotifVec = 0;
    uintptr_t m_addrResearchManager = 0;
    uintptr_t m_addrResourceVector = 0;
    uintptr_t m_resStride = 0x380;
    uintptr_t m_offWorldCrimeEnabled = 0;

    int32_t m_prevResearchMask = -1;
    uint32_t m_researchSyncCounter = 0;
    int32_t m_lastScheduledDay = -1;
    std::atomic<bool> m_manualTickRequested{false};
    std::atomic<uint64_t> m_saveGeneration{0};
    std::atomic<bool> m_resetRequested{false};
    std::atomic<uint64_t> m_lastSaveLoadMs{0};
    bool m_wasInGame = false;
    void* m_lastWorldPtr = nullptr;
    std::wstring m_pendingLoadSaveDir;
    uint64_t m_pendingLoadTickMs = 0;

    // Time-sliced snapshot staging (accessed only from main sim_step thread while Capturing)
    PipeStage m_stage = PipeStage::Idle;
    WorldSnapshot m_stagingSnap;
    std::vector<VehicleTypeView> m_cachedVehicleTypes;
    bool m_vehicleTypesCached = false;
    int32_t m_lastVehicleTypeScanDay = -1000;
    struct CachedBuildingStatic
    {
        int32_t typeId = -1;
        float x = 0.0f;
        float z = 0.0f;
        bool isSkimCandidate = false;
        bool isParking = false;
        bool scanWorkers = false;
        bool isRelevant = false;
    };
    std::unordered_map<uintptr_t, CachedBuildingStatic> m_buildingMetaCache;
    std::vector<uintptr_t> m_relevantBuildingPtrs;
    size_t m_lastBuildingCount = 0;
    int32_t m_lastBuildingScanDay = -1000;
    bool m_buildingFullScanActive = false;
    std::unordered_map<void*, std::pair<void*, int32_t>> m_stagingWorkMap;
    size_t m_captureCursor = 0;
    double m_captureAccumMs = 0.0;
    bool m_stagingForced = false;

    // Worker & commit coordination
    std::jthread m_worker;
    std::mutex m_workerMutex;
    std::condition_variable m_workerCv;
    bool m_jobPending = false;
    bool m_jobForced = false;
    uint64_t m_jobGeneration = 0;
    WorldSnapshot m_workerJobSnap;
    std::vector<ShadowMutation> m_readyMutations;
    bool m_mutationsReady = false;
    double m_completedWorkerMs = 0.0;

    std::vector<ShadowMutation> m_commitQueue;
    size_t m_commitCursor = 0;

    std::vector<ShadowAlertEntry> m_recentAlerts;
};

} // namespace ShadowEconomy
