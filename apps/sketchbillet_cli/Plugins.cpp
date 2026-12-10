#include "Plugins.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "Drawings.h"
#include "sb/io/LinkedParts.h"
#include "sb/io/SketchBilletFile.h"
#include "sb/kernel_occt/OcctKernel.h"
#include "sb/model/AssemblyMass.h"
#include "sb/plugin/PluginHost.h"
#include "sb/plugins/Modeling.h"
#include "sb/sketch_planegcs/PlaneGcsSolver.h"

namespace sb::cli {

namespace {

void printIssues(const Diagnostics& issues, const char* indent = "") {
    for (const auto& d : issues) {
        const char* kind = d.severity == Severity::Error     ? "error"
                           : d.severity == Severity::Warning ? "warning"
                                                             : "note";
        std::fprintf(stderr, "%s%s [%s]: %s", indent, kind, d.code.c_str(), d.message.c_str());
        if (!d.detail.empty()) std::fprintf(stderr, " (%s)", d.detail.c_str());
        std::fprintf(stderr, "\n");
    }
}

// Same words as sketchbillet_cli open.
const char* statusName(model::FeatureStatus s) {
    switch (s) {
        case model::FeatureStatus::Ok:
            return "ok";
        case model::FeatureStatus::Failed:
            return "failed";
        case model::FeatureStatus::Blocked:
            return "blocked";
        case model::FeatureStatus::Suppressed:
            return "off";
        case model::FeatureStatus::RolledBack:
            return "rolled back";
    }
    return "?";
}

const char* stateName(plugin::PluginState s) {
    switch (s) {
        case plugin::PluginState::Loaded:
            return "loaded";
        case plugin::PluginState::Failed:
            return "failed";
        case plugin::PluginState::Skipped:
            return "skipped";
    }
    return "?";
}

// Takes the "--plugins <folder>" and "--slow-start-ms <n>" options off the
// argument list, then loads the plugins. False (with a message) if an option is bad.
bool loadPlugins(plugin::PluginHost& host, std::vector<std::string_view>& args) {
    host.addBuiltin(plugins::modelingPlugin());
    for (std::size_t i = 0; i + 1 < args.size();) {
        if (args[i] == "--plugins") {
            host.addFolder(std::filesystem::path(std::string(args[i + 1])));
        } else if (args[i] == "--slow-start-ms") {
            const std::string text(args[i + 1]);
            char* end = nullptr;
            const long ms = std::strtol(text.c_str(), &end, 10);
            if (text.empty() || *end != '\0' || ms < 0) {
                std::fprintf(stderr,
                             "error: --slow-start-ms needs a whole number of milliseconds, like 500 (0 turns "
                             "the warning off).\n");
                return false;
            }
            host.setSlowStartLimit(std::chrono::milliseconds(ms));
        } else {
            ++i;
            continue;
        }
        args.erase(args.begin() + static_cast<std::ptrdiff_t>(i),
                   args.begin() + static_cast<std::ptrdiff_t>(i) + 2);
    }
    host.loadAll();
    return true;
}

std::optional<std::string> takeOption(std::vector<std::string_view>& args, std::string_view name) {
    for (std::size_t i = 0; i + 1 < args.size(); ++i) {
        if (args[i] == name) {
            std::string value(args[i + 1]);
            args.erase(args.begin() + static_cast<std::ptrdiff_t>(i),
                       args.begin() + static_cast<std::ptrdiff_t>(i) + 2);
            return value;
        }
    }
    return std::nullopt;
}

std::optional<double> toNumber(const std::string& s) {
    errno = 0;
    char* end = nullptr;
    const double d = std::strtod(s.c_str(), &end);
    if (s.empty() || errno != 0 || *end != '\0') return std::nullopt;
    return d;
}

// Turns "name=value" text into a typed argument, using the command's description.
std::optional<model::ArgValue> parseArg(const model::ArgSpec& spec, const std::string& text,
                                        const model::Document& doc, std::string& why) {
    using model::ArgType;
    switch (spec.type) {
        case ArgType::Number:
            if (auto d = toNumber(text)) return *d;
            why = spec.name + " must be a number, like 20 or 2.5";
            return std::nullopt;
        case ArgType::Integer: {
            auto d = toNumber(text);
            if (d && *d == static_cast<double>(static_cast<std::int64_t>(*d)))
                return static_cast<std::int64_t>(*d);
            why = spec.name + " must be a whole number, like 3";
            return std::nullopt;
        }
        case ArgType::Bool:
            if (text == "true" || text == "yes") return true;
            if (text == "false" || text == "no") return false;
            why = spec.name + " must be true or false";
            return std::nullopt;
        case ArgType::Text:
        case ArgType::Choice:
            return text;
        case ArgType::Vec3: {
            const auto c1 = text.find(',');
            const auto c2 = c1 == std::string::npos ? c1 : text.find(',', c1 + 1);
            if (c2 != std::string::npos) {
                auto x = toNumber(text.substr(0, c1)), y = toNumber(text.substr(c1 + 1, c2 - c1 - 1)),
                     z = toNumber(text.substr(c2 + 1));
                if (x && y && z) return kernel::Vec3{*x, *y, *z};
            }
            why = spec.name + " must be three numbers in mm, like 10,20,30";
            return std::nullopt;
        }
        case ArgType::Vec2: {
            const auto c = text.find(',');
            if (c != std::string::npos) {
                auto x = toNumber(text.substr(0, c)), y = toNumber(text.substr(c + 1));
                if (x && y) return sketch::Point2{*x, *y};
            }
            why = spec.name + " must be two numbers in mm, like 10,20";
            return std::nullopt;
        }
        case ArgType::GeometryList:
        case ArgType::Face:
        case ArgType::FaceList:
        case ArgType::JointSide:
            return text;  // edge or face numbers: read once the design is rebuilt (see geometryArgs())
        case ArgType::Vec2List: {
            // Points split by "/", so the shell needs no quotes: 0,0/0,30/40,30.
            std::vector<sketch::Point2> points;
            std::size_t from = 0;
            for (;;) {
                const auto slash = text.find('/', from);
                const std::string item =
                    text.substr(from, slash == std::string::npos ? std::string::npos : slash - from);
                const auto c = item.find(',');
                auto x = c == std::string::npos ? std::nullopt : toNumber(item.substr(0, c));
                auto y = c == std::string::npos ? std::nullopt : toNumber(item.substr(c + 1));
                if (!x || !y) {
                    why = spec.name + " must be points in mm split by /, like 0,0/0,30/40,30/40,0";
                    return std::nullopt;
                }
                points.push_back({*x, *y});
                if (slash == std::string::npos) return points;
                from = slash + 1;
            }
        }
        case ArgType::FeatureRef: {
            for (std::size_t i = 0; i < doc.featureCount(); ++i) {
                if (doc.featureAt(i).name() == text) return doc.featureAt(i).id();
            }
            if (auto id = FeatureId::parse(text)) return *id;
            // In an assembly: a step of one of its parts, as Part.Step (like Wheel.Tire)
            // or just Step if only one part has one called that.
            std::vector<FeatureId> found;
            const auto dot = text.find('.');
            for (const auto* part : doc.parts())
                for (std::size_t i = 0; i < part->featureCount(); ++i) {
                    const auto& f = part->featureAt(i);
                    if (f.name() == text ||
                        (dot != std::string::npos && part->name() == text.substr(0, dot) &&
                         f.name() == text.substr(dot + 1)))
                        found.push_back(f.id());
                }
            if (found.size() == 1) return found.front();
            if (found.size() > 1) {
                why = "more than one of " + doc.name() + "'s parts has a step called " + text +
                      ": say which, like Part." + text;
                return std::nullopt;
            }
            why = spec.name + " must be the name of a step in the design, like Box1";
            return std::nullopt;
        }
        case ArgType::FolderRef:
            if (const auto* folder = doc.findFolder(std::string_view(text))) return folder->id;
            if (auto id = FolderId::parse(text)) return *id;
            why = spec.name +
                  " must be the name of a folder in the design, like Folder1 (there's no folder called " +
                  text + ")";
            return std::nullopt;
        case ArgType::FeatureList: {
            auto byName = [&](const std::string& name) -> std::optional<FeatureId> {
                for (std::size_t i = 0; i < doc.featureCount(); ++i) {
                    if (doc.featureAt(i).name() == name) return doc.featureAt(i).id();
                }
                return FeatureId::parse(name);
            };
            if (auto one = byName(text)) return std::vector<FeatureId>{*one};  // a name with a comma in it
            std::vector<FeatureId> ids;
            std::size_t from = 0;
            for (;;) {
                const auto comma = text.find(',', from);
                const std::string name =
                    text.substr(from, comma == std::string::npos ? std::string::npos : comma - from);
                auto id = byName(name);
                if (!id) {
                    why = spec.name +
                          " must be names of steps in the design, separated by commas, like Box1,Hole" +
                          (name.empty() ? std::string() : " (there's no step called " + name + ")");
                    return std::nullopt;
                }
                ids.push_back(*id);
                if (comma == std::string::npos) return ids;
                from = comma + 1;
            }
        }
    }
    return std::nullopt;
}

}  // namespace

namespace {

const char* typeName(model::ArgType t) {
    switch (t) {
        case model::ArgType::Number:
            return "number";
        case model::ArgType::Integer:
            return "whole number";
        case model::ArgType::Bool:
            return "true or false";
        case model::ArgType::Text:
            return "text";
        case model::ArgType::Vec3:
            return "x,y,z";
        case model::ArgType::Vec2:
            return "x,y";
        case model::ArgType::Vec2List:
            return "x,y/x,y/...";
        case model::ArgType::GeometryList:
            return "edge numbers";
        case model::ArgType::Face:
            return "face number";
        case model::ArgType::FaceList:
            return "face numbers";
        case model::ArgType::FeatureRef:
            return "step name";
        case model::ArgType::FeatureList:
            return "step names";
        case model::ArgType::FolderRef:
            return "folder name";
        case model::ArgType::Choice:
            return "choice";
        case model::ArgType::JointSide:
            return "component[:face|edge|corner:n]";
    }
    return "?";
}

// Which plugin added a command.
std::string ownerOf(const plugin::PluginHost& host, const std::string& name) {
    for (const auto& p : host.plugins()) {
        for (const auto& c : p.commands) {
            if (c == name) return p.manifest.id;
        }
    }
    return "?";
}

}  // namespace

int help(int argc, char** argv) {
    std::vector<std::string_view> args(argv + 2, argv + argc);
    plugin::PluginHost host;
    if (!loadPlugins(host, args)) return 2;
    if (args.size() > 1) {
        std::fprintf(stderr, "usage: sketchbillet_cli help [--plugins <folder>]... [<command>]\n");
        return 2;
    }
    if (args.empty()) {
        std::printf("Commands for sketchbillet_cli run:\n");
        for (const auto* c : host.commands().commands()) {
            std::printf("  %-24s %s\n", c->name.c_str(), c->label.c_str());
        }
        std::printf("Run \"sketchbillet_cli help <command>\" to see a command's settings.\n");
        return 0;
    }
    const std::string name(args[0]);
    const auto* c = host.commands().info(name);
    if (!c) {
        std::fprintf(stderr,
                     "error: there is no command called %s. Run \"sketchbillet_cli help\" to see them.\n",
                     name.c_str());
        return 1;
    }
    std::printf("%s: %s (from %s)\n", c->name.c_str(), c->label.c_str(), ownerOf(host, name).c_str());
    std::printf("  %s\n", c->description.c_str());
    if (c->args.empty()) {
        std::printf("  No settings.\n");
        return 0;
    }
    std::printf("Settings:\n");
    for (const auto& a : c->args) {
        std::string kind = typeName(a.type);
        if (a.type == model::ArgType::Choice) {
            kind.clear();
            for (const auto& choice : a.choices) kind += (kind.empty() ? "" : "|") + choice;
        }
        std::printf("  %-10s %-20s %-9s %s\n", a.name.c_str(), kind.c_str(),
                    a.required ? "required" : "optional", a.description.c_str());
    }
    return 0;
}

int listPlugins(int argc, char** argv) {
    std::vector<std::string_view> args(argv + 2, argv + argc);
    const auto strict = std::find(args.begin(), args.end(), "--strict");
    const bool isStrict = strict != args.end();
    if (isStrict) args.erase(strict);
    plugin::PluginHost host;
    if (!loadPlugins(host, args)) return 2;
    if (!args.empty()) {
        std::fprintf(
            stderr,
            "usage: sketchbillet_cli plugins [--plugins <folder>]... [--slow-start-ms <n>] [--strict]\n");
        return 2;
    }

    bool allLoaded = true;
    bool warned = false;
    for (const auto& p : host.plugins()) {
        const auto& m = p.manifest;
        std::printf("%-8s %s %s  %s%s\n", stateName(p.state), m.id.empty() ? "(no id)" : m.id.c_str(),
                    m.version.c_str(), m.name.c_str(), p.builtin ? " (built in)" : "");
        if (!m.tier.empty()) std::printf("           tier    %s\n", m.tier.c_str());
        for (const auto& t : m.tiers) {
            std::string where;
            if (!t.after.empty()) where += "after " + t.after;
            if (!t.before.empty()) where += (where.empty() ? "" : ", ") + std::string("before ") + t.before;
            std::printf("           adds tier %s (%s)\n", t.name.c_str(), where.c_str());
        }
        for (const auto& c : p.commands) std::printf("           command %s\n", c.c_str());
        for (const auto& svc : p.services) std::printf("           service %s\n", svc.c_str());
        for (const auto& a : host.actions()) {
            if (a.plugin != m.id) continue;
            // An action runs a command, or the plugin's own code (often with a check
            // mark), or opens a design file.
            const std::string what = !a.command.empty() ? a.command
                                     : a.openFile       ? std::string("opens a file")
                                     : a.checked        ? std::string("check mark")
                                                        : std::string("runs plugin code");
            std::printf("           action  %s > %s  (%s)\n", a.menu.c_str(), a.text.c_str(), what.c_str());
        }
        for (const auto& line : p.messages) std::printf("           log: %s\n", line.c_str());
        printIssues(p.issues, "           ");
        if (p.state != plugin::PluginState::Loaded) allLoaded = false;
        for (const auto& d : p.issues) warned = warned || d.severity == Severity::Warning;
    }
    // --strict: warnings fail too, for plugin authors' CI.
    return allLoaded && !(isStrict && warned) ? 0 : 1;
}

// Turns edge numbers (as `sketchbillet_cli open <file> --edges <body>` lists them,
// from 1) into lasting references to those edges. The body is the "body"
// argument, or the body of the Fillet or Chamfer in "feature". Prints why and
// returns false if they can't be read.
// A joint side as typed: "Wheel 1", "Wheel 1:edge:3", "Wheel 1:Hub:face:2",
// "Arm 1:point:4", with ":start" or ":end" after a straight edge's number.
std::optional<model::JointOrigin> jointSide(const model::Document& assembly,
                                            const model::RebuildReport& report, const std::string& name,
                                            const std::string& text, std::string& why) {
    std::vector<std::string> parts;
    for (std::size_t from = 0;;) {
        const auto colon = text.find(':', from);
        parts.push_back(text.substr(from, colon == std::string::npos ? std::string::npos : colon - from));
        if (colon == std::string::npos) break;
        from = colon + 1;
    }
    const auto* c = assembly.findComponent(std::string_view(parts[0]));
    if (!c) {
        std::string names;
        for (const auto& each : assembly.components()) names += (names.empty() ? "" : ", ") + each.name;
        why = name + " must start with a component, like Wheel 1" +
              (names.empty() ? std::string(".") : ": " + assembly.name() + "'s are " + names + ".");
        return std::nullopt;
    }
    model::JointOrigin o;
    o.component = c->id;
    if (parts.size() == 1) return o;  // the part's own origin
    auto kindOf = [](const std::string& word) -> std::optional<kernel::TopoKind> {
        if (word == "face") return kernel::TopoKind::Face;
        if (word == "edge") return kernel::TopoKind::Edge;
        if (word == "point" || word == "corner") return kernel::TopoKind::Vertex;
        return std::nullopt;
    };
    std::size_t at = 1;
    std::string bodyName;
    if (!kindOf(parts[1])) bodyName = parts[at++];
    const auto kind = at < parts.size() ? kindOf(parts[at]) : std::nullopt;
    const auto n = at + 1 < parts.size() ? toNumber(parts[at + 1]) : std::nullopt;
    const std::string end = at + 2 < parts.size() ? parts[at + 2] : std::string();
    if (!kind || !n || at + 3 < parts.size() || (!end.empty() && end != "start" && end != "end")) {
        why = name + " must be a component, then face, edge or point and its number, like " + c->name +
              ":edge:3 (" + text +
              " isn't one). To see the numbers: sketchbillet_cli open <design.sb> --edges \"" + c->name +
              "\"";
        return std::nullopt;
    }
    const auto found = componentBody(assembly, report, c->name, bodyName, why);
    if (!found) return std::nullopt;
    const auto count = found->names->of(*kind).size();
    if (*n != std::floor(*n) || *n < 1 || *n > static_cast<double>(count)) {
        const char* word = *kind == kernel::TopoKind::Face   ? "face"
                           : *kind == kernel::TopoKind::Edge ? "edge"
                                                             : "point";
        const char* list = *kind == kernel::TopoKind::Face   ? "--faces"
                           : *kind == kernel::TopoKind::Edge ? "--edges"
                                                             : "--points";
        why = name + "'s " + word + " must be from 1 to " + std::to_string(count) + " on " + c->name + " (" +
              parts[at + 1] + " isn't one). To see them: sketchbillet_cli open <design.sb> " + list + " \"" +
              c->name + "\"";
        return std::nullopt;
    }
    const auto order = model::listingOrder(found->names->elements, *kind);
    o.body = found->body->id();
    o.element = model::referTo(*found->names, *kind, order.at(static_cast<std::size_t>(*n) - 1));
    o.at = end == "start" ? model::OriginAt::Start
           : end == "end" ? model::OriginAt::End
                          : model::OriginAt::Middle;
    return o;
}

std::optional<ComponentBody> componentBody(const model::Document& assembly,
                                           const model::RebuildReport& report, const std::string& component,
                                           const std::string& body, std::string& why) {
    const auto* c = assembly.findComponent(std::string_view(component));
    const auto* part = c ? assembly.findPart(c->part) : nullptr;
    const auto* built = c ? report.part(c->part) : nullptr;
    if (!c || !part || !built) {
        std::string names;
        for (const auto& each : assembly.components()) names += (names.empty() ? "" : ", ") + each.name;
        why = assembly.name() + " has no component called " + component + ". Its components are: " + names +
              ".";
        return std::nullopt;
    }
    const model::Feature* step = nullptr;
    if (body.empty()) {
        if (built->bodies().size() != 1) {
            std::string names;
            for (const auto& b : built->bodies())
                names += (names.empty() ? "" : ", ") + part->find(b)->name();
            why = c->name + "'s part, " + part->name() +
                  (built->bodies().empty() ? ", has no bodies yet."
                                           : ", has more than one body: say which, like " + c->name + ":" +
                                                 part->find(built->bodies().front())->name() +
                                                 " (its bodies are " + names + ").");
            return std::nullopt;
        }
        step = part->find(built->bodies().front());
    } else {
        for (std::size_t i = 0; i < part->featureCount(); ++i) {
            if (part->featureAt(i).name() == body) step = &part->featureAt(i);
        }
    }
    const auto* r = step ? built->result(step->id()) : nullptr;
    if (!r || !r->names) {
        why = part->name() + " has no body called " + body + ".";
        return std::nullopt;
    }
    return ComponentBody{c, part, step, r->names.get()};
}

bool geometryArgs(const model::CommandInfo& info, model::Args& values, const model::Document& doc,
                  kernel::IKernel& kernel, sketch::ISketchSolver& solver) {
    // A joint's sides, on an assembly's components.
    for (const auto& spec : info.args) {
        if (spec.type != model::ArgType::JointSide || !values.count(spec.name)) continue;
        if (doc.kind() != model::DocKind::Assembly) {
            std::fprintf(stderr,
                         "error: %s is a part, not an assembly, so it has no components to join. Start an "
                         "assembly with assembly.new.\n",
                         doc.name().c_str());
            return false;
        }
        const auto report = doc.regenerate(kernel, &solver);
        std::string why;
        auto side = jointSide(doc, report, spec.name, std::get<std::string>(values[spec.name]), why);
        if (!side) {
            std::fprintf(stderr, "error: %s\n", why.c_str());
            return false;
        }
        values[spec.name] = *side;
    }
    for (const auto& spec : info.args) {
        const bool oneFace = spec.type == model::ArgType::Face;
        const bool faces = oneFace || spec.type == model::ArgType::FaceList;
        if ((spec.type != model::ArgType::GeometryList && !faces) || !values.count(spec.name)) continue;
        const auto kind = faces ? kernel::TopoKind::Face : kernel::TopoKind::Edge;
        const std::string text = std::get<std::string>(values[spec.name]);
        FeatureId body = model::argFeature(values, "body");
        if (body.isNil() && !faces) {
            const auto* step = doc.find(model::argFeature(values, "feature"));
            if (const auto* e = dynamic_cast<const model::EdgeFeature*>(step)) {
                body = e->body();
            } else if (step) {
                std::fprintf(
                    stderr,
                    "error: %s isn't a Fillet or Chamfer, so it has no edges to pick. Pick a Fillet or "
                    "Chamfer.\n",
                    step->name().c_str());
                return false;
            }
        }
        // In an assembly, the body may be one of its parts' steps.
        const model::Document* owner = &doc;
        const auto* step = doc.find(body);
        for (const auto* part : doc.parts())
            if (!step && part->find(body)) {
                owner = part;
                step = part->find(body);
            }
        if (!step) {
            std::fprintf(stderr, "error: say which body %s %s on, with body=, like body=Extrude1.\n",
                         spec.name.c_str(), faces ? "is" : "are");
            return false;
        }
        const auto report = doc.regenerate(kernel, &solver);
        const auto* built = owner == &doc ? &report : report.part(owner->id());
        const auto* r = built ? built->result(body) : nullptr;
        if (!r || !r->names) {
            std::fprintf(stderr, "error: %s has no body to pick %s on: it's a sketch, or has a problem.\n",
                         step->name().c_str(), spec.name.c_str());
            return false;
        }
        const auto count = r->names->of(kind).size();
        const auto order = model::listingOrder(r->names->elements, kind);
        std::vector<model::GeometryRef> refs;
        std::size_t from = 0;
        for (;;) {
            const auto comma = oneFace ? std::string::npos : text.find(',', from);
            const std::string item =
                text.substr(from, comma == std::string::npos ? std::string::npos : comma - from);
            const auto n = toNumber(item);
            if (!n || *n != std::floor(*n) || *n < 1 || *n > static_cast<double>(count)) {
                if (faces && !oneFace) {
                    std::fprintf(
                        stderr,
                        "error: %s must be face numbers of %s from 1 to %zu, split by commas, like 1,6 "
                        "(%s isn't one). To see them: sketchbillet_cli open <design.sb> --faces %s\n",
                        spec.name.c_str(), step->name().c_str(), count, item.c_str(), step->name().c_str());
                } else if (faces) {
                    std::fprintf(stderr,
                                 "error: %s must be a face number of %s from 1 to %zu (%s isn't one). To see "
                                 "them: sketchbillet_cli open <design.sb> --faces %s\n",
                                 spec.name.c_str(), step->name().c_str(), count, item.c_str(),
                                 step->name().c_str());
                } else {
                    std::fprintf(
                        stderr,
                        "error: %s must be edge numbers of %s from 1 to %zu, split by commas, like 1,3 "
                        "(%s isn't one). To see them: sketchbillet_cli open <design.sb> --edges %s\n",
                        spec.name.c_str(), step->name().c_str(), count, item.c_str(), step->name().c_str());
                }
                return false;
            }
            refs.push_back(model::referTo(*r->names, kind, order.at(static_cast<std::size_t>(*n) - 1)));
            if (comma == std::string::npos) break;
            from = comma + 1;
        }
        if (oneFace) {
            values[spec.name] = refs.front();
        } else {
            values[spec.name] = std::move(refs);
        }
    }
    return true;
}

// Runs the command in `args` (its name, then name=value settings) on a design.
// Returns false, having said why, if it couldn't.
bool runOne(plugin::PluginHost& host, const DocId& id, const std::vector<std::string_view>& args,
            kernel::IKernel& kernel, sketch::ISketchSolver& solver) {
    auto& docs = host.documents();
    const std::string name(args[0]);
    const auto* info = host.commands().info(name);
    if (!info) {
        std::fprintf(stderr,
                     "error: there is no command called %s. Run \"sketchbillet_cli plugins\" to see them.\n",
                     name.c_str());
        return false;
    }
    model::Args values;
    for (std::size_t i = 1; i < args.size(); ++i) {
        const std::string arg(args[i]);
        const auto eq = arg.find('=');
        const auto argName = arg.substr(0, eq);
        const model::ArgSpec* spec = nullptr;
        for (const auto& s : info->args) {
            if (s.name == argName) spec = &s;
        }
        if (eq == std::string::npos || !spec) {
            std::fprintf(stderr, "error: %s has no setting called %s.", info->label.c_str(), argName.c_str());
            std::fprintf(stderr, " Its settings are:");
            for (const auto& s : info->args) std::fprintf(stderr, " %s", s.name.c_str());
            std::fprintf(stderr, "\n");
            return false;
        }
        std::string why;
        auto value = parseArg(*spec, arg.substr(eq + 1), *docs.find(id), why);
        if (!value) {
            std::fprintf(stderr, "error: %s\n", why.c_str());
            return false;
        }
        values[argName] = *value;
    }

    if (!geometryArgs(*info, values, *docs.find(id), kernel, solver)) return false;

    if (auto issues = docs.run(id, name, values); !issues.empty()) {
        printIssues(issues);
        return false;
    }
    return true;
}

int runCommand(int argc, char** argv) {
    auto usage = [] {
        std::fprintf(stderr,
                     "usage: sketchbillet_cli run [--plugins <folder>]... [--open <in.sb>] [--save <out.sb>] "
                     "[--part <name>] [--projection third|first] [<command> [name=value]...]\n");
        return 2;
    };
    std::vector<std::string_view> args(argv + 2, argv + argc);
    auto kernel = kernel::makeOcctKernel();
    auto solver = sketch::makePlaneGcsSolver();
    plugin::PluginHost host(kernel.get(), solver.get());
    if (!loadPlugins(host, args)) return 2;
    const auto openPath = takeOption(args, "--open");
    const auto savePath = takeOption(args, "--save");
    const auto partName = takeOption(args, "--part");
    // A new drawing's projection, whatever the computer's country.
    if (const auto projection = takeOption(args, "--projection")) {
        const auto p = model::parseProjection(*projection);
        if (!p) {
            std::fprintf(stderr, "error: --projection is third or first, not %s.\n", projection->c_str());
            return 2;
        }
        auto defaults = model::drawingDefaults();
        defaults.projection = *p;
        model::setDrawingDefaults(defaults);
    }
    // No command: open and save again (an assembly's linked parts, updated as it opened).
    if (args.empty() && !(openPath && savePath)) return usage();
    if (partName && args.empty()) return usage();

    for (const auto& p : host.plugins()) {
        if (p.state != plugin::PluginState::Loaded) {
            std::fprintf(stderr, "warning: plugin %s didn't load (see sketchbillet_cli plugins)\n",
                         p.manifest.id.c_str());
        }
    }

    // The design: opened, or new.
    std::unique_ptr<model::Document> doc;
    if (openPath) {
        auto opened = io::openFile(*openPath);
        if (!opened.ok()) {
            printIssues(opened.issues);
            return 1;
        }
        printIssues(opened.notes);  // an assembly's linked parts: updated, moved or not found
        doc = std::move(opened.document);
    } else {
        const auto name =
            savePath ? std::filesystem::path(*savePath).stem().string() : std::string("Untitled");
        doc = std::make_unique<model::Document>(model::DocKind::Part, name);
    }
    auto& docs = host.documents();
    const DocId id = docs.add(std::move(doc));

    // --part: the command changes one of an assembly's inside parts, as Edit part
    // does in the app.
    DocId target = id;
    if (partName) {
        const auto& assembly = *docs.find(id);
        if (assembly.kind() != model::DocKind::Assembly) {
            std::fprintf(stderr,
                         "error: %s is a part, not an assembly, so it has no parts to change. Leave "
                         "out --part.\n",
                         assembly.name().c_str());
            return 1;
        }
        const auto* part = assembly.findPart(std::string_view(*partName));
        if (!part) {
            std::fprintf(stderr, "error: %s has no part called %s. Its parts are:", assembly.name().c_str(),
                         partName->c_str());
            for (const auto* p : assembly.parts()) std::fprintf(stderr, " %s", p->name().c_str());
            std::fprintf(stderr, "\n");
            return 1;
        }
        if (const auto* link = assembly.partLink(part->id())) {
            std::fprintf(stderr,
                         "error: %s is linked to %s, so change that file instead (run --open it --save it), "
                         "and %s uses it. Or make it an inside part first: part.make_inside part=\"%s\".\n",
                         part->name().c_str(), std::filesystem::path(link->path).filename().string().c_str(),
                         assembly.name().c_str(), part->name().c_str());
            return 1;
        }
        const auto& components = assembly.components();
        const auto c = std::find_if(components.begin(), components.end(),
                                    [&](const model::Component& each) { return each.part == part->id(); });
        if (c == components.end() || !docs.editPart(id, c->id).empty()) return 1;  // every part has one
        target = docs.active();
    }

    if (!args.empty() && !runOne(host, target, args, *kernel, *solver)) return 1;

    // Report every step (or, for an assembly, every component and part), then what plugins logged.
    const auto& design = *docs.find(id);
    const auto* report = docs.lastRebuild(id);
    const bool assembly = design.kind() == model::DocKind::Assembly;
    bool built = assembly ? printAssembly(design, *report, *kernel, false) : report->ok();
    if (!assembly)
        std::printf("%s: %zu %s\n", design.name().c_str(), design.featureCount(),
                    design.featureCount() == 1 ? "step" : "steps");
    for (std::size_t i = 0; !assembly && i < design.featureCount(); ++i) {
        const auto& f = design.featureAt(i);
        const auto* r = report->result(f.id());
        // A folder's name comes before its first step, and its steps are indented.
        if (design.rolledBack() && i == design.markerIndex())
            std::printf("  -- rolled back to here: the steps below aren't built --\n");
        const auto* folder = design.findFolder(design.folderOf(f.id()));
        if (folder && folder->steps.front() == f.id()) std::printf("  %s/\n", folder->name.c_str());
        std::printf(folder ? "    %-10s %s" : "  %-12s %s", f.name().c_str(), statusName(r->status));
        if (r->sketch && r->status == model::FeatureStatus::Ok) {
            std::printf("  %s", sketchSummary(static_cast<const model::SketchFeature&>(f).sketch(),
                                              r->sketch->freedom)
                                    .c_str());
        } else if (r->status == model::FeatureStatus::Ok && r->plane &&
                   f.type() == model::FeatureType::Plane) {
            std::printf("  %s", planeSummary(*r->plane).c_str());
        } else if (r->status == model::FeatureStatus::Ok) {
            const auto& material = design.materialOf(f.id());
            const auto mass = model::bodyMass(*kernel, r->shape, material);
            std::printf("  volume %s", volumeText(mass.volume, design.lengthUnit()).c_str());
            // Finished bodies also get their mass and material.
            const auto& bodies = report->bodies();
            if (std::find(bodies.begin(), bodies.end(), f.id()) != bodies.end()) {
                std::printf("  mass %.2f g (%s)", mass.grams, material.name.c_str());
            } else if (const auto& refs = report->referenceBodies();
                       std::find(refs.begin(), refs.end(), f.id()) != refs.end()) {
                std::printf("  for reference");  // no mass: it isn't one of the design's bodies
            }
        }
        std::printf("\n");
        printFormulas(f, design.lengthUnit(), folder ? "      " : "    ");
        printIssues(r->issues, "    ");
    }
    if (!assembly) printParameters(design);
    printDrawingsLine(design);
    if (!assembly) printDrawingIssues(design, *report, *kernel);
    for (const auto& p : host.plugins()) {
        for (const auto& line : p.messages) std::printf("[%s] %s\n", p.manifest.id.c_str(), line.c_str());
    }

    if (savePath) {
        // Through a temporary file, so a save that's cut short never leaves a broken design.
        if (auto issues = io::writeFile(design, *savePath); !issues.empty()) {
            printIssues(issues);
            return 1;
        }
        docs.markSaved(id);
        std::printf("wrote %s\n", savePath->c_str());
    }
    return built ? 0 : 1;
}

void printFormulas(const model::Feature& step, LengthUnit unit, const char* indent) {
    for (const auto& n : step.numbers()) {
        const auto text = step.formula(n.key);
        if (text.empty()) continue;
        const auto value = model::quantityText({step.number(n.key).value_or(0), n.dim}, unit);
        std::printf("%s%s = %s  (%s)\n", indent, n.key.c_str(), text.c_str(), value.c_str());
    }
}

void printParameters(const model::Document& doc) {
    const auto& table = doc.parameters();
    if (table.empty()) return;
    const auto values = table.evaluate();
    std::size_t width = 0;
    for (const auto& p : table.parameters()) width = std::max(width, p.name.size());
    std::printf("Parameters:\n");
    for (const auto& p : table.parameters()) {
        std::printf("  %-*s = %s", static_cast<int>(width), p.name.c_str(), p.expression.c_str());
        const auto* v = values.find(p.name);
        if (v && v->ok()) {
            const auto text = model::quantityText(*v->value, doc.lengthUnit());
            if (text != p.expression) std::printf("  (%s)", text.c_str());
            std::printf("\n");
        } else {
            std::printf("\n");
            for (const auto& d : v ? v->issues : Diagnostics{}) {
                std::printf("    problem [%s]: %s\n", d.code.c_str(), d.message.c_str());
            }
        }
    }
}

std::string planeSummary(const model::PlaneAxes& a) {
    const kernel::Vec3 n{a.x.y * a.y.z - a.x.z * a.y.y, a.x.z * a.y.x - a.x.x * a.y.z,
                         a.x.x * a.y.y - a.x.y * a.y.x};
    auto tidy = [](double v) { return std::abs(v) < 5e-7 ? 0.0 : v; };  // no "-0.00"
    char text[160];
    std::snprintf(text, sizeof text, "plane through %.2f,%.2f,%.2f mm, facing %.2f,%.2f,%.2f",
                  tidy(a.origin.x), tidy(a.origin.y), tidy(a.origin.z), tidy(n.x), tidy(n.y), tidy(n.z));
    return text;
}

std::string sketchSummary(const sketch::Sketch& sketch, int freedom) {
    int points = 0, lines = 0, circles = 0, arcs = 0, splines = 0;
    for (const auto& e : sketch.entities) {
        points += std::holds_alternative<sketch::PointShape>(e.shape) ? 1 : 0;
        lines += std::holds_alternative<sketch::LineShape>(e.shape) ? 1 : 0;
        circles += std::holds_alternative<sketch::CircleShape>(e.shape) ? 1 : 0;
        arcs += std::holds_alternative<sketch::ArcShape>(e.shape) ? 1 : 0;
        splines += std::holds_alternative<sketch::SplineShape>(e.shape) ? 1 : 0;
    }
    auto count = [](int n, const char* one, const char* many) {
        return std::to_string(n) + " " + (n == 1 ? one : many);
    };
    std::string out;
    auto add = [&](const std::string& part) { out += (out.empty() ? "" : ", ") + part; };
    if (lines) add(count(lines, "line", "lines"));
    if (circles) add(count(circles, "circle", "circles"));
    if (arcs) add(count(arcs, "arc", "arcs"));
    if (splines) add(count(splines, "spline", "splines"));
    if (points) add(count(points, "point", "points"));
    if (out.empty()) return "empty";
    add(count(static_cast<int>(sketch.constraints.size()), "constraint", "constraints"));
    add(freedom == 0 ? std::string("fully constrained") : "free to move " + count(freedom, "way", "ways"));
    return out;
}

std::string pointText(const kernel::Vec3& v, LengthUnit unit, bool length) {
    auto number = [&](double x) {
        if (!length) {
            char buf[32];
            std::snprintf(buf, sizeof buf, "%.3g", std::abs(x) < 1e-12 ? 0.0 : x);
            return std::string(buf);
        }
        const std::string t = lengthText(x, unit);
        return t.substr(0, t.find(' '));
    };
    std::string out = number(v.x) + ", " + number(v.y) + ", " + number(v.z);
    if (length) out += " " + std::string(unitSymbol(unit));
    return out;
}

// A joint's value in its units: degrees, or mm.
std::string jointValueText(const model::Joint& j, double v) {
    char text[48];
    if (j.kind == model::JointKind::Revolute) {
        std::snprintf(text, sizeof text, "%g\xC2\xB0", std::round(v * 180.0 / std::numbers::pi * 100) / 100);
    } else {
        std::snprintf(text, sizeof text, "%g mm", std::round(v * 100) / 100);
    }
    return text;
}

bool printAssembly(const model::Document& doc, const model::RebuildReport& report, kernel::IKernel& kernel,
                   bool directions) {
    const auto count = doc.components().size();
    std::printf("%s: assembly, %zu %s, %zu %s\n", doc.name().c_str(), count,
                count == 1 ? "component" : "components", doc.parts().size(),
                doc.parts().size() == 1 ? "part" : "parts");
    for (const auto& c : doc.components()) {
        const auto* part = doc.findPart(c.part);
        // Where it goes: placed by a joint ("joined"), or where it was put.
        const auto* placed = report.placementOf(c.id);
        const auto& at = placed ? *placed : c.placement;
        std::printf("  %-12s %-10s %-8s at %s\n", c.name.c_str(), part ? part->name().c_str() : "?",
                    c.grounded                   ? "grounded"
                    : report.placedByJoint(c.id) ? "joined"
                                                 : "free",
                    pointText(at.origin, doc.lengthUnit(), true).c_str());
        if (directions) {
            std::printf("    facing x %s, z %s\n", pointText(at.xAxis, doc.lengthUnit(), false).c_str(),
                        pointText(at.zAxis, doc.lengthUnit(), false).c_str());
        }
    }
    // Each joint: what it joins, how it moves, and anything wrong with it.
    if (!doc.joints().empty()) std::printf("Joints:\n");
    for (const auto& j : doc.joints()) {
        const auto* a = doc.findComponent(j.a.component);
        const auto* b = doc.findComponent(j.b.component);
        std::printf("  %-12s %-9s %s on %s", j.name.c_str(), model::jointKindName(j.kind),
                    b ? b->name.c_str() : "?", a ? a->name.c_str() : "?");
        if (j.kind != model::JointKind::Rigid) {
            std::printf(", at %s", jointValueText(j, j.value).c_str());
            if (j.lowest || j.highest)
                std::printf(", from %s to %s", j.lowest ? jointValueText(j, *j.lowest).c_str() : "any",
                            j.highest ? jointValueText(j, *j.highest).c_str() : "any");
        }
        if (j.off) std::printf(", off");
        std::printf("\n");
        if (const auto* r = report.joint(j.id)) printIssues(r->issues, "    ");
    }
    // The pairs meant to overlap.
    if (!doc.pressFits().empty()) std::printf("Press fits:\n");
    for (const auto& f : doc.pressFits()) {
        const auto* a = doc.findComponent(f.a);
        const auto* b = doc.findComponent(f.b);
        std::printf("  %s and %s\n", a ? a->name.c_str() : "?", b ? b->name.c_str() : "?");
    }
    // Each exploded view, and its steps.
    if (!doc.explodedViews().empty()) std::printf("Exploded views:\n");
    for (const auto& v : doc.explodedViews()) {
        std::printf("  %s: %zu %s\n", v.name.c_str(), v.steps.size(), v.steps.size() == 1 ? "step" : "steps");
        for (std::size_t i = 0; i < v.steps.size(); ++i) {
            const auto& step = v.steps[i];
            std::string names;
            for (const auto& id : step.components) {
                const auto* c = doc.findComponent(id);
                names += (names.empty() ? "" : ", ") + (c ? c->name : std::string("?"));
            }
            std::printf("    %zu. %s: %s along %s\n", i + 1, names.empty() ? "nothing" : names.c_str(),
                        lengthText(step.distance, doc.lengthUnit()).c_str(),
                        pointText(step.direction, doc.lengthUnit(), false).c_str());
        }
    }
    // Each part, built once, however many components place it.
    bool ok = true;
    if (!doc.parts().empty()) std::printf("Parts:\n");
    for (const auto* part : doc.parts()) {
        const auto* built = report.part(part->id());
        const auto uses = std::count_if(doc.components().begin(), doc.components().end(),
                                        [&](const model::Component& c) { return c.part == part->id(); });
        double grams = 0;
        std::string materials;
        if (built) {
            for (const auto& body : built->bodies()) {
                const auto& material = part->materialOf(body);
                grams += model::bodyMass(kernel, built->result(body)->shape, material).grams;
                if (materials.find(material.name) == std::string::npos)
                    materials += (materials.empty() ? "" : ", ") + material.name;
            }
        }
        const bool good = built && built->ok();
        ok = ok && good;
        std::printf("  %-12s %zu %-6s %-8s", part->name().c_str(), part->featureCount(),
                    part->featureCount() == 1 ? "step" : "steps", good ? "ok" : "problem");
        if (built && !built->bodies().empty()) {
            std::printf("  mass %.2f g (%s), %ld in the assembly", grams, materials.c_str(),
                        static_cast<long>(uses));
        } else {
            std::printf("  no bodies yet, %ld in the assembly", static_cast<long>(uses));
        }
        std::printf("\n");
        // A linked part: its file, from here.
        if (const auto* link = doc.partLink(part->id())) {
            const auto path = std::filesystem::path(std::u8string(link->path.begin(), link->path.end()));
            std::error_code ec;
            auto shown = path.lexically_relative(std::filesystem::current_path(ec));
            if (ec || shown.empty()) shown = path;
            const auto text = shown.generic_u8string();
            std::printf("    linked to %s", std::string(text.begin(), text.end()).c_str());
            if (!link->found)
                std::printf(", which can't be found: using the copy saved on %s",
                            io::linkDate(link->updated).c_str());
            std::printf("\n");
        }
        // What's wrong in a part, under it, by step.
        for (std::size_t i = 0; built && i < part->featureCount(); ++i) {
            const auto& f = part->featureAt(i);
            const auto* r = built->result(f.id());
            if (!r || r->issues.empty()) continue;
            std::printf("    %s:\n", f.name().c_str());
            printIssues(r->issues, "      ");
        }
    }
    if (count > 0) {
        // The whole assembly: its mass and weight, and where it balances.
        const auto mass = model::assemblyMass(doc, report, kernel);
        std::printf("Mass in all: %.2f g (weighs %.3f N)\n", mass.grams, mass.newtons);
        if (mass.grams > 0)
            std::printf("Balance point: %s\n", pointText(mass.center, doc.lengthUnit(), true).c_str());
    }
    printParameters(doc);
    return ok;
}

}  // namespace sb::cli
