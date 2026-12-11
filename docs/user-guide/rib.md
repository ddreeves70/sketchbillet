# Rib

A **rib** is a thin wall that makes a part stiffer: the triangle in the
corner of a shelf bracket, the wall across the inside of a box, the fin under
a long arm. You draw just one line where the rib's edge goes, and SketchBillet
grows a wall from the line until it meets the body, and joins it on.

![An L-shaped angle bracket with a thin triangular rib in its inside corner](images/ref-ribbed-angle-bracket.png)

The line is a [sketch](sketches.md)'s lines, arcs and splines, joined end to
end, with **each end touching the body**. Draw the sketch on a plane that cuts
through the body where the rib goes: for a bracket's middle, a
[construction plane](planes.md) moved in from the front.

The wall grows from the line in the sketch's plane, **toward the body**: the
side of the line where there's an empty space between the line and the body
for it to fill. It's centered on the sketch's plane, 4 mm thick unless you say
otherwise.

## In the desktop app

1. Make the body first, like an L bracket.
2. Make a construction plane through the middle of where the rib goes
   (**Model > Sketch > Plane**), and sketch on it.
3. Draw one line from one face of the body to another, across the corner.
   Finish the sketch.
4. Pick the sketch in the feature tree and click **Rib** on the toolbar, or
   **Create > Rib**. To put it on a body other than the last one, Ctrl-click
   that body too.

SketchBillet adds `Rib1`. Pick it to see it in **Properties**:

| Setting | What it does |
| --- | --- |
| **Sketch** | The sketch with the line. |
| **Body** | The body the rib goes on. |
| **Thickness** | How thick the wall is, in mm. |
| **Side** | **Centered on the sketch** (the default), or all **out of the front** or **out of the back** of the sketch's plane, like an [extrude's](extrude.md). |
| **Grows** | **Toward the body** (the default); **left** or **right** of the line, as it goes from where it starts, seen from the sketch's front; or **both ways**, to fill both sides, like a wall across a frame. |

## Example with sketchbillet_cli

An L bracket 20 mm deep: a base 40 × 5 mm and an upright 5 mm thick and
40 mm tall. A plane through its middle, 10 mm in from the front, and a line from
the upright 35 mm up to the base 35 mm along:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save bracket.sb feature.add_box size=40,20,5 name=Base
bracket: 1 step
  Base         ok  volume 4000.00 mm^3  mass 4.96 g (PLA)
wrote bracket.sb
$ sketchbillet_cli run --open bracket.sb --save bracket.sb feature.add_box size=5,20,40 name=Upright
bracket: 2 steps
  Base         ok  volume 4000.00 mm^3  mass 4.96 g (PLA)
  Upright      ok  volume 4000.00 mm^3  mass 4.96 g (PLA)
wrote bracket.sb
$ sketchbillet_cli run --open bracket.sb --save bracket.sb feature.add_boolean operation=union a=Base b=Upright name=Bracket
bracket: 3 steps
  Base         ok  volume 4000.00 mm^3
  Upright      ok  volume 4000.00 mm^3
  Bracket      ok  volume 7500.00 mm^3  mass 9.30 g (PLA)
wrote bracket.sb
$ sketchbillet_cli run --open bracket.sb --save bracket.sb feature.add_plane plane=xz offset=-10 name=Middle
bracket: 4 steps
  Base         ok  volume 4000.00 mm^3
  Upright      ok  volume 4000.00 mm^3
  Bracket      ok  volume 7500.00 mm^3  mass 9.30 g (PLA)
  Middle       ok  plane through 0.00,10.00,0.00 mm, facing 0.00,-1.00,0.00
wrote bracket.sb
$ sketchbillet_cli run --open bracket.sb --save bracket.sb feature.add_sketch on=Middle name=RibLine
bracket: 5 steps
  Base         ok  volume 4000.00 mm^3
  Upright      ok  volume 4000.00 mm^3
  Bracket      ok  volume 7500.00 mm^3  mass 9.30 g (PLA)
  Middle       ok  plane through 0.00,10.00,0.00 mm, facing 0.00,-1.00,0.00
  RibLine      ok  empty
wrote bracket.sb
$ sketchbillet_cli run --open bracket.sb --save bracket.sb sketch.add_line sketch=RibLine from=5,35 to=35,5
bracket: 5 steps
  Base         ok  volume 4000.00 mm^3
  Upright      ok  volume 4000.00 mm^3
  Bracket      ok  volume 7500.00 mm^3  mass 9.30 g (PLA)
  Middle       ok  plane through 0.00,10.00,0.00 mm, facing 0.00,-1.00,0.00
  RibLine      ok  1 line, 0 constraints, free to move 4 ways
wrote bracket.sb
$ sketchbillet_cli run --open bracket.sb --save bracket.sb feature.add_rib sketch=RibLine name=Rib1
bracket: 6 steps
  Base         ok  volume 4000.00 mm^3
  Upright      ok  volume 4000.00 mm^3
  Bracket      ok  volume 7500.00 mm^3
  Middle       ok  plane through 0.00,10.00,0.00 mm, facing 0.00,-1.00,0.00
  RibLine      ok  1 line, 0 constraints, free to move 4 ways
  Rib1         ok  volume 9300.00 mm^3  mass 11.53 g (PLA)
wrote bracket.sb
```

The rib is a right triangle with sides of 30 mm, so it adds 30 × 30 ÷ 2 ×
4 = 1800 mm³ to the bracket's 7500 mm³.

## Tips

- **Touch the body at both ends.** If an end stops short, SketchBillet says how
  far away it is: move that end onto the body. Ends a little inside the body
  are fine.
- **Ribs about as thick as the walls,** or a little thinner, print well. Much
  thicker and they shrink and pull the part out of shape as they cool.
- **Round the rib's top edges** with a [fillet](fillet-chamfer.md) so it's
  comfortable to hold and doesn't snap. The fillet stays on those edges when
  you change the rib's thickness.
- **Grows both ways** fills both sides of the line: use it for a wall across
  a frame, where the line has the body on both sides.
