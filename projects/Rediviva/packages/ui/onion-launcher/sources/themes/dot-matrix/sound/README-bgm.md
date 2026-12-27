# Dot Matrix theme music

This track ships as `bgm.mp3` in this directory. The launcher loops it as
the menu sound. The generator is
`projects/Rediviva/packages/ui/onion-launcher/packs/Rediviva-audio-source/dot-matrix/generate_dot_matrix.py`.
The license note is `themes/dot-matrix/LICENSE-BGM.txt`.

## Files
- `bgm.mp3`: 44.1 kHz stereo, LAME CBR 192 kb/s, with the LAME/Xing header
  used for gapless playback.
- There is no master WAV in the repository.

## Composition
- 104 BPM, 4/4, 8 bars, about 18.46 s.
- Four DMG-style channels: 25% pulse melody, 12.5% pulse arpeggios,
  32-sample 4-bit wave bass, 7-bit LFSR noise ticks.
- Melody is the C-major / A-minor contour listed in the generator.
- Harmony, one chord per bar: Cmaj7, Am7, Fmaj7, G, Cmaj7, Em7, Fmaj7, G7.
- Output gain 0.62 after DMG sample-and-hold, 4-bit DAC mix, and speaker
  bandpass. That gain is the preview that was kept as-is.

## Measurements
Host decode of `bgm.mp3` with `bgm_decode_native` trims the LAME/Xing tag
to 814154 stereo frames at 44.1 kHz (about 18.46 s). ffmpeg ebur128 on
the shipped MP3 measured integrated loudness -13.4 LUFS and true peak
-4.6 dBFS. That is louder than the Default menu track. The gain was not
lowered after the preview.

## Attribution
> "Dot Matrix" (Rediviva Dot Matrix theme music) by the Rediviva project,
> https://github.com/QQh0st/Rediviva, licensed under CC BY 4.0
> (https://creativecommons.org/licenses/by/4.0/).
