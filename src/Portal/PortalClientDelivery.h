#pragma once
#include "PortalClientInventory.h"
#include <atomic>
#include <bitset>
#include <functional>

// Value events for an observed local, ordinary packet delivery. No packet
// parsing, native pointers or game callbacks live here. The host must tie the
// two observations to the same frame and protect the partitions at query time.
namespace PortalClientDelivery
{
    namespace I=PortalClientInventory;
    using Word=I::Word;
    using Bits=std::bitset<I::networkSlots>;
    struct Key
    {
        // update is an independently correlated, unique delivery id. A tick
        // or an ordinal assigned separately to each side cannot substitute.
        std::uint64_t map=0,update=0;
        Word tick=0,slot=UINT32_MAX; // recipient client slot, zero based
        // The local ledger stamps this before Begin. Reconnect can reuse
        // all other fields, including the first update number on this map.
        std::uint64_t generation=0;
    };
    enum class Source {Unknown,CurrentPack,PreviousPack,AcknowledgedDelta};
    struct Pack
    {
        Key key;
        Word recipient=UINT32_MAX; // full server entity handle
        Source source=Source::Unknown;
        Bits transmit; // this recipient, AFTER CheckTransmit
        std::vector<I::Sent> snapshot; // valid edicts of the same snapshot
    };
    enum class Packet {Unknown,Full,Delta,LocalCopy};
    struct Receipt {Key key;Packet packet=Packet::Unknown;};
    enum class Stage {NetworkStart,PostStart,PostEnd,NetworkEnd};
    enum class Presence {Unknown,Empty,Dormant,Active};
    // Equality only. No pointer can be obtained from this value. A matching
    // address cannot distinguish reuse, so actual list events remain required.
    class Instance
    {
        Word stamp_=0;
    public:
        Instance()=default;
        explicit Instance(Word stamp):stamp_(stamp){}
        explicit operator bool()const{return stamp_!=0;}
        bool operator==(Instance b)const{return stamp_==b.stamp_;}
        bool operator!=(Instance b)const{return !(*this==b);}
    };
    enum class Boundary {Unknown,Added,Removing};
    struct Observation {Instance instance;Word classId=UINT32_MAX;};
    struct Cell
    {
        Presence presence=Presence::Unknown;
        Word handle=UINT32_MAX,classId=UINT32_MAX;
        Instance instance;
    };
    struct Population
    {
        Key key;
        Word player=UINT32_MAX;
        Bits transmit; // independent complete client frame, including preserved entities
        std::vector<Cell> cells; // all network slots after dormancy and partition restore
    };

    class Receiver
    {
        enum class Step {Idle,BeforeStart,Reading,Posting,Marking,Restored,Collecting};
        const std::thread::id owner_=std::this_thread::get_id();
        std::mutex mutex_;
        I::Stream stream_;
        Key key_;
        Word actor_=UINT32_MAX;
        Step step_=Step::Idle;
        bool full_=false,known_=false;
        std::uint64_t latest_=0;
        // A nonzero delivery id is unique across full resynchronizations.
        // Cancellation polling can skip the receiver mutex during a scan.
        std::atomic<std::uint64_t> collecting_{0};
        // Invalidation cancels publication immediately. The borrowed host
        // call can still be on the stack until Collect regains the mutex.
        bool insideCollector_=false;
        struct Life
        {
            Word handle=UINT32_MAX,classId=UINT32_MAX;
            std::uint64_t created=0;
            Instance instance;
        };
        std::vector<Life> lives_;
        Bits sent_,removed_;
        bool Match(Key)const;
        bool Fail();
        bool Expected(Key,Boundary,Word)const;
        bool Apply(Key,Boundary,Word,Observation);
        template<class F> bool Read(std::unique_lock<std::mutex>&,Key,F&&);
        I::Frame AcceptLocked(const Population&);
    public:
        bool RetirePublished(); // before reading even the next message descriptor
        // Begin precedes preprocessing, prediction and full-frame erasure.
        // During a full update removals can precede NetworkStart. Created
        // means an actual construction, never just an EnterPVS notification.
        bool Begin(const Pack&,Receipt);
        // Preflight only. Removal is committed at the actual list callback.
        bool MayRelease(Key,Word clientHandle,Instance);
        bool Removed(Key,Word clientHandle);
        bool Created(Key,Word clientHandle,Word classId);
        bool Returned(Key,Stage); // after the corresponding client stage returns
        I::Frame Accept(const Population&); // after successful packet handling
        using Current=std::function<bool()>;
        using Inspector=std::function<bool(Observation&,const Current&)>;
        // The local ledger uses this path exclusively. Confirm the phase
        // before any borrowed read, then check the same delivery at return.
        bool Observe(Key,Boundary,Word clientHandle,const Inspector&);
        using Collector=std::function<bool(Population&,const Current&)>;
        // Synchronous only. The collector must not retain either argument.
        // Invalidation can interrupt the scan without waiting for a host call.
        I::Frame Collect(Key,const Collector&);
        // Lost pairing, skipped observation, channel change or teardown.
        // May be called from a different thread. Recovery needs a full frame.
        void Invalidate();
    };
}
