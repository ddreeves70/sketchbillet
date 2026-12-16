#!/usr/bin/env python3
"""Makes a Markdown table of the load tests' results (tests/load/README.md).

Reads the build/<preset>/load/<design>.json files the load tests write, and,
if given, main's results to compare with. CI writes the table to the job's
summary page. The load tests themselves decide pass or fail; this only shows
the numbers.

    python3 tools/load/summary.py --results build/ci/load [--main main-load]
"""

import argparse
import json
import pathlib
import sys

# Below this, a change from main is mostly how much times vary, so it isn't shown.
SMALLEST_CHANGE_S = 0.05


def read(folder):
    """Every design's results in a folder, by name. A missing folder has none."""
    results = {}
    path = pathlib.Path(folder) if folder else None
    if path and path.is_dir():
        for f in sorted(path.glob("*.json")):
            try:
                data = json.loads(f.read_text(encoding="utf-8"))
            except (OSError, ValueError):
                continue
            if isinstance(data, dict) and "design" in data and "measures" in data:
                results[data["design"]] = data
    return results


def label(measure):
    """A measurement's name in words: file_kb is "file size", edit_first "edit first"."""
    return {"file_kb": "file size", "memory_mb": "most memory"}.get(measure, measure.replace("_", " "))


def number(value, unit):
    """A value to 3 significant figures, with its unit."""
    if unit == "s":
        return f"{value:.3g} s"
    return f"{value:.3g} {unit}"


def problems(design, m):
    """What broke this measurement's budget, in words; empty if nothing."""
    found = []
    if "release" in design.get("build", "") and m["2n"] > m["ceiling"]:
        found.append("over its ceiling")
    if "growth" in m and m["growth"] > m["growth_limit"]:
        found.append("growing too fast")
    return found


def change(now, main_design, design, name):
    """Now against main, like +12%, or a dash if there's nothing fair to compare."""
    if not main_design or main_design.get("n") != design.get("n") or main_design.get("size") != design.get("size"):
        return "–"
    before = main_design.get("measures", {}).get(name)
    if not before:
        return "new"
    old = before["2n"]
    if before.get("unit") == "s" and max(old, now["2n"]) < SMALLEST_CHANGE_S:
        return "–"
    if old <= 0:
        return "–"
    return f"{(now['2n'] - old) / old * 100:+.0f}%"


def summary(results, main):
    lines = ["## Load tests", ""]
    if not results:
        lines.append("No results: the load tests didn't run. Look at the Load tests step's log.")
        return "\n".join(lines) + "\n"
    broken = []
    for name, design in results.items():
        for measure, m in design["measures"].items():
            for p in problems(design, m):
                broken.append(f"`{name}` {label(measure)} is {p}")
    first = next(iter(results.values()))
    lines.append(
        f"{first.get('size', '?').capitalize()} sizes, {first.get('build', '?')} build. Each design is built at n and "
        "then 2n; times are at 2n, and growth is how many times longer 2n took than n. "
        + ("Compared with the last run on main." if main else "No run on main to compare with yet.")
    )
    lines.append("")
    if broken:
        lines.append(f"**{len(broken)} over budget:** " + "; ".join(broken) + ".")
    else:
        lines.append(f"**All {len(results)} designs are within their budgets.**")
    for name, design in results.items():
        lines += [
            "",
            f"### {name} (n = {design['n']}, then {2 * design['n']})",
            "",
            "| Measure | At n | At 2n | Ceiling | Growth (limit) | Change from main | Note |",
            "| --- | --- | --- | --- | --- | --- | --- |",
        ]
        for measure, m in design["measures"].items():
            unit = m.get("unit", "s")
            growth = f"{m['growth']:.2f} ({m['growth_limit']:g})" if "growth" in m else "–"
            note = problems(design, m)
            if "known_slow" in m:
                note.append("known slow: " + m["known_slow"])
            lines.append(
                f"| {label(measure)} | {number(m['n'], unit)} | {number(m['2n'], unit)} | "
                f"{number(m['ceiling'], unit)} | {growth} | {change(m, main.get(name), design, measure)} | "
                f"{'; '.join(note)} |"
            )
    return "\n".join(lines) + "\n"


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--results", required=True, help="the folder with this run's <design>.json files")
    parser.add_argument("--main", help="the folder with main's last results, to compare with")
    args = parser.parse_args(argv)
    sys.stdout.write(summary(read(args.results), read(args.main)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
