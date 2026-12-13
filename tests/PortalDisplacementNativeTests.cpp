#define NOMINMAX
#include <Windows.h>
#include "../src/Portal/PortalGroupNative.h"
#include "../src/Portal/PortalStaticQueryOwner.h"
#include <cassert>
#include <cstdio>
namespace N=PortalGroupNative;namespace G=PortalGroupGeometry;namespace Q=PortalQueryComparisonPolicy;
int wmain(int argc,wchar_t** argv)
{
    assert(argc==3);SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);SetDllDirectoryW(argv[1]);
    wchar_t path[2048];swprintf_s(path,L"%s\\vphysics.dll",argv[1]);auto module=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);assert(module);
    wchar_t actual[2048];assert(GetModuleFileNameW(module,actual,2048)&&!_wcsicmp(path,actual));
    assert(!GetModuleHandleW(L"engine.dll")&&!GetModuleHandleW(L"client.dll")&&!GetModuleHandleW(L"server.dll"));
    auto factory=reinterpret_cast<void*(__cdecl*)(const char*,int*)>(GetProcAddress(module,"CreateInterface"));assert(factory);
    N::Adapter a;assert(a.Bind(factory("VPhysicsCollision007",nullptr),reinterpret_cast<std::uintptr_t>(module))&&a.BindTriangles(reinterpret_cast<std::uintptr_t>(module)));
    FILE* log=nullptr;assert(!_wfopen_s(&log,argv[2],L"wb"));
    PortalStaticGeometry::Triangle t;t.points={G::V{-100,-100,0},{0,100,0},{100,-100,0}};
    fprintf(log,"{\"type\":\"input\",\"points\":[[-100,-100,0],[0,100,0],[100,-100,0]],\"nativeMaterial\":0}\n");assert(!fflush(log));
    void* model=nullptr;assert(a.BuildTriangles({t},model));unsigned queries=0;
    auto query=[&](const char* name,float x,float z,float dz,bool hull,bool expectHit)
    {
        Q::Ray ray{};ray.start[0]=x;ray.start[2]=z;ray.delta[2]=dz;ray.isRay=!hull;ray.swept=dz!=0;
        if(hull){ray.extents[0]=ray.extents[1]=2;ray.extents[2]=3;}
        fprintf(log,"{\"type\":\"query\",\"name\":\"%s\",\"x\":%.9g,\"z\":%.9g,\"dz\":%.9g,\"extents\":[%u,%u,%u]}\n",name,x,z,dz,hull?2:0,hull?2:0,hull?3:0);assert(!fflush(log));
        Q::Trace trace;assert(a.Query(ray,model,{}, {},trace));++queries;const bool hit=trace.fraction<1||trace.startsolid||trace.allsolid;
        fprintf(log,"{\"type\":\"result\",\"name\":\"%s\",\"fraction\":%.9g,\"startsolid\":%u,\"allsolid\":%u,\"normal\":[%.9g,%.9g,%.9g],\"expectedHit\":%s}\n",name,trace.fraction,trace.startsolid,trace.allsolid,trace.normal[0],trace.normal[1],trace.normal[2],expectHit?"true":"false");assert(!fflush(log));
        printf("%s: fraction=%.9g start=%u all=%u normalZ=%.9g\n",name,trace.fraction,trace.startsolid,trace.allsolid,trace.normal[2]);fflush(stdout);assert(hit==expectHit);
    };
    query("down-ray",0,20,-40,false,true);query("down-hull",0,20,-40,true,true);
    query("far-miss",120,20,-40,true,false);query("stationary-overlap",0,1,0,true,true);
    query("stationary-clear",0,10,0,true,false);query("reverse-hull",0,-20,40,true,true);
    assert(a.Release(model)&&!a.poisoned);
    {
        namespace E=PortalLocalEnvironment;namespace S=PortalStaticQuery;
        E::Snapshot input;input.version={1,1};input.mapName="synthetic-native-terrain";input.calibrated=true;
        input.completeKinds={E::AllStatic,E::AllStatic};input.aperture={PortalApertureQuery::Rectangle(60,80),PortalApertureQuery::Rectangle(60,80)};
        input.models.resize(2);input.models[0].pieces={G::Box({-500,-60,-80},{0,60,80})};
        t.source=4;t.contents=1;t.surface=300;t.triangleFlags=3<<6;input.models[1].triangles={t};
        S::Scene scene;scene.version={1,1};scene.calibrated=true;scene.aperture=input.aperture;
        scene.coverage[0]=scene.coverage[1]={S::All,{{-1024,-1024,-1024},{1024,1024,1024}}};
        S::Item hole;hole.model=0;hole.kind=S::Kind::Guide;hole.group=G::Hole;scene.items.push_back(hole);
        S::Item terrain;terrain.model=1;terrain.kind=S::Kind::Displacement;terrain.group=G::World;terrain.sourceIndex=4;
        terrain.contentsKnown=true;terrain.contents=1;terrain.surfaces={{true,"**displacement**",300,0,3}};scene.items.push_back(terrain);
        PortalStaticQueryOwner::Owner owned(a);
        assert(owned.Prepare(input,scene,[&](const E::Snapshot& saved,const S::Scene&){
            fprintf(log,"{\"type\":\"owner-input\",\"hole\":[[-500,-60,-80],[0,60,80]],\"triangleCount\":%zu,\"surface\":300,\"dispFlags\":3}\n",saved.models[1].triangles.size());return !fflush(log);})==E::Status::Ok);
        assert(owned.Publish({1,1})==E::Status::Ok);S::Request request;request.version={1,1};request.mask=1;
        request.world={PortalStaticMetadata::Domain::Client,1,0x1234};request.ray.start[0]=24;request.ray.start[2]=20;request.ray.delta[2]=-40;request.ray.swept=1;request.ray.extents[0]=request.ray.extents[1]=2;request.ray.extents[2]=3;
        auto hit=owned.Query(request);assert(hit.status==S::Status::CompleteStatic&&hit.selected==1&&hit.trace.normal[2]>.99f&&hit.trace.surfaceProps==300&&hit.trace.disp==3&&hit.trace.contents==1);
        request.ray.delta[2]=0;request.ray.start[2]=1;request.ray.swept=0;hit=owned.Query(request);
        assert(hit.status==S::Status::CompleteStatic&&hit.trace.startsolid&&hit.trace.allsolid&&hit.trace.surfaceProps==0
            &&hit.trace.disp==0&&hit.trace.left==0&&hit.surfaceName=="**empty**");
        assert(owned.Retire()==E::Status::Ok&&owned.LastReport().created==2&&owned.LastReport().destroyed==2);
        fputs("{\"type\":\"owner-summary\",\"queries\":2,\"modelsCreated\":2,\"modelsReleased\":2,\"surfaceProps\":300,\"dispFlags\":3}\n",log);
    }
    fprintf(log,"{\"type\":\"summary\",\"queries\":%u,\"modelsCreated\":1,\"modelsReleased\":1}\n",queries);assert(!fclose(log));
    puts("Native displacement: 6 direct + 2 owner cases passed, models 3/3, full surface 300 retained.");
}
