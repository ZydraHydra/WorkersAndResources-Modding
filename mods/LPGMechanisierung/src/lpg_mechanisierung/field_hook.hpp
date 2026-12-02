#pragma once

#include <cstdint>

struct GrmlHostApi;

namespace lpg::hook
{

enum class HookStatus : uint8_t
{
    Pending = 0,
    Active,
    MissingOffsets,
    HookError
};

struct StatsSnapshot
{
    HookStatus status{HookStatus::Pending};
    uint32_t   lastFieldCount{0};
    uint32_t   lastDisabledCount{0};
    uint64_t   totalDisabledCount{0};
    uint64_t   totalScans{0};
    double     lastScanMs{0.0};
    char       statusText[192]{};
};

void installAfterScan(const GrmlHostApi* host) noexcept;
bool installStandalone() noexcept;
void uninstall(const GrmlHostApi* host) noexcept;

void requestImmediateScan() noexcept;
void onSessionReset() noexcept;
void getStats(StatsSnapshot& out) noexcept;

} // namespace lpg::hook
