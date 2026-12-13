#pragma once
#include "PortalClientInventory.h"
#include "PortalParticipant.h"

// Scheduling evidence for a local client exit only. This does not pin
// entities, exclude writers or replace independent delivery observation.
// The producer must cover a whole host frame, including non-local exits.
// Do not begin a Session until all earlier server work is known quiescent.
namespace PortalHostPrediction
{
    namespace P=PortalParticipant;
    using Frame=PortalClientInventory::Frame;
    enum class Mode { Serial, Threaded };
    enum class Event
    {
        InlineServerBegin, InlineServerEnd, PacketBegin, PacketEnd,
        ArrivalBegin, ArrivalEnd, NormalEnd, BeforeDispatch, AfterJoin, End
    };
    struct State;
    class Cycle
    {
        friend class Session;
        friend class CommandScope;
        std::shared_ptr<State> state_;
        explicit Cycle(std::shared_ptr<State> s):state_(std::move(s)){}
    public:
        Cycle()=default;
        explicit operator bool()const noexcept;
        // Owner only. BeforeDispatch precedes even queue submission.
        // AfterJoin includes any inline execution and deferred work.
        bool Observe(Event)const noexcept;
        bool BeginNormal(const Frame&)const noexcept;
        // Any thread can signal a captured cycle, never its successor.
        // On missed events or an abort, discard the session after recovery.
        void Cancel()const noexcept;
    };
    class Session
    {
        const std::thread::id owner_=std::this_thread::get_id();
        Cycle active_;
    public:
        Session()=default;
        Session(const Session&)=delete;
        Session& operator=(const Session&)=delete;
        ~Session(){active_.Cancel();}
        Cycle Begin(Mode,std::uint64_t map);
    };
    class Permit
    {
        friend class CommandScope;
        std::shared_ptr<const State> state_;
        P::Ticket ticket_;
    public:
        bool Current(const P::Gate&,const P::Key&,const P::Execution&,const P::Binding&,
            const Frame&,std::uint32_t world)const noexcept;
    };
    // Own the actual participant scope. An already active ticket cannot
    // be promoted on a later transition into normal prediction. Unqualified
    // commands still get their usual participant ticket, including replays.
    class CommandScope
    {
        P::CommandScope command_;
        Permit permit_;
    public:
        CommandScope(const Cycle&,P::Gate&,const P::Key&,const P::Execution&) noexcept;
        P::Ticket Get()const noexcept{return command_.Get();}
        Permit Exit()const noexcept{return permit_;}
    };
}
