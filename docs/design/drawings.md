# Drawings

> **Draft, for review.** Phase 4's second item (see the [roadmap](roadmap.md)),
> after [Assemblies](assemblies.md). Nothing here is built yet. Three choices need
> a decision before building starts; they're marked **Proposed** below and
> listed under [Questions for review](#questions-for-review). Changes to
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
| 1. Projected lines | The model's edges seen from one side, with hidden edges found | Planned |
| 2. Drawing documents | A drawing of a part or an assembly: sheets, views, scale, title block | Planned |
| 3. PDF and DXF | A drawing exported to print or send, and one view to a laser cutter | Planned |
| 4. In the app | A drawing tab: placing and dragging views, printing | Planned |
| 5. Dimensions | Sizes picked on the views, which follow the model when it changes; center marks | Planned |
| 6. Section views | A view cut through the part, with the cut faces hatched | Planned |
| 7. Assembly drawings | Assembly and exploded views, a parts list table and balloons | Planned |
| 8. Guides | The user's guide, a tutorial, and reference drawings | Planned |

## Words

These words mean one thing each, in the app, the guides and the code:

- A **drawing** is a document of the kind `drawing`: pictures of a part or an
  assembly on sheets of paper.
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
- A **dimension** is a size written on a view, with arrows: a length, a
  diameter, a radius or an angle.
- **Third-angle projection** (used in the US and Canada) puts the top view
  above the front view and the right side to its right. **First-angle** (most
  other countries, ISO) puts them the other way round. A symbol in the title
  block says which.

## 1. Projected lines

A view is the model's edges seen straight on from one direction, flattened onto
the paper, with the ones behind something marked hidden. That's **hidden-line
removal**, and OCCT does it:

- `HLRBRep_Algo` finds exact visible and hidden edges, and `HLRBRep_HLRToShape`
  hands them back sorted: sharp edges, smooth edges (where two faces meet
  without a corner, usually not drawn), and **outlines** (the edge of a
  cylinder seen from the side, which isn't an edge of the model at all).
- `HLRBRep_PolyAlgo` does the same on the triangles of a mesh: faster, and close
  enough for a big assembly, but each curve becomes short straight lines.

It lives behind a new kernel operation, so nothing outside `sb_kernel_occt`
mentions OCCT:

```cpp
/// One view's lines (mm, on the paper at 1:1, x to the right and y up).
struct ProjectedView {
    std::vector<Curve2> visible;   ///< Thick lines.
    std::vector<Curve2> hidden;    ///< Dashed lines.
    std::vector<Curve2> outlines;  ///< Edges of round faces seen side-on, drawn as visible.
};
virtual OpResult<ProjectedView> project(const ShapeHandle& shape, const ViewDirection& look,
                                        const ProjectOptions& options) const = 0;
```

- A `Curve2` is a line, a circle, an arc, or (for anything else) a polyline,
  each with the model edge it came from when there is one, so a dimension can
  find it.
- Lines and circles stay exact, so a DXF for a laser cutter has real circles,
  not hundreds of tiny lines.
- `ProjectOptions` says whether to find hidden lines (off is much faster) and
  whether to use the exact or the mesh method; the exact one is the default for
  parts, and assemblies over a size the app picks use the mesh one.
- The result depends only on the shape and the direction, so a view is cached by
  its shape's id and worked out again only when the model changes. It's
  deterministic, like every kernel operation, and gets a corpus case.

## 2. Drawing documents

**Proposed:** a drawing is its own `.sb` file, of the kind `drawing`, **linked** to
the part or assembly it draws, exactly as an assembly links a part
([Assemblies, 1](assemblies.md#1-where-parts-live)):

- It finds the design by its id if the file moves, and keeps a copy of it
  inside, so a drawing always opens and prints, even sent by itself to a
  teacher or a shop.
- When the design changes, the drawing updates when it's opened, and says so.
- It has its own undo history, so arranging a sheet never mixes with modeling
  steps.
- **File > New Drawing** in a part or an assembly makes one of it, with three
  views and the title block filled in, and opens it in a tab of its own.

(The other way, sheets saved inside the design's own file, is under
[Questions for review](#questions-for-review).)

A drawing holds:

- **Sheets,** each with a size, landscape or portrait, a title block, and its
  views. Letter and A4 come first; the default follows the computer's paper
  size.
- **The title block:** the design's name, its material, the student's name (from
  **Settings**, asked once), class and teacher (if set), the date, the scale,
  the units, the projection symbol, and "Sheet 1 of 2". Each line can be
  changed on the sheet.
- **Views,** each with:
  - what it draws: the drawing's design, or one part of an assembly (so an
    assembly's drawing can hold its parts' drawings too, one per sheet);
  - which way it looks: front, back, top, bottom, left, right, or the iso
    corner, or turned from one of them;
  - for a projected view, the view it's projected from: it stays lined up with
    it, and moving the base view moves it too;
  - a scale (its sheet's, unless it says otherwise), its place on the sheet, and
    whether it shows hidden lines and smooth edges;
  - a name ("Front", "Section A-A").
- **Annotations:** dimensions, center marks, notes, the parts list table and
  balloons (parts 5 to 7).
- **The projection,** third-angle or first-angle. **Proposed:** third-angle by
  default, as most of SketchBillet's first users are in US schools, with the
  choice in **Settings** and on each drawing.

Like everything else, it changes only through commands, so undo, scripting and
the command line work: `drawing.new file=car.sb`, `drawing.add_view`,
`drawing.add_projected_view`, `drawing.move_view`, `drawing.set_scale`,
`drawing.add_sheet`, `drawing.set_title`.

**Scale:** a new drawing picks the largest standard scale (1:1, 1:2, 1:5, 1:10,
2:1, 5:1) at which its three views fit the sheet with room for dimensions.
Writing sizes on a drawing never depends on its scale.

## 3. PDF and DXF

Drawings are made to leave SketchBillet: printed, emailed or sent to a machine.

- **PDF:** `File > Export` with a name ending in `.pdf`, or
  `sketchbillet_cli open car-drawing.sb --export car.pdf`, writes every sheet as
  a page of its real size: lines as lines, not a picture, so it prints sharp and
  measures true. Visible lines are 0.5 mm wide, hidden lines, center lines and
  dimensions 0.25 mm, as ISO 128 and ASME Y14.2 ask.
- **DXF:** the same, ending in `.dxf`: each sheet's lines and text on layers
  (`VISIBLE`, `HIDDEN`, `CENTER`, `DIMENSIONS`, `TEXT`, `BORDER`), for other CAD
  programs. And one view by itself at 1:1, with no sheet: a flat part's top
  view for a laser cutter, a vinyl cutter or a CNC router
  (`--export plate.dxf --view Top`).
- **Printing** in the app goes through the computer's print window, at 100%.

**Proposed:** our own small writers in `sb_io`, with no new library:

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

A drawing opens in a tab, like a part or an assembly, with the **Drawing** tab in
the ribbon:

- **The sheet** fills the middle, white, at its paper size, with the title
  block; scroll to zoom, drag to pan, as in the 3D view.
- **Views:** **Base View** asks what to draw and which way to look; **Projected
  View** is made by dragging out from a view (up for the top, right for the
  side). Drag a view to move it; projected views stay lined up.
- **The drawing tree** (the feature tree, for a drawing) lists sheets, views and
  annotations; pick one to change it in Properties.
- **Print** and **Export** are on the File menu.
- A view's lines are worked out in the background and cached, so the sheet
  stays smooth while a big assembly draws.

The sheet is a Qt 2D canvas in a new `sb.drawings` plugin: drawing views needs no
OpenGL, so it works on every computer, even where the 3D view falls back to
flat. Commands, events and panels all go through `PluginContext`, as for every
built-in plugin.

## 5. Dimensions

A drawing that only shows shapes isn't enough to make the part: it needs its sizes.

- **Kinds:** a length (horizontal, vertical, or along the line between two
  points), a diameter or a radius (of a circle or arc), and an angle between two
  lines. Click the things to measure, then where the text goes.
- **They follow the model.** A dimension is stored against the model's own
  vertices and edges, with [names](naming.md) (`GeometryRef`), not against lines
  on the paper. When the part changes, the views are drawn again and the
  dimension measures the new size. If what it measured is gone (the hole was
  deleted), it turns red and says so, and is never silently moved to something
  else. This is the "store dimensions as model data" from
  [SolidWorks-class scope](solidworks-scope.md), and later becomes PMI.
- **They're measured, not driving.** Changing a dimension on the drawing doesn't
  change the model (in Phase 4): the model's own numbers do that.
- **Text** is in the design's unit, with as many decimals as the sheet says (two
  by default, or a fraction for inches if a teacher asks), and a diameter starts
  with Ø.
- **Center marks** (a cross on a hole seen end-on) and **center lines** (along a
  hole or a cylinder seen side-on) are added by themselves, and can be turned off.
- **Notes:** text with an arrow, or without, anywhere on the sheet.

A later step can put a part's sketch and step dimensions on the drawing by
themselves; for Phase 4, the student picks them, which teaches what to measure.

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
- An assembly's drawing can hold a sheet for each of its parts, made with **Add
  Sheets for Parts**: the project's whole set of drawings in one file.

## 8. Guides

- **The user's guide:** a Drawings page (views, dimensions, sections, exporting
  and printing), with pictures rendered from real drawings.
- **CLI reference:** a page for each new command, with tested examples.
- **Tutorial 12:** drawing the toy car. A sheet for the wheel with every size,
  a section view through its hole, and an assembly sheet with an exploded view,
  the parts list and balloons, exported to PDF and printed: the Phase 4 gate.
- **Reference drawings** (see below).

## File format

A drawing is a `.sb` file like any other (a zip with JSON inside), laid out as
an assembly is ([File format](../file-format.md#assemblies-schema-2)):

- `manifest.json`: `"kind": "drawing"`, schema 3.
- `drawing.json`: the sheets, views, annotations and title block, each with its
  UUID. A view says what it draws by the part's or assembly's id; a dimension
  says what it measures with `GeometryRef`s, as a sketch on a face does.
- `designs/<id>/`: the copy of the design it draws, laid out exactly like its own
  `.sb` file, as an assembly keeps its parts, with the file it came from.
- A preview picture of the first sheet, for the file browser.

Older SketchBillet versions refuse a drawing with a plain message (schema 3 is
newer than they know), rather than opening it wrong.

## How it's built

- **sb_kernel / sb_kernel_occt:** `project()`, `ProjectedView`, `Curve2`, a half-space
  cut for sections.
- **sb_model:** the drawing document, sheets, views, annotations, their commands,
  and resolving dimensions against a rebuild.
- **sb_io:** reading and writing drawings, the PDF and DXF writers.
- **sb.drawings:** the sheet canvas, the Drawing ribbon tab, the tree and
  properties, printing.
- **sketchbillet_cli:** `drawing.*` commands, `open --views`, `--export` to PDF and
  DXF.

## Building it

Each step is one or a few pull requests, with tests and guides as it goes:

1. **Projected lines:** `IKernel::project()`, with property tests and a corpus
   case. Plugin API bump.
2. **Drawing documents** from the command line: base and projected views, the
   title block, scales; the file format.
3. **PDF and DXF** from the command line, with outside checkers in the tests.
4. **The drawing tab** in the app: the sheet, placing and dragging views,
   printing and exporting.
5. **Dimensions** and center marks, from the command line and then the app.
6. **Section views.**
7. **Assembly drawings:** the parts list table, balloons, exploded views,
   sheets for parts.
8. **Guides:** the Drawings page, Tutorial 12, reference drawings.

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
- **Dimensions:** a dimension still measures the right edge after the model
  changes (the hole moves, the box gets wider), and turns red, never wrong, when
  its edge is deleted.
- **Reference drawings,** like the reference parts and assemblies: drawings of a
  few reference parts and the reference assemblies, built on every change, with
  each dimension's text and each view's size checked against values worked out
  by hand, before and after a change to the model.

## Choices

- **Drawings follow the model, one way.** A model change updates the drawing;
  the drawing never changes the model (in Phase 4).
- **Dimensions point at the model,** through names, not at lines on the paper,
  so they follow changes and can become PMI later.
- **Exact lines where they can be,** so DXFs for cutters have real circles.

## Not yet

- Detail, broken, auxiliary and crop views.
- Driving dimensions (changing the model from the drawing), and putting a
  part's own dimensions on the drawing by themselves.
- Ordinate dimensions, hole tables, thread callouts, tolerances, surface finish,
  weld symbols, GD&T and datums, and revision tables (Stage 4's
  [production drawings](solidworks-scope.md)).
- SVG and DWG export; templates a school can make its own.
- Fonts beyond the Latin alphabet in PDFs (an embedded font).

## Questions for review

- **Where drawings live.** Proposed: a drawing is its own `.sb` file, linked to
  its design with a copy kept inside, like a linked part, with its own undo. The
  other way: sheets saved inside the part's or assembly's own file, so a project
  is always one file, but drawing edits share the model's undo history, and a
  drawing can't be sent without the model.
- **Third-angle by default** (US schools first), with first-angle in Settings: or
  should the default follow the computer's country?
- **Our own PDF and DXF writers,** with no new library: or use libharu (zlib) for
  PDF, for fonts and compression sooner?
- Should a new drawing add dimensions by itself (from the part's sketches and
  steps), or leave that to the student in Phase 4?
