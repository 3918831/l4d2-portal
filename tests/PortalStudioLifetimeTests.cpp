#include "fixtures/PortalStudioRegistrationFixture.h"
#include "../src/Portal/PortalStudioLifetime.h"
#include <atomic>
#include <cstdio>
#include <thread>
#include <new>
#include <utility>
namespace L=PortalStudioLifetime;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
int main()
{
 unsigned groups=0;
 {L::Lifetime l;CHECK(!l.Observe());std::array<L::Subscription,L::kBoundaryCount> slots;
  for(unsigned i=0;i<L::kBoundaryCount-1;++i){slots[i]=l.Register(L::Boundary(i));CHECK(!l.Observe());}
  slots.back()=l.Register(L::Boundary::MapLifetime);auto stamp=l.Observe();CHECK(stamp&&l.Current(stamp));++groups;}
 {L::Lifetime l;auto o=l.Events();StudioTest::Registrations connected(l);const auto old=l.Observe();auto mutation=o.Begin(L::Boundary::Flush);
  CHECK(mutation&&!l.Current(old)&&!l.Observe());CHECK(mutation.Complete());CHECK(l.Observe()&&!l.Current(old)&&!mutation.Complete());++groups;}
 {L::Lifetime l;auto o=l.Events();StudioTest::Registrations connected(l);auto a=o.Begin(L::Boundary::ReloadCollision);auto b=o.Begin(L::Boundary::SharedCollisionBinding);
  CHECK(a&&b&&!l.Observe());CHECK(a.Complete()&&!l.Observe());CHECK(b.Complete()&&l.Observe());++groups;}
 {L::Lifetime l;auto o=l.Events();StudioTest::Registrations connected(l);const auto old=l.Observe();{auto missing=o.Begin(L::Boundary::HeaderDiscard);CHECK(missing);}
  CHECK(l.Faulted()&&!l.Observe()&&!l.Current(old));CHECK(!l.Register(L::Boundary::Flush)&&!l.Observe());++groups;}
 {L::Lifetime l;auto o=l.Events();StudioTest::Registrations connected(l);auto a=o.Begin(L::Boundary::DestroyCollision);auto b=std::move(a);
  CHECK(!a&&b&&!a.Complete()&&b.Complete()&&!l.Faulted()&&l.Observe());++groups;}
 {L::Lifetime l;auto o=l.Events();StudioTest::Registrations connected(l);auto a=o.Begin(L::Boundary::Flush);auto b=o.Begin(L::Boundary::ResourcePublication);a=std::move(b);
  CHECK(l.Faulted()&&!l.Observe()&&!a.Complete()&&!b);++groups;}
 {L::Lifetime a,b;StudioTest::Registrations ca(a),cb(b);const auto stamp=a.Observe();CHECK(stamp&&!b.Current(stamp));++groups;}
 {L::Lifetime l;auto o=l.Events();StudioTest::Registrations connected(l);auto old=l.Observe();auto& sub=connected[L::Boundary::HeaderDiscard];sub.Close();CHECK(!l.Current(old)&&!l.Observe());
  sub=l.Register(L::Boundary::HeaderDiscard);CHECK(sub&&l.Observe()&&!l.Current(old));++groups;}
 {L::Lifetime l;auto o=l.Events();StudioTest::Registrations connected(l);auto old=l.Observe();o.Revoke();CHECK(!l.Current(old)&&l.Observe()&&!l.Faulted());++groups;}
 {L::Lifetime l;auto o=l.Events();StudioTest::Registrations connected(l);auto a=o.Begin(L::Boundary::ModelRetirement);o.Fault();CHECK(!a.Complete()&&l.Faulted()&&!l.Observe());++groups;}
 {L::Stamp old;L::Observer stale;
  alignas(L::Lifetime) unsigned char bytes[sizeof(L::Lifetime)];auto* first=new(bytes)L::Lifetime;stale=first->Events();StudioTest::Registrations c1(*first);auto writer=c1[L::Boundary::Flush].Entry();old=first->Observe();first->~Lifetime();
  auto* second=new(bytes)L::Lifetime;StudioTest::Registrations c2(*second);L::Admission result;CHECK(!second->Current(old)&&second->Observe()&&!writer.TryBegin(result)&&result==L::Admission::Detached&&!stale.Begin(L::Boundary::Flush));second->~Lifetime();++groups;}
 {L::Lifetime l;auto o=l.Events();StudioTest::Registrations connected(l);auto old=l.Observe();std::atomic<unsigned> step{0};bool completed=false;
  std::thread t([&]{auto mutation=o.Begin(L::Boundary::ResourcePublication);step.store(1);while(step.load()!=2)std::this_thread::yield();completed=mutation.Complete();});
  while(step.load()!=1)std::this_thread::yield();CHECK(!l.Current(old)&&!l.Observe());step.store(2);t.join();CHECK(completed&&l.Observe()&&!l.Current(old));++groups;}
 {L::Lifetime l;auto o=l.Events();StudioTest::Registrations connected(l);auto old=l.Observe();std::thread a([&]{for(unsigned i=0;i<1000;++i){auto m=o.Begin(L::Boundary::Flush);m.Complete();}});
  std::thread b([&]{for(unsigned i=0;i<1000;++i){auto m=o.Begin(L::Boundary::HeaderDiscard);m.Complete();}});a.join();b.join();CHECK(!l.Faulted()&&!l.Current(old)&&l.Observe());++groups;}
 {L::Lifetime l;auto o=l.Events();StudioTest::Registrations connected(l);CHECK(!l.Register(L::Boundary::Count)&&l.Faulted()&&!l.Observe());++groups;}
 {L::Lifetime l;auto o=l.Events();StudioTest::Registrations connected(l);CHECK(!o.Begin(L::Boundary::Count)&&l.Faulted());++groups;}
 {L::Lifetime l;auto o=l.Events();CHECK(!l.ReportProtectedRead());StudioTest::Registrations connected(l);
  CHECK(l.Observe()&&!l.ObserveRead());auto lease=l.ReportProtectedRead();auto read=l.ObserveRead();
  CHECK(lease&&read&&l.Current(read)&&!l.ReportProtectedRead());++groups;
  bool other=false;std::thread t([&]{other=bool(l.ObserveRead())||l.Current(read)||bool(l.ReportProtectedRead());});
  t.join();CHECK(!other&&l.Current(read));++groups;
  auto value=l.Observe();lease.End();CHECK(l.Current(value)&&!l.Current(read)&&!l.ObserveRead());
  {auto second=l.ReportProtectedRead();CHECK(second&&l.ObserveRead()&&!l.Current(read));}
  CHECK(!l.ObserveRead()&&l.Current(value));++groups;}
 {L::Lifetime l;auto o=l.Events();StudioTest::Registrations connected(l);auto lease=l.ReportProtectedRead();auto read=l.ObserveRead();
  auto m=o.Begin(L::Boundary::ResourcePublication);CHECK(m&&!l.Current(read)&&!l.ObserveRead()&&m.Complete());
  CHECK(!l.ObserveRead()&&!l.ReportProtectedRead());lease.End();auto fresh=l.ReportProtectedRead();
  CHECK(fresh&&l.ObserveRead()&&!l.Current(read));++groups;}
 {L::ProtectedRead lease;L::Observer o;{L::Lifetime l;o=l.Events();StudioTest::Registrations connected(l);lease=l.ReportProtectedRead();CHECK(lease);}
  lease.End();CHECK(!o.Begin(L::Boundary::Flush));++groups;}
 {L::Lifetime l;auto o=l.Events();StudioTest::Registrations connected(l);auto lease=l.ReportProtectedRead();auto read=l.ObserveRead();
  CHECK(lease&&read);std::thread wrong([&]{lease.End();});wrong.join();
  CHECK(l.Faulted()&&!l.Current(read)&&!l.Observe()&&!l.ReportProtectedRead());++groups;}
 using B=L::Boundary;using A=L::Admission;
 for(unsigned slot=0;slot<L::kBoundaryCount;++slot)
 {
  const B boundary=B(slot);
  L::Lifetime l;StudioTest::Registrations connected(l);auto& owner=connected[boundary];
  const auto stamp=l.Observe();const auto old=owner.Entry();
  CHECK(stamp&&!l.Register(boundary)&&l.Current(stamp)&&!old.Drained());
  auto read=l.ReportProtectedRead();CHECK(read);
  A result;CHECK(!old.TryBegin(result)&&result==A::Busy);
  bool rejected=false;
  std::thread delayed([&]{A answer;rejected=!old.TryBegin(answer)&&answer==A::Busy;});
  delayed.join();CHECK(rejected&&l.Current(stamp));
  owner.Close();CHECK(!l.Current(stamp)&&!old.Drained()&&!l.Observe()&&!l.Register(boundary));
  read.End();CHECK(old.Drained());
  std::thread reconnect([&]{rejected=!l.Register(boundary);});reconnect.join();
  CHECK(rejected&&!l.Observe());owner=l.Register(boundary);CHECK(owner&&l.Observe());
  auto now=l.Observe();
  std::thread late([&]{A answer;rejected=!old.TryBegin(answer)&&answer==A::Detached;});
  late.join();CHECK(rejected&&l.Current(now)&&!l.Current(stamp));
  auto current=owner.Entry();auto operation=current.TryBegin(result);
  CHECK(operation&&result==A::Admitted&&!l.Current(now)&&!l.ReportProtectedRead());
  owner.Close();CHECK(!current.Drained()&&!l.Register(boundary));
  CHECK(operation.Complete()&&current.Drained()&&!l.Observe());
  owner=l.Register(boundary);CHECK(l.Observe()&&!current.TryBegin(result)&&result==A::Detached);++groups;
 }
 {L::Lifetime l;StudioTest::Registrations reg(l);A r;
  auto outer=reg[B::Flush].Entry().TryBegin(r);auto inner=reg[B::HeaderDiscard].Entry().TryBegin(r);
  CHECK(outer&&inner&&r==A::Admitted&&!l.Observe()&&!l.ReportProtectedRead());
  auto other=reg[B::ModelRetirement].Entry();
  bool busy=false;std::thread t([&]{A result;busy=!other.TryBegin(result)&&result==A::Busy;});t.join();
  CHECK(busy&&inner.Complete()&&!l.Observe()&&outer.Complete()&&l.Observe());++groups;}
 {L::Lifetime l;StudioTest::Registrations reg(l);A r;
  const auto write=reg[B::ReloadCollision].Entry();auto event=l.Events().Begin(B::HeaderDiscard);
  CHECK(!write.TryBegin(r)&&r==A::Busy&&event.Complete());
  auto a=write.TryBegin(r);auto b=std::move(a);
  CHECK(!a&&b&&b.Complete()&&!b.Complete()&&l.Observe());++groups;}
 {L::Lifetime l;StudioTest::Registrations reg(l);A r;auto write=reg[B::HeaderDiscard].Entry();
  {auto aborted=write.TryBegin(r);CHECK(aborted);}
  CHECK(l.Faulted()&&!write.TryBegin(r)&&r==A::Fault&&!l.Observe());++groups;}
 {L::Lifetime l;StudioTest::Registrations reg(l);A r;const auto write=reg[B::SharedCollisionBinding].Entry();
  auto a=write.TryBegin(r);bool completed=true;std::thread wrong([&]{completed=a.Complete();});wrong.join();
  CHECK(!completed&&l.Faulted()&&!l.Observe());++groups;}
 {L::Writer late;L::Mutation pending;A r;{L::Lifetime l;StudioTest::Registrations reg(l);
   late=reg[B::NotifyRegistration].Entry();pending=late.TryBegin(r);CHECK(pending);}
  CHECK(!late.Drained()&&!late.TryBegin(r)&&r==A::Detached);
  CHECK(!pending.Complete()&&late.Drained());++groups;}
 {L::Lifetime l;StudioTest::Registrations reg(l);A r;auto& slot=reg[B::MapLifetime];
  const auto writer=slot.Entry();auto replacement=std::move(slot);
  CHECK(!slot&&replacement&&l.Observe()&&!writer.Drained());
  replacement=std::move(reg[B::Flush]);CHECK(!l.Observe()&&writer.Drained()&&!writer.TryBegin(r)&&r==A::Detached);++groups;}
 // Overlap real threads with a controlled payload. All writer attempts are
 // retried outside the guard. Never wait with a reader or writer held.
 {L::Lifetime l;StudioTest::Registrations reg(l);
  const auto write=reg[B::ResourcePublication].Entry();std::atomic<int> depth{0},count{0};
  std::atomic<bool> start{false},failed{false};
  auto run=[&]{while(!start.load())std::this_thread::yield();
   for(unsigned i=0;i<1000&&!failed;){
    A r;auto a=write.TryBegin(r);
    if(!a){if(r!=A::Busy)failed=true;std::this_thread::yield();continue;}
    if(++depth!=1)failed=true;
    ++count;if(--depth!=0||!a.Complete())failed=true;++i;
   }};
  std::thread first(run),second(run);start=true;
  for(unsigned n=0;n<1000&&!failed;){
   auto read=l.ReportProtectedRead();if(!read){std::this_thread::yield();continue;}
   const auto before=count.load();const auto stamp=l.ObserveRead();
   if(depth.load()||!l.Current(stamp)||before!=count.load())failed=true;++n;
  }
  first.join();second.join();CHECK(!failed&&count==2000&&!depth&&l.Observe()&&!l.Faulted());++groups;}
 std::printf("PortalStudioLifetime: %u groups passed; nine subscriptions, 2000 admitted writes and 1000 protected reads.\n",groups);
}
