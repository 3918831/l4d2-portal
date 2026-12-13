#include "../src/Portal/PortalModelPoseCapture.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <limits>
namespace P=PortalModelPoseCapture;
struct Memory:PortalBsp::IMemoryReader
{
    int count=1;bool missing=false,changing=false;mutable unsigned calls=0;
    std::array<float,12> model{{0,-1,0,10,1,0,0,20,0,0,1,30}},bone{{0,-.5f,0,10,.5f,0,0,20,0,0,.5f,30}};
    bool IsReadableRange(std::uintptr_t at,std::size_t bytes)const override
    {return !missing && ((at==0x109c && bytes==4) || ((at==0x2000 || at==0x3000) && bytes==48));}
    bool Read(std::uintptr_t at,void* out,std::size_t bytes)const override
    {
        if(!IsReadableRange(at,bytes))return false;
        if(at==0x109c)std::memcpy(out,&count,4);
        else{std::memcpy(out,at==0x2000?model.data():bone.data(),48);
            if(at==0x3000 && ++calls==2 && changing)static_cast<float*>(out)[3]+=1;}
        return true;
    }
};
int main()
{
    {Memory m;auto p=P::Read(m,0x1000,0x2000,0x3000);assert(p.complete && p.boneCount==1 && p.modelToWorld==m.model && p.boneToWorld==m.bone);}
    {Memory m;for(int count:{0,2,128,-1}){m.count=count;assert(!P::Read(m,0x1000,0x2000,0x3000).complete);}}
    {Memory m;m.missing=true;assert(!P::Read(m,0x1000,0x2000,0x3000).complete);
        m.missing=false;assert(!P::Read(m,0x1000,0,0x3000).complete);assert(!P::Read(m,0x1000,0x2000,0).complete);
        assert(!P::Read(m,UINT32_MAX,0x2000,0x3000).complete);}
    {Memory m;m.model[5]=std::numeric_limits<float>::infinity();assert(!P::Read(m,0x1000,0x2000,0x3000).complete);
        m=Memory{};m.bone[3]=1e6f;assert(!P::Read(m,0x1000,0x2000,0x3000).complete);}
    {Memory m;m.changing=true;auto p=P::Read(m,0x1000,0x2000,0x3000);assert(!p.complete && !std::strcmp(p.reason,"pose-changed"));}
    std::puts("PortalModelPoseCapture: 5 behavior groups passed");
}
