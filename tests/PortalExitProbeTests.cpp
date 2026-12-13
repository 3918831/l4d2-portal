#include "../src/Portal/PortalExitProbe.h"
#include "../src/Portal/PortalEntryTrial.h"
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
    std::puts("Standing entry, retreat, exit support, repeat crossings and late command checks passed");
}
