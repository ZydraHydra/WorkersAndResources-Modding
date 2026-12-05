#pragma once
// ============================================================================
// config.hpp — SmartBayAccess runtime configuration & INI persistence
// ============================================================================

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

namespace sba {

enum class BayAccessMode : int32_t {
    Vanilla       = 0,
    SameDirection = 1,
    Unrestricted  = 2,
};

inline constexpr BayAccessMode kDefaultMode = BayAccessMode::SameDirection;

class Config {
public:
    static Config& get() noexcept;

    bool load(const std::wstring& dllDir);
    bool save();

    [[nodiscard]] BayAccessMode getMode() const noexcept
    {
        return static_cast<BayAccessMode>(m_mode.load(std::memory_order_relaxed));
    }

    void setMode(BayAccessMode mode) noexcept;

    [[nodiscard]] static const char* modeName(BayAccessMode mode) noexcept;
    [[nodiscard]] const char* modeStatusText() const noexcept { return m_modeStatusText; }

    [[nodiscard]] const std::wstring& iniPath() const noexcept { return m_iniPath; }

    // ── Watchdog / unstuck configuration ──────────────────────────────────
    [[nodiscard]] bool getEnableWatchdog() const noexcept
    {
        return m_enableWatchdog.load(std::memory_order_relaxed) != 0;
    }
    void setEnableWatchdog(bool v) noexcept
    {
        m_enableWatchdog.store(v ? 1 : 0, std::memory_order_relaxed);
    }

    [[nodiscard]] int32_t getStuckEnterSeconds() const noexcept
    {
        return m_stuckEnterSeconds.load(std::memory_order_relaxed);
    }
    void setStuckEnterSeconds(int32_t v) noexcept
    {
        m_stuckEnterSeconds.store(v < 1 ? 1 : v, std::memory_order_relaxed);
    }

    [[nodiscard]] int32_t getStuckReverseSeconds() const noexcept
    {
        return m_stuckReverseSeconds.load(std::memory_order_relaxed);
    }
    void setStuckReverseSeconds(int32_t v) noexcept
    {
        m_stuckReverseSeconds.store(v < 1 ? 1 : v, std::memory_order_relaxed);
    }

    [[nodiscard]] bool getEnableForceReverse() const noexcept
    {
        return m_enableForceReverse.load(std::memory_order_relaxed) != 0;
    }
    void setEnableForceReverse(bool v) noexcept
    {
        m_enableForceReverse.store(v ? 1 : 0, std::memory_order_relaxed);
    }

    [[nodiscard]] int32_t getWatchdogIntervalMs() const noexcept
    {
        return m_watchdogIntervalMs.load(std::memory_order_relaxed);
    }
    void setWatchdogIntervalMs(int32_t v) noexcept
    {
        m_watchdogIntervalMs.store(v < 100 ? 100 : v, std::memory_order_relaxed);
    }

private:
    Config() = default;

    void refreshStatusText() noexcept;

    std::atomic<int32_t> m_mode{static_cast<int32_t>(kDefaultMode)};
    char                 m_modeStatusText[96] = "Active Mode: Same-Direction Batching (Default)";

    std::atomic<int32_t> m_enableWatchdog{1};
    std::atomic<int32_t> m_stuckEnterSeconds{8};
    std::atomic<int32_t> m_stuckReverseSeconds{20};
    std::atomic<int32_t> m_enableForceReverse{0};
    std::atomic<int32_t> m_watchdogIntervalMs{1000};

    mutable std::mutex m_mutex;
    std::wstring       m_iniPath;
};

} // namespace sba