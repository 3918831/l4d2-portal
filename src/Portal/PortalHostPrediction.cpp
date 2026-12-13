#include "PortalHostPrediction.h"
#include <atomic>

namespace PortalHostPrediction
{
    namespace
    {
        enum class Phase
        {
            Ready, InlineServer, Packet, Arrival, AfterArrival, Normal,
            AfterNormal, Dispatched, Joined, Closed, Cancelled
        };
        bool Live(Phase p){return p!=Phase::Closed&&p!=Phase::Cancelled;}
        Phase Next(Mode mode,Phase p,Event e)
        {
            const bool serial=mode==Mode::Serial;
            switch(e)
            {
            case Event::InlineServerBegin: if(serial&&p==Phase::Ready)return Phase::InlineServer;break;
            case Event::InlineServerEnd: if(p==Phase::InlineServer)return Phase::Ready;break;
            case Event::PacketBegin: if(p==Phase::Ready)return Phase::Packet;break;
            case Event::ArrivalBegin: if(p==Phase::Packet)return Phase::Arrival;break;
            case Event::ArrivalEnd: if(p==Phase::Arrival)return Phase::AfterArrival;break;
            case Event::PacketEnd: if(p==Phase::Packet||p==Phase::AfterArrival)return Phase::Ready;break;
            case Event::NormalEnd: if(p==Phase::Normal)return Phase::AfterNormal;break;
            case Event::BeforeDispatch:
                if(!serial&&(p==Phase::Ready||p==Phase::AfterNormal))return Phase::Dispatched;
                break;
            case Event::AfterJoin: if(p==Phase::Dispatched)return Phase::Joined;break;
            case Event::End:
                if(serial?(p==Phase::Ready||p==Phase::AfterNormal):p==Phase::Joined)return Phase::Closed;
                break;
            }
            return Phase::Cancelled;
        }
    }
    struct State
    {
        const std::thread::id owner=std::this_thread::get_id();
        const Mode mode;
        const std::uint64_t map;
        std::atomic<Phase> phase{Phase::Ready};
        Frame publication; // set once, accessed only on owner
        State(Mode m,std::uint64_t id):mode(m),map(id){}
        bool OnOwner()const{return owner==std::this_thread::get_id();}
        bool Normal()const{return OnOwner()&&phase.load()==Phase::Normal;}
    };
    Cycle Session::Begin(Mode mode,std::uint64_t map)
    {
        if(owner_!=std::this_thread::get_id())return {};
        if(!map||(mode!=Mode::Serial&&mode!=Mode::Threaded)
            ||(active_.state_&&active_.state_->phase.load()!=Phase::Closed))
        {
            active_.Cancel();
            return {};
        }
        active_=Cycle(std::make_shared<State>(mode,map));
        return active_;
    }
    Cycle::operator bool()const noexcept
    {return state_&&state_->OnOwner()&&Live(state_->phase.load());}
    void Cycle::Cancel()const noexcept
    {
        if(!state_)return;
        auto p=state_->phase.load();
        while(Live(p)&&!state_->phase.compare_exchange_strong(p,Phase::Cancelled)){}
    }
    bool Cycle::Observe(Event e)const noexcept
    {
        if(!state_)return false;
        auto p=state_->phase.load();
        if(!Live(p))return false;
        const auto next=state_->OnOwner()?Next(state_->mode,p,e):Phase::Cancelled;
        return state_->phase.compare_exchange_strong(p,next)&&next!=Phase::Cancelled;
    }
    bool Cycle::BeginNormal(const Frame& frame)const noexcept
    {
        if(!state_)return false;
        if(!state_->OnOwner()||state_->phase.load()!=Phase::Ready){Cancel();return false;}
        state_->publication=frame;
        auto ready=Phase::Ready;
        return state_->phase.compare_exchange_strong(ready,Phase::Normal);
    }
    CommandScope::CommandScope(const Cycle& cycle,P::Gate& gate,const P::Key& key,
        const P::Execution& execution) noexcept:command_(gate,key,execution)
    {
        const auto& s=cycle.state_;
        if(s&&s->Normal()&&s->map==key.map&&key.domain==P::Domain::Client&&s->publication)
        {
            permit_.state_=s;
            permit_.ticket_=command_.Get();
        }
    }
    bool Permit::Current(const P::Gate& gate,const P::Key& key,const P::Execution& execution,
        const P::Binding& binding,const Frame& frame,std::uint32_t world)const noexcept
    {
        return state_&&state_->Normal()&&state_->publication.SamePublication(frame)
            &&frame.Current(key.map,key.entityHandle,world)
            &&gate.Current(ticket_,key,execution,binding)&&state_->phase.load()==Phase::Normal;
    }
}
