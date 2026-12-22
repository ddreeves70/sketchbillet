# The desktop app

`sketchbillet` is SketchBillet's desktop app. You build a part by adding steps from the
toolbar, see it in 3D as it grows, see every step in the feature tree, and change any
step's numbers in Properties. Everything you do can be undone.

![The SketchBillet window with the desk organizer open](images/app-main.png)

| # | Part | What it's for |
| --- | --- | --- |
| 1 | **Top row** | **File** (new, open, open a sample, save, close, import, export, check for printing, quit), then New, Open, Save, Undo and Redo, always there. **Search tools** and **Help** are at the right |
| 2 | **Tabs** | **Model** (making the part), **Inspect** (measuring, parameters, checking for printing) and **View** (the grid, the axes, panels and layouts). While you edit a sketch, the **Sketch** tab takes the Model tab's place, and in an [assembly](assemblies.md) the **Assemble** tab does. While a [drawing sheet](drawings.md) shows (the **Drawing** tab next to the viewer), the **Drawing** tab does |
| 3 | **Panels** | Each tab's tools, in panels, with each panel's name underneath: **Create**, **Modify**, **Combine** and so on. The most-used tools are buttons, each with a picture and its name. Click a panel's name for everything in it. See [The toolbar](#the-toolbar) |
| 4 | **Feature tree** | Every step of the design, in the order SketchBillet builds them, with how each one built. It floats over the viewer, see-through, and starts with the design's **Document settings** |
| 5 | **Viewer** | Your part in 3D, on the grid. Turn it with the mouse, the view cube or the **view bar** at its bottom, and click a body to pick it |
| 6 | **Properties** | The selected step's name and numbers. Change them here. It floats over the viewer's top right, under the view cube |
| 7 | **Status bar** | Messages, and what went wrong when something does |
| 8 | **Grid status** | The grid's spacing and style, and whether snapping is on |
| 9 | **Timeline** | The steps in order, left to right, and the blue rollback marker. Drag the marker to go back in time, or drag a step to change the order. See [The timeline](#the-timeline) |
| 10 | **Design tabs** | A tab for each open design, under the toolbar. Click one to show that design. See [Several designs at once](#several-designs-at-once) |

## The toolbar

The toolbar works like Fusion's: **tabs** across the top, and each tab's tools
in **panels**.

![The toolbar: File and the quick buttons, the Model, Inspect and View tabs, and the Model tab's panels](images/app-toolbar.png)

- **Buttons** are the tools you'll use most, like **Box**, **Extrude** and
  **Fillet**. A button is grey when it can't be used yet: **Cut** needs two
  bodies picked first, and its tip says so.
- **A panel's name** opens a dropdown of everything in the panel, buttons
  included. Tools you'll use less, like **Cylinder** and **Hole from two edges**,
  are only there.
- **Pin the tools you use.** Right-click a tool in a panel's dropdown and pick
  **Pin** to make it a button on the panel, like **Cylinder** on **Create**.
  Right-click a button and pick **Unpin** to take it off (it stays in the
  dropdown). SketchBillet remembers your pins; **Layout > Reset toolbar buttons**
  on the View tab puts every panel back as it started.
- **Search tools.** Press **S** (or click the box at the top right) and type part
  of a tool's name, or what it does: "cyl" finds **Cylinder**, and "bevel" finds
  **Chamfer**. Press **Enter** to run the first one, or click one in the list.
  Tools that can't be used yet are listed greyed out. **Esc** goes back to the
  view.
- **Keyboard shortcuts** work whichever tab is showing, like Ctrl+Shift+B for a box.

In these guides, **Create > Box** means the **Box** tool in the **Create**
panel: click its button, or click **Create** under the panel and pick **Box**.
The guides name the tab too when it isn't the Model tab, like **Grid > Snap to
grid** on the View tab.

| Tab | Panels |
| --- | --- |
| **Model** | **Sketch** (new sketch, edit sketch, planes), **Create** (box, extrude, revolve, sweep, loft, rib, hole, cylinder), **Modify** (move, shell, draft, thread, fillet, chamfer, linked copy, change edges), **Combine** (union, cut, intersect), **Pattern** (row, around, mirror), **Inspect** (measure), **Select** (pick edges), **Insert** (import), **Make** (export, check for printing), **Steps** (copy, paste, duplicate, turn off and on, folders, delete) |
| **Assemble** | **Insert** (insert part, insert copy, new part, add another), **Component** (ground, delete), **Edit** (edit part, open part), **Joints** (joint, reset joints), **Parts** (update linked parts, find linked file, make part inside, save part as file), **Explode** (explode, add step), **Inspect** (measure, check for overlaps, balance point, press fit). It shows instead of the Model tab while an [assembly](assemblies.md) is open |
| **Sketch** | **Draw** (line, rectangle, circle, arc, spline, point), **Edit** (select, trim, round corner, delete), **Constrain** (coincident, horizontal, vertical, equal and the rest), **Dimension**, and the green **Finish sketch** at the right. It only shows while you edit a sketch |
| **Inspect** | **Measure** (measure, check for printing), **Design** (parameters) |
| **View** | **Display** (view options), **Grid** (show, snap, style, spacing), **Axes** (show the axes and their letters), **Panels** (open and close panels, a new viewer), **Layout** (save a layout, reset it, saved layouts) |

## Starting it

If you [installed SketchBillet](install.md), start it like any other program: from the
Start menu on Windows, Applications on macOS, or the AppImage on Linux.

If you built SketchBillet yourself, the app is in your build folder:

| System | Path |
| --- | --- |
| Windows | `build\win\apps\sketchbillet\sketchbillet.exe` |
| macOS | `build/dev/apps/sketchbillet/sketchbillet.app` |
| Linux | `build/dev/apps/sketchbillet/sketchbillet` |

It starts with an empty design called Untitled. To open a design straight away,
give its file: `sketchbillet tag.sb`. Give several files, or open several at once
from your file manager, and each one gets its own tab.

## Make a part

The same keychain tag as [Tutorial 1](../tutorials/01-keychain-tag.md), with the
mouse:

1. **Create > Box.** SketchBillet adds `Box1`, a 20 mm cube, and selects it.
2. In **Properties**, set the size to x 60, y 30, z 4, and change the name to
   `Plate`. Each change rebuilds the design, and the viewer shows the new plate.
3. **Create > Cylinder.** In Properties, set radius 2.5, height 6, base
   x 9, y 15, z -1, and name it `Hole`.
4. In the feature tree, click **Plate**, then hold Ctrl (⌘ on a Mac) and click
   **Hole**. The order matters: first the body to keep, then the cutting tool.
5. **Combine > Cut.** SketchBillet adds `Cut1`: the plate with the hole cut out.
6. **File > Save**, and pick a name.

To see how bigger parts are made, open a sample: **File > Open Sample** has the
twenty [reference parts](reference-parts.md), from brackets to knobs. A sample
opens as a new design: click its steps in the feature tree to see how it was
built, change its numbers in Properties, and **File > Save** it as your own.

![The L bracket sample open in the desktop app, with its steps in the feature tree](images/app-sample.png)

## The 3D viewer

The viewer in the middle of the window shows your finished bodies, sitting on the
grid. Steps used up by a later step (like the Hole that a Cut cut out) aren't
drawn, unless you pick them.

**Moving around** with the mouse:

| To | Do this |
| --- | --- |
| Orbit (turn around the part) | Drag with the left button |
| Pan (slide sideways) | Drag with the right or middle button, or Shift and the left button |
| Zoom | Roll the wheel; it zooms towards the mouse |
| Look from a side | Click a face of the **view cube** (top right). Click one of its edges or corners to look from in between |
| See everything | **Fit all** on the view bar |

Z always stays pointing up while you orbit, so the floor stays the floor.

**The view bar** floats at the bottom middle of the viewer:

![The view bar: Orbit, Pan, Zoom, Fit all, Views, Display, Grid and Panes](images/app-viewbar.png)

| Button | What it does |
| --- | --- |
| **Orbit** | Dragging with the left button turns the camera around the part. This is how it starts |
| **Pan** | Dragging with the left button slides the camera sideways instead. Handy on a laptop's touchpad |
| **Zoom** | Dragging with the left button zooms instead: drag right to move closer, left to move away |
| **Fit all** | Zooms so every body fits, in every pane |
| **Views** | Look from the Front, Top, Right, at an angle (Iso), Back, Left or Bottom |
| **Display** | How bodies are drawn (**Shaded with edges**, **Shaded** or **Wireframe**), and which [axes](#the-axes) and labels show |
| **Grid** | Show or hide the grid, its style and spacing, snapping to it, and **All view options...** |
| **Panes** | Split the viewer into 1, 2 or 4 panes |

Orbit, Pan and Zoom change only the left button: the right and middle buttons
always pan, and the wheel always zooms. A click still picks, whichever one is on.
SketchBillet remembers the display style next time it starts.

**Wireframe** draws just the edges, so you can see inside the part, like where
the pen hole of the desk organizer ends:

![The desk organizer drawn as a wireframe](images/app-wireframe.png)

**Dragging.** A picked body shows three arrows and a square: drag one to slide
the body along x, y or z, or across the ground. See
[Dragging a body](moving.md#dragging-a-body).

**Picking.** Click a body to pick its step: it turns orange, and the feature tree
and Properties show the same step. Ctrl-click (⌘-click) or Shift-click picks more
than one, or un-picks one. Clicking empty space un-picks everything. Picking works
both ways: rows you pick in the feature tree turn orange in the viewer too. A
picked step that a later step used up is drawn in orange so you can see where it
is, like the cutting tool of a Cut.

**Standard views.** **Views** on the view bar turns the camera to look from the
Front, Top, Right, Iso, Back, Left or Bottom, and zooms to fit. Front looks from -y towards +y, Top looks down, and Iso looks
from the front, right and above at once.

**Panes.** **Panes** on the view bar splits the viewer into one pane, two side by
side, two stacked, or four. Each pane has its own camera. Four panes are set out
like a drawing: Top above Front, Right beside Front, and Iso in the corner. The
pane you clicked last has a blue frame, and **Views** turns that pane; **Fit
all** fits every pane.

![Four panes: Top, Iso, Front and Right](images/app-viewer-panes.png)

**More viewers.** **Panels > New viewer** opens another viewer next to the first,
with its own panes and cameras, for example to keep a close-up and the whole part
on screen at once. Drag its tab to move it, even onto another monitor. Extra
viewers close with their tab's x, and aren't reopened next time.

**No 3D graphics?** The viewer needs OpenGL 2.1 or newer, which almost every
computer has. If it can't start, the viewer says why and how to fix it (usually:
update the graphics driver), and shows the grid from above with a list of your
finished bodies instead:

![The viewer with 3D graphics turned off](images/app-viewer-flat.png)

If the 3D view crashes or draws garbage on your computer, you can turn it off:
set the environment variable `SB_NO_3D` to `1` before starting SketchBillet (on Windows:
`set SB_NO_3D=1`, then `sketchbillet`).

## Panels over the viewer

The feature tree, Properties, the Parameters panel, the Sketch panel, Measure and View
options float over the viewer, like the browser and dialogs in other CAD programs, so your part gets the
whole window. They're see-through, and only as tall as what's in them, so they
cover as little of your part as they can. The feature tree is at the top left,
with Parameters under it when it's open;
Properties is at the top right, under the view cube, with the Sketch panel
(while you edit a sketch), Measure (while you measure) and View options under it.

- **Fold one up** with the arrow on its title bar, so only the title shows.
  Click the arrow again to open it.
- **Make it bigger or smaller** by dragging its inner side edge or its bottom
  edge.
- **Dock it** beside the viewer as an ordinary panel with the button at the right
  of its title bar (or untick **Panels > *panel* over the view** on the View
  tab). Tick it again to float it over the viewer once more.
- **Close a docked one** with the X on its tab. **Panels > *panel*** opens it
  again where it starts: floating over the viewer. Dock it again with its dock
  button if you want it beside the viewer.
- **Panels > *panel*** hides it and shows it again.

SketchBillet remembers all of this next time it starts.

## The feature tree

At the top are the design's name and **Document settings**. Click
**Document settings** to see the design's own settings in Properties; see
[Document settings and units](#document-settings-and-units).

Under them, each row is one step: its name, its kind, and its status.

| Status | Meaning |
| --- | --- |
| `ok` | It built |
| `failed` | It couldn't be built. Rest the mouse on it, or look in Properties, to see why |
| `blocked` | It uses a step that failed |
| `off` | It's turned off |
| `rolled back` | It's after the [rollback marker](timeline.md), so it isn't built. Roll forward to build it |

- **Pick** a step by clicking it. Ctrl-click (⌘-click) picks more than one; SketchBillet
  remembers the order you picked them in.
- **Rename** a step by double-clicking its name, or pressing F2.
- **Delete** a step with the Delete key, or right-click > Delete step. A step that
  another step uses can't be deleted until that step is.

- **Turn off** steps with Steps > Turn off, or right-click > Turn off. A step
  that's off isn't built, but it isn't deleted: its numbers are kept, and Edit >
  Turn on (or right-click > Turn on) brings it back. Every picked step changes
  at once, as one Undo. A step that uses a step that's off shows `blocked`.
- **Keep a body for reference** with Steps > Use for reference, or right-click >
  Use for reference: it's drawn see-through, to sketch on or design around, and
  has no mass. Steps > Make a body changes it back. See
  [Reference bodies](designs-and-steps.md#reference-bodies).
- **Put steps in a folder** with Steps > New folder. See [Folders](#folders).
- **Duplicate** a step with Steps > Duplicate step (Ctrl+D). See
  [Copying steps](#copying-steps).

Picking two steps turns on **Combine**: union, cut or intersect. For a cut, pick
the body to keep first.

![Plate and Hole picked: Union, Cut and Intersect are on](images/app-combine.png)

## The timeline

The bar along the bottom of the window shows the steps in order, as their toolbar
pictures, with the blue **rollback marker** after the last one. Click a step to
pick it, drag a step to change the order, and drag the marker (or use the buttons
at the left) to roll back: the steps after it are faded, and aren't built.

![The timeline bar: four buttons, then each step, then the blue marker](images/app-timeline-bar.png)

See [The timeline](timeline.md).

## Document settings and units

**Document settings**, at the top of the feature tree, shows the design's own
settings in Properties: its name, how many steps it has, and its **units**.

**Lengths** picks the unit for every length you see and type in this design:
millimeters (the usual one for 3D printing), centimeters, meters, inches or feet.
Changing it doesn't change anything's size, only how the numbers are written: a
box 25.4 mm wide shows as 1 in. After that, Properties, the Sketch panel and the
labels on a sketch all use the new unit, and volumes are in it cubed (in³).
Type `1` in a box in inches and it means 1 inch. Angles are always in degrees.

![The desk organizer's pen hole in a design shown in inches: its radius is 0.709 in (18 mm)](images/app-units.png)

The unit is saved with the design, so it opens in inches next time, and on a
classmate's computer too. Changing it is one undo step, like any other change.
The grid's spacing is a View option, not part of the design: it stays in mm.

## Parameters

**Design > Parameters** opens the Parameters panel, floating over the view under
the feature tree: the design's named values,
like `wall = 3 mm`, that sketch dimensions and steps can use in formulas. Type
in it to add, change, rename or delete them. See
[Parameters](parameters.md#in-the-desktop-app).

To use one, type a formula like `wall * 2` into a number's box in Properties or
the Sketch panel, instead of a number. A box whose number follows a formula has
a small blue ***fx*** in front. See
[Typing formulas in the app](parameters.md#typing-formulas-in-the-app).

## Importing

**File > Import...** (Ctrl+I) adds a part made in another program, from a STEP,
STL or 3MF file, as an **Import** step. Properties shows the file it came from,
**Reload from file** reads it again after it changes, and for an STL file,
**File unit** says what unit its numbers are in. See
[Importing parts](importing.md).

## Measuring

**Inspect > Measure** (Ctrl+Shift+I) measures your
part. Click a face, edge or point in the view to see its size, then another to
see the distance between them; a line shows where the distance is measured. Click
**Done** to go back to picking bodies. See [Measuring](measuring.md).

## Properties

Properties shows the picked step's name and numbers. Lengths are in the design's
unit, mm unless you picked another one in
[Document settings](#document-settings-and-units).

![Properties for a cylinder](images/app-properties.png)

- Type a number and press Enter, or click elsewhere: the step changes and the
  design rebuilds. Undo puts it back.
- Holding an arrow key or rolling the mouse wheel changes a number in small
  steps. Quick changes to the same number undo as one step.
- **Base** and **Corner** are positions: x goes right, y goes back, z goes up
  (see [Shapes](shapes.md)).
- **Axis** is the direction a cylinder points: 0, 0, 1 is straight up.
- **Material** picks what the step's body is made of. Under it, Properties shows
  the body's volume, mass, weight and material cost. See [Materials](materials.md).

When a step doesn't build, Properties says why in red, and how to fix it:

![A cylinder with no axis direction: failed, with the reason](images/app-failed.png)

## The grid

The grid is a pattern of dots or lines on the ground (the x-y plane) that helps
you judge sizes and line things up. It starts **on**, every **10 mm**, drawn as
**lines**, with **snapping off**. Change it with the **Grid** panel on the **View**
tab: **Show grid** and **Snap to grid** are buttons, and **Grid** under the panel
has the rest.

| Tool | Keys | What it does |
| --- | --- | --- |
| Grid > Show grid | Ctrl+G | Shows or hides the grid |
| Grid > Snap to grid | Ctrl+Shift+G | Points you pick with the mouse jump to the nearest grid crossing |
| Grid > Grid style > Lines or Dots | | Lines look like graph paper; dots are lighter and keep your part easy to see |
| Grid > Grid spacing | | 1, 2, 5, 10, 20 or 50 mm, or **Other...** for any size from 0.01 mm to 1000 mm |

| Lines, 10 mm (the start) | Dots, 5 mm |
| --- | --- |
| ![The grid as lines, 10 mm apart](images/app-grid-lines.png) | ![The grid as dots, 5 mm apart](images/app-grid-dots.png) |

The status bar (8 in the picture at the top) always shows the
grid's settings, like "Grid 10 mm, lines, snap off". SketchBillet remembers your grid
settings for next time, and they're also in the [View options](#view-options)
panel, where Grid spacing takes any size.

- **How far the grid reaches:** 50 lines each way from the origin (500 mm with
  10 mm spacing), but at least 100 mm and never more than 100 lines, so a fine
  grid stays quick to draw.
- **Snapping** matters once you place things with the mouse, in sketches (coming
  soon). Numbers you type in Properties are never snapped.
- **The grid is a plugin,** `sb.grid`, built into SketchBillet. That's why it isn't in
  `sketchbillet_cli`: there's nothing to draw it on there.

## The axes

The coloured lines on the view cube are the **axes**: red **X**, green **Y** and
blue **Z**. They show which way is which, so you can tell a box's width (x) from
its depth (y) and height (z). They start at the cube's corner nearest x, y and z
all being smallest, and run along its edges, turning with the cube as you turn
the view.

![The view cube with its axes: red X, green Y (hidden behind the cube from this side) and blue Z](images/app-cube-axes.png)

From this side, Y points away from you, so the cube hides it, just like the back
edge of a real box. Turn the view (try the cube's **Top** face) and it shows.

| Menu item | What it does | Starts |
| --- | --- | --- |
| Axes > Show axes | Shows or hides the axes on the view cube (and their letters) | on |
| Axes > Show axis labels | Shows or hides just the letters X, Y and Z | on |
| Axes > Show axes at the origin | Also draws the axes at the origin (0, 0, 0), 25 mm long, in your design. Handy when you sketch around the origin | off |

SketchBillet remembers all three for next time, and they're also in the
[View options](#view-options) panel. The letters always face you and stay the
same size as you zoom. The axes are a plugin too, `sb.axes`, built into SketchBillet.

## View options

Everything the viewer can show, the grid and the axes so far, is also in one
place: **Display > View options...** opens the **View options** panel. It lists every
option, grouped, and changing one there is the same as using the View tab: its
check marks and buttons follow, and SketchBillet remembers it.

![The View options panel](images/app-view-options.png)

- The panel starts closed. Close it again with its **x**, or open and close it from
  **Panels** on the View tab. Like any panel, you can dock it anywhere.
- **Grid spacing** takes any size from 0.01 mm to 1000 mm, not just the listed
  sizes. Type it and press Enter.

### One pane only

Usually a view option changes **every pane** of every viewer. Sometimes you want
one pane to be different: a fine 2 mm grid in the 3D pane only, say, or no axis
letters in the top view.

- **Right-click in a pane** (click without dragging; a drag pans) for its **This
  pane only** menu: the same options, with that pane's check marks. Changing one
  there changes that pane alone.
- Or, in the **View options** panel, pick the pane in **Show options for**. A value
  the pane has of its own is in **bold**, with a round-arrow button that puts it
  back to the all-panes value.
- A pane with its own options shows a yellow **Own view options** strip at its top.
  **Same as all panes** puts every option in that pane back.

![Four panes: the top right one has its own finer grid and no axis letters](images/app-pane-options.png)

Things to know:

- **A change for all panes wins.** Changing an option from the View tab, or with
  **All panes** in the panel, applies to every pane, including one that had its
  own value for that option.
- **New panes start like all the others.** Switching from 1 to 4 panes gives the
  new panes the all-panes options. Going back to fewer panes forgets the own
  options of the panes that close.
- SketchBillet remembers each pane's own options for next time.
- The status bar's grid text shows the grid of the pane you clicked last.

## Folders

A folder holds steps that are next to each other in the feature tree, so a long
tree is easier to read. Folders only keep the tree tidy: they never change what's
built.

![The Tag parts folder is picked, so Plate and Hole are picked too; the Spare folder's steps are all off](images/app-folders.png)

- **Make one:** pick the steps (Ctrl-click or Shift-click), then Steps > New folder,
  or right-click > New folder. It's called `Folder1`, `Folder2`, ...
- **Rename it:** double-click its name, or press F2.
- **Open and close it** with the arrow next to its name.
- **Pick the folder** to pick all its steps. Then Steps > Turn off turns them all off.
- **Right-click a folder** for Rename folder, Turn off (or Turn on), and Remove
  folder. Removing a folder keeps its steps.

The **Status** of a folder is a problem inside it (`failed` or `blocked`), or
`off` if all its steps are off.

Example: in the keychain tag, pick `Plate` and `Hole`, then Steps > New folder, and
rename it `Tag parts`. `Tag` stays outside, under the folder.

Tips:

- Only steps with no other steps between them can share a folder, and a step can
  be in only one folder.
- New steps go at the end of the tree, outside any folder.
- Deleting all of a folder's steps removes the folder too. Undo brings both back.

## Copying steps

Copying makes new steps with the same sizes and positions as the ones you picked.
Copying a step also copies every step it uses, so a copied cut still has its
hole: copying `Tag` (which cuts `Hole` out of `Plate`) gives `Plate1`, `Hole1`
and `Tag1`. The copies are separate: changing one never changes the other.

- **Steps > Duplicate step** (Ctrl+D) copies the picked step into the same design,
  at the end of the feature tree.
- **Steps > Copy steps** (Ctrl+C) copies the picked steps. **Steps > Paste steps** (Ctrl+V) adds
  them to the end of the design that's open, which can be a different design, or
  the same one. Paste works as often as you like, and every paste is one Undo.
- A copied name that's taken gets the next free number: `Plate` becomes `Plate1`.
- Materials of your own come along. If the design you paste into already has a
  material with the same name, the steps use that one.

Example: make a 20 mm box, pick it, press Ctrl+C, then File > New and Ctrl+V. The
new design has `Box1`, 20 mm on each side.

Tips:

- The copies sit exactly on top of the originals, so the viewer looks the same.
  Pick a copy and use Modify > Move to put it somewhere else (see
  [Moving bodies](moving.md)).
- What you copy is plain text, so you can paste it into a message or a file and
  paste it back into SketchBillet later.

## While a design rebuilds

After each change SketchBillet rebuilds the design: it works out every step
that changed again, and the steps after them. A small design takes a moment. A
big one, like a plate with 200 holes, can take 10 s or more, so SketchBillet
does it in the background and the window keeps working:

- After 0.3 s the status bar shows **Rebuilding...** with a moving bar. It goes
  away when the new shape is ready.
- You can keep turning the view, picking steps and making changes. A new
  change stops the rebuild and starts again from your change.
- Properties shows "working it out..." for a new step until it's built.
- Exporting, checking for printing and importing wait for the rebuild to
  finish, so the file has your latest change.

Tip: if rebuilding takes too long, see
[A big design is slow](troubleshooting.md#a-big-design-is-slow).

## Undo and redo

**Undo** (Ctrl+Z, or the curved arrow in the top row) takes back the last change,
whatever made it: a tool, a renamed step, or a number typed in Properties. Its tip
says what it will undo, like "Undo Add Box1". **Redo** (Ctrl+Y or Ctrl+Shift+Z) puts it
back.

Each open design has its own undo history: Undo takes back the last change to
the design that's showing. Opening a design starts a fresh history.

## Saving

| Menu item | Keys | What it does |
| --- | --- | --- |
| File > New | Ctrl+N | Starts an empty design |
| File > Open... | Ctrl+O | Opens a `.sb` design |
| File > Save | Ctrl+S | Saves to the design's file (asks for a name the first time) |
| File > Save as... | Ctrl+Shift+S | Saves under a new name |
| File > Close | Ctrl+W | Closes the design that's showing |
| File > Export... | Ctrl+E | Writes the part as STL or 3MF (for 3D printing) or STEP (for other CAD programs); an assembly as 3MF or STEP |
| Model > Make > Make parts | | Turns the part's bodies into a new assembly, one part for each, each where it was (see [Making parts from bodies](assemblies.md#making-parts-from-bodies)) |
| File > Check for Printing... | Ctrl+Shift+P | Checks the part is closed all round and has no wall too thin to print (see [Getting ready to print](printing.md)) |

A `*` after the name in the title bar, and on the design's tab, means there are
unsaved changes. SketchBillet asks before closing a design with unsaved changes,
and when you quit, it asks about each one.

## Several designs at once

You can have several designs open at once, each in its own tab under the
toolbar, just above the viewer, like tabs in a web browser. That's handy for copying steps from one part to
another, or for keeping an old version open while you make a new one.

![Two designs open, the tag and the desk organizer, each in its own tab under the toolbar. The organizer's tab is picked, so it shows.](images/app-design-tabs.png)

- **File > New**, **File > Open** and **File > Open Sample** each open a new
  tab. The empty Untitled design SketchBillet starts with is the exception: if
  you haven't added anything to it, the design you open takes its place.
- **Click a tab** to show that design. The feature tree, Properties, the
  timeline and the viewer all show the design whose tab is picked, and **Undo**
  works on it.
- **Ctrl+Tab** shows the next design, and **Ctrl+Shift+Tab** the one before.
- **Each design keeps its own view:** turn one design to look at it from the
  front, switch to another and back, and it's still facing you from the front.
- **The x on a tab**, or **File > Close** (Ctrl+W), closes that design. If it has
  unsaved changes, SketchBillet shows it and asks whether to save it first.
  Closing the last design leaves a new empty one, so you can start again.
- **Drag a tab** to change the order. Hold the mouse over a tab to see where its
  file is saved.
- A tab shows the design's file name, without `.sb`, once it's saved. Before
  that, new designs are called Untitled, Untitled 2 and so on.
- Opening a design that's open already just shows its tab.
- While you edit a part in an [assembly](assemblies.md#changing-a-part), a bar
  under the tabs says so, with **Done** to go back to the assembly. The tab
  is still the assembly's: saving saves the assembly, part and all.

**Tip:** to copy steps from one design to another, pick them in the feature tree,
press Ctrl+C, click the other design's tab and press Ctrl+V. See
[Copying steps](#copying-steps).

## Exporting

**File > Export...** writes your part to a file another program can use: an
`.stl` or `.3mf` file for your 3D printer's slicer, or a `.step` file for other
CAD programs. A `.3mf` file also carries the part's name, material and color.
Pick the type in the box under the file name, or just end the name with `.stl`,
`.3mf` or `.step`. The status bar says what was written, like "Exported Tag to
tag.stl".

Export writes one body:

- If you picked one step in the feature tree, that step's shape is exported
  (even one a later step used up, like the Hole of a Cut).
- Otherwise, the design's one finished body.
- If the design has two or more finished bodies and none is picked, SketchBillet says so:
  pick the one you want in the feature tree, or join them with
  [Combine > Union](combining.md#union).

An **assembly** exports as `.3mf` (put together, each component where it is)
or `.step` (an assembly of its parts, for other CAD programs), and starts as
`.3mf`. It can't be an `.stl`, which holds only one shape. To print each part
as many times as it's used, use **Export to print** in the
[Parts List](assemblies.md#parts-list) instead.

An exported file holds only the shape, so keep your `.sb` file too: it's the
one you can change later. More about the formats is on the
[Files](files.md#exporting) page.

## Panels and layouts

Every panel can be moved:

- **Drag** a panel's tab to dock it on another side, or onto another panel to
  share its space as a tab.
- **Drag it out** of the window to make it a window of its own, for example on a
  second monitor.
- **Panels** on the View tab has a button for the feature tree, Properties,
  Parameters and the timeline: click one to close that panel, and again to open
  it. The buttons stay highlighted while their panel is open. Click **Panels** at
  the bottom for every panel, ticked when it's open.
- The feature tree, Properties, the Sketch panel and View options float over the
  viewer until you dock them; see [Panels over the viewer](#panels-over-the-viewer).

SketchBillet remembers where your panels were and puts them back next time. If a panel
was on a monitor that's no longer plugged in, it comes back onto your main screen.

**Layout** keeps named layouts:

- **Save layout** (a button, or **Save layout as...** in the dropdown) saves the
  current arrangement under a name.
- Pick a saved name to switch to it.
- **Reset layout** (a button too) puts every panel back where it started, open
  or closed, with the floating panels over the viewer again.
- **Reset toolbar buttons** takes away your [pins](#the-toolbar), so each panel
  has the buttons it started with.

## Plugins in the app

The viewer, the feature tree, Properties, and the Create and Combine panels all
come from plugins that ship with SketchBillet. Plugins you add (see [Plugins](plugins.md)) can add
tabs, tools and panels too. Put plugin folders in a `plugins` folder next to
`sketchbillet`, or in SketchBillet's folder in your user data:

| System | Folder |
| --- | --- |
| Windows | `%APPDATA%\SketchBillet\SketchBillet\plugins` |
| macOS | `~/Library/Application Support/SketchBillet/SketchBillet/plugins` |
| Linux | `~/.local/share/SketchBillet/SketchBillet/plugins` |
