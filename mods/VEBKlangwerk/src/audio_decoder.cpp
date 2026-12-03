#include "audio_decoder.hpp"

#include <windows.h>

#define MA_NO_DEVICE_IO
#define MA_NO_THREADING
#define MA_NO_GENERATION
#define MINIAUDIO_IMPLEMENTATION

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif

#include "stb_vorbis.c"
#include "miniaudio.h"

#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

namespace veb_klangwerk {

namespace {

constexpr uint32_t kOutSampleRate = 44100;
constexpr uint16_t kOutChannels   = 2;
constexpr uint16_t kOutBits       = 16;
constexpr size_t   kWavHeaderSize = 44;

void writeWavHeader(uint8_t* dst, uint32_t dataBytes) noexcept
{
    const uint32_t riffSize   = 36u + dataBytes;
    const uint32_t fmtSize    = 16u;
    const uint16_t audioFmt   = 1u; // PCM
    const uint16_t blockAlign = static_cast<uint16_t>(kOutChannels * (kOutBits / 8u));
    const uint32_t byteRate   = kOutSampleRate * blockAlign;

    std::memcpy(dst + 0,  "RIFF", 4);
    std::memcpy(dst + 4,  &riffSize, 4);
    std::memcpy(dst + 8,  "WAVE", 4);
    std::memcpy(dst + 12, "fmt ", 4);
    std::memcpy(dst + 16, &fmtSize, 4);
    std::memcpy(dst + 20, &audioFmt, 2);
    std::memcpy(dst + 22, &kOutChannels, 2);
    std::memcpy(dst + 24, &kOutSampleRate, 4);
    std::memcpy(dst + 28, &byteRate, 4);
    std::memcpy(dst + 32, &blockAlign, 2);
    std::memcpy(dst + 34, &kOutBits, 2);
    std::memcpy(dst + 36, "data", 4);
    std::memcpy(dst + 40, &dataBytes, 4);
}

} // namespace

bool AudioDecoder::probeInfo(const std::wstring& path,
                             uint32_t&           outDurSec,
                             uint32_t&           outSampleRate,
                             uint16_t&           outChannels)
{
    outDurSec     = 0;
    outSampleRate = 0;
    outChannels   = 0;

    ma_decoder decoder{};
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_s16, 0, 0);
    if (ma_decoder_init_file_w(path.c_str(), &cfg, &decoder) != MA_SUCCESS) {
        return false;
    }

    outSampleRate = decoder.outputSampleRate;
    outChannels   = static_cast<uint16_t>(decoder.outputChannels);

    ma_uint64 totalFrames = 0;
    if (ma_decoder_get_length_in_pcm_frames(&decoder, &totalFrames) == MA_SUCCESS &&
        totalFrames > 0 && outSampleRate > 0) {
        outDurSec = static_cast<uint32_t>(totalFrames / outSampleRate);
    }

    ma_decoder_uninit(&decoder);

    if (outDurSec == 0 && outSampleRate > 0) {
        // miniaudio opens Vorbis via VFS callbacks in push mode, where
        // ma_decoder_get_length_in_pcm_frames() always returns 0.
        // Query stb_vorbis directly via pull-mode FILE* using _wfopen_s for Unicode paths.
        FILE* fp = nullptr;
        if (_wfopen_s(&fp, path.c_str(), L"rb") == 0 && fp != nullptr) {
            int         vorbisErr = 0;
            stb_vorbis* vorbis    = stb_vorbis_open_file(fp, FALSE, &vorbisErr, nullptr);
            if (vorbis != nullptr) {
                const unsigned int    totalSamples = stb_vorbis_stream_length_in_samples(vorbis);
                const stb_vorbis_info info         = stb_vorbis_get_info(vorbis);
                if (info.sample_rate > 0 && totalSamples > 0) {
                    outSampleRate = info.sample_rate;
                    outChannels   = static_cast<uint16_t>(info.channels);
                    outDurSec     = static_cast<uint32_t>(totalSamples / info.sample_rate);
                }
                stb_vorbis_close(vorbis);
            }
            fclose(fp);
        }
    }

    return outDurSec > 0;
}

bool AudioDecoder::decodeToWavFile(const std::wstring& srcPath,
                                   const std::wstring& dstWavPath,
                                   std::string&        outError)
{
    outError.clear();

    ma_decoder decoder{};
    ma_decoder_config cfg     = ma_decoder_config_init(ma_format_s16, kOutChannels, kOutSampleRate);
    const ma_result   initRes = ma_decoder_init_file_w(srcPath.c_str(), &cfg, &decoder);
    if (initRes != MA_SUCCESS) {
        outError = "ma_decoder_init_file_w failed (code " + std::to_string(static_cast<int>(initRes)) + ")";
        return false;
    }

    std::error_code ec;
    const std::filesystem::path dstPath(dstWavPath);
    std::filesystem::create_directories(dstPath.parent_path(), ec);

    const std::wstring tmpPath = dstWavPath + L".tmp";
    std::ofstream      out(tmpPath, std::ios::binary | std::ios::trunc);
    if (!out) {
        ma_decoder_uninit(&decoder);
        outError = "failed to open temp wav file for writing";
        return false;
    }

    uint8_t header[kWavHeaderSize]{};
    out.write(reinterpret_cast<const char*>(header), kWavHeaderSize);

    constexpr ma_uint64  kChunkFrames   = 16384;
    constexpr size_t     kBytesPerFrame = kOutChannels * (kOutBits / 8u);
    std::vector<uint8_t> chunk(static_cast<size_t>(kChunkFrames) * kBytesPerFrame);

    uint64_t totalDataBytes = 0;
    for (;;) {
        ma_uint64       framesRead = 0;
        const ma_result res        = ma_decoder_read_pcm_frames(&decoder, chunk.data(), kChunkFrames, &framesRead);
        if (framesRead > 0) {
            const size_t bytesRead = static_cast<size_t>(framesRead) * kBytesPerFrame;
            if (totalDataBytes + bytesRead > 0xFFFFFFFFull - kWavHeaderSize) {
                break;
            }
            out.write(reinterpret_cast<const char*>(chunk.data()), static_cast<std::streamsize>(bytesRead));
            totalDataBytes += bytesRead;
        }
        if (res != MA_SUCCESS || framesRead == 0) {
            break;
        }
    }

    ma_decoder_uninit(&decoder);

    if (totalDataBytes == 0 || !out.good()) {
        out.close();
        DeleteFileW(tmpPath.c_str());
        outError = (totalDataBytes == 0) ? "decoded 0 PCM frames" : "disk write error";
        return false;
    }

    writeWavHeader(header, static_cast<uint32_t>(totalDataBytes));
    out.seekp(0, std::ios::beg);
    out.write(reinterpret_cast<const char*>(header), kWavHeaderSize);
    out.close();

    if (!MoveFileExW(tmpPath.c_str(), dstWavPath.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmpPath.c_str());
        outError = "failed to move temp wav into cache";
        return false;
    }

    return true;
}

} // namespace veb_klangwerk
