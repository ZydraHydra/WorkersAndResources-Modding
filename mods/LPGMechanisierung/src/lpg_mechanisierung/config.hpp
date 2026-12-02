#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>

namespace lpg
{

class Config
{
  public:
    static Config& get() noexcept;

    bool load(const std::filesystem::path& iniPath) noexcept;
    bool save(const std::filesystem::path& iniPath) noexcept;
    bool saveCurrent() noexcept;

    void syncFromUi() noexcept;
    void syncToUi() noexcept;

    bool    isEnabled() const noexcept { return m_enabled.load(std::memory_order_relaxed); }
    bool    scanOnSaveLoad() const noexcept { return m_scanOnSaveLoad.load(std::memory_order_relaxed); }
    int32_t scanIntervalSec() const noexcept { return m_scanIntervalSec.load(std::memory_order_relaxed); }

    void setEnabled(bool v) noexcept;
    void setScanOnSaveLoad(bool v) noexcept;
    void setScanIntervalSec(int32_t sec) noexcept;

    // UI-bound POD fields (read/written on UI thread, published to atomics)
    uint8_t uiEnabled{1};
    uint8_t uiScanOnSaveLoad{1};
    int32_t uiScanIntervalInt{10};
    float   uiScanIntervalFloat{10.0f};

  private:
    Config() = default;

    std::atomic<bool>     m_enabled{true};
    std::atomic<bool>     m_scanOnSaveLoad{true};
    std::atomic<int32_t>  m_scanIntervalSec{10};
    std::filesystem::path m_iniPath;
};

} // namespace lpg
