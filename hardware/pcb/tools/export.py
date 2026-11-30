"""Exports everything needed to make the board at home (and at a fab).

    "C:\\Program Files\\KiCad\\10.0\\bin\\python.exe" hardware/pcb/tools/export.py

Writes hardware/pcb/output/:
  toner/1_fit_check.pdf          print on plain paper first (see README)
  toner/2_copper_PRINT_AS_IS.pdf laser-print for toner transfer onto the copper
  toner/3_silkscreen_top.pdf     optional: component-side labels (already mirrored)
  assembly/                      placement drawing, schematic, BOM, renders
  drill/                         Excellon drill file, drill map and hole counts
  gerbers/                       standard Gerbers in case you order the board
"""

import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.dirname(HERE)
NAME = "pico-paint-pcb"
KICAD = os.environ.get("KICAD10_ROOT", r"C:\Program Files\KiCad\10.0")
CLI = os.path.join(KICAD, "bin", "kicad-cli.exe" if os.name == "nt" else "kicad-cli")
OUT = os.path.join(PROJ, "output")
PCB = NAME + ".kicad_pcb"
SCH = NAME + ".kicad_sch"


def cli(*args):
    r = subprocess.run([CLI, *args], cwd=PROJ, capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout, r.stderr)
        sys.exit("kicad-cli failed: " + " ".join(args))


def pdf(path, layers, *extra):
    cli("pcb", "export", "pdf", "--mode-single", "--layers", layers, "--black-and-white",
        "--exclude-value", *extra, "-o", path, PCB)


def main():
    for sub in ("toner", "assembly", "drill", "gerbers"):
        shutil.rmtree(os.path.join(OUT, sub), ignore_errors=True)
        os.makedirs(os.path.join(OUT, sub))
    t = lambda name: os.path.join(OUT, "toner", name)  # noqa: E731
    a = lambda name: os.path.join(OUT, "assembly", name)  # noqa: E731

    # Toner transfer. The copper is on the bottom, so the B.Cu plot is printed
    # as-is: laying the sheet face-down on the copper mirrors it correctly.
    # Small drill marks leave a dimple in each pad that centres the drill bit.
    pdf(t("1_fit_check.pdf"), "User.1", "--drill-shape-opt", "0")
    pdf(t("2_copper_PRINT_AS_IS.pdf"), "B.Cu,Edge.Cuts,User.2", "--drill-shape-opt", "1")
    pdf(t("3_silkscreen_top.pdf"), "F.SilkS,Edge.Cuts,User.2", "--mirror", "--drill-shape-opt", "0",
        "--exclude-refdes")

    # Assembly references.
    cli("pcb", "export", "pdf", "--mode-single", "--layers", "F.SilkS,F.Fab,Edge.Cuts",
        "--include-border-title", "-o", a("placement_top.pdf"), PCB)
    cli("sch", "export", "pdf", "-o", a("schematic.pdf"), SCH)
    cli("sch", "export", "bom", "--fields", "Reference,Value,Footprint,${QUANTITY}",
        "--labels", "Refs,Value,Footprint,Qty", "--group-by", "Value,Footprint",
        "-o", a("bom.csv"), SCH)
    for side in ("top", "bottom"):
        cli("pcb", "render", "--side", side, "-w", "1000", "-h", "1100", "--background", "opaque",
            "-o", a(f"render_{side}.png"), PCB)

    # Drilling and optional fab output.
    drill = os.path.join(OUT, "drill") + os.sep
    cli("pcb", "export", "drill", "--generate-map", "--map-format", "pdf", "--generate-report",
        "--report-path", os.path.join(drill, "drill_report.txt"), "-o", drill, PCB)
    cli("pcb", "export", "gerbers", "--layers", "B.Cu,F.SilkS,B.Mask,F.Mask,Edge.Cuts",
        "-o", os.path.join(OUT, "gerbers") + os.sep, PCB)
    shutil.copy(os.path.join(drill, NAME + ".drl"), os.path.join(OUT, "gerbers"))
    print("exported to", OUT)


if __name__ == "__main__":
    main()
