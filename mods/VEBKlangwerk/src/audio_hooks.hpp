#pragma once

#include <cstdint>

struct GrmlHostApi;

namespace veb_klangwerk {

class AudioHooks {
public:
    static AudioHooks& instance();

    bool install(const GrmlHostApi* host);
    void shutdown();

    bool isInstalled() const noexcept { return installed_; }
    bool isPaused() const noexcept;
    bool isPlaying() const;

    // Player controls for F9 UI
    void playNext();
    void playPrevious();
    void playTrack(uint32_t trackId);
    void togglePause();
    void stop();

private:
    AudioHooks() = default;

    bool installed_ = false;
    bool paused_    = false;
};

} // namespace veb_klangwerk
