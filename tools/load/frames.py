#!/usr/bin/env python3
"""Times how fast the desktop app's 3D view draws big designs, on this computer.

CI has no graphics card, so this is run by hand on a real computer, on Windows,
macOS and Linux, before a release (tests/load/README.md). It makes two big designs
with sketchbillet_cli (a plate with 200 holes, and an assembly of 200 components),
or uses the .sb files you name, opens each in the app with --time-frames, and
prints a table to paste into the release's notes.

    python3 tools/load/frames.py --sketchbillet-cli build/release/apps/sketchbillet_cli/sketchbillet_cli \\
        --sketchbillet-app build/release/apps/sketchbillet/sketchbillet [--frames 120] [design.sb ...]
"""

import argparse
import pathlib
import platform
import re
import subprocess
import sys
import tempfile

# What the app prints (apps/sketchbillet/FrameTimer.cpp), one line each.
LINES = {
    "rate": re.compile(r"^frames: (\d+) in ([\d.]+) s, (\d+) a second$"),
    "middle": re.compile(r"^middle frame: ([\d.]+) ms$"),
    "slowest": re.compile(r"^slowest frame: ([\d.]+) ms$"),
    "view": re.compile(r"^view: (\d+) x (\d+) pixels$"),
    "graphics": re.compile(r"^graphics: (.*)$"),
}


def parse(output):
    """What --time-frames printed, as a dict; None if it didn't print all of it."""
    found = {}
    for line in output.splitlines():
        for key, pattern in LINES.items():
            match = pattern.match(line.strip())
            if match:
                found[key] = match.groups()
    if set(found) != set(LINES):
        return None
    return {
        "frames": int(found["rate"][0]),
        "per_second": int(found["rate"][2]),
        "middle_ms": float(found["middle"][0]),
        "slowest_ms": float(found["slowest"][0]),
        "view": f"{found['view'][0]} x {found['view'][1]}",
        "graphics": found["graphics"][0],
    }


def table(rows, computer):
    """A Markdown table of (design name, parse() result or an error message) rows."""
    lines = [
        f"3D view frames on {computer}:",
        "",
        "| Design | Frames a second | Middle frame | Slowest frame | View (pixels) | Graphics |",
        "| --- | --- | --- | --- | --- | --- |",
    ]
    for name, result in rows:
        if isinstance(result, dict):
            lines.append(
                f"| {name} | {result['per_second']} | {result['middle_ms']:.1f} ms | "
                f"{result['slowest_ms']:.1f} ms | {result['view']} | {result['graphics']} |"
            )
        else:
            lines.append(f"| {name} | {result} | | | | |")
    return "\n".join(lines) + "\n"


def run(command, what):
    done = subprocess.run(command, capture_output=True, text=True, timeout=600)
    if done.returncode != 0:
        raise RuntimeError(f"{what} failed:\n{done.stdout}{done.stderr}")
    return done.stdout


def make_designs(cli, folder):
    """Makes the two big designs in `folder` with sketchbillet_cli; returns their paths."""
    folder = pathlib.Path(folder)

    def cli_run(*args):
        run([str(cli), "run", *args], "sketchbillet_cli run " + " ".join(args))

    # A plate 210 x 110 mm with 200 holes: one hole, patterned 20 x 10, cut out.
    plate = str(folder / "Plate with 200 holes.sb")
    cli_run("--save", plate, "feature.add_box", "size=210,110,5")
    cli_run("--open", plate, "--save", plate, "feature.add_cylinder", "base=10,10,-1", "radius=2", "height=7")
    cli_run("--open", plate, "--save", plate, "feature.add_pattern", "body=Cylinder1", "count=20", "spacing=10",
            "count2=10", "spacing2=10")
    cli_run("--open", plate, "--save", plate, "feature.add_boolean", "operation=cut", "a=Box1", "b=Pattern1")

    # 200 components from 10 parts, each a block with a hole, in rows.
    robot = str(folder / "Assembly of 200 components.sb")
    cli_run("--save", robot, "assembly.new")
    for k in range(10):
        part = str(folder / f"Link{k + 1}.sb")
        cli_run("--save", part, "feature.add_box", f"size=20,20,{5 + k}")
        cli_run("--open", part, "--save", part, "feature.add_cylinder", "base=10,10,-1", "radius=4",
                f"height={7 + k}")
        cli_run("--open", part, "--save", part, "feature.add_boolean", "operation=cut", "a=Box1", "b=Cylinder1")
        cli_run("--open", robot, "--save", robot, "component.insert", f"file={part}", "count=20",
                f"at=0,{30 * k},0", "step=30,0,0")
    return [plate, robot]


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--sketchbillet-app", required=True, help="the desktop app")
    parser.add_argument("--sketchbillet-cli", help="sketchbillet_cli, to make the two big designs")
    parser.add_argument("--frames", type=int, default=120, help="frames to draw for each design (120)")
    parser.add_argument("designs", nargs="*", help=".sb files to time instead of the two big designs")
    args = parser.parse_args(argv)
    if not args.designs and not args.sketchbillet_cli:
        parser.error("name some .sb files, or give --sketchbillet-cli to make the two big designs")

    with tempfile.TemporaryDirectory() as folder:
        designs = args.designs or make_designs(args.sketchbillet_cli, folder)
        rows = []
        for design in designs:
            name = pathlib.Path(design).stem
            print(f"timing {name}...", file=sys.stderr)
            done = subprocess.run(
                [args.sketchbillet_app, "--settings", str(pathlib.Path(folder) / "settings.ini"),
                 "--time-frames", str(args.frames), design],
                capture_output=True, text=True, timeout=600)
            result = parse(done.stdout) if done.returncode == 0 else None
            rows.append((name, result or (done.stderr.strip().splitlines() or ["didn't run"])[-1]))
    computer = f"{platform.system()} {platform.release()}, {platform.machine()}"
    sys.stdout.write(table(rows, computer))
    return 0 if all(isinstance(r, dict) for _, r in rows) else 1


if __name__ == "__main__":
    sys.exit(main())
