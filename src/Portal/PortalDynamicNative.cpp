#include "PortalDynamicNative.h"
#include "PortalGroupNative.h"
#include <Windows.h>
#include <cmath>
#include <cstring>

namespace PortalDynamicNative
{
    namespace N=PortalGroupNative;
    static_assert(sizeof(void*)==4&&sizeof(Q::Vec)==12,"Frozen x86 native boundary");
    namespace
    {
        bool Finite(float v){return std::isfinite(v)&&std::fabs(v)<1e6f;}
        bool Valid(const Q::Vec& v){return Finite(v.x)&&Finite(v.y)&&Finite(v.z);}
        struct Enumerator
        {
            const std::function<bool(std::uintptr_t)>& visitor;
            bool stopped=false,exception=false;
            explicit Enumerator(const std::function<bool(std::uintptr_t)>& v):visitor(v){}
            // No virtual destructor: native IEntityEnumerator has only slot0.
            virtual bool EnumEntity(void* entity)
            {
                if(stopped)return false;
                try{stopped=!visitor(reinterpret_cast<std::uintptr_t>(entity));}
                catch(...){exception=stopped=true;}
                return !stopped;
            }
        };
        struct Bounds
        {
            unsigned char before[16];Q::Vec value;unsigned char after[16];
            explicit Bounds(const Q::Vec& v){std::memset(this,0xa5,sizeof(*this));value=v;}
            bool Good(const Q::Vec& original)const
            {
                for(unsigned i=0;i<16;++i)if(before[i]!=0xa5||after[i]!=0xa5)return false;
                return !std::memcmp(&value,&original,sizeof(value));
            }
        };
        using EnumFn=void(__thiscall*)(void*,const Q::Vec&,const Q::Vec&,Enumerator*);
        using ClipFn=void(__thiscall*)(void*,const Q::Ray&,Q::Word,void*,Q::Trace*);
        bool EnumCall(Endpoints calls,const Q::Vec& low,const Q::Vec& high,Enumerator* enumerator)
        {
            __try{reinterpret_cast<EnumFn>(calls.enumerateBox)(calls.engine,low,high,enumerator);return true;}
            __except(EXCEPTION_EXECUTE_HANDLER){return false;}
        }
        bool ClipCall(Endpoints calls,const Q::Ray& ray,Q::Word mask,void* collideable,Q::Trace* out)
        {
            __try{reinterpret_cast<ClipFn>(calls.clipRay)(calls.engine,ray,mask,collideable,out);return true;}
            __except(EXCEPTION_EXECUTE_HANDLER){return false;}
        }
        struct FilterState {std::uintptr_t table=0;void* slots[2]{};};
        bool FilterSnapshot(void* object,FilterState& out)
        {
            return N::Copy(object,&out.table,4)&&out.table&&out.table<=UINT32_MAX-8
                &&N::Copy(reinterpret_cast<void*>(out.table),out.slots,sizeof(out.slots))
                &&out.slots[0]&&out.slots[1];
        }
        bool FilterUnchanged(void* object,const FilterState& before)
        {
            FilterState after;
            return FilterSnapshot(object,after)&&before.table==after.table
                &&before.slots[0]==after.slots[0]&&before.slots[1]==after.slots[1];
        }
        // Frozen engine TraceRay caller: no destructor slot; slot0 bool with
        // entity/mask, slot1 enum with no stack arguments. Keep all mask bits.
        using FilterTypeFn=int(__thiscall*)(void*);
        using FilterHitFn=bool(__thiscall*)(void*,void*,Q::Word);
        bool TypeCall(void* function,void* object,int& out)
        {
            __try{out=reinterpret_cast<FilterTypeFn>(function)(object);return true;}
            __except(EXCEPTION_EXECUTE_HANDLER){return false;}
        }
        bool HitCall(void* function,void* object,void* entity,Q::Word mask,bool& out)
        {
            __try{out=reinterpret_cast<FilterHitFn>(function)(object,entity,mask);return true;}
            __except(EXCEPTION_EXECUTE_HANDLER){return false;}
        }
        bool Name(Q::Word address,std::string& output)
        {
            std::string name;
            for(unsigned i=0;i<=128;++i)
            {
                char c=0;
                if(address>UINT32_MAX-i||!N::Copy(reinterpret_cast<const void*>(address+i),&c,1))return false;
                if(!c){output=std::move(name);return true;}
                name+=c;
            }
            return false;
        }
    }
    bool Adapter::Ready()const
    {return std::this_thread::get_id()==thread_&&!fault_&&calls_.engine&&calls_.enumerateBox&&calls_.clipRay;}
    bool Adapter::PairedWith(const Adapter& server,std::uintptr_t module)const
    {
        return module&&Ready()&&server.Ready()&&calls_.engine!=server.calls_.engine
            &&calls_.partition==Partition::Client&&server.calls_.partition==Partition::Server
            &&boundModule_==server.boundModule_&&(!boundModule_||boundModule_==module);
    }
    bool Adapter::Bind(void* engine,std::uintptr_t module,P::Domain domain)
    {
        if(std::this_thread::get_id()!=thread_||fault_||depth_)return false;
        if(revision_==UINT64_MAX){fault_=true;reason_="binding-revision-exhausted";return false;}
        ++revision_;
        calls_={};boundModule_=0;reason_="invalid-binding";
        if(!engine||!module||module>UINT32_MAX-0x179ff0||(domain!=P::Domain::Client&&domain!=P::Domain::Server))return false;
        std::uintptr_t table=0,slots[28]{};
        if(!N::Copy(engine,&table,4)||!table||!N::Copy(reinterpret_cast<void*>(table),slots,sizeof(slots)))return false;
        const auto collideable=domain==P::Domain::Client?0x1774f0u:0x177540u;
        const auto mask=domain==P::Domain::Client?0x177570u:0x177580u;
        if(slots[4]!=module+0x179ff0||slots[10]!=module+0x177f30
            ||slots[12]!=module+collideable||slots[27]!=module+mask)return false;
        calls_={engine,reinterpret_cast<void*>(slots[10]),reinterpret_cast<void*>(slots[4]),
            reinterpret_cast<void*>(module+0x178d70),reinterpret_cast<void*>(module+0x1777c0)};
        calls_.partition=domain==P::Domain::Client?Partition::Client:Partition::Server;
        boundModule_=module;reason_="bound";return true;
    }
    D::Enumeration Adapter::Enumerate(const Q::Vec& low,const Q::Vec& high,
        const std::function<bool(std::uintptr_t)>& visitor)
    {
        if(!Ready()||!visitor||!Valid(low)||!Valid(high)||low.x>high.x||low.y>high.y||low.z>high.z)
            return D::Enumeration::Unavailable;
        Bounds lowCopy(low),highCopy(high);Enumerator enumerator(visitor);
        ++depth_;const bool ok=EnumCall(calls_,lowCopy.value,highCopy.value,&enumerator);--depth_;
        if(!ok||!lowCopy.Good(low)||!highCopy.Good(high))
        {fault_=true;reason_="native-enumeration-fault";return D::Enumeration::Unavailable;}
        if(fault_)return D::Enumeration::Unavailable; // nested clip can poison this adapter
        if(enumerator.exception){reason_="visitor-exception";return D::Enumeration::Unavailable;}
        reason_=enumerator.stopped?"stopped":"complete";
        return enumerator.stopped?D::Enumeration::Stopped:D::Enumeration::Complete;
    }
    bool Adapter::Clip(const Q::Ray& ray,Q::Word mask,void* collideable,D::Hit& output)
    {
        if(!Ready()||!collideable||ray.axis||ray.isRay>1||ray.swept>1)return false;
        for(unsigned i=0;i<3;++i)if(!Finite(ray.start[i])||!Finite(ray.delta[i])||!Finite(ray.offset[i])
            ||!Finite(ray.extents[i])||ray.extents[i]<0)return false;
        Q::Ray copy;std::memcpy(&copy,&ray,sizeof(copy));N::Guarded result;result.Reset();
        ++depth_;const bool ok=ClipCall(calls_,copy,mask,collideable,&result.trace);--depth_;
        if(!ok||!result.Good()||std::memcmp(&copy,&ray,sizeof(copy)))
        {fault_=true;reason_="native-clip-fault";return false;}
        if(fault_)return false;
        D::Hit hit;hit.trace=result.trace;
        if(hit.trace.surface&&!Name(hit.trace.surface,hit.surfaceName)){reason_="surface-unavailable";return false;}
        if((hit.trace.fraction<1||hit.trace.startsolid||hit.trace.allsolid)&&hit.surfaceName.empty())
        {reason_="surface-unavailable";return false;}
        hit.trace.surface=0;output=std::move(hit);reason_="complete";return true;
    }
    bool Adapter::FilterType(void* filter,D::S::TraceType& output)
    {
        if(!Ready())return false;
        if(!filter){output=D::S::TraceType::Everything;reason_="default-filter";return true;}
        FilterState before;
        if(!FilterSnapshot(filter,before)){reason_="filter-unavailable";return false;}
        int type=-1;++depth_;const bool ok=TypeCall(before.slots[1],filter,type);--depth_;
        if(!ok){fault_=true;reason_="native-filter-fault";return false;}
        if(fault_)return false;
        if(!FilterUnchanged(filter,before)){reason_="filter-borrow-changed";return false;}
        if(type<0||type>3){reason_="filter-type-unavailable";return false;}
        output=static_cast<D::S::TraceType>(type);reason_="complete";return true;
    }
    D::S::Filter Adapter::ShouldHit(void* filter,void* entity,Q::Word mask)
    {
        if(!Ready()||!entity)return D::S::Filter::Unavailable;
        if(!filter){reason_="default-filter";return D::S::Filter::Allow;}
        FilterState before;
        if(!FilterSnapshot(filter,before)){reason_="filter-unavailable";return D::S::Filter::Unavailable;}
        bool allow=false;++depth_;const bool ok=HitCall(before.slots[0],filter,entity,mask,allow);--depth_;
        if(!ok){fault_=true;reason_="native-filter-fault";return D::S::Filter::Unavailable;}
        if(fault_)return D::S::Filter::Unavailable;
        if(!FilterUnchanged(filter,before)){reason_="filter-borrow-changed";return D::S::Filter::Unavailable;}
        reason_="complete";return allow?D::S::Filter::Allow:D::S::Filter::Deny;
    }
}
