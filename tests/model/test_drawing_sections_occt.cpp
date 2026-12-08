// Section views on a drawing sheet (drawSheet()): the part cut where a
// SectionCut says, the cut faces hatched, the cutting line on the view it's
// made from, and the drawing.add_section and drawing.set_view commands.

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

const kernel::Line2& line(const SheetLine& l) {
    return std::get<kernel::Line2>(l.curve);
}

}  // namespace

namespace {

// A plate 80 x 50 x 10 mm with a hole 6.6 mm across through it at 20, 15, and
// a sheet with its Front, Top and Right views.
struct Plate : Design {
    Plate() {
        run("feature.add_box", {{"size", kernel::Vec3{80, 50, 10}}, {"name", std::string("Plate")}});
        const auto plate = last();
        run("feature.add_cylinder", {{"base", kernel::Vec3{20, 15, -1}}, {"radius", 3.3}, {"height", 12.0}});
        const auto pin = last();
        run("feature.add_boolean",
            {{"operation", std::string("cut")}, {"a", plate}, {"b", pin}, {"name", std::string("Holed")}});
        sheet();
    }
    std::unique_ptr<Command> make(std::string_view name, Args args) {
        auto made = CommandRegistry::builtin().create(name, args, doc);
        REQUIRE(made.ok());
        return std::move(made.command);
    }
    // Runs a command that should be refused, and gives the problem's code.
    std::string refused(std::string_view name, Args args) {
        const auto issues = doc.execute(make(name, std::move(args)));
        REQUIRE_FALSE(issues.empty());
        return issues.front().code;
    }
};

double length(const SheetLine& l) {
    const auto& s = line(l);
    return std::hypot(s.end.x - s.start.x, s.end.y - s.start.y);
}

}  // namespace

TEST_CASE("A section cuts the part, and hatches the faces the cut made", "[model][drawing][occt]") {
    Plate d;
    // Cut across the top view through the hole, seen from the front.
    d.run("drawing.add_section",
          {{"from", std::string("Top")}, {"side", std::string("front")}, {"cut_at", std::string("15")}});
    const auto& v = d.doc.drawings().sheets[0].views.back();
    CHECK(v.name == "Section A-A");
    REQUIRE(v.section);
    CHECK(v.section->label == "A");
    CHECK(v.section->at == 15.0);
    CHECK_FALSE(v.hidden);
    const auto s = d.draw();
    CHECK(s.issues.empty());
    const auto& cut = view(s, "Section A-A");
    const double f = cut.scale.factor();
    CHECK(cut.size.x == Approx(80 * f));
    CHECK(cut.size.y == Approx(10 * f));

    // The hatching: lines at 45 degrees inside the cut (80 x 10 mm), none in the
    // hole (6.6 mm across, 20 mm from the left), and as much of it as the cut
    // face's area: 80 x 10 less the hole's 6.6 x 10 is 734 mm^2.
    REQUIRE_FALSE(cut.hatch.empty());
    const double left = cut.at.x - 40 * f, bottom = cut.at.y - 5 * f;
    double total = 0;
    for (const auto& l : cut.hatch) {
        const auto& h = line(l);
        CHECK(l.pen == Pen::Hatch);
        CHECK(std::abs(h.end.x - h.start.x) == Approx(std::abs(h.end.y - h.start.y)));
        const double mx = ((h.start.x + h.end.x) / 2 - left) / f,
                     my = ((h.start.y + h.end.y) / 2 - bottom) / f;
        CHECK(mx > 0);
        CHECK(mx < 80);
        CHECK(my > 0);
        CHECK(my < 10);
        CHECK_FALSE((mx > 16.7 + 1e-6 && mx < 23.3 - 1e-6));
        total += length(l);
    }
    const double gap = 10 * f < 20 ? 1.5 : 2.5;
    CHECK(total * gap == Approx(734 * f * f).epsilon(0.05));
    // Its lines are the cut part's, so they don't name the bodies' edges, and it
    // gets no sizes; the hole it cuts through gets a center line.
    for (const auto* list : {&cut.visible, &cut.hidden})
        for (const auto& l : *list) CHECK(l.edge == -1);
    CHECK(cut.sizes.empty());
    CHECK(cut.centerLines.size() == 1);

    // The top view shows the cutting line across it at y = 15, 3 mm past its
    // lines, with an arrow at each end pointing the way the section looks (up
    // the paper, into the part), and an A at each.
    const auto& top = view(s, "Top");
    REQUIRE(top.cutLines.size() == 5);
    const auto& chain = top.cutLines[0];
    CHECK(chain.pen == Pen::Center);
    CHECK(line(chain).start.y == Approx(top.at.y - (25 - 15) * f));
    CHECK(line(chain).start.x == Approx(top.at.x - top.size.x / 2 - 3));
    CHECK(line(chain).end.x == Approx(top.at.x + top.size.x / 2 + 3));
    for (std::size_t i = 1; i < 5; ++i) CHECK(top.cutLines[i].pen == Pen::Cut);
    REQUIRE(top.cutArrows.size() == 2);
    for (const auto& a : top.cutArrows) CHECK(a.tip.y == Approx(line(chain).start.y + 8));
    CHECK(std::count_if(s.texts.begin(), s.texts.end(), [](const SheetText& t) { return t.text == "A"; }) ==
          2);

    // The section goes below the top, where the front view is, so it goes the
    // next place out: below the front.
    CHECK(cut.at.x == Approx(view(s, "Front").at.x));
    CHECK(cut.at.y < view(s, "Front").at.y);
}

TEST_CASE("A section through the middle, seen from the top, shows the hole as a circle",
          "[model][drawing][occt]") {
    Plate d;
    d.run("drawing.add_section", {{"from", std::string("Front")}, {"side", std::string("top")}});
    const auto s = d.draw();
    const auto& cut = view(s, "Section A-A");
    const double f = cut.scale.factor();
    // Cut at z = 5 (the middle): an 80 x 50 face less the hole's circle.
    double total = 0;
    for (const auto& l : cut.hatch) total += length(l);
    const double gap = 50 * f < 20 ? 1.5 : 2.5;
    CHECK(total * gap == Approx((80 * 50 - kPi * 3.3 * 3.3) * f * f).epsilon(0.03));
    // Above the top view, the next place out from the front that way.
    CHECK(cut.at.y > view(s, "Top").at.y);
    CHECK(cut.at.x == Approx(view(s, "Top").at.x));
    // The front view's cutting line is across it at its middle, arrows down.
    const auto& front = view(s, "Front");
    REQUIRE(front.cutLines.size() == 5);
    CHECK(line(front.cutLines[0]).start.y == Approx(front.at.y));
    for (const auto& a : front.cutArrows) CHECK(a.tip.y == Approx(front.at.y - 8));

    // Moved to z = 30, the cut misses the part: it's drawn uncut, and says so.
    d.run("drawing.set_view", {{"view", std::string("Section A-A")}, {"cut_at", std::string("30")}});
    const auto missed = d.draw();
    REQUIRE(missed.issues.size() == 1);
    CHECK(missed.issues[0].code == "drawing.section_missed");
    CHECK(missed.issues[0].severity == Severity::Warning);
    CHECK(view(missed, "Section A-A").hatch.empty());
    CHECK_FALSE(view(missed, "Section A-A").visible.empty());
}

TEST_CASE("Sections are added, changed and checked by commands", "[model][drawing][occt]") {
    Plate d;
    d.run("drawing.add_section", {{"from", std::string("Front")}, {"side", std::string("top")}});
    d.run("drawing.add_section", {{"from", std::string("Top")}, {"side", std::string("right")}});
    const auto& views = d.doc.drawings().sheets[0].views;
    REQUIRE(views.size() == 5);
    CHECK(views[3].name == "Section A-A");
    CHECK_FALSE(views[3].section->at.has_value());
    CHECK(views[4].name == "Section B-B");
    CHECK(views[4].section->label == "B");
    CHECK(d.doc.undoLabel() == "Add Section B-B to Sheet 1");

    // Moved, back to the middle, and given another letter: its name follows.
    d.run("drawing.set_view", {{"view", std::string("Section B-B")}, {"cut_at", std::string("12.5")}});
    CHECK(d.doc.drawings().sheets[0].views[4].section->at == 12.5);
    d.run("drawing.set_view", {{"view", std::string("Section B-B")}, {"cut_at", std::string("middle")}});
    CHECK_FALSE(d.doc.drawings().sheets[0].views[4].section->at.has_value());
    d.run("drawing.set_view", {{"view", std::string("Section B-B")}, {"label", std::string("C")}});
    CHECK(d.doc.drawings().sheets[0].views[4].name == "Section C-C");

    // From a side that isn't next to the view, or iso; a letter that's taken or
    // isn't capitals; a cut that isn't a number; a cut on a view that isn't a section.
    CHECK(d.refused("drawing.add_section", {{"from", std::string("Front")}, {"side", std::string("back")}}) ==
          "drawing.section");
    CHECK(d.refused("drawing.add_section", {{"from", std::string("Front")}, {"side", std::string("iso")}}) ==
          "drawing.section");
    CHECK(d.refused("drawing.add_section", {{"from", std::string("Front")},
                                            {"side", std::string("top")},
                                            {"label", std::string("A")}}) == "drawing.section");
    CHECK(d.refused("drawing.add_section", {{"from", std::string("Front")},
                                            {"side", std::string("top")},
                                            {"label", std::string("a")}}) == "drawing.section");
    CHECK(d.refused("drawing.add_section", {{"from", std::string("Front")},
                                            {"side", std::string("top")},
                                            {"cut_at", std::string("five")}}) == "drawing.section");
    CHECK(d.refused("drawing.set_view", {{"view", std::string("Front")}, {"cut_at", std::string("5")}}) ==
          "drawing.section");
    // Sizes don't go on a section yet.
    d.rebuild();
    CHECK(d.refused("drawing.add_size",
                    {{"view", std::string("Section A-A")},
                     {"kind", std::string("horizontal")},
                     {"body", d.doc.featureAt(2).id()},
                     {"edges", std::vector<GeometryRef>{d.edgeAt(d.doc.featureAt(2).id(), {40, 0, 10})}}}) ==
          "drawing.size_view");
}

namespace {

// A part with one step: a box, or a cylinder standing up from 0, 0, 0.
std::unique_ptr<Document> partOf(const std::string& name, const std::string& step, Args args) {
    auto doc = std::make_unique<Document>(DocKind::Part, name);
    auto made = CommandRegistry::builtin().create(step, args, *doc);
    REQUIRE(made.ok());
    REQUIRE(doc->execute(std::move(made.command)).empty());
    return doc;
}

// An assembly: a block 40 x 20 x 10 mm, a pin 4 mm across and 30 mm long
// standing through its middle (from z = -10 to 20), and a disc 16 mm across and
// 3 mm thick on the pin's top (z = 20 to 23), with a sheet.
struct PinnedBlock {
    std::unique_ptr<kernel::IKernel> k = kernel::makeOcctKernel();
    Document doc{DocKind::Part, "Pinned"};
    PinnedBlock() {
        REQUIRE(doc.execute(std::make_unique<MakeAssemblyCommand>()).empty());
        REQUIRE(doc.execute(std::make_unique<InsertPartCommand>(
                                partOf("Block", "feature.add_box", {{"size", kernel::Vec3{40, 20, 10}}}), 1))
                    .empty());
        REQUIRE(
            doc.execute(std::make_unique<InsertPartCommand>(
                            partOf("Pin", "feature.add_cylinder", {{"radius", 2.0}, {"height", 30.0}}), 1))
                .empty());
        REQUIRE(
            doc.execute(std::make_unique<InsertPartCommand>(
                            partOf("Disc", "feature.add_cylinder", {{"radius", 8.0}, {"height", 3.0}}), 1))
                .empty());
        run("component.place", {{"component", std::string("Pin 1")}, {"origin", kernel::Vec3{20, 10, -10}}});
        run("component.place", {{"component", std::string("Disc 1")}, {"origin", kernel::Vec3{20, 10, 20}}});
        run("drawing.add_sheet", {{"projection", std::string("third")}, {"paper", std::string("a3")}});
    }
    void run(std::string_view name, Args args) {
        auto made = CommandRegistry::builtin().create(name, args, doc);
        REQUIRE(made.ok());
        REQUIRE(doc.execute(std::move(made.command)).empty());
    }
    DrawnSheet draw() {
        const auto report = doc.regenerate(*k);
        return drawSheet(doc, report, *k, doc.drawings().sheets.at(0));
    }
};

// The hatching's lines whose middles are between two heights on a view (mm on the model, z).
int hatchBetween(const DrawnView& v, double z0, double z1) {
    const double f = v.scale.factor();
    int n = 0;
    for (const auto& l : v.hatch) {
        const auto& h = line(l);
        const double z = ((h.start.y + h.end.y) / 2 - v.origin.y) / f;
        n += z > z0 && z < z1;
    }
    return n;
}

}  // namespace

TEST_CASE("An assembly's section hatches each part its own way, and leaves pins whole",
          "[model][drawing][occt]") {
    PinnedBlock d;
    // Across the front, seen from the right (x = 20): along the pin, so the pin
    // is left whole; the block and the disc are cut, slanting opposite ways.
    d.run("drawing.add_section",
          {{"from", std::string("Front")}, {"side", std::string("right")}, {"cut_at", std::string("20")}});
    auto s = d.draw();
    CHECK(s.issues.empty());
    const auto* cut = &view(s, "Section A-A");
    CHECK(hatchBetween(*cut, 0.5, 9.5) > 0);     // the block
    CHECK(hatchBetween(*cut, 10.5, 19.5) == 0);  // only the pin is there: whole
    CHECK(hatchBetween(*cut, 20.2, 22.8) > 0);   // the disc: round, but short, so it's cut
    int up = 0, down = 0;
    for (const auto& l : cut->hatch) {
        const auto& h = line(l);
        ((h.end.x - h.start.x) * (h.end.y - h.start.y) > 0 ? up : down)++;
    }
    CHECK(up > 0);    // the block, at 45 degrees
    CHECK(down > 0);  // the disc, the other way

    // Set to be cut always, the pin is hatched too; set back to auto, it's whole again.
    d.run("drawing.set_part_cut", {{"part", std::string("Pin")}, {"cut", std::string("always")}});
    s = d.draw();
    CHECK(hatchBetween(view(s, "Section A-A"), 10.5, 19.5) > 0);
    d.run("drawing.set_part_cut", {{"part", std::string("Pin")}, {"cut", std::string("auto")}});
    CHECK(d.doc.drawings().partCuts.empty());
    // Set never to be cut, the block is left whole: no hatching on it.
    d.run("drawing.set_part_cut", {{"part", std::string("Block")}, {"cut", std::string("never")}});
    CHECK(d.doc.undoLabel() == "Never cut Block in sections");
    s = d.draw();
    CHECK(hatchBetween(view(s, "Section A-A"), 0.5, 9.5) == 0);
}

TEST_CASE("A pin cut across is hatched", "[model][drawing][occt]") {
    PinnedBlock d;
    // Across the front at z = 5, seen from the top: square across the pin, so it's cut.
    d.run("drawing.add_section",
          {{"from", std::string("Front")}, {"side", std::string("top")}, {"cut_at", std::string("5")}});
    const auto s = d.draw();
    const auto& cut = view(s, "Section A-A");
    const double f = cut.scale.factor();
    // Hatching inside the pin's circle (4 mm across, at 20, 10), slanting the other way from the block's.
    int inPin = 0;
    for (const auto& l : cut.hatch) {
        const auto& h = line(l);
        const double x = ((h.start.x + h.end.x) / 2 - cut.origin.x) / f;
        const bool turned = (h.end.x - h.start.x) * (h.end.y - h.start.y) < 0;
        if (std::abs(x - 20) < 1.5 && turned) ++inPin;
    }
    CHECK(inPin > 0);
}

TEST_CASE("Whether sections cut a part is set only in an assembly with a sheet", "[model][drawing][occt]") {
    PinnedBlock d;
    const auto refused = [&](Document& doc, Args args) {
        auto made = CommandRegistry::builtin().create("drawing.set_part_cut", args, doc);
        REQUIRE(made.ok());
        const auto issues = doc.execute(std::move(made.command));
        REQUIRE_FALSE(issues.empty());
        return issues.front().code;
    };
    CHECK(refused(d.doc, {{"part", std::string("Bolt")}, {"cut", std::string("never")}}) ==
          "drawing.part_cut");
    Plate plate;
    CHECK(refused(plate.doc, {{"part", std::string("Plate")}, {"cut", std::string("never")}}) ==
          "drawing.part_cut");
    PinnedBlock fresh;
    fresh.doc.undo();  // the sheet
    CHECK(refused(fresh.doc, {{"part", std::string("Pin")}, {"cut", std::string("never")}}) ==
          "drawing.no_sheet");
}

TEST_CASE("An assembly's center marks are on its circles", "[model][drawing][occt]") {
    // A bug: an assembly's views didn't say where their lines were, so center
    // marks were placed round the wrong middle, off their circles.
    PinnedBlock d;
    const auto s = d.draw();
    const auto& top = view(s, "Top");
    std::vector<kernel::Point2> centers;
    for (const auto* list : {&top.visible, &top.hidden})
        for (const auto& l : *list)
            if (const auto* c = std::get_if<kernel::Circle2>(&l.curve)) centers.push_back(c->center);
    REQUIRE_FALSE(centers.empty());
    REQUIRE_FALSE(top.centerLines.empty());
    for (const auto& l : top.centerLines) {
        const auto& m = line(l);
        const kernel::Point2 mid{(m.start.x + m.end.x) / 2, (m.start.y + m.end.y) / 2};
        const bool onOne = std::any_of(centers.begin(), centers.end(), [&](const kernel::Point2& c) {
            return std::abs(c.x - mid.x) < 1e-6 && std::abs(c.y - mid.y) < 1e-6;
        });
        CHECK(onOne);
    }
}
