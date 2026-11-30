#pragma once

/// @file
/// Application and file-format versions.

#include <string_view>

namespace sb {

/// Gives the application version.
/// @return The version as text, for example "0.0.1".
std::string_view version();

/// The newest .sb file schema this build reads and writes: 3, for designs with
/// drawings. Files with a higher number were saved by a newer SketchBillet and are
/// refused with a message to update. See docs/file-format.md.
inline constexpr int kFileSchemaVersion = 3;

/// The schema a part without drawings is written with, alone or inside an
/// assembly: 1, so an older SketchBillet still opens it.
inline constexpr int kPartSchemaVersion = 1;

/// The schema an assembly without drawings is written with: 2.
inline constexpr int kAssemblySchemaVersion = 2;

}  // namespace sb
