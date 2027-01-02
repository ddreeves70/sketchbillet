# Load and performance tests

> **Draft, for review.** Asked for on Dec 12, 2026, after
> [Sweep, loft, rib, draft and thread](more-steps.md): load and performance
> tests for **big designs**, and for **the desktop app with big designs open**.
> It starts the "performance budgets in CI" in the
> [architecture](architecture.md#testing-performance-licensing-and-governance).
> The four questions are in [Choices](#choices).

Today's tests use small designs: a box, a plate with three holes, an assembly
of four wheels. Students and makers will build bigger ones: a pegboard with
200 holes, a laser-cut panel traced from a picture, a robot with 150 parts.
These tests make sure big designs build correctly, fast enough to work with,
and that they stay that way.

## What we found already

A quick probe on Dec 14, 2026 (Linux, 2 cores, the `system` build), before
planning:

| Design | Size | Time |
| --- | --- | --- |
| A plate with holes, one cylinder and one cut per hole | 50 holes (101 steps) | full rebuild 0.53 s; change the last hole 0.02 s; change the first 0.52 s |
| | 100 holes (201 steps) | 1.83 s; 0.04 s; 1.86 s |
| | 200 holes (401 steps) | **6.94 s**; 0.08 s; **7.08 s** |
| A 10 × 10 pattern of holes | 100 copies | 1.58 s |
| An assembly of 200 small parts | 200 components | 0.77 s |
| One sketch of separate rectangles | 50 rectangles (200 lines) | **6.32 s** to solve |
| | 200 rectangles (800 lines) | **27.2 s** to solve, 42.4 s with an extrude |

Three things stand out:

1. **Sketches don't scale.** 200 lines take 6 s and 800 lines take 27 s. The
   time isn't even steady (100 rectangles were quicker than 50), which suggests
   the solver works on the whole sketch at once, retrying, when its pieces are
   independent. This is the worst problem. A traced outline can have hundreds
   of lines. (Part 1 found this probe was a Debug build: in Release the solver
   is quick, and the slow part is making faces from the sketch. See "As built"
   below.)
2. **A long timeline grows with the square of its length.** Twice the holes
   take four times as long. Each cut is into a plate with more holes, so some
   growth is expected, but changing the first step rebuilds everything.
3. **The app rebuilds on its main thread.** `DocumentList` calls
   `regenerate()` where the window runs, so for those 7 s the window freezes:
   it can't redraw, show progress or be stopped.

Patterns are capped at 200 copies on purpose, with a clear message; that's
fine. Assemblies grow in step with their size; that's fine too.

## The big designs

A fixed set of designs, made by code, the same every run (rule 5: same inputs,
same output). Each is built at two sizes, **N** and **2N**, so we can see how
time grows, not just how long one size takes:

| Design | N | What it loads |
| --- | --- | --- |
| **Pegboard:** a plate with N holes, one Hole step each | 100 holes | A long timeline; naming through many steps |
| **Pattern plate:** a pattern of N holes, filleted | 100 copies | Big Booleans; many faces and edges |
| **Traced panel:** one sketch of N closed shapes, lines and arcs, extruded | 100 shapes (400 lines) | The sketch solver; faces from big sketches |
| **Parameter sheet:** N parameters, each a formula of the one before, driving a part | 200 parameters | Formulas, and rebuilds after a parameter change |
| **Robot:** an assembly of N components from 10 parts, with joints | 100 components | Assemblies, joints, the parts list |
| **Drawing:** the pegboard and the robot on drawing sheets with sizes | 4 views each | Drawing layout, hidden lines, sizes |

For each design, the tests check that it's **right** (volumes and face counts
worked out by hand, like every geometry test), and time:

- a full rebuild; a change to the last step, the first step and a parameter;
- undo and redo of that change;
- save and open (and the `.sb` file's size, in KB);
- export to STEP and 3MF; a drawing's PDF;
- the most memory used (MB).

## The desktop app with big designs open

The same designs, opened in the real app (offscreen, like `sb_app_tests`), with
the clicks a student makes:

- **open** the file: time until the model, feature tree and timeline show;
- **click** a step in the feature tree, and a face in the viewer: time until
  Properties shows it;
- **change** a value in Properties: time until the viewer shows the new shape;
- **scroll** the feature tree and the timeline from top to bottom;
- **show the drawing**, and move to each sheet;
- **undo 20 times**, then redo.

For each, the time, and the **longest freeze**: the longest the window went
without handling events, measured with a timer that should fire every 10 ms.
A student notices a freeze over about 0.1 s and thinks the app is stuck after
about 2 s.

The viewer's frame rate depends on the graphics card, and CI has none (it
draws with the flat fallback). The tests time the flat fallback in CI; a
script (`tools/load/frames.py`) times real frames with OpenGL on a real
computer, to run by hand on Windows, macOS and Linux before a release.

## How they run

- **Library:** `tests/load/test_*.cpp`, Catch2, tagged `[load]`, in a separate
  `sb_load_tests` program so the everyday tests stay quick. They write each
  time to `build/<preset>/load/results.json`.
- **App:** `tests/load/app/test_*.cpp`, in `sb_app_load_tests`.
- **Budgets:** `tests/load/budgets.json` gives each measurement two limits:
  - a **ceiling**, in seconds or MB: about three times what it takes today on
    CI's Linux machine, since CI computers vary by a third or more from run to
    run;
  - a **growth** limit: how much longer 2N may take than N. Twice is in step
    with size, and 3 times (the usual limit) leaves room for how much times
    vary; a step that should be in step but takes 4 times is growing with the
    square.
  
  A test fails if either is broken. Like corpus values, budgets are never
  raised just to pass: only for a change that has to cost more, explained in
  the commit.
- **ctest:** `load.*` tests, labeled `load`. `ctest --preset dev` runs only
  the small sizes (under 30 s in all); `ctest --preset load` runs them all.
- **CI:** a `load` job on Linux, on every pull request, after the build. It
  posts a table to the job's summary: each time, its budget, and the change
  from `main`.
- **CLI:** `sketchbillet_cli bench <file.sb>` times a full rebuild, save,
  open and export of any design, step by step, so a student or teacher can
  send us a slow design and its numbers. It gets a page in `docs/cli/`.

## Building it

Each part is one pull request:

1. **Big designs and their tests (library).** The design maker, the
   correctness checks, the timings, `budgets.json`, `results.json`, the
   `load` label and preset. The three problems above go in with their
   budgets set to today's numbers and marked `known slow` in `budgets.json`
   (named with the part below that fixes each), so they show in every table.
2. **`sketchbillet_cli bench`**, with its CLI page.
3. **The CI job** and its summary table.
4. **The desktop app tests,** with the freeze timer, and `tools/load/frames.py`.
5. **Faster faces from big sketches** (planned as faster sketches; part 1
   found the solver is quick in Release and the faces are the slow part):
   find why making faces from many shapes grows with the square, and fix it.
   The traced panel's budget then comes down to the in-step one. Done.
6. **Rebuild off the main thread.** The app rebuilds in the background: the
   window stays live, shows progress after 0.3 s, and a new change stops the
   old rebuild. The document stays read-only during it, so only Commands
   change it (rule 2). The freeze budget comes down to 0.1 s.
7. **Faster long timelines,** if parts 1 to 6 show it's still needed: find
   where the square comes from (the cuts themselves, naming, or copying
   shapes), and fix that.
   Done in three: 7a (naming and the missed-cut check), 7b (a pattern cuts
   its copies in one Boolean), 7c (why a change in the app's Properties takes
   longer than undoing it).
8. **Faster drawings of big assemblies** (added when part 1 found it): the
   hidden lines of a drawing of many components. And (found by part 4a) lay
   out a sheet only when it's shown, once, not again for every change while
   the Drawing panel is hidden.

Parts 1 to 4 add tests, and 5 to 8 fix what they find.

**As built (Dec 15, 2026), part 1:** `tests/load/` (see its README), one ctest
test per design (`load.pegboard`, `load.pattern_plate`, `load.traced_panel`,
`load.parameters`, `load.robot`, `load.drawing`), each its own program run so
its memory is its own, with results in `build/<preset>/load/<design>.json`. The
small sizes run in every `ctest` (about 5 s); `SB_LOAD=full`, set by the `load`
and `load-ci` test presets (Release builds), runs the full ones. Ceilings are
checked only in Release builds, as CI builds: a Debug build is slower by
different amounts in different places (it solves sketches some 40 times
slower), so it checks only correctness and growth. Sizes as planned;
the traced panel has 50 and 100 shapes, each a square with a round hole, so
250 and 500 sketch pieces.

At full size, part 1 found (Release, Linux, 2 cores):

- **Patterns cut their copies one at a time:** a pattern of 200 copies of a
  hole takes 17.3 s (100 copies 4.5 s), as long as 200 Hole steps (17.1 s).
  Part 7.
- **Making faces from a sketch of many shapes grows with the square:**
  extruding 100 shapes takes 7.2 s (50 shapes 1.8 s), though solving the
  sketch takes 0.25 s. Part 5.
- **The sketch solver is fine** in a Release build. The 27 s for 800 lines
  found before planning was a Debug build, whose math library (Eigen) runs
  some 40 times slower unoptimized.
- **A drawing of the 200-component robot** takes 7.4 s to lay out, 6.7 times
  as long as 100 components (1.1 s). Part 8.
- A pegboard's 3MF grows a little faster than in step (1.2 s for 200 holes,
  2.9 times 100's): meshing a face with many holes. Not planned yet.
- Parameters (400 in a chain), joints (a tower of 200), saving, opening,
  exporting and PDFs all grow in step and take under a second.

**As built (Dec 15, 2026), part 2:** `sketchbillet_cli bench <file.sb>
[--repeat <n>] [--slowest <n>]` ([its page](../cli/bench.md)) times opening,
a full rebuild, a rebuild with nothing changed, saving (and the file's size),
STEP and 3MF export, drawings as a PDF, and the most memory used, then lists
the slowest steps, with an assembly's parts' steps named `Part: Step`. To know
each step's time, a rebuild now records it: `FeatureResult::seconds` (0 for a
step reused from the last rebuild; plugin API 99). No `--json` yet: the text is
what a student sends.

**As built (Dec 16, 2026), part 3:** steps in CI's Linux job, after its other
tests and installers rather than a job of their own, so they reuse its Release
build: `ctest --preset load-ci`, one design at a time (about 6 minutes). Then
`tools/load/summary.py` (tested by `tools.load_summary`) writes the table to the
job's summary page, compared with the newest run on `main` that saved its
results (the `load-results` download), and the results are saved for the next
pull request. A change from `main` isn't shown for times under 0.05 s.

**As built (Dec 16, 2026), part 4a:** `load.app_pegboard` and `load.app_robot`
(`tests/load/app/`, the `sb_app_load_tests` program): the designs saved with a
drawing sheet and opened in the whole app (every built-in plugin, offscreen),
then each click timed with its freeze (`FreezeWatch`: a timer due every 10 ms,
and the longest gap between its ticks). The undo of 20 changes became an undo
and a redo of the change to the first hole, which is the slow one. The 3D
view's frames (`tools/load/frames.py`) are part 4b, next: they need the real
3D view, which CI doesn't have.

At full size, part 4a found (Release, Linux, 2 cores):

- **The drawings plugin lays out a drawing sheet when nobody is looking at
  it.** With the Drawing panel hidden, opening a file lays out its sheet
  more than once (to fit it, then to fill in the panel's side form), and so
  does every change. Opening the 200-component robot takes 22.9 s, almost
  all of it three layouts of 7 s each, against 0.003 s to rebuild it.
  Changing the pegboard's last hole takes 2.1 s, against 0.08 s to rebuild.
  Part 8.
- **Inside the app, each Hole step's rebuild takes about twice as long** as
  in the library tests: changing the first of 200 holes takes 37.6 s against
  17.4 s, with one rebuild, as it should be. Not known why yet. Part 7.
- **Picking a step or a face freezes the window for 0.4 s** with 200 holes,
  growing in step with them. Over the 0.1 s a student notices. Not planned
  yet.
- Every change freezes the window for as long as it takes, since it rebuilds
  on the window's thread. Part 6.
- Scrolling the feature tree and the timeline, and showing the pegboard's
  drawing (0.9 s for 200 holes), grow in step.

**As built (Dec 17, 2026), part 4b:** `sketchbillet --time-frames <n>`
(`apps/sketchbillet/FrameTimer.cpp`) turns the first 3D view once around the
design in n frames, each repainted and finished on the graphics card
(`glFinish`), and prints frames a second, the middle and slowest frame, the
view's size and the graphics driver; it says so and quits with 1 if there's
no 3D view. `tools/load/frames.py` makes the two big designs with
`sketchbillet_cli`, times each and prints a Markdown table, to run on Windows,
macOS and Linux before a release. CI checks the option works on a virtual
screen with Mesa (`app.time_frames`), without and with a bad number, and that
`frames.py` reads its output (`tools.load_frames`). There are no budgets for
frames: they're the graphics card's, not ours.

**As built (Dec 17, 2026), part 5:** two things grew with the square of the
number of shapes in a sketch, and both now grow in step:

- **Joining the extruded shapes.** Extrude and Revolve joined each shape's solid
  onto all the ones before, one Boolean at a time, naming the whole growing body
  after each. They now name each solid, join them all at once with a new kernel
  operation, `IKernel::unite(shapes)` (one OCCT fuse with every solid; its
  history numbers each face's input by its place in the list; plugin API 100),
  and name the result once. The names are the same as before.
- **Finding which shape is inside which.** `findProfiles` compared every pair of
  loops point by point. It now skips pairs whose boxes are apart, which can't be
  inside each other or cross, so the answer is the same.

Extruding the traced panel's 100 shapes now takes 0.22 s (it took 7.9 s in
Release), and 0.07 s for 50; rebuilding the whole panel, solving included,
0.37 s (it took 7.9 s). Its budgets are lowered to match, and it's no longer known slow.
Tests: `unite` on touching and separate solids, the same body as joining one at
a time, and one or no shapes; `findProfiles` on a sketch of 200 shapes with
holes and four inside a bigger one; an extrude of 20 shapes names every face
for its own curve; corpus case `unite-touching-cubes`.

**As built (Dec 18, 2026), part 8, first half:** the Drawing panel lays out a
sheet only when it shows, and once a change. While it's hidden it doesn't sync
(it does when shown), and fitting the sheet waits until the canvas shows. While
it shows, it skips `DocumentChanged` when there's a kernel, since a rebuild and
`RebuildFinished` always follow: it used to lay the sheet out twice a change,
once with the old rebuild. `SheetCanvas::layouts()` counts layouts, for the
test. In Release, with 200:

| Design, action | Before | After |
| --- | --- | --- |
| Robot, open | 22.9 s | 0.03 s |
| Pegboard, change the last hole | 2.1 s | 0.16 s |
| Pegboard, undo or redo the first hole's change | 38 s | 15 s |
| Pegboard, open | 20.6 s | 14.2 s |
| Pegboard, pick a step | 0.43 s | 0.34 s |

The robot's open and the pegboard's last-hole change are no longer known slow;
their budgets, and the others', are lowered to match. Left for part 8: the
hidden lines themselves (showing the robot's sheet takes 9.5 s). Left for part
7: changing the first hole in Properties still takes 30 s, twice as long as
undoing it, so the "twice as slow in the app" isn't the drawing.

**As built (Dec 22, 2026), part 6a:** the core of rebuilding in the
background, not yet switched on in the app.

- `Document::regenerate()` takes a stop flag, checked before each step and each
  of an assembly's parts; a stopped report says so (`RebuildReport::stopped()`)
  and isn't `ok()`.
- `DocumentList::setBackground(post)` rebuilds on a thread of its own
  (`std::async`), and sends `RebuildFinished` back on the list's thread through
  `post`. Every change (`execute`, `undo`, `redo`, `markSaved`, `close`) first
  stops a running rebuild and waits for it, which is at most the step being
  built, so only one thread ever changes a design, and the rebuild's starting
  point stays put. A stopped rebuild is dropped and the last whole one kept; one
  that finished first is kept quietly, and the next change's rebuild announces
  itself. `rebuilding()` says whether one runs; `waitForRebuilds()` finishes
  them now. Without `post`, rebuilds run in place, as before.
- Plugin API 101; the plugin guide says the rebuild may come after `run`
  returns.

Next, 6b: the 3D view and exports mesh shapes on the window's thread, writing
into OCCT data a background rebuild may be reading. Then 6c switches the app on.

**As built (Dec 22, 2026), part 6b:** kernel operations never write into the
shapes they're given, now a rule in `IKernel`'s documentation. Three broke it:

- **Meshing** (`tessellate()`, STL export) put triangles on the shape itself. It
  now meshes a copy with its own faces and edges (the 3D view already drew a
  copy).
- **Booleans** let OCCT raise their inputs' tolerances to make them meet. The
  Booleans on other steps' shapes (Boolean, `unite`, rib, thread) now run
  non-destructively. No result, name or corpus value changed.
- **Shell** (OCCT's thick solid) raised its input's tolerances. It hollows out
  a copy, with its faces in the same order, so face numbers hold.

`occtFingerprint()` (in `sb/kernel_occt/OcctShape.h`) sums up what an
operation could change in place: tolerances, each edge's curves, which faces
carry triangles. `test_inputs_unchanged_occt.cpp` runs every operation on shapes
made by operations and checks their fingerprints don't change. Without the
fixes it fails on meshing, `unite` and shell. A stress test rebuilds a 20-hole
plate in the background twelve times while the test thread meshes, measures,
exports and projects the last rebuild's shapes, and checks the result is right
and the same as a rebuild in place. It and the background tests pass under
ThreadSanitizer, which sees our code but not inside OCCT (a system library);
the fingerprint test is what checks OCCT's side.

**As built (Dec 22, 2026), part 6c:** the desktop app rebuilds in the
background (`main.cpp` turns it on, posting finished rebuilds back to the
window's thread; `--smoke-test`, `--time-frames` and `--screenshot` keep
rebuilding in place, so what they measure or draw is finished). While a
rebuild runs:

- The status bar shows "Rebuilding..." with a busy bar, after 0.3 s, so quick
  changes don't flicker it.
- Properties says "working it out..." for a step the last rebuild doesn't
  have yet, not "didn't build".
- Import, the print check and export wait for the rebuild first, so they use
  the design as it is now. The demo player waits too.
- Another change stops the rebuild and starts a new one (6a).

The app load tests run the same way. At full size (200 holes) the window now
freezes about 0.3 s on open, undo, redo and editing the first step, down from
the whole rebuild (13 to 31 s); the freezes' ceilings came down to the 1 s
floor and their growth limits to 3. What's left is the window catching up when
a rebuild lands: it redraws the new shape and refills its panels at once (not
planned yet). The rebuilds themselves are as slow as before (part 7). The
fixture's wait loop now sleeps between events instead of spinning, which took
a core from the rebuild; open's growth went from 4.3 back to 3.7, under its
limit of 4. `tests/app/test_background.cpp` checks the window stays live
while a slow solver takes 0.8 s a sketch, the indicator, Properties and that
export waits.

**As built (Dec 22, 2026), part 7a:** sampling the 200-hole pegboard's
rebuild (gdb stacks, Release) showed three things growing with the number of
holes, each done once per Hole step:

- **Weighing the whole body** before and after each cut (about a fifth of the
  time), only to warn when a hole misses. A cut that took something away
  leaves a face that comes from the tool alone (a hole's wall), which the
  cut's history says. Only when it doesn't (a miss, or a cut that swallows a
  separate piece whole) are the volumes compared. Holes, extrude cuts and
  patterns.
- **Measuring every face again** for naming (about a fifth): each step's
  result keeps its input's faces, the very same ones, but `elements()`
  measured each one's area and center again. The OCCT kernel now keeps each
  face's measurements while the face is in use (up to 50,000 faces, then it
  starts again), and gives back exactly what it measured before. A test
  checks a kernel that has measured before always agrees with a new one,
  kept, moved and mirrored faces included.
- **OCCT's Boolean** on a plate with more holes: splitting and classifying a
  face with many holes and rebuilding the solid. That's OCCT's own work, the
  rest of the time now. It can't be helped for 200 separate Hole steps; a
  pattern can cut all its copies in one Boolean (part 7b).

The pegboard's rebuild went from 11.6 s to about 8 s at 200 holes, and from
2.9 s to 1.6 s at 100. Since 100 holes sped up more, growth went up: 3.6 to
5.9 times across three runs on 2 cores. The growth limits of the known slow
entries were set again from those runs by the usual rule (the user agreed),
and their ceilings came down from 52 to 59 s to 27 to 36 s. No corpus value
changed. In the app, changing the first hole in Properties went from 30.8 s
to 12.5 s, against 8.3 s to undo it: 1.5 times, not 2, still not known why
(part 7c).

**As built (Dec 30, 2026), part 7b:** a Pattern or Mirror whose steps all
cut (holes) joins every copy into one tool and cuts it once; one whose steps
all join, or that copies the whole body, joins everything in one `unite()`.
Cuts can be made in any order with the same result, and so can joins; steps
that mix the two still go one copy at a time, in order. A copy cut something
when a face of the result comes from it alone (traced back through the
joined tool's history); only a copy with no such face is cut alone to see
whether it really missed, so the warning names the same copies as before. A
test checks a pattern of holes makes the same plate as one Hole step drilling
each hole: volume, faces, edges, valid, a warning for each copy off the plate,
and a name for every face, with holes apart, overlapping and off the edge.

The pattern plate's rebuild went from about 9 s to 1.4 s at full size, and
cutting its holes from 8.7 s to 0.7 s. Cutting the holes grows 2.2 to 2.4
times when they double, so it's no longer known slow. The rest still grows
by 2.6 to 3.6, a little faster than the holes (OCCT splitting a face with
many holes): their growth limits came down to 3.5 and 4.5, their ceilings
from 31 to 36 s to 4.3 to 5.6 s.

**As built (Dec 31, 2026), part 7c:** why changing the first hole in the
app's Properties took longer than undoing it (2 times before part 7a, 1.5
times after). Logging every change and timing each background rebuild in the
app test showed one change and one rebuild for each, doing the same Booleans
(stack samples). Over three full-size runs the edit's rebuild took 9.8 to
11.5 s at 200 holes, undo's 9.0 to 10.0 s and redo's 8.7 to 11.1 s; at 100
holes 2.5 to 2.6 s against 2.3 to 2.4 s. What's left is run-to-run noise,
plus perhaps 5 to 10% for being the first rebuild to hold two whole 200-hole
results at once (new memory), which isn't worth chasing. The gap shrank
with part 7a, which took the weighing out of each Hole step; why it was
bigger in the app than in the library wasn't found. The edit's ceiling came down
from 38 to 35 s; no code changed.

**As built (Jan 1, 2027), part 8b:** a drawing is laid out again after every
change to its design, drawing changes too (moving a view, adding a size), and
each view worked out its hidden lines again, the slow part (OCCT's exact
hidden-line removal: about 56% hiding each edge behind the faces in front of
it, the rest loading the shapes and finding their outlines). The OCCT kernel
now keeps the 24 views it drew last, by the shapes drawn, the direction and
the options, and gives back exactly what it drew. A layout moves each
component into place afresh: the same shape with the same numbers, but a
placement of its own, which OCCT's `IsEqual()` tells apart, so placements are
compared by their numbers. A test checks a kernel that has drawn before always
agrees with a new one: again, moved, moved the same way afresh, each option,
another direction, two shapes both ways round, and after more views than it
keeps (it fails if placements or the hidden option are left out).

New measures: `relayout_robot` (library) and `move_view` (app) move the
robot sheet's front view and lay it out again. At 200 components that's
0.004 s in the library and 0.015 s in the app, against 4.2 s before. Showing
the drawing in the app laid it out twice; now the second is kept: 8.4 s to
4.2 s. Left for part 8c: the first layout, which still works out each view's
hidden lines one after another on the window's thread.

A change that changes `sb_model`, `sb_kernel` or naming (parts 5 to 8) gets the
usual line-by-line review.

## Choices

1. **How big?** N as in the table (about 200 steps, 400 sketch lines, 100
   components), with 2N for growth. A high school part is usually under 50
   steps; makers and shops go further. *Proposed:* these sizes now, bigger
   later.
2. **Fail or warn?** *Proposed:* a broken budget fails the pull request, like
   any test. The alternative, warning only, lets slowdowns pile up unseen.
3. **On every pull request?** *Proposed:* the small sizes in every `ctest`
   run, and the full set in its own CI job on every pull request (about 5
   minutes). The alternative is once a night.
4. **Fixes in this plan?** *Proposed:* yes, parts 5 to 7, since the tests
   already show the problems. The alternative is tests only, and a separate
   plan for the fixes.
