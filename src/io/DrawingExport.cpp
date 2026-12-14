// Drawings out of SketchBillet: PDF and DXF, written by hand (see DrawingExport.h).
// Every number goes through to_chars, so the computer's language can't turn 0.5
// into 0,5, and the same drawing always gives the same bytes.

#include "sb/io/DrawingExport.h"

#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "Zip.h"
#include "sb/io/SketchBilletFile.h"

namespace sb::io {

namespace {

constexpr double kPi = 3.14159265358979323846;

// A number, rounded to 0.0001, as short as it can be written: 12.5, not 12.5000.
std::string num(double v) {
    v = std::round(v * 1e4) / 1e4;
    if (v == 0) v = 0;  // no -0
    char buf[32];
    const auto r = std::to_chars(buf, buf + sizeof buf, v);
    return std::string(buf, r.ptr);
}

// UTF-8 into Windows-1252, the letters both Helvetica in a PDF and a DXF know;
// any other letter is "?".
std::string windows1252(const std::string& utf8) {
    static const std::array<std::pair<std::uint32_t, unsigned char>, 27> high = {{
        {0x20AC, 0x80}, {0x201A, 0x82}, {0x0192, 0x83}, {0x201E, 0x84}, {0x2026, 0x85}, {0x2020, 0x86},
        {0x2021, 0x87}, {0x02C6, 0x88}, {0x2030, 0x89}, {0x0160, 0x8A}, {0x2039, 0x8B}, {0x0152, 0x8C},
        {0x017D, 0x8E}, {0x2018, 0x91}, {0x2019, 0x92}, {0x201C, 0x93}, {0x201D, 0x94}, {0x2022, 0x95},
        {0x2013, 0x96}, {0x2014, 0x97}, {0x02DC, 0x98}, {0x2122, 0x99}, {0x0161, 0x9A}, {0x203A, 0x9B},
        {0x0153, 0x9C}, {0x017E, 0x9E}, {0x0178, 0x9F},
    }};
    std::string out;
    for (std::size_t i = 0; i < utf8.size();) {
        const auto c = static_cast<unsigned char>(utf8[i]);
        std::uint32_t cp = 0;
        int more = 0;
        if (c < 0x80) {
            cp = c;
        } else if ((c & 0xE0) == 0xC0) {
            cp = c & 0x1F;
            more = 1;
        } else if ((c & 0xF0) == 0xE0) {
            cp = c & 0x0F;
            more = 2;
        } else if ((c & 0xF8) == 0xF0) {
            cp = c & 0x07;
            more = 3;
        } else {
            out += '?';  // not UTF-8
            ++i;
            continue;
        }
        ++i;
        for (int k = 0; k < more && i < utf8.size(); ++k, ++i)
            cp = (cp << 6) | (static_cast<unsigned char>(utf8[i]) & 0x3F);
        if (cp < 0x80 || (cp >= 0xA0 && cp <= 0xFF)) {
            out += static_cast<char>(cp);
            continue;
        }
        char mapped = '?';
        for (const auto& [code, byte] : high)
            if (code == cp) mapped = static_cast<char>(byte);
        out += mapped;
    }
    return out;
}

// ---- PDF ------------------------------------------------------------------------

// Helvetica's capital letters are 0.718 of its size tall.
constexpr double kCapHeight = 0.718;

// A PDF string: ( ) and \ escaped, and anything outside plain ASCII as \ooo.
std::string pdfString(const std::string& text1252) {
    std::string out = "(";
    for (const char ch : text1252) {
        const auto c = static_cast<unsigned char>(ch);
        if (c == '(' || c == ')' || c == '\\') {
            out += '\\';
            out += ch;
        } else if (c < 32 || c > 126) {
            char buf[8];
            std::snprintf(buf, sizeof buf, "\\%03o", c);
            out += buf;
        } else {
            out += ch;
        }
    }
    return out + ")";
}

void pdfCurve(std::string& s, const kernel::Curve2& curve) {
    const auto pt = [&](double x, double y) { return num(x) + " " + num(y); };
    const auto arc = [&](const kernel::Point2& c, double r, double a0, double a1, bool start) {
        // Bezier curves, a quarter turn or less each.
        const int n = std::max(1, static_cast<int>(std::ceil((a1 - a0) / (kPi / 2) - 1e-9)));
        const double step = (a1 - a0) / n, k = 4.0 / 3.0 * std::tan(step / 4);
        if (start) s += pt(c.x + r * std::cos(a0), c.y + r * std::sin(a0)) + " m\n";
        for (int i = 0; i < n; ++i) {
            const double b0 = a0 + i * step, b1 = b0 + step;
            const double x0 = c.x + r * std::cos(b0), y0 = c.y + r * std::sin(b0);
            const double x3 = c.x + r * std::cos(b1), y3 = c.y + r * std::sin(b1);
            s += pt(x0 - k * r * std::sin(b0), y0 + k * r * std::cos(b0)) + " " +
                 pt(x3 + k * r * std::sin(b1), y3 - k * r * std::cos(b1)) + " " + pt(x3, y3) + " c\n";
        }
    };
    if (const auto* l = std::get_if<kernel::Line2>(&curve)) {
        s += pt(l->start.x, l->start.y) + " m " + pt(l->end.x, l->end.y) + " l S\n";
    } else if (const auto* a = std::get_if<kernel::Arc2>(&curve)) {
        arc(a->center, a->radius, a->startAngle, a->endAngle, true);
        s += "S\n";
    } else if (const auto* c = std::get_if<kernel::Circle2>(&curve)) {
        arc(c->center, c->radius, 0, 2 * kPi, true);
        s += "h S\n";
    } else {
        const auto& p = std::get<kernel::Polyline2>(curve).points;
        for (std::size_t i = 0; i < p.size(); ++i) s += pt(p[i].x, p[i].y) + (i ? " l\n" : " m\n");
        s += "S\n";
    }
}

// A filled dot, like a balloon's leader's end.
void pdfDot(std::string& s, const kernel::Point2& at, double radius) {
    std::string path;
    pdfCurve(path, kernel::Circle2{at, radius});
    s += path.substr(0, path.size() - 4) + "h f\n";  // filled, not stroked
}

void pdfPen(std::string& s, model::Pen pen) {
    const char* dashes = pen == model::Pen::Hidden   ? "[3 1.5] 0 d\n"
                         : pen == model::Pen::Center ? "[8 1.5 1.5 1.5] 0 d\n"
                                                     : "[] 0 d\n";
    s += num(model::penWidth(pen)) + " w " + dashes;
}

void pdfText(std::string& s, const model::SheetText& t) {
    const std::string text = windows1252(t.text);
    const double size = t.height / kCapHeight;
    const double wide = model::textWidth(t.text, t.height);
    const double dx = t.align == model::TextAlign::Center  ? -wide / 2
                      : t.align == model::TextAlign::Right ? -wide
                                                           : 0;
    if (t.angle == 0) {
        s += "BT /F1 " + num(size) + " Tf " + num(t.at.x + dx) + " " + num(t.at.y) + " Td " +
             pdfString(text) + " Tj ET\n";
        return;
    }
    const double c = std::cos(t.angle), n = std::sin(t.angle);
    s += "BT /F1 " + num(size) + " Tf " + num(c) + " " + num(n) + " " + num(-n) + " " + num(c) + " " +
         num(t.at.x + c * dx) + " " + num(t.at.y + n * dx) + " Tm " + pdfString(text) + " Tj ET\n";
}

// One page's drawing, in mm: the PDF's points are 72 to the inch.
std::string pageContent(const model::DrawnSheet& sheet) {
    std::string s = "q\n" + num(72 / 25.4) + " 0 0 " + num(72 / 25.4) + " 0 0 cm\n1 J 1 j\n";
    for (const auto pen : {model::Pen::Border, model::Pen::Thin}) {
        pdfPen(s, pen);
        for (const auto& l : sheet.frame)
            if (l.pen == pen) pdfCurve(s, l.curve);
    }
    pdfPen(s, model::Pen::Hidden);
    for (const auto& v : sheet.views)
        for (const auto& l : v.hidden) pdfCurve(s, l.curve);
    pdfPen(s, model::Pen::Visible);
    for (const auto& v : sheet.views)
        for (const auto& l : v.visible) pdfCurve(s, l.curve);
    pdfPen(s, model::Pen::Hatch);
    for (const auto& v : sheet.views)
        for (const auto& l : v.hatch) pdfCurve(s, l.curve);
    pdfPen(s, model::Pen::Center);
    for (const auto& v : sheet.views)
        for (const auto& l : v.centerLines) pdfCurve(s, l.curve);
    pdfPen(s, model::Pen::Thin);
    for (const auto& v : sheet.views)
        for (const auto& l : v.threads) pdfCurve(s, l.curve);
    const auto pt = [](const kernel::Point2& p) { return num(p.x) + " " + num(p.y); };
    // Sections' cutting lines: a center line with thick ends, and arrows.
    for (const auto pen : {model::Pen::Center, model::Pen::Cut}) {
        pdfPen(s, pen);
        for (const auto& v : sheet.views)
            for (const auto& l : v.cutLines)
                if (l.pen == pen) pdfCurve(s, l.curve);
    }
    for (const auto& v : sheet.views)
        for (const auto& a : v.cutArrows)
            s += pt(a.tip) + " m " + pt(a.left) + " l " + pt(a.right) + " l h f\n";
    pdfPen(s, model::Pen::Size);
    // An assembly's balloons: a circle with its item number, and a leader ending in a dot.
    for (const auto& v : sheet.views)
        for (const auto& b : v.balloons) {
            for (const auto& l : b.lines) pdfCurve(s, l.curve);
            pdfDot(s, b.on, 0.75);
            pdfText(s, b.text);
        }
    for (const auto& v : sheet.views)
        for (const auto& size : v.sizes) {
            if (size.gone) s += "1 0 0 RG 1 0 0 rg\n";  // red: what it measured is gone
            for (const auto& l : size.lines) pdfCurve(s, l.curve);
            for (const auto& a : size.arrows)
                s += pt(a.tip) + " m " + pt(a.left) + " l " + pt(a.right) + " l h f\n";
            pdfText(s, size.text);
            if (size.gone) s += "0 G 0 g\n";
        }
    for (const auto& t : sheet.texts) pdfText(s, t);
    return s + "Q\n";
}

// ---- DXF ------------------------------------------------------------------------

class Dxf {
public:
    /// What follows is drawn red (color 1) over its layer's color, or in its layer's color again.
    void red(bool on) { red_ = on; }

    void pair(int code, const std::string& value) { out_ += std::to_string(code) + "\n" + value + "\n"; }
    void pair(int code, double value) { pair(code, num(value)); }
    void point(int code, double x, double y) {
        pair(code, x);
        pair(code + 10, y);
        pair(code + 20, 0.0);
    }

    void curve(const kernel::Curve2& c, const std::string& layer) {
        const auto deg = [](double a) { return a * 180 / kPi; };
        if (const auto* l = std::get_if<kernel::Line2>(&c)) {
            pair(0, "LINE");
            onLayer(layer);
            point(10, l->start.x, l->start.y);
            point(11, l->end.x, l->end.y);
        } else if (const auto* a = std::get_if<kernel::Arc2>(&c)) {
            pair(0, "ARC");
            onLayer(layer);
            point(10, a->center.x, a->center.y);
            pair(40, a->radius);
            pair(50, deg(std::fmod(a->startAngle, 2 * kPi)));
            pair(51, deg(std::fmod(a->endAngle, 2 * kPi)));
        } else if (const auto* ci = std::get_if<kernel::Circle2>(&c)) {
            pair(0, "CIRCLE");
            onLayer(layer);
            point(10, ci->center.x, ci->center.y);
            pair(40, ci->radius);
        } else {
            auto p = std::get<kernel::Polyline2>(c).points;
            const bool closed =
                p.size() > 2 && std::hypot(p.front().x - p.back().x, p.front().y - p.back().y) < 1e-9;
            if (closed) p.pop_back();
            pair(0, "POLYLINE");
            onLayer(layer);
            pair(66, "1");
            point(10, 0, 0);
            pair(70, closed ? "1" : "0");
            for (const auto& q : p) {
                pair(0, "VERTEX");
                onLayer(layer);
                point(10, q.x, q.y);
            }
            pair(0, "SEQEND");
            onLayer(layer);
        }
    }

    void text(const model::SheetText& t, const std::string& layer = "TEXT") {
        pair(0, "TEXT");
        onLayer(layer);
        point(10, t.at.x, t.at.y);
        pair(40, t.height);
        pair(1, windows1252(t.text));
        if (t.angle != 0) pair(50, t.angle * 180 / kPi);
        if (t.align != model::TextAlign::Left) {
            pair(72, t.align == model::TextAlign::Center ? "1" : "2");
            point(11, t.at.x, t.at.y);
        }
    }

    // The start of the file: R12, mm, its extent, and the line types, layers and
    // text style its entities use. Then the entities.
    void begin(const kernel::Point2& lo, const kernel::Point2& hi) {
        pair(0, "SECTION");
        pair(2, "HEADER");
        pair(9, "$ACADVER");
        pair(1, "AC1009");
        pair(9, "$DWGCODEPAGE");
        pair(3, "ANSI_1252");
        pair(9, "$INSBASE");
        point(10, 0, 0);
        pair(9, "$EXTMIN");
        point(10, lo.x, lo.y);
        pair(9, "$EXTMAX");
        point(10, hi.x, hi.y);
        pair(0, "ENDSEC");
        pair(0, "SECTION");
        pair(2, "TABLES");
        pair(0, "TABLE");
        pair(2, "LTYPE");
        pair(70, "3");
        lineType("CONTINUOUS", "Solid line", {});
        lineType("HIDDEN", "Hidden __ __ __", {3.0, -1.5});
        lineType("CENTER", "Center ____ _ ____ _", {8.0, -1.5, 1.5, -1.5});
        pair(0, "ENDTAB");
        pair(0, "TABLE");
        pair(2, "LAYER");
        pair(70, "10");
        // Colors: 7 black (white on a dark screen), 5 blue, 8 gray, 3 green, 4 cyan, 1 red, 6 magenta.
        layer("0", 7, "CONTINUOUS");
        layer("VISIBLE", 7, "CONTINUOUS");
        layer("HIDDEN", 5, "HIDDEN");
        layer("BORDER", 8, "CONTINUOUS");
        layer("TEXT", 3, "CONTINUOUS");
        layer("SIZES", 4, "CONTINUOUS");
        layer("CENTER", 1, "CENTER");
        layer("HATCH", 8, "CONTINUOUS");
        layer("SECTION", 6, "CONTINUOUS");
        layer("THREADS", 8, "CONTINUOUS");
        pair(0, "ENDTAB");
        pair(0, "TABLE");
        pair(2, "STYLE");
        pair(70, "1");
        pair(0, "STYLE");
        pair(2, "STANDARD");
        pair(70, "0");
        pair(40, 0.0);
        pair(41, 1.0);
        pair(50, 0.0);
        pair(71, "0");
        pair(42, 2.5);
        pair(3, "txt");
        pair(4, "");
        pair(0, "ENDTAB");
        pair(0, "ENDSEC");
        pair(0, "SECTION");
        pair(2, "ENTITIES");
    }

    // A filled arrowhead.
    void arrow(const model::SheetArrow& a, const std::string& layer = "SIZES") {
        pair(0, "SOLID");
        onLayer(layer);
        point(10, a.tip.x, a.tip.y);
        point(11, a.left.x, a.left.y);
        point(12, a.right.x, a.right.y);
        point(13, a.right.x, a.right.y);
    }

    std::string end() {
        pair(0, "ENDSEC");
        pair(0, "EOF");
        return std::move(out_);
    }

private:
    // An entity's layer, and red over its color when red() says so.
    void onLayer(const std::string& layer) {
        pair(8, layer);
        if (red_) pair(62, "1");
    }

    bool red_ = false;
    void lineType(const std::string& name, const std::string& description,
                  const std::vector<double>& dashes) {
        double total = 0;
        for (double d : dashes) total += std::abs(d);
        pair(0, "LTYPE");
        pair(2, name);
        pair(70, "0");
        pair(3, description);
        pair(72, "65");
        pair(73, std::to_string(dashes.size()));
        pair(40, total);
        for (double d : dashes) pair(49, d);
    }
    void layer(const std::string& name, int color, const std::string& lineType) {
        pair(0, "LAYER");
        pair(2, name);
        pair(70, "0");
        pair(62, std::to_string(color));
        pair(6, lineType);
    }

    std::string out_;
};

Diagnostics save(const std::string& text, const std::filesystem::path& path) {
    const Bytes bytes(text.begin(), text.end());
    return zip::writeAtomically(bytes, path,
                                {"export.cant_write",
                                 Severity::Error,
                                 "SketchBillet couldn't write " + path.filename().string() +
                                     ". Check that the folder exists, that you're allowed to save there, and "
                                     "that the disk isn't full.",
                                 {}});
}

}  // namespace

std::string pdfBytes(const std::vector<model::DrawnSheet>& sheets, const std::string& title) {
    // Objects: 1 the catalog, 2 the page list, 3 the font, 4 the title; then each
    // page and its drawing.
    std::vector<std::string> objects;
    std::string kids;
    for (std::size_t i = 0; i < sheets.size(); ++i)
        kids += (i ? " " : "") + std::to_string(5 + 2 * i) + " 0 R";
    objects.push_back("<< /Type /Catalog /Pages 2 0 R >>");
    objects.push_back("<< /Type /Pages /Kids [" + kids + "] /Count " + std::to_string(sheets.size()) + " >>");
    objects.push_back("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>");
    objects.push_back("<< /Title " + pdfString(windows1252(title)) + " /Producer (SketchBillet) >>");
    for (std::size_t i = 0; i < sheets.size(); ++i) {
        const auto& sheet = sheets[i];
        const double k = 72 / 25.4;
        objects.push_back("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " + num(sheet.size.x * k) + " " +
                          num(sheet.size.y * k) + "] /Resources << /Font << /F1 3 0 R >> >> /Contents " +
                          std::to_string(6 + 2 * i) + " 0 R >>");
        const std::string content = pageContent(sheet);
        objects.push_back("<< /Length " + std::to_string(content.size()) + " >>\nstream\n" + content +
                          "endstream");
    }
    std::string out = "%PDF-1.4\n%\xE2\xE3\xCF\xD3\n";
    std::vector<std::size_t> offsets;
    for (std::size_t i = 0; i < objects.size(); ++i) {
        offsets.push_back(out.size());
        out += std::to_string(i + 1) + " 0 obj\n" + objects[i] + "\nendobj\n";
    }
    const std::size_t xref = out.size();
    out += "xref\n0 " + std::to_string(objects.size() + 1) + "\n0000000000 65535 f \n";
    for (const auto offset : offsets) {
        char line[24];
        std::snprintf(line, sizeof line, "%010zu 00000 n \n", offset);
        out += line;
    }
    out += "trailer\n<< /Size " + std::to_string(objects.size() + 1) +
           " /Root 1 0 R /Info 4 0 R >>\nstartxref\n" + std::to_string(xref) + "\n%%EOF\n";
    return out;
}

Diagnostics writePdf(const std::vector<model::DrawnSheet>& sheets, const std::string& title,
                     const std::filesystem::path& path) {
    if (sheets.empty())
        return {{"export.no_sheet",
                 Severity::Error,
                 title + " has no drawing sheets to put in a PDF. Add one with drawing.add_sheet.",
                 {}}};
    return save(pdfBytes(sheets, title), path);
}

std::string dxfBytes(const model::DrawnSheet& sheet) {
    Dxf dxf;
    dxf.begin({0, 0}, sheet.size);
    for (const auto& l : sheet.frame) dxf.curve(l.curve, "BORDER");
    for (const auto& v : sheet.views) {
        for (const auto& l : v.visible) dxf.curve(l.curve, "VISIBLE");
        for (const auto& l : v.hidden) dxf.curve(l.curve, "HIDDEN");
        for (const auto& l : v.centerLines) dxf.curve(l.curve, "CENTER");
        for (const auto& l : v.hatch) dxf.curve(l.curve, "HATCH");
        for (const auto& l : v.threads) dxf.curve(l.curve, "THREADS");
        // A cutting line's chain on CENTER, its thick ends and arrows on SECTION.
        for (const auto& l : v.cutLines)
            dxf.curve(l.curve, l.pen == model::Pen::Center ? "CENTER" : "SECTION");
        for (const auto& a : v.cutArrows) dxf.arrow(a, "SECTION");
        // Balloons, on SIZES: a circle, a leader, a small circle for its dot, and the item number.
        for (const auto& b : v.balloons) {
            for (const auto& l : b.lines) dxf.curve(l.curve, "SIZES");
            dxf.curve(kernel::Circle2{b.on, 0.75}, "SIZES");
            dxf.text(b.text, "SIZES");
        }
        for (const auto& size : v.sizes) {
            dxf.red(size.gone);  // what it measured is gone
            for (const auto& l : size.lines) dxf.curve(l.curve, "SIZES");
            for (const auto& a : size.arrows) dxf.arrow(a);
            dxf.text(size.text, "SIZES");
            dxf.red(false);
        }
    }
    for (const auto& t : sheet.texts) dxf.text(t);
    return dxf.end();
}

Diagnostics writeDxf(const model::DrawnSheet& sheet, const std::filesystem::path& path) {
    return save(dxfBytes(sheet), path);
}

std::string viewDxfBytes(const model::DrawnView& view) {
    Dxf dxf;
    dxf.begin({view.at.x - view.size.x / 2, view.at.y - view.size.y / 2},
              {view.at.x + view.size.x / 2, view.at.y + view.size.y / 2});
    for (const auto& l : view.visible) dxf.curve(l.curve, "VISIBLE");
    for (const auto& l : view.hidden) dxf.curve(l.curve, "HIDDEN");
    return dxf.end();
}

Diagnostics writeViewDxf(const model::DrawnView& view, const std::filesystem::path& path) {
    if (view.visible.empty() && view.hidden.empty())
        return {{"export.empty",
                 Severity::Error,
                 "There's nothing to put in the DXF: the design has no finished bodies yet.",
                 {}}};
    return save(viewDxfBytes(view), path);
}

}  // namespace sb::io
