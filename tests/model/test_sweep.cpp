// The Sweep step: a sketch's closed shapes carried along a path drawn in another
// sketch. Volumes worked out by hand, the faces' names (and that they last when
// the sketches change), a path drawn from either end, cutting, what it says when
// it can't, and saving.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <numbers>
#include <set>
#include <string>

#include "sb/io/SketchBilletFile.h"
#include "sb/kernel_occt/OcctKernel.h"
#include "sb/model/CommandRegistry.h"
#include "sb/model/Document.h"
#include "sb/model/Naming.h"
#include "sb/model/Sweep.h"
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

    // A circle of radius r at the origin, on the ground.
    FeatureId circle(double r) {
        run("feature.add_sketch", {{"plane", std::string("xy")}, {"name", std::string("Round")}});
        const auto s = last();
        run("sketch.add_circle", {{"sketch", s}, {"center", sketch::Point2{0, 0}}, {"radius", r}});
        run("sketch.constrain", {{"sketch", s},
                                 {"kind", std::string("radius")},
                                 {"on", std::string("Circle1")},
                                 {"value", r},
                                 {"name", std::string("R")}});
        return s;
    }
    // On the front plane (x across, z up): up 40 mm from the origin, a quarter
    // turn of radius 15 to the right, then 45 mm along x: 40 + 7.5 pi + 45 mm.
    // `farFirst` draws the last line first, so the path is found from its far end.
    FeatureId bentPath(bool farFirst = false) {
        run("feature.add_sketch", {{"plane", std::string("xz")}, {"name", std::string("Path")}});
        const auto s = last();
        const auto across = [&] {
            run("sketch.add_line",
                {{"sketch", s}, {"from", sketch::Point2{15, 55}}, {"to", sketch::Point2{60, 55}}});
        };
        if (farFirst) across();
        run("sketch.add_line",
            {{"sketch", s}, {"from", sketch::Point2{0, 0}}, {"to", sketch::Point2{0, 40}}});
        run("sketch.add_arc", {{"sketch", s},
                               {"center", sketch::Point2{15, 40}},
                               {"radius", 15.0},
                               {"start", 90.0},
                               {"end", 180.0}});
        if (!farFirst) across();
        return s;
    }
};

double pathLength() {
    return 40 + 15 * kPi / 2 + 45;
}

}  // namespace

TEST_CASE("Sweep carries a circle along a bent path: a bent rod", "[model][sweep][occt]") {
    Design d;
    const auto round = d.circle(4);
    const auto path = d.bentPath();
    d.run("feature.add_sweep", {{"sketch", round}, {"path", path}});
    const auto rod = d.last();
    CHECK(d.doc.find(rod)->name() == "Sweep1");
    const auto report = d.rebuild();
    REQUIRE(report.ok());
    CHECK(report.bodies() == std::vector<FeatureId>{rod});
    CHECK(d.kernel->validate(*report.shapeOf(rod)).empty());
    // The circle's area times the path's length (Pappus: 4 mm is less than the arc's 15).
    CHECK(d.volume(report, rod) == Approx(kPi * 16 * pathLength()).epsilon(1e-6));
    const auto b = d.kernel->bounds(*report.shapeOf(rod));
    CHECK(b.min.z == Approx(0).margin(1e-6));
    CHECK(b.max.x == Approx(60).margin(1e-6));
    CHECK(b.max.z == Approx(59).margin(1e-6));
    // Its faces: a side along each path piece, from the circle; its start and end.
    const auto& names = report.result(rod)->names->faces;
    std::set<std::string> roles;
    for (const auto& n : names) roles.insert(n.substr(n.find('/') + 1, n.find(':') - n.find('/') - 1));
    CHECK(roles == std::set<std::string>{"side", "start", "end"});
    CHECK(std::count_if(names.begin(), names.end(),
                        [](const std::string& n) { return n.find("/side:") != n.npos; }) == 3);
    std::vector<std::string> words;
    for (std::size_t i = 0; i < names.size(); ++i)
        words.push_back(describeElement(d.doc, kernel::TopoKind::Face, names[i]));
    CHECK(std::find(words.begin(), words.end(), "side from Circle1 of Round, along Arc1 of Path (Sweep1)") !=
          words.end());
    CHECK(std::find(words.begin(), words.end(), "end of Sweep1") != words.end());
}

TEST_CASE("Sweep's face names last when its sketches change", "[model][sweep][occt]") {
    Design d;
    const auto round = d.circle(4);
    const auto path = d.bentPath();
    d.run("feature.add_sweep", {{"sketch", round}, {"path", path}});
    const auto rod = d.last();
    auto namesNow = [&] {
        const auto r = d.rebuild();
        REQUIRE(r.ok());
        auto n = r.result(rod)->names->faces;
        std::sort(n.begin(), n.end());
        return std::make_pair(n, d.volume(r, rod));
    };
    const auto [before, v0] = namesNow();
    // A thicker rod: the same faces, by name.
    d.run("sketch.set_value", {{"sketch", round}, {"constraint", std::string("R")}, {"value", 5.0}});
    const auto [after, v1] = namesNow();
    CHECK(after == before);
    CHECK(v1 == Approx(v0 * 25 / 16).epsilon(1e-6));
    (void)path;
}

TEST_CASE("Sweep follows a path drawn from either end", "[model][sweep][occt]") {
    Design d;
    const auto round = d.circle(4);
    const auto path = d.bentPath(true);  // found from the far end, away from the circle
    d.run("feature.add_sweep", {{"sketch", round}, {"path", path}});
    const auto report = d.rebuild();
    REQUIRE(report.ok());
    CHECK(d.volume(report, d.last()) == Approx(kPi * 16 * pathLength()).epsilon(1e-6));
}

TEST_CASE("Sweep cuts a groove along a path", "[model][sweep][cut][occt]") {
    Design d;
    // A block 80 x 20 x 10 mm; a groove of radius 2 along x across its top, from a
    // circle on its left end.
    d.run("feature.add_box", {{"corner", kernel::Vec3{0, -10, 0}}, {"size", kernel::Vec3{80, 20, 10}}});
    const auto block = d.last();
    d.run("feature.add_sketch", {{"plane", std::string("yz")}, {"name", std::string("Round")}});
    const auto round = d.last();
    d.run("sketch.add_circle", {{"sketch", round}, {"center", sketch::Point2{0, 10}}, {"radius", 2.0}});
    // The path along the block's top edge line, on the front plane (sketch y is z).
    d.run("feature.add_sketch", {{"plane", std::string("xz")}, {"name", std::string("Line")}});
    const auto line = d.last();
    d.run("sketch.add_line",
          {{"sketch", line}, {"from", sketch::Point2{0, 10}}, {"to", sketch::Point2{80, 10}}});
    d.run("feature.add_sweep",
          {{"sketch", round}, {"path", line}, {"operation", std::string("cut")}, {"body", block}});
    const auto groove = d.last();
    const auto report = d.rebuild();
    REQUIRE(report.ok());
    CHECK(report.bodies() == std::vector<FeatureId>{groove});
    // Half a circle of radius 2, 80 mm long, taken off the top.
    CHECK(d.volume(report, groove) == Approx(80 * 20 * 10 - kPi * 4 / 2 * 80).epsilon(1e-6));
}

TEST_CASE("Sweep explains what's wrong, and how to fix it", "[model][sweep][occt]") {
    Design d;
    const auto round = d.circle(4);
    // The same sketch twice.
    auto issues = d.tryRun("feature.add_sweep", {{"sketch", round}, {"path", round}});
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].code == "sweep.path");
    CHECK(issues[0].message.find("two sketches") != std::string::npos);
    // A path that splits: the step fails, naming itself and the problem.
    d.run("feature.add_sketch", {{"plane", std::string("xz")}, {"name", std::string("Fork")}});
    const auto fork = d.last();
    d.run("sketch.add_line",
          {{"sketch", fork}, {"from", sketch::Point2{0, 0}}, {"to", sketch::Point2{0, 20}}});
    d.run("sketch.add_line",
          {{"sketch", fork}, {"from", sketch::Point2{0, 20}}, {"to", sketch::Point2{10, 30}}});
    d.run("sketch.add_line",
          {{"sketch", fork}, {"from", sketch::Point2{0, 20}}, {"to", sketch::Point2{-10, 30}}});
    d.run("feature.add_sweep", {{"sketch", round}, {"path", fork}, {"name", std::string("Forked")}});
    auto report = d.rebuild();
    const auto* r = report.result(d.last());
    REQUIRE(r);
    REQUIRE_FALSE(r->issues.empty());
    CHECK(r->issues[0].code == "sweep.path");
    CHECK(r->issues[0].message.find("Forked's path: 3 lines and arcs meet") == 0);
    // A path that doesn't start where the shape is.
    d.run("feature.add_sketch", {{"plane", std::string("xz")}, {"name", std::string("Away")}});
    const auto away = d.last();
    d.run("sketch.add_line",
          {{"sketch", away}, {"from", sketch::Point2{30, 5}}, {"to", sketch::Point2{30, 40}}});
    d.run("feature.add_sweep", {{"sketch", round}, {"path", away}, {"name", std::string("Off")}});
    report = d.rebuild();
    r = report.result(d.last());
    REQUIRE(r);
    REQUIRE_FALSE(r->issues.empty());
    CHECK(r->issues[0].code == "kernel.sweep.start");
    CHECK(r->issues[0].message.find("Off: The path must start on the shape's sketch plane") == 0);
    // A cut with no body says which to give.
    issues =
        d.tryRun("feature.add_sweep", {{"sketch", round}, {"path", away}, {"operation", std::string("cut")}});
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].code == "sweep.no_body");
}

TEST_CASE("Sweep saves and opens with its sketches and body", "[model][sweep][occt][file]") {
    Design d;
    d.run("feature.add_box", {{"corner", kernel::Vec3{-10, -10, -5}}, {"size", kernel::Vec3{20, 20, 5}}});
    const auto base = d.last();
    const auto round = d.circle(4);
    const auto path = d.bentPath();
    d.run("feature.add_sweep",
          {{"sketch", round}, {"path", path}, {"operation", std::string("join")}, {"body", base}});
    const auto handle = d.last();
    const double before = d.volume(d.rebuild(), handle);
    CHECK(before == Approx(20 * 20 * 5 + kPi * 16 * pathLength()).epsilon(1e-6));
    const auto file = std::filesystem::temp_directory_path() / "sb-test-sweep.sb";
    REQUIRE(io::saveFile(d.doc, file).empty());
    auto opened = io::openFile(file);
    std::filesystem::remove(file);
    REQUIRE(opened.ok());
    const auto& step = static_cast<const SweepFeature&>(*opened.document->find(handle));
    CHECK(step.sketch() == round);
    CHECK(step.path() == path);
    CHECK(step.operation() == ExtrudeOp::Join);
    CHECK(step.body() == base);
    const auto report = opened.document->regenerate(*d.kernel, d.solver.get());
    REQUIRE(report.ok());
    CHECK(d.kernel->massProps(*report.shapeOf(handle)).volume == Approx(before));
}

// --- Along a helix --------------------------------------------------------------------

namespace {

// A spring's wire: a circle of radius 1, 10 mm out from the front sketch's y axis (z).
FeatureId wire(Design& d) {
    d.run("feature.add_sketch", {{"plane", std::string("xz")}, {"name", std::string("Wire")}});
    const auto s = d.last();
    d.run("sketch.add_circle", {{"sketch", s}, {"center", sketch::Point2{10, 0}}, {"radius", 1.0}});
    return s;
}

}  // namespace

TEST_CASE("Sweep along a helix round the sketch's axis makes a spring", "[model][sweep][helix][occt]") {
    Design d;
    const auto w = wire(d);
    d.run("feature.add_sweep",
          {{"sketch", w}, {"pitch", 5.0}, {"turns", 3.0}, {"name", std::string("Spring")}});
    const auto spring = d.last();
    const auto& step = static_cast<const SweepFeature&>(*d.doc.find(spring));
    REQUIRE(step.helix());
    CHECK(step.path().isNil());
    CHECK(step.helix()->axis.kind == RevolveAxis::Kind::Y);  // the sketch's y axis, by default
    CHECK(step.sketchInputs() == std::vector<FeatureId>{w});
    auto report = d.rebuild();
    REQUIRE(report.ok());
    // Its area, times 2 pi times 10 mm, times 3 turns.
    CHECK(d.volume(report, spring) == Approx(kPi * 2 * kPi * 10 * 3).epsilon(1e-4));
    CHECK(d.kernel->bounds(*report.shapeOf(spring)).max.z == Approx(16).margin(1e-3));
    // Its side is named along its helix.
    const auto& names = report.result(spring)->names->faces;
    const auto side = std::find_if(names.begin(), names.end(),
                                   [](const std::string& n) { return n.find(":helix") != n.npos; });
    REQUIRE(side != names.end());
    CHECK(describeElement(d.doc, kernel::TopoKind::Face, *side) ==
          "side from Circle1 of Wire, along its helix (Spring)");
    // Its pitch and turns are numbers like any step's: the same faces, by name.
    auto before = names;
    std::sort(before.begin(), before.end());
    d.run("feature.set_value", {{"feature", spring}, {"setting", std::string("turns")}, {"value", 4.5}});
    d.run("feature.set_value", {{"feature", spring}, {"setting", std::string("pitch")}, {"value", 6.0}});
    report = d.rebuild();
    REQUIRE(report.ok());
    CHECK(d.volume(report, spring) == Approx(kPi * 2 * kPi * 10 * 4.5).epsilon(1e-4));
    CHECK(d.kernel->bounds(*report.shapeOf(spring)).max.z == Approx(6 * 4.5 + 1).margin(1e-3));
    auto after = report.result(spring)->names->faces;
    std::sort(after.begin(), after.end());
    CHECK(after == before);
}

TEST_CASE("Sweep's helix: a height, the other hand, and an axis by name", "[model][sweep][helix][occt]") {
    Design d;
    const auto w = wire(d);
    // 15 mm high at a pitch of 5: 3 turns.
    d.run("feature.add_sweep",
          {{"sketch", w}, {"pitch", 5.0}, {"height", 15.0}, {"hand", std::string("left")}});
    const auto& left = static_cast<const SweepFeature&>(*d.doc.find(d.last()));
    CHECK(left.helix()->turns == Approx(3));
    CHECK(left.helix()->leftHanded);
    // Round a helper line instead: x = 20, up the sketch.
    d.run("sketch.add_line", {{"sketch", w},
                              {"from", sketch::Point2{20, -5}},
                              {"to", sketch::Point2{20, 5}},
                              {"construction", true}});
    d.run("feature.add_sweep", {{"sketch", w}, {"pitch", 5.0}, {"turns", 1.0}});
    const auto round = d.last();
    const auto& helper = static_cast<const SweepFeature&>(*d.doc.find(round));
    CHECK(helper.helix()->axis.kind == RevolveAxis::Kind::Line);  // its only helper line, by default
    const auto report = d.rebuild();
    REQUIRE(report.ok());
    // 10 mm from the line at x = 20, so it goes round between x = 9 and 31.
    const auto b = d.kernel->bounds(*report.shapeOf(round));
    CHECK(b.min.x == Approx(9).margin(1e-3));
    CHECK(b.max.x == Approx(31).margin(1e-3));
}

TEST_CASE("Sweep's helix explains what's wrong", "[model][sweep][helix][occt]") {
    Design d;
    const auto w = wire(d);
    // The wire is 2 mm tall: a 1.5 mm pitch would run the coils into each other.
    d.run("feature.add_sweep",
          {{"sketch", w}, {"pitch", 1.5}, {"turns", 3.0}, {"name", std::string("Tight")}});
    const auto report = d.rebuild();
    const auto* r = report.result(d.last());
    REQUIRE(r);
    REQUIRE_FALSE(r->issues.empty());
    CHECK(r->issues[0].code == "kernel.helix.coils");
    CHECK(r->issues[0].message.find(
              "Tight: The coils would run into each other: the shape is 2.00 mm tall") == 0);
    // A helix's settings with a path, both turns and height, and an axis it hasn't got.
    d.run("feature.add_sketch", {{"plane", std::string("xy")}, {"name", std::string("P")}});
    const auto p = d.last();
    auto issues = d.tryRun("feature.add_sweep", {{"sketch", w}, {"path", p}, {"pitch", 5.0}});
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].code == "sweep.helix");
    issues = d.tryRun("feature.add_sweep", {{"sketch", w}, {"turns", 2.0}, {"height", 10.0}});
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].code == "sweep.helix");
    issues = d.tryRun("feature.add_sweep", {{"sketch", w}, {"axis", std::string("Line9")}});
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].code == "sweep.axis");
}

TEST_CASE("Sweep's helix saves and opens", "[model][sweep][helix][occt][file]") {
    Design d;
    const auto w = wire(d);
    d.run("feature.add_sweep", {{"sketch", w},
                                {"axis", std::string("x")},
                                {"pitch", 4.0},
                                {"turns", 2.5},
                                {"hand", std::string("left")}});
    const auto spring = d.last();
    const auto file = std::filesystem::temp_directory_path() / "sb-test-helix.sb";
    REQUIRE(io::saveFile(d.doc, file).empty());
    auto opened = io::openFile(file);
    std::filesystem::remove(file);
    REQUIRE(opened.ok());
    const auto& step = static_cast<const SweepFeature&>(*opened.document->find(spring));
    REQUIRE(step.helix());
    CHECK(*step.helix() == *static_cast<const SweepFeature&>(*d.doc.find(spring)).helix());
    CHECK(step.path().isNil());
}
