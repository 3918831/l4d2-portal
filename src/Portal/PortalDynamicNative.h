#pragma once
#include "PortalDynamicQuery.h"
#include "PortalStudioCache.h"
#include "PortalMemoryReader.h"
#include "PortalBrushModelQuery.h"
#include <thread>
namespace PortalStudioGeometry {struct Hit;}

// Narrow x86 engine calls only. This does not establish entity lifetime or
// complete dynamic coverage. The caller must hold a valid same-thread borrow
// and match the frozen module identity before Bind (dynamic evidence map).
namespace PortalDynamicNative
{
    namespace D=PortalDynamicQuery;namespace Q=D::Q;namespace P=D::P;
    enum class Partition { Unknown,Client,Server };
    struct Endpoints
    {
        void* engine=nullptr;void* enumerateBox=nullptr;void* clipRay=nullptr;void* clipVPhysics=nullptr;void* clipBsp=nullptr;
        Partition partition=Partition::Unknown; // explicit test endpoints must identify their role
    };
    // Synchronous comparison only. No address in this record is dereferenced
    // or retained after the enclosing provider query.
    struct StudioObservation
    {
        std::uintptr_t table=0,slots[19]{},model=0;
        int flags=0;
        std::uint16_t studio=0xffff;
        Q::Vec origin{},angles{};
    };
    struct StudioValues
    {
        // Legacy eligibility and the same resource ticket must remain valid
        // through outer attribution, cache cleanup and final result handoff.
        std::function<bool()> legacyCurrent;
        std::function<bool(std::uint16_t,const D::G::Pose&,const Q::Ray&,Q::Word,PortalStudioGeometry::Hit&)> query;
        StudioObservation* observation=nullptr;
    };
    struct BrushValues
    {
        // Synchronous SAME-Owner lookup/query only; never prepare in Clip.
        std::function<bool(unsigned,const D::G::Pose&,const Q::Ray&,Q::Word,PortalBrushModelQuery::Result&)> query;
        std::function<bool()> current;
    };
    class Adapter
    {
    public:
        Adapter()=default;
        // Explicit endpoints allow isolated controlled ABI replay. Production
        // uses Bind, which checks the frozen domain-specific virtual entries.
        explicit Adapter(Endpoints calls,PortalStudioCache::Endpoints cache={}):calls_(calls),studio_(cache){}
        Adapter(const Adapter&)=delete;Adapter& operator=(const Adapter&)=delete;
        bool Bind(void* engine,std::uintptr_t module,P::Domain);
        // For simultaneous local-listen comparisons. Each successful or
        // destructive failed rebind invalidates a previous comparison.
        bool PairedWith(const Adapter& server,std::uintptr_t module)const;
        std::uint64_t Revision()const{return revision_;}
        bool BindStudioCache(std::uintptr_t engineModule,std::uintptr_t cacheModule);
        PortalStudioCache::Adapter* PreparationCache(std::uintptr_t engineModule,std::uintptr_t cacheModule);
        bool StudioModelCurrent(void* collider,void* entity,std::uint16_t studio,const StudioObservation* expected=nullptr);
        D::Enumeration Enumerate(const Q::Vec& mins,const Q::Vec& maxs,
            const std::function<bool(std::uintptr_t)>& visitor);
        bool Clip(const Q::Ray&,Q::Word mask,void* borrowedCollideable,D::Hit&);
        // Ordinary BBox or OBB, with centered rigid-box geometry supplied by a
        // call-local custom collider (native OBB tolerance is not reliable).
        // The original
        // full world-axis ray/hull is unchanged. Other solid/custom/hitbox/root
        // paths are unavailable; Source/identity lifetime stays with Provider.
        bool ClipTransformedBox(const Q::Ray&,Q::Word mask,void* borrowedCollideable,
            const D::G::Pose& sourceToQuery,D::Hit&);
        // Ordinary solid6 with no model: borrow its PhysicsObject/Collide only
        // for this call. Studio has a separate cache-scoped path below.
        bool ClipTransformedPhysical(const Q::Ray&,Q::Word mask,void* borrowedCollideable,
            const D::G::Pose& sourceToQuery,D::Hit&);
        // Ordinary studio solid6: retain native per-convex contents, metadata
        // and Physics2 dispatch inside a synchronous reference/frame lock.
        bool ClipTransformedStudio(const Q::Ray&,Q::Word mask,void* borrowedCollideable,
            const D::G::Pose& sourceToQuery,D::Hit&,const StudioValues& = {});
        // Brush solid1/6 zero-volume points use BSP; ordinary solid6 hulls use
        // physics. Non-root solid1 hulls/tiny nonzero rays require the SAME
        // Owner's prepared BSP values, through the outer native attribution.
        // Root flags have no geometry effect on the BSP point body; root HULL
        // and original custom callbacks remain separate unsupported paths.
        // Same current map/thread borrow as Provider. Missing physical hull
        // resources never fall through to transformed-BSP hull semantics.
        bool ClipTransformedBrush(const Q::Ray&,Q::Word mask,void* borrowedCollideable,
            const D::G::Pose& sourceToQuery,std::uintptr_t engineModule,const PortalBsp::IMemoryReader&,D::Hit&,const BrushValues& = {});
        bool ClipTransformed(const Q::Ray&,Q::Word mask,void* borrowedCollideable,
            const D::G::Pose& sourceToQuery,D::Hit&,std::uintptr_t engineModule=0,const PortalBsp::IMemoryReader* memory=nullptr,
            const BrushValues& = {},const StudioValues& = {});
        // Original ITraceFilter, borrowed only inside its native caller scope.
        // These methods do not retain it or certify its caller lifetime. The
        // Backend must check Source/Ticket/entities before AND after callbacks.
        // Null matches the engine's HitAll default; null entity is invalid.
        bool FilterType(void* borrowedFilter,D::S::TraceType&);
        D::S::Filter ShouldHit(void* borrowedFilter,void* borrowedEntity,Q::Word mask);
        bool Faulted() const{return fault_;}
        bool StudioReferenceHeld()const{return studio_.HoldsReference();}
        bool StudioLockHeld()const{return studio_.HoldsLock();}
        bool StudioOwnershipUncertain()const{return studio_.Uncertain();}
        const char* Reason() const{return reason_;}
    private:
        bool Ready() const;
        bool StudioBindingCurrent()const;
        bool WithStudioModel(std::uint16_t handle,Q::Word mask,
            const std::function<PortalStudioCache::Use(const PortalStudioCache::Header&,D::Hit&)>&,D::Hit&,
            const std::function<bool()>& current={});
        Endpoints calls_;
        std::uintptr_t boundModule_=0;
        std::uint64_t revision_=1;
        PortalStudioCache::Adapter studio_;
        std::uintptr_t studioEngine_=0,studioObject_=0;
        std::thread::id thread_=std::this_thread::get_id();
        unsigned depth_=0;
        bool fault_=false;
        const char* reason_="not-bound";
    };
}
