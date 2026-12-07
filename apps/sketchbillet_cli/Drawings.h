#pragma once

// The command line's side of drawings: what new drawings start with, from the
// computer's country, and listing a design's sheets.

#include <filesystem>
#include <string>
#include <string_view>

#include "sb/model/Document.h"

namespace sb::cli {

// Sets what new drawings start with (sb::model::setDrawingDefaults()) from the
// computer's country: LC_ALL, LC_PAPER or LANG, the first that's set, or on
// Windows the user's region.
void useComputersCountry();

// The one line `open` and `run` print about a design's drawings, if it has any.
void printDrawingsLine(const model::Document& doc);

// After `run`: a warning for each size the student picked that can't be drawn,
// or whose edges are gone (drawn red), and each section whose cut misses the
// part, so they hear about it when they add it or change the part. Prints
// nothing if no sheet has picked sizes or sections.
void printDrawingIssues(const model::Document& doc, const model::RebuildReport& report,
                        kernel::IKernel& kernel);

// Every sheet as it's drawn: its paper, scale, title block, and where each
// view is, how big, and how many lines it has (open --sheets).
void printSheets(const model::Document& doc, const model::RebuildReport& report, kernel::IKernel& kernel);

// Whether a file name is a drawing to export: ends in .pdf or .dxf.
bool isDrawingFile(const std::filesystem::path& out);

// open --export out.pdf|out.dxf [--sheet <name>] [--view <side>]: writes the
// design's sheets (a PDF: every sheet, or the one named; a DXF: one sheet), or
// with --view one view by itself at 1:1 as a DXF. Returns the exit code.
int exportDrawing(const model::Document& doc, const model::RebuildReport& report, kernel::IKernel& kernel,
                  const std::filesystem::path& out, const std::string& sheetName,
                  const std::string& viewSide);

}  // namespace sb::cli
