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
#include "../src/Portal/PortalDisplacement.h"
namespace G=PortalGroupGeometry;namespace Q=PortalQueryComparisonPolicy;namespace N=PortalGroupNative;
namespace E=PortalLocalEnvironment;namespace S=PortalStaticQuery;
template<class T>void SetWords(T& value,std::initializer_list<unsigned> words)
{assert(sizeof(value)==words.size()*4);std::memcpy(&value,words.begin(),sizeof(value));}
template<class T>void SetVector(std::vector<T>& value,std::initializer_list<unsigned> words)
{assert(words.size()*4%sizeof(T)==0);value.resize(words.size()*4/sizeof(T));std::memcpy(value.data(),words.begin(),words.size()*4);}
struct Shot
{unsigned direction,sequence,kind,mask,status,selected;const char* surface;unsigned ray[20],candidate[21],original[21];};
struct ParticipantShot
{unsigned entry,sequence,domain,mask,selected;bool remote;const char* surface;unsigned ray[20],candidate[21],original[21];};
#include "production_fixture.h"
#include "participant_fixture.h"
static void Words(FILE* f,const Q::Trace& t)
{unsigned w[21];std::memcpy(w,&t,84);fputc('[',f);for(unsigned i=0;i<21;++i)fprintf(f,"%s%u",i?",":"",w[i]);fputc(']',f);}
static bool Loaded(HMODULE module,const wchar_t* bin,const wchar_t* name)
{wchar_t expected[2048],actual[2048];swprintf_s(expected,L"%s\\%s",bin,name);return module&&GetModuleFileNameW(module,actual,2048)&&!_wcsicmp(expected,actual);}
static bool Equal(Q::Trace a,Q::Trace b)
{
    a.entity=a.entity?1:0;b.entity=b.entity?1:0;a.surface=b.surface=0;
    const auto zero=[](Q::Trace& t){for(auto& v:t.start)if(v==0)v=0;for(auto& v:t.end)if(v==0)v=0;
        for(auto& v:t.normal)if(v==0)v=0;if(t.distance==0)t.distance=0;};
    zero(a);zero(b);return !std::memcmp(&a,&b,84);
}
// Frozen post-bake data uses Environment directly; Owner::Prepare would bake
// remote pieces a second time. These are owned reconstructions, not game models.
struct Backend:S::Backend
{
    E::Environment& environment;const E::Snapshot& values;FILE* file;
    unsigned sequence=0,nativeQueries=0;const char* mode="captured";bool focused=false;
    Backend(E::Environment& e,const E::Snapshot& v,FILE* f):environment(e),values(v),file(f){}
    bool Current(S::Version v)const override
    {return v.map==values.version.map&&v.pair==values.version.pair&&environment.CurrentPhase()==E::Phase::Ready;}
    bool Trace(const S::Item& item,const Q::Ray& ray,const G::Pose& pose,S::Hit& out)override
    {
        ++nativeQueries;
        if(environment.QueryModelAt(values.version,item.model,ray,{float(pose.origin.x),float(pose.origin.y),float(pose.origin.z)},
            {float(pose.angles.x),float(pose.angles.y),float(pose.angles.z)},out.trace)!=E::Status::Ok)return false;
        const auto raw=out.trace;const auto& model=values.models[item.model];
        if(!item.faces.empty()&&out.trace.fraction==1&&!out.trace.startsolid&&!out.trace.allsolid
            &&PortalBrushMetadata::CenterSegmentMayIntersect(model.pieces,ray,pose))return false;
        if(!item.faces.empty())out.surface=PortalBrushMetadata::ResolveTrace(model.pieces,item,ray,pose,out.trace);
        else if(item.kind==S::Kind::Displacement&&!PortalDisplacement::ResolveTrace(model.triangles,ray,pose,out.trace))return false;
        if(focused&&(raw.fraction<1||raw.startsolid||raw.allsolid))
        {
            fprintf(file,"{\"type\":\"native-hit\",\"mode\":\"%s\",\"sequence\":%u,\"model\":%u,\"group\":%u,\"source\":%u,\"raw\":",mode,sequence,item.model,unsigned(item.group),item.sourceIndex);
            Words(file,raw);fputs(",\"resolved\":",file);Words(file,out.trace);fputs("}\n",file);
        }
        return true;
    }
    S::Filter FilterProp(const S::Item&,Q::Word)override{return S::Filter::Unavailable;}
};
int wmain(int argc,wchar_t** argv)
{
    if(argc!=3)return 2;
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);SetDllDirectoryW(argv[1]);
    wchar_t path[2048];swprintf_s(path,L"%s\\vphysics.dll",argv[1]);auto module=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    assert(Loaded(module,argv[1],L"vphysics.dll")&&Loaded(GetModuleHandleW(L"tier0.dll"),argv[1],L"tier0.dll")
        &&Loaded(GetModuleHandleW(L"vstdlib.dll"),argv[1],L"vstdlib.dll"));
    assert(!GetModuleHandleW(L"engine.dll")&&!GetModuleHandleW(L"client.dll")&&!GetModuleHandleW(L"server.dll"));
    auto factory=reinterpret_cast<void*(__cdecl*)(const char*,int*)>(GetProcAddress(module,"CreateInterface"));
    N::Adapter native;assert(factory&&native.Bind(factory("VPhysicsCollision007",nullptr),reinterpret_cast<std::uintptr_t>(module))
        &&native.BindTriangles(reinterpret_cast<std::uintptr_t>(module)));
    FILE* file=nullptr;assert(!_wfopen_s(&file,argv[2],L"wb"));
    unsigned shots=0,matches=0,created=0,destroyed=0,queries=0,noTubeMatches=0,controls=0;
    for(unsigned entry=0;entry<2;++entry)
    {
        E::Snapshot values;S::Scene scene;if(entry)LoadSnapshot_1(values,scene);else LoadSnapshot_0(values,scene);
        E::Environment environment(native);assert(environment.Prepare(values,[](const E::Snapshot&){return true;})==E::Status::Ok);
        assert(environment.Publish(values.version)==E::Status::Ok);Backend backend(environment,values,file);
        for(const auto& shot:kParticipantShots)if(shot.entry==entry)
        {
            assert(shot.domain==1||shot.domain==2);
            S::Request request;request.version=scene.version;request.domain=shot.domain==1?S::P::Domain::Server:S::P::Domain::Client;
            request.world={request.domain,scene.version.map,0x12345000};request.mask=shot.mask;std::memcpy(&request.ray,shot.ray,80);
            backend.sequence=shot.sequence;backend.mode="captured";backend.focused=entry==1&&(shot.sequence==41||shot.sequence==42||shot.sequence==49);
            const auto result=S::Query(scene,request,backend);Q::Trace expected;std::memcpy(&expected,shot.candidate,84);
            const bool okay=result.status==S::Status::CompleteStatic&&result.selected==shot.selected
                &&result.remoteRelevant==shot.remote&&result.surfaceName==shot.surface&&Equal(result.trace,expected);
            ++shots;matches+=okay;
            fprintf(file,"{\"type\":\"replay\",\"entry\":%u,\"sequence\":%u,\"equalCaptured\":%s,\"trace\":",entry,shot.sequence,okay?"true":"false");Words(file,result.trace);fputs("}\n",file);
            if(backend.focused)
            {
                auto control=scene;for(auto& item:control.items)if(item.group==G::Tube)item.contents=0;
                backend.mode="without-tube";const auto other=S::Query(control,request,backend);
                Q::Trace original;std::memcpy(&original,shot.original,84);
                // Only the brush hit is byte-comparable; native clear retains scratch surface.
                auto comparable=other.trace;
                // Only the recorded near-wall fractional roundoff is permitted;
                // endpoints, normals, surface and solid flags remain exact.
                if(std::fabs(comparable.fraction-original.fraction)<=2e-7f)comparable.fraction=original.fraction;
                const bool hostMatch=original.fraction==1?(other.trace.fraction==1&&!other.trace.startsolid&&!other.trace.allsolid)
                    :Equal(comparable,original);
                noTubeMatches+=hostMatch;
                fprintf(file,"{\"type\":\"without-tube\",\"sequence\":%u,\"matchesHost\":%s,\"selected\":%u,\"trace\":",shot.sequence,hostMatch?"true":"false",other.selected);
                Words(file,other.trace);fputs("}\n",file);
                for(unsigned variant=0;variant<5;++variant)
                {
                    auto ray=request.ray;Q::Vec offset{};
                    if(variant==1)ray.start[1]-=.125f;
                    if(variant==2)ray.delta[1]=-.603271484375f;
                    if(variant==3){ray.delta[0]=ray.delta[1]=ray.delta[2]=0;ray.swept=0;}
                    if(variant==4)offset.y=.03125f;
                    // Controls change one stated input. No product geometry or tolerance is changed.
                    fprintf(file,"{\"type\":\"control-input\",\"sequence\":%u,\"variant\":%u,\"startY\":%.9g,\"deltaY\":%.9g,\"modelOffsetY\":%.9g}\n",shot.sequence,variant,ray.start[1],ray.delta[1],offset.y);
                    assert(fflush(file)==0);Q::Trace trace;
                    assert(environment.QueryModelAt(values.version,322,ray,offset,{},trace)==E::Status::Ok);++controls;
                    fprintf(file,"{\"type\":\"control-result\",\"sequence\":%u,\"variant\":%u,\"trace\":",shot.sequence,variant);Words(file,trace);fputs("}\n",file);
                }
            }
        }
        assert(environment.Retire()==E::Status::Ok);created+=environment.LastReport().created;destroyed+=environment.LastReport().destroyed;queries+=backend.nativeQueries;
    }
    fprintf(file,"{\"type\":\"summary\",\"shots\":%u,\"matched\":%u,\"withoutTubeMatchesHost\":%u,\"controls\":%u,\"nativeQueries\":%u,\"created\":%u,\"destroyed\":%u}\n",shots,matches,noTubeMatches,controls,queries+controls,created,destroyed);
    assert(!ferror(file)&&fclose(file)==0);
    printf("Participant replay: %u/%u, without-tube host %u/3, controls %u, native %u, models %u/%u\n",matches,shots,noTubeMatches,controls,queries+controls,created,destroyed);
    return matches==shots&&noTubeMatches==3&&created==destroyed?0:1;
}
