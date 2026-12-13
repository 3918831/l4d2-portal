#include "fixtures/PortalStudioRegistrationFixture.h"
#define NOMINMAX
#include <Windows.h>
#include <io.h>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <map>
#include "../src/Portal/PortalDynamicProvider.h"
#include "../src/Portal/PortalStudioEvidence.h"
#include "fixtures/PortalProductionEnvironmentFixture.h"
#include "fixtures/PortalStudioContentsFixture.h"
#include "fixtures/PortalCollisionStudioFixture.h"
#include "../src/Portal/PortalStudioCache.h"
#include "../src/Portal/PortalStaticNative.h"

namespace SG=PortalStudioGeometry;
namespace SC=PortalStudioCache;
namespace SL=PortalStudioLifetime;
namespace Q=PortalGroupNative::Q;
using Status=SG::Status;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
static_assert(sizeof(void*)==4,"Frozen x86 only");
static bool Loaded(HMODULE m,const wchar_t* bin,const wchar_t* name)
{
    wchar_t expected[2048],actual[2048];
    swprintf_s(expected,L"%s\\%s",bin,name);
    return m&&GetModuleFileNameW(m,actual,2048)&&!_wcsicmp(expected,actual);
}
struct Owned
{
    N::Adapter& native;
    void* model=nullptr;
    ~Owned(){if(model)std::printf("release=%u\n",unsigned(native.Release(model)));}
};
struct File {FILE* file=nullptr;~File(){if(file)std::fclose(file);}};
static bool Flush(FILE* f){return !std::fflush(f)&&!_commit(_fileno(f));}
struct Legacy
{
    void** table=nullptr;LONG references=1;
    std::uint16_t word=0x8002,desc=0;
    void** solids=nullptr;void* keys=nullptr;void* user=nullptr;
};
static_assert(offsetof(Legacy,word)==8&&offsetof(Legacy,solids)==12,"Frozen VCollide storage");
template<class T,size_t NBytes>
static void Put(std::array<unsigned char,NBytes>& bytes,unsigned index,T value)
{assert(index+sizeof(T)<=bytes.size());std::memcpy(bytes.data()+index,&value,sizeof(value));}

// The getter thunk (slot 12) and its extended implementation (30) execute
// datacache code. Dictionary, section locks, header and resources are owned
// by the test. No writes to a native singleton, code or dispatch table.
struct Cache
{
    std::array<void*,31> table{};
    std::array<unsigned char,0x90> object{};
    std::array<unsigned char,32> dictionary{};
    std::array<unsigned char,0x80> parent{},child{};
    std::array<unsigned char,0x68> virtualModel{};
    std::array<unsigned char,0x120> groups{};
    StudioContentsTest::Memory header{3};
    Legacy legacy;
    void* solids[2]{};
    int references=3,locks=0;
    unsigned virtualCalls=0,gets=0;
    std::function<void(char)> during;
    Cache(void** native,void* first,void* second)
    {
        solids[0]=first;solids[1]=second;legacy.solids=solids;
        Put(object,0,table.data());Put(object,0x2c,dictionary.data());Put(object,0x88,this);
        Put(dictionary,12,parent.data());Put(dictionary,28,child.data());
        Put(parent,4,std::int16_t(3));Put(child,4,std::int16_t(3));
        Put(parent,12,&legacy);Put(parent,0x24,std::uint16_t(0x82));
        Put(child,12,&legacy);Put(child,0x24,std::uint16_t(0x82));
        Put(virtualModel,0x58,groups.data());Put(virtualModel,0x64,2);Put(groups,0x90,std::uint16_t(1));
        header.Put<unsigned>(0x14c,0x80000009u);header.Bone(0,1);header.Bone(1,2);header.Bone(2,0x80000000u);
        table[7]=reinterpret_cast<void*>(&Add);table[8]=reinterpret_cast<void*>(&Release);
        table[9]=reinterpret_cast<void*>(&Ref);table[10]=reinterpret_cast<void*>(&Header);
        table[12]=native[12];table[15]=reinterpret_cast<void*>(&Virtual);
        table[26]=reinterpret_cast<void*>(&Begin);table[27]=reinterpret_cast<void*>(&End);table[30]=native[30];
    }
    SC::Endpoints Calls()
    {return {object.data(),table.data(),table[7],table[8],table[9],table[10],table[26],table[27],table[12],table[30]};}
    static Cache& Get(void* self)
    {Cache* p=nullptr;std::memcpy(&p,static_cast<unsigned char*>(self)+0x88,4);return *p;}
    static int __fastcall Ref(void* self,void*,unsigned short h){assert(!h);return Get(self).references;}
    static int __fastcall Add(void* self,void*,unsigned short h)
    {assert(!h);Cache& c=Get(self);Put(c.parent,4,std::int16_t(++c.references));return c.references;}
    static int __fastcall Release(void* self,void*,unsigned short h)
    {assert(!h);Cache& c=Get(self);if(c.during)c.during('r');Put(c.parent,4,std::int16_t(--c.references));return c.references;}
    static void __fastcall Begin(void* self,void*){++Get(self).locks;}
    static void __fastcall End(void* self,void*)
    {Cache& c=Get(self);--c.locks;if(c.during)c.during('e');}
    static void* __fastcall Header(void* self,void*,unsigned short h)
    {Cache& c=Get(self);assert(!h&&c.references==4&&c.locks==1);++c.gets;if(c.during)c.during('h');return c.header.bytes.data();}
    static void* __fastcall Virtual(void* self,void*,unsigned short h)
    {Cache& c=Get(self);assert(!h);++c.virtualCalls;if(c.during)c.during('v');return c.virtualModel.data();}
    bool Clean()const{return references==3&&!locks;}
};

static Q::Ray Ray(float y=0.f)
{
    Q::Ray r{};r.start[0]=-32;r.start[1]=y;r.delta[0]=64;r.offset[2]=-3;
    r.extents[0]=.0002f;r.extents[1]=.0004f;r.extents[2]=.0006f;
    r.isRay=1;r.swept=1;return r;
}
namespace DN=PortalDynamicNative;
struct Loader
{
    void* slots[6]{nullptr,nullptr,nullptr,nullptr,nullptr,reinterpret_cast<void*>(&Header)};
    struct View {void** slots;Cache* cache;unsigned reads=0;} view{slots,nullptr};
    static void* __fastcall Header(void* self,void*,void* model)
    {
        auto& v=*static_cast<View*>(self);std::uint16_t handle=0xffff;
        std::memcpy(&handle,static_cast<unsigned char*>(model)+0x134,2);
        assert(!handle&&v.cache->references==4&&v.cache->locks==1);
        ++v.reads;return v.cache->header.bytes.data();
    }
};
// Only the locally loaded replay engine uses this scoped fixture. The product
// leaves the engine's loader and its original notification receiver intact.
struct LoaderScope
{
    void** slot;void* original;
    LoaderScope(std::uintptr_t base,Loader& loader)
        :slot(reinterpret_cast<void**>(base+0x4282fc)),original(*slot){*slot=&loader.view;}
    ~LoaderScope(){*slot=original;}
};
struct Engine
{
    void** table;unsigned attributions=0;
    struct Visitor {virtual bool Entity(void*)=0;};
    unsigned sides=0;
    void* remote=nullptr;
    // A second, denied member runs its filter after the first clip. A
    // traversal callback alone now precedes all filters and clips.
    void* trailing=nullptr;
    bool traversing=false;
    static void __fastcall Enumerate(void* self,void*,const Q::Vec&,const Q::Vec&,Visitor* visitor)
    {
        auto& engine=*static_cast<Engine*>(self);
        if(engine.sides++==1&&engine.remote)
        {
            engine.traversing=true;
            visitor->Entity(engine.remote);
            if(engine.trailing)visitor->Entity(engine.trailing);
            engine.traversing=false;
        }
    }
    static void __fastcall Attribute(void* self,void*,BoxTest::Collider* c,Q::Trace* t)
    {++static_cast<Engine*>(self)->attributions;t->entity=reinterpret_cast<Q::Word>(c->Handle());}
};
struct Server:PortalBsp::IMemoryReader
{
    using Word=std::uint32_t;
    static constexpr Word base=0x10000000,world=0x20000000,player=0x21000000;
    std::map<Word,Word> memory;
    Server()
    {
        memory[base+0x75e9b8]=base+0x7e0760;
        memory[base+0x7e0760]=base+0x5f3a78;
    }
    void Entity(Word address,Word handle)
    {
        const auto table=0x31000000+(handle&0xfff)*256,entry=base+0x7e0764+(handle&0xfff)*16;
        memory[address]=table;memory[table+8]=base+0x2c070;memory[table+12]=base+0x2bff0;
        memory[address+0x3a0]=handle;memory[entry]=address;memory[entry+4]=handle>>12;
    }
    bool IsReadableRange(std::uintptr_t at,std::size_t size)const override
    {return (size==4||size==8)&&memory.count(at)&&(size==4||memory.count(at+4));}
    bool Read(std::uintptr_t at,void* out,std::size_t size)const override
    {
        if(!IsReadableRange(at,size))return false;std::memcpy(out,&memory.at(at),4);
        if(size==8)std::memcpy(static_cast<char*>(out)+4,&memory.at(at+4),4);return true;
    }
};
struct Filter
{
    unsigned calls=0,expected=3;
    Engine* engine=nullptr;
    std::function<void()> afterClip;
    unsigned deferred=0;
    virtual bool Allow(void* subject,unsigned mask)
    {
        assert(mask==expected&&engine&&!engine->traversing);
        if(subject==engine->trailing)
        {
            assert(afterClip);++deferred;afterClip();return false;
        }
        assert(subject==engine->remote);++calls;return true;
    }
    virtual int Type()const{return 2;} // EntitiesOnly still uses the aperture for routing.
};

int wmain(int argc,wchar_t** argv)
{
    std::setvbuf(stdout,nullptr,_IONBF,0);CHECK(argc==3);
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);SetDllDirectoryW(argv[1]);
    auto load=[&](const wchar_t* name){
        wchar_t path[2048];swprintf_s(path,L"%s\\%s",argv[1],name);
        HMODULE m=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
        return Loaded(m,argv[1],name)?m:nullptr;};
    const auto dc=load(L"datacache.dll"),physics=load(L"vphysics.dll");
    CHECK(dc&&physics&&Loaded(GetModuleHandleW(L"tier0.dll"),argv[1],L"tier0.dll"));
    CHECK(Loaded(GetModuleHandleW(L"vstdlib.dll"),argv[1],L"vstdlib.dll"));
    CHECK(!GetModuleHandleW(L"client.dll")&&!GetModuleHandleW(L"server.dll")&&!GetModuleHandleW(L"engine.dll"));
    const auto base=reinterpret_cast<std::uintptr_t>(dc);
    auto table=reinterpret_cast<void**>(base+0x2ad14);
    CHECK(table[12]==reinterpret_cast<void*>(base+0xd590)&&table[30]==reinterpret_cast<void*>(base+0xea90));
    auto factory=reinterpret_cast<void*(__cdecl*)(const char*,int*)>(GetProcAddress(physics,"CreateInterface"));
    void* api=factory?factory("VPhysicsCollision007",nullptr):nullptr;
    N::Adapter native;PortalStaticNative::Extractor extract;
    const auto phys=reinterpret_cast<std::uintptr_t>(physics);
    CHECK(native.Bind(api,phys)&&extract.Bind(api,phys));
    auto methods=*reinterpret_cast<void***>(api);
    CHECK(methods[5]==reinterpret_cast<void*>(phys+0x813d0)&&methods[30]==reinterpret_cast<void*>(phys+0x83280));
    using Set=void(__thiscall*)(void*,void*,unsigned);
    using Enumerate=int(__thiscall*)(void*,void*,void**,int);
    auto set=reinterpret_cast<Set>(methods[5]);auto enumerate=reinterpret_cast<Enumerate>(methods[30]);
    File log;CHECK(!_wfopen_s(&log.file,argv[2],L"wb")&&log.file);FILE* f=log.file;
    std::fputs("{\"type\":\"source\",\"firstX\":[[-16,-12],[-6,-2],[4,8],[14,18]],\"id\":[0,1,2,3],\"secondX\":[-28,-24],\"yz\":[-3,3],\"fixtureCache\":true,\"nativeGetter\":true,\"fixtureObservation\":true}\n",f);
    CHECK(Flush(f));Owned first{native},second{native};
    CHECK(native.Build({G::Box({-16,-3,-3},{-12,3,3}),G::Box({-6,-3,-3},{-2,3,3}),
        G::Box({4,-3,-3},{8,3,3}),G::Box({14,-3,-3},{18,3,3})},first.model));
    CHECK(native.Build({G::Box({-28,-3,-3},{-24,3,3})},second.model));
    void* convexes[5]{};std::vector<G::Piece> geometry;
    CHECK(enumerate(api,first.model,convexes,5)==4&&extract.Copy(first.model,geometry)&&geometry.size()==4);
    unsigned order[4]{};
    for(unsigned i=0;i<4;++i)
    {
        double x=0;for(auto p:geometry[i].points)x+=p.x;x/=geometry[i].points.size();
        order[i]=x<-9?0:x<0?1:x<10?2:3;set(api,convexes[i],order[i]);
    }
    Fixture env;env.Select();const auto binding=env.environment.Bound().query;
    Cache cache(table,first.model,second.model);SC::Adapter borrow(cache.Calls());
    const SG::Key key{{8,0x12341001,A::Domain::Server},0};
    bool live=true;unsigned checks=0,saves=0,groups=0;
    auto current=[&](const SG::Key& k){++checks;return live&&k.studio==0&&k.entity.map==8&&k.entity.entityHandle==0x12341001&&k.entity.domain==A::Domain::Server;};
    auto persist=[&](const A::Binding& b,const SG::Input& input){
        if(!cache.Clean()||!current(input.key)||input.vertices.size()!=4||input.countAndFlags!=0x8002)return false;
        ++saves;return SG::SaveInput(f,b,input);};
    SG::Hit hit;hit.raw.piece=123;
    auto query=[&](const Q::Ray& ray,unsigned mask){return env.environment.StudioQuery(binding,env.Live(),key,current,{},ray,mask,hit);};
    auto guarded=[&](const SG::CurrentModel& model,const SG::Persist& store){
        auto held=env.environment.ReportProtectedStudioRead();
        return env.environment.PrepareStudio(binding,env.Live(),model,&borrow,extract,store);};
    auto prepare=[&]{return guarded(current,persist);};
    auto observer=env.environment.StudioEvents();
    // Losing an MDL dictionary entry while EndLock runs must never release
    // the new entry, even when its reference count looks identical.
    {
        Cache swapped(table,first.model,second.model);SC::Adapter isolated(swapped.Calls());
        bool replaced=false,released=false;
        swapped.during=[&](char at){
            if(at=='e'){Put(swapped.child,4,std::int16_t(4));Put(swapped.dictionary,12,swapped.child.data());replaced=true;}
            if(at=='r')released=true;
        };
        const auto ok=isolated.WithCurrentContents(0,[&]{return !replaced;},
            [](const SC::Header&,const PortalStudioContents::Snapshot&){return SC::Use::Complete;});
        std::printf("Cleanup dictionary replacement: accepted %u, released replacement %u, uncertain %u.\n",
            unsigned(ok),unsigned(released),unsigned(isolated.Uncertain()));
        CHECK(replaced&&!ok&&!released&&isolated.Faulted()&&isolated.Uncertain());
        CHECK(isolated.HoldsReference()&&!isolated.HoldsLock()&&swapped.references==4&&!swapped.locks);++groups;
    }
    {
        Cache stable(table,first.model,second.model);SC::Adapter isolated(stable.Calls());
        auto grown=stable.dictionary;
        stable.during=[&](char phase){if(phase=='e')Put(stable.object,0x2c,grown.data());};
        CHECK(isolated.WithCurrentContents(0,[]{return true;},
            [](const SC::Header&,const PortalStudioContents::Snapshot&){return SC::Use::Complete;}));
        CHECK(stable.Clean()&&!isolated.Faulted());++groups;
    }
    {
        Cache saturated(table,first.model,second.model);SC::Adapter isolated(saturated.Calls());
        unsigned visits=0;
        CHECK(!isolated.WithCurrentContents(0,[&]{
            if(++visits==2)Put(saturated.parent,4,std::int16_t(32767));
            return true;},[](const SC::Header&,const PortalStudioContents::Snapshot&){return SC::Use::Complete;}));
        CHECK(visits==2&&saturated.Clean()&&!saturated.gets&&!isolated.Faulted());
        CHECK(!std::strcmp(isolated.Reason(),"studio-cache-ref-changed"));++groups;
    }
    {
        Cache missingEntry(table,first.model,second.model);SC::Adapter isolated(missingEntry.Calls());
        Put(missingEntry.dictionary,12,std::uintptr_t(0));unsigned predicates=0;
        CHECK(!isolated.WithCurrentContents(0,[&]{++predicates;return true;},
            [](const SC::Header&,const PortalStudioContents::Snapshot&){return SC::Use::Complete;}));
        CHECK(!predicates&&missingEntry.Clean()&&!missingEntry.gets&&!isolated.Faulted());++groups;
    }
    CHECK(query(Ray(),1)!=Status::Ready&&hit.raw.piece==123&&cache.gets==0);++groups;
    StudioTest::Registrations connected(env.environment);
    CHECK(query(Ray(),1)==Status::Pending&&query(Ray(),1)==Status::Pending);
    CHECK(cache.gets==0&&extract.created==4&&!saves&&hit.raw.piece==123);++groups;
    // Bypassing the outer provider cannot grant a protected read.
    const auto missing=env.environment.PrepareStudio(binding,env.Live(),current,&borrow,extract,persist);
    std::printf("Direct unprotected preparation: %s, header gets %u, saved %u.\n",missing.reason,cache.gets,saves);
    CHECK(missing.status==Status::Stale&&cache.gets==0&&extract.created==4&&!saves&&cache.Clean());++groups;
    observer.Revoke();CHECK(query(Ray(),1)==Status::Pending);
    const auto report=prepare();std::printf("prepare %s, cache %s, extract %s\n",report.reason,borrow.Reason(),extract.reason);
    CHECK(report.status==Status::Ready&&report.pieces==4&&cache.Clean()&&saves==1&&cache.gets==2);
    CHECK(report.resource&&report.resource==env.environment.AcquireStudioResources(binding,env.Live()).resource.Sequence());++groups;
    CHECK(extract.created==8&&extract.released==8&&prepare().status==Status::Idle);++groups;
    unsigned rows=0;
    for(unsigned mask:{0u,1u,2u,3u,8u,0x80000000u,0x80000002u,0xffffffffu})
    for(float y:{0.f,3.0002f,3.001f})for(float start:{-32.f,-10.f,0.f,12.f,16.f,22.f})
    {
        Q::Ray ray=Ray(y);ray.start[0]=start;const auto original=ray;
        CHECK(query(ray,mask)==Status::Ready&&!std::memcmp(&original,&ray,sizeof(ray)));
        const auto& t=hit.raw.trace;
        CHECK(hit.header.contents==0x80000009&&hit.header.surface==0xffff);
        std::fprintf(f,"{\"type\":\"query\",\"start\":%.17g,\"y\":%.17g,\"mask\":%u,\"fraction\":%.17g,\"contents\":%u,\"inside\":%u,\"allsolid\":%u,\"piece\":%u}\n",
          double(start),double(y),mask,double(t.fraction),t.contents,t.startsolid,t.allsolid,hit.raw.piece);
        ++rows;
    }
    CHECK(Flush(f)&&cache.gets==2&&saves==1&&extract.created==8);
    CHECK(query(Ray(),1)==Status::Ready&&hit.raw.trace.fraction>.24f&&hit.raw.trace.fraction<.26f);
    CHECK(query(Ray(3.0002f),2)==Status::Ready&&hit.raw.trace.contents==2);++groups;
    auto host=load(L"engine.dll");CHECK(host);
    CHECK(!GetModuleHandleW(L"client.dll")&&!GetModuleHandleW(L"server.dll"));
    const auto engineBase=reinterpret_cast<std::uintptr_t>(host);
    void* originalLoader=*reinterpret_cast<void**>(engineBase+0x4282fc);
    {
        Loader loader;loader.view.cache=&cache;LoaderScope scope(engineBase,loader);
        void* slots[28]{};slots[26]=reinterpret_cast<void*>(&Engine::Attribute);Engine engine{slots};
        DN::Adapter adapter({&engine,reinterpret_cast<void*>(&Engine::Enumerate),reinterpret_cast<void*>(engineBase+0x179ff0)},cache.Calls());
        StudioTest::Collider collider;collider.Set(3,0);collider.angles={};collider.origin={};
        auto active=env.environment.AcquireStudioResources(binding,env.Live());
        unsigned queries=0,callbacks=0,matched=0,culls=0,outerHits=0;
        DN::StudioValues values{[&]{return env.environment.StudioResourcesCurrent(active,env.Live())&&current(key);},
            [&](std::uint16_t handle,const G::Pose& pose,const Q::Ray& ray,unsigned mask,SG::Hit& out){
                assert(handle==0&&cache.locks==1&&cache.references==4);
                ++callbacks;return env.environment.StudioQuery(binding,env.Live(),key,current,pose,ray,mask,out)==Status::Ready;}};
        DN::D::Hit result;
        CHECK(adapter.ClipTransformedStudio(Ray(),1,&collider,{},result,values));
        CHECK(result.studio.adapted&&result.trace.contents==0x80000009&&result.surfaceName=="**studio**");
        ++groups;
        for(unsigned mask:{0u,1u,2u,3u,8u,0x80000000u,0x80000002u,0xbfffffffu})
        for(float y:{0.f,3.0002f,3.001f})for(float start:{-32.f,-10.f,0.f,12.f,16.f,22.f})
        {
            Q::Ray ray=Ray(y);ray.start[0]=start;const auto original=ray;
            CHECK(query(ray,mask)==Status::Ready);
            const auto prior=callbacks,reads=loader.view.reads,attributes=engine.attributions;
            const bool included=(mask&0x80000009u)!=0;
            const bool rawHit=hit.raw.trace.fraction<1;
            CHECK(adapter.ClipTransformedStudio(ray,mask,&collider,{},result,values));
            const auto& t=result.trace;
            CHECK(cache.Clean()&&loader.view.reads==reads+1&&callbacks==prior+unsigned(included));
            CHECK(!std::memcmp(&original,&ray,sizeof(ray))&&(t.fraction<1)==(included&&rawHit));
            CHECK(engine.attributions==attributes+unsigned(included&&rawHit));
            if(!included&&rawHit)++culls;
            if(included)
            {
                CHECK(t.fraction==hit.raw.trace.fraction&&t.startsolid==hit.raw.trace.startsolid&&t.allsolid==hit.raw.trace.allsolid);
                CHECK(result.studio.adapted&&result.studio.rawContents==hit.raw.trace.contents&&result.studio.piece==hit.raw.piece);
                if(rawHit)
                {
                    CHECK(t.contents==0x80000009u&&t.surfaceProps==0xffff&&!t.surfaceFlags&&result.surfaceName=="**studio**");
                    CHECK(t.entity==reinterpret_cast<Q::Word>(collider.handle));++outerHits;
                }
                ++matched;
            }
            else CHECK(!result.studio.adapted);
            std::fprintf(f,"{\"type\":\"outer\",\"start\":%.17g,\"y\":%.17g,\"mask\":%u,\"calls\":%u,\"hit\":%u,\"raw\":%u,\"contents\":%u,\"surface\":%u}\n",
                double(start),double(y),mask,callbacks-prior,unsigned(t.fraction<1),result.studio.rawContents,t.contents,t.surfaceProps);
            ++queries;
        }
        CHECK(Flush(f)&&culls==6&&outerHits==42&&matched==108&&queries==144);++groups;
        std::printf("Engine outer: %u queries, %u included, %u attributed hits, %u raw hits culled.\n",queries,matched,outerHits,culls);
        const auto before=callbacks;result.surfaceName="sentinel";
        CHECK(!adapter.ClipTransformedStudio(Ray(),0x40000001u,&collider,{},result,values));
        CHECK(callbacks==before&&result.surfaceName=="sentinel"&&!adapter.Faulted());++groups;
        collider.flags=0x100;collider.origin={3,0,0};G::Pose moved;moved.origin={5,0,0};
        auto hull=Ray();hull.isRay=0;
        CHECK(!SG::V::C::ValidInput(moved,hull));
        CHECK(!adapter.ClipTransformedStudio(hull,1,&collider,moved,result,values));
        CHECK(result.surfaceName=="sentinel"&&!adapter.Faulted()&&cache.Clean());++groups;
        const auto original=Ray();
        CHECK(SG::V::C::ValidInput(moved,original)&&adapter.ClipTransformedStudio(original,1,&collider,moved,result,values));
        CHECK(result.trace.fraction>.37f&&result.trace.fraction<.38f&&result.studio.adapted);++groups;
        collider.flags=0;collider.origin={400,0,0};
        namespace DP=PortalDynamicProvider;
        env.player={8,0x12345003,A::Domain::Server};
        auto call=env.Call();call.request.world.entity=Server::world;call.request.mask=3;
        call.request.ray=Ray();call.request.ray.start[0]=1;call.request.ray.delta[0]=-8;
        Server server;server.Entity(Server::world,0);server.Entity(Server::player,env.player.entityHandle);
        const auto addr=reinterpret_cast<unsigned>(&collider);
        server.Entity(addr-0x180,key.entity.entityHandle);server.memory[addr]=*reinterpret_cast<unsigned*>(&collider);
        engine.remote=collider.handle=reinterpret_cast<void*>(addr-0x180);
        Filter filter;filter.engine=&engine;DP::Borrow context;
        context.filterUse=DP::FilterUse::Independent;
        context.scope=DP::Scope::EngineRay;context.participant=Server::player;context.entityModule=Server::base;
        context.engineModule=engineBase;context.filter=&filter;context.current=[&]{return live;};
        context.nativeFailure=[&]{live=false;};
        bool reportRead=false;
        SL::ProtectedRead reading;
        auto run=[&]{
            if(reportRead)reading=env.environment.ReportProtectedStudioRead();
            engine.trailing=filter.afterClip?reinterpret_cast<void*>(Server::player):nullptr;
            const auto earlier=filter.deferred;
            engine.sides=0;A::CommandScope command(env.gate,call.player,call.execution);
            auto result=DP::Query(env.environment,env.gate,command.Get(),call,context,env.Live(),server,adapter);
            assert(filter.deferred==earlier+unsigned(bool(filter.afterClip)));
            reading.End();return result;
        };
        auto beforeStatic=run();CHECK(!std::strcmp(beforeStatic.detail,"incomplete-static"));
        auto step=env.environment.PrepareValues(binding,env.Live(),[](const E::Snapshot&,const E::ValuePreparation&){return true;});
        CHECK(step.status==E::ValueStatus::Ready);
        auto blocked=run();
        std::printf("Provider without Legacy proof: %s, static=%s, sides=%u\n",blocked.detail,blocked.staticQuery.reason,engine.sides);
        CHECK(blocked.query.status!=DN::D::Status::CompleteValue&&blocked.staticKnown&&engine.sides==2);
        reportRead=true;
        CHECK(run().query.status!=DN::D::Status::CompleteValue&&cache.Clean());++groups;
        struct Binding
        {
            void** address;void* saved;
            Binding(std::uintptr_t p,void* v):address(reinterpret_cast<void**>(p)),saved(*address){*address=v;}
            ~Binding(){*address=saved;}
        };
        Binding apiScope(engineBase+0x6886b4,api),mdlScope(engineBase+0x6e0c14,reinterpret_cast<void*>(base+0x3df08)),
            supportScope(engineBase+0x6e098c,nullptr);
        context.studioModules={engineBase,base,phys,api};
        filter.calls=0;
        const auto integrated=run();
        std::printf("Provider with proof: %s, static=%s, sides=%u\n",integrated.detail,integrated.staticQuery.reason,engine.sides);
        CHECK(integrated.query.status==DN::D::Status::CompleteValue&&integrated.query.source==DN::D::Source::Dynamic);
        CHECK(integrated.query.side==1&&integrated.query.entity.handle==key.entity.entityHandle&&integrated.query.studio.adapted);
        CHECK(integrated.query.trace.contents==0x80000009&&integrated.query.studio.rawContents==2);
        CHECK(integrated.query.studio.resource==report.resource&&integrated.query.studio.handle==key.studio);
        CHECK(std::abs(integrated.query.studio.pose.origin.x)<1e-5&&integrated.query.studio.pose.rotation.row[0].x<-.999);++groups;
        CHECK(integrated.query.trace.entity==addr-0x180&&integrated.query.surfaceName=="**studio**");
        CHECK(integrated.query.staticValueQueries==1&&filter.calls==1&&cache.Clean());++groups;
        std::fprintf(f,"{\"type\":\"provider\",\"side\":%u,\"entity\":%u,\"piece\":%u,\"raw\":%u,\"contents\":%u,\"filterCalls\":%u,\"staticQueries\":%u}\n",
            unsigned(integrated.query.side),integrated.query.entity.handle,integrated.query.studio.piece,integrated.query.studio.rawContents,
            integrated.query.trace.contents,unsigned(filter.calls),unsigned(integrated.query.staticValueQueries));
        CHECK(Flush(f));
        filter.afterClip=[&]{collider.Set(3,1);};
        const auto swapped=run();
        CHECK(swapped.query.status==DN::D::Status::Stale&&!swapped.query.studio.adapted&&cache.Clean());collider.Set(3,0);++groups;
        auto substitute=collider.bytes;
        filter.afterClip=[&]{collider.model=substitute.data();};
        CHECK(run().query.status==DN::D::Status::Stale&&cache.Clean());collider.model=collider.bytes.data();++groups;
        filter.afterClip=[&]{collider.origin.x+=1;};
        CHECK(run().query.status==DN::D::Status::Stale&&cache.Clean());collider.origin.x-=1;++groups;
        filter.afterClip={};collider.origin.y=40;
        const auto missed=run();
        CHECK(missed.query.status==DN::D::Status::CompleteValue&&missed.query.source!=DN::D::Source::Dynamic);
        filter.afterClip=[&]{collider.origin.y=0;};
        CHECK(run().query.status==DN::D::Status::Stale&&cache.Clean()&&collider.origin.y==0);++groups;
        filter.afterClip={};filter.expected=call.request.mask=2;
        CHECK(run().query.status==DN::D::Status::CompleteValue);
        filter.afterClip=[&]{collider.angles.y=30;};
        CHECK(run().query.status==DN::D::Status::Stale&&cache.Clean());collider.angles.y=0;filter.expected=call.request.mask=3;++groups;
        filter.afterClip=[&]{*apiScope.address=nullptr;};
        CHECK(run().query.status!=DN::D::Status::CompleteValue&&cache.Clean()&&!*apiScope.address);++groups;
        *apiScope.address=api;
        filter.afterClip=[&]{reading.End();reading=env.environment.ReportProtectedStudioRead();assert(reading);};
        CHECK(run().query.status!=DN::D::Status::CompleteValue&&cache.Clean());++groups;
        filter.afterClip=[&]{observer.Revoke();};
        CHECK(run().query.status!=DN::D::Status::CompleteValue&&cache.Clean());++groups;
        CHECK(filter.deferred==8);
        filter.afterClip={};active=env.environment.AcquireStudioResources(binding,env.Live());
        const auto queued=run();
        CHECK(queued.query.status!=DN::D::Status::CompleteValue&&!std::strcmp(queued.detail,"studio-geometry-pending"));
        CHECK(extract.created==8&&saves==1&&cache.Clean());
        DP::StudioPreparation outside{context.studioModules,Server::base};
        auto prepareOutside=[&]{
            auto held=reportRead?env.environment.ReportProtectedStudioRead():SL::ProtectedRead{};
            return DP::PrepareStudio(env.environment,binding,env.Live(),outside,server,adapter,extract,persist);};
        // The command scope has ended. A handle with the same index but
        // another serial, changed model, or inactive read must not be used.
        const auto heldGets=cache.gets;
        server.Entity(addr-0x180,key.entity.entityHandle^0x1000);
        CHECK(prepareOutside().status==Status::Stale&&cache.gets==heldGets&&extract.created==8);
        server.Entity(addr-0x180,key.entity.entityHandle);++groups;
        observer.Revoke();CHECK(!std::strcmp(run().detail,"studio-geometry-pending"));
        {
            auto& sub=connected[SL::Boundary::HeaderDiscard];const auto callback=sub.Entry();
            const auto readsBeforeClose=cache.gets;bool busy=false,closing=false;
            cache.during=[&](char phase){
                if(phase!='h')return;
                std::thread worker([&]{SL::Admission a;
                    busy=!callback.TryBegin(a)&&a==SL::Admission::Busy;
                    sub.Close();closing=!callback.Drained();});
                worker.join();
            };
            const auto refused=prepareOutside();
            cache.during={};
            CHECK(refused.status==Status::Stale&&busy&&closing&&callback.Drained()&&cache.gets==readsBeforeClose+1);
            CHECK(!env.environment.HasStudioWork()&&cache.Clean()&&saves==1&&extract.created==8);
            sub=env.environment.RegisterStudioWriter(SL::Boundary::HeaderDiscard);
            SL::Admission a;CHECK(sub&&!callback.TryBegin(a)&&a==SL::Admission::Detached);++groups;
        }
        CHECK(!std::strcmp(run().detail,"studio-geometry-pending"));
        const auto pending=env.environment.AcquireStudioResources(binding,env.Live());
        CHECK(pending.resource&&env.environment.HasStudioWork());
        // The query checks the header once before queuing the geometry.
        const auto queuedGets=cache.gets;
        CHECK(queuedGets==heldGets+3);
        outside.modules.cache=0;
        const auto disconnected=prepareOutside();
        CHECK(disconnected.status==Status::Stale&&disconnected.resource==pending.resource.Sequence());
        CHECK(disconnected.key.entity.entityHandle==key.entity.entityHandle&&!env.environment.HasStudioWork());
        CHECK(!env.environment.StudioResourcesCurrent(pending,env.Live())&&prepareOutside().status==Status::Idle);
        outside.modules=context.studioModules;
        CHECK(prepareOutside().status==Status::Idle&&cache.gets==queuedGets&&extract.created==8&&saves==1);++groups;
        for(unsigned mode=0;mode<6;++mode)
        {
            observer.Revoke();
            CHECK(!std::strcmp(run().detail,"studio-geometry-pending"));
            const auto beforeGets=cache.gets;
            if(mode==0)collider.Set(3,1);
            if(mode==1)collider.solid=2;
            if(mode==2)collider.flags=3;
            if(mode==3)reportRead=false;
            if(mode==4)*apiScope.address=nullptr;
            if(mode==5)collider.handle=nullptr;
            const auto refused=prepareOutside();
            CHECK(refused.status==Status::Stale&&extract.created==8&&cache.gets==beforeGets&&saves==1&&cache.Clean());
            collider.Set(3,0);collider.solid=6;collider.flags=0;reportRead=true;*apiScope.address=api;collider.handle=engine.remote;
            CHECK(prepareOutside().status==Status::Idle);++groups;
        }
        observer.Revoke();CHECK(!std::strcmp(run().detail,"studio-geometry-pending"));
        cache.during=[&](char phase){if(phase=='h')collider.Set(3,1);};
        CHECK(prepareOutside().status==Status::Stale&&extract.created==8&&saves==1&&cache.Clean());++groups;
        collider.Set(3,0);cache.during={};
        observer.Revoke();CHECK(!std::strcmp(run().detail,"studio-geometry-pending"));
        active=env.environment.AcquireStudioResources(binding,env.Live());
        collider.origin.x+=2;
        const auto allocations=extract.created;
        const auto job=prepareOutside();
        CHECK(job.status==Status::Ready&&saves==2&&prepareOutside().status==Status::Idle);
        // Frame/timing are fixture values. Identity, preparation, pose and
        // trace come from the actual guarded run and production writers.
        PortalStudioEvidence::Prepared(f,binding,job,extract,allocations,100,12,500,501);
        collider.origin.x-=2;
        std::fprintf(f,"{\"type\":\"request\",\"sequence\":1,\"mask\":%u,\"ray\":",call.request.mask);
        PortalQueryComparisonCapture::Words(f,&call.request.ray,20);std::fputs("}\n",f);CHECK(Flush(f));
        const auto retried=run();
        CHECK(retried.query.status==DN::D::Status::CompleteValue&&retried.query.studio.adapted);
        CHECK(retried.query.studio.resource>report.resource&&retried.query.studio.resource==active.resource.Sequence());++groups;
        CHECK(retried.query.studio.rawContents==2&&retried.query.trace.contents==0x80000009&&cache.Clean());++groups;
        const auto& winner=retried.query;
        CHECK(winner.trace.entity==addr-0x180&&!winner.trace.surface);
        std::fprintf(f,"{\"type\":\"dynamic-result\",\"sequence\":1,\"status\":%u,\"source\":%u,\"domain\":%u,\"handle\":%u,\"side\":%u,\"surface\":",
            unsigned(winner.status),unsigned(winner.source),unsigned(winner.entity.domain),winner.entity.handle,winner.side);
        PortalQueryComparisonCapture::String(f,winner.surfaceName.c_str());
        std::fputs(",\"candidate\":",f);PortalQueryComparisonCapture::Words(f,&winner.trace,21);
        PortalStudioEvidence::Selection(f,winner.studio);
        std::fputs("}\n",f);CHECK(Flush(f));++groups;
        collider.origin={};result.surfaceName="sentinel";
        cache.during=[&](char at){if(at=='r')observer.Revoke();};
        CHECK(!adapter.ClipTransformedStudio(Ray(),1,&collider,{},result,values));
        CHECK(result.surfaceName=="sentinel"&&cache.Clean()&&!adapter.Faulted());cache.during={};++groups;
    }
    CHECK(*reinterpret_cast<void**>(engineBase+0x4282fc)==originalLoader);
    const auto last=hit.raw.piece;live=false;CHECK(query(Ray(),1)!=Status::Ready&&hit.raw.piece==last);live=true;
    auto change=observer.Begin(SL::Boundary::ReloadCollision);
    CHECK(query(Ray(),1)!=Status::Ready&&change.Complete()&&query(Ray(),1)==Status::Pending);++groups;
    Put(cache.parent,12,static_cast<void*>(nullptr));Put(cache.parent,0x24,std::uint16_t(2));
    const auto ticket=env.environment.AcquireStudioResources(binding,env.Live());
    cache.during=[&](char phase){if(phase=='v')assert(!env.environment.StudioResourcesCurrent(ticket,env.Live()));};
    CHECK(prepare().status==Status::Stale&&cache.Clean()&&cache.virtualCalls==1&&cache.legacy.references==2&&saves==2);
    CHECK(!env.environment.StudioResourcesCurrent(ticket,env.Live())&&extract.created==12);
    cache.during={};
    {
        CHECK(query(Ray(),1)==Status::Pending);
        auto original=env.environment.AcquireStudioResources(binding,env.Live());
        auto held=env.environment.ReportProtectedStudioRead();
        const auto before=cache.gets;
        cache.during=[&](char p){if(p=='h'){held.End();held=env.environment.ReportProtectedStudioRead();assert(held);}};
        const auto refused=env.environment.PrepareStudio(binding,env.Live(),current,&borrow,extract,persist);
        cache.during={};
        CHECK(refused.status==Status::Stale&&cache.Clean()&&cache.gets==before+1&&extract.created==12&&saves==2);
        CHECK(env.environment.StudioResourcesCurrent(original,env.Live())&&!env.environment.HasStudioWork());++groups;
    }
    observer.Revoke();
    CHECK(query(Ray(),1)==Status::Pending&&prepare().status==Status::Ready&&saves==3&&cache.virtualCalls==1);++groups;
    for(char phase:{'e','r'})
    {
        observer.Revoke();CHECK(query(Ray(),1)==Status::Pending);
        cache.during=[&](char at){if(at==phase)observer.Revoke();};
        CHECK(prepare().status==Status::Stale&&cache.Clean()&&saves==3&&!borrow.Faulted());++groups;
    }
    cache.during={};
    for(unsigned mode=0;mode<4;++mode)
    {
        observer.Revoke();CHECK(query(Ray(),1)==Status::Pending);
        if(mode==0)cache.legacy.word=0x8000;
        if(mode==1)cache.legacy.solids=nullptr;
        if(mode==2)cache.solids[0]=nullptr;
        if(mode==3)cache.table[30]=nullptr;
        CHECK(prepare().status==Status::Unavailable&&cache.Clean()&&saves==3&&!borrow.Faulted());
        cache.legacy.word=0x8002;cache.legacy.solids=cache.solids;cache.solids[0]=first.model;cache.table[30]=table[30];
        CHECK(prepare().status==Status::Idle&&query(Ray(),1)==Status::Unavailable);++groups;
    }
    observer.Revoke();CHECK(query(Ray(),1)==Status::Pending);live=false;
    auto count=cache.gets;CHECK(prepare().status!=Status::Ready&&cache.gets==count&&saves==3);
    live=true;++groups;
    observer.Revoke();CHECK(query(Ray(),1)==Status::Pending);
    auto failedSave=guarded(current,
        [&](const A::Binding& b,const SG::Input& in){assert(persist(b,in));return false;});
    CHECK(failedSave.status==Status::Unavailable&&query(Ray(),1)==Status::Unavailable&&cache.Clean()&&saves==4);++groups;
    observer.Revoke();CHECK(query(Ray(),1)==Status::Pending);
    set(api,convexes[1],4);
    CHECK(prepare().status==Status::Unavailable&&saves==5&&cache.Clean());
    set(api,convexes[1],order[1]);CHECK(query(Ray(),1)==Status::Unavailable);++groups;
    // Do not spin on dead work, or call an invalidated participant again.
    observer.Revoke();CHECK(query(Ray(),1)==Status::Pending);
    observer.Revoke();
    const auto stale=prepare(),drained=prepare();
    CHECK(query(Ray(),1)==Status::Pending);
    unsigned invalidChecks=0;
    const auto lost=guarded([&](const SG::Key&){++invalidChecks;return false;},persist);
    std::printf("Stale work: %s then %s, invalid validator calls %u.\n",stale.reason,drained.reason,invalidChecks);
    bool safe=stale.status==Status::Stale&&drained.status==Status::Idle&&lost.status==Status::Stale&&invalidChecks==1;
    ++groups;
    for(unsigned mode=0;mode<2;++mode)
    {
        // Simulate an unannounced change just before the second getter,
        // then separately during the final header re-acquisition.
        observer.Revoke();CHECK(query(Ray(),1)==Status::Pending);
        const auto old=env.environment.AcquireStudioResources(binding,env.Live());
        const unsigned created=extract.created,headers=cache.gets,scans=cache.virtualCalls;
        unsigned writes=0;bool changed=false;
        cache.during=[&](char phase){
            if(mode==1&&phase=='h'&&cache.gets==headers+2){cache.legacy.word=2;changed=true;}
        };
        auto validate=[&](const SG::Key& k){
            if(!mode&&extract.created>created&&!changed){
                Put(cache.parent,12,static_cast<void*>(nullptr));Put(cache.parent,0x24,std::uint16_t(2));changed=true;
            }
            return current(k);
        };
        auto mutation=guarded(validate,
            [&](const A::Binding&,const SG::Input&){++writes;return false;});
        cache.during={};
        const bool valid=env.environment.StudioResourcesCurrent(old,env.Live());
        std::printf("Mutation %u: %s, valid %u, saves %u, lazy scans %u.\n",mode,mutation.reason,unsigned(valid),writes,cache.virtualCalls-scans);
        CHECK(changed&&cache.Clean()&&!borrow.Faulted());
        safe=safe&&mutation.status==Status::Stale&&!valid&&!writes&&cache.virtualCalls==scans;
        Put(cache.parent,12,&cache.legacy);Put(cache.parent,0x24,std::uint16_t(0x82));cache.legacy.word=0x8002;
        ++groups;
    }
    CHECK(safe);
    observer.Revoke();CHECK(query(Ray(),1)==Status::Pending);
    auto retired=guarded(current,
        [&](const A::Binding& b,const SG::Input& in){assert(persist(b,in));env.environment.Retire();return true;});
    CHECK(retired.status==Status::Stale&&saves==6&&cache.Clean()&&env.native.built==env.native.destroyed);++groups;
    CHECK(!env.environment.RestartRequired()&&checks>rows&&!borrow.Faulted());
    CHECK(extract.created==extract.released&&!extract.retained&&!extract.poisoned);
    CHECK(native.Release(second.model)&&native.Release(first.model)&&!native.poisoned);
    std::printf("Studio geometry: %u groups, %u queries, %u persisted, models 2/2, polyhedra %u/%u, lazy scans %u.\n",
        groups,rows,saves,extract.created,extract.released,cache.virtualCalls);
    return 0;
}
