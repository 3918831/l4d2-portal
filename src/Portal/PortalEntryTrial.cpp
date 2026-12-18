#include "PortalEntryTrial.h"
#include "PortalExitProbe.h"
#include "PortalProfileGeometry.h"
#include "PortalTransitionDecision.h"
#include <algorithm>
#include <cmath>

namespace PortalEntryTrial
{
    namespace
    {
        void SetFrame(Lane& lane,const G::Frame& frame,float floor)
        {
            lane.entry=frame;lane.floor=floor;
            const auto n=G::Apply(G::Rotation(frame.angles),{1,0,0});
            lane.axis=std::fabs(n.x)>.5?0:1;lane.sign=n[lane.axis]>0?1:-1;
        }
        void Corridor(const G::Frame& frame,const Lane& lane,float height,float from,float to,Q::Ray& r)
        {
            const auto n=G::Apply(G::Rotation(frame.angles),{1,0,0});
            const unsigned axis=std::fabs(n.x)>.5?0:1;
            const float sign=n[axis]>0?1.f:-1.f;
            r={};
            r.start[0]=float(frame.center.x);r.start[1]=float(frame.center.y);
            r.start[axis]+=from*sign;r.delta[axis]=(to-from)*sign;
            r.extents[axis]=float(kRadius);
            auto& width=r.extents[1-axis];
            width=float(kRadius+lane.sideLimit);
            if(width<kRadius+lane.sideLimit)width=std::nextafter(width,width+1.f);
            r.extents[2]=height*.5f;
            r.start[2]=lane.floor+r.extents[2];r.offset[2]=-r.extents[2];r.swept=1;
        }
        bool GroundHull(const Lane& lane,Q::Site site,const Q::Ray& r)
        {
            // CGameMovement::CategorizePosition lifts the bottom four units
            // without raising the top. The sweep includes the two-unit probe
            // and, when staying grounded, the host's 18-unit step.
            return (site==Q::Site::HullList||site==Q::Site::HullDirect)
                &&lane.SupportsHeight(r.extents[2]+2)&&r.offset[2]==-r.extents[2]
                &&r.swept==1&&!r.delta[0]&&!r.delta[1]&&(r.delta[2]==-24||r.delta[2]==-6)
                &&(lane.FullMotion()||std::fabs(r.start[2]+r.offset[2]-lane.floor-4)<.125f);
        }
    }

    float PairedSideLimit(double entryHalfWidth,double exitHalfWidth)
    {
        // The simulator's cut margin separates surfaces. It adds no walking space.
        if(!std::isfinite(entryHalfWidth)||!std::isfinite(exitHalfWidth))return 0;
        const double limit=std::max(0.,std::min(entryHalfWidth,exitHalfWidth)-PortalProfileGeometry::kStandingClearance-kRadius);
        return float(limit)>limit?std::nextafter(float(limit),0.f):float(limit);
    }

    static bool PlayerSweep(Q::Site site,const Q::Ray& r,Q::Word mask,float verticalLimit=51.f)
    {
        return (site==Q::Site::BBoxList||site==Q::Site::BBoxDirect)&&mask==kMask
            &&!r.axis&&!r.isRay&&r.swept==1&&r.extents[0]==16&&r.extents[1]==16
            &&(r.extents[2]==27.5f||r.extents[2]==35.5f)
            &&!r.offset[0]&&!r.offset[1]&&r.offset[2]==-r.extents[2]
            &&std::fabs(r.delta[2])<=verticalLimit&&(r.delta[2]||r.delta[0]||r.delta[1]);
    }

    bool AirApproach(Q::Site site,const Q::Ray& r,Q::Word mask)
    {
        return PlayerSweep(site,r,mask)&&(r.delta[0]||r.delta[1]);
    }
    bool FloorToWall(const G::Frame& floor,const G::Frame& wall)
    {
        // The two calibrated ssv1 poses, with floor -X mapping to wall +Z.
        return std::fabs(floor.center.x+64)<.125&&std::fabs(floor.center.y-322)<.125
            &&std::fabs(floor.center.z+119.96875)<.125
            &&std::fabs(std::remainder(floor.angles.x+90.,360.))<.001
            &&std::fabs(std::remainder(floor.angles.y,360.))<.001&&std::fabs(floor.angles.z)<.001
            &&std::fabs(wall.center.x+780.96875)<.125&&std::fabs(wall.center.y+1400)<.125
            &&std::fabs(wall.center.z+65.96875)<.125
            &&std::fabs(wall.angles.x)<.001&&std::fabs(std::remainder(wall.angles.y,360.))<.001
            &&std::fabs(wall.angles.z)<.001;
    }
    G::V MapStandingFeet(const G::Pose& link,G::V feet)
    {
        // Only the centre follows the rotation. The L4D2 hull stays upright.
        feet.z+=kStandingHalf;
        auto point=G::Add(G::Apply(link.rotation,feet),link.origin);
        point.z-=kStandingHalf;
        return point;
    }

    unsigned DropPasses(const G::Frame& floor,const G::Frame& ceiling)
    {
        // ssv1: the underside of the raised platform, well away from its edges.
        const auto matches=[](const G::Frame& f,double x,double z,double pitch){
            return std::fabs(f.center.x-x)<.75&&std::fabs(f.center.y-322)<.75
                &&std::fabs(f.center.z-z)<.125&&std::fabs(std::remainder(f.angles.x-pitch,360.))<.001
                &&std::fabs(std::remainder(f.angles.y,360.))<.001&&std::fabs(f.angles.z)<.001;
        };
        if(!matches(floor,-64,-120,-90))return 0;
        if(matches(ceiling,192,128,90))return 1;
        if(matches(ceiling,-64,128,90)&&std::fabs(floor.center.x-ceiling.center.x)<.125
            &&std::fabs(floor.center.y-ceiling.center.y)<.125)return 2;
        return 0;
    }
    bool DropMove(Q::Site site,const Q::Ray& r,Q::Word mask)
    {
        return PlayerSweep(site,r,mask,kAxisStep)&&r.extents[2]==kStandingHalf
            &&r.delta[2]<-2
            &&std::fabs(r.delta[0])<.01f&&std::fabs(r.delta[1])<.01f;
    }
    bool OpenDrop(const G::Frame& floor,const G::Frame& destination,Q::Site site,const Q::Ray& r,
        const Q::Trace& hit,Q::Word mask,Lane& in,Lane& out)
    {
        const bool turn=FloorToWall(floor,destination);
        if((turn?r.delta[2]<-kShortStep:!DropPasses(floor,destination))
            ||!DropMove(site,r,mask)||hit.startsolid||hit.allsolid
            ||!(hit.fraction>=0&&hit.fraction<1&&hit.normal[2]>.999f
                &&std::fabs(r.start[2]-kStandingHalf+hit.fraction*r.delta[2]-floor.center.z)<.125))return false;
        auto setup=[turn](Lane& lane,const G::Frame& frame,int sign){
            lane={};lane.entry=frame;lane.axis=2;lane.sign=static_cast<std::int8_t>(sign);
            lane.sideLimit=kDropMargin;lane.motion=turn?Motion::Full:Motion::Extended;
            lane.stop=sign>0?-lane.StepLimit()-.125f:0;
            auto& ray=lane.clearance;
            for(unsigned i=0;i<3;++i)ray.start[i]=float(frame.center[i]);
            ray.start[2]+=sign*lane.DropReach();ray.delta[2]=-sign*2*lane.DropReach();
            ray.extents[0]=ray.extents[1]=float(kRadius)+kDropMargin;
            ray.extents[2]=kStandingHalf;ray.offset[2]=-kStandingHalf;ray.swept=1;
        };
        setup(in,floor,1);
        if(turn)
        {
            // The linked static scene is in floor space. Cover both the
            // standing entry hull and the upright wall hull rotated back.
            in.clearance.extents[0]=kStandingHalf+kDropMargin;
            out={};SetFrame(out,destination,float(destination.center.z)-kStandingHalf-kDropMargin);
            out.stop=0;out.sideLimit=kDropMargin;out.motion=Motion::Full;
            Corridor(destination,out,2*(kStandingHalf+kDropMargin),-16,50,out.clearance);
        }
        else setup(out,destination,-1);
        in.exitCheck=out.clearance;
        return in.Side(r.start)<=kDropMargin;
    }

    bool AirHull(const Lane& lane,Q::Site site,const Q::Ray& r,Q::Word mask)
    {
        return lane.FullMotion()&&lane.SupportsHeight(r.extents[2])&&PlayerSweep(site,r,mask);
    }

    bool Open(const G::Frame& a,const G::Frame& b,double halfWidth,double halfHeight,
        Q::Site site,const Q::Ray& r,const Q::Trace& hit,Q::Word mask,Lane& out,bool allowCrouch,
        float sideLimit,double* blockedOffset,const Q::Trace* landing,bool fullMotion)
    {
        if(blockedOffset)*blockedOffset=0;
        if((landing?!AirApproach(site,r,mask):site!=Q::Site::HullList)||mask!=kMask||hit.startsolid||hit.allsolid
            ||!(hit.fraction>=0&&hit.fraction<1)||!(sideLimit>0&&halfWidth>kRadius+sideLimit&&halfHeight>45))return false;
        fullMotion=fullMotion||landing!=nullptr;
        PortalExitProbe::Sample sample;
        if(PortalExitProbe::Select(a,b,r,sample,allowCrouch,halfWidth,landing!=nullptr,
            fullMotion?kWallApproach:32.)!=PortalExitProbe::Site::Entrance)return false;
        const float feet=r.start[2]+r.offset[2];
        Lane next;SetFrame(next,a,landing?landing->end[2]:feet);
        next.allowCrouch=allowCrouch;next.sideLimit=sideLimit;
        if(!(hit.normal[next.axis]*next.sign>.999f&&std::fabs(next.Depth(hit.end)-kRadius)<.125
            &&std::fabs(next.floor-a.center.z+halfHeight)<.125&&std::fabs(a.center.z-b.center.z)<.125))return false;
        float height=next.Height();
        if(landing)
        {
            if(!hit.entity||landing->entity!=hit.entity||landing->startsolid||landing->allsolid
                ||!(landing->fraction>=0&&landing->fraction<1&&landing->normal[2]==1
                    &&std::fabs(landing->start[2]-feet)<.01f&&feet>next.floor+.125f))return false;
        }
        if(fullMotion)
        {
            // Use both calibrated openings. Leave the cut margin outside the
            // playable volume and round the full clearance sweep inward.
            const double top=std::min(a.center.z,b.center.z)+halfHeight-PortalProfileGeometry::kStandingClearance;
            height=std::nextafter(float(top-next.floor),0.f);
            if(!(height>=next.Height()))return false;
            // Only a measured airborne BBox can request the longer scene.
            // Normal walking must not depend on a distant obstruction.
            next.motion=landing&&std::fabs(r.delta[next.axis])>kShortStep?Motion::Extended:Motion::Full;
        }
        if(std::fabs(r.delta[next.axis])>next.StepLimit())return false;
        // A centre inside the visible frame is insufficient. Both ends of
        // the actual sweep must fit before we grant this approach a lane.
        const double from=next.Side(r.start),to=from+r.delta[1-next.axis];
        if(std::fabs(from)>sideLimit||std::fabs(to)>sideLimit)
        {
            if(blockedOffset)*blockedOffset=std::fabs(from)>std::fabs(to)?from:to;
            return false;
        }
        // Cover the largest supported hull, plus shoulder room, the floor,
        // the host's step height and the reference sweep on the room side.
        Corridor(a,next,height,44,-16,next.clearance);
        // Before first contact the host already swept the room. Test head
        // clearance when the leading face actually reaches the wall.
        if(!next.FitsFeet(feet+r.delta[2]*hit.fraction,r.extents[2]))return false;
        Corridor(b,next,height,-16,next.Reach(),next.exitCheck);
        out=next;return true;
    }

    float Lane::Reach()const
    {
        // A wall-side reference must keep the trailing end of the sweep
        // at least one hull radius (+ epsilon) in front of the solid wall.
        return motion==Motion::Extended?kWallApproach+1.f:PortalExitProbe::kReach;
    }

    void Through(Lane& in,const G::Frame& exit,Lane& out)
    {
        // One full standing step may finish beyond the entrance. The exit
        // supports the overlapping hull until the player walks clear.
        in.stop=in.FullMotion()?-(in.StepLimit()+.125f):-float(kRadius);
        const float height=in.Height();
        const float reach=in.Reach();
        Corridor(in.entry,in,height,reach,-reach,in.clearance);
        out={};SetFrame(out,exit,in.floor+float(exit.center.z-in.entry.center.z));
        out.allowCrouch=in.allowCrouch;out.sideLimit=in.sideLimit;out.motion=in.motion;
        out.stop=0;
        Corridor(exit,out,height,-16,reach,in.exitCheck);
        if(out.FullMotion())out.clearance=in.exitCheck;
    }

    bool WalkHull(const Lane& lane,const Q::Ray& r)
    {
        return !r.axis&&!r.isRay&&r.swept==1&&r.extents[0]==16&&r.extents[1]==16
            &&lane.SupportsHeight(r.extents[2])&&!r.offset[0]&&!r.offset[1]&&r.offset[2]==-r.extents[2]
            &&std::fabs(r.start[2]+r.offset[2]-lane.floor)<.125f
            &&!r.delta[2]&&(r.delta[0]||r.delta[1]);
    }

    bool ClipRim(const Lane& lane,Q::Site site,const Q::Ray& r,Q::Word mask,RimHit& hit)
    {
        // CTerrorGameMovement::UpdatePosition also retries the same sweep
        // one step up. Neither a raised retry nor a stationary box can commit.
        const bool air=AirHull(lane,site,r,mask);
        if(!air&&((site!=Q::Site::HullList&&site!=Q::Site::HullDirect)||mask!=kMask||r.axis||r.isRay||r.swept!=1
            ||r.extents[0]!=16||r.extents[1]!=16||!lane.SupportsHeight(r.extents[2])
            ||r.offset[0]||r.offset[1]||r.offset[2]!=-r.extents[2]||r.delta[2]))return false;
        const unsigned n=lane.axis,t=1-n;
        const double start=lane.Side(r.start),end=start+r.delta[t],depth=lane.Depth(r.start);
        const float rise=r.start[2]+r.offset[2]-lane.floor;
        // A rising box may enter and touch the lintel within the same tick.
        const bool entering=air&&depth>=kRadius&&depth+lane.sign*r.delta[n]<kRadius;
        if(!(depth>=0&&(depth<kRadius||entering)&&std::fabs(start)<=lane.sideLimit
            &&std::fabs(r.delta[t])<=lane.StepLimit()&&std::fabs(r.delta[n])<=lane.StepLimit()&&rise>=-.125f
            &&(air?rise+2*r.extents[2]<=lane.Height():rise<=18.125f)))return false;

        // Stop DIST_EPSILON short of the calibrated side. Pressing against
        // it again gives a zero-fraction contact, never a startsolid box.
        // Quantize the contact point once in the host's world coordinates.
        // Subtracting an unrounded local limit can yield another tiny sweep.
        hit.fraction=1.f;
        hit.top=false;
        if(std::fabs(end)>lane.sideLimit)
        {
            const float stop=float(lane.entry.center[t]+std::copysign(lane.sideLimit-.03125,r.delta[t]));
            hit.fraction=std::max(0.f,(stop-r.start[t])/r.delta[t]);
        }
        if(air&&r.delta[2]>0&&rise+2*r.extents[2]+r.delta[2]>lane.Height())
        {
            const float stop=lane.floor+lane.Height()-r.extents[2]-.03125f;
            const float fraction=std::max(0.f,(stop-r.start[2])/r.delta[2]);
            if(fraction<hit.fraction){hit.fraction=fraction;hit.top=true;}
        }
        if(hit.fraction>=1||(entering&&depth+lane.sign*r.delta[n]*hit.fraction>kRadius))return false;
        hit.prefix=r;
        for(unsigned i=0;i<3;++i)hit.prefix.delta[i]*=hit.fraction;
        hit.prefix.swept=hit.fraction>0;
        // Get a current material and world entity on this side of the pair.
        // A trace starting inside the uncut wall has no usable surface.
        hit.wall=r;
        hit.wall.start[n]=float(lane.entry.center[n]+lane.sign*24);
        hit.wall.delta[n]=-lane.sign*16.f;
        hit.wall.delta[t]=hit.wall.delta[2]=0;
        return true;
    }

    bool BindRim(const Lane& lane,const RimHit& hit,const Q::Trace& face,Q::Word world,Q::Trace& clearPrefix)
    {
        const unsigned n=lane.axis,t=1-n;
        if(clearPrefix.fraction!=1||clearPrefix.entity||clearPrefix.startsolid||clearPrefix.allsolid
            ||!world||face.entity!=world||!face.surface||face.hitbox||face.hitgroup||face.disp
            ||face.startsolid||face.allsolid||face.left!=0||!(face.fraction>0&&face.fraction<1)
            ||face.normal[n]!=lane.sign||face.normal[t]||face.normal[2]
            ||!(std::fabs(lane.Depth(face.end)-kRadius)<.125))return false;
        const unsigned axis=hit.top?2:t;
        const float inward=hit.top||lane.Side(clearPrefix.end)>0?-1.f:1.f;
        auto result=face;
        for(unsigned i=0;i<3;++i)
        {
            result.start[i]=clearPrefix.start[i];
            result.end[i]=clearPrefix.end[i];
        }
        result.fraction=hit.fraction;
        result.normal[n]=0;
        result.normal[axis]=inward;
        result.distance=hit.top?-(lane.floor+lane.Height()):float(inward*lane.entry.center[t]-(kRadius+lane.sideLimit));
        result.planeMeta=axis|(inward<0?(1u<<axis)<<8:0u);
        clearPrefix=result;
        return true;
    }

    bool CrouchApproach(const Lane& lane,Q::Site site,const Q::Ray& r,Q::Word mask)
    {
        // The caller still validates the entire hull and the live world hit
        // with Reference/Resolve. Never stage an occupancy or ground test.
        return lane.allowCrouch&&mask==kMask&&(site==Q::Site::HullList||site==Q::Site::HullDirect)
            &&!r.axis&&!r.isRay&&r.swept==1&&r.extents[2]==27.5f&&r.offset[2]==-27.5f
            &&!r.delta[2]&&r.delta[lane.axis]*lane.sign<0;
    }

    float WallNearClip(const Lane& wall,const G::Frame& render,G::V eye,G::V forward,
        double halfHeight,float current,float& renderDepth)
    {
        const auto axis=wall.axis;
        renderDepth=float(wall.sign*(eye[axis]-render.center[axis]));
        const bool inLane=forward[axis]*wall.sign<0&&(wall.Drop()
            ? std::fabs(eye.x-render.center.x)<kRadius&&std::fabs(eye.y-render.center.y)<kRadius
            : std::fabs(eye[1-axis]-render.center[1-axis])<=wall.sideLimit
                &&std::fabs(eye.z-render.center.z)<halfHeight);
        // Use the established 1-unit near plane at either wall. Inside the last
        // two units keep it in front of the visible face for as long as possible.
        const float target=std::clamp(renderDepth*.5f,.25f,1.f);
        return PortalTransitionDecision::ComputePortalAwareNearClip(
            PortalTransitionDecision::GetPortalNearClipFixEnabled(),inLane,renderDepth,
            current,std::max(9.f,current+2.f),target);
    }

    bool RouteSweep(const Lane& in,const Lane& out,bool leaving,
        const float* before,const float* after,Q::Ray& sweep)
    {
        if(!before||!after||in.stop>=0||out.stop!=0||in.floor!=out.floor
            ||!PortalExitProbe::Supported(in.entry,out.entry))return false;
        const unsigned lateral=1-in.axis;
        const auto link=G::Link(in.entry,out.entry);
        auto position=[&](const float* p)
        {
            if(!leaving)return double(p[lateral]);
            return G::Add(G::Apply(link.rotation,{p[0],p[1],out.floor}),link.origin)[lateral];
        };
        const double from=position(before),to=position(after),center=in.entry.center[lateral];
        if(!(std::fabs(from-center)<=in.sideLimit+.001&&std::fabs(to-center)<=in.sideLimit+.001))return false;
        // Keep the original depth and step headroom. Cover both endpoints
        // with a full 32-wide hull, rounding outwards at the float boundary.
        sweep=in.clearance;
        const float mid=float((from+to)*.5);
        const double radius=kRadius+std::fmax(std::fabs(from-mid),std::fabs(to-mid));
        sweep.start[lateral]=mid;
        sweep.extents[lateral]=float(radius);
        if(sweep.extents[lateral]<radius)
            sweep.extents[lateral]=std::nextafter(sweep.extents[lateral],sweep.extents[lateral]+1.f);
        return true;
    }

    bool PlayerRoomPath(const Lane& in,const Lane& out,bool leaving,Room target,
        const float* before,const float* after,RoomPath& path)
    {
        const bool turn=in.Drop()&&!out.Drop();
        if(!before||!after||in.stop>=0||out.stop!=0
            ||!(turn?FloorToWall(in.entry,out.entry):in.Drop()?DropPasses(in.entry,out.entry)>0:
                !out.Drop()&&PortalExitProbe::Supported(in.entry,out.entry)))
            return false;
        const auto& source=leaving?out:in;
        const auto& room=target==Room::Exit?out:in;
        const bool linked=leaving!=(target==Room::Exit);
        const auto link=linked?G::Link(room.entry,source.entry):G::Pose{};
        auto point=[&](const float* p,float* result)
        {
            G::V feet{p[0],p[1],source.floor};
            if(source.Drop())feet.z=p[2];
            else if(source.FullMotion())
            {
                // Ground helpers sweep below the floor. Test the reachable
                // player path in each room, including the vertical component.
                if(!std::isfinite(p[2]))return false;
                feet.z=std::max(source.floor,p[2]);
            }
            if(linked)feet=turn?MapStandingFeet(link,feet):G::Add(G::Apply(link.rotation,feet),link.origin);
            for(unsigned i=0;i<3;++i)
            {
                if(!std::isfinite(feet[i]))return false;
                result[i]=float(feet[i]);
            }
            const double depth=room.Depth(result);
            if(room.Drop())
            {
                if(!(std::fabs(depth)<=room.DropReach()&&room.Side(result)<=kDropMargin))return false;
                // Test a complete standing player on the room side of each
                // supporting brush, including when only the feet overlap.
                if(depth<kStandingHalf+.125)
                    result[2]=float(room.entry.center.z+room.sign*(kStandingHalf+.125)-kStandingHalf);
                return true;
            }
            const bool covered=room.FullMotion()?std::fabs(depth)<=kRadius+room.StepLimit()+.125:
                depth>=-44.125&&depth<=48.125;
            if(!(covered&&std::fabs(room.Side(result))<=room.sideLimit+.125
                &&room.CanOccupy(result[2])))return false;
            // The real BSP has no hole. Query the current player box on the
            // room side, never inside the backing wall. Once clear, let the
            // native sweep continue to the real endpoint.
            if(depth<kRadius+.125)
                result[room.axis]=float(room.entry.center[room.axis]+room.sign*(kRadius+.125));
            if(!room.FullMotion())result[2]=room.floor;
            return true;
        };
        return point(before,path.start)&&point(after,path.end);
    }

    Contact ClassifyRoomTrace(const RoomPath& path,const Q::Trace& t,Q::Word world,Q::Word player)
    {
        if(!(t.fraction>=0&&t.fraction<=1)||t.startsolid>1||t.allsolid>1)return Contact::Unknown;
        if(t.startsolid||t.allsolid||t.fraction<1)
            return t.entity&&t.entity!=world&&t.entity!=player?Contact::Blocked:Contact::Unknown;
        if(t.entity)return Contact::Unknown;
        for(unsigned i=0;i<3;++i)
            if(!(std::fabs(path.start[i]-t.start[i])<.01f&&std::fabs(path.end[i]-t.end[i])<.01f))
                return Contact::Unknown;
        return Contact::Near;
    }

    bool FloorRay(const Lane& in,const Lane& out,bool leaving,Q::Site site,
                  const Q::Ray& host,Q::Ray& scene)
    {
        const bool box=site==Q::Site::BBoxList||site==Q::Site::BBoxDirect;
        const auto& lane=leaving?out:in;
        if(box?!lane.SupportsHeight(host.extents[2]):!GroundHull(lane,site,host))return false;
        if(!PortalExitProbe::Supported(in.entry,out.entry)||in.floor!=out.floor
            ||in.entry.center.z!=out.entry.center.z||host.axis||host.isRay||host.swept!=1
            ||host.extents[0]!=16||host.extents[1]!=16||host.offset[0]||host.offset[1]
            ||host.offset[2]!=-host.extents[2]
            ||host.delta[0]||host.delta[1]||!(host.delta[2]<0&&host.delta[2]>=-51))return false;
        const float bottom=host.start[2]+host.offset[2];
        if(!(bottom>=in.floor-.001f&&bottom+host.delta[2]<=in.floor+.001f))return false;
        scene=host;
        if(leaving)
        {
            const auto link=G::Link(in.entry,out.entry);
            const auto start=G::Add(G::Apply(link.rotation,{host.start[0],host.start[1],host.start[2]}),link.origin);
            scene.start[0]=float(start.x);scene.start[1]=float(start.y);
        }
        return std::isfinite(scene.start[0])&&std::isfinite(scene.start[1]);
    }

    bool FloorWindow::Take(Q::Site site)
    {
        if(!ground&&(site==Q::Site::HullList||site==Q::Site::HullDirect))
        {ground=true;return true;}
        if(ground&&!box&&(site==Q::Site::BBoxList||site==Q::Site::BBoxDirect))
        {box=true;return true;}
        return false;
    }

    const char* BindFloor(const Q::Ray& host,const Q::Ray& scene,const Q::Trace& face,
                          const Q::Trace& support,Q::Word world,Q::Trace& result)
    {
        if(!world||face.entity!=world||support.entity!=world||face.surface||!support.surface
            ||face.hitbox||support.hitbox||face.hitgroup||support.hitgroup)return "world-or-surface";
        if(face.startsolid||face.allsolid||support.startsolid||support.allsolid
            ||!(face.fraction>=0&&face.fraction<1&&support.fraction>=0&&support.fraction<1)
            ||face.left!=0||support.left!=0)return "not-a-floor-hit";
        if(face.normal[0]||face.normal[1]||face.normal[2]!=1||support.normal[0]||support.normal[1]
            ||support.normal[2]!=1||!(std::fabs(face.distance-support.distance)<.001f))return "plane";
        if(face.contents!=support.contents||face.surfaceProps!=support.surfaceProps
            ||face.surfaceFlags!=support.surfaceFlags||face.disp!=support.disp)return "material";
        // The model sweep locates a brush face. Source's BSP player sweep
        // stops DIST_EPSILON short of it (cmodel.cpp, public/coordsize.h).
        const float height=host.start[2]+host.offset[2]-face.distance;
        if(!(height>=0&&host.delta[2]<0&&std::fabs(face.end[2]-face.distance)<=.125f))return "height";
        const float fraction=(height>.03125f?height-.03125f:0.f)/-host.delta[2];
        if(!(fraction>=0&&fraction<1&&std::fabs((fraction-support.fraction)*host.delta[2])<.001f))
            return "fraction";
        Q::Trace next=face;next.fraction=fraction;next.surface=support.surface;
        for(unsigned i=0;i<3;++i)
        {
            const float local=scene.start[i]+scene.offset[i];
            next.start[i]=host.start[i]+host.offset[i];
            next.end[i]=next.start[i]+fraction*host.delta[i];
            if(!(std::fabs(face.start[i]-local)<.001f
                &&std::fabs(face.end[i]-(local+scene.delta[i]*face.fraction))<.001f
                &&std::fabs(support.start[i]-next.start[i])<.001f
                &&std::fabs(support.end[i]-next.end[i])<.001f))return "endpoints";
        }
        result=next;return nullptr;
    }

    bool NearExit(const Lane& out,const float* p)
    {
        // The two 153-unit query corridors overlap in the same room. Only an
        // actual mapped endpoint may select the exit during the other domain's step.
        if(out.Drop())return out.Depth(p)>=-.125&&out.Depth(p)<=out.StepLimit()+.125&&out.Side(p)<=kDropMargin;
        const float farthest=out.motion==Motion::Extended?out.StepLimit():48.f;
        return out.Depth(p)>=-.125&&out.Depth(p)<=farthest&&std::fabs(out.Side(p))<=out.sideLimit+.125
            &&out.CanOccupy(p[2]);
    }

    bool Crosses(const Lane& in,const float* before,const float* after,float halfHeight)
    {
        const double from=in.Depth(before),to=in.Depth(after);
        if(in.Drop())return in.stop<0&&halfHeight==kStandingHalf&&from>=0&&to<0
            &&from-to<=in.StepLimit()+.001&&in.Side(before)<=kDropMargin&&in.Side(after)<=kDropMargin;
        return in.stop<0&&from>=0&&to<0&&from-to<=in.StepLimit()+.001
            &&std::fabs(in.Side(before))<=in.sideLimit&&std::fabs(in.Side(after))<=in.sideLimit
            &&in.CanOccupy(before[2])&&in.FitsFeet(after[2],halfHeight);
    }

    float Lane::Shift(const Q::Ray& r)const
    {
        if(Drop())
        {
            // Ray starts at hull centre. Place the nearer endpoint just inside
            // the room, keeping the whole translated ray in the checked column.
            const float from=sign*(r.start[2]-float(entry.center.z));
            return std::max(0.f,r.extents[2]+.125f-std::min(from,from+sign*r.delta[2]));
        }
        if(!FullMotion())return float(kRadius)-stop;
        // A fast move may end more than one radius behind the carrying
        // wall. Fit the entire reference sweep on its room side, inside the
        // checked corridor. Leave ordinary walking shifts unchanged.
        const float from=float(Depth(r.start)),to=from+sign*r.delta[axis];
        const float preferred=stop<0?2.f*float(kRadius):float(kRadius)-stop;
        const float minimum=float(kRadius)+.125f-std::min(from,to);
        const float maximum=Reach()-std::max(from,to);
        return std::min(maximum,stop<0?std::max(preferred,minimum):preferred);
    }

    bool Reference(const Lane& lane,Q::Site site,const Q::Ray& r,Q::Word mask,Q::Ray& support,
        float firstContact)
    {
        if(site>=Q::Site::Other||r.axis||r.isRay||r.swept>1
            ||(mask!=kMask&&mask!=0x200420b&&mask!=0x201420b))return false;
        for(unsigned i=0;i<3;++i)
            if(!std::isfinite(r.start[i])||!std::isfinite(r.delta[i])||!std::isfinite(r.offset[i])
                ||!std::isfinite(r.extents[i]))return false;
        const bool quadrant=site>=Q::Site::Ground0&&site<=Q::Site::Ground3;
        for(unsigned i=0;i<2;++i)
            if(r.extents[i]!=(quadrant?8.f:16.f)||std::fabs(r.offset[i])!=(quadrant?8.f:0.f))return false;
        if(r.extents[2]>kStandingHalf||(!lane.Drop()&&std::fabs(r.delta[2])>51))return false;
        if(r.extents[2]<27.5f&&(mask!=kMask||!GroundHull(lane,site,r)))return false;
        if(lane.Drop())
        {
            // The standing BBox, the occupancy retest and the short ground
            // check must all see air while the body straddles a horizontal face.
            if(!(r.extents[2]==kStandingHalf||GroundHull(lane,site,r))
                ||r.offset[2]!=-r.extents[2]||r.delta[2]>0
                ||(r.delta[2]<-kShortStep&&!DropMove(site,r,mask)))return false;
            for(unsigned i=0;i<2;++i)
            {
                const double a=r.start[i]-lane.entry.center[i];
                if(std::fmax(std::fabs(a),std::fabs(a+r.delta[i]))+r.extents[i]>kRadius+kDropMargin)return false;
            }
            const double a=lane.sign*(r.start[2]-lane.entry.center.z),b=a+lane.sign*r.delta[2];
            // CategorizePosition probes two units below the feet with a shorter hull.
            const double behind=lane.StepLimit()+(GroundHull(lane,site,r)?4.:0.);
            if(std::min(a,b)>r.extents[2]+.125||std::min(a,b)<-behind-.125
                ||std::max(a,b)>lane.DropReach()||r.delta[2]<-lane.StepLimit())return false;
            support=r;support.start[2]+=lane.sign*lane.Shift(r);
            return true;
        }
        const auto axis=lane.axis;
        const double start=lane.Depth(r.start),end=start+lane.sign*r.delta[axis];
        const double side=lane.Side(r.start),last=side+r.delta[1-axis];
        const double bottom=r.start[2]-r.extents[2]-lane.floor,top=bottom+2*r.extents[2];
        if(start-r.extents[axis]>=.125&&end-r.extents[axis]>=.125)return false;
        // Only the native clear prefix of the first inward BBox may be
        // above the aperture. Keep the full original ray for Resolve.
        if(firstContact!=0&&(!(firstContact>0&&firstContact<1&&end<start)
            ||!AirHull(lane,site,r,mask)||std::fabs(start+(end-start)*firstContact-kRadius)>.125))return false;
        // A server look-ahead can start behind the plane and extend past
        // the whole crossing. It cannot authorize a longer player sweep.
        if(site==Q::Site::ServerLoop&&(std::fabs(r.delta[axis])>kShortStep||end<-kShortStep-.25f))return false;
        const double reach=lane.FullMotion()?kRadius+lane.StepLimit():32.;
        if(start<lane.stop-.125||start>reach||end>reach||std::fabs(r.delta[axis])>lane.StepLimit()
            ||std::fmax(std::fabs(side),std::fabs(last))+r.extents[1-axis]>kRadius+lane.sideLimit
            ||bottom<-.125||top+r.delta[2]*firstContact>lane.Height()||top+r.delta[2]>lane.Height())return false;
        // The temporary stop is the flat carrying wall translated into the
        // aperture. Take its contact and the real floor material from a fresh
        // world-only query on the room side, leaving the host filter alone.
        support=r;support.start[axis]+=lane.sign*lane.Shift(r);
        return true;
    }

    bool Resolve(const Lane& lane,const Q::Ray& r,const Q::Trace& support,Q::Word world,Q::Trace& out)
    {
        if(!world||support.startsolid||support.allsolid||!(support.fraction>=0&&support.fraction<=1))return false;
        if(lane.Drop()&&support.fraction!=1)return false;
        const unsigned axis=lane.axis;
        auto resolved=support;
        const float shift=lane.sign*lane.Shift(r);
        resolved.start[axis]-=shift;resolved.end[axis]-=shift;
        if(support.fraction<1)
        {
            if(support.entity!=world||!std::isfinite(support.distance))return false;
            const bool floor=support.normal[2]>.999f&&std::fabs(resolved.end[2]-lane.floor)<.125;
            const bool stop=support.normal[axis]*lane.sign>.999f
                &&std::fabs(lane.Depth(resolved.end)-lane.stop)<.125;
            if(!floor&&!stop)return false;
            resolved.distance-=support.normal[axis]*shift;
        }
        else if(support.entity)return false;
        // Reject inconsistent endpoints, missed floor or a missed stop.
        for(unsigned i=0;i<3;++i)
        {
            const float p=r.start[i]+r.offset[i];
            if(!(std::fabs(resolved.start[i]-p)<.01f
                &&std::fabs(resolved.end[i]-(p+r.delta[i]*support.fraction))<.01f))return false;
        }
        if(!lane.Drop()&&(lane.Depth(resolved.end)<lane.stop-.125||resolved.end[2]<lane.floor-.125f))return false;
        out=resolved;
        return true;
    }
}
