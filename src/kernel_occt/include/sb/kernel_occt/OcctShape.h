#pragma once

/// @file
/// Reaching the OCCT shape behind a ShapeHandle, for code that draws with OCCT.

#include <string>

#include "sb/kernel/Types.h"

class TopoDS_Shape;

namespace sb::kernel {

/// Gives the OCCT shape behind a handle made by the OCCT kernel.
///
/// Only code that is allowed to use OCCT types (the 3D viewer, sb_view) calls
/// this; everything else keeps working with ShapeHandle. The shape lives as
/// long as the handle (or a copy of it) does.
/// @param shape A handle from makeOcctKernel().
/// @return The shape, or nullptr if the handle is empty or came from another kernel.
const TopoDS_Shape* occtShape(const ShapeHandle& shape);

/// Sums up everything in the OCCT shape behind a handle that an operation could
/// change in place: each vertex's, edge's and face's tolerance, how many curves
/// each edge keeps (meshing adds some), and which faces carry triangles.
///
/// Kernel operations never write into the shapes they're given, so a design can
/// rebuild on one thread while another reads, meshes or exports the shapes of its
/// last rebuild (see plugin::DocumentList::setBackground()). Tests check that rule
/// with this: the same before and after means the shape wasn't changed.
/// @param shape A handle from makeOcctKernel().
/// @return The summary, or an empty string if the handle is empty or came from
///         another kernel.
std::string occtFingerprint(const ShapeHandle& shape);

}  // namespace sb::kernel
