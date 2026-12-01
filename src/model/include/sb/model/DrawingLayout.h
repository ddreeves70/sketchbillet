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

/// How a line on a sheet is drawn (ISO 128, ASME Y14.2).
enum class Pen {
    Visible,  ///< A visible edge: thick, 0.5 mm.
    Hidden,   ///< A hidden edge: thin, 0.25 mm, dashed 3 mm on, 1.5 mm off.
    Thin,     ///< The title block's lines, and the projection symbol: 0.25 mm.
    Border,   ///< The frame around the drawing: 0.7 mm.
};

/// Gives how wide a pen draws.
/// @param pen The pen.
/// @return Its width (mm).
double penWidth(Pen pen);

/// A line of the sheet's own: its border, the title block, the projection symbol.
struct SheetLine {
    kernel::Curve2 curve{};  ///< Where it is on the sheet (mm from its bottom left corner).
    Pen pen = Pen::Thin;     ///< How it's drawn.
};

/// Which way a text lines up with its point.
enum class TextAlign {
    Left,    ///< Starts at the point.
    Center,  ///< Its middle is at the point.
    Right,   ///< Ends at the point.
};

/// A text on a sheet, in Helvetica: the title block's lines, the views' names.
struct SheetText {
    kernel::Point2 at{};                ///< The bottom of its letters, where it lines up (mm).
    double height = 3.5;                ///< How tall its capital letters are (mm).
    std::string text;                   ///< What it says (UTF-8).
    TextAlign align = TextAlign::Left;  ///< Which way it lines up with @ref at.
};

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
    int number = 1;                ///< Which sheet it is: 1 for the first.
    int count = 1;                 ///< How many sheets the design has.
    /// The sheet's own lines: the border, the title block's boxes, and the
    /// projection symbol (a cone's side and end, as ISO 5456-2 draws it).
    std::vector<SheetLine> frame;
    /// The sheet's texts: the title block's lines, and each view's name under
    /// it (with its scale, if it's not the sheet's).
    std::vector<SheetText> texts;
    Diagnostics issues;  ///< Views that couldn't be drawn, or that don't fit.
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

/// Draws one view by itself at 1:1, with no sheet: a flat part's top view for a
/// laser cutter, a vinyl cutter or a CNC router. Its lines are where the model's
/// are, the model's 0, 0, 0 at 0, 0.
/// @param doc The design.
/// @param report Its last rebuild.
/// @param kernel The kernel.
/// @param side Which side it looks at.
/// @param hidden True to give hidden lines too (a cutter would cut them).
/// @return The view, at 1:1; DrawnView::at is the middle of its lines. Its lines
///         are empty if there's nothing built.
DrawnView drawView(const Document& doc, const RebuildReport& report, kernel::IKernel& kernel, ViewSide side,
                   bool hidden);

}  // namespace sb::model
