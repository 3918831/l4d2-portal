#include "../src/Portal/PortalParticipant.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <new>
#include <thread>

namespace P = PortalParticipant;
using Domain = PortalStaticMetadata::Domain;
static const P::Key player{7, 0x12001, Domain::Client};
static const P::Execution execution{10, 500, 0};
static const P::Binding binding{{7, 3}, 0};
#define CHECK(value) do { if (!(value)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #value); std::exit(1); } } while (0)

static void ValidScopeAndReturn()
{
    P::Gate gate; CHECK(gate.Bind(binding)); P::Ticket expired;
    CHECK(!gate.Current(expired, player, execution, binding));
    {
        P::CommandScope scope(gate, player, execution); expired = scope.Get();
        CHECK(gate.Current(expired, player, execution, binding));
    }
    CHECK(!gate.Current(expired, player, execution, binding));
}
static void FullHandleAndDomains()
{
    P::Gate gate; CHECK(gate.Bind(binding)); P::CommandScope scope(gate, player, execution);
    auto key = player; key.entityHandle = 0x22001;
    CHECK(!gate.Current(scope.Get(), key, execution, binding));
    key = player; key.domain = Domain::Server;
    CHECK(!gate.Current(scope.Get(), key, execution, binding));
    key = player; ++key.map;
    CHECK(!gate.Current(scope.Get(), key, execution, binding));
    auto e = execution; ++e.predictionPass;
    CHECK(!gate.Current(scope.Get(), player, e, binding));
    auto b = binding; b.entrySide = 1;
    CHECK(!gate.Current(scope.Get(), player, execution, b));
}
static void BindingAbaAndRevoke()
{
    P::Gate gate; CHECK(gate.Bind(binding));
    P::CommandScope outer(gate, player, execution); const auto old = outer.Get();
    auto newer = binding; ++newer.version.pair;
    CHECK(gate.Bind(newer)); CHECK(gate.Bind(binding));
    CHECK(!gate.Current(old, player, execution, binding));
    {
        P::CommandScope inner(gate, player, execution);
        CHECK(gate.Current(inner.Get(), player, execution, binding));
        gate.Revoke(); CHECK(!gate.Current(inner.Get(), player, execution, binding));
    }
    CHECK(!gate.Current(old, player, execution, binding));
    CHECK(gate.Bind(binding));
    { P::CommandScope live(gate, player, execution); CHECK(gate.Current(live.Get(), player, execution, binding)); }
}
static void NestedInvalidScope()
{
    P::Gate gate; CHECK(gate.Bind(binding)); P::CommandScope outer(gate, player, execution);
    auto invalid = player; invalid.entityHandle = UINT32_MAX;
    {
        P::CommandScope inner(gate, invalid, execution);
        CHECK(!gate.Current(outer.Get(), player, execution, binding));
        CHECK(!gate.Current(inner.Get(), invalid, execution, binding));
    }
    CHECK(gate.Current(outer.Get(), player, execution, binding));
    auto server = player; server.domain = Domain::Server;
    {
        P::CommandScope inner(gate, server, execution);
        CHECK(gate.Current(inner.Get(), server, execution, binding));
        CHECK(!gate.Current(outer.Get(), player, execution, binding));
    }
    CHECK(gate.Current(outer.Get(), player, execution, binding));
}
static void ReplayIsNewExecution()
{
    P::Gate gate; CHECK(gate.Bind(binding)); P::Ticket old;
    { P::CommandScope scope(gate, player, execution); old = scope.Get(); }
    auto replay = execution; ++replay.invocation; ++replay.predictionPass;
    { P::CommandScope scope(gate, player, replay);
      CHECK(gate.Current(scope.Get(), player, replay, binding));
      CHECK(!gate.Current(old, player, execution, binding));
      CHECK(!gate.Current(scope.Get(), player, execution, binding)); }
    for (const auto command : {INT32_MAX, INT32_MIN, 0, -1})
    {
        ++replay.invocation; replay.commandNumber = command;
        P::CommandScope scope(gate, player, replay);
        CHECK(gate.Current(scope.Get(), player, replay, binding));
    }
}
static void WrongThread()
{
    P::Gate gate; CHECK(gate.Bind(binding)); P::CommandScope outer(gate, player, execution);
    std::thread worker([&] {
        CHECK(!gate.Current(outer.Get(), player, execution, binding));
        CHECK(!gate.Bind(binding)); gate.Revoke();
        P::CommandScope invalid(gate, player, execution);
        CHECK(!gate.Current(invalid.Get(), player, execution, binding));
    });
    worker.join(); CHECK(gate.Current(outer.Get(), player, execution, binding));
}
static void InvalidInputRevokes()
{
    P::Gate gate; CHECK(gate.Bind(binding)); P::CommandScope outer(gate, player, execution);
    for (const auto b : {P::Binding{{0, 3}, 0}, P::Binding{{7, 0}, 0}, P::Binding{{7, 3}, 2}})
    {
        CHECK(!gate.Bind(b)); CHECK(!gate.Current(outer.Get(), player, execution, binding));
    }
    CHECK(gate.Bind(binding)); auto e = execution; e.invocation = 0;
    { P::CommandScope scope(gate, player, e); CHECK(!gate.Current(scope.Get(), player, e, binding)); }
    auto key = player; key.domain = static_cast<Domain>(99);
    { P::CommandScope scope(gate, key, execution); CHECK(!gate.Current(scope.Get(), key, execution, binding)); }
}
static void GateIdentityAndDestructionOrder()
{
    P::Gate first, second; CHECK(first.Bind(binding)); CHECK(second.Bind(binding));
    P::CommandScope a(first, player, execution), b(second, player, execution);
    CHECK(!second.Current(a.Get(), player, execution, binding));
    alignas(P::Gate) unsigned char storage[sizeof(P::Gate)];
    auto* gate = new (storage) P::Gate; CHECK(gate->Bind(binding)); P::Ticket stale;
    { P::CommandScope s(*gate, player, execution); stale = s.Get(); }
    gate->~Gate(); gate = new (storage) P::Gate; CHECK(gate->Bind(binding));
    { P::CommandScope s(*gate, player, execution); CHECK(!gate->Current(stale, player, execution, binding)); }
    auto* outer = new P::CommandScope(*gate, player, execution);
    auto* inner = new P::CommandScope(*gate, player, execution);
    const auto ticket = inner->Get(); delete outer;
    CHECK(!gate->Current(ticket, player, execution, binding)); delete inner;
    CHECK(!gate->Current(ticket, player, execution, binding)); gate->~Gate();
}
static void CapturedBindingEndsAllScopes()
{
    P::Gate gate;
    CHECK(!gate.CaptureRevocation());
    CHECK(gate.Bind(binding));
    auto first = gate.CaptureRevocation();
    CHECK(first);
    P::CommandScope outer(gate, player, execution);
    {
        auto server = player; server.domain = Domain::Server;
        P::CommandScope inner(gate, server, execution);
        auto second = gate.CaptureRevocation();
        CHECK(gate.Current(inner.Get(), server, execution, binding));
        std::thread worker([&, first] {
            CHECK(!gate.CaptureRevocation());
            CHECK(first.Revoke());
            CHECK(!first.Revoke());
        });
        worker.join();
        CHECK(!second && !second.Revoke() && !gate.CaptureRevocation());
        CHECK(!gate.Current(inner.Get(), server, execution, binding));
    }
    CHECK(!gate.Current(outer.Get(), player, execution, binding));
    P::CommandScope next(gate, player, execution);
    CHECK(!gate.Current(next.Get(), player, execution, binding));
}
static void CapturedBindingDoesNotFollowOwner()
{
    P::BindingRevocation stale;
    CHECK(!stale && !stale.Revoke());
    {
        P::Gate gate, other;
        CHECK(gate.Bind(binding) && other.Bind(binding));
        P::CommandScope unrelated(other, player, execution);
        stale = gate.CaptureRevocation();
        CHECK(stale && gate.Bind(binding));
        P::CommandScope fresh(gate, player, execution);
        const auto current = gate.CaptureRevocation();
        CHECK(!stale && !stale.Revoke());
        CHECK(current && gate.Current(fresh.Get(), player, execution, binding));
        CHECK(current.Revoke() && !gate.Current(fresh.Get(), player, execution, binding));
        CHECK(other.Current(unrelated.Get(), player, execution, binding));
        CHECK(gate.Bind(binding));
        stale = gate.CaptureRevocation(); gate.Revoke();
        CHECK(!stale && !stale.Revoke() && !gate.CaptureRevocation());
        CHECK(gate.Bind(binding));
        stale = gate.CaptureRevocation();
        CHECK(stale && !gate.Bind({}) && !stale.Revoke());
        CHECK(gate.Bind(binding)); stale = gate.CaptureRevocation(); CHECK(stale);
    }
    CHECK(!stale && !stale.Revoke());
}
static void CapturedBindingRace()
{
    P::Gate gate;
    for (unsigned i = 0; i < 32; ++i)
    {
        CHECK(gate.Bind(binding));
        const auto captured = gate.CaptureRevocation();
        bool a = false, b = false;
        std::thread left([&, captured] { a = captured.Revoke(); });
        std::thread right([&, captured] { b = captured.Revoke(); });
        if (i % 2) CHECK(gate.Bind(binding));
        left.join(); right.join();
        CHECK(!(a && b) && !captured && !captured.Revoke());
        P::CommandScope scope(gate, player, execution);
        CHECK(gate.Current(scope.Get(), player, execution, binding) == bool(i % 2));
        if (!(i % 2)) CHECK(a != b);
    }
}
using Change = P::PartitionChange;
using State = Change::Status;
static void ReadIdentityAndClose()
{
    P::Gate gate; CHECK(gate.Bind(binding));
    P::CommandScope command(gate, player, execution);
    auto wrong = execution; ++wrong.invocation;
    P::QueryRead stale(gate, command.Get(), player, wrong, binding);
    CHECK(!stale && !stale.Finish());
    P::QueryRead first(gate, command.Get(), player, execution, binding);
    CHECK(first);
    std::thread([&]{CHECK(!first.Finish());}).join();
    P::QueryRead duplicate(gate, command.Get(), player, execution, binding);
    CHECK(!duplicate && !duplicate.Finish());
    CHECK(first.Finish() && !first.Finish());
    {
        P::QueryRead second(gate, command.Get(), player, execution, binding); CHECK(second);
    }
    P::QueryRead third(gate, command.Get(), player, execution, binding); CHECK(third);
    CHECK(!gate.Bind(binding) && !gate.Bind(binding));
    CHECK(!third.Finish() && gate.Bind(binding));
    CHECK(!gate.Current(command.Get(), player, execution, binding));
}
static void BeforeAndDuringRead()
{
    Change detached(P::BindingRevocation{});
    CHECK(detached.Poll()==State::Rejected && !detached.Complete());
    for (const bool inside : {false,true})
    {
        P::Gate gate; CHECK(gate.Bind(binding));
        P::CommandScope cmd(gate, player, execution);
        const auto observed = gate.CaptureRevocation();
        std::unique_ptr<P::QueryRead> read;
        if (inside)
        {
            read = std::make_unique<P::QueryRead>(gate,cmd.Get(),player,execution,binding); CHECK(*read);
        }
        Change mutation(observed);
        CHECK(!observed && !observed.Revoke() && !gate.CaptureRevocation());
        CHECK(!gate.Current(cmd.Get(),player,execution,binding));
        CHECK(!gate.Bind(binding));
        Change duplicate(observed);
        CHECK(duplicate.Poll()==State::Rejected && !duplicate.Complete());
        if (inside)
        {
            CHECK(mutation.Poll()==State::Draining && !mutation.Complete());
            CHECK(!read->Finish());
        }
        CHECK(mutation.Poll()==State::Ready && !gate.Bind(binding));
        P::QueryRead blocked(gate,cmd.Get(),player,execution,binding); CHECK(!blocked);
        CHECK(mutation.Complete() && !mutation.Complete());
        CHECK(!gate.Current(cmd.Get(),player,execution,binding));
        CHECK(gate.Bind(binding));
        Change late(observed); CHECK(late.Poll()==State::Rejected);
        P::CommandScope next(gate,player,execution);
        CHECK(gate.Current(next.Get(),player,execution,binding));
    }
}
static void UnfinishedChange()
{
    for(const bool active : {false,true})
    {
        P::Gate gate; CHECK(gate.Bind(binding));
        P::CommandScope cmd(gate, player, execution);
        std::unique_ptr<P::QueryRead> read;
        if(active)read=std::make_unique<P::QueryRead>(gate,cmd.Get(),player,execution,binding);
        {
            Change pending(gate.CaptureRevocation());
            CHECK(pending.Poll()==(active?State::Draining:State::Ready));
        }
        if(active)CHECK(!read->Finish());
        gate.Revoke();
        CHECK(!gate.Bind(binding) && !gate.CaptureRevocation());
    }
    auto gate = std::make_unique<P::Gate>(); CHECK(gate->Bind(binding));
    Change work(gate->CaptureRevocation()); CHECK(work.Poll()==State::Ready);
    gate.reset();
    CHECK(work.Poll()==State::Rejected && !work.Complete());
}
static void ConcurrentReadExit()
{
    for(unsigned i=0;i<128;++i)
    {
        P::Gate gate; CHECK(gate.Bind(binding));
        P::CommandScope cmd(gate,player,execution);
        const auto signal=gate.CaptureRevocation();
        P::QueryRead read(gate,cmd.Get(),player,execution,binding); CHECK(read);
        std::atomic<bool> start{false};
        std::unique_ptr<Change> pending;
        State observed=State::Rejected;
        std::thread worker([&]{
            while(!start.load())std::this_thread::yield();
            pending=std::make_unique<Change>(signal);
            observed=pending->Poll();
        });
        start.store(true);
        if(i%3==0)worker.join();
        else if(i%3==1)std::this_thread::yield();
        const bool finished=read.Finish();
        if(worker.joinable())worker.join();
        CHECK(observed!=State::Rejected && pending->Poll()==State::Ready);
        if(finished)CHECK(observed==State::Ready);
        if(i%3==0)CHECK(observed==State::Draining && !finished);
        CHECK(!gate.Bind(binding) && pending->Complete() && gate.Bind(binding));
    }
}
static void ConcurrentEntry()
{
    for(unsigned i=0;i<128;++i)
    {
        P::Gate gate; CHECK(gate.Bind(binding));
        P::CommandScope cmd(gate,player,execution);
        const auto signal=gate.CaptureRevocation();
        std::unique_ptr<Change> a,b;
        std::thread left([&]{a=std::make_unique<Change>(signal);});
        P::QueryRead read(gate,cmd.Get(),player,execution,binding);
        std::thread right([&]{b=std::make_unique<Change>(signal);});
        left.join(); right.join();
        CHECK((a->Poll()==State::Rejected)!=(b->Poll()==State::Rejected));
        auto& pending = a->Poll()==State::Rejected ? *b : *a;
        CHECK(pending.Poll()==(read?State::Draining:State::Ready));
        CHECK(!read.Finish() && pending.Poll()==State::Ready && pending.Complete());
        CHECK(!gate.Current(cmd.Get(),player,execution,binding));
    }
}
int main()
{
    ValidScopeAndReturn(); FullHandleAndDomains(); BindingAbaAndRevoke(); NestedInvalidScope();
    ReplayIsNewExecution(); WrongThread(); InvalidInputRevokes(); GateIdentityAndDestructionOrder();
    CapturedBindingEndsAllScopes(); CapturedBindingDoesNotFollowOwner(); CapturedBindingRace();
    ReadIdentityAndClose(); BeforeAndDuringRead(); UnfinishedChange(); ConcurrentReadExit(); ConcurrentEntry();
    std::puts("PortalParticipant: 16 behavior groups passed.");
}
