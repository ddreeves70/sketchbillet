// Kernel operations never write into the shapes they're given (sb/kernel_occt/
// OcctShape.h, occtFingerprint()). A design can then rebuild on one thread while
// the window's thread reads, meshes or exports the shapes of its last rebuild,
// which share faces and edges with the shapes the rebuild starts from
// (plugin::DocumentList::setBackground()).

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <functional>
#include <numbers>
#include <string>
#include <vector>

#include "sb/kernel/IKernel.h"
#include "sb/kernel/Projection.h"
#include "sb/kernel_occt/OcctKernel.h"
#include "sb/kernel_occt/OcctShape.h"

using namespace sb::kernel;

namespace {

// A 40 x 30 x 10 mm plate with a hole 8 mm across: made by an operation, as a
// rebuild's shapes are.
ShapeHandle plate(IKernel& k) {
    const auto box = k.makeBox({0, 0, 0}, 40, 30, 10);
    const auto pin = k.makeCylinder({20, 15, -1}, {0, 0, 1}, 4, 12);
    return k.boolean(BoolOp::Cut, box.shape, pin.shape).shape;
}

std::vector<int> faces(IKernel& k, const ShapeHandle& s,
                       const std::function<bool(const ElementInfo&)>& pick) {
    std::vector<int> out;
    const auto parts = k.elements(s);
    for (std::size_t i = 0; i < parts.faces.size(); ++i)
        if (pick(parts.faces[i])) out.push_back(static_cast<int>(i));
    return out;
}

// Runs `operation`, and checks each of `inputs` is just as it was.
void leavesAlone(const std::string& name, const std::vector<ShapeHandle>& inputs,
                 const std::function<void()>& operation) {
    INFO(name);
    std::vector<std::string> before;
    for (const auto& s : inputs) {
        before.push_back(occtFingerprint(s));
        REQUIRE_FALSE(before.back().empty());
    }
    operation();
    for (std::size_t i = 0; i < inputs.size(); ++i) {
        INFO("input " << i);
        CHECK(occtFingerprint(inputs[i]) == before[i]);
    }
}

}  // namespace

TEST_CASE("reading, meshing and exporting a shape doesn't change it", "[kernel][occt][threads]") {
    auto k = makeOcctKernel();
    const auto p = plate(*k);
    const auto folder = std::filesystem::temp_directory_path() / "sb-inputs-unchanged";
    std::filesystem::create_directories(folder);
    leavesAlone("tessellate", {p}, [&] { CHECK_FALSE(k->tessellate(p, MeshQuality{}).triangles.empty()); });
    leavesAlone("export STL", {p},
                [&] { CHECK(k->exportFile(p, ExportFormat::Stl, folder / "p.stl").empty()); });
    leavesAlone("export STEP", {p},
                [&] { CHECK(k->exportFile(p, ExportFormat::Step, folder / "p.step").empty()); });
    leavesAlone("mass, bounds, topology, elements, validate", {p}, [&] {
        CHECK(k->massProps(p).volume > 0);
        CHECK(k->bounds(p).max.x > 0);
        CHECK(k->topology(p).faces > 0);
        CHECK_FALSE(k->elements(p).faces.empty());
        CHECK(k->validate(p).empty());
    });
    leavesAlone("project (a drawing's view)", {p}, [&] {
        CHECK_FALSE(k->project({p}, ViewDirection{{0, 1, 0}, {0, 0, 1}}, {}).visible.empty());
    });
    const auto other = k->makeBox({50, 0, 0}, 10, 10, 10).shape;
    leavesAlone("distance", {p, other}, [&] {
        CHECK(k->distance({p, TopoKind::Face, 0}, {other, TopoKind::Face, 0}).distance >= 0);
    });
    std::filesystem::remove_all(folder);
}

TEST_CASE("combining, rounding and changing a shape doesn't change it", "[kernel][occt][threads]") {
    auto k = makeOcctKernel();
    const auto p = plate(*k);
    // Overlapping the plate, and just touching it (where OCCT may want to raise
    // tolerances so they meet).
    const auto overlap = k->makeBox({30, 10, 5}, 20, 10, 10).shape;
    const auto touching = k->makeBox({40.0000001, 0, 0}, 10, 30, 10).shape;
    for (const auto op : {BoolOp::Union, BoolOp::Cut, BoolOp::Intersect}) {
        leavesAlone("boolean", {p, overlap}, [&] { CHECK(k->boolean(op, p, overlap).ok()); });
    }
    leavesAlone("boolean, just touching", {p, touching},
                [&] { CHECK(k->boolean(BoolOp::Union, p, touching).ok()); });
    leavesAlone("unite", {p, overlap, touching}, [&] { CHECK(k->unite({p, overlap, touching}).ok()); });
    leavesAlone("fillet and chamfer", {p}, [&] {
        CHECK(k->fillet(p, {0}, 1).ok());
        CHECK(k->chamfer(p, {0}, 1).ok());
    });
    leavesAlone("move and mirror", {p}, [&] {
        CHECK(k->transform(p, Motion{{5, 0, 0}, {0, 0, 0}, {0, 0, 1}, std::numbers::pi / 2}).ok());
        CHECK(k->mirror(p, {-5, 0, 0}, {1, 0, 0}).ok());
    });
    const auto sides = faces(*k, p, [](const ElementInfo& e) {
        return e.geom == GeomKind::Plane && std::abs(e.direction.z) < 1e-9;
    });
    const auto top =
        faces(*k, p, [](const ElementInfo& e) { return e.geom == GeomKind::Plane && e.direction.z > 0.5; });
    REQUIRE(sides.size() == 4);
    REQUIRE(top.size() == 1);
    leavesAlone("draft", {p}, [&] { CHECK(k->draft(p, sides, {0, 0, 1}, {0, 0, 0}, 0.05).ok()); });
    leavesAlone("shell", {p}, [&] { CHECK(k->shell(p, top, 2).ok()); });

    const auto rod = k->boolean(BoolOp::Union, k->makeCylinder({0, 0, 0}, {0, 0, 1}, 3, 30).shape,
                                k->makeBox({-5, -5, 30}, 10, 10, 5).shape)
                         .shape;
    const auto round = faces(*k, rod, [](const ElementInfo& e) { return e.geom == GeomKind::Cylinder; });
    REQUIRE(round.size() == 1);
    ThreadSpec m6;
    m6.diameter = 6;
    m6.pitch = 1;
    m6.length = 20;
    leavesAlone("thread", {rod}, [&] { CHECK(k->thread(rod, round.front(), m6).ok()); });

    const auto base = k->makeBox({0, 0, 0}, 40, 20, 5);
    const auto upright = k->makeBox({0, 0, 0}, 5, 20, 40);
    const auto bracket = k->boolean(BoolOp::Union, base.shape, upright.shape).shape;
    const SweepPath line{Plane{{0, 10, 0}, {1, 0, 0}, {0, 0, 1}}, {Edge2{Line2{{5, 35}, {35, 5}}}}, false};
    leavesAlone("rib", {bracket}, [&] { CHECK(k->rib(bracket, line, 2, 2, RibGrow::Auto).ok()); });
}
