#include "sb/kernel_occt/OcctKernel.h"
#include "sb/kernel/MeshTools.h"
#include "sb/kernel_occt/OcctShape.h"

#include "Project.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Check.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeShape.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_NurbsConvert.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepFilletAPI_MakeChamfer.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRepGProp.hxx>
#include <BRepGProp_Face.hxx>
#include <BRepLib.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepOffsetAPI_DraftAngle.hxx>
#include <BRepOffsetAPI_MakePipe.hxx>
#include <BRepOffsetAPI_MakePipeShell.hxx>
#include <BRepOffsetAPI_MakeThickSolid.hxx>
#include <BRepOffsetAPI_ThruSections.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <BRep_TEdge.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <GProp_GProps.hxx>
#include <Geom2d_Curve.hxx>
#include <Geom2d_Line.hxx>
#include <GeomFill_Trihedron.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Geom_BSplineSurface.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <Geom_Plane.hxx>
#include <Interface_Static.hxx>
#include <Message.hxx>
#include <Message_Messenger.hxx>
#include <Message_PrinterOStream.hxx>
#include <Poly_Triangulation.hxx>
#include <Precision.hxx>
#include <Quantity_Color.hxx>
#include <STEPCAFControl_Writer.hxx>
#include <STEPControl_Reader.hxx>
#include <STEPControl_Writer.hxx>
#include <ShapeBuild_ReShape.hxx>
#include <ShapeFix_Shape.hxx>
#include <ShapeFix_Solid.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <Standard_Failure.hxx>
#include <StlAPI_Writer.hxx>
#include <TColStd_Array1OfInteger.hxx>
#include <TColStd_Array1OfReal.hxx>
#include <TColgp_Array1OfPnt.hxx>
#include <TDF_Label.hxx>
#include <TDataStd_Name.hxx>
#include <TDocStd_Document.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Iterator.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Solid.hxx>
#include <TopoDS_Vertex.hxx>
#include <TopoDS_Wire.hxx>
#include <XCAFApp_Application.hxx>
#include <XCAFDoc_ColorTool.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>
#include <gp_Ax1.hxx>
#include <gp_Ax2.hxx>
#include <gp_Ax3.hxx>
#include <gp_Circ.hxx>
#include <gp_Cone.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Lin.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <gp_Sphere.hxx>
#include <gp_Torus.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <mutex>
#include <numbers>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <variant>

namespace sb::kernel {

namespace {

// Runs a Boolean without writing into its inputs: by default OCCT may raise their
// tolerances to make them meet, but the inputs are other steps' shapes, which
// another thread may be reading (a background rebuild, or the window's).
template <class Op>
void buildApart(Op& alg, const TopoDS_Shape& a, const TopoDS_Shape& b) {
    TopTools_ListOfShape arguments, tools;
    arguments.Append(a);
    tools.Append(b);
    alg.SetArguments(arguments);
    alg.SetTools(tools);
    alg.SetNonDestructive(Standard_True);
    alg.Build();
}

// A copy of a shape to work on in place: its own faces and edges, in the same
// order, sharing the curves and surfaces. Meshing writes triangles into the faces
// it meshes, and some OCCT tools raise tolerances, but the shape's own faces may
// be read by another thread (see buildApart()).
TopoDS_Shape ownCopy(const TopoDS_Shape& s) {
    return BRepBuilderAPI_Copy(s, Standard_False, Standard_False).Shape();
}

// OCCT's private shape representation behind a ShapeHandle.
struct OcctShape final : ShapeImpl {
    explicit OcctShape(TopoDS_Shape s) : shape(std::move(s)) {}
    TopoDS_Shape shape;
};

ShapeHandle wrap(const TopoDS_Shape& s) {
    return ShapeHandle(std::make_shared<const OcctShape>(s));
}

const TopoDS_Shape* unwrap(const ShapeHandle& h) {
    const auto* impl = h.as<OcctShape>();
    return impl ? &impl->shape : nullptr;
}

Diagnostic error(std::string code, std::string message, std::string detail = {}) {
    return Diagnostic{std::move(code), Severity::Error, std::move(message), std::move(detail)};
}

// A shape's volume (mm^3).
double volumeOf(const TopoDS_Shape& shape) {
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    return props.Mass();
}

OpResult failed(std::string code, std::string message, std::string detail = {}) {
    OpResult r;
    r.issues.push_back(error(std::move(code), std::move(message), std::move(detail)));
    return r;
}

std::string describe(const Standard_Failure& e) {
    const char* msg = e.GetMessageString();
    return std::string(e.DynamicType()->Name()) + (msg && *msg ? std::string(": ") + msg : "");
}

std::string utf8(const std::filesystem::path& p) {
    auto s = p.u8string();
    return std::string(s.begin(), s.end());
}

// A face whose area and volume OCCT's quick integration gets exactly: flat or
// round, bounded by straight lines and circles. (A flat face bounded by a spline
// is measured off by 1e-4 that way.)
bool plainFace(const TopoDS_Face& face) {
    const auto type = BRepAdaptor_Surface(face, Standard_False).GetType();
    if (!(type == GeomAbs_Plane || type == GeomAbs_Cylinder || type == GeomAbs_Cone ||
          type == GeomAbs_Sphere || type == GeomAbs_Torus))
        return false;
    for (TopExp_Explorer ex(face, TopAbs_EDGE); ex.More(); ex.Next()) {
        const auto curve = BRepAdaptor_Curve(TopoDS::Edge(ex.Current())).GetType();
        if (curve != GeomAbs_Line && curve != GeomAbs_Circle) return false;
    }
    return true;
}

// OCCT prints progress and statistics (for example from the STEP writer) to the
// console by default. SketchBillet reports problems through Diagnostics instead, so the
// default console printers are removed once per process.
void silenceOcctConsole() {
    static std::once_flag once;
    std::call_once(
        once, [] { Message::DefaultMessenger()->RemovePrinters(STANDARD_TYPE(Message_PrinterOStream)); });
}

// Turns a flat outline (in a plane's x and y) into an OCCT wire. Neighboring
// edges share one vertex, put halfway between their ends, so ends a hair apart
// (as a solver leaves them) still join; the vertex's tolerance covers the gap.
class WireMaker {
public:
    WireMaker(const Plane& plane, const gp_Ax3& axes) : plane_(plane), axes_(axes) {}

    // The wire, or why it can't be made (a plain sentence).
    // Each edge made is added to `made`, in the loop's order (one per Edge2).
    // An open one (a sweep's path) doesn't join its last edge back to its first.
    std::optional<TopoDS_Wire> make(const Loop2& loop, std::string& why, std::vector<TopoDS_Edge>& made,
                                    bool closed = true) const {
        if (loop.empty()) {
            why = "An outline has no lines, arcs or circles in it.";
            return std::nullopt;
        }
        // One closed spline on its own is a closed loop already, like a circle.
        if (const auto* s = std::get_if<Spline2>(&loop[0].curve); loop.size() == 1 && s && s->closed) {
            const auto curve = spline(*s, why);
            if (!curve) return std::nullopt;
            TopoDS_Edge e = BRepBuilderAPI_MakeEdge(curve).Edge();
            if (loop[0].reversed) e.Reverse();
            made.push_back(e);
            return BRepBuilderAPI_MakeWire(e).Wire();
        }
        // One circle on its own is a closed loop already.
        if (loop.size() == 1 && std::holds_alternative<Circle2>(loop[0].curve)) {
            const auto& c = std::get<Circle2>(loop[0].curve);
            if (!(c.radius > kSmall)) {
                why = "A circle in the outline has no size.";
                return std::nullopt;
            }
            TopoDS_Edge e = BRepBuilderAPI_MakeEdge(circle(c.center, c.radius)).Edge();
            if (loop[0].reversed) e.Reverse();
            made.push_back(e);
            return BRepBuilderAPI_MakeWire(e).Wire();
        }
        // Where each edge starts and ends along the loop, and the shared vertices.
        const std::size_t n = loop.size();
        std::vector<gp_Pnt> from(n), to(n);
        for (std::size_t i = 0; i < n; ++i) {
            const auto ends = endsOf(loop[i], why);
            if (!ends) return std::nullopt;
            from[i] = ends->first;
            to[i] = ends->second;
        }
        // joints[i]: where edge i starts (and edge i-1 ends); an open wire has one more, its end.
        std::vector<TopoDS_Vertex> joints(closed ? n : n + 1);
        for (std::size_t i = 0; i < n; ++i) {
            if (!closed && i == 0) {
                joints[0] = BRepBuilderAPI_MakeVertex(from[0]).Vertex();
                continue;
            }
            const gp_Pnt& a = to[(i + n - 1) % n];
            const gp_Pnt& b = from[i];
            const double gap = a.Distance(b);
            if (gap > kJoin) {
                why = std::string(closed ? "The outline isn't closed: two" : "Two") + " of its pieces end " +
                      std::to_string(gap) + " mm apart. Join their ends in the sketch.";
                return std::nullopt;
            }
            joints[i] = BRepBuilderAPI_MakeVertex(gp_Pnt((a.XYZ() + b.XYZ()) / 2)).Vertex();
            if (gap > Precision::Confusion()) BRep_Builder().UpdateVertex(joints[i], gap);
        }
        if (!closed) joints[n] = BRepBuilderAPI_MakeVertex(to[n - 1]).Vertex();
        BRepBuilderAPI_MakeWire wire;
        for (std::size_t i = 0; i < n; ++i) {
            const TopoDS_Vertex& v0 = joints[i];
            const TopoDS_Vertex& v1 = joints[closed ? (i + 1) % n : i + 1];
            const Edge2& e = loop[i];
            // The edge is made the way its curve goes, then flipped if the loop runs backwards.
            const TopoDS_Vertex& first = e.reversed ? v1 : v0;
            const TopoDS_Vertex& last = e.reversed ? v0 : v1;
            TopoDS_Edge edge;
            if (std::holds_alternative<Line2>(e.curve)) {
                BRepBuilderAPI_MakeEdge mk(first, last);
                if (!mk.IsDone()) {
                    why = "A line in the outline has no length.";
                    return std::nullopt;
                }
                edge = mk.Edge();
            } else if (const auto* a = std::get_if<Arc2>(&e.curve)) {
                BRepBuilderAPI_MakeEdge mk(circle(a->center, a->radius), first, last);
                if (!mk.IsDone()) {
                    why = "An arc in the outline couldn't be made.";
                    return std::nullopt;
                }
                edge = mk.Edge();
            } else if (const auto* s = std::get_if<Spline2>(&e.curve)) {
                const auto curve = spline(*s, why);
                if (!curve) return std::nullopt;
                BRepBuilderAPI_MakeEdge mk(curve, first, last);
                if (!mk.IsDone()) {
                    why = "A spline in the outline couldn't be made.";
                    return std::nullopt;
                }
                edge = mk.Edge();
            } else {
                why = "A circle can only be an outline on its own.";
                return std::nullopt;
            }
            if (e.reversed) edge.Reverse();
            wire.Add(edge);
            if (!wire.IsDone()) {
                why = "The pieces of the outline don't join end to end.";
                return std::nullopt;
            }
            made.push_back(wire.Edge());  // as the wire keeps it
        }
        if (closed && !wire.Wire().Closed()) {
            why = "The outline isn't closed.";
            return std::nullopt;
        }
        return wire.Wire();
    }

    gp_Pnt at(Point2 p) const {
        const auto& o = plane_.origin;
        const auto& x = plane_.xAxis;
        const auto& y = plane_.yAxis;
        return {o.x + x.x * p.x + y.x * p.y, o.y + x.y * p.x + y.y * p.y, o.z + x.z * p.x + y.z * p.y};
    }

private:
    static constexpr double kSmall = 1e-9;  // a size smaller than this is no size (mm)
    static constexpr double kJoin = 1e-5;   // ends closer than this join (mm)

    gp_Circ circle(Point2 center, double radius) const {
        // Its angle 0 is the plane's x direction, and it goes counterclockwise seen
        // from the plane's normal, like an Arc2.
        return gp_Circ(gp_Ax2(at(center), axes_.Direction(), axes_.XDirection()), radius);
    }

    // A spline as an OCCT B-spline curve in the plane, with the knots Spline2
    // describes: clamped (end knots repeated degree + 1 times) for an open one,
    // periodic for a closed one. Null, with why, if it can't be one.
    Handle(Geom_BSplineCurve) spline(const Spline2& s, std::string& why) const {
        const int n = static_cast<int>(s.poles.size());
        const int p = s.degree;
        if (p < 1 || p > 5 || n < p + 1) {
            why =
                "A spline in the outline needs a degree of 1 to 5 and at least one more control point than "
                "its degree.";
            return {};
        }
        if (!s.weights.empty() &&
            (static_cast<int>(s.weights.size()) != n ||
             std::any_of(s.weights.begin(), s.weights.end(), [](double w) { return !(w > 0); }))) {
            why = "A spline in the outline needs one weight more than 0 for each control point.";
            return {};
        }
        TColgp_Array1OfPnt poles(1, n);
        TColStd_Array1OfReal weights(1, n);
        for (int i = 0; i < n; ++i) {
            poles.SetValue(i + 1, at(s.poles[static_cast<std::size_t>(i)]));
            weights.SetValue(i + 1, s.weights.empty() ? 1.0 : s.weights[static_cast<std::size_t>(i)]);
        }
        const int count = s.closed ? n + 1 : n - p + 1;  // distinct knots: 0, 1, ...
        TColStd_Array1OfReal knots(1, count);
        TColStd_Array1OfInteger mults(1, count);
        for (int i = 1; i <= count; ++i) {
            knots.SetValue(i, i - 1);
            mults.SetValue(i, !s.closed && (i == 1 || i == count) ? p + 1 : 1);
        }
        try {
            return new Geom_BSplineCurve(poles, weights, knots, mults, p, s.closed);
        } catch (const Standard_Failure& e) {
            why = "A spline in the outline couldn't be made (" + describe(e) + ").";
            return {};
        }
    }

    // Where an edge starts and ends, walking the loop's way.
    std::optional<std::pair<gp_Pnt, gp_Pnt>> endsOf(const Edge2& e, std::string& why) const {
        gp_Pnt s, t;
        if (const auto* l = std::get_if<Line2>(&e.curve)) {
            s = at(l->start);
            t = at(l->end);
            if (s.Distance(t) <= kSmall) {
                why = "A line in the outline has no length.";
                return std::nullopt;
            }
        } else if (const auto* a = std::get_if<Arc2>(&e.curve)) {
            if (!(a->radius > kSmall) || !(a->endAngle > a->startAngle)) {
                why = "An arc in the outline has no size.";
                return std::nullopt;
            }
            s = at({a->center.x + a->radius * std::cos(a->startAngle),
                    a->center.y + a->radius * std::sin(a->startAngle)});
            t = at({a->center.x + a->radius * std::cos(a->endAngle),
                    a->center.y + a->radius * std::sin(a->endAngle)});
        } else if (const auto* sp = std::get_if<Spline2>(&e.curve); sp && !sp->closed) {
            if (sp->poles.size() < 2) {
                why = "A spline in the outline has too few control points.";
                return std::nullopt;
            }
            // A clamped spline starts at its first pole and ends at its last.
            s = at(sp->poles.front());
            t = at(sp->poles.back());
            if (s.Distance(t) <= kSmall) {
                why = "A spline that ends where it starts must be a closed spline on its own.";
                return std::nullopt;
            }
        } else if (std::holds_alternative<Spline2>(e.curve)) {
            why = "A closed spline can only be an outline on its own.";
            return std::nullopt;
        } else {
            why = "A circle can only be an outline on its own.";
            return std::nullopt;
        }
        if (e.reversed) std::swap(s, t);
        return std::pair{s, t};
    }

    Plane plane_;
    gp_Ax3 axes_;
};

// A copy of a face as a B-spline surface, each knot span cut into 8 (the same
// shape), so OCCT's surface integration measures it accurately (see massProps()).
TopoDS_Shape finelySplit(const TopoDS_Face& face) {
    TopoDS_Shape copy = BRepBuilderAPI_NurbsConvert(face).Shape();
    BRep_Builder b;
    for (TopExp_Explorer x(copy, TopAbs_FACE); x.More(); x.Next()) {
        // Forward, so a seam's two curves are read and written the same way round
        // (OCCT swaps them for a reversed face).
        TopoDS_Face f = TopoDS::Face(x.Current().Oriented(TopAbs_FORWARD));
        TopLoc_Location loc;
        Handle(Geom_BSplineSurface) g = Handle(Geom_BSplineSurface)::DownCast(BRep_Tool::Surface(f, loc));
        if (g.IsNull()) continue;
        g = Handle(Geom_BSplineSurface)::DownCast(g->Copy());
        constexpr int kPieces = 8;
        for (const bool u : {true, false}) {
            std::vector<double> at;
            const int n = u ? g->NbUKnots() : g->NbVKnots();
            for (int k = 1; k < n; ++k) {
                const double a = u ? g->UKnot(k) : g->VKnot(k), c = u ? g->UKnot(k + 1) : g->VKnot(k + 1);
                for (int j = 1; j < kPieces; ++j) at.push_back(a + (c - a) * j / kPieces);
            }
            for (double t : at) {
                if (u)
                    g->InsertUKnot(t, 1, Precision::PConfusion());
                else
                    g->InsertVKnot(t, 1, Precision::PConfusion());
            }
        }
        // The edges' curves on the face stay right (nothing moved), but they're
        // stored per surface, so they're given again for the new one.
        struct OnFace {
            TopoDS_Edge edge;
            Handle(Geom2d_Curve) curve, other;  // `other` for a seam (an edge on the face twice)
            double first, last;
        };
        std::vector<OnFace> curves;
        TopTools_IndexedMapOfShape edges;  // each edge once, though a seam is on the face twice
        TopExp::MapShapes(f, TopAbs_EDGE, edges);
        for (int k = 1; k <= edges.Extent(); ++k) {
            // Forward, then reversed for a seam's second curve, as UpdateEdge() takes them.
            const TopoDS_Edge e = TopoDS::Edge(edges(k).Oriented(TopAbs_FORWARD));
            OnFace o{e, {}, {}, 0, 0};
            o.curve = BRep_Tool::CurveOnSurface(e, f, o.first, o.last);
            if (BRep_Tool::IsClosed(e, f)) {
                double a = 0, c = 0;
                o.other = BRep_Tool::CurveOnSurface(TopoDS::Edge(e.Reversed()), f, a, c);
            }
            curves.push_back(o);
        }
        b.UpdateFace(f, g, loc, BRep_Tool::Tolerance(f));
        for (const auto& o : curves) {
            if (o.curve.IsNull()) continue;
            if (o.other.IsNull())
                b.UpdateEdge(o.edge, o.curve, f, BRep_Tool::Tolerance(o.edge));
            else
                b.UpdateEdge(o.edge, o.curve, o.other, f, BRep_Tool::Tolerance(o.edge));
            b.Range(o.edge, f, o.first, o.last);
        }
    }
    return copy;
}

// ---------------------------------------------------------------------------
// Faces, edges and vertices
// ---------------------------------------------------------------------------

// A shape's faces, edges and vertices, numbered as Elements numbers them (OCCT
// counts from 1, Elements from 0).
struct Maps {
    TopTools_IndexedMapOfShape faces, edges, vertices;

    explicit Maps(const TopoDS_Shape& s) {
        TopExp::MapShapes(s, TopAbs_FACE, faces);
        TopExp::MapShapes(s, TopAbs_EDGE, edges);
        TopExp::MapShapes(s, TopAbs_VERTEX, vertices);
    }

    const TopTools_IndexedMapOfShape& of(TopAbs_ShapeEnum type) const {
        return type == TopAbs_FACE ? faces : type == TopAbs_EDGE ? edges : vertices;
    }
};

Vec3 vec(const gp_Dir& d) {
    return {d.X(), d.Y(), d.Z()};
}

Point3 point(const gp_Pnt& p) {
    return {p.X(), p.Y(), p.Z()};
}

ElementInfo faceInfo(const TopoDS_Face& face) {
    ElementInfo info;
    GProp_GProps props;
    BRepGProp::SurfaceProperties(face, props);
    info.size = props.Mass();
    info.center = point(props.CentreOfMass());
    const BRepAdaptor_Surface surface(face, Standard_False);
    switch (surface.GetType()) {
        case GeomAbs_Plane: {
            info.geom = GeomKind::Plane;
            const gp_Pln plane = surface.Plane();
            gp_Dir n = plane.Axis().Direction();
            // A left-handed plane (a revolve makes some) faces the other way from its axis.
            if (!plane.Position().Direct()) n.Reverse();
            if (face.Orientation() == TopAbs_REVERSED) n.Reverse();  // outward
            info.direction = vec(n);
            break;
        }
        case GeomAbs_Cylinder:
            info.geom = GeomKind::Cylinder;
            info.direction = vec(surface.Cylinder().Axis().Direction());
            info.radius = surface.Cylinder().Radius();
            break;
        case GeomAbs_Cone:
            info.geom = GeomKind::Cone;
            info.direction = vec(surface.Cone().Axis().Direction());
            break;
        case GeomAbs_Sphere:
            info.geom = GeomKind::Sphere;
            info.radius = surface.Sphere().Radius();
            break;
        case GeomAbs_Torus:
            info.geom = GeomKind::Torus;
            info.direction = vec(surface.Torus().Axis().Direction());
            info.radius = surface.Torus().MinorRadius();  // a rounded edge's radius
            break;
        case GeomAbs_BSplineSurface:
        case GeomAbs_BezierSurface:
            info.geom = GeomKind::Spline;
            break;
        default:
            info.geom = GeomKind::Other;
            break;
    }
    return info;
}

ElementInfo edgeInfo(const TopoDS_Edge& edge) {
    ElementInfo info;
    if (BRep_Tool::Degenerated(edge)) return info;  // a point, like a cone's tip
    GProp_GProps props;
    BRepGProp::LinearProperties(edge, props);
    info.size = props.Mass();
    info.center = point(props.CentreOfMass());
    const BRepAdaptor_Curve curve(edge);
    switch (curve.GetType()) {
        case GeomAbs_Line:
            info.geom = GeomKind::Line;
            info.direction = vec(curve.Line().Direction());
            break;
        case GeomAbs_Circle:
            info.geom = GeomKind::Circle;
            info.direction = vec(curve.Circle().Axis().Direction());
            info.radius = curve.Circle().Radius();
            break;
        case GeomAbs_Ellipse:
            info.geom = GeomKind::Ellipse;
            info.direction = vec(curve.Ellipse().Axis().Direction());
            break;
        case GeomAbs_BSplineCurve:
        case GeomAbs_BezierCurve:
            info.geom = GeomKind::Spline;
            break;
        default:
            info.geom = GeomKind::Other;
            break;
    }
    return info;
}

// Numbers (from 0) of the shapes in `list` that are in `map`, each once, smallest first.
std::vector<int> numbersIn(const TopTools_ListOfShape& list, const TopTools_IndexedMapOfShape& map) {
    std::set<int> out;
    for (const auto& s : list) {
        const int i = map.FindIndex(s);
        if (i > 0) out.insert(i - 1);
    }
    return {out.begin(), out.end()};
}

// Fills in where each face of `result` came from in `input` (input number
// `which`), from an OCCT operation's own record: faces it kept, changed or made
// from an edge or a vertex.
void traceFaces(BRepBuilderAPI_MakeShape& mk, const TopoDS_Shape& input, int which, const Maps& result,
                History& history) {
    history.faces.resize(static_cast<std::size_t>(result.faces.Extent()));
    auto add = [&](const TopoDS_Shape& made, OriginKind kind, int index) {
        if (made.ShapeType() != TopAbs_FACE) return;
        const int at = result.faces.FindIndex(made);
        if (at == 0) return;
        auto& origins = history.faces[static_cast<std::size_t>(at - 1)];
        const Origin o{which, kind, index};
        const bool seen = std::any_of(origins.begin(), origins.end(), [&](const Origin& x) {
            return x.input == o.input && x.kind == o.kind && x.index == o.index;
        });
        if (!seen) origins.push_back(o);
    };
    const Maps in(input);
    for (int i = 1; i <= in.faces.Extent(); ++i) {
        const TopoDS_Shape& f = in.faces(i);
        if (mk.IsDeleted(f)) continue;
        const TopTools_ListOfShape& changed = mk.Modified(f);
        if (changed.IsEmpty()) {
            add(f, OriginKind::Face, i - 1);  // kept as it was
        } else {
            for (const auto& m : changed) add(m, OriginKind::Face, i - 1);
        }
    }
    for (const auto& [type, kind] :
         {std::pair{TopAbs_EDGE, OriginKind::Edge}, std::pair{TopAbs_VERTEX, OriginKind::Vertex}}) {
        const auto& map = in.of(type);
        for (int i = 1; i <= map.Extent(); ++i) {
            for (const auto& g : mk.Generated(map(i))) add(g, kind, i - 1);
        }
    }
}

// A copy of `shape` with each of `edges` (numbers from 0) rounded or beveled.
template <typename Maker>
OpResult blend(const TopoDS_Shape* s, const std::vector<int>& edges, double size, const char* what,
               const std::string& code) {
    const std::string name(what);
    if (!s) return failed(code + ".input", name + " needs a valid body.");
    if (edges.empty())
        return failed(code + ".edges", name + " needs at least one edge. Pick the edges to change.");
    if (!(size > 0)) {
        return failed(code + ".size", name == "Fillet"
                                          ? "A fillet needs a radius greater than 0 mm, like 2."
                                          : "A chamfer needs a distance greater than 0 mm, like 1.");
    }
    try {
        const Maps in(*s);
        Maker mk(*s);
        for (const int e : edges) {
            if (e < 0 || e >= in.edges.Extent()) {
                return failed(code + ".edge",
                              name + " uses an edge that isn't on the body. Pick the edges again.");
            }
            mk.Add(size, TopoDS::Edge(in.edges(e + 1)));
        }
        mk.Build();
        if (!mk.IsDone() || mk.Shape().IsNull()) {
            return failed(code + ".failed",
                          name == "Fillet"
                              ? "The edges couldn't be rounded. The radius may be too big for the faces "
                                "next to them: try a smaller one."
                              : "The edges couldn't be beveled. The distance may be too big for the faces "
                                "next to them: try a smaller one.");
        }
        OpResult out{wrap(mk.Shape()), {}, {}};
        traceFaces(mk, *s, 0, Maps(mk.Shape()), out.history);
        return out;
    } catch (const Standard_Failure& e) {
        return failed(code + ".failed",
                      name == "Fillet" ? "The edges couldn't be rounded. Try a smaller radius."
                                       : "The edges couldn't be beveled. Try a smaller distance.",
                      describe(e));
    }
}

// OCCT numbers each copy in an assembly (its NEXT_ASSEMBLY_USAGE_OCCURRENCE's
// id) from a count kept for the whole program, so the second file written would
// differ from the first. Number them 1, 2, 3, ... in the file instead.
bool numberCopies(const std::filesystem::path& path) {
    std::string text;
    {
        std::ifstream in(path, std::ios::binary);
        if (!in) return false;
        std::ostringstream all;
        all << in.rdbuf();
        text = all.str();
    }
    const std::string tag = "NEXT_ASSEMBLY_USAGE_OCCURRENCE('";
    std::string out;
    out.reserve(text.size());
    std::size_t from = 0;
    int n = 0;
    for (auto at = text.find(tag); at != std::string::npos; at = text.find(tag, from)) {
        const auto start = at + tag.size();
        const auto end = text.find('\'', start);
        if (end == std::string::npos) break;
        out.append(text, from, start - from);
        out += std::to_string(++n);
        from = end;
    }
    out.append(text, from, std::string::npos);
    std::ofstream again(path, std::ios::binary | std::ios::trunc);
    again << out;
    again.close();
    return static_cast<bool>(again);
}

// OCCT's STEP reader and writer share settings for the whole program, so only
// one of them runs at a time.
std::mutex& stepSettings() {
    static std::mutex m;
    return m;
}

class OcctKernel final : public IKernel {
public:
    OcctKernel() { silenceOcctConsole(); }

private:
    // Bodies measured lately (massProps()), as they are before their placement.
    struct Measured {
        TopoDS_Shape shape;
        MassProps props;
    };
    static constexpr std::size_t kMeasuredKept = 16;
    mutable std::mutex massMutex_;
    mutable std::vector<Measured> measured_;

    // Faces measured lately (elements()), by the face's own data. A step's result
    // keeps most of its input's faces as they were, the very same faces (Booleans
    // run non-destructively), so a 200-hole plate's hole walls aren't measured
    // again for every hole after them. A kept face holds on to its data, so no
    // other face can take its place; faces are never changed in place (see
    // IKernel), so what was measured stays right. Cleared when full.
    struct FaceMeasured {
        TopoDS_Face face;
        ElementInfo info;
    };
    static constexpr std::size_t kFacesKept = 50'000;

    // Views drawn lately (project()), by the very shapes drawn, which they hold
    // on to, and how. Shapes are never changed in place (see IKernel), so a view
    // of the same shapes stays right. 4 sheets of 6 views.
    struct Projected {
        std::vector<TopoDS_Shape> shapes;
        ViewDirection look;
        ProjectOptions options;
        ProjectedView view;
    };
    static constexpr std::size_t kProjectedKept = 24;
    mutable std::mutex projectMutex_;
    mutable std::vector<Projected> projected_;
    static bool equal(const Vec3& a, const Vec3& b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
    // The same shape data, the same way out, placed exactly the same. A layout
    // moves each component into place afresh (transform()), with the same
    // numbers but a new placement of its own, which OCCT's IsEqual() tells apart.
    static bool samePlaced(const TopoDS_Shape& a, const TopoDS_Shape& b) {
        if (a.TShape() != b.TShape() || a.Orientation() != b.Orientation()) return false;
        if (a.Location().IsEqual(b.Location())) return true;
        const gp_Trsf ta = a.Location().Transformation(), tb = b.Location().Transformation();
        if (ta.Form() != tb.Form() || ta.ScaleFactor() != tb.ScaleFactor()) return false;
        for (int r = 1; r <= 3; ++r)
            for (int c = 1; c <= 4; ++c)
                if (ta.Value(r, c) != tb.Value(r, c)) return false;
        return true;
    }
    mutable std::mutex faceMutex_;
    mutable std::unordered_map<const void*, std::vector<FaceMeasured>> faces_;
    mutable std::size_t facesKept_ = 0;

    ElementInfo measuredFace(const TopoDS_Face& face) const {
        const void* key = face.TShape().get();
        {
            std::lock_guard lock(faceMutex_);
            if (auto it = faces_.find(key); it != faces_.end()) {
                for (const auto& m : it->second) {
                    if (m.face.IsEqual(face)) return m.info;  // same data, place and side
                }
            }
        }
        ElementInfo info = faceInfo(face);  // outside the lock: it takes a while
        std::lock_guard lock(faceMutex_);
        if (facesKept_ >= kFacesKept) {
            faces_.clear();
            facesKept_ = 0;
        }
        auto& same = faces_[key];
        if (std::none_of(same.begin(), same.end(),
                         [&](const FaceMeasured& m) { return m.face.IsEqual(face); })) {
            same.push_back({face, info});
            ++facesKept_;
        }
        return info;
    }

public:
    OpResult makeBox(const Point3& c, double dx, double dy, double dz) override {
        if (dx <= 0 || dy <= 0 || dz <= 0) {
            return failed("kernel.box.size", "A box needs a width, depth and height greater than 0 mm.");
        }
        try {
            BRepPrimAPI_MakeBox mk(gp_Pnt(c.x, c.y, c.z), dx, dy, dz);
            return {wrap(mk.Shape()), {}, {}};
        } catch (const Standard_Failure& e) {
            return failed("kernel.box.failed", "The box could not be created.", describe(e));
        }
    }

    OpResult makeCylinder(const Point3& base, const Vec3& axis, double radius, double height) override {
        if (radius <= 0 || height <= 0) {
            return failed("kernel.cylinder.size", "A cylinder needs a radius and height greater than 0 mm.");
        }
        if (axis.x * axis.x + axis.y * axis.y + axis.z * axis.z < 1e-18) {
            return failed(
                "kernel.cylinder.axis",
                "A cylinder's axis can't be 0, 0, 0. Give it a direction, like 0, 0, 1 for straight up.");
        }
        try {
            gp_Ax2 ax(gp_Pnt(base.x, base.y, base.z), gp_Dir(axis.x, axis.y, axis.z));
            BRepPrimAPI_MakeCylinder mk(ax, radius, height);
            return {wrap(mk.Shape()), {}, {}};
        } catch (const Standard_Failure& e) {
            return failed("kernel.cylinder.failed", "The cylinder could not be created.", describe(e));
        }
    }

    OpResult transform(const ShapeHandle& shape, const Motion& motion) override {
        const TopoDS_Shape* s = unwrap(shape);
        if (!s) return failed("kernel.move.input", "Move needs a valid body.");
        const Vec3& a = motion.axis;
        if (motion.angle != 0 && a.x * a.x + a.y * a.y + a.z * a.z < 1e-18) {
            return failed(
                "kernel.move.axis",
                "The axis to turn about can't be 0, 0, 0. Give it a direction, like 0, 0, 1 to turn "
                "around an up-and-down line.");
        }
        try {
            gp_Trsf turn;
            if (motion.angle != 0) {
                turn.SetRotation(
                    gp_Ax1(gp_Pnt(motion.center.x, motion.center.y, motion.center.z), gp_Dir(a.x, a.y, a.z)),
                    motion.angle);
            }
            gp_Trsf slide;
            slide.SetTranslation(gp_Vec(motion.offset.x, motion.offset.y, motion.offset.z));
            // A placement, not a copy: the moved body shares its faces with the
            // original, so moving even a body with thousands of faces is instant, and
            // what's already worked out for them (meshes, mass) still holds.
            BRepBuilderAPI_Transform mk(*s, slide * turn, Standard_False);
            if (!mk.IsDone()) return failed("kernel.move.failed", "The body could not be moved.");
            OpResult out{wrap(mk.Shape()), {}, {}};
            traceFaces(mk, *s, 0, Maps(mk.Shape()), out.history);
            return out;
        } catch (const Standard_Failure& e) {
            return failed("kernel.move.failed", "The body could not be moved.", describe(e));
        }
    }

    OpResult makeFace(const Profile2& profile, const Plane& plane) override {
        const Vec3& x = plane.xAxis;
        const Vec3& y = plane.yAxis;
        const double lx = std::sqrt(x.x * x.x + x.y * x.y + x.z * x.z);
        const double ly = std::sqrt(y.x * y.x + y.y * y.y + y.z * y.z);
        if (lx < 1e-9 || ly < 1e-9 || std::abs(x.x * y.x + x.y * y.y + x.z * y.z) > 1e-9 * lx * ly) {
            return failed(
                "kernel.face.plane",
                "A sketch plane's x and y directions must be square to each other and not 0, 0, 0.");
        }
        try {
            const gp_Dir dx(x.x, x.y, x.z), dy(y.x, y.y, y.z);
            const gp_Ax3 axes(gp_Pnt(plane.origin.x, plane.origin.y, plane.origin.z), dx.Crossed(dy), dx);
            const WireMaker wires(plane, axes);
            std::string why;
            std::vector<TopoDS_Edge> made;  // one per curve: the outline's, then each hole's
            const auto outer = wires.make(profile.outer, why, made);
            if (!outer) return failed("kernel.face.outline", why + " (the outside of the shape)");
            BRepBuilderAPI_MakeFace mk(gp_Pln(axes), *outer, Standard_True);
            if (!mk.IsDone()) return failed("kernel.face.failed", "The shape's face couldn't be made.");
            for (const auto& hole : profile.holes) {
                const auto w = wires.make(hole, why, made);
                if (!w) return failed("kernel.face.outline", why + " (a hole in the shape)");
                mk.Add(*w);
            }
            const TopoDS_Face face = mk.Face();
            if (!BRepCheck_Analyzer(face).IsValid()) {
                return failed(
                    "kernel.face.invalid",
                    "The shape's face isn't valid: its outline may cross itself, or a hole may poke "
                    "outside it. Check the sketch.");
            }
            // Each edge of the face is one of the curves it was made from.
            OpResult out{wrap(face), {}, {}};
            const Maps result(face);
            out.history.faces.resize(1);
            out.history.edges.resize(static_cast<std::size_t>(result.edges.Extent()));
            for (std::size_t k = 0; k < made.size(); ++k) {
                const int at = result.edges.FindIndex(made[k]);
                if (at > 0) {
                    out.history.edges[static_cast<std::size_t>(at - 1)].push_back(
                        {0, OriginKind::Curve, static_cast<int>(k)});
                }
            }
            return out;
        } catch (const Standard_Failure& e) {
            return failed("kernel.face.failed", "The shape's face couldn't be made.", describe(e));
        }
    }

    OpResult extrude(const ShapeHandle& face, const Vec3& v) override {
        const TopoDS_Shape* s = unwrap(face);
        if (!s || s->ShapeType() != TopAbs_FACE)
            return failed("kernel.extrude.input", "Extrude needs a flat face.");
        const double length = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
        if (length < 1e-9) {
            return failed("kernel.extrude.distance", "Extrude needs a distance that isn't 0 mm.");
        }
        try {
            // Sweeping along the face (not out of it) makes no solid.
            BRepGProp_Face props(TopoDS::Face(*s));
            Standard_Real u0 = 0, u1 = 0, v0 = 0, v1 = 0;
            props.Bounds(u0, u1, v0, v1);
            gp_Pnt p;
            gp_Vec normal;
            props.Normal((u0 + u1) / 2, (v0 + v1) / 2, p, normal);
            if (normal.Magnitude() > 0 &&
                std::abs(normal.Normalized().Dot(gp_Vec(v.x, v.y, v.z)) / length) < 1e-6) {
                return failed(
                    "kernel.extrude.direction",
                    "Extrude can't sweep a shape along its own flat side: give it a direction out of "
                    "the sketch.");
            }
            BRepPrimAPI_MakePrism mk(*s, gp_Vec(v.x, v.y, v.z), Standard_True);
            if (!mk.IsDone()) return failed("kernel.extrude.failed", "The shape couldn't be extruded.");
            OpResult out{wrap(mk.Shape()), {}, {}};
            const Maps result(mk.Shape());
            traceFaces(mk, *s, 0, result, out.history);  // the sides, from the face's edges
            for (const auto& [end, kind] : {std::pair{mk.FirstShape(), OriginKind::Start},
                                            std::pair{mk.LastShape(), OriginKind::End}}) {
                const int at = end.IsNull() ? 0 : result.faces.FindIndex(end);
                if (at > 0) out.history.faces[static_cast<std::size_t>(at - 1)] = {{0, kind, -1}};
            }
            return out;
        } catch (const Standard_Failure& e) {
            return failed("kernel.extrude.failed", "The shape couldn't be extruded.", describe(e));
        }
    }

    OpResult revolve(const ShapeHandle& face, const Point3& point, const Vec3& direction,
                     double angle) override {
        const TopoDS_Shape* s = unwrap(face);
        if (!s || s->ShapeType() != TopAbs_FACE)
            return failed("kernel.revolve.input", "Revolve needs a flat face.");
        const Vec3& d = direction;
        const double length = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        if (length < 1e-9) {
            return failed(
                "kernel.revolve.axis",
                "The line to turn about can't have the direction 0, 0, 0. Pick a line for the axis.");
        }
        constexpr double kFull = 2 * 3.14159265358979323846;
        if (!(angle > 1e-9) || angle > kFull + 1e-9) {
            return failed(
                "kernel.revolve.angle",
                "Revolve needs an angle more than 0 degrees and at most 360 degrees, like 360 for a "
                "full turn.");
        }
        try {
            const TopoDS_Face f = TopoDS::Face(*s);
            Handle(Geom_Surface) surface = BRep_Tool::Surface(f);
            Handle(Geom_Plane) plane = Handle(Geom_Plane)::DownCast(surface);
            if (plane.IsNull()) return failed("kernel.revolve.input", "Revolve needs a flat face.");
            const gp_Pln pln = plane->Pln();
            const gp_Dir n = pln.Axis().Direction();
            const gp_Pnt p(point.x, point.y, point.z);
            const gp_Dir dir(d.x, d.y, d.z);
            if (std::abs(dir.Dot(n)) > 1e-9 || pln.Distance(p) > 1e-6) {
                return failed(
                    "kernel.revolve.axis",
                    "The line to turn about must lie in the sketch's plane. Pick a line in the sketch, "
                    "or the sketch's x or y axis.");
            }
            // Which side of the line each point of the outline is on: all must be on one
            // side (or on the line). Checked at points along every edge.
            const gp_Vec side = gp_Vec(n).Crossed(gp_Vec(dir));  // in the plane, square to the line
            double low = 0, high = 0;
            for (TopExp_Explorer x(f, TopAbs_EDGE); x.More(); x.Next()) {
                BRepAdaptor_Curve c(TopoDS::Edge(x.Current()));
                constexpr int kSamples = 64;
                for (int k = 0; k <= kSamples; ++k) {
                    const double t =
                        c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * k / kSamples;
                    const double off = gp_Vec(p, c.Value(t)).Dot(side);
                    low = std::min(low, off);
                    high = std::max(high, off);
                }
            }
            if (low < -1e-7 && high > 1e-7) {
                return failed(
                    "kernel.revolve.crosses",
                    "The shape crosses the line it turns about, so it would turn through itself. Move "
                    "the shape so it's all on one side of the line (it may touch it), or pick another "
                    "axis.");
            }
            const gp_Ax1 axis(p, dir);
            const bool full = angle > kFull - 1e-9;
            BRepPrimAPI_MakeRevol mk = full ? BRepPrimAPI_MakeRevol(f, axis, Standard_True)
                                            : BRepPrimAPI_MakeRevol(f, axis, angle, Standard_True);
            if (!mk.IsDone() || mk.Shape().IsNull() || !BRepCheck_Analyzer(mk.Shape()).IsValid()) {
                return failed("kernel.revolve.failed", "The shape couldn't be turned into a solid.");
            }
            OpResult out{wrap(mk.Shape()), {}, {}};
            const Maps result(mk.Shape());
            traceFaces(mk, *s, 0, result, out.history);  // the sides, from the face's edges
            if (!full) {
                for (const auto& [end, kind] : {std::pair{mk.FirstShape(), OriginKind::Start},
                                                std::pair{mk.LastShape(), OriginKind::End}}) {
                    const int at = end.IsNull() ? 0 : result.faces.FindIndex(end);
                    if (at > 0) out.history.faces[static_cast<std::size_t>(at - 1)] = {{0, kind, -1}};
                }
            }
            return out;
        } catch (const Standard_Failure& e) {
            return failed("kernel.revolve.failed", "The shape couldn't be turned into a solid.", describe(e));
        }
    }

    OpResult sweep(const ShapeHandle& face, const SweepPath& path) override {
        const TopoDS_Shape* s = unwrap(face);
        if (!s || s->ShapeType() != TopAbs_FACE)
            return failed("kernel.sweep.input", "Sweep needs a flat face.");
        if (path.pieces.empty()) {
            return failed(
                "kernel.sweep.path",
                "Sweep needs a path: lines, arcs or splines joined end to end. Draw one in a sketch.");
        }
        const Vec3& x = path.plane.xAxis;
        const Vec3& y = path.plane.yAxis;
        const double lx = std::sqrt(x.x * x.x + x.y * x.y + x.z * x.z);
        const double ly = std::sqrt(y.x * y.x + y.y * y.y + y.z * y.z);
        if (lx < 1e-9 || ly < 1e-9 || std::abs(x.x * y.x + x.y * y.y + x.z * y.z) > 1e-9 * lx * ly) {
            return failed(
                "kernel.sweep.path",
                "A path's plane's x and y directions must be square to each other and not 0, 0, 0.");
        }
        try {
            const TopoDS_Face f = TopoDS::Face(*s);
            Handle(Geom_Plane) plane = Handle(Geom_Plane)::DownCast(BRep_Tool::Surface(f));
            if (plane.IsNull()) return failed("kernel.sweep.input", "Sweep needs a flat face.");
            const gp_Pln pln = plane->Pln();

            // The path, as a wire: one edge per piece, in order.
            const gp_Dir dx(x.x, x.y, x.z), dy(y.x, y.y, y.z);
            const gp_Ax3 axes(gp_Pnt(path.plane.origin.x, path.plane.origin.y, path.plane.origin.z),
                              dx.Crossed(dy), dx);
            std::string why;
            std::vector<TopoDS_Edge> made;
            const auto spine = WireMaker(path.plane, axes).make(path.pieces, why, made, path.closed);
            if (!spine) return failed("kernel.sweep.path", why + " (the path)");

            // It must start where the face is, and leave it, not run along it.
            const TopoDS_Edge& first = made.front();
            BRepAdaptor_Curve c(first);
            const bool back = first.Orientation() == TopAbs_REVERSED;
            gp_Pnt start;
            gp_Vec along;
            c.D1(back ? c.LastParameter() : c.FirstParameter(), start, along);
            if (back) along.Reverse();
            if (pln.Distance(start) > 1e-6) {
                return failed(
                    "kernel.sweep.start",
                    "The path must start on the shape's sketch plane. Move the path's end onto that "
                    "plane, or sketch the shape where the path starts.");
            }
            if (along.Magnitude() < 1e-12 ||
                std::abs(along.Normalized().Dot(gp_Vec(pln.Axis().Direction()))) < 1e-6) {
                return failed("kernel.sweep.along",
                              "The path starts along the shape's flat side, so sweeping it makes no solid. "
                              "Start the path straight out of the shape's sketch plane.");
            }

            BRepOffsetAPI_MakePipe mk(*spine, f, GeomFill_IsCorrectedFrenet, Standard_False);
            mk.Build();
            const auto folds = [] {
                return failed("kernel.sweep.folds",
                              "The path bends too tightly for this shape, so the solid would fold over "
                              "itself. Make the path's arcs bigger, or the shape smaller.");
            };
            if (!mk.IsDone() || mk.Shape().IsNull()) return folds();
            TopoDS_Shape made3d = mk.Shape();
            // A closed path leaves the seam where it meets itself untidy: mended, with
            // each face followed through the mending. A real fold (the shape crossing
            // itself) stays one after mending, and is found by checking for that.
            Handle(ShapeBuild_ReShape) mended;
            if (!BRepCheck_Analyzer(made3d).IsValid()) {
                ShapeFix_Shape fix(made3d);
                fix.Perform();
                mended = fix.Context();
                made3d = fix.Shape();
            }
            if (!BRepCheck_Analyzer(made3d).IsValid() || !(volumeOf(made3d) > 1e-9) ||
                !BRepAlgoAPI_Check(made3d, Standard_True, Standard_True).IsValid())
                return folds();
            const auto now = [&](const TopoDS_Shape& piece) { return mended ? mended->Apply(piece) : piece; };

            OpResult out{wrap(made3d), {}, {}};
            const Maps result(made3d);
            const Maps in(f);
            out.history.faces.resize(static_cast<std::size_t>(result.faces.Extent()));
            // Each side: the face's edge it was swept from, and the path piece it runs along.
            for (std::size_t k = 0; k < made.size(); ++k) {
                for (int i = 1; i <= in.edges.Extent(); ++i) {
                    const TopoDS_Shape side = now(mk.Generated(made[k], in.edges(i)));
                    if (side.IsNull() || side.ShapeType() != TopAbs_FACE) continue;
                    const int at = result.faces.FindIndex(side);
                    if (at > 0) {
                        out.history.faces[static_cast<std::size_t>(at - 1)] = {
                            {0, OriginKind::Edge, i - 1}, {1, OriginKind::Path, static_cast<int>(k)}};
                    }
                }
            }
            if (!path.closed) {
                for (const auto& [end, kind] : {std::pair{mk.FirstShape(), OriginKind::Start},
                                                std::pair{mk.LastShape(), OriginKind::End}}) {
                    if (end.IsNull()) continue;
                    // The ends are faces, or a shell or wire holding one.
                    for (TopExp_Explorer ex(now(end), TopAbs_FACE); ex.More(); ex.Next()) {
                        const int at = result.faces.FindIndex(ex.Current());
                        if (at > 0) out.history.faces[static_cast<std::size_t>(at - 1)] = {{0, kind, -1}};
                    }
                }
            }
            return out;
        } catch (const Standard_Failure& e) {
            return failed("kernel.sweep.failed", "The shape couldn't be swept along the path.", describe(e));
        }
    }

    OpResult sweepHelix(const ShapeHandle& face, const Helix& helix) override {
        return helixSweep(face, helix, true);
    }

    // The helix sweep; `crossing` checks it doesn't cross itself, which is slow over
    // many turns: a thread's groove, narrower than its pitch, can't.
    OpResult helixSweep(const ShapeHandle& face, const Helix& helix, bool crossing) {
        const TopoDS_Shape* s = unwrap(face);
        if (!s || s->ShapeType() != TopAbs_FACE)
            return failed("kernel.helix.input", "A helix sweep needs a flat face.");
        const Vec3& d = helix.direction;
        const double length = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        if (length < 1e-9) {
            return failed("kernel.helix.axis",
                          "The helix's axis can't have the direction 0, 0, 0. Pick a line for the axis.");
        }
        if (!(helix.pitch > 1e-9)) {
            return failed("kernel.helix.pitch",
                          "A helix needs a pitch, how far it climbs each turn, of more than 0 mm, like 5.");
        }
        if (!(helix.turns > 1e-9)) {
            return failed("kernel.helix.turns", "A helix needs more than 0 turns, like 5.");
        }
        try {
            const TopoDS_Face f = TopoDS::Face(*s);
            Handle(Geom_Plane) plane = Handle(Geom_Plane)::DownCast(BRep_Tool::Surface(f));
            if (plane.IsNull()) return failed("kernel.helix.input", "A helix sweep needs a flat face.");
            int wires = 0;
            for (TopExp_Explorer ex(f, TopAbs_WIRE); ex.More(); ex.Next()) ++wires;
            if (wires > 1) {
                return failed(
                    "kernel.helix.holes",
                    "A shape with a hole in it can't follow a helix yet. Sweep the shape without its "
                    "hole, then sweep the hole's shape and cut it out.");
            }
            const gp_Pln pln = plane->Pln();
            const gp_Pnt p(helix.point.x, helix.point.y, helix.point.z);
            const gp_Dir dir(d.x, d.y, d.z);
            if (std::abs(dir.Dot(pln.Axis().Direction())) > 1e-9 || pln.Distance(p) > 1e-6) {
                return failed(
                    "kernel.helix.axis",
                    "The helix's axis must lie in the shape's sketch plane. Pick a line in the sketch, "
                    "or the sketch's x or y axis.");
            }
            // All of it on one side of the axis, and how tall it is along it.
            const gp_Vec side = gp_Vec(pln.Axis().Direction()).Crossed(gp_Vec(dir));
            double low = 0, high = 0, bottom = 1e300, top = -1e300;
            for (TopExp_Explorer x(f, TopAbs_EDGE); x.More(); x.Next()) {
                BRepAdaptor_Curve c(TopoDS::Edge(x.Current()));
                constexpr int kSamples = 64;
                for (int k = 0; k <= kSamples; ++k) {
                    const double t =
                        c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * k / kSamples;
                    const gp_Vec v(p, c.Value(t));
                    low = std::min(low, v.Dot(side));
                    high = std::max(high, v.Dot(side));
                    bottom = std::min(bottom, v.Dot(gp_Vec(dir)));
                    top = std::max(top, v.Dot(gp_Vec(dir)));
                }
            }
            if ((low < -1e-7 && high > 1e-7) || (high < 1e-7 && low > -1e-7)) {
                return failed("kernel.helix.crosses",
                              "The shape must be all on one side of the helix's axis, away from it. Move the "
                              "shape beside the axis, or pick another axis.");
            }
            if (top - bottom > helix.pitch - 1e-7) {
                char tall[32];
                std::snprintf(tall, sizeof tall, "%.2f", top - bottom);
                return failed("kernel.helix.coils",
                              std::string("The coils would run into each other: the shape is ") + tall +
                                  " mm tall along the axis, so each turn must climb more than that. Make the "
                                  "pitch bigger, or the shape shorter.");
            }
            // The helix: on a cylinder round the axis through the face's middle,
            // starting at the middle, as a line on the cylinder unrolled flat.
            GProp_GProps area;
            BRepGProp::SurfaceProperties(f, area);
            const gp_Vec toMiddle(p, area.CentreOfMass());
            const double up = toMiddle.Dot(gp_Vec(dir));
            const gp_Vec out = toMiddle - gp_Vec(dir) * up;
            const double radius = out.Magnitude();
            const gp_Ax3 frame(p.Translated(gp_Vec(dir) * up), dir, gp_Dir(out));
            Handle(Geom_CylindricalSurface) cylinder = new Geom_CylindricalSurface(frame, radius);
            const double way = helix.leftHanded ? -1 : 1;
            constexpr double kTurn = 2 * std::numbers::pi;
            const gp_Dir2d slope(way * kTurn, helix.pitch);
            Handle(Geom2d_Line) unrolled = new Geom2d_Line(gp_Pnt2d(0, 0), slope);
            const double along = helix.turns * std::hypot(kTurn, helix.pitch);
            TopoDS_Edge coil = BRepBuilderAPI_MakeEdge(unrolled, cylinder, 0, along).Edge();
            BRepLib::BuildCurves3d(coil);
            const TopoDS_Wire spine = BRepBuilderAPI_MakeWire(coil).Wire();

            // Swept with the axis as the binormal: the face stays in a plane through the axis.
            BRepOffsetAPI_MakePipeShell mk(spine);
            mk.SetMode(dir);
            const TopoDS_Wire outline = BRepTools::OuterWire(f);
            mk.Add(outline, Standard_False, Standard_False);
            mk.Build();
            const auto bad = [] {
                return failed("kernel.helix.failed", "The shape couldn't be swept along the helix.");
            };
            if (!mk.IsDone() || !mk.MakeSolid()) return bad();
            TopoDS_Shape made = mk.Shape();
            if (volumeOf(made) < 0) made.Reverse();
            if (!BRepCheck_Analyzer(made).IsValid() || !(volumeOf(made) > 1e-9) ||
                (crossing && !BRepAlgoAPI_Check(made, Standard_True, Standard_True).IsValid()))
                return bad();

            OpResult result{wrap(made), {}, {}};
            const Maps res(made);
            const Maps in(f);
            result.history.faces.resize(static_cast<std::size_t>(res.faces.Extent()));
            for (int i = 1; i <= in.edges.Extent(); ++i) {
                for (const auto& g : mk.Generated(in.edges(i))) {
                    for (TopExp_Explorer ex(g, TopAbs_FACE); ex.More(); ex.Next()) {
                        const int at = res.faces.FindIndex(ex.Current());
                        if (at > 0)
                            result.history.faces[static_cast<std::size_t>(at - 1)] = {
                                {0, OriginKind::Edge, i - 1}, {1, OriginKind::Path, 0}};
                    }
                }
            }
            for (const auto& [end, kind] : {std::pair{mk.FirstShape(), OriginKind::Start},
                                            std::pair{mk.LastShape(), OriginKind::End}}) {
                if (end.IsNull()) continue;
                for (TopExp_Explorer ex(end, TopAbs_FACE); ex.More(); ex.Next()) {
                    const int at = res.faces.FindIndex(ex.Current());
                    if (at > 0) result.history.faces[static_cast<std::size_t>(at - 1)] = {{0, kind, -1}};
                }
            }
            return result;
        } catch (const Standard_Failure& e) {
            return failed("kernel.helix.failed", "The shape couldn't be swept along the helix.", describe(e));
        }
    }

    OpResult loft(const std::vector<LoftSection>& sections, bool straight) override {
        if (sections.size() < 2) {
            return failed("kernel.loft.sections",
                          "A loft needs two or more shapes to go through, in order, like a square and a "
                          "circle above it.");
        }
        try {
            // Each section: its face, outline and hole (if any); or a point.
            struct Section {
                TopoDS_Face face;
                TopoDS_Wire outer, hole;
                gp_Pln plane;
                TopoDS_Vertex point;
            };
            std::vector<Section> in(sections.size());
            int holes = -1;
            for (std::size_t k = 0; k < sections.size(); ++k) {
                const bool end = k == 0 || k + 1 == sections.size();
                if (!sections[k].face.valid()) {
                    if (!end) {
                        return failed("kernel.loft.point",
                                      "A point can only be a loft's first or last shape, for a pointed end. "
                                      "Put it at one end, or use a shape there instead.");
                    }
                    const Point3& p = sections[k].point;
                    in[k].point = BRepBuilderAPI_MakeVertex(gp_Pnt(p.x, p.y, p.z)).Vertex();
                    continue;
                }
                const TopoDS_Shape* s = unwrap(sections[k].face);
                Handle(Geom_Plane) plane;
                if (s && s->ShapeType() == TopAbs_FACE)
                    plane = Handle(Geom_Plane)::DownCast(BRep_Tool::Surface(TopoDS::Face(*s)));
                if (plane.IsNull()) return failed("kernel.loft.input", "A loft goes through flat shapes.");
                in[k].face = TopoDS::Face(*s);
                in[k].plane = plane->Pln();
                in[k].outer = BRepTools::OuterWire(in[k].face);
                int count = 0;
                for (TopExp_Explorer ex(in[k].face, TopAbs_WIRE); ex.More(); ex.Next()) {
                    if (ex.Current().IsSame(in[k].outer)) continue;
                    in[k].hole = TopoDS::Wire(ex.Current());
                    ++count;
                }
                if (count > 1 || (holes >= 0 && count != holes)) {
                    return failed(
                        "kernel.loft.holes",
                        "Every shape a loft goes through needs the same holes: none, or one each (a "
                        "hollow loft). Give each shape one hole, or take the holes out.");
                }
                holes = count;
            }
            if (holes > 0 && (in.front().face.IsNull() || in.back().face.IsNull())) {
                return failed("kernel.loft.holes",
                              "A hollow loft can't end in a point. Use a shape with a hole there instead.");
            }
            if (holes < 0)
                return failed("kernel.loft.sections", "A loft needs at least one shape, not only points.");
            // Two sections in a row in one plane would make a flat, empty piece.
            for (std::size_t k = 0; k + 1 < in.size(); ++k) {
                const auto onPlane = [](const Section& a, const Section& b) {
                    if (a.face.IsNull()) return false;
                    if (!b.face.IsNull()) {
                        return a.plane.Axis().Direction().IsParallel(b.plane.Axis().Direction(), 1e-9) &&
                               a.plane.Distance(b.plane.Location()) < 1e-6;
                    }
                    return a.plane.Distance(BRep_Tool::Pnt(b.point)) < 1e-6;
                };
                if (onPlane(in[k], in[k + 1]) || onPlane(in[k + 1], in[k])) {
                    return failed("kernel.loft.plane",
                                  "Two shapes in a row are in the same plane, so there's nothing to blend "
                                  "between them. Sketch each shape on its own plane, like one 30 mm above "
                                  "the other.");
                }
            }
            // In order: from each section's middle to the next, never turning back.
            std::vector<gp_Pnt> middles;
            for (const auto& sec : in) {
                if (sec.face.IsNull()) {
                    middles.push_back(BRep_Tool::Pnt(sec.point));
                } else {
                    GProp_GProps area;
                    BRepGProp::SurfaceProperties(sec.face, area);
                    middles.push_back(area.CentreOfMass());
                }
            }
            for (std::size_t k = 0; k + 2 < middles.size(); ++k) {
                const gp_Vec a(middles[k], middles[k + 1]), b(middles[k + 1], middles[k + 2]);
                if (a.Dot(b) <= 0) {
                    return failed("kernel.loft.order",
                                  "The shapes aren't in order: the loft would go to shape " +
                                      std::to_string(k + 2) +
                                      " and then turn back. Pick the sketches in order, from one end to the "
                                      "other.");
                }
            }
            const auto crosses = [] {
                return failed("kernel.loft.crosses",
                              "The loft's sides would cross each other. Check the shapes are in order, and "
                              "that each is turned the same way as the next.");
            };

            // One loft through the outlines, and one through the holes to cut out.
            struct Made {
                TopoDS_Shape shape;
                std::vector<std::vector<Origin>> faces;
            };
            const auto through = [&](bool inner) -> std::optional<Made> {
                BRepOffsetAPI_ThruSections mk(Standard_True, straight ? Standard_True : Standard_False);
                mk.CheckCompatibility(Standard_True);
                for (const auto& s : in) {
                    if (s.face.IsNull())
                        mk.AddVertex(s.point);
                    else
                        mk.AddWire(inner ? s.hole : s.outer);
                }
                mk.Build();
                if (!mk.IsDone() || mk.Shape().IsNull()) return std::nullopt;
                TopoDS_Shape shape = mk.Shape();
                if (volumeOf(shape) < 0) shape.Reverse();
                if (!BRepCheck_Analyzer(shape).IsValid() || !(volumeOf(shape) > 1e-9) ||
                    !BRepAlgoAPI_Check(shape, Standard_True, Standard_True).IsValid())
                    return std::nullopt;
                Made out{shape, {}};
                const Maps res(shape);
                out.faces.resize(static_cast<std::size_t>(res.faces.Extent()));
                // Each side from the section it starts at, and that section's edge
                // that made it. OCCT gives each edge's whole column of faces, one per
                // pair of sections in a row for straight sides, or one spanning them
                // all for smooth ones.
                std::vector<std::map<int, int>> edgeOf(in.size());  // face number to edge number
                for (std::size_t k = 0; k < in.size(); ++k) {
                    if (in[k].face.IsNull()) continue;
                    const Maps edges(in[k].face);
                    for (TopExp_Explorer ex(inner ? in[k].hole : in[k].outer, TopAbs_EDGE); ex.More();
                         ex.Next()) {
                        const int e = edges.edges.FindIndex(ex.Current());
                        if (e <= 0) continue;
                        for (const auto& g : mk.Generated(ex.Current())) {
                            for (TopExp_Explorer f(g, TopAbs_FACE); f.More(); f.Next()) {
                                const int at = res.faces.FindIndex(f.Current());
                                if (at > 0) edgeOf[k].emplace(at, e - 1);
                            }
                        }
                    }
                }
                // Whether a face has a corner on a section: in its plane, or at its point.
                const auto touches = [&](const TopoDS_Shape& face, const Section& s) {
                    for (TopExp_Explorer v(face, TopAbs_VERTEX); v.More(); v.Next()) {
                        const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(v.Current()));
                        if (s.face.IsNull() ? p.Distance(BRep_Tool::Pnt(s.point)) < 1e-6
                                            : s.plane.Distance(p) < 1e-6)
                            return true;
                    }
                    return false;
                };
                std::size_t firstFace = 0;
                while (in[firstFace].face.IsNull()) ++firstFace;
                for (int at = 1; at <= res.faces.Extent(); ++at) {
                    std::size_t from = firstFace;
                    if (straight) {
                        for (std::size_t k = 0; k + 1 < in.size(); ++k) {
                            if (touches(res.faces(at), in[k]) && touches(res.faces(at), in[k + 1])) {
                                from = k;
                                break;
                            }
                        }
                    }
                    // A point has no edges: a side from it is named for the next section's.
                    std::size_t by = from;
                    if (in[by].face.IsNull()) ++by;
                    const auto e = edgeOf[by].find(at);
                    if (e == edgeOf[by].end()) continue;
                    out.faces[static_cast<std::size_t>(at - 1)] = {
                        {static_cast<int>(from), OriginKind::Section, static_cast<int>(from)},
                        {static_cast<int>(by), OriginKind::Edge, e->second}};
                }
                for (const auto& [end, kind] : {std::pair{mk.FirstShape(), OriginKind::Start},
                                                std::pair{mk.LastShape(), OriginKind::End}}) {
                    if (end.IsNull()) continue;
                    for (TopExp_Explorer ex(end, TopAbs_FACE); ex.More(); ex.Next()) {
                        const int at = res.faces.FindIndex(ex.Current());
                        if (at > 0) out.faces[static_cast<std::size_t>(at - 1)] = {{0, kind, -1}};
                    }
                }
                return out;
            };
            auto outer = through(false);
            if (!outer) return crosses();
            if (holes == 0) {
                OpResult out{wrap(outer->shape), {}, {}};
                out.history.faces = std::move(outer->faces);
                return out;
            }

            auto inner = through(true);
            if (!inner) return crosses();
            BRepAlgoAPI_Cut cut(outer->shape, inner->shape);
            if (!cut.IsDone() || cut.Shape().IsNull()) return crosses();
            const TopoDS_Shape made = cut.Shape();
            if (!BRepCheck_Analyzer(made).IsValid() || !(volumeOf(made) > 1e-9)) return crosses();
            // Each face of the hollow loft from the outer loft's face or the inner's.
            OpResult out{wrap(made), {}, {}};
            const Maps res(made);
            out.history.faces.resize(static_cast<std::size_t>(res.faces.Extent()));
            for (const auto* from : {&*outer, &*inner}) {
                const Maps was(from->shape);
                for (int i = 1; i <= was.faces.Extent(); ++i) {
                    const auto& origin = from->faces[static_cast<std::size_t>(i - 1)];
                    const bool endFace = !origin.empty() && (origin.front().kind == OriginKind::Start ||
                                                             origin.front().kind == OriginKind::End);
                    if (from == &*inner && endFace) continue;  // the hole's ends are cut away
                    std::vector<TopoDS_Shape> now;
                    if (res.faces.FindIndex(was.faces(i)) > 0) now.push_back(was.faces(i));
                    for (const auto& m : cut.Modified(was.faces(i))) now.push_back(m);
                    for (const auto& f : now) {
                        const int at = res.faces.FindIndex(f);
                        if (at > 0) out.history.faces[static_cast<std::size_t>(at - 1)] = origin;
                    }
                }
            }
            return out;
        } catch (const Standard_Failure& e) {
            return failed("kernel.loft.failed", "The shapes couldn't be lofted into a solid.", describe(e));
        }
    }

    OpResult rib(const ShapeHandle& body, const SweepPath& line, double front, double back,
                 RibGrow grow) override {
        const TopoDS_Shape* target = unwrap(body);
        if (!target) return failed("kernel.rib.input", "A rib needs a body to go on.");
        if (line.pieces.empty()) {
            return failed(
                "kernel.rib.line",
                "A rib needs a line: lines, arcs or splines joined end to end. Draw one in a sketch.");
        }
        if (line.closed) {
            return failed(
                "kernel.rib.closed",
                "A rib's line must have two ends, each touching the body, not go all the way round. "
                "Draw a line from one place on the body to another.");
        }
        if (!(front >= 0) || !(back >= 0) || !(front + back > 1e-9)) {
            return failed("kernel.rib.thickness",
                          "A rib needs a thickness of more than 0 mm, like 4. Give it one.");
        }
        const Vec3& x = line.plane.xAxis;
        const Vec3& y = line.plane.yAxis;
        const double lx = std::sqrt(x.x * x.x + x.y * x.y + x.z * x.z);
        const double ly = std::sqrt(y.x * y.x + y.y * y.y + y.z * y.z);
        if (lx < 1e-9 || ly < 1e-9 || std::abs(x.x * y.x + x.y * y.y + x.z * y.z) > 1e-9 * lx * ly) {
            return failed(
                "kernel.rib.line",
                "A line's plane's x and y directions must be square to each other and not 0, 0, 0.");
        }
        try {
            const gp_Dir dx(x.x, x.y, x.z), dy(y.x, y.y, y.z);
            const gp_Dir n = dx.Crossed(dy);
            // The line, drawn `back` mm behind its plane, so the slab grown from it
            // reaches from there to `front` mm in front.
            Plane behind = line.plane;
            behind.origin = {behind.origin.x - n.X() * back, behind.origin.y - n.Y() * back,
                             behind.origin.z - n.Z() * back};
            const gp_Ax3 axes(gp_Pnt(behind.origin.x, behind.origin.y, behind.origin.z), n, dx);
            std::string why;
            std::vector<TopoDS_Edge> made;
            const auto wire = WireMaker(behind, axes).make(line.pieces, why, made, false);
            if (!wire) return failed("kernel.rib.line", why + " (the rib's line)");

            // Its two ends, as the line goes; and its middle, back in its plane.
            const auto endOf = [](const TopoDS_Edge& e, bool last) {
                BRepAdaptor_Curve c(e);
                const bool reversed = e.Orientation() == TopAbs_REVERSED;
                return c.Value(reversed != last ? c.LastParameter() : c.FirstParameter());
            };
            const gp_Pnt a = endOf(made.front(), false), b = endOf(made.back(), true);
            const gp_Vec chord(a, b);
            if (chord.Magnitude() < 1e-6) {
                return failed(
                    "kernel.rib.closed",
                    "A rib's line must have two ends, each touching the body, not go all the way round. "
                    "Draw a line from one place on the body to another.");
            }
            const gp_Vec lift = gp_Vec(n) * back;
            const TopoDS_Edge& mid = made[made.size() / 2];
            BRepAdaptor_Curve midCurve(mid);
            const gp_Pnt middle =
                midCurve.Value((midCurve.FirstParameter() + midCurve.LastParameter()) / 2).Translated(lift);
            const gp_Vec left = gp_Vec(n).Crossed(chord).Normalized();

            // Both ends on the body (on it, or in it).
            for (const auto& [end, which] : {std::pair{a, "start"}, std::pair{b, "end"}}) {
                const gp_Pnt p = end.Translated(lift);
                BRepClass3d_SolidClassifier where(*target, p, 1e-6);
                if (where.State() == TopAbs_IN || where.State() == TopAbs_ON) continue;
                BRepExtrema_DistShapeShape gap(*target, BRepBuilderAPI_MakeVertex(p).Vertex());
                char mm[32];
                std::snprintf(mm, sizeof mm, "%.2f", gap.IsDone() ? gap.Value() : 0.0);
                return failed("kernel.rib.ends",
                              std::string("The rib's line must touch the body at both ends, but its ") +
                                  which + " is " + mm + " mm away from it. Move that end onto the body.");
            }
            Bnd_Box box;
            BRepBndLib::Add(*target, box);
            // (not "far": Windows headers define it as a macro)
            const double span = 2 * std::sqrt(box.SquareExtent()) + 2 * chord.Magnitude() + 10;

            // On one side: the region between the line and a long way off, as a slab;
            // less the body; the piece at the line, if it stops at the body.
            struct Grown {
                TopoDS_Shape piece;
                std::vector<std::pair<TopoDS_Shape, Origin>> faces;  // the piece's faces, by origin
                double volume = 0;
            };
            const auto growTo = [&](double side) -> std::optional<Grown> {
                const gp_Vec out = left * (side * span);
                BRepBuilderAPI_MakeWire w;
                for (const auto& e : made) w.Add(e);
                const gp_Pnt b2 = b.Translated(out), a2 = a.Translated(out);
                w.Add(BRepBuilderAPI_MakeEdge(b, b2).Edge());
                w.Add(BRepBuilderAPI_MakeEdge(b2, a2).Edge());
                w.Add(BRepBuilderAPI_MakeEdge(a2, a).Edge());
                if (!w.IsDone()) return std::nullopt;
                BRepBuilderAPI_MakeFace face(w.Wire(), Standard_True);
                if (!face.IsDone()) return std::nullopt;
                BRepPrimAPI_MakePrism slab(face.Face(), gp_Vec(n) * (front + back));
                if (!slab.IsDone()) return std::nullopt;
                std::vector<std::pair<TopoDS_Shape, Origin>> from;
                for (std::size_t k = 0; k < made.size(); ++k) {
                    for (const auto& g : slab.Generated(made[k]))
                        from.push_back({g, {0, OriginKind::Path, static_cast<int>(k)}});
                }
                from.push_back({slab.FirstShape(), {0, OriginKind::Start, -1}});
                from.push_back({slab.LastShape(), {0, OriginKind::End, -1}});
                BRepAlgoAPI_Cut cut;
                buildApart(cut, slab.Shape(), *target);
                if (!cut.IsDone()) return std::nullopt;
                for (TopExp_Explorer ex(cut.Shape(), TopAbs_SOLID); ex.More(); ex.Next()) {
                    const TopoDS_Shape& piece = ex.Current();
                    // The piece at the line's middle...
                    BRepExtrema_DistShapeShape touch(piece, BRepBuilderAPI_MakeVertex(middle).Vertex());
                    if (!touch.IsDone() || touch.Value() > 1e-6) continue;
                    // ...that doesn't run off to the slab's far side.
                    for (TopExp_Explorer v(piece, TopAbs_VERTEX); v.More(); v.Next()) {
                        if (gp_Vec(a, BRep_Tool::Pnt(TopoDS::Vertex(v.Current()))).Dot(left * side) >
                            span / 2)
                            return std::nullopt;
                    }
                    Grown kept{piece, {}, volumeOf(piece)};
                    const Maps in(piece);
                    for (const auto& [f, o] : from) {
                        std::vector<TopoDS_Shape> now;
                        if (in.faces.FindIndex(f) > 0) now.push_back(f);
                        for (const auto& m : cut.Modified(f)) now.push_back(m);
                        for (const auto& g : now)
                            if (in.faces.FindIndex(g) > 0) kept.faces.push_back({g, o});
                    }
                    return kept;
                }
                return std::nullopt;
            };
            std::vector<Grown> grown;
            const auto onLeft = grow == RibGrow::Right ? std::nullopt : growTo(1);
            const auto onRight = grow == RibGrow::Left ? std::nullopt : growTo(-1);
            if (grow == RibGrow::Auto && onLeft && onRight) {
                grown.push_back(onLeft->volume <= onRight->volume ? *onLeft : *onRight);
            } else {
                if (onLeft) grown.push_back(*onLeft);
                if (onRight) grown.push_back(*onRight);
            }
            const bool missing = grown.empty() || (grow == RibGrow::Both && grown.size() < 2);
            if (missing) {
                return failed(
                    "kernel.rib.reach",
                    "The rib's wall doesn't meet the body: its line must touch the body at both ends, "
                    "with an empty space between them for the wall to fill. Draw the line from one face "
                    "of the body to another.");
            }

            // Joined onto the body.
            TopTools_ListOfShape args, tools;
            args.Append(*target);
            for (const auto& g : grown) tools.Append(g.piece);
            BRepAlgoAPI_Fuse fuse;
            fuse.SetArguments(args);
            fuse.SetTools(tools);
            fuse.Build();
            const auto bad = [] {
                return failed("kernel.rib.failed", "The rib couldn't be joined onto the body.");
            };
            if (!fuse.IsDone() || fuse.Shape().IsNull()) return bad();
            TopoDS_Shape made3d = fuse.Shape();
            int solids = 0;
            for (TopExp_Explorer ex(made3d, TopAbs_SOLID); ex.More(); ex.Next()) {
                made3d = ex.Current();
                ++solids;
            }
            if (solids != 1 || !BRepCheck_Analyzer(made3d).IsValid()) return bad();

            OpResult result{wrap(made3d), {}, {}};
            const Maps res(made3d);
            result.history.faces.resize(static_cast<std::size_t>(res.faces.Extent()));
            const auto mark = [&](const TopoDS_Shape& f, const Origin& o) {
                std::vector<TopoDS_Shape> now;
                if (res.faces.FindIndex(f) > 0) now.push_back(f);
                for (const auto& m : fuse.Modified(f)) now.push_back(m);
                for (const auto& g : now) {
                    const int at = res.faces.FindIndex(g);
                    if (at > 0) result.history.faces[static_cast<std::size_t>(at - 1)] = {o};
                }
            };
            const Maps was(*target);
            for (int i = 1; i <= was.faces.Extent(); ++i) mark(was.faces(i), {0, OriginKind::Face, i - 1});
            for (const auto& g : grown)
                for (const auto& [f, o] : g.faces) mark(f, o);
            return result;
        } catch (const Standard_Failure& e) {
            return failed("kernel.rib.failed", "The rib couldn't be joined onto the body.", describe(e));
        }
    }

    OpResult draft(const ShapeHandle& shape, const std::vector<int>& faces, const Vec3& pull,
                   const Point3& neutral, double angle) override {
        const TopoDS_Shape* s = unwrap(shape);
        if (!s) return failed("kernel.draft.input", "Draft needs a body to change.");
        if (faces.empty())
            return failed("kernel.draft.no_faces", "Draft needs faces to tilt. Pick at least one.");
        const double len = std::sqrt(pull.x * pull.x + pull.y * pull.y + pull.z * pull.z);
        if (!(len > 1e-12)) return failed("kernel.draft.pull", "Draft's pull direction can't be 0, 0, 0.");
        if (!(angle > 0) || !(angle < std::numbers::pi / 2)) {
            return failed("kernel.draft.angle",
                          "Draft's angle must be more than 0 and less than 90 degrees, like 3.");
        }
        try {
            const Maps in(*s);
            const gp_Dir up(pull.x / len, pull.y / len, pull.z / len);
            const gp_Pln plane(gp_Pnt(neutral.x, neutral.y, neutral.z), up);
            BRepOffsetAPI_DraftAngle mk(*s);
            for (const int f : faces) {
                if (f < 0 || f >= in.faces.Extent()) {
                    return failed("kernel.draft.face", "One of the faces to tilt isn't on this body.");
                }
                const TopoDS_Face& face = TopoDS::Face(in.faces(f + 1));
                // Square to the pull: a top or bottom, which has nothing to tilt toward.
                BRepGProp_Face props(face);
                double u1, u2, v1, v2;
                props.Bounds(u1, u2, v1, v2);
                gp_Pnt at;
                gp_Vec normal;
                props.Normal((u1 + u2) / 2, (v1 + v2) / 2, at, normal);
                if (normal.Magnitude() > 1e-12 && std::abs(gp_Dir(normal).Dot(up)) > 1 - 1e-9) {
                    return failed(
                        "kernel.draft.facing",
                        "Face " + std::to_string(f + 1) +
                            " faces straight along the pull, like a top or bottom, so it has no way to "
                            "tilt. Pick only the sides.");
                }
                mk.Add(face, up, angle, plane);
                if (!mk.AddDone()) {
                    return failed(
                        "kernel.draft.face",
                        "Face " + std::to_string(f + 1) +
                            " can't be tilted: it may be curved the wrong way, or its neighbors can't "
                            "follow it. Try a smaller angle, or leave that face out.");
                }
            }
            mk.Build();
            if (!mk.IsDone() || mk.Shape().IsNull()) {
                return failed("kernel.draft.failed",
                              "The faces couldn't be tilted together. Try a smaller angle, or fewer faces.");
            }
            TopoDS_Shape made = mk.Shape();
            int solids = 0;
            for (TopExp_Explorer ex(made, TopAbs_SOLID); ex.More(); ex.Next()) {
                made = ex.Current();
                ++solids;
            }
            if (solids != 1 || !BRepCheck_Analyzer(made).IsValid() || !(volumeOf(made) > 1e-9)) {
                return failed("kernel.draft.failed",
                              "Tilting the faces would make the body cross itself. Try a smaller angle.");
            }
            OpResult result{wrap(made), {}, {}};
            const Maps res(made);
            result.history.faces.resize(static_cast<std::size_t>(res.faces.Extent()));
            for (int i = 1; i <= in.faces.Extent(); ++i) {
                std::vector<TopoDS_Shape> now;
                if (res.faces.FindIndex(in.faces(i)) > 0) now.push_back(in.faces(i));
                // A shape modifier: each face's new version, tilted or trimmed.
                if (const TopoDS_Shape& m = mk.ModifiedShape(in.faces(i)); !m.IsNull()) now.push_back(m);
                for (const auto& m : mk.Modified(in.faces(i))) now.push_back(m);
                for (const auto& g : now) {
                    const int at = res.faces.FindIndex(g);
                    if (at > 0)
                        result.history.faces[static_cast<std::size_t>(at - 1)] = {
                            {0, OriginKind::Face, i - 1}};
                }
            }
            return result;
        } catch (const Standard_Failure& e) {
            return failed("kernel.draft.failed",
                          "The faces couldn't be tilted together. Try a smaller angle, or fewer faces.",
                          describe(e));
        }
    }

    OpResult thread(const ShapeHandle& shape, int face, const ThreadSpec& spec) override {
        const TopoDS_Shape* s = unwrap(shape);
        if (!s) return failed("kernel.thread.input", "A thread needs a body to cut it into.");
        const double P = spec.pitch, D = spec.diameter, f = spec.fit;
        if (!(P > 0) || !(D > 0) || !(P < D / 2)) {
            return failed(
                "kernel.thread.size",
                "A thread needs a diameter and a pitch of more than 0 mm, the pitch less than half the "
                "diameter, like 6 and 1.");
        }
        if (!(f >= 0) || !(f <= 1) || !(f < D / 4)) {
            return failed(
                "kernel.thread.fit",
                "A thread's fit must be from 0 mm to 1 mm, and less than a quarter of its diameter, like "
                "0.2.");
        }
        if (!(spec.length >= 0))
            return failed("kernel.thread.length", "A thread's length can't be less than 0 mm.");
        try {
            const Maps in(*s);
            if (face < 0 || face >= in.faces.Extent()) {
                return failed("kernel.thread.face", "The face to thread isn't on this body.");
            }
            const TopoDS_Face& round = TopoDS::Face(in.faces(face + 1));
            const auto cylinder = Handle(Geom_CylindricalSurface)::DownCast(BRep_Tool::Surface(round));
            if (cylinder.IsNull()) {
                return failed(
                    "kernel.thread.face",
                    "A thread goes on a round face: a shaft's side or a hole's wall. Pick one of those.");
            }
            const gp_Ax3 frame = cylinder->Position();
            const gp_Pnt base = frame.Location();
            const gp_Dir axis = frame.Direction();
            const gp_Dir out = frame.XDirection();
            const double R = cylinder->Radius();
            // A shaft or a hole: does the face point away from the axis, or toward it?
            BRepGProp_Face props(round);
            double u1, u2, v1, v2;
            props.Bounds(u1, u2, v1, v2);
            gp_Pnt at;
            gp_Vec normal;
            props.Normal((u1 + u2) / 2, (v1 + v2) / 2, at, normal);
            const gp_Vec fromAxis(gp_Pnt(base.XYZ() + axis.XYZ() * gp_Vec(base, at).Dot(gp_Vec(axis))), at);
            const bool inside = normal.Dot(fromAxis) < 0;
            const auto mm = [](double v) {
                char text[32];
                std::snprintf(text, sizeof text, "%.2f", v);
                return std::string(text);
            };
            if (inside && std::abs(2 * R - (D - P)) > 0.1 + 1e-9) {
                return failed(
                    "kernel.thread.size",
                    "An inside thread " + mm(D) + " mm across, " + mm(P) + " mm a turn, goes in a hole " +
                        mm(D - P) + " mm across (the tap drill's size), but this hole is " + mm(2 * R) +
                        " mm across. Make the hole " + mm(D - P) + " mm, or pick the thread that fits.");
            }
            if (!inside && std::abs(2 * R - D) > 0.05 + 1e-9) {
                return failed("kernel.thread.size",
                              "An outside thread " + mm(D) + " mm across goes on a shaft " + mm(D) +
                                  " mm across, but this one is " + mm(2 * R) + " mm across. Make the shaft " +
                                  mm(D) + " mm, or pick the thread that fits.");
            }

            // Where along the axis the face, and the body, reach.
            const auto along = [&](const gp_Pnt& p) { return gp_Vec(base, p).Dot(gp_Vec(axis)); };
            const auto reach = [&](const TopoDS_Shape& of, double& lo, double& hi) {
                lo = std::numeric_limits<double>::max();
                hi = -lo;
                for (TopExp_Explorer ex(of, TopAbs_VERTEX); ex.More(); ex.Next()) {
                    const double t = along(BRep_Tool::Pnt(TopoDS::Vertex(ex.Current())));
                    lo = std::min(lo, t);
                    hi = std::max(hi, t);
                }
                for (TopExp_Explorer ex(of, TopAbs_EDGE); ex.More(); ex.Next()) {
                    if (BRep_Tool::Degenerated(TopoDS::Edge(ex.Current()))) continue;
                    BRepAdaptor_Curve c(TopoDS::Edge(ex.Current()));
                    for (int k = 0; k <= 16; ++k) {
                        const double t = along(c.Value(c.FirstParameter() +
                                                       (c.LastParameter() - c.FirstParameter()) * k / 16.0));
                        lo = std::min(lo, t);
                        hi = std::max(hi, t);
                    }
                }
            };
            double t0, t1, b0, b1;
            reach(round, t0, t1);
            reach(*s, b0, b1);
            const bool free0 = b0 > t0 - 1e-6, free1 = b1 < t1 + 1e-6;
            // It starts at an end where the body ends (the lower one, if both or neither do).
            const bool fromTop = free1 && !free0;
            const double start = fromTop ? t1 : t0;
            const double way = fromTop ? -1 : 1;
            const bool startFree = fromTop ? free1 : free0;
            const bool endFree = fromTop ? free0 : free1;
            const double whole = t1 - t0;
            if (spec.length > whole + 1e-6) {
                return failed("kernel.thread.length",
                              "The thread is " + mm(spec.length) + " mm long, but the face is only " +
                                  mm(whole) + " mm long. Make it shorter, or 0 for the whole face.");
            }
            const double L = spec.length > 0 ? spec.length : whole;
            // Along the thread from its start: where the groove's middle begins and ends.
            const double begin = startFree ? -P : P;
            const double finish = L < whole - 1e-6 ? L : endFree ? L + P : L - P;
            if (!(finish - begin >= P)) {
                return failed(
                    "kernel.thread.length",
                    "The face is too short for a thread " + mm(P) +
                        " mm a turn: it needs at least a turn, and a turn more at each shoulder. Make the "
                        "face longer.");
            }

            // The groove's shape, in the plane through the axis, at its start:
            // (distance from the axis, distance along the thread) for each corner.
            const double H = std::sqrt(3.0) / 2 * P;
            const double slope = std::tan(std::numbers::pi / 6);  // each flank leans 30 degrees
            // A ring along the thread, fused with the groove: it turns a shaft down, or
            // opens a hole up, by the fit; with no fit, its face lies on the round
            // face itself. Either way the cut meets the round face as the same
            // cylinder, never crossing the groove's sloped flanks, which OCCT's
            // Booleans can miss (they leave the body as it was).
            double ringIn = 0, ringOut = 0;
            // The groove's outline, round from its first point: an arc's middle is
            // marked, its ends are the points before and after it.
            struct Corner {
                double r, z;
                bool arcMiddle = false;
            };
            std::vector<Corner> outline;
            const double e = inside ? std::min(0.5 * P, R / 2) : 0.5 * P;
            if (spec.profile == ThreadProfile::Iso) {
                if (!inside) {
                    const double top = D / 2 - f;  // the thread's outside, after the fit
                    const double root = top - 5 * H / 8;
                    const double lift = 0.05 * P;  // corners just off the face, never on it
                    const double wide = P / 8 + slope * (5 * H / 8 + lift);
                    outline = {{root, -P / 8}, {root, P / 8},  {top + lift, wide},
                               {R + e, wide},  {R + e, -wide}, {top + lift, -wide}};
                } else {
                    const double major = D / 2 + f;  // the hole's thread's outside, after the fit
                    const double minor = major - 5 * H / 8;
                    outline = {{major, -P / 16},   {major, P / 16},     {minor, 3 * P / 8},
                               {R - e, 3 * P / 8}, {R - e, -3 * P / 8}, {minor, -3 * P / 8}};
                }
            } else {
                // Square and round: half the pitch deep, measured as u from the ridges'
                // tips (the thread's outside, or a hole's wall after the fit) in to the
                // groove's bottom, and out past the round face into the air.
                const double crest = inside ? R + f : D / 2 - f;
                const double sign = inside ? 1 : -1;  // u's way, as a distance from the axis
                const double air = (inside ? R - e : R + e);
                const auto deep = [&](double u, double z, bool middle = false) {
                    return Corner{crest + sign * u, z, middle};
                };
                const double outside = (air - crest) * sign;  // u at the air end
                if (spec.profile == ThreadProfile::Square) {
                    outline = {deep(P / 2, -P / 4), deep(P / 2, P / 4), deep(outside, P / 4),
                               deep(outside, -P / 4)};
                } else {
                    // The bottom a half circle P/4 across; each ridge's edge rounded P/8,
                    // ending just short of the tips (never on the round face).
                    const double c = 0.05 * P, k = std::sqrt(0.5) * P / 8;
                    outline = {deep(P / 4, -P / 4),
                               deep(P / 2, 0, true),
                               deep(P / 4, P / 4),
                               deep(P / 8 + c, P / 4),
                               deep(P / 8 + c - k, 3 * P / 8 - k, true),
                               deep(c, 3 * P / 8),
                               deep(outside, 3 * P / 8),
                               deep(outside, -3 * P / 8),
                               deep(c, -3 * P / 8),
                               deep(P / 8 + c - k, -3 * P / 8 + k, true),
                               deep(P / 8 + c, -P / 4)};
                }
            }
            if (!inside) {
                ringIn = D / 2 - f;
                ringOut = R + e / 2;
            } else {
                ringIn = R - e / 2;
                ringOut = R + f;
            }
            const gp_Vec ahead = gp_Vec(axis) * way;
            const auto point = [&](double r, double z) {
                return gp_Pnt(base.XYZ() + axis.XYZ() * start + ahead.XYZ() * z + out.XYZ() * r);
            };
            BRepBuilderAPI_MakeWire edges;
            for (std::size_t i = 0; i < outline.size();) {
                const auto next = [&](std::size_t k) { return outline[k % outline.size()]; };
                const Corner& from = outline[i];
                if (next(i + 1).arcMiddle) {
                    const Corner& via = next(i + 1);
                    const Corner& to = next(i + 2);
                    edges.Add(BRepBuilderAPI_MakeEdge(GC_MakeArcOfCircle(point(from.r, from.z + begin),
                                                                         point(via.r, via.z + begin),
                                                                         point(to.r, to.z + begin))
                                                          .Value())
                                  .Edge());
                    i += 2;
                } else {
                    const Corner& to = next(i + 1);
                    edges.Add(
                        BRepBuilderAPI_MakeEdge(point(from.r, from.z + begin), point(to.r, to.z + begin))
                            .Edge());
                    i += 1;
                }
            }
            if (!edges.IsDone())
                return failed("kernel.thread.failed", "The thread's shape couldn't be made.");
            BRepBuilderAPI_MakeFace profile(edges.Wire(), Standard_True);
            if (!profile.IsDone())
                return failed("kernel.thread.failed", "The thread's shape couldn't be made.");
            const gp_Pnt onAxis(base.XYZ() + axis.XYZ() * start);
            Helix helix;
            helix.point = {onAxis.X(), onAxis.Y(), onAxis.Z()};
            helix.direction = {ahead.X(), ahead.Y(), ahead.Z()};
            helix.pitch = P;
            helix.turns = (finish - begin) / P;
            helix.leftHanded = spec.leftHanded;
            const auto groove = helixSweep(wrap(profile.Face()), helix, false);
            if (!groove.ok()) {
                return failed("kernel.thread.failed",
                              "The thread's groove couldn't be made. The body is left as it was.");
            }
            TopoDS_Shape tool = *unwrap(groove.shape);
            {
                // The ring, along the thread.
                const double from = std::min(begin, finish) - P / 2, to = std::max(begin, finish) + P / 2;
                // Past a free end by half a turn; elsewhere a quarter turn past the groove's
                // end (never at it, where their ends would meet in one plane), but short of a
                // shoulder.
                const double lo = startFree ? from : begin - P / 4;
                const double hi = endFree && !(L < whole - 1e-6)
                                      ? to
                                      : std::min(finish + P / 4, endFree ? to : whole - P / 4);
                const gp_Ax2 place(point(0, lo), gp_Dir(ahead), out);
                const TopoDS_Shape big = BRepPrimAPI_MakeCylinder(place, ringOut, hi - lo).Shape();
                const TopoDS_Shape small = BRepPrimAPI_MakeCylinder(place, ringIn, hi - lo).Shape();
                const TopoDS_Shape ring = BRepAlgoAPI_Cut(big, small).Shape();
                BRepAlgoAPI_Fuse both(tool, ring);
                if (!both.IsDone()) return failed("kernel.thread.failed", "The thread couldn't be cut.");
                tool = both.Shape();
            }

            BRepAlgoAPI_Cut cut;
            buildApart(cut, *s, tool);
            const auto bad = [] {
                return failed(
                    "kernel.thread.failed",
                    "The thread couldn't be cut into the body, so it's left as it was. Try a shorter "
                    "thread, or check the face is a plain shaft or hole.");
            };
            if (!cut.IsDone() || cut.Shape().IsNull()) return bad();
            TopoDS_Shape made = cut.Shape();
            int solids = 0;
            for (TopExp_Explorer ex(made, TopAbs_SOLID); ex.More(); ex.Next()) {
                made = ex.Current();
                ++solids;
            }
            if (solids != 1 || !BRepCheck_Analyzer(made).IsValid() || !(volumeOf(made) > 1e-9)) return bad();

            OpResult result{wrap(made), {}, {}};
            const Maps res(made);
            result.history.faces.resize(static_cast<std::size_t>(res.faces.Extent()));
            const auto mark = [&](const TopoDS_Shape& was, const Origin& o) {
                std::vector<TopoDS_Shape> now;
                if (res.faces.FindIndex(was) > 0) now.push_back(was);
                for (const auto& m : cut.Modified(was)) now.push_back(m);
                for (const auto& g : now) {
                    const int i = res.faces.FindIndex(g);
                    if (i > 0) result.history.faces[static_cast<std::size_t>(i - 1)] = {o};
                }
            };
            for (int i = 1; i <= in.faces.Extent(); ++i) mark(in.faces(i), {0, OriginKind::Face, i - 1});
            const Maps cutter(tool);
            for (int i = 1; i <= cutter.faces.Extent(); ++i)
                mark(cutter.faces(i), {1, OriginKind::Face, i - 1});
            return result;
        } catch (const Standard_Failure& e) {
            return failed("kernel.thread.failed",
                          "The thread couldn't be cut into the body, so it's left as it was.", describe(e));
        }
    }

    OpResult mirror(const ShapeHandle& shape, const Point3& point, const Vec3& normal) override {
        const TopoDS_Shape* s = unwrap(shape);
        if (!s) return failed("kernel.mirror.input", "Mirror needs a valid body.");
        if (normal.x * normal.x + normal.y * normal.y + normal.z * normal.z < 1e-18) {
            return failed(
                "kernel.mirror.plane",
                "The mirror's plane needs a direction square to it, not 0, 0, 0, like 1, 0, 0 for a "
                "plane facing x.");
        }
        try {
            gp_Trsf reflect;
            reflect.SetMirror(
                gp_Ax2(gp_Pnt(point.x, point.y, point.z), gp_Dir(normal.x, normal.y, normal.z)));
            BRepBuilderAPI_Transform mk(*s, reflect, Standard_True);
            if (!mk.IsDone() || !BRepCheck_Analyzer(mk.Shape()).IsValid()) {
                return failed("kernel.mirror.failed", "The body could not be mirrored.");
            }
            OpResult out{wrap(mk.Shape()), {}, {}};
            traceFaces(mk, *s, 0, Maps(mk.Shape()), out.history);
            return out;
        } catch (const Standard_Failure& e) {
            return failed("kernel.mirror.failed", "The body could not be mirrored.", describe(e));
        }
    }

    OpResult shell(const ShapeHandle& shape, const std::vector<int>& faces, double thickness) override {
        const TopoDS_Shape* given = unwrap(shape);
        if (!given) return failed("kernel.shell.input", "Shell needs a valid body.");
        // OCCT's thick solid raises its input's tolerances: hollow out a copy (its own
        // faces and edges, in the same order, so face numbers and history hold), not
        // the body another thread may be reading (see buildApart()).
        const TopoDS_Shape own = ownCopy(*given);
        const TopoDS_Shape* s = &own;
        if (faces.empty()) {
            return failed("kernel.shell.faces",
                          "Shell needs at least one face to leave open, like the top of a box. Pick a face.");
        }
        if (!(thickness > 0)) {
            return failed("kernel.shell.thickness", "A shell needs walls thicker than 0 mm, like 2.");
        }
        try {
            const Maps in(*s);
            TopTools_ListOfShape open;
            for (const int f : faces) {
                if (f < 0 || f >= in.faces.Extent()) {
                    return failed("kernel.shell.face",
                                  "Shell uses a face that isn't on the body. Pick the faces again.");
                }
                open.Append(in.faces(f + 1));
            }
            BRepOffsetAPI_MakeThickSolid mk;
            mk.MakeThickSolidByJoin(*s, open, -thickness, 1e-6);
            mk.Build();
            if (!mk.IsDone() || mk.Shape().IsNull() || !BRepCheck_Analyzer(mk.Shape()).IsValid()) {
                return failed("kernel.shell.failed",
                              "The body couldn't be hollowed out: walls that thick may not fit inside it. "
                              "Try thinner ones.");
            }
            const auto tooThick = [] {
                return failed("kernel.shell.failed",
                              "The body couldn't be hollowed out: walls that thick may not fit inside it. "
                              "Try thinner ones.");
            };
            OpResult out{wrap(mk.Shape()), {}, {}};
            const Maps result(mk.Shape());
            traceFaces(mk, *s, 0, result, out.history);
            // Inside walls are made from the faces they're the inside of: tell them apart.
            std::vector<int> insides;  // result face numbers, from 1
            for (int i = 1; i <= in.faces.Extent(); ++i) {
                const TopoDS_Shape& f = in.faces(i);
                for (TopTools_ListIteratorOfListOfShape it(mk.Generated(f)); it.More(); it.Next()) {
                    const int at = result.faces.FindIndex(it.Value());
                    if (at > 0 && !result.faces(at).IsSame(f)) {
                        out.history.faces[static_cast<std::size_t>(at - 1)] = {
                            {0, OriginKind::Inside, i - 1}};
                        insides.push_back(at);
                        // Each wall must be the thickness from the face it's the inside of.
                        BRepExtrema_DistShapeShape gap(f, result.faces(at));
                        if (!gap.IsDone() || std::abs(gap.Value() - thickness) > 1e-4) return tooThick();
                    }
                }
            }
            // Walls too thick to fit cross each other, and OCCT (7.9, at least) can still give a valid
            // solid. In a real shell, every point of an inside wall is at least the thickness from every
            // outside face that isn't open, and the body gets smaller.
            if (insides.empty() || volumeOf(mk.Shape()) >= volumeOf(*s) - 1e-9) return tooThick();
            for (int i = 1; i <= in.faces.Extent(); ++i) {
                if (open.Contains(in.faces(i))) continue;
                Bnd_Box outside;
                BRepBndLib::Add(in.faces(i), outside);
                for (const int at : insides) {
                    Bnd_Box wall;
                    BRepBndLib::Add(result.faces(at), wall);
                    if (outside.Distance(wall) > thickness) continue;  // too far apart to matter
                    BRepExtrema_DistShapeShape gap(in.faces(i), result.faces(at));
                    if (!gap.IsDone() || gap.Value() < thickness - 1e-4) return tooThick();
                }
            }
            return out;
        } catch (const Standard_Failure& e) {
            return failed("kernel.shell.failed",
                          "The body couldn't be hollowed out: walls that thick may not fit inside it. Try "
                          "thinner ones.",
                          describe(e));
        }
    }

    OpResult boolean(BoolOp op, const ShapeHandle& a, const ShapeHandle& b) override {
        const TopoDS_Shape* sa = unwrap(a);
        const TopoDS_Shape* sb = unwrap(b);
        if (!sa || !sb) {
            return failed("kernel.boolean.input", "A Boolean needs two valid bodies.");
        }
        try {
            auto run = [&](BRepAlgoAPI_BooleanOperation& alg) -> OpResult {
                if (!alg.IsDone() || alg.Shape().IsNull()) {
                    return failed(
                        "kernel.boolean.failed",
                        "These bodies could not be combined. Check that they overlap and are closed solids.");
                }
                OpResult out{wrap(alg.Shape()), {}, {}};
                const Maps result(alg.Shape());
                traceFaces(alg, *sa, 0, result, out.history);
                traceFaces(alg, *sb, 1, result, out.history);
                return out;
            };
            switch (op) {
                case BoolOp::Union: {
                    BRepAlgoAPI_Fuse alg;
                    buildApart(alg, *sa, *sb);
                    return run(alg);
                }
                case BoolOp::Cut: {
                    BRepAlgoAPI_Cut alg;
                    buildApart(alg, *sa, *sb);
                    return run(alg);
                }
                case BoolOp::Intersect: {
                    BRepAlgoAPI_Common alg;
                    buildApart(alg, *sa, *sb);
                    return run(alg);
                }
            }
            return failed("kernel.boolean.failed", "These bodies could not be combined.");
        } catch (const Standard_Failure& e) {
            return failed("kernel.boolean.failed", "These bodies could not be combined.", describe(e));
        }
    }

    OpResult unite(const std::vector<ShapeHandle>& shapes) override {
        std::vector<const TopoDS_Shape*> in;
        for (const auto& h : shapes) {
            const TopoDS_Shape* s = unwrap(h);
            if (!s)
                return failed("kernel.unite.input", "Joining shapes needs every one of them to be valid.");
            in.push_back(s);
        }
        if (in.empty()) return failed("kernel.unite.input", "Joining shapes needs at least one shape.");
        try {
            if (in.size() == 1) {
                // Nothing to join: the shape itself, each face from itself.
                OpResult out{shapes.front(), {}, {}};
                const Maps result(*in.front());
                for (int i = 0; i < result.faces.Extent(); ++i)
                    out.history.faces.push_back({{0, OriginKind::Face, i}});
                return out;
            }
            // One fuse with every shape: the first as its argument, the rest as tools.
            TopTools_ListOfShape arguments, tools;
            arguments.Append(*in.front());
            for (std::size_t i = 1; i < in.size(); ++i) tools.Append(*in[i]);
            BRepAlgoAPI_Fuse alg;
            alg.SetArguments(arguments);
            alg.SetTools(tools);
            alg.SetNonDestructive(Standard_True);  // as buildApart()
            alg.Build();
            if (!alg.IsDone() || alg.Shape().IsNull()) {
                return failed("kernel.unite.failed",
                              "These shapes could not be joined. Check that each is a closed solid.");
            }
            OpResult out{wrap(alg.Shape()), {}, {}};
            const Maps result(alg.Shape());
            for (std::size_t i = 0; i < in.size(); ++i)
                traceFaces(alg, *in[i], static_cast<int>(i), result, out.history);
            return out;
        } catch (const Standard_Failure& e) {
            return failed("kernel.unite.failed", "These shapes could not be joined.", describe(e));
        }
    }

    Box3 bounds(const ShapeHandle& h) const override {
        Box3 out;
        const TopoDS_Shape* s = unwrap(h);
        if (!s) return out;
        Bnd_Box box;
        // Tight bounds from the exact geometry, without tolerance padding.
        BRepBndLib::AddOptimal(*s, box, Standard_False, Standard_False);
        if (box.IsVoid()) return out;
        double x0, y0, z0, x1, y1, z1;
        box.Get(x0, y0, z0, x1, y1, z1);
        out.min = {x0, y0, z0};
        out.max = {x1, y1, z1};
        return out;
    }

    MassProps massProps(const ShapeHandle& h) const override {
        const TopoDS_Shape* placed = unwrap(h);
        if (!placed) return {};
        // Measured where the body's own geometry is, then moved to where it's placed:
        // a moved body shares its faces with the original (transform() places, it
        // doesn't copy), so it's measured once. The same for every body, so the
        // numbers don't depend on what was measured before.
        const TopoDS_Shape local = placed->Located(TopLoc_Location());
        MassProps out;
        {
            std::lock_guard<std::mutex> lock(massMutex_);
            for (const auto& m : measured_) {
                if (m.shape.IsEqual(local)) {
                    out = m.props;
                    break;
                }
            }
        }
        if (out.volume == 0 && out.area == 0) {
            out = measure(local);
            std::lock_guard<std::mutex> lock(massMutex_);
            if (measured_.size() >= kMeasuredKept) measured_.erase(measured_.begin());  // the oldest
            measured_.push_back({local, out});
        }
        const gp_Pnt c = gp_Pnt(out.centerOfMass.x, out.centerOfMass.y, out.centerOfMass.z)
                             .Transformed(placed->Location().Transformation());
        out.centerOfMass = {c.X(), c.Y(), c.Z()};
        return out;
    }

    // Volume, area and center of mass, measured.
    static MassProps measure(const TopoDS_Shape& shape) {
        MassProps out;
        const TopoDS_Shape* s = &shape;
        // Integrated to a relative error of 1e-9 (volumes by Gauss-Kronrod): OCCT's quick default
        // is exact for flat and round faces, but off by up to 1e-3 on free-form
        // (spline) ones, like a solid with a closed spline hole.
        GProp_GProps vol;
        // The quick way when every face is flat or round (exact, and much faster on
        // parts with thousands of faces, like imported meshes).
        bool freeForm = false;
        for (TopExp_Explorer ex(*s, TopAbs_FACE); ex.More() && !freeForm; ex.Next())
            freeForm = !plainFace(TopoDS::Face(ex.Current()));
        if (freeForm)
            BRepGProp::VolumePropertiesGK(*s, vol, 1e-9);
        else
            BRepGProp::VolumeProperties(*s, vol);
        // Areas face by face. OCCT's surface integration is exact for flat and
        // round faces, but on free-form ones it uses a fixed number of points per
        // knot span (or all of a swept surface at once), which misses kinks and
        // sudden bends: 1% off on an extruded degree 1 spline, 1e-4 on a weighted
        // one, even asked for 1e-12. So a free-form face is measured as a copy cut
        // into B-spline pieces 8 times shorter, the same shape, which comes out
        // right to 1e-9. Only the measuring copy changes.
        double area = 0;
        TopTools_IndexedMapOfShape faces;
        TopExp::MapShapes(*s, TopAbs_FACE, faces);
        for (int i = 1; i <= faces.Extent(); ++i) {
            const TopoDS_Face& face = TopoDS::Face(faces(i));
            const auto type = BRepAdaptor_Surface(face, Standard_False).GetType();
            const bool exact = type == GeomAbs_Plane || type == GeomAbs_Cylinder || type == GeomAbs_Cone ||
                               type == GeomAbs_Sphere || type == GeomAbs_Torus;
            GProp_GProps surf;
            if (type == GeomAbs_Plane && plainFace(face))
                BRepGProp::SurfaceProperties(face, surf);  // exact, and quick for parts with many flat faces
            else
                BRepGProp::SurfaceProperties(exact ? TopoDS_Shape(face) : finelySplit(face), surf, 1e-9);
            area += surf.Mass();
        }
        gp_Pnt c = vol.CentreOfMass();
        out.volume = vol.Mass();
        out.area = area;
        out.centerOfMass = {c.X(), c.Y(), c.Z()};
        return out;
    }

    Topology topology(const ShapeHandle& h) const override {
        Topology out;
        const TopoDS_Shape* s = unwrap(h);
        if (!s) return out;
        auto count = [s](TopAbs_ShapeEnum type) {
            TopTools_IndexedMapOfShape map;
            TopExp::MapShapes(*s, type, map);
            return map.Extent();
        };
        out.solids = count(TopAbs_SOLID);
        out.shells = count(TopAbs_SHELL);
        out.faces = count(TopAbs_FACE);
        out.edges = count(TopAbs_EDGE);
        out.vertices = count(TopAbs_VERTEX);
        return out;
    }

    Diagnostics validate(const ShapeHandle& h) const override {
        const TopoDS_Shape* s = unwrap(h);
        if (!s) return {error("shape.missing", "There is no body to check.")};
        Diagnostics out;
        try {
            BRepCheck_Analyzer analyzer(*s);
            if (!analyzer.IsValid()) {
                out.push_back(error("shape.invalid",
                                    "This body has a geometry problem. Try undoing the last step or "
                                    "changing its sizes slightly."));
            }
            if (topology(h).solids == 0) {
                out.push_back(error("shape.not_solid", "This is not a solid body, so it has no inside."));
            }
            for (TopExp_Explorer ex(*s, TopAbs_SHELL); ex.More(); ex.Next()) {
                if (!BRep_Tool::IsClosed(ex.Current())) {
                    out.push_back(
                        error("shape.open", "This body has a gap in its surface, so it is not watertight."));
                    break;
                }
            }
        } catch (const Standard_Failure& e) {
            out.push_back(error("shape.check_failed", "The body could not be checked.", describe(e)));
        }
        return out;
    }

    Mesh tessellate(const ShapeHandle& h, const MeshQuality& q) const override {
        Mesh mesh;
        const TopoDS_Shape* given = unwrap(h);
        if (!given) return mesh;
        const TopoDS_Shape copy = ownCopy(*given);
        const TopoDS_Shape* s = &copy;
        BRepMesh_IncrementalMesh mesher(*s, q.linearDeflection, Standard_False, q.angularDeflection);
        for (TopExp_Explorer ex(*s, TopAbs_FACE); ex.More(); ex.Next()) {
            const TopoDS_Face& face = TopoDS::Face(ex.Current());
            TopLoc_Location loc;
            Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, loc);
            if (tri.IsNull()) continue;
            const gp_Trsf trsf = loc.Transformation();
            const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
            for (Standard_Integer i = 1; i <= tri->NbNodes(); ++i) {
                gp_Pnt p = tri->Node(i).Transformed(trsf);
                mesh.vertices.push_back(
                    {static_cast<float>(p.X()), static_cast<float>(p.Y()), static_cast<float>(p.Z())});
            }
            const bool reversed = face.Orientation() == TopAbs_REVERSED;
            for (Standard_Integer i = 1; i <= tri->NbTriangles(); ++i) {
                Standard_Integer n1, n2, n3;
                tri->Triangle(i).Get(n1, n2, n3);
                if (reversed) std::swap(n2, n3);
                mesh.triangles.push_back({base + static_cast<std::uint32_t>(n1 - 1),
                                          base + static_cast<std::uint32_t>(n2 - 1),
                                          base + static_cast<std::uint32_t>(n3 - 1)});
            }
        }
        return mesh;
    }

    Diagnostics exportFile(const ShapeHandle& h, ExportFormat format,
                           const std::filesystem::path& path) const override {
        const TopoDS_Shape* s = unwrap(h);
        if (!s) return {error("export.input", "There is no body to export.")};
        const std::string file = utf8(path);
        try {
            switch (format) {
                case ExportFormat::Stl: {
                    const TopoDS_Shape copy = ownCopy(*s);
                    BRepMesh_IncrementalMesh mesher(copy, 0.05, Standard_False, 0.35);
                    StlAPI_Writer writer;
                    writer.ASCIIMode() = Standard_False;
                    if (!writer.Write(copy, file.c_str())) {
                        return {error("export.stl.failed", "The STL file could not be written.", file)};
                    }
                    return {};
                }
                case ExportFormat::Step: {
                    STEPControl_Writer writer;
                    if (writer.Transfer(*s, STEPControl_AsIs) != IFSelect_RetDone ||
                        writer.Write(file.c_str()) != IFSelect_RetDone) {
                        return {error("export.step.failed", "The STEP file could not be written.", file)};
                    }
                    return {};
                }
            }
        } catch (const Standard_Failure& e) {
            return {error("export.failed", "The file could not be exported.", describe(e))};
        }
        return {error("export.format", "That file type is not supported.")};
    }

    Diagnostics exportStepAssembly(const StepAssembly& assembly,
                                   const std::filesystem::path& path) const override {
        const auto named = [](const TDF_Label& label, const std::string& name) {
            TDataStd_Name::Set(label, TCollection_ExtendedString(name.c_str(), Standard_True));  // UTF-8
        };
        // OCCT's STEP writer keeps settings for the whole program: one at a time.
        std::lock_guard<std::mutex> lock(stepSettings());
        Handle(XCAFApp_Application) app = XCAFApp_Application::GetApplication();
        Handle(TDocStd_Document) doc;
        try {
            app->NewDocument("MDTV-XCAF", doc);
            Handle(XCAFDoc_ShapeTool) shapes = XCAFDoc_DocumentTool::ShapeTool(doc->Main());
            Handle(XCAFDoc_ColorTool) colors = XCAFDoc_DocumentTool::ColorTool(doc->Main());
            const auto color = [&](const TDF_Label& label, const StepBody& body) {
                if (!body.color) return;
                const auto& c = *body.color;
                colors->SetColor(label,
                                 Quantity_Color(c[0] / 255.0, c[1] / 255.0, c[2] / 255.0, Quantity_TOC_sRGB),
                                 XCAFDoc_ColorSurf);
            };

            // Each part once: its one body, or a small assembly of its bodies.
            std::vector<TDF_Label> parts(assembly.parts.size());
            for (std::size_t i = 0; i < assembly.parts.size(); ++i) {
                const auto& part = assembly.parts[i];
                std::vector<const StepBody*> bodies;
                for (const auto& b : part.bodies)
                    if (unwrap(b.shape)) bodies.push_back(&b);
                if (bodies.empty()) continue;
                if (bodies.size() == 1) {
                    parts[i] = shapes->AddShape(*unwrap(bodies.front()->shape), Standard_False);
                    color(parts[i], *bodies.front());
                } else {
                    parts[i] = shapes->NewShape();
                    for (const auto* b : bodies) {
                        const TDF_Label body = shapes->AddShape(*unwrap(b->shape), Standard_False);
                        named(body, b->name);
                        color(body, *b);
                        named(shapes->AddComponent(parts[i], body, TopLoc_Location()), b->name);
                    }
                }
                named(parts[i], part.name);
            }

            // The assembly: a placed, named copy of a part for each component.
            const TDF_Label top = shapes->NewShape();
            named(top, assembly.name);
            int placed = 0;
            for (const auto& copy : assembly.copies) {
                if (copy.part >= parts.size())
                    return {error("export.step.part", "A component uses a part that isn't in the assembly.",
                                  copy.name)};
                if (parts[copy.part].IsNull()) continue;  // a part with no body yet
                const auto& p = copy.at;
                const auto y = yAxisOf(p);
                gp_Trsf move;  // the part's own x, y and z to the component's, then its origin
                move.SetValues(p.xAxis.x, y.x, p.zAxis.x, p.origin.x, p.xAxis.y, y.y, p.zAxis.y, p.origin.y,
                               p.xAxis.z, y.z, p.zAxis.z, p.origin.z);
                const TDF_Label component =
                    shapes->AddComponent(top, parts[copy.part], TopLoc_Location(move));
                named(component, copy.name);
                ++placed;
            }
            if (placed == 0) {
                app->Close(doc);
                return {
                    error("export.step.empty", "There's nothing to export: no component has a body yet.")};
            }
            shapes->UpdateAssemblies();

            Interface_Static::SetCVal("write.step.unit", "MM");
            STEPCAFControl_Writer writer;
            writer.SetNameMode(Standard_True);
            writer.SetColorMode(Standard_True);
            const std::string file = utf8(path);
            const bool ok =
                writer.Transfer(doc, STEPControl_AsIs) && writer.Write(file.c_str()) == IFSelect_RetDone;
            app->Close(doc);
            if (!ok || !numberCopies(path))
                return {error("export.step.failed", "The STEP file could not be written.", file)};
            return {};
        } catch (const Standard_Failure& e) {
            if (!doc.IsNull()) app->Close(doc);
            return {error("export.failed", "The file could not be exported.", describe(e))};
        }
    }

    using IKernel::project;
    ProjectedView project(const std::vector<ShapeHandle>& handles, const ViewDirection& look,
                          const ProjectOptions& options) const override {
        std::vector<TopoDS_Shape> shapes;
        for (const auto& h : handles) {
            const TopoDS_Shape* s = unwrap(h);
            if (!s) {
                ProjectedView out;
                out.issues.push_back(error("project.input", "There is no body to draw a view of."));
                return out;
            }
            shapes.push_back(*s);
        }
        // A drawing is laid out again after every change, a size added or a view
        // moved too, with the bodies just as they were: hidden lines take a while
        // (seconds for 200 components), so views drawn lately are kept.
        auto same = [&](const Projected& p) {
            if (p.shapes.size() != shapes.size() || p.options.hidden != options.hidden ||
                p.options.smooth != options.smooth || p.options.tolerance != options.tolerance ||
                !equal(p.look.look, look.look) || !equal(p.look.up, look.up))
                return false;
            for (std::size_t i = 0; i < shapes.size(); ++i)
                if (!samePlaced(p.shapes[i], shapes[i])) return false;
            return true;
        };
        {
            std::lock_guard lock(projectMutex_);
            for (const auto& p : projected_)
                if (same(p)) return p.view;
        }
        auto view = occt::project(shapes, look, options);  // outside the lock: it takes a while
        std::lock_guard lock(projectMutex_);
        if (std::none_of(projected_.begin(), projected_.end(), same)) {
            if (projected_.size() >= kProjectedKept) projected_.erase(projected_.begin());  // the oldest
            projected_.push_back({std::move(shapes), look, options, view});
        }
        return view;
    }

    Closest distance(const ElementOf& a, const ElementOf& b) const override {
        Closest out;
        auto part = [&](const ElementOf& e, TopoDS_Shape& into) {
            const TopoDS_Shape* s = unwrap(e.shape);
            if (!s) {
                out.issues.push_back(error("shape.missing", "There is no body to measure."));
                return false;
            }
            const auto type = e.kind == TopoKind::Face   ? TopAbs_FACE
                              : e.kind == TopoKind::Edge ? TopAbs_EDGE
                                                         : TopAbs_VERTEX;
            TopTools_IndexedMapOfShape map;
            TopExp::MapShapes(*s, type, map);
            if (e.index < 0 || e.index >= map.Extent()) {
                out.issues.push_back(
                    error("measure.no_element", "That face, edge or point isn't on the body."));
                return false;
            }
            into = map(e.index + 1);
            return true;
        };
        try {
            TopoDS_Shape sa, sb;
            if (!part(a, sa) || !part(b, sb)) return out;
            BRepExtrema_DistShapeShape gap(sa, sb);
            if (!gap.IsDone() || gap.NbSolution() < 1) {
                out.issues.push_back(error("measure.failed", "The distance couldn't be worked out."));
                return out;
            }
            // Of several nearest pairs, the first in OCCT's order: the same every time.
            out.distance = gap.Value();
            out.onA = point(gap.PointOnShape1(1));
            out.onB = point(gap.PointOnShape2(1));
        } catch (const Standard_Failure& e) {
            out = Closest{};
            out.issues.push_back(
                error("measure.failed", "The distance couldn't be worked out (" + describe(e) + ")."));
        }
        return out;
    }

    OpResult importStep(std::string_view text) override {
        const auto unreadable = [](std::string detail) {
            return failed("import.step.unreadable",
                          "This isn't a STEP file SketchBillet can read. Export the part from the other "
                          "program again, as STEP (AP203, AP214 or AP242).",
                          std::move(detail));
        };
        if (text.find("ISO-10303-21") == std::string_view::npos) return unreadable("no ISO-10303-21 header");
        // OCCT's STEP reader keeps settings for the whole program: one at a time.
        std::lock_guard<std::mutex> lock(stepSettings());
        try {
            Interface_Static::SetCVal("xstep.cascade.unit", "MM");  // whatever the file's unit, in mm
            STEPControl_Reader reader;
            std::istringstream in{std::string(text)};
            if (reader.ReadStream("import.step", in) != IFSelect_RetDone)
                return unreadable("ReadStream failed");
            reader.TransferRoots();
            const TopoDS_Shape all = reader.OneShape();
            if (all.IsNull()) {
                return failed("import.step.no_solid",
                              "This STEP file has no part in it. Check it's the right file, and export the "
                              "part again from the other program.");
            }
            // Mend small problems (gaps, wrong-way faces), as most CAD programs do on import.
            ShapeFix_Shape fix(all);
            fix.Perform();
            const TopoDS_Shape fixed = fix.Shape();

            // Its solids; a closed surface with no solid is made into one.
            BRep_Builder builder;
            TopoDS_Compound solids;
            builder.MakeCompound(solids);
            int count = 0;
            for (TopExp_Explorer ex(fixed, TopAbs_SOLID); ex.More(); ex.Next(), ++count)
                builder.Add(solids, ex.Current());
            for (TopExp_Explorer ex(fixed, TopAbs_SHELL, TopAbs_SOLID); ex.More(); ex.Next()) {
                if (!BRep_Tool::IsClosed(ex.Current())) continue;
                ShapeFix_Solid outward;  // a solid with its faces facing out
                builder.Add(solids, outward.SolidFromShell(TopoDS::Shell(ex.Current())));
                ++count;
            }
            if (count == 0) {
                return failed("import.step.no_solid",
                              "This STEP file has surfaces but no solid part, so it has no inside to print "
                              "or cut. Export it from the other program as a solid body.");
            }
            if (count == 1) {
                TopExp_Explorer one(solids, TopAbs_SOLID);
                return {wrap(one.Current()), {}, {}};
            }
            return {wrap(solids), {}, {}};
        } catch (const Standard_Failure& e) {
            return unreadable(describe(e));
        }
    }

    OpResult solidFromMesh(const Mesh& mesh) override {
        const auto edges = checkEdges(mesh);
        if (!edges.closed()) {
            const int gaps = edges.open + edges.crowded;
            return failed("import.mesh.open",
                          "This mesh has " + std::to_string(gaps) + (gaps == 1 ? " edge" : " edges") +
                              " with a gap or an overlap, so it has no clear inside. Repair it first (most "
                              "slicers have a Repair button), and export it again.");
        }
        try {
            // One vertex for each point, one edge for each pair of points a triangle
            // joins (shared by the two triangles beside it), one flat face for each
            // triangle: a closed shell with no sewing needed.
            std::vector<TopoDS_Vertex> points;
            points.reserve(mesh.vertices.size());
            for (const auto& v : mesh.vertices)
                points.push_back(BRepBuilderAPI_MakeVertex(gp_Pnt(v[0], v[1], v[2])).Vertex());
            std::map<std::pair<std::uint32_t, std::uint32_t>, TopoDS_Edge> lines;
            auto lineFor = [&](std::uint32_t a, std::uint32_t b) {
                const auto key = std::minmax(a, b);
                auto it = lines.find(key);
                if (it == lines.end())
                    it = lines
                             .emplace(key,
                                      BRepBuilderAPI_MakeEdge(points[key.first], points[key.second]).Edge())
                             .first;
                // The edge runs from the smaller number: reversed when the triangle goes the other way.
                return a < b ? it->second : TopoDS::Edge(it->second.Reversed());
            };
            // Pieces that don't touch (two parts in one file) are solids of their own:
            // triangles sharing an edge are in the same piece.
            std::vector<std::uint32_t> piece(mesh.vertices.size());
            for (std::uint32_t i = 0; i < piece.size(); ++i) piece[i] = i;
            std::function<std::uint32_t(std::uint32_t)> root = [&](std::uint32_t i) {
                while (piece[i] != i) i = piece[i] = piece[piece[i]];
                return i;
            };
            for (const auto& t : mesh.triangles) {
                piece[root(t[1])] = root(t[0]);
                piece[root(t[2])] = root(t[0]);
            }
            BRep_Builder builder;
            std::map<std::uint32_t, TopoDS_Shell> shells;  // by piece, in order: the same every time
            for (const auto& t : mesh.triangles) {
                const auto& a = mesh.vertices[t[0]];
                const auto& b = mesh.vertices[t[1]];
                const auto& c = mesh.vertices[t[2]];
                const gp_Vec ab(b[0] - a[0], b[1] - a[1], b[2] - a[2]),
                    ac(c[0] - a[0], c[1] - a[1], c[2] - a[2]);
                const gp_Vec n = ab.Crossed(ac);
                if (n.Magnitude() < 1e-12) {
                    return failed(
                        "import.mesh.failed",
                        "This mesh has a triangle with no area (its corners are in a line). Repair it "
                        "first (most slicers have a Repair button), and export it again.");
                }
                BRepBuilderAPI_MakeWire wire;
                wire.Add(lineFor(t[0], t[1]));
                wire.Add(lineFor(t[1], t[2]));
                wire.Add(lineFor(t[2], t[0]));
                const gp_Pln plane(gp_Pnt(a[0], a[1], a[2]), gp_Dir(n));
                BRepBuilderAPI_MakeFace face(plane, wire.Wire(), Standard_True);
                if (!face.IsDone())
                    return failed("import.mesh.failed",
                                  "A triangle of this mesh couldn't be made into a face.");
                // Store each edge's place on the face's plane now, instead of every later
                // step working it out again (what makes big meshes slow).
                TopTools_ListOfShape faceEdges;
                for (TopExp_Explorer ex(face.Face(), TopAbs_EDGE); ex.More(); ex.Next())
                    faceEdges.Append(ex.Current());
                BRepLib::BuildPCurveForEdgesOnPlane(faceEdges, face.Face());
                auto [it, made] = shells.try_emplace(root(t[0]));
                if (made) builder.MakeShell(it->second);
                builder.Add(it->second, face.Face());
            }
            TopoDS_Compound all;
            builder.MakeCompound(all);
            for (auto& [key, shell] : shells) {
                shell.Closed(Standard_True);
                TopoDS_Solid solid;
                builder.MakeSolid(solid);
                builder.Add(solid, shell);
                BRepLib::OrientClosedSolid(solid);
                builder.Add(all, solid);
            }
            const TopoDS_Shape solid =
                shells.size() == 1 ? TopoDS_Shape(TopoDS_Iterator(all).Value()) : TopoDS_Shape(all);
            // Triangles flat against each other become one face (a box's sides, say).
            ShapeUpgrade_UnifySameDomain unify(solid, Standard_True, Standard_True, Standard_False);
            unify.Build();
            // Built edge by shared edge from a closed mesh, so it's closed: no need to
            // check it face by face (slow on big meshes).
            return {wrap(unify.Shape()), {}, {}};
        } catch (const Standard_Failure& e) {
            return failed(
                "import.mesh.failed",
                "This mesh couldn't be made into a solid. Repair it first (most slicers have a Repair "
                "button), and export it again.",
                describe(e));
        }
    }

    Elements elements(const ShapeHandle& h) const override {
        Elements out;
        const TopoDS_Shape* s = unwrap(h);
        if (!s) return out;
        try {
            const Maps maps(*s);
            for (int i = 1; i <= maps.faces.Extent(); ++i)
                out.faces.push_back(measuredFace(TopoDS::Face(maps.faces(i))));
            TopTools_IndexedDataMapOfShapeListOfShape edgeToFaces;
            TopExp::MapShapesAndAncestors(*s, TopAbs_EDGE, TopAbs_FACE, edgeToFaces);
            for (int i = 1; i <= maps.edges.Extent(); ++i) {
                const TopoDS_Edge& e = TopoDS::Edge(maps.edges(i));
                out.edges.push_back(edgeInfo(e));
                const int at = edgeToFaces.FindIndex(e);
                out.edgeFaces.push_back(at > 0 ? numbersIn(edgeToFaces(at), maps.faces) : std::vector<int>{});
                TopTools_ListOfShape ends;
                TopoDS_Vertex v0, v1;
                TopExp::Vertices(e, v0, v1);
                if (!v0.IsNull()) ends.Append(v0);
                if (!v1.IsNull()) ends.Append(v1);
                out.edgeVertices.push_back(numbersIn(ends, maps.vertices));
            }
            for (int i = 1; i <= maps.vertices.Extent(); ++i) {
                ElementInfo v;
                v.geom = GeomKind::Point;
                v.center = point(BRep_Tool::Pnt(TopoDS::Vertex(maps.vertices(i))));
                out.vertices.push_back(v);
            }
        } catch (const Standard_Failure&) {
            return {};  // a shape OCCT can't measure has no elements to offer
        }
        return out;
    }

    OpResult fillet(const ShapeHandle& h, const std::vector<int>& edges, double radius) override {
        return blend<BRepFilletAPI_MakeFillet>(unwrap(h), edges, radius, "Fillet", "kernel.fillet");
    }

    OpResult chamfer(const ShapeHandle& h, const std::vector<int>& edges, double distance) override {
        return blend<BRepFilletAPI_MakeChamfer>(unwrap(h), edges, distance, "Chamfer", "kernel.chamfer");
    }
};

}  // namespace

const TopoDS_Shape* occtShape(const ShapeHandle& shape) {
    return unwrap(shape);
}

std::string occtFingerprint(const ShapeHandle& shape) {
    const TopoDS_Shape* s = unwrap(shape);
    if (!s) return {};
    std::ostringstream out;
    out.precision(17);
    TopTools_IndexedMapOfShape vertices, edges, faces;
    TopExp::MapShapes(*s, TopAbs_VERTEX, vertices);
    TopExp::MapShapes(*s, TopAbs_EDGE, edges);
    TopExp::MapShapes(*s, TopAbs_FACE, faces);
    for (int i = 1; i <= vertices.Extent(); ++i)
        out << "v" << BRep_Tool::Tolerance(TopoDS::Vertex(vertices(i))) << ";";
    for (int i = 1; i <= edges.Extent(); ++i) {
        const auto& tedge = *Handle(BRep_TEdge)::DownCast(edges(i).TShape());
        out << "e" << tedge.Tolerance() << "," << tedge.Curves().Size() << ";";
    }
    for (int i = 1; i <= faces.Extent(); ++i) {
        const TopoDS_Face& f = TopoDS::Face(faces(i));
        TopLoc_Location where;
        out << "f" << BRep_Tool::Tolerance(f) << "," << !BRep_Tool::Triangulation(f, where).IsNull() << ";";
    }
    return out.str();
}

std::unique_ptr<IKernel> makeOcctKernel() {
    return std::make_unique<OcctKernel>();
}

}  // namespace sb::kernel
