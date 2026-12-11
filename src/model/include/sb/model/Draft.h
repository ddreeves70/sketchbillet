/// @file
/// The Draft step: tilts faces of a body by a small angle, so the part pulls out
/// of a mold, like the sides of an ice tray sloping in toward its top.
#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "sb/model/Feature.h"
#include "sb/model/Naming.h"

namespace sb::model {

/// Which way a part comes out of its mold, for a Draft step.
enum class DraftPull {
    Auto,  ///< Straight away from the neutral face, if one is picked; otherwise up (+z).
    X,     ///< Toward +x.
    NegX,  ///< Toward -x.
    Y,     ///< Toward +y.
    NegY,  ///< Toward -y.
    Z,     ///< Up, toward +z.
    NegZ,  ///< Down, toward -z.
};

/// A Draft step: faces of a body tilted by an angle (see kernel::IKernel::draft()).
/// Each face turns about the line where it meets the neutral face's plane, its
/// outward direction tilting toward the pull: an outside face leans in toward
/// the top, and a pocket's wall leans out, so the pocket opens wider.
///
/// The neutral face is the face the others keep their place at, like a tray's
/// bottom. By default it's the flat face, not one being tilted, that faces most
/// against the pull (the lowest, if several do); with none, the body's lowest
/// point along the pull.
///
/// A tilted face keeps its name: it's the same face, tilted.
///
/// @code
/// // Every side of a mold box tilted in by 3 degrees.
/// auto draft = std::make_unique<DraftFeature>("Draft1", boxId, sides, 3 * std::numbers::pi / 180);
/// @endcode
class DraftFeature final : public Feature {
public:
    /// Makes a Draft step with a new id.
    /// @param name The name shown in the feature tree.
    /// @param body The step whose body to change.
    /// @param faces The faces to tilt.
    /// @param angle How far each tilts (radians, more than 0).
    DraftFeature(std::string name, FeatureId body, std::vector<GeometryRef> faces, double angle);

    /// Makes a Draft step with a given id, for loading a saved design.
    /// @param id The id it was saved with.
    /// @param name The name shown in the feature tree.
    /// @param body The step whose body to change.
    /// @param faces The faces to tilt.
    /// @param angle How far each tilts (radians, more than 0).
    DraftFeature(FeatureId id, std::string name, FeatureId body, std::vector<GeometryRef> faces,
                 double angle);

    /// Gives the step whose body it changes.
    /// @return Its id.
    const FeatureId& body() const { return body_; }

    /// Gives the faces it tilts.
    /// @return The faces.
    const std::vector<GeometryRef>& faces() const { return faces_; }

    /// Changes the faces it tilts. Use on a copy, or from a Command.
    /// @param faces The faces.
    void setFaces(std::vector<GeometryRef> faces) { faces_ = std::move(faces); }

    /// Gives how far each face tilts.
    /// @return The angle (radians).
    double angle() const { return angle_; }

    /// Changes how far each face tilts. Use on a copy, or from a Command.
    /// @param radians The angle, more than 0 (0.5 to 45 degrees work).
    void setAngle(double radians) { angle_ = radians; }

    /// Gives the face the others keep their place at, if one is picked.
    /// @return The face, or std::nullopt for the default (see the class).
    const std::optional<GeometryRef>& neutral() const { return neutral_; }

    /// Changes the neutral face. Use on a copy, or from a Command.
    /// @param face The face, or std::nullopt for the default.
    void setNeutral(std::optional<GeometryRef> face) { neutral_ = std::move(face); }

    /// Gives which way the part comes out of its mold.
    /// @return The pull direction.
    DraftPull pull() const { return pull_; }

    /// Changes which way the part comes out of its mold. Use on a copy, or from a Command.
    /// @param pull The pull direction.
    void setPull(DraftPull pull) { pull_ = pull; }

    FeatureType type() const override { return FeatureType::Draft; }
    std::unique_ptr<Feature> clone() const override { return std::make_unique<DraftFeature>(*this); }
    /// Its angle (radians, more than 0).
    /// @return The numbers.
    std::vector<StepNumber> numbers() const override;
    std::optional<double> number(std::string_view key) const override;
    bool setNumber(std::string_view key, double value) override;
    std::vector<FeatureId> dependencies() const override { return {body_}; }
    void remap(const std::map<FeatureId, FeatureId>& map, bool renameRefs) override;
    Built build(kernel::IKernel& kernel, const ResultLookup& earlier) const override;

private:
    FeatureId body_;
    std::vector<GeometryRef> faces_;
    double angle_;
    std::optional<GeometryRef> neutral_;
    DraftPull pull_ = DraftPull::Auto;
};

}  // namespace sb::model
