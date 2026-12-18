#include "LoadRun.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <nlohmann/json.hpp>

#include "sb/kernel_occt/OcctKernel.h"
#include "sb/sketch_planegcs/PlaneGcsSolver.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// psapi.h needs windows.h first.
#include <psapi.h>
#else
#include <sys/resource.h>
#endif

namespace sb::load {

Sizes sizes(int small, int full) {
    const char* which = std::getenv("SB_LOAD");
    if (which && std::string_view(which) == "full") return {"full", full};
    return {"small", small};
}

double seconds(const std::function<void()>& work) {
    const auto start = std::chrono::steady_clock::now();
    work();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

double peakMemoryMb() {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS counters{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof counters)) return 0;
    return static_cast<double>(counters.PeakWorkingSetSize) / (1024.0 * 1024.0);
#else
    rusage usage{};
    getrusage(RUSAGE_SELF, &usage);
#if defined(__APPLE__)
    return static_cast<double>(usage.ru_maxrss) / (1024.0 * 1024.0);  // bytes on macOS
#else
    return static_cast<double>(usage.ru_maxrss) / 1024.0;  // KB on Linux
#endif
#endif
}

Model::Model(std::unique_ptr<model::Document> d)
    : doc(std::move(d)), kernel(kernel::makeOcctKernel()), solver(sketch::makePlaneGcsSolver()) {}

void Model::run(std::string_view name, const model::Args& args) {
    auto made = model::CommandRegistry::builtin().create(name, args, *doc);
    if (!made.ok()) FAIL(name << ": " << made.issues.front().message);
    const auto issues = doc->execute(std::move(made.command));
    if (!issues.empty()) FAIL(name << ": " << issues.front().message);
}

FeatureId Model::add(std::string_view name, const model::Args& args) {
    run(name, args);
    return doc->featureAt(doc->featureCount() - 1).id();
}

const model::RebuildReport& Model::rebuild() {
    last = doc->regenerate(*kernel, solver.get(), last ? &*last : nullptr);
    REQUIRE(last->ok());
    return *last;
}

const model::RebuildReport& Model::rebuildAll() {
    last = doc->regenerate(*kernel, solver.get());
    REQUIRE(last->ok());
    return *last;
}

double Model::volume(const FeatureId& step) const {
    REQUIRE(last);
    const auto* shape = last->shapeOf(step);
    REQUIRE(shape);
    return kernel->massProps(*shape).volume;
}

Results::Results(std::string design) : design_(std::move(design)) {}

void Results::record(const std::string& measure, int n, double value) {
    values_[measure][n] = value;
}

double Results::time(const std::string& measure, int n, const std::function<void()>& work) {
    const double t = seconds(work);
    record(measure, n, t);
    return t;
}

namespace {

bool endsWith(const std::string& s, std::string_view end) {
    return s.size() >= end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0;
}

// A number to 3 significant digits, like 0.275 or 12.8.
std::string num(double v) {
    char text[32];
    std::snprintf(text, sizeof text, "%.3g", v);
    return text;
}

std::string unit(const std::string& measure) {
    if (endsWith(measure, "_mb")) return "MB";
    if (endsWith(measure, "_kb")) return "KB";
    return "s";
}

// Ceilings are for optimized builds, like CI's. A debug build (the dev and system
// presets) is slower, and by how much varies (sketches solve some 40 times
// slower), so it checks only how times grow.
#if defined(NDEBUG)
constexpr bool kCeilings = true;
constexpr const char* kBuild = "release";
#else
constexpr bool kCeilings = false;
constexpr const char* kBuild = "debug, ceilings not checked";
#endif

}  // namespace

void Results::finish(const Sizes& sizes) {
    nlohmann::json budgets;
    {
        std::ifstream in(SB_LOAD_BUDGETS);
        REQUIRE(in);
        budgets = nlohmann::json::parse(in);
    }
    const int n = sizes.n;
    const int n2 = 2 * n;
    nlohmann::json out{{"design", design_},
                       {"size", sizes.label},
                       {"n", n},
                       {"build", kBuild},
                       {"measures", nlohmann::json::object()}};
    std::vector<std::string> broken;
    std::printf("%s (%s: n = %d, then %d; %s build)\n", design_.c_str(), sizes.label.c_str(), n, n2, kBuild);
    for (const auto& [measure, byN] : values_) {
        const auto& all = budgets[design_];
        if (!all.contains(measure)) {
            broken.push_back(measure + " has no budget in tests/load/budgets.json");
            continue;
        }
        const auto& budget = all[measure];
        const double v1 = byN.count(n) ? byN.at(n) : 0;
        const double v2 = byN.count(n2) ? byN.at(n2) : v1;
        const double ceiling = budget.at(sizes.label).get<double>();
        const std::string u = unit(measure);
        nlohmann::json m{{"n", v1}, {"2n", v2}, {"ceiling", ceiling}, {"unit", u}};
        std::string line =
            measure + ": " + num(v1) + " then " + num(v2) + " " + u + " (ceiling " + num(ceiling) + ")";
        if (kCeilings && v2 > ceiling)
            broken.push_back(measure + " took " + num(v2) + " " + u + " at " + num(n2) +
                             ", over its ceiling of " + num(ceiling) + " " + u);
        // Growth is checked at full size only: small times vary more than they
        // grow, all the more with other tests running beside them. Even at full
        // size, it means little for tiny times.
        const double least = budget.value("growth_from", u == "s" ? 0.1 : 0.0);
        if (sizes.label == "full" && budget.contains("growth") && v1 > 0 && v1 >= least) {
            const double growth = v2 / v1;
            const double limit = budget["growth"].get<double>();
            m["growth"] = growth;
            m["growth_limit"] = limit;
            line += ", grew " + num(growth) + " times (limit " + num(limit) + ")";
            if (growth > limit)
                broken.push_back(measure + " grew " + num(growth) + " times from " + num(n) + " to " +
                                 num(n2) + ", more than " + num(limit));
        }
        if (budget.contains("known_slow")) {
            m["known_slow"] = budget["known_slow"];
            line += " [known slow]";
        }
        std::printf("  %s\n", line.c_str());
        out["measures"][measure] = m;
    }
    std::filesystem::create_directories(SB_LOAD_RESULTS_DIR);
    std::ofstream(std::filesystem::path(SB_LOAD_RESULTS_DIR) / (design_ + ".json")) << out.dump(2) << "\n";
    // On GitHub, each also as an annotation, so the pull request's page says
    // which budget broke (its log isn't always at hand).
    const bool github = std::getenv("GITHUB_ACTIONS") != nullptr;
    for (const auto& b : broken) {
        if (github) std::printf("::error title=Load test %s::%s\n", design_.c_str(), b.c_str());
        FAIL_CHECK(b);
    }
}

}  // namespace sb::load
