/// @file
/// The Loft step: a solid that blends from one sketch's shape to the next, like a
/// vase from a square on the ground to a circle above it.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "sb/model/Feature.h"

namespace sb::model {

/// A Loft step: a solid through two or more sketches' shapes (its sections), in
/// order, blending from each to the next. Each section is a sketch with one
/// closed shape, or one shape with one hole (a hollow loft: every section needs
/// one), on its own plane; the first or last may instead be a sketch with just a
/// point, for a pointed end like a nose cone's. Each shape's corners are matched to
/// the nearest on the next, so the sides don't twist.
///
/// Its sides are smooth (the default), curving through every section, or straight
/// from each section to the next: flat or ruled faces, easier to print and to
/// measure. A straight loft between two squares is a frustum.
///
/// Its faces are named like this: each side `<step>/side:<curve>`, after the curve
/// of the section it starts from that made it (a smooth side spans every section,
/// so its curve is the first section's; a side from a point is named for the next
/// section's curve); the ends `<step>/start:<curve>` and `<step>/end:<curve>`,
/// after the first and last sections' outlines.
///
/// @code
/// // A vase: a square sketch on the ground, then a circle sketch 60 mm up.
/// auto vase = std::make_unique<LoftFeature>("Vase", std::vector<FeatureId>{squareId, circleId});
/// @endcode
class LoftFeature final : public Feature {
public:
    /// Makes a Loft step with a new id.
    /// @param name The name shown in the feature tree.
    /// @param sections The Sketch steps it goes through, in order: two or more.
    LoftFeature(std::string name, std::vector<FeatureId> sections);

    /// Makes a Loft step with a given id, for loading a saved design.
    /// @param id The id it was saved with.
    /// @param name The name shown in the feature tree.
    /// @param sections The Sketch steps it goes through, in order.
    LoftFeature(FeatureId id, std::string name, std::vector<FeatureId> sections);

    /// Gives the Sketch steps it goes through.
    /// @return Their ids, in order.
    const std::vector<FeatureId>& sections() const { return sections_; }

    /// Gives the first section's Sketch step: a sketch on a face says which body
    /// the loft joins by default, as an Extrude's does.
    /// @return Its id; nil if there are no sections.
    FeatureId sketch() const { return sections_.empty() ? FeatureId{} : sections_.front(); }

    /// Changes the Sketch steps it goes through. Use on a copy, or from a Command.
    /// @param sections Two or more Sketch steps, in order.
    void setSections(std::vector<FeatureId> sections) { sections_ = std::move(sections); }

    /// Tells whether its sides are straight from each section to the next.
    /// @return True for straight sides; false for smooth ones (the default).
    bool straight() const { return straight_; }

    /// Makes its sides straight or smooth. Use on a copy, or from a Command.
    /// @param straight True for straight sides, false for smooth ones.
    void setStraight(bool straight) { straight_ = straight; }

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

    FeatureType type() const override { return FeatureType::Loft; }
    std::unique_ptr<Feature> clone() const override { return std::make_unique<LoftFeature>(*this); }
    std::vector<FeatureId> dependencies() const override {
        std::vector<FeatureId> out = sections_;
        if (op_ != ExtrudeOp::NewBody) out.push_back(body_);
        return out;
    }
    /// The sections' sketches, in order.
    /// @return The sketches.
    std::vector<FeatureId> sketchInputs() const override { return sections_; }
    void remap(const std::map<FeatureId, FeatureId>& map, bool /*renameRefs*/) override {
        for (auto& id : sections_)
            if (auto it = map.find(id); it != map.end()) id = it->second;
        if (auto it = map.find(body_); it != map.end()) body_ = it->second;
    }
    Built build(kernel::IKernel& kernel, const ResultLookup& earlier) const override;

private:
    std::vector<FeatureId> sections_;
    bool straight_ = false;
    ExtrudeOp op_ = ExtrudeOp::NewBody;
    FeatureId body_{};
};

}  // namespace sb::model
