#include "audio_hooks.hpp"
#include "playlist.hpp"

#include "grml_api.h"

#include <windows.h>
#include <atomic>
#include <cwchar>

#include "wrsr/hook_profiler.hpp"

namespace veb_klangwerk {

namespace {

using PFN_LoadMusic      = void(__cdecl*)(const char* path);
using PFN_Play           = void(__cdecl*)(bool loop, int fadeMs);
using PFN_Stop           = void(__cdecl*)();
using PFN_Pause          = void(__cdecl*)();
using PFN_Resume         = void(__cdecl*)();
using PFN_IsPlayingMusic = int(__cdecl*)();
using PFN_CreateFileW    = HANDLE(WINAPI*)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);

PFN_LoadMusic      g_origLoadMusic      = nullptr;
PFN_Play           g_origPlay           = nullptr;
PFN_Stop           g_origStop           = nullptr;
PFN_Pause          g_origPause          = nullptr;
PFN_Resume         g_origResume         = nullptr;
PFN_IsPlayingMusic g_origIsPlayingMusic = nullptr;
PFN_CreateFileW    g_origCreateFileW    = nullptr;

const GrmlHostApi* g_host = nullptr;
std::atomic<bool>  g_paused{false};

void __cdecl detourLoadMusic(const char* path)
{
    WRSR_PROFILE_HOOK("VEBKlangwerk::LoadMusic");
    auto overridePath = PlaylistManager::instance().onLoadMusicRequested(path, g_host);
    if (overridePath.has_value()) {
        if (g_host && g_host->Log) {
            const auto np = PlaylistManager::instance().getNowPlaying();
            g_host->Log(GRML_LOG_INFO, "zydrahydra.veb_klangwerk",
                        "LoadMusic: '%s' -> '%s' (%s)",
                        path ? path : "", np.title.c_str(), np.packName.c_str());
        }
        g_origLoadMusic(overridePath->c_str());
    } else {
        g_origLoadMusic(path);
    }
}

void __cdecl detourPlay(bool loop, int fadeMs)
{
    WRSR_PROFILE_HOOK("VEBKlangwerk::Play");
    g_paused.store(false, std::memory_order_relaxed);
    g_origPlay(loop, fadeMs);
}

void __cdecl detourStop()
{
    WRSR_PROFILE_HOOK("VEBKlangwerk::Stop");
    g_paused.store(false, std::memory_order_relaxed);
    g_origStop();
}

void __cdecl detourPause()
{
    WRSR_PROFILE_HOOK("VEBKlangwerk::Pause");
    g_paused.store(true, std::memory_order_relaxed);
    g_origPause();
}

void __cdecl detourResume()
{
    WRSR_PROFILE_HOOK("VEBKlangwerk::Resume");
    g_paused.store(false, std::memory_order_relaxed);
    g_origResume();
}

HANDLE WINAPI detourCreateFileW(LPCWSTR lpFileName,
                                DWORD dwDesiredAccess,
                                DWORD dwShareMode,
                                LPSECURITY_ATTRIBUTES lpSecurityAttributes,
                                DWORD dwCreationDisposition,
                                DWORD dwFlagsAndAttributes,
                                HANDLE hTemplateFile)
{
    WRSR_PROFILE_HOOK("VEBKlangwerk::CreateFileW");
    if (lpFileName && std::wcsstr(lpFileName, L"__veb_klangwerk_")) {
        wchar_t resolved[512]{};
        if (PlaylistManager::instance().resolveVirtualPathW(lpFileName, resolved, 512)) {
            return g_origCreateFileW(resolved, dwDesiredAccess, dwShareMode,
                                     lpSecurityAttributes, dwCreationDisposition,
                                     dwFlagsAndAttributes, hTemplateFile);
        }
    }
    return g_origCreateFileW(lpFileName, dwDesiredAccess, dwShareMode,
                             lpSecurityAttributes, dwCreationDisposition,
                             dwFlagsAndAttributes, hTemplateFile);
}

void triggerMenuPlaybackIfNeeded()
{
    if (!g_host || !g_host->wrsr || !g_host->wrsr->IsInGame) return;
    if (g_host->wrsr->IsInGame() != 0) return;

    detourLoadMusic("music/track2.xwma");
    if (g_origPlay) {
        detourPlay(true, 1000);
    }
}

void switchToTrackImmediate(uint32_t trackId)
{
    PlaylistManager::instance().requestSpecific(trackId);
    if (g_paused.load(std::memory_order_relaxed) && g_origResume) {
        detourResume();
    }
    detourStop();
    triggerMenuPlaybackIfNeeded();
}

} // namespace

AudioHooks& AudioHooks::instance()
{
    static AudioHooks inst;
    return inst;
}

bool AudioHooks::install(const GrmlHostApi* host)
{
    if (installed_ || !host || !host->hooks || !host->hooks->CreateApiHook) {
        return false;
    }
    g_host = host;

    constexpr const char* kPid = "zydrahydra.veb_klangwerk";

    HMODULE c3d = GetModuleHandleW(L"C3DDLL64.dll");
    if (!c3d) {
        c3d = LoadLibraryW(L"C3DDLL64.dll");
    }
    if (!c3d) {
        if (host->Log) host->Log(GRML_LOG_ERROR, kPid, "C3DDLL64.dll not loaded");
        return false;
    }

    g_origIsPlayingMusic = reinterpret_cast<PFN_IsPlayingMusic>(
        GetProcAddress(c3d, "?C3DMusicXWMA_IsPlayingMusic@@YAHXZ"));

    HMODULE kb = GetModuleHandleW(L"KernelBase.dll");

    auto hookProc = [&](const char* hookName, const wchar_t* modName, HMODULE mod,
                        const char* procName, void* detour, void** outOrig) -> bool {
        if (!host->hooks->CreateApiHook(kPid, hookName, modName, procName, detour, outOrig)) {
            return false;
        }
        if (host->hooks->EnableHook && mod) {
            if (void* target = reinterpret_cast<void*>(GetProcAddress(mod, procName))) {
                host->hooks->EnableHook(target);
            }
        }
        return true;
    };

    bool ok = true;
    ok &= hookProc("LoadMusic",        L"C3DDLL64.dll",   c3d, "?C3DMusicXWMA_LoadMusic@@YAXPEAD@Z", reinterpret_cast<void*>(&detourLoadMusic),   reinterpret_cast<void**>(&g_origLoadMusic));
    ok &= hookProc("PlayMusic",        L"C3DDLL64.dll",   c3d, "?C3DMusicXWMA_Play@@YAX_NH@Z",      reinterpret_cast<void*>(&detourPlay),        reinterpret_cast<void**>(&g_origPlay));
    ok &= hookProc("StopMusic",        L"C3DDLL64.dll",   c3d, "?C3DMusicXWMA_Stop@@YAXXZ",         reinterpret_cast<void*>(&detourStop),        reinterpret_cast<void**>(&g_origStop));
    ok &= hookProc("PauseMusic",       L"C3DDLL64.dll",   c3d, "?C3DMusicXWMA_Pause@@YAXXZ",        reinterpret_cast<void*>(&detourPause),       reinterpret_cast<void**>(&g_origPause));
    ok &= hookProc("ResumeMusic",      L"C3DDLL64.dll",   c3d, "?C3DMusicXWMA_Resume@@YAXXZ",       reinterpret_cast<void*>(&detourResume),      reinterpret_cast<void**>(&g_origResume));
    ok &= hookProc("MusicCreateFileW", L"KernelBase.dll", kb,  "CreateFileW",                        reinterpret_cast<void*>(&detourCreateFileW), reinterpret_cast<void**>(&g_origCreateFileW));

    installed_ = ok;
    if (host->Log) {
        host->Log(ok ? GRML_LOG_INFO : GRML_LOG_ERROR, kPid,
                  "AudioHooks install %s", ok ? "succeeded" : "failed");
    }
    return ok;
}

void AudioHooks::shutdown()
{
    installed_ = false;
}

bool AudioHooks::isPaused() const noexcept
{
    return g_paused.load(std::memory_order_relaxed);
}

bool AudioHooks::isPlaying() const
{
    if (g_paused.load(std::memory_order_relaxed)) {
        return false;
    }
    if (g_origIsPlayingMusic) {
        return g_origIsPlayingMusic() != 0;
    }
    return false;
}

void AudioHooks::playNext()
{
    if (!installed_ || !g_origStop) return;
    if (g_paused.load(std::memory_order_relaxed) && g_origResume) {
        detourResume();
    }
    detourStop();
    triggerMenuPlaybackIfNeeded();
}

void AudioHooks::playPrevious()
{
    if (!installed_ || !g_origStop) return;
    PlaylistManager::instance().requestPrevious();
    if (g_paused.load(std::memory_order_relaxed) && g_origResume) {
        detourResume();
    }
    detourStop();
    triggerMenuPlaybackIfNeeded();
}

void AudioHooks::playTrack(uint32_t trackId)
{
    if (!installed_ || !g_origStop) return;
    if (!PlaylistManager::instance().isTrackReady(trackId)) return;
    switchToTrackImmediate(trackId);
}

void AudioHooks::togglePause()
{
    if (!installed_) return;
    if (g_paused.load(std::memory_order_relaxed)) {
        if (g_origResume) detourResume();
    } else {
        if (g_origPause) detourPause();
    }
    paused_ = g_paused.load(std::memory_order_relaxed);
}

void AudioHooks::stop()
{
    if (!installed_ || !g_origStop) return;
    detourStop();
}

} // namespace veb_klangwerk
