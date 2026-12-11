// The Rib step: a thin wall from a sketch's line, grown until it meets a body.
// Volumes worked out by hand (a triangle's area times the thickness), the faces'
// names (and that they last when the thickness changes), which body by default,
// what it says when it can't, and saving.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>

#include "sb/io/SketchBilletFile.h"
#include "sb/kernel_occt/OcctKernel.h"
#include "sb/model/CommandRegistry.h"
#include "sb/model/Document.h"
#include "sb/model/Naming.h"
#include "sb/model/Rib.h"
#include "sb/sketch_planegcs/PlaneGcsSolver.h"

using namespace sb;
using namespace sb::model;
using Catch::Approx;

namespace {

struct Design {
    Document doc;
    std::unique_ptr<kernel::IKernel> kernel = kernel::makeOcctKernel();
    std::unique_ptr<sketch::ISketchSolver> solver = sketch::makePlaneGcsSolver();

    Diagnostics tryRun(std::string_view name, Args args) {
        auto made = CommandRegistry::builtin().create(name, args, doc);
        if (!made.ok()) return made.issues;
        return doc.execute(std::move(made.command));
    }
    void run(std::string_view name, Args args) {
        const auto issues = tryRun(name, std::move(args));
        INFO(name << ": " << (issues.empty() ? std::string() : issues.front().message));
        REQUIRE(issues.empty());
    }
    FeatureId last() const { return doc.featureAt(doc.featureCount() - 1).id(); }
    RebuildReport rebuild() { return doc.regenerate(*kernel, solver.get()); }
    double volume(const RebuildReport& r, const FeatureId& id) {
        return kernel->massProps(*r.shapeOf(id)).volume;
    }

    // An L bracket 20 mm deep: a base 40 x 5 mm and an upright 5 mm thick, 40 mm
    // tall (7500 mm^3); then a sketch through its middle, facing the front.
    FeatureId bracket() {
        run("feature.add_box", {{"size", kernel::Vec3{40, 20, 5}}, {"name", std::string("Base")}});
        const auto base = last();
        run("feature.add_box", {{"size", kernel::Vec3{5, 20, 40}}, {"name", std::string("Upright")}});
        run("feature.add_boolean", {{"operation", std::string("union")},
                                    {"a", base},
                                    {"b", last()},
                                    {"name", std::string("Bracket")}});
        const auto body = last();
        run("feature.add_plane",
            {{"plane", std::string("xz")}, {"offset", -10.0}, {"name", std::string("Middle")}});
        run("feature.add_sketch", {{"on", last()}, {"name", std::string("RibLine")}});
        return body;
    }
    FeatureId sketch() const {
        for (std::size_t i = 0; i < doc.featureCount(); ++i)
            if (doc.featureAt(i).name() == "RibLine") return doc.featureAt(i).id();
        return {};
    }
    // The slanted line from the upright, 35 mm up, to the base, 35 mm along.
    void slanted() {
        run("sketch.add_line",
            {{"sketch", sketch()}, {"from", sketch::Point2{5, 35}}, {"to", sketch::Point2{35, 5}}});
    }
    std::vector<std::string> ribFaces(const RebuildReport& r, const FeatureId& id) {
        std::vector<std::string> out;
        for (const auto& n : r.result(id)->names->faces) {
            const auto d = describeElement(doc, kernel::TopoKind::Face, n);
            if (d.find("Rib1") != std::string::npos) out.push_back(d);
        }
        std::sort(out.begin(), out.end());
        return out;
    }
};

}  // namespace

TEST_CASE("Rib fills the corner of an L bracket under a slanted line", "[model][rib][occt]") {
    Design d;
    const auto bracket = d.bracket();
    d.slanted();
    d.run("feature.add_rib", {{"sketch", d.sketch()}, {"name", std::string("Rib1")}});
    const auto rib = d.last();
    const auto& step = static_cast<const RibFeature&>(*d.doc.find(rib));
    CHECK(step.body() == bracket);  // the last body before its sketch
    CHECK(step.thickness() == 4);
    CHECK(step.side() == ExtrudeSide::Both);
    CHECK(step.grow() == kernel::RibGrow::Auto);
    auto report = d.rebuild();
    REQUIRE(report.ok());
    // The bracket, and a right triangle with 30 mm legs, 4 mm thick.
    CHECK(d.volume(report, rib) == Approx(7500 + 450 * 4).epsilon(1e-9));
    CHECK(d.ribFaces(report, rib) ==
          std::vector<std::string>{"back side of Rib1", "front side of Rib1", "top of Rib1"});
    // 6 mm thick: the same faces, by name.
    auto names = report.result(rib)->names->faces;
    std::sort(names.begin(), names.end());
    d.run("feature.set_value", {{"feature", rib}, {"setting", std::string("thickness")}, {"value", 6.0}});
    report = d.rebuild();
    REQUIRE(report.ok());
    CHECK(d.volume(report, rib) == Approx(7500 + 450 * 6).epsilon(1e-9));
    auto after = report.result(rib)->names->faces;
    std::sort(after.begin(), after.end());
    CHECK(after == names);
}

TEST_CASE("A fillet on a rib's top edges stays on them when the rib gets thicker", "[model][rib][occt]") {
    Design d;
    d.bracket();
    d.slanted();
    d.run("feature.add_rib", {{"sketch", d.sketch()}, {"name", std::string("Rib1")}});
    const auto rib = d.last();
    auto report = d.rebuild();
    REQUIRE(report.ok());
    // The two long edges along its top: between the top and each wall.
    const auto& names = *report.result(rib)->names;
    std::vector<GeometryRef> edges;
    for (std::size_t i = 0; i < names.edges.size(); ++i) {
        const auto& n = names.edges[i];
        if (n.find("/top:") != std::string::npos &&
            (n.find("/front:") != std::string::npos || n.find("/back:") != std::string::npos))
            edges.push_back(referTo(names, kernel::TopoKind::Edge, static_cast<int>(i)));
    }
    REQUIRE(edges.size() == 2);
    d.run("feature.add_fillet", {{"body", rib}, {"edges", edges}, {"radius", 1.5}});
    const auto round = d.last();
    report = d.rebuild();
    REQUIRE(report.ok());
    const double removed = d.volume(report, rib) - d.volume(report, round);
    CHECK(removed > 0);
    d.run("feature.set_value", {{"feature", rib}, {"setting", std::string("thickness")}, {"value", 6.0}});
    report = d.rebuild();
    REQUIRE(report.ok());
    // The same two edges are rounded: the same amount comes off.
    CHECK(d.volume(report, round) == Approx(7500 + 450 * 6 - removed).epsilon(1e-6));
}

TEST_CASE("Rib's wall can be out of the sketch's front, or grow both ways", "[model][rib][occt]") {
    Design d;
    d.bracket();
    d.slanted();
    d.run("feature.add_rib", {{"sketch", d.sketch()}, {"side", std::string("one")}, {"thickness", 3.0}});
    const auto rib = d.last();
    auto report = d.rebuild();
    REQUIRE(report.ok());
    CHECK(d.volume(report, rib) == Approx(7500 + 450 * 3).epsilon(1e-9));
    // The sketch faces -y: out of its front, the wall is from y = 10 to y = 7.
    const auto b = d.kernel->bounds(*report.shapeOf(rib));
    CHECK(b.min.y == Approx(0));
    // Growing left of the line (away from the corner) has nothing to meet.
    d.run("feature.add_rib",
          {{"sketch", d.sketch()}, {"grow", std::string("left")}, {"name", std::string("Away")}});
    report = d.rebuild();
    const auto* away = report.result(d.last());
    REQUIRE(away);
    REQUIRE_FALSE(away->issues.empty());
    CHECK(away->issues.front().code == "kernel.rib.reach");
    CHECK(away->issues.front().message.find("Away: The rib's wall doesn't meet the body") == 0);
}

TEST_CASE("Rib explains what's wrong", "[model][rib][occt]") {
    Design d;
    // A sketch with no body before it.
    d.run("feature.add_sketch", {{"plane", std::string("xz")}, {"name", std::string("Alone")}});
    auto issues = d.tryRun("feature.add_rib", {{"sketch", d.last()}});
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].code == "rib.no_body");
    CHECK(
        issues[0].message ==
        "A rib goes on a body, and there's none before Alone. Make the body first, or say which with body=, "
        "like body=Bracket.");
    const auto bracket = d.bracket();
    issues = d.tryRun("feature.add_rib", {{"sketch", d.sketch()}, {"thickness", 0.0}});
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].code == "rib.thickness");
    // A line that stops 10 mm above the base.
    d.run("sketch.add_line",
          {{"sketch", d.sketch()}, {"from", sketch::Point2{5, 35}}, {"to", sketch::Point2{35, 15}}});
    d.run("feature.add_rib", {{"sketch", d.sketch()}, {"name", std::string("Short")}});
    const auto shortRib = d.last();
    auto report = d.rebuild();
    const auto* r = report.result(shortRib);
    REQUIRE(r);
    REQUIRE_FALSE(r->issues.empty());
    CHECK(r->issues.front().code == "kernel.rib.ends");
    CHECK(r->issues.front().message ==
          "Short: The rib's line must touch the body at both ends, but its end is 10.00 mm away from it. "
          "Move that "
          "end onto the body.");
    // A circle: no ends.
    d.run("feature.add_sketch",
          {{"on", d.doc.find(d.sketch())->dependencies().front()}, {"name", std::string("Ring")}});
    const auto ring = d.last();
    d.run("sketch.add_circle", {{"sketch", ring}, {"center", sketch::Point2{20, 20}}, {"radius", 3.0}});
    // (on the bracket: by default it would go on Short, the last body before it, which failed)
    d.run("feature.add_rib", {{"sketch", ring}, {"body", bracket}, {"name", std::string("Round")}});
    report = d.rebuild();
    r = report.result(d.last());
    REQUIRE(r);
    REQUIRE_FALSE(r->issues.empty());
    CHECK(r->issues.front().code == "rib.closed");
}

TEST_CASE("Rib saves and opens", "[model][rib][occt][file]") {
    Design d;
    const auto bracket = d.bracket();
    d.slanted();
    d.run("feature.add_rib", {{"sketch", d.sketch()},
                              {"thickness", 3.0},
                              {"side", std::string("flip")},
                              {"grow", std::string("right")}});
    const auto rib = d.last();
    const auto file = std::filesystem::temp_directory_path() / "sb-test-rib.sb";
    REQUIRE(io::saveFile(d.doc, file).empty());
    auto opened = io::openFile(file);
    std::filesystem::remove(file);
    REQUIRE(opened.ok());
    const auto& step = static_cast<const RibFeature&>(*opened.document->find(rib));
    CHECK(step.sketch() == d.sketch());
    CHECK(step.body() == bracket);
    CHECK(step.thickness() == 3);
    CHECK(step.side() == ExtrudeSide::Flip);
    CHECK(step.grow() == kernel::RibGrow::Right);
}

TEST_CASE("Faces joined from two steps are described by the earlier step", "[model][rib][naming][occt]") {
    // Ids are random, so build it a few times: the description mustn't depend on
    // which id sorts first.
    for (int i = 0; i < 6; ++i) {
        Design d;
        const auto bracket = d.bracket();
        const auto report = d.rebuild();
        REQUIRE(report.ok());
        std::vector<std::string> joined;
        for (const auto& n : report.result(bracket)->names->faces) {
            const auto text = describeElement(d.doc, kernel::TopoKind::Face, n);
            if (text.find("and others joined") != std::string::npos) joined.push_back(text);
        }
        std::sort(joined.begin(), joined.end());
        // The base and the upright share their bottom, front, left and back at the corner.
        CHECK(joined == std::vector<std::string>{
                            "back side of Base and others joined", "bottom of Base and others joined",
                            "front side of Base and others joined", "left side of Base and others joined"});
    }
}
