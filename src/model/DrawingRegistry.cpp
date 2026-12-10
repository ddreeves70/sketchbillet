// The drawing.* commands: sheets of the design's drawings and the views on them.
// Each one makes the drawings as they're to be, and a SetDrawingsCommand.

#include "DrawingRegistry.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <locale>
#include <set>
#include <sstream>

#include "sb/model/Commands.h"
#include "sb/model/Document.h"
#include "sb/model/DrawingCommands.h"
#include "sb/model/DrawingLayout.h"

namespace sb::model {

namespace {

Diagnostic error(std::string code, std::string message) {
    return Diagnostic{std::move(code), Severity::Error, std::move(message), {}};
}

std::unique_ptr<Command> problem(std::string code, std::string message) {
    return std::make_unique<ProblemCommand>(error(std::move(code), std::move(message)));
}

// An assembly has no part called name: what it has.
std::unique_ptr<Command> unknownPart(const Document& doc, const std::string& name, std::string code) {
    std::string names;
    for (const auto* p : doc.parts()) names += (names.empty() ? "" : ", ") + p->name();
    return problem(std::move(code),
                   doc.name() + " has no part called " + name + ". Its parts are: " + names + ".");
}

std::unique_ptr<Command> change(Drawings drawings, std::string label) {
    return std::make_unique<SetDrawingsCommand>(std::move(drawings), std::move(label));
}

const std::vector<std::string> kPapers = {"letter", "a4", "tabloid", "a3"};
const std::vector<std::string> kSidesWords = {"front", "back", "left", "right", "top", "bottom", "iso"};
const std::vector<std::string> kProjections = {"third", "first"};
const std::vector<std::string> kPickedKinds = {"horizontal", "vertical", "aligned",
                                               "diameter",   "radius",   "angle"};

// Today's date, as the title block writes it.
std::string today() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    char text[16];
    std::strftime(text, sizeof text, "%Y-%m-%d", &local);
    return text;
}

// The sheet a command is about: the one named, or the first. Its place in the list,
// or a command that says what's wrong.
std::pair<std::size_t, std::unique_ptr<Command>> sheetOf(const Document& doc, const Args& a) {
    const auto& sheets = doc.drawings().sheets;
    if (sheets.empty())
        return {0, problem("drawing.no_sheet",
                           doc.name() + " has no drawing sheets yet. Add one with drawing.add_sheet.")};
    if (!a.count("sheet")) return {0, nullptr};
    const std::string name = argText(a, "sheet");
    for (std::size_t i = 0; i < sheets.size(); ++i)
        if (sheets[i].name == name) return {i, nullptr};
    std::string names;
    for (const auto& s : sheets) names += (names.empty() ? "" : ", ") + s.name;
    return {0, problem("drawing.no_sheet",
                       doc.name() + " has no sheet called " + name + ". Its sheets are: " + names + ".")};
}

// A view on a sheet, by the name in argument `key`: its place, or what's wrong.
std::pair<std::size_t, std::unique_ptr<Command>> viewOf(const Sheet& sheet, const Args& a,
                                                        const std::string& key = "view") {
    const std::string name = argText(a, key);
    for (std::size_t i = 0; i < sheet.views.size(); ++i)
        if (sheet.views[i].name == name) return {i, nullptr};
    std::string names;
    for (const auto& v : sheet.views) names += (names.empty() ? "" : ", ") + v.name;
    return {0, problem("drawing.no_view", sheet.name + " has no view called " + name + "." +
                                              (names.empty() ? std::string(" It has none yet.")
                                                             : " Its views are: " + names + "."))};
}

// A name for a new view no view on the sheet has: Top, or Top 2, Top 3, ...
std::string freeViewName(const Sheet& sheet, const std::string& base) {
    if (!sheet.findView(std::string_view(base))) return base;
    for (int n = 2;; ++n) {
        const std::string name = base + " " + std::to_string(n);
        if (!sheet.findView(std::string_view(name))) return name;
    }
}

// Reads a scale argument; `none` is the word that means "none of its own" (auto
// for a sheet, sheet for a view). Sets `bad` to a command that says what's wrong.
std::optional<DrawingScale> scaleArg(const Args& a, const char* none, bool& isNone,
                                     std::unique_ptr<Command>& bad) {
    const std::string text = argText(a, "scale");
    isNone = text == none;
    if (isNone) return std::nullopt;
    const auto scale = parseScale(text);
    if (!scale)
        bad = problem("drawing.scale",
                      "A scale is two whole numbers from 1 to 1000, like 1:2 for half size or "
                      "2:1 for twice the size. You wrote " +
                          text + ".");
    return scale;
}

// A cut's place: a number of mm, or "middle" (none) for through the middle of the part.
std::optional<std::optional<double>> cutPlace(const std::string& text) {
    if (text == "middle") return std::optional<double>{};
    // Read the same whatever language the computer uses ("1.5", never "1,5").
    std::istringstream in(text);
    in.imbue(std::locale::classic());
    double v = 0;
    in >> v;
    if (!in || in.peek() != std::char_traits<char>::eof() || !std::isfinite(v)) return std::nullopt;
    return std::optional<double>{v};
}

// The first letter no section on a sheet has: A, B, C, ... (not I, O or Q,
// which look like 1, 0 and O).
std::string freeLabel(const Sheet& sheet) {
    for (char c = 'A'; c <= 'Z'; ++c) {
        if (c == 'I' || c == 'O' || c == 'Q') continue;
        const std::string label(1, c);
        if (std::none_of(sheet.views.begin(), sheet.views.end(),
                         [&](const DrawingView& v) { return v.section && v.section->label == label; }))
            return label;
    }
    return "AA";
}

kernel::Point2 point(const sketch::Point2& p) {
    return {p.x, p.y};
}

// Every view made from a view, and the views made from those, in sheet order.
std::set<DrawingViewId> madeFrom(const Sheet& sheet, const DrawingViewId& base) {
    std::set<DrawingViewId> out{base};
    for (const auto& v : sheet.views)
        if (!v.from.isNil() && out.count(v.from)) out.insert(v.id);
    out.erase(base);
    return out;
}

}  // namespace

void addDrawingCommands(CommandRegistry& r) {
    const ArgSpec sheetArg{
        "sheet", ArgType::Text, "Which sheet, like Sheet 2. Default the first.", false, {}};

    r.add(
        {"drawing.add_sheet",
         "Add drawing sheet",
         "Adds a drawing sheet to the design: a page with the front, the top and a side view of the model, "
         "lined up, and a title block. They're placed, and the scale picked, by themselves until you say.",
         {{"name", ArgType::Text, "Its name. Default the next free one of Sheet 1, Sheet 2, ...", false, {}},
          {"paper", ArgType::Choice, "Its paper size. Default the one your computer's country uses.", false,
           kPapers},
          {"portrait", ArgType::Bool, "True for taller than wide. Default false.", false, {}},
          {"projection", ArgType::Choice,
           "third (top view above the front, as in the US) or first (top view below, as in Europe). Only for "
           "a design's first sheet: default the one your computer's country uses.",
           false, kProjections},
          {"scale", ArgType::Text, "Its scale, like 1:2 for half size. Default picked by itself.", false, {}},
          {"date", ArgType::Text, "The date in its title block. Default today, like 2026-11-30.", false, {}},
          {"part",
           ArgType::Text,
           "For an assembly: one of its parts, by name, like Wheel, to draw by itself, with its sizes. The "
           "sheet is named after it. Default the whole assembly.",
           false,
           {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            const Document* part = nullptr;
            if (a.count("part")) {
                if (doc.kind() != DocKind::Assembly)
                    return problem("drawing.part_sheet",
                                   "Only an assembly has parts to draw by themselves. Leave part out.");
                part = doc.findPart(argText(a, "part"));
                if (!part) return unknownPart(doc, argText(a, "part"), "drawing.part_sheet");
            }
            Drawings d = doc.drawings();
            const auto& defaults = drawingDefaults();
            if (a.count("projection")) {
                const auto asked = *parseProjection(argText(a, "projection"));
                if (d.projection && *d.projection != asked)
                    return problem("drawing.projection",
                                   doc.name() + "'s drawings are in " + projectionName(*d.projection) +
                                       "-angle projection. Change them all with drawing.set_projection.");
                d.projection = asked;
            }
            if (!d.projection) d.projection = defaults.projection;
            const PaperSize paper = a.count("paper") ? *parsePaper(argText(a, "paper")) : defaults.paper;
            const auto date = a.count("date") ? argText(a, "date") : today();
            Sheet sheet = part ? partSheet(doc, *part, *d.projection, paper, date)
                               : newSheet(doc, *d.projection, paper, date);
            if (a.count("name")) sheet.name = argText(a, "name");
            sheet.portrait = argBool(a, "portrait", false);
            if (a.count("scale")) {
                bool none = false;
                std::unique_ptr<Command> bad;
                sheet.scale = scaleArg(a, "auto", none, bad);
                if (bad) return bad;
            }
            const std::string label = "Add " + sheet.name;
            d.sheets.push_back(std::move(sheet));
            return change(std::move(d), label);
        });

    r.add(
        {"drawing.add_part_sheets",
         "Add sheets for parts",
         "Adds a drawing sheet to an assembly for each of its parts that hasn't one yet: the part by itself, "
         "with its sizes, named after it. One undo takes them all back.",
         {{"paper", ArgType::Choice, "Their paper size. Default the one your computer's country uses.", false,
           kPapers},
          {"date",
           ArgType::Text,
           "The date in their title blocks. Default today, like 2026-11-30.",
           false,
           {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            if (doc.kind() != DocKind::Assembly)
                return problem("drawing.part_sheet",
                               "Only an assembly has parts to draw by themselves. Add a sheet with "
                               "drawing.add_sheet.");
            Drawings d = doc.drawings();
            if (!d.projection) d.projection = drawingDefaults().projection;
            const PaperSize paper =
                a.count("paper") ? *parsePaper(argText(a, "paper")) : drawingDefaults().paper;
            const auto date = a.count("date") ? argText(a, "date") : today();
            // Each named after its part, and not like a sheet added before it.
            std::vector<std::string> added;
            for (const auto* part : doc.parts()) {
                if (std::any_of(d.sheets.begin(), d.sheets.end(),
                                [&](const Sheet& s) { return s.part == part->id(); }))
                    continue;
                Sheet sheet = partSheet(doc, *part, *d.projection, paper, date);
                for (int n = 1;; ++n) {
                    sheet.name = n == 1 ? part->name() : part->name() + " " + std::to_string(n);
                    if (!d.findSheet(std::string_view(sheet.name))) break;
                }
                added.push_back(sheet.name);
                d.sheets.push_back(std::move(sheet));
            }
            if (added.empty())
                return problem("drawing.part_sheet", "Every part of " + doc.name() +
                                                         " has a sheet already. Delete one with "
                                                         "drawing.delete_sheet to make it again.");
            return change(std::move(d), added.size() == 1
                                            ? "Add a sheet for " + added.front()
                                            : "Add sheets for " + std::to_string(added.size()) + " parts");
        });

    r.add({"drawing.set_sheet",
           "Change drawing sheet",
           "Changes a drawing sheet's name, paper size, or which way round it is.",
           {sheetArg,
            {"name", ArgType::Text, "Its new name.", false, {}},
            {"paper", ArgType::Choice, "Its paper size.", false, kPapers},
            {"portrait", ArgType::Bool, "True for taller than wide, false for wider than tall.", false, {}},
            {"names",
             ArgType::Bool,
             "True to show a parameter's name on a size that comes from it, like width = 80.00.",
             false,
             {}},
            {"center_marks", ArgType::Bool, "True to show a cross on each hole seen end-on.", false, {}},
            {"parts_list",
             ArgType::Bool,
             "For an assembly's sheet: true to show the parts list table above the title block.",
             false,
             {}},
            {"balloons",
             ArgType::Bool,
             "For an assembly's sheet: true to show a balloon with each part's item number.",
             false,
             {}}}},
          [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              auto [i, bad] = sheetOf(doc, a);
              if (bad) return std::move(bad);
              Drawings d = doc.drawings();
              auto& sheet = d.sheets[i];
              const std::string label = "Change " + sheet.name;
              if (a.count("name")) sheet.name = argText(a, "name");
              if (a.count("paper")) sheet.paper = *parsePaper(argText(a, "paper"));
              if (a.count("portrait")) sheet.portrait = argBool(a, "portrait", false);
              if (a.count("names")) sheet.names = argBool(a, "names", false);
              if (a.count("center_marks")) sheet.centerMarks = argBool(a, "center_marks", true);
              if (a.count("parts_list")) sheet.partsList = argBool(a, "parts_list", true);
              if (a.count("balloons")) sheet.balloons = argBool(a, "balloons", true);
              return change(std::move(d), label);
          });

    r.add({"drawing.delete_sheet",
           "Delete drawing sheet",
           "Takes a drawing sheet out of the design, with its views. The model doesn't change.",
           {{"sheet", ArgType::Text, "Which sheet, like Sheet 2.", true, {}}}},
          [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              auto [i, bad] = sheetOf(doc, a);
              if (bad) return std::move(bad);
              Drawings d = doc.drawings();
              const std::string label = "Delete " + d.sheets[i].name;
              d.sheets.erase(d.sheets.begin() + static_cast<std::ptrdiff_t>(i));
              return change(std::move(d), label);
          });

    r.add({"drawing.set_projection",
           "Set drawing projection",
           "Changes where the views go around the front view, on every sheet: third (the top view above the "
           "front, the right side to its right, as in the US) or first (the top view below, the left side to "
           "its right, as in Europe). Views made from another are put back in their places.",
           {{"projection", ArgType::Choice, "third or first.", true, kProjections}}},
          [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              Drawings d = doc.drawings();
              if (d.sheets.empty())
                  return problem("drawing.no_sheet",
                                 doc.name() +
                                     " has no drawing sheets yet. Add one with drawing.add_sheet, "
                                     "and say its projection there.");
              d.projection = *parseProjection(argText(a, "projection"));
              for (auto& sheet : d.sheets)
                  for (auto& v : sheet.views)
                      if (!v.from.isNil()) v.at.reset();
              const std::string label =
                  std::string("Use ") + projectionName(*d.projection) + "-angle projection";
              return change(std::move(d), label);
          });

    r.add(
        {"drawing.set_part_cut",
         "Set whether sections cut a part",
         "Says whether an assembly's section views cut a part: always, never, or auto. With auto, a long "
         "round part (a pin, an axle, a round screw: round about one axis, and at least as long along it as "
         "it's wide) isn't cut along that axis, as drawings usually show them, and every other part is.",
         {{"part", ArgType::Text, "Which part, by its name, like Axle.", true, {}},
          {"cut", ArgType::Choice, "always, never or auto.", true, {"always", "never", "auto"}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            if (doc.kind() != DocKind::Assembly)
                return problem(
                    "drawing.part_cut",
                    "Only an assembly's sections leave parts uncut. In a part, every body is cut.");
            if (doc.drawings().sheets.empty())
                return problem(
                    "drawing.no_sheet",
                    doc.name() + " has no drawing sheets yet. Add one with drawing.add_sheet first.");
            const auto name = argText(a, "part");
            const auto* part = doc.findPart(name);
            if (!part) return unknownPart(doc, name, "drawing.part_cut");
            Drawings d = doc.drawings();
            const auto id = part->id();
            std::erase_if(d.partCuts, [&](const PartCut& c) { return c.part == id; });
            const auto how = argText(a, "cut");
            if (how != "auto") d.partCuts.push_back({id, how == "always"});
            const std::string label = how == "auto"     ? "Cut " + name + " by its shape in sections"
                                      : how == "always" ? "Always cut " + name + " in sections"
                                                        : "Never cut " + name + " in sections";
            return change(std::move(d), label);
        });

    // An assembly's sheet a command about its balloons or parts list is on, or what's wrong.
    const auto assemblySheet = [](const Document& doc, const Args& a, std::string_view what,
                                  std::size_t& i) -> std::unique_ptr<Command> {
        if (doc.kind() != DocKind::Assembly)
            return problem("drawing.assembly", "Only an assembly's sheet has " + std::string(what) +
                                                   ". Open the assembly the part is in.");
        auto [k, bad] = sheetOf(doc, a);
        if (bad) return std::move(bad);
        const auto& sheet = doc.drawings().sheets[k];
        if (sheet.part) {
            const auto* part = doc.findPart(*sheet.part);
            return problem("drawing.assembly", sheet.name + " draws only " +
                                                   (part ? part->name() : std::string("one part")) +
                                                   ", so it has no " + std::string(what) +
                                                   ". Use a sheet of the whole assembly.");
        }
        i = k;
        return nullptr;
    };

    r.add(
        {"drawing.move_balloon",
         "Move balloon on drawing",
         "Moves the balloon of one of an assembly's parts on a drawing sheet: its circle goes where you say, "
         "and its line still points at the part. Leave at out to put it back where it goes by itself.",
         {sheetArg,
          {"part", ArgType::Text, "Whose balloon, by the part's name, like Wheel.", true, {}},
          {"at",
           ArgType::Vec2,
           "Where its circle's middle goes, in mm on the paper from the middle of the view it's on, like "
           "-40,25. It moves with the view.",
           false,
           {}}}},
        [assemblySheet](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            std::size_t i = 0;
            if (auto bad = assemblySheet(doc, a, "balloons", i)) return bad;
            const auto name = argText(a, "part");
            const auto* part = doc.findPart(name);
            if (!part) return unknownPart(doc, name, "drawing.balloon");
            Drawings d = doc.drawings();
            auto& moves = d.sheets[i].balloonMoves;
            const auto id = part->id();
            auto it =
                std::find_if(moves.begin(), moves.end(), [&](const BalloonMove& m) { return m.part == id; });
            if (!a.count("at")) {
                if (it != moves.end()) moves.erase(it);
                return change(std::move(d), "Put back " + name + "'s balloon");
            }
            const auto at = point(argVec2(a, "at"));
            if (it == moves.end())
                moves.push_back({id, at});
            else
                it->at = at;
            return change(std::move(d), "Move " + name + "'s balloon");
        });

    r.add(
        {"drawing.move_parts_list",
         "Move parts list on drawing",
         "Moves an assembly sheet's parts list table: its bottom left corner goes where you say, and the "
         "views keep clear of it. Leave at out to put it back on the title block.",
         {sheetArg,
          {"at",
           ArgType::Vec2,
           "Where its bottom left corner goes, in mm from the paper's bottom left corner, like 10,170. It's "
           "kept on the paper.",
           false,
           {}}}},
        [assemblySheet](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            std::size_t i = 0;
            if (auto bad = assemblySheet(doc, a, "a parts list", i)) return bad;
            Drawings d = doc.drawings();
            auto& sheet = d.sheets[i];
            if (!a.count("at")) {
                sheet.partsListAt.reset();
                return change(std::move(d), "Put the parts list back on " + sheet.name);
            }
            sheet.partsListAt = point(argVec2(a, "at"));
            return change(std::move(d), "Move the parts list on " + sheet.name);
        });

    r.add(
        {"drawing.set_title",
         "Change title block",
         "Changes the lines of a sheet's title block. A line left empty (\"\") is filled in from the design: "
         "the title is its name, the material its body's.",
         {sheetArg,
          {"title", ArgType::Text, "What the part is called.", false, {}},
          {"material", ArgType::Text, "What it's made of.", false, {}},
          {"drawn_by", ArgType::Text, "Who drew it.", false, {}},
          {"class", ArgType::Text, "The class, like \"Engineering 1, period 3\".", false, {}},
          {"teacher", ArgType::Text, "The teacher.", false, {}},
          {"date", ArgType::Text, "The date, like 2026-11-30.", false, {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            auto [i, bad] = sheetOf(doc, a);
            if (bad) return std::move(bad);
            Drawings d = doc.drawings();
            auto& t = d.sheets[i].title;
            for (const auto& [key, line] : {std::pair<const char*, std::string*>{"title", &t.title},
                                            {"material", &t.material},
                                            {"drawn_by", &t.drawnBy},
                                            {"class", &t.className},
                                            {"teacher", &t.teacher},
                                            {"date", &t.date}})
                if (a.count(key)) *line = argText(a, key);
            const std::string label = "Change the title block of " + d.sheets[i].name;
            return change(std::move(d), label);
        });

    r.add({"drawing.add_view",
           "Add drawing view",
           "Adds a view of the model to a sheet, seen straight on from one side, or from a corner (iso).",
           {sheetArg,
            {"side", ArgType::Choice, "Which side it looks at.", true, kSidesWords},
            {"name", ArgType::Text, "Its name. Default the side's, like Front.", false, {}},
            {"at",
             ArgType::Vec2,
             "Where its middle goes, in mm from the sheet's bottom left corner, like 100,80. "
             "Default placed by itself.",
             false,
             {}},
            {"scale", ArgType::Text, "Its own scale, like 1:2. Default the sheet's.", false, {}}}},
          [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              auto [i, bad] = sheetOf(doc, a);
              if (bad) return std::move(bad);
              Drawings d = doc.drawings();
              auto& sheet = d.sheets[i];
              DrawingView v;
              v.side = *parseSide(argText(a, "side"));
              v.name = a.count("name") ? argText(a, "name") : freeViewName(sheet, sideTitle(v.side));
              if (a.count("at")) v.at = point(argVec2(a, "at"));
              if (a.count("scale")) {
                  bool none = false;
                  std::unique_ptr<Command> wrong;
                  v.scale = scaleArg(a, "sheet", none, wrong);
                  if (wrong) return wrong;
              }
              const std::string label = "Add " + v.name + " to " + sheet.name;
              sheet.views.push_back(std::move(v));
              return change(std::move(d), label);
          });

    r.add({"drawing.add_projected_view",
           "Add projected view",
           "Adds a view made from another view on the sheet, seen from a side next to it: it's lined up with "
           "it "
           "(above or below it, or beside it), at its scale, and moves when it moves. Or iso, from a corner.",
           {sheetArg,
            {"from", ArgType::Text, "The view it's made from, like Front.", true, {}},
            {"side", ArgType::Choice, "Which side it looks at, like top.", true, kSidesWords},
            {"name", ArgType::Text, "Its name. Default the side's, like Top.", false, {}},
            {"at",
             ArgType::Vec2,
             "Where its middle goes, in mm from the sheet's bottom left corner. Default "
             "placed by itself. It stays lined up with the view it's made from.",
             false,
             {}}}},
          [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              auto [i, bad] = sheetOf(doc, a);
              if (bad) return std::move(bad);
              Drawings d = doc.drawings();
              auto& sheet = d.sheets[i];
              auto [b, noBase] = viewOf(sheet, a, "from");
              if (noBase) return std::move(noBase);
              DrawingView v;
              v.side = *parseSide(argText(a, "side"));
              v.from = sheet.views[b].id;
              v.name = a.count("name") ? argText(a, "name") : freeViewName(sheet, sideTitle(v.side));
              if (a.count("at")) v.at = point(argVec2(a, "at"));
              const std::string label = "Add " + v.name + " to " + sheet.name;
              sheet.views.push_back(std::move(v));
              return change(std::move(d), label);
          });

    const ArgSpec cutAtArg{
        "cut_at",
        ArgType::Text,
        "Where the cut is, in mm on the axis the section looks along: the height (z) for a section seen from "
        "the top or bottom, y from the front or back, x from the left or right. Or middle, for through the "
        "middle of the part.",
        false,
        {}};
    r.add(
        {"drawing.add_section",
         "Add section view",
         "Adds a section view: the part cut through, seen from a side next to a view on the sheet, with the "
         "faces the cut made hatched. The view it's made from shows where it's cut, with arrows.",
         {sheetArg,
          {"from", ArgType::Text, "The view it's cut across, like Front.", true, {}},
          {"side", ArgType::Choice,
           "Which side it looks from, next to that view's, like top: the arrows point that way.", true,
           kSidesWords},
          cutAtArg,
          {"label", ArgType::Text, "Its letter. Default the first free one: A, B, C, ...", false, {}},
          {"name", ArgType::Text, "Its name. Default Section A-A, with its letter.", false, {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            auto [i, bad] = sheetOf(doc, a);
            if (bad) return std::move(bad);
            Drawings d = doc.drawings();
            auto& sheet = d.sheets[i];
            auto [b, noBase] = viewOf(sheet, a, "from");
            if (noBase) return std::move(noBase);
            DrawingView v;
            v.side = *parseSide(argText(a, "side"));
            v.from = sheet.views[b].id;
            v.hidden = false;  // a section shows what the cut opens up, not what's behind it
            if (v.side == ViewSide::Iso || sheet.views[b].side == ViewSide::Iso ||
                !projectedPlace(sheet.views[b].side, v.side, Projection::ThirdAngle))
                return problem(
                    "drawing.section",
                    "A section looks from a side next to the view it's cut across, like the top or "
                    "the right of the front, not from " +
                        argText(a, "side") + ".");
            SectionCut cut;
            if (a.count("cut_at")) {
                const auto place = cutPlace(argText(a, "cut_at"));
                if (!place)
                    return problem("drawing.section",
                                   "cut_at is a number of mm, like 5, or middle. You wrote " +
                                       argText(a, "cut_at") + ".");
                cut.at = *place;
            }
            cut.label = a.count("label") ? argText(a, "label") : freeLabel(sheet);
            v.name = a.count("name") ? argText(a, "name")
                                     : freeViewName(sheet, "Section " + cut.label + "-" + cut.label);
            v.section = cut;
            const std::string label = "Add " + v.name + " to " + sheet.name;
            sheet.views.push_back(std::move(v));
            return change(std::move(d), label);
        });

    r.add({"drawing.move_view",
           "Move drawing view",
           "Moves a view on its sheet. The views made from it move with it. Leave out where to put it back "
           "where "
           "it goes by itself.",
           {sheetArg,
            {"view", ArgType::Text, "Which view, like Front.", true, {}},
            {"at",
             ArgType::Vec2,
             "Where its middle goes, in mm from the sheet's bottom left corner, like 100,80.",
             false,
             {}}}},
          [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              auto [i, bad] = sheetOf(doc, a);
              if (bad) return std::move(bad);
              Drawings d = doc.drawings();
              auto& sheet = d.sheets[i];
              auto [j, noView] = viewOf(sheet, a);
              if (noView) return std::move(noView);
              auto& v = sheet.views[j];
              const auto before = v.at;
              if (a.count("at"))
                  v.at = point(argVec2(a, "at"));
              else
                  v.at.reset();
              // Views made from it that were put somewhere by hand keep their place next to it.
              if (before && v.at) {
                  const double dx = v.at->x - before->x, dy = v.at->y - before->y;
                  const auto moved = madeFrom(sheet, v.id);
                  for (auto& other : sheet.views)
                      if (moved.count(other.id) && other.at)
                          other.at = kernel::Point2{other.at->x + dx, other.at->y + dy};
              }
              const std::string label = "Move " + v.name;
              return change(std::move(d), label);
          });

    r.add(
        {"drawing.set_view",
         "Change drawing view",
         "Changes a view's name, or whether it shows hidden lines (dashed) and smooth edges; for a section, "
         "where it's cut and its letter.",
         {sheetArg,
          {"view", ArgType::Text, "Which view, like Front.", true, {}},
          {"name", ArgType::Text, "Its new name.", false, {}},
          {"hidden", ArgType::Bool, "True to show lines behind something, dashed.", false, {}},
          {"smooth", ArgType::Bool, "True to show edges where faces meet smoothly.", false, {}},
          cutAtArg,
          {"label",
           ArgType::Text,
           "A section's new letter, like B. If its name was Section A-A, it becomes Section B-B.",
           false,
           {}},
          {"exploded",
           ArgType::Text,
           "For an assembly's view: the exploded view it shows, by its name, like Exploded 1, or none to "
           "show "
           "the components where they're placed.",
           false,
           {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            auto [i, bad] = sheetOf(doc, a);
            if (bad) return std::move(bad);
            Drawings d = doc.drawings();
            auto& sheet = d.sheets[i];
            auto [j, noView] = viewOf(sheet, a);
            if (noView) return std::move(noView);
            auto& v = sheet.views[j];
            const std::string label = "Change " + v.name;
            if (a.count("name")) v.name = argText(a, "name");
            if (a.count("hidden")) v.hidden = argBool(a, "hidden", true);
            if (a.count("smooth")) v.smooth = argBool(a, "smooth", false);
            if (a.count("exploded")) {
                const auto name = argText(a, "exploded");
                if (name == "none") {
                    v.exploded.reset();
                } else if (doc.kind() != DocKind::Assembly || sheet.part) {
                    return problem(
                        "drawing.exploded",
                        "Only an assembly has exploded views. Use exploded=none, or draw the assembly.");
                } else if (const auto* e = doc.findExplodedView(name)) {
                    v.exploded = e->id;
                } else {
                    std::string names;
                    for (const auto& e2 : doc.explodedViews()) names += (names.empty() ? "" : ", ") + e2.name;
                    return problem("drawing.exploded",
                                   doc.name() + " has no exploded view called " + name + "." +
                                       (names.empty() ? " Make one with explode.add first."
                                                      : " Its exploded views are: " + names + "."));
                }
            }
            if ((a.count("cut_at") || a.count("label")) && !v.section)
                return problem(
                    "drawing.section",
                    v.name + " isn't a section, so it has no cut. Add one with drawing.add_section.");
            if (a.count("cut_at")) {
                const auto place = cutPlace(argText(a, "cut_at"));
                if (!place)
                    return problem("drawing.section",
                                   "cut_at is a number of mm, like 5, or middle. You wrote " +
                                       argText(a, "cut_at") + ".");
                v.section->at = *place;
            }
            if (a.count("label")) {
                const auto old = v.section->label;
                v.section->label = argText(a, "label");
                if (!a.count("name") && v.name == "Section " + old + "-" + old)
                    v.name = "Section " + v.section->label + "-" + v.section->label;
            }
            return change(std::move(d), label);
        });

    r.add(
        {"drawing.set_scale",
         "Set drawing scale",
         "Sets the scale of a sheet's views, or of one view and the views made from it: 1:2 is half size, "
         "2:1 "
         "twice the size. Sizes written on the drawing are always the real ones.",
         {sheetArg,
          {"view", ArgType::Text, "Just this view, like Iso. Default every view on the sheet.", false, {}},
          {"scale",
           ArgType::Text,
           "Like 1:2. For a sheet, auto picks the largest standard scale its views fit at; for a view, sheet "
           "gives it the sheet's.",
           true,
           {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            auto [i, bad] = sheetOf(doc, a);
            if (bad) return std::move(bad);
            Drawings d = doc.drawings();
            auto& sheet = d.sheets[i];
            bool none = false;
            std::unique_ptr<Command> wrong;
            if (!a.count("view")) {
                sheet.scale = scaleArg(a, "auto", none, wrong);
                if (wrong) return wrong;
                const std::string label = "Set the scale of " + sheet.name;
                return change(std::move(d), label);
            }
            auto [j, noView] = viewOf(sheet, a);
            if (noView) return std::move(noView);
            auto& v = sheet.views[j];
            if (!v.from.isNil())
                return problem("drawing.scale", v.name +
                                                    " is made from another view, so it has its scale. Set "
                                                    "the scale of the view it's made from.");
            v.scale = scaleArg(a, "sheet", none, wrong);
            if (wrong) return wrong;
            const std::string label = "Set the scale of " + v.name;
            return change(std::move(d), label);
        });

    r.add({"drawing.delete_view",
           "Delete drawing view",
           "Takes a view off its sheet, with the views made from it.",
           {sheetArg, {"view", ArgType::Text, "Which view, like Right.", true, {}}}},
          [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              auto [i, bad] = sheetOf(doc, a);
              if (bad) return std::move(bad);
              Drawings d = doc.drawings();
              auto& sheet = d.sheets[i];
              auto [j, noView] = viewOf(sheet, a);
              if (noView) return std::move(noView);
              const auto gone = sheet.views[j].id;
              const std::string label = "Delete " + sheet.views[j].name;
              const auto alsoGone = madeFrom(sheet, gone);
              std::erase_if(sheet.views,
                            [&](const DrawingView& v) { return v.id == gone || alsoGone.count(v.id) > 0; });
              // The sizes picked on them go with them.
              std::erase_if(sheet.picked, [&](const PickedSize& p) {
                  if (p.view != gone && !alsoGone.count(p.view)) return false;
                  std::erase_if(sheet.sizes, [&](const SizeChange& c) { return c.key == p.key(); });
                  return true;
              });
              return change(std::move(d), label);
          });

    const ArgSpec sizeArg{
        "size",
        ArgType::Text,
        "Which size, by its step and number, like Box1.size_x, Sketch1.Length1 or overall.x, or by its "
        "own name if you picked it, like Size1 (open --sheets lists them).",
        true,
        {}};
    // The sheet and size a command is about, and that size's change in the
    // drawings (added if it has none yet), or what's wrong.
    struct Found {
        Drawings d;
        std::size_t sheet = 0;
        SizeChange* size = nullptr;
        std::string name;
        std::unique_ptr<Command> bad;
    };
    const auto findSize = [](const Document& doc, const Args& a) {
        Found f;
        auto [i, bad] = sheetOf(doc, a);
        if (bad) {
            f.bad = std::move(bad);
            return f;
        }
        std::string why;
        f.name = argText(a, "size");
        // A size the student picked, by its name; or one of the steps of the design the sheet draws.
        std::optional<std::string> key;
        for (const auto& s : doc.drawings().sheets)
            for (const auto& p : s.picked)
                if (!key && p.name == f.name) key = p.key();
        if (!key) key = sizeKey(sheetDesign(doc, doc.drawings().sheets[i]), f.name, why);
        if (!key) {
            f.bad = problem("drawing.no_size", why);
            return f;
        }
        f.d = doc.drawings();
        f.sheet = i;
        // A size the student picked is on one sheet: that one, unless another was asked for.
        for (std::size_t k = 0; k < f.d.sheets.size(); ++k) {
            if (!f.d.sheets[k].findPicked(*key)) continue;
            if (a.count("sheet") && k != i) {
                f.bad = problem("drawing.no_size", f.name + " is on " + f.d.sheets[k].name + ", not on " +
                                                       f.d.sheets[i].name + ".");
                return f;
            }
            f.sheet = k;
        }
        auto& sizes = f.d.sheets[f.sheet].sizes;
        auto it =
            std::find_if(sizes.begin(), sizes.end(), [&](const SizeChange& c) { return c.key == *key; });
        if (it == sizes.end()) {
            sizes.push_back({*key, false, std::nullopt, std::nullopt});
            it = sizes.end() - 1;
        }
        f.size = &*it;
        return f;
    };
    // Drops changes that change nothing.
    const auto tidy = [](Sheet& sheet) {
        std::erase_if(sheet.sizes, [](const SizeChange& c) { return !c.removed && !c.out && !c.bend; });
    };

    r.add(
        {"drawing.add_size",
         "Add size to drawing",
         "Adds a size you pick to a view: a length across or up the paper, or along a slanted line; a "
         "diameter or radius; or an angle. It measures the edges each time the sheet is drawn, so it "
         "shows the new number when the part changes.",
         {sheetArg,
          {"view", ArgType::Text, "Which view it goes on, like Front.", true, {}},
          {"kind", ArgType::Choice,
           "What it measures: horizontal or vertical (a length across or up the paper), aligned (along a "
           "slanted line), diameter, radius, or angle.",
           true, kPickedKinds},
          {"body", ArgType::FeatureRef, "The step whose body the edges are on, like Extrude1.", true, {}},
          {"edges",
           ArgType::GeometryList,
           "The edges, picked in the app. On the command line, their numbers as `sketchbillet_cli open "
           "--edges` lists them: one or two for a length (a round edge counts from its center), one round "
           "edge for a diameter or radius, two straight edges for an angle, like 5,9.",
           true,
           {}},
          {"name", ArgType::Text, "Its name. Default Size1, Size2, ...", false, {}},
          {"out",
           ArgType::Number,
           "Where it goes, as drawing.move_size says: for a horizontal or vertical length, how far its "
           "dimension line is past the view's lines (mm on the paper). Leave out to lay it out by itself.",
           false,
           {}},
          {"bend",
           ArgType::Vec2,
           "For the others: where it goes, as drawing.move_size says, in mm on the paper from the view's "
           "middle, like 30,25.",
           false,
           {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            auto [i, bad] = sheetOf(doc, a);
            if (bad) return std::move(bad);
            if (doc.kind() != DocKind::Part && !doc.drawings().sheets[i].part)
                return problem(
                    "drawing.size_part",
                    "Sizes are picked on a part's drawing. Use a sheet for the part: make one with "
                    "drawing.add_sheet part=<its name>.");
            Drawings d = doc.drawings();
            auto& sheet = d.sheets[i];
            auto [j, noView] = viewOf(sheet, a);
            if (noView) return std::move(noView);
            if (sheet.views[j].side == ViewSide::Iso)
                return problem(
                    "drawing.size_view",
                    sheet.views[j].name +
                        " is an Iso view, where lengths aren't their true size. Pick the size on a "
                        "view that looks straight at the part, like Front.");
            if (sheet.views[j].section)
                return problem(
                    "drawing.size_view",
                    sheet.views[j].name +
                        " is a section: sizes can't go on one yet. Pick the size on a view of the whole "
                        "part, like Front.");
            // The body is one of the steps of the design the sheet draws.
            const auto& design = sheetDesign(doc, sheet);
            if (!design.find(argFeature(a, "body")))
                return problem("drawing.size_part", "That body isn't in " + design.name() + ", which " +
                                                        sheet.name + " draws. Pick one of its steps.");
            PickedSize p;
            p.view = sheet.views[j].id;
            p.kind = *parsePickedKind(argText(a, "kind"));
            for (const auto& ref : argGeometry(a, "edges")) p.picks.push_back({argFeature(a, "body"), ref});
            if (a.count("name")) {
                p.name = argText(a, "name");
            } else {
                std::set<std::string> taken;
                for (const auto& s : d.sheets)
                    for (const auto& q : s.picked) taken.insert(q.name);
                for (int n = 1;; ++n)
                    if (!taken.count(p.name = "Size" + std::to_string(n))) break;
            }
            const std::string label = "Add " + p.name + " to " + sheet.views[j].name;
            // Where it goes, in the same step, so one undo takes it all back.
            if (a.count("out") || a.count("bend")) {
                const bool lengthKind = p.kind == PickedKind::Horizontal || p.kind == PickedKind::Vertical;
                if (a.count("out") && a.count("bend"))
                    return problem("drawing.move_size",
                                   "Give out for a horizontal or vertical length, or bend for the others, "
                                   "not both.");
                if ((a.count("out") > 0) != lengthKind)
                    return problem("drawing.move_size",
                                   lengthKind ? "A horizontal or vertical size goes where out says, not bend."
                                              : "Only a horizontal or vertical size takes out: give bend.");
                if (p.id.isNil()) p.id = DrawingSizeId::generate();
                SizeChange c{p.key(), false, std::nullopt, std::nullopt};
                if (a.count("out")) {
                    const double out = argNumber(a, "out");
                    if (std::abs(out) < 3)
                        return problem("drawing.move_size",
                                       "A size's line needs to be at least 3 mm past its view, so it doesn't "
                                       "touch it, like out=-15 for 15 mm below it.");
                    c.out = out;
                } else {
                    c.bend = point(argVec2(a, "bend"));
                }
                sheet.sizes.push_back(c);
            }
            sheet.picked.push_back(std::move(p));
            return change(std::move(d), label);
        });

    r.add({"drawing.remove_size",
           "Remove size from drawing",
           "Takes a size off a drawing sheet. The model doesn't change. drawing.arrange_sizes with "
           "removed=true brings it back, unless it's one you picked: that one is deleted.",
           {sheetArg, sizeArg}},
          [findSize](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              auto f = findSize(doc, a);
              if (f.bad) return std::move(f.bad);
              auto& sheet = f.d.sheets[f.sheet];
              const std::string label = "Remove " + f.name + " from " + sheet.name;
              // A picked size is deleted: there's nothing to bring back by itself.
              const std::string key = f.size->key;
              if (sheet.findPicked(key)) {
                  std::erase_if(sheet.picked, [&](const PickedSize& p) { return p.key() == key; });
                  std::erase_if(sheet.sizes, [&](const SizeChange& c) { return c.key == key; });
                  return change(std::move(f.d), label);
              }
              f.size->removed = true;
              return change(std::move(f.d), label);
          });

    r.add({"drawing.move_size",
           "Move size on drawing",
           "Moves a size on a drawing sheet: a length's dimension line nearer to or further from its view, "
           "where a diameter's or radius's leader bends, or where an aligned size's line or an angle's arc "
           "goes. Leave both out to put it back where it goes by itself.",
           {sheetArg,
            sizeArg,
            {"out",
             ArgType::Number,
             "For a length: how far its dimension line is past its view's lines, in mm on the paper: plus "
             "above or right of the view, minus below or left, like -15.",
             false,
             {}},
            {"bend",
             ArgType::Vec2,
             "For a diameter or radius: where its leader bends; for an aligned size or an angle: a point its "
             "dimension line goes through, or as far from its corner as its arc. In mm on the paper from the "
             "view's middle, like 30,25.",
             false,
             {}}}},
          [findSize, tidy](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              auto f = findSize(doc, a);
              if (f.bad) return std::move(f.bad);
              if (a.count("out") && a.count("bend"))
                  return problem("drawing.move_size",
                                 "Give out for a horizontal or vertical length, or bend for the others, not "
                                 "both.");
              f.size->removed = false;
              f.size->out.reset();
              f.size->bend.reset();
              if (a.count("out")) {
                  const double out = argNumber(a, "out");
                  if (std::abs(out) < 3)
                      return problem("drawing.move_size",
                                     "A size's line needs to be at least 3 mm past its view, so it doesn't "
                                     "touch it, like out=-15 for 15 mm below it.");
                  f.size->out = out;
              }
              if (a.count("bend")) f.size->bend = point(argVec2(a, "bend"));
              const std::string label = "Move " + f.name;
              tidy(f.d.sheets[f.sheet]);
              return change(std::move(f.d), label);
          });

    r.add(
        {"drawing.arrange_sizes",
         "Arrange sizes",
         "Lays a sheet's sizes out again by themselves: the ones you moved go back where they go, and so "
         "do an assembly's balloons and parts list. With removed=true, the sizes you removed come back too.",
         {sheetArg, {"removed", ArgType::Bool, "True to bring back the sizes you removed too.", false, {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
            auto [i, bad] = sheetOf(doc, a);
            if (bad) return std::move(bad);
            Drawings d = doc.drawings();
            auto& sheet = d.sheets[i];
            const bool all = argBool(a, "removed", false);
            for (auto& c : sheet.sizes) {
                c.out.reset();
                c.bend.reset();
                if (all) c.removed = false;
            }
            std::erase_if(sheet.sizes, [](const SizeChange& c) { return !c.removed; });
            sheet.balloonMoves.clear();
            sheet.partsListAt.reset();
            const std::string label = "Arrange the sizes on " + sheet.name;
            return change(std::move(d), label);
        });
}

}  // namespace sb::model
