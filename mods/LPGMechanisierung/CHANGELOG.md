# Changelog

## [1.0.0]
- Initial release of **LPG-Mechanisierung** (`LPGMechanisierung.dll`).
- Periodically scans all buildings by `BuildingDescriptor::buildingType` (`BUILDINGTYPE_FIELD == 8`), covering both vanilla and modded Steam Workshop fields, and sets worker slots (`+0x0DEC`) to `0`.
- Low-overhead throttled `sim_step` scanner (configurable 1–120s interval, default 10s) with pure-SEH memory guards, zero hot-path allocations, and `F9` Mod Settings integration (GRML v2 + RML/TesmioLoader standalone fallback).
