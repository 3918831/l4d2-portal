#pragma once
#include "PortalLocalDelivery.h"

namespace PortalServerSnapshot
{
    namespace L=PortalLocalDelivery;
    struct Borrow
    {
        L::Endpoint endpoint;
        L::Word player=UINT32_MAX;
        std::uintptr_t engine=0,server=0,recipient=0,frame=0,snapshot=0;
    };
    // Caller verifies frozen modules, ordinary local recipient and a stable
    // host interval from TakeTickSnapshot through this successful send.
    // The frame and snapshot are independently observed at the actual send.
    // Invalidate the same ledger on any earlier failure or uncovered writer.
    // This reader cannot establish those ownership conditions by polling.
    // Optional enclosing owner check, evaluated with the same cancellable
    // reader on both sides of the pack copy and before ledger publication.
    using Check=std::function<bool(const PortalBsp::IMemoryReader&)>;
    bool Commit(L::Ledger&,const PortalBsp::IMemoryReader&,Borrow,L::Outcome,
        const L::Image&,const L::D::Receiver::Current& protectedNow,const Check& check={});
}
