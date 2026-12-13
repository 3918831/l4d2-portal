#define NOMINMAX
#include <Windows.h>
#include <io.h>
#include <cstdio>
#include <cwchar>
#include <cstring>
#include "fixtures/PortalStudioContentsFixture.h"
#include "fixtures/PortalStudioCacheFixture.h"
#include "../src/Portal/PortalStaticNative.h"
#include "../src/Portal/PortalPhysicalTraceValue.h"
namespace S=PortalStudioContents;namespace C=PortalStudioCache;namespace E=PortalStaticNative;
namespace N=PortalGroupNative;namespace G=N::G;namespace Q=N::Q;namespace V=PortalPhysicalTraceValue;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
static bool Loaded(HMODULE m,const wchar_t* bin,const wchar_t* name)
{wchar_t expected[2048],actual[2048];swprintf_s(expected,L"%s\\%s",bin,name);return m&&GetModuleFileNameW(m,actual,2048)&&!_wcsicmp(expected,actual);}
struct Owned{N::Adapter& native;void* model=nullptr;~Owned(){if(model)std::printf("Owned model released=%u\n",unsigned(native.Release(model)));}};
struct File{FILE* value=nullptr;~File(){if(value)std::fclose(value);}};
static const unsigned ids[]{0,1,2,128};
static const unsigned words[][4]{{0x80000001,1,2,0x80000000},{0x20,0x80000001,0,3},{0,2,0xffffffff,0x20}};
static Q::Ray Ray(unsigned path,unsigned extent)
{
 Q::Ray r;const float starts[]{-40,40,-22,-22,-7,8,23,-40};r.start[0]=starts[path];r.start[1]=path==7?20.f:0.f;
 r.delta[0]=path==1?-80.f:path==2?0.f:40.f-r.start[0];
 if(extent){r.extents[0]=extent==1?.0002f:1.f;r.extents[1]=extent==1?.0004f:2.f;r.extents[2]=extent==1?.0006f:3.f;}
 r.offset[0]=3;r.offset[1]=-4;r.offset[2]=5;r.isRay=extent!=2;r.swept=path!=2;return r;
}
static void Trace(FILE* f,const Q::Trace& t)
{
 std::fprintf(f,"{\"fraction\":%.17g,\"contents\":%u,\"inside\":%u,\"allsolid\":%u,\"left\":%.17g,\"start\":[%.17g,%.17g,%.17g],\"end\":[%.17g,%.17g,%.17g],\"normal\":[%.17g,%.17g,%.17g],\"distance\":%.17g,\"planeMeta\":%u,\"surfaceProps\":%u,\"surfaceFlags\":%u}",
  double(t.fraction),t.contents,t.startsolid,t.allsolid,double(t.left),double(t.start[0]),double(t.start[1]),double(t.start[2]),double(t.end[0]),double(t.end[1]),double(t.end[2]),double(t.normal[0]),double(t.normal[1]),double(t.normal[2]),double(t.distance),t.planeMeta,unsigned(t.surfaceProps),unsigned(t.surfaceFlags));
}
int wmain(int argc,wchar_t** argv)
{
 std::setvbuf(stdout,nullptr,_IONBF,0);CHECK(argc==3);SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);SetDllDirectoryW(argv[1]);
 wchar_t path[2048];swprintf_s(path,L"%s\\vphysics.dll",argv[1]);auto physics=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
 swprintf_s(path,L"%s\\engine.dll",argv[1]);auto engine=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
 CHECK(Loaded(physics,argv[1],L"vphysics.dll")&&Loaded(engine,argv[1],L"engine.dll")&&Loaded(GetModuleHandleW(L"tier0.dll"),argv[1],L"tier0.dll")&&Loaded(GetModuleHandleW(L"vstdlib.dll"),argv[1],L"vstdlib.dll"));
 CHECK(!GetModuleHandleW(L"client.dll")&&!GetModuleHandleW(L"server.dll"));
 auto factory=reinterpret_cast<void*(__cdecl*)(const char*,int*)>(GetProcAddress(physics,"CreateInterface"));void* api=factory?factory("VPhysicsCollision007",nullptr):nullptr;
 N::Adapter native;E::Extractor extract;const auto base=reinterpret_cast<std::uintptr_t>(physics);CHECK(native.Bind(api,base)&&extract.Bind(api,base));
 auto table=*reinterpret_cast<void***>(api);CHECK(table[5]==reinterpret_cast<void*>(base+0x813d0)&&table[30]==reinterpret_cast<void*>(base+0x83280)&&table[36]==reinterpret_cast<void*>(base+0x81430));
 using Set=void(__thiscall*)(void*,void*,unsigned);const auto set=reinterpret_cast<Set>(table[5]);
 using Enumerate=int(__thiscall*)(void*,void*,void**,int);const auto enumerate=reinterpret_cast<Enumerate>(table[30]);
 using Query=void(__thiscall*)(void*,const Q::Ray&,unsigned,void*,void*,const Q::Vec&,const Q::Vec&,Q::Trace&);const auto query=reinterpret_cast<Query>(table[36]);
 // Frozen engine177780 callback: vptr+0, studio header+4, int ID at stack+4.
 void* callbackTable[]{reinterpret_cast<void*>(reinterpret_cast<std::uintptr_t>(engine)+0x177780)};
 struct Info{void** table;void* header;};static_assert(sizeof(Info)==8,"frozen engine callback object");
 using Contents=unsigned(__thiscall*)(void*,int);const auto contentsCall=reinterpret_cast<Contents>(callbackTable[0]);
 File file;CHECK(!_wfopen_s(&file.value,argv[2],L"wb")&&file.value);auto f=file.value;
 std::fprintf(f,"{\"type\":\"source\",\"boxes\":[[[-25,-5,-7],[-19,5,7]],[[-10,-5,-7],[-4,5,7]],[[5,-5,-7],[11,5,7]],[[20,-5,-7],[26,5,7]]],\"gameDataByCenter\":[0,1,2,128],\"headerIsFixture\":true,\"cacheIsFixture\":true,\"callbackIsNative\":true}\n");
 CHECK(!std::fflush(f)&&!_commit(_fileno(f)));Owned owned{native};
 CHECK(native.Build({G::Box({-25,-5,-7},{-19,5,7}),G::Box({-10,-5,-7},{-4,5,7}),G::Box({5,-5,-7},{11,5,7}),G::Box({20,-5,-7},{26,5,7})},owned.model));
 void* convexes[5]{};CHECK(enumerate(api,owned.model,convexes,5)==4);std::vector<G::Piece> geometry;CHECK(extract.Copy(owned.model,geometry)&&geometry.size()==4);
 unsigned order[4]{};
 for(unsigned i=0;i<4;++i)
 {double center=0;for(auto p:geometry[i].points)center+=p.x;center/=geometry[i].points.size();order[i]=center<-15?0:center<0?1:center<15?2:3;set(api,convexes[i],ids[order[i]]);}
 std::vector<E::ConvexInput> copied;CHECK(extract.CopyInputs(owned.model,copied)&&copied.size()==4);
 std::vector<unsigned> gameData;std::vector<std::vector<G::Vertex>> vertices;
 for(unsigned i=0;i<4;++i)
 {
  CHECK(copied[i].gameData==ids[order[i]]);gameData.push_back(copied[i].gameData);vertices.push_back(copied[i].geometry.vertices);
  std::fprintf(f,"{\"type\":\"copied\",\"piece\":%u,\"gameData\":%u,\"vertices\":[",i,copied[i].gameData);
  for(unsigned j=0;j<vertices.back().size();++j){const auto p=vertices.back()[j];std::fprintf(f,"%s[%.17g,%.17g,%.17g]",j?",":"",double(p.x),double(p.y),double(p.z));}std::fprintf(f,"]}\n");
 }
 unsigned cases=0,direct=0,classDifferences=0,contentsDifferences=0;
 for(unsigned variant=0;variant<3;++variant)
 {
  StudioContentsTest::Memory input(128);input.base=reinterpret_cast<std::uintptr_t>(input.bytes.data());
  input.Put<unsigned>(0x14c,words[variant][0]);input.Bone(0,words[variant][1]);input.Bone(1,words[variant][2]);input.Bone(127,words[variant][3]);
  StudioTest::Cache cache;cache.header=input.bytes.data();C::Adapter borrow(cache.Calls());S::Snapshot saved;std::vector<unsigned> resolved;
  CHECK(borrow.WithContents(17,[&](const C::Header&,const S::Snapshot& s){saved=s;return S::ResolveLegacy(s,gameData,resolved)?C::Use::Complete:C::Use::Unavailable;}));
  CHECK(cache.refs==3&&!cache.locks&&!borrow.Faulted());V::Model values;CHECK(V::PrepareContents(vertices,resolved,values));Info info{callbackTable,input.bytes.data()};
  std::fprintf(f,"{\"type\":\"header\",\"variant\":%u,\"length\":%d,\"boneOffset\":%d,\"boneCount\":%d,\"contents\":%u,\"surface\":%u,\"bones\":[",variant,saved.Header().length,saved.Header().boneOffset,saved.Header().boneCount,saved.Header().contents,unsigned(saved.Header().surface));
  for(unsigned i=0;i<saved.Bones().size();++i)std::fprintf(f,"%s%u",i?",":"",saved.Bones()[i]);std::fprintf(f,"]}\n");
  CHECK(!std::fflush(f)&&!_commit(_fileno(f)));
  for(unsigned id:ids){std::vector<unsigned> expected;CHECK(S::ResolveLegacy(saved,{id},expected));const auto actual=contentsCall(&info,int(id));CHECK(actual==expected[0]);++direct;
   std::fprintf(f,"{\"type\":\"callback\",\"variant\":%u,\"gameData\":%u,\"contents\":%u}\n",variant,id,actual);}
  for(unsigned mask:{0u,1u,2u,3u,0x20u,0x80000000u,0x80000001u,0xffffffffu})for(unsigned extent=0;extent<3;++extent)for(unsigned p=0;p<8;++p)
  {
   const auto ray=Ray(p,extent),original=ray;N::Guarded out;out.Reset();query(api,ray,mask,&info,owned.model,{},{},out.trace);
   V::Result result;CHECK(V::QueryContents(values,{},ray,mask,result));CHECK(out.Good()&&!std::memcmp(&ray,&original,sizeof(ray)));
   const auto& a=out.trace;const auto& b=result.trace;classDifferences+=(a.fraction<1)!=(b.fraction<1)||a.startsolid!=b.startsolid||a.allsolid!=b.allsolid;contentsDifferences+=a.contents!=b.contents;
   std::fprintf(f,"{\"type\":\"query\",\"seq\":%u,\"variant\":%u,\"mask\":%u,\"extent\":%u,\"path\":%u,\"valuePiece\":%u,\"native\":",++cases,variant,mask,extent,p,result.piece);Trace(f,a);std::fprintf(f,",\"value\":");Trace(f,b);std::fprintf(f,"}\n");
  }
 }
 CHECK(native.Release(owned.model)&&!native.poisoned&&extract.created==extract.released&&!extract.retained&&!extract.poisoned);
 std::printf("Studio native contents: %u mixed queries, %u direct callbacks, classDifferences=%u contentsDifferences=%u; model1/1 polyhedra%u/%u; actual engine callback, fixture header/cache; no global writes.\n",cases,direct,classDifferences,contentsDifferences,extract.created,extract.released);
}
