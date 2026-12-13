#include "../src/Portal/PortalBrushModelCache.h"
#include "fixtures/PortalBrushModelMemory.h"
#include <cstdio>
#include <thread>
#include <stdexcept>
namespace B=PortalBrushModelCache;namespace Q=PortalBrushModelQuery;
using BrushModelTest::Memory;
static Q::Q::Ray Ray(){Q::Q::Ray r;r.start[0]=40;r.delta[0]=-80;for(auto& x:r.extents)x=1;r.swept=1;return r;}
int main()
{
    unsigned groups=0;const auto engine=BrushModelTest::engine;const auto live=[]{return true;};
    {Memory m;B::Cache c;Q::Result out;out.trace.contents=123;const auto before=m.reads;
     assert(c.Query(m,engine,2,8,{},Ray(),~0u,live,out)==B::Status::Pending&&c.Pending()==1&&m.reads==before&&out.trace.contents==123);
     assert(c.Query(m,engine,2,8,{},Ray(),~0u,live,out)==B::Status::Pending&&c.Pending()==1&&m.reads==before);
     auto prepared=c.PrepareNext(m,live);assert(prepared.status==B::Status::Ready&&prepared.index==2&&prepared.observedBytes>0&&c.Pending()==0);
     assert(c.PrepareNext(m,live).status==B::Status::Idle);unsigned payload=0;
     m.onRead=[&](std::uintptr_t a){if(a==BrushModelTest::planes||a==BrushModelTest::sides||a==BrushModelTest::leaves)++payload;};
     for(unsigned i=0;i<50;++i)assert(c.Query(m,engine,2,8,{},Ray(),~0u,live,out)==B::Status::Ready&&out.trace.fraction<1);
     assert(payload==0&&!out.surface.name.empty()&&out.trace.entity==0);++groups;}
    {Memory m;B::Cache c;Q::Result out;auto request=[&]{return c.Query(m,engine,2,8,{},Ray(),~0u,live,out);};
     assert(request()==B::Status::Pending);m.readDeny=BrushModelTest::planes;
     assert(c.PrepareNext(m,live).status==B::Status::Unavailable&&c.Pending()==0);const auto reads=m.reads;
     assert(request()==B::Status::Unavailable&&m.reads==reads&&c.PrepareNext(m,live).status==B::Status::Idle);
     c.Clear();m.readDeny=0;assert(request()==B::Status::Pending&&c.PrepareNext(m,live).status==B::Status::Ready);++groups;}
    {Memory m;B::Cache c(1);Q::Result out;assert(c.Query(m,engine,2,8,{},Ray(),1,live,out)==B::Status::Pending);
     assert(c.Query(m,engine,3,8,{},Ray(),1,live,out)==B::Status::Unavailable&&c.Pending()==1);++groups;}
    {Memory m;B::Cache c;Q::Result out;out.trace.contents=456;
     assert(c.Query(m,engine,2,8,{},Ray(),1,[]{return false;},out)==B::Status::Stale&&c.Pending()==0&&out.trace.contents==456);
     assert(c.Query(m,engine,2,8,{},Ray(),1,[]()->bool{throw std::runtime_error("source");},out)==B::Status::Stale);++groups;}
    {Memory m;B::Cache c;Q::Result out;c.Query(m,engine,2,8,{},Ray(),1,live,out);bool cleared=false;
     m.onRead=[&](std::uintptr_t){if(!cleared){cleared=true;c.Clear();}};
     assert(c.PrepareNext(m,live).status==B::Status::Stale&&c.Pending()==0);++groups;}
    {Memory m;B::Cache c;Q::Result out;c.Query(m,engine,2,8,{},Ray(),1,live,out);assert(c.PrepareNext(m,live).status==B::Status::Ready);
     bool cleared=false;out.trace.contents=789;m.onRead=[&](std::uintptr_t){if(!cleared){cleared=true;c.Clear();}};
     assert(c.Query(m,engine,2,8,{},Ray(),1,live,out)==B::Status::Stale&&out.trace.contents==789&&c.Pending()==0);++groups;}
    {Memory m;B::Cache c;Q::Result out;c.Query(m,engine,2,8,{},Ray(),1,live,out);assert(c.PrepareNext(m,live).status==B::Status::Ready);
     m.Set(BrushModelTest::models+0x38+0x24,-3);
     assert(c.Query(m,engine,2,8,{},Ray(),1,live,out)==B::Status::Unavailable&&c.Pending()==0);++groups;}
    {Memory m;B::Cache c;Q::Result out;const auto reads=m.reads;
     std::thread t([&]{assert(c.Query(m,engine,2,8,{},Ray(),1,live,out)==B::Status::WrongThread);
         assert(c.PrepareNext(m,live).status==B::Status::WrongThread);c.Clear();});t.join();assert(m.reads==reads&&c.Pending()==0);++groups;}
    {Memory m;B::Cache c;Q::Result out;c.Query(m,engine,2,8,{},Ray(),1,live,out);bool reentered=false;
     m.onRead=[&](std::uintptr_t){if(!reentered){reentered=true;assert(c.PrepareNext(m,live).status==B::Status::Busy);
         assert(c.Query(m,engine,2,8,{},Ray(),1,live,out)==B::Status::Busy);}};
     assert(c.PrepareNext(m,live).status==B::Status::Ready);++groups;}
    {Memory m;B::Cache c;Q::Result out;auto bad=Ray();bad.axis=1;
     assert(c.Query(m,engine,2,8,{},bad,1,live,out)==B::Status::Unavailable&&c.Pending()==0);
     assert(c.Query(m,engine,1,8,{},Ray(),1,live,out)==B::Status::Unavailable&&c.Pending()==0);
     assert(c.Query(m,engine,2,0,{},Ray(),1,live,out)==B::Status::Unavailable&&c.Pending()==0);++groups;}
    {Memory m;B::Cache c;Q::Result out;c.Query(m,engine,2,8,{},Ray(),1,live,out);assert(c.PrepareNext(m,live).status==B::Status::Ready);
     assert(c.Query(m,engine,2,9,{},Ray(),1,live,out)==B::Status::Pending);c.Clear();assert(c.Pending()==0);++groups;}
    std::printf("PortalBrushModelCache: %u behavior groups passed.\n",groups);
}
