#pragma once
#include "PortalProductionInput.h"
#include "PortalParticipantQuery.h"
#include "PortalBrushModelCache.h"
#include "PortalStudioLifetime.h"
#include "PortalStudioGeometry.h"

namespace PortalCandidateOrder { struct Observed;struct Local;struct Result;struct ExitRead; }

// One native owner, tied to the source publication AND its actual Build entry.
// Source generation and native publication generation are distinct. This is
// still a STATIC value service; no native trace materialization or physics proxy.
namespace PortalProductionEnvironment
{
    namespace L=PortalProductionInput;namespace E=PortalLocalEnvironment;
    namespace P=PortalParticipant;namespace R=PortalParticipantQuery;
    namespace SG=PortalStudioGeometry;
    namespace O=PortalStaticQueryOwner;namespace S=PortalStaticQuery;namespace C=PortalQueryConsumers;
    struct Binding {S::Version source;P::Binding query;};
    struct StudioTicket {P::Binding query;PortalStudioLifetime::Stamp resource;};
    using CurrentSource=std::function<bool(const L::Lease&)>;
    using Persist=std::function<bool(const Binding&,const E::Snapshot&,const S::Scene&)>;
    class Environment
    {
    public:
        using Opening=PortalProductionSnapshot::Opening;
        explicit Environment(PortalGroupNative::Adapter,Opening opening=Opening::Measured);
        Environment(const Environment&)=delete;
        Environment& operator=(const Environment&)=delete;
        E::Status Select(const L::Lease&,unsigned entry,const CurrentSource&,const Persist&);
        E::Status Retire();
        Binding Bound()const;
        bool Current(const P::Binding&,const CurrentSource&)const;
        // Copy the actual selected entry/exit frames from this owner's lease.
        bool CollisionFrames(const P::Binding&,const CurrentSource&,std::array<S::G::Frame,2>&)const;
        // Observer handles only shared invalidation state, never this Owner.
        // Only the owner can register connected host writers or report a
        // protected read. Background callbacks receive their own Writer value.
        PortalStudioLifetime::Subscription RegisterStudioWriter(PortalStudioLifetime::Boundary boundary)
        {return studio_.Register(boundary);}
        PortalStudioLifetime::ProtectedRead ReportProtectedStudioRead()
        {return studio_.ReportProtectedRead();}
        PortalStudioLifetime::Observer StudioEvents()const{return studio_.Events();}
        StudioTicket AcquireStudioResources(const P::Binding&,const CurrentSource&);
        StudioTicket AcquireStudioRead(const P::Binding&,const CurrentSource&);
        bool HasStudioWork()const;
        bool StudioResourcesCurrent(const StudioTicket&,const CurrentSource&);
        // Raw studio values only. Query queues or reads prepared geometry.
        // The producer re-resolves the entity and model outside command scope.
        SG::Status StudioQuery(const P::Binding&,const CurrentSource&,const SG::Key&,const SG::CurrentModel&,
            const S::G::Pose&,const S::Q::Ray&,S::Q::Word,SG::Hit&);
        // A lost cache binding revokes the pending generation without loading.
        SG::Report PrepareStudio(const P::Binding&,const CurrentSource&,const SG::CurrentModel&,
            PortalStudioCache::Adapter*,PortalStaticNative::Extractor&,const SG::Persist&);
        // Missing inline BSP models are queued by Brush; preparation is an
        // explicit frame job outside command/consumer scopes, under SAME Owner.
        PortalBrushModelCache::Report PrepareBrush(const P::Binding&,const CurrentSource&,const PortalBsp::IMemoryReader&);
        E::ValuePreparation PrepareValues(const P::Binding&,const CurrentSource&,const E::PersistValues&);
        PortalBrushModelCache::Status Brush(const P::Binding&,const CurrentSource&,const PortalBsp::IMemoryReader&,
            std::uintptr_t engine,unsigned index,const S::G::Pose&,const S::Q::Ray&,S::Q::Word,PortalBrushModelQuery::Result&);
        // External engine/filter failure revokes this SAME owner permanently.
        // Native model calls already in progress retain their deferred retirement.
        E::Status ReportNativeFailure();
        bool RestartRequired()const{return restart_;}
        E::Phase CurrentPhase()const{return owner_.CurrentPhase();}
        const E::Report& LastReport()const{return owner_.LastReport();}
        S::Result Static(P::Gate&,const P::Ticket&,const R::Call&,const O::Callbacks&,const CurrentSource&);
        // Offline ordered comparison. No live producer or native result.
        PortalCandidateOrder::Result Ordered(P::Gate&,const P::Ticket&,R::Kind,
            const PortalCandidateOrder::Observed&,const PortalCandidateOrder::Local&,const CurrentSource&,
            const PortalCandidateOrder::ExitRead* =nullptr);
        C::Result Ground(P::Gate&,const P::Ticket&,const R::Call&,const O::Callbacks&,const C::GroundInput&,const CurrentSource&);
        C::Result Position(P::Gate&,const P::Ticket&,const R::Call&,const O::Callbacks&,const C::Sweep&,
            const std::function<bool(S::Q::Word&)>& mask,const std::function<bool(S::Q::Word,S::Q::Word&)>& handle,const CurrentSource&);
    private:
        bool OnThread()const;
        O::Callbacks Guard(const R::Call&,const O::Callbacks&,const CurrentSource&);
        void CheckFailure();
        const std::thread::id thread_;
        const Opening opening_;
        O::Owner owner_;
        PortalBrushModelCache::Cache brushes_;
        PortalStudioLifetime::Lifetime studio_;
        std::shared_ptr<SG::Store> studioGeometry_;
        L::Lease input_;
        Binding binding_;
        bool active_=false,restart_=false,selecting_=false;
        unsigned calls_=0;
        std::uint64_t revision_=0;
    };
}
