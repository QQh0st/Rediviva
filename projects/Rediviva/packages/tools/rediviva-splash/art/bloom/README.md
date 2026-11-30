# Rediviva bloom sequence v2: rosette, wither, bloom (8.0 s @ 12 fps, 96 frames)

Original, seeded code art. Render with `python3 bloom.py` (the plant model is in `../splash.py`) and measure with `python3 metrics.py`.
The previous sequence (flower rising out of the gravel) is kept in `../bloom-v1/`. The previous final frame is `../final-frame-v3-*.png`.

## Files
- `frames/frame_000.png` … `frame_095.png`: full 640x480 frames. Frame 95 is pixel-identical to `../final-frame-640x480.png` (verified).
- `background-static.png`: the static layer (background colour, soil, rock field).
- `bloom-preview.mp4` and `bloom-preview-2x.mp4` (H.264, 12 fps, 8 s plus a 3 s hold = 132 frames), `bloom-preview.gif` (same timing).
- `contact-sheet.png`: every 8th frame plus frame 95, labelled with time.
- `metrics.json`: per-frame changed-pixel bounding boxes and storage estimates.

## Botany and motion
Structure follows the public-domain botanical painting: a basal rosette, buds on short pink stems with green sepals, then the many-petalled flower. The unlicensed photo was used only to understand leaf shape.

- **Frame 0:** a fresh rosette of 64 succulent, terete leaves. They are laid out in a golden-angle spiral and arch out of a central crown like thick pine needles. They are sage green with lighter tips, darker toward the crown, have a cylindrical light and shadow and a faint sheen, and cast a shadow onto the gravel.
- **From frame 5:** a bud appears at the crown on a short pink stem (it grows to 9 px tall by t = 0.40). It rises and swells, enclosed by 7 broad, papery sepals, green at the base and flushed pink toward the tip, with a pointed pink tip. Front leaves that stand taller than the stem's top are drawn in front of the bud, so it emerges from inside the rosette.
- **Withering, outer leaves first:**
  - Leaves wilt and lie down on the gravel by t = 0.50 (before the petals spread over them).
  - They keep drying from green to olive to straw (#9A845F) until t = 0.98, and shrink, curl sideways and get thinner.
  - Leaves stop being drawn in front of the bud one at a time, only once a leaf's top drops to the top of the stem. The last one does so at frame 33, before the petals open, so they never cut across a petal.
- **Petal opening:** the same as v1: outer whorl first, staggered, the cup flattening to the approved star.
- **Last 1.5 s:** the wordmark fades in (frames 78 to 95).
- **Final frame:** the approved flower, same petals, colours, size and position. Underneath are dry straw leaf remnants, with a few tips peeking out between the petals (left side and lower right), plus their soft shadow.

## Animator numbers (from metrics.py)
- Redraw rect across all frames: **x 244–393, y 176–295 (150x120 px)**. In v1 it was 148x109. The extra height is the fresh front leaves.
- Largest per-frame box: 16,986 px. Frames 0 to 3 are identical: a short hold on the fresh rosette before the outer leaves start to wilt.
- The status band is identical in every frame. The wordmark rows first change at frame 78.
- Storage for 96 frames of the redraw rect:

| Format | Total |
|---|---|
| Raw XRGB8888 | 6.91 MB |
| Raw RGB565 | 3.46 MB |
| zlib-9 | 3.64 MB |
| **Unchanged pixels zeroed, zlib-9** | **2.44 MB (about 25 KB per frame)** |
| Unchanged pixels zeroed, LZ4-HC | 2.94 MB |
