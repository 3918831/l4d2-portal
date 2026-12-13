#pragma once
#include "PortalServerSnapshot.h"

namespace PortalLocalSubmission { class Observer; }

// Offline adapter for one ordinary listen-server player. No native calls or
// live subscription. Host supplies the actual successful transition, local
// route, verified modules and protected intervals covering all mutations.
namespace PortalLocalRoute
{
    namespace L=PortalLocalDelivery;
    namespace D=PortalClientDelivery;
    namespace P=PortalClientPopulation;
    using Memory=PortalBsp::IMemoryReader;
    using Current=D::Receiver::Current;
    using W=L::Word;
    struct Client
    {
        std::uint64_t map=0;
        L::Path path=L::Path::Unknown;
        std::uintptr_t engine=0,state=0;
    };
    struct Delivery
    {
        Client base;
        std::uintptr_t handler=0; // independent message-handler subobject
    };

    // One outer dispatch to the local primary. Its lifetime can span
    // several entity updates, or none. A late abort must identify the
    // original dispatch even if all frame numbers have since repeated.
    class Packet
    {
        friend class Link;
        std::uint64_t generation_=0,serial_=0;
    public:
        explicit operator bool()const{return serial_!=0;}
    };

    class Link final
    {
        friend class Owner;
        friend class PortalLocalSubmission::Observer;
        std::atomic<bool> sending_{false};
        enum class Phase {Starting,Binding,Live,Closed};
        std::atomic<Phase> phase_{Phase::Starting};
        const std::uint64_t generation_;
        const std::thread::id owner_=std::this_thread::get_id();
        explicit Link(std::uint64_t generation):generation_(generation){}
        // Immutable after release to Live. Never retain a dereferenceable
        // host pointer. Reuse at the same address needs a new generation.
        D::Instance engine_,client_,recipient_;
        L::Endpoint endpoint_;
        W spawn_=0,capacity_=0;
        std::unique_ptr<L::Ledger> book_;
        // Only read or changed on the client owner thread.
        bool borrowing_=false;
        std::uint64_t borrowRevision_=0;
        std::atomic<std::uint64_t> revision_{0};
        W last_=0;
        // Serialize final handoff against an abort. Never hold this lock
        // across host reads or callbacks. Only the owner writes step_/key_.
        std::mutex packetMutex_;
        std::uint64_t nextPacket_=0,activePacket_=0;
        enum class Step {Empty,Reading,Restored,Processed,Between};
        Step step_=Step::Empty;
        D::Key key_;
        struct Removal {W handle;D::Instance entity,client,list;};
        std::vector<Removal> removing_;
        bool Matches(Packet)const;
        bool SameMessage(D::Key)const;
        bool EnterPacket(Packet);
        bool EnterEvent();
        bool StartMessage(Packet);
        D::Key CompleteBegin(D::Key);
        bool Collect(Packet,const Memory&,Delivery,P::Borrow,const P::Access&,const Current&,L::I::Frame*);
        void InvalidateLocked(W);
        bool Live()const{return phase_.load()==Phase::Live;}
        bool Enter();
        bool Sample(const Memory&,Delivery,const Current&,W& stage,W& tick,W& delta);
        bool Accepts(const L::Image&,W stage,W tick,W delta)const;
        bool ConfirmRecipient(const Memory&,const PortalServerSnapshot::Borrow&,const Current&);
        bool Reject();
        void InvalidateThrough(W);
    public:
        // A Link belongs to exactly one invocation of SPAWN. Attach after
        // successful primary return under simultaneous client/server coverage.
        bool Bind(const Memory&,Client,const Current&);
        L::Endpoint Endpoint()const{return Live()?endpoint_:L::Endpoint{};}
        // Low-level pairing for already checked images. The observation
        // boundary in PortalLocalSubmission derives both images separately.
        bool Commit(const Memory&,PortalServerSnapshot::Borrow,L::Outcome,const L::Image&,const Current&);
        Packet PacketStart();
        bool Abort(Packet); // any thread, before invalidating dispatch storage
        bool EmptyEnd(Packet); // successful dispatch with no entity updates
        // Begin before preprocessing. Processed only after successful
        // ordinary entity processing, including its base-class acceptance.
        D::Key Begin(Packet,const Memory&,Delivery,const L::Image&,const Current&);
        // At network Release entry, while the original handle is still
        // valid. Outside an expected update, revoke before reading anything.
        bool BeforeRelease(const Memory&,P::Event,const P::Witness&);
        bool Registration(const Memory&,P::Event,const P::Witness&);
        bool Returned(D::Key,D::Stage);
        bool Processed(Packet,const Memory&,Delivery,D::Key,const Current&);
        // Reborrow the accepted frame before another update in this dispatch.
        // Advance only establishes the intermediate base. PacketEnd runs
        // after the real outer return and is the sole publishing operation.
        bool Advance(Packet,const Memory&,Delivery,P::Borrow,const P::Access&,const Current&);
        L::I::Frame PacketEnd(Packet,const Memory&,Delivery,P::Borrow,const P::Access&,const Current&);
        void Invalidate(); // missed delivery, same route, require a full update
        void Close(); // irreversible, including while binding or copying
    };

    class Owner final
    {
        const std::thread::id owner_=std::this_thread::get_id();
        std::mutex mutex_;
        std::shared_ptr<Link> current_;
    public:
        // At the start of primary SPAWN, before issuing any new callbacks.
        // Each callback captures its own Link, never looks up the latest one.
        std::shared_ptr<Link> Start();
        // Before reconnect, client clear, server-info replacement, level
        // change, loss of coverage or shutdown. Late callbacks close their
        // captured Link only, never another connection's owner.
        void Stop();
        ~Owner(){Stop();}
    };
}
