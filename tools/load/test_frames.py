#!/usr/bin/env python3
"""Tests for frames.py's reading of the app's output and its table (ctest: tools.load_frames)."""

import pathlib
import sys
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import frames  # noqa: E402

OUTPUT = """frames: 120 in 2.40 s, 50 a second
middle frame: 19.5 ms
slowest frame: 41.2 ms
view: 1268 x 640 pixels
graphics: llvmpipe (LLVM 17.0.6, 256 bits), OpenGL 4.5 (Compatibility Profile) Mesa 24.0.9
"""


class Frames(unittest.TestCase):
    def test_parse(self):
        self.assertEqual(frames.parse(OUTPUT), {
            "frames": 120, "per_second": 50, "middle_ms": 19.5, "slowest_ms": 41.2, "view": "1268 x 640",
            "graphics": "llvmpipe (LLVM 17.0.6, 256 bits), OpenGL 4.5 (Compatibility Profile) Mesa 24.0.9"})

    def test_parse_missing_lines(self):
        self.assertIsNone(frames.parse("frames: 120 in 2.40 s, 50 a second\n"))
        self.assertIsNone(frames.parse(""))

    def test_table(self):
        text = frames.table([("Plate", frames.parse(OUTPUT)), ("Robot", "error: there's no 3D view")], "Linux")
        self.assertIn("3D view frames on Linux:", text)
        self.assertIn("| Plate | 50 | 19.5 ms | 41.2 ms | 1268 x 640 | llvmpipe", text)
        self.assertIn("| Robot | error: there's no 3D view | | | | |", text)


if __name__ == "__main__":
    unittest.main()
