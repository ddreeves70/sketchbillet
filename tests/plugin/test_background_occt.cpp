// Rebuilding in the background with the real kernel, while this thread does what
// the window does with the last rebuild's shapes: mesh, export, measure and draw
// them. Kernel operations never write into shapes they're given
// (tests/kernel/test_inputs_unchanged_occt.cpp), so both can work at once.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <filesystem>
#include <functional>
#include <mutex>
#include <numbers>
#include <thread>
#include <vector>

#include "sb/kernel/Projection.h"
#include "sb/kernel_occt/OcctKernel.h"
#include "sb/model/CommandRegistry.h"
#include "sb/model/Document.h"
#include "sb/model/Naming.h"
#include "sb/plugin/DocumentList.h"
#include "sb/plugin/EventBus.h"
#include "sb/plugin/Events.h"

using namespace sb;
using namespace sb::plugin;
using Catch::Approx;

namespace {

struct Posted {
    std::mutex mutex;
    std::vector<std::function<void()>> waiting;
    DocumentList::Post post() {
        return [this](std::function<void()> f) {
            std::lock_guard lock(mutex);
            waiting.push_back(std::move(f));
        };
    }
    void runWaiting() {
        std::vector<std::function<void()>> now;
        {
            std::lock_guard lock(mutex);
            now.swap(waiting);
        }
        for (auto& f : now) f();
    }
};

}  // namespace

TEST_CASE("a design rebuilds in the background while its last shapes are meshed and drawn",
          "[plugin][documents][occt][threads]") {
    auto kernel = kernel::makeOcctKernel();
    EventBus bus;
    DocumentList docs(bus, model::CommandRegistry::builtin(), kernel.get());
    Posted posted;
    docs.setBackground(posted.post());
    int finished = 0;
    auto sub = bus.subscribe<RebuildFinished>([&](const RebuildFinished&) { ++finished; });

    // A plate 100 x 20 x 5 mm with 20 holes, one Hole step each.
    const DocId id = docs.add(std::make_unique<model::Document>());
    docs.waitForRebuilds();
    REQUIRE(docs.run(id, "feature.add_box", {{"size", kernel::Vec3{100, 20, 5}}}).empty());
    docs.waitForRebuilds();
    std::vector<FeatureId> holes;
    for (int i = 0; i < 20; ++i) {
        const auto* doc = docs.find(id);
        const auto body = doc->featureAt(doc->featureCount() - 1).id();
        const auto& names = *docs.lastRebuild(id)->result(body)->names;
        auto edgeAt = [&](kernel::Point3 p) {
            const auto& edges = names.elements.edges;
            for (std::size_t e = 0; e < edges.size(); ++e)
                if (std::abs(edges[e].center.x - p.x) < 1e-6 && std::abs(edges[e].center.y - p.y) < 1e-6 &&
                    std::abs(edges[e].center.z - p.z) < 1e-6)
                    return model::referTo(names, kernel::TopoKind::Edge, static_cast<int>(e));
            FAIL("no edge there");
            return model::GeometryRef{};
        };
        REQUIRE(docs.run(id, "feature.add_hole",
                         {{"body", body},
                          {"edges", std::vector{edgeAt({50, 0, 5}), edgeAt({0, 10, 5})}},
                          {"distances", sketch::Point2{5.0 + 10 * (i / 10), 5.0 + 10 * (i % 10)}},
                          {"diameter", 4.0}})
                    .empty());
        docs.waitForRebuilds();
        holes.push_back(docs.find(id)->featureAt(docs.find(id)->featureCount() - 1).id());
    }

    // Change the first hole's size again and again, each change stopping the
    // rebuild before it, while this thread works on the last whole rebuild.
    const auto folder = std::filesystem::temp_directory_path() / "sb-background-occt";
    std::filesystem::create_directories(folder);
    int worked = 0;
    for (int round = 0; round < 12; ++round) {
        const double d = round % 2 ? 5.0 : 3.0;
        REQUIRE(docs.run(id, "feature.set_value",
                         {{"feature", holes.front()}, {"setting", std::string("diameter")}, {"value", d}})
                    .empty());
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(round % 3 ? 30 : 400);
        while (std::chrono::steady_clock::now() < until && docs.rebuilding(id)) {
            const auto* report = docs.lastRebuild(id);
            for (const auto& body : report->bodies()) {
                const auto& shape = *report->shapeOf(body);
                CHECK_FALSE(kernel->tessellate(shape, {0.1, 0.35}).triangles.empty());
                CHECK(kernel->massProps(shape).volume > 0);
                CHECK(kernel->exportFile(shape, kernel::ExportFormat::Stl, folder / "b.stl").empty());
                CHECK_FALSE(kernel->project({shape}, kernel::ViewDirection{{0, 0, -1}, {0, 1, 0}}, {})
                                .visible.empty());
                ++worked;
            }
            posted.runWaiting();
        }
    }
    docs.waitForRebuilds();
    posted.runWaiting();
    std::filesystem::remove_all(folder);
    CHECK(worked > 0);
    CHECK(finished > 0);

    // The last change won: the first hole is 5 mm across, the others 4 mm.
    const auto* report = docs.lastRebuild(id);
    REQUIRE(report->ok());
    const double expected =
        100 * 20 * 5 - 19 * (std::numbers::pi * 2 * 2 * 5) - std::numbers::pi * 2.5 * 2.5 * 5;
    CHECK(kernel->massProps(*report->shapeOf(holes.back())).volume == Approx(expected));
    // The same as rebuilding it in place, from scratch.
    const auto fresh = docs.find(id)->regenerate(*kernel);
    CHECK(kernel->massProps(*fresh.shapeOf(holes.back())).volume == Approx(expected));
    CHECK(kernel->topology(*fresh.shapeOf(holes.back())).faces ==
          kernel->topology(*report->shapeOf(holes.back())).faces);
}
