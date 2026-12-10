# Reference parts

Phase 2's exit test: twenty real parts (brackets, enclosures, knobs and mounts),
with more added for each new kind of step since, that must model cleanly, and
keep modeling cleanly when an early sketch dimension changes. CTest runs each one as `reference.<name>` through
`tools/reference/check_parts.py`, which:

1. builds the part with `sketchbillet_cli run`, one command at a time, into `part.sb`;
2. fails on any step that isn't `ok`, and on any warning or error;
3. checks each volume in `expect` against its formula, worked out by hand;
4. makes the `change`, and checks every step and formula again with the changed numbers.

The formulas use the changed numbers, so a change that is ignored fails just like
one that breaks the part.

The build also makes each part into a sample design, `<build>/samples/<title>.sb`, for
the desktop app's **File > Open Sample** (`cmake/SbSamples.cmake`), so a part whose
steps fail breaks the app's build too.

The gallery page, [docs/user-guide/reference-parts.md](../../docs/user-guide/reference-parts.md),
is made from these files; `reference.gallery` fails if it's out of date. Each part's
picture is a `"part"` recipe in `docs/pictures.json`.

## File format

```json
{
  "title": "L bracket",
  "group": "Brackets",              // Brackets, Enclosures, Knobs or Mounts
  "order": 1,                       // its place in the group on the gallery page
  "about": "What it is, for a student.",
  "uses": ["sketch", "extrude"],    // the features it shows
  "picture_alt": "Words for the picture",
  "numbers": {"W": 60, "t": 5},     // the sizes the formulas use, in mm
  "steps": ["feature.add_sketch plane=xy name=BaseSketch", "..."],
  "expect": {"Base": "W*D*t"},      // step name: its volume in mm^3
  "change": {
    "command": "sketch.set_value sketch=BaseSketch constraint=Depth value=55",
    "numbers": {"D": 55},           // the numbers that change
    "about": "What the change does, for the gallery's Try line."
  },
  "show": "Bracket"                 // the step pictured
}
```

(The real files are plain JSON, without the comments.)

Formulas are Python expressions using the part's numbers, `pi`, `sqrt`, `sin`, `cos`,
`tan`, `asin`, `acos`, `atan`, `radians`, and these areas (mm^2):

| Helper | The area of |
| --- | --- |
| `seg(r, h)` | a circle's segment `h` deep: what a straight cut takes off a circle of radius `r` |
| `lens(r1, r2, d)` | where two circles `d` apart overlap |
| `band(r, a)` | a circle of radius `r` between `y = -a` and `y = a` |
| `rounding(r)` | what a rounding of radius `r` takes off a square corner (or adds to an inside one) |
| `bevel(c)` | what a 45-degree bevel `c` wide takes off a square corner |

A rounding or bevel round a circle is its area times the distance its middle travels
(Pappus's rule), e.g. `2*pi*(R - c/3)*bevel(c)` for a bevel on a disc's edge.

## Adding or changing a part

Face and edge numbers belong to the body you sketch on or pick from, and change
after each step. To find them, build the part so far and list a step's faces and
edges:

```bash
python3 tools/reference/check_parts.py --sketchbillet-cli <path> my-part --list StepName
```

Then work every formula out by hand, never from SketchBillet's own output, run
`cmake --preset <preset>` so CTest picks up a new file, rewrite the gallery with
`python3 tools/reference/check_parts.py --gallery docs/user-guide/reference-parts.md --write`,
and make the picture with `tools/docs/make_images.py ... ref-my-part`.

# Reference assemblies

Phase 4's test: assemblies in `assemblies/`, each built from scratch and checked
against values worked out by hand. CTest runs each one as
`reference.assembly.<name>` through `tools/reference/check_assemblies.py`, which:

1. runs its `commands` with `sketchbillet_cli`, in a folder of their own: each
   part's file, then the assembly. A command that fails, or a step that doesn't
   build, fails it;
2. lists the assembly with `open --components` and checks each component's
   place (`at`, mm) and which way its x and z face, the mass in all (g), and
   the warnings (a loop whose sides are some mm apart);
3. runs `check` and compares the overlapping pairs, and how much they overlap;
4. makes the `change`, and checks everything again with the changed numbers.

| Assembly | What it shows |
| --- | --- |
| `toy-car` | Tutorial 10: revolute axles flipped into holes with an offset, rigid wheels; turning an axle turns its wheels |
| `hinged-box` | Tutorial 11: parts made from bodies, a rigid pin, a hinge with limits; the lid's place as it turns about a line away from its origin |
| `three-joint-arm` | Three revolute joints in a chain: each link's place adds the angles before it |
| `four-bar-linkage` | A loop: its sides meet at the start (no warning), and after the crank alone turns they're a worked-out distance apart |

## File format

```json
{
  "title": "Toy car",
  "about": "What it is and what it shows.",
  "numbers": {"xf": 15, "off": 7, "a": 0},  // the sizes and angles the formulas use (mm, degrees)
  "commands": ["run --save Body.sb feature.add_box size=80,40,10", "..."],  // sketchbillet_cli arguments
  "assembly": "Car.sb",
  "expect": {
    "components": {"Axle 1": {"at": ["xf", "-off", "H/2"], "x": ["cos(radians(a))", "0", "sin(radians(a))"], "z": ["0", "1", "0"]}},
    "mass": "rho*(...)",                     // grams; rho is PLA's 1.24e-3 g/mm^3
    "overlaps": [{"between": ["Base 1", "Lid 1"], "volume": "..."}],  // or [] for none
    "warnings": [{"code": "joint.loop", "apart": "..."}]             // or [] (the default)
  },
  "change": {
    "command": "run --open Car.sb --save Car.sb joint.set joint=FrontAxle value=50",
    "numbers": {"a": 50},                   // the numbers that change
    "expect": {"warnings": ["..."]},       // anything expected that changes too (optional)
    "about": "What the change does."
  }
}
```

The formulas use the same helpers as the reference parts. Work them out from the
design, never from SketchBillet's output. Positions, masses and gaps are checked to
the 2 decimals `sketchbillet_cli` prints, directions to its 3 significant digits.
`tools/reference/test_check_assemblies.py` (`reference.assembly_checker`) checks how
the output is read.

# Reference drawings

Phase 4's drawings test: drawing sheets in `drawings/`, each made on a reference
part or assembly and checked against values worked out by hand. CTest runs each
one as `reference.drawing.<name>` through `tools/reference/check_drawings.py`,
which:

1. builds the reference part (its `steps`, into `part.sb`) or assembly (its
   `commands`), then runs the drawing's own `commands`. A command that fails
   fails it;
2. lists the sheets with `open --sheets` and checks each sheet's scale and the
   part it draws, its views (no more, no fewer), each view's size on the paper
   (mm), the text of each of its sizes (no more, no fewer), its balloons, and
   the parts list;
3. makes the `change`, and checks everything again with the changed numbers.

| Drawing | What it shows |
| --- | --- |
| `l-bracket` | Lengths, roundings (R) and counted holes (2x dia) on the views where they're true size, at 1:2; a deeper base makes two views deeper |
| `motor-plate` | Rounded corners and holes counted (4x), a sketch's radius, a section across the top view; a bigger bore changes one size |
| `flanged-spacer` | A turned part's sketch sizes, a section through its middle; a wider flange widens every view until it no longer fits at 2:1 |
| `toy-car` | Tutorial 12: the car pulled apart with balloons and the parts list, and a sheet for each part; bigger wheels change the car's sheet and the wheel's |

## File format

```json
{
  "title": "L bracket",
  "about": "What it shows.",
  "part": "l-bracket",                    // or "assembly": "toy-car"; its numbers come with it
  "file": "part.sb",                      // the design with the sheets: part.sb for a part
  "numbers": {"k": 2},                    // more numbers the formulas use (optional)
  "commands": ["run --open part.sb --save part.sb drawing.add_sheet projection=third paper=a4 date=2026-12-10"],
  "expect": {
    "sheets": {
      "Sheet 1": {
        "scale": "1:2",
        "part": "Wheel",                  // for an assembly's sheet for one of its parts (optional)
        "parts_list": [[1, "Body", 1]],   // item, part, count (optional)
        "views": {
          "Front": {
            "size": ["W*s", "H*s"],        // on the paper, mm; s is the sheet's scale. null for an iso view
            "how": "from Top, cut through", // what follows its side, from the start (optional)
            "sizes": {"Base.distance": "{t}", "Bracket.diameter": "2x dia {hd} through"},
            "balloons": [[1, "Body", "Body 1"]]   // item, part, component (optional)
          }
        }
      }
    }
  },
  "change": {
    "commands": ["run --open part.sb --save part.sb sketch.set_value sketch=BaseSketch constraint=Depth value=55"],
    "numbers": {"D": 55},                 // the numbers that change
    "expect": {"sheets": {"Sheet 1": {"scale": "1:1"}}},  // anything expected that changes too (optional)
    "about": "what the change does"
  }
}
```

A size's text is matched word for word, with each `{formula}` worked out and
compared with the number printed in its place, to the 2 decimals
`sketchbillet_cli` prints. Pin `projection`, `paper` and `date`, so the sheets
don't depend on the computer's country or today's date. To see what a drawing
prints while writing it, use
`python3 tools/reference/check_drawings.py --sketchbillet-cli <path> --show <name>`;
then work every value out by hand, never from that output.
`tools/reference/test_check_drawings.py` (`reference.drawing_checker`) checks how
the output is read.
