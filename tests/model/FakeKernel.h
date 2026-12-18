#pragma once

#include <cmath>
#include <memory>
#include <variant>

#include "sb/kernel/IKernel.h"

namespace sb::test {

// A stand-in kernel for model tests that do not need real geometry. It "builds"
// a shape whose only content is a volume, so tests run without OCCT.
// Boxes and cylinders with a size of zero or less fail, like a real kernel.
class FakeKernel final : public kernel::IKernel {
public:
    struct Shape final : kernel::ShapeImpl {
        explicit Shape(double v) : volume(v) {}
        double volume;
    };

    int calls = 0;

    kernel::OpResult makeBox(const kernel::Point3&, double dx, double dy, double dz) override {
        ++calls;
        if (dx <= 0 || dy <= 0 || dz <= 0) return fail();
        return make(dx * dy * dz);
    }
    kernel::OpResult makeCylinder(const kernel::Point3&, const kernel::Vec3&, double r, double h) override {
        ++calls;
        if (r <= 0 || h <= 0) return fail();
        return make(3.0 * r * r * h);  // fake but easy to check
    }
    kernel::OpResult unite(const std::vector<kernel::ShapeHandle>& shapes) override {
        ++calls;
        if (shapes.empty()) return fail();
        double v = 0;
        for (const auto& s : shapes) v += volumeOf(s);
        return make(v);
    }
    kernel::OpResult boolean(kernel::BoolOp op, const kernel::ShapeHandle& a,
                             const kernel::ShapeHandle& b) override {
        ++calls;
        const double va = volumeOf(a), vb = volumeOf(b);
        switch (op) {
            case kernel::BoolOp::Union:
                return make(va + vb);
            case kernel::BoolOp::Cut:
                return make(va - vb);
            case kernel::BoolOp::Intersect:
                return make(va < vb ? va : vb);
        }
        return fail();
    }

    kernel::OpResult transform(const kernel::ShapeHandle& s, const kernel::Motion&) override {
        ++calls;
        return make(volumeOf(s));  // moving never changes the volume
    }

    // A face's "volume" is its area (lines only: the shoelace sum; arcs and circles
    // count as their full circle, which is enough for these tests); extrude
    // multiplies it by the distance.
    kernel::OpResult makeFace(const kernel::Profile2& p, const kernel::Plane&) override {
        ++calls;
        auto area = [](const kernel::Loop2& loop) {
            double a = 0;
            for (const auto& e : loop) {
                if (const auto* l = std::get_if<kernel::Line2>(&e.curve)) {
                    const auto& s = e.reversed ? l->end : l->start;
                    const auto& t = e.reversed ? l->start : l->end;
                    a += (s.x * t.y - t.x * s.y) / 2;
                } else if (const auto* c = std::get_if<kernel::Circle2>(&e.curve)) {
                    a += (e.reversed ? -1 : 1) * 3.0 * c->radius * c->radius;
                }
            }
            return a < 0 ? -a : a;
        };
        if (p.outer.empty()) return fail();
        double a = area(p.outer);
        for (const auto& h : p.holes) a -= area(h);
        return make(a);
    }
    kernel::OpResult extrude(const kernel::ShapeHandle& face, const kernel::Vec3& v) override {
        ++calls;
        const double d = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
        if (d <= 0) return fail();
        return make(volumeOf(face) * d);
    }

    // No faces or edges: naming tests use the real kernel.
    kernel::Elements elements(const kernel::ShapeHandle&) const override { return {}; }
    kernel::OpResult importStep(std::string_view) override { return fail(); }
    kernel::OpResult solidFromMesh(const kernel::Mesh&) override { return fail(); }
    Diagnostics exportStepAssembly(const kernel::StepAssembly&, const std::filesystem::path&) const override {
        return {{"fake.export", Severity::Error, "The fake kernel doesn't write files.", {}}};
    }
    using IKernel::project;
    kernel::ProjectedView project(const std::vector<kernel::ShapeHandle>&, const kernel::ViewDirection&,
                                  const kernel::ProjectOptions&) const override {
        kernel::ProjectedView out;
        out.issues.push_back({"fake.project", Severity::Error, "The fake kernel doesn't draw views.", {}});
        return out;
    }
    kernel::Closest distance(const kernel::ElementOf&, const kernel::ElementOf&) const override {
        kernel::Closest out;
        out.issues.push_back({"fake.distance", Severity::Error, "The fake kernel doesn't measure.", {}});
        return out;
    }
    // Rounding or beveling takes a little off: 1 mm^3 per edge.
    kernel::OpResult fillet(const kernel::ShapeHandle& s, const std::vector<int>& edges, double r) override {
        ++calls;
        if (edges.empty() || r <= 0) return fail();
        return make(volumeOf(s) - static_cast<double>(edges.size()));
    }
    // A revolve's volume is the face's area times the angle (radians): enough to
    // tell its steps apart in these tests.
    kernel::OpResult revolve(const kernel::ShapeHandle& face, const kernel::Point3&, const kernel::Vec3& d,
                             double angle) override {
        ++calls;
        if (d.x == 0 && d.y == 0 && d.z == 0) return fail();
        if (angle <= 0) return fail();
        return make(volumeOf(face) * angle);
    }
    // A sweep's volume is the face's area times the number of path pieces: enough to
    // tell its steps apart in these tests.
    kernel::OpResult sweep(const kernel::ShapeHandle& face, const kernel::SweepPath& path) override {
        ++calls;
        if (path.pieces.empty()) return fail();
        return make(volumeOf(face) * static_cast<double>(path.pieces.size()));
    }
    // A helix sweep's volume is the face's area times the turns.
    kernel::OpResult sweepHelix(const kernel::ShapeHandle& face, const kernel::Helix& h) override {
        ++calls;
        if (!(h.pitch > 0) || !(h.turns > 0)) return fail();
        return make(volumeOf(face) * h.turns);
    }
    kernel::OpResult loft(const std::vector<kernel::LoftSection>& sections, bool) override {
        ++calls;
        if (sections.size() < 2) return fail();
        double v = 0;
        for (const auto& s : sections)
            if (s.face.valid()) v += volumeOf(s.face);
        return make(v);
    }
    kernel::OpResult rib(const kernel::ShapeHandle& body, const kernel::SweepPath& line, double front,
                         double back, kernel::RibGrow) override {
        ++calls;
        if (line.pieces.empty() || !(front + back > 0)) return fail();
        return make(volumeOf(body) + front + back);
    }
    kernel::OpResult draft(const kernel::ShapeHandle& shape, const std::vector<int>& faces,
                           const kernel::Vec3&, const kernel::Point3&, double angle) override {
        ++calls;
        if (faces.empty() || !(angle > 0)) return fail();
        return make(volumeOf(shape) * (1 - angle));
    }
    kernel::OpResult thread(const kernel::ShapeHandle& shape, int face,
                            const kernel::ThreadSpec& spec) override {
        ++calls;
        if (face < 0 || !(spec.pitch > 0)) return fail();
        return make(volumeOf(shape) - spec.pitch);
    }
    kernel::OpResult mirror(const kernel::ShapeHandle& shape, const kernel::Point3&,
                            const kernel::Vec3& n) override {
        ++calls;
        if (n.x == 0 && n.y == 0 && n.z == 0) return fail();
        return make(volumeOf(shape));
    }
    kernel::OpResult shell(const kernel::ShapeHandle& shape, const std::vector<int>& faces,
                           double t) override {
        ++calls;
        if (faces.empty() || t <= 0) return fail();
        return make(volumeOf(shape) / 2);
    }
    kernel::OpResult chamfer(const kernel::ShapeHandle& s, const std::vector<int>& edges, double d) override {
        ++calls;
        if (edges.empty() || d <= 0) return fail();
        return make(volumeOf(s) - static_cast<double>(edges.size()));
    }

    kernel::Box3 bounds(const kernel::ShapeHandle&) const override { return {}; }
    kernel::MassProps massProps(const kernel::ShapeHandle& s) const override {
        kernel::MassProps m;
        m.volume = volumeOf(s);
        return m;
    }
    kernel::Topology topology(const kernel::ShapeHandle&) const override { return {}; }
    Diagnostics validate(const kernel::ShapeHandle&) const override { return {}; }
    kernel::Mesh tessellate(const kernel::ShapeHandle&, const kernel::MeshQuality&) const override {
        return {};
    }
    Diagnostics exportFile(const kernel::ShapeHandle&, kernel::ExportFormat,
                           const std::filesystem::path&) const override {
        return {};
    }

    static double volumeOf(const kernel::ShapeHandle& s) {
        const auto* impl = s.as<Shape>();
        return impl ? impl->volume : 0.0;
    }

private:
    static kernel::OpResult make(double v) {
        return {kernel::ShapeHandle(std::make_shared<const Shape>(v)), {}, {}};
    }
    static kernel::OpResult fail() {
        kernel::OpResult r;
        r.issues.push_back({"fake.failed", Severity::Error, "The fake kernel could not build this.", {}});
        return r;
    }
};

}  // namespace sb::test
