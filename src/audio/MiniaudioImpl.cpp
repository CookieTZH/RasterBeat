// miniaudio implementation unit for RasterBeat's audio decoding.
//
// AudioEngine only needs miniaudio's decoder (WAV / MP3 / OGG Vorbis / FLAC);
// SDL3 owns the playback device and audio callback. Keep this translation unit
// separate from AudioEngine.cpp so the (large) miniaudio implementation is
// compiled once and never exposed through a public header.
//
// Feature switches trim compile time and dead code while keeping every decoder
// enabled (WAV, FLAC, MP3 and Vorbis cannot be disabled by these switches;
// MA_NO_DEVICE_IO / MA_NO_ENCODING / MA_NO_GENERATION / MA_NO_ENGINE /
// MA_NO_NODE_GRAPH / MA_NO_RESOURCE_MANAGER / MA_NO_THREADING only remove the
// device, encoder, waveform, engine and resource-manager APIs).
//
// OGG Vorbis: miniaudio has no built-in Vorbis decoder. Its Vorbis backend is
// only compiled when stb_vorbis's header has been included first
// (`STB_VORBIS_INCLUDE_STB_VORBIS_H`, see miniaudio.h "Vorbis" section). The
// official stb_vorbis.c is vendored at third_party/stb/stb_vorbis.c (public
// domain / MIT, see the license at the end of that file and
// third_party/licenses/stb-MIT.txt); add `third_party/stb` to the include path
// and use the official miniaudio recipe:
//   STB_VORBIS_HEADER_ONLY -> include stb_vorbis.c (header only)
//   MINIAUDIO_IMPLEMENTATION -> include miniaudio.h
//   -> include stb_vorbis.c again for its implementation.
// Without this, OGG files fail with MA_INVALID_FILE and the engine falls back
// to silence.

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#define MA_NO_DEVICE_IO
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_ENGINE
#define MA_NO_NODE_GRAPH
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_THREADING

#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#undef STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#include "audio/AudioDecoder.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace rb::audio_detail {
namespace {

// Safety cap: 20 minutes of 48 kHz stereo F32 (~460 MB worst case). Rhythm game
// tracks are far shorter; the cap only stops a corrupt/hostile header from
// causing an unbounded allocation.
constexpr std::uint64_t kMaxDecodedFrames = 20ull * 60ull * 48000ull;
constexpr ma_uint64 kReadChunkFrames = 2048;

std::string describeResult(ma_result result) {
    const char* text = ma_result_description(result);
    return text != nullptr ? std::string(text) : std::string("miniaudio error ") + std::to_string(static_cast<int>(result));
}

// UTF-8 conversion that never throws and never depends on the ANSI code page
// (path::string() would throw/lose characters for non-ASCII names on Windows).
std::string pathUtf8(const std::filesystem::path& path) {
    const std::u8string u8 = path.u8string();
    return std::string(u8.begin(), u8.end());
}

} // namespace

bool decodeAudioFile(const std::filesystem::path& path, DecodedAudio& out, std::string& error) {
    out.samples.clear();
    out.frames = 0;
    error.clear();

    if (path.empty()) {
        error = "Audio path is empty.";
        return false;
    }

    std::error_code ec;
    if (!std::filesystem::exists(path, ec) || ec) {
        error = "Audio file not found: " + pathUtf8(path);
        return false;
    }
    if (!std::filesystem::is_regular_file(path, ec) || ec) {
        error = "Audio path is not a regular file: " + pathUtf8(path);
        return false;
    }

    // Output format is exactly what AudioEngine's SDL stream expects.
    ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 2, 48000);
    ma_decoder decoder;
    ma_result result;
#ifdef _WIN32
    // Wide-character entry point so non-ASCII (e.g. Chinese) file paths work.
    result = ma_decoder_init_file_w(path.wstring().c_str(), &config, &decoder);
#else
    result = ma_decoder_init_file(path.string().c_str(), &config, &decoder);
#endif
    if (result != MA_SUCCESS) {
        error = "Cannot decode audio file \"" + pathUtf8(path.filename()) + "\": " + describeResult(result);
        return false;
    }

    // Length is only a hint used to reserve memory, never trusted for
    // correctness. For MP3, ma_decoder_get_length_in_pcm_frames() decodes the
    // whole file just to compute the length (miniaudio documents this as not
    // safe for time-critical callers), so only ask WAV/FLAC; Vorbis has no
    // exact length. MP3/OGG get a fixed reserve and grow as needed.
    ma_uint64 hintFrames = 0;
    std::string ext = pathUtf8(path.extension());
    std::transform(ext.begin(), ext.end(), ext.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (ext == ".wav" || ext == ".flac") {
        if (ma_decoder_get_length_in_pcm_frames(&decoder, &hintFrames) != MA_SUCCESS || hintFrames == 0) {
            hintFrames = 0;
        }
    }

    std::vector<float> samples;
    try {
        if (hintFrames > 0) {
            const std::uint64_t reserveFrames = std::min<std::uint64_t>(hintFrames, kMaxDecodedFrames);
            samples.reserve(static_cast<std::size_t>(reserveFrames * 2ull));
        } else {
            samples.reserve(static_cast<std::size_t>(48000ull * 90ull * 2ull));
        }

        // Decode through a small fixed stack buffer; the decoder converts from
        // its native format/rate/channels to F32 stereo 48 kHz on the fly.
        float chunk[kReadChunkFrames * 2];
        std::uint64_t totalFrames = 0;
        for (;;) {
            ma_uint64 framesRead = 0;
            result = ma_decoder_read_pcm_frames(&decoder, chunk, kReadChunkFrames, &framesRead);
            if (framesRead > 0) {
                if (totalFrames + framesRead > kMaxDecodedFrames) {
                    ma_decoder_uninit(&decoder);
                    error = "Audio file \"" + pathUtf8(path.filename()) +
                            "\" is longer than the 20 minute decoding limit.";
                    return false;
                }
                samples.insert(samples.end(), chunk, chunk + static_cast<std::size_t>(framesRead * 2ull));
                totalFrames += framesRead;
            }
            if (result != MA_SUCCESS) {
                // miniaudio only returns MA_AT_END when zero frames were read;
                // a non-success code that still handed over frames is a real
                // error, not a clean end of stream.
                if (result == MA_AT_END && framesRead == 0) break;
                ma_decoder_uninit(&decoder);
                error = "Error while decoding audio file \"" + pathUtf8(path.filename()) + "\": " + describeResult(result);
                return false;
            }
            // A successful read with zero frames means end of stream.
            if (framesRead == 0) break;
        }
    } catch (...) {
        ma_decoder_uninit(&decoder);
        error = "Out of memory while decoding audio file \"" + pathUtf8(path.filename()) + "\".";
        return false;
    }

    ma_decoder_uninit(&decoder);

    if (samples.empty() || (samples.size() % 2u) != 0u) {
        error = "Audio file \"" + pathUtf8(path.filename()) + "\" contains no decodable audio frames.";
        return false;
    }

    out.frames = static_cast<std::uint64_t>(samples.size() / 2u);
    out.samples = std::move(samples);
    return true;
}

} // namespace rb::audio_detail
