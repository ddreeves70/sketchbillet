# Drawings

A **drawing** shows a part flat on paper, from the front, the top and the side,
so someone can make it, check it, or grade it. SketchBillet draws it from your
model, so it always matches: change the part and the drawing changes too. Print
it, or export it as a PDF for your teacher or a DXF for another CAD program.

A design's drawing sheets are saved inside its own `.sb` file, with the model.
To learn by doing, [Tutorial 12](../tutorials/12-car-drawings.md) draws the toy
car, its parts and a section, and prints them.

![A bracket's drawing sheet in the desktop app: the side column with the sheet's views and its title block, and the sheet with its front, top, right side and iso views](images/app-drawing.png)

## Make a drawing sheet

In the desktop app, pick **Model > Make > New drawing sheet**. The **Drawing**
tab, next to the 3D view, opens with a new sheet on it:

- the **front**, **top** and **side** views of your part, lined up;
- the part's **sizes**, the numbers you typed (see below);
- a **title block** in the bottom right corner: the part's name, its material,
  the scale, who drew it, the date, and the sheet's number;
- a border round the edge.

SketchBillet picks the **scale** by itself: the biggest of 5:1, 2:1, 1:1, 1:2,
1:5, 1:10 and so on that fits the views on the paper. 2:1 means the views are
twice as big as the real part; 1:2, half. The sizes you'll write on the drawing
are always the real ones.

Each sheet has a tab along the bottom of the Drawing tab: **Sheet 1**, **Sheet 2**.
Click **+** to add another. While a sheet is showing, the toolbar shows the
**Drawing** tab; click **Viewer** to go back to the 3D view and your model. To
come back to your sheets, click **Drawing**, or pick **Model > Make > Show
drawing sheets**.

## The side column

On the left of the Drawing tab, a list shows each sheet with its views. Click a
sheet or a view to pick it (clicking a view on the sheet picks it too), and
change it underneath:

- **A sheet:** its name, its **paper** (Letter, A4, Tabloid or A3), whether
  it's taller than wide, its **scale** (picked by itself, or one you choose),
  and the **projection** (see below).
- **The title block:** the part's title, its material, who drew it, the class,
  the teacher and the date. A line you leave empty shows in gray what's
  filled in by itself: the title is the design's name, the material its body's.
  Type your **name**, **class** and **teacher** once: your next sheets start
  with them.
- **A sheet's sizes:** whether they show parameter names and center marks,
  and how many you removed, to bring back.
- **A view:** its name, its scale (a view made from another has that one's),
  whether it shows **hidden lines** and **smooth edges**, and **Place by
  itself** to put a view you moved back where it goes.

With `sketchbillet_cli`, use [`drawing.add_sheet`](../cli/commands.md#drawingadd_sheet),
and list the sheets with [`open --sheets`](../cli/open.md#drawing-sheets).

## Sizes

A new sheet adds your part's sizes by itself. They're the numbers you typed
when you made it, so the drawing says what you meant:

- a **box**'s width, depth and height, and a **cylinder**'s diameter and height;
- an **extrude**'s distance;
- each **dimension in a sketch**: its distances, lengths, diameters and radii;
- a **hole**'s diameter, and how deep it is: `Ø3.40 through`, or
  `Ø3.30, 5.00 deep`. `2× Ø3.40` means there are 2 holes that size;
- a **fillet**'s radius, like `4× R3.00` for 4 rounded corners 3 mm round;
- a **shell**'s wall thickness.

Each size goes on one view, the one where it's seen **true size**: a width
on the front or the top, where it runs straight across the paper, a hole's
diameter where you see the hole as a circle. Then, if no size says how wide,
deep or tall the whole part is, an **overall size** says it, so a part you
imported from another program gets its sizes too.

Sizes go outside the view, the smallest nearest, so their lines don't cross,
and a note in the bottom left corner says their unit: **Sizes are in mm.**
They're written with 2 decimals, in your design's unit (see
[Units](README.md#units)). Each hole or round post seen end-on gets a **center
mark**, a thin cross on its center, and seen from the side, a **center line**
along its middle: thin, with long and short dashes, a little past its ends.

Sizes follow your model: change a number, and the drawing shows the new one.
They're **measured**: changing the part changes them, but you change the part
with its steps, not on the drawing.

### Move, remove and change sizes

- **Click a size** to pick it (it turns blue), and **drag** it: a length moves
  nearer to or further from its view, a hole's leader moves where it bends.
- **Delete** (or the Delete key) takes the picked size off. It stays off when
  the part changes.
- **Double-click a size** to change its number: the step it comes from is
  picked, and the 3D view and Properties show, with its numbers to change (for
  a sketch's size, click **Edit sketch**). The drawing follows.
- **Arrange Sizes** on the Drawing tab lays the sizes out again by themselves.
  Sizes you removed come back with **Bring them back** in the side column,
  when the sheet is picked.
- **Parameter names** in the side column shows a size's parameter too, like
  `width = 80.00`, when its number is a [parameter](parameters.md).
- **Center marks** in the side column turns the center marks and center lines
  off or on.

### Add sizes of your own

The sizes added by themselves are your steps' numbers. Sometimes a drawing
needs one the steps don't say, like how far apart two holes are when each was
made by its own step. Then add a size of your own, on the edges it measures:

- **Horizontal** or **vertical**: a length across or up the paper, along one
  edge, or between two. A hole's edge counts from its center, so picking two
  holes gives the distance between their centers.
- **Aligned**: a length along a slanted line, like straight from one hole's
  center to another's (40 mm across and 15 mm up is 42.72 mm).
- **Diameter** or **radius** of a hole or a round edge, on a view that looks
  straight along it.
- **Angle** between two straight edges, like 30°.

For example, a plate with two holes, at 20, 15 mm and 60, 30 mm from its
corner: a horizontal size between the holes says 40.00, a vertical one 15.00.

Your sizes **follow the part**: make the plate wider, and a size across it
shows the new width. If you delete what a size measures (a hole), the size
turns **red**, where the hole was, and the drawing warns you: remove it, or add
it again on the edges that are there now. A size can only be measured where it
shows its true size, so an aligned size or an angle must lie flat to its view;
if it doesn't, the drawing says so and leaves it off.

To add one:

1. Click **Size** on the Drawing tab.
2. Click one or two lines on a view: they turn blue. Click a line again to
   let go of it; a line on another view starts again there.
3. Move the mouse to where the size goes: a label next to it says what it
   will measure. Then click.

![The Size tool on, with a size across and one along the slant between two holes](images/app-size-tool.png)

What it measures comes from the lines you clicked, and where you put it:

- one **circle** gives its diameter, one **arc** its radius;
- two straight lines that meet at a corner give the **angle** between them;
- anything else is a **length**: put it above or below what it measures for
  a horizontal size, to the left or right for a vertical one, or off to a
  corner for one along the slant.

The tool stays on for the next size. **Esc** lets go of the lines you
clicked; press it again to stop. Each size you add is one step, so
**Ctrl+Z** takes it back. If the lines can't make that size on the view (a
slanted edge seen at a slant, say), it isn't added, and a message says why.
Sizes go on views that look straight at the part, not on an Iso view.

They move, like the others, by dragging them, and Delete deletes them. With
`sketchbillet_cli`, add them with
[`drawing.add_size`](../cli/commands.md#drawingadd_size).

Each change can be undone with **Ctrl+Z**. With `sketchbillet_cli`, list the
sizes by name with [`open --sheets`](../cli/open.md#drawing-sheets), and
change them with [`drawing.remove_size`](../cli/commands.md#drawingremove_size),
[`drawing.move_size`](../cli/commands.md#drawingmove_size) and
[`drawing.arrange_sizes`](../cli/commands.md#drawingarrange_sizes).

## Where the views go

Drawings are laid out one of two ways, and which one depends on where you are:

- **Third-angle** (the US, Canada, Japan and Australia): the top view goes
  **above** the front, and the right side view to its **right**.
- **First-angle** (most other countries): the top view goes **below** the
  front, and the **left** side view to its right.

A new design's first sheet uses your computer's country, and the title block
says which, with the projection symbol (a cone's side and end) next to it. Your
teacher may want the other one: change it with
[`drawing.set_projection`](../cli/commands.md#drawingset_projection).

## Move and add views

- **Drag a view** to move it. The views made from it come along, and a view made
  from another stays lined up with it: the top view only slides up and down.
- **Scroll** to zoom in and out, **drag the paper** to move around, and
  **double-click** the paper to see the whole sheet again.
- **Views > Base view** on the Drawing tab adds a view from any side.
  **Iso View** adds one from a corner, to show the part's shape.
- Click a view to pick it, then **Views > Projected view** adds a view lined up
  with it, from a side next to it.
- **Delete View** (or the Delete key) takes the picked view off, with the views
  made from it.

Every change can be undone with **Ctrl+Z**.

## Print and export

- **Print** on the Drawing tab (Ctrl+P), or **File > Print drawing**, prints
  every sheet, a page each, on paper of its size. Pick the printer and the
  paper in the print window; print at 100%.
- **PDF** on the Drawing tab (or **File > Export**, with a name ending in
  `.pdf`) saves every sheet as a page of its real size. Print it at **100%**
  ("actual size"), not "fit to page", and the part measures true on the paper.
- **Export > Export DXF** saves the sheet that's showing as a DXF, for other
  CAD programs.
- For a **laser cutter** or a CNC router, export just one view by itself at
  1:1, with no border: see [Export a drawing](../cli/open.md#export-a-drawing).

## Threads

A [thread](thread.md) is drawn the usual way, not turn by turn: thin lines
along an outside thread's sides, a thin three-quarter circle seen from the end,
and its size, like `M6x1`, beside it. See [Thread on a drawing](thread.md#on-a-drawing).

## Section views

A **section view** shows the inside of a part: it's cut through, like a loaf
of bread, and you look at the cut. The faces the cut made are **hatched**
with thin slanted lines, so you can tell solid from empty: how thick a wall
is, how deep a pocket goes, what a hole looks like along its length.

The view you cut across shows the **cutting line**: long and short dashes,
thick at the ends, with an arrow at each end pointing the way you look, and a
letter, like **A**. The section is called **Section A-A**, so the reader can
match the two.

![A bracket's front view with cutting line A-A through its hole, and Section A-A, hatched, beside it](images/app-drawing-section.png)

To add one:

1. Click **Section** on the Drawing tab.
2. **Drag across a view** where you want to cut it. Drag sideways for a cut
   across the paper, up or down for one up it. The cutting line snaps to a
   hole's center when you're near one, and shows a dot when it does.
3. **Click the side of the line you want to look toward.** The arrows follow
   the mouse to show which way you'll look.

The section is added next to the view, and picked. To move the cut, type
where it goes in **Cut at** in the side column, in mm along the axis it looks
along, or leave it empty to cut through the middle. **Letter** changes its
letter, and its name with it. **Esc** lets go of a line you've drawn; press it
again to stop. **Ctrl+Z** takes a section back in one step.

A section has no hidden lines and no sizes of its own; sizes go on the other
views. With `sketchbillet_cli`, add one with
[`drawing.add_section`](../cli/commands.md#drawingadd_section). For the
bracket above, that's a cut across the front view 30 mm from the left (through
the hole), seen from the right:

```
sketchbillet_cli run --open Bracket.sb --save Bracket.sb drawing.add_section from=Front side=right cut_at=30
```

### Sections of an assembly

A section of an assembly cuts every part, and **hatches each one a different
way**: slanted one way, then the other, then both again with the lines closer
together. That's how you tell two parts apart where they touch.

Long round parts, like **axles, pins and round screws**, aren't cut when the
cut runs along their middle: a cut axle would look like a solid block, so
drawings show it whole. Wheels and washers are cut, because they're short. To
change it for a part, pick the section and set the part in **Cut these parts**
in the side column: **By its shape**, **Always** or **Never**. A hex-head
bolt, say, needs **Never**.

![The toy car's drawing: Section A-A through its axles, the body and wheels hatched different ways, the axles whole](images/app-drawing-assembly-section.png)

Tips:

- Cut through what you want to show: a hole's middle, a wall, a pocket.
- A section goes where a view of that side would go. If a view is already
  there, it goes one place further out.
- If the cut misses the part (a cut 40 mm up a part 30 mm tall), the section is
  drawn uncut, and you're told.
- On a small drawing, a thin wall may get only a few hatch lines, or none.

## Assembly drawings

An assembly's sheet shows every part where it sits, and adds two things that
say what the parts are:

- The **parts list**, a table on top of the title block: each part's **item
  number**, name, how many the assembly has, its material, and the mass of one.
  It's the same list as the **Parts list** panel.
- A **balloon** for each part: a circle with its item number, on a line ending
  in a dot on one of that part's components. They go round the iso view,
  placed by themselves so they don't sit on each other.

A new assembly sheet has an **iso view** besides the front, top and side. If
the assembly has an [exploded view](assemblies.md#exploded-views), the iso
view shows the first one, **pulled apart**, so every part can be seen and
pointed at.

![The toy car's drawing: the front, top and right views, the car pulled apart in the iso view with balloons 1 to 3, and the parts list over the title block](images/app-drawing-assembly.png)

To change them:

- Pick a view and choose an exploded view in **Pulled apart** in the side
  column, or **No, put together**. Any view can show one; the balloons go
  round the first view that's pulled apart, else the iso view, else the first
  view.
- Pick the sheet and untick **Parts list** or **Balloons** to leave them out.
- **Drag a balloon** to move its circle; its line still points at the part.
  It moves with its view. **Drag the parts list** anywhere on the paper; the
  views keep clear of it. **Double-click** either to put it back, or click
  **Arrange Sizes** to put everything back.

With `sketchbillet_cli`, use
[`drawing.set_view`](../cli/commands.md#drawingset_view) with `exploded`, and
[`drawing.set_sheet`](../cli/commands.md#drawingset_sheet) with `parts_list`
and `balloons`. [`drawing.move_balloon`](../cli/commands.md#drawingmove_balloon)
and [`drawing.move_parts_list`](../cli/commands.md#drawingmove_parts_list) move
them:

```
sketchbillet_cli run --open Car.sb --save Car.sb drawing.set_view view=Iso exploded=Apart
```

Tips:

- The parts list takes room from the views. Views too tall to go above it go
  down beside it, at the left.
- A part that can't be built shows `-` for its mass. Fix it in its own tab,
  and the table fills in.

### A sheet for each part

To make the parts, each one needs a drawing of its own, with its sizes. Click
**Add Sheets for Parts** in the Drawing menu: the assembly gets a sheet for
each of its parts that hasn't one yet, named after the part. Each one draws the
part by itself, as its own sheet would: front, top and side views, the part's
sizes, and its name and material in the title block. They're numbered with
the assembly's sheets (**Sheet 2 of 4**), so the whole set prints, or saves as
one PDF, together.

![The toy car's Body sheet: the body by itself with its sizes, 80.00 mm long and two 3.50 mm holes, Sheet 2 of 4](images/app-drawing-part-sheet.png)

On a part's sheet you can move and remove its sizes, and pick sizes of your own
with the **Size** tool, just as on the part's own drawing. To change the part
itself, open it: the sheet follows.

With `sketchbillet_cli`, use
[`drawing.add_part_sheets`](../cli/commands.md#drawingadd_part_sheets), or
[`drawing.add_sheet`](../cli/commands.md#drawingadd_sheet) with `part` for one
part.

## Tips

- **Hidden lines** are dashed: edges you couldn't see from that side, like a
  hole going through a block seen from the front.
- A view that's too small to read? Pick a bigger paper size with
  [`drawing.set_sheet`](../cli/commands.md#drawingset_sheet), or a scale with
  [`drawing.set_scale`](../cli/commands.md#drawingset_scale).
- With `sketchbillet_cli`, fill in the title block with
  [`drawing.set_title`](../cli/commands.md#drawingset_title).
- A size you need isn't there, like how far apart two holes are? Give it a
  dimension in the hole's sketch, and it's on the drawing too; or
  [add a size of your own](#add-sizes-of-your-own).
- **Coming soon:** drawings of assemblies with a parts list and balloons.
