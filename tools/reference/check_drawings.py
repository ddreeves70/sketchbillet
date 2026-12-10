#!/usr/bin/env python3
"""Checks the reference drawings in tests/reference/drawings/: Phase 4's drawings test.

Each drawing is a JSON file that builds on a reference part (tests/reference/) or
a reference assembly (tests/reference/assemblies/), adds drawing sheets to it,
and says what they must come to, worked out by hand: each sheet's scale, each
view's size on the paper, the text of every size, the balloons and the parts
list. This builds it, reads `open --sheets`, checks all of that, makes its change
(a part made bigger, say), and checks again with the changed numbers.

  check_drawings.py --sketchbillet-cli <path> [--drawings tests/reference/drawings] [names...]
  check_drawings.py --sketchbillet-cli <path> --show <name>   # what it prints, while writing one

See tests/reference/README.md for the file format.
"""
import argparse
import importlib.util
import json
import re
import shlex
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent

# The formulas use the same helpers as the reference parts (pi, sin, band, ...).
_spec = importlib.util.spec_from_file_location("check_parts", HERE / "check_parts.py")
_parts = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_parts)
worked_out = _parts.worked_out

SHEET = re.compile(r"^  (\S.*?): (?:the part (.+?), )?\w+ (?:landscape|portrait), .* scale (\d+(?:\.\d+)?):(\d+(?:\.\d+)?)")
VIEW = re.compile(r"^    (\S.*?)\s+(front|back|left|right|top|bottom|iso)\b(.*?), at \S+, \S+ mm \(.*?\), "
                  r"([\d.]+) x ([\d.]+) mm")
SIZE = re.compile(r"^      size (\S+?):\s+(.*)$")
BALLOON = re.compile(r"^      balloon (\d+): (.+) \((.+)\)$")
PARTS_LIST = re.compile(r"^    parts list: (.*)$")
ROW = re.compile(r"^(\d+) (.+) x(\d+)$")
NUMBER = re.compile(r"-?\d+(?:\.\d+)?")
FORMULA = re.compile(r"\{([^}]*)\}")

# sketchbillet_cli prints sizes on the paper and size values with 2 decimals.
TOLERANCE = 0.0051


def load(path):
    drawing = json.loads(path.read_text(encoding="utf-8"))
    drawing["key"] = path.stem
    return drawing


def sheets(text):
    """Each sheet's scale, part, views (size, sizes, balloons, what's after its side) and
    parts list, from `open --sheets`."""
    out, sheet, view = {}, None, None
    for line in text.splitlines():
        if m := SHEET.match(line):
            sheet = out[m.group(1)] = {"part": m.group(2), "scale": f"{m.group(3)}:{m.group(4)}",
                                       "s": float(m.group(3)) / float(m.group(4)), "views": {}, "parts_list": None}
            view = None
        elif sheet is None:
            continue
        elif m := VIEW.match(line):
            view = sheet["views"][m.group(1)] = {"side": m.group(2), "how": m.group(3).lstrip(", "),
                                                 "size": [float(m.group(4)), float(m.group(5))], "sizes": {},
                                                 "balloons": []}
        elif (m := SIZE.match(line)) and view is not None:
            view["sizes"][m.group(1)] = m.group(2).rstrip()
        elif (m := BALLOON.match(line)) and view is not None:
            view["balloons"].append([int(m.group(1)), m.group(2), m.group(3)])
        elif m := PARTS_LIST.match(line):
            rows = []
            for row in m.group(1).split(", "):
                if r := ROW.match(row):
                    rows.append([int(r.group(1)), r.group(2), int(r.group(3))])
            sheet["parts_list"] = rows
    return out


def close(got, want):
    return abs(got - want) <= TOLERANCE + 1e-9 * abs(want)


def same_text(got, want, numbers):
    """A size's text against what's expected: its words exactly, and each {formula} worked out
    and compared with the number printed in its place, to 2 decimals."""
    parts = FORMULA.split(want)
    pattern = "".join(re.escape(p) if i % 2 == 0 else f"({NUMBER.pattern})" for i, p in enumerate(parts))
    m = re.fullmatch(pattern, got)
    if not m:
        return False
    return all(close(float(m.group(i + 1)), worked_out(f, numbers)) for i, f in enumerate(parts[1::2]))


def merged(base, over):
    """The expected values with a change's own on top, sheet by sheet and view by view."""
    out = json.loads(json.dumps(base))
    for key, value in over.items():
        if isinstance(value, dict) and isinstance(out.get(key), dict):
            out[key] = merged(out[key], value)
        else:
            out[key] = value
    return out


def check(text, expect, numbers, when, problems):
    got = sheets(text)
    if sorted(got) != sorted(expect["sheets"]):
        problems.append(f"{when}: the sheets are {sorted(got)}, expected {sorted(expect['sheets'])}")
        return
    for name, want in expect["sheets"].items():
        sheet = got[name]
        where = f"{when}, {name}"
        if sheet["scale"] != want["scale"]:
            problems.append(f"{where}: scale {sheet['scale']}, expected {want['scale']}")
        if sheet["part"] != want.get("part"):
            problems.append(f"{where}: draws the part {sheet['part']}, expected {want.get('part')}")
        if sheet["parts_list"] != want.get("parts_list"):
            problems.append(f"{where}: parts list {sheet['parts_list']}, expected {want.get('parts_list')}")
        n = {**numbers, "s": sheet["s"]}
        if sorted(sheet["views"]) != sorted(want["views"]):
            problems.append(f"{where}: views {sorted(sheet['views'])}, expected {sorted(want['views'])}")
            continue
        for vname, wview in want["views"].items():
            view, at = sheet["views"][vname], f"{where}, {vname}"
            # An iso view's size isn't worked out by hand: "size": null.
            size = [worked_out(f, n) for f in wview["size"]] if wview["size"] else view["size"]
            if not all(close(g, w) for g, w in zip(view["size"], size)):
                problems.append(f"{at}: {view['size'][0]} x {view['size'][1]} mm on the paper, "
                                f"expected {size[0]:.2f} x {size[1]:.2f} mm")
            # What's after its side: the start of it, as hatch lines aren't worked out by hand.
            if "how" in wview and not view["how"].startswith(wview["how"]):
                problems.append(f"{at}: '{view['how']}', expected it to start '{wview['how']}'")
            wsizes = wview.get("sizes", {})
            if sorted(view["sizes"]) != sorted(wsizes):
                problems.append(f"{at}: sizes {sorted(view['sizes'])}, expected {sorted(wsizes)}")
            for sname, text_ in wsizes.items():
                if sname in view["sizes"] and not same_text(view["sizes"][sname], text_, n):
                    problems.append(f"{at}: size {sname} is '{view['sizes'][sname]}', expected '{text_}' "
                                    f"({FORMULA.sub(lambda m: f'{worked_out(m.group(1), n):.2f}', text_)})")
            if view["balloons"] != wview.get("balloons", []):
                problems.append(f"{at}: balloons {view['balloons']}, expected {wview.get('balloons', [])}")


def base_commands(drawing):
    """The commands that build what's drawn, and their numbers: a reference part's steps (into
    part.sb) or a reference assembly's commands."""
    if "part" in drawing:
        part = _parts.load(REPO / "tests" / "reference" / f"{drawing['part']}.json")
        commands = [("run --save part.sb " if i == 0 else "run --open part.sb --save part.sb ") + step
                    for i, step in enumerate(part["steps"])]
        return commands, part["numbers"]
    assembly = json.loads((REPO / "tests" / "reference" / "assemblies" / f"{drawing['assembly']}.json")
                          .read_text(encoding="utf-8"))
    return assembly["commands"], assembly["numbers"]


def check_drawing(cli, drawing, show=False):
    problems = []
    with tempfile.TemporaryDirectory(prefix="sb_drawing_") as tmp:
        def run(command):
            proc = subprocess.run([cli] + shlex.split(command), cwd=tmp, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT)
            out = proc.stdout.decode("utf-8", "replace")
            if proc.returncode != 0:
                problems.append(f"'{command}' failed:\n{out}")
            return out

        commands, numbers = base_commands(drawing)
        numbers = {**numbers, **drawing.get("numbers", {})}
        for command in commands + drawing["commands"]:
            run(command)
            if problems:
                return problems
        listing = lambda: run(f"open {shlex.quote(drawing['file'])} --sheets")
        if show:
            print(listing())
            return problems
        check(listing(), drawing["expect"], numbers, "drawn", problems)
        change = drawing["change"]
        for command in change["commands"]:
            run(command)
            if problems:
                return problems
        check(listing(), merged(drawing["expect"], change.get("expect", {})), {**numbers, **change["numbers"]},
              f"after {change['about']}", problems)
    return problems


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--sketchbillet-cli", required=True)
    ap.add_argument("--drawings", default=str(REPO / "tests" / "reference" / "drawings"))
    ap.add_argument("--show", help="print a drawing's sheets as built, without checking them")
    ap.add_argument("names", nargs="*")
    args = ap.parse_args()
    args.sketchbillet_cli = str(Path(args.sketchbillet_cli).resolve())
    folder = Path(args.drawings)
    if args.show:
        check_drawing(args.sketchbillet_cli, load(folder / f"{args.show}.json"), show=True)
        return 0
    names = args.names or sorted(p.stem for p in folder.glob("*.json"))
    failed = 0
    for name in names:
        problems = check_drawing(args.sketchbillet_cli, load(folder / f"{name}.json"))
        if problems:
            failed += 1
            print(f"{name}: FAILED")
            for p in problems:
                print("  " + p.replace("\n", "\n  "))
        else:
            print(f"{name}: ok")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
