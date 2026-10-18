// Standalone M2 experiment: never loads client/server/engine or attaches to a game.
// Slots are specific to the hashed vphysics.dll documented in this experiment.
#include <Windows.h>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <cstdint>

struct Vec { float x,y,z; };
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

static bool Query(void* api, void* model, const char* label, Vec start, Vec end, Vec mins, Vec maxs, Vec angles, float expected, bool solid) {
    alignas(16) unsigned char guarded[288]; std::memset(guarded,0xa5,sizeof(guarded));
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
    reinterpret_cast<Trace>(table[37])(api,ray,model,Vec{0,0,0},angles,guarded+16);
    float fraction; std::memcpy(&fraction,guarded+16+44,4);
    bool startsolid=guarded[16+55]!=0;
    bool guards=true;
    for(int i=0;i<16;i++) guards=guards && guarded[i]==0xa5 && guarded[272+i]==0xa5;
    bool pass=std::isfinite(fraction) && std::fabs(fraction-expected)<0.002f && startsolid==solid && guards;
    std::printf("%s fraction=%.6f expected=%.6f startsolid=%d guards=%d pass=%d\n",label,fraction,expected,startsolid,guards,pass);
    return pass;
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
    const int slots[]={2,14,16,37}; const std::uintptr_t expected[]={0x81af0,0x82780,0x83df0,0x81400};
    for(int i=0;i<4;i++) {
        auto rva=reinterpret_cast<std::uintptr_t>(table[slots[i]])-base;
        std::printf("slot=%d rva=%08lx expected=%08lx\n",slots[i],static_cast<unsigned long>(rva),static_cast<unsigned long>(expected[i]));
        if(rva!=expected[i])return 5;
    }
    float planes[]={1,0,0,8, -1,0,0,8, 0,1,0,4, 0,-1,0,4, 0,0,1,2, 0,0,-1,2};
    int created=0,destroyed=0; bool pass=true;
    for(int i=0;i<100;i++) {
        stage="ConvexFromPlanes";
        void* convex=reinterpret_cast<Planes>(table[2])(api,planes,6,0.01f);
        if(!convex){std::puts("convex null");return 6;}
        // ConvertConvexToCollide consumes the convex, per reference interface.
        stage="ConvertConvexToCollide";
        void* model=reinterpret_cast<Compile>(table[14])(api,&convex,1);
        if(!model){std::puts("collide null");return 7;} ++created;
        if(i==0) {
            stage="TraceBox";
            pass &= Query(api,model,"point-hit",{-32,0,0},{32,0,0},{0,0,0},{0,0,0},{0,0,0},0.375f,false);
            pass &= Query(api,model,"miss",{-32,20,0},{32,20,0},{0,0,0},{0,0,0},{0,0,0},1.0f,false);
            pass &= Query(api,model,"yaw90",{-32,0,0},{32,0,0},{0,0,0},{0,0,0},{0,90,0},0.4375f,false);
            pass &= Query(api,model,"yaw45",{-32,0,0},{32,0,0},{0,0,0},{0,0,0},{0,45,0},(32.0f-4.0f*std::sqrt(2.0f))/64.0f,false);
            pass &= Query(api,model,"hull",{-32,0,0},{32,0,0},{-1,-1,-1},{1,1,1},{0,0,0},0.359375f,false);
            pass &= Query(api,model,"inside",{0,0,0},{0,0,0},{-1,-1,-1},{1,1,1},{0,0,0},0.0f,true);
        }
        stage="DestroyCollide";
        reinterpret_cast<Destroy>(table[16])(api,model);++destroyed;
    }
    std::printf("created=%d destroyed=%d pass=%d (call balance; not an allocator leak proof)\n",created,destroyed,pass);
    // OS tears down this isolated process. Do not unload dependencies out of order.
    return pass?0:8;
}
int wmain(int argc,wchar_t** argv) {
    if(argc!=2)return 1;
    __try { return Run(argv[1]); }
    __except(ReportException(GetExceptionInformation())) { return 9; }
}
