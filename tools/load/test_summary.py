#!/usr/bin/env python3
"""Tests for summary.py, the load tests' table (run by ctest as tools.load_summary)."""

import json
import pathlib
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import summary  # noqa: E402


def design(name="pegboard", n=100, build="release", size="full", **measures):
    return {"design": name, "n": n, "size": size, "build": build, "measures": measures}


def measure(n, n2, ceiling, unit="s", growth_limit=None, known_slow=None):
    m = {"n": n, "2n": n2, "ceiling": ceiling, "unit": unit}
    if growth_limit is not None:
        m["growth"] = n2 / n
        m["growth_limit"] = growth_limit
    if known_slow:
        m["known_slow"] = known_slow
    return m


class Summary(unittest.TestCase):
    def table(self, results, main=None):
        return summary.summary({r["design"]: r for r in results}, {m["design"]: m for m in (main or [])})

    def test_within_budget(self):
        text = self.table([design(rebuild=measure(1.0, 2.1, 6, growth_limit=3))])
        self.assertIn("**All 1 designs are within their budgets.**", text)
        self.assertIn("### pegboard (n = 100, then 200)", text)
        self.assertIn("| rebuild | 1 s | 2.1 s | 6 s | 2.10 (3) | – |  |", text)
        self.assertIn("No run on main to compare with yet.", text)

    def test_over_ceiling_in_release_only(self):
        over = {"rebuild": measure(1.0, 9.0, 6)}
        self.assertIn("**1 over budget:** `pegboard` rebuild is over its ceiling.",
                      self.table([design(**over)]))
        self.assertIn("within their budgets", self.table([design(build="debug, ceilings not checked", **over)]))

    def test_grew_too_fast(self):
        text = self.table([design(rebuild=measure(1.0, 4.0, 60, growth_limit=3))])
        self.assertIn("`pegboard` rebuild is growing too fast", text)
        self.assertIn("| 4.00 (3) |", text)

    def test_known_slow_and_names(self):
        text = self.table([design(edit_first=measure(4.0, 16.0, 50, growth_limit=4.5, known_slow="part 7"),
                                  file_kb=measure(60, 120, 370, unit="KB"),
                                  memory_mb=measure(100, 200, 600, unit="MB"))])
        self.assertIn("| edit first | 4 s | 16 s | 50 s | 4.00 (4.5) | – | known slow: part 7 |", text)
        self.assertIn("| file size | 60 KB | 120 KB | 370 KB |", text)
        self.assertIn("| most memory | 100 MB | 200 MB | 600 MB |", text)

    def test_change_from_main(self):
        now = design(rebuild=measure(1.0, 2.4, 6), save=measure(0.001, 0.002, 1), open=measure(0.2, 0.4, 2))
        before = design(rebuild=measure(1.0, 2.0, 6), save=measure(0.001, 0.001, 1))
        text = self.table([now], [before])
        self.assertIn("Compared with the last run on main.", text)
        self.assertIn("| rebuild | 1 s | 2.4 s | 6 s | – | +20% |", text)
        self.assertIn("| save | 0.001 s | 0.002 s | 1 s | – | – |", text)  # too small to compare
        self.assertIn("| open | 0.2 s | 0.4 s | 2 s | – | new |", text)

    def test_different_size_on_main(self):
        text = self.table([design(rebuild=measure(1.0, 2.4, 6))], [design(n=50, rebuild=measure(1.0, 2.0, 6))])
        self.assertIn("| rebuild | 1 s | 2.4 s | 6 s | – | – |", text)

    def test_reads_folders(self):
        with tempfile.TemporaryDirectory() as folder:
            path = pathlib.Path(folder)
            (path / "pegboard.json").write_text(json.dumps(design(rebuild=measure(1.0, 2.0, 6))), encoding="utf-8")
            (path / "broken.json").write_text("{not json", encoding="utf-8")
            self.assertEqual(list(summary.read(folder)), ["pegboard"])
        self.assertEqual(summary.read(None), {})
        self.assertEqual(summary.read("/no/such/folder"), {})

    def test_no_results(self):
        self.assertIn("No results: the load tests didn't run.", summary.summary({}, {}))


if __name__ == "__main__":
    unittest.main()
