// The Drawing panel's paper: a sheet drawn as it prints (model::drawSheet()),
// with its views to pick and drag.

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

#include "sb/model/Document.h"
#include "sb/plugin/Events.h"
#include "sb/plugins/Drawings.h"
#include "sb/ui/UiRegistry.h"

namespace sb::plugins {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kMargin = 20;  // pixels round the fitted sheet

}  // namespace

SheetCanvas::SheetCanvas(plugin::PluginContext& ctx, QWidget* parent) : QWidget(parent), ctx_(ctx) {
    setObjectName(QStringLiteral("sb.drawings.canvas"));
    setMouseTracking(false);
    setMinimumSize(200, 150);
    setAutoFillBackground(false);
}

const model::Sheet* SheetCanvas::sheetData() const {
    const auto* doc = ctx_.documents().find(ctx_.documents().activeDesign());
    return doc ? doc->drawings().findSheet(sheet_) : nullptr;
}

void SheetCanvas::showSheet(const SheetId& id) {
    const auto* doc = ctx_.documents().find(ctx_.documents().activeDesign());
    SheetId show{};
    if (doc && !doc->drawings().sheets.empty())
        show = doc->drawings().findSheet(id) ? id : doc->drawings().sheets.front().id;
    if (!(show == sheet_)) picked_ = {};
    sheet_ = show;
    drawn_.reset();
    fit();
}

void SheetCanvas::redraw() {
    // The sheet may be gone (undone, or another design is open): show the first.
    if (!sheetData()) showSheet({});
    drawn_.reset();
    if (picked_ != DrawingViewId{} && sheetData() && !sheetData()->findView(picked_)) picked_ = {};
    update();
}

const model::DrawnSheet* SheetCanvas::drawn() {
    if (drawn_) return &*drawn_;
    auto& docs = ctx_.documents();
    const DocId file = docs.activeDesign();
    const auto* doc = docs.find(file);
    const auto* report = docs.lastRebuild(file);
    auto* kernel = docs.kernel();
    const auto* sheet = sheetData();
    if (!doc || !report || !kernel || !sheet) return nullptr;
    drawn_ = model::drawSheet(*doc, *report, *kernel, *sheet);
    return &*drawn_;
}

void SheetCanvas::pickView(const DrawingViewId& id) {
    picked_ = id;
    ctx_.publish(plugin::ActionsChanged{});
    update();
}

QPointF SheetCanvas::toScreen(const kernel::Point2& p) const {
    const auto* d = drawn_ ? &*drawn_ : nullptr;
    const double tall = d ? d->size.y : 0;
    return {origin_.x() + p.x * zoom_, origin_.y() + (tall - p.y) * zoom_};
}

kernel::Point2 SheetCanvas::toSheet(const QPointF& p) const {
    const double tall = drawn_ ? drawn_->size.y : 0;
    return {(p.x() - origin_.x()) / zoom_, tall - (p.y() - origin_.y()) / zoom_};
}

void SheetCanvas::fit() {
    fitted_ = true;
    const auto* d = drawn();
    if (!d || d->size.x <= 0 || d->size.y <= 0) return;
    zoom_ =
        std::max(0.05, std::min((width() - 2 * kMargin) / d->size.x, (height() - 2 * kMargin) / d->size.y));
    origin_ = {(width() - d->size.x * zoom_) / 2, (height() - d->size.y * zoom_) / 2};
    update();
}

void SheetCanvas::resizeEvent(QResizeEvent*) {
    if (fitted_) fit();
}

const model::DrawnView* SheetCanvas::viewAt(const QPointF& screen) {
    const auto* d = drawn();
    if (!d) return nullptr;
    const auto at = toSheet(screen);
    // The last view drawn is on top; a small view gets at least 6 mm to click.
    for (auto v = d->views.rbegin(); v != d->views.rend(); ++v) {
        const double halfW = std::max(v->size.x, 6.0) / 2 + 2, halfH = std::max(v->size.y, 6.0) / 2 + 2;
        if (std::abs(at.x - v->at.x) <= halfW && std::abs(at.y - v->at.y) <= halfH) return &*v;
    }
    return nullptr;
}

void SheetCanvas::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), QColor(0xd8, 0xdb, 0xe0));
    const auto* d = drawn();
    if (!d) {
        p.setPen(QColor(0x40, 0x44, 0x4a));
        p.drawText(
            rect().adjusted(20, 20, -20, -20), Qt::AlignCenter | Qt::TextWordWrap,
            tr("This design has no drawing sheets yet. Click + below, or New Sheet on the Drawing tab, "
               "to add one with its front, top and side views."));
        return;
    }

    // The paper, with a shadow.
    const QRectF paper(toScreen({0, d->size.y}), toScreen({d->size.x, 0}));
    p.fillRect(paper.translated(3, 3), QColor(0, 0, 0, 40));
    p.fillRect(paper, Qt::white);

    const auto pathOf = [&](const kernel::Curve2& curve, const kernel::Point2& shift) {
        QPainterPath path;
        const auto at = [&](const kernel::Point2& q) { return toScreen({q.x + shift.x, q.y + shift.y}); };
        if (const auto* l = std::get_if<kernel::Line2>(&curve)) {
            path.moveTo(at(l->start));
            path.lineTo(at(l->end));
        } else if (const auto* a = std::get_if<kernel::Arc2>(&curve)) {
            const QPointF c = at(a->center);
            const double r = a->radius * zoom_;
            const QRectF box(c.x() - r, c.y() - r, 2 * r, 2 * r);
            // Counterclockwise on the paper is counterclockwise on the screen too.
            const double start = a->startAngle * 180 / kPi, sweep = (a->endAngle - a->startAngle) * 180 / kPi;
            path.arcMoveTo(box, start);
            path.arcTo(box, start, sweep);
        } else if (const auto* ci = std::get_if<kernel::Circle2>(&curve)) {
            const double r = ci->radius * zoom_;
            path.addEllipse(at(ci->center), r, r);
        } else {
            const auto& pts = std::get<kernel::Polyline2>(curve).points;
            for (std::size_t i = 0; i < pts.size(); ++i)
                i ? path.lineTo(at(pts[i])) : path.moveTo(at(pts[i]));
        }
        return path;
    };
    const auto penFor = [&](model::Pen pen) {
        const double thick = std::max(1.0, model::penWidth(pen) * zoom_);
        QPen out(Qt::black, thick, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        if (pen == model::Pen::Hidden) {
            out.setCapStyle(Qt::FlatCap);
            out.setDashPattern({3 * zoom_ / thick, 1.5 * zoom_ / thick});  // 3 mm on, 1.5 mm off
        }
        return out;
    };

    for (const auto& l : d->frame) p.strokePath(pathOf(l.curve, {}), penFor(l.pen));
    for (const auto& v : d->views) {
        const kernel::Point2 shift = (drag_ == Drag::View && v.id == picked_) ? dragBy_ : kernel::Point2{};
        for (const auto& l : v.hidden) p.strokePath(pathOf(l.curve, shift), penFor(model::Pen::Hidden));
        for (const auto& l : v.visible) p.strokePath(pathOf(l.curve, shift), penFor(model::Pen::Visible));
    }

    // Texts in Helvetica (or the computer's nearest), drawn 100 pixels tall and
    // scaled, so they're the right size at any zoom.
    QFont font(QStringLiteral("Helvetica"));
    font.setStyleHint(QFont::SansSerif);
    font.setPixelSize(100);
    const QFontMetricsF metrics(font);
    p.setFont(font);
    p.setPen(Qt::black);
    for (const auto& t : d->texts) {
        const QString text = QString::fromStdString(t.text);
        const double k = t.height / 0.718 * zoom_ / 100;  // capital letters are 0.718 of the size
        const double wide = metrics.horizontalAdvance(text) * k;
        const double dx = t.align == model::TextAlign::Center  ? -wide / 2
                          : t.align == model::TextAlign::Right ? -wide
                                                               : 0;
        p.save();
        p.translate(toScreen(t.at) + QPointF(dx, 0));
        p.scale(k, k);
        p.drawText(QPointF(0, 0), text);
        p.restore();
    }

    // The picked view: a light blue box round it.
    for (const auto& v : d->views) {
        if (!(v.id == picked_)) continue;
        const kernel::Point2 shift = drag_ == Drag::View ? dragBy_ : kernel::Point2{};
        const double halfW = std::max(v.size.x, 6.0) / 2 + 2, halfH = std::max(v.size.y, 6.0) / 2 + 2;
        const QRectF box(toScreen({v.at.x + shift.x - halfW, v.at.y + shift.y + halfH}),
                         toScreen({v.at.x + shift.x + halfW, v.at.y + shift.y - halfH}));
        QPen pen(QColor(0x2f, 0x80, 0xed), 1.5, Qt::DashLine);
        p.setPen(pen);
        p.setBrush(QColor(0x2f, 0x80, 0xed, 24));
        p.drawRect(box);
    }
}

void SheetCanvas::wheelEvent(QWheelEvent* event) {
    if (!drawn()) return;
    const QPointF at = event->position();
    const auto under = toSheet(at);
    const double factor = std::pow(1.0015, event->angleDelta().y());
    zoom_ = std::clamp(zoom_ * factor, 0.05, 200.0);
    // Keep the point under the mouse where it is.
    const auto now = toScreen(under);
    origin_ += at - now;
    fitted_ = false;
    update();
}

void SheetCanvas::mousePressEvent(QMouseEvent* event) {
    pressAt_ = lastAt_ = event->position();
    moved_ = false;
    dragBy_ = {};
    if (event->button() == Qt::LeftButton) {
        if (const auto* v = viewAt(event->position())) {
            pickView(v->id);
            drag_ = Drag::View;
            return;
        }
        if (!(picked_ == DrawingViewId{})) pickView({});
    }
    drag_ = Drag::Pan;
    setCursor(Qt::ClosedHandCursor);
}

void SheetCanvas::mouseMoveEvent(QMouseEvent* event) {
    const QPointF delta = event->position() - lastAt_;
    lastAt_ = event->position();
    if ((event->position() - pressAt_).manhattanLength() > 3) moved_ = true;
    if (drag_ == Drag::Pan) {
        origin_ += delta;
        fitted_ = false;
        update();
    } else if (drag_ == Drag::View) {
        dragBy_.x += delta.x() / zoom_;
        dragBy_.y -= delta.y() / zoom_;
        // A view made from another stays lined up with it: it only slides one way.
        const auto* sheet = sheetData();
        const auto* doc = ctx_.documents().find(ctx_.documents().activeDesign());
        const auto* view = sheet ? sheet->findView(picked_) : nullptr;
        const auto* base = view && !view->from.isNil() ? sheet->findView(view->from) : nullptr;
        if (base && doc && doc->drawings().projection) {
            if (const auto place =
                    model::projectedPlace(base->side, view->side, *doc->drawings().projection)) {
                if (place->x == 0 && place->y != 0) dragBy_.x = 0;
                if (place->y == 0 && place->x != 0) dragBy_.y = 0;
            }
        }
        update();
    }
}

void SheetCanvas::mouseReleaseEvent(QMouseEvent*) {
    unsetCursor();
    const Drag was = drag_;
    drag_ = Drag::None;
    if (was != Drag::View || !moved_) {
        update();
        return;
    }
    const auto* d = drawn();
    const auto* sheet = sheetData();
    const model::DrawnView* view = nullptr;
    if (d)
        for (const auto& v : d->views)
            if (v.id == picked_) view = &v;
    if (!view || !sheet) return;
    const sketch::Point2 at{view->at.x + dragBy_.x, view->at.y + dragBy_.y};
    auto& docs = ctx_.documents();
    const auto problems = docs.run(docs.activeDesign(), "drawing.move_view",
                                   {{"sheet", sheet->name}, {"view", view->name}, {"at", at}});
    dragBy_ = {};
    if (!problems.empty())
        if (auto* ui = ctx_.service<ui::UiRegistry>()) ui->showProblems(problems);
    update();
}

void SheetCanvas::mouseDoubleClickEvent(QMouseEvent* event) {
    if (!viewAt(event->position())) fit();
}

}  // namespace sb::plugins
