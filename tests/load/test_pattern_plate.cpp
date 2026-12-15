// Big Booleans: a hole patterned in rows, then every hole's top rim rounded.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

#include "Designs.h"
#include "sb/io/SketchBilletFile.h"

using namespace sb;
using namespace sb::load;
using Catch::Approx;

namespace {

constexpr double kThick = 5;
constexpr double kRound = 0.5;  // the rims' fillet radius (mm)

// What rounding a hole's rim takes away (mm^3): the corner's cross-section,
// r^2 (1 - pi/4), swept round the hole (Pappus), its centroid r (10 - 3 pi) /
// (12 - 3 pi) out from the hole's wall.
double rim(double holeRadius) {
    const double area = kRound * kRound * (1 - kPi / 4);
    const double out = kRound * (10 - 3 * kPi) / (12 - 3 * kPi);
    return 2 * kPi * (holeRadius + out) * area;
}

double volume(int holes, double depth, double d) {
    return 100 * depth * kThick - holes * (kPi * d * d / 4 * kThick + rim(d / 2));
}

}  // namespace

TEST_CASE("pattern plate: a hole in rows, every rim rounded", "[load][pattern_plate]") {
    const auto sizes = load::sizes(10, 100);
    Results results("pattern_plate");
    const auto folder = std::filesystem::temp_directory_path() / "sb-load-pattern-plate";
    std::filesystem::create_directories(folder);
    for (const int n : {sizes.n, 2 * sizes.n}) {
        INFO(n << " holes");
        Model m(std::make_unique<model::Document>());
        const int rows = n / 10;
        const double depth = 10.0 * rows;
        const auto plate = m.add("feature.add_box", {{"size", kernel::Vec3{100, depth, kThick}}});
        const auto& first = m.rebuild();
        const auto front = elementWhere(first, plate, kernel::TopoKind::Edge, at({50, 0, kThick}));
        const auto left = elementWhere(first, plate, kernel::TopoKind::Edge, at({0, depth / 2, kThick}));
        const auto hole = m.add("feature.add_hole", {{"body", plate},
                                                     {"edges", std::vector{front, left}},
                                                     {"distances", sketch::Point2{5, 5}},
                                                     {"diameter", 4.0}});
        const auto pattern = m.add("feature.add_pattern", {{"steps", std::vector{hole}},
                                                           {"count", std::int64_t{10}},
                                                           {"spacing", 10.0},
                                                           {"count2", std::int64_t{rows}},
                                                           {"spacing2", 10.0}});
        const auto rims =
            elementsWhere(m.rebuild(), pattern, kernel::TopoKind::Edge, [](const kernel::ElementInfo& e) {
                return e.geom == kernel::GeomKind::Circle && std::abs(e.center.z - kThick) < 1e-9;
            });
        REQUIRE(rims.size() == static_cast<std::size_t>(n));
        // The holes alone, before their rims are rounded.
        results.time("rebuild_holes", n, [&] { m.rebuildAll(); });
        CHECK(m.volume(pattern) == Approx(100 * depth * kThick - n * kPi * 4 * kThick));
        const auto fillet =
            m.add("feature.add_fillet", {{"body", pattern}, {"edges", rims}, {"radius", kRound}});

        results.time("rebuild", n, [&] { m.rebuildAll(); });
        CHECK(m.volume(fillet) == Approx(volume(n, depth, 4)));

        m.run("feature.set_value", {{"feature", hole}, {"setting", std::string("diameter")}, {"value", 5.0}});
        results.time("edit_hole", n, [&] { m.rebuild(); });
        CHECK(m.volume(fillet) == Approx(volume(n, depth, 5)));
        results.time("undo", n, [&] {
            REQUIRE(m.doc->undo());
            m.rebuild();
        });
        CHECK(m.volume(fillet) == Approx(volume(n, depth, 4)));
        results.time("redo", n, [&] {
            REQUIRE(m.doc->redo());
            m.rebuild();
        });
        CHECK(m.volume(fillet) == Approx(volume(n, depth, 5)));

        const auto file = folder / "plate.sb";
        results.time("save", n, [&] { REQUIRE(io::writeFile(*m.doc, file).empty()); });
        results.record("file_kb", n, static_cast<double>(std::filesystem::file_size(file)) / 1024);
        results.time("open", n, [&] { REQUIRE(io::openFile(file).ok()); });
        results.time("export_step", n, [&] {
            REQUIRE(
                m.kernel->exportFile(*m.last->shapeOf(fillet), kernel::ExportFormat::Step, folder / "p.step")
                    .empty());
        });
        results.record("memory_mb", n, peakMemoryMb());
    }
    std::filesystem::remove_all(folder);
    results.finish(sizes);
}
