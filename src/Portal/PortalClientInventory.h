#pragma once
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

// Single-player delivery evidence only. A producer must supply the entire
// recipient transmit set (including unchanged members), then independently
// report the active networked client population AFTER updates and dormancy.
// Never manufacture Received from Sent or from a render PVS.
namespace PortalClientInventory
{
    using Word=std::uint32_t;
    constexpr unsigned networkSlots=2048;
    constexpr unsigned Index(Word handle){return handle&0xfffu;}
    struct Sent {Word handle=UINT32_MAX,wireSerial=UINT32_MAX,classId=UINT32_MAX;};
    enum class State {Pending,Active,Dormant,Deleted};
    struct Received
    {
        Word handle=UINT32_MAX,classId=UINT32_MAX;
        State state=State::Pending;
        // Delivery that actually created THIS client instance. An ordinary
        // update or a return from dormancy is not a creation.
        std::uint64_t created=0;
    };

    struct Data;
    class Frame
    {
        friend class Stream;
        std::shared_ptr<const Data> data_;
        explicit Frame(std::shared_ptr<const Data> d):data_(std::move(d)){}
    public:
        Frame()=default;
        explicit operator bool()const;
        // Identity only. Independent streams can publish identical handles
        // and update numbers. Check Current separately for revocation.
        bool SamePublication(const Frame& other)const noexcept
        {return data_&&data_==other.data_;}
        // Retire exactly this publication on loss of lifetime coverage.
        // Copies may signal from any thread, including during a query.
        // Revoking an already retired frame cannot affect its successor.
        bool Revoke()const;
        bool Current(std::uint64_t map,Word clientPlayer,Word clientWorld)const;
        std::uint64_t Update()const;
        Word ServerPlayer()const;
        Word ServerWorld()const;
        bool ClientFor(Word server,Word& client)const;
        bool ServerFor(Word client,Word& server)const;
    };
    // update is the producer's unique increasing delivery sequence, not a
    // wrapping host tick, command number, or the client's prediction pass.
    // Start retires the last frame before any change. Any other loss of
    // coverage (including level shutdown) must call Invalidate immediately.
    class Stream
    {
        const std::thread::id owner_=std::this_thread::get_id();
        std::mutex mutex_;
        std::uint64_t latest_=0;
        std::shared_ptr<Data> current_;
        struct Origin {std::uint64_t created=0;Word server=UINT32_MAX,classId=UINT32_MAX;};
        std::uint64_t historyMap_=0;
        std::vector<Origin> origins_; // no entity pointers or transforms
        bool Retire();
    public:
        Stream()=default;
        Stream(const Stream&)=delete;
        Stream& operator=(const Stream&)=delete;
        ~Stream(){Invalidate();}
        bool Start(std::uint64_t map,std::uint64_t update,Word serverPlayer,const std::vector<Sent>&);
        Frame Finish(std::uint64_t map,std::uint64_t update,Word clientPlayer,const std::vector<Received>&);
        // At the start of the next observation, keep only creation history.
        bool RetirePublished(); // false if the creation history was revoked
        void Invalidate(); // may be signalled on another thread
    };
}
