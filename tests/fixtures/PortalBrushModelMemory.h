#pragma once
#include "../../src/Portal/PortalMemoryReader.h"
#include <cassert>
#include <cstring>
#include <functional>
#include <map>
#include <vector>

namespace BrushModelTest
{
    constexpr unsigned engine=0x10000000,bsp=engine+0x6883b0,models=0x20000000,
        sides=0x30000000,boxes=0x30010000,planes=0x30020000,nodes=0x30030000,
        leaves=0x30040000,leafBrushes=0x30050000,brushes=0x30060000,surfaces=0x30070000,names=0x30080000;
    struct Memory:PortalBsp::IMemoryReader
    {
        std::map<std::uintptr_t,std::vector<unsigned char>> blocks;
        mutable std::function<void(std::uintptr_t)> onRead;
        unsigned deny=0,readDeny=0;mutable unsigned reads=0;
        void Block(unsigned a,unsigned size){blocks[a].resize(size);}
        template<class T>void Set(unsigned a,T v)
        {for(auto& b:blocks)if(a>=b.first&&sizeof v<=b.second.size()&&a-b.first<=b.second.size()-sizeof v)
            {std::memcpy(b.second.data()+a-b.first,&v,sizeof v);return;}assert(false);}
        void Text(unsigned a,const char* s){for(unsigned i=0;i<=std::strlen(s);++i)Set(a+i,s[i]);}
        bool IsReadableRange(std::uintptr_t a,std::size_t size)const override
        {if(deny&&a<=deny&&size>deny-a)return false;
            for(const auto& b:blocks)if(a>=b.first&&size<=b.second.size()&&a-b.first<=b.second.size()-size)return true;return false;}
        bool Read(std::uintptr_t a,void* out,std::size_t size)const override
        {++reads;if(onRead)onRead(a);if((readDeny&&a<=readDeny&&size>readDeny-a)||!IsReadableRange(a,size))return false;
            for(const auto& b:blocks)if(a>=b.first&&size<=b.second.size()&&a-b.first<=b.second.size()-size)
                {std::memcpy(out,b.second.data()+a-b.first,size);return true;}return false;}
        void Table(unsigned offset,unsigned count,unsigned address,unsigned stride,unsigned extra=0)
        {Set(bsp+offset,count);Set(bsp+offset+4,address);Set(bsp+offset+8,count+extra);Block(address,(count+extra)*stride);}
        Memory()
        {
            Block(bsp,0x280);Table(0xb4,3,models,0x38);Table(0x64,6,sides,8);Table(0x70,1,boxes,48);
            Table(0x7c,6,planes,20);Table(0x88,2,nodes,12,6);Table(0x94,3,leaves,16);
            Table(0xa8,4,leafBrushes,2);Table(0xc0,3,brushes,8);Set(bsp,nodes);
            Set(models+0x24,1);Set(models+0x38+0x24,0);Set(models+0x70+0x24,-3);
            Set(nodes,planes);Set(nodes+4,-2);Set(nodes+8,-3);
            // A deliberately invalid world-only branch must not be traversed.
            Set(nodes+12,planes);Set(nodes+16,1);Set(nodes+20,1);
            Set(leaves,1u);Set(leaves+16,1u);Set<std::uint16_t>(leaves+16+10,2);
            Set<std::uint16_t>(leaves+32+8,2);Set<std::uint16_t>(leaves+32+10,2);
            Set<std::uint16_t>(leafBrushes,0);Set<std::uint16_t>(leafBrushes+2,1);
            Set<std::uint16_t>(leafBrushes+4,1);Set<std::uint16_t>(leafBrushes+6,0);
            Set(brushes,0x10000u);Set<std::uint16_t>(brushes+4,6);
            Set(brushes+8,0x80000000u);Set<std::uint16_t>(brushes+12,0xffff);
            for(unsigned i=0;i<6;++i)
            {
                Set(sides+8*i,planes+20*i);Set<std::uint16_t>(sides+8*i+4,std::uint16_t(i));
                Set<std::uint16_t>(sides+8*i+6,0);
                Set(planes+20*i+4*(i/2),i%2?-1.f:1.f);Set(planes+20*i+12,10.f);
                Set<std::uint16_t>(boxes+32+2*i,std::uint16_t(i));
            }
            for(unsigned i=0;i<3;++i){Set(boxes+4*i,20.f);Set(boxes+16+4*i,30.f);}
            Block(surfaces,7*8);Block(names,7*32);Set(bsp+0x23c,6u);Set(bsp+0x240,names);
            Set(bsp+0x244,surfaces);Set(bsp+0x248,7u);
            for(unsigned i=0;i<7;++i){Set(surfaces+8*i,names+32*i);Set<std::uint16_t>(surfaces+8*i+4,std::uint16_t(10+i));
                Set<std::uint16_t>(surfaces+8*i+6,std::uint16_t(0x80+i));Text(names+32*i,i==6?"empty":"model-face");}
        }
    };
}
