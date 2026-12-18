# Geometry regression corpus

Each `.json` file here is one reference part. CTest runs every case through
`sketchbillet_cli regress`, on every platform in CI. A case builds a shape from simple steps
and checks the result against recorded values, so any change in kernel behavior
(an OCCT upgrade, a new feature, an AI-written refactor) shows up as a failing case.

## Running

```bash
sketchbillet_cli regress tests/corpus              # all cases
sketchbillet_cli regress tests/corpus/keychain-tag.json
ctest --preset <preset> -R corpus        # through CTest
```

Each case is built twice and must give identical results (kernel operations must be
deterministic).

## Case format

```json
{
  "name": "keychain-tag",
  "description": "What the case covers and why it matters.",
  "steps": [
    { "id": "plate", "op": "box", "corner": [0, 0, 0], "size": [60, 30, 4] },
    { "id": "hole", "op": "cylinder", "base": [9, 15, -1], "axis": [0, 0, 1], "radius": 2.5, "height": 6 },
    { "id": "tag", "op": "cut", "a": "plate", "b": "hole" }
  ],
  "result": "tag",
  "expect": {
    "valid": true,
    "volume": 7121.460184,
    "area": 4343.561945,
    "bounds": [[0, 0, 0], [60, 30, 4]],
    "solids": 1, "faces": 7, "edges": 15, "vertices": 10,
    "tolerance": { "relative": 1e-6, "length": 1e-5 }
  }
}
```

- **Steps:** `box` (`corner`, `size`), `cylinder` (`base`, `axis`, `radius`, `height`),
  `union`, `cut`, `intersect` (`a`, `b` are earlier step ids), `unite` (`shapes`, a
  list of earlier step ids, joined all at once), `move` (`body`, an
  earlier step id; `by`, `turn` in degrees, `axis`, `about`), `face` (`plane`:
  `origin`, `x`, `y`, default the ground; `outer` and optional `holes`: lists of edges,
  each `{"line": [[x, y], [x, y]]}`, `{"arc": {"center": [x, y], "radius": r, "from":
  degrees, "to": degrees}}`, `{"circle": {"center": [x, y], "radius": r}}` or
  `{"spline": {"poles": [[x, y], ...], "degree": 3, "weights": [...], "closed": false}}`
  (degree, weights and closed are optional; knots are spread evenly), with
  `"reversed": true` for an edge the loop runs backwards), `extrude` (`face`, an
  earlier step id; `by`, the direction and distance), `shell` (`body`; `faces`, the face numbers to leave open, from 0 in
  elements() order; `thickness` mm), `draft` (`body`; `faces`, the face numbers to tilt, from 0 in elements()
  order; `angle` degrees; `pull`, default 0, 0, 1; `neutral`, a point on the neutral plane, default 0, 0, 0),
  `thread` (`body`; `face`, the round face's number, from 0 in elements() order; `diameter` and `pitch`
  mm; `length` mm, default the whole face; `fit` mm, default 0; `hand`, `"left"` for a left-handed one;
  `profile`: `"iso"` (default), `"square"` or `"round"`),
  `mirror` (`body`, an earlier step id; `about`, a point on the plane, default 0, 0, 0;
  `normal`, the direction square to the plane), `step` (`file`: a STEP file to read,
  from the case's folder, like `files/keychain-tag.step`), `stl` and `3mf` (`file`: a
  mesh file to make a solid of; for `stl`, `unit`: mm per number, default 1), `revolve` (`face`; `about`, a
  point on the line, default 0, 0, 0; `axis`, its direction; `angle` in degrees,
  default 360), `sweep` (`face`; `path`, pieces like a face's outline, in order along it; `plane`, the
  plane they're drawn in, like a face's, default the ground; `closed`, true for a ring), `helix` (`face`;
  `about`, a point on its axis, default 0, 0, 0; `axis`, its direction, default 0, 0, 1; `pitch`, mm
  per turn; `turns`; `hand`, `"left"` for a left-handed one), `loft` (`sections`: in order, each an
  earlier step id of a face, or a point `[x, y, z]` for a pointed end; `sides`: `"straight"` or
  `"smooth"`, default smooth), `rib` (`body`; `path` and `plane`, the line, like a sweep's; `front`
  and `back`, mm out of the plane, default 2 each; `grow`: `"auto"` (default), `"left"`, `"right"` or
  `"both"`), and `fillet`
  (`radius`) and
  `chamfer` (`distance`) with `body`, an earlier step id, and `edges`, a list of
  points: each the middle of one edge (within 1e-6 mm), so a case doesn't depend on
  the kernel's edge order. Lengths are in mm.
- **`result`:** which step to measure; defaults to the last step.
- **`measure`:** optional distances to check on the result: a list of
  `{"a": ..., "b": ...}`, each element `{"face": [x, y, z]}`, `{"edge": ...}` or
  `{"point": ...}`, found by where its middle is (within 1e-6 mm), like fillet
  edges. They're recorded as `distances` in `expect`, in the same order, and
  checked with the `length` tolerance.
- **`views`:** optional drawing views of the result (IKernel::project()): a list of
  `{"look": [x, y, z], "up": [x, y, z]}`, the way the view looks and which way is up
  on the paper (default z), with `"smooth": true` to add smooth edges. Each is
  recorded in `expect` as `views`, in the same order: for its `visible` and its
  `hidden` lines, how many are `lines`, `arcs`, `circles` and `polylines` (checked
  exactly) and their `length` in all (mm), and the `size` of the box around them on
  the paper (mm), both checked with the `length` tolerance. Work these out by hand:
  a box's front view is its width and height, a hole seen side-on two hidden lines.
- **`expect`:** only the keys present are checked. Use `"error": "<code>"` for cases that
  must fail with a specific diagnostic.
- **`tolerance`:** optional. `relative` applies to volume and area, `length` (mm) to bounds.
  Topology counts and `valid` must match exactly.

## Adding a case

1. Write the file with `name`, `description` and `steps` (no `expect`).
2. Record the results: `sketchbillet_cli regress --update tests/corpus/<name>.json`.
3. **Check the recorded values by hand** (volume against a formula, face counts against
   a sketch). The corpus is only useful if what it records is right.
4. Re-run CMake configure so CTest picks up the new file, then commit.

When a kernel change alters results on purpose, run `--update` on the affected cases,
review the diff in each file, and explain the change in the commit message.

**Curved and free-form parts need values worked out without SketchBillet.** Recording
SketchBillet's own output and calling it checked is how a wrong number gets into the
corpus: two spline cases kept OCCT's slightly wrong surface areas until Oct 31,
2026, when the spline cases' values were worked out separately (the B-splines
evaluated with SciPy, areas by Green's theorem, lengths by adaptive integration
per knot span, extremes refined from samples) and compared. Say in the case's
`description` how its numbers were checked.
