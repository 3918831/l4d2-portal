#pragma once
#include <cstdint>
#include <atomic>
namespace PortalParticipantProbePolicy
{
    constexpr unsigned kKinds=14,kCapacity=96,kGapMs=250,kDomainFallbackMs=1000;
    constexpr std::uint64_t kSlowSampleMicros=50000;
    // Only the owner thread requests cleanup. A poisoned owner remains
    // busy after cleanup and cannot be used as the pending-stop signal.
    enum class Stop { Ignore,Defer,Finish };
    struct StopGate
    {
        bool open=false;
        Stop Request(bool inCommand)
        {
            if(!open)return Stop::Ignore;
            if(inCommand)return Stop::Defer;
            open=false;
            return Stop::Finish;
        }
    };
    // A status command in the same console batch must not cancel start/stop.
    struct Mailbox
    {
        std::atomic<unsigned> action{0};std::atomic<bool> report{false};
        void Request(unsigned command){if(command==4)report=true;else action=command;}
        unsigned TakeAction(){return action.exchange(0);}
        bool TakeReport(){return report.exchange(false);}
        void Clear(){action=0;report=false;}
    };
    // 0/1: distant/near plane; 2/3: shorter hull. Sampling only, not participation.
    inline unsigned Bucket(double depth,float halfHeight){return (depth<=32?1u:0u)+(halfHeight<30?2u:0u);}
    struct Budget
    {
        struct Cell{unsigned count=0;std::uint32_t last=0;};
        Cell cells[2][kKinds][4]{};
        unsigned total=0,nextDomain=0,completed=0;
        std::uint32_t lastCompleted=0;
        std::uint64_t frame=0,maxSampleMicros=0,totalSampleMicros=0;
        bool frameUsed=false,slowSample=false;
        void NextFrame(){++frame;frameUsed=false;}
        // Preparation is work, not a consumer sample. Preserve coverage/quota
        // counters and domain alternation while reserving this frame/cooldown.
        void CompletePreparation(std::uint32_t elapsed){frameUsed=true;lastCompleted=elapsed;}
        bool Ready(std::uint32_t elapsed)const
        {return !frameUsed&&!slowSample&&total<kCapacity&&(!total||elapsed-lastCompleted>=kGapMs);}
        // This is a post-call stop, not a timeout that can interrupt native code.
        void CompleteSample(std::uint32_t elapsed,std::uint64_t micros)
        {
            lastCompleted=elapsed;++completed;totalSampleMicros+=micros;
            if(micros>maxSampleMicros)maxSampleMicros=micros;
            slowSample=slowSample||micros>=kSlowSampleMicros;
        }
        bool Take(unsigned domain,unsigned kind,unsigned bucket,std::uint32_t elapsed)
        {
            if(domain<1||domain>2||kind>=kKinds||bucket>=4||!Ready(elapsed))return false;
            // Alternate when both domains are observed, with bounded fallback
            // when only one domain currently has eligible requests.
            if(total&&domain!=nextDomain&&elapsed-lastCompleted<kDomainFallbackMs)return false;
            auto& c=cells[domain-1][kind][bucket];
            if(c.count>=2||(c.count&&elapsed-c.last<500))return false;
            ++c.count;c.last=elapsed;++total;frameUsed=true;lastCompleted=elapsed;nextDomain=3-domain;return true;
        }
    };
}
