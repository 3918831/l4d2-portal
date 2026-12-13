#include "PortalParticipantQuery.h"

namespace PortalParticipantQuery
{
    namespace
    {
        bool Supported(Kind kind)
        {
            switch(kind)
            {
            case Kind::PlayerBBox:case Kind::AuxiliaryHull:case Kind::Ground:case Kind::Position:
            case Kind::Step:case Kind::Stuck:case Kind::ListRay:return true;
            default:return false; // TraceEntity needs the later dynamic entity service
            }
        }
        bool Current(P::Gate& gate,const P::Ticket& ticket,const Call& call,O::Owner& owner)
        {
            const auto& r=call.request;
            return Supported(call.kind)
                &&gate.Current(ticket,call.player,call.execution,{{r.version.map,r.version.pair},call.entrySide})
                &&r.domain==call.player.domain&&r.world.domain==r.domain
                &&r.world.map==call.player.map&&r.world.entity&&owner.Current(r.version);
        }
        bool Current(P::Gate& gate,const P::Ticket& ticket,const Call& call,O::Owner& owner,const O::Callbacks& callbacks)
        {
            if(!Current(gate,ticket,call,owner))return false;
            if(!callbacks.current)return true;
            return callbacks.current()&&Current(gate,ticket,call,owner);
        }
        S::Result Unavailable(const char* reason)
        {S::Result result;result.reason=reason;return result;}
        C::Result UnavailableValue(const char* reason)
        {C::Result result;result.reason=reason;return result;}
        C::Result RevokeValue(C::Result result)
        {
            result.status=C::Status::Unavailable;result.reason="participant-invalidated";
            result.query={};result.handle=UINT32_MAX;return result;
        }
        C::Context Context(P::Gate& gate,const P::Ticket& ticket,const Call& call,O::Owner& owner,const O::Callbacks& callbacks)
        {
            // Returned only to the synchronous wrappers below, never to their caller.
            return {
                [&](const S::Q::Ray& ray,S::Q::Word mask) {
                    auto request=call;request.request.ray=ray;request.request.mask=mask;
                    return Static(gate,ticket,request,owner,callbacks);
                },
                [&] {return Current(gate,ticket,call,owner,callbacks);}
            };
        }
    }
    S::Result Static(P::Gate& gate,const P::Ticket& ticket,const Call& call,O::Owner& owner,const O::Callbacks& callbacks)
    {
        try
        {
            if(!Current(gate,ticket,call,owner,callbacks))return Unavailable("participant-not-current");
            auto guarded=callbacks;
            guarded.current=[&]{return Current(gate,ticket,call,owner,callbacks);};
            auto result=owner.Query(call.request,guarded);
            if(!Current(gate,ticket,call,owner,callbacks))
            {
                auto rejected=Unavailable("participant-invalidated");
                rejected.status=S::Status::Stale;rejected.queries=result.queries;return rejected;
            }
            return result;
        }
        catch(...){return Unavailable("participant-callback-exception");}
    }
    C::Result Ground(P::Gate& gate,const P::Ticket& ticket,const Call& call,O::Owner& owner,
        const O::Callbacks& callbacks,const C::GroundInput& input)
    {
        if(call.kind!=Kind::Ground)return UnavailableValue("wrong-consumer");
        try
        {
            auto result=C::Ground(input,Context(gate,ticket,call,owner,callbacks));
            return Current(gate,ticket,call,owner,callbacks)?result:RevokeValue(std::move(result));
        }
        catch(...){return UnavailableValue("participant-callback-exception");}
    }
    C::Result Position(P::Gate& gate,const P::Ticket& ticket,const Call& call,O::Owner& owner,
        const O::Callbacks& callbacks,const C::Sweep& sweep,const std::function<bool(S::Q::Word&)>& mask,
        const std::function<bool(S::Q::Word,S::Q::Word&)>& handle)
    {
        if(call.kind!=Kind::Position)return UnavailableValue("wrong-consumer");
        try
        {
            auto result=C::Position(sweep,Context(gate,ticket,call,owner,callbacks),mask,handle);
            return Current(gate,ticket,call,owner,callbacks)?result:RevokeValue(std::move(result));
        }
        catch(...){return UnavailableValue("participant-callback-exception");}
    }
}
