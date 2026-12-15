# SketchBillet design

> **Draft.** This design changes as SketchBillet is built. Questions and ideas are welcome in [GitHub Discussions](https://github.com/ddreeves70/khan/discussions).

SketchBillet is a free, open-source parametric CAD application for Windows, macOS and Linux. It starts with high school engineering classes, then grows to makers, CNC users and small shops. The long-term goal is a tool as capable as SolidWorks that stays free forever.

These pages describe how SketchBillet is designed: what it will do, how the code is organized, and the order it gets built in. For how to build and test the code today, see the [main README](../../README.md).

## Pages

| Page | What it covers |
| --- | --- |
| [Architecture](architecture.md) | Goals, the Fusion capability map, system layers, the geometry kernel, every major area (sketcher, modeling, assemblies, drawings, CAM, simulation), the plugin architecture, file formats and risks |
| [Shared concepts between plugins](plugin-contracts.md) | How a plugin adds something other plugins share (the grid, snapping) without changing SketchBillet's base: contracts, two-phase startup, dependencies and warnings |
| [The sketcher](sketcher.md) | Phase 1: sketch values, the solver interface and PlaneGCS (built), then the sketch step, drawing and constraints in the app |
| [View options](view-options.md) | One shared service for what the viewer shows (grid, axes, and later more): options declared as data, one View menu and panel, and different values per pane when you ask for them |
| [Copying and grouping steps](copy-and-group.md) | Duplicate, copy and paste, turning steps off together, folders in the feature tree and a Move step (built, pulled forward after Phase 0); linked copies (built in Phase 2), and groups that move together with Phase 4's assemblies |
| [Assemblies](assemblies.md) | Phase 4's plan: parts inside an assembly or linked to their own files, components, Fusion-style joints placed exactly along chains, overlaps, exploded views, the parts list and the file layout |
| [Drawings](drawings.md) | Phase 4's plan for drawings: projected views with hidden lines, sheets saved in the design's own file, PDF and DXF, sizes added from the model's own numbers that follow it when it changes, sections, and assembly drawings with a parts list |
| [Sweep, loft, rib, draft and thread](more-steps.md) | Phase 4's last plan: sweeps along paths and helixes, lofts through sections, ribs, draft and tapered extrudes, and modeled threads with room to fit when printed |
| [Load and performance tests](load-tests.md) | Big designs made by code, timed at two sizes so growth shows; the desktop app with them open, and how long it freezes; budgets in CI; then faster sketches and rebuilding off the main thread |
| [Naming faces and edges](naming.md) | Phase 2's topological naming (built): faces named from history, edges and vertices from their faces, references with a signature, and finding them again without guessing |
| [UI screens](ui-screens.md) | Mockups of the main window, split views, two monitors and the Plugin manager, with a numbered breakdown of each |
| [Design model](design-model.md) | The module map, the core domain classes, key C++ interfaces, the `.sb` file format, regeneration and naming |
| [Class model](class-model.md) | UML class diagrams for the document, features and naming, sketches, the kernel layer, assemblies, and the shell and plugins |
| [AI assistant](ai-assistant.md) | The optional assistant: what it can do, how changes stay under the user's control, teaching it, and privacy for schools |
| [Phase 0 exit check](phase0-exit.md) | What finishing Phase 0 means: the automated tests that cover it on every OS, and the steps to check by hand |
| [Roadmap](roadmap.md) | Decisions, what is reused versus built, and the phases from foundations to the first classroom release and beyond |
| [SolidWorks-class scope](solidworks-scope.md) | What professional, SolidWorks-class capability adds, and the small choices made now so it can land later |

## Principles

Every feature of the app stays free, up to and including SolidWorks-class capability.

- **No paid edition, no locked features, no trial limits.** Anything that runs on your computer is free and open source.
- **Paid things are optional services** that cost money or someone's time to provide, such as hosted cloud and AI, courses, expert help, or making parts. Each one has a free path: the hub can be self-hosted, the AI can run locally or with your own key, and courses add to free documentation.
- **No ads, no selling data, and no designs sent anywhere without consent.**
- **Sponsors never steer the product.**

## How the code follows the design

The rules that keep the code faithful to this design are in [CLAUDE.md](../../CLAUDE.md): which library may depend on which, why only commands change a document, and why errors are reported as plain-language messages instead of exceptions.
