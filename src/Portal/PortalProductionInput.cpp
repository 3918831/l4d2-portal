#include "PortalProductionInput.h"
#include <cmath>

namespace PortalProductionInput
{
    struct Identity {};
    namespace
    {
        bool Same(PortalStaticQuery::Version a,PortalStaticQuery::Version b){return a.map==b.map&&a.pair==b.pair;}
        bool Same(const PortalGroupGeometry::Frame& a,const PortalGroupGeometry::Frame& b)
        {for(unsigned i=0;i<3;++i)if(a.center[i]!=b.center[i]||a.angles[i]!=b.angles[i])return false;return true;}
        bool SamePlacement(const PortalGroupGeometry::Frame& calibrated,const PortalGroupGeometry::Frame& observed)
        {
            // SharedCalibration subtracts/adds the render offset in doubles;
            // PortalInfo's actual position and angles are float Vector/QAngle.
            // Compare those exact representable values, not a collision epsilon.
            for(unsigned i=0;i<3;++i)
                if(float(calibrated.center[i])!=float(observed.center[i])||float(calibrated.angles[i])!=float(observed.angles[i]))return false;
            return true;
        }
        bool Valid(const Context& c)
        {
            if(!c.version.map||!c.version.pair||!c.thread||c.mapName.empty()||c.mapName.size()>260)return false;
            for(const auto& f:c.render)for(unsigned i=0;i<3;++i)
                if(!std::isfinite(f.center[i])||!std::isfinite(f.angles[i])||std::fabs(f.center[i])>=1e6||std::fabs(f.angles[i])>=1e6)return false;
            return true;
        }
        bool Same(const Context& a,const Context& b)
        {return Valid(b)&&Same(a.version,b.version)&&a.mapName==b.mapName&&a.thread==b.thread&&Same(a.render[0],b.render[0])&&Same(a.render[1],b.render[1]);}
        bool Matches(const P::Input& input,const Context& c)
        {
            if(!Same(input.version,c.version)||input.mapName!=c.mapName)return false;
            for(unsigned side=0;side<2;++side)
            {
                const auto& s=input.sides[side];const auto& cal=s.calibration;
                if(s.coverage.completeKinds!=PortalStaticQuery::All||cal.status!=PortalGeometryCalibration::Status::Ready
                    ||cal.observation.evidence!=PortalGeometryCalibration::Evidence::ApertureOutline
                    ||!SamePlacement(cal.render,c.render[side])||!s.generated.complete||s.generated.name.empty())return false;
                if(PortalApertureQuery::Evaluate(cal.collision,cal.observation.outline,
                    {cal.collision.center,cal.collision.center,{},{}}).state==PortalApertureQuery::State::Unavailable)return false;
            }
            return true;
        }
    }
    Store::Store():identity_(std::make_shared<const Identity>()){}
    bool Store::Advance() noexcept
    {
        input_.reset();collecting_=false;
        if(revision_==UINT64_MAX){poisoned_=true;return false;}
        ++revision_;return !poisoned_;
    }
    Ticket Store::Begin(const Context& context) noexcept
    {
        try
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if(!Advance()||!Valid(context))return {};
            mapName_=context.mapName;context_=context;context_.mapName=mapName_;
            collecting_=true;Ticket t;t.identity_=identity_;t.revision_=revision_;return t;
        }
        catch(...){return {};}
    }
    bool Store::Publish(const Ticket& ticket,const P::Input& input) noexcept
    {
        try
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if(poisoned_||!collecting_||ticket.identity_.lock()!=identity_||ticket.revision_!=revision_||!Matches(input,context_))return false;
            input_=std::make_shared<const P::Input>(input);collecting_=false;return true;
        }
        catch(...){return false;}
    }
    Lease Store::Acquire()const noexcept
    {
        std::lock_guard<std::mutex> lock(mutex_);Lease lease;
        if(!poisoned_&&!collecting_&&input_){lease.input_=input_;lease.identity_=identity_;lease.revision_=revision_;}
        return lease;
    }
    bool Store::Current(const Lease& lease,const Context& observed)const noexcept
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return !poisoned_&&!collecting_&&input_&&lease.input_==input_&&lease.identity_.lock()==identity_
            &&lease.revision_==revision_&&Same(context_,observed);
    }
    void Store::Revoke() noexcept{std::lock_guard<std::mutex> lock(mutex_);Advance();}
    void Store::Poison() noexcept{std::lock_guard<std::mutex> lock(mutex_);poisoned_=true;Advance();}
}
