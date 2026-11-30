#include "Drawings.h"

#include "sb/model/DrawingLayout.h"

#include <cstdio>
#include <cstdlib>
#include <string>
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

void printSheets(const model::Document& doc, const model::RebuildReport& report, kernel::IKernel& kernel) {
    const auto& d = doc.drawings();
    if (d.empty()) {
        std::printf("%s has no drawing sheets. Add one with drawing.add_sheet.\n", doc.name().c_str());
        return;
    }
    std::printf("Drawings, %s-angle projection:\n", model::projectionName(*d.projection));
    for (const auto& s : d.sheets) {
        const auto drawn = model::drawSheet(doc, report, kernel, s);
        std::printf("  %s: %s %s, %s x %s mm, scale %s%s\n", s.name.c_str(), model::paperName(s.paper),
                    s.portrait ? "portrait" : "landscape", mm(drawn.size.x).c_str(), mm(drawn.size.y).c_str(),
                    model::scaleText(drawn.scale).c_str(), drawn.scalePicked ? " (picked by itself)" : "");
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
            how += ", at " + mm(w.at.x) + ", " + mm(w.at.y) + " mm";
            if (w.placedByItself) how += " (placed by itself)";
            how += ", " + mm(w.size.x) + " x " + mm(w.size.y) + " mm, " +
                   plural(w.visible.size(), "line", "lines");
            if (v.hidden) how += ", " + std::to_string(w.hidden.size()) + " hidden";
            if (v.smooth) how += ", smooth edges";
            std::printf("    %-10s %s\n", v.name.c_str(), how.c_str());
        }
        for (const auto& issue : drawn.issues)
            std::printf("    %s [%s]: %s\n", issue.severity == Severity::Error ? "error" : "warning",
                        issue.code.c_str(), issue.message.c_str());
    }
}

}  // namespace sb::cli
