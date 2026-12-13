#pragma once
#include "PortalLocalEnvironment.h"
#include "PortalStaticMetadata.h"
#include <memory>
#include <thread>

// Command qualification and local query exclusion. Verify the local survivor,
// live handle and participation before constructing a scope. No native object
// is pinned, no movement enabled, and no commit/replay history lives here.
namespace PortalParticipant
{
    using Domain = PortalStaticMetadata::Domain;
    using Version = PortalLocalEnvironment::Version;
    struct Key
    {
        std::uint64_t map = 0;
        std::uint32_t entityHandle = UINT32_MAX; // complete handle, including serial
        Domain domain = Domain::Client;
    };
    struct Execution
    {
        std::uint64_t invocation = 0; // producer's unique identity per execution
        std::int32_t commandNumber = 0;
        std::uint32_t predictionPass = 0;
    };
    struct Binding { Version version; unsigned entrySide = UINT32_MAX; };
    struct Access;
    class CommandScope;
    class Ticket
    {
    public:
        Ticket() = default;
    private:
        friend class Gate;
        friend class CommandScope;
        std::uint64_t gate_ = 0, revision_ = 0, serial_ = 0;
    };
    // Capture on the owner before exposing a protected binding to a writer.
    // Signal from any thread before invalidation, including deferred removal.
    // A signal covers all nested commands until a fresh Bind. It does not
    // pin an entity, stop a call in flight or authorize the actual write.
    class BindingRevocation
    {
    public:
        explicit operator bool() const noexcept;
        bool Revoke() const noexcept;
    private:
        friend class Gate;
        friend class PartitionChange;
        friend class QueryRead;
        std::shared_ptr<Access> access_;
    };
    class Gate
    {
    public:
        Gate();
        ~Gate();
        Gate(const Gate&) = delete;
        Gate& operator=(const Gate&) = delete;
        Gate(Gate&&) = delete;
        Gate& operator=(Gate&&) = delete;
        bool OnThread() const noexcept;
        // Even a rejected bind revokes old tickets. Only the owner thread mutates.
        bool Bind(const Binding&) noexcept;
        void Revoke() noexcept;
        BindingRevocation CaptureRevocation() noexcept;
        bool Current(const Ticket&, const Key&, const Execution&, const Binding&) const noexcept;
    private:
        friend class CommandScope;
        struct Active
        {
            Ticket ticket;
            Key key;
            Execution execution;
            std::uint64_t scope = 0; // also distinguishes invalid nested scopes
        };
        bool Bound() const noexcept;
        bool Advance() noexcept;
        const std::thread::id thread_;
        const std::uint64_t identity_;
        std::uint64_t revision_ = 0, nextScope_ = 0;
        bool bound_ = false, exhausted_ = false;
        std::shared_ptr<Access> access_;
        Binding binding_;
        Active active_;
    };
    // A single reader covers the whole provider call, including both domains
    // for a paired exit. Finish arbitrates result delivery against cancellation.
    class QueryRead
    {
    public:
        QueryRead(Gate&, const Ticket&, const Key&, const Execution&, const Binding&) noexcept;
        QueryRead(const QueryRead&) = delete;
        QueryRead& operator=(const QueryRead&) = delete;
        ~QueryRead() { Finish(); }
        explicit operator bool() const noexcept { return bool(access_); }
        bool Finish() noexcept;
    private:
        const std::thread::id thread_=std::this_thread::get_id();
        std::shared_ptr<Access> access_;
    };
    // Only for a cooperative writer BEFORE it mutates anything. Draining
    // means defer outside the callback. Never wait for your own query.
    // Ready concerns this binding only. Protect every affected binding and
    // exclude nondeferrable writes externally before admitting a read.
    class PartitionChange
    {
    public:
        enum class Status { Rejected, Draining, Ready };
        explicit PartitionChange(const BindingRevocation&) noexcept;
        PartitionChange(const PartitionChange&) = delete;
        PartitionChange& operator=(const PartitionChange&) = delete;
        ~PartitionChange();
        Status Poll() const noexcept;
        // Acknowledge only after the update and any deferred work have
        // finished. Abandoning a reserved change disables this Gate.
        bool Complete() noexcept;
    private:
        std::shared_ptr<Access> access_;
    };
    // Gate must outlive its scopes. Nested calls shadow, including invalid calls.
    // Bind/Revoke while nested prevents every old scope from restoring its parent.
    class CommandScope
    {
    public:
        CommandScope(Gate&, const Key&, const Execution&) noexcept;
        ~CommandScope();
        CommandScope(const CommandScope&) = delete;
        CommandScope& operator=(const CommandScope&) = delete;
        CommandScope(CommandScope&&) = delete;
        CommandScope& operator=(CommandScope&&) = delete;
        Ticket Get() const noexcept { return ticket_; }
    private:
        Gate& gate_;
        Gate::Active previous_;
        Ticket ticket_;
        std::uint64_t revision_ = 0, scope_ = 0;
        bool entered_ = false;
    };
}
