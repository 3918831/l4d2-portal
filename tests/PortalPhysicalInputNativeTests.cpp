#define NOMINMAX
#include <Windows.h>
#include <io.h>
#include <cstdio>
#include <cwchar>
#include <cstring>
#include <algorithm>
#include "../src/Portal/PortalStaticNative.h"
#include "../src/Portal/PortalPhysicalTraceValue.h"
namespace S=PortalStaticNative;namespace N=PortalGroupNative;namespace G=N::G;namespace Q=N::Q;namespace V=PortalPhysicalTraceValue;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
static bool Loaded(HMODULE m,const wchar_t* bin,const wchar_t* name)
{wchar_t expected[2048],actual[2048];swprintf_s(expected,L"%s\\%s",bin,name);return m&&GetModuleFileNameW(m,actual,2048)&&!_wcsicmp(expected,actual);}
struct Owned
{
 N::Adapter& native;void* model=nullptr;
 ~Owned(){if(model)std::printf("Owned model released=%u\n",unsigned(native.Release(model)));}
};
struct File {FILE* value=nullptr;~File(){if(value)std::fclose(value);}};
static const unsigned ids[]{0,37,0x80000005u};
static const unsigned words[][3]{{1,2,0x80000000u},{0,3,0x80000001u},{0xffffffffu,0,0x20}};
class Contents
{
public:
 virtual unsigned Get(int data)
 {
  ++calls;for(unsigned i=0;i<3;++i)if(unsigned(data)==ids[i]){seen|=1u<<i;return words[variant][i];}
  unexpected=true;return 0;
 }
 unsigned variant=0,calls=0,seen=0;bool unexpected=false;
};
static Q::Ray Ray(unsigned path,unsigned extent)
{
 Q::Ray r;r.start[0]=path==1?30.f:path==2||path==3?-15.f:path==4?0.f:-30.f;
 r.start[1]=path==5?20.f:0.f;r.delta[0]=path==1?-60.f:path==2?0.f:path==3?45.f:path==4?30.f:60.f;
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
 wchar_t path[2048];swprintf_s(path,L"%s\\vphysics.dll",argv[1]);auto module=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
 CHECK(Loaded(module,argv[1],L"vphysics.dll")&&Loaded(GetModuleHandleW(L"tier0.dll"),argv[1],L"tier0.dll")&&Loaded(GetModuleHandleW(L"vstdlib.dll"),argv[1],L"vstdlib.dll"));
 CHECK(!GetModuleHandleW(L"engine.dll")&&!GetModuleHandleW(L"client.dll")&&!GetModuleHandleW(L"server.dll"));
 auto factory=reinterpret_cast<void*(__cdecl*)(const char*,int*)>(GetProcAddress(module,"CreateInterface"));void* api=factory?factory("VPhysicsCollision007",nullptr):nullptr;
 N::Adapter native;S::Extractor extract;const auto base=reinterpret_cast<std::uintptr_t>(module);CHECK(native.Bind(api,base)&&extract.Bind(api,base));
 auto table=*reinterpret_cast<void***>(api);CHECK(table[5]==reinterpret_cast<void*>(base+0x813d0)&&table[30]==reinterpret_cast<void*>(base+0x83280)&&table[36]==reinterpret_cast<void*>(base+0x81430));
 using Set=void(__thiscall*)(void*,void*,unsigned);const auto set=reinterpret_cast<Set>(table[5]);
 using Enumerate=int(__thiscall*)(void*,void*,void**,int);const auto enumerate=reinterpret_cast<Enumerate>(table[30]);
 using Query=void(__thiscall*)(void*,const Q::Ray&,unsigned,Contents*,void*,const Q::Vec&,const Q::Vec&,Q::Trace&);const auto query=reinterpret_cast<Query>(table[36]);
 File file;CHECK(!_wfopen_s(&file.value,argv[2],L"wb")&&file.value);auto f=file.value;
 std::fprintf(f,"{\"type\":\"source\",\"boxes\":[[[-18,-5,-7],[-12,5,7]],[[-3,-5,-7],[3,5,7]],[[12,-5,-7],[18,5,7]]],\"gameDataByCenter\":[0,37,2147483653]}\n");
 CHECK(!std::fflush(f)&&!_commit(_fileno(f)));Owned owned{native};
 CHECK(native.Build({G::Box({-18,-5,-7},{-12,5,7}),G::Box({-3,-5,-7},{3,5,7}),G::Box({12,-5,-7},{18,5,7})},owned.model));
 void* convexes[4]{};CHECK(enumerate(api,owned.model,convexes,4)==3);std::vector<G::Piece> ordinary;CHECK(extract.Copy(owned.model,ordinary)&&ordinary.size()==3);
 unsigned order[3]{};
 for(unsigned i=0;i<3;++i)
 {
  double center=0;for(auto p:ordinary[i].points)center+=p.x;center/=ordinary[i].points.size();order[i]=center<-7?0:center>7?2:1;
  CHECK(ordinary[i].contents==0);set(api,convexes[i],ids[order[i]]);
 }
 std::vector<S::ConvexInput> copied;
 CHECK(extract.CopyInputs(owned.model,copied)&&copied.size()==3);
 for(unsigned i=0;i<3;++i)
 {
  CHECK(copied[i].gameData==ids[order[i]]&&copied[i].geometry.contents==0&&copied[i].geometry.vertices.size()==8);
  CHECK(copied[i].geometry.vertices.size()==ordinary[i].vertices.size()&&!std::memcmp(copied[i].geometry.vertices.data(),ordinary[i].vertices.data(),ordinary[i].vertices.size()*sizeof(G::Vertex)));
  std::fprintf(f,"{\"type\":\"copied\",\"piece\":%u,\"gameData\":%u,\"vertices\":[",i,copied[i].gameData);
  for(unsigned j=0;j<copied[i].geometry.vertices.size();++j){const auto p=copied[i].geometry.vertices[j];std::fprintf(f,"%s[%.17g,%.17g,%.17g]",j?",":"",double(p.x),double(p.y),double(p.z));}std::fprintf(f,"]}\n");
 }
 CHECK(!std::fflush(f)&&!_commit(_fileno(f)));
 // The old geometry boundary alone must not admit the NEW metadata layout.
 void* changedTable[56]{};std::copy(table,table+56,changedTable);changedTable[5]=nullptr;
 void** changedApi=changedTable;S::Extractor unsupported;CHECK(unsupported.Bind(&changedApi,base));
 CHECK(!unsupported.CopyInputs(owned.model,copied)&&copied.size()==3&&unsupported.created==0&&std::strcmp(unsupported.reason,"convex-game-data-boundary")==0);
 // Unsupported format and partial conversion failure are confined to OWNED
 // test memory, restored before checking results. Product never writes these.
 const auto before=extract.created;const unsigned saved=copied[0].gameData;
 CHECK(!extract.CopyInputs(owned.model,copied,2)&&copied.size()==3&&copied[0].gameData==saved&&extract.created==before);
 auto flag=static_cast<unsigned char*>(convexes[0])+8;const auto oldFlag=*flag;*flag=oldFlag|1;
 const bool acceptedFormat=extract.CopyInputs(owned.model,copied);*flag=oldFlag;
 CHECK(!acceptedFormat&&copied.size()==3&&copied[0].gameData==saved&&extract.created==before&&!extract.poisoned);
 auto count=static_cast<char*>(convexes[1])+12;std::int16_t oldCount=0,zero=0;std::memcpy(&oldCount,count,2);std::memcpy(count,&zero,2);
 const bool acceptedPartial=extract.CopyInputs(owned.model,copied);std::memcpy(count,&oldCount,2);
 CHECK(!acceptedPartial&&copied.size()==3&&copied[0].gameData==saved&&extract.created==before+1&&extract.created==extract.released&&!extract.poisoned);
 set(api,convexes[0],0xdeadbeef);CHECK(copied[0].gameData==saved);set(api,convexes[0],saved);
 unsigned cases=0,seen=0,classDifferences=0,contentsDifferences=0;V::Model values;
 for(unsigned variant=0;variant<3;++variant)
 {
  std::vector<std::vector<G::Vertex>> vertices;std::vector<unsigned> contents;
  for(unsigned i=0;i<3;++i){vertices.push_back(copied[i].geometry.vertices);contents.push_back(words[variant][order[i]]);}
  CHECK(V::PrepareContents(vertices,contents,values));
  for(unsigned mask:{0u,1u,2u,3u,0x20u,0x80000000u,0x80000001u,0xffffffffu})for(unsigned extent=0;extent<3;++extent)for(unsigned p=0;p<6;++p)
  {
   Contents info;info.variant=variant;const auto ray=Ray(p,extent),original=ray;N::Guarded out;out.Reset();
   query(api,ray,mask,&info,owned.model,{},{},out.trace);V::Result result;CHECK(V::QueryContents(values,{},ray,mask,result));
   CHECK(out.Good()&&!std::memcmp(&ray,&original,sizeof(ray))&&!info.unexpected);seen|=info.seen;
   const auto& a=out.trace;const auto& b=result.trace;classDifferences+=(a.fraction<1)!=(b.fraction<1)||a.startsolid!=b.startsolid||a.allsolid!=b.allsolid;contentsDifferences+=a.contents!=b.contents;
   std::fprintf(f,"{\"type\":\"query\",\"seq\":%u,\"variant\":%u,\"mask\":%u,\"extent\":%u,\"path\":%u,\"calls\":%u,\"seen\":%u,\"valuePiece\":%u,\"native\":",++cases,variant,mask,extent,p,info.calls,info.seen,result.piece);Trace(f,a);std::fprintf(f,",\"value\":");Trace(f,b);std::fprintf(f,"}\n");
  }
 }
 CHECK(seen==7&&native.Release(owned.model)&&!native.poisoned);
 V::Result after;CHECK(V::QueryContents(values,{},Ray(0,2),0xffffffffu,after)&&after.trace.fraction<1);
 CHECK(extract.created==extract.released&&!extract.retained&&!extract.poisoned);
 std::printf("Physical native inputs: %u cases, idsSeen=%u, classDifferences=%u contentsDifferences=%u; model1/1 polyhedra%u/%u; transactional/format/budget/copy/release checks passed.\n",cases,seen,classDifferences,contentsDifferences,extract.created,extract.released);
}
