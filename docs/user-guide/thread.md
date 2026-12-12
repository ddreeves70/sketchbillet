# Thread

**Thread** cuts a screw thread into a round face: an **outside** thread on a
shaft, like a bolt's, or an **inside** thread in a hole, like a nut's. Printed
threads let parts screw together: a rod and a nut, a knob on a shaft, a lid on
a jar.

![A short rod with a screw thread wound along its whole length](images/ref-m6-threaded-rod.png)

The thread is the usual metric shape unless you pick another: its ridges are
60° triangles with their tips cut flat, the same as a store-bought M6 screw's.
See [Shapes](#shapes) for square and round ones.

## Sizes

Pick a **screw size**: M2, M2.5, M3, M4, M5, M6 or M8, each with its usual
**pitch** (how far it climbs in one turn: 1 mm for M6). Or give it a
**diameter and pitch of its own**, like a jar's lid: 40 mm across, 3 mm a turn.

The round face must be the right size for the thread:

| Thread | Shaft for an outside thread | Hole for an inside thread |
| --- | --- | --- |
| M3 | 3 mm | 2.5 mm |
| M4 | 4 mm | 3.3 mm |
| M5 | 5 mm | 4.2 mm |
| M6 | 6 mm | 5 mm |
| M8 | 8 mm | 6.8 mm |

A hole's size is the **tap drill** size: the diameter less the pitch. It's the
same as a [hole](holes.md)'s **Tap** size, so a tapped hole is ready for a
thread. If the face is the wrong size, SketchBillet says which size it should
be.

## Shapes

| Shape | What it's like | Use it for |
| --- | --- | --- |
| **ISO** (the default) | 60° ridges with flat tips | Screws and nuts that fit store-bought ones |
| **Square** | Ridges and grooves half the pitch wide and deep, with straight sides | Big, strong threads: a vise's screw, a clamp |
| **Round** | Like square, with the groove's bottom and the ridges' edges rounded | Lids and caps: kind to print, and to fingers |

Square and round threads print best with a big pitch, 2 mm or more, so pick
**Its own diameter and pitch** for them. Their holes are the same size as an
ISO thread's: the diameter less the pitch.

A square thread 10 mm across, 2 mm a turn, on a rod 10 mm across:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save vise.sb feature.add_cylinder radius=5 height=10 name=Screw
vise: 1 step
  Screw        ok  volume 785.40 mm^3  mass 0.97 g (PLA)
wrote vise.sb
$ sketchbillet_cli run --open vise.sb --save vise.sb feature.add_thread body=Screw face=2 diameter=10 pitch=2 profile=square fit=0
vise: 2 steps
  Screw        ok  volume 785.40 mm^3
  Thread1      ok  volume 644.03 mm^3  mass 0.80 g (PLA)
wrote vise.sb
```

The groove is 1 mm wide and 1 mm deep, its middle 4.5 mm from the axis, and
it goes round 5 times: it takes 1 × 2π × 4.5 × 5 = 141.37 mm³ out of the rod's
785.40 mm³.

## Fit

Printers make shafts a little fat and holes a little thin, so a printed bolt
won't go in a printed nut. The **fit** (0.2 mm unless you change it) leaves
room: an outside thread is made 0.2 mm smaller all round, an inside one 0.2 mm
bigger. If they're too tight, try 0.3 mm; too loose, 0.1 mm. Set it to 0 for a
thread you'll cut with a tap or a die.

## Where it goes

The thread starts at the end of the face where the body ends (a rod's tip, a
hole's mouth) and runs out past it, so a nut can start. At a **shoulder** (a
bolt's head, a blind hole's bottom), it stops a turn short, so it doesn't cut
into the shoulder. **Length** makes it shorter, measured from where it starts;
0 means the whole face.

## In the desktop app

1. Click **Thread** on the toolbar (**Modify > Thread**), then click the round
   face: a shaft's side or a hole's wall. Or click the face first, then
   **Thread**.
2. SketchBillet adds `Thread1`, an M6 thread. Pick it to change it in
   **Properties**:

| Setting | What it does |
| --- | --- |
| **Body** | The body it's cut into. |
| **Size** | A screw size, or **Its own diameter and pitch**. |
| **Diameter**, **Pitch** | The thread's size, in mm. Typing one makes it a size of its own. |
| **Length** | How long, in mm, from where it starts; 0 for the whole face. |
| **Fit** | Room for printing, in mm. |
| **Hand** | **Right**, like most screws, or **Left**. |
| **Shape** | **ISO**, **Square** or **Round**: see [Shapes](#shapes). |

## Example with sketchbillet_cli

A rod 6 mm across and 10 mm long, with an M6 thread on its side (face 2):

<!-- cli-example -->
```console
$ sketchbillet_cli run --save rod.sb feature.add_cylinder radius=3 height=10 name=Rod
rod: 1 step
  Rod          ok  volume 282.74 mm^3  mass 0.35 g (PLA)
wrote rod.sb
$ sketchbillet_cli run --open rod.sb --save rod.sb feature.add_thread body=Rod face=2 size=M6
rod: 2 steps
  Rod          ok  volume 282.74 mm^3
  Thread1      ok  volume 196.96 mm^3  mass 0.24 g (PLA)
wrote rod.sb
```

The rod is turned down to 5.6 mm by the fit (π × 2.8² × 10 = 246.30 mm³), then
the groove takes 49.35 mm³ out: the [M6 threaded rod](reference-parts.md#m6-threaded-rod)
reference part shows how that's worked out.

An M6 thread on an 8 mm rod is the wrong size:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --save fat.sb feature.add_cylinder radius=4 height=10 name=Rod
fat: 1 step
  Rod          ok  volume 502.65 mm^3  mass 0.62 g (PLA)
wrote fat.sb
$ sketchbillet_cli run --open fat.sb feature.add_thread body=Rod face=2 size=M6
fat: 2 steps
  Rod          ok  volume 502.65 mm^3
  Thread1      failed
    error [kernel.thread.size]: Thread1 (M6): An outside thread 6.00 mm across goes on a shaft 6.00 mm across, but this one is 8.00 mm across. Make the shaft 6.00 mm, or pick the thread that fits.
```

## On a drawing

Drawing every turn of a thread would make a mess of lines, so a
[drawing](drawings.md) shows a thread the way engineers have always drawn
one: the part is drawn as if it had no thread, plus thin lines that stand for
it, and a label like `M6x1` (size 6 mm, pitch 1 mm) beside it.

![A threaded rod on a drawing sheet: thin lines just inside its sides, a three-quarter circle in the top view, and the label M6x1](images/app-drawing-thread.png)

- **From the side,** an outside thread gets a thin line along each side, at
  the bottom of its groove.
- **From the end,** a thread gets a thin circle with a quarter left out: for a
  rod, at the bottom of the groove; for a hole, at the outside of the thread.
- **The label** says the size, then `square` or `round` if it isn't the usual
  shape, then `LH` if it's left-handed: `10x2 square LH`. Each thread's label
  shows once on a sheet.
- A [section view](drawings.md#section-views) cuts the thread as it really is.

The same rod on a sheet, from sketchbillet_cli:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open rod.sb --save rod.sb --projection third drawing.add_sheet paper=letter scale=3:1 date=2026-12-12
rod: 2 steps
  Rod          ok  volume 282.74 mm^3
  Thread1      ok  volume 196.96 mm^3  mass 0.24 g (PLA)
Drawings, third-angle projection: Sheet 1 (3 views)
wrote rod.sb
$ sketchbillet_cli open rod.sb --sheets
rod: 2 steps
  Rod          ok  volume 282.74 mm^3
  Thread1      ok  volume 196.96 mm^3  mass 0.24 g (PLA)
Drawings, third-angle projection:
  Sheet 1: letter landscape, 279.4 x 215.9 mm, scale 3:1
    title block: rod, PLA, drawn by -, class -, teacher -, date 2026-12-12
    Front      front, at 124.45, 105.7 mm (placed by itself), 18 x 30 mm, 4 lines, 0 hidden, 2 thread lines
      size Rod.height:      10.00
    Top        top, from Front, at 124.45, 150.7 mm (placed by itself), 18 x 18 mm, 1 line, 0 hidden, 1 thread line
      size overall.x:       6.00
    Right      right, from Front, at 162.45, 105.7 mm (placed by itself), 18 x 30 mm, 4 lines, 0 hidden, 2 thread lines
      size overall.y:       6.00
```

## Tips

- **Print threads standing up,** the axis upright, so each turn is printed
  smooth. Lying down, the thread's underside needs supports.
- **Bigger prints better.** M6 and up print well on most printers; M3 and
  smaller are fiddly. For small screws, print a plain hole at the
  [Tap](holes.md) size and let the screw cut its own thread.
- **Threads take a moment.** A thread is the hardest shape SketchBillet makes:
  long faces wound round many times. A long one can take a few seconds to
  build.
