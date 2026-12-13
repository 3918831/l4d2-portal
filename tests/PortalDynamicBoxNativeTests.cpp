#define NOMINMAX
#include "fixtures/PortalCollisionBoxFixture.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <cstring>
#include <limits>
namespace N=PortalDynamicNative;namespace D=N::D;namespace Q=N::Q;namespace G=D::G;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
static bool Loaded(HMODULE m,const wchar_t* bin,const wchar_t* name)
{wchar_t expected[2048],actual[2048];swprintf_s(expected,L"%s\\%s",bin,name);return m&&GetModuleFileNameW(m,actual,2048)&&!_wcsicmp(expected,actual);}
struct Engine {void** table;unsigned attributions=0;};
// Only attribution is controlled. All shape clipping below executes the frozen
// engine's ClipRayToCollideable; no map, game entity or movement is loaded.
static void __fastcall Attribute(void* self,void*,BoxTest::Collider* box,Q::Trace* out)
{++static_cast<Engine*>(self)->attributions;out->entity=reinterpret_cast<Q::Word>(box->Handle());}
static G::V Value(Q::Vec v){return {v.x,v.y,v.z};}
static Q::Vec Vector(G::V v){return {float(v.x),float(v.y),float(v.z)};}
static std::array<G::V,8> Corners(const BoxTest::Collider& box,const G::Pose& pose)
{
    std::array<G::V,8> result;
    for(unsigned i=0;i<8;++i){G::V v{i&1?box.high.x:box.low.x,i&2?box.high.y:box.low.y,i&4?box.high.z:box.low.z};
        if(box.solid==3)v=G::Apply(G::Rotation(Value(box.angles)),v);
        result[i]=G::Add(G::Apply(pose.rotation,G::Add(v,Value(box.origin))),pose.origin);}
    return result;
}
static G::V Center(const std::array<G::V,8>& corners)
{G::V result;for(auto p:corners)result=G::Add(result,p);return G::Scale(result,.125);}
static Q::Ray Ray(G::V start,G::V end,G::V extents)
{
    Q::Ray r;const auto delta=G::Add(end,G::Scale(start,-1));
    for(unsigned i=0;i<3;++i){r.start[i]=float(start[i]);r.delta[i]=float(delta[i]);r.extents[i]=float(extents[i]);r.offset[i]=float(-extents[i]);}
    r.isRay=G::Dot(extents,extents)<1e-12;r.swept=G::Dot(delta,delta)>0;return r;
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
static bool Hit(const Q::Trace& t){return t.fraction<1||t.startsolid||t.allsolid;}
static bool Hull(void* fn,const Q::Ray& ray,const BoxTest::Matrix& pose,const Q::Vec& low,const Q::Vec& high,float tolerance,Q::Trace& trace)
{
    // Frozen10157930 prologue: EBX+8/c/10/14/18/1c are these six
    // arguments; plain RET confirms caller cleanup. Diagnostic helper only.
    using Call=void(__cdecl*)(const Q::Ray&,const BoxTest::Matrix&,const Q::Vec&,const Q::Vec&,float,Q::Trace*);
    __try{reinterpret_cast<Call>(fn)(ray,pose,low,high,tolerance,&trace);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
int wmain(int argc,wchar_t** argv)
{
    std::setvbuf(stdout,nullptr,_IONBF,0);CHECK(argc==2);
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);SetDllDirectoryW(argv[1]);
    wchar_t path[2048];swprintf_s(path,L"%s\\engine.dll",argv[1]);
    auto module=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    if(!module)std::printf("engine load error=%lu\n",GetLastError());
    CHECK(Loaded(module,argv[1],L"engine.dll"));
    CHECK(Loaded(GetModuleHandleW(L"tier0.dll"),argv[1],L"tier0.dll"));
    CHECK(Loaded(GetModuleHandleW(L"vstdlib.dll"),argv[1],L"vstdlib.dll"));
    CHECK(!GetModuleHandleW(L"client.dll")&&!GetModuleHandleW(L"server.dll"));
    void* table[28]{};table[26]=reinterpret_cast<void*>(&Attribute);Engine engine{table};
    const auto base=reinterpret_cast<std::uintptr_t>(module);
    {
        const auto pose=BoxTest::Pose({0,90,0});BoxTest::Collider box;const auto center=Center(Corners(box,pose));
        BoxTest::Matrix matrix;for(unsigned i=0;i<3;++i){for(unsigned j=0;j<3;++j)matrix.rows[i][j]=float(pose.rotation.row[i][j]);matrix.rows[i][3]=float(center[i]);}
        const auto ray=Ray(G::Add(center,{0,0,180}),G::Add(center,{0,0,-180}),{2,3,4});
        Q::Trace normal,zero;
        CHECK(Hull(reinterpret_cast<void*>(base+0x157930),ray,matrix,{-16,-16,-36},{16,16,36},.03125f,normal));
        CHECK(Hull(reinterpret_cast<void*>(base+0x157930),ray,matrix,{-16,-16,-36},{16,16,36},0,zero));
        std::printf("Tolerance control: unchanged ray/matrix/bounds, .03125 hit=%d fraction=%.9g, zero hit=%d fraction=%.9g\n",Hit(normal),normal.fraction,Hit(zero),zero.fraction);
        CHECK(!Hit(normal)&&Hit(zero));
    }
    N::Adapter adapter{{&engine,reinterpret_cast<void*>(&BoxTest::Enumerate),reinterpret_cast<void*>(base+0x179ff0)}};
    unsigned transformed=0,controls=0,hits=0,overlaps=0,misses=0,leftDifferences=0,mismatches=0;
    double maxFractionError=0;
    for(auto angle:{G::V{},G::V{0,90,0},G::V{90,0,0},G::V{0,0,90},G::V{31,77,-23},G::V{-47,12,63},
        G::V{0,45,0},G::V{45,0,0},G::V{0,0,45},G::V{0,89.5,0},G::V{0,90.5,0},G::V{0,180,0},G::V{90,90,0},G::V{0,90,45}})
    {
        const auto pose=BoxTest::Pose(angle);BoxTest::Collider original;
        const auto corners=Corners(original,pose);const auto center=Center(corners);
        const bool axial=std::remainder(angle.x,90)==0&&std::remainder(angle.y,90)==0&&std::remainder(angle.z,90)==0;
        BoxTest::Collider control;G::V low=corners[0],high=corners[0];
        for(auto p:corners)for(unsigned i=0;i<3;++i){low[i]=std::min(low[i],p[i]);high[i]=std::max(high[i],p[i]);}
        control.low=Vector(low);control.high=Vector(high);control.origin={};control.handle=original.handle;
        for(auto extents:{G::V{},G::V{2,3,4},G::V{16,13,36}})
        {
            std::vector<Q::Ray> cases;
            for(unsigned i=0;i<3;++i)
            {
                G::V shift;shift[i]=180;
                cases.push_back(Ray(G::Add(center,shift),G::Add(center,G::Scale(shift,-1)),extents));
                cases.push_back(Ray(G::Add(center,G::Scale(shift,-1)),G::Add(center,shift),extents));
            }
            cases.push_back(Ray(center,center,extents));
            cases.push_back(Ray(center,G::Add(center,{180,23,-37}),extents));
            cases.push_back(Ray(G::Add(center,{200,200,200}),G::Add(center,{-200,200,200}),extents));
            for(const auto& ray:cases)
            {
                const auto saved=ray;D::Hit result;
                if(!adapter.ClipTransformedBox(ray,0x8000400b,&original,pose,result))std::printf("adapter: %s\n",adapter.Reason());
                CHECK(!adapter.Faulted()&&std::strcmp(adapter.Reason(),"complete-transformed-bbox")==0);++transformed;
                CHECK(!std::memcmp(&saved,&ray,sizeof(ray))&&original.angleReads==0);
                const auto expected=Oracle(corners,pose.rotation,ray);const auto& actual=result.trace;
                const bool mismatch=Hit(actual)!=expected.hit||bool(actual.startsolid)!=expected.inside||bool(actual.allsolid)!=expected.all;
                if(mismatch){++mismatches;
                    std::printf("case=%u angles=(%.9g,%.9g,%.9g) start=(%.9g,%.9g,%.9g) delta=(%.9g,%.9g,%.9g) extents=(%.9g,%.9g,%.9g) hit=%d/%d inside=%d/%d all=%d/%d fraction=%.9g enter=%.9g\n",transformed,angle.x,angle.y,angle.z,ray.start[0],ray.start[1],ray.start[2],ray.delta[0],ray.delta[1],ray.delta[2],ray.extents[0],ray.extents[1],ray.extents[2],Hit(actual),expected.hit,actual.startsolid,expected.inside,actual.allsolid,expected.all,actual.fraction,expected.enter);
                    BoxTest::Collider raw;raw.low={-16,-16,-36};raw.high={16,16,36};raw.origin=Vector(center);raw.angles=Vector(angle);raw.solid=3;
                    D::Hit directOBB;CHECK(adapter.Clip(ray,0x8000400b,&raw,directOBB));++controls;
                    std::printf("manual centered OBB hit=%d fraction=%.9g\n",Hit(directOBB.trace),directOBB.trace.fraction);
                }
                if(Hit(actual))
                {
                    ++hits;if(actual.startsolid)++overlaps;
                    CHECK(actual.entity==reinterpret_cast<Q::Word>(original.handle)&&actual.contents==1&&!result.surfaceName.empty());
                    if(!actual.startsolid){const double error=std::fabs(actual.fraction-expected.enter);maxFractionError=std::max(maxFractionError,error);CHECK(error<.002);}
                }
                else ++misses;
                if(axial)
                {
                    D::Hit direct;CHECK(adapter.Clip(ray,0x8000400b,&control,direct));++controls;
                    if(mismatch)std::printf("direct BBox hit=%d fraction=%.9g\n",Hit(direct.trace),direct.trace.fraction);
                    else {CHECK(Hit(actual)==Hit(direct.trace)&&actual.startsolid==direct.trace.startsolid&&actual.allsolid==direct.trace.allsolid);
                        CHECK(std::fabs(actual.fraction-direct.trace.fraction)<2e-5);
                        for(unsigned i=0;i<3;++i){CHECK(std::fabs(actual.start[i]-direct.trace.start[i])<.0001);
                            CHECK(std::fabs(actual.end[i]-direct.trace.end[i])<.0001);
                            CHECK(std::fabs(actual.normal[i]-direct.trace.normal[i])<.0001);}
                        CHECK(std::fabs(actual.distance-direct.trace.distance)<.0001);}
                    if(std::fabs(actual.left-direct.trace.left)>1e-5)++leftDifferences;
                }
            }
        }
    }
    // A rotated off-origin local box demonstrates the uncentered OBB sphere
    // rejection. Preserve that native observation; the adapter keeps all corners.
    BoxTest::Collider offset;offset.low={200,30,100};offset.high={202,34,106};
    const auto pose=BoxTest::Pose({0,90,0});const auto center=Center(Corners(offset,pose));
    const auto ray=Ray(G::Add(center,{50,0,0}),G::Add(center,{-50,0,0}),{.2,.4,.6});
    D::Hit recentered;CHECK(adapter.ClipTransformedBox(ray,1,&offset,pose,recentered)&&Hit(recentered.trace));++transformed;++hits;
    BoxTest::Collider raw;raw.low=offset.low;raw.high=offset.high;raw.solid=3;raw.angles=Vector(pose.angles);
    raw.origin=Vector(G::Add(G::Apply(pose.rotation,Value(offset.origin)),pose.origin));
    D::Hit uncentered;CHECK(adapter.Clip(ray,1,&raw,uncentered)&&!Hit(uncentered.trace));++controls;
    std::printf("PortalDynamicBox native: %u transformed, %u direct controls; %u hits including %u overlaps, %u misses; max SAT fraction error=%.9g; left-field differences=%u.\n",
        transformed,controls,hits,overlaps,misses,maxFractionError,leftDifferences);
    std::printf("Off-origin case: centered hit fraction=%.9g, uncentered native OBB miss preserved. Attribution is controlled; no game process or runtime inventory proof.\n",recentered.trace.fraction);
    std::printf("Diagnostic geometry mismatches=%u\n",mismatches);
    CHECK(!adapter.Faulted()&&!mismatches);
    unsigned obbQueries=0,obbHits=0,obbOverlaps=0,obbMisses=0,zeroControls=0;double obbError=0;
    for(auto localAngles:{Q::Vec{},Q::Vec{0,90,0},Q::Vec{90,0,0},Q::Vec{0,0,90},Q::Vec{31,77,-23},Q::Vec{-90,43,51}})
    for(auto linkAngles:{G::V{},G::V{0,180,0},G::V{90,12,0},G::V{27,-35,61},G::V{-90,0,23}})
    {
        BoxTest::Collider original;original.solid=3;original.angles=localAngles;original.low={-5,2,-3};original.high={9,31,12};
        const auto link=BoxTest::Pose(linkAngles);const auto corners=Corners(original,link);const auto center=Center(corners);
        // Independent sequential basis transforms, without production Compose.
        G::M rotation;for(unsigned j=0;j<3;++j){G::V e;e[j]=1;
            const auto axis=G::Apply(link.rotation,G::Apply(G::Rotation(Value(localAngles)),e));
            for(unsigned i=0;i<3;++i)rotation.row[i][j]=axis[i];}
        BoxTest::Matrix nativePose;
        for(unsigned i=0;i<3;++i){for(unsigned j=0;j<3;++j)nativePose.rows[i][j]=float(rotation.row[i][j]);nativePose.rows[i][3]=float(center[i]);}
        for(auto extents:{G::V{},G::V{2,3,4},G::V{16,13,36}})
        {
            std::vector<Q::Ray> rays;
            for(unsigned i=0;i<3;++i){G::V shift;shift[i]=180;
                rays.push_back(Ray(G::Add(center,shift),G::Add(center,G::Scale(shift,-1)),extents));
                rays.push_back(Ray(G::Add(center,G::Scale(shift,-1)),G::Add(center,shift),extents));}
            rays.push_back(Ray(center,center,extents));rays.push_back(Ray(center,G::Add(center,{180,23,-37}),extents));
            rays.push_back(Ray(G::Add(center,{200,200,200}),G::Add(center,{-200,200,200}),extents));
            for(const auto& ray:rays)
            {
                const auto saved=ray;const auto angleReads=original.angleReads;D::Hit value;
                CHECK(adapter.ClipTransformedBox(ray,0x8000400b,&original,link,value));++obbQueries;
                CHECK(original.angleReads==angleReads+2&&!std::memcmp(&saved,&ray,sizeof(ray)));
                CHECK(!std::strcmp(adapter.Reason(),"complete-transformed-obb"));
                const auto expected=Oracle(corners,rotation,ray);const auto& actual=value.trace;
                CHECK(Hit(actual)==expected.hit&&bool(actual.startsolid)==expected.inside&&bool(actual.allsolid)==expected.all);
                if(Hit(actual)){++obbHits;if(actual.startsolid)++obbOverlaps;
                    CHECK(actual.entity==reinterpret_cast<Q::Word>(original.handle)&&actual.contents==1&&!value.surfaceName.empty());
                    if(!actual.startsolid){const double error=std::fabs(actual.fraction-expected.enter);obbError=std::max(obbError,error);CHECK(error<.002);}}
                else ++obbMisses;
                Q::Trace raw;CHECK(Hull(reinterpret_cast<void*>(base+0x157930),ray,nativePose,{-7,-14.5f,-7.5f},{7,14.5f,7.5f},0,raw));++zeroControls;
                CHECK(Hit(raw)==expected.hit&&bool(raw.startsolid)==expected.inside&&bool(raw.allsolid)==expected.all);
                if(Hit(raw)&&!raw.startsolid)CHECK(std::fabs(raw.fraction-expected.enter)<2e-6);
            }
        }
    }
    std::printf("Remote OBB: %u transformed, %u zero-tolerance native controls; %u hits including %u overlaps, %u misses; max SAT fraction error=%.9g.\n",
        obbQueries,zeroControls,obbHits,obbOverlaps,obbMisses,obbError);
    CHECK(!adapter.Faulted());return 0;
}
