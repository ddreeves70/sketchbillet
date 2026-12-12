/// @file
/// The Thread step: a screw thread cut into a round face of a body, outside on a
/// shaft (a bolt) or inside in a hole (a nut).
#pragma once

#include <map>
#include <string>
#include <vector>

#include "sb/model/Feature.h"
#include "sb/model/Naming.h"

namespace sb::model {

/// A Thread step: the ISO metric thread (60 degrees) cut into a round face of a
/// body (see kernel::IKernel::thread()). On a shaft it's an outside thread, and
/// the shaft must be the thread's size (6 mm for M6); in a hole it's an inside
/// thread, and the hole must be its tap drill's size (5 mm for M6).
///
/// Its size is a screw from screwSizes() (like "M6", with its coarse pitch), or
/// its own diameter and pitch, like a jar's. Its shape is ISO's by default, or
/// square or round (see kernel::ThreadProfile): those are half the pitch deep,
/// and print well at a big pitch. Its fit (0.2 mm by default) leaves
/// room for printing: an outside thread is made that much smaller all round, an
/// inside one that much bigger. Use 0 for a thread that's cut or tapped.
///
/// It starts at the face's end where the body ends (a shaft's tip, a hole's
/// mouth), runs out past it, and stops a turn short of a shoulder like a bolt's
/// head.
///
/// Faces it kept keep their names; the thread's own faces are `<step>/thread`,
/// numbered where there are several.
///
/// @code
/// // An M6 thread on a bolt's 6 mm shank.
/// auto m6 = std::make_unique<ThreadFeature>("Thread1", boltId, shankSide, "M6");
/// @endcode
class ThreadFeature final : public Feature {
public:
    /// Makes a Thread step with a new id, of a screw size.
    /// @param name The name shown in the feature tree.
    /// @param body The step whose body to cut it into.
    /// @param face The round face.
    /// @param size Like "M6": a name in screwSizes().
    ThreadFeature(std::string name, FeatureId body, GeometryRef face, std::string size);

    /// Makes a Thread step with a given id, for loading a saved design.
    /// @param id The id it was saved with.
    /// @param name The name shown in the feature tree.
    /// @param body The step whose body to cut it into.
    /// @param face The round face.
    /// @param size Like "M6", or empty for a diameter and pitch of its own.
    ThreadFeature(FeatureId id, std::string name, FeatureId body, GeometryRef face, std::string size);

    /// Gives the step whose body it's cut into.
    /// @return Its id.
    const FeatureId& body() const { return body_; }

    /// Gives the round face it's cut into.
    /// @return The face.
    const GeometryRef& face() const { return face_; }

    /// Gives its screw size.
    /// @return Like "M6", or empty for a diameter and pitch of its own.
    const std::string& size() const { return size_; }

    /// Changes it to a screw size, with that size's diameter and coarse pitch.
    /// Use on a copy, or from a Command.
    /// @param size A name in screwSizes(), like "M6".
    /// @return False, changing nothing, if there's no such size.
    bool setSize(const std::string& size);

    /// Gives its diameter: an outside thread's, like 6 for M6.
    /// @return The diameter (mm).
    double diameter() const { return diameter_; }

    /// Gives its pitch: how far it climbs in a turn.
    /// @return The pitch (mm).
    double pitch() const { return pitch_; }

    /// Gives it a diameter and pitch of its own, not a screw size's (its size()
    /// becomes empty). Use on a copy, or from a Command.
    /// @param diameter An outside thread's diameter (mm), more than 0.
    /// @param pitch How far it climbs in a turn (mm), more than 0.
    void setCustom(double diameter, double pitch);

    /// Gives how long it is, from its start.
    /// @return The length (mm); 0 for the whole face.
    double length() const { return length_; }

    /// Changes how long it is. Use on a copy, or from a Command.
    /// @param mm The length (mm); 0 for the whole face.
    void setLength(double mm) { length_ = mm; }

    /// Tells whether it's left-handed.
    /// @return True for a left-handed thread; false (the default) for right-handed.
    bool leftHanded() const { return leftHanded_; }

    /// Makes it left- or right-handed. Use on a copy, or from a Command.
    /// @param left True for left-handed.
    void setLeftHanded(bool left) { leftHanded_ = left; }

    /// Gives the room it leaves for printing.
    /// @return The fit (mm): an outside thread is that much smaller all round, an inside one bigger.
    double fit() const { return fit_; }

    /// Changes the room it leaves for printing. Use on a copy, or from a Command.
    /// @param mm The fit (mm), 0 or more; 0 for a cut or tapped thread.
    void setFit(double mm) { fit_ = mm; }

    /// Gives its shape, seen cut along its axis.
    /// @return ISO (the default), square or round.
    kernel::ThreadProfile profile() const { return profile_; }

    /// Changes its shape. Use on a copy, or from a Command.
    /// @param profile ISO, square or round.
    void setProfile(kernel::ThreadProfile profile) { profile_ = profile; }

    FeatureType type() const override { return FeatureType::Thread; }
    std::unique_ptr<Feature> clone() const override { return std::make_unique<ThreadFeature>(*this); }
    /// Its length and fit (mm, 0 or more), and its diameter and pitch (mm, more
    /// than 0; changing either makes its size its own).
    /// @return The numbers.
    std::vector<StepNumber> numbers() const override;
    std::optional<double> number(std::string_view key) const override;
    bool setNumber(std::string_view key, double value) override;
    std::vector<FeatureId> dependencies() const override { return {body_}; }
    void remap(const std::map<FeatureId, FeatureId>& map, bool renameRefs) override;
    Built build(kernel::IKernel& kernel, const ResultLookup& earlier) const override;

private:
    FeatureId body_;
    GeometryRef face_;
    std::string size_;
    double diameter_ = 6;
    double pitch_ = 1;
    double length_ = 0;
    bool leftHanded_ = false;
    double fit_ = 0.2;
    kernel::ThreadProfile profile_ = kernel::ThreadProfile::Iso;
};

}  // namespace sb::model
