#pragma once
#include "PortalBrushModelSnapshot.h"
#include "PortalConvexSweep.h"

// Model-local immutable preparation and common-space BSP VALUE queries.
// No native pointers/calls, Owner, map locking or runtime query authorization.
namespace PortalBrushModelQuery
{
    namespace M=PortalBrushModelSnapshot;namespace G=M::G;
    namespace Q=PortalQueryComparisonPolicy;namespace S=PortalStaticQuery;
    namespace C=PortalConvexSweep;
    struct Limits {unsigned work=65536,brushes=2048,axes=262144;};
    struct Result
    {
        Q::Trace trace;S::Surface surface{true,"**empty**",0,0,0};
        int contentsBrush=-1,contactBrush=-1;C::Feature contact;
        bool generatedSurface=false;
        unsigned leafVisits=0,brushTests=0,axes=0;
    };
    class Model
    {
        struct Node {G::Plane plane;std::int32_t children[2]{};};
        struct Brush
        {
            C::Shape shape;std::vector<PortalBrushMetadata::Face> faces;
            Q::Word contents=0;int source=-1;bool box=false,empty=false;
        };
        std::uint64_t map_=0;unsigned index_=0;std::int32_t head_=0;
        std::vector<Node> nodes_;std::vector<M::Leaf> leaves_;std::vector<Brush> brushes_;
        friend bool Prepare(const M::Snapshot&,Model&);
        friend bool Query(const Model&,const G::Pose&,const Q::Ray&,Q::Word,Result&,Limits);
    public:
        std::uint64_t Map()const{return map_;}
        unsigned ModelIndex()const{return index_;}
    };
    // Raw face metadata is authoritative; prepared topology is reconstructed
    // once here, never per Query. Failure preserves an existing output Model.
    bool Prepare(const M::Snapshot&,Model&);
    // Full world-axis volume, including tiny extents carrying a point flag.
    // Only exact zero extents use real-face point clipping and overlap chaining.
    // Original ray unchanged.
    // Source leaf/brush order, mask, stationary fallback and endpoint semantics
    // retained; budgets refuse without partial publication (not time limits).
    // Surface/entity pointers remain zero. Real faces use copied metadata;
    // generated axes explicitly inherit the FIRST SAVED face's known surface,
    // an adapted source-style bevel rule, NOT a native face-attribution claim.
    // Plane normal/distance/type/signs are common-space values, not original
    // model-local native plane metadata. Native identity/lifetime is caller work.
    bool Query(const Model&,const G::Pose&,const Q::Ray&,Q::Word mask,Result&,Limits = {});
}
