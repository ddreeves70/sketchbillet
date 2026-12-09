// The PDF and DXF writers, on a sheet made by hand: page sizes, pens, curves,
// text (escaped, in Windows-1252), the PDF's cross-reference table, the DXF's
// layers, and the same bytes every time. tools/drawings/check_exports.py reads
// real exports back with outside programs.

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <filesystem>
#include <string>

#include "sb/io/DrawingExport.h"

using namespace sb;
using model::Pen;

namespace {

std::size_t count(const std::string& text, const std::string& what) {
    std::size_t n = 0;
    for (auto at = text.find(what); at != std::string::npos; at = text.find(what, at + what.size())) ++n;
    return n;
}

model::DrawnSheet sheet() {
    model::DrawnSheet s;
    s.name = "Sheet 1";
    s.size = {279.4, 215.9};  // Letter, landscape
    s.frame.push_back({kernel::Line2{{10, 10}, {269.4, 10}}, Pen::Border});
    s.frame.push_back({kernel::Circle2{{250, 20}, 4}, Pen::Thin});
    model::DrawnView v;
    v.name = "Front";
    v.visible.push_back({kernel::Line2{{50, 50}, {90, 50}}});
    v.visible.push_back({kernel::Arc2{{70, 70}, 10, 3.14159265358979 / 2, 3.14159265358979}});
    v.visible.push_back({kernel::Polyline2{{{0, 0}, {10, 0}, {10, 10}, {0, 0}}}});
    v.hidden.push_back({kernel::Line2{{60, 50}, {60, 60}}});
    s.views.push_back(v);
    s.texts.push_back({{20, 20}, 3.5, "Drawn by: Zoë (me) \\o/", model::TextAlign::Left});
    s.texts.push_back({{70, 40}, 3.5, "Front", model::TextAlign::Center});
    s.texts.push_back({{70, 30}, 3.5, "日本", model::TextAlign::Right});
    return s;
}

}  // namespace

TEST_CASE("a PDF has a page of each sheet's real size, drawn in mm", "[io][drawing]") {
    auto two = sheet();
    two.size = {210, 297};  // A4, portrait
    const std::string pdf = io::pdfBytes({sheet(), two}, "Bracket");
    REQUIRE(pdf.rfind("%PDF-1.4\n", 0) == 0);
    CHECK(pdf.find("/Count 2") != std::string::npos);
    // Letter is 792 x 612 points; A4 595.2756 x 841.8898.
    CHECK(pdf.find("/MediaBox [0 0 792 612]") != std::string::npos);
    CHECK(pdf.find("/MediaBox [0 0 595.2756 841.8898]") != std::string::npos);
    // Drawn in mm: 72 / 25.4 points each.
    CHECK(pdf.find("2.8346 0 0 2.8346 0 0 cm") != std::string::npos);
    // The pens: visible 0.5 mm, hidden 0.25 mm and dashed, the border 0.7 mm.
    CHECK(pdf.find("0.5 w [] 0 d") != std::string::npos);
    CHECK(pdf.find("0.25 w [3 1.5] 0 d") != std::string::npos);
    CHECK(pdf.find("0.7 w [] 0 d") != std::string::npos);
    CHECK(pdf.find("50 50 m 90 50 l S") != std::string::npos);
    // A circle is four curves, a quarter-turn arc one.
    CHECK(count(pdf, " c\n") == 2 * (4 + 1));
    // Text: Helvetica, ( ) and \ escaped, ë in Windows-1252, other letters as ?.
    CHECK(pdf.find("/BaseFont /Helvetica /Encoding /WinAnsiEncoding") != std::string::npos);
    CHECK(pdf.find("(Drawn by: Zo\\353 \\(me\\) \\\\o/) Tj") != std::string::npos);
    CHECK(pdf.find("(\?\?) Tj") != std::string::npos);
    CHECK(pdf.find("/Title (Bracket)") != std::string::npos);
    // Centered: "Front" is 2.334 em wide (F 611 + r 333 + o 556 + n 556 + t 278
    // thousandths), at 3.5 / 0.718 = 4.8747 mm: 11.3774 mm, so it starts at 70 - 5.6887.
    CHECK(pdf.find("BT /F1 4.8747 Tf 64.3113 40 Td (Front) Tj ET") != std::string::npos);

    // The cross-reference table points at each object.
    const auto xref = pdf.find("\nxref\n");
    REQUIRE(xref != std::string::npos);
    const auto start = std::stoul(pdf.substr(pdf.find("startxref\n") + 10));
    CHECK(start == xref + 1);
    const auto free = pdf.find("0000000000 65535 f \n", xref);
    REQUIRE(free == xref + std::string("\nxref\n0 9\n").size());
    for (int n = 1; n <= 8; ++n) {  // each entry is 20 bytes
        const auto offset = std::stoul(pdf.substr(free + 20 * static_cast<std::size_t>(n), 10));
        const std::string object = std::to_string(n) + " 0 obj";
        CHECK(pdf.compare(offset, object.size(), object) == 0);
    }

    // The same sheets, the same bytes.
    CHECK(io::pdfBytes({sheet(), two}, "Bracket") == pdf);
}

TEST_CASE("a DXF puts each line on its layer, exact", "[io][drawing]") {
    const std::string dxf = io::dxfBytes(sheet());
    CHECK(dxf.find("$ACADVER\n1\nAC1009\n") != std::string::npos);
    CHECK(dxf.find("2\nHIDDEN\n70\n0\n62\n5\n6\nHIDDEN\n") !=
          std::string::npos);  // the HIDDEN layer is dashed
    CHECK(dxf.find("0\nLINE\n8\nVISIBLE\n10\n50\n20\n50\n30\n0\n11\n90\n21\n50\n") != std::string::npos);
    CHECK(dxf.find("0\nLINE\n8\nHIDDEN\n10\n60\n") != std::string::npos);
    CHECK(dxf.find("0\nCIRCLE\n8\nBORDER\n10\n250\n20\n20\n30\n0\n40\n4\n") != std::string::npos);
    // An arc's angles are in degrees.
    CHECK(dxf.find("0\nARC\n8\nVISIBLE\n10\n70\n20\n70\n30\n0\n40\n10\n50\n90\n51\n180\n") !=
          std::string::npos);
    // A closed polyline is closed (70 = 1), its last point not repeated.
    CHECK(dxf.find("0\nPOLYLINE\n8\nVISIBLE\n66\n1\n10\n0\n20\n0\n30\n0\n70\n1\n") != std::string::npos);
    CHECK(count(dxf, "0\nVERTEX\n") == 3);
    // Text: centered with 72 = 1 and its point again in 11; letters in Windows-1252.
    CHECK(dxf.find("1\nFront\n72\n1\n11\n70\n21\n40\n") != std::string::npos);
    CHECK(dxf.find("1\nDrawn by: Zo\xEB (me) \\o/\n") != std::string::npos);
    CHECK(dxf.substr(dxf.size() - 6) == "0\nEOF\n");
    CHECK(io::dxfBytes(sheet()) == dxf);
}

TEST_CASE("sizes and center marks have their own pens and layers", "[io][drawing]") {
    auto s = sheet();
    auto& v = s.views.front();
    v.centerLines.push_back({kernel::Line2{{40, 80}, {60, 80}}, Pen::Center});
    model::DrawnSize size;
    size.lines.push_back({kernel::Line2{{30, 40}, {30, 60}}, Pen::Size});
    size.arrows.push_back({{30, 40}, {29.5, 43}, {30.5, 43}});
    size.text = {{29, 50}, 3.5, "20.00", model::TextAlign::Center, std::acos(0.0)};  // a quarter turn
    v.sizes.push_back(size);

    const std::string pdf = io::pdfBytes({s}, "Bracket");
    // Center lines: 0.25 mm, 8 mm dashes and 1.5 mm ones, 1.5 mm apart.
    CHECK(pdf.find("0.25 w [8 1.5 1.5 1.5] 0 d\n40 80 m 60 80 l S") != std::string::npos);
    // A size's lines: 0.25 mm, solid; its arrowhead filled.
    CHECK(pdf.find("0.25 w [] 0 d\n30 40 m 30 60 l S") != std::string::npos);
    CHECK(pdf.find("30 40 m 29.5 43 l 30.5 43 l h f") != std::string::npos);
    // Its number turned a quarter turn: "20.00" is 12.1964 mm long, so it
    // starts 6.0982 mm below its middle.
    CHECK(pdf.find("Tf 0 1 -1 0 29 43.9018 Tm (20.00) Tj ET") != std::string::npos);

    const std::string dxf = io::dxfBytes(s);
    CHECK(dxf.find("2\nCENTER\n70\n0\n62\n1\n6\nCENTER\n") != std::string::npos);
    CHECK(dxf.find("2\nSIZES\n70\n0\n62\n4\n6\nCONTINUOUS\n") != std::string::npos);
    CHECK(dxf.find("0\nLINE\n8\nCENTER\n10\n40\n") != std::string::npos);
    CHECK(dxf.find("0\nLINE\n8\nSIZES\n10\n30\n20\n40\n") != std::string::npos);
    CHECK(dxf.find("0\nSOLID\n8\nSIZES\n10\n30\n20\n40\n") != std::string::npos);
    CHECK(dxf.find("0\nTEXT\n8\nSIZES\n10\n29\n20\n50\n30\n0\n40\n3.5\n1\n20.00\n50\n90\n") !=
          std::string::npos);
}

TEST_CASE("a section's hatching and cutting line go into the PDF and DXF", "[io][drawing]") {
    auto s = sheet();
    auto& v = s.views.front();
    v.hatch.push_back({kernel::Line2{{10, 10}, {14, 14}}, Pen::Hatch});
    v.cutLines.push_back({kernel::Line2{{0, 20}, {60, 20}}, Pen::Center});
    v.cutLines.push_back({kernel::Line2{{0, 20}, {0, 24}}, Pen::Cut});
    v.cutArrows.push_back({{0, 28}, {-0.7, 24}, {0.7, 24}});

    // The PDF: the hatching thin (0.25 mm), the cutting line's ends thick (0.7 mm), the arrow filled.
    const std::string pdf = io::pdfBytes({s}, "Bracket");
    const auto hatch = pdf.find("10 10 m 14 14 l S");
    REQUIRE(hatch != std::string::npos);
    CHECK(pdf.rfind("0.25 w [] 0 d", hatch) != std::string::npos);
    const auto end = pdf.find("0 20 m 0 24 l S");
    REQUIRE(end != std::string::npos);
    CHECK(pdf.rfind("0.7 w [] 0 d", end) > pdf.rfind("0.25 w", end));
    CHECK(pdf.find("0 28 m -0.7 24 l 0.7 24 l h f") != std::string::npos);
    // The DXF: the hatching on HATCH, the chain on CENTER, its ends and arrow on SECTION.
    const std::string dxf = io::dxfBytes(s);
    CHECK(dxf.find("2\nHATCH\n70\n0\n62\n8\n") != std::string::npos);
    CHECK(dxf.find("2\nSECTION\n70\n0\n62\n6\n") != std::string::npos);
    CHECK(dxf.find("0\nLINE\n8\nHATCH\n10\n10\n20\n10\n") != std::string::npos);
    CHECK(dxf.find("0\nLINE\n8\nCENTER\n10\n0\n20\n20\n") != std::string::npos);
    CHECK(dxf.find("0\nLINE\n8\nSECTION\n10\n0\n20\n20\n") != std::string::npos);
    CHECK(dxf.find("0\nSOLID\n8\nSECTION\n") != std::string::npos);
}

TEST_CASE("an assembly's balloons go into the PDF and DXF", "[io][drawing]") {
    auto s = sheet();
    model::DrawnBalloon b;
    b.item = 3;
    b.at = {120, 80};
    b.on = {100, 60};
    b.lines.push_back({kernel::Circle2{b.at, 5}, Pen::Size});
    b.lines.push_back({kernel::Line2{b.on, {116.46, 76.46}}, Pen::Size});
    b.text = {{120, 78.75}, 3.5, "3", model::TextAlign::Center};
    s.views.front().balloons.push_back(b);

    // The PDF: the leader, and a filled dot 0.75 mm in radius where it points.
    const std::string pdf = io::pdfBytes({s}, "Car");
    CHECK(pdf.find("100 60 m 116.46 76.46 l S") != std::string::npos);
    const auto dot = pdf.find("100.75 60 m");
    REQUIRE(dot != std::string::npos);
    const auto fill = pdf.find(" f\n", dot);
    REQUIRE(fill != std::string::npos);
    CHECK(pdf.substr(fill - 1, 4) == "h f\n");
    CHECK(pdf.find("(3) Tj") != std::string::npos);
    // The DXF: on the SIZES layer, with the circle, the dot and the number.
    const std::string dxf = io::dxfBytes(s);
    CHECK(dxf.find("0\nLINE\n8\nSIZES\n10\n100\n20\n60\n") != std::string::npos);
    CHECK(dxf.find("0\nCIRCLE\n8\nSIZES\n10\n120\n20\n80\n") != std::string::npos);
    CHECK(dxf.find("0\nCIRCLE\n8\nSIZES\n10\n100\n20\n60\n") != std::string::npos);
    CHECK(dxf.find("\n1\n3\n") != std::string::npos);
}

TEST_CASE("a size whose edges are gone is red, and an angle's arc is an arc", "[io][drawing]") {
    auto s = sheet();
    model::DrawnSize size;
    size.kind = model::SizeKind::Angle;
    size.gone = true;
    size.lines.push_back({kernel::Arc2{{30, 40}, 20, 0, std::acos(0.0)}, Pen::Size});
    size.text = {{45, 55}, 3.5, "90\xC2\xB0", model::TextAlign::Center, 0};
    s.views.front().sizes.push_back(size);

    // The PDF draws it red, then black again; the degree sign is Windows-1252's 0xB0 (octal 260).
    const std::string pdf = io::pdfBytes({s}, "Bracket");
    const auto red = pdf.find("1 0 0 RG 1 0 0 rg\n");
    REQUIRE(red != std::string::npos);
    CHECK(pdf.find("(90\\260) Tj", red) < pdf.find("0 G 0 g\n", red));
    // The DXF: on its layer, red over the layer's color (62 1), the arc from 0 to 90 degrees.
    const std::string dxf = io::dxfBytes(s);
    CHECK(dxf.find("0\nARC\n8\nSIZES\n62\n1\n10\n30\n20\n40\n30\n0\n40\n20\n50\n0\n51\n90\n") !=
          std::string::npos);
    CHECK(dxf.find("0\nTEXT\n8\nSIZES\n62\n1\n") != std::string::npos);
    CHECK(count(dxf, "\n62\n1\n10\n") == 2);  // its arc and its number, nothing else
}

TEST_CASE("a view by itself goes into a DXF at 1:1", "[io][drawing]") {
    model::DrawnView v;
    v.at = {30, 20};
    v.size = {60, 40};
    v.visible.push_back({kernel::Circle2{{30, 20}, 8}});
    const std::string dxf = io::viewDxfBytes(v);
    CHECK(dxf.find("$EXTMIN\n10\n0\n20\n0\n") != std::string::npos);
    CHECK(dxf.find("$EXTMAX\n10\n60\n20\n40\n") != std::string::npos);
    CHECK(dxf.find("0\nCIRCLE\n8\nVISIBLE\n10\n30\n20\n20\n30\n0\n40\n8\n") != std::string::npos);
}

TEST_CASE("exports that can't be made say why", "[io][drawing]") {
    const auto folder = std::filesystem::temp_directory_path() / "sb_no_such_folder" / "deeper";
    CHECK(io::writePdf({}, "Bracket", "out.pdf").front().code == "export.no_sheet");
    CHECK(io::writeViewDxf({}, "out.dxf").front().code == "export.empty");
    CHECK(io::writePdf({sheet()}, "Bracket", folder / "out.pdf").front().code == "export.cant_write");
    CHECK(io::writeDxf(sheet(), folder / "out.dxf").front().code == "export.cant_write");
}
