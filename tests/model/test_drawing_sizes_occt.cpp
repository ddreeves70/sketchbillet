// Sizes on a drawing sheet (drawSheet()): the model's own numbers, each put on
// one view where it's seen true size, overall sizes for the directions left
// without one, and center marks. The places are worked out by hand from the
// sizes in DrawingLayout.h.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "sb/kernel_occt/OcctKernel.h"
#include "sb/model/AssemblyCommands.h"
#include "sb/model/CommandRegistry.h"
#include "sb/model/Commands.h"
#include "sb/model/Document.h"
#include "sb/model/DrawingLayout.h"
#include "sb/model/Naming.h"
#include "sb/sketch_planegcs/PlaneGcsSolver.h"

using namespace sb;
using namespace sb::model;
using Catch::Approx;

namespace {

constexpr double kPi = 3.14159265358979323846;

struct Design {
    Document doc{DocKind::Part, "Plate"};
    std::unique_ptr<kernel::IKernel> kernel = kernel::makeOcctKernel();
    std::unique_ptr<sketch::ISketchSolver> solver = sketch::makePlaneGcsSolver();

    void run(std::string_view name, Args args) {
        auto made = CommandRegistry::builtin().create(name, args, doc);
        INFO(name << ": " << (made.issues.empty() ? std::string() : made.issues.front().message));
        REQUIRE(made.ok());
        const auto issues = doc.execute(std::move(made.command));
        INFO(name << ": " << (issues.empty() ? std::string() : issues.front().message));
        REQUIRE(issues.empty());
    }
    FeatureId last() const { return doc.featureAt(doc.featureCount() - 1).id(); }
    RebuildReport rebuild() { return doc.regenerate(*kernel, solver.get()); }
    DrawnSheet draw() {
        const auto report = rebuild();
        REQUIRE(report.ok());
        return drawSheet(doc, report, *kernel, doc.drawings().sheets.at(0));
    }
    void sheet() {
        run("drawing.add_sheet", {{"projection", std::string("third")}, {"paper", std::string("a4")}});
    }
    void constrain(const FeatureId& sketch, const char* kind, const char* on, double value) {
        run("sketch.constrain",
            {{"sketch", sketch}, {"kind", std::string(kind)}, {"on", std::string(on)}, {"value", value}});
    }
    // An edge of a step's body, by its middle.
    GeometryRef edgeAt(const FeatureId& body, kernel::Vec3 p) {
        const auto report = rebuild();
        const auto& names = *report.result(body)->names;
        for (std::size_t i = 0; i < names.elements.edges.size(); ++i) {
            const auto& c = names.elements.edges[i].center;
            if (std::abs(c.x - p.x) < 1e-9 && std::abs(c.y - p.y) < 1e-9 && std::abs(c.z - p.z) < 1e-9)
                return referTo(names, kernel::TopoKind::Edge, static_cast<int>(i));
        }
        FAIL("no edge there");
        return {};
    }
    // The top face of a step's body.
    GeometryRef top(const FeatureId& body) {
        const auto report = rebuild();
        const auto& names = *report.result(body)->names;
        for (std::size_t i = 0; i < names.elements.faces.size(); ++i)
            if (names.elements.faces[i].direction.z > 0.999)
                return referTo(names, kernel::TopoKind::Face, static_cast<int>(i));
        FAIL("no top face");
        return {};
    }
};

const DrawnView& view(const DrawnSheet& s, std::string_view name) {
    for (const auto& v : s.views)
        if (v.name == name) return v;
    FAIL("no view " << name);
    return s.views.front();
}

std::vector<std::string> texts(const DrawnView& v) {
    std::vector<std::string> out;
    for (const auto& s : v.sizes) out.push_back(s.text.text);
    return out;
}

const kernel::Line2& line(const SheetLine& l) {
    return std::get<kernel::Line2>(l.curve);
}

}  // namespace

TEST_CASE("A box's sizes each go on one view, where they're seen true size", "[model][drawing][occt]") {
    Design d;
    d.run("feature.add_box", {{"size", kernel::Vec3{40, 20, 10}}});
    const auto box = d.last();
    d.sheet();
    d.run("drawing.add_view", {{"side", std::string("iso")}, {"at", sketch::Point2{240, 160}}});
    const auto s = d.draw();

    // Its width can be seen true size from the front or the top, its depth from
    // the top or the side, its height from the front or the side: each goes on
    // the one with the fewest sizes so far, the first if they're even. None is
    // left for an overall size, and the iso view has none.
    const auto& front = view(s, "Front");
    const auto& top = view(s, "Top");
    const auto& right = view(s, "Right");
    CHECK(texts(front) == std::vector<std::string>{"40.00"});
    CHECK(texts(top) == std::vector<std::string>{"20.00"});
    CHECK(texts(right) == std::vector<std::string>{"10.00"});
    CHECK(view(s, "Iso").sizes.empty());
    CHECK(front.sizes[0].key == box.toString() + "/size_x");
    CHECK(top.sizes[0].key == box.toString() + "/size_y");
    CHECK(right.sizes[0].key == box.toString() + "/size_z");
    CHECK(front.sizes[0].step == box);
    CHECK(front.sizes[0].kind == SizeKind::Length);
    CHECK(front.sizes[0].value == Approx(40));
    CHECK(front.centerLines.empty());  // no circles

    // The width, under the front (at 2:1, the front is 80 x 20 mm, its middle at
    // 119.75, 96: see test_drawing_layout_occt.cpp): its dimension line 10 mm
    // under the lines, an arrow at each end pointing out; its extension lines
    // from 1 mm under the box to 2 mm past the dimension line; its number in the
    // middle, 1 mm above the line.
    CHECK(s.scale == DrawingScale{2, 1});
    const auto& w = front.sizes[0];
    REQUIRE(w.lines.size() == 3);
    CHECK(line(w.lines[0]).start.x == Approx(79.75));
    CHECK(line(w.lines[0]).start.y == Approx(86 - 1));
    CHECK(line(w.lines[0]).end.y == Approx(76 - 2));
    CHECK(line(w.lines[1]).start.x == Approx(159.75));
    CHECK(line(w.lines[2]).start.y == Approx(76));
    CHECK(line(w.lines[2]).start.x == Approx(79.75));
    CHECK(line(w.lines[2]).end.x == Approx(159.75));
    REQUIRE(w.arrows.size() == 2);
    CHECK(w.arrows[0].tip.x == Approx(79.75));
    CHECK(w.arrows[0].left.x == Approx(79.75 + 3));                          // 3 mm long, pointing out
    CHECK(std::abs(w.arrows[0].left.y - w.arrows[0].right.y) == Approx(1));  // 1 mm wide
    CHECK(w.text.at.x == Approx(119.75));
    CHECK(w.text.at.y == Approx(77));
    CHECK(w.text.align == TextAlign::Center);
    CHECK(w.text.angle == 0);
    CHECK(w.text.height == kSizeTextHeight);

    // The depth, left of the top: along the paper's y, its number turned a
    // quarter turn to read from the right.
    const auto& depth = top.sizes[0];
    CHECK(line(depth.lines[2]).start.x == Approx(79.75 - 10));
    CHECK(depth.text.angle == Approx(std::acos(0.0) * 2 / 2));
    CHECK(depth.text.at.x == Approx(79.75 - 10 - 1));

    // A note says what unit the sizes are in.
    CHECK(std::any_of(s.texts.begin(), s.texts.end(),
                      [](const SheetText& t) { return t.text == "Sizes are in mm."; }));

    // The model's numbers changed: the sizes follow.
    d.run("feature.set_value", {{"feature", box}, {"setting", std::string("size_x")}, {"value", 50.0}});
    CHECK(texts(view(d.draw(), "Front")) == std::vector<std::string>{"50.00"});
}

TEST_CASE("A sketch's dimensions go on the view that looks at its plane", "[model][drawing][occt]") {
    Design d;
    d.run("feature.add_sketch", {});
    const auto sketch = d.last();
    d.run("sketch.add_rectangle",
          {{"sketch", sketch}, {"from", sketch::Point2{0, 0}}, {"to", sketch::Point2{50, 30}}});
    d.run("sketch.add_circle", {{"sketch", sketch}, {"center", sketch::Point2{12, 15}}, {"radius", 4.0}});
    d.run("sketch.add_circle", {{"sketch", sketch}, {"center", sketch::Point2{38, 15}}, {"radius", 4.0}});
    d.constrain(sketch, "length", "Line1", 50);
    d.constrain(sketch, "length", "Line2", 30);
    d.constrain(sketch, "diameter", "Circle1", 8);
    d.constrain(sketch, "horizontal_distance", "Line1.start,Circle1.center", 12);
    d.constrain(sketch, "vertical_distance", "Line1.start,Circle1.center", 15);
    d.constrain(sketch, "horizontal_distance", "Circle1.center,Circle2.center", 26);
    d.run("feature.add_extrude", {{"sketch", sketch}, {"distance", 5.0}});
    const auto extrude = d.last();
    d.sheet();
    const auto s = d.draw();

    // The sketch is on the ground (XY): its sizes go on the top view, in the
    // order they were added, then the diameter. The extrude's distance goes
    // on the front. Every direction has a size, so there's no overall size.
    const auto& top = view(s, "Top");
    CHECK(texts(top) == std::vector<std::string>{"50.00", "30.00", "12.00", "15.00", "26.00",
                                                 "\xC3\x98"
                                                 "8.00"});
    CHECK(texts(view(s, "Front")) == std::vector<std::string>{"5.00"});
    CHECK(view(s, "Right").sizes.empty());
    CHECK(view(s, "Front").sizes[0].key == extrude.toString() + "/distance");
    const auto& doc = d.doc;
    const auto& sk = static_cast<const SketchFeature&>(*doc.find(sketch));
    CHECK(top.sizes[0].key == sketch.toString() + "/" +
                                  sk.sketch().constraints[sk.sketch().constraints.size() - 6].id.toString());
    CHECK(top.sizes[0].step == sketch);

    // The 12 mm and 50 mm widths are both under the top: the shorter nearer,
    // 10 mm under its lines, the longer 7 mm further out.
    const auto bottom = top.at.y - top.size.y / 2;
    CHECK(line(top.sizes[2].lines[2]).start.y == Approx(bottom - 10));
    CHECK(line(top.sizes[0].lines[2]).start.y == Approx(bottom - 10 - 7));
    // The 26 mm between the holes doesn't overlap the 12 mm, so it can go just
    // as near: above, where its ends (the holes' centers) are nearest.
    CHECK(line(top.sizes[4].lines[2]).start.y == Approx(top.at.y + top.size.y / 2 + 10));

    // The diameter: a leader from the circle on a slant, its arrow on the
    // circle (4 mm round, at the sheet's scale).
    const double k = s.scale.factor();
    const auto& dia = top.sizes[5];
    CHECK(dia.kind == SizeKind::Diameter);
    CHECK(dia.value == Approx(8));
    REQUIRE(dia.arrows.size() == 1);
    const double left = top.at.x - top.size.x / 2;
    const kernel::Point2 hole{left + k * 12, bottom + k * 15};
    CHECK(std::hypot(dia.arrows[0].tip.x - hole.x, dia.arrows[0].tip.y - hole.y) == Approx(4 * k));

    // A center mark on each hole: two lines, 3 mm past the circle.
    REQUIRE(top.centerLines.size() == 4);
    for (const auto& l : top.centerLines) CHECK(l.pen == Pen::Center);
    CHECK(line(top.centerLines[0]).end.x - line(top.centerLines[0]).start.x == Approx(2 * (4 * k + 3)));
}

TEST_CASE("Holes and fillets say how many there are", "[model][drawing][occt]") {
    Design d;
    d.run("feature.add_box", {{"size", kernel::Vec3{60, 30, 6}}});
    const auto box = d.last();
    d.run("feature.add_sketch", {{"body", box}, {"face", d.top(box)}});
    const auto sketch = d.last();
    d.run("sketch.add_point", {{"sketch", sketch}, {"at", sketch::Point2{10, 15}}});
    d.run("sketch.add_point", {{"sketch", sketch}, {"at", sketch::Point2{50, 15}}});
    d.run("feature.add_hole", {{"sketch", sketch}});  // M3, through: 3.4 mm
    const auto hole = d.last();
    std::vector<GeometryRef> corners;
    for (const auto& [x, y] : {std::pair{0.0, 0.0}, {60.0, 0.0}, {0.0, 30.0}, {60.0, 30.0}})
        corners.push_back(d.edgeAt(hole, {x, y, 3}));
    d.run("feature.add_fillet", {{"body", hole}, {"edges", corners}, {"radius", 3.0}});
    const auto fillet = d.last();
    d.sheet();
    const auto s = d.draw();

    // The holes and the rounded corners are seen end-on only from the top.
    const auto t = texts(view(s, "Top"));
    CHECK(std::find(t.begin(), t.end(),
                    "2\xC3\x97 \xC3\x98"
                    "3.40 through") != t.end());
    CHECK(std::find(t.begin(), t.end(), "4\xC3\x97 R3.00") != t.end());
    for (const auto& size : view(s, "Top").sizes) {
        if (size.step == fillet) {
            CHECK(size.kind == SizeKind::Radius);
            CHECK(size.key == fillet.toString() + "/radius");
        }
    }
    // Each hole has a center mark; the rounded corners (arcs) don't. From the
    // front, each hole (seen side-on) has a center line along it; the rounded
    // corners, a quarter of the way round, don't.
    CHECK(view(s, "Top").centerLines.size() == 4);
    CHECK(view(s, "Front").centerLines.size() == 2);

    // No two numbers on the top overlap.
    const auto& sizes = view(s, "Top").sizes;
    for (std::size_t i = 0; i < sizes.size(); ++i)
        for (std::size_t j = i + 1; j < sizes.size(); ++j) {
            const auto& a = sizes[i].text;
            const auto& b = sizes[j].text;
            const auto span = [](const SheetText& x) {
                const double w = textWidth(x.text, x.height);
                const double x0 = x.align == TextAlign::Left    ? x.at.x
                                  : x.align == TextAlign::Right ? x.at.x - w
                                                                : x.at.x - w / 2;
                return std::pair{x0, x0 + w};
            };
            if (a.angle != 0 || b.angle != 0) continue;
            const auto [a0, a1] = span(a);
            const auto [b0, b1] = span(b);
            const bool apart =
                a1 <= b0 || b1 <= a0 || a.at.y + a.height <= b.at.y || b.at.y + b.height <= a.at.y;
            INFO(a.text << " and " << b.text);
            CHECK(apart);
        }
}

TEST_CASE("A part with no numbers of its own gets its overall sizes", "[model][drawing][occt]") {
    Design d;
    d.run("feature.add_sketch", {});
    const auto sketch = d.last();
    d.run("sketch.add_rectangle",
          {{"sketch", sketch}, {"from", sketch::Point2{0, 0}}, {"to", sketch::Point2{40, 20}}});
    d.run("feature.add_extrude", {{"sketch", sketch}, {"distance", 8.0}});
    d.sheet();
    const auto s = d.draw();

    // The extrude's distance is its height, on the front. Its width goes on the
    // top, which has fewer sizes than the front, its depth on the side.
    CHECK(texts(view(s, "Front")) == std::vector<std::string>{"8.00"});
    REQUIRE(texts(view(s, "Top")) == std::vector<std::string>{"40.00"});
    REQUIRE(texts(view(s, "Right")) == std::vector<std::string>{"20.00"});
    CHECK(view(s, "Top").sizes[0].key == "overall/x");
    CHECK(view(s, "Top").sizes[0].step.isNil());
    CHECK(view(s, "Right").sizes[0].key == "overall/y");
}

TEST_CASE("Sizes are in the design's unit", "[model][drawing][occt]") {
    Design d;
    d.run("feature.add_box", {{"size", kernel::Vec3{25.4, 50.8, 12.7}}});
    d.run("document.set_units", {{"unit", std::string("in")}});
    d.sheet();
    const auto s = d.draw();
    CHECK(texts(view(s, "Front")) == std::vector<std::string>{"1.00"});
    CHECK(std::any_of(s.texts.begin(), s.texts.end(),
                      [](const SheetText& t) { return t.text == "Sizes are in in."; }));
}

TEST_CASE("An assembly's sheet gets no sizes", "[model][drawing][occt]") {
    auto k = kernel::makeOcctKernel();
    Document doc{DocKind::Part, "Stack"};
    REQUIRE(doc.execute(std::make_unique<MakeAssemblyCommand>()).empty());
    auto part = std::make_unique<Document>(DocKind::Part, "Block");
    REQUIRE(part->execute(std::make_unique<AddFeatureCommand>(
                              std::make_unique<BoxFeature>("Box1", kernel::Vec3{}, kernel::Vec3{40, 20, 10})))
                .empty());
    REQUIRE(doc.execute(std::make_unique<InsertPartCommand>(std::move(part), 1)).empty());
    auto made =
        CommandRegistry::builtin().create("drawing.add_sheet", {{"projection", std::string("third")}}, doc);
    REQUIRE(made.ok());
    REQUIRE(doc.execute(std::move(made.command)).empty());
    const auto report = doc.regenerate(*k);
    const auto s = drawSheet(doc, report, *k, doc.drawings().sheets.at(0));
    for (const auto& v : s.views) CHECK(v.sizes.empty());
    CHECK(std::none_of(s.texts.begin(), s.texts.end(),
                       [](const SheetText& t) { return t.text.rfind("Sizes are in", 0) == 0; }));
}

TEST_CASE("Text widths are Helvetica's", "[model][drawing]") {
    // "40.00": four digits 556 wide and a dot 278, thousandths of the letters'
    // size, which is the capitals' height / 0.718.
    CHECK(textWidth("40.00", 3.5) == Approx(2.502 * 3.5 / 0.718));
    // Ø is 778 wide, × 584.
    CHECK(textWidth("\xC3\x98", 0.718) == Approx(0.778));
    CHECK(textWidth("\xC3\x97", 0.718) == Approx(0.584));
    CHECK(textWidth("", 3.5) == 0);
}

TEST_CASE("Sizes are called by their step and number", "[model][drawing][occt]") {
    Design d;
    d.run("feature.add_sketch", {});
    const auto sketch = d.last();
    d.run("sketch.add_rectangle",
          {{"sketch", sketch}, {"from", sketch::Point2{0, 0}}, {"to", sketch::Point2{40, 20}}});
    d.constrain(sketch, "length", "Line1", 40);
    d.run("feature.add_extrude", {{"sketch", sketch}, {"distance", 8.0}});
    const auto extrude = d.last();
    const auto& sk = static_cast<const SketchFeature&>(*d.doc.find(sketch));
    const auto& length = sk.sketch().constraints.back();
    REQUIRE(length.name == "Length1");

    std::string why;
    CHECK(sizeKey(d.doc, "Extrude1.distance", why) == extrude.toString() + "/distance");
    CHECK(sizeKey(d.doc, "Sketch1.Length1", why) == sketch.toString() + "/" + length.id.toString());
    CHECK(sizeKey(d.doc, "overall.z", why) == "overall/z");
    CHECK(sizeName(d.doc, extrude.toString() + "/distance") == "Extrude1.distance");
    CHECK(sizeName(d.doc, sketch.toString() + "/" + length.id.toString()) == "Sketch1.Length1");
    CHECK(sizeName(d.doc, "overall/y") == "overall.y");

    CHECK_FALSE(sizeKey(d.doc, "Extrude1.width", why));
    CHECK(why == "Extrude1 has no size called width. Its sizes are: distance.");
    CHECK_FALSE(sizeKey(d.doc, "Box9.size_x", why));
    CHECK(why == "Plate has no step called Box9.");
    CHECK_FALSE(sizeKey(d.doc, "overall.w", why));
    CHECK_FALSE(sizeKey(d.doc, "width", why));

    // Each drawn size has its name.
    d.sheet();
    const auto s = d.draw();
    CHECK(view(s, "Front").sizes.at(0).name == "Extrude1.distance");
}

TEST_CASE("Sizes the student removed or moved stay that way", "[model][drawing][occt]") {
    Design d;
    d.run("feature.add_box", {{"size", kernel::Vec3{40, 20, 10}}});
    const auto box = d.last();
    d.sheet();
    d.draw();

    // Removed: its height goes, and no overall size takes its place.
    d.run("drawing.remove_size", {{"size", std::string("Box1.size_z")}});
    CHECK(d.doc.undoLabel() == "Remove Box1.size_z from Sheet 1");
    auto s = d.draw();
    CHECK(view(s, "Right").sizes.empty());
    CHECK(d.doc.drawings().sheets[0].sizes ==
          std::vector<SizeChange>{{box.toString() + "/size_z", true, std::nullopt, std::nullopt}});

    // Moved: the width's dimension line 25 mm under the front, not 10.
    d.run("drawing.move_size", {{"size", std::string("Box1.size_x")}, {"out", -25.0}});
    s = d.draw();
    const auto& front = view(s, "Front");
    const auto& line = std::get<kernel::Line2>(front.sizes.at(0).lines.back().curve);
    CHECK(line.start.y == Approx(front.at.y - front.size.y / 2 - 25));
    // Above it, with plus.
    d.run("drawing.move_size", {{"size", std::string("Box1.size_x")}, {"out", 15.0}});
    s = d.draw();
    const auto& above = std::get<kernel::Line2>(view(s, "Front").sizes.at(0).lines.back().curve);
    CHECK(above.start.y == Approx(view(s, "Front").at.y + view(s, "Front").size.y / 2 + 15));

    // The model changes: they stay as the student left them.
    d.run("feature.set_value", {{"feature", box}, {"setting", std::string("size_z")}, {"value", 12.0}});
    s = d.draw();
    CHECK(view(s, "Right").sizes.empty());
    CHECK(d.doc.drawings().sheets[0].findSize(box.toString() + "/size_x")->out == 15.0);

    // Too near its view.
    auto made = CommandRegistry::builtin().create(
        "drawing.move_size", {{"size", std::string("Box1.size_x")}, {"out", 1.0}}, d.doc);
    CHECK(d.doc.execute(std::move(made.command)).front().code == "drawing.move_size");

    // Arrange Sizes puts the moved one back; with removed, the removed one too.
    d.run("drawing.arrange_sizes", {});
    CHECK(d.doc.drawings().sheets[0].sizes.size() == 1);
    d.run("drawing.arrange_sizes", {{"removed", true}});
    CHECK(d.doc.drawings().sheets[0].sizes.empty());
    CHECK(texts(view(d.draw(), "Right")) == std::vector<std::string>{"12.00"});
}

TEST_CASE("A moved diameter's leader bends where the student put it", "[model][drawing][occt]") {
    Design d;
    d.run("feature.add_cylinder", {{"radius", 10.0}, {"height", 20.0}});
    d.sheet();
    d.run("drawing.move_size",
          {{"size", std::string("Cylinder1.radius")}, {"bend", sketch::Point2{-40, 30}}});
    const auto s = d.draw();
    const auto& top = view(s, "Top");
    REQUIRE(top.sizes.size() == 1);
    const auto& size = top.sizes[0];
    const auto& leader = std::get<kernel::Line2>(size.lines[0].curve);
    CHECK(leader.end.x == Approx(top.at.x - 40));
    CHECK(leader.end.y == Approx(top.at.y + 30));
    // From the circle, toward the bend; its number to the left of it.
    const double k = s.scale.factor();
    CHECK(std::hypot(leader.start.x - top.at.x, leader.start.y - top.at.y) == Approx(10 * k));
    CHECK(size.text.align == TextAlign::Right);
    CHECK(size.text.at.x < leader.end.x);
}

TEST_CASE("A sheet can show parameter names, and leave out center marks", "[model][drawing][occt]") {
    Design d;
    d.run("parameter.set", {{"name", std::string("width")}, {"value", std::string("40 mm")}});
    d.run("feature.add_box", {{"size", kernel::Vec3{40, 20, 10}}});
    const auto box = d.last();
    d.run("feature.set_value",
          {{"feature", box}, {"setting", std::string("size_x")}, {"formula", std::string("width")}});
    d.run("feature.add_cylinder", {{"base", kernel::Vec3{70, 10, 0}}, {"radius", 5.0}, {"height", 10.0}});
    d.sheet();
    auto s = d.draw();
    CHECK(texts(view(s, "Front")).at(0) == "40.00");
    CHECK_FALSE(view(s, "Top").centerLines.empty());

    d.run("drawing.set_sheet", {{"names", true}, {"center_marks", false}});
    s = d.draw();
    CHECK(texts(view(s, "Front")).at(0) == "width = 40.00");
    CHECK(view(s, "Top").centerLines.empty());
    // The other sizes have no parameter: as they were.
    for (const auto& v : s.views)
        for (const auto& size : v.sizes)
            if (size.name != "Box1.size_x") CHECK(size.text.text.find('=') == std::string::npos);
}

namespace {

// A plate 80 x 50 x 10 mm with two holes, made by two steps: HoleA at 20, 15 and
// HoleB at 60, 30 (x, y on its top), and a sheet at 1:1 with its Front, Top
// and Right views.
struct TwoHoles : Design {
    FeatureId box, holeA, holeB;
    TwoHoles() {
        run("feature.add_box", {{"size", kernel::Vec3{80, 50, 10}}});
        box = last();
        run("feature.add_sketch", {{"body", box}, {"face", top(box)}});
        run("sketch.add_point", {{"sketch", last()}, {"at", sketch::Point2{20, 15}}});
        run("feature.add_hole", {{"sketch", last()}, {"name", std::string("HoleA")}});  // M3: 3.4 mm
        holeA = last();
        run("feature.add_sketch", {{"body", holeA}, {"face", top(holeA)}});
        run("sketch.add_point", {{"sketch", last()}, {"at", sketch::Point2{60, 30}}});
        run("feature.add_hole", {{"sketch", last()}, {"name", std::string("HoleB")}});
        holeB = last();
        sheet();
        run("drawing.set_scale", {{"scale", std::string("1:1")}});
    }
    // Picks a size on a view, on HoleB's body (the finished one).
    void pick(const char* viewName, const char* kind, std::vector<GeometryRef> edges) {
        run("drawing.add_size", {{"view", std::string(viewName)},
                                 {"kind", std::string(kind)},
                                 {"body", holeB},
                                 {"edges", std::move(edges)}});
    }
    GeometryRef circleA() { return edgeAt(holeB, {20, 15, 10}); }
    GeometryRef circleB() { return edgeAt(holeB, {60, 30, 10}); }
    GeometryRef frontTop() { return edgeAt(holeB, {40, 0, 10}); }
    GeometryRef leftTop() { return edgeAt(holeB, {0, 25, 10}); }
};

const DrawnSize& size(const DrawnSheet& s, std::string_view name) {
    for (const auto& v : s.views)
        for (const auto& one : v.sizes)
            if (one.name == name) return one;
    FAIL("no size " << name);
    return s.views.front().sizes.front();
}

bool has(const DrawnView& v, std::string_view name) {
    return std::any_of(v.sizes.begin(), v.sizes.end(),
                       [&](const DrawnSize& one) { return one.name == name; });
}

}  // namespace

TEST_CASE("Sizes the student picks measure the model on their view", "[model][drawing][occt]") {
    TwoHoles d;
    d.pick("Top", "horizontal", {d.circleA(), d.circleB()});  // between the centers: 60 - 20
    d.pick("Top", "vertical", {d.circleA(), d.circleB()});    // 30 - 15
    d.pick("Top", "aligned", {d.circleA(), d.circleB()});     // straight between them
    d.pick("Top", "diameter", {d.circleB()});
    d.pick("Top", "radius", {d.circleA()});
    d.pick("Top", "angle", {d.frontTop(), d.leftTop()});        // the plate's corner
    d.pick("Top", "horizontal", {d.leftTop(), d.circleA()});    // from the left side to HoleA
    d.pick("Top", "aligned", {d.frontTop()});                   // one edge: its length
    d.pick("Front", "horizontal", {d.circleA(), d.circleB()});  // seen side-on: still their centers
    const auto s = d.draw();
    CHECK(s.issues.empty());

    const auto& top = view(s, "Top");
    for (const char* name : {"Size1", "Size2", "Size3", "Size4", "Size5", "Size6", "Size7", "Size8"})
        CHECK(has(top, name));
    CHECK(has(view(s, "Front"), "Size9"));
    CHECK(size(s, "Size1").value == Approx(40));
    CHECK(size(s, "Size1").kind == SizeKind::Length);
    CHECK(size(s, "Size1").text.text == "40.00");
    CHECK(size(s, "Size2").value == Approx(15));
    CHECK(size(s, "Size3").value == Approx(std::sqrt(40.0 * 40 + 15 * 15)));
    CHECK(size(s, "Size3").kind == SizeKind::Aligned);
    CHECK(size(s, "Size3").text.text == "42.72");
    CHECK(size(s, "Size4").text.text ==
          "\xC3\x98"
          "3.40");
    CHECK(size(s, "Size4").kind == SizeKind::Diameter);
    CHECK(size(s, "Size5").text.text == "R1.70");
    CHECK(size(s, "Size6").kind == SizeKind::Angle);
    CHECK(size(s, "Size6").value == Approx(kPi / 2));
    CHECK(size(s, "Size6").text.text == "90\xC2\xB0");
    CHECK(size(s, "Size7").value == Approx(20));
    CHECK(size(s, "Size8").value == Approx(80));
    CHECK(size(s, "Size9").value == Approx(40));
    for (const auto& v : s.views)
        for (const auto& one : v.sizes) {
            CHECK_FALSE(one.gone);
            if (one.key.rfind("picked/", 0) == 0) CHECK(one.step.isNil());
        }

    // The slanted one's dimension line runs beside the line between the centers,
    // as long as it is at 1:1, 10 mm off it; its number reads along it.
    const auto& aligned = size(s, "Size3");
    const auto& dim = line(aligned.lines.at(2));
    CHECK(std::hypot(dim.end.x - dim.start.x, dim.end.y - dim.start.y) == Approx(aligned.value));
    CHECK(aligned.text.angle == Approx(std::atan2(15.0, 40.0)));
    // The angle's dimension line is an arc between the plate's two edges, centered on its corner.
    const auto& angle = size(s, "Size6");
    const auto* arc = std::get_if<kernel::Arc2>(&angle.lines.back().curve);
    REQUIRE(arc);
    CHECK(arc->endAngle - arc->startAngle == Approx(kPi / 2));
    CHECK(arc->center.x == Approx(top.at.x - 40));
    CHECK(arc->center.y == Approx(top.at.y - 25));
    CHECK(angle.arrows.size() == 2);

    // Its name finds it, and it can be moved like the others.
    std::string why;
    CHECK(sizeKey(d.doc, "Size3", why) == d.doc.drawings().sheets[0].picked[2].key());
    CHECK(sizeName(d.doc, d.doc.drawings().sheets[0].picked[2].key()) == "Size3");
    d.run("drawing.move_size", {{"size", std::string("Size3")}, {"bend", sketch::Point2{0, 40}}});
    const auto moved = d.draw();
    const auto& far = line(size(moved, "Size3").lines.at(2));
    // Through 0, 40 from the view's middle: further out than before.
    const double offAt = [&] {
        const kernel::Point2 u{40 / size(moved, "Size3").value, 15 / size(moved, "Size3").value};
        const auto& v = view(moved, "Top");
        return (v.at.x - far.start.x) * -u.y + (v.at.y + 40 - far.start.y) * u.x;
    }();
    CHECK(offAt == Approx(0).margin(1e-6));
}

TEST_CASE("A picked size follows the model, and turns red when its edge is gone", "[model][drawing][occt]") {
    TwoHoles d;
    d.pick("Top", "horizontal", {d.circleA(), d.circleB()});
    d.pick("Top", "horizontal", {d.leftTop(), d.circleA()});
    d.pick("Front", "horizontal", {d.edgeAt(d.holeB, {0, 0, 5}), d.edgeAt(d.holeB, {80, 0, 5})});

    // The plate gets wider: the size across it follows, the others don't change.
    d.run("feature.set_value",
          {{"feature", d.box}, {"setting", std::string("size_x")}, {"formula", std::string("100 mm")}});
    auto s = d.draw();
    // (It no longer fits at 1:1, so there's a drawing.too_big too: only the sizes' own warnings count here.)
    const auto sizeIssues = [](const DrawnSheet& sheet) {
        Diagnostics out;
        for (const auto& i : sheet.issues)
            if (i.code.rfind("drawing.size", 0) == 0) out.push_back(i);
        return out;
    };
    CHECK(sizeIssues(s).empty());
    CHECK(size(s, "Size3").value == Approx(100));
    CHECK(size(s, "Size1").value == Approx(40));
    CHECK(size(s, "Size2").value == Approx(20));

    // HoleB is deleted: the size to its center is drawn red, where it was, and
    // says so; the one to HoleA, picked on HoleB's body too, is still there.
    d.run("feature.delete", {{"feature", d.holeB}});
    s = d.draw();
    CHECK(size(s, "Size1").gone);
    CHECK(size(s, "Size1").value == Approx(40));
    CHECK_FALSE(size(s, "Size2").gone);
    CHECK_FALSE(size(s, "Size3").gone);
    const auto issues = sizeIssues(s);
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].code == "drawing.size_gone");
    CHECK(issues[0].severity == Severity::Warning);
    CHECK(issues[0].message.find("Size1") != std::string::npos);
}

TEST_CASE("A size picked on edges that can't measure it isn't drawn, and says why",
          "[model][drawing][occt]") {
    TwoHoles d;
    d.pick("Top", "diameter", {d.frontTop()});                                  // a straight edge
    d.pick("Front", "diameter", {d.circleA()});                                 // a circle seen side-on
    d.pick("Front", "aligned", {d.edgeAt(d.holeB, {80, 25, 0})});               // slants toward you (along y)
    d.pick("Top", "angle", {d.frontTop(), d.edgeAt(d.holeB, {40, 50, 10})});    // parallel
    d.pick("Top", "vertical", {d.circleA(), d.edgeAt(d.holeB, {40, 50, 10})});  // fine: 50 - 15
    const auto s = d.draw();
    std::vector<std::string> said;
    for (const auto& i : s.issues) {
        CHECK(i.code == "drawing.size_picked");
        said.push_back(i.message.substr(0, i.message.find(' ')));
    }
    std::sort(said.begin(), said.end());
    CHECK(said == std::vector<std::string>{"Size1", "Size2", "Size3", "Size4"});
    CHECK(size(s, "Size5").value == Approx(35));
    for (const char* gone : {"Size1", "Size2", "Size3", "Size4"})
        for (const auto& v : s.views) CHECK_FALSE(has(v, gone));
}

TEST_CASE("Picked sizes are named, removed and deleted with their view", "[model][drawing][occt]") {
    TwoHoles d;
    d.pick("Top", "diameter", {d.circleA()});
    d.run("drawing.add_size", {{"view", std::string("Front")},
                               {"kind", std::string("horizontal")},
                               {"body", d.holeB},
                               {"edges", std::vector<GeometryRef>{d.circleA(), d.circleB()}},
                               {"name", std::string("Gap")}});
    d.pick("Top", "radius", {d.circleB()});
    const auto& picked = d.doc.drawings().sheets[0].picked;
    REQUIRE(picked.size() == 3);
    CHECK(picked[0].name == "Size1");
    CHECK(picked[1].name == "Gap");
    CHECK(picked[2].name == "Size2");
    CHECK_FALSE(picked[0].id.isNil());
    CHECK(picked[0].kind == PickedKind::Diameter);
    CHECK(picked[0].picks.at(0).body == d.holeB);

    const auto refused = [&](std::string_view name, Args args, const char* code) {
        auto made = CommandRegistry::builtin().create(name, args, d.doc);
        REQUIRE(made.ok());
        const auto issues = d.doc.execute(std::move(made.command));
        REQUIRE_FALSE(issues.empty());
        CHECK(issues.front().code == code);
    };
    // Not twice the same name, not a name with a dot, not on an Iso view, and as many edges as the kind
    // needs.
    const Args gap{{"view", std::string("Top")},
                   {"kind", std::string("radius")},
                   {"body", d.holeB},
                   {"edges", std::vector<GeometryRef>{d.circleA()}},
                   {"name", std::string("Gap")}};
    refused("drawing.add_size", gap, "drawing.name");
    auto dotted = gap;
    dotted["name"] = std::string("Box1.size_x");
    refused("drawing.add_size", dotted, "drawing.name");
    auto two = gap;
    two.erase("name");
    two["edges"] = std::vector<GeometryRef>{d.circleA(), d.circleB()};
    refused("drawing.add_size", two, "drawing.size_edges");
    d.run("drawing.add_view", {{"side", std::string("iso")}});
    auto iso = two;
    iso["view"] = std::string("Iso");
    refused("drawing.add_size", iso, "drawing.size_view");

    // Removing one deletes it, and its move with it; undo brings it back.
    d.run("drawing.move_size", {{"size", std::string("Gap")}, {"out", 20.0}});
    d.run("drawing.remove_size", {{"size", std::string("Gap")}});
    CHECK(d.doc.drawings().sheets[0].picked.size() == 2);
    CHECK(d.doc.drawings().sheets[0].sizes.empty());
    d.doc.undo();
    CHECK(d.doc.drawings().sheets[0].picked.size() == 3);

    // Deleting the Top view deletes the sizes on it (and the Right view, made from Front, stays).
    d.run("drawing.delete_view", {{"view", std::string("Top")}});
    REQUIRE(d.doc.drawings().sheets[0].picked.size() == 1);
    CHECK(d.doc.drawings().sheets[0].picked[0].name == "Gap");
}

TEST_CASE("A hole seen side-on gets a center line along it", "[model][drawing][occt]") {
    TwoHoles d;
    auto s = d.draw();
    // From the front, each hole is a center line straight up through its
    // middle, 3 mm past the plate's top and bottom (1:1); from the right too.
    const auto& front = view(s, "Front");
    REQUIRE(front.centerLines.size() == 2);
    std::vector<double> xs;
    for (const auto& l : front.centerLines) {
        const auto& c = line(l);
        CHECK(l.pen == Pen::Center);
        CHECK(c.start.x == Approx(c.end.x));
        CHECK(std::abs(c.end.y - c.start.y) == Approx(16));
        xs.push_back(c.start.x - (front.at.x - 40));
    }
    std::sort(xs.begin(), xs.end());
    CHECK(xs[0] == Approx(20));
    CHECK(xs[1] == Approx(60));
    CHECK(view(s, "Right").centerLines.size() == 2);
    // From the top they're seen end-on: center marks, two lines each.
    CHECK(view(s, "Top").centerLines.size() == 4);

    d.run("drawing.set_sheet", {{"center_marks", false}});
    s = d.draw();
    for (const auto& v : s.views) CHECK(v.centerLines.empty());
}

TEST_CASE("A picked size can be put where it goes as it's added", "[model][drawing][occt]") {
    TwoHoles d;
    d.run("drawing.add_size", {{"view", std::string("Top")},
                               {"kind", std::string("horizontal")},
                               {"body", d.holeB},
                               {"edges", std::vector<GeometryRef>{d.circleA(), d.circleB()}},
                               {"out", 25.0}});
    d.run("drawing.add_size", {{"view", std::string("Top")},
                               {"kind", std::string("diameter")},
                               {"body", d.holeB},
                               {"edges", std::vector<GeometryRef>{d.circleB()}},
                               {"bend", sketch::Point2{60, 30}}});
    const auto& sheet = d.doc.drawings().sheets[0];
    REQUIRE(sheet.picked.size() == 2);
    const auto* out = sheet.findSize(sheet.picked[0].key());
    REQUIRE(out);
    CHECK(out->out == 25.0);
    const auto* bend = sheet.findSize(sheet.picked[1].key());
    REQUIRE(bend);
    REQUIRE(bend->bend);
    CHECK(bend->bend->x == 60);
    // One step each: undo takes the size and where it went together.
    d.doc.undo();
    CHECK(d.doc.drawings().sheets[0].picked.size() == 1);
    CHECK(d.doc.drawings().sheets[0].sizes.size() == 1);
    // Drawn there: its dimension line 25 mm above the view's lines (at 1:1).
    const auto s = d.draw();
    const auto& top = view(s, "Top");
    const auto& dim = line(size(s, "Size1").lines.back());
    CHECK(dim.start.y == Approx(top.at.y + top.size.y / 2 + 25));

    // A length goes where out says; the others where bend says; not under 3 mm.
    const auto refused = [&](Args args, const char* code) {
        auto made = CommandRegistry::builtin().create("drawing.add_size", args, d.doc);
        REQUIRE(made.ok());
        const auto issues = d.doc.execute(std::move(made.command));
        REQUIRE_FALSE(issues.empty());
        CHECK(issues.front().code == code);
    };
    const Args base{
        {"view", std::string("Top")}, {"body", d.holeB}, {"edges", std::vector<GeometryRef>{d.circleA()}}};
    auto a = base;
    a["kind"] = std::string("diameter");
    a["out"] = 20.0;
    refused(a, "drawing.move_size");
    a = base;
    a["kind"] = std::string("horizontal");
    a["edges"] = std::vector<GeometryRef>{d.circleA(), d.circleB()};
    a["bend"] = sketch::Point2{1, 2};
    refused(a, "drawing.move_size");
    a.erase("bend");
    a["out"] = 1.0;
    refused(a, "drawing.move_size");
}
