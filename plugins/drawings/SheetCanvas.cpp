// The Drawing panel's paper: a sheet drawn as it prints (model::drawSheet()),
// with its views to pick and drag.

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <utility>

#include "SheetPainter.h"
#include "sb/model/Document.h"
#include "sb/plugin/Events.h"
#include "sb/plugins/Drawings.h"
#include "sb/ui/UiRegistry.h"

namespace sb::plugins {

namespace {

constexpr double kMargin = 20;  // pixels round the fitted sheet
constexpr double kNear = 1.5;   // how near a size's line a click picks it (mm on the paper)

// How far a point is from a line (both on the paper).
double distance(const kernel::Point2& p, const kernel::Line2& l) {
    const double dx = l.end.x - l.start.x, dy = l.end.y - l.start.y;
    const double len = dx * dx + dy * dy;
    const double t =
        len > 0 ? std::clamp(((p.x - l.start.x) * dx + (p.y - l.start.y) * dy) / len, 0.0, 1.0) : 0.0;
    return std::hypot(p.x - (l.start.x + t * dx), p.y - (l.start.y + t * dy));
}

// Checks whether a point on the paper is on a text.
bool onText(const kernel::Point2& p, const model::SheetText& t) {
    const double w = model::textWidth(t.text, t.height);
    const double x0 = t.align == model::TextAlign::Left     ? 0
                      : t.align == model::TextAlign::Center ? -w / 2
                                                            : -w;
    // Into the text's own directions: along it, and up its letters.
    const double c = std::cos(t.angle), s = std::sin(t.angle);
    const double dx = p.x - t.at.x, dy = p.y - t.at.y;
    const double along = c * dx + s * dy, up = -s * dx + c * dy;
    return along >= x0 - 0.5 && along <= x0 + w + 0.5 && up >= -0.5 && up <= t.height + 0.5;
}

// A size's line as straight pieces: an angle's arc as short chords.
std::vector<kernel::Line2> piecesOf(const kernel::Curve2& curve) {
    if (const auto* l = std::get_if<kernel::Line2>(&curve)) return {*l};
    std::vector<kernel::Line2> out;
    if (const auto* a = std::get_if<kernel::Arc2>(&curve))
        for (int i = 0; i < 16; ++i) {
            const double t0 = a->startAngle + (a->endAngle - a->startAngle) * i / 16;
            const double t1 = a->startAngle + (a->endAngle - a->startAngle) * (i + 1) / 16;
            out.push_back({{a->center.x + a->radius * std::cos(t0), a->center.y + a->radius * std::sin(t0)},
                           {a->center.x + a->radius * std::cos(t1), a->center.y + a->radius * std::sin(t1)}});
        }
    return out;
}

// Whether a size's dimension line runs across the paper (a length's), or up it.
bool across(const model::DrawnSize& size) {
    const auto& l = std::get<kernel::Line2>(size.lines.back().curve);
    return std::abs(l.end.y - l.start.y) < 1e-9;
}

// How far a dragged size moves: a length only toward or away from its view.
kernel::Point2 sizeMove(const model::DrawnSize& size, kernel::Point2 by) {
    if (size.kind != model::SizeKind::Length) return by;
    if (across(size)) return {0, by.y};
    return {by.x, 0};
}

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
    if (!(show == sheet_)) {
        picked_ = {};
        pickedSize_.clear();
    }
    sheet_ = show;
    drawn_.reset();
    fit();
}

void SheetCanvas::redraw() {
    // The sheet may be gone (undone, or another design is open): show the first.
    if (!sheetData()) showSheet({});
    drawn_.reset();
    if (picked_ != DrawingViewId{} && sheetData() && !sheetData()->findView(picked_)) picked_ = {};
    if (!pickedSize_.empty() && !viewOfSize(pickedSize_)) pickedSize_.clear();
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
    if (!(id == DrawingViewId{})) pickedSize_.clear();
    ctx_.publish(plugin::ActionsChanged{});
    update();
    if (onPick) onPick();
}

void SheetCanvas::pickSize(const std::string& key) {
    pickedSize_ = key;
    if (!key.empty()) picked_ = {};
    ctx_.publish(plugin::ActionsChanged{});
    update();
    if (onPick) onPick();
}

const model::DrawnSize* SheetCanvas::sizeAt(const QPointF& screen) {
    const auto* d = drawn();
    if (!d) return nullptr;
    const auto at = toSheet(screen);
    // Within kNear mm, or 4 pixels when zoomed out.
    const double near = std::max(kNear, 4 / zoom_);
    for (auto v = d->views.rbegin(); v != d->views.rend(); ++v)
        for (const auto& size : v->sizes) {
            if (onText(at, size.text)) return &size;
            for (const auto& l : size.lines)
                for (const auto& piece : piecesOf(l.curve))
                    if (distance(at, piece) <= near) return &size;
        }
    return nullptr;
}

const model::DrawnView* SheetCanvas::viewOfSize(const std::string& key) {
    const auto* d = drawn();
    if (!d) return nullptr;
    for (const auto& v : d->views)
        for (const auto& size : v.sizes)
            if (size.key == key) return &v;
    return nullptr;
}

void SheetCanvas::openStep(const model::DrawnSize& size) {
    auto* ui = ctx_.service<ui::UiRegistry>();
    const auto* doc = ctx_.documents().find(ctx_.documents().activeDesign());
    const auto* step = doc && !size.step.isNil() ? doc->find(size.step) : nullptr;
    if (!step) {
        if (ui)
            ui->showMessage(
                size.key.rfind("picked/", 0) == 0
                    ? tr("You picked this size: it measures the part's edges. Change the steps "
                         "that make them, and it follows.")
                    : tr("This is the part's overall size: it comes from its shape. Change the steps "
                         "that make it, and it follows."));
        return;
    }
    ctx_.selection().set(ctx_.documents().activeDesign(), {size.step});
    if (!ui) return;
    ui->showPanel("sb.viewer.main");
    ui->showPanel("sb.properties.panel");
    const QString name = QString::fromStdString(step->name());
    if (step->type() == model::FeatureType::Sketch)
        ui->showMessage(
            tr("%1 is picked: click Edit sketch to change its sizes. The drawing follows.").arg(name));
    else
        ui->showMessage(tr("%1 is picked: change its numbers in Properties. The drawing follows.").arg(name));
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

    paintSheet(p, *d, {origin_, zoom_}, false, drag_ == Drag::View ? picked_ : DrawingViewId{}, dragBy_);

    // The picked size, in blue, where it's being dragged to.
    if (const auto* v = pickedSize_.empty() ? nullptr : viewOfSize(pickedSize_)) {
        for (const auto& size : v->sizes) {
            if (size.key != pickedSize_) continue;
            const auto by = drag_ == Drag::Size ? sizeMove(size, dragBy_) : kernel::Point2{};
            const auto to = [&](const kernel::Point2& q) { return toScreen({q.x + by.x, q.y + by.y}); };
            const QColor blue(0x2f, 0x80, 0xed);
            p.setPen(QPen(blue, std::max(1.5, 0.35 * zoom_)));
            for (const auto& l : size.lines)
                for (const auto& line : piecesOf(l.curve)) p.drawLine(to(line.start), to(line.end));
            // A box round its number.
            const auto& t = size.text;
            const double w = model::textWidth(t.text, t.height);
            const double x0 = t.align == model::TextAlign::Left     ? 0
                              : t.align == model::TextAlign::Center ? -w / 2
                                                                    : -w;
            const double c = std::cos(t.angle), sn = std::sin(t.angle);
            QPolygonF box;
            for (const auto& [ax, uy] : {std::pair{x0 - 0.5, -0.5},
                                         {x0 + w + 0.5, -0.5},
                                         {x0 + w + 0.5, t.height + 0.5},
                                         {x0 - 0.5, t.height + 0.5}})
                box << to({t.at.x + c * ax - sn * uy, t.at.y + sn * ax + c * uy});
            p.setPen(QPen(blue, 1, Qt::DashLine));
            p.setBrush(QColor(0x2f, 0x80, 0xed, 24));
            p.drawPolygon(box);
        }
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
        if (const auto* size = sizeAt(event->position())) {
            pickSize(size->key);
            drag_ = Drag::Size;
            return;
        }
        if (!pickedSize_.empty()) pickSize({});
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
    } else if (drag_ == Drag::Size) {
        dragBy_.x += delta.x() / zoom_;
        dragBy_.y -= delta.y() / zoom_;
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
    if (was == Drag::Size && moved_) {
        moveSize();
        return;
    }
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

void SheetCanvas::moveSize() {
    const auto* v = viewOfSize(pickedSize_);
    const auto* sheet = sheetData();
    const model::DrawnSize* size = nullptr;
    if (v)
        for (const auto& s : v->sizes)
            if (s.key == pickedSize_) size = &s;
    const auto by = size ? sizeMove(*size, dragBy_) : kernel::Point2{};
    dragBy_ = {};
    if (!size || !sheet) return;
    model::Args args{{"sheet", sheet->name}, {"size", size->name}};
    if (size->kind == model::SizeKind::Length) {
        // Where its dimension line goes, past the view's lines: plus above or right, minus below or left.
        const auto& line = std::get<kernel::Line2>(size->lines.back().curve);
        const bool flat = across(*size);
        const double now = flat ? line.start.y + by.y : line.start.x + by.x;
        const double middle = flat ? v->at.y : v->at.x, half = (flat ? v->size.y : v->size.x) / 2;
        double out = now >= middle ? now - (middle + half) : now - (middle - half);
        if (std::abs(out) < 3) out = now >= middle ? 3 : -3;
        args["out"] = out;
    } else if (size->kind == model::SizeKind::Diameter || size->kind == model::SizeKind::Radius) {
        // Where its leader bends, from the view's middle.
        const auto& leader = std::get<kernel::Line2>(size->lines.front().curve);
        args["bend"] = sketch::Point2{leader.end.x + by.x - v->at.x, leader.end.y + by.y - v->at.y};
    } else {
        // A point its dimension line (or an angle's arc) goes through: its middle, moved.
        const auto pieces = piecesOf(size->lines.back().curve);
        const auto& mid = pieces[pieces.size() / 2 - (pieces.size() > 1 ? 1 : 0)];
        const kernel::Point2 at =
            pieces.size() > 1 ? mid.end
                              : kernel::Point2{(mid.start.x + mid.end.x) / 2, (mid.start.y + mid.end.y) / 2};
        args["bend"] = sketch::Point2{at.x + by.x - v->at.x, at.y + by.y - v->at.y};
    }
    auto& docs = ctx_.documents();
    const auto problems = docs.run(docs.activeDesign(), "drawing.move_size", args);
    if (!problems.empty())
        if (auto* ui = ctx_.service<ui::UiRegistry>()) ui->showProblems(problems);
    update();
}

void SheetCanvas::mouseDoubleClickEvent(QMouseEvent* event) {
    if (const auto* size = sizeAt(event->position())) {
        openStep(*size);
        return;
    }
    if (!viewAt(event->position())) fit();
}

}  // namespace sb::plugins
