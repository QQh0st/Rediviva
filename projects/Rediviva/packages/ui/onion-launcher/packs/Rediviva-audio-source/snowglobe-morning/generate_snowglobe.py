#!/usr/bin/env python3
"""
Rediviva default theme - background music prototype #4 ("Snowglobe Morning").
Original composition, rendered procedurally in numpy. No samples, soundfonts,
borrowed melodies or external music-generation services are used.

New lead timbre: a two-operator FM "electric piano / celesta" bell with a soft
tremolo. All earlier Rediviva prototypes used a 25%-pulse lead, so this one does not.

Seamless-loop method (same as the earlier prototypes): every note is written into a
buffer exactly one loop long, with its sample index taken MODULO the loop length,
so note tails wrap around to the start. All filtering, echo and reverb are circular
(FFT-based) operations, which are periodic by construction. Sample N-1 therefore
flows straight into sample 0.

Usage: python3 generate_snowglobe.py
  -> snowglobe-morning_master.wav (48 kHz, 24-bit mono), melody.json (for the plot)
"""
import json, subprocess, tempfile, os, wave
import numpy as np

SR = 48000
BPM = 84
BEAT = 60 / BPM                          # 0.714 s
BARS = 28                                # 28 bars of 4/4 = 80.0 s
N = int(round(BARS * 4 * BEAT * SR))     # 3,840,000 samples, exact at 84 BPM
TARGET_LUFS = -26.0

def hz(midi): return 440.0 * 2 ** ((midi - 69) / 12)

NAMES = {'C': 0, 'C#': 1, 'Db': 1, 'D': 2, 'D#': 3, 'Eb': 3, 'E': 4, 'F': 5, 'F#': 6,
         'Gb': 6, 'G': 7, 'G#': 8, 'Ab': 8, 'A': 9, 'A#': 10, 'Bb': 10, 'B': 11}
def m(name):
    """Note name such as 'F#4' -> MIDI number (C4 = 60)."""
    return NAMES[name[:-1]] + 12 * (int(name[-1]) + 1)

def place(buf, start_beat, sig):
    """Add a rendered note into the loop buffer with wraparound (the seamless-loop trick)."""
    idx = (int(round(start_beat * BEAT * SR)) + np.arange(len(sig))) % N
    np.add.at(buf, idx, sig)

# ---------------------------------------------------------------- instruments
def fm_bell(midi, beats, gain):
    """Lead: two-operator FM electric piano / celesta.
    Body: carrier:modulator 1:1, modulation index falls from 1.4 to 0.25, giving a
    bright 'tine' attack that mellows into a near-sine (the classic FM e-piano idea).
    Shimmer: a quiet 1:3.5 pair whose index decays fast, adding the inharmonic
    glassy ping of a celesta or music box at the attack only.
    Amplitude: 4 ms attack, exponential piano-like decay, short release at note end.
    Tremolo: 4.8 Hz, 7% depth, fading in after the attack (vibraphone-like warmth)."""
    f = hz(midi)
    hold = int(beats * BEAT * SR); rel = int(0.45 * SR); n = hold + rel
    t = np.arange(n) / SR
    i_body = 0.25 + 1.15 * np.exp(-t / 0.18)
    body = np.sin(2*np.pi*f*t + i_body * np.sin(2*np.pi*f*t))
    i_shim = 1.6 * np.exp(-t / 0.05)
    shim = np.sin(2*np.pi*f*t + i_shim * np.sin(2*np.pi*3.5*f*t)) * np.exp(-t / 0.35)
    sig = 0.85 * body + 0.22 * shim
    amp = np.exp(-t / 1.6) * np.minimum(t / 0.004, 1)
    amp[hold:] *= np.exp(-np.arange(rel) / (0.09 * SR))           # release
    trem = 1 - 0.07 * np.clip((t - 0.25) / 0.5, 0, 1) * (0.5 + 0.5*np.sin(2*np.pi*4.8*t))
    return sig * amp * trem * gain

def additive(midi, beats, gain, partials, a, rel, decay=None):
    """Plain additive tone: list of (harmonic, amplitude). Used for pad, bass, arp."""
    f = hz(midi)
    hold = int(beats * BEAT * SR); rn = int(rel * SR); n = hold + rn
    t = np.arange(n) / SR
    sig = sum(amp * np.sin(2*np.pi*k*f*t) for k, amp in partials if k*f < 6000)
    e = np.minimum(t / a, 1) if a else np.ones(n)
    if decay: e = e * np.exp(-t / decay)
    e[hold:] = e[hold-1] * np.exp(-np.arange(rn) / (rn / 5))
    return sig * e * gain

TRI = [(k, (-1) ** ((k - 1) // 2) / k**2) for k in range(1, 16, 2)]   # bandlimited triangle
PAD = [(1, 1.0), (2, 0.18), (3, 0.06)]                                # soft, organ-like sine pad

# ---------------------------------------------------------------- harmony (G major)
# (bass note, upper voices). Original plan; the bridge borrows bVII (F) and iv (Cm).
CH = {
 'G':     ('G2',  ['G3', 'B3', 'D4']),  'Cmaj7/G': ('G2', ['G3', 'B3', 'E4']),
 'Bm':    ('B2',  ['F#3', 'B3', 'D4']), 'C':       ('C3', ['G3', 'C4', 'E4']),
 'D':     ('D3',  ['F#3', 'A3', 'D4']), 'Em':      ('E2', ['G3', 'B3', 'E4']),
 'Am7':   ('A2',  ['G3', 'C4', 'E4']),  'Cmaj7':   ('C3', ['G3', 'B3', 'E4']),
 'F':     ('F2',  ['A3', 'C4', 'F4']),  'Cm':      ('C3', ['G3', 'C4', 'Eb4']),
 'Dsus4': ('D3',  ['G3', 'A3', 'D4']),  'Em7':     ('E2', ['G3', 'B3', 'D4']),
 'D7':    ('D3',  ['F#3', 'A3', 'C4']),
}
# One entry per bar; 'Dsus4 D' means two beats of each.
SECTIONS = [('Intro', 0, 2), ('Verse', 2, 10), ('Chorus', 10, 18), ('Bridge', 18, 24), ('Return', 24, 28)]
PROG = ['G', 'Cmaj7/G',                                        # intro
        'G', 'Bm', 'C', 'D', 'G', 'Em', 'Am7', 'D',            # verse
        'C', 'D', 'Bm', 'Em', 'Am7', 'D', 'G', 'G',            # chorus
        'Em', 'Cmaj7', 'Am7', 'F', 'Cm', 'Dsus4 D',            # bridge
        'G', 'Em7', 'Am7', 'D7']                                # return -> loops to intro G
assert len(PROG) == BARS

# ---------------------------------------------------------------- melody
# Motif "M" (4 beats): up a third, step down, step down; rhythm quarter, eighth, eighth,
# half. Home form: G4 B4 A4 G4. It is sequenced to new pitch levels, inverted once
# (bar 15) and stretched once (bar 23) across the sections.
MEL_BARS = {
  # verse: low register, D4 to D5
  2: [('G4', 1), ('B4', .5), ('A4', .5), ('G4', 2)],      # M (home)
  3: [('D4', 1), ('F#4', 1), ('B4', 2)],                    # answer, low point D4
  4: [('E4', 1), ('G4', .5), ('F#4', .5), ('E4', 2)],     # M down a third
  5: [('F#4', 1), ('A4', 3)],
  6: [('G4', 1), ('B4', .5), ('A4', .5), ('G4', 2)],      # M (home) again
  7: [('B4', 1), ('C5', 1), ('B4', 1), ('G4', 1)],
  8: [('A4', 1), ('C5', .5), ('B4', .5), ('A4', 2)],      # M up a step
  9: [('F#4', 1), ('A4', 1), ('D5', 2)],                    # lift toward the chorus
  # chorus: middle register, A4 to G5
  10: [('E5', 1), ('G5', .5), ('F#5', .5), ('E5', 2)],    # M up a sixth
  11: [('F#5', 1), ('E5', 1), ('D5', 2)],
  12: [('D5', 1), ('F#5', .5), ('E5', .5), ('D5', 2)],    # M sequenced down
  13: [('B4', 1), ('E5', 1), ('G5', 2)],                    # climb to the chorus peak
  14: [('C5', 1), ('A4', .5), ('B4', .5), ('C5', 2)],      # M inverted
  15: [('A4', 1), ('B4', .5), ('C5', .5), ('D5', 2)],      # stepwise rise
  16: [('D5', 1), ('F#5', .5), ('E5', .5), ('D5', 1), ('B4', 1)],   # M plus a tail
  17: [('B4', 1), ('D5', 2)],
  # bridge: highest register, D5 to C6
  18: [('G5', 1), ('B5', .5), ('A5', .5), ('G5', 2)],     # M an octave above home
  19: [('E5', 1), ('G5', 1), ('B5', 2)],
  20: [('A5', 1), ('C6', .5), ('B5', .5), ('A5', 2)],     # M at its highest: C6 peak
  21: [('A5', 1), ('G5', 1), ('F5', 2)],                    # F natural over borrowed F
  22: [('G5', 1.5), ('Eb5', .5), ('D5', 2)],               # Eb over borrowed Cm
  23: [('G5', 2), ('F#5', 2)],                              # sus4 resolving
  # return: settles back to the verse register before the loop
  24: [('B4', 1), ('D5', .5), ('C5', .5), ('B4', 2)],     # M up a third
  25: [('G4', 2), ('E4', 2)],
  26: [('A4', 1), ('C5', .5), ('B4', .5), ('A4', 2)],     # M up a step (as bar 8)
  27: [('F#4', 3)],                                          # leading tone; intro G follows
}
MEL = []                                   # (start beat, midi, beats, note name)
for bar, notes in sorted(MEL_BARS.items()):
    b = bar * 4
    for name, L in notes:
        MEL.append((b, m(name), L, name)); b += L
    assert b <= bar * 4 + 4, bar

if __name__ == '__main__':
    lead = np.zeros(N); pad = np.zeros(N); bass = np.zeros(N); arp = np.zeros(N)

    for s, midi, L, _ in MEL:
        place(lead, s, fm_bell(midi, L * 0.95, 0.30))

    for bar, label in enumerate(PROG):
        parts = label.split()
        for j, name in enumerate(parts):
            b0 = bar * 4 + j * (4 / len(parts)); dur = 4 / len(parts)
            root, tones = CH[name]
            for t_ in tones:                                     # slow-attack pad
                place(pad, b0, additive(m(t_), dur, 0.055, PAD, a=0.35, rel=0.9))
        root = CH[parts[0]][0]
        # bass: root on beat 1, fifth on beat 3 (skip the fifth in the intro for calm)
        place(bass, bar*4, additive(m(root), 1.9, 0.30, TRI, a=0.01, rel=0.35, decay=2.5))
        if bar >= 2:
            place(bass, bar*4 + 2, additive(m(root) + 7, 1.4, 0.20, TRI, a=0.01, rel=0.3, decay=2.0))
        # quiet triangle broken chord in eighths: intro, chorus and bridge only
        sec = next(s for s, a_, b_ in SECTIONS if a_ <= bar < b_)
        if sec in ('Intro', 'Chorus', 'Bridge'):
            tones = [m(x) + 12 for x in CH[parts[-1]][1]]
            pattern = [0, 1, 2, 1, 0, 1, 2, 1]
            for k, p in enumerate(pattern):
                place(arp, bar*4 + k*0.5, additive(tones[p], 0.45, 0.045, TRI, a=0.005, rel=0.25, decay=0.5))

    # ------------------------------------------------------------ circular processing
    F = np.fft.rfftfreq(N, 1/SR)
    def circ_filter(x, lp, hp=40, order=2):
        H = 1/np.sqrt(1 + (F/lp)**(2*order)) / np.sqrt(1 + (hp/np.maximum(F, 1e-3))**4)
        return np.fft.irfft(np.fft.rfft(x) * H, N)
    def circ_echo(x, delay_s, fb, taps=5):
        y = x.copy(); d = int(round(delay_s * SR))
        for k in range(1, taps + 1): y += fb**k * np.roll(x, k * d)
        return y
    def circ_reverb(x, seconds=2.0, tau=0.45, seed=4):
        """Small room: seeded noise with an exponential tail, applied as circular convolution."""
        rng = np.random.default_rng(seed)
        n = int(seconds * SR); t = np.arange(n) / SR
        ir = rng.standard_normal(n) * np.exp(-t / tau); ir[:int(0.012*SR)] = 0    # 12 ms predelay
        ir = circ_filter(np.pad(ir, (0, N - n)), 3500)
        ir /= np.sqrt(np.sum(ir**2))
        return np.fft.irfft(np.fft.rfft(x) * np.fft.rfft(ir), N)

    lead = circ_echo(circ_filter(lead, 4200), BEAT * 0.75, 0.22)     # dotted-eighth echo
    dry = lead + circ_filter(pad, 1600) + circ_filter(bass, 700, hp=45) + 0.9 * circ_filter(arp, 2400)
    mix = dry + 0.22 * circ_reverb(dry)
    mix = circ_filter(mix, 8000, order=1)                            # gentle top-end tilt
    mix /= np.max(np.abs(mix))

    # ------------------------------------------------------------ loudness calibration
    def write_wav(path, x):
        pcm = np.round(np.clip(x, -1, 1) * 8388607).astype('<i4')
        raw = pcm.view(np.uint8).reshape(-1, 4)[:, :3].tobytes()      # little-endian 24-bit
        with wave.open(path, 'wb') as w:
            w.setnchannels(1); w.setsampwidth(3); w.setframerate(SR); w.writeframes(raw)
    def lufs(x):
        """Integrated loudness of three consecutive loops, via ffmpeg's ebur128 filter."""
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, 'x.wav'); write_wav(p, np.tile(x, 3))
            out = subprocess.run(['ffmpeg', '-hide_banner', '-nostats', '-i', p, '-af', 'ebur128',
                                  '-f', 'null', '-'], capture_output=True, text=True).stderr
        return float(out.rsplit('I:', 1)[1].split('LUFS')[0])
    for _ in range(3):
        mix *= 10 ** ((TARGET_LUFS - lufs(mix)) / 20)

    np.save('/tmp/_mix4.npy', mix)
    write_wav('snowglobe-morning_master.wav', mix)
    with open('melody.json', 'w') as fjs:
        json.dump({'beat_s': BEAT, 'bars': BARS, 'sections': SECTIONS, 'prog': PROG,
                   'melody': MEL}, fjs, indent=1)
    print('samples', N, 'seconds', N / SR, 'peak dBFS', 20*np.log10(np.max(np.abs(mix))))
