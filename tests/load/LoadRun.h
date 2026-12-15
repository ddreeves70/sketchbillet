// Shared by the load tests (see docs/design/load-tests.md): the two sizes each
// big design is built at, a stopwatch, the most memory used, the budgets in
// tests/load/budgets.json, and the results each test writes.

#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "sb/kernel/IKernel.h"
#include "sb/model/CommandRegistry.h"
#include "sb/model/Document.h"
#include "sb/sketch/Solver.h"

namespace sb::load {

// The sizes a design is built at: n, then 2n, so we can see how time grows.
// `small` runs in every ctest; `full` when SB_LOAD=full (ctest --preset load).
struct Sizes {
    std::string label;  // "small" or "full"
    int n = 0;
};
Sizes sizes(int small, int full);

// Seconds `work` takes, run once.
double seconds(const std::function<void()>& work);

// The most memory this program has used so far (MB).
double peakMemoryMb();

// A design being built and timed: its document, kernel and sketch solver, and
// the last rebuild (so the next one reuses what didn't change).
struct Model {
    std::unique_ptr<model::Document> doc;
    std::unique_ptr<kernel::IKernel> kernel;
    std::unique_ptr<sketch::ISketchSolver> solver;
    std::optional<model::RebuildReport> last;

    explicit Model(std::unique_ptr<model::Document> d);
    // Runs a command; fails the test if it doesn't go through.
    void run(std::string_view name, const model::Args& args);
    // Runs a command and returns the step it added.
    FeatureId add(std::string_view name, const model::Args& args);
    // Rebuilds, reusing the last rebuild; fails the test if anything failed.
    const model::RebuildReport& rebuild();
    // Rebuilds everything from scratch.
    const model::RebuildReport& rebuildAll();
    // A body's volume (mm^3) in the last rebuild.
    double volume(const FeatureId& step) const;
};

// The measurements of one design: name -> {n: value, 2n: value}. Times are in
// seconds; names ending in _mb or _kb are megabytes or kilobytes.
class Results {
public:
    explicit Results(std::string design);
    void record(const std::string& measure, int n, double value);
    // Times `work`, records it and returns the seconds.
    double time(const std::string& measure, int n, const std::function<void()>& work);
    // Checks every measurement against tests/load/budgets.json, then writes
    // build/<preset>/load/<design>.json, pass or fail.
    void finish(const Sizes& sizes);

private:
    std::string design_;
    std::map<std::string, std::map<int, double>> values_;
};

}  // namespace sb::load
