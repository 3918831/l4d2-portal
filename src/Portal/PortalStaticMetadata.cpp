#include "PortalStaticMetadata.h"
#include <cmath>
namespace PortalStaticMetadata
{
    namespace
    {
        constexpr Q::Word kContentsHitbox = 0x40000000;
        template<class T> bool Read(const PortalBsp::IMemoryReader& memory, std::uintptr_t at, T& value)
        { return memory.IsReadableRange(at, sizeof(value)) && memory.Read(at, &value, sizeof(value)); }
        bool Valid(Domain d) { return d == Domain::Client || d == Domain::Server; }
        Result Fail(Status status, const char* reason)
        { Result r; r.status = status; r.reason = reason; return r; }
    }
    Properties ReadStudio(const PortalBsp::IMemoryReader& memory, std::uintptr_t header)
    {
        Properties result;
        auto fail = [&](const char* reason) { Properties p; p.reason = reason; return p; };
        // Frozen engine ClipRayToCollideable (RVA 179ff0), not sizeof(studiohdr_t).
        if (!header || header > UINT32_MAX - 0x18d) return fail("invalid-studio-address");
        if (!Read(memory, header + 0x14c, result.contents)
            || !Read(memory, header + 0x18c, result.surfaceProps)) return fail("studio-read");
        Q::Word contentsAfter = 0; std::uint16_t surfaceAfter = 0;
        if (!Read(memory, header + 0x14c, contentsAfter)
            || !Read(memory, header + 0x18c, surfaceAfter)) return fail("studio-reread");
        if (result.contents != contentsAfter || result.surfaceProps != surfaceAfter) return fail("studio-changed");
        // csurface_t carries a signed short. Zero is a valid default surface;
        // negative cache values are unavailable, not a substitute default.
        if (result.surfaceProps > INT16_MAX) return fail("invalid-surface-index");
        result.complete = true; result.reason = "complete"; return result;
    }
    Eligibility CheckMask(const Properties& properties, Q::Word mask)
    {
        if (mask & kContentsHitbox) return Eligibility::Unsupported;
        if (!properties.complete || properties.surfaceProps > INT16_MAX) return Eligibility::Unavailable;
        return (properties.contents & mask) ? Eligibility::Included : Eligibility::Excluded;
    }
    Result Attribute(const Properties& properties, Q::Word mask, PropIdentity prop,
        Domain currentDomain, std::uint64_t currentMap, WorldBinding world, const Q::Trace& geometry)
    {
        switch (CheckMask(properties, mask))
        {
        case Eligibility::Unavailable: return Fail(Status::Unavailable, "missing-properties");
        case Eligibility::Unsupported: return Fail(Status::Unsupported, "hitbox-mask");
        case Eligibility::Excluded: return Fail(Status::Excluded, "contents-filter");
        case Eligibility::Included: break;
        }
        if (!Valid(currentDomain) || currentDomain != world.domain) return Fail(Status::Unavailable, "wrong-domain");
        if (!currentMap || prop.map != currentMap || world.map != currentMap) return Fail(Status::Unavailable, "stale-map");
        // Retail StaticPropMgr::GetStaticPropIndex masks the handle by 0xfff.
        // Do not silently alias a larger enumerated array index to another prop.
        if (prop.index > 0xfff) return Fail(Status::Unavailable, "prop-index");
        if (!std::isfinite(geometry.fraction) || geometry.fraction < 0 || geometry.fraction > 1)
            return Fail(Status::Unavailable, "invalid-fraction");
        const bool hit = geometry.fraction < 1 || geometry.startsolid || geometry.allsolid;
        if (hit && !world.entity) return Fail(Status::Unavailable, "missing-world");
        Result result;
        result.trace = geometry;
        result.trace.surface = 0;
        result.trace.surfaceFlags = 0;
        result.trace.contents = hit ? properties.contents : 0;
        result.trace.surfaceProps = hit ? properties.surfaceProps : 0;
        result.trace.entity = hit ? world.entity : 0;
        result.trace.hitbox = hit ? prop.index + 1 : 0;
        result.surfaceName = hit ? "**studio**" : nullptr;
        result.status = hit ? Status::Attributed : Status::Miss;
        result.reason = hit ? "attributed-values" : "miss";
        return result;
    }
}
