#pragma once
#include "PortalMemoryReader.h"
#include "PortalQueryComparisonPolicy.h"

// Value metadata for ordinary studio static-prop collision, not HITBOX traces.
// Source/retail evidence: task4-static-metadata.zh-CN.md. No native calls here.
namespace PortalStaticMetadata
{
    namespace Q = PortalQueryComparisonPolicy;
    struct Properties
    {
        bool complete = false;
        Q::Word contents = 0;
        std::uint16_t surfaceProps = 0;
        const char* reason = "not-read";
    };
    // Caller supplies a valid borrowed studio header from the verified modelinfo
    // on the owner thread, with the frozen module and current map checks intact.
    // This reads loaded PE32 memory; it is not an MDL file parser or lifetime guard.
    Properties ReadStudio(const PortalBsp::IMemoryReader&, std::uintptr_t header);
    enum class Eligibility { Unavailable, Excluded, Included, Unsupported };
    Eligibility CheckMask(const Properties&, Q::Word mask);

    enum class Domain { Client, Server };
    struct PropIdentity { std::uint64_t map = 0; unsigned index = UINT32_MAX; };
    // Reacquire the world entity for the current domain/map at the consumer.
    // Never construct this from a saved capture address or a static-prop handle.
    struct WorldBinding { Domain domain = Domain::Client; std::uint64_t map = 0; Q::Word entity = 0; };
    enum class Status { Unavailable, Unsupported, Excluded, Miss, Attributed };
    struct Result
    {
        Status status = Status::Unavailable;
        const char* reason = "unavailable";
        Q::Trace trace{};
        // A value label, not a game address. trace.surface stays zero until the
        // native consumer materializes a valid process-local surface name.
        const char* surfaceName = nullptr;
    };
    // Consumes only geometry from a native trace of this prop's model. Preserves
    // fraction, overlap state, full-hull plane and endpoints. Does not combine
    // multiple props, certify full query coverage or publish a movement result.
    Result Attribute(const Properties&, Q::Word mask, PropIdentity,
        Domain currentDomain, std::uint64_t currentMap, WorldBinding, const Q::Trace& geometry);
}
