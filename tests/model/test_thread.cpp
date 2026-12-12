// The Thread step: a screw thread cut into a round face. Volumes worked out by
// hand (a groove's trapezoid swept round, by Pappus), screw sizes and custom
// ones, the fit, names, what it says when it can't, and saving. Threads kept
// short: each takes OCCT a second or two.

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
#include "sb/model/Thread.h"
#include "sb/sketch_planegcs/PlaneGcsSolver.h"

using namespace sb;
using namespace sb::model;
using Catch::Approx;

namespace {

constexpr double kPi = std::numbers::pi;

// What an outside thread takes off a shaft L mm long, its groove running out
// past both ends: the groove below the thread's outside (D/2 - fit) is a
// trapezoid 5H/8 deep (H = sqrt 3 / 2 P), P/4 wide at its root and 7P/8 at the
// top, swept round L / P times.
double outsideGroove(double D, double P, double fit, double L) {
    const double H = std::sqrt(3.0) / 2 * P, h = 5 * H / 8;
    const double top = D / 2 - fit, root = top - h;
    const double a = P / 4, b = 7 * P / 8;
    const double area = (a + b) / 2 * h;
    return area * 2 * kPi * (root + h * (a + 2 * b) / (3 * (a + b))) * L / P;
}

// What an inside thread takes out of a tap drill hole (D - P across) L mm long,
// beyond the fit's ring: P/2 deep, P/8 wide at the outside and P/8 + P / sqrt 3
// at the wall.
double insideGroove(double D, double P, double fit, double L) {
    const double h = P / 2, major = D / 2 + fit;
    const double a = P / 8, b = P / 8 + P / std::sqrt(3.0);
    const double area = (a + b) / 2 * h;
    return area * 2 * kPi * (major - h * (a + 2 * b) / (3 * (a + b))) * L / P;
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
    // The round face of a step's body `radius` mm out.
    GeometryRef round(const RebuildReport& r, const FeatureId& id, double radius) {
        const auto& names = *r.result(id)->names;
        for (std::size_t i = 0; i < names.elements.faces.size(); ++i) {
            const auto& f = names.elements.faces[i];
            if (f.geom == kernel::GeomKind::Cylinder && std::abs(f.radius - radius) < 1e-9)
                return referTo(names, kernel::TopoKind::Face, static_cast<int>(i));
        }
        FAIL("no round face " << radius << " mm out");
        return {};
    }
    // A rod `r` mm in radius, `h` mm tall, standing on the ground.
    FeatureId rod(double r, double h) {
        run("feature.add_cylinder", {{"radius", r}, {"height", h}, {"name", std::string("Rod")}});
        return last();
    }
    std::vector<std::string> described(const RebuildReport& r, const FeatureId& id) {
        std::vector<std::string> out;
        for (const auto& n : r.result(id)->names->faces) {
            const auto d = describeElement(doc, kernel::TopoKind::Face, n);
            if (std::find(out.begin(), out.end(), d) == out.end()) out.push_back(d);
        }
        std::sort(out.begin(), out.end());
        return out;
    }
};

}  // namespace

TEST_CASE("Thread cuts an M6 thread on a 6 mm rod: its volume by hand, its names", "[model][thread][occt]") {
    Design d;
    const auto rod = d.rod(3, 8);
    auto report = d.rebuild();
    d.run("feature.add_thread", {{"body", rod}, {"face", std::vector<GeometryRef>{d.round(report, rod, 3)}}});
    const auto thread = d.last();
    const auto& step = static_cast<const ThreadFeature&>(*d.doc.find(thread));
    CHECK(step.size() == "M6");
    CHECK(step.diameter() == 6);
    CHECK(step.pitch() == 1);
    CHECK(step.fit() == Approx(0.2));
    CHECK(step.length() == 0);
    CHECK_FALSE(step.leftHanded());
    report = d.rebuild();
    REQUIRE(report.ok());
    // The rod turned down by the fit, less the groove.
    CHECK(d.volume(report, thread) ==
          Approx(kPi * 2.8 * 2.8 * 8 - outsideGroove(6, 1, 0.2, 8)).epsilon(1e-5));
    // Its ends keep their names; the thread's faces are named for it.
    const auto names = d.described(report, thread);
    CHECK(std::find(names.begin(), names.end(), "bottom of Rod") != names.end());
    CHECK(std::find(names.begin(), names.end(), "top of Rod") != names.end());
    CHECK(std::find_if(names.begin(), names.end(), [](const std::string& n) {
              return n.rfind("thread of Thread1", 0) == 0;
          }) != names.end());
    // No fit, for a thread that's cut: the rod's full 6 mm, less the groove.
    d.run("feature.set_value", {{"feature", thread}, {"setting", std::string("fit")}, {"value", 0.0}});
    report = d.rebuild();
    REQUIRE(report.ok());
    CHECK(d.volume(report, thread) == Approx(kPi * 9 * 8 - outsideGroove(6, 1, 0, 8)).epsilon(1e-5));
}

TEST_CASE("Thread: a size of its own, and left-handed", "[model][thread][occt]") {
    Design d;
    const auto rod = d.rod(5, 8);
    auto report = d.rebuild();
    // A 10 mm thread, 2 mm a turn: a coarse one, like a jar's.
    d.run("feature.add_thread", {{"body", rod},
                                 {"face", std::vector<GeometryRef>{d.round(report, rod, 5)}},
                                 {"diameter", 10.0},
                                 {"pitch", 2.0},
                                 {"hand", std::string("left")}});
    const auto thread = d.last();
    const auto& step = static_cast<const ThreadFeature&>(*d.doc.find(thread));
    CHECK(step.size().empty());
    CHECK(step.leftHanded());
    report = d.rebuild();
    REQUIRE(report.ok());
    CHECK(d.volume(report, thread) ==
          Approx(kPi * 4.8 * 4.8 * 8 - outsideGroove(10, 2, 0.2, 8)).epsilon(1e-5));
}

TEST_CASE("Thread cuts an M6 thread in a square nut's 5 mm hole", "[model][thread][occt]") {
    Design d;
    d.run("feature.add_box", {{"corner", kernel::Vec3{-5, -5, 0}}, {"size", kernel::Vec3{10, 10, 5}}});
    const auto block = d.last();
    d.run(
        "feature.add_cylinder",
        {{"base", kernel::Vec3{0, 0, -1}}, {"radius", 2.5}, {"height", 7.0}, {"name", std::string("Hole")}});
    const auto hole = d.last();
    d.run("feature.add_boolean",
          {{"operation", std::string("cut")}, {"a", block}, {"b", hole}, {"name", std::string("Nut")}});
    const auto nut = d.last();
    auto report = d.rebuild();
    d.run("feature.add_thread", {{"body", nut},
                                 {"face", std::vector<GeometryRef>{d.round(report, nut, 2.5)}},
                                 {"size", std::string("m6")}});
    const auto thread = d.last();
    report = d.rebuild();
    REQUIRE(report.ok());
    // The nut, less the fit's ring (the hole opened up 0.2 mm), less the groove.
    const double ring = kPi * (2.7 * 2.7 - 2.5 * 2.5) * 5;
    CHECK(d.volume(report, thread) ==
          Approx(500 - kPi * 6.25 * 5 - ring - insideGroove(6, 1, 0.2, 5)).epsilon(1e-5));
}

TEST_CASE("Thread explains what's wrong", "[model][thread][occt]") {
    Design d;
    const auto rod = d.rod(4, 8);  // 8 mm: an M8's size, not an M6's
    auto report = d.rebuild();
    const std::vector<GeometryRef> side{d.round(report, rod, 4)};
    auto issues =
        d.tryRun("feature.add_thread", {{"body", rod}, {"face", side}, {"size", std::string("M7")}});
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].code == "thread.size");
    CHECK(issues[0].message ==
          "SketchBillet doesn't know the thread size M7. It knows M2, M2.5, M3, M4, M5, M6, M8; or give a "
          "diameter and pitch.");
    issues = d.tryRun("feature.add_thread", {{"body", rod}, {"face", side}, {"diameter", 8.0}});
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].code == "thread.size");
    issues =
        d.tryRun("feature.add_thread", {{"body", rod}, {"face", std::vector<GeometryRef>{side[0], side[0]}}});
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].code == "thread.face");
    d.run("feature.add_thread", {{"body", rod}, {"face", side}, {"size", std::string("M6")}});
    const auto wrong = d.last();
    report = d.rebuild();
    const auto* r = report.result(wrong);
    REQUIRE(r);
    REQUIRE_FALSE(r->issues.empty());
    CHECK(r->issues.front().code == "kernel.thread.size");
    CHECK(r->issues.front().message ==
          "Thread1 (M6): An outside thread 6.00 mm across goes on a shaft 6.00 mm across, but this one is "
          "8.00 mm "
          "across. Make the shaft 6.00 mm, or pick the thread that fits.");
}

TEST_CASE("Thread saves and opens", "[model][thread][occt][file]") {
    Design d;
    const auto rod = d.rod(3, 8);
    auto report = d.rebuild();
    const std::vector<GeometryRef> side{d.round(report, rod, 3)};
    d.run("feature.add_thread",
          {{"body", rod}, {"face", side}, {"length", 5.0}, {"fit", 0.1}, {"hand", std::string("left")}});
    const auto m6 = d.last();
    d.run("feature.add_thread", {{"body", rod},
                                 {"face", side},
                                 {"diameter", 6.0},
                                 {"pitch", 0.75},
                                 {"profile", std::string("round")}});
    const auto fine = d.last();
    const auto file = std::filesystem::temp_directory_path() / "sb-test-thread.sb";
    REQUIRE(io::saveFile(d.doc, file).empty());
    auto opened = io::openFile(file);
    std::filesystem::remove(file);
    REQUIRE(opened.ok());
    const auto& a = static_cast<const ThreadFeature&>(*opened.document->find(m6));
    CHECK(a.size() == "M6");
    CHECK(a.face() == side.front());
    CHECK(a.length() == 5);
    CHECK(a.fit() == Approx(0.1));
    CHECK(a.leftHanded());
    const auto& b = static_cast<const ThreadFeature&>(*opened.document->find(fine));
    CHECK(b.size().empty());
    CHECK(b.diameter() == 6);
    CHECK(b.pitch() == 0.75);
    CHECK(b.profile() == kernel::ThreadProfile::Round);
    CHECK(a.profile() == kernel::ThreadProfile::Iso);
}

TEST_CASE("Thread: a square one, half the pitch deep", "[model][thread][occt]") {
    Design d;
    const auto rod = d.rod(5, 8);
    auto report = d.rebuild();
    d.run("feature.add_thread", {{"body", rod},
                                 {"face", std::vector<GeometryRef>{d.round(report, rod, 5)}},
                                 {"diameter", 10.0},
                                 {"pitch", 2.0},
                                 {"fit", 0.0},
                                 {"profile", std::string("square")}});
    const auto thread = d.last();
    report = d.rebuild();
    REQUIRE(report.ok());
    // The groove: 1 mm wide, 1 mm deep, its middle 4.5 mm out, 4 turns.
    CHECK(d.volume(report, thread) == Approx(kPi * 25 * 8 - 1.0 * 2 * kPi * 4.5 * 4).epsilon(1e-5));
}
