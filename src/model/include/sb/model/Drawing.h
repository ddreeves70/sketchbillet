#pragma once

/// @file
/// A design's drawings: sheets of paper with views of the model on them, saved in
/// the design's own file. See docs/design/drawings.md.

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "sb/core/Diagnostic.h"
#include "sb/core/Id.h"
#include "sb/kernel/Projection.h"
#include "sb/model/Naming.h"

namespace sb::model {

class Document;

/// Where the views go around the front view: the two ways drawings are laid out.
enum class Projection {
    /// The top view above the front view, the right side to its right (ASME, used
    /// in the US, Canada, Japan and Australia).
    ThirdAngle,
    /// The top view below the front view, the left side to its right (ISO 128,
    /// used in most other countries).
    FirstAngle,
};

/// A sheet's paper size. Sheets are landscape unless they say portrait.
enum class PaperSize {
    Letter,   ///< US Letter, 279.4 by 215.9 mm (11 by 8.5 inches).
    A4,       ///< A4, 297 by 210 mm.
    Tabloid,  ///< US Tabloid (ANSI B), 431.8 by 279.4 mm (17 by 11 inches).
    A3,       ///< A3, 420 by 297 mm.
};

/// Which side of the model a view looks at, as the app's standard views do.
enum class ViewSide {
    Front,   ///< From -y, looking toward +y, z up.
    Back,    ///< From +y, z up.
    Left,    ///< From -x, z up.
    Right,   ///< From +x, z up.
    Top,     ///< From +z, looking down, y up.
    Bottom,  ///< From -z, looking up, -y up.
    Iso,     ///< From the front, right and above at once (+x, -y, +z), z up.
};

/// A drawing's scale: how big the views are against the real part. Sizes written
/// on the drawing are always the real ones.
struct DrawingScale {
    int paper = 1;  ///< The paper side: 1 in 1:2. 1 or more.
    int model = 1;  ///< The model side: 2 in 1:2 (half size). 1 or more.

    /// How many mm on the paper one mm of the model is.
    /// @return paper / model: 0.5 for 1:2.
    double factor() const { return static_cast<double>(paper) / model; }

    /// Compares two scales as written (1:2 isn't 2:4).
    /// @param other The other scale.
    /// @return True if both sides are the same.
    bool operator==(const DrawingScale& other) const = default;
};

/// Where a section view cuts the part: a flat cut, square to the way the view
/// looks. The part between the cut and the viewer is taken away, so the view
/// shows the inside, with the faces the cut made hatched.
struct SectionCut {
    /// Where the cut is, on the axis the view looks along (mm from the model's
    /// 0, 0, 0): the height (z) for a view of the top or bottom, y for the front
    /// or back, x for the left or right. None: through the middle of the part.
    std::optional<double> at;
    /// Its letter, like "A": the cutting line on the view it's made from says
    /// A at each end, and the view is "Section A-A". No two sections on a sheet
    /// share one.
    std::string label = "A";

    /// Compares two cuts.
    /// @param other The other.
    /// @return True if both fields are the same.
    bool operator==(const SectionCut& other) const = default;
};

/// One view on a sheet: the model seen straight on from one side.
struct DrawingView {
    DrawingViewId id{};               ///< Stays the same for as long as it's there.
    std::string name;                 ///< Its name on the sheet, like "Front". No two on a sheet share one.
    ViewSide side = ViewSide::Front;  ///< Which side it looks at.
    /// For a projected view, the view it's made from: it stays lined up with it
    /// (straight above or below it, or beside it), and moves when it moves. Nil
    /// for a base view.
    DrawingViewId from{};
    /// Its own scale; none for its sheet's. A projected view always has its base
    /// view's.
    std::optional<DrawingScale> scale;
    /// Where its middle is on the sheet (mm from the sheet's bottom left corner);
    /// none to be placed by itself, around the base view it's made from. A
    /// projected view stays lined up with its base view whatever this says.
    std::optional<kernel::Point2> at;
    bool hidden = true;   ///< Shows hidden lines (behind something), dashed.
    bool smooth = false;  ///< Shows smooth edges, where faces meet without a corner.
    /// For a section view: where it cuts the part. Only a projected view (one
    /// made from another) can be a section; the view it's made from shows the
    /// cutting line.
    std::optional<SectionCut> section;
    /// For an assembly's view: an exploded view it shows, its components moved
    /// along all its steps (see explodePath()). None: where they're placed.
    std::optional<ExplodedViewId> exploded;

    /// Compares two views, for tests and undo.
    /// @param other The other view.
    /// @return True if every field is the same.
    bool operator==(const DrawingView& other) const;
};

/// A size on a sheet the student moved or removed. Sizes are added by
/// themselves each time a sheet is drawn (see drawSheet()); this keeps the
/// student's changes to one, by its key, for as long as it's there.
struct SizeChange {
    /// Which size: its DrawnSize::key, like "<step id>/size_x".
    std::string key;
    bool removed = false;  ///< Taken off the sheet.
    /// For a length: where its dimension line is, in mm on the paper past its
    /// view's lines: plus above (or right of) them, minus below (or left of)
    /// them. None to be laid out by itself.
    std::optional<double> out;
    /// For a diameter or radius: where its leader bends; for a slanted length or
    /// an angle: where its number is. In mm on the paper from its view's middle.
    /// None to be laid out by itself.
    std::optional<kernel::Point2> bend;

    /// Compares two changes, for tests and undo.
    /// @param other The other change.
    /// @return True if every field is the same.
    bool operator==(const SizeChange& other) const;
};

/// A balloon on an assembly's sheet the student dragged somewhere. The others
/// are placed by themselves each time the sheet is drawn (see drawSheet()).
struct BalloonMove {
    DocId part{};  ///< Its part (Document::findPart()).
    /// Where its circle's middle is, in mm on the paper from the middle of the
    /// view it's on, so it moves with the view.
    kernel::Point2 at{};

    /// Compares two moves, for tests and undo.
    /// @param other The other move.
    /// @return True if both fields are the same.
    bool operator==(const BalloonMove& other) const;
};

/// What a size the student picked measures.
enum class PickedKind {
    Horizontal,  ///< A length across the paper: between two edges, or along one.
    Vertical,    ///< A length up the paper: between two edges, or along one.
    /// A length along a slanted line: one straight edge's, or the shortest way
    /// between two edges (the centers of round ones).
    Aligned,
    Diameter,  ///< A round edge's diameter, seen as a circle.
    Radius,    ///< A round edge's radius, seen as a circle or an arc.
    Angle,     ///< The angle between two straight edges.
};

/// One edge a picked size measures, kept by name so it follows the model.
struct SizePick {
    /// The step whose body it was picked on. When later steps change that body,
    /// the edge is found again on the finished body they make; if the step is
    /// deleted, on a body that has an edge with exactly its name.
    FeatureId body{};
    GeometryRef ref{};  ///< The edge, by name.

    /// Compares two picks.
    /// @param other The other pick.
    /// @return True if the body and the edge are the same.
    bool operator==(const SizePick& other) const = default;
};

/// A size the student added by picking edges on a view, for what the steps'
/// own numbers don't say, like how far apart two holes made by two steps are.
/// It measures the model each time the sheet is drawn, so it shows the new
/// number when the part changes; if what it measures is gone, it's drawn red.
struct PickedSize {
    DrawingSizeId id{};  ///< Stays the same for as long as it's there.
    /// What the student calls it, like "Size1". No two sizes in the design share one.
    std::string name;
    DrawingViewId view{};                      ///< The view it's on.
    PickedKind kind = PickedKind::Horizontal;  ///< What it measures.
    /// The edges: one or two for a length, one for a diameter or radius, two
    /// for an angle.
    std::vector<SizePick> picks;

    /// Gives its key, as DrawnSize::key and SizeChange::key call it.
    /// @return "picked/<id>".
    std::string key() const { return "picked/" + id.toString(); }

    /// Compares two picked sizes.
    /// @param other The other.
    /// @return True if every field is the same.
    bool operator==(const PickedSize& other) const = default;
};

/// The box in a sheet's corner that says what the drawing is. A line left empty
/// is filled in from the design when it's drawn (the title is the design's
/// name, the material its body's); one with words in it shows them.
struct TitleBlock {
    std::string title;      ///< What the part is called. Empty: the design's name.
    std::string material;   ///< What it's made of. Empty: its body's material.
    std::string drawnBy;    ///< Who drew it: the student.
    std::string className;  ///< The class, like "Engineering 1, period 3".
    std::string teacher;    ///< The teacher.
    std::string date;       ///< When it was drawn, like 2026-11-30.

    /// Compares two title blocks.
    /// @param other The other title block.
    /// @return True if every line is the same.
    bool operator==(const TitleBlock& other) const = default;
};

/// One sheet of paper with views of the model on it.
struct Sheet {
    SheetId id{};                         ///< Stays the same for as long as it's there.
    std::string name;                     ///< Its name on its page tab, like "Sheet 1". No two share one.
    PaperSize paper = PaperSize::Letter;  ///< Its paper size.
    bool portrait = false;                ///< True for taller than wide.
    /// For an assembly's sheet: the part it draws by itself, as the part's own
    /// sheet would, with its sizes (Document::findPart()). None: the assembly.
    std::optional<DocId> part;
    /// The views' scale; none to pick the largest standard one (scales()) at which
    /// the views fit, each time it's drawn, until the student sets one.
    std::optional<DrawingScale> scale;
    TitleBlock title;                ///< The title block.
    std::vector<DrawingView> views;  ///< Its views; a projected view after the view it's made from.
    /// The sizes the student moved or removed, in the order they first did.
    std::vector<SizeChange> sizes;
    /// Shows a parameter's name on a size that comes from it, like "width = 80.00".
    bool names = false;
    /// Shows a center mark on each circle seen end-on, and a center line along
    /// each hole or cylinder seen side-on.
    bool centerMarks = true;
    /// The sizes the student picked, in the order they were added.
    std::vector<PickedSize> picked;
    /// For an assembly's sheet: shows the parts list table above the title block.
    bool partsList = true;
    /// For an assembly's sheet: shows a balloon for each part, with its item
    /// number in the parts list, on one view (see drawSheet()).
    bool balloons = true;
    /// For an assembly's sheet: the balloons the student dragged, one per part
    /// at most, in the order they first did.
    std::vector<BalloonMove> balloonMoves;
    /// For an assembly's sheet: where the student dragged the parts list
    /// table, its bottom left corner in mm from the paper's. None: on the title
    /// block, where the views leave room for it.
    std::optional<kernel::Point2> partsListAt;

    /// Finds the change to a size.
    /// @param key The size's key (DrawnSize::key).
    /// @return Its change, or nullptr if it's as it was added.
    const SizeChange* findSize(std::string_view key) const;

    /// Finds a size the student picked.
    /// @param key Its key (PickedSize::key()).
    /// @return It, or nullptr.
    const PickedSize* findPicked(std::string_view key) const;

    /// Finds a view by id.
    /// @param view The view.
    /// @return It, or nullptr.
    const DrawingView* findView(const DrawingViewId& view) const;

    /// Finds a view by name (exact).
    /// @param viewName For example "Front".
    /// @return It, or nullptr.
    const DrawingView* findView(std::string_view viewName) const;

    /// Compares two sheets, for tests and undo.
    /// @param other The other sheet.
    /// @return True if every field is the same.
    bool operator==(const Sheet& other) const;
};

/// Whether an assembly's sections cut one of its parts, set by the student.
/// Without one, a long round part (a pin, an axle, a round screw: round about
/// one axis, and at least as long along it as it's wide) isn't cut along that
/// axis, as drawings usually show them, and every other part is.
struct PartCut {
    DocId part{};     ///< The part (Document::findPart()).
    bool cut = true;  ///< True to always cut it, false never to.

    /// Compares two settings.
    /// @param other The other.
    /// @return True if both fields are the same.
    bool operator==(const PartCut& other) const = default;
};

/// A design's drawings: its sheets, and the projection they all use.
struct Drawings {
    /// Third-angle or first-angle, chosen with the first sheet (from the
    /// computer's country, unless the student says) and saved, so a drawing
    /// comes out the same on any computer. None while there are no sheets.
    std::optional<Projection> projection;
    std::vector<Sheet> sheets;  ///< The sheets, in page-tab order.
    /// For an assembly: the parts its sections always cut, or never do, where
    /// the student said so (see PartCut). The others go by their shape.
    std::vector<PartCut> partCuts;

    /// Finds what the student said about cutting a part.
    /// @param part The part.
    /// @return Their setting, or nullptr if they haven't said.
    const PartCut* findPartCut(const DocId& part) const;

    /// Finds a sheet by id.
    /// @param id The sheet.
    /// @return It, or nullptr.
    const Sheet* findSheet(const SheetId& id) const;

    /// Finds a sheet by name (exact).
    /// @param name For example "Sheet 1".
    /// @return It, or nullptr.
    const Sheet* findSheet(std::string_view name) const;

    /// Checks whether there are no sheets.
    /// @return True if there are none: the design is saved as it was before drawings.
    bool empty() const { return sheets.empty(); }

    /// Compares two designs' drawings, for tests and undo.
    /// @param other The other drawings.
    /// @return True if the projection, every sheet and every part's cut are the same.
    bool operator==(const Drawings& other) const;
};

// ---- Words and numbers ----------------------------------------------------------

/// Gives a paper size's width and height, landscape.
/// @param paper The size.
/// @return {width, height} (mm), the width the longer.
kernel::Point2 paperSize(PaperSize paper);

/// Gives a sheet's width and height as it's turned.
/// @param sheet The sheet.
/// @return {width, height} (mm).
kernel::Point2 sheetSize(const Sheet& sheet);

/// Gives a paper size's name, as commands and files spell it.
/// @param paper The size.
/// @return "letter", "a4", "tabloid" or "a3".
const char* paperName(PaperSize paper);

/// Reads a paper size's name.
/// @param name "letter", "a4", "tabloid" or "a3" (upper or lower case).
/// @return The size, or none.
std::optional<PaperSize> parsePaper(std::string_view name);

/// Gives a projection's name, as commands and files spell it.
/// @param projection The projection.
/// @return "third" or "first".
const char* projectionName(Projection projection);

/// Reads a projection's name.
/// @param name "third" or "first" (or "third-angle", "first-angle").
/// @return The projection, or none.
std::optional<Projection> parseProjection(std::string_view name);

/// Gives a side's name, as commands and files spell it.
/// @param side The side.
/// @return "front", "back", "left", "right", "top", "bottom" or "iso".
const char* sideName(ViewSide side);

/// Gives a side's name for a view on a sheet.
/// @param side The side.
/// @return "Front", "Back", "Left", "Right", "Top", "Bottom" or "Iso".
const char* sideTitle(ViewSide side);

/// Reads a side's name.
/// @param name For example "front" or "Top".
/// @return The side, or none.
std::optional<ViewSide> parseSide(std::string_view name);

/// Gives a picked size's kind's name, as commands and files spell it.
/// @param kind The kind.
/// @return "horizontal", "vertical", "aligned", "diameter", "radius" or "angle".
const char* pickedKindName(PickedKind kind);

/// Reads a picked size's kind's name.
/// @param name For example "horizontal" or "Diameter".
/// @return The kind, or none.
std::optional<PickedKind> parsePickedKind(std::string_view name);

/// Gives the direction a view of one side looks in, for IKernel::project().
/// @param side The side.
/// @return Which way it looks, and which way is up on the paper.
kernel::ViewDirection viewDirection(ViewSide side);

/// Writes a scale as people do.
/// @param scale The scale.
/// @return For example "1:2" or "2:1".
std::string scaleText(const DrawingScale& scale);

/// Reads a scale.
/// @param text For example "1:2", "2:1" or "1".
/// @return The scale, or none if it isn't two whole numbers from 1 to 1000.
std::optional<DrawingScale> parseScale(std::string_view text);

/// Gives the standard scales a new drawing picks from, largest first: 5:1, 2:1,
/// 1:1, 1:2, 1:5, 1:10, 1:20, 1:50, 1:100.
/// @return The scales.
const std::vector<DrawingScale>& scales();

/// Says where a projected view of one side goes around the view it's made from.
/// @param base The side the base view looks at.
/// @param side The side the projected view looks at.
/// @param projection Third-angle or first-angle.
/// @return {x, y}: {0, 1} above it, {0, -1} below, {1, 0} to the right, {-1, 0}
///         to the left; {1, 1} for an iso view (up and to the right, not lined
///         up); none if @p side can't be projected from @p base (it isn't next to
///         it, like the back from the front).
std::optional<kernel::Point2> projectedPlace(ViewSide base, ViewSide side, Projection projection);

/// Fills in a title block's empty lines from the design, as the sheet shows them:
/// the title is the design's name, the material its finished bodies' (each one
/// once, in order; none for an assembly, whose parts each have their own).
/// @param doc The design.
/// @param bodyMaterials The names of its finished bodies' materials, in order.
/// @param title The title block as the student left it.
/// @return The title block as it's shown.
TitleBlock titleShown(const Document& doc, const std::vector<std::string>& bodyMaterials,
                      const TitleBlock& title);

// ---- Where the computer is -----------------------------------------------------

/// What a new drawing starts with, from the computer's country, or Settings.
struct DrawingDefaults {
    Projection projection = Projection::FirstAngle;  ///< For a design's first sheet.
    PaperSize paper = PaperSize::A4;                 ///< For a new sheet.
    std::string drawnBy;                             ///< The student's name, for the title block.
    std::string className;                           ///< The class, for the title block.
    std::string teacher;                             ///< The teacher, for the title block.

    /// Compares two sets of defaults.
    /// @param other The other.
    /// @return True if every field is the same.
    bool operator==(const DrawingDefaults& other) const = default;
};

/// Picks the country out of a locale name.
/// @param locale For example "en_US.UTF-8", "de-DE", "fr_CA" or "US".
/// @return The two-letter country code, upper case ("US"), or empty if there is
///         none ("C", "POSIX", "en").
std::string localeCountry(std::string_view locale);

/// Gives the projection and paper a country uses: third-angle in the US, Canada,
/// Japan and Australia, first-angle elsewhere; Letter in the US, Canada, Mexico,
/// the Philippines, Chile and Colombia, A4 elsewhere.
/// @param country A two-letter country code, like "US", or a locale name, like
///        "en_US.UTF-8". Empty or unknown gives first-angle and A4 (ISO).
/// @return The defaults, with no names in them.
DrawingDefaults defaultsForCountry(std::string_view country);

/// Gives what new drawings start with. The app and the command line set it at
/// start from the computer's country and Settings; until then, first-angle and A4.
/// @return The defaults.
const DrawingDefaults& drawingDefaults();

/// Sets what new drawings start with (see drawingDefaults()).
/// @param defaults The defaults.
void setDrawingDefaults(DrawingDefaults defaults);

}  // namespace sb::model
