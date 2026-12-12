#include "sb/model/CommandRegistry.h"
#include "DrawingRegistry.h"

#include "sb/model/AssemblyCommands.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <limits>
#include <numbers>
#include <sstream>
#include <utility>

#include "sb/model/Commands.h"
#include "sb/model/ConstructionPlane.h"
#include "sb/model/Document.h"
#include "sb/model/Draft.h"
#include "sb/model/Formulas.h"
#include "sb/model/Holes.h"
#include "sb/model/Import.h"
#include "sb/model/Loft.h"
#include "sb/model/Mirror.h"
#include "sb/model/Pattern.h"
#include "sb/model/Rib.h"
#include "sb/model/Shell.h"
#include "sb/model/Sweep.h"
#include "sb/model/Thread.h"

namespace sb::model {

namespace {

// The line a Revolve turns about, or a Sweep's helix coils round, from its
// sketch: x or y (the sketch's axes), a line by name, or by default the
// sketch's only helper line, else y. Nothing, or why not.
std::optional<std::string> axisOf(const SketchFeature& sketch, const std::string& text, RevolveAxis& axis) {
    const auto& entities = sketch.sketch().entities;
    axis = {};
    if (text == "x" || text == "X") {
        axis.kind = RevolveAxis::Kind::X;
    } else if (text == "y" || text == "Y") {
        axis.kind = RevolveAxis::Kind::Y;
    } else if (!text.empty()) {
        const auto it = std::find_if(entities.begin(), entities.end(),
                                     [&](const sketch::Entity& e) { return e.name == text; });
        if (it == entities.end() || !std::holds_alternative<sketch::LineShape>(it->shape)) {
            return sketch.name() + " has no line called " + text +
                   ". Use x or y (the sketch's axes), or a line of the sketch, like axis=Line1.";
        }
        axis = {RevolveAxis::Kind::Line, it->id};
    } else {
        const sketch::Entity* helper = nullptr;
        int helpers = 0;
        for (const auto& e : entities) {
            if (e.construction && std::holds_alternative<sketch::LineShape>(e.shape)) {
                helper = &e;
                ++helpers;
            }
        }
        if (helpers == 1) axis = {RevolveAxis::Kind::Line, helper->id};
    }
    return std::nullopt;
}

// Checks the steps a Pattern or Mirror ("pattern", "mirror") repeats: holes, and
// extrudes and revolves that join or cut. One step that makes a body of its own
// (not a sketch) means its whole body instead. With steps and no body, the body is
// the one the last step's body became, following each later step that uses it.
// Gives a message for the student if a step can't be repeated.
std::optional<std::string> repeatableSteps(const Document& doc, std::vector<FeatureId>& steps,
                                           FeatureId& body, const std::string& verb) {
    const auto repeats = [&doc](const FeatureId& id) {
        const auto* f = doc.find(id);
        const auto* e = dynamic_cast<const ExtrudeFeature*>(f);
        const auto* r = dynamic_cast<const RevolveFeature*>(f);
        return (f && f->type() == FeatureType::Hole) || (e && e->operation() != ExtrudeOp::NewBody) ||
               (r && r->operation() != ExtrudeOp::NewBody);
    };
    if (steps.size() == 1 && body.isNil()) {
        const auto* f = doc.find(steps[0]);
        if (f && !repeats(steps[0]) && f->type() != FeatureType::Sketch) {
            body = steps[0];
            steps.clear();
            return std::nullopt;
        }
    }
    for (const auto& s : steps) {
        if (repeats(s)) continue;
        const auto* f = doc.find(s);
        return (f ? f->name() : std::string("A step")) + " can't be " +
               (verb == "mirror" ? "mirrored" : "repeated") + ": a " + verb +
               " of steps repeats holes, and extrudes and revolves that join or cut. For " +
               (verb == "mirror" ? "a mirror image" : "copies") + " of a whole body, use body= instead.";
    }
    if (!steps.empty() && body.isNil()) {
        std::size_t last = 0;
        for (std::size_t i = 0; i < doc.featureCount(); ++i)
            if (std::find(steps.begin(), steps.end(), doc.featureAt(i).id()) != steps.end()) last = i;
        body = doc.featureAt(last).id();
        for (std::size_t i = last + 1; i < doc.featureCount(); ++i) {
            const auto& f = doc.featureAt(i);
            const auto deps = f.dependencies();
            const auto refs = f.referenceInputs();
            if (std::find(deps.begin(), deps.end(), body) != deps.end() &&
                std::find(refs.begin(), refs.end(), body) == refs.end()) {
                body = f.id();
            }
        }
    }
    return std::nullopt;
}

Diagnostic error(std::string code, std::string message) {
    return {std::move(code), Severity::Error, std::move(message), {}};
}

const char* typeName(ArgType t) {
    switch (t) {
        case ArgType::Number:
            return "a number";
        case ArgType::Integer:
            return "a whole number";
        case ArgType::Bool:
            return "true or false";
        case ArgType::Text:
            return "text";
        case ArgType::Vec3:
            return "three numbers (x, y, z)";
        case ArgType::Vec2:
            return "two numbers (x, y)";
        case ArgType::Vec2List:
            return "points (x, y), at least one";
        case ArgType::GeometryList:
            return "edges or faces of a body, at least one";
        case ArgType::Face:
            return "a face of a body";
        case ArgType::FaceList:
            return "faces of a body, at least one";
        case ArgType::FeatureRef:
            return "a step in the design";
        case ArgType::FeatureList:
            return "one or more steps in the design";
        case ArgType::FolderRef:
            return "a folder in the design";
        case ArgType::Choice:
            return "one of the listed choices";
        case ArgType::JointSide:
            return "a point on a component";
    }
    return "a value";
}

bool matches(ArgType t, const ArgValue& v) {
    switch (t) {
        case ArgType::Number:
            return std::holds_alternative<double>(v) || std::holds_alternative<std::int64_t>(v);
        case ArgType::Integer:
            return std::holds_alternative<std::int64_t>(v);
        case ArgType::Bool:
            return std::holds_alternative<bool>(v);
        case ArgType::Text:
        case ArgType::Choice:
            return std::holds_alternative<std::string>(v);
        case ArgType::Vec3:
            return std::holds_alternative<kernel::Vec3>(v);
        case ArgType::Vec2:
            return std::holds_alternative<sketch::Point2>(v);
        case ArgType::Vec2List:
            return std::holds_alternative<std::vector<sketch::Point2>>(v);
        case ArgType::GeometryList:
        case ArgType::FaceList:
            return std::holds_alternative<std::vector<GeometryRef>>(v);
        case ArgType::Face:
            return std::holds_alternative<GeometryRef>(v);
        case ArgType::FeatureRef:
            return std::holds_alternative<FeatureId>(v);
        case ArgType::FeatureList:
            return std::holds_alternative<std::vector<FeatureId>>(v);
        case ArgType::FolderRef:
            return std::holds_alternative<FolderId>(v);
        case ArgType::JointSide:
            return std::holds_alternative<JointOrigin>(v);
    }
    return false;
}

std::string joined(const std::vector<std::string>& items) {
    std::string out;
    for (const auto& s : items) out += (out.empty() ? "" : ", ") + s;
    return out;
}

// ---------------------------------------------------------------------------
// Sketch commands: helpers
// ---------------------------------------------------------------------------

constexpr double kDegrees = std::numbers::pi / 180.0;
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();  // "no number given"

// What a constraint kind needs, in order: 'P' a point, 'E' an entity; and an example.
struct Needs {
    const char* slots;
    const char* what;
    const char* example;
};

Needs needsOf(sketch::ConstraintKind k) {
    using K = sketch::ConstraintKind;
    switch (k) {
        case K::Fix:
            return {"P", "one point", "Line1.start"};
        case K::Coincident:
            return {"PP", "two points", "Line1.end,Line2.start"};
        case K::Horizontal:
        case K::Vertical:
        case K::Length:
            return {"E", "one line", "Line1"};
        case K::Parallel:
        case K::Perpendicular:
        case K::Angle:
            return {"EE", "two lines", "Line1,Line2"};
        case K::Equal:
            return {"EE", "two lines, or two circles or arcs", "Line1,Line2"};
        case K::PointOnLine:
            return {"PE", "a point and a line", "Point1,Line1"};
        case K::PointOnCircle:
            return {"PE", "a point and a circle or arc", "Line1.end,Circle1"};
        case K::PointOnSpline:
            return {"PE", "a point and a spline", "Point1,Spline1"};
        case K::Midpoint:
            return {"PE", "a point and a line", "Point1,Line1"};
        case K::Symmetric:
            return {"PPE", "two points and a line to mirror them across", "Line1.start,Line2.end,Line3"};
        case K::Tangent:
            return {
                "EE",
                "a line and a circle or arc, two circles or arcs, or a spline and a curve joined to its end",
                "Line1,Arc1"};
        case K::Smooth:
            return {"EE", "a spline and a line, arc or spline joined to its end", "Spline1,Line1"};
        case K::Distance:
        case K::HorizontalDistance:
        case K::VerticalDistance:
            return {"PP", "two points", "Line1.start,Line1.end"};
        case K::Radius:
        case K::Diameter:
            return {"E", "one circle or arc", "Circle1"};
    }
    return {"", "", ""};
}

Diagnostic sketchProblem(std::string code, std::string message) {
    return {std::move(code), Severity::Error, std::move(message), {}};
}

// A dimension's number from a command's value= (mm, or degrees for an angle)
// or formula= (worked out now, with the design's parameters).
struct PickedValue {
    double value = 0;        // mm, or radians
    std::string expression;  // the formula, or empty for a typed number
    Diagnostics issues;      // why it can't be used
};

PickedValue pickDimensionValue(const ParameterValues& values, const Args& a, sketch::ConstraintKind kind,
                               const std::string& what) {
    PickedValue out;
    if (a.count("value") && a.count("formula")) {
        out.issues.push_back(
            sketchProblem("sketch.value", "Give " + what + " a value or a formula, not both."));
        return out;
    }
    if (a.count("formula")) {
        out.expression = argText(a, "formula");
        auto r = evalDimension(kind, out.expression, values, what);
        if (!r.ok()) {
            out.issues = std::move(r.issues);
        } else {
            out.value = r.value->value;
        }
        return out;
    }
    const double v = argNumber(a, "value");
    out.value = kind == sketch::ConstraintKind::Angle ? v * kDegrees : v;
    return out;
}

// Reads "Line1.end,Line2.start" or "Line1,Arc1" into a constraint's points and entities.
Diagnostics readOn(const sketch::Sketch& s, sketch::Constraint& c, const std::string& on) {
    const Needs needs = needsOf(c.kind);
    const std::string kind(sketch::kindName(c.kind));
    const std::string like = kind + " needs " + needs.what + ", like on=" + needs.example + ".";
    std::vector<std::string> items;
    std::size_t from = 0;
    while (true) {
        const auto comma = on.find(',', from);
        items.push_back(on.substr(from, comma == std::string::npos ? std::string::npos : comma - from));
        if (comma == std::string::npos) break;
        from = comma + 1;
    }
    const std::string_view slots = needs.slots;
    if (on.empty() || items.size() != slots.size()) return {sketchProblem("sketch.on", like)};
    for (std::size_t i = 0; i < items.size(); ++i) {
        const auto& item = items[i];
        const auto dot = item.rfind('.');
        const std::string name = dot == std::string::npos ? item : item.substr(0, dot);
        const std::string roleText = dot == std::string::npos ? std::string() : item.substr(dot + 1);
        const sketch::Entity* e = s.findEntity(name);
        if (!e) {
            return {
                sketchProblem("sketch.on", "There's nothing called " + name + " in this sketch. " + like)};
        }
        const auto point = sketch::pointFromKey(e->id, roleText);
        if (!point) {
            return {sketchProblem("sketch.on",
                                  item +
                                      " isn't a point: use .start, .end, .center, or .pole1, .pole2, ... for "
                                      "a spline's control points. " +
                                      like)};
        }
        if (const auto* sp = std::get_if<sketch::SplineShape>(&e->shape);
            sp && point->role == sketch::PointRole::Pole &&
            point->index >= static_cast<int>(sp->poles.size())) {
            return {sketchProblem("sketch.on", name + " has " + std::to_string(sp->poles.size()) +
                                                   " control points: use " + name + ".pole1 to " + name +
                                                   ".pole" + std::to_string(sp->poles.size()) + ". " + like)};
        }
        const auto role = std::optional<sketch::PointRole>(point->role);
        if (slots[i] == 'E') {
            if (*role != sketch::PointRole::Self) {
                return {
                    sketchProblem("sketch.on", "Use " + name + " here, without ." + roleText + ". " + like)};
            }
            c.entities.push_back(e->id);
        } else {
            if (*role == sketch::PointRole::Self && !std::holds_alternative<sketch::PointShape>(e->shape)) {
                return {sketchProblem("sketch.on",
                                      name + " isn't a single point: say which of its points, like " + name +
                                          ".start or " + name + ".end.")};
            }
            c.points.push_back(*point);
        }
    }
    return {};
}

// A constraint's default name: "Horizontal distance" becomes "HorizontalDistance1".
std::string constraintBase(sketch::ConstraintKind k) {
    std::string base;
    bool upper = true;
    for (char ch : sketch::kindName(k)) {
        if (ch == ' ') {
            upper = true;
            continue;
        }
        base += upper ? static_cast<char>(std::toupper(static_cast<unsigned char>(ch))) : ch;
        upper = false;
    }
    return base;
}

// Adds an entity to a sketch, named and checked, as an EditSketchCommand.
std::unique_ptr<Command> addEntity(FeatureId sketchId, sketch::Shape shape, bool construction,
                                   std::string name, std::string base) {
    const EntityId id = EntityId::generate();
    return std::make_unique<EditSketchCommand>(
        sketchId,
        [id, shape, construction, name, base](sketch::Sketch& s, std::string& label) -> Diagnostics {
            const std::string chosen = name.empty() ? uniqueSketchName(s, base) : name;
            if (s.findEntity(chosen) || s.findConstraint(chosen)) {
                return {sketchProblem("sketch.name_taken", "Something in this sketch is already called " +
                                                               chosen + ". Pick a different name.")};
            }
            s.entities.push_back({id, chosen, shape, construction});
            label = "Add " + chosen;
            return {};
        });
}

// An entity by name, to change it.
sketch::Entity* entityNamed(sketch::Sketch& s, std::string_view name) {
    for (auto& e : s.entities) {
        if (e.name == name) return &e;
    }
    return nullptr;
}

// A command that changes nothing and only reports problems: a file that couldn't
// be read, say.
class ReportCommand final : public Command {
public:
    explicit ReportCommand(Diagnostics problems) : problems_(std::move(problems)) {}
    std::string label() const override { return "Report"; }
    Diagnostics apply(DocumentEditor&) override { return problems_; }
    void revert(DocumentEditor&) override {}

private:
    Diagnostics problems_;
};

// A command that only reports problems, for arguments that can't work together.
std::unique_ptr<Command> failingCommand(FeatureId sketchId, Diagnostics problems) {
    return std::make_unique<EditSketchCommand>(
        sketchId, [problems](sketch::Sketch&, std::string&) -> Diagnostics { return problems; });
}

// Finds a spline by name, for the spline commands.
sketch::SplineShape* findSpline(sketch::Sketch& s, const std::string& name, Diagnostics& problems) {
    auto* e = entityNamed(s, name);
    if (!e) {
        problems.push_back(
            sketchProblem("sketch.not_found", "There's nothing called " + name + " in this sketch."));
        return nullptr;
    }
    auto* sp = std::get_if<sketch::SplineShape>(&e->shape);
    if (!sp)
        problems.push_back(
            sketchProblem("sketch.not_spline", name + " isn't a spline. Pick a spline, like Spline1."));
    return sp;
}

// Finds a spline's control point from "Spline1.pole2": the spline and the pole's
// index (from 0).
sketch::Entity* findPole(sketch::Sketch& s, const std::string& text, int& index, Diagnostics& problems) {
    const auto dot = text.rfind('.');
    const std::string name = text.substr(0, dot);
    auto* e = entityNamed(s, name);
    const auto* sp = e ? std::get_if<sketch::SplineShape>(&e->shape) : nullptr;
    const auto ref = e && dot != std::string::npos ? sketch::pointFromKey(e->id, text.substr(dot + 1))
                                                   : std::optional<sketch::PointRef>();
    if (!sp || !ref || ref->role != sketch::PointRole::Pole) {
        problems.push_back(sketchProblem(
            "sketch.not_found", "Name one of a spline's control points, like Spline1.pole2. There's no " +
                                    text + " in this sketch."));
        return nullptr;
    }
    if (ref->index >= static_cast<int>(sp->poles.size())) {
        const auto n = std::to_string(sp->poles.size());
        problems.push_back(sketchProblem(
            "sketch.not_found",
            name + " has " + n + " control points: use " + name + ".pole1 to " + name + ".pole" + n + "."));
        return nullptr;
    }
    index = ref->index;
    return e;
}

// A path from UTF-8 text, and back, the same on every computer.
std::filesystem::path pathFrom(const std::string& utf8) {
    return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
}
std::string utf8Of(const std::filesystem::path& path) {
    const auto u = path.u8string();
    return std::string(u.begin(), u.end());
}

// Reads a file of points (see sketch::readPoints()).
sketch::PointsFile readPointsFile(const std::string& file, LengthUnit unit) {
    const auto path = pathFrom(file);
    const std::string name = utf8Of(path.filename());
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        sketch::PointsFile out;
        out.issues.push_back(
            sketchProblem("sketch.points_file", "SketchBillet can't open " + name + " (looked for it at " +
                                                    file + "). Check the file is there, and try again."));
        return out;
    }
    std::ostringstream text;
    text << in.rdbuf();
    return sketch::readPoints(text.str(), name, unit);
}

// The control points for points read from a file: the points themselves, or
// ones the curve goes through them by. Empty if there are too few for the degree.
std::vector<sketch::Point2> polesFrom(const std::vector<sketch::Point2>& points, bool through, int degree,
                                      bool closed) {
    return through ? sketch::splinePolesThrough(points, degree, closed) : points;
}

// After a control point is added at `index` (by +1) or removed from it (by -1),
// constraints on the spline's later control points follow them.
void renumberPoles(sketch::Sketch& s, const EntityId& spline, int index, int by) {
    for (auto& c : s.constraints) {
        for (auto& p : c.points) {
            if (p.entity == spline && p.role == sketch::PointRole::Pole && p.index >= index) p.index += by;
        }
    }
}

CommandRegistry makeBuiltin() {
    CommandRegistry r;
    std::vector<std::string> unitChoices;
    for (auto u : {LengthUnit::Millimeter, LengthUnit::Centimeter, LengthUnit::Meter, LengthUnit::Inch,
                   LengthUnit::Foot})
        unitChoices.emplace_back(unitSymbol(u));

    r.add({"feature.add_box",
           "Add box",
           "Adds a rectangular block from a corner point and a size.",
           {{"size", ArgType::Vec3, "Width, depth and height in mm.", true, {}},
            {"corner", ArgType::Vec3, "Corner point in mm. Default 0, 0, 0.", false, {}},
            {"name", ArgType::Text, "Step name. Default Box1, Box2, ...", false, {}}}},
          [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              return std::make_unique<AddFeatureCommand>(std::make_unique<BoxFeature>(
                  argText(a, "name", doc.uniqueName("Box")), argVec3(a, "corner"), argVec3(a, "size")));
          });

    r.add({"feature.add_cylinder",
           "Add cylinder",
           "Adds a cylinder from its base center, axis, radius and height.",
           {{"radius", ArgType::Number, "Radius in mm.", true, {}},
            {"height", ArgType::Number, "Height in mm.", true, {}},
            {"base", ArgType::Vec3, "Center of the base in mm. Default 0, 0, 0.", false, {}},
            {"axis", ArgType::Vec3, "Direction of the axis. Default 0, 0, 1 (up).", false, {}},
            {"name", ArgType::Text, "Step name. Default Cylinder1, Cylinder2, ...", false, {}}}},
          [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              return std::make_unique<AddFeatureCommand>(std::make_unique<CylinderFeature>(
                  argText(a, "name", doc.uniqueName("Cylinder")), argVec3(a, "base"),
                  argVec3(a, "axis", {0, 0, 1}), argNumber(a, "radius"), argNumber(a, "height")));
          });

    r.add(
        {"feature.add_boolean",
         "Combine bodies",
         "Joins two bodies (union), removes one from another (cut) or keeps only their overlap (intersect).",
         {{"operation", ArgType::Choice, "union, cut or intersect.", true, {"union", "cut", "intersect"}},
          {"a", ArgType::FeatureRef, "The first body (for cut, the one that keeps its material).", true, {}},
          {"b", ArgType::FeatureRef, "The second body (for cut, the tool that is removed).", true, {}},
          {"name", ArgType::Text, "Step name. Default Union1, Cut1 or Intersect1.", false, {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            const auto opName = argText(a, "operation");
            const auto op = opName == "union" ? kernel::BoolOp::Union
                            : opName == "cut" ? kernel::BoolOp::Cut
                                              : kernel::BoolOp::Intersect;
            const std::string base = opName == "union" ? "Union" : opName == "cut" ? "Cut" : "Intersect";
            return std::make_unique<AddFeatureCommand>(std::make_unique<BooleanFeature>(
                argText(a, "name", doc.uniqueName(base)), op, argFeature(a, "a"), argFeature(a, "b")));
        });

    r.add(
        {"feature.add_move",
         "Move body",
         "Turns a body about a line, then slides it. The body keeps its size and shape. With copy=true it "
         "makes a linked copy instead: the body stays where it is, and the moved copy follows it when it "
         "changes.",
         {{"body", ArgType::FeatureRef, "The step whose body is moved.", true, {}},
          {"by", ArgType::Vec3, "How far to slide it along x, y and z, in mm. Default 0, 0, 0.", false, {}},
          {"turn", ArgType::Number, "How far to turn it first, in degrees. Default 0.", false, {}},
          {"axis",
           ArgType::Vec3,
           "The direction of the line it turns about. Default 0, 0, 1 (up).",
           false,
           {}},
          {"about", ArgType::Vec3, "A point on the line it turns about, in mm. Default 0, 0, 0.", false, {}},
          {"copy",
           ArgType::Bool,
           "true to keep the body and add a moved copy that follows it (a linked copy). Default false.",
           false,
           {}},
          {"name",
           ArgType::Text,
           "Step name. Default Move1, Move2, ..., or Copy1, Copy2, ... for a copy",
           false,
           {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            kernel::Motion m;
            m.offset = argVec3(a, "by");
            m.angle = argNumber(a, "turn") * std::numbers::pi / 180.0;  // degrees in, radians inside
            m.axis = argVec3(a, "axis", {0, 0, 1});
            m.center = argVec3(a, "about");
            const bool copy = argBool(a, "copy", false);
            auto step = std::make_unique<MoveFeature>(
                argText(a, "name", doc.uniqueName(copy ? "Copy" : "Move")), argFeature(a, "body"), m);
            step->setCopy(copy);
            return std::make_unique<AddFeatureCommand>(std::move(step));
        });

    r.add(
        {"feature.add_extrude",
         "Extrude",
         "Turns every closed shape of a sketch into a solid, by sweeping it straight out of the sketch. "
         "Holes in a shape go all the way through. The solid can be a new body, or join onto a body, or be "
         "cut out of one.",
         {{"sketch", ArgType::FeatureRef, "The sketch, like Sketch1.", true, {}},
          {"distance", ArgType::Number, "How far, in mm. Default 10.", false, {}},
          {"side",
           ArgType::Choice,
           "Which way: one (out of the sketch's front: up for XY), flip (the other way) or both (half "
           "each way). Default one; for a cut from a sketch on a face, flip (into the body).",
           false,
           {"one", "flip", "both"}},
          {"taper",
           ArgType::Number,
           "How much its sides slope, in degrees, less than 45 either way: more than 0 narrows it as it goes "
           "(a boss smaller at its top), less than 0 widens it. Default 0, straight sides.",
           false,
           {}},
          {"operation",
           ArgType::Choice,
           "new (a body of its own), join (added to a body) or cut (taken out of a body). Default join for "
           "a sketch on a face of a body, otherwise new.",
           false,
           {"new", "join", "cut"}},
          {"body",
           ArgType::FeatureRef,
           "For join or cut: the body, like Box1. Default the body the sketch is on.",
           false,
           {}},
          {"name", ArgType::Text, "Step name. Default Extrude1, Extrude2, ...", false, {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            // A sketch on a face joins onto (or cuts) that face's body unless told otherwise.
            const auto* sketch = dynamic_cast<const SketchFeature*>(doc.find(argFeature(a, "sketch")));
            const bool onFace = sketch && sketch->face();
            const std::string op = argText(a, "operation", onFace ? "join" : "new");
            const auto operation = op == "join"  ? ExtrudeOp::Join
                                   : op == "cut" ? ExtrudeOp::Cut
                                                 : ExtrudeOp::NewBody;
            const std::string side =
                argText(a, "side", operation == ExtrudeOp::Cut && onFace ? "flip" : "one");
            const auto s = side == "flip"   ? ExtrudeSide::Flip
                           : side == "both" ? ExtrudeSide::Both
                                            : ExtrudeSide::One;
            const double distance = a.count("distance") ? argNumber(a, "distance") : 10.0;
            FeatureId body = argFeature(a, "body");
            if (body.isNil() && onFace) body = doc.latestBody(sketch->face()->body);  // the body as it is now
            if (body.isNil() && operation != ExtrudeOp::NewBody) {
                return std::make_unique<ProblemCommand>(
                    Diagnostic{"extrude.no_body",
                               Severity::Error,
                               std::string("To ") + (operation == ExtrudeOp::Join ? "join" : "cut") +
                                   ", say which body with body=, like body=Box1, or draw the sketch on a "
                                   "face of the body.",
                               {}});
            }
            const double taper = a.count("taper") ? argNumber(a, "taper") : 0.0;
            if (!(std::abs(taper) < 45)) {
                return std::make_unique<ProblemCommand>(
                    Diagnostic{"extrude.taper",
                               Severity::Error,
                               "Extrude's taper must be less than 45 degrees either way, like taper=5.",
                               {}});
            }
            auto step = std::make_unique<ExtrudeFeature>(argText(a, "name", doc.uniqueName("Extrude")),
                                                         argFeature(a, "sketch"), distance, s);
            step->setOperation(operation, body);
            step->setTaper(taper * std::numbers::pi / 180.0);
            return std::make_unique<AddFeatureCommand>(std::move(step));
        });

    r.add(
        {"feature.add_revolve",
         "Revolve",
         "Turns every closed shape of a sketch around a line in the sketch, making a solid like a knob, a "
         "wheel or a vase. The shapes may touch the line but not cross it. The solid can be a new body, or "
         "join onto a body, or be cut out of one (a groove).",
         {{"sketch", ArgType::FeatureRef, "The sketch, like Sketch1.", true, {}},
          {"axis",
           ArgType::Text,
           "The line to turn about: x or y (the sketch's axes), or a line of the sketch, like Line5. Default "
           "the sketch's helper line, if it has just one; otherwise y.",
           false,
           {}},
          {"angle",
           ArgType::Number,
           "How far to turn, in degrees: more than 0, at most 360. Default 360.",
           false,
           {}},
          {"side",
           ArgType::Choice,
           "Which way: one (the right-hand way about the axis), flip (the other way) or both (half each "
           "way). Default one.",
           false,
           {"one", "flip", "both"}},
          {"operation",
           ArgType::Choice,
           "new (a body of its own), join (added to a body) or cut (taken out of a body). Default join for "
           "a sketch on a face of a body, otherwise new.",
           false,
           {"new", "join", "cut"}},
          {"body",
           ArgType::FeatureRef,
           "For join or cut: the body, like Box1. Default the body the sketch is on.",
           false,
           {}},
          {"name", ArgType::Text, "Step name. Default Revolve1, Revolve2, ...", false, {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            const auto* sketch = dynamic_cast<const SketchFeature*>(doc.find(argFeature(a, "sketch")));
            auto problem = [](std::string code, std::string message) {
                return std::make_unique<ProblemCommand>(
                    Diagnostic{std::move(code), Severity::Error, std::move(message), {}});
            };
            if (!sketch) return problem("revolve.sketch", "Revolve needs a sketch, like sketch=Sketch1.");
            // The axis: x, y, a line by name, or the only helper line.
            RevolveAxis axis;
            if (auto why = axisOf(*sketch, argText(a, "axis", ""), axis))
                return problem("revolve.axis", std::move(*why));
            const double degrees = a.count("angle") ? argNumber(a, "angle") : 360.0;
            const bool onFace = sketch->face().has_value();
            const std::string op = argText(a, "operation", onFace ? "join" : "new");
            const auto operation = op == "join"  ? ExtrudeOp::Join
                                   : op == "cut" ? ExtrudeOp::Cut
                                                 : ExtrudeOp::NewBody;
            const std::string side = argText(a, "side", "one");
            FeatureId body = argFeature(a, "body");
            if (body.isNil() && onFace) body = doc.latestBody(sketch->face()->body);  // the body as it is now
            if (body.isNil() && operation != ExtrudeOp::NewBody) {
                return problem(
                    "revolve.no_body",
                    std::string("To ") + (operation == ExtrudeOp::Join ? "join" : "cut") +
                        ", say which body with body=, like body=Box1, or draw the sketch on a face "
                        "of the body.");
            }
            auto step =
                std::make_unique<RevolveFeature>(argText(a, "name", doc.uniqueName("Revolve")), sketch->id(),
                                                 axis, degrees * std::numbers::pi / 180.0);
            step->setSide(side == "flip"   ? ExtrudeSide::Flip
                          : side == "both" ? ExtrudeSide::Both
                                           : ExtrudeSide::One);
            step->setOperation(operation, body);
            return std::make_unique<AddFeatureCommand>(std::move(step));
        });

    r.add(
        {"feature.add_sweep",
         "Sweep",
         "Carries every closed shape of one sketch along a path drawn in another, making a solid like a bent "
         "rod, a handle or a ring; or, with no path, along a helix round an axis of the shape's sketch, like "
         "a spring or a thread. The path is the other sketch's lines, arcs and splines joined end to end; "
         "it starts on the shapes' sketch plane, usually at the shapes, and leaves it. The solid can be a "
         "new body, "
         "or join "
         "onto a body, or be cut out of one (a groove).",
         {{"sketch", ArgType::FeatureRef, "The sketch of the shape to sweep, like Sketch1.", true, {}},
          {"path",
           ArgType::FeatureRef,
           "The sketch of the path, like Sketch2. Leave it out to follow a helix instead.",
           false,
           {}},
          {"axis",
           ArgType::Text,
           "For a helix: the line it coils round, in the shape's sketch: x or y (the sketch's axes), or a "
           "line "
           "of the sketch, like Line5. Default the sketch's helper line, if it has just one; otherwise y.",
           false,
           {}},
          {"pitch",
           ArgType::Number,
           "For a helix: how far it climbs each turn, in mm, more than the shape is tall along the axis. "
           "Default 10.",
           false,
           {}},
          {"turns", ArgType::Number, "For a helix: how many turns, like 5 or 2.5. Default 5.", false, {}},
          {"height",
           ArgType::Number,
           "For a helix, instead of turns: how far it climbs in all, in mm (turns = height / pitch).",
           false,
           {}},
          {"hand",
           ArgType::Choice,
           "For a helix: right (the usual, like most screws) or left. Default right.",
           false,
           {"right", "left"}},
          {"operation",
           ArgType::Choice,
           "new (a body of its own), join (added to a body) or cut (taken out of a body). Default join for a "
           "shape sketched on a face of a body, otherwise new.",
           false,
           {"new", "join", "cut"}},
          {"body",
           ArgType::FeatureRef,
           "For join or cut: the body, like Box1. Default the body the shape's sketch is on.",
           false,
           {}},
          {"name", ArgType::Text, "Step name. Default Sweep1, Sweep2, ...", false, {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            auto problem = [](std::string code, std::string message) {
                return std::make_unique<ProblemCommand>(
                    Diagnostic{std::move(code), Severity::Error, std::move(message), {}});
            };
            const auto* sketch = dynamic_cast<const SketchFeature*>(doc.find(argFeature(a, "sketch")));
            const bool along = a.count("path") > 0;
            const auto* path = dynamic_cast<const SketchFeature*>(doc.find(argFeature(a, "path")));
            if (!sketch)
                return problem("sweep.sketch", "Sweep needs the shape's sketch, like sketch=Sketch1.");
            if (along && !path)
                return problem("sweep.path", "Sweep's path must be a sketch, like path=Sketch2.");
            for (const char* key : {"axis", "pitch", "turns", "height", "hand"}) {
                if (along && a.count(key)) {
                    return problem("sweep.helix",
                                   std::string("A sweep along a path sketch has no ") + key +
                                       ": that's for a helix. Leave out path to follow a helix, "
                                       "or leave out " +
                                       key + ".");
                }
            }
            SweepHelix helix;
            if (!along) {
                if (auto why = axisOf(*sketch, argText(a, "axis", ""), helix.axis))
                    return problem("sweep.axis", std::move(*why));
                if (a.count("pitch")) helix.pitch = argNumber(a, "pitch");
                if (a.count("turns") && a.count("height"))
                    return problem("sweep.helix", "Give turns or height for a helix, not both.");
                if (a.count("turns")) helix.turns = argNumber(a, "turns");
                if (a.count("height")) helix.turns = argNumber(a, "height") / helix.pitch;
                helix.leftHanded = argText(a, "hand", "right") == "left";
            }
            if (along && path->id() == sketch->id()) {
                return problem(
                    "sweep.path",
                    "Sweep needs two sketches: one with the shape, and one with the path, on another "
                    "plane. Draw the path in a sketch of its own.");
            }
            const bool onFace = sketch->face().has_value();
            const std::string op = argText(a, "operation", onFace ? "join" : "new");
            const auto operation = op == "join"  ? ExtrudeOp::Join
                                   : op == "cut" ? ExtrudeOp::Cut
                                                 : ExtrudeOp::NewBody;
            FeatureId body = argFeature(a, "body");
            if (body.isNil() && onFace) body = doc.latestBody(sketch->face()->body);  // the body as it is now
            if (body.isNil() && operation != ExtrudeOp::NewBody) {
                return problem("sweep.no_body",
                               std::string("To ") + (operation == ExtrudeOp::Join ? "join" : "cut") +
                                   ", say which body with body=, like body=Box1, or draw the shape on a face "
                                   "of the body.");
            }
            const std::string stepName = argText(a, "name", doc.uniqueName("Sweep"));
            auto step = along ? std::make_unique<SweepFeature>(stepName, sketch->id(), path->id())
                              : std::make_unique<SweepFeature>(stepName, sketch->id(), helix);
            step->setOperation(operation, body);
            return std::make_unique<AddFeatureCommand>(std::move(step));
        });

    r.add(
        {"feature.add_loft",
         "Loft",
         "Makes a solid that blends from one sketch's shape to the next, through two or more sketches in "
         "order, like a vase from a square on the ground to a circle above it. Each sketch has one closed "
         "shape (or one with a hole in it, for a hollow loft: then every sketch needs one), on its own "
         "plane; "
         "the first or last may have just a point instead, for a pointed end. The solid can be a new body, "
         "or join onto a body, or be cut out of one.",
         {{"sections",
           ArgType::FeatureList,
           "The sketches it goes through, in order, like Square,Round: two or more.",
           true,
           {}},
          {"sides",
           ArgType::Choice,
           "smooth (curving through every sketch's shape) or straight (from each shape to the next). Default "
           "smooth.",
           false,
           {"smooth", "straight"}},
          {"operation",
           ArgType::Choice,
           "new (a body of its own), join (added to a body) or cut (taken out of a body). Default join for a "
           "first shape sketched on a face of a body, otherwise new.",
           false,
           {"new", "join", "cut"}},
          {"body",
           ArgType::FeatureRef,
           "For join or cut: the body, like Box1. Default the body the first sketch is on.",
           false,
           {}},
          {"name", ArgType::Text, "Step name. Default Loft1, Loft2, ...", false, {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            auto problem = [](std::string code, std::string message) {
                return std::make_unique<ProblemCommand>(
                    Diagnostic{std::move(code), Severity::Error, std::move(message), {}});
            };
            const auto sections = argFeatures(a, "sections");
            if (sections.size() < 2) {
                return problem("loft.sections",
                               "Loft needs two or more sketches to go through, in order, like "
                               "sections=Square,Round.");
            }
            std::vector<const SketchFeature*> sketches;
            for (const auto& id : sections) {
                const auto* sk = dynamic_cast<const SketchFeature*>(doc.find(id));
                const auto* step = doc.find(id);
                if (!sk) {
                    return problem("loft.sketch", "Loft goes through sketches, but " +
                                                      (step ? step->name() : std::string("one of them")) +
                                                      " isn't a sketch. Pick only sketches.");
                }
                for (const auto* earlier : sketches) {
                    if (earlier == sk) {
                        return problem(
                            "loft.sketch",
                            sk->name() + " is in the list twice. A loft goes through each sketch once.");
                    }
                }
                sketches.push_back(sk);
            }
            const bool onFace = sketches.front()->face().has_value();
            const std::string op = argText(a, "operation", onFace ? "join" : "new");
            const auto operation = op == "join"  ? ExtrudeOp::Join
                                   : op == "cut" ? ExtrudeOp::Cut
                                                 : ExtrudeOp::NewBody;
            FeatureId body = argFeature(a, "body");
            if (body.isNil() && onFace) body = doc.latestBody(sketches.front()->face()->body);
            if (body.isNil() && operation != ExtrudeOp::NewBody) {
                return problem(
                    "loft.no_body",
                    std::string("To ") + (operation == ExtrudeOp::Join ? "join" : "cut") +
                        ", say which body with body=, like body=Box1, or draw the first shape on a "
                        "face of the body.");
            }
            auto step = std::make_unique<LoftFeature>(argText(a, "name", doc.uniqueName("Loft")), sections);
            step->setStraight(argText(a, "sides", "smooth") == "straight");
            step->setOperation(operation, body);
            return std::make_unique<AddFeatureCommand>(std::move(step));
        });

    r.add(
        {"feature.add_rib",
         "Rib",
         "Adds a thin wall to a body from a line in a sketch, like a triangle filling the inside corner of "
         "an L "
         "bracket: the wall grows from the line, in the sketch's plane, until it meets the body. The line is "
         "the sketch's lines, arcs and splines joined end to end, with each end touching the body.",
         {{"sketch", ArgType::FeatureRef, "The sketch with the line, like Sketch2.", true, {}},
          {"body",
           ArgType::FeatureRef,
           "The body it goes on, like Bracket. Default the body the sketch is on, or the last body made "
           "before "
           "it.",
           false,
           {}},
          {"thickness", ArgType::Number, "How thick the wall is, in mm. Default 4.", false, {}},
          {"side",
           ArgType::Choice,
           "both (centered on the sketch's plane), one (out of its front) or flip (out of its back). Default "
           "both.",
           false,
           {"both", "one", "flip"}},
          {"grow",
           ArgType::Choice,
           "Which way it grows from the line: auto (toward the body), left, right (as the line goes from its "
           "start, seen from the sketch's front) or both. Default auto.",
           false,
           {"auto", "left", "right", "both"}},
          {"name", ArgType::Text, "Step name. Default Rib1, Rib2, ...", false, {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            auto problem = [](std::string code, std::string message) {
                return std::make_unique<ProblemCommand>(
                    Diagnostic{std::move(code), Severity::Error, std::move(message), {}});
            };
            const auto* sketch = dynamic_cast<const SketchFeature*>(doc.find(argFeature(a, "sketch")));
            if (!sketch)
                return problem("rib.sketch", "Rib needs the sketch with its line, like sketch=Sketch2.");
            FeatureId body = argFeature(a, "body");
            if (body.isNil() && sketch->face()) body = doc.latestBody(sketch->face()->body);
            if (body.isNil()) {
                // The last body made before the sketch.
                for (std::size_t i = 0; i < doc.featureCount(); ++i) {
                    const auto& f = doc.featureAt(i);
                    if (f.id() == sketch->id()) break;
                    if (f.type() != FeatureType::Sketch && f.type() != FeatureType::Plane) body = f.id();
                }
            }
            if (body.isNil()) {
                return problem("rib.no_body",
                               "A rib goes on a body, and there's none before " + sketch->name() +
                                   ". Make the body first, or say which with body=, like body=Bracket.");
            }
            const double thickness = a.count("thickness") ? argNumber(a, "thickness") : 4.0;
            if (!(thickness > 0)) {
                return problem("rib.thickness",
                               "A rib needs a thickness of more than 0 mm, like thickness=4.");
            }
            auto step =
                std::make_unique<RibFeature>(argText(a, "name", doc.uniqueName("Rib")), sketch->id(), body);
            step->setThickness(thickness);
            const std::string side = argText(a, "side", "both");
            step->setSide(side == "one"    ? ExtrudeSide::One
                          : side == "flip" ? ExtrudeSide::Flip
                                           : ExtrudeSide::Both);
            const std::string grow = argText(a, "grow", "auto");
            step->setGrow(grow == "left"    ? kernel::RibGrow::Left
                          : grow == "right" ? kernel::RibGrow::Right
                          : grow == "both"  ? kernel::RibGrow::Both
                                            : kernel::RibGrow::Auto);
            return std::make_unique<AddFeatureCommand>(std::move(step));
        });

    r.add(
        {"feature.add_hole",
         "Hole",
         "Drills round holes into a body: at every point of a sketch on a face, or one hole a distance in "
         "from two straight edges of a face. Simple, counterbored or countersunk; all the way through or to "
         "a depth.",
         {{"sketch",
           ArgType::FeatureRef,
           "Holes at this sketch's points, like Sketch2. Give this, or edges.",
           false,
           {}},
          {"edges",
           ArgType::GeometryList,
           "Instead of a sketch: two straight edges of the face the hole goes in, like 9,12, as "
           "sketchbillet_cli open <design.sb> --edges <body> lists them.",
           false,
           {}},
          {"distances",
           ArgType::Vec2,
           "With edges: how far in from the first edge and from the second, in mm. Default 10,10.",
           false,
           {}},
          {"body",
           ArgType::FeatureRef,
           "The body it drills, like Extrude1. Default the body the sketch is on.",
           false,
           {}},
          {"kind",
           ArgType::Choice,
           "simple, counterbore (a wider pocket at the top, for a screw head) or countersink (a cone at the "
           "top, for a flat head). Default simple.",
           false,
           {"simple", "counterbore", "countersink"}},
          {"size",
           ArgType::Text,
           "A metric screw size, which sets the diameters: M2, M2.5, M3, M4, M5, M6 or M8. Default M3, "
           "unless "
           "diameter is given.",
           false,
           {}},
          {"fit",
           ArgType::Choice,
           "With size: clearance (the screw slides through) or tap (its thread grips). Default clearance.",
           false,
           {"clearance", "tap"}},
          {"diameter", ArgType::Number, "The hole's diameter, in mm, instead of a screw size.", false, {}},
          {"depth",
           ArgType::Number,
           "How deep, in mm, to a flat bottom. Default all the way through.",
           false,
           {}},
          {"counterbore_diameter", ArgType::Number, "A counterbore's diameter, in mm.", false, {}},
          {"counterbore_depth", ArgType::Number, "A counterbore's depth, in mm.", false, {}},
          {"countersink_diameter",
           ArgType::Number,
           "A countersink's diameter at the face, in mm.",
           false,
           {}},
          {"countersink_angle",
           ArgType::Number,
           "A countersink's angle across, in degrees. Default 90.",
           false,
           {}},
          {"flip",
           ArgType::Bool,
           "true to drill the other way (out of the sketch's front, or out of the face). Default false.",
           false,
           {}},
          {"name", ArgType::Text, "Step name. Default Hole1, Hole2, ...", false, {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            auto problem = [](std::string code, std::string message) {
                return std::make_unique<ProblemCommand>(
                    Diagnostic{std::move(code), Severity::Error, std::move(message), {}});
            };
            HolePlacement at;
            FeatureId body = argFeature(a, "body");
            const bool bySketch = a.count("sketch") > 0, byEdges = a.count("edges") > 0;
            if (bySketch == byEdges) {
                return problem(
                    "hole.where",
                    "Say where the holes go: sketch=, a sketch with a point for each hole, or edges= "
                    "and distances=, two edges of the face and how far in from each.");
            }
            if (bySketch) {
                const auto* sk = dynamic_cast<const SketchFeature*>(doc.find(argFeature(a, "sketch")));
                if (!sk) return problem("hole.sketch", "sketch= must be a sketch, like sketch=Sketch2.");
                at.sketch = sk->id();
                if (body.isNil() && sk->face())
                    body = doc.latestBody(sk->face()->body);  // the body as it is now
                if (body.isNil()) {
                    return problem(
                        "hole.no_body",
                        "Say which body to drill with body=, like body=Box1, or draw the sketch on a "
                        "face of the body.");
                }
            } else {
                const auto edges = argGeometry(a, "edges");
                if (edges.size() != 2) {
                    return problem("hole.two_edges",
                                   "A hole from edges needs exactly two edges of the face it goes in, like "
                                   "edges=9,12.");
                }
                at.kind = HolePlacement::Kind::FromEdges;
                at.edgeA = edges[0];
                at.edgeB = edges[1];
                const auto d = argVec2(a, "distances", {10, 10});
                at.distanceA = d.x;
                at.distanceB = d.y;
            }
            auto step =
                std::make_unique<HoleFeature>(argText(a, "name", doc.uniqueName("Hole")), body, at, 3.4);
            const std::string kind = argText(a, "kind", "simple");
            step->setKind(kind == "counterbore"   ? HoleKind::Counterbore
                          : kind == "countersink" ? HoleKind::Countersink
                                                  : HoleKind::Simple);
            const std::string size = argText(a, "size", a.count("diameter") ? "" : "M3");
            if (!size.empty()) {
                const auto fit = argText(a, "fit", "clearance") == "tap" ? HoleFit::Tap : HoleFit::Clearance;
                if (!step->setSize(size, fit)) {
                    return problem("hole.size", "SketchBillet doesn't know the screw size " + size +
                                                    ". Use M2, M2.5, M3, M4, M5, M6 or M8, or give "
                                                    "diameter= in mm.");
                }
                const auto* s = findScrewSize(size);
                if (kind == "countersink" && s->countersinkDiameter == 0 &&
                    !a.count("countersink_diameter")) {
                    return problem("hole.size",
                                   "There's no standard countersink for " + s->name +
                                       " here. Give countersink_diameter= in mm, or use M3 or bigger.");
                }
            }
            if (a.count("diameter")) step->setDiameter(argNumber(a, "diameter"));
            if (a.count("depth")) step->setDepth(false, argNumber(a, "depth"));
            if (a.count("counterbore_diameter") || a.count("counterbore_depth")) {
                step->setCounterbore(a.count("counterbore_diameter") ? argNumber(a, "counterbore_diameter")
                                                                     : step->counterboreDiameter(),
                                     a.count("counterbore_depth") ? argNumber(a, "counterbore_depth")
                                                                  : step->counterboreDepth());
            }
            if (a.count("countersink_diameter") || a.count("countersink_angle")) {
                step->setCountersink(a.count("countersink_diameter") ? argNumber(a, "countersink_diameter")
                                                                     : step->countersinkDiameter(),
                                     a.count("countersink_angle")
                                         ? argNumber(a, "countersink_angle") * std::numbers::pi / 180.0
                                         : step->countersinkAngle());
            }
            // (Diameters given by hand make it a size of its own: setDiameter() and the like forget the
            // screw.)
            step->setFlipped(argBool(a, "flip", false));
            return std::make_unique<AddFeatureCommand>(std::move(step));
        });

    r.add(
        {"feature.add_pattern",
         "Pattern",
         "Repeats what steps did (holes, and extrudes and revolves that join or cut) in a row, a grid or "
         "round "
         "a circle; or makes copies of a whole body. The first copy is the original.",
         {{"steps",
           ArgType::FeatureList,
           "The steps to repeat, like Hole1, or Hole1,Extrude2. One step that makes a body of its own, like "
           "Box1, copies its whole body, like body=. Give this, or body.",
           false,
           {}},
          {"body",
           ArgType::FeatureRef,
           "Copies of this whole body, like Box1. With steps: the body to change, default the body the last "
           "step's body became.",
           false,
           {}},
          {"kind",
           ArgType::Choice,
           "linear (a row or grid) or circular (round an axis). Default linear.",
           false,
           {"linear", "circular"}},
          {"count",
           ArgType::Integer,
           "How many, the first one included. Default 3 in a row, 6 round a circle.",
           false,
           {}},
          {"direction",
           ArgType::Vec3,
           "linear: which way the row goes. Default 1, 0, 0 (along x).",
           false,
           {}},
          {"spacing", ArgType::Number, "linear: how far apart, in mm. Default 10.", false, {}},
          {"count2", ArgType::Integer, "linear: how many rows, for a grid. Default 1.", false, {}},
          {"direction2",
           ArgType::Vec3,
           "linear: which way the rows go. Default 0, 1, 0 (along y).",
           false,
           {}},
          {"spacing2", ArgType::Number, "linear: how far apart the rows are, in mm. Default 10.", false, {}},
          {"axis", ArgType::Vec3, "circular: the axis's direction. Default 0, 0, 1 (up).", false, {}},
          {"center", ArgType::Vec3, "circular: a point on the axis, in mm. Default 0, 0, 0.", false, {}},
          {"angle",
           ArgType::Number,
           "circular: the angle they spread over, in degrees. Default 360, evenly all the way round; less "
           "puts "
           "the last one at the end of the angle.",
           false,
           {}},
          {"name", ArgType::Text, "Step name. Default Pattern1, Pattern2, ...", false, {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            auto problem = [](std::string code, std::string message) {
                return std::make_unique<ProblemCommand>(
                    Diagnostic{std::move(code), Severity::Error, std::move(message), {}});
            };
            auto steps = argFeatures(a, "steps");
            FeatureId body = argFeature(a, "body");
            if (const auto problems = repeatableSteps(doc, steps, body, "pattern"); problems) {
                return problem("pattern.not_repeatable", *problems);
            }
            if (steps.empty() && body.isNil()) {
                return problem(
                    "pattern.what",
                    "Say what to repeat: steps=, like steps=Hole1, or body=, for copies of a whole "
                    "body.");
            }
            PatternLayout l;
            const bool circular = argText(a, "kind", "linear") == "circular";
            l.kind = circular ? PatternLayout::Kind::Circular : PatternLayout::Kind::Linear;
            l.count = a.count("count") ? static_cast<int>(argNumber(a, "count")) : (circular ? 6 : 3);
            l.direction = argVec3(a, "direction", {1, 0, 0});
            l.spacing = argNumber(a, "spacing", 10);
            l.count2 = a.count("count2") ? static_cast<int>(argNumber(a, "count2")) : 1;
            l.direction2 = argVec3(a, "direction2", {0, 1, 0});
            l.spacing2 = argNumber(a, "spacing2", 10);
            l.axis = argVec3(a, "axis", {0, 0, 1});
            l.center = argVec3(a, "center", {0, 0, 0});
            l.angle = argNumber(a, "angle", 360) * std::numbers::pi / 180.0;
            return std::make_unique<AddFeatureCommand>(std::make_unique<PatternFeature>(
                argText(a, "name", doc.uniqueName("Pattern")), body, std::move(steps), l));
        });

    r.add(
        {"feature.add_shell",
         "Shell",
         "Hollows a body out to walls of a thickness, leaving the picked faces open, like a box with no lid. "
         "The outside stays the same size.",
         {{"body", ArgType::FeatureRef, "The step whose body to hollow, like Box1.", true, {}},
          {"faces",
           ArgType::FaceList,
           "The faces to leave open, like 6 (a box's top), or 1,6 for both ends, as `sketchbillet_cli open "
           "<design.sb> --faces <body>` numbers them.",
           true,
           {}},
          {"thickness", ArgType::Number, "How thick the walls are, in mm. Default 2.", false, {}},
          {"name", ArgType::Text, "Step name. Default Shell1, Shell2, ...", false, {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            return std::make_unique<AddFeatureCommand>(std::make_unique<ShellFeature>(
                argText(a, "name", doc.uniqueName("Shell")), argFeature(a, "body"), argGeometry(a, "faces"),
                argNumber(a, "thickness", 2)));
        });

    r.add(
        {"feature.add_draft",
         "Draft",
         "Tilts faces of a body by a small angle, so the part pulls out of a mold: the sides of a box slope "
         "in "
         "toward its top, and a pocket's walls lean out so it opens wider. Each face turns about the line "
         "where "
         "it meets the neutral face, like the bottom.",
         {{"body", ArgType::FeatureRef, "The step whose body to change, like Box1.", true, {}},
          {"faces",
           ArgType::FaceList,
           "The faces to tilt, like 1,2,3,4, as `sketchbillet_cli open <design.sb> --faces <body>` numbers "
           "them. Not ones facing the pull, like the top.",
           true,
           {}},
          {"angle", ArgType::Number, "How far each face tilts, in degrees: 0.5 to 45. Default 3.", false, {}},
          {"pull",
           ArgType::Choice,
           "Which way the part comes out of its mold: auto (straight away from the neutral face, or up if "
           "none is given), z (up), -z, x, -x, y or -y. Default auto.",
           false,
           {"auto", "z", "-z", "x", "-x", "y", "-y"}},
          {"neutral",
           ArgType::Face,
           "The face the others keep their place at, like the bottom, numbered like faces. Default the flat "
           "face facing most against the pull.",
           false,
           {}},
          {"name", ArgType::Text, "Step name. Default Draft1, Draft2, ...", false, {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            auto problem = [](std::string code, std::string message) {
                return std::make_unique<ProblemCommand>(
                    Diagnostic{std::move(code), Severity::Error, std::move(message), {}});
            };
            const double degrees = a.count("angle") ? argNumber(a, "angle") : 3.0;
            if (!(degrees >= 0.5) || !(degrees <= 45)) {
                return problem(
                    "draft.angle",
                    "Draft's angle must be from 0.5 to 45 degrees, like angle=3. 1 to 3 degrees is "
                    "usual.");
            }
            const auto neutral = argFace(a, "neutral");
            auto step = std::make_unique<DraftFeature>(argText(a, "name", doc.uniqueName("Draft")),
                                                       argFeature(a, "body"), argGeometry(a, "faces"),
                                                       degrees * std::numbers::pi / 180.0);
            if (neutral) step->setNeutral(*neutral);
            static constexpr std::pair<const char*, DraftPull> kPulls[] = {
                {"auto", DraftPull::Auto}, {"z", DraftPull::Z}, {"-z", DraftPull::NegZ}, {"x", DraftPull::X},
                {"-x", DraftPull::NegX},   {"y", DraftPull::Y}, {"-y", DraftPull::NegY}};
            const std::string pull = argText(a, "pull", "auto");
            for (const auto& [text, value] : kPulls)
                if (pull == text) step->setPull(value);
            return std::make_unique<AddFeatureCommand>(std::move(step));
        });

    r.add(
        {"feature.add_thread",
         "Thread",
         "Cuts a screw thread (ISO metric, 60 degrees) into a round face of a body: outside on a shaft, like "
         "a "
         "bolt, or inside in a hole, like a nut. A shaft must be the thread's size (6 mm for M6); a hole, "
         "its "
         "tap drill's (5 mm for M6). It starts where the body ends, like a shaft's tip, and stops a turn "
         "short "
         "of a shoulder, like a bolt's head.",
         {{"body", ArgType::FeatureRef, "The step whose body to cut it into, like Bolt.", true, {}},
          {"face",
           ArgType::FaceList,
           "The round face, like 3, as `sketchbillet_cli open <design.sb> --faces <body>` numbers it: a "
           "shaft's side or a hole's wall.",
           true,
           {}},
          {"size",
           ArgType::Text,
           "A screw size, with its coarse pitch: M2, M2.5, M3, M4, M5, M6 or M8. Default M6, unless diameter "
           "and pitch are given.",
           false,
           {}},
          {"diameter",
           ArgType::Number,
           "Instead of a size: an outside thread's diameter, in mm, like 40 for a jar.",
           false,
           {}},
          {"pitch",
           ArgType::Number,
           "Instead of a size: how far it climbs in a turn, in mm, like 3.",
           false,
           {}},
          {"length",
           ArgType::Number,
           "How long it is, in mm, from its start. Default 0: the whole face.",
           false,
           {}},
          {"fit",
           ArgType::Number,
           "Room for printing, in mm: an outside thread is made this much smaller all round, an inside one "
           "bigger. Default 0.2; 0 for a cut or tapped thread.",
           false,
           {}},
          {"hand",
           ArgType::Choice,
           "right or left. Default right, like most screws.",
           false,
           {"right", "left"}},
          {"profile",
           ArgType::Choice,
           "Its shape: iso (60 degree ridges, like a store-bought screw), square or round (half the pitch "
           "deep, "
           "good for a big pitch, like a jar's). Default iso.",
           false,
           {"iso", "square", "round"}},
          {"name", ArgType::Text, "Step name. Default Thread1, Thread2, ...", false, {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            auto problem = [](std::string code, std::string message) {
                return std::make_unique<ProblemCommand>(
                    Diagnostic{std::move(code), Severity::Error, std::move(message), {}});
            };
            const auto faces = argGeometry(a, "face");
            if (faces.size() != 1) {
                return problem("thread.face", "A thread goes on one round face, like face=3, not " +
                                                  std::to_string(faces.size()) + ".");
            }
            const bool custom = a.count("diameter") || a.count("pitch");
            if (custom && a.count("size")) {
                return problem("thread.size",
                               "Give a thread a size, like size=M6, or a diameter and pitch, not both.");
            }
            auto step = std::make_unique<ThreadFeature>(argText(a, "name", doc.uniqueName("Thread")),
                                                        argFeature(a, "body"), faces.front(), "");
            if (custom) {
                const double diameter = a.count("diameter") ? argNumber(a, "diameter") : 0;
                const double pitch = a.count("pitch") ? argNumber(a, "pitch") : 0;
                if (!(diameter > 0) || !(pitch > 0)) {
                    return problem(
                        "thread.size",
                        "A thread of its own size needs both a diameter and a pitch of more than 0 mm, "
                        "like diameter=40 pitch=3.");
                }
                step->setCustom(diameter, pitch);
            } else {
                const std::string size = argText(a, "size", "M6");
                if (!step->setSize(size)) {
                    std::string known;
                    for (const auto& screw : screwSizes()) known += (known.empty() ? "" : ", ") + screw.name;
                    return problem("thread.size", "SketchBillet doesn't know the thread size " + size +
                                                      ". It knows " + known +
                                                      "; or give a diameter and pitch.");
                }
            }
            const double length = a.count("length") ? argNumber(a, "length") : 0.0;
            const double fit = a.count("fit") ? argNumber(a, "fit") : 0.2;
            if (!(length >= 0)) return problem("thread.length", "A thread's length can't be less than 0 mm.");
            if (!(fit >= 0))
                return problem("thread.fit", "A thread's fit can't be less than 0 mm, like fit=0.2.");
            step->setLength(length);
            step->setFit(fit);
            step->setLeftHanded(argText(a, "hand", "right") == "left");
            const std::string profile = argText(a, "profile", "iso");
            step->setProfile(profile == "square"  ? kernel::ThreadProfile::Square
                             : profile == "round" ? kernel::ThreadProfile::Round
                                                  : kernel::ThreadProfile::Iso);
            return std::make_unique<AddFeatureCommand>(std::move(step));
        });

    r.add(
        {"feature.add_mirror",
         "Mirror",
         "A mirror image, across a plane, of what steps did (holes, and extrudes and revolves that join or "
         "cut), or of a whole body, joined to it. Model half a part and mirror it to make the whole.",
         {{"steps",
           ArgType::FeatureList,
           "The steps to mirror, like Hole1, or Hole1,Extrude2. One step that makes a body of its own, like "
           "Box1, mirrors its whole body, like body=. Give this, or body.",
           false,
           {}},
          {"body",
           ArgType::FeatureRef,
           "Mirror this whole body, like Box1. With steps: the body to change, default the body the last "
           "step's body became.",
           false,
           {}},
          {"plane",
           ArgType::Choice,
           "The plane to mirror across: yz (facing x: left and right swap), xz (facing y: front and back) or "
           "xy (facing z: top and bottom). Default yz.",
           false,
           {"yz", "xz", "xy"}},
          {"offset",
           ArgType::Number,
           "How far the plane is from 0 along its normal, in mm. Default 0.",
           false,
           {}},
          {"face",
           ArgType::Face,
           "Instead of plane: a flat face of the body to mirror across, like its cut side, picked in the "
           "app; on "
           "the command line its number as `sketchbillet_cli open <design.sb> --faces <body>` lists it.",
           false,
           {}},
          {"name", ArgType::Text, "Step name. Default Mirror1, Mirror2, ...", false, {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            auto problem = [](std::string code, std::string message) {
                return std::make_unique<ProblemCommand>(
                    Diagnostic{std::move(code), Severity::Error, std::move(message), {}});
            };
            auto steps = argFeatures(a, "steps");
            FeatureId body = argFeature(a, "body");
            if (steps.empty() && body.isNil()) {
                return problem("mirror.what",
                               "Say what to mirror: steps=, like steps=Hole1, or body=, for a whole body.");
            }
            if (const auto problems = repeatableSteps(doc, steps, body, "mirror"); problems)
                return problem("mirror.not_repeatable", *problems);
            MirrorPlane plane;
            if (const auto face = argFace(a, "face")) {
                plane.kind = MirrorPlane::Kind::Face;
                plane.face = *face;
            } else {
                const std::string p = argText(a, "plane", "yz");
                plane.kind = p == "xz"   ? MirrorPlane::Kind::XZ
                             : p == "xy" ? MirrorPlane::Kind::XY
                                         : MirrorPlane::Kind::YZ;
                plane.offset = argNumber(a, "offset", 0);
            }
            return std::make_unique<AddFeatureCommand>(std::make_unique<MirrorFeature>(
                argText(a, "name", doc.uniqueName("Mirror")), body, std::move(steps), plane));
        });

    for (const bool fillet : {true, false}) {
        const std::string word = fillet ? "Fillet" : "Chamfer";
        const std::string size = fillet ? "radius" : "distance";
        r.add({fillet ? "feature.add_fillet" : "feature.add_chamfer",
               word,
               fillet ? "Rounds edges of a body: each edge becomes a round face of a radius."
                      : "Bevels edges of a body: each edge is cut off by a flat face, the same distance back "
                        "along both faces it joins.",
               {{"body", ArgType::FeatureRef, "The step whose body it changes, like Extrude1.", true, {}},
                {"edges",
                 ArgType::GeometryList,
                 "The edges, picked in the app. On the command line, their numbers as `sketchbillet_cli "
                 "elements` lists them, like 3,7.",
                 true,
                 {}},
                {size,
                 ArgType::Number,
                 fillet ? "The round's radius, in mm. Default 1."
                        : "How far back from each edge, in mm. Default 1.",
                 false,
                 {}},
                {"name", ArgType::Text, "Step name. Default " + word + "1, " + word + "2, ...", false, {}}}},
              [fillet, word, size](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
                  const std::string name = argText(a, "name", doc.uniqueName(word));
                  const double amount = a.count(size) ? argNumber(a, size) : 1.0;
                  if (fillet) {
                      return std::make_unique<AddFeatureCommand>(std::make_unique<FilletFeature>(
                          name, argFeature(a, "body"), argGeometry(a, "edges"), amount));
                  }
                  return std::make_unique<AddFeatureCommand>(std::make_unique<ChamferFeature>(
                      name, argFeature(a, "body"), argGeometry(a, "edges"), amount));
              });
    }

    r.add({"feature.set_edges",
           "Pick edges again",
           "Changes which edges a Fillet or Chamfer changes: for when an earlier change took its edges away.",
           {{"feature", ArgType::FeatureRef, "The Fillet or Chamfer, like Fillet1.", true, {}},
            {"edges",
             ArgType::GeometryList,
             "The edges of its body, picked in the app. On the command line, their numbers as "
             "`sketchbillet_cli "
             "elements` lists them for the body it changes, like 3,7.",
             true,
             {}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              return std::make_unique<SetEdgesCommand>(argFeature(a, "feature"), argGeometry(a, "edges"));
          });

    r.add({"feature.delete",
           "Delete step",
           "Deletes a step that no other step uses.",
           {{"feature", ArgType::FeatureRef, "The step to delete.", true, {}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              return std::make_unique<DeleteFeatureCommand>(argFeature(a, "feature"));
          });

    r.add({"feature.duplicate",
           "Duplicate step",
           "Copies a step, and every step it uses, as new steps at the rollback marker: the end of the "
           "design, unless it's rolled back.",
           {{"feature", ArgType::FeatureRef, "The step to copy.", true, {}}}},
          [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              const FeatureId id = argFeature(a, "feature");
              const auto* f = doc.find(id);
              return std::make_unique<AddFeaturesCommand>(
                  copySteps(doc, {id}), std::vector<Material>{},
                  "Duplicate " + (f ? f->name() : std::string("step")));
          });

    r.add(
        {"feature.import",
         "Import a part",
         "Adds a part made in another program, from a STEP (.step or .stp), STL or 3MF file, as a new body. "
         "A copy of the file is kept in the design, so it opens anywhere; feature.reload_import reads the "
         "file again after it changes.",
         {{"file", ArgType::Text, "The file, like bracket.step, knob.stl or case.3mf.", true, {}},
          {"unit", ArgType::Choice,
           "For STL files, which don't say: the unit their numbers are in. Default mm.", false, unitChoices},
          {"name", ArgType::Text, "Its name. Default the file's name, like bracket.", false, {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            auto read = readImportFile(argText(a, "file"));
            if (!read.issues.empty()) return std::make_unique<ReportCommand>(std::move(read.issues));
            const bool hasUnit = a.count("unit") > 0;
            if (hasUnit && read.format != ImportFormat::Stl) {
                return std::make_unique<ReportCommand>(
                    Diagnostics{{"import.unit",
                                 Severity::Error,
                                 "STEP and 3MF files say what unit they're in, so unit= is only for STL "
                                 "files. Leave it out.",
                                 {}}});
            }
            std::string name = argText(a, "name");
            if (name.empty()) {
                // The file's name, like "bracket"; "bracket1", "bracket2", ... if that's taken.
                name = read.stem.empty() ? "Import" : read.stem;
                for (std::size_t i = 0; i < doc.featureCount(); ++i)
                    if (doc.featureAt(i).name() == name) name = doc.uniqueName(name);
            }
            auto step = std::make_unique<ImportFeature>(std::move(name), read.format, std::move(read.content),
                                                        std::move(read.source));
            if (hasUnit) step->setUnit(parseLengthUnit(argText(a, "unit")).value_or(LengthUnit::Millimeter));
            return std::make_unique<AddFeatureCommand>(std::move(step));
        });

    r.add(
        {"feature.reload_import",
         "Reload import from file",
         "Reads an imported part's file again, from where it was imported, so the design follows changes "
         "made to it in the other program.",
         {{"feature", ArgType::FeatureRef, "The Import step, like bracket.", true, {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            // The file is read now, so undo and redo put back exactly these contents.
            const auto* f = doc.find(argFeature(a, "feature"));
            if (!f || f->type() != FeatureType::Import) {
                const std::string name = f ? f->name() : std::string("That step");
                return std::make_unique<ReportCommand>(Diagnostics{
                    {"import.not_import",
                     Severity::Error,
                     name + " isn't an imported part, so there's no file to read again. Pick an Import step.",
                     {}}});
            }
            const auto& im = static_cast<const ImportFeature&>(*f);
            auto read = readImportFile(im.source());
            if (!read.issues.empty()) return std::make_unique<ReportCommand>(std::move(read.issues));
            auto copy = im.clone();
            static_cast<ImportFeature&>(*copy).setContent(read.format, std::move(read.content),
                                                          std::move(read.source));
            return std::make_unique<EditFeatureCommand>(std::move(copy));
        });

    r.add({"feature.unlink",
           "Unlink copy",
           "Turns a linked copy into a copy of its own, so it stops changing when the original does. It "
           "gets copies of the original's steps, to change on their own.",
           {{"feature", ArgType::FeatureRef, "The linked copy, like Copy1.", true, {}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              return std::make_unique<UnlinkCopyCommand>(argFeature(a, "feature"));
          });

    r.add({"feature.suppress",
           "Turn steps off or on",
           "Turns steps off, so they aren't built, or back on. Steps that use a step that's off are blocked "
           "until it's on again.",
           {{"steps",
             ArgType::FeatureList,
             "The steps, as names separated by commas, like Box1,Hole.",
             true,
             {}},
            {"off",
             ArgType::Bool,
             "true to turn them off, false to turn them back on. Default true.",
             false,
             {}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              return std::make_unique<SuppressFeaturesCommand>(argFeatures(a, "steps"),
                                                               argBool(a, "off", true));
          });

    r.add({"feature.reference",
           "Use for reference",
           "Keeps bodies only for reference: drawn see-through, to sketch on or design around (like a phone "
           "a case must fit), but with no mass, and left out of exports, printing and overlap checks. Or "
           "makes them bodies again.",
           {{"steps",
             ArgType::FeatureList,
             "The steps that make the bodies, as names separated by commas, like Phone,Box1.",
             true,
             {}},
            {"on",
             ArgType::Bool,
             "true to keep them for reference only, false to make them bodies again. Default true.",
             false,
             {}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              return std::make_unique<ReferenceFeaturesCommand>(argFeatures(a, "steps"),
                                                                argBool(a, "on", true));
          });

    r.add({"timeline.rollback",
           "Roll back",
           "Moves the rollback marker. The steps after it are kept but not built, so you see the part as it "
           "was then. A new step goes in at the marker, and steps after it that used the same body use the "
           "new one instead.",
           {{"after",
             ArgType::FeatureRef,
             "The step the marker goes just after, like Corners. Leave it out to use to.",
             false,
             {}},
            {"to",
             ArgType::Choice,
             "start (before the first step) or end (every step built). Use it instead of after.",
             false,
             {"start", "end"}}}},
          [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              const bool after = a.count("after") > 0, to = a.count("to") > 0;
              if (after == to) {
                  return std::make_unique<ProblemCommand>(
                      Diagnostic{"timeline.where",
                                 Severity::Error,
                                 "Say where the marker goes: after=<step>, or to=start or to=end.",
                                 {}});
              }
              if (to) {
                  return std::make_unique<RollbackCommand>(argText(a, "to") == "start" ? 0
                                                                                       : doc.featureCount());
              }
              return std::make_unique<RollbackCommand>(doc.indexOf(argFeature(a, "after")).value_or(0) + 1);
          });

    r.add({"timeline.move",
           "Move in the timeline",
           "Moves a step to another place in the order. A step must come after the steps it uses, and before "
           "the steps that use it.",
           {{"feature", ArgType::FeatureRef, "The step to move, like Fillet2.", true, {}},
            {"before", ArgType::FeatureRef, "Put it just before this step, like Shell1.", false, {}},
            {"after", ArgType::FeatureRef, "Or just after this step.", false, {}},
            {"to", ArgType::Choice, "Or start (first) or end (last).", false, {"start", "end"}}}},
          [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              const int given = int(a.count("before")) + int(a.count("after")) + int(a.count("to"));
              if (given != 1) {
                  return std::make_unique<ProblemCommand>(Diagnostic{
                      "timeline.where",
                      Severity::Error,
                      "Say where it goes, one way: before=<step>, after=<step>, or to=start or to=end.",
                      {}});
              }
              const auto step = argFeature(a, "feature");
              const std::size_t at = doc.indexOf(step).value_or(0);
              std::size_t to = 0;
              if (a.count("to")) {
                  to = argText(a, "to") == "start" ? 0 : doc.featureCount() - 1;
              } else {
                  const bool before = a.count("before") > 0;
                  const auto other = argFeature(a, before ? "before" : "after");
                  if (other == step) {
                      return std::make_unique<ProblemCommand>(
                          Diagnostic{"timeline.where",
                                     Severity::Error,
                                     "A step can't go before or after itself. Pick another step.",
                                     {}});
                  }
                  // Its place in the order without the step that moves, then just before or after it.
                  std::size_t place = doc.indexOf(other).value_or(0);
                  if (at < place) --place;
                  to = before ? place : place + 1;
              }
              return std::make_unique<MoveFeatureCommand>(step, to);
          });

    r.add({"folder.add",
           "New folder",
           "Puts steps that are next to each other in the feature tree into a folder. Folders only keep the "
           "tree tidy; they don't change what's built.",
           {{"steps",
             ArgType::FeatureList,
             "The steps, as names separated by commas, like Hole,Slot.",
             true,
             {}},
            {"name", ArgType::Text, "The folder's name. Default Folder1, Folder2, ...", false, {}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              return std::make_unique<AddFolderCommand>(argFeatures(a, "steps"), argText(a, "name"));
          });

    r.add({"folder.rename",
           "Rename folder",
           "Gives a folder a new name.",
           {{"folder", ArgType::FolderRef, "The folder to rename.", true, {}},
            {"name", ArgType::Text, "Its new name. No other folder may have it.", true, {}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              return std::make_unique<RenameFolderCommand>(argFolder(a, "folder"), argText(a, "name"));
          });

    r.add({"folder.delete",
           "Remove folder",
           "Removes a folder but keeps its steps.",
           {{"folder", ArgType::FolderRef, "The folder to remove.", true, {}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              return std::make_unique<DeleteFolderCommand>(argFolder(a, "folder"));
          });

    // --- Assemblies ----------------------------------------------------------

    r.add({"assembly.new",
           "Make assembly",
           "Makes this new, empty design an assembly: a design made of parts placed together, instead of "
           "steps. Put parts in it with component.new or component.insert.",
           {}},
          [](const Document&, const Args&) -> std::unique_ptr<Command> {
              return std::make_unique<MakeAssemblyCommand>();
          });

    r.add(
        {"component.new",
         "New part",
         "Adds an empty part, made inside the assembly, and a component of it.",
         {{"name", ArgType::Text, "The part's name, like Lid. Leave it out for Part1, Part2, ...", false, {}},
          {"at",
           ArgType::Vec3,
           "Where the part's origin goes in the assembly (mm). Leave it out for 0,0,0.",
           false,
           {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            std::string name = argText(a, "name");
            if (name.empty()) {
                for (int n = 1; name.empty() || doc.findPart(std::string_view(name)); ++n)
                    name = "Part" + std::to_string(n);
            }
            if (doc.findPart(std::string_view(name))) {
                return std::make_unique<ProblemCommand>(
                    error("assembly.part_taken", doc.name() + " has a part called " + name +
                                                     " already. Pick another name, or add more of it with "
                                                     "component.add part=\"" +
                                                     name + "\"."));
            }
            kernel::Placement at;
            at.origin = argVec3(a, "at");
            return std::make_unique<InsertPartCommand>(std::make_unique<Document>(DocKind::Part, name), 1,
                                                       at);
        });

    // The components a command acts on, by name; or why it can't find one.
    auto componentNamed = [](const Document& doc, const Args& a,
                             const char* arg) -> std::pair<const Component*, std::unique_ptr<Command>> {
        const std::string name = argText(a, arg);
        if (const auto* c = doc.findComponent(std::string_view(name))) return {c, nullptr};
        if (doc.kind() != DocKind::Assembly) {
            return {nullptr,
                    std::make_unique<ProblemCommand>(
                        error("assembly.not_assembly",
                              doc.name() + " is a part, not an assembly, so it has no components. Start an "
                                           "assembly in a new design with assembly.new."))};
        }
        std::string names;
        for (const auto& c : doc.components()) names += (names.empty() ? "" : ", ") + c.name;
        return {nullptr,
                std::make_unique<ProblemCommand>(
                    error("assembly.no_component",
                          doc.name() + " has no component called " + name + "." +
                              (names.empty() ? std::string(" It has none yet: put one in with component.new.")
                                             : " Its components are: " + names + ".")))};
    };
    auto count = [](const Args& a) {
        const auto it = a.find("count");
        if (it == a.end()) return 1;
        const auto* n = std::get_if<std::int64_t>(&it->second);
        return n ? static_cast<int>(std::clamp<std::int64_t>(*n, -1, 1000)) : 1;
    };

    r.add(
        {"component.add",
         "Add components",
         "Puts more of a part the assembly has already in it, in a row.",
         {{"part", ArgType::Text, "The part's name, like Wheel.", true, {}},
          {"count", ArgType::Integer, "How many, from 1 to 100. Leave it out for 1.", false, {}},
          {"at", ArgType::Vec3, "Where the first one's origin goes (mm). Leave it out for 0,0,0.", false, {}},
          {"step", ArgType::Vec3, "How far each one is from the one before (mm), like 30,0,0.", false, {}}}},
        [count](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            Diagnostic problem;
            const auto* part = partNamed(doc, argText(a, "part"), problem);
            if (!part) return std::make_unique<ProblemCommand>(problem);
            kernel::Placement at;
            at.origin = argVec3(a, "at");
            return std::make_unique<AddComponentsCommand>(part->id(), count(a), at, argVec3(a, "step"));
        });

    r.add({"component.ground",
           "Ground",
           "Fixes a component where it is, or lets it go. Other components are placed from grounded ones.",
           {{"component", ArgType::Text, "The component, like Body 1.", true, {}},
            {"grounded",
             ArgType::Bool,
             "true to fix it, false to let it go. Leave it out for true.",
             false,
             {}}}},
          [componentNamed](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              auto [c, problem] = componentNamed(doc, a, "component");
              if (!c) return std::move(problem);
              return std::make_unique<GroundComponentCommand>(c->id, argBool(a, "grounded", true));
          });

    r.add(
        {"component.place",
         "Move component",
         "Puts a component somewhere else in the assembly, facing another way if you like.",
         {{"component", ArgType::Text, "The component, like Wheel 2.", true, {}},
          {"origin", ArgType::Vec3, "Where its part's origin goes (mm).", true, {}},
          {"x", ArgType::Vec3, "Which way its part's x faces. Leave it out to keep it as it is.", false, {}},
          {"z",
           ArgType::Vec3,
           "Which way its part's z faces. Leave it out to keep it as it is.",
           false,
           {}}}},
        [componentNamed](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            auto [c, problem] = componentNamed(doc, a, "component");
            if (!c) return std::move(problem);
            kernel::Placement p = c->placement;
            p.origin = argVec3(a, "origin");
            if (a.count("x")) p.xAxis = argVec3(a, "x");
            if (a.count("z")) p.zAxis = argVec3(a, "z");
            return std::make_unique<PlaceComponentCommand>(c->id, p);
        });

    r.add({"component.rename",
           "Rename component",
           "Gives a component a new name.",
           {{"component", ArgType::Text, "The component, like Wheel 1.", true, {}},
            {"name", ArgType::Text, "Its new name. No other component may have it.", true, {}}}},
          [componentNamed](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              auto [c, problem] = componentNamed(doc, a, "component");
              if (!c) return std::move(problem);
              return std::make_unique<RenameComponentCommand>(c->id, argText(a, "name"));
          });

    r.add({"component.delete",
           "Delete component",
           "Takes a component out of the assembly. Its part goes too when no other component uses it.",
           {{"component", ArgType::Text, "The component, like Wheel 4.", true, {}}}},
          [componentNamed](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              auto [c, problem] = componentNamed(doc, a, "component");
              if (!c) return std::move(problem);
              return std::make_unique<DeleteComponentCommand>(c->id);
          });

    // --- Joints --------------------------------------------------------------

    const std::vector<std::string> jointKinds{"rigid", "revolute", "slider"};
    const std::string sideHelp =
        " A component, and what's picked on it: Wheel 1:edge:3 (an edge's number, as sketchbillet_cli open "
        "--edges lists it; a round edge's center), Base 1:face:6 (a face's center), Arm 1:corner:2, or just "
        "Wheel 1 (its part's origin). Add :start or :end for a straight edge's end. A part with more than "
        "one body names it too: Wheel 1:Hub:edge:3.";
    // A joint's value in its units: degrees for a revolute joint, mm for a slider.
    auto jointUnits = [](JointKind kind, double v) {
        return kind == JointKind::Revolute ? v * std::numbers::pi / 180.0 : v;
    };
    auto jointKindOf = [](const std::string& text) {
        return text == "revolute" ? JointKind::Revolute
               : text == "slider" ? JointKind::Slider
                                  : JointKind::Rigid;
    };
    // The settings joint.add and joint.set share.
    auto applyJointArgs = [jointUnits, jointKindOf](Joint& j, const Args& a) {
        if (a.count("kind")) {
            const JointKind kind = jointKindOf(argText(a, "kind"));
            if (kind != j.kind) {
                // Another kind of motion: its value and limits meant something else.
                j.kind = kind;
                j.value = j.rest = 0;
                j.lowest.reset();
                j.highest.reset();
            }
        }
        if (const auto it = a.find("a"); it != a.end()) j.a = std::get<JointOrigin>(it->second);
        if (const auto it = a.find("b"); it != a.end()) j.b = std::get<JointOrigin>(it->second);
        if (a.count("flip")) j.flip = argBool(a, "flip", false);
        if (a.count("angle")) j.angle = argNumber(a, "angle") * std::numbers::pi / 180.0;
        if (a.count("offset")) j.offset = argNumber(a, "offset");
        if (a.count("limits") && !argBool(a, "limits", true)) {
            j.lowest.reset();
            j.highest.reset();
        }
        if (a.count("lowest")) j.lowest = jointUnits(j.kind, argNumber(a, "lowest"));
        if (a.count("highest")) j.highest = jointUnits(j.kind, argNumber(a, "highest"));
        if (a.count("value")) j.value = jointUnits(j.kind, argNumber(a, "value"));
        if (a.count("rest")) j.rest = jointUnits(j.kind, argNumber(a, "rest"));
        if (a.count("off")) j.off = argBool(a, "off", false);
    };
    auto jointSettings = [&jointKinds](bool adding) {
        std::vector<ArgSpec> out;
        if (!adding) out.push_back({"joint", ArgType::Text, "The joint, like Joint1.", true, {}});
        out.push_back({"kind", ArgType::Choice,
                       adding
                           ? "rigid (fixed together), revolute (turns, like a hinge) or slider (slides). "
                             "Default rigid."
                           : "rigid, revolute or slider. Changing it sets its value and limits back to none.",
                       false, jointKinds});
        out.push_back({"a",
                       ArgType::JointSide,
                       adding ? "The side that stays, on one component." : "Its first side, again.",
                       adding,
                       {}});
        out.push_back(
            {"b",
             ArgType::JointSide,
             adding ? "The side that moves to meet it, on another component." : "Its second side, again.",
             adding,
             {}});
        out.push_back({"value",
                       ArgType::Number,
                       "How far it's turned (degrees, revolute) or slid (mm, slider). Default 0.",
                       false,
                       {}});
        out.push_back(
            {"lowest", ArgType::Number, "Its value's lowest (degrees or mm). Default none.", false, {}});
        out.push_back(
            {"highest", ArgType::Number, "Its value's highest (degrees or mm). Default none.", false, {}});
        if (!adding)
            out.push_back({"limits", ArgType::Bool, "false to take its lowest and highest away.", false, {}});
        out.push_back({"rest",
                       ArgType::Number,
                       "Where Reset Joints puts its value back to (degrees or mm). Default 0.",
                       false,
                       {}});
        out.push_back({"flip",
                       ArgType::Bool,
                       "true to turn the second side round, so the two point the same way. Default false: "
                       "they point at each other, like a peg dropped into a hole.",
                       false,
                       {}});
        out.push_back({"angle",
                       ArgType::Number,
                       "Turns the second side about the joint (degrees). Default 0.",
                       false,
                       {}});
        out.push_back({"offset",
                       ArgType::Number,
                       "A gap between the two sides, along the joint (mm). Default 0.",
                       false,
                       {}});
        out.push_back({"off", ArgType::Bool, "true to turn it off: it places nothing.", false, {}});
        out.push_back({"name",
                       ArgType::Text,
                       adding ? "Its name. Default Joint1, Joint2, ..." : "A new name for it.",
                       false,
                       {}});
        return out;
    };
    auto jointNamed = [](const Document& doc,
                         const Args& a) -> std::pair<const Joint*, std::unique_ptr<Command>> {
        const std::string name = argText(a, "joint");
        if (const auto* j = doc.findJoint(std::string_view(name))) return {j, nullptr};
        std::string names;
        for (const auto& j : doc.joints()) names += (names.empty() ? "" : ", ") + j.name;
        return {nullptr, std::make_unique<ProblemCommand>(error(
                             "joint.not_found",
                             doc.name() + " has no joint called " + name + "." +
                                 (names.empty() ? std::string(" It has none yet: add one with joint.add.")
                                                : " Its joints are: " + names + ".")))};
    };

    r.add(
        {"joint.add", "Add joint",
         "Joins two components: the second one moves so its side meets the first's, the two pointing at "
         "each other, and it can still turn (revolute) or slide (slider) there, or not move at all (rigid)." +
             sideHelp,
         jointSettings(true)},
        [applyJointArgs](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            Joint j;
            j.name = argText(a, "name");
            applyJointArgs(j, a);
            if (doc.kind() == DocKind::Assembly && j.name.empty()) j.name = doc.uniqueJointName();
            return std::make_unique<AddJointCommand>(std::move(j));
        });

    r.add({"joint.set", "Change joint",
           "Changes a joint: how far it's turned or slid (value), its kind, its sides, limits and the rest. "
           "Settings left out stay as they are." +
               sideHelp,
           jointSettings(false)},
          [applyJointArgs, jointNamed](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              auto [found, problem] = jointNamed(doc, a);
              if (!found) return std::move(problem);
              Joint j = *found;
              applyJointArgs(j, a);
              if (a.count("name")) j.name = argText(a, "name");
              return std::make_unique<SetJointCommand>(std::move(j));
          });

    r.add(
        {"joint.delete",
         "Delete joint",
         "Takes a joint out. The component it placed goes back to its own place: where it was before it was "
         "joined.",
         {{"joint", ArgType::Text, "The joint, like Joint1.", true, {}}}},
        [jointNamed](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            auto [found, problem] = jointNamed(doc, a);
            if (!found) return std::move(problem);
            return std::make_unique<DeleteJointCommand>(found->id);
        });

    r.add({"joint.reset",
           "Reset joints",
           "Puts joints back to their rest values (rest=, 0 unless it's set): the cover shut, the arm down.",
           {{"joint",
             ArgType::Text,
             "Just this joint, like Joint1. Leave it out for every joint.",
             false,
             {}}}},
          [jointNamed](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              if (!a.count("joint")) return std::make_unique<ResetJointsCommand>();
              auto [found, problem] = jointNamed(doc, a);
              if (!found) return std::move(problem);
              return std::make_unique<ResetJointsCommand>(std::vector<JointId>{found->id});
          });

    // Exploded views: a view by its name, a step by its number, and components
    // as a list of names.
    auto viewNamed = [](const Document& doc,
                        const Args& a) -> std::pair<const ExplodedView*, std::unique_ptr<Command>> {
        const std::string name = argText(a, "view");
        if (const auto* v = doc.findExplodedView(std::string_view(name))) return {v, nullptr};
        std::string names;
        for (const auto& v : doc.explodedViews()) names += (names.empty() ? "" : ", ") + v.name;
        return {nullptr, std::make_unique<ProblemCommand>(error(
                             "explode.not_found",
                             doc.name() + " has no exploded view called " + name + "." +
                                 (names.empty() ? std::string(" It has none yet: add one with explode.add.")
                                                : " Its exploded views are: " + names + ".")))};
    };
    auto stepNumbered = [](const ExplodedView& v,
                           const Args& a) -> std::pair<std::size_t, std::unique_ptr<Command>> {
        const auto it = a.find("step");
        const auto* n = it == a.end() ? nullptr : std::get_if<std::int64_t>(&it->second);
        if (n && *n >= 1 && static_cast<std::size_t>(*n) <= v.steps.size())
            return {static_cast<std::size_t>(*n - 1), nullptr};
        const std::string asked = n ? std::to_string(*n) : "none";
        return {0, std::make_unique<ProblemCommand>(error(
                       "explode.no_step",
                       v.steps.empty()       ? v.name + " has no steps yet: add one with explode.add_step."
                       : v.steps.size() == 1 ? v.name + " has only step 1, so there's no step " + asked + "."
                                             : v.name + " has steps 1 to " + std::to_string(v.steps.size()) +
                                                   ", so there's no step " + asked + "."))};
    };
    auto componentsNamed =
        [componentNamed](const Document& doc,
                         const Args& a) -> std::pair<std::vector<ComponentId>, std::unique_ptr<Command>> {
        std::vector<ComponentId> out;
        const std::string list = argText(a, "components");
        std::size_t at = 0;
        while (at <= list.size()) {
            auto end = list.find(',', at);
            if (end == std::string::npos) end = list.size();
            std::string name = list.substr(at, end - at);
            const auto first = name.find_first_not_of(' ');
            const auto last = name.find_last_not_of(' ');
            name = first == std::string::npos ? "" : name.substr(first, last - first + 1);
            if (!name.empty()) {
                Args one{{"component", name}};
                auto [c, problem] = componentNamed(doc, one, "component");
                if (!c) return {std::vector<ComponentId>{}, std::move(problem)};
                if (std::find(out.begin(), out.end(), c->id) == out.end()) out.push_back(c->id);
            }
            at = end + 1;
        }
        if (out.empty()) {
            return {std::vector<ComponentId>{},
                    std::make_unique<ProblemCommand>(error(
                        "explode.no_components",
                        "Say which components the step slides, like components=\"Wheel 1, Wheel 2\"."))};
        }
        return {out, nullptr};
    };
    const std::vector<ArgSpec> stepSettings = {
        {"components", ArgType::Text, "The components it slides, like \"Wheel 1, Wheel 2\".", true, {}},
        {"direction", ArgType::Vec3, "Which way, like 0,0,1 for up or 0,-1,0 to the front.", true, {}},
        {"distance", ArgType::Number, "How far, in mm.", true, {}}};

    r.add({"explode.add",
           "Add exploded view",
           "Adds an exploded view: the components pulled apart, step by step, to show how they go together. "
           "It never moves the components themselves. Add its steps with explode.add_step.",
           {{"name",
             ArgType::Text,
             "Its name. Default the next free one of Exploded 1, Exploded 2, ...",
             false,
             {}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              ExplodedView v;
              v.name = argText(a, "name");
              return std::make_unique<AddExplodedViewCommand>(std::move(v));
          });

    {
        auto args = stepSettings;
        args.insert(args.begin(), {"view", ArgType::Text, "The exploded view, like Exploded 1.", true, {}});
        r.add({"explode.add_step", "Add explode step",
               "Adds a step to an exploded view: it slides some components along a direction, by a distance, "
               "after the steps before it.",
               args},
              [viewNamed, componentsNamed](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
                  auto [found, problem] = viewNamed(doc, a);
                  if (!found) return std::move(problem);
                  auto [components, problem2] = componentsNamed(doc, a);
                  if (components.empty()) return std::move(problem2);
                  ExplodedView v = *found;
                  v.steps.push_back({{}, components, argVec3(a, "direction"), argNumber(a, "distance")});
                  return std::make_unique<SetExplodedViewCommand>(std::move(v));
              });
    }

    {
        auto args = stepSettings;
        for (auto& arg : args) {
            arg.required = false;
            arg.description += " Left out, it stays as it is.";
        }
        args.insert(args.begin(), {"step", ArgType::Integer, "Which step: 1 for the first.", true, {}});
        args.insert(args.begin(), {"view", ArgType::Text, "The exploded view, like Exploded 1.", true, {}});
        r.add({"explode.set_step", "Change explode step",
               "Changes a step of an exploded view: what it slides, which way, or how far.", args},
              [viewNamed, stepNumbered, componentsNamed](const Document& doc,
                                                         const Args& a) -> std::unique_ptr<Command> {
                  auto [found, problem] = viewNamed(doc, a);
                  if (!found) return std::move(problem);
                  auto [index, problem2] = stepNumbered(*found, a);
                  if (problem2) return std::move(problem2);
                  ExplodedView v = *found;
                  auto& step = v.steps[index];
                  if (a.count("components")) {
                      auto [components, problem3] = componentsNamed(doc, a);
                      if (components.empty()) return std::move(problem3);
                      step.components = components;
                  }
                  if (a.count("direction")) step.direction = argVec3(a, "direction");
                  if (a.count("distance")) step.distance = argNumber(a, "distance");
                  return std::make_unique<SetExplodedViewCommand>(std::move(v));
              });
    }

    r.add({"explode.delete_step",
           "Delete explode step",
           "Takes a step out of an exploded view. The steps after it move up one.",
           {{"view", ArgType::Text, "The exploded view, like Exploded 1.", true, {}},
            {"step", ArgType::Integer, "Which step: 1 for the first.", true, {}}}},
          [viewNamed, stepNumbered](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              auto [found, problem] = viewNamed(doc, a);
              if (!found) return std::move(problem);
              auto [index, problem2] = stepNumbered(*found, a);
              if (problem2) return std::move(problem2);
              ExplodedView v = *found;
              v.steps.erase(v.steps.begin() + static_cast<std::ptrdiff_t>(index));
              return std::make_unique<SetExplodedViewCommand>(std::move(v));
          });

    r.add({"explode.rename",
           "Rename exploded view",
           "Gives an exploded view a new name.",
           {{"view", ArgType::Text, "The exploded view, like Exploded 1.", true, {}},
            {"name", ArgType::Text, "Its new name, like Wheels off.", true, {}}}},
          [viewNamed](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              auto [found, problem] = viewNamed(doc, a);
              if (!found) return std::move(problem);
              ExplodedView v = *found;
              v.name = argText(a, "name");
              return std::make_unique<SetExplodedViewCommand>(std::move(v));
          });

    r.add({"explode.delete",
           "Delete exploded view",
           "Takes an exploded view out. The components don't move: they never did.",
           {{"view", ArgType::Text, "The exploded view, like Exploded 1.", true, {}}}},
          [viewNamed](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              auto [found, problem] = viewNamed(doc, a);
              if (!found) return std::move(problem);
              return std::make_unique<DeleteExplodedViewCommand>(found->id);
          });

    r.add({"press_fit.add",
           "Mark press fit",
           "Marks two components as a press fit: meant to overlap a little, like a pin pushed into a hole a "
           "bit smaller than it, so it holds tight. Checking for overlaps leaves them out.",
           {{"a", ArgType::Text, "One component, like Axle 1.", true, {}},
            {"b", ArgType::Text, "The other, like Wheel 1.", true, {}}}},
          [componentNamed](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              auto [one, problem] = componentNamed(doc, a, "a");
              if (!one) return std::move(problem);
              auto [other, problem2] = componentNamed(doc, a, "b");
              if (!other) return std::move(problem2);
              return std::make_unique<AddPressFitCommand>(PressFit{{}, one->id, other->id});
          });

    r.add({"press_fit.delete",
           "Unmark press fit",
           "Takes away a press fit: the two components shouldn't overlap after all, and checking for "
           "overlaps looks at them again.",
           {{"a", ArgType::Text, "One component, like Axle 1.", true, {}},
            {"b", ArgType::Text, "The other, like Wheel 1.", true, {}}}},
          [componentNamed](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              auto [one, problem] = componentNamed(doc, a, "a");
              if (!one) return std::move(problem);
              auto [other, problem2] = componentNamed(doc, a, "b");
              if (!other) return std::move(problem2);
              return std::make_unique<DeletePressFitCommand>(one->id, other->id);
          });

    r.add({"part.make_inside",
           "Make part inside",
           "Makes a linked part an inside part: the assembly keeps its copy of the part and stops "
           "following the file. Later changes to the file don't change the assembly.",
           {{"part", ArgType::Text, "The part, like Wheel.", true, {}}}},
          [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              Diagnostic problem;
              const auto* part = partNamed(doc, argText(a, "part"), problem);
              if (!part) return std::make_unique<ProblemCommand>(problem);
              if (!doc.partLink(part->id())) {
                  return std::make_unique<ProblemCommand>(
                      error("part.inside_already", part->name() + " is an inside part already: it isn't "
                                                                  "linked to a file."));
              }
              std::vector<PartUpdate> changes;
              changes.push_back({part->id(), nullptr, std::nullopt});
              return std::make_unique<UpdatePartsCommand>(std::move(changes),
                                                          "Make " + part->name() + " inside");
          });

    // --- Sketches ------------------------------------------------------------

    r.add(
        {"feature.add_sketch",
         "Add sketch",
         "Adds an empty sketch on a plane, or on a flat face of a body. Draw in it with sketch.add_line and "
         "the other sketch commands.",
         {{"plane",
           ArgType::Choice,
           "xy (the ground), xz (standing, facing the front) or yz (standing, facing "
           "the right). Default xy.",
           false,
           {"xy", "xz", "yz"}},
          {"body",
           ArgType::FeatureRef,
           "To draw on a face: the step whose body has it, like Extrude1.",
           false,
           {}},
          {"face",
           ArgType::Face,
           "To draw on a face: a flat face of the body, picked in the app; on the command line its number as "
           "`sketchbillet_cli open <design.sb> --faces <body>` lists it, like 6. The sketch stays on the "
           "face "
           "when the body changes.",
           false,
           {}},
          {"on",
           ArgType::FeatureRef,
           "To draw on a construction plane: the Plane step, like Plane1. The sketch moves with the plane.",
           false,
           {}},
          {"name", ArgType::Text, "Step name. Default Sketch1, Sketch2, ...", false, {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            const auto p = argText(a, "plane", "xy");
            auto plane = p == "xz" ? SketchPlane::XZ : p == "yz" ? SketchPlane::YZ : SketchPlane::XY;
            const auto face = argFace(a, "face");
            if (face) plane = nearestPlane(face->signature.direction);
            const FeatureId on = argFeature(a, "on");
            if (!on.isNil()) {
                const auto* target = doc.find(on);
                if (!target || target->type() != FeatureType::Plane) {
                    return std::make_unique<ProblemCommand>(Diagnostic{
                        "sketch.not_a_plane",
                        Severity::Error,
                        (target ? target->name() : std::string("That step")) +
                            " isn't a construction plane. Use on= with a Plane step, like on=Plane1.",
                        {}});
                }
            }
            auto step = std::make_unique<SketchFeature>(argText(a, "name", doc.uniqueName("Sketch")), plane);
            if (face) step->setFace(SketchFace{argFeature(a, "body"), *face});
            if (!on.isNil()) step->setOnPlane(on);
            return std::make_unique<AddFeatureCommand>(std::move(step));
        });

    r.add(
        {"feature.add_plane",
         "Construction plane",
         "Adds a construction plane to sketch on, where there's no face: moved out from a base plane, a flat "
         "face or another plane, and turned at an angle. It isn't a body.",
         {{"plane",
           ArgType::Choice,
           "Start from a base plane: xy (the ground), xz (facing the front) or yz (facing the right). "
           "Default "
           "xy.",
           false,
           {"xy", "xz", "yz"}},
          {"body",
           ArgType::FeatureRef,
           "To start from a face: the step whose body has it, like Box1.",
           false,
           {}},
          {"face",
           ArgType::Face,
           "To start from a face: a flat face of the body, as `sketchbillet_cli open <design.sb> --faces "
           "<body>` "
           "numbers it, like 6.",
           false,
           {}},
          {"from",
           ArgType::FeatureRef,
           "To start from another construction plane: its Plane step.",
           false,
           {}},
          {"offset",
           ArgType::Number,
           "How far to move it, in mm, along the way it faces (after turning). Default 0.",
           false,
           {}},
          {"angle",
           ArgType::Number,
           "How far to turn it, in degrees, the right-hand way about its hinge. Default 0.",
           false,
           {}},
          {"hinge",
           ArgType::Choice,
           "The line it turns about: x or y, the starting plane's directions through its 0, 0. Default x.",
           false,
           {"x", "y"}},
          {"edge",
           ArgType::GeometryList,
           "Instead of hinge, starting from a face: a straight edge of that face to turn about, like 9.",
           false,
           {}},
          {"name", ArgType::Text, "Step name. Default Plane1, Plane2, ...", false, {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            auto problem = [](std::string code, std::string message) {
                return std::make_unique<ProblemCommand>(
                    Diagnostic{std::move(code), Severity::Error, std::move(message), {}});
            };
            PlaneFrom from;
            const auto p = argText(a, "plane", "xy");
            from.base = p == "xz" ? SketchPlane::XZ : p == "yz" ? SketchPlane::YZ : SketchPlane::XY;
            if (const auto face = argFace(a, "face")) {
                from.kind = PlaneFrom::Kind::Face;
                from.face = {argFeature(a, "body"), *face};
            } else if (const auto other = argFeature(a, "from"); !other.isNil()) {
                const auto* f = doc.find(other);
                if (!f || f->type() != FeatureType::Plane) {
                    return problem("plane.from",
                                   (f ? f->name() : std::string("That step")) +
                                       " isn't a construction plane. Use from= with a Plane step, like "
                                       "from=Plane1.");
                }
                from.kind = PlaneFrom::Kind::Plane;
                from.plane = other;
            }
            PlaneHinge hinge;
            hinge.kind = argText(a, "hinge", "x") == "y" ? PlaneHinge::Kind::Y : PlaneHinge::Kind::X;
            if (a.count("edge")) {
                const auto edges = argGeometry(a, "edge");
                if (edges.size() != 1 || from.kind != PlaneFrom::Kind::Face) {
                    return problem(
                        "plane.hinge",
                        "edge= is one straight edge of the face the plane starts from, like edge=9, "
                        "with body= and face=.");
                }
                hinge = {PlaneHinge::Kind::Edge, edges[0]};
            }
            auto step = std::make_unique<PlaneFeature>(argText(a, "name", doc.uniqueName("Plane")), from);
            step->setOffset(argNumber(a, "offset", 0));
            step->setAngle(argNumber(a, "angle", 0) * std::numbers::pi / 180.0);
            step->setHinge(hinge);
            return std::make_unique<AddFeatureCommand>(std::move(step));
        });

    r.add(
        {"feature.set_sketch_face",
         "Move sketch to a face",
         "Puts a sketch on a flat face of a body, or picks its face again after an earlier change took it "
         "away. What's drawn keeps its sketch x and y.",
         {{"feature", ArgType::FeatureRef, "The sketch, like Sketch2.", true, {}},
          {"body", ArgType::FeatureRef, "The step whose body has the face, like Extrude1.", true, {}},
          {"face",
           ArgType::Face,
           "A flat face of the body, picked in the app; on the command line its number as `sketchbillet_cli "
           "open <design.sb> --faces <body>` lists it.",
           true,
           {}}}},
        [](const Document&, const Args& a) -> std::unique_ptr<Command> {
            return std::make_unique<SetSketchFaceCommand>(
                argFeature(a, "feature"),
                SketchFace{argFeature(a, "body"), argFace(a, "face").value_or(GeometryRef{})});
        });

    const ArgSpec sketchArg{"sketch", ArgType::FeatureRef, "The sketch, like Sketch1.", true, {}};
    const ArgSpec constructionArg{"construction",
                                  ArgType::Bool,
                                  "true for helper geometry that isn't part of the shape. Default false.",
                                  false,
                                  {}};

    r.add({"sketch.add_point",
           "Add point",
           "Adds a point to a sketch.",
           {sketchArg,
            {"at", ArgType::Vec2, "Where, in mm on the sketch's plane, like 10,5.", true, {}},
            constructionArg,
            {"name", ArgType::Text, "Its name. Default Point1, Point2, ...", false, {}}}},
          [](const Document&, const Args& a) {
              return addEntity(argFeature(a, "sketch"), sketch::PointShape{argVec2(a, "at")},
                               argBool(a, "construction", false), argText(a, "name"), "Point");
          });

    r.add({"sketch.add_line",
           "Add line",
           "Adds a straight line to a sketch.",
           {sketchArg,
            {"from", ArgType::Vec2, "Its first end, in mm, like 0,0.", true, {}},
            {"to", ArgType::Vec2, "Its second end, in mm, like 40,0.", true, {}},
            constructionArg,
            {"name", ArgType::Text, "Its name. Default Line1, Line2, ...", false, {}}}},
          [](const Document&, const Args& a) {
              return addEntity(argFeature(a, "sketch"),
                               sketch::LineShape{argVec2(a, "from"), argVec2(a, "to")},
                               argBool(a, "construction", false), argText(a, "name"), "Line");
          });

    r.add(
        {"sketch.add_rectangle",
         "Add rectangle",
         "Adds a rectangle: four lines between two opposite corners, joined at the corners and kept level "
         "and "
         "upright, so only its place and size can change.",
         {sketchArg,
          {"from", ArgType::Vec2, "One corner, in mm, like 0,0.", true, {}},
          {"to", ArgType::Vec2, "The opposite corner, in mm, like 40,20.", true, {}},
          constructionArg}},
        [](const Document&, const Args& a) -> std::unique_ptr<Command> {
            const auto from = argVec2(a, "from"), to = argVec2(a, "to");
            const bool construction = argBool(a, "construction", false);
            return std::make_unique<EditSketchCommand>(
                argFeature(a, "sketch"), [=](sketch::Sketch& s, std::string& label) -> Diagnostics {
                    if (from.x == to.x || from.y == to.y) {
                        return {sketchProblem("sketch.rectangle",
                                              "A rectangle needs a width and a height: put the corners apart "
                                              "both left to right and up and down, like from=0,0 to=40,20.")};
                    }
                    const auto lines = addRectangle(s, from, to, construction);
                    label = "Add rectangle (" + s.find(lines.lines[0])->name + " to " +
                            s.find(lines.lines[3])->name + ")";
                    return {};
                });
        });

    r.add({"sketch.round_corner",
           "Round corner",
           "Rounds the corner where two lines meet: cuts both back and joins them with an arc that's tangent "
           "to "
           "both (a fillet). Things on the sharp corner move to a helper point where it was.",
           {sketchArg,
            {"at",
             ArgType::Text,
             "The corner: a line's end that's joined to another line's end, like Line1.end.",
             true,
             {}},
            {"radius", ArgType::Number, "The arc's radius, in mm.", true, {}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              const std::string at = argText(a, "at");
              const double radius = argNumber(a, "radius");
              return std::make_unique<EditSketchCommand>(
                  argFeature(a, "sketch"), [=](sketch::Sketch& s, std::string& label) -> Diagnostics {
                      const auto dot = at.rfind('.');
                      const auto* e = s.findEntity(at.substr(0, dot));
                      const auto ref = e && dot != std::string::npos
                                           ? sketch::pointFromKey(e->id, at.substr(dot + 1))
                                           : std::optional<sketch::PointRef>();
                      if (!ref) {
                          return {sketchProblem(
                              "sketch.round_corner",
                              "Name the corner by a line's end, like at=Line1.end. There's no " + at +
                                  " in this sketch.")};
                      }
                      RoundedCorner made;
                      if (auto problems = roundCorner(s, *ref, radius, &made); !problems.empty())
                          return problems;
                      label = "Round the corner at " + at + " (" + s.find(made.arc)->name + ")";
                      return {};
                  });
          });

    r.add(
        {"sketch.trim",
         "Trim",
         "Cuts away the piece of a line, circle or arc between the places nearest a point where other lines, "
         "circles and arcs cross it (or from one of them to its end). Something nothing crosses is deleted.",
         {sketchArg,
          {"item", ArgType::Text, "The line, circle or arc, like Line1.", true, {}},
          {"near",
           ArgType::Vec2,
           "A point on (or near) the piece to cut away, in mm, like 35,0.",
           true,
           {}}}},
        [](const Document&, const Args& a) -> std::unique_ptr<Command> {
            const std::string name = argText(a, "item");
            const auto near = argVec2(a, "near");
            return std::make_unique<EditSketchCommand>(
                argFeature(a, "sketch"), [=](sketch::Sketch& s, std::string& label) -> Diagnostics {
                    const auto* e = s.findEntity(name);
                    if (!e) {
                        return {sketchProblem("sketch.not_found",
                                              "There's nothing called " + name + " in this sketch.")};
                    }
                    const std::size_t before = s.entities.size();
                    if (auto problems = trim(s, e->id, near); !problems.empty()) return problems;
                    label = (s.entities.size() < before ? "Delete " : "Trim ") + name;
                    return {};
                });
        });

    r.add({"sketch.add_circle",
           "Add circle",
           "Adds a circle to a sketch.",
           {sketchArg,
            {"center", ArgType::Vec2, "Its center, in mm, like 20,10.", true, {}},
            {"radius", ArgType::Number, "Its radius, in mm.", true, {}},
            constructionArg,
            {"name", ArgType::Text, "Its name. Default Circle1, Circle2, ...", false, {}}}},
          [](const Document&, const Args& a) {
              return addEntity(argFeature(a, "sketch"),
                               sketch::CircleShape{argVec2(a, "center"), argNumber(a, "radius")},
                               argBool(a, "construction", false), argText(a, "name"), "Circle");
          });

    r.add({"sketch.add_arc",
           "Add arc",
           "Adds an arc (part of a circle) to a sketch. It goes counterclockwise from start to end.",
           {sketchArg,
            {"center", ArgType::Vec2, "The center of its circle, in mm.", true, {}},
            {"radius", ArgType::Number, "Its radius, in mm.", true, {}},
            {"start",
             ArgType::Number,
             "Where it starts, in degrees: 0 points right, 90 up. Default 0.",
             false,
             {}},
            {"end",
             ArgType::Number,
             "Where it ends, in degrees, counterclockwise from the start. Default 90.",
             false,
             {}},
            constructionArg,
            {"name", ArgType::Text, "Its name. Default Arc1, Arc2, ...", false, {}}}},
          [](const Document&, const Args& a) {
              return addEntity(
                  argFeature(a, "sketch"),
                  sketch::ArcShape{argVec2(a, "center"), argNumber(a, "radius"),
                                   argNumber(a, "start", 0) * kDegrees, argNumber(a, "end", 90) * kDegrees},
                  argBool(a, "construction", false), argText(a, "name"), "Arc");
          });

    r.add({"sketch.add_spline",
           "Add spline",
           "Adds a spline to a sketch: a smooth curve pulled towards its control points, or one through "
           "points you give. An open one starts at the first point and ends at the last.",
           {sketchArg,
            {"poles",
             ArgType::Vec2List,
             "Its control points, in mm, split by /, like 0,0/0,30/40,30/40,0. Give this or through.",
             false,
             {}},
            {"through",
             ArgType::Vec2List,
             "Points it passes through, in mm, split by /, like 0,0/20,15/40,0. SketchBillet works out the "
             "control points (one for each). Give this or poles.",
             false,
             {}},
            {"degree",
             ArgType::Integer,
             "How smooth: 1 (straight pieces) to 5. Default 3, or less if there are only 2 or 3 points.",
             false,
             {}},
            {"closed", ArgType::Bool, "true for a closed loop with no ends. Default false.", false, {}},
            constructionArg,
            {"name", ArgType::Text, "Its name. Default Spline1, Spline2, ...", false, {}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              const bool byPoles = a.count("poles") > 0, byThrough = a.count("through") > 0;
              if (byPoles == byThrough) {
                  return failingCommand(
                      argFeature(a, "sketch"),
                      {sketchProblem(
                          "sketch.spline_points",
                          "Give a spline either its control points (poles=0,0/0,30/40,30/40,0) or points it "
                          "passes through (through=0,0/20,15/40,0), not both.")});
              }
              auto points = argVec2List(a, byPoles ? "poles" : "through");
              const bool closed = argBool(a, "closed", false);
              const int most = std::max(1, static_cast<int>(points.size()) - 1);
              const int degree =
                  a.count("degree") ? static_cast<int>(argNumber(a, "degree")) : std::min(3, most);
              if (byThrough) {
                  auto poles = sketch::splinePolesThrough(points, degree, closed);
                  // Too few points or a bad degree: keep the points, so check() says what's wrong.
                  if (!poles.empty()) points = std::move(poles);
              }
              return addEntity(argFeature(a, "sketch"),
                               sketch::SplineShape{std::move(points), {}, degree, closed},
                               argBool(a, "construction", false), argText(a, "name"), "Spline");
          });

    r.add({"sketch.import_spline",
           "Import spline",
           "Adds a spline made from a file of points: one point per line, x then y (a spreadsheet's CSV "
           "works). SketchBillet "
           "remembers the file, so sketch.reload_spline can read it again after it changes.",
           {sketchArg,
            {"file", ArgType::Text, "The file of points, like wave.csv.", true, {}},
            {"through",
             ArgType::Bool,
             "true: the curve goes through every point; false: the points are its control points. Default "
             "true.",
             false,
             {}},
            {"unit", ArgType::Choice, "The unit of the file's numbers. Default mm.", false, unitChoices},
            {"degree",
             ArgType::Integer,
             "How smooth: 1 (straight pieces) to 5. Default 3, or less if there are only 2 or 3 points.",
             false,
             {}},
            {"closed", ArgType::Bool, "true for a closed loop with no ends. Default false.", false, {}},
            constructionArg,
            {"name", ArgType::Text, "Its name. Default Spline1, Spline2, ...", false, {}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              const auto sketchId = argFeature(a, "sketch");
              const std::string file = argText(a, "file");
              const auto unit = parseLengthUnit(argText(a, "unit", "mm")).value_or(LengthUnit::Millimeter);
              auto read = readPointsFile(file, unit);
              if (!read.issues.empty()) return failingCommand(sketchId, read.issues);
              const bool through = argBool(a, "through", true);
              const bool closed = argBool(a, "closed", false);
              const int most = std::max(1, static_cast<int>(read.points.size()) - 1);
              const int degree =
                  a.count("degree") ? static_cast<int>(argNumber(a, "degree")) : std::min(3, most);
              auto poles = polesFrom(read.points, through, degree, closed);
              if (poles.empty()) poles = read.points;  // too few for the degree: check() says so
              // The whole path, so reloading finds it from anywhere.
              std::error_code ec;
              const auto whole = std::filesystem::absolute(pathFrom(file), ec);
              sketch::SplineShape shape{std::move(poles), {}, degree, closed};
              shape.source = sketch::SplineSource{utf8Of(ec ? pathFrom(file) : whole), through, unit};
              return addEntity(sketchId, std::move(shape), argBool(a, "construction", false),
                               argText(a, "name"), "Spline");
          });

    r.add({"sketch.reload_spline",
           "Reload spline from file",
           "Reads an imported spline's file of points again, so the spline follows changes made to it. "
           "Constraints "
           "on control points it doesn't have anymore are removed.",
           {sketchArg, {"spline", ArgType::Text, "The imported spline, like Spline1.", true, {}}}},
          [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              const auto sketchId = argFeature(a, "sketch");
              const std::string name = argText(a, "spline");
              // The file is read now, so undo and redo put back exactly these points.
              const auto* f = doc.find(sketchId);
              const auto* step =
                  f && f->type() == FeatureType::Sketch ? static_cast<const SketchFeature*>(f) : nullptr;
              const auto* e = step ? step->sketch().findEntity(name) : nullptr;
              const auto* sp = e ? std::get_if<sketch::SplineShape>(&e->shape) : nullptr;
              if (step && !e) {
                  return failingCommand(
                      sketchId, {sketchProblem("sketch.not_found",
                                               "There's no spline called " + name + " in this sketch.")});
              }
              if (!step) {
                  // Not a sketch (or not there): the edit itself says so, in its words.
                  return std::make_unique<EditSketchCommand>(
                      sketchId, [](sketch::Sketch&, std::string&) { return Diagnostics{}; });
              }
              if (!sp || !sp->source) {
                  return failingCommand(
                      sketchId,
                      {sketchProblem("sketch.not_imported",
                                     name + " wasn't imported from a file, so there's nothing to reload. "
                                            "Make one from a file with sketch.import_spline.")});
              }
              const auto source = *sp->source;
              auto read = readPointsFile(source.file, source.unit);
              if (!read.issues.empty()) return failingCommand(sketchId, read.issues);
              const std::string fileName = utf8Of(pathFrom(source.file).filename());
              auto points = std::move(read.points);
              return std::make_unique<EditSketchCommand>(
                  sketchId, [=](sketch::Sketch& s, std::string& label) -> Diagnostics {
                      auto* entity = entityNamed(s, name);
                      auto* shape = entity ? std::get_if<sketch::SplineShape>(&entity->shape) : nullptr;
                      if (!shape) {
                          return {sketchProblem("sketch.not_found",
                                                "There's no spline called " + name + " in this sketch.")};
                      }
                      auto poles = polesFrom(points, source.through, shape->degree, shape->closed);
                      if (poles.empty()) {
                          return {sketchProblem("sketch.spline_poles",
                                                fileName + " has only " + std::to_string(points.size()) +
                                                    " points now, too few for " + name + "'s degree " +
                                                    std::to_string(shape->degree) +
                                                    ". Add points to the file, or lower its degree first.")};
                      }
                      const int n = static_cast<int>(poles.size());
                      shape->poles = std::move(poles);
                      if (!shape->weights.empty()) shape->weights.resize(shape->poles.size(), 1.0);
                      // Constraints on control points it no longer has go.
                      const EntityId id = entity->id;
                      std::erase_if(s.constraints, [&](const sketch::Constraint& c) {
                          return std::ranges::any_of(c.points, [&](const sketch::PointRef& p) {
                              return p.entity == id && p.role == sketch::PointRole::Pole && p.index >= n;
                          });
                      });
                      label = "Reload " + name + " from " + fileName;
                      return {};
                  });
          });

    const ArgSpec splineArg{"spline", ArgType::Text, "The spline, like Spline1.", true, {}};
    const ArgSpec poleArg{"point", ArgType::Text, "The control point, like Spline1.pole2.", true, {}};

    r.add(
        {"sketch.set_spline",
         "Change spline",
         "Changes a spline's degree, or whether it's a closed loop. Its control points stay put.",
         {sketchArg,
          splineArg,
          {"degree", ArgType::Integer, "How smooth: 1 (straight pieces) to 5.", false, {}},
          {"closed", ArgType::Bool, "true for a closed loop, false for a curve with two ends.", false, {}}}},
        [](const Document&, const Args& a) -> std::unique_ptr<Command> {
            const std::string name = argText(a, "spline");
            const std::optional<int> degree =
                a.count("degree") ? std::optional<int>(static_cast<int>(argNumber(a, "degree")))
                                  : std::nullopt;
            const std::optional<bool> closed =
                a.count("closed") ? std::optional<bool>(argBool(a, "closed", false)) : std::nullopt;
            if (!degree && !closed) {
                return failingCommand(argFeature(a, "sketch"),
                                      {sketchProblem("sketch.nothing_to_change",
                                                     "Say what to change: degree=2, closed=true, or both.")});
            }
            return std::make_unique<EditSketchCommand>(
                argFeature(a, "sketch"), [=](sketch::Sketch& s, std::string& label) -> Diagnostics {
                    Diagnostics problems;
                    auto* sp = findSpline(s, name, problems);
                    if (!sp) return problems;
                    if (degree) sp->degree = *degree;
                    if (closed) sp->closed = *closed;
                    label = "Change " + name;
                    return {};
                });
        });

    r.add(
        {"sketch.set_weight",
         "Change control point weight",
         "Changes how hard one of a spline's control points pulls the curve: 1 is normal, bigger pulls it "
         "closer, smaller lets it go.",
         {sketchArg, poleArg, {"weight", ArgType::Number, "The weight, more than 0. Default 1.", true, {}}}},
        [](const Document&, const Args& a) -> std::unique_ptr<Command> {
            const std::string point = argText(a, "point");
            const double weight = argNumber(a, "weight", 1);
            return std::make_unique<EditSketchCommand>(
                argFeature(a, "sketch"), [=](sketch::Sketch& s, std::string& label) -> Diagnostics {
                    Diagnostics problems;
                    int index = 0;
                    auto* e = findPole(s, point, index, problems);
                    if (!e) return problems;
                    auto& sp = std::get<sketch::SplineShape>(e->shape);
                    if (sp.weights.empty()) sp.weights.assign(sp.poles.size(), 1.0);
                    sp.weights[static_cast<std::size_t>(index)] = weight;
                    // All 1 again: an ordinary spline, saved without weights.
                    if (std::ranges::all_of(sp.weights, [](double w) { return w == 1.0; }))
                        sp.weights.clear();
                    label = "Change " + point + "'s weight";
                    return {};
                });
        });

    r.add({"sketch.add_pole",
           "Add control point",
           "Adds a control point to a spline, between two that are next to each other, so you can shape it "
           "more finely. Constraints on later control points stay on them.",
           {sketchArg,
            splineArg,
            {"after",
             ArgType::Integer,
             "Which control point it goes after: 1 puts it between pole1 and pole2.",
             true,
             {}},
            {"at", ArgType::Vec2, "Where, in mm. Default halfway to the next control point.", false, {}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              const std::string name = argText(a, "spline");
              const int after = static_cast<int>(argNumber(a, "after"));
              const std::optional<sketch::Point2> at =
                  a.count("at") ? std::optional<sketch::Point2>(argVec2(a, "at")) : std::nullopt;
              return std::make_unique<EditSketchCommand>(
                  argFeature(a, "sketch"), [=](sketch::Sketch& s, std::string& label) -> Diagnostics {
                      Diagnostics problems;
                      auto* sp = findSpline(s, name, problems);
                      if (!sp) return problems;
                      const int n = static_cast<int>(sp->poles.size());
                      const int last = sp->closed ? n : n - 1;  // a closed one can go after its last
                      if (after < 1 || after > last) {
                          return {sketchProblem("sketch.pole_place",
                                                "after must be 1 to " + std::to_string(last) + " for " +
                                                    name + ": the new control point goes between pole" +
                                                    "N and the next one.")};
                      }
                      const auto from = sp->poles[static_cast<std::size_t>(after - 1)];
                      const auto to = sp->poles[static_cast<std::size_t>(after % n)];
                      const auto where =
                          at.value_or(sketch::Point2{(from.x + to.x) / 2, (from.y + to.y) / 2});
                      const EntityId id = s.findEntity(name)->id;
                      sp->poles.insert(sp->poles.begin() + after, where);
                      if (!sp->weights.empty()) sp->weights.insert(sp->weights.begin() + after, 1.0);
                      renumberPoles(s, id, after, 1);
                      label = "Add a control point to " + name;
                      return {};
                  });
          });

    r.add({"sketch.remove_pole",
           "Remove control point",
           "Removes one of a spline's control points, and the constraints on it. Constraints on later "
           "control points stay on them.",
           {sketchArg, poleArg}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              const std::string point = argText(a, "point");
              return std::make_unique<EditSketchCommand>(
                  argFeature(a, "sketch"), [=](sketch::Sketch& s, std::string& label) -> Diagnostics {
                      Diagnostics problems;
                      int index = 0;
                      auto* e = findPole(s, point, index, problems);
                      if (!e) return problems;
                      auto& sp = std::get<sketch::SplineShape>(e->shape);
                      if (static_cast<int>(sp.poles.size()) <= sp.degree + 1) {
                          return {sketchProblem(
                              "sketch.spline_poles",
                              e->name + " has only " + std::to_string(sp.poles.size()) +
                                  " control points, the fewest a spline of degree " +
                                  std::to_string(sp.degree) +
                                  " can have. Lower its degree first (sketch.set_spline degree=" +
                                  std::to_string(sp.degree - 1) + "), or delete the whole spline.")};
                      }
                      const sketch::PointRef gone{e->id, sketch::PointRole::Pole, index};
                      std::erase_if(s.constraints, [&](const sketch::Constraint& c) {
                          return std::ranges::any_of(c.points, [&](const auto& p) { return p == gone; });
                      });
                      sp.poles.erase(sp.poles.begin() + index);
                      if (!sp.weights.empty()) sp.weights.erase(sp.weights.begin() + index);
                      renumberPoles(s, e->id, index + 1, -1);
                      label = "Remove " + point;
                      return {};
                  });
          });

    std::vector<std::string> kinds;
    for (auto k : sketch::allKinds()) kinds.emplace_back(sketch::kindKey(k));
    r.add(
        {"sketch.constrain",
         "Add constraint",
         "Adds a constraint (horizontal, tangent, ...) or a dimension (length, radius, ...) to a sketch. The "
         "sketch is solved again when the design rebuilds.",
         {sketchArg,
          {"kind", ArgType::Choice, "What to keep true.", true, kinds},
          {"on",
           ArgType::Text,
           "What it's on, separated by commas: lines and circles by name (Line1), points as Line1.start, "
           "Line1.end or Arc1.center.",
           true,
           {}},
          {"value", ArgType::Number, "For dimensions: mm, or degrees for an angle.", false, {}},
          {"formula",
           ArgType::Text,
           "For dimensions, instead of value: a formula with units that may use parameters, like wall * 2 or "
           "30 deg.",
           false,
           {}},
          {"name", ArgType::Text, "Its name. Default like Horizontal1 or Length1.", false, {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            const auto kind = *sketch::kindFromKey(argText(a, "kind"));
            const std::string on = argText(a, "on");
            const bool hasValue = a.count("value") > 0;
            const bool hasFormula = a.count("formula") > 0;
            const std::string name = argText(a, "name");
            const ConstraintId id = ConstraintId::generate();
            // A formula is worked out with the parameters as they are now.
            const auto values = doc.parameters().evaluate();
            return std::make_unique<EditSketchCommand>(
                argFeature(a, "sketch"), [=](sketch::Sketch& s, std::string& label) -> Diagnostics {
                    sketch::Constraint c{id, {}, kind, {}, {}, 0, {}, {}};
                    if (auto problems = readOn(s, c, on); !problems.empty()) return problems;
                    const std::string kindText(sketch::kindName(kind));
                    if (sketch::isDimension(kind)) {
                        if (!hasValue && !hasFormula) {
                            return {sketchProblem(
                                "sketch.value",
                                kindText + " needs a value, like value=" +
                                    (kind == sketch::ConstraintKind::Angle ? "90 (degrees)" : "40 (mm)") +
                                    ", or a formula, like formula=\"wall * 2\".")};
                        }
                        const auto shown = name.empty() ? uniqueSketchName(s, constraintBase(kind)) : name;
                        const auto picked = pickDimensionValue(values, a, kind, shown);
                        if (!picked.issues.empty()) return picked.issues;
                        c.value = picked.value;
                        c.expression = picked.expression;
                    } else if (hasValue || hasFormula) {
                        return {sketchProblem("sketch.value", kindText + " has no number. Leave out " +
                                                                  (hasValue ? "value." : "formula."))};
                    }
                    if (kind == sketch::ConstraintKind::Fix) c.at = *sketch::pointOf(s, c.points[0]);
                    c.name = name.empty() ? uniqueSketchName(s, constraintBase(kind)) : name;
                    if (s.findEntity(c.name) || s.findConstraint(c.name)) {
                        return {
                            sketchProblem("sketch.name_taken", "Something in this sketch is already called " +
                                                                   c.name + ". Pick a different name.")};
                    }
                    s.constraints.push_back(c);
                    label = "Add " + c.name;
                    return {};
                });
        });

    r.add({"sketch.set_value",
           "Change dimension",
           "Changes a dimension's number. The sketch is solved again when the design rebuilds.",
           {sketchArg,
            {"constraint", ArgType::Text, "The dimension, like Length1.", true, {}},
            {"value", ArgType::Number, "Its new number: mm, or degrees for an angle.", false, {}},
            {"formula",
             ArgType::Text,
             "Instead of value: a formula with units that may use parameters, like wall * 2 + 1 mm. The "
             "dimension follows when they change.",
             false,
             {}}}},
          [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              const std::string name = argText(a, "constraint");
              const bool given = a.count("value") > 0 || a.count("formula") > 0;
              // A formula is worked out with the parameters as they are now.
              const auto values = doc.parameters().evaluate();
              return std::make_unique<EditSketchCommand>(
                  argFeature(a, "sketch"), [=](sketch::Sketch& s, std::string& label) -> Diagnostics {
                      auto it = std::find_if(s.constraints.begin(), s.constraints.end(),
                                             [&](const sketch::Constraint& c) { return c.name == name; });
                      if (it == s.constraints.end()) {
                          return {sketchProblem("sketch.not_found",
                                                "There's no constraint called " + name + " in this sketch.")};
                      }
                      if (!sketch::isDimension(it->kind)) {
                          return {sketchProblem("sketch.value", name + " has no number to change.")};
                      }
                      if (!given) {
                          return {
                              sketchProblem("sketch.value", "Give " + name +
                                                                " a value, like value=40, or a formula, like "
                                                                "formula=\"wall * 2\".")};
                      }
                      const auto picked = pickDimensionValue(values, a, it->kind, name);
                      if (!picked.issues.empty()) return picked.issues;
                      it->value = picked.value;
                      it->expression = picked.expression;
                      label = "Change " + name;
                      return {};
                  });
          });

    r.add({"sketch.delete",
           "Delete from sketch",
           "Deletes a line, circle, arc or point (and the constraints on it), or a constraint.",
           {sketchArg, {"item", ArgType::Text, "What to delete, like Line1 or Length1.", true, {}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              const std::string name = argText(a, "item");
              return std::make_unique<EditSketchCommand>(
                  argFeature(a, "sketch"), [=](sketch::Sketch& s, std::string& label) -> Diagnostics {
                      if (const auto* e = s.findEntity(name)) {
                          const EntityId id = e->id;
                          std::erase_if(s.constraints, [&](const sketch::Constraint& c) {
                              return std::ranges::find(c.entities, id) != c.entities.end() ||
                                     std::ranges::any_of(c.points,
                                                         [&](const auto& p) { return p.entity == id; });
                          });
                          std::erase_if(s.entities, [&](const sketch::Entity& x) { return x.id == id; });
                      } else if (s.findConstraint(name)) {
                          std::erase_if(s.constraints,
                                        [&](const sketch::Constraint& c) { return c.name == name; });
                      } else {
                          return {sketchProblem("sketch.not_found",
                                                "There's nothing called " + name + " in this sketch.")};
                      }
                      label = "Delete " + name;
                      return {};
                  });
          });

    r.add({"feature.set_value",
           "Change a step's number",
           "Changes one of a step's numbers, like an extrude's distance or a box's size, to a number or to a "
           "formula that uses parameters. A number with a formula follows the parameters when they change.",
           {{"feature", ArgType::FeatureRef, "The step, like Extrude1.", true, {}},
            {"setting",
             ArgType::Text,
             "Which number: distance (extrude); size_x, size_y, size_z, corner_x, corner_y, corner_z (box); "
             "radius, height, base_x, base_y, base_z (cylinder); offset_x, offset_y, offset_z, center_x, "
             "center_y, center_z, angle (move or revolve).",
             true,
             {}},
            {"value", ArgType::Number, "Its new number: mm, or degrees for an angle.", false, {}},
            {"formula",
             ArgType::Text,
             "Instead of value: a formula with units that may use parameters, like wall * 4.",
             false,
             {}}}},
          [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              const auto id = argFeature(a, "feature");
              const std::string key = argText(a, "setting");
              if (a.count("formula")) {
                  if (a.count("value")) return std::make_unique<SetNumberCommand>(id, key, kNaN);
                  return std::make_unique<SetNumberCommand>(id, key, argText(a, "formula"));
              }
              if (!a.count("value")) return std::make_unique<SetNumberCommand>(id, key, kNaN);
              double value = argNumber(a, "value");
              // Angles are typed in degrees.
              if (const auto* f = doc.find(id)) {
                  for (const auto& n : f->numbers()) {
                      if (n.key == key && n.dim == kAngle) value *= kDegrees;
                  }
              }
              return std::make_unique<SetNumberCommand>(id, key, value);
          });

    r.add(
        {"feature.slide",
         "Slide body",
         "Slides a body by a distance, as dragging its arrows in the 3D view does: a box moves its corner, a "
         "cylinder its base, a move step how far it goes, and any other body gets a new Move step.",
         {{"feature", ArgType::FeatureRef, "The body's step, like Box1 or Extrude1.", true, {}},
          {"by", ArgType::Vec3, "How far along x, y and z, in mm, like 10,0,0.", true, {}}}},
        [](const Document&, const Args& a) -> std::unique_ptr<Command> {
            return std::make_unique<SlideBodyCommand>(argFeature(a, "feature"), argVec3(a, "by"));
        });

    r.add({"feature.rename",
           "Rename step",
           "Gives a step a new name.",
           {{"feature", ArgType::FeatureRef, "The step to rename.", true, {}},
            {"name", ArgType::Text, "The new name.", true, {}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              return std::make_unique<RenameFeatureCommand>(argFeature(a, "feature"), argText(a, "name"));
          });

    r.add({"feature.set_material",
           "Set material",
           "Picks what a step's body is made of, for its mass, weight, cost and color.",
           {{"feature", ArgType::FeatureRef, "The step.", true, {}},
            {"material",
             ArgType::Text,
             "A material's name, like PLA or \"Aluminum 6061\" (see sketchbillet_cli materials). Leave it "
             "empty to "
             "use the material of the step it was made from (or PLA).",
             true,
             {}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              return std::make_unique<SetMaterialCommand>(argFeature(a, "feature"), argText(a, "material"));
          });

    r.add({"feature.set_color",
           "Set color",
           "Picks the color a step's body is drawn in. It changes only how the body looks, not its "
           "material.",
           {{"feature", ArgType::FeatureRef, "The step.", true, {}},
            {"color",
             ArgType::Text,
             "The color as #rrggbb, like #d03030 for red. Leave it empty to use the color of the body's "
             "material again.",
             true,
             {}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              const auto text = argText(a, "color");
              const auto color = parseColor(text);
              return std::make_unique<SetColorCommand>(argFeature(a, "feature"),
                                                       text.empty() ? std::nullopt : color,
                                                       text.empty() || color ? std::string() : text);
          });

    r.add({"material.define",
           "Define material",
           "Adds a material of your own to the design, or changes one you added.",
           {{"name", ArgType::Text, "The material's name, like \"Blue PETG\".", true, {}},
            {"density", ArgType::Number, "Density in g/cm³ (water is 1).", true, {}},
            {"color", ArgType::Text, "Color in the viewer, as #rrggbb. Default #9eb2cc.", false, {}},
            {"youngs_modulus",
             ArgType::Number,
             "Stiffness (Young's modulus) in GPa. Default 0 (unknown).",
             false,
             {}},
            {"poissons_ratio", ArgType::Number, "Poisson's ratio, 0 to 0.5. Default 0 (unknown).", false, {}},
            {"yield_strength", ArgType::Number, "Yield strength in MPa. Default 0 (unknown).", false, {}},
            {"cost_per_kg", ArgType::Number, "Price per kilogram. Default 0 (unknown).", false, {}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              Material m;
              m.name = argText(a, "name");
              m.density = argNumber(a, "density");
              const auto color = argText(a, "color", "#9eb2cc");
              m.color = parseColor(color).value_or(Color{});
              m.youngsModulus = argNumber(a, "youngs_modulus");
              m.poissonsRatio = argNumber(a, "poissons_ratio");
              m.yieldStrength = argNumber(a, "yield_strength");
              m.costPerKg = argNumber(a, "cost_per_kg");
              return std::make_unique<DefineMaterialCommand>(std::move(m),
                                                             parseColor(color) ? std::string() : color);
          });

    r.add({"document.set_units",
           "Set units",
           "Changes the units the design shows lengths in. Nothing changes size: SketchBillet keeps every "
           "length in "
           "mm inside.",
           {{"unit",
             ArgType::Choice,
             "mm (millimeters), cm (centimeters), m (meters), in (inches) or ft (feet).",
             true,
             {"mm", "cm", "m", "in", "ft"}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              return std::make_unique<SetUnitsCommand>(
                  parseLengthUnit(argText(a, "unit")).value_or(LengthUnit::Millimeter));
          });

    r.add({"material.delete",
           "Delete material",
           "Removes a material you added to the design. No step may be using it.",
           {{"name", ArgType::Text, "The material's name.", true, {}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              return std::make_unique<DeleteMaterialCommand>(argText(a, "name"));
          });

    r.add({"parameter.set",
           "Set parameter",
           "Adds a named value, like wall = 3 mm, or changes the one with that name. Its value can use other "
           "parameters, like wall * 4.",
           {{"name",
             ArgType::Text,
             "The parameter's name: letters, digits and _, starting with a letter.",
             true,
             {}},
            {"value",
             ArgType::Text,
             "Its value or formula, like 3 mm, 30 deg, 4 or wall * 2 + 1 mm. Units: mm, cm, m, in, ft, deg, "
             "rad.",
             true,
             {}},
            {"note", ArgType::Text, "What it's for. Leave it out to keep the note it has.", false, {}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              std::optional<std::string> note;
              if (a.count("note")) note = argText(a, "note");
              return std::make_unique<SetParameterCommand>(argText(a, "name"), argText(a, "value"),
                                                           std::move(note));
          });

    r.add({"parameter.rename",
           "Rename parameter",
           "Gives a parameter a new name. Every value that uses it changes to the new name.",
           {{"name", ArgType::Text, "The parameter's name now.", true, {}},
            {"to", ArgType::Text, "Its new name.", true, {}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              return std::make_unique<RenameParameterCommand>(argText(a, "name"), argText(a, "to"));
          });

    r.add({"parameter.delete",
           "Delete parameter",
           "Removes a parameter. No other value may be using it.",
           {{"name", ArgType::Text, "The parameter's name.", true, {}}}},
          [](const Document&, const Args& a) -> std::unique_ptr<Command> {
              return std::make_unique<DeleteParameterCommand>(argText(a, "name"));
          });

    addDrawingCommands(r);
    return r;
}

}  // namespace

void CommandRegistry::add(CommandInfo info, CommandFactory factory) {
    auto name = info.name;
    entries_.insert_or_assign(std::move(name), Entry{std::move(info), std::move(factory)});
}

const CommandInfo* CommandRegistry::info(std::string_view name) const {
    auto it = entries_.find(name);
    return it == entries_.end() ? nullptr : &it->second.info;
}

std::vector<const CommandInfo*> CommandRegistry::commands() const {
    std::vector<const CommandInfo*> out;
    for (const auto& [name, entry] : entries_) out.push_back(&entry.info);
    return out;  // std::map keeps them sorted by name
}

const CommandFactory* CommandRegistry::factory(std::string_view name) const {
    auto it = entries_.find(name);
    return it == entries_.end() ? nullptr : &it->second.factory;
}

CreateResult CommandRegistry::create(std::string_view name, const Args& args, const Document& doc) const {
    CreateResult result;
    auto it = entries_.find(name);
    if (it == entries_.end()) {
        result.issues.push_back(
            error("command.unknown", "There is no command called " + std::string(name) + "."));
        return result;
    }
    const auto& info = it->second.info;
    // An assembly's steps are in its parts.
    if (doc.kind() == DocKind::Assembly) {
        for (const std::string_view start : {"feature.", "sketch.", "folder."}) {
            if (name.substr(0, start.size()) != start) continue;
            result.issues.push_back(
                error("assembly.steps",
                      doc.name() + " is an assembly, so it has no steps of its own: they're in its "
                                   "parts. Make the step in a part, or put a part in with component.new."));
            return result;
        }
    }

    for (const auto& [argName, value] : args) {
        const auto spec = std::find_if(info.args.begin(), info.args.end(),
                                       [&](const ArgSpec& s) { return s.name == argName; });
        if (spec == info.args.end()) {
            result.issues.push_back(
                error("command.arg_unknown", info.label + " has no setting called " + argName + "."));
            continue;
        }
        if (!matches(spec->type, value)) {
            result.issues.push_back(error("command.arg_type", argName + " for " + info.label + " must be " +
                                                                  typeName(spec->type) + "."));
            continue;
        }
        if (spec->type == ArgType::Choice) {
            const auto& s = std::get<std::string>(value);
            if (std::find(spec->choices.begin(), spec->choices.end(), s) == spec->choices.end()) {
                result.issues.push_back(
                    error("command.arg_choice", argName + " must be one of: " + joined(spec->choices) + "."));
            }
        }
        // A drawing sheet in an assembly can draw one of its parts: a step of that part is fine
        // there (the command checks it's the sheet's).
        const auto inPart = [&](const FeatureId& id) {
            if (name.rfind("drawing.", 0) != 0) return false;
            const auto parts = doc.parts();
            return std::any_of(parts.begin(), parts.end(), [&](const Document* p) { return p->find(id); });
        };
        if (spec->type == ArgType::FeatureRef && !doc.find(std::get<FeatureId>(value)) &&
            !inPart(std::get<FeatureId>(value))) {
            result.issues.push_back(
                error("command.arg_feature", argName + " points to a step that isn't in the design."));
        }
        if (spec->type == ArgType::FolderRef && !doc.findFolder(std::get<FolderId>(value))) {
            result.issues.push_back(
                error("command.arg_folder", argName + " points to a folder that isn't in the design."));
        }
        if (spec->type == ArgType::FeatureList) {
            const auto& ids = std::get<std::vector<FeatureId>>(value);
            if (ids.empty()) {
                result.issues.push_back(error("command.arg_feature", argName + " needs at least one step."));
            } else if (std::any_of(ids.begin(), ids.end(),
                                   [&](const FeatureId& id) { return !doc.find(id); })) {
                result.issues.push_back(
                    error("command.arg_feature", argName + " points to a step that isn't in the design."));
            }
        }
    }
    for (const auto& spec : info.args) {
        const auto given = args.find(spec.name);
        if ((spec.type == ArgType::GeometryList || spec.type == ArgType::FaceList) && given != args.end() &&
            argGeometry(args, spec.name).empty()) {
            const char* what = spec.type == ArgType::FaceList ? "face" : "edge";
            result.issues.push_back(error("command.arg_geometry", info.label + " needs at least one " + what +
                                                                      " in " + spec.name + ". Pick the " +
                                                                      what + "s to change."));
        }
        if (spec.required && !args.count(spec.name)) {
            result.issues.push_back(
                error("command.arg_missing", info.label + " needs " + spec.name + ": " + spec.description));
        }
    }
    if (!result.issues.empty()) return result;

    result.command = it->second.factory(doc, args);
    return result;
}

const CommandRegistry& CommandRegistry::builtin() {
    static const CommandRegistry registry = makeBuiltin();
    return registry;
}

double argNumber(const Args& args, const std::string& name, double fallback) {
    auto it = args.find(name);
    if (it == args.end()) return fallback;
    if (const auto* d = std::get_if<double>(&it->second)) return *d;
    if (const auto* i = std::get_if<std::int64_t>(&it->second)) return static_cast<double>(*i);
    return fallback;
}

std::string argText(const Args& args, const std::string& name, const std::string& fallback) {
    auto it = args.find(name);
    if (it == args.end()) return fallback;
    if (const auto* s = std::get_if<std::string>(&it->second)) return *s;
    return fallback;
}

kernel::Vec3 argVec3(const Args& args, const std::string& name, const kernel::Vec3& fallback) {
    auto it = args.find(name);
    if (it == args.end()) return fallback;
    if (const auto* v = std::get_if<kernel::Vec3>(&it->second)) return *v;
    return fallback;
}

sketch::Point2 argVec2(const Args& args, const std::string& name, const sketch::Point2& fallback) {
    auto it = args.find(name);
    if (it == args.end()) return fallback;
    if (const auto* v = std::get_if<sketch::Point2>(&it->second)) return *v;
    return fallback;
}

std::vector<sketch::Point2> argVec2List(const Args& args, const std::string& name) {
    auto it = args.find(name);
    if (it == args.end()) return {};
    if (const auto* v = std::get_if<std::vector<sketch::Point2>>(&it->second)) return *v;
    return {};
}

FeatureId argFeature(const Args& args, const std::string& name) {
    auto it = args.find(name);
    if (it == args.end()) return {};
    if (const auto* id = std::get_if<FeatureId>(&it->second)) return *id;
    return {};
}

std::vector<FeatureId> argFeatures(const Args& args, const std::string& name) {
    auto it = args.find(name);
    if (it == args.end()) return {};
    if (const auto* ids = std::get_if<std::vector<FeatureId>>(&it->second)) return *ids;
    if (const auto* id = std::get_if<FeatureId>(&it->second)) return {*id};
    return {};
}

std::vector<GeometryRef> argGeometry(const Args& args, const std::string& name) {
    auto it = args.find(name);
    if (it == args.end()) return {};
    if (const auto* refs = std::get_if<std::vector<GeometryRef>>(&it->second)) return *refs;
    return {};
}

std::optional<GeometryRef> argFace(const Args& args, const std::string& name) {
    auto it = args.find(name);
    if (it == args.end()) return std::nullopt;
    if (const auto* ref = std::get_if<GeometryRef>(&it->second)) return *ref;
    return std::nullopt;
}

FolderId argFolder(const Args& args, const std::string& name) {
    auto it = args.find(name);
    if (it == args.end()) return {};
    if (const auto* id = std::get_if<FolderId>(&it->second)) return *id;
    return {};
}

bool argBool(const Args& args, const std::string& name, bool fallback) {
    auto it = args.find(name);
    if (it == args.end()) return fallback;
    if (const auto* b = std::get_if<bool>(&it->second)) return *b;
    return fallback;
}

}  // namespace sb::model
