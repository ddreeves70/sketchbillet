# sketchbillet_cli plugins

Lists the plugins SketchBillet finds: which loaded, the commands, menu items
(**actions**) and **services** each one adds, why any didn't load, and warnings
about things that work but are probably a mistake.

An action line reads `menu > item  (command)`: in the desktop app, that menu item
runs that command.

```text
sketchbillet_cli plugins [--plugins <folder>]... [--slow-start-ms <n>] [--strict]
```

| Option | Meaning |
| --- | --- |
| `--plugins <folder>` | A folder of plugins to load: each plugin is a subfolder with a `plugin.json`. Can be given more than once |
| `--slow-start-ms <n>` | Warn about a plugin that takes longer than `n` milliseconds to start (default 500; 0 turns the warning off). `sketchbillet_cli run` and `sketchbillet_cli help` take it too |
| `--strict` | Treat warnings as failures: exit with 1 if any plugin has a warning. For plugin authors' tests and CI |

Under each plugin, SketchBillet lists its `tier` (see
[Tiers](../plugin-guide/manifest.md#tiers)), any tiers it `adds`, and the
commands, services and menu items (`action`) it adds.

Each problem line starts with how serious it is:

| Word | Meaning |
| --- | --- |
| `error` | The plugin didn't load. The message says why and what to do |
| `warning` | The plugin loaded, but something is probably a mistake, like an event named after another plugin. See [Warnings](../plugin-guide/sharing.md#warnings) |
| `note` | Worth knowing, nothing wrong: for example, a plugin it `uses` isn't installed |

SketchBillet's built-in plugins, like `sb.modeling`, are always loaded.

## Examples

Only the built-in plugins:

<!-- cli-example -->
```console
$ sketchbillet_cli plugins
loaded   sb.modeling 0.1.0  Modeling (built in)
           tier    foundation
           command assembly.from_bodies
           command assembly.new
           command component.add
           command component.delete
           command component.ground
           command component.insert
           command component.new
           command component.place
           command component.rename
           command document.set_units
           command drawing.add_part_sheets
           command drawing.add_projected_view
           command drawing.add_section
           command drawing.add_sheet
           command drawing.add_size
           command drawing.add_view
           command drawing.arrange_sizes
           command drawing.delete_sheet
           command drawing.delete_view
           command drawing.move_balloon
           command drawing.move_parts_list
           command drawing.move_size
           command drawing.move_view
           command drawing.remove_size
           command drawing.set_part_cut
           command drawing.set_projection
           command drawing.set_scale
           command drawing.set_sheet
           command drawing.set_title
           command drawing.set_view
           command explode.add
           command explode.add_step
           command explode.delete
           command explode.delete_step
           command explode.rename
           command explode.set_step
           command feature.add_boolean
           command feature.add_box
           command feature.add_chamfer
           command feature.add_cylinder
           command feature.add_draft
           command feature.add_extrude
           command feature.add_fillet
           command feature.add_hole
           command feature.add_loft
           command feature.add_mirror
           command feature.add_move
           command feature.add_pattern
           command feature.add_plane
           command feature.add_revolve
           command feature.add_rib
           command feature.add_shell
           command feature.add_sketch
           command feature.add_sweep
           command feature.add_thread
           command feature.delete
           command feature.duplicate
           command feature.import
           command feature.reference
           command feature.reload_import
           command feature.rename
           command feature.set_color
           command feature.set_edges
           command feature.set_material
           command feature.set_sketch_face
           command feature.set_value
           command feature.slide
           command feature.suppress
           command feature.unlink
           command folder.add
           command folder.delete
           command folder.rename
           command joint.add
           command joint.delete
           command joint.reset
           command joint.set
           command material.define
           command material.delete
           command parameter.delete
           command parameter.rename
           command parameter.set
           command part.make_inside
           command part.relink
           command part.save_as
           command part.update
           command press_fit.add
           command press_fit.delete
           command sketch.add_arc
           command sketch.add_circle
           command sketch.add_line
           command sketch.add_point
           command sketch.add_pole
           command sketch.add_rectangle
           command sketch.add_spline
           command sketch.constrain
           command sketch.delete
           command sketch.import_spline
           command sketch.reload_spline
           command sketch.remove_pole
           command sketch.round_corner
           command sketch.set_spline
           command sketch.set_value
           command sketch.set_weight
           command sketch.trim
           command timeline.move
           command timeline.rollback
           action  Model/Create > Box  (feature.add_box)
           action  Model/Create > Cylinder  (feature.add_cylinder)
           action  Model/Combine > Union  (feature.add_boolean)
           action  Model/Combine > Cut  (feature.add_boolean)
           action  Model/Combine > Intersect  (feature.add_boolean)
           action  Model/Modify > Move  (feature.add_move)
           action  Model/Modify > Linked Copy  (feature.add_move)
           action  Model/Modify > Unlink Copy  (feature.unlink)
           action  Model/Create > Extrude  (feature.add_extrude)
           action  Model/Create > Revolve  (feature.add_revolve)
           action  Model/Create > Sweep  (feature.add_sweep)
           action  Model/Create > Loft  (feature.add_loft)
           action  Model/Create > Rib  (feature.add_rib)
           action  Model/Create > Hole  (feature.add_hole)
           action  Model/Create > Hole from two edges  (feature.add_hole)
           action  Model/Pattern > Linear pattern  (feature.add_pattern)
           action  Model/Pattern > Circular pattern  (feature.add_pattern)
           action  Model/Pattern > Mirror  (feature.add_mirror)
           action  Model/Modify > Shell  (feature.add_shell)
           action  Model/Modify > Draft  (feature.add_draft)
           action  Model/Modify > Thread  (feature.add_thread)
           action  Model/Modify > Fillet  (feature.add_fillet)
           action  Model/Modify > Chamfer  (feature.add_chamfer)
           action  Model/Select > Pick edges  (check mark)
           action  Model/Steps > Duplicate step  (feature.duplicate)
           action  Model/Steps > Turn off  (feature.suppress)
           action  Model/Steps > Turn on  (feature.suppress)
           action  Model/Steps > Use for reference  (feature.reference)
           action  Model/Steps > Make a body  (feature.reference)
           action  Model/Steps > New folder  (folder.add)
           action  Model/Steps > Delete step  (feature.delete)
           action  Assemble/Insert > Insert part  (component.insert)
           action  Assemble/Insert > Insert copy  (component.insert)
           action  Model/Make > Make Parts from Bodies  (runs plugin code)
           action  Assemble/Insert > New part  (component.new)
           action  Assemble/Insert > Add another  (runs plugin code)
           action  Assemble/Component > Ground  (check mark)
           action  Assemble/Component > Delete component  (component.delete)
           action  Assemble/Edit > Edit part  (runs plugin code)
           action  Assemble/Edit > Open part  (opens a file)
           action  Assemble/Joints > Joint  (check mark)
           action  Assemble/Joints > Reset joints  (joint.reset)
           action  Assemble/Parts > Update linked parts  (part.update)
           action  Assemble/Parts > Find linked file  (part.relink)
           action  Assemble/Parts > Make part inside  (part.make_inside)
           action  Assemble/Parts > Save part as file  (part.save_as)
           action  Assemble/Explode > Explode  (check mark)
           action  Assemble/Explode > Add explode step  (runs plugin code)
```

With the plugins in your build folder (the plugin guide's Hello plugin is one):

<!-- cli-example -->
```console
$ sketchbillet_cli plugins --plugins build/dev/sketchbillet-plugins
loaded   example.ruler 1.0.0  Ruler
           tier    foundation
           service example.ruler/1
           action  View/Display > Ruler shows inches  (check mark)
loaded   example.tape 1.0.0  Tape
           tier    tools
           log: The ruler shows lengths in in.
           log: A 25.4 mm box is 1.00 in long.
loaded   sb.modeling 0.1.0  Modeling (built in)
           tier    foundation
           command assembly.from_bodies
           command assembly.new
           command component.add
           command component.delete
           command component.ground
           command component.insert
           command component.new
           command component.place
           command component.rename
           command document.set_units
           command drawing.add_part_sheets
           command drawing.add_projected_view
           command drawing.add_section
           command drawing.add_sheet
           command drawing.add_size
           command drawing.add_view
           command drawing.arrange_sizes
           command drawing.delete_sheet
           command drawing.delete_view
           command drawing.move_balloon
           command drawing.move_parts_list
           command drawing.move_size
           command drawing.move_view
           command drawing.remove_size
           command drawing.set_part_cut
           command drawing.set_projection
           command drawing.set_scale
           command drawing.set_sheet
           command drawing.set_title
           command drawing.set_view
           command explode.add
           command explode.add_step
           command explode.delete
           command explode.delete_step
           command explode.rename
           command explode.set_step
           command feature.add_boolean
           command feature.add_box
           command feature.add_chamfer
           command feature.add_cylinder
           command feature.add_draft
           command feature.add_extrude
           command feature.add_fillet
           command feature.add_hole
           command feature.add_loft
           command feature.add_mirror
           command feature.add_move
           command feature.add_pattern
           command feature.add_plane
           command feature.add_revolve
           command feature.add_rib
           command feature.add_shell
           command feature.add_sketch
           command feature.add_sweep
           command feature.add_thread
           command feature.delete
           command feature.duplicate
           command feature.import
           command feature.reference
           command feature.reload_import
           command feature.rename
           command feature.set_color
           command feature.set_edges
           command feature.set_material
           command feature.set_sketch_face
           command feature.set_value
           command feature.slide
           command feature.suppress
           command feature.unlink
           command folder.add
           command folder.delete
           command folder.rename
           command joint.add
           command joint.delete
           command joint.reset
           command joint.set
           command material.define
           command material.delete
           command parameter.delete
           command parameter.rename
           command parameter.set
           command part.make_inside
           command part.relink
           command part.save_as
           command part.update
           command press_fit.add
           command press_fit.delete
           command sketch.add_arc
           command sketch.add_circle
           command sketch.add_line
           command sketch.add_point
           command sketch.add_pole
           command sketch.add_rectangle
           command sketch.add_spline
           command sketch.constrain
           command sketch.delete
           command sketch.import_spline
           command sketch.reload_spline
           command sketch.remove_pole
           command sketch.round_corner
           command sketch.set_spline
           command sketch.set_value
           command sketch.set_weight
           command sketch.trim
           command timeline.move
           command timeline.rollback
           action  Model/Create > Box  (feature.add_box)
           action  Model/Create > Cylinder  (feature.add_cylinder)
           action  Model/Combine > Union  (feature.add_boolean)
           action  Model/Combine > Cut  (feature.add_boolean)
           action  Model/Combine > Intersect  (feature.add_boolean)
           action  Model/Modify > Move  (feature.add_move)
           action  Model/Modify > Linked Copy  (feature.add_move)
           action  Model/Modify > Unlink Copy  (feature.unlink)
           action  Model/Create > Extrude  (feature.add_extrude)
           action  Model/Create > Revolve  (feature.add_revolve)
           action  Model/Create > Sweep  (feature.add_sweep)
           action  Model/Create > Loft  (feature.add_loft)
           action  Model/Create > Rib  (feature.add_rib)
           action  Model/Create > Hole  (feature.add_hole)
           action  Model/Create > Hole from two edges  (feature.add_hole)
           action  Model/Pattern > Linear pattern  (feature.add_pattern)
           action  Model/Pattern > Circular pattern  (feature.add_pattern)
           action  Model/Pattern > Mirror  (feature.add_mirror)
           action  Model/Modify > Shell  (feature.add_shell)
           action  Model/Modify > Draft  (feature.add_draft)
           action  Model/Modify > Thread  (feature.add_thread)
           action  Model/Modify > Fillet  (feature.add_fillet)
           action  Model/Modify > Chamfer  (feature.add_chamfer)
           action  Model/Select > Pick edges  (check mark)
           action  Model/Steps > Duplicate step  (feature.duplicate)
           action  Model/Steps > Turn off  (feature.suppress)
           action  Model/Steps > Turn on  (feature.suppress)
           action  Model/Steps > Use for reference  (feature.reference)
           action  Model/Steps > Make a body  (feature.reference)
           action  Model/Steps > New folder  (folder.add)
           action  Model/Steps > Delete step  (feature.delete)
           action  Assemble/Insert > Insert part  (component.insert)
           action  Assemble/Insert > Insert copy  (component.insert)
           action  Model/Make > Make Parts from Bodies  (runs plugin code)
           action  Assemble/Insert > New part  (component.new)
           action  Assemble/Insert > Add another  (runs plugin code)
           action  Assemble/Component > Ground  (check mark)
           action  Assemble/Component > Delete component  (component.delete)
           action  Assemble/Edit > Edit part  (runs plugin code)
           action  Assemble/Edit > Open part  (opens a file)
           action  Assemble/Joints > Joint  (check mark)
           action  Assemble/Joints > Reset joints  (joint.reset)
           action  Assemble/Parts > Update linked parts  (part.update)
           action  Assemble/Parts > Find linked file  (part.relink)
           action  Assemble/Parts > Make part inside  (part.make_inside)
           action  Assemble/Parts > Save part as file  (part.save_as)
           action  Assemble/Explode > Explode  (check mark)
           action  Assemble/Explode > Add explode step  (runs plugin code)
loaded   example.hello 1.0.0  Hello
           tier    tools
           command example.hello.add_cube
           action  Model/Create > Cube (Hello)  (example.hello.add_cube)
```

## When a plugin doesn't load

A plugin that can't load shows `failed` or `skipped`, with a line saying why and
how to fix it, and `sketchbillet_cli plugins` exits with code 1. SketchBillet's own tests keep some
broken plugins to check this:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli plugins --plugins build/dev/test-plugins
loaded   sb.modeling 0.1.0  Modeling (built in)
...
failed   test.badname 1.0.0  Test badname
           error [plugin.register_failed]: The Test badname plugin couldn't start. Its command feature.add_box must start with "test.badname.". Ask its author for a fixed version. (test.badname)
failed   test.noentry 1.0.0  Test noentry
           error [plugin.library_bad]: The Test noentry plugin's program file isn't a SketchBillet plugin (it has no SB_PLUGIN_ENTRY). Ask its author for a fixed version. (...)
failed   test.oldapi 1.0.0  Test oldapi
           error [plugin.api_version]: The Test oldapi plugin was built for a different version of SketchBillet (plugin API 0; this SketchBillet uses 101). Get a version of the plugin made for this SketchBillet. (...)
```

Every reason and its fix is listed in the plugin guide's
[plugin.json page](../plugin-guide/manifest.md#when-sketchbillet-refuses-a-plugin).

The `test.warns` plugin above sends an event named after another plugin, so it
loads with a warning. With `--strict`, that warning makes `sketchbillet_cli plugins` fail,
which is what a plugin author's CI wants:

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli plugins --plugins build/dev/test-plugins --strict
loaded   sb.modeling 0.1.0  Modeling (built in)
...
loaded   test.warns 1.0.0  Test warns
           warning [plugin.event_name]: Test warns sent the event test.other.ping. Event names must start with the plugin id, like test.warns.something, so they don't clash.
...
```

The slow-start limit must be a whole number of milliseconds:

<!-- cli-example exit=2 -->
```console
$ sketchbillet_cli plugins --slow-start-ms soon
error: --slow-start-ms needs a whole number of milliseconds, like 500 (0 turns the warning off).
```

To write your own plugin, start with the
[plugin developer guide](../plugin-guide/README.md).
