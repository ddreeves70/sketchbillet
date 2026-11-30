#pragma once

// The command line's side of drawings: what new drawings start with, from the
// computer's country, and listing a design's sheets.

#include <string_view>

#include "sb/model/Document.h"

namespace sb::cli {

// Sets what new drawings start with (sb::model::setDrawingDefaults()) from the
// computer's country: LC_ALL, LC_PAPER or LANG, the first that's set, or on
// Windows the user's region.
void useComputersCountry();

// The one line `open` and `run` print about a design's drawings, if it has any.
void printDrawingsLine(const model::Document& doc);

// Every sheet as it's drawn: its paper, scale, title block, and where each
// view is, how big, and how many lines it has (open --sheets).
void printSheets(const model::Document& doc, const model::RebuildReport& report, kernel::IKernel& kernel);

}  // namespace sb::cli
