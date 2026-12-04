#pragma once

// A part's sizes on its drawing sheets: the model's own numbers found on its
// finished bodies, each put on one view, and laid out round it. Private to
// sb_model; drawSheet() (DrawingLayout.cpp) uses it.

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "sb/core/Diagnostic.h"
#include "sb/core/Id.h"
#include "sb/core/Units.h"
#include "sb/kernel/Projection.h"
#include "sb/model/DrawingLayout.h"
#include "sb/model/Feature.h"

namespace sb::model {
class Document;
class RebuildReport;
}  // namespace sb::model

namespace sb::model::sizes {

// A circle in the model: an edge of a face that's round, where a size's
// extension line can start.
struct Circle3 {
    kernel::Point3 center{};
    kernel::Vec3 axis{};
    double radius = 0;
};

// The points on one end of a length: where its extension line can start.
struct End {
    std::vector<kernel::Point3> points;
    std::vector<Circle3> circles;
};

// One of the model's sizes, in 3D, before it's put on a view.
struct ModelSize {
    std::string key;  // see DrawnSize::key
    FeatureId step{};
    SizeKind kind = SizeKind::Length;
    double value = 0;  // a Length (mm), or a Diameter's or Radius's radius (mm)
    // A Length: the way it measures (a unit vector), and its two ends.
    kernel::Vec3 dir{};
    End from, to;
    // A Diameter or Radius on a body: the body (in the sheet's shapes), and the
    // edges round its faces, to find its circles among a view's lines.
    int shape = -1;
    std::vector<int> edges;
    // A Diameter or Radius in a sketch (shape -1): its circle, and for an arc, a
    // point in its middle.
    Circle3 circle;
    std::optional<kernel::Point3> arcMiddle;
    // A sketch's size goes only on a view that looks along its plane's normal.
    std::optional<kernel::Vec3> lookAlong;
    bool counted = false;  // shows "2× " when two or more of its circles are seen
    std::string suffix;    // after the number, like " through"
    // The parameter its number is, if its formula is just a parameter's name
    // (and it's shown as it is: not a radius shown as a diameter).
    std::string parameter;
};

// The numbers each kind of step shows as sizes, by key (Feature::numbers()).
const std::vector<std::string>& numbersShown(FeatureType type);

// The model's sizes, in the order the steps were made: each step's sketches'
// dimensions, then the step's own numbers. `bodies` are the sheet's shapes'
// bodies, in order (ViewLine::shape counts them).
std::vector<ModelSize> modelSizes(const Document& doc, const RebuildReport& report,
                                  const std::vector<FeatureId>& bodies);

// A hole's or cylinder's axis, for its center line: from one end to the other.
struct Axis3 {
    kernel::Point3 from{}, to{};
};

// The axes of the bodies' holes and cylinders: each round face that goes all
// the way round (not a fillet's), or round faces that do together.
std::vector<Axis3> axesOf(const RebuildReport& report, const std::vector<FeatureId>& bodies);

// A view, for its sizes: which way it looks, and its lines at 1:1.
struct SizedView {
    kernel::ViewDirection direction{};
    const kernel::ProjectedView* lines = nullptr;
    const std::vector<Axis3>* axes = nullptr;  // for center lines along those seen side-on
    kernel::Point2 lo{}, hi{};                 // the box round its lines (mm, 1:1)
    bool usable = false;                       // can have sizes: not an Iso view, and has lines
    // Another view of its group is on that side of it: left, right, below, above.
    std::array<bool, 4> neighbor{};
};

// A size put on a view, at 1:1 on the paper (not yet scaled or laid out).
struct Assigned {
    std::string key;
    FeatureId step{};
    SizeKind kind = SizeKind::Length;
    double value = 0;  // as DrawnSize::value
    std::string text;
    // A Length: along the paper's x (across) or its y; where its ends are along
    // that (a < b); and where each end's points are, the other way.
    bool across = true;
    double a = 0, b = 0;
    std::vector<double> nearA, nearB;
    // A Diameter or Radius: the circle its leader points at, and for an arc,
    // the angle of the point it points at.
    kernel::Point2 center{};
    double radius = 0;
    std::optional<double> at;
    // An Aligned: its ends. An Angle: the far ends of its two lines, with its
    // corner (where they meet) at `center`.
    kernel::Point2 from{}, to{};
    bool gone = false;      // as DrawnSize::gone
    std::string parameter;  // as ModelSize::parameter
    // Where the student moved it (see SizeChange), and the name it's called by.
    std::optional<double> out;
    std::optional<kernel::Point2> bend;
    std::string name;
};

// Puts each size on one view (see drawSheet()), then adds overall sizes.
// Gives each view's sizes, in the views' order.
std::vector<std::vector<Assigned>> assign(const std::vector<ModelSize>& model,
                                          const std::vector<SizedView>& views, LengthUnit unit);

// A size the student picked, measured on its view at 1:1: the size, or why it
// can't be drawn there. `bodies` are the sheet's shapes' bodies, in order; a
// size whose edges are gone is measured where they last were, with `gone` set
// and an issue that says so.
struct Picked {
    std::optional<Assigned> size;
    std::optional<Diagnostic> issue;
};
Picked measurePicked(const Document& doc, const RebuildReport& report, const std::vector<FeatureId>& bodies,
                     const PickedSize& picked, const SizedView& view, const std::string& sheetName,
                     const std::string& viewName, LengthUnit unit);

// A view's sizes laid out round it at a scale, on the paper, with its middle
// at 0, 0; and how far they reach past its lines on each side (left, right,
// below, above; mm on the paper, 0 where there are none).
struct Layout {
    std::vector<DrawnSize> sizes;
    std::vector<SheetLine> centerLines;
    std::array<double, 4> margin{};
};

// `marks` adds center marks on the circles seen end-on, and center lines
// along the view's axes seen side-on.
Layout layout(const std::vector<Assigned>& mine, const SizedView& view, double scale, bool marks = true);

}  // namespace sb::model::sizes
