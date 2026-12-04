# Pico Paint carrier board

A single-sided "backpack" board that plugs straight into the 4.0" display
module's 14-pin header and screws to the module's two holes on the header
side. It is as wide as the module but only 64 mm tall (the module is 108 mm),
so it covers the top part of the module's back. Two more holes at its own
bottom corners are for fixing it to the case. It carries the Pico 2 W, the display's backlight resistors and supply filtering, and a
battery input. The battery is one 18650 Li-ion cell in a holder, charged
outside the device; the holder and an external power switch connect with
wires. A Schottky diode joins the battery to the Pico.

It is designed for **home etching by toner transfer**:

- copper on one side only, no vias, no wire links;
- every part is through-hole, on the plain side;
- tracks are 0.7 mm (signals) and 1.0–1.2 mm (power), with at least 0.5 mm
  between copper;
- pads are enlarged, and each has an etched dimple that centres the drill bit.

| Component side | Copper side (seen from below) |
|---|---|
| ![top](output/assembly/render_top.png) | ![bottom](output/assembly/render_bottom.png) |

> **Status:** designed and checked in KiCad 10: ERC, DRC, schematic-to-board
> comparison and firmware pin map are all clean. **Not built yet.** The module
> dimensions come from the LCDwiki MSP4021 outline drawing (same board size);
> still do the fit check (step 1) before
> etching.

## Files

| Path | What it is |
|---|---|
| `pico-paint-pcb.kicad_pro/.kicad_sch/.kicad_pcb` | KiCad 10 project (open in KiCad as usual) |
| `pico_paint.pretty/` | Toner-transfer footprints (enlarged pads) |
| `output/toner/1_fit_check.pdf` | Paper check of holes, header position and pin order |
| `output/toner/2_copper_PRINT_AS_IS.pdf` | **The sheet for toner transfer** |
| `output/toner/3_silkscreen_top.pdf` | Optional labels for the component side (pre-mirrored) |
| `output/drill/` | Drill map and hole list |
| `output/assembly/` | Schematic, BOM, placement drawing, renders |
| `output/gerbers/` | Standard Gerbers + drill file, if you ever order it |
| `tools/` | Scripts that generate, check and export everything |

## Firmware

The board needs its own pin map so that no tracks cross. It is selected at
build time; the default build still matches the breadboard wiring.

```sh
pio run -e pico2w_pcb -t upload      # USB
pio run -e pico2w_pcb_ota -t upload  # OTA, as for pico2w_ota
```

| Signal | Breadboard (default) | PCB (`-DPAINT_PIN_MAP_PCB=1`) |
|---|---|---|
| Display CS / D/C / RESET | GP17 / GP16 / GP20 | GP16 / GP18 / GP17 |
| Display SCK / MOSI (SPI0) | GP18 / GP19 | GP22 / GP19 |
| Backlight PWM | GP21 | GP26 (through R1) |
| Touch CLK / MOSI / MISO (SPI1) | GP10 / GP11 / GP12 | GP14 / GP11 / GP8 |
| Touch CS / IRQ | GP13 / GP14 | GP12 / GP7 |

`tools/check.py` fails if the board and `include/config.h` disagree.

## Parts

| Ref | Part | Notes |
|---|---|---|
| U1 | Raspberry Pi Pico 2 W with soldered 2.54 mm male headers | plugs into the two sockets below |
| — | 2× 1×20 female socket, 2.54 mm, 8.5 mm tall | for the Pico; 8 legs are cut, see assembly |
| J1 | 1×14 female socket, 2.54 mm, 8.5 mm tall | towards the module header |
| — | 1×14 stacking header (female, 8.5 mm, long legs), not soldered | extension between J1 and the module header; legs trimmed to 6 mm, see *Stack height* |
| J2 | wire pads BAT+ / BAT− | to the 18650 holder |
| J3 | wire pads SWITCH | to your power switch (any on/off switch, ≥1 A) |
| — | 1× 18650 holder with wire leads | |
| — | 18650 Li-ion cell, **protected** (see *Battery*) | or a bare cell + 1S protection board |
| D1 | 1N5817 Schottky diode | band to the "K" mark |
| R1 | 1 kΩ, 0.25 W | backlight series resistor |
| R2 | 10 kΩ, 0.25 W | backlight pull-down |
| C1 | 100 µF 10 V electrolytic, ⌀6.3 mm, **max 8 mm tall** | + to the square pad |
| C2 | 100 nF ceramic, 2.5 mm pitch | |
| H1, H2 | 2× printed spacer, 23 mm + M3 screws (`hardware/case`) | to the module; length = connector stack |
| H3, H4 | — | located by posts on the case lid |
| — | single-sided laminate, at least 65 × 68 mm | FR4 recommended |
| — | B327 (sodium persulfate) etchant | |

## 1. Fit check (before etching)

1. Print `output/toner/1_fit_check.pdf` on plain paper at **100 % / Actual
   size** (no "fit to page"). Measure the scale bar: it must be 50.0 mm.
2. Put the display module face down, back up, with the header at the top.
   Lay the sheet on it, printed side up.
3. Check that:
   - the 14 header pins sit in the 14 circles;
   - the labels match the module's (VCC on the left in this view);
   - the four corner holes line up. The sheet shows the whole module; the
     carrier itself ends at the dashed line.

If anything is off, measure the module with a caliper and edit the values at
the top of `tools/generate.py`:

| Value | Meaning | From the MSP4021 drawing |
|---|---|---|
| `MODULE_W`, `MODULE_H` | module PCB size | 61.74 × 108.04 mm |
| `HOLE_INSET_X`, `HOLE_INSET_Y` | hole centre to the long / short edges | 3.42 / 3.00 mm |
| `HDR_Y` | header pin row to the header edge | 2.00 mm |
| `HDR_DX` | header centre offset from the board centre | 0 mm |

Then regenerate (see *Changing the board*) and print the fit check again.

## 2. Toner transfer and etching

1. Print `2_copper_PRINT_AS_IS.pdf` with a **laser** printer at 100 %:
   - **do not mirror it**: the copper is on the bottom, and laying the sheet
     face down onto the copper produces the correct orientation;
   - turn toner saving off and use the darkest setting;
   - use glossy paper (chalk/magazine paper or toner-transfer paper);
   - check the 50 mm bar again.
2. Cut the laminate slightly larger than the board. Scrub the copper with
   steel wool or a scouring pad until it is bright. Degrease it with
   isopropyl alcohol or acetone, and don't touch it afterwards.
3. Lay the print toner side down on the copper and tape it on the back. Iron
   it with a hot iron (no steam) and firm pressure for 3–5 minutes, then let
   it cool.
4. Soak it in warm water for 10–20 minutes, then rub the paper off gently
   with your fingers.
5. Inspect the result. Fill any gaps with a permanent marker or paint pen.
   The fine areas are the Pico rows and the socket row (0.64 mm between pads).
6. Etch in B327 according to the pack (typically about 100 g per 500 ml of
   water). Keep it at 40–50 °C and agitate. Wear gloves and goggles, use a
   plastic tray, and ventilate. Take the spent etchant to a hazardous-waste
   collection point; don't pour it down the drain.
7. Remove the toner with acetone.
8. With a multimeter, check for shorts between neighbouring Pico pads and
   socket pads, and between GND and each of +3V3, VSYS and BAT+.

## 3. Drilling, outline, finish

Drill from the copper side; the dimple in each pad centres the bit.

| Drill | Holes | For |
|---|---|---|
| 0.8 mm | 8 | R1, R2, C1, C2 |
| 1.0 mm | 46 | Pico, J1 |
| 1.1 mm | 6 | D1, J2, J3 (wire pads) |
| 3.2 mm | 4 | mounting holes (H1, H2 to the module; H3, H4 to the case) |
| 3.5 mm | 1 | wire pass-through (no pad: drill the clear ring in the copper fill) |

Cut or score-and-snap along the outline, then file the edges to the line.
Protect the copper with rosin flux in isopropyl alcohol, or tin it.

Optionally, transfer `3_silkscreen_top.pdf` onto the plain side, aligned
through the drilled holes. It is already mirrored.

## 4. Assembly

1. **Pico sockets.** The Pico plugs into two 1×20 female sockets, on its own
   soldered male headers (plastic under the Pico, long legs down). Leave the
   Pico's pins as they are. Instead, clip these 8 legs of the **sockets** flush
   with their plastic: they have no holes, and tracks run where they would go.
   The board's silkscreen marks them with an X.

   | Row | Pin (GPIO) |
   |---|---|
   | GP0 side | 2 (GP1), 5 (GP3), 17 (GP13) |
   | VBUS side | 30 (RUN), 32 (GP27), 33 (AGND), 34 (GP28), 35 (ADC_VREF) |

2. **Low parts first:**
   - R1 (1 k) is the left resistor and R2 (10 k) the right one;
   - D1 with its band at "K";
   - then C2.
3. **J1 socket.** Plug the extension socket onto the module's header and J1
   onto it, fit the two printed spacers, then solder J1. This keeps it straight
   and aligned with the holes.
4. **Pico sockets.** Plug both sockets onto the Pico's pins so that they line
   up, put them in the board (USB at the edge marked "USB"), and solder the 32
   remaining legs on the copper side. Trim them to about 1.5 mm; the case
   leaves 2.0 mm behind the board. Then unplug the Pico until the end.
5. **C1.** Put + on the square pad, keep it low, and bend it over if needed.
6. **Stack height.** The Pico on its sockets stands 14 mm off the board, more
   than the 11 mm that J1 alone gives under the module. So a second 1×14
   socket goes between J1 and the module's header:
   - module header plastic + extension + J1 = 2.56 + 8.5 + 8.5 = 19.56 mm
     on paper;
   - the built stack measured 23 mm from the module's PCB to the carrier,
     and the case's printed spacers are made to that. Measure yours and see
     `CARRIER_GAP` in the case script.

   Use a stacking header (Arduino-shield type: female on top, long legs) and
   cut its legs to 6 mm, the length of a normal male pin, so its body sits on
   J1. An ordinary female socket's 3 mm legs would barely reach J1's
   contacts.

   Only H1 and H2 go to the module. Until the board is in its case, its
   bottom edge is held by the sockets and those two spacers alone, so don't
   press on it; in the case, H3 and H4 carry it.
7. **Switch (J3).** Solder two wires from your switch to the SWITCH pads.
   Either way round works.
8. **Battery holder (J2).** Solder the holder's leads to BAT+ / BAT−. **Check
   the polarity at the holder's contacts with a multimeter;** lead colours
   are not always right.
   - The holder goes in the case (`hardware/case`): across the case behind
     the display, just past this board's end. Run the wires through the WIRES
     hole.
   - The cell comes out through an opening in the case lid for charging.
   - Insert the cell last, with the switch off.

## Power

- On battery: cell → switch → D1 → the Pico's VSYS. The Pico makes 3.3 V for
  itself and the display, as on the breadboard.
- With USB plugged in, the Pico runs from USB whatever the switch position.
- **The board does not charge the cell.** D1 stops the USB supply from
  flowing back into it, so USB and the battery can be connected at the same
  time.
- D1 also protects against a cell inserted the wrong way round: nothing
  flows.
- Charge cells in a proper Li-ion charger, outside the device.

## Battery

- **Over-discharge protection is needed, and the board has none.** Without
  it the Pico keeps draining the cell after the screen goes dark, below the
  ~2.5 V that damages it. A deeply discharged cell is unsafe to recharge.
  Use one of:
  - a **protected** 18650: it has a small protection board under the wrapper
    and is a few mm longer (~69–70 mm), so check that it fits your holder;
  - a **bare cell + a 1S protection board** (DW01 + 8205, e.g. "BMS 1S
    3A"). Wire it between the holder and J2: B+/B− to the holder, P+/P− to
    J2. This also cuts off a short in the wiring, which a bare 18650 would
    otherwise feed with tens of amps.
- **Voltage after D1:** the 1N5817 drops about 0.3 V at this load, so VSYS
  runs from about 3.9 V (full cell) down to about 2.2 V (cell protection cuts
  off at ~2.5 V). The Pico's buck-boost regulator makes 3.3 V from anything
  between 1.8 and 5.5 V, and the display runs from that 3.3 V. So everything
  works over the whole range. The diode costs about 8–10 % of runtime, not
  capacity. A firmware battery gauge reading VSYS must add the ~0.3 V back.
- Assuming 200–250 mA average draw (estimated, not measured), a 2500–3000 mAh
  cell gives roughly 10 hours.
- **Used or recycled cells:** before using one,
  - measure it: don't use cells below 2.5 V, or ones that drop noticeably
    after resting a few days;
  - discard any cell that is dented, swollen, rusty or has a torn wrapper.
- Never put two cells in series (8.4 V is too much for the Pico). Parallel
  cells need matched voltages.
- The firmware doesn't measure the battery yet. The Pico can read VSYS on its
  ADC, so a low-battery warning or shutdown could be added later.

## Things to know

- The Pico W antenna sits under the display's back, so expect shorter Wi-Fi
  range than on the bench. The board keeps copper fill away from the antenna
  end.
- BOOTSEL faces the display. To reach it, unplug the display from J1; normal
  USB and OTA uploads don't need it.
- First power-up: test on USB with no cell in the holder first, then add the
  cell.

## Changing the board

Everything is generated from `tools/generate.py`: parts, nets, placement,
routing and rules. Edit it, then run, with KiCad 10's Python:

```powershell
& "C:\Program Files\KiCad\10.0\bin\python.exe" hardware\pcb\tools\generate.py
& "C:\Program Files\KiCad\10.0\bin\python.exe" hardware\pcb\tools\check.py
& "C:\Program Files\KiCad\10.0\bin\python.exe" hardware\pcb\tools\export.py
```

Edits made in the KiCad GUI are overwritten the next time `generate.py`
runs.
