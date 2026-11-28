# Changelog

All notable changes to this mod will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [1.0.0] - 2026-11-28

### Added
- Initial release (Early Alpha)
- Complete GRML-themed UI reskin via GRML Launcher VFS overrides
- **Widget Frames** (`gui/default/`): Button (9-slice, 4 states), Checkbox, Radio, Slider, Textbox, Combobox
- **Main Menu** (`menu/`): 3 backgrounds, logo, dev logo, loading star/wheel, hint window, photo frame, strips
- **Control Hints** (`controlimages/`): Keyboard, Mouse, XInput Gamepad, Joystick hint images
- **Bitmap Fonts** (`fontsbitmap/data/`): Arial, Square, Buran, Sans, Courier — regenerated with GRML palette
- **Font Config** (`fontsbitmap/font_config.ini`) — Updated face/size mapping
- **Pure content pack** — No DLL, no runtime code, no F9 tab
- **Procedural generator** (`tools/build_skin.py`) with `grml_dark` and `grml_high_contrast` presets
- **Theme tokens** (`docs/theme_tokens.json`) — Machine-readable GRML design system
- **Skin manifest** (`docs/skin_manifest.json`) — Asset-to-generator mapping
- **Preview contact sheet** generation (`dist/preview_sheet.png`)

### Technical
- Zero runtime hooks — pure VFS Layer 1
- GRML Launcher VFS only (requires GRML)
- Procedural generation from theme tokens + skin manifest

---

## [Unreleased]

### Planned
- Additional preset: `grml_sepia` (warm paper aesthetic)
- Localization support (GRML translation API for INI text)
- Automated visual regression testing via screenshot comparison