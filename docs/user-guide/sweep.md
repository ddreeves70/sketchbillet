# Sweep

**Sweep** carries a [sketch](sketches.md)'s closed shapes along a **path**
drawn in another sketch, making a solid that bends the way the path does: a
bent rod, a cane, a drawer handle, a pipe, a ring. Draw the shape's cross
section in one sketch, and the line it follows in another.

![A cane swept from a circle along a path that goes up, curves over and goes along](images/sweep-cane.png)

The **path** is the other sketch's lines, arcs and splines, joined end to end.
It can be **open** (a rod with two ends) or **closed** (a ring, with none); one
circle on its own is a closed path too. Helper lines in the path's sketch are
left out, so you can use them to line things up.

As the path bends, the shape keeps its angle to it, the way a bent pipe stays
round all along. The path starts on the shape's sketch plane, usually right at
the shape, and leaves it: draw the path's sketch on a plane that stands across
the shape's. You can draw the path from either end.

Both sketches stay in the design as their own steps. Change either one and the
sweep rebuilds to match.

## In the desktop app

1. Sketch the shape (a circle, say) and finish the sketch.
2. Sketch the path on a plane across the shape's, starting where the shape is,
   and finish it. For a shape on the ground (**XY**), sketch the path on **XZ**
   or **YZ**.
3. In the feature tree, pick the shape's sketch, then **Ctrl-click** the path's
   sketch: the shape's first.
4. Click **Sweep** on the toolbar, or **Create > Sweep**. It's grey unless
   exactly two sketches are picked.

SketchBillet adds `Sweep1`. Pick it to see it in **Properties**:

| Setting | What it does |
| --- | --- |
| **Sketch** | The shape's sketch. |
| **Path** | The path's sketch. |
| **Operation** | **New body**, **Join** (added to a body) or **Cut** (taken out of a body, like a groove). It works like [Extrude's](extrude.md#join-and-cut). |
| **Body** | For Join or Cut: which body. |

## Example with sketchbillet_cli

A cane, 8 mm thick: a circle on the ground, and a path on the front plane (XZ,
where the sketch's y is up) that goes up 40 mm, turns over in a quarter circle
of radius 15, and goes along 45 mm:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save cane.sb feature.add_sketch plane=xy name=Round
cane: 1 step
  Round        ok  empty
wrote cane.sb
$ sketchbillet_cli run --open cane.sb --save cane.sb sketch.add_circle sketch=Round center=0,0 radius=4
cane: 1 step
  Round        ok  1 circle, 0 constraints, free to move 3 ways
wrote cane.sb
$ sketchbillet_cli run --open cane.sb --save cane.sb feature.add_sketch plane=xz name=Path
cane: 2 steps
  Round        ok  1 circle, 0 constraints, free to move 3 ways
  Path         ok  empty
wrote cane.sb
$ sketchbillet_cli run --open cane.sb --save cane.sb sketch.add_line sketch=Path from=0,0 to=0,40
cane: 2 steps
  Round        ok  1 circle, 0 constraints, free to move 3 ways
  Path         ok  1 line, 0 constraints, free to move 4 ways
wrote cane.sb
$ sketchbillet_cli run --open cane.sb --save cane.sb sketch.add_arc sketch=Path center=15,40 radius=15 start=90 end=180
cane: 2 steps
  Round        ok  1 circle, 0 constraints, free to move 3 ways
  Path         ok  1 line, 1 arc, 0 constraints, free to move 9 ways
wrote cane.sb
$ sketchbillet_cli run --open cane.sb --save cane.sb sketch.add_line sketch=Path from=15,55 to=60,55
cane: 2 steps
  Round        ok  1 circle, 0 constraints, free to move 3 ways
  Path         ok  2 lines, 1 arc, 0 constraints, free to move 13 ways
wrote cane.sb
$ sketchbillet_cli run --open cane.sb --save cane.sb feature.add_sweep sketch=Round path=Path name=Cane
cane: 3 steps
  Round        ok  1 circle, 0 constraints, free to move 3 ways
  Path         ok  2 lines, 1 arc, 0 constraints, free to move 13 ways
  Cane         ok  volume 5456.92 mm^3  mass 6.77 g (PLA)
wrote cane.sb
```

Its volume is the circle's area times the path's length: π × 4² × (40 + 7.5π +
45) = 5456.92 mm³.

## Join and cut

Like Extrude and Revolve, a sweep can make a body of its own, **join** onto a
body, or **cut** out of one. A circle swept along the top edge of a block, cut
out, makes a round groove; a handle swept onto a box's lid, joined, makes one
part to print.

## Tips

- **Keep bends wider than the shape.** An arc in the path tighter than the
  shape is wide would fold the solid over itself. SketchBillet says so: make
  the path's arcs bigger, or the shape smaller.
- **Round the path's corners.** A path with a sharp corner makes a sharp,
  pinched joint. An arc between two lines (like the cane's) makes a smooth bend.
- **One path per sketch.** The path's pieces must join end to end into one line:
  no branches, no gaps, no pieces left over. Make extra lines helper lines.
- **Print rods lying down.** A thin swept rod is stronger printed along its
  length than standing up.
- To see how a sweep's faces are named, use `sketchbillet_cli open <file> --faces <step>`:
  each side says which piece of the shape and which piece of the path it came
  from.
