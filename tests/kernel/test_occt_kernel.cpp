#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <numbers>
#include <set>

#include "sb/kernel_occt/OcctKernel.h"

using namespace sb::kernel;
using Catch::Approx;

TEST_CASE("Box has the expected volume and bounds", "[kernel][occt]") {
    auto k = makeOcctKernel();
    auto box = k->makeBox({0, 0, 0}, 60, 30, 4);
    REQUIRE(box.ok());

    REQUIRE(k->massProps(box.shape).volume == Approx(60.0 * 30.0 * 4.0));
    const auto b = k->bounds(box.shape);
    REQUIRE(b.max.x - b.min.x == Approx(60.0).margin(1e-6));
}

TEST_CASE("Invalid sizes are reported, not thrown", "[kernel][occt]") {
    auto k = makeOcctKernel();
    auto box = k->makeBox({0, 0, 0}, 0, 10, 10);
    REQUIRE_FALSE(box.ok());
    REQUIRE(box.issues.size() == 1);
    REQUIRE(box.issues[0].code == "kernel.box.size");
}

// Bug: a 0, 0, 0 axis reached OCCT and came back as "Standard_ConstructionError:
// gp_Dir() - input vector has zero norm".
TEST_CASE("A cylinder with no axis direction gets a plain message", "[kernel][occt]") {
    auto kernel = sb::kernel::makeOcctKernel();
    const auto cyl = kernel->makeCylinder({0, 0, 0}, {0, 0, 0}, 5, 20);
    REQUIRE_FALSE(cyl.ok());
    REQUIRE(cyl.issues[0].code == "kernel.cylinder.axis");
    REQUIRE(cyl.issues[0].detail.empty());
}

TEST_CASE("Cutting a through-hole removes its volume", "[kernel][occt]") {
    auto k = makeOcctKernel();
    auto box = k->makeBox({0, 0, 0}, 60, 30, 4);
    auto hole = k->makeCylinder({9, 15, -1}, {0, 0, 1}, 2.5, 6);
    auto cut = k->boolean(BoolOp::Cut, box.shape, hole.shape);
    REQUIRE(cut.ok());

    const double expected = 60.0 * 30.0 * 4.0 - std::numbers::pi * 2.5 * 2.5 * 4.0;
    REQUIRE(k->massProps(cut.shape).volume == Approx(expected).epsilon(1e-6));
}

TEST_CASE("Box topology and validity", "[kernel][occt]") {
    auto k = makeOcctKernel();
    auto box = k->makeBox({0, 0, 0}, 10, 20, 30);
    const auto t = k->topology(box.shape);
    REQUIRE(t.solids == 1);
    REQUIRE(t.shells == 1);
    REQUIRE(t.faces == 6);
    REQUIRE(t.edges == 12);
    REQUIRE(t.vertices == 8);
    REQUIRE(k->validate(box.shape).empty());
}

TEST_CASE("Cylinder bounds are tight", "[kernel][occt]") {
    auto k = makeOcctKernel();
    auto cyl = k->makeCylinder({0, 0, 0}, {0, 0, 1}, 5, 10);
    const auto b = k->bounds(cyl.shape);
    REQUIRE(b.min.x == Approx(-5.0).margin(1e-6));
    REQUIRE(b.max.x == Approx(5.0).margin(1e-6));
    REQUIRE(b.max.z == Approx(10.0).margin(1e-6));
}

TEST_CASE("Validating a missing shape reports a problem", "[kernel][occt]") {
    auto k = makeOcctKernel();
    const auto issues = k->validate(ShapeHandle{});
    REQUIRE(issues.size() == 1);
    REQUIRE(issues[0].code == "shape.missing");
}

TEST_CASE("Tessellation and STL export produce output", "[kernel][occt]") {
    auto k = makeOcctKernel();
    auto box = k->makeBox({0, 0, 0}, 10, 10, 10);
    const auto mesh = k->tessellate(box.shape, {});
    REQUIRE(mesh.triangles.size() >= 12);

    const auto path = std::filesystem::temp_directory_path() / "sb_test_box.stl";
    REQUIRE(k->exportFile(box.shape, ExportFormat::Stl, path).empty());
    REQUIRE(std::filesystem::file_size(path) > 0);
    std::filesystem::remove(path);
}

// ---------------------------------------------------------------------------
// Moving (transform)
// ---------------------------------------------------------------------------

TEST_CASE("Moving keeps volume, area, topology and validity, and shifts the bounds", "[kernel][occt][move]") {
    auto k = makeOcctKernel();
    auto box = k->makeBox({0, 0, 0}, 60, 30, 4);
    auto hole = k->makeCylinder({9, 15, -1}, {0, 0, 1}, 2.5, 6);
    auto tag = k->boolean(BoolOp::Cut, box.shape, hole.shape);
    REQUIRE(tag.ok());

    Motion m;
    m.offset = {10, -20, 5};
    auto moved = k->transform(tag.shape, m);
    REQUIRE(moved.ok());
    CHECK(k->validate(moved.shape).empty());
    CHECK(k->massProps(moved.shape).volume == Approx(k->massProps(tag.shape).volume).epsilon(1e-9));
    CHECK(k->massProps(moved.shape).area == Approx(k->massProps(tag.shape).area).epsilon(1e-9));
    const auto t0 = k->topology(tag.shape);
    const auto t1 = k->topology(moved.shape);
    CHECK(t1.faces == t0.faces);
    CHECK(t1.edges == t0.edges);
    CHECK(t1.vertices == t0.vertices);
    const auto b = k->bounds(moved.shape);
    CHECK(b.min.x == Approx(10.0).margin(1e-6));
    CHECK(b.min.y == Approx(-20.0).margin(1e-6));
    CHECK(b.max.z == Approx(9.0).margin(1e-6));
    // The original isn't changed.
    CHECK(k->bounds(tag.shape).min.x == Approx(0.0).margin(1e-6));
}

TEST_CASE("A moved body's center of mass moves with it, and a moved body works like any other",
          "[kernel][occt][move]") {
    // A move places the body rather than copying it, and massProps() remembers bodies
    // measured before they were placed: the numbers must be the same either way.
    auto k = makeOcctKernel();
    auto box = k->makeBox({0, 0, 0}, 10, 20, 30);
    const auto before = k->massProps(box.shape);
    CHECK(before.centerOfMass.x == Approx(5.0));
    Motion m;
    m.angle = std::numbers::pi / 2;
    m.axis = {0, 0, 1};
    m.offset = {100, 0, 0};
    auto moved = k->transform(box.shape, m);
    REQUIRE(moved.ok());
    const auto after = k->massProps(moved.shape);
    CHECK(after.volume == before.volume);
    CHECK(after.area == before.area);
    // (5, 10, 15) turned a quarter about the z axis is (-10, 5, 15), then slid 100 in x.
    CHECK(after.centerOfMass.x == Approx(90.0).margin(1e-9));
    CHECK(after.centerOfMass.y == Approx(5.0).margin(1e-9));
    CHECK(after.centerOfMass.z == Approx(15.0).margin(1e-9));
    // Moved twice, and moved back: the placements add up.
    Motion back;
    back.offset = {-100, 0, 0};
    auto again = k->transform(moved.shape, back);
    REQUIRE(again.ok());
    CHECK(k->massProps(again.shape).centerOfMass.x == Approx(-10.0).margin(1e-9));
    // A moved body still cuts, meshes and exports.
    auto hole = k->makeCylinder({90, 5, -1}, {0, 0, 1}, 2, 40);
    auto cut = k->boolean(BoolOp::Cut, moved.shape, hole.shape);
    REQUIRE(cut.ok());
    CHECK(k->validate(cut.shape).empty());
    CHECK(k->massProps(cut.shape).volume == Approx(6000.0 - std::numbers::pi * 4 * 30).epsilon(1e-6));
    const auto mesh = k->tessellate(moved.shape, {});
    REQUIRE_FALSE(mesh.vertices.empty());
    float minX = mesh.vertices.front()[0];
    for (const auto& v : mesh.vertices) minX = std::min(minX, v[0]);
    CHECK(minX == Approx(80.0).margin(1e-4));  // where the body is, not where it was made
    const auto path = std::filesystem::temp_directory_path() / "sb_moved_box.step";
    REQUIRE(k->exportFile(moved.shape, ExportFormat::Step, path).empty());
    std::string text;
    {
        // Closed before it's removed: Windows won't remove a file that's open.
        std::ifstream in(path, std::ios::binary);
        text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    std::error_code ec;
    std::filesystem::remove(path, ec);
    auto back_in = k->importStep(text);
    REQUIRE(back_in.ok());
    CHECK(k->bounds(back_in.shape).min.x == Approx(80.0).margin(1e-6));
}

TEST_CASE("Turning happens about the given line, before the slide", "[kernel][occt][move]") {
    auto k = makeOcctKernel();
    auto box = k->makeBox({0, 0, 0}, 10, 20, 30);
    Motion m;
    m.angle = std::numbers::pi / 2;  // 90 degrees
    m.axis = {0, 0, 1};
    m.center = {10, 0, 0};  // turn about the box's corner at x = 10
    m.offset = {0, 0, 7};
    auto moved = k->transform(box.shape, m);
    REQUIRE(moved.ok());
    // About the line x = 10, y = 0: (x, y) -> (10 - y, x - 10). The box spans
    // x 0..10, y 0..20, so it ends up at x -10..10, y -10..0, then z 7..37.
    const auto b = k->bounds(moved.shape);
    CHECK(b.min.x == Approx(-10.0).margin(1e-6));
    CHECK(b.max.x == Approx(10.0).margin(1e-6));
    CHECK(b.min.y == Approx(-10.0).margin(1e-6));
    CHECK(b.max.y == Approx(0.0).margin(1e-6));
    CHECK(b.min.z == Approx(7.0).margin(1e-6));
    CHECK(k->massProps(moved.shape).volume == Approx(6000.0).epsilon(1e-9));
    CHECK(k->validate(moved.shape).empty());
}

TEST_CASE("Moving the same way twice gives the same shape", "[kernel][occt][move]") {
    auto k = makeOcctKernel();
    auto cyl = k->makeCylinder({0, 0, 0}, {0, 0, 1}, 5, 10);
    Motion m{{3, 4, 5}, {1, 2, 3}, {1, 1, 0}, 0.7};
    auto a = k->transform(cyl.shape, m);
    auto b = k->transform(cyl.shape, m);
    REQUIRE(a.ok());
    REQUIRE(b.ok());
    const auto ba = k->bounds(a.shape);
    const auto bb = k->bounds(b.shape);
    CHECK(ba.min.x == bb.min.x);
    CHECK(ba.max.z == bb.max.z);
    CHECK(k->massProps(a.shape).volume == k->massProps(b.shape).volume);
}

TEST_CASE("Turning about an axis of 0, 0, 0 gets a plain message; not turning needs no axis",
          "[kernel][occt][move]") {
    auto k = makeOcctKernel();
    auto box = k->makeBox({0, 0, 0}, 10, 10, 10);
    Motion m;
    m.axis = {0, 0, 0};
    m.angle = 0.5;
    auto bad = k->transform(box.shape, m);
    REQUIRE_FALSE(bad.ok());
    CHECK(bad.issues[0].code == "kernel.move.axis");
    CHECK(bad.issues[0].detail.empty());

    m.angle = 0;  // only sliding: the axis doesn't matter
    m.offset = {1, 0, 0};
    CHECK(k->transform(box.shape, m).ok());

    CHECK(k->transform(ShapeHandle{}, Motion{}).issues.at(0).code == "kernel.move.input");
}

TEST_CASE("A moved shape exports and meshes", "[kernel][occt][move]") {
    auto k = makeOcctKernel();
    auto box = k->makeBox({0, 0, 0}, 10, 10, 10);
    Motion m;
    m.angle = 0.3;
    m.axis = {1, 2, 3};
    auto moved = k->transform(box.shape, m);
    REQUIRE(moved.ok());
    const auto mesh = k->tessellate(moved.shape, MeshQuality{});
    CHECK(mesh.triangles.size() == 12);
}

// --- Faces from flat outlines, and extrude ------------------------------------------

namespace {

constexpr double kPi = std::numbers::pi;

// A w by h rectangle from (x, y), counterclockwise.
Loop2 rectangle(double x, double y, double w, double h) {
    return {Edge2{Line2{{x, y}, {x + w, y}}}, Edge2{Line2{{x + w, y}, {x + w, y + h}}},
            Edge2{Line2{{x + w, y + h}, {x, y + h}}}, Edge2{Line2{{x, y + h}, {x, y}}}};
}

const Plane kGround{};  // XY: x right, y up, normal +z

}  // namespace

TEST_CASE("a rectangle extruded 10 mm is a 40 x 20 x 10 block", "[kernel][occt][extrude]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto face = k->makeFace({rectangle(0, 0, 40, 20), {}}, kGround);
    REQUIRE(face.ok());
    const auto solid = k->extrude(face.shape, {0, 0, 10});
    REQUIRE(solid.ok());
    CHECK(k->massProps(solid.shape).volume == Approx(8000));
    const auto b = k->bounds(solid.shape);
    CHECK(b.min.x == Approx(0).margin(1e-7));
    CHECK(b.max.x == Approx(40));
    CHECK(b.max.y == Approx(20));
    CHECK(b.min.z == Approx(0).margin(1e-7));
    CHECK(b.max.z == Approx(10));
    const auto t = k->topology(solid.shape);
    CHECK(t.solids == 1);
    CHECK(t.faces == 6);
    CHECK(k->validate(solid.shape).empty());
}

TEST_CASE("a hole in the face goes through the solid", "[kernel][occt][extrude]") {
    auto k = sb::kernel::makeOcctKernel();
    // The hole runs clockwise, as findProfiles() gives holes.
    const Profile2 plate{rectangle(0, 0, 40, 20), {Loop2{Edge2{Circle2{{10, 10}, 4}, true}}}};
    const auto solid = k->extrude(k->makeFace(plate, kGround).shape, {0, 0, 5});
    REQUIRE(solid.ok());
    CHECK(k->massProps(solid.shape).volume == Approx((800 - kPi * 16) * 5));
    CHECK(k->topology(solid.shape).faces == 7);  // 6 sides of the block and the hole's wall
    CHECK(k->validate(solid.shape).empty());
}

TEST_CASE("a slot of lines and arcs extrudes to its exact volume", "[kernel][occt][extrude]") {
    auto k = sb::kernel::makeOcctKernel();
    // 30 mm lines 10 mm apart, closed by half circles of radius 5, counterclockwise.
    const Loop2 slot{Edge2{Line2{{0, 0}, {30, 0}}}, Edge2{Arc2{{30, 5}, 5, -kPi / 2, kPi / 2}},
                     Edge2{Line2{{30, 10}, {0, 10}}}, Edge2{Arc2{{0, 5}, 5, kPi / 2, 3 * kPi / 2}}};
    const auto solid = k->extrude(k->makeFace({slot, {}}, kGround).shape, {0, 0, 2});
    REQUIRE(solid.ok());
    CHECK(k->massProps(solid.shape).volume == Approx((300 + kPi * 25) * 2));
    CHECK(k->validate(solid.shape).empty());
}

TEST_CASE("an outline that runs backwards along some edges still makes a face", "[kernel][occt][extrude]") {
    auto k = sb::kernel::makeOcctKernel();
    // The triangle (0,0) -> (10,0) -> (0,10), with two of its lines stored the other way round.
    const Loop2 tri{Edge2{Line2{{10, 0}, {0, 0}}, true}, Edge2{Line2{{10, 0}, {0, 10}}},
                    Edge2{Line2{{0, 0}, {0, 10}}, true}};
    const auto solid = k->extrude(k->makeFace({tri, {}}, kGround).shape, {0, 0, 3});
    REQUIRE(solid.ok());
    CHECK(k->massProps(solid.shape).volume == Approx(150));
}

TEST_CASE("extrude goes either way, and works on any plane", "[kernel][occt][extrude]") {
    auto k = sb::kernel::makeOcctKernel();
    SECTION("downwards") {
        const auto solid = k->extrude(k->makeFace({rectangle(0, 0, 10, 10), {}}, kGround).shape, {0, 0, -4});
        REQUIRE(solid.ok());
        CHECK(k->massProps(solid.shape).volume == Approx(400));
        CHECK(k->bounds(solid.shape).min.z == Approx(-4));
        CHECK(k->validate(solid.shape).empty());
    }
    SECTION("on XZ (standing, seen from the front), out towards the viewer") {
        const Plane front{{0, 0, 0}, {1, 0, 0}, {0, 0, 1}};  // normal: x * z = -y
        const auto face = k->makeFace({rectangle(0, 0, 30, 10), {}}, front);
        REQUIRE(face.ok());
        const auto b = k->bounds(face.shape);
        CHECK(b.max.z == Approx(10));  // the sketch's y is the design's z
        const auto solid = k->extrude(face.shape, {0, -6, 0});
        REQUIRE(solid.ok());
        CHECK(k->massProps(solid.shape).volume == Approx(1800));
        CHECK(k->bounds(solid.shape).min.y == Approx(-6));
    }
    SECTION("on a plane away from the origin") {
        const Plane up{{5, 5, 20}, {1, 0, 0}, {0, 1, 0}};
        const auto solid = k->extrude(k->makeFace({rectangle(0, 0, 10, 10), {}}, up).shape, {0, 0, 1});
        REQUIRE(solid.ok());
        CHECK(k->bounds(solid.shape).min.x == Approx(5));
        CHECK(k->bounds(solid.shape).min.z == Approx(20));
    }
}

TEST_CASE("ends a hair apart join; ends far apart get a plain message", "[kernel][occt][extrude]") {
    auto k = sb::kernel::makeOcctKernel();
    auto loop = rectangle(0, 0, 10, 10);
    std::get<Line2>(loop[1].curve).start.x += 2e-6;  // as a solver might leave it
    const auto ok = k->makeFace({loop, {}}, kGround);
    REQUIRE(ok.ok());
    CHECK(k->validate(k->extrude(ok.shape, {0, 0, 1}).shape).empty());

    std::get<Line2>(loop[1].curve).start.x += 0.5;  // a real gap
    const auto gap = k->makeFace({loop, {}}, kGround);
    CHECK_FALSE(gap.ok());
    REQUIRE(gap.issues.size() == 1);
    CHECK(gap.issues[0].code == "kernel.face.outline");
    CHECK(gap.issues[0].message.find("isn't closed") != std::string::npos);
}

TEST_CASE("faces and extrudes that can't be made say why", "[kernel][occt][extrude]") {
    auto k = sb::kernel::makeOcctKernel();
    CHECK(k->makeFace({}, kGround).issues.at(0).code == "kernel.face.outline");
    const Loop2 dot{Edge2{Line2{{1, 1}, {1, 1}}}, Edge2{Line2{{1, 1}, {1, 1}}}};
    CHECK(k->makeFace({dot, {}}, kGround).issues.at(0).message.find("no length") != std::string::npos);
    const Plane skew{{0, 0, 0}, {1, 0, 0}, {1, 1, 0}};  // not square
    CHECK(k->makeFace({rectangle(0, 0, 1, 1), {}}, skew).issues.at(0).code == "kernel.face.plane");
    const auto face = k->makeFace({rectangle(0, 0, 10, 10), {}}, kGround);
    CHECK(k->extrude(face.shape, {0, 0, 0}).issues.at(0).code == "kernel.extrude.distance");
    CHECK(k->extrude(face.shape, {5, 0, 0}).issues.at(0).code ==
          "kernel.extrude.direction");  // along the face
    const auto box = k->makeBox({0, 0, 0}, 1, 1, 1);
    CHECK(k->extrude(box.shape, {0, 0, 1}).issues.at(0).code == "kernel.extrude.input");  // not a face
}

TEST_CASE("extruding the same face twice gives the same solid", "[kernel][occt][extrude]") {
    auto k = sb::kernel::makeOcctKernel();
    const Profile2 plate{rectangle(0, 0, 40, 20), {Loop2{Edge2{Circle2{{10, 10}, 4}, true}}}};
    auto make = [&] { return k->extrude(k->makeFace(plate, kGround).shape, {0, 0, 5}).shape; };
    const auto a = make(), b = make();
    const auto ma = k->massProps(a), mb = k->massProps(b);
    CHECK(ma.volume == mb.volume);  // exactly
    CHECK(ma.area == mb.area);
    CHECK(ma.centerOfMass.x == mb.centerOfMass.x);
    const auto ta = k->topology(a), tb = k->topology(b);
    CHECK(ta.faces == tb.faces);
    CHECK(ta.edges == tb.edges);
    const auto meshA = k->tessellate(a, {}), meshB = k->tessellate(b, {});
    CHECK(meshA.triangles.size() == meshB.triangles.size());
    CHECK_FALSE(meshA.triangles.empty());  // and it meshes, for the viewer and STL
}

TEST_CASE("a spline arch closed by a line extrudes to the area under the curve",
          "[kernel][occt][extrude][spline]") {
    auto k = sb::kernel::makeOcctKernel();
    // A cubic Bezier from (0, 0) up through poles (0, 30) and (40, 30) to (40, 0):
    // the area under it is 3/5 of the 40 x 30 box, 720 mm^2. Closed by the line back.
    const Loop2 arch{Edge2{Spline2{{{0, 0}, {0, 30}, {40, 30}, {40, 0}}, {}, 3, false}, true},
                     Edge2{Line2{{0, 0}, {40, 0}}}};
    const auto face = k->makeFace({arch, {}}, kGround);
    REQUIRE(face.ok());
    const auto solid = k->extrude(face.shape, {0, 0, 5});
    REQUIRE(solid.ok());
    CHECK(k->massProps(solid.shape).volume == Approx(720 * 5).epsilon(1e-9));
    const auto b = k->bounds(solid.shape);
    CHECK(b.max.y == Approx(22.5).margin(1e-6));  // the Bezier's top: 3/4 of the poles' height
    CHECK(b.max.x == Approx(40).margin(1e-6));
    CHECK(k->topology(solid.shape).faces == 4);  // top, bottom, the curved side, the flat side
    CHECK(k->validate(solid.shape).empty());
}

TEST_CASE("a closed spline extrudes on its own, and as a hole", "[kernel][occt][extrude][spline]") {
    auto k = sb::kernel::makeOcctKernel();
    // A uniform cubic B-spline round a 20 x 20 square: a rounded square.
    const Spline2 round{{{-10, -10}, {10, -10}, {10, 10}, {-10, 10}}, {}, 3, true};
    const auto disc = k->extrude(k->makeFace({{Edge2{round}}, {}}, kGround).shape, {0, 0, 2});
    REQUIRE(disc.ok());
    const double area = k->massProps(disc.shape).volume / 2;
    // Its x reaches 440/48 = 9.17 mm at most (see the sketch tests), so it's
    // between the 13.3 x 13.3 square of its knot points and the 18.3 x 18.3 box.
    CHECK(area > 13.3 * 13.3);
    CHECK(area < 18.34 * 18.34);
    CHECK(k->bounds(disc.shape).max.x == Approx(440.0 / 48).margin(1e-6));
    CHECK(k->validate(disc.shape).empty());
    // As a hole (clockwise) in a 40 x 40 plate.
    const Profile2 plate{rectangle(-20, -20, 40, 40), {Loop2{Edge2{round, true}}}};
    const auto holed = k->extrude(k->makeFace(plate, kGround).shape, {0, 0, 2});
    REQUIRE(holed.ok());
    CHECK(k->massProps(holed.shape).volume == Approx((1600 - area) * 2).epsilon(1e-9));
    CHECK(k->validate(holed.shape).empty());
}

TEST_CASE("surface areas of spline walls are right: kinks, weights and seams", "[kernel][occt][spline]") {
    // Each wall's area is its curve's length times the height, so a solid's surface
    // is 2 x its section's area + its outline's length x the height.
    auto k = sb::kernel::makeOcctKernel();
    auto surface = [&](const Loop2& loop, double height) {
        const auto solid = k->extrude(k->makeFace({loop, {}}, kGround).shape, {0, 0, height});
        REQUIRE(solid.ok());
        return k->massProps(solid.shape).area;
    };
    // Degree 1: straight pieces with corners, all in one B-spline. Exact by arithmetic:
    // OCCT's own measure was 4.35 mm^2 (0.2%) off, missing the corners.
    const std::vector<Point2> zig{{0, 0}, {10, 20}, {25, 15}, {40, 30}, {50, 0}};
    double length = 50, area = 0;  // the closing line, and the shoelace sum
    for (std::size_t i = 0; i + 1 < zig.size(); ++i)
        length += std::hypot(zig[i + 1].x - zig[i].x, zig[i + 1].y - zig[i].y);
    for (std::size_t i = 0; i < zig.size(); ++i) {
        const auto& a = zig[i];
        const auto& b = zig[(i + 1) % zig.size()];
        area += (a.x * b.y - b.x * a.y) / 2;
    }
    const Loop2 zigzag{Edge2{Spline2{zig, {}, 1, false}}, Edge2{Line2{{50, 0}, {0, 0}}}};
    CHECK(surface(zigzag, 4) == Approx(2 * std::abs(area) + length * 4).epsilon(1e-9));
    // Weighted (rational): its length, 77.271424561 mm, worked out independently
    // (adaptive integration, and a million-piece polyline). OCCT alone was 1e-4 off.
    const Loop2 weighted{Edge2{Spline2{{{0, 0}, {0, 30}, {40, 30}, {40, 0}}, {1, 3, 3, 1}, 3, false}},
                         Edge2{Line2{{40, 0}, {0, 0}}}};
    const auto solid = k->extrude(k->makeFace({weighted, {}}, kGround).shape, {0, 0, 5});
    const double section = k->massProps(solid.shape).volume / 5;
    CHECK(k->massProps(solid.shape).area == Approx(2 * section + (40 + 77.27142456098656) * 5).epsilon(1e-9));
    // A closed spline's wall has a seam (an edge on it twice): length 58.411469733 mm,
    // worked out the same way.
    const Spline2 round{{{-10, -10}, {10, -10}, {10, 10}, {-10, 10}}, {}, 3, true};
    CHECK(surface(Loop2{Edge2{round}}, 2) == Approx(2 * 2440.0 / 9 + 58.41146973333846 * 2).epsilon(1e-9));
}

TEST_CASE("weights pull a spline edge; splines that can't be made say why",
          "[kernel][occt][extrude][spline]") {
    auto k = sb::kernel::makeOcctKernel();
    auto arch = [](std::vector<double> weights) {
        return Loop2{Edge2{Spline2{{{0, 0}, {0, 30}, {40, 30}, {40, 0}}, std::move(weights), 3, false}, true},
                     Edge2{Line2{{0, 0}, {40, 0}}}};
    };
    const auto plain = k->massProps(k->extrude(k->makeFace({arch({}), {}}, kGround).shape, {0, 0, 1}).shape);
    const auto pulled =
        k->massProps(k->extrude(k->makeFace({arch({1, 3, 3, 1}), {}}, kGround).shape, {0, 0, 1}).shape);
    CHECK(pulled.volume > plain.volume);  // pulled up towards the top poles
    // Too few poles for its degree, and a closed spline among other edges.
    const Loop2 few{Edge2{Spline2{{{0, 0}, {0, 30}, {40, 0}}, {}, 3, false}, true},
                    Edge2{Line2{{0, 0}, {40, 0}}}};
    const auto bad = k->makeFace({few, {}}, kGround);
    REQUIRE_FALSE(bad.ok());
    CHECK(bad.issues[0].code == "kernel.face.outline");
    CHECK(bad.issues[0].message.find("degree") != std::string::npos);
    const Loop2 mixed{Edge2{Spline2{{{0, 0}, {10, 0}, {10, 10}, {0, 10}}, {}, 3, true}},
                      Edge2{Line2{{0, 0}, {1, 0}}}};
    CHECK(k->makeFace({mixed, {}}, kGround).issues.at(0).message.find("on its own") != std::string::npos);
}

// --- Sweep --------------------------------------------------------------------------

namespace {

// Standing up, facing the front: plane x is x, plane y is z.
const Plane kFront{{0, 0, 0}, {1, 0, 0}, {0, 0, 1}};

// Up 20 mm from the origin, a quarter turn of radius 10 over to the right, then
// 15 mm along x: 20 + 5 pi + 15 mm long.
SweepPath bentPath() {
    return {kFront,
            {Edge2{Line2{{0, 0}, {0, 20}}}, Edge2{Arc2{{10, 20}, 10, kPi / 2, kPi}, true},
             Edge2{Line2{{10, 30}, {25, 30}}}},
            false};
}

}  // namespace

TEST_CASE("a circle swept along a bent path makes a bent rod", "[kernel][occt][sweep]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto disc = k->makeFace({Loop2{Edge2{Circle2{{0, 0}, 2}}}, {}}, kGround);
    REQUIRE(disc.ok());
    const auto rod = k->sweep(disc.shape, bentPath());
    REQUIRE(rod.ok());
    CHECK(k->validate(rod.shape).empty());
    // Its volume is the circle's area times the path's length (Pappus: the radius
    // is less than the arc's).
    CHECK(k->massProps(rod.shape).volume == Approx(kPi * 4 * (20 + 5 * kPi + 15)).epsilon(1e-6));
    // It ends at x = 25, around z = 30.
    const auto b = k->bounds(rod.shape);
    CHECK(b.max.x == Approx(25).margin(1e-6));
    CHECK(b.max.z == Approx(32).margin(1e-6));
    CHECK(b.min.z == Approx(0).margin(1e-6));
    // A side for each piece of the path, from the circle, and the two ends.
    REQUIRE(rod.history.faces.size() == k->elements(rod.shape).faces.size());
    std::set<int> pieces;
    int starts = 0, ends = 0;
    for (const auto& from : rod.history.faces) {
        REQUIRE_FALSE(from.empty());
        if (from[0].kind == OriginKind::Start) {
            ++starts;
        } else if (from[0].kind == OriginKind::End) {
            ++ends;
        } else {
            REQUIRE(from.size() == 2);
            CHECK(from[0].kind == OriginKind::Edge);
            CHECK(from[0].index == 0);  // the circle
            CHECK(from[1].kind == OriginKind::Path);
            CHECK(from[1].input == 1);
            pieces.insert(from[1].index);
        }
    }
    CHECK(pieces == std::set<int>{0, 1, 2});
    CHECK(starts == 1);
    CHECK(ends == 1);
}

TEST_CASE("a square with a hole swept round a circle makes a ring with no ends", "[kernel][occt][sweep]") {
    auto k = sb::kernel::makeOcctKernel();
    // A 4 mm square with a 2 mm square hole, on the front plane, 20 mm from the z axis;
    // swept round a circle of radius 20 on the ground.
    const Loop2 hole{Edge2{Line2{{19, -1}, {19, 1}}}, Edge2{Line2{{19, 1}, {21, 1}}},
                     Edge2{Line2{{21, 1}, {21, -1}}}, Edge2{Line2{{21, -1}, {19, -1}}}};
    const auto face = k->makeFace({rectangle(18, -2, 4, 4), {hole}}, kFront);
    REQUIRE(face.ok());
    const auto ring = k->sweep(face.shape, {kGround, {Edge2{Circle2{{0, 0}, 20}}}, true});
    REQUIRE(ring.ok());
    CHECK(k->validate(ring.shape).empty());
    CHECK(k->massProps(ring.shape).volume == Approx((16 - 4) * 2 * kPi * 20).epsilon(1e-6));
    for (const auto& from : ring.history.faces) {
        REQUIRE(from.size() == 2);
        CHECK(from[1].kind == OriginKind::Path);
    }
    CHECK(ring.history.faces.size() == 8);  // 4 outside, 4 inside
}

TEST_CASE("sweeps that can't be made say why", "[kernel][occt][sweep]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto disc = k->makeFace({Loop2{Edge2{Circle2{{0, 0}, 2}}}, {}}, kGround);
    // A path that starts away from the shape's plane.
    auto above = bentPath();
    above.plane.origin = {0, 0, 5};
    CHECK(k->sweep(disc.shape, above).issues.at(0).code == "kernel.sweep.start");
    // One that runs along the shape's flat side.
    const SweepPath flat{kGround, {Edge2{Line2{{0, 0}, {20, 0}}}}, false};
    CHECK(k->sweep(disc.shape, flat).issues.at(0).code == "kernel.sweep.along");
    // One with a gap.
    const SweepPath gap{kFront, {Edge2{Line2{{0, 0}, {0, 10}}}, Edge2{Line2{{0, 12}, {0, 20}}}}, false};
    const auto apart = k->sweep(disc.shape, gap);
    REQUIRE_FALSE(apart.ok());
    CHECK(apart.issues.at(0).code == "kernel.sweep.path");
    CHECK(apart.issues.at(0).message.find("Join their ends") != std::string::npos);
    // No path, and not a face.
    CHECK(k->sweep(disc.shape, SweepPath{}).issues.at(0).code == "kernel.sweep.path");
    CHECK(k->sweep(k->makeBox({0, 0, 0}, 1, 1, 1).shape, bentPath()).issues.at(0).code ==
          "kernel.sweep.input");
    // A bend tighter than the shape is wide folds over itself.
    const auto wide = k->makeFace({rectangle(-8, -8, 16, 16), {}}, kGround);
    const SweepPath tight{kFront,
                          {Edge2{Line2{{0, 0}, {0, 10}}}, Edge2{Arc2{{2, 10}, 2, kPi / 2, kPi}, true},
                           Edge2{Line2{{2, 12}, {20, 12}}}},
                          false};
    CHECK(k->sweep(wide.shape, tight).issues.at(0).code == "kernel.sweep.folds");
}

// --- Helix --------------------------------------------------------------------------

TEST_CASE("a circle swept along a helix makes a spring", "[kernel][occt][helix]") {
    auto k = sb::kernel::makeOcctKernel();
    // A circle of radius 1 on the front plane, 10 mm out from the z axis.
    const auto wire = k->makeFace({Loop2{Edge2{Circle2{{10, 0}, 1}}}, {}}, kFront);
    REQUIRE(wire.ok());
    const auto spring = k->sweepHelix(wire.shape, Helix{{0, 0, 0}, {0, 0, 1}, 5, 3, false});
    REQUIRE(spring.ok());
    CHECK(k->validate(spring.shape).empty());
    // Its area, times 2 pi times its middle's distance from the axis, times the turns.
    CHECK(k->massProps(spring.shape).volume == Approx(kPi * 1 * 2 * kPi * 10 * 3).epsilon(1e-4));
    const auto b = k->bounds(spring.shape);
    CHECK(b.min.z == Approx(-1).margin(1e-3));
    CHECK(b.max.z == Approx(16).margin(1e-3));
    CHECK(b.max.x == Approx(11).margin(1e-3));
    // The sides come from the circle, along the helix; and its two ends.
    int sides = 0, ends = 0;
    for (const auto& from : spring.history.faces) {
        REQUIRE_FALSE(from.empty());
        if (from[0].kind == OriginKind::Edge) {
            ++sides;
            REQUIRE(from.size() == 2);
            CHECK(from[1].kind == OriginKind::Path);
        } else {
            ++ends;
        }
    }
    CHECK(sides >= 1);
    CHECK(ends == 2);
}

TEST_CASE("a helix turns the right-hand way unless it's left-handed", "[kernel][occt][helix]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto wire = k->makeFace({Loop2{Edge2{Circle2{{10, 0}, 1}}}, {}}, kFront);
    // A quarter turn about +z: the right-hand way takes +x towards +y.
    for (const bool left : {false, true}) {
        const auto quarter = k->sweepHelix(wire.shape, Helix{{0, 0, 0}, {0, 0, 1}, 8, 0.25, left});
        REQUIRE(quarter.ok());
        const auto b = k->bounds(quarter.shape);
        if (left) {
            CHECK(b.min.y == Approx(-11).margin(1e-3));
            CHECK(b.max.y == Approx(0).margin(1e-3));  // it starts flat in y = 0
        } else {
            CHECK(b.max.y == Approx(11).margin(1e-3));
            CHECK(b.min.y == Approx(0).margin(1e-3));
        }
        CHECK(b.max.z == Approx(2 + 1).margin(1e-3));  // a quarter of the 8 mm pitch, plus the radius
    }
}

TEST_CASE("a triangle beside an axis swept along a helix makes a thread's ridge", "[kernel][occt][helix]") {
    auto k = sb::kernel::makeOcctKernel();
    // A triangle 1 mm deep and 1.6 mm tall, on a 5 mm rod's surface; pitch 2 mm, 4 turns.
    const Loop2 tooth{Edge2{Line2{{5, 0}, {6, 0.8}}}, Edge2{Line2{{6, 0.8}, {5, 1.6}}},
                      Edge2{Line2{{5, 1.6}, {5, 0}}}};
    const auto face = k->makeFace({tooth, {}}, kFront);
    REQUIRE(face.ok());
    const auto ridge = k->sweepHelix(face.shape, Helix{{0, 0, 0}, {0, 0, 1}, 2, 4, false});
    REQUIRE(ridge.ok());
    CHECK(k->validate(ridge.shape).empty());
    // Area 0.8 mm^2, its middle 5 + 1/3 mm out.
    CHECK(k->massProps(ridge.shape).volume == Approx(0.8 * 2 * kPi * (5 + 1.0 / 3) * 4).epsilon(1e-4));
}

TEST_CASE("helix sweeps that can't be made say why", "[kernel][occt][helix]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto wire = k->makeFace({Loop2{Edge2{Circle2{{10, 0}, 1}}}, {}}, kFront);
    const auto code = [&](const sb::kernel::ShapeHandle& f, Helix h) {
        const auto r = k->sweepHelix(f, h);
        REQUIRE_FALSE(r.ok());
        return r.issues.at(0).code;
    };
    CHECK(code(wire.shape, Helix{{0, 0, 0}, {0, 0, 1}, 1.5, 3, false}) == "kernel.helix.coils");  // 2 mm tall
    CHECK(code(wire.shape, Helix{{0, 0, 0}, {0, 1, 0}, 5, 3, false}) ==
          "kernel.helix.axis");  // not in its plane
    CHECK(code(wire.shape, Helix{{0, 0, 0}, {0, 0, 0}, 5, 3, false}) == "kernel.helix.axis");
    CHECK(code(wire.shape, Helix{{0, 0, 0}, {0, 0, 1}, 0, 3, false}) == "kernel.helix.pitch");
    CHECK(code(wire.shape, Helix{{0, 0, 0}, {0, 0, 1}, 5, 0, false}) == "kernel.helix.turns");
    CHECK(code(wire.shape, Helix{{10, 0, 0}, {0, 0, 1}, 5, 3, false}) == "kernel.helix.crosses");
    const Loop2 hole{Edge2{Circle2{{10, 0}, 0.5}, true}};
    const auto ring = k->makeFace({Loop2{Edge2{Circle2{{10, 0}, 1}}}, {hole}}, kFront);
    REQUIRE(ring.ok());
    CHECK(code(ring.shape, Helix{{0, 0, 0}, {0, 0, 1}, 5, 3, false}) == "kernel.helix.holes");
}

// --- Revolve ------------------------------------------------------------------------

TEST_CASE("a rectangle beside an axis turns into a tube, or part of one", "[kernel][occt][revolve]") {
    auto k = sb::kernel::makeOcctKernel();
    // x 10 to 15, y 0 to 20, about the y axis.
    const auto face = k->makeFace({rectangle(10, 0, 5, 20), {}}, kGround);
    REQUIRE(face.ok());

    SECTION("a full turn has no ends; each side face comes from an edge") {
        const auto tube = k->revolve(face.shape, {0, 0, 0}, {0, 1, 0}, 2 * kPi);
        REQUIRE(tube.ok());
        CHECK(k->validate(tube.shape).empty());
        CHECK(k->massProps(tube.shape).volume == Approx(kPi * (225 - 100) * 20));
        const auto parts = k->elements(tube.shape);
        REQUIRE(parts.faces.size() == 4);
        REQUIRE(tube.history.faces.size() == 4);
        std::set<int> edges;
        for (const auto& from : tube.history.faces) {
            REQUIRE(from.size() == 1);
            CHECK(from[0].kind == OriginKind::Edge);
            edges.insert(from[0].index);
        }
        CHECK(edges.size() == 4);  // one face per edge of the rectangle
    }
    SECTION("its flat faces face out of it, so a sketch on one faces out too") {
        // Found by the thumb wheel reference part: OCCT makes a revolve's flat faces
        // on left-handed planes, whose normal is the opposite of the plane's axis.
        const auto tube = k->revolve(face.shape, {0, 0, 0}, {0, 1, 0}, 2 * kPi);
        REQUIRE(tube.ok());
        int flat = 0;
        for (const auto& f : k->elements(tube.shape).faces) {
            if (f.geom != GeomKind::Plane) continue;
            ++flat;
            // The ring's two flat faces are at y = 0 (the bottom) and y = 20 (the top).
            CHECK(f.direction.y == Approx(f.center.y < 10 ? -1.0 : 1.0));
        }
        CHECK(flat == 2);
    }
    SECTION("less than a full turn has a start and an end") {
        const auto part = k->revolve(face.shape, {0, 0, 0}, {0, 1, 0}, kPi / 2);
        REQUIRE(part.ok());
        CHECK(k->massProps(part.shape).volume == Approx(100 * 12.5 * kPi / 2));  // area x path of its middle
        int starts = 0, ends = 0;
        for (const auto& from : part.history.faces) {
            REQUIRE(from.size() == 1);
            starts += from[0].kind == OriginKind::Start;
            ends += from[0].kind == OriginKind::End;
        }
        CHECK(starts == 1);
        CHECK(ends == 1);
        // The right-hand way about +y takes +x toward -z.
        const auto b = k->bounds(part.shape);
        CHECK(b.min.z == Approx(-15).margin(1e-6));
        CHECK(b.max.z == Approx(0).margin(1e-6));
    }
}

TEST_CASE("an edge on the axis makes no face: a half disc turns into a ball", "[kernel][occt][revolve]") {
    auto k = sb::kernel::makeOcctKernel();
    const Loop2 half{Edge2{Arc2{{0, 0}, 10, -kPi / 2, kPi / 2}}, Edge2{Line2{{0, 10}, {0, -10}}}};
    const auto ball = k->revolve(k->makeFace({half, {}}, kGround).shape, {0, 0, 0}, {0, 1, 0}, 2 * kPi);
    REQUIRE(ball.ok());
    CHECK(k->massProps(ball.shape).volume == Approx(4.0 / 3 * kPi * 1000));
    REQUIRE(ball.history.faces.size() == 1);
    REQUIRE(ball.history.faces[0].size() == 1);
    CHECK(ball.history.faces[0][0].index == 0);  // from the arc
}

TEST_CASE("revolves that can't be made say why", "[kernel][occt][revolve]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto face = k->makeFace({rectangle(-5, 0, 10, 10), {}}, kGround);
    const auto crosses = k->revolve(face.shape, {0, 0, 0}, {0, 1, 0}, 2 * kPi);
    REQUIRE_FALSE(crosses.ok());
    CHECK(crosses.issues[0].code == "kernel.revolve.crosses");
    CHECK(crosses.issues[0].message.find("all on one side of the line") != std::string::npos);
    const auto beside = k->makeFace({rectangle(10, 0, 5, 5), {}}, kGround);
    CHECK(k->revolve(beside.shape, {0, 0, 0}, {0, 0, 0}, kPi).issues.at(0).code == "kernel.revolve.axis");
    CHECK(k->revolve(beside.shape, {0, 0, 0}, {0, 0, 1}, kPi).issues.at(0).code ==
          "kernel.revolve.axis");  // not in the face's plane
    CHECK(k->revolve(beside.shape, {0, 0, 3}, {0, 1, 0}, kPi).issues.at(0).code ==
          "kernel.revolve.axis");  // beside the plane
    CHECK(k->revolve(beside.shape, {0, 0, 0}, {0, 1, 0}, 0).issues.at(0).code == "kernel.revolve.angle");
    CHECK(k->revolve(beside.shape, {0, 0, 0}, {0, 1, 0}, 7).issues.at(0).code == "kernel.revolve.angle");
    const auto box = k->makeBox({0, 0, 0}, 1, 1, 1);
    CHECK(k->revolve(box.shape, {0, 0, 0}, {0, 1, 0}, kPi).issues.at(0).code == "kernel.revolve.input");
    // Touching the axis is fine: a rectangle along it turns into a solid cylinder.
    const auto rod =
        k->revolve(k->makeFace({rectangle(0, 0, 5, 10), {}}, kGround).shape, {0, 0, 0}, {0, 1, 0}, 2 * kPi);
    REQUIRE(rod.ok());
    CHECK(k->massProps(rod.shape).volume == Approx(kPi * 25 * 10));
}

TEST_CASE("turning the same face twice gives the same solid", "[kernel][occt][revolve]") {
    auto k = sb::kernel::makeOcctKernel();
    auto make = [&] {
        return k->revolve(k->makeFace({rectangle(10, 0, 5, 20), {}}, kGround).shape, {0, 0, 0}, {0, 1, 0}, 2)
            .shape;
    };
    const auto a = make(), b = make();
    CHECK(k->massProps(a).volume == k->massProps(b).volume);  // exactly
    CHECK(k->massProps(a).area == k->massProps(b).area);
    CHECK(k->topology(a).edges == k->topology(b).edges);
}

// --- Mirror -------------------------------------------------------------------------

TEST_CASE("mirror reflects a copy across a plane", "[kernel][occt][mirror]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto box = k->makeBox({0, 0, 0}, 10, 20, 30);
    // Across the plane x = -5: x 0 to 10 lands on -20 to -10.
    const auto m = k->mirror(box.shape, {-5, 0, 0}, {2, 0, 0});  // the normal's length doesn't matter
    REQUIRE(m.ok());
    CHECK(k->validate(m.shape).empty());
    CHECK(k->massProps(m.shape).volume == Approx(6000));  // a solid, not turned inside out
    const auto b = k->bounds(m.shape);
    CHECK(b.min.x == Approx(-20).margin(1e-6));
    CHECK(b.max.x == Approx(-10).margin(1e-6));
    CHECK(b.max.z == Approx(30).margin(1e-6));
    // Each face comes from a face of the box.
    REQUIRE(m.history.faces.size() == 6);
    for (const auto& from : m.history.faces) {
        REQUIRE(from.size() == 1);
        CHECK(from[0].kind == OriginKind::Face);
    }
    CHECK(k->massProps(box.shape).volume == Approx(6000));  // the box is unchanged
}

TEST_CASE("mirror turns a left-hand shape into a right-hand one", "[kernel][occt][mirror]") {
    auto k = sb::kernel::makeOcctKernel();
    // A wedge leaning toward +x, mirrored across x = 0, leans toward -x; joined, they make a roof.
    const Loop2 wedge{Edge2{Line2{{0, 0}, {10, 0}}}, Edge2{Line2{{10, 0}, {0, 5}}},
                      Edge2{Line2{{0, 5}, {0, 0}}}};
    const auto prism = k->extrude(k->makeFace({wedge, {}}, kGround).shape, {0, 0, 4});
    const auto image = k->mirror(prism.shape, {0, 0, 0}, {1, 0, 0});
    REQUIRE(image.ok());
    CHECK(k->massProps(image.shape).centerOfMass.x == Approx(-10.0 / 3));  // a third of the way in
    const auto roof = k->boolean(sb::kernel::BoolOp::Union, prism.shape, image.shape);
    REQUIRE(roof.ok());
    CHECK(k->massProps(roof.shape).volume == Approx(200));
    CHECK(k->topology(roof.shape).solids == 1);
    CHECK(k->mirror(prism.shape, {0, 0, 0}, {0, 0, 0}).issues.at(0).code == "kernel.mirror.plane");
}

// --- Shell --------------------------------------------------------------------------

namespace {
// The number of a shape's face that faces `d`, the one farthest along it.
int faceFacing(sb::kernel::IKernel& k, const sb::kernel::ShapeHandle& s, sb::kernel::Vec3 d) {
    const auto parts = k.elements(s);
    int best = -1;
    double far = -1e300;
    for (std::size_t i = 0; i < parts.faces.size(); ++i) {
        const auto& f = parts.faces[i];
        const double along = f.center.x * d.x + f.center.y * d.y + f.center.z * d.z;
        if (f.direction.x * d.x + f.direction.y * d.y + f.direction.z * d.z > 0.999 && along > far) {
            best = static_cast<int>(i);
            far = along;
        }
    }
    return best;
}
}  // namespace

TEST_CASE("shell hollows a box out, leaving its top open", "[kernel][occt][shell]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto box = k->makeBox({0, 0, 0}, 40, 20, 10);
    const int top = faceFacing(*k, box.shape, {0, 0, 1});
    const auto tray = k->shell(box.shape, {top}, 2);
    REQUIRE(tray.ok());
    CHECK(k->validate(tray.shape).empty());
    // The inside is 36 x 16 x 8: the walls and floor are 2 mm.
    CHECK(k->massProps(tray.shape).volume == Approx(8000 - 36 * 16 * 8));
    const auto b = k->bounds(tray.shape);
    CHECK(b.max.x == Approx(40).margin(1e-6));  // the outside stays the same
    CHECK(b.max.z == Approx(10).margin(1e-6));
    // Faces: five outside, five inside walls, and the rim round the top.
    const auto parts = k->elements(tray.shape);
    REQUIRE(tray.history.faces.size() == parts.faces.size());
    int outside = 0, inside = 0, other = 0;
    for (std::size_t i = 0; i < parts.faces.size(); ++i) {
        const auto& from = tray.history.faces[i];
        INFO("face " << i << " at " << parts.faces[i].center.x << "," << parts.faces[i].center.y << ","
                     << parts.faces[i].center.z << " origins " << from.size()
                     << (from.empty() ? -1 : static_cast<int>(from[0].kind)));
        if (from.size() == 1 && from[0].kind == OriginKind::Face)
            ++outside;
        else if (from.size() == 1 && from[0].kind == OriginKind::Inside)
            ++inside;
        else
            ++other;
    }
    CHECK(parts.faces.size() == 11);
    CHECK(outside == 6);
    CHECK(inside == 5);
    CHECK(other == 0);
}

TEST_CASE("shell makes a cup from a cylinder, and says when it can't", "[kernel][occt][shell]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto rod = k->makeCylinder({0, 0, 0}, {0, 0, 1}, 20, 50);
    const auto cup = k->shell(rod.shape, {faceFacing(*k, rod.shape, {0, 0, 1})}, 3);
    REQUIRE(cup.ok());
    CHECK(k->validate(cup.shape).empty());
    CHECK(k->massProps(cup.shape).volume == Approx(kPi * (400 * 50 - 17 * 17 * 47)));
    // Open at both ends: a tube.
    const auto tube =
        k->shell(rod.shape, {faceFacing(*k, rod.shape, {0, 0, 1}), faceFacing(*k, rod.shape, {0, 0, -1})}, 3);
    REQUIRE(tube.ok());
    CHECK(k->massProps(tube.shape).volume == Approx(kPi * (400 - 289) * 50));

    CHECK(k->shell(rod.shape, {}, 3).issues.at(0).code == "kernel.shell.faces");
    CHECK(k->shell(rod.shape, {0}, 0).issues.at(0).code == "kernel.shell.thickness");
    CHECK(k->shell(rod.shape, {99}, 3).issues.at(0).code == "kernel.shell.face");
    const auto thick = k->shell(rod.shape, {faceFacing(*k, rod.shape, {0, 0, 1})}, 25);  // wider than it is
    REQUIRE_FALSE(thick.ok());
    CHECK(thick.issues.at(0).code == "kernel.shell.failed");
}

// --- Loft --------------------------------------------------------------------------

namespace {

// A plane level with the ground, `z` mm up.
Plane level(double z) {
    return Plane{{0, 0, z}, {1, 0, 0}, {0, 1, 0}};
}

// A hole's outline: a loop the other way round.
Loop2 hole(const Loop2& loop) {
    Loop2 out(loop.rbegin(), loop.rend());
    for (auto& e : out) e.reversed = !e.reversed;
    return out;
}

// How many of a result's faces come from a kind of origin.
int facesFrom(const OpResult& r, OriginKind kind) {
    int n = 0;
    for (const auto& from : r.history.faces)
        if (!from.empty() && from[0].kind == kind) ++n;
    return n;
}

}  // namespace

TEST_CASE("a straight loft between two squares makes a frustum", "[kernel][occt][loft]") {
    auto k = sb::kernel::makeOcctKernel();
    // 20 mm square on the ground, 10 mm square 30 mm up, both centered.
    const auto big = k->makeFace({rectangle(-10, -10, 20, 20), {}}, level(0));
    const auto small = k->makeFace({rectangle(-5, -5, 10, 10), {}}, level(30));
    const auto loft = k->loft({{big.shape, {}}, {small.shape, {}}}, true);
    REQUIRE(loft.ok());
    CHECK(k->validate(loft.shape).empty());
    // h / 3 (A1 + A2 + sqrt(A1 A2)) = 10 (400 + 100 + 200).
    CHECK(k->massProps(loft.shape).volume == Approx(7000).epsilon(1e-6));
    const auto b = k->bounds(loft.shape);
    CHECK(b.min.x == Approx(-10).margin(1e-6));
    CHECK(b.max.z == Approx(30).margin(1e-6));
    // Four sides, each from an edge of the first square; and the two ends.
    REQUIRE(loft.history.faces.size() == 6);
    CHECK(facesFrom(loft, OriginKind::Section) == 4);
    CHECK(facesFrom(loft, OriginKind::Start) == 1);
    CHECK(facesFrom(loft, OriginKind::End) == 1);
    std::set<int> edges;
    for (const auto& from : loft.history.faces) {
        if (from.empty() || from[0].kind != OriginKind::Section) continue;
        REQUIRE(from.size() == 2);
        CHECK(from[0].index == 0);
        CHECK(from[1].kind == OriginKind::Edge);
        edges.insert(from[1].index);
    }
    CHECK(edges.size() == 4);
}

TEST_CASE("a loft through three circles: straight is two frustums, smooth bulges out",
          "[kernel][occt][loft]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto c = [&](double r, double z) {
        return k->makeFace({Loop2{Edge2{Circle2{{0, 0}, r}}}, {}}, level(z));
    };
    const std::vector<LoftSection> s{{c(10, 0).shape, {}}, {c(5, 15).shape, {}}, {c(10, 30).shape, {}}};
    const auto straight = k->loft(s, true);
    REQUIRE(straight.ok());
    CHECK(k->validate(straight.shape).empty());
    // Two frustums: 2 x pi h / 3 (R^2 + R r + r^2), h = 15.
    const double frusta = 2 * kPi * 15 / 3 * (100 + 50 + 25);
    CHECK(k->massProps(straight.shape).volume == Approx(frusta).epsilon(1e-6));
    // Its sides: from the bottom circle up, and from the middle one up.
    std::set<int> from;
    for (const auto& o : straight.history.faces)
        if (!o.empty() && o[0].kind == OriginKind::Section) from.insert(o[0].index);
    CHECK(from == std::set<int>{0, 1});

    const auto smooth = k->loft(s, false);
    REQUIRE(smooth.ok());
    CHECK(k->validate(smooth.shape).empty());
    // A smooth curve through the same radii, 10, 5 and 10 mm: the parabola
    // r = 5 + 5 u^2, u from -1 to 1 over the 30 mm. Turned round, that's
    // pi x 15 x integral of (5 + 5 u^2)^2 du = pi x 1400 mm^3: thinner than the
    // straight one, which bends at the waist instead of curving into it.
    CHECK(k->massProps(smooth.shape).volume == Approx(kPi * 1400).epsilon(1e-6));
    CHECK(k->bounds(smooth.shape).max.x == Approx(10).margin(1e-3));
    for (const auto& o : smooth.history.faces)
        if (!o.empty() && o[0].kind == OriginKind::Section) CHECK(o[0].index == 0);
    CHECK(facesFrom(smooth, OriginKind::Section) >= 1);
}

TEST_CASE("a loft from a square to a point makes a pyramid", "[kernel][occt][loft]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto base = k->makeFace({rectangle(-10, -10, 20, 20), {}}, level(0));
    const auto pyramid = k->loft({{base.shape, {}}, {{}, {0, 0, 30}}}, true);
    REQUIRE(pyramid.ok());
    CHECK(k->validate(pyramid.shape).empty());
    CHECK(k->massProps(pyramid.shape).volume == Approx(400.0 * 30 / 3).epsilon(1e-6));
    CHECK(facesFrom(pyramid, OriginKind::Section) == 4);
    CHECK(facesFrom(pyramid, OriginKind::Start) == 1);
    // And from a point, the other way up.
    const auto top = k->makeFace({rectangle(-10, -10, 20, 20), {}}, level(30));
    const auto down = k->loft({{{}, {0, 0, 0}}, {top.shape, {}}}, true);
    REQUIRE(down.ok());
    CHECK(k->massProps(down.shape).volume == Approx(4000).epsilon(1e-6));
    CHECK(facesFrom(down, OriginKind::Section) == 4);
}

TEST_CASE("a loft through shapes with a hole each is hollow", "[kernel][occt][loft]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto bottom =
        k->makeFace({rectangle(-10, -10, 20, 20), {hole(rectangle(-5, -5, 10, 10))}}, level(0));
    const auto top = k->makeFace({rectangle(-5, -5, 10, 10), {hole(rectangle(-2, -2, 4, 4))}}, level(30));
    const auto tube = k->loft({{bottom.shape, {}}, {top.shape, {}}}, true);
    REQUIRE(tube.ok());
    CHECK(k->validate(tube.shape).empty());
    // The outside frustum (7000 mm^3) less the inside one: 10 (100 + 16 + 40).
    CHECK(k->massProps(tube.shape).volume == Approx(7000 - 1560).epsilon(1e-6));
    // Four sides outside, four inside, and the two ring-shaped ends.
    CHECK(tube.history.faces.size() == 10);
    CHECK(facesFrom(tube, OriginKind::Section) == 8);
    CHECK(facesFrom(tube, OriginKind::Start) == 1);
    CHECK(facesFrom(tube, OriginKind::End) == 1);
}

TEST_CASE("a loft from a square to a circle matches them without a twist", "[kernel][occt][loft]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto square = k->makeFace({rectangle(-10, -10, 20, 20), {}}, level(0));
    const auto round = k->makeFace({Loop2{Edge2{Circle2{{0, 0}, 8}}}, {}}, level(40));
    for (const bool straight : {true, false}) {
        const auto vase = k->loft({{square.shape, {}}, {round.shape, {}}}, straight);
        REQUIRE(vase.ok());
        CHECK(k->validate(vase.shape).empty());
        // Between a cylinder of the circle and a box of the square.
        const double v = k->massProps(vase.shape).volume;
        CHECK(v > kPi * 64 * 40);
        CHECK(v < 400 * 40);
        const auto b = k->bounds(vase.shape);
        CHECK(b.max.z == Approx(40).margin(1e-6));
        CHECK(b.max.x == Approx(10).margin(1e-3));
        // Each side of the square makes a side; one of them may be split in two
        // where the circle's seam meets it.
        std::set<int> edges;
        for (const auto& o : vase.history.faces)
            if (!o.empty() && o[0].kind == OriginKind::Section) edges.insert(o[1].index);
        CHECK(edges == std::set<int>{0, 1, 2, 3});
        CHECK(facesFrom(vase, OriginKind::Section) >= 4);
    }
}

TEST_CASE("a loft explains what's wrong", "[kernel][occt][loft]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto sq = [&](double z) { return k->makeFace({rectangle(-10, -10, 20, 20), {}}, level(z)).shape; };
    const auto holed =
        k->makeFace({rectangle(-10, -10, 20, 20), {hole(rectangle(-5, -5, 10, 10))}}, level(30));
    CHECK(k->loft({{sq(0), {}}}, true).issues.at(0).code == "kernel.loft.sections");
    CHECK(k->loft({{sq(0), {}}, {{}, {0, 0, 10}}, {sq(20), {}}}, true).issues.at(0).code ==
          "kernel.loft.point");
    CHECK(k->loft({{sq(0), {}}, {holed.shape, {}}}, true).issues.at(0).code == "kernel.loft.holes");
    CHECK(k->loft({{holed.shape, {}}, {{}, {0, 0, 60}}}, true).issues.at(0).code == "kernel.loft.holes");
    CHECK(k->loft({{sq(0), {}}, {sq(0), {}}}, true).issues.at(0).code == "kernel.loft.plane");
    // Out of order: up to 20 mm, then back down to 10 mm.
    CHECK(k->loft({{sq(0), {}}, {sq(20), {}}, {sq(10), {}}}, true).issues.at(0).code == "kernel.loft.order");
    CHECK(k->loft({{sq(0), {}}, {{}, {3, 3, 0}}}, true).issues.at(0).code == "kernel.loft.plane");
    CHECK(k->loft({{{}, {0, 0, 0}}, {{}, {0, 0, 9}}}, true).issues.at(0).code == "kernel.loft.sections");
    CHECK(k->loft({{k->makeBox({0, 0, 0}, 1, 1, 1).shape, {}}, {sq(10), {}}}, true).issues.at(0).code ==
          "kernel.loft.input");
}

TEST_CASE("a straight loft from a square to a diamond twists by an eighth of a turn",
          "[kernel][occt][loft]") {
    auto k = sb::kernel::makeOcctKernel();
    // A 20 mm square, and 30 mm above it a diamond with corners 10 mm out on the
    // axes: a square turned 45 degrees, half the area.
    const auto square = k->makeFace({rectangle(-10, -10, 20, 20), {}}, level(0));
    const Loop2 diamond{Edge2{Line2{{10, 0}, {0, 10}}}, Edge2{Line2{{0, 10}, {-10, 0}}},
                        Edge2{Line2{{-10, 0}, {0, -10}}}, Edge2{Line2{{0, -10}, {10, 0}}}};
    const auto top = k->makeFace({diamond, {}}, level(30));
    const auto twist = k->loft({{square.shape, {}}, {top.shape, {}}}, true);
    REQUIRE(twist.ok());
    CHECK(k->validate(twist.shape).empty());
    // Each corner p goes straight to a corner q, so a slice t of the way up has
    // area (1-t)^2 A1 + t^2 A2 + 2t(1-t) K, K = 1/2 sum(p_i x q_i+1 + q_i x p_i+1)
    // = 400 mm^2 here. Its volume is h (A1/3 + A2/3 + K/6) = 30 (400/3 + 200/3 + 400/6).
    CHECK(k->massProps(twist.shape).volume == Approx(8000).epsilon(1e-6));
    CHECK(facesFrom(twist, OriginKind::Section) == 4);
}

// --- Rib ---------------------------------------------------------------------------

namespace {

// An L bracket 20 mm deep (y): a base 40 x 5 mm, and an upright 5 mm thick,
// 40 mm tall. 4000 + 3500 = 7500 mm^3.
ShapeHandle bracket(IKernel& k) {
    const auto base = k.makeBox({0, 0, 0}, 40, 20, 5);
    const auto upright = k.makeBox({0, 0, 0}, 5, 20, 40);
    return k.boolean(BoolOp::Union, base.shape, upright.shape).shape;
}

// The plane through the bracket's middle, facing the front: x across, z up.
const Plane kMiddle{{0, 10, 0}, {1, 0, 0}, {0, 0, 1}};

SweepPath ribLine(Point2 from, Point2 to) {
    return {kMiddle, {Edge2{Line2{from, to}}}, false};
}

int ribFaces(const OpResult& r, OriginKind kind) {
    int n = 0;
    for (const auto& from : r.history.faces)
        if (!from.empty() && from[0].kind == kind) ++n;
    return n;
}

}  // namespace

TEST_CASE("a rib fills the corner of an L bracket under a slanted line", "[kernel][occt][rib]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto body = bracket(*k);
    REQUIRE(k->massProps(body).volume == Approx(7500));
    // From the upright's inside face, 35 mm up, to the base's top, 35 mm along:
    // a right triangle with legs of 30 mm, 4 mm thick, centered on the plane.
    const auto ribbed = k->rib(body, ribLine({5, 35}, {35, 5}), 2, 2, RibGrow::Auto);
    REQUIRE(ribbed.ok());
    CHECK(k->validate(ribbed.shape).empty());
    CHECK(k->massProps(ribbed.shape).volume == Approx(7500 + 30.0 * 30 / 2 * 4).epsilon(1e-9));
    // Its top from the line, and its two walls; the body's faces keep theirs.
    CHECK(ribFaces(ribbed, OriginKind::Path) == 1);
    CHECK(ribFaces(ribbed, OriginKind::Start) == 1);
    CHECK(ribFaces(ribbed, OriginKind::End) == 1);
    CHECK(ribFaces(ribbed, OriginKind::Face) + 3 == static_cast<int>(ribbed.history.faces.size()));
    // The front wall (End) is 2 mm out of the plane's front: it faces -y, so y = 8.
    const auto parts = k->elements(ribbed.shape);
    for (std::size_t i = 0; i < ribbed.history.faces.size(); ++i) {
        const auto& from = ribbed.history.faces[i];
        if (from.empty()) continue;
        if (from[0].kind == OriginKind::End) CHECK(parts.faces[i].center.y == Approx(8));
        if (from[0].kind == OriginKind::Start) CHECK(parts.faces[i].center.y == Approx(12));
    }
    // Going down from the upright to the base, the corner is on the line's right.
    // Growing left runs off into the air: the line has nothing to meet there.
    const auto away = k->rib(body, ribLine({5, 35}, {35, 5}), 2, 2, RibGrow::Left);
    REQUIRE_FALSE(away.issues.empty());
    CHECK(away.issues.at(0).code == "kernel.rib.reach");
    CHECK(k->rib(body, ribLine({5, 35}, {35, 5}), 2, 2, RibGrow::Right).ok());
}

TEST_CASE("a rib's wall can be to one side of its plane", "[kernel][occt][rib]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto body = bracket(*k);
    const auto front = k->rib(body, ribLine({5, 35}, {35, 5}), 4, 0, RibGrow::Auto);
    REQUIRE(front.ok());
    CHECK(k->massProps(front.shape).volume == Approx(7500 + 1800).epsilon(1e-9));
    const auto parts = k->elements(front.shape);
    for (std::size_t i = 0; i < front.history.faces.size(); ++i) {
        const auto& from = front.history.faces[i];
        if (from.empty()) continue;
        if (from[0].kind == OriginKind::Start) CHECK(parts.faces[i].center.y == Approx(10));
        if (from[0].kind == OriginKind::End) CHECK(parts.faces[i].center.y == Approx(6));
    }
}

TEST_CASE("a rib across a frame grows the smaller way, or both ways", "[kernel][occt][rib]") {
    auto k = sb::kernel::makeOcctKernel();
    // A square frame, 40 mm across with 5 mm sides, 20 mm deep: a 30 mm window.
    const auto outer = k->makeBox({0, 0, 0}, 40, 20, 40);
    const auto window = k->makeBox({5, -1, 5}, 30, 22, 30);
    const auto frame = k->boolean(BoolOp::Cut, outer.shape, window.shape).shape;
    const double v = 1600.0 * 20 - 900.0 * 20;
    // A line down the window 12 mm from its left side: 12 x 30 mm to the left, 18 x 30 to the right.
    const auto line = ribLine({17, 35}, {17, 5});
    const auto small = k->rib(frame, line, 2, 2, RibGrow::Auto);
    REQUIRE(small.ok());
    CHECK(k->massProps(small.shape).volume == Approx(v + 12.0 * 30 * 4).epsilon(1e-9));
    const auto both = k->rib(frame, line, 2, 2, RibGrow::Both);
    REQUIRE(both.ok());
    CHECK(k->validate(both.shape).empty());
    CHECK(k->massProps(both.shape).volume == Approx(v + 30.0 * 30 * 4).epsilon(1e-9));
}

TEST_CASE("a rib explains what's wrong", "[kernel][occt][rib]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto body = bracket(*k);
    // An end 10 mm above the base.
    const auto shortLine = k->rib(body, ribLine({5, 35}, {35, 15}), 2, 2, RibGrow::Auto);
    REQUIRE_FALSE(shortLine.ok());
    CHECK(shortLine.issues.at(0).code == "kernel.rib.ends");
    CHECK(shortLine.issues.at(0).message ==
          "The rib's line must touch the body at both ends, but its end is 10.00 mm away from it. Move that "
          "end "
          "onto the body.");
    // Along the base's top: nothing to fill on either side.
    CHECK(k->rib(body, ribLine({10, 5}, {35, 5}), 2, 2, RibGrow::Auto).issues.at(0).code ==
          "kernel.rib.reach");
    // No thickness; a closed line; no line.
    CHECK(k->rib(body, ribLine({5, 35}, {35, 5}), 0, 0, RibGrow::Auto).issues.at(0).code ==
          "kernel.rib.thickness");
    CHECK(k->rib(body, SweepPath{kMiddle, {Edge2{Circle2{{20, 20}, 3}}}, true}, 2, 2, RibGrow::Auto)
              .issues.at(0)
              .code == "kernel.rib.closed");
    CHECK(k->rib(body, SweepPath{kMiddle, {}, false}, 2, 2, RibGrow::Auto).issues.at(0).code ==
          "kernel.rib.line");
}

// --- Draft -------------------------------------------------------------------------

namespace {

// The faces of a shape whose outward direction is square to z: its sides.
std::vector<int> sidesOf(IKernel& k, const ShapeHandle& s) {
    std::vector<int> out;
    const auto parts = k.elements(s);
    for (std::size_t i = 0; i < parts.faces.size(); ++i)
        if (parts.faces[i].geom == GeomKind::Plane && std::abs(parts.faces[i].direction.z) < 1e-9)
            out.push_back(static_cast<int>(i));
    return out;
}

// A frustum of squares: h / 3 (A1 + A2 + sqrt(A1 A2)).
double squareFrustum(double a, double b, double h) {
    return h / 3 * (a * a + b * b + a * b);
}

}  // namespace

TEST_CASE("draft tilts a box's sides in toward the top", "[kernel][occt][draft]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto box = k->makeBox({0, 0, 0}, 40, 40, 20);
    const auto sides = sidesOf(*k, box.shape);
    REQUIRE(sides.size() == 4);
    const double angle = 3 * kPi / 180;
    const auto drafted = k->draft(box.shape, sides, {0, 0, 1}, {0, 0, 0}, angle);
    REQUIRE(drafted.ok());
    CHECK(k->validate(drafted.shape).empty());
    // The bottom stays 40 mm square; each side leans in 20 tan 3 degrees by the top.
    const double top = 40 - 2 * 20 * std::tan(angle);
    CHECK(k->massProps(drafted.shape).volume == Approx(squareFrustum(40, top, 20)).epsilon(1e-9));
    const auto b = k->bounds(drafted.shape);
    CHECK(b.min.x == Approx(0).margin(1e-9));
    CHECK(b.max.x == Approx(40).margin(1e-9));
    // Every face is the same face, tilted or not.
    REQUIRE(drafted.history.faces.size() == 6);
    std::set<int> from;
    for (const auto& o : drafted.history.faces) {
        REQUIRE(o.size() == 1);
        CHECK(o[0].kind == OriginKind::Face);
        from.insert(o[0].index);
    }
    CHECK(from.size() == 6);
}

TEST_CASE("draft about the top grows the bottom instead", "[kernel][occt][draft]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto box = k->makeBox({0, 0, 0}, 40, 40, 20);
    const double angle = 2 * kPi / 180;
    const auto drafted = k->draft(box.shape, sidesOf(*k, box.shape), {0, 0, 1}, {0, 0, 20}, angle);
    REQUIRE(drafted.ok());
    // The top stays 40 mm square; the bottom is 20 tan 2 degrees wider each side.
    const double bottom = 40 + 2 * 20 * std::tan(angle);
    CHECK(k->massProps(drafted.shape).volume == Approx(squareFrustum(bottom, 40, 20)).epsilon(1e-9));
    CHECK(k->bounds(drafted.shape).min.x == Approx(-20 * std::tan(angle)).margin(1e-9));
}

TEST_CASE("draft leans a pocket's walls out, so it opens wider at the top", "[kernel][occt][draft]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto block = k->makeBox({0, 0, 0}, 40, 40, 20);
    const auto hole = k->makeBox({10, 10, 10}, 20, 20, 20);
    const auto pocket = k->boolean(BoolOp::Cut, block.shape, hole.shape);
    REQUIRE(pocket.ok());
    // The pocket's four walls: the sides that aren't on the outside.
    std::vector<int> walls;
    const auto parts = k->elements(pocket.shape);
    for (const int f : sidesOf(*k, pocket.shape)) {
        const auto& c = parts.faces[static_cast<std::size_t>(f)].center;
        if (c.x > 1 && c.x < 39 && c.y > 1 && c.y < 39) walls.push_back(f);
    }
    REQUIRE(walls.size() == 4);
    const double angle = 5 * kPi / 180;
    const auto drafted = k->draft(pocket.shape, walls, {0, 0, 1}, {0, 0, 10}, angle);
    REQUIRE(drafted.ok());
    CHECK(k->validate(drafted.shape).empty());
    // The pocket's floor stays 20 mm square; its opening, 10 mm up, is wider.
    const double opening = 20 + 2 * 10 * std::tan(angle);
    CHECK(k->massProps(drafted.shape).volume ==
          Approx(40.0 * 40 * 20 - squareFrustum(20, opening, 10)).epsilon(1e-9));
}

TEST_CASE("draft explains what's wrong", "[kernel][occt][draft]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto box = k->makeBox({0, 0, 0}, 40, 40, 20);
    const auto sides = sidesOf(*k, box.shape);
    const double angle = 3 * kPi / 180;
    // The top faces the pull.
    int top = -1;
    const auto parts = k->elements(box.shape);
    for (std::size_t i = 0; i < parts.faces.size(); ++i)
        if (parts.faces[i].direction.z > 0.5) top = static_cast<int>(i);
    const auto facing = k->draft(box.shape, {top}, {0, 0, 1}, {0, 0, 0}, angle);
    REQUIRE_FALSE(facing.ok());
    CHECK(facing.issues.at(0).code == "kernel.draft.facing");
    CHECK(facing.issues.at(0).message.find("Face " + std::to_string(top + 1) +
                                           " faces straight along the pull") == 0);
    CHECK(k->draft(box.shape, {}, {0, 0, 1}, {0, 0, 0}, angle).issues.at(0).code == "kernel.draft.no_faces");
    CHECK(k->draft(box.shape, sides, {0, 0, 0}, {0, 0, 0}, angle).issues.at(0).code == "kernel.draft.pull");
    CHECK(k->draft(box.shape, sides, {0, 0, 1}, {0, 0, 0}, 0).issues.at(0).code == "kernel.draft.angle");
    CHECK(k->draft(box.shape, {99}, {0, 0, 1}, {0, 0, 0}, angle).issues.at(0).code == "kernel.draft.face");
}

// --- Thread ------------------------------------------------------------------------

namespace {

// The round faces of a shape: their numbers.
std::vector<int> roundFaces(IKernel& k, const ShapeHandle& s) {
    std::vector<int> out;
    const auto parts = k.elements(s);
    for (std::size_t i = 0; i < parts.faces.size(); ++i)
        if (parts.faces[i].geom == GeomKind::Cylinder) out.push_back(static_cast<int>(i));
    return out;
}

// What an outside thread takes off a shaft L mm long, when its groove runs out
// past both ends: the part of the groove below the thread's outside radius,
// top = D/2 - fit, is a trapezoid 5H/8 deep (H = sqrt 3 / 2 P), P/4 wide at its
// root and 7P/8 at top; swept round, it takes its area x 2 pi x its centroid's
// radius off each turn, and there are L / P of them.
double outsideGroove(double D, double P, double fit, double L) {
    const double H = std::sqrt(3.0) / 2 * P, h = 5 * H / 8;
    const double top = D / 2 - fit, root = top - h;
    const double a = P / 4, b = 7 * P / 8;
    const double area = (a + b) / 2 * h;
    const double centroid = root + h * (a + 2 * b) / (3 * (a + b));
    return area * 2 * kPi * centroid * L / P;
}

// What an inside thread takes out of a tap drill hole (D - P across) L mm long,
// beyond the fit's ring: the groove from the hole's wall, moved out by the fit,
// to the thread's outside, D/2 + fit: P/2 deep, P/8 wide at the outside and
// P/8 + P / sqrt 3 at the wall.
double insideGroove(double D, double P, double fit, double L) {
    const double h = P / 2, major = D / 2 + fit;
    const double a = P / 8, b = P / 8 + P / std::sqrt(3.0);
    const double area = (a + b) / 2 * h;
    const double centroid = major - h * (a + 2 * b) / (3 * (a + b));
    return area * 2 * kPi * centroid * L / P;
}

}  // namespace

TEST_CASE("an M6 thread on a 6 mm rod: its volume worked out by hand", "[kernel][occt][thread]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto rod = k->makeCylinder({0, 0, 0}, {0, 0, 1}, 3, 30);
    const auto round = roundFaces(*k, rod.shape);
    REQUIRE(round.size() == 1);
    for (const double fit : {0.0, 0.2}) {
        ThreadSpec m6;
        m6.diameter = 6;
        m6.pitch = 1;
        m6.fit = fit;
        const auto threaded = k->thread(rod.shape, round.front(), m6);
        REQUIRE(threaded.ok());
        CHECK(k->validate(threaded.shape).empty());
        // The rod, turned down by the fit, less the groove.
        const double expected = kPi * (3 - fit) * (3 - fit) * 30 - outsideGroove(6, 1, fit, 30);
        CHECK(k->massProps(threaded.shape).volume == Approx(expected).epsilon(1e-5));
        // Its ends are where they were; the thread's faces are from input 1.
        const auto b = k->bounds(threaded.shape);
        CHECK(b.min.z == Approx(0).margin(1e-6));
        CHECK(b.max.z == Approx(30).margin(1e-6));
        int fromThread = 0;
        for (const auto& o : threaded.history.faces) {
            REQUIRE_FALSE(o.empty());
            if (o.front().input == 1) ++fromThread;
        }
        CHECK(fromThread > 0);
    }
}

TEST_CASE("an M6 thread in a square nut's 5 mm hole", "[kernel][occt][thread]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto block = k->makeBox({-5, -5, 0}, 10, 10, 5);
    const auto hole = k->makeCylinder({0, 0, -1}, {0, 0, 1}, 2.5, 7);
    const auto nut = k->boolean(BoolOp::Cut, block.shape, hole.shape);
    REQUIRE(nut.ok());
    const auto round = roundFaces(*k, nut.shape);
    REQUIRE(round.size() == 1);
    for (const double fit : {0.0, 0.2}) {
        ThreadSpec m6;
        m6.diameter = 6;
        m6.pitch = 1;
        m6.fit = fit;
        const auto threaded = k->thread(nut.shape, round.front(), m6);
        REQUIRE(threaded.ok());
        CHECK(k->validate(threaded.shape).empty());
        // The nut, less the fit's ring (the hole opened up), less the groove.
        const double ring = kPi * ((2.5 + fit) * (2.5 + fit) - 2.5 * 2.5) * 5;
        const double expected = 500 - kPi * 6.25 * 5 - ring - insideGroove(6, 1, fit, 5);
        CHECK(k->massProps(threaded.shape).volume == Approx(expected).epsilon(1e-5));
    }
}

TEST_CASE("a bolt's thread stops short of its head", "[kernel][occt][thread]") {
    auto k = sb::kernel::makeOcctKernel();
    const auto shank = k->makeCylinder({0, 0, 0}, {0, 0, 1}, 3, 20);
    const auto head = k->makeCylinder({0, 0, 20}, {0, 0, 1}, 5, 4);
    const auto bolt = k->boolean(BoolOp::Union, shank.shape, head.shape);
    REQUIRE(bolt.ok());
    // The shank's side: the round face 3 mm out.
    int side = -1;
    const auto parts = k->elements(bolt.shape);
    for (const int f : roundFaces(*k, bolt.shape))
        if (std::abs(parts.faces[static_cast<std::size_t>(f)].radius - 3) < 1e-9) side = f;
    REQUIRE(side >= 0);
    ThreadSpec m6;
    m6.diameter = 6;
    m6.pitch = 1;
    const auto threaded = k->thread(bolt.shape, side, m6);
    REQUIRE(threaded.ok());
    CHECK(k->validate(threaded.shape).empty());
    const double before = k->massProps(bolt.shape).volume;
    const double v = k->massProps(threaded.shape).volume;
    // Less than the bolt; more than it less a groove all the way up the shank.
    CHECK(v < before - outsideGroove(6, 1, 0, 18));
    CHECK(v > before - outsideGroove(6, 1, 0, 20));
    // The head is untouched: a slice through it is still a full 10 mm circle.
    CHECK(k->bounds(threaded.shape).max.z == Approx(24).margin(1e-6));
    // Left-handed: the same amount, wound the other way.
    m6.leftHanded = true;
    const auto left = k->thread(bolt.shape, side, m6);
    REQUIRE(left.ok());
    CHECK(k->massProps(left.shape).volume == Approx(v).epsilon(1e-6));
    // A shorter thread, 10 mm from the tip, takes less.
    m6.leftHanded = false;
    m6.length = 10;
    const auto part = k->thread(bolt.shape, side, m6);
    REQUIRE(part.ok());
    CHECK(k->massProps(part.shape).volume > v);
}

TEST_CASE("a thread explains what's wrong", "[kernel][occt][thread]") {
    auto k = sb::kernel::makeOcctKernel();
    ThreadSpec m6;
    m6.diameter = 6;
    m6.pitch = 1;
    // An 8 mm rod for an M6 thread.
    const auto rod = k->makeCylinder({0, 0, 0}, {0, 0, 1}, 4, 20);
    const auto wrong = k->thread(rod.shape, roundFaces(*k, rod.shape).front(), m6);
    REQUIRE_FALSE(wrong.ok());
    CHECK(wrong.issues.at(0).code == "kernel.thread.size");
    CHECK(wrong.issues.at(0).message ==
          "An outside thread 6.00 mm across goes on a shaft 6.00 mm across, but this one is 8.00 mm across. "
          "Make "
          "the shaft 6.00 mm, or pick the thread that fits.");
    // A 6 mm hole for an M6 inside thread (it wants 5 mm).
    const auto block = k->makeBox({-5, -5, 0}, 10, 10, 5);
    const auto hole = k->makeCylinder({0, 0, -1}, {0, 0, 1}, 3, 7);
    const auto nut = k->boolean(BoolOp::Cut, block.shape, hole.shape);
    const auto loose = k->thread(nut.shape, roundFaces(*k, nut.shape).front(), m6);
    REQUIRE_FALSE(loose.ok());
    CHECK(loose.issues.at(0).message.find(
              "goes in a hole 5.00 mm across (the tap drill's size), but this hole is "
              "6.00 mm across") != std::string::npos);
    // A flat face; too long; too short a face; a bad fit.
    const auto box = k->makeBox({0, 0, 0}, 10, 10, 10);
    CHECK(k->thread(box.shape, 0, m6).issues.at(0).code == "kernel.thread.face");
    const auto m6rod = k->makeCylinder({0, 0, 0}, {0, 0, 1}, 3, 20);
    const int side = roundFaces(*k, m6rod.shape).front();
    auto tooLong = m6;
    tooLong.length = 25;
    CHECK(k->thread(m6rod.shape, side, tooLong).issues.at(0).code == "kernel.thread.length");
    auto badFit = m6;
    badFit.fit = 1.5;
    CHECK(k->thread(m6rod.shape, side, badFit).issues.at(0).code == "kernel.thread.fit");
}

TEST_CASE("square and round threads: volumes from the groove's width at each depth",
          "[kernel][occt][thread]") {
    auto k = sb::kernel::makeOcctKernel();
    const double P = 2, L = 10;
    // The groove's width u mm in from the ridges' tips (0 to P/2 deep).
    const auto width = [&](ThreadProfile shape, double u) {
        if (shape == ThreadProfile::Square) return P / 2;
        const double c = 0.05 * P;  // the rounded edges stop just short of the tips
        if (u < c) return 3 * P / 4;
        if (u < P / 8 + c) {
            const double d = P / 8 + c - u;
            return P / 2 + 2 * (P / 8 - std::sqrt(std::max(0.0, P * P / 64 - d * d)));
        }
        if (u <= P / 4) return P / 2;
        const double d = u - P / 4;  // the half circle at the bottom
        return 2 * std::sqrt(std::max(0.0, P * P / 16 - d * d));
    };
    // What the groove takes, swept round L / P times (Pappus), by adding up thin
    // rings: each its width x its depth x 2 pi x its distance from the axis.
    const auto groove = [&](ThreadProfile shape, double crest, bool inside) {
        const int n = 20000;
        double moment = 0;
        for (int i = 0; i < n; ++i) {
            const double u = (i + 0.5) * (P / 2) / n;
            moment += width(shape, u) * (P / 2) / n * (crest + (inside ? u : -u));
        }
        return 2 * kPi * moment * L / P;
    };
    const auto rod = k->makeCylinder({0, 0, 0}, {0, 0, 1}, 5, L);
    const auto block = k->makeBox({-8, -8, 0}, 16, 16, L);
    const auto hole = k->makeCylinder({0, 0, -1}, {0, 0, 1}, 4, L + 2);  // 8 mm: a 10 x 2 thread's tap drill
    const auto nut = k->boolean(BoolOp::Cut, block.shape, hole.shape);
    for (const auto shape : {ThreadProfile::Square, ThreadProfile::Round}) {
        ThreadSpec spec;
        spec.diameter = 10;
        spec.pitch = P;
        spec.profile = shape;
        spec.fit = 0.2;
        const auto outside = k->thread(rod.shape, roundFaces(*k, rod.shape).front(), spec);
        REQUIRE(outside.ok());
        CHECK(k->massProps(outside.shape).volume ==
              Approx(kPi * 4.8 * 4.8 * L - groove(shape, 4.8, false)).epsilon(1e-5));
        spec.fit = 0;
        const auto inside = k->thread(nut.shape, roundFaces(*k, nut.shape).front(), spec);
        REQUIRE(inside.ok());
        CHECK(k->massProps(inside.shape).volume ==
              Approx(16.0 * 16 * L - kPi * 16 * L - groove(shape, 4, true)).epsilon(1e-5));
    }
}

TEST_CASE("unite joins many shapes at once, keeping each face's history", "[kernel][occt][unite]") {
    auto k = makeOcctKernel();
    // Three 10 mm cubes: two touching side by side, one apart.
    const auto a = k->makeBox({0, 0, 0}, 10, 10, 10);
    const auto b = k->makeBox({10, 0, 0}, 10, 10, 10);
    const auto c = k->makeBox({40, 0, 0}, 10, 10, 10);
    const auto joined = k->unite({a.shape, b.shape, c.shape});
    REQUIRE(joined.ok());
    CHECK(k->validate(joined.shape).empty());
    CHECK(k->massProps(joined.shape).volume == Approx(3000));
    // The touching two become one solid, 20 x 10 x 10 mm; the third stays apart.
    const auto t = k->topology(joined.shape);
    CHECK(t.solids == 2);
    const auto box = k->bounds(joined.shape);
    CHECK(box.min.x == Approx(0));
    CHECK(box.max.x == Approx(50));
    // Every face comes from one of the three, by its place in the list.
    const auto parts = k->elements(joined.shape);
    REQUIRE(joined.history.faces.size() == parts.faces.size());
    std::set<int> from;
    for (const auto& origins : joined.history.faces) {
        REQUIRE(!origins.empty());
        for (const auto& o : origins) {
            CHECK(o.kind == OriginKind::Face);
            from.insert(o.input);
        }
    }
    CHECK(from == std::set<int>{0, 1, 2});
    // c's 6, and a's and b's 6 each less the one where they touch (their tops,
    // bottoms, fronts and backs stay faces of their own, side by side).
    CHECK(t.faces == 16);
}

TEST_CASE("unite gives the same body as joining one at a time", "[kernel][occt][unite]") {
    auto k = makeOcctKernel();
    std::vector<ShapeHandle> pins;
    ShapeHandle oneByOne;
    for (int i = 0; i < 12; ++i) {
        // Pins 4 mm across, 6 mm apart, every other one overlapping a bar.
        const auto pin = k->makeCylinder({6.0 * i, 0, 0}, {0, 0, 1}, 2, 10);
        pins.push_back(pin.shape);
        oneByOne = oneByOne.valid() ? k->boolean(BoolOp::Union, oneByOne, pin.shape).shape : pin.shape;
    }
    const auto bar = k->makeBox({0, -1, 4}, 66, 2, 2);
    pins.push_back(bar.shape);
    oneByOne = k->boolean(BoolOp::Union, oneByOne, bar.shape).shape;
    const auto all = k->unite(pins);
    REQUIRE(all.ok());
    CHECK(k->massProps(all.shape).volume == Approx(k->massProps(oneByOne).volume));
    CHECK(k->topology(all.shape).solids == k->topology(oneByOne).solids);
    CHECK(k->topology(all.shape).faces == k->topology(oneByOne).faces);
}

TEST_CASE("unite of one shape is that shape; of none, or a missing one, says so", "[kernel][occt][unite]") {
    auto k = makeOcctKernel();
    const auto a = k->makeBox({0, 0, 0}, 10, 20, 30);
    const auto one = k->unite({a.shape});
    REQUIRE(one.ok());
    CHECK(k->massProps(one.shape).volume == Approx(6000));
    REQUIRE(one.history.faces.size() == 6);
    for (std::size_t i = 0; i < 6; ++i) {
        REQUIRE(one.history.faces[i].size() == 1);
        CHECK(one.history.faces[i][0].input == 0);
        CHECK(one.history.faces[i][0].index == static_cast<int>(i));
    }
    const auto none = k->unite({});
    CHECK_FALSE(none.ok());
    CHECK(none.issues.front().code == "kernel.unite.input");
    const auto missing = k->unite({a.shape, ShapeHandle{}});
    CHECK_FALSE(missing.ok());
    CHECK(missing.issues.front().code == "kernel.unite.input");
}
