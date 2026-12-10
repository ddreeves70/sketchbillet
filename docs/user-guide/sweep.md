# Sweep

**Sweep** carries a [sketch](sketches.md)'s closed shapes along a **path**
drawn in another sketch, making a solid that bends the way the path does: a
bent rod, a cane, a drawer handle, a pipe, a ring. Draw the shape's cross
section in one sketch, and the line it follows in another. Or leave out the
path, and the shape climbs round a **helix** instead: a
[spring or a coil](#along-a-helix).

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
4. Click **Sweep** on the toolbar, or **Create > Sweep**. It's grey unless one
   or two sketches are picked. With just one, the shape follows a
   [helix](#along-a-helix).

SketchBillet adds `Sweep1`. Pick it to see it in **Properties**:

| Setting | What it does |
| --- | --- |
| **Sketch** | The shape's sketch. |
| **Path** | The path's sketch, or **A helix**. |
| **Axis**, **Pitch**, **Turns**, **Hand** | For a helix: see [Along a helix](#along-a-helix). |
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

## Along a helix

A **helix** is the shape of a spring: it goes round and round a line, the
**axis**, and climbs a little each time. Sweep a circle along one and you get
a coil spring; sweep a triangle and you get the ridge of a screw thread.

![A coil spring of round wire, standing up, six coils tall](images/ref-compression-spring.png)

You don't draw a helix. Sketch just the shape, on a plane that the axis lies
in, beside the axis, and pick only that sketch when you click **Sweep**. The
shape goes round the axis the way [Revolve](revolve.md) turns it, and climbs as
it goes. How far the shape is from the axis sets how wide the coil is.

| Setting | What it does |
| --- | --- |
| **Axis** | The line it coils round: the sketch's **x** or **y** axis, or a helper line you drew in the sketch. Default: the only helper line, if there's one; otherwise the sketch's y axis. |
| **Pitch** | How far it climbs in one turn, in mm: the gap from one coil to the next. Default 10 mm. |
| **Turns** | How many times it goes round. It needn't be whole: 2.5 is two and a half turns. Default 5. |
| **Hand** | **Right** (like most screws: turned clockwise, as seen from the end it climbs to, it goes away from you) or **Left**. Default right. |

A coil spring 17.6 mm across, of wire 1.6 mm thick, 6 coils 5 mm apart: a
circle of radius 0.8 mm, 8 mm out from the y axis of the front plane:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save spring.sb feature.add_sketch plane=xz name=Wire
spring: 1 step
  Wire         ok  empty
wrote spring.sb
$ sketchbillet_cli run --open spring.sb --save spring.sb sketch.add_circle sketch=Wire center=8,0 radius=0.8
spring: 1 step
  Wire         ok  1 circle, 0 constraints, free to move 3 ways
wrote spring.sb
$ sketchbillet_cli run --open spring.sb --save spring.sb feature.add_sweep sketch=Wire pitch=5 turns=6 name=Spring
spring: 2 steps
  Wire         ok  1 circle, 0 constraints, free to move 3 ways
  Spring       ok  volume 606.39 mm^3  mass 0.75 g (PLA)
wrote spring.sb
```

Its volume is the circle's area times how far its middle goes round: π × 0.8²
× 2π × 8 × 6 = 606.39 mm³. The spring is 5 × 6 = 30 mm tall, plus the wire's
1.6 mm.

With `sketchbillet_cli`, give `height` instead of `turns` and it works the turns
out: `pitch=5 height=30` is 6 turns.

### Tips for a helix

- **Keep the coils apart.** The pitch must be more than the shape is tall
  along the axis, or each coil runs into the next. SketchBillet says so: make
  the pitch bigger, or the shape smaller.
- **Keep the shape off the axis.** A shape that touches or crosses the axis
  would go through itself; move it out.
- **Print springs standing up,** with supports off. A plastic spring of PLA is
  stiff and snaps if squeezed flat: use thicker wire and wider coils, or PETG.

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
