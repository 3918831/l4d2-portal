#include "../src/Portal/PortalOrderedScene.h"
#include "fixtures/PortalProductionEnvironmentFixture.h"
#include <algorithm>
#include <cstring>

namespace O=PortalCandidateOrder;
namespace D=PortalDynamicQuery;
namespace H=PortalHostPrediction;
namespace I=PortalClientInventory;
using Domain=A::Domain;
using Status=O::Status;
using Decision=O::Decision;

namespace
{
    constexpr unsigned playerHandle=0x4001,worldHandle=0x2000,actorHandle=0x6002;
    constexpr unsigned serverActor=0x806002;
    I::Frame PublishFrame(I::Stream& stream)
    {
        assert(stream.Start(8,1,0x804001,{{worldHandle,2,1},{0x804001,4,3},{serverActor,6,4}}));
        auto frame=stream.Finish(8,1,playerHandle,{{worldHandle,1,I::State::Active,1},
            {playerHandle,3,I::State::Active,1},{actorHandle,4,I::State::Active,1}});
        assert(frame.Current(8,playerHandle,worldHandle));return frame;
    }
    D::Hit Contact(const S::Q::Ray& ray,unsigned token,float fraction)
    {
        D::Hit h;h.trace.entity=token;h.trace.contents=1;h.trace.normal[0]=1;
        h.trace.fraction=fraction;h.surfaceName="actor";
        for(unsigned i=0;i<3;++i)
        {
            h.trace.start[i]=ray.start[i]+ray.offset[i];
            h.trace.end[i]=h.trace.start[i]+ray.delta[i]*fraction;
        }
        return h;
    }
    struct Pair:Fixture
    {
        O::Observed observed;O::Local local;O::ExitRead exit;
        O::ExitScan evidence;
        O::Actor actor;
        O::Prop nearProp,farProp;
        I::Stream stream;
        H::Session host;
        H::Cycle cycle;
        I::Frame frame;
        unsigned scans=0;
        bool alive=true;
        void Setup(unsigned entry,Domain domain)
        {
            player.domain=domain;player.entityHandle=playerHandle;Select(entry);
            auto caller=Call();
            auto& c=observed.call;c.player=playerHandle;c.invocation=execution.invocation;
            c.command=execution.commandNumber;c.entry=entry;c.query=21;c.site=80;c.filter=99;c.request=caller.request;
            auto& ray=c.request.ray;ray.start[0]=400*float(entry)+48;ray.delta[0]=-96;
            nearProp={entry,100+entry,900+entry};farProp={1-entry,101-entry,901-entry};
            actor.partition={{8,actorHandle,domain},55,66};actor.trace=actor.partition;
            if(domain==Domain::Client){actor.trace.token=56;actor.trace.primary=67;}
            observed.route=O::Route::Direct;observed.complete=true;observed.entityRay=ray;
            observed.world=D::Hit{};
            for(unsigned i=0;i<3;++i)
            {
                observed.world->trace.start[i]=ray.start[i]+ray.offset[i];
                observed.world->trace.end[i]=observed.world->trace.start[i]+ray.delta[i];
            }
            observed.returned=observed.world;observed.collected={nearProp};
            observed.events={{nearProp,1,Decision::Unfiltered,false,D::Hit{}}};
            local.call=c;local.complete=local.remoteRelevant=true;local.members={{nearProp,{}}};
            auto& p=exit.path;p.call=c;p.complete=true;p.side=1-entry;
            assert(environment.CollisionFrames(environment.Bound().query,Live(),p.collision));
            assert(D::SweepBounds(ray,G::Link(p.collision[1],p.collision[0]),p.bounds));
            p.collected={farProp};p.members={{farProp,{},{},{}}};
            evidence.members=p.collected;
            exit.current=[this]{return alive;};
            exit.scan=[this](const O::Box&,O::ExitScan& out){++scans;out=evidence;return true;};
            if(domain==Domain::Client)
            {
                frame=PublishFrame(stream);cycle=host.Begin(H::Mode::Serial,8);
                assert(cycle.BeginNormal(frame));
            }
            native.result=[this](S::Q::Trace& t){
                if(native.queries==1){t.fraction=.5f;t.normal[0]=1;}
                if(native.queries==4){t.fraction=.75f;t.normal[0]=1;t.end[0]=t.start[0]-72;}
            };
        }
        void AddActor(float fraction=.5f,bool first=false)
        {
            auto& p=exit.path;
            p.collected.push_back(actor);
            if(first)std::reverse(p.collected.begin(),p.collected.end());
            const auto ray=local.call.request.ray;
            p.members.push_back({actor,Contact(ray,unsigned(actor.trace.token),fraction),ray,
                G::Link(p.collision[0],p.collision[1])});
            p.decisions.push_back({actor,1,Decision::Allow});
            evidence.members.push_back(actor);
            if(player.domain==Domain::Client)evidence.server={{{8,serverActor,Domain::Server},90,91}};
        }
        O::Result Read(A::Ticket ticket)
        {
            return environment.Ordered(gate,ticket,R::Kind::PlayerBBox,observed,local,Live(),&exit);
        }
        O::Result Run()
        {
            H::CommandScope command(cycle,gate,player,execution);
            if(player.domain==Domain::Client)exit.client=O::ClientExit{frame,command.Exit(),worldHandle};
            return Read(command.Get());
        }
        void Retire()
        {
            assert(environment.Retire()==E::Status::Ok&&native.built==native.destroyed);
        }
    };
    void Basic()
    {
        for(auto domain:{Domain::Server,Domain::Client})for(unsigned entry:{0u,1u})
        {
            Pair t;t.Setup(entry,domain);
            auto r=t.Run();
            if(r.status!=Status::Compared)std::fprintf(stderr,"paired result %s scans %u queries %u\n",r.reason,t.scans,t.native.queries);
            assert(r.status==Status::Compared&&r.selectedEntry==1-entry&&r.prop==1-entry);
            assert(r.visits==1&&r.clips==2&&r.exitClips==1&&t.scans==2&&r.staticQueries==4);
            assert(r.local.trace.fraction==.75f&&r.local.trace.hitbox==2-entry&&r.local.trace.entity==1234);
            t.Retire();
        }
        std::puts("linked: 4 owner calls passed");
    }
    void ExpectClosed(const O::Result& r)
    {
        if(r.status==Status::Compared)std::fprintf(stderr,"unexpected comparison %u %u\n",r.prop,r.exitClips);
        assert(r.status!=Status::Compared&&!r.local.trace.entity&&r.prop==UINT32_MAX&&r.selectedEntry==UINT32_MAX);
    }
    void Merge()
    {
        unsigned runs=0;
        for(auto domain:{Domain::Server,Domain::Client})for(unsigned entry:{0u,1u})
        for(unsigned mode=0;mode<15;++mode)
        {
            Pair t;t.Setup(entry,domain);++runs;
            auto& o=t.observed;auto& l=t.local;auto& p=t.exit.path;
            t.AddActor(mode==2?.875f:.75f,mode==1||mode==6||mode==7);
            auto& m=p.members.back();auto& h=m.full->trace;
            switch(mode)
            {
            case 3:h.startsolid=1;h.left=.6f;break;
            case 4:h.allsolid=h.startsolid=1;h.fraction=0;break;
            case 5:p.decisions[0].decision=Decision::Deny;m={t.actor,{},{},{}};break;
            case 6:h.allsolid=h.startsolid=1;h.fraction=0;break;
            case 7:h.startsolid=1;h.fraction=.875f;break;
            case 8:case 9:case 10:case 11:
                t.native.result=[&](S::Q::Trace& trace){
                    const auto n=t.native.queries;
                    if(n==1||n==3){trace.fraction=.75f;trace.normal[0]=1;}
                    if(n==3&&mode==9)trace.startsolid=trace.allsolid=1;
                    if(n==3&&mode==10)trace.startsolid=1;
                };
                if(mode==10)h.fraction=.25f;
                if(mode==11){h.startsolid=1;h.fraction=.9f;}
                break;
            case 12:
                o.call.request.type=S::TraceType::EntitiesOnly;o.events.clear();
                o.world.reset();l.members.clear();l.call=p.call=o.call;break;
            case 13:case 14:
                o.call.list=111;o.call.generation=7;
                for(unsigned i=0;i<3;++i){o.call.bounds.mins[i]=-500;o.call.bounds.maxs[i]=500;}
                o.route=O::Route::List;
                if(mode==14)
                {
                    o.route=O::Route::Fallback;o.call.bounds.maxs[0]=10;
                    auto c=o.call;c.query++;c.site++;c.list=0;c.generation=0;
                    o.fallback=O::NestedRay{o.call.query,c};
                }
                p.call=l.call=o.call;break;
            }
            const auto r=t.Run();
            if(r.status!=Status::Compared)std::fprintf(stderr,"merge %u %s\n",mode,r.reason);
            assert(r.status==Status::Compared&&t.scans==2);
            // Case 7 starts in the actor, then the closer prop replaces it.
            const bool actor=mode==1||mode==3||mode==4||mode==6||mode==10||mode==11||mode==12;
            if(mode==7)assert(r.local.trace.fraction==.75f&&r.local.trace.startsolid);
            const bool local=mode==8||mode==9;
            assert(r.selectedEntry==(local?entry:1-entry));
            assert(r.exitClips==(mode==9?0u:mode==5||mode==6||mode==12?1u:2u));
            assert(r.clips==r.exitClips+(mode==12?0u:1u));
            assert(bool(r.local.trace.startsolid)==(mode==3||mode==4||mode==6||mode==7||mode==9||mode==10||mode==11));
            assert(!r.local.trace.left&&r.local.trace.start[0]==l.call.request.ray.start[0]);
            if(actor&&r.local.trace.entity!=t.actor.trace.token)
                std::fprintf(stderr,"mode=%u selected=%u prop=%u fraction=%f startsolid=%u\n",
                    mode,r.local.trace.entity,r.prop,r.local.trace.fraction,unsigned(r.local.trace.startsolid));
            if(actor)assert(r.local.trace.entity==t.actor.trace.token&&r.entity.handle==actorHandle&&r.prop==UINT32_MAX);
            else assert(r.local.trace.entity==1234&&r.prop==(local?entry:1-entry));
            t.Retire();
        }
        std::printf("linked merge: %u order, overlap, route and terminal cases passed\n",runs);
    }
    void Shared()
    {
        unsigned runs=0;
        for(auto domain:{Domain::Server,Domain::Client})for(unsigned mode=0;mode<12;++mode)
        {
            const bool actor=mode<6;
            Pair t;
            if(!actor)
            {
                auto data=*t.input;data.sides[1].props[0].index=0;
                assert(t.store.Publish(t.store.Begin(t.context),data));t.input=t.store.Acquire();
            }
            t.Setup(0,domain);++runs;
            auto& o=t.observed;auto& l=t.local;auto& p=t.exit.path;
            if(actor)
            {
                t.AddActor(.25f);
                o.collected.push_back(t.actor);
                o.events.push_back({t.actor,1,Decision::Allow,false,D::Hit{}});
                l.members.push_back({t.actor,Contact(l.call.request.ray,unsigned(t.actor.trace.token),.5f)});
                p.decisions[0].originalEvent=1;
            }
            else
            {
                l.call.request.type=o.call.request.type=p.call.request.type=S::TraceType::FilterProps;
                o.events[0].decision=Decision::Allow;
                t.farProp=t.nearProp;p.collected={t.farProp};p.members={{t.farProp,{},{},{}}};
                p.decisions={{t.farProp,1,Decision::Allow,0}};t.evidence.members=p.collected;
            }
            auto& d=p.decisions.front();
            switch(mode%6)
            {
            case 1:d.originalEvent=UINT32_MAX;break;
            case 2:d.originalEvent=actor?0:1;break;
            case 3:d.decision=Decision::Deny;if(actor)p.members.back()={t.actor,{},{},{}};break;
            case 4:
                if(actor)std::get<O::Actor>(d.key).trace.primary++;
                else std::get<O::Prop>(d.key).model++;
                t.evidence.members.back()=p.collected.back()=p.members.back().key=d.key;break;
            case 5:
                d.decision=o.events.back().decision=Decision::Deny;o.events.back().clip.reset();
                if(actor){l.members.back().full.reset();p.members.back()={t.actor,{},{},{}};}
                break;
            }
            const auto r=t.Run();
            if(mode%6==0)
            {
                assert(r.status==Status::Compared&&r.selectedEntry==1&&r.visits==(actor?2u:1u));
                if(actor)assert(r.entity.handle==actorHandle&&r.local.trace.fraction==.25f&&r.clips==4);
                else assert(r.prop==0&&r.clips==2&&r.staticQueries==4);
            }
            else if(mode%6==5)assert(r.status==Status::Compared&&r.clips==(actor?2u:0u)&&r.exitClips==unsigned(actor));
            else {ExpectClosed(r);assert(!t.scans&&!t.native.queries);}
            t.Retire();
        }
        std::printf("linked shared: %u distinct contacts and filter references passed\n",runs);
    }
    void Reject()
    {
        unsigned runs=0;
        for(auto domain:{Domain::Server,Domain::Client})for(unsigned mode=0;mode<40;++mode)
        {
            Pair t;t.Setup(0,domain);t.AddActor();++runs;
            auto& p=t.exit.path;auto& m=p.members.back();auto& d=p.decisions.front();
            switch(mode)
            {
            case 0:p.complete=false;break;
            case 1:p.side=0;break;
            case 2:p.call.request.ray.extents[2]++;break;
            case 3:p.call.query++;break;
            case 4:p.collision[1].center.y++;break;
            case 5:p.bounds.mins.z+=.125;break;
            case 6:p.bounds.maxs.x++;break;
            case 7:p.collected.pop_back();break;
            case 8:p.collected.push_back(t.actor);p.members.push_back(m);break;
            case 9:p.members.front().clipRay=p.call.request.ray;break;
            case 10:p.members.front().full=D::Hit{};break;
            case 11:m.modelToQuery->rotation.row[2].z+=.01;break;
            case 12:m.modelToQuery->angles.x+=1;break;
            case 13:m.modelToQuery->origin.z+=1;break;
            case 14:m.modelToQuery.reset();break;
            case 15:m.clipRay->delta[0]*=.125f;break;
            case 16:m.clipRay->offset[1]=1;break;
            case 17:m.full->trace.entity=777;break;
            case 18:m={t.actor,{},{},{}};break;
            case 19:d.decision=Decision::Deny;break;
            case 20:d.mask=2;break;
            case 21:d.decision=Decision::Unknown;break;
            case 22:d.originalEvent=0;break;
            case 23:d.key=t.nearProp;break;
            case 24:p.decisions.clear();break;
            case 25:p.decisions.push_back(d);break;
            case 26:std::get<O::Prop>(p.collected.front()).token=t.nearProp.token;
                p.members.front().key=p.collected.front();t.evidence.members=p.collected;break;
            case 27:std::get<O::Actor>(m.key).trace.primary++;break;
            case 28:t.local.remoteRelevant=false;break;
            case 29:t.exit.scan={};break;
            case 30:t.exit.current={};break;
            case 31:t.alive=false;break;
            case 32:t.native.result={};break;
            case 33:p.collected.erase(p.collected.begin());p.members.erase(p.members.begin());
                t.evidence.members=p.collected;break;
            case 34:p.collected[0]=O::Prop{3,200,300};p.members[0].key=p.collected[0];
                t.evidence.members=p.collected;break;
            case 35:t.evidence.members.pop_back();break;
            case 36:t.evidence.members.front()=t.actor;break;
            case 37:std::get<O::Actor>(t.evidence.members.back()).partition.identity.handle+=4096;break;
            case 38:std::get<O::Actor>(t.evidence.members.back()).trace.primary++;break;
            case 39:t.exit.scan=[](const O::Box&,O::ExitScan&)->bool{throw 1;};break;
            }
            const auto r=t.Run();
            if(r.status==Status::Compared)std::fprintf(stderr,"reject mode %u\n",mode);
            ExpectClosed(r);
            if(mode==32)assert(!std::strcmp(r.reason,"ordered-no-exit")&&t.native.queries==1);
            if(mode==33||mode==34)assert(!std::strcmp(r.reason,"missing-scene-candidate")&&t.native.queries==2);
            t.Retire();
        }
        std::printf("linked guards: %u binding, identity, permission, ray and transform faults rejected\n",runs);
    }
    void Client()
    {
        unsigned runs=0;
        for(unsigned mode=0;mode<20;++mode)
        {
            Pair t;t.Setup(1,Domain::Client);++runs;
            if(mode==17||mode==18)t.actor.partition.identity.handle=t.actor.trace.identity.handle=0x6802;
            t.AddActor();
            I::Stream other;
            H::CommandScope command(t.cycle,t.gate,t.player,t.execution);
            t.exit.client=O::ClientExit{t.frame,command.Exit(),worldHandle};
            auto& servers=t.evidence.server;
            switch(mode)
            {
            case 0:t.exit.client.reset();break;
            case 1:t.exit.client->frame=PublishFrame(other);break;
            case 2:t.exit.client->world+=4096;break;
            case 3:t.exit.client->prediction={};break;
            case 4:t.cycle.Cancel();break;
            case 5:t.frame.Revoke();break;
            case 6:servers.clear();break;
            case 7:servers[0].identity.handle+=0x400000;break;
            case 8:servers[0].identity.map++;break;
            case 9:servers[0].identity.domain=Domain::Client;break;
            case 10:servers[0].primary=0;break;
            case 11:servers[0].token=0;break;
            case 12:servers.push_back(servers[0]);break;
            case 13:servers.push_back({{8,0x804001,Domain::Server},92,93});break;
            case 14:servers[0].identity.handle=0x2000;break;
            case 15:servers[0].identity.handle=0x6802;break;
            case 16:t.exit.path.decisions[0].decision=Decision::Deny;t.exit.path.members.back()={t.actor,{},{},{}};
                servers.clear();break;
            case 17:servers.clear();break; // predicted local-only actor
            case 18:break; // cannot fill in a missing delivered entity
            case 19:std::reverse(t.evidence.members.begin(),t.evidence.members.end());break;
            }
            const auto r=t.Read(command.Get());
            if(mode==17||mode==19)assert(r.status==Status::Compared&&r.entity.handle==t.actor.trace.identity.handle&&t.scans==2);
            else
            {
                ExpectClosed(r);assert(!t.native.queries);
                if(mode==0)assert(!std::strcmp(r.reason,"remote-client-inventory-unavailable"));
                if(mode==1||mode==3||mode==4)assert(!std::strcmp(r.reason,"remote-client-prediction-unavailable"));
            }
            t.Retire();
        }
        std::printf("linked client: %u frame, prediction and delivery cases passed\n",runs);
    }
    void Lifetime()
    {
        unsigned runs=0;
        for(unsigned mode=0;mode<22;++mode)
        {
            Pair t;t.Setup(0,Domain::Client);t.AddActor();++runs;
            auto& p=t.exit.path;
            if(mode==6||mode==7)
            {
                p.decisions[0].decision=Decision::Deny;p.members.back()={t.actor,{},{},{}};
            }
            if(mode==8||mode==9)
            {
                t.native.result=[&](S::Q::Trace& trace){
                    if(t.native.queries==1){trace.fraction=.5f;trace.normal[0]=1;}
                    if(t.native.queries==3){trace.fraction=0;trace.startsolid=trace.allsolid=1;}
                };
            }
            H::CommandScope command(t.cycle,t.gate,t.player,t.execution);
            t.exit.client=O::ClientExit{t.frame,command.Exit(),worldHandle};
            t.exit.scan=[&](const O::Box&,O::ExitScan& out){
                ++t.scans;out=t.evidence;
                if(t.scans==1)
                {
                    if(mode==0)t.gate.Revoke();
                    if(mode==1)t.cycle.Cancel();
                    if(mode==2)t.store.Revoke();
                    if(mode==3)t.frame.Revoke();
                    if(mode==4)t.alive=false;
                    if(mode==5)return false;
                    if(mode==19)ExpectClosed(t.Read(command.Get()));
                    if(mode==20)
                    {
                        // The comparator must use the frozen call and permit.
                        t.observed.events.clear();t.local.members.clear();
                        t.exit.path={};t.exit.client.reset();t.exit.scan={};t.exit.current={};
                    }
                }
                else
                {
                    if(mode==6||mode==8)out.server[0].token++;
                    if(mode==7||mode==9)std::get<O::Actor>(out.members.back()).trace.primary++;
                    if(mode==10)t.cycle.Cancel();
                    if(mode==11)t.frame.Revoke();
                    if(mode==12)t.store.Revoke();
                    if(mode==13)t.alive=false;
                    if(mode==14)t.gate.Revoke();
                    if(mode==15)return false;
                    if(mode==16)throw 1;
                    if(mode==17)out.server[0].primary++;
                    if(mode==18)out.members.pop_back();
                    if(mode==21)out.server.clear();
                }
                return true;
            };
            const auto r=t.Read(command.Get());
            if(mode==19||mode==20)assert(r.status==Status::Compared&&r.entity.handle==actorHandle);
            else ExpectClosed(r);
            assert(t.scans==(mode<6?1u:2u));
            assert(t.native.queries==(mode<6?0u:mode==8||mode==9?3u:4u));
            t.Retire();
        }
        for(unsigned mode=0;mode<5;++mode)for(unsigned stop=1;stop<=4;++stop)
        {
            Pair t;t.Setup(0,Domain::Client);t.AddActor();++runs;
            t.native.during=[&]{
                if(t.native.queries!=stop)return;
                if(mode==0)t.frame.Revoke();
                if(mode==1)t.cycle.Cancel();
                if(mode==2)t.store.Revoke();
                if(mode==3)t.gate.Revoke();
                if(mode==4)t.alive=false;
            };
            ExpectClosed(t.Run());assert(t.native.queries==stop&&t.scans==1);t.Retire();
        }
        std::printf("linked lifetime: %u scans, reentry, frozen copies and cancellation cases passed\n",runs);
    }
    void Readers()
    {
        for(unsigned mode=0;mode<7;++mode)
        {
            Pair t;t.Setup(0,Domain::Server);
            A::CommandScope command(t.gate,t.player,t.execution);
            R::Call call;call.kind=R::Kind::PlayerBBox;call.player=t.player;call.execution=t.execution;
            call.entrySide=0;call.request=t.local.call.request;
            PortalStaticQueryOwner::Callbacks callbacks;
            S::SideProp saved;
            bool entered=false,inside=false,reentered=false;
            callbacks.current=[&]{
                if(mode==0&&inside&&!reentered)
                {
                    reentered=true;S::Part part;assert(!saved(0,0,part));
                }
                return true;
            };
            callbacks.linked=[&](const S::Part&,const auto& frames,const auto& records,const S::SideProp& read){
                assert(records[0].size()==1&&records[1].size()==1&&frames[1].center.x==400);
                saved=read;inside=entered=true;
                S::Part out;
                if(mode==0)assert(!read(1,0,out));
                if(mode==1)assert(!read(2,0,out));
                if(mode==2)assert(!read(1,1,out));
                if(mode==3)assert(read(1,0,out)&&!read(1,0,out));
                if(mode==4)
                {
                    std::thread worker([&]{S::Part other;assert(!saved(1,0,other));});
                    worker.join();
                    assert(read(0,0,out)&&read(1,0,out)&&out.side==1&&out.trace.hitbox==2);
                }
                inside=false;return true;
            };
            if(mode==5)callbacks.prop=[](const S::Item&,unsigned){return S::Filter::Allow;};
            if(mode==6)callbacks.parts=[](const S::Part&,const auto&,const S::ReadProp&){return true;};
            const auto r=t.environment.Static(t.gate,command.Get(),call,callbacks,t.Live());
            assert(entered==(mode<5)&&!r.trace.entity);
            assert(r.status==(mode==4?S::Status::PartsVisited:S::Status::Unavailable));
            if(mode==0)assert(reentered&&t.native.queries==2);
            t.Retire();
            S::Part out;out.trace.entity=912;
            if(saved)assert(!saved(1,0,out)&&out.trace.entity==912);
        }
        std::puts("linked readers: 7 expiration, reentry, thread and alias cases passed");
    }
    void Props()
    {
        for(unsigned mode=0;mode<6;++mode)
        {
            Pair t;
            auto data=*t.input;auto& prop=data.sides[1].props[0];
            if(mode==0)prop.world={G::Box({360,-5,-5},{370,5,5})};
            if(mode==1)prop.world={G::Box({430,20,-5},{440,25,5})};
            if(mode==2)prop.metadata.contents=2;
            if(mode==3)data.sides[1].coverage.bounds.maxs.x=449;
            assert(t.store.Publish(t.store.Begin(t.context),data));t.input=t.store.Acquire();
            t.Setup(0,Domain::Server);
            auto& p=t.exit.path;
            if(mode==1){p.collected.clear();p.members.clear();t.evidence.members.clear();}
            if(mode>=4)
            {
                t.observed.call.request.type=t.local.call.request.type=p.call.request.type=S::TraceType::FilterProps;
                t.observed.events[0].decision=Decision::Allow;
                p.decisions={{t.farProp,1,Decision::Deny}};
                t.AddActor(.25f);
                if(mode==5)std::reverse(p.decisions.begin(),p.decisions.end());
            }
            const auto r=t.Run();
            if(mode<3)assert(r.status==Status::Compared&&!r.local.trace.entity&&r.selectedEntry==UINT32_MAX&&
                r.exitClips==unsigned(mode!=1)&&t.native.queries==3);
            if(mode==3){ExpectClosed(r);assert(!std::strcmp(r.reason,"remote-coverage"));}
            if(mode==4)assert(r.status==Status::Compared&&r.entity.handle==actorHandle&&t.native.queries==3);
            if(mode==5){ExpectClosed(r);assert(!t.native.queries);}
            t.Retire();
        }
        std::puts("linked props: 6 clipped, distant, masked, bounds and callback order cases passed");
    }
    struct TraceBackend:S::Backend
    {
        unsigned calls=0;
        bool Current(S::Version)const override{return true;}
        bool Trace(const S::Item& item,const S::Q::Ray& ray,const G::Pose& pose,S::Hit& out)override
        {
            ++calls;
            assert(!pose.origin.x&&!pose.origin.y&&!pose.origin.z&&pose.rotation.row[0].x==1);
            assert(ray.delta[0]==-96&&ray.extents[2]==1);
            out.trace.fraction=item.group==G::Hole?.5f:item.kind==S::Kind::Prop?.75f:.25f;
            out.trace.normal[0]=1;return true;
        }
        S::Filter FilterProp(const S::Item&,S::Q::Word)override{assert(false);return S::Filter::Unavailable;}
    };
    void Records()
    {
        for(unsigned mode=0;mode<12;++mode)
        {
            Pair t;t.Setup(1,Domain::Server);
            const auto& path=t.exit.path;
            S::Scene s;s.version=path.call.request.version;s.calibrated=true;s.collision=path.collision;
            for(unsigned i=0;i<2;++i)
            {
                s.aperture[i]=PortalApertureQuery::Rectangle(32,54);
                s.coverage[i]={S::All,{{-1000,-1000,-1000},{1000,1000,1000}}};
            }
            auto item=[](G::Group group,S::Kind kind,unsigned id){
                S::Item v;v.model=id;v.kind=kind;v.group=group;v.sourceIndex=id;
                v.contentsKnown=true;v.contents=1;v.querySpace=group==G::Remote;
                v.surfaces.push_back({true,"fixture",17,0,0});return v;
            };
            s.items={item(G::Hole,S::Kind::Guide,2),item(G::World,S::Kind::Prop,1),
                item(G::Remote,S::Kind::Prop,0),item(G::Remote,S::Kind::Brush,3)};
            s.props[0].push_back({1,1,1,1,{{430,-1,-1},{440,1,1}}});
            s.props[1].push_back({0,2,1,1,{{30,-1,-1},{40,1,1}}});
            auto& prop=s.props[1].front();
            switch(mode)
            {
            case 1:s.items[2].querySpace=false;break;
            case 2:s.items[2].contentsKnown=false;break;
            case 3:prop.item=1;break;
            case 4:prop.outputPieces=0;break;
            case 5:prop.outputPieces=2;break;
            case 6:prop.bounds.maxs.z=-5;break;
            case 7:s.props[1].push_back(prop);break;
            case 8:s.props[1].clear();break;
            case 9:s.items[2].sourceIndex=9;break;
            case 10:s.collision[1].angles.y++;break;
            case 11:s.items[3].group=G::World;s.items[3].querySpace=false;break;
            }
            TraceBackend backend;
            const auto r=O::Detail::ReplayLinked(t.observed,t.local,path,
                [&](const O::ExitPath& frozen,const S::LinkedParts& visit){
                    return S::VisitLinkedParts(s,frozen.call.request,backend,visit);
                });
            if(mode==0||mode==11)
            {
                assert(r.status==Status::Compared&&r.prop==UINT32_MAX&&r.selectedEntry==unsigned(mode==11));
                assert(r.local.trace.entity==1234&&r.local.trace.fraction==.25f&&!r.local.trace.hitbox);
                assert(r.clips==2&&r.exitClips==1&&backend.calls==4);
            }
            else {ExpectClosed(r);assert(backend.calls==(mode==10?2u:0u));}
            t.Retire();
        }
        std::puts("linked records: 12 world ownership and scene binding cases passed");
    }
    void SideEvidence()
    {
        for(unsigned mode=0;mode<12;++mode)
        {
            Pair t;t.Setup(1,Domain::Client);
            auto& p=t.exit.path;
            if(mode==0)
            {
                p.collision[0].center.y+=1;
                assert(D::SweepBounds(p.call.request.ray,G::Link(p.collision[1],p.collision[0]),p.bounds));
            }
            t.AddActor();
            if(mode==1)p.members.back().clipRay.reset();
            if(mode==2)
            {
                auto k=t.actor;
                k.trace.identity.handle=k.partition.identity.handle=0x7002;
                t.observed.collected.push_back(k);t.observed.events.push_back({k,1,Decision::Deny});
                t.local.members.push_back({k,{},{}});
            }
            if(mode==3||mode==4)
            {
                t.observed.collected.push_back(t.actor);
                t.observed.events.push_back({t.actor,1,Decision::Allow,false,D::Hit{}});
                t.local.members.push_back({t.actor,D::Hit{},{}});
                p.decisions.front().originalEvent=1;
                auto actor=t.actor;
                if(mode==3)++actor.partition.primary;
                else ++actor.trace.token;
                p.collected.back()=p.members.back().key=p.decisions.front().key=t.evidence.members.back()=actor;
                p.members.back().full->trace.entity=unsigned(actor.trace.token);
            }
            if(mode==5||mode==6)
            {
                auto actor=t.actor;
                actor.partition.identity.handle=actor.trace.identity.handle=0x6803;
                actor.partition.token=mode==5?t.nearProp.token:98;
                actor.trace.token=mode==6?t.farProp.token:97;
                p.decisions.push_back({actor,1,Decision::Deny});p.collected.push_back(actor);
                p.members.push_back({actor,{},{},{}});t.evidence.members.push_back(actor);
            }
            if(mode==7)p.call.request.mask++;
            if(mode==8)p.collected.resize(1025);
            if(mode==9)p.members.resize(1025);
            if(mode==10)p.decisions.resize(1025);
            if(mode==11)p.call.entry=0;
            const auto r=t.Run();ExpectClosed(r);
            assert(!t.scans&&!t.native.queries);
            t.Retire();
        }
        std::puts("linked evidence: 12 owner frames, shared slots, token aliases, limits and bindings rejected");
    }
}
int main(){Basic();Merge();Shared();Reject();Client();Lifetime();Readers();Props();Records();SideEvidence();}
