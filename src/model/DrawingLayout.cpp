#include "sb/model/DrawingLayout.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <numbers>
#include <optional>

#include "DrawingSizes.h"
#include "sb/kernel/Placement.h"
#include "sb/model/Assembly.h"
#include "sb/model/Document.h"
#include "sb/model/Thread.h"

namespace sb::model {

namespace {

// What a view is before it's placed: its lines at 1:1 around the model's 0, 0, 0,
// and the box around them.
struct Unplaced {
    const DrawingView* view = nullptr;
    std::size_t base = 0;   // the base view it's made from, in the sheet's list (itself if a base)
    kernel::Point2 cell{};  // where it is around its base view: 0, 0 for the base itself
    std::optional<kernel::Point2>
        lineUp;  // for a projected view: {1, 0} beside its base, {0, 1} above or below
    DrawingScale scale{};
    bool ownScale = false;  // its base view has a scale of its own (not the sheet's)
    kernel::ProjectedView lines;
    kernel::Point2 lo{}, hi{};           // the box around its lines (mm, 1:1)
    kernel::Point2 at{};                 // where its middle goes on the sheet, once placed
    sizes::SizedView sized;              // for its sizes
    std::vector<sizes::Assigned> sizes;  // its sizes, before they're laid out
    double extra = 0;                    // room all round it for balloons (mm on the paper)
    // For a section view: where it's cut (on the axis it looks along), and the
    // edges of the faces the cut made, on its paper at 1:1, for each shape, to hatch.
    std::optional<double> cutAt;
    std::vector<std::vector<std::pair<kernel::Point2, kernel::Point2>>> cutEdges;
    std::vector<sizes::Axis3> cutAxes;  // the axes the cut goes along, for center lines
};

// A point's or direction's part along an axis: 0 x, 1 y, 2 z.
double along(const kernel::Vec3& v, int k) {
    return k == 0 ? v.x : k == 1 ? v.y : v.z;
}

// The axis a view looks along: the one its look is most along.
int axisOf(const kernel::Vec3& look) {
    const double ax = std::abs(look.x), ay = std::abs(look.y), az = std::abs(look.z);
    return ax >= ay && ax >= az ? 0 : ay >= az ? 1 : 2;
}

// A line of a view as straight pieces, at 1:1: an arc or circle as chords.
std::vector<std::pair<kernel::Point2, kernel::Point2>> chords(const kernel::Curve2& curve) {
    std::vector<std::pair<kernel::Point2, kernel::Point2>> out;
    const auto round = [&](const kernel::Point2& c, double r, double a0, double a1) {
        const int n = std::max(8, static_cast<int>(std::ceil((a1 - a0) / (2 * std::acos(-1.0)) * 72)));
        kernel::Point2 last{c.x + r * std::cos(a0), c.y + r * std::sin(a0)};
        for (int i = 1; i <= n; ++i) {
            const double a = a0 + (a1 - a0) * i / n;
            const kernel::Point2 next{c.x + r * std::cos(a), c.y + r * std::sin(a)};
            out.push_back({last, next});
            last = next;
        }
    };
    if (const auto* l = std::get_if<kernel::Line2>(&curve)) {
        out.push_back({l->start, l->end});
    } else if (const auto* a = std::get_if<kernel::Arc2>(&curve)) {
        round(a->center, a->radius, a->startAngle, a->endAngle);
    } else if (const auto* c = std::get_if<kernel::Circle2>(&curve)) {
        round(c->center, c->radius, 0, 2 * std::acos(-1.0));
    } else {
        const auto& pts = std::get<kernel::Polyline2>(curve).points;
        for (std::size_t i = 1; i < pts.size(); ++i) out.push_back({pts[i - 1], pts[i]});
    }
    return out;
}

// Hatching inside closed outlines (on the sheet): lines at 45 degrees, `gap`
// apart, from one crossing of the outlines to the next, in and out in turn.
// The lines line up with the sheet's corner, so they don't move as it redraws.
std::vector<SheetLine> hatching(const std::vector<std::pair<kernel::Point2, kernel::Point2>>& outline,
                                double gap, bool turned = false) {
    std::vector<SheetLine> out;
    if (outline.empty()) return out;
    const double h = std::sqrt(0.5);
    // Along the hatching, and across it: `turned` slants them the other way
    // (135 degrees), for the next part of an assembly.
    const kernel::Point2 u = turned ? kernel::Point2{-h, h} : kernel::Point2{h, h};
    const kernel::Point2 n = turned ? kernel::Point2{h, h} : kernel::Point2{-h, h};
    const auto dotOf = [](const kernel::Point2& p, const kernel::Point2& d) { return p.x * d.x + p.y * d.y; };
    double lo = 1e300, hi = -1e300;
    for (const auto& [a, b] : outline) {
        lo = std::min({lo, dotOf(a, n), dotOf(b, n)});
        hi = std::max({hi, dotOf(a, n), dotOf(b, n)});
    }
    for (double t = std::ceil(lo / gap) * gap; t <= hi; t += gap) {
        std::vector<double> at;
        for (const auto& [a, b] : outline) {
            const double da = dotOf(a, n) - t, db = dotOf(b, n) - t;
            if ((da < 0) == (db < 0)) continue;  // one end on each side, a corner counted once
            const double f = da / (da - db);
            at.push_back(dotOf({a.x + f * (b.x - a.x), a.y + f * (b.y - a.y)}, u));
        }
        std::sort(at.begin(), at.end());
        for (std::size_t i = 0; i + 1 < at.size(); i += 2) {
            if (at[i + 1] - at[i] < 1e-9) continue;
            const auto point = [&](double w) { return kernel::Point2{t * n.x + w * u.x, t * n.y + w * u.y}; };
            out.push_back({kernel::Line2{point(at[i]), point(at[i + 1])}, Pen::Hatch});
        }
    }
    return out;
}

kernel::Point2 middle(const Unplaced& u) {
    return {(u.lo.x + u.hi.x) / 2, (u.lo.y + u.hi.y) / 2};
}

// The box around a view's lines (mm, 1:1): each line's ends, and the furthest
// points of its arcs and circles.
void box(Unplaced& u) {
    bool any = false;
    const auto grow = [&](double x, double y) {
        if (!any) {
            u.lo = u.hi = {x, y};
            any = true;
            return;
        }
        u.lo = {std::min(u.lo.x, x), std::min(u.lo.y, y)};
        u.hi = {std::max(u.hi.x, x), std::max(u.hi.y, y)};
    };
    const auto arc = [&](const kernel::Point2& c, double r, double a0, double a1) {
        grow(c.x + r * std::cos(a0), c.y + r * std::sin(a0));
        grow(c.x + r * std::cos(a1), c.y + r * std::sin(a1));
        for (int q = -4; q <= 8; ++q) {  // each quarter turn it passes: 0, 90, 180, 270 degrees
            const double a = q * std::acos(0.0);
            if (a > a0 && a < a1) grow(c.x + r * std::cos(a), c.y + r * std::sin(a));
        }
    };
    for (const auto* list : {&u.lines.visible, &u.lines.hidden}) {
        for (const auto& l : *list) {
            if (const auto* s = std::get_if<kernel::Line2>(&l.curve)) {
                grow(s->start.x, s->start.y);
                grow(s->end.x, s->end.y);
            } else if (const auto* a = std::get_if<kernel::Arc2>(&l.curve)) {
                arc(a->center, a->radius, a->startAngle, a->endAngle);
            } else if (const auto* c = std::get_if<kernel::Circle2>(&l.curve)) {
                arc(c->center, c->radius, 0, 4 * std::acos(0.0));
            } else {
                for (const auto& p : std::get<kernel::Polyline2>(l.curve).points) grow(p.x, p.y);
            }
        }
    }
}

// A line moved onto the sheet: scaled by s about `from` (1:1), with `from` put at `to`.
kernel::ViewLine placed(kernel::ViewLine l, double s, const kernel::Point2& from, const kernel::Point2& to) {
    const auto move = [&](const kernel::Point2& p) {
        return kernel::Point2{to.x + s * (p.x - from.x), to.y + s * (p.y - from.y)};
    };
    if (auto* line = std::get_if<kernel::Line2>(&l.curve)) {
        line->start = move(line->start);
        line->end = move(line->end);
    } else if (auto* a = std::get_if<kernel::Arc2>(&l.curve)) {
        a->center = move(a->center);
        a->radius *= s;
    } else if (auto* c = std::get_if<kernel::Circle2>(&l.curve)) {
        c->center = move(c->center);
        c->radius *= s;
    } else {
        for (auto& p : std::get<kernel::Polyline2>(l.curve).points) p = move(p);
    }
    return l;
}

// The axis of a long round shape, like a pin, an axle or a round screw: every
// curved face a cylinder or cone about one line, every flat face square to it,
// and at least as long along it as it's wide (a wheel or a washer isn't).
std::optional<kernel::Vec3> roundAxis(const kernel::Elements& el) {
    const auto cross = [](const kernel::Vec3& a, const kernel::Vec3& b) {
        return kernel::Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    };
    const auto size = [](const kernel::Vec3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); };
    std::optional<kernel::Vec3> axis;
    kernel::Point3 on{};
    for (const auto& f : el.faces)
        if (f.geom == kernel::GeomKind::Cylinder || f.geom == kernel::GeomKind::Cone) {
            if (!axis) {
                axis = f.direction;
                on = f.center;
                continue;
            }
            const kernel::Vec3 off{f.center.x - on.x, f.center.y - on.y, f.center.z - on.z};
            if (size(cross(*axis, f.direction)) > 1e-6 || size(cross(*axis, off)) > 1e-6) return std::nullopt;
        }
    if (!axis) return std::nullopt;
    for (const auto& f : el.faces) {
        if (f.geom == kernel::GeomKind::Cylinder || f.geom == kernel::GeomKind::Cone) continue;
        if (f.geom != kernel::GeomKind::Plane || size(cross(*axis, f.direction)) > 1e-6) return std::nullopt;
    }
    // How long it is along its axis, and how wide: from its round edges.
    double lo = 1e300, hi = -1e300, wide = 0;
    const double n = size(*axis);
    for (const auto& e : el.edges) {
        if (e.geom != kernel::GeomKind::Circle) continue;
        const double at = (e.center.x * axis->x + e.center.y * axis->y + e.center.z * axis->z) / n;
        lo = std::min(lo, at);
        hi = std::max(hi, at);
        wide = std::max(wide, 2 * e.radius);
    }
    if (wide <= 0 || hi - lo < wide - 1e-6) return std::nullopt;
    return axis;
}

// Works out a section view's lines: the shapes cut where its SectionCut says,
// with the part between the cut and the viewer taken away, and the edges of
// the faces the cut made, for hatching. Its lines don't say which edges of
// the bodies they are (ViewLine::edge is -1): they're edges of the cut shapes.
//
// `whole` gives, for each shape, the line it's left whole along (a pin's,
// axle's or screw's axis), or none if it's always cut. A shape left whole is
// drawn as it is, without hatching, when the cut runs along its line.
void section(Unplaced& u, const DrawingView& v, const Sheet& sheet,
             const std::vector<kernel::ShapeHandle>& shapes,
             const std::vector<std::optional<kernel::Vec3>>& whole, kernel::IKernel& kernel,
             const kernel::ProjectOptions& options, Diagnostics& issues) {
    const auto look = viewDirection(v.side).look;
    const int k = axisOf(look);
    const char* axisName = k == 0 ? "x" : k == 1 ? "y" : "z";
    kernel::Box3 all{};
    bool any = false;
    for (const auto& shape : shapes) {
        const auto b = kernel.bounds(shape);
        if (!any) {
            all = b;
            any = true;
            continue;
        }
        all.min = {std::min(all.min.x, b.min.x), std::min(all.min.y, b.min.y), std::min(all.min.z, b.min.z)};
        all.max = {std::max(all.max.x, b.max.x), std::max(all.max.y, b.max.y), std::max(all.max.z, b.max.z)};
    }
    const double lo = along({all.min.x, all.min.y, all.min.z}, k),
                 hi = along({all.max.x, all.max.y, all.max.z}, k);
    const double at = v.section->at.value_or((lo + hi) / 2);
    u.cutAt = at;
    const auto mm = [](double x) {
        char text[32];
        std::snprintf(text, sizeof text, "%.2f", x);
        return std::string(text);
    };
    if (at <= lo + 1e-6 || at >= hi - 1e-6) {
        issues.push_back({"drawing.section_missed",
                          Severity::Warning,
                          v.name + " on " + sheet.name + " cuts at " + axisName + " = " + mm(at) +
                              " mm, which misses the part (it's from " + mm(lo) + " to " + mm(hi) +
                              " mm), so it's "
                              "drawn uncut. Move the cut into the part with drawing.set_view cut_at, or use "
                              "cut_at=middle to cut through its middle.",
                          {}});
        u.lines = kernel.project(shapes, viewDirection(v.side), options);
        return;
    }
    // A box over the part on the viewer's side of the cut: the viewer is on the
    // side the view looks away from.
    const double pad = 10;
    kernel::Point3 corner{all.min.x - pad, all.min.y - pad, all.min.z - pad};
    kernel::Vec3 size{all.max.x - all.min.x + 2 * pad, all.max.y - all.min.y + 2 * pad,
                      all.max.z - all.min.z + 2 * pad};
    const bool viewerHigh = along(look, k) < 0;  // looking down: the viewer is above
    const double from = viewerHigh ? at : lo - pad, to = viewerHigh ? hi + pad : at;
    (k == 0 ? corner.x : k == 1 ? corner.y : corner.z) = from;
    (k == 0 ? size.x : k == 1 ? size.y : size.z) = to - from;
    const auto away = kernel.makeBox(corner, size.x, size.y, size.z);
    std::vector<kernel::ShapeHandle> cut;
    std::vector<int> which;  // each cut shape's place in `shapes`
    std::vector<bool> kept;  // whether it's left whole
    for (std::size_t i = 0; i < shapes.size(); ++i) {
        if (!away.ok()) break;
        // A pin, axle or screw the cut runs along is drawn whole.
        if (i < whole.size() && whole[i] && std::abs(along(*whole[i], k)) < 1e-6) {
            cut.push_back(shapes[i]);
            which.push_back(static_cast<int>(i));
            kept.push_back(true);
            continue;
        }
        auto left = kernel.boolean(kernel::BoolOp::Cut, shapes[i], away.shape);
        if (!left.ok() || kernel.massProps(left.shape).volume < 1e-9) continue;  // all of it was taken away
        cut.push_back(left.shape);
        which.push_back(static_cast<int>(i));
        kept.push_back(false);
    }
    if (cut.empty()) {
        u.lines = kernel.project(shapes, viewDirection(v.side), options);
        return;
    }
    u.lines = kernel.project(cut, viewDirection(v.side), options);
    if (!u.lines.ok()) return;
    // The faces the cut made: the edges that lie on the cut, as the view sees them.
    std::vector<kernel::Elements> elements;
    for (const auto& c : cut) elements.push_back(kernel.elements(c));
    u.cutEdges.assign(shapes.size(), {});
    for (auto* list : {&u.lines.visible, &u.lines.hidden})
        for (auto& l : *list) {
            const auto shape = static_cast<std::size_t>(l.shape);
            if (shape < cut.size() && !kept[shape] && l.edge >= 0 && list == &u.lines.visible) {
                const auto& el = elements[shape];
                if (static_cast<std::size_t>(l.edge) < el.edges.size()) {
                    const auto& e = el.edges[static_cast<std::size_t>(l.edge)];
                    const double dir = std::abs(along(e.direction, k));
                    const bool onCut = std::abs(along({e.center.x, e.center.y, e.center.z}, k) - at) < 1e-6 &&
                                       (e.geom == kernel::GeomKind::Line     ? dir < 1e-6
                                        : e.geom == kernel::GeomKind::Circle ? std::abs(dir - 1) < 1e-6
                                                                             : true);
                    if (onCut)
                        for (const auto& piece : chords(l.curve))
                            u.cutEdges[static_cast<std::size_t>(which[shape])].push_back(piece);
                }
            }
            l.edge = -1;
            if (shape < which.size()) l.shape = which[shape];
        }
}

// The shapes a sheet shows, and their names: a part's finished bodies, or each
// body of each component of an assembly, where it's placed.
// A thread, as a drawing shows it: where its axis is, how far along it it goes,
// its outline's radius (the body's, drawn without the thread) and its thin
// line's, and its label.
struct ThreadMark {
    kernel::Point3 point{};   // on its axis
    kernel::Vec3 axis{};      // a unit vector
    double from = 0, to = 0;  // along the axis from point (mm)
    double outline = 0;       // the round face's radius (mm)
    double thin = 0;          // the thin line's: an outside thread's root, an inside one's outside (mm)
    bool inside = false;
    std::string label;  // like "M6x1"
};

double dot(const kernel::Vec3& a, const kernel::Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

// A body drawn without the threads cut last into it: the shape before them,
// and where each thread was. Threads are drawn as lines, not as their helixes.
kernel::ShapeHandle unthreaded(const Document& doc, const RebuildReport& report, kernel::IKernel& kernel,
                               const FeatureId& body, kernel::ShapeHandle shape,
                               std::vector<ThreadMark>& marks) {
    FeatureId at = body;
    while (const auto* t = dynamic_cast<const ThreadFeature*>(doc.find(at))) {
        const auto* before = report.result(t->body());
        if (!before || !before->shape.valid() || !before->names) break;
        const auto where = resolve(t->face(), *before->names);
        if (!where.found() || where.index >= static_cast<int>(before->names->elements.faces.size())) break;
        const auto& face = before->names->elements.faces[static_cast<std::size_t>(where.index)];
        if (face.geom != kernel::GeomKind::Cylinder || !(face.radius > 0)) break;
        ThreadMark m;
        m.axis = face.direction;
        m.point = face.center;
        const double half = face.size / (2 * std::numbers::pi * face.radius) / 2;
        m.from = -half;
        m.to = half;
        if (t->length() > 0 && t->length() < 2 * half - 1e-6) {
            // Shortened: from its start, the face's end where the body ends (as the
            // kernel decides), found from the body's box when the axis is along x, y or z.
            const auto box = kernel.bounds(before->shape);
            const double lo = dot({box.min.x, box.min.y, box.min.z}, m.axis),
                         hi = dot({box.max.x, box.max.y, box.max.z}, m.axis);
            const double c = dot({m.point.x, m.point.y, m.point.z}, m.axis);
            const double bodyLo = std::min(lo, hi), bodyHi = std::max(lo, hi);
            const bool free0 = bodyLo > c - half - 1e-6, free1 = bodyHi < c + half + 1e-6;
            if (free1 && !free0)
                m.from = half - t->length();
            else
                m.to = -half + t->length();
        }
        m.outline = face.radius;
        m.inside = std::abs(2 * face.radius - (t->diameter() - t->pitch())) <
                   std::abs(2 * face.radius - t->diameter());
        const double depth = t->profile() == kernel::ThreadProfile::Iso ? 5 * std::sqrt(3.0) / 16 * t->pitch()
                                                                        : t->pitch() / 2;
        m.thin = m.inside ? t->diameter() / 2 + t->fit() : t->diameter() / 2 - t->fit() - depth;
        const auto number = [](double v) {
            char text[32];
            std::snprintf(text, sizeof text, "%g", v);
            return std::string(text);
        };
        m.label = (t->profile() == kernel::ThreadProfile::Iso ? "M" : "") + number(t->diameter()) + "x" +
                  number(t->pitch());
        if (t->profile() == kernel::ThreadProfile::Square) m.label += " square";
        if (t->profile() == kernel::ThreadProfile::Round) m.label += " round";
        if (t->leftHanded()) m.label += " LH";
        marks.push_back(m);
        shape = before->shape;
        at = t->body();
    }
    return shape;
}

void shapesOf(const Document& doc, const RebuildReport& report, kernel::IKernel& kernel,
              std::vector<kernel::ShapeHandle>& shapes, std::vector<std::string>& names,
              std::vector<FeatureId>* bodies = nullptr, std::vector<int>* groups = nullptr,
              std::vector<DocId>* parts = nullptr, const ExplodedView* explode = nullptr,
              std::vector<std::vector<ThreadMark>>* threads = nullptr) {
    if (doc.kind() == DocKind::Assembly) {
        int group = 0;
        for (const auto& c : doc.components()) {
            const auto* built = report.part(c.part);
            if (!built) continue;
            const auto* where = report.placementOf(c.id);
            auto at = where ? *where : c.placement;
            // Pulled apart along an exploded view's steps.
            if (explode) {
                const auto by = explodePath(*explode, c.id).back();
                at.origin = {at.origin.x + by.x, at.origin.y + by.y, at.origin.z + by.z};
            }
            const auto motion = kernel::toMotion(at);
            const auto* partDoc = doc.findPart(c.part);
            for (const auto& body : built->bodies()) {
                const auto* r = built->result(body);
                if (!r || !r->shape.valid()) continue;
                std::vector<ThreadMark> marks;
                const auto drawn =
                    partDoc ? unthreaded(*partDoc, *built, kernel, body, r->shape, marks) : r->shape;
                auto moved = kernel.transform(drawn, motion);
                if (!moved.ok()) continue;
                // The threads go where the component is.
                for (auto& m : marks) {
                    const auto p0 = kernel::apply(at, m.point);
                    const auto p1 =
                        kernel::apply(at, {m.point.x + m.axis.x, m.point.y + m.axis.y, m.point.z + m.axis.z});
                    m.point = p0;
                    m.axis = {p1.x - p0.x, p1.y - p0.y, p1.z - p0.z};
                }
                if (threads) threads->push_back(std::move(marks));
                shapes.push_back(moved.shape);
                names.push_back(c.name);
                if (groups) groups->push_back(group);
                if (parts) parts->push_back(c.part);
            }
            ++group;
        }
        return;
    }
    for (const auto& body : report.bodies()) {
        const auto* r = report.result(body);
        if (!r || !r->shape.valid()) continue;
        std::vector<ThreadMark> marks;
        shapes.push_back(unthreaded(doc, report, kernel, body, r->shape, marks));
        if (threads) threads->push_back(std::move(marks));
        if (bodies) bodies->push_back(body);
        if (groups) groups->push_back(static_cast<int>(shapes.size()) - 1);
        if (parts) parts->push_back({});
        const auto* f = doc.find(body);
        names.push_back(f ? f->name() : std::string());
    }
}

// Where each column (or row) of a group of views goes, from its views' widths
// (or heights) on the paper and how far their sizes reach past them: column 0,
// the base view's, at 0, the others far enough apart for their sizes, and at
// least kViewGap. Gives each column's middle, and the group's two ends, with
// room round it (half of kViewGap, or its sizes' and 3 mm more).
struct Column {
    double half = 0;           // half its widest view's width
    double lo = kViewGap / 2;  // the room it needs on its low side, past its lines
    double hi = kViewGap / 2;  // and on its high side
};

struct Spread {
    std::map<int, double> middle;
    double lo = 0, hi = 0;
};

Spread spread(const std::map<int, Column>& columns) {
    Spread out;
    if (columns.empty()) return out;
    const auto at = [&](int c) {
        const auto it = columns.find(c);
        return it == columns.end() ? Column{} : it->second;
    };
    const int first = columns.begin()->first, last = columns.rbegin()->first;
    out.middle[0] = 0;
    for (int c = 1; c <= last; ++c)
        out.middle[c] = out.middle[c - 1] + at(c - 1).half + at(c - 1).hi + at(c).lo + at(c).half;
    for (int c = -1; c >= first; --c)
        out.middle[c] = out.middle[c + 1] - at(c + 1).half - at(c + 1).lo - at(c).hi - at(c).half;
    out.lo = out.middle[first] - at(first).half - at(first).lo;
    out.hi = out.middle[last] + at(last).half + at(last).hi;
    return out;
}

// How far a view's name is under its lines (mm on the paper): 8 mm, or under
// its sizes there.
double labelDrop(double margin) {
    return std::max(8.0, margin + 6);
}

// The room a view needs past its lines on a side, for its sizes there
// (mm on the paper): half of kViewGap, or its sizes and 3 mm more. Below, its
// name goes under them, with 2 mm more.
double room(double margin, bool below) {
    if (below) return std::max(kViewGap / 2, labelDrop(margin) + 2);
    return margin > 0 ? std::max(kViewGap / 2, margin + 3) : kViewGap / 2;
}

// One base view with the views made from it, placed together.
struct Group {
    std::vector<std::size_t> members;  // in the sheet's order; the base view first
    Spread columns, rows;
};

// Places a group's views around its base view at 0, 0 (each view's middle), at
// the scales they'd be drawn at with `sheetScale`, with room for their sizes.
Group arrange(std::vector<Unplaced>& views, std::size_t base, const DrawingScale& sheetScale, bool marks) {
    Group g;
    std::map<int, Column> columns, rows;
    for (std::size_t i = 0; i < views.size(); ++i) {
        if (views[i].base != base) continue;
        g.members.push_back(i);
        const auto& u = views[i];
        const double s = (u.ownScale ? u.scale : sheetScale).factor();
        auto m = sizes::layout(u.sizes, u.sized, s, marks).margin;
        for (auto& side : m) side = std::max(side, u.extra);
        const int c = static_cast<int>(u.cell.x), r = static_cast<int>(u.cell.y);
        auto& col = columns[c];
        col.half = std::max(col.half, s * (u.hi.x - u.lo.x) / 2);
        col.lo = std::max(col.lo, room(m[0], false));
        col.hi = std::max(col.hi, room(m[1], false));
        auto& row = rows[r];
        row.half = std::max(row.half, s * (u.hi.y - u.lo.y) / 2);
        row.lo = std::max(row.lo, room(m[2], true));
        row.hi = std::max(row.hi, room(m[3], false));
    }
    g.columns = spread(columns);
    g.rows = spread(rows);
    for (auto i : g.members) {
        auto& u = views[i];
        u.at = {g.columns.middle[static_cast<int>(u.cell.x)], g.rows.middle[static_cast<int>(u.cell.y)]};
    }
    return g;
}

// ---- The sheet's own lines and texts -------------------------------------------

kernel::Curve2 segment(double x0, double y0, double x1, double y1) {
    return kernel::Line2{{x0, y0}, {x1, y1}};
}

void rectangle(std::vector<SheetLine>& out, const SheetBox& b, Pen pen) {
    out.push_back({segment(b.min.x, b.min.y, b.max.x, b.min.y), pen});
    out.push_back({segment(b.max.x, b.min.y, b.max.x, b.max.y), pen});
    out.push_back({segment(b.max.x, b.max.y, b.min.x, b.max.y), pen});
    out.push_back({segment(b.min.x, b.max.y, b.min.x, b.min.y), pen});
}

// The projection symbol in a box: a cone's side (a trapezoid) and its end (two
// circles), the end on the right. In third-angle the cone's narrow end points
// at its end view; in first-angle, away from it (ISO 5456-2).
void projectionSymbol(std::vector<SheetLine>& out, const SheetBox& box, Projection projection) {
    const double big = 4, small = 2;  // the cone's radii (mm)
    const double cy = (box.min.y + box.max.y) / 2;
    const double coneLeft = box.min.x + 3, coneRight = coneLeft + 8;
    const double leftR = projection == Projection::ThirdAngle ? big : small;
    const double rightR = projection == Projection::ThirdAngle ? small : big;
    out.push_back({segment(coneLeft, cy - leftR, coneRight, cy - rightR), Pen::Thin});
    out.push_back({segment(coneRight, cy - rightR, coneRight, cy + rightR), Pen::Thin});
    out.push_back({segment(coneRight, cy + rightR, coneLeft, cy + leftR), Pen::Thin});
    out.push_back({segment(coneLeft, cy + leftR, coneLeft, cy - leftR), Pen::Thin});
    const kernel::Point2 end{coneRight + 4 + big, cy};
    out.push_back({kernel::Circle2{end, big}, Pen::Thin});
    out.push_back({kernel::Circle2{end, small}, Pen::Thin});
}

// The title block, in its box in the sheet's bottom right corner (140 x 32 mm):
//
//   +--------------------------------------------------+
//   | Title                                             |  12 mm
//   +--------------------------+-------------+---------+
//   | Material: PLA            | Scale: 1:2  | Sheet 1 |   7 mm
//   +--------------------------+-------------+ of 2    |
//   | Drawn by: Ana            | Date: ...   +---------+   7 mm
//   +--------------------------+-------------+ symbol  |
//   | Class: ...               | Teacher: .. |         |   6 mm
//   +--------------------------+-------------+---------+
//        70 mm                     45 mm       25 mm
void titleBlock(DrawnSheet& s) {
    const auto& b = s.titleBlock;
    const double x0 = b.min.x, y0 = b.min.y, x1 = b.max.x, y1 = b.max.y;
    const double xa = x0 + 70, xb = x0 + 115;
    const double rowTitle = y1 - 12, row2 = rowTitle - 7, row3 = row2 - 7;
    rectangle(s.frame, b, Pen::Thin);
    s.frame.push_back({segment(x0, rowTitle, x1, rowTitle), Pen::Thin});
    s.frame.push_back({segment(x0, row2, xb, row2), Pen::Thin});
    s.frame.push_back({segment(x0, row3, xb, row3), Pen::Thin});
    s.frame.push_back({segment(xa, rowTitle, xa, y0), Pen::Thin});
    s.frame.push_back({segment(xb, rowTitle, xb, y0), Pen::Thin});
    const double symbolTop = row2 - 2;
    s.frame.push_back({segment(xb, symbolTop, x1, symbolTop), Pen::Thin});
    projectionSymbol(s.frame, {{xb, y0}, {x1, symbolTop}}, s.projection);

    const auto text = [&](double x, double y, double h, std::string t, TextAlign a = TextAlign::Left) {
        s.texts.push_back({{x, y}, h, std::move(t), a});
    };
    const auto shown = [](const std::string& t) { return t.empty() ? std::string("-") : t; };
    const double pad = 2;
    text(x0 + pad, rowTitle + 3.5, 5, shown(s.title.title));
    text(x0 + pad, row2 + 2, 3, "Material: " + shown(s.title.material));
    text(xa + pad, row2 + 2, 3, "Scale: " + scaleText(s.scale));
    text(x0 + pad, row3 + 2, 3, "Drawn by: " + shown(s.title.drawnBy));
    text(xa + pad, row3 + 2, 3, "Date: " + shown(s.title.date));
    text(x0 + pad, y0 + 1.75, 2.5, "Class: " + shown(s.title.className));
    text(xa + pad, y0 + 1.75, 2.5, "Teacher: " + shown(s.title.teacher));
    text((xb + x1) / 2, row2 + 4, 2.5, "Sheet " + std::to_string(s.number) + " of " + std::to_string(s.count),
         TextAlign::Center);
    text((xb + x1) / 2, row2 + 0.5, 2, s.projection == Projection::ThirdAngle ? "Third angle" : "First angle",
         TextAlign::Center);
}

}  // namespace

double penWidth(Pen pen) {
    switch (pen) {
        case Pen::Visible:
            return 0.5;
        case Pen::Hidden:
        case Pen::Thin:
        case Pen::Size:
        case Pen::Center:
        case Pen::Hatch:
            return 0.25;
        case Pen::Border:
        case Pen::Cut:
            return 0.7;
    }
    return 0.25;
}

double textWidth(const std::string& text, double height) {
    // Helvetica's letter widths (thousandths of its size), from its AFM file,
    // for letters 32 to 126, and a few more; the rest are taken as 556. Its
    // capital letters are 0.718 of its size tall.
    static constexpr int kAscii[95] = {
        278, 278, 355, 556, 556, 889, 667, 191, 333, 333, 389, 584, 278, 333,  278, 278, 556, 556, 556,
        556, 556, 556, 556, 556, 556, 556, 278, 278, 584, 584, 584, 556, 1015, 667, 667, 722, 722, 667,
        611, 778, 722, 278, 500, 667, 556, 833, 722, 778, 667, 778, 722, 667,  611, 722, 667, 944, 667,
        667, 611, 278, 278, 278, 469, 556, 333, 556, 556, 500, 556, 556, 278,  556, 556, 222, 222, 500,
        222, 833, 556, 556, 556, 556, 333, 500, 278, 556, 500, 722, 500, 500,  500, 334, 260, 334, 584};
    double units = 0;
    for (std::size_t i = 0; i < text.size();) {
        const auto c = static_cast<unsigned char>(text[i]);
        std::uint32_t cp = c;
        int more = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : 3;
        if (more) cp = c & (0x3F >> more);
        ++i;
        for (; more > 0 && i < text.size(); --more, ++i)
            cp = (cp << 6) | (static_cast<unsigned char>(text[i]) & 0x3F);
        if (cp >= 32 && cp <= 126) {
            units += kAscii[cp - 32];
        } else if (cp == 0xD8) {  // Ø
            units += 778;
        } else if (cp == 0xD7) {  // ×
            units += 584;
        } else if (cp == 0xB0) {  // °
            units += 400;
        } else {
            units += 556;
        }
    }
    return units / 1000 * height / 0.718;
}

const Document& sheetDesign(const Document& doc, const Sheet& sheet) {
    if (!sheet.part || doc.kind() != DocKind::Assembly) return doc;
    const auto* part = doc.findPart(*sheet.part);
    return part ? *part : doc;
}

std::string sizeName(const Document& doc, const std::string& key) {
    for (const auto& sheet : doc.drawings().sheets)
        if (const auto* p = sheet.findPicked(key)) return p->name;
    const auto slash = key.find('/');
    if (slash == std::string::npos) return key;
    const std::string first = key.substr(0, slash), second = key.substr(slash + 1);
    if (first == "overall") return "overall." + second;
    const auto id = FeatureId::parse(first);
    const auto* f = id ? doc.find(*id) : nullptr;
    if (!f) return key;
    if (const auto* sketch = dynamic_cast<const SketchFeature*>(f)) {
        for (const auto& c : sketch->sketch().constraints)
            if (c.id.toString() == second) return f->name() + "." + c.name;
        return key;
    }
    return f->name() + "." + second;
}

std::optional<std::string> sizeKey(const Document& doc, std::string_view name, std::string& why) {
    for (const auto& sheet : doc.drawings().sheets)
        for (const auto& p : sheet.picked)
            if (p.name == name) return p.key();
    const auto dot = name.rfind('.');
    if (dot == std::string_view::npos) {
        why = "There's no size called " + std::string(name) +
              ". A size is called by its step and number, like Box1.size_x, Sketch1.Length1 or overall.x, or "
              "by its own name if you picked it, like Size1 (open --sheets lists them).";
        return std::nullopt;
    }
    const std::string first(name.substr(0, dot)), second(name.substr(dot + 1));
    if (first == "overall") {
        if (second == "x" || second == "y" || second == "z") return "overall/" + second;
        why = "An overall size is overall.x, overall.y or overall.z. You wrote " + std::string(name) + ".";
        return std::nullopt;
    }
    const Feature* f = nullptr;
    for (std::size_t i = 0; i < doc.featureCount() && !f; ++i)
        if (doc.featureAt(i).name() == first) f = &doc.featureAt(i);
    if (!f) {
        why = doc.name() + " has no step called " + first + ".";
        return std::nullopt;
    }
    if (const auto* sketch = dynamic_cast<const SketchFeature*>(f)) {
        std::string names;
        for (const auto& c : sketch->sketch().constraints) {
            if (!sketch::isDimension(c.kind) || c.kind == sketch::ConstraintKind::Angle) continue;
            if (c.name == second) return f->id().toString() + "/" + c.id.toString();
            names += (names.empty() ? "" : ", ") + c.name;
        }
        why = first + " has no size called " + second + "." +
              (names.empty() ? " It has no dimensions." : " Its sizes are: " + names + ".");
        return std::nullopt;
    }
    const auto& shown = sizes::numbersShown(f->type());
    if (std::find(shown.begin(), shown.end(), second) != shown.end())
        return f->id().toString() + "/" + second;
    std::string names;
    for (const auto& n : shown) names += (names.empty() ? "" : ", ") + n;
    why = first + " has no size called " + second + "." +
          (names.empty() ? " Its numbers aren't shown on drawings." : " Its sizes are: " + names + ".");
    return std::nullopt;
}

// How far past a view's lines its balloons go (mm on the paper), and their radius.
constexpr double kBalloonOut = 12, kBalloonRadius = 5;

// A point on the box `half` round `mid`, and back: s goes once round it,
// counterclockwise from its right side's middle.
double aroundBox(const kernel::Point2& p, const kernel::Point2& mid, const kernel::Point2& half) {
    const double w = 2 * half.x, h = 2 * half.y;
    const double x = p.x - mid.x, y = p.y - mid.y;
    if (std::abs(x - half.x) < 1e-9 && y >= 0) return y;
    if (std::abs(y - half.y) < 1e-9) return half.y + (half.x - x);
    if (std::abs(x + half.x) < 1e-9) return half.y + w + (half.y - y);
    if (std::abs(y + half.y) < 1e-9) return half.y + w + h + (x + half.x);
    return 2 * (w + h) - (half.y - (y + half.y));  // the right side, below its middle
}
kernel::Point2 onBox(double t, const kernel::Point2& mid, const kernel::Point2& half) {
    const double w = 2 * half.x, h = 2 * half.y, all = 2 * (w + h);
    t = std::fmod(std::fmod(t, all) + all, all);
    if (t < half.y) return {mid.x + half.x, mid.y + t};
    t -= half.y;
    if (t < w) return {mid.x + half.x - t, mid.y + half.y};
    t -= w;
    if (t < h) return {mid.x - half.x, mid.y + half.y - t};
    t -= h;
    if (t < w) return {mid.x - half.x + t, mid.y - half.y};
    t -= w;
    return {mid.x + half.x, mid.y - half.y + t};
}

// An assembly view's balloons: for each part, a leader to the middle of the
// longest line of the first of its components the view shows, and a circle
// with its item number, round the view kBalloonOut past its lines, in the
// order the leaders go round, at least a balloon and 2 mm apart.
std::vector<DrawnBalloon> balloonsOn(const DrawnView& d, const Document& doc,
                                     const std::vector<PartsListRow>& rows,
                                     const std::vector<std::string>& shapeNames,
                                     const std::vector<BalloonMove>& moves) {
    std::vector<DrawnBalloon> out;
    for (const auto& row : rows) {
        for (const auto& c : doc.components()) {
            if (c.part != row.part) continue;
            double best = 0;
            std::optional<kernel::Point2> on;
            for (const auto& l : d.visible) {
                const auto shape = static_cast<std::size_t>(l.shape);
                if (shape >= shapeNames.size() || shapeNames[shape] != c.name) continue;
                for (const auto& [a, b] : chords(l.curve))
                    if (const double len = std::hypot(b.x - a.x, b.y - a.y); len > best) {
                        best = len;
                        on = kernel::Point2{(a.x + b.x) / 2, (a.y + b.y) / 2};
                    }
            }
            if (!on) continue;  // not on this view: the next component of the part
            DrawnBalloon b;
            b.item = row.item;
            b.part = row.part;
            b.component = c.name;
            b.on = *on;
            b.radius = kBalloonRadius;
            out.push_back(std::move(b));
            break;
        }
    }
    if (out.empty()) return out;
    const kernel::Point2 mid = d.at;
    // Its circle, number and leader, once it's placed.
    const auto finish = [](DrawnBalloon& b) {
        const double dx = b.at.x - b.on.x, dy = b.at.y - b.on.y, len = std::hypot(dx, dy);
        b.lines.push_back({kernel::Circle2{b.at, b.radius}, Pen::Size});
        if (len > b.radius)
            b.lines.push_back(
                {kernel::Line2{b.on, {b.at.x - dx / len * b.radius, b.at.y - dy / len * b.radius}},
                 Pen::Size});
        b.text = {{b.at.x, b.at.y - 1.75}, 3.5, std::to_string(b.item), TextAlign::Center};
    };
    // The ones the student dragged, where they put them.
    for (auto& b : out)
        for (const auto& m : moves)
            if (m.part == b.part) {
                b.at = {mid.x + m.at.x, mid.y + m.at.y};
                b.moved = true;
                finish(b);
            }
    // The others round the view, where a line from its middle through each leader's end meets the ring.
    const kernel::Point2 half{d.size.x / 2 + kBalloonOut, d.size.y / 2 + kBalloonOut};
    std::vector<std::pair<double, std::size_t>> along;
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (out[i].moved) continue;
        double dx = out[i].on.x - mid.x, dy = out[i].on.y - mid.y;
        if (std::hypot(dx, dy) < 1e-9) dx = 1;
        const double t = std::min(std::abs(dx) > 1e-12 ? half.x / std::abs(dx) : 1e300,
                                  std::abs(dy) > 1e-12 ? half.y / std::abs(dy) : 1e300);
        along.push_back({aroundBox({mid.x + t * dx, mid.y + t * dy}, mid, half), i});
    }
    std::sort(along.begin(), along.end());
    const double gap = 2 * kBalloonRadius + 2;
    for (std::size_t k = 1; k < along.size(); ++k)
        along[k].first = std::max(along[k].first, along[k - 1].first + gap);
    for (const auto& [t, i] : along) {
        auto& b = out[i];
        b.at = onBox(t, mid, half);
        finish(b);
    }
    return out;
}

// The parts list table's lines and texts: a heading row at the bottom, the
// items going up from it, in columns Item, Part, Count, Material, Mass each.
void partsTable(DrawnSheet& s, const DrawnPartsList& t) {
    const double widths[] = {12, 50, 14, 36, 28};  // 140 mm, as wide as the title block
    const auto& b = t.box;
    rectangle(s.frame, b, Pen::Thin);
    double x = b.min.x;
    for (int c = 0; c < 4; ++c) {
        x += widths[c];
        s.frame.push_back({kernel::Line2{{x, b.min.y}, {x, b.max.y}}, Pen::Thin});
    }
    for (std::size_t r = 1; r <= t.rows.size(); ++r) {
        const double y = b.min.y + kPartsListRow * static_cast<double>(r);
        s.frame.push_back({kernel::Line2{{b.min.x, y}, {b.max.x, y}}, Pen::Thin});
    }
    const auto row = [&](std::size_t r, const std::vector<std::string>& cells) {
        const double y = b.min.y + kPartsListRow * static_cast<double>(r) + (kPartsListRow - 2.5) / 2;
        double left = b.min.x;
        for (std::size_t c = 0; c < cells.size(); ++c) {
            // Numbers in the middle (or at the right, for the mass), words at the left.
            const bool middle = c == 0 || c == 2, right = c == 4;
            const double at = middle ? left + widths[c] / 2 : right ? left + widths[c] - 2 : left + 2;
            s.texts.push_back({{at, y},
                               2.5,
                               cells[c],
                               middle  ? TextAlign::Center
                               : right ? TextAlign::Right
                                       : TextAlign::Left});
            left += widths[c];
        }
    };
    row(0, {"Item", "Part", "Count", "Material", "Mass each"});
    for (std::size_t r = 0; r < t.rows.size(); ++r) {
        const auto& p = t.rows[r];
        char mass[32];
        std::snprintf(mass, sizeof mass, "%.2f g", p.gramsEach);
        row(r + 1, {std::to_string(p.item), p.name, std::to_string(p.count),
                    p.material.empty() ? "-" : p.material, p.built ? std::string(mass) : std::string("-")});
    }
}

namespace {

// sheets: all the sheets of the design the sheet is in, for its number.
// A view's threads, drawn the usual way (ISO 6410): a thin line each side
// along an outside thread's root where it's seen side-on; a thin three-quarter
// circle at an outside thread's root, or an inside thread's outside, where it's
// seen end-on. Each thread is labeled once on a sheet, on the first view that
// shows it, beside it.
void threadLines(DrawnView& d, const kernel::ViewDirection& look, double s,
                 const std::vector<std::vector<ThreadMark>>& threads,
                 std::vector<std::pair<std::size_t, std::size_t>>& labeled, std::vector<SheetText>& texts) {
    const double ll = std::sqrt(dot(look.look, look.look));
    const kernel::Vec3 into{look.look.x / ll, look.look.y / ll, look.look.z / ll};
    const double along = dot(look.up, into);
    kernel::Vec3 up{look.up.x - along * into.x, look.up.y - along * into.y, look.up.z - along * into.z};
    const double ul = std::sqrt(dot(up, up));
    up = {up.x / ul, up.y / ul, up.z / ul};
    const kernel::Vec3 right{into.y * up.z - into.z * up.y, into.z * up.x - into.x * up.z,
                             into.x * up.y - into.y * up.x};
    const auto sheet = [&](const kernel::Point3& p) {
        const kernel::Vec3 v{p.x, p.y, p.z};
        return kernel::Point2{d.origin.x + s * dot(v, right), d.origin.y + s * dot(v, up)};
    };
    const auto at = [](const ThreadMark& m, double t) {
        return kernel::Point3{m.point.x + m.axis.x * t, m.point.y + m.axis.y * t, m.point.z + m.axis.z * t};
    };
    for (std::size_t i = 0; i < threads.size(); ++i) {
        for (std::size_t j = 0; j < threads[i].size(); ++j) {
            const auto& m = threads[i][j];
            const double facing = dot(m.axis, into);
            std::optional<SheetText> label;
            if (std::abs(facing) > 1 - 1e-6) {
                // End-on: three quarters of a circle, its gap at the top right.
                const auto c = sheet(at(m, 0));
                d.threads.push_back(
                    {kernel::Arc2{c, s * m.thin, std::numbers::pi / 2, 2 * std::numbers::pi}, Pen::Thin});
                const double out = s * m.outline * std::sqrt(0.5) + 2;
                label = SheetText{{c.x + out, c.y + out}, 3.5, m.label, TextAlign::Left, 0};
            } else if (std::abs(facing) < 1e-6) {
                // Side-on: an outside thread's root, each side of its axis; an
                // inside one's lines are inside the body, so not drawn here.
                const kernel::Vec3 side{into.y * m.axis.z - into.z * m.axis.y,
                                        into.z * m.axis.x - into.x * m.axis.z,
                                        into.x * m.axis.y - into.y * m.axis.x};
                if (m.inside) continue;
                for (const double k : {m.thin, -m.thin}) {
                    const auto a = at(m, m.from), b = at(m, m.to);
                    d.threads.push_back(
                        {kernel::Line2{sheet({a.x + side.x * k, a.y + side.y * k, a.z + side.z * k}),
                                       sheet({b.x + side.x * k, b.y + side.y * k, b.z + side.z * k})},
                         Pen::Thin});
                }
                // The label beside the outline, at the thread's middle, on its
                // upper or right side.
                const auto mid = at(m, (m.from + m.to) / 2);
                auto edge = sheet(
                    {mid.x + side.x * m.outline, mid.y + side.y * m.outline, mid.z + side.z * m.outline});
                auto other = sheet(
                    {mid.x - side.x * m.outline, mid.y - side.y * m.outline, mid.z - side.z * m.outline});
                if (other.y > edge.y + 1e-9 || (std::abs(other.y - edge.y) < 1e-9 && other.x > edge.x))
                    std::swap(edge, other);
                const bool across = std::abs(edge.y - other.y) > std::abs(edge.x - other.x);
                label = across ? SheetText{{edge.x, edge.y + 2}, 3.5, m.label, TextAlign::Center, 0}
                               : SheetText{{edge.x + 2, edge.y - 1.75}, 3.5, m.label, TextAlign::Left, 0};
            }
            if (!label) continue;
            if (std::find(labeled.begin(), labeled.end(), std::pair{i, j}) != labeled.end()) continue;
            labeled.push_back({i, j});
            texts.push_back(*label);
        }
    }
}

DrawnSheet drawOne(const Document& doc, const RebuildReport& report, kernel::IKernel& kernel,
                   const Sheet& sheet, Projection projection, const std::vector<Sheet>& sheets) {
    DrawnSheet out;
    out.id = sheet.id;
    out.name = sheet.name;
    out.size = sheetSize(sheet);
    out.projection = projection;
    out.border = {{kSheetMargin, kSheetMargin}, {out.size.x - kSheetMargin, out.size.y - kSheetMargin}};
    out.titleBlock = {{out.border.max.x - kTitleBlockWidth, out.border.min.y},
                      {out.border.max.x, out.border.min.y + kTitleBlockHeight}};
    out.area = {{out.border.min.x, out.titleBlock.max.y}, out.border.max};
    std::vector<std::string> materials;
    if (doc.kind() == DocKind::Part)
        for (const auto& body : report.bodies()) materials.push_back(doc.materialOf(body).name);
    out.title = titleShown(doc, materials, sheet.title);

    std::vector<kernel::ShapeHandle> shapes;
    std::vector<FeatureId> bodies;
    std::vector<int> shapeGroups;  // each shape's component (a part's body: its own)
    std::vector<DocId> parts;
    std::vector<std::vector<ThreadMark>> threads;  // each shape's
    shapesOf(doc, report, kernel, shapes, out.shapes, &bodies, &shapeGroups, &parts, nullptr, &threads);
    std::vector<std::pair<std::size_t, std::size_t>> labeled;  // threads labeled already: shape, thread
    // An assembly's parts list table, above its title block: the views go above
    // it, and the ones at the left beside it too, if that lets them be bigger.
    std::optional<double> corner;  // the table's left side, in mm
    std::vector<PartsListRow> rows;
    if (doc.kind() == DocKind::Assembly) rows = partsList(doc, report, kernel);
    if (sheet.partsList && !rows.empty()) {
        DrawnPartsList table;
        table.box = {{out.titleBlock.min.x, out.titleBlock.max.y},
                     {out.titleBlock.max.x,
                      out.titleBlock.max.y + kPartsListRow * static_cast<double>(rows.size() + 1)}};
        table.rows = rows;
        if (sheet.partsListAt) {
            // Where the student dragged it, kept on the paper; the views don't leave room for it.
            const auto size = table.box.size();
            const double x = std::clamp(sheet.partsListAt->x, 0.0, std::max(0.0, out.size.x - size.x));
            const double y = std::clamp(sheet.partsListAt->y, 0.0, std::max(0.0, out.size.y - size.y));
            table.box = {{x, y}, {x + size.x, y + size.y}};
            table.moved = true;
            // The views keep clear of it: the biggest part of their area left
            // below, above, left or right of it.
            const auto& t = table.box;
            auto& a = out.area;
            if (t.min.x < a.max.x && t.max.x > a.min.x && t.min.y < a.max.y && t.max.y > a.min.y) {
                const SheetBox sides[] = {{a.min, {a.max.x, t.min.y}},
                                          {{a.min.x, t.max.y}, a.max},
                                          {a.min, {t.min.x, a.max.y}},
                                          {{t.max.x, a.min.y}, a.max}};
                const auto room = [](const SheetBox& b) {
                    return std::max(0.0, b.max.x - b.min.x) * std::max(0.0, b.max.y - b.min.y);
                };
                const SheetBox* best = &sides[0];
                for (const auto& side : sides)
                    if (room(side) > room(*best)) best = &side;
                a = *best;
            }
        } else {
            out.area.min.y = table.box.max.y;
            if (table.box.min.x > out.border.min.x) corner = table.box.min.x;
        }
        out.partsList = std::move(table);
    }
    // For sections: the line each shape is left whole along. In an assembly, a
    // long round part (a pin, an axle, a round screw), unless the student said
    // to cut it; or any part they said never to cut.
    std::vector<std::optional<kernel::Vec3>> whole(shapes.size());
    const bool sections = std::any_of(sheet.views.begin(), sheet.views.end(),
                                      [](const DrawingView& v) { return v.section.has_value(); });
    if (sections && doc.kind() == DocKind::Assembly)
        for (std::size_t i = 0; i < shapes.size(); ++i) {
            const auto* said = doc.drawings().findPartCut(parts[i]);
            if (said && said->cut) continue;
            if (said && !said->cut) {
                // Never cut: a line of no length runs along every cut, so it's always whole.
                whole[i] = kernel::Vec3{};
                continue;
            }
            whole[i] = roundAxis(kernel.elements(shapes[i]));
        }
    if (doc.kind() == DocKind::Part) out.bodies = bodies;

    // Each view's lines at 1:1, and where it sits around its base view.
    std::vector<Unplaced> views(sheet.views.size());
    for (std::size_t i = 0; i < sheet.views.size(); ++i) {
        const auto& v = sheet.views[i];
        auto& u = views[i];
        u.view = &v;
        u.base = i;
        if (!v.from.isNil()) {
            for (std::size_t b = 0; b < i; ++b) {
                if (sheet.views[b].id != v.from) continue;
                const auto place = projectedPlace(sheet.views[b].side, v.side, out.projection);
                const auto offset = place.value_or(kernel::Point2{1, 1});
                u.base = views[b].base;
                u.cell = {views[b].cell.x + offset.x, views[b].cell.y + offset.y};
                // Its place is taken (a section beside the view of that side):
                // the next place out, the same way.
                const auto taken = [&] {
                    for (std::size_t o = 0; o < i; ++o)
                        if (views[o].base == u.base && views[o].cell.x == u.cell.x &&
                            views[o].cell.y == u.cell.y)
                            return true;
                    return false;
                };
                while (place && taken()) u.cell = {u.cell.x + offset.x, u.cell.y + offset.y};
                if (offset.x == 0 || offset.y == 0)
                    u.lineUp = kernel::Point2{offset.x != 0 ? 1.0 : 0.0, offset.y != 0 ? 1.0 : 0.0};
                break;
            }
        }
        const auto& root = sheet.views[u.base];
        u.ownScale = root.scale.has_value();
        u.scale = root.scale.value_or(DrawingScale{});
        if (shapes.empty()) continue;
        kernel::ProjectOptions options;
        options.hidden = v.hidden;
        options.smooth = v.smooth;
        // An assembly's exploded view: its components moved along its steps.
        const auto* explode =
            v.exploded && doc.kind() == DocKind::Assembly ? doc.findExplodedView(*v.exploded) : nullptr;
        std::vector<kernel::ShapeHandle> moved;
        if (explode) {
            std::vector<std::string> names;
            shapesOf(doc, report, kernel, moved, names, nullptr, nullptr, nullptr, explode);
        }
        const auto& viewShapes = explode ? moved : shapes;
        if (v.section && !v.from.isNil()) {
            section(u, v, sheet, viewShapes, whole, kernel, options, out.issues);
            if (!u.lines.ok()) {
                out.issues.push_back(
                    {"drawing.view_failed",
                     Severity::Warning,
                     v.name + " on " + sheet.name + " couldn't be drawn: " +
                         (u.lines.issues.empty() ? std::string() : u.lines.issues.front().message),
                     {}});
                u.lines = {};
                continue;
            }
            box(u);
            continue;
        }
        u.lines = kernel.project(viewShapes, viewDirection(v.side), options);
        if (!u.lines.ok()) {
            out.issues.push_back(
                {"drawing.view_failed",
                 Severity::Warning,
                 v.name + " on " + sheet.name + " couldn't be drawn: " +
                     (u.lines.issues.empty() ? std::string() : u.lines.issues.front().message),
                 {}});
            u.lines = {};
            continue;
        }
        box(u);
    }

    // An assembly's balloons go on one view: its first exploded view, or else
    // its first Iso view, or else its first view; with room round it for them.
    std::optional<std::size_t> balloonView;
    if (sheet.balloons && !rows.empty() && !views.empty()) {
        for (std::size_t i = 0; i < views.size() && !balloonView; ++i)
            if (sheet.views[i].exploded) balloonView = i;
        for (std::size_t i = 0; i < views.size() && !balloonView; ++i)
            if (sheet.views[i].side == ViewSide::Iso) balloonView = i;
        if (!balloonView) balloonView = 0;
        views[*balloonView].extra = kBalloonOut + 2 * kBalloonRadius;
    }

    // A part's sizes, each on one of its views (not an assembly's).
    const auto axes =
        doc.kind() == DocKind::Part ? sizes::axesOf(report, bodies) : std::vector<sizes::Axis3>{};
    if (doc.kind() == DocKind::Part) {
        std::vector<sizes::SizedView> sized;
        for (std::size_t i = 0; i < views.size(); ++i) {
            auto& u = views[i];
            u.sized.direction = viewDirection(u.view->side);
            u.sized.lines = &u.lines;
            u.sized.axes = &axes;
            // A section's center lines: only along the holes it cuts through
            // (the others are behind the cut, and not drawn).
            if (u.view->section && u.cutAt) {
                const int k = axisOf(viewDirection(u.view->side).look);
                for (const auto& axis : axes)
                    if (std::abs(along({axis.from.x, axis.from.y, axis.from.z}, k) - *u.cutAt) < 1e-6 &&
                        std::abs(along({axis.to.x, axis.to.y, axis.to.z}, k) - *u.cutAt) < 1e-6)
                        u.cutAxes.push_back(axis);
                u.sized.axes = &u.cutAxes;
            }
            u.sized.lo = u.lo;
            u.sized.hi = u.hi;
            // No sizes on an Iso view (not true size), or a section's yet (its
            // lines are the cut shapes', not the bodies').
            u.sized.usable = u.view->side != ViewSide::Iso && !u.view->section &&
                             !(u.lines.visible.empty() && u.lines.hidden.empty());
            for (std::size_t j = 0; j < views.size(); ++j) {
                if (j == i || views[j].base != u.base) continue;
                const auto& c = views[j].cell;
                if (c.y == u.cell.y) u.sized.neighbor[c.x < u.cell.x ? 0 : 1] = true;
                if (c.x == u.cell.x) u.sized.neighbor[c.y < u.cell.y ? 2 : 3] = true;
            }
            sized.push_back(u.sized);
        }
        auto placedSizes = sizes::assign(sizes::modelSizes(doc, report, bodies), sized, doc.lengthUnit());
        for (std::size_t i = 0; i < views.size(); ++i) {
            auto& mine = placedSizes[i];
            // The student's changes: removed ones go, moved ones keep their place.
            std::erase_if(mine, [&](const sizes::Assigned& a) {
                const auto* c = sheet.findSize(a.key);
                return c && c->removed;
            });
            for (auto& a : mine) {
                a.name = sizeName(doc, a.key);
                if (sheet.names && !a.parameter.empty()) a.text = a.parameter + " = " + a.text;
            }
            // The sizes the student picked on this view.
            for (const auto& p : sheet.picked) {
                if (p.view != views[i].view->id) continue;
                auto picked = sizes::measurePicked(doc, report, bodies, p, sized[i], sheet.name,
                                                   views[i].view->name, doc.lengthUnit());
                if (picked.issue) out.issues.push_back(std::move(*picked.issue));
                if (picked.size) mine.push_back(std::move(*picked.size));
            }
            for (auto& a : mine)
                if (const auto* c = sheet.findSize(a.key)) {
                    if (a.kind == SizeKind::Length) a.out = c->out;
                    if (a.kind != SizeKind::Length) a.bend = c->bend;
                }
            views[i].sizes = std::move(mine);
        }
    } else {
        // An assembly's views get no sizes, but their center marks go where
        // their circles are: round the middle of their lines.
        for (auto& u : views) {
            u.sized.direction = viewDirection(u.view->side);
            u.sized.lines = &u.lines;
            u.sized.lo = u.lo;
            u.sized.hi = u.hi;
        }
    }

    // The base views placed by themselves, each with its group, side by side.
    std::vector<std::size_t> loose;
    for (std::size_t i = 0; i < views.size(); ++i)
        if (views[i].base == i && !sheet.views[i].at) loose.push_back(i);
    // Where the groups go, side by side in a row: the first `left` of them
    // beside the parts list, using the sheet's full height; the others above it.
    struct Row {
        std::vector<Group> groups;
        std::size_t left = 0;
    };
    const auto rowAt = [&](const DrawingScale& s) -> std::optional<Row> {
        Row r;
        double width = 0, height = 0;
        for (std::size_t n = 0; n < loose.size(); ++n) {
            r.groups.push_back(arrange(views, loose[n], s, sheet.centerMarks));
            width += r.groups.back().columns.hi - r.groups.back().columns.lo;
            height = std::max(height, r.groups.back().rows.hi - r.groups.back().rows.lo);
        }
        // Each group has half of kViewGap (or its sizes) round it: half of
        // kViewGap more from the border makes kViewGap.
        const auto space = out.area.size();
        if (width > space.x - kViewGap + 1e-9) return std::nullopt;
        if (height <= space.y - kViewGap + 1e-9) return r;
        if (!corner) return std::nullopt;
        // Too tall above the parts list: the tall ones at the left, beside it.
        const double fullHeight = out.border.max.y - out.border.min.y - kViewGap;
        double leftWidth = 0;
        for (; r.left < r.groups.size(); ++r.left) {
            const auto& g = r.groups[r.left];
            const double w = g.columns.hi - g.columns.lo, h = g.rows.hi - g.rows.lo;
            if (h > fullHeight + 1e-9 || leftWidth + w > *corner - out.area.min.x - kViewGap / 2 + 1e-9)
                break;
            leftWidth += w;
        }
        for (std::size_t n = r.left; n < r.groups.size(); ++n)
            if (r.groups[n].rows.hi - r.groups[n].rows.lo > space.y - kViewGap + 1e-9) return std::nullopt;
        return r;
    };
    const auto fits = [&](const DrawingScale& s) { return rowAt(s).has_value(); };
    if (sheet.scale) {
        out.scale = *sheet.scale;
    } else {
        out.scalePicked = true;
        out.scale = scales().back();
        for (const auto& s : scales()) {
            if (fits(s)) {
                out.scale = s;
                break;
            }
        }
    }
    if (!fits(out.scale))
        out.issues.push_back(
            {"drawing.too_big",
             Severity::Warning,
             "The views on " + sheet.name + " don't fit at " + scaleText(out.scale) +
                 ". Pick a smaller scale, bigger paper, or move some views to another sheet.",
             {}});
    for (auto& u : views)
        if (!u.ownScale) u.scale = out.scale;

    // Groups placed by themselves: side by side, the row in the middle of the
    // area; or the ones beside the parts list in the middle of the space there,
    // and the others in the middle of the space above it, to their right.
    {
        auto row = rowAt(out.scale);
        if (!row) {  // too big at the sheet's scale: in a row anyway
            row = Row{};
            for (auto n : loose) row->groups.push_back(arrange(views, n, out.scale, sheet.centerMarks));
        }
        const auto widthOf = [&](std::size_t from, std::size_t to) {
            double w = 0;
            for (std::size_t n = from; n < to; ++n)
                w += row->groups[n].columns.hi - row->groups[n].columns.lo;
            return w;
        };
        const auto place = [&](std::size_t from, std::size_t to, double lo, double hi, double midY) {
            double x = (lo + hi) / 2 - widthOf(from, to) / 2;
            for (std::size_t n = from; n < to; ++n) {
                const auto& g = row->groups[n];
                const double dx = x - g.columns.lo, dy = midY - (g.rows.lo + g.rows.hi) / 2;
                for (auto i : g.members) views[i].at = {views[i].at.x + dx, views[i].at.y + dy};
                x += g.columns.hi - g.columns.lo;
            }
        };
        if (row->left == 0) {
            place(0, row->groups.size(), out.area.min.x, out.area.max.x,
                  (out.area.min.y + out.area.max.y) / 2);
        } else {
            const double split = out.area.min.x + kViewGap / 2 +
                                 std::max(widthOf(0, row->left), *corner - out.area.min.x - kViewGap / 2 -
                                                                     widthOf(row->left, row->groups.size()));
            place(0, row->left, out.area.min.x + kViewGap / 2, split,
                  (out.border.min.y + out.border.max.y) / 2);
            place(row->left, row->groups.size(), split, out.area.max.x - kViewGap / 2,
                  (out.area.min.y + out.area.max.y) / 2);
            out.area.min.y = out.border.min.y;  // the views go down beside the table
        }
    }
    // Groups whose base view the student put somewhere: around it.
    for (std::size_t i = 0; i < views.size(); ++i) {
        if (views[i].base != i || !sheet.views[i].at) continue;
        const auto g = arrange(views, i, out.scale, sheet.centerMarks);
        const auto at = *sheet.views[i].at;
        for (auto m : g.members) views[m].at = {views[m].at.x + at.x, views[m].at.y + at.y};
    }
    // Projected views the student moved: there, but still lined up with their base views.
    for (std::size_t i = 0; i < views.size(); ++i) {
        auto& u = views[i];
        const auto& v = sheet.views[i];
        if (!v.at || u.base == i) continue;
        u.at = *v.at;
        if (!u.lineUp) continue;
        const auto& from = views[static_cast<std::size_t>(
            std::find_if(sheet.views.begin(), sheet.views.end(),
                         [&](const DrawingView& b) { return b.id == v.from; }) -
            sheet.views.begin())];
        if (u.lineUp->x == 0) u.at.x = from.at.x;  // above or below it: the same x
        if (u.lineUp->y == 0) u.at.y = from.at.y;  // beside it: the same y
    }

    std::vector<double> labelDrops;  // how far each view's name is under it
    for (std::size_t i = 0; i < views.size(); ++i) {
        const auto& u = views[i];
        const auto& v = sheet.views[i];
        DrawnView d;
        d.id = v.id;
        d.name = v.name;
        d.side = v.side;
        d.scale = u.scale;
        d.at = u.at;
        d.placedByItself = !v.at;
        const double s = u.scale.factor();
        d.size = {s * (u.hi.x - u.lo.x), s * (u.hi.y - u.lo.y)};
        const auto from = middle(u);
        d.origin = {u.at.x - s * from.x, u.at.y - s * from.y};
        for (const auto& l : u.lines.visible) d.visible.push_back(placed(l, s, from, u.at));
        for (const auto& l : u.lines.hidden) d.hidden.push_back(placed(l, s, from, u.at));
        auto laid = sizes::layout(u.sizes, u.sized, s, sheet.centerMarks);
        const auto move = [&](kernel::Point2& p) { p = {p.x + u.at.x, p.y + u.at.y}; };
        for (auto& size : laid.sizes) {
            for (auto& l : size.lines) {
                if (auto* line = std::get_if<kernel::Line2>(&l.curve)) {
                    move(line->start);
                    move(line->end);
                } else if (auto* arc = std::get_if<kernel::Arc2>(&l.curve)) {
                    move(arc->center);
                }
            }
            for (auto& a : size.arrows) {
                move(a.tip);
                move(a.left);
                move(a.right);
            }
            move(size.text.at);
        }
        for (auto& l : laid.centerLines) {
            auto& line = std::get<kernel::Line2>(l.curve);
            move(line.start);
            move(line.end);
        }
        d.sizes = std::move(laid.sizes);
        d.centerLines = std::move(laid.centerLines);
        if (!v.section) threadLines(d, viewDirection(v.side), s, threads, labeled, out.texts);
        if (balloonView && *balloonView == i)
            d.balloons = balloonsOn(d, doc, rows, out.shapes, sheet.balloonMoves);
        // A section's hatching, on each shape's cut faces: closer on a small view.
        // Each part (an assembly's component) its own way: 45 degrees, then
        // 135, then 45 and 135 closer together, in turn, so parts that touch
        // can be told apart. A component's bodies all go the same way.
        std::map<int, int> rank;
        for (std::size_t e = 0; e < u.cutEdges.size(); ++e) {
            const auto& edges = u.cutEdges[e];
            if (edges.empty()) continue;
            const int group = e < shapeGroups.size() ? shapeGroups[e] : static_cast<int>(e);
            const int r = rank.emplace(group, static_cast<int>(rank.size())).first->second;
            std::vector<std::pair<kernel::Point2, kernel::Point2>> onSheet;
            double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300;
            for (const auto& [a, b] : edges) {
                const auto pa = kernel::Point2{u.at.x + s * (a.x - from.x), u.at.y + s * (a.y - from.y)};
                const auto pb = kernel::Point2{u.at.x + s * (b.x - from.x), u.at.y + s * (b.y - from.y)};
                onSheet.push_back({pa, pb});
                x0 = std::min({x0, pa.x, pb.x});
                x1 = std::max({x1, pa.x, pb.x});
                y0 = std::min({y0, pa.y, pb.y});
                y1 = std::max({y1, pa.y, pb.y});
            }
            const double gap = (std::min(x1 - x0, y1 - y0) < 20 ? 1.5 : 2.5) * (r / 2 % 2 == 1 ? 0.6 : 1.0);
            for (auto& l : hatching(onSheet, gap, r % 2 == 1)) d.hatch.push_back(std::move(l));
        }
        // The cutting line of each section made from this view, across it where
        // the cut is, with an arrow at each end the way the section looks.
        for (std::size_t j = 0; j < views.size(); ++j) {
            const auto& sv = sheet.views[j];
            if (!sv.section || sv.from != v.id || !views[j].cutAt) continue;
            const auto dir = viewDirection(v.side);
            const kernel::Vec3 up = dir.up;
            const kernel::Vec3 right{dir.look.y * up.z - dir.look.z * up.y,
                                     dir.look.z * up.x - dir.look.x * up.z,
                                     dir.look.x * up.y - dir.look.y * up.x};
            const auto sightLook = viewDirection(sv.side).look;
            const int k = axisOf(sightLook);
            const double c = *views[j].cutAt;
            const bool flat = std::abs(along(up, k)) > 0.5;  // the cut runs across this view
            // Its ends on the sheet, 3 mm past the view's lines: its letters stay
            // clear of the sizes, which start 10 mm out.
            kernel::Point2 e1, e2;
            if (flat) {
                const double y = u.at.y + s * (c * along(up, k) - from.y);
                e1 = {d.at.x - d.size.x / 2 - 3, y};
                e2 = {d.at.x + d.size.x / 2 + 3, y};
            } else {
                const double x = u.at.x + s * (c * along(right, k) - from.x);
                e1 = {x, d.at.y - d.size.y / 2 - 3};
                e2 = {x, d.at.y + d.size.y / 2 + 3};
            }
            const kernel::Point2 sight{along(right, k) * along(sightLook, k),
                                       along(up, k) * along(sightLook, k)};
            const double len = std::hypot(e2.x - e1.x, e2.y - e1.y);
            const kernel::Point2 t{(e2.x - e1.x) / len, (e2.y - e1.y) / len};
            const auto at = [](const kernel::Point2& p, const kernel::Point2& w, double k2) {
                return kernel::Point2{p.x + k2 * w.x, p.y + k2 * w.y};
            };
            d.cutLines.push_back({kernel::Line2{e1, e2}, Pen::Center});
            d.cutLines.push_back({kernel::Line2{e1, at(e1, t, 5)}, Pen::Cut});
            d.cutLines.push_back({kernel::Line2{at(e2, t, -5), e2}, Pen::Cut});
            for (const auto& e : {e1, e2}) {
                const auto tip = at(e, sight, 8);
                d.cutLines.push_back({kernel::Line2{e, at(e, sight, 4)}, Pen::Cut});
                const auto back = at(e, sight, 4);
                d.cutArrows.push_back({tip,
                                       {back.x - 0.7 * sight.y, back.y + 0.7 * sight.x},
                                       {back.x + 0.7 * sight.y, back.y - 0.7 * sight.x}});
                // Its letter just past the arrow's point.
                const auto letter = at(e, sight, 8 + 2 + 2.5);
                SheetText text;
                text.at = {letter.x, letter.y - 2.5};
                text.height = 5;
                text.text = sv.section->label;
                text.align = TextAlign::Center;
                out.texts.push_back(std::move(text));
            }
        }
        labelDrops.push_back(labelDrop(laid.margin[2]));
        out.views.push_back(std::move(d));
    }

    // The sheet's own lines and texts.
    out.count = static_cast<int>(std::max<std::size_t>(sheets.size(), 1));
    for (std::size_t i = 0; i < sheets.size(); ++i)
        if (sheets[i].id == sheet.id) out.number = static_cast<int>(i) + 1;
    rectangle(out.frame, out.border, Pen::Border);
    titleBlock(out);
    if (out.partsList) partsTable(out, *out.partsList);
    bool anySizes = false;
    for (std::size_t i = 0; i < out.views.size(); ++i) {
        const auto& v = out.views[i];
        // Its name under it (and under its sizes there), with its scale if it isn't the sheet's.
        std::string label = v.name;
        if (!(v.scale == out.scale)) label += ", scale " + scaleText(v.scale);
        out.texts.push_back({{v.at.x, v.at.y - v.size.y / 2 - labelDrops[i]}, 3.5, label, TextAlign::Center});
        anySizes = anySizes || !v.sizes.empty();
    }
    if (anySizes)
        out.texts.push_back({{out.border.min.x + 3, out.border.min.y + 3},
                             2.5,
                             "Sizes are in " + std::string(unitSymbol(doc.lengthUnit())) + ".",
                             TextAlign::Left});
    return out;
}

}  // namespace

DrawnSheet drawSheet(const Document& doc, const RebuildReport& report, kernel::IKernel& kernel,
                     const Sheet& sheet) {
    const Projection projection = doc.drawings().projection.value_or(drawingDefaults().projection);
    const auto& sheets = doc.drawings().sheets;
    if (!sheet.part || doc.kind() != DocKind::Assembly)
        return drawOne(doc, report, kernel, sheet, projection, sheets);
    // A sheet for one of an assembly's parts: the part, as its own sheet would draw it.
    const auto* part = doc.findPart(*sheet.part);
    const auto* built = part ? report.part(*sheet.part) : nullptr;
    Sheet own = sheet;
    own.part.reset();
    if (part && built) return drawOne(*part, *built, kernel, own, projection, sheets);
    // Its part is gone: an empty sheet that says so.
    Document none(DocKind::Part, sheet.name);
    auto out = drawOne(none, RebuildReport{}, kernel, own, projection, sheets);
    out.issues.push_back({"drawing.part_gone",
                          Severity::Warning,
                          sheet.name + " draws a part " + doc.name() +
                              " doesn't have any more. Delete the sheet, or make a new one with "
                              "drawing.add_sheet part=<name>.",
                          {}});
    return out;
}

DrawnView drawView(const Document& doc, const RebuildReport& report, kernel::IKernel& kernel, ViewSide side,
                   bool hidden) {
    DrawnView out;
    out.name = sideTitle(side);
    out.side = side;
    out.placedByItself = false;
    std::vector<kernel::ShapeHandle> shapes;
    std::vector<std::string> names;
    shapesOf(doc, report, kernel, shapes, names);
    if (shapes.empty()) return out;
    kernel::ProjectOptions options;
    options.hidden = hidden;
    Unplaced u;
    u.lines = kernel.project(shapes, viewDirection(side), options);
    if (!u.lines.ok()) return out;
    box(u);
    out.at = middle(u);
    out.size = {u.hi.x - u.lo.x, u.hi.y - u.lo.y};
    out.visible = std::move(u.lines.visible);
    out.hidden = std::move(u.lines.hidden);
    return out;
}

}  // namespace sb::model
