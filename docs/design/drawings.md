# Drawings

> **Draft, for review.** Phase 4's second item (see the [roadmap](roadmap.md)),
> after [Assemblies](assemblies.md). Parts 1 to 4 are built, and part 5 is
> under way (see [Building it](#building-it)). Four choices were
> made on Nov 30, 2026: a design's drawings are saved **inside its own file**;
> the projection **follows the computer's country**; PDF and DXF come from **our
> own small writers**; and a new drawing **adds its sizes by itself**. Changes to
> `sb_model`, `sb_kernel`, naming and the file format need a line-by-line human
> review, as always.

A 3D model shows a part; a **drawing** tells someone how to make it. Teachers ask
for one with every project: the front, top and side of the part, its sizes, the
student's name, and the scale, on a sheet that prints on the class printer. A
maker sends one to a machine shop, or a flat part's outline to a laser cutter.

Phase 4's gate is "a multi-part project goes from model to printed drawing": the
toy car from [Tutorial 10](../tutorials/10-toy-car.md), drawn as an assembly with
its parts list, and its wheel drawn with every size needed to make it.

This page covers what the student gets, in the order it gets built:

| Part | What the student gets | Status |
| --- | --- | --- |
| 1. Projected lines | The model's edges seen from one side, with hidden edges found | Done |
| 2. Drawings in the design | Sheets saved in the part's or assembly's own file: views, scale, title block | Done |
| 3. PDF and DXF | A drawing exported to print or send, and one view to a laser cutter | Done |
| 4. In the app | Sheets as page tabs in the design's tab: placing and dragging views, printing | Done |
| 5. Dimensions | Sizes added by themselves from the model's own numbers, more picked on the views, all following the model when it changes; center marks | Done |
| 6. Section views | A view cut through the part, with the cut faces hatched | Done |
| 7. Assembly drawings | Assembly and exploded views, a parts list table and balloons, sheets for parts | Done |
| 8. Guides | The user's guide, a tutorial, and reference drawings | Done |

## Words

These words mean one thing each, in the app, the guides and the code:

- A **drawing** is pictures of a part or an assembly on sheets of paper. A
  design's drawings are saved in its own `.sb` file.
- A **sheet** is one page of a drawing, with a size (Letter, A4, Tabloid, A3)
  and a **title block**: the box in the corner with the name, the student, the
  scale and the date.
- A **view** is one picture of the model on a sheet, seen straight on from one
  side. The **base view** is the first one; **projected views** are made from it
  (the top, the side), lined up with it. A **section view** shows the model cut
  along a line drawn on another view.
- The **scale** says how big the views are against the real part: 1:2 is half
  size, 2:1 twice. Sizes written on the drawing are always the real ones.
- **Visible** edges are drawn as thick lines, **hidden** edges (behind
  something) as thin dashed lines, and **center lines** as thin long-and-short
  dashes.
- A **dimension** (a **size**, in the app) is a number written on a view, with
  arrows: a length, a diameter, a radius or an angle.
- **Third-angle projection** (used in the US, Canada, Japan and Australia) puts the top view
  above the front view and the right side to its right. **First-angle** (most
  other countries, ISO) puts them the other way round. A symbol in the title
  block says which.

## 1. Projected lines

A view is the model's edges seen straight on from one direction, flattened onto
the paper, with the ones behind something marked hidden. That's **hidden-line
removal**, and OCCT does it:

- `HLRBRep_Algo` finds exact visible and hidden edges, and which are sharp
  edges, smooth edges (where two faces meet without a corner, usually not
  drawn), and **outlines** (the edge of a cylinder seen from the side, which
  isn't an edge of the model at all).
- `HLRBRep_PolyAlgo` does the same on the triangles of a mesh: faster, and close
  enough for a big assembly, but each curve becomes short straight lines. It
  comes with assembly drawings (step 7), if the exact method is too slow for
  them.

It lives behind a new kernel operation, so nothing outside `sb_kernel_occt`
mentions OCCT (built in step 1, in `sb/kernel/Projection.h`):

```cpp
/// One line in a view: a line, an arc, a circle or a polyline (mm, on the paper at 1:1).
struct ViewLine {
    Curve2 curve;    ///< Line2, Arc2, Circle2 or Polyline2.
    LineKind kind;   ///< Sharp, Outline (a round face seen side-on) or Smooth.
    int edge = -1;   ///< The model edge it lies along, or -1 for an outline.
};
/// One view's lines, x to the right and y up, the model's 0, 0, 0 at 0, 0.
struct ProjectedView {
    std::vector<ViewLine> visible;  ///< Thick lines.
    std::vector<ViewLine> hidden;   ///< Dashed lines.
    Diagnostics issues;
};
virtual ProjectedView project(const ShapeHandle& shape, const ViewDirection& look,
                              const ProjectOptions& options) const = 0;
```

- Each line keeps the model edge it came from, so a dimension can find it. HLR
  cuts some edges in two (a hole's rim, where its sides are seen side-on); the
  pieces are found by the curve they lie along. An outline has no edge, and is
  visible or hidden like any other line (a hole's sides seen through the block
  are dashed).
- Lines and circles stay exact, so a DXF for a laser cutter has real circles,
  not hundreds of tiny lines. A circle seen at an angle is short straight lines,
  within `ProjectOptions::tolerance` (0.01 mm) of it, joined into one polyline.
- A hidden line along a visible one is left out, as on a drawing (a box's back
  edges, behind its front ones), and so is a second line along the same place.
  Pieces of one edge that meet are joined again.
- A cylinder's seam is drawn only where it's seen side-on, as part of the
  outline.
- `ProjectOptions` says whether to give hidden lines and smooth edges.
- The result depends only on the shape and the direction, so a view is cached by
  its shape's id and worked out again only when the model changes. It's
  deterministic, like every kernel operation, and has corpus cases
  (`project-block-hole`, `project-cylinder`).

## 2. Drawings in the design

A design's drawings are saved **inside its own `.sb` file**, with the model
(decided Nov 30, 2026):

- **One file per project.** A student hands in one file, and the drawing always
  matches the model: there's no second file to lose, move or forget to update.
- **Sheets are pages of the design.** The design's tab gets a row of page tabs
  at the bottom, like a spreadsheet's: **Model**, then **Sheet 1**, **Sheet 2**.
  **Insert > Drawing Sheet** (or **New Drawing** on the Model tab) adds one,
  with three views and the title block filled in.
- **One undo history,** as each file has one: undo after placing a view takes
  the view away; undo after a modeling step takes the step away, and the views
  are drawn again.
- **An assembly's file holds its parts' drawings too:** a sheet can draw the
  assembly, or any part inside it, so a whole project (the car, its parts and
  every drawing) is one file. A linked part's own drawings stay in the part's
  file.
- **Sending a drawing** to a teacher or a shop means sending its PDF (part 3),
  which needs no SketchBillet to open.

A design's drawings hold:

- **Sheets,** each with a size, landscape or portrait, a title block, and its
  views. Letter and A4 come first; the default follows the computer's paper
  size.
- **The title block:** the design's name, its material, the student's name (from
  **Settings**, asked once), class and teacher (if set), the date, the scale,
  the units, the projection symbol, and "Sheet 1 of 2". Each line can be
  changed on the sheet.
- **Views,** each with:
  - what it draws: the design, or one part inside an assembly (so an assembly
    can hold its parts' drawings too, one per sheet);
  - which way it looks: front, back, top, bottom, left, right, or the iso
    corner, or turned from one of them;
  - for a projected view, the view it's projected from: it stays lined up with
    it, and moving the base view moves it too;
  - a scale (its sheet's, unless it says otherwise), its place on the sheet, and
    whether it shows hidden lines and smooth edges;
  - a name ("Front", "Section A-A").
- **Annotations:** dimensions, center marks, notes, the parts list table and
  balloons (parts 5 to 7).
- **The projection,** third-angle or first-angle. It **follows the computer's
  country** (decided Nov 30, 2026): third-angle in the US, Canada, Japan and
  Australia, which use ASME, JIS and AS 1100 drawings, and first-angle (ISO
  128) everywhere else. The list lives in one place, so a teacher can ask for a
  country to be added. **Settings** can always say otherwise, and the first
  sheet saves the choice in the file, so a drawing made in Ohio and opened in
  Germany still comes out the same. The command line follows the computer's
  region the same way (its `LC_ALL`, `LC_PAPER` or `LANG`), and
  `--projection third|first` says it outright, so tests don't depend on where
  they run.

Like everything else, it changes only through commands, so undo, scripting and
the command line work: `drawing.add_sheet`, `drawing.add_view`,
`drawing.add_projected_view`, `drawing.move_view`, `drawing.set_scale`,
`drawing.set_title`, each run on the design itself
(`run --open car.sb --save car.sb drawing.add_sheet`).

**Scale:** a new drawing picks the largest standard scale (1:1, 1:2, 1:5, 1:10,
2:1, 5:1) at which its three views fit the sheet with room for dimensions.
Writing sizes on a drawing never depends on its scale.

## 3. PDF and DXF

Drawings are made to leave SketchBillet: printed, emailed or sent to a machine.

- **PDF:** `File > Export` with a name ending in `.pdf`, or
  `sketchbillet_cli open car.sb --export car.pdf`, writes every sheet as
  a page of its real size: lines as lines, not a picture, so it prints sharp and
  measures true. Visible lines are 0.5 mm wide, hidden lines, center lines and
  dimensions 0.25 mm, as ISO 128 and ASME Y14.2 ask.
- **DXF:** the same, ending in `.dxf`: each sheet's lines and text on layers
  (`VISIBLE`, `HIDDEN`, `CENTER`, `DIMENSIONS`, `TEXT`, `BORDER`), for other CAD
  programs. And one view by itself at 1:1, with no sheet: a flat part's top
  view for a laser cutter, a vinyl cutter or a CNC router
  (`--export plate.dxf --view Top`).
- A design with no sheets has nothing to put in a PDF, so the message says to
  add one with **New Drawing**, or makes one with `--sheet` on the command line.
- **Printing** in the app goes through the computer's print window, at 100%.

Our own small writers in `sb_io`, with no new library (decided Nov 30, 2026):

- A PDF of lines, arcs (as curves), dashes and text in Helvetica, one of the
  14 fonts every PDF reader has, so nothing is embedded. PDF libraries exist
  (libharu, zlib license), but this much is a few hundred lines, and it keeps
  the bytes deterministic: the same drawing always gives the same file, as 3MF
  and STEP do.
- A DXF in the R12 (AC1009) form that every program reads, with `LINE`, `ARC`,
  `CIRCLE` and `TEXT`: the common DXF libraries are GPL (see
  [Dependencies](../dependencies.md)), and we'll write a reader for imports
  anyway.

## 4. In the app

A design's sheets are pages of its tab. A row of page tabs along the bottom of
the design, like a spreadsheet's, says **Model**, **Sheet 1**, **Sheet 2**, with
a **+** to add a sheet. On a sheet, the ribbon shows the **Drawing** tab:

- **The sheet** fills the middle, white, at its paper size, with the title
  block; scroll to zoom, drag to pan, as in the 3D view.
- **Views:** **Base View** asks what to draw and which way to look; **Projected
  View** is made by dragging out from a view (up for the top, right for the
  side). Drag a view to move it; projected views stay lined up.
- **The feature tree** lists the sheet's views and annotations under it while
  a sheet is showing; pick one to change it in Properties.
- **Print** and **Export** are on the File menu, and print the sheets.
- Changing the model and going back to a sheet shows it drawn again. A view's
  lines are worked out in the background and cached, so the sheet stays smooth
  while a big assembly draws.

The sheet is a Qt 2D canvas in a new `sb.drawings` plugin: drawing views needs no
OpenGL, so it works on every computer, even where the 3D view falls back to
flat. Commands, events and panels all go through `PluginContext`, as for every
built-in plugin.

Built in two pull requests:

1. **The Drawing tab** (done). The sheets are a **Drawing** panel, a tab next to the
   3D view (the **Viewer** tab is the model), with a tab for each sheet along
   its bottom and a **+**; the Drawing toolbar tab shows while it does
   (toolbar mode `sb.drawings.sheet`). Base View and Projected View are a
   dropdown item for each side rather than a dialog or dragging out from a
   view, so they need no window to answer; a projected view is made from the
   view picked on the sheet. Dragging a view moves it (`drawing.move_view`),
   sliding only one way if it's lined up with another. PDF and DXF are on the
   Drawing tab and in File > Export. A sheet is drawn when the design changes
   and kept until it changes again; drawing it on another thread waits until
   a big assembly shows it's needed. The projection and paper come from the
   computer's region (`QLocale`).
2. **The side column and printing** (done). The feature tree and Properties
   float over the 3D view, so they're hidden while the Drawing tab is in front;
   the Drawing tab has its own side column instead, as other CAD programs'
   drawing workspaces do: a list of the sheets and their views, and a form for
   the one picked (a sheet: name, paper, portrait, scale, projection and title
   block; a view: name, scale, hidden lines, smooth edges, place by itself).
   There's no Settings window yet, so the student's name, class and teacher are
   remembered from the last title block they were typed in (the plugin's
   settings) and go on new sheets. Print is on the Drawing tab (Ctrl+P) and in
   File > Print drawing: every sheet a page of its own size, at 1:1, with Qt's
   print window (Qt Print Support).

## 5. Dimensions

A drawing that only shows shapes isn't enough to make the part: it needs its sizes.
A new sheet **adds them by itself** (decided Nov 30, 2026), and the student
moves, removes or adds to them.

**Sizes added by themselves** are the model's own numbers, the ones the student
typed, so the drawing says what they meant:

- **Sketch dimensions:** each distance, radius, diameter and angle in a sketch.
  They lie in the sketch's plane, so they're placed from the sketch's own
  geometry and stored by the sketch's and the dimension's ids, with no guessing.
- **Step numbers that are sizes:** a box's width, depth and height, a
  cylinder's diameter and height, an extrude's distance, a hole's diameter and
  depth, a fillet's radius, a shell's thickness. Each kind of step says which of
  its numbers can be shown and what each one measures in the finished body,
  through [names](naming.md), so they follow a Move or a cut that comes later.
- **Each goes on one view,** the one where it's seen true size (its line
  parallel to the paper), and the one with the fewest sizes if there are two;
  one seen true size nowhere is left off. A number shared by linked copies is
  shown once.
- **Overall sizes** (width, depth, height) fill in any direction left without
  one, so an imported part, with no numbers of its own, still gets its sizes.
- **Laid out** outside the view, smallest nearest, so lines don't cross, 10 mm
  from the outline then 7 mm apart, with the text never on a line.
- **A number from a parameter** can show its name too (`width = 80`).
- **Double-clicking one** opens its step or sketch to change it: the model
  changes there, and the drawing follows.
- **Later steps' numbers are added too,** by the same rules. A size the student
  removed or moved stays the way they left it, and **Arrange Sizes** lays them
  all out again.
- **An assembly's sheet** gets no sizes by itself, but the parts list and
  balloons (part 7); its parts' sheets get theirs.

**More sizes** can be picked on the views, for what the steps don't say (the
distance between two holes made by two steps):

- **Kinds:** a length (horizontal, vertical, or along the line between two
  points), a diameter or a radius (of a circle or arc), and an angle between two
  lines. Click the things to measure, then where the text goes.
- **They follow the model.** A picked size is stored against the model's own
  vertices and edges, with names (`GeometryRef`), not against lines on the
  paper.

**For every size:**

- **It follows the model.** When the part changes, the views are drawn again
  and each size shows its new value. If what it measured is gone (the hole was
  deleted), a picked size turns red and says so, and a size from a step goes
  with its step; neither is ever silently moved to something else. This is the
  "store dimensions as model data" from [SolidWorks-class scope](solidworks-scope.md),
  and later becomes PMI.
- **It's measured, not driving.** Changing a size on the sheet doesn't change
  the model in Phase 4: the model's own numbers do that.
- **Text** is in the design's unit, with as many decimals as the sheet says (two
  by default, or a fraction for inches if a teacher asks), and a diameter starts
  with Ø.

**Center marks** (a cross on a hole seen end-on) and **center lines** (along a
hole or a cylinder seen side-on) are added by themselves, and can be turned off.
**Notes** are text with an arrow, or without, anywhere on the sheet.

## 6. Section views

A section view shows the inside: holes, walls, the pocket in a box.

- Draw a line across a view (straight, through two points); the section view is
  dragged out from it, looking along the arrows. The line is labeled A-A, B-B.
- The model is cut with a half-space (`BRepAlgoAPI_Cut`) and the part left is
  projected; the faces the cut made are **hatched** with thin lines at 45°,
  closer together on smaller views, turned the other way on the next part of an
  assembly, so parts that touch can be told apart.
- Through an assembly, axles, pins and screws aren't cut, as drawings usually do;
  each part can be set to be cut or not.

## 7. Assembly drawings

- Views of an assembly draw every component where it is, and can show it at one
  step of an [exploded view](assemblies.md#7-exploded-views).
- **The parts list table**: item, part, count, material, and optionally mass,
  from the same `model::partsList()` as the Parts List panel, so the two never
  disagree.
- **Balloons:** a circle with the item number and an arrow to one component of
  each part, placed by themselves at first and draggable.
- An assembly can hold a sheet for each of its parts, made with **Add Sheets for
  Parts**, each with its sizes added by itself: the project's whole set of
  drawings in its one file.

## 8. Guides

- **The user's guide:** a Drawings page (views, dimensions, sections, exporting
  and printing), with pictures rendered from real drawings.
- **CLI reference:** a page for each new command, with tested examples.
- **Tutorial 12:** drawing the toy car. A sheet for the wheel with every size,
  a section view through its hole, and an assembly sheet with an exploded view,
  the parts list and balloons, exported to PDF and printed: the Phase 4 gate.
- **Reference drawings** (see below).

## File format

A design's sheets are saved in its own `.sb` file (a zip with JSON inside), next
to its steps:

- `drawings.json`: the sheets, views, annotations and title blocks, each with its
  UUID. A view says what it draws: the design, or a part inside an assembly, by
  its id. A size from the model says which sketch dimension or which step's
  number it shows, by their ids; a picked size says what it measures with
  `GeometryRef`s, as a sketch on a face does. Sizes the student removed are
  listed, so they aren't added back. The sheets' projection, chosen once, is
  saved here too.
- `previews/sheet-1.png`: a picture of the first sheet, for the file browser.
- An assembly's parts keep their own sheets in their own folders.

**Schema 3.** A design with at least one sheet is saved as schema 3, whether
it's a part or an assembly (`kind` still says which). An older SketchBillet sees
a schema newer than it knows and says to update ([`file.too_new`](../file-format.md)),
rather than opening the model and losing the sheets the next time it saves. A
design with no sheets is still saved as schema 1 or 2, so older versions open it
as before.

## How it's built

- **sb_kernel / sb_kernel_occt:** `project()`, `ProjectedView`, `Curve2`, a half-space
  cut for sections.
- **sb_model:** a design's sheets, views and annotations, their commands, the
  numbers each kind of step can show (and what each measures), laying out the
  sizes, and resolving them against a rebuild.
- **sb_io:** reading and writing sheets (schema 3), the PDF and DXF writers.
- **sb.drawings:** the page tabs, the sheet canvas, the Drawing ribbon tab, the
  tree and properties, printing.
- **sketchbillet_cli:** `drawing.*` commands, `open --sheets`, `--export` to PDF and
  DXF.

## Building it

Each step is one or a few pull requests, with tests and guides as it goes:

1. **Projected lines:** `IKernel::project()`, with property tests and a corpus
   case. Plugin API bump. (Done.)
2. **Sheets in the design** from the command line, in two pull requests:
   1. Sheets and views as data: the `drawing.*` commands, the title block, the
      projection and paper from the computer's country, schema 3, and
      `open --sheets`. (Done.) A sheet's scale and a view's place can be left
      to be picked by themselves, each time the sheet is drawn, so a new sheet
      needs no geometry to make, and follows the model as it grows until the
      student sets them.
   2. Drawing them: each view's lines placed on the sheet, the scale picked,
      views placed around the ones they're made from, and what `open --sheets`
      shows of them. A design with several bodies is drawn as one, so one body
      hides another (`project()` takes several shapes); an assembly is drawn
      as its parts where they're placed. (Done: `model::drawSheet()`.)
3. **PDF and DXF** from the command line, with outside checkers in the tests.
   (Done: `sb/io/DrawingExport.h`, `open --export` with `--sheet` and `--view`,
   and the `drawings.exports` test, which reads them back with pypdf, ezdxf and
   qpdf. The sheet's frame, title block and projection symbol are drawn by
   `drawSheet()`, so the app will draw the same.)
4. **The drawing tab** in the app: the sheet, placing and dragging views,
   printing and exporting. (Done.)
5. **Sizes:** first the ones added by themselves (sketch dimensions, then each
   kind of step's numbers, then overall sizes, then laying them out), then
   picked sizes and center marks, from the command line and then the app.
   1. Added by themselves (done): `drawSheet()` works them out each time the
      sheet is drawn (`DrawnView::sizes`), with center marks on circles seen
      end-on, and the PDF, the DXF (layers SIZES and CENTER), the app and
      `open --sheets` show them. Nothing is saved yet: each size has a lasting
      key (`<step id>/<number>`, `<sketch id>/<dimension id>`, `overall/x`),
      so the next step can save the ones the student moved or removed against
      it. The numbers so far: a Box's three sizes, a Cylinder's diameter and
      height, an Extrude's distance (from its sketch's plane if its start was
      cut away), a Hole's diameter and depth (`2× Ø3.40 through`), a Fillet's
      radius (`4× R3.00`), a Shell's thickness, and a sketch's distances,
      lengths, radii and diameters. A Diameter round the whole part counts as
      that direction's overall size. Views move apart to make room for their
      sizes, so a sheet can be drawn at a smaller scale than before.
      Left for later: angles, a slanted length (one neither across nor up the
      paper), a counterbore's or countersink's own sizes, a Chamfer's size, a
      Revolve's, and a pattern's copies counted with what they copy.
   2. Moving and removing sizes, saved in the sheet, and **Arrange Sizes**;
      parameter names (`width = 80`); double-clicking a size to open its step.
      (Done.) A sheet keeps only the student's changes (`Sheet::sizes`, by key):
      removed, or moved (a length's distance past its view, a leader's bend);
      sizes are still worked out each time it's drawn. A removed size still
      counts for its direction, so no overall size takes its place. Sizes are
      called by their step and number (`Box1.size_x`, `Sketch1.Length1`,
      `overall.x`) in `drawing.remove_size`, `drawing.move_size` and
      `drawing.arrange_sizes` (with `removed=true` to bring removed ones back).
      Parameter names and center marks are switched per sheet
      (`drawing.set_sheet names=`, `center_marks=`); a name shows only on a
      number that is just a parameter, and not on a Cylinder's radius (shown as
      a diameter). Double-clicking a size picks its step and shows the 3D view
      and Properties; a plugin can't open another's sketch editor, so for a
      sketch it says to click Edit sketch.
   3. Picked sizes, and center lines along holes seen side-on, in two pull
      requests:
      1. From the command line (done): `drawing.add_size` adds a size the
         student picks (`Sheet::picked`, saved in `drawings.json`): a
         horizontal, vertical or aligned length (along one straight edge, or
         between two edges, a round edge counting from its center), a
         diameter, a radius, or an angle between two straight edges. Each
         edge is kept by name (`SizePick`: the step it was picked on and a
         `GeometryRef`) and found again on the finished body that step makes,
         or, if the step is deleted, on a body with an edge of exactly its
         name. A size is measured each time the sheet is drawn; one whose
         edge is gone is drawn red where the reference's signature says it
         was (`DrawnSize::gone`, `drawing.size_gone`), and one that can't
         measure what it was picked for on its view (a slanted length seen
         at a slant, a hole seen side-on) isn't drawn, with a warning
         (`drawing.size_picked`) that `run` and `open --sheets` print. Picked
         sizes are called by their own names (`Size1`), and move, are removed
         (deleted) and arranged like the others. Each round face that goes
         all the way round (a hole or a cylinder, not a fillet) gets a center
         line along it on the views that see it side-on, one line for
         coaxial ones that touch, like a counterbore's; `center_marks=false`
         turns them off with the center marks. Left for later: vertices as
         picks (corners are picked through their edges for now), and an edge
         on one body with an edge on another.
      2. In the app (done): the **Size** tool on the Drawing tab. The student
         clicks one or two lines on a view (`ViewLine::edge` and
         `DrawnSheet::bodies` give the model edge, by name), then where the
         number goes. The kind comes from the lines and that point
         (`sizeKind()`): a circle a diameter, an arc a radius, two lines that
         meet an angle, otherwise a horizontal, vertical or aligned length by
         where the number is. `drawing.add_size` takes `out` or `bend`, so the
         size and where it goes are one undo step. A size that can't be
         measured on its view is taken back, and the reason shown.
6. **Section views**, in three pull requests:
   1. From the command line (done): `drawing.add_section` adds a projected
      view with a `SectionCut` (its letter, and where it's cut on the axis it
      looks along, or the middle). The part is cut with a box over the
      viewer's side (`makeBox` and `boolean(Cut)`), and projected. The cut
      faces' edges are the visible lines whose edges lie on the cut (from
      the cut shape's `elements()`); each shape's are hatched at 45°, even-odd,
      2.5 mm apart on the paper (1.5 mm when the cut is under 20 mm), the
      lines lined up with the sheet's corner. Its lines say no body edge
      (`ViewLine::edge` is -1), so it gets no sizes and can't be picked on.
      Center lines only along the holes it cuts through. The base view gets
      the cutting line (a center line, thick 5 mm ends, legs to 4 mm arrows
      pointing the way the section looks, and its letter, 5 mm tall). A
      projected view whose place is taken goes the next place out. A cut that
      misses the part warns `drawing.section_missed` and is drawn uncut.
      Files keep `views[].section`. Left for later: blacking in walls too
      thin to hatch, slanted and stepped cuts, and sizes on sections.
   2. In the app (done): the **Section** tool on the Drawing tab. The
      student drags across a view (not Iso or a section): the cutting line
      runs across or up the paper, whichever way the drag goes most, through
      where it started, snapped to a hole's or arc's center within 2 mm
      (`snapCut()`). A click on one side picks the way it looks: the side
      whose look is that way, and `cut_at` from the view's new
      `DrawnView::origin` (where the model's 0, 0, 0 is), to 0.01 mm. One
      `drawing.add_section`, so one undo. A section's side column has **Cut
      at** (empty for the middle) and **Letter**. The Size and Section tools
      aren't on at once.
   3. Assemblies (done): each component's cut faces hatched its own way
      (45°, 135°, then both 0.6 times as far apart, by the order components
      first show up in the section; a component's bodies alike). A long round
      part (`roundAxis()`: every cylinder and cone about one line, every plane
      square to it, at least as long as it's wide, from its round edges) is
      left whole when the cut runs along its axis, and hatched when cut across
      it. `Drawings::partCuts` overrides that per part (always or never), set
      with `drawing.set_part_cut` or a section's side column, and saved as
      `partCuts`. Fixed on the way: an assembly view's center marks were
      placed round the wrong middle, off their circles.
7. **Assembly drawings**, in three pull requests:
   1. On the sheet (done): a view can show one of the assembly's exploded
      views (`views[].exploded`, set with `drawing.set_view exploded` or
      **Pulled apart** in the side column); a new assembly sheet gets an iso
      view too, without hidden lines, showing its first exploded view. The
      parts list table (from `partsList()`; Item, Part, Count, Material, Mass
      each; 7 mm rows, the headings at the bottom) sits on the title block, as
      wide as it. Views too tall for the space above it go down beside it, at
      the left: the groups at the left of the row may use the sheet's full
      height. The balloons (5 mm circles, text 3.5 mm) go round one view: the
      first exploded one, else the first iso, else the first. Each part's
      leader ends in a dot at the middle of the longest line of its first
      component in that view; the circles sit on a ring 12 mm past the view,
      in the order the leaders meet it, at least 12 mm apart, and the view
      gets 22 mm more room on every side. `partsList` and `balloons` on the
      sheet turn them off (saved only when off). PDF and DXF draw both, on the
      SIZES layer in a DXF; `open --sheets` lists them.
   2. Moving them (done): `drawing.move_balloon` (`balloonMoves`: where its
      circle is from its view's middle, so it moves with the view) and
      `drawing.move_parts_list` (`partsListAt`: its bottom left corner, kept on
      the paper). The views keep clear of a moved table: they get the biggest
      part of their area left below, above, left or right of it. Dragged in
      the app; double-clicking one, or **Arrange Sizes**, puts it back.
   3. Sheets for parts (done): `Sheet::part` makes an assembly's sheet draw
      one of its parts, built as the assembly built it, as the part's own
      sheet would (its sizes, title and material; no parts list or balloons),
      in the assembly's projection, numbered with the assembly's sheets.
      `drawing.add_sheet part=` adds one, named after the part;
      `drawing.add_part_sheets` (**Add Sheets for Parts**) adds one for each
      part that hasn't one, in one undo. Sizes on it are named, moved and
      picked by the part's steps (`sheetDesign()`); in the CLI a step of a
      part is named `Step` or `Part.Step`. A sheet whose part is gone draws
      empty, with drawing.part_gone.
8. **Guides,** in two pull requests:
   1. Tutorial 12 (done): the toy car's drawings, going on in Tutorial 10's
      folder (`<!-- cli-after: 10-toy-car.md -->` runs that page's examples
      first). Pictures of a drawing sheet pick its tab with the app's `--tab`.
   2. Reference drawings (done): `tests/reference/drawings/`, sheets of the
      L bracket, motor plate, flanged spacer and toy car, checked by
      `tools/reference/check_drawings.py` against values worked out by hand
      (scale, every view's size, every size's text, balloons, parts list),
      before and after a change to the model.

## Tested by

- **Projection:** property tests on shapes worked out by hand: a box's front view
  is a rectangle of its width and height; a hole through it seen from the front
  is two dashed lines its diameter apart, and seen end-on a circle; a cylinder
  seen side-on has two outlines its diameter apart; the same view twice is the
  same bytes.
- **PDF and DXF:** read back by outside checkers in the tests (`qpdf --check`
  and a PDF text reader for PDFs, `ezdxf` for DXFs), as 3MF is checked with
  lib3mf: page sizes, line widths, layers, every circle still a circle. These
  are test tools only, never shipped, and go in
  [Dependencies](../dependencies.md) when they're added.
- **Sizes added by themselves:** a box gets its three sizes, one per view, each
  on the view where it's true size; a sketch's dimensions land on the view facing
  its plane; nothing seen at an angle is shown; an imported part gets overall
  sizes; a removed size stays removed after the model changes; the layout never
  puts text on a line (checked by overlap of their boxes).
- **Following the model:** a size still measures the right edge after the model
  changes (the hole moves, the box gets wider), shows the new value, and turns
  red, never wrong, when its edge is deleted.
- **Files:** saving and opening every field; a design with sheets is schema 3
  and an older reader refuses it; one without is still schema 1 or 2.
- **Projection:** third-angle for a US, Canadian, Japanese or Australian region,
  first-angle for others, Settings over both, and the saved choice over all.
- **Reference drawings,** like the reference parts and assemblies: drawings of a
  few reference parts and the reference assemblies, built on every change, with
  each dimension's text and each view's size checked against values worked out
  by hand, before and after a change to the model.

## Choices

- **Drawings live in the design's own file** (decided Nov 30, 2026): one file per
  project, one undo history, and nothing to keep in step. A drawing leaves
  SketchBillet as a PDF.
- **The projection follows the computer's country** (decided Nov 30, 2026), and
  is saved with the sheets once chosen.
- **Our own PDF and DXF writers** (decided Nov 30, 2026): a few hundred lines
  each, deterministic, and no GPL DXF library.
- **Sizes added by themselves** (decided Nov 30, 2026), from the model's own
  numbers first, so the drawing says what the student meant; overall sizes only
  fill gaps.
- **Drawings follow the model, one way.** A model change updates the drawing;
  the drawing never changes the model (in Phase 4).
- **Dimensions point at the model,** through names, not at lines on the paper,
  so they follow changes and can become PMI later.
- **Exact lines where they can be,** so DXFs for cutters have real circles.

## Not yet

- Detail, broken, auxiliary and crop views.
- Driving dimensions (changing a model number by editing its size on the sheet).
- Sizes added by themselves for the kinds of step that don't say what their
  numbers measure yet (lofts, sweeps); they get overall sizes until then.
- Ordinate dimensions, hole tables, thread callouts, tolerances, surface finish,
  weld symbols, GD&T and datums, and revision tables (Stage 4's
  [production drawings](solidworks-scope.md)).
- SVG and DWG export; templates a school can make its own.
- Fonts beyond the Latin alphabet in PDFs (an embedded font).

## Questions for review

- Should a size from a parameter show the parameter's name by default
  (`width = 80`), or only its value, with the name a choice on the sheet?
- Is "an older SketchBillet refuses a design with sheets" right, or should it
  open the model and keep the sheets untouched in the file when it saves?
- Should the overall sizes always be added, as a check on the others, or only
  where a direction has none?
