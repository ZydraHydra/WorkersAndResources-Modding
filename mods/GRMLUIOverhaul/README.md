# GRML UI Overhaul

> **Alpha Status:** This mod is in **early Alpha**. It has been tested on WRSR `1.2.0.9` and `1.2.0.8` with GRML. Visual regressions on other game versions or mod combinations are possible. **Back up your saves before testing** and report issues on [GitHub](https://github.com/ZydraHydra/WorkersAndResources-Modding/issues).

> **Important:** This mod **requires Glorious Republic Mod Loader (GRML)** for asset overrides. It is a **pure content pack** — no DLL, no runtime code, no F9 tab. The GRML Launcher's built-in VFS mounts the overrides at startup.

Complete GRML-themed UI reskin for **Workers & Resources: Soviet Republic** (`SOVIET64.exe`). Replaces all widget textures, main menu backgrounds, control hint images, and bitmap fonts with the **Glorious Republic Mod Loader's dark-gold industrial aesthetic** — unifying the launcher, F9 overlay, and in-game UI into one visual language.

**Zero runtime hooks. Zero DLL.** Pure GRML Launcher VFS asset overrides. No `CreateFileW` hooks, no memory patching, no AOB scanning, no offset dependencies. Safe across game updates — regenerate with `build_skin.py` if vanilla UI layout changes.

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
6. Launch the game — the UI is now reskinned.

### Not Supported: TesmioLoader / RML / Manual

This mod **only works with GRML** because it relies on GRML's launcher VFS override system. Other loaders do not provide a VFS mechanism for asset overrides.

---

## What Gets Reskinned (47+ files)

| Category | Path | Files |
|----------|------|-------|
| **Widget Frames** | `gui/default/` | Button (9-slice, 4 states), Checkbox, Radio, Slider, Textbox, Combobox (control, arrow, dropdown, slider, selector), white.dds |
| **Main Menu** | `menu/` | 3 backgrounds, logo, dev logo, loading star/wheel, hint window, photo frame, horizontal strips |
| **Control Hints** | `controlimages/` | Keyboard (8 key sizes), Mouse (5 buttons/gestures), XInput Gamepad (face, dpad, shoulders, triggers, sticks, start/back), Joystick (POV, sliders, rotate) |
| **Bitmap Fonts** | `fontsbitmap/data/` | Arial (64pt), Square (128pt), Buran (103pt), Sans (115pt), Courier (64pt) — regenerated with GRML gold accents |
| **Font Config** | `fontsbitmap/` | font_config.ini (+ ch/jp/kr variants) |

---

## Visual Comparison

| Element | Vanilla | GRML Overhaul |
|---------|---------|---------------|
| Button | Blue-gray, flat | Dark panel (`#21252c`), gold hover (`#d4a853`), gold active |
| Checkbox | Generic | Dark box, gold checkmark, gold border when checked |
| Slider | Blue track | Dark track (`#0f1114`), gold grab (`#d4a853`) |
| Main Menu | Brown Soviet | Dark (`#131518`), gold corner accents, industrial grid |
| Loading Wheel | Red star | Gold wheel (`#d4a853`), dark segments |
| Font (Arial) | White | `#ece7dc` warm off-white, gold highlight glyphs |

---

## Generating Variants

The mod includes a procedural generator (`tools/build_skin.py`) that builds all assets from `theme_tokens.json` + `skin_manifest.json`.

```powershell
# From repo root
python mods/GRMLUIOverhaul/tools/build_skin.py                    # Default: grml_dark
python mods/GRMLUIOverhaul/tools/build_skin.py --preset grml_high_contrast  # WCAG AA variant
```

Output: `mods/GRMLUIOverhaul/media_overrides/GRMLUIOverhaul/media_soviet/...`

Then enable the pack in GRML Launcher → VFS Overrides and relaunch.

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

1. Update `skin_manifest.json` with new source dimensions/format
2. Run `build_skin.py` (both presets if desired)
3. Re-enable the pack in GRML Launcher and relaunch

No DLL rebuild needed — there is no DLL.

---

## Architecture

```
GRMLUIOverhaul/ (Workshop item)
├── GRMLUIOverhaul.grml.json     # Declares VFS override pack
├── media_overrides/             # Generated assets (gitignored, built via build_skin.py)
│   └── GRMLUIOverhaul/
│       └── media_soviet/
│           ├── gui/default/          # .dds textures + default.ini
│           ├── menu/                 # .png backgrounds
│           ├── controlimages/        # .png + config_images.ini
│           └── fontsbitmap/          # .fnt + .png + font_config.ini
└── tools/build_skin.py           # Procedural generator
```

**How it works:** GRML Launcher reads `grml_vfs.ini`, mounts `media_overrides/GRMLUIOverhaul/` as a VFS layer over `media_soviet/` at process startup — before the game loads any UI assets. Zero runtime code involved.

---

## Credits

- **GRML Theme** — Glorious Republic Mod Loader (ZydraHydra)
- **Asset Pipeline** — Procedural generation via `build_skin.py` (Pillow + NumPy + texconv)
- **Font Rendering** — BMFont format via freetype-py
- **VFS** — GRML Launcher built-in `grml::vfs_redirect`

---

## License

MIT — See [LICENSE](../LICENSE) in repository root.