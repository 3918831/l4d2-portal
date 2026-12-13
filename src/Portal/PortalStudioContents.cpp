#include "PortalStudioContents.h"
namespace PortalStudioContents
{
    namespace
    {
        constexpr unsigned kHeaderReadEnd=0x18e,kBoneStride=0xd8,kBoneContents=0xb4;
        template<class T>bool Read(const PortalBsp::IMemoryReader& memory,std::uintptr_t base,unsigned offset,T& value)
        {
            const auto address=std::uint64_t(base)+offset;
            return base && address<=UINT32_MAX-(sizeof(T)-1)
                && memory.IsReadableRange(std::uintptr_t(address),sizeof(T))
                && memory.Read(std::uintptr_t(address),&value,sizeof(T));
        }
        bool Header(const PortalBsp::IMemoryReader& memory,std::uintptr_t address,Metadata& h)
        {
            // datacache c960 uses +4c for allocation/cache/memcpy length.
            // engine da040: count+9c;177780: index+a0,stride d8,contents+b4.
            // engine179ff0: header contents+14c/full surface word+18c.
            // Validate declared storage BEFORE reading later fields. A readable
            // adjacent allocation is not part of this model.
            return Read(memory,address,0x4c,h.length)&&h.length>=int(kHeaderReadEnd)&&h.length<=int(kMaxModelBytes)
                &&address<=UINT32_MAX-(unsigned(h.length)-1)&&Read(memory,address,0x9c,h.boneCount)
                &&Read(memory,address,0xa0,h.boneOffset)&&Read(memory,address,0x14c,h.contents)
                &&Read(memory,address,0x18c,h.surface);
        }
        bool SameHeader(const Metadata& a,const Metadata& b)
        {return a.length==b.length&&a.boneCount==b.boneCount&&a.boneOffset==b.boneOffset&&a.contents==b.contents&&a.surface==b.surface;}
        bool Bounds(const PortalBsp::IMemoryReader& memory,std::uintptr_t address,const Metadata& h)
        {
            if(h.length<int(kHeaderReadEnd)||h.length>int(kMaxModelBytes)||h.boneCount<0||h.boneCount>int(kMaxBones)
                ||h.boneOffset<0||address>UINT32_MAX-(unsigned(h.length)-1))return false;
            const auto bytes=std::uint64_t(unsigned(h.boneCount))*kBoneStride;
            if(std::uint64_t(unsigned(h.boneOffset))+bytes>unsigned(h.length))return false;
            if(!memory.IsReadableRange(address,kHeaderReadEnd))return false;
            return !h.boneCount || (h.boneOffset>=int(kHeaderReadEnd)
                &&memory.IsReadableRange(address+unsigned(h.boneOffset),std::size_t(bytes)));
        }
    }
    bool Capture(const PortalBsp::IMemoryReader& memory,std::uintptr_t address,Snapshot& output,const char*& reason)
    {
        try
        {
            Snapshot pending;reason="studio-contents-header-unavailable";
            if(!Header(memory,address,pending.header_))return false;
            reason="studio-contents-bounds";if(!Bounds(memory,address,pending.header_))return false;
            const auto& h=pending.header_;pending.bones_.resize(h.boneCount);reason="studio-contents-bone-unavailable";
            for(unsigned i=0;i<pending.bones_.size();++i)
                if(!Read(memory,address,unsigned(h.boneOffset)+i*kBoneStride+kBoneContents,pending.bones_[i]))return false;
            Metadata after;reason="studio-contents-header-changed";
            if(!Header(memory,address,after)||!SameHeader(h,after))return false;
            reason="studio-contents-bone-changed";
            for(unsigned i=0;i<pending.bones_.size();++i)
            {
                Word current=0;if(!Read(memory,address,unsigned(h.boneOffset)+i*kBoneStride+kBoneContents,current)
                    ||current!=pending.bones_[i])return false;
            }
            reason="studio-contents-header-changed";
            if(!Header(memory,address,after)||!SameHeader(h,after))return false;
            pending.ready_=true;output=std::move(pending);reason="studio-contents-complete";return true;
        }
        catch(...){reason="studio-contents-copy-exception";return false;}
    }
    bool Same(const Snapshot& a,const Snapshot& b)
    {return a.ready_&&b.ready_&&SameHeader(a.header_,b.header_)&&a.bones_==b.bones_;}
    bool ResolveLegacy(const Snapshot& input,const std::vector<Word>& ids,std::vector<Word>& output)
    {
        if(!input.ready_||ids.empty()||ids.size()>kMaxConvexes)return false;
        try
        {
            std::vector<Word> pending;pending.reserve(ids.size());
            for(const auto id:ids)
            {
                if(id>input.bones_.size())return false;
                pending.push_back(id?input.bones_[id-1]:input.header_.contents);
            }
            output=std::move(pending);return true;
        }
        catch(...){return false;}
    }
}
