#pragma once
// ============================================================================
// RemittanceHooks.hpp — GRML offset resolution & sim_step detour
// ============================================================================

#include <cstdint>

struct GrmlHostApi;

namespace westpaket::hooks {

enum class HookStatus : int32_t {
    Pending = 0,
    Active  = 1,
    MissingOffsets = 2,
    HookError = 3
};

// Called during GrmlPluginInit before GRML's single-pass .text AOB scan.
void queuePatternScans(const GrmlHostApi* host) noexcept;

// Called inside GrmlPostScanFn after all patterns & named offsets are ready.
void installAfterScan(const GrmlHostApi* host) noexcept;

// Called under legacy RML / TesmioLoader when GrmlPluginInit is not invoked.
bool installStandalone() noexcept;

// Cleanly disables/removes hooks on unload.
void uninstall(const GrmlHostApi* host) noexcept;

// Returns true if simulation bindings are valid and player is in-game.
bool isInGameWorld() noexcept;

// Triggers a manual monthly remittance cycle (for F9 Debug/Testing button).
bool triggerManualCycle() noexcept;

HookStatus  status() noexcept;
const char* statusText() noexcept;

} // namespace westpaket::hooks
