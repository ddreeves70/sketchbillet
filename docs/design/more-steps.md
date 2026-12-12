# Sweep, loft, rib, draft and thread

> **Draft, for review.** Phase 4's last item (see the [roadmap](roadmap.md)),
> after [Assemblies](assemblies.md) and [Drawings](drawings.md): "More features:
> sweep, loft, draft, rib, thread." Parts 1 to 6 are built (see
> [Building it](#building-it)). The five questions were settled on Dec 10,
> 2026, when this plan was merged as drafted (see [Choices](#choices)). Changes
> to `sb_model`, `sb_kernel`, naming and the file format need a line-by-line
> human review, as always.

Extrude and revolve make shapes that are the same all along: straight out of a
sketch, or round a line. Students soon want more:

- a handle, a hook or a pipe that **bends along a path**;
- a vase, a funnel or a nose cone that **changes shape** from one end to the
  other;
- a thin wall that **holds up** a shelf or a bracket;
- sides that **slope a little**, so a part comes out of a mold or a cookie
  cutter comes out of dough;
- a **screw thread**, so a jar's lid screws on, or a printed bolt fits a nut.

This page plans five new kinds of step for them, in the order they get built:

| Part | What the student gets | Status |
| --- | --- | --- |
| 1. Sweep | A sketch's shape swept along a path: a sketch's lines, arcs and splines | Done |
| 2. Helix | A sweep along a coil: springs, spirals, and what threads are made of | Done |
| 3. Loft | A solid that blends from one sketch's shape to the next, through two or more | Done |
| 4. Rib | A thin wall from a sketch line, grown until it meets the body | Done |
| 5. Draft | Faces tilted a few degrees from a pull direction; and an extrude that tapers | Done |
| 6. Thread | A real thread on a round face, outside or inside, from the screw sizes, with room to fit when printed | Done |
| 7. Guides | The user's guide, reference parts, two tutorials | Planned |

## Words

These words mean one thing each, in the app, the guides and the code:

- A **profile** is the closed shape that's swept or lofted: a sketch's
  rectangle or circle.
- A **path** is what a profile is swept along: a sketch's lines, arcs and
  splines joined end to end, a chain of a body's edges, or a **helix**.
- A **helix** is a coil, like a spring's: it goes round an axis and climbs one
  **pitch** each turn.
- A **section** is one of the shapes a **loft** passes through, in order.
- A **rib** is a thin wall made from a line in a sketch: the line says where it
  goes, the **thickness** how thick it is.
- **Draft** is a slope of a few degrees on faces, measured from the **pull
  direction**, the way a part comes out of its mold. The **neutral face** stays
  where it is; the faces tilt about where they meet it.
- A **thread** is the spiral ridge on a screw (**outside**) or in a nut
  (**inside**). Its **size** is like `M6`: 6 mm across, its **major diameter**.
  Its **pitch** is how far it moves in one turn (1 mm for M6). The **minor
  diameter** is across the bottom of the groove.
- **Fit** is the room left between a printed thread and the one it screws
  onto, because 3D printers make things a little fatter than drawn.

## 1. Sweep

**What the student does:** sketch a profile (a circle 8 mm across), sketch a
path on another plane (an L of a line and an arc), and click **Sweep**: the
circle is carried along the L, turning with it, into a bent rod.

- **Profile:** a sketch's closed shapes, like Extrude. The path must start on
  their sketch's plane (usually at the shapes; beside them, they follow the
  path's shape from where they are); if it doesn't, the sweep says so and how
  to fix it.
- **Path:** a sketch's lines, arcs and splines joined end to end (open, or
  closed for a ring; one circle is a ring too), found by `sketch::findPath()`,
  which says plainly why pieces don't make one path (a branch, a gap, a piece
  left over). It can be drawn from either end: if it starts away from the
  shapes, the sweep tries it the other way round.
- **Turning with the path:** the profile keeps its angle to the path as it
  bends (OCCT's corrected Frenet frame), which is what a student expects of a
  bent pipe.
- **Picking in the app:** the shape's sketch, then Ctrl-click the path's (the
  feature tree keeps the order rows are picked in).
- **Join, cut or new body,** like Extrude: a swept groove is a cut.
- **What can go wrong:** a path that bends tighter than the profile is wide
  folds the solid over itself. The kernel's validity check finds it, and the
  message says: "The path bends too tightly for this shape: make its arcs
  bigger than X mm, or the shape smaller."

**Kernel:** `IKernel::sweep(face, path)`, on OCCT's `BRepOffsetAPI_MakePipe`,
which sweeps a whole face (holes and all) and gives each side face from a
(path edge, profile edge) pair. A path crosses the boundary as a new value
type, `SweepPath`: 2D pieces (the same `Edge2`s a face's outline uses) in a
plane, open or closed. A closed path leaves an untidy seam where it meets
itself, which OCCT's checker rejects: it's mended (`ShapeFix_Shape`, with each
face followed through the mending), and real folds are found by
`BRepAlgoAPI_Check`'s self-crossing check, which the mending doesn't hide.
Each side face's history has two origins: the profile's `Edge`, and a new
`OriginKind::Path`.

**Naming:** each side face is `side:<curve>:<path>`, after the profile curve
it's swept from and the path curve it runs along; the ends are `start:<curve>`
and `end:<curve>`, as Extrude's are.

## 2. Helix

**What the student does:** pick **Sweep**, and for its path choose **Helix**:
an axis (a line, an edge or a round face's axis), a radius, a pitch and a
number of turns (or a height). Sweep a circle along it for a spring.

- A helix is an option of the sweep's path, not a step of its own, so there's
  one less thing to learn. (See the questions.)
- **Left- or right-handed;** right by default.
- **Taper** (an angle) makes a cone-shaped spiral.

**Kernel:** a `Helix` value (axis point and direction, radius, pitch, turns,
hand, taper), made into a path on OCCT's helical curves (a line on a
cylindrical surface, as OCCT's own bottle example makes its thread).

**Naming:** `side:<curve>:helix`, `start:<curve>`, `end:<curve>`.

**Volume, worked out by hand:** the profile stays in a plane through the axis
as it climbs (it doesn't tip along the coil), so the climb doesn't change the
volume: like a revolve, it is the profile's area times the distance its
centroid goes round, `area * 2*pi*R * turns`, when it doesn't touch itself.
(Not the area times the helix's length, which would count each slanted slice
as if it were square to the coil.)

**As built (Dec 2026):** the helix's radius is where the profile is, so it
isn't a setting; its axis is the sketch's x or y axis or a helper line, as for
Revolve. `turns` or `height` can be given. The **taper** (a cone-shaped spiral)
is in [Not yet](#not-yet).

## 3. Loft

**What the student does:** sketch a square on the ground, a circle on a plane
60 mm above it, and click **Loft**, picking them in order: a vase that turns
from square to round.

- **Sections:** two or more sketches' closed shapes, or flat faces of a body,
  in order. Each section must have the same number of shapes (one, or one with
  a hole in it: a hollow loft).
- **Smooth or straight:** smooth (the default) curves through the sections;
  straight goes from each to the next in flat or ruled faces, which is easier
  to print and to measure.
- **Matching the sections' corners:** SketchBillet matches each section's start
  to the nearest on the next, so the sides don't twist. A **start at** choice
  on each section fixes a twist when it guesses wrong.
- **Ends:** flat, or closed to a point (a nose cone), from a sketch point as
  the last section.
- **Join, cut or new body,** like Extrude.

**Kernel:** `IKernel::loft(sections, options)`, on OCCT's
`BRepOffsetAPI_ThruSections`.

**Naming:** each side face is `side<n>:<curve>`, the side from section `n` to
the next after the curve of section `n` it starts at; the ends `start:<curve>`
and `end:<curve>`. A smooth loft's faces span every section: `side:<curve>`.

**As built (Dec 2026):**

- **Naming** is `side:<curve>` for straight sides too, without the `<n>`: a
  curve's id already says which sketch, so the section number adds nothing. A
  side from a point is named for the next section's curve. Where matching the
  corners splits a side in two (a square's side meeting a circle's seam), the
  two pieces are numbered, as other repeats are. This needs the naming review.
- **Matching** is OCCT's (`CheckCompatibility`), which lines up each shape's
  corners with the next's. A square to a circle doesn't twist; a square to the
  same square turned 45 degrees does, as drawn.
- **In order:** the sections must go from one end to the other: from each
  section's middle to the next, the loft can't turn back (`kernel.loft.order`).
  Out of order, OCCT made a solid that passed every check but folded through
  itself.
- **Hollow lofts** are one loft through the outlines, less one through the
  holes.
- Sections from **flat faces of a body**, and the **start at** choice to undo a
  twist, are in [Not yet](#not-yet).

**Volume, worked out by hand:** a straight loft between shapes whose corners
match is, a slice `t` of the way up, `(1-t)^2 A1 + t^2 A2 + 2t(1-t) K` in
area, `K = 1/2 sum(p_i x q_(i+1) + q_i x p_(i+1))`, so its volume is
`h (A1/3 + A2/3 + K/6)`: a frustum for two squares, `h/3 (A1 + A2 + sqrt(A1 A2))`.
A smooth loft through three circles curves through their radii as a parabola.

## 4. Rib

**What the student does:** on a sketch through the middle of an L bracket,
draw one slanted line from the upright to the base, and click **Rib**: a wall
4 mm thick fills in under the line, down to the bracket.

- **Line:** a sketch's open lines, arcs or splines. The rib grows from the line
  in the sketch's plane, away from the side picked (or both ways), until it
  meets the body.
- **Thickness,** centered on the line, or to one side.
- **What can go wrong:** a rib that never meets the body says so: "Rib1's line
  doesn't reach Bracket: draw it to touch the body at both ends."

**Kernel:** `IKernel::rib(shape, path, plane, thickness, side)`, on OCCT's
`BRepFeat_MakeLinearForm`.

**Naming:** faces it kept keep their names; the rib's two walls are
`left:<curve>` and `right:<curve>` (left and right as you go along the line),
and its top `top:<curve>`.

**As built (Dec 2026):**

- **Not on `BRepFeat_MakeLinearForm`:** the rib is the region between the line
  and a long way off, on one side, thickened into a slab; less the body; the
  piece at the line's middle, if it doesn't run off to the slab's far side (so
  it meets the body all round); joined onto the body. Every face is traced
  through the cut and the join, and the side that meets the body can be found
  by trying both.
- **Grows:** toward the body by default (the side that meets it; the smaller,
  if both do), or left, right or both ways, as the line goes from its start,
  seen from the sketch's front.
- **Each end must touch the body** (`kernel.rib.ends`, with how far off it
  is): otherwise a line stopping short could still make a wall, closed off by
  the slab's side.
- **Naming:** the walls are `front:<curve>` and `back:<curve>`, after the
  sketch's front (the side its plane faces), not left and right: a wall is
  flat across the whole rib, square to the sketch's plane's direction, so front
  and back say which one it is. This needs the naming review.
- **Thickness** is centered on the sketch's plane, or out of its front or
  back, like an Extrude's side.

**Volume, worked out by hand:** the region's area (a triangle under a slanted
line across a square corner) times the thickness.

## 5. Draft

**What the student does:** a box for an ice tray's mold, all its side faces
picked, and **Draft** at 3°: the sides slope in towards the top, so the tray
lifts out.

- **Faces:** the ones to tilt, picked in the viewer.
- **Pull direction:** a face (its normal) or an edge; by default, straight up
  from the neutral face.
- **Neutral face:** the face the drafted faces tilt about, where they meet it;
  by default the one most facing against the pull.
- **Angle:** 0.5° to 45°, in degrees; 1° to 3° is usual.
- **Extrude with a taper:** an Extrude gets a **taper** angle too, so a sloped
  boss or pocket is one step. It's the same idea, and the one most students
  will meet first.

**Kernel:** `IKernel::draft(shape, faces, direction, neutralPlane, angle)`, on
OCCT's `BRepOffsetAPI_DraftAngle`; Extrude's taper on `LocOpe_DPrism`, or as a
loft between the sketch and its offset.

**Naming:** a drafted face keeps its name; it's the same face, tilted.
A tapered extrude names its faces as Extrude does.

**As built (Dec 2026), Draft:**

- **Pull** is an axis (`x`, `-x`, `y`, `-y`, `z`, `-z`) or `auto`: straight
  away from the neutral face if one is picked, otherwise up. A face or an edge
  as the pull direction is in [Not yet](#not-yet).
- **Neutral face** as planned: by default the flat face, not one being tilted,
  facing most against the pull (the lowest, if several do). The kernel takes a
  point on the neutral plane, square to the pull.
- **Which way:** each face's outward direction tilts toward the pull, so an
  outside face leans in and a pocket's wall leans out, both so the part slides
  out. OCCT's `BRepOffsetAPI_DraftAngle` does it; its history comes from
  `ModifiedShape()`, as it's a shape modifier.
- **Extrude's taper** was its own piece (5b), to keep each change small.

**As built (Dec 2026), Extrude's taper:** no new kernel operation. The
extrude is made straight, then its side faces (those from the sketch's edges)
are drafted about where it starts: toward its end for a positive taper
(narrowing), toward its start for a negative one (widening). The two histories
are joined, so the faces are named exactly as a straight extrude's. For
**Both**, it starts at the back end, so it's one slope through the sketch.
Less than 45 degrees either way; too much for the distance, and the sides would
meet (`extrude.taper_failed`).

## 6. Thread

**What the student does:** a bolt's shank is a cylinder 6 mm across; pick its
side face, click **Thread**, choose **M6**: a real thread is cut into it. A
nut's hole, picked the same way, gets the inside thread to match.

- **Face:** a round face, outside (a shaft) or inside (a hole). Its size
  should be the thread's: an M6 outside thread on a 6 mm shaft, an inside one
  in a 5 mm (tap drill) hole. If it isn't, the step says which size it should
  be.
- **Size:** from the same screw table as [holes](../user-guide/holes.md) (M2 to
  M8 now, more added), each with its coarse pitch; or **custom**: a diameter
  and a pitch, for a jar's lid (say 2 to 4 mm).
- **Length,** from the face's start (the full face by default), and **hand**
  (right by default).
- **Profile:** the ISO metric thread's 60° shape. A custom thread can be
  **square** or **round** (rounded tops), which print better at big pitches.
- **Fit:** the room left for printing, 0.2 mm by default, taken off an outside
  thread and added to an inside one. Set it to 0 for a thread that's cut or
  tapped rather than printed.
- **Drawn the usual way:** on a drawing, a thread is shown as a thin line at
  its minor diameter, not as a spiral, with a size added by itself:
  `M6x1` (see [drawings' sizes](drawings.md#5-dimensions)).

**Kernel:** a thread's groove (or ridge) is the profile swept along a helix
(part 2), then cut from (or joined to) the body, with OCCT's Booleans. Threads
are the hardest Booleans SketchBillet has made: long thin faces wound many
times round. If a thread can't be made, it says so and leaves the body as it
was, and the reference parts include the sizes most used (M3 to M8, and a jar's
40 mm thread) so a failure shows up in the tests, not in a classroom.

**Naming:** faces it kept keep their names; the thread's faces are
`thread:<face>` (its flanks and crest), after the round face it's on.

**Volume, worked out by hand:** a thread's ridge is its profile swept round
the axis as it climbs: its volume is the profile's area times `2*pi*r` (r the
profile's centroid's distance from the axis) times the turns, which the
reference parts use.

**As built (Dec 2026), part 6a:**

- **The groove, not the ridge,** is swept and cut: the ISO basic profile's
  space between ridges (an outside thread's: P/4 wide at its root, 7P/8 at the
  outside, 5H/8 deep), kept narrower than the pitch so its turns don't touch.
  Where it runs out past both ends of a face, what it takes is exactly its
  area times `2*pi*r` times `L / P`, whatever the thread's length: that's what
  the corpus case and the M6 rod and nut reference parts check.
- **The fit** is a ring along the thread, fused with the groove: the shaft
  turned down, or the hole opened up. With no fit the ring's face lies on the
  round face itself. Cutting the groove alone, OCCT's Boolean silently left the
  body as it was where the groove's flanks cross the round face; cut as one
  tool with the ring, it's right.
- **Ends:** at an end where the body ends it runs a turn past; at a shoulder it
  stops a turn short (half a turn left a 0.03 mm sliver OCCT couldn't cut). The
  ring ends a quarter turn past the groove: ending exactly at the groove's end
  plane, the fuse left the two as separate solids.
- **Sizes:** the screw table gained each size's diameter and coarse pitch. A
  shaft must be within 0.05 mm of the diameter, a hole within 0.1 mm of the tap
  drill (the diameter less the pitch). The fit is 0 to 1 mm.
- **Naming:** the thread's own faces are `<step>/thread`, numbered (not
  `thread:<face>`: they're the thread's, whichever face it's on).
- **Speed:** the groove's sweep skips the check that it doesn't cross itself
  (it can't, being narrower than the pitch), which took most of the time. An
  M6 thread 20 mm long builds in about 2 s.
- **The jar's lid** (a 40 mm thread) is tutorial 14's; the bolt is in the tests
  (its thread stops at the head, so its volume is checked between bounds).
- **Next (6b):** square and round profiles for custom threads, and threads drawn
  the usual way on drawings.

**As built (Dec 2026), part 6b's shapes:** `ThreadProfile` Square and Round, for
any thread (not only custom ones), both half the pitch deep so the hole is still
the diameter less the pitch. Square: a groove P/2 wide with straight sides.
Round: the same, with a half circle P/4 across at its bottom and the ridges'
edges rounded P/8, stopping 0.05 P short of the tips so no curve touches the
round face. Checked by adding up the groove's width at each depth, and the
square one exactly (`thread-square-rod`).

**As built (Dec 2026), threads on drawings:** a drawing shows each body as it
was before its Thread steps (each step's face and size come from the names of
the body before it), and draws the thread the usual way (ISO 6410): seen
side-on, an outside thread gets a thin line each side at its root; seen
end-on, any thread gets a thin three-quarter circle, at the root for an outside
thread and at the outside for an inside one. Each thread's label (`M6x1`,
`10x2 square LH`) goes beside it once per sheet. Section views stay as cut.
They are `DrawnView::threads`, drawn in the app, the PDF and a DXF layer
`THREADS`.

## 7. Guides

- **The user's guide:** a page for each step (what it does, an example, tips),
  with pictures rendered from real parts.
- **CLI reference:** a section and a tested example in `commands.md` for each
  new command.
- **Reference parts:** a bent handle (sweep), a spring (helix), a lamp shade
  (loft: hollow, with a volume worked out by hand; the square-to-round vase is
  tutorial 13's), a ribbed angle bracket (rib), an ice-tray mold (draft), and an
  M6 threaded rod and square nut (thread: a rod, not a bolt, so its thread runs
  out at both ends and its volume is exact; the jar's lid is tutorial 14's),
  each checked against volumes worked out by hand, before and after a change.
- **Tutorial 13: a vase.** A loft from a square to a circle, shelled, printed
  without a top.
- **Tutorial 14: a screw-top jar.** A jar with an outside thread on its neck, a
  lid with the inside thread, printed and screwed together: this item's test,
  done with a real printer.
- **Corpus cases** for each new kernel operation.

## Each step, everywhere

Each new step gets the same things the steps before it have:

- a command (`feature.add_sweep`, `feature.add_loft`, `feature.add_rib`,
  `feature.add_draft`, `feature.add_thread`) with plain-word errors that say how
  to fix the problem, and `feature.set_value` for its numbers;
- saving and opening in the `.sb` file (an older SketchBillet says which step it
  doesn't know, as it does for any new kind of step);
- a toolbar button with an SVG icon, picking in the viewer, and its numbers in
  Properties;
- sizes added by themselves on drawings where its numbers say what they
  measure (a sweep's path is its sketch's sizes; a draft's angle is an angle
  size; a thread's `M6x1`), and overall sizes where they don't;
- a property test (volumes, bounds, validity) and a corpus case;
- the plugin API version, where the plugin API changes.

## How it's built

| Library | What changes |
| --- | --- |
| `sb_kernel` | `Path3` and `Helix` values; `sweep`, `loft`, `rib`, `draft` and a tapered `extrude` in `IKernel` |
| `sb_kernel_occt` | Those on OCCT (`BRepOffsetAPI_MakePipeShell`, `BRepOffsetAPI_ThruSections`, `BRepFeat_MakeLinearForm`, `BRepOffsetAPI_DraftAngle`), catching `Standard_Failure` |
| `sb_model` | Sweep, Loft, Rib, Draft and Thread steps; the thread table; naming for each; Extrude's taper |
| `sb_io` | Saving and opening the new steps |
| `sb.modeling` | Their buttons, picking and Properties |
| `sb.drawings` | Threads drawn the usual way, and their sizes |

Nothing outside `sb_kernel_occt` sees an OCCT type, as always.

## Building it

One part per pull request, in order. Parts 1 and 2 come first because the
thread (part 6) is a sweep along a helix.

1. Sweep along a sketch path (done, Dec 10, 2026): `feature.add_sweep`, the
   **Sweep** button, `sketch::findPath()`, the drawer pull reference part and
   the `sweep-bent-rod` corpus case. Paths of a body's edges, and twist, are in
   [Not yet](#not-yet).
2. Helix paths (done, Dec 10, 2026): `IKernel::sweepHelix`, `feature.add_sweep`
   without a path, **Sweep** with one sketch picked, the compression spring
   reference part and the `sweep-helix-spring` corpus case.
3. Loft (done, Dec 10, 2026): `IKernel::loft`, `feature.add_loft`, the **Loft**
   button, the lamp shade reference part and the `loft-square-frustum` and
   `loft-smooth-circles` corpus cases.
4. Rib (done, Dec 10, 2026): `IKernel::rib`, `feature.add_rib`, the **Rib**
   button, the ribbed angle bracket reference part and the
   `rib-bracket-corner` corpus case.
5. Draft (done, Dec 11, 2026): `IKernel::draft`, `feature.add_draft`, the
   **Draft** button, the ice tray mold reference part and the
   `draft-mold-box` corpus case. Extrude's taper (done, Dec 11, 2026, 5b):
   `taper` on `feature.add_extrude` and in Properties.
6. Thread (done, Dec 12, 2026, 6a): `IKernel::thread`, `feature.add_thread`,
   the **Thread** button, the M6 threaded rod and square nut reference parts and
   the `thread-m6-rod` corpus case. Square and round profiles (done, Dec 12,
   2026, 6b), with the `thread-square-rod` corpus case, and threads on drawings
   (done, Dec 12, 2026).
7. Guides, tutorials 13 and 14, and the reference parts (each part above
   brings its own reference part and corpus case; this finishes the set).

## Tested by

- **Property tests** for each kernel operation: volumes worked out by hand (a
  tube along a path, a frustum for a straight loft between two squares, a
  tapered box, a triangular rib, a thread's ridge by its centroid), bounds, and
  validity.
- **Naming:** a fillet on a sweep's side, a loft's end, a rib's wall and a
  thread's neighbor stays on the same edge when the sketch changes.
- **The corpus,** a case per operation, and **reference parts** with a change
  each.
- **Failures:** a path that bends too tightly, sections that don't match, a rib
  that misses, a draft too steep, a thread on a face that's the wrong size or
  not round: each says what's wrong and how to fix it, and leaves the part as
  it was.
- **Printing,** by hand: Tutorial 14's jar and lid, and the M6 bolt and nut,
  printed on a school printer with the default fit, screw together.

## Choices

Settled on Dec 10, 2026, when this plan was merged as drafted (the five
questions it asked):

- **The helix is an option of Sweep's path,** not a step of its own: one less
  thing to learn.
- **Threads are modeled by default.**
- **Fit is 0.2 mm by default,** set on each thread.
- **Extrude gets a taper** in part 5, beside Draft.
- **The tutorials are a vase (loft) and a screw-top jar (thread).**

And from the start:

- **One step per idea,** each with defaults that work, so a student meets one
  new thing at a time.
- **Threads are modeled, not just drawn,** because students print them; a
  drawing still shows them the usual way.
- **Room to fit is built into the thread step,** because a printed thread
  without it doesn't screw on.

## Not yet

- Sweeps along a chain of a body's edges, and a **twist** along the path (OCCT's
  plain pipe has none; it needs `BRepOffsetAPI_MakePipeShell` with a law),
  planned for part 1 and left for later.
- Sweeps with guide curves, and lofts along a path or with guide rails.
- Variable sections (a sweep whose profile changes along the path).
- Lofts through flat faces of a body, and a **start at** choice on each section
  to undo a twist.
- Draft's pull direction from a face or an edge, not just an axis.
- A tapered helix (a cone-shaped spiral), and a helix round an edge or a round
  face's axis of a body.
- Surface sweeps and lofts (open shapes); see the basic surfaces question on
  the roadmap, after the planned phases.
- Cosmetic threads alone (drawn but not modeled), and inch threads (UNC/UNF),
  pipe threads, and multi-start threads.
- Draft analysis (coloring faces by their slope), and parting lines: Stage 5's
  [mold tools](solidworks-scope.md).
- Wrap and emboss (text on a curved face).
