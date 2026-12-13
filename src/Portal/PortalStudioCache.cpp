#include "PortalStudioCache.h"
#include "PortalGroupNative.h"
#include <Windows.h>

namespace PortalStudioCache
{
    namespace B=PortalGroupNative;
    namespace
    {
        static_assert(sizeof(void*)==4,"Frozen MDLCache004 x86 boundary");
        bool Count(void* function,void* object,std::uint16_t handle,int& out)
        {
            __try{out=reinterpret_cast<int(__thiscall*)(void*,std::uint16_t)>(function)(object,handle);return true;}
            __except(EXCEPTION_EXECUTE_HANDLER){return false;}
        }
        bool Lock(void* function,void* object)
        {
            __try{reinterpret_cast<void(__thiscall*)(void*)>(function)(object);return true;}
            __except(EXCEPTION_EXECUTE_HANDLER){return false;}
        }
        bool Studio(void* function,void* object,std::uint16_t handle,void*& out)
        {
            __try{out=reinterpret_cast<void*(__thiscall*)(void*,std::uint16_t)>(function)(object,handle);return true;}
            __except(EXCEPTION_EXECUTE_HANDLER){return false;}
        }
        bool Metadata(void* address,Header& h)
        {
            const auto p=reinterpret_cast<std::uintptr_t>(address);h.address=address;
            return p&&p<=UINT32_MAX-0x18e&&B::Copy(reinterpret_cast<void*>(p+0x14c),&h.contents,4)
                &&B::Copy(reinterpret_cast<void*>(p+0x18c),&h.surface,2);
        }
        struct Active {bool& value;explicit Active(bool& v):value(v){value=true;}~Active(){value=false;}};
    }
    bool Detail::ReadEntry(void* cache,std::uint16_t handle,std::uintptr_t& data)
    {
        // Frozen afb0/afd0/d8c0 and ea90 all select the same 16-byte
        // dictionary entry. The backing array itself may move on growth.
        const auto base=reinterpret_cast<std::uintptr_t>(cache);
        std::uintptr_t dict=0;
        if(!base||base>UINT32_MAX-0x2f||handle==0xffff
            ||!B::Copy(reinterpret_cast<void*>(base+0x2c),&dict,4)||!dict)return false;
        const auto slot=std::uint64_t(dict)+16u*handle+12u;
        return slot<=UINT32_MAX-3&&B::Copy(reinterpret_cast<void*>(std::uintptr_t(slot)),&data,4)&&data;
    }
    bool Adapter::SameEntry(std::uint16_t handle,std::uintptr_t data)
    {
        // Small explicit test endpoints can omit the collision dictionary.
        // Product Bind always supplies the extended collision getter.
        if(!data)return true;
        std::uintptr_t actual=0;
        if(Detail::ReadEntry(calls_.object,handle,actual)&&actual==data)return true;
        reason_="studio-cache-entry-changed";
        if(reference_||locked_)return Poison(reason_,true);
        return false;
    }
    bool Adapter::Current()const
    {
        void** table=nullptr;void* slots[28]{};
        if(!calls_.object||!calls_.table||!B::Copy(calls_.object,&table,4)||table!=calls_.table
            ||!B::Copy(table,slots,sizeof(slots)))return false;
        return calls_.add&&slots[7]==calls_.add&&calls_.release&&slots[8]==calls_.release
            &&calls_.ref&&slots[9]==calls_.ref&&calls_.header&&slots[10]==calls_.header
            &&calls_.begin&&slots[26]==calls_.begin&&calls_.end&&slots[27]==calls_.end;
    }
    bool Adapter::Bind(void* object,std::uintptr_t module)
    {
        if(std::this_thread::get_id()!=thread_||active_||fault_)return false;
        calls_={};reason_="studio-cache-invalid-binding";
        if(!module||module>UINT32_MAX-0x3df08||reinterpret_cast<std::uintptr_t>(object)!=module+0x3df08)return false;
        calls_={object,reinterpret_cast<void**>(module+0x2ad14),reinterpret_cast<void*>(module+0xafb0),
            reinterpret_cast<void*>(module+0xd8c0),reinterpret_cast<void*>(module+0xafd0),
            reinterpret_cast<void*>(module+0x10070),reinterpret_cast<void*>(module+0x5a40),reinterpret_cast<void*>(module+0x5a70),
            reinterpret_cast<void*>(module+0xd590),reinterpret_cast<void*>(module+0xea90)};
        if(!Current()){calls_={};return false;}
        reason_="studio-cache-bound";return true;
    }
    bool Adapter::Poison(const char* why,bool uncertain)
    {fault_=true;uncertain_=uncertain;reason_=why;return false;}
    bool Adapter::CheckHeld()
    {return Current()||Poison("studio-cache-binding-changed",true);}
    bool Adapter::With(std::uint16_t handle,const std::function<Use(const Header&)>& callback,
        const std::function<bool()>& current)
    {return WithChecked(handle,callback,{},{},current);}
    bool Adapter::ReleaseHeld(std::uint16_t handle,std::uintptr_t data)
    {
        // Only known acquisitions may be unwound. A stale read still owns its
        // reference, but it may not take a new lock or call a loading getter.
        if(fault_||!reference_||!CheckHeld()||!SameEntry(handle,data))return false;
        if(locked_)
        {
            if(!Lock(calls_.end,calls_.object))return Poison("studio-cache-end-fault",true);
            locked_=false;if(!CheckHeld()||!SameEntry(handle,data))return false;
        }
        int refs=0,released=0;
        if(!Count(calls_.ref,calls_.object,handle,refs))return Poison("studio-cache-ref-fault",true);
        if(!CheckHeld()||!SameEntry(handle,data))return false;
        if(refs<1||refs>32767)return Poison("studio-cache-release-invalid-ref",true);
        if(!Count(calls_.release,calls_.object,handle,released))return Poison("studio-cache-release-fault",true);
        reference_=false;
        if(released!=refs-1)return Poison("studio-cache-release-inconsistent",true);
        if(!CheckHeld())return false;
        if(!released){reason_="studio-cache-model-retired";return false;}
        return SameEntry(handle,data);
    }
    bool Adapter::WithChecked(std::uint16_t handle,const std::function<Use(const Header&)>& callback,
        const std::function<bool(const Header&)>& validate,const std::function<bool(void*,Header&)>& readHeader,
        const std::function<bool()>& current)
    {
        if(std::this_thread::get_id()!=thread_||active_||fault_)return false;
        reason_="studio-cache-unavailable";
        if(handle==0xffff||!callback||!Current())return false;
        auto metadata=[&](void* address,Header& value)
        {
            if(!readHeader)return Metadata(address,value);
            try{return readHeader(address,value);}
            catch(...){reason_="studio-cache-metadata-read-exception";return false;}
        };
        Active active(active_);int refs=0,added=0;
        std::uintptr_t data=0;
        if(calls_.collideEx&&!Detail::ReadEntry(calls_.object,handle,data))
        {reason_="studio-cache-entry-unavailable";return false;}
        auto live=[&]{
            if(!SameEntry(handle,data))return false;
            if(!current)return true;
            bool ok=false;
            try{ok=current();}catch(...){}
            if(!Current())return Poison("studio-cache-binding-changed",reference_||locked_);
            if(!SameEntry(handle,data))return false;
            if(!ok)reason_="studio-resource-invalidated";
            return ok;
        };
        if(!live())return false;
        if(!Count(calls_.ref,calls_.object,handle,refs))return Poison("studio-cache-ref-fault",false);
        if(!CheckHeld()||!live())return false;
        // Retail AddRef increments a signed 16-bit field, without saturation.
        if(refs<1||refs>=32767){reason_="studio-cache-ref-unavailable";return false;}
        if(data&&current)
        {
            // The liveness predicate may itself call a getter. Confirm the
            // count from the actual entry before the unguarded increment.
            std::int16_t confirmed=0;
            if(data>UINT32_MAX-5||!B::Copy(reinterpret_cast<void*>(data+4),&confirmed,2)||confirmed!=refs)
            {reason_="studio-cache-ref-changed";return false;}
        }
        if(!Count(calls_.add,calls_.object,handle,added))return Poison("studio-cache-add-fault",true);
        if(added!=refs+1)return Poison("studio-cache-add-inconsistent",true);
        reference_=true;if(!CheckHeld())return false;
        if(!live()){ReleaseHeld(handle,data);return false;}
        // BeginLock calls three frame-cache sections. A native exception may
        // leave a partial acquisition: an unconditional EndLock is not valid.
        if(!Lock(calls_.begin,calls_.object))return Poison("studio-cache-begin-fault",true);
        locked_=true;if(!CheckHeld())return false;
        if(!live()){ReleaseHeld(handle,data);return false;}
        Header before;void* address=nullptr;
        if(!Studio(calls_.header,calls_.object,handle,address))return Poison("studio-cache-header-fault",true);
        if(!CheckHeld())return false;
        bool complete=false;reason_="studio-cache-header-unavailable";
        if(live()&&metadata(address,before))
        {
            Use use=Use::Unavailable;reason_="studio-cache-callback-unavailable";
            try{use=callback(before);}catch(...){reason_="studio-cache-callback-exception";}
            if(use==Use::Fault)return Poison("studio-cache-callback-fault",true);
            if(!CheckHeld())return false;
            if(use==Use::Complete&&live())
            {
                // The callback can retire a model. Verify our reference still
                // exists before calling GetStudioHdr on its handle again.
                if(!Count(calls_.ref,calls_.object,handle,refs))return Poison("studio-cache-ref-fault",true);
                if(!CheckHeld())return false;
                if(refs<1||refs>32767)return Poison("studio-cache-borrow-lost",true);
                if(!live()){ReleaseHeld(handle,data);return false;}
                if(!Studio(calls_.header,calls_.object,handle,address))return Poison("studio-cache-header-fault",true);
                if(!CheckHeld())return false;
                if(!live()){ReleaseHeld(handle,data);return false;}
                Header after;complete=metadata(address,after)&&after.address==before.address
                    &&after.contents==before.contents&&after.surface==before.surface;
                reason_=complete?"studio-cache-complete":"studio-cache-header-changed";
                if(complete&&validate)
                {
                    // Extra copied data is rechecked AFTER the native header
                    // reacquisition, while the same reference/lock is held.
                    try{complete=validate(after);}catch(...){complete=false;}
                    if(!complete)reason_="studio-cache-contents-changed";
                }
            }
        }
        return ReleaseHeld(handle,data)&&complete&&live();
    }
}
