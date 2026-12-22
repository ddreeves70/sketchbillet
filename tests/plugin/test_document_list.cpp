// Tests for the list of open designs (sb_plugin).

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../model/FakeKernel.h"
#include "sb/model/AssemblyCommands.h"
#include "sb/model/CommandRegistry.h"
#include "sb/plugin/DocumentList.h"
#include "sb/plugin/Events.h"
#include "sb/sketch/Solver.h"

using namespace sb;
using namespace sb::plugin;

namespace {

// Records every event, as "Type:detail".
struct Recorder {
    explicit Recorder(EventBus& bus) {
        subs.push_back(bus.subscribe<DocumentOpened>([this](const auto&) { log.push_back("Opened"); }));
        subs.push_back(bus.subscribe<DocumentClosed>([this](const auto&) { log.push_back("Closed"); }));
        subs.push_back(bus.subscribe<ActiveDocumentChanged>([this](const ActiveDocumentChanged& e) {
            log.push_back(e.doc.isNil() ? "Active:none" : "Active");
        }));
        subs.push_back(bus.subscribe<DocumentChanged>([this](const DocumentChanged& e) {
            const char* kind = e.kind == ChangeKind::Executed ? "Executed"
                               : e.kind == ChangeKind::Undone ? "Undone"
                                                              : "Redone";
            log.push_back(std::string("Changed:") + kind + ":" + e.label);
        }));
        subs.push_back(bus.subscribe<RebuildFinished>(
            [this](const RebuildFinished& e) { log.push_back(e.ok ? "Rebuilt:ok" : "Rebuilt:problem"); }));
    }
    std::vector<std::string> log;
    std::vector<Subscription> subs;
};

}  // namespace

TEST_CASE("changes go through the list and every listener hears about them", "[plugin][documents]") {
    EventBus bus;
    test::FakeKernel kernel;
    DocumentList docs(bus, model::CommandRegistry::builtin(), &kernel);
    Recorder rec(bus);

    const DocId id = docs.add(std::make_unique<model::Document>());
    CHECK(rec.log == std::vector<std::string>{"Opened", "Rebuilt:ok", "Active"});
    CHECK(docs.active() == id);
    rec.log.clear();

    REQUIRE(docs.run(id, "feature.add_box", {{"size", kernel::Vec3{10, 20, 30}}}).empty());
    CHECK(rec.log == std::vector<std::string>{"Changed:Executed:Add Box1", "Rebuilt:ok"});

    // The rebuild result is there for listeners to read.
    const auto* report = docs.lastRebuild(id);
    REQUIRE(report);
    const auto box = docs.find(id)->featureAt(0).id();
    CHECK(kernel.massProps(*report->shapeOf(box)).volume == 6000.0);  // 10 * 20 * 30 mm^3

    rec.log.clear();
    CHECK(docs.undo(id));
    CHECK(docs.redo(id));
    CHECK(rec.log == std::vector<std::string>{"Changed:Undone:Add Box1", "Rebuilt:ok",
                                              "Changed:Redone:Add Box1", "Rebuilt:ok"});
}

TEST_CASE("a failed command changes nothing and sends nothing", "[plugin][documents]") {
    EventBus bus;
    DocumentList docs(bus, model::CommandRegistry::builtin());
    const DocId id = docs.add(std::make_unique<model::Document>());
    Recorder rec(bus);

    const auto issues = docs.run(id, "feature.add_box", {});  // size is required
    CHECK_FALSE(issues.empty());
    CHECK(docs.find(id)->featureCount() == 0);
    CHECK(rec.log.empty());
    CHECK_FALSE(docs.undo(id));  // nothing to undo
}

TEST_CASE("without a kernel, designs are not rebuilt", "[plugin][documents]") {
    EventBus bus;
    DocumentList docs(bus, model::CommandRegistry::builtin());
    Recorder rec(bus);
    const DocId id = docs.add(std::make_unique<model::Document>());
    CHECK(docs.lastRebuild(id) == nullptr);
    CHECK(rec.log == std::vector<std::string>{"Opened", "Active"});
}

TEST_CASE("closing designs moves the active one along", "[plugin][documents]") {
    EventBus bus;
    DocumentList docs(bus, model::CommandRegistry::builtin());
    const DocId a = docs.add(std::make_unique<model::Document>());
    const DocId b = docs.add(std::make_unique<model::Document>());
    CHECK(docs.active() == a);  // the first one stays active
    CHECK(docs.ids() == std::vector<DocId>{a, b});

    Recorder rec(bus);
    CHECK(docs.close(a));
    CHECK(docs.active() == b);
    CHECK(docs.close(b));
    CHECK(docs.active().isNil());
    CHECK(rec.log == std::vector<std::string>{"Closed", "Active", "Closed", "Active:none"});
    CHECK_FALSE(docs.close(b));
}

TEST_CASE("working on a design that isn't open explains the problem", "[plugin][documents]") {
    EventBus bus;
    DocumentList docs(bus, model::CommandRegistry::builtin());
    const auto issues = docs.run(DocId::generate(), "feature.add_box", {{"size", kernel::Vec3{1, 1, 1}}});
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].code == "document.not_open");
    CHECK_FALSE(docs.setActive(DocId::generate()));
}

TEST_CASE("a listener may close the design that just changed", "[plugin][documents]") {
    EventBus bus;
    test::FakeKernel kernel;
    DocumentList docs(bus, model::CommandRegistry::builtin(), &kernel);
    const DocId id = docs.add(std::make_unique<model::Document>());
    auto closer = bus.subscribe<DocumentChanged>([&](const DocumentChanged& e) { docs.close(e.doc); });
    CHECK(docs.run(id, "feature.add_box", {{"size", kernel::Vec3{1, 1, 1}}}).empty());
    CHECK(docs.find(id) == nullptr);
}

namespace {

// An assembly, Car, with an inside part (Wheel, one box, two components) and a
// linked part (Axle).
std::unique_ptr<model::Document> car() {
    auto doc = std::make_unique<model::Document>(model::DocKind::Part, "Car");
    REQUIRE(doc->execute(std::make_unique<model::MakeAssemblyCommand>()).empty());
    auto wheel = std::make_unique<model::Document>(model::DocKind::Part, "Wheel");
    auto box = model::CommandRegistry::builtin().create("feature.add_box", {{"size", kernel::Vec3{2, 3, 4}}},
                                                        *wheel);
    REQUIRE(wheel->execute(std::move(box.command)).empty());
    REQUIRE(doc->execute(std::make_unique<model::InsertPartCommand>(std::move(wheel), 2)).empty());
    model::PartLink link;
    link.path = "/designs/Axle.sb";
    REQUIRE(doc->execute(std::make_unique<model::InsertPartCommand>(
                             std::make_unique<model::Document>(model::DocKind::Part, "Axle"), 1,
                             kernel::Placement{}, kernel::Vec3{}, link))
                .empty());
    doc->markSaved();
    return doc;
}

}  // namespace

TEST_CASE("editing an inside part makes it the active design, and its changes steps of the assembly",
          "[plugin][documents][edit]") {
    EventBus bus;
    test::FakeKernel kernel;
    DocumentList docs(bus, model::CommandRegistry::builtin(), &kernel);
    const DocId id = docs.add(car());
    const auto* assembly = docs.find(id);
    const DocId wheel = assembly->findPart("Wheel")->id();
    const auto wheel2 = assembly->components()[1].id;
    Recorder rec(bus);

    REQUIRE(docs.editPart(id, wheel2).empty());
    CHECK(rec.log == std::vector<std::string>{"Active"});
    CHECK(docs.active() == wheel);
    CHECK(docs.activeDesign() == id);
    CHECK(docs.editedPart(id) == wheel);
    CHECK(docs.editedComponent(id) == wheel2);
    CHECK(docs.assemblyOf(wheel) == id);
    CHECK(docs.find(wheel) == assembly->findPart(wheel));
    REQUIRE(docs.lastRebuild(wheel));
    CHECK(docs.lastRebuild(wheel) == docs.lastRebuild(id)->part(wheel));
    CHECK(docs.ids() == std::vector<DocId>{id});

    rec.log.clear();
    REQUIRE(docs.run(wheel, "feature.add_box", {{"size", kernel::Vec3{1, 1, 1}}}).empty());
    CHECK(rec.log == std::vector<std::string>{"Changed:Executed:Add Box2 in Wheel", "Rebuilt:ok"});
    CHECK(docs.find(wheel)->featureCount() == 2);
    CHECK(docs.lastRebuild(wheel)->bodies().size() == 2);
    CHECK(docs.find(id)->isModified());

    // Undo from either: it's the assembly's history.
    REQUIRE(docs.undo(wheel));
    CHECK(docs.find(wheel)->featureCount() == 1);
    REQUIRE(docs.redo(id));
    CHECK(docs.find(wheel)->featureCount() == 2);
    CHECK(docs.markSaved(wheel));
    CHECK_FALSE(docs.find(id)->isModified());

    rec.log.clear();
    CHECK(docs.finishEditing(id));
    CHECK(rec.log == std::vector<std::string>{"Active"});
    CHECK(docs.active() == id);
    CHECK_FALSE(docs.find(wheel));
    CHECK_FALSE(docs.finishEditing(id));
    CHECK(docs.run(wheel, "feature.add_box", {{"size", kernel::Vec3{1, 1, 1}}}).front().code ==
          "document.not_open");
}

TEST_CASE("a linked part isn't edited in the assembly; editing stops when the part goes",
          "[plugin][documents][edit]") {
    EventBus bus;
    test::FakeKernel kernel;
    DocumentList docs(bus, model::CommandRegistry::builtin(), &kernel);
    const DocId id = docs.add(car());
    const auto* assembly = docs.find(id);
    const auto wheel1 = assembly->components()[0].id;
    const auto wheel2 = assembly->components()[1].id;
    const auto axle = assembly->components()[2].id;

    auto linked = docs.editPart(id, axle);
    REQUIRE(linked.size() == 1);
    CHECK(linked.front().code == "part.linked");
    CHECK(linked.front().message.find("Axle.sb") != std::string::npos);
    CHECK(docs.active() == id);
    CHECK(docs.editPart(id, model::ComponentId::generate()).front().code == "assembly.no_component");

    REQUIRE(docs.editPart(id, wheel2).empty());
    Recorder rec(bus);
    // Deleting the component picked to edit the part stops editing it.
    REQUIRE(docs.run(id, "component.delete", {{"component", "Wheel 2"}}).empty());
    CHECK(docs.active() == id);
    CHECK(rec.log.front() == "Active");
    REQUIRE(docs.undo(id));
    CHECK(docs.active() == id);  // it doesn't start again by itself

    REQUIRE(docs.editPart(id, wheel1).empty());
    // Closing the assembly ends it too.
    REQUIRE(docs.close(id));
    CHECK(docs.active().isNil());
}

TEST_CASE("switching designs keeps a part being edited for when the assembly comes back",
          "[plugin][documents][edit]") {
    EventBus bus;
    DocumentList docs(bus, model::CommandRegistry::builtin());
    const DocId id = docs.add(car());
    const DocId other = docs.add(std::make_unique<model::Document>());
    const DocId wheel = docs.find(id)->findPart("Wheel")->id();
    REQUIRE(docs.editPart(id, docs.find(id)->components()[0].id).empty());
    CHECK(docs.active() == wheel);
    REQUIRE(docs.setActive(other));
    CHECK(docs.active() == other);
    CHECK(docs.editedPart(id) == wheel);
    // Picking the part being edited picks its assembly.
    REQUIRE(docs.setActive(wheel));
    CHECK(docs.activeDesign() == id);
    CHECK(docs.active() == wheel);
}

namespace {

// The window's event loop, for background rebuilds: work posted from any thread
// waits here until the test runs it.
struct Posted {
    std::mutex mutex;
    std::vector<std::function<void()>> waiting;
    DocumentList::Post post() {
        return [this](std::function<void()> f) {
            std::lock_guard lock(mutex);
            waiting.push_back(std::move(f));
        };
    }
    // Waits (up to 10 s) for something to be posted, then runs all of it.
    void run() {
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        std::vector<std::function<void()>> now;
        while (now.empty()) {
            {
                std::lock_guard lock(mutex);
                now.swap(waiting);
            }
            if (now.empty()) {
                REQUIRE(std::chrono::steady_clock::now() < until);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        for (auto& f : now) f();
    }
    std::size_t count() {
        std::lock_guard lock(mutex);
        return waiting.size();
    }
};

// Takes a moment over each sketch, so a rebuild is still running when the test
// makes its next change.
struct SlowSolver final : sketch::ISketchSolver {
    std::atomic<int> solves{0};
    sketch::SolveResult solve(const sketch::Sketch& s) override {
        ++solves;
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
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

FeatureId lastStep(const DocumentList& docs, const DocId& id) {
    const auto* doc = docs.find(id);
    return doc->featureAt(doc->featureCount() - 1).id();
}

}  // namespace

TEST_CASE("in the background, a change returns at once and RebuildFinished comes later",
          "[plugin][documents]") {
    EventBus bus;
    test::FakeKernel kernel;
    DocumentList docs(bus, model::CommandRegistry::builtin(), &kernel);
    Posted posted;
    docs.setBackground(posted.post());
    Recorder rec(bus);

    const DocId id = docs.add(std::make_unique<model::Document>());
    CHECK(rec.log == std::vector<std::string>{"Opened", "Active"});
    posted.run();
    CHECK(rec.log == std::vector<std::string>{"Opened", "Active", "Rebuilt:ok"});
    CHECK_FALSE(docs.rebuilding(id));
    rec.log.clear();

    REQUIRE(docs.run(id, "feature.add_box", {{"size", kernel::Vec3{10, 20, 30}}}).empty());
    const auto box = lastStep(docs, id);
    CHECK(rec.log == std::vector<std::string>{"Changed:Executed:Add Box1"});
    // Until it's done, the last rebuild is the one before the change.
    CHECK(docs.rebuilding(id));
    REQUIRE(docs.lastRebuild(id));
    CHECK(docs.lastRebuild(id)->result(box) == nullptr);
    posted.run();
    CHECK(rec.log == std::vector<std::string>{"Changed:Executed:Add Box1", "Rebuilt:ok"});
    CHECK_FALSE(docs.rebuilding(id));
    REQUIRE(docs.lastRebuild(id)->result(box));
    CHECK(docs.lastRebuild(id)->result(box)->status == model::FeatureStatus::Ok);

    // Undo and redo rebuild in the background too.
    rec.log.clear();
    REQUIRE(docs.undo(id));
    posted.run();
    CHECK(docs.lastRebuild(id)->result(box) == nullptr);
    REQUIRE(docs.redo(id));
    posted.run();
    CHECK(docs.lastRebuild(id)->result(box) != nullptr);
    CHECK(rec.log == std::vector<std::string>{"Changed:Undone:Add Box1", "Rebuilt:ok",
                                              "Changed:Redone:Add Box1", "Rebuilt:ok"});
}

TEST_CASE("a change while a rebuild runs stops it; the last one is announced, once", "[plugin][documents]") {
    EventBus bus;
    test::FakeKernel kernel;
    SlowSolver solver;
    DocumentList docs(bus, model::CommandRegistry::builtin(), &kernel, &solver);
    Posted posted;
    docs.setBackground(posted.post());
    const DocId id = docs.add(std::make_unique<model::Document>());
    posted.run();
    REQUIRE(docs.run(id, "feature.add_sketch", {}).empty());
    posted.run();
    Recorder rec(bus);

    // Two changes, the second while the first's rebuild is solving the sketch:
    // it's stopped, and only the second is rebuilt and announced.
    REQUIRE(docs.run(id, "feature.add_box", {{"size", kernel::Vec3{10, 20, 30}}}).empty());
    const auto first = lastStep(docs, id);
    REQUIRE(docs.run(id, "feature.add_box", {{"size", kernel::Vec3{5, 5, 5}}}).empty());
    const auto second = lastStep(docs, id);
    // The stopped rebuild's message does nothing; the last one's announces it.
    while (docs.rebuilding(id)) posted.run();
    while (posted.count() > 0) posted.run();
    CHECK(rec.log ==
          std::vector<std::string>{"Changed:Executed:Add Box1", "Changed:Executed:Add Box2", "Rebuilt:ok"});
    const auto* report = docs.lastRebuild(id);
    REQUIRE(report);
    CHECK_FALSE(report->stopped());
    CHECK(report->result(first) != nullptr);
    CHECK(report->result(second) != nullptr);
}

TEST_CASE("waitForRebuilds announces a background rebuild now", "[plugin][documents]") {
    EventBus bus;
    test::FakeKernel kernel;
    DocumentList docs(bus, model::CommandRegistry::builtin(), &kernel);
    Posted posted;
    docs.setBackground(posted.post());
    const DocId id = docs.add(std::make_unique<model::Document>());
    Recorder rec(bus);
    docs.waitForRebuilds();
    CHECK(rec.log == std::vector<std::string>{"Rebuilt:ok"});
    CHECK_FALSE(docs.rebuilding(id));
    // Its message, when it's run, does nothing more.
    posted.run();
    CHECK(rec.log == std::vector<std::string>{"Rebuilt:ok"});
}

TEST_CASE("closing a design, or the list, while it rebuilds in the background is safe",
          "[plugin][documents]") {
    EventBus bus;
    test::FakeKernel kernel;
    SlowSolver solver;
    Posted posted;
    {
        DocumentList docs(bus, model::CommandRegistry::builtin(), &kernel, &solver);
        docs.setBackground(posted.post());
        const DocId id = docs.add(std::make_unique<model::Document>());
        posted.run();
        REQUIRE(docs.run(id, "feature.add_sketch", {}).empty());
        Recorder rec(bus);
        CHECK(docs.rebuilding(id));
        REQUIRE(docs.close(id));
        posted.run();  // the closed design's message: nothing
        CHECK(rec.log == std::vector<std::string>{"Closed", "Active:none"});

        const DocId other = docs.add(std::make_unique<model::Document>());
        posted.run();
        REQUIRE(docs.run(other, "feature.add_sketch", {}).empty());
        CHECK(docs.rebuilding(other));
    }  // the list goes while it rebuilds
    posted.run();  // its message comes after the list has gone: nothing happens
}
