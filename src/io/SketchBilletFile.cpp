#include "sb/io/SketchBilletFile.h"
#include "sb/io/LinkedParts.h"
#include "sb/io/Steps.h"

#include "Zip.h"

#include <zip.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include <nlohmann/json.hpp>

#include "sb/core/Version.h"
#include "sb/model/AssemblyCommands.h"
#include "sb/model/Commands.h"
#include "sb/model/ConstructionPlane.h"
#include "sb/model/Draft.h"
#include "sb/model/DrawingCommands.h"
#include "sb/model/Holes.h"
#include "sb/model/Import.h"
#include "sb/model/Loft.h"
#include "sb/model/Mirror.h"
#include "sb/model/Pattern.h"
#include "sb/model/Rib.h"
#include "sb/model/Shell.h"
#include "sb/model/Sweep.h"
#include "sb/model/Thread.h"

// Format (schema 1), as described in docs/file-format.md:
//
//   manifest.json        format, schema, app version, units, document id/kind/name, file list
//   timeline.json        feature order, suppressed flags and the rollback marker
//   features/<id>.json   one file per feature: id, type, name, inputs, params
//   materials.json       the design's own materials (only if it has any)
//   folders.json         the feature tree's folders (only if it has any)
//   parameters.json      named values like wall = 3 mm (only if it has any)
//
// Lengths are millimeters. JSON is written with sorted keys and two-space indents,
// and every zip entry gets the same fixed timestamp, so saving the same design
// twice gives the same bytes (good for Git diffs and tests).

namespace sb::io {

namespace {

using model::Document;
using model::Feature;
using model::FeatureType;
using nlohmann::json;

constexpr std::uint64_t kMaxEntryBytes = 64ull * 1024 * 1024;  // refuse absurd entries (zip bombs)

// ---------------------------------------------------------------------------
// Messages (plain words for students; technical detail goes in `detail`)
// ---------------------------------------------------------------------------

Diagnostic problem(std::string code, std::string message, std::string detail = {}) {
    return {std::move(code), Severity::Error, std::move(message), std::move(detail)};
}

Diagnostic notSketchBillet(std::string_view name, std::string detail) {
    return problem(
        "file.not_sketchbillet",
        std::string(name) +
            " isn't a SketchBillet design, so SketchBillet can't open it. SketchBillet designs end in .sb.",
        std::move(detail));
}

Diagnostic damaged(std::string_view name, std::string detail) {
    return problem(
        "file.damaged",
        std::string(name) +
            " is damaged, so SketchBillet can't open it. If you have an older copy, try opening that one.",
        std::move(detail));
}

// ---------------------------------------------------------------------------
// libzip helpers
// ---------------------------------------------------------------------------

struct ZipCloser {
    void operator()(zip_t* z) const { zip_discard(z); }
};
struct SourceFreer {
    void operator()(zip_source_t* s) const { zip_source_free(s); }
};
using ZipPtr = std::unique_ptr<zip_t, ZipCloser>;
using SourcePtr = std::unique_ptr<zip_source_t, SourceFreer>;

std::string zipErrorText(zip_error_t* err) {
    std::string text = zip_error_strerror(err);
    zip_error_fini(err);
    return text;
}

// Reads one entry as text. Returns nullopt if it is missing or too large.
std::optional<std::string> readEntry(zip_t* za, const std::string& name, std::string& why) {
    zip_stat_t st;
    zip_stat_init(&st);
    if (zip_stat(za, name.c_str(), 0, &st) != 0) {
        why = "missing " + name;
        return std::nullopt;
    }
    if (!(st.valid & ZIP_STAT_SIZE) || st.size > kMaxEntryBytes) {
        why = name + " is too large";
        return std::nullopt;
    }
    zip_file_t* f = zip_fopen(za, name.c_str(), 0);
    if (!f) {
        why = "cannot open " + name + ": " + zip_strerror(za);
        return std::nullopt;
    }
    std::string text(static_cast<std::size_t>(st.size), '\0');
    const zip_int64_t got = zip_fread(f, text.data(), st.size);
    zip_fclose(f);
    if (got < 0 || static_cast<zip_uint64_t>(got) != st.size) {
        why = "cannot read " + name;
        return std::nullopt;
    }
    return text;
}

// ---------------------------------------------------------------------------
// JSON <-> values
// ---------------------------------------------------------------------------

json vec3(const kernel::Vec3& v) {
    return json::array({v.x, v.y, v.z});
}

std::optional<kernel::Vec3> readVec3(const json& j) {
    if (!j.is_array() || j.size() != 3) return std::nullopt;
    for (const auto& c : j) {
        if (!c.is_number() || !std::isfinite(c.get<double>())) return std::nullopt;
    }
    return kernel::Vec3{j[0].get<double>(), j[1].get<double>(), j[2].get<double>()};
}

std::optional<double> readNumber(const json& j) {
    if (!j.is_number()) return std::nullopt;
    const double d = j.get<double>();
    return std::isfinite(d) ? std::optional<double>(d) : std::nullopt;
}

json vec2(const sketch::Point2& p) {
    return json::array({p.x, p.y});
}

std::optional<sketch::Point2> readVec2(const json& j) {
    if (!j.is_array() || j.size() != 2) return std::nullopt;
    for (const auto& c : j) {
        if (!c.is_number() || !std::isfinite(c.get<double>())) return std::nullopt;
    }
    return sketch::Point2{j[0].get<double>(), j[1].get<double>()};
}

const char* planeName(model::SketchPlane p) {
    switch (p) {
        case model::SketchPlane::XY:
            return "xy";
        case model::SketchPlane::XZ:
            return "xz";
        case model::SketchPlane::YZ:
            return "yz";
    }
    return "xy";
}

std::optional<model::SketchPlane> readPlane(const json& j) {
    if (!j.is_string()) return std::nullopt;
    const auto s = j.get<std::string>();
    if (s == "xy") return model::SketchPlane::XY;
    if (s == "xz") return model::SketchPlane::XZ;
    if (s == "yz") return model::SketchPlane::YZ;
    return std::nullopt;
}

json sketchToJson(const sketch::Sketch& s) {
    json entities = json::array();
    for (const auto& e : s.entities) {
        json j{{"id", e.id.toString()}, {"name", e.name}};
        if (e.construction) j["construction"] = true;  // left out when false
        std::visit(
            [&j](const auto& shape) {
                using S = std::decay_t<decltype(shape)>;
                if constexpr (std::is_same_v<S, sketch::PointShape>) {
                    j["type"] = "point";
                    j["at"] = vec2(shape.at);
                } else if constexpr (std::is_same_v<S, sketch::LineShape>) {
                    j["type"] = "line";
                    j["start"] = vec2(shape.start);
                    j["end"] = vec2(shape.end);
                } else if constexpr (std::is_same_v<S, sketch::CircleShape>) {
                    j["type"] = "circle";
                    j["center"] = vec2(shape.center);
                    j["radius"] = shape.radius;
                } else if constexpr (std::is_same_v<S, sketch::SplineShape>) {
                    j["type"] = "spline";
                    json poles = json::array();
                    for (const auto& p : shape.poles) poles.push_back(vec2(p));
                    j["poles"] = poles;
                    if (!shape.weights.empty()) j["weights"] = shape.weights;  // left out when all 1
                    j["degree"] = shape.degree;
                    if (shape.closed) j["closed"] = true;  // left out when false
                    if (shape.source) {                    // only for one imported from a file
                        j["source"] = {{"file", shape.source->file},
                                       {"through", shape.source->through},
                                       {"unit", std::string(unitSymbol(shape.source->unit))}};
                    }
                } else {
                    j["type"] = "arc";
                    j["center"] = vec2(shape.center);
                    j["radius"] = shape.radius;
                    j["start_angle"] = shape.startAngle;
                    j["end_angle"] = shape.endAngle;
                }
            },
            e.shape);
        entities.push_back(j);
    }
    json constraints = json::array();
    for (const auto& c : s.constraints) {
        json j{{"id", c.id.toString()}, {"name", c.name}, {"kind", std::string(sketch::kindKey(c.kind))}};
        if (!c.points.empty()) {
            json points = json::array();
            for (const auto& p : c.points) {
                json pj{{"entity", p.entity.toString()}};
                if (p.role != sketch::PointRole::Self) pj["role"] = std::string(sketch::roleKey(p.role));
                if (p.role == sketch::PointRole::Pole) pj["index"] = p.index;  // from 0
                points.push_back(pj);
            }
            j["points"] = points;
        }
        if (!c.entities.empty()) {
            json ids = json::array();
            for (const auto& id : c.entities) ids.push_back(id.toString());
            j["entities"] = ids;
        }
        if (sketch::isDimension(c.kind)) j["value"] = c.value;
        // Only dimensions with a formula get this, so other sketches save exactly
        // as before. "value" is still what it works out to, for an older SketchBillet.
        if (sketch::isDimension(c.kind) && !c.expression.empty()) j["expression"] = c.expression;
        if (c.kind == sketch::ConstraintKind::Fix) j["at"] = vec2(c.at);
        constraints.push_back(j);
    }
    return {{"entities", entities}, {"constraints", constraints}};
}

// Reads a sketch; on failure sets `why` and returns nothing.
std::optional<sketch::Sketch> sketchFromJson(const json& j, std::string& why) {
    sketch::Sketch s;
    const json entities = j.value("entities", json::array());
    const json constraints = j.value("constraints", json::array());
    if (!entities.is_array() || !constraints.is_array()) {
        why = "sketch has no entity or constraint list";
        return std::nullopt;
    }
    for (const auto& ej : entities) {
        const auto id = ej.is_object() ? EntityId::parse(ej.value("id", "")) : std::nullopt;
        if (!id || !ej.contains("name") || !ej["name"].is_string() || !ej.contains("type") ||
            !ej["type"].is_string()) {
            why = "a sketch entity is missing its id, name or type";
            return std::nullopt;
        }
        sketch::Entity e{*id, ej["name"].get<std::string>(), {}, ej.value("construction", false)};
        const auto type = ej["type"].get<std::string>();
        auto bad = [&](const char* what) {
            why = "sketch entity " + e.name + ": bad or missing " + what;
            return std::nullopt;
        };
        if (type == "point") {
            const auto at = readVec2(ej.value("at", json()));
            if (!at) return bad("at");
            e.shape = sketch::PointShape{*at};
        } else if (type == "line") {
            const auto a = readVec2(ej.value("start", json()));
            const auto b = readVec2(ej.value("end", json()));
            if (!a || !b) return bad("start or end");
            e.shape = sketch::LineShape{*a, *b};
        } else if (type == "circle" || type == "arc") {
            const auto c = readVec2(ej.value("center", json()));
            const auto r = readNumber(ej.value("radius", json()));
            if (!c || !r) return bad("center or radius");
            if (type == "circle") {
                e.shape = sketch::CircleShape{*c, *r};
            } else {
                const auto a0 = readNumber(ej.value("start_angle", json()));
                const auto a1 = readNumber(ej.value("end_angle", json()));
                if (!a0 || !a1) return bad("start_angle or end_angle");
                e.shape = sketch::ArcShape{*c, *r, *a0, *a1};
            }
        } else if (type == "spline") {
            sketch::SplineShape sp;
            const json poles = ej.value("poles", json());
            if (!poles.is_array()) return bad("poles");
            for (const auto& pj : poles) {
                const auto p = readVec2(pj);
                if (!p) return bad("poles");
                sp.poles.push_back(*p);
            }
            const json weights = ej.value("weights", json::array());
            if (!weights.is_array()) return bad("weights");
            for (const auto& wj : weights) {
                const auto w = readNumber(wj);
                if (!w) return bad("weights");
                sp.weights.push_back(*w);
            }
            const json degree = ej.value("degree", json());
            if (!degree.is_number_integer()) return bad("degree");
            sp.degree = degree.get<int>();
            sp.closed = ej.value("closed", false);
            if (ej.contains("source")) {
                const json& src = ej["source"];
                if (!src.is_object() || !src.contains("file") || !src["file"].is_string())
                    return bad("source");
                sketch::SplineSource source;
                source.file = src["file"].get<std::string>();
                source.through = src.value("through", true);
                // A unit SketchBillet doesn't know reads as mm, as the document's does.
                source.unit = parseLengthUnit(src.value("unit", "mm")).value_or(LengthUnit::Millimeter);
                sp.source = std::move(source);
            }
            e.shape = std::move(sp);
        } else {
            return bad("type");
        }
        s.entities.push_back(std::move(e));
    }
    for (const auto& cj : constraints) {
        const auto id = cj.is_object() ? ConstraintId::parse(cj.value("id", "")) : std::nullopt;
        const auto kind = cj.is_object() && cj.contains("kind") && cj["kind"].is_string()
                              ? sketch::kindFromKey(cj["kind"].get<std::string>())
                              : std::nullopt;
        if (!id || !kind || !cj.contains("name") || !cj["name"].is_string()) {
            why = "a sketch constraint is missing its id, name or kind";
            return std::nullopt;
        }
        sketch::Constraint c{*id, cj["name"].get<std::string>(), *kind, {}, {}, 0, {}};
        for (const auto& pj : cj.value("points", json::array())) {
            const auto entity = pj.is_object() ? EntityId::parse(pj.value("entity", "")) : std::nullopt;
            const auto role = pj.is_object() ? sketch::roleFromKey(pj.value("role", "")) : std::nullopt;
            const json index = pj.is_object() ? pj.value("index", json(0)) : json();
            if (!entity || !role || !index.is_number_integer()) {
                why = "sketch constraint " + c.name + ": bad point";
                return std::nullopt;
            }
            // value_or, not *role: GCC's -O3 can't see the check above and warns
            // that the optional may be uninitialized.
            const sketch::PointRole r = role.value_or(sketch::PointRole::Self);
            c.points.push_back({*entity, r, r == sketch::PointRole::Pole ? index.get<int>() : 0});
        }
        for (const auto& ij : cj.value("entities", json::array())) {
            const auto entity = ij.is_string() ? EntityId::parse(ij.get<std::string>()) : std::nullopt;
            if (!entity) {
                why = "sketch constraint " + c.name + ": bad entity id";
                return std::nullopt;
            }
            c.entities.push_back(*entity);
        }
        if (sketch::isDimension(c.kind)) {
            const auto v = readNumber(cj.value("value", json()));
            if (!v) {
                why = "sketch constraint " + c.name + ": bad or missing value";
                return std::nullopt;
            }
            c.value = *v;
            if (cj.contains("expression")) {
                if (!cj["expression"].is_string()) {
                    why = "sketch constraint " + c.name + ": bad expression";
                    return std::nullopt;
                }
                c.expression = cj["expression"].get<std::string>();
            }
        }
        if (c.kind == sketch::ConstraintKind::Fix) {
            const auto at = readVec2(cj.value("at", json()));
            if (!at) {
                why = "sketch constraint " + c.name + ": bad or missing at";
                return std::nullopt;
            }
            c.at = *at;
        }
        s.constraints.push_back(std::move(c));
    }
    // Every reference must point at something in the sketch, with the right kinds.
    if (const auto problems = sketch::check(s); !problems.empty()) {
        why = "sketch: " + problems.front().message;
        return std::nullopt;
    }
    return s;
}

const char* kindName(model::DocKind k) {
    return k == model::DocKind::Assembly ? "assembly" : "part";
}

const char* opName(kernel::BoolOp op) {
    switch (op) {
        case kernel::BoolOp::Union:
            return "union";
        case kernel::BoolOp::Cut:
            return "cut";
        case kernel::BoolOp::Intersect:
            return "intersect";
    }
    return "union";
}

// An Extrude's side, as saved: "one", "flip" or "both".
const char* sideName(model::ExtrudeSide side) {
    switch (side) {
        case model::ExtrudeSide::One:
            return "one";
        case model::ExtrudeSide::Flip:
            return "flip";
        case model::ExtrudeSide::Both:
            return "both";
    }
    return "one";
}

std::optional<model::ExtrudeSide> readSide(const json& j) {
    if (!j.is_string()) return std::nullopt;
    const auto s = j.get<std::string>();
    if (s == "one") return model::ExtrudeSide::One;
    if (s == "flip") return model::ExtrudeSide::Flip;
    if (s == "both") return model::ExtrudeSide::Both;
    return std::nullopt;
}

std::optional<kernel::BoolOp> readOp(const json& j) {
    if (!j.is_string()) return std::nullopt;
    const auto s = j.get<std::string>();
    if (s == "union") return kernel::BoolOp::Union;
    if (s == "cut") return kernel::BoolOp::Cut;
    if (s == "intersect") return kernel::BoolOp::Intersect;
    return std::nullopt;
}

// What an element of a body lies on, as saved: "plane", "line", ...
const char* geomName(kernel::GeomKind g) {
    switch (g) {
        case kernel::GeomKind::Plane:
            return "plane";
        case kernel::GeomKind::Cylinder:
            return "cylinder";
        case kernel::GeomKind::Cone:
            return "cone";
        case kernel::GeomKind::Sphere:
            return "sphere";
        case kernel::GeomKind::Torus:
            return "torus";
        case kernel::GeomKind::Line:
            return "line";
        case kernel::GeomKind::Circle:
            return "circle";
        case kernel::GeomKind::Ellipse:
            return "ellipse";
        case kernel::GeomKind::Spline:
            return "spline";
        case kernel::GeomKind::Point:
            return "point";
        case kernel::GeomKind::Other:
            return "other";
    }
    return "other";
}

kernel::GeomKind readGeom(const std::string& s) {
    for (const auto g :
         {kernel::GeomKind::Plane, kernel::GeomKind::Cylinder, kernel::GeomKind::Cone,
          kernel::GeomKind::Sphere, kernel::GeomKind::Torus, kernel::GeomKind::Line, kernel::GeomKind::Circle,
          kernel::GeomKind::Ellipse, kernel::GeomKind::Spline, kernel::GeomKind::Point}) {
        if (s == geomName(g)) return g;
    }
    return kernel::GeomKind::Other;  // a kind from a newer SketchBillet only weakens matching
}

const char* topoName(kernel::TopoKind k) {
    switch (k) {
        case kernel::TopoKind::Face:
            return "face";
        case kernel::TopoKind::Edge:
            return "edge";
        case kernel::TopoKind::Vertex:
            return "vertex";
    }
    return "edge";
}

// A reference to a face, edge or vertex: its name, and what it looked like.
json refToJson(const model::GeometryRef& r) {
    return {{"kind", topoName(r.kind)},
            {"name", r.name},
            {"geom", geomName(r.signature.geom)},
            {"center", vec3(r.signature.center)},
            {"direction", vec3(r.signature.direction)},
            {"size", r.signature.size},
            {"radius", r.signature.radius}};
}

std::optional<model::GeometryRef> refFromJson(const json& j) {
    if (!j.is_object() || !j.contains("name") || !j["name"].is_string()) return std::nullopt;
    model::GeometryRef r;
    const std::string kind = j.value("kind", "");
    if (kind == "face") {
        r.kind = kernel::TopoKind::Face;
    } else if (kind == "edge") {
        r.kind = kernel::TopoKind::Edge;
    } else if (kind == "vertex") {
        r.kind = kernel::TopoKind::Vertex;
    } else {
        return std::nullopt;
    }
    r.name = j["name"].get<std::string>();
    r.signature.geom = readGeom(j.value("geom", ""));
    r.signature.center = readVec3(j.value("center", json())).value_or(kernel::Vec3{});
    r.signature.direction = readVec3(j.value("direction", json())).value_or(kernel::Vec3{});
    r.signature.size = readNumber(j.value("size", json(0))).value_or(0);
    r.signature.radius = readNumber(j.value("radius", json(0))).value_or(0);
    return r;
}

// Bytes as base64 text (RFC 4648), and back: for binary files on the clipboard.
std::string toBase64(std::string_view bytes) {
    static constexpr char kDigits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4);
    for (std::size_t i = 0; i < bytes.size(); i += 3) {
        const std::size_t n = std::min<std::size_t>(3, bytes.size() - i);
        std::uint32_t v = 0;
        for (std::size_t k = 0; k < 3; ++k)
            v = v << 8 | (k < n ? static_cast<unsigned char>(bytes[i + k]) : 0u);
        for (std::size_t k = 0; k < 4; ++k) out += k <= n ? kDigits[(v >> (18 - 6 * k)) & 63] : '=';
    }
    return out;
}
std::optional<std::string> fromBase64(std::string_view text) {
    if (text.size() % 4 != 0) return std::nullopt;
    auto digit = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        return c == '+' ? 62 : c == '/' ? 63 : -1;
    };
    std::string out;
    out.reserve(text.size() / 4 * 3);
    for (std::size_t i = 0; i < text.size(); i += 4) {
        std::uint32_t v = 0;
        int pad = 0;
        for (std::size_t k = 0; k < 4; ++k) {
            const char c = text[i + k];
            if (c == '=' && i + 4 == text.size() && k >= 2) {
                ++pad;
                v <<= 6;
                continue;
            }
            const int d = digit(c);
            if (d < 0 || pad) return std::nullopt;
            v = v << 6 | static_cast<std::uint32_t>(d);
        }
        for (int k = 0; k < 3 - pad; ++k) out += static_cast<char>((v >> (16 - 8 * k)) & 0xff);
    }
    return out;
}

// Where an Import step's file is saved in the design: imports/<step id>.step.
std::string importPath(const model::ImportFeature& f) {
    return "imports/" + f.id().toString() + "." + std::string(model::formatName(f.format()));
}

json featureToJson(const Feature& f) {
    json j{{"id", f.id().toString()}, {"name", f.name()}};
    if (!f.material().empty()) j["material"] = f.material();   // left out when not picked
    if (f.color()) j["color"] = model::colorText(*f.color());  // left out when not picked
    if (f.reference()) j["reference"] = true;                  // left out for a body
    switch (f.type()) {
        case FeatureType::Box: {
            const auto& b = static_cast<const model::BoxFeature&>(f);
            j["type"] = "Box";
            j["params"] = {{"corner", vec3(b.corner())}, {"size", vec3(b.size())}};
            break;
        }
        case FeatureType::Cylinder: {
            const auto& c = static_cast<const model::CylinderFeature&>(f);
            j["type"] = "Cylinder";
            j["params"] = {{"base", vec3(c.base())},
                           {"axis", vec3(c.axis())},
                           {"radius", c.radius()},
                           {"height", c.height()}};
            break;
        }
        case FeatureType::Boolean: {
            const auto& b = static_cast<const model::BooleanFeature&>(f);
            j["type"] = "Boolean";
            j["inputs"] = {{"a", b.a().toString()}, {"b", b.b().toString()}};
            j["params"] = {{"operation", opName(b.op())}};
            break;
        }
        case FeatureType::Sketch: {
            const auto& sk = static_cast<const model::SketchFeature&>(f);
            j["type"] = "Sketch";
            j["params"] = sketchToJson(sk.sketch());
            j["params"]["plane"] = planeName(sk.plane());
            if (sk.face()) {
                // A sketch on a face: the body, and the face by name (see "Edge references").
                j["inputs"] = {{"body", sk.face()->body.toString()}};
                j["params"]["face"] = refToJson(sk.face()->face);
            }
            if (!sk.onPlane().isNil()) j["inputs"] = {{"on", sk.onPlane().toString()}};  // a Plane step
            break;
        }
        case FeatureType::Plane: {
            const auto& p = static_cast<const model::PlaneFeature&>(f);
            j["type"] = "Plane";
            const auto& from = p.from();
            json params = {{"offset", p.offset()}, {"angle", p.angle()}};
            switch (from.kind) {
                case model::PlaneFrom::Kind::Base:
                    params["from"] = planeName(from.base);
                    break;
                case model::PlaneFrom::Kind::Face:
                    params["from"] = "face";
                    params["face"] = refToJson(from.face.face);
                    j["inputs"] = {{"body", from.face.body.toString()}};
                    break;
                case model::PlaneFrom::Kind::Plane:
                    params["from"] = "plane";
                    j["inputs"] = {{"plane", from.plane.toString()}};
                    break;
            }
            const auto& h = p.hinge();
            params["hinge"] = h.kind == model::PlaneHinge::Kind::X   ? json("x")
                              : h.kind == model::PlaneHinge::Kind::Y ? json("y")
                                                                     : json({{"edge", refToJson(h.edge)}});
            j["params"] = params;
            break;
        }
        case FeatureType::Move: {
            const auto& m = static_cast<const model::MoveFeature&>(f);
            j["type"] = "Move";
            j["inputs"] = {{"body", m.body().toString()}};
            j["params"] = {{"offset", vec3(m.motion().offset)},
                           {"center", vec3(m.motion().center)},
                           {"axis", vec3(m.motion().axis)},
                           {"angle", m.motion().angle}};
            // A linked copy keeps its body (an older SketchBillet moves the body instead).
            if (m.copy()) j["params"]["copy"] = true;
            break;
        }
        case FeatureType::Extrude: {
            const auto& e = static_cast<const model::ExtrudeFeature&>(f);
            j["type"] = "Extrude";
            j["inputs"] = {{"sketch", e.sketch().toString()}};
            j["params"] = {{"distance", e.distance()}, {"side", sideName(e.side())}};
            // Sloped sides (an older SketchBillet makes them straight).
            if (e.taper() != 0) j["params"]["taper"] = e.taper();
            if (e.operation() != model::ExtrudeOp::NewBody) {
                // Joined onto or cut from a body (an older SketchBillet makes a new body).
                j["params"]["operation"] = e.operation() == model::ExtrudeOp::Join ? "join" : "cut";
                j["inputs"]["body"] = e.body().toString();
            }
            break;
        }
        case FeatureType::Import: {
            // The file itself is saved next to this one (see importPath()); the
            // clipboard carries it in "content" instead (see stepsToText()).
            const auto& im = static_cast<const model::ImportFeature&>(f);
            j["type"] = "Import";
            j["params"] = {{"format", std::string(model::formatName(im.format()))},
                           {"source", im.source()},
                           {"data", importPath(im)}};
            // An STL file's unit, when it isn't mm (STL files don't say).
            if (im.format() == model::ImportFormat::Stl && im.unit() != LengthUnit::Millimeter)
                j["params"]["unit"] = std::string(unitSymbol(im.unit()));
            break;
        }
        case FeatureType::Shell: {
            const auto& sh = static_cast<const model::ShellFeature&>(f);
            j["type"] = "Shell";
            j["inputs"] = {{"body", sh.body().toString()}};
            json faces = json::array();
            for (const auto& r : sh.faces()) faces.push_back(refToJson(r));
            j["params"] = {{"thickness", sh.thickness()}, {"faces", faces}};
            break;
        }
        case FeatureType::Thread: {
            const auto& t = static_cast<const model::ThreadFeature&>(f);
            j["type"] = "Thread";
            j["inputs"] = {{"body", t.body().toString()}};
            j["params"] = {{"face", refToJson(t.face())},
                           {"diameter", t.diameter()},
                           {"pitch", t.pitch()},
                           {"length", t.length()},
                           {"fit", t.fit()},
                           {"hand", t.leftHanded() ? "left" : "right"}};
            if (!t.size().empty()) j["params"]["size"] = t.size();
            // Square or round (an older SketchBillet makes the ISO shape).
            if (t.profile() != kernel::ThreadProfile::Iso)
                j["params"]["profile"] = t.profile() == kernel::ThreadProfile::Square ? "square" : "round";
            break;
        }
        case FeatureType::Draft: {
            const auto& d = static_cast<const model::DraftFeature&>(f);
            j["type"] = "Draft";
            j["inputs"] = {{"body", d.body().toString()}};
            json faces = json::array();
            for (const auto& r : d.faces()) faces.push_back(refToJson(r));
            static constexpr const char* kPulls[] = {"auto", "x", "-x", "y", "-y", "z", "-z"};
            j["params"] = {
                {"angle", d.angle()}, {"faces", faces}, {"pull", kPulls[static_cast<int>(d.pull())]}};
            if (d.neutral()) j["params"]["neutral"] = refToJson(*d.neutral());
            break;
        }
        case FeatureType::Mirror: {
            const auto& m = static_cast<const model::MirrorFeature&>(f);
            j["type"] = "Mirror";
            json steps = json::array();
            for (const auto& s : m.steps()) steps.push_back(s.toString());
            j["inputs"] = {{"body", m.body().toString()}, {"steps", steps}};
            const auto& p = m.plane();
            if (p.kind == model::MirrorPlane::Kind::Face) {
                j["params"] = {{"plane", "face"}, {"face", refToJson(p.face)}};
            } else {
                j["params"] = {{"plane", p.kind == model::MirrorPlane::Kind::YZ   ? "yz"
                                         : p.kind == model::MirrorPlane::Kind::XZ ? "xz"
                                                                                  : "xy"},
                               {"offset", p.offset}};
            }
            break;
        }
        case FeatureType::Pattern: {
            const auto& p = static_cast<const model::PatternFeature&>(f);
            const auto& l = p.layout();
            j["type"] = "Pattern";
            json steps = json::array();
            for (const auto& s : p.steps()) steps.push_back(s.toString());
            j["inputs"] = {{"body", p.body().toString()}, {"steps", steps}};
            if (l.kind == model::PatternLayout::Kind::Linear) {
                j["params"] = {
                    {"kind", "linear"},      {"count", l.count},   {"direction", vec3(l.direction)},
                    {"spacing", l.spacing},  {"count2", l.count2}, {"direction2", vec3(l.direction2)},
                    {"spacing2", l.spacing2}};
            } else {
                j["params"] = {{"kind", "circular"},
                               {"count", l.count},
                               {"center", vec3(l.center)},
                               {"axis", vec3(l.axis)},
                               {"angle", l.angle}};
            }
            break;
        }
        case FeatureType::Hole: {
            const auto& h = static_cast<const model::HoleFeature&>(f);
            j["type"] = "Hole";
            j["inputs"] = {{"body", h.body().toString()}};
            const auto& at = h.placement();
            json params = {{"diameter", h.diameter()},
                           {"kind", h.kind() == model::HoleKind::Counterbore   ? "counterbore"
                                    : h.kind() == model::HoleKind::Countersink ? "countersink"
                                                                               : "simple"},
                           {"through", h.through()},
                           {"depth", h.depth()},
                           {"counterbore_diameter", h.counterboreDiameter()},
                           {"counterbore_depth", h.counterboreDepth()},
                           {"countersink_diameter", h.countersinkDiameter()},
                           {"countersink_angle", h.countersinkAngle()},
                           {"flip", h.flipped()}};
            if (!h.size().empty()) {
                params["size"] = h.size();
                params["fit"] = h.fit() == model::HoleFit::Tap ? "tap" : "clearance";
            }
            if (at.kind == model::HolePlacement::Kind::SketchPoints) {
                params["placement"] = "points";
                j["inputs"]["sketch"] = at.sketch.toString();
            } else {
                params["placement"] = "edges";
                params["edge_a"] = refToJson(at.edgeA);
                params["edge_b"] = refToJson(at.edgeB);
                params["distance_a"] = at.distanceA;
                params["distance_b"] = at.distanceB;
            }
            j["params"] = params;
            break;
        }
        case FeatureType::Revolve: {
            const auto& r = static_cast<const model::RevolveFeature&>(f);
            j["type"] = "Revolve";
            j["inputs"] = {{"sketch", r.sketch().toString()}};
            json axis = r.axis().kind == model::RevolveAxis::Kind::X ? json("x")
                        : r.axis().kind == model::RevolveAxis::Kind::Y
                            ? json("y")
                            : json({{"line", r.axis().line.toString()}});
            j["params"] = {{"angle", r.angle()}, {"axis", axis}, {"side", sideName(r.side())}};
            if (r.operation() != model::ExtrudeOp::NewBody) {
                j["params"]["operation"] = r.operation() == model::ExtrudeOp::Join ? "join" : "cut";
                j["inputs"]["body"] = r.body().toString();
            }
            break;
        }
        case FeatureType::Sweep: {
            const auto& w = static_cast<const model::SweepFeature&>(f);
            j["type"] = "Sweep";
            j["inputs"] = {{"sketch", w.sketch().toString()}};
            j["params"] = json::object();
            if (const auto& h = w.helix()) {
                // Along a helix: its axis as a Revolve's, pitch (mm), turns and hand.
                j["params"]["helix"] = {{"axis", h->axis.kind == model::RevolveAxis::Kind::X ? json("x")
                                                 : h->axis.kind == model::RevolveAxis::Kind::Y
                                                     ? json("y")
                                                     : json({{"line", h->axis.line.toString()}})},
                                        {"pitch", h->pitch},
                                        {"turns", h->turns},
                                        {"hand", h->leftHanded ? "left" : "right"}};
            } else {
                j["inputs"]["path"] = w.path().toString();
            }
            if (w.operation() != model::ExtrudeOp::NewBody) {
                j["params"]["operation"] = w.operation() == model::ExtrudeOp::Join ? "join" : "cut";
                j["inputs"]["body"] = w.body().toString();
            }
            break;
        }
        case FeatureType::Loft: {
            const auto& l = static_cast<const model::LoftFeature&>(f);
            j["type"] = "Loft";
            json sections = json::array();
            for (const auto& s : l.sections()) sections.push_back(s.toString());
            j["inputs"] = {{"sections", sections}};
            j["params"] = {{"sides", l.straight() ? "straight" : "smooth"}};
            if (l.operation() != model::ExtrudeOp::NewBody) {
                j["params"]["operation"] = l.operation() == model::ExtrudeOp::Join ? "join" : "cut";
                j["inputs"]["body"] = l.body().toString();
            }
            break;
        }
        case FeatureType::Rib: {
            const auto& rib = static_cast<const model::RibFeature&>(f);
            j["type"] = "Rib";
            j["inputs"] = {{"sketch", rib.sketch().toString()}, {"body", rib.body().toString()}};
            const auto grow = rib.grow();
            j["params"] = {{"thickness", rib.thickness()},
                           {"side", rib.side() == model::ExtrudeSide::One    ? "one"
                                    : rib.side() == model::ExtrudeSide::Flip ? "flip"
                                                                             : "both"},
                           {"grow", grow == kernel::RibGrow::Left    ? "left"
                                    : grow == kernel::RibGrow::Right ? "right"
                                    : grow == kernel::RibGrow::Both  ? "both"
                                                                     : "auto"}};
            break;
        }
        case FeatureType::Fillet:
        case FeatureType::Chamfer: {
            const auto& e = static_cast<const model::EdgeFeature&>(f);
            const bool fillet = f.type() == FeatureType::Fillet;
            j["type"] = fillet ? "Fillet" : "Chamfer";
            j["inputs"] = {{"body", e.body().toString()}};
            json edges = json::array();
            for (const auto& r : e.edges()) edges.push_back(refToJson(r));
            j["params"] = {{fillet ? "radius" : "distance", e.size()}, {"edges", edges}};
            break;
        }
    }
    if (!f.formulas().empty()) {
        // Only steps with numbers worked out from formulas get this, so other
        // steps save exactly as before. "params" still has the numbers.
        json formulas = json::object();
        for (const auto& [key, text] : f.formulas()) formulas[key] = text;
        j["formulas"] = formulas;
    }
    return j;
}

std::unique_ptr<Feature> stepFromJson(const json& j, const FeatureId& id, std::string& why,
                                      std::string& unknownType);

// Builds a feature from its JSON, with the formulas its numbers come from. On
// failure sets `why` (technical) and, for an unknown type, `unknownType`.
std::unique_ptr<Feature> featureFromJson(const json& j, const FeatureId& id, std::string& why,
                                         std::string& unknownType) {
    auto f = stepFromJson(j, id, why, unknownType);
    if (!f || !j.contains("formulas")) return f;
    const auto& formulas = j["formulas"];
    if (!formulas.is_object()) {
        why = "step " + f->name() + ": formulas isn't a list of names and formulas";
        return nullptr;
    }
    for (const auto& [key, text] : formulas.items()) {
        // A key this SketchBillet doesn't know (from a newer SketchBillet) is kept, so saving doesn't lose
        // it.
        if (!text.is_string()) {
            why = "step " + f->name() + ": the formula for " + key + " isn't text";
            return nullptr;
        }
        f->setFormula(key, text.get<std::string>());
    }
    return f;
}

// Builds a feature from its JSON, without its formulas (see featureFromJson()).
std::unique_ptr<Feature> stepFromJson(const json& j, const FeatureId& id, std::string& why,
                                      std::string& unknownType) {
    if (!j.is_object() || !j.contains("type") || !j["type"].is_string() || !j.contains("name") ||
        !j["name"].is_string()) {
        why = "feature " + id.toString() + " has no type or name";
        return nullptr;
    }
    const auto type = j["type"].get<std::string>();
    const auto name = j["name"].get<std::string>();
    const json params = j.value("params", json::object());
    const json inputs = j.value("inputs", json::object());
    auto bad = [&](const char* what) {
        why = "step " + name + ": bad or missing " + what;
        return nullptr;
    };

    if (type == "Box") {
        const auto corner = readVec3(params.value("corner", json()));
        const auto size = readVec3(params.value("size", json()));
        if (!corner) return bad("corner");
        if (!size) return bad("size");
        return std::make_unique<model::BoxFeature>(id, name, *corner, *size);
    }
    if (type == "Cylinder") {
        const auto base = readVec3(params.value("base", json()));
        const auto axis = readVec3(params.value("axis", json()));
        const auto radius = readNumber(params.value("radius", json()));
        const auto height = readNumber(params.value("height", json()));
        if (!base) return bad("base");
        if (!axis) return bad("axis");
        if (!radius) return bad("radius");
        if (!height) return bad("height");
        return std::make_unique<model::CylinderFeature>(id, name, *base, *axis, *radius, *height);
    }
    if (type == "Boolean") {
        const auto op = readOp(params.value("operation", json()));
        const auto a = inputs.contains("a") && inputs["a"].is_string()
                           ? FeatureId::parse(inputs["a"].get<std::string>())
                           : std::nullopt;
        const auto b = inputs.contains("b") && inputs["b"].is_string()
                           ? FeatureId::parse(inputs["b"].get<std::string>())
                           : std::nullopt;
        if (!op) return bad("operation");
        if (!a) return bad("input a");
        if (!b) return bad("input b");
        return std::make_unique<model::BooleanFeature>(id, name, *op, *a, *b);
    }
    if (type == "Sketch") {
        const auto plane = readPlane(params.value("plane", json()));
        if (!plane) return bad("plane");
        auto s = sketchFromJson(params, why);
        if (!s) {
            why = "step " + name + ": " + why;
            return nullptr;
        }
        auto step = std::make_unique<model::SketchFeature>(id, name, *plane, std::move(*s));
        if (params.contains("face")) {
            const auto body = inputs.contains("body") && inputs["body"].is_string()
                                  ? FeatureId::parse(inputs["body"].get<std::string>())
                                  : std::nullopt;
            const auto face = refFromJson(params["face"]);
            if (!body) return bad("input body");
            if (!face) return bad("face");
            step->setFace(model::SketchFace{*body, *face});
        }
        if (inputs.contains("on")) {
            const auto on =
                inputs["on"].is_string() ? FeatureId::parse(inputs["on"].get<std::string>()) : std::nullopt;
            if (!on) return bad("input on");
            step->setOnPlane(*on);
        }
        return step;
    }
    if (type == "Plane") {
        model::PlaneFrom from;
        const json f = params.value("from", json());
        if (f == "face") {
            const auto body = inputs.contains("body") && inputs["body"].is_string()
                                  ? FeatureId::parse(inputs["body"].get<std::string>())
                                  : std::nullopt;
            const auto face = refFromJson(params.value("face", json()));
            if (!body) return bad("input body");
            if (!face) return bad("face");
            from.kind = model::PlaneFrom::Kind::Face;
            from.face = {*body, *face};
        } else if (f == "plane") {
            const auto plane = inputs.contains("plane") && inputs["plane"].is_string()
                                   ? FeatureId::parse(inputs["plane"].get<std::string>())
                                   : std::nullopt;
            if (!plane) return bad("input plane");
            from.kind = model::PlaneFrom::Kind::Plane;
            from.plane = *plane;
        } else {
            const auto base = readPlane(f);
            if (!base) return bad("from");
            from.base = *base;
        }
        const auto offset = readNumber(params.value("offset", json()));
        const auto angle = readNumber(params.value("angle", json()));
        if (!offset) return bad("offset");
        if (!angle) return bad("angle");
        model::PlaneHinge hinge;
        const json h = params.value("hinge", json("x"));
        if (h == "y") {
            hinge.kind = model::PlaneHinge::Kind::Y;
        } else if (h.is_object() && h.contains("edge")) {
            const auto edge = refFromJson(h["edge"]);
            if (!edge) return bad("hinge");
            hinge = {model::PlaneHinge::Kind::Edge, *edge};
        } else if (h != "x") {
            return bad("hinge");
        }
        auto step = std::make_unique<model::PlaneFeature>(id, name, from);
        step->setOffset(*offset);
        step->setAngle(*angle);
        step->setHinge(hinge);
        return step;
    }
    if (type == "Move") {
        const auto body = inputs.contains("body") && inputs["body"].is_string()
                              ? FeatureId::parse(inputs["body"].get<std::string>())
                              : std::nullopt;
        const auto offset = readVec3(params.value("offset", json()));
        const auto center = readVec3(params.value("center", json()));
        const auto axis = readVec3(params.value("axis", json()));
        const auto angle = readNumber(params.value("angle", json()));
        if (!body) return bad("input body");
        if (!offset) return bad("offset");
        if (!center) return bad("center");
        if (!axis) return bad("axis");
        if (!angle) return bad("angle");
        auto move = std::make_unique<model::MoveFeature>(id, name, *body,
                                                         kernel::Motion{*offset, *center, *axis, *angle});
        if (params.contains("copy")) {
            if (!params["copy"].is_boolean()) return bad("copy");
            move->setCopy(params["copy"].get<bool>());
        }
        return move;
    }
    if (type == "Extrude") {
        const auto sketch = inputs.contains("sketch") && inputs["sketch"].is_string()
                                ? FeatureId::parse(inputs["sketch"].get<std::string>())
                                : std::nullopt;
        const auto distance = readNumber(params.value("distance", json()));
        const auto side = readSide(params.value("side", json()));
        if (!sketch) return bad("input sketch");
        if (!distance) return bad("distance");
        if (!side) return bad("side");
        auto step = std::make_unique<model::ExtrudeFeature>(id, name, *sketch, *distance, *side);
        if (params.contains("taper")) {
            const auto taper = readNumber(params["taper"]);
            if (!taper) return bad("taper");
            step->setTaper(*taper);
        }
        const std::string op = params.value("operation", std::string("new"));
        if (op == "join" || op == "cut") {
            const auto body = inputs.contains("body") && inputs["body"].is_string()
                                  ? FeatureId::parse(inputs["body"].get<std::string>())
                                  : std::nullopt;
            if (!body) return bad("input body");
            step->setOperation(op == "join" ? model::ExtrudeOp::Join : model::ExtrudeOp::Cut, *body);
        } else if (op != "new") {
            return bad("operation");
        }
        return step;
    }
    if (type == "Import") {
        const std::string format = params.value("format", "");
        const auto kind = format == "step"  ? std::optional(model::ImportFormat::Step)
                          : format == "stl" ? std::optional(model::ImportFormat::Stl)
                          : format == "3mf" ? std::optional(model::ImportFormat::ThreeMf)
                                            : std::nullopt;
        if (!kind) return bad("format");
        const json source = params.value("source", json(""));
        if (!source.is_string()) return bad("source");
        // The contents come from the file named in "data" (read by readBytes()),
        // or, on the clipboard, from "content" (text) or "content_base64" (STL and 3MF files).
        std::shared_ptr<const std::string> content;
        if (params.contains("content")) {
            if (!params["content"].is_string()) return bad("content");
            content = std::make_shared<const std::string>(params["content"].get<std::string>());
        } else if (params.contains("content_base64")) {
            const auto bytes = params["content_base64"].is_string()
                                   ? fromBase64(params["content_base64"].get<std::string>())
                                   : std::nullopt;
            if (!bytes) return bad("content_base64");
            content = std::make_shared<const std::string>(*bytes);
        }
        auto step = std::make_unique<model::ImportFeature>(id, name, *kind, std::move(content),
                                                           source.get<std::string>());
        if (params.contains("unit")) {
            const auto unit = params["unit"].is_string() ? parseLengthUnit(params["unit"].get<std::string>())
                                                         : std::nullopt;
            if (!unit) return bad("unit");
            step->setUnit(*unit);
        }
        return step;
    }
    if (type == "Shell") {
        const auto body = inputs.contains("body") && inputs["body"].is_string()
                              ? FeatureId::parse(inputs["body"].get<std::string>())
                              : std::nullopt;
        if (!body) return bad("input body");
        const auto thickness = readNumber(params.value("thickness", json()));
        if (!thickness) return bad("thickness");
        const json list = params.value("faces", json());
        if (!list.is_array()) return bad("faces");
        std::vector<model::GeometryRef> faces;
        for (const auto& r : list) {
            const auto ref = refFromJson(r);
            if (!ref) return bad("faces");
            faces.push_back(*ref);
        }
        return std::make_unique<model::ShellFeature>(id, name, *body, std::move(faces), *thickness);
    }
    if (type == "Thread") {
        const auto body = inputs.contains("body") && inputs["body"].is_string()
                              ? FeatureId::parse(inputs["body"].get<std::string>())
                              : std::nullopt;
        if (!body) return bad("input body");
        const auto face = refFromJson(params.value("face", json()));
        if (!face) return bad("face");
        auto step = std::make_unique<model::ThreadFeature>(id, name, *body, *face, "");
        const std::string size = params.value("size", std::string());
        const auto diameter = readNumber(params.value("diameter", json()));
        const auto pitch = readNumber(params.value("pitch", json()));
        if (!diameter) return bad("diameter");
        if (!pitch) return bad("pitch");
        if (size.empty()) {
            step->setCustom(*diameter, *pitch);
        } else if (!step->setSize(size)) {
            return bad("size");
        }
        const auto length = readNumber(params.value("length", json(0.0)));
        const auto fit = readNumber(params.value("fit", json(0.2)));
        if (!length) return bad("length");
        if (!fit) return bad("fit");
        step->setLength(*length);
        step->setFit(*fit);
        const std::string hand = params.value("hand", std::string("right"));
        if (hand != "right" && hand != "left") return bad("hand");
        step->setLeftHanded(hand == "left");
        const std::string profile = params.value("profile", std::string("iso"));
        if (profile != "iso" && profile != "square" && profile != "round") return bad("profile");
        step->setProfile(profile == "square"  ? kernel::ThreadProfile::Square
                         : profile == "round" ? kernel::ThreadProfile::Round
                                              : kernel::ThreadProfile::Iso);
        return step;
    }
    if (type == "Draft") {
        const auto body = inputs.contains("body") && inputs["body"].is_string()
                              ? FeatureId::parse(inputs["body"].get<std::string>())
                              : std::nullopt;
        if (!body) return bad("input body");
        const auto angle = readNumber(params.value("angle", json()));
        if (!angle) return bad("angle");
        const json list = params.value("faces", json());
        if (!list.is_array()) return bad("faces");
        std::vector<model::GeometryRef> faces;
        for (const auto& r : list) {
            const auto ref = refFromJson(r);
            if (!ref) return bad("faces");
            faces.push_back(*ref);
        }
        auto step = std::make_unique<model::DraftFeature>(id, name, *body, std::move(faces), *angle);
        const std::string pull = params.value("pull", std::string("auto"));
        static constexpr std::pair<const char*, model::DraftPull> kPulls[] = {
            {"auto", model::DraftPull::Auto}, {"x", model::DraftPull::X},     {"-x", model::DraftPull::NegX},
            {"y", model::DraftPull::Y},       {"-y", model::DraftPull::NegY}, {"z", model::DraftPull::Z},
            {"-z", model::DraftPull::NegZ}};
        bool known = false;
        for (const auto& [text, value] : kPulls) {
            if (pull == text) {
                step->setPull(value);
                known = true;
            }
        }
        if (!known) return bad("pull");
        if (params.contains("neutral")) {
            const auto ref = refFromJson(params["neutral"]);
            if (!ref) return bad("neutral");
            step->setNeutral(*ref);
        }
        return step;
    }
    if (type == "Mirror") {
        const auto body = inputs.contains("body") && inputs["body"].is_string()
                              ? FeatureId::parse(inputs["body"].get<std::string>())
                              : std::nullopt;
        if (!body) return bad("input body");
        std::vector<FeatureId> steps;
        const json list = inputs.value("steps", json::array());
        if (!list.is_array()) return bad("input steps");
        for (const auto& s : list) {
            const auto step = s.is_string() ? FeatureId::parse(s.get<std::string>()) : std::nullopt;
            if (!step) return bad("input steps");
            steps.push_back(*step);
        }
        model::MirrorPlane plane;
        const std::string kind = params.value("plane", std::string());
        if (kind == "face") {
            const auto face = refFromJson(params.value("face", json()));
            if (!face) return bad("face");
            plane.kind = model::MirrorPlane::Kind::Face;
            plane.face = *face;
        } else if (kind == "yz" || kind == "xz" || kind == "xy") {
            const auto offset = readNumber(params.value("offset", json()));
            if (!offset) return bad("offset");
            plane.kind = kind == "yz"   ? model::MirrorPlane::Kind::YZ
                         : kind == "xz" ? model::MirrorPlane::Kind::XZ
                                        : model::MirrorPlane::Kind::XY;
            plane.offset = *offset;
        } else {
            return bad("plane");
        }
        return std::make_unique<model::MirrorFeature>(id, name, *body, std::move(steps), plane);
    }
    if (type == "Pattern") {
        const auto body = inputs.contains("body") && inputs["body"].is_string()
                              ? FeatureId::parse(inputs["body"].get<std::string>())
                              : std::nullopt;
        if (!body) return bad("input body");
        std::vector<FeatureId> steps;
        const json list = inputs.value("steps", json::array());
        if (!list.is_array()) return bad("input steps");
        for (const auto& s : list) {
            const auto step = s.is_string() ? FeatureId::parse(s.get<std::string>()) : std::nullopt;
            if (!step) return bad("input steps");
            steps.push_back(*step);
        }
        model::PatternLayout l;
        const std::string kind = params.value("kind", std::string());
        const json count = params.value("count", json());
        if (!count.is_number_integer()) return bad("count");
        l.count = count.get<int>();
        if (kind == "linear") {
            const auto direction = readVec3(params.value("direction", json()));
            const auto spacing = readNumber(params.value("spacing", json()));
            const auto direction2 = readVec3(params.value("direction2", json()));
            const auto spacing2 = readNumber(params.value("spacing2", json()));
            const json count2 = params.value("count2", json());
            if (!direction) return bad("direction");
            if (!spacing) return bad("spacing");
            if (!direction2) return bad("direction2");
            if (!spacing2) return bad("spacing2");
            if (!count2.is_number_integer()) return bad("count2");
            l.direction = *direction;
            l.spacing = *spacing;
            l.direction2 = *direction2;
            l.spacing2 = *spacing2;
            l.count2 = count2.get<int>();
        } else if (kind == "circular") {
            l.kind = model::PatternLayout::Kind::Circular;
            const auto center = readVec3(params.value("center", json()));
            const auto axis = readVec3(params.value("axis", json()));
            const auto angle = readNumber(params.value("angle", json()));
            if (!center) return bad("center");
            if (!axis) return bad("axis");
            if (!angle) return bad("angle");
            l.center = *center;
            l.axis = *axis;
            l.angle = *angle;
        } else {
            return bad("kind");
        }
        return std::make_unique<model::PatternFeature>(id, name, *body, std::move(steps), l);
    }
    if (type == "Hole") {
        const auto body = inputs.contains("body") && inputs["body"].is_string()
                              ? FeatureId::parse(inputs["body"].get<std::string>())
                              : std::nullopt;
        if (!body) return bad("input body");
        model::HolePlacement at;
        const std::string placement = params.value("placement", std::string());
        if (placement == "points") {
            const auto sketch = inputs.contains("sketch") && inputs["sketch"].is_string()
                                    ? FeatureId::parse(inputs["sketch"].get<std::string>())
                                    : std::nullopt;
            if (!sketch) return bad("input sketch");
            at.sketch = *sketch;
        } else if (placement == "edges") {
            at.kind = model::HolePlacement::Kind::FromEdges;
            const auto a = refFromJson(params.value("edge_a", json()));
            const auto b = refFromJson(params.value("edge_b", json()));
            const auto da = readNumber(params.value("distance_a", json()));
            const auto db = readNumber(params.value("distance_b", json()));
            if (!a) return bad("edge_a");
            if (!b) return bad("edge_b");
            if (!da) return bad("distance_a");
            if (!db) return bad("distance_b");
            at.edgeA = *a;
            at.edgeB = *b;
            at.distanceA = *da;
            at.distanceB = *db;
        } else {
            return bad("placement");
        }
        std::optional<double> nums[6];
        const char* keys[6] = {
            "diameter",         "depth", "counterbore_diameter", "counterbore_depth", "countersink_diameter",
            "countersink_angle"};
        for (int k = 0; k < 6; ++k) {
            nums[k] = readNumber(params.value(keys[k], json()));
            if (!nums[k]) return bad(keys[k]);
        }
        const json through = params.value("through", json());
        const json flip = params.value("flip", json(false));
        if (!through.is_boolean()) return bad("through");
        if (!flip.is_boolean()) return bad("flip");
        const std::string kind = params.value("kind", std::string());
        if (kind != "simple" && kind != "counterbore" && kind != "countersink") return bad("kind");
        auto step = std::make_unique<model::HoleFeature>(id, name, *body, at, *nums[0]);
        step->setKind(kind == "counterbore"   ? model::HoleKind::Counterbore
                      : kind == "countersink" ? model::HoleKind::Countersink
                                              : model::HoleKind::Simple);
        step->setDepth(through.get<bool>(), *nums[1]);
        step->setCounterbore(*nums[2], *nums[3]);
        step->setCountersink(*nums[4], *nums[5]);
        // The screw size is only a name: the saved numbers are what it drills.
        if (params.contains("size") && params["size"].is_string()) {
            step->setSizeName(params["size"].get<std::string>(),
                              params.value("fit", std::string("clearance")) == "tap"
                                  ? model::HoleFit::Tap
                                  : model::HoleFit::Clearance);
        }
        step->setFlipped(flip.get<bool>());
        return step;
    }
    if (type == "Revolve") {
        const auto sketch = inputs.contains("sketch") && inputs["sketch"].is_string()
                                ? FeatureId::parse(inputs["sketch"].get<std::string>())
                                : std::nullopt;
        const auto angle = readNumber(params.value("angle", json()));
        const auto side = readSide(params.value("side", json()));
        if (!sketch) return bad("input sketch");
        if (!angle) return bad("angle");
        if (!side) return bad("side");
        // "x", "y", or {"line": <entity id>}.
        const json a = params.value("axis", json());
        model::RevolveAxis axis;
        if (a == "x") {
            axis.kind = model::RevolveAxis::Kind::X;
        } else if (a == "y") {
            axis.kind = model::RevolveAxis::Kind::Y;
        } else if (a.is_object() && a.contains("line") && a["line"].is_string()) {
            const auto line = EntityId::parse(a["line"].get<std::string>());
            if (!line) return bad("axis");
            axis = {model::RevolveAxis::Kind::Line, *line};
        } else {
            return bad("axis");
        }
        auto step = std::make_unique<model::RevolveFeature>(id, name, *sketch, axis, *angle);
        step->setSide(*side);
        const std::string op = params.value("operation", std::string("new"));
        if (op == "join" || op == "cut") {
            const auto body = inputs.contains("body") && inputs["body"].is_string()
                                  ? FeatureId::parse(inputs["body"].get<std::string>())
                                  : std::nullopt;
            if (!body) return bad("input body");
            step->setOperation(op == "join" ? model::ExtrudeOp::Join : model::ExtrudeOp::Cut, *body);
        } else if (op != "new") {
            return bad("operation");
        }
        return step;
    }
    if (type == "Sweep") {
        const auto input = [&](const char* key) {
            return inputs.contains(key) && inputs[key].is_string()
                       ? FeatureId::parse(inputs[key].get<std::string>())
                       : std::nullopt;
        };
        const auto sketch = input("sketch");
        if (!sketch) return bad("input sketch");
        auto step = std::make_unique<model::SweepFeature>(id, name, *sketch, FeatureId{});
        if (params.contains("helix")) {
            const json& h = params["helix"];
            if (!h.is_object()) return bad("helix");
            model::SweepHelix helix;
            const json a = h.value("axis", json());
            if (a == "x") {
                helix.axis.kind = model::RevolveAxis::Kind::X;
            } else if (a == "y") {
                helix.axis.kind = model::RevolveAxis::Kind::Y;
            } else if (a.is_object() && a.contains("line") && a["line"].is_string()) {
                const auto line = EntityId::parse(a["line"].get<std::string>());
                if (!line) return bad("helix axis");
                helix.axis = {model::RevolveAxis::Kind::Line, *line};
            } else {
                return bad("helix axis");
            }
            const auto pitch = readNumber(h.value("pitch", json()));
            const auto turns = readNumber(h.value("turns", json()));
            const std::string hand = h.value("hand", std::string("right"));
            if (!pitch) return bad("helix pitch");
            if (!turns) return bad("helix turns");
            if (hand != "right" && hand != "left") return bad("helix hand");
            helix.pitch = *pitch;
            helix.turns = *turns;
            helix.leftHanded = hand == "left";
            step->setHelix(helix);
        } else {
            const auto path = input("path");
            if (!path) return bad("input path");
            step->setPath(*path);
        }
        const std::string op = params.value("operation", std::string("new"));
        if (op == "join" || op == "cut") {
            const auto body = input("body");
            if (!body) return bad("input body");
            step->setOperation(op == "join" ? model::ExtrudeOp::Join : model::ExtrudeOp::Cut, *body);
        } else if (op != "new") {
            return bad("operation");
        }
        return step;
    }
    if (type == "Loft") {
        std::vector<FeatureId> sections;
        const json list = inputs.value("sections", json());
        if (!list.is_array() || list.size() < 2) return bad("input sections");
        for (const auto& s : list) {
            const auto section = s.is_string() ? FeatureId::parse(s.get<std::string>()) : std::nullopt;
            if (!section) return bad("input sections");
            sections.push_back(*section);
        }
        auto step = std::make_unique<model::LoftFeature>(id, name, std::move(sections));
        const std::string sides = params.value("sides", std::string("smooth"));
        if (sides != "smooth" && sides != "straight") return bad("sides");
        step->setStraight(sides == "straight");
        const std::string op = params.value("operation", std::string("new"));
        if (op == "join" || op == "cut") {
            const auto body = inputs.contains("body") && inputs["body"].is_string()
                                  ? FeatureId::parse(inputs["body"].get<std::string>())
                                  : std::nullopt;
            if (!body) return bad("input body");
            step->setOperation(op == "join" ? model::ExtrudeOp::Join : model::ExtrudeOp::Cut, *body);
        } else if (op != "new") {
            return bad("operation");
        }
        return step;
    }
    if (type == "Rib") {
        const auto input = [&](const char* key) {
            return inputs.contains(key) && inputs[key].is_string()
                       ? FeatureId::parse(inputs[key].get<std::string>())
                       : std::nullopt;
        };
        const auto sketch = input("sketch");
        const auto body = input("body");
        if (!sketch) return bad("input sketch");
        if (!body) return bad("input body");
        auto step = std::make_unique<model::RibFeature>(id, name, *sketch, *body);
        const auto thickness = readNumber(params.value("thickness", json()));
        if (!thickness) return bad("thickness");
        step->setThickness(*thickness);
        const std::string side = params.value("side", std::string("both"));
        if (side != "one" && side != "flip" && side != "both") return bad("side");
        step->setSide(side == "one"    ? model::ExtrudeSide::One
                      : side == "flip" ? model::ExtrudeSide::Flip
                                       : model::ExtrudeSide::Both);
        const std::string grow = params.value("grow", std::string("auto"));
        if (grow != "auto" && grow != "left" && grow != "right" && grow != "both") return bad("grow");
        step->setGrow(grow == "left"    ? kernel::RibGrow::Left
                      : grow == "right" ? kernel::RibGrow::Right
                      : grow == "both"  ? kernel::RibGrow::Both
                                        : kernel::RibGrow::Auto);
        return step;
    }
    if (type == "Fillet" || type == "Chamfer") {
        const bool fillet = type == "Fillet";
        const auto body = inputs.contains("body") && inputs["body"].is_string()
                              ? FeatureId::parse(inputs["body"].get<std::string>())
                              : std::nullopt;
        const auto size = readNumber(params.value(fillet ? "radius" : "distance", json()));
        if (!body) return bad("input body");
        if (!size) return bad(fillet ? "radius" : "distance");
        const json edgeList = params.value("edges", json());
        if (!edgeList.is_array()) return bad("edges");
        std::vector<model::GeometryRef> edges;
        for (const auto& e : edgeList) {
            auto r = refFromJson(e);
            if (!r) return bad("edges");
            edges.push_back(std::move(*r));
        }
        if (fillet) return std::make_unique<model::FilletFeature>(id, name, *body, std::move(edges), *size);
        return std::make_unique<model::ChamferFeature>(id, name, *body, std::move(edges), *size);
    }
    unknownType = type;
    why = "step " + name + " has unknown type " + type;
    return nullptr;
}

json materialToJson(const model::Material& m) {
    return {{"id", m.key},
            {"name", m.name},
            {"density", m.density},
            {"color", model::colorText(m.color)},
            {"youngs_modulus", m.youngsModulus},
            {"poissons_ratio", m.poissonsRatio},
            {"yield_strength", m.yieldStrength},
            {"cost_per_kg", m.costPerKg}};
}

std::optional<model::Material> materialFromJson(const json& j) {
    if (!j.is_object()) return std::nullopt;
    model::Material m;
    const auto key = MaterialId::parse(j.value("id", ""));
    const auto color = model::parseColor(j.value("color", ""));
    const auto density = readNumber(j.value("density", json()));
    if (!key || !color || !density || !j.contains("name") || !j["name"].is_string()) return std::nullopt;
    m.key = key->toString();
    m.name = j["name"].get<std::string>();
    m.density = *density;
    m.color = *color;
    m.youngsModulus = readNumber(j.value("youngs_modulus", json(0))).value_or(0);
    m.poissonsRatio = readNumber(j.value("poissons_ratio", json(0))).value_or(0);
    m.yieldStrength = readNumber(j.value("yield_strength", json(0))).value_or(0);
    m.costPerKg = readNumber(j.value("cost_per_kg", json(0))).value_or(0);
    return m;
}

std::string featurePath(const FeatureId& id) {
    return "features/" + id.toString() + ".json";
}

std::string dump(const json& j) {
    return j.dump(2) + "\n";
}

}  // namespace

// ---------------------------------------------------------------------------
// Writing
// ---------------------------------------------------------------------------

namespace {

using Entries = std::deque<std::pair<std::string, std::string>>;  // deque: stable addresses for libzip

json parametersJson(const Document& doc) {
    json list = json::array();
    for (const auto& p : doc.parameters().parameters()) {
        json pj{{"id", p.id.toString()}, {"name", p.name}, {"expression", p.expression}};
        if (!p.note.empty()) pj["note"] = p.note;
        list.push_back(std::move(pj));
    }
    return json{{"parameters", list}};
}

json documentJson(const Document& doc) {
    json document{{"id", doc.id().toString()}, {"kind", kindName(doc.kind())}, {"name", doc.name()}};
    if (doc.lengthUnit() != LengthUnit::Millimeter) {
        // The unit the design shows lengths in. Only designs that changed it get
        // this, so other designs save exactly as before. (The numbers in the file
        // are still in mm: see "units".)
        document["lengthUnit"] = std::string(unitSymbol(doc.lengthUnit()));
    }
    return document;
}

// ---------------------------------------------------------------------------
// Drawings (schema 3): drawings.json
// ---------------------------------------------------------------------------

json drawingsJson(const model::Drawings& drawings) {
    json sheets = json::array();
    for (const auto& sheet : drawings.sheets) {
        json views = json::array();
        for (const auto& v : sheet.views) {
            json view{{"id", v.id.toString()}, {"name", v.name}, {"side", model::sideName(v.side)}};
            if (!v.from.isNil()) view["from"] = v.from.toString();
            if (v.scale) view["scale"] = model::scaleText(*v.scale);
            if (v.at) view["at"] = json::array({v.at->x, v.at->y});
            view["hidden"] = v.hidden;
            view["smooth"] = v.smooth;
            if (v.section) {
                json cut{{"label", v.section->label}};
                if (v.section->at) cut["at"] = *v.section->at;
                view["section"] = std::move(cut);
            }
            if (v.exploded) view["exploded"] = v.exploded->toString();
            views.push_back(std::move(view));
        }
        const auto& t = sheet.title;
        json one{{"id", sheet.id.toString()},
                 {"name", sheet.name},
                 {"paper", model::paperName(sheet.paper)},
                 {"portrait", sheet.portrait}};
        if (sheet.part) one["part"] = sheet.part->toString();            // none: the whole assembly
        if (sheet.scale) one["scale"] = model::scaleText(*sheet.scale);  // none: picked by itself
        one["title"] = {{"title", t.title},     {"material", t.material}, {"drawn_by", t.drawnBy},
                        {"class", t.className}, {"teacher", t.teacher},   {"date", t.date}};
        one["views"] = std::move(views);
        // The sizes the student moved or removed, and the sheet's size settings,
        // only when they aren't as they start.
        if (!sheet.sizes.empty()) {
            json sizes = json::array();
            for (const auto& c : sheet.sizes) {
                json sj{{"key", c.key}};
                if (c.removed) sj["removed"] = true;
                if (c.out) sj["out"] = *c.out;
                if (c.bend) sj["bend"] = json::array({c.bend->x, c.bend->y});
                sizes.push_back(std::move(sj));
            }
            one["sizes"] = std::move(sizes);
        }
        if (sheet.names) one["names"] = true;
        if (!sheet.centerMarks) one["centerMarks"] = false;
        if (!sheet.partsList) one["partsList"] = false;
        if (!sheet.balloons) one["balloons"] = false;
        if (!sheet.balloonMoves.empty()) {
            json moves = json::array();
            for (const auto& m : sheet.balloonMoves)
                moves.push_back({{"part", m.part.toString()}, {"at", json::array({m.at.x, m.at.y})}});
            one["balloonMoves"] = std::move(moves);
        }
        if (sheet.partsListAt) one["partsListAt"] = json::array({sheet.partsListAt->x, sheet.partsListAt->y});
        // The sizes the student picked: what each measures, by the edges' names.
        if (!sheet.picked.empty()) {
            json picked = json::array();
            for (const auto& p : sheet.picked) {
                json picks = json::array();
                for (const auto& pick : p.picks)
                    picks.push_back({{"body", pick.body.toString()}, {"edge", refToJson(pick.ref)}});
                picked.push_back({{"id", p.id.toString()},
                                  {"name", p.name},
                                  {"view", p.view.toString()},
                                  {"kind", model::pickedKindName(p.kind)},
                                  {"picks", std::move(picks)}});
            }
            one["picked"] = std::move(picked);
        }
        sheets.push_back(std::move(one));
    }
    json out{{"sheets", sheets}};
    if (drawings.projection) out["projection"] = model::projectionName(*drawings.projection);
    // An assembly's parts its sections always cut, or never do.
    if (!drawings.partCuts.empty()) {
        json cuts = json::array();
        for (const auto& c : drawings.partCuts) cuts.push_back({{"part", c.part.toString()}, {"cut", c.cut}});
        out["partCuts"] = std::move(cuts);
    }
    return out;
}

// Reads drawings.json; on a problem, says what's wrong in `why`.
std::optional<model::Drawings> drawingsFromJson(const json& j, std::string& why) {
    model::Drawings out;
    const auto text = [](const json& o, const char* key) -> std::optional<std::string> {
        if (!o.is_object() || !o.contains(key) || !o[key].is_string()) return std::nullopt;
        return o[key].get<std::string>();
    };
    if (const auto p = text(j, "projection")) {
        out.projection = model::parseProjection(*p);
        if (!out.projection) {
            why = "drawings.json has a projection that isn't third or first";
            return std::nullopt;
        }
    }
    const json sheets = j.is_object() ? j.value("sheets", json()) : json();
    if (!sheets.is_array()) {
        why = "drawings.json has no sheet list";
        return std::nullopt;
    }
    const json cuts = j.value("partCuts", json::array());
    if (!cuts.is_array()) {
        why = "drawings.json has part cuts that aren't a list";
        return std::nullopt;
    }
    for (const auto& cj : cuts) {
        const auto part = text(cj, "part") ? DocId::parse(*text(cj, "part")) : std::nullopt;
        if (!part || !cj.contains("cut") || !cj["cut"].is_boolean()) {
            why = "drawings.json has a part cut without its part or whether it's cut";
            return std::nullopt;
        }
        out.partCuts.push_back({*part, cj["cut"].get<bool>()});
    }
    for (const auto& sj : sheets) {
        model::Sheet sheet;
        const auto id = text(sj, "id") ? SheetId::parse(*text(sj, "id")) : std::nullopt;
        const auto name = text(sj, "name");
        const auto paper = text(sj, "paper") ? model::parsePaper(*text(sj, "paper")) : std::nullopt;
        const json views = sj.is_object() ? sj.value("views", json()) : json();
        if (!id || !name || !paper || !views.is_array()) {
            why = "a sheet in drawings.json is missing its id, name, paper or views";
            return std::nullopt;
        }
        sheet.id = *id;
        sheet.name = *name;
        sheet.paper = *paper;
        sheet.portrait = sj.value("portrait", false);
        if (sj.contains("part")) {
            const auto part = text(sj, "part") ? DocId::parse(*text(sj, "part")) : std::nullopt;
            if (!part) {
                why = "sheet " + *name + " draws a part that can't be read";
                return std::nullopt;
            }
            sheet.part = *part;
        }
        if (const auto scale = text(sj, "scale")) {
            sheet.scale = model::parseScale(*scale);
            if (!sheet.scale) {
                why = "sheet " + *name + " has a scale that can't be read";
                return std::nullopt;
            }
        }
        const json t = sj.value("title", json::object());
        auto line = [&](const char* key) { return text(t, key).value_or(""); };
        sheet.title = {line("title"), line("material"), line("drawn_by"),
                       line("class"), line("teacher"),  line("date")};
        for (const auto& vj : views) {
            model::DrawingView v;
            const auto vid = text(vj, "id") ? DrawingViewId::parse(*text(vj, "id")) : std::nullopt;
            const auto vname = text(vj, "name");
            const auto side = text(vj, "side") ? model::parseSide(*text(vj, "side")) : std::nullopt;
            if (!vid || !vname || !side) {
                why = "a view on sheet " + *name + " is missing its id, name or side";
                return std::nullopt;
            }
            v.id = *vid;
            v.name = *vname;
            v.side = *side;
            if (const auto from = text(vj, "from")) {
                const auto fid = DrawingViewId::parse(*from);
                if (!fid) {
                    why = "view " + *vname + " is made from a view without a valid id";
                    return std::nullopt;
                }
                v.from = *fid;
            }
            if (const auto scale = text(vj, "scale")) {
                v.scale = model::parseScale(*scale);
                if (!v.scale) {
                    why = "view " + *vname + " has a scale that can't be read";
                    return std::nullopt;
                }
            }
            if (vj.contains("at")) {
                const auto& at = vj["at"];
                if (!at.is_array() || at.size() != 2 || !at[0].is_number() || !at[1].is_number()) {
                    why = "view " + *vname + " has a place that isn't two numbers";
                    return std::nullopt;
                }
                v.at = kernel::Point2{at[0].get<double>(), at[1].get<double>()};
            }
            v.hidden = vj.value("hidden", true);
            v.smooth = vj.value("smooth", false);
            if (vj.contains("section")) {
                const json& cj = vj["section"];
                const auto label = text(cj, "label");
                const bool atGood = !cj.is_object() || !cj.contains("at") || cj["at"].is_number();
                if (!cj.is_object() || !label || !atGood) {
                    why = "section " + *vname + " has a cut that can't be read";
                    return std::nullopt;
                }
                model::SectionCut cut;
                cut.label = *label;
                if (cj.contains("at")) cut.at = cj["at"].get<double>();
                v.section = cut;
            }
            if (vj.contains("exploded")) {
                const auto e =
                    text(vj, "exploded") ? ExplodedViewId::parse(*text(vj, "exploded")) : std::nullopt;
                if (!e) {
                    why = "view " + *vname + " shows an exploded view that can't be read";
                    return std::nullopt;
                }
                v.exploded = *e;
            }
            sheet.views.push_back(std::move(v));
        }
        const json sizes = sj.value("sizes", json::array());
        if (!sizes.is_array()) {
            why = "sheet " + *name + " has sizes that aren't a list";
            return std::nullopt;
        }
        for (const auto& cj : sizes) {
            model::SizeChange c;
            const auto key = text(cj, "key");
            if (!key) {
                why = "a size on sheet " + *name + " has no key";
                return std::nullopt;
            }
            c.key = *key;
            c.removed = cj.value("removed", false);
            if (cj.contains("out")) {
                if (!cj["out"].is_number()) {
                    why = "size " + *key + " on sheet " + *name + " has an out that isn't a number";
                    return std::nullopt;
                }
                c.out = cj["out"].get<double>();
            }
            if (cj.contains("bend")) {
                const auto& b = cj["bend"];
                if (!b.is_array() || b.size() != 2 || !b[0].is_number() || !b[1].is_number()) {
                    why = "size " + *key + " on sheet " + *name + " has a bend that isn't two numbers";
                    return std::nullopt;
                }
                c.bend = kernel::Point2{b[0].get<double>(), b[1].get<double>()};
            }
            sheet.sizes.push_back(std::move(c));
        }
        sheet.names = sj.value("names", false);
        sheet.centerMarks = sj.value("centerMarks", true);
        sheet.partsList = sj.value("partsList", true);
        sheet.balloons = sj.value("balloons", true);
        const auto twoNumbers = [](const json& v) {
            return v.is_array() && v.size() == 2 && v[0].is_number() && v[1].is_number();
        };
        const json moves = sj.value("balloonMoves", json::array());
        if (!moves.is_array()) {
            why = "sheet " + *name + " has moved balloons that aren't a list";
            return std::nullopt;
        }
        for (const auto& mj : moves) {
            const auto part = text(mj, "part") ? DocId::parse(*text(mj, "part")) : std::nullopt;
            if (!part || !mj.contains("at") || !twoNumbers(mj["at"])) {
                why = "sheet " + *name + " has a moved balloon without its part or where it is";
                return std::nullopt;
            }
            sheet.balloonMoves.push_back({*part, {mj["at"][0].get<double>(), mj["at"][1].get<double>()}});
        }
        if (sj.contains("partsListAt")) {
            if (!twoNumbers(sj["partsListAt"])) {
                why = "sheet " + *name + " has a parts list place that isn't two numbers";
                return std::nullopt;
            }
            sheet.partsListAt =
                kernel::Point2{sj["partsListAt"][0].get<double>(), sj["partsListAt"][1].get<double>()};
        }
        const json picked = sj.value("picked", json::array());
        if (!picked.is_array()) {
            why = "sheet " + *name + " has picked sizes that aren't a list";
            return std::nullopt;
        }
        for (const auto& pj : picked) {
            model::PickedSize p;
            const auto pid = text(pj, "id") ? DrawingSizeId::parse(*text(pj, "id")) : std::nullopt;
            const auto pname = text(pj, "name");
            const auto view = text(pj, "view") ? DrawingViewId::parse(*text(pj, "view")) : std::nullopt;
            const auto kind = text(pj, "kind") ? model::parsePickedKind(*text(pj, "kind")) : std::nullopt;
            const json picks = pj.is_object() ? pj.value("picks", json()) : json();
            if (!pid || !pname || !view || !kind || !picks.is_array()) {
                why = "a picked size on sheet " + *name + " is missing its id, name, view, kind or edges";
                return std::nullopt;
            }
            p.id = *pid;
            p.name = *pname;
            p.view = *view;
            p.kind = *kind;
            for (const auto& ej : picks) {
                const auto body = text(ej, "body") ? FeatureId::parse(*text(ej, "body")) : std::nullopt;
                const auto ref =
                    ej.is_object() && ej.contains("edge") ? refFromJson(ej["edge"]) : std::nullopt;
                if (!body || !ref) {
                    why = "size " + *pname + " on sheet " + *name + " has an edge that can't be read";
                    return std::nullopt;
                }
                p.picks.push_back({*body, *ref});
            }
            sheet.picked.push_back(std::move(p));
        }
        out.sheets.push_back(std::move(sheet));
    }
    return out;
}

// The schema a design is written with: kFileSchemaVersion (3) if it or any of
// its parts has drawings, so an older SketchBillet refuses it rather than losing
// them; otherwise as before drawings.
int schemaOf(const Document& doc) {
    if (!doc.drawings().empty()) return kFileSchemaVersion;
    for (const auto* part : doc.parts())
        if (!part->drawings().empty()) return kFileSchemaVersion;
    return doc.kind() == model::DocKind::Assembly ? kAssemblySchemaVersion : kPartSchemaVersion;
}

// A part's files, as a part's .sb file has them (schema 1).
void partEntries(const Document& doc, Entries& entries) {
    json timeline = json::array();
    json files = json::array({"timeline.json"});
    if (!doc.customMaterials().empty()) {
        // Only designs with materials of their own get this file, so other designs
        // save exactly as before.
        json materials = json::array();
        for (const auto& m : doc.customMaterials()) materials.push_back(materialToJson(m));
        entries.emplace_back("materials.json", dump(json{{"materials", materials}}));
        files.push_back("materials.json");
    }
    if (!doc.parameters().empty()) {
        // Only designs with parameters get this file, so other designs save exactly as before.
        entries.emplace_back("parameters.json", dump(parametersJson(doc)));
        files.push_back("parameters.json");
    }
    for (std::size_t i = 0; i < doc.featureCount(); ++i) {
        const Feature& f = doc.featureAt(i);
        timeline.push_back({{"id", f.id().toString()}, {"suppressed", f.suppressed()}});
        entries.emplace_back(featurePath(f.id()), dump(featureToJson(f)));
        files.push_back(featurePath(f.id()));
        if (f.type() == FeatureType::Import) {
            // The imported file, as it was: only designs with imports have these.
            const auto& im = static_cast<const model::ImportFeature&>(f);
            entries.emplace_back(importPath(im), im.content());
            files.push_back(importPath(im));
        }
    }
    if (const auto folders = doc.folders(); !folders.empty()) {
        // Only designs with folders get this file, so other designs save exactly as before.
        json list = json::array();
        for (const auto& folder : folders) {
            json steps = json::array();
            for (const auto& id : folder.steps) steps.push_back(id.toString());
            list.push_back({{"id", folder.id.toString()}, {"name", folder.name}, {"steps", steps}});
        }
        entries.emplace_back("folders.json", dump(json{{"folders", list}}));
        files.push_back("folders.json");
    }
    if (!doc.drawings().empty()) {
        // Only designs with drawings get this file (and schema 3).
        entries.emplace_back("drawings.json", dump(drawingsJson(doc.drawings())));
        files.push_back("drawings.json");
    }
    const json manifest{
        {"format", "sketchbillet"},      {"schema", schemaOf(doc)},
        {"app", std::string(version())}, {"units", {{"length", "mm"}, {"angle", "rad"}}},
        {"document", documentJson(doc)}, {"files", files},
    };
    json timelineJson{{"features", timeline}};
    // Only a rolled-back design says where the marker is, so others save exactly as before.
    if (const auto marker = doc.marker())
        timelineJson["rollback"] = marker->isNil() ? "start" : marker->toString();
    entries.emplace_front("timeline.json", dump(timelineJson));
    entries.emplace_front("manifest.json", dump(manifest));
}

std::filesystem::path fromUtf8(const std::string& text) {
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

std::string toUtf8(const std::filesystem::path& p) {
    const auto text = p.generic_u8string();
    return std::string(text.begin(), text.end());
}

// A linked part's link.json. Its path is relative to the assembly's folder when
// that's known, with forward slashes on every system.
json linkJson(const DocId& part, const model::PartLink& link, const std::filesystem::path& folder) {
    auto path = fromUtf8(link.path);
    if (!folder.empty() && path.is_absolute()) {
        if (auto relative = path.lexically_relative(folder); !relative.empty()) path = relative;
    }
    return {{"path", toUtf8(path)},
            {"documentId", part.toString()},
            {"sha256", link.sha256},
            {"updated", link.updated}};
}

json placementJson(const kernel::Placement& p) {
    return {{"origin", vec3(p.origin)}, {"xAxis", vec3(p.xAxis)}, {"zAxis", vec3(p.zAxis)}};
}

// A joint's side: its component, and what's picked on its part.
json jointOriginJson(const model::JointOrigin& o) {
    json j{{"component", o.component.toString()}};
    if (!o.body.isNil()) j["body"] = o.body.toString();
    if (o.element) j["element"] = refToJson(*o.element);
    if (o.at != model::OriginAt::Middle) j["at"] = o.at == model::OriginAt::Start ? "start" : "end";
    return j;
}

std::optional<model::JointOrigin> jointOriginFromJson(const json& j) {
    if (!j.is_object()) return std::nullopt;
    const auto component = model::ComponentId::parse(j.value("component", ""));
    if (!component) return std::nullopt;
    model::JointOrigin o;
    o.component = *component;
    if (j.contains("body")) {
        const auto body = FeatureId::parse(j.value("body", ""));
        if (!body) return std::nullopt;
        o.body = *body;
    }
    if (j.contains("element")) {
        o.element = refFromJson(j["element"]);
        if (!o.element) return std::nullopt;
    }
    const std::string at = j.value("at", "middle");
    o.at = at == "start" ? model::OriginAt::Start
           : at == "end" ? model::OriginAt::End
                         : model::OriginAt::Middle;
    return o;
}

json jointJson(const model::Joint& joint) {
    json j{{"id", joint.id.toString()},
           {"name", joint.name},
           {"kind", model::jointKindName(joint.kind)},
           {"a", jointOriginJson(joint.a)},
           {"b", jointOriginJson(joint.b)},
           {"flip", joint.flip},
           {"angle", joint.angle},
           {"offset", joint.offset},
           {"value", joint.value},
           {"rest", joint.rest},
           {"off", joint.off}};
    if (joint.lowest) j["lowest"] = *joint.lowest;
    if (joint.highest) j["highest"] = *joint.highest;
    return j;
}

std::optional<model::Joint> jointFromJson(const json& j) {
    if (!j.is_object()) return std::nullopt;
    const auto id = JointId::parse(j.value("id", ""));
    const auto a = jointOriginFromJson(j.value("a", json()));
    const auto b = jointOriginFromJson(j.value("b", json()));
    const std::string kind = j.value("kind", "");
    if (!id || !a || !b || !j.contains("name") || !j["name"].is_string() ||
        (kind != "rigid" && kind != "revolute" && kind != "slider"))
        return std::nullopt;
    model::Joint joint;
    joint.id = *id;
    joint.name = j["name"].get<std::string>();
    joint.kind = kind == "revolute" ? model::JointKind::Revolute
                 : kind == "slider" ? model::JointKind::Slider
                                    : model::JointKind::Rigid;
    joint.a = *a;
    joint.b = *b;
    joint.flip = j.value("flip", false);
    joint.angle = readNumber(j.value("angle", json(0))).value_or(0);
    joint.offset = readNumber(j.value("offset", json(0))).value_or(0);
    joint.value = readNumber(j.value("value", json(0))).value_or(0);
    joint.rest = readNumber(j.value("rest", json(0))).value_or(0);
    if (j.contains("lowest")) joint.lowest = readNumber(j["lowest"]);
    if (j.contains("highest")) joint.highest = readNumber(j["highest"]);
    joint.off = j.value("off", false);
    return joint;
}

// An assembly's files (schema 2): its components, its joints (joints.json, if
// it has any), its press fits (pressfits.json, if it has any), and each inside
// part's files
// under parts/<the part's design id>/, as a part's .sb file has them.
void assemblyEntries(const Document& doc, Entries& entries, const std::filesystem::path& folder) {
    json files = json::array({"components.json"});
    json components = json::array();
    for (const auto& c : doc.components()) {
        components.push_back({{"id", c.id.toString()},
                              {"name", c.name},
                              {"part", c.part.toString()},
                              {"grounded", c.grounded},
                              {"placement", placementJson(c.placement)}});
    }
    entries.emplace_back("components.json", dump(json{{"components", components}}));
    if (!doc.joints().empty()) {
        json joints = json::array();
        for (const auto& j : doc.joints()) joints.push_back(jointJson(j));
        entries.emplace_back("joints.json", dump(json{{"joints", joints}}));
        files.push_back("joints.json");
    }
    if (!doc.pressFits().empty()) {
        json fits = json::array();
        for (const auto& f : doc.pressFits())
            fits.push_back({{"id", f.id.toString()}, {"a", f.a.toString()}, {"b", f.b.toString()}});
        entries.emplace_back("pressfits.json", dump(json{{"press_fits", fits}}));
        files.push_back("pressfits.json");
    }
    if (!doc.explodedViews().empty()) {
        json views = json::array();
        for (const auto& v : doc.explodedViews()) {
            json steps = json::array();
            for (const auto& step : v.steps) {
                json moved = json::array();
                for (const auto& c : step.components) moved.push_back(c.toString());
                steps.push_back({{"id", step.id.toString()},
                                 {"components", moved},
                                 {"direction", vec3(step.direction)},
                                 {"distance", step.distance}});
            }
            views.push_back({{"id", v.id.toString()}, {"name", v.name}, {"steps", steps}});
        }
        entries.emplace_back("explodes.json", dump(json{{"exploded_views", views}}));
        files.push_back("explodes.json");
    }
    if (!doc.parameters().empty()) {
        entries.emplace_back("parameters.json", dump(parametersJson(doc)));
        files.push_back("parameters.json");
    }
    for (const auto* part : doc.parts()) {
        const std::string where = "parts/" + part->id().toString() + "/";
        Entries inside;
        partEntries(*part, inside);
        for (auto& [name, text] : inside) entries.emplace_back(where + name, std::move(text));
        files.push_back(where + "manifest.json");  // in the order of the assembly's parts
        if (const auto* link = doc.partLink(part->id())) {
            // A linked part: where its file is, as well as its copy as last used.
            entries.emplace_back(where + "link.json", dump(linkJson(part->id(), *link, folder)));
            files.push_back(where + "link.json");
        }
    }
    if (!doc.drawings().empty()) {
        entries.emplace_back("drawings.json", dump(drawingsJson(doc.drawings())));
        files.push_back("drawings.json");
    }
    const json manifest{
        {"format", "sketchbillet"},      {"schema", schemaOf(doc)},
        {"app", std::string(version())}, {"units", {{"length", "mm"}, {"angle", "rad"}}},
        {"document", documentJson(doc)}, {"files", files},
    };
    entries.emplace_front("manifest.json", dump(manifest));
}

}  // namespace

Diagnostics writeBytes(const Document& doc, Bytes& out, const std::filesystem::path& folder) {
    // Build every entry's text first.
    Entries entries;
    if (doc.kind() == model::DocKind::Assembly) {
        assemblyEntries(doc, entries, folder);
    } else {
        partEntries(doc, entries);
    }
    return zip::pack(entries, out,
                     problem("file.cant_write", "SketchBillet couldn't put the design into a file."));
}

Diagnostics saveFile(Document& doc, const std::filesystem::path& path) {
    auto issues = writeFile(doc, path);
    if (issues.empty()) doc.markSaved();
    return issues;
}

Diagnostics writeFile(const Document& doc, const std::filesystem::path& path) {
    const std::string name = path.filename().string();
    auto cantWrite = [&](std::string detail) {
        return Diagnostics{problem("file.cant_write",
                                   "SketchBillet couldn't save " + name +
                                       ". Check that the folder exists, that you're allowed to save there, "
                                       "and that the disk isn't full.",
                                   std::move(detail))};
    };

    Bytes bytes;
    std::error_code ec;
    const auto full = std::filesystem::absolute(path, ec);
    if (auto issues = writeBytes(doc, bytes, ec ? std::filesystem::path() : full.parent_path());
        !issues.empty())
        return issues;

    // Written next to the target, then moved into place, so a failed save never
    // leaves a half-written design behind.
    return zip::writeAtomically(bytes, path, cantWrite("").front());
}

// ---------------------------------------------------------------------------
// Reading
// ---------------------------------------------------------------------------

namespace {

// Reads a design whose files start with `prefix` in the zip: "" for the file's
// own design, "parts/<id>/" for one of an assembly's parts.
OpenResult readDesign(zip_t* za, const std::string& prefix, std::string_view displayName,
                      const std::filesystem::path& folder) {
    OpenResult result;
    auto fail = [&](Diagnostic d) {
        result.issues.push_back(std::move(d));
        return std::move(result);
    };

    std::string why;
    auto readJson = [&](const std::string& entry) -> std::optional<json> {
        auto text = readEntry(za, prefix + entry, why);
        if (!text) return std::nullopt;
        json j = json::parse(*text, nullptr, false);
        if (j.is_discarded()) {
            why = entry + " is not valid JSON";
            return std::nullopt;
        }
        return std::optional<json>(std::in_place,
                                   std::move(j));  // not "return j": ambiguous with nlohmann 3.12
    };

    // Manifest: is this a SketchBillet file, and can this version read it?
    const auto manifest = readJson("manifest.json");
    if (!manifest) {
        if (!prefix.empty())
            return fail(damaged(displayName, "the part in " + prefix + " is missing: " + why));
        return fail(why.rfind("missing", 0) == 0 ? notSketchBillet(displayName, why)
                                                 : damaged(displayName, why));
    }
    const std::string format = manifest->is_object() ? manifest->value("format", "") : std::string();
    if (format != "sketchbillet") {
        return fail(notSketchBillet(displayName, "manifest format is not \"sketchbillet\""));
    }
    const auto schema = manifest->value("schema", -1);
    if (schema > kFileSchemaVersion) {
        return fail(
            problem("file.too_new",
                    std::string(displayName) +
                        " was saved by a newer version of SketchBillet. Update SketchBillet to open it.",
                    "file schema " + std::to_string(schema) + ", this SketchBillet reads up to schema " +
                        std::to_string(kFileSchemaVersion)));
    }
    if (schema < 1) return fail(damaged(displayName, "bad schema number"));

    // Its drawings, last: they only look at the model. (A design without drawings
    // has no drawings.json.)
    auto readDrawings = [&](Document& into) -> std::optional<Diagnostic> {
        const auto j = readJson("drawings.json");
        if (!j) {
            if (why.rfind("missing", 0) != 0) return damaged(displayName, why);
            return std::nullopt;
        }
        auto drawings = drawingsFromJson(*j, why);
        if (!drawings) return damaged(displayName, why);
        if (auto issues =
                into.execute(std::make_unique<model::SetDrawingsCommand>(std::move(*drawings), "Open"));
            !issues.empty())
            return damaged(displayName, "drawings: " + issues.front().message);
        return std::nullopt;
    };

    const json docInfo = manifest->value("document", json::object());
    const auto docId = DocId::parse(docInfo.value("id", ""));
    if (!docId) return fail(damaged(displayName, "manifest has no document id"));
    const auto kind =
        docInfo.value("kind", "part") == "assembly" ? model::DocKind::Assembly : model::DocKind::Part;
    auto doc = std::make_unique<Document>(*docId, kind, docInfo.value("name", std::string(displayName)));
    if (docInfo.contains("lengthUnit")) {
        // A unit this SketchBillet doesn't know (from a newer SketchBillet) shows lengths in mm:
        // it changes nothing's size, so the design still opens.
        const auto& u = docInfo["lengthUnit"];
        if (const auto unit = u.is_string() ? parseLengthUnit(u.get<std::string>()) : std::nullopt) {
            doc->execute(std::make_unique<model::SetUnitsCommand>(*unit));
        }
    }

    // Parameters, before the steps that use them, as they were saved: one with a
    // problem stays, so the student can see it and fix it.
    // (A design without parameters has no parameters.json.)
    if (const auto parameters = readJson("parameters.json"); parameters) {
        const json list = parameters->value("parameters", json());
        if (!list.is_array()) return fail(damaged(displayName, "parameters.json has no parameter list"));
        std::vector<model::Parameter> read;
        for (const auto& pj : list) {
            const auto id = pj.is_object() ? ParamId::parse(pj.value("id", "")) : std::nullopt;
            if (!id || !pj.contains("name") || !pj["name"].is_string() || !pj.contains("expression") ||
                !pj["expression"].is_string()) {
                return fail(damaged(displayName,
                                    "a parameter in parameters.json is missing its id, name or expression"));
            }
            model::Parameter p{*id, pj["name"].get<std::string>(), pj["expression"].get<std::string>(), {}};
            if (pj.contains("note") && pj["note"].is_string()) p.note = pj["note"].get<std::string>();
            read.push_back(std::move(p));
        }
        if (auto issues = doc->execute(std::make_unique<model::ReplaceParametersCommand>(std::move(read)));
            !issues.empty()) {
            return fail(damaged(displayName, "parameters: " + issues.front().message));
        }
    } else if (why.rfind("missing", 0) != 0) {
        return fail(damaged(displayName, why));  // there, but not readable
    }

    // An assembly: its parts, then its components. (Parts inside an assembly are
    // parts: an assembly in one is damage.)
    if (kind == model::DocKind::Assembly) {
        if (!prefix.empty()) return fail(damaged(displayName, "a part in it is an assembly"));
        if (schema < 2) return fail(damaged(displayName, "an assembly needs schema 2"));
        // The parts, in the order the manifest lists them.
        const json files = manifest->value("files", json::array());
        for (const auto& f : files.is_array() ? files : json::array()) {
            const std::string file = f.is_string() ? f.get<std::string>() : std::string();
            constexpr std::string_view start = "parts/", end = "/manifest.json";
            if (file.size() <= start.size() + end.size() || file.rfind(start, 0) != 0 ||
                file.compare(file.size() - end.size(), end.size(), end) != 0)
                continue;
            const std::string where = file.substr(0, file.size() - end.size() + 1);  // "parts/<id>/"
            auto part = readDesign(za, where, displayName, {});
            if (!part.ok()) return part;  // what's wrong with the part
            const auto name = part.document->name();
            // A linked part: where its file is. Its path is relative to the assembly.
            std::optional<model::PartLink> link;
            if (const auto lj = readJson(where + "link.json")) {
                const auto linked = DocId::parse(lj->is_object() ? lj->value("documentId", "") : "");
                if (!lj->is_object() || !lj->value("path", json()).is_string() || !linked) {
                    return fail(damaged(displayName, where + "link.json is missing its path or documentId"));
                }
                if (*linked != part.document->id()) {
                    return fail(damaged(displayName, where + "link.json is for another design"));
                }
                auto path = fromUtf8((*lj)["path"].get<std::string>());
                if (!folder.empty() && path.is_relative()) path = (folder / path).lexically_normal();
                link = model::PartLink{toUtf8(path), lj->value("sha256", ""), lj->value("updated", ""), true};
                // Not found: the copy is used, and the part is marked. (openFile() then
                // updates parts whose files changed.)
                if (!folder.empty()) link->found = findLinkedFile(*link, *linked, folder).has_value();
            } else if (why.rfind("missing", 0) != 0) {
                return fail(damaged(displayName, why));
            }
            if (auto issues = doc->execute(
                    std::make_unique<model::AddPartCommand>(std::move(part.document), std::move(link)));
                !issues.empty()) {
                return fail(damaged(displayName, "part " + name + ": " + issues.front().code));
            }
        }
        const auto components = readJson("components.json");
        if (!components) return fail(damaged(displayName, why));
        const json list = components->value("components", json());
        if (!list.is_array()) return fail(damaged(displayName, "components.json has no component list"));
        for (const auto& cj : list) {
            const auto id = cj.is_object() ? model::ComponentId::parse(cj.value("id", "")) : std::nullopt;
            const auto part = cj.is_object() ? DocId::parse(cj.value("part", "")) : std::nullopt;
            const json place = cj.is_object() ? cj.value("placement", json()) : json();
            const auto origin = place.is_object() ? readVec3(place.value("origin", json())) : std::nullopt;
            const auto xAxis = place.is_object() ? readVec3(place.value("xAxis", json())) : std::nullopt;
            const auto zAxis = place.is_object() ? readVec3(place.value("zAxis", json())) : std::nullopt;
            if (!id || !part || !cj.contains("name") || !cj["name"].is_string() || !origin || !xAxis ||
                !zAxis) {
                return fail(
                    damaged(displayName,
                            "a component in components.json is missing its id, name, part or placement"));
            }
            model::Component c{*id,
                               cj["name"].get<std::string>(),
                               *part,
                               {*origin, *xAxis, *zAxis},
                               cj.value("grounded", false)};
            const auto name = c.name;
            if (auto issues = doc->execute(std::make_unique<model::AddComponentCommand>(std::move(c)));
                !issues.empty()) {
                return fail(damaged(displayName, "component " + name + ": " + issues.front().code));
            }
        }
        // Its joints, after the components they join. (An assembly without joints
        // has no joints.json.)
        if (const auto joints = readJson("joints.json"); joints) {
            const json jlist = joints->value("joints", json());
            if (!jlist.is_array()) return fail(damaged(displayName, "joints.json has no joint list"));
            for (const auto& jj : jlist) {
                auto joint = jointFromJson(jj);
                if (!joint) {
                    return fail(damaged(displayName,
                                        "a joint in joints.json is missing its id, name, kind or sides"));
                }
                const auto name = joint->name;
                if (auto issues = doc->execute(std::make_unique<model::AddJointCommand>(std::move(*joint)));
                    !issues.empty()) {
                    return fail(damaged(displayName, "joint " + name + ": " + issues.front().code));
                }
            }
        } else if (why.rfind("missing", 0) != 0) {
            return fail(damaged(displayName, why));
        }
        // Its press fits, after the components. (An assembly without any has no
        // pressfits.json.)
        if (const auto fits = readJson("pressfits.json"); fits) {
            const json flist = fits->value("press_fits", json());
            if (!flist.is_array()) return fail(damaged(displayName, "pressfits.json has no press fit list"));
            for (const auto& fj : flist) {
                const auto id = fj.is_object() ? PressFitId::parse(fj.value("id", "")) : std::nullopt;
                const auto a = fj.is_object() ? model::ComponentId::parse(fj.value("a", "")) : std::nullopt;
                const auto b = fj.is_object() ? model::ComponentId::parse(fj.value("b", "")) : std::nullopt;
                if (!id || !a || !b)
                    return fail(damaged(displayName,
                                        "a press fit in pressfits.json is missing its id or components"));
                if (auto issues = doc->execute(
                        std::make_unique<model::AddPressFitCommand>(model::PressFit{*id, *a, *b}));
                    !issues.empty()) {
                    return fail(damaged(displayName, "press fit: " + issues.front().code));
                }
            }
        } else if (why.rfind("missing", 0) != 0) {
            return fail(damaged(displayName, why));
        }
        // Its exploded views. (An assembly without any has no explodes.json.)
        if (const auto views = readJson("explodes.json"); views) {
            const json vlist = views->value("exploded_views", json());
            if (!vlist.is_array())
                return fail(damaged(displayName, "explodes.json has no exploded view list"));
            for (const auto& vj : vlist) {
                model::ExplodedView view;
                const auto id = vj.is_object() ? ExplodedViewId::parse(vj.value("id", "")) : std::nullopt;
                const json steps = vj.is_object() ? vj.value("steps", json()) : json();
                if (!id || !vj.value("name", json()).is_string() || !steps.is_array())
                    return fail(damaged(
                        displayName, "an exploded view in explodes.json is missing its id, name or steps"));
                view.id = *id;
                view.name = vj.value("name", "");
                for (const auto& sj : steps) {
                    model::ExplodeStep step;
                    const auto stepId =
                        sj.is_object() ? ExplodeStepId::parse(sj.value("id", "")) : std::nullopt;
                    const auto direction =
                        sj.is_object() ? readVec3(sj.value("direction", json())) : std::nullopt;
                    const json moved = sj.is_object() ? sj.value("components", json()) : json();
                    if (!stepId || !direction || !sj.value("distance", json()).is_number() ||
                        !moved.is_array())
                        return fail(
                            damaged(displayName, "a step of " + view.name +
                                                     " in explodes.json is missing its id, direction, "
                                                     "distance or components"));
                    step.id = *stepId;
                    step.direction = *direction;
                    step.distance = sj.value("distance", 0.0);
                    for (const auto& cj : moved) {
                        const auto c =
                            cj.is_string() ? model::ComponentId::parse(cj.get<std::string>()) : std::nullopt;
                        if (!c)
                            return fail(
                                damaged(displayName, "a step of " + view.name + " has a bad component id"));
                        step.components.push_back(*c);
                    }
                    view.steps.push_back(std::move(step));
                }
                if (auto issues =
                        doc->execute(std::make_unique<model::AddExplodedViewCommand>(std::move(view)));
                    !issues.empty()) {
                    return fail(damaged(displayName, "exploded view: " + issues.front().code));
                }
            }
        } else if (why.rfind("missing", 0) != 0) {
            return fail(damaged(displayName, why));
        }
        if (auto d = readDrawings(*doc)) return fail(std::move(*d));
        doc->clearHistory();
        doc->markSaved();
        result.document = std::move(doc);
        return result;
    }

    // The design's own materials, before the steps that use them.
    // (A design without materials of its own has no materials.json.)
    if (const auto materials = readJson("materials.json"); materials) {
        const json list = materials->value("materials", json());
        if (!list.is_array()) return fail(damaged(displayName, "materials.json has no material list"));
        for (const auto& mj : list) {
            auto m = materialFromJson(mj);
            if (!m)
                return fail(damaged(displayName,
                                    "a material in materials.json is missing its id, name, "
                                    "density or color"));
            const auto name = m->name;
            if (auto issues = doc->execute(std::make_unique<model::DefineMaterialCommand>(std::move(*m)));
                !issues.empty()) {
                return fail(damaged(displayName, "material " + name + ": " + issues.front().code));
            }
        }
    } else if (why.rfind("missing", 0) != 0) {
        return fail(damaged(displayName, why));  // there, but not readable
    }

    // Timeline: the features in order.
    const auto timeline = readJson("timeline.json");
    if (!timeline) return fail(damaged(displayName, why));
    const json order = timeline->value("features", json());
    if (!order.is_array()) return fail(damaged(displayName, "timeline has no feature list"));

    for (const auto& entry : order) {
        const auto id = entry.is_object() ? FeatureId::parse(entry.value("id", "")) : std::nullopt;
        if (!id) return fail(damaged(displayName, "timeline entry without a valid id"));
        const auto fj = readJson(featurePath(*id));
        if (!fj) return fail(damaged(displayName, why));

        std::string unknownType;
        auto feature = featureFromJson(*fj, *id, why, unknownType);
        if (!feature) {
            if (!unknownType.empty()) {
                return fail(problem("file.unknown_step",
                                    std::string(displayName) + " has a step, " + fj->value("name", "?") +
                                        ", of a kind this version of SketchBillet doesn't know (" +
                                        unknownType + "). It may need a newer SketchBillet or a plugin.",
                                    why));
            }
            return fail(damaged(displayName, why));
        }
        if (feature->type() == FeatureType::Import) {
            // Its file, saved next to it.
            auto& im = static_cast<model::ImportFeature&>(*feature);
            const json where = fj->value("params", json::object()).value("data", json());
            const auto text =
                where.is_string() ? readEntry(za, prefix + where.get<std::string>(), why) : std::nullopt;
            if (!text) return fail(damaged(displayName, "step " + im.name() + ": " + why));
            im.setContent(im.format(), std::make_shared<const std::string>(*text), im.source());
        }
        feature->setSuppressed(entry.value("suppressed", false));
        if (fj->contains("material") && (*fj)["material"].is_string()) {
            // A key this SketchBillet doesn't know (a material from a newer SketchBillet) is kept,
            // and the body counts as the default material until it's changed.
            feature->setMaterial((*fj)["material"].get<std::string>());
        }
        // A color that can't be read is left out: the body gets its material's color.
        if (fj->contains("color") && (*fj)["color"].is_string())
            feature->setColor(model::parseColor((*fj)["color"].get<std::string>()));
        // Anything but true (a damaged value) leaves it a body.
        if (const auto r = fj->find("reference"); r != fj->end() && r->is_boolean())
            feature->setReference(r->get<bool>());

        // Add through the normal command, so the same checks run as when a
        // student builds the design (unique names, inputs come first).
        const auto name = feature->name();
        auto issues = doc->execute(std::make_unique<model::AddFeatureCommand>(std::move(feature)));
        if (!issues.empty()) {
            return fail(damaged(displayName, "step " + name + ": " + issues.front().code));
        }
    }

    // The rollback marker, after the steps, through the same command a student uses.
    // (A design that isn't rolled back has none.)
    if (timeline->contains("rollback")) {
        const json& marker = (*timeline)["rollback"];
        const std::string text = marker.is_string() ? marker.get<std::string>() : std::string();
        std::optional<std::size_t> index;
        if (text == "start") {
            index = 0;
        } else if (const auto id = FeatureId::parse(text); id && doc->indexOf(*id)) {
            index = *doc->indexOf(*id) + 1;
        }
        if (!index) return fail(damaged(displayName, "the rollback marker is after a step that isn't there"));
        if (*index < doc->featureCount()) doc->execute(std::make_unique<model::RollbackCommand>(*index));
    }

    // Folders, after the steps they hold, through the same command a student uses.
    // (A design without folders has no folders.json.)
    if (const auto folders = readJson("folders.json"); folders) {
        const json list = folders->value("folders", json());
        if (!list.is_array()) return fail(damaged(displayName, "folders.json has no folder list"));
        for (const auto& fj : list) {
            const auto id = fj.is_object() ? FolderId::parse(fj.value("id", "")) : std::nullopt;
            const json steps = fj.is_object() ? fj.value("steps", json()) : json();
            if (!id || !fj.contains("name") || !fj["name"].is_string() || !steps.is_array()) {
                return fail(
                    damaged(displayName, "a folder in folders.json is missing its id, name or steps"));
            }
            std::vector<FeatureId> ids;
            for (const auto& s : steps) {
                const auto step = s.is_string() ? FeatureId::parse(s.get<std::string>()) : std::nullopt;
                if (!step) return fail(damaged(displayName, "a folder lists a step without a valid id"));
                ids.push_back(*step);
            }
            const std::string name = fj["name"].get<std::string>();
            if (auto issues =
                    doc->execute(std::make_unique<model::AddFolderCommand>(std::move(ids), name, *id));
                !issues.empty()) {
                return fail(damaged(displayName, "folder " + name + ": " + issues.front().code));
            }
        }
    } else if (why.rfind("missing", 0) != 0) {
        return fail(damaged(displayName, why));  // there, but not readable
    }

    if (auto d = readDrawings(*doc)) return fail(std::move(*d));
    doc->clearHistory();  // opening a file is not an undoable step
    doc->markSaved();
    result.document = std::move(doc);
    return result;
}

}  // namespace

OpenResult readBytes(const Bytes& data, std::string_view displayName, const std::filesystem::path& folder) {
    OpenResult result;
    auto fail = [&](Diagnostic d) {
        result.issues.push_back(std::move(d));
        return std::move(result);
    };

    zip_error_t err;
    zip_error_init(&err);
    zip_source_t* raw = zip_source_buffer_create(data.data(), data.size(), 0, &err);
    if (!raw) return fail(notSketchBillet(displayName, zipErrorText(&err)));
    ZipPtr za(zip_open_from_source(raw, ZIP_RDONLY, &err));
    if (!za) {
        zip_source_free(raw);
        return fail(notSketchBillet(displayName, zipErrorText(&err)));
    }

    return readDesign(za.get(), "", displayName, folder);
}

std::optional<DocId> readDesignId(const Bytes& data) {
    zip_error_t err;
    zip_error_init(&err);
    zip_source_t* raw = zip_source_buffer_create(data.data(), data.size(), 0, &err);
    if (!raw) {
        zip_error_fini(&err);
        return std::nullopt;
    }
    ZipPtr za(zip_open_from_source(raw, ZIP_RDONLY, &err));
    if (!za) {
        zip_source_free(raw);
        zip_error_fini(&err);
        return std::nullopt;
    }
    std::string why;
    const auto text = readEntry(za.get(), "manifest.json", why);
    if (!text) return std::nullopt;
    const json manifest = json::parse(*text, nullptr, false);
    if (!manifest.is_object() || manifest.value("format", "") != "sketchbillet") return std::nullopt;
    const json document = manifest.value("document", json::object());
    return document.is_object() ? DocId::parse(document.value("id", "")) : std::nullopt;
}

bool readFileBytes(const std::filesystem::path& path, Bytes& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return !f.bad();
}

OpenResult openFile(const std::filesystem::path& path) {
    const std::string name = path.filename().string();
    Bytes data;
    if (!readFileBytes(path, data)) {
        OpenResult r;
        r.issues.push_back(
            problem("file.cant_read",
                    "SketchBillet couldn't open " + name +
                        ". Check that the file is still there and that you're allowed to open it.",
                    path.string()));
        return r;
    }
    std::error_code ec;
    const auto full = std::filesystem::absolute(path, ec);
    const auto folder = ec ? std::filesystem::path() : full.parent_path();
    auto result = readBytes(data, name, folder);
    if (!result.ok() || result.document->kind() != model::DocKind::Assembly) return result;
    // Its linked parts, brought up to date with their files: one undo step.
    auto updates = updateLinkedParts(*result.document, folder);
    result.notes = std::move(updates.notes);
    if (updates.command) {
        for (auto& d : result.document->execute(std::move(updates.command))) {
            d.severity = Severity::Warning;
            result.notes.push_back(std::move(d));
        }
    }
    return result;
}

// ---------------------------------------------------------------------------
// Steps as text (the clipboard)
// ---------------------------------------------------------------------------

namespace {
constexpr const char* kStepsFormat = "sketchbillet-steps";
}  // namespace

std::string stepsToText(const Document& doc, const std::vector<FeatureId>& ids) {
    // copySteps() finds every step they use, in design order; it gives them new
    // ids, which is harmless here (stepsFromText() gives new ones again).
    const auto steps = model::copySteps(doc, ids);
    if (steps.empty()) return {};
    json list = json::array();
    std::vector<std::string> used;
    for (const auto& f : steps) {
        json j = featureToJson(*f);
        if (f->suppressed()) j["suppressed"] = true;
        if (f->type() == FeatureType::Import) {
            // The clipboard is one piece of text: the imported file goes in it.
            const auto& im = static_cast<const model::ImportFeature&>(*f);
            j["params"].erase("data");
            if (im.format() == model::ImportFormat::Step)
                j["params"]["content"] = im.content();  // text
            else
                j["params"]["content_base64"] = toBase64(im.content());  // STL and 3MF files can be binary
        }
        list.push_back(j);
        if (!f->material().empty()) used.push_back(f->material());
    }
    json materials = json::array();
    for (const auto& m : doc.customMaterials()) {
        if (std::find(used.begin(), used.end(), m.key) != used.end()) materials.push_back(materialToJson(m));
    }
    return dump(json{{"format", kStepsFormat}, {"version", 1}, {"steps", list}, {"materials", materials}});
}

bool looksLikeSteps(std::string_view text) {
    return text.find(std::string("\"") + kStepsFormat + "\"") != std::string_view::npos &&
           text.find_first_not_of(" \t\r\n") != std::string_view::npos &&
           text[text.find_first_not_of(" \t\r\n")] == '{';
}

StepsResult stepsFromText(std::string_view text) {
    StepsResult result;
    auto fail = [&](std::string code, std::string message, std::string detail = {}) {
        result.steps.clear();
        result.materials.clear();
        result.issues.push_back(problem(std::move(code), std::move(message), std::move(detail)));
        return std::move(result);
    };
    const json j = json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object() || j.value("format", "") != kStepsFormat) {
        return fail("paste.not_steps",
                    "What's on the clipboard isn't steps copied from SketchBillet. Copy steps in "
                    "the feature tree first (Steps > Copy steps, or Ctrl+C), then paste.");
    }
    if (j.value("version", 0) > 1) {
        return fail("paste.too_new",
                    "These steps were copied from a newer SketchBillet. Update SketchBillet to paste them.");
    }
    const json steps = j.value("steps", json());
    if (!steps.is_array() || steps.empty()) return fail("paste.not_steps", "There are no steps to paste.");

    for (const auto& mj : j.value("materials", json::array())) {
        if (auto m = materialFromJson(mj)) result.materials.push_back(*m);
    }
    std::vector<std::unique_ptr<Feature>> read;
    std::vector<FeatureId> seen;
    for (const auto& fj : steps) {
        const auto id = fj.is_object() && fj.contains("id") && fj["id"].is_string()
                            ? FeatureId::parse(fj["id"].get<std::string>())
                            : std::nullopt;
        if (!id)
            return fail("paste.damaged", "The copied steps are damaged. Copy them again.",
                        "a step has no id");
        std::string why, unknownType;
        auto f = featureFromJson(fj, *id, why, unknownType);
        if (!f) {
            if (!unknownType.empty()) {
                return fail("paste.unknown_step",
                            "One of the copied steps is a kind this SketchBillet doesn't know (" +
                                unknownType + "). It may need a newer SketchBillet or a plugin.",
                            why);
            }
            return fail("paste.damaged", "The copied steps are damaged. Copy them again.", why);
        }
        // Every input must be an earlier copied step: pasting never reaches into the design.
        for (const auto& dep : f->dependencies()) {
            if (std::find(seen.begin(), seen.end(), dep) == seen.end()) {
                return fail("paste.damaged", "The copied steps are damaged. Copy them again.",
                            "step " + f->name() + " uses a step that wasn't copied");
            }
        }
        f->setSuppressed(fj.value("suppressed", false));
        if (fj.contains("material") && fj["material"].is_string())
            f->setMaterial(fj["material"].get<std::string>());
        if (fj.contains("color") && fj["color"].is_string())
            f->setColor(model::parseColor(fj["color"].get<std::string>()));
        if (const auto r = fj.find("reference"); r != fj.end() && r->is_boolean())
            f->setReference(r->get<bool>());
        seen.push_back(*id);
        read.push_back(std::move(f));
    }
    result.steps = model::freshIds(std::move(read));
    return result;
}

}  // namespace sb::io
