#include "../src/Portal/PortalCandidateOrder.h"
#include "fixtures/PortalProductionEnvironmentFixture.h"
#include <cstring>

namespace O=PortalCandidateOrder;
namespace D=PortalDynamicQuery;
namespace Q=D::Q;
namespace
{
    D::Hit Contact(const Q::Ray& ray,Q::Word token,unsigned box,float fraction=.25f)
    {
        D::Hit h;auto& t=h.trace;t.entity=token;t.hitbox=box;t.contents=1;t.fraction=fraction;
        h.surfaceName=box?"**studio**":"actor";t.surfaceProps=box?17:21;t.normal[0]=1;
        for(unsigned i=0;i<3;++i)
        {
            t.start[i]=ray.start[i]+ray.offset[i];t.end[i]=t.start[i]+t.fraction*ray.delta[i];
        }
        return h;
    }
    struct Scene:Fixture
    {
        O::Observed original;O::Local local;
        O::Actor actor;
        O::Prop prop;
        R::Call request;
        void Setup(unsigned entry=0,A::Domain domain=A::Domain::Client,bool list=false)
        {
            player.domain=domain;Select(entry);request=Call();
            auto& c=original.call;c.entry=entry;c.site=463;c.filter=8;c.query=9;c.player=player.entityHandle;
            c.invocation=execution.invocation;c.pass=execution.predictionPass;c.command=execution.commandNumber;
            auto& q=request.request;q.type=S::TraceType::FilterProps;
            q.ray.start[0]=entry*400.f+46;q.ray.delta[0]=-20;
            c.request=q;
            if(list){c.list=56;c.generation=15;c.bounds={{-600,-600,-600},{600,600,600}};}
            original.route=list?O::Route::List:O::Route::Direct;original.complete=true;
            original.world=D::Hit{};original.entityRay=q.ray;
            actor.partition={{8,0x35002,domain},55,66};actor.trace=actor.partition;
            prop={entry,333,455};
            const auto p=Contact(q.ray,q.world.entity,entry+1);
            const auto d=Contact(q.ray,55,0);
            original.collected={actor,prop};
            original.events={{actor,1,O::Decision::Allow,false,d},{prop,1,O::Decision::Allow,false,p}};
            if(list)std::swap(original.events[0],original.events[1]);
            original.returned=original.events[0].clip;
            local.complete=true;local.call=c;local.members={{prop,{}},{actor,d}};
            native.result=[this](Q::Trace& t){
                if(native.queries==3){t.fraction=.25f;t.normal[0]=1;t.end[0]=t.start[0]-5;}
            };
        }
        O::Result Run(const A::Ticket& ticket)
        {
            return environment.Ordered(gate,ticket,request.kind,original,local,Live());
        }
    };
    void Baseline()
    {
        for(unsigned entry:{0u,1u})for(auto domain:{A::Domain::Server,A::Domain::Client})
        for(bool list:{false,true})
        {
            Scene s;s.Setup(entry,domain,list);
            A::CommandScope command(s.gate,s.player,s.execution);
            const auto r=s.Run(command.Get());
            if(r.status!=O::Status::Compared)std::fprintf(stderr,"comparison failed: %s\n",r.reason);
            assert(r.status==O::Status::Compared&&r.clips==2&&r.visits==2);
            assert(s.native.queries==3&&r.staticQueries==3);
            assert(r.local.trace.fraction==.25f);
            if(list)
            {
                assert(r.local.trace.entity==1234&&r.local.trace.surfaceProps==17&&r.local.surfaceName=="**studio**");
                assert(r.local.trace.hitbox==entry+1&&r.prop==entry);
            }
            else assert(r.entity.handle==0x35002&&r.local.trace.entity==55&&r.local.surfaceName=="actor");
            assert(s.environment.Retire()==E::Status::Ok&&s.native.built==s.native.destroyed);
        }
        std::puts("ordered owner: 8 paired calls passed");
    }
    void Coverage()
    {
        unsigned n=0;
        for(unsigned mode=0;mode<17;++mode)
        {
            Scene s;
            if(mode==0||mode==1||mode==2||mode==3)
            {
                auto data=*s.input;
                auto& props=data.sides[0].props;
                if(mode==0||mode==1)
                {
                    auto extra=props[0];extra.index=3;
                    if(mode==1)extra.world={G::Box({32,20,-2},{38,25,2})};
                    props.push_back(extra);
                }
                if(mode==2)props[0].index=2;
                if(mode==3)props[0].metadata.contents=2;
                assert(s.store.Publish(s.store.Begin(s.context),data));s.input=s.store.Acquire();
            }
            s.Setup(0,A::Domain::Client,true);
            A::CommandScope command(s.gate,s.player,s.execution);
            auto& o=s.original;auto& l=s.local;
            auto& first=o.events[0];unsigned queries=2;
            O::Status status=O::Status::OriginalOnly;
            Q::Word winner=0;
            switch(mode)
            {
            case 0:case 2:break; // both lists miss a blocker or have an unknown source
            case 1:status=O::Status::Compared;winner=1234;queries=3;break;
            case 3:status=O::Status::Compared;winner=55;break; // contents exclude prop
            case 4: // deny before clipping
                first.decision=O::Decision::Deny;first.clip.reset();o.returned=o.events[1].clip;
                status=O::Status::Compared;winner=55;break;
            case 5: // list bounds rejection after approval is not a filter denial
                first.boundsMiss=true;first.clip.reset();o.returned=o.events[1].clip;
                status=O::Status::Compared;winner=1234;queries=3;break;
            case 6:l.members[0].full=first.clip;queries=0;break;
            case 7:l.base=first.clip;queries=0;break;
            case 8:l.complete=false;queries=0;break;
            case 9:l.remoteRelevant=true;queries=0;break;
            case 10:std::get<O::Prop>(l.members[0].key).model++;queries=0;break;
            case 11: // Hole actually reaches the exit even though the fixture claims local
                s.native.result=[](Q::Trace& t){t.fraction=.5f;t.normal[0]=1;};queries=1;break;
            case 12: // guide before prop and actor
                s.native.result=[&](Q::Trace& t){if(s.native.queries==2){t.fraction=.125f;t.normal[1]=1;}};
                status=O::Status::Compared;winner=1234;queries=3;break;
            case 13: // an earlier actor allsolid stops all later native prop work
                std::swap(o.events[0],o.events[1]);o.route=O::Route::Direct;
                o.call.list=l.call.list=0;o.call.generation=l.call.generation=0;o.returned=first.clip;
                l.members[1].full->trace.allsolid=l.members[1].full->trace.startsolid=1;
                l.members[1].full->trace.fraction=0;
                status=O::Status::Compared;winner=55;break;
            case 14: // an event that never happened cannot authorize a later actor
                first.clip->trace.allsolid=first.clip->trace.startsolid=1;first.clip->trace.fraction=0;
                o.returned=first.clip;o.events.resize(1);queries=3;break;
            case 15: // same prefix, still terminal after clipping
                first.clip->trace.allsolid=first.clip->trace.startsolid=1;first.clip->trace.fraction=0;
                o.returned=first.clip;o.events.resize(1);queries=3;
                s.native.result=[&](Q::Trace& t){if(s.native.queries==3){t.startsolid=t.allsolid=1;t.fraction=0;}};
                status=O::Status::Compared;winner=1234;break;
            case 16: // original return is inconsistent, no owner work at all
                o.returned->trace.hitbox++;queries=0;status=O::Status::Invalid;break;
            }
            const auto r=s.Run(command.Get());
            if(r.status!=status||s.native.queries!=queries||r.local.trace.entity!=winner)
                std::fprintf(stderr,"coverage %u: %s q=%u e=%u\n",mode,r.reason,s.native.queries,r.local.trace.entity);
            assert(r.status==status&&s.native.queries==queries&&r.local.trace.entity==winner);
            if(mode==12)assert(r.local.surfaceName=="carrying-face"&&!r.local.trace.hitbox&&r.prop==UINT32_MAX);
            if(mode==14)assert(!std::strcmp(r.reason,"unknown-suffix"));
            if(mode==15)assert(r.local.trace.allsolid&&r.local.trace.hitbox==1);
            assert(s.environment.Retire()==E::Status::Ok&&s.native.built==s.native.destroyed);
            ++n;
        }
        std::printf("ordered coverage: %u cases passed\n",n);
    }

    void Removed()
    {
        for(bool terminal:{false,true})
        {
            Scene s;
            auto data=*s.input;data.sides[0].props[0].world={G::Box({-40,-5,-5},{-30,5,5})};
            assert(s.store.Publish(s.store.Begin(s.context),data));s.input=s.store.Acquire();
            s.Setup(0,A::Domain::Client,true);
            auto& o=s.original;auto& l=s.local;
            o.call.request.ray.start[0]=-24;l.call=o.call;o.entityRay=o.call.request.ray;
            o.call.bounds.mins[0]=l.call.bounds.mins[0]=-60;
            o.events[0].clip=Contact(o.call.request.ray,1234,1);
            o.events[1].clip=l.members[1].full=Contact(o.call.request.ray,55,0);
            if(terminal)
            {
                o.events.resize(1);auto& t=o.events[0].clip->trace;
                t.startsolid=t.allsolid=1;t.fraction=0;
            }
            o.returned=o.events[0].clip;
            A::CommandScope command(s.gate,s.player,s.execution);
            const auto r=s.Run(command.Get());
            assert(s.native.queries==2&&r.original.trace.hitbox==1);
            if(terminal)assert(r.status==O::Status::OriginalOnly&&!std::strcmp(r.reason,"unknown-suffix"));
            else assert(r.status==O::Status::Compared&&r.local.trace.entity==55&&r.clips==2);
            assert(s.environment.Retire()==E::Status::Ok&&s.native.built==s.native.destroyed);
        }
        std::puts("ordered removal: 2 cases passed");
    }

    void Lifetime()
    {
        for(unsigned mode=0;mode<11;++mode)
        {
            Scene s;s.Setup(0,A::Domain::Server,true);
            A::CommandScope command(s.gate,s.player,s.execution);
            auto ticket=command.Get();
            if(mode==0)ticket={};
            if(mode==1)s.local.call.pass=s.original.call.pass=9;
            if(mode==2)s.local.call.entry=s.original.call.entry=1;
            if(mode==3){++s.local.call.invocation;++s.original.call.invocation;}
            if(mode==4)s.request.kind=R::Kind::TraceEntity;
            if(mode==5)s.store.Revoke();
            bool nested=false;
            s.native.during=[&]{
                if(mode==6&&s.native.queries==1)s.store.Revoke();
                if(mode==7&&s.native.queries==3)s.gate.Revoke();
                if(mode==8&&s.native.queries==3)s.environment.Retire();
                if(mode==9&&s.native.queries==1)
                {
                    s.original.events.clear();s.local.members.clear();s.original.call.entry=1;
                }
                if(mode==10&&s.native.queries==1&&!nested)
                {
                    nested=true;const auto other=s.Run(ticket);
                    assert(other.status==O::Status::Invalid&&s.native.queries==1);
                }
            };
            const auto r=s.Run(ticket);
            if(mode<9)
            {
                assert(r.status!=O::Status::Compared&&!r.local.trace.entity&&r.prop==UINT32_MAX);
                assert(s.native.queries==(mode<6?0u:mode==6?1u:3u));
            }
            else assert(r.status==O::Status::Compared&&r.prop==0&&s.native.queries==3&&(mode==9||nested));
            assert(s.environment.Retire()==E::Status::Ok&&s.native.built==s.native.destroyed);
        }
        std::puts("ordered lifetime: 11 cases passed");
    }
    void Reader()
    {
        for(unsigned mode=0;mode<4;++mode)
        {
            Scene s;s.Setup();
            A::CommandScope command(s.gate,s.player,s.execution);
            PortalStaticQueryOwner::Callbacks callbacks;
            S::ReadProp saved;
            bool invoking=false,nested=false,returned=false,late=false;
            callbacks.current=[&]{
                if(returned&&!late)
                {
                    late=true;S::Part other;
                    assert(!saved(0,other));
                }
                if(mode==0&&invoking&&!nested)
                {
                    nested=true;S::Part other;
                    assert(!saved(0,other));
                }
                return true;
            };
            callbacks.parts=[&](const S::Part&,const auto& records,const S::ReadProp& read){
                assert(records.size()==1);
                saved=read;invoking=true;
                if(mode==3)
                {
                    bool ok=true;
                    std::thread worker([&]{S::Part other;ok=saved(0,other);});
                    worker.join();assert(!ok);
                }
                S::Part part;
                const bool first=read(mode==1?9:0,part);
                invoking=false;
                if(mode==2)assert(first&&!read(0,part));
                if(mode==3)assert(first&&part.trace.hitbox==1);
                returned=true;return true;
            };
            auto result=s.environment.Static(s.gate,command.Get(),s.request,callbacks,s.Live());
            assert(!result.trace.entity&&result.status==(mode==3?S::Status::PartsVisited:S::Status::Unavailable));
            assert(s.native.queries==(mode>=2?3u:2u));
            if(mode==0)assert(nested);
            assert(s.environment.Retire()==E::Status::Ok&&s.native.built==s.native.destroyed);
            S::Part unused;unused.trace.entity=777;
            assert(late&&!saved(0,unused)&&unused.trace.entity==777);
        }
        std::puts("ordered reader: 4 cases passed");
    }
    void FullRay()
    {
        unsigned runs=0;
        for(auto domain:{A::Domain::Client,A::Domain::Server})
        for(unsigned entry=0;entry<2;++entry)for(unsigned mode=0;mode<17;++mode)
        {
            Scene s;s.Setup(entry,domain);
            auto& o=s.original;auto& l=s.local;auto& c=o.call;
            const auto ray=c.request.ray;
            // Host ray stops short of the prop. The actor was approved.
            c.request.type=S::TraceType::Everything;
            l.call=c;o.world=Contact(ray,1234,0,.125f);o.world->surfaceName="world";
            o.returned=o.world;o.entityRay->delta[0]=-2.5f;
            o.collected={s.actor};o.events={{s.actor,1,O::Decision::Allow,false,D::Hit{}}};
            l.members[1].clipRay=ray;
            auto& path=l.path.emplace();path.call=c;path.complete=true;
            path.source=O::Collection::AlongRay;path.collected={s.prop,s.actor};
            A::CommandScope command(s.gate,s.player,s.execution);
            const auto ticket=command.Get();
            unsigned queries=3,expected=1234;
            O::Status status=O::Status::Compared;
            const char* reason="compared";
            auto only=[&](const char* why,unsigned q){
                expected=0;status=O::Status::OriginalOnly;reason=why;queries=q;
            };
            switch(mode)
            {
            case 0:break;
            case 1:std::swap(path.collected[0],path.collected[1]);expected=55;break;
            case 2:
                l.call.request.type=c.request.type=path.call.request.type=S::TraceType::FilterProps;
                only("missing-filter",2);break;
            case 3:
                path.collected.erase(path.collected.begin());l.members.erase(l.members.begin());
                only("missing-scene-candidate",2);break;
            case 4:++path.call.site;only("full-collection-binding",0);break;
            case 5:path.complete=false;only("full-collection-binding",0);break;
            case 6:l.members[1].clipRay=o.entityRay;only("full-clip-ray",3);break;
            case 7:o.events[0].decision=O::Decision::Deny;o.events[0].clip.reset();l.members[1].full.reset();break;
            case 8:
                s.native.during=[&]{
                    if(s.native.queries==1)
                    {
                        l.path.reset();l.members.clear();o.events.clear();o.collected.clear();
                    }
                };break;
            case 9:s.native.during=[&]{if(s.native.queries==3)s.gate.Revoke();};break;
            case 10:s.native.during=[&]{if(s.native.queries==3)s.store.Revoke();};break;
            case 11:s.native.result=[](Q::Trace& t){t.fraction=.25f;t.normal[0]=1;};
                only("ordered-exit-unavailable",1);break;
            case 12: // The guide ignores initial overlap. A prop does not.
            case 16:
                s.native.result=[&](Q::Trace& t){
                    if(s.native.queries==(mode==12?2u:3u)){t.fraction=0;t.startsolid=t.allsolid=1;}
                };
                if(mode==12)expected=55;
                break;
            case 13:
                path.collected.emplace_back(O::Prop{3,555,900});l.members.push_back({path.collected.back(),{}});
                only("missing-scene-prop",2);break;
            case 14:
                l.members[0].full=Contact(ray,1234,entry+1);
                only("supplied-scene-prop",0);break;
            case 15:
                o.returned->trace.fraction=.5f;expected=0;queries=0;
                status=O::Status::Invalid;reason="original-return";break;
            }
            auto r=s.Run(ticket);
            if(mode==9||mode==10)assert(r.status!=O::Status::Compared&&!r.local.trace.entity);
            else
            {
                if(r.status!=status||std::strcmp(r.reason,reason)||r.local.trace.entity!=expected)
                    std::fprintf(stderr,"full owner mode=%u reason=%s entity=%u queries=%u\n",mode,r.reason,r.local.trace.entity,s.native.queries);
                assert(r.status==status&&!std::strcmp(r.reason,reason)&&r.local.trace.entity==expected);
                if(status!=O::Status::Invalid)assert(r.original.trace.fraction==.125f);
                if(expected)assert(r.added==1&&r.visits==1&&r.clips==((mode==16||mode==7)?1u:2u));
                if(mode==12)assert(!r.local.trace.allsolid&&r.prop==UINT32_MAX);
                if(mode==16)assert(r.local.trace.allsolid&&r.prop==entry);
            }
            assert(s.native.queries==queries);
            assert(s.environment.Retire()==E::Status::Ok&&s.native.built==s.native.destroyed);
            ++runs;
        }
        std::printf("ordered full ray: %u mixed scene calls passed\n",runs);
    }
}
int main(){Baseline();Coverage();Removed();Lifetime();Reader();FullRay();}
