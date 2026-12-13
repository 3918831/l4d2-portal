#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <initializer_list>
#include "../src/Portal/PortalLocalEnvironment.h"
#include "../src/Portal/PortalStaticQuery.h"
#include "../src/Portal/PortalBrushMetadata.h"
#include "../src/Portal/PortalQueryConsumers.h"
#include "../src/Portal/PortalTerrainOracle.h"
#include "../src/Portal/PortalDisplacement.h"
namespace G=PortalGroupGeometry;namespace Q=PortalQueryComparisonPolicy;namespace N=PortalGroupNative;
namespace E=PortalLocalEnvironment;namespace S=PortalStaticQuery;
template<class T>void SetWords(T& value,std::initializer_list<unsigned> words)
{assert(sizeof(value)==words.size()*4);std::memcpy(&value,words.begin(),sizeof(value));}
template<class T>void SetVector(std::vector<T>& value,std::initializer_list<unsigned> words)
{assert(words.size()*4%sizeof(T)==0);value.resize(words.size()*4/sizeof(T));std::memcpy(value.data(),words.begin(),words.size()*4);}
struct Shot
{unsigned direction,sequence,kind,mask,status,selected;const char* surface;unsigned ray[20],candidate[21],original[21];};
#include "production_fixture.h"
static void Words(FILE* file,const Q::Trace& trace)
{unsigned words[21];std::memcpy(words,&trace,sizeof(trace));fputc('[',file);for(unsigned i=0;i<21;++i)fprintf(file,"%s%u",i?",":"",words[i]);fputc(']',file);}
static bool Loaded(HMODULE module,const wchar_t* bin,const wchar_t* name)
{wchar_t expected[2048],actual[2048];swprintf_s(expected,L"%s\\%s",bin,name);return module&&GetModuleFileNameW(module,actual,2048)&&!_wcsicmp(expected,actual);}
// Replay adapter only. The real Environment, attribution resolver and query
// coordinator consume the saved post-preparation values; no borrowed model or
// pointer from the game is used, and baked remote geometry is not transformed.
struct Backend:S::Backend
{
    E::Environment& environment;const E::Snapshot& values;FILE* log;bool adaptTerrain;unsigned sequence=0,nativeQueries=0;
    Backend(E::Environment& e,const E::Snapshot& v,FILE* f,bool adapt):environment(e),values(v),log(f),adaptTerrain(adapt){}
    bool Current(S::Version v)const override
    {return v.map==values.version.map&&v.pair==values.version.pair&&environment.CurrentPhase()==E::Phase::Ready;}
    bool Trace(const S::Item& item,const Q::Ray& ray,const G::Pose& pose,S::Hit& out)override
    {
        ++nativeQueries;
        if(environment.QueryModelAt(values.version,item.model,ray,{float(pose.origin.x),float(pose.origin.y),float(pose.origin.z)},
            {float(pose.angles.x),float(pose.angles.y),float(pose.angles.z)},out.trace)!=E::Status::Ok)return false;
        const auto raw=out.trace;
        const auto& pieces=values.models[item.model].pieces;
        if(!item.faces.empty()&&out.trace.fraction==1&&!out.trace.startsolid&&!out.trace.allsolid
            &&PortalBrushMetadata::CenterSegmentMayIntersect(pieces,ray,pose))return false;
        if(!item.faces.empty())out.surface=PortalBrushMetadata::ResolveTrace(pieces,item,ray,pose,out.trace);
        else if(adaptTerrain&&item.kind==S::Kind::Displacement
            &&!PortalDisplacement::ResolveTrace(values.models[item.model].triangles,ray,pose,out.trace))return false;
        if(out.trace.fraction<1||out.trace.startsolid||out.trace.allsolid)
        {
            fprintf(log,"{\"type\":\"native-hit\",\"sequence\":%u,\"model\":%u,\"kind\":%u,\"source\":%u,\"surface\":%u,\"trace\":",sequence,item.model,unsigned(item.kind),item.sourceIndex,out.surface);
            Words(log,raw);fputs(",\"attributedTrace\":",log);Words(log,out.trace);fputs("}\n",log);
        }
        return true;
    }
    S::Filter FilterProp(const S::Item&,Q::Word)override{return S::Filter::Unavailable;}
};
static bool Equal(Q::Trace a,Q::Trace b)
{
    // Addresses are domain-local. Floating signed zero has identical behavior.
    a.entity=a.entity?1:0;b.entity=b.entity?1:0;a.surface=b.surface=0;
    const auto normalize=[](Q::Trace& t){for(auto& v:t.start)if(v==0)v=0;for(auto& v:t.end)if(v==0)v=0;
        for(auto& v:t.normal)if(v==0)v=0;if(t.distance==0)t.distance=0;};
    normalize(a);normalize(b);return !std::memcmp(&a,&b,sizeof(a));
}
static bool TerrainEqual(Q::Trace a,Q::Trace b,unsigned kind)
{
    if(a.fraction==1&&b.fraction==1&&!a.startsolid&&!b.startsolid&&!a.allsolid&&!b.allsolid
        &&!a.contents&&!b.contents&&!a.entity&&!b.entity)
    {
        // CM_PostStab clears the hit but leaves its scratch plane/material.
        // These fields are not a collision on either side; keep raw logs.
        for(auto& n:b.normal)n=0;b.distance=0;b.planeMeta=0;b.surfaceProps=b.surfaceFlags=0;
    }
    else if(kind<2&&!a.startsolid&&!b.startsolid&&!a.allsolid&&!b.allsolid)
    {
        // Portal's VPhysics path retains its 1/32 skin for a point. Hull
        // endpoints match within float roundoff; no broad catch-all tolerance.
        if(std::fabs(a.fraction-b.fraction)>(kind==0?.001f:2e-6f)||std::fabs(a.distance-b.distance)>2e-4f)return false;
        for(unsigned i=0;i<3;++i)
        {
            if(std::fabs(a.normal[i]-b.normal[i])>2e-6f||std::fabs(a.end[i]-b.end[i])>(kind==0?.04f:.001f))return false;
            a.normal[i]=b.normal[i];a.end[i]=b.end[i];
        }
        a.distance=b.distance;a.fraction=b.fraction;
    }
    return Equal(a,b);
}
int wmain(int argc,wchar_t** argv)
{
    if(argc!=4)return 2;const bool baseline=!std::wcscmp(argv[3],L"baseline");
    const bool terrain=!std::wcscmp(argv[3],L"terrain");
    if(!baseline&&!terrain&&std::wcscmp(argv[3],L"fixed"))return 2;
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);SetDllDirectoryW(argv[1]);
    wchar_t path[2048];swprintf_s(path,L"%s\\vphysics.dll",argv[1]);const auto module=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    assert(Loaded(module,argv[1],L"vphysics.dll")&&Loaded(GetModuleHandleW(L"tier0.dll"),argv[1],L"tier0.dll")
        &&Loaded(GetModuleHandleW(L"vstdlib.dll"),argv[1],L"vstdlib.dll"));
    assert(!GetModuleHandleW(L"engine.dll")&&!GetModuleHandleW(L"client.dll")&&!GetModuleHandleW(L"server.dll"));
    auto factory=reinterpret_cast<void*(__cdecl*)(const char*,int*)>(GetProcAddress(module,"CreateInterface"));
    N::Adapter native;assert(factory&&native.Bind(factory("VPhysicsCollision007",nullptr),reinterpret_cast<std::uintptr_t>(module))
        &&native.BindTriangles(reinterpret_cast<std::uintptr_t>(module)));
    FILE* log=nullptr;assert(!_wfopen_s(&log,argv[2],L"wb"));
    unsigned failures=0,logical=0,complete=0,created=0,destroyed=0,nativeQueries=0,terrainQueries=0,terrainAgreements=0,terrainExact=0,grounds=0,positions=0;
    for(unsigned direction=0;direction<2;++direction)
    {
        E::Snapshot values;S::Scene scene;
        if(direction)LoadSnapshot_1(values,scene);else LoadSnapshot_0(values,scene);
        if(!baseline)for(auto& item:scene.items)if(item.kind==S::Kind::Displacement)
        {
            // Old captures retain raw packed flags and their historical wrong
            // published metadata. Rebind only metadata through production Build.
            const auto rebuilt=PortalDisplacement::Build(values.models[item.model].triangles,true,item.group);
            assert(rebuilt.ready&&rebuilt.batches.size()==1);item.surfaces=rebuilt.batches[0].item.surfaces;
        }
        assert(S::ValidScene(scene));
        for(const auto& item:scene.items)assert(PortalBrushMetadata::ValidBinding(values.models[item.model].pieces,item,scene.version.map));
        E::Environment environment(native);assert(environment.Prepare(values,[](const E::Snapshot&){return true;})==E::Status::Ok);
        assert(environment.Publish(values.version)==E::Status::Ok);Backend backend(environment,values,log,!baseline);
        for(const auto& shot:kShots)if(shot.direction==direction)
        {
            S::Request request;request.version=scene.version;request.world={S::P::Domain::Client,scene.version.map,0x12345000};request.mask=shot.mask;
            std::memcpy(&request.ray,shot.ray,80);backend.sequence=shot.sequence;
            const auto result=S::Query(scene,request,backend);++logical;complete+=result.status==S::Status::CompleteStatic;
            Q::Trace expected;std::memcpy(&expected,shot.candidate,84);
            bool okay=unsigned(result.status)==shot.status&&result.selected==shot.selected&&result.surfaceName==shot.surface&&Equal(result.trace,expected);
            if(!baseline&&shot.kind==2)
            {
                std::memcpy(&expected,shot.original,84);
                okay=result.status==S::Status::CompleteStatic&&result.selected!=UINT32_MAX&&result.surfaceName=="**empty**"&&Equal(result.trace,expected);
            }
            else if(!baseline&&expected.fraction<1)
            {
                std::memcpy(&expected,shot.original,84);
                okay=result.status==S::Status::CompleteStatic&&result.selected==shot.selected&&result.surfaceName==shot.surface&&Equal(result.trace,expected);
            }
            failures+=!okay;
            fprintf(log,"{\"type\":\"result\",\"sequence\":%u,\"kind\":%u,\"status\":%u,\"selected\":%u,\"queries\":%u,\"matchesExpectation\":%s,\"reason\":\"%s\",\"trace\":",shot.sequence,shot.kind,unsigned(result.status),result.selected,result.queries,okay?"true":"false",result.reason);
            Words(log,result.trace);fputs("}\n",log);assert(!ferror(log)&&fflush(log)==0);
        }
        if(terrain)for(const auto& shot:kTerrainShots)if(shot.direction==direction)
        {
            S::Request request;request.version=scene.version;request.world={S::P::Domain::Client,scene.version.map,0x12345000};request.mask=shot.mask;
            std::memcpy(&request.ray,shot.ray,80);backend.sequence=1000+shot.sequence;
            const auto result=S::Query(scene,request,backend);Q::Trace original;std::memcpy(&original,shot.original,84);
            const bool okay=result.status==S::Status::CompleteStatic&&TerrainEqual(result.trace,original,shot.kind);
            ++terrainQueries;terrainAgreements+=okay;terrainExact+=Equal(result.trace,original);failures+=!okay;
            fprintf(log,"{\"type\":\"terrain-result\",\"direction\":%u,\"sequence\":%u,\"kind\":%u,\"status\":%u,\"selected\":%u,\"agreement\":%s,\"exactComparable\":%s,\"reason\":\"%s\",\"trace\":",direction,shot.sequence,shot.kind,unsigned(result.status),result.selected,okay?"true":"false",Equal(result.trace,original)?"true":"false",result.reason);
            Words(log,result.trace);fputs("}\n",log);
            if(shot.kind>=1)
            {
                namespace C=PortalQueryConsumers;
                const auto& r=request.ray;C::Sweep sweep;
                sweep.start={r.start[0]+r.offset[0],r.start[1]+r.offset[1],r.start[2]+r.offset[2]};
                sweep.end={sweep.start.x+r.delta[0],sweep.start.y+r.delta[1],sweep.start.z+r.delta[2]};
                sweep.mins={-r.extents[0]-r.offset[0],-r.extents[1]-r.offset[1],-r.extents[2]-r.offset[2]};
                sweep.maxs={r.extents[0]-r.offset[0],r.extents[1]-r.offset[1],r.extents[2]-r.offset[2]};
                C::Context context;context.current=[&]{return backend.Current(scene.version);};
                context.query=[&](const Q::Ray& ray,Q::Word mask){auto q=request;q.ray=ray;q.mask=mask;return S::Query(scene,q,backend);};
                C::Result consumed;bool accepted=false;unsigned maskCalls=0;
                if(shot.kind==1)
                {
                    C::GroundInput in;in.sweep=sweep;in.mask=shot.mask;consumed=C::Ground(in,context);++grounds;
                    accepted=consumed.status==C::Status::CompleteValue&&consumed.query.trace.entity
                        &&consumed.query.trace.normal[2]>=.7f&&consumed.query.trace.surfaceProps==original.surfaceProps
                        &&consumed.query.trace.disp==original.disp;
                }
                else
                {
                    consumed=C::Position(sweep,context,[&](Q::Word& mask){++maskCalls;mask=shot.mask;return true;},
                        [](Q::Word world,Q::Word& handle){if(world!=0x12345000)return false;handle=0;return true;});++positions;
                    const Q::Word expected=(original.contents&shot.mask)&&original.entity?0:UINT32_MAX;
                    accepted=consumed.status==C::Status::CompleteValue&&maskCalls==2&&consumed.handle==expected;
                }
                failures+=!accepted;
                fprintf(log,"{\"type\":\"consumer-value\",\"direction\":%u,\"sequence\":%u,\"kind\":%u,\"ground\":%s,\"calls\":%u,\"handle\":%u,\"maskCalls\":%u,\"matchesExpectation\":%s}\n",direction,shot.sequence,shot.kind,shot.kind==1?"true":"false",consumed.calls,consumed.handle,maskCalls,accepted?"true":"false");
            }
        }
        if(!baseline&&!terrain)
        {
            const auto terrainCases=PortalTerrainOracle::Plan(LoadTerrain(direction),scene.coverage[0].bounds,kShots[0].mask);
            unsigned index=0;
            for(const auto& test:terrainCases)
            {
                S::Request request;request.version=scene.version;request.world={S::P::Domain::Client,scene.version.map,0x12345000};
                request.mask=kShots[0].mask;request.ray=test.ray;backend.sequence=1000+direction*12+index++;
                const auto result=S::Query(scene,request,backend);
                fprintf(log,"{\"type\":\"terrain-proposal\",\"direction\":%u,\"source\":%llu,\"primitive\":%u,\"kind\":%u,\"status\":%u,\"selected\":%u,\"reason\":\"%s\",\"trace\":",direction,test.source,test.primitive,test.kind,unsigned(result.status),result.selected,result.reason);
                Words(log,result.trace);fputs("}\n",log);
            }
        }
        assert(environment.Retire()==E::Status::Ok);created+=environment.LastReport().created;destroyed+=environment.LastReport().destroyed;
        nativeQueries+=backend.nativeQueries;
    }
    fprintf(log,"{\"type\":\"summary\",\"logical\":%u,\"complete\":%u,\"nativeQueries\":%u,\"created\":%u,\"destroyed\":%u,\"failures\":%u,\"terrainQueries\":%u,\"terrainAgreements\":%u,\"terrainExact\":%u,\"groundValues\":%u,\"positionValues\":%u}\n",logical,complete,nativeQueries,created,destroyed,failures,terrainQueries,terrainAgreements,terrainExact,grounds,positions);
    assert(!ferror(log)&&fclose(log)==0);std::printf("Production replay: %u queries, %u complete, %u native, models %u/%u, failures %u\n",logical,complete,nativeQueries,created,destroyed,failures);
    return failures?1:0;
}
