#include "../src/Portal/PortalTrialCrossing.h"
#include "../src/Portal/PortalTransform.h"
#include "../src/SDK/L4D2/Interfaces/GameMovement.h"
#include <cassert>
#include <cmath>
#include <cstdio>

namespace T=PortalEntryTrial;
using Action=T::Action;
using PortalTrialCrossing::Session;
using Side=PortalTransitionSide;

// Link the production movement implementation with a counted host boundary.
// No game process, prediction history, native player or eye state is involved.
static int publications=0,lastPublished=0;
static Side lastEntry=Side::None;
static bool publishOK=true;
static int identity;
static auto* const local=reinterpret_cast<C_TerrorPlayer*>(&identity);
bool Session::Publish(C_TerrorPlayer* player,const matrix3x4_t&,const T::Lane&,
    const Vector&,const QAngle&,const Vector&,unsigned epoch,int number,Side standingEntry)
{
    assert(player==local&&epoch);
    ++publications;lastPublished=number;lastEntry=standingEntry;
    eye=publishOK;
    return publishOK;
}

int main()
{
    // ssv1, portal_entry_probe_20261214_161700_3552_1.jsonl, two distinct
    // approaches. Each prediction pass receives restored input, not output.
    T::Lane in,out;
    in.entry={{-534,-1520.96875,-65.96875},{0,90,0}};
    in.axis=1;in.floor=-119.96875f;
    T::Through(in,{{-780.96875,-1400,-65.96875},{0,0,0}},out);
    struct Sample { int cmd,done; float x,y,vx,vy,yaw,exitX,exitY,exitYaw; };
    const Sample cases[]={
        {2652,2697,-535.0979f,-1525.66089f,-8.10607815f,-219.851059f,-93.828064f,-776.276611f,-1401.0979f,-3.828064f},
        {2838,2882,-534.298035f,-1525.66382f,4.60693312f,-219.953598f,-87.55793f,-776.273682f,-1400.2981f,2.44207f}
    };
    auto close=[](float x,float y){return std::fabs(x-y)<.001f;};
    Session s;
    for(const auto& v:cases)
    {
        const int count=publications;
        const unsigned epoch=0x80000001u+s.completed;
        CMoveData input{};
        input.SetAbsOrigin(Vector(v.x,v.y,in.floor));
        input.m_vecVelocity=Vector(v.vx,v.vy,0);
        input.m_vecViewAngles.y=input.m_vecAbsViewAngles.y=input.m_vecAngles.y=v.yaw;
        auto run=[&](bool server,Action expected)
        {
            auto move=input;
            assert(s.Apply(server,v.cmd,epoch,local,in,out,move,Side::Blue)==expected);
            assert(close(move.GetAbsOrigin().x,v.exitX)&&close(move.GetAbsOrigin().y,v.exitY));
            assert(close(move.m_vecVelocity.x,-v.vy)&&close(move.m_vecVelocity.y,v.vx));
            assert(close(move.m_vecViewAngles.y,v.exitYaw)&&close(move.m_vecAbsViewAngles.y,v.exitYaw)
                &&close(move.m_vecAngles.y,v.exitYaw));
        };
        if(count==1)
        {
            run(false,Action::Predict);run(false,Action::Replay);
            assert(publications==count&&!s.committed&&!s.eye);
        }
        run(true,Action::Commit);
        run(true,Action::Replay);
        run(false,count?Action::Replay:Action::Predict);
        run(false,Action::Replay);
        assert(s.committed&&s.eye&&publications==count+1&&lastPublished==v.cmd);
        // A new prediction can see a changed obstruction after the server
        // already committed. Reject this movement only, then allow correction.
        const float before[]={-534,-1518.332f,in.floor};
        auto blocked=input;
        s.CancelStep(in,before,blocked);
        assert(blocked.GetAbsOrigin().y==before[1]&&blocked.m_vecVelocity.y==0);
        if(s.declined||!s.committed||!s.eye){std::puts("Prediction rejection cancelled an existing commit");return 1;}
        run(false,Action::Replay);
        assert(s.Rearm(v.done,v.done));
        auto late=input;
        assert(s.Apply(true,v.cmd,epoch,local,in,out,late,Side::Blue)==Action::Decline);
        assert(s.Apply(false,v.cmd,epoch,local,in,out,late,Side::Blue)==Action::Decline);
        assert(late.GetAbsOrigin().x==v.x&&publications==count+1);
    }
    assert(s.completed==2&&publications==2);
    // A failed publication must not be retried as a fresh command or be
    // mistaken for a successful replay.
    Session failed;
    publishOK=false;
    CMoveData rejected{};
    rejected.SetAbsOrigin(Vector(cases[0].x,cases[0].y,in.floor));
    for(int attempt=0;attempt<2;++attempt)
        assert(failed.Apply(true,2652,1,local,in,out,rejected,Side::Blue)==Action::Decline);
    assert(publications==3&&!failed.committed&&!failed.eye&&rejected.GetAbsOrigin().y==cases[0].y);
    const float stop[]={-534,-1518,in.floor};
    failed.CancelStep(in,stop,rejected);
    assert(failed.declined&&!failed.Rearm(2697,2697));
    // 5E-11, pid 2976. Both orange returns were backwards, keeping the
    // preceding yaw. The camera must receive the actual committed side.
    publishOK=true;
    Session paired;
    const int initial=publications;
    float yaw=-90;
    const int commands[]={3085,3162,3238,3313};
    const float origins[]={-1525.67554f,-781.770081f,-1525.67664f,-781.768982f};
    for(int step=0;step<4;++step)
    {
        const bool reverse=step%2!=0;
        const auto side=reverse?Side::Orange:Side::Blue;
        auto entrance=reverse?out:in;
        T::Lane exit;
        T::Through(entrance,reverse?in.entry:out.entry,exit);
        CMoveData input{};
        input.SetAbsOrigin(reverse?Vector(origins[step],-1400,in.floor):Vector(-534,origins[step],in.floor));
        input.m_vecVelocity=reverse?Vector(-220,0,0):Vector(0,-220,0);
        input.m_vecViewAngles.y=input.m_vecAbsViewAngles.y=input.m_vecAngles.y=yaw;
        const int number=commands[step];
        const unsigned epoch=0x80000001u+step;
        auto server=input,client=input,late=input;
        if(step)assert(paired.Apply(false,paired.command.finishedThrough,epoch,local,entrance,exit,late,side)==Action::Decline);
        assert(paired.Apply(false,number,epoch,local,entrance,exit,client,side)==Action::Predict);
        assert(publications==initial+step);
        assert(paired.Apply(true,number,epoch,local,entrance,exit,server,side)==Action::Commit);
        assert(lastEntry==side);
        yaw=server.m_vecViewAngles.y;
        assert(close(yaw,reverse?-90.f:0.f)&&close(client.m_vecViewAngles.y,yaw));
        assert(close(server.m_vecVelocity[exit.axis],220.f)&&close(client.m_vecVelocity[exit.axis],220.f));
        const int clear=number+(reverse?4:3);
        assert(paired.Rearm(clear,clear)&&publications==initial+step+1);
    }
    assert(paired.completed==4);
    // 5E-12. Strafe into blue 14 units from centre, then walk through
    // orange at 30 degrees to its normal. Preserve the tangential speed.
    for(const auto side:{Side::Blue,Side::Orange})
    {
        const bool strafe=side==Side::Blue;
        auto entrance=strafe?in:out;
        entrance.sideLimit=T::PairedSideLimit(31.7610981,31.7610981);
        T::Lane exit;
        T::Through(entrance,strafe?out.entry:in.entry,exit);
        CMoveData input{};
        input.SetAbsOrigin(strafe?Vector(-548,-1524.96875f,in.floor):Vector(-784.96875f,-1399.85f,in.floor));
        input.m_vecVelocity=strafe?Vector(0,-220,0):Vector(-190.52559f,110,0);
        input.m_vecViewAngles.y=input.m_vecAbsViewAngles.y=input.m_vecAngles.y=strafe?0.f:150.f;
        const int cmd=strafe?3400:3500;
        const unsigned epoch=0x80000001u+paired.completed;
        for(bool server:{true,false})
        {
            auto move=input;
            assert(paired.Apply(server,cmd,epoch,local,entrance,exit,move,side)==(server?Action::Commit:Action::Predict));
            assert(close(move.m_vecViewAngles.y,strafe?90.f:60.f));
            assert(close(move.m_vecVelocity.x,strafe?220.f:110.f));
            assert(close(move.m_vecVelocity.y,strafe?0.f:190.52559f));
            assert(close(move.GetAbsOrigin().x,strafe?-776.96875f:-533.85f));
            assert(close(move.GetAbsOrigin().y,strafe?-1414.f:-1516.96875f));
        }
        assert(paired.Rearm(cmd+4,cmd+4));
    }
    assert(paired.completed==6&&publications==initial+6);
    // A level quarter turn during descent rotates only horizontal speed.
    // Restoring the same input for prediction must preserve height and fall.
    {
        Session drop;
        T::Lane from=in,to;
        from.motion=T::Motion::Full;from.clearance.extents[2]=53.9f;
        T::Through(from,out.entry,to);
        for(bool server:{true,false})
        {
            CMoveData move{};
            move.SetAbsOrigin(Vector(-534,-1524.96875f,from.floor+12));
            move.m_vecVelocity=Vector(0,-220,-220);
            const auto action=drop.Apply(server,3600,0x80000010u,local,from,to,move,Side::None);
            assert(action==(server?Action::Commit:Action::Predict));
            assert(close(move.GetAbsOrigin().x,-776.96875f)&&close(move.GetAbsOrigin().z,to.floor+12));
            assert(close(move.m_vecVelocity.x,220)&&close(move.m_vecVelocity.z,-220));
        }
        assert(publications==initial+7&&lastEntry==Side::None);
    }
    // L4D2 limits axes separately. Do not normalize the rotated output
    // to the Portal reference's 1000 u/s or lose the vertical component.
    {
        Session fast;
        T::Lane from=in,to;
        from.motion=T::Motion::Extended;from.clearance.extents[2]=53.9f;from.allowCrouch=true;
        T::Through(from,out.entry,to);
        const int prior=publications;
        for(bool server:{true,false})
        {
            CMoveData move{};
            move.SetAbsOrigin(Vector(-534,-1608.34375f,from.floor+39));
            move.m_vecVelocity=Vector(0,-3500,169.8f);
            assert(fast.Apply(server,3700,0x80000011u,local,from,to,move,Side::Blue)
                ==(server?Action::Commit:Action::Predict));
            assert(close(move.GetAbsOrigin().x,-693.59375f)&&close(move.m_vecVelocity.x,3500.f)
                &&close(move.m_vecVelocity.z,169.8f));
        }
        assert(publications==prior+1);
    }
    // Turn twice while the body is still in the same pair. No new world
    // approach occurs between these passes. Prediction can run first.
    {
        Session turn;
        const int prior=publications;
        for(int step=0;step<3;++step)
        {
            const bool linked=step==1;
            const int cmd=5000+step*15;
            const auto side=linked?Side::Orange:Side::Blue;
            auto source=linked?out:in;
            source.stop=in.stop;
            const auto& destination=linked?in:out;
            CMoveData input{};
            input.SetAbsOrigin(linked?Vector(-783.96875f,-1400,in.floor):Vector(-534,-1523.96875f,in.floor));
            input.m_vecVelocity=linked?Vector(-165,0,0):Vector(0,-165,0);
            input.m_vecViewAngles.y=input.m_vecAbsViewAngles.y=input.m_vecAngles.y=linked?0.f:-90.f;
            assert(turn.CanReturn(cmd)==(step!=0));
            auto execute=[&](bool server,bool returning,Action expected){
                auto move=input;
                assert(turn.Apply(server,cmd,step+1,local,source,destination,move,side,returning)==expected);
                assert(close(move.m_vecVelocity[destination.axis],165.f));
                assert(close(move.GetAbsOrigin()[destination.axis],float(destination.entry.center[destination.axis])+3.f));
            };
            const bool serverFirst=step!=1;
            execute(serverFirst,step!=0,serverFirst?Action::Commit:Action::Predict);
            assert(!turn.CanReturn(cmd+1));
            execute(!serverFirst,false,serverFirst?Action::Predict:Action::Commit);
            execute(true,false,Action::Replay);
            assert(turn.reversed==linked&&turn.completed==unsigned(step)&&!turn.CanReturn(cmd));
            assert(turn.CanReturn(cmd+1)&&lastEntry==side&&publications==prior+step+1);
            auto late=input;
            assert(turn.Apply(false,cmd-1,step+1,local,source,destination,late,side,true)==Action::Decline);
        }
        assert(turn.Rearm(5034,5034)&&turn.completed==3&&!turn.reversed);
    }
    // ssv1 platform. Feet enter on the first step. The centre follows
    // later and the eye is still above the exit when the body commits.
    {
        const T::G::Frame floor{{-64,322,-119.96875},{270,0,0}};
        const T::G::Frame ceiling{{192,322,127.96875},{90,0,0}};
        T::Q::Ray step{};
        step.start[0]=-64;step.start[1]=322;step.start[2]=-110+T::kStandingHalf;
        step.extents[0]=step.extents[1]=16;step.extents[2]=T::kStandingHalf;
        step.offset[2]=-T::kStandingHalf;step.delta[2]=-16;step.swept=1;
        T::Q::Trace face{};
        face.normal[2]=1;face.fraction=9.96875f/16;
        const auto site=T::Q::Site::BBoxList;
        assert(!T::OpenDrop(ceiling,floor,site,step,face,T::kMask,in,out));
        assert(!T::OpenDrop(floor,ceiling,T::Q::Site::HullList,step,face,T::kMask,in,out));
        assert(T::OpenDrop(floor,ceiling,site,step,face,T::kMask,in,out));
        const float p0[]={-64,322,-110},p1[]={-64,322,-126},p2[]={-64,322,-142},p3[]={-64,322,-160};
        assert(!T::Crosses(in,p0,p1)&&!T::Crosses(in,p1,p2)&&T::Crosses(in,p2,p3));
        assert(!T::Crosses(in,p2,p3,27.5f));
        T::RoomPath path{};
        assert(T::PlayerRoomPath(in,out,false,T::Room::Exit,p2,p3,path));
        assert(close(path.start[0],192)&&close(path.end[2]+71,127.84375f));
        assert(T::PlayerRoomPath(in,out,false,T::Room::Entrance,p2,p3,path));
        assert(close(path.end[2],-119.84375f));
        T::Q::Ray ref{};
        step.start[2]=p2[2]+T::kStandingHalf;step.delta[2]=-18;
        assert(T::Reference(in,site,step,T::kMask,ref));
        assert(ref.start[2]+ref.delta[2]-T::kStandingHalf>floor.center.z);
        T::Q::Trace support{},answer{};
        for(int i=0;i<3;++i)
        {
            support.start[i]=ref.start[i]+ref.offset[i];
            support.end[i]=support.start[i]+ref.delta[i];
        }
        assert(T::Resolve(in,step,support,1,answer)&&close(answer.end[2],p3[2]));
        support.startsolid=1;
        assert(!T::Resolve(in,step,support,1,answer));
        const auto prior=publications;
        Session drop;
        for(bool server:{true,false})
        {
            CMoveData move{};
            move.SetAbsOrigin(Vector(-64,322,-160));move.m_vecVelocity=Vector(0,0,-540);
            move.m_vecViewAngles.y=move.m_vecAbsViewAngles.y=move.m_vecAngles.y=-90;
            assert(drop.Apply(server,6001,1,local,in,out,move,Side::Blue)==(server?Action::Commit:Action::Predict));
            const auto p=move.GetAbsOrigin();
            assert(close(p.x,192)&&close(p.y,322)&&close(p.z,87.9375f)&&close(move.m_vecVelocity.z,-540));
            assert(p.z+T::kStandingHalf<ceiling.center.z&&p.z+62>ceiling.center.z);
            step.start[0]=p.x;step.start[2]=p.z+T::kStandingHalf;
            assert(T::Reference(out,site,step,T::kMask,ref)&&ref.start[2]+T::kStandingHalf<ceiling.center.z);
        }
        assert(publications==prior+1);
        // Same release, but the exit is now directly above the entrance.
        // No rearm until both domains report full head clearance.
        const T::G::Frame overhead{{-64,322,127.96875},{90,0,0}};
        assert(T::DropPasses(floor,ceiling)==1&&T::DropPasses(floor,overhead)==2);
        assert(!T::DropPasses(floor,{{-64.5,322,127.96875},{90,0,0}}));
        assert(drop.Rearm(6003,6003));
        step.start[0]=-64;step.start[2]=-107.84028f+T::kStandingHalf;
        step.delta[2]=-26.22222f;face.fraction=12.12847f/26.22222f;
        assert(T::OpenDrop(floor,overhead,site,step,face,T::kMask,in,out));
        const float before[]={-64,322,-134.0625f},after[]={-64,322,-161.17361f};
        assert(T::Crosses(in,before,after)&&!T::NearExit(out,before));
        for(bool server:{true,false})
        {
            CMoveData move{};
            move.SetAbsOrigin(Vector(-64,322,after[2]));move.m_vecVelocity=Vector(0,0,-826.6667f);
            assert(drop.Apply(server,6012,2,local,in,out,move,Side::Blue)==(server?Action::Commit:Action::Predict));
            assert(close(move.GetAbsOrigin().z,86.76389f)&&close(move.m_vecVelocity.z,-826.6667f));
        }
        assert(drop.Rearm(6014,6014)&&drop.completed==2&&publications==prior+2);

        // One release on ssv1. Exercise both the first-contact and the
        // already-overlapping sweeps, with a new command after each full exit.
        Session series;
        float feet=16.5f, speed=0;
        unsigned capped=0, immediate=0;
        bool open=false;
        for(int tick=1;tick<=150&&series.completed<T::kCapPasses;++tick)
        {
            speed=std::fmin(3500.f,speed+800.f/60);
            step.start[2]=feet+T::kStandingHalf;
            step.delta[2]=-speed/30;
            speed=std::fmin(3500.f,speed+800.f/60);
            const float next=feet+step.delta[2];
            if(next<floor.center.z)
            {
                if(!open)
                {
                    face.fraction=(float(floor.center.z)-feet)/step.delta[2];
                    assert(T::OpenDrop(floor,overhead,site,step,face,T::kMask,in,out));
                    open=true;
                }
                assert(T::Reference(in,site,step,T::kMask,ref));
                assert(ref.start[2]+ref.delta[2]-T::kStandingHalf>floor.center.z);
                assert(ref.start[2]+T::kStandingHalf<overhead.center.z);
                if(step.delta[2]<-T::kShortStep)
                    assert(!T::Reference(in,T::Q::Site::ServerLoop,step,T::kMask,ref));
                const float a[]={-64,322,feet},b[]={-64,322,next};
                assert(T::PlayerRoomPath(in,out,false,T::Room::Entrance,a,b,path));
                assert(T::PlayerRoomPath(in,out,false,T::Room::Exit,a,b,path));
                if(next+T::kStandingHalf<floor.center.z)
                {
                    assert(T::Crosses(in,a,b)&&!T::NearExit(out,a));
                    const int cmd=7000+tick;
                    float mapped=0;
                    for(bool server:{true,false})
                    {
                        CMoveData move{};
                        move.SetAbsOrigin(Vector(-64,322,next));move.m_vecVelocity=Vector(0,0,-speed);
                        assert(series.Apply(server,cmd,tick,local,in,out,move,Side::Blue)
                            ==(server?Action::Commit:Action::Predict));
                        mapped=move.GetAbsOrigin().z;
                        assert(close(mapped,next+247.9375f)&&close(move.m_vecVelocity.z,-speed));
                        if(server)assert(!series.Rearm(cmd,cmd,true));
                    }
                    if(speed==3500)++capped;
                    const bool clear=mapped+71.f<=overhead.center.z-.125;
                    immediate+=clear;
                    assert(!series.Rearm(cmd,cmd));
                    if(clear)assert(series.Rearm(cmd,cmd,true));
                    feet=mapped;open=false;
                    continue;
                }
            }
            if(series.committed&&next+71.f<=overhead.center.z-.125)
                assert(series.Rearm(7000+tick,7000+tick,true));
            feet=next;
        }
        assert(series.completed==34&&capped==3&&immediate>0&&publications==prior+2+34);
        step.delta[2]=-118;
        assert(!T::DropMove(site,step,T::kMask));
    }
    {
        // ssv1, z=23.25 at rest. Move 18 touches the floor. The centre
        // crosses on move 21 and the wall exit leaves the hull upright.
        const T::G::Frame floor{{-64,322,-119.96875},{-90,0,0}};
        const T::G::Frame wall{{-780.96875,-1400,-65.96875},{0,0,0}};
        T::Q::Ray step{};
        step.start[0]=-64;step.start[1]=322;
        step.start[2]=23.25f-17.f*17.f*400.f/900.f+T::kStandingHalf;
        step.extents[0]=step.extents[1]=16;step.extents[2]=T::kStandingHalf;
        step.offset[2]=-T::kStandingHalf;step.delta[2]=-35.f*400.f/900.f;step.swept=1;
        T::Q::Trace face{};
        face.normal[2]=1;face.fraction=(float(floor.center.z)-step.start[2]+T::kStandingHalf)/step.delta[2];
        assert(T::OpenDrop(floor,wall,T::Q::Site::BBoxList,step,face,T::kMask,in,out));
        assert(in.Drop()&&!out.Drop()&&in.clearance.extents[0]==out.clearance.extents[2]);
        assert(!T::FloorToWall(wall,floor));
        const float a[]={-64,322,23.25f-400.f*400.f/900.f},b[]={-64,322,23.25f-196.f};
        assert(T::Crosses(in,a,b)&&!T::NearExit(out,a));
        T::RoomPath path{};
        assert(T::PlayerRoomPath(in,out,false,T::Room::Exit,a,b,path));
        assert(close(path.start[0],-764.84375f)&&close(path.end[0],-763.6875f));
        assert(close(path.end[1],-1400)&&close(path.end[2],-101.46875f));
        Session turn;
        const int prior=publications;
        for(bool server:{true,false})
        {
            CMoveData move{};
            move.SetAbsOrigin(Vector(b[0],b[1],b[2]));
            move.m_vecVelocity=Vector(0,0,-560);
            move.m_vecViewAngles.x=80;move.m_vecViewAngles.y=180;
            assert(turn.Apply(server,8001,1,local,in,out,move,Side::Blue)==(server?Action::Commit:Action::Predict));
            const auto p=move.GetAbsOrigin();
            assert(close(p.x,path.end[0])&&close(p.y,path.end[1])&&close(p.z,path.end[2]));
            assert(close(move.m_vecVelocity.x,560)&&close(move.m_vecVelocity.y,0)&&close(move.m_vecVelocity.z,0));
            assert(close(move.m_vecViewAngles.x,-10)&&close(move.m_vecViewAngles.y,0)&&close(move.m_vecViewAngles.z,0));
        }
        assert(publications==prior+1&&turn.Rearm(8001,8001,true));
    }
    std::puts("Wall passages, 3500 drops and upright floor-to-wall turn passed.");
}
