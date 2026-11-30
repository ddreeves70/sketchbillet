# Files

## SketchBillet designs (.sb)

A `.sb` file is a whole design: every step, its numbers and its name. Open it
again and you can keep changing it. Save with `--save` and open with `--open`
or [`sketchbillet_cli open`](../cli/open.md).

<!-- cli-example -->
```console
$ sketchbillet_cli demo tag.sb
wrote tag.sb
$ sketchbillet_cli open tag.sb
Demo tag: 3 steps
  Plate        ok  volume 7200.00 mm^3
  Hole         ok  volume 117.81 mm^3
  Tag          ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
```

A few things about `.sb` files:

- **They're small.** They store the recipe, not the shape: the tag is about
  1.5 kB.
- **They're readable.** A `.sb` file is a zip of text files. Rename it to
  `.zip` and open it to see each step. The [file format](../file-format.md) page
  describes it.
- **They work well with Git.** Saving the same design twice gives exactly the same
  file, so version control only shows real changes.
- **Older SketchBillet can't open newer files.** A file saved by a newer SketchBillet says
  "Update SketchBillet to open it" rather than opening wrongly.
- **Drawings are saved in the design.** A design's drawing sheets (see
  [`drawing.add_sheet`](../cli/commands.md#drawingadd_sheet)) are kept in its
  own `.sb` file, with the model, so the drawing always matches it. A
  SketchBillet from before drawings asks to be updated before it opens one, so
  it can't lose the sheets by saving over them.

## Exporting

To use a part somewhere else, **export** its shape. Exported files hold only the
shape, not the steps, so keep the `.sb` file too. In the desktop app, use
[File > Export...](desktop-app.md#exporting) (Ctrl+E). With `sketchbillet_cli`, use
`sketchbillet_cli open --export`, as shown below.


| Format | Ending | Use it for |
| --- | --- | --- |
| STL | `.stl` | 3D printing: open it in your slicer (Cura, PrusaSlicer, Bambu Studio, ...) |
| 3MF | `.3mf` | 3D printing too, with more than an STL holds: the part's name, its material and color, and that it's in millimeters, so it never opens 25 times too big or small |
| STEP | `.step` or `.stp` | Other CAD programs (Fusion, SolidWorks, FreeCAD, Onshape), and machine shops |
| PDF | `.pdf` | A [drawing](../cli/commands.md#drawingadd_sheet) to print or send to a teacher or a shop: each sheet a page of its real size. Print it at 100% |
| DXF | `.dxf` | A drawing sheet for other CAD programs, or one view by itself at 1:1 for a laser cutter, vinyl cutter or CNC router (`--view top`). See [Export a drawing](../cli/open.md#export-a-drawing) |

<!-- cli-example -->
```console
$ sketchbillet_cli open tag.sb --export tag.stl
Demo tag: 3 steps
  Plate        ok  volume 7200.00 mm^3
  Hole         ok  volume 117.81 mm^3
  Tag          ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
wrote tag.stl
```

A 3MF file works the same way. The slicer lists the part as `Tag`, made of PLA,
in PLA's blue:

<!-- cli-example -->
```console
$ sketchbillet_cli open tag.sb --export tag.3mf
Demo tag: 3 steps
  Plate        ok  volume 7200.00 mm^3
  Hole         ok  volume 117.81 mm^3
  Tag          ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
wrote tag.3mf
```

Both STL and 3MF turn the part's curved faces into flat triangles, never more
than 0.05 mm from the true surface: much finer than a printer can print.

An [assembly](assemblies.md#exporting-an-assembly) exports to 3MF too: put
together, or with every part laid out ready to print, each as many times as
it's used. And to STEP, which other CAD programs open as an assembly of its
parts.

Export writes the design's one finished body. If the design has more than one,
join them with a [union](combining.md#union), or pick one step with `--step`:

<!-- cli-example -->
```console
$ sketchbillet_cli open tag.sb --export plate.step --step Plate
Demo tag: 3 steps
  Plate        ok  volume 7200.00 mm^3
  Hole         ok  volume 117.81 mm^3
  Tag          ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
wrote plate.step
```

## Importing

Parts made in other programs can be imported from STEP (`.step` or `.stp`), STL
and 3MF files: **File > Import...** in the desktop app, or
[`feature.import`](../cli/commands.md#featureimport). The design keeps a copy of
the file inside the `.sb`. See [Importing parts](importing.md).
