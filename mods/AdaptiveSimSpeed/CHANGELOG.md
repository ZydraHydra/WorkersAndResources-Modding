# Changelog

## [1.0.13]
- **GRML Declarative UI & Metadata:** Added `AdaptiveSimSpeed.ui.yaml` for live settings in both the GRML Launcher and in-game `F9` hub, refreshed the 700x700 GRML propaganda poster preview icon, and updated Workshop metadata to list GRML (`3846999477`) as a required item.

## [1.0.10]
- **Shared `F9` Overlay Update:** Updated `WRSR Tweaks [F9]` overlay hub to hide in-game tweak tabs on the Main Menu until a republic is loaded and support collapsible/live-telemetry ABI extensions (for `MediaRedirector`).

## [1.0.0]
- Initial **Early Alpha** release of `AdaptiveSimSpeed`: hardware-adaptive fast-forward (`3x`–`15x`) via the unified `F9` (`WRSR Tweaks [F9]` -> `Sim Speed`) overlay.
- Hooks `PreSimUpdate` and scales `C3D_TIMER` simulation speed dynamically within unused frame budget `(1000 / target_min_fps) - render_reserve_ms` using EMA-smoothed `QueryPerformanceCounter` measurements.
- Includes `Only Boost >> (Fast-Forward)` toggle, quick presets (`Vanilla 3x`, `Balanced 6x`, `Turbo 10x`, `Uncapped 15x`), live telemetry, and `AdaptiveSimSpeed.ini` persistence.
