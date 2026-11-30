#pragma once

// The drawing.* commands, added to the built-in registry. Private to sb_model.

#include "sb/model/CommandRegistry.h"

namespace sb::model {

// Adds drawing.add_sheet, drawing.add_view and the other drawing.* commands.
void addDrawingCommands(CommandRegistry& r);

}  // namespace sb::model
