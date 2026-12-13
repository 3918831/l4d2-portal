#pragma once
#include "PortalLocalEnvironment.h"
#include "PortalStaticQuery.h"

namespace PortalStaticQueryOwner
{
    namespace E=PortalLocalEnvironment;
    namespace S=PortalStaticQuery;
    struct Callbacks
    {
        std::function<S::Filter(const S::Item&,S::Q::Word)> prop;
        // Optional fallback for unbound fixtures/other sources. Source-backed
        // brush face maps use the owner resolver and cannot be overridden here.
        std::function<unsigned(const S::Item&,const S::Q::Trace&)> surface;
        // Optional synchronous caller-lifetime check, including after callbacks.
        // It grants no native ownership and is never retained by the owner.
        std::function<bool()> current;
        S::Parts parts; // mutually exclusive with prop filtering
        S::LinkedParts linked; // mutually exclusive with both single-side callbacks
    };
    class Owner
    {
    public:
        explicit Owner(PortalGroupNative::Adapter native):environment_(native){}
        // Both immutable copies are persisted together before native Build.
        // Inputs use their side's world space (identity pose, querySpace=false).
        // Remote static models are baked into entry space before persistence
        // and native Build. Callers cannot pass an already-baked scene twice.
        E::Status Prepare(const E::Snapshot&,const S::Scene&,
            const std::function<bool(const E::Snapshot&,const S::Scene&)>& persist);
        E::Status Publish(E::Version version){return environment_.Publish(version);}
        E::Status Retire();
        E::ValuePreparation PrepareValueNext(E::Version version,const std::function<bool()>& current,const E::PersistValues& persist)
        {return environment_.PrepareValueNext(version,current,persist);}
        S::Result Query(const S::Request&,const Callbacks& = {});
        bool Current(S::Version) const;
        const E::Report& LastReport()const{return environment_.LastReport();}
        E::Phase CurrentPhase()const{return environment_.CurrentPhase();}
    private:
        E::Environment environment_;
        std::shared_ptr<const S::Scene> scene_;
    };
}
