#include "PortalConsumerProbe.h"
#include "PortalConsumerProbeAbi.h"
#include "PortalConsumerProbeFingerprint.h"
#include "PortalMovementProbe.h"
#include "PortalMovementProbeFingerprint.h"
#include "PortalPhysicsProbe.h"
#include "../SDK/SDK.h"
#include "../Util/Logger/Logger.h"
#include <Windows.h>
#include <intrin.h>
#include <cstring>

namespace PortalConsumerProbe
{
namespace
{
namespace A=PortalConsumerProbeAbi;
namespace M=PortalMovementProbe;
namespace F=PortalConsumerProbeFingerprint;
using Word=A::Word;
void* originals[6]{};
Word bases[2]{};
bool installed=false,failed=false;
template<unsigned D> constexpr M::Domain Domain() { return D==0?M::Domain::Server:M::Domain::Client; }
template<unsigned D>
Word* __fastcall Position(void* self,void*,Word* buffer,const void* position,void* ignore,void* trace)
{
    auto original=reinterpret_cast<A::PositionFn>(originals[D*3]);
    // Do not create a ContextGuard while disabled: legacy C03 parentage must survive.
    if(!M::ConsumersActive()) return original(self,buffer,position,ignore,trace);
    M::Scope scope(Domain<D>(),M::Kind::Position,self,_ReturnAddress());
    return A::PositionCall(scope,original,self,buffer,position,ignore,trace);
}
template<unsigned D>
void __cdecl Ground(void* list,const void* start,const void* end,const void* mins,const void* maxs,
    Word mask,void* filter,void* trace,float minz,Word restore,int* counter)
{
    auto original=reinterpret_cast<A::GroundFn>(originals[D*3+1]);
    if(!M::ConsumersActive()) { original(list,start,end,mins,maxs,mask,filter,trace,minz,restore,counter); return; }
    // Actual caller counter identifies the movement object. Never dereference the
    // derived address: Recorder compares it with the capture-bound local object.
    const Word address=A::Address(counter),offset=F::counterOffsets[D];
    void* actor=address>=offset?reinterpret_cast<void*>(address-offset):nullptr;
    M::Scope scope(Domain<D>(),M::Kind::Ground,actor,_ReturnAddress());
    A::GroundCall(scope,original,list,start,end,mins,maxs,mask,filter,trace,minz,restore,counter);
}
template<unsigned D>
Word __fastcall Mask(void* self,void*,Word a,Word b)
{
    auto original=reinterpret_cast<A::MaskFn>(originals[D*3+2]);
    if(!M::ConsumersActive()) return original(self,a,b);
    M::Scope scope(Domain<D>(),M::Kind::SolidMask,self,_ReturnAddress());
    return A::MaskCall(scope,original,self,a,b);
}
bool Read(const void* p,void* out,unsigned bytes)
{
    if(!p || A::Address(p)>UINT32_MAX-bytes) return false;
    __try { std::memcpy(out,p,bytes); return true; }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void* Target(unsigned i) { return reinterpret_cast<void*>(bases[i/3]+F::targets[i].rva); }
}

bool Prepare()
{
    if(installed) return true;
    if(failed) { U::LogError("[PortalConsumerProbe] refused: prior install failure; restart game.\n"); return false; }
    const void* objects[]={I::ServerGameMovement,I::GameMovement};
    for(unsigned d=0;d<2;++d)
    {
        const auto& m=PortalMovementProbeFingerprint::modules[d+1];
        if(!PortalPhysicsProbe::ValidateModule(m.name,m.sha,m.timestamp,m.size))
        { U::LogError("[PortalConsumerProbe] refused: module mismatch: %s.\n",m.name); return false; }
        bases[d]=A::Address(GetModuleHandleA(m.name));
        Word table=0;
        if(!Read(objects[d],&table,4) || table!=bases[d]+F::vtables[d])
        { U::LogError("[PortalConsumerProbe] refused: movement vtable mismatch domain=%u.\n",d+1); return false; }
        for(unsigned local=0;local<3;++local)
        {
            const unsigned i=d*3+local; const auto& t=F::targets[i]; Word entry=0; unsigned char bytes[16]{};
            if((t.slot>=0 && (!Read(reinterpret_cast<void*>(table+t.slot*4),&entry,4) || entry!=bases[d]+t.rva))
                || !Read(Target(i),bytes,16) || std::memcmp(bytes,t.bytes,16)!=0)
            { U::LogError("[PortalConsumerProbe] refused: entry/slot mismatch target=%u.\n",i); return false; }
        }
    }
    // Existing C03 preparation has pinned the DLL and initialized MinHook.
    void* detours[]={reinterpret_cast<void*>(&Position<0>),reinterpret_cast<void*>(&Ground<0>),reinterpret_cast<void*>(&Mask<0>),
        reinterpret_cast<void*>(&Position<1>),reinterpret_cast<void*>(&Ground<1>),reinterpret_cast<void*>(&Mask<1>)};
    unsigned made=0;
    for(;made<6;++made) if(MH_CreateHook(Target(made),detours[made],&originals[made])!=MH_OK) break;
    if(made!=6)
    {
        for(unsigned i=0;i<made;++i) if(MH_RemoveHook(Target(i))!=MH_OK) failed=true;
        U::LogError("[PortalConsumerProbe] refused: own hook creation failed; restartRequired=%u.\n",failed); return false;
    }
    for(unsigned i=0;i<6;++i) if(MH_EnableHook(Target(i))!=MH_OK)
    {
        for(unsigned j=0;j<6;++j) MH_DisableHook(Target(j));
        failed=true;
        U::LogError("[PortalConsumerProbe] refused: activation failed; trampolines retained, restart game.\n"); return false;
    }
    installed=true;
    U::LogInfo("[PortalConsumerProbe] installed: position/ground/mask, server+client, readonly=true.\n");
    return true;
}
}
