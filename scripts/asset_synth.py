"""Original synthwave / electronic demo tracks for RasterBeat.

Everything here is synthesised from scratch with numpy: additive oscillators,
noise-based drums, FM bells and a small stereo mixer. No samples, loops or
third-party music are used. The three songs are rendered to stereo float
buffers and written as 16-bit WAV by generate_assets.py, which then encodes
them to OGG Vorbis with ffmpeg.
"""

from __future__ import annotations

import numpy as np

from asset_common import SAMPLE_RATE as SR, song_by_id

TWO_PI = 2.0 * np.pi


# ---------------------------------------------------------------------------
# Small DSP helpers
# ---------------------------------------------------------------------------

def _n(seconds: float) -> int:
    return max(1, int(round(seconds * SR)))


def _axis(n: int) -> np.ndarray:
    return np.arange(n, dtype=np.float64) / SR


def midi_hz(midi: float) -> float:
    return 440.0 * (2.0 ** ((midi - 69.0) / 12.0))


def beat_sec(beat: float, bpm: float) -> float:
    return beat * 60.0 / bpm


def _adsr(n: int, attack: float, decay: float, sustain: float, release: float) -> np.ndarray:
    env = np.ones(n)
    a = min(n, max(1, int(attack * SR)))
    env[:a] *= np.linspace(0.0, 1.0, a)
    if decay > 0.0:
        env *= sustain + (1.0 - sustain) * np.exp(-_axis(n) / decay)
    r = min(n, max(1, int(release * SR)))
    env[-r:] *= np.linspace(1.0, 0.0, r)
    return env


def _saw(freq: float, n: int, harmonics: int = 14, phase: float = 0.0) -> np.ndarray:
    t = _axis(n)
    y = np.zeros(n)
    for k in range(1, harmonics + 1):
        if k * freq > 0.45 * SR:
            break
        y += np.sin(TWO_PI * k * freq * t + phase * k) / k
    return y * (2.0 / np.pi)


def _square(freq: float, n: int, harmonics: int = 11, phase: float = 0.0) -> np.ndarray:
    t = _axis(n)
    y = np.zeros(n)
    for k in range(1, harmonics + 1, 2):
        if k * freq > 0.45 * SR:
            break
        y += np.sin(TWO_PI * k * freq * t + phase * k) / k
    return y * (4.0 / np.pi)


def _highpass(x: np.ndarray, width: int = 16) -> np.ndarray:
    kernel = np.ones(width) / width
    return x - np.convolve(x, kernel, mode="same")


def _noise(rng: np.random.Generator, n: int) -> np.ndarray:
    return rng.standard_normal(n)


# ---------------------------------------------------------------------------
# Instruments (all original synthesis recipes)
# ---------------------------------------------------------------------------

def kick(amp: float = 1.0) -> np.ndarray:
    n = _n(0.42)
    t = _axis(n)
    freq = 46.0 + 118.0 * np.exp(-t * 28.0)
    phase = TWO_PI * np.cumsum(freq) / SR
    y = np.sin(phase) * np.exp(-t * 8.2) + 0.16 * np.sin(2.0 * phase) * np.exp(-t * 18.0)
    y *= _adsr(n, 0.001, 0.0, 1.0, 0.05)
    return np.tanh(y * 1.35) * 0.9 * amp


def soft_kick(amp: float = 1.0) -> np.ndarray:
    n = _n(0.34)
    t = _axis(n)
    freq = 52.0 + 70.0 * np.exp(-t * 24.0)
    phase = TWO_PI * np.cumsum(freq) / SR
    y = np.sin(phase) * np.exp(-t * 11.0)
    y *= _adsr(n, 0.002, 0.0, 1.0, 0.06)
    return y * 0.72 * amp


def snare(rng: np.random.Generator, amp: float = 1.0) -> np.ndarray:
    n = _n(0.32)
    t = _axis(n)
    noise = _highpass(_noise(rng, n), 10)
    y = noise * np.exp(-t * 23.0) * 0.9
    y += 0.55 * np.sin(TWO_PI * 183.0 * t) * np.exp(-t * 31.0)
    y += 0.28 * np.sin(TWO_PI * 331.0 * t) * np.exp(-t * 42.0)
    y *= _adsr(n, 0.001, 0.0, 1.0, 0.035)
    return y * 0.42 * amp


def clap(rng: np.random.Generator, amp: float = 1.0) -> np.ndarray:
    n = _n(0.38)
    t = _axis(n)
    noise = _highpass(_noise(rng, n), 9)
    env = np.zeros(n)
    for delay in (0.0, 0.012, 0.026):
        k = int(delay * SR)
        if k >= n:
            continue
        seg = np.exp(-_axis(n - k) * 36.0) * 0.95
        env[k:] = np.maximum(env[k:], seg)
    env = np.maximum(env, np.exp(-t * 12.0) * 0.55)
    env *= _adsr(n, 0.001, 0.0, 1.0, 0.04)
    return noise * env * 0.32 * amp


def hat(rng: np.random.Generator, open_: bool = False, amp: float = 1.0) -> np.ndarray:
    n = _n(0.30 if open_ else 0.075)
    t = _axis(n)
    noise = _highpass(_highpass(_noise(rng, n), 6), 8)
    env = np.exp(-t * (11.0 if open_ else 72.0))
    env *= _adsr(n, 0.0005, 0.0, 1.0, 0.05 if open_ else 0.012)
    return noise * env * 0.21 * amp


def crash(rng: np.random.Generator, amp: float = 1.0) -> np.ndarray:
    n = _n(1.9)
    t = _axis(n)
    noise = _highpass(_highpass(_noise(rng, n), 7), 7)
    env = np.exp(-t * 2.5) * _adsr(n, 0.002, 0.0, 1.0, 0.5)
    return noise * env * 0.22 * amp


def rim(rng: np.random.Generator, amp: float = 1.0) -> np.ndarray:
    n = _n(0.09)
    t = _axis(n)
    y = np.sin(TWO_PI * 1040.0 * t) * np.exp(-t * 90.0) + 0.5 * np.sin(TWO_PI * 1560.0 * t) * np.exp(-t * 120.0)
    y += 0.35 * _highpass(_noise(rng, n), 4) * np.exp(-t * 160.0)
    return y * 0.34 * amp


def riser(rng: np.random.Generator, duration: float, amp: float = 1.0) -> np.ndarray:
    n = _n(duration)
    t = _axis(n)
    noise = _highpass(_noise(rng, n), 5)
    env = (t / max(duration, 1e-6)) ** 2.2
    env *= _adsr(n, 0.05, 0.0, 1.0, 0.04)
    tone = np.sin(TWO_PI * (220.0 + 440.0 * (t / duration) ** 2) * t) * 0.18
    return (noise * 0.5 + tone) * env * 0.24 * amp


def sub_drop(amp: float = 1.0) -> np.ndarray:
    n = _n(1.4)
    t = _axis(n)
    freq = 38.0 + 80.0 * np.exp(-t * 7.0)
    y = np.sin(TWO_PI * np.cumsum(freq) / SR) * np.exp(-t * 2.6)
    y *= _adsr(n, 0.004, 0.0, 1.0, 0.25)
    return np.tanh(y * 1.2) * 0.5 * amp


def bass_note(midi: float, dur: float, amp: float = 1.0, drive: float = 1.35, bright: int = 6) -> np.ndarray:
    n = _n(dur)
    f = midi_hz(midi)
    t = _axis(n)
    y = 0.86 * np.sin(TWO_PI * f * t) + 0.44 * _saw(f, n, harmonics=bright)
    y += 0.16 * _saw(f * 2.0, n, harmonics=3)
    env = _adsr(n, 0.006, 0.09, 0.74, 0.045)
    y *= env
    return np.tanh(y * drive) * 0.42 * amp


def pad_chord(
    midis: list[int],
    dur: float,
    amp: float = 1.0,
    bright: int = 7,
    detune: float = 0.0045,
    attack: float = 0.28,
    release: float = 0.55,
) -> np.ndarray:
    n = _n(dur)
    t = _axis(n)
    left = np.zeros(n)
    right = np.zeros(n)
    for m in midis:
        f = midi_hz(m)
        for d, pan in ((detune, 0.25), (-detune, 0.75), (0.0, 0.5)):
            v = _saw(f * (1.0 + d), n, harmonics=bright, phase=m * 0.37 + d * 500.0)
            v = v * (1.0 + 0.10 * np.sin(TWO_PI * 0.17 * t + m * 0.7))
            left += v * np.cos(pan * np.pi / 2.0)
            right += v * np.sin(pan * np.pi / 2.0)
    env = _adsr(n, attack, 0.0, 1.0, release)
    env *= 0.88 + 0.12 * np.sin(TWO_PI * 0.11 * t + 0.3)
    scale = amp * 0.135 / max(1, len(midis))
    return np.stack([left * env * scale, right * env * scale], axis=1)


def pluck(midi: float, dur: float = 0.28, amp: float = 1.0, harmonics: int = 6, decay: float = 15.0) -> np.ndarray:
    n = _n(dur)
    t = _axis(n)
    f = midi_hz(midi)
    y = np.zeros(n)
    for k in range(1, harmonics + 1):
        if k * f > 0.45 * SR:
            break
        y += np.sin(TWO_PI * k * f * t + 0.2 * k) / k * np.exp(-t * decay * (0.65 + 0.32 * k))
    env = _adsr(n, 0.004, 0.0, 1.0, 0.03)
    return y * env * 0.36 * amp


def bell(midi: float, dur: float = 0.9, amp: float = 1.0, index: float = 2.0, ratio: float = 2.0, decay: float = 3.4) -> np.ndarray:
    n = _n(dur)
    t = _axis(n)
    f = midi_hz(midi)
    mod = index * np.exp(-t * decay * 1.5) * np.sin(TWO_PI * f * ratio * t)
    y = np.sin(TWO_PI * f * t + mod)
    y += 0.34 * np.sin(TWO_PI * f * 2.0 * t + 0.5 * mod) * np.exp(-t * decay * 1.5)
    y += 0.16 * np.sin(TWO_PI * f * 3.0 * t) * np.exp(-t * decay * 2.4)
    env = np.exp(-t * decay) * _adsr(n, 0.004, 0.0, 1.0, 0.09)
    return y * env * 0.30 * amp


def lead_note(
    midi: float,
    dur: float,
    amp: float = 1.0,
    wave: str = "saw",
    harmonics: int = 9,
    vibrato: float = 0.0,
    attack: float = 0.012,
    release: float = 0.07,
) -> np.ndarray:
    n = _n(dur)
    t = _axis(n)
    f0 = midi_hz(midi)
    if vibrato > 0.0:
        freq = f0 * (1.0 + vibrato * np.sin(TWO_PI * 5.1 * t + 0.4))
        phase = TWO_PI * np.cumsum(freq) / SR
        if wave == "square":
            y = np.zeros(n)
            for k in range(1, harmonics + 1, 2):
                if k * f0 > 0.45 * SR:
                    break
                y += np.sin(k * phase + 0.13 * k) / k
            y *= 4.0 / np.pi
        else:
            y = np.zeros(n)
            for k in range(1, harmonics + 1):
                if k * f0 > 0.45 * SR:
                    break
                y += np.sin(k * phase + 0.13 * k) / k
            y *= 2.0 / np.pi
    elif wave == "square":
        y = _square(f0, n, harmonics=harmonics)
    elif wave == "soft":
        y = 0.72 * np.sin(TWO_PI * f0 * t) + 0.40 * _saw(f0, n, harmonics=6)
    else:
        y = _saw(f0, n, harmonics=harmonics)
    env = _adsr(n, attack, 0.11, 0.68, release)
    return y * env * 0.30 * amp


# ---------------------------------------------------------------------------
# Stereo mixer
# ---------------------------------------------------------------------------

class Mix:
    def __init__(self, duration: float):
        self.n = _n(duration)
        self.left = np.zeros(self.n)
        self.right = np.zeros(self.n)
        self.energy: dict[str, float] = {}

    def add(self, start: float, sig: np.ndarray, gain: float = 1.0, pan: float = 0.5, stem: str = "misc") -> None:
        i0 = int(round(start * SR))
        if i0 >= self.n or i0 < 0:
            return
        if sig.ndim == 1:
            m = min(self.n - i0, sig.shape[0])
            if m <= 0:
                return
            s = sig[:m] * gain
            self.left[i0:i0 + m] += s * np.cos(pan * np.pi / 2.0)
            self.right[i0:i0 + m] += s * np.sin(pan * np.pi / 2.0)
            self.energy[stem] = self.energy.get(stem, 0.0) + float(np.sum(s * s))
        else:
            m = min(self.n - i0, sig.shape[0])
            if m <= 0:
                return
            s = sig[:m] * gain
            self.left[i0:i0 + m] += s[:, 0]
            self.right[i0:i0 + m] += s[:, 1]
            self.energy[stem] = self.energy.get(stem, 0.0) + float(np.sum(s * s))

    def add_echo(
        self,
        start: float,
        sig: np.ndarray,
        gain: float,
        delay: float,
        pan: float = 0.5,
        stem: str = "lead",
        feedback: float = 0.34,
    ) -> None:
        self.add(start, sig, gain=gain, pan=pan, stem=stem)
        self.add(start + delay, sig, gain=gain * feedback, pan=0.28 if pan >= 0.5 else 0.72, stem=stem)
        self.add(start + delay * 2.0, sig, gain=gain * feedback * feedback, pan=0.72 if pan >= 0.5 else 0.28, stem=stem)

    def master(self, peak: float = 0.92, fade_in: float = 0.02, fade_out: float = 1.1, debug: bool = False) -> np.ndarray:
        y = np.stack([self.left, self.right], axis=1).astype(np.float64)
        y -= y.mean(axis=0, keepdims=True)
        # Soft saturation: normalise, drive into tanh, then scale to target peak.
        current = float(np.max(np.abs(y))) + 1e-9
        y = y / current * 1.35
        y = np.tanh(y) / np.tanh(1.35)
        y *= peak
        fi = max(1, int(fade_in * SR))
        y[:fi] *= np.linspace(0.0, 1.0, fi)[:, None]
        fo = max(1, int(fade_out * SR))
        y[-fo:] *= np.linspace(1.0, 0.0, fo)[:, None] ** 1.4
        if debug:
            total = self.n
            rms = sum(self.energy.values()) / max(1, total) / 2.0
            print(f"    mix rms={np.sqrt(rms):.3f} peak={np.max(np.abs(y)):.3f}")
            for key in sorted(self.energy):
                val = self.energy[key] / max(1, total) / 2.0
                print(f"      {key:6s} rms={np.sqrt(val):.3f}")
        return y.astype(np.float32)

    def duration(self) -> float:
        return self.n / SR


# ---------------------------------------------------------------------------
# Song 1: Neon Raster — 120 BPM, D minor, synthwave
# ---------------------------------------------------------------------------

def _neon_raster() -> np.ndarray:
    bpm = 120.0
    beat = 60.0 / bpm
    total = 36.0
    mix = Mix(total)
    rng = np.random.default_rng(20261216)
    roots = [38, 34, 41, 36]  # Dm, Bb, F, C
    chords = [[50, 57, 62, 65], [46, 53, 58, 62], [53, 57, 60, 65], [48, 55, 60, 64]]
    arps = []
    for ch in chords:
        t = [m + 12 for m in ch]
        arps.append([t[0], t[1], t[2], t[3], t[2], t[3], t[1], t[2]])

    def bs(b: float) -> float:
        return b * beat

    # --- rhythm section -----------------------------------------------------
    for bar in range(18):
        c = bar % 4
        b0 = bar * 4
        if bar < 2:
            section = 0  # intro
        elif bar < 4:
            section = 1  # lift
        elif bar < 8:
            section = 2  # verse
        elif bar < 12:
            section = 3  # chorus
        elif bar < 14:
            section = 4  # breakdown
        else:
            section = 5  # final chorus

        # Pad
        pad_gain = {0: 0.85, 1: 0.95, 2: 0.75, 3: 0.82, 4: 1.05, 5: 0.88}[section]
        mix.add(bs(b0), pad_chord(chords[c], 4 * beat + 0.24, bright=9 if section == 4 else 7,
                                  attack=0.3, release=0.6), gain=pad_gain, stem="pad")

        # Kick
        if section == 0:
            kick_steps = [0, 2]
        elif section == 4:
            kick_steps = []
        else:
            kick_steps = [0, 1, 2, 3]
        for q in kick_steps:
            mix.add(bs(b0 + q), kick(), gain=0.92, stem="kick")

        # Snare / clap
        if section in (1, 2, 3, 5):
            for q in (1, 3):
                mix.add(bs(b0 + q), snare(rng), gain=0.62 if section == 1 else 0.82, stem="snare")
        if section in (3, 5):
            for q in (1, 3):
                mix.add(bs(b0 + q), clap(rng), gain=0.78, pan=0.52, stem="clap")
        if section == 4:
            mix.add(bs(b0 + 1), rim(rng), gain=0.8, pan=0.58, stem="snare")
            mix.add(bs(b0 + 3), rim(rng), gain=0.8, pan=0.42, stem="snare")

        # Hats
        if section in (0, 1, 4):
            for q in (0.0, 0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 3.5):
                mix.add(bs(b0 + q), hat(rng), gain=0.62 if section != 4 else 0.5, pan=0.56, stem="hat")
        else:
            for q in (0.25, 0.75, 1.25, 1.75, 2.25, 2.75, 3.25, 3.75):
                mix.add(bs(b0 + q), hat(rng), gain=0.52, pan=0.58, stem="hat")
            for q in (0.5, 1.5, 2.5, 3.5):
                mix.add(bs(b0 + q), hat(rng, open_=True), gain=0.62, pan=0.42, stem="hat")

        # Crash on section changes
        if bar in (4, 8, 14):
            mix.add(bs(b0), crash(rng), gain=0.85, pan=0.5, stem="crash")

        # Fills
        if bar == 7:
            for i in range(4):
                mix.add(bs(30 + 0.25 * i), snare(rng), gain=0.28 + 0.1 * i, stem="snare")
        if bar == 13:
            for i in range(8):
                mix.add(bs(54 + 0.25 * i), snare(rng), gain=0.26 + 0.075 * i, stem="snare")

        # Bass
        root = roots[c]
        if section == 0:
            for q in (0.0, 2.0):
                mix.add(bs(b0 + q), bass_note(root, 2 * beat * 0.9), gain=0.82, stem="bass")
        elif section == 4:
            mix.add(bs(b0), bass_note(root, 4 * beat * 0.94, bright=8), gain=0.95, stem="bass")
        else:
            pattern = [0, 0, 0, 12, 0, 0, 12, 7]
            for i, off in enumerate(pattern):
                mix.add(bs(b0 + 0.5 * i), bass_note(root + off, 0.5 * beat * 0.86, drive=1.5),
                        gain=0.84, stem="bass")

        # Arp
        tones = arps[c]
        if section in (3, 5):
            for i in range(16):
                mix.add(bs(b0 + 0.25 * i), pluck(tones[i % 8] + 12, dur=0.24, harmonics=6, decay=17.0),
                        gain=0.56, pan=0.27 if i % 2 == 0 else 0.73, stem="arp")
        elif section == 4:
            for i in range(8):
                mix.add(bs(b0 + 0.5 * i), bell(tones[i % 8] + 12, dur=0.8, index=1.7, ratio=2.0, decay=3.2),
                        gain=0.70, pan=0.32 if i % 2 == 0 else 0.68, stem="arp")
        else:
            for i in range(8):
                mix.add(bs(b0 + 0.5 * i), pluck(tones[i % 8], dur=0.23, harmonics=6, decay=17.0),
                        gain=0.54, pan=0.27 if i % 2 == 0 else 0.73, stem="arp")

    # --- lead melodies ------------------------------------------------------
    verse_mel = [
        (0, 74, 0.5), (0.5, 77, 0.5), (1, 81, 1.0), (2, 79, 0.5), (2.5, 77, 1.0), (3.5, 74, 0.5),
        (4, 77, 0.5), (4.5, 74, 0.5), (5, 70, 1.0), (6, 74, 0.5), (6.5, 77, 1.0), (7.5, 79, 0.5),
        (8, 81, 0.5), (8.5, 79, 0.5), (9, 77, 1.0), (10, 72, 0.5), (10.5, 77, 0.5), (11, 79, 1.0),
        (12, 76, 0.5), (12.5, 79, 0.5), (13, 84, 1.0), (14, 81, 0.5), (14.5, 79, 1.0), (15.5, 76, 0.5),
    ]
    chorus_mel = [
        (0, 81, 0.5), (0.5, 84, 0.5), (1, 81, 0.5), (1.5, 79, 0.5), (2, 77, 1.0), (3, 74, 0.5), (3.5, 77, 0.5),
        (4, 74, 0.5), (4.5, 77, 0.5), (5, 79, 0.5), (5.5, 82, 0.5), (6, 81, 1.0), (7, 77, 1.0),
        (8, 79, 0.5), (8.5, 81, 0.5), (9, 84, 0.5), (9.5, 81, 0.5), (10, 77, 1.0), (11, 79, 0.5), (11.5, 81, 0.5),
        (12, 79, 0.5), (12.5, 76, 0.5), (13, 79, 1.0), (14, 84, 0.5), (14.5, 81, 0.5), (15, 79, 1.0),
    ]
    break_mel = [(0, 81, 1.0), (1, 79, 1.0), (2, 77, 1.0), (3, 74, 1.0),
                 (4, 77, 1.0), (5, 79, 1.0), (6, 81, 1.5), (7.5, 84, 0.5)]

    def play_lead(melody, start_beat: float, gain: float, wave: str = "saw", echo: float = 0.375) -> None:
        for off, midi, dur in melody:
            t = bs(start_beat + off)
            length = dur * beat * 0.9
            note = lead_note(midi, length, wave=wave, harmonics=9, vibrato=0.0035 if wave == "soft" else 0.002)
            mix.add_echo(t, note, gain, echo, pan=0.5, stem="lead")

    play_lead(verse_mel, 16, 0.86, wave="saw")
    play_lead(chorus_mel, 32, 1.0, wave="saw")
    play_lead(break_mel, 48, 0.95, wave="soft", echo=0.5)
    play_lead(chorus_mel, 56, 1.04, wave="saw")

    # Final bar: a held high note + shimmer.
    final_note = lead_note(86, 2.6 * beat, wave="saw", harmonics=9, vibrato=0.002)
    mix.add_echo(bs(68), final_note, 0.7, 0.375, pan=0.5, stem="lead")
    mix.add(bs(68), pluck(86, dur=1.6, harmonics=8, decay=3.5), gain=0.32, pan=0.3, stem="arp")
    mix.add(bs(68.75), pluck(93, dur=1.6, harmonics=8, decay=3.5), gain=0.28, pan=0.7, stem="arp")

    return mix.master(debug=True)


# ---------------------------------------------------------------------------
# Song 2: Glass Current — 140 BPM, A minor, glassy arps and bells
# ---------------------------------------------------------------------------

def _glass_current() -> np.ndarray:
    bpm = 140.0
    beat = 60.0 / bpm
    total = 36.0
    mix = Mix(total)
    rng = np.random.default_rng(140_2026)
    roots = [45, 41, 36, 43]  # Am, F, C, G
    chords = [[57, 60, 64, 69], [53, 57, 60, 65], [48, 55, 60, 64], [55, 59, 62, 67]]
    arps = []
    for ch in chords:
        t = [m + 12 for m in ch]
        arps.append([t[0], t[1], t[2], t[3], t[2], t[1], t[2], t[3]])

    def bs(b: float) -> float:
        return b * beat

    for bar in range(21):
        c = bar % 4
        b0 = bar * 4
        if bar < 4:
            section = 0  # intro
        elif bar < 8:
            section = 1  # verse
        elif bar < 12:
            section = 2  # build
        elif bar < 18:
            section = 3  # chorus
        else:
            section = 4  # outro

        # Pad
        pad_gain = {0: 1.0, 1: 0.72, 2: 0.82, 3: 0.9, 4: 1.0}[section]
        mix.add(bs(b0), pad_chord(chords[c], 4 * beat + 0.24, bright=8 if section == 3 else 7,
                                  attack=0.34, release=0.65, detune=0.006),
                gain=pad_gain, stem="pad")

        # Kick / percussion
        if section == 0:
            if bar >= 2:
                mix.add(bs(b0), soft_kick(), gain=0.8, stem="kick")
                mix.add(bs(b0 + 2), soft_kick(), gain=0.7, stem="kick")
            for q in (0.0, 0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 3.5):
                mix.add(bs(b0 + q), hat(rng), gain=0.34, pan=0.56, stem="hat")
            if bar == 3:
                for q in (1, 3):
                    mix.add(bs(b0 + q), rim(rng), gain=0.7, pan=0.55, stem="snare")
        elif section == 1:
            for q in (0.0, 2.0):
                mix.add(bs(b0 + q), soft_kick(), gain=0.86, stem="kick")
            for q in (1, 3):
                mix.add(bs(b0 + q), rim(rng), gain=0.75, pan=0.55, stem="snare")
                mix.add(bs(b0 + q), clap(rng), gain=0.34, pan=0.5, stem="clap")
            for q in (0.0, 0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 3.5):
                mix.add(bs(b0 + q), hat(rng), gain=0.5, pan=0.58, stem="hat")
            for q in (0.25, 0.75, 1.25, 1.75, 2.25, 2.75, 3.25, 3.75):
                mix.add(bs(b0 + q), hat(rng), gain=0.24, pan=0.44, stem="hat")
        elif section == 2:
            for q in (0, 1, 2, 3):
                mix.add(bs(b0 + q), soft_kick(), gain=0.9, stem="kick")
            for q in (1, 3):
                mix.add(bs(b0 + q), clap(rng), gain=0.72, pan=0.52, stem="clap")
                mix.add(bs(b0 + q), snare(rng), gain=0.34, stem="snare")
            for q in (0.5, 1.5, 2.5, 3.5):
                mix.add(bs(b0 + q), hat(rng, open_=True), gain=0.55, pan=0.42, stem="hat")
            for q in (0.25, 0.75, 1.25, 1.75, 2.25, 2.75, 3.25, 3.75):
                mix.add(bs(b0 + q), hat(rng), gain=0.45, pan=0.6, stem="hat")
        elif section == 3:
            for q in (0, 1, 2, 3):
                mix.add(bs(b0 + q), kick(), gain=0.88, stem="kick")
            for q in (1, 3):
                mix.add(bs(b0 + q), clap(rng), gain=0.82, pan=0.52, stem="clap")
                mix.add(bs(b0 + q), snare(rng), gain=0.44, stem="snare")
            for q in (0.5, 1.5, 2.5, 3.5):
                mix.add(bs(b0 + q), hat(rng, open_=True), gain=0.62, pan=0.42, stem="hat")
            for q in (0.25, 0.75, 1.25, 1.75, 2.25, 2.75, 3.25, 3.75):
                mix.add(bs(b0 + q), hat(rng), gain=0.52, pan=0.6, stem="hat")
        else:
            for q in (0.0,):
                mix.add(bs(b0 + q), soft_kick(), gain=0.72, stem="kick")
            for q in (0.0, 0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 3.5):
                mix.add(bs(b0 + q), hat(rng), gain=0.3, pan=0.56, stem="hat")

        if bar in (4, 8, 12, 16):
            mix.add(bs(b0), crash(rng), gain=0.72 if bar != 12 else 0.9, pan=0.5, stem="crash")
        if bar == 11:
            for i in range(8):
                mix.add(bs(44 + 0.25 * i), snare(rng), gain=0.22 + 0.06 * i, stem="snare")

        # Bass
        root = roots[c]
        if section in (0, 4):
            mix.add(bs(b0), bass_note(root, 4 * beat * 0.94, bright=7, drive=1.1), gain=0.9, stem="bass")
        elif section == 1:
            pattern = [0, 0, 0, 12, 0, 0, 12, 7]
            for i, off in enumerate(pattern):
                mix.add(bs(b0 + 0.5 * i), bass_note(root + off, 0.5 * beat * 0.86, drive=1.15),
                        gain=0.74, stem="bass")
        else:
            pattern = [0, 0, 0, 12, 0, 0, 12, 7]
            for i, off in enumerate(pattern):
                mix.add(bs(b0 + 0.5 * i), bass_note(root + off, 0.5 * beat * 0.86, drive=1.35),
                        gain=0.86, stem="bass")

        # Arp
        tones = arps[c]
        if section == 0:
            for i in range(8):
                mix.add(bs(b0 + 0.5 * i), bell(tones[i % 8] + 12, dur=0.7, index=1.5, ratio=2.0, decay=3.8),
                        gain=0.52, pan=0.3 if i % 2 == 0 else 0.7, stem="arp")
        elif section == 4:
            for i in range(8):
                mix.add(bs(b0 + 0.5 * i), bell(tones[i % 8] + 12, dur=0.9, index=1.5, ratio=2.0, decay=3.2),
                        gain=0.58, pan=0.3 if i % 2 == 0 else 0.7, stem="arp")
        else:
            g = 0.5 if section == 1 else 0.62
            for i in range(16):
                mix.add(bs(b0 + 0.25 * i), pluck(tones[i % 8] + 12, dur=0.25, harmonics=5, decay=18.0),
                        gain=g, pan=0.26 if i % 2 == 0 else 0.74, stem="arp")

    # --- bell / lead melodies ----------------------------------------------
    motif = [
        (0, 81, 0.75), (0.75, 84, 0.75), (1.5, 83, 0.5), (2, 81, 1.0), (3, 79, 0.5), (3.5, 76, 0.5),
        (4, 77, 0.75), (4.75, 81, 0.75), (5.5, 84, 0.5), (6, 81, 1.0), (7, 79, 0.5), (7.5, 77, 0.5),
        (8, 76, 0.75), (8.75, 79, 0.75), (9.5, 84, 0.5), (10, 83, 1.0), (11, 79, 1.0),
        (12, 79, 0.75), (12.75, 83, 0.75), (13.5, 86, 0.5), (14, 83, 1.0), (15, 79, 1.0),
    ]
    outro_motif = [(8, 76, 0.75), (8.75, 79, 0.75), (9.5, 84, 0.5), (10, 83, 1.0), (11, 79, 1.0),
                   (12, 79, 0.75), (12.75, 83, 0.75), (13.5, 86, 0.5), (14, 83, 1.0), (15, 79, 1.0)]

    def play_bells(melody, start_beat: float, gain: float, octave: int = 0) -> None:
        for off, midi, dur in melody:
            t = bs(start_beat + off)
            note = bell(midi + octave, dur=dur * beat + 0.55, index=1.9, ratio=2.0, decay=3.0)
            mix.add_echo(t, note, gain, 0.32, pan=0.42, stem="bell")

    def play_lead(melody, start_beat: float, gain: float, echo: float = 0.32) -> None:
        for off, midi, dur in melody:
            t = bs(start_beat + off)
            note = lead_note(midi, dur * beat * 0.9, wave="soft", vibrato=0.004, harmonics=7, attack=0.02, release=0.09)
            mix.add_echo(t, note, gain, echo, pan=0.52, stem="lead")

    play_bells(motif, 16, 0.78)            # verse: bells carry the melody
    play_lead(motif, 32, 0.9)              # build: soft lead + bells doubling
    play_bells(motif, 32, 0.42)
    play_lead(motif, 48, 1.0)              # chorus: lead + bells
    play_bells(motif, 48, 0.5)
    play_lead([(o, m, d) for (o, m, d) in motif if o < 8], 64, 1.0)
    play_bells([(o, m, d) for (o, m, d) in motif if o < 8], 64, 0.5)
    play_bells(outro_motif, 72, 0.76)      # outro: bells alone over the pad
    play_bells([(0, 81, 1.5), (1.5, 84, 1.5), (3, 88, 2.0)], 72, 0.42, octave=12)

    return mix.master(debug=True)


# ---------------------------------------------------------------------------
# Song 3: Signal Horizon — 160 BPM, E minor, driving
# ---------------------------------------------------------------------------

def _signal_horizon() -> np.ndarray:
    bpm = 160.0
    beat = 60.0 / bpm
    total = 36.0
    mix = Mix(total)
    rng = np.random.default_rng(160_2026)
    roots = [40, 36, 43, 38]  # Em, C, G, D
    chords = [[52, 55, 59, 64], [48, 52, 55, 60], [55, 59, 62, 67], [50, 54, 57, 62]]
    arps = []
    for ch in chords:
        t = [m + 12 for m in ch]
        arps.append([t[0], t[1], t[2], t[3], t[2], t[1], t[2], t[3]])

    def bs(b: float) -> float:
        return b * beat

    for bar in range(24):
        c = 0 if bar == 23 else bar % 4
        b0 = bar * 4
        if bar < 4:
            section = 0  # intro
        elif bar < 8:
            section = 1  # verse
        elif bar < 12:
            section = 2  # build
        elif bar < 16:
            section = 3  # chorus
        elif bar < 20:
            section = 4  # break
        elif bar < 23:
            section = 5  # final chorus
        else:
            section = 6  # outro bar

        # Pad
        pad_gain = {0: 0.82, 1: 0.68, 2: 0.76, 3: 0.82, 4: 0.95, 5: 0.84, 6: 0.9}[section]
        mix.add(bs(b0), pad_chord(chords[c], 4 * beat + 0.22, bright=9 if section in (4, 5) else 7,
                                  attack=0.26, release=0.5), gain=pad_gain, stem="pad")

        # Kick
        if section == 0:
            kick_steps = [0, 1, 2, 3] if bar >= 1 else [0, 2]
        elif section == 4:
            kick_steps = [0, 2.5]
        elif section == 6:
            kick_steps = []
        else:
            kick_steps = [0, 1, 2, 3]
        for q in kick_steps:
            mix.add(bs(b0 + q), kick(), gain=0.9, stem="kick")

        # Snare / clap
        if section in (1, 2, 3, 5):
            for q in (1, 3):
                mix.add(bs(b0 + q), snare(rng), gain=0.8 if section != 2 else 0.66, stem="snare")
                if section in (3, 5) or (section == 2 and bar >= 10):
                    mix.add(bs(b0 + q), clap(rng), gain=0.82, pan=0.52, stem="clap")
        if section == 4:
            mix.add(bs(b0 + 2), snare(rng), gain=0.85, stem="snare")
            mix.add(bs(b0 + 2), clap(rng), gain=0.55, pan=0.52, stem="clap")
            mix.add(bs(b0 + 0.75), rim(rng), gain=0.6, pan=0.62, stem="snare")
            mix.add(bs(b0 + 3.25), rim(rng), gain=0.55, pan=0.38, stem="snare")
        if section == 6:
            for q in (1, 3):
                mix.add(bs(b0 + q), snare(rng), gain=0.5, stem="snare")

        # Hats
        if section in (0, 1, 2, 3, 5):
            for q in (0.25, 0.75, 1.25, 1.75, 2.25, 2.75, 3.25, 3.75):
                mix.add(bs(b0 + q), hat(rng), gain=0.54, pan=0.58, stem="hat")
            if section != 0:
                for q in (0.5, 1.5, 2.5, 3.5):
                    mix.add(bs(b0 + q), hat(rng, open_=True), gain=0.58, pan=0.42, stem="hat")
        elif section == 4:
            for q in (0.0, 0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 3.5):
                mix.add(bs(b0 + q), hat(rng), gain=0.46, pan=0.56, stem="hat")
        else:
            for q in (0.0, 0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 3.5):
                mix.add(bs(b0 + q), hat(rng), gain=0.36, pan=0.56, stem="hat")

        # Crashes / riser / fills
        if bar in (4, 8, 12, 16, 20):
            mix.add(bs(b0), crash(rng), gain=0.9 if bar in (12, 20) else 0.68, pan=0.5, stem="crash")
        if bar == 11:
            for i in range(8):
                mix.add(bs(44 + 0.25 * i), snare(rng), gain=0.26 + 0.07 * i, stem="snare")
        if bar == 19:
            for i in range(8):
                mix.add(bs(78 + 0.25 * i), snare(rng), gain=0.24 + 0.075 * i, stem="snare")
        if bar == 7:
            for i in range(4):
                mix.add(bs(30 + 0.25 * i), snare(rng), gain=0.26 + 0.09 * i, stem="snare")

        # Bass
        root = roots[c]
        if section in (0, 4, 6):
            for q in (0.0, 2.0):
                dur = 4 * beat * 0.93 if section == 6 else 2 * beat * 0.9
                if section == 6:
                    mix.add(bs(b0), bass_note(root, 4 * beat * 0.93, bright=7, drive=1.15), gain=0.92, stem="bass")
                else:
                    mix.add(bs(b0 + q), bass_note(root, dur, bright=7, drive=1.15), gain=0.82, stem="bass")
        elif section == 1:
            pattern = [0, 0, 0, 12, 0, 0, 12, 7]
            for i, off in enumerate(pattern):
                mix.add(bs(b0 + 0.5 * i), bass_note(root + off, 0.5 * beat * 0.85, drive=1.35, bright=6),
                        gain=0.86, stem="bass")
        else:
            pattern = [0, 0, 12, 0, 0, 0, 12, 0, 0, 0, 12, 0, 0, 7, 12, 7]
            for i, off in enumerate(pattern):
                mix.add(bs(b0 + 0.25 * i), bass_note(root + off, 0.25 * beat * 0.86, drive=1.55, bright=7),
                        gain=0.88, stem="bass")

        # Arp
        tones = arps[c]
        if section == 4:
            for i in range(8):
                mix.add(bs(b0 + 0.5 * i), bell(tones[i % 8] + 12, dur=0.8, index=1.8, ratio=2.0, decay=3.4),
                        gain=0.68, pan=0.3 if i % 2 == 0 else 0.7, stem="arp")
        elif section == 6:
            for i in range(8):
                mix.add(bs(b0 + 0.5 * i), bell(tones[i % 8] + 12, dur=1.0, index=1.8, ratio=2.0, decay=2.6),
                        gain=0.56, pan=0.3 if i % 2 == 0 else 0.7, stem="arp")
        else:
            g = 0.5 if section == 0 else 0.58
            for i in range(16):
                mix.add(bs(b0 + 0.25 * i), pluck(tones[i % 8] + 12, dur=0.2, harmonics=6, decay=20.0),
                        gain=g, pan=0.25 if i % 2 == 0 else 0.75, stem="arp")

    # Riser + impact into the chorus.
    mix.add(bs(32), riser(rng, 6.0, amp=1.0), gain=0.9, pan=0.5, stem="riser")
    mix.add(bs(40), sub_drop(), gain=0.8, pan=0.5, stem="sub")

    # --- lead melodies ------------------------------------------------------
    verse_mel = [
        (0, 76, 0.5), (0.5, 79, 0.5), (1, 83, 0.5), (1.5, 79, 0.5), (2, 76, 1.0), (3, 79, 0.5), (3.5, 83, 0.5),
        (4, 79, 0.5), (4.5, 84, 0.5), (5, 79, 0.5), (5.5, 76, 0.5), (6, 72, 1.0), (7, 76, 0.5), (7.5, 79, 0.5),
        (8, 79, 0.5), (8.5, 83, 0.5), (9, 86, 0.5), (9.5, 83, 0.5), (10, 79, 1.0), (11, 83, 0.5), (11.5, 86, 0.5),
        (12, 78, 0.5), (12.5, 81, 0.5), (13, 86, 0.5), (13.5, 81, 0.5), (14, 78, 1.0), (15, 81, 0.5), (15.5, 86, 0.5),
    ]
    build_mel = [
        (0, 76, 0.5), (0.5, 79, 0.5), (1, 83, 0.5), (1.5, 88, 0.5), (2, 83, 0.5), (2.5, 79, 0.5), (3, 76, 0.5), (3.5, 79, 0.5),
        (4, 72, 0.5), (4.5, 76, 0.5), (5, 79, 0.5), (5.5, 84, 0.5), (6, 79, 0.5), (6.5, 76, 0.5), (7, 72, 0.5), (7.5, 76, 0.5),
        (8, 79, 0.5), (8.5, 83, 0.5), (9, 86, 0.5), (9.5, 91, 0.5), (10, 86, 0.5), (10.5, 83, 0.5), (11, 79, 0.5), (11.5, 83, 0.5),
        (12, 78, 0.5), (12.5, 81, 0.5), (13, 86, 0.5), (13.5, 90, 0.5), (14, 86, 0.5), (14.5, 81, 0.5), (15, 78, 0.5), (15.5, 81, 0.5),
    ]
    chorus_mel = [
        (0, 83, 0.5), (0.5, 88, 0.5), (1, 86, 0.5), (1.5, 83, 0.5), (2, 79, 1.0), (3, 83, 0.5), (3.5, 86, 0.5),
        (4, 84, 0.5), (4.5, 88, 0.5), (5, 86, 0.5), (5.5, 84, 0.5), (6, 79, 1.0), (7, 84, 0.5), (7.5, 88, 0.5),
        (8, 86, 0.5), (8.5, 91, 0.5), (9, 86, 0.5), (9.5, 83, 0.5), (10, 79, 1.0), (11, 83, 0.5), (11.5, 86, 0.5),
        (12, 81, 0.5), (12.5, 86, 0.5), (13, 90, 1.0), (14, 86, 0.5), (14.5, 81, 0.5), (15, 86, 1.0),
    ]
    break_mel = [
        (0, 88, 1.0), (1, 83, 1.0), (2, 79, 1.0), (3, 76, 1.0),
        (4, 84, 1.0), (5, 79, 1.0), (6, 76, 1.0), (7, 72, 1.0),
        (8, 86, 1.0), (9, 83, 1.0), (10, 79, 1.0), (11, 74, 1.0),
        (12, 81, 1.0), (13, 86, 1.0), (14, 78, 1.0), (15, 81, 1.0),
    ]

    def play_lead(melody, start_beat: float, gain: float, wave: str = "saw", echo: float = 0.28, use_echo: bool = True) -> None:
        for off, midi, dur in melody:
            t = bs(start_beat + off)
            note = lead_note(midi, dur * beat * 0.88, wave=wave, harmonics=9, vibrato=0.0022,
                             attack=0.008 if wave != "soft" else 0.02, release=0.05)
            if use_echo:
                mix.add_echo(t, note, gain, echo, pan=0.5, stem="lead")
            else:
                mix.add(t, note, gain=gain, pan=0.5, stem="lead")

    play_lead(verse_mel, 16, 0.8, wave="square")
    play_lead(build_mel, 32, 0.9, wave="saw")
    play_lead(chorus_mel, 48, 1.02, wave="saw")
    play_lead(break_mel, 64, 0.95, wave="soft", use_echo=False)

    def play_bells(melody, start_beat: float, gain: float) -> None:
        for off, midi, dur in melody:
            t = bs(start_beat + off)
            note = bell(midi, dur=dur * beat + 0.7, index=1.9, ratio=2.0, decay=2.8)
            mix.add_echo(t, note, gain, 0.28, pan=0.44, stem="bell")

    play_bells(break_mel, 64, 0.7)
    play_lead([(o, m, d) for (o, m, d) in chorus_mel if o < 12], 80, 1.04, wave="saw")
    mix.add(bs(92), lead_note(86, 3.0 * beat, wave="saw", harmonics=9, vibrato=0.003), gain=0.8, pan=0.5, stem="lead")
    mix.add(bs(92), lead_note(79, 3.0 * beat, wave="saw", harmonics=7, vibrato=0.002), gain=0.45, pan=0.42, stem="lead")

    return mix.master(debug=True)


_RENDERERS = {
    "neon-raster": _neon_raster,
    "glass-current": _glass_current,
    "signal-horizon": _signal_horizon,
}


def render_song(song_id: str, debug: bool = False) -> np.ndarray:
    """Render one demo song; returns float32 stereo samples, shape (N, 2)."""
    song = song_by_id(song_id)
    if debug:
        print(f"  synth {song['title']} ({song['bpm']:.0f} BPM, {song['duration']:.1f}s)")
    samples = _RENDERERS[song_id]()
    expected = _n(song["duration"])
    if samples.shape[0] != expected:
        raise RuntimeError(f"{song_id}: rendered {samples.shape[0]} frames, expected {expected}")
    if samples.shape[1] != 2:
        raise RuntimeError(f"{song_id}: expected stereo output")
    return samples
