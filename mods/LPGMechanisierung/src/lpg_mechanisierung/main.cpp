// ============================================================================
// main.cpp — LPGMechanisierung entry point (GRML v2 + RML v1 + Tesmio v4)
// ============================================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <atomic>
#include <cstdio>
#include <filesystem>
#include <string>

#include "grml_api.h"
#include "mod_overlay.h"
#include "wrsr/game_signatures.hpp"
#include "wrsr/hook_profiler.hpp"
#include "wrsr/loader_abi.hpp"
#include "wrsr/logger.hpp"

#include "config.hpp"
#include "field_hook.hpp"

#ifndef WRSR_MOD_VERSION
#define WRSR_MOD_VERSION "1.0.0"
#endif

namespace
{

constexpr const char* kPluginId = "zydrahydra.lpg_mechanisierung";

std::atomic<const GrmlHostApi*> g_grmlHost{nullptr};
std::atomic<bool>               g_workerStarted{false};
std::filesystem::path           g_iniPath;

char g_feedbackText[160]    = "Changes apply immediately; click Save Config to persist.";
char g_standaloneStats[256] = "Status: initializing...";

std::filesystem::path getSelfModuleDir() noexcept
{
    HMODULE hMod = nullptr;
    if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&getSelfModuleDir),
            &hMod) ||
        !hMod)
    {
        return {};
    }
    std::wstring buf(MAX_PATH * 4, L'\0');
    const DWORD  len = GetModuleFileNameW(hMod, buf.data(), static_cast<DWORD>(buf.size()));
    if (len == 0 || len >= buf.size())
    {
        return {};
    }
    buf.resize(len);
    return std::filesystem::path(buf).parent_path();
}

void GRML_CALL onPostScan(void* /*user_data*/)
{
    lpg::hook::installAfterScan(g_grmlHost.load(std::memory_order_acquire));
}

void GRML_CALL onSaveLoad(const wchar_t* save_dir, void* /*user_data*/)
{
    lpg::hook::onSessionReset();
    if (save_dir && save_dir[0] != L'\0' && lpg::Config::get().scanOnSaveLoad())
    {
        lpg::hook::requestImmediateScan();
    }
}

void GRML_CALL onSaveUnload(const wchar_t* /*save_dir*/, void* /*user_data*/)
{
    lpg::hook::onSessionReset();
}

void GRML_CALL renderGrmlTab(const GrmlUiApi* ui, void* /*user_data*/)
{
    if (!ui)
        return;

    lpg::hook::StatsSnapshot st{};
    lpg::hook::getStats(st);

    const uint32_t statusColor = (st.status == lpg::hook::HookStatus::Active) ? 0x66E080FFu : 0xF0B040FFu;
    if (ui->TextColored)
    {
        ui->TextColored(statusColor, "%s", st.statusText);
    }
    if (ui->Separator)
        ui->Separator();

    auto& cfg = lpg::Config::get();

    if (ui->Checkbox)
    {
        if (ui->Checkbox("Enable LPG-Mechanisierung", &cfg.uiEnabled) != 0)
        {
            cfg.syncFromUi();
        }
        if (ui->Checkbox("Scan Immediately on Save Load", &cfg.uiScanOnSaveLoad) != 0)
        {
            cfg.syncFromUi();
        }
    }

    if (ui->SliderInt)
    {
        if (ui->SliderInt("Scan Interval (seconds)", &cfg.uiScanIntervalInt, 1, 120, "%d s") != 0)
        {
            cfg.syncFromUi();
        }
    }

    if (ui->Separator)
        ui->Separator();

    if (ui->Button)
    {
        if (ui->Button("Scan Now") != 0)
        {
            lpg::hook::requestImmediateScan();
            std::snprintf(g_feedbackText, sizeof(g_feedbackText), "Triggered manual field scan.");
        }
        if (ui->SameLine)
            ui->SameLine();
        if (ui->Button("Save Config") != 0)
        {
            if (cfg.saveCurrent())
            {
                std::snprintf(g_feedbackText, sizeof(g_feedbackText), "Saved LPGMechanisierung.ini.");
            }
            else
            {
                std::snprintf(g_feedbackText, sizeof(g_feedbackText), "ERROR: Could not write LPGMechanisierung.ini.");
            }
        }
    }

    if (ui->Text)
    {
        ui->Text("Fields detected: %u | Disabled last scan: %u | Total disabled (session): %llu",
                 st.lastFieldCount,
                 st.lastDisabledCount,
                 static_cast<unsigned long long>(st.totalDisabledCount));
        ui->Text("Scans run: %llu | Last scan cost: %.3f ms",
                 static_cast<unsigned long long>(st.totalScans),
                 st.lastScanMs);
        ui->Text("%s", g_feedbackText);
    }
}

void WRSR_OVERLAY_CALL onStandaloneSettingChanged(void* /*userData*/)
{
    auto& cfg             = lpg::Config::get();
    cfg.uiScanIntervalInt = static_cast<int32_t>(cfg.uiScanIntervalFloat + 0.5f);
    cfg.syncFromUi();
}

void WRSR_OVERLAY_CALL onStandaloneScanNow(void* /*userData*/)
{
    lpg::hook::requestImmediateScan();
    std::snprintf(g_feedbackText, sizeof(g_feedbackText), "Triggered manual field scan.");
}

void WRSR_OVERLAY_CALL onStandaloneSave(void* /*userData*/)
{
    if (lpg::Config::get().saveCurrent())
    {
        std::snprintf(g_feedbackText, sizeof(g_feedbackText), "Saved LPGMechanisierung.ini.");
    }
    else
    {
        std::snprintf(g_feedbackText, sizeof(g_feedbackText), "ERROR: Could not write LPGMechanisierung.ini.");
    }
}

void WRSR_OVERLAY_CALL onStandaloneFrame(void* /*userData*/)
{
    lpg::hook::StatsSnapshot st{};
    lpg::hook::getStats(st);
    std::snprintf(g_standaloneStats, sizeof(g_standaloneStats),
                  "%s\nFields: %u | Disabled (session): %llu | Scans: %llu (%.3f ms)",
                  st.statusText,
                  st.lastFieldCount,
                  static_cast<unsigned long long>(st.totalDisabledCount),
                  static_cast<unsigned long long>(st.totalScans),
                  st.lastScanMs);
}

void registerStandaloneTab() noexcept
{
    if (!ModOverlay_Initialize())
    {
        wrsr::log::error("ModOverlay_Initialize failed — F9 overlay unavailable");
        return;
    }

    ModTabDesc tab{};
    tab.struct_size = sizeof(ModTabDesc);
    tab.tab_id      = kPluginId;
    tab.title       = "LPG-Mechanisierung";
    tab.on_save     = onStandaloneSave;
    tab.user_data   = nullptr;

    const int32_t tabId = RegisterModTab(&tab);
    if (tabId < 0)
        return;

    SetTabMainMenuAvailable(tabId, 1);
    SetTabFrameCallback(tabId, &onStandaloneFrame, nullptr);

    auto& cfg = lpg::Config::get();

    ModLabelDesc statusLbl{};
    statusLbl.struct_size = sizeof(ModLabelDesc);
    statusLbl.text        = g_standaloneStats;
    AddLabel(tabId, &statusLbl);

    ModCheckboxDesc chkEnabled{};
    chkEnabled.struct_size = sizeof(ModCheckboxDesc);
    chkEnabled.label       = "Enable LPG-Mechanisierung";
    chkEnabled.value       = &cfg.uiEnabled;
    chkEnabled.tooltip     = "Automatically disable manual worker slots on all fields (including modded fields).";
    chkEnabled.on_change   = &onStandaloneSettingChanged;
    AddCheckbox(tabId, &chkEnabled);

    ModFloatSliderDesc sldInterval{};
    sldInterval.struct_size = sizeof(ModFloatSliderDesc);
    sldInterval.label       = "Scan Interval (seconds)";
    sldInterval.value       = &cfg.uiScanIntervalFloat;
    sldInterval.min_value   = 1.0f;
    sldInterval.max_value   = 120.0f;
    sldInterval.format      = "%.0f s";
    sldInterval.tooltip     = "How often to scan buildings for fields. Higher values save CPU.";
    sldInterval.on_change   = &onStandaloneSettingChanged;
    AddFloatSlider(tabId, &sldInterval);

    ModButtonDesc btnScan{};
    btnScan.struct_size = sizeof(ModButtonDesc);
    btnScan.label       = "Scan Now";
    btnScan.on_click    = &onStandaloneScanNow;
    AddButton(tabId, &btnScan);

    ModLabelDesc fbLbl{};
    fbLbl.struct_size      = sizeof(ModLabelDesc);
    fbLbl.text             = g_feedbackText;
    fbLbl.separator_before = 1;
    AddLabel(tabId, &fbLbl);
}

DWORD WINAPI standaloneWorkerThread(LPVOID)
{
    ModOverlay_WaitForHostReady(500);
    if (g_grmlHost.load(std::memory_order_acquire) != nullptr)
    {
        return 0;
    }

    const std::filesystem::path dllDir = getSelfModuleDir();
    g_iniPath                          = dllDir / L"LPGMechanisierung.ini";

    if (!lpg::Config::get().load(g_iniPath))
    {
        lpg::Config::get().save(g_iniPath);
    }

    lpg::hook::installStandalone();
    registerStandaloneTab();

    wrsr::log::info("LPGMechanisierung v%s initialized in standalone mode", WRSR_MOD_VERSION);
    return 0;
}

void ensureStandaloneWorkerStarted() noexcept
{
    if (!g_workerStarted.exchange(true, std::memory_order_acq_rel))
    {
        HANDLE hThread = CreateThread(nullptr, 0, standaloneWorkerThread, nullptr, 0, nullptr);
        if (hThread)
        {
            CloseHandle(hThread);
        }
    }
}

} // namespace

// ============================================================================
// DLL Entry Point
// ============================================================================
BOOL WINAPI DllMain(HINSTANCE hDll, DWORD reason, LPVOID /*reserved*/)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(hDll);
        wrsr::log::init(L"LPGMechanisierung.log");
        wrsr::log::info("LPGMechanisierung v%s loaded", WRSR_MOD_VERSION);
        ensureStandaloneWorkerStarted();
    }
    else if (reason == DLL_PROCESS_DETACH)
    {
        lpg::hook::uninstall(g_grmlHost.load(std::memory_order_acquire));
    }
    return TRUE;
}

// ============================================================================
// Glorious Republic Mod Loader (GRML) — Pure-C ABI v2 Entrypoint
// ============================================================================
GRML_EXPORT void GRML_CALL GrmlPluginInit(const GrmlHostApi* host)
{
    if (!host || host->abi_version < 2 || host->struct_size < sizeof(GrmlHostApi))
    {
        if (host && host->Log)
        {
            host->Log(GRML_LOG_ERROR, kPluginId, "Requires GRML ABI v2+ (got v%u)", host->abi_version);
        }
        return;
    }

    g_grmlHost.store(host, std::memory_order_release);
    wrsr::game::setGrmlHost(host);
    wrsr::telemetry::SetHost(host);
    wrsr::telemetry::SetPluginId(kPluginId);

    const std::filesystem::path dllDir     = getSelfModuleDir();
    const std::filesystem::path defaultIni = dllDir / L"LPGMechanisierung.ini";

    wchar_t cfgBuf[MAX_PATH * 4]{};
    if (host->GetPluginConfigPath &&
        host->GetPluginConfigPath(kPluginId,
                                  std::filesystem::exists(defaultIni) ? defaultIni.c_str() : nullptr,
                                  cfgBuf,
                                  static_cast<uint32_t>(std::size(cfgBuf))) != 0)
    {
        g_iniPath = std::filesystem::path(cfgBuf);
    }
    else
    {
        g_iniPath = defaultIni;
    }

    if (!lpg::Config::get().load(g_iniPath))
    {
        lpg::Config::get().save(g_iniPath);
    }

    if (host->RegisterPostScanCallback)
    {
        host->RegisterPostScanCallback(&onPostScan, nullptr);
    }
    else
    {
        onPostScan(nullptr);
    }

    if (host->RegisterSaveEvents)
    {
        host->RegisterSaveEvents(&onSaveLoad, &onSaveUnload, nullptr);
    }

    if (host->ui && host->ui->RegisterTab)
    {
        const int32_t tabId = host->ui->RegisterTab(kPluginId, "LPG-Mechanisierung", &renderGrmlTab, nullptr);
        if (tabId >= 0 && host->ui->SetTabMainMenuAvailable)
        {
            host->ui->SetTabMainMenuAvailable(tabId, 1);
        }
    }

    if (host->Log)
    {
        host->Log(GRML_LOG_INFO, kPluginId, "LPGMechanisierung v%s initialized (ini=%ls)",
                  WRSR_MOD_VERSION, g_iniPath.c_str());
    }
}

// ============================================================================
// Legacy Loader Compatibility Stubs (RML / TesmioLoader)
// ============================================================================
WRSR_ABI_EXPORT int WRSR_ABI_CALL RmlPluginQuery(
    uint32_t hostApiVersion,
    wrsr::abi::RmlPluginDescriptor* out)
{
    if (!out)
        return 0;
    out->struct_size        = static_cast<uint32_t>(sizeof(wrsr::abi::RmlPluginDescriptor));
    out->descriptor_version = wrsr::abi::kRmlPluginDescriptorVersion;
    out->api_min            = 1;
    out->api_max            = wrsr::abi::kRmlApiVersion;
    out->id                 = kPluginId;
    out->name               = "LPG-Mechanisierung";
    out->version            = WRSR_MOD_VERSION;
    out->author             = "ZydraHydra";
    return (hostApiVersion >= 1) ? 1 : 0;
}

WRSR_ABI_EXPORT int WRSR_ABI_CALL RmlPluginLoad(const wrsr::abi::RmlHostApi* host)
{
    if (host && host->log)
    {
        host->log(host->plugin_context, wrsr::abi::RML_LOG_INFO,
                  "LPGMechanisierung: RmlPluginLoad initialized");
    }
    ensureStandaloneWorkerStarted();
    return 1;
}

WRSR_ABI_EXPORT const char TsmPluginTargetVersion[] = "0.4.6";

WRSR_ABI_EXPORT unsigned TsmPluginApiVersion(void)
{
    return wrsr::abi::kTsmApiVersion;
}

WRSR_ABI_EXPORT int TsmPluginInit(const wrsr::abi::TsmHost* host, wrsr::abi::TsmPluginInfo* info)
{
    if (info)
    {
        info->name    = "LPG-Mechanisierung";
        info->version = WRSR_MOD_VERSION;
    }
    if (host && host->log)
    {
        host->log("LPGMechanisierung TsmPluginInit (host API %u)", host->apiVersion);
    }
    ensureStandaloneWorkerStarted();
    return 0;
}

WRSR_ABI_EXPORT int TsmPluginStart(void)
{
    return 0;
}
