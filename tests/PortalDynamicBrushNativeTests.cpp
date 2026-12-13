#define NOMINMAX
#include "fixtures/PortalCollisionBrushFixture.h"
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
// Isolated helper only: restore all map/interface globals before exit.
struct Binding
{
    std::uintptr_t at;std::vector<unsigned char> saved;
    Binding(std::uintptr_t address,const void* data,unsigned bytes):at(address),saved(bytes)
    {std::memcpy(saved.data(),reinterpret_cast<void*>(at),bytes);std::memcpy(reinterpret_cast<void*>(at),data,bytes);}
    bool Restore(){std::memcpy(reinterpret_cast<void*>(at),saved.data(),saved.size());return !std::memcmp(reinterpret_cast<void*>(at),saved.data(),saved.size());}
    ~Binding(){Restore();}
};
struct Physics
{
    void* slots[37]{};struct View{void** table;Physics* owner;}view{slots,this};
    void* real=nullptr;BrushTest::Map* map=nullptr;unsigned legacy=0,modern=0;
    Physics(){slots[36]=reinterpret_cast<void*>(&Old);slots[32]=reinterpret_cast<void*>(&Second);}
    using Trace=void(__thiscall*)(void*,const Q::Ray&,Q::Word,void*,void*,const Q::Vec&,const Q::Vec&,Q::Trace*);
    void Forward(const Q::Ray& ray,Q::Word mask,void* info,void* shape,const Q::Vec& origin,const Q::Vec& angles,Q::Trace* out)
    {auto** table=*static_cast<void***>(real);reinterpret_cast<Trace>(table[36])(real,ray,mask,info,shape,origin,angles,out);}
    static void __fastcall Old(void* object,void*,const Q::Ray& ray,Q::Word mask,void* info,void* shape,const Q::Vec& origin,const Q::Vec& angles,Q::Trace* out)
    {auto& s=*static_cast<View*>(object)->owner;++s.legacy;s.Forward(ray,mask,info,shape,origin,angles,out);}
    // Only engine dispatch is real here. Owned opaque Physics2 entries map to
    // VPhysics1 test models, so this is NOT Physics2 geometry validation.
    static void __fastcall Second(void* object,void*,const Q::Ray& ray,Q::Word mask,void* info,void* entry,const Q::Vec& origin,const Q::Vec& angles,Q::Trace* out)
    {auto& s=*static_cast<View*>(object)->owner;++s.modern;
        const auto offset=static_cast<unsigned char*>(entry)-s.map->modern.data();assert(offset==0||offset==0x44);
        s.Forward(ray,mask,info,s.map->solids[offset/0x44],origin,angles,out);}
};
static Q::Ray Ray(G::V a,G::V b,G::V extent)
{
    Q::Ray ray;const auto delta=G::Add(b,G::Scale(a,-1));
    for(unsigned i=0;i<3;++i){ray.start[i]=float(a[i]);ray.delta[i]=float(delta[i]);ray.extents[i]=float(extent[i]);ray.offset[i]=float(-extent[i]);}
    ray.isRay=G::Dot(extent,extent)<1e-12;ray.swept=G::Dot(delta,delta)>0;return ray;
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
    const auto base=reinterpret_cast<std::uintptr_t>(engineModule);BrushTest::Map map;Physics physics;physics.real=api;physics.map=&map;
    void* physicsObject=&physics.view;void* noSupport=nullptr;
    Binding collision(base+0x6886b4,&physicsObject,4),supportBinding(base+0x6e098c,&noSupport,4),
        rootBinding(base+0x6883b0,map.image.data()+0x6883b0,4),modelsBinding(base+0x688464,map.image.data()+0x688464,12),
        brushesBinding(base+0x688470,map.image.data()+0x688470,12),modernBinding(base+0x688618,map.image.data()+0x688618,12);
    map.brushes[0]=1;map.brushes[2]=8;map.brushes[4]=0x80000000;
    struct Info{void* table;void* bsp;}info{reinterpret_cast<void*>(base+0x3874ec),reinterpret_cast<void*>(base+0x6883b0)};
    auto contents=reinterpret_cast<Q::Word(__thiscall*)(void*,int)>(base+0x178040);
    CHECK(contents(&info,0)==1&&contents(&info,1)==8&&contents(&info,2)==0x80000000);
    BrushTest::Map::Put(map.Model(1)+0x28,std::uint16_t(1));
    BrushTest::Map::Put(map.Model(2)+0x28,std::uint16_t(1));BrushTest::Map::Put(map.Model(2)+0x2c,&map.solids[1]);
    void* table[28]{};table[26]=reinterpret_cast<void*>(&Attribute);Engine engine{table};
    N::Adapter adapter({&engine,reinterpret_cast<void*>(&BoxTest::Enumerate),reinterpret_cast<void*>(base+0x179ff0),reinterpret_cast<void*>(base+0x178d70)});
    const std::vector<G::Piece> pieces{G::Box({-5,-7,-11},{12,13,17}),G::Box({23,-4,-6},{35,10,8})};
    void* original=nullptr;CHECK(native.Build(pieces,original));map.solids[0]=original;unsigned built=1,released=0,queries=0,hits=0,overlaps=0,misses=0,differences=0;
    double maxFraction=0,maxPosition=0,maxNormal=0,maxDistance=0,maxLeft=0;unsigned poseIndex=0,fieldDifferences=0;
    for(G::V sourceAngles:std::array<G::V,4>{{{0,0,0},{17,31,22},{0,90,0},{90,0,0}}})
    for(G::V linkAngles:std::array<G::V,3>{{{0,0,0},{23,-37,14},{0,90,0}}})
    {
        BrushTest::Collider collider;collider.angles={float(sourceAngles.x),float(sourceAngles.y),float(sourceAngles.z)};
        const G::V sourceOrigin{collider.origin.x,collider.origin.y,collider.origin.z};const auto link=BoxTest::Pose(linkAngles);
        // Independent control: sequentially bake the original convex vertices,
        // without production Compose/Euler extraction or a transformed proxy.
        auto transformed=pieces;for(auto& p:transformed){CHECK(G::Transform(p,G::Rotation(sourceAngles),sourceOrigin)==G::Result::Ok);
            CHECK(G::Transform(p,link.rotation,link.origin)==G::Result::Ok);}
        void* baked=nullptr;CHECK(native.Build(transformed,baked));++built;map.solids[1]=baked;
        BrushTest::Collider bakedCollider;bakedCollider.index=3;bakedCollider.origin={};bakedCollider.angles={};
        const auto center=G::Add(G::Apply(link.rotation,G::Add(G::Apply(G::Rotation(sourceAngles),{3.5,3,3}),sourceOrigin)),link.origin);
        for(int rootFlags:{0,0x100})
        for(G::V extent:std::array<G::V,3>{{{1,1,1},{2,3,4},{16,13,36}}})
        {
            collider.flags=rootFlags;std::vector<Q::Ray> rays;
            for(G::V axis:std::array<G::V,3>{{{1,0,0},{0,1,0},{0,0,1}}})
            {
                rays.push_back(Ray(G::Add(center,G::Scale(axis,-128)),G::Add(center,G::Scale(axis,128)),extent));
                rays.push_back(Ray(G::Add(center,G::Scale(axis,128)),G::Add(center,G::Scale(axis,-128)),extent));
                rays.push_back(Ray(center,G::Add(center,G::Scale(axis,128)),extent));
            }
            rays.push_back(Ray(center,center,extent));rays.push_back(Ray(G::Add(center,{400,0,0}),G::Add(center,{400,100,0}),extent));
            // Rays straddle the exact world-Y support of the first convex. The
            // independently baked control decides grazing/clear for each pose.
            G::V support{};double top=-1e30;
            for(const auto& vertex:transformed[0].vertices)if(vertex.y>top){top=vertex.y;support={vertex.x,vertex.y,vertex.z};}
            for(double gap:{-.01,.01}){const G::V at{support.x,support.y+extent.y+gap,support.z};
                rays.push_back(Ray(G::Add(at,{-128,0,0}),G::Add(at,{128,0,0}),extent));}
            for(unsigned i=0;i<rays.size();++i)
            {
                const auto& ray=rays[i];const auto saved=ray;D::Hit result;Q::Trace control;
                const bool ok=adapter.ClipTransformedBrush(ray,0x8000400b,&collider,link,base,map.memory,result);
                if(!ok)std::printf("Adapter refused pose=%u case=%u extents=%.0f/%.0f/%.0f reason=%s\n",poseIndex,i,extent.x,extent.y,extent.z,adapter.Reason());
                CHECK(ok&&!adapter.Faulted()&&!std::memcmp(&ray,&saved,sizeof(ray)));
                D::Hit direct;CHECK(adapter.Clip(ray,0x8000400b,&bakedCollider,direct));control=direct.trace;++queries;
                const auto& actual=result.trace;const bool hit=Hit(actual);if(hit){++hits;if(actual.startsolid)++overlaps;}else ++misses;
                const double fraction=std::fabs(double(actual.fraction)-control.fraction);maxFraction=std::max(maxFraction,fraction);
                const bool same=hit==Hit(control)&&actual.startsolid==control.startsolid&&actual.allsolid==control.allsolid&&fraction<=.001;
                if(!same){++differences;if(differences<=16)std::printf("Mismatch pose=%u case=%u hull=%.0f/%.0f/%.0f actual=%.9g/%u/%u baked=%.9g/%u/%u\n",
                    poseIndex,i,extent.x,extent.y,extent.z,actual.fraction,actual.startsolid,actual.allsolid,control.fraction,control.startsolid,control.allsolid);}
                double position=0,normal=0;for(unsigned axis=0;axis<3;++axis){position=std::max(position,std::fabs(double(actual.start[axis])-control.start[axis]));
                    position=std::max(position,std::fabs(double(actual.end[axis])-control.end[axis]));normal=std::max(normal,std::fabs(double(actual.normal[axis])-control.normal[axis]));}
                const double distance=std::fabs(double(actual.distance)-control.distance),left=std::fabs(double(actual.left)-control.left);
                maxPosition=std::max(maxPosition,position);maxNormal=std::max(maxNormal,normal);maxDistance=std::max(maxDistance,distance);maxLeft=std::max(maxLeft,left);
                if(position>.001||normal>.001||distance>.001||left>1e-5||actual.contents!=control.contents
                    ||actual.planeMeta!=control.planeMeta||actual.disp!=control.disp||actual.surfaceProps!=control.surfaceProps
                    ||actual.surfaceFlags!=control.surfaceFlags||actual.hitgroup!=control.hitgroup||actual.physicsBone!=control.physicsBone
                    ||actual.hitbox!=control.hitbox||actual.entity!=control.entity||result.surfaceName!=direct.surfaceName){++fieldDifferences;
                    if(fieldDifferences<=16)std::printf("Fields pose=%u case=%u hull=%.0f/%.0f/%.0f position=%.9g normal=%.9g distance=%.9g left=%.9g contents=%u/%u\n",
                        poseIndex,i,extent.x,extent.y,extent.z,position,normal,distance,left,actual.contents,control.contents);}
                CHECK(map.solids[0]==original);
                if(hit)CHECK(actual.entity==reinterpret_cast<Q::Word>(collider.handle)&&!result.surfaceName.empty());
            }
        }
        CHECK(native.Release(baked));map.solids[1]=nullptr;++released;++poseIndex;
    }
    BrushTest::Collider ordinary;ordinary.flags=0x100;ordinary.origin={};ordinary.angles={};G::Pose identity;
    const auto checkRay=Ray({-30,0,0},{50,0,0},{2,3,4});D::Hit extra;unsigned maskCases=0,dispatchCases=0;
    for(Q::Word content:std::array<Q::Word,3>{{1,8,0x80000000}}){map.brushes[0]=content;
        CHECK(adapter.ClipTransformedBrush(checkRay,content,&ordinary,identity,base,map.memory,extra)&&Hit(extra.trace)&&extra.trace.contents==content);++maskCases;
        CHECK(adapter.ClipTransformedBrush(checkRay,0,&ordinary,identity,base,map.memory,extra)&&!Hit(extra.trace));++maskCases;
        CHECK(adapter.ClipTransformedBrush(checkRay,content|0x40000000,&ordinary,identity,base,map.memory,extra)&&Hit(extra.trace)&&extra.trace.contents==content);++maskCases;
        CHECK(adapter.ClipTransformedBrush(checkRay,0x40000000,&ordinary,identity,base,map.memory,extra)&&!Hit(extra.trace));++maskCases;}
    map.brushes[0]=1;BrushTest::Support support;void* supportObject=&support.view;
    {Binding second(base+0x6e098c,&supportObject,4);
        for(int level:{-1,0,3,4}){support.level=level;const auto old=physics.legacy,modern=physics.modern;
            CHECK(adapter.ClipTransformedBrush(checkRay,1,&ordinary,identity,base,map.memory,extra)&&Hit(extra.trace));
            CHECK(physics.legacy-old==unsigned(level<4)&&physics.modern-modern==unsigned(level>=4));++dispatchCases;}
        BrushTest::Map::Put(reinterpret_cast<std::uintptr_t>(map.modern.data())+2,std::uint16_t(0));
        const auto old=physics.legacy,modern=physics.modern;CHECK(!adapter.ClipTransformedBrush(checkRay,1,&ordinary,identity,base,map.memory,extra));
        CHECK(physics.legacy==old&&physics.modern==modern&&!adapter.Faulted());CHECK(second.Restore());}
    BrushTest::Map::Put(map.Model(1)+0x28,std::uint16_t(0));const auto old=physics.legacy;
    CHECK(!adapter.ClipTransformedBrush(checkRay,1,&ordinary,identity,base,map.memory,extra)&&physics.legacy==old&&!adapter.Faulted());
    std::printf("Brush callback indices=3; full trace mask cases=%u; controlled Physics2 selection cases=%u; absent resources refused before native trace=2.\n",maskCases,dispatchCases);
    CHECK(native.Release(original));++released;
    std::printf("PortalDynamicBrush native: %u transformed/%u baked controls, %u hits including %u overlaps, %u misses; differences=%u max fraction difference=%.9g; models=%u/%u.\n",
        queries,queries,hits,overlaps,misses,differences,maxFraction,built,released);
    std::printf("Trace fields: differences=%u max position=%.9g normal=%.9g distance=%.9g left=%.9g.\n",fieldDifferences,maxPosition,maxNormal,maxDistance,maxLeft);
    CHECK(!differences&&!fieldDifferences&&built==released&&!native.poisoned);
    CHECK(modernBinding.Restore()&&brushesBinding.Restore()&&modelsBinding.Restore()&&rootBinding.Restore()&&supportBinding.Restore()&&collision.Restore());
    std::printf("Owned engine globals restored=1; root physical controls=468.\n");
}
