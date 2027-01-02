// The robot assembly (tests/load/Designs.h) open in the desktop app: what a
// student clicks, and how long the window freezes for each.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

#include <QScrollBar>
#include <QTreeWidget>

#include "AppLoad.h"
#include "Designs.h"
#include "sb/io/SketchBilletFile.h"
#include "sb/plugins/Drawings.h"

using namespace sb;
using namespace sb::load;

TEST_CASE("app: the robot assembly open in the desktop app", "[load][app_robot]") {
    const auto sizes = load::sizes(10, 100);
    Results results("app_robot");
    const auto folder = std::filesystem::temp_directory_path() / "sb-load-app-robot";
    std::filesystem::create_directories(folder);
    for (const int n : {sizes.n, 2 * sizes.n}) {
        INFO(n << " components");
        const auto file = folder / "robot.sb";
        {
            Model m(std::make_unique<model::Document>(model::DocKind::Part, "Robot"));
            makeRobot(m, n);
            m.run("drawing.add_sheet", {{"paper", std::string("a3")}, {"projection", std::string("third")}});
            REQUIRE(io::writeFile(*m.doc, file).empty());
        }
        App app;
        FreezeWatch watch;

        // Open: until it's rebuilt and the tree lists the components.
        timeIt(
            results, watch, "open", n, [&] { REQUIRE(app.shell->openDesign(file).empty()); },
            [&] {
                const auto* report = app.rebuild();
                return report && report->ok() && app.tree()->topLevelItemCount() > 0;
            });
        CHECK(app.doc().components().size() == static_cast<std::size_t>(n));
        // The tree's first group is the components, one row each.
        auto* components = app.tree()->topLevelItem(0);
        REQUIRE(components->childCount() == n);
        // Pick the first component in the tree.
        timeIt(
            results, watch, "pick_component", n,
            [&] {
                app.tree()->clearSelection();
                components->child(0)->setSelected(true);
            },
            [&] { return app.host->selection().components().size() == 1; });
        timeIt(
            results, watch, "scroll_tree", n,
            [&] { app.tree()->verticalScrollBar()->setValue(app.tree()->verticalScrollBar()->maximum()); },
            [] { return true; });
        // Show the drawing: until its sheet, with its parts list, is laid out.
        auto* drawings = app.shell->panelWidget(QStringLiteral("sb.drawings.panel"));
        REQUIRE(drawings);
        timeIt(
            results, watch, "show_drawing", n, [&] { app.ui.showPanel("sb.drawings.panel"); },
            [&] {
                auto* canvas = static_cast<plugins::SheetCanvas*>(
                    drawings->findChild<QWidget*>(QStringLiteral("sb.drawings.canvas")));
                const auto* drawn = canvas && canvas->isVisible() ? canvas->drawn() : nullptr;
                return drawn && drawn->partsList && drawn->partsList->rows.size() == 10;
            });
        // Move the front view on the sheet: until it's laid out again there. The
        // bodies are as they were.
        auto* canvas = static_cast<plugins::SheetCanvas*>(
            drawings->findChild<QWidget*>(QStringLiteral("sb.drawings.canvas")));
        REQUIRE(canvas);
        timeIt(
            results, watch, "move_view", n,
            [&] {
                REQUIRE(app.host->documents()
                            .run(app.shell->activeDesign(), "drawing.move_view",
                                 {{"view", std::string("Front")}, {"at", sketch::Point2{150, 150}}})
                            .empty());
            },
            [&] {
                const auto* drawn = canvas->drawn();
                if (!drawn) return false;
                const auto front = std::find_if(drawn->views.begin(), drawn->views.end(),
                                                [](const model::DrawnView& v) { return v.name == "Front"; });
                return front != drawn->views.end() && front->at.x == 150 && !front->visible.empty();
            });
        results.record("memory_mb", n, peakMemoryMb());
    }
    std::filesystem::remove_all(folder);
    results.finish(sizes);
}
