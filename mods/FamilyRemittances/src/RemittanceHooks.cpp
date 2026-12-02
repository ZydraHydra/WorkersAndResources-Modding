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
#include <cwctype>
#include <filesystem>
#include <string_view>

#include <MinHook.h>

#include "grml_api.h"
#include "wrsr/logger.hpp"
#include "wrsr/pe_utils.hpp"

namespace westpaket::hooks {

namespace {

using SimStepFn       = void(__fastcall*)(void* gameObj);
using PFN_CreateFileW = HANDLE(WINAPI*)(LPCWSTR, DWORD, DWORD,
                                        LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);

const GrmlHostApi*       g_host{nullptr};
SimStepFn                g_origSimStep{nullptr};
void*                    g_simStepTarget{nullptr};
PFN_CreateFileW          g_origCreateFileW{nullptr};
void*                    g_createFileTarget{nullptr};
bool                     g_standaloneMinHookInit{false};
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

uint8_t* resolveRip(const uint8_t* instr, uint32_t dispOff, uint32_t nextIpOff) noexcept
{
    if (!instr) return nullptr;
    const int32_t disp = *reinterpret_cast<const int32_t*>(instr + dispOff);
    return const_cast<uint8_t*>(instr + nextIpOff + disp);
}

bool endsWithIgnoreCase(std::wstring_view path, std::wstring_view suffix) noexcept
{
    if (path.size() < suffix.size() + 1) return false;
    const size_t  off  = path.size() - suffix.size();
    const wchar_t prev = path[off - 1];
    if (prev != L'\\' && prev != L'/') return false;
    for (size_t i = 0; i < suffix.size(); ++i) {
        if (static_cast<wchar_t>(std::towlower(path[off + i])) != suffix[i]) return false;
    }
    return true;
}

HANDLE WINAPI detourCreateFileW(LPCWSTR lpFileName,
                                DWORD   dwDesiredAccess,
                                DWORD   dwShareMode,
                                LPSECURITY_ATTRIBUTES lpSecurityAttributes,
                                DWORD   dwCreationDisposition,
                                DWORD   dwFlagsAndAttributes,
                                HANDLE  hTemplateFile)
{
    if (lpFileName && lpFileName[0] != L'\0') {
        const std::wstring_view sv(lpFileName);
        if (sv.find(L"\\save\\") != std::wstring_view::npos ||
            sv.find(L"\\save_cloud\\") != std::wstring_view::npos) {
            const bool isWrite = (dwDesiredAccess & (GENERIC_WRITE | FILE_WRITE_DATA | FILE_APPEND_DATA)) != 0;
            if (!isWrite && endsWithIgnoreCase(sv, L"buildings.bin")) {
                const auto saveDir = std::filesystem::path(lpFileName).parent_path();
                RemittanceEngine::get().loadSidecar(saveDir);
            } else if (isWrite && endsWithIgnoreCase(sv, L"header.bin")) {
                const auto saveDir = std::filesystem::path(lpFileName).parent_path();
                RemittanceEngine::get().saveSidecar(saveDir);
            } else if (endsWithIgnoreCase(sv, L".zip")) {
                const std::filesystem::path p(lpFileName);
                const auto saveDir = p.parent_path() / p.stem();
                if (isWrite) {
                    RemittanceEngine::get().saveSidecar(saveDir);
                } else if (isInGameWorld()) {
                    RemittanceEngine::get().loadSidecar(saveDir);
                }
            }
        }
    }
    return g_origCreateFileW(lpFileName, dwDesiredAccess, dwShareMode,
                             lpSecurityAttributes, dwCreationDisposition,
                             dwFlagsAndAttributes, hTemplateFile);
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

    // Optional: resolve tourism_usd_ledger ("Spending by western tourists" USD float)
    uintptr_t tourismLedgerAddr = 0;
    if (host->ResolveNamedOffset("tourism_usd_ledger", &tourismLedgerAddr) != 0 &&
        tourismLedgerAddr > treasuryAddr &&
        (tourismLedgerAddr - treasuryAddr) < 0x20000) {
        g_bindings.offLedgerTourismUsd = static_cast<uint32_t>(tourismLedgerAddr - treasuryAddr);
    }

    // Optional: resolve resource_vector & resource_stride (for Mode 2 live-market RUB conversion)
    uintptr_t resVecAddr = 0;
    if (host->ResolveNamedOffset("resource_vector", &resVecAddr) != 0 && resVecAddr != 0) {
        g_bindings.resourceVecPtr = reinterpret_cast<uint8_t*>(resVecAddr);
    }
    uintptr_t resStrideVal = 0;
    if (host->ResolveNamedOffset("resource_stride", &resStrideVal) != 0 && resStrideVal >= 0x80) {
        g_bindings.resStride = static_cast<uint32_t>(resStrideVal);
    }

    // Apply WRSR profile struct offsets if available
    GrmlWrsrOffsets wrsrOff{};
    wrsrOff.abi_version = GRML_API_VERSION;
    wrsrOff.struct_size = sizeof(GrmlWrsrOffsets);
    if (host->wrsr->GetOffsets && host->wrsr->GetOffsets(&wrsrOff) != 0) {
        if (wrsrOff.bld_desc_off != 0)          g_bindings.offBldDesc          = wrsrOff.bld_desc_off;
        if (wrsrOff.desc_type_off != 0)         g_bindings.offDescType         = wrsrOff.desc_type_off;
        if (wrsrOff.customs_building_type != 0) g_bindings.customsBuildingType = wrsrOff.customs_building_type;
        if (wrsrOff.res_stride != 0)            g_bindings.resStride           = wrsrOff.res_stride;
        if (wrsrOff.res_sell_rub_off != 0)      g_bindings.resSellRubOff       = wrsrOff.res_sell_rub_off;
    }

    // Adjust g_GameObj offsets for legacy 1.1.1.x builds if detected
    GrmlGameInfo gi{};
    gi.abi_version = GRML_API_VERSION;
    gi.struct_size = sizeof(GrmlGameInfo);
    if (host->GetGameInfo && host->GetGameInfo(&gi) != 0 && gi.game_version) {
        if (gi.game_version[0] == '1' && gi.game_version[2] == '1') {
            g_bindings.offTreasuryRub      = 0x580;
            g_bindings.offTreasuryUsd      = 0x588;
            g_bindings.offDayOfYear        = 0x590;
            g_bindings.offYear             = 0x594;
            g_bindings.offLedgerTourismUsd = 0;
        }
    }

    g_simStepTarget = reinterpret_cast<void*>(simStepAddr);
    if (host->hooks->CreateHook("familyremittances",
                                "SimStep",
                                g_simStepTarget,
                                reinterpret_cast<void*>(&detourSimStep),
                                reinterpret_cast<void**>(&g_origSimStep)) == 0 ||
        host->hooks->EnableHook(g_simStepTarget) == 0) {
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

bool installStandalone() noexcept
{
    const auto exe = wrsr::pe::getMainModuleRange();
    if (!exe.base || exe.size == 0) {
        setStatus(HookStatus::MissingOffsets, "Standalone: failed to locate SOVIET64.exe");
        return false;
    }
    const auto text = wrsr::pe::getSectionRange(exe.base, ".text");
    uint8_t*   scanBase = text.base ? text.base : exe.base;
    size_t     scanSize = text.base ? text.size : exe.size;

    const uint8_t* inGameSite = wrsr::pe::aobScanStr(
        scanBase, scanSize,
        "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 44 38 35 ?? ?? ?? ?? 0F 84 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8");
    const uint8_t* treasurySite = wrsr::pe::aobScanStr(
        scanBase, scanSize,
        "48 8D 0D ?? ?? ?? ?? E9 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8D 8D ?? ?? ?? ?? E8 ?? ?? ?? ?? 85 C0 75 1C 66 C7 85 24 09 00 00 01 01 48 8D 15 ?? ?? ?? ??");
    if (!treasurySite) {
        treasurySite = wrsr::pe::aobScanStr(
            scanBase, scanSize,
            "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B CB FF 15 ?? ?? ?? ?? 48 8B 1D ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ??");
    }
    const uint8_t* personSite = wrsr::pe::aobScanStr(
        scanBase, scanSize,
        "48 8B 0D ?? ?? ?? ?? 48 89 1C F9 FF C6 8B FE 48 8B 05 ?? ?? ?? ?? 48 2B 05 ?? ?? ?? ?? 48 C1 F8 03");
    const uint8_t* dateSite = wrsr::pe::aobScanStr(
        scanBase, scanSize,
        "80 3D ?? ?? ?? ?? 00 8B 05 ?? ?? ?? ?? 74 04 FF C0 EB 0B 80 3D ?? ?? ?? ?? 00 74 08 FF C8 89 05");
    const uint8_t* bldSite = wrsr::pe::aobScanStr(
        scanBase, scanSize,
        "48 8B 0D ?? ?? ?? ?? 4C 8B 15 ?? ?? ?? ?? 49 2B CA 48 C1 F9 03 48 63 D1 F3 0F 10 0D");
    const uint8_t* tourismSite = wrsr::pe::aobScanStr(
        scanBase, scanSize,
        "41 0F 28 C0 F3 0F 58 86 34 07 00 00 41 0F 5A C8 F3 0F 11 86 34 07 00 00 F2 41 0F 58 8D ?? ?? ?? ?? F2 41 0F 11 8D ?? ?? ?? ?? F3 0F 10 05 ?? ?? ?? ?? F3 41 0F 58 C0 F3 0F 11 05");
    const uint8_t* resSite = wrsr::pe::aobScanStr(
        scanBase, scanSize,
        "48 C7 86 94 07 00 00 03 00 00 00 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 49 3B C6 0F 84 ?? ?? ?? ?? 4C 63 86 98 07 00 00 49 8B C8 49 69 C0 ?? ?? 00 00 48 8B 15 ?? ?? ?? ??");

    if (!inGameSite || !treasurySite || !personSite || !dateSite) {
        wrsr::log::warn("Standalone AOB scan missing required sites (inGame=%p, treasury=%p, person=%p, date=%p)",
                        inGameSite, treasurySite, personSite, dateSite);
        setStatus(HookStatus::MissingOffsets, "Disabled: standalone AOB scan failed");
        return false;
    }

    uint8_t* inGameAddr  = resolveRip(inGameSite, 15, 19);
    uint8_t* simStepAddr = resolveRip(inGameSite, 33, 37);
    uint8_t* gameObj     = resolveRip(treasurySite, 3, 7);
    uint8_t* personBeg   = resolveRip(personSite, 3, 7);
    uint8_t* dateDay     = resolveRip(dateSite, 9, 13);

    g_inGameFlag                 = reinterpret_cast<const volatile uint8_t*>(inGameAddr);
    g_bindings.gameObj           = gameObj;
    g_bindings.personVecBeginPtr = personBeg;
    g_bindings.personVecEndPtr   = personBeg + sizeof(void*);
    if (bldSite) {
        g_bindings.buildingsVecPtr = resolveRip(bldSite, 10, 14);
    }
    if (tourismSite) {
        uint8_t* tourismAddr = resolveRip(tourismSite, 46, 50);
        if (tourismAddr > gameObj && (tourismAddr - gameObj) < 0x20000) {
            g_bindings.offLedgerTourismUsd = static_cast<uint32_t>(tourismAddr - gameObj);
        }
    }
    if (resSite) {
        g_bindings.resourceVecPtr = resolveRip(resSite, 14, 18);
        const uint32_t stride     = *reinterpret_cast<const uint32_t*>(resSite + 45);
        if (stride >= 0x80 && stride <= 0x1000) {
            g_bindings.resStride = stride;
        }
    }
    if (dateDay > gameObj && (dateDay - gameObj) < 0x1000) {
        g_bindings.offDayOfYear = static_cast<uint32_t>(dateDay - gameObj);
        g_bindings.offYear      = g_bindings.offDayOfYear + 4;
    }

    const MH_STATUS mhInit = MH_Initialize();
    if (mhInit != MH_OK && mhInit != MH_ERROR_ALREADY_INITIALIZED) {
        setStatus(HookStatus::HookError, "Error: MH_Initialize failed");
        return false;
    }
    g_standaloneMinHookInit = true;

    g_simStepTarget = simStepAddr;
    if (MH_CreateHook(g_simStepTarget, reinterpret_cast<void*>(&detourSimStep),
                      reinterpret_cast<void**>(&g_origSimStep)) != MH_OK ||
        MH_EnableHook(g_simStepTarget) != MH_OK) {
        setStatus(HookStatus::HookError, "Error: failed to hook sim_step (MinHook)");
        return false;
    }

    // Hook CreateFileW for save load/write sidecar tracking under RML/TesmioLoader
    if (MH_CreateHookApiEx(L"kernelbase.dll", "CreateFileW",
                           reinterpret_cast<void*>(&detourCreateFileW),
                           reinterpret_cast<void**>(&g_origCreateFileW),
                           &g_createFileTarget) == MH_OK ||
        MH_CreateHookApiEx(L"kernel32.dll", "CreateFileW",
                           reinterpret_cast<void*>(&detourCreateFileW),
                           reinterpret_cast<void**>(&g_origCreateFileW),
                           &g_createFileTarget) == MH_OK) {
        MH_EnableHook(g_createFileTarget);
    }

    setStatus(HookStatus::Active, "Active (Standalone RML/Tesmio) — Westpaket hook armed");
    wrsr::log::info("Standalone hooks active (treasury=%p, personVec=%p, buildingsVec=%p)",
                    g_bindings.gameObj, g_bindings.personVecBeginPtr, g_bindings.buildingsVecPtr);
    return true;
}

void uninstall(const GrmlHostApi* host) noexcept
{
    if (host && host->hooks && g_simStepTarget) {
        host->hooks->DisableHook(g_simStepTarget);
        host->hooks->RemoveHook(g_simStepTarget);
        g_simStepTarget = nullptr;
    } else if (g_standaloneMinHookInit) {
        if (g_simStepTarget) {
            MH_DisableHook(g_simStepTarget);
            MH_RemoveHook(g_simStepTarget);
            g_simStepTarget = nullptr;
        }
        if (g_createFileTarget) {
            MH_DisableHook(g_createFileTarget);
            MH_RemoveHook(g_createFileTarget);
            g_createFileTarget = nullptr;
        }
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
