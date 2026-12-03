# VEB Klangwerk

**VEB Klangwerk** is a flagship **Glorious Republic Mod Loader (GRML)** plugin for *Workers & Resources: Soviet Republic* that breaks the engine's hardcoded 32-track music limit and lets you combine **multiple Steam Workshop music mods** (including `.zip` packs), **vanilla tracks**, and **your own local `.xwma`, `.wav`, `.mp3`, and `.ogg` files** without any filename collisions.

> **Alpha Status:** This mod is in active development. Please report any issues or edge cases on the GitHub repository or Steam Workshop page.

> **Important:** **VEB Klangwerk requires GRML (Glorious Republic Mod Loader)** (`loaderApi` v2). It uses GRML's `F9` Mod Settings hub, `CreateApiHook`, and centralized config/translation services.

> **Do Not Enable Music Packs in GRML Asset Overrides (VFS):** Leave music mods **unchecked** in GRML's *Asset Overrides (VFS)* tab—VEB Klangwerk scans your Workshop, ZIP, and local music folders directly without VFS. Enabling VFS overrides for music files at the same time can cause conflicts or playback issues.

![VEB Klangwerk](steamcmd/previewimage.png)

![VEB Klangwerk In-Game F9 Music Player](docs/screenshot_f9.jpg)

---

## Quick Start (For Players New to Mod Loaders)

1. Subscribe to **Glorious Republic Mod Loader (GRML)** and [**VEB Klangwerk**](https://steamcommunity.com/sharedfiles/filedetails/?id=3849919149) on the Steam Workshop (or download the release zip from [GitHub Releases](https://github.com/ZydraHydra/WorkersAndResources-Modding/releases) and place `VEBKlangwerk.dll` + `VEBKlangwerk.grml.json` in your GRML `plugins/VEBKlangwerk/` folder).
2. Launch *Workers & Resources: Soviet Republic* through GRML.
3. Press **`F9`** anytime (on the main menu or in-game) and open the **VEB Klangwerk** tab.
4. Click **Open Music Folder** to drop your own `.xwma`, `.wav`, `.mp3`, or `.ogg` files into `%LOCALAPPDATA%\GRML\music\`, or subscribe to any Workshop music mods—VEB Klangwerk discovers them automatically!

---

## Features & In-Game Usage

- **Unlimited Track Pool & Native MP3/OGG Support:** Bypasses `SOVIET64.exe`'s hardcoded `track2.xwma`–`track33.xwma` limit by intercepting `C3DDLL64.dll` (`C3DMusicXWMA_LoadMusic`) and serving `.xwma`, `.wav`, `.mp3`, and `.ogg` tracks seamlessly.
- **Background Pre-Conversion & Caching:** `.mp3` and `.ogg` tracks in enabled packs are decoded on a background worker thread on load into a temporary 44.1 kHz 16-bit stereo PCM `.wav` cache (`%LOCALAPPDATA%\GRML\cache\veb_klangwerk\pcm\`) so gameplay never stutters. While a track is still converting, its `Play` button shows `...` and playback safely falls back to a ready/vanilla track until conversion finishes.
- **Zero Workshop Overwrite Collisions:** Traditional music mods all ship `track1.xwma`–`track33.xwma` and overwrite each other. VEB Klangwerk indexes each Workshop mod (including `.zip` packs) as its own independent **Source Pack**, skips duplicate vanilla tracks and empty/0-byte stub files automatically, and lets you enable as many packs simultaneously as you want.
- **In-Game `F9` Music Player:**
  - **Now Playing** banner with track title, source pack, duration, format/sample rate, and live status (`[ON AIR]`, `[PAUSED]`, `[READY]`).
  - **Transport Controls:** `|< Prev`, `Pause` / `Resume`, `>| Next`, `Rescan`, and `Open Music Folder`.
  - **SOURCE PACKS Table:** Toggle individual packs (Vanilla Soundtrack, each Steam Workshop music mod, GRML Custom Music) on or off, or filter the track browser to a specific pack (`Show All` / `Open` / `All`).
  - **TRACKS Browser:** Live search and one-click `Play` for any track in your library.
- **No-Repeat Shuffle Bag:** Plays every enabled track once (Fisher-Yates shuffle) before reshuffling, or switch to sequential mode.
- **Optional Skip Hotkey:** Bind a key for `VEB Klangwerk: Next Track` in GRML's `F9` Hotkeys menu if you want one-key skipping.

---

## Controls & INI Configuration

Settings are automatically persisted to `%LOCALAPPDATA%\GRML\configs\zydrahydra.veb_klangwerk.ini`:

```ini
[General]
enabled=1
shuffle=1
include_vanilla=1
replace_menu_track=0
auto_scan_workshop=1
auto_scan_appdata=1

[Sources]
extra_dirs=

[DisabledPacks]
```

- `extra_dirs`: Optional semicolon-separated (`;`) list of additional folders to scan recursively for `.xwma`, `.wav`, `.mp3`, `.ogg`, and `.zip` music packs (e.g., `extra_dirs=D:\Music\Soviet;E:\Audio\GDR`). Also editable in-game under **Broadcast Settings & Extra Folders -> Extra Music Dirs**.

---

## Companion Mods

- **Glorious Republic Mod Loader (GRML)** — Required host loader, `F9` Mod Settings hub, and VFS/hotkey runtime.
- **SmartBayAccess**, **TechServiceControl**, **CODispatchControl**, **SmartDOBatching**, **CustomsSpeedControl**, **TradePriceLimits** — Logistics & economy suite in the same repository.
