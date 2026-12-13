#pragma once
#include "PortalCandidateOrder.h"
#include "PortalMemoryReader.h"
#include <atomic>

// Independent, unscaled collection for an already observed direct trace.
// Never use this call to fill gaps in the original traversal or filter log.
namespace PortalMovementRay
{
    namespace O=PortalCandidateOrder;
    using Word=O::Q::Word;
    struct Services
    {
        Word engine=0,cache=0,table=0,begin=0,end=0;
    };
    // Callers must verify both module fingerprints before supplying bases.
    // Explicit service addresses are for isolated ABI fixtures.
    Services Retail(Word engine,Word datacache);
    struct Access
    {
        Services services;
        // Hold the same protected invocation, entity inventories and both
        // writer exclusions through the eventual comparison. Revocation is
        // monotonic, including during pre/post query and deferred refresh.
        const std::atomic_bool* revoked=nullptr;
        std::function<bool(const O::Call&,std::uint64_t parent)> current;
        // Lookup by equality in a protected inventory after traversal. Do
        // not dereference the raw visitor token to discover its identity.
        std::function<bool(Word,O::Key&)> identify;
        std::function<void()> nativeFailure;
    };
    bool Collect(const PortalBsp::IMemoryReader&,const O::Observed&,const Access&,O::FullPath&);
}
