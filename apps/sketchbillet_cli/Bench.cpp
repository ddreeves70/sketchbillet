#include "Bench.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "sb/io/AssemblyStep.h"
#include "sb/io/DrawingExport.h"
#include "sb/io/SketchBilletFile.h"
#include "sb/io/ThreeMf.h"
#include "sb/kernel_occt/OcctKernel.h"
#include "sb/model/DrawingLayout.h"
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

namespace sb::cli {

namespace {

using Clock = std::chrono::steady_clock;

double secondsFor(const std::function<void()>& work) {
    const auto start = Clock::now();
    work();
    return std::chrono::duration<double>(Clock::now() - start).count();
}

// The most memory this program has used (MB).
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

void line(const char* what, double seconds, const std::string& note = {}) {
    std::printf("  %-14s %.3f s%s%s\n", what, seconds, note.empty() ? "" : "  ", note.c_str());
}

std::string plural(std::size_t n, const char* one, const char* many) {
    return std::to_string(n) + " " + (n == 1 ? one : many);
}

struct StepTime {
    std::string name;
    double seconds = 0;
};

// Every step's time in a rebuild: a part's own, or each part's in an assembly
// ("Link1: Box1").
void stepTimes(const model::Document& doc, const model::RebuildReport& report, const std::string& prefix,
               std::vector<StepTime>& out) {
    for (std::size_t i = 0; i < doc.featureCount(); ++i) {
        const auto& f = doc.featureAt(i);
        if (const auto* r = report.result(f.id())) out.push_back({prefix + f.name(), r->seconds});
    }
    for (const auto* part : doc.parts())
        if (const auto* r = report.part(part->id())) stepTimes(*part, *r, part->name() + ": ", out);
}

int failedSteps(const model::Document& doc, const model::RebuildReport& report) {
    int failed = 0;
    for (std::size_t i = 0; i < doc.featureCount(); ++i) {
        const auto* r = report.result(doc.featureAt(i).id());
        if (r && (r->status == model::FeatureStatus::Failed || r->status == model::FeatureStatus::Blocked))
            ++failed;
    }
    for (const auto* part : doc.parts())
        if (const auto* r = report.part(part->id())) failed += failedSteps(*part, *r);
    return failed;
}

bool count(const char* text, int least, int& out) {
    char* end = nullptr;
    const long n = std::strtol(text, &end, 10);
    if (*text == '\0' || *end != '\0' || n < least || n > 1000) return false;
    out = static_cast<int>(n);
    return true;
}

}  // namespace

int bench(int argc, char** argv) {
    if (argc < 3 || argc % 2 == 0) return kShowUsage;
    int repeat = 1;
    int slowest = 5;
    for (int i = 3; i + 1 < argc; i += 2) {
        const std::string_view flag = argv[i];
        if (flag == "--repeat") {
            if (!count(argv[i + 1], 1, repeat)) {
                std::fprintf(stderr,
                             "error: --repeat %s isn't a whole number from 1 to 1000. It's how many times to "
                             "rebuild; try --repeat 3.\n",
                             argv[i + 1]);
                return 2;
            }
        } else if (flag == "--slowest") {
            if (!count(argv[i + 1], 0, slowest)) {
                std::fprintf(stderr,
                             "error: --slowest %s isn't a whole number from 0 to 1000. It's how many of the "
                             "slowest steps to list; try --slowest 10.\n",
                             argv[i + 1]);
                return 2;
            }
        } else {
            return kShowUsage;
        }
    }

    io::OpenResult opened;
    const double openTime = secondsFor([&] { opened = io::openFile(argv[2]); });
    if (!opened.ok()) {
        for (const auto& d : opened.issues)
            std::fprintf(stderr, "error [%s]: %s\n", d.code.c_str(), d.message.c_str());
        return 1;
    }
    const auto& doc = *opened.document;
    const bool assembly = doc.kind() == model::DocKind::Assembly;
    auto kernel = kernel::makeOcctKernel();
    auto solver = sketch::makePlaneGcsSolver();

    // The fastest of `repeat` rebuilds, from scratch and then with nothing changed.
    double rebuildTime = std::numeric_limits<double>::max();
    double againTime = std::numeric_limits<double>::max();
    model::RebuildReport report;
    for (int i = 0; i < repeat; ++i) {
        model::RebuildReport fresh;
        const double t = secondsFor([&] { fresh = doc.regenerate(*kernel, solver.get()); });
        if (t < rebuildTime) {
            rebuildTime = t;
            report = fresh;
        }
        againTime =
            std::min(againTime, secondsFor([&] { (void)doc.regenerate(*kernel, solver.get(), &fresh); }));
    }

    if (assembly)
        std::printf("%s: an assembly of %s and %s\n", doc.name().c_str(),
                    plural(doc.parts().size(), "part", "parts").c_str(),
                    plural(doc.components().size(), "component", "components").c_str());
    else
        std::printf("%s: a part with %s and %s\n", doc.name().c_str(),
                    plural(doc.featureCount(), "step", "steps").c_str(),
                    plural(report.bodies().size(), "body", "bodies").c_str());
    line("open", openTime);
    line("rebuild", rebuildTime, repeat > 1 ? "the fastest of " + std::to_string(repeat) : "");
    line("rebuild again", againTime, "nothing changed, so every step is reused");
    if (const int failed = failedSteps(doc, report))
        std::printf("  (%s with problems: `open` says what. A step's time is how long it took to fail.)\n",
                    plural(static_cast<std::size_t>(failed), "step", "steps").c_str());

    // Saving and exporting, to files that are deleted afterwards.
    std::error_code ec;
    const auto folder = std::filesystem::temp_directory_path(ec) /
                        ("sketchbillet-bench-" + std::to_string(Clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(folder, ec);
    const auto saved = folder / "design.sb";
    const double saveTime = secondsFor([&] { (void)io::writeFile(doc, saved); });
    char size[32];
    std::snprintf(size, sizeof size, "%.1f KB",
                  static_cast<double>(std::filesystem::file_size(saved, ec)) / 1024.0);
    line("save", saveTime, ec ? std::string("couldn't save to ") + folder.string() : size);

    if (assembly) {
        line("export STEP",
             secondsFor([&] { (void)io::exportAssemblyStep(doc, report, *kernel, folder / "a.step"); }),
             "the whole assembly");
        line("export 3MF", secondsFor([&] {
                 (void)io::exportAssembly3mf(doc, report, *kernel, io::AssemblyLayout::Assembled,
                                             folder / "a.3mf");
             }),
             "the whole assembly");
    } else if (!report.bodies().empty()) {
        const std::string note = report.bodies().size() == 1 ? "" : "each of its bodies";
        line("export STEP", secondsFor([&] {
                 for (const auto& body : report.bodies())
                     (void)kernel->exportFile(*report.shapeOf(body), kernel::ExportFormat::Step,
                                              folder / "b.step");
             }),
             note);
        line("export 3MF", secondsFor([&] {
                 for (const auto& body : report.bodies())
                     (void)io::export3mf(doc, report, *kernel, body, folder / "b.3mf");
             }),
             note);
    }
    if (const auto& sheets = doc.drawings().sheets; !sheets.empty()) {
        line("drawings", secondsFor([&] {
                 std::vector<model::DrawnSheet> drawn;
                 for (const auto& sheet : sheets)
                     drawn.push_back(model::drawSheet(doc, report, *kernel, sheet));
                 (void)io::pdfBytes(drawn, doc.name());
             }),
             plural(sheets.size(), "sheet", "sheets") + ", laid out and written as a PDF");
    }
    std::filesystem::remove_all(folder, ec);
    std::printf("  %-14s %.0f MB\n", "most memory", peakMemoryMb());

    if (slowest > 0) {
        std::vector<StepTime> steps;
        stepTimes(doc, report, "", steps);
        std::stable_sort(steps.begin(), steps.end(),
                         [](const StepTime& a, const StepTime& b) { return a.seconds > b.seconds; });
        if (steps.size() > static_cast<std::size_t>(slowest)) steps.resize(static_cast<std::size_t>(slowest));
        std::size_t width = 0;
        for (const auto& s : steps) width = std::max(width, s.name.size());
        if (!steps.empty()) std::printf("Slowest steps:\n");
        for (const auto& s : steps)
            std::printf("  %-*s  %.3f s  %3.0f%%\n", static_cast<int>(width), s.name.c_str(), s.seconds,
                        rebuildTime > 0 ? 100 * s.seconds / rebuildTime : 0.0);
    }
    return 0;
}

}  // namespace sb::cli
