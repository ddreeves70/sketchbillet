// The pegboard (tests/load/Designs.h) open in the desktop app: what a student
// clicks, and how long the window freezes for each.

#include <catch2/catch_test_macros.hpp>

#include <QDoubleSpinBox>
#include <QScrollArea>
#include <QScrollBar>
#include <QTabBar>
#include <QTreeWidget>

#include <cmath>

#include "AppLoad.h"
#include "Designs.h"
#include "sb/io/SketchBilletFile.h"
#include "sb/plugins/Drawings.h"

using namespace sb;
using namespace sb::load;

namespace {

QTreeWidgetItem* row(QTreeWidget* tree, const std::string& name) {
    QTreeWidgetItem* found = nullptr;
    for (int i = 0; i < tree->topLevelItemCount() && !found; ++i) {
        auto* item = tree->topLevelItem(i);
        if (item->text(0).startsWith(QString::fromStdString(name))) found = item;
    }
    INFO("the feature tree's row for " << name);
    REQUIRE(found);
    return found;
}

}  // namespace

TEST_CASE("app: the pegboard open in the desktop app", "[load][app_pegboard]") {
    const auto sizes = load::sizes(10, 100);
    Results results("app_pegboard");
    const auto folder = std::filesystem::temp_directory_path() / "sb-load-app-pegboard";
    std::filesystem::create_directories(folder);
    for (const int n : {sizes.n, 2 * sizes.n}) {
        INFO(n << " holes");
        const auto file = folder / "pegboard.sb";
        Pegboard p;
        std::string firstName, lastName;
        {
            Model m(std::make_unique<model::Document>(model::DocKind::Part, "Pegboard"));
            p = makePegboard(m, n);
            m.run("drawing.add_sheet", {{"paper", std::string("a3")}, {"projection", std::string("third")}});
            firstName = m.doc->find(p.firstHole)->name();
            lastName = m.doc->find(p.lastHole)->name();
            REQUIRE(io::writeFile(*m.doc, file).empty());
        }
        App app;
        FreezeWatch watch;
        auto volume = [&]() -> double {
            const auto* report = app.rebuild();
            const auto* shape = report ? report->shapeOf(p.lastHole) : nullptr;
            return shape ? app.kernel->massProps(*shape).volume : -1;
        };
        auto is = [&](double first, double last) {
            return [&, first, last] {
                return std::abs(volume() - p.volume(n, first, last)) < 1e-6 * p.volume(n);
            };
        };
        auto diameter = [&] {
            return app.properties()->findChild<QDoubleSpinBox*>(QStringLiteral("diameter"));
        };
        auto pick = [&](const std::string& name) {
            return [&, name] {
                app.tree()->clearSelection();
                row(app.tree(), name)->setSelected(true);
            };
        };

        // Open: until the feature tree shows every step, and the plate is right.
        timeIt(
            results, watch, "open", n, [&] { REQUIRE(app.shell->openDesign(file).empty()); },
            [&] { return app.tree()->topLevelItemCount() >= n + 1 && is(4, 4)(); });
        // Pick the last hole in the tree: until Properties shows its diameter.
        timeIt(results, watch, "pick_step", n, pick(lastName),
               [&] { return diameter() && diameter()->isVisible() && diameter()->value() == 4; });
        // Make it 5 mm across: until the plate is rebuilt with it.
        timeIt(results, watch, "edit_last", n, [&] { diameter()->setValue(5); }, is(4, 5));
        // The same for the first hole: every hole after it is drilled again.
        timeIt(results, watch, "pick_first", n, pick(firstName),
               [&] { return diameter() && diameter()->value() == 4; });
        timeIt(results, watch, "edit_first", n, [&] { diameter()->setValue(5); }, is(5, 5));
        timeIt(results, watch, "undo", n, [&] { app.shell->undoAction()->trigger(); }, is(4, 5));
        timeIt(results, watch, "redo", n, [&] { app.shell->redoAction()->trigger(); }, is(5, 5));
        // Pick a face of the plate, as clicking it in the view does.
        timeIt(
            results, watch, "pick_face", n,
            [&] {
                REQUIRE(
                    app.shell->selectElements(QString::fromStdString(lastName), kernel::TopoKind::Face, {1}));
            },
            [] { return true; });
        // Scroll the feature tree to the bottom, and the timeline to its end.
        timeIt(
            results, watch, "scroll_tree", n,
            [&] { app.tree()->verticalScrollBar()->setValue(app.tree()->verticalScrollBar()->maximum()); },
            [] { return true; });
        app.ui.showPanel("sb.timeline.panel");
        settle();
        auto* timeline = app.shell->panelWidget(QStringLiteral("sb.timeline.panel"));
        REQUIRE(timeline);
        auto* scroll = timeline->findChild<QScrollArea*>(QStringLiteral("sb.timeline.scroll"));
        REQUIRE(scroll);
        // Its steps fit at the small sizes; at the full ones, there's a way to go.
        if (sizes.label == "full") CHECK(scroll->horizontalScrollBar()->maximum() > 0);
        timeIt(
            results, watch, "scroll_timeline", n,
            [&] { scroll->horizontalScrollBar()->setValue(scroll->horizontalScrollBar()->maximum()); },
            [] { return true; });
        // Show the drawing: until its sheet is laid out.
        auto* drawings = app.shell->panelWidget(QStringLiteral("sb.drawings.panel"));
        REQUIRE(drawings);
        timeIt(
            results, watch, "show_drawing", n, [&] { app.ui.showPanel("sb.drawings.panel"); },
            [&] {
                auto* canvas = static_cast<plugins::SheetCanvas*>(
                    drawings->findChild<QWidget*>(QStringLiteral("sb.drawings.canvas")));
                return canvas && canvas->isVisible() && canvas->drawn();
            });
        results.record("memory_mb", n, peakMemoryMb());
    }
    std::filesystem::remove_all(folder);
    results.finish(sizes);
}
