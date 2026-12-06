#include "../src/Portal/PortalMovementProbePolicy.h"
#include <cassert>
#include <iostream>
namespace P = PortalMovementProbePolicy;
int main()
{
    P::Recorder<8> r;
    assert(!r.Begin(P::Kind::Command,P::Domain::Server,11,11,100,7,{}).id);
    r.Start(11,22,33,44);
    auto server = r.Begin(P::Kind::Command,P::Domain::Server,11,11,100,7,{});
    assert(server.id && server.root == server.id && server.player == 11);
    auto process = r.Begin(P::Kind::ProcessMovement,P::Domain::Server,33,11,0,0,server,55);
    auto bbox = r.Begin(P::Kind::PlayerBBox,P::Domain::Server,33,0,0,0,process);
    auto engine = r.Begin(P::Kind::EngineRay,P::Domain::None,66,0,0,0,bbox);
    auto native = r.Begin(P::Kind::NativeRay,P::Domain::None,77,0,0,0,engine);
    assert(native.root == server.id && native.command == 100 && native.move == 55);
    assert(r.events[native.id-1].parent == engine.id && r.events[engine.id-1].parent == bbox.id);
    assert(!r.Begin(P::Kind::PlayerBBox,P::Domain::Client,44,0,0,0,process).id);
    assert(!r.Begin(P::Kind::ProcessMovement,P::Domain::Server,33,99,0,0,server,55).id);
    assert(!r.Begin(P::Kind::Command,P::Domain::Server,99,99,100,7,server).id);
    assert(!r.Begin(P::Kind::EngineRay,P::Domain::None,66,0,0,0,{}).id);
    auto payload = r.events[native.id-1]; payload.data[0]=123; payload.valid=1; payload.end=99;
    assert(r.Finish(native,payload));
    assert(r.events[native.id-1].complete && r.events[native.id-1].data[0] == 123);
    assert(!r.Begin(P::Kind::NativeRay,P::Domain::None,77,0,0,0,native).id);
    assert(!r.Finish(native,payload));
    auto client1=r.Begin(P::Kind::Command,P::Domain::Client,22,22,100,7,server);
    assert(client1.root==client1.id && r.events[client1.id-1].parent==0);
    assert(r.Finish(client1,r.events[client1.id-1]));
    auto client2=r.Begin(P::Kind::Command,P::Domain::Client,22,22,100,7,{});
    assert(client2.id!=client1.id && client2.command==client1.command);
    assert(r.Finish(server,r.events[server.id-1]));
    assert(!r.Begin(P::Kind::WalkMove,P::Domain::Server,33,0,0,0,server).id);
    assert(!r.Begin(P::Kind::EngineRay,P::Domain::None,66,0,0,0,bbox).id);
    assert(r.Incomplete()==4);
    P::Context current=process;
    {
        P::ContextGuard blocked(current);
        assert(!current.id && blocked.Parent().id==process.id);
        blocked.Bind(client2);
        { P::ContextGuard nested(current); assert(!current.id); }
        assert(current.id==client2.id);
    }
    assert(current.id==process.id && current.domain==P::Domain::Server);
    r.Stop();
    assert(!r.Finish(process,r.events[process.id-1]));
    r.Start(11,22,33,44);
    assert(!r.Begin(P::Kind::EngineRay,P::Domain::None,66,0,0,0,bbox).id);
    assert(!r.Finish(native,payload));
    auto next=r.Begin(P::Kind::Command,P::Domain::Server,11,11,101,8,{});
    assert(next.epoch!=server.epoch && next.id==1);
    for(unsigned i=0;i<7;++i) assert(r.Begin(P::Kind::EngineRay,P::Domain::None,66,0,0,0,next).id);
    assert(!r.Begin(P::Kind::EngineRay,P::Domain::None,66,0,0,0,next).id);
    assert(r.count==8 && r.dropped==1);
    r.Start(11,22,33,44);
    auto root2=r.Begin(P::Kind::Command,P::Domain::Client,22,22,102,9,{});
    auto move2=r.Begin(P::Kind::ProcessMovement,P::Domain::Client,44,22,0,0,root2,55);
    auto bbox2=r.Begin(P::Kind::PlayerBBox,P::Domain::None,44,0,0,0,move2);
    // Wire kind 13: preserve list -> TraceRay fallback and reject unowned queries.
    auto list=r.Begin(static_cast<P::Kind>(13),P::Domain::None,66,0,0,0,bbox2);
    assert(list.id && list.root==root2.id && list.move==55);
    auto fallback=r.Begin(P::Kind::EngineRay,P::Domain::None,66,0,0,0,list);
    assert(fallback.id && r.events[fallback.id-1].parent==list.id);
    assert(r.events[list.id-1].parent==bbox2.id && fallback.command==102);
    assert(!r.Begin(static_cast<P::Kind>(13),P::Domain::None,66,0,0,0,{}).id);
    assert(r.Finish(fallback,r.events[fallback.id-1]));
    assert(r.Finish(list,r.events[list.id-1]));
    assert(!r.Begin(P::Kind::NativeRay,P::Domain::None,77,0,0,0,list).id);
    // Consumer boundaries are opt-in and must retain the bound local movement identity.
    P::Recorder<16> consumer;
    consumer.Start(11,22,33,44);
    auto croot=consumer.Begin(P::Kind::Command,P::Domain::Server,11,11,100,7,{});
    auto cmove=consumer.Begin(P::Kind::ProcessMovement,P::Domain::Server,33,11,0,0,croot,55);
    assert(!consumer.Begin(P::Kind::Position,P::Domain::Server,33,0,0,0,cmove).id);
    consumer.Start(11,22,33,44,true);
    croot=consumer.Begin(P::Kind::Command,P::Domain::Server,11,11,100,7,{});
    cmove=consumer.Begin(P::Kind::ProcessMovement,P::Domain::Server,33,11,0,0,croot,55);
    for(auto kind:{P::Kind::Position,P::Kind::Ground,P::Kind::SolidMask})
    {
        assert(!consumer.Begin(kind,P::Domain::Server,44,0,0,0,cmove).id);
        assert(!consumer.Begin(kind,P::Domain::Client,44,0,0,0,cmove).id);
        assert(!consumer.Begin(kind,P::Domain::Server,33,0,0,0,{}).id);
    }
    auto position=consumer.Begin(P::Kind::Position,P::Domain::Server,33,0,0,0,cmove);
    auto mask=consumer.Begin(P::Kind::SolidMask,P::Domain::Server,33,0,0,0,position);
    assert(mask.id && consumer.events[mask.id-1].parent==position.id);
    assert(consumer.Finish(mask,consumer.events[mask.id-1]));
    assert(consumer.Finish(position,consumer.events[position.id-1]));
    auto ground=consumer.Begin(P::Kind::Ground,P::Domain::Server,33,0,0,0,cmove);
    auto quadrant=consumer.Begin(P::Kind::ListRay,P::Domain::None,66,0,0,0,ground);
    assert(quadrant.id && consumer.events[quadrant.id-1].parent==ground.id && quadrant.move==55);
    consumer.Stop();
    assert(!consumer.Finish(ground,consumer.events[ground.id-1]));
    std::cout << "PortalMovementProbe policy tests passed\n";
}
