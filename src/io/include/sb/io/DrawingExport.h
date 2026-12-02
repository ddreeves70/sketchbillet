#pragma once

/// @file
/// Drawings out of SketchBillet: a PDF with each sheet as a page of its real size,
/// and a DXF of one sheet, or of one view by itself at 1:1 for a cutter. Our own
/// small writers (docs/design/drawings.md, "PDF and DXF"): deterministic, so the
/// same drawing always gives the same bytes.

#include <filesystem>
#include <string>
#include <vector>

#include "sb/core/Diagnostic.h"
#include "sb/model/DrawingLayout.h"

namespace sb::io {

/// Writes sheets as a PDF: one page each, of the sheet's real size, its lines as
/// lines (not a picture), so it prints sharp and measures true at 100%. Visible
/// lines are 0.5 mm wide, hidden lines 0.25 mm and dashed, sizes and center
/// lines 0.25 mm (center lines long-and-short dashed); text is Helvetica, so
/// nothing is embedded. Letters outside Windows-1252 (Latin, with accents) show
/// as "?".
/// @code
/// std::vector<model::DrawnSheet> sheets;
/// for (const auto& s : doc.drawings().sheets) sheets.push_back(model::drawSheet(doc, report, kernel, s));
/// io::writePdf(sheets, doc.name(), "bracket.pdf");
/// @endcode
/// @param sheets The sheets, drawn, in page order. At least one.
/// @param title The PDF's title, shown by PDF readers: the design's name.
/// @param path Where to write it.
/// @return Nothing if it worked; export.no_sheet if there are no sheets, or
///         export.cant_write if the file couldn't be written.
Diagnostics writePdf(const std::vector<model::DrawnSheet>& sheets, const std::string& title,
                     const std::filesystem::path& path);

/// Gives a PDF's bytes, as writePdf() writes them.
/// @param sheets The sheets, drawn, in page order.
/// @param title The PDF's title.
/// @return The file's bytes.
std::string pdfBytes(const std::vector<model::DrawnSheet>& sheets, const std::string& title);

/// Writes one sheet as a DXF (AutoCAD R12, which every CAD program reads), in mm
/// with the sheet's bottom left corner at 0, 0: its lines on layers VISIBLE,
/// HIDDEN (dashed), CENTER (long and short dashes), SIZES (each size's lines,
/// filled arrowheads and number), BORDER and TEXT, lines and circles exact.
/// @param sheet The sheet, drawn.
/// @param path Where to write it.
/// @return Nothing if it worked, or export.cant_write.
Diagnostics writeDxf(const model::DrawnSheet& sheet, const std::filesystem::path& path);

/// Writes one view by itself as a DXF, at 1:1 with the model's 0, 0, 0 at 0, 0
/// (see model::drawView()): a flat part's outline for a laser cutter, a vinyl
/// cutter or a CNC router. Its lines are on layer VISIBLE (and HIDDEN, if it has any).
/// @param view The view, at 1:1.
/// @param path Where to write it.
/// @return Nothing if it worked; export.empty if the view has no lines (nothing
///         built), or export.cant_write.
Diagnostics writeViewDxf(const model::DrawnView& view, const std::filesystem::path& path);

/// Gives a sheet's DXF bytes, as writeDxf() writes them.
/// @param sheet The sheet, drawn.
/// @return The file's text.
std::string dxfBytes(const model::DrawnSheet& sheet);

/// Gives one view's DXF bytes, as writeViewDxf() writes them.
/// @param view The view, at 1:1.
/// @return The file's text.
std::string viewDxfBytes(const model::DrawnView& view);

}  // namespace sb::io
