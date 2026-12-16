#pragma once

// RasterBeat audio master clock.
//
// AudioEngine owns the one and only gameplay clock. Song time is derived from
// the number of 48 kHz stereo F32 frames that the audio device has actually
// consumed from the stream:
//
//   songTime = startTime + (submittedFrames - queuedFrames) / 48000
//
// No wall clock (SDL_GetTicks, QPC, std::chrono, ...) is ever used to advance
// gameplay time. The SDL audio callback pushes decoded PCM (or silence) on
// demand; the device's consumption of those frames is the clock.
//
// Typical usage (all control calls from the main/game thread):
//
//   SDL_InitSubSystem(SDL_INIT_AUDIO);          // caller owns SDL init/quit
//   rb::AudioEngine audio;
//   if (!audio.init()) { show error using audio.lastError(); }
//   audio.setVolume(0.8f);
//   if (!audio.load(songPath, chartFallbackSeconds)) { ... }   // state: Stopped, clock 0
//   audio.startAt(0.0);                          // state: Playing, clock starts at 0
//   ...
//   double t = audio.songTime();                 // audio-clock time for GameSession
//   ...
//   audio.pause(); ... audio.resume();           // clock freezes / continues
//   audio.stop();                                // clock frozen at the current value
//   audio.shutdown();                            // also done by the destructor
//
// Threading: `songTime()`, `isPlaying()`, `isPaused()`, `ended()`, `duration()`,
// `volume()` and `lastError()` are safe to call from any thread. `init()`,
// `shutdown()`, `load()`, `startAt()`, `stop()`, `pause()`, `resume()` and
// `setVolume()` are meant to be called from one control thread at a time (they
// serialize against the audio callback through the SDL stream lock).

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace rb {

class AudioEngine {
public:
    enum class State : std::uint8_t {
        Stopped = 0,
        Playing = 1,
        Paused = 2,
    };

    static constexpr int kSampleRate = 48000;
    static constexpr int kChannels = 2;

    AudioEngine() noexcept;
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;
    AudioEngine(AudioEngine&&) = delete;
    AudioEngine& operator=(AudioEngine&&) = delete;

    // Open the default playback device and create an F32 / stereo / 48 kHz
    // stream. The caller must already have initialized SDL's audio subsystem
    // (SDL_InitSubSystem(SDL_INIT_AUDIO)); AudioEngine never calls SDL_Init or
    // SDL_Quit and does not touch video/OpenGL.
    //
    // Returns false if the device cannot be opened. In that case the engine
    // stays uninitialized and no clock runs: songTime() is 0 and startAt()
    // returns false. The reason is available from lastError(). Calling init()
    // again after a failure retries.
    bool init();

    // Pause and release the stream/device and free decoded PCM. Safe to call
    // repeatedly and when init() failed. Does not call SDL_Quit.
    void shutdown();

    // Load and decode a WAV / MP3 / OGG Vorbis / FLAC file into 48 kHz stereo
    // F32 PCM. Must be called while stopped (load() itself stops the current
    // playback first). Always resets the clock to 0 and leaves the engine in
    // State::Stopped.
    //
    // If the file is missing or cannot be decoded, load() succeeds with a
    // silent fallback: the callback emits silence and the clock still advances
    // through the audio device for `fallbackDurationSec` seconds (and beyond,
    // so results can be shown). Detect this with usingFallback(); lastError()
    // describes the failure. `fallbackDurationSec` is clamped to >= 0.
    //
    // Returns false only when the engine is not initialized or is shutting
    // down; on false the previous media (if any) is left untouched.
    bool load(const std::filesystem::path& audioPath, double fallbackDurationSec);

    // Start playback at the given song time, clearing any queued audio.
    // Valid in Stopped, Paused and Playing states; in Playing it seeks.
    //   * 0 <= songTimeSec <= duration(): audio starts at the matching frame and
    //     the clock starts at exactly songTimeSec.
    //   * songTimeSec > duration(): silence is emitted and the clock starts at
    //     songTimeSec, still advancing with consumed frames (useful when the
    //     chart runs past the audio).
    //   * songTimeSec < 0 is clamped to 0.
    // Returns false (and leaves the state unchanged) if the engine is not
    // initialized, the time is not finite, or the device cannot be resumed.
    bool startAt(double songTimeSec);

    // Stop playback and freeze the clock at its current value: after stop(),
    // songTime() keeps returning the time at which playback was stopped (it
    // does not advance and does not reset to 0). Queued audio is discarded and
    // the device is paused. No-op if already stopped. Use load() or startAt()
    // to reset the clock.
    void stop();

    // Freeze the clock and pause the device. No-op unless playing. The frozen
    // time is exactly the songTime() observed at the pause; resume() continues
    // from it.
    void pause();

    // Resume after pause(), continuing from the frozen time. No-op unless
    // paused. If the device cannot be resumed the engine stays paused and
    // lastError() is set.
    void resume();

    [[nodiscard]] bool isPlaying() const noexcept;
    [[nodiscard]] bool isPaused() const noexcept;
    [[nodiscard]] bool isStopped() const noexcept;
    [[nodiscard]] State state() const noexcept;

    // True once the playhead has reached the media duration during playback,
    // i.e. duration() > 0 && songTime() >= duration(). Playback is not
    // stopped by reaching the end: the callback keeps emitting silence and
    // songTime() keeps advancing past duration() so the game can finish its
    // results screen. While paused/stopped this reflects the frozen time.
    // Always false when duration() is 0 (nothing loaded / zero fallback).
    [[nodiscard]] bool ended() const;

    // Song time in seconds, derived only from audio frames consumed by the
    // device. While playing it is monotonically non-decreasing, begins exactly
    // at the startAt() argument, and keeps increasing past the end of the
    // media (silence). While paused or stopped it returns the frozen value.
    // Returns 0 before the first startAt().
    [[nodiscard]] double songTime() const;

    // Media duration in seconds: decoded audio length, or fallbackDurationSec
    // when the silent fallback is in use. 0 when nothing is loaded.
    [[nodiscard]] double duration() const;

    // Real-time output volume, clamped to [0, 1]. Applied in the audio callback
    // to each chunk, so changes take effect on the next callback (~milliseconds).
    void setVolume(float v);
    [[nodiscard]] float volume() const;

    // Human-readable reason for the most recent failure: device open failure,
    // decode failure in fallback mode, a failed startAt/resume, ... Empty when
    // there is nothing to report. Cleared by a successful init()/load() (with
    // real audio), shutdown(), and by the next failure overwriting it. A
    // successful startAt()/resume()/pause()/stop() does NOT clear it, so the
    // silent-fallback reason set by load() remains visible while playing.
    // Thread-safe.
    [[nodiscard]] std::string lastError() const;

    // ---- Small additive helpers (not required by the original interface) ----
    [[nodiscard]] bool initialized() const noexcept;
    // True when load() succeeded with silent fallback PCM (missing/undecodable
    // file or empty audio). Cleared by the next successful decode or shutdown().
    [[nodiscard]] bool usingFallback() const noexcept;
    // True when load() has completed (real audio or silence fallback).
    [[nodiscard]] bool loaded() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace rb
