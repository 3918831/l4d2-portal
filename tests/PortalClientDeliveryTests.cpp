#include "../src/Portal/PortalClientDelivery.h"
#include <cstdio>
#include <thread>

namespace C=PortalClientDelivery;
namespace I=PortalClientInventory;
using W=I::Word;
using Phase=C::Stage;
using Kind=C::Packet;
using State=C::Presence;
#define CHECK(x) do { if(!(x)){std::printf("FAIL line %u: %s\n",unsigned(__LINE__),#x);return 1;} } while(false)

namespace
{
    // The two handles in each pair were recorded in the same local run.
    constexpr W world=77840384,actor=85504001,cw=2342912,ca=1617921;
    constexpr W box=0xabcde002,cb=0xde002,alias=box^(1u<<22);
    struct Scene
    {
        C::Receiver receiver;
        C::Pack sent;
        C::Receipt in;
        C::Population observed;
        Scene()
        {
            sent.recipient=actor;
            sent.source=C::Source::CurrentPack;
            sent.snapshot={{world,572,0},{actor,395,17},{box,222,31},{0x44440003,68,32}};
            for(unsigned i=0;i<3;++i)sent.transmit.set(i);
            observed.player=ca;
            observed.cells.resize(2048,{State::Empty});
            observed.cells[0]={State::Active,cw,0};
            observed.cells[1]={State::Active,ca,17};
            observed.cells[2]={State::Active,cb,31};
            Next(1,Kind::Full);
        }
        void Next(unsigned n,Kind kind=Kind::Delta)
        {
            sent.key={5,n,300+n,0};
            in={sent.key,kind};
            observed.key=sent.key;
            observed.transmit=sent.transmit;
        }
        bool Begin(){return receiver.Begin(sent,in);}
        bool Stage(Phase s){return receiver.Returned(in.key,s);}
        bool Add(W h,W type){return receiver.Created(in.key,h,type);}
        bool Drop(W h){return receiver.Removed(in.key,h);}
        bool First()
        {
            return Begin()&&Stage(Phase::NetworkStart)&&Add(cw,0)&&Add(ca,17)&&Add(cb,31);
        }
        bool Tail()
        {
            return Stage(Phase::PostStart)&&Stage(Phase::PostEnd)&&Stage(Phase::NetworkEnd);
        }
        I::Frame End(){return receiver.Accept(observed);}
        I::Frame Publish()
        {
            if(!First()||!Tail())return {};
            return End();
        }
        I::Frame Delta()
        {
            if(!Begin()||!Stage(Phase::NetworkStart)||!Tail())return {};
            return End();
        }
    };
}

int main()
{
    unsigned groups=0;
    {
        Scene t;auto first=t.Publish();CHECK(first.Current(5,ca,cw));
        W h=0;CHECK(first.ClientFor(box,h)&&h==cb&&!first.ClientFor(0x44440003,h));
        t.Next(2);CHECK(t.Begin()&&!first); // before prediction or full-packet erasure
        CHECK(t.Stage(Phase::NetworkStart)&&t.Tail());
        auto frame=t.End();CHECK(frame.Update()==2&&frame.ClientFor(box,h)&&h==cb);
        CHECK(!t.End()&&!frame); // the same update cannot publish twice
    }++groups;
    {
        Scene t;auto first=t.Publish();CHECK(first);
        t.sent.transmit.reset(2);t.observed.cells[2]={State::Dormant,cb,31};
        t.Next(2);auto off=t.Delta();CHECK(off&&!first);
        W h=77;CHECK(!off.ClientFor(box,h)&&h==77);
        t.sent.transmit.set(2);t.observed.cells[2]={State::Active,cb,31};
        t.Next(4);auto on=t.Delta();CHECK(on&&!off&&on.ClientFor(box,h)&&h==cb);
    }++groups;
    {
        Scene t;CHECK(t.Publish());
        t.Next(2);t.sent.snapshot[2].handle=alias;
        // Same transmitted serial and slot. Creation did not happen.
        CHECK(!t.Delta());
        t.Next(3);CHECK(!t.Delta());
        t.Next(4,Kind::Full);auto got=t.Publish();W h=0;
        CHECK(got&&got.ClientFor(alias,h)&&!got.ClientFor(box,h));
    }++groups;
    {
        Scene t;CHECK(t.Publish());
        t.Next(2);t.sent.snapshot[2].handle=alias;
        CHECK(t.Begin()&&t.Stage(Phase::NetworkStart)&&t.Drop(cb)&&t.Add(cb,31)&&t.Tail());
        auto got=t.End();W h=0;CHECK(got&&got.ClientFor(alias,h)&&h==cb);
    }++groups;
    {
        Scene t;CHECK(t.Publish());
        t.Next(2,Kind::Full);
        CHECK(t.Begin()&&t.Drop(cw)&&t.Drop(ca)&&t.Drop(cb));
        CHECK(t.Stage(Phase::NetworkStart)&&t.Add(cw,0)&&t.Add(ca,17)&&t.Add(cb,31)&&t.Tail()&&t.End());
    }++groups;
    {
        Scene t;CHECK(t.Publish());t.sent.transmit.reset(2);t.Next(2);
        t.observed.cells[2]={State::Empty};
        CHECK(t.Begin()&&t.Stage(Phase::NetworkStart)&&t.Drop(cb)&&t.Tail()&&t.End());
        t.sent.transmit.set(2);t.Next(3);t.observed.cells[2]={State::Active,cb,31};
        CHECK(!t.Delta()); // a deleted object cannot return as a dormant one
    }++groups;
    for(unsigned mode=0;mode<18;++mode)
    {
        Scene t;auto good=t.Publish();CHECK(good);t.Next(2);
        switch(mode)
        {
        case 0:t.sent.key.map=6;break;
        case 1:t.sent.key.update=3;break;
        case 2:t.sent.key.tick=303;break;
        case 3:t.sent.key.slot=1;break;
        case 4:t.in.key.slot=t.sent.key.slot=1;break; // actor edict index is slot+1
        case 5:t.sent.recipient=actor^(1u<<22);break;
        case 6:t.in.packet=Kind::LocalCopy;break;
        case 7:t.in.packet=Kind::Unknown;break;
        case 8:t.sent.source=C::Source::PreviousPack;break;
        case 9:t.sent.source=C::Source::AcknowledgedDelta;break;
        case 10:t.sent.transmit.set(2000);break;
        case 11:t.sent.snapshot.push_back(t.sent.snapshot.back());break;
        case 12:t.sent.snapshot[3].handle|=2048;break;
        case 13:t.sent.key.update=t.in.key.update=1;break;
        case 14:t.sent.key.map=t.in.key.map=7;break;
        case 15:t.sent.key.slot=t.in.key.slot=UINT32_MAX;break;
        case 16:t.sent.transmit.reset(0);break;
        default:t.sent.snapshot[2].wireSerial=223;
        }
        CHECK(!t.Begin()&&!good);++groups;
    }
    for(unsigned point=0;point<4;++point)
    {
        Scene t;CHECK(t.Begin());
        if(point>0)CHECK(t.Stage(Phase::NetworkStart)&&t.Add(cw,0)&&t.Add(ca,17)&&t.Add(cb,31));
        if(point>1)CHECK(t.Stage(Phase::PostStart));
        if(point>2)CHECK(t.Stage(Phase::PostEnd));
        CHECK(!t.End()&&!t.Stage(Phase::NetworkEnd));++groups;
    }
    for(unsigned mode=0;mode<15;++mode)
    {
        Scene t;CHECK(t.First()&&t.Tail());auto& c=t.observed.cells;
        switch(mode)
        {
        case 0:t.observed.key.update++;break;
        case 1:t.observed.key.tick++;break;
        case 2:t.observed.key.slot++;break;
        case 3:t.observed.player=ca+4096;break;
        case 4:c[2].presence=State::Dormant;break;
        case 5:c[2].classId=32;break;
        case 6:c[2].handle=cb+4096;break;
        case 7:c[2047].presence=State::Unknown;break;
        case 8:c.pop_back();break;
        case 9:c.push_back({State::Empty});break;
        case 10:t.observed.transmit.set(3);break;
        case 11:t.observed.transmit.reset(2);break;
        case 12:c[3]={State::Dormant,0x44003,32};break;
        case 13:c[3]={State::Active,0x44003,32};break;
        default:c[2]={State::Empty};
        }
        CHECK(!t.End());++groups;
    }
    for(unsigned mode=0;mode<12;++mode)
    {
        Scene t;CHECK(t.First());bool ok=false;
        switch(mode)
        {
        case 0:ok=t.Add(cb,31);break;
        case 1:ok=t.Add(4095,1);break;
        case 2:ok=t.Drop(cb+4096);break;
        case 3:ok=t.Stage(Phase::NetworkStart);break;
        case 4:ok=t.Stage(Phase::PostEnd);break;
        case 5:ok=t.Stage(Phase::NetworkEnd);break;
        case 6:t.in.key.update++;ok=t.Stage(Phase::PostStart);break;
        case 7:CHECK(t.Stage(Phase::PostStart));ok=t.Add(3,99);break;
        case 8:CHECK(t.Stage(Phase::PostStart));ok=t.Drop(cb);break;
        case 9:ok=t.Begin();break;
        case 10:t.in.key.map++;ok=t.Drop(cb);break;
        default:t.receiver.Invalidate();ok=t.Stage(Phase::PostStart);
        }
        CHECK(!ok&&!t.End());++groups;
    }
    for(unsigned mode=0;mode<5;++mode)
    {
        Scene t;CHECK(t.Publish());t.Next(2);
        switch(mode)
        {
        case 0:CHECK(t.Begin()&&!t.Drop(cb));break;
        case 1:CHECK(t.Begin()&&t.Stage(Phase::NetworkStart)&&!t.Add(cb,31));break;
        case 2:t.Next(2,Kind::Full);CHECK(t.Begin()&&!t.Stage(Phase::NetworkStart));break;
        case 3:t.observed.cells[2]={State::Empty};t.sent.transmit.reset(2);t.observed.transmit.reset(2);
               CHECK(!t.Delta());break;
        default:t.sent.transmit.reset(2);t.observed.transmit.reset(2);t.observed.cells[2]={State::Dormant,cb,31};
                CHECK(t.Delta());t.Next(3);t.observed.cells[2].classId=18;CHECK(!t.Delta());
        }
        ++groups;
    }
    {
        Scene t;auto old=t.Publish();CHECK(old);t.Next(2);
        bool started=true;std::thread bad([&]{started=t.Begin();});bad.join();CHECK(!started&&!old);
        t.Next(3);CHECK(!t.Begin());t.Next(4,Kind::Full);CHECK(t.First()&&t.Tail());
        std::thread lost([&]{t.receiver.Invalidate();});lost.join();CHECK(!t.End());
        t.Next(5,Kind::Full);auto current=t.Publish();CHECK(current);
        std::thread closed([&]{t.receiver.Invalidate();});closed.join();CHECK(!current);
    }++groups;
    {
        Scene t;t.in.packet=Kind::Delta;CHECK(!t.Begin()); // no certified history at attach
        t.Next(2,Kind::Full);t.sent.transmit.set(2047);
        t.sent.snapshot.push_back({0xffbff7ff,1023,28});t.observed.transmit.set(2047);
        t.observed.cells[2047]={State::Active,0x3ff7ff,28};
        CHECK(t.First()&&t.Add(0x3ff7ff,28)&&t.Tail());
        auto got=t.End();W h=0;CHECK(got&&got.ClientFor(0xffbff7ff,h)&&h==0x3ff7ff);
    }++groups;
    // A map transition clears the creation ledger. A full refresh can
    // remove unobserved old objects before NetworkStart, even on reattach.
    {
        Scene t;auto previous=t.Publish();CHECK(previous);
        t.Next(2,Kind::Full);
        t.in.key.map=t.observed.key.map=t.sent.key.map=6;
        CHECK(t.Begin()&&!previous&&t.Drop(0x15007)&&t.Stage(Phase::NetworkStart));
        CHECK(t.Add(cw,0)&&t.Add(ca,17)&&t.Add(cb,31)&&t.Tail());
        auto frame=t.End();CHECK(frame.Current(6,ca,cw)&&!frame.Current(5,ca,cw));
    }++groups;
    {
        Scene t;t.observed.cells[2047]={State::Empty,0x127ff,8};
        CHECK(!t.Publish()); // contradictory cache occupancy
    }++groups;
    {
        Scene t;CHECK(t.Publish());
        t.Next(2);t.sent.transmit.reset(2);t.observed.transmit.reset(2);
        t.observed.cells[2]={State::Dormant,cb,31};CHECK(t.Delta());
        t.Next(3);t.sent.transmit.set(2);t.observed.transmit.set(2);
        t.sent.snapshot[2].handle=alias;t.observed.cells[2]={State::Active,cb,31};
        CHECK(!t.Delta()); // cannot acquire a new origin by leaving the PVS
    }++groups;
    {
        Scene t;CHECK(t.Publish());
        t.Next(2);t.sent.snapshot[1].handle^=1u<<22;
        t.sent.recipient=t.sent.snapshot[1].handle;CHECK(!t.Begin());
    }++groups;
    {
        Scene t;t.in.key.generation=1;CHECK(!t.Begin()); // send/receive from different streams
    }++groups;
    {
        Scene t;t.observed.key.generation=2;CHECK(!t.Publish());
    }++groups;
    {
        Scene t;CHECK(t.Publish());
        t.Next(2);t.sent.key.generation=t.in.key.generation=t.observed.key.generation=2;
        CHECK(!t.Delta());
    }++groups;
    {
        Scene t;CHECK(t.Publish());
        t.Next(2,Kind::Full);t.sent.key.generation=t.in.key.generation=t.observed.key.generation=2;
        CHECK(t.Publish()); // old objects from a different generation are not inherited
    }++groups;
    std::printf("PortalClientDelivery: %u groups passed.\n",groups);
}
