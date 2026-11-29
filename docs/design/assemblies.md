# Assemblies

> **Draft, for review.** Phase 4's first item (see the [roadmap](roadmap.md)).
> Building it, step 1 (several designs open at once) is built (Nov 19, 2026),
> step 2 (assembly documents, from the command line) is built (Nov 20, 2026),
> step 3 (linked parts, from the command line) is built (Nov 20, 2026), and
> step 4 (assemblies in the app) is built (Nov 23, 2026), and step 5's joints
> are built from the command line (Nov 23, 2026); steps 5 to 10 followed, to
> the two tutorials, and the reference assemblies (see [Tested by](#tested-by))
> followed (Nov 28, 2026). Two choices were made on Nov 13, 2026: an
> assembly's parts can live **inside** the assembly file or be **linked** to
> other files, from the start; and parts move along **chains** of joints first,
> with loops (like a four-bar linkage) later. Changes to `sb_model`, naming and
> the file format need a line-by-line human review, as always.

Students rarely make one part. A toy car is a body, four wheels and two axles. A
project box has a lid on a hinge, and a phone stand has a phone resting on it.
An **assembly** puts parts together: where each one sits, how it can move
against the others, whether any of them overlap, and how many of each to print.

This page covers what the student gets, in the order it gets built:

| Part | What the student gets | Status |
| --- | --- | --- |
| 1. Where parts live | Parts made inside the assembly, or linked to their own `.sb` files | Built, from the command line |
| 2. Components | Parts placed in the assembly, the same part more than once, one part fixed in place | Built, from the command line |
| 3. Joints | Rigid, hinge (revolute) and slider joints that place parts and say how they move | Built, from the command line |
| 4. Placing parts along chains | Exact, instant placement from joint to joint, smooth enough to drag | Built |
| 5. In the app | The assembly tree, inserting parts, joining, dragging, editing a part | Built |
| 6. Checks | Parts that overlap, the whole assembly's mass and balance point, measuring between parts | Built |
| 7. Exploded views | Parts pulled apart to show how they fit, for pictures and drawings | Built (drawing views come with [drawings](drawings.md#7-assembly-drawings)) |
| 8. Parts list | How many of each part, with material and mass, for printing and drawings | Built: the list, CSV, 3MF and STEP export, in the app and the command line |
| 9. Parts from bodies | A part with several bodies turned into an assembly (copy-and-group's "groups that move together") | Built: reference bodies, then Make Parts from Bodies |
| 10. Guides | The user's guide for each piece, and two tutorials | Built: tutorials 10 (toy car) and 11 (hinged box) |

## Words

These words mean one thing each, in the app, the guides and the code:

- A **part** is a design made of steps, like every `.sb` file today.
- An **assembly** is a design made of parts placed together. It's a `.sb` file
  too, of the kind `assembly`.
- A **component** is one part placed in an assembly. Four wheels are four
  components of one part, **Wheel**, named Wheel 1 to Wheel 4.
- A **joint** connects two components: it places one against the other and says
  how it can still move (not at all, turning, or sliding).
- A component is **grounded** when it's fixed where it is. Other components are
  placed from it, through joints.

## 1. Where parts live

An assembly's parts can be **inside** it or **linked** to their own files, and a
student can switch a part from one to the other.

**Inside parts** are made in the assembly. They're saved in the assembly's
`.sb` file, so it opens anywhere, like a design with an imported part. This is
the easy path for a class: one file to hand in, nothing to lose.

**Linked parts** come from another `.sb` file: **Assemble > Insert Part from
File** picks `wheel.sb`. Changing `wheel.sb` changes every assembly that uses it,
which is what a team needs when one student owns the wheel and another the
car. Links are where files get lost, so a linked part always keeps:

- **The file's path**, relative to the assembly (like `parts/wheel.sb`), so a
  folder that's moved or copied as a whole keeps working.
- **The file's design id** (its `document.id` UUID), which never changes, even
  when the file is renamed.
- **A copy of the part as last used**, inside the assembly. That's what makes an
  assembly open even when the linked file can't be found: emailed on its own,
  or opened on another computer.
- **A fingerprint** of the file as last used (SHA-256 of its bytes), to tell
  when it has changed.

When an assembly opens, SketchBillet looks for each linked file: at its path,
then by name next to the assembly, then by its design id among the `.sb` files
in the assembly's folder and the folders inside it. Then one of these happens:

| What it finds | What happens |
| --- | --- |
| The file, unchanged | Nothing to do. |
| The file, changed | The part updates from it, joints are found again (part 3), and the status bar says so: "Wheel changed in wheel.sb, so Car uses the new Wheel." Undo goes back to the old Wheel. |
| The file, found somewhere else | As above, and the link remembers the new place: "Car found wheel.sb in the parts folder and links to it there now." |
| Nothing | The saved copy is used, and Wheel is marked in the tree: "wheel.sb can't be found, so Car uses the copy saved on Nov 13, 2026. Pick Wheel, then Assemble > Find Linked File." |

While the assembly is open, saving `wheel.sb` in SketchBillet updates the
assembly at once. A change made by another program, or on another computer, is
noticed the next time the assembly opens, or with **Assemble > Update Linked
Parts**. Watching the files for changes can come later.

Switching:

- **Make Part Inside** turns a linked part into an inside part. The link is
  gone; the part is the copy, and nothing else changes.
- **Save Part as File** writes an inside part to its own `.sb` file and links to
  it.

**Editing a part.** An inside part is edited in the assembly: **Edit Part**
shows that part's steps in the feature tree, fades the other components, and
the student works as in any part. **Done** goes back to the assembly. A linked
part is edited in its own file: **Open Part** opens `wheel.sb` beside the
assembly. That needs the desktop app to keep several designs open at once,
which is the first thing to build (see Building it).

**Undo.** Each file has one undo history. An assembly's history includes its
inside parts, so undoing a change to an inside part works from the assembly. A
linked part's changes are undone in its own file.

**No loops of files.** A part can't link to an assembly that already uses it,
directly or through other files: "Car can't use car.sb as a part, because
car.sb is Car itself." Assemblies inside assemblies (sub-assemblies) come
after v0.2: inserting an assembly file says so, plainly, for now.

## 2. Components

A component is:

| Field | What it is |
| --- | --- |
| `id` | Its UUID. |
| `name` | Like "Wheel 1": the part's name and the next free number. Students can rename it. |
| `part` | Which part: an inside part's id or a linked part's id (the design id of the file). |
| `placement` | Where it sits: an origin (mm) and its x and z directions, like a sketch plane. |
| `grounded` | True if it's fixed where it is. |

A component places the **whole part**: every finished body in it, as they are
at the end of the part's steps. A part with a body and a separate pin places
both.

The first component put into an assembly is grounded, and any can be grounded
or let go later (**Assemble > Ground**). A component that's neither grounded nor
joined is **free**: it stays where it was put, and the student moves it with the
move handles. A joint takes over its placement (part 3).

Components of the same part share it: Wheel is built once, and the viewer draws
the same shape four times, each with its own placement. That keeps an assembly
of many copies fast to rebuild and to draw (the "instancing" in the
[SolidWorks-class scope](solidworks-scope.md#decide-now-cheap-changes-to-phases-0-2)).

## 3. Joints

SketchBillet uses joints the way Fusion does, not SolidWorks-style mates (see
[Architecture](architecture.md#assemblies-joints-and-motion)): one joint between
two components says both where the second one goes and how it can still move.
It's easier to learn: a hinge is one joint, not three mates.

**Joint origins.** Each side of a joint is a point and a direction on a
component, picked on its geometry:

| Picked | Point | Direction (the joint's z) |
| --- | --- | --- |
| A round edge (a hole's rim, an axle's end) | The circle's center | Along the circle's axis |
| A flat face | The face's center, or a point picked on it | Straight out of the face |
| A straight edge | The edge's middle, or either end | Along the edge |
| A corner (vertex) | The corner | The component's z |
| Nothing (the part's own origin) | The part's origin | The part's z |

A joint origin is saved as the component, the body, a `GeometryRef` to the
picked face or edge (the same references fillets use, see
[Naming faces and edges](naming.md)), what was picked from it (center, middle,
end), and an optional offset in mm. When the part changes, the reference is
found again; if it's ambiguous or missing, the joint is marked and never
guessed: "Joint2 can't find the hole it sits in on Wheel: a change to Wheel
took it away. Pick Joint2, then Assemble > Change Joint Origins."

**Joining** moves the second component so its origin meets the first's, with
their z directions pointing at each other, like a peg dropped into a hole.

Which way a side points has to be the same every time. A flat face points out of
the part. A round edge on a flat face (a hole's rim, an axle's end) points out
of that face too, so a peg's end and a hole's rim meet the right way round. A
straight edge or a round face's axis has no "out": it points the way its largest
part (x, y or z) is positive, so two edges along x point the same way, and a
hinge between them usually needs **Flip** (decided Nov 23, 2026).

Where a joint puts a component isn't saved in it: the component keeps its own
placement, and the joints place it again on every rebuild. Taking a joint out
puts the component back where it was before it was joined.
**Flip** turns it the other way round, **Angle** turns it about z, and
**Offset** leaves a gap along z (mm).

**Kinds** in v0.2:

| Kind | Still moves | Its value | Limits |
| --- | --- | --- | --- |
| Rigid | Not at all | None | None |
| Revolute (a hinge) | Turns about z | An angle | Optional lowest and highest angle |
| Slider | Slides along z | A distance (mm) | Optional lowest and highest distance |

Cylindrical, pin-slot, planar and ball joints come later, in that order
([Architecture](architecture.md#assemblies-joints-and-motion) has the full list).

A revolute or slider joint's value is a number like any other: it can be a
parameter or a formula (`lid_angle = 90 deg`). Turning or sliding a part sets
it. Its **rest** value is where it goes back to with **Assemble > Reset
Joints**, which is also where drawings show it.

## 4. Placing parts along chains

Components and joints make a graph: components are the dots, joints the lines.
Each grounded component is a starting point. SketchBillet walks out from the
starting points along the joints, placing each component from the one before
it:

```text
placement(child) = placement(parent) × origin(parent side) × motion(joint value) × flip × origin(child side)⁻¹
```

Every step is exact (no guessing, no iterating), so a chain of 100 components
is placed in well under a millisecond, and dragging a hinged lid follows the
mouse smoothly: the drag only changes one joint's value, and the chain is
walked again.

That works as long as each component is reached along **one** path of joints,
like a chain or a tree: car body, then axles, then wheels; base, then arm, then
gripper. When a joint connects two components that are both placed already, it
makes a **loop**, like a four-bar linkage, a lid with two hinges, or two
grounded components joined. Placing parts in a loop needs a numerical solver,
which comes later (the 3D solver in
[SolidWorks-class scope](solidworks-scope.md)). Until then, the joint that
closes the loop is checked but doesn't move anything:

- If it already lines up (its two origins within 0.01 mm and their directions
  within 0.01°), it's fine, and says nothing.
- If not, it's marked with a warning: "Joint5 makes a loop (Base, Arm, Link,
  Base), and its two sides are 3.20 mm apart. SketchBillet can't move parts in
  loops yet, so Joint5 doesn't move anything. Turn Joint5 off, or change a
  value in the loop so its sides meet."

A lid with two hinges is the common case. The first hinge places the lid. The
second closes a loop, but both hinges share one axis, so its sides always meet:
it's accepted and says nothing. Turning the lid changes the first hinge's
value, and the second follows. So the rule is: the first joint (in the order
they were added) places a component, and a later joint that agrees with it is
accepted as it is.

A component no joint reaches keeps its own placement. A grounded component
never moves.

## 5. In the app

**The tree.** In an assembly, the feature tree shows **Components** (each with
its part's name, a link mark for linked parts and a pin for grounded ones) and
**Joints** (each with its kind and value), plus the assembly's own parameters.
Properties shows a component's part, file and placement, and a joint's kind,
value, limits and rest value.

**The Assemble menu:**

| Item | What it does |
| --- | --- |
| New Part | Adds an empty inside part as a new component, and starts editing it. |
| Insert Part from File... | Links a part from a `.sb` file and places it where the student clicks. |
| Insert Copy of Part... | The same, as an inside part (no link). |
| Joint | Pick a joint origin on one component, then on another; the second one moves. Then pick Rigid, Revolute or Slider in Properties. |
| Ground | Fixes the picked component where it is, or lets it go. |
| Edit Part / Open Part | Edits an inside part here, or opens a linked part's file. |
| Make Part Inside / Save Part as File | Switches a part between inside and linked. |
| Update Linked Parts | Checks every linked file now. |
| Find Linked File... | Points a link at a file that moved. |
| Check for Overlaps | Part 6. |
| Explode | Part 7. |

**Dragging.** A free component moves with the move handles, as bodies do today.
A component on a revolute or slider joint turns or slides when dragged, along
its joint only and within its limits; the joint's value follows. A component
on a rigid joint, or grounded, doesn't drag; Properties says why, under Moves.

**The viewer** draws each component's shapes with its placement, sharing shapes
between components of the same part. Picking a face in an assembly picks it on
one component, so measuring and joint origins know which wheel was clicked.

**The command line** gets the same commands, so every guide example is tested:

```text
sketchbillet_cli run --save car.sb assembly.new
sketchbillet_cli run --open car.sb --save car.sb component.insert file=wheel.sb count=4
sketchbillet_cli run --open car.sb --save car.sb joint.add kind=revolute a=Axle1:edge:3 b=Wheel1:edge:1
sketchbillet_cli run --open car.sb --save car.sb joint.set joint=Joint1 value=30deg
sketchbillet_cli open car.sb --components
sketchbillet_cli check car.sb --overlaps
sketchbillet_cli parts car.sb
```

Edges and faces are named by component and number, as `open --edges` lists
them today.

## 6. Checks

- **Overlaps.** **Assemble > Check for Overlaps** (and `check --overlaps`) tests
  every pair of components whose boxes meet, with the kernel's Boolean common.
  Each pair that shares more than 0.001 mm³ is listed and shown in red: "Wheel 1
  and Axle 1 overlap by 12.57 mm³. Make the hole in Wheel bigger, or the axle
  thinner." Faces that only touch don't count. A pair can be marked as meant to
  overlap (a press fit).
- **Mass and balance.** The whole assembly's mass and weight, and its center of
  gravity, from each part's material (as parts have today), shown as a dot in
  the viewer.
- **Measuring** works between faces and edges of different components.

## 7. Exploded views

An exploded view pulls the components apart to show how they go together, for
pictures, instructions and drawings. It's saved with the assembly by name
("Exploded 1") and never changes the joints. Each step of it slides one or more
components along a direction by a distance (mm), with a thin line back to where
they came from. Phase 4's drawings use it for an exploded drawing view.

## 8. Parts list

**Assemble > Parts List** (and `sketchbillet_cli parts car.sb`) lists each part
once: how many components use it, its material, its mass each and in all, and
whether it's inside or linked (and its file). It exports as CSV, prints and
exports parts once with their count (the slicer gets one wheel and "print 4"),
and becomes the parts list (BOM) table in drawings.

## 9. Parts from bodies

[Copying and grouping](copy-and-group.md#5-groups-that-move-together-phase-4)
promised "groups of bodies that move together". That's an assembly: **Make
Parts from Bodies** takes a part with several bodies, makes an assembly with one
inside part per picked body (with the steps that make it, copied as Copy and
Paste does), places each where it was, and grounds the first. Then the student
joins them.

Two choices (decided Nov 27, 2026):

- **A body a part only looks at comes along for reference.** Copying the steps
  that make the Lid brings every step they use, so a Lid sketched on the Box's
  top face brings the Box too. In the Lid's part, the Box is kept **for
  reference** (`Feature::reference()`, `feature.reference`): drawn see-through,
  so the sketch still finds its face, but with no mass, and left out of exports,
  the parts list and overlap checks. Reference bodies work in any part too, for
  a phone a case must fit or an imported motor to mount.
- **Linked copies become more components of one part.** A body and its linked
  copies (four wheels made with Linked Copy) become one part with a component
  for each, placed where each copy is: Wheel x4 in the parts list.

## File format

An assembly is a `.sb` file whose `manifest.json` has `"kind": "assembly"` and
`"schema": 2`. Parts are still written as schema 1, so an older SketchBillet
still opens every part; it refuses an assembly with its usual message, that the
design was made with a newer SketchBillet.

```text
car.sb
├── manifest.json            kind "assembly", schema 2
├── components.json          the components, in the order they were added
├── joints.json              the joints, in the order they were added
├── pressfits.json           the pairs meant to overlap (press fits)
├── explodes.json            exploded views (only if it has any)
├── parameters.json          the assembly's own parameters (only if it has any)
└── parts/
    ├── 0b6f…/               an inside part: the same files as a part's .sb
    │   ├── manifest.json
    │   ├── timeline.json
    │   └── features/…
    └── 7e21…/               a linked part: its copy as last used, plus link.json
        ├── link.json
        ├── manifest.json
        └── …
```

Each folder in `parts/` is named after its part's design id. A linked part's
`link.json`:

```json
{
  "path": "parts/wheel.sb",
  "documentId": "7e21c0aa-5d3f-4c8e-9a0f-0d2b6c1e4f11",
  "sha256": "9f2c…",
  "updated": "2026-11-13T23:40:00Z"
}
```

`path` is relative to the assembly, with forward slashes on every system.
`components.json`:

```json
{
  "components": [
    {
      "id": "c1f0…", "name": "Body 1", "part": "0b6f…", "grounded": true,
      "placement": { "origin": [0, 0, 0], "xAxis": [1, 0, 0], "zAxis": [0, 0, 1] }
    },
    {
      "id": "c2a4…", "name": "Wheel 1", "part": "7e21…", "grounded": false,
      "placement": { "origin": [40, -32, 12], "xAxis": [1, 0, 0], "zAxis": [0, -1, 0] }
    }
  ]
}
```

A jointed component's `placement` is saved as last placed, so the file opens
right even before anything is rebuilt; the joints place it again on every
rebuild. `joints.json`:

```json
{
  "joints": [
    {
      "id": "j1…", "name": "Joint1", "kind": "revolute", "suppressed": false,
      "a": { "component": "c3…", "body": "f1…", "ref": { "kind": "edge", "name": "…", "signature": {} }, "at": "center" },
      "b": { "component": "c2a4…", "body": "f9…", "ref": { "kind": "edge", "name": "…", "signature": {} }, "at": "center" },
      "flip": false, "angle": 0, "offset": 0,
      "value": "30 deg", "rest": "0 deg", "min": null, "max": null
    }
  ]
}
```

`value`, `rest`, `min` and `max` are formulas, like steps' numbers, so they can
use the assembly's parameters. `docs/file-format.md` gets all of this when it's
built, with a checked-in schema 2 file in `tests/files/`.

## How it's built

| Library | What it gets |
| --- | --- |
| `sb_kernel` | A `Placement` value type (origin and axes), with composing and inverting, and `Motion` to and from it: plain math, no OCCT. A Boolean common (for overlaps) if `IKernel` doesn't have one yet, with a corpus case. |
| `sb_model` | `Component`, `Joint`, `JointOrigin` and `PartSource` (inside, or linked with its path, id and fingerprint), held by a `Document` of kind `Assembly` with its parts as `Document`s of kind `Part`. Commands for every change (`AddComponentCommand`, `AddJointCommand`, `SetJointValueCommand`, `GroundCommand`, `UpdateLinkedPartCommand`, ...), so undo and scripting work. `placeComponents()`: the chain walk of part 4, with loops reported. Regenerating an assembly builds each part once. |
| `sb_io` | Reading and writing the layout above, schema 2, `link.json`, and finding linked files (part 1) through a callback, so tests use a folder of files. |
| `sb_view` | Shapes drawn with a placement, shared between components (OCCT's connected interactive objects), and picks that say which component. |
| `sb.assembly` (new plugin) | The Assemble menu, the joint tool, dragging along joints, the tree's Components and Joints. |
| `sketchbillet_cli` | The commands in part 5, `open --components`, `check --overlaps` and `parts`. |

## Building it

Each line is one pull request, in this order:

1. **Several designs open at once** in the desktop app (tabs), needed to open a
   linked part beside its assembly. Useful on its own: a part and its drawing,
   two parts to copy between. **Built** (Nov 19, 2026): a tab for each design
   under the toolbar, File > Close, Ctrl+Tab, and a camera kept for each design (see
   [the user's guide](../user-guide/desktop-app.md#several-designs-at-once)).
2. **Assembly documents** with inside parts and free or grounded components:
   `sb_model`, `sb_io` (schema 2), `assembly.new`, `component.new`,
   `component.insert`, `open --components`. **Built** (Nov 20, 2026), with
   `component.add`, `component.ground`, `component.place`, `component.rename`
   and `component.delete` too (see [the user's guide](../user-guide/assemblies.md)
   and [the file format](../file-format.md#assemblies-schema-2)). The desktop app
   says to use the command line for an assembly until step 4.
3. **Linked parts:** links, finding files, fingerprints, updating, the saved
   copy, Find Linked File, switching between inside and linked. **Built** (Nov
   20, 2026), from the command line: `component.insert` links by default
   (`link=false` for an inside part), `part.update`, `part.relink` (Find Linked
   File), `part.make_inside` and `part.save_as`; opening an assembly updates its
   linked parts, with notes and one undo step; and `run --open a.sb --save a.sb`
   with no command saves the updates (see [the user's guide](../user-guide/assemblies.md#linked-and-inside-parts)
   and [the file format](../file-format.md#linkjson)). Saving `wheel.sb` in the
   desktop app updating an open assembly at once came with step 4 (Open Part).
4. **Assemblies in the app:** the tree, inserting parts, moving components,
   shared shapes in the viewer, Edit Part. **Built** (Nov 23, 2026), in pieces:
   - **Showing assemblies** (built, Nov 20, 2026): the app opens them; the
     viewer draws each component's bodies placed, sharing each part's shapes
     (`SceneBody::component` and `placement`); clicking a component in the
     viewer or the tree picks it (`Selection::setComponents()`, plugin API 60);
     the tree lists Components and Parts; Properties shows a component, and
     renames and grounds it.
   - **The Assemble tab** (built, Nov 23, 2026): it takes the Model tab's place
     while an assembly is open (toolbar mode `sb.modeling.assembly`), with
     Insert part, Insert copy, New part, Add another, Ground, Delete component,
     Update linked parts, Find linked file, Make part inside and Save part as
     file; File > New assembly. Actions can take the picked component or its
     part, and a file the student picks (`ActionSpec::fromComponent`,
     `fromComponentPart`, `fromFile`; plugin API 61). Model tools are greyed out
     on an assembly.
   - **Moving components** (built, Nov 23, 2026): `sb.movehandles` puts its
     handles on a picked free component (none on a grounded one), previews it
     moved while it's dragged (`IViewer::previewComponent()`, `sb.viewer/7`,
     plugin API 62) and places it on dropping (`PlaceComponentCommand`, one
     step). Add another puts the copy beside the picked component, facing the
     same way.
   - **Edit Part / Open Part** (built, Nov 23, 2026): Edit part makes the
     picked component's inside part the design being worked on, in the
     assembly: `DocumentList::editPart()` makes `active()` the part, and runs
     its changes as steps of the assembly (`EditPartCommand`, so undo works
     from the assembly); the viewer draws the rest of the assembly faded around
     it, from that component's place (`SceneBody::context`); a bar under the
     design tabs says so, with Done. Open part opens a linked part's file in a
     tab of its own (`ActionSpec::openFile`, plugin API 63), and saving that
     file updates the open assemblies that link to it at once.
5. **Joints:** rigid, revolute and slider; placing along chains; loops checked;
   limits; dragging along joints; the joint tool; `joint.add`, `joint.set`.
   Built in pieces:
   - **Joints from the command line** (built, Nov 23, 2026): `Joint` and
     `JointOrigin` in `sb_model` (a side is a component, a body and a
     `GeometryRef`, like a fillet's edges), `AddJointCommand`,
     `SetJointCommand` (a drag's changes merge into one step) and
     `DeleteJointCommand`; deleting a component deletes its joints. The
     rebuild places components along the joints (`RebuildReport::placementOf()`,
     `placedByJoint()`, `joint()`), checks loops and says when an origin can't be
     found. `joints.json` in the file. `joint.add`, `joint.set`, `joint.delete`,
     sides typed like `Wheel 1:edge:3`, and `open --edges "Wheel 1"` to number
     them. The viewer and Properties show a joined component where its joint
     puts it; move handles leave it alone.
   - **Joints in the app** (built, Nov 23, 2026): the feature tree's Joints
     (with their kind and any problem; rename, turn off, delete), picking a
     joint (`Selection::setJoints()`, plugin API 64) draws its sides and line
     in green, Properties changes every setting (`SetJointCommand`, quick
     changes to one number merging), and Assemble > Reset Joints
     (`ResetJointsCommand`, `joint.reset`).
   - **The joint tool** (built, Nov 23, 2026): Assemble > Joint picks a face,
     edge or point on a component in the viewer (`PickMode::Joint`, picks that
     know their component: `PickedElement::component`, plugin API 65), then
     one on another component, and adds a rigid joint between them, picked so
     Properties can change it. Properties says what to click next.
   - **Dragging along joints** (built, Nov 23, 2026): a component a revolute
     joint places gets a purple ring about the joint's line, and one a slider
     places a purple arrow along it (`viewer::HandleKind::Ring`, `sb.viewer/8`,
     plugin API 66). Dragging turns it in whole degrees, or slides it in whole
     mm, within the joint's limits; everything placed from it moves with it,
     drawn moved without a rebuild (`dragJoint()` walks the chain again from the
     last rebuild, `RebuildReport::placingJoint()`;
     `IViewer::previewComponents()`). Dropping sets the joint's value
     (`SetJointCommand`, one step). Properties says how a picked component
     moves, and why one doesn't.
6. **Checks:** overlaps, the assembly's mass and center of gravity, measuring
   between components. In pieces:
   - **Overlaps from the command line** (built, Nov 24, 2026): `check` on an
     assembly (`checkOverlaps()`, in sb_model) tests each pair of components
     whose boxes meet with the kernel's Boolean common, where each is placed,
     body by body, and lists each pair sharing 0.001 mm³ or more, with the
     volume and the middle of the shared space. Faces that only touch don't
     count.
   - **Mass and balance point from the command line** (built, Nov 24, 2026):
     `assemblyMass()` (sb_model) works out each part's bodies once, from their
     materials, then adds them up for each component where it's placed: mass,
     weight, cost and the balance point. `open` on an assembly prints the
     weight and the balance point after the mass.
   - **Checks in the app** (built, Nov 24, 2026): Assemble > Inspect > Overlaps
     (Check for Overlaps) shows where components overlap in red (`OverlayShape::Triangles`, plugin
     API 67, from the shared shapes' meshes) and lists them in the Checks
     panel; Balance (Balance Point) shows the mass and weight there, and a dot
     at the balance point. Both are in `sb.measure`, and are done again after
     each rebuild while on.
   - **Press fits** (built, Nov 24, 2026): `PressFit` (its own id; a and b,
     either way round), `Document::pressFits()`, `AddPressFitCommand` and
     `DeletePressFitCommand` (`press_fit.add`, `press_fit.delete`; Press fit
     on the Assemble tab with two components picked). Saved in
     `pressfits.json`. Deleting a component takes its press fits with it.
     `checkOverlaps()` lists press fits apart (Info), and warns when one
     doesn't overlap, so it'd be loose.
   - **Measuring between components** (built, Nov 24, 2026): a
     `MeasurePick` names its component in an assembly; `measure()` finds the
     step in the component's part and moves its body (and the element's
     middle and direction) to where the component is placed. Measure is on
     the Assemble tab, and `sketchbillet_cli measure` takes component names.
     Step 6 is done.
7. **Exploded views.** In pieces:
   - **From the command line** (built, Nov 24, 2026): `ExplodedView` (its own
     id and name) of `ExplodeStep`s (each its own id: components, a direction
     and a distance in mm), `Document::explodedViews()`,
     `AddExplodedViewCommand`, `SetExplodedViewCommand` (steps are changed by
     setting the whole view) and `DeleteExplodedViewCommand`; `explodePath()`
     gives how far a view moves a component after each step. Saved in
     `explodes.json`. Deleting a component takes it out of the steps. CLI:
     `explode.add`, `explode.add_step`, `explode.set_step`,
     `explode.delete_step`, `explode.rename`, `explode.delete`, and
     `open --exploded`.
   - **In the app** (built, Nov 25, 2026): `Selection::showExploded()` (plugin
     API 71, `ExplodedViewShown`) says which view an assembly is shown in; it
     stays while picks change. The viewer draws each component slid by
     `explodePath()`; `sb.modeling` adds Explode (show or hide; makes
     "Exploded 1" if none) and Add step (the picked components, 20 mm up), and
     draws the thin lines (an overlay from the middle of each component's box).
     Properties edits the shown view: its name, and a step's direction (six
     ways, or another) and distance, or deletes it. The feature tree lists
     Exploded views (click to show; rename, delete). Move handles hide while
     exploded. Phase 4's drawings will use exploded views for drawing views.
8. **Parts list,** and exporting each part once with its count; STEP export
   with the assembly's structure (parts, components and placements), and 3MF
   with every part. In pieces:
   - **The list and CSV, from the command line** (built, Nov 25, 2026):
     `partsList()` (sb_model) gives each part once, in the assembly's order:
     its count, materials (each once, in body order), bodies, volume and mass
     each, mass in all, material cost, inside or linked (and the file's
     name), and whether it built; `partsListCsv()` writes it for a
     spreadsheet. `sketchbillet_cli parts <assembly.sb> [--csv <out.csv>]`.
   - **3MF with every part** (built, Nov 26, 2026): the 3MF writer (sb_io)
     takes parts, each made of one or more meshes (a part with several bodies
     is a 3MF components object), and build items, each a copy of a part with
     its own placement as a 3MF transform, so each part's mesh is written once.
     `exportAssembly3mf()` writes an assembly Assembled (a copy where each
     component is, `open car.sb --export car.3mf`) or ToPrint (each part as many
     times as components use it, as modeled, in rows 5 mm apart with its lowest
     point on the plate: `parts car.sb --export car-parts.3mf`).
   - **STEP with the assembly's structure** (built, Nov 26, 2026):
     `IKernel::exportStepAssembly()` takes a `StepAssembly` (sb_kernel: parts
     with their bodies' shapes, names and colors, and copies with a name and
     placement) and writes AP214 in mm through OCCT's XCAF: each part a
     product once (several bodies make a small sub-assembly), each component a
     named instance with its placement. OCCT numbers instances from a count
     kept for the whole program, so the adapter renumbers them 1, 2, 3, ... to
     keep the file the same every time. `io::exportAssemblyStep()` gathers it
     from the assembly; `open car.sb --export car.step`. Plugin API 72.
   - **The Parts List in the app** (built, Nov 26, 2026): **Assemble > Parts
     List** opens a panel under the view (in `sb.measure`) with the same
     columns as `sketchbillet_cli parts`, kept up to date after each rebuild
     while it's open. Clicking a row picks that part's components. **Save as
     CSV** writes `partsListCsv()`, and **Export to print** writes
     `exportAssembly3mf()` ToPrint. Both ask for the file with
     `ui::UiRegistry::askSaveFile()` (plugin API 73). **File > Export** now
     writes an assembly too: 3MF put together, or STEP, and refuses STL.
   - Still to come: the parts list table in drawings (Phase 5).
9. **Make Parts from Bodies.**
   - **Reference bodies** (built, Nov 27, 2026): `Feature::reference()`, saved
     as `"reference": true` on a step; `ReferenceFeaturesCommand`
     (`feature.reference`, **Model > Steps > Use for reference** and **Make a
     body**). A rebuild lists them in `RebuildReport::referenceBodies()`, not
     `bodies()`, so mass, export, printing, the parts list and overlap checks
     leave them out. The view draws them see-through with their edges, and
     their faces can still be picked; an assembly doesn't draw them.
   - **Make Parts from Bodies** (built, Nov 28, 2026): `model::partsFromBodies()`
     makes one part per finished body (`finishedBodySteps()`, worked out from
     the steps, so a command can do it without building), copying its steps
     with `copySteps()`, the design's parameters, own materials and unit; other
     bodies the copied steps leave as finished bodies are kept for reference. A
     linked copy of a picked body is another component of that body's part, at
     the copies' moves composed (`kernel::fromMotion()`).
     `MakePartsFromBodiesCommand` makes a new, empty design the assembly as one
     undo step. `assembly.from_bodies file= bodies=` (in sb_io, as it reads the
     file), and **Model > Make > Make parts**, which opens the assembly in a new
     tab and leaves the part alone. Plugin API 75.
10. **Guides:** user's guide pages for each piece as it's built, and two
    tutorials (built, Nov 28, 2026): [Tutorial 10](../tutorials/10-toy-car.md),
    a toy car whose axles turn in the body (revolute joints, `flip` and
    `offset`) with wheels fixed on them (rigid joints), checked for overlaps
    and exported to print; and [Tutorial 11](../tutorials/11-hinged-box.md), a
    box, lid and pin modeled in one design, made into parts with Make Parts
    from Bodies, with a hinge whose limits come from the overlap check.

## Tested by

- **Placing:** property tests that, after placing, every joint's two origins
  meet (within 0.000001 mm) with their directions opposite; that a revolute
  joint's component keeps its origin where it was as its value changes, and
  turns by exactly that angle; that a slider moves by exactly its distance; that
  limits hold; and that loops are found and reported, never placed wrongly.
- **Linked parts:** change `wheel.sb` and open the car (updated); move it to
  another folder (found by id); delete it (the saved copy is used, and marked);
  a file loop (refused).
- **Files:** saving and opening every field, a checked-in schema 2 file, and
  an older reader refusing it.
- **Reference assemblies,** like Phase 2's reference parts: a hinged box, the
  toy car, a three-joint arm, and a four-bar linkage that shows the loop
  warning, each built on every change and checked against values worked out by
  hand (placements, overlaps, mass). Built Nov 28, 2026: `tests/reference/assemblies/`,
  checked by `tools/reference/check_assemblies.py` as `reference.assembly.<name>`
  (see `tests/reference/README.md`); each also makes a change (a joint turned) and
  is checked again, and the four-bar's change opens its loop by a worked-out
  distance.

## Choices

- **Joints, not mates,** as the [Architecture](architecture.md) page decided:
  one joint per connection is easier for a student than three mates.
- **Inside and linked parts from the start** (decided Nov 13, 2026). Linked
  parts always keep a copy inside the assembly, so a missing file never stops
  an assembly opening: the same reason imported files are kept inside designs.
- **Chains first, loops later** (decided Nov 13, 2026). Exact placement covers
  most class projects and drags smoothly; loops are found and explained, not
  placed wrongly.
- **A linked part that changed updates by itself on open,** with a message and
  undo, rather than asking. Asking every time teaches students to click Yes
  without reading.
- **A component places the whole part,** all its bodies. Placing one body of a
  part is what Make Parts from Bodies is for.
- **One undo history per file.**

## Not yet

- Loops of joints (a numerical 3D solver), and Stage 4's mates.
- Cylindrical, pin-slot, planar and ball joints; motion links (gears, rack and
  pinion); contact; motion studies and animations.
- Sub-assemblies (an assembly inside an assembly).
- Editing a part with references to another component (in-context, top-down
  design), and parameters of the assembly driving parts' numbers (overrides, then
  configurations), from [SolidWorks-class scope](solidworks-scope.md).
- Watching linked files for changes while the assembly is open in another
  program.
- Very large assemblies (thousands of components): lightweight loading and
  levels of detail.

## Questions for review

- Is "updates by itself on open, with undo" right for linked parts, or should a
  teacher be able to lock an assembly to the copies it has (for grading)?
- Should a pair of components joined by a rigid joint be skipped by Check for
  Overlaps automatically, since they're often meant to touch or press-fit?
- Names: "Insert Part from File" and "Insert Copy of Part", or one Insert item
  with a "Link to the file" checkbox?
