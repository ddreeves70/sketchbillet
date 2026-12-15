// A long timeline: a plate with a Hole step for each hole (see Designs.h).

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "Designs.h"
#include "sb/io/SketchBilletFile.h"
#include "sb/io/ThreeMf.h"

using namespace sb;
using namespace sb::load;
using Catch::Approx;

TEST_CASE("pegboard: a plate with a Hole step for each hole", "[load][pegboard]") {
    const auto sizes = load::sizes(10, 100);
    Results results("pegboard");
    const auto folder = std::filesystem::temp_directory_path() / "sb-load-pegboard";
    std::filesystem::create_directories(folder);
    for (const int n : {sizes.n, 2 * sizes.n}) {
        INFO(n << " holes");
        Model m(std::make_unique<model::Document>());
        const auto p = makePegboard(m, n);

        results.time("rebuild", n, [&] { m.rebuildAll(); });
        CHECK(m.volume(p.lastHole) == Approx(p.volume(n)));

        auto diameter = [&](const FeatureId& hole, double d) {
            m.run("feature.set_value",
                  {{"feature", hole}, {"setting", std::string("diameter")}, {"value", d}});
        };
        diameter(p.lastHole, 5);
        results.time("edit_last", n, [&] { m.rebuild(); });
        CHECK(m.volume(p.lastHole) == Approx(p.volume(n, 4, 5)));
        diameter(p.firstHole, 5);
        results.time("edit_first", n, [&] { m.rebuild(); });
        CHECK(m.volume(p.lastHole) == Approx(p.volume(n, 5, 5)));

        results.time("undo", n, [&] {
            REQUIRE(m.doc->undo());
            m.rebuild();
        });
        CHECK(m.volume(p.lastHole) == Approx(p.volume(n, 4, 5)));
        results.time("redo", n, [&] {
            REQUIRE(m.doc->redo());
            m.rebuild();
        });
        CHECK(m.volume(p.lastHole) == Approx(p.volume(n, 5, 5)));

        const auto file = folder / "pegboard.sb";
        results.time("save", n, [&] { REQUIRE(io::writeFile(*m.doc, file).empty()); });
        results.record("file_kb", n, static_cast<double>(std::filesystem::file_size(file)) / 1024);
        io::OpenResult opened;
        results.time("open", n, [&] { opened = io::openFile(file); });
        REQUIRE(opened.ok());
        CHECK(opened.document->featureCount() == m.doc->featureCount());

        const auto& shape = *m.last->shapeOf(p.lastHole);
        results.time("export_step", n, [&] {
            REQUIRE(m.kernel->exportFile(shape, kernel::ExportFormat::Step, folder / "p.step").empty());
        });
        results.time("export_3mf", n, [&] {
            REQUIRE(io::export3mf(*m.doc, *m.last, *m.kernel, p.lastHole, folder / "p.3mf").empty());
        });
        results.record("memory_mb", n, peakMemoryMb());
    }
    std::filesystem::remove_all(folder);
    results.finish(sizes);
}
