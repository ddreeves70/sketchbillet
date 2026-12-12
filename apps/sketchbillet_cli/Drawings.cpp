#include "Drawings.h"

#include "sb/io/DrawingExport.h"
#include "sb/model/DrawingLayout.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace sb::cli {

namespace {

std::string region() {
    for (const char* name : {"LC_ALL", "LC_PAPER", "LANG"}) {
        const char* value = std::getenv(name);
        if (value && *value) return value;
    }
#ifdef _WIN32
    wchar_t wide[LOCALE_NAME_MAX_LENGTH] = {};
    if (GetUserDefaultLocaleName(wide, LOCALE_NAME_MAX_LENGTH) > 0) {
        std::string out;
        for (const wchar_t* c = wide; *c; ++c) out += static_cast<char>(*c);  // like en-US: plain letters
        return out;
    }
#endif
    return {};
}

// A length on the sheet: to 0.01 mm, without zeros at the end (12.5, not 12.50).
std::string mm(double v) {
    char text[32];
    std::snprintf(text, sizeof text, "%.2f", v);
    std::string out = text;
    while (out.back() == '0') out.pop_back();
    if (out.back() == '.') out.pop_back();
    return out == "-0" ? "0" : out;
}

// Problems, as main.cpp prints them.
void printIssues(const Diagnostics& issues) {
    for (const auto& d : issues) {
        const char* kind = d.severity == Severity::Error     ? "error"
                           : d.severity == Severity::Warning ? "warning"
                                                             : "note";
        std::fprintf(stderr, "%s [%s]: %s\n", kind, d.code.c_str(), d.message.c_str());
    }
}

std::string plural(std::size_t n, const char* one, const char* many) {
    return std::to_string(n) + " " + (n == 1 ? one : many);
}

}  // namespace

void useComputersCountry() {
    model::setDrawingDefaults(model::defaultsForCountry(region()));
}

void printDrawingsLine(const model::Document& doc) {
    const auto& d = doc.drawings();
    if (d.empty()) return;
    std::string sheets;
    for (const auto& s : d.sheets)
        sheets +=
            (sheets.empty() ? "" : ", ") + s.name + " (" + plural(s.views.size(), "view", "views") + ")";
    std::printf("Drawings, %s-angle projection: %s\n", model::projectionName(*d.projection), sheets.c_str());
}

void printDrawingIssues(const model::Document& doc, const model::RebuildReport& report,
                        kernel::IKernel& kernel) {
    for (const auto& s : doc.drawings().sheets) {
        const bool sections = std::any_of(s.views.begin(), s.views.end(),
                                          [](const model::DrawingView& v) { return v.section; });
        if (s.picked.empty() && !sections && !s.part) continue;
        Diagnostics issues;
        for (const auto& d : model::drawSheet(doc, report, kernel, s).issues)
            if (d.code == "drawing.size_gone" || d.code == "drawing.size_picked" ||
                d.code == "drawing.section_missed" || d.code == "drawing.part_gone")
                issues.push_back(d);
        printIssues(issues);
    }
}

void printSheets(const model::Document& doc, const model::RebuildReport& report, kernel::IKernel& kernel) {
    const auto& d = doc.drawings();
    if (d.empty()) {
        std::printf("%s has no drawing sheets. Add one with drawing.add_sheet.\n", doc.name().c_str());
        return;
    }
    std::printf("Drawings, %s-angle projection:\n", model::projectionName(*d.projection));
    // The parts an assembly's sections always cut, or never do.
    std::string always, never;
    for (const auto& c : d.partCuts)
        if (const auto* part = doc.findPart(c.part))
            (c.cut ? always : never) += ((c.cut ? always : never).empty() ? "" : ", ") + part->name();
    if (!never.empty()) std::printf("  sections never cut: %s\n", never.c_str());
    if (!always.empty()) std::printf("  sections always cut: %s\n", always.c_str());
    for (const auto& s : d.sheets) {
        const auto drawn = model::drawSheet(doc, report, kernel, s);
        std::string what;  // a sheet for one of an assembly's parts
        if (s.part) {
            const auto* part = doc.findPart(*s.part);
            what = "the part " + (part ? part->name() : std::string("that's gone")) + ", ";
        }
        std::printf("  %s: %s%s %s, %s x %s mm, scale %s%s\n", s.name.c_str(), what.c_str(),
                    model::paperName(s.paper), s.portrait ? "portrait" : "landscape",
                    mm(drawn.size.x).c_str(), mm(drawn.size.y).c_str(), model::scaleText(drawn.scale).c_str(),
                    drawn.scalePicked ? " (picked by itself)" : "");
        const auto& t = drawn.title;
        const auto line = [](const std::string& text) { return text.empty() ? std::string("-") : text; };
        std::printf("    title block: %s, %s, drawn by %s, class %s, teacher %s, date %s\n",
                    line(t.title).c_str(), line(t.material).c_str(), line(t.drawnBy).c_str(),
                    line(t.className).c_str(), line(t.teacher).c_str(), line(t.date).c_str());
        for (std::size_t i = 0; i < s.views.size(); ++i) {
            const auto& v = s.views[i];
            const auto& w = drawn.views[i];
            std::string how = model::sideName(v.side);
            if (const auto* base = v.from.isNil() ? nullptr : s.findView(v.from))
                how += ", from " + base->name;
            if (v.scale) how += ", scale " + model::scaleText(*v.scale);
            if (v.exploded)
                if (const auto* e = doc.findExplodedView(*v.exploded)) how += ", exploded (" + e->name + ")";
            if (v.section) {
                // On the axis it looks along: z from the top or bottom, y from the front or back, x from the
                // sides.
                const char* axis = v.side == model::ViewSide::Top || v.side == model::ViewSide::Bottom ? "z"
                                   : v.side == model::ViewSide::Front || v.side == model::ViewSide::Back
                                       ? "y"
                                       : "x";
                how += ", cut " +
                       (v.section->at ? std::string("at ") + axis + " = " + mm(*v.section->at) + " mm"
                                      : std::string("through the middle")) +
                       ", " + std::to_string(w.hatch.size()) + " hatch lines";
            }
            how += ", at " + mm(w.at.x) + ", " + mm(w.at.y) + " mm";
            if (w.placedByItself) how += " (placed by itself)";
            how += ", " + mm(w.size.x) + " x " + mm(w.size.y) + " mm, " +
                   plural(w.visible.size(), "line", "lines");
            if (v.hidden) how += ", " + std::to_string(w.hidden.size()) + " hidden";
            if (!w.threads.empty()) how += ", " + plural(w.threads.size(), "thread line", "thread lines");
            if (v.smooth) how += ", smooth edges";
            std::printf("    %-10s %s\n", v.name.c_str(), how.c_str());
            // Each size, by its name, with its text in plain letters so every
            // terminal shows it: "dia 8.00" for Ø8.00, "2x" for 2×, "30 deg" for 30°.
            // A picked one says what it measures; a moved one says so.
            for (const auto& size : w.sizes) {
                std::string text = size.text.text;
                for (const auto& [from, to] : {std::pair<std::string, std::string>{"\xC3\x98", "dia "},
                                               std::pair<std::string, std::string>{"\xC3\x97", "x"},
                                               std::pair<std::string, std::string>{"\xC2\xB0", " deg"}})
                    for (auto at = text.find(from); at != std::string::npos; at = text.find(from, at))
                        text.replace(at, from.size(), to);
                const auto* change = s.findSize(size.key);
                const bool moved = change && (change->out || change->bend);
                std::string notes;
                if (const auto* p = s.findPicked(size.key))
                    notes = std::string(" (picked, ") + model::pickedKindName(p->kind) + ")";
                if (moved) notes += " (moved)";
                if (size.gone) notes += " (red: its edges are gone)";
                std::printf("      size %-16s %s%s\n", (size.name + ":").c_str(), text.c_str(),
                            notes.c_str());
            }
            for (const auto& b : w.balloons)
                if (const auto* part = doc.findPart(b.part))
                    std::printf("      balloon %d: %s (%s)%s\n", b.item, part->name().c_str(),
                                b.component.c_str(), b.moved ? " (moved)" : "");
        }
        if (drawn.partsList) {
            std::string rows;
            for (const auto& r : drawn.partsList->rows)
                rows += (rows.empty() ? "" : ", ") + std::to_string(r.item) + " " + r.name + " x" +
                        std::to_string(r.count);
            if (drawn.partsList->moved)
                rows += " (moved to " + mm(drawn.partsList->box.min.x) + ", " +
                        mm(drawn.partsList->box.min.y) + ")";
            std::printf("    parts list: %s\n", rows.c_str());
        }
        std::string removed;
        for (const auto& c : s.sizes)
            if (c.removed)
                removed += (removed.empty() ? "" : ", ") + model::sizeName(model::sheetDesign(doc, s), c.key);
        if (!removed.empty()) std::printf("    removed sizes: %s\n", removed.c_str());
        if (s.names) std::printf("    sizes show parameter names\n");
        if (!s.centerMarks) std::printf("    no center marks\n");
        for (const auto& issue : drawn.issues)
            std::printf("    %s [%s]: %s\n", issue.severity == Severity::Error ? "error" : "warning",
                        issue.code.c_str(), issue.message.c_str());
    }
}

bool isDrawingFile(const std::filesystem::path& out) {
    std::string ext = out.extension().string();
    for (auto& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return ext == ".pdf" || ext == ".dxf";
}

int exportDrawing(const model::Document& doc, const model::RebuildReport& report, kernel::IKernel& kernel,
                  const std::filesystem::path& out, const std::string& sheetName,
                  const std::string& viewSide) {
    std::string ext = out.extension().string();
    for (auto& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const bool pdf = ext == ".pdf";

    // One view by itself, for a cutter.
    if (!viewSide.empty()) {
        const auto side = model::parseSide(viewSide);
        if (pdf || !side) {
            std::fprintf(
                stderr,
                pdf ? "error: --view writes one view by itself as a DXF, for a cutter. Use a name ending "
                      "in .dxf, or leave --view out to put the drawing sheets in the PDF.\n"
                    : "error: --view is a side: front, back, left, right, top, bottom or iso.\n");
            return 2;
        }
        const auto view = model::drawView(doc, report, kernel, *side, false);
        if (auto issues = io::writeViewDxf(view, out); !issues.empty()) {
            printIssues(issues);
            return 1;
        }
        std::printf("wrote %s: the %s view at 1:1, %s x %s mm, %s\n", out.string().c_str(),
                    model::sideName(*side), mm(view.size.x).c_str(), mm(view.size.y).c_str(),
                    plural(view.visible.size(), "line", "lines").c_str());
        return 0;
    }

    const auto& sheets = doc.drawings().sheets;
    if (sheets.empty()) {
        std::fprintf(stderr,
                     "error [export.no_sheet]: %s has no drawing sheets to export. Add one with "
                     "drawing.add_sheet%s.\n",
                     doc.name().c_str(), pdf ? "" : ", or export one view by itself with --view top");
        return 1;
    }
    std::vector<const model::Sheet*> which;
    for (const auto& s : sheets)
        if (sheetName.empty() || s.name == sheetName) which.push_back(&s);
    if (which.empty()) {
        std::string names;
        for (const auto& s : sheets) names += (names.empty() ? "" : ", ") + s.name;
        std::fprintf(stderr, "error: %s has no sheet called %s. Its sheets are: %s.\n", doc.name().c_str(),
                     sheetName.c_str(), names.c_str());
        return 1;
    }
    if (!pdf && which.size() > 1) which.erase(which.begin() + 1, which.end());  // a DXF holds one sheet

    std::vector<model::DrawnSheet> drawn;
    for (const auto* s : which) {
        drawn.push_back(model::drawSheet(doc, report, kernel, *s));
        printIssues(drawn.back().issues);
    }
    const auto issues = pdf ? io::writePdf(drawn, doc.name(), out) : io::writeDxf(drawn.front(), out);
    if (!issues.empty()) {
        printIssues(issues);
        return 1;
    }
    std::string what;
    for (const auto& d : drawn)
        what += (what.empty() ? "" : ", ") + d.name + " at " + model::scaleText(d.scale);
    std::printf("wrote %s: %s\n", out.string().c_str(), what.c_str());
    if (!pdf && sheets.size() > 1 && sheetName.empty())
        std::printf("(a DXF holds one sheet: pick another with --sheet \"%s\")\n", sheets[1].name.c_str());
    return 0;
}

}  // namespace sb::cli
