// The drawing.* commands: sheets of the design's drawings and the views on them.
// Each one makes the drawings as they're to be, and a SetDrawingsCommand.

#include "DrawingRegistry.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <set>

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

std::unique_ptr<Command> change(Drawings drawings, std::string label) {
    return std::make_unique<SetDrawingsCommand>(std::move(drawings), std::move(label));
}

const std::vector<std::string> kPapers = {"letter", "a4", "tabloid", "a3"};
const std::vector<std::string> kSidesWords = {"front", "back", "left", "right", "top", "bottom", "iso"};
const std::vector<std::string> kProjections = {"third", "first"};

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
          {"date",
           ArgType::Text,
           "The date in its title block. Default today, like 2026-11-30.",
           false,
           {}}}},
        [](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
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
            Sheet sheet = newSheet(doc, *d.projection, paper, a.count("date") ? argText(a, "date") : today());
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
            {"center_marks", ArgType::Bool, "True to show a cross on each hole seen end-on.", false, {}}}},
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

    r.add({"drawing.set_view",
           "Change drawing view",
           "Changes a view's name, or whether it shows hidden lines (dashed) and smooth edges.",
           {sheetArg,
            {"view", ArgType::Text, "Which view, like Front.", true, {}},
            {"name", ArgType::Text, "Its new name.", false, {}},
            {"hidden", ArgType::Bool, "True to show lines behind something, dashed.", false, {}},
            {"smooth", ArgType::Bool, "True to show edges where faces meet smoothly.", false, {}}}},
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
              return change(std::move(d), label);
          });

    const ArgSpec sizeArg{
        "size",
        ArgType::Text,
        "Which size, by its step and number, like Box1.size_x, Sketch1.Length1 or overall.x "
        "(open --sheets lists them).",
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
        const auto key = sizeKey(doc, f.name, why);
        if (!key) {
            f.bad = problem("drawing.no_size", why);
            return f;
        }
        f.d = doc.drawings();
        f.sheet = i;
        auto& sizes = f.d.sheets[i].sizes;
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

    r.add({"drawing.remove_size",
           "Remove size from drawing",
           "Takes a size off a drawing sheet. The model doesn't change. drawing.arrange_sizes with "
           "removed=true "
           "brings it back.",
           {sheetArg, sizeArg}},
          [findSize](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              auto f = findSize(doc, a);
              if (f.bad) return std::move(f.bad);
              f.size->removed = true;
              const std::string label = "Remove " + f.name + " from " + f.d.sheets[f.sheet].name;
              return change(std::move(f.d), label);
          });

    r.add({"drawing.move_size",
           "Move size on drawing",
           "Moves a size on a drawing sheet: a length's dimension line nearer to or further from its view, "
           "or where a diameter's or radius's leader bends. Leave both out to put it back where it goes by "
           "itself.",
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
             "For a diameter or radius: where its leader bends, in mm on the paper from the view's middle, "
             "like "
             "30,25.",
             false,
             {}}}},
          [findSize, tidy](const Document& doc, const Args& a) -> std::unique_ptr<Command> {
              auto f = findSize(doc, a);
              if (f.bad) return std::move(f.bad);
              if (a.count("out") && a.count("bend"))
                  return problem("drawing.move_size",
                                 "Give out for a length or bend for a diameter or radius, not both.");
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
         "Lays a sheet's sizes out again by themselves: the ones you moved go back where they go. With "
         "removed=true, the ones you removed come back too.",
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
            const std::string label = "Arrange the sizes on " + sheet.name;
            return change(std::move(d), label);
        });
}

}  // namespace sb::model
