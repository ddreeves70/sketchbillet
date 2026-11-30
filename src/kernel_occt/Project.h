#pragma once

// Hidden-line removal for drawings: IKernel::project() on OCCT's HLRBRep_Algo.
// Private to sb_kernel_occt.

#include <TopoDS_Shape.hxx>

#include <vector>

#include "sb/kernel/Projection.h"

namespace sb::kernel::occt {

// The lines of one view of shapes seen together (see IKernel::project()). Never throws.
ProjectedView project(const std::vector<TopoDS_Shape>& shapes, const ViewDirection& look,
                      const ProjectOptions& options);

}  // namespace sb::kernel::occt
