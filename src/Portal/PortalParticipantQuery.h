#pragma once
#include "PortalParticipant.h"
#include "PortalQueryConsumers.h"
#include "PortalStaticQueryOwner.h"

// Synchronous VALUE adapter. Does not fill a native trace, call an original hook,
// activate participation or complete dynamic collision/physics dependencies.
namespace PortalParticipantQuery
{
    namespace P=PortalParticipant; namespace S=PortalStaticQuery;
    namespace C=PortalQueryConsumers; namespace O=PortalStaticQueryOwner;
    enum class Kind { Unknown, PlayerBBox, AuxiliaryHull, Ground, Position, Step, Stuck, ListRay, TraceEntity };
    struct Call
    {
        P::Key player;
        P::Execution execution;
        Kind kind=Kind::Unknown;
        unsigned entrySide=UINT32_MAX;
        S::Request request;
    };
    // The producer must associate this owner with the ticket's actual entry.
    // No saved native addresses/filter callbacks escape any of these calls.
    S::Result Static(P::Gate&,const P::Ticket&,const Call&,O::Owner&,const O::Callbacks&);
    C::Result Ground(P::Gate&,const P::Ticket&,const Call&,O::Owner&,const O::Callbacks&,const C::GroundInput&);
    C::Result Position(P::Gate&,const P::Ticket&,const Call&,O::Owner&,const O::Callbacks&,const C::Sweep&,
        const std::function<bool(S::Q::Word&)>& mask,
        const std::function<bool(S::Q::Word,S::Q::Word&)>& handle);
}
