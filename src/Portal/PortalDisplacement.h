#pragma once
#include "PortalStaticQuery.h"
#include "PortalConvexSweep.h"
namespace PortalDisplacement
{
    // triangleFlags retains the raw PE32 ushort at CDispCollTri+6. Trace flags
    // are a separate five-bit field; raw plane bits must never reach dispFlags.
    inline std::uint16_t TraceFlags(std::uint32_t packed) { return std::uint16_t((packed>>6)&31); }
    struct Batch
    {
        PortalStaticQuery::Item item;
        std::vector<PortalStaticGeometry::Triangle> triangles;
    };
    struct Result { bool ready=false; const char* reason="invalid-displacement";std::vector<Batch> batches; };
    // Complete SAT-selected whole triangles. Uniform per-source/material/flags
    // models retain full metadata instead of truncating it to native 7-bit IDs.
    Result Build(const std::vector<PortalStaticGeometry::Triangle>&,bool complete,PortalGroupGeometry::Group);
    // Attribute the native impact normal to a unique supporting plane of the
    // copied triangles. Preserve native fraction/endpoints/normal and margins.
    // Refuse a missing or ambiguous plane without modifying the input trace.
    bool ResolveTrace(const std::vector<PortalStaticGeometry::Triangle>&,
        const PortalQueryComparisonPolicy::Ray&,const PortalGroupGeometry::Pose&,
        PortalQueryComparisonPolicy::Trace&);
    // Selected saved triangle/value support plane. No native material/face
    // correspondence is inferred; the batch already has uniform attributes.
    bool ResolveValue(const std::vector<PortalStaticGeometry::Triangle>&,unsigned triangle,
        const PortalConvexSweep::Feature&,PortalQueryComparisonPolicy::Trace&,bool& generated);
}
