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
| `slider.dds` | DDS (BC3) | 256×16 | RGBA | Slider track (horizontal) | ✅ Full |
| `sliderpoint.dds` | DDS (BC3) | 32×32 | RGBA | Slider grab/handle | ✅ Full |
| `textbox.dds` | DDS (BC3) | 256×32 | RGBA | Text input field frame | ✅ Full |
| `white.dds` | DDS (BC1) | 16×16 | RGB | Solid white (selector tint) | ✅ Full |

**Config:** `gui/default.ini` — Defines widget sizes, fonts, texture mappings, color multipliers (ARGB hex).

---

### 2. Main Menu Assets (`menu/`)

| File | Format | Dimensions | Role | Layer 1 Override |
|------|--------|------------|------|------------------|
| `background.png` | PNG | 1920×1080 | Main menu background | ✅ Full |
| `background2.png` | PNG | 1920×1080 | Alt background | ✅ Full |
| `background3.png` | PNG | 1920×1080 | Alt background | ✅ Full |
| `bottommenu_area.png` | PNG | ~800×200 | Bottom menu bar | ✅ Full |
| `devlogo.png` | PNG | ~300×100 | Developer logo | ✅ Full |
| `hint_window.png` | PNG | ~400×300 | Hint/tooltip window | ✅ Full |
| `loading_star.png` | PNG | 128×128 | Loading animation | ✅ Full |
| `loading_star_demo.png` | PNG | 128×128 | Demo loading | ✅ Full |
| `loading_wheel.png` | PNG | 256×256 | Loading spinner | ✅ Full |
| `logo.png` | PNG | ~800×400 | Game logo | ✅ Full |
| `logo_demo.png` | PNG | ~800×400 | Demo logo | ✅ Full |
| `photo_window.png` | PNG | ~600×450 | Photo viewer frame | ✅ Full |
| `publogo.png` | PNG | ~400×200 | Publisher logo | ✅ Full |
| `strip.png` | PNG | ~1920×100 | Horizontal strip | ✅ Full |
| `strip_wide.png` | PNG | ~2560×100 | Wide strip | ✅ Full |
| `photos/` | PNG | Various | Menu photo gallery | ✅ Full |

---

### 3. Control Hint Images (`controlimages/`)

| File | Format | Dimensions | Role | Layer 1 Override |
|------|--------|------------|------|------------------|
| `keyboard_small.png` | PNG | 64×64 | Key hint (standard) | ✅ Full |
| `keyboard_big.png` | PNG | 128×64 | Key hint (wide: Tab, Enter, Shift) | ✅ Full |
| `keyboard_up.png` | PNG | 64×64 | Arrow up | ✅ Full |
| `keyboard_down.png` | PNG | 64×64 | Arrow down | ✅ Full |
| `keyboard_left.png` | PNG | 64×64 | Arrow left | ✅ Full |
| `keyboard_right.png` | PNG | 64×64 | Arrow right | ✅ Full |
| `keyboard_awsd.png` | PNG | 64×64 | WASD cluster | ✅ Full |
| `keyboard_arrowkeys.png` | PNG | 64×64 | Arrow cluster | ✅ Full |
| `mouse_button.png` | PNG | 64×64 | Generic mouse button | ✅ Full |
| `mouse_button_lmb.png` | PNG | 64×64 | Left mouse button | ✅ Full |
| `mouse_button_rmb.png` | PNG | 64×64 | Right mouse button | ✅ Full |
| `mouse_button_mmb.png` | PNG | 64×64 | Middle mouse button | ✅ Full |
| `mouse_button_scroll.png` | PNG | 64×64 | Scroll wheel | ✅ Full |
| `mouse_left.png` | PNG | 128×128 | Mouse left gesture | ✅ Full |
| `mouse_right.png` | PNG | 128×128 | Mouse right gesture | ✅ Full |
| `mouse_up.png` | PNG | 128×128 | Mouse up gesture | ✅ Full |
| `mouse_down.png` | PNG | 128×128 | Mouse down gesture | ✅ Full |
| `mouse_middle.png` | PNG | 128×128 | Mouse middle gesture | ✅ Full |
| `xinput_*.png` | PNG | 64×64 / 92×92 | Gamepad buttons/sticks | ✅ Full |
| `joystick_*.png` | PNG | 64×64 / 96×128 | Joystick axes/POV | ✅ Full |

**Config:** `config_images.ini` — Maps `C3D_KEY_*` / `C3D_MOUSE_*` / `C3D_GAMEPAD_*` / `C3D_JOYSTICK_*` functions to images with scale, text overlay, offsets, colors.

---

### 4. Bitmap Fonts (`fontsbitmap/data/`)

| Font Face | Files | Size | Format | Role | Layer 1 Override |
|-----------|-------|------|--------|------|------------------|
| Arial | `arial.fnt` + `arial_0.png` | 64pt | BMFont | Default UI font | ✅ Full |
| Square | `square.fnt` + `square_0.png` | 128pt | BMFont | Titles/headers | ✅ Full |
| Buran | `buran.fnt` + `buran_0.png` | 103pt | BMFont | Soviet-style headers | ✅ Full |
| Sans | `sans.fnt` + `sans_0.png` | 115pt | BMFont | Clean UI | ✅ Full |
| Courier | `courier.fnt` + `courier_0.png` | 64pt | BMFont | Monospace/debug | ✅ Full |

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
| **Layer 1 (VFS — Always Safe)** | GRML launcher built-in VFS reads `grml_vfs.ini` → mounts `media_overrides/GRMLUIOverhaul/media_soviet/...` → overrides `CreateFile*` for `media_soviet\...` | All textures (`.dds`, `.png`), INI configs (`gui/default.ini`, `controlimages/config_images.ini`, `fontsbitmap/font_config.ini`, `font_config_ch.ini`, etc.), font atlases (`.fnt`, `.png`) |
| **Layer 2 (Runtime Hooks — Optional)** | Pattern-scan + MinHook via GRML `GrmlHookApi` / `GrmlWrsrApi` for hardcoded colors/tints in game code | *Only if audit finds hardcoded UI colors not controllable via texture/INI* (e.g., panel fill colors drawn via DirectX primitives, selection highlight colors, default text colors in non-texture UI) |

**Current Assessment:** Game UI appears **entirely texture/INI-driven** for widgets. No evidence yet of hardcoded panel fills or text colors requiring Layer 2. Proceed with Layer 1 only; add Layer 2 only if runtime testing reveals gaps.

---

## VFS Output Structure (Mod Package)

```
GRMLUIOverhaul/
├── GRMLUIOverhaul.grml.json          # Manifest (declares VFS override pack)
├── GRMLUIOverhaul.rml.json           # RML fallback
├── VERSION                           # "1.0"
├── game_versions.json                # Workshop IDs + game versions
├── README.md                         # Documentation
├── CHANGELOG.md                      # Version history
├── steamcmd/
│   ├── preview.json                  # Preview spec
│   ├── workshop_sections.json        # Workshop description
│   ├── workshopconfig.ini            # SteamCMD config
│   └── previewimage.png              # 700×700 generated preview
└── media_overrides/                  # GRML VFS source (gitignored, generated)
    └── GRMLUIOverhaul/
        └── media_soviet/
            ├── gui/
            │   └── default/
            │       ├── button.dds
            │       ├── checkbox_off.dds
            │       ├── checkbox_on.dds
            │       ├── comboarrow.dds
            │       ├── combocontrol.dds
            │       ├── combodrop.dds
            │       ├── combopoint.dds
            │       ├── comboslider.dds
            │       ├── radiobutton_off.dds
            │       ├── radiobutton_on.dds
            │       ├── slider.dds
            │       ├── sliderpoint.dds
            │       ├── textbox.dds
            │       ├── white.dds
            │       └── default.ini
            ├── menu/
            │   ├── background.png
            │   ├── background2.png
            │   ├── background3.png
            │   ├── bottommenu_area.png
            │   ├── devlogo.png
            │   ├── hint_window.png
            │   ├── loading_star.png
            │   ├── loading_star_demo.png
            │   ├── loading_wheel.png
            │   ├── logo.png
            │   ├── logo_demo.png
            │   ├── photo_window.png
            │   ├── publogo.png
            │   ├── strip.png
            │   ├── strip_wide.png
            │   └── photos/
            ├── controlimages/
            │   ├── config_images.ini
            │   ├── keyboard_small.png
            │   ├── keyboard_big.png
            │   ├── keyboard_up.png
            │   ├── keyboard_down.png
            │   ├── keyboard_left.png
            │   ├── keyboard_right.png
            │   ├── keyboard_awsd.png
            │   ├── keyboard_arrowkeys.png
            │   ├── mouse_button.png
            │   ├── mouse_button_lmb.png
            │   ├── mouse_button_rmb.png
            │   ├── mouse_button_mmb.png
            │   ├── mouse_button_scroll.png
            │   ├── mouse_left.png
            │   ├── mouse_right.png
            │   ├── mouse_up.png
            │   ├── mouse_down.png
            │   ├── mouse_middle.png
            │   └── xinput_*.png / joystick_*.png
            └── fontsbitmap/
                ├── data/
                │   ├── arial.fnt / arial_0.png
                │   ├── square.fnt / square_0.png
                │   ├── buran.fnt / buran_0.png
                │   ├── sans.fnt / sans_0.png
                │   └── courier.fnt / courier_0.png
                ├── font_config.ini
                ├── font_config_ch.ini
                ├── font_config_jp.ini
                └── font_config_kr.ini
```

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
   - DDS: Use `texconv.exe` (DirectXTex) for BC1/BC3 compression, mipmaps where needed
   - PNG: Pillow (PIL) for lossless regeneration, sRGB
   - Font atlases: `bmfont` tool or custom rasterizer (freetype-py) → `.fnt` + `.png`
   - INI: Template substitution (texture paths, colors in ARGB hex)

4. **Presets:** `grml_dark` (default), `grml_high_contrast` (WCAG AA), `grml_sepia` (optional)

---

## Visual Verification Checklist (Post-Generation)

| Category | Elements to Verify |
|----------|-------------------|
| **Widgets** | Button (normal/hover/active/disabled), Checkbox (on/off), Radio, Slider (track+grab), Textbox, Combobox (closed/open/dropdown) |
| **Menu** | Backgrounds, logo, loading spinner, hint window, photo frame, strips |
| **Control Hints** | Keyboard keys (all sizes), mouse buttons, gamepad (XInput), joystick |
| **Fonts** | All 5 faces at configured sizes, gold accent glyphs if any |
| **States** | Focus rings (gold), disabled opacity, hover transitions |
| **Resolutions** | 1080p, 1440p, 4K (DPI scaling) |

---

## Notes & Open Questions

1. **DDS Format Verification:** Need to inspect `button.dds` etc. with `texconv -info` to confirm BC1 vs BC3, mipmap count, dimensions.
2. **UV Atlas Layout:** `button.dds` (256×128) likely 9-slice (3×3 grid). Must preserve exact slice coordinates.
3. **Font Atlas Regeneration:** `.fnt` files are text (BMFont format). Can parse and re-render glyphs with GRML palette.
4. **Localized Font Configs:** `font_config_ch/jp/kr.ini` may need separate glyph sets — verify if mod should override or leave as-is.
5. **GRML VFS Registration:** Mod's `.grml.json` must declare the override pack so launcher mounts it automatically.