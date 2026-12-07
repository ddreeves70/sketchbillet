#include "sb/model/DrawingLayout.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>

#include "DrawingSizes.h"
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
    kernel::Point2 lo{}, hi{};           // the box around its lines (mm, 1:1)
    kernel::Point2 at{};                 // where its middle goes on the sheet, once placed
    sizes::SizedView sized;              // for its sizes
    std::vector<sizes::Assigned> sizes;  // its sizes, before they're laid out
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
              std::vector<kernel::ShapeHandle>& shapes, std::vector<std::string>& names,
              std::vector<FeatureId>* bodies = nullptr) {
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
        if (bodies) bodies->push_back(body);
        const auto* f = doc.find(body);
        names.push_back(f ? f->name() : std::string());
    }
}

// Where each column (or row) of a group of views goes, from its views' widths
// (or heights) on the paper and how far their sizes reach past them: column 0,
// the base view's, at 0, the others far enough apart for their sizes, and at
// least kViewGap. Gives each column's middle, and the group's two ends, with
// room round it (half of kViewGap, or its sizes' and 3 mm more).
struct Column {
    double half = 0;           // half its widest view's width
    double lo = kViewGap / 2;  // the room it needs on its low side, past its lines
    double hi = kViewGap / 2;  // and on its high side
};

struct Spread {
    std::map<int, double> middle;
    double lo = 0, hi = 0;
};

Spread spread(const std::map<int, Column>& columns) {
    Spread out;
    if (columns.empty()) return out;
    const auto at = [&](int c) {
        const auto it = columns.find(c);
        return it == columns.end() ? Column{} : it->second;
    };
    const int first = columns.begin()->first, last = columns.rbegin()->first;
    out.middle[0] = 0;
    for (int c = 1; c <= last; ++c)
        out.middle[c] = out.middle[c - 1] + at(c - 1).half + at(c - 1).hi + at(c).lo + at(c).half;
    for (int c = -1; c >= first; --c)
        out.middle[c] = out.middle[c + 1] - at(c + 1).half - at(c + 1).lo - at(c).hi - at(c).half;
    out.lo = out.middle[first] - at(first).half - at(first).lo;
    out.hi = out.middle[last] + at(last).half + at(last).hi;
    return out;
}

// How far a view's name is under its lines (mm on the paper): 8 mm, or under
// its sizes there.
double labelDrop(double margin) {
    return std::max(8.0, margin + 6);
}

// The room a view needs past its lines on a side, for its sizes there
// (mm on the paper): half of kViewGap, or its sizes and 3 mm more. Below, its
// name goes under them, with 2 mm more.
double room(double margin, bool below) {
    if (below) return std::max(kViewGap / 2, labelDrop(margin) + 2);
    return margin > 0 ? std::max(kViewGap / 2, margin + 3) : kViewGap / 2;
}

// One base view with the views made from it, placed together.
struct Group {
    std::vector<std::size_t> members;  // in the sheet's order; the base view first
    Spread columns, rows;
};

// Places a group's views around its base view at 0, 0 (each view's middle), at
// the scales they'd be drawn at with `sheetScale`, with room for their sizes.
Group arrange(std::vector<Unplaced>& views, std::size_t base, const DrawingScale& sheetScale, bool marks) {
    Group g;
    std::map<int, Column> columns, rows;
    for (std::size_t i = 0; i < views.size(); ++i) {
        if (views[i].base != base) continue;
        g.members.push_back(i);
        const auto& u = views[i];
        const double s = (u.ownScale ? u.scale : sheetScale).factor();
        const auto m = sizes::layout(u.sizes, u.sized, s, marks).margin;
        const int c = static_cast<int>(u.cell.x), r = static_cast<int>(u.cell.y);
        auto& col = columns[c];
        col.half = std::max(col.half, s * (u.hi.x - u.lo.x) / 2);
        col.lo = std::max(col.lo, room(m[0], false));
        col.hi = std::max(col.hi, room(m[1], false));
        auto& row = rows[r];
        row.half = std::max(row.half, s * (u.hi.y - u.lo.y) / 2);
        row.lo = std::max(row.lo, room(m[2], true));
        row.hi = std::max(row.hi, room(m[3], false));
    }
    g.columns = spread(columns);
    g.rows = spread(rows);
    for (auto i : g.members) {
        auto& u = views[i];
        u.at = {g.columns.middle[static_cast<int>(u.cell.x)], g.rows.middle[static_cast<int>(u.cell.y)]};
    }
    return g;
}

// ---- The sheet's own lines and texts -------------------------------------------

kernel::Curve2 segment(double x0, double y0, double x1, double y1) {
    return kernel::Line2{{x0, y0}, {x1, y1}};
}

void rectangle(std::vector<SheetLine>& out, const SheetBox& b, Pen pen) {
    out.push_back({segment(b.min.x, b.min.y, b.max.x, b.min.y), pen});
    out.push_back({segment(b.max.x, b.min.y, b.max.x, b.max.y), pen});
    out.push_back({segment(b.max.x, b.max.y, b.min.x, b.max.y), pen});
    out.push_back({segment(b.min.x, b.max.y, b.min.x, b.min.y), pen});
}

// The projection symbol in a box: a cone's side (a trapezoid) and its end (two
// circles), the end on the right. In third-angle the cone's narrow end points
// at its end view; in first-angle, away from it (ISO 5456-2).
void projectionSymbol(std::vector<SheetLine>& out, const SheetBox& box, Projection projection) {
    const double big = 4, small = 2;  // the cone's radii (mm)
    const double cy = (box.min.y + box.max.y) / 2;
    const double coneLeft = box.min.x + 3, coneRight = coneLeft + 8;
    const double leftR = projection == Projection::ThirdAngle ? big : small;
    const double rightR = projection == Projection::ThirdAngle ? small : big;
    out.push_back({segment(coneLeft, cy - leftR, coneRight, cy - rightR), Pen::Thin});
    out.push_back({segment(coneRight, cy - rightR, coneRight, cy + rightR), Pen::Thin});
    out.push_back({segment(coneRight, cy + rightR, coneLeft, cy + leftR), Pen::Thin});
    out.push_back({segment(coneLeft, cy + leftR, coneLeft, cy - leftR), Pen::Thin});
    const kernel::Point2 end{coneRight + 4 + big, cy};
    out.push_back({kernel::Circle2{end, big}, Pen::Thin});
    out.push_back({kernel::Circle2{end, small}, Pen::Thin});
}

// The title block, in its box in the sheet's bottom right corner (140 x 32 mm):
//
//   +--------------------------------------------------+
//   | Title                                             |  12 mm
//   +--------------------------+-------------+---------+
//   | Material: PLA            | Scale: 1:2  | Sheet 1 |   7 mm
//   +--------------------------+-------------+ of 2    |
//   | Drawn by: Ana            | Date: ...   +---------+   7 mm
//   +--------------------------+-------------+ symbol  |
//   | Class: ...               | Teacher: .. |         |   6 mm
//   +--------------------------+-------------+---------+
//        70 mm                     45 mm       25 mm
void titleBlock(DrawnSheet& s) {
    const auto& b = s.titleBlock;
    const double x0 = b.min.x, y0 = b.min.y, x1 = b.max.x, y1 = b.max.y;
    const double xa = x0 + 70, xb = x0 + 115;
    const double rowTitle = y1 - 12, row2 = rowTitle - 7, row3 = row2 - 7;
    rectangle(s.frame, b, Pen::Thin);
    s.frame.push_back({segment(x0, rowTitle, x1, rowTitle), Pen::Thin});
    s.frame.push_back({segment(x0, row2, xb, row2), Pen::Thin});
    s.frame.push_back({segment(x0, row3, xb, row3), Pen::Thin});
    s.frame.push_back({segment(xa, rowTitle, xa, y0), Pen::Thin});
    s.frame.push_back({segment(xb, rowTitle, xb, y0), Pen::Thin});
    const double symbolTop = row2 - 2;
    s.frame.push_back({segment(xb, symbolTop, x1, symbolTop), Pen::Thin});
    projectionSymbol(s.frame, {{xb, y0}, {x1, symbolTop}}, s.projection);

    const auto text = [&](double x, double y, double h, std::string t, TextAlign a = TextAlign::Left) {
        s.texts.push_back({{x, y}, h, std::move(t), a});
    };
    const auto shown = [](const std::string& t) { return t.empty() ? std::string("-") : t; };
    const double pad = 2;
    text(x0 + pad, rowTitle + 3.5, 5, shown(s.title.title));
    text(x0 + pad, row2 + 2, 3, "Material: " + shown(s.title.material));
    text(xa + pad, row2 + 2, 3, "Scale: " + scaleText(s.scale));
    text(x0 + pad, row3 + 2, 3, "Drawn by: " + shown(s.title.drawnBy));
    text(xa + pad, row3 + 2, 3, "Date: " + shown(s.title.date));
    text(x0 + pad, y0 + 1.75, 2.5, "Class: " + shown(s.title.className));
    text(xa + pad, y0 + 1.75, 2.5, "Teacher: " + shown(s.title.teacher));
    text((xb + x1) / 2, row2 + 4, 2.5, "Sheet " + std::to_string(s.number) + " of " + std::to_string(s.count),
         TextAlign::Center);
    text((xb + x1) / 2, row2 + 0.5, 2, s.projection == Projection::ThirdAngle ? "Third angle" : "First angle",
         TextAlign::Center);
}

}  // namespace

double penWidth(Pen pen) {
    switch (pen) {
        case Pen::Visible:
            return 0.5;
        case Pen::Hidden:
        case Pen::Thin:
        case Pen::Size:
        case Pen::Center:
            return 0.25;
        case Pen::Border:
            return 0.7;
    }
    return 0.25;
}

double textWidth(const std::string& text, double height) {
    // Helvetica's letter widths (thousandths of its size), from its AFM file,
    // for letters 32 to 126, and a few more; the rest are taken as 556. Its
    // capital letters are 0.718 of its size tall.
    static constexpr int kAscii[95] = {
        278, 278, 355, 556, 556, 889, 667, 191, 333, 333, 389, 584, 278, 333,  278, 278, 556, 556, 556,
        556, 556, 556, 556, 556, 556, 556, 278, 278, 584, 584, 584, 556, 1015, 667, 667, 722, 722, 667,
        611, 778, 722, 278, 500, 667, 556, 833, 722, 778, 667, 778, 722, 667,  611, 722, 667, 944, 667,
        667, 611, 278, 278, 278, 469, 556, 333, 556, 556, 500, 556, 556, 278,  556, 556, 222, 222, 500,
        222, 833, 556, 556, 556, 556, 333, 500, 278, 556, 500, 722, 500, 500,  500, 334, 260, 334, 584};
    double units = 0;
    for (std::size_t i = 0; i < text.size();) {
        const auto c = static_cast<unsigned char>(text[i]);
        std::uint32_t cp = c;
        int more = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : 3;
        if (more) cp = c & (0x3F >> more);
        ++i;
        for (; more > 0 && i < text.size(); --more, ++i)
            cp = (cp << 6) | (static_cast<unsigned char>(text[i]) & 0x3F);
        if (cp >= 32 && cp <= 126) {
            units += kAscii[cp - 32];
        } else if (cp == 0xD8) {  // Ø
            units += 778;
        } else if (cp == 0xD7) {  // ×
            units += 584;
        } else if (cp == 0xB0) {  // °
            units += 400;
        } else {
            units += 556;
        }
    }
    return units / 1000 * height / 0.718;
}

std::string sizeName(const Document& doc, const std::string& key) {
    for (const auto& sheet : doc.drawings().sheets)
        if (const auto* p = sheet.findPicked(key)) return p->name;
    const auto slash = key.find('/');
    if (slash == std::string::npos) return key;
    const std::string first = key.substr(0, slash), second = key.substr(slash + 1);
    if (first == "overall") return "overall." + second;
    const auto id = FeatureId::parse(first);
    const auto* f = id ? doc.find(*id) : nullptr;
    if (!f) return key;
    if (const auto* sketch = dynamic_cast<const SketchFeature*>(f)) {
        for (const auto& c : sketch->sketch().constraints)
            if (c.id.toString() == second) return f->name() + "." + c.name;
        return key;
    }
    return f->name() + "." + second;
}

std::optional<std::string> sizeKey(const Document& doc, std::string_view name, std::string& why) {
    for (const auto& sheet : doc.drawings().sheets)
        for (const auto& p : sheet.picked)
            if (p.name == name) return p.key();
    const auto dot = name.rfind('.');
    if (dot == std::string_view::npos) {
        why = "There's no size called " + std::string(name) +
              ". A size is called by its step and number, like Box1.size_x, Sketch1.Length1 or overall.x, or "
              "by its own name if you picked it, like Size1 (open --sheets lists them).";
        return std::nullopt;
    }
    const std::string first(name.substr(0, dot)), second(name.substr(dot + 1));
    if (first == "overall") {
        if (second == "x" || second == "y" || second == "z") return "overall/" + second;
        why = "An overall size is overall.x, overall.y or overall.z. You wrote " + std::string(name) + ".";
        return std::nullopt;
    }
    const Feature* f = nullptr;
    for (std::size_t i = 0; i < doc.featureCount() && !f; ++i)
        if (doc.featureAt(i).name() == first) f = &doc.featureAt(i);
    if (!f) {
        why = doc.name() + " has no step called " + first + ".";
        return std::nullopt;
    }
    if (const auto* sketch = dynamic_cast<const SketchFeature*>(f)) {
        std::string names;
        for (const auto& c : sketch->sketch().constraints) {
            if (!sketch::isDimension(c.kind) || c.kind == sketch::ConstraintKind::Angle) continue;
            if (c.name == second) return f->id().toString() + "/" + c.id.toString();
            names += (names.empty() ? "" : ", ") + c.name;
        }
        why = first + " has no size called " + second + "." +
              (names.empty() ? " It has no dimensions." : " Its sizes are: " + names + ".");
        return std::nullopt;
    }
    const auto& shown = sizes::numbersShown(f->type());
    if (std::find(shown.begin(), shown.end(), second) != shown.end())
        return f->id().toString() + "/" + second;
    std::string names;
    for (const auto& n : shown) names += (names.empty() ? "" : ", ") + n;
    why = first + " has no size called " + second + "." +
          (names.empty() ? " Its numbers aren't shown on drawings." : " Its sizes are: " + names + ".");
    return std::nullopt;
}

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
    std::vector<FeatureId> bodies;
    shapesOf(doc, report, kernel, shapes, out.shapes, &bodies);
    if (doc.kind() == DocKind::Part) out.bodies = bodies;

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

    // A part's sizes, each on one of its views (not an assembly's).
    const auto axes =
        doc.kind() == DocKind::Part ? sizes::axesOf(report, bodies) : std::vector<sizes::Axis3>{};
    if (doc.kind() == DocKind::Part) {
        std::vector<sizes::SizedView> sized;
        for (std::size_t i = 0; i < views.size(); ++i) {
            auto& u = views[i];
            u.sized.direction = viewDirection(u.view->side);
            u.sized.lines = &u.lines;
            u.sized.axes = &axes;
            u.sized.lo = u.lo;
            u.sized.hi = u.hi;
            u.sized.usable =
                u.view->side != ViewSide::Iso && !(u.lines.visible.empty() && u.lines.hidden.empty());
            for (std::size_t j = 0; j < views.size(); ++j) {
                if (j == i || views[j].base != u.base) continue;
                const auto& c = views[j].cell;
                if (c.y == u.cell.y) u.sized.neighbor[c.x < u.cell.x ? 0 : 1] = true;
                if (c.x == u.cell.x) u.sized.neighbor[c.y < u.cell.y ? 2 : 3] = true;
            }
            sized.push_back(u.sized);
        }
        auto placedSizes = sizes::assign(sizes::modelSizes(doc, report, bodies), sized, doc.lengthUnit());
        for (std::size_t i = 0; i < views.size(); ++i) {
            auto& mine = placedSizes[i];
            // The student's changes: removed ones go, moved ones keep their place.
            std::erase_if(mine, [&](const sizes::Assigned& a) {
                const auto* c = sheet.findSize(a.key);
                return c && c->removed;
            });
            for (auto& a : mine) {
                a.name = sizeName(doc, a.key);
                if (sheet.names && !a.parameter.empty()) a.text = a.parameter + " = " + a.text;
            }
            // The sizes the student picked on this view.
            for (const auto& p : sheet.picked) {
                if (p.view != views[i].view->id) continue;
                auto picked = sizes::measurePicked(doc, report, bodies, p, sized[i], sheet.name,
                                                   views[i].view->name, doc.lengthUnit());
                if (picked.issue) out.issues.push_back(std::move(*picked.issue));
                if (picked.size) mine.push_back(std::move(*picked.size));
            }
            for (auto& a : mine)
                if (const auto* c = sheet.findSize(a.key)) {
                    if (a.kind == SizeKind::Length) a.out = c->out;
                    if (a.kind != SizeKind::Length) a.bend = c->bend;
                }
            views[i].sizes = std::move(mine);
        }
    } else {
        for (auto& u : views) u.sized.lines = &u.lines;
    }

    // The base views placed by themselves, each with its group, side by side.
    std::vector<std::size_t> loose;
    for (std::size_t i = 0; i < views.size(); ++i)
        if (views[i].base == i && !sheet.views[i].at) loose.push_back(i);
    const auto fits = [&](const DrawingScale& s) {
        double width = 0, height = 0;
        for (std::size_t n = 0; n < loose.size(); ++n) {
            const auto g = arrange(views, loose[n], s, sheet.centerMarks);
            width += g.columns.hi - g.columns.lo;
            height = std::max(height, g.rows.hi - g.rows.lo);
        }
        // Each group has half of kViewGap (or its sizes) round it: half of
        // kViewGap more from the border makes kViewGap.
        const auto space = out.area.size();
        return width <= space.x - kViewGap + 1e-9 && height <= space.y - kViewGap + 1e-9;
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
            groups.push_back(arrange(views, loose[n], out.scale, sheet.centerMarks));
            width += groups.back().columns.hi - groups.back().columns.lo;
        }
        const double midY = (out.area.min.y + out.area.max.y) / 2;
        double x = (out.area.min.x + out.area.max.x) / 2 - width / 2;
        for (const auto& g : groups) {
            const double dx = x - g.columns.lo, dy = midY - (g.rows.lo + g.rows.hi) / 2;
            for (auto i : g.members) views[i].at = {views[i].at.x + dx, views[i].at.y + dy};
            x += g.columns.hi - g.columns.lo;
        }
    }
    // Groups whose base view the student put somewhere: around it.
    for (std::size_t i = 0; i < views.size(); ++i) {
        if (views[i].base != i || !sheet.views[i].at) continue;
        const auto g = arrange(views, i, out.scale, sheet.centerMarks);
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

    std::vector<double> labelDrops;  // how far each view's name is under it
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
        auto laid = sizes::layout(u.sizes, u.sized, s, sheet.centerMarks);
        const auto move = [&](kernel::Point2& p) { p = {p.x + u.at.x, p.y + u.at.y}; };
        for (auto& size : laid.sizes) {
            for (auto& l : size.lines) {
                if (auto* line = std::get_if<kernel::Line2>(&l.curve)) {
                    move(line->start);
                    move(line->end);
                } else if (auto* arc = std::get_if<kernel::Arc2>(&l.curve)) {
                    move(arc->center);
                }
            }
            for (auto& a : size.arrows) {
                move(a.tip);
                move(a.left);
                move(a.right);
            }
            move(size.text.at);
        }
        for (auto& l : laid.centerLines) {
            auto& line = std::get<kernel::Line2>(l.curve);
            move(line.start);
            move(line.end);
        }
        d.sizes = std::move(laid.sizes);
        d.centerLines = std::move(laid.centerLines);
        labelDrops.push_back(labelDrop(laid.margin[2]));
        out.views.push_back(std::move(d));
    }

    // The sheet's own lines and texts.
    const auto& sheets = doc.drawings().sheets;
    out.count = static_cast<int>(std::max<std::size_t>(sheets.size(), 1));
    for (std::size_t i = 0; i < sheets.size(); ++i)
        if (sheets[i].id == sheet.id) out.number = static_cast<int>(i) + 1;
    rectangle(out.frame, out.border, Pen::Border);
    titleBlock(out);
    bool anySizes = false;
    for (std::size_t i = 0; i < out.views.size(); ++i) {
        const auto& v = out.views[i];
        // Its name under it (and under its sizes there), with its scale if it isn't the sheet's.
        std::string label = v.name;
        if (!(v.scale == out.scale)) label += ", scale " + scaleText(v.scale);
        out.texts.push_back({{v.at.x, v.at.y - v.size.y / 2 - labelDrops[i]}, 3.5, label, TextAlign::Center});
        anySizes = anySizes || !v.sizes.empty();
    }
    if (anySizes)
        out.texts.push_back({{out.border.min.x + 3, out.border.min.y + 3},
                             2.5,
                             "Sizes are in " + std::string(unitSymbol(doc.lengthUnit())) + ".",
                             TextAlign::Left});
    return out;
}

DrawnView drawView(const Document& doc, const RebuildReport& report, kernel::IKernel& kernel, ViewSide side,
                   bool hidden) {
    DrawnView out;
    out.name = sideTitle(side);
    out.side = side;
    out.placedByItself = false;
    std::vector<kernel::ShapeHandle> shapes;
    std::vector<std::string> names;
    shapesOf(doc, report, kernel, shapes, names);
    if (shapes.empty()) return out;
    kernel::ProjectOptions options;
    options.hidden = hidden;
    Unplaced u;
    u.lines = kernel.project(shapes, viewDirection(side), options);
    if (!u.lines.ok()) return out;
    box(u);
    out.at = middle(u);
    out.size = {u.hi.x - u.lo.x, u.hi.y - u.lo.y};
    out.visible = std::move(u.lines.visible);
    out.hidden = std::move(u.lines.hidden);
    return out;
}

}  // namespace sb::model
