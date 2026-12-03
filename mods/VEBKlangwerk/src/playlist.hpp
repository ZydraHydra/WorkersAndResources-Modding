#pragma once

#include "music_scanner.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <vector>

struct GrmlHostApi;

namespace veb_klangwerk {

struct NowPlayingInfo {
    bool        hasTrack    = false;
    uint32_t    trackId     = 0;
    std::string title;
    std::string packName;
    std::string sourceType;
    std::string ext;
    uint32_t    durationSec = 0;
    uint32_t    sampleRate  = 0;
    uint16_t    channels    = 0;
    bool        isMenuTrack = false;
};

struct TrackUiItem {
    TrackEntry entry;
    bool       ready = true;
};

class PlaylistManager {
public:
    static PlaylistManager& instance();

    void rescan();
    void rescanAsync();
    bool isRescanning() const noexcept;
    void rebuildPool();
    void shutdown();

    // Called from C3DMusicXWMA_LoadMusic detour (never blocks).
    std::optional<std::string> onLoadMusicRequested(const char* originalPath, const GrmlHostApi* host = nullptr);

    void requestPrevious();
    void requestSpecific(uint32_t trackId);

    bool isTrackReady(uint32_t trackId) const;
    bool isConverting() const;
    size_t getPendingConversions() const;

    // Resolves "__veb_klangwerk_<id>" virtual token to full wide path on disk.
    bool resolveVirtualPathW(const wchar_t* path, wchar_t* outBuf, size_t cap);

    // UI snapshots (thread-safe copies)
    uint64_t                 getUiVersion() const noexcept;
    NowPlayingInfo           getNowPlaying() const;
    std::vector<PackInfo>    getPacksSnapshot() const;
    std::vector<TrackUiItem> getTracksUiSnapshot() const;
    size_t                   getActiveTrackCount() const;
    size_t                   getTotalTrackCount() const;
    size_t                   getSkippedVanillaDupes() const;

private:
    PlaylistManager();
    ~PlaylistManager();

    void applyScanResult(ScanResult scanned);
    void rebuildPoolLocked();
    void refillBagLocked();
    void ensureWorkerStartedLocked();
    void queueAllUncachedLocked();
    void workerLoop();
    void bumpUiVersion() noexcept;

    std::wstring getCachedWavPath(const TrackEntry& track) const;
    bool         isTrackReadyOnDisk(const TrackEntry& track) const;

    mutable std::mutex      mutex_;
    std::mt19937            rng_;
    std::vector<PackInfo>   packs_;
    std::vector<TrackEntry> tracks_;
    std::vector<uint8_t>    trackReady_;
    std::vector<std::wstring> cachedWavPaths_;
    size_t                  skippedVanillaDupes_ = 0;
    std::vector<uint32_t>   activePool_;
    std::vector<uint32_t>   bag_;
    size_t                  bagPos_ = 0;
    std::vector<uint32_t>   history_;
    std::optional<uint32_t> pendingTrackId_;
    int                     pendingRetries_ = 0;
    NowPlayingInfo          nowPlaying_;

    std::wstring            pcmCacheDir_;
    std::thread             worker_;
    std::thread             rescanThread_;
    std::atomic<bool>       rescanning_{false};
    std::atomic<uint64_t>   uiVersion_{1};
    std::condition_variable workerCv_;
    bool                    workerStop_ = false;
    bool                    workerActive_ = false;
    std::vector<uint32_t>   convertQueue_;
};

} // namespace veb_klangwerk
