#define NOMINMAX
#include "fixtures/PortalCollisionStudioFixture.h"
#include "../src/Portal/PortalGroupNative.h"
#include "../src/Portal/PortalStudioDispatch.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
namespace N=PortalDynamicNative;namespace B=PortalGroupNative;namespace D=N::D;namespace Q=N::Q;namespace G=D::G;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
static bool Loaded(HMODULE m,const wchar_t* bin,const wchar_t* name)
{wchar_t expected[2048],actual[2048];swprintf_s(expected,L"%s\\%s",bin,name);return m&&GetModuleFileNameW(m,actual,2048)&&!_wcsicmp(expected,actual);}
struct Binding
{
    void** destination;void* original;
    Binding(std::uintptr_t address,void* value):destination(reinterpret_cast<void**>(address)),original(*destination){*destination=value;}
    bool Restore(){*destination=original;return *destination==original;}
    ~Binding(){Restore();}
};
struct Handle
{
    void* slots[3]{nullptr,nullptr,reinterpret_cast<void*>(&Ref)};
    struct View {void** table;Q::Word value=0x12340002;} view{slots};
    static const Q::Word& __fastcall Ref(void* object,void*){return static_cast<View*>(object)->value;}
};
struct Cache:StudioTest::Cache
{
    void* shape=nullptr;unsigned oldReads=0,newReads=0;bool absent=false,secondPresent=true;
    struct VCollide {std::uint16_t count=1,pad=0;void** solids=nullptr;} collide;
    Cache(){collide.solids=&shape;table[12]=reinterpret_cast<void*>(&Old);table[13]=reinterpret_cast<void*>(&Second);}
    static void* __fastcall Old(void* object,void*,std::uint16_t handle)
    {auto& s=static_cast<Cache&>(Get(object));assert(handle==s.expected&&s.refs==4&&s.locks==1);++s.oldReads;return s.absent?nullptr:&s.collide;}
    static void* __fastcall Second(void* object,void*,std::uint16_t handle,bool synchronous)
    {auto& s=static_cast<Cache&>(Get(object));assert(handle==s.expected&&s.refs==4&&s.locks==1&&synchronous);++s.newReads;return s.secondPresent?s.shape:nullptr;}
};
struct Loader
{
    void* slots[6]{nullptr,nullptr,nullptr,nullptr,nullptr,reinterpret_cast<void*>(&Header)};
    struct View {void** table;Cache* cache;} view{slots,nullptr};
    static void* __fastcall Header(void* object,void*,void* model)
    {auto& c=*static_cast<View*>(object)->cache;std::uint16_t handle=0;std::memcpy(&handle,static_cast<char*>(model)+0x134,2);
     assert(handle==c.expected&&c.refs==4&&c.locks==1);return c.header;}
};
struct Engine {void** table;unsigned attributions=0;};
static void __fastcall Attribute(void* object,void*,BoxTest::Collider* collider,Q::Trace* trace)
{++static_cast<Engine*>(object)->attributions;trace->entity=reinterpret_cast<Q::Word>(collider->Handle());}
struct Support
{
    void* slots[24]{};struct View {void** table;int level=3;unsigned reads=0;bool flip=false,fail=false;} view{slots};
    Support(){slots[23]=reinterpret_cast<void*>(&Level);}
    static int __fastcall Level(void* object,void*,int feature)
    {
        assert(!feature);auto& view=*static_cast<View*>(object);++view.reads;
        if(view.fail)RaiseException(0xe0120035,0,0,nullptr);
        const int result=view.level;if(view.flip)view.level^=1;return result;
    }
};
struct Physics
{
    void* slots[37]{};struct View {void** table;Physics* owner;} view{slots,this};
    void* real=nullptr;void* alternate=nullptr;unsigned oldCalls=0,newCalls=0;
    Physics(){slots[36]=reinterpret_cast<void*>(&Old);slots[32]=reinterpret_cast<void*>(&Second);}
    using Trace=void(__thiscall*)(void*,const Q::Ray&,Q::Word,void*,void*,const Q::Vec&,const Q::Vec&,Q::Trace*);
    void Forward(const Q::Ray& ray,Q::Word mask,void* info,void* shape,const Q::Vec& origin,const Q::Vec& angles,Q::Trace* out)
    {auto** table=*static_cast<void***>(real);reinterpret_cast<Trace>(table[36])(real,ray,mask,info,shape,origin,angles,out);}
    static void __fastcall Old(void* object,void*,const Q::Ray& ray,Q::Word mask,void* info,void* shape,const Q::Vec& origin,const Q::Vec& angles,Q::Trace* out)
    {auto& s=*static_cast<View*>(object)->owner;++s.oldCalls;s.Forward(ray,mask,info,shape,origin,angles,out);}
    // Controlled Physics2 geometry only: the real engine selects slot32 and its
    // real contents callback; this fixture forwards to VPhysics1, not Physics2.
    static void __fastcall Second(void* object,void*,const Q::Ray& ray,Q::Word mask,void* info,void* shape,const Q::Vec& origin,const Q::Vec& angles,Q::Trace* out)
    {auto& s=*static_cast<View*>(object)->owner;++s.newCalls;s.Forward(ray,mask,info,s.alternate?s.alternate:shape,origin,angles,out);}
};
static Q::Ray Ray(G::V a,G::V b,G::V extent)
{
    Q::Ray ray;const auto delta=G::Add(b,G::Scale(a,-1));
    for(unsigned i=0;i<3;++i){ray.start[i]=float(a[i]);ray.delta[i]=float(delta[i]);ray.extents[i]=float(extent[i]);ray.offset[i]=float(-extent[i]);}
    ray.isRay=G::Dot(extent,extent)<1e-6;ray.swept=G::Dot(delta,delta)>0;return ray;
}
static bool Hit(const Q::Trace& trace){return trace.fraction<1||trace.startsolid||trace.allsolid;}
int wmain(int argc,wchar_t** argv)
{
    std::setvbuf(stdout,nullptr,_IONBF,0);CHECK(argc==2||argc==3);SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);SetDllDirectoryW(argv[1]);
    wchar_t path[2048];swprintf_s(path,L"%s\\engine.dll",argv[1]);auto engineModule=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    swprintf_s(path,L"%s\\vphysics.dll",argv[1]);auto physicsModule=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    CHECK(Loaded(engineModule,argv[1],L"engine.dll")&&Loaded(physicsModule,argv[1],L"vphysics.dll"));
    CHECK(Loaded(GetModuleHandleW(L"tier0.dll"),argv[1],L"tier0.dll")&&Loaded(GetModuleHandleW(L"vstdlib.dll"),argv[1],L"vstdlib.dll"));
    CHECK(!GetModuleHandleW(L"client.dll")&&!GetModuleHandleW(L"server.dll"));
    auto factory=reinterpret_cast<void*(__cdecl*)(const char*,int*)>(GetProcAddress(physicsModule,"CreateInterface"));
    void* api=factory?factory("VPhysicsCollision007",nullptr):nullptr;B::Adapter native;
    CHECK(native.Bind(api,reinterpret_cast<std::uintptr_t>(physicsModule)));
    const auto base=reinterpret_cast<std::uintptr_t>(engineModule);Cache cache;Loader loader;loader.view.cache=&cache;Physics physics;physics.real=api;
    if(argc==3)
    {
        namespace SD=PortalStudioDispatch;
        swprintf_s(path,L"%s\\datacache.dll",argv[1]);
        const auto dc=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
        CHECK(Loaded(dc,argv[1],L"datacache.dll"));
        const auto md=reinterpret_cast<std::uintptr_t>(dc);
        const SD::Modules host{base,md,reinterpret_cast<std::uintptr_t>(physicsModule),api};
        Support support;
        {
            // Only in this isolated helper. Exercise real frozen engine/cache
            // instance checks and the actual VPhysicsCollision007 trace slot.
            Binding collision(base+0x6886b4,api),mdl(base+0x6e0c14,reinterpret_cast<void*>(md+0x3df08));
            Binding secondary(base+0x6e098c,nullptr),data(md+0x3f030,nullptr);
            SD::Guard guard;
            CHECK(guard.Open(host)&&guard.Selected()==SD::Route::Legacy&&guard.Current());
            CHECK(!guard.Open(host)&&guard.Current());
            bool cross=true;std::thread other([&]{cross=guard.Current()||guard.Close();});other.join();CHECK(!cross&&guard.Current());
            *secondary.destination=&support.view;
            CHECK(!guard.Current());*secondary.destination=nullptr;CHECK(!guard.Current()&&guard.Close());
            *secondary.destination=&support.view;
            CHECK(guard.Open(host)&&guard.Selected()==SD::Route::Legacy&&!support.view.reads&&guard.Close());
            *data.destination=&support.view;
            for(int level:{-1,0,1,2,3,4})
            {
                support.view.level=level;
                const auto expected=level<0?SD::Route::Legacy:level<3?SD::Route::CompareThenLegacy:SD::Route::NeedsResource;
                CHECK(guard.Open(host)==(level<3)&&guard.Selected()==expected&&guard.Current()==(level<3));
                CHECK(guard.Close());
            }
            support.view.level=1;support.view.flip=true;
            CHECK(!guard.Open(host)&&!guard.Faulted()&&guard.Close());
            support.view.flip=false;support.view.level=2;
            CHECK(guard.Open(host));support.view.level=3;CHECK(!guard.Current());support.view.level=2;
            CHECK(!guard.Current()&&guard.Close());
            CHECK(guard.Open(host));*collision.destination=&physics.view;
            CHECK(!guard.Current()&&guard.Close());*collision.destination=api;
            CHECK(guard.Open(host));*mdl.destination=&cache.view;
            CHECK(!guard.Current()&&guard.Close());*mdl.destination=reinterpret_cast<void*>(md+0x3df08);
            auto otherHost=host;otherHost.physics=host.engine;CHECK(!guard.Open(otherHost)&&guard.Close());
            support.view.fail=true;
            CHECK(!guard.Open(host)&&guard.Faulted()&&!guard.Current()&&!guard.Open(host));
            CHECK(data.Restore()&&secondary.Restore()&&mdl.Restore()&&collision.Restore());
        }
        CHECK(FreeLibrary(dc));
        std::printf("Studio dispatch guard: native images, 6 levels, 2 absence paths, reentry, thread, mutation, sticky fault, bindings restored.\n");
    }
    // Test-owned process only. Save/restore every engine global; no game attach.
    Binding collision(base+0x6886b4,&physics.view),mdl(base+0x6e0c14,&cache.view),modelLoader(base+0x4282fc,&loader.view),physics2(base+0x6e098c,nullptr);
    void* table[28]{};table[26]=reinterpret_cast<void*>(&Attribute);Engine engine{table};Handle handle;
    N::Adapter adapter({&engine,reinterpret_cast<void*>(&BoxTest::Enumerate),reinterpret_cast<void*>(base+0x179ff0),reinterpret_cast<void*>(base+0x178d70)},cache.Calls());
    // Real engine callback against a controlled header/bone table; no model
    // memory patches. Full traces below use test-owned convex gameData=0.
    std::array<unsigned char,0x400> header{};Q::Word whole=0x80000009,index=0x190,bone0=8,bone1=0x80000000;
    std::memcpy(header.data()+0x14c,&whole,4);std::memcpy(header.data()+0xa0,&index,4);
    std::memcpy(header.data()+index+0xb4,&bone0,4);std::memcpy(header.data()+index+0xd8+0xb4,&bone1,4);
    struct Info {void* table;void* header;} info{reinterpret_cast<void*>(base+0x3873ac),header.data()};
    auto contents=reinterpret_cast<Q::Word(__thiscall*)(void*,int)>(base+0x177780);
    CHECK(contents(&info,0)==whole&&contents(&info,1)==bone0&&contents(&info,2)==bone1);
    const std::vector<G::Piece> pieces{G::Box({-5,-7,-11},{12,13,17}),G::Box({23,-4,-6},{35,10,8})};
    void* original=nullptr;CHECK(native.Build(pieces,original));cache.shape=original;
    unsigned built=1,released=0,queries=0,hits=0,overlaps=0,misses=0,differences=0,fields=0,poseIndex=0;
    unsigned refused=0;
    double maxFraction=0,maxPosition=0,maxNormal=0,maxDistance=0,maxLeft=0;
    for(G::V sourceAngles:std::array<G::V,4>{{{0,0,0},{17,31,22},{0,90,0},{90,0,0}}})
    for(G::V linkAngles:std::array<G::V,3>{{{0,0,0},{23,-37,14},{0,90,0}}})
    {
        StudioTest::Collider collider;collider.handle=&handle.view;collider.angles={float(sourceAngles.x),float(sourceAngles.y),float(sourceAngles.z)};
        const G::V sourceOrigin{collider.origin.x,collider.origin.y,collider.origin.z};const auto link=BoxTest::Pose(linkAngles);
        auto transformed=pieces;for(auto& p:transformed){CHECK(G::Transform(p,G::Rotation(sourceAngles),sourceOrigin)==G::Result::Ok);
            CHECK(G::Transform(p,link.rotation,link.origin)==G::Result::Ok);}
        void* baked=nullptr;CHECK(native.Build(transformed,baked));++built;
        const auto center=G::Add(G::Apply(link.rotation,G::Add(G::Apply(G::Rotation(sourceAngles),{3.5,3,3}),sourceOrigin)),link.origin);
        for(int rootFlags:{0,0x100})
        for(G::V extent:std::array<G::V,4>{{{0,0,0},{2,3,4},{16,16,36},{.0002,.0004,.0006}}})
        {
            collider.flags=rootFlags;std::vector<Q::Ray> rays;
            for(G::V axis:std::array<G::V,3>{{{1,0,0},{0,1,0},{0,0,1}}}){
                rays.push_back(Ray(G::Add(center,G::Scale(axis,-128)),G::Add(center,G::Scale(axis,128)),extent));
                rays.push_back(Ray(G::Add(center,G::Scale(axis,128)),G::Add(center,G::Scale(axis,-128)),extent));
                rays.push_back(Ray(center,G::Add(center,G::Scale(axis,128)),extent));}
            rays.push_back(Ray(center,center,extent));rays.push_back(Ray(G::Add(center,{400,0,0}),G::Add(center,{400,100,0}),extent));
            for(unsigned i=0;i<rays.size();++i)
            {
                const auto ray=rays[i],saved=ray;D::Hit result;Q::Trace control;
                const bool ok=adapter.ClipTransformedStudio(ray,0x80000009,&collider,link,result);
                if(ray.isRay&&G::Dot(extent,extent)>0){
                    CHECK(!ok&&!adapter.Faulted()&&!std::memcmp(&ray,&saved,sizeof(ray)));
                    CHECK(std::strstr(adapter.Reason(),"volume-unavailable"));++refused;continue;
                }
                if(!ok)std::printf("Refused pose=%u case=%u reason=%s\n",poseIndex,i,adapter.Reason());
                CHECK(ok&&!adapter.Faulted()&&cache.refs==3&&!cache.locks&&!std::memcmp(&ray,&saved,sizeof(ray)));
                CHECK(native.Query(ray,baked,{}, {},control));++queries;
                const auto& actual=result.trace;const bool hit=Hit(actual);if(hit){++hits;if(actual.startsolid)++overlaps;}else ++misses;
                const double fraction=std::fabs(double(actual.fraction)-control.fraction);maxFraction=std::max(maxFraction,fraction);
                if(hit!=Hit(control)||actual.startsolid!=control.startsolid||actual.allsolid!=control.allsolid||fraction>.001)++differences;
                double position=0,normal=0;for(unsigned a=0;a<3;++a){position=std::max(position,std::fabs(double(actual.start[a])-control.start[a]));
                    position=std::max(position,std::fabs(double(actual.end[a])-control.end[a]));normal=std::max(normal,std::fabs(double(actual.normal[a])-control.normal[a]));}
                const double distance=std::fabs(double(actual.distance)-control.distance),left=std::fabs(double(actual.left)-control.left);
                maxPosition=std::max(maxPosition,position);maxNormal=std::max(maxNormal,normal);maxDistance=std::max(maxDistance,distance);maxLeft=std::max(maxLeft,left);
                if(position>.001||normal>.001||distance>.001||left>1e-5)++fields;
                if(hit)CHECK(actual.entity==reinterpret_cast<Q::Word>(collider.handle)&&actual.contents==0x80000009
                    &&actual.surfaceProps==0xffff&&!actual.surfaceFlags&&result.surfaceName=="**studio**");
            }
        }
        CHECK(native.Release(baked));++released;++poseIndex;
    }
    StudioTest::Collider collider;collider.handle=&handle.view;collider.origin={};collider.angles={};G::Pose identity;
    const auto ray=Ray({-128,0,0},{128,0,0},{});D::Hit result;
    const auto oldBefore=cache.oldReads;CHECK(adapter.ClipTransformedStudio(ray,2,&collider,identity,result)&&!Hit(result.trace)&&cache.oldReads==oldBefore);
    cache.absent=true;CHECK(!adapter.ClipTransformedStudio(ray,1,&collider,identity,result)&&!adapter.Faulted()&&cache.refs==3&&!cache.locks);cache.absent=false;
    Support support;unsigned branchCases=0;
    {Binding second(base+0x6e098c,&support.view);
      for(int rootFlags:{0,0x100})for(G::V extent:std::array<G::V,2>{{{0,0,0},{2,3,4}}}){
        collider.flags=rootFlags;const auto branchRay=Ray({-128,0,0},{128,0,0},extent);cache.secondPresent=true;
        for(int level:{-1,0,2,3,4}){support.view.level=level;const auto old=physics.oldCalls,modern=physics.newCalls;
            CHECK(adapter.ClipTransformedStudio(branchRay,1,&collider,identity,result)&&Hit(result.trace));
            CHECK(physics.oldCalls-old==unsigned(level<3)&&physics.newCalls-modern==unsigned(level>=0));++branchCases;}
        cache.secondPresent=false;const auto old=physics.oldCalls,modern=physics.newCalls;
        CHECK(adapter.ClipTransformedStudio(branchRay,1,&collider,identity,result)&&Hit(result.trace));
        CHECK(physics.oldCalls==old+1&&physics.newCalls==modern);++branchCases;}
      CHECK(second.Restore());}
    if(argc==3)
    {
        FILE* rows=nullptr;CHECK(!_wfopen_s(&rows,argv[2],L"wb")&&rows);
        CHECK(native.Build({G::Box({56,9,-12},{90,28,18})},physics.alternate));++built;
        // The two backends have deliberately different geometry. Both use
        // real, owned Legacy shapes. Only dispatch and attribution are tested.
        unsigned tested=0,distinct=0,mismatch=0,otherFields=0;
        collider.flags=0;collider.angles={};
        for(float y:{0.f,11.f,23.f,-48.f})for(float half:{0.f,0.5f})
        {
            const auto input=Ray({-128,y,0},{128,y,0},{half,half,half});
            D::Hit first,second;
            CHECK(adapter.ClipTransformedStudio(input,1,&collider,identity,first));
            Binding enabled(base+0x6e098c,&support.view);
            cache.secondPresent=true;support.view.level=3;
            CHECK(adapter.ClipTransformedStudio(input,1,&collider,identity,second));
            CHECK(Hit(first.trace)==(y==0||y==11)&&Hit(second.trace)==(y==11||y==23));
            if(first.trace.fraction!=second.trace.fraction)++distinct;
            for(bool present:{false,true})for(int level:{-1,0,1,2,3,4})
            {
                cache.secondPresent=present;support.view.level=level;
                const auto old=physics.oldCalls,modern=physics.newCalls;
                D::Hit routed;CHECK(adapter.ClipTransformedStudio(input,1,&collider,identity,routed));
                const auto& expected=present&&level>=3?second.trace:first.trace;
                const bool same=Hit(routed.trace)==Hit(expected)&&routed.trace.fraction==expected.fraction;
                const bool equalWords=!std::memcmp(&expected,&routed.trace,sizeof(expected));
                std::fprintf(rows,"{\"y\":%g,\"half\":%g,\"present\":%d,\"level\":%d,\"legacyCalls\":%u,\"secondCalls\":%u,\"first\":%.17g,\"second\":%.17g,\"observed\":%.17g,\"allWords\":%d}\n",
                    y,half,int(present),level,physics.oldCalls-old,physics.newCalls-modern,first.trace.fraction,second.trace.fraction,routed.trace.fraction,int(equalWords));
                CHECK(physics.oldCalls-old==unsigned(!present||level<3)&&physics.newCalls-modern==unsigned(present&&level>=0));
                mismatch+=!same;otherFields+=!equalWords;++tested;
            }
            CHECK(enabled.Restore());
        }
        CHECK(!std::ferror(rows)&&!std::fclose(rows));
        CHECK(native.Release(physics.alternate));++released;
        std::printf("Distinct shape controls=%u/8, dispatches=%u, hit/fraction differences=%u, trace word differences=%u.\n",distinct,tested,mismatch,otherFields);
        CHECK(tested==96&&distinct==6&&!mismatch);
    }
    CHECK(native.Release(original));++released;
    std::printf("PortalDynamicStudio native: %u transformed/%u baked controls, %u hits including %u overlaps, %u misses; differences=%u fields=%u; models=%u/%u.\n",
        queries,queries,hits,overlaps,misses,differences,fields,built,released);
    std::printf("Max fields: fraction=%.9g position=%.9g normal=%.9g distance=%.9g left=%.9g.\n",maxFraction,maxPosition,maxNormal,maxDistance,maxLeft);
    std::printf("Native studio callbacks=3; mask exclusion=1; missing resource=1; controlled Physics2 dispatch cases=%u; cache refs=%d locks=%d.\n",branchCases,cache.refs,cache.locks);
    CHECK(!differences&&!fields&&built==released&&!native.poisoned&&cache.refs==3&&!cache.locks);
    CHECK(refused==264&&physics2.Restore()&&modelLoader.Restore()&&mdl.Restore()&&collision.Restore());
    std::printf("Owned engine globals restored=1; root ordinary controls=396; tiny requests unavailable=264.\n");
}
