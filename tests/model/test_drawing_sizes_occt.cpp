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
    // Each hole has a center mark; the rounded corners (arcs) don't.
    CHECK(view(s, "Top").centerLines.size() == 4);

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
