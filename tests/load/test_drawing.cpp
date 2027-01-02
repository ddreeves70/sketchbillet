// Drawings: the pegboard and the robot (see Designs.h) on sheets, laid out with
// their sizes and parts list, and written as a PDF.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <variant>

#include "Designs.h"
#include "sb/io/DrawingExport.h"
#include "sb/model/DrawingLayout.h"

using namespace sb;
using namespace sb::load;

TEST_CASE("drawing: big designs on drawing sheets", "[load][drawing]") {
    const auto sizes = load::sizes(10, 100);
    Results results("drawing");
    for (const int n : {sizes.n, 2 * sizes.n}) {
        INFO(n << " holes and components");
        {
            Model m(std::make_unique<model::Document>());
            makePegboard(m, n);
            m.run("drawing.add_sheet", {{"paper", std::string("a3")}, {"projection", std::string("third")}});
            m.rebuildAll();
            model::DrawnSheet sheet;
            results.time("layout_pegboard", n, [&] {
                sheet = model::drawSheet(*m.doc, *m.last, *m.kernel, m.doc->drawings().sheets.at(0));
            });
            // From the top, each hole is a whole circle.
            const auto top = std::find_if(sheet.views.begin(), sheet.views.end(),
                                          [](const model::DrawnView& v) { return v.name == "Top"; });
            REQUIRE(top != sheet.views.end());
            const auto circles = std::count_if(top->visible.begin(), top->visible.end(), [](const auto& l) {
                return std::holds_alternative<kernel::Circle2>(l.curve);
            });
            CHECK(circles == n);
            std::string pdf;
            results.time("pdf_pegboard", n, [&] { pdf = io::pdfBytes({sheet}, "Pegboard"); });
            CHECK(pdf.rfind("%PDF", 0) == 0);
        }
        {
            Model m(std::make_unique<model::Document>(model::DocKind::Part, "Robot"));
            makeRobot(m, n);
            m.run("drawing.add_sheet", {{"paper", std::string("a3")}, {"projection", std::string("third")}});
            m.rebuildAll();
            model::DrawnSheet sheet;
            results.time("layout_robot", n, [&] {
                sheet = model::drawSheet(*m.doc, *m.last, *m.kernel, m.doc->drawings().sheets.at(0));
            });
            REQUIRE(sheet.partsList);
            REQUIRE(sheet.partsList->rows.size() == 10);
            for (const auto& row : sheet.partsList->rows) CHECK(row.count == n / 10);
            // Move a view, and lay the sheet out again: the bodies are as they were.
            m.run("drawing.move_view", {{"view", std::string("Front")}, {"at", sketch::Point2{150, 150}}});
            m.rebuild();  // as the app does: nothing to build again
            results.time("relayout_robot", n, [&] {
                sheet = model::drawSheet(*m.doc, *m.last, *m.kernel, m.doc->drawings().sheets.at(0));
            });
            const auto front = std::find_if(sheet.views.begin(), sheet.views.end(),
                                            [](const model::DrawnView& v) { return v.name == "Front"; });
            REQUIRE(front != sheet.views.end());
            CHECK(!front->visible.empty());
            CHECK(front->at.x == 150);
            CHECK(front->at.y == 150);
            std::string pdf;
            results.time("pdf_robot", n, [&] { pdf = io::pdfBytes({sheet}, "Robot"); });
            CHECK(pdf.rfind("%PDF", 0) == 0);
        }
        results.record("memory_mb", n, peakMemoryMb());
    }
    results.finish(sizes);
}
