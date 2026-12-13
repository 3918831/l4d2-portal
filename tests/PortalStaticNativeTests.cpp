#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <cstdio>
#include <cwchar>
#include <cmath>
#include <cstring>
#include "../src/Portal/PortalStaticNative.h"
namespace N=PortalGroupNative;namespace S=PortalStaticNative;namespace G=PortalGroupGeometry;namespace Q=PortalQueryComparisonPolicy;
static bool Loaded(HMODULE m,const wchar_t* bin,const wchar_t* name)
{wchar_t expected[2048],actual[2048];swprintf_s(expected,L"%s\\%s",bin,name);return m && GetModuleFileNameW(m,actual,2048) && !_wcsicmp(expected,actual);}
int wmain(int argc,wchar_t** argv)
{
    if(argc!=2)return 1;SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);SetDllDirectoryW(argv[1]);
    wchar_t path[2048];swprintf_s(path,L"%s\\vphysics.dll",argv[1]);auto module=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    if(!Loaded(module,argv[1],L"vphysics.dll") || !Loaded(GetModuleHandleW(L"tier0.dll"),argv[1],L"tier0.dll") || !Loaded(GetModuleHandleW(L"vstdlib.dll"),argv[1],L"vstdlib.dll"))return 2;
    if(GetModuleHandleW(L"engine.dll") || GetModuleHandleW(L"client.dll") || GetModuleHandleW(L"server.dll"))return 3;
    auto factory=reinterpret_cast<void*(__cdecl*)(const char*,int*)>(GetProcAddress(module,"CreateInterface"));
    const auto base=reinterpret_cast<std::uintptr_t>(module);void* api=factory?factory("VPhysicsCollision007",nullptr):nullptr;
    S::Extractor extract;assert(extract.Bind(api,base));N::Adapter native;assert(native.Bind(api,base));
    unsigned queries=0;
    for(unsigned round=0;round<3;++round)
    {
        auto piece=G::Box({-12,-17,-9},{15,22,11});assert(G::Transform(piece,G::Rotation({17,31,22}),{13,9,7})==G::Result::Ok);
        std::vector<G::Piece> input{piece,G::Box({70,-11,-8},{90,13,17})},copy;
        void* original=nullptr;assert(native.Build(input,original));
        copy={piece};const auto before=extract.created;
        assert(!extract.Copy(original,copy,1) && !extract.poisoned && copy.size()==1 && extract.created==before);
        assert(extract.Copy(original,copy));assert(copy.size()==2);
        assert(!extract.poisoned && !extract.retained && extract.created==extract.released);
        void* rebuilt=nullptr;assert(native.Build(copy,rebuilt));
        for(int y=-40;y<=40;y+=10)for(int z=-30;z<=30;z+=10)
        {
            Q::Ray ray;ray.start[0]=-70;ray.start[1]=float(y);ray.start[2]=float(z);ray.delta[0]=200;ray.swept=true;ray.isRay=false;
            ray.extents[0]=4;ray.extents[1]=5;ray.extents[2]=8;Q::Trace a,b;
            assert(native.Query(ray,original,{}, {},a) && native.Query(ray,rebuilt,{}, {},b));
            assert(std::fabs(a.fraction-b.fraction)<1e-5 && a.startsolid==b.startsolid && a.allsolid==b.allsolid);++queries;
        }
        assert(native.Release(original) && native.Release(rebuilt));
    }
    {
        S::Extractor budgeted;assert(budgeted.Bind(api,base));budgeted.creationLimit=2;
        const auto box=G::Box({-2,-3,-4},{2,3,4});
        void* original=nullptr;assert(native.Build({box,G::Box({8,-3,-4},{12,3,4})},original));
        // Fault injection only in this isolated, owned test model. The count
        // field and enumeration ABI are established by the retained REA proof.
        using Convexes=int(__thiscall*)(void*,void*,void**,int);
        void* convexes[3]{};
        assert(reinterpret_cast<Convexes>(base+0x83280)(api,original,convexes,3)==2);
        auto countWord=static_cast<char*>(convexes[1])+12;
        std::int16_t originalCount=0,invalidCount=0;
        assert(N::Copy(countWord,&originalCount,sizeof(originalCount)));
        std::memcpy(countWord,&invalidCount,sizeof(invalidCount));
        std::vector<G::Piece> keep{box};
        const bool partial=budgeted.Copy(original,keep);
        std::memcpy(countWord,&originalCount,sizeof(originalCount));
        assert(!partial && !budgeted.poisoned && !budgeted.retained && keep.size()==1);
        assert(budgeted.created==1 && budgeted.released==1);
        // A failed call spent one allocation; this two-convex model must now
        // be refused before allocating any more, preserving the prior output.
        assert(!budgeted.Copy(original,keep));
        assert(keep.size()==1 && budgeted.created==1 && budgeted.released==1);
        void* single=nullptr;assert(native.Build({box},single));
        assert(budgeted.Copy(single,keep) && budgeted.created==2 && budgeted.released==2);
        assert(!budgeted.Copy(single,keep) && !budgeted.poisoned && budgeted.created==2);
        assert(native.Release(original) && native.Release(single));
        std::puts("Cumulative native budget: partial failure charged, exhaustion rejects before allocation; 2 copied/2 released.");
    }
    std::printf("Static native extraction: %u copied/%u released, %u hull replay pairs passed; no game process.\n",extract.created,extract.released,queries);
}
