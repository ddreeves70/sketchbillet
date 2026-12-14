// Threads on drawings, drawn the usual way (ISO 6410): the body drawn without
// its thread, a thin line along an outside thread's root where it's seen
// side-on, a thin three-quarter circle where it's seen end-on, and a label like
// M6x1, once. The places are worked out by hand from the thread's sizes.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <string>
#include <string_view>

#include "sb/kernel_occt/OcctKernel.h"
#include "sb/model/AssemblyCommands.h"
#include "sb/model/CommandRegistry.h"
#include "sb/model/Commands.h"
#include "sb/model/Document.h"
#include "sb/model/DrawingLayout.h"
#include "sb/model/Naming.h"

using namespace sb;
using namespace sb::model;
using Catch::Approx;

namespace {

constexpr double kPi = std::numbers::pi;
// An M6 outside thread's root with the 0.2 mm fit: 2.8 mm less 5H/8 (H = sqrt 3 / 2).
const double kM6Root = 2.8 - 5 * std::sqrt(3.0) / 16;

void run(Document& doc, std::string_view name, const Args& args) {
    auto made = CommandRegistry::builtin().create(name, args, doc);
    REQUIRE(made.ok());
    REQUIRE(doc.execute(std::move(made.command)).empty());
}

// The round face of a step's body `radius` mm out.
GeometryRef round(Document& doc, kernel::IKernel& k, const FeatureId& id, double radius) {
    const auto report = doc.regenerate(k);
    const auto& names = *report.result(id)->names;
    for (std::size_t i = 0; i < names.elements.faces.size(); ++i) {
        const auto& f = names.elements.faces[i];
        if (f.geom == kernel::GeomKind::Cylinder && std::abs(f.radius - radius) < 1e-9)
            return referTo(names, kernel::TopoKind::Face, static_cast<int>(i));
    }
    FAIL("no round face " << radius << " mm out");
    return {};
}

// A rod `r` mm in radius, 20 mm tall, standing on the ground, threaded.
std::unique_ptr<Document> rod(kernel::IKernel& k, double r, Args thread, const std::string& name = "Rod") {
    auto doc = std::make_unique<Document>(DocKind::Part, name);
    run(*doc, "feature.add_cylinder", {{"radius", r}, {"height", 20.0}, {"name", std::string("Rod")}});
    const auto id = doc->featureAt(0).id();
    thread["body"] = id;
    thread["face"] = std::vector<GeometryRef>{round(*doc, k, id, r)};
    run(*doc, "feature.add_thread", thread);
    return doc;
}

const DrawnView& view(const DrawnSheet& s, std::string_view name) {
    for (const auto& v : s.views)
        if (v.name == name) return v;
    FAIL("no view " << name);
    return s.views.front();
}

DrawnSheet draw(Document& doc, kernel::IKernel& k) {
    const auto report = doc.regenerate(k);
    return drawSheet(doc, report, k, doc.drawings().sheets.at(0));
}

int count(const DrawnSheet& s, std::string_view text) {
    return static_cast<int>(
        std::count_if(s.texts.begin(), s.texts.end(), [&](const SheetText& t) { return t.text == text; }));
}

}  // namespace

TEST_CASE("An outside thread is drawn as lines at its root, not as its helix", "[model][drawing][thread]") {
    auto k = kernel::makeOcctKernel();
    auto doc = rod(*k, 3, {{"size", std::string("M6")}});
    run(*doc, "drawing.add_sheet",
        {{"projection", std::string("third")}, {"paper", std::string("a4")}, {"scale", std::string("2:1")}});
    const auto s = draw(*doc, *k);
    const double scale = 2;

    // Seen side-on: the rod's plain outline (two sides, top and bottom), and a thin
    // line each side of its axis at the root, all along it.
    const auto& front = view(s, "Front");
    CHECK(front.visible.size() == 4);
    REQUIRE(front.threads.size() == 2);
    for (const auto& l : front.threads) {
        CHECK(l.pen == Pen::Thin);
        const auto& line = std::get<kernel::Line2>(l.curve);
        CHECK(line.start.x == Approx(line.end.x));
        CHECK(std::abs(line.start.x - front.origin.x) == Approx(scale * kM6Root));
        CHECK(std::abs(line.end.y - line.start.y) == Approx(scale * 20));
    }
    // Seen end-on: three quarters of a circle at the root, round the axis.
    const auto& top = view(s, "Top");
    REQUIRE(top.threads.size() == 1);
    const auto& arc = std::get<kernel::Arc2>(top.threads.front().curve);
    CHECK(arc.radius == Approx(scale * kM6Root));
    CHECK(arc.center.x == Approx(top.origin.x));
    CHECK(arc.center.y == Approx(top.origin.y));
    CHECK(arc.endAngle - arc.startAngle == Approx(1.5 * kPi));
    // Its label, once on the sheet.
    CHECK(count(s, "M6x1") == 1);
}

TEST_CASE("An inside thread is drawn end-on at its outside", "[model][drawing][thread]") {
    auto k = kernel::makeOcctKernel();
    auto doc = std::make_unique<Document>(DocKind::Part, "Nut");
    run(*doc, "feature.add_box", {{"corner", kernel::Vec3{-5, -5, 0}}, {"size", kernel::Vec3{10, 10, 5}}});
    const auto block = doc->featureAt(0).id();
    run(*doc, "feature.add_cylinder", {{"base", kernel::Vec3{0, 0, -1}}, {"radius", 2.5}, {"height", 7.0}});
    const auto hole = doc->featureAt(1).id();
    run(*doc, "feature.add_boolean", {{"operation", std::string("cut")}, {"a", block}, {"b", hole}});
    const auto nut = doc->featureAt(2).id();
    run(*doc, "feature.add_thread",
        {{"body", nut},
         {"face", std::vector<GeometryRef>{round(*doc, *k, nut, 2.5)}},
         {"size", std::string("M6")}});
    run(*doc, "drawing.add_sheet",
        {{"projection", std::string("third")}, {"paper", std::string("a4")}, {"scale", std::string("2:1")}});
    const auto s = draw(*doc, *k);
    // From the top: the 5 mm hole, and the thread's outside, 3 mm + the 0.2 mm fit.
    const auto& top = view(s, "Top");
    REQUIRE(top.threads.size() == 1);
    CHECK(std::get<kernel::Arc2>(top.threads.front().curve).radius == Approx(2 * 3.2));
    // From the front the thread is inside the nut: no thread lines.
    CHECK(view(s, "Front").threads.empty());
    CHECK(count(s, "M6x1") == 1);
}

TEST_CASE("A thread's label says its size, shape and hand", "[model][drawing][thread]") {
    auto k = kernel::makeOcctKernel();
    auto doc = rod(*k, 5,
                   {{"diameter", 10.0},
                    {"pitch", 2.0},
                    {"profile", std::string("square")},
                    {"hand", std::string("left")}});
    run(*doc, "drawing.add_sheet", {{"projection", std::string("third")}, {"paper", std::string("a4")}});
    const auto s = draw(*doc, *k);
    CHECK(count(s, "10x2 square LH") == 1);
    // Square: half the pitch deep, from 4.8 mm (with the fit).
    const auto& top = view(s, "Top");
    REQUIRE(top.threads.size() == 1);
    CHECK(std::get<kernel::Arc2>(top.threads.front().curve).radius == Approx(top.scale.factor() * 3.8));
}

TEST_CASE("A threaded part in an assembly is drawn where it's placed", "[model][drawing][thread]") {
    auto k = kernel::makeOcctKernel();
    Document doc{DocKind::Part, "Stand"};
    REQUIRE(doc.execute(std::make_unique<MakeAssemblyCommand>()).empty());
    REQUIRE(
        doc.execute(std::make_unique<InsertPartCommand>(rod(*k, 3, {{"size", std::string("M6")}}, "Stud"), 1))
            .empty());
    run(doc, "component.place", {{"component", std::string("Stud 1")}, {"origin", kernel::Vec3{10, 5, 0}}});
    run(doc, "drawing.add_sheet",
        {{"projection", std::string("third")}, {"paper", std::string("a4")}, {"scale", std::string("2:1")}});
    const auto s = draw(doc, *k);
    // From the top, its root circle is round the stud's axis, 10 mm along x and 5 along y.
    const auto& top = view(s, "Top");
    REQUIRE(top.threads.size() == 1);
    const auto& arc = std::get<kernel::Arc2>(top.threads.front().curve);
    CHECK(arc.center.x == Approx(top.origin.x + 2 * 10));
    CHECK(arc.center.y == Approx(top.origin.y + 2 * 5));
    CHECK(arc.radius == Approx(2 * kM6Root));
    CHECK(count(s, "M6x1") == 1);
}
