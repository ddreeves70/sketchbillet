# Dependencies

Every library, tool and service SketchBillet uses or plans to use: what it's for, its
license, where it stands today, and the long-term plan. **Any pull request that
adds, removes, upgrades or changes how SketchBillet uses a dependency updates this page**
(a CLAUDE.md rule), and the `docs.guides` test fails if a package in `vcpkg.json`
or a `FetchContent` download in CMake isn't listed here.

Last reviewed: Nov 4, 2026.

## License rules

SketchBillet's own code is Apache-2.0, free forever. A dependency must keep it that way:

| License kind | Examples | Allowed how |
| --- | --- | --- |
| Permissive | MIT, BSD, Apache-2.0, BSL-1.0, zlib, MPL-2.0 | Any way, including built into SketchBillet |
| LGPL | Qt, Open CASCADE, Qt ADS, PlaneGCS | Only as a **shared library** the user could swap for their own build, never copied into SketchBillet's code or linked statically |
| GPL | CalculiX, Doxygen, libdxfrw | Never linked into SketchBillet. Allowed as a **separate program** SketchBillet runs (CalculiX) or as a **build tool** that doesn't ship (Doxygen) |
| Commercial-only | Open CASCADE's paid DXF importer, Parasolid | Not used |

## In use

### Linked into SketchBillet

| Dependency | What SketchBillet uses it for | Used by | License | How we get it | Version | Long-term plan |
| --- | --- | --- | --- | --- | --- | --- |
| **Open CASCADE Technology (OCCT)** | The geometry kernel: boxes, cylinders, Booleans, meshing, STEP and STL export (an assembly's STEP through its XCAF document framework, the ApplicationFramework module), STEP import (with its shape healing), volumes. Also the 3D viewer (AIS/V3d) | `sb_kernel_occt`, `sb_view` | LGPL-2.1 with exception | vcpkg (`opencascade`); apt on Linux (`libocct-*-dev`) | vcpkg baseline; 7.6.3 from Ubuntu 24.04 | Stays the kernel. Hidden behind `IKernel`, so a second kernel could be added. The viewer part is a deliberate shortcut: replaced by SketchBillet's own renderer later (see "Planned") |
| **Qt 6** (Widgets, OpenGL Widgets, SVG, Network, Print Support) | The desktop app: windows, menus, panels, dialogs, the OpenGL surface the 3D view draws in, the SVG pictures on menu items and toolbar buttons, the https request of Help > Check for Updates (Qt's TLS plugin: the system's OpenSSL 3 on Linux, Schannel on Windows, Secure Transport on macOS), and printing drawings (the print window, and the printer, through the system's: CUPS on Linux and macOS, Windows' own) | `sketchbillet`, `sb_ui`, `sb_view`, panel plugins (Print Support: `sb.drawings`) | LGPL-3 | Qt's installer (Windows, Mac), `jurplel/install-qt-action` (CI), apt (`qt6-base-dev`, `qt6-svg-dev`) | Needs 6.4+; CI uses 6.8.3 | Stays. Always dynamically linked. Translations (Qt Linguist) when SketchBillet gets other languages |
| **Qt Advanced Docking System (ADS)** | Dockable, tabbed, floating panels and saved layouts | `sketchbillet` | LGPL-2.1 | CMake `FetchContent` (`qtads`), pinned commit; or an installed copy | v5.1.1 | Stays. Built as a shared library |
| **nlohmann/json** | Reading and writing the JSON inside `.sb` files and plugin manifests | `sb_io`, `sb_plugin` | MIT | vcpkg (`nlohmann-json`); apt | 3.x | Stays |
| **libzip** | The zip container of `.sb` files, and of exported 3MF files | `sb_io` | BSD-3-Clause | vcpkg (`libzip`, default features off); apt | 1.x | Stays |
| **zlib** | Compression for libzip | via libzip | zlib | vcpkg (pulled in by libzip); system | | Stays |
| **FreeType** | Fonts for labels OCCT draws (the view cube's FRONT, TOP, ...) | via OCCT | FreeType License (BSD-style) | vcpkg (pulled in by OCCT); system | | Stays while OCCT draws the view |
| **PlaneGCS** (from FreeCAD) | The sketch constraint solver: moves sketch geometry so its constraints are true, counts degrees of freedom, finds conflicting and repeated constraints | `sb_sketch_planegcs` (only), through SketchBillet's `ISketchSolver` | LGPL-2.1-or-later | A copy in `third_party/planegcs/`, built as its own **shared library** (`sb_planegcs`), with a few small changes listed in its README (no Boost, no FreeCAD headers) | FreeCAD commit `101dd78835` (Oct 28, 2026) | Stays, behind `ISketchSolver` so it can be replaced. Full B-spline support added in our copy (Phase 1) and offered back to FreeCAD |
| **Eigen** | Linear algebra for PlaneGCS (and later SketchBillet's own math) | `sb_planegcs` | MPL-2.0 (built with `EIGEN_MPL2_ONLY`, so no LGPL parts of Eigen are used) | vcpkg (`eigen3`); apt (`libeigen3-dev`) | 3.4 | Stays. Header-only |
| **OpenGL** (system) | 3D drawing | `sb_view` via OCCT and Qt | Part of the graphics driver | The computer's graphics driver | 2.1 or newer (4.1 core on macOS) | Replaced by the WebGPU renderer, which draws through Vulkan, Metal or Direct3D |

### Build, test and docs tools (not shipped)

| Tool | What for | License | How we get it | Long-term plan |
| --- | --- | --- | --- | --- |
| **CMake** | Build system | BSD-3-Clause | Installer, Homebrew, apt | Stays; needs 3.28+ |
| **Ninja** | Fast builds | Apache-2.0 | Installer, Homebrew, apt, CI action | Stays |
| **vcpkg** | Builds the C++ libraries the same way on every system | MIT | `git clone`, pinned by `builtin-baseline` in `vcpkg.json` | Stays. Bump the baseline on purpose, with a full CI run |
| **Compilers** | MSVC (Visual Studio 2022), Apple Clang (Xcode 15+), GCC 12+ / Clang 16+ | Various | Visual Studio, Xcode tools, apt | Stays. C++20 |
| **Catch2 v3** | Unit tests | BSL-1.0 | vcpkg (`catch2`); apt | Stays |
| **Doxygen** | API reference, and the `docs.api` test that every public item is documented | GPL-2.0 (tool only) | Installer, Homebrew, apt | Stays |
| **clang-format** | Code formatting (`.clang-format`) | Apache-2.0 with LLVM exception | LLVM, Visual Studio, apt | Stays. A CI format check could be added |
| **Python 3** | The docs checker (`tools/docs/check_docs.py`) and picture maker | PSF | python.org, system | Stays. Later also embedded in SketchBillet (see pybind11) |
| **NumPy, Matplotlib** | Rendering the guide's pictures from real designs (`tools/docs/render.py`) | BSD-3-Clause; Matplotlib license (PSF-style) | `pip` | Stays; only needed to remake pictures |
| **Xvfb, Mesa** | A virtual screen and software OpenGL, so CI on Linux can draw the 3D view (`view.gl` test, app screenshots, the `videos.*` tests and recording the tutorial videos) | MIT | apt (`xvfb`, `libgl1-mesa-dri`) | Stays |
| **FFmpeg** | Records and puts together the tutorial videos (`tools/videos/make_videos.py`), with its libx264 and libass | LGPL-2.1+, GPL-2.0+ with libx264 (tool only, never linked into SketchBillet) | apt (`ffmpeg`); on Windows `winget install Gyan.FFmpeg` | Stays; only needed to make the videos |
| **pypdf**, **ezdxf** | Read the drawings SketchBillet exports back, as other programs would: the PDF opens strictly with a page of each sheet's size and the title block's text, and the DXF audits without errors with the right lines and circles (`drawings.exports` test, `tools/drawings/check_exports.py`). SketchBillet's own PDF and DXF writers use no library | BSD-3-Clause; MIT | `pip`, pinned in CI (pypdf 6.17.0, ezdxf 1.4.5); the test is skipped without them | Stays: test tools only |
| **qpdf** | Checks the exported PDF's structure too, when it's installed (`qpdf --check`) | Apache-2.0 | apt (`qpdf`), Homebrew | Stays: optional test tool |
| **Pillow** | Draws the videos' title and end cards | HPND (MIT-style) | apt (`python3-pil`), `pip` (`py -m pip install pillow` on Windows) | Stays; only needed to make the videos |
| **GitHub Actions** | CI on Windows, macOS and Linux; actions `checkout`, `cache`, `upload-artifact`, `download-artifact`, `setup-python` (the same Python 3.12 everywhere, for the test tools above), `ilammy/msvc-dev-cmd`, `seanmiddleditch/gha-setup-ninja`, `jurplel/install-qt-action`; the `gh` command (GitHub CLI, on GitHub's runners) publishes installers and fetches main's load test results | Free for public repos; actions are MIT | GitHub | Stays. Pin actions to versions; move off Node 20 actions when GitHub requires it |
| **autoconf, automake, libtool, pkg-config** | Needed by vcpkg to build some ports on Linux and macOS | GPL tools (build only) | Homebrew, apt | Stays while vcpkg needs them |
| **WiX Toolset 5** | Makes the Windows `.msi` installer, through CPack (`cmake/SbPackaging.cmake`) | MS-RL (tool only; the `.msi` it makes isn't covered) | `dotnet tool install --global wix --version 5.0.2`, plus its UI extension | Stays. Chosen Nov 4, 2026: MSI is what school IT departments deploy |
| **CPack**, **macdeployqt**, **windeployqt** | Make the `.msi` and `.dmg`, and copy Qt into them | BSD-3-Clause (CMake); part of Qt's tools | With CMake and Qt | Stays |
| **linuxdeploy**, **linuxdeploy-plugin-qt** | Make the Linux AppImage: copy in Qt and the other libraries (`packaging/linux/make-appimage.sh`) | MIT | Downloaded from their GitHub releases by the script, pinned and checked by SHA-256 (1-alpha-20251107-1, 1-alpha-20250213-1) | Stays. Its AppImage runtime is MIT too |
| **Code signing** | Not yet: the installers aren't signed, so Windows and macOS warn the first time (docs/user-guide/install.md) | | | Windows: SignPath Foundation (free for open-source projects that build and sign in CI with a manual approval per release), or Azure Artifact Signing (about $9.99/month, US and Canada individuals), or a classic OV certificate (about $150–300/year; EV no longer worth the extra). macOS: Apple Developer Program, $99/year, needed to notarize. Linux: free. Cheapest: about $99/year |

### The website (sketchbillet.org, not part of the app)

Built from `website/` by `.github/workflows/website.yml`; see `website/README.md`. Versions are pinned in `website/package.json` and `website/package-lock.json`.

| Dependency | What for | License | How we get it | Long-term plan |
| --- | --- | --- | --- | --- |
| **React**, **React DOM** | The site's pages, built into plain HTML ahead of time | MIT | npm | Stays |
| **Vite**, **@vitejs/plugin-react** | Builds the site | MIT | npm | Stays |
| **TypeScript** | Type-checks the site's code | Apache-2.0 | npm | Stays |
| **markdown-it** | Turns the guides in `docs/` into web pages | MIT | npm | Stays |
| **Playwright** (with Chromium) | Prints the guides into one PDF, `sketchbillet-guides.pdf`, at every website build (`website/scripts/pdf.mjs`) | Apache-2.0 (Playwright); BSD-3-Clause and others (Chromium) | npm; Chromium from `npx playwright install` | Stays: only used to build the site, never part of the app |
| **github-slugger** | Gives headings the same `#links` GitHub does, so links between guides work on both | ISC | npm | Stays |
| **Barlow**, **Barlow Condensed**, **IBM Plex Mono** (`@fontsource/*`) | The site's fonts, served from the site itself, so no font service sees visitors | SIL Open Font License 1.1 | npm | Stays |
| **Node.js** | Runs the build | MIT | nodejs.org, `actions/setup-node` | Stays; needs 22+ |
| **GitHub Pages**, **GitHub Releases** | Pages hosts sketchbillet.org, Releases the installers it links to, and the app's update check reads the newest release (or preview tag) from GitHub's REST API, without a token (60 requests an hour per computer, far more than once a day); actions `setup-node`, `upload-pages-artifact`, `deploy-pages` | Free for public repos; actions are MIT | GitHub | Stays. sketchbillet.com forwards to it from the registrar |
| **`@types/*`** | Type information for React and Node | MIT | npm | Stays |

Every installer carries `packaging/THIRD-PARTY-NOTICES.txt` and the license texts in
`packaging/licenses/`, as the LGPL and the other licenses ask. Change that file
when a library is added to or removed from what ships.

## Planned

| Dependency | What it's for | When | License | Plan and open questions |
| --- | --- | --- | --- | --- |
| **pybind11** + embedded **CPython** | Python scripting, console, Python plugins; bindings generated from the command registry | Phase 5 | BSD-3-Clause; PSF | vcpkg (`pybind11`, `python3`). Ship Python with the installer |
| **lib3mf** | 3MF import and export for 3D printing | Not used | BSD-2-Clause | 3MF export is written by SketchBillet itself with libzip (it's a zip with XML in it; Nov 13, 2026), and 3MF import is read by SketchBillet itself too, in `sb_kernel` with its own unzip (stored and deflated files, RFC 1951; Nov 13, 2026), so the kernel library needs nothing but the standard library. lib3mf stays an option if slicers' files need more of 3MF than meshes, parts and placements |
| **Our own DXF reader** | Importing splines, lines and arcs from DXF (Inkscape, other CAD) | Phase 1 or 2 | Apache-2.0 (ours) | The common DXF libraries (libdxfrw, dxflib) are GPL, and OCCT's DXF importer is commercial, so we write a small reader for the entities we need |
| **Manifold** | Fast, robust mesh Booleans for the mesh workspace | Phase 6 | Apache-2.0 | vcpkg (`manifold`) |
| **Clipper2** | 2D polygon offsets for CAM toolpaths | Phase 6 | BSL-1.0 | vcpkg (`clipper2`) |
| **CalculiX** (`ccx`) | Finite-element strength simulation (FEA) | Phase 7 | GPL | **Decided Oct 24, 2026: a separate program, never built into SketchBillet.** SketchBillet writes CalculiX's input file, runs `ccx` and reads the results, so SketchBillet stays Apache-2.0. The installer may ship the `ccx` program with its license and an offer of its source. Practical work: building `ccx` for Windows and macOS (Fortran plus solver libraries; PARDISO isn't free, so use SPOOLES or similar) and turning its text errors into plain words. Uses the material strength numbers SketchBillet stores now. Have the exact license wording and the bundling checked before shipping |
| **SketchBillet's own renderer** on **WebGPU** (Dawn or wgpu-native) | Replaces OCCT's viewer: faster, large assemblies, and the same code for a web viewer | After v0.2 | Dawn BSD-3-Clause; wgpu-native MIT/Apache-2.0 | Rendering stays behind `sb_view`, so the swap doesn't touch the rest of SketchBillet. Choose Dawn or wgpu-native then |
| **OCCT compiled to WebAssembly** | The read-only web viewer | Later | LGPL-2.1 with exception | With the WebGPU renderer |

## Considered and not used

| What | Why not |
| --- | --- |
| **Crashpad**, **sentry-native** (crash reporting) | Decided Nov 13, 2026: SketchBillet writes its own small crash report (`apps/sketchbillet/CrashReport.h`, a page of code on each system's own crash hooks) and offers to open it as a GitHub issue the student reads before sending. No server, no account to run, and nothing sent by itself. Revisit if reports need full minidumps |
| libdxfrw, dxflib | GPL: can't be linked into Apache-2.0 SketchBillet |
| OCCT's DXF importer | Commercial add-on |
| FreeCAD's whole sketcher | Tied to FreeCAD's document model and GPL/LGPL code; we take only the solver (PlaneGCS) |
| Static linking of Qt or OCCT | LGPL: users must be able to swap the library |
| Boost (Graph) | PlaneGCS used it for one thing, finding which constraints affect each other. SketchBillet's copy does that with a few lines of its own, so SketchBillet doesn't need Boost (Oct 28, 2026) |

## Adding a dependency

1. Check the license against the rules above. When unsure, ask before writing code.
2. Prefer vcpkg; pin downloads to an exact commit or version.
3. Keep it behind a SketchBillet interface if SketchBillet might replace it (the kernel, the solver, the renderer).
4. Add it to this page, with what it's for, its license and the long-term plan.
5. Make sure CI still builds on all three systems.
