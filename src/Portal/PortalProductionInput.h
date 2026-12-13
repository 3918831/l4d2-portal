#pragma once
#include "PortalProductionSnapshot.h"
#include <memory>
#include <mutex>
#include <string_view>

// Immutable VALUE publication. This owns no native models and certifies no
// movement, filter or physics capability. Build/Owner still validate geometry.
namespace PortalProductionInput
{
    namespace P=PortalProductionSnapshot;
    struct Context
    {
        PortalStaticQuery::Version version;
        std::string_view mapName; // synchronous observation; Begin takes its own copy
        std::array<PortalGroupGeometry::Frame,2> render;
        std::uint32_t thread=0;
    };
    struct Identity;
    class Store;
    class Ticket
    {
        friend class Store;
        std::weak_ptr<const Identity> identity_;
        std::uint64_t revision_=0;
    };
    class Lease
    {
    public:
        // Having values is NOT permission to query. Always check Store::Current
        // against a freshly observed context in the synchronous consumer scope.
        explicit operator bool()const noexcept{return bool(input_);}
        const P::Input* operator->()const noexcept{return input_.get();}
        const P::Input& operator*()const{return *input_;}
    private:
        friend class Store;
        std::shared_ptr<const P::Input> input_;
        std::weak_ptr<const Identity> identity_;
        std::uint64_t revision_=0;
    };
    class Store
    {
    public:
        Store();
        Store(const Store&)=delete;
        Store& operator=(const Store&)=delete;
        Ticket Begin(const Context&) noexcept;
        bool Publish(const Ticket&,const P::Input&) noexcept;
        Lease Acquire()const noexcept;
        bool Current(const Lease&,const Context&)const noexcept;
        void Revoke() noexcept;
        void Poison() noexcept;
    private:
        bool Advance() noexcept;
        mutable std::mutex mutex_;
        const std::shared_ptr<const Identity> identity_;
        std::uint64_t revision_=0;
        bool collecting_=false,poisoned_=false;
        std::string mapName_;
        Context context_;
        std::shared_ptr<const P::Input> input_;
    };
}
