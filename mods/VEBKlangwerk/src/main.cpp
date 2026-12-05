#include "audio_hooks.hpp"
#include "config.hpp"
#include "playlist.hpp"
#include "ui_player.hpp"

#include "grml_api.h"

#include <windows.h>

#include "wrsr/hook_profiler.hpp"

namespace {

constexpr const char* kPluginId = "zydrahydra.veb_klangwerk";
const GrmlHostApi*    g_host    = nullptr;

} // namespace

extern "C" __declspec(dllexport) void __cdecl GrmlPluginInit(const GrmlHostApi* host)
{
    if (!host || host->abi_version < 2) return;
    g_host = host;
    wrsr::telemetry::SetHost(host);
    wrsr::telemetry::SetPluginId(kPluginId);

    if (host->LoadTranslations) {
        host->LoadTranslations(kPluginId, nullptr);
    }

    veb_klangwerk::ConfigManager::instance().initialize(host);
    veb_klangwerk::PlaylistManager::instance().rescan();
    veb_klangwerk::AudioHooks::instance().install(host);
    veb_klangwerk::registerPlayerUi(host);

    if (host->Log) {
        host->Log(GRML_LOG_INFO, kPluginId,
                  "VEB Klangwerk initialized (%zu tracks across %zu packs)",
                  veb_klangwerk::PlaylistManager::instance().getTotalTrackCount(),
                  veb_klangwerk::PlaylistManager::instance().getPacksSnapshot().size());
    }
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID /*lpReserved*/)
{
    if (ul_reason_for_call == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
    } else if (ul_reason_for_call == DLL_PROCESS_DETACH) {
        veb_klangwerk::AudioHooks::instance().shutdown();
        veb_klangwerk::PlaylistManager::instance().shutdown();
    }
    return TRUE;
}
