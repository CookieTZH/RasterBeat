#include "audio/AudioEngine.hpp"

#include "audio/AudioDecoder.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <utility>
#include <vector>

namespace rb {
namespace {

constexpr double kSampleRateD = 48000.0;
constexpr int kChannels = 2;
constexpr int kFrameBytes = kChannels * static_cast<int>(sizeof(float)); // F32 stereo = 8 bytes
constexpr int kChunkFrames = 1024;
constexpr double kEndedEpsilon = 1e-9;

// Number of 48 kHz input frames the device has consumed. `submittedBytes` is
// every byte the callback has pushed into the SDL stream (audio + trailing
// silence); `queuedBytes` is SDL_GetAudioStreamQueued() in the same input
// format. Their difference is exactly the input data SDL has pulled out of the
// stream, i.e. the audio clock's source of truth.
std::uint64_t consumedFrames(std::uint64_t submittedBytes, int queuedBytes) {
    const std::uint64_t queued = queuedBytes > 0 ? static_cast<std::uint64_t>(queuedBytes) : 0ull;
    if (queued >= submittedBytes) return 0ull;
    return (submittedBytes - queued) / static_cast<std::uint64_t>(kFrameBytes);
}

std::string pathToUtf8(const std::filesystem::path& path) {
    const std::u8string u8 = path.u8string();
    return std::string(u8.begin(), u8.end());
}

} // namespace

// All mutable audio state lives here. The audio callback (SDL audio thread) and
// the control methods both touch the fields below; access is serialized by the
// SDL stream lock (`SDL_LockAudioStream`). SDL holds that same lock while
// running the callback, so the callback must never lock it again.
//
// `lifecycle` is a reader/writer lock for object lifetime: `songTime()` takes a
// shared lock for the short time it needs the stream, while init/shutdown/load/
// startAt/stop/pause/resume take it exclusively. The audio thread never touches
// `lifecycle`, so there is no lock-order cycle (lifecycle -> stream lock ->
// device lock, and the audio thread only holds device/stream locks).
struct AudioEngine::Impl {
    // --- lifetime / handle -------------------------------------------------
    mutable std::shared_mutex lifecycle;
    std::atomic<SDL_AudioStream*> stream{nullptr};
    std::atomic<bool> initialized{false};
    std::atomic<bool> loaded{false};
    std::atomic<bool> fallback{false};
    std::atomic<double> duration{0.0};
    std::atomic<float> volume{1.0f};

    // --- control state (guarded by stream lock + lifecycle) ----------------
    std::atomic<State> state{State::Stopped};
    double baseTime = 0.0;        // song time at the current clock anchor
    std::int64_t anchorFrames = 0; // consumed frames at the anchor (resume)
    double frozenTime = 0.0;      // song time while paused / stopped

    // --- shared with the audio callback (guarded by the stream lock) -------
    std::vector<float> pcm;        // interleaved stereo F32 @ 48 kHz
    std::uint64_t pcmFrames = 0;   // number of stereo frames in `pcm`
    std::uint64_t cursor = 0;      // next PCM frame the callback will emit
    std::uint64_t submittedBytes = 0; // bytes pushed into the SDL stream since startAt
    std::vector<float> scratch;    // 2 * kChunkFrames floats, preallocated; never resized in the callback

    // --- diagnostics -------------------------------------------------------
    mutable std::mutex errorMutex;
    std::string error;

    void setError(std::string message) {
        std::lock_guard<std::mutex> lock(errorMutex);
        error = std::move(message);
    }

    std::string getError() const {
        std::lock_guard<std::mutex> lock(errorMutex);
        return error;
    }

    // These helpers assume the caller holds `lifecycle` or is the callback;
    // the stream pointer itself never changes while `lifecycle` is held.
    void lockStream(SDL_AudioStream* s) const {
        if (s != nullptr) SDL_LockAudioStream(s);
    }
    void unlockStream(SDL_AudioStream* s) const {
        if (s != nullptr) SDL_UnlockAudioStream(s);
    }

    // Song time from the audio frames the device has consumed. Caller must hold
    // the stream lock (or be sure the callback is idle) and `s` must be valid.
    double playingTimeLocked(SDL_AudioStream* s) const {
        const std::uint64_t consumed = consumedFrames(submittedBytes, SDL_GetAudioStreamQueued(s));
        std::int64_t delta = static_cast<std::int64_t>(consumed) - anchorFrames;
        if (delta < 0) delta = 0; // defensive: the clock must never run backwards
        const double t = baseTime + static_cast<double>(delta) / kSampleRateD;
        return t >= 0.0 ? t : 0.0;
    }

    // Pause the device outside the stream lock: SDL_PauseAudioStreamDevice may
    // take the device lock, and the audio thread holds device -> stream locks,
    // so calling it while holding the stream lock could deadlock.
    static void pauseDevice(SDL_AudioStream* s) {
        if (s != nullptr) SDL_PauseAudioStreamDevice(s);
    }

    // Freeze the clock, drop queued audio and move to Stopped. Holds `lifecycle`
    // via the caller. Leaves the device paused. Idempotent.
    void stopInternal() {
        SDL_AudioStream* s = stream.load(std::memory_order_acquire);
        if (s == nullptr) {
            state.store(State::Stopped, std::memory_order_release);
            frozenTime = 0.0;
            return;
        }
        if (state.load(std::memory_order_acquire) == State::Playing) pauseDevice(s);

        lockStream(s);
        double frozen = frozenTime;
        if (state.load(std::memory_order_acquire) == State::Playing) {
            // The device is paused and the stream lock is held, so the consumed
            // frame count is stable here.
            frozen = playingTimeLocked(s);
        }
        SDL_ClearAudioStream(s);
        cursor = 0;
        submittedBytes = 0;
        anchorFrames = 0;
        baseTime = frozen;
        frozenTime = frozen;
        state.store(State::Stopped, std::memory_order_release);
        unlockStream(s);
    }

    // Fill `additional_amount` bytes of the SDL stream with PCM or silence.
    // Runs on the audio thread while SDL holds the stream lock: no locking, no
    // allocation, no blocking, bounded stack/member memory only.
    void fill(SDL_AudioStream* s, int additionalAmount) {
        const float gain = volume.load(std::memory_order_relaxed);
        float* scratchPtr = scratch.data();
        const float* pcmPtr = pcm.data();
        const std::uint64_t frameCount = pcmFrames;

        int remaining = additionalAmount;
        while (remaining > 0) {
            const int bytes = std::min(remaining, kChunkFrames * kFrameBytes);
            const int chunkFrames = bytes / kFrameBytes;
            const int tailBytes = bytes - chunkFrames * kFrameBytes;
            const std::uint64_t savedCursor = cursor;

            for (int i = 0; i < chunkFrames; ++i) {
                float left = 0.0f;
                float right = 0.0f;
                if (cursor < frameCount) {
                    left = pcmPtr[cursor * 2ull];
                    right = pcmPtr[cursor * 2ull + 1ull];
                    ++cursor;
                }
                scratchPtr[static_cast<std::size_t>(i) * 2ull] = left * gain;
                scratchPtr[static_cast<std::size_t>(i) * 2ull + 1ull] = right * gain;
            }
            if (tailBytes > 0) {
                std::memset(reinterpret_cast<char*>(scratchPtr) + static_cast<std::size_t>(chunkFrames) * kFrameBytes,
                    0, static_cast<std::size_t>(tailBytes));
            }

            // Count the bytes only if they actually entered the stream; the
            // clock must never count frames that SDL never received.
            if (!SDL_PutAudioStreamData(s, scratchPtr, bytes)) {
                cursor = savedCursor;
                break;
            }
            submittedBytes += static_cast<std::uint64_t>(bytes);
            remaining -= bytes;
        }
    }

    static void SDLCALL callback(void* userdata, SDL_AudioStream* s, int additionalAmount, int /*totalAmount*/) {
        auto* self = static_cast<Impl*>(userdata);
        if (self == nullptr || s == nullptr || additionalAmount <= 0) return;
        self->fill(s, additionalAmount);
    }
};

AudioEngine::AudioEngine() noexcept : impl_(std::make_unique<Impl>()) {}

AudioEngine::~AudioEngine() {
    shutdown();
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

bool AudioEngine::init() {
    Impl& d = *impl_;
    std::unique_lock<std::shared_mutex> life(d.lifecycle);
    if (d.initialized.load(std::memory_order_acquire)) return true;

    if ((SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) == 0) {
        d.setError("SDL audio subsystem is not initialized; call SDL_InitSubSystem(SDL_INIT_AUDIO) before AudioEngine::init()");
        return false;
    }

    SDL_AudioSpec spec;
    SDL_zero(spec);
    spec.format = SDL_AUDIO_F32;
    spec.channels = static_cast<int>(kChannels);
    spec.freq = static_cast<int>(kSampleRateD);

    d.scratch.assign(static_cast<std::size_t>(kChunkFrames) * 2ull, 0.0f);
    SDL_AudioStream* s = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, &Impl::callback, &d);
    if (s == nullptr) {
        d.scratch.clear();
        d.scratch.shrink_to_fit();
        d.setError(std::string("Cannot open the default audio playback device: ") + SDL_GetError());
        return false;
    }

    d.stream.store(s, std::memory_order_release);
    d.pcm.clear();
    d.pcm.shrink_to_fit();
    d.pcmFrames = 0;
    d.cursor = 0;
    d.submittedBytes = 0;
    d.anchorFrames = 0;
    d.baseTime = 0.0;
    d.frozenTime = 0.0;
    d.duration.store(0.0);
    d.loaded.store(false);
    d.fallback.store(false);
    d.state.store(State::Stopped, std::memory_order_release);
    d.initialized.store(true, std::memory_order_release);
    d.setError({});
    return true;
}

void AudioEngine::shutdown() {
    Impl& d = *impl_;
    std::unique_lock<std::shared_mutex> life(d.lifecycle);
    SDL_AudioStream* s = d.stream.load(std::memory_order_acquire);
    if (s != nullptr) {
        // Pause first so the callback is idle, then destroy the stream (which
        // also closes the device opened by SDL_OpenAudioDeviceStream and waits
        // for the audio thread). Only then is it safe to free the PCM.
        SDL_PauseAudioStreamDevice(s);
        SDL_DestroyAudioStream(s);
        d.stream.store(nullptr, std::memory_order_release);
    }
    d.pcm.clear();
    d.pcm.shrink_to_fit();
    d.scratch.clear();
    d.scratch.shrink_to_fit();
    d.pcmFrames = 0;
    d.cursor = 0;
    d.submittedBytes = 0;
    d.anchorFrames = 0;
    d.baseTime = 0.0;
    d.frozenTime = 0.0;
    d.duration.store(0.0);
    d.loaded.store(false);
    d.fallback.store(false);
    d.state.store(State::Stopped, std::memory_order_release);
    d.initialized.store(false, std::memory_order_release);
    d.setError({});
}

// ---------------------------------------------------------------------------
// Loading
// ---------------------------------------------------------------------------

bool AudioEngine::load(const std::filesystem::path& audioPath, double fallbackDurationSec) {
    Impl& d = *impl_;
    std::unique_lock<std::shared_mutex> life(d.lifecycle);
    SDL_AudioStream* s = d.stream.load(std::memory_order_acquire);
    if (s == nullptr || !d.initialized.load(std::memory_order_acquire)) {
        d.setError("AudioEngine::load called before a successful init()");
        return false;
    }
    if (!std::isfinite(fallbackDurationSec) || fallbackDurationSec < 0.0) fallbackDurationSec = 0.0;

    // load() is only valid while stopped; stop the current playback first so
    // the device is paused and the callback cannot touch pcm while we swap it.
    d.stopInternal();

    audio_detail::DecodedAudio decoded;
    std::string decodeError;
    const bool decodedOk = audio_detail::decodeAudioFile(audioPath, decoded, decodeError);

    std::vector<float> newPcm;
    std::uint64_t newFrames = 0;
    double newDuration = 0.0;
    bool newFallback = false;
    std::string newError;

    if (decodedOk && decoded.frames > 0 && !decoded.samples.empty()) {
        newPcm = std::move(decoded.samples);
        newFrames = decoded.frames;
        newDuration = static_cast<double>(newFrames) / kSampleRateD;
    } else {
        // Silent fallback: the callback emits zeros; the clock still advances
        // with the frames consumed by the audio device for fallbackDurationSec.
        newFallback = true;
        newDuration = fallbackDurationSec;
        newError = !decodedOk ? decodeError : std::string("Audio file contains no decodable frames: ") + pathToUtf8(audioPath);
        if (newError.empty()) newError = "Audio decode failed; using silent fallback.";
    }

    d.lockStream(s);
    d.pcm = std::move(newPcm);
    d.pcmFrames = newFrames;
    d.cursor = 0;
    d.submittedBytes = 0;
    d.anchorFrames = 0;
    d.baseTime = 0.0;
    d.frozenTime = 0.0;
    d.state.store(State::Stopped, std::memory_order_release);
    d.unlockStream(s);

    d.duration.store(newDuration);
    d.fallback.store(newFallback);
    d.loaded.store(true);
    if (newFallback)
        d.setError(newError);
    else
        d.setError({});
    return true;
}

// ---------------------------------------------------------------------------
// Transport
// ---------------------------------------------------------------------------

bool AudioEngine::startAt(double songTimeSec) {
    Impl& d = *impl_;
    std::unique_lock<std::shared_mutex> life(d.lifecycle);
    SDL_AudioStream* s = d.stream.load(std::memory_order_acquire);
    if (s == nullptr || !d.initialized.load(std::memory_order_acquire)) {
        d.setError("AudioEngine::startAt called before a successful init()");
        return false;
    }
    if (!std::isfinite(songTimeSec)) {
        d.setError("AudioEngine::startAt requires a finite song time");
        return false;
    }
    double t = songTimeSec < 0.0 ? 0.0 : songTimeSec;

    // Start at the PCM frame matching t (clamped to the decoded media). Past
    // the end (or with no media) the callback emits silence and the clock
    // still starts at exactly t and advances with consumed frames.
    std::uint64_t startFrame = 0;
    if (d.pcmFrames > 0 && t > 0.0) {
        const double frame = std::floor(t * kSampleRateD + 0.5);
        if (frame >= static_cast<double>(d.pcmFrames))
            startFrame = d.pcmFrames;
        else if (frame > 0.0)
            startFrame = static_cast<std::uint64_t>(frame);
    }

    const State previousState = d.state.load(std::memory_order_acquire);
    const bool wasPlaying = previousState == State::Playing;

    // Resume the device *before* touching the stream state. If the device
    // cannot be resumed, the engine is left exactly as it was (Paused keeps
    // its frozen position, Stopped stays Stopped) as promised by the header.
    if (!wasPlaying && !SDL_ResumeAudioStreamDevice(s)) {
        d.setError(std::string("SDL_ResumeAudioStreamDevice failed: ") + SDL_GetError());
        return false;
    }

    d.lockStream(s);
    if (!SDL_ClearAudioStream(s)) {
        d.unlockStream(s);
        if (!wasPlaying) Impl::pauseDevice(s); // restore the previous paused/stopped device
        d.setError(std::string("SDL_ClearAudioStream failed: ") + SDL_GetError());
        return false;
    }
    d.cursor = startFrame;
    d.submittedBytes = 0;
    d.anchorFrames = 0;
    d.baseTime = t;
    d.frozenTime = t;
    d.state.store(State::Playing, std::memory_order_release);
    d.unlockStream(s);

    // A successful startAt/resume does not clear lastError: a silent fallback
    // reported by load() (or a previous failure) must stay visible to the app.
    return true;
}

void AudioEngine::stop() {
    Impl& d = *impl_;
    std::unique_lock<std::shared_mutex> life(d.lifecycle);
    if (d.state.load(std::memory_order_acquire) == State::Stopped) return;
    d.stopInternal();
}

void AudioEngine::pause() {
    Impl& d = *impl_;
    std::unique_lock<std::shared_mutex> life(d.lifecycle);
    if (d.state.load(std::memory_order_acquire) != State::Playing) return;
    SDL_AudioStream* s = d.stream.load(std::memory_order_acquire);
    if (s == nullptr) {
        d.state.store(State::Paused, std::memory_order_release);
        return;
    }
    // Stop the audio thread first; then snapshot the clock under the stream
    // lock so consumed-frame accounting is stable.
    Impl::pauseDevice(s);
    d.lockStream(s);
    const double frozen = d.playingTimeLocked(s);
    d.frozenTime = frozen;
    d.baseTime = frozen;
    d.state.store(State::Paused, std::memory_order_release);
    d.unlockStream(s);
}

void AudioEngine::resume() {
    Impl& d = *impl_;
    std::unique_lock<std::shared_mutex> life(d.lifecycle);
    if (d.state.load(std::memory_order_acquire) != State::Paused) return;
    SDL_AudioStream* s = d.stream.load(std::memory_order_acquire);
    if (s == nullptr) return;

    // Re-anchor at the current consumed-frame count: any frames SDL pulled
    // while pausing are absorbed here so the clock continues from exactly the
    // frozen time rather than jumping.
    d.lockStream(s);
    const std::uint64_t consumed = consumedFrames(d.submittedBytes, SDL_GetAudioStreamQueued(s));
    d.baseTime = d.frozenTime;
    d.anchorFrames = static_cast<std::int64_t>(consumed);
    d.state.store(State::Playing, std::memory_order_release);
    d.unlockStream(s);

    if (!SDL_ResumeAudioStreamDevice(s)) {
        d.setError(std::string("SDL_ResumeAudioStreamDevice failed: ") + SDL_GetError());
        d.lockStream(s);
        d.state.store(State::Paused, std::memory_order_release);
        d.unlockStream(s);
        return;
    }
    // Like startAt(), a successful resume leaves lastError untouched (it may
    // describe a silent fallback from load()).
}

// ---------------------------------------------------------------------------
// Queries
// ---------------------------------------------------------------------------

bool AudioEngine::isPlaying() const noexcept {
    return impl_->initialized.load(std::memory_order_acquire) &&
           impl_->state.load(std::memory_order_acquire) == State::Playing;
}

bool AudioEngine::isPaused() const noexcept {
    return impl_->initialized.load(std::memory_order_acquire) &&
           impl_->state.load(std::memory_order_acquire) == State::Paused;
}

bool AudioEngine::isStopped() const noexcept {
    return !impl_->initialized.load(std::memory_order_acquire) ||
           impl_->state.load(std::memory_order_acquire) == State::Stopped;
}

AudioEngine::State AudioEngine::state() const noexcept {
    if (!impl_->initialized.load(std::memory_order_acquire)) return State::Stopped;
    return impl_->state.load(std::memory_order_acquire);
}

bool AudioEngine::ended() const {
    const double total = duration();
    if (!(total > 0.0)) return false;
    return songTime() >= total - kEndedEpsilon;
}

double AudioEngine::songTime() const {
    const Impl& d = *impl_;
    std::shared_lock<std::shared_mutex> life(d.lifecycle);
    SDL_AudioStream* s = d.stream.load(std::memory_order_acquire);
    if (s == nullptr) return d.frozenTime; // not initialized: no clock can run

    SDL_LockAudioStream(s);
    double t;
    if (d.state.load(std::memory_order_acquire) == State::Playing)
        t = d.playingTimeLocked(s);
    else
        t = d.frozenTime;
    SDL_UnlockAudioStream(s);
    return t;
}

double AudioEngine::duration() const {
    return impl_->duration.load(std::memory_order_acquire);
}

void AudioEngine::setVolume(float v) {
    if (std::isnan(v)) v = 0.0f;
    v = std::clamp(v, 0.0f, 1.0f);
    impl_->volume.store(v, std::memory_order_relaxed);
}

float AudioEngine::volume() const {
    return impl_->volume.load(std::memory_order_relaxed);
}

std::string AudioEngine::lastError() const {
    return impl_->getError();
}

bool AudioEngine::initialized() const noexcept {
    return impl_->initialized.load(std::memory_order_acquire);
}

bool AudioEngine::usingFallback() const noexcept {
    return impl_->fallback.load(std::memory_order_acquire);
}

bool AudioEngine::loaded() const noexcept {
    return impl_->loaded.load(std::memory_order_acquire);
}

} // namespace rb
