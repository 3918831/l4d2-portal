#define NOMINMAX
#include "fixtures/PortalCollisionBspFixture.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
namespace N=PortalDynamicNative;namespace D=N::D;namespace Q=N::Q;namespace G=D::G;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
struct Binding
{
    void* at;std::vector<unsigned char> saved;
    Binding(std::uintptr_t address,const void* bytes,unsigned count):at(reinterpret_cast<void*>(address)),saved(count)
    {std::memcpy(saved.data(),at,count);std::memcpy(at,bytes,count);}
    bool Restore(){if(!at)return true;std::memcpy(at,saved.data(),saved.size());
        const bool same=!std::memcmp(at,saved.data(),saved.size());at=nullptr;return same;}
    ~Binding(){Restore();}
};
struct Engine {void** table;unsigned attributes=0;};
static void __fastcall Attribute(void* object,void*,BoxTest::Collider* c,Q::Trace* trace)
{++static_cast<Engine*>(object)->attributes;trace->entity=reinterpret_cast<Q::Word>(c->Handle());}
struct Collider:BrushTest::Collider
{
    BoxTest::Matrix root;mutable unsigned roots=0;
    Collider(){root.rows[0][1]=-1;root.rows[1][0]=1;root.rows[2][2]=1;root.rows[0][3]=234;root.rows[1][3]=-95;}
    const BoxTest::Matrix* Root()const override{++roots;return &root;}
};
static bool Hit(const Q::Trace& t){return t.fraction<1||t.startsolid||t.allsolid;}
static bool Loaded(HMODULE m,const wchar_t* bin,const wchar_t* name)
{wchar_t path[2048],actual[2048];swprintf_s(path,L"%s\\%s",bin,name);return m&&GetModuleFileNameW(m,actual,2048)&&!_wcsicmp(path,actual);}
static Q::Ray Ray(G::V a,G::V b,G::V offset={})
{Q::Ray r;for(unsigned i=0;i<3;++i){r.start[i]=float(a[i]);r.delta[i]=float(b[i]-a[i]);r.offset[i]=float(offset[i]);}
    r.isRay=1;r.swept=G::Dot(G::Add(b,G::Scale(a,-1)),G::Add(b,G::Scale(a,-1)))>0;return r;}
int wmain(int argc,wchar_t** argv)
{
    std::setvbuf(stdout,nullptr,_IONBF,0);CHECK(argc==2);SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);SetDllDirectoryW(argv[1]);
    wchar_t path[2048];swprintf_s(path,L"%s\\engine.dll",argv[1]);auto module=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    CHECK(Loaded(module,argv[1],L"engine.dll")&&Loaded(GetModuleHandleW(L"tier0.dll"),argv[1],L"tier0.dll")
        &&Loaded(GetModuleHandleW(L"vstdlib.dll"),argv[1],L"vstdlib.dll"));
    CHECK(!GetModuleHandleW(L"client.dll")&&!GetModuleHandleW(L"server.dll"));
    const auto base=reinterpret_cast<std::uintptr_t>(module);BspTest::Map map;
    // Test-owned map tables only, in this isolated helper. Restore before exit.
    Binding tables(base+0x6883b0,map.image.data()+0x6883b0,0x280);
    void* slots[28]{};slots[26]=reinterpret_cast<void*>(&Attribute);Engine engine{slots};
    N::Adapter adapter({&engine,reinterpret_cast<void*>(&BoxTest::Enumerate),reinterpret_cast<void*>(base+0x179ff0),
        nullptr,reinterpret_cast<void*>(base+0x1777c0)});
    const std::array<std::pair<G::V,G::V>,14> paths{{
        {{-60,3,4},{70,3,4}},{{70,3,4},{-60,3,4}},{{2,-60,4},{2,70,4}},{{2,70,4},{2,-60,4}},
        {{2,3,-70},{2,3,80}},{{2,3,80},{2,3,-70}},{{2,3,4},{2,3,4}},{{2,3,4},{70,3,4}},
        {{29,3,2},{29,3,2}},{{-60,70,40},{70,70,40}},{{70,70,40},{70,70,40}},
        {{-60,-7.01,4},{70,-7.01,4}},{{-60,-6.99,4},{70,-6.99,4}},{{-60,3,4},{2,3,4}},
    }};
    unsigned pairs=0,hits=0,overlaps=0,misses=0,geometryFailures=0,fieldFailures=0,offsetFailures=0,zeroOffsetFailures=0;
    unsigned nativeRootCalls=0,nativeLocalPlaneFields=0,maskCases=0;double fractionDiff=0,positionDiff=0,normalDiff=0,leftDiff=0,worldDistanceDiff=0;
    for(G::V sourceAngles:std::array<G::V,4>{{{0,0,0},{17,31,22},{0,90,0},{90,0,0}}})
    for(G::V linkAngles:std::array<G::V,3>{{{0,0,0},{23,-37,14},{0,90,0}}})
    {
        Collider source;source.angles={float(sourceAngles.x),float(sourceAngles.y),float(sourceAngles.z)};
        const auto sourceRotation=G::Rotation(sourceAngles);const G::V sourceOrigin{source.origin.x,source.origin.y,source.origin.z};
        const auto link=BoxTest::Pose(linkAngles);
        auto world=[&](G::V p){return G::Add(G::Apply(link.rotation,G::Add(G::Apply(sourceRotation,p),sourceOrigin)),link.origin);};
        auto normal=[&](G::V p){return G::Apply(link.rotation,G::Apply(sourceRotation,p));};
        // Independent oracle: transform each original plane sequentially, not
        // through production Compose or its Euler reconstruction.
        for(unsigned i=0;i<12;++i){const auto& old=map.planes[i];auto& baked=map.planes[i+12];baked={};
            const auto ns=G::Apply(sourceRotation,{old.normal[0],old.normal[1],old.normal[2]});const auto nq=G::Apply(link.rotation,ns);
            const double distance=old.distance+G::Dot(ns,sourceOrigin)+G::Dot(nq,link.origin);baked.distance=float(distance);
            for(unsigned a=0;a<3;++a){baked.normal[a]=float(nq[a]);if(nq[a]<0)baked.signs|=static_cast<unsigned char>(1u<<a);}}
        Collider control;control.index=3;control.origin={};control.angles={};
        for(int solid:{1,6})for(int root:{0,0x100})for(unsigned offsetMode=0;offsetMode<2;++offsetMode)
        for(const auto& path:paths)
        {
            source.solid=control.solid=solid;source.flags=control.flags=root;
            const auto ray=Ray(world(path.first),world(path.second),offsetMode?G::V{3,-2,5}:G::V{});Q::Ray original=ray;D::Hit got,expected;
            CHECK(adapter.ClipTransformedBrush(ray,9,&source,link,base,map.memory,got));
            const auto roots=control.roots;CHECK(adapter.Clip(ray,9,&control,expected));
            CHECK(control.roots-roots==unsigned(root!=0)&&source.roots==0);nativeRootCalls+=control.roots-roots;
            CHECK(!std::memcmp(&ray,&original,sizeof(ray))&&!adapter.Faulted());++pairs;
            const auto& a=got.trace;const auto& b=expected.trace;
            if(Hit(a)){++hits;if(a.startsolid||a.allsolid)++overlaps;}else ++misses;
            bool geometry=Hit(a)==Hit(b)&&a.startsolid==b.startsolid&&a.allsolid==b.allsolid;
            const auto f=std::fabs(double(a.fraction)-b.fraction),left=std::fabs(double(a.left)-b.left);
            fractionDiff=std::max(fractionDiff,f);leftDiff=std::max(leftDiff,left);geometry=geometry&&f<.00003&&left<.00003;
            double position=0,n=0;for(unsigned axis=0;axis<3;++axis){position=std::max(position,std::fabs(double(a.start[axis])-b.start[axis]));
                position=std::max(position,std::fabs(double(a.end[axis])-b.end[axis]));n=std::max(n,std::fabs(double(a.normal[axis])-b.normal[axis]));}
            positionDiff=std::max(positionDiff,position);normalDiff=std::max(normalDiff,n);geometry=geometry&&position<.003&&n<.00003;
            const double norm=double(a.normal[0])*a.normal[0]+double(a.normal[1])*a.normal[1]+double(a.normal[2])*a.normal[2];
            bool planeFields=true;
            if(norm>.5)
            {
                bool found=false;
                for(unsigned i=0;i<12;++i){const auto& p=map.planes[i];const auto nq=normal({p.normal[0],p.normal[1],p.normal[2]});
                    const auto d=G::Add(nq,{-a.normal[0],-a.normal[1],-a.normal[2]});
                    if(G::Dot(d,d)<1e-8&&std::fabs(double(p.distance)-a.distance)<.00001){
                        Q::Word meta=0;std::memcpy(&meta,&p.type,4);if(meta==a.planeMeta)found=true;}}
                planeFields=found;if(found)++nativeLocalPlaneFields;
                const auto translation=world({});const auto actualDistance=a.distance+G::Dot({a.normal[0],a.normal[1],a.normal[2]},translation);
                const auto distance=std::fabs(actualDistance-b.distance);worldDistanceDiff=std::max(worldDistanceDiff,distance);
                geometry=geometry&&distance<.003;
            }
            else planeFields=a.distance==b.distance&&a.planeMeta==b.planeMeta;
            const bool fields=planeFields&&a.contents==b.contents&&a.disp==b.disp&&a.surfaceProps==b.surfaceProps
                &&a.surfaceFlags==b.surfaceFlags&&a.hitgroup==b.hitgroup&&a.physicsBone==b.physicsBone
                &&a.entity==b.entity&&a.hitbox==b.hitbox&&got.surfaceName==expected.surfaceName;
            if(!geometry){++geometryFailures;if(offsetMode)++offsetFailures;else ++zeroOffsetFailures;
                if(geometryFailures<=4)std::printf("Geometry difference pair=%u offset=%u fraction=%.9g/%.9g startsolid=%u/%u pos=%.9g normal=%.9g\n",
                    pairs,offsetMode,a.fraction,b.fraction,a.startsolid,b.startsolid,position,n);}
            if(!fields)++fieldFailures;
        }
        source.solid=1;source.flags=0;control.solid=1;control.flags=0;
        const auto ray=Ray(world({-60,3,4}),world({70,3,4}));
        for(Q::Word mask:{1u,8u,0u,0x40000009u,0x80000000u}){D::Hit a,b;
            CHECK(adapter.ClipTransformedBrush(ray,mask,&source,link,base,map.memory,a)&&adapter.Clip(ray,mask,&control,b));
            CHECK(Hit(a.trace)==Hit(b.trace)&&a.trace.contents==b.trace.contents&&a.surfaceName==b.surfaceName
                &&std::fabs(a.trace.fraction-b.trace.fraction)<.00003);
            if(mask==1)CHECK(a.trace.contents==1&&a.trace.surfaceProps==17);
            if(mask==8)CHECK(a.trace.contents==8&&a.trace.surfaceProps==23);
            if(!mask||mask==0x80000000)CHECK(!Hit(a.trace));++maskCases;}
    }
    std::printf("BSP native: %u transformed/%u independently baked controls; hits=%u overlaps=%u misses=%u; geometry=%u fields=%u; offset failures=%u zero-offset failures=%u.\n",
        pairs,pairs,hits,overlaps,misses,geometryFailures,fieldFailures,offsetFailures,zeroOffsetFailures);
    std::printf("Max fraction=%.9g position=%.9g normal=%.9g left=%.9g worldPlaneDistance=%.9g; native model-plane fields=%u root controls=%u mixed-contents mask cases=%u.\n",
        fractionDiff,positionDiff,normalDiff,leftDiff,worldDistanceDiff,nativeLocalPlaneFields,nativeRootCalls,maskCases);
    CHECK(!geometryFailures&&!fieldFailures&&!adapter.Faulted());CHECK(tables.Restore());
    std::printf("Owned BSP global binding restored and verified; no product physics models allocated.\n");return 0;
}
