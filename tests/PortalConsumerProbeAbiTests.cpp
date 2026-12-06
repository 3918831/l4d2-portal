#include "../src/Portal/PortalConsumerProbeAbi.h"
#include <cassert>
#include <cstring>
#include <iostream>
namespace A=PortalConsumerProbeAbi;
using W=A::Word;
struct Capture {
    W data[80]{},result=0,valid=0;
    void Read(unsigned i,const void* p,unsigned bytes,unsigned bit) { if(p) { std::memcpy(data+i,p,bytes); valid|=1u<<bit; } }
    void Value(unsigned i,W v) { data[i]=v; }
    void Result(W v) { result=v; }
    void Trace(const void* p) { Read(29,p,84,3); }
    void GroundHandle(unsigned i,unsigned bit) { W value=0xffffffff; Read(i,&value,4,bit); }
};
int calls=0; void* object=reinterpret_cast<void*>(0x1234);
float start[3]{1,2,3},end[3]{4,5,6},mins[3]{-16,-16,0},maxs[3]{16,16,72};
W output[21]{},handle=0; int counter=19;
W* __fastcall Position(void* self,void*,W* buffer,const void* pos,void* ignore,void* trace) {
    assert(self==object && buffer==&handle && pos==start && ignore==object && trace==output);
    ++calls; *buffer=0xffffffff; output[11]=0x3f800000; return buffer;
}
void __cdecl Ground(void* list,const void* a,const void* b,const void* c,const void* d,W mask,void* filter,void* trace,float z,W restore,int* count) {
    assert(list==object && a==start && b==end && c==mins && d==maxs && mask==0x200400b);
    assert(filter==object && trace==output && z==0.7f && restore==0xaabbcc01 && count==&counter);
    ++calls; ++*count; output[11]=0x3f800000;
}
W __fastcall Mask(void* self,void*,W a,W b) {
    assert(self==object && a==0xaabbcc00 && b==0x11223344); ++calls; return 0x200400b;
}
int main() {
    static_assert(sizeof(void*)==4,"run x86 ABI harness");
    Capture p; auto result=A::PositionCall(p,reinterpret_cast<A::PositionFn>(&Position),object,&handle,start,object,output);
    assert(calls==1 && result==&handle && p.data[7]==0xffffffff && p.result==reinterpret_cast<W>(&handle));
    Capture g; A::GroundCall(g,&Ground,object,start,end,mins,maxs,0x200400b,object,output,0.7f,0xaabbcc01,&counter);
    assert(calls==2 && counter==20 && g.data[18]==19 && g.data[19]==20 && g.data[16]==1 && g.data[64]==0xaabbcc01);
    Capture m; auto mask=A::MaskCall(m,reinterpret_cast<A::MaskFn>(&Mask),object,0xaabbcc00,0x11223344);
    assert(calls==3 && mask==0x200400b && m.result==mask && m.data[0]==0xaabbcc00);
    std::cout<<"Consumer x86 ABI forwarding tests passed\n";
}
