#pragma once
#include "PortalCandidateOrder.h"

// Value-only receipt of an ordinary movement trace. No callbacks or native
// addresses are dereferenced. The producer must observe loss of coverage.
namespace PortalMovementFilter
{
    namespace O=PortalCandidateOrder;
    namespace S=O::S;
    namespace Q=O::Q;
    namespace D=O::D;
    using Type=S::TraceType;
    // The lifetime begins with acquisition, not with the address of a
    // reusable movement filter. The revision changes on any intervening
    // mutation, even if the original fields have since been restored.
    struct Stamp
    {
        S::P::Domain domain=S::P::Domain::Client;
        std::uint64_t invocation=0,query=0,lifetime=0,revision=0,generation=0;
        Q::Word filter=0,list=0;
    };
    struct Prepared
    {
        S::P::Domain domain=S::P::Domain::Client;
        std::uint64_t map=0,invocation=0,generation=0;
        Q::Word player=UINT32_MAX,list=0;
        O::Bounds stored;
        bool complete=false;
        std::vector<O::Key> members;
    };
    struct World {D::Hit result;};
    // Actual entity segment. Only direct calls collect here.
    struct Segment
    {
        Q::Ray ray;bool collected=false;std::vector<O::Key> members;
        // EntitiesOnly initializes its own default surface before these
        // type reads. Never obtain that initial value from the final trace.
        bool emptySurface=false;
    };
    struct Enter {O::Key key;Q::Word mask;};
    struct Leave {O::Key key;O::Decision decision;};
    struct Bounds {O::Key key;bool intersects;};
    struct Clip {O::Key key;Q::Ray ray;Q::Word mask;D::Hit result;};
    struct Return {Q::Ray ray;D::Hit result;};
    // Lost coverage, unlock, abort or unqualified reentry invalidates the
    // original observation. A subsequent trace needs its own distinct query.
    struct Interrupted {};
    using Action=std::variant<Interrupted,Type,World,Segment,Enter,Leave,Bounds,Clip,Return>;
    struct Step {Stamp stamp;unsigned ordinal;Action action;};
    struct Recording
    {
        O::Call call; // site is the original return RVA in this domain
        Stamp begin;
        std::optional<Prepared> prepared;
        std::vector<Step> steps;
    };
    // Validates the captured host return through the same Replay as the
    // ordered scene. Failure leaves the caller's output unchanged.
    bool Assemble(const Recording&,O::Observed&);
}
