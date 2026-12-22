#pragma once

/// @file
/// The kernel abstraction layer.

#include <filesystem>

#include "sb/kernel/Projection.h"
#include "sb/kernel/StepAssembly.h"
#include "sb/kernel/Types.h"

namespace sb::kernel {

/// The Kernel Abstraction Layer.
///
/// Every geometry operation in SketchBillet goes through this interface, so the kernel
/// can be tested, recorded and replaced without touching the rest of the code.
///
/// Rules for implementations:
///  - Never throw across this boundary; report problems in OpResult::issues.
///  - Never expose kernel-specific types in this header.
///  - Be deterministic: same inputs, same output.
///  - Never change a shape once it's made: read the shapes you're given, and work
///    on copies where the underlying kernel would change them in place (meshing,
///    raised tolerances). A design rebuilds on one thread while another reads,
///    meshes and exports the shapes of its last rebuild, and the two share faces
///    and edges (see plugin::DocumentList::setBackground()). Two threads may call
///    one kernel at once.
///
/// Phase 0 covers primitives, Booleans, meshing and export; moving came next, then
/// faces from sketch shapes and extrude. Phase 2 added faces, edges and vertices
/// (elements()), shape history in every OpResult, fillet and chamfer.
class IKernel {
public:
    /// Destroys the kernel. Shapes it made stay valid.
    virtual ~IKernel() = default;

    /// Makes a rectangular block with edges along the x, y and z axes.
    /// @param corner The corner with the smallest x, y and z (mm).
    /// @param dx Size along x (mm). Must be greater than 0.
    /// @param dy Size along y (mm). Must be greater than 0.
    /// @param dz Size along z (mm). Must be greater than 0.
    /// @return The solid, or diagnostics if a size is not positive.
    virtual OpResult makeBox(const Point3& corner, double dx, double dy, double dz) = 0;

    /// Makes a solid cylinder.
    /// @param baseCenter Center of the bottom face (mm).
    /// @param axis Direction from the bottom face to the top face. Any length except zero.
    /// @param radius Radius (mm). Must be greater than 0.
    /// @param height Height along @p axis (mm). Must be greater than 0.
    /// @return The solid, or diagnostics if an input is not valid.
    virtual OpResult makeCylinder(const Point3& baseCenter, const Vec3& axis, double radius,
                                  double height) = 0;

    /// Combines two shapes.
    /// @param op Union, cut (@p a minus @p b) or intersect.
    /// @param a The first shape; for a cut, the one that keeps its material.
    /// @param b The second shape; for a cut, the tool that is removed.
    /// @return The combined shape, or diagnostics if the operation failed. Its
    ///         history gives each face's Face in @p a (input 0) or @p b (input 1).
    virtual OpResult boolean(BoolOp op, const ShapeHandle& a, const ShapeHandle& b) = 0;

    /// Joins several shapes into one, all at once. The same as joining each onto
    /// the ones before with boolean(), but it doesn't make every shape in between,
    /// so many shapes (an extrude of a sketch with 100 shapes) don't take time
    /// that grows with the square of how many there are. Shapes that don't touch
    /// stay separate solids in the one result.
    /// @param shapes The shapes to join, at least one.
    /// @return The joined shape, or diagnostics if it failed. Its history gives
    ///         each face's Face in the shape it came from: input i is shapes[i].
    virtual OpResult unite(const std::vector<ShapeHandle>& shapes) = 0;

    /// Measures the smallest axis-aligned box around a shape.
    /// @param shape The shape to measure.
    /// @return A tight (not padded) bounding box (mm).
    virtual Box3 bounds(const ShapeHandle& shape) const = 0;

    /// Measures volume, area and center of mass.
    /// @param shape The shape to measure.
    /// @return The mass properties, assuming uniform density.
    virtual MassProps massProps(const ShapeHandle& shape) const = 0;

    /// Counts the topological entities of a shape.
    /// @param shape The shape to count.
    /// @return Counts of solids, shells, faces, edges and vertices.
    virtual Topology topology(const ShapeHandle& shape) const = 0;

    /// Checks that the shape is valid and that every solid is closed (watertight).
    /// @param shape The shape to check.
    /// @return No diagnostics for a valid closed solid; otherwise what is wrong.
    virtual Diagnostics validate(const ShapeHandle& shape) const = 0;

    /// Turns exact geometry into triangles, for display and STL export.
    /// @param shape The shape to mesh.
    /// @param quality How closely the triangles follow the surface.
    /// @return The mesh; empty if the shape has no faces.
    virtual Mesh tessellate(const ShapeHandle& shape, const MeshQuality& quality) const = 0;

    /// Writes a shape to a file.
    /// @param shape The shape to write.
    /// @param format STL or STEP.
    /// @param path Where to write. An existing file is replaced.
    /// @return No diagnostics on success; otherwise why the file could not be written.
    virtual Diagnostics exportFile(const ShapeHandle& shape, ExportFormat format,
                                   const std::filesystem::path& path) const = 0;

    // Added after Phase 0. New operations go at the end, so plugins built
    // against an earlier IKernel keep working.

    /// Moves and turns a copy of a shape. The shape itself isn't changed.
    /// @param shape The shape to move.
    /// @param motion The turn (radians, about a line in mm), then the slide (mm).
    /// @return The moved shape, or diagnostics if the axis is 0, 0, 0 while turning.
    ///         Its history gives each face's Face in @p shape.
    virtual OpResult transform(const ShapeHandle& shape, const Motion& motion) = 0;

    /// Makes a flat face from an outline and its holes, on a plane (a sketch's
    /// closed shape, ready to extrude).
    ///
    /// Ends of neighboring edges may be a hair apart (up to about 1e-5 mm, as a
    /// solver leaves them); they're joined where they meet.
    /// @param profile The outline (counterclockwise) and holes (clockwise), in the
    ///        plane's x and y (mm).
    /// @param plane Where the face lies.
    /// @return The face, or diagnostics if the outline doesn't close, a piece has no
    ///         length or size, or the plane's directions aren't square to each other.
    ///         Its history gives, for each edge, the Curve it was made from.
    virtual OpResult makeFace(const Profile2& profile, const Plane& plane) = 0;

    /// Sweeps a flat face along a straight line, making a solid: a rectangle
    /// becomes a block, a circle a cylinder.
    /// @code
    /// auto face = kernel.makeFace(profile, plane);
    /// auto solid = kernel.extrude(face.shape, {0, 0, 10});  // 10 mm straight up
    /// @endcode
    /// @param face A flat face, like one from makeFace().
    /// @param vector Which way and how far to sweep it (mm). Not 0, 0, 0, and not
    ///        lying flat in the face.
    /// @return The solid, or diagnostics if the face or the vector won't do. Its
    ///         history: each side face from an Edge of the face (input 0), and the
    ///         two ends from Start and End.
    virtual OpResult extrude(const ShapeHandle& face, const Vec3& vector) = 0;

    // Added in Phase 2: faces, edges and vertices, for naming and picking.

    /// Lists a shape's faces, edges and vertices, what each looks like, and which
    /// faces each edge borders.
    /// @code
    /// auto box = kernel.makeBox({0, 0, 0}, 10, 20, 30);
    /// auto parts = kernel.elements(box.shape);  // 6 faces, 12 edges, 8 vertices
    /// @endcode
    /// @param shape The shape to list.
    /// @return The lists; empty if the shape isn't valid. The same shape always gives
    ///         the same lists in the same order.
    virtual Elements elements(const ShapeHandle& shape) const = 0;

    /// Rounds a solid's edges with a fillet: each edge becomes a round face of the
    /// given radius, blending the two faces it joined.
    /// @param shape The solid.
    /// @param edges Which edges, by number in elements() of @p shape. At least one.
    /// @param radius The round's radius (mm). More than 0, and small enough to fit
    ///        between the faces.
    /// @return The rounded solid, with history: kept faces from Face, round faces
    ///         from Edge (and corner blends from Vertex) of input 0. Diagnostics if an
    ///         edge number isn't in the shape or the round doesn't fit.
    virtual OpResult fillet(const ShapeHandle& shape, const std::vector<int>& edges, double radius) = 0;

    /// Bevels a solid's edges with a chamfer: each edge becomes a flat face cutting
    /// the corner off, the same distance back along both faces.
    /// @param shape The solid.
    /// @param edges Which edges, by number in elements() of @p shape. At least one.
    /// @param distance How far back from the edge the bevel starts on each face (mm). More than 0.
    /// @return The beveled solid, with history like fillet(). Diagnostics if an edge
    ///         number isn't in the shape or the bevel doesn't fit.
    virtual OpResult chamfer(const ShapeHandle& shape, const std::vector<int>& edges, double distance) = 0;

    /// Turns a flat face around a line in its plane, making a solid: a rectangle
    /// beside the line becomes a tube or a disc, a half circle on it a ball.
    /// @code
    /// auto face = kernel.makeFace(profile, plane);
    /// // A full turn about the line through 0, 0, 0 going up (z).
    /// auto solid = kernel.revolve(face.shape, {0, 0, 0}, {0, 0, 1}, 2 * std::numbers::pi);
    /// @endcode
    /// @param face A flat face, like one from makeFace(). It may touch the line but
    ///        not cross it.
    /// @param point A point on the line (mm).
    /// @param direction Which way the line goes. Not 0, 0, 0, and lying in the face's
    ///        plane, as @p point must.
    /// @param angle How far to turn (radians), the right-hand way about
    ///        @p direction: more than 0 and at most 2 pi. A full turn (2 pi) has no
    ///        ends.
    /// @return The solid, or diagnostics if the face, the line or the angle won't
    ///         do. Its history: each side face from an Edge of the face (input 0;
    ///         an edge lying on the line makes no face), and for less than a full
    ///         turn the two ends from Start and End.
    virtual OpResult revolve(const ShapeHandle& face, const Point3& point, const Vec3& direction,
                             double angle) = 0;

    /// Sweeps a flat face along a path, making a solid: a circle swept along an L
    /// makes a bent rod. The face keeps its angle to the path as the path bends
    /// (a corrected Frenet frame). The path starts on the face's plane: at the face,
    /// or beside it, when the face follows the path's shape from where it is.
    /// @param face A flat face, from makeFace(); it may have holes.
    /// @param path What it follows (see SweepPath): it must start on the face's
    ///        plane, and not lie along it.
    /// @return The solid, or diagnostics if the path doesn't start on the face's
    ///         plane, runs along it, or bends too tightly for the face (the solid
    ///         would fold over itself). Its history: each side face has two
    ///         origins, the Edge of the face (input 0) it was swept from and the
    ///         Path piece it runs along; for an open path the two ends come from
    ///         Start (the face) and End.
    virtual OpResult sweep(const ShapeHandle& face, const SweepPath& path) = 0;

    /// Sweeps a flat face along a helix round an axis in its plane, making a coil:
    /// a circle beside the axis makes a spring, a thread's profile makes a thread.
    /// The face turns about the axis (the right-hand way, unless left-handed) and
    /// climbs one pitch each turn; its volume is its area times 2 pi times its
    /// middle's distance from the axis, times the turns.
    /// @param face A flat face, from makeFace(), without holes, in a plane through
    ///        the axis, all on one side of it.
    /// @param helix The axis, the pitch and how many turns.
    /// @return The solid, or diagnostics if the axis isn't in the face's plane, the
    ///         face crosses it, the face has holes, or the coils would run into
    ///         each other (the face is as tall as the pitch, along the axis, or
    ///         taller). Its history: each side face from the Edge of the face
    ///         (input 0) it was swept from and Path piece 0; the two ends from
    ///         Start (the face) and End.
    virtual OpResult sweepHelix(const ShapeHandle& face, const Helix& helix) = 0;

    /// Makes a solid that blends from one flat shape to the next, through two or
    /// more, in order: a square on the ground and a circle above it make a vase
    /// that turns from square to round. Each section's corners are matched to the
    /// nearest on the next, so the sides don't twist.
    /// @param sections In order (see LoftSection): faces from makeFace(), each with
    ///        no hole, or each with one (a hollow loft); the first or last may be a
    ///        point instead, for a pointed end (not with holes). Two sections in a
    ///        row can't lie in the same plane.
    /// @param straight False for smooth sides, curving through every section; true
    ///        for straight sides from each section to the next.
    /// @return The solid, or diagnostics if there are fewer than two sections, a
    ///         point is in the middle, the holes don't match, two sections in a row
    ///         are in one plane, or the sides would cross. Its history: each side
    ///         face has two origins, the Section it starts from (the first face of a
    ///         smooth loft, which spans them all) and that face's Edge (input k, the
    ///         section's number); the end faces come from Start (the first section)
    ///         and End (the last).
    virtual OpResult loft(const std::vector<LoftSection>& sections, bool straight) = 0;

    /// Adds a rib to a body: a thin wall from a line, grown in the line's plane
    /// until it meets the body, like a triangle under a slanted line across the
    /// inside corner of an L bracket.
    /// @param body The solid to add it to.
    /// @param line The line (see SweepPath): its pieces joined end to end, open,
    ///        each end touching the body, with empty space between it and the
    ///        body on the side it grows.
    /// @param front How far the wall reaches out of the line's plane, to its front
    ///        (mm, 0 or more).
    /// @param back How far it reaches out of the back (mm, 0 or more): the wall is
    ///        front + back thick, more than 0.
    /// @param grow Which way it grows from the line (see RibGrow).
    /// @return The body with the rib joined on, or diagnostics if the line is
    ///         closed or the wall has no thickness, or on no side it grows does
    ///         the wall meet the body all round. Its history: the body's faces from
    ///         its Face (input 0); the rib's top from the Path piece it was grown
    ///         from; its walls from Start (the back one) and End (the front one).
    virtual OpResult rib(const ShapeHandle& body, const SweepPath& line, double front, double back,
                         RibGrow grow) = 0;

    /// Tilts faces of a solid by an angle, so the part pulls out of a mold: like
    /// the sides of a box sloping in toward its top. Each face turns about the line
    /// where it meets the neutral plane, its outward direction tilting toward the
    /// pull: an outside face leans in, a pocket's wall leans out.
    /// @param shape The solid.
    /// @param faces The faces to tilt, by their numbers in elements().faces. None
    ///        may face the pull direction.
    /// @param pull The way the part comes out of the mold (any length but 0).
    /// @param neutral A point on the neutral plane, square to the pull: where the
    ///        faces keep their place (mm).
    /// @param angle How far each face tilts (radians, more than 0 and less than a
    ///        quarter turn).
    /// @return The solid with the faces tilted, or diagnostics if a face can't be
    ///         tilted that way. Its history: each face from its Face (input 0), the
    ///         tilted ones too.
    virtual OpResult draft(const ShapeHandle& shape, const std::vector<int>& faces, const Vec3& pull,
                           const Point3& neutral, double angle) = 0;

    /// Cuts a screw thread into a round face of a solid: an outside thread on a
    /// shaft, or an inside one in a hole, the ISO metric 60 degree shape. A
    /// shaft's diameter must be the thread's (6 mm for M6); a hole's, the tap
    /// drill's: the diameter less the pitch (5 mm for M6), within 0.1 mm.
    ///
    /// The thread starts at the face's end where the solid ends (a shaft's tip, a
    /// hole's mouth), or its lower end along the axis if both or neither do. At an
    /// end where the solid ends it runs out past it; at a shoulder (a bolt's head,
    /// a blind hole's bottom) it stops a turn short.
    /// @param shape The solid.
    /// @param face The round face, by its number in elements().faces.
    /// @param spec The thread (see ThreadSpec).
    /// @return The solid with the thread cut, or diagnostics if the face isn't
    ///         round, its size doesn't fit the thread, it's too short, or the
    ///         thread couldn't be cut. Its history: the solid's faces from its Face
    ///         (input 0); the thread's from input 1.
    virtual OpResult thread(const ShapeHandle& shape, int face, const ThreadSpec& spec) = 0;

    /// Reflects a copy of a shape across a plane, as in a mirror: a left-hand
    /// part becomes a right-hand one. The shape itself isn't changed.
    /// @param shape The shape to reflect.
    /// @param point A point on the plane (mm).
    /// @param normal The plane's normal: square to it, any length but 0.
    /// @return The reflected shape, or diagnostics if the normal is 0, 0, 0. Its
    ///         history gives each face's Face in @p shape.
    virtual OpResult mirror(const ShapeHandle& shape, const Point3& point, const Vec3& normal) = 0;

    /// Hollows a solid out, leaving walls of a thickness and some faces open, like
    /// a box with its lid taken off. The outside stays the same size.
    /// @param shape The solid.
    /// @param faces Which faces to leave open, by number in elements() of
    ///        @p shape. At least one.
    /// @param thickness How thick the walls are (mm): more than 0, and thin enough
    ///        to fit inside the solid.
    /// @return The hollow solid. Its history: outside faces from their Face of
    ///         input 0, and each inside face from the outside Face it's a wall of,
    ///         with OriginKind::Inside. Diagnostics if a face number isn't in the
    ///         shape or the walls don't fit.
    virtual OpResult shell(const ShapeHandle& shape, const std::vector<int>& faces, double thickness) = 0;

    // Added in Phase 3: measuring.

    /// Finds the shortest distance between two faces, edges or vertices, of one
    /// shape or of two, and the points where it's shortest.
    /// @code
    /// auto box = kernel.makeBox({0, 0, 0}, 10, 20, 30).shape;
    /// auto gap = kernel.distance({box, TopoKind::Face, 0}, {box, TopoKind::Face, 1});
    /// @endcode
    /// @param a The first element.
    /// @param b The second element.
    /// @return The distance (mm) and the two nearest points, or diagnostics if an
    ///         element isn't in its shape. Where many points are nearest (two
    ///         parallel faces, say), it gives one of them, the same one every time.
    virtual Closest distance(const ElementOf& a, const ElementOf& b) const = 0;

    // Added in Phase 3: importing.

    /// Reads a part from a STEP file's text: its solids, in mm (whatever unit
    /// the file uses), mended where the file is slightly off.
    /// @code
    /// auto part = kernel.importStep(textOfTheFile);
    /// if (part.ok()) { /* one solid, or several in one shape */ }
    /// @endcode
    /// @param text The whole STEP file (ISO 10303-21), as read from disk.
    /// @return The solid, or several as one shape; a closed surface with no solid
    ///     is made solid. Diagnostics if it isn't a STEP file
    ///     (import.step.unreadable), or has no closed solid in it
    ///     (import.step.no_solid). The same text always gives the same shape.
    virtual OpResult importStep(std::string_view text) = 0;

    /// Makes a solid from a closed triangle mesh, like an STL or 3MF file's
    /// (see readStl() and read3mf() in sb/kernel/MeshFiles.h). Triangles that
    /// lie flat against each other become one face, so a box from an STL file
    /// has six faces, to sketch on like any other.
    /// @param mesh The mesh (mm): closed all round, triangles counter-clockwise
    ///     seen from outside, each point listed once (see weld()).
    /// @return The solid, or import.mesh.open if the mesh has gaps or overlaps
    ///     (so it has no clear inside), or import.mesh.failed. The same mesh
    ///     always gives the same solid.
    virtual OpResult solidFromMesh(const Mesh& mesh) = 0;

    /// Writes an assembly as one STEP file (AP214, in mm), keeping its structure:
    /// each part is a product written once, with its bodies' names and colors,
    /// and each component is an instance of its part, placed and named, so other
    /// CAD programs open it as an assembly.
    /// @param assembly The assembly: its parts and its copies of them.
    /// @param path Where to write. An existing file is replaced.
    /// @return No diagnostics on success; export.step.empty if no copy has a
    ///     body, export.step.part if a copy names a part that isn't there, or
    ///     export.step.failed if the file couldn't be written.
    virtual Diagnostics exportStepAssembly(const StepAssembly& assembly,
                                           const std::filesystem::path& path) const = 0;

    // Added in Phase 4: drawings.

    /// Works out one view of shapes for a drawing: their edges seen straight on from
    /// one side, flattened onto the paper, with the ones behind something marked
    /// hidden (hidden-line removal). The shapes are seen together, so one hides
    /// another: a design's bodies, or an assembly's parts where they're placed.
    /// @code
    /// auto box = kernel.makeBox({0, 0, 0}, 40, 20, 10).shape;
    /// auto front = kernel.project(box, {{0, 1, 0}, {0, 0, 1}}, {});
    /// // front.visible: the four sides of a 40 by 10 mm rectangle.
    /// @endcode
    /// @param shapes The shapes, each a solid or several. ViewLine::shape says
    ///        which one a line is on.
    /// @param look Which way the view looks, and which way is up on the paper.
    /// @param options Whether to give hidden lines and smooth edges, and how closely
    ///        to follow curves that aren't lines or circles.
    /// @return The lines (mm, at 1:1), or project.direction if @p look points
    ///     nowhere or up points along it, project.input if one of the shapes isn't
    ///     there, or project.tolerance if @p options asks for a tolerance of 0 mm
    ///     or less, or project.failed. The same shapes and direction always give
    ///     the same lines. No shapes give no lines.
    virtual ProjectedView project(const std::vector<ShapeHandle>& shapes, const ViewDirection& look,
                                  const ProjectOptions& options) const = 0;

    /// Works out one view of one shape (see the other project()).
    /// @param shape The shape.
    /// @param look Which way the view looks, and which way is up on the paper.
    /// @param options Whether to give hidden lines and smooth edges.
    /// @return The lines, as project({shape}, look, options) gives them.
    ProjectedView project(const ShapeHandle& shape, const ViewDirection& look,
                          const ProjectOptions& options) const {
        return project(std::vector<ShapeHandle>{shape}, look, options);
    }
};

}  // namespace sb::kernel
