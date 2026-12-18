#pragma once
#include "PortalMovementProbePolicy.h"
#include "PortalParticipant.h"
#include "PortalQueryComparisonPolicy.h"
#include <array>
#include <optional>
#include <chrono>

class CUserCmd;
class CMoveData;
class CViewSetup;
namespace PortalParticipantProbe
{
    using Domain=PortalMovementProbePolicy::Domain;
    using Kind=PortalMovementProbePolicy::Kind;
    using Word=PortalMovementProbePolicy::Word;
    // Shared command identity. The two capture commands remain read-only.
    class Scope
    {
        Scope* previous_=nullptr;
        bool entered_=false,valid_=false,rayValid_=false,traceValid_=false;
        Domain domain_=Domain::None;Kind kind_=Kind::Count;
        Word actor_=0,caller_=0,data_[80]{},read_=0,result_=0,maskCount_=0,masks_[2]{};
        PortalParticipant::Key key_;
        PortalParticipant::Execution execution_;
        std::array<PortalParticipant::Ticket,2> tickets_{};
        std::optional<PortalParticipant::CommandScope> command_[2];
        PortalQueryComparisonPolicy::Ray ray_;
        PortalQueryComparisonPolicy::Trace trace_;
        const void* raySource_=nullptr;
        const void* traceSource_=nullptr;
        CMoveData* move_=nullptr;
        std::chrono::steady_clock::time_point moveStart_{};
        float before_[3]{};
        bool RouteClear(bool linked,const float* before,const float* after);
        void Complete();
    public:
        Scope(Domain,Kind,void* actor,void* caller,const CUserCmd*,void* participant,CMoveData* move=nullptr) noexcept;
        ~Scope();
        Scope(const Scope&)=delete;Scope& operator=(const Scope&)=delete;
        void Read(unsigned,const void*,unsigned,unsigned) noexcept;
        void Value(unsigned,Word) noexcept;
        void Result(Word) noexcept;
        void Ray(const void*,Word,const void*) noexcept;
        void Trace(const void*,const void*) noexcept;
        void EntryResult(void* result) noexcept;
    };
    void Command(const char*,unsigned entry=0);
    void EntryCommand(const char*,const char* side);
    float MainViewNearClip(const CViewSetup&);
    void Frame();
    void LevelShutdown();
    bool Active();
    bool Busy();
}
