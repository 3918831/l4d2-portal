#include "PortalEntryTrial.h"
#include "PortalExitProbe.h"
#include <cmath>

namespace PortalEntryTrial
{
    namespace
    {
        void SetFrame(Lane& lane,const G::Frame& frame,float floor)
        {
            lane.entry=frame;lane.floor=floor;
            const auto n=G::Apply(G::Rotation(frame.angles),{1,0,0});
            lane.axis=std::fabs(n.x)>.5?0:1;lane.sign=n[lane.axis]>0?1.f:-1.f;
        }
        void Corridor(const G::Frame& frame,float floor,float from,float to,Q::Ray& r)
        {
            const auto n=G::Apply(G::Rotation(frame.angles),{1,0,0});
            const unsigned axis=std::fabs(n.x)>.5?0:1;
            const float sign=n[axis]>0?1.f:-1.f;
            r={};
            r.start[0]=float(frame.center.x);r.start[1]=float(frame.center.y);
            r.start[axis]+=from*sign;r.delta[axis]=(to-from)*sign;
            r.extents[axis]=float(kRadius);r.extents[1-axis]=float(kRadius+kSide);
            r.extents[2]=45;r.start[2]=floor+45;r.offset[2]=-45;r.swept=1;
        }
    }

    bool Open(const G::Frame& a,const G::Frame& b,double halfWidth,double halfHeight,
        Q::Site site,const Q::Ray& r,const Q::Trace& hit,Q::Word mask,Lane& out)
    {
        if(site!=Q::Site::HullList||mask!=kMask||hit.startsolid||hit.allsolid
            ||!(hit.fraction>=0&&hit.fraction<1)||!(halfWidth>kRadius+kSide&&halfHeight>45))return false;
        PortalExitProbe::Sample sample;
        if(PortalExitProbe::Select(a,b,r,sample)!=PortalExitProbe::Site::Entrance)return false;
        Lane next;SetFrame(next,a,r.start[2]+r.offset[2]);
        if(!(hit.normal[next.axis]*next.sign>.999f&&std::fabs(next.Depth(hit.end)-kRadius)<.125
            &&std::fabs(next.floor-a.center.z+halfHeight)<.125&&std::fabs(a.center.z-b.center.z)<.125))return false;
        // Cover the largest supported hull, plus shoulder room, the floor,
        // the host's step height and the reference sweep on the room side.
        Corridor(a,next.floor,44,-16,next.clearance);
        Corridor(b,next.floor,-16,64,next.exitCheck);
        out=next;return true;
    }

    void Through(Lane& in,const G::Frame& exit,Lane& out)
    {
        // One full standing step may finish beyond the entrance. The exit
        // supports the overlapping hull until the player walks clear.
        in.stop=-float(kRadius);
        Corridor(in.entry,in.floor,64,-64,in.clearance);
        out={};SetFrame(out,exit,in.floor+float(exit.center.z-in.entry.center.z));
        out.stop=0;
        Corridor(exit,out.floor,-16,64,in.exitCheck);
    }

    bool NearExit(const Lane& out,const float* p)
    {
        return out.Depth(p)>=-.125&&out.Depth(p)<=48&&std::fabs(out.Side(p))<=kSide+.125
            &&std::fabs(p[2]-out.floor)<.125;
    }

    bool Crosses(const Lane& in,const float* before,const float* after)
    {
        const double from=in.Depth(before),to=in.Depth(after);
        return in.stop<0&&from>=0&&to<0&&from-to<=12.001
            &&std::fabs(in.Side(before))<=kSide&&std::fabs(in.Side(after))<=kSide
            &&std::fabs(before[2]-in.floor)<.125&&std::fabs(after[2]-in.floor)<.125;
    }

    bool Reference(const Lane& lane,Q::Site site,const Q::Ray& r,Q::Word mask,Q::Ray& support)
    {
        if(site>=Q::Site::Other||r.axis||r.isRay||r.swept>1
            ||(mask!=kMask&&mask!=0x200420b&&mask!=0x201420b))return false;
        for(unsigned i=0;i<3;++i)
            if(!std::isfinite(r.start[i])||!std::isfinite(r.delta[i])||!std::isfinite(r.offset[i])
                ||!std::isfinite(r.extents[i]))return false;
        const bool quadrant=site>=Q::Site::Ground0&&site<=Q::Site::Ground3;
        for(unsigned i=0;i<2;++i)
            if(r.extents[i]!=(quadrant?8.f:16.f)||std::fabs(r.offset[i])!=(quadrant?8.f:0.f))return false;
        if(r.extents[2]<27.5f||r.extents[2]>35.5f||std::fabs(r.delta[2])>51)return false;
        const auto axis=lane.axis;
        const double start=lane.Depth(r.start),end=start+lane.sign*r.delta[axis];
        const double side=lane.Side(r.start),last=side+r.delta[1-axis];
        const double bottom=r.start[2]-r.extents[2]-lane.floor,top=bottom+2*r.extents[2];
        if(start-r.extents[axis]>=.125&&end-r.extents[axis]>=.125)return false;
        if(start<lane.stop-.125||start>32||end>32||std::fabs(r.delta[axis])>12
            ||std::fmax(std::fabs(side),std::fabs(last))+r.extents[1-axis]>kRadius+kSide
            ||bottom<-.125||top>90||top+r.delta[2]>90)return false;
        // The temporary stop is the flat carrying wall translated into the
        // aperture. Take its contact and the real floor material from a fresh
        // world-only query on the room side, leaving the host filter alone.
        support=r;support.start[axis]+=lane.sign*lane.Shift();
        return true;
    }

    bool Resolve(const Lane& lane,const Q::Ray& r,const Q::Trace& support,Q::Word world,Q::Trace& out)
    {
        if(!world||support.startsolid||support.allsolid||!(support.fraction>=0&&support.fraction<=1))return false;
        const unsigned axis=lane.axis;
        auto resolved=support;
        resolved.start[axis]-=lane.sign*lane.Shift();resolved.end[axis]-=lane.sign*lane.Shift();
        if(support.fraction<1)
        {
            if(support.entity!=world||!std::isfinite(support.distance))return false;
            const bool floor=support.normal[2]>.999f&&std::fabs(resolved.end[2]-lane.floor)<.125;
            const bool stop=support.normal[axis]*lane.sign>.999f
                &&std::fabs(lane.Depth(resolved.end)-lane.stop)<.125;
            if(!floor&&!stop)return false;
            resolved.distance-=support.normal[axis]*lane.sign*lane.Shift();
        }
        else if(support.entity)return false;
        // Reject inconsistent endpoints, missed floor or a missed stop.
        for(unsigned i=0;i<3;++i)
        {
            const float p=r.start[i]+r.offset[i];
            if(!(std::fabs(resolved.start[i]-p)<.01f
                &&std::fabs(resolved.end[i]-(p+r.delta[i]*support.fraction))<.01f))return false;
        }
        if(lane.Depth(resolved.end)<lane.stop-.125||resolved.end[2]<lane.floor-.125f)return false;
        out=resolved;
        return true;
    }
}
