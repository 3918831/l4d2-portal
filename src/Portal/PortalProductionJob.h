#pragma once
#include "PortalProductionInput.h"
#include "PortalSharedCalibration.h"
#include <functional>

// A map/portal-generation collection transaction. Native sources are borrowed
// synchronously by Step, never retained between frames. Publication is atomic
// across both sides; this class owns values, not query models or physics objects.
namespace PortalProductionJob
{
    namespace P=PortalProductionSnapshot; namespace L=PortalProductionInput;
    enum class State { Idle,Collecting,Ready,Failed,Poisoned };
    class Job
    {
    public:
        // The caller serializes access on the source/game thread. Reentrant
        // Revoke/Poison cancels the current step; nested Begin/Step does no work.
        bool Begin(const L::Context&,const PortalSharedCalibration::Pair&);
        State Step(const std::function<bool(unsigned,P::Side&)>& collect,
            const std::function<bool()>& current);
        void Revoke();
        void Poison();
        State Phase()const{return state_;}
        const char* Reason()const{return reason_;}
        L::Lease Acquire()const{return store_.Acquire();}
        bool Current(const L::Lease& lease,const L::Context& context)const{return store_.Current(lease,context);}
    private:
        void Fail(const char*);
        L::Store store_;
        L::Ticket ticket_;
        P::Input values_;
        State state_=State::Idle;
        const char* reason_="idle";
        std::uint64_t revision_=0;
        unsigned side_=0;
        bool stepping_=false;
    };
}
