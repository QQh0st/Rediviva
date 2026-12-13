# Snowglobe Morning source

This directory is the generator for the Default theme menu track. The shipped file is `bgm.mp3` in `projects/Rediviva/packages/ui/onion-launcher/sources/themes/default/sound/`. The notes beside that file are `README-bgm.md`. The license note installed with the theme is `projects/Rediviva/packages/ui/onion-launcher/sources/themes/default/LICENSE-BGM.txt`.

## Files
- `generate_snowglobe.py`: commented, deterministic Python/numpy generator. When run, it writes `snowglobe-morning_master.wav` and `melody.json` in this directory.
- `melody.json`: lead contour data. It is in this directory.
- `plot_contour.py`: draws `melody-contour.png` from `melody.json` and prints the section ranges below.
- `melody-contour.png`: lead pitch over time with the sections labelled.
- `LICENSE-CC-BY-4.0.txt`: official legal code from creativecommons.org.
- The shipped MP3 is not in this directory. It is `projects/Rediviva/packages/ui/onion-launcher/sources/themes/default/sound/bgm.mp3`: 44.1 kHz stereo, LAME CBR 192 kb/s, with the LAME/Xing header (encoder delay and padding) used for gapless playback.
- There is no `snowglobe-morning_master.wav` in the repository. The script's WAV is 48 kHz, 24-bit mono, 3,840,000 samples (80.000 s, exact at 84 BPM). The measurements below include that WAV.

## Composition
- 84 BPM, 4/4, 28 bars, G major. Loop length 80.0 s.
- Sounds:
  - **Lead: two-operator FM electric piano / celesta bell with a soft tremolo.** A 1:1 carrier and modulator pair whose brightness falls quickly, so each note starts with a glassy "tine" and settles into a near-sine. A quiet 1:3.5 pair adds an inharmonic music-box ping on the attack only. A 4.8 Hz, 7% tremolo fades in on held notes. All three earlier prototypes used a 25%-pulse lead. This timbre is clearly different, and the bell-like FM piano belongs to the 16-bit era and to music boxes, so it reads as nostalgic while staying soft.
  - Sine pad with weak 2nd and 3rd harmonics, slow attack.
  - Bandlimited triangle bass: root on beat 1, fifth on beat 3.
  - Quiet triangle broken chord in eighth notes, in the intro, chorus and bridge only.
  - Dotted-eighth echo on the lead and a small circular room reverb on the whole mix.
- No percussion, vocals, or pulse waves.

### Form and chords (one chord per bar)
| Section | Bars | Chords | Lead range |
|---|---|---|---|
| Intro | 1-2 | G, Cmaj7/G | no lead |
| Verse | 3-10 | G, Bm, C, D, G, Em, Am7, D | D4 to D5 |
| Chorus | 11-18 | C, D, Bm, Em, Am7, D, G, G | A4 to G5 |
| Bridge | 19-24 | Em, Cmaj7, Am7, **F (borrowed bVII)**, **Cm (borrowed iv)**, Dsus4 then D | D5 to C6 |
| Return | 25-28 | G, Em7, Am7, D7 | E4 to D5 |

The closing D7 resolves into the intro's G at the loop point.

### Motif
The motif is 4 beats long: **G4 B4 A4 G4**. It goes up a third and then down two steps, in the rhythm quarter, eighth, eighth, half. It opens most even-numbered bars:
- Verse: bars 3 and 7 (home pitch, G4 B4 A4 G4), bar 5 (E4 G4 F#4 E4), bar 9 (A4 C5 B4 A4).
- Chorus: bar 11 (E5 G5 F#5 E5), bar 13 (D5 F#5 E5 D5), bar 15 **inverted** (C5 A4 B4 C5), bar 17 with an added tail (D5 F#5 E5 D5 B4).
- Bridge: bar 19, an octave above home (G5 B5 A5 G5), and bar 21 at the peak of the piece (A5 C6 B5 A5).
- Return: bar 25 (B4 D5 C5 B4) and bar 27 (A4 C5 B4 A4, as in bar 9).

The odd-numbered bars answer it with contrasting material.

### Melodic shape (checked by `plot_contour.py`)
| Section | Low | High | Duration-weighted mean (MIDI) |
|---|---|---|---|
| Verse | D4 | D5 | 68.3 |
| Chorus | A4 | G5 | 74.3 |
| Bridge | D5 | C6 | 79.1 |
| Return | E4 | D5 | 68.3 |

The low, high and mean pitch all rise from verse to chorus to bridge. The single low point of the piece is D4 (bar 4), and the single high point is C6 (bar 21).

Of the 86 melodic intervals:
- 4 are repeated notes and 42 are steps.
- 30 are thirds (small leaps) and 10 are fourths or fifths (medium leaps).
- None is larger than a fifth.

## Provenance
This track was composed and rendered by Grok Bot (an AI assistant) using procedural synthesis (additive tones and two-operator FM) in numpy. It uses no samples, soundfonts, borrowed melodies or generation services. The melody, bass line, chord plan and form are new and are not derived from "Lantern Save", "Evening Route", "Hearthlight" or any existing tune. The chords are common progressions that nobody owns. The request asked for melody-writing principles from a public songwriting article (memorable shape, rising section ranges, steps mixed with small leaps, a repeated motif). Only those general principles were used. No music was taken from it. Machine-assisted works may have limited or uncertain copyright protection in some jurisdictions. This README is not a legal guarantee.

## Attribution
> "Snowglobe Morning" (Rediviva default theme music) by the Rediviva project, https://github.com/QQh0st/Rediviva, licensed under CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/).

## Measurements (ffmpeg ebur128 with true peak, measured over 3 consecutive loops)
- Integrated loudness: -26.0 LUFS for the WAV master. LRA is 2.9 LU.
- True peak: -12.2 dBTP for the WAV master.
- The shipped MP3 is that WAV encoded with ffmpeg libmp3lame at 44.1 kHz, stereo, 192 kb/s CBR (`ffmpeg -i snowglobe-morning_master.wav -ar 44100 -ac 2 -c:a libmp3lame -b:a 192k`). The WAV is unchanged.
- Loop seam (float mix):
  - The step from the last sample to the first is 1.3e-3. A median step is 1.6e-3, and the maximum is 3.9e-2.
  - The second-difference value at the seam is 2.0e-5. The maximum within the track is 8.4e-3.
  - Short-window RMS: the 10 ms window that straddles the seam measures -29.2 dBFS. The RMS rise into bar 1 is 5.2 dB with 10 ms windows and 8.6 dB with 50 ms windows. That is the normal downbeat onset of bass and pad. The other 27 downbeats have median rises of 6.1 dB and 9.3 dB.
  - Note tails wrap around, and all filters, echoes and the reverb are circular.
- MP3: 44.1 kHz stereo, LAME CBR 192 kb/s. The launcher trims the LAME/Xing tag (encoder delay 576, padding 1152) to 3,528,000 stereo frames, which is 80.000 s at 44.1 kHz. ffprobe reports start_time 0.025 s and a duration of 80.039 s.

## Caveats
- Daniel has heard this track on three handhelds. He says it sounds good and is not too loud. The numerical checks do not by themselves prove that every player loops it without a click.
- Players that ignore the LAME header will add about 39 ms of silence at each loop (encoder delay 576 plus padding 1152, at 44.1 kHz).
- The quiet level is intentional. Do not normalise it.
