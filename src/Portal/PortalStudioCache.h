#pragma once
#include <cstdint>
#include <functional>
#include <thread>
namespace PortalStudioContents {class Snapshot;}
namespace PortalStudioGeometry {struct Input;}
namespace PortalStudioLifetime {class Observer;}
namespace PortalStaticNative {struct Extractor;}

// Frozen x86 MDLCache004 borrow. Model references and frame locks serve different
// lifetimes. Neither permits asynchronous use or prevents explicit Flush/reload.
// The caller still owns the synchronous Source/entity/map scope.
namespace PortalStudioCache
{
    struct Header {void* address=nullptr;std::uint32_t contents=0;std::uint16_t surface=0;};
    enum class Use {Complete,Unavailable,Fault};
    struct Endpoints
    {
        void* object=nullptr;void** table=nullptr;void* add=nullptr;void* release=nullptr;
        void* ref=nullptr;void* header=nullptr;void* begin=nullptr;void* end=nullptr;
        void* collide=nullptr;void* collideEx=nullptr;
    };
    namespace Detail
    {
        // MDLCache004 model data identity for this synchronous call only.
        bool ReadEntry(void* cache,std::uint16_t handle,std::uintptr_t& data);
    }
    class Adapter
    {
    public:
        Adapter()=default;
        // Controlled ABI replay only. Product Bind checks singleton/table/RVAs;
        // its caller must verify the frozen datacache module identity first.
        explicit Adapter(Endpoints calls):calls_(calls){}
        Adapter(const Adapter&)=delete;Adapter& operator=(const Adapter&)=delete;
        bool Bind(void* object,std::uintptr_t module);
        // Header never escapes this callback. Success includes completed cleanup.
        bool With(std::uint16_t handle,const std::function<Use(const Header&)>&,
            const std::function<bool()>& current={});
        // Preparation-only copied contents in the SAME reference/lock scope.
        // Revalidated after the callback and GetStudioHdr, before EndLock.
        // No resource generation/currentness guarantee across cleanup/reload.
        bool WithContents(std::uint16_t handle,
            const std::function<Use(const Header&,const PortalStudioContents::Snapshot&)>&);
        // Preparation publication requires a currentness predicate through
        // EndLock/Release. The predicate must cover real resource mutations;
        // this adapter does not install or certify that observation itself.
        bool WithCurrentContents(std::uint16_t handle,const std::function<bool()>& current,
            const std::function<Use(const Header&,const PortalStudioContents::Snapshot&)>&);
        // Explicit synchronous protection by the caller is required in
        // addition to revocation. No collision pointer escapes the borrow.
        bool CopyLegacy(PortalStudioGeometry::Input&,const PortalStudioLifetime::Observer&,
            PortalStaticNative::Extractor&,const std::function<bool()>& current);
        bool Faulted()const{return fault_;}
        bool HoldsReference()const{return reference_;}
        bool HoldsLock()const{return locked_;}
        bool Uncertain()const{return uncertain_;}
        const char* Reason()const{return reason_;}
    private:
        bool WithContentsChecked(std::uint16_t,const std::function<bool()>&,
            const std::function<Use(const Header&,const PortalStudioContents::Snapshot&)>&,
            const std::function<bool()>& validateLocked={});
        bool WithChecked(std::uint16_t,const std::function<Use(const Header&)>&,
            const std::function<bool(const Header&)>&,const std::function<bool(void*,Header&)>&,
            const std::function<bool()>&);
        bool SameEntry(std::uint16_t handle,std::uintptr_t data);
        bool ReleaseHeld(std::uint16_t handle,std::uintptr_t data);
        bool Current()const;
        bool CheckHeld();
        bool Poison(const char*,bool uncertain);
        Endpoints calls_;
        std::thread::id thread_=std::this_thread::get_id();
        bool active_=false,fault_=false,reference_=false,locked_=false,uncertain_=false;
        const char* reason_="studio-cache-not-bound";
    };
}
