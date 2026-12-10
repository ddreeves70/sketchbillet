// The Loft step: a solid blending from one sketch's shape to the next. Volumes
// worked out by hand (frustums, a pyramid, a parabola turned round), the faces'
// names (and that they last when a sketch moves), a pointed end, a hollow loft,
// cutting, what it says when it can't, and saving.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <numbers>
#include <string>

#include "sb/io/SketchBilletFile.h"
#include "sb/kernel_occt/OcctKernel.h"
#include "sb/model/CommandRegistry.h"
#include "sb/model/Document.h"
#include "sb/model/Loft.h"
#include "sb/model/Naming.h"
#include "sb/sketch_planegcs/PlaneGcsSolver.h"

using namespace sb;
using namespace sb::model;
using Catch::Approx;

namespace {

constexpr double kPi = std::numbers::pi;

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

    // A sketch named `name`, level with the ground, `z` mm up (on a plane of its
    // own above the ground). Its plane is the step before it.
    FeatureId level(const std::string& name, double z) {
        if (z == 0) {
            run("feature.add_sketch", {{"plane", std::string("xy")}, {"name", name}});
        } else {
            run("feature.add_plane", {{"offset", z}, {"name", name + "Plane"}});
            run("feature.add_sketch", {{"on", last()}, {"name", name}});
        }
        return last();
    }
    // A square `size` mm across, centered, `z` mm up; with a centered square hole
    // `hole` mm across if that's more than 0.
    FeatureId square(const std::string& name, double z, double size, double hole = 0) {
        const auto s = level(name, z);
        run("sketch.add_rectangle", {{"sketch", s},
                                     {"from", sketch::Point2{-size / 2, -size / 2}},
                                     {"to", sketch::Point2{size / 2, size / 2}}});
        if (hole > 0) {
            run("sketch.add_rectangle", {{"sketch", s},
                                         {"from", sketch::Point2{-hole / 2, -hole / 2}},
                                         {"to", sketch::Point2{hole / 2, hole / 2}}});
        }
        return s;
    }
    // A circle of radius `r`, centered, `z` mm up.
    FeatureId circle(const std::string& name, double z, double r) {
        const auto s = level(name, z);
        run("sketch.add_circle", {{"sketch", s}, {"center", sketch::Point2{0, 0}}, {"radius", r}});
        return s;
    }
    // Just a point, at the middle, `z` mm up.
    FeatureId point(const std::string& name, double z) {
        const auto s = level(name, z);
        run("sketch.add_point", {{"sketch", s}, {"at", sketch::Point2{0, 0}}});
        return s;
    }
    FeatureId loft(std::vector<FeatureId> sections, bool straight = false, std::string name = "Loft1") {
        run("feature.add_loft", {{"sections", std::move(sections)},
                                 {"sides", std::string(straight ? "straight" : "smooth")},
                                 {"name", std::move(name)}});
        return last();
    }
    // The faces' names, described, sorted.
    std::vector<std::string> described(const RebuildReport& r, const FeatureId& id) {
        std::vector<std::string> out;
        for (const auto& n : r.result(id)->names->faces)
            out.push_back(describeElement(doc, kernel::TopoKind::Face, n));
        std::sort(out.begin(), out.end());
        return out;
    }
};

}  // namespace

TEST_CASE("Loft between two squares makes a frustum, its sides named for the first", "[model][loft][occt]") {
    Design d;
    const auto bottom = d.square("Bottom", 0, 20);
    const auto top = d.square("Top", 30, 10);
    const auto loft = d.loft({bottom, top}, true);
    const auto& step = static_cast<const LoftFeature&>(*d.doc.find(loft));
    CHECK(step.sections() == std::vector<FeatureId>{bottom, top});
    CHECK(step.straight());
    CHECK(step.sketchInputs() == std::vector<FeatureId>{bottom, top});
    auto report = d.rebuild();
    REQUIRE(report.ok());
    // h / 3 (A1 + A2 + sqrt(A1 A2)) = 10 (400 + 100 + 200) mm^3.
    CHECK(d.volume(report, loft) == Approx(7000).epsilon(1e-6));
    CHECK(d.described(report, loft) == std::vector<std::string>{
                                           "end of Loft1",
                                           "side from Line1 of Bottom (Loft1)",
                                           "side from Line2 of Bottom (Loft1)",
                                           "side from Line3 of Bottom (Loft1)",
                                           "side from Line4 of Bottom (Loft1)",
                                           "start of Loft1",
                                       });
    // Moving the top 20 mm higher keeps every face's name: 50 mm tall now.
    auto names = report.result(loft)->names->faces;
    std::sort(names.begin(), names.end());
    d.run("feature.set_value", {{"feature", d.doc.find(top)->dependencies().front()},
                                {"setting", std::string("offset")},
                                {"value", 50.0}});
    report = d.rebuild();
    REQUIRE(report.ok());
    CHECK(d.volume(report, loft) == Approx(7000.0 * 50 / 30).epsilon(1e-6));
    auto after = report.result(loft)->names->faces;
    std::sort(after.begin(), after.end());
    CHECK(after == names);
}

TEST_CASE("Loft through three circles: straight or smooth", "[model][loft][occt]") {
    Design d;
    const auto a = d.circle("Base", 0, 10);
    const auto b = d.circle("Waist", 15, 5);
    const auto c = d.circle("Rim", 30, 10);
    const auto straight = d.loft({a, b, c}, true, "Straight");
    const auto smooth = d.loft({a, b, c}, false, "Smooth");
    const auto report = d.rebuild();
    REQUIRE(report.ok());
    // Two frustums, 15 mm tall each: 2 pi h / 3 (R^2 + R r + r^2).
    CHECK(d.volume(report, straight) == Approx(2 * kPi * 15 / 3 * (100 + 50 + 25)).epsilon(1e-6));
    // Smooth: the parabola through radii 10, 5 and 10 mm, turned round, pi x 1400 mm^3.
    CHECK(d.volume(report, smooth) == Approx(kPi * 1400).epsilon(1e-6));
    // A straight side from each circle but the last; a smooth one spans them all.
    CHECK(d.described(report, straight) == std::vector<std::string>{
                                               "end of Straight",
                                               "side from Circle1 of Base (Straight)",
                                               "side from Circle1 of Waist (Straight)",
                                               "start of Straight",
                                           });
    CHECK(d.described(report, smooth) ==
          std::vector<std::string>{"end of Smooth", "side from Circle1 of Base (Smooth)", "start of Smooth"});
}

TEST_CASE("Loft to a point makes a pointed end", "[model][loft][occt]") {
    Design d;
    const auto base = d.square("Base", 0, 20);
    const auto tip = d.point("Tip", 30);
    const auto pyramid = d.loft({base, tip}, true, "Pyramid");
    const auto report = d.rebuild();
    REQUIRE(report.ok());
    // A pyramid: base x height / 3.
    CHECK(d.volume(report, pyramid) == Approx(400.0 * 30 / 3).epsilon(1e-6));
    const auto names = d.described(report, pyramid);
    CHECK(names.size() == 5);
    CHECK(names.back() == "start of Pyramid");
}

TEST_CASE("Loft through squares with a hole each is hollow", "[model][loft][occt]") {
    Design d;
    const auto bottom = d.square("Bottom", 0, 20, 10);
    const auto top = d.square("Top", 30, 10, 4);
    const auto tube = d.loft({bottom, top}, true, "Tube");
    const auto report = d.rebuild();
    REQUIRE(report.ok());
    // The outside frustum less the inside one: 7000 - 10 (100 + 16 + 40) mm^3.
    CHECK(d.volume(report, tube) == Approx(7000 - 1560).epsilon(1e-6));
    CHECK(report.result(tube)->names->faces.size() == 10);
}

TEST_CASE("Loft can cut out of a body", "[model][loft][occt]") {
    Design d;
    d.run("feature.add_box", {{"corner", kernel::Vec3{-15, -15, 0}}, {"size", kernel::Vec3{30, 30, 30}}});
    const auto box = d.last();
    const auto bottom = d.square("Bottom", 0, 20);
    const auto top = d.square("Top", 30, 10);
    d.run("feature.add_loft", {{"sections", std::vector<FeatureId>{bottom, top}},
                               {"sides", std::string("straight")},
                               {"operation", std::string("cut")},
                               {"body", box}});
    const auto pocket = d.last();
    const auto report = d.rebuild();
    REQUIRE(report.ok());
    CHECK(d.volume(report, pocket) == Approx(27000 - 7000).epsilon(1e-6));
}

TEST_CASE("Loft explains what's wrong", "[model][loft][occt]") {
    Design d;
    const auto bottom = d.square("Bottom", 0, 20);
    // One sketch only; a step that isn't a sketch; a sketch twice.
    auto issues = d.tryRun("feature.add_loft", {{"sections", std::vector<FeatureId>{bottom}}});
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].code == "loft.sections");
    d.run("feature.add_box", {{"size", kernel::Vec3{5, 5, 5}}, {"name", std::string("Box1")}});
    const auto box = d.last();
    issues = d.tryRun("feature.add_loft", {{"sections", std::vector<FeatureId>{bottom, box}}});
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].code == "loft.sketch");
    CHECK(issues[0].message.find("Box1 isn't a sketch") != std::string::npos);
    issues = d.tryRun("feature.add_loft", {{"sections", std::vector<FeatureId>{bottom, bottom}}});
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].code == "loft.sketch");

    // Two shapes in a sketch; a sketch with nothing closed; two sketches in one plane.
    const auto two = d.square("Two", 30, 4);
    d.run("sketch.add_circle", {{"sketch", two}, {"center", sketch::Point2{20, 0}}, {"radius", 2.0}});
    const auto empty = d.level("Empty", 40);
    d.run("sketch.add_line",
          {{"sketch", empty}, {"from", sketch::Point2{0, 0}}, {"to", sketch::Point2{5, 0}}});
    d.run("feature.add_sketch", {{"plane", std::string("xy")}, {"name", std::string("Flat")}});
    const auto flat = d.last();
    d.run("sketch.add_circle", {{"sketch", flat}, {"center", sketch::Point2{0, 0}}, {"radius", 3.0}});
    const auto twoShapes = d.loft({bottom, two}, false, "TwoShapes");
    const auto noShape = d.loft({bottom, empty}, false, "NoShape");
    const auto samePlane = d.loft({bottom, flat}, false, "SamePlane");
    const auto holes = d.square("Holed", 50, 10, 4);
    const auto mismatched = d.loft({bottom, holes}, false, "Holes");
    const auto report = d.rebuild();
    const auto issue = [&](const FeatureId& id) {
        const auto* r = report.result(id);
        REQUIRE(r);
        REQUIRE_FALSE(r->issues.empty());
        return r->issues.front();
    };
    CHECK(issue(twoShapes).code == "loft.shapes");
    CHECK(issue(twoShapes).message ==
          "TwoShapes: Sketch 2 of 2 has 2 closed shapes, but a loft goes through one shape in each sketch. "
          "Make "
          "the others helper lines, or move them to a sketch of their own.");
    CHECK(issue(noShape).code == "loft.no_shape");
    CHECK(issue(noShape).message.find("NoShape: Sketch 2 of 2 has no closed shape, or point on its own") ==
          0);
    CHECK(issue(samePlane).code == "kernel.loft.plane");
    CHECK(issue(samePlane).message.find("SamePlane: Two shapes in a row are in the same plane") == 0);
    CHECK(issue(mismatched).code == "kernel.loft.holes");
}

TEST_CASE("Loft saves and opens", "[model][loft][occt][file]") {
    Design d;
    const auto bottom = d.square("Bottom", 0, 20);
    const auto top = d.circle("Top", 30, 6);
    const auto loft = d.loft({bottom, top}, true, "Vase");
    const auto file = std::filesystem::temp_directory_path() / "sb-test-loft.sb";
    REQUIRE(io::saveFile(d.doc, file).empty());
    auto opened = io::openFile(file);
    std::filesystem::remove(file);
    REQUIRE(opened.ok());
    const auto& step = static_cast<const LoftFeature&>(*opened.document->find(loft));
    CHECK(step.name() == "Vase");
    CHECK(step.sections() == std::vector<FeatureId>{bottom, top});
    CHECK(step.straight());
    CHECK(step.operation() == ExtrudeOp::NewBody);
}
