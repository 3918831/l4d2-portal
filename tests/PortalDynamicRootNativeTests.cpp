#define NOMINMAX
#include "fixtures/PortalCollisionBspFixture.h"
#include "../src/Portal/PortalBrushModelCache.h"
#include <cmath>
#include <algorithm>
#include <limits>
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
struct Interval {bool hit=true,inside=true,all=false;double enter=0,leave=1;};
// Independent swept convex-box oracle: project the eight transformed corners
// on both boxes' face axes and all edge-cross-edge axes. It deliberately does
// not duplicate the engine's local-space plane construction or float tolerance.
static Interval Oracle(const std::array<G::V,8>& corners,const G::M& rotation,const Q::Ray& ray)
{
    const G::V world[3]{{1,0,0},{0,1,0},{0,0,1}};
    std::vector<G::V> axes(world,world+3);G::V local[3];
    for(unsigned i=0;i<3;++i){local[i]=G::Apply(rotation,world[i]);axes.push_back(local[i]);}
    for(auto a:world)for(auto b:local)axes.push_back(G::Cross(a,b));
    const G::V start{ray.start[0],ray.start[1],ray.start[2]},delta{ray.delta[0],ray.delta[1],ray.delta[2]};
    Interval result;bool endInside=true;
    for(auto axis:axes)
    {
        if(G::Dot(axis,axis)<1e-14)continue;
        double low=std::numeric_limits<double>::max(),high=-low;
        for(auto p:corners){const double d=G::Dot(p,axis);low=std::min(low,d);high=std::max(high,d);}
        double padding=0;for(unsigned i=0;i<3;++i)padding+=std::fabs(axis[i])*ray.extents[i];low-=padding;high+=padding;
        const double s=G::Dot(start,axis),d=G::Dot(delta,axis);
        result.inside=result.inside&&(s>=low-1e-6&&s<=high+1e-6);endInside=endInside&&(s+d>=low-1e-6&&s+d<=high+1e-6);
        if(std::fabs(d)<1e-10){if(s<low||s>high)result.hit=false;continue;}
        double a=(low-s)/d,b=(high-s)/d;if(a>b)std::swap(a,b);
        result.enter=std::max(result.enter,a);result.leave=std::min(result.leave,b);
    }
    result.hit=result.hit&&result.enter<=result.leave&&result.leave>=0&&result.enter<=1;
    result.all=result.inside&&endInside;return result;
}
static bool Hull(void* fn,const Q::Ray& ray,const BoxTest::Matrix& pose,const Q::Vec& low,const Q::Vec& high,float tolerance,Q::Trace& trace)
{
    // Frozen10157930 prologue: EBX+8/c/10/14/18/1c are these six
    // arguments; plain RET confirms caller cleanup. Diagnostic helper only.
    using Call=void(__cdecl*)(const Q::Ray&,const BoxTest::Matrix&,const Q::Vec&,const Q::Vec&,float,Q::Trace*);
    __try{reinterpret_cast<Call>(fn)(ray,pose,low,high,tolerance,&trace);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}

struct RootBox:BoxTest::Collider
{
    BoxTest::Matrix root{};mutable unsigned roots=0;
    RootBox(){flags=0x100;low={-5,2,-3};high={9,31,12};}
    void Set(G::V a){const auto r=G::Rotation(a);for(unsigned i=0;i<3;++i){for(unsigned j=0;j<3;++j)root.rows[i][j]=float(r.row[i][j]);root.rows[i][3]=float(100*(i+1));}}
    const BoxTest::Matrix* Root()const override{++roots;return &root;}
};
struct RootBrush:BrushTest::Collider
{
    BoxTest::Matrix root{};mutable unsigned roots=0;
    RootBrush(){const auto r=G::Rotation({17,31,22});for(unsigned i=0;i<3;++i){for(unsigned j=0;j<3;++j)root.rows[i][j]=float(r.row[i][j]);root.rows[i][3]=float(100*(i+1));}}
    const BoxTest::Matrix* Root()const override{++roots;return &root;}
};
static int RootBoxes(N::Adapter& native,std::uintptr_t base)
{
    unsigned cases=0,controls=0,hits=0,overlaps=0,misses=0,rawDifferences=0,rawRoot=0,obbPairs=0,ignoredPoint=0,tinyControls=0,tinyDifferences=0;
    double maxError=0;
    for(G::V rootAngles:std::array<G::V,5>{{{0,0,0},{0,90,0},{90,0,0},{31,77,-23},{-90,43,51}}})
    for(G::V linkAngles:std::array<G::V,3>{{{0,0,0},{27,-35,61},{90,12,0}}})
    for(G::V half:std::array<G::V,4>{{{0,0,0},{.0002,.0003,.0004},{2,3,4},{16,13,36}}})
    {
        RootBox source;source.Set(rootAngles);G::Pose link;link.angles=linkAngles;link.rotation=G::Rotation(linkAngles);
        const bool identityLink=G::Dot(linkAngles,linkAngles)==0;if(!identityLink)link.origin={100,-200,300};
        const bool rootHull=G::Dot(half,half)>=1e-6;
        auto local=[&](G::V v){if(!rootHull)return v;G::V r;for(unsigned i=0;i<3;++i)r[i]=source.root.rows[i][0]*v.x+source.root.rows[i][1]*v.y+source.root.rows[i][2]*v.z;return r;};
        auto world=[&](G::V v){return G::Add(G::Apply(link.rotation,G::Add(local(v),{source.origin.x,source.origin.y,source.origin.z})),link.origin);};
        std::array<G::V,8> corners;G::V center;
        for(unsigned i=0;i<8;++i){corners[i]=world({i&1?source.high.x:source.low.x,i&2?source.high.y:source.low.y,i&4?source.high.z:source.low.z});center=G::Add(center,corners[i]);}
        center=G::Scale(center,.125);G::M rotation;BoxTest::Matrix matrix;
        for(unsigned j=0;j<3;++j){G::V e;e[j]=1;const auto axis=G::Apply(link.rotation,local(e));for(unsigned i=0;i<3;++i)rotation.row[i][j]=axis[i];}
        for(unsigned i=0;i<3;++i){for(unsigned j=0;j<3;++j)matrix.rows[i][j]=float(rotation.row[i][j]);matrix.rows[i][3]=float(center[i]);}
        std::vector<Q::Ray> rays;
        for(unsigned i=0;i<3;++i){G::V shift;shift[i]=180;rays.push_back(Ray(G::Add(center,shift),G::Add(center,G::Scale(shift,-1)),half,{3,-2,5}));
            rays.push_back(Ray(G::Add(center,G::Scale(shift,-1)),G::Add(center,shift),half,{3,-2,5}));}
        rays.push_back(Ray(center,center,half,{3,-2,5}));rays.push_back(Ray(center,G::Add(center,{180,23,-37}),half,{3,-2,5}));
        rays.push_back(Ray(G::Add(center,{200,200,200}),G::Add(center,{-200,200,200}),half,{3,-2,5}));
        for(const auto& ray:rays)
        {
            const auto saved=ray;const auto oldRoots=source.roots;D::Hit value;
            CHECK(native.ClipTransformedBox(ray,0x8000400b,&source,link,value));++cases;
            CHECK(value.rootBox==rootHull&&source.roots-oldRoots==(rootHull?2u:0u)&&!std::memcmp(&saved,&ray,sizeof(ray)));
            const auto expected=Oracle(corners,rotation,ray);const auto& t=value.trace;
            CHECK(Hit(t)==expected.hit&&bool(t.startsolid)==expected.inside&&bool(t.allsolid)==expected.all);
            if(Hit(t)){++hits;if(t.startsolid)++overlaps;else{const double error=std::fabs(t.fraction-expected.enter);maxError=std::max(maxError,error);CHECK(error<.002);}
                CHECK(t.entity==reinterpret_cast<Q::Word>(source.handle)&&t.contents==1&&!value.surfaceName.empty());}else ++misses;
            Q::Trace direct;auto controlRay=ray;
            if(ray.isRay&&G::Dot(half,half)>0)
            {
                Q::Trace originalTiny;CHECK(Hull(reinterpret_cast<void*>(base+0x157930),ray,matrix,{-7,-14.5f,-7.5f},{7,14.5f,7.5f},0,originalTiny));
                auto point=ray;for(unsigned i=0;i<3;++i)point.extents[i]=0;const auto pointExpected=Oracle(corners,rotation,point);
                CHECK(Hit(originalTiny)==pointExpected.hit&&bool(originalTiny.startsolid)==pointExpected.inside&&bool(originalTiny.allsolid)==pointExpected.all);
                if(Hit(originalTiny)&&!originalTiny.startsolid)CHECK(std::fabs(originalTiny.fraction-pointExpected.enter)<2e-6);
                if(Hit(originalTiny)&&!originalTiny.startsolid&&std::fabs(originalTiny.fraction-expected.enter)>2e-6)++tinyDifferences;
                // Explicit single-variable diagnostic, never a product ray edit:
                // native157930 dispatches tiny isRay through its zero-volume path.
                controlRay.isRay=0;++tinyControls;
            }
            CHECK(Hull(reinterpret_cast<void*>(base+0x157930),controlRay,matrix,{-7,-14.5f,-7.5f},{7,14.5f,7.5f},0,direct));++controls;
            CHECK(Hit(direct)==expected.hit&&bool(direct.startsolid)==expected.inside&&bool(direct.allsolid)==expected.all);
            if(Hit(direct)&&!direct.startsolid)CHECK(std::fabs(direct.fraction-expected.enter)<2e-6);
            if(identityLink)
            {
                D::Hit raw;CHECK(native.Clip(ray,0x8000400b,&source,raw));++rawRoot;
                if(!rootHull){CHECK(Equal(value,raw));++ignoredPoint;}
                else if(Hit(raw.trace)!=Hit(t)||raw.trace.startsolid!=t.startsolid||raw.trace.allsolid!=t.allsolid||std::fabs(raw.trace.fraction-t.fraction)>2e-5)++rawDifferences;
                // OBB itself ignores root frame; original native implementation
                // remains a controlled dispatch comparison, not geometry truth.
                source.solid=3;D::Hit rooted,plain;CHECK(native.Clip(ray,1,&source,rooted));source.flags=0;
                CHECK(native.Clip(ray,1,&source,plain)&&Equal(rooted,plain));++obbPairs;source.flags=0x100;source.solid=2;
            }
        }
    }
    CHECK(rawDifferences>0&&tinyControls==135&&tinyDifferences>0&&!native.Faulted());
    std::printf("Tiny native controls=%u rawPointDifferences=%u; forced hull is diagnostic only.\n",tinyControls,tinyDifferences);
    std::printf("Root Box: cases=%u zeroNativeControls=%u hits=%u overlaps=%u misses=%u maxSATError=%.9g; rawRoot=%u originalHullDifferences=%u pointTinyEqual=%u OBBrootPairs=%u.\n",cases,controls,hits,overlaps,misses,maxError,rawRoot,rawDifferences,ignoredPoint,obbPairs);
    return 0;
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
    CHECK(!RootBoxes(native,base));
    B::Cache cache;const auto live=[]{return true;};unsigned callbacks=0,attributed=0,generated=0;
    N::BrushValues values{[&](unsigned index,const G::Pose& pose,const Q::Ray& ray,Q::Word mask,V::Result& out){++callbacks;
        return cache.Query(map.memory,base,index,8,pose,ray,mask,live,out)==B::Status::Ready;},live};
    const std::array<std::pair<G::V,G::V>,9> paths{{
        {{-60,3,4},{70,3,4}},{{70,3,4},{-60,3,4}},{{2,-60,4},{2,70,4}},{{2,3,-70},{2,3,80}},
        {{2,3,4},{2,3,4}},{{2,3,4},{70,3,4}},{{29,3,2},{29,3,2}},{{-60,70,40},{70,70,40}},{{70,70,40},{70,70,40}}
    }};
    RootBrush source;source.solid=1;source.origin={};source.angles={};
    const auto first=Ray(paths[0].first,paths[0].second,{2,3,4});D::Hit held;held.trace.fraction=.875f;
    CHECK(!native.ClipTransformedBrush(first,9,&source,{},base,map.memory,held,values)&&held.trace.fraction==.875f&&cache.Pending()==1);
    CHECK(cache.PrepareNext(map.memory,live).status==B::Status::Ready);
    V::Model model;CHECK(V::Prepare(V::M::Capture(map.memory,base,2,8,live),model));
    unsigned direct=0,transport=0;
    // Independent frozen native BSP controls: unrotated complete hulls.
    for(int rootFlags:{0,0x100})
    for(G::V half:std::array<G::V,2>{{{2,3,4},{16,16,36}}})for(unsigned offset=0;offset<2;++offset)for(const auto& p:paths)
    {
        source.flags=rootFlags;const auto ray=Ray(p.first,p.second,half,offset?G::V{3,-2,5}:G::V{});D::Hit a,b;
        CHECK(native.ClipTransformedBrush(ray,9,&source,{},base,map.memory,a,values)&&native.Clip(ray,9,&source,b));
        if(!Equal(a,b))std::printf("Direct difference pair=%u f=%g/%g left=%g/%g\n",direct,a.trace.fraction,b.trace.fraction,a.trace.left,b.trace.left);
        CHECK(Equal(a,b)&&a.bsp.adapted);++direct;
    }
    // Rotated/tiny controls verify native transport and attribution against the
    // SAME value algorithm. They are NOT another independent geometry oracle.
    for(int rootFlags:{0,0x100})
    for(G::V angles:std::array<G::V,3>{{{0,0,0},{17,31,22},{0,90,0}}})
    for(G::V linkAngles:std::array<G::V,3>{{{0,0,0},{23,-37,14},{0,90,0}}})
    {
        source.flags=rootFlags;source.angles={float(angles.x),float(angles.y),float(angles.z)};source.origin={20,-30,40};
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
    CHECK(source.roots==36);
    CHECK(!native.Faulted()&&cache.Pending()==0&&cache.PrepareNext(map.memory,live).status==B::Status::Idle);
    cache.Clear();CHECK(tables.Restore());
    std::printf("Root BSP native: direct=%u transport=%u attributed=%u generated=%u callbacks=%u nativeAttributions=%u.\n",direct,transport,attributed,generated,callbacks,engine.attributes);
    std::puts("Owned BSP global binding restored and verified; one preparation, no product native models.");return 0;
}
