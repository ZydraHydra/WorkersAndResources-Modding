# Shadow Economy (`shadoweconomy`)

> **Alpha Status:** Shadow Economy is a pure **Glorious Republic Mod Loader (GRML)** v2 plugin for *Workers & Resources: Soviet Republic* (`SOVIET64.exe` `1.2.0.9`). Thresholds, payouts, and progression speeds likely still need real-world **balancing**—feedback from more players and different republic sizes is very welcome!

> **Important:** Shadow Economy stores all persistent syndicate, chop-shop, and black-market USD state in GRML's external sidecar (`%LOCALAPPDATA%\GRML\mod_data\shadoweconomy\<save>\shadoweconomy.bin`) and **never** modifies your vanilla save files.

> **Requires Crime & Justice Enabled:** You **must** enable **Crime & Justice** in your republic settings—when Crime & Justice is disabled, Police Stations, Courthouses, Prisons, and Secret Police cannot be built, leaving the underground economy completely uncontested.

> **Hardcore / Unforgiving Mod:** Shadow Economy is intentionally **tough**—if you leave goods stocked or vehicles sitting idle in unguarded areas, criminals **will steal everything they can get their hands on** (from shops, warehouses, factories, Customs Houses, Construction Offices, Depots, Technical Offices, and Scrapyards—even when workers aren't active there). Use the **One-Click Balance Profiles** (`Light`, `Standard`, `Hardcore`, `Chaos`) in `F9` to tune the pressure to match your republic!

> **Recommended Save Size:** Best experienced on a **new or growing republic**. On large late-game republics with thousands of citizens, unpoliced warehouses, and idle vehicle fleets, the default `12%` criminal cohort can escalate into mayhem quickly—click **Light** or **Standard** in `F9` (or lower `Initial Network (%)` and `Skimming Rate (%)`) when enabling on a big existing save.

## Quick Start (For Players New to Mod Loaders)

1. Install **Glorious Republic Mod Loader (GRML)** into your *Workers & Resources: Soviet Republic* game folder.
2. Subscribe to **Shadow Economy** on Steam Workshop (or deploy locally via `.\scripts\deploy.ps1 -Mod ShadowEconomy`).
3. Launch the game and press **`F9`** to open the GRML Mod Settings hub and select the **Shadow Economy** tab.
4. In-game, open your **Party Headquarters** research tree to unlock **MVD: Shadow Economy Doctrine** and choose one of the three mutually-exclusive **Ministry Directives**.

## Overview — How the Underground Loop Works

**Shadow Economy** turns republic-wide disloyalty, unguarded logistics, and underpaid officials into an interlocking black-market simulation. Instead of abstract penalties, specific citizens living near your shops, warehouses, factories, and Customs Houses quietly skim goods into private stashes and launder them into dirty USD. As they climb five criminal tiers—from **Petty Pilferer** (`< $250`) to **Smuggler Kingpin** (`>= $15,000`)—they keep their own needs at `100%`, strip or steal long-idle trucks from unguarded depots, bribe disloyal bureaucrats to forge car registrations, pay off crooked detectives mid-investigation, and even buy their way out of Prison.

There are no "arrest" or "god-mode" buttons in the `F9` overlay: you fight the shadow economy through real republic institutions—staffing Police Stations, keeping citizen loyalty up, putting idle vehicles to work, and setting state policy through the **Party Headquarters Research Tree**.

## Features & In-Game Usage

- **5-Tier Criminal Hierarchy & Virtual Smuggling Fleet:** Citizens enter the underground network weighted by low loyalty and criminality, progressing from **Petty Pilferer** (`< $250`) to **Smuggler Kingpin** (`>= $15,000`) with salted slot-recycling protection (`nameIds` hash + `speedBits` + `lastAgeYears`). Wealthy Tier 5 Kingpins reinvest excess dirty USD into a **virtual smuggling fleet** (up to 10 trucks per Kingpin), snowballing skimming load capacity (up to `11x`, capped at `60%` of target stock) and extending operational reach (`+1,500 m` per truck) across the republic while attracting higher police exposure (`+1%` per truck) and forfeiting half the fleet on Prison conviction.
- **Spatial Skimming & Police Deterrence:** Criminals skim goods within `1,200 m` of home; staffed Police Stations and Secret Police suppress skimming by `75%+` within `600 m`. Active Tourist Hotels and `FamilyRemittances` (*Westpaket*) Western ties grant `+25%` USD laundering bonuses for Tier 3+ fences.
- **Safe Idle-Vehicle Chop-Shop:** Only vehicles parked in a Construction Office, Depot, Technical Office, or Scrapyard with no assigned line and idle for `>= 14` days are targeted—stripped for parts (`50%`, `75%`, or `100%` wear & tear) by Tier 3 fences, or stolen uncredited by Tier 4+ lieutenants.
- **Corrupt Bureaucracy & Grey-Market Cars:** Fencing chop-shop cars requires a disloyal official (`loyalty < 50%`) in City Hall, Courthouse, Police Station, or Secret Police to process forged registrations, plus an open residential parking slot. Tier 5 Kingpins import Western luxury cars at exact player USD prices, and criminals driving personal cars extend their smuggling reach (`2.5x` range) to factories and border Customs Houses.
- **Competence-Gated Police Bribery & Jailbreaks:** Disloyal officers with `>= 50%` investigation leverage extort severity-scaled USD bribes (`$200 / $750 / $2,500`) and bury cases; Prison conviction forfeits stash + `50%` black-market USD and impounds personal cars, while Tier 5 Kingpins can bribe disloyal prison guards to escape custody with a top-screen HUD alert.
- **In-Game Research Tree Ministry Directives:** Unlock **MVD: Shadow Economy Doctrine** in the Party HQ research tree, then research **Directive 0: Corrupt Tolerance**, **Directive 1: Routine Policing**, or **Directive 2: Anti-Smuggling Taskforce** (mutually exclusive—completing one automatically resets the others).

## Practical Examples

- **Example 1 — Unpoliced Industrial Zone:** An unguarded Construction Office with trucks sitting idle for 14+ days will gradually lose vehicles to chop-shop stripping or theft.
- **Example 2 — Anti-Smuggling Taskforce:** Researching **Directive 2: Anti-Smuggling Taskforce** (or selecting it in `F9`) spends `150 RUB/day` to tighten police bribery loyalty thresholds and suppress skimming by `85%` near staffed stations.

## Controls & INI Configuration

Configure all parameters in-game via **`F9` -> Shadow Economy** or edit `ShadowEconomy.ini` (stored in `%LOCALAPPDATA%\GRML\configs\shadoweconomy.ini`):
- `[General]`: `enabled`, `directive` (`0` Tolerance, `1` Routine, `2` Taskforce), `rollover_interval_days`
- `[Network]`: `initial_network_pct`, `skimming_rate_pct`, `police_coverage_radius`, `skimming_range_m`, `taskforce_daily_rub`
- `[Vehicles]`: `min_vehicle_idle_days`, `forged_paper_fee_usd`
- `[Enforcement]`: `bribe_leverage_progress_pct`, `bribe_loyalty_threshold`, `jailbreak_loyalty_threshold`, `jailbreak_cost_usd`

## Companion Mods

- **Family Remittances (`Westpaket`):** When both mods are active, Tier 3–5 fences with Western ties receive a `+25%` USD laundering bonus.
