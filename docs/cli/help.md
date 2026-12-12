# sketchbillet_cli help

Lists the modeling commands that [`sketchbillet_cli run`](run.md) can run, or explains one
command and its settings.

```text
sketchbillet_cli help [--plugins <folder>]... [<command>]
```

| Option | Meaning |
| --- | --- |
| `<command>` | Explain this command, e.g. `feature.add_box` |
| `--plugins <folder>` | Also load the plugins in this folder, so their commands are listed too. Can be given more than once |

## List every command

<!-- cli-example -->
```console
$ sketchbillet_cli help
Commands for sketchbillet_cli run:
  assembly.from_bodies     Make parts from bodies
  assembly.new             Make assembly
  component.add            Add components
  component.delete         Delete component
  component.ground         Ground
  component.insert         Insert part from file
  component.new            New part
  component.place          Move component
  component.rename         Rename component
  document.set_units       Set units
  drawing.add_part_sheets  Add sheets for parts
  drawing.add_projected_view Add projected view
  drawing.add_section      Add section view
  drawing.add_sheet        Add drawing sheet
  drawing.add_size         Add size to drawing
  drawing.add_view         Add drawing view
  drawing.arrange_sizes    Arrange sizes
  drawing.delete_sheet     Delete drawing sheet
  drawing.delete_view      Delete drawing view
  drawing.move_balloon     Move balloon on drawing
  drawing.move_parts_list  Move parts list on drawing
  drawing.move_size        Move size on drawing
  drawing.move_view        Move drawing view
  drawing.remove_size      Remove size from drawing
  drawing.set_part_cut     Set whether sections cut a part
  drawing.set_projection   Set drawing projection
  drawing.set_scale        Set drawing scale
  drawing.set_sheet        Change drawing sheet
  drawing.set_title        Change title block
  drawing.set_view         Change drawing view
  explode.add              Add exploded view
  explode.add_step         Add explode step
  explode.delete           Delete exploded view
  explode.delete_step      Delete explode step
  explode.rename           Rename exploded view
  explode.set_step         Change explode step
  feature.add_boolean      Combine bodies
  feature.add_box          Add box
  feature.add_chamfer      Chamfer
  feature.add_cylinder     Add cylinder
  feature.add_draft        Draft
  feature.add_extrude      Extrude
  feature.add_fillet       Fillet
  feature.add_hole         Hole
  feature.add_loft         Loft
  feature.add_mirror       Mirror
  feature.add_move         Move body
  feature.add_pattern      Pattern
  feature.add_plane        Construction plane
  feature.add_revolve      Revolve
  feature.add_rib          Rib
  feature.add_shell        Shell
  feature.add_sketch       Add sketch
  feature.add_sweep        Sweep
  feature.add_thread       Thread
  feature.delete           Delete step
  feature.duplicate        Duplicate step
  feature.import           Import a part
  feature.reference        Use for reference
  feature.reload_import    Reload import from file
  feature.rename           Rename step
  feature.set_color        Set color
  feature.set_edges        Pick edges again
  feature.set_material     Set material
  feature.set_sketch_face  Move sketch to a face
  feature.set_value        Change a step's number
  feature.slide            Slide body
  feature.suppress         Turn steps off or on
  feature.unlink           Unlink copy
  folder.add               New folder
  folder.delete            Remove folder
  folder.rename            Rename folder
  joint.add                Add joint
  joint.delete             Delete joint
  joint.reset              Reset joints
  joint.set                Change joint
  material.define          Define material
  material.delete          Delete material
  parameter.delete         Delete parameter
  parameter.rename         Rename parameter
  parameter.set            Set parameter
  part.make_inside         Make part inside
  part.relink              Find linked file
  part.save_as             Save part as file
  part.update              Update linked parts
  press_fit.add            Mark press fit
  press_fit.delete         Unmark press fit
  sketch.add_arc           Add arc
  sketch.add_circle        Add circle
  sketch.add_line          Add line
  sketch.add_point         Add point
  sketch.add_pole          Add control point
  sketch.add_rectangle     Add rectangle
  sketch.add_spline        Add spline
  sketch.constrain         Add constraint
  sketch.delete            Delete from sketch
  sketch.import_spline     Import spline
  sketch.reload_spline     Reload spline from file
  sketch.remove_pole       Remove control point
  sketch.round_corner      Round corner
  sketch.set_spline        Change spline
  sketch.set_value         Change dimension
  sketch.set_weight        Change control point weight
  sketch.trim              Trim
  timeline.move            Move in the timeline
  timeline.rollback        Roll back
Run "sketchbillet_cli help <command>" to see a command's settings.
```

## Explain one command

<!-- cli-example -->
```console
$ sketchbillet_cli help feature.add_cylinder
feature.add_cylinder: Add cylinder (from sb.modeling)
  Adds a cylinder from its base center, axis, radius and height.
Settings:
  radius     number               required  Radius in mm.
  height     number               required  Height in mm.
  base       x,y,z                optional  Center of the base in mm. Default 0, 0, 0.
  axis       x,y,z                optional  Direction of the axis. Default 0, 0, 1 (up).
  name       text                 optional  Step name. Default Cylinder1, Cylinder2, ...
```

Each setting shows the kind of value it takes:

| Kind | Type it like |
| --- | --- |
| number | `25` or `2.5` |
| whole number | `3` |
| true or false | `true`, `false`, `yes` or `no` |
| text | `Lid` (put quotes around text with spaces: `"name=Big lid"`) |
| x,y,z | `10,20,30`, no spaces |
| step name | the name of a step in the design, like `Box1` |
| `a|b|c` | one of the words listed |

## Commands from plugins

Plugins can add commands. Load them with `--plugins`:

<!-- cli-example -->
```console
$ sketchbillet_cli help --plugins build/dev/sketchbillet-plugins example.hello.add_cube
example.hello.add_cube: Add cube (from example.hello)
  Adds a cube at the origin.
Settings:
  size       number               optional  Length of each side, in mm. Default 20 mm.
```

## Errors

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli help feature.add_sphere
error: there is no command called feature.add_sphere. Run "sketchbillet_cli help" to see them.
```
