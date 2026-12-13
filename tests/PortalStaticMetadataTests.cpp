#include "../src/Portal/PortalStaticMetadata.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>
namespace M = PortalStaticMetadata;
namespace Q = PortalQueryComparisonPolicy;
struct Memory : PortalBsp::IMemoryReader
{
    std::vector<unsigned char> bytes = std::vector<unsigned char>(0x190);
    bool failRead = false, denyRange = false;
    std::uintptr_t changeAt = 0;
    mutable unsigned reads = 0, changedReads = 0;
    bool IsReadableRange(std::uintptr_t at, std::size_t size) const override
    { return !denyRange && at >= 0x1000 && at - 0x1000 <= bytes.size() && size <= bytes.size() - (at - 0x1000); }
    bool Read(std::uintptr_t at, void* out, std::size_t size) const override
    {
        ++reads;
        if (failRead || !IsReadableRange(at, size)) return false;
        std::memcpy(out, bytes.data() + at - 0x1000, size);
        if (at == changeAt && ++changedReads == 2) static_cast<unsigned char*>(out)[0] ^= 1;
        return true;
    }
    template<class T> void Put(unsigned offset, T value) { std::memcpy(bytes.data() + offset, &value, sizeof(value)); }
    Memory() { Put<std::uint32_t>(0x14c, 0x2004001); Put<std::uint16_t>(0x18c, 19); }
};
int main()
{
    { Memory m; const auto p = M::ReadStudio(m, 0x1000);
      assert(p.complete && p.contents == 0x2004001 && p.surfaceProps == 19); }
    { Memory m; m.Put<std::uint32_t>(0x14c, 0); m.Put<std::uint16_t>(0x18c, 0);
      const auto p = M::ReadStudio(m, 0x1000); assert(p.complete && p.contents == 0 && p.surfaceProps == 0);
      assert(M::CheckMask(p, UINT32_MAX & ~0x40000000u) == M::Eligibility::Excluded); }
    { Memory m; m.bytes.resize(0x18c); assert(!M::ReadStudio(m, 0x1000).complete);
      m = Memory{}; m.failRead = true; assert(!M::ReadStudio(m, 0x1000).complete);
      m = Memory{}; m.denyRange = true; assert(!M::ReadStudio(m, 0x1000).complete && m.reads == 0); }
    { Memory m; m.Put<std::uint16_t>(0x18c, 0xffff); assert(!M::ReadStudio(m, 0x1000).complete);
      assert(!M::ReadStudio(m, 0).complete && !M::ReadStudio(m, UINT32_MAX - 8).complete); }
    { for (const auto at : {0x114cu, 0x118cu}) { Memory m; m.changeAt = at; assert(!M::ReadStudio(m, 0x1000).complete); } }
    const M::Properties solid{true, 1, 19, "fixture"};
    { assert(M::CheckMask({}, 1) == M::Eligibility::Unavailable);
      assert(M::CheckMask(solid, 1) == M::Eligibility::Included);
      assert(M::CheckMask(solid, 2) == M::Eligibility::Excluded);
      assert(M::CheckMask(solid, 0) == M::Eligibility::Excluded);
      assert(M::CheckMask(solid, 0x40000001) == M::Eligibility::Unsupported); }
    Q::Trace ground; ground.fraction = 0.25f; ground.normal[2] = 1; ground.distance = 7;
    ground.start[0] = 3; ground.end[2] = 7; ground.left = 0.125f; ground.planeMeta = 2;
    ground.surface = 0xdeadbeef; ground.contents = 0xfeed; ground.entity = 0xcafebeef;
    const M::PropIdentity prop{5, 15}; const M::WorldBinding world{M::Domain::Client, 5, 0x2000};
    auto apply = [&](const Q::Trace& g) { return M::Attribute(solid, 1, prop, M::Domain::Client, 5, world, g); };
    { const auto r = apply(ground); assert(r.status == M::Status::Attributed);
      assert(r.trace.entity == 0x2000 && r.trace.hitbox == 16 && r.trace.contents == 1);
      assert(r.trace.surface == 0 && r.trace.surfaceProps == 19 && r.trace.surfaceFlags == 0);
      assert(r.surfaceName && !std::strcmp(r.surfaceName, "**studio**"));
      assert(r.trace.fraction == 0.25f && r.trace.normal[2] == 1 && r.trace.distance == 7);
      assert(r.trace.start[0] == 3 && r.trace.end[2] == 7 && r.trace.left == 0.125f && r.trace.planeMeta == 2); }
    { for (unsigned which = 0; which < 2; ++which) { auto overlap = ground; overlap.fraction = 1;
      overlap.startsolid = which == 0; overlap.allsolid = which == 1; const auto r = apply(overlap);
      assert(r.status == M::Status::Attributed && r.trace.startsolid == overlap.startsolid && r.trace.allsolid == overlap.allsolid); } }
    { auto server = world; server.domain = M::Domain::Server; server.entity = 0x3000;
      assert(M::Attribute(solid, 1, prop, M::Domain::Server, 5, server, ground).trace.entity == 0x3000);
      assert(M::Attribute(solid, 1, prop, M::Domain::Client, 5, server, ground).status == M::Status::Unavailable); }
    { auto stale = world; stale.map = 4;
      assert(M::Attribute(solid, 1, prop, M::Domain::Client, 5, stale, ground).status == M::Status::Unavailable);
      assert(M::Attribute(solid, 1, {4,15}, M::Domain::Client, 5, world, ground).status == M::Status::Unavailable);
      assert(M::Attribute(solid, 1, {0,15}, M::Domain::Client, 0, {M::Domain::Client,0,0x2000}, ground).status == M::Status::Unavailable);
      auto empty = world; empty.entity = 0;
      assert(M::Attribute(solid, 1, prop, M::Domain::Client, 5, empty, ground).status == M::Status::Unavailable); }
    { assert(M::Attribute(solid, 1, {5,4096}, M::Domain::Client, 5, world, ground).status == M::Status::Unavailable);
      const auto invalidDomain = static_cast<M::Domain>(99);
      assert(M::Attribute(solid, 1, prop, invalidDomain, 5, {invalidDomain,5,0x2000}, ground).status == M::Status::Unavailable);
      auto invalid = ground; invalid.fraction = std::numeric_limits<float>::quiet_NaN(); assert(apply(invalid).status == M::Status::Unavailable); }
    { Q::Trace miss; miss.start[1] = 11; miss.end[2] = 42; auto r = apply(miss);
      assert(r.status == M::Status::Miss && r.trace.fraction == 1 && r.trace.start[1] == 11 && r.trace.end[2] == 42);
      assert(r.trace.entity == 0 && r.trace.hitbox == 0 && !r.surfaceName); }
    { assert(M::Attribute({}, 1, prop, M::Domain::Client, 5, world, ground).status == M::Status::Unavailable);
      assert(M::Attribute(solid, 2, prop, M::Domain::Client, 5, world, ground).status == M::Status::Excluded);
      assert(M::Attribute(solid, 0x40000001, prop, M::Domain::Client, 5, world, ground).status == M::Status::Unsupported); }
    std::puts("PortalStaticMetadata: 13 behavior groups passed");
}
