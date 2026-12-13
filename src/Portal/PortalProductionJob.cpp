#include "PortalProductionJob.h"
#include <cmath>
namespace PortalProductionJob
{
    void Job::Fail(const char* reason)
    {store_.Revoke();values_={};state_=State::Failed;reason_=reason;}
    void Job::Poison()
    {store_.Poison();values_={};state_=State::Poisoned;reason_="restart-required";}
    void Job::Revoke()
    {
        if(state_==State::Poisoned)return;
        if(revision_==UINT64_MAX){Poison();return;}
        ++revision_;store_.Revoke();values_={};side_=0;state_=State::Idle;reason_="revoked";
    }
    bool Job::Begin(const L::Context& context,const PortalSharedCalibration::Pair& pair)
    {
        if(stepping_)return false;
        Revoke();if(state_==State::Poisoned)return false;
        try
        {
            if(!context.thread||!context.version.map||!context.version.pair||context.mapName.empty()||context.mapName.size()>260
                ||pair.version.map!=context.version.map||pair.version.pair!=context.version.pair||pair.mapName!=context.mapName)
            {Fail("calibration-context-mismatch");return false;}
            for(unsigned side=0;side<2;++side)
            {
                const auto& calibration=pair.sides[side];const auto& frame=context.render[side];
                if(calibration.status!=PortalGeometryCalibration::Status::Ready
                    ||calibration.observation.evidence!=PortalGeometryCalibration::Evidence::ApertureOutline
                    ||PortalApertureQuery::Evaluate(calibration.collision,calibration.observation.outline,
                        {calibration.collision.center,calibration.collision.center,{},{}}).state==PortalApertureQuery::State::Unavailable)
                {Fail("calibration-unavailable");return false;}
                for(unsigned a=0;a<3;++a)
                    if(!std::isfinite(frame.center[a])||std::fabs(frame.center[a])>=1e6
                        ||!std::isfinite(frame.angles[a])||std::fabs(frame.angles[a])>=1e6
                        ||float(calibration.render.center[a])!=float(frame.center[a])
                        ||float(calibration.render.angles[a])!=float(frame.angles[a]))
                    {Fail("calibration-pose-mismatch");return false;}
                values_.sides[side].calibration=calibration;
            }
            values_.version=pair.version;values_.mapName=pair.mapName;
            values_.settings={.1,-.01,-.5,500,-.01,1.01,.1};
            ticket_=store_.Begin(context);state_=State::Collecting;reason_="collecting";return true;
        }
        catch(...){Fail("collection-allocation-failed");return false;}
    }
    State Job::Step(const std::function<bool(unsigned,P::Side&)>& collect,const std::function<bool()>& current)
    {
        if(stepping_||state_!=State::Collecting)return state_;
        const auto revision=revision_;stepping_=true;
        struct End { bool& value;~End(){value=false;} } end{stepping_};
        auto same=[&]{return state_==State::Collecting&&revision==revision_;};
        try
        {
            if(!collect||!current||!current()) {if(same())Fail("collection-context-stale");return state_;}
            if(!same())return state_;
            // Local working value survives cancellation without touching a new
            // transaction or holding any borrowed source/native object.
            auto value=values_.sides[side_];const unsigned side=side_;
            const bool complete=collect(side,value);
            if(!same())return state_;
            if(!complete){Fail("side-collection-failed");return state_;}
            const bool live=current();if(!same())return state_;
            if(!live){Fail("collection-context-stale");return state_;}
            values_.sides[side]=std::move(value);++side_;
            if(side_==2)
            {
                if(!store_.Publish(ticket_,values_)){Fail("input-publication-rejected");return state_;}
                values_={};state_=State::Ready;reason_="complete-production-input";
            }
        }
        catch(...){if(same())Fail("collection-callback-exception");}
        return state_;
    }
}
