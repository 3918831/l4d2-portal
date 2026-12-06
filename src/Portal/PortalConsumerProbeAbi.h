#pragma once
#include <cstdint>
// Frozen x86 entry contracts. Raw stack words preserve even unused upper bytes.
// Evidence: docs/research/portal-official-rebuild/evidence/c02-consumer-2026-10-25/.
namespace PortalConsumerProbeAbi
{
using Word=std::uint32_t;
using PositionFn=Word*(__thiscall*)(void*,Word*,const void*,void*,void*);
using GroundFn=void(__cdecl*)(void*,const void*,const void*,const void*,const void*,Word,void*,void*,float,Word,int*);
using MaskFn=Word(__thiscall*)(void*,Word,Word);
inline Word Address(const void* p) { return reinterpret_cast<Word>(p); }
template<class Capture>
Word* PositionCall(Capture& scope,PositionFn original,void* self,Word* buffer,const void* position,void* ignore,void* trace)
{
    scope.Read(0,position,12,0); scope.Value(3,Address(ignore)); scope.Value(4,Address(trace)); scope.Value(5,Address(buffer));
    Word* returned=original(self,buffer,position,ignore,trace);
    scope.Value(6,Address(returned)); scope.Read(7,buffer,4,1); scope.Result(Address(returned)); scope.Trace(trace);
    return returned;
}
template<class Capture>
void GroundCall(Capture& scope,GroundFn original,void* list,const void* start,const void* end,const void* mins,const void* maxs,
    Word mask,void* filter,void* trace,float minz,Word restore,int* counter)
{
    scope.Read(0,start,12,0); scope.Read(3,end,12,1); scope.Read(6,mins,12,2); scope.Read(9,maxs,12,3);
    scope.Value(12,mask); scope.Value(13,Address(filter)); scope.Value(14,Address(list));
    // minz is a by-value, readable local; share bit3 with maxs only after its successful read.
    Word minzBits=0; static_assert(sizeof(minz)==sizeof(minzBits),"float word");
    const auto* b=reinterpret_cast<const unsigned char*>(&minz);
    for(unsigned i=0;i<4;++i) minzBits|=static_cast<Word>(b[i])<<(i*8);
    scope.Value(15,minzBits); scope.Value(16,restore&255); scope.Value(17,Address(counter)); scope.Value(64,restore);
    scope.Read(18,counter,4,4); scope.Read(20,trace,84,6); scope.GroundHandle(62,8);
    original(list,start,end,mins,maxs,mask,filter,trace,minz,restore,counter);
    scope.Read(19,counter,4,5); scope.Read(41,trace,84,7); scope.GroundHandle(63,9);
}
template<class Capture>
Word MaskCall(Capture& scope,MaskFn original,void* self,Word a,Word b)
{
    scope.Value(0,a); scope.Value(1,b);
    const Word result=original(self,a,b); scope.Result(result); return result;
}
}
