#include "sb/model/Document.h"
#include "sb/model/ConstructionPlane.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <limits>
#include <set>
#include <utility>

#include "sb/model/Formulas.h"

namespace sb::model {

// ---------------------------------------------------------------------------
// DocumentEditor
// ---------------------------------------------------------------------------

namespace {

// Revisions count up across every document, so a number never stands for two
// versions of a step, even in two designs open at once.
std::atomic<std::uint64_t> lastRevision{0};

}  // namespace

// Anything that hands out a step to change gives it a new revision, so the next
// rebuild builds it again (see Document::regenerate).
Feature* DocumentEditor::find(const FeatureId& id) {
    for (auto& f : doc_.features_) {
        if (f->id() == id) {
            doc_.touch(id);
            return f.get();
        }
    }
    return nullptr;
}

void DocumentEditor::insert(std::size_t index, std::unique_ptr<Feature> feature) {
    index = std::min(index, doc_.features_.size());
    doc_.touch(feature->id());
    doc_.features_.insert(doc_.features_.begin() + static_cast<std::ptrdiff_t>(index), std::move(feature));
}

std::unique_ptr<Feature> DocumentEditor::remove(const FeatureId& id) {
    auto& fs = doc_.features_;
    auto it = std::find_if(fs.begin(), fs.end(), [&](const auto& f) { return f->id() == id; });
    if (it == fs.end()) return nullptr;
    // The marker was just after this step: it stays where it is, after the one before.
    if (doc_.marker_ && *doc_.marker_ == id) {
        doc_.marker_ = it == fs.begin() ? FeatureId{} : (*std::prev(it))->id();
    }
    auto out = std::move(*it);
    fs.erase(it);
    return out;
}

std::size_t DocumentEditor::insertAtMarker(std::unique_ptr<Feature> feature) {
    const std::size_t at = doc_.markerIndex();
    const bool rolledBack = doc_.rolledBack();
    const FeatureId id = feature->id();
    insert(at, std::move(feature));
    if (rolledBack) doc_.marker_ = id;
    return at;
}

void DocumentEditor::setMarker(std::size_t index) {
    const auto& fs = doc_.features_;
    if (index >= fs.size()) {
        doc_.marker_.reset();
    } else {
        doc_.marker_ = index == 0 ? FeatureId{} : fs[index - 1]->id();
    }
}

std::unique_ptr<Feature> DocumentEditor::replace(std::unique_ptr<Feature> f) {
    for (auto& slot : doc_.features_) {
        if (slot->id() == f->id()) {
            doc_.touch(f->id());
            std::swap(slot, f);
            return f;  // now holds the old feature
        }
    }
    return nullptr;
}

std::vector<Material>& DocumentEditor::materials() {
    return doc_.materials_;
}

ParameterTable& DocumentEditor::parameters() {
    return doc_.parameters_;
}

std::vector<Folder>& DocumentEditor::folders() {
    return doc_.folders_;
}

void DocumentEditor::setLengthUnit(LengthUnit unit) {
    doc_.lengthUnit_ = unit;
}

void DocumentEditor::setKind(DocKind kind) {
    doc_.kind_ = kind;
}

std::vector<Component>& DocumentEditor::components() {
    return doc_.components_;
}

std::vector<Joint>& DocumentEditor::joints() {
    return doc_.joints_;
}

std::vector<PressFit>& DocumentEditor::pressFits() {
    return doc_.pressFits_;
}

std::vector<ExplodedView>& DocumentEditor::explodedViews() {
    return doc_.explodedViews_;
}

Drawings& DocumentEditor::drawings() {
    return doc_.drawings_;
}

void DocumentEditor::addPart(std::unique_ptr<Document> part, std::size_t index) {
    if (!part) return;
    index = std::min(index, doc_.parts_.size());
    doc_.parts_.insert(doc_.parts_.begin() + static_cast<std::ptrdiff_t>(index), std::move(part));
}

std::unique_ptr<Document> DocumentEditor::replacePart(std::unique_ptr<Document> part) {
    if (!part) return nullptr;
    for (auto& p : doc_.parts_) {
        if (p->id() == part->id()) {
            std::swap(p, part);
            return part;
        }
    }
    return nullptr;
}

Diagnostics DocumentEditor::applyToPart(const DocId& part, Command& command,
                                        std::optional<FeatureId>& markerBefore) {
    Document* p = nullptr;
    for (auto& each : doc_.parts_)
        if (each->id() == part) p = each.get();
    if (!p) {
        return {{"part.not_found",
                 Severity::Error,
                 "That part isn't in " + doc_.name() + " any more. Pick a component and try again.",
                 {}}};
    }
    DocumentEditor editor(*p);
    markerBefore = p->marker_;
    auto issues = command.apply(editor);
    p->updateFolders();
    if (!issues.empty()) {
        p->marker_ = markerBefore;
        return issues;  // contract: the part is unchanged
    }
    p->tidyMarker();
    return {};
}

void DocumentEditor::revertOnPart(const DocId& part, Command& command,
                                  const std::optional<FeatureId>& markerBefore) {
    for (auto& each : doc_.parts_) {
        if (each->id() != part) continue;
        DocumentEditor editor(*each);
        command.revert(editor);
        each->marker_ = markerBefore;
        each->updateFolders();
        return;
    }
}

std::optional<PartLink> DocumentEditor::setPartLink(const DocId& part, std::optional<PartLink> link) {
    std::optional<PartLink> old;
    if (auto it = doc_.links_.find(part); it != doc_.links_.end()) {
        old = std::move(it->second);
        doc_.links_.erase(it);
    }
    if (link) doc_.links_.emplace(part, std::move(*link));
    return old;
}

std::pair<std::unique_ptr<Document>, std::size_t> DocumentEditor::removePart(const DocId& id) {
    for (std::size_t i = 0; i < doc_.parts_.size(); ++i) {
        if (doc_.parts_[i]->id() != id) continue;
        auto part = std::move(doc_.parts_[i]);
        doc_.parts_.erase(doc_.parts_.begin() + static_cast<std::ptrdiff_t>(i));
        return {std::move(part), i};
    }
    return {nullptr, 0};
}

// ---------------------------------------------------------------------------
// RebuildReport
// ---------------------------------------------------------------------------

const FeatureResult* RebuildReport::result(const FeatureId& id) const {
    auto it = results_.find(id);
    return it == results_.end() ? nullptr : &it->second;
}

const kernel::ShapeHandle* RebuildReport::shapeOf(const FeatureId& id) const {
    const auto* r = result(id);
    // A sketch comes out Ok with no shape: it isn't a body.
    return (r && r->status == FeatureStatus::Ok && r->shape.valid()) ? &r->shape : nullptr;
}

bool RebuildReport::ok() const {
    return !stopped_ && std::all_of(results_.begin(), results_.end(), [](const auto& kv) {
        return kv.second.status == FeatureStatus::Ok || kv.second.status == FeatureStatus::Suppressed ||
               kv.second.status == FeatureStatus::RolledBack;
    }) && std::all_of(parts_.begin(), parts_.end(), [](const auto& kv) { return kv.second->ok(); });
}

const RebuildReport* RebuildReport::part(const DocId& id) const {
    const auto it = parts_.find(id);
    return it == parts_.end() ? nullptr : it->second.get();
}

const kernel::Placement* RebuildReport::placementOf(const ComponentId& id) const {
    const auto it = placements_.find(id);
    return it == placements_.end() ? nullptr : &it->second;
}

bool RebuildReport::placedByJoint(const ComponentId& id) const {
    return placedBy_.count(id) > 0;
}

const JointId* RebuildReport::placingJoint(const ComponentId& id) const {
    const auto it = placedBy_.find(id);
    return it == placedBy_.end() ? nullptr : &it->second;
}

const JointResult* RebuildReport::joint(const JointId& id) const {
    const auto it = joints_.find(id);
    return it == joints_.end() ? nullptr : &it->second;
}

// ---------------------------------------------------------------------------
// Document
// ---------------------------------------------------------------------------

void Document::touch(const FeatureId& id) {
    revisions_[id] = ++lastRevision;
}

std::uint64_t Document::revision(const FeatureId& id) const {
    if (!find(id)) return 0;
    auto it = revisions_.find(id);
    return it == revisions_.end() ? 0 : it->second;
}

Document::Document(DocKind kind, std::string name) : Document(DocId::generate(), kind, std::move(name)) {}

Document::Document(DocId id, DocKind kind, std::string name) : id_(id), kind_(kind), name_(std::move(name)) {}

Document::~Document() = default;

const Feature* Document::find(const FeatureId& id) const {
    for (const auto& f : features_) {
        if (f->id() == id) return f.get();
    }
    return nullptr;
}

std::optional<std::size_t> Document::indexOf(const FeatureId& id) const {
    for (std::size_t i = 0; i < features_.size(); ++i) {
        if (features_[i]->id() == id) return i;
    }
    return std::nullopt;
}

std::vector<FeatureId> Document::dependents(const FeatureId& id) const {
    std::vector<FeatureId> out;
    for (const auto& f : features_) {
        const auto deps = f->dependencies();
        if (std::find(deps.begin(), deps.end(), id) != deps.end()) out.push_back(f->id());
    }
    return out;
}

std::size_t Document::markerIndex() const {
    if (!marker_) return features_.size();
    if (marker_->isNil()) return 0;
    const auto at = indexOf(*marker_);
    return at ? *at + 1 : features_.size();
}

bool Document::afterMarker(const FeatureId& id) const {
    const auto at = indexOf(id);
    return at && *at >= markerIndex();
}

std::optional<FeatureId> Document::marker() const {
    return rolledBack() ? marker_ : std::nullopt;
}

void Document::tidyMarker() {
    if (marker_ && markerIndex() >= features_.size()) marker_.reset();
}

std::string Document::uniqueName(const std::string& base) const {
    for (int n = 1;; ++n) {
        std::string candidate = base + std::to_string(n);
        const bool taken = std::any_of(features_.begin(), features_.end(),
                                       [&](const auto& f) { return f->name() == candidate; });
        if (!taken) return candidate;
    }
}

// ---------------------------------------------------------------------------
// Folders
// ---------------------------------------------------------------------------

void Document::updateFolders() {
    // Each folder with only the steps still here, in design order; then the
    // folders in the order of their first step.
    std::vector<std::pair<std::size_t, Folder>> listed;
    for (const auto& folder : folders_) {
        std::vector<std::pair<std::size_t, FeatureId>> here;
        for (const auto& id : folder.steps) {
            if (auto at = indexOf(id)) here.emplace_back(*at, id);
        }
        if (here.empty()) continue;
        std::sort(here.begin(), here.end());
        Folder shown{folder.id, folder.name, {}};
        for (const auto& [at, id] : here) shown.steps.push_back(id);
        listed.emplace_back(here.front().first, std::move(shown));
    }
    std::stable_sort(listed.begin(), listed.end(),
                     [](const auto& a, const auto& b) { return a.first < b.first; });
    shown_.clear();
    for (auto& [at, folder] : listed) shown_.push_back(std::move(folder));
}

std::vector<Folder> Document::folders() const {
    return shown_;
}

const Folder* Document::findFolder(const FolderId& id) const {
    for (const auto& f : shown_) {
        if (f.id == id) return &f;
    }
    return nullptr;
}

const Folder* Document::findFolder(std::string_view name) const {
    for (const auto& f : shown_) {
        if (f.name == name) return &f;
    }
    return nullptr;
}

FolderId Document::folderOf(const FeatureId& id) const {
    for (const auto& f : shown_) {
        if (std::find(f.steps.begin(), f.steps.end(), id) != f.steps.end()) return f.id;
    }
    return {};
}

const Component* Document::findComponent(const ComponentId& id) const {
    for (const auto& c : components_) {
        if (c.id == id) return &c;
    }
    return nullptr;
}

const Component* Document::findComponent(std::string_view name) const {
    for (const auto& c : components_) {
        if (c.name == name) return &c;
    }
    return nullptr;
}

std::string Document::uniqueComponentName(const std::string& part) const {
    for (int n = 1;; ++n) {
        std::string candidate = part + " " + std::to_string(n);
        if (!findComponent(std::string_view(candidate))) return candidate;
    }
}

const ExplodedView* Document::findExplodedView(const ExplodedViewId& id) const {
    for (const auto& v : explodedViews_)
        if (v.id == id) return &v;
    return nullptr;
}

const ExplodedView* Document::findExplodedView(std::string_view name) const {
    for (const auto& v : explodedViews_)
        if (v.name == name) return &v;
    return nullptr;
}

std::string Document::uniqueExplodedViewName() const {
    for (int n = 1;; ++n) {
        std::string candidate = "Exploded " + std::to_string(n);
        if (!findExplodedView(std::string_view(candidate))) return candidate;
    }
}

const PressFit* Document::findPressFit(const ComponentId& a, const ComponentId& b) const {
    for (const auto& f : pressFits_) {
        if ((f.a == a && f.b == b) || (f.a == b && f.b == a)) return &f;
    }
    return nullptr;
}

const Joint* Document::findJoint(const JointId& id) const {
    for (const auto& j : joints_) {
        if (j.id == id) return &j;
    }
    return nullptr;
}

const Joint* Document::findJoint(std::string_view name) const {
    for (const auto& j : joints_) {
        if (j.name == name) return &j;
    }
    return nullptr;
}

std::string Document::uniqueJointName() const {
    for (int n = 1;; ++n) {
        std::string candidate = "Joint" + std::to_string(n);
        if (!findJoint(std::string_view(candidate))) return candidate;
    }
}

std::vector<const Document*> Document::parts() const {
    std::vector<const Document*> out;
    for (const auto& p : parts_) out.push_back(p.get());
    return out;
}

const Document* Document::findPart(const DocId& id) const {
    for (const auto& p : parts_) {
        if (p->id() == id) return p.get();
    }
    return nullptr;
}

const Document* Document::findPart(std::string_view name) const {
    for (const auto& p : parts_) {
        if (p->name() == name) return p.get();
    }
    return nullptr;
}

const PartLink* Document::partLink(const DocId& part) const {
    if (!findPart(part)) return nullptr;  // a link left behind by a deleted part (undo brings it back)
    auto it = links_.find(part);
    return it == links_.end() ? nullptr : &it->second;
}

std::string Document::uniqueFolderName(const std::string& base) const {
    for (int n = 1;; ++n) {
        std::string candidate = base + std::to_string(n);
        if (!findFolder(std::string_view(candidate))) return candidate;
    }
}

Diagnostics Document::execute(std::unique_ptr<Command> command) {
    if (!command) return {{"command.missing", Severity::Error, "There was nothing to do.", {}}};

    DocumentEditor editor(*this);
    const auto markerBefore = marker_;
    auto issues = command->apply(editor);
    updateFolders();
    if (!issues.empty()) {
        marker_ = markerBefore;
        return issues;  // contract: the document is unchanged
    }
    tidyMarker();

    undone_.clear();
    const std::uint64_t serial = nextSerial_++;
    if (!done_.empty() && done_.back().command->mergeWith(*command)) {
        done_.back().serial = serial;  // merged: same undo step, new state
    } else {
        done_.push_back({std::move(command), serial, markerBefore});
        if (done_.size() > undoLimit_) done_.erase(done_.begin());
    }
    return {};
}

bool Document::undo() {
    if (done_.empty()) return false;
    DocumentEditor editor(*this);
    done_.back().command->revert(editor);
    marker_ = done_.back().markerBefore;
    updateFolders();
    undone_.push_back(std::move(done_.back()));
    done_.pop_back();
    return true;
}

bool Document::redo() {
    if (undone_.empty()) return false;
    DocumentEditor editor(*this);
    auto issues = undone_.back().command->apply(editor);
    updateFolders();
    tidyMarker();
    if (!issues.empty()) return false;  // should not happen: it applied cleanly before
    done_.push_back(std::move(undone_.back()));
    undone_.pop_back();
    return true;
}

std::string Document::undoLabel() const {
    return done_.empty() ? "" : done_.back().command->label();
}

std::string Document::redoLabel() const {
    return undone_.empty() ? "" : undone_.back().command->label();
}

void Document::clearHistory() {
    // The current state becomes the base state: serial 0. A document that was
    // saved in this state stays unmodified.
    const bool wasSaved = !isModified();
    done_.clear();
    undone_.clear();
    savedSerial_ = wasSaved ? 0 : std::numeric_limits<std::uint64_t>::max();
}

void Document::setUndoLimit(std::size_t limit) {
    undoLimit_ = std::max<std::size_t>(limit, 1);
    while (done_.size() > undoLimit_) done_.erase(done_.begin());
}

void Document::markSaved() {
    savedSerial_ = currentSerial();
}

bool Document::isModified() const {
    return currentSerial() != savedSerial_;
}

namespace {

// Where a sketch's plane is in this rebuild: its base plane, or its face as the
// body is now. A face that can't be found, or isn't flat, stops the sketch.
struct SketchWhere {
    std::optional<PlaneAxes> axes;  // empty if it can't be worked out
    Diagnostic why;                 // then, why
};

SketchWhere sketchAxes(const SketchFeature& step, const RebuildReport& report) {
    if (!step.onPlane().isNil()) {
        const auto* p = report.result(step.onPlane());
        if (p && p->status == FeatureStatus::Ok && p->plane) return {p->plane, {}};
        return {std::nullopt,
                Diagnostic{"sketch.plane_missing",
                           Severity::Error,
                           step.name() + " is on a plane that isn't there. Fix the plane, or put the sketch "
                                         "somewhere else.",
                           {}}};
    }
    if (!step.face()) return {planeAxes(step.plane()), {}};
    const auto& on = *step.face();
    const auto* body = report.result(on.body);
    const auto pickAgain = " Pick a flat face for it again: pick the sketch, then Sketch > Move to a face.";
    if (!body || !body->names) {
        return {std::nullopt,
                Diagnostic{"sketch.face_missing",
                           Severity::Error,
                           step.name() + " is on a face of a body that isn't there." + pickAgain,
                           {}}};
    }
    const auto found = resolve(on.face, *body->names);
    if (!found.found()) {
        return {std::nullopt,
                Diagnostic{"sketch.face_missing",
                           Severity::Error,
                           step.name() +
                               (found.status == ResolveStatus::Ambiguous
                                    ? " can't tell which face it's on: an earlier change split it into faces "
                                      "that look alike."
                                    : " can't find the face it's on: an earlier change took it away.") +
                               pickAgain,
                           {}}};
    }
    const auto& info = body->names->elements.faces.at(static_cast<std::size_t>(found.index));
    const auto axes = faceAxes(info);
    if (!axes) {
        return {std::nullopt,
                Diagnostic{"sketch.face_curved",
                           Severity::Error,
                           step.name() + " is on a curved face, and a sketch needs a flat one." + pickAgain,
                           {}}};
    }
    return {axes, {}};
}

}  // namespace

FeatureId Document::latestBody(const FeatureId& id) const {
    FeatureId current = id;
    const auto from = indexOf(id);
    if (!from) return current;
    for (std::size_t i = *from + 1; i < markerIndex(); ++i) {
        const auto& f = *features_[i];
        if (f.suppressed()) continue;
        const auto sketches = f.sketchInputs();
        const auto lookedAt = f.referenceInputs();
        for (const auto& dep : f.dependencies()) {
            if (dep != current) continue;
            if (std::find(sketches.begin(), sketches.end(), dep) != sketches.end() ||
                std::find(lookedAt.begin(), lookedAt.end(), dep) != lookedAt.end())
                continue;
            current = f.id();
            break;
        }
    }
    return current;
}

RebuildReport Document::regenerate(kernel::IKernel& kernel, sketch::ISketchSolver* solver,
                                   const RebuildReport* previous, const std::atomic<bool>* stop) const {
    RebuildReport report;
    // Asked to stop (from another thread): the report says so, and has what's built.
    const auto stopping = [&] {
        if (!stop || !stop->load(std::memory_order_relaxed)) return false;
        report.stopped_ = true;
        return true;
    };
    report.kernel_ = &kernel;
    report.solver_ = solver;
    report.unit_ = lengthUnit_;
    // An assembly builds each of its parts once, keeping a part's last build
    // where nothing in it changed.
    for (const auto& part : parts_) {
        if (stopping()) return report;
        const RebuildReport* last = previous ? previous->part(part->id()) : nullptr;
        auto built = std::make_shared<const RebuildReport>(part->regenerate(kernel, solver, last, stop));
        if (built->stopped()) {
            report.stopped_ = true;
            return report;
        }
        report.parts_[part->id()] = std::move(built);
    }
    // Then where each component goes, along its joints.
    if (kind_ == DocKind::Assembly) placeComponents(report);
    std::set<FeatureId> usedAsInput;
    std::map<FeatureId, FeatureId> changedBy;  // a body, and the first step that took it as its input
    const ParameterValues values = parameters_.evaluate();  // before any step, as the design says
    const std::size_t builtCount = markerIndex();

    // The previous rebuild is only any use if it was made the same way.
    if (previous &&
        (previous->kernel_ != &kernel || previous->solver_ != solver || previous->unit_ != lengthUnit_))
        previous = nullptr;
    std::set<FeatureId> reused;
    // A step keeps its last result if it hasn't changed since, every step it uses
    // kept theirs, and it got as far as the kernel or the solver last time.
    auto lastResult = [&](const Feature& f) -> const FeatureResult* {
        if (!previous) return nullptr;
        auto rev = previous->revisions_.find(f.id());
        if (rev == previous->revisions_.end() || rev->second != revision(f.id())) return nullptr;
        const auto* last = previous->result(f.id());
        if (!last || (last->status != FeatureStatus::Ok && last->status != FeatureStatus::Failed))
            return nullptr;
        for (const auto& dep : f.dependencies())
            if (!reused.count(dep)) return nullptr;
        return last;
    };
    // A sketch's dimensions whose formulas can't be worked out keep the number
    // they last had, and say why.
    auto dimensionIssues = [&](const SketchFeature& step) {
        Diagnostics out;
        for (const auto& c : step.sketch().constraints) {
            if (c.expression.empty() || !sketch::isDimension(c.kind)) continue;
            const std::string what = c.name + " in " + step.name();
            auto worked = evalDimension(c.kind, c.expression, values, what);
            if (worked.ok()) continue;
            out.push_back(
                {"dimension.formula",
                 Severity::Warning,
                 worked.issues.front().message + " It keeps its last value, " +
                     (c.kind == sketch::ConstraintKind::Angle ? quantityText({c.value, kAngle}, lengthUnit_)
                                                              : lengthText(c.value, lengthUnit_)) +
                     ".",
                 {}});
        }
        return out;
    };

    for (std::size_t i = 0; i < features_.size(); ++i) {
        if (stopping()) return report;
        const auto& f = features_[i];
        FeatureResult r;
        const auto started = std::chrono::steady_clock::now();
        bool wasReused = false;
        if (i >= builtCount) {
            r.status = FeatureStatus::RolledBack;
        } else if (f->suppressed()) {
            r.status = FeatureStatus::Suppressed;
        } else {
            // A feature is blocked if any input has no shape (failed, blocked,
            // suppressed or missing). Name the first such input for the message.
            std::optional<std::string> blocker;  // the message, once one input is found
            Diagnostics formulaIssues;           // warnings worked out on every rebuild: formulas that
                                                 // don't work, a body used twice
            const auto sketchInputs = f->sketchInputs();
            const auto lookedAt = f->referenceInputs();
            for (const auto& dep : f->dependencies()) {
                // A body only looked at (sketched on) stays a body of the design.
                if (std::find(lookedAt.begin(), lookedAt.end(), dep) == lookedAt.end())
                    usedAsInput.insert(dep);
                if (blocker) continue;
                const Feature* d = find(dep);
                if (std::find(sketchInputs.begin(), sketchInputs.end(), dep) != sketchInputs.end()) {
                    // A sketch input is ready when it solved.
                    const auto* input = report.result(dep);
                    if (input && input->status == FeatureStatus::Ok && input->sketch && input->sketch->ok())
                        continue;
                    if (!d) {
                        blocker =
                            "This step uses a sketch that no longer exists. Change or delete this step.";
                    } else if (d->type() != FeatureType::Sketch) {
                        blocker =
                            "This step uses " + d->name() + ", which isn't a sketch. Pick a sketch instead.";
                    } else if (d->suppressed()) {
                        blocker = "This step uses " + d->name() + ", which is turned off. Turn " + d->name() +
                                  " back on, or change this step.";
                    } else {
                        blocker =
                            "This step uses " + d->name() + ", which didn't solve. Fix the sketch first.";
                    }
                    continue;
                }
                if (report.shapeOf(dep)) continue;
                if (d && d->type() == FeatureType::Plane) {
                    // A plane is ready when it was worked out.
                    const auto* input = report.result(dep);
                    if (input && input->status == FeatureStatus::Ok && input->plane) continue;
                    blocker = "This step uses " + d->name() + ", which " +
                              (d->suppressed() ? "is turned off. Turn it back on, or change this step."
                                               : "has a problem. Fix that plane first.");
                    continue;
                }
                if (!d) {
                    blocker = "This step uses a step that no longer exists. Change or delete this step.";
                } else if (d->type() == FeatureType::Sketch) {
                    blocker = "This step uses " + d->name() +
                              ", which is a sketch, not a body. Pick a body instead.";
                } else if (d->suppressed()) {
                    blocker = "This step uses " + d->name() + ", which is turned off. Turn " + d->name() +
                              " back on, or change this step.";
                } else {
                    blocker = "This step uses " + d->name() + ", which has a problem. Fix that step first.";
                }
            }
            // A number whose formula can't be worked out keeps the value it last
            // had, and says why (a sketch's dimensions are checked below).
            for (const auto& n : f->numbers()) {
                const std::string text = f->formula(n.key);
                if (text.empty()) continue;
                const auto worked = evalNumber(n.dim, n.positive, text, values, n.key + " in " + f->name());
                if (worked.ok()) continue;
                const double last = f->number(n.key).value_or(0);
                formulaIssues.push_back({"dimension.formula",
                                         Severity::Warning,
                                         worked.issues.front().message + " It keeps its last value, " +
                                             (n.dim == kAngle ? quantityText({last, kAngle}, lengthUnit_)
                                                              : lengthText(last, lengthUnit_)) +
                                             ".",
                                         {}});
            }
            // A body an earlier step already changed: this step starts again from it as
            // it was, and makes a second body where the first one is. Almost always a
            // slip (Box1 picked instead of Cut1), so it gets a warning saying what to
            // use instead. Sketches can be used again and again, and bodies only looked
            // at (sketched on, or copied by a linked copy) aren't changed.
            for (const auto& dep : f->dependencies()) {
                if (std::find(sketchInputs.begin(), sketchInputs.end(), dep) != sketchInputs.end() ||
                    std::find(lookedAt.begin(), lookedAt.end(), dep) != lookedAt.end())
                    continue;
                const auto [first, isNew] = changedBy.try_emplace(dep, f->id());
                if (isNew) continue;
                const Feature* body = find(dep);
                const Feature* earlier = find(first->second);
                if (!body || !earlier) continue;
                const std::string b = body->name(), e = earlier->name(), self = f->name();
                formulaIssues.push_back({"feature.used_twice",
                                         Severity::Warning,
                                         self + " uses " + b + ", but " + e + " already changed " + b +
                                             ". So " + self + " starts again from " + b +
                                             " as it was before " + e +
                                             ", and makes a second body in the same place. To build on " + e +
                                             ", use " + e + " instead of " + b + ".",
                                         {}});
            }
            std::optional<std::size_t> ownIssues;  // issues before the formula warnings, if not all of them
            if (blocker) {
                r.status = FeatureStatus::Blocked;
                r.issues.push_back({"feature.blocked", Severity::Error, *blocker, {}});
                ownIssues = r.issues.size();
            } else if (const auto* last = lastResult(*f)) {
                // Unchanged: the last result, without its formula warnings, which
                // are worked out again below (a parameter may have changed).
                r = *last;
                r.issues.resize(r.issues.size() - previous->formulaIssues_.at(f->id()));
                ownIssues = r.issues.size();
                if (f->type() == FeatureType::Sketch) {
                    const auto dims = dimensionIssues(static_cast<const SketchFeature&>(*f));
                    r.issues.insert(r.issues.end(), dims.begin(), dims.end());
                }
                reused.insert(f->id());
                report.reused_.push_back(f->id());
                wasReused = true;
            } else if (f->type() == FeatureType::Plane) {
                // Planes are worked out, not built: a plane, no shape, and not a body.
                Diagnostic why;
                if (auto at = static_cast<const PlaneFeature&>(*f).where(report, why)) {
                    r.status = FeatureStatus::Ok;
                    r.plane = *at;
                } else {
                    r.status = FeatureStatus::Failed;
                    r.issues.push_back(why);
                }
            } else if (f->type() == FeatureType::Sketch) {
                // Sketches are solved, not built: no shape, and not a body.
                if (!solver) {
                    r.status = FeatureStatus::Failed;
                    r.issues.push_back({"sketch.no_solver",
                                        Severity::Error,
                                        "This copy of SketchBillet can't solve sketches.",
                                        {}});
                } else if (auto where = sketchAxes(static_cast<const SketchFeature&>(*f), report);
                           !where.axes) {
                    r.status = FeatureStatus::Failed;
                    r.issues.push_back(where.why);
                } else {
                    auto solved = std::make_shared<sketch::SolveResult>(
                        solver->solve(static_cast<const SketchFeature&>(*f).sketch()));
                    r.status = solved->ok() ? FeatureStatus::Ok : FeatureStatus::Failed;
                    r.issues = solved->issues;
                    ownIssues = r.issues.size();
                    const auto dims = dimensionIssues(static_cast<const SketchFeature&>(*f));
                    r.issues.insert(r.issues.end(), dims.begin(), dims.end());
                    r.sketch = std::move(solved);
                    r.plane = *where.axes;
                }
            } else {
                auto built = f->build(kernel, report);
                r.status = built.op.ok() ? FeatureStatus::Ok : FeatureStatus::Failed;
                r.shape = built.op.shape;
                r.issues = std::move(built.op.issues);
                if (r.status == FeatureStatus::Ok) {
                    r.names = std::move(built.names);
                    r.tools = std::move(built.tools);
                }
            }
            const std::size_t own = ownIssues.value_or(r.issues.size());
            r.issues.insert(r.issues.end(), formulaIssues.begin(), formulaIssues.end());
            report.formulaIssues_[f->id()] = r.issues.size() - own;
        }
        r.seconds =
            wasReused ? 0 : std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        report.revisions_[f->id()] = revision(f->id());
        report.order_.push_back(f->id());
        report.results_.emplace(f->id(), std::move(r));
    }

    for (const auto& id : report.order_) {
        if (!report.shapeOf(id) || usedAsInput.count(id)) continue;
        // A body kept for reference is drawn, but isn't one of the design's bodies.
        const Feature* f = find(id);
        (f && f->reference() ? report.referenceBodies_ : report.bodies_).push_back(id);
    }
    return report;
}

// ---------------------------------------------------------------------------
// Materials
// ---------------------------------------------------------------------------

const Material* Document::findMaterial(std::string_view keyOrName) const {
    auto same = [](std::string_view a, std::string_view b) {
        return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
                   return std::tolower(static_cast<unsigned char>(x)) ==
                          std::tolower(static_cast<unsigned char>(y));
               });
    };
    for (const auto& m : materials_) {
        if (m.key == keyOrName || same(m.name, keyOrName)) return &m;
    }
    return findBuiltinMaterial(keyOrName);
}

FeatureId Document::materialSource(const FeatureId& id) const {
    // Follow first inputs back. Inputs always come earlier, so this ends; the
    // step limit is a guard against a damaged design.
    const Feature* f = find(id);
    for (std::size_t steps = 0; f && steps <= features_.size(); ++steps) {
        if (!f->material().empty() && findMaterial(f->material())) return f->id();
        // A body made from others (a Boolean's A, a Move's body) is made of what its first input is.
        const auto inputs = f->dependencies();
        if (inputs.empty()) break;
        f = find(inputs.front());
    }
    return {};
}

Color Document::colorOf(const FeatureId& id) const {
    // Follow first inputs back, as materialSource() does; the step limit is a
    // guard against a damaged design.
    const Feature* f = find(id);
    for (std::size_t steps = 0; f && steps <= features_.size(); ++steps) {
        if (f->color()) return *f->color();
        if (!f->material().empty()) {
            if (const Material* m = findMaterial(f->material())) return m->color;
        }
        const auto inputs = f->dependencies();
        if (inputs.empty()) break;
        f = find(inputs.front());
    }
    return defaultMaterial().color;
}

const Material& Document::materialOf(const FeatureId& id) const {
    const FeatureId source = materialSource(id);
    if (source.isNil()) return defaultMaterial();
    return *findMaterial(find(source)->material());
}

}  // namespace sb::model
