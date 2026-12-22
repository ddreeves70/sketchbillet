#pragma once

/// @file
/// The Document: a design's features, its undo history and rebuilds.

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "sb/core/Diagnostic.h"
#include "sb/core/Id.h"
#include "sb/core/Units.h"
#include "sb/kernel/IKernel.h"
#include "sb/model/Assembly.h"
#include "sb/model/Command.h"
#include "sb/model/Drawing.h"
#include "sb/model/Feature.h"
#include "sb/model/Folder.h"
#include "sb/model/Material.h"
#include "sb/model/Parameters.h"
#include "sb/sketch/Solver.h"

namespace sb::model {

/// What kind of design a Document holds.
enum class DocKind {
    Part,      ///< A single part made of features.
    Assembly,  ///< Parts put together, placed by joints.
};

/// How one joint of an assembly worked out in a rebuild.
struct JointResult {
    /// True if it placed one of its components; false if both were placed
    /// already (it closes a loop: it's checked, but moves nothing), or it's off,
    /// or an origin couldn't be found.
    bool placed = false;
    bool loop = false;  ///< True if it closes a loop of joints.
    /// Where a's origin is, in the assembly (its point and z). Only when both
    /// origins were found.
    std::optional<kernel::Placement> aFrame;
    /// Where b's origin is, in the assembly. Only when both origins were found.
    std::optional<kernel::Placement> bFrame;
    /// What's wrong: an origin that can't be found, or a loop whose sides don't
    /// meet. Warnings: the rest of the assembly still builds.
    Diagnostics issues;
};

/// The outcome of rebuilding a document: one result per feature, in document order.
class RebuildReport final : public ResultLookup {
public:
    /// Finds one feature's result.
    /// @param id The feature to look up.
    /// @return The result, or nullptr if the feature was not part of the rebuild.
    const FeatureResult* result(const FeatureId& id) const;

    const kernel::ShapeHandle* shapeOf(const FeatureId& id) const override;
    const FeatureResult* resultOf(const FeatureId& id) const override { return result(id); }

    /// Lists the finished bodies: features that built successfully and are not
    /// used as an input by any later active step, and aren't kept for reference
    /// (see referenceBodies()).
    /// @return The body features, in document order.
    const std::vector<FeatureId>& bodies() const { return bodies_; }

    /// Lists the bodies kept only for reference (Feature::reference()): finished
    /// bodies that are drawn see-through, but have no mass and aren't exported.
    /// They aren't in bodies().
    /// @return The reference body features, in document order.
    const std::vector<FeatureId>& referenceBodies() const { return referenceBodies_; }

    /// Checks whether everything built.
    /// @return True if every active (not suppressed) feature built successfully,
    ///     and the rebuild wasn't stopped.
    bool ok() const;

    /// Says whether the rebuild was stopped partway (Document::regenerate()'s
    /// `stop`). A stopped report has only the steps built before it stopped: keep
    /// using the last whole one.
    /// @return True if it was stopped.
    bool stopped() const { return stopped_; }

    /// Gives how one of an assembly's parts built: each part is built once, however
    /// many components place it.
    /// @param id The part's design id.
    /// @return Its rebuild, or nullptr if it isn't one of the assembly's parts.
    const RebuildReport* part(const DocId& id) const;

    /// Gives where an assembly's component goes: placed by its joints, or its own
    /// placement (Component::placement) if no joint places it.
    /// @param id The component.
    /// @return Its placement, or nullptr if it isn't one of the assembly's components.
    const kernel::Placement* placementOf(const ComponentId& id) const;

    /// Says whether a joint places a component (so it moves with the joint, not by
    /// itself).
    /// @param id The component.
    /// @return True if a joint places it.
    bool placedByJoint(const ComponentId& id) const;

    /// Gives the joint that places a component: the one it turns or slides along
    /// when it's dragged.
    /// @param id The component.
    /// @return The joint, or nullptr if no joint places it.
    const JointId* placingJoint(const ComponentId& id) const;

    /// Gives how one of an assembly's joints worked out.
    /// @param id The joint.
    /// @return Its result, or nullptr if the assembly has no such joint.
    const JointResult* joint(const JointId& id) const;

    /// Lists the steps whose results were taken from the previous rebuild instead
    /// of being built again, because neither they nor anything they use changed.
    /// @return The reused steps, in document order (empty for a full rebuild).
    const std::vector<FeatureId>& reused() const { return reused_; }

private:
    friend class Document;
    std::vector<FeatureId> order_;
    std::map<FeatureId, FeatureResult> results_;
    std::vector<FeatureId> bodies_;
    std::vector<FeatureId> referenceBodies_;
    std::vector<FeatureId> reused_;
    bool stopped_ = false;
    // What each result was built from, so the next rebuild can tell what changed.
    std::map<FeatureId, std::uint64_t> revisions_;
    // How many of a result's issues, at the end, are worked out on every rebuild
    // (formula warnings, a body used twice).
    std::map<FeatureId, std::size_t> formulaIssues_;
    std::map<DocId, std::shared_ptr<const RebuildReport>> parts_;  // an assembly's parts, built
    std::map<ComponentId, kernel::Placement> placements_;          // where each component goes
    std::map<ComponentId, JointId> placedBy_;                      // the joint that placed each one
    std::map<JointId, JointResult> joints_;                        // how each joint worked out
    const kernel::IKernel* kernel_ = nullptr;
    const sketch::ISketchSolver* solver_ = nullptr;
    LengthUnit unit_ = LengthUnit::Millimeter;
};

/// One design file: an ordered list of features plus its undo history.
///
/// Rule: only Commands change a Document. Read access is public; changes go
/// through execute(), undo() and redo().
///
/// @code
/// Document doc;
/// doc.execute(std::make_unique<AddFeatureCommand>(
///     std::make_unique<BoxFeature>("Box1", kernel::Vec3{}, kernel::Vec3{10, 10, 10})));
/// doc.undo();
/// doc.redo();
/// RebuildReport report = doc.regenerate(kernel);
/// // After a change, only the changed steps and the steps after them that use them build again.
/// report = doc.regenerate(kernel, nullptr, &report);
/// @endcode
class Document {
public:
    /// Makes an empty document with a new id.
    /// @param kind Part or assembly.
    /// @param name The document's name, shown in the title bar.
    explicit Document(DocKind kind = DocKind::Part, std::string name = "Untitled");

    /// Makes an empty document with a given id, for loading a saved design.
    /// @param id The id it was saved with.
    /// @param kind Part or assembly.
    /// @param name The document's name, shown in the title bar.
    Document(DocId id, DocKind kind, std::string name);

    /// Destroys the document and its history.
    ~Document();

    Document(const Document&) = delete;
    Document& operator=(const Document&) = delete;

    /// Gives the document's id, which never changes.
    /// @return The id.
    const DocId& id() const { return id_; }

    /// Gives the kind of design.
    /// @return Part or assembly.
    DocKind kind() const { return kind_; }

    /// Gives the document's name.
    /// @return The name.
    const std::string& name() const { return name_; }

    /// Gives an assembly's components: its parts, placed. A part has none.
    /// Change them with the component commands (InsertPartCommand, ...).
    /// @return The components, in the order they were added.
    const std::vector<Component>& components() const { return components_; }

    /// Finds a component by id.
    /// @param id The component.
    /// @return It, or nullptr if the assembly has none with that id.
    const Component* findComponent(const ComponentId& id) const;

    /// Finds a component by name (exact).
    /// @param name For example "Wheel 1".
    /// @return It, or nullptr if the assembly has none by that name.
    const Component* findComponent(std::string_view name) const;

    /// Makes a name for a new component of a part that no component uses yet.
    /// @param part The part's name, like "Wheel".
    /// @return The first free one of "Wheel 1", "Wheel 2", ...
    std::string uniqueComponentName(const std::string& part) const;

    /// Gives an assembly's joints: each places one component against another, and
    /// says how it still moves. Change them with the joint commands (AddJointCommand,
    /// ...). The rebuild works out where each component goes
    /// (RebuildReport::placementOf()).
    /// @return The joints, in the order they were added: an earlier joint places a
    ///         component before a later one does.
    const std::vector<Joint>& joints() const { return joints_; }

    /// Finds a joint by id.
    /// @param id The joint.
    /// @return It, or nullptr if the assembly has none with that id.
    const Joint* findJoint(const JointId& id) const;

    /// Finds a joint by name (exact).
    /// @param name For example "Joint1".
    /// @return It, or nullptr if the assembly has none by that name.
    const Joint* findJoint(std::string_view name) const;

    /// Makes a name for a new joint.
    /// @return The first free one of "Joint1", "Joint2", ...
    std::string uniqueJointName() const;

    /// Gives an assembly's exploded views. Change them with
    /// AddExplodedViewCommand, SetExplodedViewCommand and DeleteExplodedViewCommand.
    /// @return The views, in the order they were added.
    const std::vector<ExplodedView>& explodedViews() const { return explodedViews_; }

    /// Finds an exploded view by its id.
    /// @param id The view.
    /// @return It, or nullptr if there's none.
    const ExplodedView* findExplodedView(const ExplodedViewId& id) const;

    /// Finds an exploded view by its name.
    /// @param name Its name, like "Exploded 1".
    /// @return It, or nullptr if there's none.
    const ExplodedView* findExplodedView(std::string_view name) const;

    /// Makes a name for a new exploded view.
    /// @return The first free one of "Exploded 1", "Exploded 2", ...
    std::string uniqueExplodedViewName() const;

    /// Gives the design's drawings: its sheets, with views of the model on them,
    /// saved in its own file. Change them with SetDrawingsCommand (the drawing.*
    /// commands).
    /// @return They; empty for a design without drawings.
    const Drawings& drawings() const { return drawings_; }

    /// Gives an assembly's press fits: pairs of components meant to overlap,
    /// which checkOverlaps() leaves out. Change them with AddPressFitCommand and
    /// DeletePressFitCommand.
    /// @return The press fits, in the order they were added.
    const std::vector<PressFit>& pressFits() const { return pressFits_; }

    /// Finds the press fit between two components, either way round.
    /// @param a One component.
    /// @param b The other.
    /// @return It, or nullptr if they aren't a press fit.
    const PressFit* findPressFit(const ComponentId& a, const ComponentId& b) const;

    /// Gives an assembly's inside parts: designs of their own, kept in the
    /// assembly. Each is built once, however many components place it. A part
    /// has none.
    /// @return The parts, in the order they were added.
    std::vector<const Document*> parts() const;

    /// Finds one of an assembly's parts by its design id.
    /// @param id The part's design id.
    /// @return It, or nullptr if it isn't one of the assembly's parts.
    const Document* findPart(const DocId& id) const;

    /// Finds one of an assembly's parts by name (exact).
    /// @param name For example "Wheel".
    /// @return It, or nullptr if no part has that name.
    const Document* findPart(std::string_view name) const;

    /// Gives where one of an assembly's parts is linked to, if it's a linked part.
    /// @param part The part's design id.
    /// @return Its link, or nullptr if it's an inside part (or not one of the assembly's parts).
    const PartLink* partLink(const DocId& part) const;

    /// Counts the features.
    /// @return The number of features, suppressed ones included.
    std::size_t featureCount() const { return features_.size(); }

    /// Gives a feature by position.
    /// @param index Position from 0 to featureCount() - 1.
    /// @return The feature. Throws std::out_of_range if @p index is too large
    ///         (a programming error, not a user error).
    const Feature& featureAt(std::size_t index) const { return *features_.at(index); }

    /// Finds a feature by id.
    /// @param id The feature to find.
    /// @return The feature, or nullptr if it is not in the document.
    const Feature* find(const FeatureId& id) const;

    /// Finds a feature's position.
    /// @param id The feature to find.
    /// @return Its position, or std::nullopt if it is not in the document.
    std::optional<std::size_t> indexOf(const FeatureId& id) const;

    /// Lists the features (suppressed ones too) that use a feature as an input.
    /// @param id The feature that may be used.
    /// @return The ids of the features that use it, in document order.
    std::vector<FeatureId> dependents(const FeatureId& id) const;

    /// Says how many steps come before the rollback marker: the steps that are
    /// built. The steps after it are kept but not built, and a new step goes in
    /// at the marker.
    /// @return A number from 0 (rolled back to before the first step) to
    ///     featureCount() (at the end: not rolled back).
    std::size_t markerIndex() const;

    /// Says whether the rollback marker is before the end.
    /// @return True if some steps are after the marker.
    bool rolledBack() const { return markerIndex() < features_.size(); }

    /// Says whether a step is after the rollback marker, so it isn't built.
    /// @param id The step.
    /// @return True if it's after the marker.
    bool afterMarker(const FeatureId& id) const;

    /// Gives the step the rollback marker is just after, as it's saved.
    /// @return Nothing when it's at the end; a nil id when it's before the first
    ///     step; otherwise the step.
    std::optional<FeatureId> marker() const;

    /// Gives the unit the design shows its lengths in (its Document settings).
    /// Only what the student sees and types changes: every length in the design
    /// is still in mm. Change it with SetUnitsCommand.
    /// @return Millimeters unless the student picked another unit.
    LengthUnit lengthUnit() const { return lengthUnit_; }

    /// Gives the materials this design added to SketchBillet's built-in ones.
    /// @return The design's own materials, in the order they were added.
    const std::vector<Material>& customMaterials() const { return materials_; }

    /// Finds a material by key or name (ignoring upper and lower case): the
    /// design's own materials first, then SketchBillet's built-in ones.
    /// @param keyOrName For example "pla", "Aluminum 6061", or a custom material's name.
    /// @return The material, or nullptr if there is none by that key or name.
    const Material* findMaterial(std::string_view keyOrName) const;

    /// Works out what a step's body is made of: the material picked for it; if
    /// none, the material of the body it was made from (the first body, A, of a
    /// union, cut or intersect, or the body a Move moves), and so on back; and if
    /// none was picked anywhere,
    /// defaultMaterial() (PLA). A key that names no material counts as none.
    /// @param id The step.
    /// @return The material. For a step not in the design, defaultMaterial().
    const Material& materialOf(const FeatureId& id) const;

    /// Finds the step whose picked material materialOf() uses.
    /// @param id The step.
    /// @return That step (@p id itself, or one it was made from), or a nil id if
    ///         the body has the default material.
    FeatureId materialSource(const FeatureId& id) const;

    /// Gives the color a step's body is drawn in. The nearest choice wins: the
    /// step's own color (Feature::color()) if it has one; otherwise the color of
    /// the material picked for it; otherwise the color of the body it was made
    /// from (the first body, A, of a union, cut or intersect, or the body a Move
    /// moves), found the same way; and if nothing was picked anywhere, the
    /// default material's color. So a red plate stays red after a hole is cut in
    /// it, and picking a material for a step gives it that material's color.
    /// @param id The step.
    /// @return The color. For a step not in the design, the default material's color.
    Color colorOf(const FeatureId& id) const;

    /// Gives the design's parameters: named values like `wall = 3 mm` that
    /// other values can use. Change them with SetParameterCommand,
    /// RenameParameterCommand and DeleteParameterCommand.
    /// @return The table.
    const ParameterTable& parameters() const { return parameters_; }

    /// Lists the design's folders, in the order they appear in the feature tree.
    /// Each folder lists only the steps still in the design; a folder whose steps
    /// are all gone (deleted, until undo brings them back) isn't listed.
    /// @return The folders.
    std::vector<Folder> folders() const;

    /// Finds a folder by id.
    /// @param id The folder.
    /// @return It, as folders() lists it, or nullptr if it isn't listed there.
    const Folder* findFolder(const FolderId& id) const;

    /// Finds a folder by name (exact).
    /// @param name For example "Holes".
    /// @return It, as folders() lists it, or nullptr if there's none by that name.
    const Folder* findFolder(std::string_view name) const;

    /// Finds the folder a step is in.
    /// @param id The step.
    /// @return The folder's id, or a nil id if the step isn't in one.
    FolderId folderOf(const FeatureId& id) const;

    /// Makes a name that no folder uses yet.
    /// @param base The start of the name, e.g. "Folder".
    /// @return The first free name of "Folder1", "Folder2", ...
    std::string uniqueFolderName(const std::string& base) const;

    /// Makes a name that no feature uses yet.
    /// @param base The start of the name, e.g. "Box".
    /// @return The first free name of "Box1", "Box2", ...
    std::string uniqueName(const std::string& base) const;

    /// Applies a command. On success it joins the undo history and clears redo.
    /// @param command The command to run. The document takes ownership.
    /// @return No diagnostics on success. On failure, the errors, and nothing changed.
    Diagnostics execute(std::unique_ptr<Command> command);

    /// Undoes the newest step.
    /// @return False if there is nothing to undo.
    bool undo();

    /// Redoes the newest undone step.
    /// @return False if there is nothing to redo.
    bool redo();

    /// Checks whether undo() would do something.
    /// @return True if there is a step to undo.
    bool canUndo() const { return !done_.empty(); }

    /// Checks whether redo() would do something.
    /// @return True if there is a step to redo.
    bool canRedo() const { return !undone_.empty(); }

    /// Gives the label for Edit > Undo.
    /// @return The newest step's label, e.g. "Add Box1", or empty if there is nothing to undo.
    std::string undoLabel() const;

    /// Gives the label for Edit > Redo.
    /// @return The next redo step's label, or empty if there is nothing to redo.
    std::string redoLabel() const;

    /// Sets how many steps undo keeps. The oldest steps are dropped beyond this.
    /// @param limit The number of steps (at least 1; the default is 200).
    void setUndoLimit(std::size_t limit);

    /// Forgets all undo and redo steps; the features stay as they are. Used after
    /// opening a file, so "undo" can't take apart a design that was just loaded.
    void clearHistory();

    /// Records that the document was just saved. Call after a successful save.
    void markSaved();

    /// Checks for unsaved changes.
    /// @return True if the document differs from the last markSaved() (undo back
    ///         to the saved state counts as unchanged).
    bool isModified() const;

    /// Rebuilds every feature in order.
    ///
    /// Suppressed features are skipped. A feature whose input has no shape is
    /// Blocked and never reaches the kernel. The document itself is not changed.
    ///
    /// Given the previous rebuild of this document, a step that hasn't changed
    /// since (see revision()), and whose inputs were all reused too, keeps its
    /// previous result instead of being built again (see RebuildReport::reused()).
    /// Its formula warnings are always worked out again. The result is the same
    /// as a full rebuild's: kernel operations are deterministic.
    /// @param kernel The geometry kernel to build with.
    /// @param solver The sketch solver for Sketch steps. Without one, Sketch steps fail.
    /// @param previous The last rebuild of this document, or nullptr to build everything.
    ///     A rebuild with another kernel, solver or length unit builds everything.
    /// @param stop When given, checked before each step (and each of an assembly's
    ///     parts): once it's true the rebuild stops there, and its report says so
    ///     (RebuildReport::stopped()). Another thread may set it, to stop a rebuild
    ///     running in the background (see plugin::DocumentList::setBackground()).
    /// @return One result per feature, plus the finished bodies; or, if it was
    ///     stopped, the steps built so far.
    RebuildReport regenerate(kernel::IKernel& kernel, sketch::ISketchSolver* solver = nullptr,
                             const RebuildReport* previous = nullptr,
                             const std::atomic<bool>* stop = nullptr) const;

    /// Says which version of a step this is. The number changes every time a
    /// command could have changed the step, and is never used again for another
    /// version of any step, in any document.
    /// @param id The step.
    /// @return Its revision, or 0 if it isn't in the document.
    std::uint64_t revision(const FeatureId& id) const;

    /// Gives the step a body has become: the last step that changed it, through
    /// every step after that. Box1, cut by Cut1, which Fillet1 then rounds, has
    /// become Fillet1. Steps that only look at a body (a sketch on its face, a
    /// linked copy), steps that are turned off, and steps after the rollback
    /// marker don't count; nor does using a sketch.
    /// @code
    /// const FeatureId keep = doc.latestBody(picked);  // what the student means by "Box1"
    /// @endcode
    /// @param id The step that made the body.
    /// @return The step it has become; @p id itself if no later step changed it.
    FeatureId latestBody(const FeatureId& id) const;

private:
    friend class DocumentEditor;

    struct Entry {
        std::unique_ptr<Command> command;
        std::uint64_t serial;                   // identifies the document state this entry produces
        std::optional<FeatureId> markerBefore;  // where the marker was before it: undo puts it back
    };

    std::uint64_t currentSerial() const { return done_.empty() ? 0 : done_.back().serial; }

    DocId id_;
    DocKind kind_;
    std::string name_;
    std::vector<std::unique_ptr<Feature>> features_;
    std::vector<Component> components_;               // an assembly's components
    std::vector<Joint> joints_;                       // and its joints
    std::vector<PressFit> pressFits_;                 // and the pairs meant to overlap
    std::vector<ExplodedView> explodedViews_;         // and its exploded views
    Drawings drawings_;                               // its drawing sheets
    std::vector<std::unique_ptr<Document>> parts_;    // an assembly's parts (inside and linked)
    std::map<DocId, PartLink> links_;                 // the linked ones' links; see partLink()
    std::map<FeatureId, std::uint64_t> revisions_;    // see revision(); set by DocumentEditor
    void touch(const FeatureId& id);                  // gives a step a new revision
    LengthUnit lengthUnit_ = LengthUnit::Millimeter;  // what lengths are shown in
    std::vector<Material> materials_;                 // the design's own materials
    ParameterTable parameters_;                       // named values like wall = 3 mm
    std::vector<Folder> folders_;  // as the commands left them; folders() hides deleted steps
    std::vector<Folder> shown_;    // folders(), kept so findFolder() can hand out pointers
    void updateFolders();          // recomputes shown_ after every change
    // The rollback marker: nothing at the end, a nil id before the first step, or
    // the step it's just after. Undo puts it back where it was before each command.
    std::optional<FeatureId> marker_;
    void tidyMarker();  // a marker after the last step is at the end
    // Works out where an assembly's components go, from its joints (Joints.cpp).
    void placeComponents(RebuildReport& report) const;

    std::vector<Entry> done_;
    std::vector<Entry> undone_;
    std::size_t undoLimit_ = 200;
    std::uint64_t nextSerial_ = 1;
    std::uint64_t savedSerial_ = 0;
};

/// Says in plain words where a face, edge or vertex came from, for lists and
/// messages: "top of Box1", "side from Line2 of Sketch1 (Extrude1)", "round of
/// Fillet1", an edge "between right side of Box1 and top of Box1".
/// @param doc The design the name comes from.
/// @param kind Face, edge or vertex.
/// @param name Its name (see ShapeNames).
/// @return The words; a step that's gone is called "a deleted step".
std::string describeElement(const Document& doc, kernel::TopoKind kind, std::string_view name);

}  // namespace sb::model
