#pragma once
#include "../../src/Portal/PortalStudioContents.h"
#include <cstring>
#include <functional>
#include <cassert>
namespace StudioContentsTest
{
    struct Memory:PortalBsp::IMemoryReader
    {
        std::vector<unsigned char> bytes;
        std::uintptr_t base=0x200000;
        std::uintptr_t denied=0,failed=0;
        mutable unsigned reads=0;
        mutable std::function<void(std::uintptr_t,unsigned)> during;
        explicit Memory(unsigned count=3):bytes(0x200+count*0xd8)
        {
            Put<std::int32_t>(0x4c,std::int32_t(bytes.size()));Put<std::int32_t>(0x9c,std::int32_t(count));
            Put<std::int32_t>(0xa0,count?0x200:0);Put<std::uint32_t>(0x14c,0x80000009);Put<std::uint16_t>(0x18c,0xffff);
            for(unsigned i=0;i<count;++i)Bone(i,i==0?1:i==1?0:0x80000002);
        }
        template<class T>void Put(unsigned offset,T value)
        {assert(offset<=bytes.size()&&sizeof(T)<=bytes.size()-offset);std::memcpy(bytes.data()+offset,&value,sizeof(value));}
        void Bone(unsigned index,std::uint32_t value){Put<std::uint32_t>(0x200+index*0xd8+0xb4,value);}
        bool IsReadableRange(std::uintptr_t at,std::size_t size)const override
        {return !(denied&&at<=denied&&size>denied-at)&&at>=base&&at-base<=bytes.size()&&size<=bytes.size()-(at-base);}
        bool Read(std::uintptr_t at,void* out,std::size_t size)const override
        {
            ++reads;if(during)during(at,reads);
            if((failed&&at<=failed&&size>failed-at)||!IsReadableRange(at,size))return false;
            std::memcpy(out,bytes.data()+at-base,size);return true;
        }
    };
}
