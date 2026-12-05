#pragma once
// ============================================================================
// hook_profiler.hpp — Shared lock-free WRSR hook performance profiler
// ============================================================================
// Header-only, /MT-safe, zero heap allocation / zero mutex on the hot path.
// Each mod DLL gets its own private bucket array (inline globals are merged
// per-module), so a mod only ever reports its own hooks.
//
// Usage:
//   // Once, when the GRML host becomes available (GrmlPluginInit):
//   wrsr::telemetry::SetHost(host);
//   wrsr::telemetry::SetPluginId("author.my_mod");
//
//   // Wrap any hot hook / loop body:
//   WRSR_PROFILE_HOOK("MyMod::MyHook");
//
// Accumulated QPC ticks are drained to GrmlUiApi::ReportHookTiming either:
//   - automatically, at most once per ~1 ms (so numbers stay per-frame even
//     when the mod's F9 tab is not the selected tab), or
//   - explicitly via wrsr::telemetry::Flush(host).
//
// When no GRML host is attached (legacy RML / TesmioLoader / raw DLL), every
// scope reduces to a single relaxed atomic load and does nothing.
// ============================================================================

#include <stdint.h>

#ifdef __cplusplus

#include <windows.h>

#include <atomic>

#include "grml_api.h"

namespace wrsr::telemetry {

inline constexpr size_t kMaxProfileBuckets = 64;

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324) // structure was padded due to alignment specifier (intentional)
#endif
struct alignas(64) ProfileBucket {
    std::atomic<const char*> hook_name{nullptr};
    std::atomic<uint64_t>    calls{0};
    std::atomic<int64_t>     qpc_ticks{0};
};
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

inline std::atomic<const GrmlHostApi*> g_host{nullptr};
inline std::atomic<const char*>        g_plugin_id{"wrsr.mod"};
inline ProfileBucket                   g_buckets[kMaxProfileBuckets];
inline std::atomic<int64_t>            g_last_flush_qpc{0};
inline std::atomic<int64_t>            g_flush_interval_qpc{0}; // ~1 ms, set by InitQpc
inline std::atomic<double>             g_qpc_freq_ms{0.0};

inline void InitQpc() noexcept
{
    if (g_qpc_freq_ms.load(std::memory_order_relaxed) > 0.0) return;
    LARGE_INTEGER freq{};
    if (QueryPerformanceFrequency(&freq) && freq.QuadPart > 0) {
        const double freq_ms = 1000.0 / static_cast<double>(freq.QuadPart);
        g_qpc_freq_ms.store(freq_ms, std::memory_order_relaxed);
        // ~1 ms expressed in QPC ticks (ticks_per_ms = 1 / freq_ms); at least 1 tick.
        const int64_t interval = static_cast<int64_t>(1.0 / freq_ms);
        g_flush_interval_qpc.store(interval > 0 ? interval : 1, std::memory_order_relaxed);
    }
}

inline void SetHost(const GrmlHostApi* host) noexcept
{
    g_host.store(host, std::memory_order_release);
    if (host) InitQpc();
}

inline void SetPluginId(const char* plugin_id) noexcept
{
    g_plugin_id.store(plugin_id ? plugin_id : "wrsr.mod", std::memory_order_release);
}

inline bool IsHosted() noexcept
{
    return g_host.load(std::memory_order_acquire) != nullptr;
}

// Drain every bucket to host->ui->ReportHookTiming. Safe to call from any
// thread; buckets are lock-free. Multiple flushes per frame are fine — the
// GRML registry sums calls and cycles into the same per-frame slot.
inline void Flush(const GrmlHostApi* host) noexcept
{
    if (!host || !host->ui || !host->ui->ReportHookTiming) return;
    const double freq_ms = g_qpc_freq_ms.load(std::memory_order_relaxed);
    if (freq_ms <= 0.0) return;
    const char* plugin_id = g_plugin_id.load(std::memory_order_acquire);
    if (!plugin_id) plugin_id = "wrsr.mod";

    for (size_t i = 0; i < kMaxProfileBuckets; ++i) {
        const char* hook = g_buckets[i].hook_name.load(std::memory_order_acquire);
        if (!hook) continue; // sparse-safe: a later bucket may fill before an earlier one
        const uint64_t calls = g_buckets[i].calls.exchange(0, std::memory_order_relaxed);
        const int64_t  ticks = g_buckets[i].qpc_ticks.exchange(0, std::memory_order_relaxed);
        if (calls > 0) {
            // Report even when ticks == 0 (sub-resolution hooks) so call counts
            // are still tracked; GRML records the calls with 0 ms.
            const double ms = static_cast<double>(ticks) * freq_ms;
            host->ui->ReportHookTiming(plugin_id, hook, calls, ms);
        }
    }
}

// Record an already-measured tick delta and opportunistically auto-flush.
// `now_qpc` is the end timestamp the caller already read (pass 0 to let the
// profiler read it itself). Auto-flush fires at most once per flush interval.
inline void RecordTicks(const char* hook_name, int64_t qpc_ticks, int64_t now_qpc) noexcept
{
    if (!hook_name || qpc_ticks <= 0) return;

    for (size_t i = 0; i < kMaxProfileBuckets; ++i) {
        const char* cur = g_buckets[i].hook_name.load(std::memory_order_acquire);
        if (cur == hook_name) {
            g_buckets[i].calls.fetch_add(1, std::memory_order_relaxed);
            g_buckets[i].qpc_ticks.fetch_add(qpc_ticks, std::memory_order_relaxed);
            break;
        }
        if (cur == nullptr) {
            const char* expected = nullptr;
            if (g_buckets[i].hook_name.compare_exchange_strong(
                    expected, hook_name, std::memory_order_acq_rel) ||
                expected == hook_name) {
                g_buckets[i].calls.fetch_add(1, std::memory_order_relaxed);
                g_buckets[i].qpc_ticks.fetch_add(qpc_ticks, std::memory_order_relaxed);
                break;
            }
        }
    }

    // Time-based auto-flush so buckets never span more than ~1 frame, even when
    // this mod's F9 tab is not selected (GRML only renders the active tab).
    if (IsHosted()) {
        int64_t now = now_qpc;
        if (now == 0) {
            LARGE_INTEGER t{};
            QueryPerformanceCounter(&t);
            now = t.QuadPart;
        }
        const int64_t interval = g_flush_interval_qpc.load(std::memory_order_relaxed);
        int64_t last = g_last_flush_qpc.load(std::memory_order_relaxed);
        if (interval > 0 && (last == 0 || now - last >= interval)) {
            if (g_last_flush_qpc.compare_exchange_strong(last, now, std::memory_order_acq_rel)) {
                Flush(g_host.load(std::memory_order_acquire));
            }
        }
    }
}

inline void RecordTicks(const char* hook_name, int64_t qpc_ticks) noexcept
{
    RecordTicks(hook_name, qpc_ticks, 0);
}

// RAII scope: measures the lifetime of a hook / loop body.
class ProfileScope {
public:
    explicit ProfileScope(const char* hook_name) noexcept : name_(hook_name)
    {
        if (IsHosted()) {
            QueryPerformanceCounter(&start_);
        } else {
            start_.QuadPart = 0;
        }
    }

    ~ProfileScope() noexcept
    {
        if (start_.QuadPart != 0) {
            LARGE_INTEGER end{};
            QueryPerformanceCounter(&end);
            RecordTicks(name_, end.QuadPart - start_.QuadPart, end.QuadPart);
        }
    }

    ProfileScope(const ProfileScope&)            = delete;
    ProfileScope& operator=(const ProfileScope&) = delete;

private:
    const char*   name_;
    LARGE_INTEGER start_{};
};

} // namespace wrsr::telemetry

#ifndef WRSR_PROFILE_CONCAT_INNER
#define WRSR_PROFILE_CONCAT_INNER(a, b) a##b
#endif
#ifndef WRSR_PROFILE_CONCAT
#define WRSR_PROFILE_CONCAT(a, b) WRSR_PROFILE_CONCAT_INNER(a, b)
#endif
#ifndef WRSR_PROFILE_HOOK
#define WRSR_PROFILE_HOOK(name) \
    ::wrsr::telemetry::ProfileScope WRSR_PROFILE_CONCAT(_wrsrProf_, __LINE__)(name)
#endif

#endif // __cplusplus