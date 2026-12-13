#include "../src/Portal/PortalHostPrediction.h"
#include <cassert>
#include <climits>
#include <cstdio>
#include <initializer_list>

namespace H=PortalHostPrediction;
namespace P=PortalParticipant;
namespace I=PortalClientInventory;
using E=H::Event;
using M=H::Mode;
constexpr P::Binding binding{{8,5},0};
constexpr P::Key player{8,0x4001,P::Domain::Client};
constexpr P::Execution execution{1,22,0};
constexpr unsigned world=0x2000;
static H::Frame Publish(I::Stream& stream,unsigned update=1)
{
    assert(stream.Start(8,update,0x804001,{{world,2,1},{0x804001,4,3}}));
    auto f=stream.Finish(8,update,player.entityHandle,{{world,1,I::State::Active,1},{player.entityHandle,3,I::State::Active,1}});
    assert(f.Current(8,player.entityHandle,world));return f;
}
struct Test
{
    P::Gate gate;
    I::Stream stream;
    H::Frame frame=Publish(stream);
    H::Session host;
    H::Cycle cycle;
    explicit Test(M mode=M::Serial):cycle(host.Begin(mode,8))
    {assert(cycle&&gate.Bind(binding));}
    bool Current(const H::Permit& p,const P::Execution& run=execution)const
    {return p.Current(gate,player,run,binding,frame,world);}
    void Denied()
    {
        H::CommandScope c(cycle,gate,player,execution);
        assert(gate.Current(c.Get(),player,execution,binding)&&!Current(c.Exit()));
    }
};
static unsigned Sequences()
{
    unsigned cases=0;
    for(auto mode:{M::Serial,M::Threaded})for(unsigned packets:{0u,1u,3u})
    for(int number:{0,-1,INT_MIN,INT_MAX,55})
    {
        Test t(mode);const auto cycle=t.cycle;
        t.Denied();
        for(unsigned i=0;i<packets;++i)
        {
            if(mode==M::Serial)
            {
                assert(cycle.Observe(E::InlineServerBegin));t.Denied();
                assert(cycle.Observe(E::InlineServerEnd));
            }
            assert(cycle.Observe(E::PacketBegin));t.Denied();
            if(i!=1)
            {
                // Keep a live-looking publication even on arrival. The
                // phase alone must suffice to reject a paired exit here.
                assert(cycle.Observe(E::ArrivalBegin));t.Denied();
                assert(cycle.Observe(E::ArrivalEnd));t.Denied();
            }
            assert(cycle.Observe(E::PacketEnd));t.Denied();
        }
        assert(cycle.BeginNormal(t.frame));
        H::Permit old;
        for(unsigned pass:{0u,1u,1u})
        {
            const P::Execution run{7+pass,number,pass}; // also repeat all scalar values
            H::CommandScope scope(cycle,t.gate,player,run);
            assert(!t.Current(old,run));old=scope.Exit();
            assert(t.Current(old,run));
            {
                H::CommandScope inner(cycle,t.gate,player,run);
                assert(!t.Current(old,run)&&t.Current(inner.Exit(),run));
            }
            assert(t.Current(old,run));
            {
                P::CommandScope invalid(t.gate,{},{});
                assert(!t.Current(old,run));
            }
            assert(t.Current(old,run));
        }
        assert(!t.Current(old,{8,number,1}));
        assert(cycle.Observe(E::NormalEnd));t.Denied();
        if(mode==M::Threaded)
        {
            assert(cycle.Observe(E::BeforeDispatch));t.Denied();
            assert(cycle.Observe(E::AfterJoin));t.Denied();
        }
        assert(cycle.Observe(E::End)&&!cycle);
        const auto next=t.host.Begin(mode,8);
        assert(next.BeginNormal(t.frame));
        H::CommandScope scope(next,t.gate,player,execution);
        std::thread([cycle]{cycle.Cancel();}).join();
        assert(!cycle.Observe(E::End)&&!cycle.BeginNormal(t.frame)&&t.Current(scope.Exit()));
        ++cases;
    }
    for(auto mode:{M::Serial,M::Threaded})
    {
        Test t(mode);
        if(mode==M::Threaded)assert(t.cycle.Observe(E::BeforeDispatch)&&t.cycle.Observe(E::AfterJoin));
        assert(t.cycle.Observe(E::End)&&t.host.Begin(mode,8));++cases;
    }
    return cases;
}
static unsigned Boundaries()
{
    unsigned cases=0;
    for(unsigned i=0;i<17;++i)
    {
        Test t;
        auto c=t.cycle;
        I::Stream other;auto copy=Publish(other);
        assert(t.frame.Update()==copy.Update()&&!t.frame.SamePublication(copy));
        assert(t.frame.SamePublication(t.frame)&&!H::Frame{}.SamePublication({}));
        if(i==14)
        {
            assert(c.Observe(E::End));c=t.host.Begin(M::Serial,9);
        }
        if(i==16)
        {
            H::Session temporary;
            c=temporary.Begin(M::Serial,8);assert(c.BeginNormal(t.frame));
        }
        else assert(c.BeginNormal(i==13?H::Frame{}:t.frame));
        auto key=player;
        if(i==15)key.domain=P::Domain::Server;
        H::CommandScope scope(c,t.gate,key,execution);
        const auto permit=scope.Exit();
        auto run=execution;auto b=binding;auto w=world;
        assert(t.Current(permit)==(i<13));
        switch(i)
        {
        case 0:t.frame=copy;break;
        case 1:t.frame=Publish(t.stream,2);break;
        case 2:assert(t.frame.Revoke());break;
        case 3:++w;break;
        case 4:++key.entityHandle;break;
        case 5:++b.version.pair;break;
        case 6:++b.entrySide;break;
        case 7:++run.invocation;break;
        case 8:++run.predictionPass;break;
        case 9:++run.commandNumber;break;
        case 10:assert(t.gate.Bind(binding));break;
        case 11:assert(c.Observe(E::NormalEnd));break;
        case 12:t.gate.Revoke();break;
        }
        assert(!permit.Current(t.gate,key,run,b,t.frame,w));++cases;
    }
    {
        Test t;H::CommandScope early(t.cycle,t.gate,player,execution);
        assert(t.cycle.BeginNormal(t.frame)&&!t.Current(early.Exit()));
        P::Gate other;assert(other.Bind(binding));
        H::CommandScope valid(t.cycle,t.gate,player,execution),foreign(t.cycle,other,player,execution);
        assert(t.Current(valid.Exit())&&!t.Current(foreign.Exit()));++cases;
    }
    {
        Test t;H::Cycle c;H::Permit p;
        P::CommandScope parent(t.gate,player,execution);
        {
            H::Session temporary;
            c=temporary.Begin(M::Serial,8);assert(c.BeginNormal(t.frame));
            H::CommandScope s(c,t.gate,player,execution);p=s.Exit();assert(t.Current(p));
        }
        assert(!c&&!t.Current(p)&&t.gate.Current(parent.Get(),player,execution,binding));++cases;
    }
    return cases;
}
static unsigned Interruptions()
{
    unsigned cases=0;
    for(auto mode:{M::Serial,M::Threaded})for(unsigned i=0;i<14;++i)
    {
        Test t(mode);const auto c=t.cycle;assert(c.BeginNormal(t.frame));
        H::CommandScope scope(c,t.gate,player,execution);
        const auto permit=scope.Exit();assert(t.Current(permit));
        switch(i)
        {
        case 0:assert(!c.Observe(E::BeforeDispatch));break;
        case 1:assert(!c.Observe(E::AfterJoin));break;
        case 2:assert(!c.Observe(E::PacketBegin));break;
        case 3:assert(!c.Observe(E::ArrivalBegin));break;
        case 4:assert(!c.Observe(E::InlineServerBegin));break;
        case 5:assert(!c.Observe(E::End));break;
        case 6:assert(!c.BeginNormal(t.frame));break;
        case 7:assert(!t.host.Begin(mode,8));break;
        case 8:c.Cancel();break;
        case 9:std::thread([c]{c.Cancel();}).join();break;
        case 10:std::thread([c]{assert(!c.Observe(E::NormalEnd));}).join();break;
        case 11:std::thread([c,&t]{assert(!c.BeginNormal(t.frame));}).join();break;
        case 12:
            std::thread([&]{assert(!c&&!t.Current(permit)&&!t.host.Begin(mode,8));}).join();
            assert(t.Current(permit));c.Cancel();break;
        case 13:assert(c.Observe(E::NormalEnd)&&!c.BeginNormal(t.frame));break;
        }
        assert(!t.Current(permit)&&!c&&!c.Observe(E::NormalEnd)&&!t.host.Begin(mode,8));
        assert(t.frame&&t.gate.Current(scope.Get(),player,execution,binding));++cases;
    }
    for(unsigned i=0;i<9;++i)
    {
        Test t(i==0?M::Serial:M::Threaded);const auto c=t.cycle;
        switch(i)
        {
        case 0:assert(!c.Observe(E::BeforeDispatch));break;
        case 1:assert(!c.Observe(E::InlineServerBegin));break;
        case 2:assert(c.Observe(E::PacketBegin)&&!c.BeginNormal(t.frame));break;
        case 3:assert(c.Observe(E::PacketBegin)&&c.Observe(E::ArrivalBegin)&&!c.BeginNormal(t.frame));break;
        case 4:assert(c.Observe(E::BeforeDispatch)&&!c.Observe(E::End));break;
        case 5:assert(c.Observe(E::BeforeDispatch)&&!t.host.Begin(M::Serial,8));break;
        case 6:assert(c.Observe(E::BeforeDispatch)&&!c.BeginNormal(t.frame));break;
        case 7:assert(c.Observe(E::BeforeDispatch)&&c.Observe(E::AfterJoin)&&!c.BeginNormal(t.frame));break;
        case 8:assert(c.Observe(E::PacketBegin)&&c.Observe(E::ArrivalBegin)&&c.Observe(E::ArrivalEnd)
                    &&!c.Observe(E::ArrivalBegin));break;
        }
        assert(!c&&!t.host.Begin(M::Serial,8));t.Denied();++cases;
    }
    return cases;
}
int main()
{
    const auto sequences=Sequences(),boundaries=Boundaries(),interruptions=Interruptions();
    std::printf("Host prediction: %u sequences, %u bindings, %u interruptions passed.\n",
        sequences,boundaries,interruptions);
}
