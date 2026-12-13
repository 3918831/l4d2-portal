#define NOMINMAX
#include "../src/Portal/PortalMovementList.h"
#include "../src/Portal/PortalMovementRay.h"
#include "../src/Portal/PortalMovementLeaves.h"
#include "../src/Portal/PortalMovementCommand.h"
#include "../src/Portal/PortalQueryConsumers.h"
#include <algorithm>
#include "../src/Portal/PortalOrderedScene.h"
#include "fixtures/PortalCollisionBoxFixture.h"
#include "fixtures/PortalDirectPartitionFixture.h"
#include <cassert>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <array>
#include <deque>
#include <map>
#include <string>

namespace L=PortalMovementList;
namespace F=L::F;
namespace O=F::O;
namespace D=F::D;
namespace Q=F::Q;
using W=Q::Word;
using T=F::Type;
using Trace=Q::Trace;
using Ray=Q::Ray;
using Domain=F::S::P::Domain;
using ListFn=void(__thiscall*)(void*,const Ray&,void*,W,void*,Trace*);
using DirectFn=void(__thiscall*)(void*,const Ray&,W,void*,Trace*);
using ClipFn=void(__thiscall*)(void*,const Ray&,W,void*,Trace*);
template<class U> static W Address(U* p){return reinterpret_cast<W>(p);}

// Every receiver belongs to this isolated fixture. The optional setup
// checks temporarily supply owned collision tables in this helper process.
// No game, client/server modules, interface edits or code patches.
struct TestMemory : L::Memory
{
    bool IsReadableRange(std::uintptr_t a,std::size_t n)const override
    {
        MEMORY_BASIC_INFORMATION m{};
        if(!a||!n||!VirtualQuery(reinterpret_cast<void*>(a),&m,sizeof(m))||
            m.State!=MEM_COMMIT||(m.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;
        return n<=m.RegionSize&&a-Address(m.BaseAddress)<=m.RegionSize-n;
    }
    bool Read(std::uintptr_t a,void* to,std::size_t n)const override
    {
        if(!IsReadableRange(a,n))return false;
        std::memcpy(to,reinterpret_cast<void*>(a),n);
        return true;
    }
};
static W base=0;
static unsigned owned=0,freed=0;
static D::Hit Value(const Trace& trace)
{
    D::Hit h;h.trace=trace;
    if(trace.surface)
    {
        assert(trace.surface==base+0x3830f8);
        h.trace.surface=0;h.surfaceName="**empty**";
    }
    return h;
}
struct Scene;
struct Collider final:BoxTest::Collider
{
    Scene* owner=nullptr;
    float paddingY=0;
    void WorldBounds(Q::Vec*,Q::Vec*)override;
};
struct Member
{
    virtual void Unused0(){std::abort();}
    virtual void Unused1(){std::abort();}
    virtual const W& Ref(){return packed;}
    W packed=0;
    Collider box;
    O::Key key;
    bool allow=true,offPath=false;
};
struct Filter
{
    Scene* s=nullptr;
    virtual bool Allow(Member*,W);
    virtual T Type();
};
struct Engine
{
    void** table=nullptr;
    W debug[2]{},counter=0,other[8]{};
    Scene* s=nullptr;
    static void __fastcall Resolve(Engine*,void*,Member*,Collider**,const char**);
    static void __fastcall Fallback(Engine*,void*,const Ray&,W,Filter*,Trace*);
    static void* __fastcall World(Engine* e,void*){return e;}
    static void __fastcall Attribute(Engine*,void*,void*,Trace*);
    static void __fastcall Clip(Engine*,void*,const Ray&,W,Collider*,Trace*);
};
static_assert(offsetof(Engine,counter)==0xc);
struct Scene
{
    Domain domain;
    DirectTest::Partition* tree=nullptr;
    bool tracing=false;
    const W* functions;
    TestMemory memory;
    Engine engine;
    void* slots[28]{};
    W* view=nullptr;
    std::deque<Member> members;
    L::Preparation preparation;
    std::vector<Member*>* visits=nullptr;
    const PortalMovementLeaves::Map* map=nullptr;
    Filter filter;
    F::Recording r;
    Trace out;
    W types=0,accept=0,deny=0,boxes=0,clips=0,skip=0,worlds=0,insertions=0,nested=0;
    bool live=true,manualShort=false,stopAtWorld=false;
    std::string history;
    std::size_t segment=0;
    explicit Scene(Domain d):domain(d),functions(reinterpret_cast<const W*>(base+(d==Domain::Server?0x3873fc:0x387474)))
    {
        assert(functions[4]==base+0x179ff0&&functions[8]==base+0x17a240&&functions[5]==base+0x179760);
        assert(functions[19]==base+0x17ad60&&functions[20]==base+0x177fb0);
        slots[4]=reinterpret_cast<void*>(&Engine::Clip);slots[24]=reinterpret_cast<void*>(&Engine::Resolve);
        slots[5]=reinterpret_cast<void*>(&Engine::Fallback);
        slots[25]=reinterpret_cast<void*>(&Engine::World);slots[26]=reinterpret_cast<void*>(&Engine::Attribute);
        engine.table=slots;engine.s=this;filter.s=this;
        using Alloc=W*(__thiscall*)(void*);
        view=reinterpret_cast<Alloc>(functions[19])(&engine);
        assert(view&&view[0]==base+0x387658&&view[-1]==base+0x38766c);
        ++owned;
    }
    Scene(const Scene&)=delete;
    ~Scene()
    {
        using Free=void(__thiscall*)(void*,void*);
        reinterpret_cast<Free>(functions[20])(&engine,view);++freed;
    }
    void Reset()
    {
        using ResetFn=void(__thiscall*)(void*);
        auto vt=reinterpret_cast<const W*>(*view);
        assert(vt[1]==base+0x17aca0);
        reinterpret_cast<ResetFn>(vt[1])(view);
    }
    bool CanTrace(const Ray& ray)
    {
        using Check=bool(__thiscall*)(void*,const Ray&);
        auto vt=reinterpret_cast<const W*>(*view);
        assert(vt[3]==base+0x177cd0);
        return reinterpret_cast<Check>(vt[3])(view,ray);
    }
    void Prepare(std::uint64_t invocation=1,float limit=31999.f)
    {
        Reset();
        const auto generation=preparation.generation+1;
        preparation={domain,3,invocation,generation,0x7001,Address(view),base,Address(&engine),
            {{-limit,-limit,-limit},{limit,limit,limit}},true,{}};
        // Only the setup inputs normally supplied by the map are controlled.
        // Real Reset, EnumElement, CanTraceRay and destructor operate on the
        // real allocation. There is no BSP in this process.
        const auto expanded=limit+1;
        const O::Bounds stored{{-expanded,-expanded,-expanded},{expanded,expanded,expanded}};
        auto* data=view-1;
        std::memcpy(data+0x528/4,&stored,sizeof(stored));
        data[0x540/4]=Address(&engine);
        reinterpret_cast<unsigned char*>(data)[0x544]=1;
        members.clear();
    }
    Member& CreateMember(bool prop,float x,bool allow=true,bool offPath=false)
    {
        unsigned index=unsigned(members.size()+1);
        auto& m=members.emplace_back();
        m.packed=(prop?0x40000000u:0x6000u)+index;
        m.allow=allow;m.offPath=offPath;m.box.owner=this;m.box.handle=&m;
        m.box.origin={x,offPath?6000.f:0.f,0};m.box.angles={};
        m.box.low={-2,-2,-2};m.box.high={2,2,2};
        if(prop)m.key=O::Prop{index,Address(&m),800+index};
        else
        {
            O::Actor a;
            a.partition={{3,m.packed,domain},Address(&m),500+index};a.trace=a.partition;
            m.key=a;
        }
        return m;
    }
    void Add(bool prop,float x,bool allow=true,bool offPath=false)
    {
        Insert(CreateMember(prop,x,allow,offPath));
    }
    void Insert(Member& m)
    {
        using Visit=int(__thiscall*)(void*,Member*);
        auto* object=view-1;
        const auto visit=*reinterpret_cast<const W*>(*object);
        assert(visit==base+0x17b0f0);
        const auto before=insertions;
        auto ok=reinterpret_cast<Visit>(visit)(object,&m);
        assert(!ok&&insertions==before+1);
        preparation.inserted.push_back({m.key,Address(&m.box)});
    }
    bool Copy(F::Prepared& p)
    {
        if(!map)return L::Copy(memory,preparation,[&](const auto&){return live;},p);
        PortalMovementLeaves::Receipt value;
        if(!map->Copy(memory,preparation,[&](const auto&){return live&&!visits;},value))return false;
        p=std::move(value.list);return true;
    }
    template<class U>void Step(U v)
    {
        r.steps.push_back({r.begin,unsigned(r.steps.size()),std::move(v)});
    }
    void Start(const Ray& ray,T type,bool list,W mask=0x200400b,W query=1)
    {
        r={};out={};history.clear();segment=0;
        types=accept=deny=boxes=clips=skip=worlds=0;
        auto& c=r.call;
        c.query=query;c.invocation=preparation.invocation;c.player=preparation.player;
        c.command=4;c.entry=1;c.filter=Address(&filter);
        c.site=domain==Domain::Server?(list?0xf5777:0xf56e3):(list?0xff507:0xff473);
        c.request.world={domain,3,Address(&engine)};c.request.version={3,4};
        c.request.domain=domain;c.request.type=type;c.request.ray=ray;c.request.mask=mask;
        if(list)
        {
            assert(CanTrace(ray));
            F::Prepared p;assert(Copy(p));c.bounds=p.stored;c.list=p.list;c.generation=p.generation;
            r.prepared=std::move(p);
        }
        r.begin={domain,c.invocation,c.query,1,1,c.generation,c.filter,c.list};
    }
    void Execute(bool viaList=false)
    {
        auto& c=r.call;auto& req=c.request;
        if(c.list)reinterpret_cast<ListFn>(functions[8])(&engine,req.ray,view,req.mask,&filter,&out);
        else
        {
            unsigned before=0;
            if(tree)
            {
                assert(tree->Ready()&&tree->initialized&&tree->phase==DirectTest::Partition::Idle);
                assert(functions[27]==base+(domain==Domain::Server?0x177580:0x177570));
                slots[27]=reinterpret_cast<void*>(functions[27]);
                before=tree->done;
                tracing=true;
            }
            else assert(req.type==T::WorldOnly||(stopAtWorld&&req.type!=T::EntitiesOnly));
            if(viaList)
            {
                assert(tree&&!CanTrace(req.ray));
                reinterpret_cast<ListFn>(functions[8])(&engine,req.ray,view,req.mask,&filter,&out);
            }
            else reinterpret_cast<DirectFn>(functions[5])(&engine,req.ray,req.mask,&filter,&out);
            if(tree)
            {
                tracing=false;
                assert(tree->Ready()&&tree->done==before+1&&tree->phase==DirectTest::Partition::Idle);
                assert(tree->lastMask==(domain==Domain::Server?1:4));
            }
        }
        history+='R';Step(F::Return{req.ray,Value(out)});
    }
    bool Read(O::Observed& o)
    {
        if(r.prepared)
        {
            F::Prepared now;
            if(!Copy(now)||now.generation!=r.prepared->generation||now.invocation!=r.prepared->invocation||
                now.members.size()!=r.prepared->members.size())return false;
            for(unsigned i=0;i<now.members.size();++i)
                if(!O::Detail::SameMember(now.members[i],r.prepared->members[i]))return false;
        }
        if(tree&&segment)
        {
            // Resolve sees the actual prefix, including denied and type-skipped
            // members. Refuse a possibly truncated array or unfinished suffix.
            const auto& raw=std::get<F::Segment>(r.steps[segment].action).members;
            if(raw.size()>=1024||(out.allsolid&&raw.size()!=members.size()))return false;
        }
        // No clip means there was no independent entity-ray witness.
        if(segment&&!clips)return false;
        return F::Assemble(r,o);
    }
};
void __fastcall Engine::Fallback(Engine* e,void*,const Ray& ray,W mask,Filter* filter,Trace* t)
{
    auto& s=*e->s;
    assert((s.stopAtWorld||s.tracing)&&filter==&s.filter&&mask==s.r.call.request.mask);
    ++s.nested;
    reinterpret_cast<DirectFn>(s.functions[5])(e,ray,mask,filter,t);
}
void __fastcall Engine::Resolve(Engine* e,void*,Member* m,Collider** c,const char** name)
{
    assert(m->box.owner==e->s);*c=&m->box;*name="fixture";
    auto& s=*e->s;
    if(!s.tracing)
    {
        if(s.visits)
        {
            assert(s.visits->size()<s.visits->capacity()&&!s.live&&!s.preparation.complete);
            s.visits->push_back(m);
        }
        ++s.insertions;return;
    }
    assert(s.segment&&s.tree&&s.tree->phase==DirectTest::Partition::Idle);
    std::get<F::Segment>(s.r.steps[s.segment].action).members.push_back(m->key);
}
void __fastcall Engine::Attribute(Engine* e,void*,void* c,Trace* t)
{
    auto& s=*e->s;
    if(c==e)
    {
        if(s.map)
        {
            // In the map fixture only the world identity is supplied here.
            // The native trace has already filled in the contact fields.
            assert(!s.manualShort&&!s.stopAtWorld);
            if(t->fraction<1||t->startsolid||t->allsolid)t->entity=Address(e);
        }
        if(s.manualShort||s.stopAtWorld)
        {
            t->entity=Address(c);t->normal[0]=1;t->contents=1;
            t->fraction=s.stopAtWorld?0.f:.25f;t->startsolid=s.stopAtWorld;
            for(unsigned i=0;i<3;++i)t->end[i]=t->start[i]+t->fraction*s.r.call.request.ray.delta[i];
        }
        ++s.worlds;s.history+='W';s.Step(F::World{Value(*t)});return;
    }
    auto& m=*static_cast<Member*>(static_cast<Collider*>(c)->handle);
    if(auto* prop=std::get_if<O::Prop>(&m.key)){t->entity=Address(e);t->hitbox=prop->index+1;}
    else t->entity=Address(&m);
}
T Filter::Type()
{
    const auto type=s->r.call.request.type;
    ++s->types;
    if(s->types==(type==T::EntitiesOnly?2u:3u))
    {
        s->segment=s->r.steps.size();
        F::Segment segment;
        if(s->tracing)
        {
            assert(s->tree&&s->tree->phase==DirectTest::Partition::Idle);
            segment.collected=true;
        }
        if(type==T::EntitiesOnly)
        {
            assert(s->out.surface==base+0x3830f8);
            segment.emptySurface=true;
        }
        s->Step(segment);
    }
    s->history+='T';s->Step(type);return type;
}
bool Filter::Allow(Member* m,W mask)
{
    assert(m->box.owner==s&&mask==s->r.call.request.mask);
    s->Step(F::Enter{m->key,mask});
    s->history+=m->allow?'Y':'N';
    if(m->allow)++s->accept;else ++s->deny;
    s->Step(F::Leave{m->key,m->allow?O::Decision::Allow:O::Decision::Deny});
    return m->allow;
}
void Collider::WorldBounds(Q::Vec* lo,Q::Vec* hi)
{
    auto& m=*static_cast<Member*>(handle);
    assert(&m.box==this);
    *lo={origin.x+low.x,origin.y+low.y,origin.z+low.z};
    *hi={origin.x+high.x,origin.y+high.y,origin.z+high.z};
    lo->y-=paddingY;hi->y+=paddingY;
    ++owner->boxes;
    // Every requested box is either on this sweep or far outside it.
    // The next native clip (or its absence) must match this prediction.
    if(m.offPath)++owner->skip;
    owner->history+=m.offPath?'B':'b';
    owner->Step(F::Bounds{m.key,!m.offPath});
}
void __fastcall Engine::Clip(Engine* e,void*,const Ray& ray,W mask,Collider* c,Trace* out)
{
    auto& s=*e->s;auto& m=*static_cast<Member*>(c->handle);
    assert(!m.offPath&&s.segment&&mask==s.r.call.request.mask);
    // Capture the actual segment used by the engine, never the full input
    // substituted for it. Assembly checks every subsequent clip against it.
    if(!s.clips)std::get<F::Segment>(s.r.steps[s.segment].action).ray=ray;
    reinterpret_cast<ClipFn>(s.functions[4])(e,ray,mask,c,out);
    s.history+='C';++s.clips;s.Step(F::Clip{m.key,ray,mask,Value(*out)});
}

static Ray Hull()
{
    Ray ray;ray.start[0]=-64;ray.delta[0]=128;ray.swept=1;
    ray.extents[0]=ray.extents[1]=16;ray.extents[2]=36;ray.offset[2]=-36;
    return ray;
}
static void Check(Scene& s,FILE* log)
{
    O::Observed o;
    if(!s.Read(o))
    {
        std::printf("rejected type=%u seq=%s clips=%u result=%08x %.6f\n",
            unsigned(s.r.call.request.type),s.history.c_str(),s.clips,s.out.entity,s.out.fraction);
        std::abort();
    }
    assert(s.tree?!s.boxes:s.boxes==s.clips+s.skip);
    assert(o.returned&&!o.returned->trace.surface);
    O::Local absent;absent.call=o.call;
    const auto check=O::Replay(o,absent);
    assert(check.status==O::Status::OriginalOnly&&check.original.surfaceName=="**empty**");
    Trace restored=check.original.trace;
    assert(!restored.surface);
    restored.surface=base+0x3830f8;
    assert(std::memcmp(&restored,&s.out,sizeof(Trace))==0);
    const auto* prop=(s.out.hitbox&&s.out.entity==Address(&s.engine))?"prop":
        s.out.entity==Address(&s.engine)?"world":s.out.entity?"actor":"miss";
    std::fprintf(log,"%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%s,%s,%.9g,%u,%u\n",
        unsigned(s.domain),s.r.call.site,unsigned(s.r.call.query),unsigned(s.r.call.request.type),
        s.types,s.worlds,s.accept,s.deny,s.boxes,s.skip,s.clips,s.history.c_str(),prop,
        s.out.fraction,s.out.startsolid,s.out.allsolid);
    std::fflush(log);
}
static void Cases(Scene& s,FILE* log)
{
    auto ray=Hull();
    s.Prepare();
    s.Add(false,16);s.Add(true,4);s.Add(false,2,false);
    s.Add(true,-30,false);s.Add(false,10,true,true);
    unsigned query=0;
    for(auto type:{T::Everything,T::FilterProps,T::EntitiesOnly,T::WorldOnly})
    {
        s.Start(ray,type,true,0x200400b,++query);s.Execute();
        Check(s,log);
        switch(type)
        {
        case T::Everything:assert(s.history=="TWTTTbCbCYbCNYBR"&&s.out.hitbox==5);break;
        case T::FilterProps:assert(s.history=="TWTTTYbCNYbCNYBR"&&s.out.hitbox==3);break;
        case T::EntitiesOnly:assert(s.history=="TTTYbCNYBR"&&s.out.entity==Address(&s.members.front()));break;
        case T::WorldOnly:assert(s.history=="TWTR"&&!s.out.entity);break;
        }
    }
    for(bool direct:{false,true})
    {
        s.Start(ray,T::WorldOnly,!direct,0x200400b,++query);s.Execute();Check(s,log);
        assert(s.history=="TWTR");
        s.stopAtWorld=true;
        s.Start(ray,T::Everything,!direct,0x200400b,++query);s.Execute();Check(s,log);
        assert(s.history=="TWR"&&s.out.startsolid);
        s.stopAtWorld=false;
    }

    // A controlled nearer world end affects actual culling, not filtering.
    s.Prepare();
    s.Add(false,30);s.Add(true,-38);s.Add(false,-48,false);
    s.members[0].offPath=true; // outside only after the 1/4 world fraction
    s.manualShort=true;
    s.Start(ray,T::FilterProps,true,0x200400b,++query);s.Execute();Check(s,log);
    assert(s.accept==2&&s.deny==1&&s.clips==1&&s.skip==1);
    assert(std::get<F::Segment>(s.r.steps[s.segment].action).ray.delta[0]==32);
    s.manualShort=false;
    s.members[0].offPath=false;
    s.Start(ray,T::FilterProps,true,0x200400b,++query);s.Execute();Check(s,log);
    assert(s.accept==2&&s.deny==1&&s.clips==2&&!s.skip);

    // The native arrays grow past their inline capacity, then survive reset.
    s.Prepare();
    for(int i=0;i<65;++i){s.Add(true,4,false);s.Add(false,0,i==64);}
    assert(s.view[0xfc/4-1]>64&&s.view[0x314/4-1]>64);
    s.Start(ray,T::FilterProps,true,0x200400b,++query);s.Execute();Check(s,log);
    assert(s.deny==129&&s.accept==1&&s.clips==1);
    auto prior=s.r;
    F::Prepared empty;
    s.Reset();assert(!s.Copy(empty));
    s.Prepare();assert(s.Copy(empty)&&empty.members.empty());
    s.Add(false,0);s.Add(true,12);
    s.Start(ray,T::Everything,true,0x200400b,++query);s.Execute();Check(s,log);
    O::Observed unchanged;
    s.live=false;assert(!s.Read(unchanged));s.live=true;
    auto good=s.r;
    s.r=prior;assert(!s.Read(unchanged));
    s.r=good;s.r.steps[0].stamp.revision++;assert(!s.Read(unchanged));
    s.r=good;s.r.steps[0].action=F::Interrupted{};assert(!s.Read(unchanged));
    s.r=good;s.r.steps[0].stamp.lifetime++;assert(!s.Read(unchanged));
    s.r=good;assert(s.Read(unchanged));
    s.Start(ray,T::Everything,true,0x200400b,++query);s.Execute();
    s.r.steps[0]=good.steps[0];assert(!s.Read(unchanged));

    // When every actor is denied there is no recorded clip segment.
    // Preserve that gap even if the returned trace looks like a miss.
    s.Prepare();s.Add(false,0,false);
    s.Start(ray,T::EntitiesOnly,true,0x200400b,++query);s.Execute();
    assert(s.history=="TTTNR"&&!s.Read(unchanged));

    // A conservative surrounding box reaches the sweep, but its solid
    // does not. Observe the initialization separately from the final miss.
    s.Prepare();s.Add(false,0);
    auto& box=s.members.front().box;box.origin.y=40;box.paddingY=32;
    s.Start(ray,T::EntitiesOnly,true,0x200400b,++query);s.Execute();Check(s,log);
    assert(s.history=="TTTYbCR"&&s.out.fraction==1&&!s.out.entity);
    auto& initial=std::get<F::Segment>(s.r.steps[s.segment].action);
    assert(initial.emptySurface);
    initial.emptySurface=false;assert(!s.Read(unchanged));
    initial.emptySurface=true;assert(s.Read(unchanged));
    assert(!unchanged.returned->trace.surface&&unchanged.returned->surfaceName=="**empty**");
    std::printf("domain %u: native list callbacks, clipped interval, 130 members, reset and missing evidence passed\n",unsigned(s.domain));
}

struct Row
{
    W file,domain,site,kind,parent,rva,root,seq,filter,list,mask;
    W words[20],actual[21];
    Ray Get()const{Ray r;std::memcpy(&r,words,sizeof(r));return r;}
};
static_assert(sizeof(Row)==208);
struct Group
{
    std::vector<Row> rows;
    bool direct=false;
};
static void Archive(const wchar_t* path,FILE* log)
{
    // Each original root retains its actual order, rays, masks, sites and
    // domain. Only the envelope is archived. All contents, list lifetimes,
    // decisions and outcomes here belong to an independent controlled run.
    FILE* in=nullptr;
    auto rc=_wfopen_s(&in,path,L"rb");assert(!rc&&in);
    std::map<std::array<W,3>,Group> groups;
    Row t;unsigned rows=0;
    while(auto n=std::fread(&t,1,sizeof(t),in))
    {
        assert(n==sizeof(t));++rows;
        if(t.site==8)continue; // Position always takes a separate direct path
        auto& g=groups[{t.file,t.domain,t.root}];
        g.rows.push_back(t);
        if(t.site==1){assert(!g.direct);g.direct=true;}
    }
    assert(!std::ferror(in)&&std::feof(in)&&rows==75259);std::fclose(in);
    unsigned roots=0,lists=0,direct=0,early=0,bySite[9]{},domains[3]{};
    Scene server(Domain::Server),client(Domain::Client);
    for(auto& pair:groups)
    {
        const auto& group=pair.second;
        if(!group.direct)continue;
        const auto& first=group.rows.front();
        Scene& s=first.domain==1?server:client;
        assert(first.list&&first.site==0);
        s.Prepare(++roots);++domains[first.domain];
        O::Bounds stored{{1e6f,1e6f,1e6f},{-1e6f,-1e6f,-1e6f}};
        for(const auto& item:group.rows)if(item.list)
        {
            assert(item.filter==first.filter&&item.list==first.list);
            const auto ray=item.Get();
            for(unsigned i=0;i<3;++i)
            {
                const float a=ray.start[i],b=a+ray.delta[i],extent=ray.isRay?0.f:ray.extents[i];
                const float lo=(a<b?a:b)-extent,hi=(a>b?a:b)+extent;
                if(lo<stored.mins[i])stored.mins[i]=lo;
                if(hi>stored.maxs[i])stored.maxs[i]=hi;
            }
        }
        // Add one unit of slack around the tight enclosure. Setup expands
        // its input by one. The separate direct query has not been used to
        // fit these bounds.
        s.preparation.requested=stored;
        for(unsigned i=0;i<3;++i){stored.mins[i]-=1;stored.maxs[i]+=1;}
        std::memcpy(s.view-1+0x528/4,&stored,sizeof(stored));
        s.Add(false,0,false);s.Add(true,0,true,true);s.Add(false,0);s.Add(false,0);
        auto& solid=s.members[2].box;
        solid.low={stored.mins[0],stored.mins[1],stored.mins[2]};
        solid.high={stored.maxs[0],stored.maxs[1],stored.maxs[2]};
        W last=0;unsigned previous=9;
        for(const auto& item:group.rows)
        {
            assert(item.seq>last&&item.filter==first.filter&&item.site<8);
            assert(unsigned(Q::ClassifySite(item.domain,item.rva))==item.site);
            last=item.seq;
            const auto ray=item.Get();
            const bool list=s.CanTrace(ray);
            assert(list==bool(item.list));
            if(!list){assert(item.site==1&&previous==0);++direct;}
            else ++lists;
            if(item.site==2)assert(previous==1);
            ++bySite[item.site];previous=item.site;
            s.stopAtWorld=!list; // avoid any unsupported partition call
            s.Start(ray,T::Everything,list,item.mask,item.seq);s.r.call.site=item.rva;
            s.Execute();Check(s,log);
            if(list)
            {
                assert(s.history=="TWTTTBNYbCR"&&s.out.entity==Address(&s.members[2]));
                // The final actor must have no approval and no clip.
                assert(s.out.allsolid&&s.clips==1&&s.accept==1);
                if(s.out.allsolid)++early;
            }
            else
            {
                assert(s.history=="TWR"&&s.out.startsolid);
                // Separate control. Deliberately bypass the movement precheck
                // and enter the list with this out-of-bounds ray. It must
                // forward exactly once and cannot be accepted as a list hit.
                auto expected=s.out;
                auto before=s.nested;
                s.Start(ray,T::Everything,false,item.mask,item.seq);
                auto& c=s.r.call;
                c.site=first.rva;c.list=Address(s.view);c.generation=s.preparation.generation;
                F::Prepared prep;assert(s.Copy(prep));c.bounds=prep.stored;s.r.prepared=prep;
                s.r.begin.list=c.list;s.r.begin.generation=c.generation;
                s.Execute();
                O::Observed reject;
                assert(s.nested==before+1&&s.history=="TWR"&&!s.Read(reject));
                assert(!std::memcmp(&expected,&s.out,sizeof(expected)));
            }
        }
    }
    assert(roots==134&&domains[1]==67&&domains[2]==67&&lists==1050&&direct==134);
    assert(server.nested==67&&client.nested==67&&early==1050);
    std::puts("forced list fallback: 134 forwarded once, 134 incorrectly labelled returns rejected");
    assert(bySite[0]==412&&bySite[1]==134&&bySite[2]==134);
    for(unsigned i=4;i<8;++i)assert(bySite[i]==126);
    std::printf("archived player inputs: %u roots, %u native list, %u native direct world stops, %u allsolid box controls\n",
        roots,lists,direct,early);
}
namespace R=PortalMovementRay;
struct Sweep
{
    Scene& s;
    DirectTest::Partition& p;
    O::Observed original;
    std::atomic_bool revoked{false};
    unsigned lookups=0,guards=0,faults=0;
    std::uint64_t parent=0;
    R::Access access;
    explicit Sweep(Scene& scene):s(scene),p(*s.tree)
    {
        assert(s.Read(original)&&original.route==O::Route::Direct);
        access.services={base,Address(&p.cache),Address(p.methods),Address(p.methods[26]),Address(p.methods[27])};
        access.revoked=&revoked;
        access.current=[this](const O::Call& call,std::uint64_t outer){
            assert(p.phase==DirectTest::Partition::Idle);
            ++guards;
            return parent==outer&&p.Ready()&&s.live&&call.invocation==s.r.call.invocation&&
                   call.query==s.r.call.query&&call.site==s.r.call.site&&call.request.domain==s.domain;
        };
        access.identify=[this](W token,O::Key& key){
            assert(p.phase==DirectTest::Partition::Idle);
            ++lookups;
            for(auto& m:s.members)if(Address(&m)==token){key=m.key;return true;}
            return false;
        };
        access.nativeFailure=[this]{++faults;};
    }
    Sweep(const Sweep&)=delete;
    bool Collect(O::FullPath& path){return R::Collect(s.memory,original,access,path);}
    O::FullPath Verify()
    {
        const auto before=p.done,types=s.types,yes=s.accept,no=s.deny,clips=s.clips;
        O::FullPath path;
        assert(Collect(path)&&path.complete&&path.source==O::Collection::AlongRay);
        assert(path.parent==parent&&path.call.query==s.r.call.query&&path.call.site==s.r.call.site);
        assert(p.done==before+1&&p.lastMask==(s.domain==Domain::Server?1:4));
        assert(lookups==2*path.collected.size()&&guards&&!faults);
        assert(s.accept==yes&&s.deny==no&&s.clips==clips&&s.types==types);
        return path;
    }
    O::Result Compare()
    {
        O::Local local;local.call=original.call;local.complete=true;
        local.path=Verify();
        const auto& full=local.path->collected;
        assert(full.size()==original.collected.size());
        const auto& req=original.call.request;
        D::Hit miss;
        miss.surfaceName="**empty**";miss.trace.fraction=1;
        for(unsigned i=0;i<3;++i)
        {
            miss.trace.start[i]=req.ray.start[i]+req.ray.offset[i];
            miss.trace.end[i]=miss.trace.start[i]+req.ray.delta[i];
        }
        local.base=miss;
        unsigned visited=0;
        for(unsigned i=0;i<full.size();++i)
        {
            assert(O::Detail::SameMember(full[i],original.collected[i]));
            if(req.type==T::EntitiesOnly&&std::holds_alternative<O::Prop>(full[i]))continue;
            const auto& e=original.events.at(visited++);
            assert(O::Detail::SameMember(e.key,full[i]));
            O::Member m{full[i]};
            if(e.clip)
            {
                auto found=std::find_if(s.members.begin(),s.members.end(),[&](const auto& item){
                    return O::Detail::SameMember(item.key,m.key);
                });
                assert(found!=s.members.end());
                Trace trace{};
                reinterpret_cast<ClipFn>(s.functions[4])(&s.engine,req.ray,req.mask,&found->box,&trace);
                m.full=Value(trace);m.clipRay=req.ray;
            }
            local.members.push_back(m);
        }
        assert(visited==original.events.size());
        const auto outcome=O::Replay(original,local);
        assert(outcome.status==O::Status::Compared&&outcome.visits==visited);
        const auto& measured=outcome.local.trace;
        const auto& host=original.returned->trace;
        if(full.size()==1)
        {
            // Independent full-ray slot 4, followed by the player hull
            // start/left convention. No epsilon on any of the 21 words.
            auto expected=local.members.front().full.value().trace;
            expected.left=0;
            for(unsigned i=0;i<3;++i)expected.start[i]=req.ray.start[i]+req.ray.offset[i];
            assert(!std::memcmp(&measured,&expected,sizeof(expected)));
        }
        if(std::memcmp(&measured,&host,sizeof(Trace)))
        {
            assert(full.size()==1&&std::memcmp(req.ray.delta,original.entityRay->delta,12));
            W a[21],b[21];std::memcpy(a,&measured,sizeof(a));std::memcpy(b,&host,sizeof(b));
            for(unsigned i=0;i<21;++i)if(a[i]!=b[i])std::printf("query=%llu invocation=%llu word=%u full=%08x original=%08x\n",
                original.call.query,original.call.invocation,i,a[i],b[i]);
        }
        assert(outcome.local.surfaceName==original.returned->surfaceName);
        return outcome;
    }
};

static void DirectCases(DirectTest::Partition& p,Domain d,FILE* log)
{
    Scene s(d);
    s.tree=&p;
    s.Prepare();
    const int mask=d==Domain::Server?1:4;
    const auto ray=Hull();
    s.Add(false,16);s.Add(true,4);s.Add(false,8,false);s.Add(true,-30,false);
    std::vector<DirectTest::Handle> handles;
    for(auto& m:s.members)
    {
        const float x=m.box.origin.x;
        handles.push_back(p.Add(&m,mask,{x-2,-2,-2},{x+2,2,2}));
    }
    unsigned index=100;
    for(auto type:{T::Everything,T::EntitiesOnly,T::FilterProps})
    {
        s.Start(ray,type,false,0x200400b,++index);
        s.Execute();
        std::printf("direct domain=%u type=%u callbacks=%s fraction=%.9g\n",
            unsigned(d),unsigned(type),s.history.c_str(),s.out.fraction);
        assert(!s.boxes&&s.clips&&s.out.entity);
        Sweep(s).Compare();
        Check(s,log);
        if(type==T::Everything)assert(s.clips==3&&s.deny==1&&s.out.hitbox==5);
        if(type==T::EntitiesOnly)assert(s.clips==1&&s.deny==1&&s.out.entity==Address(&s.members[0]));
        if(type==T::FilterProps)assert(s.clips==2&&s.deny==2&&s.out.hitbox==3);
    }
    for(auto h:handles)p.Remove(h);
}

// Feed a real direct comparison to the existing value consumer exactly
// once. Negative controls below only replay the recorded sample. They
// never enter the native filter a second time.
static void Position(Scene& s,const Row& row,Member& member)
{
    namespace C=PortalQueryConsumers;
    const auto& call=s.r.call;
    const auto& request=call.request;
    const auto& ray=request.ray;
    assert(!ray.swept&&!ray.isRay&&row.site==8);
    const Q::Vec position{ray.start[0]+ray.offset[0],ray.start[1]+ray.offset[1],ray.start[2]+ray.offset[2]};
    const Q::Vec lo{-ray.offset[0]-ray.extents[0],-ray.offset[1]-ray.extents[1],-ray.offset[2]-ray.extents[2]};
    const Q::Vec hi{-ray.offset[0]+ray.extents[0],-ray.offset[1]+ray.extents[1],-ray.offset[2]+ray.extents[2]};
    const C::Sweep hull{position,position,lo,hi};
    C::DynamicContext context;
    context.world=request.world;context.pair=request.version.pair;context.worldHandle=0;
    C::DynamicSample sample;
    const auto before=s.tree->done;
    for(unsigned mode=0;mode<4;++mode)
    {
        unsigned reads=0,queries=0,resolves=0;
        bool live=true;
        context.current=[&](){return live&&s.live&&s.tree->Ready()&&!s.tracing;};
        auto readMask=[&](W& mask){
            assert(!s.tracing&&reads==queries&&reads<2);
            ++reads;
            // The archive has two equal observations for parent kind 14.
            // Other rows use an explicit second-mask control.
            mask=(reads==2&&mode==1)?0:row.mask;
            if(reads==2&&mode==3)live=false;
            return true;
        };
        context.query=[&](const Ray&,W mask){
            assert(reads==1&&!queries&&mask==request.mask);
            ++queries;
            if(!mode)
            {
                s.Execute();
                const auto result=Sweep(s).Compare();
                assert(result.status==O::Status::Compared&&result.selectedEntry==call.entry);
                assert(result.entity.handle==member.packed&&result.local.trace.entity==Address(&member));
                assert(result.local.trace.contents&row.mask);
                sample.request=request;
                auto& q=sample.query;
                q.status=D::Status::CompleteValue;
                q.trace=result.local.trace;q.surfaceName=result.local.surfaceName;
                q.entity=result.entity;q.side=0;q.source=D::Source::Dynamic;
            }
            return sample;
        };
        context.resolve=[&](W entity,W& handle){
            assert(reads==2&&queries==1&&!resolves&&!s.tracing&&live&&entity==Address(&member));
            ++resolves;
            handle=member.Ref()^(mode==2?0x1000:0);
            return true;
        };
        const auto value=C::DynamicPosition(hull,context,readMask);
        assert(value.calls==1&&reads==2&&queries==1);
        assert(resolves==(mode==0||mode==2?1u:0u));
        if(mode<2)
        {
            assert(value.status==C::Status::CompleteValue&&value.handle==(mode?UINT32_MAX:member.packed));
            assert(!std::memcmp(&value.trace,&sample.query.trace,sizeof(Trace)));
        }
        else
        {
            assert(value.status==C::Status::Unavailable&&value.handle==UINT32_MAX);
            assert(!std::strcmp(value.reason,mode==2?"handle-changed":"invalidated-during-mask"));
        }
        assert(s.tree->done==before+2&&s.accept==1&&s.clips==1);
    }
}

static void DirectArchive(DirectTest::Partition& p,const wchar_t* file,FILE* log)
{
    FILE* in=nullptr;
    auto rc=_wfopen_s(&in,file,L"rb");assert(!rc&&in);
    Scene server(Domain::Server),client(Domain::Client);
    server.tree=client.tree=&p;
    unsigned rows=0,boxes=0,positions=0,observed=0;
    Row row;
    while(auto bytes=std::fread(&row,1,sizeof(row),in))
    {
        assert(bytes==sizeof(row));++rows;
        if(row.site!=1&&row.site!=8)continue;
        auto& s=row.domain==1?server:client;
        const int mask=row.domain==1?1:4;
        const Ray ray=row.Get();
        assert(!row.list&&row.filter&&row.seq&&unsigned(Q::ClassifySite(row.domain,row.rva))==row.site);
        const bool moving=row.site==1;
        assert(bool(ray.swept)==moving&&!ray.isRay);
        s.Prepare(rows);
        // Put a two-unit half-width box halfway through the dominant
        // component of the sweep. Stationary hulls enclose the box.
        unsigned axis=0;
        for(unsigned i=1;i<3;++i)if(std::fabs(ray.delta[i])>std::fabs(ray.delta[axis]))axis=i;
        float at[3]{};
        for(unsigned i=0;i<3;++i)at[i]=ray.start[i]+.5f*ray.delta[i];
        if(moving)at[axis]+=std::copysign(ray.extents[axis]+2.f,ray.delta[axis]);
        s.Add(false,at[0]);
        auto& member=s.members.front();
        member.box.origin={at[0],at[1],at[2]};
        const auto h=p.Add(&member,mask,{at[0]-2,at[1]-2,at[2]-2},{at[0]+2,at[1]+2,at[2]+2});
        s.Start(ray,T::Everything,false,row.mask,row.seq);
        s.r.call.site=row.rva;
        if(moving){s.Execute();Sweep(s).Compare();}
        else
        {
            assert(row.parent==2||row.parent==14);
            observed+=row.parent==14;
            Position(s,row,member);
        }
        assert(s.history=="TWTTTYCR"&&s.out.entity==Address(&member)&&!s.boxes);
        Check(s,log);
        if(moving)
        {
            const float expected=.5f-.03125f/std::fabs(ray.delta[axis]);
            assert(!s.out.startsolid&&!s.out.allsolid&&std::fabs(s.out.fraction-expected)<.00002f);
            ++boxes;
        }
        else
        {
            assert(s.out.fraction==0&&s.out.startsolid&&s.out.allsolid);
            ++positions;
        }
        p.Remove(h);
    }
    assert(std::feof(in)&&!std::ferror(in));std::fclose(in);
    assert(rows==75259&&boxes==134&&positions==309&&observed==48);
    std::printf("position: %u mask pairs, %u controlled, %u value controls\n",observed,positions-observed,3*positions);
    std::printf("direct archive: %u moving contacts, %u stationary overlaps\n",boxes,positions);
}

static void ChangedRay(DirectTest::Partition& p,Domain domain,FILE* log)
{
    Scene s(domain);s.tree=&p;
    const auto mask=domain==Domain::Server?1:4;
    const auto ray=Hull();
    unsigned compared=0,unknown=0,parents=0;
    for(bool nested:{false,true})for(bool prop:{false,true})
    {
        s.Prepare(800+parents+compared+unknown);
        s.Add(false,-36);
        auto& first=s.members[0];
        first.box.origin.y=22; // broad bound includes the ray, actual box misses
        s.Add(prop,10);
        auto& second=s.members[1];
        auto a=p.Add(&first,mask,{-38,-2,-2},{-34,24,2});
        auto b=p.Add(&second,mask,{8,-2,-2},{12,2,2});
        if(nested)
        {
            O::Bounds narrow{{-2,-2,-2},{2,2,2}};
            std::memcpy(s.view-1+0x528/4,&narrow,sizeof(narrow));
            s.preparation.requested={{-1,-1,-1},{1,1,1}};
            assert(!s.CanTrace(ray));
        }
        s.manualShort=true;
        const auto before=s.nested;
        s.Start(ray,T::Everything,false,0x200400b,201+compared+unknown);
        s.Execute(nested);
        assert(s.nested==before+unsigned(nested));
        assert(s.history=="TWTTTYCR"&&s.out.entity==Address(&s.engine)&&s.out.fraction==.25f);
        Check(s,log);
        Sweep scan(s);
        auto& o=scan.original;
        assert(o.collected.size()==1&&o.events.size()==1&&o.entityRay->delta[0]==32);
        assert(O::Detail::SameMember(o.collected.front(),first.key));
        if(nested)
        {
            F::Prepared prep;assert(s.Copy(prep));
            scan.parent=o.call.query+1000;
            o.fallback=O::NestedRay{scan.parent,o.call};
            o.route=O::Route::Fallback;
            o.call.query=scan.parent;o.call.site=domain==Domain::Server?0xf5777:0xff507;
            o.call.bounds=prep.stored;o.call.list=prep.list;o.call.generation=prep.generation;
            ++parents;
        }
        O::Local l;l.call=o.call;l.complete=true;
        l.path=scan.Verify();
        assert(l.path->collected.size()==2&&l.path->call.request.ray.delta[0]==128);
        D::Hit miss;miss.surfaceName="**empty**";
        miss.trace.start[0]=-64;miss.trace.end[0]=64;miss.trace.start[2]=miss.trace.end[2]=-36;
        l.base=miss;
        for(const auto& key:l.path->collected)
        {
            auto& m=O::Detail::SameMember(key,first.key)?first:second;
            assert(O::Detail::SameMember(key,m.key));
            O::Member value{key};
            if(&m==&first||prop)
            {
                Trace t{};
                reinterpret_cast<ClipFn>(s.functions[4])(&s.engine,ray,o.call.request.mask,&m.box,&t);
                value.full=Value(t);value.clipRay=ray;
            }
            l.members.push_back(value);
        }
        const auto result=O::Replay(o,l);
        assert(result.added==1&&!result.dropped&&s.accept==1&&!s.deny);
        if(prop)
        {
            const auto& hit=result.local.trace;
            assert(result.status==O::Status::Compared&&result.prop==2&&hit.hitbox==3);
            assert(hit.fraction==.437255859375f&&hit.entity==Address(&s.engine));
            ++compared;
        }
        else
        {
            assert(result.status==O::Status::OriginalOnly&&!std::strcmp(result.reason,"missing-filter"));
            ++unknown;
        }
        if(nested)
        {
            ++l.path->parent;
            assert(!std::strcmp(O::Replay(o,l).reason,"full-collection-binding"));
        }
        p.Remove(b);p.Remove(a);
    }
    assert(compared==2&&unknown==2&&parents==2);
    std::printf("changed ray %u: 2 new props hit, 2 unknown actors stopped, 2 forwarded\n",unsigned(domain));
}

// Perturb one observation at a time. Never alter engine storage or the
// service receiver. The caller's previous result must survive every stop.
static void Reject(Sweep& scan,const PortalBsp::IMemoryReader& memory)
{
    O::FullPath path;
    path.call.query=0xf001;path.parent=9;
    path.collected.push_back(scan.original.collected.at(0));
    assert(!R::Collect(memory,scan.original,scan.access,path));
    assert(path.call.query==0xf001&&path.parent==9&&!path.complete&&path.collected.size()==1);
    assert(O::Detail::SameMember(path.collected.front(),scan.original.collected.at(0)));
}
struct Disturbed final:TestMemory
{
    Sweep& scan;
    unsigned at,mode;
    mutable unsigned reads=0;
    Disturbed(Sweep& s,unsigned n,unsigned v):scan(s),at(n),mode(v){}
    bool Read(std::uintptr_t a,void* dest,std::size_t n)const override
    {
        assert(scan.p.phase==DirectTest::Partition::Idle);
        if(!TestMemory::Read(a,dest,n))return false;
        if(++reads==at)switch(mode)
        {
        case 0:return false;
        case 1:throw 1;
        case 2:scan.revoked=true;break;
        case 3:Reject(scan,scan.s.memory);break;
        case 4:*static_cast<W*>(dest)^=4;break;
        }
        return true;
    }
};
static Sweep* cancelScan=nullptr;
static void Cancel(DirectTest::Partition&){cancelScan->revoked=true;}
static void Reenter(DirectTest::Partition&){Reject(*cancelScan,cancelScan->s.memory);}
// Exercise the entity half of SetupLeafAndEntityListBox in isolation. The
// uninitialized map in this process cannot supply BSP leaves. Observe each
// partition visit before forwarding it exactly once to the native list.
struct BoxVisitor
{
    Scene& scene;
    DirectTest::Partition& tree;
    unsigned seen=0;
    BoxVisitor(Scene& s,DirectTest::Partition& p):scene(s),tree(p){}
    virtual int Visit(Member* m)
    {
        assert(tree.phase==DirectTest::Partition::InQuery&&m&&m->box.owner==&scene);
        const unsigned index=m->packed&0xfff;
        assert(index>=1&&index<=4&&m==&scene.members[index-1]);
        assert(!(seen&(1u<<index)));
        seen|=1u<<index;
        scene.Insert(*m);
        return 0;
    }
};
static void GroundBoxes(DirectTest::Partition& p,Domain domain,FILE* log)
{
    namespace C=PortalQueryConsumers;
    constexpr W sites[2][4]={{0xf5191,0xf5268,0xf533a,0xf540f},{0x101011,0x1010e8,0x1011ba,0x10128f}};
    const unsigned lane=domain==Domain::Server?0:1;
    const int group=lane?4:1;
    Scene s(domain);
    for(unsigned target=0;target<4;++target)
    {
        s.Prepare(200+target,127);
        s.preparation.inserted.reserve(4);
        auto& ground=s.CreateMember(false,(target==0||target==2)?-8.f:8.f);
        ground.box.origin.y=(target==0||target==3)?-8.f:8.f;
        ground.box.origin.z=-2;
        auto& miss=s.CreateMember(false,0);
        // A broad bound can pass the cull while the narrow clip misses.
        // This leaves an actual ray witness even for the earlier quadrants.
        miss.box.origin={0,26,-2};miss.box.paddingY=48;
        s.CreateMember(true,72).offPath=true;
        s.CreateMember(false,0,false);
        s.CreateMember(false,180); // outside the prepared volume
        s.CreateMember(true,0);    // opposite tree
        std::array<DirectTest::Handle,6> handles;
        unsigned i=0;
        for(auto& member:s.members)
        {
            const auto& v=member.box.origin;
            const float y=2+member.box.paddingY;
            handles[i]=p.Add(&member,i==5?5-group:group,{v.x-2,v.y-y,v.z-2},{v.x+2,v.y+y,v.z+2});
            ++i;
        }
        const unsigned prior=s.insertions;
        BoxVisitor visitor(s,p);
        p.Box(group,{-128,-128,-128},{128,128,128},&visitor);
        assert(visitor.seen==30&&s.insertions==prior+4);
        F::Prepared list;
        assert(s.Copy(list)&&list.members.size()==4);
        auto& raw=s.preparation.inserted;
        const auto actor=[](const auto& item){return std::holds_alternative<O::Actor>(item.key);};
        auto a=std::find_if(raw.begin(),raw.end(),actor);
        assert(a!=raw.end());
        auto b=std::find_if(a+1,raw.end(),actor);
        assert(b!=raw.end());
        std::iter_swap(a,b);
        F::Prepared invalid;
        assert(!s.Copy(invalid));
        std::iter_swap(a,b);
        const auto ready=p.done;
        C::GroundInput input;
        input.sweep={{0,0,16},{0,0,-16},{-16,-16,0},{16,16,72}};
        input.mask=0x200400b;input.restore=1;input.initial.fraction=.125f;
        input.initial.end[0]=31;input.initial.end[1]=32;input.initial.end[2]=33;
        unsigned calls=0,resolves=0;
        C::DynamicContext context;
        context.world={domain,3,Address(&s.engine)};context.pair=4;context.worldHandle=0;
        context.current=[&](){return s.live&&p.Ready()&&p.phase==DirectTest::Partition::Idle;};
        context.query=[&](const Ray& ray,W mask){
            const auto n=calls++;
            assert(n<=target&&mask==input.mask);
            ground.offPath=n!=target;
            s.Start(ray,T::Everything,true,mask,100+10*target+n);
            s.r.call.site=sites[lane][n];
            s.Execute();Check(s,log);
            assert(s.deny==1&&s.accept==2&&s.boxes==3&&s.skip==(n==target?1u:2u));
            C::DynamicSample sample;
            sample.request=s.r.call.request;
            auto& q=sample.query;
            // This tests consumer handling of the verified original trace.
            // It does not supply the independent linked comparison.
            const auto actual=Value(s.out);
            q.status=D::Status::CompleteValue;q.trace=actual.trace;q.surfaceName=actual.surfaceName;
            if(n==target)
            {
                assert(s.out.entity==Address(&ground)&&s.out.normal[2]==1);
                q.source=D::Source::Dynamic;q.side=0;q.entity=std::get<O::Actor>(ground.key).trace.identity;
            }
            else assert(!s.out.entity&&s.out.fraction==1);
            return sample;
        };
        context.resolve=[&](W entity,W& handle){
            assert(entity==Address(&ground)&&!resolves&&context.current());
            ++resolves;handle=ground.Ref();return true;
        };
        const auto result=C::DynamicGround(input,context);
        assert(result.status==C::Status::CompleteValue&&result.calls==target+1&&calls==result.calls&&resolves==1);
        assert(p.done==ready&&result.query.entity.handle==ground.packed&&result.query.trace.fraction==.4990234375f);
        auto expected=result.query.trace;expected.fraction=input.initial.fraction;
        std::memcpy(expected.end,input.initial.end,sizeof(expected.end));
        assert(!std::memcmp(&expected,&result.trace,sizeof(Trace)));
        s.live=false;
        assert(!s.Copy(invalid));
        for(auto h:handles)p.Remove(h);
        s.live=true;
    }
}

static void Interrupted(DirectTest::Partition& p)
{
    auto retail=R::Retail(0x10000000,0x20000000);
    assert(retail.engine==0x10000000&&retail.cache==0x2003df08&&retail.table==0x2002ad14&&
           retail.begin==0x20005a40&&retail.end==0x20005a70);
    assert(!R::Retail(0,1).engine&&!R::Retail(1,0).engine&&!R::Retail(UINT32_MAX,1).engine&&
           !R::Retail(1,UINT32_MAX).engine);
    Scene s(Domain::Client);s.tree=&p;s.Prepare(898);
    s.Add(false,0);
    s.Add(false,12,false);
    auto a=p.Add(&s.members.front(),4,{-2,-2,-2},{2,2,2});
    auto b=p.Add(&s.members.back(),4,{10,-2,-2},{14,2,2});
    s.Start(Hull(),T::Everything,false);
    s.Execute();
    assert(s.deny==1&&s.accept==1);
    // Simulate a stale cache alias at one boundary, independently of how
    // many reads the verifier uses. Do not modify the actual receiver.
    struct AliasChange final:TestMemory
    {
        Sweep& scan;
        unsigned before,afterLookups;
        mutable bool changed=false;
        AliasChange(Sweep& v,unsigned n):scan(v),before(v.p.done),afterLookups(n){}
        bool Read(std::uintptr_t a,void* dest,std::size_t n)const override
        {
            if(!TestMemory::Read(a,dest,n))return false;
            if(a==base+0x6e0c18&&scan.p.done!=before&&scan.lookups==afterLookups)
            {
                assert(n==sizeof(W)&&!changed&&scan.p.phase==DirectTest::Partition::Idle);
                changed=true;*static_cast<W*>(dest)=0;
            }
            return true;
        }
    };
    for(unsigned count:{0u,4u})
    {
        Sweep scan(s);AliasChange memory(scan,count);
        Reject(scan,memory);
        assert(memory.changed&&scan.lookups==count&&!scan.faults&&p.done==memory.before+1);
    }
    unsigned reads=0;
    {
        Sweep proof(s);
        Disturbed memory(proof,0,0);
        O::FullPath path;
        assert(R::Collect(memory,proof.original,proof.access,path)&&path.collected.size()==2);
        reads=memory.reads;
        assert(reads==21);
    }
    for(unsigned i=1;i<=reads;++i)for(unsigned mode=0;mode<5;++mode)
    {
        Sweep scan(s);Disturbed memory(scan,i,mode);
        const auto before=p.done;
        Reject(scan,memory);
        assert(memory.reads==i&&!scan.faults&&p.done==before+(i>7));
    }
    for(bool post:{false,true})for(bool nested:{false,true})
    {
        Sweep scan(s);
        cancelScan=&scan;
        (post?p.post:p.pre)=nested?Reenter:Cancel;
        auto before=p.done;
        Reject(scan,s.memory);
        assert(!scan.lookups&&!scan.faults&&p.done==before+1);
        p.pre=p.post=nullptr;cancelScan=nullptr;
    }
    for(unsigned mode=0;mode<17;++mode)
    {
        Sweep scan(s);
        switch(mode)
        {
        case 0:scan.access.revoked=nullptr;break;
        case 1:scan.access.current={};break;
        case 2:scan.access.identify={};break;
        case 3:scan.access.nativeFailure={};break;
        case 4:scan.revoked=true;break;
        case 5:scan.access.current=[](const auto&,auto)->bool{throw 1;};break;
        case 6:scan.original.call.site++;break;
        case 7:scan.original.returned->trace.fraction=.9f;break;
        case 8:scan.original.entityRay.reset();break;
        case 9:scan.original.route=O::Route::List;break;
        case 10:scan.access.services=retail;scan.access.services.engine=base;break;
        case 11:scan.access.services.cache=0;break;
        case 12:scan.access.services.table=UINT32_MAX;break;
        case 13:scan.access.services.engine=UINT32_MAX;break;
        case 14:scan.access.services.end=scan.access.services.begin;break;
        case 15:scan.original.events.pop_back();break;
        case 16:scan.original.complete=false;break;
        }
        auto before=p.done;Reject(scan,s.memory);assert(p.done==before&&!scan.faults);
    }
    for(unsigned at=1;at<=4;++at)for(unsigned mode=0;mode<6;++mode)
    {
        Sweep scan(s);
        const auto lookup=scan.access.identify;
        scan.access.identify=[&](W token,O::Key& key){
            assert(lookup(token,key));
            if(scan.lookups==at)switch(mode)
            {
            case 0:return false;
            case 1:throw 1;
            case 2:scan.revoked=true;break;
            case 3:Reject(scan,s.memory);break;
            case 4:++std::get<O::Actor>(key).partition.token;break;
            case 5:
            {
                auto& actor=std::get<O::Actor>(key);
                actor.trace.token=Address(&s.engine);
                break;
            }
            }
            return true;
        };
        Reject(scan,s.memory);assert(scan.lookups==at&&!scan.faults);
    }
    for(unsigned mode=0;mode<4;++mode)
    {
        Sweep scan(s);
        const auto lookup=scan.access.identify;
        scan.access.identify=[&](W token,O::Key& key){
            assert(lookup(token,key));auto& actor=std::get<O::Actor>(key);
            if(mode==0)actor.partition.identity.map=actor.trace.identity.map=5;
            if(mode==1)actor.partition.identity.handle=actor.trace.identity.handle=0x6010;
            if(mode==2&&scan.lookups==4)actor.partition.identity.handle=actor.trace.identity.handle+=0x1000;
            if(mode==3&&scan.lookups==3)actor.trace.primary+=1;
            return true;
        };
        Reject(scan,s.memory);assert(!scan.faults);
    }
    Sweep(s).Compare();
    p.Remove(b);p.Remove(a);
    std::puts("protected full ray: 105 reads, 4 partition interruptions, 17 binding stops, 28 identity stops, 2 stale aliases, recovery passed");
}
static void Capacity(DirectTest::Partition& p,unsigned count)
{
    Scene s(Domain::Server);s.tree=&p;s.Prepare(900+count);
    s.Add(false,-36);
    s.members[0].box.origin.y=22;
    std::vector<DirectTest::Handle> handles;
    handles.push_back(p.Add(&s.members[0],1,{-38,-2,-2},{-34,24,2}));
    for(unsigned i=1;i<count;++i)
    {
        s.Add(false,10);
        handles.push_back(p.Add(&s.members[i],1,{8,-2,-2},{12,2,2}));
    }
    s.manualShort=true;
    s.Start(Hull(),T::Everything,false);s.Execute();
    Sweep scan(s);
    assert(scan.original.collected.size()==1&&s.clips==1);
    if(count==1024)
    {
        auto path=scan.Verify();
        assert(path.collected.size()==1024);
    }
    else
    {
        assert(count==1025);
        Reject(scan,s.memory);
        assert(!scan.lookups&&!scan.faults);
    }
    for(auto h:handles)p.Remove(h);
    std::printf("full collection: %u members, %u lookups\n",count,scan.lookups);
}

#include "fixtures/PortalMovementSetupFixture.h"
#include "fixtures/PortalMovementCommandFixture.h"

int wmain(int argc,wchar_t** argv)
{
    std::setvbuf(stdout,nullptr,_IONBF,0);
    assert((argc>=3&&argc<=7)&&!GetModuleHandleW(L"engine.dll"));
    auto file=std::wstring(argv[1])+L"\\engine.dll";
    auto module=LoadLibraryExW(file.c_str(),nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    wchar_t actual[2048]{};
    assert(module&&GetModuleFileNameW(module,actual,2048)&&!_wcsicmp(actual,file.c_str()));
    assert(!GetModuleHandleW(L"client.dll")&&!GetModuleHandleW(L"server.dll"));
    base=Address(module);
    assert(!std::strcmp(reinterpret_cast<const char*>(base+0x3830f8),"**empty**"));
    std::printf("native cache present=%d\n",*reinterpret_cast<const W*>(base+0x6e0c14)!=0);
    FILE* log=nullptr;
    const auto error=_wfopen_s(&log,argv[2],L"wb");assert(!error&&log);
    for(auto d:{Domain::Server,Domain::Client})
    {
        Scene scene(d);
        Cases(scene,log);
    }
    if(argc>=4)Archive(argv[3],log);
    if(argc>=5)
    {
        assert(!std::wcscmp(argv[4],L"--partition"));
        DirectTest::Partition p(module);
        p.Connect();p.Init();
        for(auto d:{Domain::Server,Domain::Client})DirectCases(p,d,log);
        DirectArchive(p,argv[3],log);
        for(auto d:{Domain::Server,Domain::Client})ChangedRay(p,d,log);
        for(auto d:{Domain::Server,Domain::Client})GroundBoxes(p,d,log);
        Interrupted(p);
        Capacity(p,1024);Capacity(p,1025);
        if(argc>=6)SetupTest::Run(p,argv[5],argv[2]);
        if(argc==7)CommandTest::Run(p,argv[3],argv[6],argv[2]);
        p.Disconnect();
        std::printf("native partition: %u queries, %u created, %u destroyed\n",p.done,p.created,p.destroyed);
    }
    std::fclose(log);
    assert(owned==freed&&owned==(argc>=5?15u+SetupTest::allocated:argc==4?4u:2u));
    std::printf("native movement lists: %u allocated, %u released\n",owned,freed);
    return 0;
}
