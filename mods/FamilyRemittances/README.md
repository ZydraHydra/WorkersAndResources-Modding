# Westpaket (`FamilyRemittances`)

Native x64 C++20 plugin for **Workers & Resources: Soviet Republic** (`SOVIET64.exe` `1.2.0.8` / `1.2.0.9`) modeling the Cold War East German (*DDR*) dynamic of Western family parcels (*Westpakete*) and *Intershop* / *Genex* hard-currency (*Valuta*) remittances via the **`F9`** overlay (`Westpaket` tab).

> **Alpha Status:** Consider this an early **Alpha** release. It has been verified on WRSR `1.2.0.9` under GRML, and also includes standalone fallback support for RML and TesmioLoader. Back up your saves before testing and report any issues on GitHub!

> **Important:** Save-safe by design — citizen Western-ties state is stored externally in `%LOCALAPPDATA%\GRML\mod_data\familyremittances\<SaveName>\westpaket.bin` so neither uncompressed save folders nor `.zip` save archives inside `media_soviet\save\` are ever modified.

## Quick Start (For Players New to Mod Loaders)

Regular Steam Workshop mods only add buildings, maps, or vehicles. Because **Westpaket** (`FamilyRemittances`) adds an in-game `F9` UI tab and monthly simulation logic, it runs through a **Mod Loader**. Launching WRSR through Steam's normal **Play** button alone will **not** load `.dll` mods.

Both [**Glorious Republic Mod Loader (GRML)**](https://steamcommunity.com/sharedfiles/filedetails/?id=3846999477) and **TesmioLoader (`v0.4.6+`)** automatically scan your Steam Workshop folder — **no manual DLL copying needed**.

### Option A — Glorious Republic Mod Loader (GRML, Recommended)

1. Subscribe to [**Westpaket (`FamilyRemittances`)**](https://steamcommunity.com/sharedfiles/filedetails/?id=3849443768) on the Steam Workshop or download the release zip from [GitHub Releases](https://github.com/ZydraHydra/WorkersAndResources-Modding/releases).
2. Subscribe to [**Glorious Republic Mod Loader (GRML)**](https://steamcommunity.com/sharedfiles/filedetails/?id=3846999477) ([GitHub](https://github.com/ZydraHydra/GloriousRepublicModLoader)).
3. Run **`GloriousRepublicModLoader.exe`** from:
   ```text
   <Your Steam Library>\steamapps\workshop\content\784150\3846999477\GloriousRepublicModLoader.exe
   ```
   *(You can create a Desktop shortcut or add it to Steam as a Non-Steam Game.)*
4. Tick **Westpaket** (`familyremittances`) in GRML, click **Launch**, and press **`F9`** in-game!

### Option B — TesmioLoader / RML (`v0.4.6+`, Alternative)

1. Subscribe to [**Westpaket (`FamilyRemittances`)**](https://steamcommunity.com/sharedfiles/filedetails/?id=3849443768) on the Steam Workshop (or extract the release zip).
2. Download and extract [**TesmioLoader**](https://github.com/MaxLegend/TesmioLoader/releases) ([Docs](https://maxlegend.github.io/TesmioLoaderDocs/#/getting-started)) into your WRSR game directory.
3. Run **`tesmiolauncher.exe`** — tick **Westpaket**, launch the game, and press **`F9`** in-game!

*(Manual / Non-Steam installs only: copy `plugins\FamilyRemittances.dll`, `FamilyRemittances.grml.json`, `FamilyRemittances.rml.json`, and `FamilyRemittances.ini` into `<Game Dir>\plugins\`.)*

## Features & In-Game Usage

- **Western Family Ties (Citizen Cohort):**
  - Newly encountered citizens (initial population, immigrants, and births) are assigned `has_western_ties` (`15%` initial default; `75%` generational retention for children/household members in residential buildings with tied citizens).
  - Tracked in-memory using `(citizen_index << 32) | speed_mult_bits` to prevent stale-slot collisions when citizens die or emigrate.
- **Monthly Remittance Rollover (Zero Per-Tick Overhead):**
  - Checks `current_month != last_processed_month` inside `sim_step` and executes **only** on month rollover:
  - **Consumer Need Relief:** Directly satisfies a configurable percentage (`35%` default) of `food`, `meat`, `clothes`, and `eletronics` demand buffers.
  - **State Hard-Currency Skim (*Intershop* / *Genex*):** Credits USD (`$4.50` / tied citizen / month default) directly to the Republic's USD treasury and records it under **Spending by western tourists** in the in-game Economy statistics ledger.
  - **Happiness vs. Ideological Drift:** Grants `+2.0%` happiness and `+0.5%` health while applying `-0.8%` loyalty drift (with extra escape-risk pressure when happiness falls below `45%`).
- **Runtime Border Customs Regimes (`F9` -> `Westpaket`):**
  - **Mode 0 — Open *Intershop* Policy:** `100%` parcel delivery, `1.25x` USD skim, `1.25x` loyalty decay.
  - **Mode 1 — Standard Border Monitoring (Default):** `100%` parcel delivery, `1.0x` USD skim, `1.0x` loyalty decay.
  - **Mode 2 — Strict Customs Confiscation:** Seizes `40%` of parcels (`0` USD, `-4.0%` happiness penalty, `0` loyalty decay) and converts seized `clothes` & `eletronics` into **Rubles** at live world-market `sellRub` prices with a **+35% Western-to-East scarcity premium**.
- **Live Telemetry & Debug Cycle:**
  - View tied population count/%, last-month & cumulative USD harvested, delivered vs. confiscated parcels, and average loyalty delta, or click **Trigger Monthly Remittance Cycle** in-game to test immediately.

## Practical Examples

- **Early Hard-Currency Boost:** Switch to **Mode 0 (Open Intershop)** in the 1960s to maximize USD inflow (`1.25x`) and reduce consumer-goods pressure before your domestic clothing and electronics industries are online.
- **Ideological Crackdown:** Switch to **Mode 2 (Strict Confiscation)** once your republic is self-sufficient to halt loyalty erosion and divert seized Western goods to your Customs House.

## Controls & INI Configuration

| Shortcut / Control | Action |
|---|---|
| `F9` | Toggle GRML Mod Settings / `WRSR Tweaks [F9]` overlay |
| `Esc` | Close overlay |
| `Save to INI` | Persist settings to `FamilyRemittances.ini` |
| `Trigger Monthly Remittance Cycle` | Execute one remittance cycle immediately (in-game only) |

Default `FamilyRemittances.ini`:
```ini
[Westpaket]
policy_mode = 1
initial_ties_pct = 15.0
generational_retention_pct = 75.0
usd_per_household_month = 4.50
consumer_relief_pct = 35.0
loyalty_decay_pct = 0.80
happiness_bump_pct = 2.00
health_bump_pct = 0.50
escape_happiness_threshold = 45.0
confiscation_rate_pct = 40.0
confiscation_penalty_pct = 4.00
```

## Companion Mods

- [**TradePriceLimits**](https://steamcommunity.com/sharedfiles/filedetails/?id=3845533384) — Set min-sell / max-buy price limits on Distribution Office border transfers (`F8`).
- [**CustomsSpeedControl**](https://steamcommunity.com/sharedfiles/filedetails/?id=3845944617) — Scale Customs House cargo load/unload speeds (`F9`).
- [**SmartBayAccess**](https://steamcommunity.com/sharedfiles/filedetails/?id=3846054095) — Batch multi-bay road building apron entry/exit (`F9`).
- [**AdaptiveSimSpeed**](https://steamcommunity.com/sharedfiles/filedetails/?id=3846322975) — Hardware-adaptive fast-forward up to `15x` (`F9`).
