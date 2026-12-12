#pragma once

/// @file
/// Drawing a sheet: each view's lines placed on the paper, the scale picked when
/// the student hasn't set one, and views placed around the view they're made
/// from. The PDF and DXF writers, the app's drawing tab and `open --sheets` all
/// draw a sheet with this.

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "sb/core/Diagnostic.h"
#include "sb/core/Id.h"
#include "sb/kernel/IKernel.h"
#include "sb/model/Drawing.h"
#include "sb/model/PartsList.h"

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
    Size,     ///< A size's lines: its extension lines, its dimension line or leader: thin, 0.25 mm.
    /// A center mark or center line: thin, 0.25 mm, long dashes and short ones
    /// (ISO 128 type 04): 8 mm on, 1.5 mm off, 1.5 mm on, 1.5 mm off.
    Center,
    /// The thick ends of a section's cutting line, and the short lines its
    /// arrows are on: 0.7 mm (ISO 128 type 04's thick ends).
    Cut,
    Hatch,  ///< A section's hatching, on the faces the cut made: thin, 0.25 mm.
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
    /// How far it's turned about @ref at, counterclockwise (radians): 0 reads
    /// left to right; a size along a vertical line is turned a quarter turn, to
    /// read from the right.
    double angle = 0;
};

/// Says how wide a text is, in Helvetica, the font sheets are drawn in.
/// @param text What it says (UTF-8).
/// @param height How tall its capital letters are (mm).
/// @return Its width (mm).
double textWidth(const std::string& text, double height);

/// A filled arrowhead on a sheet: a thin triangle, 3 mm long and 1 mm wide.
struct SheetArrow {
    kernel::Point2 tip{};    ///< Its point (mm).
    kernel::Point2 left{};   ///< One corner of its back (mm).
    kernel::Point2 right{};  ///< The other corner of its back (mm).
};

/// What a size on a drawing measures.
enum class SizeKind {
    Length,    ///< A distance along a line, across or up the paper.
    Diameter,  ///< A circle's diameter, written "Ø6.00".
    Radius,    ///< An arc's radius, written "R2.00".
    Aligned,   ///< A distance along a slanted line, neither across nor up the paper.
    Angle,     ///< An angle between two lines, written "30°", with an arc between them.
};

/// One size (dimension) on a view, as it's drawn: added by itself from the
/// model's own numbers, or picked by the student (see drawSheet()).
struct DrawnSize {
    /// What it comes from, so it stays the same size when the model changes:
    /// "<step id>/<number>", like a Box's "<id>/size_x"; "<sketch id>/<dimension
    /// id>" for a sketch's dimension; "overall/x" (y or z) for an overall size;
    /// or "picked/<id>" for one the student picked (PickedSize::key()).
    std::string key;
    /// What the student calls it (see sizeName()), like "Box1.size_x" or "Size1".
    std::string name;
    FeatureId step{};  ///< The step or sketch it comes from; nil for an overall or picked size.
    SizeKind kind = SizeKind::Length;  ///< What it measures.
    /// What it measures on the model: a length, diameter or radius (mm), or an
    /// angle (radians).
    double value = 0;
    /// True for a picked size whose edges are gone from the model (a hole was
    /// deleted): it's drawn red, where they last were, and DrawnSheet::issues
    /// says so.
    bool gone = false;
    /// Its extension lines and dimension line (an arc, for an angle), or its
    /// leader (Pen::Size).
    std::vector<SheetLine> lines;
    std::vector<SheetArrow> arrows;  ///< Its arrowheads.
    SheetText text;                  ///< Its number, like "80.00", "Ø6.00" or "4× R2.00".
};

/// A balloon on an assembly's view: a circle with a part's item number in the
/// parts list, and a thin leader to one of its components, ending in a dot.
struct DrawnBalloon {
    int item = 0;           ///< The part's item number in the parts list.
    DocId part{};           ///< The part.
    std::string component;  ///< The component it points to, like "Wheel 1".
    kernel::Point2 at{};    ///< Its circle's middle on the sheet (mm).
    double radius = 5;      ///< Its circle's radius (mm).
    /// Where its leader ends, on one of the component's lines (mm), with a dot
    /// 1.5 mm across.
    kernel::Point2 on{};
    bool moved = false;            ///< True if the student dragged it (Sheet::balloonMoves).
    std::vector<SheetLine> lines;  ///< Its circle and its leader (Pen::Size).
    SheetText text;                ///< Its item number, in the middle of its circle.
};

/// An assembly sheet's parts list table, as it's drawn: above the title block
/// (or where the student dragged it), as wide as it, with a heading row at the bottom and the items going up
/// from it (ASME Y14.34). Its lines are in DrawnSheet::frame, its texts in DrawnSheet::texts.
struct DrawnPartsList {
    SheetBox box;                    ///< Where it is.
    bool moved = false;              ///< True if the student dragged it (Sheet::partsListAt).
    std::vector<PartsListRow> rows;  ///< Its rows, from model::partsList().
};

/// How tall a row of the parts list table is (mm).
inline constexpr double kPartsListRow = 7;

/// One view as it's drawn: where it is on the sheet, and its lines there.
struct DrawnView {
    DrawingViewId id{};               ///< The view.
    std::string name;                 ///< Its name, like "Front".
    ViewSide side = ViewSide::Front;  ///< Which side it looks at.
    DrawingScale scale{};             ///< The scale it's drawn at.
    kernel::Point2 at{};              ///< Where its middle is on the sheet (mm).
    kernel::Point2 size{};            ///< How wide and tall its lines are on the sheet (mm).
    /// Where the model's 0, 0, 0 is on the sheet (mm), as this view sees it: a
    /// point a mm along the view's right and b mm along its up is at origin +
    /// scale x (a, b). For drawView(), 0, 0.
    kernel::Point2 origin{};
    bool placedByItself = true;  ///< True if the student hasn't put it somewhere.
    /// Its lines on the sheet (mm from the sheet's bottom left corner), as
    /// IKernel::project() gave them, scaled and moved. ViewLine::shape is the
    /// body (or component) the line is on, as DrawnSheet::shapes names it.
    std::vector<kernel::ViewLine> visible;
    std::vector<kernel::ViewLine> hidden;  ///< Its hidden lines, if it shows them.
    /// Its sizes, on the sheet, outside its lines: added by itself (see drawSheet()).
    std::vector<DrawnSize> sizes;
    /// Its center marks: a cross on each circle seen end-on; and its center
    /// lines: one along each hole or cylinder seen side-on (Pen::Center).
    std::vector<SheetLine> centerLines;
    /// For a section view: the hatching on the faces the cut made, thin lines
    /// at 45 degrees, 2.5 mm apart (1.5 mm on a small view) (Pen::Hatch).
    std::vector<SheetLine> hatch;
    /// The cutting lines of the section views made from this one: each a
    /// center line across it (Pen::Center), a thick piece at each end, and a
    /// short thick line from each end to the arrow that shows which way the
    /// section looks (Pen::Cut). Their letters are in DrawnSheet::texts.
    std::vector<SheetLine> cutLines;
    std::vector<SheetArrow> cutArrows;  ///< The cutting lines' arrows: 4 mm long.
    /// An assembly's balloons, if they're on this view (see drawSheet()).
    std::vector<DrawnBalloon> balloons;
    /// Its threads, drawn the usual way (ISO 6410), as the body is drawn without
    /// them: a thin line along each outside thread's root where it's seen
    /// side-on, and a thin three-quarter circle at an outside thread's root or an
    /// inside thread's outside where it's seen end-on (Pen::Thin). Not on
    /// section views. Their labels, like "M6x1", are in DrawnSheet::texts.
    std::vector<SheetLine> threads;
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
    /// For an assembly's sheet with Sheet::partsList: the table. Views placed
    /// by themselves go above it.
    std::optional<DrawnPartsList> partsList;
    /// For a part, the step of each of DrawnSheet::shapes: the finished body a
    /// line is on, to pick its edges (by ViewLine::edge, an index into that
    /// body's RebuildReport names) for drawing.add_size. Empty for an assembly.
    std::vector<FeatureId> bodies;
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

/// Gives the design a sheet draws: for an assembly's sheet for one of its
/// parts (Sheet::part), that part, whose steps its sizes come from; otherwise
/// the design itself.
/// @param doc The design the sheet is in.
/// @param sheet One of its sheets.
/// @return The part, or doc (also if the part's gone).
const Document& sheetDesign(const Document& doc, const Sheet& sheet);

/// Says what the student calls a size: "<step>.<number>", like "Box1.size_x"
/// or "Hole1.diameter"; "<sketch>.<dimension>", like "Sketch1.Length1";
/// "overall.x" (y or z); or a picked size's own name, like "Size1".
/// @param doc The design.
/// @param key The size's key (DrawnSize::key).
/// @return Its name, or the key itself if its step is gone.
std::string sizeName(const Document& doc, const std::string& key);

/// Finds the size a student means by its name (see sizeName()).
/// @param doc The design.
/// @param name Like "Box1.size_x", "Sketch1.Length1", "overall.z" or "Size1".
/// @param why Set to what's wrong, in plain words, if there's no such size.
/// @return Its key, or none.
std::optional<std::string> sizeKey(const Document& doc, std::string_view name, std::string& why);

/// How far a view's first size is from its lines (mm on the paper).
inline constexpr double kSizeGap = 10;
/// How far apart a view's sizes on one side are (mm on the paper).
inline constexpr double kSizeStep = 7;
/// How tall a size's numbers are (mm).
inline constexpr double kSizeTextHeight = 3.5;

/// Draws a sheet: works out each view's lines, picks the scale if the sheet
/// has none (the largest of scales() at which the views placed by themselves
/// fit in DrawnSheet::area), and places the views the student hasn't moved:
/// each base view with the views made from it around it (where the projection
/// says), lined up and at least kViewGap apart (more where their sizes need
/// room), the groups side by side in the middle of the area. A projected view
/// the student moved stays lined up with its base view: only its other
/// direction moves.
///
/// A part's sheet gets its sizes by themselves, from the model's own numbers:
/// a Box's width, depth and height; a Cylinder's diameter and height; an
/// Extrude's distance; a Hole's diameter (and depth); a Fillet's radius; a
/// Shell's thickness; and the distances, lengths, radii and diameters in the
/// sketches the steps use. Each goes on one view where it's seen true size
/// (its line across or up the paper, or its circle seen end-on), the one with
/// the fewest sizes so far; a size seen true size on no view is left off. Then
/// an **overall size** (the part's whole width, depth or height) is added for
/// each direction no size measures yet. Sizes go outside the view, on the side
/// nearest what they measure, the smallest nearest, kSizeGap from the lines
/// then kSizeStep apart. Each circle seen end-on gets a center mark. An
/// assembly's sheet gets no sizes; nor does an Iso view.
///
/// The student's changes (Sheet::sizes) are kept: a size they removed isn't
/// drawn, and one they moved goes where they put it (the others are laid out
/// as if it weren't there). With Sheet::names, a size whose number is a
/// parameter shows its name: "width = 80.00". Each hole or cylinder seen
/// side-on gets a center line along it; without Sheet::centerMarks, there are
/// no center marks or center lines.
///
/// The sizes the student picked (Sheet::picked) are measured on the model and
/// laid out with the others, on their own views. One whose edges are gone is
/// drawn red where they last were (DrawnSize::gone).
///
/// An **assembly's** sheet draws every component where it's placed, or, on a
/// view with DrawingView::exploded, moved along that exploded view's steps. It
/// gets the parts list table above its title block (with Sheet::partsList),
/// and a balloon for each part (with Sheet::balloons) on one view: the first
/// exploded view, or else the first Iso view, or else the first view. Each
/// balloon's leader ends on a line of the first of the part's components that
/// view shows, and the balloons go round the view, outside its lines.
///
/// A **section view** (DrawingView::section) shows the part cut where its
/// SectionCut says, with the part between the cut and the viewer taken away,
/// and the faces the cut made hatched (DrawnView::hatch). It has no sizes of
/// its own yet. The view it's made from shows the cutting line, with an arrow
/// and the letter at each end. A projected view whose place around its base
/// view is taken (a section of the front seen from the top, beside a top
/// view) goes the next place out.
///
/// An assembly's sheet for one of its parts (Sheet::part) draws that part,
/// built as the assembly built it, just as the part's own sheet would: its
/// sizes, its name and material in the title block, no parts list or balloons.
/// It uses the assembly's projection. If the part's gone, the sheet has no
/// views and a warning, drawing.part_gone.
/// @code
/// const auto drawn = drawSheet(doc, report, kernel, doc.drawings().sheets.front());
/// for (const auto& v : drawn.views) std::printf("%s at %g, %g mm\n", v.name.c_str(), v.at.x, v.at.y);
/// @endcode
/// @param doc The design: a part (its finished bodies, not reference ones) or an
///        assembly (each component's bodies, where it's placed).
/// @param report Its last rebuild.
/// @param kernel The kernel, to place an assembly's parts and to work out the views.
/// @param sheet One of the design's sheets.
/// @return The sheet as it's drawn, with a note "Sizes are in mm." (in the
///         design's unit) at the bottom left if it has sizes. Its issues have drawing.too_big (a warning)
///         if the views don't fit even at the smallest scale,
///         drawing.view_failed if a view's lines couldn't be worked out,
///         drawing.size_gone (a warning) for a picked size whose edges are
///         gone, drawing.size_picked (a warning) for one that can't measure
///         what it was picked for on its view (it isn't drawn), and
///         drawing.section_missed (a warning) for a section whose cut misses
///         the part (it's drawn uncut).
DrawnSheet drawSheet(const Document& doc, const RebuildReport& report, kernel::IKernel& kernel,
                     const Sheet& sheet);

/// Draws one view by itself at 1:1, with no sheet and no sizes: a flat part's top view for a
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
