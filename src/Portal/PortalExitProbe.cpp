#include "PortalExitProbe.h"
#include <cmath>

namespace PortalExitProbe
{
    namespace
    {
        using G::V;
        V Read(const float* v){return {v[0],v[1],v[2]};}
        void Write(float* v,V p){for(unsigned i=0;i<3;++i)v[i]=static_cast<float>(p[i]);}
        V Forward(const G::Frame& f){return G::Apply(G::Rotation(f.angles),{1,0,0});}
        bool Upright(const G::Frame& f)
        {
            for(unsigned i=0;i<3;++i)
                if(!std::isfinite(f.center[i])||!std::isfinite(f.angles[i]))return false;
            return std::fabs(f.angles.x)<.001&&std::fabs(f.angles.z)<.001
                &&std::fabs(std::remainder(f.angles.y,90.))<.001;
        }
        Q::Ray Through(const Q::Ray& ray,const G::Pose& pose)
        {
            auto r=ray;
            Write(r.start,G::Add(G::Apply(pose.rotation,Read(ray.start)),pose.origin));
            Write(r.delta,G::Apply(pose.rotation,Read(ray.delta)));
            return r;
        }
    }
    bool Supported(const G::Frame& entry,const G::Frame& exit)
    {
        const auto delta=G::Add(entry.center,G::Scale(exit.center,-1));
        return Upright(entry)&&Upright(exit)&&G::Dot(delta,delta)>=128.*128.;
    }
    Site Select(const G::Frame& entry,const G::Frame& exit,const Q::Ray& ray,Sample& out,
        bool allowCrouch,double sideLimit,bool airborne,double maxDepth)
    {
        // Quarter turns preserve the shape and offset of this axis-aligned box.
        if(!Supported(entry,exit)||ray.axis||ray.isRay||!ray.swept
            ||ray.extents[0]!=16||ray.extents[1]!=16
            ||(ray.extents[2]!=35.5f&&!(allowCrouch&&ray.extents[2]==27.5f))
            ||ray.offset[0]!=0||ray.offset[1]!=0||ray.offset[2]!=-ray.extents[2]
            ||(!airborne&&ray.delta[2]!=0))return Site::Other;
        const auto start=Read(ray.start),travel=Read(ray.delta);
        for(unsigned i=0;i<3;++i)
            if(!std::isfinite(start[i])||!std::isfinite(travel[i]))return Site::Other;
        const auto forward=Forward(entry);
        const auto rel=G::Add(start,G::Scale(entry.center,-1));
        const double depth=G::Dot(rel,forward),advance=-G::Dot(travel,forward);
        const double offset=G::Dot(rel,G::Cross({0,0,1},forward));
        if(advance>.03&&depth>=15&&depth<=maxDepth&&depth-advance<=16.25
            &&std::fabs(offset)<=sideLimit&&std::fabs(rel.z)<=32)
        {
            const auto through=G::Link(exit,entry);
            out.exitStep=Through(ray,through);
            out.localLane=ray;
            V center=entry.center;center.z=start.z;
            Write(out.localLane.start,G::Add(center,G::Scale(forward,16)));
            Write(out.localLane.delta,G::Scale(forward,-(16+kReach)));
            out.exitLane=Through(out.localLane,through);
            return Site::Entrance;
        }
        const auto other=G::Add(start,G::Scale(exit.center,-1));
        const auto direction=Forward(exit);
        const auto distance=G::Dot(other,direction);
        if(distance>=15&&distance<=160&&std::fabs(other.z)<=32
            &&std::fabs(G::Dot(other,G::Cross({0,0,1},direction)))<=40
            &&G::Dot(travel,direction)<-.03)return Site::Control;
        return Site::Other;
    }
    Observation Compare(bool ready,const Q::Trace& s,const Q::Trace& e,bool sameControl)
    {
        if(!ready||!(s.fraction>=0&&s.fraction<=1)||!(e.fraction>=0&&e.fraction<=1))
            return Observation::Unavailable;
        if(s.startsolid||s.allsolid||e.startsolid||e.allsolid)return Observation::Overlap;
        if(s.fraction<1&&s.fraction<=e.fraction)return Observation::StaticFirst;
        if(e.fraction==1)return e.entity?Observation::Unavailable:Observation::NoHit;
        if(!e.entity)return Observation::Unavailable;
        return sameControl?Observation::Matched:Observation::Unmatched;
    }
    const char* Name(Observation o)
    {
        switch(o)
        {
        case Observation::NoHit:return "no-hit-observed";
        case Observation::Matched:return "earlier-same-control";
        case Observation::Unmatched:return "earlier-no-matching-control";
        case Observation::StaticFirst:return "static-first-or-tie";
        case Observation::Overlap:return "initial-overlap";
        default:return "unavailable";
        }
    }
}
