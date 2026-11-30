#pragma once

// Hidden-line removal for drawings: IKernel::project() on OCCT's HLRBRep_Algo.
// Private to sb_kernel_occt.

#include <TopoDS_Shape.hxx>

#include "sb/kernel/Projection.h"

namespace sb::kernel::occt {

// The lines of one view of a shape (see IKernel::project()). Never throws.
ProjectedView project(const TopoDS_Shape& shape, const ViewDirection& look, const ProjectOptions& options);

}  // namespace sb::kernel::occt
