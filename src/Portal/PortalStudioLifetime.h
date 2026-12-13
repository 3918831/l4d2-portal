#pragma once
#include <cstdint>
#include <memory>
#include <mutex>
#include <limits>
#include <utility>
#include <thread>

// The owner holds subscriptions. A writer only receives its generation-bound
// entry. Registration represents an already connected host boundary and by
// itself cannot establish which native callers actually pass through it.
namespace PortalStudioLifetime
{
    enum class Boundary:unsigned {NotifyRegistration,Flush,DestroyCollision,ReloadCollision,
        SharedCollisionBinding,HeaderDiscard,ModelRetirement,ResourcePublication,MapLifetime,Count};
    constexpr unsigned kBoundaryCount=unsigned(Boundary::Count);
    namespace Detail
    {
        struct State
        {
            mutable std::mutex mutex;
            std::uint64_t sequence=1;
            std::uint64_t readId=0,readSequence=0;
            const std::thread::id owner=std::this_thread::get_id();
            std::thread::id reader,writer;
            std::uint64_t registration[kBoundaryCount]{};
            unsigned coverage=0,active=0,writers=0;
            bool closed=false,fault=false;
            bool Advance()
            {
                if(sequence==(std::numeric_limits<std::uint64_t>::max)()){fault=true;return false;}
                ++sequence;return true;
            }
            bool Ready()const{return !closed&&!fault&&!active&&coverage==kBoundaryCount;}
            bool Reading()const{return Ready()&&readSequence==sequence&&reader==std::this_thread::get_id();}
        };
    }
    class Stamp
    {
        friend class Lifetime;
        std::shared_ptr<Detail::State> state_;
        std::uint64_t sequence_=0,readId_=0;
    public:
        // Presence is not currentness: consumers must use Lifetime::Current.
        explicit operator bool()const{return state_&&sequence_;}
        // Diagnostic identity within one Owner. Currentness always needs
        // the original stamp, never just this number.
        std::uint64_t Sequence()const{return sequence_;}
    };
    class Mutation
    {
        friend class Observer;
        friend class Writer;
        std::shared_ptr<Detail::State> state_;
        bool admitted_=false;
        explicit Mutation(std::shared_ptr<Detail::State> state,bool admitted=false)
            :state_(std::move(state)),admitted_(admitted){}
        bool End(bool complete)
        {
            auto state=std::move(state_);if(!state)return false;
            std::lock_guard<std::mutex> lock(state->mutex);
            if(!complete||!state->active)state->fault=true;
            if(admitted_)
            {
                if(!state->writers||state->writer!=std::this_thread::get_id())state->fault=true;
                if(state->writers&&!--state->writers)state->writer={};
            }
            if(state->active)--state->active;
            state->Advance();return !state->fault&&!state->closed;
        }
    public:
        Mutation()=default;
        Mutation(const Mutation&)=delete;Mutation& operator=(const Mutation&)=delete;
        Mutation(Mutation&& other)noexcept:state_(std::move(other.state_)),admitted_(other.admitted_){}
        Mutation& operator=(Mutation&& other)noexcept
        {if(this!=&other){End(false);state_=std::move(other.state_);admitted_=other.admitted_;}return *this;}
        ~Mutation(){End(false);}
        explicit operator bool()const{return bool(state_);}
        // A lost/aborted boundary never makes observations available again.
        bool Complete(){return End(true);}
    };
    enum class Admission {Admitted,Busy,Detached,Fault};
    class Writer
    {
        friend class Subscription;
        std::shared_ptr<Detail::State> state_;
        unsigned slot_=0;
        std::uint64_t id_=0;
        Writer(std::shared_ptr<Detail::State> s,unsigned slot,std::uint64_t id)
            :state_(std::move(s)),slot_(slot),id_(id){}
        bool Bound()const{return !state_->closed&&id_&&state_->registration[slot_]==id_;}
    public:
        Writer()=default;
        // Only before a cooperative caller's first native operation. Busy
        // means no write took place and the caller must retry at a safe point.
        // Never block inside a loader callback or skip a mandatory host write.
        Mutation TryBegin(Admission& result)const
        {
            result=Admission::Detached;
            if(!state_)return {};
            std::lock_guard<std::mutex> lock(state_->mutex);
            if(!Bound())return {};
            if(state_->fault){result=Admission::Fault;return {};}
            const auto thread=std::this_thread::get_id();
            if(state_->readSequence||state_->active!=state_->writers
                ||(state_->writers&&state_->writer!=thread))
            {result=Admission::Busy;return {};}
            if(state_->active==(std::numeric_limits<unsigned>::max)()||!state_->Advance())
            {state_->fault=true;result=Admission::Fault;return {};}
            state_->writer=thread;++state_->writers;++state_->active;
            result=Admission::Admitted;
            return Mutation(state_,true);
        }
        // Poll after disconnection. The host must also drain its own delivery
        // queue before releasing the callback implementation or module.
        bool Drained()const
        {
            if(!state_)return true;
            std::lock_guard<std::mutex> lock(state_->mutex);
            return !Bound()&&!state_->active&&!state_->readSequence;
        }
    };
    class Subscription
    {
        friend class Lifetime;
        std::shared_ptr<Detail::State> state_;
        unsigned slot_=0;
        std::uint64_t id_=0;
        Subscription(std::shared_ptr<Detail::State> s,unsigned slot,std::uint64_t id)
            :state_(std::move(s)),slot_(slot),id_(id){}
    public:
        Subscription()=default;
        Subscription(const Subscription&)=delete;Subscription& operator=(const Subscription&)=delete;
        Subscription(Subscription&& other)noexcept
            :state_(std::move(other.state_)),slot_(other.slot_),id_(other.id_){}
        Subscription& operator=(Subscription&& other)noexcept
        {if(this!=&other){Close();state_=std::move(other.state_);slot_=other.slot_;id_=other.id_;}return *this;}
        ~Subscription(){Close();}
        explicit operator bool()const{return bool(state_);}
        Writer Entry()const{return Writer(state_,slot_,id_);}
        void Close()
        {
            auto state=std::move(state_);if(!state)return;
            std::lock_guard<std::mutex> lock(state->mutex);
            if(state->registration[slot_]!=id_||!state->coverage){state->fault=true;return;}
            state->registration[slot_]=0;--state->coverage;state->Advance();
        }
    };
    // A report from an already protected synchronous host scope, not a lock.
    class ProtectedRead
    {
        friend class Lifetime;
        std::shared_ptr<Detail::State> state_;
        explicit ProtectedRead(std::shared_ptr<Detail::State> state):state_(std::move(state)){}
    public:
        ProtectedRead()=default;
        ProtectedRead(const ProtectedRead&)=delete;
        ProtectedRead& operator=(const ProtectedRead&)=delete;
        ProtectedRead(ProtectedRead&& other)noexcept:state_(std::move(other.state_)){}
        ProtectedRead& operator=(ProtectedRead&& other)noexcept
        {if(this!=&other){End();state_=std::move(other.state_);}return *this;}
        ~ProtectedRead(){End();}
        explicit operator bool()const{return bool(state_);}
        void End()
        {
            auto state=std::move(state_);if(!state)return;
            std::lock_guard<std::mutex> lock(state->mutex);
            if(state->reader!=std::this_thread::get_id()){state->fault=true;state->Advance();}
            state->reader={};state->readSequence=0;
        }
    };
    class Observer
    {
        friend class Lifetime;
        std::shared_ptr<Detail::State> state_;
        explicit Observer(std::shared_ptr<Detail::State> state):state_(std::move(state)){}
    public:
        Observer()=default;
        // An observed, nondeferrable mutation revokes existing reads. This
        // reports a change only. It never grants access or reconnects a writer.
        Mutation Begin(Boundary boundary)const
        {
            if(!state_)return {};std::lock_guard<std::mutex> lock(state_->mutex);
            if(state_->closed||state_->fault)return {};
            if(unsigned(boundary)>=kBoundaryCount||state_->active==(std::numeric_limits<unsigned>::max)())
            {state_->fault=true;state_->Advance();return {};}
            if(!state_->Advance())return {};
            ++state_->active;return Mutation(state_);
        }
        // These operations only update copied state. They never invoke a
        // Source/Owner/native callback or hold this mutex across native work.
        void Revoke()const
        {if(state_){std::lock_guard<std::mutex> lock(state_->mutex);if(!state_->closed)state_->Advance();}}
        void Fault()const
        {if(state_){std::lock_guard<std::mutex> lock(state_->mutex);state_->fault=true;state_->Advance();}}
    };
    class Lifetime
    {
        std::shared_ptr<Detail::State> state_=std::make_shared<Detail::State>();
    public:
        Lifetime()=default;
        Lifetime(const Lifetime&)=delete;Lifetime& operator=(const Lifetime&)=delete;
        ~Lifetime()
        {std::lock_guard<std::mutex> lock(state_->mutex);state_->closed=true;state_->Advance();}
        Observer Events()const{return Observer(state_);}
        Subscription Register(Boundary boundary)
        {
            std::lock_guard<std::mutex> lock(state_->mutex);
            if(state_->owner!=std::this_thread::get_id()||state_->closed||state_->fault)return {};
            const unsigned slot=unsigned(boundary);
            if(slot>=kBoundaryCount){state_->fault=true;state_->Advance();return {};}
            if(state_->active||state_->readSequence||state_->registration[slot]||!state_->Advance())return {};
            state_->registration[slot]=state_->sequence;++state_->coverage;
            return Subscription(state_,slot,state_->sequence);
        }
        // Only after host protection is in effect. End this report before
        // releasing that protection. A previous read cannot be reopened.
        ProtectedRead ReportProtectedRead()
        {
            std::lock_guard<std::mutex> lock(state_->mutex);
            if(state_->owner!=std::this_thread::get_id()||!state_->Ready()||state_->readSequence)return {};
            if(state_->readId==(std::numeric_limits<std::uint64_t>::max)())
            {state_->fault=true;state_->Advance();return {};}
            ++state_->readId;state_->readSequence=state_->sequence;
            state_->reader=state_->owner;return ProtectedRead(state_);
        }
        Stamp ObserveRead()const
        {
            std::lock_guard<std::mutex> lock(state_->mutex);Stamp stamp;
            if(state_->Reading()){stamp.state_=state_;stamp.sequence_=state_->sequence;stamp.readId_=state_->readId;}
            return stamp;
        }
        Stamp Observe()const
        {
            std::lock_guard<std::mutex> lock(state_->mutex);Stamp stamp;
            if(state_->Ready()){stamp.state_=state_;stamp.sequence_=state_->sequence;}return stamp;
        }
        bool Current(const Stamp& stamp)const
        {
            if(stamp.state_!=state_||!stamp.sequence_)return false;
            std::lock_guard<std::mutex> lock(state_->mutex);
            return state_->Ready()&&state_->sequence==stamp.sequence_
                &&(!stamp.readId_||(state_->readId==stamp.readId_&&state_->Reading()));
        }
        bool Faulted()const{std::lock_guard<std::mutex> lock(state_->mutex);return state_->fault;}
        void Revoke(){Events().Revoke();}
        void Fault(){Events().Fault();}
    };
}
