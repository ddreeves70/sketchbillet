// Assemblies: a tower of components from ten parts, each joined on top of the
// one before (see Designs.h).

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <numeric>

#include "Designs.h"
#include "sb/io/SketchBilletFile.h"
#include "sb/io/ThreeMf.h"
#include "sb/model/AssemblyCommands.h"

using namespace sb;
using namespace sb::load;
using Catch::Approx;

TEST_CASE("robot: an assembly of a tower of joined components", "[load][robot]") {
    const auto sizes = load::sizes(10, 100);
    Results results("robot");
    const auto folder = std::filesystem::temp_directory_path() / "sb-load-robot";
    std::filesystem::create_directories(folder);
    for (const int n : {sizes.n, 2 * sizes.n}) {
        INFO(n << " components");
        Model m(std::make_unique<model::Document>(model::DocKind::Part, "Robot"));
        const auto robot = makeRobot(m, n);
        // The top's middle: on the tower's axis, as high as all of them together.
        auto checkTop = [&] {
            const double h = robot.heights.back();
            const double all = std::accumulate(robot.heights.begin(), robot.heights.end(), 0.0);
            const auto top = kernel::apply(*m.last->placementOf(robot.components.back()), {10, 10, h});
            CHECK(top.x == Approx(10));
            CHECK(top.y == Approx(10));
            CHECK(top.z == Approx(all));
        };

        results.time("rebuild", n, [&] { m.rebuildAll(); });
        checkTop();
        // Turn the first turning joint further: everything above it turns.
        model::Joint j = *m.doc->findJoint(robot.joints[1]);
        j.value = 40 * kPi / 180;
        REQUIRE(m.doc->execute(std::make_unique<model::SetJointCommand>(j)).empty());
        results.time("edit_joint", n, [&] { m.rebuild(); });
        checkTop();
        results.time("undo", n, [&] {
            REQUIRE(m.doc->undo());
            m.rebuild();
        });
        results.time("redo", n, [&] {
            REQUIRE(m.doc->redo());
            m.rebuild();
        });
        checkTop();

        const auto file = folder / "robot.sb";
        results.time("save", n, [&] { REQUIRE(io::writeFile(*m.doc, file).empty()); });
        results.record("file_kb", n, static_cast<double>(std::filesystem::file_size(file)) / 1024);
        results.time("open", n, [&] { REQUIRE(io::openFile(file).ok()); });
        results.time("export_3mf", n, [&] {
            REQUIRE(io::exportAssembly3mf(*m.doc, *m.last, *m.kernel, io::AssemblyLayout::Assembled,
                                          folder / "robot.3mf")
                        .empty());
        });
        results.record("memory_mb", n, peakMemoryMb());
    }
    std::filesystem::remove_all(folder);
    results.finish(sizes);
}
