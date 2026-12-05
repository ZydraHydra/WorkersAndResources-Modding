# Changelog

## [1.0.3]
- **Invariant-Safe Redesign (save-safety):** `Building->activeApronMover` (`+0xBB0`) is now only ever written to a genuine in-flight apron mover (never an arbitrary set member) and is cleared only when no in-flight vehicle remains, so the serialized save stays engine-consistent. Fixes the "trucks/buses don't leave, queue persists into the save" and "loaders stop moving cargo" reports.
- **Both-Sides Hole Closed:** The same-direction gate is now authoritative and no longer leaks when `activeApronMover == nullptr`; entry and exit can never be admitted simultaneously in `mode = 1`.
- **Lock-Free Hot Path:** Replaced the `std::unordered_map` + `std::mutex` (which violated `docs/HOOKING_AND_PERFORMANCE_RULES.md`) with a fixed-capacity atomic slot table — zero heap allocation and no locking inside `RoadVehicleTick`.
- **Unstuck Watchdog:** New off-hot-path thread that releases stuck entering vehicles (Stage 1) and, when enabled and a cargo offset is known, force-reverses empty vehicles via an engine-equivalent exit transition (Stage 2). Also repairs stale `activeApronMover` pins left by older builds.
- **New Config / UI:** `enable_watchdog`, `stuck_enter_seconds`, `stuck_reverse_seconds`, `enable_force_reverse`, `watchdog_interval_ms` (INI + F9 tab + `SmartBayAccess.ui.yaml`).
- **New Offsets:** `bld_bay_occupied_off` (`0xB90`) and `veh_cargo_off` (`0x0` = unknown, force-reverse disabled) in `config/offsets.ini`.

## [1.0.2]
- **Shared `F9` Overlay Update:** Updated `WRSR Tweaks [F9]` overlay hub to hide in-game tweak tabs on the Main Menu until a republic is loaded and support collapsible/live-telemetry ABI extensions (for `MediaRedirector`).

## [1.0.1]

- **Steam Workshop Display Title:** Updated the Steam Workshop listing title to **WRSR Tweaks: Multi-Bay Station Entry (No Queues)** (internal DLL/INI/RML names unchanged).

## [1.0.0]

- Initial release of **SmartBayAccess** (`SmartBayAccess.dll`) with unified `F9` **Bay Access** tab.
- Supports both station/depot bay vectors (`Building + 0xB78`) and Customs House / parking bay vectors (`Building + 0xA40`).
- Includes `Vanilla` (`mode = 0`), `Same-Direction Batching` (`mode = 1`, default), and `Unrestricted` (`mode = 2`) presets with live diagnostics and `SmartBayAccess.ini` persistence.
