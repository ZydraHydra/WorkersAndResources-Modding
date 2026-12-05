#include "ui_player.hpp"
#include "audio_hooks.hpp"
#include "config.hpp"
#include "music_scanner.hpp"
#include "playlist.hpp"

#include "grml_api.h"
#include "wrsr/string_util.hpp"
#include "wrsr/hook_profiler.hpp"

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <sstream>
#include <string>

namespace veb_klangwerk {

namespace {

constexpr const char* kPluginId = "zydrahydra.veb_klangwerk";

struct UiState {
    char                     searchBuf[128]{};
    char                     extraDirsBuf[512]{};
    bool                     extraDirsInit = false;
    std::string              filterPackId;
    std::string              filterPackName;
    uint64_t                 lastUiVersion = 0;
    NowPlayingInfo           nowPlaying;
    size_t                   activeCnt     = 0;
    size_t                   totalCnt      = 0;
    size_t                   dupesSkip     = 0;
    size_t                   convPend      = 0;
    std::vector<PackInfo>    packs;
    std::vector<TrackUiItem> tracks;
};

UiState g_uiState;

bool containsCaseInsensitive(const std::string& haystack, const char* needle)
{
    if (!needle || !*needle) return true;
    auto it = std::search(
        haystack.begin(), haystack.end(),
        needle, needle + std::strlen(needle),
        [](char a, char b) {
            return std::tolower(static_cast<unsigned char>(a)) ==
                   std::tolower(static_cast<unsigned char>(b));
        });
    return it != haystack.end();
}

uint32_t sourceBadgeColor(const std::string& sourceType)
{
    if (sourceType == "Workshop") return 0x6EB5FFFF;
    if (sourceType == "Local")    return 0x7CE38BFF;
    if (sourceType == "Custom")   return 0xFFD966FF;
    return 0x9BA3B0FF; // Vanilla
}

void formatDuration(uint32_t sec, char* buf, size_t cap)
{
    if (sec == 0) {
        std::snprintf(buf, cap, "--:--");
    } else {
        std::snprintf(buf, cap, "%u:%02u", sec / 60u, sec % 60u);
    }
}

} // namespace

void registerPlayerUi(const GrmlHostApi* host)
{
    if (!host || !host->ui || !host->ui->RegisterTab) return;

    const int32_t tabId = host->ui->RegisterTab(
        kPluginId,
        "VEB Klangwerk",
        &renderPlayerTab,
        const_cast<GrmlHostApi*>(host));

    if (tabId >= 0 && host->ui->SetTabMainMenuAvailable) {
        host->ui->SetTabMainMenuAvailable(tabId, 1);
    }

    if (host->ui->RegisterHotkey) {
        host->ui->RegisterHotkey(
            kPluginId,
            "next_track",
            "VEB Klangwerk: Next Track",
            0,
            [](void*) { AudioHooks::instance().playNext(); },
            nullptr);
    }
}

void GRML_CALL renderPlayerTab(const GrmlUiApi* ui, void* /*userData*/)
{
    if (!ui) return;
    WRSR_PROFILE_HOOK("VEBKlangwerk::RenderPlayerTab");

    auto& cfgMgr   = ConfigManager::instance();
    auto& cfg      = cfgMgr.data();
    auto& playlist = PlaylistManager::instance();
    auto& audio    = AudioHooks::instance();

    const uint64_t curVer = playlist.getUiVersion();
    if (curVer != g_uiState.lastUiVersion) {
        g_uiState.nowPlaying    = playlist.getNowPlaying();
        g_uiState.activeCnt     = playlist.getActiveTrackCount();
        g_uiState.totalCnt      = playlist.getTotalTrackCount();
        g_uiState.dupesSkip     = playlist.getSkippedVanillaDupes();
        g_uiState.convPend      = playlist.getPendingConversions();
        g_uiState.packs         = playlist.getPacksSnapshot();
        g_uiState.tracks        = playlist.getTracksUiSnapshot();
        g_uiState.lastUiVersion = curVer;
    }

    const NowPlayingInfo& np        = g_uiState.nowPlaying;
    const bool            paused    = audio.isPaused();
    const bool            playing   = audio.isPlaying();
    const size_t          activeCnt = g_uiState.activeCnt;
    const size_t          totalCnt  = g_uiState.totalCnt;
    const size_t          dupesSkip = g_uiState.dupesSkip;
    const size_t          convPend  = g_uiState.convPend;
    const auto&           packs     = g_uiState.packs;
    const bool            rescanning = playlist.isRescanning();

    // ── 1. Now Playing & Transport Console ────────────────────────────────────
    if (!cfg.enabled) {
        ui->TextColored(0x9BA3B0FF, "[VANILLA]");
        ui->SameLine();
        ui->TextColored(0xE0E0E0FF, "%s", np.hasTrack ? np.title.c_str() : "Vanilla Soundtrack");
        ui->SameLine();
        ui->TextColored(0x7A828EFF, "— VEB Klangwerk disabled");
    } else if (np.hasTrack) {
        if (paused) {
            ui->TextColored(0xFFCC44FF, "[PAUSED]");
        } else if (playing) {
            ui->TextColored(0x55FF88FF, "[ON AIR]");
        } else {
            ui->TextColored(0x9BA3B0FF, "[READY]");
        }
        ui->SameLine();
        ui->TextColored(0xFFFFFFFF, "%s", np.title.c_str());
        ui->SameLine();
        ui->TextColored(sourceBadgeColor(np.sourceType), "— %s [%s]",
                        np.packName.c_str(), np.sourceType.c_str());

        char durBuf[16]{};
        formatDuration(np.durationSec, durBuf, sizeof(durBuf));
        if (np.sampleRate > 0) {
            const char* chStr = (np.channels == 1) ? "Mono" : (np.channels == 2 ? "Stereo" : "Audio");
            ui->SameLine();
            ui->TextColored(0x7A828EFF, "(%s | %.1f kHz %s | %s)",
                            durBuf, static_cast<double>(np.sampleRate) / 1000.0, chStr, np.ext.c_str());
        } else {
            ui->SameLine();
            ui->TextColored(0x7A828EFF, "(%s | %s)", durBuf, np.ext.c_str());
        }
    } else {
        ui->TextColored(0x9BA3B0FF, "[STANDBY]");
        ui->SameLine();
        ui->TextColored(0xB0B8C4FF, "Waiting for next broadcast...");
    }

    if (ui->Button(" |< Prev ")) audio.playPrevious();
    if (ui->SetItemTooltip) ui->SetItemTooltip("Play previous track from history");

    ui->SameLine();
    if (ui->Button(paused ? " Resume " : " Pause ")) audio.togglePause();
    if (ui->SetItemTooltip) ui->SetItemTooltip("Pause or resume current broadcast");

    ui->SameLine();
    if (ui->Button(" >| Next ")) audio.playNext();
    if (ui->SetItemTooltip) ui->SetItemTooltip("Skip to next track");

    ui->SameLine();
    ui->TextColored(0x4A505AFF, " | ");
    ui->SameLine();

    if (rescanning && ui->BeginDisabled) ui->BeginDisabled(1);
    if (ui->Button(rescanning ? "Scanning..." : "Rescan")) playlist.rescanAsync();
    if (rescanning && ui->EndDisabled) ui->EndDisabled();
    if (ui->SetItemTooltip) ui->SetItemTooltip("Rescan Vanilla, Workshop, and GRML/music folders");

    ui->SameLine();
    if (ui->Button("Open Music Folder")) {
        const std::wstring dir = MusicScanner::getAppDataMusicDir();
        if (!dir.empty()) {
            ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
    }
    if (ui->SetItemTooltip) ui->SetItemTooltip("Open %%LOCALAPPDATA%%\\GRML\\music to drop .xwma, .wav, .mp3, or .ogg files");

    ui->SameLine();
    if (convPend > 0) {
        ui->TextColored(0xFFCC44FF, "  %zu / %zu active (%zu packs, converting %zu...)",
                        activeCnt, totalCnt, packs.size(), convPend);
    } else if (dupesSkip > 0) {
        ui->TextColored(0x9BA3B0FF, "  %zu / %zu active (%zu packs, %zu vanilla dupes skipped)",
                        activeCnt, totalCnt, packs.size(), dupesSkip);
    } else {
        ui->TextColored(0x9BA3B0FF, "  %zu / %zu active (%zu packs)",
                        activeCnt, totalCnt, packs.size());
    }

    ui->Separator();

    // ── 2. Broadcast Settings (Aligned 2-Column Grid, collapsed by default) ───
    if (ui->CollapsingHeader("Broadcast Settings & Extra Folders", 0)) {
        bool changed     = false;
        bool poolChanged = false;
        bool needRescan  = false;
        bool skipNow     = false;

        uint8_t enabledVal = cfg.enabled ? 1 : 0;
        if (ui->Checkbox("Enable VEB Klangwerk", &enabledVal)) {
            cfg.enabled = (enabledVal != 0);
            changed     = true;
            skipNow     = true;
        }
        if (ui->SetItemTooltip) {
            ui->SetItemTooltip("Toggle VEB Klangwerk on/off. Immediately switches to the active mode's next track.");
        }

        if (ui->BeginDisabled) ui->BeginDisabled(!cfg.enabled ? 1 : 0);

        if (ui->BeginTable("##veb_cfg_grid", 2, 0)) {
            ui->TableSetupColumn("ColA", 280.0f);
            ui->TableSetupColumn("ColB", 280.0f);

            ui->TableNextRow();
            ui->TableNextColumn();
            uint8_t shuffleVal = cfg.shuffle ? 1 : 0;
            if (ui->Checkbox("Shuffle (No Repeats)", &shuffleVal)) {
                cfg.shuffle = (shuffleVal != 0);
                changed     = true;
                poolChanged = true;
            }
            ui->TableNextColumn();
            uint8_t vanillaVal = cfg.includeVanilla ? 1 : 0;
            if (ui->Checkbox("Include Vanilla Soundtrack", &vanillaVal)) {
                cfg.includeVanilla = (vanillaVal != 0);
                changed            = true;
                poolChanged        = true;
            }

            ui->TableNextRow();
            ui->TableNextColumn();
            uint8_t menuVal = cfg.replaceMenuTrack ? 1 : 0;
            if (ui->Checkbox("Replace Main Menu Music", &menuVal)) {
                cfg.replaceMenuTrack = (menuVal != 0);
                changed              = true;
            }
            ui->TableNextColumn();
            uint8_t dupesVal = cfg.skipVanillaDupes ? 1 : 0;
            if (ui->Checkbox("Skip Vanilla Duplicates in Packs", &dupesVal)) {
                cfg.skipVanillaDupes = (dupesVal != 0);
                changed              = true;
                needRescan           = true;
            }
            if (ui->SetItemTooltip) {
                ui->SetItemTooltip("Uses file size + FNV-1a 64-bit hash to skip unchanged copies of vanilla tracks bundled inside Workshop packs.");
            }

            ui->TableNextRow();
            ui->TableNextColumn();
            uint8_t wsVal = cfg.autoScanWorkshop ? 1 : 0;
            if (ui->Checkbox("Scan Steam Workshop Mods", &wsVal)) {
                cfg.autoScanWorkshop = (wsVal != 0);
                changed              = true;
                needRescan           = true;
            }
            ui->TableNextColumn();
            uint8_t appVal = cfg.autoScanAppData ? 1 : 0;
            if (ui->Checkbox("Scan GRML/music Folder", &appVal)) {
                cfg.autoScanAppData = (appVal != 0);
                changed             = true;
                needRescan          = true;
            }

            ui->EndTable();
        }

        if (!g_uiState.extraDirsInit) {
            std::string joined;
            for (size_t i = 0; i < cfg.extraDirs.size(); ++i) {
                if (i > 0) joined += ';';
                joined += wrsr::wideToUtf8(cfg.extraDirs[i]);
            }
            std::snprintf(g_uiState.extraDirsBuf, sizeof(g_uiState.extraDirsBuf), "%s", joined.c_str());
            g_uiState.extraDirsInit = true;
        }

        if (ui->PushItemWidth) ui->PushItemWidth(420.0f);
        ui->InputText("Extra Music Dirs##veb_extra_dirs", g_uiState.extraDirsBuf, sizeof(g_uiState.extraDirsBuf));
        if (ui->PopItemWidth) ui->PopItemWidth();
        if (ui->SetItemTooltip) {
            ui->SetItemTooltip(
                "Semicolon-separated (;) list of extra folders to scan recursively for .xwma, .wav, .mp3, and .ogg files.\n"
                "Example: D:\\Music\\Soviet;E:\\Audio\\GDR");
        }

        ui->SameLine();
        if (ui->Button("Apply & Rescan##veb_apply_dirs")) {
            cfg.extraDirs.clear();
            std::stringstream ss(g_uiState.extraDirsBuf);
            std::string       item;
            while (std::getline(ss, item, ';')) {
                item = wrsr::trimAscii(item);
                if (!item.empty()) {
                    cfg.extraDirs.push_back(wrsr::utf8ToWide(item));
                }
            }
            changed    = true;
            needRescan = true;
        }
        ui->TextColored(0x7A828EFF, "Format: semicolon-separated paths (e.g. D:\\Music\\Soviet;E:\\Audio\\GDR) — .xwma / .wav / .mp3 / .ogg");

        if (ui->EndDisabled) ui->EndDisabled();

        if (changed) cfgMgr.save();
        if (needRescan) {
            playlist.rescanAsync();
        } else if (poolChanged) {
            playlist.rebuildPool();
        }
        if (skipNow) {
            audio.playNext();
        }
    }

    // ── 3. Side-by-Side Library: Source Packs (Left) + Track Browser (Right) ──
    if (ui->BeginTable("##veb_library_split", 2, GRML_TABLE_RESIZABLE)) {
        ui->TableSetupColumn("Source Packs", 380.0f);
        ui->TableSetupColumn("Track Browser", 0.0f);
        ui->TableNextRow();

        // Left Pane: Source Packs
        ui->TableNextColumn();
        ui->TextColored(0xFFD966FF, "SOURCE PACKS");
        if (!g_uiState.filterPackId.empty()) {
            ui->SameLine();
            if (ui->Button("Show All##veb_show_all")) {
                g_uiState.filterPackId.clear();
                g_uiState.filterPackName.clear();
            }
        }

        if (packs.empty()) {
            ui->TextColored(0x9BA3B0FF, "No music packs found.");
        } else if (ui->BeginTable("##veb_packs", 4,
                                  GRML_TABLE_BORDERS | GRML_TABLE_ROW_BG | GRML_TABLE_SCROLL_Y)) {
            ui->TableSetupColumn("On", 30.0f);
            ui->TableSetupColumn("Pack", 0.0f);
            ui->TableSetupColumn("#", 38.0f);
            ui->TableSetupColumn("View", 54.0f);
            ui->TableHeadersRow();

            for (const auto& pack : packs) {
                ui->TableNextRow();

                ui->TableNextColumn();
                bool isPackOn = (pack.id == "vanilla") ? cfg.includeVanilla : cfgMgr.isPackEnabled(pack.id);
                uint8_t chk   = isPackOn ? 1 : 0;
                char chkLbl[96]{};
                std::snprintf(chkLbl, sizeof(chkLbl), "##pk_%s", pack.id.c_str());
                if (ui->Checkbox(chkLbl, &chk)) {
                    if (pack.id == "vanilla") {
                        cfg.includeVanilla = (chk != 0);
                    } else {
                        cfgMgr.setPackEnabled(pack.id, chk != 0);
                    }
                    cfgMgr.save();
                    playlist.rebuildPool();
                }

                ui->TableNextColumn();
                const bool isFiltered = (g_uiState.filterPackId == pack.id);
                ui->TextColored(isFiltered ? 0xFFD966FF : sourceBadgeColor(pack.sourceType),
                                "%s", pack.displayName.c_str());
                if (ui->SetItemTooltip) {
                    ui->SetItemTooltip("Source: %s (%zu tracks)", pack.sourceType.c_str(), pack.trackIndices.size());
                }

                ui->TableNextColumn();
                ui->Text("%zu", pack.trackIndices.size());

                ui->TableNextColumn();
                char btnLbl[96]{};
                std::snprintf(btnLbl, sizeof(btnLbl), "%s##flt_%s",
                              isFiltered ? "All" : "Open", pack.id.c_str());
                if (ui->Button(btnLbl)) {
                    if (isFiltered) {
                        g_uiState.filterPackId.clear();
                        g_uiState.filterPackName.clear();
                    } else {
                        g_uiState.filterPackId   = pack.id;
                        g_uiState.filterPackName = pack.displayName;
                    }
                }
            }
            ui->EndTable();
        }

        // Right Pane: Track Browser
        ui->TableNextColumn();
        ui->TextColored(0xFFD966FF, "TRACKS");
        ui->SameLine();
        if (ui->PushItemWidth) ui->PushItemWidth(220.0f);
        ui->InputText("##veb_search", g_uiState.searchBuf, sizeof(g_uiState.searchBuf));
        if (ui->PopItemWidth) ui->PopItemWidth();
        if (ui->SetItemTooltip) ui->SetItemTooltip("Filter tracks by name or pack");

        if (g_uiState.searchBuf[0] != '\0') {
            ui->SameLine();
            if (ui->Button("Clear##veb_clr")) {
                g_uiState.searchBuf[0] = '\0';
            }
        }
        if (!g_uiState.filterPackName.empty()) {
            ui->SameLine();
            ui->TextColored(0xFFD966FF, " [%s]", g_uiState.filterPackName.c_str());
        }

        const auto& tracks = g_uiState.tracks;
        if (ui->BeginTable("##veb_tracks", 5,
                           GRML_TABLE_BORDERS | GRML_TABLE_ROW_BG | GRML_TABLE_RESIZABLE | GRML_TABLE_SCROLL_Y)) {
            ui->TableSetupColumn("Play", 54.0f);
            ui->TableSetupColumn("Track", 0.0f);
            ui->TableSetupColumn("Length", 54.0f);
            ui->TableSetupColumn("Pack", 190.0f);
            ui->TableSetupColumn("Fmt", 48.0f);
            ui->TableHeadersRow();

            for (const auto& item : tracks) {
                const auto& t = item.entry;
                if (!g_uiState.filterPackId.empty() && t.packId != g_uiState.filterPackId) {
                    continue;
                }
                if (!containsCaseInsensitive(t.title, g_uiState.searchBuf) &&
                    !containsCaseInsensitive(t.packName, g_uiState.searchBuf)) {
                    continue;
                }

                const bool isCurrent = (np.hasTrack && np.trackId == t.id);

                ui->TableNextRow();
                ui->TableNextColumn();
                if (!item.ready) {
                    if (ui->BeginDisabled) ui->BeginDisabled(1);
                    char waitLbl[48]{};
                    std::snprintf(waitLbl, sizeof(waitLbl), "...##trk_%u", t.id);
                    ui->Button(waitLbl);
                    if (ui->EndDisabled) ui->EndDisabled();
                    if (ui->SetItemTooltip) ui->SetItemTooltip("Converting %s to PCM cache in background...", t.ext.c_str());
                } else {
                    char playLbl[48]{};
                    std::snprintf(playLbl, sizeof(playLbl), "%s##trk_%u",
                                  isCurrent ? " >> " : "Play", t.id);
                    if (ui->Button(playLbl)) {
                        audio.playTrack(t.id);
                    }
                }

                ui->TableNextColumn();
                if (isCurrent) {
                    ui->TextColored(0x55FF88FF, "%s", t.title.c_str());
                } else {
                    ui->Text("%s", t.title.c_str());
                }

                ui->TableNextColumn();
                char durBuf[16]{};
                formatDuration(t.durationSec, durBuf, sizeof(durBuf));
                ui->TextColored(isCurrent ? 0x55FF88FF : 0x9BA3B0FF, "%s", durBuf);

                ui->TableNextColumn();
                ui->TextColored(sourceBadgeColor(t.sourceType), "%s", t.packName.c_str());

                ui->TableNextColumn();
                ui->TextColored(0x7A828EFF, "%s", t.ext.c_str());
            }
            ui->EndTable();
        }

        ui->EndTable();
    }
}

} // namespace veb_klangwerk
