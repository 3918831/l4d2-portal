#include "PortalParticipant.h"
#include <atomic>
#include <limits>

namespace PortalParticipant
{
    namespace
    {
        constexpr auto maximum = (std::numeric_limits<std::uint64_t>::max)();
        std::atomic<std::uint64_t> nextGate{1};
        std::uint64_t Identity() noexcept
        {
            auto value = nextGate.load(std::memory_order_relaxed);
            while (value)
                if (nextGate.compare_exchange_weak(value, value == maximum ? 0 : value + 1,
                    std::memory_order_relaxed)) return value;
            return 0; // never reuse an old identity, even at the same C++ address
        }
        bool Same(const Key& a, const Key& b)
        { return a.map == b.map && a.entityHandle == b.entityHandle && a.domain == b.domain; }
        bool Same(const Execution& a, const Execution& b)
        { return a.invocation == b.invocation && a.commandNumber == b.commandNumber && a.predictionPass == b.predictionPass; }
        bool Same(const Binding& a, const Binding& b)
        { return a.version.map == b.version.map && a.version.pair == b.version.pair && a.entrySide == b.entrySide; }
    }
    // The only shared state contains no native pointers. Read entry and
    // writer reservation race on the same word. A writer cannot mistake
    // cancellation of the ticket for the return of an in-flight call.
    struct Access
    {
        enum Phase { Open, Reading, Closing, Closed, Draining, Writing, Lost, Detached };
        std::atomic<Phase> phase{Open};
        bool Live() const noexcept
        {
            const auto p=phase.load();
            return p==Open || p==Reading;
        }
        bool Stop(bool reserve) noexcept
        {
            auto p=phase.load();
            while(p==Open || p==Reading)
            {
                const auto next=p==Reading ? (reserve?Draining:Closing) : (reserve?Writing:Closed);
                if(phase.compare_exchange_strong(p,next))return true;
            }
            return false;
        }
    };
    BindingRevocation::operator bool() const noexcept { return access_ && access_->Live(); }
    bool BindingRevocation::Revoke() const noexcept { return access_ && access_->Stop(false); }

    QueryRead::QueryRead(Gate& gate,const Ticket& ticket,const Key& key,const Execution& run,
        const Binding& binding) noexcept
    {
        if(!gate.Current(ticket,key,run,binding))return;
        auto state=gate.CaptureRevocation().access_;
        auto expected=Access::Open;
        if(state && state->phase.compare_exchange_strong(expected,Access::Reading))
            access_=std::move(state);
    }
    bool QueryRead::Finish() noexcept
    {
        if(std::this_thread::get_id()!=thread_)return false;
        auto state=std::move(access_);
        if(!state)return false;
        auto p=Access::Reading;
        if(state->phase.compare_exchange_strong(p,Access::Open))return true;
        if(p==Access::Draining)state->phase.compare_exchange_strong(p,Access::Writing);
        else if(p==Access::Closing)state->phase.compare_exchange_strong(p,Access::Closed);
        return false;
    }

    PartitionChange::PartitionChange(const BindingRevocation& signal) noexcept
    {
        if(signal.access_ && signal.access_->Stop(true))access_=signal.access_;
    }
    PartitionChange::Status PartitionChange::Poll() const noexcept
    {
        if(!access_)return Status::Rejected;
        switch(access_->phase.load())
        {
        case Access::Draining: return Status::Draining;
        case Access::Writing: return Status::Ready;
        default: return Status::Rejected;
        }
    }
    bool PartitionChange::Complete() noexcept
    {
        auto writing=Access::Writing;
        return access_ && access_->phase.compare_exchange_strong(writing,Access::Closed);
    }
    PartitionChange::~PartitionChange()
    {
        if(!access_)return;
        auto p=access_->phase.load();
        while(p==Access::Draining || p==Access::Writing)
            if(access_->phase.compare_exchange_strong(p,Access::Lost))return;
    }
    Gate::Gate() : thread_(std::this_thread::get_id()), identity_(Identity()) {}
    Gate::~Gate() { if(access_)access_->phase.store(Access::Detached); }
    bool Gate::OnThread() const noexcept { return thread_ == std::this_thread::get_id(); }
    bool Gate::Bound() const noexcept { return bound_ && (!access_ || access_->Live()); }
    bool Gate::Advance() noexcept
    {
        if (access_)
        {
            access_->Stop(false);
            if (access_->phase.load()==Access::Closed) access_.reset();
        }
        bound_ = false; binding_ = {}; active_ = {};
        if (!identity_ || exhausted_ || revision_ == maximum) { exhausted_ = true; return false; }
        ++revision_; return !access_;
    }
    bool Gate::Bind(const Binding& binding) noexcept
    {
        if (!OnThread()) return false;
        if (!Advance() || !binding.version.map || !binding.version.pair || binding.entrySide > 1) return false;
        binding_ = binding; bound_ = true; return true;
    }
    void Gate::Revoke() noexcept { if (OnThread()) Advance(); }
    BindingRevocation Gate::CaptureRevocation() noexcept
    {
        BindingRevocation signal;
        if (!OnThread() || !Bound()) return signal;
        // Allocate at first observation or query, once per binding.
        // Callback copies own no reference to this Gate or the engine.
        try
        {
            if (!access_) access_ = std::make_shared<Access>();
            signal.access_ = access_;
        }
        catch (...) { Revoke(); }
        return signal;
    }
    bool Gate::Current(const Ticket& ticket, const Key& key, const Execution& execution,
        const Binding& binding) const noexcept
    {
        // Do not read any mutable owner state from a foreign thread.
        return OnThread() && !exhausted_ && ticket.gate_ == identity_ && ticket.serial_
            && ticket.revision_ == revision_ && ticket.serial_ == active_.ticket.serial_
            && Same(binding, binding_) && Same(key, active_.key) && Same(execution, active_.execution) && Bound();
    }
    CommandScope::CommandScope(Gate& gate, const Key& key, const Execution& execution) noexcept : gate_(gate)
    {
        if (!gate_.OnThread()) return;
        if (gate_.exhausted_ || gate_.nextScope_ == maximum)
        { gate_.Advance(); gate_.exhausted_ = true; return; }
        entered_ = true; previous_ = gate_.active_; revision_ = gate_.revision_;
        scope_ = ++gate_.nextScope_;
        gate_.active_ = {}; gate_.active_.scope = scope_;
        if (!gate_.Bound() || !key.map || key.map != gate_.binding_.version.map
            || key.entityHandle == UINT32_MAX || !execution.invocation
            || (key.domain != Domain::Client && key.domain != Domain::Server)) return;
        ticket_.gate_ = gate_.identity_; ticket_.revision_ = revision_; ticket_.serial_ = scope_;
        gate_.active_.ticket = ticket_; gate_.active_.key = key; gate_.active_.execution = execution;
    }
    CommandScope::~CommandScope()
    {
        if (!entered_ || !gate_.OnThread() || gate_.revision_ != revision_) return;
        // Non-LIFO destruction cannot resurrect a still-live child or stale parent.
        if (gate_.active_.scope != scope_) { gate_.Revoke(); return; }
        gate_.active_ = previous_;
    }
}
