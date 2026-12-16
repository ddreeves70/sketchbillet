# sketchbillet_cli reference

`sketchbillet_cli` is SketchBillet's command-line tool. It builds, opens, checks and exports
designs without the desktop app, so you can script SketchBillet, run it in CI, or try new
features before they have buttons.

Every example on these pages is run by SketchBillet's tests, and the test fails if
`sketchbillet_cli` prints anything different. So what you see here is what you get.

## Where to find it

If you [installed SketchBillet](../user-guide/install.md#the-command-line-tool),
`sketchbillet_cli` came with it:

| System | Path |
| --- | --- |
| Windows | `C:\Program Files\SketchBillet\bin\sketchbillet_cli.exe` |
| macOS | `/Applications/SketchBillet.app/Contents/MacOS/sketchbillet_cli` |
| Linux | Run the AppImage with `cli` first: `./SketchBillet-0.1.0-linux-x64.AppImage cli --version` |

If you built SketchBillet yourself, it's in your build folder:

| System | Path |
| --- | --- |
| Linux, macOS | `build/dev/apps/sketchbillet_cli/sketchbillet_cli` |
| Windows | `build\win\apps\sketchbillet_cli\sketchbillet_cli.exe` |

The examples write just `sketchbillet_cli`. Either type the whole path, or add that folder
to your `PATH`.

## Commands

| Command | What it does |
| --- | --- |
| [`sketchbillet_cli run`](run.md) | Runs one modeling command on a new or saved design, and saves it |
| [`sketchbillet_cli open`](open.md) | Opens a design, rebuilds it, reports each step, and exports STL, 3MF or STEP |
| [`sketchbillet_cli check`](check.md) | Checks a design is ready to 3D print: closed all round, with no wall too thin |
| [`sketchbillet_cli measure`](measure.md) | Measures a face, edge or point, or the distance and angle between two |
| [`sketchbillet_cli parts`](parts.md) | Lists an assembly's parts: how many of each, material and mass, and as CSV |
| [`sketchbillet_cli materials`](materials.md) | Lists the materials a body can be made of |
| [`sketchbillet_cli bench`](bench.md) | Times a design: opening, rebuilding, saving, exporting, and its slowest steps |
| [`sketchbillet_cli help`](help.md) | Lists the modeling commands, or explains one |
| [`sketchbillet_cli plugins`](plugins.md) | Lists the plugins SketchBillet finds, and what's wrong with any that don't load |
| [`sketchbillet_cli demo`](demo.md) | Makes a sample part, to check SketchBillet works |
| [`sketchbillet_cli regress`](regress.md) | Runs geometry regression cases (for SketchBillet developers) |
| [`sketchbillet_cli --version`](version.md) | Prints the version |

The **modeling commands** that `sketchbillet_cli run` runs (add a box, cut a hole, ...)
have their own page: [Modeling commands](commands.md).

## Reading the examples

Lines starting with `$` are what you type; the lines under them are what
`sketchbillet_cli` prints. `...` stands for text that changes from run to run, such as a
time.

Numbers are in millimeters (mm), volumes in cubic millimeters (mm^3), masses in
grams (g). A finished body's line ends with its mass and material.

## Exit codes

| Code | Meaning |
| --- | --- |
| 0 | It worked |
| 1 | SketchBillet ran, but something failed: a step didn't build, a file couldn't be read, a plugin didn't load |
| 2 | The command line was wrong; `sketchbillet_cli` prints how to use it |
