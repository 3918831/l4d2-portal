#include "PortalOrderedScene.h"
#include <cmath>
#include <cstring>
#include <map>
#include <set>

namespace PortalCandidateOrder
{
    namespace
    {
        namespace M=D::Composition;
        using Type=S::TraceType;
        bool Same(const Q::Ray& a,const Q::Ray& b)
        {
            if(a.axis!=b.axis||a.swept!=b.swept||a.isRay!=b.isRay)return false;
            for(unsigned i=0;i<3;++i)
                if(a.start[i]!=b.start[i]||a.delta[i]!=b.delta[i]||
                   a.extents[i]!=b.extents[i]||a.offset[i]!=b.offset[i])return false;
            return true;
        }
        bool Same(const Call& a,const Call& b)
        {
            const auto& x=a.request;const auto& y=b.request;
            return a.invocation==b.invocation&&a.query==b.query&&a.site==b.site&&a.entry==b.entry&&
                a.player==b.player&&a.pass==b.pass&&a.command==b.command&&a.filter==b.filter&&
                a.list==b.list&&a.generation==b.generation&&(!a.list||!std::memcmp(&a.bounds,&b.bounds,sizeof(Bounds)))&&
                x.version.map==y.version.map&&x.version.pair==y.version.pair&&x.domain==y.domain&&
                x.world.map==y.world.map&&x.world.domain==y.world.domain&&x.world.entity==y.world.entity&&
                x.mask==y.mask&&x.type==y.type&&Same(x.ray,y.ray);
        }
        Route Resolve(const Call& c)
        {
            const auto& r=c.request;
            if(!c.invocation||!c.query||!c.site||c.entry>1||c.player==UINT32_MAX||
               !r.version.map||!r.version.pair||r.world.map!=r.version.map||r.domain!=r.world.domain||
               !r.world.entity||(r.domain!=D::P::Domain::Client&&r.domain!=D::P::Domain::Server)||
               r.type<Type::Everything||r.type>Type::FilterProps||(!c.filter&&r.type!=Type::Everything)||
               !M::Valid(r.ray))return Route::Unknown;
            if(!c.list)return c.generation?Route::Unknown:Route::Direct;
            if(!c.generation)return Route::Unknown;
            bool inside=true;
            for(unsigned i=0;i<3;++i)
            {
                const float lo=c.bounds.mins[i],hi=c.bounds.maxs[i];
                if(!std::isfinite(lo)||!std::isfinite(hi)||lo>hi)return Route::Unknown;
                // ComputeRayBounds uses the hull center, not start + offset.
                const float start=r.ray.start[i],end=start+r.ray.delta[i];
                const float half=r.ray.isRay?0:r.ray.extents[i];
                if((end<start?end:start)-half<lo||(end>start?end:start)+half>hi)inside=false;
            }
            return inside?Route::List:Route::Fallback;
        }
        bool Linked(const Observed& o)
        {
            if(o.route!=Route::Fallback)return !o.fallback;
            if(!o.fallback||o.fallback->parent!=o.call.query)return false;
            const auto& child=o.fallback->call;
            if(Resolve(child)!=Route::Direct||child.query==o.call.query||child.site==o.call.site)return false;
            auto expected=o.call;
            expected.list=0;expected.generation=0;expected.query=child.query;expected.site=child.site;
            return Same(expected,child);
        }
        bool Same(const Key& a,const Key& b)
        {
            if(a.index()!=b.index())return false;
            if(const auto* p=std::get_if<Prop>(&a))
            {
                const auto& q=std::get<Prop>(b);
                return p->index==q.index&&p->token==q.token&&p->model==q.model;
            }
            const auto& x=std::get<Actor>(a);const auto& y=std::get<Actor>(b);
            const auto equal=[](const D::Entity& one,const D::Entity& two){
                return one.token==two.token&&one.primary==two.primary&&one.identity.handle==two.identity.handle&&
                    one.identity.map==two.identity.map&&one.identity.domain==two.identity.domain;
            };
            return equal(x.partition,y.partition)&&equal(x.trace,y.trace);
        }
        unsigned Slot(const Key& key)
        {
            if(const auto* p=std::get_if<Prop>(&key))return p->index;
            // Reject two serials for the same network slot. Never match by slot alone.
            return 0x1000u|(std::get<Actor>(key).partition.identity.handle&0xfffu);
        }
        bool Unique(const S::Request& r,const Key& key,std::set<Q::Word>& tokens)
        {
            if(const auto* p=std::get_if<Prop>(&key))
                return p->index<=0xfff&&p->model&&p->token&&p->token!=r.world.entity&&tokens.insert(p->token).second;
            const auto& a=std::get<Actor>(key);
            const auto& e=a.partition;const auto& hit=a.trace;
            const auto valid=[&](const D::Entity& v){
                return v.identity.map==r.version.map&&v.identity.domain==r.domain&&v.identity.handle!=UINT32_MAX&&
                    v.primary&&v.token&&v.token!=r.world.entity;
            };
            if(!valid(e)||!valid(hit)||e.identity.handle!=hit.identity.handle||
               !tokens.insert(Q::Word(e.token)).second)return false;
            return e.token==hit.token?e.primary==hit.primary:
                r.domain==D::P::Domain::Client&&tokens.insert(Q::Word(hit.token)).second;
        }
        bool Hit(const Q::Trace& t){return t.fraction<1||t.startsolid||t.allsolid;}
        bool Attributed(const D::Hit& h,const S::Request& r,const Key* key=nullptr)
        {
            if(!M::Valid(h))return false;
            const auto& t=h.trace;
            if(!Hit(t))return t.entity==0;
            if(!key)return t.entity==r.world.entity&&!t.hitbox;
            if(const auto* p=std::get_if<Prop>(key))return t.entity==r.world.entity&&t.hitbox==p->index+1;
            return t.entity==std::get<Actor>(*key).trace.token;
        }
        bool ValidEvent(const Event& e,const S::Request& r,Route route)
        {
            if(e.mask!=r.mask)return false;
            const bool unfiltered=std::holds_alternative<Prop>(e.key)&&r.type==Type::Everything;
            if(unfiltered)
            {
                if(e.decision!=Decision::Unfiltered)return false;
            }
            else if(e.decision==Decision::Deny)return !e.clip&&!e.boundsMiss;
            else if(e.decision!=Decision::Allow)return false;
            if(e.boundsMiss)return route==Route::List&&!e.clip;
            return e.clip&&Attributed(*e.clip,r,&e.key);
        }
        // Reconstruct only the original entity stage. Its ray and fractions
        // NEVER enter the portal merge, even when the world fraction is one.
        Q::Ray EntityRay(const Q::Ray& input,Q::Trace& world)
        {
            auto ray=input;
            if(!world.fraction)
            {
                for(unsigned i=0;i<3;++i)ray.delta[i]=0;
                world.left=1;
            }
            else
            {
                for(unsigned i=0;i<3;++i)
                {
                    const float step=input.delta[i]*world.fraction;
                    const float end=input.start[i]+step;
                    ray.delta[i]=end-input.start[i];
                }
                world.left/=world.fraction;
            }
            world.fraction=1;
            return ray;
        }
        bool Match(const D::Hit& a,const D::Hit& b)
        {
            return a.surfaceName==b.surfaceName&&!std::memcmp(&a.trace,&b.trace,sizeof(Q::Trace));
        }
        struct Original
        {
            const Key* key;
            const Event* event=nullptr; // absent for skipped props and terminal suffix
        };
        using CollectionMap=std::map<unsigned,Original>;
        // The original traversal has already been replayed in full. Check
        // the independent raw collection *before* using a local contact.
        const char* FullOrder(const Observed& o,const FullPath& path,bool identicalRay,
                              const CollectionMap& original,std::set<Q::Word>& tokens,
                              std::vector<const Key*>& order,Result& result)
        {
            const bool list=o.route==Route::List;
            const auto& call=o.fallback?o.fallback->call:o.call;
            if(!path.complete||path.source!=(list?Collection::PreparedList:Collection::AlongRay)||
               path.parent!=(o.fallback?o.call.query:0)||!Same(call,path.call))
                return "full-collection-binding";
            if(path.collected.size()>(list?4096u:1024u))return "full-collection-size";
            if(list||identicalRay)
            {
                // The list is built for a box before the world test. An
                // in-bounds request never recollects along the shorter ray.
                if(path.collected.size()!=o.collected.size())return "full-collection-order";
                for(unsigned i=0;i<path.collected.size();++i)
                    if(!Same(path.collected[i],o.collected[i]))return "full-collection-order";
                return nullptr; // keep the already verified stable split
            }
            order.clear();
            std::set<unsigned> seen;
            unsigned added=0;
            for(const auto& key:path.collected)
            {
                const auto slot=Slot(key);
                if(!seen.insert(slot).second)return "full-duplicate";
                const auto old=original.find(slot);
                if(old!=original.end())
                {
                    if(!Same(*old->second.key,key))return "full-identity";
                }
                else
                {
                    // A new slot cannot borrow either token of a dropped one.
                    if(!Unique(call.request,key,tokens))return "full-identity";
                    ++added;
                }
                if(call.request.type!=Type::EntitiesOnly||!std::holds_alternative<Prop>(key))
                    order.push_back(&key);
            }
            result.added=added;
            result.dropped=static_cast<unsigned>(original.size()+added-seen.size());
            return nullptr;
        }
        bool Equal(G::V a,G::V b){return a.x==b.x&&a.y==b.y&&a.z==b.z;}
        bool Equal(const G::Pose& a,const G::Pose& b)
        {
            if(!Equal(a.origin,b.origin)||!Equal(a.angles,b.angles))return false;
            for(unsigned i=0;i<3;++i)if(!Equal(a.rotation.row[i],b.rotation.row[i]))return false;
            return true;
        }
        using PropIndex=std::map<unsigned,unsigned>;
        template<class Inventory>
        const char* IndexProps(const std::vector<S::PropRecord>& props,const Box& bounds,
            const Inventory& inventory,PropIndex& index)
        {
            for(unsigned i=0;i<props.size();++i)
            {
                const auto& record=props[i];
                if(!index.emplace(record.sourceIndex,i).second)return "duplicate-scene-prop";
                if(inventory.count(record.sourceIndex))continue;
                // Source bounds include props completely removed by clipping.
                bool separate=false;
                for(unsigned j=0;j<3;++j)if(record.bounds.mins[j]>bounds.maxs[j]||
                    record.bounds.maxs[j]<bounds.mins[j])separate=true;
                if(!separate)return "missing-scene-candidate";
            }
            for(const auto& pair:inventory)if(std::holds_alternative<Prop>(pair.second->key)&&!index.count(pair.first))
                return "missing-scene-prop";
            return nullptr;
        }
        struct ExitOrder
        {
            std::map<unsigned,const ExitMember*> inventory;
            PropIndex records;
            // The two contacts may belong to the same object. They must
            // agree on its identity, but never share a collision result.
            const char* Check(const Observed& o,const Local& l,const ExitPath& path,
                const CollectionMap& original,std::set<Q::Word>& tokens)
            {
                const auto& request=o.call.request;
                if(!path.complete||!Same(path.call,o.call)||path.side!=1-o.call.entry||
                    path.members.size()!=path.collected.size())return "exit-binding";
                Box bounds;
                const auto& frames=path.collision;
                if(!D::SweepBounds(request.ray,G::Link(frames[1],frames[0]),bounds)||
                    !Equal(bounds.mins,path.bounds.mins)||!Equal(bounds.maxs,path.bounds.maxs))return "exit-bounds";
                const auto toQuery=G::Link(frames[0],frames[1]);
                auto known=original;
                if(l.path)for(const auto& k:l.path->collected)known.emplace(Slot(k),Original{&k});
                for(const auto& m:path.members)
                {
                    if(!inventory.emplace(Slot(m.key),&m).second)return "exit-duplicate";
                    if(std::holds_alternative<Prop>(m.key))
                    {
                        if(m.full||m.clipRay||m.modelToQuery)return "supplied-exit-prop";
                    }
                    else if(m.full||m.clipRay||m.modelToQuery)
                    {
                        if(!m.full||!m.clipRay||!m.modelToQuery||!Same(*m.clipRay,request.ray)||
                            !Equal(*m.modelToQuery,toQuery)||!Attributed(*m.full,request,&m.key))return "exit-contact";
                    }
                }
                unsigned next=0;
                std::set<unsigned> seen;
                for(const auto& k:path.collected)
                {
                    const auto index=Slot(k);
                    const auto found=inventory.find(index);
                    if(!seen.insert(index).second||found==inventory.end()||!Same(k,found->second->key))return "exit-member";
                    const auto shared=known.find(index);
                    if(shared!=known.end()?!Same(*shared->second.key,k):!Unique(request,k,tokens))return "exit-identity";
                    if(std::holds_alternative<Prop>(k)&&request.type!=Type::FilterProps)continue;
                    // A terminal allsolid may leave the suffix unvisited.
                    if(next==path.decisions.size())continue;
                    const auto& d=path.decisions[next++];
                    if(!Same(d.key,k)||d.mask!=request.mask||
                        (d.decision!=Decision::Allow&&d.decision!=Decision::Deny)||
                        (!o.call.filter&&d.decision==Decision::Deny))return "exit-decision";
                    if(shared==known.end())
                    {
                        if(d.originalEvent!=UINT32_MAX)return "exit-unbound-event";
                    }
                    else if(d.originalEvent>=o.events.size()||&o.events[d.originalEvent]!=shared->second.event||
                        d.decision!=shared->second.event->decision)return "exit-shared-event";
                    if(d.decision==Decision::Deny&&found->second->full)return "exit-denied-clip";
                }
                return next==path.decisions.size()?nullptr:"exit-extra-decision";
            }
            const char* Merge(const ExitPath& path,const S::SideProp& read,D::Hit& winner,
                const Key*& selected,unsigned& side,Result& result)const
            {
                const auto& request=path.call.request;
                unsigned next=0;
                for(const auto& k:path.collected)
                {
                    if(winner.trace.allsolid)break;
                    const bool prop=std::holds_alternative<Prop>(k);
                    if(prop&&request.type==Type::EntitiesOnly)continue;
                    if(!prop||request.type==Type::FilterProps)
                    {
                        if(next==path.decisions.size())return "exit-missing-decision";
                        if(path.decisions[next++].decision==Decision::Deny)continue;
                    }
                    const auto& member=*inventory.at(Slot(k));
                    const D::Hit* full=member.full?&*member.full:nullptr;
                    D::Hit hit;
                    if(prop)
                    {
                        S::Part part;
                        if(!read(1,records.at(Slot(k)),part))return "exit-scene-prop";
                        hit.trace=part.trace;hit.surfaceName=std::move(part.surfaceName);hit.value=part.value;
                        full=&hit;
                    }
                    if(!full||!Attributed(*full,request,&k))return "exit-clip";
                    ++result.clips;++result.exitClips;
                    if(M::Merge(*full,winner)){selected=&k;side=1;}
                }
                return nullptr;
            }
        };
    }
    bool ValidMembers(D::P::Domain domain,std::uint64_t map,const std::vector<Key>& members)
    {
        if(!map||(domain!=D::P::Domain::Server&&domain!=D::P::Domain::Client))return false;
        S::Request context;context.domain=domain;context.version.map=map;
        std::set<Q::Word> tokens;
        std::set<unsigned> slots;
        for(const auto& k:members)
            if(!Unique(context,k,tokens)||!slots.insert(Slot(k)).second)return false;
        return true;
    }
    bool Detail::SameCall(const Call& a,const Call& b){return Same(a,b);}
    Route Detail::ResolveRoute(const Call& call){return Resolve(call);}
    bool Detail::SameMember(const Key& a,const Key& b){return Same(a,b);}
    unsigned Detail::MemberSlot(const Key& k){return Slot(k);}
    bool Detail::SameFrames(const std::array<G::Frame,2>& a,const std::array<G::Frame,2>& b)
    {
        for(unsigned i=0;i<2;++i)if(!Equal(a[i].center,b[i].center)||!Equal(a[i].angles,b[i].angles))return false;
        return true;
    }
    static Result Compare(const Observed& o,const Local& l,const SceneQuery* scene,
        const ExitPath* exit=nullptr,const Detail::LinkedQuery* linked=nullptr)
    {
        Result r;
        auto fail=[&](const char* why){r.reason=why;return r;};
        const auto& request=o.call.request;
        const auto route=Resolve(o.call);
        if(route==Route::Unknown||route!=o.route||!Same(o.call,l.call))return fail("call-or-route");
        if(!Linked(o))return fail("unbound-fallback");
        const bool list=route==Route::List,entities=request.type==Type::EntitiesOnly;
        if(!o.complete||!o.returned||o.world.has_value()==entities)return fail("missing-original");
        if(o.emptySurface&&!entities)return fail("invalid-empty-surface");
        D::Hit host;
        if(entities)
        {
            if(o.emptySurface)host.surfaceName="**empty**";
            for(unsigned i=0;i<3;++i)
            {
                host.trace.start[i]=request.ray.start[i]+request.ray.offset[i];
                host.trace.end[i]=host.trace.start[i]+request.ray.delta[i];
            }
        }
        else
        {
            if(!Attributed(*o.world,request))return fail("invalid-world");
            host=*o.world;
        }
        const float scale=host.trace.fraction;
        const bool early=request.type==Type::WorldOnly||(list?!scale:host.trace.startsolid!=0);
        if(early)
        {
            if(o.entityRay||!o.events.empty()||(!list&&!o.collected.empty())||!Match(host,*o.returned))
                return fail("world-return");
            r.original=host;r.status=Status::OriginalOnly;return fail("no-entity-stage");
        }
        const float leftScale=scale?scale:host.trace.left;
        const auto entityRay=EntityRay(request.ray,host.trace);
        if(!o.entityRay||!Same(entityRay,*o.entityRay))return fail("entity-ray");
        // List storage grows. The 4096 bound is a replay limit only.
        if(o.collected.size()>(list?4096u:1024u)||o.events.size()>o.collected.size())return fail("collection-size");
        std::set<Q::Word> tokens;
        CollectionMap original;
        std::vector<const Key*> order,dynamics;
        for(const auto& key:o.collected)
        {
            if(!Unique(request,key,tokens)||!original.emplace(Slot(key),Original{&key}).second)
                return fail("ambiguous-collection");
            const bool prop=std::holds_alternative<Prop>(key);
            if(prop&&entities)continue;
            (list&&!prop?dynamics:order).push_back(&key);
        }
        order.insert(order.end(),dynamics.begin(),dynamics.end());
        for(const auto* key:order)
        {
            if(host.trace.allsolid)break;
            if(r.visits==o.events.size())return fail("missing-event");
            const auto& e=o.events[r.visits++];
            if(!o.call.filter&&e.decision==Decision::Deny)return fail("hit-all-denial");
            if(!Same(*key,e.key)||!ValidEvent(e,request,route))return fail("event-order-or-decision");
            original.at(Slot(*key)).event=&e;
            if(e.clip)M::Merge(*e.clip,host);
        }
        if(r.visits!=o.events.size())return fail("extra-event");
        host.trace.fraction*=scale;host.trace.left*=leftScale;
        M::Finish(request.ray,host.trace);
        if(!Match(host,*o.returned))return fail("original-return");
        r.original=std::move(host);r.status=Status::OriginalOnly;
        if(!l.complete||l.remoteRelevant!=bool(exit)||(request.mask&0x40000000u))return fail("local-coverage");
        if((scene||exit)?bool(l.base):(!l.base||!Attributed(*l.base,request)||(entities&&Hit(l.base->trace))))
            return fail("local-base");
        const bool identicalRay=Same(entityRay,request.ray);
        const bool changed=scale!=1||!identicalRay;
        if(!l.path&&changed)return fail("different-entity-ray");
        if(l.path)
            if(const auto* error=FullOrder(o,*l.path,identicalRay,original,tokens,order,r))return fail(error);
        if(l.members.size()!=order.size())return fail("inventory-size");
        std::map<unsigned,const Member*> inventory;
        for(const auto& m:l.members)
            if(!inventory.emplace(Slot(m.key),&m).second)return fail("duplicate-member");
        // Check every member (including denied and terminal suffix) before
        // consuming a single local result. Equal counts alone are insufficient.
        for(const auto* key:order)
        {
            const auto found=inventory.find(Slot(*key));
            if(found==inventory.end()||!Same(*key,found->second->key))return fail("inventory-identity");
        }
        ExitOrder other;
        if(exit)
            if(const auto* error=other.Check(o,l,*exit,original,tokens))return fail(error);
        D::Hit winner;
        const Key* selected=nullptr;
        unsigned selectedSide=0;
        PropIndex records;
        auto merge=[&](const S::ReadProp* read){
            unsigned next=0;
            for(const auto* key:order)
            {
                if(winner.trace.allsolid)break;
                const auto slot=Slot(*key);
                const bool isProp=std::holds_alternative<Prop>(*key);
                const auto found=original.find(slot);
                if(found==original.end())
                {
                    // Only Everything props have no filter obligation. Never
                    // extend a traversal which stopped at an original allsolid.
                    if(r.original.trace.allsolid){r.reason="unknown-suffix";return false;}
                    if(!isProp||request.type!=Type::Everything){r.reason="missing-filter";return false;}
                }
                else
                {
                    const auto* event=found->second.event;
                    if(!event){r.reason="unknown-suffix";return false;}
                    if(event->decision!=Decision::Unfiltered)
                    {
                        // Never transfer a possibly stateful filter decision
                        // past an added, removed or reordered callback.
                        while(next<o.events.size()&&o.events[next].decision==Decision::Unfiltered)++next;
                        if(next==o.events.size()||event!=&o.events[next]){r.reason="filter-order";return false;}
                        ++next;
                        if(event->decision==Decision::Deny)continue;
                    }
                }
                const auto& member=*inventory.at(slot);
                const D::Hit* full=member.full?&*member.full:nullptr;
                D::Hit prop;
                if(read&&isProp)
                {
                    S::Part hit;
                    if(!(*read)(records.at(slot),hit)){r.reason="scene-prop";return false;}
                    prop.trace=hit.trace;prop.surfaceName=std::move(hit.surfaceName);prop.value=hit.value;
                    full=&prop;
                }
                else if(full&&(member.clipRay?!Same(*member.clipRay,request.ray):changed))
                {r.reason="full-clip-ray";return false;}
                if(!full||!Attributed(*full,request,key)){r.reason="full-clip";return false;}
                ++r.clips;
                if(M::Merge(*full,winner)){selected=key;selectedSide=0;}
            }
            return true;
        };
        if(!scene&&!exit)
        {
            winner=*l.base;
            if(!merge(nullptr))return r;
        }
        else
        {
            for(const auto& m:l.members)if(std::holds_alternative<Prop>(m.key)&&m.full)
                return fail("supplied-scene-prop");
            bool entered=false,completed=false;
            auto combine=[&](const S::Part& base,const std::vector<S::PropRecord>& props,
                const S::ReadProp& read,const S::SideProp* both){
                if(entered){completed=false;return false;}
                entered=true;
                winner.trace=base.trace;winner.surfaceName=base.surfaceName;winner.value=base.value;
                if(!Attributed(winner,request)||(entities&&Hit(winner.trace)))return false;
                selectedSide=base.side;
                if(!entities)
                {
                    Box bounds;
                    if(!D::SweepBounds(request.ray,{},bounds))return false;
                    if(const auto* error=IndexProps(props,bounds,inventory,records)){r.reason=error;return false;}
                }
                if(!merge(&read))return false;
                if(both)
                    if(const auto* error=other.Merge(*exit,*both,winner,selected,selectedSide,r))
                    {r.reason=error;return false;}
                completed=true;return true;
            };
            S::Result parts;
            if(exit)
            {
                parts=(*linked)(*exit,[&](const S::Part& base,const std::array<G::Frame,2>& frames,
                    const std::array<std::vector<S::PropRecord>,2>& props,const S::SideProp& read){
                    if(!Detail::SameFrames(frames,exit->collision)){r.reason="exit-frames";return false;}
                    if(!entities)
                        if(const auto* error=IndexProps(props[1],exit->bounds,other.inventory,other.records))
                        {r.reason=error;entered=true;return false;}
                    return combine(base,props[0],[&](unsigned i,S::Part& out){return read(0,i,out);},&read);
                });
            }
            else parts=(*scene)([&](const S::Part& base,const std::vector<S::PropRecord>& props,const S::ReadProp& read){
                return combine(base,props,read,nullptr);
            });
            r.staticQueries=parts.queries;r.staticValueQueries=parts.valueQueries;
            if(!completed||parts.status!=S::Status::PartsVisited||parts.remoteRelevant!=bool(exit))
            {
                if(!entered||completed||parts.status==S::Status::Stale)r.reason=parts.reason;
                return r;
            }
        }
        M::Finish(request.ray,winner.trace);
        if(Hit(winner.trace)&&selectedSide<=1)r.selectedEntry=o.call.entry^selectedSide;
        r.local=std::move(winner);
        if(selected)
        {
            if(const auto* p=std::get_if<Prop>(selected))r.prop=p->index;
            else r.entity=std::get<Actor>(*selected).partition.identity;
        }
        r.status=Status::Compared;r.reason="compared";return r;
    }
    Result Replay(const Observed& o,const Local& l){return Compare(o,l,nullptr);}
    Result ReplayScene(const Observed& observed,const Local& local,const SceneQuery& query)
    {
        // The owner may run arbitrary currentness callbacks. Freeze the
        // inputs before the first callback, including the event suffix.
        if(!query||observed.collected.size()>4096||observed.events.size()>4096||local.members.size()>4096||
           (local.path&&local.path->collected.size()>4096))return {};
        try
        {
            const auto o=observed;const auto l=local;
            return Compare(o,l,&query);
        }
        catch(...){Result r;r.reason="scene-exception";return r;}
    }
    Result Detail::ReplayLinked(const Observed& observed,const Local& local,const ExitPath& exit,const LinkedQuery& query)
    {
        if(!query||observed.collected.size()>4096||observed.events.size()>4096||local.members.size()>4096||
            (local.path&&local.path->collected.size()>4096)||exit.collected.size()>1024||
            exit.members.size()>1024||exit.decisions.size()>1024)return {};
        try
        {
            const auto o=observed;const auto l=local;const auto path=exit;
            return Compare(o,l,nullptr,&path,&query);
        }
        catch(...){Result r;r.reason="linked-scene-exception";return r;}
    }
}
