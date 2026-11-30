"""Runs ERC and DRC (with zone refill and schematic parity) and prints a summary.

    "C:\\Program Files\\KiCad\\10.0\\bin\\python.exe" hardware/pcb/tools/check.py

Exits non-zero when there is any ERC/DRC error or parity problem.
"""

import collections
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.dirname(HERE)
NAME = "pico-paint-pcb"
KICAD = os.environ.get("KICAD10_ROOT", r"C:\Program Files\KiCad\10.0")
CLI = os.path.join(KICAD, "bin", "kicad-cli.exe" if os.name == "nt" else "kicad-cli")
OUT = os.path.join(PROJ, "output", "reports")


def run(args):
    r = subprocess.run([CLI] + args, cwd=PROJ, capture_output=True, text=True)
    if r.returncode not in (0, 5):
        print(r.stdout, r.stderr)
        sys.exit(f"kicad-cli failed: {' '.join(args)}")


def summarise(title, items):
    counts = collections.Counter((v["severity"], v["type"]) for v in items)
    print(f"{title}: {len(items)}")
    for (sev, typ), n in sorted(counts.items()):
        print(f"  {sev:8} {typ:32} x{n}")
    return sum(n for (sev, _t), n in counts.items() if sev == "error")


PICO_PIN_GPIO = {1: 0, 2: 1, 4: 2, 5: 3, 6: 4, 7: 5, 9: 6, 10: 7, 11: 8, 12: 9, 14: 10, 15: 11,
                 16: 12, 17: 13, 19: 14, 20: 15, 21: 16, 22: 17, 24: 18, 25: 19, 26: 20, 27: 21,
                 29: 22, 31: 26, 32: 27, 34: 28}
# Board net -> firmware constant in the PAINT_PIN_MAP_PCB branch of config.h.
NET_TO_CONSTANT = {"LCD_CS": "kDisplayCs", "LCD_DC": "kDisplayDc", "LCD_RST": "kDisplayRst",
                   "LCD_MOSI": "kDisplayMosi", "LCD_SCK": "kDisplaySck", "BL_PWM": "kBacklightPin",
                   "T_CLK": "kTouchSck", "T_DIN": "kTouchMosi", "T_OUT": "kTouchMiso",
                   "T_CS": "kTouchCs", "T_IRQ": "kTouchIrq"}


def check_firmware_pins():
    """The board's Pico nets must match the firmware's PCB pin map."""
    import re
    sys.path.insert(0, HERE)
    from generate import PICO_NETS
    text = open(os.path.join(PROJ, "..", "..", "include", "config.h"), encoding="utf-8").read()
    pcb_values = {}
    for block in re.findall(r"#if PAINT_PIN_MAP_PCB\n(.*?)#else", text, re.S):
        pcb_values.update({k: int(v) for k, v in re.findall(r"constexpr uint8_t (\w+) = (\d+);", block)})
    problems = 0
    for pin, net in PICO_NETS.items():
        if net in NET_TO_CONSTANT:
            want = PICO_PIN_GPIO[pin]
            got = pcb_values.get(NET_TO_CONSTANT[net])
            if got != want:
                print(f"  pin map mismatch: {net} is on Pico pin {pin} (GP{want}) but "
                      f"{NET_TO_CONSTANT[net]} = {got}")
                problems += 1
    print(f"Firmware pin map: {len(NET_TO_CONSTANT) - problems}/{len(NET_TO_CONSTANT)} signals match")
    return problems


def main():
    os.makedirs(OUT, exist_ok=True)
    erc = os.path.join(OUT, "erc.json")
    drc = os.path.join(OUT, "drc.json")
    run(["sch", "erc", "--format", "json", "--severity-all", "-o", erc, NAME + ".kicad_sch"])
    run(["pcb", "drc", "--format", "json", "--severity-all", "--schematic-parity", "--refill-zones",
         "--save-board", "-o", drc, NAME + ".kicad_pcb"])
    errors = 0
    erc_items = [v for sheet in json.load(open(erc))["sheets"] for v in sheet["violations"]]
    errors += summarise("ERC", erc_items)
    rep = json.load(open(drc))
    errors += summarise("DRC", rep.get("violations", []))
    errors += summarise("Unconnected", rep.get("unconnected_items", []))
    errors += summarise("Schematic parity", rep.get("schematic_parity", []))
    errors += check_firmware_pins()
    if "-v" in sys.argv:
        for group in ("violations", "unconnected_items", "schematic_parity"):
            for v in rep.get(group, []):
                items = "; ".join(i["description"] for i in v.get("items", []))
                print(f"[{v['type']}] {v['description']} :: {items}")
        for v in erc_items:
            items = "; ".join(i["description"] for i in v.get("items", []))
            print(f"[ERC {v['type']}] {v['description']} :: {items}")
    sys.exit(1 if errors else 0)


if __name__ == "__main__":
    main()
