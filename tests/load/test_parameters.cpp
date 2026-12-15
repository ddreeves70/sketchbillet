// Formulas: a chain of parameters, each the one before plus 0.1 mm, and a box
// for every tenth one, as long as it says.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <string>

#include "Designs.h"
#include "sb/io/SketchBilletFile.h"

using namespace sb;
using namespace sb::load;
using Catch::Approx;

namespace {

// p1 is `first` mm; pk is p1 + 0.1 (k - 1) mm. Box k is pk x 10 x 10 mm.
double volume(int count, double first) {
    double v = 0;
    for (int k = 10; k <= count; k += 10) v += (first + 0.1 * (k - 1)) * 100;
    return v;
}

}  // namespace

TEST_CASE("parameters: a chain of formulas driving boxes", "[load][parameters]") {
    const auto sizes = load::sizes(20, 200);
    Results results("parameters");
    const auto folder = std::filesystem::temp_directory_path() / "sb-load-parameters";
    std::filesystem::create_directories(folder);
    for (const int n : {sizes.n, 2 * sizes.n}) {
        INFO(n << " parameters");
        Model m(std::make_unique<model::Document>());
        m.run("parameter.set", {{"name", std::string("p1")}, {"value", std::string("10 mm")}});
        for (int k = 2; k <= n; ++k)
            m.run("parameter.set",
                  {{"name", "p" + std::to_string(k)}, {"value", "p" + std::to_string(k - 1) + " + 0.1 mm"}});
        for (int k = 10; k <= n; k += 10) {
            const auto box = m.add("feature.add_box", {{"corner", kernel::Vec3{0, 15.0 * (k / 10), 0}},
                                                       {"size", kernel::Vec3{1, 10, 10}}});
            m.run(
                "feature.set_value",
                {{"feature", box}, {"setting", std::string("size_x")}, {"formula", "p" + std::to_string(k)}});
        }
        auto total = [&] {
            double v = 0;
            for (const auto& body : m.last->bodies()) v += m.volume(body);
            return v;
        };

        results.time("rebuild", n, [&] { m.rebuildAll(); });
        CHECK(total() == Approx(volume(n, 10)));
        m.run("parameter.set", {{"name", std::string("p1")}, {"value", std::string("20 mm")}});
        results.time("edit_parameter", n, [&] { m.rebuild(); });
        CHECK(total() == Approx(volume(n, 20)));
        results.time("undo", n, [&] {
            REQUIRE(m.doc->undo());
            m.rebuild();
        });
        CHECK(total() == Approx(volume(n, 10)));
        results.time("redo", n, [&] {
            REQUIRE(m.doc->redo());
            m.rebuild();
        });
        CHECK(total() == Approx(volume(n, 20)));

        const auto file = folder / "parameters.sb";
        results.time("save", n, [&] { REQUIRE(io::writeFile(*m.doc, file).empty()); });
        results.record("file_kb", n, static_cast<double>(std::filesystem::file_size(file)) / 1024);
        results.time("open", n, [&] { REQUIRE(io::openFile(file).ok()); });
        results.record("memory_mb", n, peakMemoryMb());
    }
    std::filesystem::remove_all(folder);
    results.finish(sizes);
}
