# Wiring

The display module is a **4.0" TFT SPI 480×320 V1.0** (`KMRTM40045-SPI`):
an ILI9488 display, an HR2046 touch controller (XPT2046-compatible) and a
14-pin 2.54 mm header. Its microSD slot is not used.

Header pins, top to bottom:

`T_IRQ, T_OUT, T_DIN, T_CS, T_CLK, SDO(MISO), LED, SCK, SDI, D/C, RESET, CS, GND, VCC`

`T_OUT` is the touch controller's data output (MISO).

## Pin maps

There are two pin maps. The breadboard map is the default. The
[carrier PCB](../hardware/pcb/README.md) uses its own map so that its
single-sided tracks don't cross; build it with the `pico2w_pcb` environment.
Both are defined in `include/config.h`.

| Function | Module pin | Breadboard | Carrier PCB |
|---|---|---|---|
| Power | VCC | 3V3 | 3V3 |
| Ground | GND | GND | GND |
| Display CS | CS | GP17 | GP16 |
| Display D/C | D/C | GP16 | GP18 |
| Display reset | RESET | GP20 | GP17 |
| Display data | SDI | GP19 | GP19 |
| Display clock | SCK | GP18 | GP22 |
| Display MISO | SDO(MISO) | not connected | not connected |
| Backlight | LED | GP21 | GP26 |
| Touch clock | T_CLK | GP10 | GP14 |
| Touch data in | T_DIN | GP11 | GP11 |
| Touch data out | T_OUT | GP12 | GP8 |
| Touch CS | T_CS | GP13 | GP12 |
| Touch IRQ | T_IRQ | GP14 | GP7 |

The display uses SPI0 and the touch controller SPI1. GP23, GP24, GP25 and GP29
belong to the Pico W's wireless chip; don't use them.

## Why two SPI buses?

The ILI9488 doesn't release its SDO/MISO line when it isn't selected, so
sharing MISO with the touch controller corrupts the touch readings. The module
has separate touch pins, so the display gets SPI0, the touch controller gets
SPI1, and the display's SDO stays unconnected. The firmware never reads from
the display.

## Power and backlight

- Run the module from the Pico's 3.3 V output.
- Put 100 µF and 100 nF capacitors across VCC and GND near the display's
  header.
- Budget 100–200 mA for the display and backlight, plus up to ~200 mA in Wi-Fi
  peaks.

On this module the `LED` pin is a control input for an onboard backlight
transistor, not the LED supply: high is on, low is off. Drive it from a GPIO
through 1 kΩ, with 10 kΩ to GND so the backlight stays off while the Pico
boots. The firmware dims it with PWM.

```
Pico 2 W                         Module
GP21 ──── 1k ────┬────────────── LED
                 │
                10k
                 │
GND ─────────────┴────────────── GND
3V3 ──────────────────────────── VCC
```

To check your module: with `LED` open the backlight is off, and 3.3 V through
1 kΩ turns it on while drawing only a few mA. If your variant draws ~100 mA
there, the pin is the raw LED supply. In that case, switch it with a
logic-level MOSFET, never straight from a GPIO.
