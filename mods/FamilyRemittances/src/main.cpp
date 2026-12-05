// ============================================================================
// main.cpp — FamilyRemittances ("Westpaket") GRML plugin entry point
// ============================================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <atomic>
#include <filesystem>
#include <string>

#include "grml_api.h"
#include "mod_overlay.h"
#include "wrsr/game_signatures.hpp"
#include "wrsr/hook_profiler.hpp"
#include "wrsr/loader_abi.hpp"
#include "wrsr/logger.hpp"

#include "RemittanceEngine.hpp"
#include "RemittanceHooks.hpp"
#include "RemittanceUI.hpp"

#ifndef WRSR_MOD_VERSION
#define WRSR_MOD_VERSION "1.0.0"
#endif

namespace {

std::atomic<const GrmlHostApi*> g_grmlHost{nullptr};
std::atomic<bool>               g_workerStarted{false};
std::filesystem::path           g_iniPath;

std::filesystem::path getSelfModuleDir() noexcept
{
    HMODULE hMod = nullptr;
    if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&getSelfModuleDir),
            &hMod) ||
        !hMod) {
        return {};
    }
    std::wstring buf(MAX_PATH * 4, L'\0');
    const DWORD  len = GetModuleFileNameW(hMod, buf.data(), static_cast<DWORD>(buf.size()));
    if (len == 0 || len >= buf.size()) {
        return {};
    }
    buf.resize(len);
    return std::filesystem::path(buf).parent_path();
}

void GRML_CALL onPostScan(void* /*user_data*/)
{
    const GrmlHostApi* host = g_grmlHost.load(std::memory_order_acquire);
    westpaket::hooks::installAfterScan(host);
}

void GRML_CALL onSaveLoad(const wchar_t* save_dir, void* /*user_data*/)
{
    if (save_dir && save_dir[0] != L'\0') {
        westpaket::RemittanceEngine::get().loadSidecar(std::filesystem::path(save_dir));
    } else {
        westpaket::RemittanceEngine::get().resetForNewSession();
    }
}

void GRML_CALL onSaveUnload(const wchar_t* /*save_dir*/, void* /*user_data*/)
{
    westpaket::RemittanceEngine::get().resetForNewSession();
}

void GRML_CALL onSaveWrite(const wchar_t* save_dir, void* /*user_data*/)
{
    if (save_dir && save_dir[0] != L'\0') {
        westpaket::RemittanceEngine::get().saveSidecar(std::filesystem::path(save_dir));
    }
}

DWORD WINAPI standaloneWorkerThread(LPVOID)
{
    // Wait briefly so GRML's GrmlPluginInit (if present) attaches first.
    ModOverlay_WaitForHostReady(500);
    if (g_grmlHost.load(std::memory_order_acquire) != nullptr) {
        return 0; // Hosted by GRML; GrmlPluginInit handles hooks & UI.
    }

    const std::filesystem::path dllDir  = getSelfModuleDir();
    const std::filesystem::path iniPath = dllDir / L"FamilyRemittances.ini";
    g_iniPath                           = iniPath;

    if (!westpaket::RemittanceEngine::get().loadIni(iniPath)) {
        westpaket::RemittanceEngine::get().saveIni(iniPath);
    }

    westpaket::hooks::installStandalone();
    westpaket::ui::registerStandaloneTab(iniPath);

    wrsr::log::info("Westpaket v%s initialized in standalone mode (RML/TesmioLoader)", WRSR_MOD_VERSION);
    return 0;
}

void ensureStandaloneWorkerStarted() noexcept
{
    if (!g_workerStarted.exchange(true, std::memory_order_acq_rel)) {
        HANDLE hThread = CreateThread(nullptr, 0, standaloneWorkerThread, nullptr, 0, nullptr);
        if (hThread) {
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
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hDll);
        wrsr::log::init(L"FamilyRemittances.log");
        wrsr::log::info("FamilyRemittances (Westpaket) v%s loaded", WRSR_MOD_VERSION);
        ensureStandaloneWorkerStarted();
    } else if (reason == DLL_PROCESS_DETACH) {
        westpaket::hooks::uninstall(g_grmlHost.load(std::memory_order_acquire));
    }
    return TRUE;
}

// ============================================================================
// Glorious Republic Mod Loader (GRML) — Pure-C ABI v2 Entrypoint
// ============================================================================
GRML_EXPORT void GRML_CALL GrmlPluginInit(const GrmlHostApi* host)
{
    if (!host || host->abi_version < 2 || host->struct_size < sizeof(GrmlHostApi)) {
        if (host && host->Log) {
            host->Log(GRML_LOG_ERROR, "familyremittances",
                      "Requires GRML ABI v2+ (got v%u)", host->abi_version);
        }
        return;
    }

    g_grmlHost.store(host, std::memory_order_release);
    wrsr::game::setGrmlHost(host);
    wrsr::telemetry::SetHost(host);
    wrsr::telemetry::SetPluginId("familyremittances");

    const std::filesystem::path dllDir     = getSelfModuleDir();
    const std::filesystem::path defaultIni = dllDir / L"FamilyRemittances.ini";

    wchar_t cfgBuf[MAX_PATH * 4]{};
    if (host->GetPluginConfigPath &&
        host->GetPluginConfigPath("familyremittances",
                                  std::filesystem::exists(defaultIni) ? defaultIni.c_str() : nullptr,
                                  cfgBuf,
                                  static_cast<uint32_t>(std::size(cfgBuf))) != 0) {
        g_iniPath = std::filesystem::path(cfgBuf);
    } else {
        g_iniPath = defaultIni;
    }

    if (!westpaket::RemittanceEngine::get().loadIni(g_iniPath)) {
        westpaket::RemittanceEngine::get().saveIni(g_iniPath);
    }

    westpaket::hooks::queuePatternScans(host);

    if (host->RegisterPostScanCallback) {
        host->RegisterPostScanCallback(&onPostScan, nullptr);
    } else {
        onPostScan(nullptr);
    }

    if (host->RegisterSaveEvents) {
        host->RegisterSaveEvents(&onSaveLoad, &onSaveUnload, nullptr);
    }
    if (host->RegisterSaveWriteEvent) {
        host->RegisterSaveWriteEvent(&onSaveWrite, nullptr);
    }

    westpaket::ui::registerTab(host, g_iniPath);

    if (host->Log) {
        host->Log(GRML_LOG_INFO, "familyremittances",
                  "Westpaket v%s initialized (ini=%ls)", WRSR_MOD_VERSION, g_iniPath.c_str());
    }
}

// ============================================================================
// Legacy Loader Compatibility Stubs (RML / TesmioLoader)
// ============================================================================
WRSR_ABI_EXPORT int WRSR_ABI_CALL RmlPluginQuery(
    uint32_t hostApiVersion,
    wrsr::abi::RmlPluginDescriptor* out)
{
    if (!out) return 0;
    out->struct_size        = static_cast<uint32_t>(sizeof(wrsr::abi::RmlPluginDescriptor));
    out->descriptor_version = wrsr::abi::kRmlPluginDescriptorVersion;
    out->api_min            = 1;
    out->api_max            = wrsr::abi::kRmlApiVersion;
    out->id                 = "familyremittances";
    out->name               = "Westpaket";
    out->version            = WRSR_MOD_VERSION;
    out->author             = "ZydraHydra";
    return (hostApiVersion >= 1) ? 1 : 0;
}

WRSR_ABI_EXPORT int WRSR_ABI_CALL RmlPluginLoad(const wrsr::abi::RmlHostApi* host)
{
    if (host && host->log) {
        host->log(host->plugin_context, wrsr::abi::RML_LOG_INFO,
                  "FamilyRemittances (Westpaket): RmlPluginLoad initialized");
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
    if (info) {
        info->name    = "Westpaket";
        info->version = WRSR_MOD_VERSION;
    }
    if (host && host->log) {
        host->log("FamilyRemittances (Westpaket) TsmPluginInit (host API %u)", host->apiVersion);
    }
    ensureStandaloneWorkerStarted();
    return 0;
}

WRSR_ABI_EXPORT int TsmPluginStart(void)
{
    return 0;
}
