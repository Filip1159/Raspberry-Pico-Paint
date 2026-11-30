# Pico Paint case

Two printed parts: a plain rectangular box made of a **front** tub with the
screen window, and a **lid**. The 18650 holder lies across the case behind the
display, below the carrier board, and the lid has an opening over the cell. The
power switch is a slide switch in the side wall, with the same slot as the
[Snake-EX2-AVR](https://github.com/Filip1159/Snake-EX2-AVR) case.

Outside size: 83.0 × 112.8 × 33.4 mm.

| Front | Back |
|---|---|
| ![front](preview/1_front.png) | ![back](preview/2_back.png) |

## Files

| Path | What it is |
|---|---|
| `stl/front.stl`, `stl/lid.stl` | print these |
| `pico-paint-case.f3d` | Fusion design: both parts plus reference models of the module, carrier, Pico, sockets, standoffs, holder and switch |
| `PicoPaintCover/` | Fusion script that builds everything; all dimensions are constants at its top |
| `preview/` | renders and `build_log.txt` (sizes, clearances and the interference check) |

To change the case, edit the constants in `PicoPaintCover/PicoPaintCover.py`
and run it in Fusion: **Utilities → Scripts and Add-Ins → +** (add from this
computer) → pick `PicoPaintCover` → **Run**. A rebuild replaces the timeline
group "Pico Paint case" and re-exports the STLs and previews.

## Dimensions it is built on

- **Display module:** LCDwiki MSP4021 outline drawing (61.74 × 108.04 mm,
  the same as the KMRTM40045 module):
  - holes 3.42 / 3.00 mm from the edges;
  - glass face 4.05 mm in front of the module PCB;
  - visible area 55.68 × 83.52 mm, 15.12 mm from the header edge;
  - parts on its back at most 3.0 mm tall.
- **Pico:** plugged into two 1×20 female sockets (8.5 mm) on the carrier, on
  its own soldered male headers (2.5 mm plastic). Its pin tips end 3.0 mm
  short of the module's back parts.
- **Display connection:** the Pico on sockets needs 14 mm, more than a
  carrier plugged straight onto the module allows. So a second 1×14 female
  stacking header, with its legs cut to 6 mm, goes between J1 and the module's
  header:
  - 2.56 + 8.5 + 8.5 = 19.56 mm;
  - the 20 mm standoffs set the height, and the pins take up the 0.44 mm
    difference.
- **Battery holder:** 1×18650 holder with the cell fitted, 78 × 21 × 20 mm.
  Check yours. It is longer than the display is wide, so it sets the case
  width (78 + 1 mm clearance + 2 × 2 mm walls = 83 mm).
  - It lies across the case 1.5 mm past the carrier's end, with its open side
    towards the lid.
  - Its ends rest on two blocks beside the module, between two lips, and one
    screw at each end holds it to its block.
  - Its back is 0.5 mm from the tallest parts on the module's back.
- **Power switch:** the slide switch from the Snake-EX2-AVR case. It sits in a
  6 × 12 mm slot, 10 mm deep, in the USB-side wall near the top, with the lever
  sticking out of the side. It has the same two Ø2 mm screw holes as in that
  case, 15 mm apart and 8 mm deep, on either side of the slot.

## Parts

| Qty | Part | Where |
|---|---|---|
| 10 | M3 × 10 flat head (countersunk) screw | 4 front, 4 lid, 2 holder |
| 4 | M3 standoff F-F, 20 mm | module holes → carrier H1/H2, and → lid |
| 1 | 1×14 stacking header (female, 8.5 mm, long legs cut to 6 mm) | between J1 and the module's header |
| 1 | slide switch, as in Snake-EX2-AVR | USB-side wall |
| 2 | M2 self-tapping screw (as in Snake-EX2-AVR) | switch |
| — | Kapton tape | back of the holder (towards the module) |

The two 1×20 Pico sockets are in the carrier's parts list (`hardware/pcb`).

## Screws

All the M3 screws are the same M3 × 10 flat head. The countersinks are 6.8 mm
across, so ISO 10642 heads sit flush and smaller DIN 965 heads sit slightly
below the surface.

| Where | Clamped | Thread engaged |
|---|---|---|
| Front → module → standoffs (4) | 7.55 mm: front plate, glass gap, module PCB | 2.45 mm (about 5 turns) |
| Lid → carrier → standoffs, header end (2) | 5.8 mm | 4.2 mm |
| Lid → standoffs, far end (2) | 5.8 mm | 4.2 mm |
| Holder → support blocks (2) | 1.5 mm holder floor | 8.5 mm into a 2.6 mm pilot hole |

- **Front screws:** 2.45 mm of engagement is enough to hold the module, but
  it is the least. Use M3 × 12 there if you want more bite (4.45 mm).
- **Holder screws:** they go in from inside the holder, 4 mm from each end,
  centred across it. Drill and countersink the holder's floor there unless it
  already has holes in those spots. If yours has holes elsewhere, change
  `HOLDER_SCREW_INSET` in the script.
  - A screw nearer the middle isn't possible, because the holder sits over
    the module with no room behind it.
  - The tips end 0.95 mm behind the front plate's inner face, so the front
    stays closed.
- **Switch:** it keeps the two M2 screws, because its flange holes are sized
  for M2, as in the Snake-EX2-AVR case.

## Printing

- Front: print face down. The USB and switch openings and the holder blocks
  print without supports.
- Lid: print outer side down.
- PLA or PETG, 0.2 mm layers, 3 walls.

## Assembly

1. Lay the front face down. Put the module in glass down, with its header
   at the end away from the switch.
2. Screw the module to the front with four M3 × 10 screws, into the four
   20 mm standoffs.
3. Solder the wires to the switch, put it into its slot with the lever out, and
   fix it with the two M2 screws. Solder its wires to J3.
4. Put Kapton tape over the rivets on the holder's back. Solder its leads to
   J2. Lay it on the two blocks beside the module, open side up, between the
   lips, and screw it down with two M3 × 10 screws from inside.
5. Plug the extension socket onto the module's header and the carrier onto it.
   Its H1/H2 rest on the two header-end standoffs.
6. Plug the Pico into its sockets.
7. Close the lid:
   - its two posts locate in the carrier's H3/H4;
   - fit four M3 × 10 screws; at the header end they go through the
     carrier into the standoffs;
   - the lid's pads hold the holder's ends down.
8. Put the cell in through the opening in the lid, with the switch off.

To charge, take the cell out through the lid opening.

## Notes

- **Bezel gap:** the bezel stays 0.3 mm off the touch panel. A resistive panel
  pressed at its edge reports false touches.
- **USB plug:** the Pico's USB socket is 11.6 mm inside the outer wall, because
  the case is wider than the module. The plug's moulding has to go about 5 mm
  into the 12 × 9 mm opening, so use a cable with a slim plug.
- **BOOTSEL:** not reachable with the case closed. USB and OTA uploads don't
  need it.
- **Trim** the sockets' legs to 1.5 mm on the carrier's copper side. The lid
  is 2.2 mm behind the board.
- **Shape:** a narrower case would need either the ears of the earlier
  version, or the cell lengthways, which would make it about 148 mm long.
