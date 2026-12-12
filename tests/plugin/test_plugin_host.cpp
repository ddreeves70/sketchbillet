// Tests for finding, checking and loading plugins (sb_plugin).

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "../model/FakeKernel.h"
#include "sb/plugin/PluginHost.h"
#include "sb/plugins/Modeling.h"

using namespace sb;
using namespace sb::plugin;

namespace {

std::string manifest(const std::string& id, const std::string& requires_ = "", int api = kPluginApiVersion) {
    return R"({"id": ")" + id + R"(", "name": ")" + id + R"(", "version": "1.0.0", "apiVersion": )" +
           std::to_string(api) + R"(, "requires": [)" + requires_ + "]}";
}

// Built-in test plugins record the order they were registered in.
std::vector<std::string>* order = nullptr;

void recordA(PluginContext& ctx) {
    order->push_back(ctx.manifest().id);
}

void addThing(PluginContext& ctx) {
    order->push_back(ctx.manifest().id);
    ctx.addCommand({"test.thing", "Thing", "Does nothing.", {}},
                   [](const model::Document&, const model::Args&) -> std::unique_ptr<model::Command> {
                       return nullptr;
                   });
}

void throws(PluginContext& ctx) {
    ctx.addCommand({"test.never", "Never", "Never added.", {}},
                   [](const model::Document&, const model::Args&) -> std::unique_ptr<model::Command> {
                       return nullptr;
                   });
    ctx.listen<DocumentChanged>([](const DocumentChanged&) {});
    throw std::runtime_error("no config file");
}

void fails(PluginContext& ctx) {
    ctx.listen<DocumentChanged>([](const DocumentChanged&) {});
    ctx.fail("It needs a 3D printer to be connected.");
}

const PluginInfo& get(const PluginHost& host, const char* id) {
    const auto* p = host.find(id);
    REQUIRE(p);
    return *p;
}

std::string firstCode(const PluginInfo& p) {
    return p.issues.empty() ? "" : p.issues.front().code;
}

std::vector<std::string> loadedIds(const PluginHost& host) {
    std::vector<std::string> ids;
    for (const auto& p : host.plugins()) {
        if (p.state == PluginState::Loaded) ids.push_back(p.manifest.id);
    }
    return ids;
}

struct OrderGuard {
    std::vector<std::string> seen;
    OrderGuard() { order = &seen; }
    ~OrderGuard() { order = nullptr; }
};

}  // namespace

TEST_CASE("sb.modeling loads and its commands work", "[plugin][host]") {
    test::FakeKernel kernel;
    PluginHost host(&kernel);
    host.addBuiltin(plugins::modelingPlugin());
    host.loadAll();

    const auto& modeling = get(host, "sb.modeling");
    CHECK(modeling.state == PluginState::Loaded);
    CHECK(modeling.builtin);
    CHECK(modeling.commands == std::vector<std::string>{"assembly.from_bodies",
                                                        "assembly.new",
                                                        "component.add",
                                                        "component.delete",
                                                        "component.ground",
                                                        "component.insert",
                                                        "component.new",
                                                        "component.place",
                                                        "component.rename",
                                                        "document.set_units",
                                                        "drawing.add_part_sheets",
                                                        "drawing.add_projected_view",
                                                        "drawing.add_section",
                                                        "drawing.add_sheet",
                                                        "drawing.add_size",
                                                        "drawing.add_view",
                                                        "drawing.arrange_sizes",
                                                        "drawing.delete_sheet",
                                                        "drawing.delete_view",
                                                        "drawing.move_balloon",
                                                        "drawing.move_parts_list",
                                                        "drawing.move_size",
                                                        "drawing.move_view",
                                                        "drawing.remove_size",
                                                        "drawing.set_part_cut",
                                                        "drawing.set_projection",
                                                        "drawing.set_scale",
                                                        "drawing.set_sheet",
                                                        "drawing.set_title",
                                                        "drawing.set_view",
                                                        "explode.add",
                                                        "explode.add_step",
                                                        "explode.delete",
                                                        "explode.delete_step",
                                                        "explode.rename",
                                                        "explode.set_step",
                                                        "feature.add_boolean",
                                                        "feature.add_box",
                                                        "feature.add_chamfer",
                                                        "feature.add_cylinder",
                                                        "feature.add_draft",
                                                        "feature.add_extrude",
                                                        "feature.add_fillet",
                                                        "feature.add_hole",
                                                        "feature.add_loft",
                                                        "feature.add_mirror",
                                                        "feature.add_move",
                                                        "feature.add_pattern",
                                                        "feature.add_plane",
                                                        "feature.add_revolve",
                                                        "feature.add_rib",
                                                        "feature.add_shell",
                                                        "feature.add_sketch",
                                                        "feature.add_sweep",
                                                        "feature.add_thread",
                                                        "feature.delete",
                                                        "feature.duplicate",
                                                        "feature.import",
                                                        "feature.reference",
                                                        "feature.reload_import",
                                                        "feature.rename",
                                                        "feature.set_color",
                                                        "feature.set_edges",
                                                        "feature.set_material",
                                                        "feature.set_sketch_face",
                                                        "feature.set_value",
                                                        "feature.slide",
                                                        "feature.suppress",
                                                        "feature.unlink",
                                                        "folder.add",
                                                        "folder.delete",
                                                        "folder.rename",
                                                        "joint.add",
                                                        "joint.delete",
                                                        "joint.reset",
                                                        "joint.set",
                                                        "material.define",
                                                        "material.delete",
                                                        "parameter.delete",
                                                        "parameter.rename",
                                                        "parameter.set",
                                                        "part.make_inside",
                                                        "part.relink",
                                                        "part.save_as",
                                                        "part.update",
                                                        "press_fit.add",
                                                        "press_fit.delete",
                                                        "sketch.add_arc",
                                                        "sketch.add_circle",
                                                        "sketch.add_line",
                                                        "sketch.add_point",
                                                        "sketch.add_pole",
                                                        "sketch.add_rectangle",
                                                        "sketch.add_spline",
                                                        "sketch.constrain",
                                                        "sketch.delete",
                                                        "sketch.import_spline",
                                                        "sketch.reload_spline",
                                                        "sketch.remove_pole",
                                                        "sketch.round_corner",
                                                        "sketch.set_spline",
                                                        "sketch.set_value",
                                                        "sketch.set_weight",
                                                        "sketch.trim",
                                                        "timeline.move",
                                                        "timeline.rollback"});

    const DocId doc = host.documents().add(std::make_unique<model::Document>());
    REQUIRE(host.documents().run(doc, "feature.add_box", {{"size", kernel::Vec3{2, 3, 4}}}).empty());
    const auto* report = host.documents().lastRebuild(doc);
    REQUIRE(report);
    CHECK(report->ok());
    CHECK(kernel.massProps(*report->shapeOf(report->bodies().at(0))).volume == 24.0);  // 2 * 3 * 4 mm^3
}

TEST_CASE("plugins load after the plugins they need", "[plugin][host]") {
    OrderGuard guard;
    PluginHost host;
    // Added in the "wrong" order on purpose.
    host.addBuiltin({manifest("test.c", R"("test.b")"), &recordA});
    host.addBuiltin({manifest("test.b", R"("test.a")"), &recordA});
    host.addBuiltin({manifest("test.a"), &recordA});
    host.addBuiltin({manifest("test.z"), &recordA});
    host.loadAll();
    // Ids in order, each one as soon as what it needs has loaded: the same on every computer.
    CHECK(guard.seen == std::vector<std::string>{"test.a", "test.b", "test.c", "test.z"});
    CHECK(loadedIds(host) == guard.seen);  // listed in load order
}

TEST_CASE("one bad plugin doesn't stop the others", "[plugin][host]") {
    OrderGuard guard;
    PluginHost host;
    host.addBuiltin({manifest("test.good"), &recordA});
    host.addBuiltin({manifest("test.needs_missing", R"("test.not_installed")"), &recordA});
    host.addBuiltin({manifest("test.old", "", kPluginApiVersion + 1), &recordA});
    host.addBuiltin({manifest("test.needs_old", R"("test.old")"), &recordA});
    host.addBuiltin({"{ damaged", &recordA});
    host.loadAll();

    CHECK(guard.seen == std::vector<std::string>{"test.good"});
    CHECK(get(host, "test.good").state == PluginState::Loaded);

    const auto& missing = get(host, "test.needs_missing");
    CHECK(missing.state == PluginState::Failed);
    CHECK(firstCode(missing) == "plugin.missing_dependency");
    CHECK(missing.issues[0].message.find("test.not_installed") != std::string::npos);

    const auto& old = get(host, "test.old");
    CHECK(firstCode(old) == "plugin.api_version");
    CHECK(old.issues[0].message.find("different version of SketchBillet") != std::string::npos);

    const auto& needsOld = get(host, "test.needs_old");
    CHECK(needsOld.state == PluginState::Skipped);
    CHECK(firstCode(needsOld) == "plugin.dependency_failed");

    // The damaged one is listed too, so the Plugin manager can show it.
    CHECK(host.plugins().size() == 5);
    CHECK(host.plugins().front().manifest.id == "test.good");  // loaded ones first
}

TEST_CASE("plugins that need each other load, with no warning", "[plugin][host]") {
    OrderGuard guard;
    PluginHost host;
    host.addBuiltin({manifest("test.egg", R"("test.chicken")"), &recordA});
    host.addBuiltin({manifest("test.chicken", R"("test.egg")"), &recordA});
    host.loadAll();
    CHECK(guard.seen == std::vector<std::string>{"test.chicken", "test.egg"});  // id order inside a loop
    CHECK(get(host, "test.egg").state == PluginState::Loaded);
    CHECK(get(host, "test.chicken").state == PluginState::Loaded);
    // Loops are allowed: two-phase startup makes them safe.
    CHECK(get(host, "test.chicken").issues.empty());
    CHECK(get(host, "test.egg").issues.empty());
}

TEST_CASE("only the first of two plugins with one id loads", "[plugin][host]") {
    OrderGuard guard;
    PluginHost host;
    host.addBuiltin({manifest("test.same"), &recordA});
    host.addBuiltin({manifest("test.same"), &recordA});
    host.loadAll();
    CHECK(guard.seen.size() == 1);
    REQUIRE(host.plugins().size() == 2);
    CHECK(firstCode(host.plugins()[1]) == "plugin.duplicate");
}

TEST_CASE("a plugin that throws or fails leaves nothing behind", "[plugin][host]") {
    PluginHost host;
    host.addBuiltin({manifest("test.throws"), &throws});
    host.addBuiltin({manifest("test.fails"), &fails});
    const auto before =
        host.events().listenerCount(DocumentChanged::kType);  // SketchBillet's own (the selection)
    host.loadAll();

    const auto& t = get(host, "test.throws");
    CHECK(t.state == PluginState::Failed);
    CHECK(firstCode(t) == "plugin.register_failed");
    CHECK(t.issues[0].message.find("no config file") != std::string::npos);
    CHECK(host.commands().info("test.never") == nullptr);

    const auto& f = get(host, "test.fails");
    CHECK(f.state == PluginState::Failed);
    CHECK(f.issues[0].message.find("3D printer") != std::string::npos);

    // Neither plugin's listener is still connected.
    CHECK(host.events().listenerCount(DocumentChanged::kType) == before);
}

TEST_CASE("two plugins can't add the same command", "[plugin][host]") {
    OrderGuard guard;
    PluginHost host;
    host.addBuiltin({manifest("test.first"), &addThing});
    host.addBuiltin({manifest("test.second"), &addThing});
    host.loadAll();
    CHECK(get(host, "test.first").state == PluginState::Loaded);
    CHECK(get(host, "test.first").commands == std::vector<std::string>{"test.thing"});
    const auto& second = get(host, "test.second");
    CHECK(second.state == PluginState::Failed);
    CHECK(second.issues[0].message.find("same name") != std::string::npos);
}

TEST_CASE("broken outside plugins are refused with a plain message", "[plugin][host]") {
    PluginHost host;
    host.addBuiltin(plugins::modelingPlugin());
    host.addFolder(SB_TEST_PLUGIN_FOLDER);
    host.addFolder("this/folder/does/not/exist");  // skipped quietly
    host.loadAll();

    CHECK(get(host, "sb.modeling").state == PluginState::Loaded);
    CHECK(firstCode(get(host, "test.noentry")) == "plugin.library_bad");
    CHECK(get(host, "test.noentry").issues[0].message.find("SB_PLUGIN_ENTRY") != std::string::npos);
    CHECK(firstCode(get(host, "test.oldapi")) == "plugin.api_version");
    const auto& bad = get(host, "test.badname");
    CHECK(firstCode(bad) == "plugin.register_failed");
    CHECK(bad.issues[0].message.find("must start with \"test.badname.\"") != std::string::npos);
    // The built-in command it tried to take is still sb.modeling's.
    CHECK(host.commands().info("feature.add_box")->label == "Add box");
}

TEST_CASE("outside plugins can't use SketchBillet's ids or skip their library", "[plugin][host]") {
    const auto dir = std::filesystem::temp_directory_path() / "sb_plugin_host_test";
    std::filesystem::remove_all(dir);
    auto write = [&](const std::string& folder, const std::string& json) {
        std::filesystem::create_directories(dir / folder);
        std::ofstream(dir / folder / "plugin.json") << json;
    };
    const std::string api = std::to_string(kPluginApiVersion);
    write("fake", R"({"id": "sb.fake", "name": "Fake", "version": "1", "apiVersion": )" + api +
                      R"(, "library": "fake"})");
    write("nolib",
          R"({"id": "test.nolib", "name": "No library", "version": "1", "apiVersion": )" + api + "}");
    write("gone", R"({"id": "test.gone", "name": "Gone", "version": "1", "apiVersion": )" + api +
                      R"(, "library": "gone"})");
    write("broken", "{ not json");
    std::filesystem::create_directories(dir / "not_a_plugin");  // no plugin.json: ignored

    PluginHost host;
    host.addFolder(dir);
    host.loadAll();
    CHECK(firstCode(get(host, "sb.fake")) == "plugin.reserved_id");
    CHECK(get(host, "sb.fake").issues[0].message.find("yourname.fake") != std::string::npos);
    CHECK(firstCode(get(host, "test.nolib")) == "plugin.no_library");
    CHECK(firstCode(get(host, "test.gone")) == "plugin.library_missing");
    CHECK(get(host, "test.gone").issues[0].message.find(libraryFileName("gone")) != std::string::npos);
    CHECK(host.plugins().size() == 4);  // the damaged one is listed by folder name

    std::filesystem::remove_all(dir);
}

TEST_CASE("library file names follow the system", "[plugin][host]") {
#if defined(_WIN32)
    CHECK(libraryFileName("hello") == "hello.dll");
#elif defined(__APPLE__)
    CHECK(libraryFileName("hello") == "hello.dylib");
#else
    CHECK(libraryFileName("hello") == "hello.so");
#endif
}

namespace {

struct FakeService {
    static constexpr const char* kServiceName = "test.fake";
    int value = 42;
};

int seenService = 0;

void usesService(PluginContext& ctx) {
    auto* fake = ctx.service<FakeService>();
    seenService = fake ? fake->value : -1;
}

void goodAction(PluginContext& ctx) {
    ctx.addAction({.id = "test.actions.box", .text = "Box", .menu = "Create", .command = "feature.add_box"});
}
void badActionId(PluginContext& ctx) {
    ctx.addAction({.id = "Not An Id", .text = "Box", .menu = "Create", .command = "feature.add_box"});
}
void unknownCommand(PluginContext& ctx) {
    ctx.addAction(
        {.id = "test.unknown.go", .text = "Go", .menu = "Create", .command = "test.unknown.nothing"});
}

}  // namespace

TEST_CASE("plugins find services the program provides", "[plugin][host]") {
    FakeService fake;
    {
        PluginHost host;
        host.provide(fake);
        host.addBuiltin({manifest("test.service"), &usesService});
        host.loadAll();
        CHECK(seenService == 42);
    }
    PluginHost cli;  // like sketchbillet_cli: nothing provided
    cli.addBuiltin({manifest("test.service"), &usesService});
    cli.loadAll();
    CHECK(seenService == -1);
}

TEST_CASE("sb.modeling adds menu items that run its commands", "[plugin][host]") {
    PluginHost host;
    host.addBuiltin(plugins::modelingPlugin());
    host.loadAll();
    std::vector<std::string> ids;
    for (const auto& a : host.actions()) {
        ids.push_back(a.id);
        CHECK(a.plugin == "sb.modeling");
        CHECK((a.run || a.openFile
                   ? a.command.empty()
                   : host.commands().info(a.command) != nullptr));  // a command, or its own code
        CHECK_FALSE(a.tip.empty());
    }
    CHECK(ids == std::vector<std::string>{"sb.modeling.box",
                                          "sb.modeling.cylinder",
                                          "sb.modeling.union",
                                          "sb.modeling.cut",
                                          "sb.modeling.intersect",
                                          "sb.modeling.move",
                                          "sb.modeling.linked_copy",
                                          "sb.modeling.unlink",
                                          "sb.modeling.extrude",
                                          "sb.modeling.revolve",
                                          "sb.modeling.sweep",
                                          "sb.modeling.loft",
                                          "sb.modeling.rib",
                                          "sb.modeling.hole",
                                          "sb.modeling.hole_edges",
                                          "sb.modeling.pattern_linear",
                                          "sb.modeling.pattern_circular",
                                          "sb.modeling.mirror",
                                          "sb.modeling.shell",
                                          "sb.modeling.draft",
                                          "sb.modeling.thread",
                                          "sb.modeling.fillet",
                                          "sb.modeling.chamfer",
                                          "sb.modeling.pick_edges",
                                          "sb.modeling.duplicate",
                                          "sb.modeling.turn_off",
                                          "sb.modeling.turn_on",
                                          "sb.modeling.use_for_reference",
                                          "sb.modeling.make_body",
                                          "sb.modeling.new_folder",
                                          "sb.modeling.delete",
                                          "sb.modeling.insert_part",
                                          "sb.modeling.insert_copy",
                                          "sb.modeling.parts_from_bodies",
                                          "sb.modeling.new_part",
                                          "sb.modeling.add_component",
                                          "sb.modeling.ground",
                                          "sb.modeling.delete_component",
                                          "sb.modeling.edit_part",
                                          "sb.modeling.open_part",
                                          "sb.modeling.joint",
                                          "sb.modeling.reset_joints",
                                          "sb.modeling.update_links",
                                          "sb.modeling.find_file",
                                          "sb.modeling.make_inside",
                                          "sb.modeling.save_part",
                                          "sb.modeling.explode",
                                          "sb.modeling.explode_step"});
    CHECK(get(host, "sb.modeling").actions == ids);
}

TEST_CASE("bad actions stop a plugin from loading", "[plugin][host]") {
    PluginHost host;
    host.addBuiltin(plugins::modelingPlugin());
    host.addBuiltin({manifest("test.actions", R"("sb.modeling")"), &goodAction});
    host.addBuiltin({manifest("test.again", R"("sb.modeling")"), &goodAction});  // same action id
    host.addBuiltin({manifest("test.badid", R"("sb.modeling")"), &badActionId});
    host.addBuiltin({manifest("test.unknown"), &unknownCommand});
    host.loadAll();

    CHECK(get(host, "test.actions").state == PluginState::Loaded);
    CHECK(get(host, "test.again").issues.at(0).message.find("same id") != std::string::npos);
    CHECK(get(host, "test.badid").issues.at(0).message.find("must start with") != std::string::npos);
    CHECK(get(host, "test.unknown").issues.at(0).message.find("no loaded plugin has") != std::string::npos);
    // Nothing from the failed plugins is left behind.
    std::size_t fromTests = 0;
    for (const auto& a : host.actions()) fromTests += a.plugin.rfind("test.", 0) == 0 ? 1 : 0;
    CHECK(fromTests == 1);
}
