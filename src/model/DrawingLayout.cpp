#include "sb/model/DrawingLayout.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>

#include "sb/kernel/Placement.h"
#include "sb/model/Document.h"

namespace sb::model {

namespace {

// What a view is before it's placed: its lines at 1:1 around the model's 0, 0, 0,
// and the box around them.
struct Unplaced {
    const DrawingView* view = nullptr;
    std::size_t base = 0;   // the base view it's made from, in the sheet's list (itself if a base)
    kernel::Point2 cell{};  // where it is around its base view: 0, 0 for the base itself
    std::optional<kernel::Point2>
        lineUp;  // for a projected view: {1, 0} beside its base, {0, 1} above or below
    DrawingScale scale{};
    bool ownScale = false;  // its base view has a scale of its own (not the sheet's)
    kernel::ProjectedView lines;
    kernel::Point2 lo{}, hi{};  // the box around its lines (mm, 1:1)
    kernel::Point2 at{};        // where its middle goes on the sheet, once placed
};

kernel::Point2 middle(const Unplaced& u) {
    return {(u.lo.x + u.hi.x) / 2, (u.lo.y + u.hi.y) / 2};
}

// The box around a view's lines (mm, 1:1): each line's ends, and the furthest
// points of its arcs and circles.
void box(Unplaced& u) {
    bool any = false;
    const auto grow = [&](double x, double y) {
        if (!any) {
            u.lo = u.hi = {x, y};
            any = true;
            return;
        }
        u.lo = {std::min(u.lo.x, x), std::min(u.lo.y, y)};
        u.hi = {std::max(u.hi.x, x), std::max(u.hi.y, y)};
    };
    const auto arc = [&](const kernel::Point2& c, double r, double a0, double a1) {
        grow(c.x + r * std::cos(a0), c.y + r * std::sin(a0));
        grow(c.x + r * std::cos(a1), c.y + r * std::sin(a1));
        for (int q = -4; q <= 8; ++q) {  // each quarter turn it passes: 0, 90, 180, 270 degrees
            const double a = q * std::acos(0.0);
            if (a > a0 && a < a1) grow(c.x + r * std::cos(a), c.y + r * std::sin(a));
        }
    };
    for (const auto* list : {&u.lines.visible, &u.lines.hidden}) {
        for (const auto& l : *list) {
            if (const auto* s = std::get_if<kernel::Line2>(&l.curve)) {
                grow(s->start.x, s->start.y);
                grow(s->end.x, s->end.y);
            } else if (const auto* a = std::get_if<kernel::Arc2>(&l.curve)) {
                arc(a->center, a->radius, a->startAngle, a->endAngle);
            } else if (const auto* c = std::get_if<kernel::Circle2>(&l.curve)) {
                arc(c->center, c->radius, 0, 4 * std::acos(0.0));
            } else {
                for (const auto& p : std::get<kernel::Polyline2>(l.curve).points) grow(p.x, p.y);
            }
        }
    }
}

// A line moved onto the sheet: scaled by s about `from` (1:1), with `from` put at `to`.
kernel::ViewLine placed(kernel::ViewLine l, double s, const kernel::Point2& from, const kernel::Point2& to) {
    const auto move = [&](const kernel::Point2& p) {
        return kernel::Point2{to.x + s * (p.x - from.x), to.y + s * (p.y - from.y)};
    };
    if (auto* line = std::get_if<kernel::Line2>(&l.curve)) {
        line->start = move(line->start);
        line->end = move(line->end);
    } else if (auto* a = std::get_if<kernel::Arc2>(&l.curve)) {
        a->center = move(a->center);
        a->radius *= s;
    } else if (auto* c = std::get_if<kernel::Circle2>(&l.curve)) {
        c->center = move(c->center);
        c->radius *= s;
    } else {
        for (auto& p : std::get<kernel::Polyline2>(l.curve).points) p = move(p);
    }
    return l;
}

// The shapes a sheet shows, and their names: a part's finished bodies, or each
// body of each component of an assembly, where it's placed.
void shapesOf(const Document& doc, const RebuildReport& report, kernel::IKernel& kernel,
              std::vector<kernel::ShapeHandle>& shapes, std::vector<std::string>& names) {
    if (doc.kind() == DocKind::Assembly) {
        for (const auto& c : doc.components()) {
            const auto* built = report.part(c.part);
            if (!built) continue;
            const auto* where = report.placementOf(c.id);
            const auto motion = kernel::toMotion(where ? *where : c.placement);
            for (const auto& body : built->bodies()) {
                const auto* r = built->result(body);
                if (!r || !r->shape.valid()) continue;
                auto moved = kernel.transform(r->shape, motion);
                if (!moved.ok()) continue;
                shapes.push_back(moved.shape);
                names.push_back(c.name);
            }
        }
        return;
    }
    for (const auto& body : report.bodies()) {
        const auto* r = report.result(body);
        if (!r || !r->shape.valid()) continue;
        shapes.push_back(r->shape);
        const auto* f = doc.find(body);
        names.push_back(f ? f->name() : std::string());
    }
}

// Where each column (or row) of a group of views goes, from its views' widths
// (or heights) on the paper: column 0, the base view's, at 0, the others kViewGap
// apart. Gives each column's middle, and the group's two ends.
struct Spread {
    std::map<int, double> middle;
    double lo = 0, hi = 0;
};

Spread spread(const std::map<int, double>& widths) {
    Spread out;
    if (widths.empty()) return out;
    const auto widthAt = [&](int c) {
        const auto it = widths.find(c);
        return it == widths.end() ? 0.0 : it->second;
    };
    const int first = widths.begin()->first, last = widths.rbegin()->first;
    out.middle[0] = 0;
    for (int c = 1; c <= last; ++c)
        out.middle[c] = out.middle[c - 1] + widthAt(c - 1) / 2 + kViewGap + widthAt(c) / 2;
    for (int c = -1; c >= first; --c)
        out.middle[c] = out.middle[c + 1] - widthAt(c + 1) / 2 - kViewGap - widthAt(c) / 2;
    out.lo = out.middle[first] - widthAt(first) / 2;
    out.hi = out.middle[last] + widthAt(last) / 2;
    return out;
}

// One base view with the views made from it, placed together.
struct Group {
    std::vector<std::size_t> members;  // in the sheet's order; the base view first
    Spread columns, rows;
};

// Places a group's views around its base view at 0, 0 (each view's middle), at
// the scales they'd be drawn at with `sheetScale`.
Group arrange(std::vector<Unplaced>& views, std::size_t base, const DrawingScale& sheetScale) {
    Group g;
    std::map<int, double> widths, heights;
    for (std::size_t i = 0; i < views.size(); ++i) {
        if (views[i].base != base) continue;
        g.members.push_back(i);
        const auto& u = views[i];
        const double s = (u.ownScale ? u.scale : sheetScale).factor();
        const int c = static_cast<int>(u.cell.x), r = static_cast<int>(u.cell.y);
        widths[c] = std::max(widths[c], s * (u.hi.x - u.lo.x));
        heights[r] = std::max(heights[r], s * (u.hi.y - u.lo.y));
    }
    g.columns = spread(widths);
    g.rows = spread(heights);
    for (auto i : g.members) {
        auto& u = views[i];
        u.at = {g.columns.middle[static_cast<int>(u.cell.x)], g.rows.middle[static_cast<int>(u.cell.y)]};
    }
    return g;
}

}  // namespace

DrawnSheet drawSheet(const Document& doc, const RebuildReport& report, kernel::IKernel& kernel,
                     const Sheet& sheet) {
    DrawnSheet out;
    out.id = sheet.id;
    out.name = sheet.name;
    out.size = sheetSize(sheet);
    out.projection = doc.drawings().projection.value_or(drawingDefaults().projection);
    out.border = {{kSheetMargin, kSheetMargin}, {out.size.x - kSheetMargin, out.size.y - kSheetMargin}};
    out.titleBlock = {{out.border.max.x - kTitleBlockWidth, out.border.min.y},
                      {out.border.max.x, out.border.min.y + kTitleBlockHeight}};
    out.area = {{out.border.min.x, out.titleBlock.max.y}, out.border.max};
    std::vector<std::string> materials;
    if (doc.kind() == DocKind::Part)
        for (const auto& body : report.bodies()) materials.push_back(doc.materialOf(body).name);
    out.title = titleShown(doc, materials, sheet.title);

    std::vector<kernel::ShapeHandle> shapes;
    shapesOf(doc, report, kernel, shapes, out.shapes);

    // Each view's lines at 1:1, and where it sits around its base view.
    std::vector<Unplaced> views(sheet.views.size());
    for (std::size_t i = 0; i < sheet.views.size(); ++i) {
        const auto& v = sheet.views[i];
        auto& u = views[i];
        u.view = &v;
        u.base = i;
        if (!v.from.isNil()) {
            for (std::size_t b = 0; b < i; ++b) {
                if (sheet.views[b].id != v.from) continue;
                const auto place = projectedPlace(sheet.views[b].side, v.side, out.projection);
                const auto offset = place.value_or(kernel::Point2{1, 1});
                u.base = views[b].base;
                u.cell = {views[b].cell.x + offset.x, views[b].cell.y + offset.y};
                if (offset.x == 0 || offset.y == 0)
                    u.lineUp = kernel::Point2{offset.x != 0 ? 1.0 : 0.0, offset.y != 0 ? 1.0 : 0.0};
                break;
            }
        }
        const auto& root = sheet.views[u.base];
        u.ownScale = root.scale.has_value();
        u.scale = root.scale.value_or(DrawingScale{});
        if (shapes.empty()) continue;
        kernel::ProjectOptions options;
        options.hidden = v.hidden;
        options.smooth = v.smooth;
        u.lines = kernel.project(shapes, viewDirection(v.side), options);
        if (!u.lines.ok()) {
            out.issues.push_back(
                {"drawing.view_failed",
                 Severity::Warning,
                 v.name + " on " + sheet.name + " couldn't be drawn: " +
                     (u.lines.issues.empty() ? std::string() : u.lines.issues.front().message),
                 {}});
            u.lines = {};
            continue;
        }
        box(u);
    }

    // The base views placed by themselves, each with its group, side by side.
    std::vector<std::size_t> loose;
    for (std::size_t i = 0; i < views.size(); ++i)
        if (views[i].base == i && !sheet.views[i].at) loose.push_back(i);
    const auto fits = [&](const DrawingScale& s) {
        double width = 0, height = 0;
        for (std::size_t n = 0; n < loose.size(); ++n) {
            const auto g = arrange(views, loose[n], s);
            width += (n ? kViewGap : 0) + (g.columns.hi - g.columns.lo);
            height = std::max(height, g.rows.hi - g.rows.lo);
        }
        const auto room = out.area.size();
        return width <= room.x - 2 * kViewGap + 1e-9 && height <= room.y - 2 * kViewGap + 1e-9;
    };
    if (sheet.scale) {
        out.scale = *sheet.scale;
    } else {
        out.scalePicked = true;
        out.scale = scales().back();
        for (const auto& s : scales()) {
            if (fits(s)) {
                out.scale = s;
                break;
            }
        }
    }
    if (!fits(out.scale))
        out.issues.push_back(
            {"drawing.too_big",
             Severity::Warning,
             "The views on " + sheet.name + " don't fit at " + scaleText(out.scale) +
                 ". Pick a smaller scale, bigger paper, or move some views to another sheet.",
             {}});
    for (auto& u : views)
        if (!u.ownScale) u.scale = out.scale;

    // Groups placed by themselves: side by side, the row in the middle of the area.
    {
        std::vector<Group> groups;
        double width = 0;
        for (std::size_t n = 0; n < loose.size(); ++n) {
            groups.push_back(arrange(views, loose[n], out.scale));
            width += (n ? kViewGap : 0) + (groups.back().columns.hi - groups.back().columns.lo);
        }
        const double midY = (out.area.min.y + out.area.max.y) / 2;
        double x = (out.area.min.x + out.area.max.x) / 2 - width / 2;
        for (const auto& g : groups) {
            const double dx = x - g.columns.lo, dy = midY - (g.rows.lo + g.rows.hi) / 2;
            for (auto i : g.members) views[i].at = {views[i].at.x + dx, views[i].at.y + dy};
            x += (g.columns.hi - g.columns.lo) + kViewGap;
        }
    }
    // Groups whose base view the student put somewhere: around it.
    for (std::size_t i = 0; i < views.size(); ++i) {
        if (views[i].base != i || !sheet.views[i].at) continue;
        const auto g = arrange(views, i, out.scale);
        const auto at = *sheet.views[i].at;
        for (auto m : g.members) views[m].at = {views[m].at.x + at.x, views[m].at.y + at.y};
    }
    // Projected views the student moved: there, but still lined up with their base views.
    for (std::size_t i = 0; i < views.size(); ++i) {
        auto& u = views[i];
        const auto& v = sheet.views[i];
        if (!v.at || u.base == i) continue;
        u.at = *v.at;
        if (!u.lineUp) continue;
        const auto& from = views[static_cast<std::size_t>(
            std::find_if(sheet.views.begin(), sheet.views.end(),
                         [&](const DrawingView& b) { return b.id == v.from; }) -
            sheet.views.begin())];
        if (u.lineUp->x == 0) u.at.x = from.at.x;  // above or below it: the same x
        if (u.lineUp->y == 0) u.at.y = from.at.y;  // beside it: the same y
    }

    for (std::size_t i = 0; i < views.size(); ++i) {
        const auto& u = views[i];
        const auto& v = sheet.views[i];
        DrawnView d;
        d.id = v.id;
        d.name = v.name;
        d.side = v.side;
        d.scale = u.scale;
        d.at = u.at;
        d.placedByItself = !v.at;
        const double s = u.scale.factor();
        d.size = {s * (u.hi.x - u.lo.x), s * (u.hi.y - u.lo.y)};
        const auto from = middle(u);
        for (const auto& l : u.lines.visible) d.visible.push_back(placed(l, s, from, u.at));
        for (const auto& l : u.lines.hidden) d.hidden.push_back(placed(l, s, from, u.at));
        out.views.push_back(std::move(d));
    }
    return out;
}

}  // namespace sb::model
