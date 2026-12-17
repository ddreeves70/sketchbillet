#include "Regression.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <numbers>
#include <optional>
#include <sstream>
#include <string>

#include <nlohmann/json.hpp>

#include "sb/kernel/MeshFiles.h"

namespace sb::cli {

namespace {

using json = nlohmann::ordered_json;
using kernel::IKernel;
using kernel::ShapeHandle;
using kernel::Vec3;

// Results are rounded before they are stored or compared for determinism, so
// expected values in case files stay readable.
double round6(double v) {
    return std::round(v * 1e6) / 1e6;
}

Vec3 vec3(const json& j) {
    return {j.at(0).get<double>(), j.at(1).get<double>(), j.at(2).get<double>()};
}

// A flat outline in a case: edges like {"line": [[0, 0], [40, 0]]},
// {"arc": {"center": [x, y], "radius": r, "from": 0, "to": 90}} (degrees,
// counterclockwise), {"circle": {"center": [x, y], "radius": r}} or {"spline":
// {"poles": [[x, y], ...], "degree": 3, "weights": [...], "closed": false}}, each
// with an optional "reversed": true.
kernel::Loop2 loop2(const json& edges) {
    kernel::Loop2 out;
    const double deg = std::numbers::pi / 180.0;
    auto p2 = [](const json& j) { return kernel::Point2{j.at(0).get<double>(), j.at(1).get<double>()}; };
    for (const auto& e : edges) {
        kernel::Edge2 edge;
        edge.reversed = e.value("reversed", false);
        if (e.contains("line")) {
            edge.curve = kernel::Line2{p2(e.at("line").at(0)), p2(e.at("line").at(1))};
        } else if (e.contains("spline")) {
            const auto& s = e.at("spline");
            kernel::Spline2 sp;
            for (const auto& p : s.at("poles")) sp.poles.push_back(p2(p));
            for (const auto& w : s.value("weights", json::array())) sp.weights.push_back(w.get<double>());
            sp.degree = s.value("degree", 3);
            sp.closed = s.value("closed", false);
            edge.curve = std::move(sp);
        } else if (e.contains("arc")) {
            const auto& a = e.at("arc");
            edge.curve = kernel::Arc2{p2(a.at("center")), a.at("radius").get<double>(),
                                      a.at("from").get<double>() * deg, a.at("to").get<double>() * deg};
        } else {
            const auto& c = e.at("circle");
            edge.curve = kernel::Circle2{p2(c.at("center")), c.at("radius").get<double>()};
        }
        out.push_back(edge);
    }
    return out;
}

json toJson(const Vec3& v) {
    return json::array({round6(v.x), round6(v.y), round6(v.z)});
}

// What one run of a case produced.
// What a view's lines come to, for a corpus case: how many of each kind of curve,
// their length in all (mm), and the box around them on the paper.
json viewSummary(const std::vector<kernel::ViewLine>& lines, double box[4]) {
    int counts[4] = {0, 0, 0, 0};  // lines, arcs, circles, polylines
    double total = 0;
    const auto grow = [&](double x, double y) {
        box[0] = std::min(box[0], x);
        box[1] = std::min(box[1], y);
        box[2] = std::max(box[2], x);
        box[3] = std::max(box[3], y);
    };
    // An arc's box: its ends, and each quarter-turn point it passes (0, 90, 180, 270 degrees).
    const auto arc = [&](const kernel::Point2& c, double r, double a0, double a1) {
        grow(c.x + r * std::cos(a0), c.y + r * std::sin(a0));
        grow(c.x + r * std::cos(a1), c.y + r * std::sin(a1));
        for (int q = -4; q <= 8; ++q) {
            const double a = q * std::numbers::pi / 2;
            if (a > a0 && a < a1) grow(c.x + r * std::cos(a), c.y + r * std::sin(a));
        }
    };
    for (const auto& l : lines) {
        if (const auto* s = std::get_if<kernel::Line2>(&l.curve)) {
            ++counts[0];
            total += std::hypot(s->end.x - s->start.x, s->end.y - s->start.y);
            grow(s->start.x, s->start.y);
            grow(s->end.x, s->end.y);
        } else if (const auto* a = std::get_if<kernel::Arc2>(&l.curve)) {
            ++counts[1];
            total += a->radius * (a->endAngle - a->startAngle);
            arc(a->center, a->radius, a->startAngle, a->endAngle);
        } else if (const auto* c = std::get_if<kernel::Circle2>(&l.curve)) {
            ++counts[2];
            total += 2 * std::numbers::pi * c->radius;
            arc(c->center, c->radius, 0, 2 * std::numbers::pi);
        } else {
            ++counts[3];
            const auto& p = std::get<kernel::Polyline2>(l.curve).points;
            for (std::size_t i = 0; i < p.size(); ++i) {
                grow(p[i].x, p[i].y);
                if (i > 0) total += std::hypot(p[i].x - p[i - 1].x, p[i].y - p[i - 1].y);
            }
        }
    }
    return json{{"lines", counts[0]},
                {"arcs", counts[1]},
                {"circles", counts[2]},
                {"polylines", counts[3]},
                {"length", round6(total)}};
}

struct Outcome {
    std::string errorStep;     // id of the step that failed, if any
    std::string errorCode;     // its diagnostic code
    std::string errorMessage;  // its plain-language message
    json actual;               // measured results (empty if a step failed)
};

// `dir` is the case file's folder: a step op's file is found from there.
Outcome build(IKernel& k, const json& c, const std::filesystem::path& dir) {
    Outcome out;
    std::map<std::string, ShapeHandle> shapes;
    std::string last;

    for (const auto& step : c.at("steps")) {
        const auto id = step.at("id").get<std::string>();
        const auto op = step.at("op").get<std::string>();
        kernel::OpResult r;
        if (op == "box") {
            const auto size = vec3(step.at("size"));
            r = k.makeBox(vec3(step.value("corner", json::array({0, 0, 0}))), size.x, size.y, size.z);
        } else if (op == "cylinder") {
            r = k.makeCylinder(vec3(step.value("base", json::array({0, 0, 0}))),
                               vec3(step.value("axis", json::array({0, 0, 1}))),
                               step.at("radius").get<double>(), step.at("height").get<double>());
        } else if (op == "union" || op == "cut" || op == "intersect") {
            const auto boolOp = op == "union" ? kernel::BoolOp::Union
                                : op == "cut" ? kernel::BoolOp::Cut
                                              : kernel::BoolOp::Intersect;
            r = k.boolean(boolOp, shapes.at(step.at("a").get<std::string>()),
                          shapes.at(step.at("b").get<std::string>()));
        } else if (op == "unite") {
            std::vector<kernel::ShapeHandle> joined;
            for (const auto& which : step.at("shapes")) joined.push_back(shapes.at(which.get<std::string>()));
            r = k.unite(joined);
        } else if (op == "move") {
            kernel::Motion m;
            m.offset = vec3(step.value("by", json::array({0, 0, 0})));
            m.angle = step.value("turn", 0.0) * std::numbers::pi / 180.0;  // degrees in the file
            m.axis = vec3(step.value("axis", json::array({0, 0, 1})));
            m.center = vec3(step.value("about", json::array({0, 0, 0})));
            r = k.transform(shapes.at(step.at("body").get<std::string>()), m);
        } else if (op == "face") {
            kernel::Plane plane;
            if (step.contains("plane")) {
                const auto& pl = step.at("plane");
                plane = {vec3(pl.value("origin", json::array({0, 0, 0}))), vec3(pl.at("x")),
                         vec3(pl.at("y"))};
            }
            kernel::Profile2 profile{loop2(step.at("outer")), {}};
            for (const auto& h : step.value("holes", json::array())) profile.holes.push_back(loop2(h));
            r = k.makeFace(profile, plane);
        } else if (op == "step") {
            // A part read from a STEP file, next to the case (like files/tag.step).
            std::ifstream in(dir / step.at("file").get<std::string>(), std::ios::binary);
            if (!in) {
                out.errorStep = id;
                out.errorCode = "regress.file";
                out.errorMessage = "Can't open " + step.at("file").get<std::string>() + ".";
                return out;
            }
            std::stringstream text;
            text << in.rdbuf();
            r = k.importStep(text.str());
        } else if (op == "stl" || op == "3mf") {
            // A part made from a mesh file next to the case; an STL's numbers are in
            // `unit` mm each (default 1).
            std::ifstream in(dir / step.at("file").get<std::string>(), std::ios::binary);
            if (!in) {
                out.errorStep = id;
                out.errorCode = "regress.file";
                out.errorMessage = "Can't open " + step.at("file").get<std::string>() + ".";
                return out;
            }
            std::stringstream bytes;
            bytes << in.rdbuf();
            const auto read = op == "stl" ? kernel::readStl(bytes.str(), step.value("unit", 1.0))
                                          : kernel::read3mf(bytes.str());
            if (!read.ok()) {
                r.issues = read.issues;
            } else {
                r = k.solidFromMesh(read.mesh);
            }
        } else if (op == "extrude") {
            r = k.extrude(shapes.at(step.at("face").get<std::string>()), vec3(step.at("by")));
        } else if (op == "shell") {
            r = k.shell(shapes.at(step.at("body").get<std::string>()),
                        step.at("faces").get<std::vector<int>>(), step.at("thickness").get<double>());
        } else if (op == "draft") {
            // `faces` (numbers from 0) of `body` tilted `angle` degrees toward `pull`
            // (default up), about the plane square to it through `neutral` (default 0, 0, 0).
            r = k.draft(shapes.at(step.at("body").get<std::string>()),
                        step.at("faces").get<std::vector<int>>(),
                        vec3(step.value("pull", json::array({0, 0, 1}))),
                        vec3(step.value("neutral", json::array({0, 0, 0}))),
                        step.at("angle").get<double>() * std::numbers::pi / 180);
        } else if (op == "thread") {
            // A thread cut into round `face` (a number from 0) of `body`: `diameter`
            // and `pitch` mm; `length` mm (default the whole face), `fit` mm (default
            // 0) and `hand` "left" for a left-handed one.
            kernel::ThreadSpec spec;
            spec.diameter = step.at("diameter").get<double>();
            spec.pitch = step.at("pitch").get<double>();
            spec.length = step.value("length", 0.0);
            spec.fit = step.value("fit", 0.0);
            spec.leftHanded = step.value("hand", std::string("right")) == "left";
            const std::string profile = step.value("profile", std::string("iso"));
            spec.profile = profile == "square"  ? kernel::ThreadProfile::Square
                           : profile == "round" ? kernel::ThreadProfile::Round
                                                : kernel::ThreadProfile::Iso;
            r = k.thread(shapes.at(step.at("body").get<std::string>()), step.at("face").get<int>(), spec);
        } else if (op == "mirror") {
            r = k.mirror(shapes.at(step.at("body").get<std::string>()),
                         vec3(step.value("about", json::array({0, 0, 0}))), vec3(step.at("normal")));
        } else if (op == "revolve") {
            r = k.revolve(shapes.at(step.at("face").get<std::string>()),
                          vec3(step.value("about", json::array({0, 0, 0}))), vec3(step.at("axis")),
                          step.value("angle", 360.0) * std::numbers::pi / 180.0);  // degrees in the file
        } else if (op == "sweep") {
            // A face carried along a path: pieces like a face's outline (in "path"),
            // in a plane (default the ground), open unless "closed" is true.
            kernel::SweepPath path;
            if (step.contains("plane")) {
                const auto& pl = step.at("plane");
                path.plane = {vec3(pl.value("origin", json::array({0, 0, 0}))), vec3(pl.at("x")),
                              vec3(pl.at("y"))};
            }
            path.pieces = loop2(step.at("path"));
            path.closed = step.value("closed", false);
            r = k.sweep(shapes.at(step.at("face").get<std::string>()), path);
        } else if (op == "loft") {
            // Through `sections`, in order: each an earlier face step's id, or a point
            // [x, y, z] for a pointed end; `sides` "straight" or "smooth" (default).
            std::vector<kernel::LoftSection> sections;
            for (const auto& section : step.at("sections")) {
                if (section.is_string())
                    sections.push_back({shapes.at(section.get<std::string>()), {}});
                else
                    sections.push_back({{}, vec3(section)});
            }
            r = k.loft(sections, step.value("sides", std::string("smooth")) == "straight");
        } else if (op == "rib") {
            // A wall from a line (`path`, pieces in `plane`, like a sweep's) onto `body`:
            // `front` and `back` mm out of the plane (default 2 each), `grow` "auto"
            // (default), "left", "right" or "both".
            kernel::SweepPath line;
            if (step.contains("plane")) {
                const auto& pl = step.at("plane");
                line.plane = {vec3(pl.value("origin", json::array({0, 0, 0}))), vec3(pl.at("x")),
                              vec3(pl.at("y"))};
            }
            line.pieces = loop2(step.at("path"));
            const std::string grow = step.value("grow", std::string("auto"));
            r = k.rib(shapes.at(step.at("body").get<std::string>()), line, step.value("front", 2.0),
                      step.value("back", 2.0),
                      grow == "left"    ? kernel::RibGrow::Left
                      : grow == "right" ? kernel::RibGrow::Right
                      : grow == "both"  ? kernel::RibGrow::Both
                                        : kernel::RibGrow::Auto);
        } else if (op == "helix") {
            // A face carried round and up a helix: `about` a point on its axis (default
            // 0, 0, 0), `axis` its direction (default up), `pitch` mm per turn, `turns`,
            // and `hand` "left" for a left-handed one.
            kernel::Helix helix;
            helix.point = vec3(step.value("about", json::array({0, 0, 0})));
            helix.direction = vec3(step.value("axis", json::array({0, 0, 1})));
            helix.pitch = step.at("pitch").get<double>();
            helix.turns = step.at("turns").get<double>();
            helix.leftHanded = step.value("hand", std::string("right")) == "left";
            r = k.sweepHelix(shapes.at(step.at("face").get<std::string>()), helix);
        } else if (op == "fillet" || op == "chamfer") {
            // Edges by where their middles are (not by number, which a kernel
            // version may change): each must be within 1e-6 mm of exactly one edge.
            const auto& body = shapes.at(step.at("body").get<std::string>());
            const auto parts = k.elements(body);
            std::vector<int> edges;
            for (const auto& at : step.at("edges")) {
                const Vec3 p = vec3(at);
                int found = -1, count = 0;
                for (std::size_t i = 0; i < parts.edges.size(); ++i) {
                    const auto& mid = parts.edges[i].center;
                    if (std::abs(mid.x - p.x) < 1e-6 && std::abs(mid.y - p.y) < 1e-6 &&
                        std::abs(mid.z - p.z) < 1e-6) {
                        found = static_cast<int>(i);
                        ++count;
                    }
                }
                if (count != 1) {
                    out.errorStep = id;
                    out.errorCode = "regress.edge";
                    out.errorMessage = count == 0 ? "No edge has its middle at " + at.dump() + "."
                                                  : "More than one edge has its middle at " + at.dump() + ".";
                    return out;
                }
                edges.push_back(found);
            }
            const double size = step.at(op == "fillet" ? "radius" : "distance").get<double>();
            r = op == "fillet" ? k.fillet(body, edges, size) : k.chamfer(body, edges, size);
        } else {
            out.errorStep = id;
            out.errorCode = "regress.unknown_op";
            out.errorMessage = "Unknown operation '" + op + "'.";
            return out;
        }
        if (!r.ok()) {
            out.errorStep = id;
            out.errorCode = r.issues.empty() ? "unknown" : r.issues.front().code;
            out.errorMessage = r.issues.empty() ? "" : r.issues.front().message;
            return out;
        }
        shapes[id] = r.shape;
        last = id;
    }

    const auto& shape = shapes.at(c.value("result", last));
    // Distances asked for between faces, edges or points of the result, each found by
    // where its middle is: {"face": [x, y, z]}, {"edge": ...} or {"point": ...}.
    json distances = json::array();
    if (c.contains("measure")) {
        const auto parts = k.elements(shape);
        auto find = [&](const json& at, kernel::ElementOf& into) {
            for (const auto& [word, kind] :
                 {std::pair{"face", kernel::TopoKind::Face}, std::pair{"edge", kernel::TopoKind::Edge},
                  std::pair{"point", kernel::TopoKind::Vertex}}) {
                if (!at.contains(word)) continue;
                const Vec3 p = vec3(at.at(word));
                const auto& list = parts.of(kind);
                int count = 0;
                for (std::size_t i = 0; i < list.size(); ++i) {
                    const auto& mid = list[i].center;
                    if (std::abs(mid.x - p.x) < 1e-6 && std::abs(mid.y - p.y) < 1e-6 &&
                        std::abs(mid.z - p.z) < 1e-6) {
                        into = {shape, kind, static_cast<int>(i)};
                        ++count;
                    }
                }
                if (count == 1) return true;
                out.errorMessage = std::string(count == 0 ? "No " : "More than one ") + word +
                                   " has its middle at " + at.at(word).dump() + ".";
                return false;
            }
            out.errorMessage = "Say face, edge or point in " + at.dump() + ".";
            return false;
        };
        for (const auto& m : c.at("measure")) {
            kernel::ElementOf a, b;
            if (!find(m.at("a"), a) || !find(m.at("b"), b)) {
                out.errorStep = "measure";
                out.errorCode = "regress.element";
                return out;
            }
            const auto gap = k.distance(a, b);
            if (!gap.ok()) {
                out.errorStep = "measure";
                out.errorCode = gap.issues.empty() ? "unknown" : gap.issues.front().code;
                out.errorMessage = gap.issues.empty() ? "" : gap.issues.front().message;
                return out;
            }
            distances.push_back(round6(gap.distance));
        }
    }
    // Views asked for, as on a drawing: {"look": [x, y, z], "up": [x, y, z]}, and
    // "smooth": true to add smooth edges.
    json views = json::array();
    if (c.contains("views")) {
        for (const auto& v : c.at("views")) {
            kernel::ProjectOptions options;
            options.smooth = v.value("smooth", false);
            const auto view =
                k.project(shape, {vec3(v.at("look")), vec3(v.value("up", json::array({0, 0, 1})))}, options);
            if (!view.ok()) {
                out.errorStep = "views";
                out.errorCode = view.issues.empty() ? "unknown" : view.issues.front().code;
                out.errorMessage = view.issues.empty() ? "" : view.issues.front().message;
                return out;
            }
            double box[4] = {1e300, 1e300, -1e300, -1e300};
            json one{{"visible", viewSummary(view.visible, box)}, {"hidden", viewSummary(view.hidden, box)}};
            one["size"] = view.visible.empty() && view.hidden.empty()
                              ? json::array({0, 0})
                              : json::array({round6(box[2] - box[0]), round6(box[3] - box[1])});
            views.push_back(one);
        }
    }
    const auto mp = k.massProps(shape);
    const auto b = k.bounds(shape);
    const auto t = k.topology(shape);
    out.actual = json{
        {"valid", k.validate(shape).empty()},
        {"volume", round6(mp.volume)},
        {"area", round6(mp.area)},
        {"bounds", json::array({toJson(b.min), toJson(b.max)})},
        {"solids", t.solids},
        {"faces", t.faces},
        {"edges", t.edges},
        {"vertices", t.vertices},
    };
    if (c.contains("measure")) out.actual["distances"] = distances;
    if (c.contains("views")) out.actual["views"] = views;
    return out;
}

std::string str(const json& j) {
    return j.dump();
}

// Compares measured results to the case's "expect" block. Only keys present in
// "expect" are checked, so a case can pin down as much or as little as it needs.
std::vector<std::string> compare(const json& expect, const Outcome& o) {
    std::vector<std::string> fails;

    if (expect.contains("error")) {
        const auto want = expect.at("error").get<std::string>();
        if (o.errorCode != want) {
            fails.push_back("expected error " + want + ", got " +
                            (o.errorCode.empty() ? std::string("success") : o.errorCode));
        }
        return fails;
    }
    if (!o.errorCode.empty()) {
        fails.push_back("step '" + o.errorStep + "' failed [" + o.errorCode + "]: " + o.errorMessage);
        return fails;
    }

    const auto tol = expect.value("tolerance", json::object());
    const double relTol = tol.value("relative", 1e-6);
    const double lenTol = tol.value("length", 1e-5);
    const auto& a = o.actual;

    if (expect.contains("valid") && expect["valid"] != a["valid"]) {
        fails.push_back("valid expected " + str(expect["valid"]) + ", got " + str(a["valid"]));
    }
    for (const char* key : {"volume", "area"}) {
        if (!expect.contains(key)) continue;
        const double want = expect[key].get<double>();
        const double got = a[key].get<double>();
        if (std::abs(got - want) > relTol * std::max(std::abs(want), 1.0)) {
            fails.push_back(std::string(key) + " expected " + str(expect[key]) + ", got " + str(a[key]));
        }
    }
    if (expect.contains("bounds")) {
        for (int corner = 0; corner < 2; ++corner) {
            for (int axis = 0; axis < 3; ++axis) {
                const double want = expect["bounds"][corner][axis].get<double>();
                const double got = a["bounds"][corner][axis].get<double>();
                if (std::abs(got - want) > lenTol) {
                    fails.push_back("bounds expected " + str(expect["bounds"]) + ", got " + str(a["bounds"]));
                    corner = 2;
                    break;
                }
            }
        }
    }
    for (const char* key : {"solids", "faces", "edges", "vertices"}) {
        if (expect.contains(key) && expect[key] != a[key]) {
            fails.push_back(std::string(key) + " expected " + str(expect[key]) + ", got " + str(a[key]));
        }
    }
    if (expect.contains("distances")) {
        const auto& want = expect["distances"];
        const json got = a.value("distances", json::array());
        bool same = want.size() == got.size();
        for (std::size_t i = 0; same && i < want.size(); ++i)
            same = std::abs(want[i].get<double>() - got[i].get<double>()) <= lenTol;
        if (!same) fails.push_back("distances expected " + str(want) + ", got " + str(got));
    }
    if (expect.contains("views")) {
        // Counts exactly; lengths and sizes with the length tolerance.
        const auto& want = expect["views"];
        const json got = a.value("views", json::array());
        bool same = want.size() == got.size();
        for (std::size_t i = 0; same && i < want.size(); ++i) {
            for (const char* part : {"visible", "hidden"}) {
                for (const char* key : {"lines", "arcs", "circles", "polylines"})
                    same = same && want[i][part][key] == got[i][part][key];
                same = same && std::abs(want[i][part]["length"].get<double>() -
                                        got[i][part]["length"].get<double>()) <= lenTol;
            }
            for (int j = 0; j < 2; ++j)
                same = same &&
                       std::abs(want[i]["size"][j].get<double>() - got[i]["size"][j].get<double>()) <= lenTol;
        }
        if (!same) fails.push_back("views expected " + str(want) + ", got " + str(got));
    }
    return fails;
}

json readCase(const std::filesystem::path& file) {
    std::ifstream in(file);
    if (!in) throw std::runtime_error("cannot open file");
    return json::parse(in);
}

void writeCase(const std::filesystem::path& file, const json& c) {
    std::ofstream out(file, std::ios::binary);
    out << c.dump(2) << "\n";
}

std::vector<std::filesystem::path> collect(const std::vector<std::filesystem::path>& paths) {
    std::vector<std::filesystem::path> files;
    for (const auto& p : paths) {
        if (std::filesystem::is_directory(p)) {
            std::vector<std::filesystem::path> inDir;
            for (const auto& e : std::filesystem::directory_iterator(p)) {
                if (e.is_regular_file() && e.path().extension() == ".json") inDir.push_back(e.path());
            }
            std::sort(inDir.begin(), inDir.end());
            files.insert(files.end(), inDir.begin(), inDir.end());
        } else {
            files.push_back(p);
        }
    }
    return files;
}

}  // namespace

int runRegression(IKernel& k, const std::vector<std::filesystem::path>& paths,
                  const RegressionOptions& options) {
    int passed = 0;
    int failed = 0;

    for (const auto& file : collect(paths)) {
        const auto name = file.stem().string();
        std::vector<std::string> fails;
        double ms = 0;
        try {
            auto c = readCase(file);
            const auto start = std::chrono::steady_clock::now();
            const auto first = build(k, c, file.parent_path());
            ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();

            // Rule: kernel operations are deterministic. Build the case a second
            // time and require identical results.
            const auto second = build(k, c, file.parent_path());
            if (first.actual != second.actual || first.errorCode != second.errorCode) {
                fails.push_back("results differ between two identical runs (not deterministic)");
            }

            if (options.update) {
                json expect = json::object();
                if (!first.errorCode.empty()) {
                    expect["error"] = first.errorCode;
                } else {
                    expect = first.actual;
                }
                if (c.contains("expect") && c["expect"].contains("tolerance")) {
                    expect["tolerance"] = c["expect"]["tolerance"];
                }
                c["expect"] = expect;
                writeCase(file, c);
            } else {
                auto diffs = compare(c.value("expect", json::object()), first);
                fails.insert(fails.end(), diffs.begin(), diffs.end());
            }
        } catch (const std::exception& e) {
            fails.push_back(std::string("could not run case: ") + e.what());
        }

        if (fails.empty()) {
            ++passed;
            std::printf("%s %-28s %8.1f ms\n", options.update ? "UPDATED" : "PASS", name.c_str(), ms);
        } else {
            ++failed;
            for (const auto& f : fails) std::printf("FAIL %s: %s\n", name.c_str(), f.c_str());
        }
    }

    std::printf("\n%d passed, %d failed\n", passed, failed);
    return failed == 0 ? 0 : 1;
}

}  // namespace sb::cli
