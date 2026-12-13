#include "../src/Portal/PortalBrushResource.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <vector>
namespace R=PortalBrushResource;
struct Memory:PortalBsp::IMemoryReader
{
    std::map<std::uintptr_t,std::vector<unsigned char>> blocks;
    mutable std::function<void(std::uintptr_t)> onRead;
    void Block(std::uintptr_t p,std::size_t n){blocks[p].resize(n);}
    template<class T>void Set(std::uintptr_t p,T v){for(auto& b:blocks)if(p>=b.first&&p+sizeof(v)<=b.first+b.second.size())
        {std::memcpy(b.second.data()+p-b.first,&v,sizeof(v));return;}assert(false);}
    bool IsReadableRange(std::uintptr_t p,std::size_t n)const override
    {for(const auto& b:blocks)if(p>=b.first&&n<=b.second.size()&&p-b.first<=b.second.size()-n)return true;return false;}
    bool Read(std::uintptr_t p,void* out,std::size_t n)const override
    {if(onRead)onRead(p);for(const auto& b:blocks)if(p>=b.first&&n<=b.second.size()&&p-b.first<=b.second.size()-n)
        {std::memcpy(out,b.second.data()+p-b.first,n);return true;}return false;}
};
static constexpr std::uintptr_t engine=0x10000000,bsp=engine+0x6883b0,models=0x20000000,brushes=0x30000000,
    solids=0x40000000,modern=0x50000000;
static Memory Fixture()
{
    Memory m;m.Block(bsp,0x280);m.Block(models,3*0x38);m.Block(brushes,4*8);m.Block(solids,8);m.Block(modern,2*0x44);
    m.Set(bsp,std::uint32_t(0x60000000));m.Set(bsp+0xb4,3u);m.Set(bsp+0xb8,std::uint32_t(models));m.Set(bsp+0xbc,3u);
    m.Set(bsp+0xc0,4u);m.Set(bsp+0xc4,std::uint32_t(brushes));m.Set(bsp+0xc8,4u);
    for(unsigned i=0;i<3;++i){m.Set(models+i*0x38+0x28,std::uint16_t(0x8002));m.Set(models+i*0x38+0x2c,std::uint32_t(solids));}
    m.Set(solids,0x70000000u);m.Set(solids+4,0x70001000u);
    m.Set(engine+0x688618,2u);m.Set(engine+0x68861c,std::uint32_t(modern));m.Set(engine+0x688620,2u);
    m.Set(modern+2,std::uint16_t(1));m.Set(modern+0x44+2,std::uint16_t(2));return m;
}
static Memory BspFixture()
{
    auto m=Fixture();
    const unsigned offsets[]{0x64,0x70,0x7c,0x88,0x94,0xa8};
    const unsigned counts[]{6,1,6,1,3,4},strides[]{8,48,20,12,16,2};
    for(unsigned i=0;i<6;++i){const auto p=0x61000000u+i*0x10000u;const unsigned validated=counts[i]+(i==3?6:0);
        m.Block(p,validated*strides[i]);m.Set(bsp+offsets[i],counts[i]);m.Set(bsp+offsets[i]+4,p);m.Set(bsp+offsets[i]+8,validated);}
    m.Set(bsp,0x61030000u);m.Set(models+0x38+0x24,-2);m.Set(models+0x38+0x28,std::uint16_t(0));
    m.Block(0x62000000,16);m.Set(bsp+0x23c,1u);m.Set(bsp+0x244,0x62000000u);m.Set(bsp+0x248,2u);return m;
}
int main()
{
    unsigned groups=0;
    {auto m=Fixture();const auto r=R::Capture(m,engine,2,R::Backend::Legacy);assert(r.complete&&r.model==models+0x38
        &&r.resource==models+0x38+0x28&&r.firstSolid==0x70000000&&r.brushes==brushes&&r.brushCount==4);++groups;}
    {auto m=Fixture();const auto r=R::Capture(m,engine,3,R::Backend::Legacy);assert(r.complete&&r.model==models+2*0x38);++groups;}
    {auto m=Fixture();const auto r=R::Capture(m,engine,2,R::Backend::Physics2);assert(r.complete&&r.resource==modern&&!r.firstSolid);++groups;}
    {auto m=Fixture();const auto r=R::Capture(m,engine,3,R::Backend::Physics2);assert(r.complete&&r.resource==modern+0x44);++groups;}
    {auto m=Fixture();for(int index:{-1,0,1,4,INT32_MAX})for(auto b:{R::Backend::Legacy,R::Backend::Physics2})
        {const auto r=R::Capture(m,engine,index,b);assert(!r.complete&&!r.resource&&!r.firstSolid);}++groups;}
    {for(unsigned mode=0;mode<6;++mode){auto m=Fixture();if(mode==0)m.Set(bsp+0xb4,0u);if(mode==1)m.Set(bsp+0xbc,4u);
        if(mode==2)m.Set(bsp+0xb8,0u);if(mode==3)m.Set(bsp+0xb8,0xfffffff0u);if(mode==4)m.Set(bsp+0xb4,0x100001u);
        if(mode==5)m.blocks[models].resize(2*0x38);assert(!R::Capture(m,engine,2,R::Backend::Legacy).complete);}++groups;}
    {for(unsigned mode=0;mode<4;++mode){auto m=Fixture();if(mode==0)m.Set(bsp+0xc0,0u);if(mode==1)m.Set(bsp+0xc8,5u);
        if(mode==2)m.Set(bsp+0xc4,0xfffffff0u);if(mode==3)m.blocks[brushes].resize(8);
        assert(!R::Capture(m,engine,2,R::Backend::Legacy).complete);}++groups;}
    {for(unsigned mode=0;mode<5;++mode){auto m=Fixture();if(mode==0)m.Set(models+0x38+0x28,std::uint16_t(0x8000));
        if(mode==1)m.Set(models+0x38+0x2c,0u);if(mode==2)m.Set(models+0x38+0x2c,0xfffffffcu);
        if(mode==3)m.Set(solids,0u);if(mode==4)m.blocks[solids].resize(4);
        assert(!R::Capture(m,engine,2,R::Backend::Legacy).complete);}++groups;}
    {for(unsigned mode=0;mode<6;++mode){auto m=Fixture();if(mode==0)m.Set(engine+0x688618,0u);if(mode==1)m.Set(engine+0x688620,3u);
        if(mode==2)m.Set(engine+0x68861c,0u);if(mode==3)m.Set(engine+0x68861c,0xfffffff0u);if(mode==4)m.Set(modern+2,std::uint16_t(0));
        if(mode==5)m.blocks[modern].resize(0x44);assert(!R::Capture(m,engine,2,R::Backend::Physics2).complete);}++groups;}
    {auto m=Fixture();m.Set(engine+0x688618,0u);assert(R::Capture(m,engine,2,R::Backend::Legacy).complete);++groups;}
    {auto m=Fixture();m.Set(models+0x38+0x28,std::uint16_t(0));assert(R::Capture(m,engine,2,R::Backend::Physics2).complete);++groups;}
    {auto m=Fixture();assert(!R::Capture(m,0,2,R::Backend::Legacy).complete&&!R::Capture(m,0xfff00000,2,R::Backend::Legacy).complete);++groups;}
    {for(unsigned mode=0;mode<5;++mode){auto m=Fixture();const auto a=R::Capture(m,engine,2,R::Backend::Legacy);assert(a.complete);
        if(mode==0)m.Set(bsp,0x60000001u);if(mode==1)m.Set(solids,0x70000001u);if(mode==2)m.Set(models+0x38+0x24,5u);
        if(mode==3)m.Set(models+0x38+0x28,std::uint16_t(1));if(mode==4)m.Set(bsp+0xc0,3u);
        assert(!R::Same(a,R::Capture(m,engine,2,R::Backend::Legacy)));}++groups;}
    {auto m=Fixture();const auto a=R::Capture(m,engine,2,R::Backend::Physics2);m.Set(modern+0x28,17u);
        assert(!R::Same(a,R::Capture(m,engine,2,R::Backend::Physics2)));++groups;}
    {auto m=Fixture();unsigned reads=0;m.onRead=[&](std::uintptr_t p){if(p==bsp&&++reads==2)m.Set(bsp,0x60000001u);};
        assert(!R::Capture(m,engine,2,R::Backend::Legacy).complete);++groups;}
    {auto m=BspFixture();const auto r=R::Capture(m,engine,2,R::Backend::Bsp);
        assert(r.complete&&r.headnode==-2&&!r.firstSolid&&r.resource==models+0x38
            &&!R::Capture(m,engine,2,R::Backend::Legacy).complete);++groups;}
    {auto m=BspFixture();m.Set(models+0x38+0x24,0);assert(R::Capture(m,engine,2,R::Backend::Bsp).complete);++groups;}
    {for(int head:{1,7,-4,INT32_MIN}){auto m=BspFixture();m.Set(models+0x38+0x24,head);
        assert(!R::Capture(m,engine,2,R::Backend::Bsp).complete);}++groups;}
    {for(unsigned mode=0;mode<4;++mode){auto m=BspFixture();if(mode==0){m.Set(bsp+0x88,0u);m.Set(bsp+0x90,6u);}
        if(mode==1)m.Set(bsp+0x90,1u);if(mode==2)m.Set(bsp,0x61030004u);if(mode==3)m.Set(bsp+0x8c,0xfffffff0u);
        assert(!R::Capture(m,engine,2,R::Backend::Bsp).complete);}++groups;}
    {for(unsigned offset:{0x64u,0x70u,0x7cu,0x94u,0xa8u,0xc0u}){auto m=BspFixture();m.Set(bsp+offset+8,0x100002u);
        assert(!R::Capture(m,engine,2,R::Backend::Bsp).complete);}++groups;}
    {auto m=BspFixture();for(unsigned offset:{0x64u,0x70u,0xa8u,0xc0u})
        {m.Set(bsp+offset,0u);m.Set(bsp+offset+4,0u);m.Set(bsp+offset+8,0u);}
        assert(R::Capture(m,engine,2,R::Backend::Bsp).complete);++groups;}
    {for(unsigned mode=0;mode<4;++mode){auto m=BspFixture();if(mode==0)m.Set(bsp+0x248,1u);if(mode==1)m.Set(bsp+0x23c,2049u);
        if(mode==2)m.Set(bsp+0x244,0xfffffffcu);if(mode==3)m.blocks[0x62000000].resize(8);
        assert(!R::Capture(m,engine,2,R::Backend::Bsp).complete);}++groups;}
    {for(unsigned mode=0;mode<3;++mode){auto m=BspFixture();auto r=R::Capture(m,engine,2,R::Backend::Bsp);assert(r.complete);
        if(mode==0)m.Set(bsp+0x240,0x12345678u);if(mode==1)m.Set(models+0x38+0x24,-3);
        if(mode==2){m.Set(bsp+0x94,2u);m.Set(bsp+0x9c,2u);}
        assert(!R::Same(r,R::Capture(m,engine,2,R::Backend::Bsp)));}++groups;}
    {auto m=BspFixture();unsigned reads=0;m.onRead=[&](std::uintptr_t p){if(p==bsp&&++reads==2)m.Set(bsp+0x240,0x12345678u);};
        assert(!R::Capture(m,engine,2,R::Backend::Bsp).complete);++groups;}
    std::printf("PortalBrushResource: %u behavior groups passed.\n",groups);
}
