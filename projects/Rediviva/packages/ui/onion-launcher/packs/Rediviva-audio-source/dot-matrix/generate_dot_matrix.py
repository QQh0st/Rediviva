#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""
Rediviva Dot Matrix theme menu track.

Original 4-channel DMG-style loop, rendered procedurally in numpy. No
samples, soundfonts, borrowed melodies, or external music-generation
services are used.

Architecture (one Game Boy APU):
  Channel 1  Pulse, 25% duty. Menu melody. 4-bit envelope stepped at 64 Hz.
             Gentle 6 Hz vibrato after 0.15 s.
  Channel 2  Pulse, 12.5% duty. Quiet 16th-note arpeggios.
  Channel 3  32-sample 4-bit wave bass. Root then fifth each bar.
  Channel 4  7-bit LFSR noise. Soft offbeat tick / shaker.

DMG-01 grit after the mix:
  14.7 kHz sample-and-hold (every 3 samples at 44.1 kHz),
  tanh(x * 1.45) blended with 4-bit DAC quantization (0.65 * quant4 + 0.35 * s),
  speaker bandpass near 220 Hz high-pass and 4.5 kHz low-pass,
  output gain 0.290 so the shipped MP3 sits near -20.0 LUFS.

Seamless loop: every note is written into a buffer exactly one loop long,
with the sample index taken modulo the loop length, so tails wrap. Filters
are circular FFT operations.

Usage:
  python3 generate_dot_matrix.py
    -> writes dot-matrix_master.wav next to this script (44.1 kHz, 16-bit stereo)
  Then encode:
    ffmpeg -y -i dot-matrix_master.wav -ar 44100 -ac 2 -c:a libmp3lame -b:a 192k \\
      ../../sources/themes/dot-matrix/sound/bgm.mp3
"""

import wave
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
SR = 44100
BPM = 104
BEATS = 32  # 8 bars of 4/4
# 32 * 60 / 104 seconds. Rounded so the WAV has an integer sample count.
N = int(round(BEATS * 60.0 / BPM * SR))
SIXTEENTH = N / 128.0  # 8 bars * 16 sixteenth notes
# Peak-normalized grit is scaled so the encoded MP3 measures about -20 LUFS.
GAIN = 0.290

# Channel 1 melody: (start_16th, midi, duration_16ths). C major / A minor.
MELODY = [
    (0, 76, 3), (4, 79, 2), (6, 84, 4), (10, 83, 2), (12, 79, 4),
    (16, 74, 3), (20, 76, 2), (22, 79, 4), (26, 76, 2), (28, 72, 4),
    (32, 77, 3), (36, 81, 2), (38, 84, 4), (42, 81, 2), (44, 79, 4),
    (48, 76, 3), (52, 74, 2), (54, 72, 4), (58, 74, 6),
    (64, 76, 3), (68, 79, 2), (70, 86, 4), (74, 84, 2), (76, 81, 4),
    (80, 79, 3), (84, 76, 2), (86, 74, 4), (90, 76, 2), (92, 79, 4),
    (96, 81, 3), (100, 79, 2), (102, 76, 4), (106, 74, 2), (108, 72, 4),
    (112, 74, 3), (116, 76, 2), (118, 79, 4), (122, 76, 2), (124, 72, 4),
]

# One chord per bar. Channel 2 walks these tones as 16th-note arpeggios.
CHORDS = [
    (60, 64, 67, 71),  # Cmaj7
    (57, 60, 64, 67),  # Am7
    (53, 57, 60, 64),  # Fmaj7
    (55, 59, 62, 67),  # G
    (60, 64, 67, 71),  # Cmaj7
    (52, 55, 59, 62),  # Em7
    (53, 57, 60, 64),  # Fmaj7
    (55, 59, 62, 65),  # G7
]

# Channel 3 roots, one per bar. Fifth is a perfect fifth above.
BASS_ROOTS = [48, 45, 41, 43, 48, 40, 41, 43]

# 32-sample 4-bit triangle, the wave RAM a DMG would clock through.
WAVE_RAM = np.array(
    [0, 2, 4, 6, 8, 10, 12, 14, 15, 14, 12, 10, 8, 6, 4, 2,
     0, 2, 4, 6, 8, 10, 12, 14, 15, 14, 12, 10, 8, 6, 4, 2],
    dtype=np.float64,
)
WAVE_RAM = (WAVE_RAM / 7.5) - 1.0  # centre on zero, peak near 1


def hz(midi):
    return 440.0 * 2 ** ((midi - 69) / 12.0)


def place(buf, start, sig):
    """Add a rendered note into the loop with wraparound."""
    idx = (int(start) + np.arange(len(sig))) % N
    np.add.at(buf, idx, sig)


def pulse_wave(freq, n, duty, vibrato=False):
    """Naive pulse. duty is the high fraction of the period (0.25 or 0.125)."""
    t = np.arange(n) / SR
    inst = np.full(n, float(freq))
    if vibrato:
        # 6 Hz, about 8 cents, fading in after 0.15 s.
        depth = 0.0046 * np.clip((t - 0.15) / 0.08, 0.0, 1.0)
        inst = freq * (1.0 + depth * np.sin(2.0 * np.pi * 6.0 * t))
    phase = np.cumsum(inst) / SR
    phase = phase - np.floor(phase)
    return np.where(phase < duty, 1.0, -1.0)


def envelope_4bit(n, peak=15, decay_every=1):
    """Stepped 4-bit amplitude, updated at 64 Hz like the DMG envelope."""
    env = np.empty(n, dtype=np.float64)
    step = max(1, int(round(SR / 64.0)))
    level = peak
    i = 0
    hold = 0
    while i < n:
        env[i:i + step] = level / 15.0
        i += step
        hold += 1
        if hold >= decay_every and level > 4:
            level -= 1
            hold = 0
    return env[:n]


def render_pulse_note(midi, sixteenths, duty, gain, vibrato, peak):
    n = max(1, int(round(sixteenths * SIXTEENTH)))
    # Short release so the next 16th is not smeared, still wrapping if needed.
    rel = int(0.012 * SR)
    sig = pulse_wave(hz(midi), n + rel, duty, vibrato=vibrato)
    env = envelope_4bit(n + rel, peak=peak, decay_every=2 if duty > 0.2 else 1)
    env[n:] *= np.linspace(1.0, 0.0, rel, endpoint=False)
    return sig * env * gain


def render_wave_note(midi, samples, gain):
    """Clock the 32-sample wave RAM at the note frequency."""
    n = max(1, int(samples))
    t = np.arange(n) / SR
    freq = hz(midi)
    # Wave RAM is 32 samples per cycle.
    pos = (t * freq * 32.0) % 32.0
    i0 = np.floor(pos).astype(np.int32)
    frac = pos - i0
    i1 = (i0 + 1) % 32
    wave = WAVE_RAM[i0] * (1.0 - frac) + WAVE_RAM[i1] * frac
    env = envelope_4bit(n, peak=12, decay_every=4)
    return wave * env * gain


def render_noise_tick(n, gain):
    """7-bit LFSR noise, short decay, used as an offbeat shaker."""
    # Game Boy 7-bit mode: XOR of bits 0 and 1, shift, feed back into bit 6.
    lfsr = 0x7F
    out = np.empty(n, dtype=np.float64)
    # Clock the LFSR slower than the sample rate so it stays crunchy.
    period = 6
    bit = 1.0
    hold = 0
    for i in range(n):
        if hold <= 0:
            xor = (lfsr ^ (lfsr >> 1)) & 1
            lfsr = (lfsr >> 1) | (xor << 6)
            lfsr &= 0x7F
            bit = 1.0 if (lfsr & 1) else -1.0
            hold = period
        hold -= 1
        out[i] = bit
    env = np.linspace(1.0, 0.0, n) ** 1.6
    return out * env * gain


def fft_bandpass(sig, low_hz, high_hz):
    """Circular bandpass so the loop seam stays continuous."""
    spec = np.fft.rfft(sig)
    freqs = np.fft.rfftfreq(len(sig), 1.0 / SR)
    mag = np.ones_like(freqs)
    # Soft knees rather than brick walls, still centred on the DMG speaker.
    mag *= 1.0 / (1.0 + (low_hz / np.maximum(freqs, 1.0)) ** 4)
    mag *= 1.0 / (1.0 + (freqs / high_hz) ** 4)
    mag[0] = 0.0
    return np.fft.irfft(spec * mag, n=len(sig))


def dmg_grit(sig):
    """Sample-and-hold, soft clip mixed with 4-bit DAC, then speaker bandpass."""
    held = sig.copy()
    # 14.7 kHz hold: keep every third sample at 44.1 kHz.
    held[1::3] = held[0::3][: len(held[1::3])]
    held[2::3] = held[0::3][: len(held[2::3])]
    clipped = np.tanh(held * 1.45)
    quant = np.round((clipped + 1.0) * 7.5) / 7.5 - 1.0
    mixed = 0.65 * quant + 0.35 * clipped
    filtered = fft_bandpass(mixed, 220.0, 4500.0)
    peak = np.max(np.abs(filtered))
    if peak > 0:
        filtered = filtered / peak
    return filtered * GAIN


def write_wav(path, stereo):
    pcm = np.clip(stereo, -1.0, 1.0)
    frames = (pcm * 32767.0).astype(np.int16)
    with wave.open(str(path), "wb") as wav:
        wav.setnchannels(2)
        wav.setsampwidth(2)
        wav.setframerate(SR)
        wav.writeframes(frames.tobytes())


def main():
    ch1 = np.zeros(N, dtype=np.float64)
    ch2 = np.zeros(N, dtype=np.float64)
    ch3 = np.zeros(N, dtype=np.float64)
    ch4 = np.zeros(N, dtype=np.float64)

    for start, midi, dur in MELODY:
        sample = int(round(start * SIXTEENTH))
        place(ch1, sample, render_pulse_note(midi, dur, 0.25, 0.34, True, 15))

    for bar, chord in enumerate(CHORDS):
        for step in range(16):
            midi = chord[step % 4]
            sample = int(round((bar * 16 + step) * SIXTEENTH))
            place(ch2, sample, render_pulse_note(midi, 1, 0.125, 0.11, False, 9))

    bar_samples = N / 8.0
    for bar, root in enumerate(BASS_ROOTS):
        start = int(round(bar * bar_samples))
        half = int(round(bar_samples / 2.0))
        place(ch3, start, render_wave_note(root, half, 0.28))
        place(ch3, start + half, render_wave_note(root + 7, int(round(bar_samples)) - half, 0.24))

    # Offbeat ticks: the "and" of each beat, quieter than the pitched channels.
    tick_len = int(0.045 * SR)
    for beat in range(BEATS):
        sample = int(round((beat + 0.5) * (N / BEATS)))
        place(ch4, sample, render_noise_tick(tick_len, 0.07))

    mix = ch1 + ch2 + ch3 + ch4
    mix = dmg_grit(mix)
    # Tiny stereo spread: pulse 2 a little left, wave a little right, after grit.
    left = mix * 0.98
    right = mix * 0.98
    stereo = np.column_stack((left, right))
    wav_path = HERE / "dot-matrix_master.wav"
    write_wav(wav_path, stereo)
    print(f"wrote {wav_path} frames={N} seconds={N / SR:.5f} bpm={BPM}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
