#include "../src/Portal/PortalExitProbe.h"
#include "../src/Portal/PortalEntryTrial.h"
#include "../src/Portal/PortalTransitionDecision.h"
#include "../src/Portal/PortalConvexSweep.h"
#include <cassert>
#include <cmath>
#include <cstdio>

int main()
{
    namespace E=PortalExitProbe;
    namespace Q=E::Q;
    using E::Observation;
    using E::Site;
    // Measured c2m1_highway wall frames. Controlled standing approach.
    const E::G::Frame entry{{899.8125,3679.96875,-913.96875},{0,-90,0}};
    E::G::Frame exit{{1051.25,3679.96875,-913.96875},{0,-90,0}};
    Q::Ray ray{};
    ray.start[0]=903.8125f;ray.start[1]=3661.96875f;ray.start[2]=-932.46875f;
    ray.extents[0]=ray.extents[1]=16;ray.extents[2]=35.5f;ray.offset[2]=-35.5f;
    ray.swept=1;ray.delta[1]=4;
    E::Sample p;
    assert(E::Select(entry,exit,ray,p)==Site::Entrance);
    assert(p.exitStep.start[0]==1047.25f&&p.exitStep.start[1]==3697.96875f&&p.exitStep.delta[1]==-4);
    assert(p.exitLane.start[0]==1051.25f&&p.exitLane.start[1]==3695.96875f&&p.exitLane.delta[1]==-80);
    assert(p.localLane.start[0]==899.8125f&&p.localLane.delta[1]==80);
    assert(p.exitLane.extents[2]==35.5f&&p.exitLane.offset[2]==-35.5f);
    exit.angles.y=0;
    assert(E::Select(entry,exit,ray,p)==Site::Entrance&&p.exitLane.delta[0]==80);
    exit.angles.y=45;
    assert(!E::Supported(entry,exit)&&!E::Supported(entry,entry));
    exit.angles.y=-90;
    ray.delta[1]=-4;assert(E::Select(entry,exit,ray,p)==Site::Other);
    ray.delta[1]=4;ray.start[0]=1051;ray.start[1]-=60;
    assert(E::Select(entry,exit,ray,p)==Site::Control);
    const E::Control control{0x12340005,31,35.5f};
    assert(control.Matches(0x12340005,31,ray)&&!control.Matches(0x22340005,31,ray));
    assert(!control.Matches(0x12340005,1,ray));
    ray.extents[2]=27.5f;assert(E::Select(entry,exit,ray,p)==Site::Other);
    Q::Trace s,e;
    assert(E::Compare(true,s,e,false)==Observation::NoHit);
    e.entity=1;e.fraction=.4f;
    assert(E::Compare(true,s,e,false)==Observation::Unmatched);
    assert(E::Compare(true,s,e,true)==Observation::Matched);
    s.fraction=.4f;assert(E::Compare(true,s,e,true)==Observation::StaticFirst);
    e.startsolid=1;assert(E::Compare(true,s,e,true)==Observation::Overlap);
    assert(E::Compare(false,s,e,true)==Observation::Unavailable);
    // ssv1, 2026-12-13. The normal wall is at depth 16 for a standing player.
    namespace T=PortalEntryTrial;
    T::Lane lane;
    const E::G::Frame blue{{-618.0625,-1520.96875,-65.96875},{0,90,0}};
    const E::G::Frame orange{{-780.96875,-1293.90625,-65.96875},{0,0,0}};
    ray.start[0]=-615.045f;ray.start[1]=-1499.823f;ray.start[2]=-84.46875f;
    ray.extents[2]=35.5f;ray.delta[0]=-.13f;ray.delta[1]=-7.332f;
    Q::Trace wall;wall.entity=12;wall.fraction=.70184f;wall.normal[1]=1;wall.end[1]=-1504.96875f;
    assert(T::Open(blue,orange,31.76,54.048,Q::Site::HullList,ray,wall,T::kMask,lane));
    assert(lane.clearance.extents[0]==28&&lane.exitCheck.extents[1]==28);
    {
        // ssv1. The 0.1 cutting margin belongs to neither walking lane.
        const E::G::Frame left{{-534,-1520.96875,-65.96875},{0,90,0}};
        const E::G::Frame right{{-780.96875,-1400,-65.96875},{0,0,0}};
        const double width=31.7610981;
        const float limit=T::PairedSideLimit(width,width);
        assert(std::fabs(limit-15.6610981)<.00001);
        assert(T::PairedSideLimit(28.1,width)==12&&T::PairedSideLimit(width,28.1)==12);
        assert(!T::PairedSideLimit(width,0));
        T::Lane in,other;
        auto walk=ray;
        walk.start[1]=-1502;walk.delta[0]=0;walk.delta[1]=-7;
        auto impact=wall;
        impact.fraction=2.96875f/7;
        // A standing jump on the way down hits the blue wall 30 units
        // above the floor. The old level corridor ends 11 units too low.
        {
            const float feet=-119.96875f;
            auto drop=walk;
            drop.start[0]=-534;drop.start[2]=feet+30+35.5f;drop.delta[2]=-5;
            auto support=impact;
            support.start[2]=feet+30;support.end[2]=feet;
            support.normal[1]=0;support.normal[2]=1;support.fraction=30.f/51;
            T::Lane down,up;
            auto enter=[&](Q::Site site){
                return T::Open(left,right,width,54.048,site,drop,impact,T::kMask,down,true,limit,nullptr,&support);
            };
            assert(!enter(Q::Site::HullList)&&enter(Q::Site::BBoxDirect)&&enter(Q::Site::BBoxList));
            T::Through(down,right,up);
            assert(down.floor==feet&&down.Height()>101&&down.Height()<108&&up.Height()==down.Height());
            assert(down.clearance.extents[2]*2==down.Height());
            const float a[]={-534,-1518,feet+18},b[]={-534,-1525,feet+12};
            assert(T::Crosses(down,a,b));
            T::RoomPath path;
            assert(T::PlayerRoomPath(down,up,false,T::Room::Exit,a,b,path));
            assert(path.start[2]==a[2]&&path.end[2]==b[2]&&T::NearExit(up,path.end));
            drop.start[2]=feet+41.556f+35.5f;support.start[2]=feet+41.556f;drop.delta[2]=-1.556f;
            assert(!enter(Q::Site::BBoxList)); // ssv1 A, still above the frame at contact
            drop.start[2]=feet+30+35.5f;support.start[2]=feet+30;support.startsolid=1;
            assert(!enter(Q::Site::BBoxList));
            support.startsolid=0;
            // Native DoJump switches to a 55-high box before reaching blue.
            // Try the same wall while rising, too high, and on the way down.
            drop.extents[2]=27.5f;drop.offset[2]=-27.5f;
            auto jump=[&](float z,float dz){
                drop.start[2]=feet+z+27.5f;drop.delta[2]=dz;
                support.start[2]=feet+z;support.fraction=z/64;
                return enter(Q::Site::BBoxList);
            };
            assert(jump(25.882f,6.993f));
            assert(!jump(56,-.6f)&&!jump(52,3));
            assert(jump(51.25f,2.3f));
            T::RimHit rim;
            assert(T::ClipRim(down,Q::Site::BBoxList,drop,T::kMask,rim)&&rim.top);
            assert(rim.fraction>impact.fraction&&rim.fraction<1);
            Q::Ray check;
            assert(T::Reference(down,Q::Site::BBoxList,rim.prefix,T::kMask,check));
            assert(jump(54,-4.5f));
            assert(!T::Reference(down,Q::Site::BBoxList,drop,T::kMask,check));
            assert(T::Reference(down,Q::Site::BBoxList,drop,T::kMask,check,impact.fraction));
            assert(!T::Reference(down,Q::Site::BBoxList,drop,T::kMask,check,.9f));
            drop.delta[1]=0; // downward ground probe
            assert(!enter(Q::Site::BBoxList));
        }
        // At 975 units/s a 30 Hz sweep can enter and leave the wall in the
        // same command. A different launch point splits it across two moves.
        {
            const float floor=-119.96875f;
            auto fast=walk;
            fast.start[0]=-534;fast.delta[1]=-32.5f;fast.delta[2]=6;
            auto ground=impact;
            ground.start[2]=floor+6.88889f;ground.end[2]=floor;
            ground.normal[1]=0;ground.normal[2]=1;ground.fraction=6.88889f/64;
            fast.start[2]=ground.start[2]+35.5f;
            T::Lane first,second;
            auto enter=[&](float depth){
                auto hit=impact;
                fast.start[1]=float(left.center.y)+depth;
                hit.fraction=(depth-16)/-fast.delta[1];
                return T::Open(left,right,width,54.048,Q::Site::BBoxList,fast,hit,T::kMask,
                    first,true,limit,nullptr,&ground,true);
            };
            auto advance=[&](bool crosses){
                Q::Ray support;
                assert(T::Reference(first,Q::Site::BBoxList,fast,T::kMask,support));
                assert(first.Depth(support.start)<=first.Reach()&&first.Depth(support.start)+support.delta[1]>16);
                Q::Trace clear,answer;
                clear.fraction=1;
                for(unsigned i=0;i<3;++i)
                {
                    clear.start[i]=support.start[i]+support.offset[i];
                    clear.end[i]=clear.start[i]+support.delta[i];
                }
                assert(T::Resolve(first,fast,clear,12,answer));
                assert(std::fabs(answer.end[1]-answer.start[1]-fast.delta[1])<.001f);
                assert(T::Crosses(first,answer.start,answer.end)==crosses);
                T::RoomPath path;
                assert(T::PlayerRoomPath(first,second,false,T::Room::Exit,answer.start,answer.end,path));
                if(crosses)assert(second.Depth(path.end)>16&&T::NearExit(second,path.end));
            };
            assert(enter(16.21875f));
            T::Through(first,right,second);
            assert(first.Reach()==64.f);
            advance(true);
            assert(enter(39.46875f));
            T::Through(first,right,second);
            advance(false);
            fast.start[1]+=fast.delta[1];fast.start[2]+=fast.delta[2];
            advance(true);
            // The 3500 u/s case finishes past both the previous 48-unit
            // destination check and the old 64-unit static/dynamic lanes.
            fast.start[2]=ground.start[2]+35.5f;
            for(float speed:{2100.f,3500.f})
            {
                fast.delta[1]=-speed/30.f;
                assert(enter(25.f));
                T::Through(first,right,second);
                assert(first.Reach()>-fast.delta[1]+16);
                assert(first.Depth(first.clearance.start)==first.Reach());
                assert(second.Depth(first.exitCheck.start)+first.exitCheck.delta[0]==second.Reach());
                advance(true);
                assert(enter(-fast.delta[1]+9.f));
                T::Through(first,right,second);
                advance(false);
                fast.start[1]+=fast.delta[1];
                advance(true);
            }
            fast.delta[1]=-118;
            assert(!enter(19));
        }
        // ssv1 cmd 2103. The walk already opened blue. A jump changed
        // the live player box to 55 high before its centre crossed.
        {
            auto step=walk;step.start[0]=-534;
            T::Lane blueLane,orangeLane;
            assert(T::Open(left,right,width,54.048,Q::Site::HullList,step,impact,T::kMask,
                blueLane,true,limit,nullptr,nullptr,true));
            T::Through(blueLane,right,orangeLane);
            const float a[]={-537.170105f,-1520.89502f,-94.0865326f};
            const float b[]={-539.543762f,-1527.83362f,-87.0932007f};
            auto jump=step;
            jump.extents[2]=27.5f;jump.offset[2]=-27.5f;
            for(unsigned i=0;i<3;++i){jump.start[i]=a[i]-jump.offset[i];jump.delta[i]=b[i]-a[i];}
            Q::Ray check;
            assert(T::AirHull(blueLane,Q::Site::BBoxList,jump,T::kMask));
            assert(!T::AirHull(blueLane,Q::Site::HullList,jump,T::kMask));
            assert(T::AirApproach(Q::Site::BBoxList,jump,T::kMask));
            assert(T::Reference(blueLane,Q::Site::BBoxList,jump,T::kMask,check));
            assert(T::Crosses(blueLane,a,b,27.5f));
            T::RoomPath path;
            assert(T::PlayerRoomPath(blueLane,orangeLane,false,T::Room::Exit,a,b,path));
            assert(path.start[2]==a[2]&&path.end[2]==b[2]&&T::NearExit(orangeLane,path.end));
            const float high[]={b[0],b[1],blueLane.floor+44};
            assert(T::Crosses(blueLane,a,high,27.5f)&&!T::Crosses(blueLane,a,high,35.5f));
            // Contact at the lintel still leaves a horizontal retry.
            jump.start[2]=blueLane.floor+50+27.5f;
            T::RimHit rim;
            assert(T::ClipRim(blueLane,Q::Site::BBoxList,jump,T::kMask,rim)&&rim.top);
            assert(T::Reference(blueLane,Q::Site::BBoxList,rim.prefix,T::kMask,check));
            Q::Trace answer;
            for(unsigned i=0;i<3;++i){
                answer.start[i]=jump.start[i]+jump.offset[i];
                answer.end[i]=answer.start[i]+rim.prefix.delta[i];
            }
            auto face=impact;face.surface=123;
            assert(T::BindRim(blueLane,rim,face,12,answer));
            assert(answer.normal[2]==-1&&answer.normal[1]==0&&answer.fraction>0&&answer.fraction<1);
            assert(std::fabs(answer.end[2]+55.03125f+answer.distance)<.0001f);
        }
        double blocked=0;
        auto approach=[&](float x,float allowance){
            walk.start[0]=x;
            impact.end[0]=x+walk.delta[0]*impact.fraction;
            return T::Open(left,right,width,54.048,Q::Site::HullList,walk,impact,T::kMask,in,true,allowance,&blocked);
        };
        assert(!approach(-552,limit)&&blocked==-18);
        assert(!approach(-548,float(T::kSide))&&!approach(-548,T::PairedSideLimit(width,28.1)));
        walk.delta[0]=-2;
        assert(!approach(-548,limit)&&blocked==-16);
        walk.delta[0]=0;
        assert(approach(-548,limit)&&!blocked);
        T::Through(in,right,other);
        assert(in.clearance.extents[0]>=limit+16&&in.exitCheck.extents[1]>=limit+16);
        Q::Ray support;
        assert(T::Reference(in,Q::Site::HullList,walk,T::kMask,support));
        float a[]={-548,-1518,in.floor},b[]={-548,-1525,in.floor};
        assert(T::Crosses(in,a,b)&&T::RouteSweep(in,other,false,a,b,support));
        T::RoomPath path;
        assert(T::PlayerRoomPath(in,other,false,T::Room::Exit,a,b,path));
        assert(path.start[1]==-1414&&path.end[1]==-1414);
        float emerging[]={-777,-1414,other.floor};
        assert(T::NearExit(other,emerging));
        // W at yaw 150 degrees moves left and forward across the orange wall.
        walk.start[0]=-760;walk.start[1]=-1414.265f;
        walk.delta[0]=-6.351f;walk.delta[1]=3.667f;
        impact.normal[0]=1;impact.normal[1]=0;impact.end[0]=-764.96875f;
        impact.fraction=-4.96875f/walk.delta[0];
        impact.end[1]=walk.start[1]+walk.delta[1]*impact.fraction;
        assert(T::Open(right,left,width,54.048,Q::Site::HullList,walk,impact,T::kMask,in,true,limit));
        T::Through(in,left,other);
        assert(T::Reference(in,Q::Site::HullList,walk,T::kMask,support));
        walk.delta[1]=-3.667f;
        assert(!T::Reference(in,Q::Site::HullList,walk,T::kMask,support));

        // A box already inside the wall presses a jamb. The old fallback
        // returned an embedded BSP hit and lost the forward component too.
        for(const auto* room:{&in,&other})for(float sign:{-1.f,1.f})for(float rise:{0.f,18.f})
        {
            const unsigned n=room->axis,t=1-n;
            auto step=walk;
            step.start[n]=float(room->entry.center[n])+room->sign*9;
            step.start[t]=float(room->entry.center[t])+sign*15;
            step.start[2]=room->floor+35.5f+rise;
            step.delta[n]=(room==&in?-6.f:6.f)*room->sign;
            step.delta[t]=sign*2;
            T::RimHit rim;
            auto clip=[&]{return T::ClipRim(*room,Q::Site::HullList,step,T::kMask,rim);};
            assert(!T::Reference(*room,Q::Site::HullList,step,T::kMask,support));
            assert(clip()&&T::Reference(*room,Q::Site::HullList,rim.prefix,T::kMask,support));
            assert(T::WalkHull(*room,step)==(rise==0));
            Q::Trace clear,face;
            for(unsigned i=0;i<3;++i)
            {
                clear.start[i]=support.start[i]+support.offset[i];
                clear.end[i]=clear.start[i]+support.delta[i];
                face.start[i]=rim.wall.start[i]+rim.wall.offset[i];
                face.end[i]=face.start[i]+rim.wall.delta[i]*.5f;
            }
            Q::Trace answer;
            assert(T::Resolve(*room,rim.prefix,clear,12,answer));
            face.entity=12;face.fraction=.5f;face.normal[n]=float(room->sign);
            assert(!T::BindRim(*room,rim,face,12,answer)); // no live surface
            face.surface=123;
            assert(T::BindRim(*room,rim,face,12,answer));
            assert(answer.fraction>0&&answer.fraction<1&&answer.normal[t]==-sign&&answer.normal[n]==0);
            assert(std::fabs(room->Side(answer.end)-sign*(limit-.03125))<.0001);
            assert(std::fabs(answer.normal[t]*answer.end[t]-answer.distance-16.03125)<.0002);
            assert(answer.surface==123&&answer.entity==12&&!answer.startsolid);
            // The host retries the remainder parallel to the jamb.
            step.start[t]=answer.end[t];step.start[n]=answer.end[n];
            step.delta[n]*=1-answer.fraction;
            assert(clip()&&rim.fraction==0&&!rim.prefix.swept);
            step.delta[t]=0;
            assert(!clip()&&T::Reference(*room,Q::Site::HullList,step,T::kMask,support));
            step.delta[t]=-sign*2;
            assert(!clip()); // steering back into the opening
            step.delta[t]=sign*2;
            step.start[n]=float(room->entry.center[n])+room->sign*17;
            assert(!clip()); // still outside
        }
    }
    {
        // ssv1, cmd 3346/3361: stopped 5.957 units before collision,
        // with the visible face half a unit closer to the eye.
        const E::G::Frame face{{-534,-1520.46875,-65.96875},{0,90,0}};
        E::G::V eye{-534,-1515.01135254,-57.97},forward{0,-1,0};
        float depth=0;
        auto clip=[&](float zNear=7.f){
            return T::WallNearClip(lane,face,eye,forward,54.048,zNear,depth);
        };
        assert(clip()==1&&std::fabs(depth-5.45739746f)<.001f);
        assert(clip(.5f)==.5f);
        PortalTransitionDecision::SetPortalNearClipFixEnabled(false);
        assert(clip()==7);
        PortalTransitionDecision::SetPortalNearClipFixEnabled(true);
        forward.y=1;assert(clip()==7);forward.y=-1;
        eye.x-=20;assert(clip()==7);eye.x+=20;
        eye.y=face.center.y+16;assert(clip()==7);
        eye.y=face.center.y+.4;assert(clip()==.25f);
        eye.y=face.center.y-.1;assert(clip()==7);
    }
    T::Lane duck,duckExit;
    {
        auto approach=ray;
        approach.start[1]=float(blue.center.y)+17.5f;approach.delta[1]=-2.5f;
        approach.start[2]-=8;approach.extents[2]=27.5f;
        auto openDuck=[&](bool enabled){
            return T::Open(blue,orange,31.76,54.048,Q::Site::HullList,approach,wall,T::kMask,duck,enabled);
        };
        assert(!openDuck(true)); // standing offset left on the shorter box
        approach.offset[2]=-27.5f;
        assert(!openDuck(false)&&openDuck(true));
        T::Through(duck,orange,duckExit);
        assert(T::WalkHull(duck,approach)&&T::WalkHull(duckExit,approach));
        assert(!T::WalkHull(lane,approach)); // Standing-only trial remains unchanged.
        assert(duck.floor==lane.floor&&duckExit.floor==lane.floor&&duck.clearance.extents[2]==45);
        // Release crouch inside the aperture. The stationary occupancy test
        // must not advance the command. The following real walk can cross.
        auto stand=approach;
        stand.start[1]=float(blue.center.y)+2;
        stand.start[2]+=8;stand.extents[2]=35.5f;stand.offset[2]=-35.5f;
        stand.delta[0]=stand.delta[1]=0;stand.swept=0;
        Q::Ray shifted;
        assert(T::Reference(duck,Q::Site::UtilityHull,stand,T::kMask,shifted)&&!T::WalkHull(duck,stand));
        stand.delta[1]=-6;stand.swept=1;
        assert(T::Reference(duck,Q::Site::HullList,stand,T::kMask,shifted)&&T::WalkHull(duck,stand));
        stand.start[2]+=1;
        assert(!T::WalkHull(duck,stand)); // A raised step is not the grounded walk.
        stand.start[2]-=1;
        assert(T::Open(blue,orange,31.76,54.048,Q::Site::HullList,ray,wall,T::kMask,duck,true));
        T::Through(duck,orange,duckExit);
        assert(T::WalkHull(duck,approach)); // Standing approach followed by crouched motion.
        // Stage at the second visit's measured depth (~8) for one posture
        // drill. The crouched step retry must meet the same carrying wall.
        T::Lane stop=duck;
        stop.stop=T::kPostureStop;
        approach.start[0]=float(blue.center.x);approach.delta[0]=0;
        approach.start[1]=float(blue.center.y)+9;
        for(float rise:{0.f,18.f})
        {
            approach.start[2]=duck.floor+27.5f+rise;
            assert(T::CrouchApproach(duck,Q::Site::HullList,approach,T::kMask));
            assert(T::Reference(stop,Q::Site::HullList,approach,T::kMask,shifted));
            Q::Trace contact=wall,answer;
            contact.fraction=.4f;contact.distance=-1521;
            for(unsigned i=0;i<3;++i){
                contact.start[i]=shifted.start[i]+shifted.offset[i];
                contact.end[i]=contact.start[i]+shifted.delta[i]*contact.fraction;
            }
            assert(T::Resolve(stop,approach,contact,12,answer)&&stop.Depth(answer.end)==8);
        }
        approach.delta[1]=2;
        assert(!T::CrouchApproach(duck,Q::Site::HullList,approach,T::kMask)); // Retreat
        assert(!T::CrouchApproach(duck,Q::Site::HullList,stand,T::kMask));
        stand.start[1]=float(blue.center.y)+8;stand.delta[1]=-5;
        assert(T::Reference(duck,Q::Site::HullList,stand,T::kMask,shifted)&&T::WalkHull(duck,stand));
        assert(duck.Depth(shifted.start)==40); // Open reference, no staged stop
    }
    Q::Ray support;Q::Trace answer;
    auto query=[&](Q::Site site){return T::Reference(lane,site,ray,T::kMask,support);};
    auto host=[&](float fraction) {
        Q::Trace t;t.fraction=fraction;
        for(unsigned i=0;i<3;++i){t.start[i]=support.start[i]+support.offset[i];t.end[i]=t.start[i]+fraction*support.delta[i];}
        if(fraction<1){t.entity=12;t.surface=123;t.normal[1]=1;t.distance=-1521;}
        return t;
    };
    assert(query(Q::Site::HullList)&&T::Resolve(lane,ray,host(1),12,answer));
    assert(lane.Depth(answer.end)<16&&lane.Depth(answer.end)>4);
    ray.start[1]=-1512.96875f;ray.delta[1]=-8;ray.delta[0]=0;
    assert(query(Q::Site::HullList)&&!T::Resolve(lane,ray,host(1),12,answer));
    assert(T::Resolve(lane,ray,host(.5f),12,answer)&&lane.Depth(answer.end)==4&&answer.distance==-1533);
    ray.start[1]=answer.end[1];ray.delta[1]=0;ray.swept=0;
    assert(query(Q::Site::Position)&&T::Resolve(lane,ray,host(1),12,answer));
    ray.delta[2]=-2;ray.swept=1;assert(query(Q::Site::BBoxDirect));
    auto floor=host(0);floor.normal[1]=0;floor.normal[2]=1;floor.distance=-120;
    assert(T::Resolve(lane,ray,floor,12,answer)&&answer.surface==123&&answer.distance==-120);
    ray.delta[2]=0;ray.delta[1]=7;
    assert(query(Q::Site::HullList)&&T::Resolve(lane,ray,host(1),12,answer)&&lane.Depth(answer.end)==11);
    assert(!query(Q::Site::Other));ray.start[0]+=20;assert(!query(Q::Site::HullList));
    // Same wall normals as the paired 5C run. Carry the actual overshoot to
    // orange and keep supporting the trailing half of the standing box.
    ray.start[0]=float(blue.center.x);
    float before[]={ray.start[0],float(blue.center.y+2),lane.floor};
    float after[]={ray.start[0],float(blue.center.y-3),lane.floor};
    assert(!T::Crosses(lane,before,after));
    T::Lane out;
    T::Through(lane,orange,out);
    {
        // ssv1 brush 6 on the orange side, clipped at the production front
        // plane. The wide lane touches it, only one approach actually fits.
        namespace G=PortalGroupGeometry;
        namespace C=PortalConvexSweep;
        G::Frame corner=orange;corner.center.y=-1499;
        T::Lane in=lane,exitLane;
        T::Through(in,corner,exitLane);
        G::Piece wallPart;
        const auto brick=G::Box({-781,-1553,-120},{-113,-1521,16},6);
        const G::Plane front{{-1,0,0},-corner.center.x-.1,{-1,-1,-1,-1,G::Cut::WorldFront}};
        assert(G::Clip(brick,{front},wallPart)==G::Result::Ok);
        C::Shape shape;assert(C::PreparePoints(wallPart.vertices,shape));
        auto hits=[&](const Q::Ray& sweep) {
            C::Result result;
            assert(C::Sweep(shape,G::Link(blue,corner),sweep,result));
            return result.intersects;
        };
        Q::Ray sweep;
        assert(hits(in.clearance));
        assert(T::RouteSweep(in,exitLane,false,before,after,sweep)&&!hits(sweep));
        assert(sweep.extents[0]==16&&sweep.extents[1]==16&&sweep.extents[2]==45);
        float edge[]={before[0]-10,before[1],before[2]};
        assert(T::RouteSweep(in,exitLane,false,edge,edge,sweep)&&hits(sweep));
        assert(T::RouteSweep(in,exitLane,false,before,edge,sweep)&&hits(sweep));
        assert(sweep.extents[0]==21&&sweep.start[0]==before[0]-5);
        float away[]={float(corner.center.x+4),-1509,exitLane.floor};
        assert(T::RouteSweep(in,exitLane,true,away,away,sweep)&&hits(sweep));
        away[1]=-1499;
        assert(T::RouteSweep(in,exitLane,true,away,away,sweep)&&!hits(sweep));
        edge[0]-=3;
        assert(!T::RouteSweep(in,exitLane,false,edge,after,sweep));
    }
    {
        // CategorizePosition starts the standing hull four units above
        // the feet. Both faces in this ssv1 pair are on brush 0, z=-120.
        Q::Ray down{};
        down.start[0]=float(orange.center.x)+8;down.start[1]=float(orange.center.y)+3;
        down.start[2]=lane.floor+4+33.5f;down.delta[2]=-24;
        down.extents[0]=down.extents[1]=16;down.extents[2]=33.5f;
        down.offset[2]=-33.5f;down.swept=1;
        Q::Ray scene;
        assert(T::FloorRay(lane,out,true,Q::Site::HullList,down,scene));
        assert(lane.Depth(scene.start)==-8&&lane.Side(scene.start)==3);
        auto plane=[](const Q::Ray& q,float t){
            Q::Trace p;p.entity=12;p.contents=1;p.normal[2]=1;p.distance=-120;p.planeMeta=2;
            p.surfaceProps=35;p.surfaceFlags=2048;p.fraction=t;
            for(int i=0;i<3;++i){p.start[i]=q.start[i]+q.offset[i];p.end[i]=p.start[i]+q.delta[i]*t;}
            return p;
        };
        auto face=plane(scene,4.03125f/24);
        auto live=plane(down,4.f/24);live.surface=123;
        auto result=live;
        assert(!T::BindFloor(down,scene,face,live,12,result));
        assert(result.surface==123&&result.end[2]==lane.floor&&result.end[0]==down.start[0]);
        assert(result.fraction==live.fraction&&result.fraction!=face.fraction);
        // In 5E-3 every sample was spent on the first BBox of a movement.
        // Its earlier call must leave the ground check available.
        T::FloorWindow checks;
        assert(!checks.Take(Q::Site::BBoxList)&&checks.Take(Q::Site::HullList));
        assert(!checks.Take(Q::Site::HullList)&&checks.Take(Q::Site::BBoxList));
        assert(!checks.Take(Q::Site::BBoxDirect)&&!checks.Take(Q::Site::HullDirect));
        auto low=down;
        low.start[2]-=8;low.extents[2]=25.5f;low.offset[2]=-25.5f;
        Q::Ray lowScene,reference;
        assert(!T::Reference(out,Q::Site::HullList,low,T::kMask,reference));
        assert(!T::WalkHull(duckExit,low));
        assert(T::FloorRay(duck,duckExit,true,Q::Site::HullList,down,lowScene));
        assert(!T::Reference(duckExit,Q::Site::BBoxList,low,T::kMask,reference));
        assert(T::Reference(duckExit,Q::Site::HullList,low,T::kMask,reference));
        assert(T::FloorRay(duck,duckExit,true,Q::Site::HullList,low,lowScene));
        assert(lowScene.start[2]==low.start[2]&&lowScene.extents[2]==25.5f);
        auto lowLive=plane(low,4.f/24);lowLive.surface=123;
        assert(!T::BindFloor(low,lowScene,plane(lowScene,4.03125f/24),lowLive,12,lowLive));
        assert(lowLive.end[2]==lane.floor);
        low.start[2]-=1;
        assert(!T::Reference(duckExit,Q::Site::HullList,low,T::kMask,reference));
        low.start[2]=lane.floor+2+27.5f;low.extents[2]=27.5f;low.offset[2]=-27.5f;low.delta[2]=-20;
        assert(T::FloorRay(duck,duckExit,true,Q::Site::BBoxList,low,lowScene));
        assert(!T::FloorRay(duck,duckExit,true,Q::Site::HullList,low,lowScene));
        face.surfaceProps=17;
        assert(T::BindFloor(down,scene,face,live,12,result)&&result.surfaceProps==35);
        face.surfaceProps=35;face.distance+=1;
        assert(T::BindFloor(down,scene,face,live,12,result));
        face.distance=-120;face.startsolid=1;
        assert(T::BindFloor(down,scene,face,live,12,result));
        down.start[0]=float(blue.center.x);down.start[1]=float(blue.center.y)+6;
        down.extents[2]=35.5f;down.offset[2]=-35.5f;down.start[2]=lane.floor+35.5f;
        assert(T::FloorRay(lane,out,false,Q::Site::BBoxList,down,scene)&&scene.start[1]==down.start[1]);
        live=plane(down,0);live.surface=123;
        assert(!T::BindFloor(down,scene,plane(scene,.03125f/24),live,12,live)&&live.fraction==0);
        down.delta[0]=1;
        assert(!T::FloorRay(lane,out,true,Q::Site::HullList,down,scene));
    }
    // The old lane extends 28 units to either side and 80 into the room.
    // A nearby crate can intersect that lane without touching the actual
    // standing footprint. Preserve the player's offset through a quarter turn.
    {
        T::RoomPath path;
        float a[]={before[0]+2,before[1],before[2]},b[]={after[0]+5,after[1],after[2]};
        assert(T::PlayerRoomPath(lane,out,false,T::Room::Exit,a,b,path));
        assert(out.Depth(path.start)==16.125&&out.Depth(path.end)==16.125);
        assert(out.Side(path.start)==2&&out.Side(path.end)==5&&path.start[2]==lane.floor);
        Q::Trace native{};
        for(int i=0;i<3;++i){native.start[i]=path.start[i];native.end[i]=path.end[i];}
        assert(T::ClassifyRoomTrace(path,native,12,17)==T::Contact::Near);
        native.entity=42;native.startsolid=1;native.allsolid=1;native.fraction=0;
        assert(T::ClassifyRoomTrace(path,native,12,17)==T::Contact::Blocked);
        native.startsolid=native.allsolid=0;native.fraction=.5f;
        assert(T::ClassifyRoomTrace(path,native,12,17)==T::Contact::Blocked);
        native.entity=12;
        assert(T::ClassifyRoomTrace(path,native,12,17)==T::Contact::Unknown);
        native.entity=0;native.fraction=1;native.end[1]+=1;
        assert(T::ClassifyRoomTrace(path,native,12,17)==T::Contact::Unknown);
        float exiting[]={float(orange.center.x+21),float(orange.center.y+4),out.floor};
        assert(T::PlayerRoomPath(lane,out,true,T::Room::Exit,path.start,exiting,path)&&out.Depth(path.end)==21);
        b[0]+=13;
        assert(!T::PlayerRoomPath(lane,out,false,T::Room::Exit,a,b,path));
        const T::ContactRecord first{T::Contact::Blocked,148,148};
        assert(!first.ChangedOwner(first));
        assert(first.ChangedOwner({T::Contact::Blocked,148,148+4096}));
        assert(first.ChangedOwner({T::Contact::Blocked,149,148}));
        assert(!first.ChangedOwner({T::Contact::Empty,UINT32_MAX,UINT32_MAX}));
    }
    {
        // The same physical box beside blue must see the same footprint
        // whether blue is the entrance, the exit, or behind the player.
        const E::G::Frame left{{-534,-1520.96875,-65.96875},{0,90,0}};
        const E::G::Frame right{{-780.96875,-1400,-65.96875},{0,0,0}};
        T::Lane in=lane,remote{};
        in.entry=left;
        T::Through(in,right,remote);
        float enter[]={-534,-1501,in.floor},inside[]={-534,-1513,in.floor};
        T::RoomPath path;
        assert(T::PlayerRoomPath(in,remote,false,T::Room::Entrance,enter,inside,path));
        assert(path.start[1]==-1501&&path.end[1]==-1504.84375f&&path.end[0]==-534);
        float outside[]={-761,-1400,in.floor};
        assert(T::PlayerRoomPath(in,remote,true,T::Room::Entrance,outside,outside,path));
        assert(path.end[0]==-534&&path.end[1]==-1504.84375f);
        auto reverse=ray;
        reverse.start[0]=-761;reverse.start[1]=-1389;reverse.delta[0]=-6;reverse.delta[1]=0;
        Q::Trace orangeWall=wall;
        orangeWall.normal[1]=0;orangeWall.normal[0]=1;orangeWall.end[0]=-764.96875f;
        assert(T::Open(right,left,31.76,54.048,Q::Site::HullList,reverse,orangeWall,T::kMask,in,true));
        T::Through(in,left,remote);
        // 5E-11, cmd 3162 and 3313. Backing out through blue, looking
        // towards its face, the orange entrance cannot protect this view.
        auto blueFace=left,orangeFace=right;
        blueFace.center.y+=.5;orangeFace.center.x+=.5;
        for(double y:{-1520.16748,-1520.16846,-1516.014,-1513.846})
        {
            const E::G::V atBlue{-534,y,-57.97};
            float depth=0;
            assert(T::WallNearClip(in,orangeFace,atBlue,{0,-1,0},54.048,7,depth)==7);
            const float clip=T::WallNearClip(remote,blueFace,atBlue,{0,-1,0},54.048,7,depth);
            assert(clip<depth&&clip<=1);
            assert(T::WallNearClip(remote,blueFace,atBlue,{0,1,0},54.048,7,depth)==7);
        }
        float atOrange[]={-761,-1389,in.floor};
        assert(T::PlayerRoomPath(in,remote,false,T::Room::Exit,atOrange,outside,path));
        assert(path.start[0]==-523&&path.start[1]==-1504.84375f);
        assert(path.end[0]==-534&&path.end[1]==-1504.84375f);
        assert(std::fabs(path.start[0]+491)<36&&std::fabs(path.end[0]+491)>36);
        atOrange[1]=-1387;
        assert(!T::PlayerRoomPath(in,remote,false,T::Room::Entrance,atOrange,outside,path));
    }
    assert(T::Crosses(lane,before,after)&&!T::Crosses(lane,after,before));
    ray.start[1]=before[1];ray.delta[1]=-5;
    assert(query(Q::Site::HullList)&&T::Resolve(lane,ray,host(1),12,answer));
    assert(lane.Depth(answer.end)==-3);
    const auto pose=E::G::Link(orange,blue);
    const auto point=E::G::Add(E::G::Apply(pose.rotation,{after[0],after[1],after[2]}),pose.origin);
    const auto velocity=E::G::Apply(pose.rotation,{0,-150,0});
    float exitPoint[]={float(point.x),float(point.y),float(point.z)};
    assert(T::NearExit(out,exitPoint)&&out.Depth(exitPoint)==3&&exitPoint[2]==lane.floor);
    assert(velocity.x==150&&std::fabs(velocity.y)<.001&&!T::NearExit(out,before));
    ray.start[0]=exitPoint[0];ray.start[1]=exitPoint[1];ray.delta[0]=7;ray.delta[1]=0;
    assert(T::Reference(out,Q::Site::HullList,ray,T::kMask,support));
    assert(T::Resolve(out,ray,host(1),12,answer)&&out.Depth(answer.end)==10);
    after[0]+=13;assert(!T::Crosses(lane,before,after));
    T::Crossing once;
    assert(once.Reserve(true,0)==T::Action::Decline);
    assert(once.Reserve(true,2832)==T::Action::Commit&&once.Reserve(true,2832)==T::Action::Replay);
    assert(once.Reserve(false,2832)==T::Action::Predict&&once.Reserve(false,2832)==T::Action::Replay);
    assert(once.Reserve(true,2833)==T::Action::Decline&&once.Reserve(false,2833)==T::Action::Decline);
    // Two separate visits are not a prediction replay. A late command
    // from the previous passage may not open the next entrance.
    assert(!once.Rearm(2836,0)&&!once.Rearm(2832,2836));
    assert(once.Rearm(2836,2837)&&once.finishedThrough==2837);
    assert(once.Reserve(false,2832)==T::Action::Decline&&once.Reserve(true,2837)==T::Action::Decline);
    for(int n:{2917,3060})
    {
        assert(once.Reserve(false,n)==T::Action::Predict);
        assert(!once.Rearm(n+4,n+4));
        assert(once.Reserve(true,n)==T::Action::Commit);
        assert(once.Reserve(true,n)==T::Action::Replay);
        assert(once.Rearm(n+4,n+4));
    }
    T::Crossing predicted;
    assert(predicted.Reserve(false,2832)==T::Action::Predict&&predicted.Reserve(true,2832)==T::Action::Commit);
    std::puts("Entry, ground, exit corner, retreat, repeat crossings and late command checks passed");
}
