/// @file
/// The Rib step: a thin wall from a line in a sketch, grown until it meets a body,
/// like a triangle filling the inside corner of an L bracket.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "sb/model/Feature.h"

namespace sb::model {

/// A Rib step: a wall from a sketch's line (its lines, arcs and splines joined end
/// to end, open: see sb::sketch::findPath()), grown in the sketch's plane until it
/// meets a body, and joined onto that body. Each end of the line must touch the
/// body. The wall is `thickness` mm thick: centered on the sketch's plane, or out
/// of its front or back (ExtrudeSide, as for an Extrude).
///
/// It grows toward the body: the side of the line where the wall meets the body
/// all round (the smaller, if both do); or left, right or both ways
/// (kernel::RibGrow), left and right as the line goes from its start, seen from
/// the sketch's front.
///
/// Its faces are named like this: the body's faces keep their names; the rib's top
/// `<step>/top:<curve>`, after the line's curve it grew from; its walls
/// `<step>/front:<curve>` and `<step>/back:<curve>`, after the line's curve whose id
/// comes first (front is the sketch's front, the side its plane is seen from).
///
/// @code
/// // A 4 mm rib under the slanted line in RibSketch, onto Bracket.
/// auto rib = std::make_unique<RibFeature>("Rib1", ribSketchId, bracketId);
/// rib->setThickness(4);
/// @endcode
class RibFeature final : public Feature {
public:
    /// Makes a Rib step with a new id.
    /// @param name The name shown in the feature tree.
    /// @param sketch The Sketch step with the line.
    /// @param body The step whose body it goes on.
    RibFeature(std::string name, FeatureId sketch, FeatureId body);

    /// Makes a Rib step with a given id, for loading a saved design.
    /// @param id The id it was saved with.
    /// @param name The name shown in the feature tree.
    /// @param sketch The Sketch step with the line.
    /// @param body The step whose body it goes on.
    RibFeature(FeatureId id, std::string name, FeatureId sketch, FeatureId body);

    /// Gives the Sketch step with the line.
    /// @return Its id.
    const FeatureId& sketch() const { return sketch_; }

    /// Gives the step whose body it goes on.
    /// @return Its id.
    const FeatureId& body() const { return body_; }

    /// Changes the body it goes on. Use on a copy, or from a Command.
    /// @param body The step whose body it goes on.
    void setBody(FeatureId body) { body_ = body; }

    /// Gives how thick the wall is.
    /// @return The thickness (mm), more than 0.
    double thickness() const { return thickness_; }

    /// Changes how thick the wall is. Use on a copy, or from a Command.
    /// @param mm The thickness (mm), more than 0.
    void setThickness(double mm) { thickness_ = mm; }

    /// Gives where the wall is, from the sketch's plane.
    /// @return Both (centered, the default), One (out of the front) or Flip (out of the back).
    ExtrudeSide side() const { return side_; }

    /// Changes where the wall is, from the sketch's plane. Use on a copy, or from a Command.
    /// @param side Both (centered), One (out of the front) or Flip (out of the back).
    void setSide(ExtrudeSide side) { side_ = side; }

    /// Gives which way it grows from the line.
    /// @return Toward the body (Auto, the default), left, right or both ways.
    kernel::RibGrow grow() const { return grow_; }

    /// Changes which way it grows from the line. Use on a copy, or from a Command.
    /// @param grow Toward the body (Auto), left, right or both ways.
    void setGrow(kernel::RibGrow grow) { grow_ = grow; }

    FeatureType type() const override { return FeatureType::Rib; }
    std::unique_ptr<Feature> clone() const override { return std::make_unique<RibFeature>(*this); }
    /// Its thickness (mm, more than 0).
    /// @return The numbers.
    std::vector<StepNumber> numbers() const override;
    std::optional<double> number(std::string_view key) const override;
    bool setNumber(std::string_view key, double value) override;
    std::vector<FeatureId> dependencies() const override { return {sketch_, body_}; }
    /// The line's sketch.
    /// @return The sketch.
    std::vector<FeatureId> sketchInputs() const override { return {sketch_}; }
    void remap(const std::map<FeatureId, FeatureId>& map, bool /*renameRefs*/) override {
        for (FeatureId* id : {&sketch_, &body_})
            if (auto it = map.find(*id); it != map.end()) *id = it->second;
    }
    Built build(kernel::IKernel& kernel, const ResultLookup& earlier) const override;

private:
    FeatureId sketch_;
    FeatureId body_;
    double thickness_ = 4;
    ExtrudeSide side_ = ExtrudeSide::Both;
    kernel::RibGrow grow_ = kernel::RibGrow::Auto;
};

}  // namespace sb::model
