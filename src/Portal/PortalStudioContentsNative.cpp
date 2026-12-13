#include "PortalStudioCache.h"
#include "PortalStudioContents.h"
#include "PortalGroupNative.h"
#include <Windows.h>
namespace PortalStudioCache
{
    namespace S=PortalStudioContents;
    namespace
    {
        class Memory final:public PortalBsp::IMemoryReader
        {
        public:
            bool IsReadableRange(std::uintptr_t address,std::size_t bytes)const override
            {
                if(!address||!bytes||bytes>UINT32_MAX||address>UINT32_MAX-(bytes-1))return false;
                const auto end=std::uint64_t(address)+bytes;
                while(std::uint64_t(address)<end)
                {
                    MEMORY_BASIC_INFORMATION r{};
                    if(VirtualQuery(reinterpret_cast<void*>(address),&r,sizeof(r))!=sizeof(r)
                        ||r.State!=MEM_COMMIT||(r.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;
                    const auto next=std::uint64_t(reinterpret_cast<std::uintptr_t>(r.BaseAddress))+r.RegionSize;
                    if(next<=address)return false;if(next>=end)return true;address=std::uintptr_t(next);
                }
                return true;
            }
            bool Read(std::uintptr_t address,void* out,std::size_t bytes)const override
            {return IsReadableRange(address,bytes)&&PortalGroupNative::Copy(reinterpret_cast<void*>(address),out,unsigned(bytes));}
        };
    }
    bool Adapter::WithContents(std::uint16_t handle,const std::function<Use(const Header&,const S::Snapshot&)>& callback)
    {return WithContentsChecked(handle,{},callback);}
    bool Adapter::WithCurrentContents(std::uint16_t handle,const std::function<bool()>& current,
        const std::function<Use(const Header&,const S::Snapshot&)>& callback)
    {
        if(std::this_thread::get_id()!=thread_||active_||fault_)return false;
        if(!current){reason_="studio-resource-currentness-unavailable";return false;}
        return WithContentsChecked(handle,current,callback);
    }
    bool Adapter::WithContentsChecked(std::uint16_t handle,const std::function<bool()>& current,
        const std::function<Use(const Header&,const S::Snapshot&)>& callback,
        const std::function<bool()>& validateLocked)
    {
        if(std::this_thread::get_id()!=thread_||active_||fault_||!callback)return false;
        bool invalidated=false;
        auto live=[&]
        {
            if(!current)return true;
            try{if(current())return true;}catch(...){}
            invalidated=true;reason_="studio-resource-invalidated";return false;
        };
        Memory memory;S::Snapshot captured,latest;
        bool complete=WithChecked(handle,[&](const Header& h)
        {
            if(!live())return Use::Unavailable;
            captured=latest;
            const auto use=callback(h,captured);
            if(use==Use::Fault)return use; // retain native uncertainty/holdings
            return live()?use:Use::Unavailable;
        },[&](const Header&)
        {
            return live()&&S::Same(captured,latest)&&(!validateLocked||validateLocked());
        },[&](void* address,Header& h)
        {
            // Use the declared model length BEFORE the old metadata reads.
            // The ordinary With path keeps its existing verified boundary.
            if(!live())return false;
            const char* why=nullptr;
            if(!S::Capture(memory,reinterpret_cast<std::uintptr_t>(address),latest,why))
            {reason_=why;return false;}
            h={address,latest.Header().contents,latest.Header().surface};return live();
        },current);
        // WithChecked validates through Release while the adapter still
        // rejects recursive borrowing, including from the final predicate.
        if(invalidated&&!fault_)reason_="studio-resource-invalidated";
        return complete;
    }
}
