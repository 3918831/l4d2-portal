#include "fixtures/PortalStudioRegistrationFixture.h"
#include "fixtures/PortalProductionEnvironmentFixture.h"
#include "fixtures/PortalStudioCacheFixture.h"
#include "fixtures/PortalStudioContentsFixture.h"
#include <stdexcept>
namespace SL=PortalStudioLifetime;namespace SC=PortalStudioCache;namespace SD=PortalStudioContents;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
struct Borrow
{
 StudioTest::Cache cache;StudioContentsTest::Memory input;
 Borrow(){input.base=reinterpret_cast<std::uintptr_t>(input.bytes.data());cache.header=input.bytes.data();}
 bool Clean()const{return cache.refs==3&&cache.locks==0;}
};
int main()
{
 unsigned groups=0;
 {Fixture f;f.Select();auto& env=f.environment;StudioTest::Registrations reg(env);
  const auto binding=env.Bound().query;auto& slot=reg[SL::Boundary::HeaderDiscard];
  auto writer=slot.Entry();auto read=env.ReportProtectedStudioRead();
  auto ticket=env.AcquireStudioRead(binding,f.Live());CHECK(ticket.resource);
  Borrow b;SC::Adapter cache(b.cache.Calls());bool accepted=true;
  b.cache.during=[&](char step){if(step=='b'){std::thread worker([&]{slot.Close();});worker.join();}};
  accepted=cache.WithCurrentContents(17,[&]{return env.StudioResourcesCurrent(ticket,f.Live());},
   [](const SC::Header&,const SD::Snapshot&){return SC::Use::Complete;});
  CHECK(!accepted&&b.cache.calls=="raberd"&&b.Clean()&&!cache.Faulted()&&!writer.Drained());
  CHECK(!env.RegisterStudioWriter(SL::Boundary::HeaderDiscard)&&!env.StudioResourcesCurrent(ticket,f.Live()));
  read.End();CHECK(writer.Drained()&&!env.RestartRequired());
  slot=env.RegisterStudioWriter(SL::Boundary::HeaderDiscard);auto retry=env.ReportProtectedStudioRead();
  SL::Admission status=SL::Admission::Fault;
  CHECK(retry&&env.AcquireStudioRead(binding,f.Live()).resource&&!writer.TryBegin(status));
  CHECK(status==SL::Admission::Detached&&!env.StudioResourcesCurrent(ticket,f.Live()));++groups;}
 {Borrow b;SC::Adapter cache(b.cache.Calls());bool valid=true;
  b.cache.during=[&](char c){if(c=='a'){valid=false;b.cache.fail='d';}};
  CHECK(!cache.WithCurrentContents(17,[&]{return valid;},[](const SC::Header&,const SD::Snapshot&){return SC::Use::Complete;}));
  CHECK(cache.Faulted()&&cache.HoldsReference()&&!cache.HoldsLock()&&cache.Uncertain()&&b.cache.calls=="rard");
  CHECK(!std::strcmp(cache.Reason(),"studio-cache-release-fault"));++groups;}
 // No new acquisition or model load is allowed after invalidation. Unwind
 // the actual prefix only. The second ref check precedes header reacquisition.
 for(const auto& phase:{"r","ra","rab","rabh","rabhr","rabhrh","rabhrhe","rabhrher","rabhrherd"})
 {
  Borrow b;SC::Adapter cache(b.cache.Calls());bool valid=true;unsigned callbacks=0;
  b.cache.during=[&](char){if(b.cache.calls==phase)valid=false;};
  const bool complete=cache.WithCurrentContents(17,[&]{return valid;},[&](const SC::Header&,const SD::Snapshot&){
   ++callbacks;return SC::Use::Complete;});
  const auto prefix=std::strlen(phase);
  const char* expected=prefix==1?"r":prefix==2?"rard":prefix==3?"raberd":prefix==4?"rabherd":prefix==5?"rabhrerd":"rabhrherd";
  std::printf("Revoked at %s got %s expected %s\n",phase,b.cache.calls.c_str(),expected);
  CHECK(!valid&&!complete&&b.Clean()&&!cache.Faulted()&&b.cache.calls==expected);
  CHECK(callbacks==unsigned(prefix>=5)&&!std::strcmp(cache.Reason(),"studio-resource-invalidated"));++groups;
 }
 // Even the first predicate must be inside the same non-reentrant scope.
 {Borrow b;SC::Adapter cache(b.cache.Calls());unsigned checks=0;bool nested=true;
  CHECK(cache.WithCurrentContents(17,[&]{if(!checks++)nested=cache.With(17,[](const SC::Header&){return SC::Use::Complete;});return true;},
      [](const SC::Header&,const SD::Snapshot&){return SC::Use::Complete;}));
  CHECK(!nested&&b.Clean()&&b.cache.calls=="rabhrherd"&&!cache.Faulted());++groups;}
 {Borrow b;SC::Adapter cache(b.cache.Calls());bool stop=false;
  b.cache.during=[&](char p){if(p=='a')stop=true;};
  CHECK(!cache.WithCurrentContents(17,[&]()->bool{if(stop)throw std::runtime_error("cancel");return true;},
      [](const SC::Header&,const SD::Snapshot&){return SC::Use::Complete;}));
  CHECK(b.Clean()&&!cache.Faulted()&&b.cache.calls=="rard");++groups;}
 {Borrow b;SC::Adapter cache(b.cache.Calls());unsigned calls=0;
  CHECK(!cache.WithCurrentContents(17,[]{return false;},[&](const SC::Header&,const SD::Snapshot&){++calls;return SC::Use::Complete;}));
  CHECK(!calls&&b.cache.calls.empty()&&!cache.Faulted());++groups;}
 {Borrow b;SC::Adapter cache(b.cache.Calls());CHECK(!cache.WithCurrentContents(17,{},[](const SC::Header&,const SD::Snapshot&){return SC::Use::Complete;})&&b.cache.calls.empty());++groups;}
 {Borrow b;SC::Adapter cache(b.cache.Calls());CHECK(!cache.WithCurrentContents(17,[]()->bool{throw std::runtime_error("current");},[](const SC::Header&,const SD::Snapshot&){return SC::Use::Complete;})&&b.cache.calls.empty());++groups;}
 for(char phase:{'a','b','h','e','d'})
 {
  Borrow b;SC::Adapter cache(b.cache.Calls());SL::Lifetime l;auto events=l.Events();StudioTest::Registrations connected(l);const auto stamp=l.Observe();
  b.cache.during=[&](char p){if(p==phase){auto change=events.Begin(SL::Boundary::ReloadCollision);change.Complete();}};
  SD::Snapshot pending,published;
  const bool complete=cache.WithCurrentContents(17,[&]{return l.Current(stamp);},[&](const SC::Header&,const SD::Snapshot& copy){pending=copy;return SC::Use::Complete;});
  if(complete)published=pending;
  CHECK(!complete&&!published.Ready()&&b.Clean()&&!cache.Faulted()&&!std::strcmp(cache.Reason(),"studio-resource-invalidated"));
  b.cache.during={};const auto next=l.Observe();CHECK(cache.WithCurrentContents(17,[&]{return l.Current(next);},[](const SC::Header&,const SD::Snapshot&){return SC::Use::Complete;}));++groups;
 }
 {Borrow b;SC::Adapter cache(b.cache.Calls());SL::Lifetime l;StudioTest::Registrations connected(l);const auto stamp=l.Observe();
  CHECK(!cache.WithCurrentContents(17,[&]{return l.Current(stamp);},[&](const SC::Header&,const SD::Snapshot&){l.Events().Revoke();return SC::Use::Complete;}));CHECK(b.Clean());++groups;}
 {Borrow b;SC::Adapter cache(b.cache.Calls());bool live=true;
  b.cache.during=[&](char p){if(p=='e')live=false;};
  CHECK(!cache.WithCurrentContents(17,[&]()->bool{if(!live)throw std::runtime_error("cleanup");return true;},[](const SC::Header&,const SD::Snapshot&){return SC::Use::Complete;}));CHECK(b.Clean()&&!cache.Faulted());++groups;}
 {Borrow b;SC::Adapter cache(b.cache.Calls());CHECK(!cache.WithCurrentContents(17,[]{return true;},[](const SC::Header&,const SD::Snapshot&){return SC::Use::Fault;}));
  CHECK(cache.Faulted()&&cache.HoldsReference()&&cache.HoldsLock()&&cache.Uncertain());++groups;}
 {Borrow b;SC::Adapter cache(b.cache.Calls());unsigned currentCalls=0;bool accepted=true;
  std::thread wrong([&]{accepted=cache.WithCurrentContents(17,[&]{++currentCalls;return true;},[](const SC::Header&,const SD::Snapshot&){return SC::Use::Complete;});});wrong.join();
  CHECK(!accepted&&!currentCalls&&b.cache.calls.empty());++groups;}
 {Fixture f;f.Select();auto binding=f.environment.Bound().query;CHECK(!f.environment.AcquireStudioResources(binding,f.Live()).resource);
  auto events=f.environment.StudioEvents();StudioTest::Registrations connected(f.environment);auto ticket=f.environment.AcquireStudioResources(binding,f.Live());
  CHECK(ticket.resource&&f.environment.StudioResourcesCurrent(ticket,f.Live()));const auto built=f.native.built;
  auto change=events.Begin(SL::Boundary::HeaderDiscard);CHECK(!f.environment.StudioResourcesCurrent(ticket,f.Live())&&!f.environment.AcquireStudioResources(binding,f.Live()).resource);
  CHECK(change.Complete()&&f.environment.AcquireStudioResources(binding,f.Live()).resource&&f.native.built==built&&!f.environment.RestartRequired());++groups;}
 {Fixture f;f.Select();StudioTest::Registrations connected(f.environment);const auto ticket=f.environment.AcquireStudioResources(f.environment.Bound().query,f.Live());
  f.store.Revoke();CHECK(!f.environment.StudioResourcesCurrent(ticket,f.Live()));++groups;}
 {Fixture f;f.Select();StudioTest::Registrations connected(f.environment);const auto ticket=f.environment.AcquireStudioResources(f.environment.Bound().query,f.Live());
  CHECK(f.environment.Retire()==E::Status::Ok&&!f.environment.StudioResourcesCurrent(ticket,f.Live()));f.Select();CHECK(!f.environment.StudioResourcesCurrent(ticket,f.Live())&&f.environment.AcquireStudioResources(f.environment.Bound().query,f.Live()).resource);++groups;}
 {Fixture a,b;a.Select();b.Select();StudioTest::Registrations c1(a.environment),c2(b.environment);auto ticket=a.environment.AcquireStudioResources(a.environment.Bound().query,a.Live());
  ticket.query=b.environment.Bound().query;CHECK(!b.environment.StudioResourcesCurrent(ticket,b.Live()));++groups;}
 {Fixture f;f.Select();auto events=f.environment.StudioEvents();StudioTest::Registrations connected(f.environment);const auto ticket=f.environment.AcquireStudioResources(f.environment.Bound().query,f.Live());
  const auto destroyed=f.native.destroyed;std::thread t([&]{events.Fault();});t.join();CHECK(f.native.destroyed==destroyed);
  CHECK(!f.environment.StudioResourcesCurrent(ticket,f.Live())&&f.environment.RestartRequired()&&f.native.destroyed==f.native.built);++groups;}
 {Fixture f;f.Select();StudioTest::Registrations connected(f.environment);const auto ticket=f.environment.AcquireStudioResources(f.environment.Bound().query,f.Live());
  Borrow b;SC::Adapter cache(b.cache.Calls());b.cache.during=[&](char p){if(p=='d'){auto m=f.environment.StudioEvents().Begin(SL::Boundary::ModelRetirement);m.Complete();}};
  CHECK(!cache.WithCurrentContents(17,[&]{return f.environment.StudioResourcesCurrent(ticket,f.Live());},[](const SC::Header&,const SD::Snapshot&){return SC::Use::Complete;}));CHECK(b.Clean()&&!f.environment.RestartRequired());++groups;}
 {Fixture f;f.Select();StudioTest::Registrations connected(f.environment);const auto ticket=f.environment.AcquireStudioResources(f.environment.Bound().query,f.Live());
  Borrow b;SC::Adapter cache(b.cache.Calls());b.cache.during=[&](char p){if(p=='e')f.environment.Retire();};
  CHECK(!cache.WithCurrentContents(17,[&]{return f.environment.StudioResourcesCurrent(ticket,f.Live());},[](const SC::Header&,const SD::Snapshot&){return SC::Use::Complete;}));CHECK(b.Clean()&&f.native.destroyed==f.native.built);++groups;}
 {Fixture f;f.Select();auto events=f.environment.StudioEvents();StudioTest::Registrations connected(f.environment);const auto ticket=f.environment.AcquireStudioResources(f.environment.Bound().query,f.Live());
  CHECK(!f.environment.StudioResourcesCurrent(ticket,[&](const L::Lease& lease){events.Revoke();return f.store.Current(lease,f.context);}));++groups;}
 {Fixture f;f.Select();StudioTest::Registrations connected(f.environment);const auto binding=f.environment.Bound().query;const auto ticket=f.environment.AcquireStudioResources(binding,f.Live());
  unsigned reads=0;bool ready=true;std::thread wrong([&]{auto source=[&](const L::Lease&){++reads;return true;};
   ready=bool(f.environment.AcquireStudioResources(binding,source).resource)||f.environment.StudioResourcesCurrent(ticket,source);});wrong.join();
  CHECK(!ready&&!reads&&f.native.destroyed==0);++groups;}
 {Fixture f;f.Select();auto events=f.environment.StudioEvents();StudioTest::Registrations connected(f.environment);const auto ticket=f.environment.AcquireStudioResources(f.environment.Bound().query,f.Live());
  auto call=f.Call();A::CommandScope command(f.gate,f.player,f.execution);f.native.during=[&]{events.Fault();
   assert(!f.environment.StudioResourcesCurrent(ticket,f.Live()));assert(f.native.destroyed==0);};
  CHECK(f.environment.Static(f.gate,command.Get(),call,{},f.Live()).status!=S::Status::CompleteStatic);
  CHECK(f.environment.RestartRequired()&&f.native.destroyed==f.native.built);++groups;}
 {Borrow b;SC::Adapter cache(b.cache.Calls());
  CHECK(!cache.WithCurrentContents(17,[]{return true;},[](const SC::Header&,const SD::Snapshot&){return SC::Use::Fault;}));
  const auto reason=cache.Reason();CHECK(!cache.WithCurrentContents(17,{},[](const SC::Header&,const SD::Snapshot&){return SC::Use::Complete;}));
  CHECK(cache.Reason()==reason&&cache.Faulted()&&cache.HoldsLock()&&cache.HoldsReference()&&cache.Uncertain());++groups;}
 {Borrow b;SC::Adapter cache(b.cache.Calls());const auto reason=cache.Reason();bool result=true;
  std::thread wrong([&]{result=cache.WithCurrentContents(17,{},[](const SC::Header&,const SD::Snapshot&){return SC::Use::Complete;});});wrong.join();
  CHECK(!result&&cache.Reason()==reason&&b.cache.calls.empty());++groups;}
 std::printf("PortalStudioRevocation: %u groups passed; SAME Owner and post-cleanup guard, fixture observer coverage.\n",groups);
}
