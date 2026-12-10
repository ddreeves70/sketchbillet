#!/usr/bin/env python3
"""Tests check_drawings.py's reading of `open --sheets`, and that it finds what's wrong, without building
anything."""
import importlib.util
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("check_drawings", HERE / "check_drawings.py")
cd = importlib.util.module_from_spec(spec)
spec.loader.exec_module(cd)

LISTING = """Car: assembly, 7 components, 3 parts
Drawings, third-angle projection:
  Sheet 1: letter landscape, 279.4 x 215.9 mm, scale 1:2 (picked by itself)
    title block: Car, -, drawn by -, class -, teacher -, date 2026-12-10
    Front      front, at 61.5, 114.95 mm (placed by itself), 40 x 12 mm, 12 lines, 6 hidden
    Iso        iso, exploded (Apart), at 193.2, 140.45 mm (placed by itself), 59.4 x 40.35 mm, 45 lines
      balloon 1: Body (Body 1)
      balloon 2: Wheel (Wheel 1)
    parts list: 1 Body x1, 2 Wheel x4
  Wheel: the part Wheel, letter landscape, 279.4 x 215.9 mm, scale 2:1 (picked by itself)
    title block: Wheel, PLA, drawn by -, class -, teacher -, date 2026-12-10
    Top        top, from Front, at 104.34, 140.95 mm (placed by itself), 48 x 48 mm, 2 lines, 0 hidden
      size Tire.radius:     dia 24.00
      size Holes.diameter:  4x dia 3.40 through
    Section A-A right, from Top, cut through the middle, 31 hatch lines, at 191.33, 89.95 mm (placed by itself), 48 x 12 mm, 10 lines
"""

EXPECT = {"sheets": {
    "Sheet 1": {"scale": "1:2", "parts_list": [[1, "Body", 1], [2, "Wheel", 4]],
                "views": {"Front": {"size": ["L*s", "2*R*s"]},
                          "Iso": {"size": None, "how": "exploded (Apart)",
                                  "balloons": [[1, "Body", "Body 1"], [2, "Wheel", "Wheel 1"]]}}},
    "Wheel": {"scale": "2:1", "part": "Wheel",
              "views": {"Top": {"size": ["2*R*s", "2*R*s"],
                                "sizes": {"Tire.radius": "dia {2*R}", "Holes.diameter": "4x dia {hd} through"}},
                        "Section A-A": {"size": ["2*R*s", "T*s"], "how": "from Top, cut through the middle"}}}}}
NUMBERS = {"L": 80, "R": 12, "T": 6, "hd": 3.4}


def problems(expect=EXPECT, numbers=NUMBERS, listing=LISTING):
    found = []
    cd.check(listing, expect, numbers, "drawn", found)
    return found


def main():
    failures = []

    def expect(what, ok):
        if not ok:
            failures.append(what)

    got = cd.sheets(LISTING)
    expect("two sheets", sorted(got) == ["Sheet 1", "Wheel"])
    expect("a scale's factor", got["Sheet 1"]["s"] == 0.5 and got["Wheel"]["s"] == 2)
    expect("the part a sheet draws", got["Wheel"]["part"] == "Wheel" and got["Sheet 1"]["part"] is None)
    expect("a view's size", got["Wheel"]["views"]["Top"]["size"] == [48, 48])
    expect("a name with a space", "Section A-A" in got["Wheel"]["views"])
    expect("a size's text", got["Wheel"]["views"]["Top"]["sizes"]["Holes.diameter"] == "4x dia 3.40 through")
    expect("balloons", got["Sheet 1"]["views"]["Iso"]["balloons"] == [[1, "Body", "Body 1"], [2, "Wheel", "Wheel 1"]])
    expect("the parts list", got["Sheet 1"]["parts_list"] == [[1, "Body", 1], [2, "Wheel", 4]])

    expect("a size's words and number", cd.same_text("4x dia 3.40 through", "4x dia {hd} through", NUMBERS))
    expect("a wrong number", not cd.same_text("4x dia 3.50 through", "4x dia {hd} through", NUMBERS))
    expect("wrong words", not cd.same_text("dia 3.40 through", "4x dia {hd} through", NUMBERS))
    expect("R with no space", cd.same_text("R3.00", "R{r}", {"r": 3}))

    found = problems()
    expect(f"everything right: {found}", found == [])
    expect("a wrong view size", any("Front: 40.0 x 12.0" in p for p in problems(numbers={**NUMBERS, "L": 90})))
    expect("a wrong size", any("size Tire.radius" in p for p in problems(numbers={**NUMBERS, "R": 13})))
    missing = cd.merged(EXPECT, {"sheets": {"Wheel": {"views": {"Top": {"sizes": {"Tire.height": "{T}"}}}}}})
    expect("a size that isn't there", any("sizes [" in p for p in problems(expect=missing)))
    extra = cd.merged(EXPECT, {"sheets": {"Wheel": {"views": {"Top": {"sizes": {"Holes.diameter": None}}}}}})
    del extra["sheets"]["Wheel"]["views"]["Top"]["sizes"]["Holes.diameter"]
    expect("a size more than expected", any("sizes [" in p for p in problems(expect=extra)))
    expect("a wrong scale", any("scale 2:1, expected 1:1" in p for p in
                                problems(expect=cd.merged(EXPECT, {"sheets": {"Wheel": {"scale": "1:1"}}}))))
    expect("wrong balloons", any("balloons" in p for p in problems(
        expect=cd.merged(EXPECT, {"sheets": {"Sheet 1": {"views": {"Iso": {"balloons": []}}}}}))))
    expect("a wrong parts list", any("parts list" in p for p in problems(
        expect=cd.merged(EXPECT, {"sheets": {"Sheet 1": {"parts_list": [[1, "Body", 1]]}}}))))
    expect("a section that isn't cut", any("expected it to start" in p for p in problems(
        listing=LISTING.replace("cut through the middle", "cut at x = 5 mm"))))

    for f in failures:
        print("FAILED: " + f)
    print("ok" if not failures else f"{len(failures)} failed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
