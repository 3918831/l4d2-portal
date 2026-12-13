#pragma once
#include "PortalGroupGeometry.h"

namespace PortalStaticGeometry
{
    namespace G = PortalGroupGeometry;
    struct Box { G::V mins, maxs; };
    struct Triangle
    {
        std::array<G::V,3> points;
        std::uint64_t source = 0;
        std::uint32_t primitive = 0, contents = 0;
        int surface = -1;
        // Raw displacement flags remain evidence; selection does not reinterpret
        // ray/hull/physics eligibility as one interchangeable filter.
        // triangleFlags is the complete packed ushort at CDispCollTri+6:
        // signbits[0:2], planeType[3:5], trace flags[6:10]. Preserve raw bits.
        std::uint32_t flags = 0, triangleFlags = 0;
        // Historical schema-2 name: this is blend surface property index 1,
        // selected by DECODED trace SURFPROP2 (0x10), NOT a back-face surface.
        int surfaceBack = -1;
    };
    enum class Intersection { Unavailable, Disjoint, Overlaps };
    Intersection Intersects(const Triangle&,const Box&);
    struct Selection
    {
        bool complete = false;
        // Whole source triangles, including vertices outside the query box.
        // No new surfaces, guessed thickness or lost source identity.
        std::vector<Triangle> triangles;
    };
    // sourceComplete is supplied by the verified collector, not inferred from
    // nonempty output. Invalid data, missing coverage or truncation fail closed.
    Selection Select(const std::vector<Triangle>&,const Box&,bool sourceComplete,std::size_t limit);

    // Rigidly transform a copied, indexed convex mesh without rebuilding it
    // from BSP planes or interpreting contents. In particular contents=0 stays
    // unknown when supplied by the extractor. Preserves topology/source labels;
    // refuses malformed input/non-rigid matrices with output unchanged.
    bool TransformConvex(const G::Piece&,const G::M&,G::V translation,G::Piece& output);
    // Clip one indexed prop convex against the outward world-front plane.
    // Empty is a verified removal. Empty and Unavailable leave output intact.
    G::Result ClipProp(const G::Piece&,const G::Plane&,G::Piece& output);
}
