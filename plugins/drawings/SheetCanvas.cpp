// The Drawing panel's paper: a sheet drawn as it prints (model::drawSheet()),
// with its views to pick and drag.

#include <QKeyEvent>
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
#include "sb/model/Naming.h"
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

// A line as straight pieces: an arc or a circle as short chords.
std::vector<kernel::Line2> piecesOf(const kernel::Curve2& curve) {
    if (const auto* l = std::get_if<kernel::Line2>(&curve)) return {*l};
    std::vector<kernel::Line2> out;
    const auto round = [&](const kernel::Point2& c, double r, double from, double to, int n) {
        for (int i = 0; i < n; ++i) {
            const double t0 = from + (to - from) * i / n, t1 = from + (to - from) * (i + 1) / n;
            out.push_back({{c.x + r * std::cos(t0), c.y + r * std::sin(t0)},
                           {c.x + r * std::cos(t1), c.y + r * std::sin(t1)}});
        }
    };
    if (const auto* a = std::get_if<kernel::Arc2>(&curve))
        round(a->center, a->radius, a->startAngle, a->endAngle, 16);
    if (const auto* c = std::get_if<kernel::Circle2>(&curve))
        round(c->center, c->radius, 0, 2 * 3.14159265358979323846, 32);
    if (const auto* pl = std::get_if<kernel::Polyline2>(&curve))
        for (std::size_t i = 1; i < pl->points.size(); ++i) out.push_back({pl->points[i - 1], pl->points[i]});
    return out;
}

// How far a point is from a line of a view (both on the paper).
double distance(const kernel::Point2& p, const kernel::Curve2& curve) {
    if (const auto* c = std::get_if<kernel::Circle2>(&curve))
        return std::abs(std::hypot(p.x - c->center.x, p.y - c->center.y) - c->radius);
    double best = 1e300;
    for (const auto& piece : piecesOf(curve)) best = std::min(best, distance(p, piece));
    return best;
}

// A round line's center, or none for a straight one.
std::optional<kernel::Point2> centerOf(const kernel::Curve2& curve) {
    if (const auto* c = std::get_if<kernel::Circle2>(&curve)) return c->center;
    if (const auto* a = std::get_if<kernel::Arc2>(&curve)) return a->center;
    return std::nullopt;
}

// What a kind of size is called on the screen, next to the mouse.
QString kindText(model::PickedKind kind) {
    switch (kind) {
        case model::PickedKind::Horizontal:
            return QObject::tr("Horizontal");
        case model::PickedKind::Vertical:
            return QObject::tr("Vertical");
        case model::PickedKind::Aligned:
            return QObject::tr("Aligned");
        case model::PickedKind::Diameter:
            return QObject::tr("Diameter");
        case model::PickedKind::Radius:
            return QObject::tr("Radius");
        case model::PickedKind::Angle:
            return QObject::tr("Angle");
    }
    return {};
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

double snapCut(const model::DrawnView& view, bool across, double at, bool& snapped) {
    snapped = false;
    double best = 2;  // mm on the paper
    double out = at;
    for (const auto* list : {&view.visible, &view.hidden})
        for (const auto& l : *list)
            if (const auto c = centerOf(l.curve)) {
                const double there = across ? c->y : c->x;
                if (std::abs(there - at) < best) {
                    best = std::abs(there - at);
                    out = there;
                    snapped = true;
                }
            }
    return out;
}

std::optional<model::PickedKind> sizeKind(const std::vector<EdgePick>& picks, const kernel::Point2& at) {
    using model::PickedKind;
    if (picks.empty() || picks.size() > 2) return std::nullopt;
    for (const auto& p : picks)
        if (std::holds_alternative<kernel::Polyline2>(p.curve)) return std::nullopt;
    if (picks.size() == 1) {
        if (std::holds_alternative<kernel::Circle2>(picks[0].curve)) return PickedKind::Diameter;
        if (std::holds_alternative<kernel::Arc2>(picks[0].curve)) return PickedKind::Radius;
    }
    const auto* a = std::get_if<kernel::Line2>(&picks[0].curve);
    const auto* b = picks.size() > 1 ? std::get_if<kernel::Line2>(&picks[1].curve) : nullptr;
    if (a && b) {
        const double ax = a->end.x - a->start.x, ay = a->end.y - a->start.y;
        const double bx = b->end.x - b->start.x, by = b->end.y - b->start.y;
        const double la = std::hypot(ax, ay), lb = std::hypot(bx, by);
        if (std::abs(ax * by - ay * bx) > 1e-6 * la * lb) return PickedKind::Angle;
        // Parallel: straight across from each other.
        if (std::abs(ax) < 1e-6 * la) return PickedKind::Horizontal;  // both up the paper
        if (std::abs(ay) < 1e-6 * la) return PickedKind::Vertical;    // both across it
        return PickedKind::Aligned;
    }
    // What it measures between: a straight edge's ends, a round one's center.
    std::vector<kernel::Point2> points;
    for (const auto& p : picks) {
        if (const auto c = centerOf(p.curve)) {
            points.push_back(*c);
        } else if (const auto* l = std::get_if<kernel::Line2>(&p.curve)) {
            points.push_back(l->start);
            points.push_back(l->end);
        }
    }
    double minX = 1e300, maxX = -1e300, minY = 1e300, maxY = -1e300;
    for (const auto& q : points) {
        minX = std::min(minX, q.x);
        maxX = std::max(maxX, q.x);
        minY = std::min(minY, q.y);
        maxY = std::max(maxY, q.y);
    }
    if (maxY - minY < 1e-6) return PickedKind::Horizontal;
    if (maxX - minX < 1e-6) return PickedKind::Vertical;
    const bool insideX = at.x >= minX && at.x <= maxX, insideY = at.y >= minY && at.y <= maxY;
    if (insideX && !insideY) return PickedKind::Horizontal;
    if (insideY && !insideX) return PickedKind::Vertical;
    return PickedKind::Aligned;
}

SheetCanvas::SheetCanvas(plugin::PluginContext& ctx, QWidget* parent) : QWidget(parent), ctx_(ctx) {
    setObjectName(QStringLiteral("sb.drawings.canvas"));
    setMouseTracking(false);
    setFocusPolicy(Qt::ClickFocus);  // for Esc, with the Size tool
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
        sizePicks_.clear();
        hover_.reset();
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
    // Picked lines are of the sheet as it was: let go of them if their view is gone.
    if (!sizePicks_.empty() && (!sheetData() || !sheetData()->findView(sizePicks_[0].view)))
        sizePicks_.clear();
    hover_.reset();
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
    ++layouts_;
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

const model::DrawnBalloon* SheetCanvas::balloonAt(const QPointF& screen) {
    const auto* d = drawn();
    if (!d) return nullptr;
    const auto at = toSheet(screen);
    for (const auto& v : d->views)
        for (const auto& b : v.balloons)
            if (std::hypot(at.x - b.at.x, at.y - b.at.y) <= b.radius) return &b;
    return nullptr;
}

bool SheetCanvas::onPartsList(const QPointF& screen) {
    const auto* d = drawn();
    if (!d || !d->partsList) return false;
    const auto at = toSheet(screen);
    const auto& b = d->partsList->box;
    return at.x >= b.min.x && at.x <= b.max.x && at.y >= b.min.y && at.y <= b.max.y;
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
    // A sheet for one of an assembly's parts: its steps are in the part.
    const auto* sheet = sheetData();
    if (!step && sheet && sheet->part && doc) {
        if (const auto* part = doc->findPart(*sheet->part); part && ui)
            ui->showMessage(tr("This size is %1's: open %1 and change its steps there, and this drawing "
                               "follows.")
                                .arg(QString::fromStdString(part->name())));
        return;
    }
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

void SheetCanvas::setSectionTool(bool on) {
    sectionTool_ = on;
    cutDraft_.reset();
    if (on && sizeTool_) setSizeTool(false);
    setMouseTracking(on);
    if (on) {
        setFocus();
        pickSize({});
        if (auto* ui = ctx_.service<ui::UiRegistry>())
            ui->showMessage(tr("Section: drag across a view where you want to cut it. Esc stops."));
    }
    ctx_.publish(plugin::ActionsChanged{});
    update();
}

void SheetCanvas::placeSection(const QPointF& screen) {
    const auto* d = drawn();
    const auto* sheet = sheetData();
    auto* ui = ctx_.service<ui::UiRegistry>();
    if (!cutDraft_ || !d || !sheet) return;
    const model::DrawnView* v = nullptr;
    for (const auto& view : d->views)
        if (view.id == cutDraft_->view) v = &view;
    if (!v) return;
    // The way it looks, on the paper and on the model: toward the click.
    const auto at = toSheet(screen);
    const bool across = cutDraft_->across;
    const double sign = (across ? at.y : at.x) >= cutDraft_->at ? 1 : -1;
    const auto dir = model::viewDirection(v->side);
    const kernel::Vec3 right{dir.look.y * dir.up.z - dir.look.z * dir.up.y,
                             dir.look.z * dir.up.x - dir.look.x * dir.up.z,
                             dir.look.x * dir.up.y - dir.look.y * dir.up.x};
    const kernel::Vec3 axis = across ? dir.up : right;
    const kernel::Vec3 sight{sign * axis.x, sign * axis.y, sign * axis.z};
    std::optional<model::ViewSide> side;
    for (const auto candidate : {model::ViewSide::Front, model::ViewSide::Back, model::ViewSide::Left,
                                 model::ViewSide::Right, model::ViewSide::Top, model::ViewSide::Bottom}) {
        const auto look = model::viewDirection(candidate).look;
        if (std::abs(look.x - sight.x) < 1e-9 && std::abs(look.y - sight.y) < 1e-9 &&
            std::abs(look.z - sight.z) < 1e-9)
            side = candidate;
    }
    if (!side) return;
    // Where it cuts, on the model's axis the section looks along.
    const double s = v->scale.factor();
    const double onPaper = across ? (cutDraft_->at - v->origin.y) / s : (cutDraft_->at - v->origin.x) / s;
    const double k = std::abs(axis.x) > 0.5 ? axis.x : std::abs(axis.y) > 0.5 ? axis.y : axis.z;  // +1 or -1
    const double cut = std::round(onPaper / k * 100) / 100;
    auto& docs = ctx_.documents();
    const DocId file = docs.activeDesign();
    cutDraft_.reset();
    const auto problems = docs.run(file, "drawing.add_section",
                                   {{"sheet", sheet->name},
                                    {"from", v->name},
                                    {"side", std::string(model::sideName(*side))},
                                    {"cut_at", QString::number(cut == 0 ? 0.0 : cut, 'f', 2).toStdString()}});
    if (!problems.empty()) {
        if (ui) ui->showProblems(problems);
        update();
        return;
    }
    setSectionTool(false);
    redraw();
    if (const auto* now = sheetData(); now && !now->views.empty()) {
        pickView(now->views.back().id);
        if (ui)
            ui->showMessage(tr("Added %1. Change where it's cut in the side column.")
                                .arg(QString::fromStdString(now->views.back().name)));
    }
}

void SheetCanvas::setSizeTool(bool on) {
    sizeTool_ = on;
    if (on && sectionTool_) setSectionTool(false);
    sizePicks_.clear();
    hover_.reset();
    setMouseTracking(on);
    if (on) {
        setFocus();
        pickSize({});
        pickView({});
        if (auto* ui = ctx_.service<ui::UiRegistry>())
            ui->showMessage(
                tr("Size: click one or two lines on a view, then click where the size goes. "
                   "Esc stops."));
    }
    ctx_.publish(plugin::ActionsChanged{});
    update();
}

std::optional<EdgePick> SheetCanvas::lineAt(const QPointF& screen) {
    const auto* d = drawn();
    if (!d) return std::nullopt;
    const auto at = toSheet(screen);
    const double near = std::max(kNear, 4 / zoom_);
    for (auto v = d->views.rbegin(); v != d->views.rend(); ++v) {
        const kernel::ViewLine* hit = nullptr;
        double best = near;
        for (const auto* list : {&v->visible, &v->hidden})
            for (const auto& l : *list) {
                if (l.edge < 0) continue;  // a round side's outline: not an edge
                const double gap = distance(at, l.curve);
                if (gap <= best) {
                    best = gap;
                    hit = &l;
                }
            }
        if (!hit) continue;
        // The whole edge: its visible and hidden parts together.
        EdgePick pick{v->id, hit->shape, hit->edge, hit->curve};
        if (std::holds_alternative<kernel::Line2>(hit->curve)) {
            std::vector<kernel::Point2> ends;
            for (const auto* list : {&v->visible, &v->hidden})
                for (const auto& l : *list)
                    if (l.shape == hit->shape && l.edge == hit->edge)
                        if (const auto* line = std::get_if<kernel::Line2>(&l.curve)) {
                            ends.push_back(line->start);
                            ends.push_back(line->end);
                        }
            kernel::Line2 whole = std::get<kernel::Line2>(hit->curve);
            double far = -1;
            for (const auto& p : ends)
                for (const auto& q : ends)
                    if (const double gap = std::hypot(q.x - p.x, q.y - p.y); gap > far) {
                        far = gap;
                        whole = {p, q};
                    }
            pick.curve = whole;
        }
        return pick;
    }
    return std::nullopt;
}

void SheetCanvas::sizeClick(const QPointF& screen) {
    const auto line = lineAt(screen);
    // An Iso view's lengths aren't their true size: sizes don't go there.
    if (const auto* view = line && sheetData() ? sheetData()->findView(line->view) : nullptr;
        view && view->side == model::ViewSide::Iso) {
        if (auto* ui = ctx_.service<ui::UiRegistry>())
            ui->showMessage(
                tr("Sizes go on views that look straight at the part, like Front: an Iso view's "
                   "lengths aren't their true size."));
        return;
    }
    const auto same = [&](const EdgePick& p) {
        return line && p.shape == line->shape && p.edge == line->edge;
    };
    if (line && (sizePicks_.size() < 2 || !(line->view == sizePicks_[0].view))) {
        if (!sizePicks_.empty() && !(line->view == sizePicks_[0].view)) sizePicks_.clear();
        // Clicking a picked line again lets go of it.
        if (const auto it = std::find_if(sizePicks_.begin(), sizePicks_.end(), same); it != sizePicks_.end())
            sizePicks_.erase(it);
        else
            sizePicks_.push_back(*line);
        update();
        return;
    }
    if (!sizePicks_.empty()) placeSize(screen);
}

void SheetCanvas::placeSize(const QPointF& screen) {
    const auto at = toSheet(screen);
    const auto kind = sizeKind(sizePicks_, at);
    const auto* d = drawn();
    const auto* sheet = sheetData();
    auto& docs = ctx_.documents();
    const DocId file = docs.activeDesign();
    const auto* report = docs.lastRebuild(file);
    // A sheet for one of an assembly's parts: its bodies were built as the part.
    if (report && sheet && sheet->part) report = report->part(*sheet->part);
    auto* ui = ctx_.service<ui::UiRegistry>();
    const auto say = [&](const QString& text) {
        if (ui) ui->showMessage(text);
    };
    if (!kind || !d || !sheet || !report) return;
    const model::DrawnView* v = nullptr;
    for (const auto& view : d->views)
        if (view.id == sizePicks_[0].view) v = &view;
    if (!v) return;
    // The edges, by name, on their body.
    const int shape = sizePicks_[0].shape;
    for (const auto& p : sizePicks_)
        if (p.shape != shape) {
            sizePicks_.clear();
            say(tr("Those lines are on two different bodies. Pick lines of one body for a size."));
            update();
            return;
        }
    if (shape < 0 || static_cast<std::size_t>(shape) >= d->bodies.size()) return;
    const FeatureId body = d->bodies[static_cast<std::size_t>(shape)];
    const auto* built = report->result(body);
    if (!built || !built->names) return;
    std::vector<model::GeometryRef> edges;
    for (const auto& p : sizePicks_)
        edges.push_back(model::referTo(*built->names, kernel::TopoKind::Edge, p.edge));
    model::Args args{{"sheet", sheet->name},
                     {"view", v->name},
                     {"kind", std::string(model::pickedKindName(*kind))},
                     {"body", body},
                     {"edges", edges}};
    // Where it goes: a length's dimension line past the view's lines (as
    // moveSize() works it out), or the others' number where the click was.
    if (*kind == model::PickedKind::Horizontal || *kind == model::PickedKind::Vertical) {
        const bool flat = *kind == model::PickedKind::Horizontal;
        const double now = flat ? at.y : at.x;
        const double middle = flat ? v->at.y : v->at.x, half = (flat ? v->size.y : v->size.x) / 2;
        double out = now >= middle ? now - (middle + half) : now - (middle - half);
        if (std::abs(out) < 3) out = now >= middle ? 3 : -3;
        args["out"] = out;
    } else {
        args["bend"] = sketch::Point2{at.x - v->at.x, at.y - v->at.y};
    }
    sizePicks_.clear();
    const auto problems = docs.run(file, "drawing.add_size", args);
    if (!problems.empty()) {
        if (ui) ui->showProblems(problems);
        update();
        return;
    }
    // If it can't measure those lines on this view, take it back and say why.
    const auto* doc = docs.find(file);
    const auto* now = doc ? doc->drawings().findSheet(sheet_) : nullptr;
    const std::string name = now && !now->picked.empty() ? now->picked.back().name : std::string();
    redraw();
    Diagnostics why;
    if (const auto* again = drawn())
        for (const auto& issue : again->issues)
            if (issue.code == "drawing.size_picked" && issue.message.rfind(name + " on ", 0) == 0)
                why.push_back(issue);
    if (!why.empty()) {
        docs.undo(file);
        redraw();
        if (ui) ui->showProblems(why);
        return;
    }
    say(tr("Added %1. Pick lines for another size, or press Esc to stop.").arg(QString::fromStdString(name)));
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
    // Fitting needs the sheet laid out; while it's hidden that waits until it shows.
    refit_ = !isVisible();
    if (refit_) return;
    const auto* d = drawn();
    if (!d || d->size.x <= 0 || d->size.y <= 0) return;
    zoom_ =
        std::max(0.05, std::min((width() - 2 * kMargin) / d->size.x, (height() - 2 * kMargin) / d->size.y));
    origin_ = {(width() - d->size.x * zoom_) / 2, (height() - d->size.y * zoom_) / 2};
    update();
}

void SheetCanvas::resizeEvent(QResizeEvent*) {
    if (fitted_ && isVisible()) fit();
}

void SheetCanvas::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if (refit_) fit();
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

    // The Size tool: the picked lines, the line under the mouse, and what the
    // size will be next to the mouse.
    if (sizeTool_) {
        const auto stroke = [&](const kernel::Curve2& curve, const QColor& color, double mm) {
            p.setPen(QPen(color, std::max(2.0, mm * zoom_), Qt::SolidLine, Qt::RoundCap));
            for (const auto& line : piecesOf(curve)) p.drawLine(toScreen(line.start), toScreen(line.end));
        };
        if (hover_) stroke(hover_->curve, QColor(0xf2, 0x99, 0x4a), 0.6);
        for (const auto& pick : sizePicks_) {
            stroke(pick.curve, QColor(0x2f, 0x80, 0xed), 0.6);
            if (const auto c = centerOf(pick.curve)) {
                const QPointF at = toScreen(*c);
                p.setBrush(QColor(0x2f, 0x80, 0xed));
                p.drawEllipse(at, 3, 3);
                p.setBrush(Qt::NoBrush);
            }
        }
        if (const auto kind = sizeKind(sizePicks_, toSheet(mouseAt_)); kind && !hover_) {
            const QString text = kindText(*kind);
            QFont font = p.font();
            const QRectF box = QFontMetricsF(font).boundingRect(text).adjusted(-4, -2, 4, 2);
            const QRectF where = box.translated(mouseAt_ + QPointF(14, 18) - box.topLeft());
            p.setPen(QColor(0x2f, 0x80, 0xed));
            p.setBrush(QColor(255, 255, 255, 230));
            p.drawRoundedRect(where, 3, 3);
            p.drawText(where, Qt::AlignCenter, text);
            p.setBrush(Qt::NoBrush);
        }
    }

    // The Section tool's cutting line: across its view, 3 mm past its lines,
    // with thick ends, and once it's drawn, arrows toward the mouse's side.
    if (sectionTool_ && cutDraft_)
        for (const auto& v : d->views) {
            if (v.id != cutDraft_->view) continue;
            const bool across = cutDraft_->across;
            const kernel::Point2 a = across ? kernel::Point2{v.at.x - v.size.x / 2 - 3, cutDraft_->at}
                                            : kernel::Point2{cutDraft_->at, v.at.y - v.size.y / 2 - 3};
            const kernel::Point2 b = across ? kernel::Point2{v.at.x + v.size.x / 2 + 3, cutDraft_->at}
                                            : kernel::Point2{cutDraft_->at, v.at.y + v.size.y / 2 + 3};
            const QColor blue(0x2f, 0x80, 0xed);
            QPen chain(blue, std::max(1.0, 0.35 * zoom_), Qt::DashDotLine);
            p.setPen(chain);
            p.drawLine(toScreen(a), toScreen(b));
            p.setPen(QPen(blue, std::max(2.5, 0.7 * zoom_), Qt::SolidLine, Qt::FlatCap));
            const kernel::Point2 t{across ? 5.0 : 0.0, across ? 0.0 : 5.0};
            p.drawLine(toScreen(a), toScreen({a.x + t.x, a.y + t.y}));
            p.drawLine(toScreen(b), toScreen({b.x - t.x, b.y - t.y}));
            if (cutDraft_->snapped) {
                p.setBrush(blue);
                const kernel::Point2 mid{(a.x + b.x) / 2, (a.y + b.y) / 2};
                p.drawEllipse(toScreen(mid), 3, 3);
                p.setBrush(Qt::NoBrush);
            }
            if (cutDraft_->drawn) {
                const auto m = toSheet(mouseAt_);
                const double sign = (across ? m.y : m.x) >= cutDraft_->at ? 1 : -1;
                const kernel::Point2 w{across ? 0.0 : sign, across ? sign : 0.0};
                for (const auto& e : {a, b}) {
                    const kernel::Point2 tip{e.x + 8 * w.x, e.y + 8 * w.y};
                    p.drawLine(toScreen(e), toScreen({e.x + 4 * w.x, e.y + 4 * w.y}));
                    QPainterPath head;
                    const kernel::Point2 back{e.x + 4 * w.x, e.y + 4 * w.y};
                    head.moveTo(toScreen(tip));
                    head.lineTo(toScreen({back.x - 0.7 * w.y, back.y + 0.7 * w.x}));
                    head.lineTo(toScreen({back.x + 0.7 * w.y, back.y - 0.7 * w.x}));
                    head.closeSubpath();
                    p.fillPath(head, blue);
                }
            }
        }

    // A balloon or the parts list being dragged, in blue, where it's going.
    const QColor blue(0x2f, 0x80, 0xed);
    if (drag_ == Drag::Balloon && moved_)
        for (const auto& v : d->views)
            for (const auto& b : v.balloons) {
                if (!(b.part == dragBalloon_)) continue;
                const kernel::Point2 at{b.at.x + dragBy_.x, b.at.y + dragBy_.y};
                p.setPen(QPen(blue, std::max(1.5, 0.35 * zoom_)));
                p.setBrush(Qt::NoBrush);
                const QPointF mid = toScreen(at);
                p.drawEllipse(mid, b.radius * zoom_, b.radius * zoom_);
                const double dx = at.x - b.on.x, dy = at.y - b.on.y, len = std::hypot(dx, dy);
                if (len > b.radius)
                    p.drawLine(toScreen(b.on),
                               toScreen({at.x - dx / len * b.radius, at.y - dy / len * b.radius}));
            }
    if (drag_ == Drag::Table && moved_ && d->partsList) {
        const auto& box = d->partsList->box;
        p.setPen(QPen(blue, 1.5, Qt::DashLine));
        p.setBrush(QColor(0x2f, 0x80, 0xed, 24));
        p.drawRect(QRectF(toScreen({box.min.x + dragBy_.x, box.max.y + dragBy_.y}),
                          toScreen({box.max.x + dragBy_.x, box.min.y + dragBy_.y})));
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
    if (event->button() == Qt::LeftButton && sectionTool_) {
        auto* ui = ctx_.service<ui::UiRegistry>();
        // The line is drawn: this click picks the side to look toward.
        if (cutDraft_ && cutDraft_->drawn) {
            drag_ = Drag::None;
            placeSection(event->position());
            return;
        }
        const auto* v = viewAt(event->position());
        const auto* view = v && sheetData() ? sheetData()->findView(v->id) : nullptr;
        if (view && (view->side == model::ViewSide::Iso || view->section)) {
            if (ui)
                ui->showMessage(view->section ? tr("Cut across a view of the whole part, not a section.")
                                              : tr("Cut across a view that looks straight at the part, like "
                                                   "Front, not an Iso view."));
            drag_ = Drag::None;
            return;
        }
        if (view) {
            const auto at = toSheet(event->position());
            bool snapped = false;
            cutDraft_ = CutDraft{v->id, true, snapCut(*v, true, at.y, snapped), snapped, false};
            drag_ = Drag::Cut;
            update();
            return;
        }
    }
    if (event->button() == Qt::LeftButton && sizeTool_ &&
        (!sizePicks_.empty() || lineAt(event->position()))) {
        drag_ = Drag::None;
        sizeClick(event->position());
        return;
    }
    if (event->button() == Qt::LeftButton && !sizeTool_ && !sectionTool_) {
        if (const auto* b = balloonAt(event->position())) {
            dragBalloon_ = b->part;
            drag_ = Drag::Balloon;
            return;
        }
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
        if (onPartsList(event->position())) {
            drag_ = Drag::Table;
            return;
        }
    }
    drag_ = Drag::Pan;
    setCursor(Qt::ClosedHandCursor);
}

void SheetCanvas::mouseMoveEvent(QMouseEvent* event) {
    mouseAt_ = event->position();
    if (sizeTool_ && drag_ == Drag::None) {
        hover_ = lineAt(mouseAt_);
        update();
        return;
    }
    if (sectionTool_ && drag_ == Drag::None) {
        update();  // the arrows follow the mouse, once the line is drawn
        return;
    }
    if (drag_ == Drag::Cut && cutDraft_) {
        // Across or up the paper, whichever way the drag goes most, through where it started.
        const QPointF by = event->position() - pressAt_;
        if (by.manhattanLength() > 3) moved_ = true;
        const bool across = std::abs(by.x()) >= std::abs(by.y());
        const auto start = toSheet(pressAt_);
        if (const auto* d = drawn())
            for (const auto& v : d->views)
                if (v.id == cutDraft_->view) {
                    bool snapped = false;
                    cutDraft_->across = across;
                    cutDraft_->at = snapCut(v, across, across ? start.y : start.x, snapped);
                    cutDraft_->snapped = snapped;
                }
        update();
        return;
    }
    const QPointF delta = event->position() - lastAt_;
    lastAt_ = event->position();
    if ((event->position() - pressAt_).manhattanLength() > 3) moved_ = true;
    if (drag_ == Drag::Pan) {
        origin_ += delta;
        fitted_ = false;
        update();
    } else if (drag_ == Drag::Size || drag_ == Drag::Balloon || drag_ == Drag::Table) {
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
    if (was == Drag::Cut && cutDraft_) {
        auto* ui = ctx_.service<ui::UiRegistry>();
        if (!moved_) {
            cutDraft_.reset();
            if (ui) ui->showMessage(tr("Drag across the view, along where you want to cut it."));
        } else {
            cutDraft_->drawn = true;
            if (ui)
                ui->showMessage(
                    tr("Now click the side of the line you want to look toward. Esc starts again."));
        }
        update();
        return;
    }
    if (was == Drag::Size && moved_) {
        moveSize();
        return;
    }
    if (was == Drag::Balloon && moved_) {
        moveBalloon();
        return;
    }
    if (was == Drag::Table && moved_) {
        movePartsList();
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

void SheetCanvas::moveBalloon() {
    const auto* d = drawn();
    const auto* sheet = sheetData();
    const auto* doc = ctx_.documents().find(ctx_.documents().activeDesign());
    const auto by = dragBy_;
    dragBy_ = {};
    if (!d || !sheet || !doc) return;
    for (const auto& v : d->views)
        for (const auto& b : v.balloons) {
            if (!(b.part == dragBalloon_)) continue;
            const auto* part = doc->findPart(b.part);
            if (!part) return;
            // Where its circle goes, from its view's middle, so it moves with the view.
            const sketch::Point2 at{b.at.x + by.x - v.at.x, b.at.y + by.y - v.at.y};
            auto& docs = ctx_.documents();
            const auto problems = docs.run(docs.activeDesign(), "drawing.move_balloon",
                                           {{"sheet", sheet->name}, {"part", part->name()}, {"at", at}});
            if (!problems.empty())
                if (auto* ui = ctx_.service<ui::UiRegistry>()) ui->showProblems(problems);
            update();
            return;
        }
}

void SheetCanvas::movePartsList() {
    const auto* d = drawn();
    const auto* sheet = sheetData();
    const auto by = dragBy_;
    dragBy_ = {};
    if (!d || !d->partsList || !sheet) return;
    const auto& box = d->partsList->box;
    const sketch::Point2 at{box.min.x + by.x, box.min.y + by.y};
    auto& docs = ctx_.documents();
    const auto problems =
        docs.run(docs.activeDesign(), "drawing.move_parts_list", {{"sheet", sheet->name}, {"at", at}});
    if (!problems.empty())
        if (auto* ui = ctx_.service<ui::UiRegistry>()) ui->showProblems(problems);
    update();
}

void SheetCanvas::putBack(const QPointF& screen) {
    const auto* sheet = sheetData();
    const auto* doc = ctx_.documents().find(ctx_.documents().activeDesign());
    if (!sheet || !doc) return;
    auto& docs = ctx_.documents();
    Diagnostics problems;
    if (const auto* b = balloonAt(screen)) {
        if (!b->moved) return;
        if (const auto* part = doc->findPart(b->part))
            problems = docs.run(docs.activeDesign(), "drawing.move_balloon",
                                {{"sheet", sheet->name}, {"part", part->name()}});
    } else if (drawn() && drawn()->partsList && drawn()->partsList->moved) {
        problems = docs.run(docs.activeDesign(), "drawing.move_parts_list", {{"sheet", sheet->name}});
    }
    if (!problems.empty())
        if (auto* ui = ctx_.service<ui::UiRegistry>()) ui->showProblems(problems);
    update();
}

void SheetCanvas::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Escape && sectionTool_) {
        if (cutDraft_) {
            cutDraft_.reset();
            update();
        } else {
            setSectionTool(false);
        }
        return;
    }
    if (event->key() == Qt::Key_Escape && sizeTool_) {
        if (!sizePicks_.empty()) {
            sizePicks_.clear();
            update();
        } else {
            setSizeTool(false);
        }
        return;
    }
    QWidget::keyPressEvent(event);
}

void SheetCanvas::mouseDoubleClickEvent(QMouseEvent* event) {
    if (sizeTool_ || sectionTool_) {
        mousePressEvent(event);  // a second click, quickly: picks or places as a click does
        return;
    }
    // A balloon or the parts list the student dragged: back where it goes by itself.
    if (balloonAt(event->position()) || onPartsList(event->position())) {
        putBack(event->position());
        return;
    }
    if (const auto* size = sizeAt(event->position())) {
        openStep(*size);
        return;
    }
    if (!viewAt(event->position())) fit();
}

}  // namespace sb::plugins
