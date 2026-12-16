#pragma once

/// @file
/// Features: the steps in a design's history.

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "sb/core/Diagnostic.h"
#include "sb/core/Id.h"
#include "sb/kernel/IKernel.h"
#include "sb/model/Expression.h"
#include "sb/model/Material.h"
#include "sb/model/Naming.h"
#include "sb/sketch/Sketch.h"
#include "sb/sketch/Solver.h"

/// Documents, features, commands and undo.
namespace sb::model {

/// The kind of a Feature. Saved in files, so values are never reordered.
enum class FeatureType {
    Box,       ///< A BoxFeature.
    Cylinder,  ///< A CylinderFeature.
    Boolean,   ///< A BooleanFeature.
    Move,      ///< A MoveFeature.
    Sketch,    ///< A SketchFeature.
    Extrude,   ///< An ExtrudeFeature.
    Fillet,    ///< A FilletFeature.
    Chamfer,   ///< A ChamferFeature.
    Revolve,   ///< A RevolveFeature.
    Hole,      ///< A HoleFeature (sb/model/Holes.h).
    Pattern,   ///< A PatternFeature (sb/model/Pattern.h).
    Mirror,    ///< A MirrorFeature (sb/model/Mirror.h).
    Plane,     ///< A PlaneFeature (sb/model/ConstructionPlane.h): a construction plane.
    Shell,     ///< A ShellFeature (sb/model/Shell.h).
    Import,    ///< An ImportFeature (sb/model/Import.h): a part from another program.
    Sweep,     ///< A SweepFeature (sb/model/Sweep.h): shapes carried along a path.
    Loft,      ///< A LoftFeature (sb/model/Loft.h): a solid blending through two or more shapes.
    Rib,       ///< A RibFeature (sb/model/Rib.h): a thin wall from a sketch's line, onto a body.
    Draft,     ///< A DraftFeature (sb/model/Draft.h): faces of a body tilted, to pull out of a mold.
    Thread,    ///< A ThreadFeature (sb/model/Thread.h): a screw thread cut into a round face.
};

/// The flat plane a sketch is drawn on.
enum class SketchPlane {
    XY,  ///< The ground: sketch x is x, sketch y is y. Seen from above (Top).
    XZ,  ///< Standing up, facing the front: sketch x is x, sketch y is z. Seen from the Front.
    YZ,  ///< Standing up, facing the right: sketch x is y, sketch y is z. Seen from the Right.
};

/// Where a sketch plane sits in the design.
struct PlaneAxes {
    kernel::Vec3 origin{};  ///< Where the sketch's x and y are 0, in mm.
    kernel::Vec3 x{};       ///< The sketch's x direction in the design (a unit vector).
    kernel::Vec3 y{};       ///< The sketch's y direction in the design (a unit vector).

    /// Checks whether two planes sit in exactly the same place.
    /// @param other The other plane.
    /// @return True if origin and directions are equal.
    bool operator==(const PlaneAxes& other) const {
        auto same = [](const kernel::Vec3& a, const kernel::Vec3& b) {
            return a.x == b.x && a.y == b.y && a.z == b.z;
        };
        return same(origin, other.origin) && same(x, other.x) && same(y, other.y);
    }
};

/// How one feature came out of a rebuild.
enum class FeatureStatus {
    Ok,          ///< Built successfully.
    Failed,      ///< The kernel could not build it.
    Blocked,     ///< An earlier step it uses has a problem or is turned off.
    Suppressed,  ///< Turned off by the user.
    RolledBack,  ///< After the rollback marker (Document::markerIndex()): kept, but not built.
};

/// What a step that joins, cuts or drills added to its body or took from it,
/// so a Pattern can do the same again somewhere else.
struct StepTool {
    kernel::ShapeHandle shape;                ///< The solid, as it was before it was joined or cut.
    std::shared_ptr<const ShapeNames> names;  ///< Its faces' names: the names they have on the body.
    bool cut = true;                          ///< True if it was taken away; false if it was added.
};

/// The rebuild result of one feature.
struct FeatureResult {
    FeatureStatus status = FeatureStatus::Ok;  ///< How it came out.
    kernel::ShapeHandle shape;                 ///< The shape; empty unless status is Ok.
    Diagnostics issues;                        ///< Why it failed or is blocked.
    /// For a Sketch step: what the solver gave back (the solved geometry, the
    /// degrees of freedom, conflicting and repeated constraints). Null otherwise.
    std::shared_ptr<const sketch::SolveResult> sketch;
    /// For a Sketch step: where its plane sits in the design (so a later step,
    /// like Extrude, knows where its shapes are): a base plane, or a face of a
    /// body as it is in this rebuild. Empty otherwise.
    std::optional<PlaneAxes> plane;
    /// For a step that made a shape: a lasting name for each of its faces, edges
    /// and vertices (see ShapeNames). Null for sketches and for steps that failed.
    std::shared_ptr<const ShapeNames> names;
    /// For a step that joins, cuts or drills: each solid it added or took away
    /// (one per hole), so a Pattern can repeat it. Empty otherwise.
    std::vector<StepTool> tools;
    /// How long this rebuild spent on the step, in seconds: building, solving or
    /// checking it. 0 when it was reused from the last rebuild. It's measured, so
    /// it's different every time; nothing in a design depends on it.
    double seconds = 0;
};

/// What a step builds: its shape, and names for the shape's faces, edges and vertices.
struct Built {
    kernel::OpResult op;                      ///< The shape, or why it couldn't be built.
    std::shared_ptr<const ShapeNames> names;  ///< Its names; null if it failed.
    std::vector<StepTool> tools{};            ///< What it added or took away (see FeatureResult::tools).
};

/// One of a step's numbers that can be changed by name, and worked out from a
/// formula, like an Extrude's distance (see Feature::numbers()).
struct StepNumber {
    std::string key;        ///< Its name in commands and files, like "distance" or "size_x".
    Dimension dim;          ///< What it measures: kLength (mm) or kAngle (radians).
    bool positive = false;  ///< True if it must be more than 0, like a size.
};

/// Gives a feature access to the results of features before it during a rebuild.
class ResultLookup {
public:
    /// Allows deleting through this interface.
    virtual ~ResultLookup() = default;

    /// Finds the shape a feature produced.
    /// @param id The feature to look up.
    /// @return The shape, or nullptr if it has none (failed, blocked, suppressed or unknown).
    virtual const kernel::ShapeHandle* shapeOf(const FeatureId& id) const = 0;

    /// Finds everything a feature produced: for a Sketch step, its solved sketch
    /// and plane (see FeatureResult::sketch and FeatureResult::plane).
    /// @param id The feature to look up.
    /// @return Its result, or nullptr if it wasn't rebuilt before this one.
    virtual const FeatureResult* resultOf(const FeatureId& id) const = 0;
};

/// One step in a design's history.
///
/// Phase 0 has primitive solids and Booleans; sketches, extrude, fillet and the
/// rest arrive in Phases 1-2.
///
/// Features are owned by a Document. Outside code only ever gets const access;
/// changes go through Commands (see Command.h).
class Feature {
public:
    /// Destroys the feature.
    virtual ~Feature() = default;

    /// Gives the feature's id, which never changes, even through edits, undo and redo.
    /// @return The id.
    const FeatureId& id() const { return id_; }

    /// Gives the name shown in the feature tree, e.g. "Box1".
    /// @return The name. Unique within its document.
    const std::string& name() const { return name_; }

    /// Checks whether the user has turned this step off.
    /// @return True if the step is skipped during a rebuild.
    bool suppressed() const { return suppressed_; }

    /// Changes the name. Use on a copy made with clone(), or from a Command.
    /// @param name The new name.
    void setName(std::string name) { name_ = std::move(name); }

    /// Turns the step off or on. Use on a copy made with clone(), or from a Command.
    /// @param s True to skip this step during a rebuild.
    void setSuppressed(bool s) { suppressed_ = s; }

    /// Gives the material picked for this step's body.
    /// @return A material's key (see Material::key), or empty if none was picked:
    ///         then the body's material comes from the step it was made from, or
    ///         is the default (see Document::materialOf()).
    const std::string& material() const { return material_; }

    /// Picks the material for this step's body. Use from a Command (SetMaterialCommand).
    /// @param key A material's key, or empty to go back to the material it gets by default.
    void setMaterial(std::string key) { material_ = std::move(key); }

    /// Gives the color picked for this step's body, if one was.
    /// @return The color, or nothing: then the body is drawn in the color it gets
    ///         by default (see Document::colorOf()).
    const std::optional<Color>& color() const { return color_; }

    /// Picks the color this step's body is drawn in. Use from a Command (SetColorCommand).
    /// @param color The color, or nothing to go back to the color it gets by default.
    void setColor(std::optional<Color> color) { color_ = color; }

    /// Checks whether this step's body is kept only for reference: drawn
    /// see-through, to sketch on or design around (a phone a case fits), but not
    /// one of the design's bodies (RebuildReport::referenceBodies()), so it has no
    /// mass and isn't exported, printed or checked for overlaps. If a later step
    /// uses the body up (a Union, say), the result is a body like any other.
    /// @return True if it's for reference only.
    bool reference() const { return reference_; }

    /// Keeps this step's body for reference only, or makes it a body again. Use
    /// on a copy, or from a Command (ReferenceFeaturesCommand).
    /// @param r True for reference only.
    void setReference(bool r) { reference_ = r; }

    /// Gives the kind of feature.
    /// @return The feature type.
    virtual FeatureType type() const = 0;

    /// Lists the numbers of this step that can be changed by name (with
    /// `feature.set_value`) and worked out from formulas.
    /// @return Them, in the order Properties shows them; empty for a step with none.
    virtual std::vector<StepNumber> numbers() const { return {}; }

    /// Gives one of numbers() by its key.
    /// @param key Like "distance".
    /// @return The number (mm, or radians), or nothing if this step has no number by that key.
    virtual std::optional<double> number(std::string_view key) const {
        (void)key;
        return std::nullopt;
    }

    /// Changes one of numbers() by its key. Use on a copy made with clone(), or from a Command.
    /// @param key Like "distance".
    /// @param value The number (mm, or radians).
    /// @return False if this step has no number by that key.
    virtual bool setNumber(std::string_view key, double value) {
        (void)key;
        (void)value;
        return false;
    }

    /// Gives the formulas its numbers come from, by key, like {"distance": "wall * 2"}.
    /// A number with no formula was typed. Each number is always what its formula
    /// last worked out to.
    /// @return The formulas.
    const std::map<std::string, std::string, std::less<>>& formulas() const { return formulas_; }

    /// Gives the formula one number comes from.
    /// @param key Like "distance".
    /// @return The formula as typed, or empty if the number was typed.
    std::string formula(std::string_view key) const {
        const auto it = formulas_.find(key);
        return it == formulas_.end() ? std::string() : it->second;
    }

    /// Sets the formula a number comes from. Use on a copy made with clone(), or
    /// from a Command; set the number too.
    /// @param key Like "distance".
    /// @param text The formula as typed, or empty to say the number is typed.
    void setFormula(const std::string& key, std::string text) {
        if (text.empty()) {
            formulas_.erase(key);
        } else {
            formulas_[key] = std::move(text);
        }
    }

    /// Makes a deep copy that keeps the same id.
    ///
    /// Used to edit a feature through a command: clone it, change the copy,
    /// then replace the original with it (see EditFeatureCommand).
    /// @return The copy.
    virtual std::unique_ptr<Feature> clone() const = 0;

    /// Lists the features whose results this one uses. They must come earlier in the document.
    /// @return The input features; empty for features that use no others.
    virtual std::vector<FeatureId> dependencies() const { return {}; }

    /// Lists the inputs (from dependencies()) that are sketches, not bodies. A
    /// sketch input is ready when it solved; other inputs when they made a body.
    /// @return The sketch inputs; empty for features that use no sketches.
    virtual std::vector<FeatureId> sketchInputs() const { return {}; }

    /// Lists the inputs (from dependencies()) that are only looked at, not used
    /// up: a sketch on a face of a body leaves the body in the design, where a
    /// Boolean or a Fillet replaces its inputs with its result.
    /// @return Those inputs; empty for most features.
    virtual std::vector<FeatureId> referenceInputs() const { return {}; }

    /// Makes a copy with a new id, for duplicating and pasting. Everything else
    /// (name, numbers, inputs, material, turned off) is copied as it is.
    /// @param id The copy's id.
    /// @return The copy.
    std::unique_ptr<Feature> copyWithId(FeatureId id) const {
        auto copy = clone();
        copy->id_ = id;
        return copy;
    }

    /// Points this feature's inputs at other features: an input found in @p map
    /// is replaced by the id it maps to; others are left alone. The faces and edges
    /// it refers to are renamed too, to the copies' names. Used when a set of steps
    /// is copied, so the copies use each other, not the originals.
    /// @param map Old input id to new input id.
    void remapInputs(const std::map<FeatureId, FeatureId>& map) { remap(map, true); }

    /// Points this feature's inputs at other features, like remapInputs(), but
    /// keeps the names of the faces and edges it refers to. Used when a step is put
    /// in just before it on the same body (at the rollback marker): that step carries
    /// the names through, so the same names find the same faces.
    /// @param map Old input id to new input id.
    void replaceInputs(const std::map<FeatureId, FeatureId>& map) { remap(map, false); }

protected:
    /// Points this feature's inputs at other features: what remapInputs() and
    /// replaceInputs() do. A feature with inputs overrides it.
    /// @param map Old input id to new input id.
    /// @param renameRefs True to rename the faces and edges it refers to as well
    ///     (with remapRef()), false to keep their names.
    virtual void remap(const std::map<FeatureId, FeatureId>& map, bool renameRefs) {
        (void)map;
        (void)renameRefs;
    }

public:
    /// Builds this feature's shape and names its faces, edges and vertices. Must
    /// be deterministic and must not throw.
    /// @param kernel The geometry kernel to build with.
    /// @param earlier The results of the features before this one.
    /// @return The shape and its names, or diagnostics saying why it could not be built.
    virtual Built build(kernel::IKernel& kernel, const ResultLookup& earlier) const = 0;

    /// Builds this feature's shape, without names (see build()).
    /// @param kernel The geometry kernel to build with.
    /// @param earlier The results of the features before this one.
    /// @return The shape, or diagnostics saying why it could not be built.
    kernel::OpResult execute(kernel::IKernel& kernel, const ResultLookup& earlier) const {
        return build(kernel, earlier).op;
    }

protected:
    /// Makes a feature with a new id.
    /// @param name The name shown in the feature tree.
    explicit Feature(std::string name) : id_(FeatureId::generate()), name_(std::move(name)) {}

    /// Makes a feature with a given id, for loading a saved design.
    /// @param id The id it was saved with.
    /// @param name The name shown in the feature tree.
    Feature(FeatureId id, std::string name) : id_(id), name_(std::move(name)) {}

    /// Copies a feature, keeping its id (for clone()).
    /// @param other The feature to copy.
    Feature(const Feature& other) = default;

    /// Copies a feature, keeping its id.
    /// @param other The feature to copy.
    /// @return This feature.
    Feature& operator=(const Feature& other) = default;

private:
    FeatureId id_;
    std::string name_;
    bool suppressed_ = false;
    std::string material_;
    std::optional<Color> color_;
    bool reference_ = false;                                    // kept only for reference (see reference())
    std::map<std::string, std::string, std::less<>> formulas_;  // number key -> formula
};

/// A rectangular block from a corner point and a size along x, y and z (mm).
class BoxFeature final : public Feature {
public:
    /// Makes a box feature with a new id.
    /// @param name The name shown in the feature tree.
    /// @param corner The corner with the smallest x, y and z (mm).
    /// @param size Width, depth and height along x, y and z (mm).
    BoxFeature(std::string name, kernel::Vec3 corner, kernel::Vec3 size);

    /// Makes a box feature with a given id, for loading a saved design.
    /// @param id The id it was saved with.
    /// @param name The name shown in the feature tree.
    /// @param corner The corner with the smallest x, y and z (mm).
    /// @param size Width, depth and height along x, y and z (mm).
    BoxFeature(FeatureId id, std::string name, kernel::Vec3 corner, kernel::Vec3 size);

    /// Gives the corner with the smallest x, y and z.
    /// @return The corner (mm).
    const kernel::Vec3& corner() const { return corner_; }

    /// Gives the size along x, y and z.
    /// @return The size (mm).
    const kernel::Vec3& size() const { return size_; }

    /// Moves the box.
    /// @param c The new corner (mm).
    void setCorner(const kernel::Vec3& c) { corner_ = c; }

    /// Resizes the box.
    /// @param s The new size along x, y and z (mm).
    void setSize(const kernel::Vec3& s) { size_ = s; }

    FeatureType type() const override { return FeatureType::Box; }
    std::unique_ptr<Feature> clone() const override { return std::make_unique<BoxFeature>(*this); }
    /// corner_x, corner_y, corner_z (mm), and size_x, size_y, size_z (mm, more than 0).
    /// @return The numbers.
    std::vector<StepNumber> numbers() const override;
    std::optional<double> number(std::string_view key) const override;
    bool setNumber(std::string_view key, double value) override;
    Built build(kernel::IKernel& kernel, const ResultLookup& earlier) const override;

private:
    kernel::Vec3 corner_;
    kernel::Vec3 size_;
};

/// A cylinder from the center of its base, an axis direction, a radius and a height (mm).
class CylinderFeature final : public Feature {
public:
    /// Makes a cylinder feature with a new id.
    /// @param name The name shown in the feature tree.
    /// @param base Center of the bottom face (mm).
    /// @param axis Direction from the bottom face to the top face.
    /// @param radius Radius (mm).
    /// @param height Height along @p axis (mm).
    CylinderFeature(std::string name, kernel::Vec3 base, kernel::Vec3 axis, double radius, double height);

    /// Makes a cylinder feature with a given id, for loading a saved design.
    /// @param id The id it was saved with.
    /// @param name The name shown in the feature tree.
    /// @param base Center of the bottom face (mm).
    /// @param axis Direction from the bottom face to the top face.
    /// @param radius Radius (mm).
    /// @param height Height along @p axis (mm).
    CylinderFeature(FeatureId id, std::string name, kernel::Vec3 base, kernel::Vec3 axis, double radius,
                    double height);

    /// Gives the center of the bottom face.
    /// @return The base center (mm).
    const kernel::Vec3& base() const { return base_; }

    /// Gives the direction from the bottom face to the top face.
    /// @return The axis direction.
    const kernel::Vec3& axis() const { return axis_; }

    /// Gives the radius.
    /// @return The radius (mm).
    double radius() const { return radius_; }

    /// Gives the height.
    /// @return The height (mm).
    double height() const { return height_; }

    /// Moves the cylinder.
    /// @param b The new base center (mm).
    void setBase(const kernel::Vec3& b) { base_ = b; }

    /// Points the cylinder another way.
    /// @param a The new axis direction.
    void setAxis(const kernel::Vec3& a) { axis_ = a; }

    /// Changes the radius.
    /// @param r The new radius (mm).
    void setRadius(double r) { radius_ = r; }

    /// Changes the height.
    /// @param h The new height (mm).
    void setHeight(double h) { height_ = h; }

    FeatureType type() const override { return FeatureType::Cylinder; }
    std::unique_ptr<Feature> clone() const override { return std::make_unique<CylinderFeature>(*this); }
    /// base_x, base_y, base_z (mm), radius and height (mm, more than 0).
    /// @return The numbers.
    std::vector<StepNumber> numbers() const override;
    std::optional<double> number(std::string_view key) const override;
    bool setNumber(std::string_view key, double value) override;
    Built build(kernel::IKernel& kernel, const ResultLookup& earlier) const override;

private:
    kernel::Vec3 base_;
    kernel::Vec3 axis_;
    double radius_;
    double height_;
};

/// Combines the results of two earlier features: union, cut (a minus b) or intersect.
class BooleanFeature final : public Feature {
public:
    /// Makes a Boolean feature with a new id.
    /// @param name The name shown in the feature tree.
    /// @param op Union, cut or intersect.
    /// @param a The first input; for a cut, the one that keeps its material.
    /// @param b The second input; for a cut, the tool that is removed.
    BooleanFeature(std::string name, kernel::BoolOp op, FeatureId a, FeatureId b);

    /// Makes a Boolean feature with a given id, for loading a saved design.
    /// @param id The id it was saved with.
    /// @param name The name shown in the feature tree.
    /// @param op Union, cut or intersect.
    /// @param a The first input; for a cut, the one that keeps its material.
    /// @param b The second input; for a cut, the tool that is removed.
    BooleanFeature(FeatureId id, std::string name, kernel::BoolOp op, FeatureId a, FeatureId b);

    /// Gives the operation.
    /// @return Union, cut or intersect.
    kernel::BoolOp op() const { return op_; }

    /// Gives the first input.
    /// @return The id of the first input feature.
    const FeatureId& a() const { return a_; }

    /// Gives the second input.
    /// @return The id of the second input feature.
    const FeatureId& b() const { return b_; }

    /// Changes the operation.
    /// @param op Union, cut or intersect.
    void setOp(kernel::BoolOp op) { op_ = op; }

    FeatureType type() const override { return FeatureType::Boolean; }
    std::unique_ptr<Feature> clone() const override { return std::make_unique<BooleanFeature>(*this); }
    std::vector<FeatureId> dependencies() const override { return {a_, b_}; }
    void remap(const std::map<FeatureId, FeatureId>& map, bool /*renameRefs*/) override {
        if (auto it = map.find(a_); it != map.end()) a_ = it->second;
        if (auto it = map.find(b_); it != map.end()) b_ = it->second;
    }
    Built build(kernel::IKernel& kernel, const ResultLookup& earlier) const override;

private:
    kernel::BoolOp op_;
    FeatureId a_;
    FeatureId b_;
};

/// Moves and turns the body made by an earlier step. The body keeps its size and
/// shape; the earlier step's body is used up, like the bodies a Boolean combines.
/// A linked copy (setCopy()) keeps the earlier body instead, and adds the moved
/// one: change the original, and the copy follows.
///
/// The turn comes first (about the line through `center` along `axis`), then the
/// slide by `offset`.
class MoveFeature final : public Feature {
public:
    /// Makes a Move step with a new id.
    /// @param name The name shown in the feature tree.
    /// @param body The step whose body is moved.
    /// @param motion How far to turn (radians) and slide (mm).
    MoveFeature(std::string name, FeatureId body, kernel::Motion motion);

    /// Makes a Move step with a given id, for loading a saved design.
    /// @param id The id it was saved with.
    /// @param name The name shown in the feature tree.
    /// @param body The step whose body is moved.
    /// @param motion How far to turn (radians) and slide (mm).
    MoveFeature(FeatureId id, std::string name, FeatureId body, kernel::Motion motion);

    /// Gives the step whose body is moved.
    /// @return Its id.
    const FeatureId& body() const { return body_; }

    /// Gives how far the body is turned and slid.
    /// @return The motion (angle in radians, lengths in mm).
    const kernel::Motion& motion() const { return motion_; }

    /// Changes how far the body is turned and slid.
    /// @param m The new motion (angle in radians, lengths in mm).
    void setMotion(const kernel::Motion& m) { motion_ = m; }

    /// Says whether this is a linked copy: the body stays where it is, and this
    /// step makes a moved copy of it that follows it when it changes.
    /// @return True for a linked copy, false for a plain move (the body is used up).
    bool copy() const { return copy_; }

    /// Makes this step a linked copy, or a plain move.
    /// @param on True to keep the body and add a moved copy of it.
    void setCopy(bool on) { copy_ = on; }

    FeatureType type() const override { return FeatureType::Move; }
    std::unique_ptr<Feature> clone() const override { return std::make_unique<MoveFeature>(*this); }
    /// offset_x, offset_y, offset_z and center_x, center_y, center_z (mm), and angle (radians).
    /// @return The numbers.
    std::vector<StepNumber> numbers() const override;
    std::optional<double> number(std::string_view key) const override;
    bool setNumber(std::string_view key, double value) override;
    std::vector<FeatureId> dependencies() const override { return {body_}; }
    /// A linked copy only looks at its body, so the body stays in the design.
    /// @return The body for a linked copy; nothing for a plain move.
    std::vector<FeatureId> referenceInputs() const override {
        return copy_ ? std::vector<FeatureId>{body_} : std::vector<FeatureId>{};
    }
    void remap(const std::map<FeatureId, FeatureId>& map, bool /*renameRefs*/) override {
        if (auto it = map.find(body_); it != map.end()) body_ = it->second;
    }
    Built build(kernel::IKernel& kernel, const ResultLookup& earlier) const override;

private:
    FeatureId body_;
    kernel::Motion motion_;
    bool copy_ = false;
};

/// Gives where a sketch plane sits: XY has sketch x, y along x, y; XZ along x, z;
/// YZ along y, z. Each is seen from the side x × y points to (the top, the front,
/// the right).
/// @param plane The plane.
/// @return Its origin and directions.
PlaneAxes planeAxes(SketchPlane plane);

/// Works out a sketch plane on a flat face: its x and y directions lie in the
/// face, and x × y is the face's outward normal, so the sketch is seen from
/// outside the body and an Extrude goes out of it. On a face that faces up or
/// down, x is the design's x; on any other face, x is level (square to the
/// design's z), so a top face is drawn like XY, a front face like XZ and a right
/// face like YZ. The origin is the point of the face's plane nearest the design's
/// origin, so moving the face along its normal doesn't move the sketch across it.
/// @param face The face's ElementInfo (it must be kernel::GeomKind::Plane).
/// @return The axes, or nothing if the face isn't flat.
std::optional<PlaneAxes> faceAxes(const kernel::ElementInfo& face);

/// Gives the base plane a direction is most square to: XY for a direction
/// mostly up or down, XZ for mostly front or back, YZ for mostly left or right.
/// @param normal A face's normal.
/// @return The base plane.
SketchPlane nearestPlane(const kernel::Vec3& normal);

/// Turns a point of a sketch into a point of the design.
/// @param axes Where the sketch's plane sits.
/// @param point The point in the sketch (mm).
/// @return The same point in the design's x, y and z (mm).
kernel::Vec3 toDesign(const PlaneAxes& axes, const sketch::Point2& point);

/// Turns a point of the design into a point of a sketch, dropping the distance
/// off the plane.
/// @param axes Where the sketch's plane sits.
/// @param point A point in the design (mm).
/// @return The point in the sketch's x and y (mm).
sketch::Point2 toSketch(const PlaneAxes& axes, const kernel::Vec3& point);

/// Turns a point of a sketch into a point of the design.
/// @param plane The sketch's plane.
/// @param point The point in the sketch (mm).
/// @return The same point in the design's x, y and z (mm).
kernel::Vec3 toDesign(SketchPlane plane, const sketch::Point2& point);

/// Turns a point of the design into a point of a sketch, dropping the distance
/// off the plane.
/// @param plane The sketch's plane.
/// @param point A point in the design (mm).
/// @return The point in the sketch's x and y (mm).
sketch::Point2 toSketch(SketchPlane plane, const kernel::Vec3& point);

/// The flat face of a body that a sketch is drawn on.
struct SketchFace {
    FeatureId body{};    ///< The step whose body has the face.
    GeometryRef face{};  ///< The face, by name (see ShapeNames).
};

/// A sketch: points, lines, circles and arcs on a plane, with constraints and
/// dimensions. It isn't a body; its rebuild result is the solved sketch
/// (FeatureResult::sketch). Later steps (extrude) turn its closed shapes into bodies.
///
/// The sketch keeps the geometry as the student drew it; every rebuild solves it
/// from there.
class SketchFeature final : public Feature {
public:
    /// Makes an empty sketch step with a new id.
    /// @param name The name shown in the feature tree.
    /// @param plane The plane it's drawn on.
    SketchFeature(std::string name, SketchPlane plane);

    /// Makes a sketch step with a given id, for loading a saved design.
    /// @param id The id it was saved with.
    /// @param name The name shown in the feature tree.
    /// @param plane The plane it's drawn on.
    /// @param sketch Its entities and constraints.
    SketchFeature(FeatureId id, std::string name, SketchPlane plane, sketch::Sketch sketch);

    /// Gives the base plane it's drawn on, or, for a sketch on a face, the base
    /// plane closest to the face (an older SketchBillet draws it there).
    /// @return The plane.
    SketchPlane plane() const { return plane_; }

    /// Gives the face it's drawn on, if it's on a face of a body.
    /// @return The face, or nothing for a sketch on a base plane.
    const std::optional<SketchFace>& face() const { return face_; }

    /// Puts the sketch on a face of a body, or back on its base plane. Use on a
    /// copy, or from a Command.
    /// @param face The face, or nothing for the base plane.
    void setFace(std::optional<SketchFace> face) { face_ = std::move(face); }

    /// Gives the Plane step (a construction plane) it's drawn on, if it's on one.
    /// @return The Plane step, or nil.
    const FeatureId& onPlane() const { return onPlane_; }

    /// Puts the sketch on a Plane step (a construction plane), or off it (nil).
    /// Use on a copy, or from a Command.
    /// @param plane The Plane step, or nil.
    void setOnPlane(FeatureId plane) { onPlane_ = plane; }

    /// Gives its entities and constraints, as drawn (not solved).
    /// @return The sketch.
    const sketch::Sketch& sketch() const { return sketch_; }

    /// Replaces its entities and constraints. Use on a copy, or from a Command.
    /// @param s The new sketch.
    void setSketch(sketch::Sketch s) { sketch_ = std::move(s); }

    FeatureType type() const override { return FeatureType::Sketch; }
    std::unique_ptr<Feature> clone() const override { return std::make_unique<SketchFeature>(*this); }
    std::vector<FeatureId> dependencies() const override {
        if (!onPlane_.isNil()) return {onPlane_};
        return face_ ? std::vector<FeatureId>{face_->body} : std::vector<FeatureId>{};
    }
    std::vector<FeatureId> referenceInputs() const override { return dependencies(); }
    void remap(const std::map<FeatureId, FeatureId>& map, bool renameRefs) override;
    /// A sketch isn't built by the kernel: Document::regenerate() solves it with
    /// the sketch solver instead. This returns an error if it's called.
    /// @param kernel Not used.
    /// @param earlier Not used.
    /// @return An error.
    Built build(kernel::IKernel& kernel, const ResultLookup& earlier) const override;

private:
    SketchPlane plane_;
    std::optional<SketchFace> face_;
    FeatureId onPlane_{};
    sketch::Sketch sketch_;
};

/// Which way an Extrude (or a Revolve) goes from its sketch.
enum class ExtrudeSide {
    One,   ///< Out of the sketch's front (the side it's seen from: up for XY); a Revolve turns the right-hand
           ///< way about its axis.
    Flip,  ///< Out of the back instead (down for XY); a Revolve turns the other way.
    Both,  ///< Half the distance (or angle) each way.
};

/// What an Extrude (or a Revolve) does with the solid it makes.
enum class ExtrudeOp {
    NewBody,  ///< Makes a body of its own.
    Join,     ///< Adds the solid to a body (a boss, a peg, a tab).
    Cut,      ///< Takes the solid away from a body (a pocket, a hole, a slot).
};

/// An Extrude step: every closed shape of a sketch, swept straight out of its
/// plane into a solid. Holes in a shape go through; several shapes make one body.
/// The solid is a new body, or joins onto a body, or is cut out of one.
///
/// @code
/// // A 40 x 20 mm plate, 5 mm thick, from the closed rectangle in Sketch1.
/// auto plate = std::make_unique<ExtrudeFeature>("Plate", sketchId, 5.0, ExtrudeSide::One);
/// @endcode
class ExtrudeFeature final : public Feature {
public:
    /// Makes an Extrude step with a new id.
    /// @param name The name shown in the feature tree.
    /// @param sketch The Sketch step whose closed shapes are extruded.
    /// @param distance How far (mm). Must be greater than 0.
    /// @param side Which way.
    ExtrudeFeature(std::string name, FeatureId sketch, double distance, ExtrudeSide side);

    /// Makes an Extrude step with a given id, for loading a saved design.
    /// @param id The id it was saved with.
    /// @param name The name shown in the feature tree.
    /// @param sketch The Sketch step whose closed shapes are extruded.
    /// @param distance How far (mm).
    /// @param side Which way.
    ExtrudeFeature(FeatureId id, std::string name, FeatureId sketch, double distance, ExtrudeSide side);

    /// Gives the Sketch step it extrudes.
    /// @return Its id.
    const FeatureId& sketch() const { return sketch_; }

    /// Gives how far it goes.
    /// @return The distance (mm); with ExtrudeSide::Both, the whole thickness.
    double distance() const { return distance_; }

    /// Gives which way it goes.
    /// @return The side.
    ExtrudeSide side() const { return side_; }

    /// Changes how far it goes. Use on a copy, or from a Command.
    /// @param d The distance (mm).
    void setDistance(double d) { distance_ = d; }

    /// Gives what it does with its solid: a new body, or join or cut.
    /// @return The operation.
    ExtrudeOp operation() const { return op_; }

    /// Gives the body it joins onto or cuts from (nil for a new body).
    /// @return The step that made the body.
    const FeatureId& body() const { return body_; }

    /// Changes what it does with its solid. Use on a copy, or from a Command.
    /// @param op New body, join or cut.
    /// @param body The body to join onto or cut from; ignored for a new body.
    void setOperation(ExtrudeOp op, FeatureId body) {
        op_ = op;
        body_ = op == ExtrudeOp::NewBody ? FeatureId{} : body;
    }

    /// Changes which way it goes. Use on a copy, or from a Command.
    /// @param s The side.
    void setSide(ExtrudeSide s) { side_ = s; }

    /// Gives how much its sides slope as it goes: more than 0 narrows it (like a
    /// boss that's smaller at its top), less than 0 widens it, 0 (the default) keeps
    /// them straight. The sides slope from where it starts: the sketch, or half
    /// the distance behind it for ExtrudeSide::Both, so it's one slope through
    /// the sketch then.
    /// @return The angle each side leans (radians, less than 45 degrees either way).
    double taper() const { return taper_; }

    /// Changes how much its sides slope. Use on a copy, or from a Command.
    /// @param radians The angle (see taper()).
    void setTaper(double radians) { taper_ = radians; }

    FeatureType type() const override { return FeatureType::Extrude; }
    std::unique_ptr<Feature> clone() const override { return std::make_unique<ExtrudeFeature>(*this); }
    /// distance (mm, more than 0) and taper (radians, may be 0 or less).
    /// @return The numbers.
    std::vector<StepNumber> numbers() const override;
    std::optional<double> number(std::string_view key) const override;
    bool setNumber(std::string_view key, double value) override;
    std::vector<FeatureId> dependencies() const override {
        if (op_ == ExtrudeOp::NewBody) return {sketch_};
        return {sketch_, body_};
    }
    std::vector<FeatureId> sketchInputs() const override { return {sketch_}; }
    void remap(const std::map<FeatureId, FeatureId>& map, bool /*renameRefs*/) override {
        if (auto it = map.find(sketch_); it != map.end()) sketch_ = it->second;
        if (auto it = map.find(body_); it != map.end()) body_ = it->second;
    }
    Built build(kernel::IKernel& kernel, const ResultLookup& earlier) const override;

private:
    FeatureId sketch_;
    double distance_;
    ExtrudeSide side_;
    double taper_ = 0;
    ExtrudeOp op_ = ExtrudeOp::NewBody;
    FeatureId body_{};
};

/// The line a Revolve turns about: the sketch's x or y axis, or a line of the sketch.
struct RevolveAxis {
    /// Which kind of line.
    enum class Kind {
        X,     ///< The sketch's x axis: through its 0, 0, along its x.
        Y,     ///< The sketch's y axis: through its 0, 0, along its y.
        Line,  ///< A line of the sketch (a helper line, or a side of the shape), from its start to its end.
    };
    Kind kind = Kind::Y;  ///< Which kind.
    EntityId line{};      ///< For Kind::Line, the line; otherwise nil.

    /// Checks whether two axes are the same.
    /// @return True if the kind and line match.
    bool operator==(const RevolveAxis&) const = default;
};

/// A Revolve step: every closed shape of a sketch, turned around a line in the
/// sketch into a solid, like a vase, a knob, a wheel or a ring. Shapes may touch
/// the line but not cross it. A full turn (360 degrees) is solid all the way
/// round; less leaves two flat ends. Like an Extrude, the solid is a new body, or
/// joins onto a body, or is cut out of one (a groove).
///
/// @code
/// // A full turn about Sketch1's y axis.
/// auto knob = std::make_unique<RevolveFeature>("Knob", sketchId, RevolveAxis{}, 2 * std::numbers::pi);
/// @endcode
class RevolveFeature final : public Feature {
public:
    /// Makes a Revolve step with a new id.
    /// @param name The name shown in the feature tree.
    /// @param sketch The Sketch step whose closed shapes turn.
    /// @param axis The line they turn about.
    /// @param angle How far (radians): more than 0, at most 2 pi.
    RevolveFeature(std::string name, FeatureId sketch, RevolveAxis axis, double angle);

    /// Makes a Revolve step with a given id, for loading a saved design.
    /// @param id The id it was saved with.
    /// @param name The name shown in the feature tree.
    /// @param sketch The Sketch step whose closed shapes turn.
    /// @param axis The line they turn about.
    /// @param angle How far (radians).
    RevolveFeature(FeatureId id, std::string name, FeatureId sketch, RevolveAxis axis, double angle);

    /// Gives the Sketch step it turns.
    /// @return Its id.
    const FeatureId& sketch() const { return sketch_; }

    /// Gives the line it turns about.
    /// @return The axis.
    const RevolveAxis& axis() const { return axis_; }

    /// Changes the line it turns about. Use on a copy, or from a Command.
    /// @param axis The new axis.
    void setAxis(RevolveAxis axis) { axis_ = axis; }

    /// Gives how far it turns.
    /// @return The angle (radians); with ExtrudeSide::Both, the whole angle.
    double angle() const { return angle_; }

    /// Changes how far it turns. Use on a copy, or from a Command.
    /// @param a The angle (radians).
    void setAngle(double a) { angle_ = a; }

    /// Gives which way it turns.
    /// @return One (the right-hand way about the axis), Flip or Both.
    ExtrudeSide side() const { return side_; }

    /// Changes which way it turns. Use on a copy, or from a Command.
    /// @param s The side.
    void setSide(ExtrudeSide s) { side_ = s; }

    /// Gives what it does with its solid: a new body, or join or cut.
    /// @return The operation.
    ExtrudeOp operation() const { return op_; }

    /// Gives the body it joins onto or cuts from (nil for a new body).
    /// @return The step that made the body.
    const FeatureId& body() const { return body_; }

    /// Changes what it does with its solid. Use on a copy, or from a Command.
    /// @param op New body, join or cut.
    /// @param body The body to join onto or cut from; ignored for a new body.
    void setOperation(ExtrudeOp op, FeatureId body) {
        op_ = op;
        body_ = op == ExtrudeOp::NewBody ? FeatureId{} : body;
    }

    FeatureType type() const override { return FeatureType::Revolve; }
    std::unique_ptr<Feature> clone() const override { return std::make_unique<RevolveFeature>(*this); }
    /// angle (radians, more than 0).
    /// @return The numbers.
    std::vector<StepNumber> numbers() const override;
    std::optional<double> number(std::string_view key) const override;
    bool setNumber(std::string_view key, double value) override;
    std::vector<FeatureId> dependencies() const override {
        if (op_ == ExtrudeOp::NewBody) return {sketch_};
        return {sketch_, body_};
    }
    std::vector<FeatureId> sketchInputs() const override { return {sketch_}; }
    void remap(const std::map<FeatureId, FeatureId>& map, bool /*renameRefs*/) override {
        if (auto it = map.find(sketch_); it != map.end()) sketch_ = it->second;
        if (auto it = map.find(body_); it != map.end()) body_ = it->second;
    }
    Built build(kernel::IKernel& kernel, const ResultLookup& earlier) const override;

private:
    FeatureId sketch_;
    RevolveAxis axis_;
    double angle_;
    ExtrudeSide side_ = ExtrudeSide::One;
    ExtrudeOp op_ = ExtrudeOp::NewBody;
    FeatureId body_{};
};

/// A step that changes some edges of a body: the base of Fillet and Chamfer.
///
/// It keeps its edges as lasting references (GeometryRef), so it still finds
/// them after earlier steps change. If an edge can't be found for sure, the step
/// fails and asks for the edges to be picked again; it never guesses.
class EdgeFeature : public Feature {
public:
    /// The body whose edges change.
    /// @return The step that made it.
    const FeatureId& body() const { return body_; }

    /// The edges that change, as picked.
    /// @return One reference per edge.
    const std::vector<GeometryRef>& edges() const { return edges_; }

    /// Changes which edges change.
    /// @param edges One reference per edge; at least one.
    void setEdges(std::vector<GeometryRef> edges) { edges_ = std::move(edges); }

    /// The size: a fillet's radius or a chamfer's distance.
    /// @return The size (mm).
    double size() const { return size_; }

    /// Changes the size.
    /// @param size A fillet's radius or a chamfer's distance (mm).
    void setSize(double size) { size_ = size; }

    std::vector<StepNumber> numbers() const override;
    std::optional<double> number(std::string_view key) const override;
    bool setNumber(std::string_view key, double value) override;
    std::vector<FeatureId> dependencies() const override { return {body_}; }
    void remap(const std::map<FeatureId, FeatureId>& map, bool renameRefs) override;
    Built build(kernel::IKernel& kernel, const ResultLookup& earlier) const override;

protected:
    /// Makes the step.
    /// @param id Its id.
    /// @param name Its name, like "Fillet1".
    /// @param body The step whose body it changes.
    /// @param edges The edges it changes.
    /// @param size Its radius or distance (mm).
    EdgeFeature(FeatureId id, std::string name, FeatureId body, std::vector<GeometryRef> edges, double size)
        : Feature(id, std::move(name)), body_(body), edges_(std::move(edges)), size_(size) {}

    /// The name of its size in commands and files: "radius" or "distance".
    /// @return The key.
    virtual const char* sizeKey() const = 0;

    /// What it does to an edge, for names: "round" or "bevel".
    /// @return The word.
    virtual const char* role() const = 0;

    /// Runs the kernel's operation.
    /// @param kernel The kernel.
    /// @param shape The body.
    /// @param edges The edges' numbers in the body.
    /// @return The changed body, with history.
    virtual kernel::OpResult apply(kernel::IKernel& kernel, const kernel::ShapeHandle& shape,
                                   const std::vector<int>& edges) const = 0;

private:
    FeatureId body_;
    std::vector<GeometryRef> edges_;
    double size_;
};

/// Rounds edges of a body (a fillet): each edge becomes a round face of a radius.
class FilletFeature final : public EdgeFeature {
public:
    /// Makes a Fillet step with a new id.
    /// @param name Its name, like "Fillet1".
    /// @param body The step whose body it rounds.
    /// @param edges The edges to round; at least one.
    /// @param radius The round's radius (mm), more than 0.
    FilletFeature(std::string name, FeatureId body, std::vector<GeometryRef> edges, double radius)
        : FilletFeature(FeatureId::generate(), std::move(name), body, std::move(edges), radius) {}

    /// Makes a Fillet step with a known id, as when a design is opened.
    /// @param id Its id.
    /// @param name Its name.
    /// @param body The step whose body it rounds.
    /// @param edges The edges to round.
    /// @param radius The round's radius (mm).
    FilletFeature(FeatureId id, std::string name, FeatureId body, std::vector<GeometryRef> edges,
                  double radius)
        : EdgeFeature(id, std::move(name), body, std::move(edges), radius) {}

    FeatureType type() const override { return FeatureType::Fillet; }
    std::unique_ptr<Feature> clone() const override { return std::make_unique<FilletFeature>(*this); }

protected:
    const char* sizeKey() const override { return "radius"; }
    const char* role() const override { return "round"; }
    kernel::OpResult apply(kernel::IKernel& kernel, const kernel::ShapeHandle& shape,
                           const std::vector<int>& edges) const override {
        return kernel.fillet(shape, edges, size());
    }
};

/// Bevels edges of a body (a chamfer): each edge is cut off by a flat face, the
/// same distance back along both faces it joined.
class ChamferFeature final : public EdgeFeature {
public:
    /// Makes a Chamfer step with a new id.
    /// @param name Its name, like "Chamfer1".
    /// @param body The step whose body it bevels.
    /// @param edges The edges to bevel; at least one.
    /// @param distance How far back from each edge the bevel starts (mm), more than 0.
    ChamferFeature(std::string name, FeatureId body, std::vector<GeometryRef> edges, double distance)
        : ChamferFeature(FeatureId::generate(), std::move(name), body, std::move(edges), distance) {}

    /// Makes a Chamfer step with a known id, as when a design is opened.
    /// @param id Its id.
    /// @param name Its name.
    /// @param body The step whose body it bevels.
    /// @param edges The edges to bevel.
    /// @param distance How far back from each edge the bevel starts (mm).
    ChamferFeature(FeatureId id, std::string name, FeatureId body, std::vector<GeometryRef> edges,
                   double distance)
        : EdgeFeature(id, std::move(name), body, std::move(edges), distance) {}

    FeatureType type() const override { return FeatureType::Chamfer; }
    std::unique_ptr<Feature> clone() const override { return std::make_unique<ChamferFeature>(*this); }

protected:
    const char* sizeKey() const override { return "distance"; }
    const char* role() const override { return "bevel"; }
    kernel::OpResult apply(kernel::IKernel& kernel, const kernel::ShapeHandle& shape,
                           const std::vector<int>& edges) const override {
        return kernel.chamfer(shape, edges, size());
    }
};

}  // namespace sb::model
