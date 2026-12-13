#pragma once
#include "PortalParticipant.h"
#include "PortalPhysicalTraceValue.h"
#include "PortalStudioContents.h"
#include <functional>
#include <cstdio>

namespace PortalStaticNative { struct Extractor; }
namespace PortalStudioCache { class Adapter; }
namespace PortalStudioGeometry
{
    namespace P=PortalParticipant;
    namespace V=PortalPhysicalTraceValue;
    struct Key
    {
        P::Key entity;
        std::uint16_t studio=0xffff;
    };
    // Only the Legacy first solid is used by the host. Keep the original
    // count/packed word and the raw per-convex order for offline replay.
    struct Input
    {
        Key key;
        std::uint16_t countAndFlags=0;
        PortalStudioContents::Snapshot header;
        std::vector<std::uint32_t> gameData;
        std::vector<std::vector<V::G::Vertex>> vertices;
        std::uint64_t resource=0;
    };
    struct Hit
    {
        V::Result raw;
        PortalStudioContents::Metadata header;
        std::uint64_t resource=0;
    };
    enum class Status { Idle, Pending, Ready, Unavailable, Stale, Busy, WrongThread, NativeFailure };
    struct Report
    {
        Status status=Status::Idle;
        const char* reason="idle";
        Key key;
        unsigned pieces=0;
        std::uint64_t resource=0;
    };
    using CurrentModel=std::function<bool(const Key&)>;
    using Persist=std::function<bool(const P::Binding&,const Input&)>;
    // Flush and commit the complete input before returning success.
    bool SaveInput(FILE*,const P::Binding&,const Input&);
    struct Store;
}
