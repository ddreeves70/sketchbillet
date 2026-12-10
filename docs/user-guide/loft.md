# Loft

**Loft** makes a solid that blends from one shape to the next: a square on the
ground and a circle above it make a vase that turns from square to round. Draw
each shape in a [sketch](sketches.md) of its own, one above the other, and
loft through them in order. Use it for vases, funnels, nose cones, bottle
necks, lamp shades and adapters from a square pipe to a round one.

![A vase lofted from a square at the bottom, through a narrow circle, to a wider circle at the top](images/loft-vase.png)

Each sketch it goes through is a **section**. You need two or more, in order
from one end to the other. Each section is:

- **one closed shape**, like a rectangle or a circle (helper lines are left
  out); or
- **one shape with a hole in it**, for a **hollow** loft, like a tube or a lamp
  shade. Then every section needs one hole; or
- **just one point**, for a **pointed end**, like a cone's or a pyramid's tip.
  Only the first or last section can be a point.

Put each section on its own plane: a [construction plane](planes.md) moved up
from the ground, say. Two sections in a row can't be in the same plane.

SketchBillet matches each shape's corners to the nearest corners of the next,
so the sides go straight up instead of twisting. A square to a circle works:
each side of the square blends into a quarter of the circle.

All the sketches stay in the design as their own steps. Change one, or move its
plane, and the loft rebuilds to match.

## Smooth or straight sides

- **Smooth** (the default) curves through every section, like a vase's
  outline. With only two sections, it's the same as straight.
- **Straight** goes in a straight line from each section to the next. A
  straight loft from a big square to a small one is a **frustum** (a pyramid
  with its top cut off). Straight sides are easier to print and to measure.

## In the desktop app

1. Sketch the first shape (a square on the ground, say) and finish the sketch.
2. Make a [construction plane](planes.md) above it (**Model > Sketch > Plane**,
   moved up 60 mm), sketch the next shape on it, and finish. Do the same for
   any more shapes.
3. In the feature tree, pick the first sketch, then **Ctrl-click** each of the
   others **in order**.
4. Click **Loft** on the toolbar, or **Create > Loft**. It's grey unless two or
   more sketches are picked.

SketchBillet adds `Loft1`. Pick it to see it in **Properties**:

| Setting | What it does |
| --- | --- |
| **Sketches** | The sketches it goes through, in order. To change them, delete the loft and pick them again. |
| **Sides** | **Smooth** or **Straight**. |
| **Operation** | **New body**, **Join** (added to a body) or **Cut** (taken out of a body). It works like [Extrude's](extrude.md#join-and-cut). |
| **Body** | For Join or Cut: which body. |

## Example with sketchbillet_cli

A frustum: a 20 mm square on the ground, and a 10 mm square on a plane 30 mm
up, lofted with straight sides:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save frustum.sb feature.add_sketch plane=xy name=Bottom
frustum: 1 step
  Bottom       ok  empty
wrote frustum.sb
$ sketchbillet_cli run --open frustum.sb --save frustum.sb sketch.add_rectangle sketch=Bottom from=-10,-10 to=10,10
frustum: 1 step
  Bottom       ok  4 lines, 8 constraints, free to move 4 ways
wrote frustum.sb
$ sketchbillet_cli run --open frustum.sb --save frustum.sb feature.add_plane offset=30 name=Up
frustum: 2 steps
  Bottom       ok  4 lines, 8 constraints, free to move 4 ways
  Up           ok  plane through 0.00,0.00,30.00 mm, facing 0.00,0.00,1.00
wrote frustum.sb
$ sketchbillet_cli run --open frustum.sb --save frustum.sb feature.add_sketch on=Up name=Top
frustum: 3 steps
  Bottom       ok  4 lines, 8 constraints, free to move 4 ways
  Up           ok  plane through 0.00,0.00,30.00 mm, facing 0.00,0.00,1.00
  Top          ok  empty
wrote frustum.sb
$ sketchbillet_cli run --open frustum.sb --save frustum.sb sketch.add_rectangle sketch=Top from=-5,-5 to=5,5
frustum: 3 steps
  Bottom       ok  4 lines, 8 constraints, free to move 4 ways
  Up           ok  plane through 0.00,0.00,30.00 mm, facing 0.00,0.00,1.00
  Top          ok  4 lines, 8 constraints, free to move 4 ways
wrote frustum.sb
$ sketchbillet_cli run --open frustum.sb --save frustum.sb feature.add_loft sections=Bottom,Top sides=straight name=Frustum
frustum: 4 steps
  Bottom       ok  4 lines, 8 constraints, free to move 4 ways
  Up           ok  plane through 0.00,0.00,30.00 mm, facing 0.00,0.00,1.00
  Top          ok  4 lines, 8 constraints, free to move 4 ways
  Frustum      ok  volume 7000.00 mm^3  mass 8.68 g (PLA)
wrote frustum.sb
```

Its volume is the height over 3, times the two squares' areas plus the square
root of their areas multiplied: 30 ÷ 3 × (400 + 100 + √(400 × 100)) = 10 ×
700 = 7000 mm³.

## Hollow lofts

Give every section one hole, and the loft is hollow all the way through: a
tube that changes shape. Draw a smaller shape inside each section's shape,
like a circle inside a circle. The [lamp shade](reference-parts.md#lamp-shade)
reference part is one.

The holes don't have to be the same shape as the outsides, but each section
needs exactly one, and the hole's walls must not cross the outside's.

## Pointed ends

For a cone, a pyramid or a nose cone, make the first or last section a sketch
with just one point in it, where the tip goes. A square and a point 30 mm
above its middle make a pyramid.

## Join and cut

Like Extrude, a loft can make a body of its own, **join** onto a body, or
**cut** out of one. Cut a loft from a body to make a tapered pocket, like a
funnel's inside or a mold for a tapered part.

## Tips

- **Pick the sketches in order,** from one end to the other. Out of order, the
  loft would turn back through itself, so SketchBillet says they aren't in
  order.
- **One shape per sketch.** If a sketch has two shapes, make the extra lines
  helper lines, or move them to a sketch of their own.
- **Keep shapes turned the same way.** A square turned 45° from the one below
  twists the sides. Draw them lined up, unless you want a twist.
- **Smooth needs three or more.** With two sections, smooth and straight are the
  same; add a section in the middle to make the sides curve.
- To see how a loft's faces are named, use `sketchbillet_cli open <file> --faces <step>`:
  each side says which line or curve of which sketch it starts from.
