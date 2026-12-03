#pragma once

#include <cstdint>
#include <string>

namespace veb_klangwerk {

class AudioDecoder {
public:
    /// Probes duration and native format of an .mp3 or .ogg file without decoding all PCM frames.
    /// Returns false if the file is 0-byte, unreadable, or unsupported/corrupted.
    static bool probeInfo(const std::wstring& path,
                          uint32_t&           outDurSec,
                          uint32_t&           outSampleRate,
                          uint16_t&           outChannels);

    /// Streams and decodes an .mp3 or .ogg file directly to a 44.1 kHz, 16-bit stereo
    /// RIFF WAVE file at `dstWavPath` (writing to a `.tmp` file first and atomically renaming).
    /// Peak memory usage is ~256 KB. Returns false on failure.
    static bool decodeToWavFile(const std::wstring& srcPath,
                                const std::wstring& dstWavPath,
                                std::string&        outError);
};

} // namespace veb_klangwerk
