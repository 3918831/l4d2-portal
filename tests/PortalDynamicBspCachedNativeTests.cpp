#define NOMINMAX
#include "fixtures/PortalCollisionBspFixture.h"
#include "../src/Portal/PortalBrushModelCache.h"
#include <cmath>
#include <cstdio>
#include <cwchar>
namespace N=PortalDynamicNative;namespace D=N::D;namespace Q=N::Q;namespace G=D::G;
namespace B=PortalBrushModelCache;namespace V=PortalBrushModelQuery;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
struct Binding
{
    void* at;std::vector<unsigned char> saved;
    Binding(std::uintptr_t p,const void* bytes,unsigned n):at(reinterpret_cast<void*>(p)),saved(n)
    {std::memcpy(saved.data(),at,n);std::memcpy(at,bytes,n);}
    bool Restore(){if(!at)return true;std::memcpy(at,saved.data(),saved.size());const bool same=!std::memcmp(at,saved.data(),saved.size());at=nullptr;return same;}
    ~Binding(){Restore();}
};
struct Engine{void** table;unsigned attributes=0;};
static void __fastcall Attribute(void* p,void*,BoxTest::Collider* c,Q::Trace* t)
{++static_cast<Engine*>(p)->attributes;t->entity=reinterpret_cast<Q::Word>(c->Handle());}
static bool Loaded(HMODULE m,const wchar_t* bin,const wchar_t* name)
{wchar_t path[2048],actual[2048];swprintf_s(path,L"%s\\%s",bin,name);return m&&GetModuleFileNameW(m,actual,2048)&&!_wcsicmp(path,actual);}
static bool Hit(const Q::Trace& t){return t.fraction<1||t.startsolid||t.allsolid;}
static Q::Ray Ray(G::V a,G::V b,G::V half,G::V offset={})
{Q::Ray r;for(unsigned i=0;i<3;++i){r.start[i]=float(a[i]);r.delta[i]=float(b[i]-a[i]);r.extents[i]=float(half[i]);r.offset[i]=float(offset[i]);}
 r.isRay=G::Dot(half,half)<1e-6;r.swept=G::Dot(G::Add(b,G::Scale(a,-1)),G::Add(b,G::Scale(a,-1)))!=0;return r;}
static bool Equal(const D::Hit& a,const D::Hit& b)
{
    const auto& x=a.trace;const auto& y=b.trace;
    if(x.startsolid!=y.startsolid||x.allsolid!=y.allsolid||x.contents!=y.contents||x.entity!=y.entity
        ||x.surfaceProps!=y.surfaceProps||x.surfaceFlags!=y.surfaceFlags||x.disp!=y.disp||a.surfaceName!=b.surfaceName
        ||std::fabs(x.fraction-y.fraction)>2e-6||std::fabs(x.left-y.left)>2e-6||std::fabs(x.distance-y.distance)>.0002)return false;
    for(unsigned i=0;i<3;++i)if(std::fabs(x.start[i]-y.start[i])>.0002||std::fabs(x.end[i]-y.end[i])>.0002||std::fabs(x.normal[i]-y.normal[i])>2e-6)return false;
    return true; // native planeMeta remains model-local; common-space value differs
}
int wmain(int argc,wchar_t** argv)
{
    std::setvbuf(stdout,nullptr,_IONBF,0);CHECK(argc==2);SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);SetDllDirectoryW(argv[1]);
    wchar_t path[2048];swprintf_s(path,L"%s\\engine.dll",argv[1]);auto module=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    CHECK(Loaded(module,argv[1],L"engine.dll")&&Loaded(GetModuleHandleW(L"tier0.dll"),argv[1],L"tier0.dll")&&Loaded(GetModuleHandleW(L"vstdlib.dll"),argv[1],L"vstdlib.dll"));
    CHECK(!GetModuleHandleW(L"client.dll")&&!GetModuleHandleW(L"server.dll"));
    const auto base=reinterpret_cast<std::uintptr_t>(module);BspTest::Map map;
    Binding tables(base+0x6883b0,map.image.data()+0x6883b0,0x280);
    void* slots[28]{};slots[26]=reinterpret_cast<void*>(&Attribute);Engine engine{slots};
    N::Adapter native({&engine,reinterpret_cast<void*>(&BoxTest::Enumerate),reinterpret_cast<void*>(base+0x179ff0),nullptr,reinterpret_cast<void*>(base+0x1777c0)});
    B::Cache cache;const auto live=[]{return true;};unsigned callbacks=0,attributed=0,generated=0;
    N::BrushValues values{[&](unsigned index,const G::Pose& pose,const Q::Ray& ray,Q::Word mask,V::Result& out){++callbacks;
        return cache.Query(map.memory,base,index,8,pose,ray,mask,live,out)==B::Status::Ready;},live};
    const std::array<std::pair<G::V,G::V>,9> paths{{
        {{-60,3,4},{70,3,4}},{{70,3,4},{-60,3,4}},{{2,-60,4},{2,70,4}},{{2,3,-70},{2,3,80}},
        {{2,3,4},{2,3,4}},{{2,3,4},{70,3,4}},{{29,3,2},{29,3,2}},{{-60,70,40},{70,70,40}},{{70,70,40},{70,70,40}}
    }};
    BrushTest::Collider source;source.solid=1;source.origin={};source.angles={};
    const auto first=Ray(paths[0].first,paths[0].second,{2,3,4});D::Hit held;held.trace.fraction=.875f;
    CHECK(!native.ClipTransformedBrush(first,9,&source,{},base,map.memory,held,values)&&held.trace.fraction==.875f&&cache.Pending()==1);
    CHECK(cache.PrepareNext(map.memory,live).status==B::Status::Ready);
    V::Model model;CHECK(V::Prepare(V::M::Capture(map.memory,base,2,8,live),model));
    unsigned direct=0,transport=0;
    // Independent frozen native BSP controls: unrotated complete hulls.
    for(G::V half:std::array<G::V,2>{{{2,3,4},{16,16,36}}})for(unsigned offset=0;offset<2;++offset)for(const auto& p:paths)
    {
        const auto ray=Ray(p.first,p.second,half,offset?G::V{3,-2,5}:G::V{});D::Hit a,b;
        CHECK(native.ClipTransformedBrush(ray,9,&source,{},base,map.memory,a,values)&&native.Clip(ray,9,&source,b));
        if(!Equal(a,b))std::printf("Direct difference pair=%u f=%g/%g left=%g/%g\n",direct,a.trace.fraction,b.trace.fraction,a.trace.left,b.trace.left);
        CHECK(Equal(a,b)&&a.bsp.adapted);++direct;
    }
    // Rotated/tiny controls verify native transport and attribution against the
    // SAME value algorithm. They are NOT another independent geometry oracle.
    for(G::V angles:std::array<G::V,3>{{{0,0,0},{17,31,22},{0,90,0}}})
    for(G::V linkAngles:std::array<G::V,3>{{{0,0,0},{23,-37,14},{0,90,0}}})
    {
        source.angles={float(angles.x),float(angles.y),float(angles.z)};source.origin={20,-30,40};
        G::Pose local;local.origin={20,-30,40};local.angles=angles;local.rotation=G::Rotation(angles);
        const auto link=BoxTest::Pose(linkAngles),composed=G::Compose(link,local);
        auto world=[&](G::V p){return G::Add(G::Apply(composed.rotation,p),composed.origin);};
        for(G::V half:std::array<G::V,3>{{{2,3,4},{16,16,36},{.0002,.0003,.0004}}})for(unsigned offset=0;offset<2;++offset)for(const auto& p:paths)
        {
            const auto ray=Ray(world(p.first),world(p.second),half,offset?G::V{3,-2,5}:G::V{});const auto original=ray;
            V::Result value;D::Hit got;CHECK(V::Query(model,composed,ray,9,value));
            CHECK(native.ClipTransformedBrush(ray,9,&source,link,base,map.memory,got,values));
            D::Hit expected{value.trace,value.surface.name};if(Hit(expected.trace))expected.trace.entity=reinterpret_cast<Q::Word>(source.handle);
            CHECK(Equal(got,expected)&&!std::memcmp(&original,&ray,sizeof(ray))&&got.bsp.adapted);
            CHECK(got.bsp.generatedSurface==value.generatedSurface&&got.bsp.contactBrush==value.contactBrush);
            if(Hit(got.trace))++attributed;if(got.bsp.generatedSurface)++generated;++transport;
        }
    }
    CHECK(!native.Faulted()&&cache.Pending()==0&&cache.PrepareNext(map.memory,live).status==B::Status::Idle);
    cache.Clear();CHECK(tables.Restore());
    std::printf("Cached BSP native: direct=%u transport=%u attributed=%u generated=%u callbacks=%u nativeAttributions=%u.\n",direct,transport,attributed,generated,callbacks,engine.attributes);
    std::puts("Owned BSP global binding restored and verified; one preparation, no product native models.");return 0;
}
