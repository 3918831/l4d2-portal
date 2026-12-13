#pragma once
#include "PortalConvexSweep.h"
#include "PortalMemoryReader.h"
#include "PortalStaticQuery.h"
#include <functional>

// Loaded PE32 BSP memory only, through the verified frozen-layout reader.
// Evidence and limits: task4-brush-surface-contract.zh-CN.md.
namespace PortalBrushMetadata
{
    namespace G=PortalGroupGeometry;
    namespace Q=PortalQueryComparisonPolicy;
    namespace S=PortalStaticQuery;
    struct Face
    {
        G::Plane plane;
        std::uint16_t index=0xffff;
        bool bevel=false;
        S::Surface surface;
    };
    struct Brush
    {
        bool complete=false;
        const char* reason="not-read";
        std::uint64_t map=0;
        unsigned index=UINT32_MAX;
        Q::Word contents=0;
        std::vector<Face> faces;
    };
    // Copy this anchor from the current verified BSP snapshot. Kept separate
    // from the legacy BSP mutation facade and its process-global instance.
    struct Map { std::uintptr_t base=0; std::uint64_t generation=0; bool ready=false; };
    // Last attempted source face, even when the all-or-nothing result refuses.
    // Diagnostic values only: never a partially publishable Brush.
    struct ReadDiagnostics
    {
        unsigned face=UINT32_MAX,index=UINT32_MAX;
        std::uint64_t address=0;
        std::uint32_t nameAddress=0;
        std::uint16_t props=0,flags=0;
        bool surfaceRead=false,nameRead=false;
        std::string name;
    };
    // Call on the map owner thread after frozen-module validation. current()
    // must cover that same map identity/lifetime; rereads are not a thread lock.
    Brush Read(const PortalBsp::IMemoryReader&,Map,
        const Q::GeometrySnapshot&,const std::function<bool()>& current,ReadDiagnostics* diagnostics=nullptr);
    // Bind derived pieces from ONE brush. Generated faces require an explicit
    // known surface. Failure leaves item untouched. No saved pointer escapes.
    bool Bind(const Brush&,const std::vector<G::Piece>&,const S::Surface* generated,S::Item&);
    bool ValidBinding(const std::vector<G::Piece>&,const S::Item&,std::uint64_t map);
    // Conservative attribution only; never changes the native geometry result.
    unsigned Resolve(const std::vector<G::Piece>&,const S::Item&,const Q::Ray&,
        const G::Pose& modelToQuery,const Q::Trace&);
    // Same attribution, plus the unique source face's query-space plane.
    // Failure leaves trace untouched; fractions/endpoints remain native values.
    unsigned ResolveTrace(const std::vector<G::Piece>&,const S::Item&,const Q::Ray&,
        const G::Pose& modelToQuery,Q::Trace&);
    // Selected saved piece only. An unmatched axis/overlap inherits its first
    // SAVED face and sets generated; no native compiled face is inferred.
    unsigned ResolveValue(const std::vector<G::Piece>&,const S::Item&,const Q::Ray&,
        const G::Pose&,unsigned piece,const PortalConvexSweep::Feature&,Q::Trace&,bool& generated);
    // Conservative guard for a native MISS: a swept center segment intersecting
    // the source convex also requires any enclosing hull to intersect it. This
    // lower bound is NOT a replacement for the original full-hull native trace,
    // and does not detect every possible grazing-hull discrepancy.
    bool CenterSegmentMayIntersect(const std::vector<G::Piece>&,const Q::Ray&,const G::Pose&);
}
