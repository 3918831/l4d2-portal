#pragma once
#include "PortalGroupGeometry.h"
#include "PortalQueryComparisonPolicy.h"

namespace PortalConvexSweep
{
    namespace G=PortalGroupGeometry;namespace Q=PortalQueryComparisonPolicy;
    enum class Kind {None,Face,BoxAxis,EdgeAxis};
    enum class Axes {Complete,PointFaces};
    struct Feature
    {
        Kind kind=Kind::None;unsigned index=0;G::Source source;
        G::V normal;double distance=0; // query-space support BEFORE box expansion
    };
    struct Result
    {
        bool intersects=false,paddedIntersects=false,startInside=false,endInside=false;
        double enter=0,leave=1,paddedEnter=0,paddedLeave=1;
        // CM_ClipBoxToBrush biases exit inward, whereas the SIMD box branch
        // biases it outward. Negative near-boundary values are retained here;
        // this value is not a finalized trace.fractionleftsolid.
        double brushLeave=1;
        Feature contact;unsigned axes=0;
    };
    class Shape
    {
        bool ready_=false,pointFacesComplete_=true;
        std::vector<G::V> points_,edges_;
        std::vector<G::Plane> faces_;
        friend bool Prepare(const std::vector<G::Plane>&,Shape&);
        friend bool PreparePoints(const std::vector<G::Vertex>&,Shape&);
        friend bool PrepareTriangle(const std::array<G::Vertex,3>&,Shape&);
        friend bool Sweep(const Shape&,const G::Pose&,const Q::Ray&,Result&,unsigned,Axes);
    };
    // Preparation only. Existing Make supplies bounded non-bevel topology;
    // caller supplies REAL face planes, with original provenance if available.
    // Failure leaves output unchanged. No native ownership or mask semantics.
    bool Prepare(const std::vector<G::Plane>&,Shape&);
    // Preparation from copied float32 vertices. Reconstructs their convex hull
    // without quantizing plane distances; faces are value facets, not original
    // native face/material identities. Existing plane preparation is unchanged.
    bool PreparePoints(const std::vector<G::Vertex>&,Shape&);
    // Closed zero-thickness triangle; both face directions and all three real
    // edges. Requires Complete axes even for points; no invented thickness.
    bool PrepareTriangle(const std::array<G::Vertex,3>&,Shape&);
    // Also used by empty BSP inventories: invalid rays/poses never become clear.
    // Requires round-to-nearest; DAZ/FTZ remain enabled without losing inputs.
    bool ValidInput(const G::Pose&,const Q::Ray&);
    // Complete translating world-axis box against a rigidly transformed convex.
    // Result is geometry, NOT a finalized BSP trace. Source brush/box tolerance,
    // point flags, tree/leaf aggregation, materials and native attribution remain
    // the caller's separate contracts. All nonzero extents retain their volume.
    // Offset does not move the geometric center. Only trace endpoint publication
    // uses it. Both intervals are closed; a source consumer may require strict
    // entry<leave. Intervals are meaningful only for their corresponding hit.
    // .03125 padding applies only on crossed planes, after exact side rejection.
    // paddedLeave is the outward box exit; brushLeave is the inward brush exit.
    // PointFaces is allowed only for EXACT zero extents. It preserves source
    // point tolerance/contact semantics (native points ignore support bevels).
    // Complete remains the default geometric kernel for every volume.
    bool Sweep(const Shape&,const G::Pose&,const Q::Ray&,Result&,unsigned axisLimit=4096,Axes = Axes::Complete);
}
