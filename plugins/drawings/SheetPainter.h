#pragma once

// Paints a drawn sheet with a QPainter: the Drawing panel on the screen, and
// printing on paper. Private to sb.drawings.

#include <QPainter>

#include "sb/core/Id.h"
#include "sb/model/DrawingLayout.h"

namespace sb::plugins {

// Where the sheet goes on the device: its top left corner (device pixels), and
// how many device pixels a mm is. The sheet's y goes up; the device's down.
struct SheetPlacement {
    QPointF topLeft{};
    double pixelsPerMm = 1;

    QPointF operator()(const kernel::Point2& p, double sheetHeight) const {
        return {topLeft.x() + p.x * pixelsPerMm, topLeft.y() + (sheetHeight - p.y) * pixelsPerMm};
    }
};

// Paints the sheet's frame, its views' lines and its texts (not the paper). A
// view in `moving` is drawn moved by `movedBy` (mm), while it's dragged. On the
// screen, a line is at least one pixel wide; on paper (`printing`), exactly its
// pen's width.
void paintSheet(QPainter& p, const model::DrawnSheet& sheet, const SheetPlacement& at, bool printing,
                const DrawingViewId& moving = {}, const kernel::Point2& movedBy = {});

}  // namespace sb::plugins
