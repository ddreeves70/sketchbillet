/// @file
/// The Sweep step: a sketch's closed shapes carried along a path, like a circle
/// along an L making a bent rod.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "sb/model/Feature.h"

namespace sb::model {

/// A Sweep step: every closed shape of one sketch (the profile) carried along a
/// path drawn in another sketch: its lines, arcs and splines joined end to end
/// (see sb::sketch::findPath()), open, or closed for a ring. The shapes keep
/// their angle to the path as it bends. The path starts on their sketch's plane,
/// usually at the shapes (beside them, the shapes follow the path's shape from
/// where they are); it may be drawn from either end.
///
/// Its faces are named like this: each side `<step>/side:<curve>:<path>`, after
/// the profile's curve it was swept from and the path's curve it runs along;
/// each shape's ends `<step>/start:<curve>` and `<step>/end:<curve>`, as an
/// Extrude's are (a closed path has none).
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

    /// Gives the Sketch step whose shapes are swept.
    /// @return Its id.
    const FeatureId& sketch() const { return sketch_; }

    /// Gives the Sketch step the shapes follow.
    /// @return Its id.
    const FeatureId& path() const { return path_; }

    /// Changes the Sketch step the shapes follow. Use on a copy, or from a Command.
    /// @param path The Sketch step.
    void setPath(FeatureId path) { path_ = path; }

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
    std::vector<FeatureId> dependencies() const override {
        if (op_ == ExtrudeOp::NewBody) return {sketch_, path_};
        return {sketch_, path_, body_};
    }
    /// The profile's sketch, then the path's.
    /// @return Both sketches.
    std::vector<FeatureId> sketchInputs() const override { return {sketch_, path_}; }
    void remap(const std::map<FeatureId, FeatureId>& map, bool /*renameRefs*/) override {
        for (FeatureId* id : {&sketch_, &path_, &body_})
            if (auto it = map.find(*id); it != map.end()) *id = it->second;
    }
    Built build(kernel::IKernel& kernel, const ResultLookup& earlier) const override;

private:
    FeatureId sketch_;
    FeatureId path_;
    ExtrudeOp op_ = ExtrudeOp::NewBody;
    FeatureId body_{};
};

}  // namespace sb::model
