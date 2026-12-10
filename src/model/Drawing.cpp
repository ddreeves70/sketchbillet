#include "sb/model/Drawing.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <set>

#include "sb/model/Document.h"
#include "sb/model/DrawingCommands.h"

namespace sb::model {

namespace {

Diagnostic error(std::string code, std::string message) {
    return Diagnostic{std::move(code), Severity::Error, std::move(message), {}};
}

std::string lower(std::string_view s) {
    std::string out(s);
    for (auto& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string upper(std::string_view s) {
    std::string out(s);
    for (auto& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

bool sameAt(const std::optional<kernel::Point2>& a, const std::optional<kernel::Point2>& b) {
    if (a.has_value() != b.has_value()) return false;
    return !a || (a->x == b->x && a->y == b->y);
}

double dot(const kernel::Vec3& a, const kernel::Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

kernel::Vec3 cross(const kernel::Vec3& a, const kernel::Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

DrawingDefaults& current() {
    static DrawingDefaults defaults;
    return defaults;
}

}  // namespace

bool SizeChange::operator==(const SizeChange& o) const {
    return key == o.key && removed == o.removed && out == o.out && sameAt(bend, o.bend);
}

bool BalloonMove::operator==(const BalloonMove& o) const {
    return part == o.part && sameAt(at, o.at);
}

bool DrawingView::operator==(const DrawingView& o) const {
    return id == o.id && name == o.name && side == o.side && from == o.from && scale == o.scale &&
           sameAt(at, o.at) && hidden == o.hidden && smooth == o.smooth && section == o.section &&
           exploded == o.exploded;
}

const DrawingView* Sheet::findView(const DrawingViewId& view) const {
    for (const auto& v : views)
        if (v.id == view) return &v;
    return nullptr;
}

const DrawingView* Sheet::findView(std::string_view viewName) const {
    for (const auto& v : views)
        if (v.name == viewName) return &v;
    return nullptr;
}

bool Sheet::operator==(const Sheet& o) const {
    return id == o.id && name == o.name && paper == o.paper && portrait == o.portrait && part == o.part &&
           scale == o.scale && title == o.title && views == o.views && sizes == o.sizes && names == o.names &&
           centerMarks == o.centerMarks && picked == o.picked && partsList == o.partsList &&
           balloons == o.balloons && balloonMoves == o.balloonMoves && sameAt(partsListAt, o.partsListAt);
}

const SizeChange* Sheet::findSize(std::string_view key) const {
    for (const auto& s : sizes)
        if (s.key == key) return &s;
    return nullptr;
}

const PickedSize* Sheet::findPicked(std::string_view key) const {
    for (const auto& p : picked)
        if (p.key() == key) return &p;
    return nullptr;
}

const Sheet* Drawings::findSheet(const SheetId& id) const {
    for (const auto& s : sheets)
        if (s.id == id) return &s;
    return nullptr;
}

const Sheet* Drawings::findSheet(std::string_view name) const {
    for (const auto& s : sheets)
        if (s.name == name) return &s;
    return nullptr;
}

bool Drawings::operator==(const Drawings& o) const {
    return projection == o.projection && sheets == o.sheets && partCuts == o.partCuts;
}

const PartCut* Drawings::findPartCut(const DocId& part) const {
    for (const auto& p : partCuts)
        if (p.part == part) return &p;
    return nullptr;
}

// ---- Words and numbers ----------------------------------------------------------

kernel::Point2 paperSize(PaperSize paper) {
    switch (paper) {
        case PaperSize::Letter:
            return {279.4, 215.9};
        case PaperSize::A4:
            return {297, 210};
        case PaperSize::Tabloid:
            return {431.8, 279.4};
        case PaperSize::A3:
            return {420, 297};
    }
    return {297, 210};
}

kernel::Point2 sheetSize(const Sheet& sheet) {
    const auto size = paperSize(sheet.paper);
    return sheet.portrait ? kernel::Point2{size.y, size.x} : size;
}

const char* paperName(PaperSize paper) {
    switch (paper) {
        case PaperSize::Letter:
            return "letter";
        case PaperSize::A4:
            return "a4";
        case PaperSize::Tabloid:
            return "tabloid";
        case PaperSize::A3:
            return "a3";
    }
    return "a4";
}

std::optional<PaperSize> parsePaper(std::string_view name) {
    const auto n = lower(name);
    for (auto p : {PaperSize::Letter, PaperSize::A4, PaperSize::Tabloid, PaperSize::A3})
        if (n == paperName(p)) return p;
    return std::nullopt;
}

const char* projectionName(Projection projection) {
    return projection == Projection::ThirdAngle ? "third" : "first";
}

std::optional<Projection> parseProjection(std::string_view name) {
    const auto n = lower(name);
    if (n == "third" || n == "third-angle" || n == "third angle") return Projection::ThirdAngle;
    if (n == "first" || n == "first-angle" || n == "first angle") return Projection::FirstAngle;
    return std::nullopt;
}

namespace {
constexpr ViewSide kSides[] = {ViewSide::Front, ViewSide::Back,   ViewSide::Left, ViewSide::Right,
                               ViewSide::Top,   ViewSide::Bottom, ViewSide::Iso};
}

const char* sideName(ViewSide side) {
    switch (side) {
        case ViewSide::Front:
            return "front";
        case ViewSide::Back:
            return "back";
        case ViewSide::Left:
            return "left";
        case ViewSide::Right:
            return "right";
        case ViewSide::Top:
            return "top";
        case ViewSide::Bottom:
            return "bottom";
        case ViewSide::Iso:
            return "iso";
    }
    return "front";
}

const char* sideTitle(ViewSide side) {
    switch (side) {
        case ViewSide::Front:
            return "Front";
        case ViewSide::Back:
            return "Back";
        case ViewSide::Left:
            return "Left";
        case ViewSide::Right:
            return "Right";
        case ViewSide::Top:
            return "Top";
        case ViewSide::Bottom:
            return "Bottom";
        case ViewSide::Iso:
            return "Iso";
    }
    return "Front";
}

std::optional<ViewSide> parseSide(std::string_view name) {
    const auto n = lower(name);
    for (auto s : kSides)
        if (n == sideName(s)) return s;
    return std::nullopt;
}

const char* pickedKindName(PickedKind kind) {
    switch (kind) {
        case PickedKind::Horizontal:
            return "horizontal";
        case PickedKind::Vertical:
            return "vertical";
        case PickedKind::Aligned:
            return "aligned";
        case PickedKind::Diameter:
            return "diameter";
        case PickedKind::Radius:
            return "radius";
        case PickedKind::Angle:
            return "angle";
    }
    return "horizontal";
}

std::optional<PickedKind> parsePickedKind(std::string_view name) {
    const auto n = lower(name);
    for (auto k : {PickedKind::Horizontal, PickedKind::Vertical, PickedKind::Aligned, PickedKind::Diameter,
                   PickedKind::Radius, PickedKind::Angle})
        if (n == pickedKindName(k)) return k;
    return std::nullopt;
}

kernel::ViewDirection viewDirection(ViewSide side) {
    // The way it looks is from the side toward the model: the opposite of where
    // the viewer stands (see sb::view::StandardView).
    switch (side) {
        case ViewSide::Front:
            return {{0, 1, 0}, {0, 0, 1}};
        case ViewSide::Back:
            return {{0, -1, 0}, {0, 0, 1}};
        case ViewSide::Left:
            return {{1, 0, 0}, {0, 0, 1}};
        case ViewSide::Right:
            return {{-1, 0, 0}, {0, 0, 1}};
        case ViewSide::Top:
            return {{0, 0, -1}, {0, 1, 0}};
        case ViewSide::Bottom:
            return {{0, 0, 1}, {0, -1, 0}};
        case ViewSide::Iso:
            return {{-1, 1, -1}, {0, 0, 1}};
    }
    return {};
}

std::string scaleText(const DrawingScale& scale) {
    return std::to_string(scale.paper) + ":" + std::to_string(scale.model);
}

std::optional<DrawingScale> parseScale(std::string_view text) {
    auto number = [](std::string_view t) -> std::optional<int> {
        while (!t.empty() && t.front() == ' ') t.remove_prefix(1);
        while (!t.empty() && t.back() == ' ') t.remove_suffix(1);
        int n = 0;
        const auto [end, ec] = std::from_chars(t.data(), t.data() + t.size(), n);
        if (ec != std::errc() || end != t.data() + t.size() || n < 1 || n > 1000) return std::nullopt;
        return n;
    };
    const auto colon = text.find(':');
    const auto paper = number(colon == std::string_view::npos ? text : text.substr(0, colon));
    const auto model =
        colon == std::string_view::npos ? std::optional<int>(1) : number(text.substr(colon + 1));
    if (!paper || !model) return std::nullopt;
    return DrawingScale{*paper, *model};
}

const std::vector<DrawingScale>& scales() {
    static const std::vector<DrawingScale> list = {{5, 1},  {2, 1},  {1, 1},  {1, 2},  {1, 5},
                                                   {1, 10}, {1, 20}, {1, 50}, {1, 100}};
    return list;
}

std::optional<kernel::Point2> projectedPlace(ViewSide base, ViewSide side, Projection projection) {
    if (side == ViewSide::Iso)
        return base == ViewSide::Iso ? std::nullopt : std::optional(kernel::Point2{1, 1});
    if (base == ViewSide::Iso) return std::nullopt;
    const auto b = viewDirection(base), s = viewDirection(side);
    if (std::abs(dot(b.look, s.look)) > 1e-9) return std::nullopt;  // the same side, or the one opposite
    // Where the projected view's viewer stands, seen on the base view's paper.
    const kernel::Vec3 eye{-s.look.x, -s.look.y, -s.look.z};
    const kernel::Vec3 toViewer{-b.look.x, -b.look.y, -b.look.z};
    const kernel::Vec3 right = cross(b.up, toViewer);
    const double x = std::round(dot(eye, right)), y = std::round(dot(eye, b.up));
    // Third-angle puts each view on the side it's seen from; first-angle on the far side.
    return projection == Projection::ThirdAngle ? kernel::Point2{x, y} : kernel::Point2{-x, -y};
}

TitleBlock titleShown(const Document& doc, const std::vector<std::string>& bodyMaterials,
                      const TitleBlock& title) {
    TitleBlock out = title;
    if (out.title.empty()) out.title = doc.name();
    if (out.material.empty() && doc.kind() == DocKind::Part) {
        std::vector<std::string> seen;
        for (const auto& m : bodyMaterials)
            if (std::find(seen.begin(), seen.end(), m) == seen.end()) seen.push_back(m);
        for (const auto& m : seen) out.material += (out.material.empty() ? "" : ", ") + m;
    }
    return out;
}

// ---- Where the computer is -----------------------------------------------------

std::string localeCountry(std::string_view locale) {
    // Drop the character set and modifier: en_US.UTF-8@euro is en_US.
    if (const auto cut = locale.find_first_of(".@"); cut != std::string_view::npos)
        locale = locale.substr(0, cut);
    const auto isLetters = [](std::string_view part) {
        return part.size() == 2 && std::isalpha(static_cast<unsigned char>(part[0])) &&
               std::isalpha(static_cast<unsigned char>(part[1]));
    };
    if (locale.find_first_of("_-") == std::string_view::npos) {
        // Just a country, as Qt gives it ("US"); a language alone ("en", "C") has none.
        return isLetters(locale) && std::isupper(static_cast<unsigned char>(locale[0])) &&
                       std::isupper(static_cast<unsigned char>(locale[1]))
                   ? std::string(locale)
                   : std::string();
    }
    // The country is the first two-letter part after the language: zh_Hant_TW is TW.
    std::size_t at = locale.find_first_of("_-");
    while (at != std::string_view::npos) {
        const auto next = locale.find_first_of("_-", at + 1);
        const auto part =
            locale.substr(at + 1, next == std::string_view::npos ? std::string_view::npos : next - at - 1);
        if (isLetters(part)) return upper(part);
        at = next;
    }
    return {};
}

DrawingDefaults defaultsForCountry(std::string_view country) {
    std::string code = localeCountry(country);
    if (code.empty() && country.size() == 2) code = upper(country);
    DrawingDefaults out;
    // ASME Y14.3 (US), CSA B78.1 (Canada), JIS B 0001 (Japan) and AS 1100
    // (Australia) draw in third-angle; ISO 128 elsewhere, in first-angle.
    static const std::set<std::string> thirdAngle = {"US", "CA", "JP", "AU"};
    // Where Letter paper is the usual size.
    static const std::set<std::string> letter = {"US", "CA", "MX", "PH", "CL", "CO"};
    out.projection = thirdAngle.count(code) ? Projection::ThirdAngle : Projection::FirstAngle;
    out.paper = letter.count(code) ? PaperSize::Letter : PaperSize::A4;
    return out;
}

const DrawingDefaults& drawingDefaults() {
    return current();
}

void setDrawingDefaults(DrawingDefaults defaults) {
    current() = std::move(defaults);
}

// ---- Making them -----------------------------------------------------------------

Sheet partSheet(const Document& assembly, const Document& part, Projection projection, PaperSize paper,
                std::string date) {
    Sheet sheet = newSheet(part, projection, paper, std::move(date));
    sheet.part = part.id();
    // Named after the part, like "Wheel", or "Wheel 2" if that's taken.
    for (int n = 1;; ++n) {
        sheet.name = n == 1 ? part.name() : part.name() + " " + std::to_string(n);
        if (!assembly.drawings().findSheet(std::string_view(sheet.name))) break;
    }
    return sheet;
}

Sheet newSheet(const Document& doc, Projection projection, PaperSize paper, std::string date) {
    Sheet sheet;
    sheet.id = SheetId::generate();
    for (int n = 1;; ++n) {
        sheet.name = "Sheet " + std::to_string(n);
        if (!doc.drawings().findSheet(std::string_view(sheet.name))) break;
    }
    sheet.paper = paper;
    const auto& defaults = drawingDefaults();
    sheet.title.drawnBy = defaults.drawnBy;
    sheet.title.className = defaults.className;
    sheet.title.teacher = defaults.teacher;
    sheet.title.date = std::move(date);

    DrawingView front;
    front.id = DrawingViewId::generate();
    front.name = "Front";
    front.side = ViewSide::Front;
    sheet.views.push_back(front);
    // The top, and whichever side goes to the right of the front.
    const ViewSide beside = projection == Projection::ThirdAngle ? ViewSide::Right : ViewSide::Left;
    for (ViewSide side : {ViewSide::Top, beside}) {
        DrawingView v;
        v.id = DrawingViewId::generate();
        v.name = sideTitle(side);
        v.side = side;
        v.from = front.id;
        sheet.views.push_back(v);
    }
    // An assembly's: an iso view too, for its balloons, pulled apart if it can be.
    if (doc.kind() == DocKind::Assembly) {
        DrawingView iso;
        iso.id = DrawingViewId::generate();
        iso.name = sideTitle(ViewSide::Iso);
        iso.side = ViewSide::Iso;
        iso.hidden = false;
        if (!doc.explodedViews().empty()) iso.exploded = doc.explodedViews().front().id;
        sheet.views.push_back(iso);
    }
    return sheet;
}

std::optional<Diagnostic> checkDrawings(const Drawings& drawings) {
    if (!drawings.sheets.empty() && !drawings.projection)
        return error("drawing.projection", "The drawings need a projection: third-angle or first-angle.");
    std::set<std::string> sheetNames;
    std::set<SheetId> sheetIds;
    std::set<DrawingViewId> viewIds;
    const auto goodScale = [](const std::optional<DrawingScale>& s) {
        return !s || (s->paper >= 1 && s->paper <= 1000 && s->model >= 1 && s->model <= 1000);
    };
    for (const auto& sheet : drawings.sheets) {
        if (sheet.name.empty()) return error("drawing.name", "A sheet needs a name, like Sheet 1.");
        if (!sheetNames.insert(sheet.name).second)
            return error("drawing.name",
                         "There's a sheet called " + sheet.name + " already. Give this one another name.");
        if (!sheetIds.insert(sheet.id).second)
            return error("drawing.exists", "That sheet is in the design already.");
        if (!goodScale(sheet.scale))
            return error("drawing.scale",
                         sheet.name + " needs a scale of two whole numbers from 1 to 1000, like 1:2.");
        std::set<std::string> viewNames;
        for (std::size_t i = 0; i < sheet.views.size(); ++i) {
            const auto& v = sheet.views[i];
            const std::string where = v.name + " on " + sheet.name;
            if (v.name.empty())
                return error("drawing.name", "A view on " + sheet.name + " needs a name, like Front.");
            if (!viewNames.insert(v.name).second)
                return error("drawing.name", "There's a view called " + v.name + " on " + sheet.name +
                                                 " already. Give this one another name.");
            if (!viewIds.insert(v.id).second)
                return error("drawing.exists", "That view is on a sheet already.");
            if (!goodScale(v.scale))
                return error("drawing.scale",
                             where + " needs a scale of two whole numbers from 1 to 1000, like 1:2.");
            if (v.at && !(std::isfinite(v.at->x) && std::isfinite(v.at->y)))
                return error("drawing.place", where + " needs a place on the sheet, in mm, like 100,80.");
            if (v.from.isNil()) continue;
            const auto base =
                std::find_if(sheet.views.begin(), sheet.views.begin() + static_cast<std::ptrdiff_t>(i),
                             [&](const DrawingView& b) { return b.id == v.from; });
            if (base == sheet.views.begin() + static_cast<std::ptrdiff_t>(i))
                return error("drawing.no_view",
                             where + " is made from a view that isn't on " + sheet.name + ".");
            if (v.scale)
                return error("drawing.scale", where + " is made from " + base->name +
                                                  ", so it has its scale. Change the scale of " + base->name +
                                                  " instead.");
            if (!projectedPlace(base->side, v.side, *drawings.projection))
                return error("drawing.side", where + " can't be made from " + base->name + ": the " +
                                                 sideName(v.side) + " isn't next to the " +
                                                 sideName(base->side) +
                                                 ". Pick a side that is, like the top or the right.");
        }
    }
    // Section views: made from another view, with a letter no other section on
    // their sheet has.
    for (const auto& sheet : drawings.sheets) {
        std::set<std::string> labels;
        for (const auto& v : sheet.views) {
            if (!v.section) continue;
            if (v.from.isNil() || v.side == ViewSide::Iso)
                return error("drawing.section",
                             v.name +
                                 " can't be a section: a section is made from another view, seen from a "
                                 "side next to it, like the top of the front.");
            const auto& label = v.section->label;
            const bool letters =
                !label.empty() && label.size() <= 2 &&
                std::all_of(label.begin(), label.end(), [](char c) { return c >= 'A' && c <= 'Z'; });
            if (!letters)
                return error("drawing.section",
                             "A section's letter is one or two capital letters, like A or AB. " + v.name +
                                 " has " + (label.empty() ? std::string("none") : label) + ".");
            if (!labels.insert(label).second)
                return error("drawing.section", "There's a section " + label + "-" + label + " on " +
                                                    sheet.name + " already. Give this one another letter.");
        }
    }
    // Picked sizes: a name no other size has, on a view of their sheet, with
    // the edges their kind needs.
    std::set<std::string> sizeNames;
    std::set<DrawingSizeId> sizeIds;
    for (const auto& sheet : drawings.sheets) {
        for (const auto& p : sheet.picked) {
            if (p.name.empty() || p.name.find('.') != std::string::npos)
                return error("drawing.name",
                             "A size needs a name without a dot in it, like Size1 (names with a dot, like "
                             "Box1.size_x, are the part's own sizes).");
            if (!sizeNames.insert(p.name).second)
                return error("drawing.name",
                             "There's a size called " + p.name + " already. Give this one another name.");
            if (!sizeIds.insert(p.id).second)
                return error("drawing.exists", "That size is on a sheet already.");
            if (!sheet.findView(p.view))
                return error("drawing.no_view", p.name + " is on a view that isn't on " + sheet.name + ".");
            const auto n = p.picks.size();
            const bool good = p.kind == PickedKind::Diameter || p.kind == PickedKind::Radius ? n == 1
                              : p.kind == PickedKind::Angle                                  ? n == 2
                                                            : n == 1 || n == 2;
            if (!good)
                return error(
                    "drawing.size_edges",
                    p.kind == PickedKind::Diameter || p.kind == PickedKind::Radius
                        ? std::string("A ") + pickedKindName(p.kind) + " measures one round edge. Pick one."
                    : p.kind == PickedKind::Angle
                        ? std::string("An angle measures between two straight edges. Pick two.")
                        : std::string("A ") + pickedKindName(p.kind) +
                              " size measures one straight edge, or between two edges. Pick one or "
                              "two.");
            for (const auto& pick : p.picks)
                if (pick.body.isNil() || pick.ref.name.empty() || pick.ref.kind != kernel::TopoKind::Edge)
                    return error("drawing.size_edges",
                                 p.name + " needs edges of a body, picked on its view.");
        }
    }
    return std::nullopt;
}

SetDrawingsCommand::SetDrawingsCommand(Drawings drawings, std::string label, bool continuesPrevious)
    : drawings_(std::move(drawings)), label_(std::move(label)), continues_(continuesPrevious) {}

Diagnostics SetDrawingsCommand::apply(DocumentEditor& editor) {
    for (auto& sheet : drawings_.sheets) {
        if (sheet.id.isNil()) sheet.id = SheetId::generate();
        for (auto& v : sheet.views)
            if (v.id.isNil()) v.id = DrawingViewId::generate();
        for (auto& p : sheet.picked)
            if (p.id.isNil()) p.id = DrawingSizeId::generate();
    }
    // With no sheets there's nothing to keep a projection for: the design saves as before.
    if (drawings_.sheets.empty()) drawings_.projection.reset();
    if (auto d = checkDrawings(drawings_)) return {*d};
    old_ = editor.drawings();
    editor.drawings() = drawings_;
    return {};
}

void SetDrawingsCommand::revert(DocumentEditor& editor) {
    editor.drawings() = old_;
}

bool SetDrawingsCommand::mergeWith(const Command& next) {
    const auto* other = dynamic_cast<const SetDrawingsCommand*>(&next);
    if (!other || !other->continues_) return false;
    drawings_ = other->drawings_;  // old_ stays: undo goes back to before the drag
    return true;
}

}  // namespace sb::model
