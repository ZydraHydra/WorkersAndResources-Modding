#pragma once
// ============================================================================
// RemittanceUI.hpp — GRML F9 Mod Settings "Westpaket" tab
// ============================================================================

#include <filesystem>

struct GrmlHostApi;

namespace westpaket::ui {

void registerTab(const GrmlHostApi* host, const std::filesystem::path& iniPath) noexcept;
void registerStandaloneTab(const std::filesystem::path& iniPath) noexcept;

} // namespace westpaket::ui
