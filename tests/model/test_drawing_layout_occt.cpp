// Drawing a sheet (drawSheet()): the scale picked by itself, views placed around
// the one they're made from and lined up with it, lines moved onto the sheet,
// and assemblies drawn as their parts where they're placed. The places are
// worked out by hand from the sizes in DrawingLayout.h.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <string_view>

#include "sb/kernel_occt/OcctKernel.h"
#include "sb/model/AssemblyCommands.h"
#include "sb/model/CommandRegistry.h"
#include "sb/model/Commands.h"
#include "sb/model/Document.h"
#include "sb/model/DrawingCommands.h"
#include "sb/model/DrawingLayout.h"

using namespace sb;
using namespace sb::model;
using Catch::Approx;

namespace {

void run(Document& doc, const std::string& name, const Args& args = {}) {
    auto made = CommandRegistry::builtin().create(name, args, doc);
    REQUIRE(made.ok());
    REQUIRE(doc.execute(std::move(made.command)).empty());
}

std::unique_ptr<Document> box(double x, double y, double z, const std::string& name = "Block") {
    auto doc = std::make_unique<Document>(DocKind::Part, name);
    REQUIRE(doc->execute(std::make_unique<AddFeatureCommand>(
                             std::make_unique<BoxFeature>("Box1", kernel::Vec3{}, kernel::Vec3{x, y, z})))
                .empty());
    return doc;
}

const DrawnView& view(const DrawnSheet& s, std::string_view name) {
    for (const auto& v : s.views)
        if (v.name == name) return v;
    FAIL("no view " << name);
    return s.views.front();
}

DrawnSheet draw(Document& doc, kernel::IKernel& k, std::size_t sheet = 0) {
    const auto report = doc.regenerate(k);
    return drawSheet(doc, report, k, doc.drawings().sheets.at(sheet));
}

}  // namespace

TEST_CASE("A new sheet's views are placed around the front, at the largest scale that fits",
          "[model][drawing]") {
    auto k = kernel::makeOcctKernel();
    auto doc = box(40, 20, 10);
    run(*doc, "drawing.add_sheet", {{"projection", std::string("third")}, {"paper", std::string("a4")}});
    const auto s = draw(*doc, *k);
    INFO(s.issues.size());
    CHECK(s.issues.empty());

    // A4 landscape is 297 x 210 mm. The views go inside the 10 mm border, above the
    // 32 mm title block: 277 x 158 mm, less 20 mm all round: 237 x 118 mm.
    CHECK(s.area.size().x == Approx(277));
    CHECK(s.area.size().y == Approx(158));
    // At 5:1 the front and right side are 200 + 20 + 100 = 320 mm wide: too wide.
    // At 2:1 they're 80 + 20 + 40 = 140 mm, and the front and top 20 + 20 + 40 = 80 mm tall.
    CHECK(s.scalePicked);
    CHECK(s.scale == DrawingScale{2, 1});

    // The box's sizes: its width under the front, its depth left of the top, its
    // height right of the right side (the side away from the front). So the
    // group needs, past its lines (at least 10 mm, half of kViewGap, each side):
    // - left of the top: its size 10 mm out, its number 1 mm past that and
    //   3.5 mm tall, and 3 mm more: 17.5 mm;
    // - right of the right side: its extension lines 10 + 2 mm out, and 3 mm more: 15 mm;
    // - under the front: its size's extension lines 12 mm, then the view's name
    //   6 mm under them, and 2 mm more: 20 mm.
    // Its columns go from -40 - 17.5 = -57.5 to 40 + 10 + 10 + 40 + 15 = 115 mm
    // round the front's middle (172.5 mm), its rows from -10 - 20 = -30 to
    // 10 + 10 + 10 + 40 + 10 = 80 mm (110 mm): in the middle of the area, the
    // front's middle is at 148.5 - 86.25 + 57.5 = 119.75, and 121 - 25 = 96.
    const auto& front = view(s, "Front");
    const auto& top = view(s, "Top");
    const auto& right = view(s, "Right");
    CHECK(front.at.x == Approx(119.75));
    CHECK(front.at.y == Approx(96));
    CHECK(front.size.x == Approx(80));
    CHECK(front.size.y == Approx(20));
    // Third-angle: the top above the front, the right side to its right, 20 mm away,
    // lined up with it.
    CHECK(top.at.x == Approx(front.at.x));
    CHECK(top.at.y == Approx(96 + 10 + 20 + 20));
    CHECK(right.at.y == Approx(front.at.y));
    CHECK(right.at.x == Approx(119.75 + 40 + 20 + 20));
    CHECK(right.size.x == Approx(40));  // the box's 20 mm depth, at 2:1

    // The front's lines are its rectangle, on the sheet: 80 x 20 mm around its middle.
    REQUIRE(front.visible.size() == 4);
    for (const auto& l : front.visible) {
        const auto& line = std::get<kernel::Line2>(l.curve);
        for (const auto& p : {line.start, line.end}) {
            CHECK((p.x == Approx(79.75) || p.x == Approx(159.75)));
            CHECK((p.y == Approx(86) || p.y == Approx(106)));
        }
    }
    CHECK(s.title.title == "Block");
    CHECK(s.title.material == "PLA");
    CHECK(s.shapes == std::vector<std::string>{"Box1"});
}

TEST_CASE("First-angle puts the top below the front and the left side to its right", "[model][drawing]") {
    auto k = kernel::makeOcctKernel();
    auto doc = box(40, 20, 10);
    run(*doc, "drawing.add_sheet", {{"projection", std::string("first")}, {"paper", std::string("a4")}});
    const auto s = draw(*doc, *k);
    const auto& front = view(s, "Front");
    const auto& top = view(s, "Top");
    const auto& left = view(s, "Left");
    CHECK(top.at.x == Approx(front.at.x));
    CHECK(top.at.y == Approx(front.at.y - 10 - 20 - 20));
    CHECK(left.at.y == Approx(front.at.y));
    CHECK(left.at.x == Approx(front.at.x + 40 + 20 + 20));
}

TEST_CASE("Views the student moved, and scales the student set", "[model][drawing]") {
    auto k = kernel::makeOcctKernel();
    auto doc = box(40, 20, 10);
    run(*doc, "drawing.add_sheet", {{"projection", std::string("third")}, {"paper", std::string("a4")}});

    // A scale the student set is used, picked or not.
    run(*doc, "drawing.set_scale", {{"scale", std::string("1:1")}});
    auto s = draw(*doc, *k);
    CHECK_FALSE(s.scalePicked);
    CHECK(view(s, "Front").size.x == Approx(40));

    // The front moved: the views made from it come along, placed around it.
    run(*doc, "drawing.move_view", {{"view", std::string("Front")}, {"at", sketch::Point2{100, 100}}});
    s = draw(*doc, *k);
    CHECK(view(s, "Front").at.x == Approx(100));
    CHECK_FALSE(view(s, "Front").placedByItself);
    CHECK(view(s, "Top").at.x == Approx(100));
    // At 1:1 the right side's 10 mm height is too short for its number between
    // its arrows, so the number goes above it: 5 mm (its arrow and 2 mm) past
    // its top, 12.1964 mm long ("10.00": 4 digits 556 and a dot 278 thousandths
    // of a 3.5 / 0.718 mm letter size), and 3 mm more. The top is that far
    // past the front and right side's row, then 10 mm, half of kViewGap.
    CHECK(view(s, "Top").at.y == Approx(100 + 5 + (5 + 12.1964 + 3) + 10 + 10));
    CHECK(view(s, "Right").at.x == Approx(100 + 20 + 20 + 10));

    // The top moved by hand stays above the front: only its height changes.
    run(*doc, "drawing.move_view", {{"view", std::string("Top")}, {"at", sketch::Point2{50, 170}}});
    s = draw(*doc, *k);
    CHECK(view(s, "Top").at.x == Approx(100));
    CHECK(view(s, "Top").at.y == Approx(170));

    // An iso view with a scale of its own, put somewhere.
    run(*doc, "drawing.add_view",
        {{"side", std::string("iso")}, {"at", sketch::Point2{240, 160}}, {"scale", std::string("1:2")}});
    s = draw(*doc, *k);
    const auto& iso = view(s, "Iso");
    CHECK(iso.scale == DrawingScale{1, 2});
    CHECK(iso.at.x == Approx(240));
    CHECK(iso.hidden.size() == 3);  // a box from a corner: the three edges round the back corner

    // Without hidden lines, there are none.
    run(*doc, "drawing.set_view", {{"view", std::string("Iso")}, {"hidden", false}});
    CHECK(view(draw(*doc, *k), "Iso").hidden.empty());
}

TEST_CASE("Views too big for the sheet say so", "[model][drawing]") {
    auto k = kernel::makeOcctKernel();
    auto doc = box(30000, 100, 100, "Bridge");  // 30 m: 300 mm long even at 1:100
    run(*doc, "drawing.add_sheet", {{"projection", std::string("third")}, {"paper", std::string("a4")}});
    const auto s = draw(*doc, *k);
    CHECK(s.scale == DrawingScale{1, 100});
    REQUIRE(s.issues.size() == 1);
    CHECK(s.issues.front().code == "drawing.too_big");
    CHECK(s.issues.front().severity == Severity::Warning);
}

TEST_CASE("A design with nothing built yet draws empty views", "[model][drawing]") {
    auto k = kernel::makeOcctKernel();
    Document doc{DocKind::Part, "Empty"};
    run(doc, "drawing.add_sheet", {{"projection", std::string("third")}});
    const auto s = draw(doc, *k);
    REQUIRE(s.views.size() == 3);
    for (const auto& v : s.views) {
        CHECK(v.visible.empty());
        CHECK(v.size.x == 0);
    }
    CHECK(s.scale == DrawingScale{5, 1});  // anything fits
}

TEST_CASE("An assembly is drawn as its parts, where they're placed", "[model][drawing]") {
    auto k = kernel::makeOcctKernel();
    Document doc{DocKind::Part, "Stack"};
    REQUIRE(doc.execute(std::make_unique<MakeAssemblyCommand>()).empty());
    REQUIRE(doc.execute(std::make_unique<InsertPartCommand>(box(40, 20, 10), 1)).empty());
    REQUIRE(doc.execute(std::make_unique<InsertPartCommand>(box(20, 20, 10, "Cap"), 1)).empty());
    // The cap on top of the block.
    run(doc, "component.place", {{"component", std::string("Cap 1")}, {"origin", kernel::Vec3{10, 0, 10}}});
    run(doc, "drawing.add_sheet", {{"projection", std::string("third")}, {"paper", std::string("a4")}});
    const auto s = draw(doc, *k);
    CHECK(s.shapes == std::vector<std::string>{"Block 1", "Cap 1"});
    const auto& front = view(s, "Front");
    // 40 mm wide and 20 mm tall in all, at the scale picked.
    CHECK(front.size.x == Approx(40 * s.scale.factor()));
    CHECK(front.size.y == Approx(20 * s.scale.factor()));
    bool capLines = false;
    for (const auto& l : front.visible) capLines = capLines || l.shape == 1;
    CHECK(capLines);
    CHECK(s.title.material.empty());  // each part has its own
}

TEST_CASE("A sheet's frame: the border, the title block and the projection symbol", "[model][drawing]") {
    auto k = kernel::makeOcctKernel();
    auto doc = box(40, 20, 10);
    run(*doc, "drawing.add_sheet",
        {{"projection", std::string("third")},
         {"paper", std::string("letter")},
         {"date", std::string("2026-11-30")}});
    run(*doc, "drawing.add_sheet", {{"paper", std::string("a4")}});
    run(*doc, "drawing.set_title", {{"drawn_by", std::string("Ana")}});
    run(*doc, "drawing.add_view",
        {{"side", std::string("iso")}, {"at", sketch::Point2{220, 60}}, {"scale", std::string("1:2")}});
    const auto s = draw(*doc, *k);
    CHECK(s.number == 1);
    CHECK(s.count == 2);
    CHECK(draw(*doc, *k, 1).number == 2);

    // The border, 10 mm in from each edge, drawn with the border pen.
    int border = 0;
    for (const auto& l : s.frame) border += l.pen == Pen::Border;
    CHECK(border == 4);
    // The title block's lines, in plain words.
    std::vector<std::string> texts;
    for (const auto& t : s.texts) texts.push_back(t.text);
    CHECK(std::find(texts.begin(), texts.end(), "Scale: " + scaleText(s.scale)) != texts.end());
    for (const char* line :
         {"Block", "Material: PLA", "Drawn by: Ana", "Date: 2026-11-30", "Class: -", "Teacher: -",
          "Sheet 1 of 2", "Third angle", "Front", "Top", "Right", "Iso, scale 1:2"}) {
        INFO(line);
        CHECK(std::find(texts.begin(), texts.end(), line) != texts.end());
    }
    // Each view's name is under it.
    for (const auto& t : s.texts) {
        if (t.text != "Front") continue;
        CHECK(t.align == TextAlign::Center);
        CHECK(t.at.x == Approx(view(s, "Front").at.x));
        CHECK(t.at.y < view(s, "Front").at.y - view(s, "Front").size.y / 2);
    }

    // The projection symbol: in third-angle, the cone's narrow end points at its
    // end view (the circles, on the right): its left side is taller than its right.
    const auto sideHeights = [](const DrawnSheet& sheet) {
        std::vector<std::pair<double, double>> sides;  // the trapezoid's upright sides: x, and height
        for (const auto& l : sheet.frame) {
            const auto* line = std::get_if<kernel::Line2>(&l.curve);
            if (!line || l.pen != Pen::Thin || line->start.x != line->end.x) continue;
            if (line->start.x < sheet.titleBlock.max.x - 25 || line->start.x >= sheet.titleBlock.max.x)
                continue;
            if (std::abs(line->end.y - line->start.y) > 10) continue;  // the title block's own lines
            sides.push_back({line->start.x, std::abs(line->end.y - line->start.y)});
        }
        std::sort(sides.begin(), sides.end());  // left to right
        std::vector<double> heights;
        for (const auto& [x, h] : sides) heights.push_back(h);
        return heights;
    };
    auto third = sideHeights(s);
    REQUIRE(third.size() == 2);
    CHECK(third[0] > third[1]);  // narrow end on the right, toward the circles
    run(*doc, "drawing.set_projection", {{"projection", std::string("first")}});
    auto first = sideHeights(draw(*doc, *k));
    REQUIRE(first.size() == 2);
    CHECK(first[0] < first[1]);  // narrow end on the left, away from them
}

TEST_CASE("One view by itself at 1:1, for a cutter", "[model][drawing]") {
    auto k = kernel::makeOcctKernel();
    auto doc = box(60, 40, 5);
    const auto report = doc->regenerate(*k);
    const auto top = drawView(*doc, report, *k, ViewSide::Top, false);
    CHECK(top.size.x == Approx(60));
    CHECK(top.size.y == Approx(40));
    CHECK(top.at.x == Approx(30));  // where the model is: its corner at 0, 0
    CHECK(top.at.y == Approx(20));
    CHECK(top.visible.size() == 4);
    CHECK(top.hidden.empty());
}
