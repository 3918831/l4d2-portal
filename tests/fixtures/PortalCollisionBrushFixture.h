#pragma once
#include "PortalCollisionStudioFixture.h"
#include "../../src/Portal/PortalBrushResource.h"
#include "../../src/Portal/PortalGroupNative.h"
#include <vector>

namespace BrushTest
{
    namespace N=PortalDynamicNative;namespace Q=N::Q;
    struct Memory:PortalBsp::IMemoryReader
    {
        bool IsReadableRange(std::uintptr_t p,std::size_t n)const override
        {
            if(!p||!n||p>UINT32_MAX||n>std::uint64_t(UINT32_MAX)+1-p)return false;
            const auto end=std::uint64_t(p)+n;
            while(std::uint64_t(p)<end){MEMORY_BASIC_INFORMATION info{};
                if(!VirtualQuery(reinterpret_cast<void*>(p),&info,sizeof(info))||info.State!=MEM_COMMIT
                    ||(info.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;
                const auto next=std::uint64_t(reinterpret_cast<std::uintptr_t>(info.BaseAddress))+info.RegionSize;
                if(next<=p)return false;if(next>=end)return true;p=std::uintptr_t(next);}
            return true;
        }
        bool Read(std::uintptr_t p,void* out,std::size_t n)const override
        {return n<=UINT32_MAX&&IsReadableRange(p,n)&&PortalGroupNative::Copy(reinterpret_cast<void*>(p),out,unsigned(n));}
    };
    struct Map
    {
        std::vector<unsigned char> image=std::vector<unsigned char>(0x6e0d00);
        std::array<unsigned char,3*0x38> models{};
        std::array<unsigned char,2*0x44> modern{};
        std::array<std::uint32_t,8> brushes{};
        std::array<void*,2> solids{reinterpret_cast<void*>(0x12340000),reinterpret_cast<void*>(0x12340010)};
        std::uintptr_t base=reinterpret_cast<std::uintptr_t>(image.data());Memory memory;
        template<class T>static void Put(std::uintptr_t p,T v){std::memcpy(reinterpret_cast<void*>(p),&v,sizeof(v));}
        Map()
        {
            Put(base+0x6883b0,0x12345678u);Put(base+0x688464,3u);Put(base+0x688468,models.data());Put(base+0x68846c,3u);
            Put(base+0x688470,4u);Put(base+0x688474,brushes.data());Put(base+0x688478,4u);
            for(unsigned i=0;i<3;++i){Put(Model(i)+0x28,std::uint16_t(0x8002));Put(Model(i)+0x2c,solids.data());}
            Put(base+0x688618,2u);Put(base+0x68861c,modern.data());Put(base+0x688620,2u);
            Put(reinterpret_cast<std::uintptr_t>(modern.data())+2,std::uint16_t(1));
            Put(reinterpret_cast<std::uintptr_t>(modern.data())+0x44+2,std::uint16_t(1));
        }
        std::uintptr_t Model(unsigned index)const{return reinterpret_cast<std::uintptr_t>(models.data())+index*0x38;}
    };
    struct Collider:StudioTest::Collider
    {
        int index=2;bool indexException=false;
        Collider(){Set(1,0);}
        int ModelIndex()override{Touch();if(indexException)RaiseException(0xe0424253,0,0,nullptr);return index;}
    };
    struct Support
    {
        void* slots[24]{};struct View{void** table;Support* owner;}view{slots,this};
        int level=4;bool exception=false;unsigned calls=0;std::function<void()> during;
        Support(){slots[23]=reinterpret_cast<void*>(&Level);}
        static int __fastcall Level(void* object,void*,int feature)
        {auto& s=*static_cast<View*>(object)->owner;assert(!feature);++s.calls;
            if(s.exception)RaiseException(0xe0424254,0,0,nullptr);if(s.during)s.during();return s.level;}
    };
}
