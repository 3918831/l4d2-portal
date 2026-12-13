#define NOMINMAX
#include "fixtures/PortalCollisionBspFixture.h"
#include "../src/Portal/PortalBrushModelSnapshot.h"
#include "../src/Portal/PortalConvexSweep.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
namespace N=PortalDynamicNative;namespace Q=N::Q;namespace D=N::D;namespace G=D::G;
namespace C=PortalConvexSweep;namespace M=PortalBrushModelSnapshot;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
struct Binding
{
    void* at;std::vector<unsigned char> saved;
    Binding(std::uintptr_t address,const void* bytes,unsigned count):at(reinterpret_cast<void*>(address)),saved(count)
    {std::memcpy(saved.data(),at,count);std::memcpy(at,bytes,count);}
    bool Restore(){if(!at)return true;std::memcpy(at,saved.data(),saved.size());const bool same=!std::memcmp(at,saved.data(),saved.size());at=nullptr;return same;}
    ~Binding(){Restore();}
};
struct Engine {void** table;unsigned attributes=0;};
static void __fastcall Attribute(void* object,void*,BoxTest::Collider* c,Q::Trace* trace)
{++static_cast<Engine*>(object)->attributes;trace->entity=reinterpret_cast<Q::Word>(c->Handle());}
static bool Loaded(HMODULE m,const wchar_t* bin,const wchar_t* name)
{wchar_t expected[2048],actual[2048];swprintf_s(expected,L"%s\\%s",bin,name);
    return m&&GetModuleFileNameW(m,actual,2048)&&!_wcsicmp(expected,actual);}
static Q::Ray Ray(G::V a,G::V b,G::V half,G::V offset={})
{
    Q::Ray r;double extents=0,delta=0;for(unsigned i=0;i<3;++i){r.start[i]=float(a[i]);r.delta[i]=float(b[i]-a[i]);
        r.extents[i]=float(half[i]);r.offset[i]=float(offset[i]);extents+=double(r.extents[i])*r.extents[i];delta+=double(r.delta[i])*r.delta[i];}
    r.isRay=extents<1e-6;r.swept=delta!=0;return r;
}
// Explicit SOURCE interpretation used only by this controlled test. The product
// kernel deliberately returns intervals rather than claiming finalized traces.
static Q::Trace Expected(const C::Result& r,const Q::Ray& ray,bool box)
{
    Q::Trace t;
    if(!ray.swept)
    {if(r.startInside){t.startsolid=t.allsolid=1;t.fraction=0;t.left=1;t.contents=1;}}
    else if(r.startInside)
    {
        t.startsolid=1;t.contents=1;
        if(box)
        {if(r.paddedLeave>=1){t.allsolid=1;t.fraction=0;}else if(r.paddedLeave>0)t.left=float(r.paddedLeave);}
        else
        {if(r.endInside){t.allsolid=1;t.fraction=0;t.left=1;}else if(r.brushLeave!=1&&r.brushLeave>0)t.left=float(r.brushLeave);}
    }
    else if(r.paddedIntersects&&r.paddedEnter<1&&(box?r.intersects:r.paddedEnter<r.brushLeave))
    {
        t.fraction=float(r.paddedEnter);t.contents=1;t.distance=float(r.contact.distance);
        for(unsigned i=0;i<3;++i)t.normal[i]=float(r.contact.normal[i]);
    }
    for(unsigned i=0;i<3;++i){const float start=ray.start[i]+ray.offset[i];
        t.start[i]=start+ray.delta[i]*t.left;t.end[i]=start+ray.delta[i]*t.fraction;}
    if(t.left==1){t.allsolid=t.startsolid=1;t.fraction=0;for(unsigned i=0;i<3;++i)t.end[i]=ray.start[i]+ray.offset[i];}
    return t;
}
int wmain(int argc,wchar_t** argv)
{
    std::setvbuf(stdout,nullptr,_IONBF,0);CHECK(argc==2);
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);SetDllDirectoryW(argv[1]);
    wchar_t path[2048];swprintf_s(path,L"%s\\engine.dll",argv[1]);auto module=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    CHECK(Loaded(module,argv[1],L"engine.dll")&&Loaded(GetModuleHandleW(L"tier0.dll"),argv[1],L"tier0.dll")
        &&Loaded(GetModuleHandleW(L"vstdlib.dll"),argv[1],L"vstdlib.dll"));
    CHECK(!GetModuleHandleW(L"client.dll")&&!GetModuleHandleW(L"server.dll"));
    const auto base=reinterpret_cast<std::uintptr_t>(module);BspTest::Map map;map.leaves[1].count=1;
    // cboxbrush_t contains VectorAligned bounds; its native SIMD loads require
    // 16-byte alignment. The old byte-array fixture was only used as metadata.
    alignas(16) std::array<unsigned char,48> alignedBox{};
    std::printf("Box fixture alignment: old=%u new=%u\n",unsigned(reinterpret_cast<std::uintptr_t>(map.box.data())%16),
        unsigned(reinterpret_cast<std::uintptr_t>(alignedBox.data())%16));
    map.Table(0x70,1,alignedBox.data(),1);
    Binding tables(base+0x6883b0,map.image.data()+0x6883b0,0x280);
    void* slots[28]{};slots[26]=reinterpret_cast<void*>(&Attribute);Engine engine{slots};
    N::Adapter adapter({&engine,reinterpret_cast<void*>(&BoxTest::Enumerate),reinterpret_cast<void*>(base+0x179ff0),
        nullptr,reinterpret_cast<void*>(base+0x1777c0)});
    BrushTest::Collider collider;collider.solid=1;collider.origin={};collider.angles={};
    const std::array<std::pair<G::V,G::V>,17> paths{{
        {{-60,3,4},{70,3,4}},{{70,3,4},{-60,3,4}},{{2,-60,4},{2,70,4}},{{2,70,4},{2,-60,4}},
        {{2,3,-70},{2,3,80}},{{2,3,80},{2,3,-70}},{{2,3,4},{2,3,4}},{{2,3,4},{70,3,4}},
        {{-60,70,40},{70,70,40}},{{70,70,40},{70,70,40}},{{-60,3,4},{2,3,4}},
        {{13.999,2,1},{14.999,2,1}},{{-8,15.001,1},{-6,17.001,1}},
        {{-60,16,1},{70,16,1}},{{-60,16.001,1},{70,16.001,1}},{{14,2,1},{14,2,1}},{{14,2,1},{15,2,1}}
    }};
    unsigned pairs=0,hits=0,overlaps=0,failures=0,metadataChecks=0;double maxFraction=0,maxLeft=0,maxPosition=0;
    for(bool box:{false,true})
    {
        if(box)
        {
            map.bspBrushes[0].count=0xffff;map.bspBrushes[0].first=0;
            const auto address=reinterpret_cast<std::uintptr_t>(alignedBox.data());
            const float low[]{-5,-7,-11},high[]{12,13,17};
            for(unsigned i=0;i<3;++i){map.Put(address+4*i,low[i]);map.Put(address+16+4*i,high[i]);}
            for(unsigned i=0;i<6;++i)map.Put(address+32+2*i,std::uint16_t(0));
        }
        auto snapshot=M::Capture(map.memory,base,2,7,[]{return true;});CHECK(snapshot.complete&&snapshot.brushes.size()==1);
        C::Shape shape;CHECK(C::Prepare(snapshot.brushes[0].piece.planes,shape));
        for(const auto& half:std::array<G::V,3>{{{0,0,0},{2,3,4},{16,16,36}}})
        for(unsigned offset=0;offset<2;++offset)for(const auto& points:paths)
        {
            const auto ray=Ray(points.first,points.second,half,offset?G::V{3,-2,5}:G::V{});const auto original=ray;
            C::Result geometry;CHECK(C::Sweep(shape,{},ray,geometry));const auto expected=Expected(geometry,ray,box);
            D::Hit actual;const bool clipped=adapter.Clip(ray,1,&collider,actual);
            if(!clipped)std::printf("Clip refusal pair=%u box=%u point=%u swept=%u reason=%s fault=%u start=(%.9g,%.9g,%.9g) half=(%.9g,%.9g,%.9g)\n",
                pairs+1,box,ray.isRay,ray.swept,adapter.Reason(),adapter.Faulted(),ray.start[0],ray.start[1],ray.start[2],ray.extents[0],ray.extents[1],ray.extents[2]);
            CHECK(clipped&&!adapter.Faulted()&&!std::memcmp(&original,&ray,sizeof(ray)));
            ++pairs;const auto& t=actual.trace;const bool hit=t.fraction<1||t.startsolid||t.allsolid;if(hit){++hits;if(t.startsolid)++overlaps;}
            const double df=std::fabs(double(t.fraction)-expected.fraction),dl=std::fabs(double(t.left)-expected.left);double dp=0;
            for(unsigned i=0;i<3;++i){dp=std::max(dp,std::fabs(double(t.start[i])-expected.start[i]));dp=std::max(dp,std::fabs(double(t.end[i])-expected.end[i]));}
            maxFraction=std::max(maxFraction,df);maxLeft=std::max(maxLeft,dl);maxPosition=std::max(maxPosition,dp);
            bool okay=t.startsolid==expected.startsolid&&t.allsolid==expected.allsolid&&t.contents==expected.contents&&df<2e-6&&dl<2e-6&&dp<.0002;
            if(t.fraction<1&&!t.startsolid)
            {
                for(unsigned i=0;i<3;++i)okay=okay&&std::fabs(double(t.normal[i])-expected.normal[i])<1e-6;
                okay=okay&&std::fabs(double(t.distance)-expected.distance)<1e-6;
                CHECK(actual.surfaceName=="bsp-first"&&t.surfaceProps==17&&t.surfaceFlags==0x41);++metadataChecks;
            }
            if(!okay){++failures;if(failures<=8)std::printf("Difference pair=%u box=%u swept=%u point=%u fraction=%.9g/%.9g left=%.9g/%.9g start=%u/%u all=%u/%u pos=%.9g\n",
                pairs,box,ray.swept,ray.isRay,t.fraction,expected.fraction,t.left,expected.left,t.startsolid,expected.startsolid,t.allsolid,expected.allsolid,dp);}
        }
    }
    // This intentional discrepancy remains a separate integration decision:
    // swept general BSP treats tiny point-flagged extents as zero; unswept and
    // compressed box branches retain those extents. The geometric kernel keeps
    // volume throughout. Never count this observed difference as a passing trace.
    map.bspBrushes[0].count=6;map.bspBrushes[0].first=0;C::Shape shape;CHECK(C::Prepare(G::Box({-5,-7,-11},{12,13,17}).planes,shape));
    auto tiny=Ray({12.00005,2,1},{12.10005,2,1},{.0001,.0001,.0001});CHECK(tiny.isRay);
    C::Result geometry;CHECK(C::Sweep(shape,{},tiny,geometry)&&geometry.startInside);D::Hit nativeTiny;
    CHECK(adapter.Clip(tiny,1,&collider,nativeTiny)&&!nativeTiny.trace.startsolid&&nativeTiny.trace.fraction==1);
    tiny.delta[0]=0;tiny.swept=0;CHECK(adapter.Clip(tiny,1,&collider,nativeTiny)&&nativeTiny.trace.startsolid&&nativeTiny.trace.allsolid);
    tiny.delta[0]=.1f;tiny.swept=1;map.bspBrushes[0].count=0xffff;
    CHECK(adapter.Clip(tiny,1,&collider,nativeTiny)&&nativeTiny.trace.startsolid&&!nativeTiny.trace.allsolid);

    // Source-driven, analytical multi-brush/leaf controls for the NEXT query
    // layer. These do not imply the interval kernel already implements a BSP.
    map.Set(0,{-5,-7,-11},{12,13,17});map.Set(1,{23,-4,-6},{35,10,8});
    map.leaves[1].count=2;unsigned composition=0;
    auto control=[&](const Q::Ray& ray,Q::Word mask,float fraction,float left,bool start,bool all,Q::Word contents)
    {
        D::Hit hit;if(!adapter.Clip(ray,mask,&collider,hit))return false;const auto& t=hit.trace;++composition;
        const bool okay=std::fabs(t.fraction-fraction)<2e-6&&std::fabs(t.left-left)<2e-6
            &&bool(t.startsolid)==start&&bool(t.allsolid)==all&&t.contents==contents;
        if(!okay)std::printf("Composition difference case=%u f=%.9g/%.9g left=%.9g/%.9g start=%u/%u all=%u/%u contents=%x/%x\n",
            composition,t.fraction,fraction,t.left,left,t.startsolid,start,t.allsolid,all,t.contents,contents);
        return okay;
    };
    auto chained=Ray({2,3,4},{50,3,4},{});
    CHECK(control(chained,9,20.96875f/48,9.96875f/48,true,false,8));
    map.Set(1,{10,-4,-6},{35,10,8});
    CHECK(control(chained,9,1,32.96875f/48,true,false,8));
    // Reversing source leaf order intentionally produces a different leftsolid.
    // Sorting independent hits or unioning intervals would erase this behavior.
    map.leafBrushes[0]=1;map.leafBrushes[1]=0;
    CHECK(control(chained,9,1,9.96875f/48,true,false,1));
    map.leafBrushes[0]=0;map.leafBrushes[1]=1;
    auto hull=Ray({2,3,4},{50,3,4},{.1,.1,.1});
    CHECK(control(hull,9,7.86875f/48,10.06875f/48,true,false,8));

    // Opaque/nodraw filtering exists in the swept brush-list path, not the
    // unswept CM_TestInLeaf path. Keep every original mask bit.
    map.leaves[1].count=1;map.bspBrushes[0].contents=0x80;map.surfaces[0].flags=0x80;
    auto through=Ray({-60,3,4},{70,3,4},{});
    CHECK(control(through,0x80,54.96875f/130,0,false,false,0x80));
    CHECK(control(through,0x2080,1,0,false,false,0));
    map.bspBrushes[0].contents=0x81;
    CHECK(control(through,0x2081,54.96875f/130,0,false,false,0x81));
    CHECK(control(through,0x2080,1,0,false,false,0));
    CHECK(control(Ray({2,3,4},{2,3,4},{}),0x2080,0,1,true,true,0x81));
    map.bspBrushes[0].contents=0x80000000u;
    CHECK(control(through,0x80000000u,54.96875f/130,0,false,false,0x80000000u));

    // Unswept leaf-solid fallback applies even to mask0 with no brush at all.
    map.leaves[1].count=0;map.leaves[2].count=0;map.leaves[1].contents=1;map.leaves[2].contents=0;
    map.Put(map.Model(1)+0x24,0);
    CHECK(control(Ray({40,3,4},{40,3,4},{}),0,0,1,true,true,0));
    CHECK(control(Ray({-40,3,4},{-40,3,4},{}),0,1,0,false,false,0));
    CHECK(control(Ray({12,3,4},{12,3,4},{}),0,1,0,false,false,0));
    CHECK(tables.Restore());std::puts("Owned BSP global binding restored and verified");
    std::printf("Convex/BSP axis-aligned controls: %u pairs hits=%u overlaps=%u failures=%u material=%u maxFraction=%.9g maxLeft=%.9g maxPosition=%.9g; tiny flag policy difference=1, unswept/box agreements=2.\n",
        pairs,hits,overlaps,failures,metadataChecks,maxFraction,maxLeft,maxPosition);
    std::printf("Native composition/mask/leaf controls: %u passed; not a product aggregation implementation.\n",composition);
    CHECK(failures==0);return 0;
}
