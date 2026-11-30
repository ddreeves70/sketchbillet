#include "Project.h"

#include <BRepAdaptor_Surface.hxx>
#include <BRepLProp_SLProps.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Geom2d_Curve.hxx>
#include <Geom_Curve.hxx>
#include <HLRAlgo_EdgeIterator.hxx>
#include <HLRAlgo_Projector.hxx>
#include <HLRBRep_Algo.hxx>
#include <HLRBRep_Curve.hxx>
#include <HLRBRep_Data.hxx>
#include <HLRBRep_EdgeData.hxx>
#include <HLRBRep_FaceData.hxx>
#include <HLRBRep_FaceIterator.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopLoc_Location.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ2d.hxx>
#include <gp_Pnt2d.hxx>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <string>
#include <utility>

namespace sb::kernel::occt {

namespace {

constexpr double kPi = std::numbers::pi;
constexpr double kTurn = 2 * kPi;
// Lines closer than this (mm) lie along each other; pieces shorter than this are dropped.
constexpr double kSame = 1e-6;
// A face whose normal is this close to square to the view (its cosine) is seen side-on.
constexpr double kSideOn = 1e-6;

Diagnostic error(std::string code, std::string message, std::string detail = {}) {
    return Diagnostic{std::move(code), Severity::Error, std::move(message), std::move(detail)};
}

double dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
double length(const Vec3& v) {
    return std::sqrt(dot(v, v));
}
Vec3 scaled(const Vec3& v, double s) {
    return {v.x * s, v.y * s, v.z * s};
}
Vec3 minus(const Vec3& a, const Vec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

// Rounds away noise in the last digits (OCCT gives 39.99999999999999 for 40), so
// the same view is the same numbers on every computer that rounds the same way.
double tidy(double v) {
    const double r = std::round(v * 1e9) / 1e9;
    return r == 0 ? 0 : r;  // no -0
}
Point2 tidy(const gp_Pnt2d& p) {
    return {tidy(p.X()), tidy(p.Y())};
}
double gap(const Point2& a, const Point2& b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

// An angle moved into 0 to 2 pi.
double turned(double a) {
    a = std::fmod(a, kTurn);
    return a < 0 ? a + kTurn : a;
}

// ---- One piece of an edge on the paper ----------------------------------------

// Short straight lines along a curve that isn't a line or a circle on the paper,
// halving each one until its middle is within `tolerance` of the curve.
void follow(const HLRBRep_Curve& c, double a, double b, double tolerance, int depth,
            std::vector<Point2>& out) {
    const Point2 pa = tidy(c.Value(a)), pb = tidy(c.Value(b)), pm = tidy(c.Value((a + b) / 2));
    const double dx = pb.x - pa.x, dy = pb.y - pa.y, chord = std::hypot(dx, dy);
    const double off =
        chord < kSame ? gap(pm, pa) : std::abs(dx * (pm.y - pa.y) - dy * (pm.x - pa.x)) / chord;
    if (off > tolerance && depth < 20) {
        follow(c, a, (a + b) / 2, tolerance, depth + 1, out);
        follow(c, (a + b) / 2, b, tolerance, depth + 1, out);
    } else {
        out.push_back(pb);
    }
}

// The piece of the projected curve from parameter a to b, as a line, an arc, a
// circle or a polyline; nothing if it's a point (an edge seen end-on).
std::optional<Curve2> piece(const HLRBRep_Curve& c, double a, double b, double tolerance) {
    if (b < a) std::swap(a, b);
    const Point2 pa = tidy(c.Value(a)), pb = tidy(c.Value(b)), pm = tidy(c.Value((a + b) / 2));
    if (gap(pa, pb) < kSame && gap(pa, pm) < kSame) return std::nullopt;
    switch (c.GetType()) {
        case GeomAbs_Line:
            return Line2{pa, pb};
        case GeomAbs_Circle: {
            const gp_Circ2d circle = c.Circle();
            const Point2 center = tidy(circle.Location());
            const double radius = tidy(circle.Radius());
            if (gap(pa, pb) < kSame) return Circle2{center, radius};
            const auto angle = [&](const Point2& p) {
                return turned(std::atan2(p.y - center.y, p.x - center.x));
            };
            double start = angle(pa), end = angle(pb);
            // Counterclockwise from start to end must pass the middle; if not, it runs the other way.
            if (turned(angle(pm) - start) > turned(end - start)) std::swap(start, end);
            const double sweep = turned(end - start);
            return Arc2{center, radius, tidy(start), tidy(start + sweep)};
        }
        default:
            break;
    }
    // Anything else: start with 8 steps (so a closed curve doesn't look like a
    // point), then halve where needed.
    std::vector<Point2> points{pa};
    for (int i = 0; i < 8; ++i)
        follow(c, a + (b - a) * i / 8, a + (b - a) * (i + 1) / 8, tolerance, 0, points);
    // A curve seen edge-on (a circle side-on) is straight on the paper: one line,
    // if it runs one way along it.
    const double dx = pb.x - pa.x, dy = pb.y - pa.y, chord = std::hypot(dx, dy);
    if (chord >= kSame) {
        bool straight = true;
        double along = 0;
        for (const auto& p : points) {
            const double t = ((p.x - pa.x) * dx + (p.y - pa.y) * dy) / chord;
            if (std::abs(dx * (p.y - pa.y) - dy * (p.x - pa.x)) / chord > kSame || t < along - kSame) {
                straight = false;
                break;
            }
            along = std::max(along, t);
        }
        if (straight) return Line2{pa, pb};
    }
    return Polyline2{std::move(points)};
}

// ---- Tidying: hidden lines under visible ones, and pieces of one edge joined ----

// A line or circle that pieces lie along.
struct Carrier {
    bool circle = false;
    Point2 point{};  // a line's point nearest the paper's 0, 0, or a circle's center
    Point2 dir{};    // a line's direction (x > 0, or x = 0 and y > 0)
    double radius = 0;
};

// A stretch along a carrier: from t0 to t1 along a line (mm), or counterclockwise
// from angle t0 to t1 around a circle (radians, 0 <= t0 < t1 <= 2 pi).
using Stretch = std::pair<double, double>;

struct Piece {
    Curve2 curve;
    LineKind kind = LineKind::Sharp;
    int edge = -1;
    int shape = 0;
};

class Tidier {
public:
    // Adds the pieces of one sort (visible, then hidden), leaving out every part
    // of them along a stretch already added, and gives them back with the pieces
    // of one edge along one carrier joined.
    std::vector<ViewLine> add(const std::vector<Piece>& pieces) {
        struct Group {
            std::size_t carrier;
            LineKind kind;
            int edge;
            int shape;
            std::vector<Stretch> stretches;
        };
        std::vector<Group> groups;
        std::vector<ViewLine> out;
        std::vector<std::pair<bool, std::size_t>> order;  // each output: a group, or a polyline
        std::vector<std::optional<ViewLine>> polylines;   // nothing once joined onto another
        for (const auto& p : pieces) {
            const auto found = carrierOf(p.curve);
            if (!found) {
                order.push_back({false, polylines.size()});
                polylines.push_back(ViewLine{p.curve, p.kind, p.edge, p.shape});
                continue;
            }
            const auto& [index, stretches] = *found;
            const double scale = carriers_[index].circle ? carriers_[index].radius : 1.0;
            std::vector<Stretch> left;
            for (const auto& s : stretches)
                for (const auto& l : without(s, covered_[index], scale)) left.push_back(l);
            for (const auto& s : stretches) covered_[index].push_back(s);
            if (left.empty()) continue;
            auto g = std::find_if(groups.begin(), groups.end(), [&](const Group& x) {
                return x.carrier == index && x.kind == p.kind && x.edge == p.edge && x.shape == p.shape;
            });
            if (g == groups.end()) {
                groups.push_back({index, p.kind, p.edge, p.shape, {}});
                order.push_back({true, groups.size() - 1});
                g = groups.end() - 1;
            }
            g->stretches.insert(g->stretches.end(), left.begin(), left.end());
        }
        joinPolylines(polylines);
        for (const auto& [group, i] : order) {
            if (!group) {
                if (polylines[i]) out.push_back(*polylines[i]);
                continue;
            }
            const auto& g = groups[i];
            for (const auto& curve : curvesOf(carriers_[g.carrier], joined(g.stretches)))
                out.push_back({curve, g.kind, g.edge, g.shape});
        }
        return out;
    }

private:
    std::vector<Carrier> carriers_;
    std::vector<std::vector<Stretch>> covered_;

    // Joins polylines of one edge (and kind) that meet end to end, onto the first
    // of them, so a circle seen at an angle is one curve, not the pieces HLR cut it into.
    static void joinPolylines(std::vector<std::optional<ViewLine>>& lines) {
        for (bool joinedAny = true; joinedAny;) {
            joinedAny = false;
            for (std::size_t i = 0; i < lines.size(); ++i) {
                for (std::size_t j = i + 1; lines[i] && j < lines.size(); ++j) {
                    if (!lines[j] || lines[j]->edge != lines[i]->edge || lines[j]->shape != lines[i]->shape ||
                        lines[j]->kind != lines[i]->kind)
                        continue;
                    auto& a = std::get<Polyline2>(lines[i]->curve).points;
                    auto b = std::get<Polyline2>(lines[j]->curve).points;
                    if (gap(a.front(), a.back()) < kSame) continue;  // already closed
                    if (gap(a.back(), b.back()) < kSame || gap(a.front(), b.front()) < kSame)
                        std::reverse(b.begin(), b.end());
                    if (gap(a.back(), b.front()) < kSame) {
                        a.insert(a.end(), b.begin() + 1, b.end());
                    } else if (gap(b.back(), a.front()) < kSame) {
                        b.insert(b.end(), a.begin() + 1, a.end());
                        a = std::move(b);
                    } else {
                        continue;
                    }
                    lines[j].reset();
                    joinedAny = true;
                }
            }
        }
    }

    // The carrier a line, arc or circle lies along, and its stretch (or two, for an
    // arc across angle 0); nothing for a polyline.
    std::optional<std::pair<std::size_t, std::vector<Stretch>>> carrierOf(const Curve2& curve) {
        Carrier c;
        const Line2* line = std::get_if<Line2>(&curve);
        if (line) {
            double dx = line->end.x - line->start.x, dy = line->end.y - line->start.y;
            const double len = std::hypot(dx, dy);
            dx /= len;
            dy /= len;
            if (dx < -1e-12 || (std::abs(dx) <= 1e-12 && dy < 0)) dx = -dx, dy = -dy;
            c.dir = {dx, dy};
            const double t = line->start.x * dx + line->start.y * dy;
            c.point = {line->start.x - t * dx, line->start.y - t * dy};  // nearest 0, 0
        } else if (const auto* a = std::get_if<Arc2>(&curve)) {
            c.circle = true;
            c.point = a->center;
            c.radius = a->radius;
        } else if (const auto* ci = std::get_if<Circle2>(&curve)) {
            c.circle = true;
            c.point = ci->center;
            c.radius = ci->radius;
        } else {
            return std::nullopt;
        }
        std::size_t index = carriers_.size();
        for (std::size_t i = 0; i < carriers_.size(); ++i) {
            const auto& o = carriers_[i];
            if (o.circle != c.circle || gap(o.point, c.point) > kSame) continue;
            if (c.circle ? std::abs(o.radius - c.radius) <= kSame
                         : std::abs(o.dir.x * c.dir.y - o.dir.y * c.dir.x) <= 1e-9) {
                index = i;
                break;
            }
        }
        if (index == carriers_.size()) {
            carriers_.push_back(c);
            covered_.emplace_back();
        }
        // The stretch, measured along the carrier found (its direction may differ by a hair).
        const auto& on = carriers_[index];
        std::vector<Stretch> stretches;
        if (line) {
            const auto along = [&](const Point2& p) {
                return (p.x - on.point.x) * on.dir.x + (p.y - on.point.y) * on.dir.y;
            };
            const double t0 = along(line->start), t1 = along(line->end);
            stretches.push_back({std::min(t0, t1), std::max(t0, t1)});
        } else if (const auto* a = std::get_if<Arc2>(&curve)) {
            const double s = turned(a->startAngle), e = s + (a->endAngle - a->startAngle);
            if (e <= kTurn) {
                stretches.push_back({s, e});
            } else {
                stretches.push_back({s, kTurn});
                stretches.push_back({0, e - kTurn});
            }
        } else {
            stretches.push_back({0, kTurn});
        }
        return std::pair{index, stretches};
    }

    // Stretch s, less the parts in `covered`; pieces shorter than kSame dropped.
    // `scale` turns a stretch into mm: a circle's radius, or 1 along a line.
    static std::vector<Stretch> without(const Stretch& s, const std::vector<Stretch>& covered, double scale) {
        std::vector<Stretch> left{s};
        for (const auto& c : covered) {
            std::vector<Stretch> next;
            for (const auto& l : left) {
                if (c.second <= l.first || c.first >= l.second) {
                    next.push_back(l);
                    continue;
                }
                if (c.first > l.first) next.push_back({l.first, c.first});
                if (c.second < l.second) next.push_back({c.second, l.second});
            }
            left = std::move(next);
        }
        std::erase_if(left, [&](const Stretch& l) { return (l.second - l.first) * scale < kSame; });
        return left;
    }

    // Stretches joined where they touch or overlap, in order.
    static std::vector<Stretch> joined(std::vector<Stretch> s) {
        std::sort(s.begin(), s.end());
        std::vector<Stretch> out;
        for (const auto& x : s) {
            if (!out.empty() && x.first <= out.back().second + kSame)
                out.back().second = std::max(out.back().second, x.second);
            else
                out.push_back(x);
        }
        return out;
    }

    // The lines, arcs or circle for joined stretches along a carrier.
    static std::vector<Curve2> curvesOf(const Carrier& c, std::vector<Stretch> s) {
        std::vector<Curve2> out;
        if (!c.circle) {
            for (const auto& [t0, t1] : s)
                out.push_back(Line2{{tidy(c.point.x + t0 * c.dir.x), tidy(c.point.y + t0 * c.dir.y)},
                                    {tidy(c.point.x + t1 * c.dir.x), tidy(c.point.y + t1 * c.dir.y)}});
            return out;
        }
        if (s.size() == 1 && s[0].first <= kSame && s[0].second >= kTurn - kSame)
            return {Circle2{c.point, c.radius}};
        // An arc across angle 0 is two stretches, one from 0 and one to 2 pi: one arc again.
        if (s.size() >= 2 && s.front().first <= kSame && s.back().second >= kTurn - kSame) {
            s.back().second = kTurn + s.front().second;
            s.erase(s.begin());
        }
        for (const auto& [a0, a1] : s) out.push_back(Arc2{c.point, c.radius, tidy(a0), tidy(a1)});
        return out;
    }
};

// ---- Which model edge a piece came from ---------------------------------------

// The model's edges, found by the edge itself or (for an edge HLR split in two)
// by the curve it lies along and where on that curve.
class EdgeFinder {
public:
    explicit EdgeFinder(const TopoDS_Shape& shape) {
        TopExp::MapShapes(shape, TopAbs_EDGE, map_);
        for (int i = 1; i <= map_.Extent(); ++i) {
            const TopoDS_Edge& e = TopoDS::Edge(map_(i));
            TopLoc_Location loc;
            double first = 0, last = 0;
            const Handle(Geom_Curve) curve = BRep_Tool::Curve(e, loc, first, last);
            if (!curve.IsNull())
                curves_.push_back({curve.get(), loc, std::min(first, last), std::max(first, last), i - 1});
        }
    }

    // The edge's number in IKernel::elements(), or -1.
    int find(const TopoDS_Shape& shape) const {
        if (shape.ShapeType() != TopAbs_EDGE) return -1;
        if (const int i = map_.FindIndex(shape); i > 0) return i - 1;
        TopLoc_Location loc;
        double first = 0, last = 0;
        const Handle(Geom_Curve) curve = BRep_Tool::Curve(TopoDS::Edge(shape), loc, first, last);
        if (curve.IsNull()) return -1;
        const double lo = std::min(first, last), hi = std::max(first, last);
        for (const auto& c : curves_)
            if (c.curve == curve.get() && c.loc.IsEqual(loc) && lo >= c.first - 1e-9 && hi <= c.last + 1e-9)
                return c.index;
        return -1;
    }

private:
    struct Curve {
        const Geom_Curve* curve;
        TopLoc_Location loc;
        double first, last;
        int index;
    };
    TopTools_IndexedMapOfShape map_;
    std::vector<Curve> curves_;
};

// Whether an edge where two faces meet smoothly (or a face meets itself, along a
// cylinder's seam) lies where the face is seen side-on: then it's part of the
// outline, and drawn.
bool sideOn(const TopoDS_Edge& edge, const TopTools_IndexedDataMapOfShapeListOfShape& faces,
            const gp_Dir& look) {
    const int i = faces.FindIndex(edge);
    if (i == 0 || faces(i).IsEmpty()) return false;
    const TopoDS_Face& face = TopoDS::Face(faces(i).First());
    double first = 0, last = 0;
    const Handle(Geom2d_Curve) onFace = BRep_Tool::CurveOnSurface(edge, face, first, last);
    if (onFace.IsNull()) return false;
    const gp_Pnt2d uv = onFace->Value((first + last) / 2);
    BRepLProp_SLProps props(BRepAdaptor_Surface(face), uv.X(), uv.Y(), 1, 1e-9);
    if (!props.IsNormalDefined()) return false;
    return std::abs(props.Normal().Dot(look)) < kSideOn;
}

}  // namespace

ProjectedView project(const std::vector<TopoDS_Shape>& shapes, const ViewDirection& view,
                      const ProjectOptions& options) {
    ProjectedView out;
    const double lookLength = length(view.look);
    if (lookLength < 1e-12) {
        out.issues.push_back(
            error("project.direction", "A view must look some way. Give it a direction that isn't 0, 0, 0."));
        return out;
    }
    const Vec3 look = scaled(view.look, 1 / lookLength);
    const Vec3 up = minus(view.up, scaled(look, dot(view.up, look)));  // its part square to look
    if (length(up) < 1e-9 * std::max(1.0, length(view.up))) {
        out.issues.push_back(
            error("project.direction",
                  "A view's up can't point the same way it looks. Pick an up square to the view, "
                  "like z for a front view."));
        return out;
    }
    if (!(options.tolerance > 0)) {
        out.issues.push_back(
            error("project.tolerance", "How closely to follow curves must be more than 0 mm."));
        return out;
    }

    try {
        // The paper: y along up, x to its right, the model's 0, 0, 0 at 0, 0. OCCT's
        // projector looks down its main direction, so that points back at the viewer.
        const gp_Dir toViewer(-look.x, -look.y, -look.z);
        const gp_Dir upDir(up.x, up.y, up.z);
        const gp_Dir right = upDir.Crossed(toViewer);
        Handle(HLRBRep_Algo) algo = new HLRBRep_Algo();
        for (const auto& shape : shapes) algo->Add(shape);
        algo->Projector(HLRAlgo_Projector(gp_Ax2(gp_Pnt(0, 0, 0), toViewer, right)));
        algo->Update();
        algo->Hide();
        const Handle(HLRBRep_Data) data = algo->DataStructure();
        if (data.IsNull()) return out;  // nothing to see
        data->Projector().Scaled(Standard_True);

        // Edges HLR added along the faces' outlines (a cylinder's sides): inside a face.
        std::vector<bool> added(static_cast<std::size_t>(data->NbEdges()) + 1, false);
        for (int f = 1; f <= data->NbFaces(); ++f) {
            HLRBRep_FaceIterator it;
            for (it.InitEdge(data->FDataArray().ChangeValue(f)); it.MoreEdge(); it.NextEdge())
                if (it.Internal() && !it.IsoLine()) added[static_cast<std::size_t>(it.Edge())] = true;
        }
        // Which faces each edge HLR worked with borders, for the smooth ones.
        TopTools_IndexedDataMapOfShapeListOfShape faces;
        {
            TopoDS_Compound all;
            BRep_Builder builder;
            builder.MakeCompound(all);
            for (int f = 1; f <= data->FaceMap().Extent(); ++f) builder.Add(all, data->FaceMap()(f));
            TopExp::MapShapesAndAncestors(all, TopAbs_EDGE, TopAbs_FACE, faces);
        }
        // Which shape each edge HLR worked with is on, and each shape's edges.
        std::vector<int> owner(static_cast<std::size_t>(data->NbEdges()) + 1, 0);
        for (int i = 1; i <= algo->NbShapes(); ++i) {
            int v1 = 0, v2 = 0, e1 = 0, e2 = 0, f1 = 0, f2 = 0;
            algo->ShapeBounds(i).Bounds(v1, v2, e1, e2, f1, f2);
            for (int ie = std::max(e1, 1); ie <= std::min(e2, data->NbEdges()); ++ie)
                owner[static_cast<std::size_t>(ie)] = i - 1;
        }
        std::vector<EdgeFinder> models;
        models.reserve(shapes.size());
        for (const auto& shape : shapes) models.emplace_back(shape);

        std::vector<Piece> visible, hidden;
        for (int ie = 1; ie <= data->NbEdges(); ++ie) {
            HLRBRep_EdgeData& ed = data->EDataArray().ChangeValue(ie);
            if (!ed.Selected()) continue;
            const TopoDS_Shape& edge = data->EdgeMap().FindKey(ie);
            LineKind kind = LineKind::Sharp;
            int index = -1;
            const int on = owner[static_cast<std::size_t>(ie)];
            const EdgeFinder& model = models[static_cast<std::size_t>(on)];
            if (added[static_cast<std::size_t>(ie)]) {
                kind = LineKind::Outline;
            } else if (ed.Rg1Line() || ed.RgNLine()) {
                if (sideOn(TopoDS::Edge(edge), faces, toViewer)) {
                    kind = LineKind::Outline;
                } else if (options.smooth && !ed.RgNLine()) {
                    kind = LineKind::Smooth;
                    index = model.find(edge);
                } else {
                    continue;  // a seam, or a smooth edge left out
                }
            } else {
                index = model.find(edge);
            }

            const HLRBRep_Curve& curve = ed.Geometry();
            HLRAlgo_EdgeIterator it;
            double a = 0, b = 0;
            Standard_ShortReal ta = 0, tb = 0;
            for (it.InitVisible(ed.Status()); it.MoreVisible(); it.NextVisible()) {
                it.Visible(a, ta, b, tb);
                if (auto c = piece(curve, a, b, options.tolerance))
                    visible.push_back({std::move(*c), kind, index, on});
            }
            if (!options.hidden) continue;
            for (it.InitHidden(ed.Status()); it.MoreHidden(); it.NextHidden()) {
                it.Hidden(a, ta, b, tb);
                if (auto c = piece(curve, a, b, options.tolerance))
                    hidden.push_back({std::move(*c), kind, index, on});
            }
        }
        data->Projector().Scaled(Standard_False);

        Tidier tidier;
        out.visible = tidier.add(visible);
        out.hidden = tidier.add(hidden);
    } catch (const Standard_Failure& e) {
        const char* msg = e.GetMessageString();
        out = {};
        out.issues.push_back(
            error("project.failed",
                  "This view couldn't be worked out. Try another direction, or check the model "
                  "for problems.",
                  std::string(e.DynamicType()->Name()) + (msg && *msg ? std::string(": ") + msg : "")));
    }
    return out;
}

}  // namespace sb::kernel::occt
