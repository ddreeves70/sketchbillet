# Tutorial 12: Drawings of the toy car

<!-- cli-after: 10-toy-car.md -->

You'll make the drawings someone needs to build your toy car from
[Tutorial 10](10-toy-car.md): one sheet of the whole car, pulled apart, with a
**parts list** and **balloons** saying which part is which, and a sheet for each
part with its **sizes**. The wheel's sheet gets a **section view** that shows
its hole cut open. Then you'll save them all as one PDF and print it.

![The toy car's drawing: the car pulled apart, with balloons 1 to 3 and the parts list](images/car-drawing.png)

**You'll learn:** exploded views on a drawing, drawing sheets for an assembly
and for each of its parts, reading a drawing's sizes, section views, title
blocks, and printing a drawing at the right size. **Time:** about 20 minutes.

**Before you start:** do [Tutorial 10](10-toy-car.md) first, and work in the
same folder: you need its `Car.sb`, `Body.sb`, `Axle.sb` and `Wheel.sb`.

## The plan

1. **Pull the car apart** in an exploded view, so every part can be seen.
2. **A sheet of the car:** its front, top and side, and the car pulled apart,
   with balloons and a parts list.
3. **A sheet for each part,** with every size it needs.
4. **A section** through the wheel's hole.
5. **The title blocks:** your name and class.
6. **Save the drawings as a PDF and print them.**

## Step 1: Pull the car apart

An **exploded view** moves parts out of the way, so you can see each one. Move
the wheels on the left side 20 mm to the left (−y), and the ones on the right
20 mm to the right (+y):

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Car.sb --save Car.sb explode.add name=Apart
...
Exploded views:
  Apart: 0 steps
...
wrote Car.sb
$ sketchbillet_cli run --open Car.sb --save Car.sb explode.add_step view=Apart "components=Wheel 1, Wheel 3" direction=0,-1,0 distance=20
...
Exploded views:
  Apart: 1 step
    1. Wheel 1, Wheel 3: 20 mm along 0, -1, 0
...
wrote Car.sb
$ sketchbillet_cli run --open Car.sb --save Car.sb explode.add_step view=Apart "components=Wheel 2, Wheel 4" direction=0,1,0 distance=20
...
Exploded views:
  Apart: 2 steps
    1. Wheel 1, Wheel 3: 20 mm along 0, -1, 0
    2. Wheel 2, Wheel 4: 20 mm along 0, 1, 0
...
wrote Car.sb
```

The car itself doesn't change: an exploded view only moves the parts when it's
shown.

## Step 2: A sheet of the whole car

Add a drawing sheet to the car. `projection=third` puts the top view above
the front and the right side to its right, as in the US; `paper=letter` is
the paper it's printed on:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Car.sb --save Car.sb drawing.add_sheet projection=third paper=letter date=2026-12-10
...
Drawings, third-angle projection: Sheet 1 (4 views)
wrote Car.sb
$ sketchbillet_cli open Car.sb --sheets
...
Drawings, third-angle projection:
  Sheet 1: letter landscape, 279.4 x 215.9 mm, scale 1:2 (picked by itself)
    title block: Car, -, drawn by -, class -, teacher -, date 2026-12-10
    Front      front, at 61.5, 114.95 mm (placed by itself), 40 x 12 mm, 12 lines, 6 hidden
    Top        top, from Front, at 61.5, 154.45 mm (placed by itself), 40 x 27 mm, 28 lines, 16 hidden
    Right      right, from Front, at 115, 114.95 mm (placed by itself), 27 x 12 mm, 16 lines, 8 hidden
    Iso        iso, exploded (Apart), at 193.2, 140.45 mm (placed by itself), 59.4 x 40.35 mm, 45 lines
      balloon 1: Body (Body 1)
      balloon 2: Axle (Axle 1)
      balloon 3: Wheel (Wheel 1)
    parts list: 1 Body x1, 2 Axle x2, 3 Wheel x4
```

Read what you got:

- **Front, Top and Right** show the car put together, at **1:2**: half its real
  size, so it fits. SketchBillet picked the biggest scale that fits by itself.
- **Iso** is a picture of the car from above and to one side. A new sheet of
  an assembly shows it **pulled apart** in its first exploded view, `Apart`.
- **Balloons:** circles round the iso view, each with an **item number** and a
  line pointing at a part: 1 is the body, 2 an axle, 3 a wheel.
- **The parts list** on the title block says what each number is, how many
  there are, what they're made of, and how much one weighs.

## Step 3: A sheet for each part

To make a part, you need its sizes. Add a sheet for each of the car's parts:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Car.sb --save Car.sb drawing.add_part_sheets paper=letter date=2026-12-10
...
Drawings, third-angle projection: Sheet 1 (4 views), Body (3 views), Axle (3 views), Wheel (3 views)
wrote Car.sb
$ sketchbillet_cli open Car.sb --sheets
...
  Body: the part Body, letter landscape, 279.4 x 215.9 mm, scale 1:1 (picked by itself)
    title block: Body, PLA, drawn by -, class -, teacher -, date 2026-12-10
    Front      front, at 107.81, 93.35 mm (placed by itself), 80 x 10 mm, 6 lines, 0 hidden
      size Chassis.size_x:  80.00
      size FrontHole.radius: dia 3.50
      size BackHole.radius: dia 3.50
    Top        top, from Front, at 107.81, 149.55 mm (placed by itself), 80 x 40 mm, 4 lines, 4 hidden
      size Chassis.size_y:  40.00
    Right      right, from Front, at 194.09, 93.35 mm (placed by itself), 40 x 10 mm, 4 lines, 2 hidden
      size Chassis.size_z:  10.00
  Axle: the part Axle, letter landscape, 279.4 x 215.9 mm, scale 1:1 (picked by itself)
    title block: Axle, PLA, drawn by -, class -, teacher -, date 2026-12-10
    Front      front, at 123.81, 112.45 mm (placed by itself), 3 x 54 mm, 4 lines, 0 hidden
      size Axle.height:     54.00
    Top        top, from Front, at 123.81, 161.95 mm (placed by itself), 3 x 3 mm, 1 line, 0 hidden
      size Axle.radius:     dia 3.00
    Right      right, from Front, at 163.09, 112.45 mm (placed by itself), 3 x 54 mm, 4 lines, 0 hidden
  Wheel: the part Wheel, letter landscape, 279.4 x 215.9 mm, scale 2:1 (picked by itself)
    title block: Wheel, PLA, drawn by -, class -, teacher -, date 2026-12-10
    Front      front, at 104.34, 89.95 mm (placed by itself), 48 x 12 mm, 4 lines, 2 hidden
      size Tire.height:     6.00
    Top        top, from Front, at 104.34, 140.95 mm (placed by itself), 48 x 48 mm, 2 lines, 0 hidden
      size Tire.radius:     dia 24.00
      size AxleHole.radius: dia 3.00
    Right      right, from Front, at 191.33, 89.95 mm (placed by itself), 48 x 12 mm, 4 lines, 2 hidden
```

Each part's sheet draws it by itself, with the sizes from its own steps,
added by themselves:

- **Body:** 80 × 40 × 10 mm, with two holes 3.5 mm across (`dia 3.50`).
- **Axle:** 54 mm long and 3 mm across.
- **Wheel:** 24 mm across and 6 mm thick, with a 3 mm hole. It's drawn at
  **2:1**, twice its real size, because it's small.

All four sheets are numbered together (**Sheet 1 of 4** to **Sheet 4 of 4**),
so they print as one set.

## Step 4: Cut the wheel open

The wheel's front view shows its hole only as dashed lines. A **section view**
shows it cut in half, so you can see the hole: the cut faces are **hatched**
(striped), and the hole is the gap between them.

The wheel's Right view looks just like its front, so put the section in its
place. Delete it, then cut across the front view, looking from the right:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Car.sb --save Car.sb drawing.delete_view sheet=Wheel view=Right
...
Drawings, third-angle projection: Sheet 1 (4 views), Body (3 views), Axle (3 views), Wheel (2 views)
wrote Car.sb
$ sketchbillet_cli run --open Car.sb --save Car.sb drawing.add_section sheet=Wheel from=Front side=right
...
Drawings, third-angle projection: Sheet 1 (4 views), Body (3 views), Axle (3 views), Wheel (3 views)
wrote Car.sb
$ sketchbillet_cli open Car.sb --sheets
...
  Wheel: the part Wheel, letter landscape, 279.4 x 215.9 mm, scale 2:1 (picked by itself)
    title block: Wheel, PLA, drawn by -, class -, teacher -, date 2026-12-10
    Front      front, at 104.34, 89.95 mm (placed by itself), 48 x 12 mm, 4 lines, 2 hidden
      size Tire.height:     6.00
    Top        top, from Front, at 104.34, 140.95 mm (placed by itself), 48 x 48 mm, 2 lines, 0 hidden
      size Tire.radius:     dia 24.00
      size AxleHole.radius: dia 3.00
    Section A-A right, from Front, cut through the middle, 31 hatch lines, at 191.33, 89.95 mm (placed by itself), 48 x 12 mm, 10 lines
```

The cut goes through the middle of the wheel, so it goes through the hole. On
the front view, a line with arrows and the letter **A** shows where it cuts and
which way it looks.

![The wheel's sheet: its top view with its two diameters, its front view with the cut line A-A, and Section A-A, hatched, with the hole in the middle](images/car-drawing-wheel.png)

## Step 5: Fill in the title blocks

Each sheet's title block says what it is and who drew it. Put your name and
class on the car's sheet:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Car.sb --save Car.sb drawing.set_title "drawn_by=Sam Lee" "class=Engineering 1, period 3" "teacher=Ms. Ortiz"
...
Drawings, third-angle projection: Sheet 1 (4 views), Body (3 views), Axle (3 views), Wheel (3 views)
wrote Car.sb
$ sketchbillet_cli open Car.sb --sheets
...
  Sheet 1: letter landscape, 279.4 x 215.9 mm, scale 1:2 (picked by itself)
    title block: Car, -, drawn by Sam Lee, class Engineering 1, period 3, teacher Ms. Ortiz, date 2026-12-10
...
```

The `-` after the title is the material: a car is made of more than one, so
it's left empty. Do the same on the other sheets, with `sheet=Body`,
`sheet=Axle` and `sheet=Wheel`; their title and material come from the part by
themselves.

## Step 6: Save as a PDF and print

Save every sheet as one PDF, a page each:

<!-- cli-example -->
```console
$ sketchbillet_cli open Car.sb --export car-drawings.pdf
...
wrote car-drawings.pdf: Sheet 1 at 1:2, Body at 1:1, Axle at 1:1, Wheel at 2:1
```

Open `car-drawings.pdf` and print it on letter paper. In the print window:

- **Print at 100%** ("Actual size"). If the printer shrinks it to fit, the
  sizes on paper are wrong.
- **Check it with a ruler:** on the Body sheet (1:1) the body is **80 mm** long
  on paper. On the Wheel sheet (2:1) the wheel is **48 mm** across: twice
  24 mm.

In the desktop app, open the **Drawing** tab and click **Print** (Ctrl+P), or
**Export PDF**.

## What you learned

- A **drawing** is made of **sheets**. Each has views, sizes and a title block,
  and they're numbered as a set.
- An **exploded view** on an assembly's sheet shows every part. **Balloons**
  number them, and the **parts list** says what each number is.
- **Add Sheets for Parts** (`drawing.add_part_sheets`) gives each part a sheet
  with its sizes.
- A **section view** cuts a part open, so holes and walls inside can be seen.
- The **scale** says how big the drawing is: 1:2 is half size, 2:1 twice. Print
  at 100%, and check with a ruler.

**Next:** the [Drawings page](../user-guide/drawings.md) of the user's guide
has everything drawings can do: moving views and sizes, picking sizes of your
own, center marks, and DXF files for laser cutters.
