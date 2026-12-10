// An assembly's drawing sheet (drawSheet()): the parts list table above the
// title block, a balloon for each part, and views of an exploded view.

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
#include "sb/model/Document.h"
#include "sb/model/DrawingLayout.h"

using namespace sb;
using namespace sb::model;
using Catch::Approx;

namespace {

std::unique_ptr<Document> partOf(const std::string& name, const std::string& step, Args args) {
    auto doc = std::make_unique<Document>(DocKind::Part, name);
    auto made = CommandRegistry::builtin().create(step, args, *doc);
    REQUIRE(made.ok());
    REQUIRE(doc->execute(std::move(made.command)).empty());
    return doc;
}

// A block 40 x 20 x 10 mm with two pins 4 mm across and 30 mm long standing up
// through it, 10 mm from each end; a sheet on A3 at 1:1.
struct Pinned {
    std::unique_ptr<kernel::IKernel> k = kernel::makeOcctKernel();
    Document doc{DocKind::Part, "Pinned"};
    Pinned() {
        REQUIRE(doc.execute(std::make_unique<MakeAssemblyCommand>()).empty());
        REQUIRE(doc.execute(std::make_unique<InsertPartCommand>(
                                partOf("Block", "feature.add_box", {{"size", kernel::Vec3{40, 20, 10}}}), 1))
                    .empty());
        REQUIRE(
            doc.execute(std::make_unique<InsertPartCommand>(
                            partOf("Pin", "feature.add_cylinder", {{"radius", 2.0}, {"height", 30.0}}), 2))
                .empty());
        run("component.place", {{"component", std::string("Pin 1")}, {"origin", kernel::Vec3{10, 10, -10}}});
        run("component.place", {{"component", std::string("Pin 2")}, {"origin", kernel::Vec3{30, 10, -10}}});
        run("drawing.add_sheet", {{"projection", std::string("third")},
                                  {"paper", std::string("a3")},
                                  {"scale", std::string("1:1")}});
    }
    void run(std::string_view name, Args args) {
        auto made = CommandRegistry::builtin().create(name, args, doc);
        REQUIRE(made.ok());
        REQUIRE(doc.execute(std::move(made.command)).empty());
    }
    std::string refused(std::string_view name, Args args) {
        auto made = CommandRegistry::builtin().create(name, args, doc);
        REQUIRE(made.ok());
        const auto issues = doc.execute(std::move(made.command));
        REQUIRE_FALSE(issues.empty());
        return issues.front().code;
    }
    DrawnSheet draw() {
        const auto report = doc.regenerate(*k);
        return drawSheet(doc, report, *k, doc.drawings().sheets.at(0));
    }
};

const DrawnView& view(const DrawnSheet& s, std::string_view name) {
    for (const auto& v : s.views)
        if (v.name == name) return v;
    FAIL("no view " << name);
    return s.views.front();
}

bool hasText(const DrawnSheet& s, std::string_view text) {
    return std::any_of(s.texts.begin(), s.texts.end(), [&](const SheetText& t) { return t.text == text; });
}

}  // namespace

TEST_CASE("An assembly's sheet has its parts list above the title block", "[model][drawing][occt]") {
    Pinned d;
    const auto s = d.draw();
    CHECK(s.issues.empty());
    REQUIRE(s.partsList);
    const auto& t = *s.partsList;
    REQUIRE(t.rows.size() == 2);
    CHECK(t.rows[0].name == "Block");
    CHECK(t.rows[0].count == 1);
    CHECK(t.rows[1].name == "Pin");
    CHECK(t.rows[1].count == 2);
    // As wide as the title block, on top of it, a row 7 mm tall for each part and the headings.
    CHECK(t.box.min.x == Approx(s.titleBlock.min.x));
    CHECK(t.box.max.x == Approx(s.titleBlock.max.x));
    CHECK(t.box.min.y == Approx(s.titleBlock.max.y));
    CHECK(t.box.max.y == Approx(s.titleBlock.max.y + 3 * kPartsListRow));
    // The views go above it.
    CHECK(s.area.min.y == Approx(t.box.max.y));
    for (const auto& v : s.views) CHECK(v.at.y - v.size.y / 2 > t.box.max.y);
    for (const char* text : {"Item", "Part", "Count", "Material", "Mass each", "Block", "Pin", "2"})
        CHECK(hasText(s, text));
    // The heading row at the bottom, the items going up from it.
    const auto rowOf = [&](std::string_view text) {
        for (const auto& x : s.texts)
            if (x.text == text) return static_cast<int>((x.at.y - t.box.min.y) / kPartsListRow);
        return -1;
    };
    CHECK(rowOf("Item") == 0);
    CHECK(rowOf("Block") == 1);
    CHECK(rowOf("Pin") == 2);

    // Turned off, there's no table, and the views have the room.
    d.run("drawing.set_sheet", {{"parts_list", false}});
    const auto off = d.draw();
    CHECK_FALSE(off.partsList);
    CHECK(off.area.min.y == Approx(off.titleBlock.max.y));
    CHECK_FALSE(hasText(off, "Mass each"));
}

TEST_CASE("Each part gets a balloon, round one view, pointing at one of its components",
          "[model][drawing][occt]") {
    Pinned d;
    // A new assembly sheet has an iso view, without hidden lines, for its balloons.
    REQUIRE(d.doc.drawings().sheets[0].views.size() == 4);
    CHECK(d.doc.drawings().sheets[0].views[3].side == ViewSide::Iso);
    CHECK_FALSE(d.doc.drawings().sheets[0].views[3].hidden);
    CHECK_FALSE(d.doc.drawings().sheets[0].views[3].exploded);
    d.run("drawing.delete_view", {{"view", std::string("Iso")}});
    auto s = d.draw();
    // No exploded or Iso view: the first view, Front.
    const auto* front = &view(s, "Front");
    REQUIRE(front->balloons.size() == 2);
    for (const auto& v : s.views)
        if (v.name != "Front") CHECK(v.balloons.empty());
    const auto checkBalloons = [](const DrawnView& v) {
        const auto& names = std::vector<std::string>{"Block 1", "Pin 1"};
        for (std::size_t i = 0; i < v.balloons.size(); ++i) {
            const auto& b = v.balloons[i];
            CHECK(b.item == static_cast<int>(i) + 1);
            CHECK(b.component == names[i]);
            CHECK(b.text.text == std::to_string(b.item));
            // Its circle on the ring 12 mm past the view's lines.
            const double dx = std::abs(b.at.x - v.at.x) - (v.size.x / 2 + 12);
            const double dy = std::abs(b.at.y - v.at.y) - (v.size.y / 2 + 12);
            CHECK(std::max(dx, dy) == Approx(0).margin(1e-6));
            // Its leader from a point on one of the view's lines to the circle's edge.
            REQUIRE(b.lines.size() == 2);
            const auto& leader = std::get<kernel::Line2>(b.lines[1].curve);
            CHECK(leader.start.x == Approx(b.on.x));
            CHECK(std::hypot(leader.end.x - b.at.x, leader.end.y - b.at.y) == Approx(b.radius));
            CHECK(b.on.x >= v.at.x - v.size.x / 2 - 1e-6);
            CHECK(b.on.x <= v.at.x + v.size.x / 2 + 1e-6);
        }
        // Never on top of each other.
        for (std::size_t i = 0; i < v.balloons.size(); ++i)
            for (std::size_t j = i + 1; j < v.balloons.size(); ++j)
                CHECK(std::hypot(v.balloons[i].at.x - v.balloons[j].at.x,
                                 v.balloons[i].at.y - v.balloons[j].at.y) >= 2 * v.balloons[i].radius);
    };
    checkBalloons(*front);

    // With an Iso view, they go there.
    d.run("drawing.add_view", {{"side", std::string("iso")}});
    s = d.draw();
    CHECK(view(s, "Front").balloons.empty());
    REQUIRE(view(s, "Iso").balloons.size() == 2);
    checkBalloons(view(s, "Iso"));

    // Turned off, there are none.
    d.run("drawing.set_sheet", {{"balloons", false}});
    s = d.draw();
    for (const auto& v : s.views) CHECK(v.balloons.empty());
}

TEST_CASE("A view can show an assembly pulled apart, and has the balloons", "[model][drawing][occt]") {
    Pinned d;
    d.run("explode.add", {{"name", std::string("Apart")}});
    d.run("explode.add_step", {{"view", std::string("Apart")},
                               {"components", std::string("Pin 1, Pin 2")},
                               {"direction", kernel::Vec3{0, 0, 1}},
                               {"distance", 25.0}});
    auto s = d.draw();
    const double before = view(s, "Front").size.y;
    CHECK(before == Approx(30));  // the pins, from z = -10 to 20
    d.run("drawing.set_view", {{"view", std::string("Front")}, {"exploded", std::string("Apart")}});
    CHECK(d.doc.drawings().sheets[0].views[0].exploded == d.doc.explodedViews()[0].id);
    s = d.draw();
    // Pulled 25 mm up: from the block's bottom (z = 0) to the pins' tops (z = 45).
    CHECK(view(s, "Front").size.y == Approx(45));
    CHECK(view(s, "Top").size.y == Approx(20));  // the others aren't pulled apart
    CHECK(view(s, "Front").balloons.size() == 2);
    // Back to where they're placed.
    d.run("drawing.set_view", {{"view", std::string("Front")}, {"exploded", std::string("none")}});
    CHECK_FALSE(d.doc.drawings().sheets[0].views[0].exploded);
    CHECK(d.refused("drawing.set_view", {{"view", std::string("Front")},
                                         {"exploded", std::string("Nope")}}) == "drawing.exploded");
    // A new sheet's iso view shows the first exploded view.
    d.run("drawing.add_sheet", {});
    const auto& sheet = d.doc.drawings().sheets.at(1);
    REQUIRE(sheet.views.size() == 4);
    CHECK(sheet.views[3].exploded == d.doc.explodedViews()[0].id);
}

TEST_CASE("A part's sheet has no parts list or balloons", "[model][drawing][occt]") {
    auto k = kernel::makeOcctKernel();
    auto doc = partOf("Block", "feature.add_box", {{"size", kernel::Vec3{40, 20, 10}}});
    auto made = CommandRegistry::builtin().create("drawing.add_sheet", {}, *doc);
    REQUIRE(made.ok());
    REQUIRE(doc->execute(std::move(made.command)).empty());
    const auto report = doc->regenerate(*k);
    const auto s = drawSheet(*doc, report, *k, doc->drawings().sheets.at(0));
    CHECK_FALSE(s.partsList);
    for (const auto& v : s.views) CHECK(v.balloons.empty());
    made = CommandRegistry::builtin().create(
        "drawing.set_view", {{"view", std::string("Front")}, {"exploded", std::string("Apart")}}, *doc);
    REQUIRE(made.ok());
    const auto issues = doc->execute(std::move(made.command));
    REQUIRE_FALSE(issues.empty());
    CHECK(issues.front().code == "drawing.exploded");
}

TEST_CASE("Views too tall to go above the parts list go beside it", "[model][drawing][occt]") {
    Pinned d;
    // On A4 at 1:1, the front, top and a section are too tall to go above the
    // table, but fit beside it, with the iso view above it.
    d.run("drawing.set_sheet", {{"paper", std::string("a4")}});
    d.run("drawing.set_scale", {{"scale", std::string("auto")}});
    d.run("drawing.add_section", {{"from", std::string("Front")}, {"side", std::string("top")}});
    const auto s = d.draw();
    CHECK(s.issues.empty());
    REQUIRE(s.partsList);
    CHECK(s.scale.factor() == Approx(1));
    CHECK(s.area.min.y == Approx(s.border.min.y));
    const auto& table = s.partsList->box;
    for (const auto& v : s.views) {
        INFO(v.name);
        const double right = v.at.x + v.size.x / 2, bottom = v.at.y - v.size.y / 2;
        // Never over the table or the title block, and inside the border.
        CHECK((right < table.min.x || bottom > table.max.y));
        CHECK(v.at.x - v.size.x / 2 > s.border.min.x);
        CHECK(right < s.border.max.x);
        CHECK(bottom > s.border.min.y);
        CHECK(v.at.y + v.size.y / 2 < s.border.max.y);
    }
    // Some go down beside the table.
    CHECK(std::any_of(s.views.begin(), s.views.end(),
                      [&](const DrawnView& v) { return v.at.y - v.size.y / 2 < table.max.y; }));
    // Without the table, they'd all go above the title block, in one row.
    d.run("drawing.set_sheet", {{"parts_list", false}});
    const auto off = d.draw();
    CHECK(off.area.min.y == Approx(off.titleBlock.max.y));
}

TEST_CASE("A dragged balloon stays where it's put, and moves with its view", "[model][drawing][occt]") {
    Pinned d;
    auto s = d.draw();
    const auto iso = view(s, "Iso");
    REQUIRE(iso.balloons.size() == 2);
    const auto pinOn = iso.balloons[1].on;
    d.run("drawing.move_balloon", {{"part", std::string("Pin")}, {"at", sketch::Point2{-40, 30}}});
    REQUIRE(d.doc.drawings().sheets[0].balloonMoves.size() == 1);
    s = d.draw();
    const auto& pin = view(s, "Iso").balloons[1];
    CHECK(pin.moved);
    CHECK(pin.at.x == Approx(view(s, "Iso").at.x - 40));
    CHECK(pin.at.y == Approx(view(s, "Iso").at.y + 30));
    // Its line still from the same place on the pin to its circle's edge.
    CHECK(pin.on.x == Approx(pinOn.x - iso.at.x + view(s, "Iso").at.x));
    const auto& leader = std::get<kernel::Line2>(pin.lines[1].curve);
    CHECK(std::hypot(leader.end.x - pin.at.x, leader.end.y - pin.at.y) == Approx(pin.radius));
    CHECK_FALSE(view(s, "Iso").balloons[0].moved);
    // Moved again: one move per part.
    d.run("drawing.move_balloon", {{"part", std::string("Pin")}, {"at", sketch::Point2{-45, 30}}});
    CHECK(d.doc.drawings().sheets[0].balloonMoves.size() == 1);
    // The view moves: the balloon goes with it.
    d.run("drawing.move_view", {{"view", std::string("Iso")}, {"at", sketch::Point2{300, 200}}});
    s = d.draw();
    CHECK(view(s, "Iso").balloons[1].at.x == Approx(255));
    CHECK(view(s, "Iso").balloons[1].at.y == Approx(230));
    // Put back.
    d.run("drawing.move_balloon", {{"part", std::string("Pin")}});
    CHECK(d.doc.drawings().sheets[0].balloonMoves.empty());
    CHECK_FALSE(d.draw().views.back().balloons[1].moved);
    // A part it hasn't got.
    CHECK(d.refused("drawing.move_balloon", {{"part", std::string("Nut")}, {"at", sketch::Point2{0, 0}}}) ==
          "drawing.balloon");
}

TEST_CASE("A dragged parts list stays where it's put, and the views take the room",
          "[model][drawing][occt]") {
    Pinned d;
    const auto before = d.draw();
    REQUIRE(before.partsList);
    const auto size = before.partsList->box.size();
    d.run("drawing.move_parts_list", {{"at", sketch::Point2{20, 250}}});
    auto s = d.draw();
    REQUIRE(s.partsList);
    CHECK(s.partsList->moved);
    CHECK(s.partsList->box.min.x == Approx(20));
    CHECK(s.partsList->box.min.y == Approx(250));
    CHECK(s.partsList->box.size().x == Approx(size.x));
    CHECK(s.partsList->box.size().y == Approx(size.y));
    // The views don't leave room on the title block for it any more, and keep
    // clear of it: they go below it, where there's most room.
    CHECK(s.area.min.y == Approx(s.titleBlock.max.y));
    CHECK(s.area.max.y == Approx(250));
    for (const auto& v : s.views) CHECK(v.at.y + v.size.y / 2 < 250);
    // It's kept on the paper.
    d.run("drawing.move_parts_list", {{"at", sketch::Point2{1000, -50}}});
    s = d.draw();
    CHECK(s.partsList->box.max.x == Approx(s.size.x));
    CHECK(s.partsList->box.min.y == Approx(0));
    // Arranging the sizes puts it and the balloons back.
    d.run("drawing.move_balloon", {{"part", std::string("Pin")}, {"at", sketch::Point2{-40, 30}}});
    d.run("drawing.arrange_sizes", {});
    CHECK_FALSE(d.doc.drawings().sheets[0].partsListAt);
    CHECK(d.doc.drawings().sheets[0].balloonMoves.empty());
    s = d.draw();
    CHECK_FALSE(s.partsList->moved);
    CHECK(s.partsList->box.min.y == Approx(s.titleBlock.max.y));
    // So does leaving at out.
    d.run("drawing.move_parts_list", {{"at", sketch::Point2{20, 250}}});
    d.run("drawing.move_parts_list", {});
    CHECK_FALSE(d.doc.drawings().sheets[0].partsListAt);
}

TEST_CASE("A part's sheet has no balloons or parts list to move", "[model][drawing][occt]") {
    auto doc = partOf("Block", "feature.add_box", {{"size", kernel::Vec3{40, 20, 10}}});
    auto made = CommandRegistry::builtin().create("drawing.add_sheet", {}, *doc);
    REQUIRE(made.ok());
    REQUIRE(doc->execute(std::move(made.command)).empty());
    for (const auto& [name, args] :
         {std::pair<std::string, Args>{"drawing.move_parts_list", {{"at", sketch::Point2{20, 20}}}},
          std::pair<std::string, Args>{"drawing.move_balloon", {{"part", std::string("Block")}}}}) {
        made = CommandRegistry::builtin().create(name, args, *doc);
        REQUIRE(made.ok());
        const auto issues = doc->execute(std::move(made.command));
        REQUIRE_FALSE(issues.empty());
        CHECK(issues.front().code == "drawing.assembly");
    }
}

TEST_CASE("A sheet for one of an assembly's parts draws the part, with its sizes", "[model][drawing][occt]") {
    Pinned d;
    d.run("drawing.add_sheet", {{"part", std::string("Pin")}, {"paper", std::string("a4")}});
    const auto& sheets = d.doc.drawings().sheets;
    REQUIRE(sheets.size() == 2);
    const auto& sheet = sheets[1];
    CHECK(sheet.name == "Pin");
    REQUIRE(sheet.part);
    CHECK(*sheet.part == d.doc.findPart(std::string_view("Pin"))->id());
    REQUIRE(sheet.views.size() == 3);  // a part's sheet: no iso view
    const auto report = d.doc.regenerate(*d.k);
    const auto s = drawSheet(d.doc, report, *d.k, sheet);
    CHECK(s.issues.empty());
    // The pin, by itself: 4 mm across and 30 mm long, not where it's placed.
    CHECK(view(s, "Front").size.x / s.scale.factor() == Approx(4));
    CHECK(view(s, "Front").size.y / s.scale.factor() == Approx(30));
    // Its sizes, its title, no parts list or balloons, and it's the second of two sheets.
    std::vector<std::string> sizes;
    for (const auto& v : s.views)
        for (const auto& z : v.sizes) sizes.push_back(z.name);
    std::sort(sizes.begin(), sizes.end());
    CHECK(sizes == std::vector<std::string>{"Cylinder1.height", "Cylinder1.radius"});
    CHECK(s.title.title == "Pin");
    CHECK_FALSE(s.partsList);
    for (const auto& v : s.views) CHECK(v.balloons.empty());
    CHECK(s.number == 2);
    CHECK(s.count == 2);
    // Its sizes are named by the part's steps.
    d.run("drawing.move_size",
          {{"sheet", std::string("Pin")}, {"size", std::string("Cylinder1.height")}, {"out", -20.0}});
    CHECK(d.doc.drawings().sheets[1].sizes.size() == 1);
    // Another one for the pin is "Pin 2".
    d.run("drawing.add_sheet", {{"part", std::string("Pin")}});
    CHECK(d.doc.drawings().sheets[2].name == "Pin 2");
    // A part it hasn't got; a part's own sheet can't have one.
    CHECK(d.refused("drawing.add_sheet", {{"part", std::string("Nut")}}) == "drawing.part_sheet");
}

TEST_CASE("A part's sheet in an assembly has no balloons, parts list or exploded views",
          "[model][drawing][occt]") {
    Pinned d;
    d.run("explode.add", {{"name", std::string("Apart")}});
    d.run("drawing.add_sheet", {{"part", std::string("Block")}});
    CHECK(d.refused("drawing.move_balloon", {{"sheet", std::string("Block")},
                                             {"part", std::string("Block")},
                                             {"at", sketch::Point2{0, 0}}}) == "drawing.assembly");
    CHECK(d.refused("drawing.move_parts_list",
                    {{"sheet", std::string("Block")}, {"at", sketch::Point2{0, 0}}}) == "drawing.assembly");
    CHECK(d.refused("drawing.set_view", {{"sheet", std::string("Block")},
                                         {"view", std::string("Front")},
                                         {"exploded", std::string("Apart")}}) == "drawing.exploded");
}

TEST_CASE("Sizes are picked on a part's sheet in an assembly, on that part", "[model][drawing][occt]") {
    Pinned d;
    d.run("drawing.add_sheet", {{"part", std::string("Block")}, {"scale", std::string("1:1")}});
    const auto* block = d.doc.findPart(std::string_view("Block"));
    const auto* pin = d.doc.findPart(std::string_view("Pin"));
    const FeatureId box = block->featureAt(0).id();
    // The block's front bottom and top edges, as the assembly built it.
    const auto report = d.doc.regenerate(*d.k);
    const auto& names = *report.part(block->id())->result(box)->names;
    std::vector<GeometryRef> edges;
    for (std::size_t i = 0; i < names.elements.edges.size(); ++i) {
        const auto& c = names.elements.edges[i].center;
        if (std::abs(c.x - 20) < 1e-9 && std::abs(c.y) < 1e-9)
            edges.push_back(referTo(names, kernel::TopoKind::Edge, static_cast<int>(i)));
    }
    REQUIRE(edges.size() == 2);
    const Args args{{"sheet", std::string("Block")},
                    {"view", std::string("Front")},
                    {"kind", std::string("vertical")},
                    {"body", box},
                    {"edges", edges},
                    {"name", std::string("Thick")}};
    d.run("drawing.add_size", args);
    const auto drawn = drawSheet(d.doc, d.doc.regenerate(*d.k), *d.k, d.doc.drawings().sheets[1]);
    CHECK(drawn.issues.empty());
    bool found = false;
    for (const auto& z : view(drawn, "Front").sizes)
        if (z.name == "Thick") {
            found = true;
            CHECK(z.value == Approx(10));
        }
    CHECK(found);
    // Not with the pin's body, and not on the assembly's own sheet.
    Args other = args;
    other["body"] = pin->featureAt(0).id();
    other["name"] = std::string("Other");
    CHECK(d.refused("drawing.add_size", other) == "drawing.size_part");
    Args whole = args;
    whole["sheet"] = std::string("Sheet 1");
    whole["name"] = std::string("Whole");
    CHECK(d.refused("drawing.add_size", whole) == "drawing.size_part");
}

TEST_CASE("Sheets for an assembly's parts are added at once", "[model][drawing][occt]") {
    Pinned d;
    d.run("drawing.add_sheet", {{"part", std::string("Pin")}});
    d.run("drawing.add_part_sheets", {{"paper", std::string("a4")}});
    const auto& sheets = d.doc.drawings().sheets;
    REQUIRE(sheets.size() == 3);  // the assembly's, the pin's, and now the block's
    CHECK(sheets[2].name == "Block");
    CHECK(sheets[2].paper == PaperSize::A4);
    // One undo takes it back.
    REQUIRE(d.doc.undo());
    CHECK(d.doc.drawings().sheets.size() == 2);
    REQUIRE(d.doc.redo());
    // Every part has one now.
    CHECK(d.refused("drawing.add_part_sheets", {}) == "drawing.part_sheet");
    // Only an assembly has parts to draw.
    auto part = partOf("Block", "feature.add_box", {{"size", kernel::Vec3{40, 20, 10}}});
    auto made = CommandRegistry::builtin().create("drawing.add_part_sheets", {}, *part);
    REQUIRE(made.ok());
    const auto issues = part->execute(std::move(made.command));
    REQUIRE_FALSE(issues.empty());
    CHECK(issues.front().code == "drawing.part_sheet");
}

TEST_CASE("A sheet for a part that's gone says so", "[model][drawing][occt]") {
    Pinned d;
    Sheet sheet = d.doc.drawings().sheets[0];
    sheet.name = "Lost";
    sheet.part = DocId::generate();
    const auto s = drawSheet(d.doc, d.doc.regenerate(*d.k), *d.k, sheet);
    REQUIRE_FALSE(s.issues.empty());
    CHECK(s.issues.back().code == "drawing.part_gone");
    CHECK(s.views.size() == sheet.views.size());
    for (const auto& v : s.views) CHECK(v.visible.empty());
}
