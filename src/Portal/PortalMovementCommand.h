#pragma once
#include "PortalMovementLeaves.h"
#include "PortalParticipant.h"

// Synchronous observation of one host movement object. No native dispatch,
// borrowed filters or authorization to replace a movement result.
namespace PortalMovementCommand
{
    namespace H=PortalMovementLeaves;
    namespace L=PortalMovementList;
    namespace P=PortalParticipant;
    namespace F=L::F;
    namespace O=F::O;
    using Word=L::Word;
    using Generation=std::uint64_t;
    struct Motion
    {
        // At SetupMovementBounds, before ProcessMovement changes max speed
        // and frame time. The standing hull is returned by the host.
        float origin[3]{},velocity[3]{};
        O::Bounds standing;
        float maxSpeed=0,frameTime=0,stepSize=0;
    };
    bool ComputeBounds(const Motion&,O::Bounds&) noexcept;

    struct Command
    {
        P::Ticket ticket;
        P::Key key;
        P::Execution run;
        P::Binding binding;
        Word movement=0,move=0,player=0,engineBase=0,trace=0;
    };
    enum class Storage { Allocated,Reset };
    struct Box
    {
        Word movement=0,move=0,player=0,handle=UINT32_MAX,trace=0,list=0;
        Motion motion;
        O::Bounds requested; // actual box arguments, never reconstructed from child rays
    };
    struct Process { Word movement=0,move=0,player=0,list=0; };
    struct Selection
    {
        // Original CanTraceRay receiver and return. Position bypasses this call.
        Word list=0;
        std::optional<bool> inside;
    };
    struct Access
    {
        const H::Map& map;
        const L::Memory& memory;
        L::Current current; // same protected map, inventories, writers and event coverage
    };

    // One observer per movement object on its owner thread. Gate outlives
    // the observer. Notify every setup (including unqualified ones) before
    // mutation. Cancel before release, lost coverage or abnormal exit.
    class Owner
    {
    public:
        explicit Owner(P::Gate& gate) noexcept:gate_(gate){}
        Owner(const Owner&)=delete;
        Owner& operator=(const Owner&)=delete;
        Generation Begin(const Command&,Word previousList) noexcept;
        bool Ready(Generation,Storage,Word list) noexcept;
        bool BeginBox(Generation,const Box&) noexcept;
        bool Insert(Generation,const L::Insertion&) noexcept;
        bool EndBox(Generation,Word list,std::size_t observed) noexcept;
        bool SetupReturned(Generation,Word movement,Word move) noexcept;
        bool Enter(Generation,const Process&) noexcept;
        // Before the original trace, after the actual host route decision.
        // The recording already contains the original call and filter stamp.
        bool Start(Generation,const Access&,const Selection&,F::Recording&) noexcept;
        bool Finish(Generation,const Access&,const F::Recording&,O::Observed&) noexcept;
        bool Leave(Generation) noexcept;
        void Cancel(Generation) noexcept;
        void Invalidate() noexcept;
    private:
        enum class Phase { Idle,Setup,StorageReady,Box,BoxReturned,Prepared,Moving,Tracing };
        P::Gate& gate_;
        Phase phase_=Phase::Idle;
        bool reading_=false;
        Command command_{};
        L::Preparation prepared_{};
        O::Call call_{};
        F::Stamp stamp_{};
        bool Current(Generation,Phase) const noexcept;
        bool Reject(Generation) noexcept;
        bool Copy(Generation,Phase,const Access&,H::Receipt&) noexcept;
    };
}
