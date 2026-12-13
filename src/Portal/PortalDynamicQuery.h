#pragma once
#include "PortalStaticQuery.h"
#include <functional>

// Synchronous value composition, not a native trace or movement permission.
// The native provider must implement original filtering and every admitted
// collision type; unsupported data never means an empty dynamic scene.
namespace PortalDynamicQuery
{
    namespace S=PortalStaticQuery; namespace Q=S::Q; namespace G=S::G; namespace P=S::P;
    struct Identity
    {
        std::uint64_t map=0;
        Q::Word handle=UINT32_MAX; // full packed handle, including serial; zero is valid
        P::Domain domain=P::Domain::Client;
    };
    struct Entity
    {
        Identity identity;
        // Provider-owned call-local token. Never dereferenced or returned here.
        std::uintptr_t token=0;
        // The native provider compares this stamp after partition traversal.
        Q::Word primary=0;
    };
    struct Context
    {
        S::Version version;
        std::array<G::Frame,2> collision; // 0=current entry, 1=linked exit
        unsigned entityLimit=1024; // total enumeration visits, including duplicates
    };
    struct Box { PortalStaticGeometry::Box bounds;G::Pose pose; };
    // Recenter a rigid box without losing any corner. Native OBB adapters can
    // then use symmetric bounds even when the original BBox has mins.z=0.
    bool CenterBox(const Box&,Box&);
    // Geometry only: full world-axis hull against a rigid box, with normalized
    // SAT axes and host BBox overlap/left-fraction semantics. No entity, surface
    // or mask attribution; those remain the native provider's responsibility.
    // False leaves output unchanged; true includes a valid geometric miss.
    bool TraceBoxGeometry(const Box&,const Q::Ray&,Q::Trace&);
    // Conservative source-space broadphase of the ORIGINAL full swept hull.
    // This box is for enumeration only; it must not replace the narrow-phase hull.
    bool SweepBounds(const Q::Ray&,const G::Pose& queryToSource,PortalStaticGeometry::Box&);
    struct BspEvidence
    {
        bool adapted=false,generatedSurface=false;
        int contentsBrush=-1,contactBrush=-1;
        unsigned contactKind=0;
    };
    struct StudioEvidence
    {
        bool adapted=false;
        unsigned piece=UINT32_MAX;
        Q::Word rawContents=0;
        std::uint16_t handle=0xffff;
        std::uint64_t resource=0;
        G::Pose pose;
    };
    struct Hit {Q::Trace trace;std::string surfaceName;BspEvidence bsp;bool rootBox=false;S::ValueEvidence value;StudioEvidence studio;};
    // Shared by the ordinary value query and the independent order replay.
    // Merge operates on validated hits in one ray space. Finish only once.
    namespace Composition
    {
        bool Valid(const Q::Ray&);
        bool Valid(const Hit&);
        bool Merge(const Hit&,Hit& winner);
        void Finish(const Q::Ray&,Q::Trace&);
    }
    enum class Enumeration { Complete,Stopped,Unavailable };
    enum class Validity {Current,StaleContext,StaleEntity};
    using Visitor=std::function<bool(const Entity&)>;
    class Backend
    {
    public:
        virtual ~Backend()=default;
        // Includes owner thread, command qualification, current source/entry and
        // native lifetime. The identity overload also re-resolves the full handle.
        virtual bool Current(S::Version) const=0;
        virtual bool Current(const Entity&) const=0;
        // One synchronous check for both predicates. A backend that already
        // checks the context with the entity can share that work here only.
        virtual Validity Check(S::Version version,const Entity& entity) const
        {
            if(!Current(version))return Validity::StaleContext;
            return Current(entity)?Validity::Current:Validity::StaleEntity;
        }
        virtual S::Result Static(const S::Request&)=0;
        // Dynamic partition only: no static props, triggers or world. Complete
        // certifies the domain's full inventory, not just a nonempty result.
        // The visitor and all borrowed objects must expire before return.
        // Query revalidates context before consuming Enumerate's result and
        // context + identity before consuming either Filter or Clip's result.
        virtual Enumeration Enumerate(unsigned side,P::Domain,const PortalStaticGeometry::Box&,const Visitor&)=0;
        virtual S::Filter Filter(const Entity&,Q::Word originalMask)=0;
        // Clip must preserve actual collision dispatch, contents and surface.
        // Geometry is transformed INTO query space; original ray stays intact.
        // It returns false for unsupported custom/hitbox/BSP/etc. paths.
        // trace.surface must be zero with a copied surfaceName for hits.
        virtual bool Clip(const Entity&,const Q::Ray&,Q::Word,const G::Pose& modelToQuery,Hit&)=0;
    };
    enum class Status {Unavailable,Invalid,Stale,CompleteValue};
    enum class Source {None,Static,Dynamic};
    struct Result
    {
        Status status=Status::Unavailable;
        const char* reason="unavailable";
        Q::Trace trace;
        std::string surfaceName;
        BspEvidence bsp; // provenance of the selected hit, never a native face claim
        bool rootBox=false; // parent-oriented BBox geometry with original common-space hull
        Source source=Source::None;
        unsigned staticItem=UINT32_MAX,side=UINT32_MAX;
        Identity entity; // value attribution only, never authorizes a later use
        unsigned staticQueries=0,candidates=0,filters=0,clips=0;
        bool remoteRelevant=false;
        S::ValueEvidence value;
        unsigned staticValueQueries=0;
        StudioEvidence studio;
    };
    Result Query(const Context&,const S::Request&,Backend&);
}
