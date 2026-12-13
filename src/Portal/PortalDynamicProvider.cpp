#include "PortalDynamicProvider.h"
#include "PortalNativeEntityIdentity.h"
#include "PortalClientRemoval.h"
#include "PortalStaticGeometryCapture.h"
#include "PortalDynamicPhysicalVolume.h"
#include "PortalStaticNative.h"
#include <cstring>
#include <vector>

namespace PortalDynamicProvider
{
    namespace I=PortalNativeEntityIdentity;namespace C=PortalStaticGeometryCapture;
    namespace
    {
        // A nested enumeration can flush deferred spatial updates even
        // when the outer call has left the tree and is filtering or clipping.
        // Different adapters on this thread can still share those trees.
        enum class Phase { Idle, Query, Traversal, Preparation };
        thread_local Phase active=Phase::Idle;
        struct PhaseScope
        {
            const Phase previous=active;
            explicit PhaseScope(Phase next){active=next;}
            ~PhaseScope(){active=previous;}
        };
        bool Same(S::Version a,S::Version b){return a.map==b.map&&a.pair==b.pair;}
        bool Same(D::G::V a,D::G::V b){return a.x==b.x&&a.y==b.y&&a.z==b.z;}
        bool Same(const C::Prop& a,const C::Prop& b)
        {
            if(a.index!=b.index||a.handleObject!=b.handleObject||a.model!=b.model||a.solid!=b.solid
                ||!Same(a.origin,b.origin)||!Same(a.bounds.mins,b.bounds.mins)||!Same(a.bounds.maxs,b.bounds.maxs))return false;
            for(unsigned i=0;i<3;++i)if(!Same(a.rotation.row[i],b.rotation.row[i]))return false;
            return true;
        }
        bool Supported(R::Kind k)
        {return k>=R::Kind::PlayerBBox&&k<=R::Kind::ListRay;}
        bool ReadCollider(const PortalBsp::IMemoryReader& memory,std::uintptr_t module,P::Domain domain,
            std::uintptr_t token,std::uintptr_t& object,Q::Word& table)
        {
            if(!token||!module)return false;
            // Frozen slot3 leaf: client RVA194d0 -> +21c; server
            // RVA2bff0 -> +180. No inferred server property field offsets.
            const bool client=domain==P::Domain::Client;
            const unsigned offset=client?0x21c:0x180,rva=client?0x194d0:0x2bff0;
            if(token>UINT32_MAX-offset-4||module>UINT32_MAX-rva)return false;
            Q::Word vptr=0,getter=0,after=0,getterAfter=0;
            if(!memory.Read(token,&vptr,4)||!vptr||vptr>UINT32_MAX-16
                ||!memory.Read(vptr+12,&getter,4)||getter!=module+rva
                ||!memory.Read(token+offset,&table,4)||!table
                ||!memory.Read(token,&after,4)||after!=vptr
                ||!memory.Read(vptr+12,&getterAfter,4)||getterAfter!=getter)return false;
            object=token+offset;return true;
        }
        class Backend final:public D::Backend
        {
        public:
            Backend(E::Environment& owner,P::Gate& gate,const P::Ticket& ticket,const R::Call& call,
                const Borrow& borrow,const E::CurrentSource& source,const PortalBsp::IMemoryReader& memory,N::Adapter& native,
                Result& result,PortalStudioDispatch::Guard& dispatch)
                :owner_(owner),gate_(gate),ticket_(ticket),call_(call),borrow_(borrow),source_(source),
                 memory_(*this,memory),
                 native_(native),result_(result),
                 dispatch_(dispatch),binding_{{call.request.version.map,call.request.version.pair},call.entrySide}{}
            bool Initialize(D::Context& context)
            {
                if((borrow_.scope!=Scope::EngineRay&&borrow_.scope!=Scope::ListRay)||!borrow_.current||!borrow_.nativeFailure
                    ||!borrow_.engineModule||!borrow_.entityModule||!borrow_.participant||!Supported(call_.kind)
                    ||(call_.request.domain==P::Domain::Client&&!borrow_.clientList))return Fail("invalid-native-borrow");
                nativeRevision_=native_.Revision();
                if(!BaseCurrent())return Fail("inactive-native-borrow");
                const auto world=I::Read(memory_,call_.request.world.entity,borrow_.entityModule,call_.request.domain);
                if(!world.complete||(world.handle&0xfff)!=0)return Fail("world-identity-unavailable");
                const auto player=call_.player.domain==P::Domain::Client
                    ?I::ResolveClient(memory_,borrow_.clientList,borrow_.entityModule,call_.player.entityHandle)
                    :I::ResolveServer(memory_,borrow_.entityModule,call_.player.entityHandle);
                if(player.status!=I::LookupStatus::Found||player.entity!=borrow_.participant)
                    return Fail("player-identity-unavailable");
                worldHandle_=world.handle;worldTable_=world.primary;playerTable_=player.primary;
                if(call_.request.domain==P::Domain::Client
                    &&!removals_.Open(memory_,borrow_.entityModule,borrow_.clientList))
                    return LostLifetime("client-removal-list-unavailable");
                if(!Current(call_.request.version)||!owner_.CollisionFrames(binding_,source_,context.collision))return Fail("inactive-entry");
                context.version=call_.request.version;limit_=context.entityLimit;
                if(!native_.FilterType(borrow_.filter,result_.type))return Fail(native_.Reason());
                if(!Current(context.version))return Fail("invalidated-during-filter-type");
                result_.filterKnown=true;call_.request.type=result_.type;return true;
            }
            const S::Request& Request()const{return call_.request;}
            const char* Problem()const{return problem_;}
            bool Current(S::Version version)const override
            {
                return Validate(version,nullptr)==D::Validity::Current;
            }
            bool Current(const D::Entity& entity)const override
            {
                return Check(call_.request.version,entity)==D::Validity::Current;
            }
            D::Validity Check(S::Version version,const D::Entity& entity)const override
            {
                if(!entity.token||entity.identity.map!=call_.player.map||entity.identity.domain!=call_.player.domain
                    ||entity.identity.handle==UINT32_MAX)return D::Validity::StaleEntity;
                return Validate(version,&entity);
            }
            S::Result Static(const S::Request& request)override
            {
                R::Call call=call_;call.request=request;
                PortalStaticQueryOwner::Callbacks callbacks;
                callbacks.current=[&]{return Current(request.version);};
                callbacks.prop=[&](const S::Item& item,Q::Word mask){return Prop(item,mask);};
                result_.staticQuery=owner_.Static(gate_,ticket_,call,callbacks,source_);result_.staticKnown=true;
                return result_.staticQuery;
            }
            D::Enumeration Enumerate(unsigned side,P::Domain domain,const PortalStaticGeometry::Box& box,const D::Visitor& visitor)override
            {
                if(side>1||domain!=call_.request.domain||!visitor)return D::Enumeration::Unavailable;
                const bool clientExit=side==1&&domain==P::Domain::Client;
                const Q::Vec low{float(box.mins.x),float(box.mins.y),float(box.mins.z)},high{float(box.maxs.x),float(box.maxs.y),float(box.maxs.z)};
                // Compare the same padded exit bounds. No server object is ever
                // offered to the client filter, transform, or collision path.
                if(clientExit&&(!Current(call_.request.version)||!RequireServerMembers(low,high)))
                    return D::Enumeration::Unavailable;
                if(!Collect(low,high,false,clientExit?"remote-client-inventory-limit":"partition-limit"))
                    return D::Enumeration::Unavailable;
                // Check the entire exit set before invoking even the first
                // filter. An early allsolid must not hide a missing member.
                if(clientExit)
                {
                    if(!ServerCurrent())return D::Enumeration::Unavailable;
                    for(const auto& e:batch_)
                    {
                        if(e.token==call_.request.world.entity)continue;
                        if(!ClientCurrent({e.identity.handle,e.token,e.primary})||!ObserveClient(e))
                            return D::Enumeration::Unavailable;
                    }
                    if(result_.inventory.required!=result_.inventory.matched)
                    {Fail("remote-client-inventory-incomplete");return D::Enumeration::Unavailable;}
                }
                // Query re-resolves each full identity before using it.
                // No filter, clipping, or arbitrary visitor under the tree lock.
                side_=side;bool stopped=false;
                for(const auto& entity:batch_)
                {
                    if(entity.token==call_.request.world.entity)continue;
                    if(!visitor(entity)){stopped=true;break;}
                }
                side_=UINT32_MAX;
                return stopped?D::Enumeration::Stopped:D::Enumeration::Complete;
            }
            S::Filter Filter(const D::Entity& entity,Q::Word mask)override
            {
                if(mask!=call_.request.mask)return S::Filter::Unavailable;
                // The query deduplicates per side before invoking Filter.
                // Even a denial depends on the lifetime of this entity.
                if(!side_&&removals_.Active())entrance_.push_back(entity);
                if(!Current(entity))return S::Filter::Unavailable;
                const auto result=native_.ShouldHit(borrow_.filter,reinterpret_cast<void*>(entity.token),mask);
                if(result==S::Filter::Unavailable)Fail(native_.Reason());
                // Query owns the post-filter Check, including Deny. No host
                // operation may intervene between ShouldHit and that check.
                return result;
            }
            bool Clip(const D::Entity& entity,const Q::Ray& ray,Q::Word mask,const D::G::Pose& pose,D::Hit& output)override
            {
                if(mask!=call_.request.mask||!Current(entity)||side_>1)return false;
                std::uintptr_t object=0;Q::Word table=0;
                if(!Collideable(entity,object,table))return Fail("collideable-unavailable");
                D::Hit candidate;
                PortalDynamicNative::BrushValues brush{
                    [&](unsigned index,const D::G::Pose& composed,const Q::Ray& input,Q::Word contents,PortalBrushModelQuery::Result& result){
                        if(contents!=mask||std::memcmp(&input,&ray,sizeof(ray))||!Current(entity))return false;
                        const auto status=owner_.Brush(binding_,source_,memory_,borrow_.engineModule,index,composed,input,contents,result);
                        return status==PortalBrushModelCache::Status::Ready&&Current(entity);},[&]{return Current(entity);}};
                N::StudioValues studio;N::StudioObservation observed;
                if(side_&&N::PhysicalVolumeNeedsValues(ray))
                {
                    studio.observation=&observed;
                    studio.legacyCurrent=[&]{
                        if(!studioTicket_.resource)
                        {
                            if(!Current(entity))return false;
                            const auto ticket=owner_.AcquireStudioRead(binding_,source_);
                            if(!ticket.resource)return false;
                            if(borrow_.studioModules.engine!=borrow_.engineModule
                                ||!dispatch_.Open(borrow_.studioModules))return Fail("studio-dispatch-unavailable");
                            studioTicket_=ticket;
                        }
                        return studioTicket_.resource&&Current(entity);
                    };
                    studio.query=[&](std::uint16_t handle,const D::G::Pose& composed,const Q::Ray& input,
                        Q::Word contents,PortalStudioGeometry::Hit& result)
                    {
                        if(!studioTicket_.resource||contents!=mask||std::memcmp(&ray,&input,sizeof(ray))||!Current(entity))return false;
                        const PortalStudioGeometry::Key key{{entity.identity.map,entity.identity.handle,entity.identity.domain},handle};
                        const auto status=owner_.StudioQuery(binding_,source_,key,[&](const PortalStudioGeometry::Key&){
                            return Current(entity);},composed,input,contents,result);
                        if(status==PortalStudioGeometry::Status::Pending)return Fail("studio-geometry-pending");
                        return status==PortalStudioGeometry::Status::Ready&&Current(entity);
                    };
                }
                const bool complete=side_?native_.ClipTransformed(ray,mask,reinterpret_cast<void*>(object),pose,candidate,borrow_.engineModule,&memory_,brush,studio)
                    :native_.Clip(ray,mask,reinterpret_cast<void*>(object),candidate);
                if(!complete)return Fail(native_.Reason());
                std::uintptr_t after=0;Q::Word tableAfter=0;
                if(!Current(entity)||!Collideable(entity,after,tableAfter)||after!=object||tableAfter!=table)
                    return Fail("collideable-invalidated-during-clip");
                if(candidate.trace.fraction<1||candidate.trace.startsolid||candidate.trace.allsolid)
                {
                    // Client SetTraceEntity may return an interface pointer that
                    // differs from IHandleEntity. Verify its OWN full identity;
                    // never invent attribution by replacing it with the token.
                    const auto hit=I::Read(memory_,candidate.trace.entity,borrow_.entityModule,call_.request.domain);
                    if(!hit.complete||hit.handle!=entity.identity.handle||!Current(entity))return Fail("native-hit-identity-unavailable");
                }
                // Bounded by the query's entity limit. Keep misses and header
                // culls too, until the enclosing enumeration has returned.
                if(observed.studio!=0xffff)studioChecks_.push_back({entity,observed});
                output=std::move(candidate);return true;
            }
            bool FinalInventory()
            {
                if(!inventory_)return CheckRemovalList();
                if(!Recheck(true)||!Recheck(false)||!ServerCurrent())return false;
                for(const auto& m:members_)
                {
                    if(!ClientCurrent({m.client,m.clientToken,m.clientTable}))return false;
                }
                if(!Qualified()||!CheckRemovalList())return false;
                result_.inventory.complete=true;return true;
            }
            bool ResultCurrent()const{return LocalCurrent();}
            bool FinalStudioCheck()const
            {
                for(const auto& check:studioChecks_)
                {
                    const auto& entity=check.entity;
                    std::uintptr_t object=0,after=0;Q::Word table=0,again=0;
                    if(!Current(entity)||!Collideable(entity,object,table)||table!=check.state.table
                        ||!native_.StudioModelCurrent(reinterpret_cast<void*>(object),reinterpret_cast<void*>(entity.token),
                            check.state.studio,&check.state)
                        ||!Current(entity)||!Collideable(entity,after,again)||object!=after||table!=again)return false;
                }
                return true;
            }
        private:
            unsigned limit_=0;
            using Word=Q::Word;
            struct Member
            {
                Word server=UINT32_MAX,client=UINT32_MAX;
                // Equality stamps only. Resolve again before use.
                std::uintptr_t serverToken=0,clientToken=0;
                Word serverTable=0,clientTable=0;
                bool serverSeen=false,clientSeen=false;
            };
            bool inventory_=false;
            PortalClientRemoval::Window removals_;
            std::vector<D::Entity> entrance_,batch_;
            bool LostLifetime(const char* reason)const
            {
                // Losing command permission can stop a guarded read. That
                // alone says nothing about the next command's publication.
                if(!CommandCurrent()||(inventory_&&!DeliveryCurrent()))return Fail("remote-client-inventory-stale");
                const auto& f=borrow_.exit.frame;
                if(f.Current(call_.player.map,call_.player.entityHandle,worldHandle_))f.Revoke();
                return Fail(reason);
            }
            bool CheckRemovalList()const
            {
                if(!removals_.Active())return true;
                if(!Current(call_.request.version))return false;
                for(const auto& e:entrance_)if(!ClientCurrent({e.identity.handle,e.token,e.primary}))return false;
                if(!removals_.Unchanged(memory_))return LostLifetime("client-removal-list-changed");
                return Qualified();
            }
            std::uint64_t nativeRevision_=0,serverRevision_=0;
            I::Lookup serverPlayer_,serverWorld_;
            Q::Vec low_{},high_{};
            std::vector<Member> members_;
            bool PredictionCurrent()const
            {
                const auto& exit=borrow_.exit;
                return exit.prediction.Current(gate_,call_.player,call_.execution,binding_,exit.frame,worldHandle_);
            }
            bool DeliveryCurrent()const
            {
                const auto& exit=borrow_.exit;
                return PredictionCurrent()
                    &&exit.server&&native_.PairedWith(*exit.server,borrow_.engineModule)
                    &&native_.Revision()==nativeRevision_&&exit.server->Revision()==serverRevision_;
            }
            // A lookup involves several reads, including pointer follows.
            // Cut off the next one after observed cancellation. This cannot
            // interrupt an in-flight read or substitute for writer exclusion.
            class BorrowReader final:public PortalBsp::IMemoryReader
            {
                const Backend& backend_;
                const PortalBsp::IMemoryReader& raw_;
                const bool watchFrame_;
                bool Current()const
                {
                    // Never call a host callback under traversal. A binding
                    // may be cancelled before any visible entity change.
                    if(!backend_.CommandCurrent())return false;
                    if(backend_.inventory_)return backend_.DeliveryCurrent();
                    return !watchFrame_||bool(backend_.borrow_.exit.frame);
                }
            public:
                BorrowReader(const Backend& backend,const PortalBsp::IMemoryReader& raw)
                    :backend_(backend),raw_(raw),watchFrame_(backend.call_.player.domain==P::Domain::Client
                        &&backend.borrow_.exit.frame){}
                bool Read(std::uintptr_t address,void* out,std::size_t size)const override
                {
                    return Current()&&raw_.Read(address,out,size)&&Current();
                }
                bool IsReadableRange(std::uintptr_t address,std::size_t size)const override
                {
                    return Current()&&raw_.IsReadableRange(address,size)&&Current();
                }
            };
            static bool ServerMatches(const PortalBsp::IMemoryReader& memory,std::uintptr_t module,
                Word handle,std::uintptr_t token,Word table)
            {
                const auto found=I::ResolveServer(memory,module,handle);
                return found.status==I::LookupStatus::Found&&found.entity==token&&found.primary==table;
            }
            bool ServerCurrent()const
            {
                const auto module=borrow_.exit.serverModule;
                if(!ServerMatches(memory_,module,serverPlayer_.handle,serverPlayer_.entity,serverPlayer_.primary)
                    ||!ServerMatches(memory_,module,serverWorld_.handle,serverWorld_.entity,serverWorld_.primary))return false;
                for(const auto& m:members_)
                    if(m.serverToken&&!ServerMatches(memory_,module,m.server,m.serverToken,m.serverTable))return false;
                return DeliveryCurrent();
            }
            bool Collect(const Q::Vec& low,const Q::Vec& high,bool server,const char* limitReason)
            {
                const auto& exit=borrow_.exit;
                auto& adapter=server?*exit.server:native_;
                const auto domain=server?P::Domain::Server:call_.player.domain;
                const auto module=server?exit.serverModule:borrow_.entityModule;
                const auto world=server?serverWorld_.entity:call_.request.world.entity;
                const auto worldHandle=server?serverWorld_.handle:worldHandle_;
                const auto worldTable=server?serverWorld_.primary:worldTable_;
                // All scans, including the final membership checks, validate
                // the full context after reserving storage and before entry.
                batch_.clear();batch_.reserve(limit_);
                if(!Current(call_.request.version))return false;
                // Only read local guards and identity fields here.
                // Source/borrow calls can re-enter the host. Neither
                // the tree lock nor these stamps pin the underlying entities.
                const auto capture=[&](std::uintptr_t token){
                    if(batch_.size()>=limit_)return Fail(limitReason);
                    if(!LocalCurrent())return false;
                    if(removals_.Active()&&!removals_.Stable(memory_))
                        return LostLifetime("client-removal-list-changed");
                    const auto id=I::Read(memory_,token,module,domain);
                    if(!id.complete)return Fail(server?"remote-server-identity-unavailable":"enumerated-entity-unavailable");
                    if(token==world&&(id.handle!=worldHandle||id.primary!=worldTable))return false;
                    const D::Entity entity{{call_.player.map,id.handle,domain},token,id.primary};
                    if(call_.player.domain==P::Domain::Client)
                    {
                        // A server witness is never a client binding.
                        if(ClientBindings(server?nullptr:&entity)!=D::Validity::Current)return false;
                    }
                    else if(!ServerActorsCurrent())return false;
                    if(domain==P::Domain::Server&&!ServerMatches(memory_,module,id.handle,token,id.primary))return false;
                    if(!LocalCurrent())return false;
                    batch_.push_back(entity);
                    return true;
                };
                D::Enumeration status;
                {
                    PhaseScope traversal(Phase::Traversal);
                    status=adapter.Enumerate(low,high,capture);
                }
                if(adapter.Faulted())
                {
                    result_.restartRequired=true;
                    return Fail(server?"remote-server-enumeration-fault":adapter.Reason());
                }
                // No prefixes on exceptions, adapter failure or capacity stop.
                return status==D::Enumeration::Complete&&Current(call_.request.version);
            }
            bool RequireServerMembers(const Q::Vec& low,const Q::Vec& high)
            {
                const auto& exit=borrow_.exit;
                if(!exit.server||!exit.serverModule||exit.serverModule==borrow_.entityModule
                    ||!exit.frame.Current(call_.player.map,call_.player.entityHandle,worldHandle_))
                    return Fail("remote-client-inventory-unavailable");
                if(!PredictionCurrent())return Fail("remote-client-prediction-unavailable");
                if(!native_.PairedWith(*exit.server,borrow_.engineModule))return Fail("remote-client-inventory-unavailable");
                inventory_=true;
                low_=low;high_=high;
                serverRevision_=exit.server->Revision();
                result_.inventory.update=exit.frame.Update();
                serverPlayer_=I::ResolveServer(memory_,exit.serverModule,exit.frame.ServerPlayer());
                serverWorld_=I::ResolveServer(memory_,exit.serverModule,exit.frame.ServerWorld());
                if(serverWorld_.status!=I::LookupStatus::Found||serverPlayer_.status!=I::LookupStatus::Found)
                    return Fail("remote-client-binding-stale");
                if(!Collect(low,high,true,"remote-server-inventory-limit"))return Fail("remote-server-inventory-incomplete");
                for(const auto& e:batch_)
                {
                    if(e.token==serverWorld_.entity)continue;
                    const Word handle=e.identity.handle;
                    Word client=UINT32_MAX;
                    if(!exit.frame.ClientFor(handle,client))return Fail("remote-client-member-not-delivered");
                    bool duplicate=false;
                    for(const auto& m:members_)
                    {
                        if(m.server==handle&&m.serverToken==e.token&&m.serverTable==e.primary){duplicate=true;break;}
                        if(m.server==handle||m.serverToken==e.token)return Fail("remote-server-member-replaced");
                    }
                    if(duplicate)continue;
                    members_.push_back({handle,client,e.token,0,e.primary});++result_.inventory.required;
                }
                return ServerCurrent()||Fail("remote-server-identity-unavailable");
            }
            bool Recheck(bool server)
            {
                // Repeat membership, never filters or narrow phase. A live
                // slot alone cannot prove that an entity is still in bounds.
                if(!Collect(low_,high_,server,server?"remote-server-inventory-limit":"remote-client-inventory-limit"))return false;
                const auto world=server?serverWorld_.entity:call_.request.world.entity;
                unsigned found=0;
                for(const auto& e:batch_)
                {
                    if(e.token==world)continue;
                    bool matched=false;
                    for(auto& m:members_)
                    {
                        if((server?m.server:m.client)!=e.identity.handle)continue;
                        if((server?m.serverToken:m.clientToken)!=e.token||(server?m.serverTable:m.clientTable)!=e.primary)return false;
                        auto& seen=server?m.serverSeen:m.clientSeen;
                        if(!seen){seen=true;++found;}
                        matched=true;break;
                    }
                    if(!matched)return false;
                }
                return found==(server?result_.inventory.required:result_.inventory.matched+result_.inventory.localOnly);
            }
            bool ObserveClient(const D::Entity& entity)
            {
                const Word h=entity.identity.handle;
                for(auto& m:members_)
                {
                    if(m.client!=h)
                    {
                        if(m.clientToken==entity.token)return Fail("remote-client-member-replaced");
                        continue;
                    }
                    if(m.clientToken&&(m.clientToken!=entity.token||m.clientTable!=entity.primary))
                        return Fail("remote-client-member-replaced");
                    if(!m.clientToken){m.clientToken=entity.token;m.clientTable=entity.primary;++result_.inventory.matched;}
                    return true;
                }
                // A predicted client-only solid must still be filtered and
                // clipped locally. It cannot satisfy a missing network slot.
                if(PortalClientInventory::Index(h)<PortalClientInventory::networkSlots)
                    return Fail("remote-client-unmatched-network-member");
                members_.push_back({UINT32_MAX,h,0,entity.token,0,entity.primary});
                ++result_.inventory.localOnly;return true;
            }
            bool Fail(const char* why)const{if(!problem_)problem_=why;return false;}
            bool Qualified()const
            {
                // Every consumed studio value affects the decision, including
                // an early miss later followed by a hit on another entity.
                if(studioTicket_.resource)
                {
                    if(inventory_&&!DeliveryCurrent())return false;
                    try
                    {
                        if(!owner_.StudioResourcesCurrent(studioTicket_,source_)||!dispatch_.Current()
                            ||!owner_.StudioResourcesCurrent(studioTicket_,source_))return false;
                    }
                    catch(...){return false;}
                }
                // Check delivery again after any source callback.
                return LocalCurrent();
            }
            bool CommandCurrent()const
            {
                return gate_.Current(ticket_,call_.player,call_.execution,binding_);
            }
            bool LocalCurrent()const
            {
                if(inventory_&&!DeliveryCurrent())return false;
                const auto bound=owner_.Bound().query;
                return !native_.Faulted()&&native_.Revision()==nativeRevision_&&!owner_.RestartRequired()&&bound.entrySide==binding_.entrySide
                    &&bound.version.map==binding_.version.map&&bound.version.pair==binding_.version.pair
                    &&CommandCurrent();
            }
            bool BaseCurrent()const
            {
                auto ready=[&]{return CommandCurrent()&&!native_.Faulted()&&!owner_.RestartRequired()
                    &&call_.player.map==call_.request.version.map&&call_.request.world.map==call_.player.map
                    &&call_.request.domain==call_.player.domain&&call_.request.world.domain==call_.player.domain
                    &&(call_.player.domain==P::Domain::Client||call_.player.domain==P::Domain::Server)
                    &&owner_.Current(binding_,source_)&&Qualified();};
                if(!ready())return false;
                try{return borrow_.current&&borrow_.current()&&ready();}catch(...){return false;}
            }
            D::Validity Clients(const I::ClientBinding* bindings,unsigned count)const
            {
                const auto result=I::CheckClients(memory_,borrow_.clientList,borrow_.entityModule,removals_,bindings,count);
                if(result.status==I::ClientStatus::Current)return D::Validity::Current;
                if(result.status==I::ClientStatus::QueueChanged)LostLifetime("client-removal-list-changed");
                if(result.status==I::ClientStatus::LifetimeUnavailable)
                {
                    if(PortalClientInventory::Index(bindings[result.index].handle)<PortalClientInventory::networkSlots)
                        LostLifetime("client-network-lifetime-unavailable");
                    else Fail("client-local-lifetime-unavailable");
                }
                return result.index==2?D::Validity::StaleEntity:D::Validity::StaleContext;
            }
            bool ClientCurrent(I::ClientBinding member)const
            {
                return Clients(&member,1)==D::Validity::Current;
            }
            D::Validity ClientBindings(const D::Entity* subject)const
            {
                I::ClientBinding bindings[3]{{call_.player.entityHandle,borrow_.participant,playerTable_},
                    {worldHandle_,call_.request.world.entity,worldTable_}};
                if(subject)bindings[2]={subject->identity.handle,subject->token,subject->primary};
                return Clients(bindings,subject?3:2);
            }
            bool ServerActorsCurrent()const
            {
                return ServerMatches(memory_,borrow_.entityModule,call_.player.entityHandle,borrow_.participant,playerTable_)
                    &&ServerMatches(memory_,borrow_.entityModule,worldHandle_,call_.request.world.entity,worldTable_);
            }
            D::Validity Validate(S::Version version,const D::Entity* subject)const
            {
                using V=D::Validity;
                if(!Same(version,call_.request.version)||!BaseCurrent())return V::StaleContext;
                if(call_.request.domain==P::Domain::Client)
                {
                    const auto valid=ClientBindings(subject);
                    if(valid!=V::Current)return valid;
                }
                else
                {
                    if(!ServerActorsCurrent())return V::StaleContext;
                    if(subject)
                    {
                        if(!Qualified())return V::StaleContext;
                        if(!ServerMatches(memory_,borrow_.entityModule,subject->identity.handle,subject->token,subject->primary))
                            return V::StaleEntity;
                    }
                }
                return Qualified()?V::Current:V::StaleContext;
            }
            bool Collideable(const D::Entity& entity,std::uintptr_t& object,Q::Word& table)const
            {
                return ReadCollider(memory_,borrow_.entityModule,entity.identity.domain,entity.token,object,table)&&Current(entity);
            }
            S::Filter Prop(const S::Item& item,Q::Word mask)
            {
                if(item.kind!=S::Kind::Prop||mask!=call_.request.mask||!Current(call_.request.version))return S::Filter::Unavailable;
                const auto before=C::CaptureProp(memory_,borrow_.engineModule,item.sourceIndex);
                if(!before.complete||!Current(call_.request.version)){Fail("prop-borrow-unavailable");return S::Filter::Unavailable;}
                ++result_.propFilters;
                const auto result=native_.ShouldHit(borrow_.filter,reinterpret_cast<void*>(before.value.handleObject),mask);
                if(result==S::Filter::Unavailable)Fail(native_.Reason());
                if(!Current(call_.request.version))return S::Filter::Unavailable;
                const auto after=C::CaptureProp(memory_,borrow_.engineModule,item.sourceIndex);
                if(!after.complete||!Same(before.value,after.value)||!Current(call_.request.version))
                {Fail("prop-invalidated-during-filter");return S::Filter::Unavailable;}
                return result;
            }
            E::Environment& owner_;P::Gate& gate_;P::Ticket ticket_;R::Call call_;Borrow borrow_;
            const E::CurrentSource& source_;BorrowReader memory_;
            N::Adapter& native_;Result& result_;
            PortalStudioDispatch::Guard& dispatch_;
            P::Binding binding_;Q::Word worldHandle_=UINT32_MAX;unsigned side_=UINT32_MAX;
            Word worldTable_=0,playerTable_=0;
            E::StudioTicket studioTicket_;
            struct StudioCheck {D::Entity entity;N::StudioObservation state;};
            std::vector<StudioCheck> studioChecks_;
            mutable const char* problem_=nullptr;
        };
    }
    E::SG::Report PrepareStudio(E::Environment& owner,const P::Binding& binding,const E::CurrentSource& source,
        const StudioPreparation& setup,const PortalBsp::IMemoryReader& memory,N::Adapter& native,
        PortalStaticNative::Extractor& extractor,const E::SG::Persist& persist)
    {
        using Status=E::SG::Status;
        if(active!=Phase::Idle)return {Status::Busy,"provider-reentry"};
        PhaseScope preparing(Phase::Preparation);
        const auto host=setup.modules;
        auto fault=[&]{
            if(!owner.RestartRequired())owner.ReportNativeFailure();
            return E::SG::Report{Status::NativeFailure,"studio-preparation-native-fault"};
        };
        if(native.Faulted()||owner.RestartRequired())return fault();
        if(!owner.HasStudioWork())return {};
        const auto ticket=owner.AcquireStudioRead(binding,source);
        auto* cache=native.PreparationCache(host.engine,host.cache);
        PortalStudioDispatch::Guard dispatch;
        // No entity pointer escapes validation. Each check performs a
        // fresh lookup with the original serial, including after EndLock and
        // Release, and checks the collider again after its native getters.
        auto current=[&](const E::SG::Key& k){
            if(k.entity.domain!=P::Domain::Server||k.entity.map!=binding.version.map
                ||!setup.serverModule||!ticket.resource||!owner.StudioResourcesCurrent(ticket,source)
                ||host.collision!=extractor.api||host.physics!=extractor.base)return false;
            if(!dispatch.Engine()&&!dispatch.Open(host))return false;
            if(!dispatch.Current()||native.PreparationCache(host.engine,host.cache)!=cache)return false;
            const auto id=k.entity.entityHandle;
            auto lookup=[&]{return I::ResolveServer(memory,setup.serverModule,id);};
            const auto before=lookup();
            if(before.status!=I::LookupStatus::Found||!before.entity)return false;
            std::uintptr_t object=0,again=0;Q::Word table=0,afterTable=0;
            if(!ReadCollider(memory,setup.serverModule,k.entity.domain,before.entity,object,table)
                ||!native.StudioModelCurrent(reinterpret_cast<void*>(object),reinterpret_cast<void*>(before.entity),k.studio)
                ||!owner.StudioResourcesCurrent(ticket,source)||!dispatch.Current())return false;
            const auto after=lookup();
            return after.status==I::LookupStatus::Found&&after.entity==before.entity
                &&ReadCollider(memory,setup.serverModule,k.entity.domain,after.entity,again,afterTable)
                &&again==object&&table==afterTable&&native.PreparationCache(host.engine,host.cache)==cache;
        };
        const auto result=owner.PrepareStudio(binding,source,current,cache,extractor,persist);
        if(!dispatch.Close()||native.Faulted()||owner.RestartRequired())return fault();
        return result;
    }
    Result Query(E::Environment& owner,P::Gate& gate,const P::Ticket& ticket,const R::Call& call,const Borrow& borrow,
        const E::CurrentSource& source,const PortalBsp::IMemoryReader& memory,N::Adapter& native)
    {
        Result result;
        if(active!=Phase::Idle)
        {
            result.detail=active==Phase::Traversal?"partition-traversal-reentry":"provider-reentry";
            return result;
        }
        PhaseScope querying(Phase::Query);
        if(!gate.OnThread()){result.detail="inactive-native-borrow";return result;}
        P::QueryRead read(gate,ticket,call.player,call.execution,
            {{call.request.version.map,call.request.version.pair},call.entrySide});
        const bool alreadyRestart=owner.RestartRequired();
        PortalStudioDispatch::Guard dispatch;
        bool dispatchFault=false;
        // Even when a previous native failure revoked this ticket, keep
        // reporting restart and ownership without repeating the notification.
        if(!read)result.detail="inactive-native-borrow";
        else if(borrow.filter&&borrow.filterUse!=FilterUse::Independent)
        {
            // The type getter is a callback too. Reject before initializing
            // the backend, enumerating, or reading any original filter state.
            result.detail=result.query.reason=result.staticQuery.reason="original-filter-decisions-unavailable";
        }
        else try
        {
            // All borrowed state is confined to this stack call. Capture the
            // original mask/ray before invoking any external callback.
            Backend backend(owner,gate,ticket,call,borrow,source,memory,native,result,dispatch);D::Context context;
            if(backend.Initialize(context))result.query=D::Query(context,backend.Request(),backend);
            if(result.query.status==D::Status::CompleteValue&&!backend.FinalStudioCheck())
            {
                result.query={};result.query.status=D::Status::Stale;
                result.query.reason="studio-changed-after-clip";
            }
            if(result.query.status==D::Status::CompleteValue&&!backend.FinalInventory())
            {
                result.query={};result.query.status=D::Status::Stale;
                result.query.reason="remote-client-inventory-stale";
            }
            dispatchFault=!dispatch.Close();
            if(result.query.status==D::Status::CompleteValue&&!backend.ResultCurrent())
            {
                const bool paired=result.inventory.complete;
                result.inventory.complete=false;
                result.query={};result.query.status=D::Status::Stale;
                result.query.reason=paired?"remote-client-inventory-stale":"participant-invalidated";
            }
            result.detail=backend.Problem()?backend.Problem():result.query.reason;
        }
        catch(...)
        {
            result.query={};result.inventory.complete=false;result.detail="provider-callback-exception";
            dispatchFault=!dispatch.Close()||dispatchFault;
        }
        if(dispatchFault||native.Faulted()||owner.RestartRequired()||result.restartRequired)
        {
            result.inventory.complete=false;
            result.restartRequired=true;result.query.status=D::Status::Unavailable;
            if(native.Faulted())result.detail=native.Reason();
            if(dispatchFault)result.detail="studio-dispatch-fault";
            if(!alreadyRestart&&owner.ReportNativeFailure()!=PortalLocalEnvironment::Status::WrongThread)
            {
                gate.Revoke();
                try{if(borrow.nativeFailure)borrow.nativeFailure();}catch(...){}
            }
        }
        result.studioReferenceHeld=native.StudioReferenceHeld();result.studioLockHeld=native.StudioLockHeld();
        result.studioOwnershipUncertain=native.StudioOwnershipUncertain();
        // Last operation on borrowed state. The writer may proceed once
        // Finish releases this reader, even when cancellation won the race.
        if(!read.Finish()&&result.query.status==D::Status::CompleteValue)
        {
            result.inventory.complete=false;
            result.query={};result.query.status=D::Status::Stale;
            result.detail=result.query.reason="participant-invalidated";
        }
        return result;
    }
}
