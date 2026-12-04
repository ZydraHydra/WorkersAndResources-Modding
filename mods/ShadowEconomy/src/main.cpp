#include "ShadowHooks.hpp"
#include "ShadowUI.hpp"
#include "grml_api.h"

#include <windows.h>

extern "C" GRML_EXPORT void GRML_CALL GrmlPluginInit(const GrmlHostApi* host)
{
    if (!host || host->abi_version < 1)
    {
        return;
    }
    ShadowEconomy::ShadowRuntime::Instance().Initialize(host);
    ShadowEconomy::RegisterShadowTab(host);
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID /*reserved*/)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(hModule);
    }
    else if (reason == DLL_PROCESS_DETACH)
    {
        ShadowEconomy::ShadowRuntime::Instance().Shutdown();
    }
    return TRUE;
}
