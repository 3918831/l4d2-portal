#pragma once
#include "PortalClientPopulation.h"
#include <deque>

// Local listen server only. Both observations must belong to one protected
// connection generation. No channel access, traffic capture or native calls.
namespace PortalLocalDelivery
{
    namespace D=PortalClientDelivery;
    namespace P=PortalClientPopulation;
    namespace I=PortalClientInventory;
    using Word=I::Word;
    constexpr unsigned limit=128; // bounded observer storage, not engine eviction policy

    enum class Path {Unknown,LocalPrimary};
    struct Endpoint
    {
        std::uint64_t map=0,generation=0;
        Word slot=UINT32_MAX;
        Path path=Path::Unknown;
    };
    // Observations of the completed PacketEntities values only. bytes is
    // the minimal byte span enclosing the body, with up to 7 surrounding
    // bits on either side. Send and receive offsets may differ.
    struct Image
    {
        Word tick=0;
        int from=0; // -1 for full, otherwise an exact client frame tick
        Word maximum=0,updated=0,baseline=0;
        bool updateBaseline=false;
        Word first=0,bits=0;
        std::vector<unsigned char> bytes;
    };
    // Includes bounds, independent offsets and only the actual body bits.
    bool SameImage(const Image&,const Image&);
    enum class Outcome {Unknown,Committed};
    struct Emission
    {
        Endpoint endpoint;
        Outcome outcome=Outcome::Unknown;
        D::Pack pack;
        Image image;
    };

    class Ledger
    {
        const Endpoint endpoint_;
        const std::thread::id owner_=std::this_thread::get_id();
        std::mutex mutex_;
        D::Receiver receiver_;
        std::uint64_t serial_=0;
        Word high_=0;
        struct Item {D::Pack pack;Image image;};
        std::deque<Item> pending_;
        std::vector<Word> accepted_;
        D::Key active_;
        int from_=0;
        bool borrowing_=false,producing_=false;
        std::atomic<bool> permitted_{false};
        bool Match(D::Key)const;
        bool Fail();
    public:
        // Construct on the client owner thread. Replace on map, player
        // slot, local stream or route change, invalidating the old ledger.
        explicit Ledger(Endpoint route):endpoint_(route){}
        // May run on the server worker. Only a successful, non-overflowing
        // ordinary send can be committed. The issuer supplies no update id.
        bool Record(const Emission&);
        using Reader=std::function<bool(D::Pack&,const D::Receiver::Current&)>;
        // Synchronous guarded pack read. Invalidation must interrupt both
        // production and consumption, even from a different thread.
        bool Observe(Endpoint,Outcome,const Image&,const Reader&);
        bool RetirePublished(Endpoint); // preserve pending records and accepted bases
        // Before any receive preprocessing. A zero update means rejection.
        D::Key Begin(Endpoint,const Image&);
        // Notify synchronously at every networked list transition. A queue
        // request or an EnterPVS header cannot issue a lifetime receipt.
        bool MayRelease(P::Event);
        bool Registration(const PortalBsp::IMemoryReader&,P::Event,const P::Witness&);
        bool Returned(D::Key,D::Stage);
        // Only after successful ordinary processing and NetworkEnd return.
        I::Frame Finish(const PortalBsp::IMemoryReader&,P::Borrow,const P::Access&);
        void Invalidate(Word through=0); // also retire a known failed tick
    };
}
