#include "PortalNativeEntityIdentity.h"
#include "PortalClientRemoval.h"

namespace PortalNativeEntityIdentity
{
    namespace
    {
        using W=std::uint32_t;
        using Memory=PortalBsp::IMemoryReader;
        constexpr unsigned clientHandleOffset=0x178,clientHandleMethod=0x42110;
        bool Accessor(const Memory& memory,std::uintptr_t object,std::uintptr_t method,W expected,W& table)
        {
            W accessor;
            return memory.Read(object,&table,4)&&table&&table<=UINT32_MAX-12&&(!expected||table==expected)
                &&memory.Read(table+8,&accessor,4)&&accessor==method;
        }
        bool ClientSlot(const Memory& memory,std::uintptr_t list,ClientBinding b)
        {
            // Window::Matches bounds the entire slot array. Match the known
            // pointer and all serial bits before following the primary.
            W pair[2];
            return memory.Read(list-0x10010+(b.handle&0xfff)*16,pair,sizeof(pair))
                &&pair[0]==b.entity&&pair[1]==(b.handle>>12);
        }
    }
    Result Read(const PortalBsp::IMemoryReader& memory,std::uintptr_t entity,
        std::uintptr_t module,PortalStaticMetadata::Domain domain,std::uint32_t expectedTable)
    {
        Result result;
        auto fail=[&](const char* reason){result.reason=reason;return result;};
        // Frozen server/client REA: primary IHandleEntity slot2 returns the
        // complete handle field. The caller verifies the module SHA first.
        unsigned rva=0,offset=0;
        if(domain==PortalStaticMetadata::Domain::Server){rva=0x2c070;offset=0x3a0;}
        else if(domain==PortalStaticMetadata::Domain::Client){rva=clientHandleMethod;offset=clientHandleOffset;}
        else return fail("unverified-domain");
        if(!entity||entity>UINT32_MAX-offset-4||!module||module>UINT32_MAX-rva)
            return fail("invalid-address");
        W table,handle,after,tableAfter;
        if(!Accessor(memory,entity,module+rva,expectedTable,table))return fail("accessor-mismatch");
        if(!memory.Read(entity+offset,&handle,4)||!memory.Read(entity+offset,&after,4)
            ||!Accessor(memory,entity,module+rva,table,tableAfter))return fail("identity-read-changed");
        if(handle!=after||handle==UINT32_MAX)return fail("invalid-or-changed-handle");
        result.complete=true;result.handle=handle;result.primary=table;result.reason="ok";return result;
    }

    Lookup ResolveClient(const PortalBsp::IMemoryReader& memory,std::uintptr_t list,
        std::uintptr_t module,std::uint32_t handle)
    {
        Lookup result;
        auto fail=[&](const char* reason){result.reason=reason;return result;};
        // REA client RVA0bb4c0: this is the IClientEntityList subobject,
        // NOT the primary CBaseEntityList. Keep all serial bits in comparison.
        if(list<0x10010||list>UINT32_MAX-4||!module||module>UINT32_MAX-0xbb4c0)
            return fail("invalid-list-address");
        W table;
        if(!Accessor(memory,list,module+0xbb4c0,0,table))
            return fail("client-lookup-accessor-mismatch");
        if(handle==UINT32_MAX)
        {result.status=LookupStatus::Missing;result.reason="invalid-handle";return result;}
        const auto offset=std::uintptr_t(handle&0xfff)*16;
        const auto base=list-0x10010;
        if(base>UINT32_MAX-offset-8)return fail("entry-address-overflow");
        const auto info=base+offset;
        W before[2]{},after[2]{},tableAfter,primary=0;
        if(!memory.Read(info,before,sizeof(before)))return fail("entry-unreadable");
        const bool found=before[0]&&before[1]==(handle>>12);
        if(found)
        {
            const auto identity=Read(memory,before[0],module,PortalStaticMetadata::Domain::Client);
            if(!identity.complete||identity.handle!=handle)return fail("listed-identity-mismatch");
            primary=identity.primary;
        }
        // Also recheck missing entries: a change during the read is not proof
        // that this handle is absent from the current list.
        if(!memory.Read(info,after,sizeof(after))||before[0]!=after[0]||before[1]!=after[1]
            ||!Accessor(memory,list,module+0xbb4c0,table,tableAfter))
            return fail("lookup-read-changed");
        result.primary=primary;
        result.status=found?LookupStatus::Found:LookupStatus::Missing;
        result.entity=found?before[0]:0;result.handle=handle;result.reason=found?"found":"missing";return result;
    }

    ClientCheck CheckClients(const Memory& memory,std::uintptr_t list,std::uintptr_t module,
        const PortalClientRemoval::Window& removals,const ClientBinding* bindings,unsigned count)
    {
        if(!bindings||!count||count>3||!removals.Matches(module,list))return {};
        if(!removals.Stable(memory))return {ClientStatus::QueueChanged};
        W listTable,primary[3];
        if(!Accessor(memory,list,module+0xbb4c0,0,listTable))return {};
        // Open all identities before sampling removal state. Neither the
        // first slot nor its table may change while reading the last member.
        for(unsigned i=0;i<count;++i)
        {
            const auto b=bindings[i];W handle;
            if(b.handle==UINT32_MAX||!b.entity||b.entity>UINT32_MAX-clientHandleOffset-4
                ||!ClientSlot(memory,list,b)||!Accessor(memory,b.entity,module+clientHandleMethod,b.primary,primary[i])
                ||!memory.Read(b.entity+clientHandleOffset,&handle,4)||handle!=b.handle)
                return {ClientStatus::Changed,i};
        }
        for(unsigned i=0;i<count;++i)
        {
            const auto entity=bindings[i].entity;
            if(removals.Includes(W(entity))||!PortalClientRemoval::Unmarked(memory,module,entity,primary[i]))
                return {ClientStatus::LifetimeUnavailable,i};
        }
        W table;
        for(unsigned i=count;i--!=0;)
        {
            const auto b=bindings[i];W handle;
            if(!memory.Read(b.entity+clientHandleOffset,&handle,4)||handle!=b.handle
                ||!Accessor(memory,b.entity,module+clientHandleMethod,primary[i],table)||!ClientSlot(memory,list,b))
                return {ClientStatus::Changed,i};
        }
        if(!Accessor(memory,list,module+0xbb4c0,listTable,table))return {};
        if(!removals.Stable(memory))return {ClientStatus::QueueChanged};
        return {ClientStatus::Current};
    }

    static Lookup ServerLookup(const PortalBsp::IMemoryReader& memory,std::uintptr_t module,
        std::uint32_t handle,bool byNetworkSlot)
    {
        Lookup result;
        auto fail=[&](const char* reason){result.reason=reason;return result;};
        // REA server RVA2c0a0 + initializer RVA5859b1. All 4096 entries,
        // including server-only entities, retain the complete 20-bit serial.
        if(byNetworkSlot&&handle>=2048)return fail("invalid-network-slot");
        if(!module||module>UINT32_MAX-0x7f0764)return fail("invalid-list-address");
        const auto global=module+0x75e9b8,expectedList=module+0x7e0760;
        std::uint32_t list=0,table=0;
        if(!memory.Read(global,&list,4)||list!=expectedList
            ||!memory.Read(list,&table,4)||table!=module+0x5f3a78)
            return fail("server-list-unavailable");
        if(handle==UINT32_MAX)
        {result.status=LookupStatus::Missing;result.reason="invalid-handle";return result;}
        const auto info=expectedList+4+std::uintptr_t(handle&0xfff)*16;
        std::uint32_t before[2]{},after[2]{},listAfter=0,tableAfter=0,primary=0;
        if(!memory.Read(info,before,sizeof(before)))return fail("entry-unreadable");
        if(byNetworkSlot&&before[0])
        {
            if(before[1]>0xfffffu)return fail("invalid-server-serial");
            handle|=before[1]<<12;
        }
        const bool found=before[0]&&before[1]==(handle>>12);
        if(found)
        {
            const auto identity=Read(memory,before[0],module,PortalStaticMetadata::Domain::Server);
            if(!identity.complete||identity.handle!=handle)return fail("listed-identity-mismatch");
            primary=identity.primary;
        }
        if(!memory.Read(info,after,sizeof(after))||before[0]!=after[0]||before[1]!=after[1]
            ||!memory.Read(global,&listAfter,4)||listAfter!=list
            ||!memory.Read(list,&tableAfter,4)||tableAfter!=table)
            return fail("lookup-read-changed");
        result.primary=primary;
        result.status=found?LookupStatus::Found:LookupStatus::Missing;
        result.entity=found?before[0]:0;result.handle=handle;result.reason=found?"found":"missing";return result;
    }

    Lookup ResolveServer(const PortalBsp::IMemoryReader& memory,std::uintptr_t module,
        std::uint32_t handle)
    {
        return ServerLookup(memory,module,handle,false);
    }

    Lookup ResolveServerNetworkSlot(const PortalBsp::IMemoryReader& memory,std::uintptr_t module,
        std::uint32_t index)
    {
        return ServerLookup(memory,module,index,true);
    }
}
