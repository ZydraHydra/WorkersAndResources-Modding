# LPG-Mechanisierung (`LPGMechanisierung`)

A native x64 C++20 plugin for **Workers & Resources: Soviet Republic** (`SOVIET64.exe`) that enforces full agricultural mechanization across your republic by periodically scanning all fields—including Steam Workshop and modded fields—and setting their manual worker slots to `0`.

> **Alpha Status:** Verified on WRSR `1.2.0.8` and `1.2.0.9`. Back up your saves before testing on large late-game republics and report any issues on GitHub!

> **Important:** Because this is a native DLL plugin with an in-game **`F9`** overlay, it requires a Mod Loader (**Glorious Republic Mod Loader (GRML)** recommended, or RML / TesmioLoader). Subscribing on Steam Workshop alone will not load DLL plugins without a loader.

---

## Quick Start (For Players New to Mod Loaders)

1. **Recommended — Glorious Republic Mod Loader (GRML):**
   - Subscribe to **GRML** on Steam Workshop (or download from GitHub Releases) and launch the game through GRML.
   - Subscribe to [**LPG-Mechanisierung**](https://steamcommunity.com/sharedfiles/filedetails/?id=3849854694) on Steam Workshop; `LPGMechanisierung.dll` docks directly into GRML's unified **`F9`** Mod Settings overlay (`LPG-Mechanisierung` tab).
2. **Alternative — TesmioLoader / Republic Mod Loader (RML):**
   - Place `LPGMechanisierung.dll`, `LPGMechanisierung.rml.json`, and `LPGMechanisierung.ini` into your loader's `plugins/` folder.
   - Press **`F9`** in-game to open the standalone `WRSR Tweaks [F9]` window.

---

## Features & In-Game Usage

- **Matches All Fields by Type:** Checks `BuildingDescriptor::buildingType == 8` (`BUILDINGTYPE_FIELD`) across the live `buildings_vector`, so vanilla fields (`field_big`, `field_medium`, `field_small`) and all modded/Workshop fields are handled automatically without hardcoded building names.
- **Low-Resource Throttled Scanning:** Runs a lightweight timestamp check inside `sim_step` and only scans once every configurable interval (default **10 seconds**, adjustable **1–120 seconds**). Zero heap allocations and zero mutex locks on the simulation path.
- **Idempotent Writes:** Only updates fields whose worker slots are currently `> 0`, keeping memory writes minimal and tracking how many fields were newly mechanized.
- **Manual Scan & Live Telemetry:** Press **`F9`** → **LPG-Mechanisierung** to see total fields detected, fields updated this session, last scan duration, or click **Scan Now** for an immediate pass.

---

## Controls & INI Configuration

Settings are stored in `LPGMechanisierung.ini` beside the plugin DLL (or in GRML's plugin config directory):

```ini
[settings]
enabled = true
scan_on_save_load = true
scan_interval_sec = 10
```

---

## Companion Mods

- [**FamilyRemittances (Westpaket)**](https://steamcommunity.com/sharedfiles/filedetails/?id=3849443768) — Cold War GDR *Westpaket* & *Intershop* hard-currency mechanics.
- [**SmartDOBatching**](https://steamcommunity.com/sharedfiles/filedetails/?id=3845998630) — Minimum cargo fill thresholds for Distribution Offices.
- [**TechServiceControl**](https://steamcommunity.com/sharedfiles/filedetails/?id=3846052185) — Customize Technical Services dispatch thresholds via `F9`.
