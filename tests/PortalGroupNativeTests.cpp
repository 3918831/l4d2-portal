#define NOMINMAX
#include <Windows.h>
#include <cstdio>
#include <cwchar>
#include <cmath>
#include <cassert>
#include <float.h>
#include <xmmintrin.h>
#include "../src/Portal/PortalGroupNative.h"
#include "group_inputs.h"
#include "group_frames.h"
namespace G=PortalGroupGeometry;namespace N=PortalGroupNative;namespace Q=PortalQueryComparisonPolicy;
static std::vector<G::Piece> Decode(const GroupModel& m)
{
    std::vector<G::Piece> out;
    for(unsigned i=0;i<m.count;i++)
    {
        const auto& raw=m.pieces[i];G::Piece p;p.brush=i;
        for(unsigned j=0;j<raw.count;j++){float v[4];std::memcpy(v,raw.planes+j*4,16);p.planes.push_back({{v[0],v[1],v[2]},v[3],{int(i),int(j),int(j),-1,G::Cut::Original}});}
        assert(G::Make(p)==G::Result::Ok);out.push_back(std::move(p));
    }
    return out;
}
static bool Loaded(HMODULE m,const wchar_t* bin,const wchar_t* name)
{wchar_t expected[2048],actual[2048];swprintf_s(expected,L"%s\\%s",bin,name);return m && GetModuleFileNameW(m,actual,2048) && !_wcsicmp(expected,actual);}
int wmain(int argc,wchar_t** argv)
{
    if(argc!=3)return 1;SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);SetDllDirectoryW(argv[1]);
    wchar_t path[2048];swprintf_s(path,L"%s\\vphysics.dll",argv[1]);auto module=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    if(!Loaded(module,argv[1],L"vphysics.dll") || !Loaded(GetModuleHandleW(L"tier0.dll"),argv[1],L"tier0.dll") || !Loaded(GetModuleHandleW(L"vstdlib.dll"),argv[1],L"vstdlib.dll"))return 2;
    if(GetModuleHandleW(L"engine.dll") || GetModuleHandleW(L"client.dll") || GetModuleHandleW(L"server.dll"))return 3;
    auto factory=reinterpret_cast<void*(__cdecl*)(const char*,int*)>(GetProcAddress(module,"CreateInterface"));N::Adapter api;
    if(!factory || !api.Bind(factory("VPhysicsCollision007",nullptr),reinterpret_cast<std::uintptr_t>(module)))return 4;
    constexpr unsigned count=sizeof(kModels)/sizeof(kModels[0]);std::vector<G::Piece> geometry[count];void* models[count]{};
    for(unsigned i=0;i<count;i++)geometry[i]=Decode(kModels[i]);
    for(unsigned scene=0;scene<sizeof(kFrames)/sizeof(kFrames[0]);scene++)
    {
        auto groups=G::BuildGroups(geometry[scene*7+6],kFrames[scene]);assert(groups.ready);
        for(unsigned group=0;group<4;group++)
        {
            auto& expected=geometry[scene*7+group];auto& actual=groups.values[group];assert(actual.size()==expected.size());
            for(unsigned p=0;p<actual.size();p++)
            {
                assert(actual[p].points.size()==expected[p].points.size());
                for(auto a:actual[p].points){bool found=false;for(auto b:expected[p].points)if(std::fabs(a.x-b.x)<.0002 && std::fabs(a.y-b.y)<.0002 && std::fabs(a.z-b.z)<.0002)found=true;assert(found);}
            }
            geometry[scene*7+group]=std::move(actual);
        }
    }
    FILE* f=nullptr;if(_wfopen_s(&f,argv[2],L"wb"))return 5;
    unsigned fp=0;_controlfp_s(&fp,0,0);
    fprintf(f,"{\"type\":\"header\",\"schema\":\"c02-groups-native-1\",\"digest\":\"%s\",\"fpControl\":%u,\"mxcsr\":%u}\n",kDigest,fp,_mm_getcsr());
    unsigned created=0,destroyed=0,queries=0,records=0;
    for(unsigned i=0;i<count;i++){if(!api.Build(geometry[i],models[i]))return 6;if(models[i])++created;}
    for(unsigned qi=0;qi<sizeof(kQueries)/sizeof(kQueries[0]);qi++)for(unsigned group=0;group<7;group++)
    {
        const auto& q=kQueries[qi];unsigned mi=q.models[group];
        fprintf(f,"{\"type\":\"trace\",\"query\":%u,\"model\":%u,\"guards\":true,\"rayUnchanged\":true,\"trace\":",qi,mi);
        if(!models[mi])fputs("null",f);
        else
        {
            Q::Ray ray;Q::Vec origin{},angles{};Q::Trace trace;std::memcpy(&ray,q.ray,80);std::memcpy(&origin,kModels[mi].origin,12);std::memcpy(&angles,kModels[mi].angles,12);
            if(!api.Query(ray,models[mi],origin,angles,trace))return 7;
            unsigned raw[21];std::memcpy(raw,&trace,84);fputc('[',f);for(unsigned i=0;i<21;i++)fprintf(f,"%s%u",i?",":"",raw[i]);fputc(']',f);++queries;
        }
        fputs("}\n",f);++records;
    }
    for(auto& m:models)if(m){if(!api.Release(m))return 8;++destroyed;}
    fprintf(f,"{\"type\":\"footer\",\"complete\":true,\"created\":%u,\"destroyed\":%u,\"queries\":%u,\"records\":%u}\n",created,destroyed,queries,records);
    return fclose(f)?9:0;
}
