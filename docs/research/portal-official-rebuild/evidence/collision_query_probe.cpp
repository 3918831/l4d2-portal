// Standalone M2 experiment: never loads client/server/engine or attaches to a game.
// Slots are specific to the hashed vphysics.dll documented in this experiment.
#define NOMINMAX
#include <Windows.h>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <array>
#include <cassert>
#include "collision_query_oracle.h"

struct Vec { float x,y,z; };
struct Plane { Vec normal; float dist; unsigned char type,signbits,pad[2]; };
struct TraceResult {
    Vec start,end; Plane plane; float fraction; int contents;
    unsigned short dispFlags; bool allsolid,startsolid; float fractionLeftSolid;
    const char* surfaceName; short surfaceProps; unsigned short surfaceFlags;
    int hitGroup; short physicsBone; unsigned short worldSurfaceIndex; void* entity; int hitbox;
};
static_assert(sizeof(TraceResult)==84 && offsetof(TraceResult,fraction)==44
    && offsetof(TraceResult,startsolid)==55 && offsetof(TraceResult,surfaceName)==60,"native trace layout");
struct alignas(16) Ray {
    float start[4], delta[4], offset[4], extents[4];
    const void* axis;
    bool isRay, isSwept;
};
static_assert(sizeof(Ray)==80,"L4D2 PE32 ray layout");
static const char* stage="startup";
static int ReportException(EXCEPTION_POINTERS* e) {
    HMODULE mod=nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(e->ExceptionRecord->ExceptionAddress),&mod);
    wchar_t name[2048]={}; GetModuleFileNameW(mod,name,2048);
    std::printf("SEH=%08lx stage=%s module=%ls rva=%08lx access=%lu target=%08lx ecx=%08lx\n",
        e->ExceptionRecord->ExceptionCode,stage,name,
        static_cast<unsigned long>(reinterpret_cast<std::uintptr_t>(e->ExceptionRecord->ExceptionAddress)-reinterpret_cast<std::uintptr_t>(mod)),
        e->ExceptionRecord->ExceptionInformation[0],e->ExceptionRecord->ExceptionInformation[1],e->ContextRecord->Ecx);
    return EXCEPTION_EXECUTE_HANDLER;
}
using Factory = void* (__cdecl*)(const char*,int*);
using Planes = void* (__thiscall*)(void*,float*,int,float);
using Compile = void* (__thiscall*)(void*,void**,int);
using Destroy = void (__thiscall*)(void*,void*);
// Engine ClipRayToVPhysics uses slot 36 (RVA 0x81430 -> 0xa9530),
// consuming a CPhysCollide wrapper via model virtual methods +0x40/+0x38.
// Slot 37 is its five-argument wrapper: mask=ALL, convexInfo=null.
// Do not substitute the raw-model overload reached by historical slot 34.
using Trace = void (__thiscall*)(void*,const Ray&,void*,const Vec&,const Vec&,void*);
struct ConvexInfo {
    unsigned contents=8,calls=0;int lastGameData=0;
    virtual unsigned GetContents(int gameData){++calls;lastGameData=gameData;return contents;}
};
using TraceMasked = void (__thiscall*)(void*,const Ray&,unsigned,ConvexInfo*,void*,const Vec&,const Vec&,void*);

static unsigned queries=0;
static bool strictAllsolid=false;
static bool Query(void* api, void* model, const char* label, Vec start, Vec end, Vec mins, Vec maxs, Vec angles, float expected, bool solid,
    Vec origin={0,0,0},unsigned mask=~0u,ConvexInfo* info=nullptr,const Vec* normal=nullptr,int allsolid=-1,bool verbose=true) {
    struct alignas(16) Guarded { unsigned char before[16]; TraceResult trace; unsigned char after[16]; } guarded;
    static_assert(offsetof(Guarded,after)==100,"guard must immediately follow the 84-byte trace");
    std::memset(&guarded,0xa5,sizeof(guarded));
    auto table=*reinterpret_cast<void***>(api);
    Ray ray={};
    const float* s=&start.x; const float* e=&end.x; const float* mi=&mins.x; const float* ma=&maxs.x;
    float extLength=0,deltaLength=0;
    for(int i=0;i<3;i++) {
        ray.extents[i]=(ma[i]-mi[i])*0.5f;
        ray.offset[i]=-(ma[i]+mi[i])*0.5f;
        ray.start[i]=s[i]-ray.offset[i]; ray.delta[i]=e[i]-s[i];
        extLength+=ray.extents[i]*ray.extents[i]; deltaLength+=ray.delta[i]*ray.delta[i];
    }
    ray.isRay=extLength<1e-6f; ray.isSwept=deltaLength!=0;
    const Ray before=ray;
    if(mask==~0u&&!info)reinterpret_cast<Trace>(table[37])(api,ray,model,origin,angles,&guarded.trace);
    else reinterpret_cast<TraceMasked>(table[36])(api,ray,mask,info,model,origin,angles,&guarded.trace);
    const auto& result=guarded.trace;
    bool guards=true;
    const auto* bytes=reinterpret_cast<const unsigned char*>(&guarded);
    for(unsigned i=0;i<sizeof(guarded);++i)if(i<16||i>=100)guards=guards&&bytes[i]==0xa5;
    bool pass=std::isfinite(result.fraction)&&std::fabs(result.fraction-expected)<0.002f
        &&result.startsolid==solid&&guards&&std::memcmp(&ray,&before,sizeof(ray))==0&&result.entity==nullptr;
    const float* actualStart=&result.start.x;const float* actualEnd=&result.end.x;
    for(int i=0;i<3;++i)pass=pass&&std::isfinite(actualEnd[i])&&std::fabs(actualStart[i]-s[i])<0.002f
        &&std::fabs(actualEnd[i]-(s[i]+(e[i]-s[i])*result.fraction))<0.002f;
    if(allsolid>=0)pass=pass&&result.allsolid==(allsolid!=0);
    if(normal&&expected>0&&expected<1) {
        const auto n=result.plane.normal;
        pass=pass&&std::isfinite(n.x)&&std::isfinite(n.y)&&std::isfinite(n.z)
            &&n.x*normal->x+n.y*normal->y+n.z*normal->z>0.995f
            &&std::fabs(n.x*n.x+n.y*n.y+n.z*n.z-1)<0.002f;
    }
    if(expected<1)pass=pass&&result.contents==int(info?info->contents:1);
    else pass=pass&&result.contents==0;
    ++queries;
    if(verbose||!pass)std::printf("%s fraction=%.6f expected=%.6f startsolid=%d allsolid=%d normal=(%.6f,%.6f,%.6f) contents=0x%x surfaceProps=%d surfaceFlags=%u guards=%d inputUnchanged=%d pass=%d fractionLeftSolid=%.6f\n",
        label,result.fraction,expected,result.startsolid,result.allsolid,result.plane.normal.x,result.plane.normal.y,result.plane.normal.z,
        result.contents,result.surfaceProps,result.surfaceFlags,guards,std::memcmp(&ray,&before,sizeof(ray))==0,pass,result.fractionLeftSolid);
    return pass;
}

static C02Oracle::Vec OracleVec(Vec v){return {v.x,v.y,v.z};}
static Vec NativeVec(C02Oracle::Vec v){return {float(v.x),float(v.y),float(v.z)};}
static bool AnalyticQuery(void* api,void* model,const char* label,Vec start,Vec end,Vec mins,Vec maxs,Vec origin,Vec angles) {
    const auto expected=C02Oracle::Sweep(OracleVec(start),OracleVec(end),OracleVec(mins),OracleVec(maxs),OracleVec(origin),OracleVec(angles),{{0,0,0},{8,4,2}});
    const Vec normal=NativeVec(expected.normal);
    return Query(api,model,label,start,end,mins,maxs,angles,float(expected.fraction),expected.startsolid,origin,~0u,nullptr,&normal,expected.allsolid?1:0);
}

static bool KnownNativeOverlapQuery(void* api,void* model) {
    const auto oracle=C02Oracle::Sweep({0,0,0},{32,0,0},{-1,-1,-1},{1,1,1},{},{},{{0,0,0},{8,4,2}});
    assert(oracle.startsolid&&!oracle.allsolid&&oracle.fraction==0);
    // Native a72cf writes both overlap flags; a779a/a77a3 copy them to trace.
    // Preserve the mathematical mismatch explicitly: this is NOT proof of
    // movement/BSP allsolid equivalence and must not be silently normalized.
    std::printf("known-overlap-contract analyticAllsolid=0 nativeExpectedAllsolid=1 strictMath=%d\n",strictAllsolid);
    bool pass=Query(api,model,"inside-to-outside",{0,0,0},{32,0,0},{-1,-1,-1},{1,1,1},{},0,true,{},~0u,nullptr,nullptr,strictAllsolid?0:1);
    pass &= AnalyticQuery(api,model,"inside-exit-endpoint-clear",{32,0,0},{32,0,0},{-1,-1,-1},{1,1,1},{},{});
    return pass;
}

static void* BuildBoxes(void* api,const C02Oracle::Box* boxes,int count) {
    assert(count>0&&count<=2);void* convexes[2]={};auto table=*reinterpret_cast<void***>(api);
    for(int i=0;i<count;++i) {
        const auto c=boxes[i].center,h=boxes[i].half;
        float planes[]={1,0,0,float(c.x+h.x),-1,0,0,float(h.x-c.x),0,1,0,float(c.y+h.y),0,-1,0,float(h.y-c.y),0,0,1,float(c.z+h.z),0,0,-1,float(h.z-c.z)};
        stage="ConvexFromPlanes";
        convexes[i]=reinterpret_cast<Planes>(table[2])(api,planes,6,0.01f);
        if(!convexes[i])return nullptr;
    }
    stage="ConvertConvexToCollide";
    return reinterpret_cast<Compile>(table[14])(api,convexes,count);
}

static int Run(const wchar_t* bin) {
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX);
    SetDllDirectoryW(bin);
    wchar_t path[2048]; swprintf_s(path,L"%s/vphysics.dll",bin);
    HMODULE module=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    if(!module){std::printf("load failed win32=%lu\n",GetLastError());return 2;}
    auto factory=reinterpret_cast<Factory>(GetProcAddress(module,"CreateInterface"));
    if(!factory)return 3;
    void* api=factory("VPhysicsCollision007",nullptr); if(!api)return 4;
    auto table=*reinterpret_cast<void***>(api); auto base=reinterpret_cast<std::uintptr_t>(module);
    const int slots[]={2,14,16,36,37}; const std::uintptr_t expected[]={0x81af0,0x82780,0x83df0,0x81430,0x81400};
    for(int i=0;i<5;i++) {
        auto rva=reinterpret_cast<std::uintptr_t>(table[slots[i]])-base;
        std::printf("slot=%d rva=%08lx expected=%08lx\n",slots[i],static_cast<unsigned long>(rva),static_cast<unsigned long>(expected[i]));
        if(rva!=expected[i])return 5;
    }
    // The real CPhysCollide constructor installs this wrapper vtable. Trace36
    // uses its +0x40/+0x38 methods; passing its address to Trace34 is invalid.
    const C02Oracle::Box box={{0,0,0},{8,4,2}};
    assert(std::abs(C02Oracle::Sweep({-32,0,0},{32,0,0},{},{},{},{},box).fraction-0.375)<1e-9);
    assert(std::abs(C02Oracle::Sweep({-32,0,0},{32,0,0},{},{},{},{0,90,0},box).fraction-0.4375)<1e-9);
    int created=0,destroyed=0; bool pass=true;
    for(int i=0;i<100;i++) {
        void* model=BuildBoxes(api,&box,1);
        if(!model){std::puts("collide null");return 7;} ++created;
        if(*reinterpret_cast<std::uintptr_t*>(model)!=base+0x15eee0){std::puts("unexpected CPhysCollide wrapper");return 5;}
        if(i==0) {
            stage="TraceBox";
            pass &= Query(api,model,"point-hit",{-32,0,0},{32,0,0},{0,0,0},{0,0,0},{0,0,0},0.375f,false);
            pass &= Query(api,model,"miss",{-32,20,0},{32,20,0},{0,0,0},{0,0,0},{0,0,0},1.0f,false);
            pass &= Query(api,model,"yaw90",{-32,0,0},{32,0,0},{0,0,0},{0,0,0},{0,90,0},0.4375f,false);
            pass &= Query(api,model,"yaw45",{-32,0,0},{32,0,0},{0,0,0},{0,0,0},{0,45,0},(32.0f-4.0f*std::sqrt(2.0f))/64.0f,false);
            pass &= Query(api,model,"hull",{-32,0,0},{32,0,0},{-1,-1,-1},{1,1,1},{0,0,0},0.359375f,false);
            pass &= Query(api,model,"inside",{0,0,0},{0,0,0},{-1,-1,-1},{1,1,1},{0,0,0},0.0f,true);
            pass &= AnalyticQuery(api,model,"translated",{-25,-13,21},{39,-13,21},{},{},{7,-13,21},{});
            pass &= AnalyticQuery(api,model,"reverse",{32,0,0},{-32,0,0},{},{},{},{});
            pass &= AnalyticQuery(api,model,"oblique-point",{-50,0,0},{50,0,0},{},{},{},{23,41,67});
            pass &= AnalyticQuery(api,model,"standing-hull",{-96,0,-36},{96,0,-36},{-16,-16,0},{16,16,72},{},{});
            pass &= AnalyticQuery(api,model,"oblique-standing-hull",{-96,0,-36},{96,0,-36},{-16,-16,0},{16,16,72},{},{23,41,67});
            pass &= AnalyticQuery(api,model,"translated-asymmetric-hull",{-50,1,0},{70,1,0},{-3,-5,-2},{9,7,6},{7,-3,2},{31,27,63});
            pass &= AnalyticQuery(api,model,"diagonal-hull",{-64,-40,-20},{64,40,20},{-8,-4,-3},{8,4,3},{},{23,41,67});
            pass &= AnalyticQuery(api,model,"zero-inside",{0,0,0},{0,0,0},{-1,-1,-1},{1,1,1},{},{});
            pass &= AnalyticQuery(api,model,"zero-outside",{40,0,0},{40,0,0},{-1,-1,-1},{1,1,1},{},{});
            pass &= KnownNativeOverlapQuery(api,model);
            ConvexInfo info;
            pass &= Query(api,model,"contents-included",{-32,0,0},{32,0,0},{},{},{},0.375f,false,{},8,&info);
            const unsigned includedCalls=info.calls;
            pass &= Query(api,model,"contents-excluded",{-32,0,0},{32,0,0},{},{},{},1.0f,false,{},1,&info);
            pass &= Query(api,model,"mask-zero",{-32,0,0},{32,0,0},{},{},{},1.0f,false,{},0);
            pass &= includedCalls>0&&info.calls>includedCalls;
            std::printf("contents-callback calls=%u gameData=%d pass=%d\n",info.calls,info.lastGameData,includedCalls>0&&info.calls>includedCalls);
        } else {
            pass &= Query(api,model,"recreated-model",{-32,0,0},{32,0,0},{},{},{},0.375f,false,{},~0u,nullptr,nullptr,-1,false);
        }
        stage="DestroyCollide";
        reinterpret_cast<Destroy>(table[16])(api,model);++destroyed;
    }
    const C02Oracle::Box frame[]={{{0,-12,0},{2,4,16}},{{0,12,0},{2,4,16}}};
    void* compound=BuildBoxes(api,frame,2);if(!compound)return 7;++created;
    pass &= Query(api,compound,"compound-gap",{-32,0,0},{32,0,0},{-1,-1,-1},{1,1,1},{},1,false);
    pass &= Query(api,compound,"compound-side",{-32,12,0},{32,12,0},{},{},{},30.0f/64,false);
    pass &= Query(api,compound,"compound-wide-hull",{-32,0,0},{32,0,0},{-1,-9,-1},{1,9,1},{},29.0f/64,false);
    stage="DestroyCollide";reinterpret_cast<Destroy>(table[16])(api,compound);++destroyed;
    std::printf("created=%d destroyed=%d queries=%u pass=%d (call balance; not an allocator leak proof)\n",created,destroyed,queries,pass);
    // OS tears down this isolated process. Do not unload dependencies out of order.
    return pass?0:8;
}
int wmain(int argc,wchar_t** argv) {
    if(argc!=2&&argc!=3)return 1;
    if(argc==3){if(std::wcscmp(argv[2],L"--strict-allsolid")!=0)return 1;strictAllsolid=true;}
    __try { return Run(argv[1]); }
    __except(ReportException(GetExceptionInformation())) { return 9; }
}
