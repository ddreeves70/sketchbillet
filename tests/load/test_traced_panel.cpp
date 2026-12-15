// The sketch solver: one sketch of many shapes, each a square with a round hole,
// extruded into a panel, as if traced from a picture for a laser cutter.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "Designs.h"
#include "sb/io/SketchBilletFile.h"

using namespace sb;
using namespace sb::load;
using Catch::Approx;

namespace {

// Each shape: a 16 mm square with a hole 8 mm across in its middle.
double volume(int shapes, double height) {
    return shapes * (16 * 16 - kPi * 4 * 4) * height;
}

}  // namespace

TEST_CASE("traced panel: one sketch of many shapes, extruded", "[load][traced_panel]") {
    const auto sizes = load::sizes(5, 50);
    Results results("traced_panel");
    const auto folder = std::filesystem::temp_directory_path() / "sb-load-traced-panel";
    std::filesystem::create_directories(folder);
    for (const int n : {sizes.n, 2 * sizes.n}) {
        INFO(n << " shapes");
        Model m(std::make_unique<model::Document>());
        const auto sketch = m.add("feature.add_sketch", {});
        for (int i = 0; i < n; ++i) {
            const double x = 20.0 * (i % 10), y = 20.0 * (i / 10);
            m.run(
                "sketch.add_rectangle",
                {{"sketch", sketch}, {"from", sketch::Point2{x, y}}, {"to", sketch::Point2{x + 16, y + 16}}});
            m.run("sketch.add_circle",
                  {{"sketch", sketch}, {"center", sketch::Point2{x + 8, y + 8}}, {"radius", 4.0}});
        }
        // The sketch alone: solved, and its shapes found.
        results.time("rebuild_sketch", n, [&] { m.rebuildAll(); });
        const auto panel = m.add("feature.add_extrude", {{"sketch", sketch}, {"distance", 3.0}});

        results.time("rebuild", n, [&] { m.rebuildAll(); });
        CHECK(m.volume(panel) == Approx(volume(n, 3)));

        // A change after the sketch: it isn't solved again.
        m.run("feature.set_value",
              {{"feature", panel}, {"setting", std::string("distance")}, {"value", 4.0}});
        results.time("edit_extrude", n, [&] { m.rebuild(); });
        CHECK(m.volume(panel) == Approx(volume(n, 4)));
        // A change to the sketch: one more line, off to the side.
        m.run("sketch.add_line",
              {{"sketch", sketch}, {"from", sketch::Point2{-20, 0}}, {"to", sketch::Point2{-10, 0}}});
        results.time("edit_sketch", n, [&] { m.rebuild(); });
        CHECK(m.volume(panel) == Approx(volume(n, 4)));
        results.time("undo", n, [&] {
            REQUIRE(m.doc->undo());
            m.rebuild();
        });
        results.time("redo", n, [&] {
            REQUIRE(m.doc->redo());
            m.rebuild();
        });
        CHECK(m.volume(panel) == Approx(volume(n, 4)));

        const auto file = folder / "panel.sb";
        results.time("save", n, [&] { REQUIRE(io::writeFile(*m.doc, file).empty()); });
        results.record("file_kb", n, static_cast<double>(std::filesystem::file_size(file)) / 1024);
        results.time("open", n, [&] { REQUIRE(io::openFile(file).ok()); });
        results.time("export_step", n, [&] {
            REQUIRE(
                m.kernel->exportFile(*m.last->shapeOf(panel), kernel::ExportFormat::Step, folder / "p.step")
                    .empty());
        });
        results.record("memory_mb", n, peakMemoryMb());
    }
    std::filesystem::remove_all(folder);
    results.finish(sizes);
}
