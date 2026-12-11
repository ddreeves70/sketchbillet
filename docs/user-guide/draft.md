# Draft

**Draft** tilts faces of a body by a small angle, so a part slides out of a
mold, or a mold lets go of what's cast in it. A box's sides slope in toward its
top; a pocket's walls lean out, so the pocket is wider at its top than at its
floor. Molds, ice trays, cookie cutters, cast and injection-molded parts all
need draft: with straight walls, they stick.

![A rectangular block with two rectangular cups in its top, their walls sloping outward](images/ref-ice-tray-mold.png)

Three things decide how the faces tilt:

- **The angle:** how far each face tilts, from 0.5° to 45°. 1° to 3° is usual.
- **The pull:** which way the part comes out of its mold. Up (+z) unless you
  say otherwise. Each face tilts so that it can slide out that way: an outside
  face leans in, a pocket's wall leans out.
- **The neutral face:** where the tilted faces keep their place, like a tray's
  bottom. Everything else moves in or out from there. By default it's the flat
  face facing most against the pull: for a box pulled up, its bottom.

A drafted face keeps its name: it's the same face, tilted. So a fillet or a
hole on it later stays where it was.

## In the desktop app

1. Click **Draft** on the toolbar (**Modify > Draft**), then click the faces
   to tilt in the viewer: the sides, not the top or bottom. Or click the faces
   first, then **Draft**.
2. SketchBillet adds `Draft1`, tilting them 3°. Pick it to see it in
   **Properties**:

| Setting | What it does |
| --- | --- |
| **Body** | The body it changes. |
| **Faces** | How many faces it tilts. To change them, delete the step and add it again with the faces picked. |
| **Angle** | How far each face tilts, in degrees. |
| **Pull** | Which way the part comes out: away from the neutral face (or up, if none is picked), or along an axis. |
| **Neutral face** | The face the others keep their place at. |

## Example with sketchbillet_cli

A 40 × 40 × 20 mm box with its four sides tilted 3°. First, the faces'
numbers:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save mold.sb feature.add_box size=40,40,20 name=Mold
mold: 1 step
  Mold         ok  volume 32000.00 mm^3  mass 39.68 g (PLA)
wrote mold.sb
$ sketchbillet_cli open mold.sb --faces Mold
mold: 1 step
  Mold         ok  volume 32000.00 mm^3  mass 39.68 g (PLA)
faces of Mold: 6
   1  flat       1600.00 mm^2  at 20.00,20.00,0.00  bottom of Mold
   2  flat        800.00 mm^2  at 20.00,0.00,10.00  front side of Mold
   3  flat        800.00 mm^2  at 0.00,20.00,10.00  left side of Mold
   4  flat        800.00 mm^2  at 40.00,20.00,10.00  right side of Mold
   5  flat        800.00 mm^2  at 20.00,40.00,10.00  back side of Mold
   6  flat       1600.00 mm^2  at 20.00,20.00,20.00  top of Mold
$ sketchbillet_cli run --open mold.sb --save mold.sb feature.add_draft body=Mold faces=2,3,4,5 angle=3
mold: 2 steps
  Mold         ok  volume 32000.00 mm^3
  Draft1       ok  volume 30352.25 mm^3  mass 37.64 g (PLA)
wrote mold.sb
```

The bottom stays 40 mm square, and each side leans in 20 × tan 3° = 1.05 mm by
the top, so the top is 37.90 mm across. That's a frustum: 20 ÷ 3 × (40² +
37.90² + 40 × 37.90) = 30352.25 mm³.

## Tips

- **Pick only the sides.** A face that faces straight along the pull, like
  the top, has nowhere to tilt: SketchBillet says so.
- **Mold a pocket** by drafting its walls about its floor: pick the floor as
  the neutral face, so the floor keeps its size and the opening gets bigger.
- **Draft before fillets.** Round the edges after tilting the faces: tilting
  a face next to a rounded edge can fail.
- **Bigger is easier.** If a part still sticks, 5° lets go more easily than
  1°. Textured surfaces need more than smooth ones.
