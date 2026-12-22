// Stopping a rebuild partway (Document::regenerate's stop flag), as a change made
// while a background rebuild runs does (plugin::DocumentList::setBackground()).

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <memory>

#include "FakeKernel.h"
#include "sb/model/AssemblyCommands.h"
#include "sb/model/CommandRegistry.h"
#include "sb/model/Document.h"
#include "sb/sketch/Solver.h"

using namespace sb;
using namespace sb::model;

namespace {

// Solves every sketch, and raises the stop flag as it does: the rebuild stops
// before the step after the sketch.
struct StoppingSolver final : sketch::ISketchSolver {
    std::atomic<bool>* stop = nullptr;
    sketch::SolveResult solve(const sketch::Sketch& s) override {
        if (stop) *stop = true;
        sketch::SolveResult r;
        r.status = sketch::SolveStatus::Solved;
        r.entities = s.entities;
        r.freedom = 0;
        return r;
    }
    sketch::SolveResult drag(const sketch::Sketch& s, const std::vector<sketch::Pull>&) override {
        return solve(s);
    }
};

FeatureId add(Document& doc, std::string_view name, const Args& args) {
    auto made = CommandRegistry::builtin().create(name, args, doc);
    REQUIRE(made.ok());
    REQUIRE(doc.execute(std::move(made.command)).empty());
    return doc.featureAt(doc.featureCount() - 1).id();
}

}  // namespace

TEST_CASE("a rebuild asked to stop before it starts builds nothing, and says so", "[model][rebuild]") {
    test::FakeKernel kernel;
    Document doc;
    const auto box = add(doc, "feature.add_box", {{"size", kernel::Vec3{10, 20, 30}}});
    const std::atomic<bool> stop{true};
    const auto report = doc.regenerate(kernel, nullptr, nullptr, &stop);
    CHECK(report.stopped());
    CHECK_FALSE(report.ok());
    CHECK(report.result(box) == nullptr);
    CHECK(kernel.calls == 0);
    // Not asked to stop: whole, as ever.
    const std::atomic<bool> go{false};
    const auto whole = doc.regenerate(kernel, nullptr, nullptr, &go);
    CHECK_FALSE(whole.stopped());
    CHECK(whole.ok());
    CHECK(whole.result(box) != nullptr);
}

TEST_CASE("a rebuild stops between steps: the ones before are built, the rest aren't", "[model][rebuild]") {
    test::FakeKernel kernel;
    StoppingSolver solver;
    Document doc;
    const auto first = add(doc, "feature.add_box", {{"size", kernel::Vec3{10, 20, 30}}});
    const auto sketch = add(doc, "feature.add_sketch", {});
    const auto last = add(doc, "feature.add_box", {{"size", kernel::Vec3{5, 5, 5}}});
    std::atomic<bool> stop{false};
    solver.stop = &stop;  // raised while the sketch is solved
    const auto report = doc.regenerate(kernel, &solver, nullptr, &stop);
    CHECK(report.stopped());
    CHECK_FALSE(report.ok());
    REQUIRE(report.result(first) != nullptr);
    CHECK(report.result(first)->status == FeatureStatus::Ok);
    REQUIRE(report.result(sketch) != nullptr);
    CHECK(report.result(last) == nullptr);
}

TEST_CASE("an assembly's rebuild stops in a part, and says so", "[model][rebuild]") {
    test::FakeKernel kernel;
    StoppingSolver solver;
    Document assembly;
    REQUIRE(assembly.execute(std::make_unique<MakeAssemblyCommand>()).empty());
    for (int i = 0; i < 2; ++i) {
        auto part = std::make_unique<Document>(DocKind::Part, "Part" + std::to_string(i + 1));
        add(*part, "feature.add_sketch", {});
        REQUIRE(assembly.execute(std::make_unique<InsertPartCommand>(std::move(part), 1)).empty());
    }
    std::atomic<bool> stop{false};
    solver.stop = &stop;  // raised in the first part
    const auto report = assembly.regenerate(kernel, &solver, nullptr, &stop);
    CHECK(report.stopped());
    CHECK_FALSE(report.ok());
    CHECK(report.part(assembly.parts().back()->id()) == nullptr);
}
