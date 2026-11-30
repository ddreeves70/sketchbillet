#!/usr/bin/env python3
"""Checks SketchBillet's drawing exports with outside readers: Phase 4's PDF and DXF test.

Builds a plate with a hole and two drawing sheets with sketchbillet_cli, exports
them as a PDF, as DXFs (each sheet, and the top view alone for a cutter), and reads
them back with programs that aren't SketchBillet's:

- pypdf (and qpdf, if it's there) for the PDF: it opens strictly, has a page of
  each sheet's real size, and its text is the title block's and the views' names;
- ezdxf for the DXFs: it audits them without errors, and finds the plate's
  outline and hole where the model has them, on the right layers.

  check_exports.py --sketchbillet-cli <path>

Exits 77 (skipped) if pypdf or ezdxf isn't installed: `python3 -m pip install
pypdf ezdxf`. CI installs them.
"""
import argparse
import math
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

try:
    import ezdxf
    from ezdxf import recover
    import pypdf
except ImportError as e:  # pragma: no cover - depends on the computer
    print(f"skipped: {e.name} isn't installed (python3 -m pip install pypdf ezdxf)")
    sys.exit(77)

MM_TO_PT = 72 / 25.4
problems = []


def check(ok, what):
    if not ok:
        problems.append(what)


def close(a, b, tol=0.01):
    return abs(a - b) <= tol


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--sketchbillet-cli", required=True)
    args = parser.parse_args()
    cli = str(Path(args.sketchbillet_cli).resolve())

    with tempfile.TemporaryDirectory(prefix="sb_drawing_exports_") as tmp:
        def run(*argv):
            proc = subprocess.run([cli, *argv], cwd=tmp, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            out = proc.stdout.decode("utf-8", "replace")
            if proc.returncode != 0:
                problems.append(f"{' '.join(argv)} failed:\n{out}")
                raise SystemExit(report())
            return out

        # A 60 x 40 x 10 mm plate with a hole of 8 mm radius at 30, 20.
        run("run", "--save", "Plate.sb", "feature.add_box", "size=60,40,10")
        run("run", "--open", "Plate.sb", "--save", "Plate.sb", "feature.add_cylinder", "base=30,20,-1",
            "radius=8", "height=12")
        run("run", "--open", "Plate.sb", "--save", "Plate.sb", "feature.add_boolean", "operation=cut",
            "a=Box1", "b=Cylinder1")
        run("run", "--open", "Plate.sb", "--save", "Plate.sb", "--projection", "third", "drawing.add_sheet",
            "paper=letter", "date=2026-11-30")
        run("run", "--open", "Plate.sb", "--save", "Plate.sb", "drawing.set_title", "drawn_by=Zoë Ruiz")
        run("run", "--open", "Plate.sb", "--save", "Plate.sb", "drawing.add_sheet", "paper=a4", "portrait=true",
            "date=2026-11-30")

        run("open", "Plate.sb", "--export", "Plate.pdf")
        run("open", "Plate.sb", "--export", "Sheet1.dxf")
        run("open", "Plate.sb", "--export", "Sheet2.dxf", "--sheet", "Sheet 2")
        run("open", "Plate.sb", "--export", "Cut.dxf", "--view", "top")
        run("open", "Plate.sb", "--export", "Again.pdf")
        folder = Path(tmp)
        check((folder / "Plate.pdf").read_bytes() == (folder / "Again.pdf").read_bytes(),
              "the same drawing exported twice gave different PDFs")

        check_pdf(folder / "Plate.pdf")
        check_sheet_dxf(folder / "Sheet1.dxf")
        check_cut_dxf(folder / "Cut.dxf")
        doc, auditor = recover.readfile(folder / "Sheet2.dxf")
        check(not auditor.has_errors, f"Sheet2.dxf: ezdxf found errors: {[str(e) for e in auditor.errors]}")
    return report()


def check_pdf(path):
    reader = pypdf.PdfReader(str(path), strict=True)
    check(len(reader.pages) == 2, f"the PDF has {len(reader.pages)} pages, not 2 (one per sheet)")
    if len(reader.pages) == 2:
        # Letter landscape is 279.4 x 215.9 mm; A4 portrait 210 x 297 mm.
        for page, (w, h) in zip(reader.pages, [(279.4, 215.9), (210, 297)]):
            box = page.mediabox
            check(close(float(box.width), w * MM_TO_PT) and close(float(box.height), h * MM_TO_PT),
                  f"a page is {float(box.width):.2f} x {float(box.height):.2f} pt, not {w} x {h} mm")
        text = reader.pages[0].extract_text()
        for words in ["Plate", "Material: PLA", "Scale: 1:1", "Drawn by: Zoë Ruiz", "Date: 2026-11-30",
                      "Sheet 1 of 2", "Third angle", "Front", "Top", "Right"]:
            check(words in text, f"the PDF's first page doesn't say '{words}':\n{text}")
        check("Sheet 2 of 2" in reader.pages[1].extract_text(), "the second page doesn't say 'Sheet 2 of 2'")
    check(reader.metadata is not None and reader.metadata.title == "Plate", "the PDF's title isn't Plate")
    if shutil.which("qpdf"):
        proc = subprocess.run(["qpdf", "--check", str(path)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        check(proc.returncode == 0, f"qpdf --check found problems:\n{proc.stdout.decode(errors='replace')}")


def check_sheet_dxf(path):
    doc, auditor = recover.readfile(path)
    check(not auditor.has_errors, f"{path.name}: ezdxf found errors: {[str(e) for e in auditor.errors]}")
    check(doc.dxfversion == "AC1009", f"{path.name} is {doc.dxfversion}, not R12 (AC1009)")
    for layer in ["VISIBLE", "HIDDEN", "BORDER", "TEXT"]:
        check(layer in doc.layers, f"{path.name} has no layer {layer}")
    if "HIDDEN" in doc.layers:
        check(doc.layers.get("HIDDEN").dxf.linetype == "HIDDEN", "the HIDDEN layer isn't dashed")
    msp = doc.modelspace()
    # The hole is hidden from the front and the right: two dashed lines each, the
    # plate's 10 mm thick, 16 mm apart at 1:1 (the scale picked for Letter).
    hidden = [e for e in msp if e.dxf.layer == "HIDDEN" and e.dxftype() == "LINE"]
    check(len(hidden) == 4, f"{path.name} has {len(hidden)} hidden lines, not 4")
    for line in hidden:
        length = math.dist((line.dxf.start.x, line.dxf.start.y), (line.dxf.end.x, line.dxf.end.y))
        check(close(length, 10), f"a hidden line is {length:.3f} mm long, not 10 mm (the plate's thickness)")
    texts = [e.dxf.text for e in msp.query("TEXT")]
    for words in ["Plate", "Drawn by: Zoë Ruiz", "Sheet 1 of 2", "Front"]:
        check(words in texts, f"{path.name} has no text '{words}': {texts}")
    circles = [e for e in msp.query("CIRCLE") if e.dxf.layer == "VISIBLE"]
    check(len(circles) == 1 and close(circles[0].dxf.radius, 8),
          f"{path.name}: the top view's hole isn't one circle of 8 mm radius: {[c.dxf.radius for c in circles]}")


def check_cut_dxf(path):
    doc, auditor = recover.readfile(path)
    check(not auditor.has_errors, f"{path.name}: ezdxf found errors: {[str(e) for e in auditor.errors]}")
    msp = doc.modelspace()
    lines = list(msp.query("LINE"))
    circles = list(msp.query("CIRCLE"))
    # For a cutter: the outline, 60 x 40 mm from 0, 0, and the hole, a real circle.
    check(len(lines) == 4, f"{path.name} has {len(lines)} lines, not 4")
    xs = [p[0] for l in lines for p in (l.dxf.start, l.dxf.end)]
    ys = [p[1] for l in lines for p in (l.dxf.start, l.dxf.end)]
    if xs:
        check(close(min(xs), 0) and close(max(xs), 60) and close(min(ys), 0) and close(max(ys), 40),
              f"{path.name}'s outline is {min(xs)}..{max(xs)} x {min(ys)}..{max(ys)}, not 0..60 x 0..40 mm")
    check(len(circles) == 1, f"{path.name} has {len(circles)} circles, not 1")
    if circles:
        c = circles[0].dxf
        check(close(c.radius, 8) and close(c.center[0], 30) and close(c.center[1], 20),
              f"{path.name}'s hole is r {c.radius} at {c.center}, not r 8 at 30, 20")
    check(not [e for e in msp if e.dxf.layer == "HIDDEN"], f"{path.name} has hidden lines: a cutter would cut them")


def report():
    if problems:
        print("FAIL drawing exports")
        for p in problems:
            print("  " + p.replace("\n", "\n    "))
        return 1
    print("ok   drawing exports: the PDF and DXFs read back as drawn")
    return 0


if __name__ == "__main__":
    sys.exit(main())
