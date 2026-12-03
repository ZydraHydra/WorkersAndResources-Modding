#include "playlist.hpp"
#include "audio_decoder.hpp"
#include "config.hpp"

#include "grml_api.h"
#include "wrsr/string_util.hpp"

#include <shlobj.h>
#include <windows.h>

#include <algorithm>
#include <cstring>
#include <cwchar>
#include <filesystem>

namespace fs = std::filesystem;

namespace veb_klangwerk {

namespace {

constexpr const char*    kTokenPrefixA      = "__veb_klangwerk_";
constexpr const wchar_t* kTokenPrefixW      = L"__veb_klangwerk_";
constexpr size_t         kMaxCachedWavFiles = 256;

uint64_t fnv1a64(std::string_view s) noexcept
{
    uint64_t h = 14695981039346656037ull;
    for (unsigned char c : s) {
        h ^= c;
        h *= 1099511628211ull;
    }
    return h;
}

std::wstring resolvePcmCacheDir()
{
    wchar_t* localAppData = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &localAppData)) && localAppData) {
        fs::path p = fs::path(localAppData) / L"GRML" / L"cache" / L"veb_klangwerk" / L"pcm";
        CoTaskMemFree(localAppData);
        std::error_code ec;
        fs::create_directories(p, ec);
        return p.wstring();
    }
    return {};
}

void prunePcmCache(const std::wstring& cacheDir)
{
    if (cacheDir.empty()) return;
    std::error_code ec;
    if (!fs::exists(cacheDir, ec)) return;

    struct FileEntry {
        fs::path           path;
        fs::file_time_type mtime;
    };
    std::vector<FileEntry> wavs;

    for (const auto& entry : fs::directory_iterator(cacheDir, fs::directory_options::skip_permission_denied, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        const std::wstring ext = entry.path().extension().wstring();
        if (ext == L".tmp") {
            fs::remove(entry.path(), ec);
        } else if (ext == L".wav") {
            wavs.push_back({entry.path(), entry.last_write_time(ec)});
        }
    }

    if (wavs.size() <= kMaxCachedWavFiles) return;

    std::sort(wavs.begin(), wavs.end(), [](const FileEntry& a, const FileEntry& b) {
        return a.mtime < b.mtime;
    });

    const size_t toRemove = wavs.size() - kMaxCachedWavFiles;
    for (size_t i = 0; i < toRemove; ++i) {
        fs::remove(wavs[i].path, ec);
    }
}

bool needsTranscode(const TrackEntry& t)
{
    return t.ext == ".mp3" || t.ext == ".ogg";
}

} // namespace

PlaylistManager& PlaylistManager::instance()
{
    static PlaylistManager inst;
    return inst;
}

PlaylistManager::PlaylistManager()
    : rng_(std::random_device{}())
    , pcmCacheDir_(resolvePcmCacheDir())
{
    prunePcmCache(pcmCacheDir_);
}

PlaylistManager::~PlaylistManager()
{
    shutdown();
}

void PlaylistManager::shutdown()
{
    {
        std::lock_guard lock(mutex_);
        workerStop_ = true;
        convertQueue_.clear();
    }
    workerCv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
    if (rescanThread_.joinable()) {
        rescanThread_.join();
    }
}

void PlaylistManager::bumpUiVersion() noexcept
{
    uiVersion_.fetch_add(1, std::memory_order_release);
}

uint64_t PlaylistManager::getUiVersion() const noexcept
{
    return uiVersion_.load(std::memory_order_acquire);
}

std::wstring PlaylistManager::getCachedWavPath(const TrackEntry& track) const
{
    if (pcmCacheDir_.empty()) return {};
    const std::string key = wrsr::wideToUtf8(track.fullPath) + "|" + std::to_string(track.fileSize);
    const uint64_t    h   = fnv1a64(key);
    wchar_t           nameBuf[48]{};
    std::swprintf(nameBuf, 48, L"%016llx.wav", static_cast<unsigned long long>(h));
    return (fs::path(pcmCacheDir_) / nameBuf).wstring();
}

bool PlaylistManager::isTrackReadyOnDisk(const TrackEntry& track) const
{
    if (!needsTranscode(track)) return true;
    const std::wstring cached = getCachedWavPath(track);
    if (cached.empty()) return false;
    const DWORD attrs = GetFileAttributesW(cached.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

void PlaylistManager::ensureWorkerStartedLocked()
{
    if (!worker_.joinable() && !workerStop_) {
        worker_ = std::thread(&PlaylistManager::workerLoop, this);
    }
}

void PlaylistManager::queueAllUncachedLocked()
{
    convertQueue_.clear();
    // Queue in bag order so upcoming tracks convert first
    for (size_t i = 0; i < bag_.size(); ++i) {
        const uint32_t id = bag_[(bagPos_ + i) % bag_.size()];
        if (id < tracks_.size() && id < trackReady_.size() && needsTranscode(tracks_[id]) && !trackReady_[id]) {
            convertQueue_.push_back(id);
        }
    }
    if (!convertQueue_.empty()) {
        ensureWorkerStartedLocked();
        workerCv_.notify_one();
    }
}

void PlaylistManager::workerLoop()
{
    for (;;) {
        TrackEntry   trackCopy;
        std::wstring dstPath;

        {
            std::unique_lock lock(mutex_);
            if (workerActive_) {
                workerActive_ = false;
                bumpUiVersion();
            }
            workerCv_.wait(lock, [this] {
                return workerStop_ || !convertQueue_.empty();
            });
            if (workerStop_) return;

            const uint32_t targetId = convertQueue_.front();
            convertQueue_.erase(convertQueue_.begin());
            if (targetId >= tracks_.size()) continue;

            trackCopy     = tracks_[targetId];
            dstPath       = (targetId < cachedWavPaths_.size()) ? cachedWavPaths_[targetId] : getCachedWavPath(trackCopy);
            workerActive_ = true;
            bumpUiVersion();
        }

        if (needsTranscode(trackCopy) && !isTrackReadyOnDisk(trackCopy) && !dstPath.empty()) {
            std::string err;
            const bool  ok = AudioDecoder::decodeToWavFile(trackCopy.fullPath, dstPath, err);
            {
                std::lock_guard lock(mutex_);
                if (trackCopy.id < tracks_.size() && tracks_[trackCopy.id].fullPath == trackCopy.fullPath) {
                    if (ok) {
                        if (trackCopy.id < trackReady_.size()) {
                            trackReady_[trackCopy.id] = 1;
                        }
                    } else {
                        std::erase(activePool_, trackCopy.id);
                        std::erase(bag_, trackCopy.id);
                        if (bagPos_ > bag_.size()) bagPos_ = bag_.size();
                    }
                    bumpUiVersion();
                }
            }
        } else {
            std::lock_guard lock(mutex_);
            if (trackCopy.id < tracks_.size() && tracks_[trackCopy.id].fullPath == trackCopy.fullPath &&
                trackCopy.id < trackReady_.size() && !trackReady_[trackCopy.id]) {
                trackReady_[trackCopy.id] = 1;
                bumpUiVersion();
            }
        }
    }
}

void PlaylistManager::applyScanResult(ScanResult scanned)
{
    std::vector<uint8_t>      ready(scanned.tracks.size(), 1);
    std::vector<std::wstring> wavPaths(scanned.tracks.size());
    for (size_t i = 0; i < scanned.tracks.size(); ++i) {
        const auto& t = scanned.tracks[i];
        if (needsTranscode(t)) {
            wavPaths[i] = getCachedWavPath(t);
            const DWORD attrs = wavPaths[i].empty() ? INVALID_FILE_ATTRIBUTES : GetFileAttributesW(wavPaths[i].c_str());
            ready[i] = (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0) ? 1 : 0;
        }
    }

    std::lock_guard lock(mutex_);
    packs_               = std::move(scanned.packs);
    tracks_              = std::move(scanned.tracks);
    trackReady_          = std::move(ready);
    cachedWavPaths_      = std::move(wavPaths);
    skippedVanillaDupes_ = scanned.skippedVanillaDupes;
    history_.clear();
    pendingTrackId_.reset();
    pendingRetries_ = 0;
    rebuildPoolLocked();
    queueAllUncachedLocked();
    bumpUiVersion();
}

void PlaylistManager::rescan()
{
    const ModConfig cfgCopy = ConfigManager::instance().data();
    applyScanResult(MusicScanner::scanAll(cfgCopy));
}

void PlaylistManager::rescanAsync()
{
    if (rescanning_.exchange(true, std::memory_order_acq_rel)) {
        return;
    }
    if (rescanThread_.joinable()) {
        rescanThread_.join();
    }
    bumpUiVersion();
    rescanThread_ = std::thread([this]() {
        const ModConfig cfgCopy = ConfigManager::instance().data();
        ScanResult      scanned = MusicScanner::scanAll(cfgCopy);
        applyScanResult(std::move(scanned));
        rescanning_.store(false, std::memory_order_release);
        bumpUiVersion();
    });
}

bool PlaylistManager::isRescanning() const noexcept
{
    return rescanning_.load(std::memory_order_acquire);
}

void PlaylistManager::rebuildPool()
{
    std::lock_guard lock(mutex_);
    rebuildPoolLocked();
    queueAllUncachedLocked();
    bumpUiVersion();
}

void PlaylistManager::rebuildPoolLocked()
{
    activePool_.clear();
    const auto& cfg = ConfigManager::instance();

    for (const auto& t : tracks_) {
        if (t.isMenuTrack) continue;
        if (t.packId == "vanilla" && !cfg.data().includeVanilla) continue;
        if (!cfg.isPackEnabled(t.packId)) continue;
        activePool_.push_back(t.id);
    }

    refillBagLocked();
}

void PlaylistManager::refillBagLocked()
{
    bag_    = activePool_;
    bagPos_ = 0;

    if (bag_.size() > 1 && ConfigManager::instance().data().shuffle) {
        std::shuffle(bag_.begin(), bag_.end(), rng_);
        if (nowPlaying_.hasTrack && bag_.front() == nowPlaying_.trackId) {
            std::swap(bag_.front(), bag_.back());
        }
    }
}

bool PlaylistManager::isTrackReady(uint32_t trackId) const
{
    std::lock_guard lock(mutex_);
    if (trackId >= trackReady_.size()) return false;
    return trackReady_[trackId] != 0;
}

bool PlaylistManager::isConverting() const
{
    std::lock_guard lock(mutex_);
    return workerActive_ || !convertQueue_.empty();
}

size_t PlaylistManager::getPendingConversions() const
{
    std::lock_guard lock(mutex_);
    return convertQueue_.size() + (workerActive_ ? 1u : 0u);
}

std::optional<std::string> PlaylistManager::onLoadMusicRequested(const char* originalPath, const GrmlHostApi* /*host*/)
{
    std::lock_guard lock(mutex_);
    const auto& cfg = ConfigManager::instance().data();

    if (!cfg.enabled) {
        nowPlaying_ = {};
        if (originalPath) {
            nowPlaying_.hasTrack = true;
            nowPlaying_.title    = originalPath;
            nowPlaying_.packName = "Vanilla";
        }
        bumpUiVersion();
        return std::nullopt;
    }

    const std::string lower     = originalPath ? wrsr::toLowerAscii(originalPath) : std::string{};
    const bool        isMenuReq = (lower.find("track1.") != std::string::npos);

    if (!pendingTrackId_.has_value() && isMenuReq && !cfg.replaceMenuTrack) {
        nowPlaying_ = {};
        for (const auto& t : tracks_) {
            if (t.isMenuTrack) {
                nowPlaying_.hasTrack    = true;
                nowPlaying_.trackId     = t.id;
                nowPlaying_.title       = t.title;
                nowPlaying_.packName    = t.packName;
                nowPlaying_.sourceType  = t.sourceType;
                nowPlaying_.ext         = t.ext;
                nowPlaying_.durationSec = t.durationSec;
                nowPlaying_.sampleRate  = t.sampleRate;
                nowPlaying_.channels    = t.channels;
                nowPlaying_.isMenuTrack = true;
                break;
            }
        }
        bumpUiVersion();
        return std::nullopt;
    }

    std::optional<uint32_t> chosenId;
    bool                    recordHistory = true;

    if (pendingTrackId_.has_value()) {
        if (*pendingTrackId_ < tracks_.size() && *pendingTrackId_ < trackReady_.size() && trackReady_[*pendingTrackId_] != 0) {
            chosenId      = *pendingTrackId_;
            recordHistory = false;
        }
        if (pendingRetries_ > 0) --pendingRetries_;
        if (pendingRetries_ == 0) pendingTrackId_.reset();
    } else if (!bag_.empty()) {
        // Pick the next already-ready track; never block on the main thread.
        for (size_t probe = 0; probe < bag_.size(); ++probe) {
            if (bagPos_ >= bag_.size()) refillBagLocked();
            const uint32_t cand = bag_[bagPos_++];
            if (cand < tracks_.size() && cand < trackReady_.size() && trackReady_[cand] != 0) {
                chosenId = cand;
                break;
            }
        }
    }

    // If all enabled tracks are still converting in background, fall back to the
    // vanilla/default song for this cycle; on the next song change they'll be ready.
    if (!chosenId.has_value() || *chosenId >= tracks_.size()) {
        nowPlaying_ = {};
        if (originalPath) {
            nowPlaying_.hasTrack = true;
            nowPlaying_.title    = originalPath;
            nowPlaying_.packName = "Vanilla (converting...)";
        }
        bumpUiVersion();
        return std::nullopt;
    }

    const TrackEntry& track = tracks_[*chosenId];
    if (recordHistory) {
        if (history_.empty() || history_.back() != track.id) {
            history_.push_back(track.id);
            if (history_.size() > 128) history_.erase(history_.begin());
        }
    }

    nowPlaying_.hasTrack    = true;
    nowPlaying_.trackId     = track.id;
    nowPlaying_.title       = track.title;
    nowPlaying_.packName    = track.packName;
    nowPlaying_.sourceType  = track.sourceType;
    nowPlaying_.ext         = track.ext;
    nowPlaying_.durationSec = track.durationSec;
    nowPlaying_.sampleRate  = track.sampleRate;
    nowPlaying_.channels    = track.channels;
    nowPlaying_.isMenuTrack = isMenuReq;
    bumpUiVersion();

    const std::string virtExt = needsTranscode(track) ? ".wav" : track.ext;
    return "music/" + std::string(kTokenPrefixA) + std::to_string(track.id) + virtExt;
}

void PlaylistManager::requestPrevious()
{
    std::lock_guard lock(mutex_);
    if (history_.size() >= 2) {
        history_.pop_back();
        pendingTrackId_ = history_.back();
        pendingRetries_ = 3;
    } else if (history_.size() == 1) {
        pendingTrackId_ = history_.back();
        pendingRetries_ = 3;
    }
}

void PlaylistManager::requestSpecific(uint32_t trackId)
{
    std::lock_guard lock(mutex_);
    if (trackId < tracks_.size() && trackId < trackReady_.size() && trackReady_[trackId] != 0) {
        pendingTrackId_ = trackId;
        pendingRetries_ = 3;
    }
}

bool PlaylistManager::resolveVirtualPathW(const wchar_t* path, wchar_t* outBuf, size_t cap)
{
    if (!path || !outBuf || cap == 0) return false;
    const wchar_t* marker = std::wcsstr(path, kTokenPrefixW);
    if (!marker) return false;

    const wchar_t* numStart = marker + std::wcslen(kTokenPrefixW);
    if (*numStart < L'0' || *numStart > L'9') return false;

    uint32_t id = 0;
    while (*numStart >= L'0' && *numStart <= L'9') {
        id = id * 10u + static_cast<uint32_t>(*numStart - L'0');
        ++numStart;
    }

    std::lock_guard lock(mutex_);
    if (id >= tracks_.size()) return false;
    if (pendingTrackId_.has_value() && *pendingTrackId_ == id) {
        pendingTrackId_.reset();
        pendingRetries_ = 0;
    }

    const TrackEntry&  track  = tracks_[id];
    const std::wstring target = needsTranscode(track)
        ? ((id < cachedWavPaths_.size() && !cachedWavPaths_[id].empty()) ? cachedWavPaths_[id] : getCachedWavPath(track))
        : track.fullPath;
    if (target.empty() || target.size() + 1 > cap) return false;

    std::wmemcpy(outBuf, target.c_str(), target.size() + 1);
    return true;
}

NowPlayingInfo PlaylistManager::getNowPlaying() const
{
    std::lock_guard lock(mutex_);
    return nowPlaying_;
}

std::vector<PackInfo> PlaylistManager::getPacksSnapshot() const
{
    std::lock_guard lock(mutex_);
    return packs_;
}

std::vector<TrackUiItem> PlaylistManager::getTracksUiSnapshot() const
{
    std::lock_guard lock(mutex_);
    std::vector<TrackUiItem> out;
    out.reserve(tracks_.size());
    for (size_t i = 0; i < tracks_.size(); ++i) {
        const bool ready = (i < trackReady_.size()) ? (trackReady_[i] != 0) : true;
        out.push_back({tracks_[i], ready});
    }
    return out;
}

size_t PlaylistManager::getActiveTrackCount() const
{
    std::lock_guard lock(mutex_);
    return activePool_.size();
}

size_t PlaylistManager::getTotalTrackCount() const
{
    std::lock_guard lock(mutex_);
    return tracks_.size();
}

size_t PlaylistManager::getSkippedVanillaDupes() const
{
    std::lock_guard lock(mutex_);
    return skippedVanillaDupes_;
}

} // namespace veb_klangwerk
