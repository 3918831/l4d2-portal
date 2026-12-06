// Isolated research fixture: no game attachment, BSP writes, or engine execution.
#define NOMINMAX
#include <Windows.h>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <cstdint>
#include <cstddef>
#include <float.h>
#include <xmmintrin.h>
#include "../../../../src/Portal/PortalQueryComparisonPolicy.h"
#include "group_inputs.h"
namespace Q = PortalQueryComparisonPolicy;
using Factory = void* (__cdecl*)(const char*, int*);
using Planes = void* (__thiscall*)(void*, float*, int, float);
// Frozen vtable slot8 / RVA81be0, read-only CPolyhedron layout verified against
// actual instructions; vptr is never called. Not a game class implementation.
struct PolyhedronInput {
    void* unusedVptr;
    const unsigned *vertices, *lines, *indices;
    const NumericPolygon* polygons;
    unsigned short vertexCount, lineCount, indexCount, polygonCount;
};
static_assert(sizeof(PolyhedronInput)==28 && offsetof(PolyhedronInput,vertices)==4 &&
    offsetof(PolyhedronInput,polygons)==16 && offsetof(PolyhedronInput,vertexCount)==20 &&
    offsetof(PolyhedronInput,polygonCount)==26 && sizeof(NumericPolygon)==16,"frozen polyhedron ABI");
using FromPolyhedron = void* (__thiscall*)(void*, const PolyhedronInput&);
using Compile = void* (__thiscall*)(void*, void**, int);
using Destroy = void (__thiscall*)(void*, void*);
// Previously verified slot37 wrapper: ALL contents, no convex-info callback.
using Trace = void (__thiscall*)(void*, const Q::Ray&, void*, const Q::Vec&, const Q::Vec&, void*);
struct alignas(16) Guarded {
    unsigned char before[16]; Q::Trace trace; unsigned char after[16];
    void Reset() { std::memset(this, 0xa5, sizeof(*this)); trace = {}; }
    bool Good() const {
        const auto bytes = reinterpret_cast<const unsigned char*>(this);
        for (unsigned i=0; i<sizeof(*this); ++i) if ((i<16 || i>=100) && bytes[i]!=0xa5) return false;
        return true;
    }
};
static_assert(offsetof(Guarded,after)==100, "guard directly follows trace84");
static FILE* sink=nullptr;
static const char* stage="startup";
static unsigned activeModel=0, activePiece=0, activeQuery=0;
static bool LoadedFrom(HMODULE module, const wchar_t* bin, const wchar_t* name) {
    wchar_t expected[2048], actual[2048];
    if (!module || !GetModuleFileNameW(module,actual,2048)) return false;
    swprintf_s(expected,L"%s\\%s",bin,name); return _wcsicmp(expected,actual)==0;
}
static int Run(const wchar_t* bin) {
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX);
    SetDllDirectoryW(bin);
    wchar_t path[2048]; swprintf_s(path,L"%s\\vphysics.dll",bin);
    HMODULE module=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!LoadedFrom(module,bin,L"vphysics.dll") || !LoadedFrom(GetModuleHandleW(L"tier0.dll"),bin,L"tier0.dll") ||
        !LoadedFrom(GetModuleHandleW(L"vstdlib.dll"),bin,L"vstdlib.dll")) return 2;
    if (GetModuleHandleW(L"engine.dll") || GetModuleHandleW(L"client.dll") || GetModuleHandleW(L"server.dll")) return 3;
    auto factory=reinterpret_cast<Factory>(GetProcAddress(module,"CreateInterface"));
    void* api=factory ? factory("VPhysicsCollision007",nullptr) : nullptr; if (!api) return 4;
    auto table=*reinterpret_cast<void***>(api); auto base=reinterpret_cast<std::uintptr_t>(module);
    const int slots[]={2,8,14,16,37}; const std::uintptr_t expected[]={0x81af0,0x81be0,0x82780,0x83df0,0x81400};
    for (unsigned i=0;i<5;++i) if (reinterpret_cast<std::uintptr_t>(table[slots[i]])-base!=expected[i]) return 5;
    unsigned fp=0; _controlfp_s(&fp,0,0);
    std::fprintf(sink,"{\"type\":\"header\",\"schema\":\"c02-groups-native-1\",\"digest\":\"%s\",\"fpControl\":%u,\"mxcsr\":%u}\n",kDigest,fp,_mm_getcsr());
    constexpr unsigned modelCount=sizeof(kModels)/sizeof(kModels[0]);
    static_assert(modelCount<=512,"bounded fixture inventory");
    void* models[modelCount]{}; unsigned created=0,destroyed=0,queries=0,records=0;
    for (unsigned mi=0;mi<modelCount;++mi) {
        activeModel=mi; const auto& model=kModels[mi]; if (model.count>256) return 6;
        if (!model.count) continue; // explicit, validated empty group
        void* convexes[256]{};
        for (unsigned pi=0;pi<model.count;++pi) {
            activePiece=pi; const auto& piece=model.pieces[pi];
            if (piece.count<4 || piece.count>64) return 6;
            float planes[256]; std::memcpy(planes,piece.planes,piece.count*16);
            if (kUsePolyhedron) {
                if (piece.vertices<4 || piece.vertices>65535 || piece.lines>65535 || piece.indices>65535 || piece.polygons>65535) return 6;
                PolyhedronInput poly{nullptr,piece.vertexData,piece.lineData,piece.indexData,piece.polygonData,
                    static_cast<unsigned short>(piece.vertices),static_cast<unsigned short>(piece.lines),
                    static_cast<unsigned short>(piece.indices),static_cast<unsigned short>(piece.polygons)};
                stage="ConvexFromConvexPolyhedron8";
                convexes[pi]=reinterpret_cast<FromPolyhedron>(table[8])(api,poly);
            } else {
                stage="ConvexFromPlanes";
                convexes[pi]=reinterpret_cast<Planes>(table[2])(api,planes,piece.count,.01f);
            }
            if (!convexes[pi]) return 7; // abort isolated process; do not guess ownership after a failed native build
        }
        stage="ConvertConvexToCollide-group";
        models[mi]=reinterpret_cast<Compile>(table[14])(api,convexes,model.count);
        if (!models[mi] || *reinterpret_cast<std::uintptr_t*>(models[mi])!=base+0x15eee0) return 8;
        ++created;
    }
    for (unsigned qi=0;qi<sizeof(kQueries)/sizeof(kQueries[0]);++qi) {
        activeQuery=qi; const auto& q=kQueries[qi];
        for (unsigned gi=0;gi<7;++gi) {
            const unsigned mi=q.models[gi]; if (mi>=modelCount) return 6; activeModel=mi;
            if (!models[mi]) {
                std::fprintf(sink,"{\"type\":\"trace\",\"query\":%u,\"model\":%u,\"guards\":true,\"rayUnchanged\":true,\"trace\":null}\n",qi,mi); ++records; continue;
            }
            Q::Ray ray{}; std::memcpy(&ray,q.ray,80); if (ray.axis) return 6;
            Q::Vec origin{},angles{}; std::memcpy(&origin,kModels[mi].origin,12); std::memcpy(&angles,kModels[mi].angles,12);
            Guarded output; output.Reset(); stage="TraceBox37";
            reinterpret_cast<Trace>(table[37])(api,ray,models[mi],origin,angles,&output.trace);
            bool guard=output.Good(), unchanged=std::memcmp(&ray,q.ray,80)==0;
            unsigned raw[21]; std::memcpy(raw,&output.trace,84);
            std::fprintf(sink,"{\"type\":\"trace\",\"query\":%u,\"model\":%u,\"guards\":%s,\"rayUnchanged\":%s,\"trace\":[",qi,mi,guard?"true":"false",unchanged?"true":"false");
            for (unsigned i=0;i<21;++i) std::fprintf(sink,"%s%u",i?",":"",raw[i]);
            std::fputs("]}\n",sink); ++queries; ++records;
            if (!guard || !unchanged) return 9;
        }
    }
    for (unsigned mi=0;mi<modelCount;++mi) if (models[mi]) {
        activeModel=mi; stage="DestroyCollide"; reinterpret_cast<Destroy>(table[16])(api,models[mi]); ++destroyed;
    }
    std::fprintf(sink,"{\"type\":\"footer\",\"complete\":true,\"created\":%u,\"destroyed\":%u,\"queries\":%u,\"records\":%u}\n",created,destroyed,queries,records);
    return 0;
}
int wmain(int argc,wchar_t** argv) {
    if (argc!=3 || _wfopen_s(&sink,argv[2],L"wb")!=0) return 1;
    int result=0;
    __try { result=Run(argv[1]); }
    __except(EXCEPTION_EXECUTE_HANDLER) {
        std::fprintf(stderr,"exception code=%08lx stage=%s model=%u piece=%u query=%u\n",GetExceptionCode(),stage,activeModel,activePiece,activeQuery); result=10;
    }
    if (result) std::fprintf(stderr,"exit=%d stage=%s model=%u piece=%u query=%u\n",result,stage,activeModel,activePiece,activeQuery);
    if (std::fclose(sink)!=0) return 11;
    return result;
}
