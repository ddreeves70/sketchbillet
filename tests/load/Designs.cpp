#include "Designs.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <string>

#include "sb/model/AssemblyCommands.h"
#include "sb/model/Commands.h"
#include "sb/model/Naming.h"

namespace sb::load {

using kernel::TopoKind;

std::vector<GeometryRef> elementsWhere(const model::RebuildReport& report, const FeatureId& step,
                                       TopoKind kind,
                                       const std::function<bool(const kernel::ElementInfo&)>& pick) {
    const auto* r = report.result(step);
    REQUIRE((r && r->names));
    const auto& list = r->names->elements.of(kind);
    std::vector<GeometryRef> found;
    for (std::size_t i = 0; i < list.size(); ++i)
        if (pick(list[i])) found.push_back(model::referTo(*r->names, kind, static_cast<int>(i)));
    return found;
}

GeometryRef elementWhere(const model::RebuildReport& report, const FeatureId& step, TopoKind kind,
                         const std::function<bool(const kernel::ElementInfo&)>& pick) {
    auto found = elementsWhere(report, step, kind, pick);
    REQUIRE(!found.empty());
    return found.front();
}

std::function<bool(const kernel::ElementInfo&)> at(kernel::Point3 p) {
    return [p](const kernel::ElementInfo& e) {
        return std::abs(e.center.x - p.x) < 1e-6 && std::abs(e.center.y - p.y) < 1e-6 &&
               std::abs(e.center.z - p.z) < 1e-6;
    };
}

double Pegboard::volume(int holes, double first, double last) const {
    auto hole = [&](double d) { return kPi * d * d / 4 * thickness; };
    return width * depth * thickness - (holes - 2) * hole(4) - hole(first) - hole(last);
}

Pegboard makePegboard(Model& m, int holes) {
    Pegboard p;
    p.depth = 10.0 * ((holes + 9) / 10);
    p.plate = m.add("feature.add_box",
                    {{"size", kernel::Vec3{p.width, p.depth, p.thickness}}, {"name", std::string("Plate")}});
    FeatureId body = p.plate;
    for (int i = 0; i < holes; ++i) {
        // The top's front and left edges are whole however many holes there are.
        const auto& report = m.rebuild();
        const auto front = elementWhere(report, body, TopoKind::Edge, at({p.width / 2, 0, p.thickness}));
        const auto left = elementWhere(report, body, TopoKind::Edge, at({0, p.depth / 2, p.thickness}));
        body = m.add("feature.add_hole",
                     {{"body", body},
                      {"edges", std::vector{front, left}},
                      {"distances", sketch::Point2{5.0 + 10 * (i / 10), 5.0 + 10 * (i % 10)}},
                      {"diameter", 4.0}});
        if (i == 0) p.firstHole = body;
    }
    p.lastHole = body;
    return p;
}

Robot makeRobot(Model& m, int count) {
    using namespace model;
    REQUIRE(m.doc->execute(std::make_unique<MakeAssemblyCommand>()).empty());
    // Ten parts, each used by count / 10 components.
    std::vector<std::vector<ComponentId>> byPart;
    for (int k = 0; k < 10; ++k) {
        auto part = std::make_unique<Document>(DocKind::Part, "Link" + std::to_string(k + 1));
        REQUIRE(part->execute(std::make_unique<AddFeatureCommand>(std::make_unique<BoxFeature>(
                                  "Box1", kernel::Vec3{}, kernel::Vec3{20, 20, 5.0 + k})))
                    .empty());
        auto insert = std::make_unique<InsertPartCommand>(std::move(part), count / 10);
        auto* raw = insert.get();
        REQUIRE(m.doc->execute(std::move(insert)).empty());
        byPart.push_back(raw->added());
    }
    Robot robot;
    for (int i = 0; i < count; ++i) {
        robot.components.push_back(
            byPart[static_cast<std::size_t>(i % 10)][static_cast<std::size_t>(i / 10)]);
        robot.heights.push_back(5.0 + i % 10);
    }
    // Each part's top and bottom faces, found once: joints don't change parts.
    const auto report = m.doc->regenerate(*m.kernel);
    auto side = [&](const ComponentId& c, bool top) {
        const auto* comp = m.doc->findComponent(c);
        const auto* part = m.doc->findPart(comp->part);
        const FeatureId box = part->featureAt(0).id();
        const auto& r = *report.part(comp->part);
        const double h = static_cast<const BoxFeature&>(part->featureAt(0)).size().z;
        const auto face = elementWhere(r, box, kernel::TopoKind::Face, [&](const kernel::ElementInfo& e) {
            return e.geom == kernel::GeomKind::Plane && std::abs(e.direction.z - (top ? 1 : -1)) < 1e-9 &&
                   std::abs(e.center.z - (top ? h : 0)) < 1e-9;
        });
        return JointOrigin{c, box, face, OriginAt::Middle};
    };
    for (int i = 1; i < count; ++i) {
        Joint j;
        j.kind = i % 2 ? JointKind::Rigid : JointKind::Revolute;
        j.value = j.kind == JointKind::Revolute ? 15 * kPi / 180 : 0;
        j.a = side(robot.components[static_cast<std::size_t>(i - 1)], true);
        j.b = side(robot.components[static_cast<std::size_t>(i)], false);
        auto add = std::make_unique<AddJointCommand>(j);
        auto* raw = add.get();
        const auto issues = m.doc->execute(std::move(add));
        if (!issues.empty()) FAIL(issues.front().message);
        robot.joints.push_back(raw->joint().id);
    }
    return robot;
}

}  // namespace sb::load
