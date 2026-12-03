# Changelog

## 1.0.0

- Initial release of **VEB Klangwerk** (`loaderApi` v2, GRML-only).
- Unlimited `.xwma`, `.wav`, `.mp3`, and `.ogg` track expansion by hooking `C3DDLL64.dll` (`C3DMusicXWMA_LoadMusic`, `Play`, `Stop`, `Pause`, `Resume`) and `KernelBase.dll` (`CreateFileW`) with background PCM `.wav` pre-conversion & caching via `miniaudio` + `stb_vorbis` (including pull-mode `.ogg` duration probing and `...` UI state while converting).
- Collision-free multi-source scanning across Vanilla (`media_soviet/Music/`), Steam Workshop (`workshop/content/784150/*` & `workshop_wip/*`), `%LOCALAPPDATA%\GRML\music\`, and user-defined `extra_dirs`, including streaming `.zip` header inspection, vanilla duplicate hash deduplication, and automatic filtering of 0-byte/empty stub tracks.
- In-game `F9` Radio Player UI with Now Playing status, `|< Prev`, `Pause` / `Resume`, `>| Next`, `Rescan Library`, `Open Custom Folder`, Source Packs toggle table, and searchable Track Browser.
- Declarative `VEBKlangwerk.ui.yaml` for the GRML Launcher settings view.
