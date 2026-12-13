#pragma once
#include "PortalDynamicQuery.h"
#include <functional>

// Replays the active L4D Ground/Position VALUE contracts. This neither calls
// their native ABI nor writes trace counters, ground handles or player state.
namespace PortalQueryConsumers
{
    namespace Q=PortalQueryComparisonPolicy;
    namespace S=PortalStaticQuery;
    struct Sweep { Q::Vec start{},end{},mins{},maxs{}; };
    bool MakeRay(const Sweep&,Q::Ray&);
    struct Context
    {
        std::function<S::Result(const Q::Ray&,Q::Word)> query;
        std::function<bool()> current;
    };
    enum class Status { Unavailable,CompleteValue };
    struct Result
    {
        Status status=Status::Unavailable;
        const char* reason="unavailable";
        S::Result query;
        unsigned calls=0; // consumer query invocations, not individual models
        Q::Word handle=UINT32_MAX; // Position only; zero is a valid handle
    };
    struct GroundInput
    {
        Sweep sweep;
        Q::Word mask=0,restore=0;
        float minNormalZ=.7f;
        Q::Trace initial;
    };
    Result Ground(const GroundInput&,const Context&);
    // Position requires a stationary sweep, two separate mask observations and
    // a current-domain entity-to-handle resolver (never reuse a captured pointer).
    Result Position(const Sweep&,const Context&,
        const std::function<bool(Q::Word&)>& mask,
        const std::function<bool(Q::Word entity,Q::Word& handle)>& handle);

    // Each query supplies the combined value for this exact ray and mask
    // within the same protected command. Borrow the filter only inside the
    // corresponding inner trace. Never reuse it for the second mask/read.
    // current also covers the entry, prediction publication and entity lives.
    struct DynamicSample
    {
        S::Request request; // actual inner input, including the unmodified ray
        PortalDynamicQuery::Result query;
    };
    struct DynamicContext
    {
        S::P::WorldBinding world;
        std::uint64_t pair=0;
        Q::Word worldHandle=UINT32_MAX;
        std::function<DynamicSample(const Q::Ray&,Q::Word)> query;
        std::function<bool()> current;
        // Fresh resolution in this domain. Compare the whole handle even
        // when the selected entity address and slot appear unchanged.
        std::function<bool(Q::Word entity,Q::Word& handle)> resolve;
    };
    struct DynamicResult
    {
        Status status=Status::Unavailable;
        const char* reason="unavailable";
        PortalDynamicQuery::Result query; // raw winning query including attribution
        Q::Trace trace; // consumer value after the Ground restore, if requested
        unsigned calls=0;
        Q::Word handle=UINT32_MAX; // Position only
    };
    DynamicResult DynamicGround(const GroundInput&,const DynamicContext&);
    DynamicResult DynamicPosition(const Sweep&,const DynamicContext&,const std::function<bool(Q::Word&)>& mask);
}
