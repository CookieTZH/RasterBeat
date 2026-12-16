#pragma once

// Internal decoding helper shared by AudioEngine.cpp and MiniaudioImpl.cpp.
// Not part of the public AudioEngine API; only AudioEngine includes this.

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace rb::audio_detail {

// Decoded audio, always 48 kHz stereo interleaved F32 (the AudioEngine stream
// format). `frames` is the number of stereo frames; samples.size() == frames*2
// on success.
struct DecodedAudio {
    std::vector<float> samples;
    std::uint64_t frames = 0;
};

// Decode a WAV / MP3 / OGG Vorbis / FLAC file with miniaudio into 48 kHz stereo
// F32. Never throws; on failure returns false and fills `error` (the output is
// left empty). Missing files, unsupported/corrupt data and audio longer than
// the internal safety cap all report false.
bool decodeAudioFile(const std::filesystem::path& path, DecodedAudio& out, std::string& error);

} // namespace rb::audio_detail
