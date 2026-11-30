#pragma once

/// @file
/// A view of a shape for a drawing: its edges seen straight on from one side,
/// flattened onto the paper, sorted into visible and hidden (IKernel::project()).

#include <variant>
#include <vector>

#include "sb/kernel/Types.h"

namespace sb::kernel {

/// Which way a view looks at the model, like a camera that only turns.
///
/// On the paper, y goes along @ref up and x to the right of it: x = up × (the
/// direction back toward the viewer). The front view looks along +y with z up, so
/// its x is the model's x; the top view looks down -z with y up.
struct ViewDirection {
    Vec3 look{0, 1, 0};  ///< The direction the viewer looks in, into the model. Any length but 0.
    /// Which way is up on the paper. Any length; only its part square to @ref look
    /// counts, so it mustn't point along @ref look.
    Vec3 up{0, 0, 1};
};

/// How to work out a view.
struct ProjectOptions {
    bool hidden = true;  ///< Also give the hidden lines (behind something), drawn dashed.
    /// Also give smooth edges: where two faces meet without a corner, like the
    /// edges of a rounded fillet seen face-on. Drawings usually leave them out.
    bool smooth = false;
    /// For a curve that isn't a line or a circle on the paper (a circle seen at an
    /// angle, a spline): how far its short straight lines may stray from it (mm).
    /// More than 0.
    double tolerance = 0.01;
};

/// Short straight lines through points, for a curve that isn't a line or a
/// circle on the paper.
struct Polyline2 {
    std::vector<Point2> points{};  ///< At least two points (mm, on the paper).
};

/// One line in a view, on the paper (mm at 1:1): a line, an arc (counterclockwise
/// from its start angle to its end angle), a whole circle, or a polyline.
using Curve2 = std::variant<Line2, Arc2, Circle2, Polyline2>;

/// What made a line in a view.
enum class LineKind {
    Sharp,    ///< An edge of the model where two faces meet at a corner.
    Outline,  ///< The edge of a round face seen side-on, like a cylinder's sides: not an edge of the model.
    Smooth,   ///< An edge where two faces meet smoothly (only with ProjectOptions::smooth).
};

/// One line in a view, and what it came from.
struct ViewLine {
    Curve2 curve{};                   ///< Where it is on the paper.
    LineKind kind = LineKind::Sharp;  ///< What made it.
    /// The model edge it lies along, by its number in IKernel::elements(), so a size can
    /// find it; -1 for an outline. One edge may give several lines (parts of it hidden).
    int edge = -1;
    /// Which of the shapes it's on, when several are seen together: 0 for the
    /// first. An outline is on the shape whose face it outlines.
    int shape = 0;
};

/// One view's lines, from IKernel::project(): on the paper at 1:1 (mm), x to the
/// right and y up, with the model's 0, 0, 0 at 0, 0.
///
/// Lines and circles stay lines and circles, so a laser cutter's file gets real
/// circles. A hidden line that lies along a visible one is left out, as on a
/// drawing; so is a second line along the same place.
struct ProjectedView {
    std::vector<ViewLine> visible;  ///< Lines seen: drawn thick.
    std::vector<ViewLine> hidden;   ///< Lines behind something: drawn thin and dashed.
    Diagnostics issues;             ///< Why it couldn't be worked out.

    /// Checks whether the view was worked out.
    /// @return True if there are no errors in @ref issues.
    bool ok() const {
        for (const auto& d : issues)
            if (d.severity == Severity::Error) return false;
        return true;
    }
};

}  // namespace sb::kernel
