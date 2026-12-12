#include "SheetPainter.h"

#include <QFont>
#include <QFontMetricsF>
#include <QPainterPath>

#include <algorithm>
#include <utility>
#include <vector>

namespace sb::plugins {

namespace {
constexpr double kPi = 3.14159265358979323846;
}

void paintSheet(QPainter& p, const model::DrawnSheet& sheet, const SheetPlacement& at, bool printing,
                const DrawingViewId& moving, const kernel::Point2& movedBy) {
    const double zoom = at.pixelsPerMm;
    const double tall = sheet.size.y;
    const auto pathOf = [&](const kernel::Curve2& curve, const kernel::Point2& shift) {
        QPainterPath path;
        const auto to = [&](const kernel::Point2& q) { return at({q.x + shift.x, q.y + shift.y}, tall); };
        if (const auto* l = std::get_if<kernel::Line2>(&curve)) {
            path.moveTo(to(l->start));
            path.lineTo(to(l->end));
        } else if (const auto* a = std::get_if<kernel::Arc2>(&curve)) {
            const QPointF c = to(a->center);
            const double r = a->radius * zoom;
            const QRectF box(c.x() - r, c.y() - r, 2 * r, 2 * r);
            // Counterclockwise on the paper is counterclockwise on the device too.
            const double start = a->startAngle * 180 / kPi, sweep = (a->endAngle - a->startAngle) * 180 / kPi;
            path.arcMoveTo(box, start);
            path.arcTo(box, start, sweep);
        } else if (const auto* ci = std::get_if<kernel::Circle2>(&curve)) {
            const double r = ci->radius * zoom;
            path.addEllipse(to(ci->center), r, r);
        } else {
            const auto& pts = std::get<kernel::Polyline2>(curve).points;
            for (std::size_t i = 0; i < pts.size(); ++i)
                i ? path.lineTo(to(pts[i])) : path.moveTo(to(pts[i]));
        }
        return path;
    };
    const auto penFor = [&](model::Pen pen, const QColor& color = Qt::black) {
        const double width = model::penWidth(pen) * zoom;
        const double thick = printing ? width : std::max(1.0, width);
        QPen out(color, thick, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        if (pen == model::Pen::Hidden) {
            out.setCapStyle(Qt::FlatCap);
            out.setDashPattern({3 * zoom / thick, 1.5 * zoom / thick});  // 3 mm on, 1.5 mm off
        } else if (pen == model::Pen::Center) {
            out.setCapStyle(Qt::FlatCap);
            const double mm = zoom / thick;  // 8 mm on, 1.5 off, 1.5 on, 1.5 off
            out.setDashPattern({8 * mm, 1.5 * mm, 1.5 * mm, 1.5 * mm});
        }
        return out;
    };

    for (const auto& l : sheet.frame) p.strokePath(pathOf(l.curve, {}), penFor(l.pen));
    for (const auto& v : sheet.views) {
        const kernel::Point2 shift = v.id == moving ? movedBy : kernel::Point2{};
        for (const auto& l : v.hidden) p.strokePath(pathOf(l.curve, shift), penFor(model::Pen::Hidden));
        for (const auto& l : v.visible) p.strokePath(pathOf(l.curve, shift), penFor(model::Pen::Visible));
        for (const auto& l : v.centerLines) p.strokePath(pathOf(l.curve, shift), penFor(model::Pen::Center));
        for (const auto& l : v.hatch) p.strokePath(pathOf(l.curve, shift), penFor(model::Pen::Hatch));
        for (const auto& l : v.threads) p.strokePath(pathOf(l.curve, shift), penFor(model::Pen::Thin));
        // Sections' cutting lines across this view, and their arrows.
        for (const auto& l : v.cutLines) p.strokePath(pathOf(l.curve, shift), penFor(l.pen));
        for (const auto& a : v.cutArrows) {
            QPainterPath head;
            const auto to = [&](const kernel::Point2& q) { return at({q.x + shift.x, q.y + shift.y}, tall); };
            head.moveTo(to(a.tip));
            head.lineTo(to(a.left));
            head.lineTo(to(a.right));
            head.closeSubpath();
            p.fillPath(head, Qt::black);
        }
        // An assembly's balloons: a circle and a leader, ending in a dot.
        for (const auto& b : v.balloons) {
            for (const auto& l : b.lines) p.strokePath(pathOf(l.curve, shift), penFor(model::Pen::Size));
            QPainterPath dot;
            dot.addEllipse(at({b.on.x + shift.x, b.on.y + shift.y}, tall), 0.75 * zoom, 0.75 * zoom);
            p.fillPath(dot, Qt::black);
        }
        for (const auto& size : v.sizes) {
            // Red when what it measured is gone from the part.
            const QColor color = size.gone ? QColor(Qt::red) : QColor(Qt::black);
            for (const auto& l : size.lines)
                p.strokePath(pathOf(l.curve, shift), penFor(model::Pen::Size, color));
            for (const auto& a : size.arrows) {
                QPainterPath head;
                const auto to = [&](const kernel::Point2& q) {
                    return at({q.x + shift.x, q.y + shift.y}, tall);
                };
                head.moveTo(to(a.tip));
                head.lineTo(to(a.left));
                head.lineTo(to(a.right));
                head.closeSubpath();
                p.fillPath(head, color);
            }
        }
    }

    // Texts in Helvetica (or the computer's nearest), drawn 100 pixels tall and
    // scaled, so they're the right size at any zoom, on any printer.
    QFont font(QStringLiteral("Helvetica"));
    font.setStyleHint(QFont::SansSerif);
    font.setPixelSize(100);
    const QFontMetricsF metrics(font);
    p.save();
    p.setFont(font);
    p.setPen(Qt::black);
    struct Text {
        const model::SheetText* text;
        kernel::Point2 shift;
        bool red;
    };
    std::vector<Text> texts;
    for (const auto& t : sheet.texts) texts.push_back({&t, {}, false});
    for (const auto& v : sheet.views)
        for (const auto& size : v.sizes)
            texts.push_back({&size.text, v.id == moving ? movedBy : kernel::Point2{}, size.gone});
    for (const auto& v : sheet.views)
        for (const auto& b : v.balloons)
            texts.push_back({&b.text, v.id == moving ? movedBy : kernel::Point2{}, false});
    for (const auto& [tp, shift, red] : texts) {
        const auto& t = *tp;
        const QString text = QString::fromStdString(t.text);
        const double k = t.height / 0.718 * zoom / 100;  // capital letters are 0.718 of the size
        const double wide = metrics.horizontalAdvance(text) * k;
        const double dx = t.align == model::TextAlign::Center  ? -wide / 2
                          : t.align == model::TextAlign::Right ? -wide
                                                               : 0;
        p.save();
        if (red) p.setPen(Qt::red);
        p.translate(at({t.at.x + shift.x, t.at.y + shift.y}, tall));
        p.rotate(-t.angle * 180 / kPi);  // the device's y goes down
        p.translate(dx, 0);
        p.scale(k, k);
        p.drawText(QPointF(0, 0), text);
        p.restore();
    }
    p.restore();
}

}  // namespace sb::plugins
