// Controlled datacache replay. All cache objects, sections, model dictionaries,
// notifications and reference-counted resource payloads below are fixtures.
// Only the explicitly named frozen DLL functions execute native code. There is
// no game/engine initialization, hook installation, or singleton/vtable write.
#include <Windows.h>
#include <array>
#include <vector>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstddef>
#include <io.h>
#include <functional>
#include "fixtures/PortalStudioRegistrationFixture.h"
namespace SL=PortalStudioLifetime;

#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
static_assert(sizeof(void*)==4,"Frozen datacache x86 replay");
template<class T,std::size_t N> static void Put(std::array<unsigned char,N>& b,unsigned at,T value)
{std::memcpy(b.data()+at,&value,sizeof(value));}
template<class T,std::size_t N> static T Get(const std::array<unsigned char,N>& b,unsigned at)
{T value{};std::memcpy(&value,b.data()+at,sizeof(value));return value;}
using SetNotify=void(__thiscall*)(void*,void*);
using One=void(__thiscall*)(void*,unsigned);
using Flush=void(__thiscall*)(void*,unsigned,unsigned);
using GetVCollide=void*(__thiscall*)(void*,unsigned,bool);
using Allocate=void*(__thiscall*)(void*,unsigned,unsigned);
using Free=void(__thiscall*)(void*,unsigned,void*);
struct Discard {unsigned type;const char* section;unsigned clientId;void* data;unsigned bytes;};
using DiscardCall=bool(__thiscall*)(void*,const Discard&);
struct Fixture;
struct Resource {void** table;LONG refs;Fixture* owner;unsigned type;};
static_assert(offsetof(Resource,refs)==4,"Frozen resource refcount");
struct View {void** table;Fixture* owner;};
struct Event {const char* name;unsigned type,handle,flags;LONG refs;bool bound;};
struct Fixture
{
 std::array<void*,49> table{};
 std::array<void*,2> notifyTable{},resourceTable{};
 std::array<void*,21> sectionTable{};
 std::array<unsigned char,0x90> cache{};
 std::array<std::array<unsigned char,0x80>,2> studio{};
 std::array<unsigned char,32> dictionary{};
 std::array<unsigned char,0x68> virtualModel{};
 std::array<unsigned char,0x120> groups{};
 View notify{notifyTable.data(),this},otherNotify{notifyTable.data(),this},section{sectionTable.data(),this};
 Resource legacy{resourceTable.data(),1,this,2},physics{resourceTable.data(),1,this,3};
 std::vector<Event> events;
 std::function<void(const char*)> onEvent;
 SL::Writer* childWriter=nullptr;
 unsigned nested=0;
 unsigned unloads=0,loads=0,disposals=0,destructors=0,virtualCalls=0,legacyGets=0,physicsGets=0;
 unsigned breaks=0,removes=0,locks=0;bool shared=false,present=false,invalid=false;
 void* header=nullptr;One nativeReload=nullptr;
 Fixture()
 {
  Put(cache,0,table.data());Put(cache,0x2c,dictionary.data());Put(cache,0x44,&notify);Put(cache,0x10,&section);
  Put(cache,0x88,this);for(unsigned i=0;i<2;++i)Put(dictionary,i*16+12,studio[i].data());
  notifyTable[0]=reinterpret_cast<void*>(&Loaded);notifyTable[1]=reinterpret_cast<void*>(&Unloaded);
  resourceTable[0]=reinterpret_cast<void*>(&Destruct);resourceTable[1]=reinterpret_cast<void*>(&Dispose);
  sectionTable[8]=reinterpret_cast<void*>(&Remove);sectionTable[9]=reinterpret_cast<void*>(&Present);
  sectionTable[19]=reinterpret_cast<void*>(&LockCount);sectionTable[20]=reinterpret_cast<void*>(&Break);
  table[15]=reinterpret_cast<void*>(&Virtual);table[30]=reinterpret_cast<void*>(&LegacyGet);
  table[13]=reinterpret_cast<void*>(&PhysicsGet);table[48]=reinterpret_cast<void*>(&ReloadChild);
  Put(virtualModel,0x58,groups.data());Put(virtualModel,0x64,2);Put(groups,0x90,std::uint16_t(1));
 }
 static Fixture& Cache(void* p){Fixture* f=nullptr;std::memcpy(&f,static_cast<unsigned char*>(p)+0x88,4);return *f;}
 void Bind(unsigned h,bool l,bool p,unsigned flags)
 {Put(studio[h],0xc,l?&legacy:nullptr);Put(studio[h],0x10,p?&physics:nullptr);Put(studio[h],0x24,std::uint16_t(flags));}
 Resource* Bound(unsigned h,unsigned t)const{return Get<Resource*>(studio[h],t==2?0xc:0x10);}
 unsigned Flags(unsigned h)const{return Get<std::uint16_t>(studio[h],0x24);}
 void Step(const char* n,unsigned t,unsigned h,LONG refs=0)
 {if(h>1){invalid=true;return;}events.push_back({n,t,h,Flags(h),refs,t==2||t==3?Bound(h,t)!=nullptr:false});
  if(onEvent)onEvent(n);}
 static void __fastcall Loaded(void* o,void*,unsigned t,unsigned h)
 {auto& f=*static_cast<View*>(o)->owner;++f.loads;f.Step("loaded",t,h);}
 static void __fastcall Unloaded(void* o,void*,unsigned t,unsigned h)
 {auto& f=*static_cast<View*>(o)->owner;++f.unloads;auto* r=h<2?f.Bound(h,t):nullptr;f.Step("unloaded",t,h,r?r->refs:-1);}
 static bool __fastcall Dispose(void* o,void*)
 {auto& r=*static_cast<Resource*>(o);++r.owner->disposals;r.owner->Step("dispose",r.type,0,r.refs);return true;}
 static void __fastcall Destruct(void* o,void*,unsigned flags)
 {auto& r=*static_cast<Resource*>(o);++r.owner->destructors;r.owner->invalid|=flags!=1;r.owner->Step("destruct",r.type,0,r.refs);}
 static void* __fastcall Virtual(void* o,void*,unsigned h)
 {auto& f=Cache(o);++f.virtualCalls;f.Step("virtual",0,h);return f.shared&&h==0?f.virtualModel.data():nullptr;}
 static void* __fastcall LegacyGet(void* o,void*,unsigned h,bool sync)
 {auto& f=Cache(o);++f.legacyGets;f.invalid|=!sync||f.Bound(h,2)!=nullptr;f.Step("legacy-get",2,h);return nullptr;}
 static void* __fastcall PhysicsGet(void* o,void*,unsigned h,bool sync)
 {auto& f=Cache(o);++f.physicsGets;f.invalid|=!sync||f.Bound(h,3)!=nullptr;f.Step("physics-get",3,h);return nullptr;}
 static void __fastcall ReloadChild(void* o,void*,unsigned h)
 {
  auto& f=Cache(o);f.Step("reload-child",0,h);
  if(!f.childWriter){f.nativeReload(o,h);return;}
  SL::Admission status;auto nested=f.childWriter->TryBegin(status);
  if(!nested||status!=SL::Admission::Admitted){f.invalid=true;return;}
  ++f.nested;f.nativeReload(o,h);if(!nested.Complete())f.invalid=true;
 }
 static bool __fastcall Present(void* o,void*,unsigned id)
 {auto& f=*static_cast<View*>(o)->owner;f.invalid|=id!=77;f.Step("present",0,0);return f.present;}
 static int __fastcall LockCount(void* o,void*,unsigned id)
 {auto& f=*static_cast<View*>(o)->owner;f.invalid|=id!=77;f.Step("lock-count",0,0);return int(f.locks);}
 static int __fastcall Break(void* o,void*,unsigned id)
 {auto& f=*static_cast<View*>(o)->owner;f.invalid|=id!=77;++f.breaks;f.Step("break",0,0);auto old=f.locks;f.locks=0;return int(old);}
 static int __fastcall Remove(void* o,void*,unsigned id,void** data,unsigned* size,bool notify)
 {auto& f=*static_cast<View*>(o)->owner;f.invalid|=id!=77||size!=nullptr||notify;++f.removes;f.Step("remove",0,0);
  *data=f.header;f.header=nullptr;f.present=false;return 0;}
};
static bool LoadedAt(HMODULE m,const wchar_t* bin,const wchar_t* name)
{wchar_t expected[2048],actual[2048];swprintf_s(expected,L"%s\\%s",bin,name);return m&&GetModuleFileNameW(m,actual,2048)&&!_wcsicmp(expected,actual);}
struct Log
{
 FILE* file=nullptr;unsigned cases=0,gaps=0,allocations=0,retirements=0;
 ~Log(){if(file)std::fclose(file);}
 bool Before(unsigned id,const char* name,const Fixture& f,unsigned arg)
 {
  std::fprintf(file,"{\"type\":\"input\",\"id\":%u,\"name\":\"%s\",\"argument\":%u,\"flags\":[%u,%u],\"legacy\":[%u,%u],\"physics\":[%u,%u],\"refs\":[%ld,%ld],\"header\":%u,\"locked\":%u,\"shared\":%u,\"loads\":%u,\"unloads\":%u,\"eventCount\":%zu,\"subscriber\":%u,\"cacheIsFixture\":true}\n",
   id,name,arg,f.Flags(0),f.Flags(1),unsigned(f.Bound(0,2)!=nullptr),unsigned(f.Bound(1,2)!=nullptr),unsigned(f.Bound(0,3)!=nullptr),unsigned(f.Bound(1,3)!=nullptr),f.legacy.refs,f.physics.refs,unsigned(f.header!=nullptr),f.locks,unsigned(f.shared),f.loads,f.unloads,f.events.size(),unsigned(Get<void*>(f.cache,0x44)!=nullptr));
  return !std::fflush(file)&&!_commit(_fileno(file));
 }
 bool After(unsigned id,const Fixture& f,bool notificationGap)
 {
  ++cases;gaps+=notificationGap?1:0;
  std::fprintf(file,"{\"type\":\"result\",\"id\":%u,\"gap\":%u,\"flags\":[%u,%u],\"legacy\":[%u,%u],\"physics\":[%u,%u],\"refs\":[%ld,%ld],\"loads\":%u,\"unloads\":%u,\"disposals\":%u,\"destructors\":%u,\"cacheHandle\":%u,\"present\":%u,\"breaks\":%u,\"removes\":%u,\"events\":[",
   id,unsigned(notificationGap),f.Flags(0),f.Flags(1),unsigned(f.Bound(0,2)!=nullptr),unsigned(f.Bound(1,2)!=nullptr),unsigned(f.Bound(0,3)!=nullptr),unsigned(f.Bound(1,3)!=nullptr),f.legacy.refs,f.physics.refs,f.loads,f.unloads,f.disposals,f.destructors,Get<unsigned>(f.studio[0],0),unsigned(f.present),f.breaks,f.removes);
  for(unsigned i=0;i<f.events.size();++i){const auto& e=f.events[i];std::fprintf(file,"%s{\"name\":\"%s\",\"resourceType\":%u,\"handle\":%u,\"flags\":%u,\"refs\":%ld,\"bound\":%u}",i?",":"",e.name,e.type,e.handle,e.flags,e.refs,unsigned(e.bound));}
  std::fputs("]}\n",file);return !f.invalid&&!std::fflush(file)&&!_commit(_fileno(file));
 }
};
int wmain(int argc,wchar_t** argv)
{
 std::setvbuf(stdout,nullptr,_IONBF,0);CHECK(argc==3||argc==4);const bool completeHypothesis=argc==4&&!std::wcscmp(argv[3],L"--expect-complete-notify");
 SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);SetDllDirectoryW(argv[1]);
 wchar_t path[2048];swprintf_s(path,L"%s\\datacache.dll",argv[1]);auto module=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
 const auto loadError=GetLastError();std::printf("datacache load success=%u error=%lu\n",unsigned(module!=nullptr),loadError);
 for(const auto* name:{L"datacache.dll",L"tier0.dll",L"vstdlib.dll"})
 {wchar_t actual[2048]{};auto m=GetModuleHandleW(name);if(m)GetModuleFileNameW(m,actual,2048);std::printf("Module %ls: %ls\n",name,actual);}
 CHECK(LoadedAt(module,argv[1],L"datacache.dll")&&LoadedAt(GetModuleHandleW(L"tier0.dll"),argv[1],L"tier0.dll"));
 // This DLL path has no vstdlib dependency. If another dependency loaded it,
 // require the same frozen bin directory; do not load an unused DLL to pass.
 CHECK(!GetModuleHandleW(L"vstdlib.dll")||LoadedAt(GetModuleHandleW(L"vstdlib.dll"),argv[1],L"vstdlib.dll"));
 CHECK(!GetModuleHandleW(L"engine.dll")&&!GetModuleHandleW(L"client.dll")&&!GetModuleHandleW(L"server.dll"));
 auto base=reinterpret_cast<std::uintptr_t>(module);auto table=reinterpret_cast<void**>(base+0x2ad14);
 for(auto pair:std::array<std::array<unsigned,2>,6>{{{{5,0x5980}},{{22,0xfdb0}},{{23,0xcad0}},{{30,0xea90}},{{48,0xb120}},{{12,0xd590}}}})
  CHECK(table[pair[0]]==reinterpret_cast<void*>(base+pair[1]));
 CHECK(*reinterpret_cast<void**>(base+0x2ace8)==reinterpret_cast<void*>(base+0xb530));
 const auto set=reinterpret_cast<SetNotify>(table[5]);const auto destroy=reinterpret_cast<One>(base+0xb000);
 const auto flush=reinterpret_cast<Flush>(table[22]);const auto reload=reinterpret_cast<One>(table[48]);
 const auto get=reinterpret_cast<GetVCollide>(table[30]);const auto alloc=reinterpret_cast<Allocate>(base+0x5bf0);
 const auto freeData=reinterpret_cast<Free>(base+0x6560);const auto discard=reinterpret_cast<DiscardCall>(base+0xb530);
 Log log;CHECK(!_wfopen_s(&log.file,argv[2],L"wb")&&log.file);unsigned id=0;
 {
  Fixture f;CHECK(log.Before(id,"notify-registration-replaces",f,0));set(f.cache.data(),&f.otherNotify);
  CHECK(Get<void*>(f.cache,0x44)==&f.otherNotify&&f.events.empty());set(f.cache.data(),nullptr);
  CHECK(!Get<void*>(f.cache,0x44)&&log.After(id++,f,false));
 }
 for(unsigned refs:{1u,2u})
 {
  Fixture f;f.legacy.refs=LONG(refs);f.Bind(0,true,false,2);CHECK(log.Before(id,refs==1?"legacy-last-release":"legacy-shared-reference",f,4));
  destroy(f.cache.data(),0);CHECK(!f.Bound(0,2)&&f.legacy.refs==LONG(refs-1)&&f.unloads==1);
  CHECK(f.events[0].bound&&f.events[0].refs==LONG(refs)&&(f.events[0].flags&2)==0);
  CHECK(f.disposals==(refs==1?1u:0u)&&f.destructors==f.disposals&&log.After(id++,f,false));
 }
 {
  Fixture f;f.Bind(0,false,true,0x40);CHECK(log.Before(id,"physics2-destroy-notifies",f,4));destroy(f.cache.data(),0);
  CHECK(!f.Bound(0,3)&&!f.physics.refs&&f.unloads==1&&f.events[0].type==3&&f.events[0].bound&&!(f.events[0].flags&0x40));CHECK(log.After(id++,f,false));
 }
 {
  Fixture f;f.Bind(0,false,true,0x40);CHECK(log.Before(id,"physics2-only-flush-no-notify",f,0x80));flush(f.cache.data(),0,0x80);
  CHECK(!f.Bound(0,3)&&!f.physics.refs&&!f.unloads&&f.Flags(0)==0x40&&f.destructors==1);CHECK(log.After(id++,f,true));
 }
 {
  Fixture f;f.Bind(0,true,true,0x42);CHECK(log.Before(id,"combined-flush-notifies-both",f,0x84));flush(f.cache.data(),0,0x84);
  CHECK(!f.Bound(0,2)&&!f.Bound(0,3)&&!f.legacy.refs&&!f.physics.refs&&f.unloads==2&&f.destructors==2);CHECK(log.After(id++,f,false));
 }
 for(bool shared:{false,true})
 {
  Fixture f;f.shared=shared;f.nativeReload=reload;f.Bind(0,true,true,0xc2);if(shared){f.Bind(1,true,true,0xc2);f.legacy.refs=f.physics.refs=2;}
  CHECK(log.Before(id,shared?"reload-with-child-no-unload":"reload-no-unload",f,0));reload(f.cache.data(),0);
  CHECK(!f.Bound(0,2)&&!f.Bound(0,3)&&!(f.Flags(0)&0xc2)&&!f.loads&&!f.unloads&&!f.destructors);
  CHECK(f.legacy.refs==(shared?2:1)&&f.physics.refs==f.legacy.refs&&f.legacyGets==(shared?2u:1u)&&f.physicsGets==f.legacyGets);
  CHECK(!shared||(!f.Bound(1,2)&&!f.Bound(1,3)&&!(f.Flags(1)&0xc2)));CHECK(log.After(id++,f,true));
 }
 {
  Fixture f;f.shared=true;f.Bind(0,false,false,2);f.Bind(1,true,false,2);CHECK(log.Before(id,"shared-alias-getter-no-loaded",f,1));
  auto* result=get(f.cache.data(),0,true);CHECK(result==reinterpret_cast<unsigned char*>(&f.legacy)+8&&f.Bound(0,2)==&f.legacy&&f.legacy.refs==2&&!f.loads&&!f.unloads&&f.virtualCalls==1);CHECK(log.After(id++,f,true));
  CHECK(log.Before(id,"cached-getter-stable",f,1));result=get(f.cache.data(),0,true);CHECK(result==reinterpret_cast<unsigned char*>(&f.legacy)+8&&f.legacy.refs==2&&f.virtualCalls==1);CHECK(log.After(id++,f,false));
  CHECK(log.Before(id,"shared-alias-release-one",f,4));destroy(f.cache.data(),0);CHECK(f.legacy.refs==1&&f.Bound(1,2)&&!f.Bound(0,2)&&!f.destructors);CHECK(log.After(id++,f,false));
  CHECK(log.Before(id,"shared-alias-release-last",f,4));destroy(f.cache.data(),1);CHECK(!f.legacy.refs&&!f.Bound(1,2)&&f.destructors==1&&f.unloads==2);CHECK(log.After(id++,f,false));
 }
 for(unsigned mode=0;mode<3;++mode)
 {
  Fixture f;f.header=alloc(f.cache.data(),0,512);CHECK(f.header);++log.allocations;f.present=true;f.locks=mode?1:0;Put(f.studio[0],0,77u);
  const auto flags=mode==2?0x80000001u:1u;CHECK(log.Before(id,mode==0?"header-flush-unlocked":mode==1?"header-flush-locked-detaches":"header-flush-ignorelock",f,flags));
  flush(f.cache.data(),0,flags);CHECK(!Get<unsigned>(f.studio[0],0)&&!f.unloads);
  CHECK(f.removes==(mode==1?0u:1u)&&f.breaks==f.removes&&f.present==(mode==1));
  CHECK(log.After(id++,f,true));if(f.header){freeData(f.cache.data(),0,f.header);f.header=nullptr;}++log.retirements;
 }
 for(unsigned type:{1u,2u,3u})
 {
  Fixture f;auto* data=alloc(f.cache.data(),0,512);CHECK(data);++log.allocations;f.header=data;
  CHECK(log.Before(id,type==1?"header-age-discard":type==2?"header-flush-discard":"header-removed",f,type));
  const Discard input{type,"fixture",0,data,512};CHECK(discard(f.cache.data()+0xc,input));f.header=nullptr;++log.retirements;
  CHECK(!f.loads&&!f.unloads&&log.After(id++,f,true));
 }
 {
  Fixture f;CHECK(log.Before(id,"unrelated-discard-ignored",f,4));const Discard input{4,"fixture",0,nullptr,0};CHECK(!discard(f.cache.data()+0xc,input));CHECK(log.After(id++,f,false));
 }
 {
  Fixture f;f.Bind(0,true,false,2);set(f.cache.data(),nullptr);CHECK(log.Before(id,"no-subscriber-release",f,4));destroy(f.cache.data(),0);
  CHECK(!f.Bound(0,2)&&!f.legacy.refs&&!f.unloads&&f.destructors==1);CHECK(log.After(id++,f,true));
 }
 std::fprintf(log.file,"{\"type\":\"summary\",\"cases\":%u,\"notificationGaps\":%u,\"headerAllocations\":%u,\"headerRetirements\":%u,\"cacheAndSectionsAreFixtures\":true,\"hookInstalled\":false}\n",log.cases,log.gaps,log.allocations,log.retirements);
 CHECK(!std::fflush(log.file)&&!_commit(_fileno(log.file)));CHECK(log.cases==20&&log.allocations==6&&log.retirements==6);
 std::printf("Lifecycle native replay: %u cases; notification gaps=%u; header allocations/retirements=%u/%u. Fixture cache; no game hooks.\n",log.cases,log.gaps,log.allocations,log.retirements);
 if(completeHypothesis){std::puts("Testing hypothesis: every relevant resource transition emits MDLCache notify.");CHECK(log.gaps==0);}
 if(argc==4&&!std::wcscmp(argv[3],L"--access"))
 {
  // The test owns these explicit call sites. A refused attempt has not
  // invoked native code. Retry it once after the reader has returned.
  using B=SL::Boundary;using A=SL::Admission;
  unsigned writes=0,nested=0,allocated=0,retired=0;
  for(unsigned i=0;i<10;++i)
  {
   Fixture f;SL::Lifetime l;StudioTest::Registrations registrations(l);
   const B boundary=i==0?B::DestroyCollision:i==2?B::ReloadCollision:i==3?B::SharedCollisionBinding:
      i>=7?B::HeaderDiscard:B::Flush;
   auto& sub=registrations[boundary];auto writer=sub.Entry();
   if(i==0)f.Bind(0,true,false,2);
   if(i==1)f.Bind(0,false,true,0x40);
   if(i==2){
    f.shared=true;f.nativeReload=reload;f.childWriter=&writer;
    f.Bind(0,true,true,0xc2);f.Bind(1,true,true,0xc2);f.legacy.refs=f.physics.refs=2;
   }
   if(i==3){f.shared=true;f.Bind(0,false,false,2);f.Bind(1,true,false,2);}
   if(i>=4){
    f.header=alloc(f.cache.data(),0,512);CHECK(f.header);++allocated;
    if(i<7){f.present=true;f.locks=i==4?0:1;Put(f.studio[0],0,77u);}
   }
   const unsigned argument=i==1?0x80:i==6?0x80000001u:i>=7?i-6:1;
   const char* name=i==0?"admit-destroy":i==1?"admit-physics2-flush":
       i==2?"admit-nested-reload":i==3?"admit-shared":i==4?"admit-header":
       i==5?"admit-locked":i==6?"admit-ignore-lock":"admit-discard";
   CHECK(log.Before(id,name,f,argument));
   const auto value=l.Observe();auto reader=l.ReportProtectedRead();const auto read=l.ObserveRead();
   CHECK(reader&&value&&read&&l.Current(read)&&!writer.Drained());
   A status=A::Fault;bool ran=false;
   std::thread conflict([&]{ran=bool(writer.TryBegin(status));});conflict.join();
   CHECK(!ran&&status==A::Busy&&l.Current(read)&&f.events.empty());
   CHECK(!writer.TryBegin(status)&&status==A::Busy&&l.Current(value));
   bool detached=false;
   f.onEvent=[&](const char* event){
    if(l.Observe()||l.ReportProtectedRead()||l.Current(value))f.invalid=true;
    if(i==0&&!std::strcmp(event,"unloaded")){
     sub.Close();detached=true;
     A cancelled;
     if(writer.Drained()||writer.TryBegin(cancelled)||cancelled!=A::Detached)f.invalid=true;
    }
   };
   reader.End();CHECK(!l.Current(read)&&l.Current(value));
   auto perform=[&]{
    auto write=writer.TryBegin(status);
    if(!write||status!=A::Admitted||l.Current(value)||l.Observe())return false;
    ++writes;
    if(i==0)destroy(f.cache.data(),0);
    else if(i==1)flush(f.cache.data(),0,argument);
    else if(i==2)reload(f.cache.data(),0);
    else if(i==3){if(get(f.cache.data(),0,true)!=reinterpret_cast<unsigned char*>(&f.legacy)+8)return false;}
    else if(i<7)flush(f.cache.data(),0,argument);
    else{
     const Discard input{argument,"fixture",0,f.header,512};
     if(!discard(f.cache.data()+0xc,input))return false;
     f.header=nullptr;++retired;
    }
    if(l.Observe()||l.Current(value)||writer.Drained())return false;
    return write.Complete();
   };
   bool success=false;
   if(i==1){std::thread worker([&]{success=perform();});worker.join();}
   else success=perform();
   CHECK(success&&!f.invalid&&!l.Current(value)&&Get<void*>(f.cache,0x44)==&f.notify);
   if(i==0){
    CHECK(detached&&writer.Drained()&&!l.Observe()&&f.unloads==1&&f.destructors==1&&!f.legacy.refs);
    sub=l.Register(boundary);CHECK(sub&&!writer.TryBegin(status)&&status==A::Detached);
   }
   if(i==1)CHECK(!f.Bound(0,3)&&!f.physics.refs&&f.unloads==0&&f.destructors==1);
   if(i==2)CHECK(f.nested==1&&f.legacyGets==2&&f.physicsGets==2&&!f.Bound(1,2)&&!f.Bound(0,3));
   if(i==3)CHECK(f.virtualCalls==1&&f.Bound(0,2)==&f.legacy&&f.legacy.refs==2&&f.loads==0);
   if(i>=4&&i<7){
    CHECK(!Get<unsigned>(f.studio[0],0)&&f.present==(i==5)&&f.removes==unsigned(i!=5));
    if(f.header){freeData(f.cache.data(),0,f.header);f.header=nullptr;}++retired;
   }
   const auto next=l.Observe();CHECK(next&&next.Sequence()>value.Sequence()&&!l.Faulted());
   nested+=f.nested;CHECK(log.After(id,f,i!=0));
   std::fprintf(log.file,"{\"type\":\"admission\",\"id\":%u,\"before\":%llu,\"after\":%llu,\"busy\":2,\"nested\":%u,\"async\":%u,\"detachedDuringUnload\":%u}\n",
     id++,value.Sequence(),next.Sequence(),f.nested,unsigned(i==1),unsigned(detached));
  }
  CHECK(writes==10&&nested==1&&allocated==6&&retired==6);
  CHECK(!std::fflush(log.file)&&!_commit(_fileno(log.file)));
  std::printf("Cooperative writer checks: %u native transitions, 20 conflicts, %u nested reload, headers %u/%u.\n",writes,nested,allocated,retired);
 }
 return 0;
}
