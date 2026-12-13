#pragma once
#include "PortalDynamicNative.h"
#include "PortalProductionEnvironment.h"
#include "PortalMemoryReader.h"
#include "PortalStudioDispatch.h"
#include "PortalClientInventory.h"
#include "PortalHostPrediction.h"

// Actual synchronous engine/filter provider. Query never retains Borrow,
// native entity/prop pointers, or callbacks, and never writes a native trace.
// Caller verifies frozen module identities, binds the native adapter to the
// SAME domain and holds the call open. An engine callback already used
// by the original trace is not a reusable filter, even before unlock.
namespace PortalDynamicProvider
{
    namespace D=PortalDynamicQuery;namespace S=D::S;namespace Q=D::Q;
    namespace P=PortalParticipant;namespace R=PortalParticipantQuery;
    namespace E=PortalProductionEnvironment;namespace N=PortalDynamicNative;
    enum class Scope {Unsupported,EngineRay,ListRay};
    // Only a filter created exclusively for this comparison may be called.
    // A null filter has the engine's fixed HitAll behavior with no callback.
    enum class FilterUse {Returned,Independent};
    struct ClientExit
    {
        // Optional local listen-server corroboration. The producer must
        // protect BOTH partitions and the delivery lifecycle synchronously.
        // Only the client may filter or clip. Do not attach on remote hosts.
        PortalClientInventory::Frame frame;
        N::Adapter* server=nullptr;
        std::uintptr_t serverModule=0;
        // Required only when consulting this witness. The exact publication
        // and the original normal-prediction command must both remain live.
        PortalHostPrediction::Permit prediction;
    };
    struct Inventory
    {
        std::uint64_t update=0;
        unsigned required=0,matched=0,localOnly=0;
        bool complete=false; // membership only, never a pose or movement proof
    };
    struct Borrow
    {
        Scope scope=Scope::Unsupported;
        void* filter=nullptr; // null is the original engine HitAll default
        FilterUse filterUse=FilterUse::Returned;
        std::uintptr_t participant=0; // actual command actor, not only its index
        std::uintptr_t engineModule=0,entityModule=0,clientList=0;
        std::function<bool()> current; // the actual native caller's active scope
        std::function<void()> nativeFailure; // permanently revoke the source
        // The caller must hold real synchronous protection for its entire
        // scope. Module pinning and the Owner stamp cannot supply it.
        PortalStudioDispatch::Modules studioModules;
        ClientExit exit;
    };
    struct Result
    {
        D::Result query;
        S::Result staticQuery; // evidence from the SAME actual-filter static pass
        S::TraceType type=S::TraceType::Everything;
        bool filterKnown=false,staticKnown=false,restartRequired=false;
        // Known holdings; false is not proof of absence when ownership is
        // uncertain after a native partial acquisition/cleanup fault.
        bool studioReferenceHeld=false,studioLockHeld=false,studioOwnershipUncertain=false;
        unsigned propFilters=0;
        Inventory inventory;
        const char* detail="not-started";
    };
    // The iterator may run under partition locks. Its memory reader must be
    // synchronous and non-reentrant. Borrow callbacks, filters and clips run
    // outside our traversal. The host still owns lifetime protection across
    // collection, validation and use, including direct release and reuse.
    // Capture the gate's binding revocation before a protected read. For a
    // cooperative writer reserve PartitionChange on every affected gate
    // before the first operation and defer while any query drains. Implicit
    // nondeferrable updates require external exclusion. Stop new borrows
    // until quiescent and bind afresh. A lost
    // network lifetime also needs independent publication revocation.
    // Value result only. CompleteValue does not certify C04, movement response
    // or the native engine's shortened-ray quantization. A client exit needs
    // an active prediction permit, matched delivery and independent evidence
    // for these exact bounds. Recheck the permit before later consumption.
    Result Query(E::Environment&,P::Gate&,const P::Ticket&,const R::Call&,const Borrow&,
        const E::CurrentSource&,const PortalBsp::IMemoryReader&,N::Adapter&);
    // Reacquire the server entity from its complete handle outside commands.
    // No command filter, previous collider or old model pointer is retained.
    struct StudioPreparation
    {
        PortalStudioDispatch::Modules modules;
        std::uintptr_t serverModule=0;
    };
    E::SG::Report PrepareStudio(E::Environment&,const P::Binding&,const E::CurrentSource&,
        const StudioPreparation&,const PortalBsp::IMemoryReader&,N::Adapter&,PortalStaticNative::Extractor&,const E::SG::Persist&);
}
