#include "field_hook.hpp"

#include "config.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <atomic>
#include <cstdio>

#include <MinHook.h>

#include "embedded_offsets.hpp"
#include "grml_api.h"
#include "wrsr/game_signatures.hpp"
#include "wrsr/logger.hpp"
#include "wrsr/offsets.hpp"
#include "wrsr/pe_utils.hpp"

namespace lpg::hook
{

namespace
{

using SimStepFn = void(__fastcall*)(void* gameObj);

struct Bindings
{
    uint8_t* buildingsVecPtr{nullptr};
    uint32_t offBldDesc{0x318};
    uint32_t offDescType{0x368};
    int32_t  fieldBuildingType{8};
    uint32_t offBldMaxWorkers{0x0DEC};
};

const GrmlHostApi*      g_host{nullptr};
SimStepFn               g_origSimStep{nullptr};
void*                   g_simStepTarget{nullptr};
bool                    g_standaloneMinHookInit{false};
const volatile uint8_t* g_inGameFlag{nullptr};
double                  g_qpcInvFreqMs{0.0};

Bindings g_bindings{};

std::atomic<HookStatus> g_status{HookStatus::Pending};
char                    g_statusText[192] = "Pending GRML post-scan offset resolution...";

std::atomic<uint64_t> g_lastScanTickMs{0};
std::atomic<bool>     g_scanRequested{false};
std::atomic<uint32_t> g_lastFieldCount{0};
std::atomic<uint32_t> g_lastDisabledCount{0};
std::atomic<uint64_t> g_totalDisabledCount{0};
std::atomic<uint64_t> g_totalScans{0};
std::atomic<uint64_t> g_lastScanQpcTicks{0};

void setStatus(HookStatus st, const char* msg) noexcept
{
    g_status.store(st, std::memory_order_release);
    std::snprintf(g_statusText, sizeof(g_statusText), "%s", msg ? msg : "");
}

uint8_t* resolveRip(const uint8_t* instr, uint32_t dispOff, uint32_t nextIpOff) noexcept
{
    if (!instr)
        return nullptr;
    const int32_t disp = *reinterpret_cast<const int32_t*>(instr + dispOff);
    return const_cast<uint8_t*>(instr + nextIpOff + disp);
}

// Pure-SEH helper: read a single byte safely.
bool sehReadByte(const volatile uint8_t* ptr, uint8_t& out) noexcept
{
    if (!ptr)
        return false;
    __try
    {
        out = *ptr;
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

// Pure-SEH helper: iterate buildings_vector, match BUILDINGTYPE_FIELD, and set max workers to 0.
bool sehScanFields(const Bindings& b, uint32_t& outTotalFields, uint32_t& outDisabledNow) noexcept
{
    outTotalFields = 0;
    outDisabledNow = 0;
    if (!b.buildingsVecPtr)
        return false;

    __try
    {
        uintptr_t* beg = *reinterpret_cast<uintptr_t* const*>(b.buildingsVecPtr + 0x00);
        uintptr_t* end = *reinterpret_cast<uintptr_t* const*>(b.buildingsVecPtr + 0x08);
        if (!beg || !end || end < beg)
            return false;

        const ptrdiff_t count = end - beg;
        if (count < 0 || count > 500000)
            return false;

        for (ptrdiff_t i = 0; i < count; ++i)
        {
            uint8_t* bld = reinterpret_cast<uint8_t*>(beg[i]);
            if (!bld)
                continue;

            uint8_t* desc = *reinterpret_cast<uint8_t* const*>(bld + b.offBldDesc);
            if (!desc)
                continue;

            const int32_t btype = *reinterpret_cast<const int32_t*>(desc + b.offDescType);
            if (btype != b.fieldBuildingType)
                continue;

            ++outTotalFields;

            int32_t* maxWorkers = reinterpret_cast<int32_t*>(bld + b.offBldMaxWorkers);
            if (*maxWorkers > 0)
            {
                *maxWorkers = 0;
                ++outDisabledNow;
            }
        }
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

void loadModSpecificOffsets(const char* profileName) noexcept
{
    if (!wrsr::generated::kEmbeddedOffsetsIni)
        return;

    auto doc = wrsr::offsets::OffsetDocument::parse(wrsr::generated::kEmbeddedOffsetsIni);
    if (!doc)
        return;

    std::string section = "profile.";
    section += (profileName && profileName[0] != '\0') ? profileName : "default";

    if (auto val = doc->getU32(section, "field_building_type"))
    {
        g_bindings.fieldBuildingType = static_cast<int32_t>(*val);
    }
    else if (auto defVal = doc->getU32("profile.default", "field_building_type"))
    {
        g_bindings.fieldBuildingType = static_cast<int32_t>(*defVal);
    }

    if (auto val = doc->getU32(section, "bld_max_workers_off"); val && *val != 0)
    {
        g_bindings.offBldMaxWorkers = *val;
    }
    else if (auto defVal = doc->getU32("profile.default", "bld_max_workers_off"); defVal && *defVal != 0)
    {
        g_bindings.offBldMaxWorkers = *defVal;
    }
}

void __fastcall detourSimStep(void* gameObj)
{
    if (g_origSimStep)
    {
        g_origSimStep(gameObj);
    }

    const bool manual  = g_scanRequested.exchange(false, std::memory_order_acq_rel);
    const bool enabled = Config::get().isEnabled();
    if (!enabled && !manual)
        return;

    const uint64_t nowMs       = GetTickCount64();
    const uint64_t lastMs      = g_lastScanTickMs.load(std::memory_order_relaxed);
    const uint64_t intervalMs  = static_cast<uint64_t>(Config::get().scanIntervalSec()) * 1000ULL;
    if (!manual && (nowMs - lastMs) < intervalMs)
        return;

    uint8_t inGame = 0;
    if (!g_inGameFlag || !sehReadByte(g_inGameFlag, inGame) || inGame == 0)
        return;

    g_lastScanTickMs.store(nowMs, std::memory_order_relaxed);

    LARGE_INTEGER t0{};
    QueryPerformanceCounter(&t0);

    uint32_t totalFields = 0;
    uint32_t disabledNow = 0;
    if (sehScanFields(g_bindings, totalFields, disabledNow))
    {
        g_lastFieldCount.store(totalFields, std::memory_order_relaxed);
        g_lastDisabledCount.store(disabledNow, std::memory_order_relaxed);
        if (disabledNow > 0)
        {
            g_totalDisabledCount.fetch_add(disabledNow, std::memory_order_relaxed);
        }
        g_totalScans.fetch_add(1, std::memory_order_relaxed);
    }

    LARGE_INTEGER t1{};
    QueryPerformanceCounter(&t1);
    const int64_t deltaTicks = t1.QuadPart - t0.QuadPart;
    g_lastScanQpcTicks.store(static_cast<uint64_t>(deltaTicks > 0 ? deltaTicks : 0), std::memory_order_relaxed);

    if (g_host && g_host->ui && g_host->ui->ReportHookTiming && g_qpcInvFreqMs > 0.0)
    {
        const double elapsedMs = static_cast<double>(deltaTicks) * g_qpcInvFreqMs;
        g_host->ui->ReportHookTiming("zydrahydra.lpg_mechanisierung", "SimStepScan", 1, elapsedMs);
    }
}

void initQpc() noexcept
{
    LARGE_INTEGER freq{};
    if (QueryPerformanceFrequency(&freq) && freq.QuadPart > 0)
    {
        g_qpcInvFreqMs = 1000.0 / static_cast<double>(freq.QuadPart);
    }
}

} // namespace

void installAfterScan(const GrmlHostApi* host) noexcept
{
    g_host = host;
    initQpc();

    if (!host || !host->ResolveNamedOffset || !host->hooks || !host->hooks->CreateHook || !host->hooks->EnableHook)
    {
        setStatus(HookStatus::MissingOffsets, "Disabled: GRML host API missing required hook/offset functions");
        return;
    }

    uintptr_t inGameAddr  = 0;
    uintptr_t simStepAddr = 0;
    uintptr_t bldVecAddr  = 0;

    const bool hasInGame  = host->ResolveNamedOffset("in_game_flag", &inGameAddr) != 0 && inGameAddr != 0;
    const bool hasSimStep = host->ResolveNamedOffset("sim_step", &simStepAddr) != 0 && simStepAddr != 0;
    const bool hasBldVec  = host->ResolveNamedOffset("buildings_vector", &bldVecAddr) != 0 && bldVecAddr != 0;

    if (!hasInGame || !hasSimStep || !hasBldVec)
    {
        if (host->Log)
        {
            host->Log(GRML_LOG_WARN, "zydrahydra.lpg_mechanisierung",
                      "Missing required grml_offsets.ini symbols (in_game_flag=%d, sim_step=%d, buildings_vector=%d)",
                      hasInGame ? 1 : 0, hasSimStep ? 1 : 0, hasBldVec ? 1 : 0);
        }
        setStatus(HookStatus::MissingOffsets, "Disabled: missing required grml_offsets.ini symbols");
        return;
    }

    g_inGameFlag               = reinterpret_cast<const volatile uint8_t*>(inGameAddr);
    g_bindings.buildingsVecPtr = reinterpret_cast<uint8_t*>(bldVecAddr);

    if (host->wrsr && host->wrsr->GetOffsets)
    {
        GrmlWrsrOffsets wrsrOff{};
        wrsrOff.abi_version = GRML_API_VERSION;
        wrsrOff.struct_size = sizeof(GrmlWrsrOffsets);
        if (host->wrsr->GetOffsets(&wrsrOff) != 0)
        {
            if (wrsrOff.bld_desc_off != 0)
                g_bindings.offBldDesc = wrsrOff.bld_desc_off;
            if (wrsrOff.desc_type_off != 0)
                g_bindings.offDescType = wrsrOff.desc_type_off;
        }
    }

    const char* gameVer = nullptr;
    if (host->GetGameInfo)
    {
        GrmlGameInfo gi{};
        gi.abi_version = GRML_API_VERSION;
        gi.struct_size = sizeof(GrmlGameInfo);
        if (host->GetGameInfo(&gi) != 0)
        {
            gameVer = gi.game_version;
        }
    }
    loadModSpecificOffsets(gameVer);

    g_simStepTarget = reinterpret_cast<void*>(simStepAddr);
    if (host->hooks->CreateHook("zydrahydra.lpg_mechanisierung",
                                "SimStep",
                                g_simStepTarget,
                                reinterpret_cast<void*>(&detourSimStep),
                                reinterpret_cast<void**>(&g_origSimStep)) == 0 ||
        host->hooks->EnableHook(g_simStepTarget) == 0)
    {
        if (host->Log)
        {
            host->Log(GRML_LOG_ERROR, "zydrahydra.lpg_mechanisierung", "Failed to hook sim_step");
        }
        setStatus(HookStatus::HookError, "Error: failed to install sim_step hook");
        return;
    }

    setStatus(HookStatus::Active, "Active — LPG-Mechanisierung field scanner armed");
    if (host->Log)
    {
        host->Log(GRML_LOG_INFO, "zydrahydra.lpg_mechanisierung",
                  "Hooks active (buildingsVec=0x%p, fieldType=%d, maxWorkersOff=0x%X, descTypeOff=0x%X)",
                  g_bindings.buildingsVecPtr,
                  g_bindings.fieldBuildingType,
                  g_bindings.offBldMaxWorkers,
                  g_bindings.offDescType);
    }
}

bool installStandalone() noexcept
{
    initQpc();

    const auto exe = wrsr::pe::getMainModuleRange();
    if (!exe.base || exe.size == 0)
    {
        setStatus(HookStatus::MissingOffsets, "Standalone: failed to locate SOVIET64.exe");
        return false;
    }

    if (auto gameCtx = wrsr::game::GameContext::initialize(exe.base, exe.size, wrsr::generated::kEmbeddedOffsetsIni))
    {
        if (gameCtx->layout.bldDescOff != 0)
            g_bindings.offBldDesc = gameCtx->layout.bldDescOff;
        if (gameCtx->layout.descTypeOff != 0)
            g_bindings.offDescType = gameCtx->layout.descTypeOff;

        int32_t fieldType = 0;
        if (gameCtx->profile.getI32("field_building_type", fieldType))
            g_bindings.fieldBuildingType = fieldType;

        uint32_t maxWorkersOff = 0;
        if (gameCtx->profile.getU32("bld_max_workers_off", maxWorkersOff) && maxWorkersOff != 0)
            g_bindings.offBldMaxWorkers = maxWorkersOff;
    }
    else
    {
        loadModSpecificOffsets("default");
    }
    const auto text     = wrsr::pe::getSectionRange(exe.base, ".text");
    uint8_t*   scanBase = text.base ? text.base : exe.base;
    size_t     scanSize = text.base ? text.size : exe.size;

    const uint8_t* inGameSite = wrsr::pe::aobScanStr(
        scanBase, scanSize,
        "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 44 38 35 ?? ?? ?? ?? 0F 84 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8");
    const uint8_t* bldSite = wrsr::pe::aobScanStr(
        scanBase, scanSize,
        "48 8B 0D ?? ?? ?? ?? 4C 8B 15 ?? ?? ?? ?? 49 2B CA 48 C1 F9 03 48 63 D1 F3 0F 10 0D");

    if (!inGameSite || !bldSite)
    {
        wrsr::log::warn("Standalone AOB scan missing required sites (inGame=%p, bldSite=%p)", inGameSite, bldSite);
        setStatus(HookStatus::MissingOffsets, "Disabled: standalone AOB scan failed");
        return false;
    }

    uint8_t* inGameAddr        = resolveRip(inGameSite, 15, 19);
    uint8_t* simStepAddr       = resolveRip(inGameSite, 33, 37);
    g_inGameFlag               = reinterpret_cast<const volatile uint8_t*>(inGameAddr);
    g_bindings.buildingsVecPtr = resolveRip(bldSite, 10, 14);

    const MH_STATUS mhInit = MH_Initialize();
    if (mhInit != MH_OK && mhInit != MH_ERROR_ALREADY_INITIALIZED)
    {
        setStatus(HookStatus::HookError, "Error: MH_Initialize failed");
        return false;
    }
    g_standaloneMinHookInit = true;

    g_simStepTarget = reinterpret_cast<void*>(simStepAddr);
    if (MH_CreateHook(g_simStepTarget,
                      reinterpret_cast<void*>(&detourSimStep),
                      reinterpret_cast<void**>(&g_origSimStep)) != MH_OK ||
        MH_EnableHook(g_simStepTarget) != MH_OK)
    {
        setStatus(HookStatus::HookError, "Error: failed to hook sim_step");
        return false;
    }

    setStatus(HookStatus::Active, "Active (Standalone) — LPG-Mechanisierung field scanner armed");
    wrsr::log::info("Standalone hooks active (buildingsVec=%p, fieldType=%d, maxWorkersOff=0x%X)",
                    g_bindings.buildingsVecPtr, g_bindings.fieldBuildingType, g_bindings.offBldMaxWorkers);
    return true;
}

void uninstall(const GrmlHostApi* host) noexcept
{
    if (g_simStepTarget)
    {
        if (host && host->hooks && host->hooks->DisableHook)
        {
            host->hooks->DisableHook(g_simStepTarget);
        }
        else if (g_standaloneMinHookInit)
        {
            MH_DisableHook(g_simStepTarget);
            MH_RemoveHook(g_simStepTarget);
        }
        g_simStepTarget = nullptr;
    }
}

void requestImmediateScan() noexcept
{
    g_scanRequested.store(true, std::memory_order_release);
}

void onSessionReset() noexcept
{
    g_lastScanTickMs.store(0, std::memory_order_relaxed);
    g_lastFieldCount.store(0, std::memory_order_relaxed);
    g_lastDisabledCount.store(0, std::memory_order_relaxed);
    g_totalDisabledCount.store(0, std::memory_order_relaxed);
    g_totalScans.store(0, std::memory_order_relaxed);
    g_lastScanQpcTicks.store(0, std::memory_order_relaxed);
}

void getStats(StatsSnapshot& out) noexcept
{
    out.status             = g_status.load(std::memory_order_acquire);
    out.lastFieldCount     = g_lastFieldCount.load(std::memory_order_relaxed);
    out.lastDisabledCount  = g_lastDisabledCount.load(std::memory_order_relaxed);
    out.totalDisabledCount = g_totalDisabledCount.load(std::memory_order_relaxed);
    out.totalScans         = g_totalScans.load(std::memory_order_relaxed);
    out.lastScanMs         = static_cast<double>(g_lastScanQpcTicks.load(std::memory_order_relaxed)) * g_qpcInvFreqMs;
    std::snprintf(out.statusText, sizeof(out.statusText), "%s", g_statusText);
}

} // namespace lpg::hook
