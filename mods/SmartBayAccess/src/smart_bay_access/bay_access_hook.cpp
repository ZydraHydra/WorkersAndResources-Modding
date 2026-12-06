// ============================================================================
// bay_access_hook.cpp — SmartBayAccess RoadVehicleTick & Save-Flush Hooks
// ============================================================================
// Eliminates single-vehicle courtyard bottlenecks at multi-bay road buildings
// (cargo stations, depots, Customs Houses, bus platforms) by batching apron
// gate access while enforcing four strict engine-safety invariants:
//   1. Multi-Bay Road Buildings Only (is_road_vehicle && bay_count > 1).
//   2. Sim-thread-owned fixed-capacity tracking table (zero heap allocation
//      on the hot path) with deferred automatic flush on save load
//      (read-only CreateFileW *\media_soviet\save\*\vehicles.bin).
//   3. Consistent single-mover invariant: Building->activeApronMover (+0xBB0) is
//      only ever written to a genuine in-flight apron mover (never an arbitrary
//      vehicle) and is cleared only when no in-flight vehicle remains, so the
//      serialized save state is always engine-consistent.
//   4. Operating Modes (0 = Vanilla, 1 = Same-Direction Batching, 2 = Unrestricted)
//      plus a throttled sim-thread watchdog that releases / reverses stuck
//      vehicles without cross-thread engine memory races.
// ============================================================================
#include "bay_access_hook.hpp"

#include <windows.h>
#include <MinHook.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "embedded_offsets.hpp"
#include "wrsr/game_signatures.hpp"
#include "wrsr/logger.hpp"
#include "wrsr/hook_profiler.hpp"
#include "config.hpp"

namespace sba::hook {

namespace {

// ── Mutable hook & diagnostic state ───────────────────────────────────────
std::atomic<HookState> g_state{HookState::Uninitialized};
std::atomic<uint32_t>  g_activeBuildings{0};
std::atomic<uint64_t>  g_batchedEntriesAllowed{0};
std::atomic<uint64_t>  g_bothSidesBlocked{0};
std::atomic<uint64_t>  g_stuckReleased{0};
std::atomic<uint64_t>  g_forceReversed{0};
std::atomic<uint64_t>  g_corruptRepaired{0};
std::atomic<bool>      g_flushRequested{false};

char g_statusText[256]          = "Hook: Initializing...";
char g_trackedBuildingsText[96] = "Active Tracked Buildings: 0";
char g_batchedEntriesText[96]   = "Batched Entries Allowed: 0";
char g_stuckText[160]           = "Stuck Released: 0 | Force-Reversed: 0 | Both-Sides Blocked: 0 | Repaired: 0";

wrsr::game::GameContext g_gameCtx{};

struct BayAccessOffsets {
    uint32_t vehPullingOff{0x398};
    uint32_t vehCurrBldOff{0x4F0};
    uint32_t vehEnteringBayOff{0x510};
    uint32_t vehTargetBldOff{0x528};
    uint32_t vehParkedBayOff{0x56C};
    uint32_t vehApronBldOff{0xC80};
    uint32_t vehTypeOff{0x1748};
    uint32_t vehTypeCategoryOff{0x294};
    uint32_t vehCargoOff{0x0};          // 0 = unknown / force-reverse disabled
    int32_t  railCategoryMin{3};
    int32_t  railCategoryMax{5};
    uint32_t bldParkBaysBeginOff{0xA40};
    uint32_t bldParkBaysEndOff{0xA48};
    uint32_t bldBaysBeginOff{0xB78};
    uint32_t bldBaysEndOff{0xB80};
    uint32_t bldBayOccupiedOff{0xB90};
    uint32_t bldActiveMoverOff{0xBB0};
    uint32_t descNoApronLockOff{0xB89};
};
BayAccessOffsets g_off{};

struct VehicleApronState {
    bool     valid{false};
    uint8_t* currBld{nullptr};
    uint8_t* targetBld{nullptr};
    uint8_t* apronBld{nullptr};
    int32_t  enteringBay{-1};
    int32_t  parkedBay{-1};
};

// ── Sim-thread-owned fixed-capacity tracking table (Invariant 2) ──────────
// Accessed exclusively from the simulation thread inside runWithApronBatching().
// Off-thread callers (CreateFileW, F9 UI Reset) only set g_flushRequested.
constexpr uint32_t kMaxBuildings        = 64;
constexpr uint32_t kMaxVehicles         = 16;
constexpr int32_t  kStateFree           = 0;
constexpr int32_t  kStateEntering       = 1;
constexpr int32_t  kStateExiting        = 2;
constexpr int64_t  kUiRefreshIntervalMs = 250;

struct VehicleSlot {
    uintptr_t veh{0};
    int64_t   since{0};
    int32_t   state{kStateFree};
    bool      released{false}; // Stage 1 watchdog released from blocking opposite direction
};

struct BuildingSlot {
    uintptr_t   bld{0};
    VehicleSlot vehs[kMaxVehicles];
};

// Allocated once at install(); never freed (process lifetime).
BuildingSlot* g_table = nullptr;

inline int64_t nowMs() noexcept
{
    return static_cast<int64_t>(GetTickCount64());
}

inline int32_t classifyState(const VehicleApronState& st) noexcept
{
    if (st.enteringBay >= 0) {
        return kStateEntering;
    }
    if (st.parkedBay >= 0 || st.parkedBay <= -10) {
        return kStateExiting;
    }
    // On the apron but in an intermediate bay state — treat as entering.
    return kStateEntering;
}

BuildingSlot* findBuilding(uintptr_t b) noexcept
{
    if (!g_table || b == 0) {
        return nullptr;
    }
    for (uint32_t i = 0; i < kMaxBuildings; ++i) {
        if (g_table[i].bld == b) {
            return &g_table[i];
        }
    }
    return nullptr;
}

BuildingSlot* acquireBuilding(uintptr_t b) noexcept
{
    if (!g_table || b == 0) {
        return nullptr;
    }
    if (BuildingSlot* found = findBuilding(b)) {
        return found;
    }
    for (uint32_t i = 0; i < kMaxBuildings; ++i) {
        if (g_table[i].bld == 0) {
            for (uint32_t j = 0; j < kMaxVehicles; ++j) {
                g_table[i].vehs[j] = VehicleSlot{};
            }
            g_table[i].bld = b;
            return &g_table[i];
        }
    }
    return nullptr;
}

void releaseBuilding(BuildingSlot* s) noexcept
{
    if (!s) {
        return;
    }
    for (uint32_t j = 0; j < kMaxVehicles; ++j) {
        s->vehs[j] = VehicleSlot{};
    }
    s->bld = 0;
}

int findVehSlot(const BuildingSlot* s, uintptr_t v) noexcept
{
    if (!s || v == 0) {
        return -1;
    }
    for (uint32_t j = 0; j < kMaxVehicles; ++j) {
        if (s->vehs[j].veh == v) {
            return static_cast<int>(j);
        }
    }
    return -1;
}

void trackVehicle(BuildingSlot* s, uintptr_t v, int32_t state, int64_t now) noexcept
{
    if (!s || v == 0) {
        return;
    }
    const int idx = findVehSlot(s, v);
    if (idx >= 0) {
        if (s->vehs[idx].state != state) {
            s->vehs[idx].state    = state;
            s->vehs[idx].released = false;
            s->vehs[idx].since    = now;
        }
        return;
    }
    for (uint32_t j = 0; j < kMaxVehicles; ++j) {
        if (s->vehs[j].veh == 0) {
            s->vehs[j].veh      = v;
            s->vehs[j].since    = now;
            s->vehs[j].state    = state;
            s->vehs[j].released = false;
            return;
        }
    }
    // Table full — drop silently (vanilla behaviour still applies).
}

void removeVehicle(BuildingSlot* s, uintptr_t v) noexcept
{
    const int idx = findVehSlot(s, v);
    if (idx >= 0) {
        s->vehs[idx] = VehicleSlot{};
    }
}

struct Counts {
    int32_t entering{0};
    int32_t exiting{0};
    int32_t totalTracked{0};
};

Counts countVehicles(const BuildingSlot* s) noexcept
{
    Counts c;
    if (!s) {
        return c;
    }
    for (uint32_t j = 0; j < kMaxVehicles; ++j) {
        if (s->vehs[j].veh == 0) {
            continue;
        }
        ++c.totalTracked;
        if (s->vehs[j].released) {
            continue; // Stage 1 released vehicles no longer block the opposite direction.
        }
        if (s->vehs[j].state == kStateEntering) {
            ++c.entering;
        } else if (s->vehs[j].state == kStateExiting) {
            ++c.exiting;
        }
    }
    return c;
}

uintptr_t pickBlocker(const BuildingSlot* s, bool wantEntry) noexcept
{
    // Blocking entry (exiting in flight) -> pin an exiting mover; and vice-versa.
    const int32_t want = wantEntry ? kStateExiting : kStateEntering;
    if (!s) {
        return 0;
    }
    for (uint32_t j = 0; j < kMaxVehicles; ++j) {
        const auto& vs = s->vehs[j];
        if (vs.veh != 0 && !vs.released && vs.state == want) {
            return vs.veh;
        }
    }
    return 0;
}

uintptr_t pickAny(const BuildingSlot* s) noexcept
{
    if (!s) {
        return 0;
    }
    uintptr_t fallback = 0;
    for (uint32_t j = 0; j < kMaxVehicles; ++j) {
        const auto& vs = s->vehs[j];
        if (vs.veh != 0) {
            if (!vs.released) {
                return vs.veh;
            }
            if (fallback == 0) {
                fallback = vs.veh;
            }
        }
    }
    return fallback;
}

template <size_t N>
void publishLabel(char (&dst)[N], const char* src) noexcept
{
    if (std::strcmp(dst, src) != 0) {
        std::strncpy(dst, src, N - 1);
        dst[N - 1] = '\0';
    }
}

void updateDiagnosticLabels(int64_t now, bool force = false) noexcept
{
    static int64_t s_lastRefreshMs = 0;
    if (!force && (now - s_lastRefreshMs) < kUiRefreshIntervalMs) {
        return;
    }
    s_lastRefreshMs = now;

    uint32_t bldCnt = 0;
    if (g_table) {
        for (uint32_t i = 0; i < kMaxBuildings; ++i) {
            if (g_table[i].bld != 0) {
                ++bldCnt;
            }
        }
    }
    g_activeBuildings.store(bldCnt, std::memory_order_relaxed);

    char buf[160];
    std::snprintf(buf, sizeof(buf), "Active Tracked Buildings: %u", bldCnt);
    publishLabel(g_trackedBuildingsText, buf);

    std::snprintf(buf, sizeof(buf), "Batched Entries Allowed: %llu",
                  static_cast<unsigned long long>(
                      g_batchedEntriesAllowed.load(std::memory_order_relaxed)));
    publishLabel(g_batchedEntriesText, buf);

    std::snprintf(buf, sizeof(buf),
                  "Stuck Released: %llu | Force-Reversed: %llu | Both-Sides Blocked: %llu | Repaired: %llu",
                  static_cast<unsigned long long>(g_stuckReleased.load(std::memory_order_relaxed)),
                  static_cast<unsigned long long>(g_forceReversed.load(std::memory_order_relaxed)),
                  static_cast<unsigned long long>(g_bothSidesBlocked.load(std::memory_order_relaxed)),
                  static_cast<unsigned long long>(g_corruptRepaired.load(std::memory_order_relaxed)));
    publishLabel(g_stuckText, buf);
}

void clearTable(int64_t now) noexcept
{
    if (!g_table) {
        return;
    }
    for (uint32_t i = 0; i < kMaxBuildings; ++i) {
        g_table[i].bld = 0;
        for (uint32_t j = 0; j < kMaxVehicles; ++j) {
            g_table[i].vehs[j] = VehicleSlot{};
        }
    }
    updateDiagnosticLabels(now, true);
}

// ── Engine function pointers ──────────────────────────────────────────────
using PFN_RoadVehicleTick = uint64_t(__fastcall*)(
    uint8_t* veh, uint64_t arg2, uint64_t arg3, uint64_t arg4);
PFN_RoadVehicleTick g_origRoadVehicleTick        = nullptr;
PFN_RoadVehicleTick g_origRoadVehicleBldMove     = nullptr;
PFN_RoadVehicleTick g_origRoadVehicleParkingTick = nullptr;

using PFN_CreateFileW = HANDLE(WINAPI*)(
    LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
PFN_CreateFileW g_origCreateFileW = nullptr;

// ── SEH-guarded struct helpers ────────────────────────────────────────────
bool isRoadVehicle(const uint8_t* veh) noexcept
{
    __try {
        if (!veh) {
            return false;
        }
        const uint8_t* pulling = wrsr::game::readField<const uint8_t*>(veh, g_off.vehPullingOff);
        if (pulling != nullptr) {
            return false;
        }
        const uint8_t* vehType = wrsr::game::readField<const uint8_t*>(veh, g_off.vehTypeOff);
        if (vehType) {
            const int32_t cat = wrsr::game::readField<int32_t>(vehType, g_off.vehTypeCategoryOff);
            if (cat >= g_off.railCategoryMin && cat <= g_off.railCategoryMax) {
                return false;
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

struct BuildingProbe {
    bool     eligible{false};
    int32_t  bayCount{0};
    uint8_t* activeMover{nullptr};
};

bool probeBuilding(const uint8_t* bld, BuildingProbe& out) noexcept
{
    __try {
        if (!bld) {
            return false;
        }
        const auto& L = g_gameCtx.layout;
        const uint8_t* desc = wrsr::game::readField<const uint8_t*>(bld, L.bldDescOff);
        if (desc) {
            const uint8_t noLock = wrsr::game::readField<uint8_t>(desc, g_off.descNoApronLockOff);
            if (noLock != 0) {
                return false;
            }
        }
        const uintptr_t baysBegin = wrsr::game::readField<uintptr_t>(bld, g_off.bldBaysBeginOff);
        const uintptr_t baysEnd   = wrsr::game::readField<uintptr_t>(bld, g_off.bldBaysEndOff);
        ptrdiff_t bayCountB78 = 0;
        if (baysBegin && baysEnd > baysBegin) {
            bayCountB78 = static_cast<ptrdiff_t>((baysEnd - baysBegin) >> 5);
        }

        const uintptr_t parkBegin = wrsr::game::readField<uintptr_t>(bld, g_off.bldParkBaysBeginOff);
        const uintptr_t parkEnd   = wrsr::game::readField<uintptr_t>(bld, g_off.bldParkBaysEndOff);
        ptrdiff_t bayCountA40 = 0;
        if (parkBegin && parkEnd > parkBegin) {
            bayCountA40 = static_cast<ptrdiff_t>((parkEnd - parkBegin) >> 5);
        }

        const ptrdiff_t bayCount = (bayCountB78 > bayCountA40) ? bayCountB78 : bayCountA40;
        if (bayCount <= 1 || bayCount > 64) {
            return false;
        }
        out.bayCount    = static_cast<int32_t>(bayCount);
        out.activeMover = wrsr::game::readField<uint8_t*>(bld, g_off.bldActiveMoverOff);
        out.eligible    = true;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool readVehicleApronState(const uint8_t* veh, VehicleApronState& out) noexcept
{
    __try {
        if (!veh) {
            return false;
        }
        out.currBld     = wrsr::game::readField<uint8_t*>(veh, g_off.vehCurrBldOff);
        out.targetBld   = wrsr::game::readField<uint8_t*>(veh, g_off.vehTargetBldOff);
        out.apronBld    = wrsr::game::readField<uint8_t*>(veh, g_off.vehApronBldOff);
        out.enteringBay = wrsr::game::readField<int32_t>(veh, g_off.vehEnteringBayOff);
        out.parkedBay   = wrsr::game::readField<int32_t>(veh, g_off.vehParkedBayOff);
        out.valid       = true;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool writeActiveMover(uint8_t* bld, uint8_t* mover) noexcept
{
    __try {
        if (!bld) {
            return false;
        }
        *reinterpret_cast<uint8_t**>(bld + g_off.bldActiveMoverOff) = mover;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uintptr_t readActiveMover(uintptr_t bld) noexcept
{
    __try {
        if (!bld) {
            return 0;
        }
        return *reinterpret_cast<uintptr_t*>(bld + g_off.bldActiveMoverOff);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

uintptr_t readApronLocked(uintptr_t veh) noexcept
{
    __try {
        if (!veh) {
            return 0;
        }
        return *reinterpret_cast<uintptr_t*>(veh + g_off.vehApronBldOff);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool isVehicleEmpty(uintptr_t veh) noexcept
{
    if (g_off.vehCargoOff == 0) {
        return false; // unknown cargo field — cannot determine
    }
    __try {
        if (!veh) {
            return false;
        }
        const int32_t cargo = *reinterpret_cast<int32_t*>(veh + g_off.vehCargoOff);
        return cargo == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Force a stuck vehicle to reverse out via one engine-equivalent exit transition.
// Leaves bld+bldBayOccupiedOff intact while veh->parkedBay = entering so the
// engine's own exit path frees the bay once the vehicle actually clears it.
void forceReverseVehicle(uintptr_t veh, uintptr_t bld) noexcept
{
    __try {
        if (!veh || !bld) {
            return;
        }
        uint8_t* const v = reinterpret_cast<uint8_t*>(veh);
        uint8_t* const b = reinterpret_cast<uint8_t*>(bld);

        const int32_t entering = *reinterpret_cast<int32_t*>(v + g_off.vehEnteringBayOff);
        if (entering >= 0 && entering < 32) {
            *reinterpret_cast<int32_t*>(v + g_off.vehEnteringBayOff) = -1;
            *reinterpret_cast<int32_t*>(v + g_off.vehParkedBayOff)   = entering;
        }
        *reinterpret_cast<uintptr_t*>(v + g_off.vehApronBldOff) = 0;

        const uintptr_t mover = *reinterpret_cast<uintptr_t*>(b + g_off.bldActiveMoverOff);
        if (mover == veh) {
            *reinterpret_cast<uintptr_t*>(b + g_off.bldActiveMoverOff) = 0;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// ── Throttled sim-thread watchdog / unstuck pass ──────────────────────────
// Runs synchronously on the simulation thread at watchdog_interval_ms cadence
// so engine pointers and g_table are never mutated concurrently.
void runWatchdogPass(int64_t now) noexcept
{
    static int64_t s_lastRunMs = 0;
    int32_t interval = Config::get().getWatchdogIntervalMs();
    if (interval < 100) {
        interval = 100;
    }
    if ((now - s_lastRunMs) < interval) {
        return;
    }
    s_lastRunMs = now;

    if (!Config::get().getEnableWatchdog() || !g_table) {
        return;
    }

    const int64_t enterMs   = static_cast<int64_t>(Config::get().getStuckEnterSeconds()) * 1000;
    const int64_t reverseMs = static_cast<int64_t>(Config::get().getStuckReverseSeconds()) * 1000;
    const bool    forceRev  = Config::get().getEnableForceReverse();

    for (uint32_t i = 0; i < kMaxBuildings; ++i) {
        const uintptr_t bldKey = g_table[i].bld;
        if (bldKey == 0) {
            continue;
        }

        // Corrupt-pin repair: an engine mover that holds no apron lock at all and is
        // not tracked on this building is stale — clear it to null.
        const uintptr_t mover = readActiveMover(bldKey);
        if (mover != 0 && readApronLocked(mover) == 0 &&
            findVehSlot(&g_table[i], mover) < 0) {
            if (writeActiveMover(reinterpret_cast<uint8_t*>(bldKey), nullptr)) {
                g_corruptRepaired.fetch_add(1, std::memory_order_relaxed);
            }
        }

        for (uint32_t j = 0; j < kMaxVehicles; ++j) {
            auto& vs = g_table[i].vehs[j];
            if (vs.veh == 0) {
                continue;
            }

            // Reap entries whose vehicle is no longer locked to this building.
            if (readApronLocked(vs.veh) != bldKey) {
                vs = VehicleSlot{};
                continue;
            }

            if (vs.state != kStateEntering) {
                continue;
            }

            const int64_t age = now - vs.since;
            if (forceRev && age > reverseMs && isVehicleEmpty(vs.veh)) {
                // Stage 2: engine-equivalent forced reverse (clears tracking).
                forceReverseVehicle(vs.veh, bldKey);
                vs = VehicleSlot{};
                g_forceReversed.fetch_add(1, std::memory_order_relaxed);
            } else if (!vs.released && age > enterMs) {
                // Stage 1: stop blocking the opposite direction, but retain the slot
                // so the vehicle is not re-seeded and can still reach Stage 2.
                vs.released = true;
                g_stuckReleased.fetch_add(1, std::memory_order_relaxed);
            }
        }

        const Counts c = countVehicles(&g_table[i]);
        if (c.totalTracked == 0) {
            releaseBuilding(&g_table[i]);
        }
    }
}

// ── Shared Apron Batching Wrapper ─────────────────────────────────────────
uint64_t runWithApronBatching(
    PFN_RoadVehicleTick origFn,
    uint8_t* veh, uint64_t arg2, uint64_t arg3, uint64_t arg4)
{
    static thread_local int t_depth = 0;
    if (t_depth > 0) {
        return origFn(veh, arg2, arg3, arg4);
    }

    const int64_t now = nowMs();

    if (g_flushRequested.exchange(false, std::memory_order_acquire)) {
        clearTable(now);
    }

    runWatchdogPass(now);

    const BayAccessMode mode = Config::get().getMode();
    if (mode == BayAccessMode::Vanilla || !isRoadVehicle(veh)) {
        return origFn(veh, arg2, arg3, arg4);
    }

    VehicleApronState pre{};
    if (!readVehicleApronState(veh, pre)) {
        return origFn(veh, arg2, arg3, arg4);
    }

    // Select the authoritative building for this vehicle's current phase:
    //  1. Already on an apron -> apronBld
    //  2. Parked / exiting (apron_exit_gate checks currBld+0xBB0) -> currBld
    //  3. Approaching / entering (apron_entry_gate checks targetBld+0xBB0) -> targetBld
    const bool isExiting = (pre.parkedBay >= 0 || pre.parkedBay <= -10);
    uint8_t* const bld = pre.apronBld
        ? pre.apronBld
        : (isExiting ? (pre.currBld ? pre.currBld : pre.targetBld)
                     : (pre.targetBld ? pre.targetBld : pre.currBld));

    BuildingProbe bldProbe{};
    if (!bld || !probeBuilding(bld, bldProbe) || !bldProbe.eligible) {
        return origFn(veh, arg2, arg3, arg4);
    }

    const uintptr_t bldKey = reinterpret_cast<uintptr_t>(bld);
    const uintptr_t vehKey = reinterpret_cast<uintptr_t>(veh);
    BuildingSlot* const slot = acquireBuilding(bldKey);

    bool      spoofed = false;
    bool      wasWantsEntry = false;
    bool      wasWantsExit  = false;
    uintptr_t savedMover = reinterpret_cast<uintptr_t>(bldProbe.activeMover);

    // Seed existing active mover if it started before our hook/mode switch,
    // or repair a stale pin left behind when the mover holds no apron lock.
    if (slot && savedMover != 0 && savedMover != vehKey) {
        VehicleApronState moverState{};
        if (readVehicleApronState(reinterpret_cast<uint8_t*>(savedMover), moverState)) {
            if (moverState.apronBld == bld) {
                if (findVehSlot(slot, savedMover) < 0) {
                    trackVehicle(slot, savedMover, classifyState(moverState), now);
                }
            } else if (moverState.apronBld == nullptr &&
                       findVehSlot(slot, savedMover) < 0 &&
                       Config::get().getEnableWatchdog()) {
                if (writeActiveMover(bld, nullptr)) {
                    savedMover = 0;
                    g_corruptRepaired.fetch_add(1, std::memory_order_relaxed);
                }
            }
        }
    }

    // ── Gate admission / same-direction enforcement ───────────────────────
    if (slot && pre.apronBld == nullptr && (pre.targetBld == bld || pre.currBld == bld)) {
        wasWantsEntry = (pre.enteringBay == -1 && pre.parkedBay == -1);
        wasWantsExit  = isExiting;

        if (wasWantsEntry || wasWantsExit) {
            const Counts c = countVehicles(slot);
            bool allowed;
            if (mode == BayAccessMode::Unrestricted) {
                allowed = true;
            } else if (wasWantsEntry) {
                allowed = (c.exiting == 0);   // no exit in flight while entering
            } else {
                allowed = (c.entering == 0);  // no entry in flight while exiting
            }

            if (allowed) {
                // Open the vanilla gate for this vehicle (only if another mover holds it).
                if (savedMover != 0 && savedMover != vehKey) {
                    spoofed = writeActiveMover(bld, nullptr);
                }
            } else {
                // Block: if the engine lock is null, pin a genuine in-flight mover so
                // the vanilla gate stays closed to the opposite direction. Only count an
                // intervention when we actually had to pin — this avoids per-frame noise
                // while the game is paused (the tick is still called with dt = 0).
                if (savedMover == 0) {
                    const uintptr_t pin = pickBlocker(slot, wasWantsEntry);
                    if (pin != 0) {
                        writeActiveMover(bld, reinterpret_cast<uint8_t*>(pin));
                        g_bothSidesBlocked.fetch_add(1, std::memory_order_relaxed);
                    }
                }
            }
        }
    }

    ++t_depth;
    const uint64_t ret = origFn(veh, arg2, arg3, arg4);
    --t_depth;

    VehicleApronState post{};
    if (!readVehicleApronState(veh, post)) {
        if (spoofed && savedMover != 0) {
            writeActiveMover(bld, reinterpret_cast<uint8_t*>(savedMover));
        }
        return ret;
    }

    // ── Post-tick tracking & invariant-preserving re-pin ──────────────────
    if (slot) {
        if (pre.apronBld != nullptr && post.apronBld != pre.apronBld) {
            if (BuildingSlot* prev = findBuilding(reinterpret_cast<uintptr_t>(pre.apronBld))) {
                removeVehicle(prev, vehKey);
            }
        }

        if (post.apronBld == bld) {
            const int32_t postState = classifyState(post);
            trackVehicle(slot, vehKey, postState, now);
            if (pre.apronBld != bld && spoofed) {
                g_batchedEntriesAllowed.fetch_add(1, std::memory_order_relaxed);
            }
        } else {
            removeVehicle(slot, vehKey);
        }

        // Re-pin only to a genuine in-flight mover; never leave the lock null while a
        // vehicle is still on the apron, and never pin an arbitrary vehicle.
        if (readActiveMover(bldKey) == 0) {
            const Counts c = countVehicles(slot);
            if (c.totalTracked > 0) {
                uintptr_t pin = 0;
                if (savedMover != 0 && findVehSlot(slot, savedMover) >= 0) {
                    pin = savedMover;
                } else {
                    pin = pickAny(slot);
                }
                if (pin != 0) {
                    writeActiveMover(bld, reinterpret_cast<uint8_t*>(pin));
                }
            }
        }

        const Counts c2 = countVehicles(slot);
        if (c2.totalTracked == 0 && post.apronBld != bld) {
            releaseBuilding(slot);
        }

        updateDiagnosticLabels(now);
    }

    return ret;
}

uint64_t __fastcall detourRoadVehicleTick(
    uint8_t* veh, uint64_t arg2, uint64_t arg3, uint64_t arg4)
{
    WRSR_PROFILE_HOOK("SmartBayAccess::RoadVehicleTick");
    return runWithApronBatching(g_origRoadVehicleTick, veh, arg2, arg3, arg4);
}

uint64_t __fastcall detourRoadVehicleBldMove(
    uint8_t* veh, uint64_t arg2, uint64_t arg3, uint64_t arg4)
{
    WRSR_PROFILE_HOOK("SmartBayAccess::RoadVehicleBldMove");
    return runWithApronBatching(g_origRoadVehicleBldMove, veh, arg2, arg3, arg4);
}

uint64_t __fastcall detourRoadVehicleParkingTick(
    uint8_t* veh, uint64_t arg2, uint64_t arg3, uint64_t arg4)
{
    WRSR_PROFILE_HOOK("SmartBayAccess::RoadVehicleParkingTick");
    return runWithApronBatching(g_origRoadVehicleParkingTick, veh, arg2, arg3, arg4);
}

// ── CreateFileW save-load flush hook (Invariant 2) ────────────────────────
// Zero-allocation check for read-only opens of *\media_soviet\save\*\vehicles.bin.
// Matching vehicles.bin (read-only) avoids flushing on autosaves/manual saves
// and avoids flushing when the Load Game menu enumerates header.bin files.
inline wchar_t normPathChar(wchar_t ch) noexcept
{
    if (ch == L'/') {
        return L'\\';
    }
    if (ch >= L'A' && ch <= L'Z') {
        return static_cast<wchar_t>(ch + (L'a' - L'A'));
    }
    return ch;
}

bool isSaveLoadPath(const wchar_t* path) noexcept
{
    if (!path || !path[0]) {
        return false;
    }

    size_t len = 0;
    while (len < 1024 && path[len] != L'\0') {
        ++len;
    }

    constexpr wchar_t kSuffix[] = L"\\vehicles.bin";
    constexpr size_t  kSuffixLen = (sizeof(kSuffix) / sizeof(wchar_t)) - 1;
    if (len < kSuffixLen) {
        return false;
    }

    for (size_t i = 0; i < kSuffixLen; ++i) {
        if (normPathChar(path[len - kSuffixLen + i]) != kSuffix[i]) {
            return false;
        }
    }

    constexpr wchar_t kMarker[] = L"media_soviet\\save\\";
    constexpr size_t  kMarkerLen = (sizeof(kMarker) / sizeof(wchar_t)) - 1;
    if (len < kMarkerLen + kSuffixLen) {
        return false;
    }

    const size_t limit = len - kSuffixLen - kMarkerLen;
    for (size_t i = 0; i <= limit; ++i) {
        size_t j = 0;
        while (j < kMarkerLen && normPathChar(path[i + j]) == kMarker[j]) {
            ++j;
        }
        if (j == kMarkerLen) {
            return true;
        }
    }
    return false;
}

HANDLE WINAPI detourCreateFileW(
    LPCWSTR               lpFileName,
    DWORD                 dwDesiredAccess,
    DWORD                 dwShareMode,
    LPSECURITY_ATTRIBUTES lpSecurityAttributes,
    DWORD                 dwCreationDisposition,
    DWORD                 dwFlagsAndAttributes,
    HANDLE                hTemplateFile)
{
    WRSR_PROFILE_HOOK("SmartBayAccess::CreateFileW");
    HANDLE h = g_origCreateFileW(
        lpFileName, dwDesiredAccess, dwShareMode, lpSecurityAttributes,
        dwCreationDisposition, dwFlagsAndAttributes, hTemplateFile);

    constexpr DWORD kWriteMask = GENERIC_WRITE | FILE_WRITE_DATA | FILE_APPEND_DATA;
    if (lpFileName &&
        h != INVALID_HANDLE_VALUE &&
        (dwDesiredAccess & kWriteMask) == 0 &&
        isSaveLoadPath(lpFileName)) {
        resetTracking();
    }
    return h;
}

} // namespace

// ── Public API ────────────────────────────────────────────────────────────
bool install(uint8_t* exeBase, size_t exeSize)
{
    auto ctx = wrsr::game::GameContext::initialize(
        exeBase, exeSize, wrsr::generated::kEmbeddedOffsetsIni);
    if (!ctx) {
        g_state.store(HookState::AobNotMatched, std::memory_order_relaxed);
        std::snprintf(g_statusText, sizeof(g_statusText),
                      "Hook: ERROR (GameContext init failed)");
        return false;
    }

    // Publish g_gameCtx before installing/enabling any hook so detours never
    // observe an uninitialized layout struct.
    g_gameCtx = std::move(*ctx);

    uint32_t tmpU32 = 0;
    int32_t  tmpI32 = 0;
    if (g_gameCtx.profile.getU32("veh_pulling_off",        tmpU32)) g_off.vehPullingOff      = tmpU32;
    if (g_gameCtx.profile.getU32("veh_curr_bld_off",       tmpU32)) g_off.vehCurrBldOff      = tmpU32;
    if (g_gameCtx.profile.getU32("veh_entering_bay_off",   tmpU32)) g_off.vehEnteringBayOff  = tmpU32;
    if (g_gameCtx.profile.getU32("veh_target_bld_off",     tmpU32)) g_off.vehTargetBldOff    = tmpU32;
    if (g_gameCtx.profile.getU32("veh_parked_bay_off",     tmpU32)) g_off.vehParkedBayOff    = tmpU32;
    if (g_gameCtx.profile.getU32("veh_apron_bld_off",      tmpU32)) g_off.vehApronBldOff     = tmpU32;
    if (g_gameCtx.profile.getU32("veh_type_off",           tmpU32)) g_off.vehTypeOff         = tmpU32;
    if (g_gameCtx.profile.getU32("veh_type_category_off",  tmpU32)) g_off.vehTypeCategoryOff = tmpU32;
    if (g_gameCtx.profile.getU32("veh_cargo_off",          tmpU32)) g_off.vehCargoOff        = tmpU32;
    if (g_gameCtx.profile.getI32("rail_category_min",      tmpI32)) g_off.railCategoryMin    = tmpI32;
    if (g_gameCtx.profile.getI32("rail_category_max",      tmpI32)) g_off.railCategoryMax    = tmpI32;
    if (g_gameCtx.profile.getU32("bld_park_bays_begin_off", tmpU32)) g_off.bldParkBaysBeginOff = tmpU32;
    if (g_gameCtx.profile.getU32("bld_park_bays_end_off",  tmpU32)) g_off.bldParkBaysEndOff  = tmpU32;
    if (g_gameCtx.profile.getU32("bld_bays_begin_off",     tmpU32)) g_off.bldBaysBeginOff    = tmpU32;
    if (g_gameCtx.profile.getU32("bld_bays_end_off",       tmpU32)) g_off.bldBaysEndOff      = tmpU32;
    if (g_gameCtx.profile.getU32("bld_bay_occupied_off",   tmpU32)) g_off.bldBayOccupiedOff  = tmpU32;
    if (g_gameCtx.profile.getU32("bld_active_mover_off",   tmpU32)) g_off.bldActiveMoverOff  = tmpU32;
    if (g_gameCtx.profile.getU32("desc_no_apron_lock_off", tmpU32)) g_off.descNoApronLockOff = tmpU32;

    // Allocate the tracking table once (off the hot path).
    if (!g_table) {
        g_table = new BuildingSlot[kMaxBuildings];
    }

    const MH_STATUS mhInit = MH_Initialize();
    if (mhInit != MH_OK && mhInit != MH_ERROR_ALREADY_INITIALIZED) {
        g_state.store(HookState::AobNotMatched, std::memory_order_relaxed);
        std::snprintf(g_statusText, sizeof(g_statusText),
                      "Hook: ERROR (MinHook init failed %d)", static_cast<int>(mhInit));
        return false;
    }

    auto resolveOrScan = [&](const char* grmlKey, const char* legacySig) -> uint8_t* {
        uintptr_t val = 0;
        if (wrsr::game::resolveNamedOffset(grmlKey, val) && val != 0) {
            return reinterpret_cast<uint8_t*>(val);
        }
        return g_gameCtx.scanSignature(legacySig);
    };
    uint8_t* tickAddr        = resolveOrScan("road_vehicle_tick", "road_vehicle_tick_aob");
    uint8_t* bldMoveAddr     = resolveOrScan("road_vehicle_bld_move", "road_vehicle_bld_move_aob");
    uint8_t* parkingTickAddr = resolveOrScan("road_vehicle_parking_tick", "road_vehicle_parking_tick_aob");
    uint8_t* entryGateAddr   = resolveOrScan("apron_entry_gate", "apron_entry_gate_aob");
    uint8_t* exitGateAddr    = resolveOrScan("apron_exit_gate", "apron_exit_gate_aob");

    if (!tickAddr) {
        g_state.store(HookState::AobNotMatched, std::memory_order_relaxed);
        std::snprintf(g_statusText, sizeof(g_statusText),
                      "Hook: NOT MATCHED (RoadVehicleTick AOB failed)");
        wrsr::log::warn("sba: RoadVehicleTick AOB match failed — SmartBayAccess inactive");
        return false;
    }

    if (MH_CreateHook(tickAddr,
                      reinterpret_cast<void*>(detourRoadVehicleTick),
                      reinterpret_cast<void**>(&g_origRoadVehicleTick)) != MH_OK ||
        MH_EnableHook(tickAddr) != MH_OK) {
        g_state.store(HookState::AobNotMatched, std::memory_order_relaxed);
        std::snprintf(g_statusText, sizeof(g_statusText),
                      "Hook: ERROR (MinHook attach failed)");
        wrsr::log::error("sba: MH_CreateHook/Enable failed for RoadVehicleTick");
        return false;
    }

    if (bldMoveAddr &&
        MH_CreateHook(bldMoveAddr,
                      reinterpret_cast<void*>(detourRoadVehicleBldMove),
                      reinterpret_cast<void**>(&g_origRoadVehicleBldMove)) == MH_OK) {
        MH_EnableHook(bldMoveAddr);
        wrsr::log::info("sba: hooked RoadVehicleBldMove @ RVA 0x%zX",
                        static_cast<size_t>(bldMoveAddr - exeBase));
    }

    if (parkingTickAddr &&
        MH_CreateHook(parkingTickAddr,
                      reinterpret_cast<void*>(detourRoadVehicleParkingTick),
                      reinterpret_cast<void**>(&g_origRoadVehicleParkingTick)) == MH_OK) {
        MH_EnableHook(parkingTickAddr);
        wrsr::log::info("sba: hooked RoadVehicleParkingTick @ RVA 0x%zX",
                        static_cast<size_t>(parkingTickAddr - exeBase));
    }

    // Hook CreateFileW for automatic save-load tracking flush
    void* createFileTarget = nullptr;
    MH_STATUS cfSt = MH_CreateHookApiEx(
        L"kernelbase.dll", "CreateFileW",
        reinterpret_cast<void*>(detourCreateFileW),
        reinterpret_cast<void**>(&g_origCreateFileW),
        &createFileTarget);
    if (cfSt != MH_OK) {
        cfSt = MH_CreateHookApiEx(
            L"kernel32.dll", "CreateFileW",
            reinterpret_cast<void*>(detourCreateFileW),
            reinterpret_cast<void**>(&g_origCreateFileW),
            &createFileTarget);
    }
    if (cfSt == MH_OK && createFileTarget) {
        MH_EnableHook(createFileTarget);
        wrsr::log::info("sba: hooked CreateFileW for save-load flush tracking");
    } else {
        wrsr::log::warn("sba: CreateFileW hook failed (%d) — manual Reset Tracking still available",
                        static_cast<int>(cfSt));
    }

    const size_t rva = static_cast<size_t>(tickAddr - exeBase);
    g_state.store(HookState::Active, std::memory_order_relaxed);
    std::snprintf(g_statusText, sizeof(g_statusText),
                  "Hook: ACTIVE @ SOVIET64.exe+0x%zX (profile: %s)",
                  rva, g_gameCtx.layout.profileName.c_str());
    wrsr::log::info(
        "sba: hooked RoadVehicleTick @ RVA 0x%zX (entryGate=%p exitGate=%p profile=%s)",
        rva, entryGateAddr, exitGateAddr, g_gameCtx.layout.profileName.c_str());

    return true;
}

HookState state() noexcept
{
    return g_state.load(std::memory_order_relaxed);
}

const char* statusText() noexcept
{
    return g_statusText;
}

const char* trackedBuildingsText() noexcept
{
    return g_trackedBuildingsText;
}

const char* batchedEntriesText() noexcept
{
    return g_batchedEntriesText;
}

const char* stuckText() noexcept
{
    return g_stuckText;
}

uint32_t activeTrackedBuildings() noexcept
{
    return g_activeBuildings.load(std::memory_order_relaxed);
}

uint64_t batchedEntriesAllowed() noexcept
{
    return g_batchedEntriesAllowed.load(std::memory_order_relaxed);
}

void resetTracking() noexcept
{
    // Defer the actual table clear to the simulation thread to avoid data races.
    g_flushRequested.store(true, std::memory_order_release);
}

} // namespace sba::hook