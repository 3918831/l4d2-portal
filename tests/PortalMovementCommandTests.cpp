#include "../src/Portal/PortalMovementCommand.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <limits>
#include <thread>

namespace C=PortalMovementCommand;
namespace P=C::P;
using B=C::O::Bounds;
using Gen=C::Generation;

static void Bounds()
{
    const float bad=std::numeric_limits<float>::quiet_NaN();
    C::Motion m{{10,5,2},{3,4,0},{{-16,-16,0},{16,16,71}},75,.125f,18};
    B b{},expected{{-17,-22,-27},{37,32,102}};
    assert(C::ComputeBounds(m,b)&&!std::memcmp(&b,&expected,sizeof(b)));
    m.frameTime=0;
    assert(C::ComputeBounds(m,b)&&b.mins[0]==-7&&b.maxs[2]==92);
    m.frameTime=.125f;
    for(int i=0;i<11;++i)
    {
        auto v=m;
        switch(i)
        {
        case 0:v.velocity[1]=bad;break;
        case 1:v.origin[2]=bad;break;
        case 2:v.maxSpeed=bad;break;
        case 3:v.frameTime=bad;break;
        case 4:v.stepSize=bad;break;
        case 5:v.standing.mins[0]=bad;break;
        case 6:v.standing.maxs[1]=-20;break;
        case 7:v.velocity[2]=1.e35f;break;
        case 8:v.frameTime=-1;break;
        case 9:v.maxSpeed=-1;break;
        case 10:v.stepSize=-1;break;
        }
        auto result=expected;
        assert(!C::ComputeBounds(v,result)&&!std::memcmp(&result,&expected,sizeof(result)));
    }
    std::puts("command bounds: moving and paused, 11 unavailable or invalid inputs rejected");
}
struct Case
{
    P::Gate gate;
    C::Owner owner{gate};
    P::Key key{3,0x7001,P::Domain::Client};
    P::Execution run{19,42,7};
    P::Binding binding{{3,4},1};
    C::Box box{100,200,300,key.entityHandle,400,500,
        {{10,5,2},{3,4,0},{{-16,-16,0},{16,16,71}},75,.125f,18},{{-17,-22,-27},{37,32,102}}};
    C::Process process{100,200,300,500};
    C::Command Make(P::Ticket ticket){return {ticket,key,run,binding,100,200,300,0x10000000,400};}
    Case(){assert(gate.Bind(binding));}
    void Prepare(Gen id,bool reset=false)
    {
        assert(owner.Ready(id,reset?C::Storage::Reset:C::Storage::Allocated,500));
        assert(owner.BeginBox(id,box));
        assert(owner.EndBox(id,500,0));
        assert(owner.SetupReturned(id,100,200));
    }
};
static void Lifetime()
{
    Case f;auto& o=f.owner;
    P::CommandScope first(f.gate,f.key,f.run);const auto c=f.Make(first.Get());
    const Gen old=o.Begin(c,0);assert(old);
    f.Prepare(old);
    assert(o.Enter(old,f.process)&&o.Leave(old));
    assert(!o.Enter(old,f.process));
    {
        P::CommandScope replay(f.gate,f.key,f.run);
        assert(!o.Begin(c,500));
        const auto again=o.Begin(f.Make(replay.Get()),500);
        assert(again&&again!=old);
        f.Prepare(again,true);
        o.Cancel(old);
        assert(!o.Enter(old,f.process)&&o.Enter(again,f.process));
        bool retired=false;
        std::thread other([&]{retired=o.Leave(again);});other.join();
        assert(!retired&&o.Leave(again));
    }
    Gen id=o.Begin(c,500);assert(id);
    f.Prepare(id,true);
    { P::CommandScope nested(f.gate,f.key,f.run);assert(!o.Enter(id,f.process)); }
    assert(!o.Enter(id,f.process));
    id=o.Begin(c,500);assert(id);
    f.Prepare(id,true);
    assert(!o.Begin(c,500)&&!o.Enter(id,f.process));
    id=o.Begin(c,500);assert(id);
    f.Prepare(id,true);auto stop=f.gate.CaptureRevocation();
    std::thread changed([&]{assert(stop.Revoke());});changed.join();
    assert(!o.Enter(id,f.process));
    std::puts("command lifetime: replay, late callbacks, reentry, owner and independent revocation passed");
}
static void Faults()
{
    for(int i=0;i<38;++i)
    {
        Case f;auto& o=f.owner;
        P::CommandScope scope(f.gate,f.key,f.run);auto c=f.Make(scope.Get());
        switch(i)
        {
        case 0:c.key.map++;break;
        case 1:c.key.entityHandle+=4096;break;
        case 2:c.key.domain=P::Domain::Server;break;
        case 3:c.run.invocation++;break;
        case 4:c.run.commandNumber++;break;
        case 5:c.run.predictionPass++;break;
        case 6:c.binding.entrySide=0;break;
        case 7:c.binding.version.pair++;break;
        case 8:c.movement=0;break;
        case 9:c.move=0;break;
        case 10:c.player=0;break;
        case 11:c.trace=0;break;
        case 12:c.engineBase=0;break;
        }
        const auto id=o.Begin(c,i==13||i==14?500:0);
        if(i<13){assert(!id);continue;}
        assert(id);
        auto bad=f.box;
        if(i==13)assert(!o.Ready(id,C::Storage::Allocated,500));
        else if(i==14)assert(!o.Ready(id,C::Storage::Reset,504));
        else if(i==15)assert(!o.Ready(id,C::Storage::Reset,500));
        else if(i==16)assert(!o.Ready(id,C::Storage::Allocated,0));
        else if(i==17)assert(!o.BeginBox(id,bad));
        else
        {
            assert(o.Ready(id,C::Storage::Allocated,500));
            if(i==18)bad.move++;
            if(i==19)bad.movement++;
            if(i==20)bad.handle=UINT32_MAX;
            if(i==21)bad.player++;
            if(i==22)bad.trace++;
            if(i==23)bad.list++;
            if(i==24)bad.requested.mins[1]=std::nextafter(bad.requested.mins[1],0.f);
            if(i==25)bad.motion.maxSpeed=210;
            if(i==26)bad.handle+=4096;
            if(i<=26)assert(!o.BeginBox(id,bad));
            else
            {
                assert(o.BeginBox(id,bad));
                if(i==27)assert(!o.EndBox(id,500,1));
                else if(i==28)assert(!o.EndBox(id,504,0));
                else if(i==29)assert(!o.Insert(id,{}));
                else if(i==30)assert(!o.SetupReturned(id,100,200));
                else
                {
                    assert(o.EndBox(id,500,0));
                    if(i==31)assert(!o.SetupReturned(id,101,200));
                    else if(i==32)assert(!o.SetupReturned(id,100,201));
                    else if(i==33)assert(!o.Enter(id,f.process));
                    else
                    {
                        assert(o.SetupReturned(id,100,200));
                        auto p=f.process;
                        if(i==34)p.movement++;
                        if(i==35)p.move++;
                        if(i==36)p.player++;
                        if(i==37)p.list++;
                        assert(!o.Enter(id,p));
                    }
                }
            }
        }
        assert(!o.Enter(id,f.process)&&!o.Ready(id,C::Storage::Allocated,500));
    }
    std::puts("command state: 38 mismatches stopped");
}
int main()
{
    Bounds();Lifetime();Faults();return 0;
}
