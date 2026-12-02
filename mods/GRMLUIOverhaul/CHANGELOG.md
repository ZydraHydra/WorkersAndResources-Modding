# Changelog

## [1.0.18]
- **GRML Workshop Packaging & Poster Icon:** Added 700x700 GRML propaganda poster preview icon, rendered `workshop_item.vdf`, standardized `workshopconfig.ini`, and registered `GRMLUIOverhaul` in the release workflow.

All notable changes to this mod will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [1.0.0] - 2026-11-28

### Added
- Initial release (Early Alpha)
- GRML-themed in-game widget reskin via GRML Launcher VFS overrides
- **Widget Frames** (`gui/default/`): Button (9-slice), Checkbox, Radio, Slider, Textbox, Combobox, white texture — 14 DDS files
- **Pure content pack** — No DLL, no runtime code, no F9 tab
- **Procedural generator** (`tools/build_skin.py`) with `grml_dark` and `grml_high_contrast` presets
- **Pure-Python DDS encoder** (`tools/dds_writer.py`) — BC1/BC3, no texconv dependency
- **Pack validator** (`tools/validate_pack.py`) — checks every output against the game's name, size and DDS format
- **Local test deploy** (`tools/deploy_test.ps1`) — mirrors the pack into `<GameDir>\media_overrides` and enables it in `grml_vfs.ini`
- **Theme tokens** (`docs/theme_tokens.json`) — Machine-readable GRML design system
- **Skin manifest** (`docs/skin_manifest.json`) — Asset-to-generator mapping
- **Preview contact sheet** generation (`dist/preview_sheet.png`)

### Technical
- Zero runtime hooks — pure VFS Layer 1
- GRML Launcher VFS only (requires GRML)
- Generated textures keep the vanilla filename, dimensions and DDS format (DXT5, `white.dds` DXT1)
- Items whose source asset is missing are skipped instead of guessed

### Deferred
- Main menu, loading screens, control hints and bitmap fonts stay vanilla
- Font replacement needs a binary BMFont writer with matching page atlases; a text `.fnt` crashes the game's renderer

---

## [Unreleased]

### Planned
- Binary BMFont generation with per-page `.dds` atlases (Arial, Square, Buran, Sans, Courier)
- Optional main-menu pack (backgrounds, logos, loading screens)
- Control hint images (keyboard, mouse, gamepad, joystick)
- Additional preset: `grml_sepia` (warm paper aesthetic)
- Localization support (GRML translation API for INI text)
- Automated visual regression testing via screenshot comparison