// The Draft step: faces of a body tilted by a small angle, so the part pulls out
// of a mold. Volumes worked out by hand (frustums of squares), names that stay,
// the neutral face and pull, what it says when it can't, and saving.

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
#include "sb/model/Draft.h"
#include "sb/model/Naming.h"
#include "sb/sketch_planegcs/PlaneGcsSolver.h"

using namespace sb;
using namespace sb::model;
using Catch::Approx;

namespace {

constexpr double kDegree = std::numbers::pi / 180;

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
    // The faces of a step's body whose description is in `wanted`, as references.
    std::vector<GeometryRef> faces(const RebuildReport& r, const FeatureId& id,
                                   std::vector<std::string> wanted) {
        const auto& names = *r.result(id)->names;
        std::vector<GeometryRef> out;
        for (std::size_t i = 0; i < names.faces.size(); ++i) {
            const auto d = describeElement(doc, kernel::TopoKind::Face, names.faces[i]);
            if (std::find(wanted.begin(), wanted.end(), d) != wanted.end())
                out.push_back(referTo(names, kernel::TopoKind::Face, static_cast<int>(i)));
        }
        return out;
    }
    std::vector<std::string> described(const RebuildReport& r, const FeatureId& id) {
        std::vector<std::string> out;
        for (const auto& n : r.result(id)->names->faces)
            out.push_back(describeElement(doc, kernel::TopoKind::Face, n));
        std::sort(out.begin(), out.end());
        return out;
    }
};

const std::vector<std::string> kSides{"front side of Mold", "left side of Mold", "right side of Mold",
                                      "back side of Mold"};

}  // namespace

TEST_CASE("Draft tilts a box's sides in toward the top, about its bottom", "[model][draft][occt]") {
    Design d;
    d.run("feature.add_box", {{"size", kernel::Vec3{40, 40, 20}}, {"name", std::string("Mold")}});
    const auto mold = d.last();
    auto report = d.rebuild();
    const auto sides = d.faces(report, mold, kSides);
    REQUIRE(sides.size() == 4);
    d.run("feature.add_draft", {{"body", mold}, {"faces", sides}});
    const auto draft = d.last();
    const auto& step = static_cast<const DraftFeature&>(*d.doc.find(draft));
    CHECK(step.angle() == Approx(3 * kDegree));
    CHECK(step.pull() == DraftPull::Auto);
    CHECK_FALSE(step.neutral());
    report = d.rebuild();
    REQUIRE(report.ok());
    // The bottom stays 40 mm square; the top is 2 x 20 tan 3 degrees smaller.
    CHECK(d.volume(report, draft) == Approx(frustum(40, 40 - 40 * std::tan(3 * kDegree), 20)).epsilon(1e-9));
    // Every face keeps its name.
    const auto before = d.described(report, draft);
    CHECK(before == std::vector<std::string>{"back side of Mold", "bottom of Mold", "front side of Mold",
                                             "left side of Mold", "right side of Mold", "top of Mold"});
    // 1.5 degrees, typed in degrees.
    d.run("feature.set_value", {{"feature", draft}, {"setting", std::string("angle")}, {"value", 1.5}});
    report = d.rebuild();
    REQUIRE(report.ok());
    CHECK(d.volume(report, draft) ==
          Approx(frustum(40, 40 - 40 * std::tan(1.5 * kDegree), 20)).epsilon(1e-9));
    CHECK(d.described(report, draft) == before);
}

TEST_CASE("Draft about the top: the pull and neutral face", "[model][draft][occt]") {
    Design d;
    d.run("feature.add_box", {{"size", kernel::Vec3{40, 40, 20}}, {"name", std::string("Mold")}});
    const auto mold = d.last();
    auto report = d.rebuild();
    const auto sides = d.faces(report, mold, kSides);
    const auto top = d.faces(report, mold, {"top of Mold"});
    REQUIRE(top.size() == 1);
    const double t = 20 * std::tan(2 * kDegree);
    // Neutral at the top, pulled away from it (down): the bottom is smaller.
    d.run("feature.add_draft", {{"body", mold},
                                {"faces", sides},
                                {"angle", 2.0},
                                {"neutral", top.front()},
                                {"name", std::string("Down")}});
    const auto down = d.last();
    // Neutral at the top, pulled up: the bottom is bigger.
    d.run("feature.add_draft", {{"body", mold},
                                {"faces", sides},
                                {"angle", 2.0},
                                {"neutral", top.front()},
                                {"pull", std::string("z")},
                                {"name", std::string("Up")}});
    const auto up = d.last();
    report = d.rebuild();
    REQUIRE(report.ok());
    CHECK(d.volume(report, down) == Approx(frustum(40 - 2 * t, 40, 20)).epsilon(1e-9));
    CHECK(d.kernel->bounds(*report.shapeOf(down)).min.x == Approx(0).margin(1e-9));
    CHECK(d.volume(report, up) == Approx(frustum(40 + 2 * t, 40, 20)).epsilon(1e-9));
    CHECK(d.kernel->bounds(*report.shapeOf(up)).min.x == Approx(-t).margin(1e-9));
}

TEST_CASE("Draft leans a pocket's walls out", "[model][draft][occt]") {
    Design d;
    d.run("feature.add_box", {{"size", kernel::Vec3{40, 40, 20}}, {"name", std::string("Mold")}});
    const auto block = d.last();
    d.run("feature.add_box", {{"corner", kernel::Vec3{10, 10, 10}},
                              {"size", kernel::Vec3{20, 20, 20}},
                              {"name", std::string("Hole")}});
    const auto hole = d.last();
    d.run("feature.add_boolean",
          {{"operation", std::string("cut")}, {"a", block}, {"b", hole}, {"name", std::string("Tray")}});
    const auto tray = d.last();
    auto report = d.rebuild();
    REQUIRE(report.ok());
    const auto walls = d.faces(
        report, tray, {"front side of Hole", "left side of Hole", "right side of Hole", "back side of Hole"});
    REQUIRE(walls.size() == 4);
    // Pulled up, about the pocket's floor (named, as the bottom faces more against the pull).
    const auto floor = d.faces(report, tray, {"bottom of Hole"});
    REQUIRE(floor.size() == 1);
    d.run("feature.add_draft", {{"body", tray},
                                {"faces", walls},
                                {"angle", 5.0},
                                {"neutral", floor.front()},
                                {"pull", std::string("z")}});
    const auto draft = d.last();
    report = d.rebuild();
    REQUIRE(report.ok());
    const double opening = 20 + 2 * 10 * std::tan(5 * kDegree);
    CHECK(d.volume(report, draft) == Approx(40.0 * 40 * 20 - frustum(20, opening, 10)).epsilon(1e-9));
}

TEST_CASE("Draft explains what's wrong", "[model][draft][occt]") {
    Design d;
    d.run("feature.add_box", {{"size", kernel::Vec3{40, 40, 20}}, {"name", std::string("Mold")}});
    const auto mold = d.last();
    auto report = d.rebuild();
    const auto sides = d.faces(report, mold, kSides);
    const auto top = d.faces(report, mold, {"top of Mold"});
    auto issues = d.tryRun("feature.add_draft", {{"body", mold}, {"faces", sides}, {"angle", 60.0}});
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].code == "draft.angle");
    // The top faces the pull: nothing to tilt toward.
    d.run("feature.add_draft", {{"body", mold}, {"faces", top}, {"name", std::string("Lid")}});
    const auto lid = d.last();
    // A cylinder's round side isn't a flat neutral face.
    d.run("feature.add_cylinder", {{"radius", 5.0}, {"height", 10.0}, {"name", std::string("Peg")}});
    const auto peg = d.last();
    report = d.rebuild();
    const auto round = d.faces(report, peg, {"side of Peg"});
    REQUIRE(round.size() == 1);
    d.run("feature.add_draft",
          {{"body", peg}, {"faces", round}, {"neutral", round.front()}, {"name", std::string("Bent")}});
    const auto bent = d.last();
    report = d.rebuild();
    const auto issue = [&](const FeatureId& id) {
        const auto* r = report.result(id);
        REQUIRE(r);
        REQUIRE_FALSE(r->issues.empty());
        return r->issues.front();
    };
    CHECK(issue(lid).code == "kernel.draft.facing");
    CHECK(issue(lid).message.find("Lid: Face ") == 0);
    CHECK(issue(bent).code == "draft.neutral");
}

TEST_CASE("Draft tilts a cylinder's side into a cone", "[model][draft][occt]") {
    Design d;
    d.run("feature.add_cylinder", {{"radius", 10.0}, {"height", 20.0}, {"name", std::string("Peg")}});
    const auto peg = d.last();
    auto report = d.rebuild();
    const auto round = d.faces(report, peg, {"side of Peg"});
    REQUIRE(round.size() == 1);
    d.run("feature.add_draft", {{"body", peg}, {"faces", round}, {"angle", 4.0}});
    const auto draft = d.last();
    report = d.rebuild();
    REQUIRE(report.ok());
    // A cone frustum: radius 10 mm at the bottom, 10 - 20 tan 4 degrees at the top.
    const double r = 10 - 20 * std::tan(4 * kDegree);
    CHECK(d.volume(report, draft) ==
          Approx(std::numbers::pi * 20 / 3 * (100 + 10 * r + r * r)).epsilon(1e-6));
}

TEST_CASE("Draft saves and opens", "[model][draft][occt][file]") {
    Design d;
    d.run("feature.add_box", {{"size", kernel::Vec3{40, 40, 20}}, {"name", std::string("Mold")}});
    const auto mold = d.last();
    auto report = d.rebuild();
    const auto sides = d.faces(report, mold, kSides);
    const auto top = d.faces(report, mold, {"top of Mold"});
    d.run("feature.add_draft", {{"body", mold},
                                {"faces", sides},
                                {"angle", 2.5},
                                {"neutral", top.front()},
                                {"pull", std::string("-z")}});
    const auto draft = d.last();
    const auto file = std::filesystem::temp_directory_path() / "sb-test-draft.sb";
    REQUIRE(io::saveFile(d.doc, file).empty());
    auto opened = io::openFile(file);
    std::filesystem::remove(file);
    REQUIRE(opened.ok());
    const auto& step = static_cast<const DraftFeature&>(*opened.document->find(draft));
    CHECK(step.body() == mold);
    CHECK(step.faces() == sides);
    CHECK(step.angle() == Approx(2.5 * kDegree));
    CHECK(step.pull() == DraftPull::NegZ);
    REQUIRE(step.neutral());
    CHECK(*step.neutral() == top.front());
}
