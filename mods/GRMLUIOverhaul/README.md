# GRML UI Overhaul

> **Alpha Status:** This mod is in **early Alpha**. It has been tested on WRSR `1.2.0.9` and `1.2.0.8` with GRML. Visual regressions on other game versions or mod combinations are possible. **Back up your saves before testing** and report issues on [GitHub](https://github.com/ZydraHydra/WorkersAndResources-Modding/issues).

> **Important:** This mod **requires Glorious Republic Mod Loader (GRML)** for asset overrides. It is a **pure content pack** — no DLL, no runtime code, no F9 tab. The GRML Launcher's built-in VFS mounts the overrides at startup.

Reskins the in-game UI widgets of **Workers & Resources: Soviet Republic** (`SOVIET64.exe`) with the **Glorious Republic Mod Loader's dark-gold industrial aesthetic** — the same palette used by the GRML launcher and F9 overlay.

The **main menu, loading screens, control hints and bitmap fonts are intentionally left vanilla** in this release. They are generated only when their source asset exists and their format is fully understood; replacing a game font with an incompatible `.fnt` crashes the renderer, so fonts stay off until the binary BMFont pipeline is implemented.

**Zero runtime hooks. Zero DLL.** Pure GRML Launcher VFS asset overrides. No `CreateFileW` hooks, no memory patching, no AOB scanning, no offset dependencies. Safe across game updates — regenerate with `build_skin.py` when vanilla UI layout changes.

[![Steam Workshop](https://img.shields.io/badge/Steam_Workshop-GRML_UI_Overhaul-orange?logo=steam)](https://steamcommunity.com/sharedfiles/filedetails/?id=XXXXXXXXXX)
[![GRML](https://img.shields.io/badge/GRML-Required-gold?logo=github)](https://github.com/ZydraHydra/GloriousRepublicModLoader)

---

## Quick Start

### Required: Glorious Republic Mod Loader (GRML)

1. **Subscribe** to this mod (**GRML UI Overhaul**) on Steam Workshop.
2. **Subscribe** to [Glorious Republic Mod Loader (GRML)](https://steamcommunity.com/sharedfiles/filedetails/?id=3846999477) (Workshop ID `3846999477`).
3. Open **GloriousRepublicModLoader.exe** from your Workshop folder:
   ```
   <SteamLibrary>\steamapps\workshop\content\784150\3846999477\GloriousRepublicModLoader.exe
   ```
   (Tip: create a Desktop shortcut or add as Non-Steam Game in Steam.)
4. In the GRML Launcher, go to the **VFS Overrides** tab.
5. Find **GRML UI Overhaul** in the pack list, tick **Enabled**, and click **Launch**.
6. Launch the game — the in-game widgets are now reskinned.

### Not Supported: TesmioLoader / RML / Manual

This mod **only works with GRML** because it relies on GRML's launcher VFS override system. Other loaders do not provide a VFS mechanism for asset overrides.

---

## What Gets Reskinned (14 files)

| Category | Path | Files |
|----------|------|-------|
| **Widget Frames** | `gui/default/` | `button.dds` (9-slice), `checkbox_off/on.dds`, `radiobutton_off/on.dds`, `slider.dds`, `sliderpoint.dds`, `textbox.dds`, `combodrop.dds`, `combocontrol.dds`, `comboarrow.dds`, `comboslider.dds`, `combopoint.dds`, `white.dds` |

Every replacement keeps the **exact vanilla filename, pixel dimensions and DDS format** (DXT5, `white.dds` DXT1) so the engine's GUI loader accepts it without any code changes. Files whose source asset is missing are skipped rather than guessed.

---

## Visual Comparison

| Element | Vanilla | GRML Overhaul |
|---------|---------|---------------|
| Button | Blue-gray, flat | Dark panel (`#21252c`), gold hover (`#d4a853`), gold active |
| Checkbox | Generic | Dark box, gold checkmark, gold border when checked |
| Radio | Generic | Dark ring, gold dot |
| Slider | Blue track | Dark track (`#0f1114`), gold grab (`#d4a853`) |
| Textbox | Blue frame | Dark field, gold border on focus |
| Combobox | Blue frame | Dark frame, gold selector |

---

## Local Testing (from source)

The pack is generated, not hand-painted. GRML reads local packs from **the game folder**, not the launcher folder:

```
<GameDir>\media_overrides\<PackName>\media_soviet\...
```

Build, validate and deploy in one go:

```powershell
# From repo root
python mods/GRMLUIOverhaul/tools/build_skin.py --preview
python mods/GRMLUIOverhaul/tools/validate_pack.py
powershell -ExecutionPolicy Bypass -File mods/GRMLUIOverhaul/tools/deploy_test.ps1
```

`deploy_test.ps1` resolves `game_path` from GRML's own `grml.ini`, mirrors the pack into
`<GameDir>\media_overrides\GRMLUIOverhaul\`, and enables `local:GRMLUIOverhaul` in
`%LOCALAPPDATA%\GRML\grml_vfs.ini`. It never touches Steam Workshop content.

For rapid iteration, point the pack folder at the repo with a directory junction instead of copying:

```powershell
# Run as Administrator, once
New-Item -ItemType Junction `
  -Path "<GameDir>\media_overrides\GRMLUIOverhaul" `
  -Target "E:\____PROJECTS\WorkersAndResources-Modding\mods\GRMLUIOverhaul\media_overrides\GRMLUIOverhaul"
```

Then re-run `build_skin.py` and relaunch — no copy step.

---

## Generating Variants

The mod includes a procedural generator (`tools/build_skin.py`) that builds assets from `theme_tokens.json` + `skin_manifest.json`, reading dimensions and formats from the actual game files.

```powershell
# From repo root
python mods/GRMLUIOverhaul/tools/build_skin.py                              # Default: grml_dark
python mods/GRMLUIOverhaul/tools/build_skin.py --preset grml_high_contrast  # WCAG AA variant
```

Output: `mods/GRMLUIOverhaul/media_overrides/GRMLUIOverhaul/media_soviet/...`

The generator writes DXT1/DXT5 `.dds` files directly (pure Python BC1/BC3 encoder in
`tools/dds_writer.py`), so **no texconv or other external tool is required**.

Categories can be switched on or off in `docs/skin_manifest.json` via `"enabled": true|false`.
`menu`, `controlimages`, `fonts` and `font_configs` are currently disabled.

---

## Companion Mods (GRML Ecosystem)

| Mod | Workshop | Description |
|-----|----------|-------------|
| [Glorious Republic Mod Loader](https://steamcommunity.com/sharedfiles/filedetails/?id=3846999477) | 3846999477 | **Required** for VFS overrides; unified F9 hub, OTA offsets, save backups |
| [MediaRedirector](https://steamcommunity.com/sharedfiles/filedetails/?id=3846470422) | 3846470422 | Advanced VFS with priority ordering & conflict detection (stacks with this mod) |
| [AdaptiveSimSpeed](https://steamcommunity.com/sharedfiles/filedetails/?id=3846322975) | 3846322975 | Hardware-adaptive fast-forward (up to 15x) via F9 |
| [SmartBayAccess](https://steamcommunity.com/sharedfiles/filedetails/?id=3846054095) | 3846054095 | Eliminate multi-bay courtyard bottlenecks via F9 |
| [CustomsSpeedControl](https://steamcommunity.com/sharedfiles/filedetails/?id=3845944617) | 3845944617 | Scale Customs House cargo speeds live via F9 |
| [CODispatchControl](https://steamcommunity.com/sharedfiles/filedetails/?id=3846041311) | 3846041311 | Match CO truck/bus sizes to site demand via F9 |
| [SmartDOBatching](https://steamcommunity.com/sharedfiles/filedetails/?id=3845998630) | 3845998630 | Minimum fill threshold for Distribution Offices via F9 |
| [TechServiceControl](https://steamcommunity.com/sharedfiles/filedetails/?id=3846052185) | 3846052185 | Customize snowplow/garbage/sewage/water dispatch via F9 |
| [TradePriceLimits](https://steamcommunity.com/sharedfiles/filedetails/?id=3845533384) | 3845533384 | Per-resource Max Buy / Min Sell price thresholds via F8 |

---

## Regenerating Assets After Game Updates

If a WRSR patch changes UI layout (new widget, renamed texture, different atlas):

1. Update `docs/skin_manifest.json` if a source file was renamed or added.
2. Run `build_skin.py` (both presets if desired). Items whose source asset is missing are skipped.
3. Run `validate_pack.py` — it fails if a generated file has the wrong name, size or DDS format.
4. Deploy with `deploy_test.ps1` (or your junction) and relaunch.

No DLL rebuild needed — there is no DLL.

---

## Architecture

```
GRMLUIOverhaul/ (Workshop item)
├── GRMLUIOverhaul.grml.json     # Declares the VFS override pack
├── media_overrides/             # Generated assets (built via build_skin.py)
│   └── GRMLUIOverhaul/
│       └── media_soviet/
│           └── gui/default/     # 14 .dds widget textures
├── tools/
│   ├── build_skin.py            # Procedural generator
│   ├── dds_writer.py            # Pure-Python BC1/BC3 DDS encoder
│   ├── validate_pack.py         # Name/size/format check against the game files
│   └── deploy_test.ps1          # Local test deploy into <GameDir>\media_overrides
└── docs/                        # Theme tokens, manifest, design notes
```

**How it works:** GRML indexes `<GameDir>\media_overrides\<PackName>\media_soviet\` as a VFS layer over the game's `media_soviet` folder at process startup — before the game loads any UI assets. Zero runtime code involved.

---

## Credits

- **GRML Theme** — Glorious Republic Mod Loader (ZydraHydra)
- **Asset Pipeline** — Procedural generation via `build_skin.py` (Pillow + NumPy)
- **DDS Encoding** — `dds_writer.py` (BC1/BC3, no external tools)
- **VFS** — GRML's built-in media VFS (`vfs_index` / redirect)

---

## License

MIT — See [LICENSE](../LICENSE) in repository root.
