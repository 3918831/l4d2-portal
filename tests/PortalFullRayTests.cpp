#include "../src/Portal/PortalCandidateOrder.h"
#include "fixtures/PortalEntityRayFixture.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>

namespace C=PortalCandidateOrder;
namespace D=C::D;
namespace Q=C::Q;
namespace H=HostEntityTest;
namespace
{
    using Route=C::Route;
    using Type=C::S::TraceType;
    using Decision=C::Decision;
    using Status=C::Status;
    using Domain=D::P::Domain;
    constexpr unsigned world=7;
    const C::Prop prop{4,31,70},other{3,32,72};
    C::Actor Actor(unsigned index,Domain domain)
    {
        D::Entity e{{9,0x12000+index,domain},20+index,80};
        return {e,e};
    }
    Q::Ray Player(float step=1+1.f/2048)
    {
        Q::Ray r;r.start[2]=4096;r.offset[2]=-35.5f;r.delta[2]=step;
        r.extents[0]=r.extents[1]=16;r.extents[2]=35.5f;r.swept=1;
        return r;
    }
    D::Hit Contact(const Q::Ray& ray,float fraction=1,unsigned token=0,unsigned box=0)
    {
        D::Hit h;auto& t=h.trace;t.fraction=fraction;
        if(fraction<1)
        {
            t.entity=token;t.hitbox=box;t.normal[2]=-1;t.contents=1;
            h.surfaceName=token!=world?"actor":box?"**studio**":"world";
        }
        for(unsigned i=0;i<3;++i)
        {
            t.start[i]=ray.start[i]+ray.offset[i];
            t.end[i]=t.start[i]+fraction*ray.delta[i];
        }
        return h;
    }
    struct Sample
    {
        C::Observed o;
        C::Local l;
        C::Actor a,b;
        H::Stage stage;
        Sample(Route route=Route::Direct,Type type=Type::Everything,Domain domain=Domain::Server,
               Q::Ray ray=Player(),float scale=.5f,bool solid=false,const H::Bounds* bounds=nullptr,unsigned id=5)
            :a(Actor(1,domain)),b(Actor(2,domain))
        {
            auto& call=o.call;call.player=0x35009;call.invocation=27;call.command=82;call.query=id;
            call.site=78;call.entry=1;call.filter=33;
            auto& s=call.request;s.ray=ray;s.type=type;s.version={9,2};s.mask=1;s.domain=domain;s.world={domain,9,world};
            if(route!=Route::Direct)
            {
                call.list=95;call.generation=200;call.bounds={{-5000,-5000,-5000},{5000,5000,5000}};
                if(route==Route::Fallback)call.bounds.maxs[2]=4132;
                if(bounds)for(unsigned i=0;i<3;++i)
                {
                    call.bounds.mins[i]=bounds->mins[i];call.bounds.maxs[i]=bounds->maxs[i];
                }
            }
            o.complete=true;o.route=route;
            l.complete=true;l.call=call;l.base=Contact(ray);
            auto& path=l.path.emplace();path.call=call;path.complete=true;
            path.source=route==Route::List?C::Collection::PreparedList:C::Collection::AlongRay;
            if(route==Route::Fallback)
            {
                path.parent=call.query;path.call.generation=0;path.call.list=0;
                ++path.call.site;++path.call.query;
                o.fallback=C::NestedRay{path.parent,path.call};
            }
            auto hit=Contact(ray,scale,world);
            if(solid){hit.trace.startsolid=1;hit.trace.entity=world;hit.surfaceName="world";}
            if(type!=Type::EntitiesOnly)o.world=hit;
            const auto branch=route==Route::List?H::Route::List:route==Route::Fallback?H::Route::Fallback:H::Route::Ray;
            stage=H::Begin(branch,type,ray,hit.trace);
            if(stage.visit)o.entityRay=stage.entity;
            o.returned=o.world.value_or(*l.base);
        }
        void Event(const C::Key& key,Decision mode,std::optional<D::Hit> hit={},bool culled=false)
        {
            o.events.push_back({key,1,mode,culled,hit});
            if(hit&&stage.Consider(hit->trace))o.returned=hit;
        }
        void Member(const C::Key& key,std::optional<D::Hit> hit={})
        {
            l.members.push_back({key,hit,hit?std::optional<Q::Ray>{l.call.request.ray}:std::nullopt});
        }
        C::Result Run(Status status=Status::Compared,const char* reason=nullptr)
        {
            o.returned->trace=stage.Finish();
            const auto r=C::Replay(o,l);
            if(status!=r.status||(reason&&std::strcmp(r.reason,reason)))
                std::fprintf(stderr,"query %llu: expected %d %s, got %d %s\n",
                             o.call.query,int(status),reason?reason:"",int(r.status),r.reason);
            assert(r.status==status&&(!reason||!std::strcmp(r.reason,reason)));
            if(status==Status::OriginalOnly)
                assert(!r.local.trace.entity&&r.prop==UINT32_MAX&&r.entity.handle==UINT32_MAX);
            if(status!=Status::Invalid)
                assert(!std::memcmp(&o.returned->trace,&r.original.trace,sizeof(Q::Trace))
                       &&r.original.surfaceName==o.returned->surfaceName);
            return r;
        }
    };
    void Limits()
    {
        // Each edited record would otherwise be usable. Check the status
        // itself before testing the more specific failure explanations.
        Sample empty;
        empty.l.path.reset();
        assert(empty.Run(Status::OriginalOnly).status==Status::OriginalOnly);

        Sample changed;
        changed.o.collected={prop};
        changed.Event(prop,Decision::Unfiltered,Contact(changed.stage.entity));
        auto replacement=prop;replacement.model++;
        changed.l.path->collected={replacement};
        changed.Member(replacement,Contact(Player(),.75f,world,5));
        changed.Run(Status::OriginalOnly);

        Sample duplicate;
        duplicate.o.collected={prop};
        duplicate.Event(prop,Decision::Unfiltered,Contact(duplicate.stage.entity));
        duplicate.l.path->collected={prop,prop};
        duplicate.Member(prop,Contact(Player(),.75f,world,5));
        duplicate.Member(other,Contact(Player(),.25f,world,4));
        duplicate.Run(Status::OriginalOnly);

        Sample reused;
        reused.o.collected={reused.a};
        reused.Event(reused.a,Decision::Deny);
        const C::Prop alias{9,21,90};
        reused.l.path->collected={alias};
        reused.Member(alias,Contact(Player(),.75f,world,10));
        reused.Run(Status::OriginalOnly);

        Sample limit;
        for(unsigned i=0;i<=1024;++i)
        {
            if(i==1024)assert(limit.Run().clips==1024);
            C::Prop p{i,1000+i,90};
            limit.l.path->collected.emplace_back(p);
            limit.Member(p,Contact(Player()));
        }
        limit.Run(Status::OriginalOnly);
        std::puts("Limits: 5 rejected inputs and the complete 1024-member direct path passed");
    }
    void Reach()
    {
        // Same value SAT for both segments. Rounding to the host endpoint
        // excludes the box, even at a world scale of exactly one.
        unsigned n=0;
        for(auto domain:{Domain::Client,Domain::Server})
        for(auto route:{Route::List,Route::Direct,Route::Fallback})
        for(float scale:{.5f,1.f})
        {
            const auto ray=scale==1?Player(1+1.f/4096):Player();
            Sample s(route,Type::FilterProps,domain,ray,scale);
            D::Box box;box.pose.origin.z=4096;
            box.bounds={{-1,-1,35.5+scale+1./8192},{1,1,38}};
            auto shortHit=Contact(s.stage.entity),full=Contact(ray);
            assert(D::TraceBoxGeometry(box,s.stage.entity,shortHit.trace)&&shortHit.trace.fraction==1);
            assert(D::TraceBoxGeometry(box,ray,full.trace)&&full.trace.fraction<1);
            full.trace.entity=21;full.trace.contents=1;full.surfaceName="actor";
            s.o.collected=s.l.path->collected={s.a};
            s.Event(s.a,Decision::Allow,shortHit);
            s.Member(s.a,full);
            const auto r=s.Run();
            assert(r.visits==1&&r.clips==1&&r.entity.handle==0x12001&&r.local.trace.entity==21);
            assert(r.local.trace.fraction==full.trace.fraction&&r.local.trace.fraction<scale);
            auto& m=s.l.members.front();
            m.clipRay.reset();s.Run(Status::OriginalOnly,"full-clip-ray");
            m.clipRay=s.stage.entity;s.Run(Status::OriginalOnly,"full-clip-ray");
            m.clipRay=ray;m.full.reset();s.Run(Status::OriginalOnly,"full-clip");
            s.l.path.reset();s.Run(Status::OriginalOnly,"different-entity-ray");
            ++n;
        }
        std::printf("Full ray: %u SAT pairs, all shortened or rounded segments miss, full boxes hit\n",n);
    }
    void Binding()
    {
        unsigned n=0;
        for(auto route:{Route::List,Route::Direct,Route::Fallback})
        {
            Sample sample(route);
            sample.o.collected=sample.l.path->collected={sample.a,prop};
            const auto ray=sample.l.call.request.ray;
            sample.Member(sample.a,Contact(ray,.25f,21));
            sample.Member(prop,Contact(ray,.25f,world,5));
            auto actor=[&]{sample.Event(sample.a,Decision::Allow,Contact(sample.stage.entity));};
            if(route!=Route::List)actor();
            sample.Event(prop,Decision::Unfiltered,Contact(sample.stage.entity));
            if(route==Route::List)actor();
            assert(sample.Run().local.trace.entity==(route==Route::List?world:21));
            auto reject=[&](auto edit,const char* why="full-collection-binding"){
                auto s=sample;edit(s,*s.l.path);
                auto result=s.Run(Status::OriginalOnly,why);assert(!result.clips);++n;
            };
            using F=C::FullPath;
            reject([](Sample&,F& f){f.complete=false;});
            reject([](Sample&,F& f){f.source=C::Collection::Unknown;});
            reject([&](Sample&,F& f){f.source=route==Route::List?C::Collection::AlongRay:C::Collection::PreparedList;});
            reject([](Sample&,F& f){++f.parent;});
            reject([](Sample&,F& f){++f.call.query;});
            reject([](Sample&,F& f){++f.call.site;});
            reject([](Sample&,F& f){++f.call.invocation;});
            reject([](Sample&,F& f){++f.call.pass;});
            reject([](Sample&,F& f){++f.call.player;});
            reject([](Sample&,F& f){++f.call.entry;});
            reject([](Sample&,F& f){++f.call.filter;});
            reject([](Sample&,F& f){++f.call.request.version.pair;});
            reject([](Sample&,F& f){++f.call.request.mask;});
            reject([](Sample& s,F& f){f.call.request.ray=s.stage.entity;});
            reject([](Sample&,F& f){f.call.request.ray.offset[1]=4;});
            reject([&](Sample&,F& f){f.collected.resize(route==Route::List?4097:1025);},"full-collection-size");
            if(route==Route::List)
            {
                reject([](Sample&,F& f){++f.call.generation;});
                reject([](Sample&,F& f){++f.call.bounds.mins[1];});
                reject([](Sample&,F& f){std::swap(f.collected[0],f.collected[1]);},"full-collection-order");
                reject([](Sample&,F& f){f.collected.pop_back();},"full-collection-order");
                reject([](Sample&,F& f){++std::get<C::Prop>(f.collected[1]).model;},"full-collection-order");
            }
            else
            {
                if(route==Route::Fallback)reject([](Sample& s,F& f){f.call=s.o.call;});
                reject([](Sample& s,F& f){f.collected.push_back(s.a);},"full-duplicate");
                reject([](Sample&,F& f){++std::get<C::Prop>(f.collected[1]).model;},"full-identity");
                reject([](Sample&,F& f){std::get<C::Actor>(f.collected[0]).trace.primary++;},"full-identity");
                reject([](Sample& s,F& f){
                    s.a.partition.identity.handle+=0x1000;s.a.trace=s.a.partition;
                    f.collected[0]=s.l.members[0].key=s.a;
                },"full-identity");
                reject([](Sample& s,F& f){
                    s.b.partition.token=s.a.partition.token;s.b.trace=s.b.partition;
                    f.collected[0]=s.l.members[0].key=s.b;
                },"full-identity");
                reject([](Sample&,F& f){f.collected.emplace_back(C::Prop{4096,89,23});},"full-identity");
                reject([](Sample&,F& f){f.collected.emplace_back(other);},"inventory-size");
                reject([](Sample& s,F&){s.l.members[1].key=other;},"inventory-identity");
            }
        }
        Sample same(Route::Direct,Type::Everything,Domain::Client,Player(2),1);
        same.l.path->collected={prop};same.Member(prop,Contact(Player(2),.25f,world,5));
        same.Run(Status::OriginalOnly,"full-collection-order");
        assert(n==70);
        std::printf("Binding: %u invalid collection or inventory pairs, identical-ray conflict rejected\n",n);
    }

    void Changes()
    {
        unsigned n=0;
        for(auto route:{Route::Direct,Route::Fallback})
        for(auto domain:{Domain::Client,Domain::Server})
        {
            for(auto type:{Type::Everything,Type::FilterProps})
            for(bool before:{false,true})
            {
                Sample s(route,type,domain);
                s.o.collected={s.a};
                s.Event(s.a,Decision::Allow,Contact(s.stage.entity));
                const auto& ray=s.l.call.request.ray;
                s.l.path->collected={s.a,prop};
                if(before)std::swap(s.l.path->collected[0],s.l.path->collected[1]);
                s.Member(prop,Contact(ray,.75f,world,5));
                s.Member(s.a,Contact(ray,.75f,21));
                if(type==Type::FilterProps)
                {
                    auto r=s.Run(Status::OriginalOnly,"missing-filter");
                    assert(r.added==1&&!r.dropped&&r.clips==unsigned(!before));
                }
                else
                {
                    auto r=s.Run();
                    assert(r.added==1&&!r.dropped&&r.visits==1&&r.clips==2);
                    assert(r.local.trace.entity==(before?world:21));
                    assert(r.local.trace.hitbox==(before?5u:0u));
                }
                // Neither a value nor geometric coverage authorizes a new actor.
                s.l.path->collected[before?0:1]=s.l.members[0].key=s.b;
                s.l.members[0].full=Contact(ray,.125f,22);
                s.Run(Status::OriginalOnly,"missing-filter");
                ++n;
            }
            Sample s(route,Type::Everything,domain);
            const auto& ray=s.l.call.request.ray;
            s.o.collected={prop,s.a,s.b};
            s.Event(prop,Decision::Unfiltered,Contact(s.stage.entity));
            s.Event(s.a,Decision::Deny);
            s.Event(s.b,Decision::Allow,Contact(s.stage.entity));
            s.l.path->collected={s.a,other,s.b};
            s.Member(s.b,Contact(ray,.5f,22));s.Member(s.a);
            s.Member(other,Contact(ray,.5f,world,4));
            auto r=s.Run();
            assert(r.added==1&&r.dropped==1&&r.visits==3&&r.clips==2&&r.prop==3);
            std::swap(s.l.path->collected[0],s.l.path->collected[2]);
            s.Run(Status::OriginalOnly,"filter-order");
            s.l.path->collected.pop_back();s.l.members.erase(s.l.members.begin()+1);
            s.Run(Status::OriginalOnly,"filter-order");

            Sample terminal(route,Type::Everything,domain);
            terminal.o.collected=terminal.l.path->collected={terminal.a,prop};
            auto overlap=Contact(terminal.stage.entity,0,21);
            overlap.trace.allsolid=overlap.trace.startsolid=1;
            terminal.Event(terminal.a,Decision::Allow,overlap);
            terminal.Member(terminal.a,Contact(ray));
            terminal.Member(prop,Contact(ray,.25f,world,5));
            terminal.Run(Status::OriginalOnly,"unknown-suffix");
            terminal.l.path->collected[1]=terminal.l.members[1].key=other;
            terminal.l.members[1].full=Contact(ray,.25f,world,4);
            terminal.Run(Status::OriginalOnly,"unknown-suffix");
            terminal.l.members[0].full=overlap;
            assert(terminal.Run().clips==1);
            // Different membership is valid only for the changed ray.
            // Even the ignored raw props must not alias an existing token.
            Sample ignored(route,Type::EntitiesOnly,domain,Player(1+1.f/4096),1);
            ignored.o.collected={ignored.a};
            ignored.Event(ignored.a,Decision::Allow,Contact(ignored.stage.entity));
            ignored.l.path->collected={prop,ignored.a};
            ignored.Member(ignored.a,Contact(ignored.l.call.request.ray,.5f,21));
            assert(ignored.Run().local.trace.entity==21);
            std::get<C::Prop>(ignored.l.path->collected[0]).token=21;
            ignored.Run(Status::OriginalOnly,"full-identity");
        }
        // Client trace and partition tokens can differ. A full-only member
        // cannot reuse the returned token even if the old slot is absent.
        Sample client(Route::Direct,Type::Everything,Domain::Client);
        client.a.trace.token=45;client.a.trace.primary=9;
        client.o.collected={client.a};client.Event(client.a,Decision::Deny);
        C::Prop alias{8,45,90};
        client.l.path->collected={alias};client.Member(alias,Contact(Player(),.5f,world,9));
        client.Run(Status::OriginalOnly,"full-identity");
        std::printf("Membership: %u added prop/actor pairs, dropped members, deny order, unseen suffix and token aliases\n",n);
    }
    // The original movement inputs are archived. Boxes, world responses,
    // callback decisions and membership in either collection are controls.
    void BeyondWall(const Q::Ray& ray,Route route,const H::Bounds& bounds,unsigned id,std::FILE* out)
    {
        unsigned axis=0;
        for(unsigned k=1;k<3;++k)if(std::fabs(ray.delta[k])>std::fabs(ray.delta[axis]))axis=k;
        const double step=ray.delta[axis];
        assert(std::fabs(step)>1.);
        D::Box box;
        for(unsigned k=0;k<3;++k)
        {
            box.pose.origin[k]=ray.start[k]+.75*ray.delta[k];
            box.bounds.mins[k]=-1;box.bounds.maxs[k]=1;
        }
        box.pose.origin[axis]+=(step>0?1.:-1.)*(1.+ray.extents[axis]);
        Q::Trace full,shorter;
        const auto shortRay=H::Begin(H::Route::Ray,Type::Everything,ray,Contact(ray,.5f,world).trace).entity;
        assert(D::TraceBoxGeometry(box,shortRay,shorter)&&shorter.fraction==1&&!shorter.startsolid);
        assert(D::TraceBoxGeometry(box,ray,full)&&!full.startsolid);
        const auto expected=float(.75-.03125/std::fabs(step));
        assert(full.fraction==expected&&expected>.5f);
        const bool list=route==Route::List;
        for(unsigned mode=0;mode<3;++mode)
        {
            const bool actor=mode==0;
            const auto type=mode==2?Type::FilterProps:Type::Everything;
            Sample s(route,type,Domain::Server,ray,.5f,false,&bounds,id*4+mode);
            const C::Key key=actor?C::Key(s.a):C::Key(prop);
            D::Hit h;h.trace=full;h.trace.entity=actor?21:world;h.trace.hitbox=actor?0:5;
            h.surfaceName=actor?"actor":"**studio**";
            s.l.path->collected={key};s.Member(key,h);
            if(list)
            {
                s.o.collected={key};
                s.Event(key,mode==1?Decision::Unfiltered:Decision::Allow,{},true);
            }
            const bool approved=list||mode==1;
            auto r=s.Run(approved?Status::Compared:Status::OriginalOnly,approved?"compared":"missing-filter");
            assert(r.original.trace.fraction==.5f&&r.added==unsigned(!list)&&r.visits==unsigned(list));
            if(approved)assert(r.local.trace.fraction==expected&&r.local.trace.entity==h.trace.entity&&
                               r.local.trace.hitbox==h.trace.hitbox&&r.clips==1);
            else assert(!r.clips);
            if(out)std::fprintf(out,"%u,%u,%u,%u,%.9g,%.9g,%.9g,%u,%u,%s\n",
                id,unsigned(route),mode,axis,step,double(shortRay.delta[axis]),double(r.local.trace.fraction),
                r.visits,r.clips,r.reason);
        }
    }
    void Archive(const char* input,const char* output)
    {
        std::ifstream in(input,std::ios::binary);assert(in);
        std::FILE* out=nullptr;
        if(output)assert(!fopen_s(&out,output,"wx")&&out);
        auto read=[&](auto& a){in.read(reinterpret_cast<char*>(&a),sizeof(a));assert(in);};
        unsigned count=0,early=0,unchanged=0,recovered=0,stationary=0,tiny=0,probes[3]{};
        while(in.peek()!=std::char_traits<char>::eof())
        {
            unsigned path,type,solid;float fraction;H::Bounds bounds;Q::Ray ray;
            read(path);read(type);read(solid);read(fraction);read(bounds);read(ray);
            assert(path<3&&unsigned(H::ChooseRoute(ray,path?&bounds:nullptr))==path);
            const auto route=!path?Route::Direct:path==1?Route::List:Route::Fallback;
            Sample s(route,Type(type),Domain::Client,ray,fraction,solid!=0,&bounds,++count);
            if(!s.stage.visit)
            {
                s.Run(Status::OriginalOnly,"no-entity-stage");++early;continue;
            }
            s.o.collected=s.l.path->collected={s.a};
            s.Event(s.a,Decision::Allow,Contact(s.stage.entity,.25f,21));
            s.Member(s.a,Contact(ray,.25f,21));
            const auto result=s.Run();
            assert(result.local.trace.entity==21&&result.local.trace.fraction==.25f&&result.clips==1);
            const bool changed=s.stage.worldScale!=1||std::memcmp(ray.delta,s.stage.entity.delta,3*sizeof(float));
            s.l.path.reset();
            if(changed)
            {
                s.Run(Status::OriginalOnly,"different-entity-ray");++recovered;
                stationary+=!ray.swept;
                tiny+=s.stage.entity.swept&&!s.stage.entity.delta[0]&&!s.stage.entity.delta[1]&&!s.stage.entity.delta[2];
            }
            else {s.Run();++unchanged;}
            if(ray.swept&&Type(type)==Type::Everything&&fraction==.5f&&!solid)
            {
                BeyondWall(ray,route,bounds,count,out);++probes[path];
            }
        }
        if(out)assert(!std::fclose(out));
        assert(count==3720&&early==1116&&recovered==1860&&unchanged==744);
        assert(probes[0]==99&&probes[1]==99&&probes[2]==99);
        std::printf("Archive %u: early %u, unchanged %u, full evidence %u (%u stationary, %u swept rounded to zero)\n",
                    count,early,unchanged,recovered,stationary,tiny);
        std::printf("Beyond wall: %u swept x 3 routes x 3 cases\n",probes[0]);
    }
}
int main(int argc,char** argv)
{
    Limits();Reach();Binding();Changes();
    if(argc>=2)Archive(argv[1],argc>=3?argv[2]:nullptr);
}
