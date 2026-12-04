#include "ShadowUI.hpp"
#include "ShadowHooks.hpp"

#include <cstdio>

namespace ShadowEconomy
{

namespace
{

const char* DirectiveLabel(int32_t d)
{
    switch (d)
    {
    case 0:
        return "0 - Corrupt Tolerance (Party HQ Research)";
    case 2:
        return "2 - Anti-Smuggling Taskforce (Party HQ Research)";
    case 1:
    default:
        return "1 - Routine Policing (Default / Party HQ Research)";
    }
}

const char* StageLabel(uint32_t s)
{
    switch (s)
    {
    case 1:
        return "CapBld";
    case 2:
        return "CapCit";
    case 3:
        return "CapVeh";
    case 4:
        return "AsyncWorker";
    case 5:
        return "Committing";
    default:
        return "Idle";
    }
}

void GRML_CALL RenderShadowTab(const GrmlUiApi* ui, void* /*userData*/)
{
    if (!ui)
    {
        return;
    }

    auto& rt = ShadowRuntime::Instance();
    ShadowConfig cfg = rt.GetConfigCopy();
    const HookRuntimeStatus st = rt.GetStatusCopy();
    const ShadowStats stats = rt.GetStatsCopy();
    bool uiEdited = false;

    ui->Text("Shadow Economy — Tuning & Diagnostics");
    ui->Separator();

    if (st.inGame && !st.crimeAndJusticeEnabled)
    {
        if (ui->TextColored)
        {
            ui->TextColored(
                0xFF5555FFu,
                "PAUSED: Crime & Justice is disabled in this save! Enable Crime & Justice in game settings so Police Stations, Courthouses, and Prisons can be built for Shadow Economy to work.");
        }
        else
        {
            ui->Text("PAUSED: Crime & Justice must be enabled in game settings for Shadow Economy to work.");
        }
        ui->Separator();
    }

    auto tip = [&](const char* msg)
    {
        if (ui->SetItemTooltip)
        {
            ui->SetItemTooltip("%s", msg);
        }
    };

    uint8_t enabled = cfg.enabled ? 1 : 0;
    if (ui->Checkbox("Enable Shadow Economy", &enabled))
    {
        cfg.enabled = (enabled != 0);
        uiEdited = true;
    }
    tip("Master toggle for Shadow Economy simulation (requires Crime & Justice enabled in save settings).");

    ui->Text("Active Ministry Directive: %s", DirectiveLabel(cfg.directive));
    tip("Set purely via the in-game Party HQ Research Tree (MVD: Shadow Economy Doctrine).");

    if (ui->SliderInt("Rollover Interval (days)", &cfg.rolloverIntervalDays, 1, 14, "%d d"))
    {
        uiEdited = true;
    }
    tip("How many in-game days pass between underground economy cycles (default 1 day).");

    ui->Separator();
    ui->Text("One-Click Balance Profiles");
    if (ui->Button("Light"))
    {
        ShadowEngine::ApplyBalancePreset(cfg, BalancePreset::Light);
        uiEdited = true;
    }
    tip("Casual balance: 4% network, 2% skimming, 800m police radius, 30d vehicle idle threshold, stricter loyalty checks.");
    if (ui->SameLine) ui->SameLine();
    if (ui->Button("Standard"))
    {
        ShadowEngine::ApplyBalancePreset(cfg, BalancePreset::Standard);
        uiEdited = true;
    }
    tip("Recommended balanced default: 8% network, 3.5% skimming, 650m police radius, 21d vehicle idle threshold.");
    if (ui->SameLine) ui->SameLine();
    if (ui->Button("Hardcore"))
    {
        ShadowEngine::ApplyBalancePreset(cfg, BalancePreset::Hardcore);
        uiEdited = true;
    }
    tip("Punishing black market: 15% network, 6% skimming, 500m police radius, 10d vehicle idle threshold, rampant bribery.");
    if (ui->SameLine) ui->SameLine();
    if (ui->Button("Chaos"))
    {
        ShadowEngine::ApplyBalancePreset(cfg, BalancePreset::Chaos);
        uiEdited = true;
    }
    tip("Maximum syndicate pressure: 25% network, 10% skimming, 400m police radius, 5d vehicle idle threshold.");

    ui->Separator();
    if (ui->CollapsingHeader("Tuning Settings", 0))
    {
        ui->Text("Network & Deterrence");
        uiEdited |= (ui->SliderFloat("Initial Network (%)", &cfg.initialNetworkPct, 0.0f, 50.0f, "%.1f%%") != 0);
        tip("Base share of adults in the underground network. Scales down (~0.35x) in prosperous times and spikes (up to 2.5x) during starvation or unemployment.");

        uiEdited |= (ui->SliderFloat("Skimming Rate (%)", &cfg.skimmingRatePct, 0.5f, 25.0f, "%.1f%%") != 0);
        tip("Base percentage of goods skimmed from shops, warehouses, factories, and Customs Houses per cycle.");

        uiEdited |= (ui->SliderFloat("Police Coverage Radius (m)", &cfg.policeCoverageRadius, 100.0f, 1500.0f, "%.0f m") != 0);
        tip("Radius around staffed Police Stations & Secret Police where skimming is suppressed by 75%+.");

        uiEdited |= (ui->SliderFloat("Skimming Range (m)", &cfg.skimmingRangeM, 200.0f, 3000.0f, "%.0f m") != 0);
        tip("Base distance from home a criminal can reach to skim. Personal cars grant 2.5x reach; Kingpin virtual fleet adds +1,500m per truck.");

        float taskforceRub = static_cast<float>(cfg.taskforceDailyRub);
        if (ui->SliderFloat("Taskforce Daily Cost (RUB)", &taskforceRub, 0.0f, 2000.0f, "%.0f RUB"))
        {
            cfg.taskforceDailyRub = static_cast<double>(taskforceRub);
            uiEdited = true;
        }
        tip("Daily treasury cost in Rubles when Directive 2 (Anti-Smuggling Taskforce) is researched and active.");

        ui->Separator();
        ui->Text("Vehicles & Bribery");
        uiEdited |= (ui->SliderInt("Min Vehicle Idle Days", &cfg.minVehicleIdleDays, 1, 60, "%d d") != 0);
        tip("Days a vehicle must sit idle with no assigned line inside a CO, Depot, Technical Office, or Scrapyard before Tier 3+ criminals can strip or steal it.");

        uiEdited |= (ui->SliderInt("Forged Paper Fee (USD)", &cfg.forgedPaperFeeUsd, 0, 1000, "$%d") != 0);
        tip("Bribe paid in USD to a disloyal official (City Hall, Courthouse, Police, or Secret Police) to forge grey-market car registration papers.");

        uiEdited |= (ui->SliderFloat("Bribe Leverage Progress (%)", &cfg.bribeLeverageProgressPct, 10.0f, 95.0f, "%.0f%%") != 0);
        tip("Minimum police investigation progress required before a corrupt detective can identify and shake down the suspect for a bribe.");

        uiEdited |= (ui->SliderFloat("Bribe Loyalty Threshold (%)", &cfg.bribeLoyaltyThreshold, 5.0f, 95.0f, "%.0f%%") != 0);
        tip("Police officers with loyalty below this threshold will accept USD bribes to bury active crime cases instead of sending suspects to court.");

        uiEdited |= (ui->SliderFloat("Jailbreak Loyalty Threshold (%)", &cfg.jailbreakLoyaltyThreshold, 5.0f, 95.0f, "%.0f%%") != 0);
        tip("Prisons with average guard loyalty below this threshold allow wealthy Tier 5 Kingpins to buy their way out of custody.");

        uiEdited |= (ui->SliderInt("Jailbreak Cost (USD)", &cfg.jailbreakCostUsd, 500, 10000, "$%d") != 0);
        tip("Dirty USD cut a Tier 5 Kingpin must pay corrupt prison guards to escape custody (triggers a HUD alert).");
    }

    if (uiEdited)
    {
        rt.UpdateConfig(cfg);
    }

    ui->Separator();
    if (ui->Button("Save to INI"))
    {
        rt.SaveConfigToIni();
    }
    tip("Persist current tuning sliders to ShadowEconomy.ini.");
    ui->SameLine();
    if (ui->Button("Reset Defaults"))
    {
        rt.ResetConfigToDefaults();
    }
    tip("Restore all tuning sliders to default values (does not change researched Ministry Directive).");

    ui->Separator();
    if (ui->CollapsingHeader("Dev / Debug", 0))
    {
        if (ui->Button("Trigger Daily Shadow Tick"))
        {
            rt.TriggerManualDailyTick();
        }
        tip("Immediately schedule one Shadow Economy cycle on the next simulation tick.");
        if (ui->SameLine) ui->SameLine();
        uint8_t dbgLog = cfg.debugLogging ? 1 : 0;
        if (ui->Checkbox("Debug Logging (grml.log)", &dbgLog))
        {
            cfg.debugLogging = (dbgLog != 0);
            rt.UpdateConfig(cfg);
        }
        tip("Write detailed criminal spending, fleet, vehicle theft, bribe, and save-lifecycle logs to grml.log.");

        ui->Text(
            "Offsets:%s Opt:%u/%u | sim_step:%s fopen:%s GetStr:%s | Research:%u/3",
            st.offsetsResolved ? "OK" : "FAIL",
            st.resolvedOptionalCount,
            st.totalOptionalCount,
            st.simStepHooked ? "OK" : "NO",
            st.fopenHooked ? "OK" : "NO",
            st.getStringHooked ? "OK" : "NO",
            st.researchNodesFound);

        ui->Text(
            "Save:%s | Day:%d Ticks:%llu | Stage:%s Pending:%u | Westpaket:%s",
            st.activeSaveName.empty() ? "(none)" : st.activeSaveName.c_str(),
            stats.lastProcessedDay,
            static_cast<unsigned long long>(stats.totalTicks),
            StageLabel(st.pipeStage),
            st.pendingMutations,
            st.familyRemittancesDetected ? "Yes" : "No");

        ui->Text(
            "Snap B:%u(Skim:%u) C:%u V:%u Cr:%u | Cap:%.2fms Work:%.2fms Commit:%.2fms Peak:%.2fms",
            st.lastSnapBuildings,
            st.lastSnapSkimTargets,
            st.lastSnapCitizens,
            st.lastSnapVehicles,
            st.lastSnapCrimes,
            st.lastCaptureMs,
            st.lastWorkerMs,
            st.lastCommitMs,
            st.peakSimStepMs);

        ui->Text(
            "Criminals:%llu (T1:%llu T2:%llu T3:%llu T4:%llu T5:%llu) | IdleVeh:%llu Ledger:%llu Fleet:%llu",
            static_cast<unsigned long long>(stats.activeCriminals),
            static_cast<unsigned long long>(stats.tierCounts[0]),
            static_cast<unsigned long long>(stats.tierCounts[1]),
            static_cast<unsigned long long>(stats.tierCounts[2]),
            static_cast<unsigned long long>(stats.tierCounts[3]),
            static_cast<unsigned long long>(stats.tierCounts[4]),
            static_cast<unsigned long long>(stats.trackedIdleVehicles),
            static_cast<unsigned long long>(stats.chopShopCount),
            static_cast<unsigned long long>(stats.totalVirtualFleet));

        ui->Text(
            "USD Skimmed:$%.0f Bribes:$%.0f | Strip:%llu Steal:%llu Fence:%llu Jailbreak:%llu | Purged:%llu (Missing:%llu NameMismatch:%llu AgeMismatch:%llu NonAdult:%llu)",
            stats.totalSkimmedUsd,
            stats.totalBribesUsd,
            static_cast<unsigned long long>(stats.totalVehiclesStripped),
            static_cast<unsigned long long>(stats.totalVehiclesStolen),
            static_cast<unsigned long long>(stats.totalCarsFenced),
            static_cast<unsigned long long>(stats.totalJailbreaks),
            static_cast<unsigned long long>(stats.purgedRecycledSlots),
            static_cast<unsigned long long>(stats.purgedMissing),
            static_cast<unsigned long long>(stats.purgedName),
            static_cast<unsigned long long>(stats.purgedAge),
            static_cast<unsigned long long>(stats.purgedNotAdult));

        if (ui->CollapsingHeader("Top 50 Criminals", 0))
        {
            const auto top = rt.GetTopCriminalsCopy();
            if (top.empty())
            {
                ui->Text("No tracked criminals yet.");
            }
            else if (ui->BeginTable && ui->EndTable && ui->TableNextRow && ui->TableNextColumn)
            {
                if (ui->BeginTable("ShadowTop50", 9, 0x00000001 | 0x00000040 | 0x00000080))
                {
                    if (ui->TableSetupColumn && ui->TableHeadersRow)
                    {
                        ui->TableSetupColumn("#", 0.0f);
                        ui->TableSetupColumn("Citizen", 0.0f);
                        ui->TableSetupColumn("Tier", 0.0f);
                        ui->TableSetupColumn("USD", 0.0f);
                        ui->TableSetupColumn("Stash", 0.0f);
                        ui->TableSetupColumn("Fleet", 0.0f);
                        ui->TableSetupColumn("Camo", 0.0f);
                        ui->TableSetupColumn("Prison", 0.0f);
                        ui->TableSetupColumn("LastDay", 0.0f);
                        ui->TableHeadersRow();
                    }
                    for (size_t i = 0; i < top.size(); ++i)
                    {
                        const auto& c = top[i];
                        ui->TableNextRow();
                        ui->TableNextColumn(); ui->Text("%zu", i + 1);
                        ui->TableNextColumn(); ui->Text("#%u", c.citizenIndex);
                        ui->TableNextColumn(); ui->Text("T%d", c.tier);
                        ui->TableNextColumn(); ui->Text("$%.0f", c.usd);
                        ui->TableNextColumn(); ui->Text("%.1f", c.stashUnits);
                        ui->TableNextColumn(); ui->Text("%u", static_cast<unsigned>(c.fleetSize));
                        ui->TableNextColumn(); ui->Text("%u", static_cast<unsigned>(c.sanitationCamo));
                        ui->TableNextColumn(); ui->Text("%s", c.inPrison ? "Yes" : "No");
                        ui->TableNextColumn(); ui->Text("%d", c.lastActivityDay);
                    }
                    ui->EndTable();
                }
            }
            else
            {
                for (size_t i = 0; i < top.size(); ++i)
                {
                    const auto& c = top[i];
                    ui->Text(
                        "%2zu. #%u | T%d | $%.0f | Stash:%.1f | Fleet:%u (Camo:%u) | %s | Day:%d",
                        i + 1,
                        c.citizenIndex,
                        c.tier,
                        c.usd,
                        c.stashUnits,
                        static_cast<unsigned>(c.fleetSize),
                        static_cast<unsigned>(c.sanitationCamo),
                        c.inPrison ? "Prison" : "Free",
                        c.lastActivityDay);
                }
            }
        }
    }

    ui->Separator();
    if (ui->CollapsingHeader("Recent Syndicate Alerts", 0))
    {
        const auto alerts = rt.GetRecentAlertsCopy();
        if (alerts.empty())
        {
            ui->Text("No syndicate alerts recorded yet this session.");
        }
        else
        {
            for (auto it = alerts.rbegin(); it != alerts.rend(); ++it)
            {
                ui->Text("[Day %d] %s: %s", it->day, it->title.c_str(), it->body.c_str());
            }
        }
    }
}

} // namespace

void RegisterShadowTab(const GrmlHostApi* host)
{
    if (!host || !host->ui || !host->ui->RegisterTab)
    {
        return;
    }
    int tabId = host->ui->RegisterTab("shadoweconomy", "Shadow Economy", &RenderShadowTab, nullptr);
    if (tabId >= 0 && host->ui->SetTabMainMenuAvailable)
    {
        host->ui->SetTabMainMenuAvailable(tabId, 1);
    }
}

} // namespace ShadowEconomy
