#define NOMINMAX
#include "fixtures/PortalCollisionPhysicsFixture.h"
#include "../src/Portal/PortalGroupNative.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <cstring>
namespace N=PortalDynamicNative;namespace B=PortalGroupNative;namespace D=N::D;namespace Q=N::Q;namespace G=D::G;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
static bool Loaded(HMODULE m,const wchar_t* bin,const wchar_t* name)
{wchar_t expected[2048],actual[2048];swprintf_s(expected,L"%s\\%s",bin,name);return m&&GetModuleFileNameW(m,actual,2048)&&!_wcsicmp(expected,actual);}
struct Engine {void** table;unsigned attributions=0;};
static void __fastcall Attribute(void* object,void*,BoxTest::Collider* collider,Q::Trace* trace)
{++static_cast<Engine*>(object)->attributions;trace->entity=reinterpret_cast<Q::Word>(collider->Handle());}
// Isolated helper ONLY: register the real collision interface in this process's
// freshly loaded engine. No client/server/game process, remote writes or hooks.
struct CollisionBinding
{
    void** destination;void* original;
    CollisionBinding(std::uintptr_t engine,void* api):destination(reinterpret_cast<void**>(engine+0x6886b4)),original(*destination)
    {*destination=api;}
    bool Restore(){*destination=original;return *destination==original;}
    ~CollisionBinding(){Restore();}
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
    std::setvbuf(stdout,nullptr,_IONBF,0);CHECK(argc==2);
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);SetDllDirectoryW(argv[1]);
    wchar_t path[2048];swprintf_s(path,L"%s\\engine.dll",argv[1]);auto engineModule=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    CHECK(Loaded(engineModule,argv[1],L"engine.dll"));
    swprintf_s(path,L"%s\\vphysics.dll",argv[1]);auto physicsModule=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    CHECK(Loaded(physicsModule,argv[1],L"vphysics.dll"));
    CHECK(Loaded(GetModuleHandleW(L"tier0.dll"),argv[1],L"tier0.dll"));
    CHECK(Loaded(GetModuleHandleW(L"vstdlib.dll"),argv[1],L"vstdlib.dll"));
    CHECK(!GetModuleHandleW(L"client.dll")&&!GetModuleHandleW(L"server.dll"));
    auto factory=reinterpret_cast<void*(__cdecl*)(const char*,int*)>(GetProcAddress(physicsModule,"CreateInterface"));
    void* api=factory?factory("VPhysicsCollision007",nullptr):nullptr;B::Adapter native;
    CHECK(native.Bind(api,reinterpret_cast<std::uintptr_t>(physicsModule)));
    const auto base=reinterpret_cast<std::uintptr_t>(engineModule);CollisionBinding binding(base,api);
    void* table[28]{};table[26]=reinterpret_cast<void*>(&Attribute);Engine engine{table};
    N::Adapter adapter({&engine,reinterpret_cast<void*>(&BoxTest::Enumerate),reinterpret_cast<void*>(base+0x179ff0),reinterpret_cast<void*>(base+0x178d70)});
    const std::vector<G::Piece> pieces{G::Box({-5,-7,-11},{12,13,17}),G::Box({23,-4,-6},{35,10,8})};
    void* original=nullptr;CHECK(native.Build(pieces,original));unsigned built=1,released=0,queries=0,hits=0,overlaps=0,misses=0,differences=0;
    unsigned refused=0;
    double maxFraction=0,maxPosition=0,maxNormal=0,maxDistance=0,maxLeft=0;unsigned poseIndex=0,fieldDifferences=0;
    for(G::V sourceAngles:std::array<G::V,4>{{{0,0,0},{17,31,22},{0,90,0},{90,0,0}}})
    for(G::V linkAngles:std::array<G::V,3>{{{0,0,0},{23,-37,14},{0,90,0}}})
    {
        PhysicsTest::Collider collider;collider.body.shape=original;collider.angles={float(sourceAngles.x),float(sourceAngles.y),float(sourceAngles.z)};
        const G::V sourceOrigin{collider.origin.x,collider.origin.y,collider.origin.z};const auto link=BoxTest::Pose(linkAngles);
        // Independent control: sequentially bake the original convex vertices,
        // without production Compose/Euler extraction or a transformed proxy.
        auto transformed=pieces;for(auto& p:transformed){CHECK(G::Transform(p,G::Rotation(sourceAngles),sourceOrigin)==G::Result::Ok);
            CHECK(G::Transform(p,link.rotation,link.origin)==G::Result::Ok);}
        void* baked=nullptr;CHECK(native.Build(transformed,baked));++built;
        const auto center=G::Add(G::Apply(link.rotation,G::Add(G::Apply(G::Rotation(sourceAngles),{3.5,3,3}),sourceOrigin)),link.origin);
        for(int rootFlags:{0,0x100})
        for(G::V extent:std::array<G::V,4>{{{0,0,0},{2,3,4},{16,16,36},{.0002,.0004,.0006}}})
        {
            collider.flags=rootFlags;std::vector<Q::Ray> rays;
            for(G::V axis:std::array<G::V,3>{{{1,0,0},{0,1,0},{0,0,1}}})
            {
                rays.push_back(Ray(G::Add(center,G::Scale(axis,-128)),G::Add(center,G::Scale(axis,128)),extent));
                rays.push_back(Ray(G::Add(center,G::Scale(axis,128)),G::Add(center,G::Scale(axis,-128)),extent));
                rays.push_back(Ray(center,G::Add(center,G::Scale(axis,128)),extent));
            }
            rays.push_back(Ray(center,center,extent));rays.push_back(Ray(G::Add(center,{400,0,0}),G::Add(center,{400,100,0}),extent));
            for(unsigned i=0;i<rays.size();++i)
            {
                const auto& ray=rays[i];const auto saved=ray;D::Hit result;Q::Trace control;
                const bool ok=adapter.ClipTransformedPhysical(ray,0x0200400b,&collider,link,result);
                if(ray.isRay&&G::Dot(extent,extent)>0){
                    CHECK(!ok&&!adapter.Faulted()&&!std::memcmp(&ray,&saved,sizeof(ray)));
                    CHECK(std::strstr(adapter.Reason(),"volume-unavailable"));++refused;continue;
                }
                if(!ok)std::printf("Adapter refused pose=%u case=%u extents=%.0f/%.0f/%.0f reason=%s\n",poseIndex,i,extent.x,extent.y,extent.z,adapter.Reason());
                CHECK(ok&&!adapter.Faulted()&&!std::memcmp(&ray,&saved,sizeof(ray)));
                CHECK(native.Query(ray,baked,{}, {},control));++queries;
                const auto& actual=result.trace;const bool hit=Hit(actual);if(hit){++hits;if(actual.startsolid)++overlaps;}else ++misses;
                const double fraction=std::fabs(double(actual.fraction)-control.fraction);maxFraction=std::max(maxFraction,fraction);
                const bool same=hit==Hit(control)&&actual.startsolid==control.startsolid&&actual.allsolid==control.allsolid&&fraction<=.001;
                if(!same){++differences;if(differences<=16)std::printf("Mismatch pose=%u case=%u hull=%.0f/%.0f/%.0f actual=%.9g/%u/%u baked=%.9g/%u/%u\n",
                    poseIndex,i,extent.x,extent.y,extent.z,actual.fraction,actual.startsolid,actual.allsolid,control.fraction,control.startsolid,control.allsolid);}
                double position=0,normal=0;for(unsigned axis=0;axis<3;++axis){position=std::max(position,std::fabs(double(actual.start[axis])-control.start[axis]));
                    position=std::max(position,std::fabs(double(actual.end[axis])-control.end[axis]));normal=std::max(normal,std::fabs(double(actual.normal[axis])-control.normal[axis]));}
                const double distance=std::fabs(double(actual.distance)-control.distance),left=std::fabs(double(actual.left)-control.left);
                maxPosition=std::max(maxPosition,position);maxNormal=std::max(maxNormal,normal);maxDistance=std::max(maxDistance,distance);maxLeft=std::max(maxLeft,left);
                if(position>.001||normal>.001||distance>.001||left>1e-5||actual.contents!=control.contents){++fieldDifferences;
                    if(fieldDifferences<=16)std::printf("Fields pose=%u case=%u hull=%.0f/%.0f/%.0f position=%.9g normal=%.9g distance=%.9g left=%.9g contents=%u/%u\n",
                        poseIndex,i,extent.x,extent.y,extent.z,position,normal,distance,left,actual.contents,control.contents);}
                CHECK(collider.body.shape==original);
                if(hit)CHECK(actual.entity==reinterpret_cast<Q::Word>(collider.handle)&&!result.surfaceName.empty());
            }
        }
        CHECK(native.Release(baked));++released;++poseIndex;
    }
    CHECK(native.Release(original));++released;
    std::printf("PortalDynamicPhysics native: %u transformed/%u baked controls, %u hits including %u overlaps, %u misses; differences=%u max fraction difference=%.9g; models=%u/%u.\n",
        queries,queries,hits,overlaps,misses,differences,maxFraction,built,released);
    std::printf("Trace fields: differences=%u max position=%.9g normal=%.9g distance=%.9g left=%.9g.\n",fieldDifferences,maxPosition,maxNormal,maxDistance,maxLeft);
    CHECK(!differences&&!fieldDifferences&&built==released&&!native.poisoned);
    CHECK(refused==264&&binding.Restore());std::printf("Owned collision global restored=1; root ordinary controls=396; tiny requests unavailable=264.\n");
}
