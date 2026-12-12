# SketchBillet user's guide

SketchBillet is a free, open-source CAD program for designing parts you can 3D print or
machine. This guide explains how SketchBillet works and everything it can do, with
pictures. It grows with SketchBillet: every new feature is added here when it's built.

![A desk organizer designed in SketchBillet](../tutorials/images/organizer-done.png)

## Where SketchBillet is today

SketchBillet is early. [Install it](install.md) on Windows, macOS or Linux, then
design parts in the [desktop app](desktop-app.md), with
a toolbar, a 3D viewer, a feature tree and a Properties panel, or with `sketchbillet_cli`,
SketchBillet's command-line tool. Both run the same commands, so everything in this guide
works in either.

| You can do now | Coming next |
| --- | --- |
| Boxes, cylinders, union, cut, intersect | Pulling a face of a solid |
| Sketches with constraints and dimensions, drawn in the app or with `sketchbillet_cli` | |
| Extrude a sketch into a solid; revolve one around a line, for round parts; sweep one along a path or a helix, for bent rods, handles and springs; loft through two or more, for vases, funnels and nose cones; extrude with a taper | |
| Ribs: thin walls from a sketch's line, grown until they meet the body | |
| Draft: tilt faces a few degrees so a part comes out of its mold | |
| Threads: cut a screw thread on a shaft or in a hole, M2 to M8 or a size of your own | Square and round thread shapes; threads drawn the usual way on drawings |
| Fillet and chamfer edges, picked in the 3D view; they stay on the same edges when earlier steps change | |
| Sketch on a flat face of a body; the sketch follows the face | |
| Extrude, revolve, sweep and loft that join onto a body or cut into it (a peg, a pocket, a groove) | |
| Holes for screws: simple, counterbored, countersunk; at a sketch's points or in from two edges | Threads |
| Patterns: holes, joins, cuts or bodies, in a row, a grid or round a circle | |
| Mirror: holes, joins, cuts or a body, across a plane or a face | Mirrored copies as separate bodies |
| Construction planes: moved out and tilted from a base plane, a face or another plane, to sketch on | Planes through three points, or midway between two faces |
| Shell: hollow a body to thin walls, leaving faces open | Walls of different thicknesses |
| Name, rename and delete steps; undo and redo | |
| Move and turn bodies; copy, paste and duplicate steps; turn steps off; folders | |
| The timeline: roll back to see the part as it was, add steps in the middle, drag steps to reorder them | Folders shown in the timeline bar |
| The desktop app: 3D viewer with 1, 2 or 4 panes, feature tree, Properties, layouts | |
| Materials: mass, weight, material cost and color | |
| Parameters: named values like `wall = 3 mm`, with formulas and units, used by sketch dimensions and steps' numbers, with a Parameters panel in the app; formulas typed straight into Properties and the Sketch panel | Formulas for a pattern's count, typed in the app |
| Save and open `.sb` designs | |
| Export STL and 3MF (3D printing) and STEP (other CAD programs), from the app's File menu or `sketchbillet_cli` | |
| Check a part is ready to print: closed all round, no walls too thin | Overhang checks |
| Measure a face, edge or point, or between two: sizes, distances, angles, hole spacing, in the app (Inspect > Measure) or with `sketchbillet_cli` | |
| Import parts from other programs: STEP, STL and 3MF files, kept inside the design, with Reload from file | |
| Drawings: front, top, side and iso views on sheets with a title block, laid out third- or first-angle; sizes added by themselves and picked; section views; an assembly's sheet pulled apart, with a parts list and balloons, and a sheet for each part; print, or export as PDF or DXF | Detail views, tolerances and hole tables |
| Assemblies: put parts together, in the app or with `sketchbillet_cli`; joints that hold parts together and turn them; overlap checks; exploded views; a parts list | Sub-assemblies, more kinds of joints, motion studies |
| Add plugins | |

## Contents

1. [Installing SketchBillet](install.md): download it for Windows, macOS or Linux.
2. [Getting started](getting-started.md): get SketchBillet and make your first part.
3. [The desktop app](desktop-app.md): the window, the feature tree, Properties, layouts.
4. [Designs and steps](designs-and-steps.md): how a SketchBillet design works.
5. [Shapes](shapes.md): boxes and cylinders, and where they go.
6. [Combining bodies](combining.md): union, cut and intersect.
7. [Moving bodies](moving.md): slide and turn a body.
8. [Sketches](sketches.md): flat drawings with constraints and dimensions.
9. [Extrude](extrude.md): turn a sketch into a solid.
10. [Revolve](revolve.md): turn a sketch around a line, for round parts.
11. [Sweep](sweep.md): carry a sketch along a path or a helix, for bent rods, handles and springs.
12. [Loft](loft.md): blend from one sketch's shape to the next, for vases and funnels.
13. [Rib](rib.md): a thin wall that makes a part stiffer, from one line.
14. [Draft](draft.md): tilt faces a few degrees so a part comes out of its mold.
15. [Thread](thread.md): cut a screw thread on a shaft or in a hole.
16. [Sketching on a face](sketch-on-face.md): draw on the top or side of a body.
17. [Fillet and chamfer](fillet-chamfer.md): round or bevel edges.
18. [Holes](holes.md): holes for screws, counterbored or countersunk.
19. [Patterns](patterns.md): repeat holes, pegs, slots or bodies in a row or round a circle.
20. [Mirror](mirror.md): model half a part, mirror it to make the whole.
21. [Construction planes](planes.md): planes to sketch on, moved out or tilted.
22. [Shell](shell.md): hollow a body out to thin walls, for boxes and enclosures.
23. [Materials](materials.md): what a body is made of, its mass, weight and cost.
24. [Parameters](parameters.md): named values like `wall = 3 mm`, and formulas that use them.
25. [The timeline](timeline.md): roll back, add steps in the middle, change the order.
26. [Files](files.md): saving, opening, and exporting for 3D printing.
27. [Importing parts](importing.md): parts from other CAD programs, from STEP files.
28. [Getting ready to print](printing.md): check for gaps and walls too thin to print.
29. [Measuring](measuring.md): sizes, distances and angles, like how far apart two holes are.
30. [Drawings](drawings.md): a part's views on paper, to print or send.
31. [Assemblies](assemblies.md): put parts together, like a car's body and wheels.
32. [Plugins](plugins.md): adding features to SketchBillet.
33. [When something goes wrong](troubleshooting.md): what SketchBillet's messages mean.
34. [Reference parts](reference-parts.md): real parts to build, from brackets to knobs.

## Other guides

- [Tutorials](../tutorials/README.md): step-by-step projects.
- [sketchbillet_cli reference](../cli/README.md): every command, with examples.
- [Plugin developer guide](../plugin-guide/README.md): write your own plugins.
- [All the guides as one PDF](https://sketchbillet.org/sketchbillet-guides.pdf), to print or read
  offline: made again whenever a guide changes.

## Units

SketchBillet works in millimeters (mm). Volumes are in cubic millimeters (mm^3);
1000 mm^3 is 1 cm^3. A design can show its lengths in centimeters, meters,
inches or feet instead: see
[Document settings and units](desktop-app.md#document-settings-and-units).
Commands typed into `sketchbillet_cli` always take mm.
