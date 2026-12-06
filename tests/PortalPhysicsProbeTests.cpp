#include "../src/Portal/PortalPhysicsProbePolicy.h"
#include "../src/Portal/PortalPhysicsProbeABI.h"
#include "../src/Portal/PortalPhysicsProbeFingerprint.h"
#include "../src/Portal/PortalPhysicsProbeBindings.h"
#include <map>
#include <cstring>
#include <cassert>
#include <iostream>
static unsigned calls=0;
__declspec(noinline) int __fastcall NativeSolver(void* self, void*, void* a, void* b, void* da, void* db,
    std::uint32_t extraA, std::uint32_t extraB)
{
    assert(self==reinterpret_cast<void*>(0x1000) && a==reinterpret_cast<void*>(0x2000));
    assert(b==reinterpret_cast<void*>(0x3000) && da==reinterpret_cast<void*>(0x4000));
    assert(db==reinterpret_cast<void*>(0x5000) && extraA==0xabcdef01 && extraB==0xfedcba98);
    ++calls; return -37; // preserve an int, not just a boolean
}
int main()
{
    {
        namespace B=PortalPhysicsProbeBindings;
        constexpr B::Word player=0x1000,server=0x10000000,physics=0x20000000;
        std::map<B::Word,B::Word> memory={
            {player,server+0x6973b4},{player+0x1dd8,0x9000},{0x9000,physics+0x1607d0},
            {server+0x7fe19c,0x4000},{0x4000,physics+0x15fa30},{0x4068,0x5000},{0x500c,server+0x7fcfec},
            {server+0x7fcfec,server+0x6249b8},{server+0x6249b8,server+0x137130},
            {player+0x1ddc,0},{player+0x1de0,0},{player+0x224,0},
            {server+0x802c6c,0x6000},{0x6030,1},{server+0x84de6c,0x7000},{0x7030,0}};
        const auto read=[&](B::Word at,B::Word& value) { const auto it=memory.find(at); if(it==memory.end()) return false; value=it->second; return true; };
        auto s=B::Observe(player,server,read);
        assert(s.Admissible(server,physics) && s.State(physics)==B::ControllerState::Present);
        memory[player+0x1dd8]=0;
        s=B::Observe(player,server,read);
        assert(s.State(physics)==B::ControllerState::Absent && s.Has(B::Controller) && !s.Has(B::ControllerTable));
        assert(s.Admissible(server,physics)); // the round-1 start gate wrongly rejected this valid baseline
        assert(s.Has(B::TurboValue) && s.words[B::TurboValue]==1 && s.Has(B::ShadowValue) && s.words[B::ShadowValue]==0);
        memory.erase(player+0x1dd8); s=B::Observe(player,server,read);
        assert(!s.Admissible(server,physics) && s.State(physics)==B::ControllerState::ReadFailed);
        memory[player+0x1dd8]=0x9000; memory[0x9000]=123; s=B::Observe(player,server,read);
        assert(!s.Admissible(server,physics) && s.State(physics)==B::ControllerState::IdentityMismatch);
        memory.erase(0x9000); s=B::Observe(player,server,read);
        assert(!s.Admissible(server,physics) && s.State(physics)==B::ControllerState::ReadFailed);
        memory[player+0x1dd8]=0; memory[0x4000]=123; s=B::Observe(player,server,read);
        assert(!s.Admissible(server,physics)); // nullable controller never relaxes environment identity
        memory[0x4000]=physics+0x15fa30; memory.erase(0x7030); s=B::Observe(player,server,read);
        assert(s.Admissible(server,physics) && !s.Has(B::ShadowValue)); // unknown cvar must not become observed zero
        s=B::Observe(0,server,read); assert(!s.Admissible(server,physics));
    }
    using namespace PortalPhysicsProbePolicy;
    Capture c;
    assert(!c.Accept(1, 0)); // off must never record
    auto first = c.Start();
    assert(first != 0 && c.Accept(first, 0));
    for (unsigned i = 1; i < kPerKind; ++i) assert(c.Accept(first, 0));
    assert(!c.Accept(first, 0) && c.dropped[0] == 1);
    assert(c.Accept(first, 1)); // a noisy query kind cannot starve all stages
    c.Stop();
    assert(!c.Accept(first, 1));
    auto second = c.Start();
    assert(second != first && c.total == 0);
    assert(!c.Accept(first, 1)); // callback crossing capture boundaries
    assert(!c.Accept(second, kKinds));
    for (unsigned kind = 0; kind < kKinds; ++kind)
        for (unsigned i = 0; i < kPerKind; ++i) assert(c.Accept(second, kind));
    assert(c.total == kKinds * kPerKind);
    assert(!c.Accept(second, 0));
    static_assert(sizeof(void*)==4,"ABI fixture must be x86");
    for(unsigned i=0;i<10000;++i)
        assert(PortalPhysicsProbeABI::ForwardSolver(reinterpret_cast<PortalPhysicsProbeABI::Solver>(NativeSolver),
            reinterpret_cast<void*>(0x1000),reinterpret_cast<void*>(0x2000),reinterpret_cast<void*>(0x3000),
            reinterpret_cast<void*>(0x4000),reinterpret_cast<void*>(0x5000),0xabcdef01,0xfedcba98)==-37);
    assert(calls==10000);
    Capture identities;
    const auto oldEpoch=identities.Start(0x1000,0x2000);
    assert(identities.Relevant(oldEpoch,4,0x2000));
    identities.Stop();
    const auto newEpoch=identities.Start(0x3000,0x4000);
    // A callback that entered under the old capture may finish after start.
    assert(!identities.BindController(oldEpoch,0x1000,0x2000));
    assert(!identities.Relevant(oldEpoch,4,0x2000));
    assert(!identities.Relevant(newEpoch,4,0x2000));
    assert(identities.Relevant(newEpoch,4,0x4000));
    assert(!identities.BindController(newEpoch,0x1000,0x2000));
    assert(identities.BindController(newEpoch,0x3000,0x5000));
    assert(!identities.Relevant(newEpoch,4,0x4000));
    assert(identities.Relevant(newEpoch,4,0x5000));
    assert(identities.Relevant(newEpoch,3,0,0x3000,0));
    assert(!identities.Relevant(newEpoch,3,0,0x1000,0));
    assert(identities.BindController(newEpoch,0x3000,0));
    assert(identities.Relevant(newEpoch,0,0x3000));
    assert(!identities.Relevant(newEpoch,4,0));
    assert(identities.Relevant(newEpoch,9,0x3000)); // baseline survives a genuinely absent controller
    assert(!identities.Relevant(newEpoch,9,0x1000)); // never sample another player
    for(const auto& target:PortalPhysicsProbeFingerprint::targets)
    {
        unsigned char bytes[16]; std::memcpy(bytes,target.bytes,16);
        assert(MatchesEntry(bytes,target.bytes,target.mask));
        for(unsigned i=0;i<16;++i)
        {
            bytes[i]^=0xff;
            assert(MatchesEntry(bytes,target.bytes,target.mask)==(target.mask[i]==0));
            bytes[i]^=0xff;
        }
    }
    std::cout << "capture bounds, isolation, quota and stale callback tests passed\n";
}
