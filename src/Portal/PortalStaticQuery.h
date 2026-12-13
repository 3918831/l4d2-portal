#pragma once
#include "PortalApertureQuery.h"
#include "PortalStaticGeometry.h"
#include "PortalStaticMetadata.h"
#include <functional>

// Complete STATIC result coordination. No dynamic entity trace, native pointer
// publication, player state write, or inferred geometry/asset completeness.
namespace PortalStaticQuery
{
    namespace G=PortalGroupGeometry;
    namespace Q=PortalQueryComparisonPolicy;
    namespace P=PortalStaticMetadata;
    struct Version { std::uint64_t map=0,pair=0; };
    enum class Kind { Brush,Prop,Displacement,Guide };
    enum class TraceType { Everything,WorldOnly,EntitiesOnly,FilterProps };
    enum CoverageKind:unsigned { Brushes=1,Props=2,Displacements=4,All=7 };
    struct Surface
    {
        bool complete=false;
        std::string name;
        std::uint16_t props=0,flags=0,displacement=0;
    };
    // csurface_t stores a signed short. The frozen engine preserves -1 when
    // GetSurfaceIndex cannot resolve a brush material; keep the exact bits,
    // not an invented index 0. Other negative values remain unsupported.
    inline bool ValidBrushSurfaceBits(std::uint16_t props)
    {return props<=INT16_MAX||props==UINT16_MAX;}
    struct Item
    {
        unsigned model=UINT32_MAX;
        G::Group group=G::World;
        Kind kind=Kind::Brush;
        unsigned sourceIndex=UINT32_MAX;
        bool contentsKnown=false;
        Q::Word contents=0;
        // Without a face map, one entry means a uniform surface. Otherwise the
        // backend identifies the source/generated face; no bevel guessing.
        std::vector<Surface> surfaces;
        struct Face { unsigned surface=UINT32_MAX; bool bevel=false; };
        // Optional source-backed per-piece/per-plane mapping. When present,
        // even a one-surface pool requires a resolved face (no overlap guess).
        std::uint64_t surfaceMap=0;
        std::vector<std::vector<Face>> faces;
        // Set by preparation after baking a remote model into entry world.
        // Coverage still belongs to the collected source-side region.
        bool querySpace=false;
        bool rayEnabled=true,hullEnabled=true; // independent displacement flags
    };
    struct Coverage
    {
        unsigned completeKinds=0;
        PortalStaticGeometry::Box bounds;
    };
    // Original source-space coverage survives complete removal. A missing
    // lookup cannot be interpreted as a clear path through a clipped prop.
    struct PropRecord
    {
        unsigned sourceIndex=UINT32_MAX,item=UINT32_MAX,inputPieces=0,outputPieces=0;
        PortalStaticGeometry::Box bounds;
    };
    struct Scene
    {
        Version version;
        bool calibrated=false;
        // Entry at 0, linked exit at 1; models use their own side's WORLD space.
        std::array<G::Frame,2> collision;
        std::array<PortalApertureQuery::Aperture,2> aperture;
        std::array<Coverage,2> coverage;
        std::vector<Item> items; // exactly one full-hull Hole model is required
        std::array<std::vector<PropRecord>,2> props;
    };
    struct Request
    {
        Version version;
        P::Domain domain=P::Domain::Client;
        P::WorldBinding world;
        TraceType type=TraceType::Everything;
        Q::Word mask=0;
        Q::Ray ray;
    };
    struct ValueEvidence
    {
        bool adapted=false,generatedSurface=false;
        unsigned model=UINT32_MAX,piece=UINT32_MAX,featureKind=0;
        bool triangles=false; // piece is an INPUT triangle index when true
    };
    struct Hit { Q::Trace trace; unsigned surface=UINT32_MAX; ValueEvidence value; };
    enum class Filter { Allow,Deny,Unavailable };
    class Backend
    {
    public:
        virtual ~Backend()=default;
        virtual bool Current(Version) const=0;
        // modelToQuery is identity for local models; linked-world-to-entry-world
        // for remote models. Keep the ORIGINAL world-axis ray/hull unchanged.
        virtual bool Trace(const Item&,const Q::Ray&,const G::Pose& modelToQuery,Hit&)=0;
        virtual Filter FilterProp(const Item&,Q::Word mask)=0;
    };
    enum class Status { Unavailable,Invalid,Stale,CompleteStatic,PartsVisited };
    struct Result
    {
        Status status=Status::Unavailable;
        const char* reason="unavailable";
        Q::Trace trace;
        std::string surfaceName; // trace.surface is never a saved/game pointer
        unsigned selected=UINT32_MAX,queries=0;
        bool remoteRelevant=false;
        ValueEvidence value; // selected saved-vertex result; no native face claim
        unsigned valueQueries=0;
    };
    // Caller must hold native owner lifetime and immutable scene for the call.
    // Backend current-version checks also catch invalidation during a callback.
    // Consumers MUST check status; Unavailable never authorizes a clear trace.
    bool ValidScene(const Scene&);
    Result Query(const Scene&,const Request&,Backend&);

    // Synchronous ordered comparison only. The world/guide result cannot
    // stand in for a complete static query. ReadProp takes a record ordinal,
    // expires with the visitor, and never invokes the original filter.
    struct Part { Q::Trace trace;std::string surfaceName;ValueEvidence value;unsigned side=UINT32_MAX; };
    using ReadProp=std::function<bool(unsigned,Part&)>;
    using Parts=std::function<bool(const Part&,const std::vector<PropRecord>&,const ReadProp&)>;
    Result VisitParts(const Scene&,const Request&,Backend&,const Parts&);
    // Side 0 is the selected entrance, 1 is its linked exit. Both reads
    // use the unmodified hull in entry space and share one read lifetime.
    using SideProp=std::function<bool(unsigned,unsigned,Part&)>;
    using LinkedParts=std::function<bool(const Part&,const std::array<G::Frame,2>&,
        const std::array<std::vector<PropRecord>,2>&,const SideProp&)>;
    Result VisitLinkedParts(const Scene&,const Request&,Backend&,const LinkedParts&);
}
