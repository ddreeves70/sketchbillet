# Modeling commands

These are the commands [`sketchbillet_cli run`](run.md) runs. Each one adds or changes one
step of a design. The desktop app's buttons, Python scripts and the AI assistant
will run the same commands, by the same names.

Commands always take lengths in millimeters (mm), whatever unit the design shows
its lengths in (see [`document.set_units`](#documentset_units)); `sketchbillet_cli` prints
volumes and sketch lengths in the design's unit. Positions and sizes are written
`x,y,z`: **x** goes right, **y** goes back, **z** goes up.

| Command | What it does |
| --- | --- |
| [`feature.add_box`](#featureadd_box) | Adds a box |
| [`feature.add_cylinder`](#featureadd_cylinder) | Adds a cylinder |
| [`feature.add_boolean`](#featureadd_boolean) | Joins two bodies, cuts one from another, or keeps their overlap |
| [`feature.add_move`](#featureadd_move) | Slides and turns a body |
| [`feature.rename`](#featurerename) | Renames a step |
| [`feature.delete`](#featuredelete) | Deletes a step |
| [`feature.duplicate`](#featureduplicate) | Copies a step, and the steps it uses |
| [`feature.unlink`](#featureunlink) | Makes a linked copy a copy of its own, so it stops following the original |
| [`feature.import`](#featureimport) | Adds a part made in another program, from a STEP, STL or 3MF file |
| [`feature.reload_import`](#featurereload_import) | Reads an imported part's file again, after it changes |
| [`feature.set_color`](#featureset_color) | Picks the color a body is drawn in |
| [`feature.set_material`](#featureset_material) | Picks what a body is made of |
| [`feature.slide`](#featureslide) | Slides a body by a distance, as dragging its arrows does |
| [`feature.set_value`](#featureset_value) | Changes a step's number, like an extrude's distance, to a number or a formula |
| [`feature.suppress`](#featuresuppress) | Turns steps off, or back on |
| [`feature.reference`](#featurereference) | Keeps bodies only for reference, to sketch on or design around, or makes them bodies again |
| [`folder.add`](#folderadd) | Puts steps in a folder in the feature tree |
| [`folder.rename`](#folderrename) | Renames a folder |
| [`folder.delete`](#folderdelete) | Removes a folder, keeping its steps |
| [`timeline.rollback`](#timelinerollback) | Moves the rollback marker: later steps are kept but not built |
| [`timeline.move`](#timelinemove) | Moves a step to another place in the order |
| [`feature.add_sketch`](#featureadd_sketch) | Adds an empty sketch on a plane |
| [`sketch.add_point`](#sketchadd_point), [`sketch.add_line`](#sketchadd_line), [`sketch.add_circle`](#sketchadd_circle), [`sketch.add_arc`](#sketchadd_arc), [`sketch.add_spline`](#sketchadd_spline) | Draw in a sketch |
| [`sketch.constrain`](#sketchconstrain) | Adds a constraint or dimension to a sketch |
| [`sketch.set_value`](#sketchset_value) | Changes a dimension |
| [`sketch.delete`](#sketchdelete) | Deletes something from a sketch |
| [`feature.add_extrude`](#featureadd_extrude) | Turns a sketch's closed shapes into a solid |
| [`feature.add_revolve`](#featureadd_revolve) | Turns a sketch's closed shapes around a line into a solid |
| [`feature.add_sweep`](#featureadd_sweep) | Carries a sketch's closed shapes along a path drawn in another sketch, or round a helix |
| [`feature.add_loft`](#featureadd_loft) | Blends from one sketch's shape to the next, through two or more sketches |
| [`feature.add_rib`](#featureadd_rib) | Adds a thin wall to a body from a sketch's line, grown until it meets the body |
| [`feature.add_hole`](#featureadd_hole) | Drills holes for screws: simple, counterbored or countersunk |
| [`feature.add_pattern`](#featureadd_pattern) | Repeats holes, joins and cuts, or copies a body, in a row, a grid or round a circle |
| [`feature.add_mirror`](#featureadd_mirror) | A mirror image of holes, joins and cuts, or of a body, across a plane |
| [`feature.add_shell`](#featureadd_shell) | Hollows a body out to thin walls, leaving faces open |
| [`feature.add_draft`](#featureadd_draft) | Tilts faces of a body by a small angle, so the part comes out of a mold |
| [`feature.add_thread`](#featureadd_thread) | Cuts a screw thread into a round face: outside on a shaft, inside in a hole |
| [`feature.add_plane`](#featureadd_plane) | A construction plane to sketch on: moved out, or tilted |
| [`feature.add_fillet`](#featureadd_fillet) | Rounds edges of a body |
| [`feature.add_chamfer`](#featureadd_chamfer) | Bevels edges of a body |
| [`feature.set_edges`](#featureset_edges) | Picks a fillet's or chamfer's edges again |
| [`feature.set_sketch_face`](#featureset_sketch_face) | Puts a sketch on a face of a body |
| [`document.set_units`](#documentset_units) | Changes the unit the design shows lengths in |
| [`material.define`](#materialdefine) | Adds a material of your own, or changes one |
| [`material.delete`](#materialdelete) | Removes a material you added |
| [`parameter.set`](#parameterset) | Adds a named value like `wall = 3 mm`, or changes one |
| [`parameter.rename`](#parameterrename) | Renames a parameter, and every value that uses it |
| [`parameter.delete`](#parameterdelete) | Removes a parameter nothing uses |
| [`assembly.new`](#assemblynew) | Makes a new, empty design an assembly |
| [`assembly.from_bodies`](#assemblyfrom_bodies) | Makes a new design an assembly of a part's bodies, each where it was |
| [`component.new`](#componentnew) | Adds an empty part to an assembly, and a component of it |
| [`component.insert`](#componentinsert) | Puts a part from a `.sb` file into an assembly, linked to the file |
| [`component.add`](#componentadd) | Puts more of a part an assembly has already in it |
| [`component.ground`](#componentground) | Fixes a component where it is, or lets it go |
| [`component.place`](#componentplace) | Moves and turns a component |
| [`component.rename`](#componentrename) | Renames a component |
| [`component.delete`](#componentdelete) | Takes a component out of an assembly |
| [`joint.add`](#jointadd) | Joins two components: rigid, turning (revolute) or sliding |
| [`joint.set`](#jointset) | Turns or slides a joint, or changes its kind, sides or limits |
| [`joint.reset`](#jointreset) | Puts joints back to their rest values |
| [`joint.delete`](#jointdelete) | Takes a joint out |
| [`press_fit.add`](#press_fitadd) | Marks two components as meant to overlap (a press fit) |
| [`press_fit.delete`](#press_fitdelete) | Unmarks a press fit |
| [`explode.add`](#explodeadd) | Adds an exploded view: the components pulled apart, to show how they go together |
| [`explode.add_step`](#explodeadd_step) | Adds a step to an exploded view: some components slid along a direction |
| [`explode.set_step`](#explodeset_step) | Changes a step of an exploded view |
| [`explode.delete_step`](#explodedelete_step) | Takes a step out of an exploded view |
| [`explode.rename`](#exploderename) | Renames an exploded view |
| [`explode.delete`](#explodedelete) | Takes an exploded view out |
| [`part.update`](#partupdate) | Updates linked parts from their files |
| [`part.relink`](#partrelink) | Links a part to its file where it is now |
| [`part.make_inside`](#partmake_inside) | Makes a linked part an inside part |
| [`part.save_as`](#partsave_as) | Saves a part to its own file, and links it |
| [`drawing.add_part_sheets`](#drawingadd_part_sheets) | Adds a sheet to an assembly for each of its parts that hasn't one |
| [`drawing.add_sheet`](#drawingadd_sheet) | Adds a drawing sheet: the front, top and side views, lined up, with their sizes, and a title block |
| [`drawing.set_sheet`](#drawingset_sheet) | Renames a sheet, or changes its paper |
| [`drawing.delete_sheet`](#drawingdelete_sheet) | Takes a sheet out |
| [`drawing.set_projection`](#drawingset_projection) | Third-angle or first-angle: where the views go around the front |
| [`drawing.set_title`](#drawingset_title) | Changes the lines of a sheet's title block |
| [`drawing.add_view`](#drawingadd_view) | Adds a view of the model, from one side or a corner |
| [`drawing.add_projected_view`](#drawingadd_projected_view) | Adds a view lined up with another, from a side next to it |
| [`drawing.move_view`](#drawingmove_view) | Moves a view, and the views made from it |
| [`drawing.set_view`](#drawingset_view) | Renames a view, or shows or hides its hidden lines and smooth edges |
| [`drawing.set_scale`](#drawingset_scale) | Sets the scale of a sheet's views, or of one view |
| [`drawing.delete_view`](#drawingdelete_view) | Takes a view off its sheet |
| [`drawing.remove_size`](#drawingremove_size) | Takes a size off a sheet |
| [`drawing.move_size`](#drawingmove_size) | Moves a size nearer to or further from its view |
| [`drawing.arrange_sizes`](#drawingarrange_sizes) | Lays a sheet's sizes out again by themselves |
| [`drawing.add_size`](#drawingadd_size) | Adds a size you pick, between edges of the part |
| [`drawing.add_section`](#drawingadd_section) | Adds a section view: the part cut through, with the cut hatched |
| [`drawing.set_part_cut`](#drawingset_part_cut) | Says whether an assembly's sections cut a part: always, never, or by its shape |
| [`drawing.move_balloon`](#drawingmove_balloon) | Moves the balloon of one of an assembly's parts |
| [`drawing.move_parts_list`](#drawingmove_parts_list) | Moves an assembly sheet's parts list table |

Plugins can add more commands. [`sketchbillet_cli help`](help.md) lists every command
SketchBillet has right now.

## feature.add_box

Adds a box with its edges along x, y and z.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `size` | x,y,z | yes | Width (x), depth (y) and height (z), in mm. Each must be more than 0 |
| `corner` | x,y,z | no | Where the corner nearest the origin goes, in mm. Default `0,0,0` |
| `name` | text | no | The step's name. Default `Box1`, `Box2`, ... |

<!-- cli-example -->
```console
$ sketchbillet_cli run --save box.sb feature.add_box size=40,30,20
box: 1 step
  Box1         ok  volume 24000.00 mm^3  mass 29.76 g (PLA)
wrote box.sb
```

![A 40 x 30 x 20 mm box](images/cmd-box.png)

Moved away from the origin, and named:

<!-- cli-example -->
```console
$ sketchbillet_cli run feature.add_box corner=10,0,5 size=20,20,2 name=Shelf
Untitled: 1 step
  Shelf        ok  volume 800.00 mm^3  mass 0.99 g (PLA)
```

## feature.add_cylinder

Adds a round cylinder.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `radius` | number | yes | Radius in mm (half the diameter). More than 0 |
| `height` | number | yes | Height in mm, along the axis. More than 0 |
| `base` | x,y,z | no | Center of the bottom circle, in mm. Default `0,0,0` |
| `axis` | x,y,z | no | Which way the cylinder points. Default `0,0,1` (straight up) |
| `name` | text | no | The step's name. Default `Cylinder1`, `Cylinder2`, ... |

<!-- cli-example -->
```console
$ sketchbillet_cli run feature.add_cylinder radius=10 height=25
Untitled: 1 step
  Cylinder1    ok  volume 7853.98 mm^3  mass 9.74 g (PLA)
```

![A cylinder standing up, and one lying along x](images/cmd-cylinders.png)

Lying on its side, pointing along x:

<!-- cli-example -->
```console
$ sketchbillet_cli run feature.add_cylinder radius=5 height=40 axis=1,0,0 name=Rod
Untitled: 1 step
  Rod          ok  volume 3141.59 mm^3  mass 3.90 g (PLA)
```

## feature.add_boolean

Combines two bodies into one.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `operation` | `union`, `cut` or `intersect` | yes | How to combine them (pictures below) |
| `a` | step name | yes | The first body. For `cut`, the body that keeps its material |
| `b` | step name | yes | The second body. For `cut`, the tool that is taken away |
| `name` | text | no | The step's name. Default `Union1`, `Cut1` or `Intersect1` |

A box and a cylinder that overlap:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save parts.sb feature.add_box size=30,30,10
parts: 1 step
  Box1         ok  volume 9000.00 mm^3  mass 11.16 g (PLA)
wrote parts.sb
$ sketchbillet_cli run --open parts.sb --save parts.sb feature.add_cylinder base=30,15,0 radius=10 height=20
parts: 2 steps
  Box1         ok  volume 9000.00 mm^3  mass 11.16 g (PLA)
  Cylinder1    ok  volume 6283.19 mm^3  mass 7.79 g (PLA)
wrote parts.sb
```

| `union`: both together | `cut`: a minus b | `intersect`: only the overlap |
| --- | --- | --- |
| ![Union](images/cmd-union.png) | ![Cut](images/cmd-cut.png) | ![Intersect](images/cmd-intersect.png) |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open parts.sb feature.add_boolean operation=union a=Box1 b=Cylinder1
parts: 3 steps
  Box1         ok  volume 9000.00 mm^3
  Cylinder1    ok  volume 6283.19 mm^3
  Union1       ok  volume 13712.39 mm^3  mass 17.00 g (PLA)
$ sketchbillet_cli run --open parts.sb feature.add_boolean operation=cut a=Box1 b=Cylinder1
parts: 3 steps
  Box1         ok  volume 9000.00 mm^3
  Cylinder1    ok  volume 6283.19 mm^3
  Cut1         ok  volume 7429.20 mm^3  mass 9.21 g (PLA)
$ sketchbillet_cli run --open parts.sb feature.add_boolean operation=intersect a=Box1 b=Cylinder1
parts: 3 steps
  Box1         ok  volume 9000.00 mm^3
  Cylinder1    ok  volume 6283.19 mm^3
  Intersect1   ok  volume 1570.80 mm^3  mass 1.95 g (PLA)
```

The Boolean step uses up `a` and `b`: they stay in the design (you can still
change them), but only the combined body is a finished body.

## feature.add_move

Turns a body about a line, then slides it. The body keeps its size and shape, and
the step it moves is used up, like the bodies a Boolean combines. See
[Moving bodies](../user-guide/moving.md).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `body` | step name | yes | The step whose body is moved |
| `by` | x,y,z (mm) | no | How far to slide it. Default `0,0,0` |
| `turn` | number (degrees) | no | How far to turn it first, counterclockwise looking down the axis. Default `0` |
| `axis` | x,y,z | no | The direction of the line it turns about. Default `0,0,1` (up) |
| `about` | x,y,z (mm) | no | A point on that line. Default `0,0,0` |
| `copy` | `true` or `false` | no | `true` keeps the body where it is and adds a moved copy that follows it when it changes: a [linked copy](../user-guide/moving.md#linked-copies). Default `false` |
| `name` | text | no | Step name. Default `Move1`, `Move2`, ..., or `Copy1`, `Copy2`, ... for a copy |

<!-- cli-example -->
```console
$ sketchbillet_cli demo demo.sb
wrote demo.sb
$ sketchbillet_cli run --open demo.sb --save demo.sb feature.add_move body=Tag by=10,0,0 turn=90 about=30,15,0
Demo tag: 4 steps
  Plate        ok  volume 7200.00 mm^3
  Hole         ok  volume 117.81 mm^3
  Tag          ok  volume 7121.46 mm^3
  Move1        ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
wrote demo.sb
```

With `copy=true`, the body stays where it is and a copy is moved. Here, Move1
stays, and Copy1 is a copy of it 40 mm along y. Both are finished bodies, so both
show a mass:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open demo.sb feature.add_move body=Move1 by=0,40,0 copy=true
Demo tag: 5 steps
  Plate        ok  volume 7200.00 mm^3
  Hole         ok  volume 117.81 mm^3
  Tag          ok  volume 7121.46 mm^3
  Move1        ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
  Copy1        ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
```

Turning about an axis of `0,0,0` fails, with a message saying how to fix it:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open demo.sb feature.add_move body=Move1 turn=45 axis=0,0,0
Demo tag: 5 steps
  Plate        ok  volume 7200.00 mm^3
  Hole         ok  volume 117.81 mm^3
  Tag          ok  volume 7121.46 mm^3
  Move1        ok  volume 7121.46 mm^3
  Move2        failed
    error [kernel.move.axis]: The axis to turn about can't be 0, 0, 0. Give it a direction, like 0, 0, 1 to turn around an up-and-down line.
```

## feature.rename

Gives a step a new name. Steps that use it keep working, because they point at
the step itself, not its name.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `feature` | step name | yes | The step to rename |
| `name` | text | yes | Its new name. No other step may have it |

<!-- cli-example -->
```console
$ sketchbillet_cli run --save tag.sb feature.add_box size=60,30,4
tag: 1 step
  Box1         ok  volume 7200.00 mm^3  mass 8.93 g (PLA)
wrote tag.sb
$ sketchbillet_cli run --open tag.sb --save tag.sb feature.rename feature=Box1 name=Plate
tag: 1 step
  Plate        ok  volume 7200.00 mm^3  mass 8.93 g (PLA)
wrote tag.sb
```

Two steps can't have the same name:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli demo demo.sb
wrote demo.sb
$ sketchbillet_cli run --open demo.sb feature.rename feature=Hole name=Plate
error [feature.name_taken]: Another step is already called Plate. Pick a different name.
```

## feature.delete

Deletes a step. A step that other steps use can't be deleted; delete those first.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `feature` | step name | yes | The step to delete |

<!-- cli-example -->
```console
$ sketchbillet_cli run --save scrap.sb feature.add_box size=10,10,10
scrap: 1 step
  Box1         ok  volume 1000.00 mm^3  mass 1.24 g (PLA)
wrote scrap.sb
$ sketchbillet_cli run --open scrap.sb --save scrap.sb feature.delete feature=Box1
scrap: 0 steps
wrote scrap.sb
```

A step that another step uses can't be deleted. In the [demo tag](demo.md), `Tag`
cuts `Hole` out of `Plate`:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli demo demo.sb
wrote demo.sb
$ sketchbillet_cli run --open demo.sb feature.delete feature=Plate
error [feature.in_use]: Plate is used by Tag. Delete or change Tag first.
```

## feature.duplicate

Copies a step, and every step it uses, as new steps at the end of the design.
The copies get new names (the next free number) and have the same sizes and
positions, so they sit exactly on top of the originals until you change them.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `feature` | step name | yes | The step to copy |

In the [demo tag](demo.md), `Tag` cuts `Hole` out of `Plate`, so duplicating
`Tag` copies all three. The copied `Tag1` cuts `Hole1` out of `Plate1`; changing
the copies never changes the originals.

<!-- cli-example -->
```console
$ sketchbillet_cli demo demo.sb
wrote demo.sb
$ sketchbillet_cli run --open demo.sb --save demo.sb feature.duplicate feature=Tag
Demo tag: 6 steps
  Plate        ok  volume 7200.00 mm^3
  Hole         ok  volume 117.81 mm^3
  Tag          ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
  Plate1       ok  volume 7200.00 mm^3
  Hole1        ok  volume 117.81 mm^3
  Tag1         ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
wrote demo.sb
```

## feature.unlink

Turns a [linked copy](../user-guide/moving.md#linked-copies) into a copy of its
own. It gets copies of the steps that make the original, put just before it and
named like [duplicates](#featureduplicate), and it becomes a plain move of those.
It stays where it is and looks the same, but now changing the original leaves it
alone, and changing its own steps leaves the original alone. Steps built on the
copy, like a hole drilled in it, keep working.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `feature` | step name | yes | The linked copy |

In the [demo tag](demo.md), Copy1 is a linked copy of the tag, 40 mm along y.
Unlinking it gives it its own `Plate1`, `Hole1` and `Tag1`:

<!-- cli-example -->
```console
$ sketchbillet_cli demo demo.sb
wrote demo.sb
$ sketchbillet_cli run --open demo.sb --save demo.sb feature.add_move body=Tag by=0,40,0 copy=true
Demo tag: 4 steps
  Plate        ok  volume 7200.00 mm^3
  Hole         ok  volume 117.81 mm^3
  Tag          ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
  Copy1        ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
wrote demo.sb
$ sketchbillet_cli run --open demo.sb --save demo.sb feature.unlink feature=Copy1
Demo tag: 7 steps
  Plate        ok  volume 7200.00 mm^3
  Hole         ok  volume 117.81 mm^3
  Tag          ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
  Plate1       ok  volume 7200.00 mm^3
  Hole1        ok  volume 117.81 mm^3
  Tag1         ok  volume 7121.46 mm^3
  Copy1        ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
wrote demo.sb
```

Now making the original plate 80 mm long changes only the original tag:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open demo.sb feature.set_value feature=Plate setting=size_x value=80
Demo tag: 7 steps
  Plate        ok  volume 9600.00 mm^3
  Hole         ok  volume 117.81 mm^3
  Tag          ok  volume 9521.46 mm^3  mass 11.81 g (PLA)
  Plate1       ok  volume 7200.00 mm^3
  Hole1        ok  volume 117.81 mm^3
  Tag1         ok  volume 7121.46 mm^3
  Copy1        ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
```

Only a linked copy can be unlinked:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open demo.sb feature.unlink feature=Tag
error [unlink.not_linked]: Tag isn't a linked copy, so there's nothing to unlink. Pick a linked copy (a step made with Modify > Linked Copy).
```

## feature.import

Adds a part made in another program, from a STEP (`.step` or `.stp`), STL or 3MF
file, as a new body: an **Import** step. Steps after it can build on it like any
body: cut holes in it, sketch on its faces, join things to it. See
[Importing parts](../user-guide/importing.md).

A copy of the file goes into the design, so the design opens anywhere, even
where the file isn't. A STEP part is exact. An STL or 3MF file is triangles: it's
made into a solid whose flat areas are one face each, so a box has six faces to
sketch on, and a round hole is many narrow flat strips.

STEP and 3MF files say their unit, so the part comes in at its real size. STL
files don't: give `unit=in` for one made in inches.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `file` | text | yes | The file, like `bracket.step`, `knob.stl` or `case.3mf` |
| `unit` | `mm`, `cm`, `m`, `in` or `ft` | no | For STL files only: the unit their numbers are in. Default `mm` |
| `name` | text | no | Its name. Default the file's name without its ending, like `bracket` |

`sketchbillet_cli demo` can write the demo tag as a STEP file, as another
program would. Import it, then cut a second hole in it:

<!-- cli-example -->
```console
$ sketchbillet_cli demo tag.step
volume: 7121.46 mm^3
wrote tag.step
$ sketchbillet_cli run --save strap.sb feature.import file=tag.step
strap: 1 step
  tag          ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
wrote strap.sb
$ sketchbillet_cli run --open strap.sb --save strap.sb feature.add_cylinder base=51,15,-1 radius=2.5 height=6
strap: 2 steps
  tag          ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
  Cylinder1    ok  volume 117.81 mm^3  mass 0.15 g (PLA)
wrote strap.sb
$ sketchbillet_cli run --open strap.sb --save strap.sb feature.add_boolean operation=cut a=tag b=Cylinder1 name=Strap
strap: 3 steps
  tag          ok  volume 7121.46 mm^3
  Cylinder1    ok  volume 117.81 mm^3
  Strap        ok  volume 7042.92 mm^3  mass 8.73 g (PLA)
wrote strap.sb
```

The same tag as an STL file, made by `demo` as a slicer would get it. Its hole is
36 narrow flat faces, so it has a little more plastic than the exact one:

<!-- cli-example -->
```console
$ sketchbillet_cli demo tag.stl
volume: 7121.46 mm^3
wrote tag.stl
$ sketchbillet_cli run --open strap.sb feature.import file=tag.stl name=Mesh
strap: 4 steps
  tag          ok  volume 7121.46 mm^3
  Cylinder1    ok  volume 117.81 mm^3
  Strap        ok  volume 7042.92 mm^3  mass 8.73 g (PLA)
  Mesh         ok  volume 7121.86 mm^3  mass 8.83 g (PLA)
```

An STL file made in inches comes in 25.4 times too small, unless you say so:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open strap.sb feature.import file=tag.stl unit=in name=Big
strap: 4 steps
  tag          ok  volume 7121.46 mm^3
  Cylinder1    ok  volume 117.81 mm^3
  Strap        ok  volume 7042.92 mm^3  mass 8.73 g (PLA)
  Big          ok  volume 116706346.42 mm^3  mass 144715.87 g (PLA)
```

Other kinds of file can't be imported:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open strap.sb feature.import file=tag.obj
error [import.format]: SketchBillet can import STEP (.step or .stp), STL and 3MF files, so it can't import tag.obj. Export the part from the other program as one of those.
```

## feature.reload_import

Reads an imported part's file again, from where it was imported, after it was
changed in the other program. Steps built on it follow the new part. Undo puts
the old one back.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `feature` | step name | yes | The Import step, like `tag` |

Here the tag in `tag.step` is made again as the plain plate, with no hole, and read again:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save plate.sb feature.add_box size=60,30,4 name=Plate
plate: 1 step
  Plate        ok  volume 7200.00 mm^3  mass 8.93 g (PLA)
wrote plate.sb
$ sketchbillet_cli open plate.sb --export tag.step
plate: 1 step
  Plate        ok  volume 7200.00 mm^3  mass 8.93 g (PLA)
wrote tag.step
$ sketchbillet_cli run --open strap.sb feature.reload_import feature=tag
strap: 3 steps
  tag          ok  volume 7200.00 mm^3
  Cylinder1    ok  volume 117.81 mm^3
  Strap        ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
```

If the file isn't where it was any more, it says where it looked; the design
keeps its own copy of the part, so it still opens and builds. Only an Import step
has a file to read again:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open strap.sb feature.reload_import feature=Strap
error [import.not_import]: Strap isn't an imported part, so there's no file to read again. Pick an Import step.
```

## feature.set_color

Picks the color a step's body is drawn in, in the viewer and in 3MF files. It
changes only how the body looks, not its material, so the mass and cost stay the
same. A body with no color of its own is its material's color. A union, cut or
intersect with no color or material of its own takes the color of its first body,
`a` (see [Materials](../user-guide/materials.md#a-color-for-each-body)).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `feature` | step name | yes | The step |
| `color` | text | yes | The color as `#` and six digits or letters a to f (red, green and blue), like `#d03030` for red. Leave it empty (`color=`) to use the material's color again |

The demo tag in red: `Tag` cuts the hole out of `Plate`, so it's red too.

<!-- cli-example -->
```console
$ sketchbillet_cli demo tag.sb
wrote tag.sb
$ sketchbillet_cli run --open tag.sb --save tag.sb feature.set_color feature=Plate color=#d03030
Demo tag: 3 steps
  Plate        ok  volume 7200.00 mm^3
  Hole         ok  volume 117.81 mm^3
  Tag          ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
wrote tag.sb
```

A color written another way is refused:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli demo tag.sb
wrote tag.sb
$ sketchbillet_cli run --open tag.sb feature.set_color feature=Plate color=red
error [feature.color]: SketchBillet can't read the color red. Write it as # and six digits or letters a to f, like #d03030 for red, or leave it empty to use the material's color.
```

## feature.set_material

Picks what a step's body is made of. The material sets the body's mass, weight,
material cost and its color in the viewer. A body with no material picked is
**PLA**. A union, cut or intersect with no material of its own takes the material
of its first body, `a` (see [Materials](../user-guide/materials.md)).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `feature` | step name | yes | The step |
| `material` | text | yes | A material's name, like `PLA` or `"Aluminum 6061"` (upper or lower case). [`sketchbillet_cli materials`](materials.md) lists them. Leave it empty (`material=`) to go back to the material the step gets by default |

The demo tag in aluminum instead of PLA: `Tag` cuts the hole out of `Plate`, so it
takes `Plate`'s material.

<!-- cli-example -->
```console
$ sketchbillet_cli demo tag.sb
wrote tag.sb
$ sketchbillet_cli run --open tag.sb --save tag.sb feature.set_material feature=Plate material="Aluminum 6061"
Demo tag: 3 steps
  Plate        ok  volume 7200.00 mm^3
  Hole         ok  volume 117.81 mm^3
  Tag          ok  volume 7121.46 mm^3  mass 19.23 g (Aluminum 6061)
wrote tag.sb
```

A material SketchBillet doesn't know is refused:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli demo tag.sb
wrote tag.sb
$ sketchbillet_cli run --open tag.sb feature.set_material feature=Plate material=gold
error [material.unknown]: There is no material called gold. See the list with sketchbillet_cli materials, or add your own with material.define.
```

## feature.set_value

Changes one of a step's numbers, like how far an extrude goes or a box's size.
Give it a number, or a formula that uses [parameters](#parameterset): then the
number follows the parameters when they change. `sketchbillet_cli` lists a number that
comes from a formula under its step, with what it works out to.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `feature` | step name | yes | The step |
| `setting` | text | yes | Which number (see below) |
| `value` | number | `value` or `formula` | Its new number: mm, or degrees for `angle`. This replaces a formula it had |
| `formula` | text | `value` or `formula` | A formula with units, like `wall * 4` or `30 deg` |

| Step | Its numbers |
| --- | --- |
| Extrude | `distance` |
| Box | `size_x`, `size_y`, `size_z` (more than 0), `corner_x`, `corner_y`, `corner_z` |
| Cylinder | `radius`, `height` (more than 0), `base_x`, `base_y`, `base_z` |
| Move | `offset_x`, `offset_y`, `offset_z`, `center_x`, `center_y`, `center_z`, and `angle` (an angle) |
| Fillet | `radius` (more than 0) |
| Chamfer | `distance` (more than 0) |

A plate that's 4 walls thick:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save plate.sb parameter.set name=wall value="3 mm"
plate: 0 steps
Parameters:
  wall = 3 mm
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb feature.add_box size=40,20,5
plate: 1 step
  Box1         ok  volume 4000.00 mm^3  mass 4.96 g (PLA)
Parameters:
  wall = 3 mm
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb feature.set_value feature=Box1 setting=size_z formula="wall * 4"
plate: 1 step
  Box1         ok  volume 9600.00 mm^3  mass 11.90 g (PLA)
    size_z = wall * 4  (12 mm)
Parameters:
  wall = 3 mm
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb parameter.set name=wall value="2 mm"
plate: 1 step
  Box1         ok  volume 6400.00 mm^3  mass 7.94 g (PLA)
    size_z = wall * 4  (8 mm)
Parameters:
  wall = 2 mm
wrote plate.sb
```

Each step has only its own numbers, and a size must be more than 0 mm:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open plate.sb feature.set_value feature=Box1 setting=radius value=3
error [feature.number]: Box1 has no number called radius. Its numbers are: corner_x, corner_y, corner_z, size_x, size_y and size_z.
```

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open plate.sb parameter.set name=wall value="0 mm"
error [parameter.breaks]: Changing wall to 0 mm would stop size_z in Box1 working: size_z in Box1 would be 0 mm (wall * 4), but it must be more than 0 mm.
```

## feature.slide

Slides a body by a distance along x, y and z: what dragging its arrows in the
desktop app does (see [Dragging a body](../user-guide/moving.md#dragging-a-body)).
A box moves its corner, a cylinder its base, and a Move step slides further.
Any other body gets a new Move step at the end of the design.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `feature` | step name | yes | The body's step |
| `by` | `x,y,z` | yes | How far, in mm |

A box slides by changing its corner:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save s.sb feature.add_box size=20,10,5
s: 1 step
  Box1         ok  volume 1000.00 mm^3  mass 1.24 g (PLA)
wrote s.sb
$ sketchbillet_cli run --open s.sb --save s.sb feature.slide feature=Box1 by=15,0,0
s: 1 step
  Box1         ok  volume 1000.00 mm^3  mass 1.24 g (PLA)
wrote s.sb
```

The demo tag is a cut, so sliding it adds a Move step:

<!-- cli-example -->
```console
$ sketchbillet_cli demo tag.sb
wrote tag.sb
$ sketchbillet_cli run --open tag.sb --save tag.sb feature.slide feature=Tag by=0,0,10
Demo tag: 4 steps
  Plate        ok  volume 7200.00 mm^3
  Hole         ok  volume 117.81 mm^3
  Tag          ok  volume 7121.46 mm^3
  Move1        ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
wrote tag.sb
```

A body that a later step uses can't slide on its own:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open tag.sb feature.slide feature=Tag by=5,0,0
error [slide.used]: Tag is used by Move1, so moving it alone would leave Move1 behind. Move Move1 instead.
```

## feature.suppress

Turns steps off, so they aren't built, or back on. Nothing is deleted: a step
that's off keeps all its numbers. A step that uses a step that's off is
`blocked` until that step is on again. Turning several steps off or on is one
undo step.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `steps` | step names | yes | The steps, separated by commas, like `Box1,Hole` |
| `off` | true or false | no | `true` (the default) turns them off; `false` turns them back on |

In the [demo tag](demo.md), turning off `Hole` blocks `Tag`, which cuts it out of
`Plate`. Because a step is blocked, `sketchbillet_cli` ends with exit code 1, but the design
is still saved:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli demo demo.sb
wrote demo.sb
$ sketchbillet_cli run --open demo.sb --save demo.sb feature.suppress steps=Hole
Demo tag: 3 steps
  Plate        ok  volume 7200.00 mm^3
  Hole         off
  Tag          blocked
    error [feature.blocked]: This step uses Hole, which is turned off. Turn Hole back on, or change this step.
wrote demo.sb
```

Turn it back on with `off=false`:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open demo.sb --save demo.sb feature.suppress steps=Hole off=false
Demo tag: 3 steps
  Plate        ok  volume 7200.00 mm^3
  Hole         ok  volume 117.81 mm^3
  Tag          ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
wrote demo.sb
```

Steps that are already that way can't be changed again:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open demo.sb feature.suppress steps=Plate,Hole off=false
error [feature.already_on]: Those steps are already turned on.
```

## feature.reference

Keeps bodies only for reference: to sketch on, measure or design around, like a
phone a case must fit. A reference body is drawn see-through, and the feature
tree says `reference`. It has no mass, and it's left out of exports, printing,
the parts list and overlap checks. Its faces can still be picked, to sketch on or
measure. Changing several steps is one undo step.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `steps` | step names | yes | The steps that make the bodies, separated by commas, like `Phone,Box1` |
| `on` | true or false | no | `true` (the default) keeps them for reference; `false` makes them bodies again |

Here a 70 x 140 x 8 mm phone sits in the pocket of a tray. Kept for reference,
the phone has no mass, so the design's one body is the tray, and that's what
Export writes:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save case.sb feature.add_box name=Phone size=70,140,8 corner=0,0,2
case: 1 step
  Phone        ok  volume 78400.00 mm^3  mass 97.22 g (PLA)
wrote case.sb
$ sketchbillet_cli run --open case.sb --save case.sb feature.add_box name=Case size=80,150,10 corner=-5,-5,0
case: 2 steps
  Phone        ok  volume 78400.00 mm^3  mass 97.22 g (PLA)
  Case         ok  volume 120000.00 mm^3  mass 148.80 g (PLA)
wrote case.sb
$ sketchbillet_cli run --open case.sb --save case.sb feature.add_box name=Pocket size=70,140,10 corner=0,0,2
case: 3 steps
  Phone        ok  volume 78400.00 mm^3  mass 97.22 g (PLA)
  Case         ok  volume 120000.00 mm^3  mass 148.80 g (PLA)
  Pocket       ok  volume 98000.00 mm^3  mass 121.52 g (PLA)
wrote case.sb
$ sketchbillet_cli run --open case.sb --save case.sb feature.add_boolean operation=cut a=Case b=Pocket name=Tray
case: 4 steps
  Phone        ok  volume 78400.00 mm^3  mass 97.22 g (PLA)
  Case         ok  volume 120000.00 mm^3
  Pocket       ok  volume 98000.00 mm^3
  Tray         ok  volume 41600.00 mm^3  mass 51.58 g (PLA)
wrote case.sb
$ sketchbillet_cli run --open case.sb --save case.sb feature.reference steps=Phone
case: 4 steps
  Phone        ok  volume 78400.00 mm^3  for reference
  Case         ok  volume 120000.00 mm^3
  Pocket       ok  volume 98000.00 mm^3
  Tray         ok  volume 41600.00 mm^3  mass 51.58 g (PLA)
wrote case.sb
```

A step that uses the body up, like a Union, makes an ordinary body. Make it a
body again with `on=false`:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open case.sb feature.reference steps=Phone on=false
case: 4 steps
  Phone        ok  volume 78400.00 mm^3  mass 97.22 g (PLA)
  Case         ok  volume 120000.00 mm^3
  Pocket       ok  volume 98000.00 mm^3
  Tray         ok  volume 41600.00 mm^3  mass 51.58 g (PLA)
```

A body that's for reference already can't be changed again. Neither can a sketch
or a plane, which makes no body:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open case.sb feature.reference steps=Phone
error [feature.already_reference]: Phone is already for reference only.
```

## folder.add

Puts steps into a folder, to keep the feature tree tidy. A folder never changes
what's built. The steps must be next to each other in the tree, and a step can
only be in one folder. `sketchbillet_cli` shows a folder's name with a `/` after it, and its
steps indented under it.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `steps` | step names | yes | The steps, separated by commas, like `Plate,Hole` |
| `name` | text | no | The folder's name. Default `Folder1`, `Folder2`, ... No two folders may share a name |

<!-- cli-example -->
```console
$ sketchbillet_cli demo demo.sb
wrote demo.sb
$ sketchbillet_cli run --open demo.sb --save demo.sb folder.add steps=Plate,Hole name=Parts
Demo tag: 3 steps
  Parts/
    Plate      ok  volume 7200.00 mm^3
    Hole       ok  volume 117.81 mm^3
  Tag          ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
wrote demo.sb
```

Steps with another step between them can't share a folder:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli demo demo.sb
wrote demo.sb
$ sketchbillet_cli run --open demo.sb folder.add steps=Plate,Tag
error [folder.not_together]: Only steps next to each other in the feature tree can go in one folder. Pick steps with no other steps between them.
```

## folder.rename

Gives a folder a new name.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `folder` | folder name | yes | The folder to rename |
| `name` | text | yes | Its new name. No other folder may have it |

<!-- cli-example -->
```console
$ sketchbillet_cli demo demo.sb
wrote demo.sb
$ sketchbillet_cli run --open demo.sb --save demo.sb folder.add steps=Plate,Hole
Demo tag: 3 steps
  Folder1/
    Plate      ok  volume 7200.00 mm^3
    Hole       ok  volume 117.81 mm^3
  Tag          ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
wrote demo.sb
$ sketchbillet_cli run --open demo.sb --save demo.sb folder.rename folder=Folder1 name=Parts
Demo tag: 3 steps
  Parts/
    Plate      ok  volume 7200.00 mm^3
    Hole       ok  volume 117.81 mm^3
  Tag          ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
wrote demo.sb
```

## folder.delete

Removes a folder. Its steps stay, back at the top of the tree.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `folder` | folder name | yes | The folder to remove |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open demo.sb --save demo.sb folder.delete folder=Parts
Demo tag: 3 steps
  Plate        ok  volume 7200.00 mm^3
  Hole         ok  volume 117.81 mm^3
  Tag          ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
wrote demo.sb
```

## timeline.rollback

Moves the **rollback marker**. The steps after it are kept, but not built, so you
see the part as it was then. A new step goes in at the marker, not at the end;
steps after it that used the same body use the new step instead. The marker is
saved with the design. See [The timeline](../user-guide/timeline.md).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `after` | step name | one of these | The step the marker goes just after, like `Box1` |
| `to` | `start` or `end` | one of these | Before the first step, or the end (every step built) |

A tray: a box 40 × 30 × 20 mm, shelled with its top (face 6) open. Roll back to
just after Box1, and the shell isn't built:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save tray.sb feature.add_box size=40,30,20
tray: 1 step
  Box1         ok  volume 24000.00 mm^3  mass 29.76 g (PLA)
wrote tray.sb
$ sketchbillet_cli run --open tray.sb --save tray.sb feature.add_shell body=Box1 faces=6
tray: 2 steps
  Box1         ok  volume 24000.00 mm^3
  Shell1       ok  volume 7152.00 mm^3  mass 8.87 g (PLA)
wrote tray.sb
$ sketchbillet_cli run --open tray.sb --save tray.sb timeline.rollback after=Box1
tray: 2 steps
  Box1         ok  volume 24000.00 mm^3  mass 29.76 g (PLA)
  -- rolled back to here: the steps below aren't built --
  Shell1       rolled back
wrote tray.sb
```

Round the box's four upright edges (5 to 8) now, and the fillet goes in before
the shell, which now hollows the rounded box:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open tray.sb --save tray.sb feature.add_fillet body=Box1 edges=5,6,7,8 radius=5
tray: 3 steps
  Box1         ok  volume 24000.00 mm^3
  Fillet1      ok  volume 23570.80 mm^3  mass 29.23 g (PLA)
  -- rolled back to here: the steps below aren't built --
  Shell1       rolled back
wrote tray.sb
$ sketchbillet_cli run --open tray.sb --save tray.sb timeline.rollback to=end
tray: 3 steps
  Box1         ok  volume 24000.00 mm^3
  Fillet1      ok  volume 23570.80 mm^3
  Shell1       ok  volume 6861.86 mm^3  mass 8.51 g (PLA)
wrote tray.sb
```

Check it by hand. Each 5 mm rounding takes 25 − 25π/4 = 5.37 mm² off the box's
outline, 20 mm tall: 24000 − 4 × 5.37 × 20 = 23570.80 mm³. Inside, the corners
are rounded to 3 mm (5 mm less the 2 mm wall): (36 × 26 − 4 × 1.93) × 18 =
16708.94 mm³, which leaves 6861.86 mm³.

The marker must go somewhere new:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open tray.sb timeline.rollback to=end
error [timeline.same]: The marker is already at the end.
```

## timeline.move

Moves a step to another place in the order. A step must come after the steps it
uses, and before the steps that use it. A step moved out of a folder leaves it;
one put between two steps of a folder joins it. The rollback marker stays after
the same step, so a step moved past it is rolled back.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `feature` | step name | yes | The step to move, like `Peg` |
| `before` | step name | one of these | Put it just before this step |
| `after` | step name | one of these | Or just after this step |
| `to` | `start` or `end` | one of these | Or first, or last |

Add a peg beside the tray, then move it to the start:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open tray.sb --save tray.sb feature.add_cylinder radius=4 height=10 base=60,0,0 name=Peg
tray: 4 steps
  Box1         ok  volume 24000.00 mm^3
  Fillet1      ok  volume 23570.80 mm^3
  Shell1       ok  volume 6861.86 mm^3  mass 8.51 g (PLA)
  Peg          ok  volume 502.65 mm^3  mass 0.62 g (PLA)
wrote tray.sb
$ sketchbillet_cli run --open tray.sb --save tray.sb timeline.move feature=Peg to=start
tray: 4 steps
  Peg          ok  volume 502.65 mm^3  mass 0.62 g (PLA)
  Box1         ok  volume 24000.00 mm^3
  Fillet1      ok  volume 23570.80 mm^3
  Shell1       ok  volume 6861.86 mm^3  mass 8.51 g (PLA)
wrote tray.sb
```

Shell1 uses Fillet1, so it can't go before it:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open tray.sb timeline.move feature=Shell1 before=Fillet1
error [timeline.order]: Shell1 uses Fillet1, so it has to come after Fillet1. Put it somewhere after Fillet1.
```

## feature.add_sketch

Adds an empty sketch: a flat drawing on a plane. Draw in it with the `sketch.`
commands below; see [Sketches](../user-guide/sketches.md). A sketch isn't a body:
it has no volume, and it's solved again every time the design rebuilds.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `plane` | `xy`, `xz` or `yz` | no | `xy` (the ground, the default), `xz` (standing, facing the front) or `yz` (standing, facing the right) |
| `body` | step name | no | To draw on a face of a body: the step that made the body, like `Extrude1` |
| `face` | face number | no | With `body`: which flat face, as [`sketchbillet_cli open <design.sb> --faces <body>`](open.md#a-bodys-edges-and-faces) numbers them |
| `on` | step name | no | To draw on a [construction plane](#featureadd_plane): its Plane step, like `Plane1`. The sketch moves with the plane |
| `name` | text | no | Step name. Default `Sketch1`, `Sketch2`, ... |

<!-- cli-example -->
```console
$ sketchbillet_cli run --save s.sb feature.add_sketch plane=xz
s: 1 step
  Sketch1      ok  empty
wrote s.sb
```

**On a face.** A sketch can be drawn on a flat face of a body instead, like the
top of a block, to put a boss or a hole there. It stays on the face: when the
block gets taller, the sketch (and what's made from it) moves up with the top.
The sketch's x and y are the design's x and y on a top face, so a circle at
20,10 is above the point 20,10 of the ground. See
[Sketching on a face](../user-guide/sketch-on-face.md).

<!-- cli-example -->
```console
$ sketchbillet_cli run --save top.sb feature.add_box size=40,20,10
top: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
wrote top.sb
$ sketchbillet_cli open top.sb --faces Box1
top: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
faces of Box1: 6
   1  flat        800.00 mm^2  at 20.00,10.00,0.00  bottom of Box1
   2  flat        400.00 mm^2  at 20.00,0.00,5.00  front side of Box1
   3  flat        200.00 mm^2  at 0.00,10.00,5.00  left side of Box1
   4  flat        200.00 mm^2  at 40.00,10.00,5.00  right side of Box1
   5  flat        400.00 mm^2  at 20.00,20.00,5.00  back side of Box1
   6  flat        800.00 mm^2  at 20.00,10.00,10.00  top of Box1
```

The top is face 6:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open top.sb --save top.sb feature.add_sketch body=Box1 face=6
top: 2 steps
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
  Sketch1      ok  empty
wrote top.sb
$ sketchbillet_cli run --open top.sb --save top.sb sketch.add_circle sketch=Sketch1 center=20,10 radius=5
top: 2 steps
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
  Sketch1      ok  1 circle, 0 constraints, free to move 3 ways
wrote top.sb
$ sketchbillet_cli run --open top.sb --save top.sb feature.add_extrude sketch=Sketch1 distance=8
top: 3 steps
  Box1         ok  volume 8000.00 mm^3
  Sketch1      ok  1 circle, 0 constraints, free to move 3 ways
  Extrude1     ok  volume 8628.32 mm^3  mass 10.70 g (PLA)
wrote top.sb
$ sketchbillet_cli open top.sb --sketch Sketch1
top: 3 steps
  Box1         ok  volume 8000.00 mm^3
  Sketch1      ok  1 circle, 0 constraints, free to move 3 ways
  Extrude1     ok  volume 8628.32 mm^3  mass 10.70 g (PLA)
Sketch1 (on top of Box1): free to move 3 ways
  Circle1        circle  center 20.00, 10.00  radius 5.00
closed shapes: 1
  shape 1  Circle1  area 78.54 mm^2
```

A sketch needs a flat face. A face number the body doesn't have says so:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open top.sb feature.add_sketch body=Box1 face=9
error: face must be a face number of Box1 from 1 to 6 (9 isn't one). To see them: sketchbillet_cli open <design.sb> --faces Box1
```

## sketch.add_point

Adds a point.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sketch` | step name | yes | The sketch |
| `at` | x,y (mm) | yes | Where |
| `construction` | true or false | no | `true` for helper geometry. Default `false` |
| `name` | text | no | Its name. Default `Point1`, `Point2`, ... |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open s.sb --save s.sb sketch.add_point sketch=Sketch1 at=5,5
s: 1 step
  Sketch1      ok  1 point, 0 constraints, free to move 2 ways
wrote s.sb
```

## sketch.add_line

Adds a straight line. Its points are `.start` and `.end`.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sketch` | step name | yes | The sketch |
| `from` | x,y (mm) | yes | Its first end |
| `to` | x,y (mm) | yes | Its second end |
| `construction` | true or false | no | `true` for helper geometry. Default `false` |
| `name` | text | no | Its name. Default `Line1`, `Line2`, ... |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open s.sb --save s.sb sketch.add_line sketch=Sketch1 from=0,0 to=40,0
s: 1 step
  Sketch1      ok  1 line, 1 point, 0 constraints, free to move 6 ways
wrote s.sb
```

## sketch.add_rectangle

Adds a rectangle: four lines between two opposite corners (`Line1` along the
first corner's side, then round), joined at the corners with `coincident` and
kept level and upright with `horizontal` and `vertical`. It can only move and
change size, so 2 dimensions and a `fix` make it fully constrained.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sketch` | step name | yes | The sketch |
| `from` | x,y (mm) | yes | One corner |
| `to` | x,y (mm) | yes | The opposite corner |
| `construction` | true or false | no | `true` for helper geometry. Default `false` |

A 40 × 20 mm plate, extruded 3 mm, is 2400 mm³:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save plate.sb feature.add_sketch
plate: 1 step
  Sketch1      ok  empty
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb sketch.add_rectangle sketch=Sketch1 from=0,0 to=40,20
plate: 1 step
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
wrote plate.sb
$ sketchbillet_cli run --open plate.sb feature.add_extrude sketch=Sketch1 distance=3
plate: 2 steps
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
  Extrude1     ok  volume 2400.00 mm^3  mass 2.98 g (PLA)
```

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open plate.sb sketch.add_rectangle sketch=Sketch1 from=0,0 to=40,0
error [sketch.rectangle]: A rectangle needs a width and a height: put the corners apart both left to right and up and down, like from=0,0 to=40,20.
```

## sketch.round_corner

Rounds the corner where two lines meet (a fillet): both lines are cut back, and
an arc joins them, tangent to both, with a `radius` dimension you can change
later with [`sketch.set_value`](#sketchset_value). The sharp corner stays as a
helper point on both lines, so constraints that were on the corner move to it,
and a line's `length` becomes the distance from its far end to it: sizes still
measure to the corner. The sketch can move just as many ways as before.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sketch` | step name | yes | The sketch |
| `at` | text | yes | The corner: a line's end that's joined to another line's end, like `Line1.end` |
| `radius` | number (mm) | yes | The arc's radius |

The 40 × 20 plate with all four corners rounded to 5 mm loses 4 × (25 − 25π/4)
= 21.46 mm² of area, so 3 mm thick it's (800 − 21.46) × 3 = 2335.62 mm³:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open plate.sb --save plate.sb sketch.round_corner sketch=Sketch1 at=Line1.end radius=5
plate: 1 step
  Sketch1      ok  4 lines, 1 arc, 1 point, 14 constraints, free to move 4 ways
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb sketch.round_corner sketch=Sketch1 at=Line2.end radius=5
plate: 1 step
  Sketch1      ok  4 lines, 2 arcs, 2 points, 20 constraints, free to move 4 ways
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb sketch.round_corner sketch=Sketch1 at=Line3.end radius=5
plate: 1 step
  Sketch1      ok  4 lines, 3 arcs, 3 points, 26 constraints, free to move 4 ways
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb sketch.round_corner sketch=Sketch1 at=Line4.end radius=5
plate: 1 step
  Sketch1      ok  4 lines, 4 arcs, 4 points, 32 constraints, free to move 4 ways
wrote plate.sb
$ sketchbillet_cli run --open plate.sb feature.add_extrude sketch=Sketch1 distance=3
plate: 2 steps
  Sketch1      ok  4 lines, 4 arcs, 4 points, 32 constraints, free to move 4 ways
  Extrude1     ok  volume 2335.62 mm^3  mass 2.90 g (PLA)
```

A radius has to fit on both lines:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --save rounded.sb feature.add_sketch
rounded: 1 step
  Sketch1      ok  empty
wrote rounded.sb
$ sketchbillet_cli run --open rounded.sb --save rounded.sb sketch.add_rectangle sketch=Sketch1 from=0,0 to=40,20
rounded: 1 step
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
wrote rounded.sb
$ sketchbillet_cli run --open rounded.sb sketch.round_corner sketch=Sketch1 at=Line1.end radius=25
error [sketch.round_corner]: A 25 mm radius doesn't fit that corner: it would cut back past the end of Line2. Use a radius under 20 mm.
```

## sketch.trim

Cuts away the piece of a line, circle or arc between the places nearest a point
where other lines, circles and arcs cross it, or from one of them to its end. The
cut end stays on whatever cut it (`point_on_line` or `point_on_circle`), so the
pieces stay joined. A line cut in the middle becomes two pieces kept in line; an
arc, two arcs of the same circle; a circle crossed in two places or more, an arc.
Something nothing crosses is deleted. Constraints on an end that's cut away go,
and so does a trimmed line's `length`.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sketch` | step name | yes | The sketch |
| `item` | text | yes | The line, circle or arc, like `Line1` |
| `near` | x,y (mm) | yes | A point on (or near) the piece to cut away |

A plate with a round tab: a 40 × 20 rectangle and a circle of radius 10 on its
right side. Trimming the circle inside the plate leaves the half that sticks
out, an arc. The plate's right side runs from one end of that arc to the other,
with nothing crossing it in between, so trimming it deletes it. That leaves one
outline, 800 + 50π = 957.08 mm², so 3 mm thick it's 2871.24 mm³:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save tab.sb feature.add_sketch
tab: 1 step
  Sketch1      ok  empty
wrote tab.sb
$ sketchbillet_cli run --open tab.sb --save tab.sb sketch.add_rectangle sketch=Sketch1 from=0,0 to=40,20
tab: 1 step
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
wrote tab.sb
$ sketchbillet_cli run --open tab.sb --save tab.sb sketch.add_circle sketch=Sketch1 center=40,10 radius=10
tab: 1 step
  Sketch1      ok  4 lines, 1 circle, 8 constraints, free to move 7 ways
wrote tab.sb
$ sketchbillet_cli run --open tab.sb --save tab.sb sketch.trim sketch=Sketch1 item=Circle1 near=30,10
tab: 1 step
  Sketch1      ok  4 lines, 1 arc, 10 constraints, free to move 7 ways
wrote tab.sb
$ sketchbillet_cli run --open tab.sb --save tab.sb sketch.trim sketch=Sketch1 item=Line2 near=40,10
tab: 1 step
  Sketch1      ok  3 lines, 1 arc, 7 constraints, free to move 8 ways
wrote tab.sb
$ sketchbillet_cli run --open tab.sb feature.add_extrude sketch=Sketch1 distance=3
tab: 2 steps
  Sketch1      ok  3 lines, 1 arc, 7 constraints, free to move 8 ways
  Extrude1     ok  volume 2871.24 mm^3  mass 3.56 g (PLA)
```

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open tab.sb sketch.trim sketch=Sketch1 item=Line9 near=0,0
error [sketch.not_found]: There's nothing called Line9 in this sketch.
```

## sketch.add_circle

Adds a circle. Its point is `.center`.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sketch` | step name | yes | The sketch |
| `center` | x,y (mm) | yes | Its center |
| `radius` | number (mm) | yes | Its radius |
| `construction` | true or false | no | `true` for helper geometry. Default `false` |
| `name` | text | no | Its name. Default `Circle1`, `Circle2`, ... |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open s.sb --save s.sb sketch.add_circle sketch=Sketch1 center=20,10 radius=4
s: 1 step
  Sketch1      ok  1 line, 1 circle, 1 point, 0 constraints, free to move 9 ways
wrote s.sb
```

## sketch.add_arc

Adds an arc: part of a circle, going counterclockwise from `start` to `end`. Its
points are `.start`, `.end` and `.center`.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sketch` | step name | yes | The sketch |
| `center` | x,y (mm) | yes | The center of its circle |
| `radius` | number (mm) | yes | Its radius |
| `start` | number (degrees) | no | Where it starts: 0 points right, 90 up. Default `0` |
| `end` | number (degrees) | no | Where it ends. Default `90` |
| `construction` | true or false | no | `true` for helper geometry. Default `false` |
| `name` | text | no | Its name. Default `Arc1`, `Arc2`, ... |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open s.sb --save s.sb sketch.add_arc sketch=Sketch1 center=40,10 radius=10 start=-90 end=90
s: 1 step
  Sketch1      ok  1 line, 1 circle, 1 arc, 1 point, 0 constraints, free to move 14 ways
wrote s.sb
```

## sketch.add_spline

Adds a spline: a smooth curve pulled towards its **control points** (poles), like
a bendy ruler held by pins. An open spline starts at its first control point and
ends at its last; the ones between pull the curve towards them without it going
through them. Or give it points to pass **through**, and SketchBillet works out the
control points. Its points are `.pole1`, `.pole2`, ... (and `.start` and `.end`,
the same as its first and last). See
[Splines](../user-guide/sketches.md#splines).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sketch` | step name | yes | The sketch |
| `poles` | x,y/x,y/... (mm) | this or `through` | Its control points, in order, split by `/` |
| `through` | x,y/x,y/... (mm) | this or `poles` | Points it passes through, in order. SketchBillet works out one control point for each |
| `degree` | whole number | no | How smooth: `1` (straight pieces) to `5`. Default `3`, or less with only 2 or 3 points. A spline needs one more control point than its degree |
| `closed` | true or false | no | `true` for a smooth loop with no ends. Default `false` |
| `construction` | true or false | no | `true` for helper geometry. Default `false` |
| `name` | text | no | Its name. Default `Spline1`, `Spline2`, ... |

An arch: a spline from (0, 0) up and over to (40, 0), closed by a line along the
bottom, then extruded 5 mm:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save arch.sb feature.add_sketch
arch: 1 step
  Sketch1      ok  empty
wrote arch.sb
$ sketchbillet_cli run --open arch.sb --save arch.sb sketch.add_spline sketch=Sketch1 poles=0,0/0,30/40,30/40,0
arch: 1 step
  Sketch1      ok  1 spline, 0 constraints, free to move 8 ways
wrote arch.sb
$ sketchbillet_cli run --open arch.sb --save arch.sb sketch.add_line sketch=Sketch1 from=40,0 to=0,0
arch: 1 step
  Sketch1      ok  1 line, 1 spline, 0 constraints, free to move 12 ways
wrote arch.sb
$ sketchbillet_cli run --open arch.sb --save arch.sb sketch.constrain sketch=Sketch1 kind=coincident on=Spline1.end,Line1.start
arch: 1 step
  Sketch1      ok  1 line, 1 spline, 1 constraint, free to move 10 ways
wrote arch.sb
$ sketchbillet_cli run --open arch.sb --save arch.sb feature.add_extrude sketch=Sketch1 distance=5
arch: 2 steps
  Sketch1      ok  1 line, 1 spline, 1 constraint, free to move 10 ways
  Extrude1     ok  volume 3600.00 mm^3  mass 4.46 g (PLA)
wrote arch.sb
```

A spline with 4 control points and degree 3 is a Bézier curve: the area under
this one is 3/5 of the 40 × 30 mm box around its points, 720 mm², so the volume
is 720 × 5 = 3600 mm³. The middle control points never touch the curve: its top
is 22.5 mm high, not 30.

A closed spline is a smooth loop, and a shape on its own, like a circle. Round
4 control points at the corners of a 30 × 20 mm box it makes a rounded rectangle
covering 61/90 of the box, 406.67 mm²:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save blob.sb feature.add_sketch
blob: 1 step
  Sketch1      ok  empty
wrote blob.sb
$ sketchbillet_cli run --open blob.sb --save blob.sb sketch.add_spline sketch=Sketch1 poles=0,0/30,0/30,20/0,20 closed=true
blob: 1 step
  Sketch1      ok  1 spline, 0 constraints, free to move 8 ways
wrote blob.sb
$ sketchbillet_cli run --open blob.sb feature.add_extrude sketch=Sketch1 distance=2
blob: 2 steps
  Sketch1      ok  1 spline, 0 constraints, free to move 8 ways
  Extrude1     ok  volume 813.33 mm^3  mass 1.01 g (PLA)
```

A spline through points goes exactly through each one. This one passes through
(0, 0), (20, 15) and (40, 0), so its top is 15 mm high. With 3 points its degree
is 2:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save hump.sb feature.add_sketch
hump: 1 step
  Sketch1      ok  empty
wrote hump.sb
$ sketchbillet_cli run --open hump.sb sketch.add_spline sketch=Sketch1 through=0,0/20,15/40,0
hump: 1 step
  Sketch1      ok  1 spline, 0 constraints, free to move 6 ways
```

Give `poles` or `through`, not both:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open arch.sb sketch.add_spline sketch=Sketch1 poles=0,0/1,1/2,0 through=0,0/1,1/2,0
error [sketch.spline_points]: Give a spline either its control points (poles=0,0/0,30/40,30/40,0) or points it passes through (through=0,0/20,15/40,0), not both.
```

A spline needs enough control points for its degree, and a control point it has:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open arch.sb sketch.add_spline sketch=Sketch1 poles=0,0/10,10/20,0 degree=3
error [sketch.spline_poles]: A spline of degree 3 needs at least 4 control points. Add more, or lower its degree.
```

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open arch.sb sketch.constrain sketch=Sketch1 kind=fix on=Spline1.pole9
error [sketch.on]: Spline1 has 4 control points: use Spline1.pole1 to Spline1.pole4. Fix needs one point, like on=Line1.start.
```

## sketch.set_spline

Changes a spline's degree, or turns it into a closed loop (or opens one). Its
control points stay where they are, so the curve changes shape.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sketch` | step name | yes | The sketch |
| `spline` | text | yes | The spline, like `Spline1` |
| `degree` | whole number | one of these | How smooth: `1` (straight pieces) to `5`. It needs one more control point than its degree |
| `closed` | true or false | one of these | `true` for a closed loop, `false` for a curve with two ends |

Degree 1 joins the control points with straight pieces, so the arch becomes three
sides of its 40 × 30 mm box, and the extrude grows to 40 × 30 × 5 = 6000 mm³:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open arch.sb sketch.set_spline sketch=Sketch1 spline=Spline1 degree=1
arch: 2 steps
  Sketch1      ok  1 line, 1 spline, 1 constraint, free to move 10 ways
  Extrude1     ok  volume 6000.00 mm^3  mass 7.44 g (PLA)
```

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open arch.sb sketch.set_spline sketch=Sketch1 spline=Spline1 degree=4
error [sketch.spline_poles]: A spline of degree 4 needs at least 5 control points. Add more, or lower its degree.
```

## sketch.set_weight

Changes how hard one control point pulls the curve. `1` is normal; a bigger
weight pulls the curve closer to that point, a smaller one lets it go.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sketch` | step name | yes | The sketch |
| `point` | text | yes | The control point, like `Spline1.pole2` |
| `weight` | number | yes | More than 0. `1` is normal |

Pulling harder on the arch's two top control points makes it fuller, so it
covers more of its box:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open arch.sb --save arch-full.sb sketch.set_weight sketch=Sketch1 point=Spline1.pole2 weight=3
arch: 2 steps
  Sketch1      ok  1 line, 1 spline, 1 constraint, free to move 10 ways
  Extrude1     ok  volume 3958.44 mm^3  mass 4.91 g (PLA)
wrote arch-full.sb
$ sketchbillet_cli run --open arch-full.sb sketch.set_weight sketch=Sketch1 point=Spline1.pole3 weight=3
arch: 2 steps
  Sketch1      ok  1 line, 1 spline, 1 constraint, free to move 10 ways
  Extrude1     ok  volume 4566.51 mm^3  mass 5.66 g (PLA)
```

## sketch.add_pole

Adds a control point to a spline, between two that are next to each other, so
you can shape it more finely. Constraints on the later control points stay on
the same points (their numbers go up by one).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sketch` | step name | yes | The sketch |
| `spline` | text | yes | The spline, like `Spline1` |
| `after` | whole number | yes | Which control point it goes after: `1` puts it between `pole1` and `pole2`. A closed spline can take one after its last |
| `at` | x,y (mm) | no | Where. Default halfway to the next control point |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open arch.sb --save arch5.sb sketch.add_pole sketch=Sketch1 spline=Spline1 after=2 at=20,40
arch: 2 steps
  Sketch1      ok  1 line, 1 spline, 1 constraint, free to move 12 ways
  Extrude1     ok  volume 5900.00 mm^3  mass 7.32 g (PLA)
wrote arch5.sb
```

## sketch.remove_pole

Removes one of a spline's control points, and the constraints on it.
Constraints on the later control points stay on the same points.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sketch` | step name | yes | The sketch |
| `point` | text | yes | The control point, like `Spline1.pole3` |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open arch5.sb sketch.remove_pole sketch=Sketch1 point=Spline1.pole3
arch: 2 steps
  Sketch1      ok  1 line, 1 spline, 1 constraint, free to move 10 ways
  Extrude1     ok  volume 3600.00 mm^3  mass 4.46 g (PLA)
```

A spline can't have fewer control points than its degree needs:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open arch.sb sketch.remove_pole sketch=Sketch1 point=Spline1.pole2
error [sketch.spline_poles]: Spline1 has only 4 control points, the fewest a spline of degree 3 can have. Lower its degree first (sketch.set_spline degree=2), or delete the whole spline.
```

## sketch.import_spline

Adds a spline made from a **file of points**: one point per line, x then y,
split by commas, spaces, tabs or semicolons, so a spreadsheet saved as CSV works.
A first line like `x,y` is skipped, `#` starts a comment, and a third number on a
line (z) is left out. SketchBillet remembers the file, so
[`sketch.reload_spline`](#sketchreload_spline) can read it again after it changes.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sketch` | step name | yes | The sketch |
| `file` | text | yes | The file of points, like `wave.csv` |
| `through` | true or false | no | `true`: the curve goes through every point; `false`: the points are its control points. Default `true` |
| `unit` | `mm`, `cm`, `m`, `in` or `ft` | no | The unit of the file's numbers. Default `mm` |
| `degree` | whole number | no | How smooth: `1` to `5`. Default `3`, or less with only 2 or 3 points |
| `closed` | true or false | no | `true` for a smooth loop with no ends. Default `false` |
| `construction` | true or false | no | `true` for helper geometry. Default `false` |
| `name` | text | no | Its name. Default `Spline1`, `Spline2`, ... |

[`wave.csv`](files/wave.csv) has 7 points of a wave 60 mm long. The spline goes
through all 7, so it has 7 control points:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save wave.sb feature.add_sketch
wave: 1 step
  Sketch1      ok  empty
wrote wave.sb
$ sketchbillet_cli run --open wave.sb --save wave.sb sketch.import_spline sketch=Sketch1 file=docs/cli/files/wave.csv
wave: 1 step
  Sketch1      ok  1 spline, 0 constraints, free to move 14 ways
wrote wave.sb
```

A line that isn't two numbers is named, so you can fix it. In
[`wave-typo.csv`](files/wave-typo.csv), `10` was typed with a letter O:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open wave.sb sketch.import_spline sketch=Sketch1 file=docs/cli/files/wave-typo.csv
error [sketch.points_file]: Line 4 of wave-typo.csv isn't 2 numbers (x and y): "20,1O". Fix that line, or put # at its start to skip it.
```

A file that isn't there:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open wave.sb sketch.import_spline sketch=Sketch1 file=nowhere.csv
error [sketch.points_file]: SketchBillet can't open nowhere.csv (looked for it at nowhere.csv). Check the file is there, and try again.
```

## sketch.reload_spline

Reads an imported spline's file again, so the spline follows changes you made to
the file (in a spreadsheet, say). Its degree and weights stay; constraints on
control points it doesn't have anymore are removed. Undo puts the old points back.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sketch` | step name | yes | The sketch |
| `spline` | text | yes | The imported spline, like `Spline1` |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open wave.sb sketch.reload_spline sketch=Sketch1 spline=Spline1
wave: 1 step
  Sketch1      ok  1 spline, 0 constraints, free to move 14 ways
```

Only an imported spline has a file to read:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open arch.sb sketch.reload_spline sketch=Sketch1 spline=Spline1
error [sketch.not_imported]: Spline1 wasn't imported from a file, so there's nothing to reload. Make one from a file with sketch.import_spline.
```

## sketch.constrain

Adds a constraint (`kind=horizontal`, `tangent`, ...) or a dimension
(`kind=length`, `radius`, ...). The [Sketches](../user-guide/sketches.md#constraints-and-dimensions)
page lists every kind and what it needs.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sketch` | step name | yes | The sketch |
| `kind` | `fix`, `coincident`, `horizontal`, `vertical`, `parallel`, `perpendicular`, `equal`, `point_on_line`, `point_on_circle`, `point_on_spline`, `midpoint`, `symmetric`, `tangent`, `smooth`, `distance`, `length`, `horizontal_distance`, `vertical_distance`, `radius`, `diameter`, `angle` | yes | What to keep true |
| `on` | text | yes | What it's on, separated by commas: `Line1`, or points like `Line1.end`, `Circle1.center`, `Spline1.pole2` (a spline's second control point), `Point1` |
| `value` | number | for dimensions | mm, or degrees for `angle` |
| `formula` | text | for dimensions, instead of `value` | A formula with units that may use [parameters](#parameterset), like `wall * 2` or `30 deg`. The dimension changes when they do |
| `name` | text | no | Its name. Default like `Horizontal1`, `Length1` |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open s.sb --save s.sb sketch.constrain sketch=Sketch1 kind=coincident on=Line1.end,Arc1.start
s: 1 step
  Sketch1      ok  1 line, 1 circle, 1 arc, 1 point, 1 constraint, free to move 12 ways
wrote s.sb
$ sketchbillet_cli run --open s.sb --save s.sb sketch.constrain sketch=Sketch1 kind=length on=Line1 value=40
s: 1 step
  Sketch1      ok  1 line, 1 circle, 1 arc, 1 point, 2 constraints, free to move 11 ways
wrote s.sb
```

Points need to say which point; lines and circles don't:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open s.sb sketch.constrain sketch=Sketch1 kind=coincident on=Line1,Arc1
error [sketch.on]: Line1 isn't a single point: say which of its points, like Line1.start or Line1.end.
```

`symmetric` keeps two points mirror images across a line: here a slanted line's
ends across a helper line through the middle. That turns the line square to the
helper line and centers it there, taking away 2 ways to move:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save sym.sb feature.add_sketch
sym: 1 step
  Sketch1      ok  empty
wrote sym.sb
$ sketchbillet_cli run --open sym.sb --save sym.sb sketch.add_line sketch=Sketch1 from=0,-20 to=0,20 construction=true
sym: 1 step
  Sketch1      ok  1 line, 0 constraints, free to move 4 ways
wrote sym.sb
$ sketchbillet_cli run --open sym.sb --save sym.sb sketch.add_line sketch=Sketch1 from=-15,5 to=12,8
sym: 1 step
  Sketch1      ok  2 lines, 0 constraints, free to move 8 ways
wrote sym.sb
$ sketchbillet_cli run --open sym.sb sketch.constrain sketch=Sketch1 kind=symmetric on=Line2.start,Line2.end,Line1
sym: 1 step
  Sketch1      ok  2 lines, 1 constraint, free to move 6 ways
```

Where a spline's end is joined to a line, arc or spline, `tangent` takes away the
corner, and `smooth` also makes them bend equally there. First they need joining:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --save join.sb feature.add_sketch
join: 1 step
  Sketch1      ok  empty
wrote join.sb
$ sketchbillet_cli run --open join.sb --save join.sb sketch.add_spline sketch=Sketch1 poles=0,0/0,30/40,30/40,0
join: 1 step
  Sketch1      ok  1 spline, 0 constraints, free to move 8 ways
wrote join.sb
$ sketchbillet_cli run --open join.sb --save join.sb sketch.add_line sketch=Sketch1 from=40,0 to=60,0
join: 1 step
  Sketch1      ok  1 line, 1 spline, 0 constraints, free to move 12 ways
wrote join.sb
$ sketchbillet_cli run --open join.sb sketch.constrain sketch=Sketch1 kind=tangent on=Spline1,Line1
error [sketch.constraint]: Tangent needs the two joined end to end: join an end of each with Coincident first.
```

Joined, the spline (which came straight down onto the line) turns to meet it
level, without a corner. Smooth takes 2 ways to move away: the direction and
the bend.

<!-- cli-example -->
```console
$ sketchbillet_cli run --open join.sb --save join.sb sketch.constrain sketch=Sketch1 kind=coincident on=Spline1.end,Line1.start
join: 1 step
  Sketch1      ok  1 line, 1 spline, 1 constraint, free to move 10 ways
wrote join.sb
$ sketchbillet_cli run --open join.sb sketch.constrain sketch=Sketch1 kind=smooth on=Spline1,Line1
join: 1 step
  Sketch1      ok  1 line, 1 spline, 2 constraints, free to move 8 ways
```

## sketch.set_value

Changes a dimension's number.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sketch` | step name | yes | The sketch |
| `constraint` | text | yes | The dimension, like `Length1` |
| `value` | number | `value` or `formula` | Its new number: mm, or degrees for an angle. This replaces a formula it had |
| `formula` | text | `value` or `formula` | A formula with units that may use [parameters](#parameterset), like `wall * 2 + 1 mm`. The dimension changes when they do |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open s.sb --save s.sb sketch.set_value sketch=Sketch1 constraint=Length1 value=30
s: 1 step
  Sketch1      ok  1 line, 1 circle, 1 arc, 1 point, 2 constraints, free to move 11 ways
wrote s.sb
```

With a formula, the dimension follows the parameters it uses. Here a plate's
width is 10 walls:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save plate.sb parameter.set name=wall value="4 mm"
plate: 0 steps
Parameters:
  wall = 4 mm
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb feature.add_sketch
plate: 1 step
  Sketch1      ok  empty
Parameters:
  wall = 4 mm
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb sketch.add_rectangle sketch=Sketch1 from=0,0 to=30,20
plate: 1 step
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
Parameters:
  wall = 4 mm
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb sketch.constrain sketch=Sketch1 kind=length on=Line1 value=30
plate: 1 step
  Sketch1      ok  4 lines, 9 constraints, free to move 3 ways
Parameters:
  wall = 4 mm
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb sketch.set_value sketch=Sketch1 constraint=Length1 formula="wall * 10"
plate: 1 step
  Sketch1      ok  4 lines, 9 constraints, free to move 3 ways
Parameters:
  wall = 4 mm
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb parameter.set name=wall value="5 mm"
plate: 1 step
  Sketch1      ok  4 lines, 9 constraints, free to move 3 ways
Parameters:
  wall = 5 mm
wrote plate.sb
$ sketchbillet_cli open plate.sb --sketch Sketch1
...
  Length1        length              Line1  50.00 mm = wall * 10
...
```

A dimension needs a length (or, for an angle, an angle), so a plain number is
refused:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open plate.sb sketch.set_value sketch=Sketch1 constraint=Length1 formula=12
error [dimension.units]: Length1 needs a length, like 20 mm or wall * 2, but 12 is a plain number. Give it a unit, like 12 mm.
```

So is a parameter change that would make a dimension impossible:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open plate.sb parameter.set name=wall value="-1 mm"
error [parameter.breaks]: Changing wall to -1 mm would stop Length1 in Sketch1 working: Length1 in Sketch1 would be -10 mm (wall * 10), but it must be more than 0 mm.
```

## sketch.delete

Deletes a line, circle, arc or point, and every constraint on it; or one
constraint.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sketch` | step name | yes | The sketch |
| `item` | text | yes | What to delete, like `Line1` or `Length1` |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open s.sb --save s.sb sketch.delete sketch=Sketch1 item=Line1
s: 1 step
  Sketch1      ok  1 circle, 1 arc, 1 point, 0 constraints, free to move 10 ways
wrote s.sb
```

## feature.add_extrude

Turns every closed shape of a sketch into a solid, by sweeping it straight out of
the sketch's plane. Holes in a shape go all the way through, and several shapes
make one body. The sketch stays as it is (it isn't a body), so changing it changes
the solid. See [Extrude](../user-guide/extrude.md).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sketch` | step name | yes | The sketch |
| `distance` | number (mm) | no | How far. Default `10` |
| `side` | `one`, `flip` or `both` | no | `one`: out of the sketch's front (up, for a sketch on XY); `flip`: the other way; `both`: half the distance each way. Default `one`, but `flip` for a cut from a sketch on a face (into the body) |
| `taper` | number (degrees) | no | How much the sides slope, less than 45 either way: more than 0 narrows it as it goes (a boss smaller at its top, a pocket narrowing as it goes in), less than 0 widens it. They slope from where it starts: the sketch, or the back end for `both`. Default `0`, straight |
| `operation` | `new`, `join` or `cut` | no | `new`: a body of its own; `join`: added to a body (a peg, a tab); `cut`: taken out of a body (a pocket, a hole). Default `join` for a [sketch on a face](#featureadd_sketch) of a body, otherwise `new` |
| `body` | step name | no | For `join` or `cut`: the body. Default the body the sketch is on |
| `name` | text | no | Step name. Default `Extrude1`, `Extrude2`, ... |

A 40 × 20 mm rectangle with a hole of radius 4 mm in it, extruded 5 mm into a plate:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save plate.sb feature.add_sketch
plate: 1 step
  Sketch1      ok  empty
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb sketch.add_line sketch=Sketch1 from=0,0 to=40,0
plate: 1 step
  Sketch1      ok  1 line, 0 constraints, free to move 4 ways
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb sketch.add_line sketch=Sketch1 from=40,0 to=40,20
plate: 1 step
  Sketch1      ok  2 lines, 0 constraints, free to move 8 ways
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb sketch.add_line sketch=Sketch1 from=40,20 to=0,20
plate: 1 step
  Sketch1      ok  3 lines, 0 constraints, free to move 12 ways
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb sketch.add_line sketch=Sketch1 from=0,20 to=0,0
plate: 1 step
  Sketch1      ok  4 lines, 0 constraints, free to move 16 ways
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb sketch.add_circle sketch=Sketch1 center=10,10 radius=4
plate: 1 step
  Sketch1      ok  4 lines, 1 circle, 0 constraints, free to move 19 ways
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb feature.add_extrude sketch=Sketch1 distance=5
plate: 2 steps
  Sketch1      ok  4 lines, 1 circle, 0 constraints, free to move 19 ways
  Extrude1     ok  volume 3748.67 mm^3  mass 4.65 g (PLA)
wrote plate.sb
```

That's (40 × 20 − π × 4²) × 5 = 3748.67 mm³. With `side=both` the plate sits
half above the sketch and half below:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open plate.sb feature.add_extrude sketch=Sketch1 distance=6 side=both name=Thick
plate: 3 steps
  Sketch1      ok  4 lines, 1 circle, 0 constraints, free to move 19 ways
  Extrude1     ok  volume 3748.67 mm^3  mass 4.65 g (PLA)
  Thick        ok  volume 4498.41 mm^3  mass 5.58 g (PLA)
```

A sketch with no closed shape can't be extruded; the message says which ends
aren't joined:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --save open.sb feature.add_sketch
open: 1 step
  Sketch1      ok  empty
wrote open.sb
$ sketchbillet_cli run --open open.sb --save open.sb sketch.add_line sketch=Sketch1 from=0,0 to=10,0
open: 1 step
  Sketch1      ok  1 line, 0 constraints, free to move 4 ways
wrote open.sb
$ sketchbillet_cli run --open open.sb feature.add_extrude sketch=Sketch1
open: 2 steps
  Sketch1      ok  1 line, 0 constraints, free to move 4 ways
  Extrude1     failed
    error [extrude.no_shape]: The sketch has no closed shape to extrude. These ends aren't joined: Line1's start, Line1's end. Join them so the lines go all the way round.
```

**Join and cut.** A pocket 4 mm deep in the top of a block: a rectangle
sketched on the top, cut into the block. A cut that misses the body (going the
wrong way, say) says so:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save pocket.sb feature.add_box size=40,20,10
pocket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
wrote pocket.sb
$ sketchbillet_cli run --open pocket.sb --save pocket.sb feature.add_sketch body=Box1 face=6
pocket: 2 steps
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
  Sketch1      ok  empty
wrote pocket.sb
$ sketchbillet_cli run --open pocket.sb --save pocket.sb sketch.add_rectangle sketch=Sketch1 from=10,5 to=30,15
pocket: 2 steps
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
wrote pocket.sb
$ sketchbillet_cli run --open pocket.sb --save pocket.sb feature.add_extrude sketch=Sketch1 distance=4 operation=cut
pocket: 3 steps
  Box1         ok  volume 8000.00 mm^3
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
  Extrude1     ok  volume 7200.00 mm^3  mass 8.93 g (PLA)
wrote pocket.sb
$ sketchbillet_cli run --open pocket.sb feature.add_extrude sketch=Sketch1 distance=4 operation=cut side=one
pocket: 4 steps
  Box1         ok  volume 8000.00 mm^3
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
  Extrude1     ok  volume 7200.00 mm^3
  Extrude2     ok  volume 7200.00 mm^3  mass 8.93 g (PLA)
    warning [extrude.cut_missed]: Extrude2 doesn't reach the body, so nothing was cut. Try Flip, to go into it, or a longer distance.
```

That's 8000 − 20 × 10 × 4 = 7200 mm³. To join or cut with a sketch on a base
plane, say which body:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --save pin.sb feature.add_box size=40,20,10
pin: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
wrote pin.sb
$ sketchbillet_cli run --open pin.sb --save pin.sb feature.add_sketch
pin: 2 steps
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
  Sketch1      ok  empty
wrote pin.sb
$ sketchbillet_cli run --open pin.sb --save pin.sb sketch.add_circle sketch=Sketch1 center=20,10 radius=3
pin: 2 steps
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
  Sketch1      ok  1 circle, 0 constraints, free to move 3 ways
wrote pin.sb
$ sketchbillet_cli run --open pin.sb feature.add_extrude sketch=Sketch1 operation=cut
error [extrude.no_body]: To cut, say which body with body=, like body=Box1, or draw the sketch on a face of the body.
```

<!-- cli-example -->
```console
$ sketchbillet_cli run --open pin.sb feature.add_extrude sketch=Sketch1 operation=cut body=Box1
pin: 3 steps
  Box1         ok  volume 8000.00 mm^3
  Sketch1      ok  1 circle, 0 constraints, free to move 3 ways
  Extrude1     ok  volume 7717.26 mm^3  mass 9.57 g (PLA)
```

## feature.add_revolve

Turns every closed shape of a sketch around a line in the sketch into a solid,
like a part made on a lathe: a washer, a knob, a wheel, a vase. The shapes may
touch the line but not cross it. Several shapes make one body. The sketch stays as
it is, so changing it changes the solid. See [Revolve](../user-guide/revolve.md).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sketch` | step name | yes | The sketch |
| `axis` | `x`, `y` or a line's name | no | The line to turn about: the sketch's `x` or `y` axis, or a line of the sketch, like `Line5` (a helper line, or a side of the shape). Default the sketch's helper line, if it has just one; otherwise `y` |
| `angle` | number (degrees) | no | How far to turn: more than 0, at most 360. Default `360`, all the way round |
| `side` | `one`, `flip` or `both` | no | Which way to turn, for less than 360: `one` the right-hand way about the axis (point your right thumb along it, and your fingers curl the way it turns), `flip` the other way, `both` half the angle each way. Default `one` |
| `operation` | `new`, `join` or `cut` | no | `new`: a body of its own; `join`: added to a body; `cut`: taken out of a body (a groove). Default `join` for a [sketch on a face](#featureadd_sketch) of a body, otherwise `new` |
| `body` | step name | no | For `join` or `cut`: the body. Default the body the sketch is on |
| `name` | text | no | Step name. Default `Revolve1`, `Revolve2`, ... |

A washer: a 5 × 2 mm rectangle, 5 mm from the sketch's y axis, turned all the
way round it:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save washer.sb feature.add_sketch
washer: 1 step
  Sketch1      ok  empty
wrote washer.sb
$ sketchbillet_cli run --open washer.sb --save washer.sb sketch.add_rectangle sketch=Sketch1 from=5,0 to=10,2
washer: 1 step
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
wrote washer.sb
$ sketchbillet_cli run --open washer.sb --save washer.sb feature.add_revolve sketch=Sketch1
washer: 2 steps
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
  Revolve1     ok  volume 471.24 mm^3  mass 0.58 g (PLA)
wrote washer.sb
```

That's π × (10² − 5²) × 2 = 471.24 mm³. A quarter of a turn, even on both sides
of the sketch:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open washer.sb feature.add_revolve sketch=Sketch1 angle=90 side=both name=Quarter
washer: 3 steps
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
  Revolve1     ok  volume 471.24 mm^3  mass 0.58 g (PLA)
  Quarter      ok  volume 117.81 mm^3  mass 0.15 g (PLA)
```

Turned about `Line4`, the rectangle's own left side (x = 5 mm), it makes a solid
disc 10 mm across instead:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open washer.sb feature.add_revolve sketch=Sketch1 axis=Line4 name=Disc
washer: 3 steps
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
  Revolve1     ok  volume 471.24 mm^3  mass 0.58 g (PLA)
  Disc         ok  volume 157.08 mm^3  mass 0.19 g (PLA)
```

A shape that crosses the line would turn through itself, so it's refused:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --save across.sb feature.add_sketch
across: 1 step
  Sketch1      ok  empty
wrote across.sb
$ sketchbillet_cli run --open across.sb --save across.sb sketch.add_rectangle sketch=Sketch1 from=-5,0 to=5,10
across: 1 step
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
wrote across.sb
$ sketchbillet_cli run --open across.sb feature.add_revolve sketch=Sketch1
across: 2 steps
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
  Revolve1     failed
    error [kernel.revolve.crosses]: The shape crosses the line it turns about, so it would turn through itself. Move the shape so it's all on one side of the line (it may touch it), or pick another axis.
```

**Cut a groove.** A rod 20 mm round and 20 mm long along y, with a groove 2 mm
deep and 4 mm wide cut round it 8 mm up:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save rod.sb feature.add_cylinder base=0,0,0 axis=0,1,0 radius=10 height=20
rod: 1 step
  Cylinder1    ok  volume 6283.19 mm^3  mass 7.79 g (PLA)
wrote rod.sb
$ sketchbillet_cli run --open rod.sb --save rod.sb feature.add_sketch
rod: 2 steps
  Cylinder1    ok  volume 6283.19 mm^3  mass 7.79 g (PLA)
  Sketch1      ok  empty
wrote rod.sb
$ sketchbillet_cli run --open rod.sb --save rod.sb sketch.add_rectangle sketch=Sketch1 from=8,8 to=12,12
rod: 2 steps
  Cylinder1    ok  volume 6283.19 mm^3  mass 7.79 g (PLA)
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
wrote rod.sb
$ sketchbillet_cli run --open rod.sb --save rod.sb feature.add_revolve sketch=Sketch1 operation=cut body=Cylinder1
rod: 3 steps
  Cylinder1    ok  volume 6283.19 mm^3
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
  Revolve1     ok  volume 5830.80 mm^3  mass 7.23 g (PLA)
wrote rod.sb
```

The groove takes π × (10² − 8²) × 4 = 452.39 mm³ out of the 6283.19 mm³ rod.

## feature.add_sweep

Carries every closed shape of one sketch along a path drawn in another sketch,
making a solid like a bent rod, a handle or a ring. The path is the other
sketch's lines, arcs and splines joined end to end (helper lines are left out),
or one circle for a ring. It starts on the shapes' sketch plane, usually at the
shapes, and leaves it; it may be drawn from either end. (A path that starts
beside the shapes carries them along its shape from where they are.) The shapes keep their angle to
the path as it bends. Without a `path`, the shapes climb round a helix
instead, like a spring: round an axis in their sketch, the way
[`feature.add_revolve`](#featureadd_revolve) turns them, and up it by `pitch`
each turn. See [Sweep](../user-guide/sweep.md).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sketch` | step name | yes | The sketch with the shape to sweep |
| `path` | step name | no | The sketch with the path, on another plane. Leave it out for a helix |
| `axis` | `x`, `y` or a line's name | no | Helix: the line it coils round, as for [`feature.add_revolve`](#featureadd_revolve). Default the sketch's only helper line, or its `y` axis if it has none |
| `pitch` | number (mm) | no | Helix: how far it climbs each turn. Default `10` |
| `turns` | number | no | Helix: how many times it goes round. Default `5` |
| `height` | number (mm) | no | Helix: how far it climbs in all, instead of `turns` (turns = height ÷ pitch) |
| `hand` | `right` or `left` | no | Helix: which way it winds. Default `right`, like most screws |
| `operation` | `new`, `join` or `cut` | no | `new`: a body of its own; `join`: added to a body; `cut`: taken out of a body (a groove). Default `join` for a shape sketched on a [face](#featureadd_sketch) of a body, otherwise `new` |
| `body` | step name | no | For `join` or `cut`: the body. Default the body the shape's sketch is on |
| `name` | text | no | Step name. Default `Sweep1`, `Sweep2`, ... |

A rod 8 mm across, bent like a cane: a circle on the ground, and a path standing
up on the front plane, 40 mm up, a quarter turn of radius 15 over to the right,
then 45 mm along:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save cane.sb feature.add_sketch plane=xy name=Round
cane: 1 step
  Round        ok  empty
wrote cane.sb
$ sketchbillet_cli run --open cane.sb --save cane.sb sketch.add_circle sketch=Round center=0,0 radius=4
cane: 1 step
  Round        ok  1 circle, 0 constraints, free to move 3 ways
wrote cane.sb
$ sketchbillet_cli run --open cane.sb --save cane.sb feature.add_sketch plane=xz name=Path
cane: 2 steps
  Round        ok  1 circle, 0 constraints, free to move 3 ways
  Path         ok  empty
wrote cane.sb
$ sketchbillet_cli run --open cane.sb --save cane.sb sketch.add_line sketch=Path from=0,0 to=0,40
cane: 2 steps
  Round        ok  1 circle, 0 constraints, free to move 3 ways
  Path         ok  1 line, 0 constraints, free to move 4 ways
wrote cane.sb
$ sketchbillet_cli run --open cane.sb --save cane.sb sketch.add_arc sketch=Path center=15,40 radius=15 start=90 end=180
cane: 2 steps
  Round        ok  1 circle, 0 constraints, free to move 3 ways
  Path         ok  1 line, 1 arc, 0 constraints, free to move 9 ways
wrote cane.sb
$ sketchbillet_cli run --open cane.sb --save cane.sb sketch.add_line sketch=Path from=15,55 to=60,55
cane: 2 steps
  Round        ok  1 circle, 0 constraints, free to move 3 ways
  Path         ok  2 lines, 1 arc, 0 constraints, free to move 13 ways
wrote cane.sb
$ sketchbillet_cli run --open cane.sb --save cane.sb feature.add_sweep sketch=Round path=Path name=Cane
cane: 3 steps
  Round        ok  1 circle, 0 constraints, free to move 3 ways
  Path         ok  2 lines, 1 arc, 0 constraints, free to move 13 ways
  Cane         ok  volume 5456.92 mm^3  mass 6.77 g (PLA)
wrote cane.sb
```

Its volume is the circle's area times the path's length: π × 4² × (40 + 7.5π
+ 45) = 5456.92 mm³. Each side face is named for the circle and the piece of the
path it runs along:

<!-- cli-example -->
```console
$ sketchbillet_cli open cane.sb --faces Cane
cane: 3 steps
  Round        ok  1 circle, 0 constraints, free to move 3 ways
  Path         ok  2 lines, 1 arc, 0 constraints, free to move 13 ways
  Cane         ok  volume 5456.92 mm^3  mass 6.77 g (PLA)
faces of Cane: 5
   1  flat         50.27 mm^2  at 0.00,0.00,0.00  start of Cane
   2  cylinder   1005.31 mm^2  at 0.00,0.00,20.00  side from Circle1 of Round, along Line1 of Path (Cane)
   3  ring        592.18 mm^2  at 5.11,0.00,49.89  side from Circle1 of Round, along Arc1 of Path (Cane)
   4  cylinder   1130.97 mm^2  at 37.50,0.00,55.00  side from Circle1 of Round, along Line2 of Path (Cane)
   5  flat         50.27 mm^2  at 60.00,0.00,55.00  end of Cane
```

A path that doesn't start on the shape's sketch plane, here 5 mm above it, says
so:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open cane.sb --save away.sb feature.add_sketch plane=xz name=Away
cane: 4 steps
  Round        ok  1 circle, 0 constraints, free to move 3 ways
  Path         ok  2 lines, 1 arc, 0 constraints, free to move 13 ways
  Cane         ok  volume 5456.92 mm^3  mass 6.77 g (PLA)
  Away         ok  empty
wrote away.sb
$ sketchbillet_cli run --open away.sb --save away.sb sketch.add_line sketch=Away from=0,5 to=0,30
cane: 4 steps
  Round        ok  1 circle, 0 constraints, free to move 3 ways
  Path         ok  2 lines, 1 arc, 0 constraints, free to move 13 ways
  Cane         ok  volume 5456.92 mm^3  mass 6.77 g (PLA)
  Away         ok  1 line, 0 constraints, free to move 4 ways
wrote away.sb
$ sketchbillet_cli run --open away.sb feature.add_sweep sketch=Round path=Away name=Off
cane: 5 steps
  Round        ok  1 circle, 0 constraints, free to move 3 ways
  Path         ok  2 lines, 1 arc, 0 constraints, free to move 13 ways
  Cane         ok  volume 5456.92 mm^3  mass 6.77 g (PLA)
  Away         ok  1 line, 0 constraints, free to move 4 ways
  Off          failed
    error [kernel.sweep.start]: Off: The path must start on the shape's sketch plane. Move the path's end onto that plane, or sketch the shape where the path starts.
```

A spring: a circle of radius 1, 10 mm out from the front plane's y axis, round
it 3 times, 5 mm apart. Its volume is the circle's area times how far its
middle goes round, π × 1² × 2π × 10 × 3 = 592.18 mm³:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save coil.sb feature.add_sketch plane=xz name=Wire
coil: 1 step
  Wire         ok  empty
wrote coil.sb
$ sketchbillet_cli run --open coil.sb --save coil.sb sketch.add_circle sketch=Wire center=10,0 radius=1
coil: 1 step
  Wire         ok  1 circle, 0 constraints, free to move 3 ways
wrote coil.sb
$ sketchbillet_cli run --open coil.sb --save coil.sb feature.add_sweep sketch=Wire pitch=5 turns=3 name=Spring
coil: 2 steps
  Wire         ok  1 circle, 0 constraints, free to move 3 ways
  Spring       ok  volume 592.18 mm^3  mass 0.73 g (PLA)
wrote coil.sb
$ sketchbillet_cli open coil.sb --faces Spring
coil: 2 steps
  Wire         ok  1 circle, 0 constraints, free to move 3 ways
  Spring       ok  volume 592.18 mm^3  mass 0.73 g (PLA)
faces of Spring: 3
   1  flat          3.14 mm^2  at 10.00,0.00,0.00  start of Spring
   2  spline     1186.23 mm^2  at 0.00,0.00,7.50  side from Circle1 of Wire, along its helix (Spring)
   3  flat          3.14 mm^2  at 10.00,0.00,15.00  end of Spring
```

A pitch smaller than the wire is thick runs the coils into each other:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open coil.sb feature.add_sweep sketch=Wire pitch=1.5 turns=3 name=Tight
coil: 3 steps
  Wire         ok  1 circle, 0 constraints, free to move 3 ways
  Spring       ok  volume 592.18 mm^3  mass 0.73 g (PLA)
  Tight        failed
    error [kernel.helix.coils]: Tight: The coils would run into each other: the shape is 2.00 mm tall along the axis, so each turn must climb more than that. Make the pitch bigger, or the shape shorter.
```

## feature.add_loft

Makes a solid that blends from one sketch's shape to the next, through two or
more sketches in order, like a vase from a square to a circle. Each sketch has
one closed shape (helper lines are left out), or one shape with one hole for a
hollow loft (then every sketch needs a hole); the first or last may have just
one point instead, for a pointed end. Two sketches in a row can't be in the
same plane, and they must be in order from one end to the other. Each shape's
corners are matched to the nearest on the next, so the sides don't twist. See
[Loft](../user-guide/loft.md).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sections` | step names | yes | The sketches it goes through, in order, like `Square,Round`: two or more |
| `sides` | `smooth` or `straight` | no | `smooth`: curving through every sketch's shape; `straight`: in a straight line from each to the next. Default `smooth` |
| `operation` | `new`, `join` or `cut` | no | `new`: a body of its own; `join`: added to a body; `cut`: taken out of a body. Default `join` for a first shape sketched on a [face](#featureadd_sketch) of a body, otherwise `new` |
| `body` | step name | no | For `join` or `cut`: the body. Default the body the first sketch is on |
| `name` | text | no | Step name. Default `Loft1`, `Loft2`, ... |

A spool, narrow in the middle: circles of radius 10 mm on the ground, 5 mm on a plane
15 mm up, and 10 mm on a plane 30 mm up, lofted smooth. The smooth side curves
through the three radii as a parabola, so the volume is π × 1400 = 4398.23 mm³:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save spool.sb feature.add_sketch plane=xy name=Base
spool: 1 step
  Base         ok  empty
wrote spool.sb
$ sketchbillet_cli run --open spool.sb --save spool.sb sketch.add_circle sketch=Base center=0,0 radius=10
spool: 1 step
  Base         ok  1 circle, 0 constraints, free to move 3 ways
wrote spool.sb
$ sketchbillet_cli run --open spool.sb --save spool.sb feature.add_plane offset=15 name=WaistPlane
spool: 2 steps
  Base         ok  1 circle, 0 constraints, free to move 3 ways
  WaistPlane   ok  plane through 0.00,0.00,15.00 mm, facing 0.00,0.00,1.00
wrote spool.sb
$ sketchbillet_cli run --open spool.sb --save spool.sb feature.add_sketch on=WaistPlane name=Waist
spool: 3 steps
  Base         ok  1 circle, 0 constraints, free to move 3 ways
  WaistPlane   ok  plane through 0.00,0.00,15.00 mm, facing 0.00,0.00,1.00
  Waist        ok  empty
wrote spool.sb
$ sketchbillet_cli run --open spool.sb --save spool.sb sketch.add_circle sketch=Waist center=0,0 radius=5
spool: 3 steps
  Base         ok  1 circle, 0 constraints, free to move 3 ways
  WaistPlane   ok  plane through 0.00,0.00,15.00 mm, facing 0.00,0.00,1.00
  Waist        ok  1 circle, 0 constraints, free to move 3 ways
wrote spool.sb
$ sketchbillet_cli run --open spool.sb --save spool.sb feature.add_plane offset=30 name=RimPlane
spool: 4 steps
  Base         ok  1 circle, 0 constraints, free to move 3 ways
  WaistPlane   ok  plane through 0.00,0.00,15.00 mm, facing 0.00,0.00,1.00
  Waist        ok  1 circle, 0 constraints, free to move 3 ways
  RimPlane     ok  plane through 0.00,0.00,30.00 mm, facing 0.00,0.00,1.00
wrote spool.sb
$ sketchbillet_cli run --open spool.sb --save spool.sb feature.add_sketch on=RimPlane name=Rim
spool: 5 steps
  Base         ok  1 circle, 0 constraints, free to move 3 ways
  WaistPlane   ok  plane through 0.00,0.00,15.00 mm, facing 0.00,0.00,1.00
  Waist        ok  1 circle, 0 constraints, free to move 3 ways
  RimPlane     ok  plane through 0.00,0.00,30.00 mm, facing 0.00,0.00,1.00
  Rim          ok  empty
wrote spool.sb
$ sketchbillet_cli run --open spool.sb --save spool.sb sketch.add_circle sketch=Rim center=0,0 radius=10
spool: 5 steps
  Base         ok  1 circle, 0 constraints, free to move 3 ways
  WaistPlane   ok  plane through 0.00,0.00,15.00 mm, facing 0.00,0.00,1.00
  Waist        ok  1 circle, 0 constraints, free to move 3 ways
  RimPlane     ok  plane through 0.00,0.00,30.00 mm, facing 0.00,0.00,1.00
  Rim          ok  1 circle, 0 constraints, free to move 3 ways
wrote spool.sb
$ sketchbillet_cli run --open spool.sb --save spool.sb feature.add_loft sections=Base,Waist,Rim name=Spool
spool: 6 steps
  Base         ok  1 circle, 0 constraints, free to move 3 ways
  WaistPlane   ok  plane through 0.00,0.00,15.00 mm, facing 0.00,0.00,1.00
  Waist        ok  1 circle, 0 constraints, free to move 3 ways
  RimPlane     ok  plane through 0.00,0.00,30.00 mm, facing 0.00,0.00,1.00
  Rim          ok  1 circle, 0 constraints, free to move 3 ways
  Spool        ok  volume 4398.23 mm^3  mass 5.45 g (PLA)
wrote spool.sb
```

With straight sides it's two frustums instead, each 15 mm tall: 2 × π × 15 ÷ 3
× (10² + 10 × 5 + 5²) = 5497.79 mm³. Each straight side is named for the circle
it starts from:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open spool.sb --save straight.sb feature.add_loft sections=Base,Waist,Rim sides=straight name=Straight
spool: 7 steps
  Base         ok  1 circle, 0 constraints, free to move 3 ways
  WaistPlane   ok  plane through 0.00,0.00,15.00 mm, facing 0.00,0.00,1.00
  Waist        ok  1 circle, 0 constraints, free to move 3 ways
  RimPlane     ok  plane through 0.00,0.00,30.00 mm, facing 0.00,0.00,1.00
  Rim          ok  1 circle, 0 constraints, free to move 3 ways
  Spool        ok  volume 4398.23 mm^3  mass 5.45 g (PLA)
  Straight     ok  volume 5497.79 mm^3  mass 6.82 g (PLA)
wrote straight.sb
$ sketchbillet_cli open straight.sb --faces Straight
spool: 7 steps
  Base         ok  1 circle, 0 constraints, free to move 3 ways
  WaistPlane   ok  plane through 0.00,0.00,15.00 mm, facing 0.00,0.00,1.00
  Waist        ok  1 circle, 0 constraints, free to move 3 ways
  RimPlane     ok  plane through 0.00,0.00,30.00 mm, facing 0.00,0.00,1.00
  Rim          ok  1 circle, 0 constraints, free to move 3 ways
  Spool        ok  volume 4398.23 mm^3  mass 5.45 g (PLA)
  Straight     ok  volume 5497.79 mm^3  mass 6.82 g (PLA)
faces of Straight: 4
   1  flat        314.16 mm^2  at 0.00,0.00,0.00  start of Straight
   2  cone        745.09 mm^2  at 0.00,0.00,6.67  side from Circle1 of Base (Straight)
   3  cone        745.09 mm^2  at 0.00,0.00,23.33  side from Circle1 of Waist (Straight)
   4  flat        314.16 mm^2  at 0.00,0.00,30.00  end of Straight
```

Sketches out of order, here the rim before the waist, would make the loft turn
back through itself:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open spool.sb feature.add_loft sections=Base,Rim,Waist name=Mixed
spool: 7 steps
  Base         ok  1 circle, 0 constraints, free to move 3 ways
  WaistPlane   ok  plane through 0.00,0.00,15.00 mm, facing 0.00,0.00,1.00
  Waist        ok  1 circle, 0 constraints, free to move 3 ways
  RimPlane     ok  plane through 0.00,0.00,30.00 mm, facing 0.00,0.00,1.00
  Rim          ok  1 circle, 0 constraints, free to move 3 ways
  Spool        ok  volume 4398.23 mm^3  mass 5.45 g (PLA)
  Mixed        failed
    error [kernel.loft.order]: Mixed: The shapes aren't in order: the loft would go to shape 2 and then turn back. Pick the sketches in order, from one end to the other.
```

## feature.add_rib

Adds a thin wall to a body from a line in a sketch, like a triangle filling the
inside corner of an L bracket. The wall grows from the line, in the sketch's
plane, until it meets the body, and joins on. The line is the sketch's lines,
arcs and splines joined end to end (helper lines are left out), with each end
touching the body. See [Rib](../user-guide/rib.md).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sketch` | step name | yes | The sketch with the line |
| `body` | step name | no | The body it goes on. Default the body the sketch is on, or the last body made before the sketch |
| `thickness` | number (mm) | no | How thick the wall is. Default `4` |
| `side` | `both`, `one` or `flip` | no | `both`: centered on the sketch's plane; `one`: out of its front; `flip`: out of its back. Default `both` |
| `grow` | `auto`, `left`, `right` or `both` | no | Which way it grows from the line: `auto`, toward the body (the smaller side, if both meet it); `left` or `right`, as the line goes from its start, seen from the sketch's front; or `both`. Default `auto` |
| `name` | text | no | Step name. Default `Rib1`, `Rib2`, ... |

An L bracket 20 mm deep, and a rib under a line from the upright 35 mm up to
the base 35 mm along, on a plane through the bracket's middle. The rib is a
triangle with 30 mm sides, 4 mm thick: 30 × 30 ÷ 2 × 4 = 1800 mm³ on top of the
bracket's 7500 mm³:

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

The rib's faces are its top, along the line, and its front and back sides; the
bracket's faces keep their names:

<!-- cli-example -->
```console
$ sketchbillet_cli open bracket.sb --faces Rib1
bracket: 6 steps
  Base         ok  volume 4000.00 mm^3
  Upright      ok  volume 4000.00 mm^3
  Bracket      ok  volume 7500.00 mm^3
  Middle       ok  plane through 0.00,10.00,0.00 mm, facing 0.00,-1.00,0.00
  RibLine      ok  1 line, 0 constraints, free to move 4 ways
  Rib1         ok  volume 9300.00 mm^3  mass 11.53 g (PLA)
faces of Rib1: 17
   1  flat        100.00 mm^2  at 2.50,10.00,0.00  bottom of Base and others joined
   2  flat        700.00 mm^2  at 22.50,10.00,0.00  bottom of Base
   3  flat         25.00 mm^2  at 2.50,0.00,2.50  front side of Base and others joined
   4  flat        175.00 mm^2  at 22.50,0.00,2.50  front side of Base
   5  flat        100.00 mm^2  at 0.00,10.00,2.50  left side of Base and others joined
   6  flat        100.00 mm^2  at 40.00,10.00,2.50  right side of Base
   7  flat         25.00 mm^2  at 2.50,20.00,2.50  back side of Base and others joined
   8  flat        175.00 mm^2  at 22.50,20.00,2.50  back side of Base
   9  flat        580.00 mm^2  at 23.02,10.00,5.00  top of Base
  10  flat        450.00 mm^2  at 15.00,8.00,15.00  front side of Rib1
  11  flat        450.00 mm^2  at 15.00,12.00,15.00  back side of Rib1
  12  flat        169.71 mm^2  at 20.00,10.00,20.00  top of Rib1
  13  flat        175.00 mm^2  at 2.50,0.00,22.50  front side of Upright
  14  flat        700.00 mm^2  at 0.00,10.00,22.50  left side of Upright
  15  flat        175.00 mm^2  at 2.50,20.00,22.50  back side of Upright
  16  flat        580.00 mm^2  at 5.00,10.00,23.02  right side of Upright
  17  flat        100.00 mm^2  at 2.50,10.00,40.00  top of Upright
```

A line that stops short of the body says how far off its end is: here 10 mm
above the base, but 7.07 mm from the nearest place on the body, Rib1's slanted
top (by default a rib goes on the last body before its sketch, Rib1):

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open bracket.sb --save short.sb feature.add_sketch on=Middle name=Short
bracket: 7 steps
  Base         ok  volume 4000.00 mm^3
  Upright      ok  volume 4000.00 mm^3
  Bracket      ok  volume 7500.00 mm^3
  Middle       ok  plane through 0.00,10.00,0.00 mm, facing 0.00,-1.00,0.00
  RibLine      ok  1 line, 0 constraints, free to move 4 ways
  Rib1         ok  volume 9300.00 mm^3  mass 11.53 g (PLA)
  Short        ok  empty
wrote short.sb
$ sketchbillet_cli run --open short.sb --save short.sb sketch.add_line sketch=Short from=5,35 to=35,15
bracket: 7 steps
  Base         ok  volume 4000.00 mm^3
  Upright      ok  volume 4000.00 mm^3
  Bracket      ok  volume 7500.00 mm^3
  Middle       ok  plane through 0.00,10.00,0.00 mm, facing 0.00,-1.00,0.00
  RibLine      ok  1 line, 0 constraints, free to move 4 ways
  Rib1         ok  volume 9300.00 mm^3  mass 11.53 g (PLA)
  Short        ok  1 line, 0 constraints, free to move 4 ways
wrote short.sb
$ sketchbillet_cli run --open short.sb feature.add_rib sketch=Short name=Gap
bracket: 8 steps
  Base         ok  volume 4000.00 mm^3
  Upright      ok  volume 4000.00 mm^3
  Bracket      ok  volume 7500.00 mm^3
  Middle       ok  plane through 0.00,10.00,0.00 mm, facing 0.00,-1.00,0.00
  RibLine      ok  1 line, 0 constraints, free to move 4 ways
  Rib1         ok  volume 9300.00 mm^3
  Short        ok  1 line, 0 constraints, free to move 4 ways
  Gap          failed
    error [kernel.rib.ends]: Gap: The rib's line must touch the body at both ends, but its end is 7.07 mm away from it. Move that end onto the body.
```

## feature.add_hole

Drills round holes into a body, all the same size and kind: at every point of a
sketch on a face, or one hole a distance in from two straight edges of a flat
face. Each is simple, counterbored or countersunk, and goes all the way through
or to a depth with a flat bottom. A screw size sets the diameters for you. See
[Holes](../user-guide/holes.md).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sketch` | step name | this or `edges` | A hole at each point of this sketch (not helper points), going into the face the sketch is on |
| `edges` | edge numbers | this or `sketch` | Two straight edges of the face the hole goes in, like `9,10`, as [`open --edges`](open.md#a-bodys-edges-and-faces) numbers them. Needs `body` |
| `distances` | two numbers (mm) | no | With `edges`: how far in from the first edge, then from the second. Default `10,10` |
| `body` | step name | no | The body it drills. Default the body the sketch is on |
| `kind` | `simple`, `counterbore` or `countersink` | no | `counterbore`: a wider, flat-bottomed pocket at the top, so a screw head sits below the face. `countersink`: a cone at the top, so a flat head sits flush. Default `simple` |
| `size` | `M2`, `M2.5`, `M3`, `M4`, `M5`, `M6` or `M8` | no | A metric screw: sets the hole, counterbore and countersink to fit it (see [Screw sizes](../user-guide/holes.md#screw-sizes)). Default `M3`, unless `diameter` is given |
| `fit` | `clearance` or `tap` | no | With `size`: `clearance`, the screw slides through; `tap`, a smaller hole the screw's thread grips. Default `clearance` |
| `diameter` | number (mm) | no | The hole's diameter, instead of a screw's |
| `depth` | number (mm) | no | How deep, to a flat bottom. Default all the way through |
| `counterbore_diameter`, `counterbore_depth` | numbers (mm) | no | A counterbore's size, instead of the screw's |
| `countersink_diameter` | number (mm) | no | A countersink's diameter at the face, instead of the screw's |
| `countersink_angle` | number (degrees) | no | How wide the countersink's cone is, across. Default `90` |
| `flip` | `true` or `false` | no | Drill the other way: out of the face instead of into it. Default `false` |
| `name` | text | no | Step name. Default `Hole1`, `Hole2`, ... |

Two counterbored M3 holes in a 60 × 30 × 6 mm plate, at two points of a sketch
on its top (face 6 of a box is its top):

<!-- cli-example -->
```console
$ sketchbillet_cli run --save plate.sb feature.add_box size=60,30,6 name=Plate
plate: 1 step
  Plate        ok  volume 10800.00 mm^3  mass 13.39 g (PLA)
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb feature.add_sketch body=Plate face=6
plate: 2 steps
  Plate        ok  volume 10800.00 mm^3  mass 13.39 g (PLA)
  Sketch1      ok  empty
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb sketch.add_point sketch=Sketch1 at=8,15
plate: 2 steps
  Plate        ok  volume 10800.00 mm^3  mass 13.39 g (PLA)
  Sketch1      ok  1 point, 0 constraints, free to move 2 ways
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb sketch.add_point sketch=Sketch1 at=52,15
plate: 2 steps
  Plate        ok  volume 10800.00 mm^3  mass 13.39 g (PLA)
  Sketch1      ok  2 points, 0 constraints, free to move 4 ways
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb feature.add_hole sketch=Sketch1 kind=counterbore
plate: 3 steps
  Plate        ok  volume 10800.00 mm^3
  Sketch1      ok  2 points, 0 constraints, free to move 4 ways
  Hole1        ok  volume 10522.32 mm^3  mass 13.05 g (PLA)
wrote plate.sb
```

Each takes π × 3.25² × 3.5 (the 6.5 mm counterbore, 3.5 mm deep) + π × 1.7² × 2.5
(the 3.4 mm hole under it) = 138.84 mm³ out of the 10800 mm³ plate.

One M4 tapped hole, 5 mm deep, 15 mm in from the top's front edge (9) and 30 mm
in from its left edge (10):

<!-- cli-example -->
```console
$ sketchbillet_cli run --save block.sb feature.add_box size=60,30,6 name=Plate
block: 1 step
  Plate        ok  volume 10800.00 mm^3  mass 13.39 g (PLA)
wrote block.sb
$ sketchbillet_cli run --open block.sb feature.add_hole body=Plate edges=9,10 distances=15,30 size=M4 fit=tap depth=5
block: 2 steps
  Plate        ok  volume 10800.00 mm^3
  Hole1        ok  volume 10757.24 mm^3  mass 13.34 g (PLA)
```

A screw size SketchBillet doesn't know is refused:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open block.sb feature.add_hole body=Plate edges=9,10 size=M7
error [hole.size]: SketchBillet doesn't know the screw size M7. Use M2, M2.5, M3, M4, M5, M6 or M8, or give diameter= in mm.
```

## feature.add_pattern

Repeats what steps did, in a row, a grid or round a circle: a Hole's holes, or
an Extrude's or Revolve's join or cut. One hole becomes a ring of bolt holes; one
peg, a row of pegs. Or it copies a whole body. The first copy is the original,
where it is; the step adds the rest. Change the steps it repeats, and the copies
change too. See [Patterns](../user-guide/patterns.md).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `steps` | step names | this or `body` | The steps to repeat, like `Hole1`, or `Hole1,Extrude2`: holes, and extrudes and revolves that join or cut. One step that makes a body of its own, like `Box1`, copies its whole body instead |
| `body` | step name | this or `steps` | Copies of this whole body, joined where they touch. With `steps`: the body to change, default the body the last step's body became |
| `kind` | `linear` or `circular` | no | `linear`: in a row, or a grid; `circular`: round an axis. Default `linear` |
| `count` | whole number | no | How many, the first one included. Default `3` in a row, `6` round a circle |
| `direction` | x,y,z | no | `linear`: which way the row goes. Default `1,0,0` (along x) |
| `spacing` | number (mm) | no | `linear`: how far apart. Default `10` |
| `count2` | whole number | no | `linear`: how many rows, for a grid. Default `1` |
| `direction2` | x,y,z | no | `linear`: which way the rows go. Default `0,1,0` (along y) |
| `spacing2` | number (mm) | no | `linear`: how far apart the rows are. Default `10` |
| `axis` | x,y,z | no | `circular`: the axis's direction. Default `0,0,1` (up) |
| `center` | x,y,z (mm) | no | `circular`: a point on the axis. Default `0,0,0` |
| `angle` | number (degrees) | no | `circular`: the angle they spread over. Default `360`: evenly all the way round. Less puts the last one at the end of the angle |
| `name` | text | no | Step name. Default `Pattern1`, `Pattern2`, ... |

A ring of six M3 bolt holes round the middle of a 60 × 60 × 5 mm plate: one hole
20 mm out, then a circular pattern of it:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save ring.sb feature.add_box corner=-30,-30,0 size=60,60,5 name=Plate
ring: 1 step
  Plate        ok  volume 18000.00 mm^3  mass 22.32 g (PLA)
wrote ring.sb
$ sketchbillet_cli run --open ring.sb --save ring.sb feature.add_sketch body=Plate face=6
ring: 2 steps
  Plate        ok  volume 18000.00 mm^3  mass 22.32 g (PLA)
  Sketch1      ok  empty
wrote ring.sb
$ sketchbillet_cli run --open ring.sb --save ring.sb sketch.add_point sketch=Sketch1 at=20,0
ring: 2 steps
  Plate        ok  volume 18000.00 mm^3  mass 22.32 g (PLA)
  Sketch1      ok  1 point, 0 constraints, free to move 2 ways
wrote ring.sb
$ sketchbillet_cli run --open ring.sb --save ring.sb feature.add_hole sketch=Sketch1
ring: 3 steps
  Plate        ok  volume 18000.00 mm^3
  Sketch1      ok  1 point, 0 constraints, free to move 2 ways
  Hole1        ok  volume 17954.60 mm^3  mass 22.26 g (PLA)
wrote ring.sb
$ sketchbillet_cli run --open ring.sb --save ring.sb feature.add_pattern steps=Hole1 kind=circular
ring: 4 steps
  Plate        ok  volume 18000.00 mm^3
  Sketch1      ok  1 point, 0 constraints, free to move 2 ways
  Hole1        ok  volume 17954.60 mm^3
  Pattern1     ok  volume 17727.62 mm^3  mass 21.98 g (PLA)
wrote ring.sb
```

Six 3.4 mm holes through 5 mm: 6 × π × 1.7² × 5 = 272.38 mm³ out of 18000 mm³.

Copies of a whole body: three 10 mm cubes, 15 mm apart along x, in one body:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save cubes.sb feature.add_box size=10,10,10
cubes: 1 step
  Box1         ok  volume 1000.00 mm^3  mass 1.24 g (PLA)
wrote cubes.sb
$ sketchbillet_cli run --open cubes.sb feature.add_pattern body=Box1 spacing=15
cubes: 2 steps
  Box1         ok  volume 1000.00 mm^3
  Pattern1     ok  volume 3000.00 mm^3  mass 3.72 g (PLA)
```

A sketch can't be repeated:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open ring.sb feature.add_pattern steps=Sketch1
error [pattern.not_repeatable]: Sketch1 can't be repeated: a pattern of steps repeats holes, and extrudes and revolves that join or cut. For copies of a whole body, use body= instead.
```

## feature.add_draft

Tilts faces of a body by a small angle, so the part pulls out of a mold: a
box's sides slope in toward its top, and a pocket's walls lean out so it opens
wider. Each face turns about the line where it meets the neutral face's plane,
leaning so it can slide out along the pull. A tilted face keeps its name. See
[Draft](../user-guide/draft.md).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `body` | step name | yes | The step whose body to change |
| `faces` | face numbers | yes | The faces to tilt, like `2,3,4,5`, as `open --faces` numbers them. Not ones facing the pull, like the top |
| `angle` | number (degrees) | no | How far each face tilts: 0.5 to 45. Default `3` |
| `pull` | `auto`, `z`, `-z`, `x`, `-x`, `y` or `-y` | no | Which way the part comes out: `auto` is straight away from the neutral face, or up (`z`) if none is given. Default `auto` |
| `neutral` | a face number | no | The face the others keep their place at, like the bottom. Default the flat face facing most against the pull |
| `name` | text | no | Step name. Default `Draft1`, `Draft2`, ... |

A 40 × 40 × 20 mm box with its sides (faces 2 to 5) tilted 3° in toward the top.
It's a frustum, 40 mm square at the bottom and 40 − 2 × 20 × tan 3° = 37.90 mm at
the top: 20 ÷ 3 × (40² + 37.90² + 40 × 37.90) = 30352.25 mm³. Every face keeps its
name:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save mold.sb feature.add_box size=40,40,20 name=Mold
mold: 1 step
  Mold         ok  volume 32000.00 mm^3  mass 39.68 g (PLA)
wrote mold.sb
$ sketchbillet_cli run --open mold.sb --save mold.sb feature.add_draft body=Mold faces=2,3,4,5 angle=3 name=Draft1
mold: 2 steps
  Mold         ok  volume 32000.00 mm^3
  Draft1       ok  volume 30352.25 mm^3  mass 37.64 g (PLA)
wrote mold.sb
$ sketchbillet_cli open mold.sb --faces Draft1
mold: 2 steps
  Mold         ok  volume 32000.00 mm^3
  Draft1       ok  volume 30352.25 mm^3  mass 37.64 g (PLA)
faces of Draft1: 6
   1  flat       1600.00 mm^2  at 20.00,20.00,0.00  bottom of Mold
   2  flat        780.11 mm^2  at 20.00,0.52,9.91  front side of Mold
   3  flat        780.11 mm^2  at 0.52,20.00,9.91  left side of Mold
   4  flat        780.11 mm^2  at 39.48,20.00,9.91  right side of Mold
   5  flat        780.11 mm^2  at 20.00,39.48,9.91  back side of Mold
   6  flat       1436.69 mm^2  at 20.00,20.00,20.00  top of Mold
```

About the top instead, pulled up: the top keeps its size and the bottom grows,
2 × 20 × tan 3° = 2.10 mm wider. A fresh box, its top (face 6) the neutral face:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save wider.sb feature.add_box size=40,40,20 name=Mold
wider: 1 step
  Mold         ok  volume 32000.00 mm^3  mass 39.68 g (PLA)
wrote wider.sb
$ sketchbillet_cli run --open wider.sb feature.add_draft body=Mold faces=2,3,4,5 neutral=6 pull=z name=Wider
wider: 2 steps
  Mold         ok  volume 32000.00 mm^3
  Wider        ok  volume 33706.35 mm^3  mass 41.80 g (PLA)
```

The top faces straight along the pull, so it can't be tilted:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open wider.sb feature.add_draft body=Mold faces=6 name=Lid
wider: 2 steps
  Mold         ok  volume 32000.00 mm^3
  Lid          failed
    error [kernel.draft.facing]: Lid: Face 6 faces straight along the pull, like a top or bottom, so it has no way to tilt. Pick only the sides.
```

## feature.add_thread

Cuts a screw thread into a round face of a body: outside on a shaft, like a
bolt's, or inside in a hole, like a nut's. The thread is the ISO metric shape
(60° ridges with flat tips). A shaft must be the thread's size, 6 mm for M6; a
hole, its tap drill's size, the diameter less the pitch: 5 mm for M6. It starts
at the face's end where the body ends (a shaft's tip, a hole's mouth) and runs
out past it; it stops a turn short of a shoulder, like a bolt's head. The
thread's faces are named for it; the others keep their names. See
[Thread](../user-guide/thread.md).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `body` | step name | yes | The step whose body to cut it into |
| `face` | a face number | yes | The round face, as `open --faces` numbers it: a shaft's side or a hole's wall |
| `size` | text | no | A screw size, with its coarse pitch: `M2`, `M2.5`, `M3`, `M4`, `M5`, `M6` or `M8`. Default `M6`, unless `diameter` and `pitch` are given |
| `diameter` | number (mm) | no | Instead of a size: an outside thread's diameter, like `40` for a jar |
| `pitch` | number (mm) | no | Instead of a size: how far it climbs in one turn, like `3` |
| `length` | number (mm) | no | How long it is, from where it starts. Default `0`, the whole face |
| `fit` | number (mm) | no | Room for printing: an outside thread is this much smaller all round, an inside one bigger. 0 to 1. Default `0.2`; `0` for a cut or tapped thread |
| `hand` | `right` or `left` | no | Which way it winds. Default `right`, like most screws |
| `profile` | `iso`, `square` or `round` | no | Its shape: `iso`, 60° ridges like a store-bought screw's; `square`, ridges and grooves half the pitch wide and deep; `round`, the same with the edges rounded. Default `iso` |
| `name` | text | no | Step name. Default `Thread1`, `Thread2`, ... |

A square nut 10 mm across and 5 mm thick, with a 5 mm hole (face 4) and an M6
thread inside it. The fit opens the hole to 5.4 mm, and the thread's groove goes
out to 6.4 mm across:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save nut.sb feature.add_box corner=-5,-5,0 size=10,10,5 name=Block
nut: 1 step
  Block        ok  volume 500.00 mm^3  mass 0.62 g (PLA)
wrote nut.sb
$ sketchbillet_cli run --open nut.sb --save nut.sb feature.add_cylinder base=0,0,-1 radius=2.5 height=7 name=Hole
nut: 2 steps
  Block        ok  volume 500.00 mm^3  mass 0.62 g (PLA)
  Hole         ok  volume 137.44 mm^3  mass 0.17 g (PLA)
wrote nut.sb
$ sketchbillet_cli run --open nut.sb --save nut.sb feature.add_boolean operation=cut a=Block b=Hole name=Nut
nut: 3 steps
  Block        ok  volume 500.00 mm^3
  Hole         ok  volume 137.44 mm^3
  Nut          ok  volume 401.83 mm^3  mass 0.50 g (PLA)
wrote nut.sb
$ sketchbillet_cli run --open nut.sb --save nut.sb feature.add_thread body=Nut face=4 size=M6
nut: 4 steps
  Block        ok  volume 500.00 mm^3
  Hole         ok  volume 137.44 mm^3
  Nut          ok  volume 401.83 mm^3
  Thread1      ok  volume 366.70 mm^3  mass 0.45 g (PLA)
wrote nut.sb
```

A size SketchBillet doesn't know:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open nut.sb feature.add_thread body=Nut face=4 size=M7
error [thread.size]: SketchBillet doesn't know the thread size M7. It knows M2, M2.5, M3, M4, M5, M6, M8; or give a diameter and pitch.
```

## feature.add_mirror

A mirror image, across a plane, of what steps did (a Hole's holes, or an
Extrude's or Revolve's join or cut), or of a whole body, joined to it. Model half
of a part that's the same on both sides, and mirror it to make the whole: the two
halves stay the same as you change one. See [Mirror](../user-guide/mirror.md).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `steps` | step names | this or `body` | The steps to mirror, like `Hole1`: holes, and extrudes and revolves that join or cut. One step that makes a body of its own, like `Box1`, mirrors its whole body instead |
| `body` | step name | this or `steps` | Mirror this whole body, joined to its mirror image where they touch. With `steps`: the body to change, default the body the last step's body became |
| `plane` | `yz`, `xz` or `xy` | no | The plane to mirror across: `yz` faces x (left and right swap), `xz` faces y (front and back), `xy` faces z (top and bottom). Default `yz` |
| `offset` | number (mm) | no | How far the plane is from 0, along the way it faces. Default `0` |
| `face` | face number | no | Instead of `plane`: a flat face of the body to mirror across, as [`open --faces`](open.md#a-bodys-edges-and-faces) numbers them |
| `name` | text | no | Step name. Default `Mirror1`, `Mirror2`, ... |

Half of a plate, 20 × 10 × 5 mm, from x = 0 to 20, mirrored across the YZ plane
(x = 0) to make the whole 40 mm plate:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save half.sb feature.add_box size=20,10,5
half: 1 step
  Box1         ok  volume 1000.00 mm^3  mass 1.24 g (PLA)
wrote half.sb
$ sketchbillet_cli run --open half.sb feature.add_mirror body=Box1
half: 2 steps
  Box1         ok  volume 1000.00 mm^3
  Mirror1      ok  volume 2000.00 mm^3  mass 2.48 g (PLA)
```

Across the XY plane moved up 5 mm (the plate's top), it makes a plate 10 mm
thick instead:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open half.sb feature.add_mirror body=Box1 plane=xy offset=5
half: 2 steps
  Box1         ok  volume 1000.00 mm^3
  Mirror1      ok  volume 2000.00 mm^3  mass 2.48 g (PLA)
```

Across one of its own faces: face 4 is the right side, at x = 20:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open half.sb feature.add_mirror body=Box1 face=4
half: 2 steps
  Box1         ok  volume 1000.00 mm^3
  Mirror1      ok  volume 2000.00 mm^3  mass 2.48 g (PLA)
```

## feature.add_shell

Hollows a body out, leaving walls of a thickness, with the faces you pick left
open: a box becomes a tray, a cylinder a cup. The outside stays the same size;
the walls grow inward. Model the solid outside of an enclosure, then shell it.
See [Shell](../user-guide/shell.md).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `body` | step name | yes | The step whose body to hollow, like `Box1` |
| `faces` | face numbers | yes | The faces to leave open, like `6` (a box's top) or `1,6` (top and bottom), as [`open --faces`](open.md#a-bodys-edges-and-faces) numbers them |
| `thickness` | number (mm) | no | How thick the walls are. Default `2` |
| `name` | text | no | Step name. Default `Shell1`, `Shell2`, ... |

A box 40 × 30 × 20 mm, shelled to 2 mm walls with its top (face 6) open. The
inside is 36 × 26 × 18 mm, so the tray is 24000 − 16848 = 7152 mm³:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save tray.sb feature.add_box size=40,30,20
tray: 1 step
  Box1         ok  volume 24000.00 mm^3  mass 29.76 g (PLA)
wrote tray.sb
$ sketchbillet_cli run --open tray.sb --save tray.sb feature.add_shell body=Box1 faces=6
tray: 2 steps
  Box1         ok  volume 24000.00 mm^3
  Shell1       ok  volume 7152.00 mm^3  mass 8.87 g (PLA)
wrote tray.sb
```

Its faces: the outside ones keep their names (the top is now just the rim), and
each inside wall is named after the outside face it's the inside of:

<!-- cli-example -->
```console
$ sketchbillet_cli open tray.sb --faces Shell1
tray: 2 steps
  Box1         ok  volume 24000.00 mm^3
  Shell1       ok  volume 7152.00 mm^3  mass 8.87 g (PLA)
faces of Shell1: 11
   1  flat       1200.00 mm^2  at 20.00,15.00,0.00  bottom of Box1
   2  flat        936.00 mm^2  at 20.00,15.00,2.00  inside of bottom of Box1 (Shell1)
   3  flat        800.00 mm^2  at 20.00,0.00,10.00  front side of Box1
   4  flat        600.00 mm^2  at 0.00,15.00,10.00  left side of Box1
   5  flat        600.00 mm^2  at 40.00,15.00,10.00  right side of Box1
   6  flat        800.00 mm^2  at 20.00,30.00,10.00  back side of Box1
   7  flat        648.00 mm^2  at 20.00,2.00,11.00  inside of front side of Box1 (Shell1)
   8  flat        468.00 mm^2  at 2.00,15.00,11.00  inside of left side of Box1 (Shell1)
   9  flat        468.00 mm^2  at 38.00,15.00,11.00  inside of right side of Box1 (Shell1)
  10  flat        648.00 mm^2  at 20.00,28.00,11.00  inside of back side of Box1 (Shell1)
  11  flat        264.00 mm^2  at 20.00,15.00,20.00  top of Box1
```

Thicker walls: 3 mm leaves an inside of 34 × 24 × 17 mm, so 24000 − 13872 =
10128 mm³:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open tray.sb feature.set_value feature=Shell1 setting=thickness value=3
tray: 2 steps
  Box1         ok  volume 24000.00 mm^3
  Shell1       ok  volume 10128.00 mm^3  mass 12.56 g (PLA)
```

A shell of a box the same size, with the top and the bottom open (faces 1 and 6),
is a square tube:
24000 − 36 × 26 × 20 = 5280 mm³:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save tube.sb feature.add_box size=40,30,20
tube: 1 step
  Box1         ok  volume 24000.00 mm^3  mass 29.76 g (PLA)
wrote tube.sb
$ sketchbillet_cli run --open tube.sb --save tube.sb feature.add_shell body=Box1 faces=1,6 name=Tube
tube: 2 steps
  Box1         ok  volume 24000.00 mm^3
  Tube         ok  volume 5280.00 mm^3  mass 6.55 g (PLA)
wrote tube.sb
```

Walls too thick to fit inside the body stop the step, and say so:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open tray.sb feature.set_value feature=Shell1 setting=thickness value=16
tray: 2 steps
  Box1         ok  volume 24000.00 mm^3
  Shell1       failed
    error [kernel.shell.failed]: The body couldn't be hollowed out: walls that thick may not fit inside it. Try thinner ones.
```

A face number the body doesn't have:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open tray.sb feature.add_shell body=Box1 faces=9
error: faces must be face numbers of Box1 from 1 to 6, split by commas, like 1,6 (9 isn't one). To see them: sketchbillet_cli open <design.sb> --faces Box1
```

## feature.add_plane

Adds a construction plane: a plane to sketch on where there's no face, like
20 mm above the ground, or tilted 30°. It isn't a body. It starts from a base
plane, a flat face, or another plane; turns by `angle` about a hinge line in it;
then moves `offset` along the way it then faces. A plane from a face moves with
the face. Draw on it with [`feature.add_sketch on=`](#featureadd_sketch). See
[Construction planes](../user-guide/planes.md).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `plane` | `xy`, `xz` or `yz` | no | Start from a base plane: `xy` (the ground, the default), `xz` (facing the front) or `yz` (facing the right) |
| `body` | step name | no | To start from a face: the step whose body has it |
| `face` | face number | no | With `body`: which flat face, as [`open --faces`](open.md#a-bodys-edges-and-faces) numbers them |
| `from` | step name | no | To start from another construction plane: its Plane step |
| `offset` | number (mm) | no | How far to move it along the way it faces, after turning. Below 0 moves it the other way. Default `0` |
| `angle` | number (degrees) | no | How far to tilt it about its hinge, the right-hand way about the hinge's direction (below 0, the other way). Default `0` |
| `hinge` | `x` or `y` | no | The line it tilts about: the starting plane's x or y direction, through its 0, 0. Default `x` |
| `edge` | edge number | no | Instead of `hinge`, starting from a face: a straight edge of that face to tilt about, as [`open --edges`](open.md#a-bodys-edges-and-faces) numbers them |
| `name` | text | no | Step name. Default `Plane1`, `Plane2`, ... |

A plane 20 mm above the ground, and a 10 mm square block standing on it:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save plane.sb feature.add_plane offset=20
plane: 1 step
  Plane1       ok  plane through 0.00,0.00,20.00 mm, facing 0.00,0.00,1.00
wrote plane.sb
$ sketchbillet_cli run --open plane.sb --save plane.sb feature.add_sketch on=Plane1
plane: 2 steps
  Plane1       ok  plane through 0.00,0.00,20.00 mm, facing 0.00,0.00,1.00
  Sketch1      ok  empty
wrote plane.sb
$ sketchbillet_cli run --open plane.sb --save plane.sb sketch.add_rectangle sketch=Sketch1 from=0,0 to=10,10
plane: 2 steps
  Plane1       ok  plane through 0.00,0.00,20.00 mm, facing 0.00,0.00,1.00
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
wrote plane.sb
$ sketchbillet_cli run --open plane.sb --save plane.sb feature.add_extrude sketch=Sketch1 distance=5
plane: 3 steps
  Plane1       ok  plane through 0.00,0.00,20.00 mm, facing 0.00,0.00,1.00
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
  Extrude1     ok  volume 500.00 mm^3  mass 0.62 g (PLA)
wrote plane.sb
```

Tilted 30° about its x: it faces up and a little toward the front (−y). Every
step after it moves with it:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open plane.sb feature.set_value feature=Plane1 setting=angle value=30
plane: 3 steps
  Plane1       ok  plane through 0.00,-10.00,17.32 mm, facing 0.00,-0.50,0.87
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
  Extrude1     ok  volume 500.00 mm^3  mass 0.62 g (PLA)
```

A plane that isn't a plane step can't hold a sketch:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open plane.sb feature.add_sketch on=Extrude1
error [sketch.not_a_plane]: Extrude1 isn't a construction plane. Use on= with a Plane step, like on=Plane1.
```

## feature.add_fillet

Rounds edges of a body: each edge becomes a round face of a radius, blending the
two faces it joined. Picked edges are kept by name, so the fillet stays on the
same edges when earlier steps change sizes. See [Fillet and chamfer](../user-guide/fillet-chamfer.md).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `body` | step name | yes | The step whose body it rounds, like `Extrude1` |
| `edges` | edge numbers | yes | Which edges, split by commas, like `9,12`. [`sketchbillet_cli open <design.sb> --edges <body>`](open.md) lists them with their numbers |
| `radius` | number (mm) | no | The round's radius. Default `1` |
| `name` | text | no | Step name. Default `Fillet1`, `Fillet2`, ... |

A 40 × 20 × 10 mm block, and its edges, numbered from the bottom up:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save block.sb feature.add_sketch
block: 1 step
  Sketch1      ok  empty
wrote block.sb
$ sketchbillet_cli run --open block.sb --save block.sb sketch.add_rectangle sketch=Sketch1 from=0,0 to=40,20
block: 1 step
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
wrote block.sb
$ sketchbillet_cli run --open block.sb --save block.sb feature.add_extrude sketch=Sketch1 distance=10
block: 2 steps
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
  Extrude1     ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
wrote block.sb
$ sketchbillet_cli open block.sb --edges Extrude1
block: 2 steps
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
  Extrude1     ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
edges of Extrude1: 12
   1  line           40.00 mm  at 20.00,0.00,0.00  between side from Line1 of Sketch1 (Extrude1) and start of Extrude1
   2  line           20.00 mm  at 0.00,10.00,0.00  between side from Line4 of Sketch1 (Extrude1) and start of Extrude1
   3  line           20.00 mm  at 40.00,10.00,0.00  between side from Line2 of Sketch1 (Extrude1) and start of Extrude1
   4  line           40.00 mm  at 20.00,20.00,0.00  between side from Line3 of Sketch1 (Extrude1) and start of Extrude1
   5  line           10.00 mm  at 0.00,0.00,5.00  between side from Line1 of Sketch1 (Extrude1) and side from Line4 of Sketch1 (Extrude1)
   6  line           10.00 mm  at 40.00,0.00,5.00  between side from Line1 of Sketch1 (Extrude1) and side from Line2 of Sketch1 (Extrude1)
   7  line           10.00 mm  at 0.00,20.00,5.00  between side from Line3 of Sketch1 (Extrude1) and side from Line4 of Sketch1 (Extrude1)
   8  line           10.00 mm  at 40.00,20.00,5.00  between side from Line2 of Sketch1 (Extrude1) and side from Line3 of Sketch1 (Extrude1)
   9  line           40.00 mm  at 20.00,0.00,10.00  between end of Extrude1 and side from Line1 of Sketch1 (Extrude1)
  10  line           20.00 mm  at 0.00,10.00,10.00  between end of Extrude1 and side from Line4 of Sketch1 (Extrude1)
  11  line           20.00 mm  at 40.00,10.00,10.00  between end of Extrude1 and side from Line2 of Sketch1 (Extrude1)
  12  line           40.00 mm  at 20.00,20.00,10.00  between end of Extrude1 and side from Line3 of Sketch1 (Extrude1)
```

Rounding the two long top edges, 9 and 12, by 3 mm:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open block.sb --save block.sb feature.add_fillet body=Extrude1 edges=9,12 radius=3
block: 3 steps
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
  Extrude1     ok  volume 8000.00 mm^3
  Fillet1      ok  volume 7845.49 mm^3  mass 9.73 g (PLA)
wrote block.sb
```

Each takes away a 3 × 3 mm square less a quarter circle, all along its 40 mm:
8000 − 2 × (3² − π × 3² ÷ 4) × 40 = 7845.49 mm³.

A radius that doesn't fit between the faces, or an edge number the body doesn't
have, gets a message that says what to change:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open block.sb feature.add_fillet body=Fillet1 edges=5 radius=12
block: 4 steps
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
  Extrude1     ok  volume 8000.00 mm^3
  Fillet1      ok  volume 7845.49 mm^3
  Fillet2      failed
    error [kernel.fillet.failed]: The edges couldn't be rounded. The radius may be too big for the faces next to them: try a smaller one.
```

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open block.sb feature.add_fillet body=Extrude1 edges=13
error: edges must be edge numbers of Extrude1 from 1 to 12, split by commas, like 1,3 (13 isn't one). To see them: sketchbillet_cli open <design.sb> --edges Extrude1
```

To change the radius later, use [`feature.set_value`](#featureset_value) with
`setting=radius`.

## feature.add_chamfer

Bevels edges of a body: each edge is cut off by a flat face, the same distance
back along both faces it joined. It works like [`feature.add_fillet`](#featureadd_fillet).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `body` | step name | yes | The step whose body it bevels |
| `edges` | edge numbers | yes | Which edges, split by commas, as `sketchbillet_cli open <design.sb> --edges <body>` lists them |
| `distance` | number (mm) | no | How far back from each edge the bevel starts, on both faces. Default `1` |
| `name` | text | no | Step name. Default `Chamfer1`, `Chamfer2`, ... |

A 40 × 20 × 10 mm box's four upright corners, edges 5 to 8, beveled by 2 mm:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save bevel.sb feature.add_box size=40,20,10
bevel: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
wrote bevel.sb
$ sketchbillet_cli run --open bevel.sb feature.add_chamfer body=Box1 edges=5,6,7,8 distance=2
bevel: 2 steps
  Box1         ok  volume 8000.00 mm^3
  Chamfer1     ok  volume 7920.00 mm^3  mass 9.82 g (PLA)
```

Each takes away a triangle with two 2 mm sides, 10 mm tall: 8000 − 4 × 2 × 10 = 7920 mm³.

## feature.set_edges

Changes which edges a Fillet or Chamfer changes. Use it when the step says it
can't find an edge, because an earlier change took the edge away: pick the edges
again, by their numbers in the body the step changes.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `feature` | step name | yes | The Fillet or Chamfer |
| `edges` | edge numbers | yes | Its new edges, as `sketchbillet_cli open <design.sb> --edges <body>` lists them |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open block.sb feature.set_edges feature=Fillet1 edges=5,6,7,8
block: 3 steps
  Sketch1      ok  4 lines, 8 constraints, free to move 4 ways
  Extrude1     ok  volume 8000.00 mm^3
  Fillet1      ok  volume 7922.74 mm^3  mass 9.82 g (PLA)
```

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open block.sb feature.set_edges feature=Extrude1 edges=1
error: Extrude1 isn't a Fillet or Chamfer, so it has no edges to pick. Pick a Fillet or Chamfer.
```

## feature.set_sketch_face

Puts a sketch on a flat face of a body, or picks its face again. Use it when a
sketch says it can't find the face it's on, because an earlier change took the
face away. What's drawn keeps its sketch x and y.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `feature` | step name | yes | The sketch |
| `body` | step name | yes | The step whose body has the face. It must come before the sketch |
| `face` | face number | yes | Which flat face, as `sketchbillet_cli open <design.sb> --faces <body>` numbers them |

The circle on the block's top, moved to its front (face 2), sticks out toward
the front instead:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open top.sb feature.set_sketch_face feature=Sketch1 body=Box1 face=2
top: 3 steps
  Box1         ok  volume 8000.00 mm^3
  Sketch1      ok  1 circle, 0 constraints, free to move 3 ways
  Extrude1     ok  volume 8628.32 mm^3  mass 10.70 g (PLA)
```

A curved face can't hold a sketch:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --save pin.sb feature.add_cylinder radius=5 height=10
pin: 1 step
  Cylinder1    ok  volume 785.40 mm^3  mass 0.97 g (PLA)
wrote pin.sb
$ sketchbillet_cli run --open pin.sb --save pin.sb feature.add_sketch
pin: 2 steps
  Cylinder1    ok  volume 785.40 mm^3  mass 0.97 g (PLA)
  Sketch1      ok  empty
wrote pin.sb
$ sketchbillet_cli open pin.sb --faces Cylinder1
pin: 2 steps
  Cylinder1    ok  volume 785.40 mm^3  mass 0.97 g (PLA)
  Sketch1      ok  empty
faces of Cylinder1: 3
   1  flat         78.54 mm^2  at 0.00,0.00,0.00  bottom of Cylinder1
   2  cylinder    314.16 mm^2  at 0.00,0.00,5.00  side of Cylinder1
   3  flat         78.54 mm^2  at 0.00,0.00,10.00  top of Cylinder1
$ sketchbillet_cli run --open pin.sb feature.set_sketch_face feature=Sketch1 body=Cylinder1 face=2
error [sketch.face_curved]: A sketch needs a flat face, and that face is curved. Pick a flat face of Cylinder1.
```

## document.set_units

Changes the unit the design shows its lengths in: millimeters, centimeters,
meters, inches or feet. Nothing changes size: SketchBillet keeps every length in mm
inside, and commands still take mm. The desktop app shows and takes every
length in the new unit (it's under **Document settings** in the feature tree),
and `sketchbillet_cli` prints volumes and sketch lengths in it. See
[Units](../user-guide/desktop-app.md#document-settings-and-units).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `unit` | `mm`, `cm`, `m`, `in` or `ft` | yes | The unit |

A 2 × 1 inch plate, 10 mm thick, shown in inches:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save plate.sb feature.add_box size=50.8,25.4,10
plate: 1 step
  Box1         ok  volume 12903.20 mm^3  mass 16.00 g (PLA)
wrote plate.sb
$ sketchbillet_cli run --open plate.sb --save plate.sb document.set_units unit=in
plate: 1 step
  Box1         ok  volume 0.79 in^3  mass 16.00 g (PLA)
wrote plate.sb
```

The volume is the same, written in cubic inches: 2 × 1 × 0.394 = 0.79 in^3. The
mass doesn't change either. A new step's numbers are still mm, so a 1 inch cube
is `size=25.4,25.4,25.4`:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open plate.sb feature.add_box name=Cube size=25.4,25.4,25.4
plate: 2 steps
  Box1         ok  volume 0.79 in^3  mass 16.00 g (PLA)
  Cube         ok  volume 1.00 in^3  mass 20.32 g (PLA)
```

Only the five units are known:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open plate.sb document.set_units unit=yards
error [command.arg_choice]: unit must be one of: mm, cm, m, in, ft.
```

## material.define

Adds a material of your own to the design, for a filament or stock SketchBillet doesn't
list. It's saved in the design. Defining a material with the same name again
changes it, and every step that uses it follows. SketchBillet's own materials can't be
changed: give yours another name, like `My PLA`.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `name` | text | yes | The material's name |
| `density` | number | yes | Density in g/cm³, from 0.01 to 25. Water is 1; the maker's data sheet has it |
| `color` | text | no | Its color in the viewer, as `#` and six hex digits, like `#3366cc`. Default `#9eb2cc` |
| `youngs_modulus` | number | no | Stiffness (Young's modulus) in GPa. Default 0, meaning unknown |
| `poissons_ratio` | number | no | Poisson's ratio, 0 to 0.5. Default 0, meaning unknown |
| `yield_strength` | number | no | Yield strength in MPa. Default 0, meaning unknown |
| `cost_per_kg` | number | no | Price per kilogram. Default 0, meaning unknown |

<!-- cli-example -->
```console
$ sketchbillet_cli demo tag.sb
wrote tag.sb
$ sketchbillet_cli run --open tag.sb --save tag.sb material.define name="Blue PETG" density=1.27 color=#3366cc cost_per_kg=25
Demo tag: 3 steps
  Plate        ok  volume 7200.00 mm^3
  Hole         ok  volume 117.81 mm^3
  Tag          ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
wrote tag.sb
$ sketchbillet_cli run --open tag.sb --save tag.sb feature.set_material feature=Plate material="Blue PETG"
Demo tag: 3 steps
  Plate        ok  volume 7200.00 mm^3
  Hole         ok  volume 117.81 mm^3
  Tag          ok  volume 7121.46 mm^3  mass 9.04 g (Blue PETG)
wrote tag.sb
$ sketchbillet_cli materials tag.sb
material                density stiffness  poisson    yield   price
                         g/cm^3       GPa               MPa  per kg
...
Demo tag's own:
Blue PETG                  1.27         -        -        -   25.00
```

Numbers that can't be right are refused:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli demo tag.sb
wrote tag.sb
$ sketchbillet_cli run --open tag.sb material.define name=Fluff density=0
error [material.density]: A material's density must be between 0.01 and 25 g/cm³. Water is 1 g/cm³, PLA 1.24, steel 7.87.
```

## material.delete

Removes a material you added. A material a step uses can't be removed: pick
another material for that step first. SketchBillet's own materials can't be removed.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `name` | text | yes | The material's name |

<!-- cli-example -->
```console
$ sketchbillet_cli demo tag.sb
wrote tag.sb
$ sketchbillet_cli run --open tag.sb --save tag.sb material.define name=Cork density=0.24
Demo tag: 3 steps
  Plate        ok  volume 7200.00 mm^3
  Hole         ok  volume 117.81 mm^3
  Tag          ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
wrote tag.sb
$ sketchbillet_cli run --open tag.sb --save tag.sb material.delete name=Cork
Demo tag: 3 steps
  Plate        ok  volume 7200.00 mm^3
  Hole         ok  volume 117.81 mm^3
  Tag          ok  volume 7121.46 mm^3  mass 8.83 g (PLA)
wrote tag.sb
```

## parameter.set

Adds a [parameter](../user-guide/parameters.md): a value with a name, like
`wall = 3 mm`, that other parameters can use, like `height = wall * 4`. Setting
a name that's already there changes it, and every parameter,
[sketch dimension](#sketchset_value) and [step number](#featureset_value) that uses it follows. `sketchbillet_cli` lists the parameters after the steps, with what each formula
works out to.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `name` | text | yes | Its name: letters, digits and `_`, starting with a letter, like `wall` or `hole_2`. Upper and lower case count: `Wall` isn't `wall` |
| `value` | text | yes | Its value or formula, like `3 mm`, `1.5 in`, `30 deg`, `4` or `wall * 2 + 1 mm`. Put it in quotes if it has spaces |
| `note` | text | no | What it's for. Leave it out to keep the note it has |

A formula can use numbers with units (`mm`, `cm`, `m`, `in`, `ft`, `deg`, `rad`),
other parameters, `+ - * / ^`, brackets, `pi`, and `sqrt`, `abs`, `min`, `max`,
`sin`, `cos`, `tan`, `asin`, `acos` and `atan`. A number without a unit is a
plain number, like a count.

<!-- cli-example -->
```console
$ sketchbillet_cli run --save box.sb parameter.set name=wall value="3 mm" note="How thick the walls are"
box: 0 steps
Parameters:
  wall = 3 mm
wrote box.sb
$ sketchbillet_cli run --open box.sb --save box.sb parameter.set name=height value="wall * 4 + 1 in"
box: 0 steps
Parameters:
  wall   = 3 mm
  height = wall * 4 + 1 in  (37.4 mm)
wrote box.sb
$ sketchbillet_cli run --open box.sb --save box.sb parameter.set name=wall value="2 mm"
box: 0 steps
Parameters:
  wall   = 2 mm
  height = wall * 4 + 1 in  (33.4 mm)
wrote box.sb
```

Changing `wall` changed `height` too. Units are checked, so a length can't be
added to a plain number:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open box.sb parameter.set name=depth value="wall + 2"
error [expression.units]: SketchBillet can't add 2 to wall: wall is a length and 2 is a plain number. Give both the same kind of unit, like 2 mm.
```

A change that would break another parameter is refused, and so is one that
makes parameters use each other in a loop:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open box.sb parameter.set name=wall value="height / 4"
error [parameter.loop]: wall uses height and height uses wall, so SketchBillet can't work either out. Change one so it doesn't use the other.
```

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open box.sb parameter.set name=wall value=2
error [parameter.breaks]: Changing wall to 2 would stop height working: SketchBillet can't add 1 in to wall * 4: wall * 4 is a plain number and 1 in is a length. Give both the same kind of unit.
```

## parameter.rename

Gives a parameter a new name. Every formula that uses it, in other parameters,
sketch dimensions and steps' numbers, changes to the new name, so nothing breaks.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `name` | text | yes | The parameter's name now |
| `to` | text | yes | Its new name |

<!-- cli-example -->
```console
$ sketchbillet_cli run --save box.sb parameter.set name=wall value="3 mm"
box: 0 steps
Parameters:
  wall = 3 mm
wrote box.sb
$ sketchbillet_cli run --open box.sb --save box.sb parameter.set name=height value="wall * 4"
box: 0 steps
Parameters:
  wall   = 3 mm
  height = wall * 4  (12 mm)
wrote box.sb
$ sketchbillet_cli run --open box.sb --save box.sb parameter.rename name=wall to=thickness
box: 0 steps
Parameters:
  thickness = 3 mm
  height    = thickness * 4  (12 mm)
wrote box.sb
```

## parameter.delete

Removes a parameter. One that another parameter, a sketch dimension or a step's
number uses can't be removed: change or delete that one first.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `name` | text | yes | The parameter's name |

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open box.sb parameter.delete name=thickness
error [parameter.in_use]: height uses thickness, so thickness can't be deleted. Change height so it doesn't use thickness first, or delete height too.
```

<!-- cli-example -->
```console
$ sketchbillet_cli run --open box.sb --save box.sb parameter.delete name=height
box: 0 steps
Parameters:
  thickness = 3 mm
wrote box.sb
```

## assembly.new

Makes a new, empty design an **assembly**: a design made of parts placed
together, like a car made of a body and four wheels, instead of steps. Each
part placed in it is a **component**: four wheels are four components of one
part, Wheel, named Wheel 1 to Wheel 4. The first component put in is
**grounded**, fixed where it is.

Run it on a new design (with `--save` and no `--open`). A design with steps
can't become an assembly: start the assembly in a new file, and put the part in
it with [`component.insert`](#componentinsert). An assembly has no steps of its
own, so step commands (`feature.`, `sketch.` and `folder.`) say so. The desktop
app doesn't show assemblies yet: list one with
[`sketchbillet_cli open Car.sb --components`](open.md#an-assembly).

It has no settings.

<!-- cli-example -->
```console
$ sketchbillet_cli run --save Car.sb assembly.new
Car: assembly, 0 components, 0 parts
wrote Car.sb
```

## assembly.from_bodies

**Make Parts from Bodies.** Makes a new, empty design an assembly of the bodies
of a part in a `.sb` file: one inside part for each body, named after its step,
with a copy of the steps that make it. Each component is placed where its body
was, the first is grounded, and the rest are free: join them with
[`joint.add`](#jointadd). The file isn't changed.

- A body and its **linked copies** (made with
  [`feature.add_move copy=true`](#featureadd_move)) become one part, with a
  component for each copy: four wheels made with linked copies are Wheel x4.
- A body the steps only **look at**, like the body a sketch is drawn on, comes
  along in the part [for reference](#featurereference): see-through, with no
  mass, so the sketch still finds its face.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `file` | file name | yes | The part with the bodies, like `toy.sb` |
| `bodies` | step names | no | Just these bodies, separated by commas, like `Wheel,Body`. Leave it out for every finished body |

A toy car made as one part: a body, a wheel, and a linked copy of the wheel
60 mm along. Making parts from its bodies gives two parts, and the wheel twice:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save toy.sb feature.add_box name=Body size=80,40,10
toy: 1 step
  Body         ok  volume 32000.00 mm^3  mass 39.68 g (PLA)
wrote toy.sb
$ sketchbillet_cli run --open toy.sb --save toy.sb feature.add_cylinder name=Wheel radius=12 height=6 base=10,0,12 axis=0,-1,0
toy: 2 steps
  Body         ok  volume 32000.00 mm^3  mass 39.68 g (PLA)
  Wheel        ok  volume 2714.34 mm^3  mass 3.37 g (PLA)
wrote toy.sb
$ sketchbillet_cli run --open toy.sb --save toy.sb feature.add_move body=Wheel copy=true by=60,0,0 name=Wheel2
toy: 3 steps
  Body         ok  volume 32000.00 mm^3  mass 39.68 g (PLA)
  Wheel        ok  volume 2714.34 mm^3  mass 3.37 g (PLA)
  Wheel2       ok  volume 2714.34 mm^3  mass 3.37 g (PLA)
wrote toy.sb
$ sketchbillet_cli run --save car.sb assembly.from_bodies file=toy.sb
car: assembly, 3 components, 2 parts
  Body 1       Body       grounded at 0, 0, 0 mm
  Wheel 1      Wheel      free     at 0, 0, 0 mm
  Wheel 2      Wheel      free     at 60, 0, 0 mm
Parts:
  Body         1 step   ok        mass 39.68 g (PLA), 1 in the assembly
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
Mass in all: 46.41 g (weighs 0.455 N)
Balance point: 40, 16.66, 6.02 mm
wrote car.sb
```

Pick bodies with `bodies=`. A name that isn't a step says which bodies there
are:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --save wheel.sb assembly.from_bodies file=toy.sb bodies=Tire
error [parts.no_such_body]: toy has no step called Tire. Its finished bodies are: Body, Wheel, Wheel2.
```

It needs a new design, so use `--save` without `--open`:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open toy.sb assembly.from_bodies file=toy.sb
error [assembly.not_empty]: toy isn't a new, empty design, so it can't become an assembly. Start a new design for the parts.
```

## component.new

Adds an empty part, made inside the assembly, and a component of it at the
assembly's origin (or `at`). The part's steps come later: editing a part inside
an assembly comes with the desktop app's assemblies.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `name` | text | no | The part's name, like `Lid`. Default `Part1`, `Part2`, ... |
| `at` | x,y,z | no | Where the part's origin goes in the assembly, in mm. Default `0,0,0` |

<!-- cli-example -->
```console
$ sketchbillet_cli run --save Box.sb assembly.new
...
$ sketchbillet_cli run --open Box.sb --save Box.sb component.new name=Lid at=0,0,30
Box: assembly, 1 component, 1 part
  Lid 1        Lid        grounded at 0, 0, 30 mm
Parts:
  Lid          0 steps  ok        no bodies yet, 1 in the assembly
Mass in all: 0.00 g (weighs 0.000 N)
wrote Box.sb
```

## component.insert

Puts a part from a `.sb` file into the assembly, with one or more components of
it in a row. The part stays **linked** to its file: change `Wheel.sb`, and the
assembly uses the new Wheel the next time it opens. The assembly keeps a copy of
the part too, so it still opens if the file goes missing. With `link=false` the
part goes in as an **inside part** instead: only the copy, which doesn't follow
the file. See [Linked and inside parts](../user-guide/assemblies.md#linked-and-inside-parts).
Putting in a part the assembly has already only adds components. A component's name is its part's
name and a number, so name the part's file the way you want its components
called: `Wheel.sb` gives Wheel 1, Wheel 2, ...

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `file` | text | yes | The part's `.sb` file, like `Wheel.sb` |
| `count` | whole number | no | How many, from 1 to 100. Default 1 |
| `at` | x,y,z | no | Where the first one's origin goes, in mm. Default `0,0,0` |
| `step` | x,y,z | no | How far each one is from the one before, in mm, like `25,0,0`. Default `0,0,0` |
| `link` | true or false | no | `true` to follow the file (a linked part), `false` to keep only a copy (an inside part). Default `true` |

A car: a body, and four wheels in a row beside it. Each part says which file
it's linked to.

<!-- cli-example -->
```console
$ sketchbillet_cli run --save Body.sb feature.add_box size=80,40,10
...
$ sketchbillet_cli run --save Wheel.sb feature.add_cylinder radius=12 height=6
...
$ sketchbillet_cli run --save Car.sb assembly.new
...
$ sketchbillet_cli run --open Car.sb --save Car.sb component.insert file=Body.sb
...
$ sketchbillet_cli run --open Car.sb --save Car.sb component.insert file=Wheel.sb count=4 at=0,-20,0 step=25,0,0
Car: assembly, 5 components, 2 parts
  Body 1       Body       grounded at 0, 0, 0 mm
  Wheel 1      Wheel      free     at 0, -20, 0 mm
  Wheel 2      Wheel      free     at 25, -20, 0 mm
  Wheel 3      Wheel      free     at 50, -20, 0 mm
  Wheel 4      Wheel      free     at 75, -20, 0 mm
Parts:
  Body         1 step   ok        mass 39.68 g (PLA), 1 in the assembly
    linked to Body.sb
  Wheel        1 step   ok        mass 3.37 g (PLA), 4 in the assembly
    linked to Wheel.sb
Mass in all: 53.14 g (weighs 0.521 N)
Balance point: 39.37, 9.87, 4.49 mm
wrote Car.sb
```

An assembly can't go inside another assembly yet:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --save Truck.sb assembly.new
...
$ sketchbillet_cli run --save Car.sb assembly.new
...
$ sketchbillet_cli run --open Car.sb component.insert file=Truck.sb
error [assembly.sub]: Truck is an assembly. Assemblies inside assemblies come in a later version: insert its parts one at a time for now.
```

## component.add

Puts more of a part the assembly has already in it, in a row, as
[`component.insert`](#componentinsert) does, without its file.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `part` | text | yes | The part's name, like `Wheel` |
| `count` | whole number | no | How many, from 1 to 100. Default 1 |
| `at` | x,y,z | no | Where the first one's origin goes, in mm. Default `0,0,0` |
| `step` | x,y,z | no | How far each one is from the one before, in mm. Default `0,0,0` |

<!-- cli-example -->
```console
$ sketchbillet_cli run --save Car.sb assembly.new
...
$ sketchbillet_cli run --open Car.sb --save Car.sb component.insert file=Wheel.sb
...
$ sketchbillet_cli run --open Car.sb --save Car.sb component.add part=Wheel count=3 at=0,30,0 step=0,30,0
Car: assembly, 4 components, 1 part
  Wheel 1      Wheel      grounded at 0, 0, 0 mm
  Wheel 2      Wheel      free     at 0, 30, 0 mm
  Wheel 3      Wheel      free     at 0, 60, 0 mm
  Wheel 4      Wheel      free     at 0, 90, 0 mm
Parts:
  Wheel        1 step   ok        mass 3.37 g (PLA), 4 in the assembly
    linked to Wheel.sb
Mass in all: 13.46 g (weighs 0.132 N)
Balance point: 0, 45, 3 mm
wrote Car.sb
```

## component.ground

Fixes a component where it is (**grounded**), or lets it go. Later, joints
place the other components from the grounded ones.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `component` | text | yes | The component, like `Body 1` |
| `grounded` | true or false | no | `true` to fix it, `false` to let it go. Default `true` |

<!-- cli-example -->
```console
$ sketchbillet_cli run --save Car.sb assembly.new
...
$ sketchbillet_cli run --open Car.sb --save Car.sb component.insert file=Wheel.sb count=2 step=30,0,0
...
$ sketchbillet_cli run --open Car.sb --save Car.sb component.ground component="Wheel 1" grounded=false
...
$ sketchbillet_cli run --open Car.sb --save Car.sb component.ground component="Wheel 2"
Car: assembly, 2 components, 1 part
  Wheel 1      Wheel      free     at 0, 0, 0 mm
  Wheel 2      Wheel      grounded at 30, 0, 0 mm
Parts:
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 6.73 g (weighs 0.066 N)
Balance point: 15, 0, 3 mm
wrote Car.sb
```

## component.place

Moves a component somewhere else in the assembly, and turns it if you like. Its
part's origin goes to `origin`, and its part's x and z face along `x` and `z`
(they're made square to each other, keeping `z`).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `component` | text | yes | The component, like `Wheel 2` |
| `origin` | x,y,z | yes | Where its part's origin goes, in mm |
| `x` | x,y,z | no | Which way its part's x faces. Default: as it is |
| `z` | x,y,z | no | Which way its part's z faces. Default: as it is |

A wheel stood on its edge, facing out to the side (its z along -y):

<!-- cli-example -->
```console
$ sketchbillet_cli run --save Car.sb assembly.new
...
$ sketchbillet_cli run --open Car.sb --save Car.sb component.insert file=Wheel.sb count=2
...
$ sketchbillet_cli run --open Car.sb --save Car.sb component.place component="Wheel 2" origin=40,-32,12 z=0,-1,0
...
$ sketchbillet_cli open Car.sb --components
Car: assembly, 2 components, 1 part
  Wheel 1      Wheel      grounded at 0, 0, 0 mm
    facing x 1, 0, 0, z 0, 0, 1
  Wheel 2      Wheel      free     at 40, -32, 12 mm
    facing x 1, 0, 0, z 0, -1, 0
Parts:
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 6.73 g (weighs 0.066 N)
Balance point: 20, -17.5, 7.5 mm
```

## component.rename

Gives a component a new name. No other component may have it.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `component` | text | yes | The component, like `Wheel 1` |
| `name` | text | yes | Its new name |

<!-- cli-example -->
```console
$ sketchbillet_cli run --save Car.sb assembly.new
...
$ sketchbillet_cli run --open Car.sb --save Car.sb component.insert file=Wheel.sb count=2
...
$ sketchbillet_cli run --open Car.sb --save Car.sb component.rename component="Wheel 2" name="Spare wheel"
Car: assembly, 2 components, 1 part
  Wheel 1      Wheel      grounded at 0, 0, 0 mm
  Spare wheel  Wheel      free     at 0, 0, 0 mm
Parts:
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 6.73 g (weighs 0.066 N)
Balance point: 0, 0, 3 mm
wrote Car.sb
```

## component.delete

Takes a component out of the assembly. Its part goes too when no other
component uses it.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `component` | text | yes | The component, like `Wheel 4` |

<!-- cli-example -->
```console
$ sketchbillet_cli run --save Car.sb assembly.new
...
$ sketchbillet_cli run --open Car.sb --save Car.sb component.insert file=Wheel.sb count=2
...
$ sketchbillet_cli run --open Car.sb --save Car.sb component.delete component="Wheel 2"
Car: assembly, 1 component, 1 part
  Wheel 1      Wheel      grounded at 0, 0, 0 mm
Parts:
  Wheel        1 step   ok        mass 3.37 g (PLA), 1 in the assembly
    linked to Wheel.sb
Mass in all: 3.37 g (weighs 0.033 N)
Balance point: 0, 0, 3 mm
wrote Car.sb
```

A name that isn't one of its components says which ones it has:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --save Car.sb assembly.new
...
$ sketchbillet_cli run --open Car.sb --save Car.sb component.insert file=Wheel.sb count=2
...
$ sketchbillet_cli run --open Car.sb component.delete component="Wheel 9"
error [assembly.no_component]: Car has no component called Wheel 9. Its components are: Wheel 1, Wheel 2.
```

## joint.add

Joins two components. The second one (`b`) moves so its side meets the first
one's (`a`), the two pointing at each other, like a peg dropped into a hole. Then
it stays there (`rigid`), turns there like a hinge (`revolute`) or slides there
(`slider`). See [Joints](../user-guide/assemblies.md#joints) for how sides are
picked and which way they point.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `a` | side | yes | The side that stays, like `Tray 1:edge:12` |
| `b` | side | yes | The side that moves to meet it, like `Cover 1:edge:4` |
| `kind` | `rigid`, `revolute` or `slider` | no | How it can still move. Default `rigid` |
| `value` | number | no | How far it's turned (degrees) or slid (mm). Default 0 |
| `lowest`, `highest` | number | no | The value's limits (degrees or mm). Default none |
| `rest` | number | no | Where Reset Joints puts the value back to. Default 0 |
| `flip` | true or false | no | `true` turns the second side round, so the two point the same way. Default false |
| `angle` | number | no | Turns the second side about the joint, in degrees. Default 0 |
| `offset` | number | no | A gap between the two sides, along the joint, in mm. Default 0 |
| `off` | true or false | no | `true` turns it off: it places nothing |
| `name` | text | no | Its name. Default `Joint1`, `Joint2`, ... |

A **side** is a component and what's picked on it, by the numbers
[`open --edges`, `--faces` or `--points`](open.md#a-components-edges-faces-and-points)
lists for it:

| Side | Its point | Its direction |
| --- | --- | --- |
| `Wheel 1` | The part's origin | The part's z |
| `Wheel 1:edge:3`, a round edge | The circle's center | Straight out of the flat face it's on |
| `Tray 1:edge:12`, a straight edge | Its middle (`:start` or `:end` for an end) | Along it |
| `Box 1:face:6`, a flat face | Its center | Straight out of it |
| `Arm 1:point:4` | The point | The part's z |

A part with more than one body names it too: `Wheel 1:Hub:edge:3`.

A tray with a cover on a hinge along its back edge. The tray's top back edge is
its edge 12, and the cover's bottom back edge its edge 4. Both point along x, so
`flip=true` keeps the cover the right way up:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save Tray.sb feature.add_box size=40,40,10
...
$ sketchbillet_cli run --save Cover.sb feature.add_box size=40,40,4
...
$ sketchbillet_cli run --save Case.sb assembly.new
...
$ sketchbillet_cli run --open Case.sb --save Case.sb component.insert file=Tray.sb
...
$ sketchbillet_cli run --open Case.sb --save Case.sb component.insert file=Cover.sb at=60,0,0
...
$ sketchbillet_cli run --open Case.sb --save Case.sb joint.add kind=revolute a="Tray 1:edge:12" b="Cover 1:edge:4" flip=true lowest=-110 highest=0
Case: assembly, 2 components, 2 parts
  Tray 1       Tray       grounded at 0, 0, 0 mm
  Cover 1      Cover      joined   at 0, 0, 10 mm
Joints:
  Joint1       revolute  Cover 1 on Tray 1, at 0°, from -110° to 0°
Parts:
  Tray         1 step   ok        mass 19.84 g (PLA), 1 in the assembly
    linked to Tray.sb
  Cover        1 step   ok        mass 7.94 g (PLA), 1 in the assembly
    linked to Cover.sb
Mass in all: 27.78 g (weighs 0.272 N)
Balance point: 20, 20, 7 mm
wrote Case.sb
```

A side that isn't on the component says how to find the numbers:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open Case.sb joint.add a="Tray 1:edge:20" b="Cover 1"
error: a's edge must be from 1 to 12 on Tray 1 (20 isn't one). To see them: sketchbillet_cli open <design.sb> --edges "Tray 1"
```

## joint.set

Changes a joint: most often its `value`, how far it's turned or slid. Settings
left out stay as they are. It takes the same settings as
[`joint.add`](#jointadd), and `joint`, the joint to change. `limits=false` takes
its lowest and highest away. Changing its `kind` sets its value and limits back
to none.

Opening the cover (above) by 100°. It turns about the hinge's x, so opening it
upward is a turn the negative way:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Case.sb --save Case.sb joint.set joint=Joint1 value=-100
Case: assembly, 2 components, 2 parts
  Tray 1       Tray       grounded at 0, 0, 0 mm
  Cover 1      Cover      joined   at 0, 46.95, 49.39 mm
Joints:
  Joint1       revolute  Cover 1 on Tray 1, at -100°, from -110° to 0°
Parts:
  Tray         1 step   ok        mass 19.84 g (PLA), 1 in the assembly
    linked to Tray.sb
  Cover        1 step   ok        mass 7.94 g (PLA), 1 in the assembly
    linked to Cover.sb
Mass in all: 27.78 g (weighs 0.272 N)
Balance point: 20, 27.27, 11.96 mm
wrote Case.sb
```

A value past its limits says what they are:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open Case.sb joint.set joint=Joint1 value=-120
error [joint.out_of_limits]: Joint1 turns from -110° to 0°, so it can't be -120°. Pick a value between them, or change its limits.
```

## joint.reset

Puts joints back to their rest values (`rest=`, 0 unless it's set): the cover
shut, the arm down. It's one step of Undo for all of them.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `joint` | text | no | Just this joint, like `Joint1`. Default: every joint |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Case.sb joint.reset
Case: assembly, 2 components, 2 parts
  Tray 1       Tray       grounded at 0, 0, 0 mm
  Cover 1      Cover      joined   at 0, 0, 10 mm
Joints:
  Joint1       revolute  Cover 1 on Tray 1, at 0°, from -110° to 0°
Parts:
  Tray         1 step   ok        mass 19.84 g (PLA), 1 in the assembly
    linked to Tray.sb
  Cover        1 step   ok        mass 7.94 g (PLA), 1 in the assembly
    linked to Cover.sb
Mass in all: 27.78 g (weighs 0.272 N)
Balance point: 20, 20, 7 mm
```

## joint.delete

Takes a joint out. The component it placed goes back where it was before it was
joined, free to move.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `joint` | text | yes | The joint, like `Joint1` |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Case.sb --save Case.sb joint.delete joint=Joint1
Case: assembly, 2 components, 2 parts
  Tray 1       Tray       grounded at 0, 0, 0 mm
  Cover 1      Cover      free     at 60, 0, 0 mm
Parts:
  Tray         1 step   ok        mass 19.84 g (PLA), 1 in the assembly
    linked to Tray.sb
  Cover        1 step   ok        mass 7.94 g (PLA), 1 in the assembly
    linked to Cover.sb
Mass in all: 27.78 g (weighs 0.272 N)
Balance point: 37.14, 20, 4.14 mm
wrote Case.sb
```

## press_fit.add

Marks two components as a **press fit**: meant to overlap a little, like an
axle pushed into a hole a bit smaller than it, so it holds tight.
[`check`](check.md) leaves them out of the overlaps, and says if they don't
overlap at all (they'd be loose). It's the same either way round.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `a` | text | yes | One component, like `Axle 1` |
| `b` | text | yes | The other, like `Wheel 1` |

A wheel (`Disc.sb`) with a 4.8 mm hole, on an axle 5 mm across: they overlap
by a ring 0.1 mm thick, π × (2.5² − 2.4²) mm² × 6 mm = 9.24 mm³.

<!-- cli-example -->
```console
$ sketchbillet_cli run --save Disc.sb feature.add_cylinder radius=12 height=6 name=Disc
...
$ sketchbillet_cli run --open Disc.sb --save Disc.sb feature.add_cylinder radius=2.4 height=10 base=0,0,-2 name=Hole
...
$ sketchbillet_cli run --open Disc.sb --save Disc.sb feature.add_boolean name=Wheel operation=cut a=Disc b=Hole
...
$ sketchbillet_cli run --save Axle.sb feature.add_cylinder radius=2.5 height=30 base=0,0,-12
...
$ sketchbillet_cli run --save Toy.sb assembly.new
...
$ sketchbillet_cli run --open Toy.sb --save Toy.sb component.insert file=Axle.sb
...
$ sketchbillet_cli run --open Toy.sb --save Toy.sb component.insert file=Disc.sb
...
$ sketchbillet_cli run --open Toy.sb --save Toy.sb press_fit.add a="Axle 1" b="Disc 1"
Toy: assembly, 2 components, 2 parts
  Axle 1       Axle       grounded at 0, 0, 0 mm
  Disc 1       Disc       free     at 0, 0, 0 mm
Press fits:
  Axle 1 and Disc 1
Parts:
  Axle         1 step   ok        mass 0.73 g (PLA), 1 in the assembly
    linked to Axle.sb
  Disc         3 steps  ok        mass 3.23 g (PLA), 1 in the assembly
    linked to Disc.sb
Mass in all: 3.96 g (weighs 0.039 N)
Balance point: 0, 0, 3 mm
wrote Toy.sb
$ sketchbillet_cli check Toy.sb
Toy: no components overlap, but for 1 press fit (2 components, 1 pair close enough to check).
Axle 1 and Disc 1 overlap by 9.24 mm^3, around x 0, y 0, z 3 mm: they're a press fit, so that's meant.
```

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open Toy.sb press_fit.add a="Disc 1" b="Axle 1"
error [press_fit.exists]: Disc 1 and Axle 1 are a press fit already.
```

## press_fit.delete

Unmarks a press fit: the two components shouldn't overlap after all, and
[`check`](check.md) looks at them again.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `a` | text | yes | One component, like `Axle 1` |
| `b` | text | yes | The other, like `Wheel 1` |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Toy.sb --save Toy.sb press_fit.delete a="Axle 1" b="Disc 1"
Toy: assembly, 2 components, 2 parts
  Axle 1       Axle       grounded at 0, 0, 0 mm
  Disc 1       Disc       free     at 0, 0, 0 mm
Parts:
  Axle         1 step   ok        mass 0.73 g (PLA), 1 in the assembly
    linked to Axle.sb
  Disc         3 steps  ok        mass 3.23 g (PLA), 1 in the assembly
    linked to Disc.sb
Mass in all: 3.96 g (weighs 0.039 N)
Balance point: 0, 0, 3 mm
wrote Toy.sb
```

## explode.add

Adds an **exploded view**: the components pulled apart, step by step, to show
how they go together, for pictures and instructions. It never moves the
components themselves, or changes the joints: it's only a way to look at the
assembly. Add its steps with [`explode.add_step`](#explodeadd_step), and see
where it moves each component with [`open --exploded`](open.md#an-exploded-view).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `name` | text | no | Its name. Default the next free one of `Exploded 1`, `Exploded 2`, ... |

A car: a body, and two wheels.

<!-- cli-example -->
```console
$ sketchbillet_cli run --save Body.sb feature.add_box size=80,40,10
...
$ sketchbillet_cli run --save Wheel.sb feature.add_cylinder radius=12 height=6
...
$ sketchbillet_cli run --save Car.sb assembly.new
...
$ sketchbillet_cli run --open Car.sb --save Car.sb component.insert file=Body.sb
...
$ sketchbillet_cli run --open Car.sb --save Car.sb component.insert file=Wheel.sb count=2 at=10,-6,0 step=60,0,0
...
$ sketchbillet_cli run --open Car.sb --save Car.sb explode.add
Car: assembly, 3 components, 2 parts
  Body 1       Body       grounded at 0, 0, 0 mm
  Wheel 1      Wheel      free     at 10, -6, 0 mm
  Wheel 2      Wheel      free     at 70, -6, 0 mm
Exploded views:
  Exploded 1: 0 steps
Parts:
  Body         1 step   ok        mass 39.68 g (PLA), 1 in the assembly
    linked to Body.sb
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 46.41 g (weighs 0.455 N)
Balance point: 40, 16.23, 4.71 mm
wrote Car.sb
```

## explode.add_step

Adds a step to an exploded view: it slides some components along a direction,
by a distance, after the steps before it. A component in two steps moves by
both.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `view` | text | yes | The exploded view, like `Exploded 1` |
| `components` | text | yes | The components it slides, like `"Wheel 1, Wheel 2"` |
| `direction` | x,y,z | yes | Which way, like `0,0,1` for up or `0,-1,0` to the front |
| `distance` | number | yes | How far, in mm |

Both wheels 20 mm to the front, then Wheel 2 another 15 mm to the right:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Car.sb --save Car.sb explode.add_step view="Exploded 1" components="Wheel 1, Wheel 2" direction=0,-1,0 distance=20
...
$ sketchbillet_cli run --open Car.sb --save Car.sb explode.add_step view="Exploded 1" components="Wheel 2" direction=1,0,0 distance=15
Car: assembly, 3 components, 2 parts
  Body 1       Body       grounded at 0, 0, 0 mm
  Wheel 1      Wheel      free     at 10, -6, 0 mm
  Wheel 2      Wheel      free     at 70, -6, 0 mm
Exploded views:
  Exploded 1: 2 steps
    1. Wheel 1, Wheel 2: 20 mm along 0, -1, 0
    2. Wheel 2: 15 mm along 1, 0, 0
Parts:
  Body         1 step   ok        mass 39.68 g (PLA), 1 in the assembly
    linked to Body.sb
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 46.41 g (weighs 0.455 N)
Balance point: 40, 16.23, 4.71 mm
wrote Car.sb
```

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open Car.sb explode.add_step view="Exploded 1" components="Wheel 1" direction=0,0,0 distance=5
error [explode.direction]: Step 3 of Exploded 1 needs a direction to slide in, like 0,0,1 for up.
```

## explode.set_step

Changes a step of an exploded view: what it slides, which way, or how far.
Settings left out stay as they are.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `view` | text | yes | The exploded view, like `Exploded 1` |
| `step` | whole number | yes | Which step: 1 for the first |
| `components` | text | no | The components it slides, like `"Wheel 1, Wheel 2"` |
| `direction` | x,y,z | no | Which way |
| `distance` | number | no | How far, in mm |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Car.sb --save Car.sb explode.set_step view="Exploded 1" step=1 distance=30
Car: assembly, 3 components, 2 parts
  Body 1       Body       grounded at 0, 0, 0 mm
  Wheel 1      Wheel      free     at 10, -6, 0 mm
  Wheel 2      Wheel      free     at 70, -6, 0 mm
Exploded views:
  Exploded 1: 2 steps
    1. Wheel 1, Wheel 2: 30 mm along 0, -1, 0
    2. Wheel 2: 15 mm along 1, 0, 0
Parts:
  Body         1 step   ok        mass 39.68 g (PLA), 1 in the assembly
    linked to Body.sb
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 46.41 g (weighs 0.455 N)
Balance point: 40, 16.23, 4.71 mm
wrote Car.sb
```

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open Car.sb explode.set_step view="Exploded 1" step=3 distance=30
error [explode.no_step]: Exploded 1 has steps 1 to 2, so there's no step 3.
```

## explode.delete_step

Takes a step out of an exploded view. The steps after it move up one.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `view` | text | yes | The exploded view, like `Exploded 1` |
| `step` | whole number | yes | Which step: 1 for the first |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Car.sb --save Car.sb explode.delete_step view="Exploded 1" step=2
Car: assembly, 3 components, 2 parts
  Body 1       Body       grounded at 0, 0, 0 mm
  Wheel 1      Wheel      free     at 10, -6, 0 mm
  Wheel 2      Wheel      free     at 70, -6, 0 mm
Exploded views:
  Exploded 1: 1 step
    1. Wheel 1, Wheel 2: 30 mm along 0, -1, 0
Parts:
  Body         1 step   ok        mass 39.68 g (PLA), 1 in the assembly
    linked to Body.sb
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 46.41 g (weighs 0.455 N)
Balance point: 40, 16.23, 4.71 mm
wrote Car.sb
```

## explode.rename

Gives an exploded view a new name.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `view` | text | yes | The exploded view, like `Exploded 1` |
| `name` | text | yes | Its new name, like `Wheels off` |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Car.sb --save Car.sb explode.rename view="Exploded 1" name="Wheels off"
Car: assembly, 3 components, 2 parts
  Body 1       Body       grounded at 0, 0, 0 mm
  Wheel 1      Wheel      free     at 10, -6, 0 mm
  Wheel 2      Wheel      free     at 70, -6, 0 mm
Exploded views:
  Wheels off: 1 step
    1. Wheel 1, Wheel 2: 30 mm along 0, -1, 0
Parts:
  Body         1 step   ok        mass 39.68 g (PLA), 1 in the assembly
    linked to Body.sb
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 46.41 g (weighs 0.455 N)
Balance point: 40, 16.23, 4.71 mm
wrote Car.sb
```

## explode.delete

Takes an exploded view out. The components don't move: they never did.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `view` | text | yes | The exploded view, like `Exploded 1` |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Car.sb explode.delete view="Wheels off"
Car: assembly, 3 components, 2 parts
  Body 1       Body       grounded at 0, 0, 0 mm
  Wheel 1      Wheel      free     at 10, -6, 0 mm
  Wheel 2      Wheel      free     at 70, -6, 0 mm
Parts:
  Body         1 step   ok        mass 39.68 g (PLA), 1 in the assembly
    linked to Body.sb
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 46.41 g (weighs 0.455 N)
Balance point: 40, 16.23, 4.71 mm
```

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open Car.sb explode.delete view="Exploded 9"
error [explode.not_found]: Car has no exploded view called Exploded 9. Its exploded views are: Wheels off.
```

## part.update

Checks the files of the assembly's linked parts, and uses the new part from
each file that changed. Opening an assembly does this already, and says so, so
on the command line this command finds nothing to do; it's for when a file
changes while an assembly stays open. To keep the updated parts in the
assembly's file, open it and save it again, with no command:
[`run --open Cart.sb --save Cart.sb`](run.md#save-an-assembly-with-its-parts-updated).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `part` | text | no | Just this part, like `Axle`. Leave it out for every linked part |

A cart with an axle; then the axle gets a box on it. Opening the cart uses the
new axle, and saving keeps it:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save Axle.sb feature.add_cylinder radius=3 height=50
...
$ sketchbillet_cli run --save Cart.sb assembly.new
...
$ sketchbillet_cli run --open Cart.sb --save Cart.sb component.insert file=Axle.sb
...
$ sketchbillet_cli run --open Axle.sb --save Axle.sb feature.add_box size=10,10,10
...
$ sketchbillet_cli run --open Cart.sb --save Cart.sb
note [part.updated]: Axle changed in Axle.sb, so Cart uses the new Axle.
Cart: assembly, 1 component, 1 part
  Axle 1       Axle       grounded at 0, 0, 0 mm
Parts:
  Axle         2 steps  ok        mass 2.99 g (PLA), 1 in the assembly
    linked to Axle.sb
Mass in all: 2.99 g (weighs 0.029 N)
Balance point: 2.07, 2.07, 16.71 mm
wrote Cart.sb
```

With nothing changed, it says so:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open Cart.sb part.update
error [part.up_to_date]: Every linked part is the same as its file already, so there's nothing to update.
```

## part.relink

Links a part to its file where it is now. Use it when the assembly can't find
the file (it was moved or renamed somewhere SketchBillet doesn't look), or to
link to another copy of the same part. The file must hold the same design: the
part saved from it, or a copy of that file. If the file changed, the assembly
uses the new part.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `part` | text | yes | The part, like `Axle` |
| `file` | text | yes | Its file where it is now, like `parts/Axle.sb` |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Cart.sb --save Cart.sb part.save_as part=Axle file=Spare-axle.sb
...
$ sketchbillet_cli run --open Cart.sb --save Cart.sb part.relink part=Axle file=Axle.sb
Cart: assembly, 1 component, 1 part
  Axle 1       Axle       grounded at 0, 0, 0 mm
Parts:
  Axle         2 steps  ok        mass 2.99 g (PLA), 1 in the assembly
    linked to Axle.sb
Mass in all: 2.99 g (weighs 0.029 N)
Balance point: 2.07, 2.07, 16.71 mm
wrote Cart.sb
```

A file with another design in it can't take the part's place:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open Cart.sb part.relink part=Axle file=Wheel.sb
error [part.other_design]: Wheel.sb holds Wheel, a different design from Axle, so it can't take its place. Pick the file Axle was saved in.
```

## part.make_inside

Makes a linked part an inside part: the assembly keeps its copy of the part, and
stops following the file. Later changes to the file don't change the assembly.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `part` | text | yes | The part, like `Axle` |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Cart.sb --save Cart.sb part.make_inside part=Axle
Cart: assembly, 1 component, 1 part
  Axle 1       Axle       grounded at 0, 0, 0 mm
Parts:
  Axle         2 steps  ok        mass 2.99 g (PLA), 1 in the assembly
Mass in all: 2.99 g (weighs 0.029 N)
Balance point: 2.07, 2.07, 16.71 mm
wrote Cart.sb
```

## part.save_as

Saves one of the assembly's parts to its own `.sb` file, and links the part to
it. Then the part can be opened and changed on its own, or used in other
assemblies. It won't save over a file that's there.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `part` | text | yes | The part, like `Lid` |
| `file` | text | yes | The new file, like `Lid.sb` |

A lid made inside a box, then saved as a file of its own:

<!-- cli-example -->
```console
$ sketchbillet_cli run --save Box.sb assembly.new
...
$ sketchbillet_cli run --open Box.sb --save Box.sb component.new name=Lid
...
$ sketchbillet_cli run --open Box.sb --save Box.sb part.save_as part=Lid file=Lid.sb
Box: assembly, 1 component, 1 part
  Lid 1        Lid        grounded at 0, 0, 0 mm
Parts:
  Lid          0 steps  ok        no bodies yet, 1 in the assembly
    linked to Lid.sb
Mass in all: 0.00 g (weighs 0.000 N)
wrote Box.sb
```

Saving it again would replace the file, so it doesn't:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open Box.sb part.save_as part=Lid file=Lid.sb
error [part.file_there]: Lid.sb is there already. Pick another name, or link Lid to it with part.relink.
```

## drawing.add_sheet

Adds a **drawing sheet** to the design: a page of paper with views of the model
on it, saved in the design's own file. A new sheet has the **front**, the
**top** and a **side** view, lined up, the part's
[sizes](../user-guide/drawings.md#sizes), and a **title block** in the corner.
The views are placed, and the scale picked, by themselves until you say
otherwise ([`drawing.move_view`](#drawingmove_view),
[`drawing.set_scale`](#drawingset_scale)). See the sheets with
[`open --sheets`](open.md#drawing-sheets).

Where the views go around the front depends on the **projection**, which the
design's first sheet picks from your computer's country: **third-angle** in the
US, Canada, Japan and Australia (the top view above the front, the right side
to its right), and **first-angle** everywhere else (the top view below, the
left side to its right). Every sheet of a design uses the same one; change it
with [`drawing.set_projection`](#drawingset_projection). The paper size starts
as Letter in the US, Canada, Mexico, the Philippines, Chile and Colombia, and
A4 everywhere else.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `name` | text | no | Its name. Default the next free one of `Sheet 1`, `Sheet 2`, ... |
| `paper` | `letter`, `a4`, `tabloid` or `a3` | no | Its paper size. Default the one your computer's country uses |
| `portrait` | true or false | no | `true` for taller than wide. Default `false` |
| `projection` | `third` or `first` | no | Only for the design's first sheet. Default from your computer's country |
| `scale` | text | no | Its scale, like `1:2` for half size. Default picked by itself |
| `date` | text | no | The date in its title block. Default today, like `2026-11-30` |
| `part` | text | no | For an assembly: one of its parts, like `Wheel`, to draw by itself with its sizes, on a sheet named after it. See [`drawing.add_part_sheets`](#drawingadd_part_sheets). Default the whole assembly |

A bracket, and a sheet of it. `--projection third` asks for third-angle,
whatever country the computer is in (the examples here use it so they come out
the same everywhere):

<!-- cli-example -->
```console
$ sketchbillet_cli run --save Bracket.sb feature.add_box size=40,20,10
Bracket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
wrote Bracket.sb
$ sketchbillet_cli run --open Bracket.sb --save Bracket.sb --projection third drawing.add_sheet paper=letter date=2026-11-30
Bracket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
Drawings, third-angle projection: Sheet 1 (3 views)
wrote Bracket.sb
```

A design with a sheet is saved as schema 3, which a SketchBillet older than
drawings won't open (it says to update), so it can't lose the sheet by saving
over it. See [the file format](../file-format.md#drawings-schema-3).

## drawing.set_sheet

Renames a sheet, or changes its paper size or which way round it is, or how
it shows its [sizes](../user-guide/drawings.md#sizes).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sheet` | text | no | Which sheet, like `Sheet 2`. Default the first |
| `name` | text | no | Its new name |
| `paper` | `letter`, `a4`, `tabloid` or `a3` | no | Its paper size |
| `portrait` | true or false | no | `true` for taller than wide, `false` for wider than tall |
| `names` | true or false | no | `true` to show a parameter's name on a size that comes from it, like `width = 80.00`. Starts `false` |
| `center_marks` | true or false | no | `true` to show a cross on each hole seen end-on. Starts `true` |
| `parts_list` | true or false | no | For an assembly: `true` to show the [parts list](../user-guide/drawings.md#assembly-drawings) table above the title block. Starts `true` |
| `balloons` | true or false | no | For an assembly: `true` to show a balloon with each part's item number. Starts `true` |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Bracket.sb --save Bracket.sb drawing.set_sheet name="Bracket views" paper=tabloid
Bracket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
Drawings, third-angle projection: Bracket views (3 views)
wrote Bracket.sb
```

## drawing.delete_sheet

Takes a sheet out of the design, with its views. The model doesn't change. A
design whose last sheet is gone is saved as it was before drawings.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sheet` | text | yes | Which sheet, like `Sheet 2` |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Bracket.sb --save Spare.sb drawing.add_sheet
Bracket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
Drawings, third-angle projection: Bracket views (3 views), Sheet 1 (3 views)
wrote Spare.sb
$ sketchbillet_cli run --open Spare.sb --save Spare.sb drawing.delete_sheet sheet="Sheet 1"
Bracket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
Drawings, third-angle projection: Bracket views (3 views)
wrote Spare.sb
```

## drawing.set_projection

Changes where the views go around the front view, on every sheet: `third`
(third-angle: the top view above the front, the right side to its right, as in
the US) or `first` (first-angle: the top view below, the left side to its
right, as in Europe). The title block shows which. Views made from another view
go back where they belong.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `projection` | `third` or `first` | yes | Which projection |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Spare.sb --save Spare.sb drawing.set_projection projection=first
Bracket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
Drawings, first-angle projection: Bracket views (3 views)
wrote Spare.sb
```

## drawing.set_title

Changes the lines of a sheet's **title block**, the box in the corner that says
what the drawing is. A line left empty (`""`) is filled in from the design: the
title is the design's name, and the material its body's. Your name, class and
teacher come from Settings in the desktop app.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sheet` | text | no | Which sheet, like `Sheet 2`. Default the first |
| `title` | text | no | What the part is called |
| `material` | text | no | What it's made of |
| `drawn_by` | text | no | Who drew it |
| `class` | text | no | The class, like `"Engineering 1, period 3"` |
| `teacher` | text | no | The teacher |
| `date` | text | no | The date, like `2026-11-30` |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Bracket.sb --save Bracket.sb drawing.set_title drawn_by="Ana Ruiz" class="Engineering 1" teacher="Mr. Lee"
Bracket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
Drawings, third-angle projection: Bracket views (3 views)
wrote Bracket.sb
```

## drawing.add_view

Adds a view of the model to a sheet, seen straight on from one side, or from a
corner (`iso`, from the front, right and above at once).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sheet` | text | no | Which sheet, like `Sheet 2`. Default the first |
| `side` | `front`, `back`, `left`, `right`, `top`, `bottom` or `iso` | yes | Which side it looks at |
| `name` | text | no | Its name. Default the side's, like `Iso` |
| `at` | x,y | no | Where its middle goes, in mm from the sheet's bottom left corner. Default placed by itself |
| `scale` | text | no | Its own scale, like `1:2`. Default the sheet's |

An iso view in the top right corner, at half size:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Bracket.sb --save Bracket.sb drawing.add_view side=iso at=360,220 scale=1:2
Bracket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
Drawings, third-angle projection: Bracket views (4 views)
wrote Bracket.sb
```

## drawing.add_projected_view

Adds a view made from another view on the sheet, seen from a side next to it.
It's **lined up** with it (straight above or below it, or beside it, as the
projection says), at its scale, and moves when it moves. A side that isn't next
to it (the back, from the front) can't be made this way: make it from a view
it's next to, or add it with [`drawing.add_view`](#drawingadd_view).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sheet` | text | no | Which sheet, like `Sheet 2`. Default the first |
| `from` | text | yes | The view it's made from, like `Front` |
| `side` | `front`, `back`, `left`, `right`, `top`, `bottom` or `iso` | yes | Which side it looks at |
| `name` | text | no | Its name. Default the side's, like `Back` |
| `at` | x,y | no | Where its middle goes, in mm from the sheet's bottom left corner. Default placed by itself |

The back, made from the right side view:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Bracket.sb --save Bracket.sb drawing.add_projected_view from=Right side=back
Bracket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
Drawings, third-angle projection: Bracket views (5 views)
wrote Bracket.sb
```

From the front, the back isn't next to it:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open Bracket.sb drawing.add_projected_view from=Front side=back name="Back 2"
error [drawing.side]: Back 2 on Bracket views can't be made from Front: the back isn't next to the front. Pick a side that is, like the top or the right.
```

## drawing.move_view

Moves a view on its sheet. The views made from it that you've moved yourself
move with it, so they stay where you put them next to it; the rest are placed by
themselves around it. Leave `at` out to let the view be placed by itself again.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sheet` | text | no | Which sheet, like `Sheet 2`. Default the first |
| `view` | text | yes | Which view, like `Front` |
| `at` | x,y | no | Where its middle goes, in mm from the sheet's bottom left corner, like `100,80` |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Bracket.sb --save Bracket.sb drawing.move_view view=Front at=110,80
Bracket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
Drawings, third-angle projection: Bracket views (5 views)
wrote Bracket.sb
```

## drawing.set_view

Renames a view, or shows or hides its **hidden lines** (edges behind something,
drawn dashed) and **smooth edges** (where faces meet without a corner, like the
edges of a fillet seen face-on). For a [section](#drawingadd_section), it moves
the cut or changes its letter.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sheet` | text | no | Which sheet, like `Sheet 2`. Default the first |
| `view` | text | yes | Which view, like `Iso` |
| `name` | text | no | Its new name |
| `hidden` | true or false | no | `true` to show lines behind something, dashed |
| `smooth` | true or false | no | `true` to show edges where faces meet smoothly |
| `cut_at` | number (mm), or `middle` | no | A section's cut: where it is on the axis the section looks along (see [`drawing.add_section`](#drawingadd_section)), or `middle` for through the middle of the part |
| `label` | text | no | A section's new letter, like `B`. A name like `Section A-A` becomes `Section B-B` |
| `exploded` | text | no | For an assembly: the [exploded view](#explodeadd) it shows, pulled apart, like `Exploded 1`, or `none` to show it put together |

An iso view usually leaves hidden lines out:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Bracket.sb --save Bracket.sb drawing.set_view view=Iso hidden=false
Bracket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
Drawings, third-angle projection: Bracket views (5 views)
wrote Bracket.sb
```

## drawing.set_scale

Sets the **scale** of a sheet's views, or of one view and the views made from
it: `1:2` is half size, `2:1` twice the size. Sizes written on the drawing are
always the real ones. A sheet's scale `auto` picks the largest standard scale
(`5:1`, `2:1`, `1:1`, `1:2`, `1:5`, `1:10`, `1:20`, `1:50` or `1:100`) its
views fit at; a view's scale `sheet` gives it the sheet's again. A view made
from another has that view's scale.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sheet` | text | no | Which sheet, like `Sheet 2`. Default the first |
| `view` | text | no | Just this view, like `Iso`. Default every view on the sheet |
| `scale` | text | yes | Like `1:2`; `auto` for a sheet, `sheet` for a view |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Bracket.sb --save Bracket.sb drawing.set_scale scale=2:1
Bracket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
Drawings, third-angle projection: Bracket views (5 views)
wrote Bracket.sb
```

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open Bracket.sb drawing.set_scale scale=half
error [drawing.scale]: A scale is two whole numbers from 1 to 1000, like 1:2 for half size or 2:1 for twice the size. You wrote half.
```

## drawing.delete_view

Takes a view off its sheet, with the views made from it.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sheet` | text | no | Which sheet, like `Sheet 2`. Default the first |
| `view` | text | yes | Which view, like `Back` |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Bracket.sb --save Bracket.sb drawing.delete_view view=Back
Bracket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
Drawings, third-angle projection: Bracket views (4 views)
wrote Bracket.sb
```

## drawing.remove_size

Takes a size off a sheet. The model doesn't change, and the size stays off
when the part changes, until
[`drawing.arrange_sizes`](#drawingarrange_sizes) with `removed=true` brings it
back. A size is called by its step and the number it shows: `Box1.size_x`,
`Hole1.diameter`, `Sketch1.Length1` (a sketch's dimension), or `overall.x`
for an overall size; a size you picked by its own name, like `Size1`, and
removing it deletes it. [`open --sheets`](open.md#drawing-sheets) lists each
sheet's sizes by name.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sheet` | text | no | Which sheet, like `Sheet 2`. Default the first |
| `size` | text | yes | Which size, like `Box1.size_x` |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Bracket.sb --save Bracket.sb drawing.remove_size size=Box1.size_z
Bracket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
Drawings, third-angle projection: Bracket views (4 views)
wrote Bracket.sb
```

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open Bracket.sb drawing.remove_size size=Box1.width
error [drawing.no_size]: Box1 has no size called width. Its sizes are: size_x, size_y, size_z.
```

## drawing.move_size

Moves a size on its sheet. A **length** moves nearer to or further from its
view: `out` says how far its dimension line is past the view's lines, in mm on
the paper, plus above (or right of) the view and minus below (or left of) it,
at least 3 mm. A **diameter** or **radius** moves where its leader bends:
`bend` is that point in mm from the view's middle. A size you picked
[along a slanted line](#drawingadd_size) moves its dimension line through
`bend`, and an angle's arc goes as far from its corner as `bend` is. Leave both
out to put it back where it goes by itself. In the desktop app, drag the size.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sheet` | text | no | Which sheet, like `Sheet 2`. Default the first |
| `size` | text | yes | Which size, like `Box1.size_x` |
| `out` | number | no | For a length: how far past its view, like `-20` for 20 mm below it |
| `bend` | two numbers | no | For the others: where a diameter's or radius's leader bends, or a point an aligned size's line or an angle's arc goes through, like `30,25` |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Bracket.sb --save Bracket.sb drawing.move_size size=Box1.size_x out=-20
Bracket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
Drawings, third-angle projection: Bracket views (4 views)
wrote Bracket.sb
```

## drawing.arrange_sizes

Lays a sheet's sizes out again by themselves: the ones you moved go back where
they go, and so do an assembly's [balloons](#drawingmove_balloon) and
[parts list](#drawingmove_parts_list). With `removed=true`, the sizes you
removed come back too.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sheet` | text | no | Which sheet, like `Sheet 2`. Default the first |
| `removed` | true or false | no | `true` to bring back the sizes you removed too |

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Bracket.sb --save Bracket.sb drawing.arrange_sizes
Bracket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
Drawings, third-angle projection: Bracket views (4 views)
wrote Bracket.sb
```

## drawing.add_size

Adds a size **you pick** to a view, for what the steps' own numbers don't
say, like how far apart two holes made by two steps are. It measures the
part's edges each time the sheet is drawn, so when the part changes it shows
the new number. If an edge it measures is gone (you deleted the hole), it's
drawn **red** where the edge was, and `run` and
[`open --sheets`](open.md#drawing-sheets) warn about it: remove it, or pick it
again.

| `kind` | Edges | What it measures |
| --- | --- | --- |
| `horizontal` | one straight edge, or two edges | A length across the paper: one edge's, or between two. A round edge (a hole's) counts from its center |
| `vertical` | the same | A length up the paper |
| `aligned` | the same | A length along a slanted line: one straight edge's, or the shortest way between two (round edges' centers, a center and a line, or two parallel lines). It must lie flat to the view, to be its true length |
| `diameter` | one round edge | A circle's or arc's diameter, written Ø. The view must look along the hole |
| `radius` | one round edge | Its radius, written R |
| `angle` | two straight edges | The angle between them, in degrees, with an arc. Both must lie flat to the view |

The edges are numbered as
[`open --edges`](open.md#a-bodys-edges-and-faces) lists them, on the body of
the step you name. A picked size is called by its own name (`Size1`,
`Size2`, ...), and moves like any other with
[`drawing.move_size`](#drawingmove_size): `out` for a horizontal or vertical
one, `bend` for the others (a point the dimension line goes through, or as far
from an angle's corner as its arc). [`drawing.remove_size`](#drawingremove_size)
deletes it. In the desktop app, the **Size** tool on the Drawing tab adds them
by clicking lines on a view (see
[the user's guide](../user-guide/drawings.md#add-sizes-of-your-own)).

Sizes are picked on a part's sheets: in the part, or on an assembly's
[sheet for the part](#drawingadd_part_sheets). There, `body` is one of the
part's steps: its name, or the part's and the step's, like `Wheel.Tire`, if
another part has a step called that.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sheet` | text | no | Which sheet, like `Sheet 2`. Default the first |
| `view` | text | yes | Which view it goes on, like `Front`. Not an Iso view |
| `kind` | `horizontal`, `vertical`, `aligned`, `diameter`, `radius` or `angle` | yes | What it measures (see above) |
| `body` | step name | yes | The step whose body the edges are on, like `Box1` |
| `edges` | edge numbers | yes | One or two edges, like `9,1` |
| `name` | text | no | Its name, without a dot. Default `Size1`, `Size2`, ... |
| `out` | number (mm) | no | Where a horizontal or vertical one goes, as in [`drawing.move_size`](#drawingmove_size): how far its dimension line is past the view's lines. At least 3 mm. Left out, it's laid out by itself |
| `bend` | two numbers (mm) | no | Where the others go, as in `drawing.move_size`, like `-6,12` |

The bracket's height was removed above. Seen from the right, its top front
edge (9) and bottom front edge (1) are points one above the other, so a
vertical size between them is the height again; a size along the end's
diagonal, between the top front edge and the bottom back edge (4), is
`aligned`:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Bracket.sb --save Bracket.sb drawing.add_size view=Right kind=vertical body=Box1 edges=9,1
Bracket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
Drawings, third-angle projection: Bracket views (4 views)
wrote Bracket.sb
```

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Bracket.sb --save Bracket.sb drawing.add_size view=Right kind=aligned body=Box1 edges=9,4 name=Diagonal
Bracket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
Drawings, third-angle projection: Bracket views (4 views)
wrote Bracket.sb
```

Edges that can't measure what you asked for on that view give a warning, and
the size isn't drawn until you remove it and pick again. A straight edge has
no diameter:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Bracket.sb drawing.add_size view=Top kind=diameter body=Box1 edges=9
Bracket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
Drawings, third-angle projection: Bracket views (4 views)
warning [drawing.size_picked]: Size2 on Bracket views can't be drawn: a diameter measures one round edge: a circle or an arc.
```

## drawing.add_section

Adds a **section view**: the part cut through, so the drawing shows its
inside, like how deep a pocket is or what a hole looks like along its length.
The cut is flat, across a view on the sheet (`from`). The section looks at it
from a side next to that view (`side`), and the part between the cut and you
is taken away. The faces the cut made are **hatched** with thin lines at 45°.

The view it's cut across shows the **cutting line**: a long-and-short dashed
line across it, thick at the ends, with an arrow at each end pointing the way
the section looks, and its letter, like A. The section is called
`Section A-A`, and goes where a view of that side would go, or the next place
out if a view is already there. It shows no hidden lines (turn them on with
[`drawing.set_view`](#drawingset_view) `hidden=true`) and has no sizes of its
own yet. In the desktop app, the **Section** tool on the Drawing tab adds one
by dragging across a view (see
[the user's guide](../user-guide/drawings.md#section-views)).

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sheet` | text | no | Which sheet, like `Sheet 2`. Default the first |
| `from` | text | yes | The view it's cut across, like `Front` |
| `side` | `front`, `back`, `left`, `right`, `top` or `bottom` | yes | Which side it looks from, next to that view's: from the front, `top`, `bottom`, `left` or `right` |
| `cut_at` | number (mm), or `middle` | no | Where the cut is, on the axis the section looks along: the height (z) for a section seen from the top or bottom, y from the front or back, x from the left or right. Default `middle`: through the middle of the part |
| `label` | text | no | Its letter: one or two capital letters, like `B`. Default the first free one: A, B, C, ... (not I, O or Q, which look like 1 and 0) |
| `name` | text | no | Its name. Default `Section A-A`, with its letter |

Cut through the bracket's middle (5 mm up), seen from the top:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Bracket.sb --save Bracket.sb drawing.add_section from=Front side=top
Bracket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
Drawings, third-angle projection: Bracket views (5 views)
wrote Bracket.sb
```

A section of an **assembly** cuts every component, and hatches each one its
own way: 45°, then 135°, then both again closer together, so parts that touch
can be told apart. A long round part, like an axle, a pin or a round screw,
isn't cut when the cut runs along it, as drawings usually show them; set that
with [`drawing.set_part_cut`](#drawingset_part_cut).

A cut that misses the part (it's 10 mm tall) gives a warning, and the section
is drawn uncut:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Bracket.sb drawing.set_view "view=Section A-A" cut_at=12
Bracket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
Drawings, third-angle projection: Bracket views (5 views)
warning [drawing.section_missed]: Section A-A on Bracket views cuts at z = 12.00 mm, which misses the part (it's from 0.00 to 10.00 mm), so it's drawn uncut. Move the cut into the part with drawing.set_view cut_at, or use cut_at=middle to cut through its middle.
```

## drawing.set_part_cut

Says whether an assembly's section views cut one of its parts. By its shape
(`auto`, what every part starts as), a **long round part** isn't cut when a
cut runs along its middle: one whose round faces all go round one line, whose
flat faces are square to it, and that's at least as long along it as it's
wide, like an axle, a pin or a round screw. Every other part is cut, wheels
and washers too. Set a part to `always` to cut it anyway, or `never` to leave
it whole, like a hex-head bolt. It applies to every section of the assembly.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `part` | text | yes | Which part, by its name, like `Axle` |
| `cut` | `always`, `never` or `auto` | yes | Always cut it, never cut it, or cut it by its shape |

The toy car from [`assembly.new`](#assemblynew) above (a body and two wheels),
with a drawing sheet and a section through its middle, seen from the top. The
body and the wheels are cut, each hatched its own way; the wheels are round,
but short, so they're cut by their shape:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Car.sb --save Car.sb drawing.add_sheet projection=third paper=a4 date=2026-12-08
Car: assembly, 3 components, 2 parts
  Body 1       Body       grounded at 0, 0, 0 mm
  Wheel 1      Wheel      free     at 10, -6, 0 mm
  Wheel 2      Wheel      free     at 70, -6, 0 mm
Exploded views:
  Wheels off: 1 step
    1. Wheel 1, Wheel 2: 30 mm along 0, -1, 0
Parts:
  Body         1 step   ok        mass 39.68 g (PLA), 1 in the assembly
    linked to Body.sb
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 46.41 g (weighs 0.455 N)
Balance point: 40, 16.23, 4.71 mm
Drawings, third-angle projection: Sheet 1 (4 views)
wrote Car.sb
$ sketchbillet_cli run --open Car.sb --save Car.sb drawing.add_section from=Front side=top
Car: assembly, 3 components, 2 parts
  Body 1       Body       grounded at 0, 0, 0 mm
  Wheel 1      Wheel      free     at 10, -6, 0 mm
  Wheel 2      Wheel      free     at 70, -6, 0 mm
Exploded views:
  Wheels off: 1 step
    1. Wheel 1, Wheel 2: 30 mm along 0, -1, 0
Parts:
  Body         1 step   ok        mass 39.68 g (PLA), 1 in the assembly
    linked to Body.sb
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 46.41 g (weighs 0.455 N)
Balance point: 40, 16.23, 4.71 mm
Drawings, third-angle projection: Sheet 1 (5 views)
wrote Car.sb
```

To show the wheels whole too:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Car.sb --save Car.sb drawing.set_part_cut part=Wheel cut=never
Car: assembly, 3 components, 2 parts
  Body 1       Body       grounded at 0, 0, 0 mm
  Wheel 1      Wheel      free     at 10, -6, 0 mm
  Wheel 2      Wheel      free     at 70, -6, 0 mm
Exploded views:
  Wheels off: 1 step
    1. Wheel 1, Wheel 2: 30 mm along 0, -1, 0
Parts:
  Body         1 step   ok        mass 39.68 g (PLA), 1 in the assembly
    linked to Body.sb
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 46.41 g (weighs 0.455 N)
Balance point: 40, 16.23, 4.71 mm
Drawings, third-angle projection: Sheet 1 (5 views)
wrote Car.sb
$ sketchbillet_cli open Car.sb --sheets
Car: assembly, 3 components, 2 parts
  Body 1       Body       grounded at 0, 0, 0 mm
  Wheel 1      Wheel      free     at 10, -6, 0 mm
  Wheel 2      Wheel      free     at 70, -6, 0 mm
Exploded views:
  Wheels off: 1 step
    1. Wheel 1, Wheel 2: 30 mm along 0, -1, 0
Parts:
  Body         1 step   ok        mass 39.68 g (PLA), 1 in the assembly
    linked to Body.sb
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 46.41 g (weighs 0.455 N)
Balance point: 40, 16.23, 4.71 mm
Drawings, third-angle projection:
  sections never cut: Wheel
  Sheet 1: a4 landscape, 297 x 210 mm, scale 1:2 (picked by itself)
    title block: Car, -, drawn by -, class -, teacher -, date 2026-12-08
    Front      front, at 51, 55.5 mm (placed by itself), 42 x 5 mm, 12 lines, 2 hidden
    Top        top, from Front, at 51, 92.5 mm (placed by itself), 42 x 29 mm, 6 lines, 2 hidden
    Right      right, from Front, at 106.5, 55.5 mm (placed by itself), 29 x 5 mm, 7 lines, 2 hidden
    Iso        iso, exploded (Wheels off), at 204, 134 mm (placed by itself), 57.62 x 37.35 mm, 17 lines
      balloon 1: Body (Body 1)
      balloon 2: Wheel (Wheel 1)
    Section A-A top, from Front, cut through the middle, 11 hatch lines, at 51, 142.5 mm (placed by itself), 42 x 29 mm, 6 lines
    parts list: 1 Body x1, 2 Wheel x2
```

An assembly's sheet also has a **parts list** above its title block, and a
**balloon** for each part: a circle with the part's item number, on a line
pointing at one of its components. A new assembly sheet has an iso view too,
showing the assembly's first exploded view if it has one, and the balloons go
round it. (Without an iso view, they go round the first view that's pulled
apart, or else the first view.) The car's sheet above has both.

To show the car put together in its iso view:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Car.sb --save Car.sb drawing.set_view view=Iso exploded=none
Car: assembly, 3 components, 2 parts
  Body 1       Body       grounded at 0, 0, 0 mm
  Wheel 1      Wheel      free     at 10, -6, 0 mm
  Wheel 2      Wheel      free     at 70, -6, 0 mm
Exploded views:
  Wheels off: 1 step
    1. Wheel 1, Wheel 2: 30 mm along 0, -1, 0
Parts:
  Body         1 step   ok        mass 39.68 g (PLA), 1 in the assembly
    linked to Body.sb
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 46.41 g (weighs 0.455 N)
Balance point: 40, 16.23, 4.71 mm
Drawings, third-angle projection: Sheet 1 (5 views)
wrote Car.sb
```

A view can't show an exploded view the assembly doesn't have:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open Car.sb drawing.set_view view=Iso exploded=Apart
error [drawing.exploded]: Car has no exploded view called Apart. Its exploded views are: Wheels off.
```

A part the assembly doesn't have is refused, with the ones it has:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open Car.sb drawing.set_part_cut part=Bolt cut=never
error [drawing.part_cut]: Car has no part called Bolt. Its parts are: Body, Wheel.
```

The bracket's drawing after all the examples above, listed with
[`open --sheets`](open.md#drawing-sheets):

<!-- cli-example -->
```console
$ sketchbillet_cli open Bracket.sb --sheets
Bracket: 1 step
  Box1         ok  volume 8000.00 mm^3  mass 9.92 g (PLA)
Drawings, third-angle projection:
  Bracket views: tabloid landscape, 431.8 x 279.4 mm, scale 2:1
    title block: Bracket, PLA, drawn by Ana Ruiz, class Engineering 1, teacher Mr. Lee, date 2026-11-30
    Front      front, at 110, 80 mm, 80 x 20 mm, 4 lines, 0 hidden
      size Box1.size_x:     40.00
    Top        top, from Front, at 110, 133.73 mm (placed by itself), 80 x 40 mm, 4 lines, 0 hidden
      size Box1.size_y:     20.00
    Right      right, from Front, at 197.5, 80 mm (placed by itself), 40 x 20 mm, 4 lines, 0 hidden
      size Size1:           10.00 (picked, vertical)
      size Diagonal:        22.36 (picked, aligned)
    Iso        iso, scale 1:2, at 360, 220 mm, 21.21 x 16.33 mm, 9 lines
    Section A-A top, from Front, cut through the middle, 34 hatch lines, at 110, 193.73 mm (placed by itself), 80 x 40 mm, 4 lines
    removed sizes: Box1.size_z
```

## drawing.move_balloon

Moves the balloon of one of an assembly's parts on a drawing sheet: its circle
goes where you say, and its line still points at the part. Leave `at` out to
put it back where it goes by itself. In the app, drag the balloon; double-click
it to put it back.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sheet` | text | no | Which sheet, like `Sheet 2`. Default the first |
| `part` | text | yes | Whose balloon, by the part's name, like `Wheel` |
| `at` | x,y in mm | no | Where its circle's middle goes, in mm on the paper from the middle of the view it's on, like `-40,25`. It moves with the view |

The car's wheel balloon, 45 mm left of the iso view's middle and 20 mm above it:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Car.sb --save Car.sb drawing.move_balloon part=Wheel at=-45,20
Car: assembly, 3 components, 2 parts
  Body 1       Body       grounded at 0, 0, 0 mm
  Wheel 1      Wheel      free     at 10, -6, 0 mm
  Wheel 2      Wheel      free     at 70, -6, 0 mm
Exploded views:
  Wheels off: 1 step
    1. Wheel 1, Wheel 2: 30 mm along 0, -1, 0
Parts:
  Body         1 step   ok        mass 39.68 g (PLA), 1 in the assembly
    linked to Body.sb
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 46.41 g (weighs 0.455 N)
Balance point: 40, 16.23, 4.71 mm
Drawings, third-angle projection: Sheet 1 (5 views)
wrote Car.sb
$ sketchbillet_cli open Car.sb --sheets
Car: assembly, 3 components, 2 parts
  Body 1       Body       grounded at 0, 0, 0 mm
  Wheel 1      Wheel      free     at 10, -6, 0 mm
  Wheel 2      Wheel      free     at 70, -6, 0 mm
Exploded views:
  Wheels off: 1 step
    1. Wheel 1, Wheel 2: 30 mm along 0, -1, 0
Parts:
  Body         1 step   ok        mass 39.68 g (PLA), 1 in the assembly
    linked to Body.sb
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 46.41 g (weighs 0.455 N)
Balance point: 40, 16.23, 4.71 mm
Drawings, third-angle projection:
  sections never cut: Wheel
  Sheet 1: a4 landscape, 297 x 210 mm, scale 1:2 (picked by itself)
    title block: Car, -, drawn by -, class -, teacher -, date 2026-12-08
    Front      front, at 51, 55.5 mm (placed by itself), 42 x 5 mm, 12 lines, 2 hidden
    Top        top, from Front, at 51, 92.5 mm (placed by itself), 42 x 29 mm, 6 lines, 2 hidden
    Right      right, from Front, at 106.5, 55.5 mm (placed by itself), 29 x 5 mm, 7 lines, 2 hidden
    Iso        iso, at 204, 134 mm (placed by itself), 47.01 x 31.22 mm, 15 lines
      balloon 1: Body (Body 1)
      balloon 2: Wheel (Wheel 1) (moved)
    Section A-A top, from Front, cut through the middle, 11 hatch lines, at 51, 142.5 mm (placed by itself), 42 x 29 mm, 6 lines
    parts list: 1 Body x1, 2 Wheel x2
```

And back where it goes by itself:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Car.sb --save Car.sb drawing.move_balloon part=Wheel
Car: assembly, 3 components, 2 parts
  Body 1       Body       grounded at 0, 0, 0 mm
  Wheel 1      Wheel      free     at 10, -6, 0 mm
  Wheel 2      Wheel      free     at 70, -6, 0 mm
Exploded views:
  Wheels off: 1 step
    1. Wheel 1, Wheel 2: 30 mm along 0, -1, 0
Parts:
  Body         1 step   ok        mass 39.68 g (PLA), 1 in the assembly
    linked to Body.sb
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 46.41 g (weighs 0.455 N)
Balance point: 40, 16.23, 4.71 mm
Drawings, third-angle projection: Sheet 1 (5 views)
wrote Car.sb
```

Only an assembly's sheet has balloons:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open Bracket.sb drawing.move_balloon part=Bracket at=10,10
error [drawing.assembly]: Only an assembly's sheet has balloons. Open the assembly the part is in.
```

## drawing.move_parts_list

Moves an assembly sheet's parts list table: its bottom left corner goes where
you say, and it's kept on the paper. The views keep clear of it: they go in the
biggest part of the sheet left below, above, left or right of it. Leave `at`
out to put it back on the title block. In the app, drag the table; double-click it to put it back.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `sheet` | text | no | Which sheet, like `Sheet 2`. Default the first |
| `at` | x,y in mm | no | Where its bottom left corner goes, in mm from the paper's bottom left corner, like `10,170` |

The car's parts list in the top left corner of its A4 sheet, inside the 10 mm
border:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Car.sb --save Car.sb drawing.move_parts_list at=10,172
Car: assembly, 3 components, 2 parts
  Body 1       Body       grounded at 0, 0, 0 mm
  Wheel 1      Wheel      free     at 10, -6, 0 mm
  Wheel 2      Wheel      free     at 70, -6, 0 mm
Exploded views:
  Wheels off: 1 step
    1. Wheel 1, Wheel 2: 30 mm along 0, -1, 0
Parts:
  Body         1 step   ok        mass 39.68 g (PLA), 1 in the assembly
    linked to Body.sb
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 46.41 g (weighs 0.455 N)
Balance point: 40, 16.23, 4.71 mm
Drawings, third-angle projection: Sheet 1 (5 views)
wrote Car.sb
$ sketchbillet_cli open Car.sb --sheets
Car: assembly, 3 components, 2 parts
  Body 1       Body       grounded at 0, 0, 0 mm
  Wheel 1      Wheel      free     at 10, -6, 0 mm
  Wheel 2      Wheel      free     at 70, -6, 0 mm
Exploded views:
  Wheels off: 1 step
    1. Wheel 1, Wheel 2: 30 mm along 0, -1, 0
Parts:
  Body         1 step   ok        mass 39.68 g (PLA), 1 in the assembly
    linked to Body.sb
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 46.41 g (weighs 0.455 N)
Balance point: 40, 16.23, 4.71 mm
Drawings, third-angle projection:
  sections never cut: Wheel
  Sheet 1: a4 landscape, 297 x 210 mm, scale 1:5 (picked by itself)
    title block: Car, -, drawn by -, class -, teacher -, date 2026-12-08
    Front      front, at 98.3, 74.9 mm (placed by itself), 16.8 x 2 mm, 12 lines, 2 hidden
    Top        top, from Front, at 98.3, 101.7 mm (placed by itself), 16.8 x 11.6 mm, 6 lines, 2 hidden
    Right      right, from Front, at 132.5, 74.9 mm (placed by itself), 11.6 x 2 mm, 7 lines, 2 hidden
    Iso        iso, at 182.7, 109.5 mm (placed by itself), 18.8 x 12.49 mm, 15 lines
      balloon 1: Body (Body 1)
      balloon 2: Wheel (Wheel 1)
    Section A-A top, from Front, cut through the middle, 7 hatch lines, at 98.3, 134.3 mm (placed by itself), 16.8 x 11.6 mm, 6 lines
    parts list: 1 Body x1, 2 Wheel x2 (moved to 10, 172)
```

The views have less room below it than they had beside it, so they're drawn at
1:5, not 1:2. [`drawing.arrange_sizes`](#drawingarrange_sizes) puts it, and any
balloons you moved, back:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Car.sb --save Car.sb drawing.arrange_sizes
Car: assembly, 3 components, 2 parts
  Body 1       Body       grounded at 0, 0, 0 mm
  Wheel 1      Wheel      free     at 10, -6, 0 mm
  Wheel 2      Wheel      free     at 70, -6, 0 mm
Exploded views:
  Wheels off: 1 step
    1. Wheel 1, Wheel 2: 30 mm along 0, -1, 0
Parts:
  Body         1 step   ok        mass 39.68 g (PLA), 1 in the assembly
    linked to Body.sb
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 46.41 g (weighs 0.455 N)
Balance point: 40, 16.23, 4.71 mm
Drawings, third-angle projection: Sheet 1 (5 views)
wrote Car.sb
```

## drawing.add_part_sheets

Adds a drawing sheet to an assembly for each of its parts that hasn't one yet.
Each sheet draws its part by itself, as the part's own new sheet would: the
front, top and side views, the part's sizes, and its name and material in the
title block, with no parts list or balloons. It's named after the part, like
`Wheel`, and numbered with the assembly's other sheets, so the assembly and
every part print as one set. One undo takes them all back. For one part, use
[`drawing.add_sheet`](#drawingadd_sheet) with `part`.

The part is drawn as the assembly has it: a part linked to its own file shows
what that file had when the assembly last read it. Change a part's sizes in
its own file; on its sheet here you can move, remove and
[pick](#drawingadd_size) sizes.

| Setting | Kind | Needed | Meaning |
| --- | --- | --- | --- |
| `paper` | `letter`, `a4`, `tabloid` or `a3` | no | Their paper size. Default the one your computer's country uses |
| `date` | text | no | The date in their title blocks. Default today, like `2026-11-30` |

A sheet each for the car's body and wheel:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Car.sb --save Car.sb drawing.add_part_sheets paper=a4 date=2026-12-09
Car: assembly, 3 components, 2 parts
  Body 1       Body       grounded at 0, 0, 0 mm
  Wheel 1      Wheel      free     at 10, -6, 0 mm
  Wheel 2      Wheel      free     at 70, -6, 0 mm
Exploded views:
  Wheels off: 1 step
    1. Wheel 1, Wheel 2: 30 mm along 0, -1, 0
Parts:
  Body         1 step   ok        mass 39.68 g (PLA), 1 in the assembly
    linked to Body.sb
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 46.41 g (weighs 0.455 N)
Balance point: 40, 16.23, 4.71 mm
Drawings, third-angle projection: Sheet 1 (5 views), Body (3 views), Wheel (3 views)
wrote Car.sb
$ sketchbillet_cli open Car.sb --sheets
Car: assembly, 3 components, 2 parts
  Body 1       Body       grounded at 0, 0, 0 mm
  Wheel 1      Wheel      free     at 10, -6, 0 mm
  Wheel 2      Wheel      free     at 70, -6, 0 mm
Exploded views:
  Wheels off: 1 step
    1. Wheel 1, Wheel 2: 30 mm along 0, -1, 0
Parts:
  Body         1 step   ok        mass 39.68 g (PLA), 1 in the assembly
    linked to Body.sb
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 46.41 g (weighs 0.455 N)
Balance point: 40, 16.23, 4.71 mm
Drawings, third-angle projection:
  sections never cut: Wheel
  Sheet 1: a4 landscape, 297 x 210 mm, scale 1:2 (picked by itself)
    title block: Car, -, drawn by -, class -, teacher -, date 2026-12-08
    Front      front, at 51, 55.5 mm (placed by itself), 42 x 5 mm, 12 lines, 2 hidden
    Top        top, from Front, at 51, 92.5 mm (placed by itself), 42 x 29 mm, 6 lines, 2 hidden
    Right      right, from Front, at 106.5, 55.5 mm (placed by itself), 29 x 5 mm, 7 lines, 2 hidden
    Iso        iso, at 204, 134 mm (placed by itself), 47.01 x 31.22 mm, 15 lines
      balloon 1: Body (Body 1)
      balloon 2: Wheel (Wheel 1)
    Section A-A top, from Front, cut through the middle, 11 hatch lines, at 51, 142.5 mm (placed by itself), 42 x 29 mm, 6 lines
    parts list: 1 Body x1, 2 Wheel x2
  Body: the part Body, a4 landscape, 297 x 210 mm, scale 1:1 (picked by itself)
    title block: Body, PLA, drawn by -, class -, teacher -, date 2026-12-09
    Front      front, at 119.75, 90.9 mm (placed by itself), 80 x 10 mm, 4 lines, 0 hidden
      size Box1.size_x:     80.00
    Top        top, from Front, at 119.75, 146.1 mm (placed by itself), 80 x 40 mm, 4 lines, 0 hidden
      size Box1.size_y:     40.00
    Right      right, from Front, at 199.75, 90.9 mm (placed by itself), 40 x 10 mm, 4 lines, 0 hidden
      size Box1.size_z:     10.00
  Wheel: the part Wheel, a4 landscape, 297 x 210 mm, scale 2:1 (picked by itself)
    title block: Wheel, PLA, drawn by -, class -, teacher -, date 2026-12-09
    Front      front, at 108.76, 87 mm (placed by itself), 48 x 12 mm, 4 lines, 0 hidden
      size Cylinder1.height: 6.00
    Top        top, from Front, at 108.76, 138 mm (placed by itself), 48 x 48 mm, 1 line, 0 hidden
      size Cylinder1.radius: dia 24.00
    Right      right, from Front, at 195.74, 87 mm (placed by itself), 48 x 12 mm, 4 lines, 0 hidden
```

The wheel's sizes are moved and picked like a part's, with the wheel's steps:

<!-- cli-example -->
```console
$ sketchbillet_cli run --open Car.sb --save Car.sb drawing.move_size sheet=Wheel size=Cylinder1.height out=-15
Car: assembly, 3 components, 2 parts
  Body 1       Body       grounded at 0, 0, 0 mm
  Wheel 1      Wheel      free     at 10, -6, 0 mm
  Wheel 2      Wheel      free     at 70, -6, 0 mm
Exploded views:
  Wheels off: 1 step
    1. Wheel 1, Wheel 2: 30 mm along 0, -1, 0
Parts:
  Body         1 step   ok        mass 39.68 g (PLA), 1 in the assembly
    linked to Body.sb
  Wheel        1 step   ok        mass 3.37 g (PLA), 2 in the assembly
    linked to Wheel.sb
Mass in all: 46.41 g (weighs 0.455 N)
Balance point: 40, 16.23, 4.71 mm
Drawings, third-angle projection: Sheet 1 (5 views), Body (3 views), Wheel (3 views)
wrote Car.sb
```

Every part has a sheet now:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli run --open Car.sb drawing.add_part_sheets
error [drawing.part_sheet]: Every part of Car has a sheet already. Delete one with drawing.delete_sheet to make it again.
```
