#pragma once
#include "PortalMemoryReader.h"
#include "PortalStaticMetadata.h"

namespace PortalClientRemoval {class Window;}

namespace PortalNativeEntityIdentity
{
    struct Result
    {
        bool complete=false;
        std::uint32_t handle=UINT32_MAX;
        const char* reason="not-read";
        std::uint32_t primary=0; // equality stamp only, never a new read source
    };
    // Owner-thread, currently borrowed entity only. Caller must first validate
    // the frozen module identity; the slot is checked even for a copied VMT.
    // Reads the complete packed handle twice. When a sibling accessor was
    // already checked, require its exact primary table for both reads.
    Result Read(const PortalBsp::IMemoryReader&,std::uintptr_t entity,
        std::uintptr_t module,PortalStaticMetadata::Domain,std::uint32_t expectedTable=0);

    enum class LookupStatus {Unavailable,Missing,Found};
    struct Lookup
    {
        LookupStatus status=LookupStatus::Unavailable;
        std::uintptr_t entity=0;
        std::uint32_t handle=UINT32_MAX;
        const char* reason="not-read";
        std::uint32_t primary=0;
    };
    // Frozen client VClientEntityList003 lookup, including its full serial test.
    // Same-thread current-map borrowing remains the caller's responsibility.
    // The address is only a synchronous borrow; re-resolve after callbacks.
    // This is NOT a server lookup or a client/server network-serial conversion.
    Lookup ResolveClient(const PortalBsp::IMemoryReader&,std::uintptr_t listInterface,
        std::uintptr_t module,std::uint32_t fullHandle);
    // Already-known player, world and optional subject (or a single final
    // member). Checks one live list around every slot and primary identity.
    // No borrow escapes this check or spans a filter, clip or source callback.
    struct ClientBinding {std::uint32_t handle;std::uintptr_t entity;std::uint32_t primary=0;};
    enum class ClientStatus {Changed,QueueChanged,LifetimeUnavailable,Current};
    struct ClientCheck {ClientStatus status=ClientStatus::Changed;unsigned index=0;};
    ClientCheck CheckClients(const PortalBsp::IMemoryReader&,std::uintptr_t listInterface,
        std::uintptr_t module,const PortalClientRemoval::Window&,const ClientBinding*,unsigned count);
    // Frozen server g_pEntityList and initialized CGlobalEntityList. Performs
    // the server full-serial lookup, not IServerTools' network-serial bridge.
    // Caller verifies server module identity and the same-thread/map scope.
    Lookup ResolveServer(const PortalBsp::IMemoryReader&,std::uintptr_t module,
        std::uint32_t fullHandle);
    // Only during a protected server snapshot. Recover the full serial from
    // the authoritative slot, then require the entity to report that handle.
    // Never reconstruct the high bits from the ten-bit snapshot serial.
    Lookup ResolveServerNetworkSlot(const PortalBsp::IMemoryReader&,std::uintptr_t module,
        std::uint32_t index);
}
