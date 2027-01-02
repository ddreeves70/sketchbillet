// IKernel::project(): a view's lines for a drawing, checked against shapes worked
// out by hand. A box's front view is a rectangle of its width and height; a hole
// through it is two dashed lines its diameter apart, and seen end-on a circle; a
// cylinder side-on has two outlines its diameter apart.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <string>
#include <tuple>
#include <vector>

#include "sb/kernel_occt/OcctKernel.h"

using namespace sb::kernel;
using Catch::Approx;

namespace {

const ViewDirection kFront{{0, 1, 0}, {0, 0, 1}};
const ViewDirection kTop{{0, 0, -1}, {0, 1, 0}};

// One line per row, in a fixed form, for comparing and for messages.
std::string text(const std::vector<ViewLine>& lines) {
    std::string out;
    char buf[200];
    for (const auto& l : lines) {
        const char* kind = l.kind == LineKind::Sharp     ? "sharp"
                           : l.kind == LineKind::Outline ? "outline"
                                                         : "smooth";
        if (const auto* s = std::get_if<Line2>(&l.curve))
            std::snprintf(buf, sizeof buf, "%s line %.6g,%.6g to %.6g,%.6g edge %d\n", kind, s->start.x,
                          s->start.y, s->end.x, s->end.y, l.edge);
        else if (const auto* a = std::get_if<Arc2>(&l.curve))
            std::snprintf(buf, sizeof buf, "%s arc %.6g,%.6g r %.6g from %.6g to %.6g edge %d\n", kind,
                          a->center.x, a->center.y, a->radius, a->startAngle, a->endAngle, l.edge);
        else if (const auto* c = std::get_if<Circle2>(&l.curve))
            std::snprintf(buf, sizeof buf, "%s circle %.6g,%.6g r %.6g edge %d\n", kind, c->center.x,
                          c->center.y, c->radius, l.edge);
        else
            std::snprintf(buf, sizeof buf, "%s polyline of %zu points edge %d\n", kind,
                          std::get<Polyline2>(l.curve).points.size(), l.edge);
        out += buf;
    }
    return out;
}

// The straight lines, each as x0, y0, x1, y1 with the smaller end first, sorted.
std::vector<std::array<double, 4>> segments(const std::vector<ViewLine>& lines, LineKind kind) {
    std::vector<std::array<double, 4>> out;
    for (const auto& l : lines) {
        const auto* s = std::get_if<Line2>(&l.curve);
        if (!s || l.kind != kind) continue;
        auto a = s->start, b = s->end;
        if (std::tie(b.x, b.y) < std::tie(a.x, a.y)) std::swap(a, b);
        out.push_back({a.x, a.y, b.x, b.y});
    }
    std::sort(out.begin(), out.end());
    return out;
}

bool same(const std::vector<std::array<double, 4>>& got, const std::vector<std::array<double, 4>>& want) {
    if (got.size() != want.size()) return false;
    for (std::size_t i = 0; i < got.size(); ++i)
        for (int j = 0; j < 4; ++j)
            if (std::abs(got[i][j] - want[i][j]) > 1e-6) return false;
    return true;
}

int edgeAt(const IKernel& k, const ShapeHandle& s, Vec3 middle) {
    const auto parts = k.elements(s);
    for (std::size_t i = 0; i < parts.edges.size(); ++i) {
        const auto& c = parts.edges[i].center;
        if (std::abs(c.x - middle.x) < 1e-6 && std::abs(c.y - middle.y) < 1e-6 &&
            std::abs(c.z - middle.z) < 1e-6)
            return static_cast<int>(i);
    }
    return -1;
}

// A 40 x 20 x 10 mm block with a hole of 3 mm radius straight down through it, at 20, 10.
ShapeHandle blockWithHole(IKernel& k) {
    auto block = k.makeBox({0, 0, 0}, 40, 20, 10).shape;
    auto pin = k.makeCylinder({20, 10, -1}, {0, 0, 1}, 3, 12).shape;
    return k.boolean(BoolOp::Cut, block, pin).shape;
}

}  // namespace

TEST_CASE("A box's front view is a rectangle of its width and height", "[kernel][project]") {
    auto k = makeOcctKernel();
    auto box = k->makeBox({0, 0, 0}, 40, 20, 10).shape;
    auto view = k->project(box, kFront, {});
    INFO(text(view.visible) << "hidden:\n" << text(view.hidden));
    REQUIRE(view.ok());
    CHECK(same(segments(view.visible, LineKind::Sharp),
               {{0, 0, 0, 10}, {0, 0, 40, 0}, {0, 10, 40, 10}, {40, 0, 40, 10}}));
    CHECK(view.visible.size() == 4);
    // The back edges lie behind the front ones: no dashed lines along them.
    CHECK(view.hidden.empty());

    // Each line is the front edge it lies along (y = 0), numbered as in elements().
    const auto parts = k->elements(box);
    for (const auto& l : view.visible) {
        REQUIRE(l.edge >= 0);
        CHECK(parts.edges[static_cast<std::size_t>(l.edge)].center.y == Approx(0).margin(1e-9));
    }
}

TEST_CASE("A box's top and side views", "[kernel][project]") {
    auto k = makeOcctKernel();
    auto box = k->makeBox({5, 0, 0}, 40, 20, 10).shape;

    auto top = k->project(box, kTop, {});
    INFO(text(top.visible));
    CHECK(same(segments(top.visible, LineKind::Sharp),
               {{5, 0, 5, 20}, {5, 0, 45, 0}, {5, 20, 45, 20}, {45, 0, 45, 20}}));

    // From the right, looking along -x with z up: the paper's x is the model's y.
    auto right = k->project(box, {{-1, 0, 0}, {0, 0, 1}}, {});
    INFO(text(right.visible));
    CHECK(same(segments(right.visible, LineKind::Sharp),
               {{0, 0, 0, 10}, {0, 0, 20, 0}, {0, 10, 20, 10}, {20, 0, 20, 10}}));

    // Up needn't be square to the view: only its part square to it counts.
    auto tilted = k->project(box, {{0, 1, 0}, {0, 3, 1}}, {});
    CHECK(text(tilted.visible) == text(k->project(box, kFront, {}).visible));
}

TEST_CASE("A hole through a block, from the front and from the top", "[kernel][project]") {
    auto k = makeOcctKernel();
    auto block = blockWithHole(*k);

    // From the front, the hole is behind the front face: two dashed lines 6 mm apart,
    // where its sides are seen side-on, the block's height long.
    auto front = k->project(block, kFront, {});
    INFO(text(front.visible) << "hidden:\n" << text(front.hidden));
    REQUIRE(front.ok());
    CHECK(same(segments(front.visible, LineKind::Sharp),
               {{0, 0, 0, 10}, {0, 0, 40, 0}, {0, 10, 40, 10}, {40, 0, 40, 10}}));
    CHECK(same(segments(front.hidden, LineKind::Outline), {{17, 0, 17, 10}, {23, 0, 23, 10}}));
    CHECK(front.hidden.size() == 2);  // the hole's rims lie along the top and bottom
    for (const auto& l : front.hidden) CHECK(l.edge == -1);

    // Without hidden lines, there are none.
    ProjectOptions noHidden;
    noHidden.hidden = false;
    auto plain = k->project(block, kFront, noHidden);
    CHECK(plain.hidden.empty());
    CHECK(text(plain.visible) == text(front.visible));

    // From the top, the hole is a circle of 3 mm radius at 20, 10: one whole circle,
    // the top rim. The bottom rim lies right under it.
    auto top = k->project(block, kTop, {});
    INFO(text(top.visible) << "hidden:\n" << text(top.hidden));
    std::vector<Circle2> circles;
    for (const auto& l : top.visible)
        if (const auto* c = std::get_if<Circle2>(&l.curve)) circles.push_back(*c);
    REQUIRE(circles.size() == 1);
    CHECK(circles[0].center.x == Approx(20));
    CHECK(circles[0].center.y == Approx(10));
    CHECK(circles[0].radius == Approx(3));
    CHECK(top.hidden.empty());
    // It's the top rim, whose middle (the center of its length) is its center.
    const int rim = edgeAt(*k, block, {20, 10, 10});
    REQUIRE(rim >= 0);
    for (const auto& l : top.visible)
        if (std::holds_alternative<Circle2>(l.curve)) CHECK(l.edge == rim);
}

TEST_CASE("A cylinder seen side-on has two outlines its diameter apart", "[kernel][project]") {
    auto k = makeOcctKernel();
    auto rod = k->makeCylinder({0, 0, 0}, {0, 0, 1}, 5, 20).shape;
    auto view = k->project(rod, kFront, {});
    INFO(text(view.visible) << "hidden:\n" << text(view.hidden));
    REQUIRE(view.ok());
    CHECK(same(segments(view.visible, LineKind::Outline), {{-5, 0, -5, 20}, {5, 0, 5, 20}}));
    for (const auto& l : view.visible)
        if (l.kind == LineKind::Outline) CHECK(l.edge == -1);
    // The ends are circles seen edge-on: straight lines across, 10 mm long.
    CHECK(same(segments(view.visible, LineKind::Sharp), {{-5, 0, 5, 0}, {-5, 20, 5, 20}}));
    CHECK(view.hidden.empty());

    // Turned so the seam faces the viewer, it's still the same picture.
    auto turned = k->project(rod, {{-1, 0, 0}, {0, 0, 1}}, {});
    INFO(text(turned.visible));
    CHECK(same(segments(turned.visible, LineKind::Outline), {{-5, 0, -5, 20}, {5, 0, 5, 20}}));
}

TEST_CASE("A circle seen at an angle is short straight lines that follow it closely", "[kernel][project]") {
    auto k = makeOcctKernel();
    auto rod = k->makeCylinder({0, 0, 0}, {0, 0, 1}, 5, 20).shape;
    // Looking down at 45 degrees: the top's circle is an ellipse 10 mm wide and
    // 10 cos 45 mm high, around 0, 20 / sqrt 2.
    ProjectOptions options;
    options.tolerance = 0.01;
    auto view = k->project(rod, {{0, 1, -1}, {0, 0, 1}}, options);
    INFO(text(view.visible) << "hidden:\n" << text(view.hidden));
    REQUIRE(view.ok());
    const double b = 5 * std::cos(std::numbers::pi / 4), yc = 20 / std::sqrt(2.0);
    int polylines = 0;
    for (const auto& l : view.visible) {
        const auto* p = std::get_if<Polyline2>(&l.curve);
        if (!p || std::abs(p->points.front().y - yc) > 2 * b + 1e-6)
            continue;  // the top ellipse, not the bottom
        ++polylines;
        CHECK(p->points.size() >= 2);
        for (std::size_t i = 0; i < p->points.size(); ++i) {
            const auto& q = p->points[i];
            // Every point is on the ellipse.
            CHECK(q.x * q.x / 25 + (q.y - yc) * (q.y - yc) / (b * b) == Approx(1).margin(1e-6));
            if (i == 0) continue;
            // And the straight line to it strays from the ellipse by at most the tolerance:
            // checked at its middle, where it's furthest out.
            const auto& r = p->points[i - 1];
            const double mx = (q.x + r.x) / 2, my = (q.y + r.y) / 2;
            const double s = std::sqrt(mx * mx / 25 + (my - yc) * (my - yc) / (b * b));
            CHECK((1 - s) * b <= options.tolerance + 1e-6);
        }
    }
    CHECK(polylines >= 1);
}

TEST_CASE("Smooth edges are left out, unless asked for; side-on they're outlines", "[kernel][project]") {
    auto k = makeOcctKernel();
    auto box = k->makeBox({0, 0, 0}, 40, 20, 10).shape;
    const int corner = edgeAt(*k, box, {40, 0, 5});
    REQUIRE(corner >= 0);
    auto rounded = k->fillet(box, {corner}, 4).shape;
    REQUIRE(rounded.valid());

    // From the front, the round meets the front face along x = 36: smooth, left out.
    // It meets the right side along x = 40, seen side-on: the outline.
    auto view = k->project(rounded, kFront, {});
    INFO(text(view.visible) << "hidden:\n" << text(view.hidden));
    for (const auto& s : segments(view.visible, LineKind::Sharp))
        CHECK_FALSE((s[0] == Approx(36) && s[2] == Approx(36)));
    CHECK(same(segments(view.visible, LineKind::Outline), {{40, 0, 40, 10}}));
    CHECK(segments(view.visible, LineKind::Smooth).empty());

    ProjectOptions smooth;
    smooth.smooth = true;
    auto withSmooth = k->project(rounded, kFront, smooth);
    INFO(text(withSmooth.visible));
    CHECK(same(segments(withSmooth.visible, LineKind::Smooth), {{36, 0, 36, 10}}));
    for (const auto& l : withSmooth.visible)
        if (l.kind == LineKind::Smooth) CHECK(l.edge == edgeAt(*k, rounded, {36, 0, 5}));
}

TEST_CASE("The same view twice is the same lines", "[kernel][project]") {
    auto k = makeOcctKernel();
    auto block = blockWithHole(*k);
    for (const auto& look : {kFront, kTop, ViewDirection{{1, 1, -1}, {0, 0, 1}}}) {
        auto a = k->project(block, look, {});
        auto b = k->project(blockWithHole(*k), look, {});
        CHECK(text(a.visible) == text(b.visible));
        CHECK(text(a.hidden) == text(b.hidden));
        CHECK_FALSE(a.visible.empty());
    }
}

TEST_CASE("A view that can't be worked out says why", "[kernel][project]") {
    auto k = makeOcctKernel();
    auto box = k->makeBox({0, 0, 0}, 10, 10, 10).shape;
    auto codeOf = [](const ProjectedView& v) {
        return v.issues.empty() ? std::string() : v.issues.front().code;
    };
    CHECK(codeOf(k->project(box, {{0, 0, 0}, {0, 0, 1}}, {})) == "project.direction");
    CHECK(codeOf(k->project(box, {{0, 0, 1}, {0, 0, 2}}, {})) == "project.direction");
    ProjectOptions loose;
    loose.tolerance = 0;
    CHECK(codeOf(k->project(box, kFront, loose)) == "project.tolerance");
    CHECK(codeOf(k->project(ShapeHandle{}, kFront, {})) == "project.input");
    CHECK_FALSE(k->project(ShapeHandle{}, kFront, {}).ok());
}

TEST_CASE("Shapes seen together hide each other, and each line says which it's on", "[kernel][project]") {
    auto k = makeOcctKernel();
    // A tall block behind a short one: from the front, the short one hides the
    // bottom of the tall one's sides; the tall one's bottom edge is behind it.
    auto front = k->makeBox({0, 0, 0}, 40, 10, 10).shape;
    auto back = k->makeBox({10, 20, 0}, 20, 10, 30).shape;
    auto view = k->project(std::vector<ShapeHandle>{front, back}, kFront, {});
    INFO(text(view.visible) << "hidden:\n" << text(view.hidden));
    REQUIRE(view.ok());
    std::vector<ViewLine> onBack;
    for (const auto& l : view.visible) {
        CHECK((l.shape == 0 || l.shape == 1));
        if (l.shape == 1) onBack.push_back(l);
    }
    // What shows of the back block: its top, and its sides above the front block.
    CHECK(same(segments(onBack, LineKind::Sharp), {{10, 10, 10, 30}, {10, 30, 30, 30}, {30, 10, 30, 30}}));
    // Its sides below 10 mm are behind the front block: dashed. Its bottom edge
    // lies along the front block's, so it isn't drawn twice.
    std::vector<ViewLine> hiddenBack;
    for (const auto& l : view.hidden)
        if (l.shape == 1) hiddenBack.push_back(l);
    CHECK(same(segments(hiddenBack, LineKind::Sharp), {{10, 0, 10, 10}, {30, 0, 30, 10}}));
    // Edge numbers are each shape's own.
    const auto backEdges = k->elements(back).edges;
    for (const auto& l : onBack) {
        REQUIRE(l.edge >= 0);
        REQUIRE(static_cast<std::size_t>(l.edge) < backEdges.size());
        CHECK(backEdges[static_cast<std::size_t>(l.edge)].center.y ==
              Catch::Approx(20));  // its front face's edges
    }

    // One shape alone is the same as a list of one.
    CHECK(text(k->project(front, kFront, {}).visible) ==
          text(k->project(std::vector<ShapeHandle>{front}, kFront, {}).visible));
    // No shapes, no lines.
    auto none = k->project(std::vector<ShapeHandle>{}, kFront, {});
    CHECK(none.ok());
    CHECK(none.visible.empty());
    // A shape that isn't there.
    CHECK(k->project(std::vector<ShapeHandle>{front, ShapeHandle{}}, kFront, {}).issues.front().code ==
          "project.input");
}

TEST_CASE("Views drawn before are drawn the same, and a change is drawn afresh", "[kernel][project]") {
    // The kernel keeps views it drew lately, by the very shapes and how they were
    // drawn, since a drawing is laid out again after every change. What it gives
    // back must always be what a kernel that has drawn nothing yet gives.
    auto warm = makeOcctKernel();
    auto fresh = [](const std::vector<ShapeHandle>& shapes, const ViewDirection& look,
                    const ProjectOptions& o) { return makeOcctKernel()->project(shapes, look, o); };
    auto same = [&](const std::vector<ShapeHandle>& shapes, const ViewDirection& look,
                    const ProjectOptions& o) {
        const auto mine = warm->project(shapes, look, o);
        const auto theirs = fresh(shapes, look, o);
        CHECK(text(mine.visible) == text(theirs.visible));
        CHECK(text(mine.hidden) == text(theirs.hidden));
        return mine;
    };
    const auto block = blockWithHole(*warm);
    const auto base = same({block}, kFront, {});
    CHECK_FALSE(base.hidden.empty());  // the hole, behind the front
    same({block}, kFront, {});         // again: kept
    // Placed somewhere else: moved lines, not the kept ones.
    const Motion over{{30, 0, 0}, {0, 0, 0}, {0, 0, 1}, 0};
    const auto moved = warm->transform(block, over).shape;
    const auto there = same({moved}, kFront, {});
    CHECK(text(there.visible) != text(base.visible));
    // Moved the same way again, afresh (as a drawing's layout does): the same lines.
    same({warm->transform(block, over).shape}, kFront, {});
    // Drawn another way: without hidden lines, smooth edges, more closely, from the top.
    ProjectOptions noHidden;
    noHidden.hidden = false;
    CHECK(same({block}, kFront, noHidden).hidden.empty());
    ProjectOptions smooth;
    smooth.smooth = true;
    same({block}, kFront, smooth);
    ProjectOptions close;
    close.tolerance = 0.001;
    same({block}, kFront, close);
    same({block}, kTop, {});
    // Two shapes, both ways round: which shape each line is on follows the order.
    const auto other = warm->makeBox({0, -30, 0}, 10, 10, 10).shape;
    same({block, other}, kFront, {});
    same({other, block}, kFront, {});
    // More views than it keeps, then the first again.
    for (int i = 0; i < 30; ++i) same({block}, ViewDirection{{1, 1, -1.0 - i}, {0, 0, 1}}, {});
    same({block}, kFront, {});
}
