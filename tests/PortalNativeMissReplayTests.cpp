#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <cstdio>
#include <cwchar>
#include <cmath>
#include <io.h>
#include "../src/Portal/PortalStaticNative.h"
#include "../src/Portal/PortalStaticGeometry.h"
namespace G=PortalGroupGeometry;namespace Q=PortalQueryComparisonPolicy;namespace N=PortalGroupNative;
template<class T,std::size_t Count>void CopyWords(std::vector<T>& out,const unsigned (&words)[Count])
{static_assert(sizeof(words)%sizeof(T)==0);out.resize(sizeof(words)/sizeof(T));std::memcpy(out.data(),words,sizeof words);}
#include "miss_fixture.h"
template<class T>void Words(FILE* f,const T* data,std::size_t count)
{assert((sizeof(T)*count)%4==0);std::vector<unsigned> words(sizeof(T)*count/4);if(count)std::memcpy(words.data(),data,sizeof(T)*count);
 fprintf(f,"[");for(unsigned i=0;i<words.size();++i)fprintf(f,"%s%u",i?",":"",words[i]);fprintf(f,"]");}
template<class T>void Words(FILE* f,const std::vector<T>& data){Words(f,data.data(),data.size());}
void Flush(FILE* f){assert(!ferror(f)&&!fflush(f)&&!_commit(_fileno(f)));}
void Save(FILE* f,const char* tag,const std::vector<G::Piece>& pieces)
{
    fprintf(f,"{\"type\":\"model-input\",\"tag\":\"%s\",\"pieces\":[",tag);
    for(unsigned i=0;i<pieces.size();++i){const auto& p=pieces[i];fprintf(f,"%s{\"vertices\":",i?",":"");Words(f,p.vertices);
        fprintf(f,",\"lines\":");Words(f,p.lines);fprintf(f,",\"refs\":");Words(f,p.refs);fprintf(f,",\"polygons\":");Words(f,p.polygons);fprintf(f,"}");}
    fprintf(f,"]}\n");Flush(f);
}
bool Loaded(HMODULE m,const wchar_t* bin,const wchar_t* name)
{wchar_t expected[2048],actual[2048];swprintf_s(expected,L"%s\\%s",bin,name);return m&&GetModuleFileNameW(m,actual,2048)&&!_wcsicmp(expected,actual);}
int wmain(int argc,wchar_t** argv)
{
    if(argc<3||argc>4)return 1;const int only=argc==4?_wtoi(argv[3]):-1;
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);SetDllDirectoryW(argv[1]);
    wchar_t path[2048];swprintf_s(path,L"%s\\vphysics.dll",argv[1]);auto module=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    assert(Loaded(module,argv[1],L"vphysics.dll")&&Loaded(GetModuleHandleW(L"tier0.dll"),argv[1],L"tier0.dll")&&Loaded(GetModuleHandleW(L"vstdlib.dll"),argv[1],L"vstdlib.dll"));
    assert(!GetModuleHandleW(L"engine.dll")&&!GetModuleHandleW(L"client.dll")&&!GetModuleHandleW(L"server.dll"));
    auto factory=reinterpret_cast<void*(__cdecl*)(const char*,int*)>(GetProcAddress(module,"CreateInterface"));assert(factory);
    const auto base=reinterpret_cast<std::uintptr_t>(module);void* api=factory("VPhysicsCollision007",nullptr);
    N::Adapter native;PortalStaticNative::Extractor extractor;assert(native.Bind(api,base)&&extractor.Bind(api,base));
    FILE* log=nullptr;assert(!_wfopen_s(&log,argv[2],L"wb"));
    unsigned created=0,released=0,queries=0,hits=0,misses=0,next=0;
    auto build=[&](const char* tag,const std::vector<G::Piece>& pieces){Save(log,tag,pieces);void* model=nullptr;
        const bool ok=native.Build(pieces,model);fprintf(log,"{\"type\":\"build\",\"tag\":\"%s\",\"ok\":%s,\"stage\":\"%s\",\"reason\":\"%s\"}\n",tag,ok?"true":"false",N::Name(native.failure.stage),N::Name(native.failure.reason));Flush(log);assert(ok);++created;return model;};
    auto query=[&](const char* tag,unsigned kind,Q::Ray ray,void* model,Q::Vec origin,Q::Vec angles)
    {
        const unsigned id=next++;if(only>=0&&id!=unsigned(only))return;
        fprintf(log,"{\"type\":\"query\",\"id\":%u,\"tag\":\"%s\",\"hull\":%u,\"ray\":",id,tag,kind);Words(log,&ray,1);
        fprintf(log,",\"origin\":");Words(log,&origin,1);fprintf(log,",\"angles\":");Words(log,&angles,1);fprintf(log,"}\n");Flush(log);
        printf("BEGIN query %u %s hull=%u\n",id,tag,kind);fflush(stdout);
        Q::Trace trace;const bool ok=native.Query(ray,model,origin,angles,trace);++queries;
        const bool hit=trace.fraction<1||trace.startsolid||trace.allsolid;if(hit)++hits;else ++misses;
        fprintf(log,"{\"type\":\"result\",\"id\":%u,\"ok\":%s,\"hit\":%s,\"trace\":",id,ok?"true":"false",hit?"true":"false");Words(log,&trace,1);fprintf(log,"}\n");Flush(log);
        printf("END query %u ok=%u fraction=%.9g start=%u all=%u\n",id,ok,trace.fraction,trace.startsolid,trace.allsolid);fflush(stdout);assert(ok);
    };
    const auto pose=G::Link({},{{23,31,17},{37,63,51}});
    const Q::Vec origin{float(pose.origin.x),float(pose.origin.y),float(pose.origin.z)},angles{float(pose.angles.x),float(pose.angles.y),float(pose.angles.z)};
    const auto matrix=G::Rotation({angles.x,angles.y,angles.z});
    auto input=SavedPiece();void* original=build("saved",{input});
    for(unsigned h=0;h<2;++h)query("exact-saved",h,SavedRay(h),original,origin,angles);
    for(unsigned h=0;h<2;++h){auto ray=SavedRay(h);for(unsigned a=0;a<3;++a){ray.start[a]=a==2?50.f:0.f;ray.delta[a]=a==2?-100.f:0.f;}query("axis-control",h,ray,original,{},{});}
    std::vector<G::Piece> extracted;assert(extractor.Copy(original,extracted));Save(log,"extracted",extracted);
    assert(extracted.size()==1);G::V lo,hi;G::Bounds(extracted[0],lo,hi);
    fprintf(log,"{\"type\":\"extracted-bounds\",\"vertices\":%zu,\"planes\":%zu,\"lo\":[%.9g,%.9g,%.9g],\"hi\":[%.9g,%.9g,%.9g]}\n",extracted[0].vertices.size(),extracted[0].planes.size(),lo.x,lo.y,lo.z,hi.x,hi.y,hi.z);Flush(log);
    G::Piece baked;assert(PortalStaticGeometry::TransformConvex(input,matrix,{origin.x,origin.y,origin.z},baked));void* world=build("baked-world",{baked});
    for(unsigned h=0;h<2;++h)query("baked-world",h,SavedRay(h),world,{},{});
    for(unsigned h=0;h<2;++h){auto ray=SavedRay(h);for(unsigned a=0;a<3;++a)ray.start[a]-=a==0?origin.x:a==1?origin.y:origin.z;query("zero-translation",h,ray,original,{},angles);}
    for(unsigned h=0;h<2;++h){auto ray=SavedRay(h);for(unsigned a=0;a<3;++a){ray.start[a]+=ray.delta[a];ray.delta[a]=-ray.delta[a];}query("reverse",h,ray,original,origin,angles);}
    for(float shift:{-.01f,-.0001f,.0001f,.01f,1.f})for(unsigned h=0;h<2;++h)
    {auto ray=SavedRay(h);const auto offset=G::Apply(matrix,{shift,0,0});for(unsigned a=0;a<3;++a)ray.start[a]+=float(offset[a]);
        char tag[64];sprintf_s(tag,"tangent-x-%.9g",shift);query(tag,h,ray,original,origin,angles);}
    auto ray=SavedRay(0);G::V start{},delta{};
    for(unsigned a=0;a<3;++a)for(unsigned b=0;b<3;++b){start[a]+=matrix.row[b][a]*(ray.start[b]-(b==0?origin.x:b==1?origin.y:origin.z));delta[a]+=matrix.row[b][a]*ray.delta[b];}
    for(unsigned a=0;a<3;++a){ray.start[a]=float(start[a]);ray.delta[a]=float(delta[a]);}query("inverse-point",0,ray,original,{},{});
    void* copied=build("extracted-rebuilt",extracted);for(unsigned h=0;h<2;++h)query("extracted-rebuilt",h,SavedRay(h),copied,origin,angles);
    for(unsigned h=0;h<2;++h)query("exact-repeat",h,SavedRay(h),original,origin,angles);
    for(auto model:{copied,world,original}){assert(native.Release(model));++released;}
    assert(!native.poisoned&&!extractor.poisoned&&!extractor.retained&&created==released&&extractor.created==extractor.released);
    fprintf(log,"{\"type\":\"summary\",\"queries\":%u,\"hits\":%u,\"misses\":%u,\"modelsCreated\":%u,\"modelsReleased\":%u,\"polyCreated\":%u,\"polyReleased\":%u}\n",queries,hits,misses,created,released,extractor.created,extractor.released);Flush(log);assert(!fclose(log));
    printf("Diagnosis: %u queries, %u hits, %u misses, models %u/%u, poly %u/%u.\n",queries,hits,misses,created,released,extractor.created,extractor.released);
}
