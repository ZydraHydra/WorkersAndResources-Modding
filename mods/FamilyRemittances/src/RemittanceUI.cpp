// ============================================================================
// RemittanceUI.cpp — GRML F9 Mod Settings "Westpaket" tab
// ============================================================================

#include "RemittanceUI.hpp"
#include "RemittanceEngine.hpp"
#include "RemittanceHooks.hpp"

#include <cstdio>
#include <filesystem>

#include "grml_api.h"

namespace westpaket::ui {

namespace {

std::filesystem::path g_iniPath;
char                  g_feedback[192] = "Adjust policy or sliders; click Save to INI to persist.";

const char* const kPolicyItems[3] = {
    "0 - Open Intershop (100% delivery, 1.25x USD, 1.25x decay)",
    "1 - Standard Monitoring (100% delivery, 1.0x USD, 1.0x decay)",
    "2 - Strict Confiscation (seize parcels, 0 USD, -4% happy, +customs)"
};

void GRML_CALL renderWestpaketTab(const GrmlUiApi* ui, void* /*user_data*/)
{
    if (!ui) return;

    const auto st = hooks::status();
    const uint32_t statusColor =
        (st == hooks::HookStatus::Active) ? 0xA6D973FFu :
        (st == hooks::HookStatus::Pending) ? 0xE6C873FFu : 0xE67373FFu;

    ui->TextColored(statusColor, "%s", hooks::statusText());
    ui->TextWrapped("GDR Westpaket & Intershop mechanics: Western family parcels relieve consumer needs, "
                    "skim hard-currency USD into the Republic treasury, and gradually erode ideological loyalty.");
    ui->Separator();

    RemittanceConfig cfg = RemittanceEngine::get().getConfigSnapshot();
    bool changed = false;

    if (ui->CollapsingHeader("Customs Policy & Tuning", 1)) {
        if (ui->Combo && ui->Combo("Policy Regime", &cfg.policyMode, kPolicyItems, 3)) {
            changed = true;
        }
        if (ui->SetItemTooltip) {
            ui->SetItemTooltip("Select border customs stance toward incoming Western family parcels.");
        }

        if (ui->SliderFloat("Initial Ties %", &cfg.initialTiesPct, 0.0f, 100.0f, "%.1f%%")) {
            changed = true;
        }
        if (ui->SliderFloat("Generational Retention %", &cfg.generationalRetentionPct, 0.0f, 100.0f, "%.1f%%")) {
            changed = true;
        }
        if (ui->SliderFloat("USD Skim / Month", &cfg.usdPerHouseholdMonth, 0.0f, 50.0f, "$%.2f")) {
            changed = true;
        }
        if (ui->SliderFloat("Consumer Relief %", &cfg.consumerReliefPct, 0.0f, 100.0f, "%.1f%%")) {
            changed = true;
        }
        if (ui->SliderFloat("Loyalty Decay % / Month", &cfg.loyaltyDecayPct, 0.0f, 10.0f, "%.2f%%")) {
            changed = true;
        }
        if (ui->SliderFloat("Confiscation Rate % (Mode 2)", &cfg.confiscationRatePct, 0.0f, 100.0f, "%.1f%%")) {
            changed = true;
        }

        if (changed) {
            RemittanceEngine::get().setConfig(cfg);
        }

        if (ui->Button("Save to INI")) {
            if (!g_iniPath.empty() && RemittanceEngine::get().saveIni(g_iniPath)) {
                std::snprintf(g_feedback, sizeof(g_feedback), "Saved settings to FamilyRemittances.ini.");
            } else {
                std::snprintf(g_feedback, sizeof(g_feedback), "ERROR: Failed to write FamilyRemittances.ini.");
            }
        }
        ui->SameLine();
        ui->TextColored(0xAAA28AFFu, "%s", g_feedback);
    }

    ui->Separator();

    if (ui->CollapsingHeader("Live Telemetry & Ledger", 1)) {
        const RemittanceTelemetry tel = RemittanceEngine::get().getTelemetrySnapshot();

        if (ui->BeginTable && ui->BeginTable("##westpaket_ledger", 2, GRML_TABLE_BORDERS | GRML_TABLE_ROW_BG)) {
            ui->TableSetupColumn("Metric", 240.0f);
            ui->TableSetupColumn("Value", 220.0f);
            ui->TableHeadersRow();

            auto row = [&](const char* label, const char* fmt, auto... args) {
                ui->TableNextRow();
                ui->TableNextColumn();
                ui->Text("%s", label);
                ui->TableNextColumn();
                ui->Text(fmt, args...);
            };

            row("Citizens with Western Ties", "%u / %u (%.1f%%)",
                tel.tiedCitizens, tel.totalLivingCitizens, tel.tiedPopulationPct);
            row("Last Month USD Harvested", "$%.2f", tel.lastMonthUsd);
            row("Cumulative USD Harvested", "$%.2f", tel.cumulativeUsd);
            row("Last Month Parcels Delivered", "%u", tel.lastMonthDelivered);
            row("Last Month Parcels Confiscated", "%u", tel.lastMonthConfiscated);
            row("Avg Loyalty Delta (Tied)", "%+.2f%%", tel.lastMonthAvgLoyaltyDeltaPct);
            row("Escape-Risk Tied Citizens", "%u", tel.atRiskEscapeCitizens);
            row("Last Processed Date", "%04d-%02d-%02d (Cycles: %u)",
                tel.currentYear, tel.currentMonth, tel.currentDay, tel.cyclesExecuted);

            ui->EndTable();
        }
    }

    ui->Separator();

    const bool inGame = hooks::isInGameWorld();
    ui->BeginDisabled(inGame ? 0 : 1);
    if (ui->Button("Trigger Monthly Remittance Cycle")) {
        if (hooks::triggerManualCycle()) {
            std::snprintf(g_feedback, sizeof(g_feedback),
                          "Executed manual monthly remittance cycle.");
        } else {
            std::snprintf(g_feedback, sizeof(g_feedback),
                          "Manual cycle skipped (world/citizen pool not ready).");
        }
    }
    ui->EndDisabled();
    if (!inGame && ui->SetItemTooltip) {
        ui->SetItemTooltip("Load into an active republic to trigger a remittance cycle.");
    }
}

} // namespace

void registerTab(const GrmlHostApi* host, const std::filesystem::path& iniPath) noexcept
{
    g_iniPath = iniPath;
    if (!host || !host->ui || !host->ui->RegisterTab) {
        return;
    }
    const int32_t tabId = host->ui->RegisterTab(
        "familyremittances", "Westpaket", &renderWestpaketTab, nullptr);
    if (tabId >= 0 && host->ui->SetTabMainMenuAvailable) {
        host->ui->SetTabMainMenuAvailable(tabId, 1);
    }
}

} // namespace westpaket::ui
