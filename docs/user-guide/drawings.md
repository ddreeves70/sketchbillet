# Drawings

A **drawing** shows a part flat on paper, from the front, the top and the side,
so someone can make it, check it, or grade it. SketchBillet draws it from your
model, so it always matches: change the part and the drawing changes too. Print
it, or export it as a PDF for your teacher or a DXF for another CAD program.

A design's drawing sheets are saved inside its own `.sb` file, with the model.

![A bracket's drawing sheet in the desktop app: the side column with the sheet's views and its title block, and the sheet with its front, top, right side and iso views](images/app-drawing.png)

## Make a drawing sheet

In the desktop app, pick **Model > Make > New drawing sheet**. The **Drawing**
tab, next to the 3D view, opens with a new sheet on it:

- the **front**, **top** and **side** views of your part, lined up;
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
- **A view:** its name, its scale (a view made from another has that one's),
  whether it shows **hidden lines** and **smooth edges**, and **Place by
  itself** to put a view you moved back where it goes.

With `sketchbillet_cli`, use [`drawing.add_sheet`](../cli/commands.md#drawingadd_sheet),
and list the sheets with [`open --sheets`](../cli/open.md#drawing-sheets).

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

## Tips

- **Hidden lines** are dashed: edges you couldn't see from that side, like a
  hole going through a block seen from the front.
- A view that's too small to read? Pick a bigger paper size with
  [`drawing.set_sheet`](../cli/commands.md#drawingset_sheet), or a scale with
  [`drawing.set_scale`](../cli/commands.md#drawingset_scale).
- With `sketchbillet_cli`, fill in the title block with
  [`drawing.set_title`](../cli/commands.md#drawingset_title).
- **Coming soon:** sizes on the drawing (dimensions), section views that cut a
  part open, and drawings of assemblies with a parts list.
