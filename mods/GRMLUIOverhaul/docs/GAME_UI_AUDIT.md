# Game UI Asset Audit — Workers & Resources: Soviet Republic

**Game Path:** `E:\Program Files (x86)\Steam\steamapps\common\SovietRepublic\media_soviet\`
**Audit Date:** 2026-11-28
**Target Mod:** `GRMLUIOverhaul` (Layer 1: GRML VFS asset overrides)

---

## Asset Inventory by Category

### 1. GUI Widget Textures (`gui/default/`)

| File | Format | Dimensions | Channels | Role | Layer 1 Override |
|------|--------|------------|----------|------|------------------|
| `button.dds` | DDS (BC3) | 256×128 | RGBA | Button frame atlas (9-slice) | ✅ Full |
| `checkbox_off.dds` | DDS (BC3) | 32×32 | RGBA | Checkbox unchecked | ✅ Full |
| `checkbox_on.dds` | DDS (BC3) | 32×32 | RGBA | Checkbox checked | ✅ Full |
| `comboarrow.dds` | DDS (BC3) | 32×32 | RGBA | Combobox dropdown arrow | ✅ Full |
| `combocontrol.dds` | DDS (BC3) | 32×32 | RGBA | Combobox control frame | ✅ Full |
| `combodrop.dds` | DDS (BC3) | 256×128 | RGBA | Combobox dropdown panel | ✅ Full |
| `combopoint.dds` | DDS (BC3) | 32×32 | RGBA | Combobox selector highlight | ✅ Full |
| `comboslider.dds` | DDS (BC3) | 32×32 | RGBA | Combobox scrollbar track | ✅ Full |
| `radiobutton_off.dds` | DDS (BC3) | 32×32 | RGBA | Radio button unselected | ✅ Full |
| `radiobutton_on.dds` | DDS (BC3) | 32×32 | RGBA | Radio button selected | ✅ Full |
| `slider.dds` | DDS (BC3) | 128×32 | RGBA | Slider track (horizontal) | ✅ Full |
| `sliderpoint.dds` | DDS (BC3) | 32×32 | RGBA | Slider grab/handle | ✅ Full |
| `textbox.dds` | DDS (BC3) | 256×128 | RGBA | Text input field frame | ✅ Full |
| `white.dds` | DDS (BC1) | 16×16 | RGBA | Solid white (selector tint) | ✅ Full |

> All 14 widget textures are shipped. No mipmaps (the vanilla files have none either).

**Config:** `gui/default.ini` — Defines widget sizes, fonts, texture mappings, color multipliers (ARGB hex).

---

### 2. Main Menu Assets (`menu/`) — **deferred (vanilla for now)**

| File | Format | Dimensions | Role | Layer 1 Override |
|------|--------|------------|------|------------------|
| `background.png` | PNG | 2424×1664 | Main menu background | ⏸ Deferred |
| `background2.png` | PNG | 2424×1664 | Alt background | ⏸ Deferred |
| `background3.png` | PNG | 2424×1664 | Alt background | ⏸ Deferred |
| `bottommenu_area.png` | PNG | 512×512 | Bottom menu bar | ⏸ Deferred |
| `devlogo.png` | PNG | 1000×500 | Developer logo | ⏸ Deferred |
| `hint_window.png` | PNG | 1024×128 | Hint/tooltip window | ⏸ Deferred |
| `loading_star.png` | PNG | 256×256 | Loading animation | ⏸ Deferred |
| `loading_star_demo.png` | PNG | 256×256 | Demo loading | ⏸ Deferred |
| `loading_wheel.png` | PNG | 256×256 | Loading spinner | ⏸ Deferred |
| `logo.png` | PNG | 1500×500 | Game logo | ⏸ Deferred |
| `logo_demo.png` | PNG | 1500×500 | Demo logo | ⏸ Deferred |
| `photo_window.png` | PNG | 940×680 | Photo viewer frame | ⏸ Deferred |
| `publogo.png` | PNG | 1024×1024 | Publisher logo | ⏸ Deferred |
| `strip.png` | PNG | 650×700 | Vertical strip | ⏸ Deferred |
| `strip_wide.png` | PNG | 1200×700 | Wide strip | ⏸ Deferred |
| `photos/` | PNG | Various | Menu photo gallery | ⏸ Deferred |

> **Crash note:** these are PNGs, so a wrong-sized replacement is loaded and used directly. The early generator emitted hardcoded sizes (1920×1080 backgrounds, 1920×100 strips, 800×400 logos) that did not match vanilla and crashed the renderer. The category stays disabled until each generator reads its source dimensions.

---

### 3. Control Hint Images (`controlimages/`) — **deferred (vanilla for now)**

Real contents: 8 keyboard images, 5 mouse buttons + 5 mouse gestures, 26 XInput images, 30 joystick images, plus `config_images.ini`.

**Config:** `config_images.ini` — Maps `C3D_KEY_*` / `C3D_MOUSE_*` / `C3D_GAMEPAD_*` / `C3D_JOYSTICK_*` functions to images with scale, text overlay, offsets, colors.

---

### 4. Bitmap Fonts (`fontsbitmap/data/`) — **deferred (vanilla for now)**

The game uses **binary BMFont** files (`BMF` header, block-based) with **DDS page atlases**, not text `.fnt` + PNG:

| Font Face | Files | Format | Role | Layer 1 Override |
|-----------|-------|--------|------|------------------|
| Arial | `arial.fnt` + `arial_0..3.dds` | Binary BMFont + DXT5 | Default UI font | ⏸ Deferred |
| Square | `square.fnt` + `square_0..1.dds` | Binary BMFont + DXT5 | Titles/headers | ⏸ Deferred |
| Buran | `buran.fnt` + `buran_0.dds` | Binary BMFont + DXT5 | Soviet-style headers | ⏸ Deferred |
| Sans | `sans.fnt` + `sans_0..2.dds` | Binary BMFont + DXT5 | Clean UI | ⏸ Deferred |
| Courier | `courier.fnt` + `courier_0..2.dds` | Binary BMFont + DXT5 | Monospace/debug | ⏸ Deferred |

> **Crash note:** replacing a `.fnt` with a text-format BMFont file crashes the renderer (`0xC0000005` in `C3DDLL64.dll`) because the binary parser trusts the block headers. Font support needs a binary writer with matching page names and atlas dimensions.

**Config:** `font_config.ini` (+ `_ch`, `_jp`, `_kr` variants) — Face, size, bold, italic, outline, binary `.fnt` path, `y_adj`.

---

### 5. Root Config Files (`media_soviet/`)

| File | Format | Role | Layer 1 Override |
|------|--------|------|------------------|
| `config.ini` | INI | Runtime config (resolution, graphics, etc.) | ⚠️ Partial — only UI-relevant sections |
| `config_default.ini` | INI | Default config template | ⚠️ Reference only |
| `sovietControls.ini` | INI | Control bindings | ⚠️ Not visual |
| `world3.ini` | INI | World settings | ⚠️ Not visual |

---

## Layer Classification

| Layer | Mechanism | Assets Covered |
|-------|-----------|----------------|
| **Layer 1 (VFS — Always Safe)** | GRML launcher built-in VFS reads `grml_vfs.ini` → mounts `media_overrides/GRMLUIOverhaul/media_soviet/...` → overrides `CreateFile*` for `media_soviet\...` | Widget textures (`.dds`); menu PNGs, control hint PNGs and fonts are possible but currently deferred |
| **Layer 2 (Runtime Hooks — Optional)** | Pattern-scan + MinHook via GRML `GrmlHookApi` / `GrmlWrsrApi` for hardcoded colors/tints in game code | *Only if audit finds hardcoded UI colors not controllable via texture/INI* (e.g., panel fill colors drawn via DirectX primitives, selection highlight colors, default text colors in non-texture UI) |

**Current Assessment:** Game UI appears **entirely texture/INI-driven** for widgets. No evidence yet of hardcoded panel fills or text colors requiring Layer 2. Proceed with Layer 1 only; add Layer 2 only if runtime testing reveals gaps.

---

## VFS Output Structure (Mod Package)

```
GRMLUIOverhaul/
├── GRMLUIOverhaul.grml.json          # Manifest (declares VFS override pack)
├── VERSION                           # "1.0"
├── game_versions.json                # Workshop IDs + game versions
├── README.md                         # Documentation
├── CHANGELOG.md                      # Version history
├── steamcmd/
│   ├── preview.json                  # Preview spec
│   ├── workshop_sections.json        # Workshop description
│   └── workshopconfig.ini            # SteamCMD config
├── tools/
│   ├── build_skin.py                 # Procedural generator
│   ├── dds_writer.py                 # Pure-Python BC1/BC3 DDS encoder
│   ├── validate_pack.py              # Name/size/format validation
│   └── deploy_test.ps1               # Local test deploy
└── media_overrides/                  # GRML VFS source (generated)
    └── GRMLUIOverhaul/
        └── media_soviet/
            └── gui/
                └── default/            # 14 DDS widgets (see table above)
```

Deferred categories (`menu/`, `controlimages/`, `fontsbitmap/`) are defined in
`docs/skin_manifest.json` with `"enabled": false` and produce no output.

---

## Generator Requirements (`tools/build_skin.py`)

1. **Input:**
   - `theme_tokens.json` (colors, metrics, typography)
   - `assets/skin_manifest.json` (maps each source asset → generator params)
   - Source game assets (read-only, for dimension/format inspection)

2. **Output:**
   - All files under `media_overrides/GRMLUIOverhaul/media_soviet/...`
   - `dist/preview_sheet.png` (contact sheet: every widget in all states)

3. **Key Operations:**
   - DDS: pure-Python BC1/BC3 encoder (`tools/dds_writer.py`), no texconv/DirectXTex dependency
   - PNG: Pillow (PIL) for lossless regeneration, sRGB
   - Font atlases: not implemented — needs a binary BMFont writer and `.dds` page atlases
   - INI: Template substitution (texture paths, colors in ARGB hex)

4. **Presets:** `grml_dark` (default), `grml_high_contrast` (WCAG AA), `grml_sepia` (optional)

5. **Source-driven sizing:** every generator reads its asset's pixel size from the vanilla file and skips the item when the source is missing. Categories are toggled with `"enabled": true|false` in `skin_manifest.json`.

---

## Visual Verification Checklist (Post-Generation)

| Category | Elements to Verify |
|----------|-------------------|
| **Widgets** | Button (normal/hover/active/disabled), Checkbox (on/off), Radio, Slider (track+grab), Textbox, Combobox (closed/open/dropdown) |
| **Menu** | ⏸ Deferred — stays vanilla in 1.0.0 |
| **Control Hints** | ⏸ Deferred — stays vanilla in 1.0.0 |
| **Fonts** | ⏸ Deferred — stays vanilla in 1.0.0 |
| **States** | Focus rings (gold), disabled opacity, hover transitions |
| **Resolutions** | 1080p, 1440p, 4K (DPI scaling) |

---

## Notes & Open Questions

1. **DDS Format Verification:** Done — all widgets are DXT5 except `white.dds` (DXT1); none have mipmaps. The generator writes byte-identical DDS headers to the vanilla files.
2. **UV Atlas Layout:** `button.dds` (256×128) is sampled as a 9-slice grid; the generated frame is drawn once over the whole texture to avoid seams.
3. **Font Atlas Regeneration:** `.fnt` files are **binary** BMFont (not text) and reference `_0..N.dds` pages. A text `.fnt` crashes the game; deferred until a binary writer exists.
4. **Localized Font Configs:** `font_config_ch/jp/kr.ini` must stay vanilla until the font pipeline exists.
5. **GRML VFS Registration:** The pack is indexed from `<GameDir>\media_overrides\<PackName>\media_soviet`; `local:GRMLUIOverhaul` must be enabled in `grml_vfs.ini`.