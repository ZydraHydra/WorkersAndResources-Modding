# SmartBayAccess

Native x64 C++ plugin for **Workers & Resources: Soviet Republic** (`SOVIET64.exe`) that eliminates single-vehicle courtyard bottlenecks at multi-bay road buildings (cargo stations, depots, Customs Houses, bus platforms) via the unified `F9` overlay.

- **Steam Workshop:** [SmartBayAccess (ID `3846054095`)](https://steamcommunity.com/sharedfiles/filedetails/?id=3846054095)
- **GitHub Releases:** [WorkersAndResources-Modding Releases](https://github.com/ZydraHydra/WorkersAndResources-Modding/releases)

## Demo

- **Video Demo:** [YouTube — SmartBayAccess Mod Demo](https://youtu.be/1YjFUKZOkso)

![SmartBayAccess Demo](media/smartbayaccess_demo.gif)

## Features

- **Multi-Bay Road Buildings Only:** Automatically passes through for 1-bay buildings and all rail/train traffic.
- **Same-Direction Batching (`mode = 1`, Default):** Allows multiple vehicles to enter simultaneously while none are exiting (and exit simultaneously while none are entering), preventing nose-to-nose deadlocks on dead-end stations. The direction gate is authoritative, so entry and exit can never be open at the same time.
- **Unrestricted Bay Entry (`mode = 2`):** Allows simultaneous entry and exit whenever a free physical bay exists for maximum throughput at busy Customs Houses.
- **Vanilla (`mode = 0`):** Restores vanilla single-mover apron lock behavior.
- **Consistent Single-Mover Invariant:** The engine's `Building->activeApronMover` lock is only ever written to a genuine in-flight apron mover (never an arbitrary vehicle) and is cleared only when no in-flight vehicle remains, so the serialized save state stays engine-consistent.
- **Save-Safe Tracking:** Uses lock-free external idempotent tracking (fixed atomic slot table) flushed on save load/unload (`header.bin`) and never writes per-bay slot reservations itself.
- **Unstuck Watchdog (off the simulation hot path):** Detects vehicles stuck on the apron and, after configurable thresholds, releases them from tracking (Stage 1) and — optionally — force-reverses empty vehicles via an engine-equivalent exit transition (Stage 2). Also repairs stale `activeApronMover` pins left by older builds.

> **Note:** Saves already corrupted by earlier 1.0.x builds (stuck reservations / dangling mover pins) are repaired best-effort by the watchdog on load; a badly affected building may still need to be demolished/rebuilt in-game.

## Controls & INI Configuration

Press `F9` in-game → **Bay Access** tab. `SmartBayAccess.ini`:

```ini
[SmartBayAccess]
mode = 1                     ; 0 = Vanilla, 1 = Same-Direction, 2 = Unrestricted
enable_watchdog = 1          ; off-hot-path unstuck recovery
stuck_enter_seconds = 8      ; release a vehicle stuck entering after N s
stuck_reverse_seconds = 20   ; force-reverse an empty stuck vehicle after N s
enable_force_reverse = 0     ; requires veh_cargo_off in offsets.ini
watchdog_interval_ms = 1000  ; watchdog poll interval (min 100)
```

`enable_force_reverse` needs a verified `veh_cargo_off` in `config/offsets.ini` (currently `0x0` = unknown, so only the release stage runs).