// The big designs the load tests build (see docs/design/load-tests.md), made
// by commands like a student's, the same every run.

#pragma once

#include <vector>

#include "LoadRun.h"
#include "sb/kernel/Types.h"
#include "sb/model/Assembly.h"
#include "sb/model/Naming.h"

namespace sb::load {

using model::ComponentId;
using model::GeometryRef;

constexpr double kPi = 3.14159265358979323846;

// An element of a step's body: the first whose info `pick` likes.
GeometryRef elementWhere(const model::RebuildReport& report, const FeatureId& step, kernel::TopoKind kind,
                         const std::function<bool(const kernel::ElementInfo&)>& pick);
// Every element of a step's body that `pick` likes.
std::vector<GeometryRef> elementsWhere(const model::RebuildReport& report, const FeatureId& step,
                                       kernel::TopoKind kind,
                                       const std::function<bool(const kernel::ElementInfo&)>& pick);
// Picks an edge or face by its middle.
std::function<bool(const kernel::ElementInfo&)> at(kernel::Point3 p);

// The pegboard: a plate 100 mm wide and 5 mm thick, 10 mm deep for each row
// of 10 holes, with n holes 4 mm across in rows 10 mm apart, one Hole step each,
// each placed from the plate's front and left edges.
struct Pegboard {
    FeatureId plate, firstHole, lastHole;
    double width = 100, depth = 0, thickness = 5;
    // Its volume (mm^3) with holes of these diameters (mm).
    double volume(int holes, double first = 4, double last = 4) const;
};
Pegboard makePegboard(Model& m, int holes);

// The robot: an assembly of a tower of n components, made from 10 parts, boxes
// 20 x 20 mm and 5 to 14 mm tall, each joined on top of the one before:
// rigid, then turning 15 degrees, by turns.
struct Robot {
    std::vector<ComponentId> components;
    std::vector<JointId> joints;
    std::vector<double> heights;  // each component's height (mm)
};
Robot makeRobot(Model& m, int count);

}  // namespace sb::load
