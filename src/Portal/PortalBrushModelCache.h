#pragma once
#include "PortalBrushModelQuery.h"
#include <memory>
#include <thread>

// Values owned by ProductionEnvironment, not a second native model Owner.
// The caller's current check covers SAME source/map, frozen module and map
// thread. Immutable map payload is a lifetime contract, NOT an unload lock.
namespace PortalBrushModelCache
{
    namespace B=PortalBrushModelQuery;
    enum class Status {Idle,Pending,Ready,Unavailable,Stale,Busy,WrongThread};
    struct Report
    {
        Status status=Status::Idle;const char* reason="idle";
        unsigned index=0;std::size_t observedBytes=0;
    };
    class Cache
    {
    public:
        explicit Cache(unsigned capacity=16):capacity_(capacity){}
        Cache(const Cache&)=delete;Cache& operator=(const Cache&)=delete;
        void Clear();
        unsigned Pending()const;
        // At most one bounded Capture/Prepare. Call OUTSIDE trace callbacks.
        // Failure is remembered until Clear; no automatic per-frame retry.
        Report PrepareNext(const PortalBsp::IMemoryReader&,const std::function<bool()>& current);
        // Lookup/query or enqueue only: never builds topology. Transactional
        // output, original full hull and copied metadata, no native attribution.
        Status Query(const PortalBsp::IMemoryReader&,std::uintptr_t engine,unsigned index,std::uint64_t map,
            const B::G::Pose&,const B::Q::Ray&,B::Q::Word,const std::function<bool()>& current,B::Result&);
    private:
        struct Entry
        {
            std::uintptr_t engine=0;unsigned index=0;std::uint64_t map=0;
            Status status=Status::Pending;
            // Opaque comparison bytes only. Never used as a read address or
            // lifetime permission; all resource reads use a fresh Capture.
            std::vector<unsigned char> identity;
            std::shared_ptr<const B::Model> model;
        };
        bool Current(std::uint64_t,const std::function<bool()>&)const;
        const std::thread::id thread_=std::this_thread::get_id();
        unsigned capacity_;std::uint64_t revision_=0;bool busy_=false,disabled_=false;
        std::vector<Entry> entries_;
    };
}
