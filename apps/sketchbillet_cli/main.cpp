// sketchbillet_cli: headless tool for scripting, smoke tests and the geometry regression corpus.
//
//   sketchbillet_cli --version
//   sketchbillet_cli demo <out.stl|out.3mf|out.step|out.sb> box with a hole, as a toolchain smoke test
//   sketchbillet_cli open <file.sb> [--export out [--step name]]  open a design, rebuild it, report each step
//   sketchbillet_cli open <file.sb> --sketch <name>               ... and list a sketch, solved
//   sketchbillet_cli open <file.sb> --components                  ... and list an assembly's components
//   sketchbillet_cli open <file.sb> --exploded <view>             ... and where an exploded view moves them
//   sketchbillet_cli open <file.sb> --sheets                      ... and list its drawing sheets
//   sketchbillet_cli open <file.sb> --export out.pdf|out.dxf [--sheet <name>] [--view <side>]  ... a drawing
//   sketchbillet_cli open <file.sb> --edges|--faces|--points <name>  ... and list a body's edges, faces
//                                       or points, numbered
//   sketchbillet_cli check <file.sb> [--step <name>] [--min-wall <mm>]  check a part is ready to 3D print
//   sketchbillet_cli check <assembly.sb> [--overlaps]                  check no components overlap
//   sketchbillet_cli measure <file.sb> <name> face|edge|point <n> [<name> face|edge|point <n>]
//     (in an assembly, <name> is a component: "Wheel 1", or "Wheel 1:Hub" for one of its bodies)
//                                       measure one face, edge or point, or between two
//   sketchbillet_cli parts <assembly.sb> [--csv <out.csv>]  list an assembly's parts: how many, material,
//   mass sketchbillet_cli materials [<file.sb>]      list materials (SketchBillet's own, and a design's)
//   sketchbillet_cli regress [--update] <case|dir>... run regression cases (see tests/corpus/README.md)
//   sketchbillet_cli plugins [--plugins <folder>]... [--slow-start-ms <n>] [--strict]  list plugins, their
//                                       commands, services, problems and warnings
//   sketchbillet_cli help [--plugins <folder>]... [<command>]  list commands, or describe one
//   sketchbillet_cli run [--plugins <folder>]... [--open in.sb] [--save out.sb] [--part name] <command>
//   [name=value]...

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Bench.h"
#include "Drawings.h"
#include "Plugins.h"
#include "Regression.h"
#include "sb/core/Version.h"
#include "sb/io/AssemblyStep.h"
#include "sb/io/SketchBilletFile.h"
#include "sb/io/ThreeMf.h"
#include "sb/kernel_occt/OcctKernel.h"
#include "sb/model/Commands.h"
#include "sb/model/Document.h"
#include "sb/model/Measure.h"
#include "sb/model/Overlaps.h"
#include "sb/model/PartsList.h"
#include "sb/model/PrintCheck.h"
#include "sb/sketch/Profiles.h"
#include "sb/sketch_planegcs/PlaneGcsSolver.h"

namespace {

int usage() {
    std::puts(
        "usage: sketchbillet_cli --version\n"
        "       sketchbillet_cli demo <out.stl|out.3mf|out.step|out.sb>\n"
        "       sketchbillet_cli open <file.sb> [--export <out.stl|out.3mf|out.step> [--step <name>]]\n"
        "       sketchbillet_cli open <file.sb> --sketch <name>\n"
        "       sketchbillet_cli open <file.sb> --edges <name>\n"
        "       sketchbillet_cli open <file.sb> --faces <name>\n"
        "       sketchbillet_cli open <file.sb> --points <name>\n"
        "       sketchbillet_cli open <file.sb> --components\n"
        "       sketchbillet_cli open <file.sb> --exploded <view>\n"
        "       sketchbillet_cli open <file.sb> --sheets\n"
        "       sketchbillet_cli open <file.sb> --export <out.pdf|out.dxf> [--sheet <name>] [--view <side>]\n"
        "       sketchbillet_cli check <file.sb> [--step <name>] [--min-wall <mm>]\n"
        "       sketchbillet_cli check <assembly.sb> [--overlaps]\n"
        "       sketchbillet_cli measure <file.sb> <name> face|edge|point <n> [<name> face|edge|point <n>]\n"
        "       sketchbillet_cli parts <assembly.sb> [--csv <out.csv>] [--export <out.3mf>]\n"
        "       sketchbillet_cli materials [<file.sb>]\n"
        "       sketchbillet_cli bench <file.sb> [--repeat <n>] [--slowest <n>]\n"
        "       sketchbillet_cli regress [--update] <case.json|folder>...\n"
        "       sketchbillet_cli plugins [--plugins <folder>]... [--slow-start-ms <n>] [--strict]\n"
        "       sketchbillet_cli help [--plugins <folder>]... [<command>]\n"
        "       sketchbillet_cli run [--plugins <folder>]... [--open <in.sb>] [--save <out.sb>] [--part "
        "<name>] [--projection third|first] <command> "
        "[name=value]...");
    return 2;
}

// Problems, each with how bad it is, as `run` prints them. A step's go under it,
// indented.
void printIssues(const sb::Diagnostics& issues, const char* indent = "") {
    for (const auto& d : issues) {
        const char* kind = d.severity == sb::Severity::Error     ? "error"
                           : d.severity == sb::Severity::Warning ? "warning"
                                                                 : "note";
        std::fprintf(stderr, "%s%s [%s]: %s", indent, kind, d.code.c_str(), d.message.c_str());
        if (!d.detail.empty()) std::fprintf(stderr, " (%s)", d.detail.c_str());
        std::fprintf(stderr, "\n");
    }
}

bool isThreeMf(const std::filesystem::path& out) {
    std::string ext = out.extension().string();
    for (auto& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return ext == ".3mf";
}

sb::kernel::ExportFormat formatFor(const std::filesystem::path& out) {
    const auto ext = out.extension().string();
    return (ext == ".step" || ext == ".stp") ? sb::kernel::ExportFormat::Step : sb::kernel::ExportFormat::Stl;
}

// The demo part as a design: Plate, Hole, then Tag = Plate cut Hole.
int demoSketchBillet(const std::filesystem::path& out) {
    using namespace sb;
    model::Document doc(model::DocKind::Part, "Demo tag");
    auto plate = std::make_unique<model::BoxFeature>("Plate", kernel::Vec3{0, 0, 0}, kernel::Vec3{60, 30, 4});
    auto hole = std::make_unique<model::CylinderFeature>("Hole", kernel::Vec3{9, 15, -1},
                                                         kernel::Vec3{0, 0, 1}, 2.5, 6);
    auto tag = std::make_unique<model::BooleanFeature>("Tag", kernel::BoolOp::Cut, plate->id(), hole->id());
    std::vector<std::unique_ptr<model::Feature>> steps;
    steps.push_back(std::move(plate));
    steps.push_back(std::move(hole));
    steps.push_back(std::move(tag));
    for (auto& f : steps) {
        if (auto issues = doc.execute(std::make_unique<model::AddFeatureCommand>(std::move(f)));
            !issues.empty()) {
            printIssues(issues);
            return 1;
        }
    }
    if (auto issues = io::saveFile(doc, out); !issues.empty()) {
        printIssues(issues);
        return 1;
    }
    std::printf("wrote %s\n", out.string().c_str());
    return 0;
}

const char* statusName(sb::model::FeatureStatus s) {
    switch (s) {
        case sb::model::FeatureStatus::Ok:
            return "ok";
        case sb::model::FeatureStatus::Failed:
            return "failed";
        case sb::model::FeatureStatus::Blocked:
            return "blocked";
        case sb::model::FeatureStatus::Suppressed:
            return "off";
        case sb::model::FeatureStatus::RolledBack:
            return "rolled back";
    }
    return "?";
}

// A number for printing: 2 decimals, and never "-0.00".
std::string mm(double v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.2f", std::abs(v) < 0.005 ? 0.0 : v);
    return buf;
}

// A length for printing, in the design's unit: as many decimals as the unit
// shows (2 for mm), and never "-0".
std::string length(double v, sb::LengthUnit unit) {
    const int decimals = sb::unitDecimals(unit);
    const double shown = sb::toUnit(v, unit);
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.*f", decimals,
                  std::abs(shown) < 0.5 * std::pow(10.0, -decimals) ? 0.0 : shown);
    return buf;
}

// Lists a sketch: each entity where the solver put it, then each constraint.
// Lengths are in the design's unit.
void printSketch(const sb::model::Document& doc, const sb::model::SketchFeature& step,
                 const sb::model::FeatureResult& result, sb::LengthUnit unit) {
    auto xy = [unit](sb::sketch::Point2 p) { return length(p.x, unit) + ", " + length(p.y, unit); };
    const std::string symbol(sb::unitSymbol(unit));
    namespace ks = sb::sketch;
    const auto& drawn = step.sketch();
    const auto* solved = result.sketch.get();
    const ks::Sketch shown{solved && solved->ok() ? solved->entities : drawn.entities, drawn.constraints};
    std::string plane = step.plane() == sb::model::SketchPlane::XY   ? "XY plane"
                        : step.plane() == sb::model::SketchPlane::XZ ? "XZ plane"
                                                                     : "YZ plane";
    if (step.face())
        plane = "on " + sb::model::describeElement(doc, sb::kernel::TopoKind::Face, step.face()->face.name);
    std::string state = "not solved";
    if (solved && solved->ok()) {
        state = solved->freedom == 0 ? "fully constrained"
                                     : "free to move " + std::to_string(solved->freedom) +
                                           (solved->freedom == 1 ? " way" : " ways");
    } else if (solved && solved->status == ks::SolveStatus::Conflicting) {
        state = "constraints conflict";
    }
    std::printf("%s (%s): %s\n", step.name().c_str(), plane.c_str(), state.c_str());
    for (const auto& e : shown.entities) {
        std::string what;
        if (const auto* p = std::get_if<ks::PointShape>(&e.shape)) {
            what = "point   " + xy(p->at);
        } else if (const auto* l = std::get_if<ks::LineShape>(&e.shape)) {
            what = "line    " + xy(l->start) + " to " + xy(l->end);
        } else if (const auto* c = std::get_if<ks::CircleShape>(&e.shape)) {
            what = "circle  center " + xy(c->center) + "  radius " + length(c->radius, unit);
        } else if (const auto* sp = std::get_if<ks::SplineShape>(&e.shape)) {
            // "spline  degree 3, open  poles 0.00, 0.00 / 0.00, 30.00 / ..."
            std::string poles;
            for (const auto& pole : sp->poles) poles += (poles.empty() ? "" : " / ") + xy(pole);
            what = "spline  degree " + std::to_string(sp->degree) + (sp->closed ? ", closed" : ", open") +
                   "  poles " + poles;
            if (!sp->weights.empty()) {
                std::string w;
                for (double x : sp->weights) w += (w.empty() ? "" : ", ") + mm(x);
                what += "  weights " + w;
            }
        } else if (const auto* a = std::get_if<ks::ArcShape>(&e.shape)) {
            what = "arc     center " + xy(a->center) + "  radius " + length(a->radius, unit) + "  from " +
                   mm(a->startAngle * 180 / std::numbers::pi) + " to " +
                   mm(a->endAngle * 180 / std::numbers::pi) + " degrees";
        }
        std::printf("  %-14s %s%s\n", e.name.c_str(), what.c_str(), e.construction ? "  (construction)" : "");
    }
    auto has = [](const std::vector<sb::ConstraintId>& ids, const sb::ConstraintId& id) {
        return std::find(ids.begin(), ids.end(), id) != ids.end();
    };
    for (const auto& c : shown.constraints) {
        std::string on;
        auto add = [&on](const std::string& part) { on += (on.empty() ? "" : ", ") + part; };
        for (const auto& p : c.points) {
            const auto* e = shown.find(p.entity);
            const std::string role = ks::pointKey(p);
            add((e ? e->name : "?") + (role.empty() ? "" : "." + role));
        }
        for (const auto& id : c.entities) {
            const auto* e = shown.find(id);
            add(e ? e->name : "?");
        }
        std::string value;
        if (c.kind == ks::ConstraintKind::Angle) {
            value = "  " + mm(c.value * 180 / std::numbers::pi) + " degrees";
        } else if (ks::isDimension(c.kind)) {
            value = "  " + length(c.value, unit) + " " + symbol;
        }
        if (!c.expression.empty()) value += " = " + c.expression;
        std::string note;
        if (solved && has(solved->conflicting, c.id)) note = "  (conflicts)";
        if (solved && has(solved->redundant, c.id)) note = "  (repeats another)";
        std::printf("  %-14s %-19s %s%s%s\n", c.name.c_str(), std::string(ks::kindKey(c.kind)).c_str(),
                    on.c_str(), value.c_str(), note.c_str());
    }
    // Closed shapes (what extrude will use), and ends that aren't joined yet.
    const bool anyEdges = std::any_of(shown.entities.begin(), shown.entities.end(), [](const ks::Entity& e) {
        return !e.construction && !std::holds_alternative<ks::PointShape>(e.shape);
    });
    if (!anyEdges) return;
    const auto found = ks::findProfiles(shown);
    auto names = [&](const ks::Loop& loop) {
        std::string out;
        for (const auto& e : loop.edges) {
            const auto* x = shown.find(e.entity);
            out += (out.empty() ? "" : ", ") + (x ? x->name : "?");
        }
        return out;
    };
    std::printf("closed shapes: %zu\n", found.shapes.size());
    for (std::size_t i = 0; i < found.shapes.size(); ++i) {
        const auto& p = found.shapes[i];
        std::string holes;
        for (const auto& h : p.holes) holes += (holes.empty() ? "  holes: " : "; ") + names(h);
        const double per = sb::mmPerUnit(unit);
        std::printf("  shape %zu  %s  area %.2f %s^2%s\n", i + 1, names(p.outer).c_str(),
                    p.area() / (per * per), symbol.c_str(), holes.c_str());
    }
    if (!found.openEnds.empty()) {
        std::string ends;
        for (const auto& r : found.openEnds) {
            const auto* x = shown.find(r.entity);
            ends += (ends.empty() ? "" : ", ") + (x ? x->name : "?") + "." + ks::pointKey(r);
        }
        std::printf("open ends: %s\n", ends.c_str());
    }
    for (const auto& d : found.issues) std::printf("warning [%s]: %s\n", d.code.c_str(), d.message.c_str());
}

const char* geomWord(sb::kernel::GeomKind g) {
    using G = sb::kernel::GeomKind;
    switch (g) {
        case G::Plane:
            return "flat";
        case G::Cylinder:
            return "cylinder";
        case G::Cone:
            return "cone";
        case G::Sphere:
            return "ball";
        case G::Torus:
            return "ring";
        case G::Line:
            return "line";
        case G::Circle:
            return "circle";
        case G::Ellipse:
            return "ellipse";
        case G::Spline:
            return "spline";
        case G::Point:
            return "point";
        case G::Other:
            return "curved";
    }
    return "?";
}

// Lists a body's edges, faces or points, numbered from 1 in listing order (bottom
// to top, front to back, left to right), as feature.add_fillet's edges= and
// measure take them.
void printElements(const sb::model::Document& doc, const sb::model::Feature& step,
                   const sb::model::ShapeNames& names, sb::kernel::TopoKind kind) {
    const auto unit = doc.lengthUnit();
    const std::string symbol(sb::unitSymbol(unit));
    const bool faces = kind == sb::kernel::TopoKind::Face;
    const bool points = kind == sb::kernel::TopoKind::Vertex;
    const auto& infos = names.elements.of(kind);
    std::printf("%s of %s: %zu\n",
                faces    ? "faces"
                : points ? "points"
                         : "edges",
                step.name().c_str(), infos.size());
    const auto order = sb::model::listingOrder(names.elements, kind);
    for (std::size_t i = 0; i < order.size(); ++i) {
        const auto k = static_cast<std::size_t>(order[i]);
        const auto& e = infos[k];
        const double per = sb::mmPerUnit(unit);
        const std::string size = points  ? std::string()
                                 : faces ? mm(e.size / (per * per)) + " " + symbol + "^2"
                                         : length(e.size, unit) + " " + symbol;
        std::printf("  %2zu  %-8s %14s  at %s,%s,%s  %s\n", i + 1, geomWord(e.geom), size.c_str(),
                    length(e.center.x, unit).c_str(), length(e.center.y, unit).c_str(),
                    length(e.center.z, unit).c_str(),
                    sb::model::describeElement(doc, kind, names.of(kind)[k]).c_str());
    }
}

// Opens a design, rebuilds it and prints one line per step. Returns 1 if the
// file can't be opened or any active step fails.
int openDesign(int argc, char** argv) {
    const bool exporting = argc >= 5 && std::string_view(argv[3]) == "--export";
    const bool oneStep = argc == 7 && exporting && std::string_view(argv[5]) == "--step";
    const bool showSketch = argc == 5 && std::string_view(argv[3]) == "--sketch";
    const bool showEdges = argc == 5 && std::string_view(argv[3]) == "--edges";
    const bool showFaces = argc == 5 && std::string_view(argv[3]) == "--faces";
    const bool showPoints = argc == 5 && std::string_view(argv[3]) == "--points";
    const bool showComponents = argc == 4 && std::string_view(argv[3]) == "--components";
    const bool showExploded = argc == 5 && std::string_view(argv[3]) == "--exploded";
    const bool showSheets = argc == 4 && std::string_view(argv[3]) == "--sheets";
    // A drawing: --export out.pdf|out.dxf [--sheet <name>] [--view <side>].
    const bool drawingOut = exporting && sb::cli::isDrawingFile(argv[4]);
    std::string sheetName, viewSide;
    bool drawingArgsOk = drawingOut && (argc - 5) % 2 == 0;
    for (int i = 5; drawingArgsOk && i + 1 < argc; i += 2) {
        const std::string_view flag = argv[i];
        if (flag == "--sheet")
            sheetName = argv[i + 1];
        else if (flag == "--view")
            viewSide = argv[i + 1];
        else
            drawingArgsOk = false;
    }
    if (argc != 3 && !showSheets && !(argc == 5 && exporting) && !oneStep && !showSketch && !showEdges &&
        !showFaces && !showPoints && !showComponents && !showExploded && !drawingArgsOk) {
        return usage();
    }
    auto opened = sb::io::openFile(argv[2]);
    if (!opened.ok()) {
        printIssues(opened.issues);
        return 1;
    }
    printIssues(opened.notes);  // an assembly's linked parts: updated, moved or not found
    const auto& doc = *opened.document;
    auto kernel = sb::kernel::makeOcctKernel();
    auto solver = sb::sketch::makePlaneGcsSolver();
    const auto report = doc.regenerate(*kernel, solver.get());

    // An assembly: its components and parts. Its steps are in its parts.
    if (doc.kind() == sb::model::DocKind::Assembly) {
        const bool listing = showEdges || showFaces || showPoints;
        if (drawingOut) {
            if (!sb::cli::printAssembly(doc, report, *kernel, false)) return 1;
            return sb::cli::exportDrawing(doc, report, *kernel, argv[4], sheetName, viewSide);
        }
        if (exporting && !oneStep) {
            // The whole assembly, put together: each part once, a copy where each component is.
            const std::filesystem::path out = argv[4];
            const bool step = !isThreeMf(out) && formatFor(out) == sb::kernel::ExportFormat::Step;
            if (!isThreeMf(out) && !step) {
                std::fprintf(stderr,
                             "error: %s is an assembly, and an STL file holds only one shape, with no names "
                             "or copies. Use a name ending in .3mf (for a slicer) or .step (for another CAD "
                             "program), or export one part at a time from its own file.\n",
                             doc.name().c_str());
                return 1;
            }
            if (!sb::cli::printAssembly(doc, report, *kernel, false)) return 1;
            if (auto issues = step ? sb::io::exportAssemblyStep(doc, report, *kernel, out)
                                   : sb::io::exportAssembly3mf(doc, report, *kernel,
                                                               sb::io::AssemblyLayout::Assembled, out);
                !issues.empty()) {
                printIssues(issues);
                return 1;
            }
            std::printf("wrote %s\n", out.string().c_str());
            return 0;
        }
        if (argc != 3 && !showComponents && !listing && !showExploded && !showSheets) {
            std::fprintf(stderr,
                         "error: %s is an assembly. List it with --components or --exploded, a "
                         "component's edges, faces or points with --edges \"Wheel 1\", or export it "
                         "with --export %s.step; listing its sketches comes in a later version.\n",
                         doc.name().c_str(), doc.name().c_str());
            return 1;
        }
        const bool ok = sb::cli::printAssembly(doc, report, *kernel, showComponents);
        if (showSheets)
            sb::cli::printSheets(doc, report, *kernel);
        else
            sb::cli::printDrawingsLine(doc);
        if (showExploded) {
            // Where an exploded view draws each component it moves.
            const auto* view = doc.findExplodedView(std::string_view(argv[4]));
            if (!view) {
                std::string names;
                for (const auto& v : doc.explodedViews()) names += (names.empty() ? "" : ", ") + v.name;
                std::fprintf(stderr, "error: %s has no exploded view called %s.%s\n", doc.name().c_str(),
                             argv[4],
                             names.empty() ? " It has none yet: add one with explode.add."
                                           : (" Its exploded views are: " + names + ".").c_str());
                return 1;
            }
            std::printf("In %s:\n", view->name.c_str());
            for (const auto& c : doc.components()) {
                const auto path = sb::model::explodePath(*view, c.id);
                if (path.size() < 2) continue;
                const auto* placed = report.placementOf(c.id);
                auto at = (placed ? *placed : c.placement).origin;
                const auto& by = path.back();
                at = {at.x + by.x, at.y + by.y, at.z + by.z};
                std::printf("  %-12s at %s (moved %s)\n", c.name.c_str(),
                            sb::cli::pointText(at, doc.lengthUnit(), true).c_str(),
                            sb::cli::pointText(by, doc.lengthUnit(), true).c_str());
            }
        }
        if (listing) {
            // A component's body: "Wheel 1", or "Wheel 1:Hub" for one of several.
            const std::string which = argv[4];
            const auto colon = which.find(':');
            std::string why;
            const auto found = sb::cli::componentBody(
                doc, report, which.substr(0, colon),
                colon == std::string::npos ? std::string() : which.substr(colon + 1), why);
            if (!found) {
                std::fprintf(stderr, "error: %s\n", why.c_str());
                return 1;
            }
            printElements(*found->part, *found->body, *found->names,
                          showEdges   ? sb::kernel::TopoKind::Edge
                          : showFaces ? sb::kernel::TopoKind::Face
                                      : sb::kernel::TopoKind::Vertex);
        }
        return ok ? 0 : 1;
    }
    if (showComponents) {
        std::fprintf(stderr, "error: %s is a part, not an assembly, so it has no components.\n",
                     doc.name().c_str());
        return 1;
    }

    std::printf("%s: %zu %s\n", doc.name().c_str(), doc.featureCount(),
                doc.featureCount() == 1 ? "step" : "steps");
    for (std::size_t i = 0; i < doc.featureCount(); ++i) {
        const auto& f = doc.featureAt(i);
        const auto* r = report.result(f.id());
        // A folder's name comes before its first step, and its steps are indented.
        if (doc.rolledBack() && i == doc.markerIndex())
            std::printf("  -- rolled back to here: the steps below aren't built --\n");
        const auto* folder = doc.findFolder(doc.folderOf(f.id()));
        if (folder && folder->steps.front() == f.id()) std::printf("  %s/\n", folder->name.c_str());
        std::printf(folder ? "    %-10s %s" : "  %-12s %s", f.name().c_str(), statusName(r->status));
        if (r->sketch && r->status == sb::model::FeatureStatus::Ok) {
            std::printf("  %s",
                        sb::cli::sketchSummary(static_cast<const sb::model::SketchFeature&>(f).sketch(),
                                               r->sketch->freedom)
                            .c_str());
        } else if (r->status == sb::model::FeatureStatus::Ok && r->plane &&
                   f.type() == sb::model::FeatureType::Plane) {
            std::printf("  %s", sb::cli::planeSummary(*r->plane).c_str());
        } else if (r->status == sb::model::FeatureStatus::Ok) {
            const auto& material = doc.materialOf(f.id());
            const auto mass = sb::model::bodyMass(*kernel, r->shape, material);
            std::printf("  volume %s", sb::volumeText(mass.volume, doc.lengthUnit()).c_str());
            // Finished bodies also get their mass and material.
            const auto& bodies = report.bodies();
            if (std::find(bodies.begin(), bodies.end(), f.id()) != bodies.end()) {
                std::printf("  mass %.2f g (%s)", mass.grams, material.name.c_str());
            } else if (const auto& refs = report.referenceBodies();
                       std::find(refs.begin(), refs.end(), f.id()) != refs.end()) {
                std::printf("  for reference");  // no mass: it isn't one of the design's bodies
            }
        }
        std::printf("\n");
        sb::cli::printFormulas(f, doc.lengthUnit(), folder ? "      " : "    ");
        printIssues(r->issues, folder ? "      " : "    ");
    }
    sb::cli::printParameters(doc);
    if (showSheets)
        sb::cli::printSheets(doc, report, *kernel);
    else
        sb::cli::printDrawingsLine(doc);
    if (showSketch) {
        const sb::model::Feature* found = nullptr;
        for (std::size_t i = 0; i < doc.featureCount(); ++i) {
            if (doc.featureAt(i).name() == argv[4]) found = &doc.featureAt(i);
        }
        if (!found || found->type() != sb::model::FeatureType::Sketch) {
            std::fprintf(stderr, "error: this design has no sketch called %s.\n", argv[4]);
            return 1;
        }
        printSketch(doc, static_cast<const sb::model::SketchFeature&>(*found), *report.result(found->id()),
                    doc.lengthUnit());
    }
    if (showEdges || showFaces || showPoints) {
        const sb::model::Feature* found = nullptr;
        for (std::size_t i = 0; i < doc.featureCount(); ++i) {
            if (doc.featureAt(i).name() == argv[4]) found = &doc.featureAt(i);
        }
        const auto* r = found ? report.result(found->id()) : nullptr;
        if (!r || !r->names) {
            std::fprintf(stderr,
                         found ? "error: %s has no body to list (it's a sketch, or has a problem).\n"
                               : "error: this design has no step called %s.\n",
                         argv[4]);
            return 1;
        }
        printElements(doc, *found, *r->names,
                      showEdges   ? sb::kernel::TopoKind::Edge
                      : showFaces ? sb::kernel::TopoKind::Face
                                  : sb::kernel::TopoKind::Vertex);
    }
    if (!report.ok()) return 1;

    if (drawingOut) return sb::cli::exportDrawing(doc, report, *kernel, argv[4], sheetName, viewSide);
    if (exporting) {
        const std::filesystem::path out = argv[4];
        const sb::kernel::ShapeHandle* shape = nullptr;
        sb::FeatureId which{};
        if (oneStep) {
            // Export the shape of one named step, even if later steps use it.
            const std::string_view stepName = argv[6];
            for (std::size_t i = 0; i < doc.featureCount(); ++i) {
                if (doc.featureAt(i).name() == stepName && report.shapeOf(doc.featureAt(i).id())) {
                    which = doc.featureAt(i).id();
                    shape = report.shapeOf(which);
                }
            }
            if (!shape) {
                std::fprintf(stderr, "error: this design has no step called %s.\n", argv[6]);
                return 1;
            }
        } else if (report.bodies().size() != 1) {
            std::fprintf(stderr,
                         "error: this design has %zu finished bodies, and export writes one. "
                         "Combine them with feature.add_boolean, or pick one with --step <name>.\n",
                         report.bodies().size());
            return 1;
        } else {
            which = report.bodies().front();
            shape = report.shapeOf(which);
        }
        // 3MF carries the step's name and material too, so it's written from the design.
        auto issues = isThreeMf(out) ? sb::io::export3mf(doc, report, *kernel, which, out)
                                     : kernel->exportFile(*shape, formatFor(out), out);
        if (!issues.empty()) {
            printIssues(issues);
            return 1;
        }
        std::printf("wrote %s\n", out.string().c_str());
    }
    return 0;
}

// Checks a design's body for 3D printing: closed all round, and no wall too
// thin. Returns 0 if it's ready to print, 1 if not (or the design can't be
// opened), 2 for a mistake in how it was run.
int checkDesign(int argc, char** argv) {
    if (argc < 3) return usage();
    std::string stepName;
    sb::model::PrintCheckOptions options;
    bool overlaps = false;
    bool minWallGiven = false;
    for (int i = 3; i < argc; i += 2) {
        const std::string_view flag = argv[i];
        if (flag == "--overlaps") {
            overlaps = true;
            --i;  // it takes no value
            continue;
        }
        if (i + 1 >= argc) return usage();
        if (flag == "--step") {
            stepName = argv[i + 1];
        } else if (flag == "--min-wall") {
            minWallGiven = true;
            char* end = nullptr;
            options.minWall = std::strtod(argv[i + 1], &end);
            if (end == argv[i + 1] || *end != '\0' || !(options.minWall > 0)) {
                std::fprintf(stderr, "error: --min-wall needs a thickness in mm bigger than 0, like 0.8.\n");
                return 2;
            }
        } else {
            return usage();
        }
    }
    auto opened = sb::io::openFile(argv[2]);
    if (!opened.ok()) {
        printIssues(opened.issues);
        return 1;
    }
    const auto& doc = *opened.document;
    auto kernel = sb::kernel::makeOcctKernel();
    auto solver = sb::sketch::makePlaneGcsSolver();
    const auto report = doc.regenerate(*kernel, solver.get());

    // An assembly: whether its components overlap.
    const bool assembly = doc.kind() == sb::model::DocKind::Assembly;
    if (overlaps && !assembly) {
        std::fprintf(stderr,
                     "error: --overlaps checks an assembly, and %s is a part. Check it for printing "
                     "without --overlaps.\n",
                     doc.name().c_str());
        return 1;
    }
    if (assembly) {
        if (!stepName.empty() || minWallGiven) {
            std::fprintf(stderr,
                         "error: --step and --min-wall check a part for printing, and %s is an assembly. "
                         "Check a part's own .sb file, or leave them out to look for overlaps.\n",
                         doc.name().c_str());
            return 1;
        }
        const auto result = sb::model::checkOverlaps(doc, report, *kernel);
        for (const auto& issue : result.issues)
            if (issue.severity == sb::Severity::Info) std::printf("%s\n", issue.message.c_str());
        sb::Diagnostics problems;
        for (const auto& issue : result.issues)
            if (issue.severity != sb::Severity::Info) problems.push_back(issue);
        printIssues(problems);
        return result.clear() ? 0 : 1;
    }

    sb::FeatureId which{};
    if (!stepName.empty()) {
        bool found = false;
        for (std::size_t i = 0; i < doc.featureCount(); ++i) {
            if (doc.featureAt(i).name() == stepName) {
                which = doc.featureAt(i).id();
                found = true;
            }
        }
        if (!found) {
            std::fprintf(stderr, "error: this design has no step called %s.\n", stepName.c_str());
            return 1;
        }
    } else if (report.bodies().size() != 1) {
        std::fprintf(stderr,
                     "error: this design has %zu finished bodies, and check looks at one. "
                     "Combine them with feature.add_boolean, or pick one with --step <name>.\n",
                     report.bodies().size());
        return 1;
    } else {
        which = report.bodies().front();
    }
    const auto result = sb::model::checkPrint(doc, report, *kernel, which, options);
    for (const auto& issue : result.issues) {
        if (issue.severity == sb::Severity::Info) std::printf("%s\n", issue.message.c_str());
    }
    printIssues([&] {
        sb::Diagnostics problems;
        for (const auto& issue : result.issues)
            if (issue.severity != sb::Severity::Info) problems.push_back(issue);
        return problems;
    }());
    return result.ready() ? 0 : 1;
}

// Measures one face, edge or point of a design, or between two, each given as a
// step name, a kind and its number in `open --faces|--edges|--points`. Returns 1
// if the design or a pick has a problem, 2 for a usage mistake.
int measureDesign(int argc, char** argv) {
    if (argc != 6 && argc != 9) return usage();
    auto opened = sb::io::openFile(argv[2]);
    if (!opened.ok()) {
        printIssues(opened.issues);
        return 1;
    }
    const auto& doc = *opened.document;
    auto kernel = sb::kernel::makeOcctKernel();
    auto solver = sb::sketch::makePlaneGcsSolver();
    const auto report = doc.regenerate(*kernel, solver.get());

    std::vector<sb::model::MeasurePick> picks;
    for (int i = 3; i + 2 < argc; i += 3) {
        const std::string name = argv[i];
        const std::string_view word = argv[i + 1];
        const auto kind = word == "face"    ? std::optional(sb::kernel::TopoKind::Face)
                          : word == "edge"  ? std::optional(sb::kernel::TopoKind::Edge)
                          : word == "point" ? std::optional(sb::kernel::TopoKind::Vertex)
                                            : std::nullopt;
        if (!kind) {
            std::fprintf(stderr, "error: say face, edge or point after %s, not %s.\n", name.c_str(),
                         argv[i + 1]);
            return 2;
        }
        const sb::model::Feature* step = nullptr;
        const sb::model::RebuildReport* built = &report;
        sb::model::ComponentId component{};
        if (doc.kind() == sb::model::DocKind::Assembly) {
            // A component, or a component and its body: "Wheel 1", "Wheel 1:Hub".
            const auto colon = name.find(':');
            std::string why;
            const auto found =
                sb::cli::componentBody(doc, report, name.substr(0, colon),
                                       colon == std::string::npos ? "" : name.substr(colon + 1), why);
            if (!found) {
                std::fprintf(stderr, "error: %s\n", why.c_str());
                return 1;
            }
            step = found->body;
            component = found->component->id;
            built = report.part(found->component->part);
        } else {
            for (std::size_t k = 0; k < doc.featureCount(); ++k)
                if (doc.featureAt(k).name() == name) step = &doc.featureAt(k);
        }
        if (!step) {
            std::fprintf(stderr, "error: this design has no step called %s.\n", name.c_str());
            return 1;
        }
        const auto* r = built->result(step->id());
        if (!r || !r->names || r->status != sb::model::FeatureStatus::Ok) {
            std::fprintf(stderr, "error: %s has no body to measure (it's a sketch, or has a problem).\n",
                         name.c_str());
            return 1;
        }
        const auto order = sb::model::listingOrder(r->names->elements, *kind);
        char* end = nullptr;
        const long n = std::strtol(argv[i + 2], &end, 10);
        if (end == argv[i + 2] || *end != '\0' || n < 1 || n > static_cast<long>(order.size())) {
            const char* what = *kind == sb::kernel::TopoKind::Face   ? "faces"
                               : *kind == sb::kernel::TopoKind::Edge ? "edges"
                                                                     : "points";
            std::fprintf(stderr,
                         "error: %s has %zu %s, numbered 1 to %zu, so there's no %s %s. "
                         "`sketchbillet_cli open %s --%s %s` lists them.\n",
                         name.c_str(), order.size(), what, order.size(), argv[i + 1], argv[i + 2], argv[2],
                         what, name.c_str());
            return 1;
        }
        picks.push_back({step->id(),
                         sb::model::referTo(*r->names, *kind, order[static_cast<std::size_t>(n - 1)]),
                         component});
    }
    const auto m = sb::model::measure(doc, report, *kernel, picks);
    for (const auto& line : sb::model::describe(m, doc.lengthUnit())) std::printf("%s\n", line.c_str());
    printIssues(m.issues);
    return m.ok() ? 0 : 1;
}

// Lists SketchBillet's materials, and a design's own ones after them.
int materials(int argc, char** argv) {
    if (argc > 3) return usage();
    std::vector<sb::model::Material> list = sb::model::builtinMaterials();
    const std::size_t builtinCount = list.size();
    std::unique_ptr<sb::model::Document> doc;
    if (argc == 3) {
        auto opened = sb::io::openFile(argv[2]);
        if (!opened.ok()) {
            printIssues(opened.issues);
            return 1;
        }
        doc = std::move(opened.document);
        list.insert(list.end(), doc->customMaterials().begin(), doc->customMaterials().end());
    }
    auto num = [](double v, const char* format) {
        if (v == 0) return std::string("-");
        char buf[32];
        std::snprintf(buf, sizeof buf, format, v);
        return std::string(buf);
    };
    std::printf("%-22s %8s %9s %8s %8s %7s\n", "material", "density", "stiffness", "poisson", "yield",
                "price");
    std::printf("%-22s %8s %9s %8s %8s %7s\n", "", "g/cm^3", "GPa", "", "MPa", "per kg");
    for (std::size_t i = 0; i < list.size(); ++i) {
        if (i == builtinCount) std::printf("%s's own:\n", doc->name().c_str());
        const auto& m = list[i];
        std::printf("%-22s %8s %9s %8s %8s %7s\n", m.name.c_str(), num(m.density, "%.2f").c_str(),
                    num(m.youngsModulus, "%.2f").c_str(), num(m.poissonsRatio, "%.2f").c_str(),
                    num(m.yieldStrength, "%.0f").c_str(), num(m.costPerKg, "%.2f").c_str());
    }
    return 0;
}

int demo(const std::filesystem::path& out) {
    using namespace sb::kernel;
    if (out.extension() == ".sb") return demoSketchBillet(out);
    auto kernel = makeOcctKernel();

    auto box = kernel->makeBox({0, 0, 0}, 60, 30, 4);
    auto hole = kernel->makeCylinder({9, 15, -1}, {0, 0, 1}, 2.5, 6);
    if (!box.ok() || !hole.ok()) {
        printIssues(box.issues);
        printIssues(hole.issues);
        return 1;
    }
    auto tag = kernel->boolean(BoolOp::Cut, box.shape, hole.shape);
    if (!tag.ok()) {
        printIssues(tag.issues);
        return 1;
    }

    const auto mp = kernel->massProps(tag.shape);
    std::printf("volume: %.2f mm^3\n", mp.volume);

    auto issues = isThreeMf(out) ? sb::io::write3mf({{"Tag", kernel->tessellate(tag.shape, MeshQuality{}),
                                                      sb::model::defaultMaterial()}},
                                                    "Demo tag", out)
                                 : kernel->exportFile(tag.shape, formatFor(out), out);
    if (!issues.empty()) {
        printIssues(issues);
        return 1;
    }
    std::printf("wrote %s\n", out.string().c_str());
    return 0;
}

int regress(int argc, char** argv) {
    sb::cli::RegressionOptions options;
    std::vector<std::filesystem::path> paths;
    for (int i = 2; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--update") {
            options.update = true;
        } else {
            paths.emplace_back(argv[i]);
        }
    }
    if (paths.empty()) return usage();
    auto kernel = sb::kernel::makeOcctKernel();
    return sb::cli::runRegression(*kernel, paths, options);
}

// sketchbillet_cli parts <assembly.sb> [--csv <out.csv>] [--export <out.3mf>]: the
// parts list, each part once with how many components use it, as CSV for a
// spreadsheet, and as a 3MF with every copy laid out to print.
int partsOf(int argc, char** argv) {
    if (argc < 3 || argc % 2 == 0) return usage();
    const char* csvPath = nullptr;
    const char* printPath = nullptr;
    for (int i = 3; i + 1 < argc; i += 2) {
        const std::string_view flag = argv[i];
        if (flag == "--csv" && !csvPath)
            csvPath = argv[i + 1];
        else if (flag == "--export" && !printPath)
            printPath = argv[i + 1];
        else
            return usage();
    }
    if (printPath && !isThreeMf(printPath)) {
        std::fprintf(stderr,
                     "error: parts --export writes a 3MF file, with every part laid out to print. Use a name "
                     "ending in .3mf, like %s.3mf.\n",
                     std::filesystem::path(printPath).stem().string().c_str());
        return 2;
    }
    auto opened = sb::io::openFile(argv[2]);
    if (!opened.ok()) {
        printIssues(opened.issues);
        return 1;
    }
    printIssues(opened.notes);
    const auto& doc = *opened.document;
    if (doc.kind() != sb::model::DocKind::Assembly) {
        std::fprintf(stderr,
                     "error: %s is a part, not an assembly, so it has no parts list. Open an assembly, or "
                     "check this part's mass with open.\n",
                     doc.name().c_str());
        return 1;
    }
    auto kernel = sb::kernel::makeOcctKernel();
    auto solver = sb::sketch::makePlaneGcsSolver();
    const auto report = doc.regenerate(*kernel, solver.get());
    const auto rows = sb::model::partsList(doc, report, *kernel);

    // A table: each column as wide as its widest entry.
    std::vector<std::vector<std::string>> table{
        {"#", "Part", "Count", "Material", "Mass each", "Mass in all", "Kept"}};
    auto grams = [](double g) {
        char buf[32];
        std::snprintf(buf, sizeof buf, "%.2f g", g);
        return std::string(buf);
    };
    int count = 0;
    double total = 0;
    for (const auto& r : rows) {
        table.push_back({std::to_string(r.item), r.name, std::to_string(r.count),
                         r.bodies == 0 ? "-" : r.material, grams(r.gramsEach), grams(r.gramsAll),
                         r.linked ? "linked to " + r.file : "inside"});
        count += r.count;
        total += r.gramsAll;
    }
    std::printf("%s: %zu %s, %d %s\n", doc.name().c_str(), rows.size(), rows.size() == 1 ? "part" : "parts",
                count, count == 1 ? "component" : "components");
    if (!rows.empty()) {
        std::vector<std::size_t> widths(table.front().size(), 0);
        for (const auto& line : table)
            for (std::size_t i = 0; i < line.size(); ++i) widths[i] = std::max(widths[i], line[i].size());
        for (const auto& line : table) {
            std::string text = " ";
            for (std::size_t i = 0; i < line.size(); ++i) {
                // Numbers (the count and the masses) line up on the right.
                const bool right = i == 0 || i == 2 || i == 4 || i == 5;
                const std::string pad(widths[i] - line[i].size(), ' ');
                text += " " + (right ? pad + line[i] : (i + 1 == line.size() ? line[i] : line[i] + pad));
            }
            std::printf("%s\n", text.c_str());
        }
        std::printf("Mass in all: %s\n", grams(total).c_str());
    }
    for (const auto& r : rows) {
        if (r.built && r.bodies == 0)
            std::printf("note: %s has no body yet, so it weighs nothing. Add a shape to it.\n",
                        r.name.c_str());
        else if (!r.built)
            std::printf("note: %s has a problem, so its mass may be wrong. Open it to see.\n",
                        r.name.c_str());
    }
    if (csvPath) {
        const auto csv = sb::model::partsListCsv(rows, doc.lengthUnit());
        std::ofstream out(std::filesystem::path(csvPath), std::ios::binary);
        out << csv;
        out.close();
        if (!out) {
            std::fprintf(stderr,
                         "error: couldn't write %s. Check the folder exists and you can save there.\n",
                         csvPath);
            return 1;
        }
        std::printf("wrote %s\n", csvPath);
    }
    if (printPath) {
        // Each part as many times as it's used, side by side: the slicer gets four wheels.
        if (auto issues =
                sb::io::exportAssembly3mf(doc, report, *kernel, sb::io::AssemblyLayout::ToPrint, printPath);
            !issues.empty()) {
            printIssues(issues);
            return 1;
        }
        std::printf("wrote %s\n", printPath);
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    // No buffering, so normal output and error messages come out in the order
    // they happen (the CLI reference's examples are checked against it).
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) return usage();
    sb::cli::useComputersCountry();  // a new drawing's projection and paper
    const std::string_view cmd = argv[1];
    if (cmd == "--version") {
        std::printf("sketchbillet_cli %.*s\n", static_cast<int>(sb::version().size()), sb::version().data());
        return 0;
    }
    if (cmd == "demo" && argc == 3) return demo(argv[2]);
    if (cmd == "open") return openDesign(argc, argv);
    if (cmd == "check") return checkDesign(argc, argv);
    if (cmd == "measure") return measureDesign(argc, argv);
    if (cmd == "parts") return partsOf(argc, argv);
    if (cmd == "bench") {
        const int code = sb::cli::bench(argc, argv);
        return code == sb::cli::kShowUsage ? usage() : code;
    }
    if (cmd == "materials") return materials(argc, argv);
    if (cmd == "regress") return regress(argc, argv);
    if (cmd == "plugins") return sb::cli::listPlugins(argc, argv);
    if (cmd == "help") return sb::cli::help(argc, argv);
    if (cmd == "run") return sb::cli::runCommand(argc, argv);
    return usage();
}
