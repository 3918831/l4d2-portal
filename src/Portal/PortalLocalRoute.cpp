#include "PortalLocalRoute.h"

namespace PortalLocalRoute
{
    namespace
    {
        constexpr W spawned=5,full=6;
        std::uint64_t NextGeneration()
        {
            // Owner replacement, identical map loads and identical slot
            // numbers must never issue the same key in this module lifetime.
            static std::atomic<std::uint64_t> sequence{0};
            auto prior=sequence.load();
            while(prior!=UINT64_MAX)
                if(sequence.compare_exchange_weak(prior,prior+1))return prior+1;
            return 0;
        }

        // No lock is held across host reads. Test revocation on both sides
        // of Current as well as on both sides of each memory access.
        class Guard final:public Memory
        {
            const Memory& source_;
            const Current& scope_;
            const Current& live_;
        public:
            Guard(const Memory& source,const Current& scope,const Current& live)
                :source_(source),scope_(scope),live_(live){}
            bool Ready()const{return live_()&&scope_()&&live_();}
            bool IsReadableRange(std::uintptr_t a,std::size_t n)const override
            {
                return Ready()&&source_.IsReadableRange(a,n)&&Ready();
            }
            bool Read(std::uintptr_t a,void* p,std::size_t n)const override
            {
                return Ready()&&source_.Read(a,p,n)&&Ready();
            }
        };

        bool Get(const Memory& m,std::uintptr_t a,W& v)
        {
            return a&&a<=UINT32_MAX-sizeof(v)&&m.Read(a,&v,sizeof(v));
        }
        struct State
        {
            W stage,spawn,capacity,slot,tick,delta;
            bool Same(const State& b)const
            {
                return stage==b.stage&&spawn==b.spawn&&capacity==b.capacity
                    &&slot==b.slot&&tick==b.tick&&delta==b.delta;
            }
        };

        bool Primary(const Memory& m,Client c,State& out)
        {
            const auto e=c.engine,p=c.state;
            W w;
            // GetBaseLocalClient = split player[0] + 8. GetLocalPlayer()
            // follows the current split context and returns an entity index.
            // The view entity can be overridden and is deliberately unused.
            return c.map&&c.path==L::Path::LocalPrimary&&e&&e<=UINT32_MAX-0x6afb6c
                &&p>8&&p<=UINT32_MAX-0x15c
                &&Get(m,e+0x4268ec,w)&&w&&w==p-8
                &&Get(m,e+0x6afb68,w)&&!w
                &&Get(m,p,w)&&w==e+0x36a8a4
                &&Get(m,w+0x3c,w)&&w==e+0x93140
                &&Get(m,p+8,w)&&w==e+0x36a814
                &&Get(m,w+0x5c,w)&&w==e+0x1ebcb0
                &&Get(m,p+0xdc,w)&&w==0
                &&Get(m,p+0x158,out.capacity)&&out.capacity&&out.capacity<=32
                &&Get(m,p+0xd8,out.slot)&&out.slot<out.capacity
                &&Get(m,p+0x78,out.spawn)&&out.spawn&&out.spawn<=INT32_MAX
                &&Get(m,p+0x68,out.stage)&&(out.stage==spawned||out.stage==full)
                &&Get(m,p+0xc4,out.tick)&&Get(m,p+0xcc,out.delta);
        }

        bool Recipient(const Memory& m,std::uintptr_t engine,W spawn,W capacity,W slot,
            bool sending,W& recipient)
        {
            if(!engine||engine>UINT32_MAX-0x645680||slot>=capacity||capacity>32)return false;
            const auto sv=engine+0x645558;
            W v,count,clients;
            return Get(m,sv+0x104,v)&&v==capacity&&Get(m,sv+0x108,v)&&v==spawn
                &&Get(m,sv+0x120,count)&&slot<count&&count<=capacity
                &&Get(m,sv+0x114,clients)&&clients&&clients<=UINT32_MAX-count*4
                &&Get(m,clients+slot*4,recipient)&&recipient&&recipient<=UINT32_MAX-0xf0
                &&Get(m,recipient+0x30,v)&&v==slot&&Get(m,recipient+0x34,v)&&v==slot+1
                &&Get(m,recipient+0xec,v)&&(v==full||(!sending&&v==spawned));
        }
    }

    std::shared_ptr<Link> Owner::Start()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if(current_)current_->Close();
        current_.reset();
        if(owner_!=std::this_thread::get_id())return {};
        const auto generation=NextGeneration();
        if(!generation)return {};
        try{current_.reset(new Link(generation));}
        catch(...){return {};}
        return current_;
    }
    void Owner::Stop()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if(current_)current_->Close();
        current_.reset();
    }
    void Link::Close()
    {
        // During Binding, only the binding thread can touch the unpublished
        // ledger. A failed compare/exchange prevents it escaping afterwards.
        if(phase_.exchange(Phase::Closed)==Phase::Live)book_->Invalidate();
    }
    bool Link::Reject(){Close();return false;}

    void Link::Invalidate()
    {
        InvalidateThrough(0);
    }

    void Link::InvalidateThrough(W through)
    {
        std::lock_guard<std::mutex> lock(packetMutex_);
        InvalidateLocked(through);
    }

    void Link::InvalidateLocked(W through)
    {
        activePacket_=0;
        if(!Live()||revision_.fetch_add(1)==UINT64_MAX){Close();return;}
        book_->Invalidate(through);
    }

    bool Link::Bind(const Memory& m,Client c,const Current& scope)
    {
        Phase expected=Phase::Starting;
        if(owner_!=std::this_thread::get_id()||!phase_.compare_exchange_strong(expected,Phase::Binding))
            return Reject();
        try
        {
            const Current live=[this]{return phase_.load()==Phase::Binding;};
            Guard read(m,scope,live);
            State a,b;
            W recipient,again;
            if(!Primary(read,c,a)||a.stage!=spawned||a.delta!=UINT32_MAX
                ||!Recipient(read,c.engine,a.spawn,a.capacity,a.slot,false,recipient)
                ||!Primary(read,c,b)||!a.Same(b)
                ||!Recipient(read,c.engine,b.spawn,b.capacity,b.slot,false,again)||again!=recipient
                ||!read.Ready())return Reject();
            endpoint_={c.map,generation_,a.slot,c.path};
            engine_=D::Instance(W(c.engine));client_=D::Instance(W(c.state));recipient_=D::Instance(recipient);
            spawn_=a.spawn;capacity_=a.capacity;
            book_=std::make_unique<L::Ledger>(endpoint_);
            expected=Phase::Binding;
            return phase_.compare_exchange_strong(expected,Phase::Live);
        }
        catch(...){return Reject();}
    }

    bool Link::ConfirmRecipient(const Memory& m,const PortalServerSnapshot::Borrow& b,
        const Current& current)
    {
        const Current live=[this]{return Live();};
        Guard read(m,current,live);
        W recipient;
        if(Recipient(read,b.engine,spawn_,capacity_,endpoint_.slot,true,recipient)
            &&recipient==b.recipient)return true;
        if(current())Close();
        return false;
    }

    bool Link::Commit(const Memory& m,PortalServerSnapshot::Borrow b,L::Outcome outcome,
        const L::Image& image,const Current& scope)
    {
        if(!Live())return false;
        const auto revision=revision_.load();
        if(b.engine>UINT32_MAX||engine_!=D::Instance(W(b.engine))
            ||b.recipient>UINT32_MAX||recipient_!=D::Instance(W(b.recipient)))return Reject();
        try
        {
            bool matched=true;
            const auto current=[&]{return Live()&&revision_.load()==revision&&scope()
                &&Live()&&revision_.load()==revision;};
            const auto verify=[&](const Memory& read){
                W recipient;
                matched=Recipient(read,b.engine,spawn_,capacity_,endpoint_.slot,true,recipient)
                    &&recipient==b.recipient;
                return matched;
            };
            const bool ok=PortalServerSnapshot::Commit(*book_,m,b,outcome,image,current,verify);
            if(!Live()||revision_.load()!=revision)return false;
            if(!matched)return Reject();
            return ok;
        }
        catch(...){return Reject();}
    }
    bool Link::Enter()
    {
        if(!Live())return false;
        if(owner_!=std::this_thread::get_id()||borrowing_)return Reject();
        borrowing_=true;
        borrowRevision_=revision_.load();
        return true;
    }

    bool Link::Sample(const Memory& m,Delivery d,const Current& scope,W& stage,W& tick,W& delta)
    {
        const auto c=d.base;
        if(c.engine>UINT32_MAX||c.state>UINT32_MAX-8||d.handler!=c.state+8
            ||c.map!=endpoint_.map||engine_!=D::Instance(W(c.engine))
            ||client_!=D::Instance(W(c.state)))return Reject();
        const Current live=[this]{return Live()&&revision_.load()==borrowRevision_;};
        Guard read(m,scope,live);
        State a,b;
        if(!Primary(read,c,a)||a.slot!=endpoint_.slot||a.capacity!=capacity_||a.spawn!=spawn_
            ||(last_&&a.stage!=full)||!Primary(read,c,b)||!a.Same(b)||!read.Ready())
        {
            // A missed delivery already cancels this read. It does not by
            // itself prove that the host switched slots or connections.
            if(live())Close();
            return false;
        }
        stage=a.stage;tick=a.tick;delta=a.delta;
        return true;
    }

    bool Link::Accepts(const L::Image& image,W stage,W tick,W delta)const
    {
        // -1 causes the engine to ignore a delta even on a true return.
        // The retained base can be older than deltaTick.
        return tick==image.tick&&(image.from==-1||(last_&&stage==full&&delta==last_));
    }

    Packet Link::PacketStart()
    {
        Packet packet;
        if(!Enter())return {};
        std::lock_guard<std::mutex> lock(packetMutex_);
        if(nextPacket_==UINT64_MAX)Close();
        else if(activePacket_)InvalidateLocked(0);
        else if(Live()&&revision_.load()==borrowRevision_)
        {
            activePacket_=++nextPacket_;
            packet.generation_=generation_;packet.serial_=activePacket_;
            key_={};step_=Step::Empty;removing_.clear();
        }
        borrowing_=false;
        return packet;
    }

    bool Link::Matches(Packet packet)const
    {
        // Under packetMutex_. Do not let an old token select a new dispatch.
        return Live()&&packet.generation_==generation_&&packet.serial_&&activePacket_==packet.serial_;
    }

    bool Link::Abort(Packet packet)
    {
        std::lock_guard<std::mutex> lock(packetMutex_);
        if(!Matches(packet))return false;
        InvalidateLocked(0);
        return true;
    }

    bool Link::EnterPacket(Packet packet)
    {
        std::lock_guard<std::mutex> lock(packetMutex_);
        return Matches(packet)&&Enter();
    }

    bool Link::EmptyEnd(Packet packet)
    {
        if(!EnterPacket(packet))return false;
        std::lock_guard<std::mutex> lock(packetMutex_);
        borrowing_=false;
        if(!Matches(packet))return false;
        if(step_!=Step::Empty){InvalidateLocked(0);return false;}
        activePacket_=0;
        return true;
    }

    bool Link::SameMessage(D::Key k)const
    {
        return k.update&&k.update==key_.update&&k.map==key_.map&&k.generation==key_.generation
            &&k.tick==key_.tick&&k.slot==key_.slot;
    }

    bool Link::StartMessage(Packet packet)
    {
        if(!packet){Invalidate();return false;}
        if(!EnterPacket(packet))return false;
        if(step_==Step::Empty||step_==Step::Between)return true;
        borrowing_=false;
        Abort(packet);
        return false;
    }

    D::Key Link::CompleteBegin(D::Key key)
    {
        borrowing_=false;
        if(!Live()||revision_.load()!=borrowRevision_)return {};
        if(!key.update){Invalidate();return {};}
        step_=Step::Reading;key_=key;
        return key;
    }

    D::Key Link::Begin(Packet packet,const Memory& m,Delivery d,const L::Image& image,const Current& scope)
    {
        if(!StartMessage(packet))return {};
        D::Key key;
        try
        {
            // Retire the previous frame before even the first host read.
            // This reserves a delivery only. Nothing becomes queryable here.
            key=book_->Begin(endpoint_,image);
            W stage,tick,delta;
            if(key.update&&Sample(m,d,scope,stage,tick,delta)&&!Accepts(image,stage,tick,delta))
                Invalidate();
        }
        catch(...){Close();}
        return CompleteBegin(key);
    }

    bool Link::EnterEvent()
    {
        // An interrupted packet may still have owner-side key and step
        // values. Do not dereference an entity on that basis.
        std::lock_guard<std::mutex> lock(packetMutex_);
        if(!activePacket_){InvalidateLocked(0);return false;}
        return Enter();
    }

    bool Link::BeforeRelease(const Memory& m,P::Event e,const P::Witness& witness)
    {
        if(!EnterEvent())return false;
        bool ok=false;
        try
        {
            const Current live=[this]{return Live()&&revision_.load()==borrowRevision_;};
            // OnRemoveEntity alone is late: Release may already have
            // unlinked hierarchy state and invoked derived callbacks.
            if(step_==Step::Reading&&SameMessage(e.key)&&removing_.size()<L::I::networkSlots
                &&book_->MayRelease(e))
            {
                ok=true;
                for(const auto& r:removing_)
                    if(L::I::Index(r.handle)==L::I::Index(e.handle)||r.entity==D::Instance(e.entity))
                        ok=false;
                if(ok)ok=P::BeforeRelease(m,e,witness,live);
                if(ok)removing_.push_back({e.handle,D::Instance(e.entity),D::Instance(W(e.client)),D::Instance(W(e.list))});
            }
        }
        catch(...){ok=false;}
        borrowing_=false;
        if(!ok)Invalidate();
        return ok&&Live()&&revision_.load()==borrowRevision_;
    }

    bool Link::Registration(const Memory& m,P::Event e,const P::Witness& witness)
    {
        if(!EnterEvent())return false;
        bool ok=step_==Step::Reading&&SameMessage(e.key);
        if(ok&&e.boundary==P::Boundary::Removing)
        {
            ok=false;
            for(auto i=removing_.begin();i!=removing_.end();++i)
            {
                if(i->handle!=e.handle||i->entity!=D::Instance(e.entity)
                    ||i->client!=D::Instance(W(e.client))||i->list!=D::Instance(W(e.list)))continue;
                removing_.erase(i);ok=true;break;
            }
        }
        if(ok)ok=book_->Registration(m,e,witness);
        borrowing_=false;
        if(!ok)Invalidate();
        return ok&&Live()&&revision_.load()==borrowRevision_;
    }

    bool Link::Returned(D::Key key,D::Stage stage)
    {
        if(!EnterEvent())return false;
        const bool ok=step_==Step::Reading&&SameMessage(key)&&removing_.empty()&&book_->Returned(key,stage);
        if(ok&&stage==D::Stage::NetworkEnd)step_=Step::Restored;
        borrowing_=false;
        if(!ok)Invalidate();
        return ok&&Live()&&revision_.load()==borrowRevision_;
    }

    bool Link::Processed(Packet packet,const Memory& m,Delivery d,D::Key key,const Current& scope)
    {
        if(!EnterPacket(packet))return false;
        bool ok=false;
        try
        {
            W stage,tick,delta;
            ok=step_==Step::Restored&&SameMessage(key)&&Sample(m,d,scope,stage,tick,delta)
                &&stage==full&&tick==key.tick&&delta==tick;
        }
        catch(...){Close();}
        borrowing_=false;
        if(!ok){Abort(packet);return false;}
        step_=Step::Processed;
        return Live()&&revision_.load()==borrowRevision_;
    }

    bool Link::Collect(Packet packet,const Memory& m,Delivery d,P::Borrow b,
        const P::Access& access,const Current& scope,L::I::Frame* publish)
    {
        if(!EnterPacket(packet))return false;
        L::I::Frame candidate;
        bool ok=false;
        try
        {
            // Another server tick may precede the next entity descriptor
            // in this dispatch. The accepted base still has to be ours.
            W before=0,after=0;
            auto accepted=[&](W& tick){
                W stage,delta;
                return Sample(m,d,scope,stage,tick,delta)&&stage==full&&delta==b.key.tick
                    &&(tick==delta||(!publish&&tick>delta&&tick<=INT32_MAX));
            };
            if(step_==Step::Processed&&SameMessage(b.key)&&accepted(before))
            {
                candidate=book_->Finish(m,b,access);
                ok=candidate&&accepted(after)&&before==after;
            }
        }
        catch(...){Close();}
        std::lock_guard<std::mutex> lock(packetMutex_);
        borrowing_=false;
        if(!Matches(packet)||revision_.load()!=borrowRevision_)return false;
        if(!ok||!candidate||(!publish&&!book_->RetirePublished(endpoint_)))
        {InvalidateLocked(0);return false;}
        last_=b.key.tick;key_={};
        if(publish)
        {
            activePacket_=0;step_=Step::Empty;*publish=candidate;
        }
        else step_=Step::Between;
        return true;
    }

    bool Link::Advance(Packet packet,const Memory& m,Delivery d,P::Borrow b,
        const P::Access& access,const Current& scope)
    {
        return Collect(packet,m,d,b,access,scope,nullptr);
    }

    L::I::Frame Link::PacketEnd(Packet packet,const Memory& m,Delivery d,P::Borrow b,
        const P::Access& access,const Current& scope)
    {
        L::I::Frame result;
        Collect(packet,m,d,b,access,scope,&result);
        return result;
    }
}
