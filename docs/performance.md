# Performance

The Pico 2 W has 520 KB of RAM, and a full-screen framebuffer takes 300 KB of
it. This page shows where the memory goes and how fast the display, drawing
and UI are.

To measure your own board, flash the diagnostics build and watch the serial
log for the `[bench]` and `[ui] flush` lines:

```bash
pio run -e pico2w_diag -t upload
pio device monitor -b 115200
```

## Memory

| Build (`pico2w_usb`) | Used | Of |
|---|---:|---:|
| Static RAM | 162,588 B | 524,288 B (31.0 %) |
| Flash | 536,448 B | 2 MB sketch area (25.6 %) |

The static RAM includes a fixed ~64 KB undo pool and about 53 KB of Wi-Fi
network buffers. At boot the app also allocates:

| Buffer | Bytes |
|---|---:|
| Framebuffer, 320×480 RGB565 | 307,200 |
| Overlay band, 320×32 RGB565 | 20,480 |

That leaves about **34 KB** of free heap
(524,288 − 162,588 − 307,200 − 20,480 = 34,020 B), above the 24 KB the Wi-Fi
stack needs. The heap doesn't grow while you draw: the undo pool is fixed, and
saving, loading and the gallery stream through buffers of a few hundred bytes.

### Undo pool

| Part | Bytes |
|---|---:|
| 44 compressed tile records × 1,024 | 45,056 |
| 7 raw tile records × 2,048 | 14,336 |
| Bookkeeping | ≈ 6,000 |

The canvas is split into 32×32 tiles. Each action stores only the tiles it
changed, compressed where possible, as an XOR difference that works for both
undo and redo. The pool holds up to 16 actions. When it fills up, the oldest
action is dropped. A single stroke too big for the whole pool shows "Stroke
too large to undo" instead.

### Drawings

Drawings are `.pnt` files: run-length-compressed RGB565 pixels plus a 64×86
thumbnail for the gallery.
- **Size:** a blank canvas is about 12 KB, mostly the thumbnail. The worst case
  is about 288 KB.
- **Safe saving:** a save is written to a temporary file, checked, and only
  then renamed over the old one, so a power cut can't corrupt a drawing.

## Display

The ILI9488 only accepts 18-bit colour over SPI. So the firmware keeps an
RGB565 framebuffer and converts to RGB666 while sending. At 40 MHz a full
frame of 320 × 480 × 3 bytes takes at least 92 ms on the wire.

| Measurement (40 MHz) | Time |
|---|---:|
| Full-screen flush | 139.3 ms |
| Full-screen fill | 117.8 ms |
| 64×64 rectangle | 3.84 ms |
| 432 px line | 0.31 ms |

The UI only sends the parts of the screen that changed, so most updates are
far smaller than a full frame.

## Drawing

| Measurement | Result |
|---|---|
| Touch to pixel | under 1 ms to draw, plus up to 10 ms until the next touch sample |
| 1–8 px brush | ~0.15 ms per update, 90–100 updates/s (touch is sampled at 100 Hz) |
| 24 px brush | ~0.65 ms per update, 78–93 updates/s |
| Undo of a dot | 2–3 ms |

## UI

| Event | Time |
|---|---:|
| Top-bar button | 2.6–5.7 ms |
| Toast | 9.5 ms |
| Size sheet | 42–49 ms |
| Palette sheet | 93 ms |
| Menu sheet | 123–145 ms |
| HSV picker | 179 ms to open |
| Gallery, full screen | 173 ms |

Small controls respond well under 50 ms. Large sheets take longer because they
cover most of the screen. SPI bandwidth, not the processor, is the limit.

## Web gallery

Drawings are converted to PNG while they are sent, one row at a time, with a
1 KB output buffer. The PNG is uncompressed, so every drawing is the same
417,375 bytes; that keeps the converter small and lets the browser show a
progress bar. The serial log prints how long each download took
(`[web] img0001.pnt as PNG in ... ms`).

## Targets

| Metric | Target |
|---|---|
| Touch sampling | 100 Hz |
| Touch to pixel | < 40 ms |
| 8 px brush stroke | ≥ 30 updates/s |
| Button feedback | < 50 ms |
| Save (typical drawing) | < 500 ms |
| Load | < 1 s |
| Boot to canvas | < 2.5 s |
| OTA update (400 KB) | < 60 s on a LAN |
