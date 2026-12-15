#pragma once

// sketchbillet_cli bench: how long a design takes to open, rebuild, save and
// export, and which of its steps take longest (docs/cli/bench.md).

namespace sb::cli {

// What bench returns when it was typed wrong in a way the usage lines explain.
inline constexpr int kShowUsage = -1;

// Runs `bench <file.sb> [--repeat <n>] [--slowest <n>]`. Returns 0 when it
// timed the design, 1 if the file can't be opened, 2 for a value it can't use
// (after saying why), and kShowUsage for a missing file or an unknown option.
int bench(int argc, char** argv);

}  // namespace sb::cli
