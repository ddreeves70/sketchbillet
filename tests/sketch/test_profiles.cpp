// Tests for findProfiles(): closed shapes, holes, areas and open ends. Areas are
// checked against what they must be, not just that something was found.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <numbers>

#include "SketchHelpers.h"
#include "sb/sketch/Profiles.h"

using namespace sb;
using namespace sb::sketch;
using Catch::Approx;
using sb::test::SketchBuilder;

namespace {

constexpr double kPi = std::numbers::pi;

// A closed rectangle from (x, y), w by h mm, drawn counterclockwise.
std::vector<EntityId> rectangle(SketchBuilder& b, double x, double y, double w, double h) {
    return {b.line(x, y, x + w, y), b.line(x + w, y, x + w, y + h), b.line(x + w, y + h, x, y + h),
            b.line(x, y + h, x, y)};
}

}  // namespace

TEST_CASE("a closed rectangle is one shape with its area", "[sketch][profiles]") {
    SketchBuilder b;
    rectangle(b, 0, 0, 40, 20);
    const auto found = findProfiles(b.sketch);
    REQUIRE(found.shapes.size() == 1);
    CHECK(found.shapes[0].outer.edges.size() == 4);
    CHECK(found.shapes[0].area() == Approx(800));
    CHECK(found.shapes[0].holes.empty());
    CHECK(found.openEnds.empty());
    CHECK(found.issues.empty());
}

TEST_CASE("lines drawn any which way still close, and the outline goes counterclockwise",
          "[sketch][profiles]") {
    SketchBuilder b;
    // A triangle with its lines in a muddle: one drawn backwards, out of order.
    const auto c = b.line(10, 0, 0, 0);  // backwards
    const auto a = b.line(0, 10, 0, 0);
    const auto d = b.line(10, 0, 0, 10);
    const auto found = findProfiles(b.sketch);
    REQUIRE(found.shapes.size() == 1);
    CHECK(found.shapes[0].area() == Approx(50));
    // Walking the edges as the loop says gives a positive (counterclockwise) area.
    double signedArea = 0;
    Point2 prev{};
    bool firstEdge = true;
    for (const auto& e : found.shapes[0].outer.edges) {
        const auto& l = std::get<LineShape>(b.sketch.find(e.entity)->shape);
        const Point2 from = e.reversed ? l.end : l.start, to = e.reversed ? l.start : l.end;
        if (!firstEdge)
            CHECK((std::abs(prev.x - from.x) < 1e-9 && std::abs(prev.y - from.y) < 1e-9));  // joined
        signedArea += (from.x * to.y - to.x * from.y) / 2;
        prev = to;
        firstEdge = false;
    }
    CHECK(signedArea == Approx(50));
    (void)a, (void)c, (void)d;
}

TEST_CASE("a circle inside a rectangle is a hole", "[sketch][profiles]") {
    SketchBuilder b;
    rectangle(b, 0, 0, 40, 20);
    const auto hole = b.circle(10, 10, 4);
    const auto found = findProfiles(b.sketch);
    REQUIRE(found.shapes.size() == 1);
    REQUIRE(found.shapes[0].holes.size() == 1);
    CHECK(found.shapes[0].holes[0].edges[0].entity == hole);
    CHECK(found.shapes[0].holes[0].area == Approx(kPi * 16));
    CHECK(found.shapes[0].area() == Approx(800 - kPi * 16));
}

TEST_CASE("a slot: lines and arcs joined end to end", "[sketch][profiles]") {
    SketchBuilder b;
    // Two 30 mm lines 10 mm apart, closed by half circles of radius 5.
    b.line(0, 0, 30, 0);
    b.arc(30, 5, 5, -kPi / 2, kPi / 2);
    b.line(30, 10, 0, 10);
    b.arc(0, 5, 5, kPi / 2, 3 * kPi / 2);
    const auto found = findProfiles(b.sketch);
    REQUIRE(found.shapes.size() == 1);
    CHECK(found.shapes[0].outer.edges.size() == 4);
    CHECK(found.shapes[0].area() == Approx(300 + kPi * 25));
}

TEST_CASE("a shape inside a hole is a shape of its own", "[sketch][profiles]") {
    SketchBuilder b;
    rectangle(b, 0, 0, 100, 100);
    rectangle(b, 10, 10, 80, 80);  // a hole
    rectangle(b, 30, 30, 20, 20);  // an island in the hole
    const auto found = findProfiles(b.sketch);
    REQUIRE(found.shapes.size() == 2);
    CHECK(found.shapes[0].holes.size() == 1);
    CHECK(found.shapes[0].area() == Approx(10000 - 6400));
    CHECK(found.shapes[1].area() == Approx(400));
    CHECK(found.shapes[1].holes.empty());
}

TEST_CASE("separate shapes come in the sketch's order", "[sketch][profiles]") {
    SketchBuilder b;
    const auto first = rectangle(b, 0, 0, 10, 10);
    const auto c = b.circle(50, 0, 3);
    const auto found = findProfiles(b.sketch);
    REQUIRE(found.shapes.size() == 2);
    CHECK(found.shapes[0].area() == Approx(100));
    CHECK(found.shapes[1].outer.edges[0].entity == c);
    (void)first;
}

TEST_CASE("an unclosed outline has open ends and no shape", "[sketch][profiles]") {
    SketchBuilder b;
    const auto l1 = b.line(0, 0, 10, 0);
    b.line(10, 0, 10, 10);
    const auto l3 = b.line(10, 10, 0, 10);  // the fourth side is missing
    const auto found = findProfiles(b.sketch);
    CHECK(found.shapes.empty());
    REQUIRE(found.openEnds.size() == 2);
    CHECK(found.openEnds[0].entity == l1);
    CHECK(found.openEnds[0].role == PointRole::Start);
    CHECK(found.openEnds[1].entity == l3);
    CHECK(found.openEnds[1].role == PointRole::End);
}

TEST_CASE("three pieces meeting at one point are reported, not guessed", "[sketch][profiles]") {
    SketchBuilder b;
    rectangle(b, 0, 0, 10, 10);
    b.line(10, 10, 20, 20);  // sticks out of a corner
    const auto found = findProfiles(b.sketch);
    CHECK(found.shapes.empty());
    REQUIRE(found.issues.size() == 1);
    CHECK(found.issues[0].code == "sketch.junction");
    CHECK(found.issues[0].message.find("3 lines and arcs meet") != std::string::npos);
    CHECK(found.openEnds.size() == 1);
}

TEST_CASE("shapes that cross each other are reported", "[sketch][profiles]") {
    SketchBuilder b;
    rectangle(b, 0, 0, 20, 20);
    rectangle(b, 10, 10, 20, 20);
    const auto found = findProfiles(b.sketch);
    REQUIRE(found.issues.size() == 1);
    CHECK(found.issues[0].code == "sketch.crossing");
    CHECK(found.shapes.size() == 2);  // neither is a hole in the other
    for (const auto& s : found.shapes) CHECK(s.holes.empty());
}

TEST_CASE("helper lines and points don't make or break shapes", "[sketch][profiles]") {
    SketchBuilder b;
    rectangle(b, 0, 0, 10, 10);
    const auto helper = b.line(0, 0, 10, 10);  // a diagonal, as a helper
    b.sketch.entities.back().construction = true;
    b.point(5, 5);
    const auto found = findProfiles(b.sketch);
    REQUIRE(found.shapes.size() == 1);
    CHECK(found.shapes[0].area() == Approx(100));
    CHECK(found.issues.empty());
    (void)helper;
}

TEST_CASE("ends a hair apart (as solved) still join", "[sketch][profiles]") {
    SketchBuilder b;
    b.line(0, 0, 10, 0);
    b.line(10 + 1e-9, 0, 10, 10);
    b.line(10, 10, 0, 1e-10);
    CHECK(findProfiles(b.sketch).shapes.size() == 1);
    CHECK(findProfiles(b.sketch, 1e-12).shapes.empty());  // unless the tolerance is tighter
}

TEST_CASE("the loop around a point is the smallest one: a hole, or the outline outside it",
          "[sketch][profiles]") {
    SketchBuilder b;
    const auto outline = rectangle(b, 0, 0, 60, 40);
    const auto hole = b.circle(20, 20, 10);
    rectangle(b, 100, 0, 10, 10);                // another shape, off to the side
    auto loop = loopAround(b.sketch, {45, 30});  // in the plate, outside the hole
    REQUIRE(loop);
    REQUIRE(loop->edges.size() == 4);
    for (const auto& e : loop->edges)
        CHECK(std::find(outline.begin(), outline.end(), e.entity) != outline.end());
    CHECK(loop->area == Approx(2400));
    loop = loopAround(b.sketch, {24, 24});  // in the hole
    REQUIRE(loop);
    REQUIRE(loop->edges.size() == 1);
    CHECK(loop->edges[0].entity == hole);
    loop = loopAround(b.sketch, {105, 5});
    REQUIRE(loop);
    CHECK(loop->area == Approx(100));
    CHECK_FALSE(loopAround(b.sketch, {80, 20}));  // between the shapes
    CHECK_FALSE(loopAround(b.sketch, {-5, -5}));  // outside everything
}

// --- Paths, for a sweep -------------------------------------------------------------

TEST_CASE("lines and an arc joined end to end are one open path, in order", "[sketch][path]") {
    SketchBuilder b;
    // Drawn out of order, and the arc the other way round: up, a quarter turn, across.
    const auto across = b.line(10, 30, 25, 30);
    const auto turn = b.arc(10, 20, 10, kPi / 2, kPi);  // from (10, 30) to (0, 20), counterclockwise
    const auto up = b.line(0, 0, 0, 20);
    const auto path = findPath(b.sketch);
    REQUIRE(path.issues.empty());
    CHECK_FALSE(path.closed);
    REQUIRE(path.edges.size() == 3);
    // It starts at the free end of the first piece drawn: the across line's far end.
    CHECK(path.edges[0].entity == across);
    CHECK(path.edges[0].reversed);  // from (25, 30) back to (10, 30)
    CHECK(path.edges[1].entity == turn);
    CHECK_FALSE(path.edges[1].reversed);  // (10, 30) to (0, 20), as it's drawn
    CHECK(path.edges[2].entity == up);
    CHECK(path.edges[2].reversed);  // (0, 20) down to (0, 0)
}

TEST_CASE("a closed outline or one circle is a closed path", "[sketch][path]") {
    SketchBuilder square;
    const auto sides = rectangle(square, 0, 0, 10, 10);
    const auto loop = findPath(square.sketch);
    REQUIRE(loop.issues.empty());
    CHECK(loop.closed);
    REQUIRE(loop.edges.size() == 4);
    CHECK(loop.edges[0].entity == sides[0]);
    CHECK_FALSE(loop.edges[0].reversed);

    SketchBuilder round;
    const auto c = round.circle(0, 0, 20);
    const auto ring = findPath(round.sketch);
    REQUIRE(ring.issues.empty());
    CHECK(ring.closed);
    REQUIRE(ring.edges.size() == 1);
    CHECK(ring.edges[0].entity == c);
}

TEST_CASE("helper lines and points are left out of a path", "[sketch][path]") {
    SketchBuilder b;
    b.line(0, 0, 0, 20);
    b.line(-5, 10, 5, 10);
    b.sketch.entities.back().construction = true;  // a helper line across it
    b.point(3, 3);
    const auto path = findPath(b.sketch);
    REQUIRE(path.issues.empty());
    CHECK(path.edges.size() == 1);
}

TEST_CASE("pieces that don't make one path say why", "[sketch][path]") {
    SketchBuilder empty;
    empty.line(0, 0, 10, 0);
    empty.sketch.entities.back().construction = true;
    CHECK(findPath(empty.sketch).issues.at(0).code == "sketch.path.empty");

    SketchBuilder branch;  // a T: three lines meet
    branch.line(0, 0, 10, 0);
    branch.line(10, 0, 20, 0);
    branch.line(10, 0, 10, 10);
    branch.sketch.entities[0].name = "Line1";
    const auto t = findPath(branch.sketch);
    CHECK(t.edges.empty());
    REQUIRE(t.issues.size() == 1);
    CHECK(t.issues[0].code == "sketch.path.junction");
    CHECK(t.issues[0].message.find("3 lines and arcs meet") != std::string::npos);

    SketchBuilder gap;
    gap.line(0, 0, 10, 0);
    gap.line(12, 0, 20, 0);
    gap.sketch.entities.back().name = "Line2";
    const auto apart = findPath(gap.sketch);
    REQUIRE(apart.issues.size() == 1);
    CHECK(apart.issues[0].code == "sketch.path.apart");
    CHECK(apart.issues[0].message.find("Line2 isn't joined") != std::string::npos);

    SketchBuilder extra;
    extra.line(0, 0, 10, 0);
    extra.circle(30, 0, 5);
    CHECK(findPath(extra.sketch).issues.at(0).code == "sketch.path.apart");
}

TEST_CASE("a sketch of many shapes, each with a hole, finds every one", "[sketch][profiles]") {
    // 200 squares 16 mm, each with a circle 8 mm across in its middle, in rows 20 mm
    // apart; one bigger square around the first four, so they're holes in it and the
    // circles in them are shapes of their own.
    SketchBuilder b;
    for (int i = 0; i < 200; ++i) {
        const double x = 20.0 * (i % 20), y = 20.0 * (i / 20);
        rectangle(b, x, y, 16, 16);
        b.circle(x + 8, y + 8, 4);
    }
    rectangle(b, -2, -2, 80, 20);  // around squares 0 to 3 in the first row
    const auto found = findProfiles(b.sketch);
    CHECK(found.issues.empty());
    // The big square (with 4 holes), 4 circles inside those holes, and 196 squares with holes.
    REQUIRE(found.shapes.size() == 1 + 4 + 196);
    double area = 0;
    std::size_t holes = 0;
    for (const auto& s : found.shapes) {
        area += s.area();
        holes += s.holes.size();
    }
    CHECK(holes == 4 + 196);
    const double square = 16 * 16, circle = kPi * 4 * 4;
    CHECK(area == Approx((80 * 20 - 4 * square) + 4 * circle + 196 * (square - circle)));
}
