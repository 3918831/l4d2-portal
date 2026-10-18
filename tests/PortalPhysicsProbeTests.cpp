#include "../src/Portal/PortalPhysicsProbePolicy.h"
#include "../src/Portal/PortalPhysicsProbeABI.h"
#include "../src/Portal/PortalPhysicsProbeFingerprint.h"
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
