#pragma once
#include "PortalGroupGeometry.h"

namespace PortalPointHull
{
    namespace G=PortalGroupGeometry;
    struct Hull
    {
        std::vector<G::V> vertices;
        std::vector<std::array<unsigned,3>> faces;
        std::vector<G::V> normals;
        std::vector<G::Line> edges; // closed triangulation topology
        std::vector<G::Line> featureEdges; // excludes EXACTLY coplanar internal diagonals
    };
    // Value-only convex hull of finite float32 vertices, up to256 inputs.
    // No plane-distance re-quantization, coplanar epsilon, native ownership or
    // metadata inference. Failure leaves output unchanged. Preparation only.
    // Requires round-to-nearest and strict FP compilation for exact predicates;
    // DAZ/FTZ may stay enabled. No floating-point control state is changed.
    bool Build(const std::vector<G::Vertex>&,Hull&);
}
