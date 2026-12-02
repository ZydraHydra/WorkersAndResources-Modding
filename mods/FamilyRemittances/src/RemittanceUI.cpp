// ============================================================================
// RemittanceUI.cpp — GRML F9 Mod Settings "Westpaket" tab
// ============================================================================

#include "RemittanceUI.hpp"
#include "RemittanceEngine.hpp"
#include "RemittanceHooks.hpp"

#include <cstdio>
#include <filesystem>

#include "grml_api.h"
#include "mod_overlay.h"

namespace westpaket::ui {

namespace {

std::filesystem::path g_iniPath;
char                  g_feedback[192]       = "Adjust policy or sliders; click Save to INI to persist.";
char                  g_policyStatus[128]   = "Policy: 1 - Standard Monitoring";
char                  g_telemetryText[512]  = "Waiting for monthly remittance cycle...";
RemittanceConfig      g_uiCfg{};

const char* const kPolicyItems[3] = {
    "0 - Open Intershop (100% delivery, 1.25x USD, 1.25x decay)",
    "1 - Standard Monitoring (100% delivery, 1.0x USD, 1.0x decay)",
    "2 - Strict Confiscation (seize parcels, 0 USD, -4% happy, +RUB)"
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
            row("Last Month RUB (Seized +35%%)", "%.2f RUB", tel.lastMonthRub);
            row("Cumulative RUB (Seized +35%%)", "%.2f RUB", tel.cumulativeRub);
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

namespace {

void syncPolicyLabel() noexcept
{
    const int32_t m = g_uiCfg.policyMode;
    std::snprintf(g_policyStatus, sizeof(g_policyStatus), "Active Policy: %s",
                  (m >= 0 && m <= 2) ? kPolicyItems[m] : "Unknown");
}

void WRSR_OVERLAY_CALL onStandaloneSliderChanged(void* /*userData*/)
{
    RemittanceEngine::get().setConfig(g_uiCfg);
}

void WRSR_OVERLAY_CALL onStandalonePolicyClicked(void* userData)
{
    g_uiCfg.policyMode = static_cast<int32_t>(reinterpret_cast<intptr_t>(userData));
    RemittanceEngine::get().setConfig(g_uiCfg);
    syncPolicyLabel();
}

void WRSR_OVERLAY_CALL onStandaloneSave(void* /*userData*/)
{
    if (!g_iniPath.empty() && RemittanceEngine::get().saveIni(g_iniPath)) {
        std::snprintf(g_feedback, sizeof(g_feedback), "Saved settings to FamilyRemittances.ini.");
    } else {
        std::snprintf(g_feedback, sizeof(g_feedback), "ERROR: Failed to write FamilyRemittances.ini.");
    }
}

void WRSR_OVERLAY_CALL onStandaloneTrigger(void* /*userData*/)
{
    if (hooks::triggerManualCycle()) {
        std::snprintf(g_feedback, sizeof(g_feedback), "Executed manual monthly remittance cycle.");
    } else {
        std::snprintf(g_feedback, sizeof(g_feedback), "Load into an active republic first.");
    }
}

void WRSR_OVERLAY_CALL onStandaloneFrame(void* /*userData*/)
{
    const auto tel = RemittanceEngine::get().getTelemetrySnapshot();
    std::snprintf(g_telemetryText, sizeof(g_telemetryText),
                  "Tied Citizens: %u / %u (%.1f%%) | Last Month: $%.2f USD / %.2f RUB | Total: $%.2f USD / %.2f RUB\n"
                  "Delivered: %u | Confiscated: %u | Avg Loyalty Delta: %+.2f%% | Date: %04d-%02d-%02d",
                  tel.tiedCitizens, tel.totalLivingCitizens, tel.tiedPopulationPct,
                  tel.lastMonthUsd, tel.lastMonthRub, tel.cumulativeUsd, tel.cumulativeRub,
                  tel.lastMonthDelivered, tel.lastMonthConfiscated,
                  tel.lastMonthAvgLoyaltyDeltaPct,
                  tel.currentYear, tel.currentMonth, tel.currentDay);
}

} // namespace

void registerStandaloneTab(const std::filesystem::path& iniPath) noexcept
{
    g_iniPath = iniPath;
    g_uiCfg   = RemittanceEngine::get().getConfigSnapshot();
    syncPolicyLabel();

    if (!ModOverlay_Initialize()) {
        return;
    }

    ModTabDesc tab{};
    tab.struct_size = sizeof(ModTabDesc);
    tab.tab_id      = "familyremittances";
    tab.title       = "Westpaket";
    tab.on_save     = &onStandaloneSave;
    tab.user_data   = nullptr;

    const int32_t tabId = RegisterModTab(&tab);
    if (tabId < 0) {
        return;
    }
    SetTabMainMenuAvailable(tabId, 1);
    SetTabFrameCallback(tabId, &onStandaloneFrame, nullptr);

    ModLabelDesc statusLbl{};
    statusLbl.struct_size = sizeof(ModLabelDesc);
    statusLbl.text        = hooks::statusText();
    statusLbl.rgba_color  = (hooks::status() == hooks::HookStatus::Active) ? 0xA6D973FFu : 0xE67373FFu;
    AddLabel(tabId, &statusLbl);

    ModLabelDesc policyLbl{};
    policyLbl.struct_size      = sizeof(ModLabelDesc);
    policyLbl.text             = g_policyStatus;
    policyLbl.separator_before = 1;
    policyLbl.rgba_color       = 0xE6C873FFu;
    AddLabel(tabId, &policyLbl);

    struct PolicyBtn { const char* label; intptr_t mode; uint8_t sameLine; };
    static constexpr PolicyBtn kBtns[] = {
        { "Open Intershop",      0, 0 },
        { "Standard Monitoring", 1, 1 },
        { "Strict Confiscation", 2, 1 },
    };
    for (const auto& b : kBtns) {
        ModButtonDesc btn{};
        btn.struct_size = sizeof(ModButtonDesc);
        btn.label       = b.label;
        btn.same_line   = b.sameLine;
        btn.on_click    = &onStandalonePolicyClicked;
        btn.user_data   = reinterpret_cast<void*>(b.mode);
        AddButton(tabId, &btn);
    }

    auto addSlider = [&](const char* label, float* ptr, float mn, float mx, const char* fmt) {
        ModFloatSliderDesc s{};
        s.struct_size = sizeof(ModFloatSliderDesc);
        s.label       = label;
        s.value       = ptr;
        s.min_value   = mn;
        s.max_value   = mx;
        s.format      = fmt;
        s.on_change   = &onStandaloneSliderChanged;
        AddFloatSlider(tabId, &s);
    };
    addSlider("Initial Ties %", &g_uiCfg.initialTiesPct, 0.0f, 100.0f, "%.1f%%");
    addSlider("Generational Retention %", &g_uiCfg.generationalRetentionPct, 0.0f, 100.0f, "%.1f%%");
    addSlider("USD Skim / Month", &g_uiCfg.usdPerHouseholdMonth, 0.0f, 50.0f, "$%.2f");
    addSlider("Consumer Relief %", &g_uiCfg.consumerReliefPct, 0.0f, 100.0f, "%.1f%%");
    addSlider("Loyalty Decay % / Month", &g_uiCfg.loyaltyDecayPct, 0.0f, 10.0f, "%.2f%%");
    addSlider("Confiscation Rate % (Mode 2)", &g_uiCfg.confiscationRatePct, 0.0f, 100.0f, "%.1f%%");

    ModLabelDesc telLbl{};
    telLbl.struct_size      = sizeof(ModLabelDesc);
    telLbl.text             = g_telemetryText;
    telLbl.separator_before = 1;
    telLbl.rgba_color       = 0xE6C873FFu;
    AddLabel(tabId, &telLbl);

    ModButtonDesc saveBtn{};
    saveBtn.struct_size = sizeof(ModButtonDesc);
    saveBtn.label       = "Save to INI";
    saveBtn.same_line   = 0;
    saveBtn.on_click    = &onStandaloneSave;
    AddButton(tabId, &saveBtn);

    ModButtonDesc trigBtn{};
    trigBtn.struct_size = sizeof(ModButtonDesc);
    trigBtn.label       = "Trigger Monthly Remittance Cycle";
    trigBtn.same_line   = 1;
    trigBtn.on_click    = &onStandaloneTrigger;
    AddButton(tabId, &trigBtn);

    ModLabelDesc fbLbl{};
    fbLbl.struct_size = sizeof(ModLabelDesc);
    fbLbl.text        = g_feedback;
    fbLbl.rgba_color  = 0xAAA28AFFu;
    AddLabel(tabId, &fbLbl);
}

} // namespace westpaket::ui
