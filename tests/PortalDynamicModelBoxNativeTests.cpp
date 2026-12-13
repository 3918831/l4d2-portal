#define NOMINMAX
#include "fixtures/PortalCollisionStudioFixture.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
namespace N=PortalDynamicNative;namespace D=N::D;namespace Q=N::Q;namespace G=D::G;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
static bool Loaded(HMODULE m,const wchar_t* bin,const wchar_t* name)
{wchar_t expected[2048],actual[2048];swprintf_s(expected,L"%s\\%s",bin,name);return m&&GetModuleFileNameW(m,actual,2048)&&!_wcsicmp(expected,actual);}
struct Binding
{
    void** destination;void* original;
    Binding(std::uintptr_t address,void* value):destination(reinterpret_cast<void**>(address)),original(*destination){*destination=value;}
    ~Binding(){*destination=original;}
};
struct Loader
{
    void* slots[6]{nullptr,nullptr,nullptr,nullptr,nullptr,reinterpret_cast<void*>(&Header)};
    struct View {void** table;StudioTest::Cache* cache;unsigned reads=0;} view{slots,nullptr};
    static void* __fastcall Header(void* object,void*,void* model)
    {
        auto& self=*static_cast<View*>(object);auto& c=*self.cache;std::uint16_t handle=0;
        std::memcpy(&handle,static_cast<char*>(model)+0x134,2);
        assert(handle==c.expected&&c.refs==4&&c.locks==1);++self.reads;return c.header;
    }
};
struct Engine {void** table;unsigned attributions=0;};
static void __fastcall Attribute(void* object,void*,BoxTest::Collider* c,Q::Trace* out)
{++static_cast<Engine*>(object)->attributions;out->entity=reinterpret_cast<Q::Word>(c->Handle());}
static G::V V(Q::Vec v){return {v.x,v.y,v.z};}
static Q::Ray Ray(G::V a,G::V b,G::V extent)
{
    Q::Ray ray;const auto delta=G::Add(b,G::Scale(a,-1));
    for(unsigned i=0;i<3;++i){ray.start[i]=float(a[i]);ray.delta[i]=float(delta[i]);ray.extents[i]=float(extent[i]);ray.offset[i]=float(-extent[i]);}
    ray.isRay=G::Dot(extent,extent)<1e-12;ray.swept=G::Dot(delta,delta)>0;return ray;
}
static bool Hit(const Q::Trace& trace){return trace.fraction<1||trace.startsolid||trace.allsolid;}
static void WithoutMetadata(Q::Trace& trace)
{trace.contents=0;trace.surface=0;trace.surfaceProps=0;trace.surfaceFlags=0;}
int wmain(int argc,wchar_t** argv)
{
    std::setvbuf(stdout,nullptr,_IONBF,0);CHECK(argc==2);SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);SetDllDirectoryW(argv[1]);
    wchar_t path[2048];swprintf_s(path,L"%s\\engine.dll",argv[1]);auto module=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    CHECK(Loaded(module,argv[1],L"engine.dll"));
    CHECK(Loaded(GetModuleHandleW(L"tier0.dll"),argv[1],L"tier0.dll")&&Loaded(GetModuleHandleW(L"vstdlib.dll"),argv[1],L"vstdlib.dll"));
    CHECK(!GetModuleHandleW(L"client.dll")&&!GetModuleHandleW(L"server.dll"));
    const auto base=reinterpret_cast<std::uintptr_t>(module);StudioTest::Cache cache;Loader loader;loader.view.cache=&cache;
    // Controlled header source, only in the helper's own loaded engine. The
    // product never rewrites this global. Cache/Header are fixtures, not game
    // lifetime evidence. All ClipRay/custom/metadata code below is real engine.
    Binding modelLoader(base+0x4282fc,&loader.view);
    void* table[28]{};table[26]=reinterpret_cast<void*>(&Attribute);Engine engine{table};
    N::Adapter adapter({&engine,reinterpret_cast<void*>(&BoxTest::Enumerate),reinterpret_cast<void*>(base+0x179ff0)},cache.Calls());
    unsigned queries=0,hits=0,overlaps=0,misses=0,differences=0,metadata=0;
    for(int solid:{2,3})
    for(G::V sourceAngles:std::array<G::V,3>{{{0,0,0},{17,31,22},{-90,43,51}}})
    for(G::V linkAngles:std::array<G::V,3>{{{0,0,0},{23,-37,14},{0,90,0}}})
    {
        StudioTest::Collider c;c.solid=solid;c.angles={float(sourceAngles.x),float(sourceAngles.y),float(sourceAngles.z)};
        c.low={-5,2,-3};c.high={9,31,12};const auto pose=BoxTest::Pose(linkAngles);
        G::V center{2,16.5,4.5};if(solid==3)center=G::Apply(G::Rotation(sourceAngles),center);
        center=G::Add(G::Apply(pose.rotation,G::Add(center,V(c.origin))),pose.origin);
        for(G::V extent:std::array<G::V,3>{{{0,0,0},{2,3,4},{16,16,36}}})
        {
            std::vector<Q::Ray> rays;
            for(G::V axis:std::array<G::V,3>{{{1,0,0},{0,1,0},{0,0,1}}}){
                rays.push_back(Ray(G::Add(center,G::Scale(axis,-128)),G::Add(center,G::Scale(axis,128)),extent));
                rays.push_back(Ray(G::Add(center,G::Scale(axis,128)),G::Add(center,G::Scale(axis,-128)),extent));}
            rays.push_back(Ray(center,center,extent));rays.push_back(Ray(center,G::Add(center,{128,0,0}),extent));
            rays.push_back(Ray(G::Add(center,{400,0,0}),G::Add(center,{400,100,0}),extent));
            for(const auto& ray:rays)
            {
                const auto saved=ray;D::Hit actual,control;const auto handle=c.handle,model=c.model;const auto headerReads=loader.view.reads;
                const bool ok=adapter.ClipTransformedBox(ray,0x80000009,&c,pose,actual);
                if(!ok)std::printf("Refused solid=%d query=%u reason=%s\n",solid,queries,adapter.Reason());
                CHECK(ok&&!adapter.Faulted()&&cache.refs==3&&!cache.locks&&!std::memcmp(&ray,&saved,sizeof(ray)));
                CHECK(loader.view.reads==headerReads+1&&c.model==model&&c.handle==handle);
                c.model=nullptr;CHECK(adapter.ClipTransformedBox(ray,0x80000009,&c,pose,control));c.model=model;
                CHECK(loader.view.reads==headerReads+1&&cache.refs==3&&!cache.locks);++queries;
                const bool hit=Hit(actual.trace);if(hit){++hits;if(actual.trace.startsolid)++overlaps;}else ++misses;
                auto a=actual.trace,b=control.trace;WithoutMetadata(a);WithoutMetadata(b);
                if(std::memcmp(&a,&b,sizeof(a))){++differences;if(differences<5)std::printf("Trace differs query=%u solid=%d\n",queries,solid);}
                if(hit){CHECK(actual.trace.contents==0x80000009&&actual.trace.surfaceProps==0xffff&&!actual.trace.surfaceFlags
                    &&actual.surfaceName=="**studio**"&&actual.trace.entity==reinterpret_cast<Q::Word>(handle));++metadata;}
            }
        }
    }
    // Header mask exclusion precedes geometry; no-model controls above are for
    // included contents only. Missing header must never reach native loader.
    StudioTest::Collider c;c.solid=2;auto ray=Ray({-128,0,36},{128,0,36},{16,16,36});G::Pose pose;D::Hit out;
    c.origin={};const auto reads=loader.view.reads;
    CHECK(adapter.ClipTransformedBox(ray,2,&c,pose,out)&&!Hit(out.trace)&&loader.view.reads==reads+1);
    cache.header=nullptr;CHECK(!adapter.ClipTransformedBox(ray,1,&c,pose,out)&&loader.view.reads==reads+1&&!adapter.Faulted());cache.header=cache.bytes.data();
    CHECK(cache.refs==3&&!cache.locks&&!adapter.StudioOwnershipUncertain());
    std::printf("PortalDynamicModelBox native: %u model queries/%u no-model controls, %u hits including %u overlaps, %u misses; trace-field differences=%u, native metadata=%u.\n",
        queries,queries,hits,overlaps,misses,differences,metadata);
    std::printf("Mask exclusion=1; absent-header refusal=1; cache refs=%d locks=%d; no native models allocated.\n",cache.refs,cache.locks);
    CHECK(!differences&&queries==486&&hits==432&&overlaps==108&&misses==54);
}
