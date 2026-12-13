#include "PortalProductionEnvironment.h"
#include "PortalOrderedScene.h"
#include <map>
#include <set>

namespace PortalProductionEnvironment
{
    namespace Order=PortalCandidateOrder;
    namespace I=PortalClientInventory;
    namespace
    {
        using Servers=std::map<unsigned,Order::D::Entity>;
        bool CheckScan(const Order::ExitPath& path,const Order::ExitScan& scan,
            const std::optional<Order::ClientExit>& client,Servers& servers,const Servers* before=nullptr)
        {
            if(scan.members.size()!=path.collected.size()||scan.server.size()>I::networkSlots||
                (!client&&!scan.server.empty()))return false;
            std::map<unsigned,const Order::Key*> expected;
            for(const auto& key:path.collected)expected.emplace(Order::Detail::MemberSlot(key),&key);
            std::set<std::uintptr_t> tokens;
            for(const auto& entity:scan.server)
            {
                const auto& id=entity.identity;
                const auto slot=I::Index(id.handle);
                if(id.map!=path.call.request.version.map||id.domain!=P::Domain::Server||
                    !slot||slot>=I::networkSlots||!entity.primary||!entity.token||
                    !tokens.insert(entity.token).second||!servers.emplace(slot,entity).second)return false;
                if(before)
                {
                    const auto it=before->find(slot);
                    if(it==before->end()||it->second.identity.handle!=id.handle||
                        it->second.primary!=entity.primary||it->second.token!=entity.token)return false;
                }
            }
            if(before&&before->size()!=servers.size())return false;
            unsigned matched=0;
            for(const auto& key:scan.members)
            {
                const auto it=expected.find(Order::Detail::MemberSlot(key));
                if(it==expected.end()||!Order::Detail::SameMember(key,*it->second))return false;
                expected.erase(it);
                const auto* actor=std::get_if<Order::Actor>(&key);
                if(!actor)continue;
                const auto handle=actor->partition.identity.handle;
                const auto slot=I::Index(handle);
                if(!slot)return false;
                if(!client||slot>=I::networkSlots)continue;
                // Server membership is an obligation, never a replacement contact.
                const auto found=servers.find(slot);
                I::Word peer=UINT32_MAX,reverse=UINT32_MAX;
                if(found==servers.end()||!client->frame.ServerFor(handle,peer)||
                    peer!=found->second.identity.handle||!client->frame.ClientFor(peer,reverse)||
                    reverse!=handle)return false;
                ++matched;
            }
            return expected.empty()&&matched==servers.size();
        }
    }
    Order::Result Environment::Ordered(P::Gate& gate,const P::Ticket& ticket,R::Kind kind,
        const Order::Observed& observed,const Order::Local& local,const CurrentSource& source,
        const Order::ExitRead* linked)
    {
        auto reject=[](const char* why){Order::Result r;r.reason=why;return r;};
        if(!OnThread()||!gate.OnThread()||selecting_||calls_||restart_)return reject("ordered-owner-inactive");
        const auto id=local.call;
        R::Call call;
        call.player={id.request.version.map,id.player,id.request.domain};
        call.execution={id.invocation,id.command,id.pass};
        call.entrySide=id.entry;call.kind=kind;call.request=id.request;
        const P::Binding binding{{id.request.version.map,id.request.version.pair},id.entry};
        const auto command=ticket;
        P::QueryRead read(gate,command,call.player,call.execution,binding);
        if(!read)return reject("ordered-ticket");
        // Use the normal participant, source lease, scene and fault handling.
        // The callback receives a world result and a synchronous prop reader.
        // It has no filter borrow and no path to publish a native trace.
        Order::Result result;
        if(!linked)
        {
            result=Order::ReplayScene(observed,local,[&](const S::Parts& visit){
                O::Callbacks callbacks;callbacks.parts=visit;
                return Static(gate,command,call,callbacks,source);
            });
        }
        else
        {
            // Keep Select and recursive ordered reads out across both scans,
            // not just the inner static read. QueryRead covers this whole scope.
            struct Hold {unsigned& depth;~Hold(){--depth;}} hold{calls_};
            ++calls_;
            result=Order::Detail::ReplayLinked(observed,local,linked->path,
                [&](const Order::ExitPath& path,const S::LinkedParts& visit){
                const auto client=linked->client;
                const auto scan=linked->scan;
                const auto current=linked->current;
                const auto live=source;
                auto failed=[](const char* why){S::Result r;r.status=S::Status::Stale;r.reason=why;return r;};
                if(!current||!scan||!live)return failed("exit-protection-unavailable");
                if(bool(client)!=(call.player.domain==P::Domain::Client)||
                    (client&&!client->frame.Current(call.player.map,call.player.entityHandle,client->world)))
                    return failed("remote-client-inventory-unavailable");
                const auto authorized=[&]{
                    return gate.Current(command,call.player,call.execution,binding)&&
                        (!client||client->prediction.Current(gate,call.player,call.execution,binding,client->frame,client->world));
                };
                if(!authorized())return failed("remote-client-prediction-unavailable");
                const CurrentSource guarded=[&](const L::Lease& lease){
                    return authorized()&&current()&&authorized()&&live(lease)&&authorized()&&current()&&authorized();
                };
                std::array<S::G::Frame,2> frames;
                if(!CollisionFrames(binding,guarded,frames)||!Order::Detail::SameFrames(frames,path.collision))
                    return failed("exit-frames");
                const auto collect=[&](Servers& servers,const Servers* before){
                    Order::ExitScan values;
                    return Current(binding,guarded)&&scan(path.bounds,values)&&Current(binding,guarded)&&
                        CheckScan(path,values,client,servers,before)&&authorized();
                };
                Servers before,after;
                if(!collect(before,nullptr))return failed("exit-inventory-unavailable");
                O::Callbacks callbacks;callbacks.linked=visit;
                auto parts=Static(gate,command,call,callbacks,guarded);
                if(parts.status==S::Status::PartsVisited&&!collect(after,&before))
                {
                    parts.status=S::Status::Stale;parts.reason="exit-inventory-changed";
                }
                return parts;
            });
        }
        if(!read.Finish())return reject("ordered-revoked");
        return result;
    }
}
