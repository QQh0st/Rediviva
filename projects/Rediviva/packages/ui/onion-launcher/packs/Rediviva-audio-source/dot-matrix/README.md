# Dot Matrix source

This directory is the generator for the Dot Matrix theme menu track. The
shipped file is `bgm.mp3` in
`projects/Rediviva/packages/ui/onion-launcher/sources/themes/dot-matrix/sound/`.
The notes beside that file are `README-bgm.md`. The license note installed
with the theme is
`projects/Rediviva/packages/ui/onion-launcher/sources/themes/dot-matrix/LICENSE-BGM.txt`.

## Files
- `generate_dot_matrix.py`: commented, deterministic Python/numpy generator.
  When run, it writes `dot-matrix_master.wav` in this directory.
- `LICENSE-CC-BY-4.0.txt`: official legal code from creativecommons.org.
- The shipped MP3 is not in this directory. It is
  `projects/Rediviva/packages/ui/onion-launcher/sources/themes/dot-matrix/sound/bgm.mp3`.
- There is no `dot-matrix_master.wav` in the repository.

## Composition
- 104 BPM, 4/4, 8 bars. Loop length about 18.46 s at 44.1 kHz.
- Channel 1: 25% pulse melody in C major / A minor, 4-bit 64 Hz envelope,
  6 Hz vibrato after 0.15 s.
- Channel 2: 12.5% pulse, quiet 16th-note arpeggios over
  Cmaj7, Am7, Fmaj7, G, Cmaj7, Em7, Fmaj7, G7.
- Channel 3: 32-sample 4-bit wave bass, root then fifth each bar.
- Channel 4: 7-bit LFSR noise, soft offbeat tick.
- DMG grit: 14.7 kHz sample-and-hold, tanh soft clip mixed with 4-bit
  quantization, speaker bandpass, output gain 0.290 so the MP3 is
  about -20.0 LUFS.

## Rebuild
```
python3 generate_dot_matrix.py
ffmpeg -y -i dot-matrix_master.wav -ar 44100 -ac 2 -c:a libmp3lame -b:a 192k \
  ../../sources/themes/dot-matrix/sound/bgm.mp3
```

## Provenance
This track was composed and rendered by procedural synthesis in numpy.
It uses no samples, soundfonts, borrowed melodies, or generation services.

## Attribution
> "Dot Matrix" (Rediviva Dot Matrix theme music) by the Rediviva project,
> https://github.com/QQh0st/Rediviva, licensed under CC BY 4.0
> (https://creativecommons.org/licenses/by/4.0/).
