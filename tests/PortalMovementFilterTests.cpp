#include "../src/Portal/PortalMovementFilter.h"
#include <cassert>
#include <cstdio>
#include <cstring>

namespace F=PortalMovementFilter;
namespace O=F::O;
namespace D=F::D;
namespace Q=F::Q;
using Type=F::Type;
using Domain=F::S::P::Domain;
using Decision=O::Decision;

struct Sample
{
    F::Recording r;
    O::Prop prop{7,11,12};
    O::Actor actor;
    D::Hit miss;
    Q::Ray ray;
    template<class T> void Add(T v){r.steps.push_back({r.begin,unsigned(r.steps.size()),std::move(v)});}
    Sample(bool list,Domain domain,Type type=Type::Everything)
    {
        auto& c=r.call;
        c.invocation=32;c.query=99;c.player=0x7001;c.command=4;c.entry=1;c.filter=111;
        c.site=domain==Domain::Server?(list?0xf56c4:0xf56e3):(list?0xff454:0xff473);
        auto& req=c.request;req.version={3,4};req.domain=domain;req.world={domain,3,49};req.mask=7;req.type=type;
        ray.start[0]=8;ray.delta[0]=-16;ray.extents[0]=ray.extents[1]=16;ray.extents[2]=36;
        ray.offset[2]=-36;ray.swept=1;req.ray=ray;
        for(unsigned i=0;i<3;++i)
        {
            miss.trace.start[i]=ray.start[i]+ray.offset[i];
            miss.trace.end[i]=miss.trace.start[i]+ray.delta[i];
        }
        actor.partition={{3,0x6002,domain},20,25};
        actor.trace=actor.partition;
        if(domain==Domain::Client){actor.trace.token=21;actor.trace.primary=26;}
        if(list)
        {
            c.list=333;c.generation=8;
            for(unsigned i=0;i<3;++i){c.bounds.mins[i]=-60;c.bounds.maxs[i]=60;}
            r.prepared=F::Prepared{domain,3,c.invocation,c.generation,c.player,c.list,c.bounds,true,{actor,prop}};
        }
        r.begin={domain,c.invocation,c.query,3,9,c.generation,c.filter,c.list};
        Add(type);
        if(type!=Type::EntitiesOnly)
        {
            Add(F::World{miss});Add(type);
            if(type==Type::WorldOnly){Add(F::Return{ray,miss});return;}
        }
        F::Segment segment{ray,!list,{}};
        if(!list)segment.members={actor,prop};
        Add(segment);Add(type);Add(type);
        auto visit=[&](const O::Key& key,bool filtered){
            if(filtered){Add(F::Enter{key,req.mask});Add(F::Leave{key,Decision::Allow});}
            if(list)Add(F::Bounds{key,true});
            Add(F::Clip{key,ray,req.mask,miss});
        };
        if(list&&type!=Type::EntitiesOnly)visit(prop,type==Type::FilterProps);
        visit(actor,true);
        if(!list&&type!=Type::EntitiesOnly)visit(prop,type==Type::FilterProps);
        Add(F::Return{ray,miss});
    }
    void Number(){for(unsigned i=0;i<r.steps.size();++i)r.steps[i].ordinal=i;}
    void Reject()
    {
        O::Observed result;result.call.query=567;result.complete=true;
        assert(!F::Assemble(r,result));
        assert(result.call.query==567&&result.complete&&result.events.empty());
    }
};
static void Baseline()
{
    unsigned n=0;
    for(auto domain:{Domain::Server,Domain::Client})for(bool list:{false,true})
    for(auto type:{Type::Everything,Type::EntitiesOnly,Type::WorldOnly,Type::FilterProps})
    {
        Sample t(list,domain,type);
        O::Observed o;assert(F::Assemble(t.r,o)&&o.complete);
        assert(o.route==(list?O::Route::List:O::Route::Direct));
        assert(o.events.size()==(type==Type::WorldOnly?0u:type==Type::EntitiesOnly?1u:2u));
        O::Local l;l.call=o.call;l.base=t.miss;l.complete=true;
        for(const auto& e:o.events)l.members.push_back({e.key,t.miss,{}});
        const auto result=O::Replay(o,l);
        assert(result.status==(type==Type::WorldOnly?O::Status::OriginalOnly:O::Status::Compared));++n;
    }
    std::printf("movement filter: %u verified original returns\n",n);
}
static void Prefix()
{
    unsigned total=0;
    for(auto d:{Domain::Server,Domain::Client})for(bool list:{false,true})
    {
        Sample base(list,d,Type::FilterProps);
        for(unsigned i=0;i<base.r.steps.size();++i)for(unsigned mode=0;mode<14;++mode)
        {
            auto t=base;
            auto& v=t.r.steps;auto& s=v[i].stamp;
            switch(mode)
            {
            case 0:s.domain=d==Domain::Server?Domain::Client:Domain::Server;break;
            case 1:++s.invocation;break;
            case 2:++s.query;break;
            case 3:++s.lifetime;break;
            case 4:++s.revision;break;
            case 5:++s.generation;break;
            case 6:++s.filter;break;
            case 7:++s.list;break;
            case 8:v[i].ordinal++;break;
            case 9:v.erase(v.begin()+i);t.Number();break;
            case 10:{auto copy=v[i];v.insert(v.begin()+i,copy);t.Number();break;}
            case 11:v[i].action=F::Interrupted{};break;
            case 12:v.resize(i);break;
            case 13:v.insert(v.begin()+i,{s,i,F::Interrupted{}});t.Number();break;
            }
            t.Reject();++total;
        }
    }
    assert(total==784);
    std::printf("movement filter: %u missing, duplicate, aborted or rebound edges rejected\n",total);
}
static void Faults()
{
    for(unsigned mode=0;mode<36;++mode)
    {
        Sample t(true,Domain::Server,Type::FilterProps);
        auto& v=t.r.steps;auto& p=*t.r.prepared;
        switch(mode)
        {
        case 0:p.complete=false;break;
        case 1:p.map++;break;
        case 2:p.player++;break;
        case 3:p.list++;break;
        case 4:p.generation++;break;
        case 5:p.invocation++;break;
        case 6:p.domain=Domain::Client;break;
        case 7:p.stored.maxs[0]++;break;
        case 8:t.r.prepared.reset();break;
        case 9:t.r.call.site=0xf56e3;break;
        case 10:t.r.call.site=0xff454;break;
        case 11:t.r.call.site=0x3d3f1;break;
        case 12:std::get<F::Segment>(v[3].action).members=p.members;break;
        case 13:std::get<F::Segment>(v[3].action).collected=true;break;
        case 14:std::get<F::Enter>(v[6].action).mask++;break;
        case 15:std::get<F::Leave>(v[7].action).key=t.actor;break;
        case 16:std::get<F::Leave>(v[7].action).decision=Decision::Unknown;break;
        case 17:std::get<F::Bounds>(v[8].action).key=t.actor;break;
        case 18:std::get<F::Bounds>(v[8].action).intersects=false;break;
        case 19:std::get<F::Clip>(v[9].action).ray.extents[0]--;break;
        case 20:std::get<F::Clip>(v[9].action).mask++;break;
        case 21:std::get<F::Clip>(v[9].action).key=t.actor;break;
        case 22:std::get<F::Return>(v.back().action).ray.offset[1]++;break;
        case 23:std::get<F::Return>(v.back().action).result.trace.contents=100;break;
        case 24:std::swap(v[7].action,v[8].action);break;
        case 25:std::swap(v[6].action,v[7].action);break;
        case 26:std::get<F::Enter>(v[6].action).key=t.actor;break;
        case 27:std::get<F::Leave>(v[7].action).decision=Decision::Deny;break;
        case 28:v[4].action=Type::Everything;break; // changed back at the next type read
        case 29:std::get<F::Segment>(v[3].action).ray.delta[0]++;break;
        case 30:p.stored.maxs[0]=t.r.call.bounds.maxs[0]=0;break;
        case 31:t.r.begin.filter++;break;
        case 32:t.r.begin.lifetime=0;for(auto& z:v)z.stamp=t.r.begin;break;
        case 33:t.r.begin.revision=0;for(auto& z:v)z.stamp=t.r.begin;break;
        case 34:v.erase(v.begin()+6,v.end()-1);t.Number();break;
        case 35:t.Add(F::Interrupted{});break;
        }
        t.Reject();
    }
    std::puts("movement filter: 36 list, callback, mutation and return faults rejected");
}
static void Branches()
{
    for(bool list:{false,true})
    {
        // Host world startsolid ends direct, fraction zero ends list.
        Sample t(list,Domain::Client);
        auto world=t.miss;
        world.trace.entity=49;world.trace.normal[0]=1;world.surfaceName="wall";
        world.trace.fraction=list?0.f:.25f;world.trace.startsolid=!list;
        t.r.steps.resize(1);t.Add(F::World{world});t.Add(F::Return{t.ray,world});
        O::Observed o;assert(F::Assemble(t.r,o)&&!o.entityRay&&o.events.empty());
        t.r.steps.insert(t.r.steps.begin()+2,{t.r.begin,2,Type::Everything});t.Number();t.Reject();

        Sample a(list,Domain::Server,Type::FilterProps);
        auto& steps=a.r.steps;
        const auto hitIndex=list?9:8;
        auto& hit=std::get<F::Clip>(steps[hitIndex].action).result;
        hit.trace.entity=list?49:20;hit.trace.hitbox=list?8:0;hit.surfaceName="overlap";
        hit.trace.fraction=0;hit.trace.allsolid=hit.trace.startsolid=1;
        auto output=hit;
        steps.resize(hitIndex+1);a.Add(F::Return{a.ray,output});
        assert(F::Assemble(a.r,o)&&o.events.size()==1&&o.returned->trace.allsolid);
        O::Local l;l.call=o.call;l.base=a.miss;l.complete=true;
        l.members={{a.actor,a.miss,{}},{a.prop,a.miss,{}}};
        const auto replay=O::Replay(o,l);
        assert(replay.status==O::Status::OriginalOnly&&!std::strcmp(replay.reason,"unknown-suffix"));

        Sample b(list,Domain::Server,Type::FilterProps);
        auto& seq=b.r.steps;
        std::get<F::Leave>(seq[7].action).decision=Decision::Deny;
        seq.erase(seq.begin()+8,seq.begin()+hitIndex+1);b.Number();
        assert(F::Assemble(b.r,o)&&o.events.size()==2&&o.events[0].decision==Decision::Deny&&!o.events[0].clip);
        if(list)
        {
            std::get<F::Bounds>(seq[10].action).intersects=false;seq.erase(seq.begin()+11);b.Number();
            assert(F::Assemble(b.r,o)&&o.events[1].boundsMiss&&!o.events[1].clip);
        }
    }
    std::puts("movement filter: direct and list early returns, denial, culling and unseen suffix passed");
}
static void Reuse()
{
    for(auto domain:{Domain::Client,Domain::Server})
    {
        Sample t(true,domain);
        t.r.call.site=domain==Domain::Client?0xff507:0xf5777;
        O::Observed first,second;assert(F::Assemble(t.r,first));
        const auto prior=t.r.steps;
        ++t.r.call.query;++t.r.begin.query;
        t.Reject(); // same pooled filter and opaque list, new query
        for(auto& z:t.r.steps)z.stamp=t.r.begin;
        assert(F::Assemble(t.r,second)&&first.call.query!=second.call.query);
        t.r.steps[9]=prior[9];t.Reject();
        Sample pos(false,domain);
        pos.r.call.site=domain==Domain::Client?0xff655:0xf5835;
        pos.Reject();
        auto stationary=pos.r.call.request.ray;
        stationary.swept=0;stationary.delta[0]=0;
        pos.r.call.request.ray=stationary;
        for(auto& step:pos.r.steps)
        {
            if(auto* s=std::get_if<F::Segment>(&step.action))s->ray=stationary;
            if(auto* s=std::get_if<F::World>(&step.action))s->result.trace.end[0]=stationary.start[0];
            if(auto* s=std::get_if<F::Clip>(&step.action)){s->ray=stationary;s->result.trace.end[0]=stationary.start[0];}
            if(auto* s=std::get_if<F::Return>(&step.action)){s->ray=stationary;s->result.trace.end[0]=stationary.start[0];}
        }
        assert(F::Assemble(pos.r,second));
        const unsigned ground[2][4]={{0xf5191,0xf5268,0xf533a,0xf540f},{0x101011,0x1010e8,0x1011ba,0x10128f}};
        for(auto site:ground[domain==Domain::Client])for(bool list:{false,true})
        {
            Sample q(list,domain);q.r.call.site=site;
            assert(F::Assemble(q.r,second));
        }
    }
    std::puts("movement filter: repeated hull, pooled filter, position and ground sites passed");
}
static void EntityInitialization()
{
    unsigned cases=0;
    for(auto domain:{Domain::Server,Domain::Client})for(bool list:{false,true})
    {
        Sample t(list,domain,Type::EntitiesOnly);
        auto& v=t.r.steps;
        auto& result=std::get<F::Return>(v.back().action).result;
        result.surfaceName="**empty**";
        t.Reject(); // returning a surface does not establish the seed
        auto& segment=std::get<F::Segment>(v[1].action);
        segment.emptySurface=true;
        O::Observed original;
        assert(F::Assemble(t.r,original)&&!original.world&&original.emptySurface);
        assert(!original.returned->trace.surface);
        segment.emptySurface=false;t.Reject();
        segment.emptySurface=true;
        result.trace.surface=6789;t.Reject();result.trace.surface=0;
        result.trace.surfaceProps=1;t.Reject();result.trace.surfaceProps=0;
        result.trace.surfaceFlags=2;t.Reject();result.trace.surfaceFlags=0;
        result.surfaceName.clear();t.Reject();
        Sample wrong(list,domain);
        std::get<F::Segment>(wrong.r.steps[3].action).emptySurface=true;
        wrong.Reject();
        ++cases;
    }
    std::printf("movement filter: %u independent empty-surface cases passed\n",cases);
}
static void Shortened()
{
    for(bool list:{true,false})for(auto domain:{Domain::Server,Domain::Client})
    {
        Sample t(list,domain);
        auto& v=t.r.steps;
        auto world=t.miss;
        world.trace.fraction=.25f;world.trace.entity=49;world.trace.normal[0]=1;world.surfaceName="wall";
        world.trace.end[0]=4;
        auto shorter=t.ray;shorter.delta[0]=-4;
        std::get<F::World>(v[1].action).result=world;
        std::get<F::Segment>(v[3].action).ray=shorter;
        std::get<F::Return>(v.back().action).result=world;
        t.Reject(); // clips still claim the full segment
        for(auto& z:v)if(auto* clip=std::get_if<F::Clip>(&z.action))
        {
            clip->ray=shorter;clip->result.trace.end[0]=4;
        }
        O::Observed o;
        assert(F::Assemble(t.r,o)&&o.events.size()==2&&o.entityRay->delta[0]==-4);
        assert(o.call.request.ray.delta[0]==-16&&o.returned->trace.fraction==.25f);
        std::get<F::Segment>(v[3].action).ray=t.ray;
        t.Reject();
    }
    std::puts("movement filter: shortened clips and full request identity passed");
}
// audit-host.py packs only existing outer envelopes. No actual filter
// decision, preparation or world interval is available in those logs.
static void Archive(const char* file)
{
    FILE* f=nullptr;
    const auto error=fopen_s(&f,file,"rb");assert(!error&&f);
    unsigned count=0,direct[2]{},rejected=0,rounded=0,withEntity=0;
    Q::Word row[52];
    while(const auto bytes=std::fread(row,1,sizeof(row),f))
    {
        assert(bytes==sizeof(row));
        const auto domain=row[1],site=row[2];
        assert(row[0]&&row[6]&&row[7]&&row[8]&&(domain==1||domain==2));
        assert(unsigned(Q::ClassifySite(domain,row[5]))==site&&site<=8);
        const bool list=row[9]!=0;
        assert((list?13u:9u)==row[3]);
        if(site<=1)assert(row[4]==8);
        if(site==1)
        {
            ++direct[domain-1];withEntity+=row[31+19]!=0;
        }
        Q::Ray ray;
        static_assert(sizeof(ray)==20*sizeof(Q::Word));
        std::memcpy(&ray,row+11,sizeof(ray));
        if(site==8)assert(!ray.swept);
        Sample t(list,domain==1?Domain::Server:Domain::Client);
        auto& c=t.r.call;
        c.site=row[5];c.invocation=row[6];c.query=row[7];c.filter=row[8];c.list=row[9];
        c.request.mask=row[10];c.request.ray=ray;
        t.r.begin={c.request.domain,c.invocation,c.query,3,9,c.generation,c.filter,c.list};
        t.r.steps.clear();
        if(list)
        {
            auto& p=*t.r.prepared;
            p.list=c.list;p.invocation=c.invocation;p.members.clear();
            for(unsigned i=0;i<3;++i){c.bounds.mins[i]=-65536;c.bounds.maxs[i]=65536;}
            p.stored=c.bounds;
        }
        // Even with a supplied empty-list fixture and known stamp, an
        // outer return alone must never authorize any replay.
        D::Hit observed;
        static_assert(sizeof(observed.trace)==21*sizeof(Q::Word));
        std::memcpy(&observed.trace,row+31,sizeof(observed.trace));
        t.Add(F::Return{ray,observed});t.Reject();++rejected;
        // Separate synthetic positive control. Only the query inputs are
        // from the archive. Do not compare this result to the real return.
        t.r.steps.clear();
        D::Hit miss;
        auto segment=ray;
        bool changed=false;
        for(unsigned i=0;i<3;++i)
        {
            miss.trace.start[i]=ray.start[i]+ray.offset[i];
            miss.trace.end[i]=miss.trace.start[i]+ray.delta[i];
            const float end=ray.start[i]+ray.delta[i];
            segment.delta[i]=end-ray.start[i];
            changed|=segment.delta[i]!=ray.delta[i];
        }
        rounded+=changed;
        t.Add(Type::Everything);t.Add(F::World{miss});t.Add(Type::Everything);
        t.Add(F::Segment{segment,!list,{}});t.Add(Type::Everything);t.Add(Type::Everything);
        t.Add(F::Return{ray,miss});
        O::Observed o;
        assert(F::Assemble(t.r,o)&&o.events.empty()&&o.entityRay);
        assert(o.route==(list?O::Route::List:O::Route::Direct));++count;
    }
    assert(!std::ferror(f)&&std::feof(f));std::fclose(f);
    assert(count==75259&&count==rejected&&direct[0]==67&&direct[1]==67&&withEntity==131);
    std::printf("archive: %u outer-only rejected, %u synthetic empty controls passed, %u rounded rays, %u/%u direct BBox\n",
        rejected,count,rounded,direct[0],direct[1]);
}
int main(int argc,char** argv)
{
    Baseline();Prefix();Faults();Branches();Reuse();Shortened();EntityInitialization();
    if(argc==2)Archive(argv[1]);
    return 0;
}
