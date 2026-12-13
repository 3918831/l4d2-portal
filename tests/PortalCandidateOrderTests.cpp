#include "../src/Portal/PortalCandidateOrder.h"
#include "fixtures/PortalEntityRayFixture.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>

namespace C=PortalCandidateOrder;
namespace D=PortalDynamicQuery;
namespace S=D::S;
namespace Q=D::Q;
namespace H=HostEntityTest;

namespace
{
    constexpr Q::Word world=7,actor=11;
    const C::Prop floorProp{3,19,300};
    D::Hit Contact(const Q::Ray& ray,unsigned mode,bool prop)
    {
        D::Hit hit;auto& t=hit.trace;
        switch(mode)
        {
        case 0:break;
        case 1:t.fraction=0;break;
        case 2:t.fraction=std::nextafter(.25f,0.f);break;
        case 3:t.fraction=.25f;break;
        case 4:t.fraction=std::nextafter(.25f,1.f);break;
        case 5:t.fraction=.5f;break;
        case 6:t.startsolid=1;t.fraction=0;t.left=.5f;break;
        case 7:t.startsolid=1;t.left=.25f;break;
        case 8:t.startsolid=t.allsolid=1;t.fraction=0;break;
        default:assert(false);
        }
        if(mode)
        {
            t.entity=prop?world:actor;t.contents=1;t.surfaceProps=prop?17:21;
            t.hitbox=prop?4:0;hit.surfaceName=prop?"**studio**":"wall";
            if(!t.startsolid)t.normal[prop?2:0]=prop?1.f:-1.f;
        }
        for(unsigned i=0;i<3;++i)
        {
            const float origin=ray.start[i]+ray.offset[i];
            t.start[i]=origin+t.left*ray.delta[i];t.end[i]=origin+t.fraction*ray.delta[i];
        }
        return hit;
    }
    using Route=C::Route;
    using Type=S::TraceType;
    void BindFallback(C::Observed& o)
    {
        if(o.route!=Route::Fallback)return;
        auto child=o.call;
        ++child.query;++child.site;child.list=0;child.generation=0;
        o.fallback=C::NestedRay{o.call.query,child};
    }
    struct Sample
    {
        C::Observed original;
        C::Local local;
        C::Actor entity;
        Sample(Route path=Route::Direct,unsigned p=3,unsigned d=3,S::P::Domain domain=S::P::Domain::Server,
               Type type=Type::FilterProps,bool propFirst=false)
        {
            entity.partition={{9,0x95002,domain},actor,990};
            entity.trace=entity.partition;
            auto& call=original.call;call.player=0x56001;call.invocation=5;call.command=27;
            call.query=61;call.site=34;call.entry=1;call.filter=3;
            auto& s=call.request;s.version={9,2};s.mask=1;s.domain=domain;s.world={domain,9,world};s.type=type;
            auto& ray=s.ray;ray.start[2]=36;ray.offset[2]=-36;ray.delta[0]=8;ray.swept=1;
            ray.extents[0]=16;ray.extents[1]=16;ray.extents[2]=36;
            if(path!=Route::Direct)
            {
                call.list=95;call.generation=2;
                call.bounds={{-16,-16,0},{24,16,72}};
                if(path==Route::Fallback)call.bounds.maxs[0]=std::nextafter(24.f,0.f);
            }
            original.route=path;original.complete=true;original.entityRay=ray;
            original.collected={entity,floorProp};
            if(propFirst)std::swap(original.collected[0],original.collected[1]);
            original.world=Contact(ray,0,false);
            local.call=call;local.complete=true;local.base=original.world;
            local.members={{floorProp,Contact(ray,p,true)},{entity,Contact(ray,d,false)}};
            auto stage=H::Begin(path==Route::List?H::Route::List:H::Route::Ray,type,ray,original.world->trace);
            D::Hit out=*original.world;
            for(unsigned i=0;i<2&&!stage.trace.allsolid;++i)
            {
                const bool prop=(i==0)==(propFirst||path==Route::List);
                const auto& member=local.members[prop?0:1];
                if(prop&&type==Type::EntitiesOnly)continue;
                const auto permission=prop&&type==Type::Everything?C::Decision::Unfiltered:C::Decision::Allow;
                original.events.push_back({member.key,1,permission,false,member.full});
                if(stage.Consider(member.full->trace))out=*member.full;
            }
            out.trace=stage.Finish();original.returned=out;
            if(type==Type::EntitiesOnly)original.world.reset();
            BindFallback(original);
        }
        C::Result Run()const{return C::Replay(original,local);}
    };
    void Matrix()
    {
        unsigned n=0,stops=0,different=0;
        for(auto domain:{S::P::Domain::Client,S::P::Domain::Server})
        for(auto path:{Route::Direct,Route::List,Route::Fallback})
        for(bool propFirst:{false,true})for(unsigned p=0;p<9;++p)for(unsigned d=0;d<9;++d)
        {
            Sample s(path,p,d,domain,Type::FilterProps,propFirst);
            auto r=s.Run();
            assert(r.status==C::Status::Compared);
            assert(!std::memcmp(&r.local.trace,&s.original.returned->trace,sizeof(Q::Trace)));
            assert(r.local.surfaceName==s.original.returned->surfaceName);
            assert(r.visits==s.original.events.size()&&r.clips==r.visits);
            if(r.local.trace.entity==actor)assert(r.entity.handle==0x95002&&r.entity.domain==domain&&r.prop==UINT32_MAX);
            else if(r.local.trace.entity==world)assert(r.prop==3&&r.entity.handle==UINT32_MAX);
            else assert(r.prop==UINT32_MAX&&r.entity.handle==UINT32_MAX);
            if(r.visits<2)++stops;
            Sample baseline(Route::List,p,d,domain);
            different+=baseline.original.returned->trace.entity!=r.local.trace.entity;
            ++n;
        }
        assert(n==972&&stops==108&&different==80);
        std::printf("matrix: %u orders, %u early stops, %u owners differing from list\n",n,stops,different);
    }
    void Rejections()
    {
        unsigned invalid=0,incomplete=0;
        auto check=[&](auto edit,C::Status expected=C::Status::Invalid){
            Sample s;edit(s.original,s.local);
            const auto r=s.Run();
            if(r.status!=expected)std::fprintf(stderr,"case %u: %s\n",invalid+incomplete+1,r.reason);
            assert(r.status==expected&&!r.local.trace.entity&&r.prop==UINT32_MAX&&r.entity.handle==UINT32_MAX);
            if(expected==C::Status::Invalid){++invalid;assert(!r.original.trace.entity);}
            else {++incomplete;assert(r.original.trace.entity==actor);}
        };
        using O=C::Observed;using L=C::Local;
        const auto only=C::Status::OriginalOnly;
        check([](O& o,L&){o.complete=false;});
        check([](O& o,L&){o.route=Route::Fallback;});
        check([](O& o,L&){o.route=Route::Unknown;});
        check([](O& o,L&){o.entityRay.reset();});
        check([](O& o,L&){o.entityRay->delta[0]=7;});
        check([](O& o,L&){o.world.reset();});
        check([](O& o,L&){o.returned.reset();});
        check([](O& o,L&){o.returned->trace.surfaceProps++;});
        check([](O& o,L&){o.returned->surfaceName+="x";});
        check([](O& o,L&){o.events[0].mask^=2;});
        check([](O& o,L&){o.events[0].decision=C::Decision::Unfiltered;});
        check([](O& o,L&){o.events[0].decision=C::Decision::Deny;});
        check([](O& o,L&){o.events[0].decision=C::Decision::Unknown;});
        check([](O& o,L&){o.events[1].boundsMiss=true;o.events[1].clip.reset();});
        check([](O& o,L&){o.events[1].clip->trace.hitbox++;});
        check([](O& o,L&){o.events[0].clip->trace.entity=world;});
        check([](O& o,L&){o.events[0].clip.reset();});
        check([](O& o,L&){o.events.pop_back();});
        check([](O& o,L&){std::swap(o.events[0],o.events[1]);});
        check([](O& o,L&){std::swap(o.collected[0],o.collected[1]);});
        check([](O& o,L&){std::get<C::Actor>(o.events[0].key).partition.identity.handle^=0x1000;});
        check([](O& o,L&){std::get<C::Prop>(o.events[1].key).model++;});
        check([](O& o,L&){auto e=std::get<C::Actor>(o.collected[0]);
                             e.partition.identity.handle^=0x1000;e.partition.token++;e.trace=e.partition;
                             o.collected.push_back(e);});
        check([](O& o,L&){std::get<C::Prop>(o.collected[1]).token=actor;});
        check([](O&,L& l){l.call.query++;});
        check([](O&,L& l){l.call.invocation++;});
        check([](O&,L& l){l.call.player^=0x1000;});
        check([](O&,L& l){l.call.pass++;});
        check([](O&,L& l){l.call.site++;});
        check([](O&,L& l){l.call.entry^=1;});
        check([](O&,L& l){l.call.command++;});
        check([](O&,L& l){l.call.filter++;});
        check([](O&,L& l){l.call.request.world.entity++;});
        check([](O&,L& l){l.call.request.version.pair++;});
        check([](O&,L& l){l.call.request.domain=S::P::Domain::Client;});
        check([](O&,L& l){l.call.request.mask++;});
        check([](O&,L& l){l.call.request.type=Type::Everything;});
        check([](O&,L& l){l.call.request.ray.offset[2]=0;});
        check([](O&,L& l){l.call.request.ray.extents[1]+=1;});
        check([](O&,L& l){l.call.request.ray.swept=0;});
        check([](O&,L& l){l.complete=false;},only);
        check([](O&,L& l){l.remoteRelevant=true;},only);
        check([](O&,L& l){l.base.reset();},only);
        check([](O&,L& l){l.base=l.members[0].full;},only);
        check([](O&,L& l){l.members.pop_back();},only);
        check([](O&,L& l){l.members[0]=l.members[1];},only);
        check([](O&,L& l){std::get<C::Actor>(l.members[1].key).partition.identity.handle^=0x1000;},only);
        check([](O&,L& l){std::get<C::Actor>(l.members[1].key).partition.primary++;},only);
        check([](O&,L& l){std::get<C::Actor>(l.members[1].key).partition.token++;},only);
        check([](O&,L& l){std::get<C::Prop>(l.members[0].key).model++;},only);
        check([](O&,L& l){l.members[1].full.reset();},only);
        check([](O&,L& l){l.members[0].full->trace.hitbox=1;},only);
        check([](O&,L& l){l.members[1].full->trace.entity=world;},only);
        std::printf("rejections: %u invalid originals or pairings, %u original only\n",invalid,incomplete);
    }
    void Paths()
    {
        const auto compared=C::Status::Compared,invalid=C::Status::Invalid,only=C::Status::OriginalOnly;
        for(auto path:{Route::List,Route::Fallback})
        {
            Sample s(path);
            s.local.call.generation++;
            assert(s.Run().status==invalid);
            s.local.call=s.original.call;s.local.call.list++;
            assert(s.Run().status==invalid);
            s.local.call=s.original.call;s.local.call.bounds.mins[1]--;
            assert(s.Run().status==invalid);
            s.local.call=s.original.call;
            s.original.route=path==Route::List?Route::Fallback:Route::List;
            assert(s.Run().status==invalid);
        }
        for(unsigned axis=0;axis<3;++axis)for(bool upper:{false,true})
        {
            Sample s(Route::List);
            auto& b=s.original.call.bounds;
            float& f=upper?b.maxs[axis]:b.mins[axis];
            f=std::nextafter(f,upper?-1e4f:1e4f);s.local.call=s.original.call;
            assert(s.Run().status==invalid);
        }
        Sample skip(Route::List,3,3,S::P::Domain::Client,Type::EntitiesOnly);
        skip.local.members.erase(skip.local.members.begin());
        assert(skip.Run().status==compared&&skip.Run().local.trace.entity==actor&&skip.Run().visits==1);
        Sample unfiltered(Route::Direct,3,3,S::P::Domain::Client,Type::Everything);
        assert(unfiltered.Run().status==compared);
        unfiltered.original.events[1].decision=C::Decision::Allow;
        assert(unfiltered.Run().status==invalid);
        Sample denied(Route::Direct,3,0);
        denied.original.events[0].decision=C::Decision::Deny;denied.original.events[0].clip.reset();
        denied.local.members[1].full.reset();
        const auto allowed=denied.Run();
        assert(allowed.status==compared&&allowed.visits==2&&allowed.clips==1&&allowed.prop==3);
        std::get<C::Actor>(denied.local.members[1].key).partition.primary++;
        assert(denied.Run().status==only);
        Sample cull(Route::List,0,3);
        auto& event=cull.original.events[0];event.boundsMiss=true;event.clip.reset();
        cull.local.members[0].full=Contact(cull.local.call.request.ray,3,true);
        auto r=cull.Run();
        assert(r.status==compared&&r.original.trace.entity==actor&&r.local.trace.entity==world&&r.clips==2);
        event.decision=C::Decision::Deny;
        assert(cull.Run().status==invalid);
        Sample stop(Route::Direct,3,8);
        assert(stop.Run().visits==1);
        stop.local.members[1].full=Contact(stop.local.call.request.ray,0,false);
        r=stop.Run();
        assert(r.status==only&&!std::strcmp(r.reason,"unknown-suffix")&&!r.local.trace.entity);
        stop.original.events.push_back(cull.original.events[0]);
        assert(stop.Run().status==invalid);
        Sample earlier;
        earlier.local.members[1].full=Contact(earlier.local.call.request.ray,8,false);
        earlier.local.members[0].full.reset();
        r=earlier.Run();
        assert(r.status==compared&&r.visits==2&&r.clips==1&&r.local.trace.allsolid);
        std::get<C::Prop>(earlier.local.members[0].key).token++;
        assert(earlier.Run().status==only);
        Sample pad;
        pad.local.call.request.ray.pad[1]=13;pad.local.call.request.ray.start[3]=99;
        pad.original.entityRay->delta[3]=123;
        assert(pad.Run().status==compared);
        Sample changed(Route::Direct,3,3);
        changed.local.members[1].full=Contact(changed.local.call.request.ray,5,false);
        changed.local.members[0].full->value.adapted=true;
        r=changed.Run();
        assert(r.status==compared&&r.original.trace.entity==actor&&r.prop==3&&r.local.value.adapted);
        std::printf("paths: generation, all six bounds, trace types, denies, culls, suffix, padding and provenance passed\n");
    }
    // Old raw player rays and synthetic world conditions from the entity-ray
    // comparison. Candidate identities, contacts and list bounds are controls.
    void Archived(const char* path)
    {
        std::ifstream in(path,std::ios::binary);
        assert(in);
        auto read=[&](auto& a){in.read(reinterpret_cast<char*>(&a),sizeof(a));assert(in);};
        unsigned n=0,early=0,changed=0,compared=0,rounded=0;
        while(in.peek()!=std::char_traits<char>::eof())
        {
            unsigned route,type,solid;float fraction;
            H::Bounds bounds;Q::Ray ray;
            read(route);read(type);read(solid);read(fraction);read(bounds);read(ray);
            auto actual=H::ChooseRoute(ray,route?&bounds:nullptr);assert(unsigned(actual)==route);
            Sample s(route==0?Route::Direct:route==1?Route::List:Route::Fallback);
            auto& o=s.original;
            auto& call=o.call;call.query=++n;call.request.ray=ray;call.request.type=Type(type);
            for(unsigned i=0;i<3;++i){call.bounds.mins[i]=bounds.mins[i];call.bounds.maxs[i]=bounds.maxs[i];}
            o.collected.clear();o.events.clear();o.entityRay.reset();
            auto w=Contact(ray,0,false);
            if(type!=unsigned(Type::EntitiesOnly)&&(fraction<1||solid))
            {
                auto& t=w.trace;
                t.startsolid=std::uint8_t(solid);t.fraction=fraction;t.normal[2]=1;t.contents=1;
                t.entity=world;w.surfaceName="ground";
                for(unsigned i=0;i<3;++i)t.end[i]=t.start[i]+fraction*ray.delta[i];
            }
            if(type==unsigned(Type::EntitiesOnly))o.world.reset();
            else o.world=w;
            BindFallback(o);
            auto stage=H::Begin(actual,Type(type),ray,w.trace);
            s.local.call=call;s.local.base=Contact(ray,0,false);s.local.members.clear();
            if(stage.visit)
            {
                o.entityRay=stage.entity;o.collected.push_back(s.entity);
                auto body=Contact(stage.entity,3,false);
                o.events.push_back({s.entity,1,C::Decision::Allow,false,body});
                if(stage.Consider(body.trace))w=body;
                s.local.members.push_back({s.entity,Contact(ray,3,false)});
            }
            w.trace=stage.Finish();o.returned=w;
            const auto r=s.Run();
            if(r.status==C::Status::Invalid)std::fprintf(stderr,"archive %u: %s\n",n,r.reason);
            assert(r.status!=C::Status::Invalid&&!std::memcmp(&r.original.trace,&w.trace,sizeof(Q::Trace)));
            if(!stage.visit){++early;assert(!std::strcmp(r.reason,"no-entity-stage"));}
            else if(stage.worldScale!=1||std::memcmp(ray.delta,stage.entity.delta,3*sizeof(float)))
            {
                ++changed;rounded+=stage.worldScale==1;
                assert(r.status==C::Status::OriginalOnly&&!std::strcmp(r.reason,"different-entity-ray"));
            }
            else {++compared;assert(r.status==C::Status::Compared&&r.local.trace.entity==actor);}
        }
        assert(n==3720&&early==1116&&n==early+changed+compared);
        std::printf("archive: %u rows, %u early, %u different rays (%u at scale 1), %u compared\n",
            n,early,changed,rounded,compared);
    }
    void Boundary()
    {
        const auto compared=C::Status::Compared,invalid=C::Status::Invalid,only=C::Status::OriginalOnly;
        // A null filter selects the host hit-all filter. It cannot deny an actor.
        Sample s(Route::Direct,3,0,S::P::Domain::Server,Type::Everything);
        s.original.call.filter=s.local.call.filter=0;
        assert(s.Run().status==compared);
        s.original.events[0].decision=C::Decision::Deny;s.original.events[0].clip.reset();
        assert(s.Run().status==invalid);
        // Identity expansion must be checked even for never-visited suffixes.
        Sample terminal(Route::Direct,3,8);
        auto& tail=terminal.original.collected[1];
        std::get<C::Prop>(tail).token=actor;
        assert(terminal.Run().status==invalid);
        // World fraction 1 does not guarantee that the host reconstructed the full delta.
        Sample quantized;
        auto& o=quantized.original;auto& ray=o.call.request.ray;
        ray.start[0]=4096;ray.delta[0]=1.f+1.f/4096;
        quantized.local.call=o.call;
        o.world=Contact(ray,0,false);
        auto h=H::Begin(H::Route::Ray,Type::FilterProps,ray,o.world->trace);
        assert(h.entity.delta[0]!=ray.delta[0]);o.entityRay=h.entity;
        for(auto& e:o.events)
        {
            e.clip=Contact(h.entity,3,std::holds_alternative<C::Prop>(e.key));
            if(h.Consider(e.clip->trace))o.returned=e.clip;
        }
        o.returned->trace=h.Finish();
        const auto r=quantized.Run();
        assert(r.status==only&&!std::strcmp(r.reason,"different-entity-ray"));
        std::printf("boundary: hit-all, terminal suffix and endpoint rounding passed\n");
    }
    void Groups()
    {
        for(auto route:{Route::Direct,Route::List,Route::Fallback})
        {
            // A second prop and actor tie with the originals. Put higher
            // indices first within each kind and shuffle the local inventory.
            Sample s(route);
            auto& o=s.original;auto& l=s.local;
            auto actor2=s.entity;
            actor2.partition.token=23;actor2.partition.identity.handle=0x65009;
            actor2.trace=actor2.partition;
            C::Prop prop2{6,199,205};
            auto d2=*l.members[1].full;d2.trace.entity=23;d2.trace.surfaceProps=70;
            auto p2=*l.members[0].full;p2.trace.hitbox=7;p2.trace.surfaceProps=80;
            o.collected={actor2,prop2,s.entity,floorProp};
            auto p1=o.events[route==Route::List?0:1],d1=o.events[route==Route::List?1:0];
            C::Event a{actor2,1,C::Decision::Allow,false,d2},b{prop2,1,C::Decision::Allow,false,p2};
            o.events=route==Route::List?std::vector<C::Event>{b,p1,a,d1}:std::vector<C::Event>{a,b,d1,p1};
            l.members.push_back({prop2,p2});l.members.push_back({actor2,d2});
            o.returned=route==Route::List?p2:d2;
            auto r=s.Run();
            assert(r.status==C::Status::Compared&&r.clips==4&&r.visits==4);
            if(route==Route::List)assert(r.prop==6&&r.local.trace.surfaceProps==80);
            else assert(r.entity.handle==0x65009&&r.local.trace.surfaceProps==70);
            std::swap(o.events[0],o.events[1]);
            assert(s.Run().status==C::Status::Invalid);
        }
        Sample client(Route::Direct,3,3,S::P::Domain::Client);
        auto& o=client.original;auto& l=client.local;
        auto views=client.entity;views.partition.token=31;views.partition.primary=101;
        o.collected[0]=o.events[0].key=l.members[1].key=views;
        assert(client.Run().status==C::Status::Compared);
        views.trace.identity.handle^=0x1000;
        o.collected[0]=o.events[0].key=l.members[1].key=views;
        assert(client.Run().status==C::Status::Invalid);
        views.trace=views.partition;views.trace.primary++;
        o.collected[0]=o.events[0].key=l.members[1].key=views;
        assert(client.Run().status==C::Status::Invalid);
        for(auto path:{Route::List,Route::Direct,Route::Fallback})
        {
            Sample cap(path,0,0,S::P::Domain::Server,Type::EntitiesOnly);
            cap.original.collected.clear();cap.original.events.clear();cap.local.members.clear();
            auto& all=cap.original.collected;
            for(unsigned i=0;i<1025;++i)
            {
                if(i==1024)assert(cap.Run().status==C::Status::Compared);
                all.push_back(C::Prop{i,100+i,3});
            }
            assert(cap.Run().status==(path==Route::List?C::Status::Compared:C::Status::Invalid));
            cap.original.complete=false;
            assert(cap.Run().status==C::Status::Invalid);
        }
        std::printf("groups: 4-member orders, distinct client views and capacity passed\n");
    }
    void Scope()
    {
        const auto compared=C::Status::Compared,invalid=C::Status::Invalid,only=C::Status::OriginalOnly;
        Sample entities(Route::Direct,3,3,S::P::Domain::Server,Type::EntitiesOnly);
        entities.local.members.erase(entities.local.members.begin());
        entities.original.world.reset();
        assert(entities.Run().status==compared);
        entities.original.world=Contact(entities.original.call.request.ray,8,true);
        assert(entities.Run().status==invalid);
        Sample list(Route::List);auto& o=list.original;
        o.events.clear();o.entityRay.reset();
        auto t=Contact(o.call.request.ray,1,true);
        t.trace.hitbox=0;o.world=o.returned=t;
        // A list may have been built before the world returned immediately.
        assert(list.Run().status==only);
        o.entityRay=o.call.request.ray;assert(list.Run().status==invalid);
        for(unsigned i=0;i<7;++i)
        {
            Sample nested(Route::Fallback);
            auto& f=*nested.original.fallback;
            switch(i)
            {
            case 0:++f.parent;break;
            case 1:f.call.query=f.parent;break;
            case 2:++f.call.request.mask;break;
            case 3:++f.call.filter;break;
            case 4:f.call.request.ray.delta[0]=-8;break;
            case 5:f.call.site=nested.original.call.site;break;
            case 6:nested.original.fallback.reset();break;
            }
            assert(nested.Run().status==invalid);
        }
        std::printf("scope: entities-only bypass, prebuilt-list early return and nested calls passed\n");
    }
}
int main(int argc,char** argv)
{
    Matrix();Rejections();Paths();Boundary();Groups();Scope();
    if(argc==2)Archived(argv[1]);
}
