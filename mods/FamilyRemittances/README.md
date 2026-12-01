# Westpaket (`FamilyRemittances`)

Native x64 C++20 GRML plugin for **Workers & Resources: Soviet Republic** (`SOVIET64.exe` `1.2.0.9`) modeling Cold War East German (*DDR*) *Westpaket* family parcels and *Intershop* / *Genex* hard-currency (*Valuta*) remittances.

> **Alpha Status:** Under active development; back up saves before testing new releases.

> **Important:** Requires **Glorious Republic Mod Loader (GRML) v2+** with `in_game_flag`, `sim_step`, `player_treasury`, `person_vector`, and `game_date_day` in `grml_offsets.ini`.

## Quick Start (For Players New to Mod Loaders)

1. Install **Glorious Republic Mod Loader (GRML)**.
2. Place `FamilyRemittances.dll`, `FamilyRemittances.grml.json`, and `FamilyRemittances.ini` in your GRML `plugins/` folder.
3. Launch the game and press **F9** to open GRML Mod Settings -> **Westpaket**.

## Features & In-Game Usage

- **Western Family Ties:** Assigns `has_western_ties` to citizens (`15%` initial default, `75%` generational retention for household members) in an external sidecar (`<save_folder>/westpaket.bin`), leaving vanilla `.sav` files untouched.
- **Monthly Remittance Rollover:** Executes once per in-game month with zero per-tick overhead:
  - Relieves `food`, `meat`, `clothes`, and `eletronics` demand buffers.
  - Credits Republic USD treasury (`$4.50` / tied household / month default).
  - Applies `+2.0%` happiness, `+0.5%` health, and `-0.8%` loyalty drift (with escape-risk pressure below `45%` happiness).
- **Customs Policy Regimes (F9 Overlay):**
  - **Mode 0 — Open Intershop:** `100%` delivery, `1.25x` USD skim, `1.25x` loyalty decay.
  - **Mode 1 — Standard Monitoring (Default):** `100%` delivery, `1.0x` USD skim, `1.0x` loyalty decay.
  - **Mode 2 — Strict Customs Confiscation:** Seizes `40%` of parcels (`0` USD, `-4.0%` happiness, `0` loyalty decay) and deposits seized `clothes` & `eletronics` into the first Customs House stockpile.

## Controls & INI Configuration

Settings are stored in `FamilyRemittances.ini` (`[Westpaket]` section) and can be adjusted live and saved from the **F9 -> Westpaket** tab.
