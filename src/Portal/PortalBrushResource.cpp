#include "PortalBrushResource.h"
#include "PortalBspTypes.h"
#include <cstring>

namespace PortalBrushResource
{
    static_assert(Snapshot{}.bspTables.size()==PortalBsp::kRequiredArrays.size(),"BSP resource table inventory");
    namespace
    {
        bool Address(std::uint64_t p,std::size_t n)
        {return p&&p<=UINT32_MAX&&n&&n<=std::uint64_t(UINT32_MAX)+1-p;}
        bool Bytes(const PortalBsp::IMemoryReader& memory,std::uint64_t p,void* out,std::size_t n)
        {return Address(p,n)&&memory.IsReadableRange(std::uintptr_t(p),n)&&memory.Read(std::uintptr_t(p),out,n);}
        template<class T>bool Read(const PortalBsp::IMemoryReader& memory,std::uint64_t p,T& out)
        {return Bytes(memory,p,&out,sizeof(out));}
        bool Table(const PortalBsp::IMemoryReader& m,const std::array<std::uint32_t,3>& t,unsigned stride,
            unsigned delta=0,bool empty=false)
        {
            if(t[0]>1u<<20||t[2]>1u<<20||t[2]!=t[0]+delta)return false;
            if(!t[0])return empty&&!delta;
            return Address(t[1],std::size_t(t[2])*stride)&&m.IsReadableRange(t[1],std::size_t(t[2])*stride);
        }
        Snapshot Once(const PortalBsp::IMemoryReader& m,std::uintptr_t engine,int index,Backend backend)
        {
            auto fail=[](const char* why){Snapshot r;r.reason=why;return r;};
            if(!engine||engine>UINT32_MAX-0x688624||index<2
                ||(backend!=Backend::Legacy&&backend!=Backend::Physics2&&backend!=Backend::Bsp))return fail("brush-resource-input");
            Snapshot r;r.engine=std::uint32_t(engine);r.index=std::uint32_t(index);r.backend=backend;
            const auto base=engine+0x6883b0;
            if(!Read(m,base,r.root)||!r.root||!Read(m,base+0xb4,r.modelTable)||!Table(m,r.modelTable,0x38)
                ||std::uint32_t(index-1)>=r.modelTable[0])return fail("brush-model-inventory");
            if(!Read(m,base+0xc0,r.brushTable)||!Table(m,r.brushTable,8,0,backend==Backend::Bsp))return fail("brush-contents-inventory");
            r.brushCount=r.brushTable[0];r.brushes=r.brushTable[1];
            r.model=r.modelTable[1]+std::uint32_t(index-1)*0x38;
            if(!Read(m,r.model,r.modelBytes))return fail("brush-model-read");
            if(backend==Backend::Legacy)
            {
                std::uint16_t rawCount=0;std::uint32_t solids=0;
                std::memcpy(&rawCount,r.modelBytes.data()+0x28,2);std::memcpy(&solids,r.modelBytes.data()+0x2c,4);
                const unsigned count=rawCount&0x7fff;
                if(!count||!Address(solids,std::size_t(count)*4)||!m.IsReadableRange(solids,std::size_t(count)*4)
                    ||!Read(m,solids,r.firstSolid)||!r.firstSolid)return fail("brush-vcollide-unavailable");
                r.resource=r.model+0x28;
            }
            else if(backend==Backend::Physics2)
            {
                if(!Read(m,engine+0x688618,r.physics2Table)||!Table(m,r.physics2Table,0x44)
                    ||std::uint32_t(index-2)>=r.physics2Table[0])return fail("brush-physics2-inventory");
                r.resource=r.physics2Table[1]+std::uint32_t(index-2)*0x44;
                if(!Read(m,r.resource,r.physics2Bytes))return fail("brush-physics2-read");
                std::uint16_t count=0;std::memcpy(&count,r.physics2Bytes.data()+2,2);
                if(!count)return fail("brush-physics2-unavailable");
            }
            else
            {
                for(unsigned i=0;i<r.bspTables.size();++i)
                {
                    const auto& layout=PortalBsp::kRequiredArrays[i];
                    if(!Read(m,base+layout.canonicalCountOffset,r.bspTables[i])
                        ||!Table(m,r.bspTables[i],unsigned(layout.elementSize),layout.validatedCountDelta,i!=2&&i!=3&&i!=4))
                        return fail("brush-bsp-table-unavailable");
                }
                if(r.root!=r.bspTables[3][1]||r.brushTable!=r.bspTables[6])return fail("brush-bsp-inventory-changed");
                std::memcpy(&r.headnode,r.modelBytes.data()+0x24,4);
                if(r.headnode>=0?std::uint32_t(r.headnode)>=r.bspTables[3][0]
                    :std::uint64_t(-1-std::int64_t(r.headnode))>=r.bspTables[4][0])return fail("brush-bsp-headnode-unavailable");
                if(!Read(m,base+0x23c,r.surfaceTable)||r.surfaceTable[0]>2048
                    ||r.surfaceTable[3]!=r.surfaceTable[0]+1
                    ||!Table(m,{r.surfaceTable[3],r.surfaceTable[2],r.surfaceTable[3]},8))return fail("brush-bsp-surfaces-unavailable");
                r.resource=r.model;
            }
            r.complete=true;r.reason="complete";return r;
        }
    }
    bool Same(const Snapshot& a,const Snapshot& b)
    {
        return a.complete&&b.complete&&a.backend==b.backend&&a.engine==b.engine&&a.index==b.index&&a.root==b.root
            &&a.model==b.model&&a.resource==b.resource&&a.firstSolid==b.firstSolid&&a.brushes==b.brushes&&a.brushCount==b.brushCount
            &&a.modelTable==b.modelTable&&a.brushTable==b.brushTable&&a.physics2Table==b.physics2Table
            &&a.modelBytes==b.modelBytes&&a.physics2Bytes==b.physics2Bytes
            &&a.headnode==b.headnode&&a.bspTables==b.bspTables&&a.surfaceTable==b.surfaceTable;
    }
    Snapshot Capture(const PortalBsp::IMemoryReader& m,std::uintptr_t engine,int index,Backend backend)
    {
        auto first=Once(m,engine,index,backend);if(!first.complete)return first;
        const auto second=Once(m,engine,index,backend);
        if(!Same(first,second)){Snapshot r;r.reason="brush-resource-changed";return r;}
        return first;
    }
}
