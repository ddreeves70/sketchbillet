#pragma once

/// @file
/// sb.drawings: the built-in plugin with the Drawing tab: a design's drawing
/// sheets, drawn on paper next to the 3D view, with views to drag, and the
/// Drawing toolbar to add sheets and views and export them.

#include <QWidget>

class QPrinter;

#include <functional>
#include <optional>
#include <string>

#include "sb/core/Id.h"
#include "sb/model/DrawingLayout.h"
#include "sb/plugin/PluginContext.h"
#include "sb/plugin/PluginHost.h"

namespace sb::plugins {

/// Gives the sb.drawings plugin. It adds:
///
/// - The **Drawing** panel, a tab next to the 3D view: the open design's
///   sheet, white, at its paper size, drawn by model::drawSheet() (a SheetCanvas),
///   with a tab for each sheet along its bottom and a **+** to add one. Scroll
///   to zoom, drag the paper to pan, double-click to fit; drag a view to move
///   it (`drawing.move_view`), and a view made from it comes along.
/// - The **Drawing** toolbar tab, shown while the Drawing panel is: New Sheet,
///   Base View and Projected View (one item per side), Delete (the picked view,
///   or the picked size), Arrange Sizes, and Export as PDF or DXF.
/// - On the sheet, a size can be clicked to pick it, dragged to move it
///   (`drawing.move_size`), deleted (`drawing.remove_size`), and double-clicked
///   to open the step it comes from in the 3D view and Properties.
/// - The **Size** tool (Drawing > Sizes): click one or two lines on a view,
///   then where the size goes, and it's added (`drawing.add_size`). What it
///   measures comes from the lines and where it goes (see SheetCanvas::sizeKind()).
/// - Model > Make > New drawing sheet, which adds a sheet and shows it.
///
/// Every change runs a `drawing.*` command, so it can be undone.
/// @return Its manifest and register function, for PluginHost::addBuiltin().
plugin::BuiltinPlugin drawingsPlugin();

/// The toolbar mode the Drawing tab shows in: on while the Drawing panel is showing.
inline constexpr const char* kDrawingMode = "sb.drawings.sheet";

/// Shows the print window before Print prints the drawing; tests replace it to
/// print to a PDF file without a window.
/// @return The function: it gets the printer, set to the first sheet's paper,
///         and gives true to print, false if the student cancels.
std::function<bool(QPrinter&)>& printWindow();

/// One line picked on a view for a new size, with the Size tool: a model edge.
struct EdgePick {
    DrawingViewId view{};  ///< The view it was picked on.
    int shape = 0;         ///< Which of model::DrawnSheet::shapes it's on.
    int edge = -1;         ///< Its edge, by kernel::ViewLine::edge.
    /// Where it is on the sheet (mm): the whole edge, its hidden parts and
    /// visible parts together; a circle, an arc or a line.
    kernel::Curve2 curve{};
};

/// Says what a new size would measure: what the Size tool adds when its
/// number goes at a point.
///
/// One circle gives a diameter, one arc a radius. Two straight edges that
/// aren't parallel give the angle between them. Otherwise it's a length,
/// between the ends of one straight edge or between two edges (a round one's
/// center): horizontal if the point is above or below what it measures,
/// vertical if it's to the left or right, and aligned (along the slant) if it's
/// off a corner, or inside. What lines up across the paper is always vertical,
/// what lines up up the paper horizontal.
/// @param picks One or two lines, on one view (EdgePick::curve).
/// @param at Where its number goes, on the sheet (mm).
/// @return Its kind, or none if the picks can't make a size (none, or a polyline).
std::optional<model::PickedKind> sizeKind(const std::vector<EdgePick>& picks, const kernel::Point2& at);

/// The paper of the Drawing panel: one sheet of the open design, drawn as it
/// prints, with its views to pick and drag.
class SheetCanvas : public QWidget {
public:
    /// Makes the canvas.
    /// @param ctx The plugin's context: the open designs, and their commands.
    /// @param parent The panel it's in.
    explicit SheetCanvas(plugin::PluginContext& ctx, QWidget* parent = nullptr);

    /// Gives the sheet it shows.
    /// @return Its id, or nil if the design has no sheets.
    SheetId sheet() const { return sheet_; }

    /// Shows one of the open design's sheets, fitted to the canvas.
    /// @param id The sheet; nil, or one the design doesn't have, shows its first.
    void showSheet(const SheetId& id);

    /// Gives the sheet as it's drawn, worked out again only when the design
    /// changes (it's kept until then).
    /// @return The drawn sheet, or nullptr if there's none to show.
    const model::DrawnSheet* drawn();

    /// Gives the view the student picked (clicked), for Projected View and Delete View.
    /// @return Its id, or nil if none is picked.
    DrawingViewId pickedView() const { return picked_; }

    /// Picks a view, as clicking it does (and un-picks any size).
    /// @param id The view, or nil to pick none.
    void pickView(const DrawingViewId& id);

    /// Gives the size the student picked (clicked), for Delete.
    /// @return Its key (model::DrawnSize::key), or empty if none is picked.
    const std::string& pickedSize() const { return pickedSize_; }

    /// Picks a size, as clicking it does (and un-picks any view).
    /// @param key Its key (model::DrawnSize::key), or empty to pick none.
    void pickSize(const std::string& key);

    /// Finds the size under a point on the screen: near one of its lines or on its number.
    /// @param screen A point in the canvas (pixels).
    /// @return The size as it's drawn, or nullptr.
    const model::DrawnSize* sizeAt(const QPointF& screen);

    /// Opens the step a size comes from, as double-clicking it does: picks it,
    /// and shows the 3D view and Properties, where its numbers change.
    /// @param size The size.
    void openStep(const model::DrawnSize& size);

    /// Says where a point on the sheet is on the screen.
    /// @param p A point on the sheet (mm from its bottom left corner).
    /// @return Where it is in the canvas (pixels).
    QPointF toScreen(const kernel::Point2& p) const;

    /// Says where a point on the screen is on the sheet.
    /// @param p A point in the canvas (pixels).
    /// @return Where it is on the sheet (mm from its bottom left corner).
    kernel::Point2 toSheet(const QPointF& p) const;

    /// Zooms so the whole sheet shows, in the middle.
    void fit();

    /// Gives how big the sheet is drawn.
    /// @return Pixels per mm.
    double zoom() const { return zoom_; }

    /// Forgets the drawn sheet, so it's drawn again: after the design changes.
    void redraw();

    /// Turns the Size tool on or off. While it's on, clicking a line of a view
    /// picks it for a new size (up to two, on one view), and the next click
    /// elsewhere adds the size there (placeSize()); Esc lets go of the picked
    /// lines, then turns it off.
    /// @param on True to turn it on.
    void setSizeTool(bool on);

    /// Says whether the Size tool is on.
    /// @return True if it is.
    bool sizeTool() const { return sizeTool_; }

    /// Gives the lines picked so far with the Size tool.
    /// @return One or two, or none.
    const std::vector<EdgePick>& sizePicks() const { return sizePicks_; }

    /// Finds the line of a view under a point: one along a model edge (not a
    /// round side's outline), with its whole edge.
    /// @param screen A point in the canvas (pixels).
    /// @return It, or none.
    std::optional<EdgePick> lineAt(const QPointF& screen);

    /// Clicks with the Size tool, as a left click does: picks the line under
    /// the point, or adds the size there if there's nothing more to pick.
    /// @param screen Where (pixels).
    void sizeClick(const QPointF& screen);

    /// Adds a size on the picked lines with its number at a point, the kind
    /// sizeKind() says, as one step (`drawing.add_size`, with `out` or `bend`).
    /// If the size can't measure the lines on that view, it's taken back and the
    /// reason shown. The tool stays on, with no lines picked.
    /// @param screen Where its number goes (pixels).
    void placeSize(const QPointF& screen);

    /// Called after a view is picked or un-picked (by a click, or pickView()), so
    /// the side column can show it.
    std::function<void()> onPick;

protected:
    /// Draws the paper, the sheet's frame and texts, and its views.
    /// @param event Unused.
    void paintEvent(QPaintEvent* event) override;
    /// Keeps the sheet fitted until the student zooms.
    /// @param event Unused.
    void resizeEvent(QResizeEvent* event) override;
    /// Zooms around the mouse.
    /// @param event The wheel turn.
    void wheelEvent(QWheelEvent* event) override;
    /// Picks the size or view under the mouse and starts dragging it, or starts panning.
    /// @param event The click.
    void mousePressEvent(QMouseEvent* event) override;
    /// Drags the view, or pans.
    /// @param event Where the mouse is.
    void mouseMoveEvent(QMouseEvent* event) override;
    /// Puts the dragged view down (`drawing.move_view`), or size (`drawing.move_size`).
    /// @param event Where the mouse let go.
    void mouseReleaseEvent(QMouseEvent* event) override;
    /// Opens a size's step (openStep()), or fits the sheet.
    /// @param event Where it was double-clicked.
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    /// Esc lets go of the Size tool's picked lines, or turns it off.
    /// @param event The key.
    void keyPressEvent(QKeyEvent* event) override;

private:
    const model::DrawnView* viewAt(const QPointF& screen);
    const model::Sheet* sheetData() const;

    plugin::PluginContext& ctx_;
    SheetId sheet_{};
    std::optional<model::DrawnSheet> drawn_;
    DrawingViewId picked_{};
    double zoom_ = 1;     // pixels per mm
    QPointF origin_{};    // where the sheet's top left corner is on the screen
    bool fitted_ = true;  // still fitted: refit when resized
    const model::DrawnView* viewOfSize(const std::string& key);
    void moveSize();

    std::string pickedSize_;
    bool sizeTool_ = false;
    std::vector<EdgePick> sizePicks_;
    std::optional<EdgePick> hover_;  // the line under the mouse, with the Size tool
    QPointF mouseAt_{};
    enum class Drag { None, Pan, View, Size } drag_ = Drag::None;
    QPointF pressAt_{}, lastAt_{};
    kernel::Point2 dragBy_{};  // how far the dragged view has moved (mm)
    bool moved_ = false;
};

}  // namespace sb::plugins
