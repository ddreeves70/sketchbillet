// Extrude's taper: sides that slope as it goes. Volumes worked out by hand
// (frustums of squares, a cone's frustum), faces named as a straight extrude's,
// a tapered pocket, both sides, what it says when it can't, and saving.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <numbers>
#include <string>

#include "sb/io/SketchBilletFile.h"
#include "sb/kernel_occt/OcctKernel.h"
#include "sb/model/CommandRegistry.h"
#include "sb/model/Document.h"
#include "sb/model/Naming.h"
#include "sb/sketch_planegcs/PlaneGcsSolver.h"

using namespace sb;
using namespace sb::model;
using Catch::Approx;

namespace {

constexpr double kPi = std::numbers::pi;
constexpr double kDegree = kPi / 180;

// A frustum of squares a and b mm across, h mm tall: h / 3 (A1 + A2 + sqrt(A1 A2)).
double frustum(double a, double b, double h) {
    return h / 3 * (a * a + b * b + a * b);
}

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
    // A 20 mm square sketch on the ground, centered.
    FeatureId square() {
        run("feature.add_sketch", {{"plane", std::string("xy")}, {"name", std::string("Base")}});
        const auto s = last();
        run("sketch.add_rectangle",
            {{"sketch", s}, {"from", sketch::Point2{-10, -10}}, {"to", sketch::Point2{10, 10}}});
        return s;
    }
    std::vector<std::string> sorted(const RebuildReport& r, const FeatureId& id) {
        auto names = r.result(id)->names->faces;
        std::sort(names.begin(), names.end());
        return names;
    }
};

}  // namespace

TEST_CASE("Extrude's taper narrows a square into a frustum, its faces named the same",
          "[model][taper][occt]") {
    Design d;
    const auto base = d.square();
    d.run("feature.add_extrude", {{"sketch", base}, {"distance", 10.0}, {"name", std::string("Boss")}});
    const auto boss = d.last();
    auto report = d.rebuild();
    REQUIRE(report.ok());
    CHECK(d.volume(report, boss) == Approx(4000));
    const auto straight = d.sorted(report, boss);
    // 5 degrees in: each side leans 10 tan 5 degrees by the end.
    d.run("feature.set_value", {{"feature", boss}, {"setting", std::string("taper")}, {"value", 5.0}});
    CHECK(static_cast<const ExtrudeFeature&>(*d.doc.find(boss)).taper() == Approx(5 * kDegree));
    report = d.rebuild();
    REQUIRE(report.ok());
    CHECK(d.volume(report, boss) == Approx(frustum(20, 20 - 20 * std::tan(5 * kDegree), 10)).epsilon(1e-9));
    CHECK(d.sorted(report, boss) == straight);
    // -5 degrees: wider as it goes.
    d.run("feature.set_value", {{"feature", boss}, {"setting", std::string("taper")}, {"value", -5.0}});
    report = d.rebuild();
    REQUIRE(report.ok());
    CHECK(d.volume(report, boss) == Approx(frustum(20, 20 + 20 * std::tan(5 * kDegree), 10)).epsilon(1e-9));
    CHECK(d.sorted(report, boss) == straight);
}

TEST_CASE("Extrude's taper makes a circle a cone", "[model][taper][occt]") {
    Design d;
    d.run("feature.add_sketch", {{"plane", std::string("xy")}, {"name", std::string("Round")}});
    const auto s = d.last();
    d.run("sketch.add_circle", {{"sketch", s}, {"center", sketch::Point2{0, 0}}, {"radius", 10.0}});
    d.run("feature.add_extrude", {{"sketch", s}, {"distance", 20.0}, {"taper", 10.0}});
    const auto cone = d.last();
    const auto report = d.rebuild();
    REQUIRE(report.ok());
    const double r = 10 - 20 * std::tan(10 * kDegree);
    CHECK(d.volume(report, cone) == Approx(kPi * 20 / 3 * (100 + 10 * r + r * r)).epsilon(1e-6));
}

TEST_CASE("Extrude's taper on a cut makes a pocket that narrows as it goes in", "[model][taper][occt]") {
    Design d;
    d.run("feature.add_box", {{"corner", kernel::Vec3{-20, -20, -15}}, {"size", kernel::Vec3{40, 40, 15}}});
    const auto block = d.last();
    // On the ground, which is the block's top: cut 10 mm down into it.
    const auto base = d.square();
    d.run("feature.add_extrude", {{"sketch", base},
                                  {"distance", 10.0},
                                  {"side", std::string("flip")},
                                  {"operation", std::string("cut")},
                                  {"body", block},
                                  {"taper", 3.0}});
    const auto pocket = d.last();
    const auto report = d.rebuild();
    REQUIRE(report.ok());
    CHECK(d.volume(report, pocket) ==
          Approx(40.0 * 40 * 15 - frustum(20, 20 - 20 * std::tan(3 * kDegree), 10)).epsilon(1e-9));
}

TEST_CASE("Extrude's taper both ways is one slope through the sketch", "[model][taper][occt]") {
    Design d;
    const auto base = d.square();
    d.run("feature.add_extrude",
          {{"sketch", base}, {"distance", 10.0}, {"side", std::string("both")}, {"taper", 5.0}});
    const auto boss = d.last();
    const auto report = d.rebuild();
    REQUIRE(report.ok());
    // From 5 mm below the sketch, 20 mm square, narrowing over the whole 10 mm.
    CHECK(d.volume(report, boss) == Approx(frustum(20, 20 - 20 * std::tan(5 * kDegree), 10)).epsilon(1e-9));
    const auto b = d.kernel->bounds(*report.shapeOf(boss));
    CHECK(b.min.z == Approx(-5));
    CHECK(b.min.x == Approx(-10));
}

TEST_CASE("Extrude's taper explains what's wrong", "[model][taper][occt]") {
    Design d;
    const auto base = d.square();
    auto issues = d.tryRun("feature.add_extrude", {{"sketch", base}, {"taper", 50.0}});
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].code == "extrude.taper");
    // 30 degrees over 40 mm: the sides would meet 17.3 mm up.
    d.run("feature.add_extrude",
          {{"sketch", base}, {"distance", 40.0}, {"taper", 30.0}, {"name", std::string("Steep")}});
    const auto steep = d.last();
    const auto report = d.rebuild();
    const auto* r = report.result(steep);
    REQUIRE(r);
    REQUIRE_FALSE(r->issues.empty());
    CHECK(r->issues.front().code == "extrude.taper_failed");
    CHECK(r->issues.front().message.find("Steep's sides can't slope that much over its distance") == 0);
}

TEST_CASE("Extrude's taper saves and opens", "[model][taper][occt][file]") {
    Design d;
    const auto base = d.square();
    d.run("feature.add_extrude", {{"sketch", base}, {"distance", 10.0}, {"taper", -2.5}});
    const auto tapered = d.last();
    d.run("feature.add_extrude", {{"sketch", base}, {"distance", 5.0}});
    const auto straight = d.last();
    const auto file = std::filesystem::temp_directory_path() / "sb-test-taper.sb";
    REQUIRE(io::saveFile(d.doc, file).empty());
    auto opened = io::openFile(file);
    std::filesystem::remove(file);
    REQUIRE(opened.ok());
    CHECK(static_cast<const ExtrudeFeature&>(*opened.document->find(tapered)).taper() ==
          Approx(-2.5 * kDegree));
    CHECK(static_cast<const ExtrudeFeature&>(*opened.document->find(straight)).taper() == 0);
}
