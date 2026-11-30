// A design's drawings as data: sheets and views, the drawing.* commands that
// change them (and undo), the projection from the computer's country, and where
// a projected view goes.

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>

#include "sb/model/CommandRegistry.h"
#include "sb/model/Commands.h"
#include "sb/model/Document.h"
#include "sb/model/DrawingCommands.h"

using namespace sb;
using namespace sb::model;

namespace {

// Runs a command by name, as the command line does; gives its problems.
Diagnostics run(Document& doc, const std::string& name, const Args& args = {}) {
    auto made = CommandRegistry::builtin().create(name, args, doc);
    if (!made.ok()) return made.issues;
    return doc.execute(std::move(made.command));
}

std::string codeOf(const Diagnostics& issues) {
    return issues.empty() ? std::string() : issues.front().code;
}

// A box, and the defaults a US computer gives.
struct Design {
    Document doc{DocKind::Part, "Bracket"};
    Design() {
        setDrawingDefaults(defaultsForCountry("US"));
        REQUIRE(doc.execute(std::make_unique<AddFeatureCommand>(std::make_unique<BoxFeature>(
                                "Box1", kernel::Vec3{}, kernel::Vec3{40, 20, 10})))
                    .empty());
    }
    ~Design() { setDrawingDefaults({}); }
    const Sheet& sheet(std::size_t i = 0) const { return doc.drawings().sheets.at(i); }
};

}  // namespace

TEST_CASE("The projection and paper follow the computer's country", "[model][drawing]") {
    for (const char* third : {"US", "CA", "JP", "AU", "en_US.UTF-8", "fr_CA", "ja_JP.eucJP", "en-AU"})
        CHECK(defaultsForCountry(third).projection == Projection::ThirdAngle);
    for (const char* first :
         {"DE", "GB", "FR", "CN", "IN", "de_DE.UTF-8", "en_GB", "zh_Hant_TW", "", "C", "POSIX"})
        CHECK(defaultsForCountry(first).projection == Projection::FirstAngle);
    for (const char* letter : {"US", "CA", "MX", "en_PH", "es_CL", "es_CO.UTF-8"})
        CHECK(defaultsForCountry(letter).paper == PaperSize::Letter);
    for (const char* a4 : {"JP", "AU", "DE", "GB", "", "C.UTF-8"})
        CHECK(defaultsForCountry(a4).paper == PaperSize::A4);

    CHECK(localeCountry("en_US.UTF-8") == "US");
    CHECK(localeCountry("de_DE@euro") == "DE");
    CHECK(localeCountry("zh_Hant_TW") == "TW");
    CHECK(localeCountry("pt-BR") == "BR");
    CHECK(localeCountry("US") == "US");
    CHECK(localeCountry("en").empty());
    CHECK(localeCountry("C").empty());
    CHECK(localeCountry("").empty());
}

TEST_CASE("A projected view goes on the side it's seen from in third-angle, the far side in first",
          "[model][drawing]") {
    using P = kernel::Point2;
    const auto at = [](ViewSide base, ViewSide side, Projection p) { return projectedPlace(base, side, p); };
    const auto is = [](std::optional<P> got, P want) { return got && got->x == want.x && got->y == want.y; };
    CHECK(is(at(ViewSide::Front, ViewSide::Top, Projection::ThirdAngle), {0, 1}));
    CHECK(is(at(ViewSide::Front, ViewSide::Bottom, Projection::ThirdAngle), {0, -1}));
    CHECK(is(at(ViewSide::Front, ViewSide::Right, Projection::ThirdAngle), {1, 0}));
    CHECK(is(at(ViewSide::Front, ViewSide::Left, Projection::ThirdAngle), {-1, 0}));
    CHECK(is(at(ViewSide::Front, ViewSide::Top, Projection::FirstAngle), {0, -1}));
    CHECK(is(at(ViewSide::Front, ViewSide::Left, Projection::FirstAngle), {1, 0}));
    // From the top view, the front is below it in third-angle.
    CHECK(is(at(ViewSide::Top, ViewSide::Front, Projection::ThirdAngle), {0, -1}));
    // From the right view, the back is to its right in third-angle.
    CHECK(is(at(ViewSide::Right, ViewSide::Back, Projection::ThirdAngle), {1, 0}));
    CHECK(is(at(ViewSide::Front, ViewSide::Iso, Projection::FirstAngle), {1, 1}));
    CHECK_FALSE(at(ViewSide::Front, ViewSide::Back, Projection::ThirdAngle));
    CHECK_FALSE(at(ViewSide::Front, ViewSide::Front, Projection::ThirdAngle));
    CHECK_FALSE(at(ViewSide::Iso, ViewSide::Top, Projection::ThirdAngle));
}

TEST_CASE("Scales are read as people write them", "[model][drawing]") {
    CHECK(parseScale("1:2") == DrawingScale{1, 2});
    CHECK(parseScale("2:1") == DrawingScale{2, 1});
    CHECK(parseScale(" 1 : 10 ") == DrawingScale{1, 10});
    CHECK(parseScale("3") == DrawingScale{3, 1});
    for (const char* bad : {"0:1", "1:0", "a", "1:2:3", "1001:1", "1.5:1", "-1:2", ""})
        CHECK_FALSE(parseScale(bad));
    CHECK(scaleText({1, 2}) == "1:2");
    CHECK(DrawingScale{1, 2}.factor() == 0.5);
    CHECK(scales().front() == DrawingScale{5, 1});
}

TEST_CASE("A new sheet has the front, the top and a side, lined up by the projection", "[model][drawing]") {
    Design d;
    REQUIRE(run(d.doc, "drawing.add_sheet", {{"date", std::string("2026-11-30")}}).empty());
    REQUIRE(d.doc.drawings().sheets.size() == 1);
    CHECK(d.doc.drawings().projection == Projection::ThirdAngle);  // from the US
    const auto& s = d.sheet();
    CHECK(s.name == "Sheet 1");
    CHECK(s.paper == PaperSize::Letter);
    CHECK_FALSE(s.scale);  // picked by itself
    CHECK(s.title.date == "2026-11-30");
    REQUIRE(s.views.size() == 3);
    CHECK(s.views[0].name == "Front");
    CHECK(s.views[0].from.isNil());
    CHECK(s.views[1].name == "Top");
    CHECK(s.views[1].from == s.views[0].id);
    CHECK(s.views[2].name == "Right");
    CHECK(s.views[2].side == ViewSide::Right);
    for (const auto& v : s.views) CHECK_FALSE(v.at);

    // In first-angle, the side to the right of the front is the left side.
    Document europe{DocKind::Part, "Bracket"};
    REQUIRE(
        run(europe, "drawing.add_sheet", {{"projection", std::string("first")}, {"paper", std::string("a3")}})
            .empty());
    CHECK(europe.drawings().projection == Projection::FirstAngle);
    CHECK(europe.drawings().sheets[0].views[2].name == "Left");
    CHECK(europe.drawings().sheets[0].paper == PaperSize::A3);

    // The second sheet uses the projection the first one chose.
    REQUIRE(run(d.doc, "drawing.add_sheet").empty());
    CHECK(d.sheet(1).name == "Sheet 2");
    CHECK(codeOf(run(d.doc, "drawing.add_sheet", {{"projection", std::string("first")}})) ==
          "drawing.projection");

    // Undo takes the sheets away, and with them the projection: the design saves as before.
    REQUIRE(d.doc.undo());
    REQUIRE(d.doc.undo());
    CHECK(d.doc.drawings().empty());
    CHECK_FALSE(d.doc.drawings().projection);
    REQUIRE(d.doc.redo());
    CHECK(d.doc.drawings().projection == Projection::ThirdAngle);
}

TEST_CASE("Views are added, projected, moved and deleted by commands", "[model][drawing]") {
    Design d;
    REQUIRE(run(d.doc, "drawing.add_sheet").empty());

    // A projected view must be of a side next to its base view.
    CHECK(codeOf(run(d.doc, "drawing.add_projected_view",
                     {{"from", std::string("Front")}, {"side", std::string("back")}})) == "drawing.side");
    CHECK(codeOf(run(d.doc, "drawing.add_projected_view",
                     {{"from", std::string("Side")}, {"side", std::string("top")}})) == "drawing.no_view");
    REQUIRE(run(d.doc, "drawing.add_projected_view",
                {{"from", std::string("Right")}, {"side", std::string("back")}})
                .empty());
    CHECK(d.sheet().views.back().name == "Back");
    // A second view of the same side gets a name of its own.
    REQUIRE(run(d.doc, "drawing.add_view", {{"side", std::string("top")}, {"at", sketch::Point2{200, 150}}})
                .empty());
    CHECK(d.sheet().views.back().name == "Top 2");
    CHECK(d.sheet().views.back().at->x == 200);
    CHECK(codeOf(run(d.doc, "drawing.add_view",
                     {{"side", std::string("top")}, {"name", std::string("Top 2")}})) == "drawing.name");

    // Moving a base view moves the views made from it that were put somewhere by hand.
    REQUIRE(run(d.doc, "drawing.move_view", {{"view", std::string("Front")}, {"at", sketch::Point2{80, 60}}})
                .empty());
    REQUIRE(run(d.doc, "drawing.move_view", {{"view", std::string("Right")}, {"at", sketch::Point2{180, 60}}})
                .empty());
    REQUIRE(run(d.doc, "drawing.move_view", {{"view", std::string("Front")}, {"at", sketch::Point2{90, 70}}})
                .empty());
    CHECK(d.sheet().findView(std::string_view("Right"))->at->x == 190);
    CHECK(d.sheet().findView(std::string_view("Right"))->at->y == 70);
    CHECK_FALSE(d.sheet().findView(std::string_view("Top"))->at);  // still placed by itself
    // Left out, the place goes back to by itself.
    REQUIRE(run(d.doc, "drawing.move_view", {{"view", std::string("Right")}}).empty());
    CHECK_FALSE(d.sheet().findView(std::string_view("Right"))->at);

    // A projected view has its base view's scale.
    CHECK(codeOf(run(d.doc, "drawing.set_scale",
                     {{"view", std::string("Top")}, {"scale", std::string("1:2")}})) == "drawing.scale");
    REQUIRE(run(d.doc, "drawing.set_scale", {{"view", std::string("Top 2")}, {"scale", std::string("1:2")}})
                .empty());
    CHECK(d.sheet().findView(std::string_view("Top 2"))->scale == DrawingScale{1, 2});
    REQUIRE(run(d.doc, "drawing.set_scale", {{"view", std::string("Top 2")}, {"scale", std::string("sheet")}})
                .empty());
    CHECK_FALSE(d.sheet().findView(std::string_view("Top 2"))->scale);
    REQUIRE(run(d.doc, "drawing.set_scale", {{"scale", std::string("2:1")}}).empty());
    CHECK(d.sheet().scale == DrawingScale{2, 1});
    CHECK(codeOf(run(d.doc, "drawing.set_scale", {{"scale", std::string("half")}})) == "drawing.scale");

    REQUIRE(run(d.doc, "drawing.set_view",
                {{"view", std::string("Top 2")},
                 {"hidden", false},
                 {"smooth", true},
                 {"name", std::string("Plan")}})
                .empty());
    const auto* plan = d.sheet().findView(std::string_view("Plan"));
    REQUIRE(plan);
    CHECK_FALSE(plan->hidden);
    CHECK(plan->smooth);

    // Deleting a view takes the views made from it too: Right, and Back made from it.
    REQUIRE(run(d.doc, "drawing.delete_view", {{"view", std::string("Right")}}).empty());
    CHECK_FALSE(d.sheet().findView(std::string_view("Right")));
    CHECK_FALSE(d.sheet().findView(std::string_view("Back")));
    CHECK(d.sheet().views.size() == 3);
    REQUIRE(d.doc.undo());
    CHECK(d.sheet().findView(std::string_view("Back")));
    CHECK(d.doc.undoLabel() == "Change Top 2");  // named as it was
}

TEST_CASE("Sheets, the title block and the projection change by commands", "[model][drawing]") {
    Design d;
    CHECK(codeOf(run(d.doc, "drawing.set_title", {{"title", std::string("Bracket")}})) == "drawing.no_sheet");
    REQUIRE(run(d.doc, "drawing.add_sheet").empty());
    REQUIRE(run(d.doc, "drawing.add_sheet", {{"name", std::string("Details")}, {"portrait", true}}).empty());
    CHECK(sheetSize(d.sheet(1)).x == paperSize(PaperSize::Letter).y);

    REQUIRE(run(d.doc, "drawing.set_title",
                {{"sheet", std::string("Details")},
                 {"drawn_by", std::string("Ana")},
                 {"class", std::string("Eng 1")}})
                .empty());
    CHECK(d.sheet(1).title.drawnBy == "Ana");
    CHECK(d.sheet(1).title.className == "Eng 1");
    CHECK(d.sheet(0).title.drawnBy.empty());
    // Empty lines are filled in from the design.
    const auto shown = titleShown(d.doc, {"PLA", "PLA", "Aluminum 6061"}, d.sheet(1).title);
    CHECK(shown.title == "Bracket");
    CHECK(shown.material == "PLA, Aluminum 6061");
    CHECK(shown.drawnBy == "Ana");

    CHECK(codeOf(run(d.doc, "drawing.set_sheet",
                     {{"sheet", std::string("Details")}, {"name", std::string("Sheet 1")}})) ==
          "drawing.name");
    REQUIRE(run(d.doc, "drawing.set_sheet", {{"sheet", std::string("Details")}, {"paper", std::string("a4")}})
                .empty());
    CHECK(d.sheet(1).paper == PaperSize::A4);
    CHECK(codeOf(run(d.doc, "drawing.set_sheet", {{"sheet", std::string("Nope")}})) == "drawing.no_sheet");

    // Changing the projection puts the views made from another back where they go by themselves.
    REQUIRE(run(d.doc, "drawing.move_view", {{"view", std::string("Top")}, {"at", sketch::Point2{80, 150}}})
                .empty());
    REQUIRE(run(d.doc, "drawing.set_projection", {{"projection", std::string("first")}}).empty());
    CHECK(d.doc.drawings().projection == Projection::FirstAngle);
    CHECK_FALSE(d.sheet().findView(std::string_view("Top"))->at);
    // The right side is still next to the front: it just goes on the other side of it.
    CHECK(projectedPlace(ViewSide::Front, ViewSide::Right, Projection::FirstAngle)->x == -1);

    REQUIRE(run(d.doc, "drawing.delete_sheet", {{"sheet", std::string("Sheet 1")}}).empty());
    REQUIRE(run(d.doc, "drawing.delete_sheet", {{"sheet", std::string("Details")}}).empty());
    CHECK(d.doc.drawings().empty());
    CHECK_FALSE(d.doc.drawings().projection);
}

TEST_CASE("checkDrawings finds drawings that can't be", "[model][drawing]") {
    Drawings d;
    d.projection = Projection::ThirdAngle;
    Sheet s;
    s.id = SheetId::generate();
    s.name = "Sheet 1";
    DrawingView front;
    front.id = DrawingViewId::generate();
    front.name = "Front";
    DrawingView top = front;
    top.id = DrawingViewId::generate();
    top.name = "Top";
    top.side = ViewSide::Top;
    top.from = front.id;
    s.views = {front, top};
    d.sheets = {s};
    CHECK_FALSE(checkDrawings(d));

    auto broken = d;
    broken.projection.reset();
    CHECK(checkDrawings(broken)->code == "drawing.projection");
    broken = d;
    std::swap(broken.sheets[0].views[0], broken.sheets[0].views[1]);  // made from a view after it
    CHECK(checkDrawings(broken)->code == "drawing.no_view");
    broken = d;
    broken.sheets[0].views[1].scale = DrawingScale{1, 2};
    CHECK(checkDrawings(broken)->code == "drawing.scale");
    broken = d;
    broken.sheets[0].scale = DrawingScale{0, 2};
    CHECK(checkDrawings(broken)->code == "drawing.scale");
    broken = d;
    broken.sheets.push_back(d.sheets[0]);
    CHECK(checkDrawings(broken)->code == "drawing.name");
}
