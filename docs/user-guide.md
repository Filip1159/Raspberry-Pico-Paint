# Pico Paint user guide

Pico Paint is a small offline drawing tablet built on a **Raspberry Pi Pico 2 W**
with a 4" **ILI9488 320×480 portrait** display and a resistive touch panel. It
boots straight into a canvas, saves drawings to internal flash, and uses Wi-Fi
only for optional over-the-air updates.

The illustrations in this guide are UI mockups, not photographs of the panel.

## Quick start

1. Switch the device on, or power the Pico over USB. The splash screen shows
   the palette mark, the firmware version and **Hold to skip**.
2. Wait for the splash to finish, or hold a finger on the screen to skip it.
   The canvas opens with white paper and the top bar visible.
3. Draw with a finger or a soft stylus. The default tool is a brush with the
   selected colour and size.
4. Tap the menu button (far right of the top bar) to save, open the gallery or
   change settings.

The app never requires Wi-Fi for drawing, saving, loading or calibration.

![Canvas layout](mockups/canvas.svg)

## The top bar

The top bar is 48 px high and contains six 44×44 touch targets:

| Button | Action |
|---|---|
| Brush icon | Open the tool sheet: brush, eraser, line, rectangle, ellipse, fill and eyedropper |
| Size dots | Choose a brush size / shape line width from 1 to 32 px |
| Colour circle | Open the palette, recent colours or the HSV picker |
| Undo arrow | Undo the last action; disabled when there is nothing to undo |
| Redo arrow | Redo the last undone action; disabled when there is nothing to redo |
| Menu lines | New canvas, Save, Save as, Gallery, Settings, Wi-Fi & OTA, About |

Drawing is clipped to the white canvas below the top bar. Releasing a shape
outside the canvas cancels the preview; releasing a freehand stroke at the edge
clips it to the canvas.

## Tools and colour

- **Brush** paints with the current colour and size.
- **Eraser** paints paper white.
- **Line**, **Rectangle** and **Ellipse** show a live preview while you drag;
  the preview is exactly what is drawn on release. They are stroked with the
  current size (1–32 px, the same setting as the brush; the size sheet reads
  `Line width` while a shape tool is active). Lines have round ends like a
  brush stroke; rectangles keep square corners. The **Outline/Filled** option
  is available for rectangle and ellipse, and filled shapes preview filled.
- **Fill** floods the connected area under your finger with the current colour.
  Very complex fills may be refused with `Fill area too complex` and leave the
  canvas unchanged.
- **Eyedropper** picks the colour under your finger.

The palette has 24 swatches, five recent colours and an HSV picker. In the HSV
picker, drag inside the hue bar and the saturation/value square, then tap
**Use** to apply the preview or **Cancel** to leave the previous colour.

## Saving and the gallery

- **Save** overwrites the current file. If the drawing has no name yet, Pico
  Paint opens **Save as** instead.
- **Save as** proposes the next free `imgNNNN.pnt` name and asks for
  confirmation.
- **Gallery** shows up to four drawings per page with thumbnails and names.
  Tap a drawing to open the load confirmation. If the current canvas has
  unsaved changes, the confirmation warns you first.
- Long-press a gallery item to open the delete confirmation.
- **New canvas** asks before clearing the drawing and undo history.

Drawings are stored as `.pnt` files in LittleFS. A 15 s autosave protects a
dirty drawing. If the device resets unexpectedly, the next boot offers
**Restore** or **Discard** for the last autosave.

## Settings

Open **Menu → Settings**.

![Settings layout](mockups/settings.svg)

| Setting | What it does |
|---|---|
| **Rotation** | Switches between upright and 180°-flipped portrait. Tap the row to flip. Landscape is not supported. |
| **Brightness** | Four steps: 25%, 50%, 75% and 100%. The value is saved immediately. |
| **Wi-Fi & OTA** | Turns the wireless/OTA subsystem on or off. The choice is saved and applied immediately, then restored on boot. It is disabled when no credentials are configured or when storage is too low to enable OTA. |
| **Calibrate** | Starts the four-corner touch calibration: tap each crosshair firmly. The result is saved and used from then on. |
| **Storage** | Opens storage details: mount status, total/used/free space, file count and the OTA reserve. |
| **About** | Shows firmware, build and hardware information. |
| **Wi-Fi info** | Opens the full Wi-Fi & OTA status screen. |

Storage keeps a **700 KB** reserve for OTA staging. Drawings can still be saved
below that reserve, but the app warns `OTA low` and the OTA server stays paused
until space is freed.

### Rotation and touch

Only the two portrait orientations are supported: **upright** and **flipped**.
Calibration is stored in the upright orientation and flipped automatically when
the display is upside down, so recalibration is not needed after changing
rotation.

### Idle and wake

- After **60 seconds** without touch, the backlight dims.
- After **5 minutes**, the backlight turns off.
- Touch the screen to wake it. The first press while the screen is off only
  wakes the display, so it cannot accidentally press a hidden button.
- Calibration, the recovery self-tests and an active OTA keep the display awake.

## Wi-Fi and OTA

Wi-Fi is optional. See **[OTA updates](ota.md)** for credentials, the upload
command and Windows/WSL notes.

The Wi-Fi & OTA screen shows:

- whether credentials are configured;
- the connection state, IP address, hostname and OTA port;
- signal strength;
- whether the update server is listening or paused;
- the last OTA error;
- a toggle for the radio and OTA server.

The device stays usable offline. Enabling Wi-Fi never blocks painting, and a
failed update returns to the canvas with a toast while keeping the drawing.

### Downloading drawings

While Wi-Fi is connected, the device also serves a small web gallery. The
Wi-Fi & OTA screen shows its address under **Drawings in a browser**, for
example `http://192.168.1.42`. Open it in a browser on the same network.

- Every saved drawing is listed with a thumbnail, newest first, and the
  time it was last saved, in your browser's time zone.
- Tap a thumbnail to view the drawing larger; close the preview with the ×,
  Esc or a tap outside it.
- **PNG** downloads the drawing as an ordinary 320×432 image.
- **.pnt** downloads the original file, as a backup.

The device has no clock of its own: it sets its time from the internet
(`pool.ntp.org`) when Wi-Fi connects. Drawings saved before that, or while
offline, are listed without a time until they are saved again.

The gallery is read-only: nothing can be changed or deleted from the browser,
and there is no password, so anyone on your network can see the drawings. The
autosave isn't listed; save the drawing first. The screen pauses for about a
second while a drawing is being sent.

Wi-Fi doesn't start while storage is below the 700 KB reserve, so the gallery
isn't available then. Delete a drawing on the device to make room.

## Recovery mode

Pico Paint can enter a small recovery/safe mode in two ways:

1. **Hold a finger on the touch panel while powering on.**
2. **Three boots in a row that don't stay up for five seconds**, for example
   after a crash loop.

Recovery mode skips Wi-Fi and autosave so the device can be diagnosed without
networking or background writes.

![Recovery mode](mockups/recovery.svg)

| Action | What it does |
|---|---|
| **Display test** | Shows full-width red, green, blue, yellow, white and black bands. Tap **Back** to return. |
| **Touch test** | Draws a crosshair at the last touch and shows the mapped `x/y` and raw controller values. Tap **Back** to return. |
| **Storage test** | Opens the normal storage details page. The back button returns to recovery mode. |
| **Continue** | Continues to the canvas, with Wi-Fi and autosave off until the next restart. |
| **Restart** | Reboots normally. |

If the device is stuck in a boot loop, recovery mode lets you confirm that the
display, touch panel and filesystem are responding before reflashing over USB.

## Troubleshooting

| Symptom | Check |
|---|---|
| Drawings do not save | Settings → Storage must show mounted storage. `Storage unavailable` means the LittleFS partition did not mount; reflash over USB. |
| Touch is offset | Run Settings → Calibrate and tap each crosshair firmly. |
| Touch feels upside down after changing rotation | The app flips calibration automatically; if it is still wrong, recalibrate in the current rotation. |
| Screen is dark | Touch it to wake. After 5 minutes the backlight turns off; this is not a reset. |
| Wi-Fi toggle is disabled | Add credentials in `include/secrets.h` and rebuild, or free space so at least 700 KB is available for OTA. |
| Gallery page doesn't open | Wi-Fi & OTA must be on and connected, and the browser on the same network. Use the address from the Wi-Fi & OTA screen. |
| OTA refuses to start | The storage reserve is low, the device is offline, or the OTA server is disabled. See [OTA updates](ota.md). |
| Device loops at boot | Hold touch at power-on for recovery mode, then run the three self-tests. If storage still fails, reflash over USB in BOOTSEL mode. |
| Device is completely unresponsive | Unplug it, hold BOOTSEL while reconnecting, and flash the USB build. Gallery and settings normally survive a USB reflash. |

## Building and flashing

The [README](../README.md) lists all the build environments. The short
version:

```bash
pio run -e pico2w_usb -t upload       # first flash over USB (pico2w_pcb for the carrier board)
pio run -e pico2w_ota -t upload       # later updates over Wi-Fi (pico2w_pcb_ota)
```

For WSL2 OTA uploads, use `tools/ota_windows.sh` as described in
[docs/ota.md](ota.md).
