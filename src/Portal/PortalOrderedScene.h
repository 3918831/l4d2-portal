#pragma once
#include "PortalCandidateOrder.h"
#include "PortalHostPrediction.h"

// Synchronous evidence for the offline, paired comparison. The caller
// protects both partitions for the whole read. No native addresses are used.
namespace PortalCandidateOrder
{
    using Box=PortalStaticGeometry::Box;
    namespace G=S::G;
    struct ExitMember
    {
        Key key;
        // Actor contacts only. The model was transformed into entry space,
        // and the full original hull was used. Scene props come from Owner.
        std::optional<D::Hit> full;
        std::optional<Q::Ray> clipRay;
        std::optional<G::Pose> modelToQuery;
    };
    struct ExitDecision
    {
        Key key;
        Q::Word mask=0;
        Decision decision=Decision::Unknown;
        // Only a single observed decision explicitly covering both shapes
        // may be shared. Its zero-based ordinal must match the actual event.
        unsigned originalEvent=UINT32_MAX;
    };
    struct ExitPath
    {
        Call call; // outer call, including list generation and entry
        unsigned side=UINT32_MAX; // physical exit index
        std::array<G::Frame,2> collision; // ordered entrance, exit
        Box bounds; // padded swept volume in the exit source space
        bool complete=false;
        std::vector<Key> collected; // independent mixed order in this space
        std::vector<ExitMember> members; // unordered, including rejected members
        std::vector<ExitDecision> decisions; // filtered prefix, no automatic props
    };
    struct ExitScan
    {
        std::vector<Key> members; // same domain as the call, excluding world
        // Required networked blockers in those bounds. Client comparisons
        // use the server solely as an independent membership witness.
        std::vector<D::Entity> server;
    };
    struct ClientExit
    {
        PortalClientInventory::Frame frame;
        PortalHostPrediction::Permit prediction;
        Q::Word world=UINT32_MAX; // full client handle, not the world token
    };
    struct ExitRead
    {
        ExitPath path;
        std::optional<ClientExit> client;
        std::function<bool()> current; // actual synchronous protection
        std::function<bool(const Box&,ExitScan&)> scan; // before and after use
    };
    namespace Detail
    {
        // Caller owns the gate, prediction permit and the two inventory reads.
        using LinkedQuery=std::function<S::Result(const ExitPath&,const S::LinkedParts&)>;
        Result ReplayLinked(const Observed&,const Local&,const ExitPath&,const LinkedQuery&);
        bool SameCall(const Call&,const Call&);
        Route ResolveRoute(const Call&);
        bool SameMember(const Key&,const Key&);
        unsigned MemberSlot(const Key&);
        bool SameFrames(const std::array<G::Frame,2>&,const std::array<G::Frame,2>&);
    }
}
