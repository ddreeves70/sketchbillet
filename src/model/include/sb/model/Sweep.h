/// @file
/// The Sweep step: a sketch's closed shapes carried along a path, like a circle
/// along an L making a bent rod; or along a helix round an axis, like a spring.
#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "sb/model/Feature.h"

namespace sb::model {

/// The helix a Sweep follows instead of a path sketch: round an axis in the
/// shape's own sketch (as a Revolve turns), climbing one pitch each turn.
struct SweepHelix {
    RevolveAxis axis{};  ///< The line it goes round: the sketch's x or y axis, or a line of it.
    double pitch = 10;   ///< How far it climbs each turn (mm): more than the shape is tall along the axis.
    double turns = 5;    ///< How many turns: more than 0; need not be whole.
    bool leftHanded = false;  ///< True to turn the left-hand way about the axis (a left-hand thread).

    /// Compares two helixes, for tests and undo.
    /// @param other The other helix.
    /// @return True if every field is the same.
    bool operator==(const SweepHelix& other) const = default;
};

/// A Sweep step: every closed shape of one sketch (the profile) carried along a
/// path drawn in another sketch: its lines, arcs and splines joined end to end
/// (see sb::sketch::findPath()), open, or closed for a ring. The shapes keep
/// their angle to the path as it bends. The path starts on their sketch's plane,
/// usually at the shapes (beside them, the shapes follow the path's shape from
/// where they are); it may be drawn from either end.
///
/// Or the shapes follow a helix (SweepHelix) round an axis of their own sketch,
/// as a Revolve turns, climbing as they go: a circle beside the axis makes a
/// spring. The shapes stay in a plane through the axis, so a thread's profile
/// stays a thread's profile; the volume is a shape's area times 2 pi times its
/// middle's distance from the axis, times the turns.
///
/// Its faces are named like this: each side `<step>/side:<curve>:<path>`, after
/// the profile's curve it was swept from and the path's curve it runs along;
/// each shape's ends `<step>/start:<curve>` and `<step>/end:<curve>`, as an
/// Extrude's are (a closed path has none). Along a helix, each side is
/// `<step>/side:<curve>:helix`.
///
/// @code
/// // A rod 8 mm across, bent along the L drawn in PathSketch.
/// auto rod = std::make_unique<SweepFeature>("Handle", circleSketchId, pathSketchId);
/// @endcode
class SweepFeature final : public Feature {
public:
    /// Makes a Sweep step with a new id.
    /// @param name The name shown in the feature tree.
    /// @param sketch The Sketch step whose closed shapes are swept (the profile).
    /// @param path The Sketch step whose lines, arcs and splines they follow.
    SweepFeature(std::string name, FeatureId sketch, FeatureId path);

    /// Makes a Sweep step with a given id, for loading a saved design.
    /// @param id The id it was saved with.
    /// @param name The name shown in the feature tree.
    /// @param sketch The Sketch step whose closed shapes are swept.
    /// @param path The Sketch step they follow.
    SweepFeature(FeatureId id, std::string name, FeatureId sketch, FeatureId path);

    /// Makes a Sweep step along a helix, with a new id.
    /// @param name The name shown in the feature tree.
    /// @param sketch The Sketch step whose closed shapes are swept.
    /// @param helix The helix they follow.
    SweepFeature(std::string name, FeatureId sketch, SweepHelix helix);

    /// Gives the Sketch step whose shapes are swept.
    /// @return Its id.
    const FeatureId& sketch() const { return sketch_; }

    /// Gives the Sketch step the shapes follow.
    /// @return Its id; nil when they follow a helix.
    const FeatureId& path() const { return path_; }

    /// Changes the Sketch step the shapes follow, instead of a helix. Use on a copy,
    /// or from a Command.
    /// @param path The Sketch step.
    void setPath(FeatureId path) {
        path_ = path;
        helix_.reset();
    }

    /// Gives the helix the shapes follow instead of a path sketch.
    /// @return The helix, or nothing when they follow a path sketch.
    const std::optional<SweepHelix>& helix() const { return helix_; }

    /// Makes the shapes follow a helix instead of a path sketch. Use on a copy, or
    /// from a Command.
    /// @param helix The helix.
    void setHelix(SweepHelix helix) {
        helix_ = helix;
        path_ = FeatureId{};
    }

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

    FeatureType type() const override { return FeatureType::Sweep; }
    std::unique_ptr<Feature> clone() const override { return std::make_unique<SweepFeature>(*this); }
    /// Along a helix: pitch (mm, more than 0) and turns (more than 0).
    /// @return The numbers.
    std::vector<StepNumber> numbers() const override;
    std::optional<double> number(std::string_view key) const override;
    bool setNumber(std::string_view key, double value) override;
    std::vector<FeatureId> dependencies() const override {
        std::vector<FeatureId> out{sketch_};
        if (!helix_) out.push_back(path_);
        if (op_ != ExtrudeOp::NewBody) out.push_back(body_);
        return out;
    }
    /// The profile's sketch, then the path's (none along a helix).
    /// @return The sketches.
    std::vector<FeatureId> sketchInputs() const override {
        if (helix_) return {sketch_};
        return {sketch_, path_};
    }
    void remap(const std::map<FeatureId, FeatureId>& map, bool /*renameRefs*/) override {
        for (FeatureId* id : {&sketch_, &path_, &body_})
            if (auto it = map.find(*id); it != map.end()) *id = it->second;
    }
    Built build(kernel::IKernel& kernel, const ResultLookup& earlier) const override;

private:
    FeatureId sketch_;
    FeatureId path_;
    std::optional<SweepHelix> helix_;
    ExtrudeOp op_ = ExtrudeOp::NewBody;
    FeatureId body_{};
};

}  // namespace sb::model
