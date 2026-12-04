#include "DrawingSizes.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <set>
#include <string_view>

#include "sb/model/Document.h"
#include "sb/model/Holes.h"
#include "sb/model/Naming.h"
#include "sb/sketch/Sketch.h"

namespace sb::model::sizes {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTiny = 1e-6;
constexpr double kArrow = 3;      // an arrowhead's length (mm on the paper)
constexpr double kArrowWide = 1;  // its width (mm)
constexpr double kExtGap = 1;     // between the model and an extension line (mm)
constexpr double kExtPast = 2;    // how far an extension line goes past its dimension line (mm)
constexpr double kTextGap = 1;    // between a dimension line and its number (mm)
constexpr double kLeaderOut = 5;  // how far a leader's bend is past the view's lines (mm)
constexpr double kShelf = 4;      // how long a leader's flat end is (mm)
constexpr double kMarkPast = 3;   // how far a center mark goes past its circle (mm)

using kernel::Point2;
using kernel::Point3;
using kernel::Vec3;

double dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
Vec3 sub(const Vec3& a, const Vec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Vec3 add(const Vec3& a, const Vec3& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
Vec3 mul(const Vec3& a, double k) {
    return {a.x * k, a.y * k, a.z * k};
}
Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double length(const Vec3& a) {
    return std::sqrt(dot(a, a));
}
Vec3 unit(const Vec3& a) {
    const double l = length(a);
    return l > 0 ? mul(a, 1 / l) : Vec3{};
}

// A view's directions in the model: where it looks, and the paper's x and y.
struct Frame {
    Vec3 look, right, up;
};

Frame frameOf(const kernel::ViewDirection& d) {
    Frame f;
    f.look = unit(d.look);
    f.up = unit(sub(d.up, mul(f.look, dot(d.up, f.look))));
    f.right = cross(f.up, mul(f.look, -1));
    return f;
}

Point2 onPaper(const Frame& f, const Point3& p) {
    return {dot(p, f.right), dot(p, f.up)};
}

// A number as a drawing shows it: in the design's unit, with two decimals.
std::string number(double mm, LengthUnit unit) {
    double v = std::round(toUnit(mm, unit) * 100) / 100;
    if (v == 0) v = 0;  // no -0.00
    char buf[64];
    const auto r = std::to_chars(buf, buf + sizeof buf, v, std::chars_format::fixed, 2);
    return std::string(buf, r.ptr);
}

// ---- Finding a step's faces on a finished body --------------------------------------

// Checks whether a face's name says it came from `want` (or, when `prefix`,
// from a name starting with it): its own name, or one of the names it was
// merged from, without any "#k".
bool named(const std::string& name, std::string_view want, bool prefix) {
    std::string_view rest = name;
    while (true) {
        const auto plus = rest.find('+');
        const auto part = nameStem(rest.substr(0, plus));
        if (prefix ? part.substr(0, want.size()) == want : part == want) return true;
        if (plus == std::string_view::npos) return false;
        rest.remove_prefix(plus + 1);
    }
}

std::vector<int> facesNamed(const ShapeNames& names, std::string_view want, bool prefix = false) {
    std::vector<int> out;
    for (std::size_t i = 0; i < names.faces.size(); ++i)
        if (named(names.faces[i], want, prefix)) out.push_back(static_cast<int>(i));
    return out;
}

std::vector<int> edgesOf(const kernel::Elements& el, const std::vector<int>& faces) {
    std::vector<int> out;
    for (std::size_t e = 0; e < el.edgeFaces.size(); ++e)
        for (const int f : el.edgeFaces[e])
            if (std::find(faces.begin(), faces.end(), f) != faces.end()) {
                out.push_back(static_cast<int>(e));
                break;
            }
    return out;
}

// The points of faces where an extension line can start: their edges' ends,
// and their whole circles.
End endOf(const kernel::Elements& el, const std::vector<int>& faces) {
    End out;
    for (const int e : edgesOf(el, faces)) {
        const auto& edge = el.edges[static_cast<std::size_t>(e)];
        const auto& ends = el.edgeVertices[static_cast<std::size_t>(e)];
        if (edge.geom == kernel::GeomKind::Circle && ends.size() <= 1)
            out.circles.push_back({edge.center, edge.direction, edge.radius});
        for (const int v : ends) out.points.push_back(el.vertices[static_cast<std::size_t>(v)].center);
    }
    return out;
}

// The faces of `faces` that are flat and square to `dir`, at the same place as
// the first of them that is.
std::vector<int> flatAt(const kernel::Elements& el, const std::vector<int>& faces, Vec3& dir, double& where) {
    std::vector<int> out;
    for (const int f : faces) {
        const auto& face = el.faces[static_cast<std::size_t>(f)];
        if (face.geom != kernel::GeomKind::Plane) continue;
        if (out.empty() && length(dir) == 0) dir = face.direction;
        if (std::abs(std::abs(dot(face.direction, dir)) - 1) > kTiny) continue;
        const double at = dot(face.center, dir);
        if (out.empty()) where = at;
        if (std::abs(at - where) > kTiny) continue;
        out.push_back(f);
    }
    return out;
}

struct Body {
    int shape = 0;
    const ShapeNames* names = nullptr;
};

// A length between two sets of flat faces on one body, square to the same way.
std::optional<ModelSize> between(const std::vector<Body>& bodies, std::string key, const FeatureId& step,
                                 std::string_view a, bool aPrefix, std::string_view b, bool bPrefix) {
    for (const auto& body : bodies) {
        const auto& el = body.names->elements;
        Vec3 dir{};
        double whereA = 0, whereB = 0;
        const auto fa = flatAt(el, facesNamed(*body.names, a, aPrefix), dir, whereA);
        if (fa.empty()) continue;
        const auto fb = flatAt(el, facesNamed(*body.names, b, bPrefix), dir, whereB);
        if (fb.empty() || std::abs(whereB - whereA) < kTiny) continue;
        ModelSize s;
        s.key = std::move(key);
        s.step = step;
        s.value = std::abs(whereB - whereA);
        s.dir = unit(dir);
        s.from = endOf(el, fa);
        s.to = endOf(el, fb);
        return s;
    }
    return std::nullopt;
}

// A Diameter or Radius of round faces on one body.
std::optional<ModelSize> round(const std::vector<Body>& bodies, std::string key, const FeatureId& step,
                               SizeKind kind, std::string_view faces, bool prefix, double radius) {
    for (const auto& body : bodies) {
        const auto& el = body.names->elements;
        std::vector<int> found;
        for (const int f : facesNamed(*body.names, faces, prefix)) {
            const auto& face = el.faces[static_cast<std::size_t>(f)];
            if (face.geom == kernel::GeomKind::Cylinder && std::abs(face.radius - radius) < 1e-4)
                found.push_back(f);
        }
        if (found.empty()) continue;
        ModelSize s;
        s.key = std::move(key);
        s.step = step;
        s.kind = kind;
        s.value = radius;
        s.shape = body.shape;
        s.edges = edgesOf(el, found);
        return s;
    }
    return std::nullopt;
}

// The parameter a formula is, if it's just a parameter's name.
std::string parameterOf(const Document& doc, std::string formula) {
    const auto first = formula.find_first_not_of(" \t");
    if (first == std::string::npos) return {};
    formula = formula.substr(first, formula.find_last_not_of(" \t") - first + 1);
    return doc.parameters().find(formula) ? formula : std::string();
}

// A sketch's dimensions, in the design.
void sketchSizes(const Document& doc, const SketchFeature& sketch, const FeatureResult& result,
                 std::vector<ModelSize>& out) {
    if (!result.sketch || !result.plane) return;
    const auto& axes = *result.plane;
    const Vec3 normal = unit(cross(axes.x, axes.y));
    sketch::Sketch solved = sketch.sketch();
    solved.entities = result.sketch->entities;
    const auto to3 = [&](const sketch::Point2& p) {
        return add(axes.origin, add(mul(axes.x, p.x), mul(axes.y, p.y)));
    };
    for (const auto& c : solved.constraints) {
        if (!sketch::isDimension(c.kind) || c.kind == sketch::ConstraintKind::Angle) continue;
        ModelSize s;
        s.key = sketch.id().toString() + "/" + c.id.toString();
        s.step = sketch.id();
        s.parameter = parameterOf(doc, c.expression);
        s.lookAlong = normal;
        if (c.kind == sketch::ConstraintKind::Radius || c.kind == sketch::ConstraintKind::Diameter) {
            if (c.entities.empty()) continue;
            const auto* e = solved.find(c.entities[0]);
            if (!e) continue;
            s.kind = c.kind == sketch::ConstraintKind::Radius ? SizeKind::Radius : SizeKind::Diameter;
            if (const auto* circle = std::get_if<sketch::CircleShape>(&e->shape)) {
                s.circle = {to3(circle->center), normal, circle->radius};
            } else if (const auto* arc = std::get_if<sketch::ArcShape>(&e->shape)) {
                s.circle = {to3(arc->center), normal, arc->radius};
                const double m = (arc->startAngle + arc->endAngle) / 2;
                s.arcMiddle = to3(
                    {arc->center.x + arc->radius * std::cos(m), arc->center.y + arc->radius * std::sin(m)});
            } else {
                continue;
            }
            s.value = s.circle.radius;
            out.push_back(std::move(s));
            continue;
        }
        std::optional<sketch::Point2> pa, pb;
        if (c.kind == sketch::ConstraintKind::Length) {
            if (c.entities.empty()) continue;
            pa = sketch::pointOf(solved, {c.entities[0], sketch::PointRole::Start});
            pb = sketch::pointOf(solved, {c.entities[0], sketch::PointRole::End});
        } else if (c.points.size() >= 2) {
            pa = sketch::pointOf(solved, c.points[0]);
            pb = sketch::pointOf(solved, c.points[1]);
        }
        if (!pa || !pb) continue;
        const Point3 a = to3(*pa), b = to3(*pb);
        if (c.kind == sketch::ConstraintKind::HorizontalDistance) {
            s.dir = unit(axes.x);
        } else if (c.kind == sketch::ConstraintKind::VerticalDistance) {
            s.dir = unit(axes.y);
        } else {
            s.dir = unit(sub(b, a));
        }
        s.value = std::abs(dot(sub(b, a), s.dir));
        if (s.value < kTiny) continue;
        s.from.points = {a};
        s.to.points = {b};
        out.push_back(std::move(s));
    }
}

}  // namespace

std::vector<ModelSize> modelSizes(const Document& doc, const RebuildReport& report,
                                  const std::vector<FeatureId>& bodyIds) {
    std::vector<ModelSize> out;
    std::vector<Body> bodies;
    for (std::size_t i = 0; i < bodyIds.size(); ++i) {
        const auto* r = report.result(bodyIds[i]);
        if (r && r->names) bodies.push_back({static_cast<int>(i), r->names.get()});
    }
    if (bodies.empty()) return out;
    std::set<FeatureId> sketchesDone;
    const auto push = [&](std::optional<ModelSize> s) {
        if (s) out.push_back(std::move(*s));
    };
    for (std::size_t i = 0; i < doc.featureCount(); ++i) {
        const auto& f = doc.featureAt(i);
        const auto* r = report.result(f.id());
        if (!r || r->status != FeatureStatus::Ok || f.type() == FeatureType::Sketch) continue;
        for (const auto& s : f.sketchInputs()) {
            if (!sketchesDone.insert(s).second) continue;
            const auto* sk = dynamic_cast<const SketchFeature*>(doc.find(s));
            const auto* sr = report.result(s);
            if (sk && sr) sketchSizes(doc, *sk, *sr, out);
        }
        const std::size_t before = out.size();
        const std::string me = shortId(f.id().toString());
        const std::string id = f.id().toString();
        switch (f.type()) {
            case FeatureType::Box:
                push(between(bodies, id + "/size_x", f.id(), me + "/left", false, me + "/right", false));
                push(between(bodies, id + "/size_y", f.id(), me + "/front", false, me + "/back", false));
                push(between(bodies, id + "/size_z", f.id(), me + "/bottom", false, me + "/top", false));
                break;
            case FeatureType::Cylinder:
                push(round(bodies, id + "/radius", f.id(), SizeKind::Diameter, me + "/side", false,
                           f.number("radius").value_or(0)));
                push(between(bodies, id + "/height", f.id(), me + "/bottom", false, me + "/top", false));
                break;
            case FeatureType::Extrude: {
                // From each shape's start to its end, for the shape whose outline comes first.
                for (const auto& body : bodies) {
                    std::string first;
                    for (const auto fi : facesNamed(*body.names, me + "/end:", true)) {
                        const std::string n(nameStem(body.names->faces[static_cast<std::size_t>(fi)]));
                        const auto at = n.find(me + "/end:");
                        const std::string outline = n.substr(at + me.size() + 5, 8);
                        if (first.empty() || outline < first) first = outline;
                    }
                    if (first.empty()) continue;
                    auto s = between({body}, id + "/distance", f.id(), me + "/start:" + first, false,
                                     me + "/end:" + first, false);
                    if (!s) {
                        // A cut's start is gone: from its sketch's plane instead.
                        const auto* ex = dynamic_cast<const ExtrudeFeature*>(&f);
                        const auto* sr = ex ? report.result(ex->sketch()) : nullptr;
                        const auto& el = body.names->elements;
                        Vec3 dir{};
                        double where = 0;
                        const auto ends =
                            flatAt(el, facesNamed(*body.names, me + "/end:" + first), dir, where);
                        if (!sr || !sr->plane || !sr->sketch || ends.empty()) break;
                        const auto& axes = *sr->plane;
                        if (std::abs(std::abs(dot(unit(cross(axes.x, axes.y)), dir)) - 1) > kTiny) break;
                        ModelSize m;
                        m.key = id + "/distance";
                        m.step = f.id();
                        m.dir = unit(dir);
                        m.value = std::abs(dot(axes.origin, m.dir) - where);
                        m.to = endOf(el, ends);
                        for (const auto& e : sr->sketch->entities) {
                            if (e.construction) continue;
                            sketch::Sketch one;
                            one.entities = {e};
                            for (const auto& p : sketch::pointsOf(e))
                                if (const auto q = sketch::pointOf(one, p))
                                    m.from.points.push_back(
                                        add(axes.origin, add(mul(axes.x, q->x), mul(axes.y, q->y))));
                        }
                        if (m.value > kTiny && !m.from.points.empty()) s = std::move(m);
                    }
                    push(std::move(s));
                    break;
                }
                break;
            }
            case FeatureType::Hole: {
                const auto& hole = static_cast<const HoleFeature&>(f);
                auto s = round(bodies, id + "/diameter", f.id(), SizeKind::Diameter, me + "/wall:", true,
                               hole.diameter() / 2);
                if (s) {
                    s->counted = true;
                    s->suffix =
                        hole.through() ? " through" : ", " + number(hole.depth(), doc.lengthUnit()) + " deep";
                }
                push(std::move(s));
                break;
            }
            case FeatureType::Fillet: {
                auto s = round(bodies, id + "/radius", f.id(), SizeKind::Radius, me + "/round:", true,
                               f.number("radius").value_or(0));
                if (s) s->counted = true;
                push(std::move(s));
                break;
            }
            case FeatureType::Shell: {
                // From the first inside wall (by name) that's flat to the outside face it's the inside of.
                for (const auto& body : bodies) {
                    std::vector<std::string> inside;
                    for (const auto fi : facesNamed(*body.names, me + "/inside:", true))
                        inside.push_back(
                            std::string(nameStem(body.names->faces[static_cast<std::size_t>(fi)])));
                    std::sort(inside.begin(), inside.end());
                    std::optional<ModelSize> s;
                    for (const auto& n : inside) {
                        const auto at = n.find(me + "/inside:");
                        const auto plus = n.find('+', at);
                        const std::string outer = n.substr(
                            at + me.size() + 8,
                            plus == std::string::npos ? std::string::npos : plus - at - me.size() - 8);
                        s = between({body}, id + "/thickness", f.id(), outer, false, me + "/inside:" + outer,
                                    false);
                        if (s) break;
                    }
                    if (s) {
                        push(std::move(s));
                        break;
                    }
                }
                break;
            }
            default:
                break;
        }
        // Its numbers that are just a parameter (a Cylinder's radius is shown as a diameter: not that).
        for (std::size_t k = before; k < out.size(); ++k) {
            const std::string number = out[k].key.substr(out[k].key.find('/') + 1);
            if (f.type() == FeatureType::Cylinder && number == "radius") continue;
            out[k].parameter = parameterOf(doc, f.formula(number));
        }
    }
    return out;
}

const std::vector<std::string>& numbersShown(FeatureType type) {
    static const std::vector<std::string> none, box{"size_x", "size_y", "size_z"},
        cylinder{"radius", "height"}, extrude{"distance"}, hole{"diameter"}, fillet{"radius"},
        shell{"thickness"};
    switch (type) {
        case FeatureType::Box:
            return box;
        case FeatureType::Cylinder:
            return cylinder;
        case FeatureType::Extrude:
            return extrude;
        case FeatureType::Hole:
            return hole;
        case FeatureType::Fillet:
            return fillet;
        case FeatureType::Shell:
            return shell;
        default:
            return none;
    }
}

// ---- Putting sizes on views -------------------------------------------------------

namespace {

// The points of a view's lines that a size can measure to: each line's ends,
// and the furthest points of its arcs and circles.
std::vector<Point2> keyPoints(const kernel::ProjectedView& lines) {
    std::vector<Point2> out;
    const auto arc = [&](const Point2& c, double r, double a0, double a1) {
        out.push_back({c.x + r * std::cos(a0), c.y + r * std::sin(a0)});
        out.push_back({c.x + r * std::cos(a1), c.y + r * std::sin(a1)});
        for (int q = -4; q <= 8; ++q) {
            const double a = q * kPi / 2;
            if (a > a0 && a < a1) out.push_back({c.x + r * std::cos(a), c.y + r * std::sin(a)});
        }
    };
    for (const auto* list : {&lines.visible, &lines.hidden}) {
        for (const auto& l : *list) {
            if (const auto* s = std::get_if<kernel::Line2>(&l.curve)) {
                out.push_back(s->start);
                out.push_back(s->end);
            } else if (const auto* a = std::get_if<kernel::Arc2>(&l.curve)) {
                arc(a->center, a->radius, a->startAngle, a->endAngle);
            } else if (const auto* c = std::get_if<kernel::Circle2>(&l.curve)) {
                arc(c->center, c->radius, 0, 2 * kPi);
            } else {
                for (const auto& p : std::get<kernel::Polyline2>(l.curve).points) out.push_back(p);
            }
        }
    }
    return out;
}

// Where an end's points are on the paper, the way across a length (its y if
// it's across the paper, its x if it's up it).
std::vector<double> nearOf(const End& end, const Frame& f, bool across) {
    std::vector<double> out;
    const auto take = [&](const Point3& p) {
        const auto q = onPaper(f, p);
        out.push_back(across ? q.y : q.x);
    };
    for (const auto& p : end.points) take(p);
    for (const auto& c : end.circles) {
        // A circle's furthest points that way on the paper.
        const Vec3 w = across ? f.up : f.right;
        const Vec3 in = sub(w, mul(c.axis, dot(w, c.axis)));
        if (length(in) < kTiny) {
            take(c.center);
            continue;
        }
        take(add(c.center, mul(unit(in), c.radius)));
        take(sub(c.center, mul(unit(in), c.radius)));
    }
    return out;
}

// Where a length lies on a view: across the paper (1), up it (2), or neither (0).
int lies(const Frame& f, const Vec3& dir) {
    if (std::abs(dot(dir, f.look)) > kTiny) return 0;
    if (std::abs(std::abs(dot(dir, f.right)) - 1) < kTiny) return 1;
    if (std::abs(std::abs(dot(dir, f.up)) - 1) < kTiny) return 2;
    return 0;
}

// The circles (or arcs) of a round size seen end-on in a view, from its edges'
// lines: each one's center, radius and arc (if it's an arc), visible ones first.
struct Seen {
    Point2 center{};
    double radius = 0;
    std::optional<std::pair<double, double>> arc;
    bool visible = true;
};

std::vector<Seen> seenIn(const ModelSize& s, const SizedView& v) {
    std::vector<Seen> out;
    for (const bool vis : {true, false}) {
        for (const auto& l : vis ? v.lines->visible : v.lines->hidden) {
            if (l.shape != s.shape || std::find(s.edges.begin(), s.edges.end(), l.edge) == s.edges.end())
                continue;
            Seen seen;
            seen.visible = vis;
            if (const auto* c = std::get_if<kernel::Circle2>(&l.curve)) {
                seen.center = c->center;
                seen.radius = c->radius;
            } else if (const auto* a = std::get_if<kernel::Arc2>(&l.curve); a && s.kind == SizeKind::Radius) {
                seen.center = a->center;
                seen.radius = a->radius;
                seen.arc = std::make_pair(a->startAngle, a->endAngle);
            } else {
                continue;
            }
            if (std::abs(seen.radius - s.value) > 1e-4) continue;
            const bool again = std::any_of(out.begin(), out.end(), [&](const Seen& o) {
                return std::hypot(o.center.x - seen.center.x, o.center.y - seen.center.y) < 1e-4;
            });
            if (!again) out.push_back(seen);
        }
    }
    return out;
}

std::string prefixFor(SizeKind kind) {
    return kind == SizeKind::Diameter ? "\xC3\x98" : kind == SizeKind::Radius ? "R" : "";
}

}  // namespace

std::vector<std::vector<Assigned>> assign(const std::vector<ModelSize>& model,
                                          const std::vector<SizedView>& views, LengthUnit unit) {
    std::vector<std::vector<Assigned>> out(views.size());
    std::vector<Frame> frames;
    for (const auto& v : views) frames.push_back(frameOf(v.direction));
    // The way each placed length measures, and each placed diameter (axis, size), for overall sizes.
    std::vector<Vec3> measured;
    std::vector<std::pair<Vec3, double>> diameters;
    // Where each placed length's ends are, along the way it measures (mm): one
    // that measures the same as another isn't shown twice.
    std::vector<std::array<double, 2>> spans;
    const auto spanOf = [](const ModelSize& m) {
        const auto along = [&](const End& e) {
            return e.points.empty() ? dot(e.circles.front().center, m.dir) : dot(e.points.front(), m.dir);
        };
        const double a = along(m.from), b = along(m.to);
        return std::array<double, 2>{std::min(a, b), std::max(a, b)};
    };

    for (const auto& s : model) {
        if (s.kind == SizeKind::Length) {
            const auto span = spanOf(s);
            bool again = false;
            for (std::size_t i = 0; i < measured.size() && !again; ++i) {
                const double sign = dot(measured[i], s.dir);
                if (std::abs(std::abs(sign) - 1) > kTiny) continue;
                // The same line, measured the other way round, has its ends the other way.
                const auto other = sign > 0 ? spans[i] : std::array<double, 2>{-spans[i][1], -spans[i][0]};
                again = std::abs(other[0] - span[0]) < 1e-6 && std::abs(other[1] - span[1]) < 1e-6;
            }
            if (again) continue;
        }
        std::optional<std::size_t> best;
        bool bestVisible = false;
        std::vector<Seen> bestSeen;
        for (std::size_t i = 0; i < views.size(); ++i) {
            const auto& v = views[i];
            if (!v.usable) continue;
            const auto& f = frames[i];
            if (s.lookAlong && std::abs(std::abs(dot(*s.lookAlong, f.look)) - 1) > kTiny) continue;
            bool visible = true;
            std::vector<Seen> seen;
            if (s.kind == SizeKind::Length) {
                if (!lies(f, s.dir)) continue;
            } else if (s.shape >= 0) {
                seen = seenIn(s, v);
                if (seen.empty()) continue;
                visible = seen.front().visible;
            }
            const bool better = !best || (visible && !bestVisible) ||
                                (visible == bestVisible && out[i].size() < out[*best].size());
            if (better) {
                best = i;
                bestVisible = visible;
                bestSeen = std::move(seen);
            }
        }
        if (!best) continue;
        const auto& f = frames[*best];
        Assigned a;
        a.key = s.key;
        a.step = s.step;
        a.kind = s.kind;
        a.parameter = s.parameter;
        if (s.kind == SizeKind::Length) {
            a.value = s.value;
            a.across = lies(f, s.dir) == 1;
            const Vec3 w = a.across ? f.right : f.up;
            const auto along = [&](const End& e) {
                return e.points.empty() ? dot(e.circles.front().center, w) : dot(e.points.front(), w);
            };
            double pa = along(s.from), pb = along(s.to);
            auto na = nearOf(s.from, f, a.across), nb = nearOf(s.to, f, a.across);
            if (pa > pb) {
                std::swap(pa, pb);
                std::swap(na, nb);
            }
            a.a = pa;
            a.b = pb;
            a.nearA = std::move(na);
            a.nearB = std::move(nb);
            a.text = number(s.value, unit);
            measured.push_back(s.dir);
            spans.push_back(spanOf(s));
        } else {
            a.value = s.kind == SizeKind::Diameter ? 2 * s.value : s.value;
            int count = 1;
            if (s.shape >= 0) {
                // The leader points at the top right one of its circles.
                std::vector<Seen> pick;
                for (const auto& seen : bestSeen)
                    if (seen.visible == bestVisible) pick.push_back(seen);
                const auto& top =
                    *std::max_element(pick.begin(), pick.end(), [](const Seen& p, const Seen& q) {
                        return p.center.y != q.center.y ? p.center.y < q.center.y : p.center.x < q.center.x;
                    });
                a.center = top.center;
                a.radius = top.radius;
                if (top.arc) a.at = (top.arc->first + top.arc->second) / 2;
                count = static_cast<int>(bestSeen.size());
            } else {
                a.center = onPaper(f, s.circle.center);
                a.radius = s.circle.radius;
                if (s.arcMiddle) {
                    const auto m = onPaper(f, *s.arcMiddle);
                    a.at = std::atan2(m.y - a.center.y, m.x - a.center.x);
                }
            }
            a.text = (s.counted && count > 1 ? std::to_string(count) + "\xC3\x97 " : std::string()) +
                     prefixFor(s.kind) + number(a.value, unit) + s.suffix;
            // Seen end-on, so its axis is the way the view looks.
            if (s.kind == SizeKind::Diameter) diameters.push_back({f.look, a.value});
        }
        out[*best].push_back(std::move(a));
    }

    // Overall sizes, for each direction no size measures yet.
    const std::array<Vec3, 3> axes = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
    const char* axisNames[] = {"x", "y", "z"};
    for (std::size_t k = 0; k < 3; ++k) {
        const auto& axis = axes[k];
        if (std::any_of(measured.begin(), measured.end(),
                        [&](const Vec3& d) { return std::abs(std::abs(dot(d, axis)) - 1) < kTiny; }))
            continue;
        std::optional<std::size_t> best;
        for (std::size_t i = 0; i < views.size(); ++i) {
            if (!views[i].usable || !lies(frames[i], axis)) continue;
            if (!best || out[i].size() < out[*best].size()) best = i;
        }
        if (!best) continue;
        const auto& v = views[*best];
        const auto& f = frames[*best];
        Assigned a;
        a.key = std::string("overall/") + axisNames[k];
        a.across = lies(f, axis) == 1;
        a.a = a.across ? v.lo.x : v.lo.y;
        a.b = a.across ? v.hi.x : v.hi.y;
        a.value = a.b - a.a;
        // A diameter round the whole part says it already.
        if (std::any_of(diameters.begin(), diameters.end(), [&](const std::pair<Vec3, double>& d) {
                return std::abs(dot(d.first, axis)) < kTiny && std::abs(d.second - a.value) < 1e-4;
            }))
            continue;
        for (const auto& p : keyPoints(*v.lines)) {
            const double along = a.across ? p.x : p.y, other = a.across ? p.y : p.x;
            if (std::abs(along - a.a) < 1e-6) a.nearA.push_back(other);
            if (std::abs(along - a.b) < 1e-6) a.nearB.push_back(other);
        }
        if (a.value < kTiny || a.nearA.empty() || a.nearB.empty()) continue;
        a.text = number(a.value, unit);
        out[*best].push_back(std::move(a));
    }
    return out;
}

// ---- Center lines and picked sizes ----------------------------------------------------

namespace {

// A round edge's circle, from its vertices and middle: a whole circle's middle
// is its center; an arc's is on the line from its chord's middle out through
// the middle of the arc, sin(t/2)/(t/2) of the radius from its center.
Circle3 circleOf(const kernel::ElementInfo& info, const std::vector<Point3>& ends,
                 std::optional<Point3>* middle = nullptr) {
    Circle3 c{info.center, unit(info.direction), info.radius};
    const double turn = info.radius > 0 ? info.size / info.radius : 0;
    if (ends.size() < 2 || turn >= 2 * kPi - 1e-6 || turn < kTiny) return c;
    const Point3 chord = mul(add(ends[0], ends[1]), 0.5);
    const Vec3 out = unit(sub(info.center, chord));
    if (length(out) < kTiny) return c;
    const double half = turn / 2;
    c.center = sub(info.center, mul(out, info.radius * std::sin(half) / half));
    if (middle) *middle = add(c.center, mul(out, info.radius));
    return c;
}

}  // namespace

std::vector<Axis3> axesOf(const RebuildReport& report, const std::vector<FeatureId>& bodies) {
    std::vector<Axis3> out;
    for (const auto& body : bodies) {
        const auto* r = report.result(body);
        if (!r || !r->names) continue;
        const auto& el = r->names->elements;
        // Each round face, by its axis and radius: where it starts and ends
        // along its axis, and how much of the way round it goes (its area over
        // its length).
        struct Round {
            Point3 at{};  // a point on its axis
            Vec3 axis{};
            double radius = 0, lo = 0, hi = 0, area = 0;
        };
        std::vector<Round> rounds;
        for (std::size_t f = 0; f < el.faces.size(); ++f) {
            const auto& face = el.faces[f];
            if (face.geom != kernel::GeomKind::Cylinder || face.radius <= 0) continue;
            Round round;
            round.axis = unit(face.direction);
            round.radius = face.radius;
            bool any = false;
            for (std::size_t e = 0; e < el.edges.size(); ++e) {
                const auto& edge = el.edges[e];
                if (edge.geom != kernel::GeomKind::Circle || std::abs(edge.radius - face.radius) > 1e-6)
                    continue;
                const auto& faces = el.edgeFaces[e];
                if (std::find(faces.begin(), faces.end(), static_cast<int>(f)) == faces.end()) continue;
                std::vector<Point3> ends;
                for (const int v : el.edgeVertices[e])
                    ends.push_back(el.vertices[static_cast<std::size_t>(v)].center);
                const auto c = circleOf(edge, ends);
                const double along = dot(c.center, round.axis);
                if (!any) {
                    round.at = c.center;
                    round.lo = round.hi = along;
                    any = true;
                }
                round.lo = std::min(round.lo, along);
                round.hi = std::max(round.hi, along);
            }
            if (!any || round.hi - round.lo < kTiny) continue;
            round.area = face.size;
            // The same cylinder split into pieces is one, with their areas added.
            auto same = std::find_if(rounds.begin(), rounds.end(), [&](const Round& o) {
                const Vec3 off = sub(round.at, o.at);
                return length(cross(o.axis, round.axis)) < 1e-6 && std::abs(o.radius - round.radius) < 1e-6 &&
                       length(cross(off, o.axis)) < 1e-6 && std::abs(o.lo - round.lo) < 1e-6 &&
                       std::abs(o.hi - round.hi) < 1e-6;
            });
            if (same == rounds.end()) {
                rounds.push_back(round);
            } else {
                same->area += round.area;
            }
        }
        for (const auto& round : rounds) {
            // All the way round (a fillet's is only part of the way).
            if (round.area < 0.99 * 2 * kPi * round.radius * (round.hi - round.lo)) continue;
            const Point3 base = sub(round.at, mul(round.axis, dot(round.at, round.axis)));
            out.push_back({add(base, mul(round.axis, round.lo)), add(base, mul(round.axis, round.hi))});
        }
    }
    return out;
}

namespace {

// An edge a picked size measures, in the model.
struct PickedEdge {
    bool round = false;
    Point3 a{}, b{};  // a straight one's ends
    Circle3 circle;   // a round one's
    std::optional<Point3> arcMiddle;
    int shape = -1, edge = -1;  // where it is among a view's lines, if it was found
};

std::optional<PickedEdge> edgeFrom(const kernel::ElementInfo& info, const std::vector<Point3>& ends) {
    PickedEdge e;
    if (info.geom == kernel::GeomKind::Line) {
        if (ends.size() == 2) {
            e.a = ends[0];
            e.b = ends[1];
        } else {
            const Vec3 half = mul(unit(info.direction), info.size / 2);
            e.a = sub(info.center, half);
            e.b = add(info.center, half);
        }
        return e;
    }
    if (info.geom == kernel::GeomKind::Circle && info.radius > 0) {
        e.round = true;
        e.circle = circleOf(info, ends, &e.arcMiddle);
        return e;
    }
    return std::nullopt;
}

// The finished body a step's body ends up in: itself, or the one made from it by later steps.
FeatureId finishedBody(const Document& doc, const RebuildReport& report, const FeatureId& step) {
    const auto& bodies = report.bodies();
    if (std::find(bodies.begin(), bodies.end(), step) != bodies.end()) return step;
    for (const auto& body : bodies) {
        std::vector<FeatureId> todo{body};
        std::set<FeatureId> seen;
        while (!todo.empty()) {
            const auto id = todo.back();
            todo.pop_back();
            if (!seen.insert(id).second) continue;
            if (id == step) return body;
            if (const auto* f = doc.find(id))
                for (const auto& d : f->dependencies()) todo.push_back(d);
        }
    }
    return {};
}

// An angle as a drawing shows it: in degrees, to a tenth, without ".0".
std::string degreesText(double radians) {
    double v = std::round(radians * 180 / kPi * 10) / 10;
    if (v == 0) v = 0;
    char buf[64];
    const auto r = std::to_chars(buf, buf + sizeof buf, v, std::chars_format::fixed, 1);
    std::string out(buf, r.ptr);
    if (out.size() > 2 && out.compare(out.size() - 2, 2, ".0") == 0) out.resize(out.size() - 2);
    return out + "\xC2\xB0";
}

}  // namespace

Picked measurePicked(const Document& doc, const RebuildReport& report, const std::vector<FeatureId>& bodies,
                     const PickedSize& p, const SizedView& view, const std::string& sheetName,
                     const std::string& viewName, LengthUnit lengthUnit) {
    Picked out;
    const std::string who = p.name + " on " + sheetName;
    const auto bad = [&](const std::string& why) {
        out.issue = Diagnostic{"drawing.size_picked", Severity::Warning, who + " can't be drawn: " + why, {}};
        out.size.reset();
        return out;
    };
    if (!view.usable || !view.lines)
        return bad(
            viewName +
            " is an Iso view, or has nothing on it, and sizes go only on a view that looks straight at the "
            "part. Remove it and pick it again on another view.");
    const Frame f = frameOf(view.direction);

    // Each pick's edge: on its finished body if it's still there, or where it last was.
    std::vector<PickedEdge> edges;
    bool gone = false;
    for (const auto& pick : p.picks) {
        auto body = finishedBody(doc, report, pick.body);
        // Its step is gone (deleted): an edge with exactly its name on a body that's left is still it.
        if (body.isNil())
            for (const auto& b : report.bodies()) {
                const auto* r = report.result(b);
                if (r && r->names && r->names->find(pick.ref.kind, pick.ref.name) >= 0) {
                    body = b;
                    break;
                }
            }
        const auto* r = body.isNil() ? nullptr : report.result(body);
        std::optional<PickedEdge> e;
        if (r && r->status == FeatureStatus::Ok && r->names && pick.ref.kind == kernel::TopoKind::Edge) {
            const auto found = resolve(pick.ref, *r->names);
            if (found.found()) {
                const auto& el = r->names->elements;
                std::vector<Point3> ends;
                for (const int v : el.edgeVertices[static_cast<std::size_t>(found.index)])
                    ends.push_back(el.vertices[static_cast<std::size_t>(v)].center);
                e = edgeFrom(el.edges[static_cast<std::size_t>(found.index)], ends);
                if (e) {
                    const auto shape = std::find(bodies.begin(), bodies.end(), body);
                    e->shape = shape == bodies.end() ? -1 : static_cast<int>(shape - bodies.begin());
                    e->edge = found.index;
                } else {
                    return bad(
                        "it was picked on an edge that's neither straight nor round. Remove it and pick "
                        "straight or round edges.");
                }
            }
        }
        if (!e) {
            gone = true;
            e = edgeFrom(pick.ref.signature, {});
            if (!e) return bad("an edge it measured is gone from the part. Remove it, or pick it again.");
        }
        edges.push_back(*e);
    }
    const auto count = [&](std::size_t want) { return edges.size() == want; };

    Assigned a;
    a.key = p.key();
    a.name = p.name;
    a.gone = gone;
    const auto P = [&](const Point3& q) { return onPaper(f, q); };
    const bool flat = [&] {
        for (const auto& e : edges)
            if (!e.round && std::abs(dot(unit(sub(e.b, e.a)), f.look)) > 1e-6) return false;
        return true;
    }();
    switch (p.kind) {
        case PickedKind::Horizontal:
        case PickedKind::Vertical: {
            a.kind = SizeKind::Length;
            a.across = p.kind == PickedKind::Horizontal;
            const char* way = a.across ? "across" : "up";
            const auto along = [&](const Point2& q) { return a.across ? q.x : q.y; };
            const auto other = [&](const Point2& q) { return a.across ? q.y : q.x; };
            struct Place {
                double at = 0;
                std::vector<double> near;
            };
            std::vector<Place> places;
            if (count(1)) {
                if (edges[0].round)
                    return bad(
                        "it measures one round edge. For a hole's size, pick diameter or radius; to "
                        "measure from it, pick a second edge.");
                for (const auto& q : {P(edges[0].a), P(edges[0].b)}) places.push_back({along(q), {other(q)}});
            } else if (count(2)) {
                for (const auto& e : edges) {
                    if (e.round) {
                        const auto c = P(e.circle.center);
                        places.push_back({along(c), {other(c)}});
                        continue;
                    }
                    const auto qa = P(e.a), qb = P(e.b);
                    if (std::abs(along(qa) - along(qb)) > 1e-6)
                        return bad(std::string("one of its edges slants ") + way + " the paper on " +
                                   viewName +
                                   ", so there's no one place to measure it from. Pick edges that run square "
                                   "to the way it measures, or round edges (it measures to their centers).");
                    places.push_back({along(qa), {other(qa), other(qb)}});
                }
            } else {
                return bad("a horizontal or vertical size measures one straight edge, or between two edges.");
            }
            if (places[0].at > places[1].at) std::swap(places[0], places[1]);
            a.a = places[0].at;
            a.b = places[1].at;
            a.nearA = places[0].near;
            a.nearB = places[1].near;
            a.value = a.b - a.a;
            if (a.value < 1e-6)
                return bad(std::string("what it measures is lined up ") + (a.across ? "up" : "across") +
                           " the paper on " + viewName + ", so it's 0 mm " + way + " it. Pick " +
                           (a.across ? "vertical" : "horizontal") + " instead.");
            a.text = number(a.value, lengthUnit);
            break;
        }
        case PickedKind::Aligned: {
            a.kind = SizeKind::Aligned;
            Point3 from{}, to{};
            // The foot of a point on a straight edge's line.
            const auto foot = [](const Point3& q, const PickedEdge& e) {
                const Vec3 d = unit(sub(e.b, e.a));
                return add(e.a, mul(d, dot(sub(q, e.a), d)));
            };
            if (count(1)) {
                if (edges[0].round)
                    return bad("it measures one round edge. For a hole's size, pick diameter or radius.");
                from = edges[0].a;
                to = edges[0].b;
            } else if (count(2)) {
                const auto& e = edges[0];
                const auto& g = edges[1];
                if (e.round && g.round) {
                    from = e.circle.center;
                    to = g.circle.center;
                } else if (e.round || g.round) {
                    const auto& c = e.round ? e : g;
                    const auto& l = e.round ? g : e;
                    from = c.circle.center;
                    to = foot(from, l);
                } else {
                    if (length(cross(unit(sub(e.b, e.a)), unit(sub(g.b, g.a)))) > 1e-6)
                        return bad(
                            "its two straight edges aren't parallel, so they aren't one distance apart. "
                            "Pick angle to measure the angle between them.");
                    from = mul(add(e.a, e.b), 0.5);
                    to = foot(from, g);
                }
            } else {
                return bad("an aligned size measures one straight edge, or between two edges.");
            }
            const Vec3 d = sub(to, from);
            a.value = length(d);
            if (a.value < 1e-6)
                return bad("what it measures is 0 mm long: its two edges touch. Pick others.");
            if (std::abs(dot(unit(d), f.look)) > 1e-6)
                return bad("what it measures slants toward you on " + viewName +
                           ", so it isn't its true length there. Remove it and pick it again on a view that "
                           "looks square at it.");
            a.from = P(from);
            a.to = P(to);
            a.text = number(a.value, lengthUnit);
            break;
        }
        case PickedKind::Diameter:
        case PickedKind::Radius: {
            a.kind = p.kind == PickedKind::Diameter ? SizeKind::Diameter : SizeKind::Radius;
            if (!count(1) || !edges[0].round)
                return bad(std::string("a ") + pickedKindName(p.kind) +
                           " measures one round edge: a circle or an arc.");
            const auto& e = edges[0];
            if (std::abs(std::abs(dot(e.circle.axis, f.look)) - 1) > 1e-6)
                return bad("its round edge is seen side-on on " + viewName +
                           ", not as a circle. Remove it and pick it again on a view that looks along the "
                           "hole.");
            a.center = P(e.circle.center);
            a.radius = e.circle.radius;
            if (e.arcMiddle) {
                const auto m = P(*e.arcMiddle);
                a.at = std::atan2(m.y - a.center.y, m.x - a.center.x);
            }
            // As the view draws it, when it's there.
            for (const auto* list : {&view.lines->visible, &view.lines->hidden})
                for (const auto& l : *list) {
                    if (e.shape < 0 || l.shape != e.shape || l.edge != e.edge) continue;
                    if (const auto* c = std::get_if<kernel::Circle2>(&l.curve)) {
                        a.center = c->center;
                        a.radius = c->radius;
                    } else if (const auto* arc = std::get_if<kernel::Arc2>(&l.curve)) {
                        a.center = arc->center;
                        a.radius = arc->radius;
                        a.at = (arc->startAngle + arc->endAngle) / 2;
                    }
                }
            a.value = a.kind == SizeKind::Diameter ? 2 * a.radius : a.radius;
            a.text = prefixFor(a.kind) + number(a.value, lengthUnit);
            break;
        }
        case PickedKind::Angle: {
            a.kind = SizeKind::Angle;
            if (!count(2) || edges[0].round || edges[1].round)
                return bad("an angle measures between two straight edges.");
            if (!flat)
                return bad("one of its edges slants toward you on " + viewName +
                           ", so the angle isn't its true size there. Remove it and pick it again on a view "
                           "that looks square at both edges.");
            const Point2 p0 = P(edges[0].a), p1 = P(edges[0].b), q0 = P(edges[1].a), q1 = P(edges[1].b);
            const Point2 d{p1.x - p0.x, p1.y - p0.y}, e{q1.x - q0.x, q1.y - q0.y};
            const double across = d.x * e.y - d.y * e.x;
            const double dl = std::hypot(d.x, d.y), el = std::hypot(e.x, e.y);
            if (dl < kTiny || el < kTiny || std::abs(across) < 1e-6 * dl * el)
                return bad(
                    "its two edges are parallel on " + viewName +
                    ", so there's no angle between them. Pick aligned to measure how far apart they are.");
            // Where the two lines meet, and each line's far end from there.
            const double t = ((q0.x - p0.x) * e.y - (q0.y - p0.y) * e.x) / across;
            a.center = {p0.x + t * d.x, p0.y + t * d.y};
            const auto far = [&](const Point2& u, const Point2& v) {
                return std::hypot(u.x - a.center.x, u.y - a.center.y) >=
                               std::hypot(v.x - a.center.x, v.y - a.center.y)
                           ? u
                           : v;
            };
            a.from = far(p0, p1);
            a.to = far(q0, q1);
            const Point2 u{a.from.x - a.center.x, a.from.y - a.center.y},
                v{a.to.x - a.center.x, a.to.y - a.center.y};
            a.value = std::acos(std::clamp(
                (u.x * v.x + u.y * v.y) / (std::hypot(u.x, u.y) * std::hypot(v.x, v.y)), -1.0, 1.0));
            a.text = degreesText(a.value);
            break;
        }
    }
    if (gone)
        out.issue =
            Diagnostic{"drawing.size_gone",
                       Severity::Warning,
                       who +
                           " measured an edge that isn't in the part any more, so it's drawn red where "
                           "the edge was. Remove it, or pick it again on the edges that are there now.",
                       {}};
    out.size = std::move(a);
    return out;
}

// ---- Laying a view's sizes out -------------------------------------------------------

namespace {

enum Side { kLeft = 0, kRight = 1, kBelow = 2, kAbove = 3 };

SheetArrow arrow(const Point2& tip, const Point2& toward) {
    // `toward` is a unit vector from the tip back along the arrow.
    const Point2 back{tip.x + kArrow * toward.x, tip.y + kArrow * toward.y};
    const Point2 side{-toward.y * kArrowWide / 2, toward.x * kArrowWide / 2};
    return {tip, {back.x + side.x, back.y + side.y}, {back.x - side.x, back.y - side.y}};
}

SheetLine sizeLine(const Point2& a, const Point2& b) {
    return {kernel::Line2{a, b}, Pen::Size};
}

// A size's line as straight pieces: an arc as short chords.
std::vector<std::pair<Point2, Point2>> pieces(const kernel::Curve2& curve) {
    if (const auto* l = std::get_if<kernel::Line2>(&curve)) return {{l->start, l->end}};
    std::vector<std::pair<Point2, Point2>> out;
    if (const auto* a = std::get_if<kernel::Arc2>(&curve)) {
        const int n = 16;
        Point2 last{a->center.x + a->radius * std::cos(a->startAngle),
                    a->center.y + a->radius * std::sin(a->startAngle)};
        for (int i = 1; i <= n; ++i) {
            const double t = a->startAngle + (a->endAngle - a->startAngle) * i / n;
            const Point2 next{a->center.x + a->radius * std::cos(t), a->center.y + a->radius * std::sin(t)};
            out.push_back({last, next});
            last = next;
        }
    }
    return out;
}

// The corners of a text's box on the paper.
std::array<Point2, 4> textBox(const SheetText& t) {
    const double w = textWidth(t.text, t.height);
    const double x0 = t.align == TextAlign::Left ? 0 : t.align == TextAlign::Center ? -w / 2 : -w;
    const double c = std::cos(t.angle), s = std::sin(t.angle);
    std::array<Point2, 4> out;
    const std::array<Point2, 4> local = {{{x0, 0}, {x0 + w, 0}, {x0 + w, t.height}, {x0, t.height}}};
    for (std::size_t i = 0; i < 4; ++i)
        out[i] = {t.at.x + c * local[i].x - s * local[i].y, t.at.y + s * local[i].x + c * local[i].y};
    return out;
}

}  // namespace

Layout layout(const std::vector<Assigned>& mine, const SizedView& view, double scale, bool marks) {
    Layout out;
    if (!view.lines) return out;
    const Point2 mid{(view.lo.x + view.hi.x) / 2, (view.lo.y + view.hi.y) / 2};
    const auto paper = [&](const Point2& p) { return Point2{scale * (p.x - mid.x), scale * (p.y - mid.y)}; };
    const Point2 lo = paper(view.lo), hi = paper(view.hi);
    const double h = kSizeTextHeight;

    // Lengths: each on the side nearest what it measures.
    struct Length {
        const Assigned* size;
        int side;
        double a, b;          // its ends along it (mm on the paper)
        double nearA, nearB;  // where its extension lines start
        double textW;
        bool inside;      // its arrows (and number) between its ends
        double from, to;  // what it covers along it, with its number
        int track = 0;
    };
    std::vector<Length> lengths;
    for (const auto& s : mine) {
        if (s.kind != SizeKind::Length) continue;
        Length l;
        l.size = &s;
        const double k = s.across ? mid.x : mid.y, o = s.across ? mid.y : mid.x;
        l.a = scale * (s.a - k);
        l.b = scale * (s.b - k);
        const double lowEdge = s.across ? lo.y : lo.x, highEdge = s.across ? hi.y : hi.x;
        const auto ends = [&](const std::vector<double>& near, bool low) {
            double best = low ? 1e300 : -1e300;
            for (const double n : near)
                best = low ? std::min(best, scale * (n - o)) : std::max(best, scale * (n - o));
            return best;
        };
        const double lowA = ends(s.nearA, true), lowB = ends(s.nearB, true);
        const double highA = ends(s.nearA, false), highB = ends(s.nearB, false);
        const double costLow = (lowA - lowEdge) + (lowB - lowEdge);
        const double costHigh = (highEdge - highA) + (highEdge - highB);
        const int lowSide = s.across ? kBelow : kLeft, highSide = s.across ? kAbove : kRight;
        bool low = costLow < costHigh - kTiny;
        if (std::abs(costLow - costHigh) <= kTiny)  // as near: away from the group's other views
            low = !view.neighbor[static_cast<std::size_t>(lowSide)] ||
                  view.neighbor[static_cast<std::size_t>(highSide)];
        if (s.out) low = *s.out < 0;  // where the student put it
        l.side = low ? lowSide : highSide;
        l.nearA = low ? lowA : highA;
        l.nearB = low ? lowB : highB;
        l.textW = textWidth(s.text, h);
        l.inside = l.b - l.a >= 2 * kArrow + 2;
        const bool textFits = l.b - l.a >= l.textW + 2;
        l.from = textFits ? l.a : l.a - kArrow - 2;
        l.to = textFits ? l.b : l.b + kArrow + 2 + l.textW;
        if (!l.inside) l.from = std::min(l.from, l.a - kArrow - 2);
        lengths.push_back(l);
    }
    // Smallest nearest: each goes one further out than any it overlaps.
    std::vector<std::size_t> order(lengths.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](std::size_t p, std::size_t q) {
        return lengths[p].b - lengths[p].a < lengths[q].b - lengths[q].a - kTiny;
    });
    // (One the student moved stays where they put it, and others don't make room for it.)
    for (std::size_t n = 0; n < order.size(); ++n) {
        auto& l = lengths[order[n]];
        if (l.size->out) continue;
        for (std::size_t m = 0; m < n; ++m) {
            const auto& o = lengths[order[m]];
            if (o.size->out) continue;
            if (o.side == l.side && o.from < l.to + 2 && l.from < o.to + 2)
                l.track = std::max(l.track, o.track + 1);
        }
    }
    for (const auto& l : lengths) {
        const auto& s = *l.size;
        DrawnSize d;
        d.key = s.key;
        d.name = s.name;
        d.step = s.step;
        d.kind = s.kind;
        d.value = s.value;
        d.gone = s.gone;
        const double out1 =
            s.out ? std::max(std::abs(*s.out), kExtGap + kExtPast) : kSizeGap + kSizeStep * l.track;
        const bool low = l.side == kBelow || l.side == kLeft;
        const double line = low ? (s.across ? lo.y : lo.x) - out1 : (s.across ? hi.y : hi.x) + out1;
        const double dirOut = low ? -1 : 1;
        // A point at `along` on it, `across` from the view.
        const auto at = [&](double along, double other) {
            return s.across ? Point2{along, other} : Point2{other, along};
        };
        d.lines.push_back(sizeLine(at(l.a, l.nearA + dirOut * kExtGap), at(l.a, line + dirOut * kExtPast)));
        d.lines.push_back(sizeLine(at(l.b, l.nearB + dirOut * kExtGap), at(l.b, line + dirOut * kExtPast)));
        const Point2 ua = s.across ? Point2{1, 0} : Point2{0, 1};
        if (l.inside) {
            d.lines.push_back(sizeLine(at(l.a, line), at(l.b, line)));
            d.arrows.push_back(arrow(at(l.a, line), ua));
            d.arrows.push_back(arrow(at(l.b, line), {-ua.x, -ua.y}));
        } else {
            d.lines.push_back(sizeLine(at(l.a - kArrow - 2, line), at(l.b + kArrow + 2, line)));
            d.arrows.push_back(arrow(at(l.a, line), {-ua.x, -ua.y}));
            d.arrows.push_back(arrow(at(l.b, line), ua));
        }
        d.text.text = s.text;
        d.text.height = h;
        const bool textFits = l.b - l.a >= l.textW + 2;
        const double textAlong = textFits ? (l.a + l.b) / 2 : l.b + kArrow + 2;
        d.text.align = textFits ? TextAlign::Center : TextAlign::Left;
        if (s.across) {
            d.text.at = {textAlong, line + kTextGap};
        } else {
            d.text.at = {line - kTextGap, textAlong};
            d.text.angle = kPi / 2;
        }
        out.sizes.push_back(std::move(d));
    }

    // What sizes already have: their numbers' boxes and their lines, so a
    // leader's number doesn't land on one, nor its line cross a number.
    struct Box {
        Point2 lo, hi;
    };
    const auto boxOf = [](const auto& points, double pad) {
        Box box{{1e300, 1e300}, {-1e300, -1e300}};
        for (const Point2& p : points) {
            box.lo = {std::min(box.lo.x, p.x - pad), std::min(box.lo.y, p.y - pad)};
            box.hi = {std::max(box.hi.x, p.x + pad), std::max(box.hi.y, p.y + pad)};
        }
        return box;
    };
    // Checks whether the line from p to q goes through a box (Liang and Barsky's clipping).
    const auto through = [](const Point2& p, const Point2& q, const Box& box) {
        double t0 = 0, t1 = 1;
        const double dx = q.x - p.x, dy = q.y - p.y;
        const std::array<std::pair<double, double>, 4> edges = {
            {{-dx, p.x - box.lo.x}, {dx, box.hi.x - p.x}, {-dy, p.y - box.lo.y}, {dy, box.hi.y - p.y}}};
        for (const auto& [pk, qk] : edges) {
            if (std::abs(pk) < 1e-12) {
                if (qk < 0) return false;
                continue;
            }
            const double t = qk / pk;
            if (pk < 0) {
                t0 = std::max(t0, t);
            } else {
                t1 = std::min(t1, t);
            }
            if (t0 > t1) return false;
        }
        return true;
    };
    std::vector<Box> numbers;
    std::vector<std::pair<Point2, Point2>> drawn;
    const auto take = [&](const DrawnSize& d) {
        numbers.push_back(boxOf(textBox(d.text), 0.5));
        for (const auto& l : d.lines)
            for (const auto& piece : pieces(l.curve)) drawn.push_back(piece);
    };
    for (const auto& d : out.sizes) take(d);
    const auto free = [&](const Box& box) {
        return std::none_of(numbers.begin(), numbers.end(),
                            [&](const Box& o) {
                                return box.lo.x < o.hi.x && o.lo.x < box.hi.x && box.lo.y < o.hi.y &&
                                       o.lo.y < box.hi.y;
                            }) &&
               std::none_of(drawn.begin(), drawn.end(),
                            [&](const auto& l) { return through(l.first, l.second, box); });
    };
    const auto crossesText = [&](const Point2& p, const Point2& q) {
        return std::any_of(numbers.begin(), numbers.end(),
                           [&](const Box& box) { return through(p, q, box); });
    };

    // Slanted lengths: a dimension line beside the line between their ends, on
    // the side away from the view's middle, or through where the student put it.
    for (const auto& s : mine) {
        if (s.kind != SizeKind::Aligned) continue;
        DrawnSize d;
        d.key = s.key;
        d.name = s.name;
        d.kind = s.kind;
        d.value = s.value;
        d.gone = s.gone;
        Point2 p = paper(s.from), q = paper(s.to);
        const double len = std::hypot(q.x - p.x, q.y - p.y);
        if (len < kTiny) continue;
        Point2 u{(q.x - p.x) / len, (q.y - p.y) / len};
        Point2 n{-u.y, u.x};
        double off = kSizeGap;
        if (s.bend) {
            off = (s.bend->x - p.x) * n.x + (s.bend->y - p.y) * n.y;
        } else if (n.x * (p.x + q.x) + n.y * (p.y + q.y) < 0) {
            off = -off;
        }
        if (off < 0) {
            n = {-n.x, -n.y};
            off = -off;
        }
        off = std::max(off, kExtGap + kExtPast);
        const auto at = [&](const Point2& from, double k) {
            return Point2{from.x + k * n.x, from.y + k * n.y};
        };
        d.lines.push_back(sizeLine(at(p, kExtGap), at(p, off + kExtPast)));
        d.lines.push_back(sizeLine(at(q, kExtGap), at(q, off + kExtPast)));
        const Point2 a = at(p, off), b = at(q, off);
        d.text.text = s.text;
        d.text.height = h;
        const double textW = textWidth(s.text, h);
        if (len >= 2 * kArrow + 2) {
            d.lines.push_back(sizeLine(a, b));
            d.arrows.push_back(arrow(a, u));
            d.arrows.push_back(arrow(b, {-u.x, -u.y}));
        } else {
            d.lines.push_back(sizeLine({a.x - (kArrow + 2) * u.x, a.y - (kArrow + 2) * u.y},
                                       {b.x + (kArrow + 2) * u.x, b.y + (kArrow + 2) * u.y}));
            d.arrows.push_back(arrow(a, {-u.x, -u.y}));
            d.arrows.push_back(arrow(b, u));
        }
        // Its number reads along it, from the left (or from below), on the side away from the part.
        double angle = std::atan2(u.y, u.x);
        if (angle > kPi / 2 + kTiny) angle -= kPi;
        if (angle <= -kPi / 2 + kTiny) angle += kPi;
        const Point2 up{-std::sin(angle), std::cos(angle)};
        const Point2 middle{(a.x + b.x) / 2, (a.y + b.y) / 2};
        const double lift = up.x * n.x + up.y * n.y >= 0 ? kTextGap : -(kTextGap + h);
        d.text.align = TextAlign::Center;
        d.text.angle = angle;
        d.text.at = {middle.x + lift * up.x, middle.y + lift * up.y};
        if (len < textW + 2) {
            // Too short for its number between its arrows: past its second end.
            const Point2 along{std::cos(angle), std::sin(angle)};
            const Point2 end = along.x * u.x + along.y * u.y >= 0 ? b : a;
            d.text.align = TextAlign::Left;
            d.text.at = {end.x + (kArrow + 2) * along.x + lift * up.x,
                         end.y + (kArrow + 2) * along.y + lift * up.y};
        }
        take(d);
        out.sizes.push_back(std::move(d));
    }

    // Angles: an arc between the two lines, centered where they meet, with
    // extension lines out to it, and the number just outside its middle.
    for (const auto& s : mine) {
        if (s.kind != SizeKind::Angle) continue;
        DrawnSize d;
        d.key = s.key;
        d.name = s.name;
        d.kind = s.kind;
        d.value = s.value;
        d.gone = s.gone;
        const Point2 c = paper(s.center);
        const Point2 ends[2] = {paper(s.from), paper(s.to)};
        double far[2], dir[2];
        for (int k = 0; k < 2; ++k) {
            far[k] = std::hypot(ends[k].x - c.x, ends[k].y - c.y);
            dir[k] = std::atan2(ends[k].y - c.y, ends[k].x - c.x);
        }
        // The arc goes counterclockwise the short way between them.
        double from = dir[0], sweep = dir[1] - dir[0];
        while (sweep < 0) sweep += 2 * kPi;
        while (sweep >= 2 * kPi) sweep -= 2 * kPi;
        if (sweep > kPi) {
            from = dir[1];
            sweep = 2 * kPi - sweep;
        }
        double r = std::max(12.0, 0.6 * std::min(far[0], far[1]));
        if (s.bend) r = std::max(std::hypot(s.bend->x - c.x, s.bend->y - c.y), kArrow + 2);
        for (int k = 0; k < 2; ++k)
            if (r > far[k] + kExtGap) {
                const Point2 w{std::cos(dir[k]), std::sin(dir[k])};
                d.lines.push_back(sizeLine({c.x + (far[k] + kExtGap) * w.x, c.y + (far[k] + kExtGap) * w.y},
                                           {c.x + (r + kExtPast) * w.x, c.y + (r + kExtPast) * w.y}));
            }
        const double to = from + sweep;
        d.lines.push_back({kernel::Arc2{c, r, from, to}, Pen::Size});
        d.arrows.push_back(
            arrow({c.x + r * std::cos(from), c.y + r * std::sin(from)}, {-std::sin(from), std::cos(from)}));
        d.arrows.push_back(
            arrow({c.x + r * std::cos(to), c.y + r * std::sin(to)}, {std::sin(to), -std::cos(to)}));
        d.text.text = s.text;
        d.text.height = h;
        d.text.align = TextAlign::Center;
        const double m = from + sweep / 2;
        const Point2 w{std::cos(m), std::sin(m)};
        // Far enough out that its upright box clears the arc.
        const double half = textWidth(s.text, h) / 2;
        const double out1 = r + kTextGap + std::abs(w.x) * half + std::abs(w.y) * h / 2;
        d.text.at = {c.x + out1 * w.x, c.y + out1 * w.y - h / 2};
        take(d);
        out.sizes.push_back(std::move(d));
    }

    // Diameters and radii: a leader from the circle, out past the view's lines;
    // arcs' first, as they have only one way to go.
    std::vector<const Assigned*> leaders;
    const auto round = [](const Assigned& s) {
        return s.kind == SizeKind::Diameter || s.kind == SizeKind::Radius;
    };
    for (const auto& s : mine)
        if (round(s) && s.at) leaders.push_back(&s);
    for (const auto& s : mine)
        if (round(s) && !s.at) leaders.push_back(&s);
    for (const auto* leader : leaders) {
        const auto& s = *leader;
        DrawnSize d;
        d.key = s.key;
        d.name = s.name;
        d.step = s.step;
        d.kind = s.kind;
        d.value = s.value;
        d.gone = s.gone;
        const Point2 c = paper(s.center);
        const double r = scale * s.radius;
        // The ways out it can go: an arc's straight out from its middle; a
        // circle's on a slant, the one that's out past the lines soonest first.
        std::vector<Point2> ways;
        if (s.at) {
            ways.push_back({std::cos(*s.at), std::sin(*s.at)});
        } else {
            const double k = std::sqrt(0.5);
            std::vector<std::pair<double, Point2>> byLength;
            for (const Point2 w : {Point2{k, k}, Point2{-k, k}, Point2{k, -k}, Point2{-k, -k}}) {
                const double tx = ((w.x > 0 ? hi.x + kLeaderOut : lo.x - kLeaderOut) - c.x) / w.x;
                const double ty = ((w.y > 0 ? hi.y + kLeaderOut : lo.y - kLeaderOut) - c.y) / w.y;
                byLength.push_back({std::min(tx, ty), w});
            }
            std::stable_sort(byLength.begin(), byLength.end(),
                             [](const auto& p, const auto& q) { return p.first < q.first - kTiny; });
            for (const auto& [len, w] : byLength) ways.push_back(w);
        }
        d.text.text = s.text;
        d.text.height = h;
        // Tries each way, then each further out a step, until its number lands
        // on nothing and its leader crosses no number; failing that, the first
        // place its number lands on nothing.
        Point2 u{}, tip{}, bend{}, end{};
        std::optional<std::array<Point2, 4>> fallback;
        bool found = false;
        if (s.bend) {
            // Where the student put it: from the circle (or the arc's middle) toward it.
            bend = *s.bend;
            if (s.at) {
                u = ways.front();
            } else {
                const double len = std::hypot(bend.x - c.x, bend.y - c.y);
                u = len > kTiny ? Point2{(bend.x - c.x) / len, (bend.y - c.y) / len} : Point2{1, 0};
            }
            tip = {c.x + r * u.x, c.y + r * u.y};
            // Its arrow points along the leader, at the arc.
            const double len = std::hypot(bend.x - tip.x, bend.y - tip.y);
            if (s.at && len > kTiny) u = {(bend.x - tip.x) / len, (bend.y - tip.y) / len};
            found = true;
        }
        // Where each way bends at first: where it first gets kLeaderOut past the lines.
        std::vector<double> first;
        for (const auto& w : ways) {
            const Point2 from{c.x + r * w.x, c.y + r * w.y};
            double t = 1e300;
            if (std::abs(w.x) > kTiny)
                t = std::min(t, ((w.x > 0 ? hi.x + kLeaderOut : lo.x - kLeaderOut) - from.x) / w.x);
            if (std::abs(w.y) > kTiny)
                t = std::min(t, ((w.y > 0 ? hi.y + kLeaderOut : lo.y - kLeaderOut) - from.y) / w.y);
            first.push_back(std::max(t, kArrow + 2));
        }
        for (int tries = 0; tries < 20 && !found; ++tries) {
            for (std::size_t k = 0; k < ways.size(); ++k) {
                const auto& w = ways[k];
                const Point2 from{c.x + r * w.x, c.y + r * w.y};
                const double t = first[k] + tries * kSizeStep / std::max(std::abs(w.y), 0.5);
                const double way = w.x >= 0 ? 1 : -1;
                const Point2 b{from.x + t * w.x, from.y + t * w.y};
                const Point2 e{b.x + way * kShelf, b.y};
                SheetText text = d.text;
                text.align = way > 0 ? TextAlign::Left : TextAlign::Right;
                text.at = {e.x + way * kTextGap, e.y - h / 2};
                if (!free(boxOf(textBox(text), 0.5))) continue;
                if (!fallback) fallback = std::array<Point2, 4>{w, from, b, e};
                if (crossesText(from, b) || crossesText(b, e)) continue;
                u = w;
                tip = from;
                bend = b;
                end = e;
                found = true;
                break;
            }
        }
        if (!found) {
            if (fallback) {
                u = (*fallback)[0];
                tip = (*fallback)[1];
                bend = (*fallback)[2];
                end = (*fallback)[3];
            } else {
                u = ways.front();
                tip = {c.x + r * u.x, c.y + r * u.y};
                bend = {tip.x + (kArrow + 2) * u.x, tip.y + (kArrow + 2) * u.y};
                end = {bend.x + (u.x >= 0 ? kShelf : -kShelf), bend.y};
            }
        }
        const double way = s.bend ? (bend.x >= tip.x ? 1 : -1) : (u.x >= 0 ? 1 : -1);
        if (s.bend) end = {bend.x + way * kShelf, bend.y};
        d.text.align = way > 0 ? TextAlign::Left : TextAlign::Right;
        d.text.at = {end.x + way * kTextGap, end.y - h / 2};
        d.lines.push_back(sizeLine(tip, bend));
        d.lines.push_back(sizeLine(bend, end));
        d.arrows.push_back(arrow(tip, u));
        take(d);
        out.sizes.push_back(std::move(d));
    }

    // Center marks on the circles seen end-on: one cross each, the biggest circle's.
    std::vector<std::pair<Point2, double>> circles;
    for (const auto* list : {&view.lines->visible, &view.lines->hidden})
        if (marks)
            for (const auto& l : *list)
                if (const auto* c = std::get_if<kernel::Circle2>(&l.curve)) {
                    auto it =
                        std::find_if(circles.begin(), circles.end(), [&](const std::pair<Point2, double>& o) {
                            return std::hypot(o.first.x - c->center.x, o.first.y - c->center.y) < 1e-4;
                        });
                    if (it == circles.end()) {
                        circles.push_back({c->center, c->radius});
                    } else {
                        it->second = std::max(it->second, c->radius);
                    }
                }
    for (const auto& [center, radius] : circles) {
        const Point2 c = paper(center);
        const double r = scale * radius + kMarkPast;
        out.centerLines.push_back({kernel::Line2{{c.x - r, c.y}, {c.x + r, c.y}}, Pen::Center});
        out.centerLines.push_back({kernel::Line2{{c.x, c.y - r}, {c.x, c.y + r}}, Pen::Center});
    }

    // Center lines along the holes and cylinders seen side-on, past their ends
    // as far as a center mark goes past its circle. Ones on one line that
    // touch or overlap, like a counterbore's two, are one.
    if (marks && view.axes) {
        const Frame f = frameOf(view.direction);
        struct Run {
            Point2 a, b;
        };
        std::vector<Run> runs;
        for (const auto& axis : *view.axes) {
            const Vec3 d = sub(axis.to, axis.from);
            if (length(d) < kTiny || std::abs(dot(unit(d), f.look)) > 1e-6) continue;
            Run run{paper(onPaper(f, axis.from)), paper(onPaper(f, axis.to))};
            bool joined = true;
            while (joined) {
                joined = false;
                for (auto it = runs.begin(); it != runs.end(); ++it) {
                    const double len = std::hypot(run.b.x - run.a.x, run.b.y - run.a.y);
                    const Point2 u{(run.b.x - run.a.x) / len, (run.b.y - run.a.y) / len};
                    const auto off = [&](const Point2& q) {
                        return (q.x - run.a.x) * -u.y + (q.y - run.a.y) * u.x;
                    };
                    const auto t = [&](const Point2& q) {
                        return (q.x - run.a.x) * u.x + (q.y - run.a.y) * u.y;
                    };
                    if (std::abs(off(it->a)) > 1e-6 || std::abs(off(it->b)) > 1e-6) continue;
                    const double first = std::min(t(it->a), t(it->b)), last = std::max(t(it->a), t(it->b));
                    if (last < -1e-6 || first > len + 1e-6) continue;
                    const double from = std::min(0.0, first), to = std::max(len, last);
                    run = {{run.a.x + from * u.x, run.a.y + from * u.y},
                           {run.a.x + to * u.x, run.a.y + to * u.y}};
                    runs.erase(it);
                    joined = true;
                    break;
                }
            }
            runs.push_back(run);
        }
        for (const auto& run : runs) {
            const double len = std::hypot(run.b.x - run.a.x, run.b.y - run.a.y);
            const Point2 u{(run.b.x - run.a.x) / len, (run.b.y - run.a.y) / len};
            out.centerLines.push_back({kernel::Line2{{run.a.x - kMarkPast * u.x, run.a.y - kMarkPast * u.y},
                                                     {run.b.x + kMarkPast * u.x, run.b.y + kMarkPast * u.y}},
                                       Pen::Center});
        }
    }

    // How far it all reaches past the lines.
    const auto grow = [&](const Point2& p) {
        out.margin[kLeft] = std::max(out.margin[kLeft], lo.x - p.x);
        out.margin[kRight] = std::max(out.margin[kRight], p.x - hi.x);
        out.margin[kBelow] = std::max(out.margin[kBelow], lo.y - p.y);
        out.margin[kAbove] = std::max(out.margin[kAbove], p.y - hi.y);
    };
    for (const auto& d : out.sizes) {
        for (const auto& l : d.lines)
            for (const auto& [from, to] : pieces(l.curve)) {
                grow(from);
                grow(to);
            }
        for (const auto& a : d.arrows) {
            grow(a.left);
            grow(a.right);
        }
        for (const auto& p : textBox(d.text)) grow(p);
    }
    for (const auto& l : out.centerLines) {
        const auto& line = std::get<kernel::Line2>(l.curve);
        grow(line.start);
        grow(line.end);
    }
    return out;
}

}  // namespace sb::model::sizes
