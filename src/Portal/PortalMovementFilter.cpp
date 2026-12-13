#include "PortalMovementFilter.h"
#include "PortalOrderedScene.h"
#include <cstring>
#include <utility>

namespace PortalMovementFilter
{
    namespace
    {
        bool Same(const Stamp& a,const Stamp& b)
        {
            return a.domain==b.domain&&a.invocation==b.invocation&&a.query==b.query&&
                a.lifetime==b.lifetime&&a.revision==b.revision&&a.generation==b.generation&&
                a.filter==b.filter&&a.list==b.list;
        }
        bool SameRay(const Q::Ray& a,const Q::Ray& b)
        {
            // Ignore vector lane 3 and ABI padding. They need not be initialized.
            if(a.axis!=b.axis||a.swept!=b.swept||a.isRay!=b.isRay)return false;
            for(unsigned i=0;i<3;++i)if(a.start[i]!=b.start[i]||a.delta[i]!=b.delta[i]||
                a.extents[i]!=b.extents[i]||a.offset[i]!=b.offset[i])return false;
            return true;
        }
        bool Bound(const Recording& input)
        {
            const auto& c=input.call;
            const auto& s=input.begin;
            if(!s.lifetime||!s.revision||s.domain!=c.request.domain||s.invocation!=c.invocation||
                s.query!=c.query||s.generation!=c.generation||s.list!=c.list||s.filter!=c.filter||
                input.prepared.has_value()!=bool(c.list))return false;
            const auto domain=c.request.domain==S::P::Domain::Server?1u:2u;
            switch(Q::ClassifySite(domain,c.site))
            {
            case Q::Site::BBoxList:case Q::Site::HullList:if(!c.list)return false;break;
            case Q::Site::Position:if(c.request.ray.swept)return false;[[fallthrough]];
            case Q::Site::BBoxDirect:case Q::Site::HullDirect:if(c.list)return false;break;
            case Q::Site::Ground0:case Q::Site::Ground1:case Q::Site::Ground2:case Q::Site::Ground3:break;
            default:return false; // standalone utility and loop calls lack this ownership evidence
            }
            if(!input.prepared)return !c.generation;
            const auto& p=*input.prepared;
            return p.complete&&p.domain==s.domain&&p.map==c.request.version.map&&p.player==c.player&&
                p.invocation==c.invocation&&p.list==c.list&&p.generation==c.generation&&p.generation&&
                p.members.size()<=4096&&!std::memcmp(&p.stored,&c.bounds,sizeof(p.stored));
        }
        struct Reader
        {
            const Recording& input;
            unsigned next=0;
            template<class T> const T* Take()
            {
                if(next>=input.steps.size())return nullptr;
                const auto& step=input.steps[next];
                if(step.ordinal!=next||!Same(input.begin,step.stamp))return nullptr;
                const auto* value=std::get_if<T>(&step.action);
                if(value)++next;
                return value;
            }
            bool CheckType()
            {
                const auto* type=Take<Type>();
                return type&&*type==input.call.request.type;
            }
            bool Visit(const O::Key& k,O::Observed& o)
            {
                const auto& request=o.call.request;
                const bool prop=std::holds_alternative<O::Prop>(k);
                if(prop&&request.type==Type::EntitiesOnly)return true;
                // Only Replay can determine whether a shorter prefix was
                // justified by an allsolid. Never manufacture suffix events.
                if(next<input.steps.size()&&std::holds_alternative<Return>(input.steps[next].action))return true;
                O::Event event{k,request.mask,O::Decision::Unfiltered};
                if(!prop||request.type==Type::FilterProps)
                {
                    const auto* enter=Take<Enter>();
                    const auto* leave=Take<Leave>();
                    if(!enter||!leave||enter->mask!=request.mask||!O::Detail::SameMember(enter->key,k)||
                        !O::Detail::SameMember(leave->key,k)||(leave->decision!=O::Decision::Deny&&
                        leave->decision!=O::Decision::Allow))return false;
                    event.decision=leave->decision;
                }
                if(event.decision!=O::Decision::Deny)
                {
                    if(o.route==O::Route::List)
                    {
                        const auto* box=Take<Bounds>();
                        if(!box||!O::Detail::SameMember(box->key,k))return false;
                        event.boundsMiss=!box->intersects;
                    }
                    if(!event.boundsMiss)
                    {
                        const auto* clip=Take<Clip>();
                        if(!clip||!O::Detail::SameMember(clip->key,k)||clip->mask!=request.mask||
                            !SameRay(clip->ray,*o.entityRay))return false;
                        event.clip=clip->result;
                    }
                }
                o.events.push_back(std::move(event));return true;
            }
            bool Trace(O::Observed& o)
            {
                if(!CheckType())return false;
                const bool list=o.route==O::Route::List;
                if(o.call.request.type!=Type::EntitiesOnly)
                {
                    const auto* world=Take<World>();
                    if(!world)return false;
                    o.world=world->result;
                    // The engine short-circuits BEFORE the second type read.
                    if(list?!o.world->trace.fraction:bool(o.world->trace.startsolid))return true;
                    if(!CheckType())return false;
                    if(o.call.request.type==Type::WorldOnly)return true;
                }
                const auto* segment=Take<Segment>();
                if(!segment||segment->collected==list||segment->members.size()>(list?0u:1024u))return false;
                o.entityRay=segment->ray;
                o.emptySurface=segment->emptySurface;
                if(!list)o.collected=segment->members;
                // No-static-props and filter-props are separate observations.
                if(!CheckType()||!CheckType())return false;
                if(list)
                {
                    for(bool prop:{true,false})for(const auto& k:o.collected)
                        if(std::holds_alternative<O::Prop>(k)==prop&&!Visit(k,o))return false;
                }
                else for(const auto& k:o.collected)if(!Visit(k,o))return false;
                return true;
            }
        };
    }
    bool Assemble(const Recording& input,O::Observed& output)
    {
        // At most four edges per list member, plus the engine stages.
        if(input.steps.size()>4*4096+7||!Bound(input))return false;
        try
        {
            O::Observed o;o.call=input.call;
            // Both the movement helper and the list implementation check
            // the same bounds. A nested fallback needs separate evidence.
            o.route=input.prepared?O::Route::List:O::Route::Direct;
            if(input.prepared)o.collected=input.prepared->members;
            Reader reader{input};
            if(!reader.Trace(o))return false;
            const auto* returned=reader.Take<Return>();
            if(!returned||reader.next!=input.steps.size()||!SameRay(o.call.request.ray,returned->ray))return false;
            o.returned=returned->result;o.complete=true;
            O::Local absent;absent.call=o.call;
            if(O::Replay(o,absent).status!=O::Status::OriginalOnly)return false;
            output=std::move(o);return true;
        }
        catch(...){return false;}
    }
}
