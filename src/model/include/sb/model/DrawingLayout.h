#pragma once

/// @file
/// Drawing a sheet: each view's lines placed on the paper, the scale picked when
/// the student hasn't set one, and views placed around the view they're made
/// from. The PDF and DXF writers, the app's drawing tab and `open --sheets` all
/// draw a sheet with this.

#include <string>
#include <vector>

#include "sb/core/Diagnostic.h"
#include "sb/core/Id.h"
#include "sb/kernel/IKernel.h"
#include "sb/model/Drawing.h"

namespace sb::model {

class Document;
class RebuildReport;

/// A box on a sheet: its bottom left and top right corners (mm from the
/// sheet's bottom left corner).
struct SheetBox {
    kernel::Point2 min{};  ///< Bottom left (mm).
    kernel::Point2 max{};  ///< Top right (mm).

    /// Gives how wide and tall it is.
    /// @return {width, height} (mm).
    kernel::Point2 size() const { return {max.x - min.x, max.y - min.y}; }
};

/// The space a sheet's frame takes: a border this far in from each edge (mm).
inline constexpr double kSheetMargin = 10;
/// How wide the title block in the bottom right corner is (mm).
inline constexpr double kTitleBlockWidth = 140;
/// How tall the title block is (mm).
inline constexpr double kTitleBlockHeight = 32;
/// How far apart views placed by themselves are, and from the border (mm on
/// the paper): room for sizes between them.
inline constexpr double kViewGap = 20;

/// One view as it's drawn: where it is on the sheet, and its lines there.
struct DrawnView {
    DrawingViewId id{};               ///< The view.
    std::string name;                 ///< Its name, like "Front".
    ViewSide side = ViewSide::Front;  ///< Which side it looks at.
    DrawingScale scale{};             ///< The scale it's drawn at.
    kernel::Point2 at{};              ///< Where its middle is on the sheet (mm).
    kernel::Point2 size{};            ///< How wide and tall its lines are on the sheet (mm).
    bool placedByItself = true;       ///< True if the student hasn't put it somewhere.
    /// Its lines on the sheet (mm from the sheet's bottom left corner), as
    /// IKernel::project() gave them, scaled and moved. ViewLine::shape is the
    /// body (or component) the line is on, as DrawnSheet::shapes names it.
    std::vector<kernel::ViewLine> visible;
    std::vector<kernel::ViewLine> hidden;  ///< Its hidden lines, if it shows them.
};

/// A sheet as it's drawn.
struct DrawnSheet {
    SheetId id{};              ///< The sheet.
    std::string name;          ///< Its name.
    kernel::Point2 size{};     ///< Its width and height as it's turned (mm).
    DrawingScale scale{};      ///< The scale its views are drawn at, unless they have their own.
    bool scalePicked = false;  ///< True if the scale was picked by itself.
    SheetBox border;           ///< The frame around the drawing.
    SheetBox titleBlock;       ///< The title block, in the bottom right corner.
    SheetBox area;  ///< Where views placed by themselves go: inside the border, above the title block.
    Projection projection = Projection::ThirdAngle;  ///< The design's projection, for the title block.
    TitleBlock title;                                ///< The title block as it's shown (see titleShown()).
    /// What ViewLine::shape counts: for a part, its finished bodies' names, in
    /// order; for an assembly, each body of each component, as "Component 1".
    std::vector<std::string> shapes;
    std::vector<DrawnView> views;  ///< Its views, in the sheet's order.
    Diagnostics issues;            ///< Views that couldn't be drawn, or that don't fit.
};

/// Draws a sheet: works out each view's lines, picks the scale if the sheet
/// has none (the largest of scales() at which the views placed by themselves
/// fit in DrawnSheet::area), and places the views the student hasn't moved:
/// each base view with the views made from it around it (where the projection
/// says), lined up and kViewGap apart, the groups side by side in the middle of
/// the area. A projected view the student moved stays lined up with its base
/// view: only its other direction moves.
/// @code
/// const auto drawn = drawSheet(doc, report, kernel, doc.drawings().sheets.front());
/// for (const auto& v : drawn.views) std::printf("%s at %g, %g mm\n", v.name.c_str(), v.at.x, v.at.y);
/// @endcode
/// @param doc The design: a part (its finished bodies, not reference ones) or an
///        assembly (each component's bodies, where it's placed).
/// @param report Its last rebuild.
/// @param kernel The kernel, to place an assembly's parts and to work out the views.
/// @param sheet One of the design's sheets.
/// @return The sheet as it's drawn. Its issues have drawing.too_big (a warning)
///         if the views don't fit even at the smallest scale, and
///         drawing.view_failed if a view's lines couldn't be worked out.
DrawnSheet drawSheet(const Document& doc, const RebuildReport& report, kernel::IKernel& kernel,
                     const Sheet& sheet);

}  // namespace sb::model
