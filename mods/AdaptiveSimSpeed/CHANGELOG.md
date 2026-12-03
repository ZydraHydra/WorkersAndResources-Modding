# Changelog

## [1.1.16]
- **WRSR Dev / Cheat Speed Yield:** Automatically detects when WRSR's built-in dev/cheat speed is scaling `C3D_TIMER` and yields cleanly without overriding it (`Dev Speed Yielded`).
- **Save / Autosave / Load Cooldown:** Hooks GRML save/load events (plus `> 150 ms` frame-stall detection) to drop simulation speed to `1.0x` for a `2.0s` cooldown during/after saving or loading.
- **Slow Down When Alt-Tabbed / Minimized:** Added configurable toggle (`slow_when_unfocused = true` in `AdaptiveSimSpeed.ini` and the `F9` `Sim Speed` tab) to drop to `1.0x` while WRSR is minimized or unfocused.
- **Asymmetric FPS Protection & Smooth Ramp-Up:** Reacts immediately to frame-time spikes (`alpha = 0.45`) and smoothly ramps speed back up after pauses, saves, or stalls.

## [1.0.0]
- Initial **Early Alpha** release of `AdaptiveSimSpeed`: hardware-adaptive fast-forward (`3x`–`15x`) via the unified `F9` (`WRSR Tweaks [F9]` -> `Sim Speed`) overlay.
- Hooks `PreSimUpdate` and scales `C3D_TIMER` simulation speed dynamically within unused frame budget `(1000 / target_min_fps) - render_reserve_ms` using EMA-smoothed `QueryPerformanceCounter` measurements.
- Includes `Only Boost >> (Fast-Forward)` toggle, quick presets (`Vanilla 3x`, `Balanced 6x`, `Turbo 10x`, `Uncapped 15x`), live telemetry, and `AdaptiveSimSpeed.ini` persistence.
