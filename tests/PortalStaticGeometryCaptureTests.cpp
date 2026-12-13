#include "../src/Portal/PortalStaticGeometryCapture.h"
#include <cassert>
#include <cstring>
#include <cstdio>
#include <map>
#include <functional>
#include <limits>
namespace C=PortalStaticGeometryCapture;
namespace S=PortalStaticGeometry;
struct Memory:PortalBsp::IMemoryReader
{
    std::map<std::uintptr_t,std::vector<unsigned char>> blocks;
    mutable unsigned baseReads=0;bool changed=false;
    std::function<void(std::uintptr_t)> during;
    bool Read(std::uintptr_t at,void* out,std::size_t n)const override
    {
        if(during)during(at);
        if(at==0x1068876c && changed && ++baseReads==2){std::uint32_t v=0;std::memcpy(out,&v,4);return true;}
        for(const auto& b:blocks)if(at>=b.first && at-b.first<=b.second.size() && n<=b.second.size()-(at-b.first))
        {std::memcpy(out,b.second.data()+at-b.first,n);return true;}return false;
    }
    bool IsReadableRange(std::uintptr_t at,std::size_t n)const override
    {for(const auto& b:blocks)if(at>=b.first && at-b.first<=b.second.size() && n<=b.second.size()-(at-b.first))return true;return false;}
    template<class T>void Put(std::uintptr_t at,T v){for(auto& b:blocks)if(at>=b.first && at+sizeof(v)<=b.first+b.second.size()){std::memcpy(b.second.data()+at-b.first,&v,sizeof(v));return;}assert(false);}
    Memory()
    {
        blocks[0x10688768].resize(8);Put<int>(0x10688768,1);Put<unsigned>(0x1068876c,0x2000);
        blocks[0x2000].resize(0xf4);Put<unsigned>(0x2000,0x10384ab8);
        Put<float>(0x2004,-100);Put<float>(0x2008,-100);Put<float>(0x200c,0);
        Put<float>(0x2014,100);Put<float>(0x2018,100);Put<float>(0x201c,0);
        Put<unsigned>(0x2020,1);Put<int>(0x2028,2);Put<unsigned>(0x202c,8);
        Put<short>(0x206c,17);Put<short>(0x206e,19);Put<unsigned>(0x2070,0x3000);
        Put<int>(0x2078,25);Put<unsigned>(0x2080,0x4000);
        blocks[0x3000].resize(25*12);blocks[0x4000].resize(32*24);
        float points[9]={-100,-100,0,100,-100,0,0,100,0};std::memcpy(blocks[0x3000].data(),points,sizeof(points));
        for(unsigned i=0;i<32;i++){Put<unsigned short>(0x4000+i*24,0);Put<unsigned short>(0x4002+i*24,1);Put<unsigned short>(0x4004+i*24,2);Put<unsigned short>(0x4006+i*24,0x140);}
    }
};
int main()
{
    const S::Box box{{-1,-1,-1},{1,1,1}};
    auto prop=[](){Memory m;m.blocks[0x104333bc].resize(0x2c);m.Put<unsigned>(0x104333bc,0x10396f4c);
        m.Put<unsigned>(0x104333d8,0x5000);m.Put<int>(0x104333e4,1);m.blocks[0x5000].resize(0xd8);
        m.Put<unsigned>(0x5008,0x10396b44);m.Put<unsigned char>(0x5039,6);m.Put<unsigned>(0x5028,0x6000);
        for(unsigned i=0;i<3;++i){m.Put<float>(0x50a0+i*4,-5);m.Put<float>(0x50ac+i*4,5);m.Put<float>(0x506c+i*20,1);}
        m.Put<float>(0x5078,12);return m;};
    {auto m=prop();auto p=C::CaptureProps(m,0x10000000,box,5);assert(p.complete && p.values.size()==1 && p.available==1);assert(p.values[0].solid==6 && p.values[0].model==0x6000 && p.values[0].origin.x==12 && p.values[0].handleObject==0x5000);}
    {auto m=prop();m.Put<unsigned char>(0x5039,0);auto p=C::CaptureProps(m,0x10000000,box,0);assert(p.complete && p.values.empty());}
    {auto m=prop();auto p=C::CaptureProps(m,0x10000000,box,0);assert(!p.complete && p.values.empty());}
    {auto m=prop();m.Put<unsigned char>(0x5039,3);auto p=C::CaptureProps(m,0x10000000,box,5);assert(p.complete && p.values[0].solid==3);}
    {auto m=prop();m.Put<unsigned>(0x5008,0);assert(!C::CaptureProps(m,0x10000000,box,5).complete);}
    {Memory m;auto c=C::CaptureDisplacements(m,0x10000000,box,64);assert(c.complete && c.available==1 && c.visited==1 && c.triangles.size()==32);auto t=c.triangles[0];assert(t.points[0].x==-100 && t.surface==17 && t.surfaceBack==19 && t.flags==8 && t.triangleFlags==0x140);}
    {Memory m;m.Put<int>(0x10688768,0);m.Put<unsigned>(0x1068876c,0);auto c=C::CaptureDisplacements(m,0x10000000,box,64);assert(c.complete && c.triangles.empty());}
    {Memory m;auto c=C::CaptureDisplacements(m,0x10000000,box,31);assert(!c.complete && c.triangles.empty() && !std::strcmp(c.reason,"triangle-budget"));}
    {Memory m;m.Put<int>(0x2028,9);assert(!C::CaptureDisplacements(m,0x10000000,box,64).complete);}
    {Memory m;m.Put<unsigned short>(0x4004,25);assert(!C::CaptureDisplacements(m,0x10000000,box,64).complete);}
    {Memory m;m.blocks.erase(0x3000);assert(!C::CaptureDisplacements(m,0x10000000,box,64).complete);}
    {Memory m;m.changed=true;auto c=C::CaptureDisplacements(m,0x10000000,box,64);assert(!c.complete && c.triangles.empty() && !std::strcmp(c.reason,"displacement-generation-changed"));}
    {Memory m;m.Put<unsigned>(0x2000,0);assert(!C::CaptureDisplacements(m,0x10000000,box,64).complete);}
    {auto m=prop();auto r=C::CaptureProp(m,0x10000000,0);
     assert(r.complete&&r.value.index==0&&r.value.handleObject==0x5000&&r.value.model==0x6000);
     assert(r.value.solid==6&&r.value.origin.x==12&&r.value.bounds.mins.x==-5&&r.value.rotation.row[2].z==1);}
    {auto m=prop();m.blocks[0x5000].resize(0xd8*2);std::memcpy(m.blocks[0x5000].data()+0xd8,m.blocks[0x5000].data(),0xd8);
     m.Put<int>(0x104333e4,2);m.Put<unsigned>(0x5008,0); // selected element does not depend on other prop payloads
     auto r=C::CaptureProp(m,0x10000000,1);assert(r.complete&&r.value.index==1&&r.value.handleObject==0x50d8);}
    {auto m=prop();assert(!C::CaptureProp(m,0x10000000,1).complete&&!C::CaptureProp(m,0x10000000,UINT32_MAX).complete);
     m.Put<int>(0x104333e4,0);m.Put<unsigned>(0x104333d8,0);assert(!C::CaptureProp(m,0x10000000,0).complete);}
    {auto m=prop();assert(!C::CaptureProp(m,0,0).complete&&!C::CaptureProp(m,0xfffffff0,0).complete);
     m.Put<unsigned>(0x104333bc,0);assert(!C::CaptureProp(m,0x10000000,0).complete);
     m=prop();m.Put<int>(0x104333e4,65537);assert(!C::CaptureProp(m,0x10000000,0).complete);
     m=prop();m.Put<unsigned>(0x104333d8,0xffffffc0);assert(!C::CaptureProp(m,0x10000000,0).complete);
     m=prop();m.Put<unsigned>(0x5008,0);assert(!C::CaptureProp(m,0x10000000,0).complete);}
    {auto m=prop();m.Put<unsigned char>(0x5039,0);assert(!C::CaptureProp(m,0x10000000,0).complete);
     m=prop();m.Put<unsigned>(0x5028,0);assert(!C::CaptureProp(m,0x10000000,0).complete);}
    {auto m=prop();m.Put<float>(0x50a0,6);assert(!C::CaptureProp(m,0x10000000,0).complete);
     m=prop();m.Put<float>(0x506c,std::numeric_limits<float>::infinity());assert(!C::CaptureProp(m,0x10000000,0).complete);}
    {auto m=prop();unsigned reads=0;m.during=[&](auto at){if(at==0x104333d8&&++reads==2)m.Put<unsigned>(at,0);};
     assert(!C::CaptureProp(m,0x10000000,0).complete);}
    {auto m=prop();unsigned reads=0;m.during=[&](auto at){if(at==0x5028&&++reads==2)m.Put<unsigned>(at,0x7000);};
     auto r=C::CaptureProp(m,0x10000000,0);assert(!r.complete&&r.value.handleObject==0);
     m=prop();reads=0;m.during=[&](auto at){if(at==0x506c&&++reads==2)m.Put<float>(0x5078,24);};
     assert(!C::CaptureProp(m,0x10000000,0).complete);}
    {auto m=prop();m.blocks[0x5000].resize(0x70);assert(!C::CaptureProp(m,0x10000000,0).complete);}
    std::puts("PortalStaticGeometryCapture: 22 behavior groups passed");
}
