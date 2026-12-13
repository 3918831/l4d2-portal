#include "fixtures/PortalStudioContentsFixture.h"
#include "fixtures/PortalStudioCacheFixture.h"
#include <cstdio>
#include <thread>
#include <stdexcept>
namespace C=PortalStudioCache;namespace S=PortalStudioContents;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
struct Fixture
{
 StudioTest::Cache cache;StudioContentsTest::Memory input;
 Fixture(){input.base=reinterpret_cast<std::uintptr_t>(input.bytes.data());cache.header=input.bytes.data();}
 bool Clean()const{return cache.refs==3&&cache.locks==0;}
};
static unsigned boundsFaults=0;static std::uintptr_t deniedBegin=0,deniedEnd=0;
static LONG CALLBACK ObserveBounds(EXCEPTION_POINTERS* p)
{
 if(p&&p->ExceptionRecord&&p->ExceptionRecord->ExceptionCode==EXCEPTION_ACCESS_VIOLATION
  &&p->ExceptionRecord->NumberParameters>=2)
 {const auto address=p->ExceptionRecord->ExceptionInformation[1];if(address>=deniedBegin&&address<deniedEnd)++boundsFaults;}
 return EXCEPTION_CONTINUE_SEARCH;
}
int main()
{
 unsigned groups=0;
 {Fixture f;C::Adapter c(f.cache.Calls());S::Snapshot copied;unsigned calls=0;
  CHECK(c.WithContents(17,[&](const C::Header& h,const S::Snapshot& s){++calls;assert(f.cache.refs==4&&f.cache.locks==1);
   assert(h.address==f.input.bytes.data()&&h.contents==s.Header().contents&&h.surface==s.Header().surface);
   copied=s;return C::Use::Complete;}));
  CHECK(calls==1&&copied.Ready()&&copied.Bones()[2]==0x80000002&&f.Clean()&&f.cache.calls=="rabhrherd");++groups;}
 {Fixture f;C::Adapter c(f.cache.Calls());f.input.Put<std::int32_t>(0x4c,0x18d);
  CHECK(!c.WithContents(17,[](const C::Header&,const S::Snapshot&){assert(false);return C::Use::Complete;})&&f.Clean()&&!c.Faulted());++groups;}
 {Fixture f;C::Adapter c(f.cache.Calls());SYSTEM_INFO system{};GetSystemInfo(&system);const auto page=system.dwPageSize;
  auto storage=static_cast<unsigned char*>(VirtualAlloc(nullptr,page*2,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));CHECK(storage);
  auto header=storage+page-0x100;const int declared=0x90;std::memcpy(header+0x4c,&declared,4);DWORD old=0;
  CHECK(VirtualProtect(storage+page,page,PAGE_NOACCESS,&old));f.cache.header=header;
  deniedBegin=reinterpret_cast<std::uintptr_t>(storage+page);deniedEnd=deniedBegin+page;boundsFaults=0;
  auto observer=AddVectoredExceptionHandler(1,ObserveBounds);CHECK(observer);
  const bool accepted=c.WithContents(17,[](const C::Header&,const S::Snapshot&){assert(false);return C::Use::Complete;});
  CHECK(RemoveVectoredExceptionHandler(observer));CHECK(VirtualFree(storage,0,MEM_RELEASE));
  std::printf("Declared-length protected page: attemptedAccesses=%u\n",boundsFaults);
  CHECK(!accepted&&f.Clean()&&!c.Faulted()&&boundsFaults==0);++groups;}
 {Fixture f;C::Adapter c(f.cache.Calls());CHECK(!c.WithContents(17,[&](const C::Header&,const S::Snapshot&){f.input.Bone(0,42);return C::Use::Complete;}));
  CHECK(f.Clean()&&!c.Faulted()&&std::strcmp(c.Reason(),"studio-cache-contents-changed")==0);++groups;}
 for(char stage:{'h','r'})
 {Fixture f;C::Adapter c(f.cache.Calls());unsigned seen=0;f.cache.during=[&](char now){if(now==stage&&++seen==2)f.input.Bone(2,1);};
  CHECK(!c.WithContents(17,[](const C::Header&,const S::Snapshot&){return C::Use::Complete;})&&f.Clean()&&!c.Faulted());++groups;}
 for(unsigned field:{0x4cu,0x9cu,0xa0u})
 {Fixture f;C::Adapter c(f.cache.Calls());CHECK(!c.WithContents(17,[&](const C::Header&,const S::Snapshot&){f.input.bytes[field]^=1;return C::Use::Complete;}));
  CHECK(f.Clean()&&!c.Faulted());++groups;}
 {Fixture f;C::Adapter c(f.cache.Calls());CHECK(!c.WithContents(17,[](const C::Header&,const S::Snapshot&){return C::Use::Unavailable;}));CHECK(f.Clean());++groups;}
 {Fixture f;C::Adapter c(f.cache.Calls());CHECK(!c.WithContents(17,[](const C::Header&,const S::Snapshot&)->C::Use{throw std::runtime_error("fixture");}));CHECK(f.Clean());++groups;}
 {Fixture f;C::Adapter c(f.cache.Calls());CHECK(!c.WithContents(17,[](const C::Header&,const S::Snapshot&){return C::Use::Fault;}));
  CHECK(c.Faulted()&&c.Uncertain()&&c.HoldsLock()&&c.HoldsReference());++groups;}
 {Fixture f;C::Adapter c(f.cache.Calls());CHECK(c.WithContents(17,[&](const C::Header&,const S::Snapshot&){
   assert(!c.WithContents(17,[](const C::Header&,const S::Snapshot&){assert(false);return C::Use::Complete;}));return C::Use::Complete;}));CHECK(f.Clean());++groups;}
 {Fixture f;C::Adapter c(f.cache.Calls());bool result=true;std::thread wrong([&]{result=c.WithContents(17,[](const C::Header&,const S::Snapshot&){assert(false);return C::Use::Complete;});});wrong.join();
  CHECK(!result&&f.cache.calls.empty());++groups;}
 {Fixture f;C::Adapter c(f.cache.Calls());CHECK(!c.WithContents(17,{})&&f.cache.calls.empty());++groups;}
 {Fixture f;C::Adapter c(f.cache.Calls());S::Snapshot copied;
  f.cache.during=[&](char stage){if(stage=='e')f.input.Bone(0,42);};
  CHECK(c.WithContents(17,[&](const C::Header&,const S::Snapshot& s){copied=s;return C::Use::Complete;}));
  // Copied values remain valid AS A SNAPSHOT, not as a proof that the source
  // is still current after cleanup. A resource epoch is a separate prerequisite.
  CHECK(f.Clean()&&copied.Bones()[0]==1);std::printf("Cleanup mutation remains separate: capturedBone=%u currentBone=42; no generation claim.\n",copied.Bones()[0]);++groups;}
 std::printf("PortalStudioContentsCache: %u groups passed.\n",groups);
}
