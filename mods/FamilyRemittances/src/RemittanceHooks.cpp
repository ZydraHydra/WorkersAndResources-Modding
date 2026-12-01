// ============================================================================
// RemittanceHooks.cpp — GRML offset resolution & sim_step detour
// ============================================================================

#include "RemittanceHooks.hpp"
#include "RemittanceEngine.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <atomic>
#include <cstdio>

#include "grml_api.h"

namespace westpaket::hooks {

namespace {

using SimStepFn = void(__fastcall*)(void* gameObj);

const GrmlHostApi*       g_host{nullptr};
SimStepFn                g_origSimStep{nullptr};
void*                    g_simStepTarget{nullptr};
const volatile uint8_t*  g_inGameFlag{nullptr};
double                   g_qpcInvFreqMs{0.0};

EngineBindings           g_bindings{};
std::atomic<HookStatus>  g_status{HookStatus::Pending};
char                     g_statusText[192] = "Pending GRML post-scan offset resolution...";

bool sehReadByte(const volatile uint8_t* ptr, uint8_t& out) noexcept
{
    if (!ptr) return false;
    __try {
        out = *ptr;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void __fastcall detourSimStep(void* gameObj)
{
    LARGE_INTEGER t0{};
    const bool profile = (g_host && g_host->ui && g_host->ui->ReportHookTiming && g_qpcInvFreqMs > 0.0);
    if (profile) {
        QueryPerformanceCounter(&t0);
    }

    if (g_origSimStep) {
        g_origSimStep(gameObj);
    }

    uint8_t inGame = 0;
    if (g_inGameFlag && sehReadByte(g_inGameFlag, inGame) && inGame != 0) {
        RemittanceEngine::get().onSimStep(g_bindings);
    }

    if (profile) {
        LARGE_INTEGER t1{};
        QueryPerformanceCounter(&t1);
        const double elapsedMs = static_cast<double>(t1.QuadPart - t0.QuadPart) * g_qpcInvFreqMs;
        g_host->ui->ReportHookTiming("familyremittances", "SimStep", 1, elapsedMs);
    }
}

void setStatus(HookStatus st, const char* msg) noexcept
{
    g_status.store(st, std::memory_order_release);
    std::snprintf(g_statusText, sizeof(g_statusText), "%s", msg ? msg : "");
}

} // namespace

void queuePatternScans(const GrmlHostApi* host) noexcept
{
    g_host = host;
    LARGE_INTEGER freq{};
    if (QueryPerformanceFrequency(&freq) && freq.QuadPart > 0) {
        g_qpcInvFreqMs = 1000.0 / static_cast<double>(freq.QuadPart);
    }
}

void installAfterScan(const GrmlHostApi* host) noexcept
{
    g_host = host;
    if (!host || !host->ResolveNamedOffset || !host->wrsr || !host->hooks) {
        setStatus(HookStatus::MissingOffsets, "GRML Host API v2 unavailable");
        return;
    }

    uintptr_t inGameAddr    = 0;
    uintptr_t simStepAddr   = 0;
    uintptr_t treasuryAddr  = 0;
    uintptr_t personVecAddr = 0;
    uintptr_t dateDayAddr   = 0;

    const bool hasInGame    = host->ResolveNamedOffset("in_game_flag", &inGameAddr) != 0 && inGameAddr != 0;
    const bool hasSimStep   = host->ResolveNamedOffset("sim_step", &simStepAddr) != 0 && simStepAddr != 0;
    const bool hasTreasury  = host->ResolveNamedOffset("player_treasury", &treasuryAddr) != 0 && treasuryAddr != 0;
    const bool hasPersonVec = host->ResolveNamedOffset("person_vector", &personVecAddr) != 0 && personVecAddr != 0;
    const bool hasDateDay   = host->ResolveNamedOffset("game_date_day", &dateDayAddr) != 0 && dateDayAddr != 0;

    if (!hasInGame || !hasSimStep || !hasTreasury || !hasPersonVec || !hasDateDay) {
        if (host->Log) {
            host->Log(GRML_LOG_WARN, "familyremittances",
                      "Missing required grml_offsets.ini symbols (in_game_flag=%d, sim_step=%d, player_treasury=%d, person_vector=%d, game_date_day=%d) — mod disabled gracefully",
                      hasInGame ? 1 : 0, hasSimStep ? 1 : 0, hasTreasury ? 1 : 0,
                      hasPersonVec ? 1 : 0, hasDateDay ? 1 : 0);
        }
        setStatus(HookStatus::MissingOffsets,
                  "Disabled: missing required grml_offsets.ini symbols (check grml.log)");
        return;
    }

    g_inGameFlag                 = reinterpret_cast<const volatile uint8_t*>(inGameAddr);
    g_bindings.gameObj           = reinterpret_cast<uint8_t*>(treasuryAddr);
    g_bindings.personVecBeginPtr = reinterpret_cast<uint8_t*>(personVecAddr);
    g_bindings.personVecEndPtr   = g_bindings.personVecBeginPtr + sizeof(void*);

    // Derive day_of_year offset relative to gameObj when both resolve inside g_GameObj
    if (dateDayAddr > treasuryAddr && (dateDayAddr - treasuryAddr) < 0x1000) {
        g_bindings.offDayOfYear = static_cast<uint32_t>(dateDayAddr - treasuryAddr);
        g_bindings.offYear      = g_bindings.offDayOfYear + 4;
    }

    // Optional: resolve buildings_vector (for Mode 2 Customs House stockpile deposit)
    uintptr_t bldVecAddr = 0;
    if (host->ResolveNamedOffset("buildings_vector", &bldVecAddr) != 0 && bldVecAddr != 0) {
        g_bindings.buildingsVecPtr = reinterpret_cast<uint8_t*>(bldVecAddr);
    }

    // Apply WRSR profile struct offsets if available
    GrmlWrsrOffsets wrsrOff{};
    wrsrOff.abi_version = GRML_API_VERSION;
    wrsrOff.struct_size = sizeof(GrmlWrsrOffsets);
    if (host->wrsr->GetOffsets && host->wrsr->GetOffsets(&wrsrOff) != 0) {
        if (wrsrOff.bld_desc_off != 0)          g_bindings.offBldDesc          = wrsrOff.bld_desc_off;
        if (wrsrOff.desc_type_off != 0)         g_bindings.offDescType         = wrsrOff.desc_type_off;
        if (wrsrOff.customs_building_type != 0) g_bindings.customsBuildingType = wrsrOff.customs_building_type;
    }

    // Adjust g_GameObj offsets for legacy 1.1.1.x builds if detected
    GrmlGameInfo gi{};
    gi.abi_version = GRML_API_VERSION;
    gi.struct_size = sizeof(GrmlGameInfo);
    if (host->GetGameInfo && host->GetGameInfo(&gi) != 0 && gi.game_version) {
        if (gi.game_version[0] == '1' && gi.game_version[2] == '1') {
            g_bindings.offTreasuryRub = 0x580;
            g_bindings.offTreasuryUsd = 0x588;
            g_bindings.offDayOfYear   = 0x590;
            g_bindings.offYear        = 0x594;
        }
    }

    g_simStepTarget = reinterpret_cast<void*>(simStepAddr);
    if (host->hooks->CreateHook("familyremittances",
                                "SimStep",
                                g_simStepTarget,
                                reinterpret_cast<void*>(&detourSimStep),
                                reinterpret_cast<void**>(&g_origSimStep)) != 0 ||
        host->hooks->EnableHook(g_simStepTarget) != 0) {
        if (host->Log) {
            host->Log(GRML_LOG_ERROR, "familyremittances", "Failed to hook sim_step");
        }
        setStatus(HookStatus::HookError, "Error: failed to install sim_step hook");
        return;
    }

    setStatus(HookStatus::Active, "Active — Westpaket monthly remittance hook armed");
    if (host->Log) {
        host->Log(GRML_LOG_INFO, "familyremittances",
                  "Hooks active (treasury=0x%p, personVec=0x%p, buildingsVec=0x%p)",
                  g_bindings.gameObj, g_bindings.personVecBeginPtr, g_bindings.buildingsVecPtr);
    }
}

void uninstall(const GrmlHostApi* host) noexcept
{
    if (host && host->hooks && g_simStepTarget) {
        host->hooks->DisableHook(g_simStepTarget);
        host->hooks->RemoveHook(g_simStepTarget);
        g_simStepTarget = nullptr;
    }
}

bool isInGameWorld() noexcept
{
    if (g_status.load(std::memory_order_acquire) != HookStatus::Active) {
        return false;
    }
    if (g_host && g_host->wrsr && g_host->wrsr->IsInGame) {
        return g_host->wrsr->IsInGame() != 0;
    }
    uint8_t inGame = 0;
    return sehReadByte(g_inGameFlag, inGame) && inGame != 0;
}

bool triggerManualCycle() noexcept
{
    if (!isInGameWorld()) {
        return false;
    }
    return RemittanceEngine::get().triggerManualCycle(g_bindings);
}

HookStatus status() noexcept
{
    return g_status.load(std::memory_order_acquire);
}

const char* statusText() noexcept
{
    return g_statusText;
}

} // namespace westpaket::hooks
