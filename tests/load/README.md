# Load tests

Big designs, built by code the same way every run, to check that SketchBillet
stays correct and fast enough when a design gets big. The plan is
[Load and performance tests](../../docs/design/load-tests.md).

| Test | The design | n (small, full) |
| --- | --- | --- |
| `load.pegboard` | A plate 100 mm wide with n holes 4 mm across, one Hole step each | 10, 100 holes |
| `load.pattern_plate` | One hole patterned n times, every rim rounded 0.5 mm | 10, 100 holes |
| `load.traced_panel` | One sketch of n squares (16 mm) with round holes (8 mm), extruded 3 mm | 5, 50 shapes |
| `load.parameters` | n parameters, each the one before + 0.1 mm, and a box for every tenth | 20, 200 parameters |
| `load.robot` | An assembly: a tower of n components from 10 parts, joined on top of each other | 10, 100 components |
| `load.drawing` | The pegboard and the robot on A3 sheets, laid out and written as a PDF | 10, 100 |
| `load.app_pegboard` | The pegboard, with a drawing sheet, open in the desktop app | 10, 100 holes |
| `load.app_robot` | The robot, with a drawing sheet, open in the desktop app | 10, 100 components |

Each design is built at n, then at 2n. Each is checked against volumes and
places worked out by hand, then timed: a full rebuild, a change near the end and
near the start, undo, redo, save, open, export, and the most memory used.

## The desktop app

`load.app_pegboard` and `load.app_robot` (in `app/`, the `sb_app_load_tests`
program) open the design in the whole app, every built-in plugin and panel,
without a screen, and do what a student does: open the file, pick a step in
the feature tree, change a hole's diameter in Properties (one near the end,
then one near the start), undo, redo, pick a face, scroll the feature tree
and the timeline, and show the drawing. Each has two numbers:

- **the time** until the window shows what was done: the tree lists every
  step, Properties shows the hole, the plate's volume is right, the sheet is
  laid out;
- **the freeze** (`_freeze`): the longest the window went without handling
  anything, not even a repaint, meanwhile. A timer that should tick every
  10 ms watches it: the longest gap between ticks is the freeze. A student
  notices a freeze over about 0.1 s, and thinks the app has stopped after
  about 2 s.

Today the app rebuilds on the same thread that runs the window, so a change's
freeze is as long as its rebuild. Part 6 of the plan moves rebuilding off it.

The 3D view isn't timed here: without a screen it draws its flat stand-in.

## The 3D view's frames

How fast the 3D view draws depends on the computer's graphics card, and CI's
machines have none, so this is timed by hand on real computers before a release:

```bash
python3 tools/load/frames.py --sketchbillet-cli build/release/apps/sketchbillet_cli/sketchbillet_cli \
    --sketchbillet-app build/release/apps/sketchbillet/sketchbillet
```

It makes two big designs with `sketchbillet_cli` (a plate with 200 holes, and an
assembly of 200 components), opens each in the app with `--time-frames 120`,
and prints a table to paste into the release notes: frames a second, the
middle and the slowest frame, the view's size in pixels, and the graphics card.
Name `.sb` files after the options to time your own designs instead.

`sketchbillet --time-frames <n> design.sb` turns the camera once around the
design in n frames, each drawn and finished by the graphics card, and prints
what it found. A student turning a design needs about 30 frames a second for it
to feel smooth; under 10 it feels stuck. CI only checks it works, on a virtual
screen drawn by Mesa (`app.time_frames`).

## Running them

The small sizes run with every `ctest`, in about 5 s. The full sizes take about
12 minutes in a Release build (6 of them in the desktop app):

```bash
cmake --preset release && cmake --build --preset release
ctest --preset load                          # the release build, full sizes
SB_LOAD=full ctest --preset system -L load   # any other preset (PowerShell: $env:SB_LOAD="full")
```

Or one design, with its numbers: `SB_LOAD=full build/release/tests/sb_load_tests "[pegboard]"`.

Each test prints its numbers and writes them to `build/<preset>/load/<design>.json`.

To time any other design, step by step, use
[`sketchbillet_cli bench`](../../docs/cli/bench.md).

## On CI

The Linux job runs the full sizes after its other tests (`ctest --preset
load-ci`, a Release build), one design at a time. A design over its budget
fails the job. Pass or fail, it puts a table on the job's summary page: each
measurement at n and 2n, its ceiling, its growth, and how it changed from the
last run on `main`. The table comes from
[`tools/load/summary.py`](../../tools/load/summary.py); the results are saved
as the run's `load-results` download, which is what the next pull request
compares with.

A measurement over its budget also shows on the pull request's page, as an
error saying which design, which measurement, and by how much.

A change from `main` isn't shown for times under 0.05 s (they vary more than
they change), or when the sizes differ. GitHub's machines vary too, by a
third or more from run to run, so a change of 20% in one run means little; the
same change in every run means something.

## Budgets

`budgets.json` gives each measurement, for each design:

- `small` and `full`: its **ceiling** at 2n, in seconds (or KB, or MB for names
  ending in `_kb` or `_mb`). Ceilings are about three times what a Release
  build took (Linux, 2 cores), and at least 2 s at the small sizes, which run
  beside other tests, and are checked only in Release builds, like
  CI's. A Debug build (the `dev` and `system` presets) is slower, by different
  amounts in different places (it solves sketches some 40 times slower), so it
  checks everything else but not the ceilings.
- `growth`: how many times longer 2n may take than n. Twice is "in step with
  size"; the default limit, 3, leaves room for how much times vary. 4 means it
  grows with the square of the size. Growth is checked only at the full sizes,
  and only when n takes at least 0.1 s (`growth_from` changes that), since
  small times vary more than they grow.
- `known_slow`: a measurement we know is too slow, and which part of the plan
  fixes it. It still has to stay inside its budget, so it can't get worse.

A test fails if a measurement is over its ceiling or grows more than its limit,
or has no budget. Like the corpus, **budgets are never raised just to make a test
pass**: only for a change that has to cost more, explained in the commit. When
a change makes something faster, lower its budget in the same pull request.
