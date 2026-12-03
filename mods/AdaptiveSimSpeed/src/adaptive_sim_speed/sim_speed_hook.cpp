// ============================================================================
// sim_speed_hook.cpp — Hardware-adaptive C3D_TIMER scaling via PreSimUpdate
// ============================================================================
#include "sim_speed_hook.hpp"

#include "mod_overlay.h"

#include <windows.h>
#include <MinHook.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "embedded_offsets.hpp"
#include "wrsr/game_signatures.hpp"
#include "wrsr/logger.hpp"
#include "wrsr/offsets.hpp"
#include "wrsr/pe_utils.hpp"

#include "config.hpp"

namespace ass::hook {

namespace {

std::atomic<HookState> g_state{HookState::Uninitialized};
std::atomic<float>     g_singleTickMs{0.0f};
std::atomic<float>     g_activeMultiplier{1.0f};
std::atomic<uint32_t>  g_extraSubSteps{0};

char g_statusText[192]    = "Hook: Initializing...";
char g_telemetryText[192] = "Frame Cost: -- ms | Active Speed: --x | Headroom: -- ms";

using PFN_PreSimUpdate = void(__fastcall*)(void* gameObject);
PFN_PreSimUpdate g_origPreSimUpdate = nullptr;
void*            g_preSimAddr       = nullptr;

// Resolved at install() from SOVIET64.exe .text AOBs (read-only after install).
const int32_t* g_gameSpeedPtr = nullptr;
uint8_t*       g_c3dTimerBase = nullptr;

double               g_qpcFreqToMs        = 0.0;
int64_t              g_qpcFreq            = 0;
double               g_emaFrameMs         = 0.0;
int64_t              g_prevFrameQpc       = 0;
int64_t              g_lastTelemetryQpc   = 0;
int64_t              g_lastFocusCheckQpc  = 0;
bool                 g_cachedUnfocused    = false;
float                g_currentAdaptiveMult = 1.0f;
std::atomic<int64_t> g_slowdownUntilQpc{0};

template <typename T>
T readUnaligned(const uint8_t* p) noexcept
{
    T val{};
    std::memcpy(&val, p, sizeof(T));
    return val;
}

uint8_t* scanUniqueAob(uint8_t* scanBase, size_t scanSize, const char* pattern, const char* label) noexcept
{
    if (!scanBase || scanSize == 0 || !pattern || !*pattern) {
        return nullptr;
    }
    uint8_t* first = wrsr::pe::aobScanStr(scanBase, scanSize, pattern);
    if (!first) {
        wrsr::log::warn("sim_speed_hook: %s matched 0 sites", label);
        return nullptr;
    }
    const size_t offsetAfterFirst = static_cast<size_t>(first - scanBase) + 1;
    if (offsetAfterFirst < scanSize) {
        uint8_t* second = wrsr::pe::aobScanStr(
            scanBase + offsetAfterFirst, scanSize - offsetAfterFirst, pattern);
        if (second) {
            wrsr::log::warn("sim_speed_hook: %s matched multiple sites — refusing ambiguous hook", label);
            return nullptr;
        }
    }
    return first;
}

uint8_t* resolveRipTarget(uint8_t* instrSite, size_t dispOff, size_t nextIpOff) noexcept
{
    const int32_t disp = readUnaligned<int32_t>(instrSite + dispOff);
    return instrSite + nextIpOff + disp;
}

void maybeUpdateTelemetry(int64_t nowQpc, float frameMs, float activeMult, float headroomMs, const char* note = nullptr) noexcept
{
    const double sinceLastMs = static_cast<double>(nowQpc - g_lastTelemetryQpc) * g_qpcFreqToMs;
    if (g_lastTelemetryQpc == 0 || sinceLastMs >= 150.0) {
        g_lastTelemetryQpc = nowQpc;
        if (note && *note) {
            std::snprintf(g_telemetryText, sizeof(g_telemetryText),
                          "Frame Cost: %.2f ms  |  Active Speed: %.1fx (%s)",
                          frameMs, activeMult, note);
        } else {
            std::snprintf(g_telemetryText, sizeof(g_telemetryText),
                          "Frame Cost: %.2f ms  |  Active Speed: %.1fx  |  Headroom: %.1f ms",
                          frameMs, activeMult, headroomMs);
        }
    }
}

bool isProcessWindowUnfocused(int64_t nowQpc) noexcept
{
    const double sinceLastMs = static_cast<double>(nowQpc - g_lastFocusCheckQpc) * g_qpcFreqToMs;
    if (g_lastFocusCheckQpc == 0 || sinceLastMs >= 250.0) {
        g_lastFocusCheckQpc = nowQpc;
        HWND fg = GetForegroundWindow();
        if (!fg || IsIconic(fg)) {
            g_cachedUnfocused = true;
        } else {
            DWORD fgPid = 0;
            GetWindowThreadProcessId(fg, &fgPid);
            g_cachedUnfocused = (fgPid != GetCurrentProcessId());
        }
    }
    return g_cachedUnfocused;
}

void __fastcall detourPreSimUpdate(void* gameObject)
{
    WRSR_PROFILE_HOOK("AdaptiveSimSpeed::PreSimUpdate");
    LARGE_INTEGER nowQpc{};
    QueryPerformanceCounter(&nowQpc);

    const auto& cfg           = Config::get();
    const int   targetFps     = cfg.getTargetMinFps();
    const float reserveMs     = cfg.getRenderReserveMs();
    const float frameTargetMs = 1000.0f / static_cast<float>(targetFps);
    const float budgetMs      = (frameTargetMs > reserveMs) ? (frameTargetMs - reserveMs) : 0.0f;

    double rawFrameMs = 0.0;
    if (g_prevFrameQpc != 0) {
        rawFrameMs = static_cast<double>(nowQpc.QuadPart - g_prevFrameQpc) * g_qpcFreqToMs;
        if (rawFrameMs > 150.0) {
            // Save/autosave/load/alt-tab stall: reset EMA, drop to 1x, and hold cooldown for 2.0s.
            g_emaFrameMs          = 0.0;
            g_currentAdaptiveMult = 1.0f;
            if (g_qpcFreq > 0) {
                g_slowdownUntilQpc.store(nowQpc.QuadPart + (g_qpcFreq * 2), std::memory_order_relaxed);
            }
        } else {
            const double clampedMs = std::clamp(rawFrameMs, 0.1, 100.0);
            if (g_emaFrameMs <= 0.0) {
                g_emaFrameMs = clampedMs;
            } else {
                // Asymmetric EMA: react quickly to frame-time spikes, recover smoothly.
                const double alpha = (clampedMs > g_emaFrameMs && clampedMs > frameTargetMs) ? 0.45 : 0.12;
                g_emaFrameMs       = (alpha * clampedMs) + ((1.0 - alpha) * g_emaFrameMs);
            }
        }
    }
    g_prevFrameQpc = nowQpc.QuadPart;

    const float frameMs    = static_cast<float>(g_emaFrameMs);
    const float headroomMs = frameTargetMs - frameMs;
    g_singleTickMs.store(frameMs, std::memory_order_relaxed);

    const int32_t gameSpeed = g_gameSpeedPtr ? *g_gameSpeedPtr : 0;
    const bool    enabled   = cfg.isEnabled();
    const bool    only3x    = cfg.isOnlyBoost3x();

    // Cheapest-exit-first: pass straight through when disabled, paused, or below >> threshold.
    if (!enabled || gameSpeed <= 0 || (only3x && gameSpeed < 2)) {
        g_currentAdaptiveMult = 1.0f;
        const float vanillaMult = (gameSpeed == 0) ? 0.0f : (gameSpeed >= 2 ? 2.86f : 1.0f);
        g_activeMultiplier.store(vanillaMult, std::memory_order_relaxed);
        g_extraSubSteps.store(0, std::memory_order_relaxed);
        maybeUpdateTelemetry(nowQpc.QuadPart, frameMs, vanillaMult, headroomMs);
        g_origPreSimUpdate(gameObject);
        return;
    }

    // Yield completely if WRSR's built-in dev/cheat speed is already scaling C3D_TIMER.
    if (g_c3dTimerBase) {
        const float simFps = *reinterpret_cast<const float*>(g_c3dTimerBase + 0x00);
        const float rawFps = *reinterpret_cast<const float*>(g_c3dTimerBase + 0x04);
        if (rawFps > 0.0f && simFps > 0.0f) {
            const float ratio = rawFps / simFps;
            const bool devSpeedActive =
                (gameSpeed == 1 && ratio > 1.05f) ||
                (gameSpeed >= 2 && (ratio > 3.20f || ratio < 2.50f));
            if (devSpeedActive) {
                g_currentAdaptiveMult = 1.0f;
                g_activeMultiplier.store(ratio, std::memory_order_relaxed);
                g_extraSubSteps.store(0, std::memory_order_relaxed);
                maybeUpdateTelemetry(nowQpc.QuadPart, frameMs, ratio, headroomMs, "Dev Speed Yielded");
                g_origPreSimUpdate(gameObject);
                return;
            }
        }
    }

    // Auto-slowdown during save/load cooldown or when window is unfocused/minimized (if enabled).
    const bool inCooldown = (nowQpc.QuadPart < g_slowdownUntilQpc.load(std::memory_order_relaxed));
    const bool unfocused  = cfg.isSlowWhenUnfocused() && isProcessWindowUnfocused(nowQpc.QuadPart);
    if (inCooldown || unfocused) {
        g_currentAdaptiveMult = 1.0f;
        if (g_c3dTimerBase) {
            auto*       simFpsPtr = reinterpret_cast<float*>(g_c3dTimerBase + 0x00);
            const auto* rawFpsPtr = reinterpret_cast<const float*>(g_c3dTimerBase + 0x04);
            if (*rawFpsPtr > 0.0f) {
                *simFpsPtr = *rawFpsPtr;
            }
        }
        g_activeMultiplier.store(1.0f, std::memory_order_relaxed);
        g_extraSubSteps.store(1, std::memory_order_relaxed);
        maybeUpdateTelemetry(nowQpc.QuadPart, frameMs, 1.0f, headroomMs,
                             inCooldown ? "Save/Load Cooldown" : "Window Unfocused");
        g_origPreSimUpdate(gameObject);
        return;
    }

    // Compute target multiplier from available frame headroom, then ramp smoothly.
    const float maxMult    = cfg.getMaxSpeedMultiplier();
    float       targetMult = maxMult;
    if (frameMs > budgetMs && budgetMs > 0.1f) {
        const float ratio = budgetMs / frameMs;
        targetMult        = std::clamp(maxMult * ratio, 1.0f, maxMult);
    }

    if (targetMult <= g_currentAdaptiveMult) {
        g_currentAdaptiveMult = targetMult;
    } else {
        const float dtSec       = static_cast<float>(std::clamp(rawFrameMs, 1.0, 100.0) * 0.001);
        const float maxStepUp   = dtSec * std::max(3.0f, maxMult * 0.5f);
        g_currentAdaptiveMult   = std::min(targetMult, g_currentAdaptiveMult + maxStepUp);
    }
    const float adaptiveMult = std::clamp(g_currentAdaptiveMult, 1.0f, maxMult);

    // Apply adaptive speed to C3D_TIMER::sim_fps (+0x00) using unscaled_fps (+0x04).
    // Camera/UI use +0x04 (ignorePause=true) and remain 100% 1x responsive.
    if (g_c3dTimerBase) {
        auto*       simFpsPtr = reinterpret_cast<float*>(g_c3dTimerBase + 0x00);
        const auto* rawFpsPtr = reinterpret_cast<const float*>(g_c3dTimerBase + 0x04);
        const float rawFps    = *rawFpsPtr;
        if (rawFps > 0.0f) {
            *simFpsPtr = rawFps / adaptiveMult;
        }
    }

    g_activeMultiplier.store(adaptiveMult, std::memory_order_relaxed);
    g_extraSubSteps.store(static_cast<uint32_t>(std::lround(adaptiveMult)), std::memory_order_relaxed);
    maybeUpdateTelemetry(nowQpc.QuadPart, frameMs, adaptiveMult, headroomMs);

    // Execute vanilla PreSimUpdate exactly once per frame (zero visual/render corruption).
    g_origPreSimUpdate(gameObject);
}

} // namespace

bool install(uint8_t* exeBase, size_t exeSize)
{
    LARGE_INTEGER freq{};
    QueryPerformanceFrequency(&freq);
    g_qpcFreq     = freq.QuadPart;
    g_qpcFreqToMs = (freq.QuadPart > 0) ? (1000.0 / static_cast<double>(freq.QuadPart)) : 0.0;

    auto docOpt = wrsr::offsets::OffsetDocument::parse(wrsr::generated::kEmbeddedOffsetsIni);
    if (!docOpt) {
        std::snprintf(g_statusText, sizeof(g_statusText),
                      "Hook: ERROR — Failed to parse embedded offsets.ini");
        g_state.store(HookState::FailedSignature, std::memory_order_relaxed);
        return false;
    }
    const auto& doc = *docOpt;

    const std::string speedAob  = std::string(doc.getString("signatures", "game_speed_ref_aob").value_or(""));
    const std::string preSimAob = std::string(doc.getString("signatures", "pre_sim_call_aob").value_or(""));

    const size_t speedDispOff   = doc.getU32("signatures", "game_speed_disp_off").value_or(2);
    const size_t speedNextIpOff = doc.getU32("signatures", "game_speed_next_ip_off").value_or(6);
    const size_t timerDispOff   = doc.getU32("signatures", "timer_paused_disp_off").value_or(13);
    const size_t timerNextIpOff = doc.getU32("signatures", "timer_paused_next_ip_off").value_or(17);
    const size_t timerStructOff = doc.getU32("signatures", "timer_paused_struct_off").value_or(0x0C);

    const size_t preSimDispOff   = doc.getU32("signatures", "pre_sim_disp_off").value_or(33);
    const size_t preSimNextIpOff = doc.getU32("signatures", "pre_sim_next_ip_off").value_or(37);

    auto textSec = wrsr::pe::getSectionRange(exeBase, ".text");
    uint8_t* scanBase = textSec.base ? textSec.base : exeBase;
    size_t   scanSize = textSec.base ? textSec.size : exeSize;

    uintptr_t namedSpeed = 0, namedPaused = 0, namedSimStep = 0;
    if (wrsr::game::resolveNamedOffset("game_speed_state", namedSpeed) &&
        wrsr::game::resolveNamedOffset("c3d_timer_paused", namedPaused) &&
        wrsr::game::resolveNamedOffset("sim_step", namedSimStep) &&
        namedSpeed && namedPaused && namedSimStep) {
        g_gameSpeedPtr = reinterpret_cast<const int32_t*>(namedSpeed);
        g_c3dTimerBase = reinterpret_cast<uint8_t*>(namedPaused) - timerStructOff;
        g_preSimAddr   = reinterpret_cast<uint8_t*>(namedSimStep);
    } else {
        uint8_t* speedSite     = scanUniqueAob(scanBase, scanSize, speedAob.c_str(), "game_speed_ref_aob");
        uint8_t* preSimCallSite = scanUniqueAob(scanBase, scanSize, preSimAob.c_str(), "pre_sim_call_aob");

        if (!speedSite || !preSimCallSite) {
            std::snprintf(g_statusText, sizeof(g_statusText),
                          "Hook: Inactive — AOB signature mismatch (WRSR update?)");
            g_state.store(HookState::FailedSignature, std::memory_order_relaxed);
            wrsr::log::error("sim_speed_hook: AOB scan failed (speedSite=%p preSimCallSite=%p)",
                             speedSite, preSimCallSite);
            return false;
        }

        g_gameSpeedPtr = reinterpret_cast<const int32_t*>(
            resolveRipTarget(speedSite, speedDispOff, speedNextIpOff));
        uint8_t* timerPausedPtr = resolveRipTarget(speedSite, timerDispOff, timerNextIpOff);
        g_c3dTimerBase = timerPausedPtr - timerStructOff;

        uint8_t* preSimTarget = resolveRipTarget(preSimCallSite, preSimDispOff, preSimNextIpOff);
        g_preSimAddr = preSimTarget;
    }
    uint8_t* preSimTarget = static_cast<uint8_t*>(g_preSimAddr);

    wrsr::log::info(
        "Resolved PreSimUpdate=0x%p (RVA +0x%zX), GameSpeed=0x%p (RVA +0x%zX), C3D_TIMER=0x%p (RVA +0x%zX)",
        preSimTarget, static_cast<size_t>(preSimTarget - exeBase),
        g_gameSpeedPtr, static_cast<size_t>(reinterpret_cast<const uint8_t*>(g_gameSpeedPtr) - exeBase),
        g_c3dTimerBase, static_cast<size_t>(g_c3dTimerBase - exeBase));

    const MH_STATUS initStatus = MH_Initialize();
    if (initStatus != MH_OK && initStatus != MH_ERROR_ALREADY_INITIALIZED) {
        std::snprintf(g_statusText, sizeof(g_statusText),
                      "Hook: ERROR — MH_Initialize failed (%d)", static_cast<int>(initStatus));
        g_state.store(HookState::FailedHook, std::memory_order_relaxed);
        return false;
    }

    const MH_STATUS createStatus = MH_CreateHook(
        g_preSimAddr,
        reinterpret_cast<void*>(&detourPreSimUpdate),
        reinterpret_cast<void**>(&g_origPreSimUpdate));
    if (createStatus != MH_OK) {
        std::snprintf(g_statusText, sizeof(g_statusText),
                      "Hook: ERROR — MH_CreateHook failed (%d)", static_cast<int>(createStatus));
        g_state.store(HookState::FailedHook, std::memory_order_relaxed);
        return false;
    }

    const MH_STATUS enableStatus = MH_EnableHook(g_preSimAddr);
    if (enableStatus != MH_OK) {
        std::snprintf(g_statusText, sizeof(g_statusText),
                      "Hook: ERROR — MH_EnableHook failed (%d)", static_cast<int>(enableStatus));
        g_state.store(HookState::FailedHook, std::memory_order_relaxed);
        return false;
    }

    std::snprintf(g_statusText, sizeof(g_statusText),
                  "Hook: Active (PreSimUpdate @ +0x%zX | Adaptive C3D_TIMER)",
                  static_cast<size_t>(preSimTarget - exeBase));
    g_state.store(HookState::Active, std::memory_order_relaxed);
    return true;
}

void uninstall() noexcept
{
    if (g_preSimAddr) {
        MH_DisableHook(g_preSimAddr);
        MH_RemoveHook(g_preSimAddr);
        g_preSimAddr = nullptr;
    }
    g_state.store(HookState::Uninitialized, std::memory_order_relaxed);
}

void notifySaveOrLoadEvent() noexcept
{
    if (g_qpcFreq <= 0) {
        return;
    }
    LARGE_INTEGER nowQpc{};
    QueryPerformanceCounter(&nowQpc);
    g_slowdownUntilQpc.store(nowQpc.QuadPart + (g_qpcFreq * 2), std::memory_order_relaxed);
}

HookState state() noexcept
{
    return g_state.load(std::memory_order_relaxed);
}

const char* statusText() noexcept
{
    return g_statusText;
}

const char* telemetryText() noexcept
{
    return g_telemetryText;
}

float lastSingleTickMs() noexcept
{
    return g_singleTickMs.load(std::memory_order_relaxed);
}

float lastActiveMultiplier() noexcept
{
    return g_activeMultiplier.load(std::memory_order_relaxed);
}

uint32_t lastExtraSubSteps() noexcept
{
    return g_extraSubSteps.load(std::memory_order_relaxed);
}

} // namespace ass::hook
