#pragma once
#include "PortalConvexSweep.h"

// Legacy-style value result for convex vertices or closed triangles.
// Optional resolved contents belong to the immutable INPUT convex order.
// No borrowed model, native callback/face/material or lifetime inference.
// Native producers must establish geometry/contents correspondence separately.
namespace PortalPhysicalTraceValue
{
    namespace C=PortalConvexSweep;namespace G=C::G;namespace Q=C::Q;
    struct Result
    {
        Q::Trace trace;unsigned piece=UINT32_MAX;
        C::Feature feature; // value feature, never a native face/material id
        unsigned piecesTested=0,boundsTested=0,piecesFiltered=0;
    };
    class Model
    {
        struct Bounds {G::V mins,maxs;};
        struct Node {Bounds bounds;unsigned begin=0,count=0,children[2]{};};
        bool ready_=false,triangles_=false;std::vector<C::Shape> pieces_;
        std::vector<Q::Word> contents_; // empty means the existing uniform SOLID=1
        std::vector<Node> nodes_;std::vector<unsigned> order_;
        friend bool Prepare(const std::vector<std::vector<G::Vertex>>&,Model&);
        friend bool PrepareContents(const std::vector<std::vector<G::Vertex>>&,const std::vector<Q::Word>&,Model&);
        friend bool PrepareTriangles(const std::vector<std::array<G::Vertex,3>>&,Model&);
        friend bool Query(const Model&,const G::Pose&,const Q::Ray&,Result&);
        friend bool QueryContents(const Model&,const G::Pose&,const Q::Ray&,Q::Word,Result&);
    };
    // Preparation only; no allocations of native objects. Failure preserves
    // the old model. Count limits do not establish a wall-time bound.
    bool Prepare(const std::vector<std::vector<G::Vertex>>&,Model&);
    // Resolved per-convex values, including zero and every high bit. Equal
    // counts are mandatory; no gameData-to-piece mapping is guessed here.
    bool PrepareContents(const std::vector<std::vector<G::Vertex>>&,const std::vector<Q::Word>&,Model&);
    // Closed, zero-thickness triangles and an immutable broadphase tree.
    // piece retains INPUT triangle order; no native BVH/material identity.
    bool PrepareTriangles(const std::vector<std::array<G::Vertex,3>>&,Model&);
    // Full nonzero volume, even when isRay is set. Exactzero convexes select
    // PointFaces; triangle queries always retain all separating axes.
    // Initial overlap is the observed raw physical contract: fraction0,
    // startsolid/allsolid1, left0, zero normal. This does NOT assert that the
    // entire segment stays inside; source/BSP consumers have separate semantics.
    // Contact plane distance is dot(returned normal,returned end), including
    // endpoint offset, not the geometric support plane stored in feature.
    // This value adapter is not bit-identical retail GJK/contact interpolation.
    // Requires nearest rounding; preserves subnormal inputs/endpoints with
    // DAZ/FTZ enabled. A hit rounded to fraction1 uses the preceding float.
    bool Query(const Model&,const G::Pose&,const Q::Ray&,Result&);
    // Query above is full-mask. Filter before any geometry or initial overlap;
    // raw trace contents is the selected FULL word, never contents & mask.
    // Source-specific outer attribution (e.g. studio header) remains separate.
    bool QueryContents(const Model&,const G::Pose&,const Q::Ray&,Q::Word mask,Result&);
}
