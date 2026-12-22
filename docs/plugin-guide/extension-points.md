# What a plugin can do

Everything a plugin does goes through the `PluginContext` that SketchBillet hands to its
register function. This page lists what that context offers today, with a short
example of each. The API reference (`sb::plugin::PluginContext`) has every detail.

## Add commands

A command is anything a student can do to a design: add a step, change a number,
delete a step. The toolbar, scripts and the AI assistant all run commands by name, so a
command you add is usable everywhere.

```cpp
ctx.addCommand(
    {"sam.cube.add_cube",                // name: starts with your plugin id
     "Add cube",                         // label people see
     "Adds a cube at the origin.",       // one plain sentence
     {{"size", model::ArgType::Number,   // arguments
       "Length of each side, in mm. Default 20 mm.", false, {}}}},
    &makeAddCube);                       // builds the command
```

Argument types:

| `ArgType` | Value in C++ | On the `sketchbillet_cli run` command line | Read it with |
| --- | --- | --- | --- |
| `Number` | `double`, in mm or radians | `size=25` | `model::argNumber` |
| `Integer` | `std::int64_t` | `count=3` | `std::get<std::int64_t>` |
| `Bool` | `bool` | `hollow=true` | `std::get<bool>` |
| `Text` | `std::string` | `name=Lid` | `model::argText` |
| `Choice` | `std::string`, one of `choices` | `operation=cut` | `model::argText` |
| `Vec3` | `kernel::Vec3`, in mm | `at=10,0,5` | `model::argVec3` |
| `FeatureRef` | `FeatureId` of a step | `a=Box1` | `model::argFeature` |
| `FeatureList` | `std::vector<FeatureId>`, one or more steps | `steps=Box1,Hole` | `model::argFeatures` |
| `FolderRef` | `FolderId` of a folder in the feature tree | `folder=Holes` | `model::argFolder` |
| `Vec2` | `sketch::Point2`, a point on a sketch's plane, in mm | `at=10,5` | `model::argVec2` |
| `Vec2List` | `std::vector<sketch::Point2>`, points on a sketch's plane, in mm | `poles=0,0/0,30/40,30` | `model::argVec2List` |
| `GeometryList` | `std::vector<model::GeometryRef>`, edges of the body in the command's `body` argument (picked in the app) | `edges=9,12`, numbered as `sketchbillet_cli open <design.sb> --edges <body>` lists them | `model::argGeometry` |
| `Face` | `model::GeometryRef`, one face of the body in the command's `body` argument (picked in the app) | `face=6`, numbered as `sketchbillet_cli open <design.sb> --faces <body>` lists them | `model::argFace` |
| `FaceList` | `std::vector<model::GeometryRef>`, faces of the body in the command's `body` argument (picked in the app) | `faces=1,6`, numbered as `sketchbillet_cli open <design.sb> --faces <body>` lists them | `model::argGeometry` |

SketchBillet checks the arguments before calling your factory: unknown names, missing
required arguments, wrong types, choices and steps that don't exist all get a
plain message. Your factory still checks what only it knows (a size of 0 mm, say)
when its command runs.

Commands can only be added while the register function runs.

## Add toolbar buttons and dropdown items

An **action** is a tool on SketchBillet's toolbar that runs a command by name.
Actions are plain data with no Qt code, so a plugin that adds them still works
in `sketchbillet_cli`.

The toolbar has **tabs** (Model, Sketch, Inspect, View), and each tab has
**panels** (Create, Modify, Combine...). Every panel has its name underneath,
with a dropdown of everything in it (**Create ▾**). `menu` says where your
action goes: the tab, a `/`, then the panel. Both are made if they don't exist
yet.

```cpp
ctx.addAction({.id = "sam.cube.cube",           // starts with your plugin id
               .text = "Cube",                  // the words on the item
               .menu = "Model/Create",          // the Create panel of the Model tab
               .command = "sam.cube.add_cube",  // the command it runs
               .args = {{"size", 30.0}},        // fixed settings for the command
               .shortcut = "Ctrl+Shift+U",
               .toolbar = true,                 // a button on the panel, too
               .tip = "Add a 30 mm cube."});
```

**Settings from the selection.** List argument names in `fromSelection`, and
SketchBillet fills them with the selected steps, in the order they were picked. The
item is only enabled when exactly that many steps are selected. This is how
`sb.modeling`'s **Combine > Cut** works:

```cpp
ctx.addAction({.id = "sb.modeling.cut", .text = "Cut", .menu = "Model/Combine",
               .command = "feature.add_boolean",
               .args = {{"operation", std::string("cut")}},
               .fromSelection = {"a", "b"},
               .tip = "Cut the second selected body out of the first."});
```

To let fewer steps be picked, set `fromSelectionAtLeast` to the fewest: the
arguments after the ones picked are left out. **Sweep** takes the shape's
sketch, and the path's sketch if a second one is picked (with one, it follows a
helix):

```cpp
ctx.addAction({.id = "sb.modeling.sweep", .text = "Sweep", .menu = "Model/Create",
               .command = "feature.add_sweep",
               .fromSelection = {"sketch", "path"},
               .fromSelectionAtLeast = 1,
               .tip = "Carry the picked sketch's shapes along the second sketch, or a helix."});
```

**All the selected steps.** For a command that works on any number of steps,
give a `FeatureList` argument's name in `fromSelectionList`. SketchBillet fills it with
every selected step, in the order they were picked, and enables the item when one
or more steps are selected. This is how **Steps > Turn off** works:

```cpp
ctx.addAction({.id = "sb.modeling.turn_off", .text = "Turn off", .menu = "Model/Steps",
               .command = "feature.suppress",
               .args = {{"off", true}},
               .fromSelectionList = "steps",
               .tip = "Turn the picked steps off, so they aren't built. Nothing is deleted."});
```

Use `fromSelection` or `fromSelectionList`, not both.

**Picked edges.** For a command that changes edges of a body, give its
`GeometryList` argument's name in `fromEdges`, and the argument its body goes in
in `fromEdgesBody`. SketchBillet fills them with the edges picked in the 3D view,
which must all be on one body. Clicked with no edges picked, the item turns on
picking edges and tells the student to click the edges, then click it again. This
is how **Modify > Fillet** works:

```cpp
ctx.addAction({.id = "sb.modeling.fillet", .text = "Fillet", .menu = "Model/Modify",
               .command = "feature.add_fillet",
               .args = {{"radius", 1.0}},
               .fromEdges = "edges",
               .fromEdgesBody = "body",
               .tip = "Round the picked edges by 1 mm."});
```

**A picked component.** In an assembly, `fromComponent` fills a `Text` argument
with the picked component's name (like `Wheel 2`), and `fromComponentPart` with
its part's name (like `Wheel`). The item is greyed out unless exactly one
component is picked. This is how **Assemble > Delete component** works:

```cpp
ctx.addAction({.id = "sb.modeling.delete_component", .text = "Delete component",
               .menu = "Assemble/Component",
               .command = "component.delete",
               .fromComponent = "component",
               .tip = "Take the picked component out of the assembly."});
```

**A file.** `fromFile` fills a `Text` argument with a file the student picks:
clicking the item opens a file window, and the file's full path goes in the
argument. `fileTypes` says which files the window shows; `saveFile = true` asks
for a new file instead of one to open, and `suggestedFile` gives the name it
starts with. Closing the window does nothing. This is how **Assemble > Save part
as file** works:

```cpp
ctx.addAction({.id = "sb.modeling.save_part", .text = "Save part as file",
               .menu = "Assemble/Parts",
               .command = "part.save_as",
               .fromComponentPart = "part",
               .fromFile = "file",
               .fileTypes = "SketchBillet designs (*.sb)",
               .saveFile = true,
               .suggestedFile = [&] { return partName() + ".sb"; },
               .tip = "Save the picked component's part as a .sb file of its own."});
```

**Buttons.** Every action is in its panel's dropdown. `.toolbar = true` also
makes it a button on the panel: give that to the tools students use most, and
leave the rest in the dropdown, so the toolbar stays short. If its words are too
long for a button, give shorter ones in `buttonText`: the sketcher's **New
sketch on XY (the ground)** is just **New sketch** on its button.

- **Greyed out when it can't be used.** A button that can't be used right now
  (see `enabled` below) is greyed out, like its dropdown item. The sketcher's
  constraint buttons work this way: pick two lines and **Parallel** can be used.
- **In more than one place.** Several places, split by `;`, put it in each:
  `.menu = "Model/Inspect;Inspect/Measure"` puts Measure on the Model tab and the
  Inspect tab.
- **A tab's main button.** `.primary = true` makes it the one big green button at
  the right end of its tab, like **Finish sketch**. Then `menu` is just the tab.

**Icons.** Give a button a picture with `icon`: SVG text drawn in a 24 by 24
box. SketchBillet shows it on the button (with the words under it) and next to the
dropdown item, and greys it out with the item. Write `currentColor` for lines that should
be dark on a light theme and light on a dark one. Text that isn't SVG SketchBillet can draw
just leaves the button with words.

```cpp
ctx.addAction({.id = "sam.cube.cube", .text = "Cube", .menu = "Model/Create",
               .command = "sam.cube.add_cube", .args = {{"size", 30.0}},
               .toolbar = true,
               .icon = R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">
                            <rect x="4" y="4" width="16" height="16" fill="#78ade9"
                                  stroke="currentColor" stroke-width="1.5"/>
                          </svg>)",
               .tip = "Add a 30 mm cube."});
```

To match SketchBillet's own icons: lines 1.5 wide in `currentColor`, with round ends;
solids in light blue `#b4d3f7`, blue `#78ade9` and dark blue `#3f7fcf`; sketch
lines in `#1e6fe0`; green `#2e9e4f` for adding or finishing. SketchBillet's own are in
`plugins/modeling/icons/` and `plugins/sketcher/icons/`. A built-in plugin keeps
each icon in its own `.svg` file and builds it in with `sb_embed_files()` (see
`cmake/SbEmbed.cmake`).

**Tabs that come and go.** Some work needs its own tab, and the usual one only
gets in the way. While a sketch is being edited, the **Sketch** tab shows and is
picked, and the **Model** tab hides. To do this, describe your tab with
`ctx.addTab()`, saying which **toolbar mode** it shows in, and switch to that mode
with `ctx.setToolbarMode()` while the work goes on:

```cpp
ctx.addTab({.name = "Paint", .always = false, .mode = "sam.paint.painting"});
ctx.addAction({.id = "sam.paint.brush", .text = "Brush", .menu = "Paint/Brushes",
               .toolbar = true,
               .toolbarMode = "sam.paint.painting",
               .run = [] { /* pick the brush */ }});
// When painting starts: the Paint tab shows, and is picked.
ctx.setToolbarMode("sam.paint.painting");
// When it stops: back to the tab the student had before.
ctx.setToolbarMode("");
```

- A tab no plugin describes always shows, like **Inspect** and **View**. The
  Model tab is described with an empty `mode`: it shows only when no mode is on.
- Only one mode is on at a time. SketchBillet sends `ToolbarModeChanged` when it switches.
- Mode names start with your plugin id and a dot, like event names; otherwise
  SketchBillet warns.
- The first plugin to describe a tab decides when it shows.
- An item with a `toolbarMode` wins any shortcut it shares with another item
  while its mode is on. The sketcher's **Delete picked** has the Delete key, so
  while a sketch is edited, Delete deletes the picked lines, not the step. The
  other item gets its keys back when the mode ends.
- Every item's shortcut works whichever tab is showing.

**Submenus.** More `/`s in `menu` make a submenu of the panel's dropdown:
`.menu = "View/Grid/Grid style"` puts the item in the **Grid style** submenu of
the View tab's **Grid** panel. A single name, like `.menu = "Paint"`, is a panel
of that name on a tab of that name.

SketchBillet refuses a plugin whose action has a badly formed id, an id another action
already has, or a command no loaded plugin has. Like commands, actions can only
be added while the register function runs.

## Check-mark items, and items that run your own code

Some items don't change a design: they turn something on or off, or open a
dialog. Give them a `run` function instead of a command. Add `checked` and the
item gets a check mark whenever it returns `true`. (For things the viewer shows,
use view options instead, described below: they make these items for you.)

```cpp
auto& settings = ctx.settings();
ctx.addAction({.id = "sam.notes.show_dates",
               .text = "Show dates on notes",
               .menu = "View/Notes",
               .tip = "Write the date next to every note.",
               .run = [&settings] { settings.set("dates", !settings.flag("dates")); },
               .checked = [&settings] { return settings.flag("dates"); }});
```

- SketchBillet asks `checked` when the dropdown opens, after every change to a design, and
  whenever a setting changes, so the check mark is always right.
- `currentText` (optional) gives the item's words the same way, for items like
  **Other (12.5 mm)...** whose words change.
- `enabled` (optional) greys the item out whenever it returns `false`, so a
  student can't pick something that can't work right now. Its button greys out
  too. SketchBillet asks it at the
  same times as `checked`. If it depends on something only your plugin knows
  (like "a sketch is being edited"), send `plugin::ActionsChanged{}` with
  `ctx.publish` when that changes, and SketchBillet asks again:

```cpp
static bool recording = false;  // something only this plugin knows
ctx.addAction({.id = "sam.notes.stop",
               .text = "Stop recording",
               .menu = "View/Notes",
               .run = [&ctx] {
                   recording = false;
                   ctx.publish(plugin::ActionsChanged{});
               },
               .enabled = [] { return recording; }});
```

- An item with `enabled` that throws an exception is greyed out.
- An item has a command, a `run` function *or* an `openFile` function (below),
  just one; SketchBillet refuses the plugin otherwise.
- Changes to designs still go through commands. A `run` function that wants to
  change a design runs a command with `ctx.documents()`, so undo works.
- If `run` throws an exception, SketchBillet shows "*item* stopped with an error" in the
  status bar and keeps going.
- In `sketchbillet_cli plugins` these items show `(check mark)`, `(runs plugin code)`
  or `(opens a file)` instead of a command name.

**Items that open a design.** Give `openFile` instead, and SketchBillet opens the
`.sb` file it gives (its full path) beside the open designs, in a tab of its own,
or shows that tab if it's open already. An empty path opens nothing. This is how
**Assemble > Open part** opens a linked part's file:

```cpp
ctx.addAction({.id = "sb.modeling.open_part", .text = "Open part",
               .menu = "Assemble/Edit",
               .tip = "Open the picked component's part file beside the assembly.",
               .openFile = [&] { return pickedPartLink(); },  // "" if it has no file
               .enabled = [&] { return !pickedPartLink().empty(); }});
```

## Remember settings

`ctx.settings()` is your plugin's own settings. The desktop app keeps them between
runs, with SketchBillet's own settings; `sketchbillet_cli` keeps them only while it runs.

```cpp
auto& settings = ctx.settings();
double spacing = settings.number("spacing", 10.0);  // mm; 10 if never set
bool dates = settings.flag("dates");                // false if never set
std::string name = settings.text("name", "Sam");

settings.set("spacing", 12.5);  // numbers, text or true/false
settings.remove("name");        // back to the fallback
```

- Names are yours alone: SketchBillet stores `spacing` as `plugins/sam.notes/spacing`, so
  two plugins can both have a `spacing`.
- Numbers are saved with a `.` as the decimal point on every computer, and
  read back exactly.
- Changing a setting sends a `sb.SettingChanged` event with the plugin id and the
  name, only if the value really changed. Listen to it to update what you show:

  ```cpp
  ctx.listen<sb::plugin::SettingChanged>([](const sb::plugin::SettingChanged& e) {
      if (e.plugin == "sam.notes" && e.key == "dates") { /* redraw the notes */ }
  });
  ```

- Store your own settings only. Read other plugins' settings through a
  [service](sharing.md) they offer, so they can change how they keep them.

The [Ruler example](sharing.md#step-2-offer-it) uses a setting and a check-mark
item together.

## Use the selection

`ctx.selection()` is what the student has picked, shared by every panel and view.

```cpp
auto& sel = ctx.selection();
if (sel.features().size() == 1) {
    const auto* step = ctx.documents().find(sel.doc())->find(sel.features()[0]);
}
sel.set(docId, {boxId});   // select the box everywhere
```

Every change sends `SelectionChanged`. The selection keeps itself valid: steps
that are deleted or undone drop out, and closing the design clears it.

The design itself can be picked too, instead of any of its steps: that's what the
feature tree's **Document settings** row does, and Properties then shows the
design's settings.

```cpp
sel.pickDesign(docId);                  // Document settings
if (sel.designPicked()) { /* show the design's settings, not a step's */ }
```

`SelectionChanged::design` says which kind of selection it is. Picking steps
with `set()` un-picks the design.

In an assembly, the student picks **components** instead: clicking one in the
viewer or the feature tree picks it, wherever its part's bodies are drawn.

```cpp
sel.setComponents(carId, {wheel1Id});   // a model::ComponentId each
for (const auto& id : sel.components()) {
    const auto* wheel = ctx.documents().find(sel.doc())->findComponent(id);  // its name, part, placement
}
```

`SelectionChanged::components` lists them. Picking steps, the design or edges
un-picks components, and deleted components drop out.

**Joints** are picked the same way, in the feature tree's Joints:
`sel.setJoints(carId, {jointId})`, `sel.joints()` and
`SelectionChanged::joints`. Components and joints aren't picked together. Where
a joint's sides are now is in the latest rebuild:

```cpp
for (const auto& id : sel.joints()) {
    const auto* r = ctx.documents().lastRebuild(sel.doc())->joint(id);
    if (r && r->aFrame) ctx.log("Its sides meet at z = " + std::to_string(r->aFrame->origin.z) + " mm");
}
```

**An exploded view** an assembly is shown in isn't a pick: it stays while the
student picks components, to add a step. `sel.showExploded(carId, viewId)` shows
it (the viewer draws each component slid by `model::explodePath()`), a nil view
shows the assembly as it is again, and `sel.explodedView()` and
`sel.explodedDoc()` say which is shown. Each change sends `ExplodedViewShown`:

```cpp
ctx.listen<sb::plugin::ExplodedViewShown>([&ctx](const auto& e) {
    const auto* car = ctx.documents().find(e.doc);
    if (const auto* view = car ? car->findExplodedView(e.view) : nullptr) ctx.log("Showing " + view->name);
});
```

Edges or faces can be picked instead of steps. While `pickMode()` is
`PickMode::Edges` (**Select > Pick edges**), clicking a body in the viewer picks
the edge under the mouse; while it's `PickMode::Faces` (**Sketch > New sketch on a
face**), the face, one at a time; while it's `PickMode::Measure` (**Tools >
Measure**), the face, edge or point (vertex) under the mouse, up to two at a time:
a third click starts again with just the one clicked. Each picked edge, face or
point is a `PickedElement`: its body's step, and a lasting `model::GeometryRef` to
it (`ref.kind` says which; see `sb/model/Naming.h`, and "Naming faces and edges"
in the design notes).

```cpp
sel.setPickMode(plugin::PickMode::Edges);  // clicks pick edges
for (const auto& e : sel.elements()) {     // each: e.body, e.ref
    const auto* names = ctx.documents().lastRebuild(sel.doc())->result(e.body)->names.get();
    const auto where = model::resolve(e.ref, *names);  // its number in this rebuild
}
```

Picking edges with `setElements()` un-picks steps, and the other way round.
Changing the pick mode forgets the picked edges or faces.

In an assembly, `PickMode::Joint` (**Assemble > Joint**) picks a face, edge or
point on a component, two at a time, like Measure. A pick on a component has its
`component` set, and its `body` is one of that component's part's bodies, so its
names are in the part's own build:

```cpp
for (const auto& e : sel.elements()) {
    if (e.component.isNil()) continue;  // not on a component
    const auto* design = ctx.documents().find(sel.doc());
    const auto* part = design->findPart(design->findComponent(e.component)->part);
    const auto* names = ctx.documents().lastRebuild(sel.doc())->part(part->id())->result(e.body)->names.get();
}
```

To pick on one body only, as it was before the steps that used it (to pick a
Fillet's edges again, say), call `setPickOnly(body)` after `setPickMode()`: the
viewer then shows just that body. Going back to `PickMode::Bodies` shows every
body again.

```cpp
sel.setPickMode(plugin::PickMode::Edges);
sel.setPickOnly(fillet.body());  // the body before the fillet, alone
```

## Add view options (desktop app only)

If your plugin draws something in the viewer that the student may want to turn on
or off or adjust, make it a **view option**. The `sb.viewoptions` plugin then
remembers it, checks it, adds its items to the View tab, and shows it in the **View
options** panel next to the grid and the axes. You don't write any toolbar or
settings code.

List `sb.viewoptions` in `requires` in your `plugin.json` (`"requires":
["sb.viewoptions"]`). Because it's required, SketchBillet loads it first, so you can look
up its service while registering:

```cpp
#include "sb/viewoptions/ViewOptions.h"

void registerNotes(sb::plugin::PluginContext& ctx) {
    auto* options = ctx.service<sb::viewoptions::IViewOptions>();
    if (!options) return;  // not in the desktop app
    using sb::viewoptions::OptionKind;
    sb::viewoptions::addOption(ctx, *options,
        {.id = "sam.notes.show", .text = "Show notes", .group = "Notes",
         .kind = OptionKind::Flag, .initial = true});
    sb::viewoptions::addOption(ctx, *options,
        {.id = "sam.notes.size", .text = "Note size", .group = "Notes",
         .kind = OptionKind::Length, .initial = 5.0, .min = 1, .max = 50,
         .presets = {2, 5, 10}});

    // Redraw when one of your options changes.
    ctx.listen<sb::viewoptions::ViewOptionChanged>([&ctx, options](const auto& e) {
        if (e.option.rfind("sam.notes.", 0) == 0) { /* options->flag("sam.notes.show") ... */ }
    });
}
```

| Kind | Holds | On the View tab (in the panel named after its `group`) |
| --- | --- | --- |
| `Flag` | On or off (`bool`) | A check-mark item (with `shortcut`, if you give one) |
| `Choice` | One of `choices` (each a `value` that's stored and a `text` that's shown) | A submenu named after the option, one item each |
| `Length` | A length in mm between `min` and `max` | A submenu of `presets` ("5 mm") and **Other...**, which asks for any value |
| `Number` | A number between `min` and `max` | Like Length, without "mm" |

- A Flag with `.button = true` (and an `icon`) is also a button on its panel, like
  the grid's **Show grid** and **Snap to grid**. An option with no `group` goes in
  the View tab's **Options** panel.
- Read values with `options->flag(id)`, `number(id)` or `choice(id)`; change them
  with `options->set(id, value)`. A value outside the limits, or not one of the
  choices, is refused with a plain message, and nothing changes.
- Option ids start with your plugin's id and a dot. The items `addOption`
  makes are yours too, with ids built from the option's: `sam.notes.show`,
  `sam.notes.size.5`, `sam.notes.size.other`.
- Every change sends `sb.viewoptions.changed` (`ViewOptionChanged`) with the
  option's id.
- SketchBillet keeps the values with the app's settings, under
  `plugins/sb.viewoptions/<option id>`.

**Panes.** Every option has an all-panes value, and the student can give one pane
its own value (right-click in the pane, or the panel's "Show options for"). If what
you draw depends on an option, draw it for each pane that has its own value:

```cpp
// The pane's own value if it has one, otherwise the all-panes value.
bool show = options->flag("sam.notes.show", pane);
// Which panes exist, and whether one has its own value.
for (const auto& p : options->panes()) {
    if (options->hasOwn("sam.notes.show", p.key)) {
        ctx.overlays().set("notes", notesOverlay(options->flag("sam.notes.show", p.key)), p.key);
    }
}
```

- An overlay set with a pane's key is drawn in that pane **instead of** the
  every-pane overlay with the same name; remove it with `remove("notes", pane)`
  when the pane follows all panes again.
- `ViewOptionChanged` has a `pane`: empty when the all-panes value changed, a
  pane's key when only that pane's value did. `PanesChanged` is sent when panes come
  and go, are renamed, or the student clicks into another pane
  (`options->activePane()`).
- `options->set(id, value)` changes every pane and clears the panes' own values;
  `options->setInPane(id, value, pane)` changes one pane.

**Worked examples:** the built-in [axes](../../plugins/axes/AxesPlugin.cpp)
(two Flags) and [grid](../../plugins/grid/GridPlugin.cpp) (Flags, a Choice and a
Length) plugins.

## Use the grid (desktop app only)

The grid is a plugin too: `sb.grid`. It offers the grid to other plugins as the
`sb.grid/2` service, described by its contract header `sb/grid/Grid.h`. A tool
that lets the student place points with the mouse snaps them through it, so it
obeys **Grid > Snap to grid** like everything else.

List `sb.grid` in `uses` in your `plugin.json` (`"uses": ["sb.grid"]`), then look
the grid up when your plugin starts:

```cpp
#include "sb/grid/Grid.h"

ctx.onStart([&ctx] {
    if (auto* grid = ctx.service<sb::grid::IGrid>()) {
        // The pane the point was picked in: a pane can have its own grid.
        kernel::Vec3 p = grid->snap(pointUnderMouse, pane);  // unchanged when snapping is off there
        const auto g = grid->settings(pane);                 // visible, spacing (mm), snap, style
    }
});
ctx.listen<sb::grid::GridChanged>([](const sb::grid::GridChanged& e) { /* e.grid.spacing */ });
```

`sketchbillet_cli` doesn't load `sb.grid`, so the service is `nullptr` there. The student
changes the grid with the View tab and the View options panel; other plugins only
read it. A pane's key comes from the view options (`options->activePane()` is the
pane the student is working in). `GridChanged` has a `pane` too: empty when the
all-panes grid changed.

## Draw with the mouse (desktop app only)

A **view tool** lets the student draw with the mouse on a plane, the way the
sketcher's Line and Circle tools do. The viewer (`sb.viewer`) offers it as the
`sb.viewer/8` service, described by its contract header `sb/viewer/Viewer.h`.
While your tool runs, a left click in any pane tells you the point on the plane
(in mm) instead of turning the view or picking; moving the mouse tells you too, so
you can draw a preview with an overlay. Panning and zooming still work, and Escape
calls `cancelled()`.

List `sb.viewer` in `uses` (or `requires`), then start your tool when the student
asks for it, for example from a toolbar item:

```cpp
#include "sb/viewer/Viewer.h"

struct DotTool final : sb::viewer::IViewTool {
    sb::plugin::PluginContext& ctx;
    explicit DotTool(sb::plugin::PluginContext& c) : ctx(c) {}
    void moved(const sb::viewer::ToolPoint&) override {}
    void clicked(const sb::viewer::ToolPoint& p) override {
        // p.at is the point in mm; p.pixel is how many mm one screen pixel covers there,
        // for "close enough"; p.pane is the pane, for the grid: snap with grid->snap(p.at, p.pane).
        sb::plugin::Overlay dot{.shape = sb::plugin::OverlayShape::Points, .points = {p.at}, .size = 8};
        ctx.overlays().set("dot", dot);
    }
    void cancelled() override {  // Escape
        if (auto* viewer = ctx.service<sb::viewer::IViewer>()) viewer->stopTool(*this);
    }
};

auto tool = std::make_shared<DotTool>(ctx);
ctx.addAction({.id = "sam.dots.place", .text = "Place a dot", .menu = "Model/Dots",
               .run = [&ctx, tool] {
                   auto* viewer = ctx.service<sb::viewer::IViewer>();
                   if (!viewer) return;
                   const sb::viewer::ToolPlane ground{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};  // XY
                   viewer->face(ground);              // look straight down at it
                   viewer->startTool(*tool, ground);  // clicks now come to the tool
               }});
```

**Dragging.** If the student presses the left button and moves more than a few
pixels, that's a drag, not a click: your tool's `dragged(from, to)` is called on
every move, with where the button went down and where the mouse is now, then
`dropped(from, to)` when the button comes up. Both do nothing unless you override
them. Escape during a drag calls `cancelled()`: put things back, and ignore the
`dropped()` that follows. `p.add` is true when Ctrl or Shift is held, for "add
to what's picked".

```cpp
void dragged(const sb::viewer::ToolPoint& from, const sb::viewer::ToolPoint& to) override {
    // Move a preview by (to.at - from.at); change the design only when it's dropped.
}
void dropped(const sb::viewer::ToolPoint& from, const sb::viewer::ToolPoint& to) override {
    // Run one command here, so the whole drag is one undo step.
}
```

One tool runs at a time: starting yours stops the one that was running. Stop it
with `stopTool()` when you're done, so clicks pick and turn the view again.
`sketchbillet_cli` has no viewers, so nothing calls your tool there.

**Dragging sketches.** `ctx.documents().solver()` gives the sketch solver. Its
`drag(sketch, pulls)` moves a sketch so every constraint stays true while the
pulled points follow the mouse, fast enough to call on every move; the
sketcher's Select tool is built on it. A solved sketch's
`freePoints` and `freeEntities` (in the rebuild result) say what can still move.

## Handles to drag (desktop app only)

A **handle** is an arrow, a small square or a ring drawn in every viewer for the
student to drag, like the arrows SketchBillet's own `sb.movehandles` plugin puts on
a picked body. The viewer draws handles over the design, so they can always be
grabbed, lights up the one under the mouse, and tells you how far it's been
dragged: along an arrow or across a square's flat plane (in mm), or round a ring
(in radians). It changes nothing itself:
you decide what a drag does. Handles use the same `sb.viewer/8` service as
tools, and aren't shown while a tool runs.

```cpp
#include "sb/viewer/Viewer.h"

struct Slider final : sb::viewer::IHandleUser {
    void dragged(const std::string& id, const sb::kernel::Vec3& by) override {
        // by: how far since the button went down, in mm. Show a preview
        // (previewMove(), below), or run a command with continuesPrevious.
    }
    void dropped(const std::string& id, const sb::kernel::Vec3& by) override {}  // change the design
    void cancelled() override {}  // Escape: put back what the drag changed
};

auto slider = std::make_shared<Slider>();
if (auto* viewer = ctx.service<sb::viewer::IViewer>()) {
    sb::viewer::Handle up{.id = "up", .at = {0, 0, 10}, .direction = {0, 0, 1}, .length = 30, .b = 230};
    viewer->setHandles(*slider, {up});  // replaces the handles that were there
}
```

`setHandles()` replaces the handles shown, even another plugin's; give yours
again when the thing they move moves, and `clearHandles()` to take them away.
While a drag goes on, the viewer works it out from the handle as it was when the
button went down, so moving the handles with the body doesn't upset it.
`Handle::kind` is `Arrow` (drags along `direction`), `Square` (drags across the
plane square to `direction`, with sides `length` pixels long) or `Ring` (a circle
`length` pixels across from its middle, square to `direction`, that drags round).
For a ring, `by.x` is how far it has turned, in radians, counterclockwise when
you look back along `direction`; it carries on past half a turn, so turning it
right round gives about 6.28. `by.y` and `by.z` are 0:

```cpp
sb::viewer::Handle dial{.id = "dial", .kind = sb::viewer::HandleKind::Ring, .at = {0, 0, 10},
                        .direction = {0, 0, 1}, .length = 70, .r = 240, .g = 140, .b = 20};
// In dragged(): double turned = by.x;  // radians
```

**Previews keep drags smooth.** Changing the design on every mouse move means a
rebuild each time, which is slow for a big body (an imported mesh can have
thousands of faces). Instead, `previewMove()` draws a body moved without
changing the design: the viewer moves its picture, which is instant at any size.
Change the design once, in `dropped()`, after `clearPreview()` (so the body isn't
moved twice); `cancelled()` only needs `clearPreview()`. This is how `sb.movehandles`
drags bodies:

```cpp
void dragged(const std::string& id, const sb::kernel::Vec3& by) override {
    viewer->previewMove(body, sb::kernel::Motion{by});  // slid by `by`, in mm
}
void dropped(const std::string& id, const sb::kernel::Vec3& by) override {
    viewer->clearPreview();
    ctx.documents().execute(doc, std::make_unique<sb::model::SlideBodyCommand>(body, by));
}
void cancelled() override { viewer->clearPreview(); }
```

In an assembly, `previewComponent()` draws a whole component moved, all its
bodies, the same way; `sb.movehandles` drops it with `model::PlaceComponentCommand`.
`previewComponents()` draws several moved together, the same way: that's how a
hinged lid turns with the knob on it. `model::dragJoint()` works out which
components a joint's value carries, and how they move, without a rebuild:

```cpp
// On a revolute joint: turned by the ring, from the value it had (radians).
if (auto drag = sb::model::dragJoint(design, *report, hinge, startValue + by.x))
    viewer->previewComponents(drag->components, drag->motion);
// In dropped(): set the joint's value to drag->value with model::SetJointCommand.
```

A preview isn't a step: steps that use the body catch up when the design
changes. If you do change the design during a drag, commands like
`model::SlideBodyCommand` take `continuesPrevious`, so each part of a drag joins
the one before into one undo step.

## Squares to click (desktop app only)

A **choice** is a flat, see-through square in every viewer for the student to
click, like the three planes SketchBillet's **New sketch** shows (XY, XZ and YZ).
The one under the mouse lights up, and the viewer tells you which was clicked,
by its id. Clicking anywhere else picks as usual, and a drag still turns the
view, so the student can turn round to see a plane before clicking it. Choices
use the same `sb.viewer/8` service.

```cpp
#include "sb/viewer/Viewer.h"

struct Picker final : sb::viewer::IChoiceUser {
    sb::plugin::PluginContext& ctx;
    explicit Picker(sb::plugin::PluginContext& c) : ctx(c) {}
    void chosen(const std::string& id) override {
        ctx.service<sb::viewer::IViewer>()->clearChoices(*this);  // the squares stay until you do
        // id is "floor" or "wall": do what was chosen.
    }
    void cancelled() override { ctx.service<sb::viewer::IViewer>()->clearChoices(*this); }  // Escape
};

auto picker = std::make_shared<Picker>(ctx);
if (auto* viewer = ctx.service<sb::viewer::IViewer>()) {
    viewer->offerChoices(*picker, {{.id = "floor", .label = "Floor", .xAxis = {1, 0, 0}, .yAxis = {0, 1, 0}, .b = 220},
                                   {.id = "wall", .label = "Wall", .xAxis = {1, 0, 0}, .yAxis = {0, 0, 1}, .g = 160}});
}
```

Each square starts at `origin` and reaches from `from` to `to` **screen pixels**
along `xAxis` and `yAxis`, so it stays the same size however far the view zooms.
Squares that meet at one point (like the three planes) leave a gap along the
lines where they meet, which keeps each one easy to click. `offerChoices()`
replaces the choices shown, even another plugin's; `clearChoices()` takes yours
away.

## Boxes to type numbers in (desktop app only)

A **number box** is a small box in the viewer, at a point of the design, for the
student to type a number in, like the box SketchBillet's sketcher opens on a
dimension that's clicked. They use the same `sb.viewer/8` service.

```cpp
#include "sb/viewer/Viewer.h"

struct Width final : sb::viewer::INumberUser {
    sb::plugin::PluginContext& ctx;
    std::string text = "90 mm";
    explicit Width(sb::plugin::PluginContext& c) : ctx(c) {}
    void typed(const std::string&, const std::string& now) override { text = now; }  // every change
    void entered(const std::string&) override {
        ctx.service<sb::viewer::IViewer>()->clearNumbers(*this);  // the boxes stay until you do
        // Use `text`: run a command with it.
    }
    void cancelled() override { ctx.service<sb::viewer::IViewer>()->clearNumbers(*this); }  // Escape
};

auto width = std::make_shared<Width>(ctx);
if (auto* viewer = ctx.service<sb::viewer::IViewer>()) {
    viewer->askNumbers(*width, {{.id = "width", .at = {45, -12, 0}, .text = width->text}}, "width");
}
```

- The boxes show in the active pane of every viewer. The last argument gives one
  of them the keyboard, with its words picked, so typing replaces them.
- **Tab** and **Shift+Tab** go from box to box, in the order given. **Enter**
  calls `entered()`, **Escape** `cancelled()`.
- Give the boxes again, with new `text` and `at`, as what they measure changes
  (while something is dragged, say). A box the student has typed in keeps what
  they typed until it's taken away.
- `askNumbers()` replaces the boxes shown, even another plugin's;
  `clearNumbers()` takes yours away. What's typed is plain text: read it as you
  like (the sketcher takes a number in the design's unit, or a formula).

## Draw in the viewer

An **overlay** is something every viewer draws over the design: lines, dots, or
a lattice like graph paper. It's plain data in mm, so your plugin needs no Qt or
3D code, and the viewer doesn't need to know what it means. This is how the grid
is drawn.

```cpp
sb::plugin::Overlay guide;
guide.points = {{0, 0, 0}, {50, 0, 0}, {0, 0, 0}, {0, 50, 0}};  // two 50 mm lines
guide.color = {230, 120, 20};                                 // orange
guide.size = 2;                                               // 2 pixels wide
ctx.overlays().set("guides", guide);  // its id is "sam.notes.guides"
```

| Shape | What it draws | Fill in |
| --- | --- | --- |
| `OverlayShape::Lines` | A line between each pair of points | `points` (in mm) |
| `OverlayShape::Points` | A dot at each point | `points` (in mm) |
| `OverlayShape::Lattice` | Lines every `spacing` mm on a plane, or dots where they cross | `lattice`: `origin`, `xAxis`, `yAxis`, `spacing` and `halfSize` in mm, `dots` |
| `OverlayShape::Labels` | Words that always face the screen, like the axes' X, Y and Z | `points` (in mm) and `texts`, one word for each point; `size` is the letters' height in pixels |
| `OverlayShape::Dimension` | A dimension, as on a drawing: extension lines, a line with arrowheads, and its number | `points`: where it measures from and to, and a point its line passes through (in mm); `texts[0]`: its number; `dimension` (below); `size`: the number's height in pixels |
| `OverlayShape::Triangles` | Filled triangles, like a mesh, in one flat color, seen from both sides | `points` (in mm): each three are one triangle. With a see-through `color` and `overBodies`, it shows something inside a body, like Check for Overlaps' red |

- Calling `set` again with the same name replaces the overlay; `remove("guides")`
  takes it away; `visible = false` hides it.
- `color` has an `a` part for see-through overlays (0 to 255); `size` is the line
  width or dot size in screen pixels.
- Overlays are never picked with the mouse and don't count for **Fit all**.
- Bodies hide what's behind them, overlays too. Set `overBodies = true` to draw
  an overlay over the design instead, never hidden, like the Measure tool's line
  and its distance.

To fill a shape the kernel made, cut it into triangles with
`kernel::IKernel::tessellate()`:

```cpp
sb::plugin::Overlay red{.shape = sb::plugin::OverlayShape::Triangles, .color = {220, 30, 30, 170},
                        .overBodies = true};
for (const auto& t : mesh.triangles)       // mesh = kernel->tessellate(shape, {0.1, 0.35})
    for (auto i : t) red.points.push_back({mesh.vertices[i][0], mesh.vertices[i][1], mesh.vertices[i][2]});
ctx.overlays().set("inside", red);
```
- Set `onViewCube = true` to draw it on the view cube instead of in the design.
  Then `points` are in screen pixels from the cube's middle, along x, y and z: it
  turns with the cube but doesn't pan or zoom, and the cube hides what's behind
  it. The cube's sides are `sb::plugin::kViewCubeHalfSize` (26) pixels from its
  middle, and its edges are bevelled `kViewCubeBevel` (6) pixels in. A line along
  an edge shows when it's more than 23 pixels out on both sides, but draw it more
  than 26 out if it should also show when the cube is seen straight at a side (in
  the Top, Front and Right views). Lattices can't go on the cube.
- A **Dimension** measures straight from one point to the other, or along
  `dimension.along` (a unit vector, like x for a horizontal distance). Its line
  runs through the third point, and extension lines join it to the measured
  points. `dimension.normal` is the plane it lies on. `arrowAtFrom` and
  `arrowAtTo` choose the arrowheads, and `textAtEnd` puts the number past the
  `to` end instead of in the middle, for a leader like a radius. Arrowheads stay
  the same size on the screen as the view zooms, and the number sits on a box of
  the background's color, so the line doesn't run through it:

  ```cpp
  sb::plugin::Overlay width;
  width.shape = sb::plugin::OverlayShape::Dimension;
  width.points = {{0, 0, 0}, {90, 0, 0}, {0, -12, 0}};  // 90 mm along x, its line 12 mm below
  width.texts = {"90 mm"};
  width.size = 13;
  ctx.overlays().set("width", width);
  ```
- Every change sends `sb.OverlaysChanged`, which the viewer listens to.
- If your plugin fails to start, SketchBillet removes its overlays.

**Worked example:** the built-in [grid plugin](../../plugins/grid/GridPlugin.cpp)
draws the grid with one Lattice overlay, and also uses settings, check-mark
items, buttons, submenus, a status-bar item and a service. It uses only the public plugin
API, so an outside plugin could replace it. SketchBillet's app tests click through it.
The built-in [axes plugin](../../plugins/axes/AxesPlugin.cpp) is a smaller
example: Lines and Labels overlays on the view cube (and at the origin, if the
student asks), three check-mark View items and their settings, with no Qt at all.

## Listen to events

Events tell every part of SketchBillet what just happened, so a change made in one place
updates every panel and view.

```cpp
ctx.listen<plugin::RebuildFinished>([&ctx](const plugin::RebuildFinished& e) {
    const auto* report = ctx.documents().lastRebuild(e.doc);
    // ... show which steps built ...
});
```

| Event | Sent when | Carries |
| --- | --- | --- |
| `DocumentOpened` | A design is made or opened | `doc` |
| `DocumentClosed` | A design is closed | `doc` |
| `ActiveDocumentChanged` | The student switches to another design | `doc` (nil if none is open) |
| `DocumentChanged` | A command runs, or a step is undone or redone | `doc`, `kind` (`Executed`, `Undone`, `Redone`), `label` |
| `RebuildFinished` | A design was rebuilt after a change | `doc`, `ok` (did every step build?) |
| `SelectionChanged` | The selection changes | `doc`, `features` (in picking order), `design` (the design itself is picked: Document settings), `elements` (picked edges), `components` (an assembly's picked components) |
| `PickModeChanged` | Clicking a body switches between picking bodies, edges, faces and things to measure | `mode` |
| `ExplodedViewShown` | An assembly is shown in an exploded view, or as it is again | `doc`, `view` (nil: as it is) |
| `sb::viewoptions::ViewOptionChanged` | A view option changes (sent by `sb.viewoptions`, desktop app) | `option` (its id) |
| `sb::grid::GridChanged` | The grid settings change (sent by `sb.grid`, desktop app) | `grid`: visible, spacing in mm, snap, style |
| `OverlaysChanged` | An overlay is added, changed or removed | `id` |
| `SettingChanged` | A plugin's setting changes | `plugin` (its id), `key` (the setting's name) |
| `ToolbarModeChanged` | A plugin switches the toolbar mode (see Toolbar modes, above) | `mode` (empty for the usual toolbar) |
| `ActionsChanged` | A plugin says its toolbar items' `enabled`, `checked` or words may have changed | nothing |

Things to know:

- **Events carry ids, never pointers.** Look things up with
  `ctx.documents().find(e.doc)`.
- **Events arrive in order, one at a time.** If a listener sends an event, it
  arrives after every listener has seen the current one.
- **Listeners only report.** To change a design, run a command.
- **A listener that throws doesn't break SketchBillet.** The other listeners still get
  the event, and the problem is recorded.
- `ctx.listen` keeps the listener until SketchBillet closes. For a listener you want to
  stop, keep the `Subscription` from `ctx.events().subscribe<E>(...)`; it
  disconnects when destroyed.

## Read and change open designs

`ctx.documents()` is the list of open designs.

```cpp
auto& docs = ctx.documents();
DocId id = docs.active();                        // the design the student is on
const model::Document* doc = docs.find(id);      // read it
docs.run(id, "feature.add_box", {{"size", kernel::Vec3{10, 10, 10}}});  // change it
docs.undo(id);
```

You can read a design directly, but you change it only with `run`, `execute`,
`undo` and `redo`. Each change sends `DocumentChanged`, rebuilds the design and
sends `RebuildFinished`.

**The rebuild may come later.** The app can rebuild in the background, so the
window stays live while a big design rebuilds. Then `run` returns before the
rebuild is done, and until `RebuildFinished` comes, `lastRebuild` is still the
one from before your change. So read the new shapes in a `RebuildFinished`
listener, not straight after `run`. To know whether a rebuild is under way:

```cpp
if (docs.rebuilding(id)) ctx.log("still rebuilding...");
```

`sketchbillet_cli` and the tests rebuild in place, before `run` returns.

**Editing a part in an assembly.** While the student edits one of an assembly's
inside parts (**Assemble > Edit part**), `active()` is that part, so a plugin
that works on "the design the student is on" works on the part, with nothing
more to do: `find`, `run`, `execute`, `undo` and `lastRebuild` all take the
part's id. Its changes are steps of the assembly (one undo history for the
file), and the events name the assembly. The rest is there if you need it:

```cpp
DocId file = docs.activeDesign();             // the open file: the assembly
DocId part = docs.editedPart(file);           // the part being edited, or nil
DocId inside = docs.assemblyOf(docs.active());  // the assembly a part is edited in
docs.editPart(file, componentId);             // start editing a component's part
docs.finishEditing(file);                     // Done: back to the assembly
```

Editing starts and stops with `ActiveDocumentChanged`. It also stops by itself
when the part goes (undo, say).

To ask about a body's size and mass, use the kernel the designs are built with
and the body's material:

```cpp
#include "sb/model/Material.h"

const auto* report = docs.lastRebuild(id);
const auto* shape = report ? report->shapeOf(stepId) : nullptr;
if (shape && docs.kernel()) {
    const auto& material = doc->materialOf(stepId);  // PLA unless one was picked
    const auto mass = model::bodyMass(*docs.kernel(), *shape, material);
    ctx.log("It weighs " + std::to_string(mass.grams) + " g");  // also volume, newtons, cost, center
}
```

The same kernel makes new shapes from a design's, which change no design: what
two components share, say. In an assembly, `model::checkOverlaps()` finds the
components that overlap, and `model::assemblyMass()` its mass and balance point,
as Check for Overlaps and Balance Point on the Assemble tab show them:

```cpp
#include "sb/model/Overlaps.h"

if (auto* kernel = docs.kernel()) {
    const auto check = model::checkOverlaps(*doc, *report, *kernel);
    for (const auto& issue : check.issues) ctx.log(issue.message);  // each pair that overlaps
}
```

## Add a panel (desktop app only)

A panel is a dockable window, like the feature tree. Panels are Qt widgets, so
they use `sb_ui`, the Qt side of the plugin API. Only the desktop app provides
it: ask for the `UiRegistry` service, and add panels only when it's there. In
`sketchbillet_cli` the same plugin still adds its commands and actions.

```cpp
#include "sb/ui/UiRegistry.h"

void registerNotes(sb::plugin::PluginContext& ctx) {
    auto* ui = ctx.service<sb::ui::UiRegistry>();
    if (!ui) return;  // not in the desktop app
    ui->addPanel({"sam.notes.panel",               // starts with your plugin id
                  QObject::tr("Notes"),            // the tab's title
                  sb::ui::PanelArea::Right,        // where it docks at first
                  [&ctx] { return new NotesPanel(ctx); }});
}
```

- SketchBillet calls the function when the main window opens and owns the widget it
  returns. The student can move the panel anywhere; SketchBillet remembers where.
- Docked panels on the same side share it as tabs, so the viewer keeps its room.
  `ui->showPanel(id)` opens yours and brings its tab to the front;
  `ui->hidePanel(id)` closes it again (the Sketch panel does this when the
  student finishes a sketch).
- Keep the panel up to date by listening to events (`ctx.events().subscribe`,
  keeping the `Subscription` as a member, so it disconnects when the panel
  closes).
- Change designs only through `ctx.documents()`, like everywhere else.
- **Lengths in the design's unit.** SketchBillet keeps lengths in mm, but each design
  shows them in its own unit (`design->lengthUnit()`: mm, cm, m, in or ft, from
  its Document settings). Show and take lengths in that unit with the helpers in
  `sb/core/Units.h`, and give commands mm:

  ```cpp
  const auto unit = design->lengthUnit();
  label->setText(QString::fromStdString(sb::lengthText(radius, unit)));  // "0.709 in"
  const double mm = sb::fromUnit(box->value(), unit);                   // what the student typed
  ```
- **Numbers that take formulas.** Use `sb::ui::FormulaBox` (`sb/ui/FormulaBox.h`)
  instead of a `QDoubleSpinBox` for a step's number, and the student can type a
  formula like `wall * 2` into it, as in Properties. It's a `QDoubleSpinBox`, so
  numbers work as usual; anything else that's typed goes to your handler, to set
  with a command. Tell the box which formula its number comes from, and it shows
  the *fx* mark and the formula while typing:

  ```cpp
  auto* box = new sb::ui::FormulaBox(this);
  box->setSuffix(" mm");
  box->setFormulaHandler([this, step](const QString& text) {
      const auto problems = ctx_.documents().run(
          ctx_.documents().active(), "feature.set_value",
          {{"feature", step}, {"setting", std::string("distance")}, {"formula", text.toStdString()}});
      if (!problems.empty()) ui_->showProblems(problems);
  });
  // When the design changes:
  box->setValue(sb::toUnit(*feature.number("distance"), unit));
  box->setFormula(QString::fromStdString(feature.formula("distance")));
  ```
- `ui->showProblems(problems)` shows what went wrong in the status bar.
- **Status-bar items.** `ui->addStatusItem` puts a small widget at the bottom
  right of the window, like SketchBillet's grid size. SketchBillet calls your function once when
  the window opens and owns the widget:

  ```cpp
  ui->addStatusItem({"sam.notes.count",  // starts with your plugin id
                     [&ctx] { return new NoteCountLabel(ctx); }});
  ```
- **More than one?** Set `allowMultiple` and **Panels** on the View tab gets
  **New** *your panel's title*. Each one is made by its own call to your function,
  so keep its state in the widget, not in the plugin. Copies aren't reopened when
  SketchBillet restarts.

  ```cpp
  sb::ui::PanelSpec spec{"sam.notes.panel", QObject::tr("Notes"), sb::ui::PanelArea::Right,
                         [&ctx] { return new NotesPanel(ctx); }};
  spec.allowMultiple = true;  // Panels > New notes
  ui->addPanel(std::move(spec));
  ```

- **Floating over the view.** Set `floatsOverView` and the panel floats over the
  3D view, see-through, like the feature tree and Properties (and like the
  browser in Fusion): `PanelArea::Left` panels at its top left, `Right` ones at
  its top right under the view cube, one under the other in the order they were
  added. The student can fold it up, resize it, or dock it as an
  ordinary panel, and SketchBillet remembers which. While it floats it's as tall as your
  widget's `sizeHint()`, so give it one that fits its content, and call
  `updateGeometry()` when that changes:

  ```cpp
  sb::ui::PanelSpec spec{"sam.notes.panel", QObject::tr("Notes"), sb::ui::PanelArea::Left,
                         [&ctx] { return new NotesPanel(ctx); }};
  spec.floatsOverView = true;  // Panels > Notes over the view docks it
  ui->addPanel(std::move(spec));
  ```

- **A button on the View tab.** Give the panel a picture and it gets a button
  in the **Panels** group of the View tab, which opens and closes it, highlighted
  while it's open. Without one, the panel is only in that group's dropdown. The
  picture is SVG text, built in with `sb_embed_files()` as for toolbar icons:

  ```cpp
  spec.icon = std::string(sam::icons::notes::notes_svg);  // Panels > Notes is a button too
  ```

- **Icons on your own buttons.** `ui->icon(svg)` turns an SVG picture into an
  icon drawn like SketchBillet's toolbar icons (`currentColor` becomes the theme's text
  color). Build the SVG in with `sb_embed_files()`, as for toolbar icons:

  ```cpp
  button->setIcon(ui->icon(sam::icons::notes::pin_svg));
  ```

- **Asking for a file.** `ui->askOpenFile(title, filter)` opens the computer's
  own file window and gives back the file the student picked, or an empty
  string if they cancelled. (SketchBillet's tests answer it themselves, so a plugin that
  asks for files can still be tested.) The sketcher's **Import spline** uses it:

  ```cpp
  const QString file = ui->askOpenFile(QObject::tr("Import notes"), QObject::tr("Text files (*.txt)"));
  if (file.isEmpty()) return;  // cancelled
  ```

  To save one, `ui->askSaveFile(title, filter, suggested)` asks for a new file
  instead, starting with the name you suggest. The window warns before
  replacing a file, and a name typed with no ending gets the filter's first
  one. The Parts List's **Save as CSV** uses it:

  ```cpp
  const QString file = ui->askSaveFile(QObject::tr("Save notes"), QObject::tr("Text files (*.txt)"),
                                       QStringLiteral("notes.txt"));
  if (file.isEmpty()) return;  // cancelled
  ```

- `PanelArea::Center` puts the panel in the middle of the window. The first
  Center panel (SketchBillet's viewer) fills it; later ones become tabs next to it.
- In CMake, link `sb::ui` as well: `DEPS sb::model sb::ui`.

**Worked examples:** the built-in [feature tree](../../plugins/featuretree/FeatureTreePlugin.cpp),
[Properties](../../plugins/properties/PropertiesPlugin.cpp) and
[viewer](../../plugins/viewer/ViewerPlugin.cpp) panels are plugins written exactly
this way. SketchBillet's app tests click through them.

## Share something with other plugins

A plugin can offer a service other plugins use, and send events of its own. The
whole story, with two working plugins, is on
[Share something with other plugins](sharing.md). In short:

```cpp
ctx.provide<example::ruler::IRuler>(ruler);           // offer it, while registering
ctx.onStart([&ctx] {                                  // after every plugin registered
    if (auto* r = ctx.service<example::ruler::IRuler>()) { /* use it */ }
    ctx.publish(MyEvent{});                           // MyEvent::kType starts with your id
});
```

List the plugins you use in `uses` (or `requires`) in `plugin.json`, or SketchBillet
warns you.

## Log, or refuse to start

```cpp
ctx.log("Found 3 printers.");               // shown in the Plugin manager and sketchbillet_cli plugins
ctx.fail("This plugin needs a 3D printer connected. Connect one and restart SketchBillet.");
```

Call `fail` from the register function (or an `onStart` function) when your plugin can't work. When the
register function returns, SketchBillet removes the plugin's commands and listeners and
shows your message, so write it for a student and say how to fix it. Throwing an
exception has the same effect, but your message is better.

## Coming later

These are planned and will be added to this guide as they're built:

| Extension point | What you'll add | When |
| --- | --- | --- |
| Ribbon tabs | Grouping actions into tabs | Later |
| Viewer tools | A way to use the mouse in the 3D view, with a live preview | With the sketcher, Phase 1 |
| Feature types | A new kind of step that saves, loads and rebuilds | Phase 2 |
| File formats | Importers and exporters | Phase 2 |
| Assistant tools, lesson checks | Things the AI assistant and lessons can use | Phase 3 |
| Python plugins | All of the above, without a compiler | Later |
