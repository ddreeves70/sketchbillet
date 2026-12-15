# sketchbillet_cli bench

Times a design: how long it takes to open, rebuild, save and export, how much
memory that takes, and which of its steps take longest. If a design feels slow,
this shows where the time goes, and its numbers are what to send us when you
tell us about it.

```text
sketchbillet_cli bench <file.sb> [--repeat <n>] [--slowest <n>]
```

| Option | Meaning |
| --- | --- |
| `<file.sb>` | The design to time: a part or an assembly |
| `--repeat <n>` | Rebuild it `n` times (1 to 1000) and give the fastest. Times vary a little from run to run, so 3 or 5 gives steadier numbers. Starts at 1 |
| `--slowest <n>` | How many of the slowest steps to list (0 to 1000). Starts at 5; 0 lists none |

It prints a line for each thing it timed, in seconds:

| Line | Meaning |
| --- | --- |
| `Tag: a part with 3 steps and 1 body` | The design: a part's steps and bodies, or an assembly's parts and components |
| `open` | Reading the file |
| `rebuild` | Building every step from the start, the way `open` does |
| `rebuild again` | Rebuilding when nothing changed: every step is reused, so this should be close to 0 s |
| `save` | Writing the file, and how big it is (KB) |
| `export STEP`, `export 3MF` | Writing the design for another CAD program, or a slicer. For a part with more than one body, each of its bodies; for an assembly, the whole assembly |
| `drawings` | Laying out every drawing sheet and writing them as a PDF, if the design has any |
| `most memory` | The most memory SketchBillet used for all of that (MB) |
| `Slowest steps:` | The steps that took longest to rebuild, slowest first, each with its time and its share of the rebuild. In an assembly, a part's step is named with its part first, like `Wheel: Cylinder1` |

A step's share leaves out the time spent between steps (checking, naming faces),
so the shares add up to a bit less than 100%.

Nothing it writes is kept: `save` and the exports go to files that are deleted
afterwards, and your design isn't changed.

It exits with 0 when it timed the design, 1 if the design can't be opened, and 2
for a mistake in how it was typed.

## Examples

Times are different on every computer and every run, so in these examples
`...` stands for a number. Time the demo tag:

<!-- cli-example -->
```console
$ sketchbillet_cli demo tag.sb
wrote tag.sb
$ sketchbillet_cli bench tag.sb
Demo tag: a part with 3 steps and 1 body
  open ... s
  rebuild ... s
  rebuild again ... s  nothing changed, so every step is reused
  save ... s  1.6 KB
  export STEP ... s
  export 3MF ... s
  most memory ... MB
Slowest steps:
...
```

Rebuild it 5 times for a steadier number, and list only the slowest step:

<!-- cli-example -->
```console
$ sketchbillet_cli bench tag.sb --repeat 5 --slowest 1
Demo tag: a part with 3 steps and 1 body
  open ... s
  rebuild ... s  the fastest of 5
  rebuild again ... s  nothing changed, so every step is reused
  save ... s  1.6 KB
  export STEP ... s
  export 3MF ... s
  most memory ... MB
Slowest steps:
  ... s ... %
```

An assembly with a drawing (the car from [`parts`](parts.md)):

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
...
$ sketchbillet_cli run --open Car.sb --save Car.sb --projection third drawing.add_sheet paper=a4 date=2026-12-15
...
$ sketchbillet_cli bench Car.sb --slowest 0
Car: an assembly of 2 parts and 5 components
  open ... s
  rebuild ... s
  rebuild again ... s  nothing changed, so every step is reused
  save ... s  ... KB
  export STEP ... s  the whole assembly
  export 3MF ... s  the whole assembly
  drawings ... s  1 sheet, laid out and written as a PDF
  most memory ... MB
```

## What to do about a slow design

- **One step takes most of the time:** that step is the one to look at. A
  [fillet](../user-guide/fillet-chamfer.md) on many edges, or a
  [pattern](../user-guide/patterns.md) with many copies, is often it.
- **`rebuild` is slow but no step stands out:** the design has many steps that
  each take a little. Changing a step near the end only rebuilds the steps
  after it, so that stays quick.
- **`rebuild again` isn't close to 0 s:** that's a bug. Please tell us, with the
  file.

## Errors

<!-- cli-example exit=2 -->
```console
$ sketchbillet_cli bench tag.sb --repeat 0
error: --repeat 0 isn't a whole number from 1 to 1000. It's how many times to rebuild; try --repeat 3.
```

<!-- cli-example exit=1 -->
```console
$ sketchbillet_cli bench missing.sb
error [file.cant_read]: SketchBillet couldn't open missing.sb. Check that the file is still there and that you're allowed to open it.
```
