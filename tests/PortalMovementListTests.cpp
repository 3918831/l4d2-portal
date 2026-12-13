#include "../src/Portal/PortalMovementList.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <stdexcept>
namespace L=PortalMovementList;
namespace O=L::O;
namespace F=L::F;
using W=L::Word;
using Domain=F::S::P::Domain;
struct Fixture : L::Memory
{
    static constexpr W base=0x10000000,ptr=0x100000;
    W data[0x548/4]{},external[256]{};
    L::Preparation p;
    mutable unsigned reads=0;
    unsigned fail=0,throwAt=0,changeAt=0,cancelAt=0,nestedAt=0;
    mutable bool live=true;
    mutable unsigned nested=0;
    W& At(unsigned offset){return data[offset/4];}
    Fixture()
    {
        p.map=3;p.invocation=42;p.generation=9;p.player=1;p.list=ptr+4;p.engineBase=base;p.owner=0x9824;
        p.complete=true;
        p.requested={{-23,-20,-30},{16,25,35}};
        O::Bounds bounds{{-24,-21,-31},{17,26,36}};
        At(0)=base+0x38766c;At(4)=base+0x387658;
        std::memcpy(data+0x528/4,&bounds,sizeof(bounds));At(0x540)=p.owner;
        for(unsigned offset:{0xf8u,0x310u})
        {
            At(offset)=At(offset+0x214)=ptr+offset+16;
            At(offset+4)=64;At(offset+8)=~0u;At(offset+0x210)=2;
        }
        for(unsigned i=0;i<2;++i)
        {
            O::Actor a;a.partition={{3,0x5002+i,p.domain},200+i,300+i};a.trace=a.partition;
            O::Prop b{15+i,400+i,500+i};
            p.inserted.push_back({a,600+i});p.inserted.push_back({b,700+i});
            At(0x108+8*i)=200+i;At(0x10c+8*i)=600+i;
            At(0x320+8*i)=400+i;At(0x324+8*i)=700+i;
        }
    }
    bool IsReadableRange(std::uintptr_t a,std::size_t n)const override
    {
        return (n<=sizeof(data)&&a>=ptr&&a-ptr<=sizeof(data)-n)||
            (n<=sizeof(external)&&a>=ptr*2&&a-ptr*2<=sizeof(external)-n);
    }
    bool Read(std::uintptr_t a,void* to,std::size_t n)const override
    {
        assert(live&&n);
        ++reads;
        if(throwAt==reads)throw std::runtime_error("input");
        if(fail==reads||!IsReadableRange(a,n))return false;
        const auto* b=reinterpret_cast<const unsigned char*>(a>=ptr*2?external:data);
        std::memcpy(to,b+(a>=ptr*2?a-ptr*2:a-ptr),n);
        if(changeAt==reads)static_cast<unsigned char*>(to)[0]^=1;
        if(nestedAt==reads)
        {
            F::Prepared r;
            assert(!L::Copy(*this,p,[](const auto&){return true;},r));++nested;
        }
        if(cancelAt==reads)live=false;
        return true;
    }
    bool Copy(F::Prepared& o)const
    {
        return L::Copy(*this,p,[&](const auto& prep){return live && &prep==&p;},o);
    }
    void Reject()const
    {
        F::Prepared o;o.complete=true;o.map=512;
        assert(!Copy(o));assert(o.complete&&o.map==512&&o.members.empty());
    }
};
struct WorldFixture:Fixture
{
    L::BspMembers bsp{true,{7,2,6},{33,18}};
    WorldFixture()
    {
        At(8)=At(0x9c)=ptr+0x18;
        At(0xc)=64;At(0x10)=~0u;At(0x98)=3;
        At(0xa0)=At(0xf4)=ptr+0xb0;
        At(0xa4)=32;At(0xa8)=~0u;At(0xf0)=2;
        At(0x544)=1;
        std::memcpy(&At(0x18),bsp.brushes.data(),6);
        std::memcpy(&At(0xb0),bsp.displacements.data(),4);
    }
    bool Verified(F::Prepared& result)const
    {
        return L::CopyChecked(*this,p,[&](const auto& current){return live && &current==&p;},bsp,result);
    }
    void RejectWorld()const
    {
        F::Prepared result;result.map=903;result.complete=true;
        assert(!Verified(result)&&result.map==903&&result.complete&&result.members.empty());
    }
};
static void WorldCases()
{
    constexpr auto ptr=Fixture::ptr;
    F::Prepared out;
    WorldFixture initial;
    assert(initial.Verified(out)&&out.complete&&out.members.size()==4);
    const auto reads=initial.reads;
    for(unsigned i=1;i<=reads;++i)for(unsigned mode=0;mode<5;++mode)
    {
        WorldFixture t;
        if(!mode)t.fail=i;
        if(mode==1)t.throwAt=i;
        if(mode==2)t.cancelAt=i;
        if(mode==3)t.nestedAt=i;
        if(mode==4)t.changeAt=i;
        t.RejectWorld();
        assert((mode==4||t.reads==i)&&t.nested==(mode==3?1u:0u));
    }
    for(unsigned mode=0;mode<16;++mode)
    {
        WorldFixture t;
        switch(mode)
        {
        case 0:t.At(0x544)=0;break;
        case 1:std::swap(t.bsp.brushes[1],t.bsp.brushes[2]);break;
        case 2:std::swap(t.bsp.displacements[0],t.bsp.displacements[1]);break;
        case 3:t.At(0x98)=2;break;
        case 4:t.At(0xf0)=1;break;
        case 5:t.At(0x9c)+=4;break;
        case 6:t.At(0xf4)+=4;break;
        case 7:t.At(0xc)=65;break;
        case 8:t.At(0xa4)=31;break;
        case 9:t.At(0x10)=0;break;
        case 10:t.At(0xa8)=1;break;
        case 11:t.At(8)=t.At(0x9c)=ptr+0x108;t.At(0xc)=128;t.At(0x10)=0;break;
        case 12:t.At(0xa0)=t.At(0xf4)=0xfffffffcu;t.At(0xa4)=64;t.At(0xa8)=0;break;
        case 13:t.bsp.brushes.clear();break;
        case 14:t.bsp.displacements.clear();break;
        case 15:
            t.At(8)=t.At(0x9c)=ptr*2;t.At(0xc)=128;t.At(0x10)=0;
            t.At(0xa0)=t.At(0xf4)=ptr*2+16;t.At(0xa4)=64;t.At(0xa8)=0;
            std::memcpy(t.external,t.bsp.brushes.data(),6);
            std::memcpy(t.external+4,t.bsp.displacements.data(),4);break;
        }
        t.RejectWorld();
    }
    WorldFixture empty;
    empty.At(0x98)=empty.At(0xf0)=empty.At(0x544)=0;empty.bsp={};
    assert(empty.Verified(out));
    empty.At(8)=empty.At(0x9c)=empty.ptr*2;empty.At(0xc)=128;empty.At(0x10)=0;
    empty.At(0xa0)=empty.At(0xf4)=empty.ptr*2+256;empty.At(0xa4)=64;empty.At(0xa8)=0;
    assert(empty.Verified(out));
    std::printf("world lanes: %u reads x 5, 16 malformed cases and empty storage passed\n",reads);
}
int main()
{
    WorldCases();
    Fixture f;F::Prepared result;
    assert(f.Copy(result)&&result.complete&&result.members.size()==4);
    assert(result.player==1&&result.map==3&&result.invocation==42&&result.generation==9);
    assert(result.list==f.p.list&&result.stored.mins[0]==-24&&result.stored.maxs[1]==26);
    assert(std::get<O::Actor>(result.members[0]).partition.token==200);
    assert(std::get<O::Prop>(result.members[1]).index==15);
    const auto reads=f.reads;
    assert(reads>1&&reads<64);
    for(unsigned i=1;i<=reads;++i)for(unsigned mode=0;mode<5;++mode)
    {
        Fixture t;
        if(!mode)t.fail=i;
        if(mode==1)t.throwAt=i;
        if(mode==2)t.cancelAt=i;
        if(mode==3)t.nestedAt=i;
        if(mode==4)t.changeAt=i;
        t.Reject();
        assert((mode==4?t.reads>=i:t.reads==i)&&t.nested==(mode==3?1u:0u));
    }
    std::printf("movement list: %u reads, %u stop cases, %u corrupted reads\n",reads,reads*4,reads);
    for(unsigned mode=0;mode<41;++mode)
    {
        Fixture t;auto& p=t.p;
        switch(mode)
        {
        case 0:p.complete=false;break;
        case 1:p.generation=0;break;
        case 2:p.player=UINT32_MAX;break;
        case 3:p.map=0;break;
        case 4:p.invocation=0;break;
        case 5:p.list=2;break;
        case 6:p.list=0xfffffffcu;break;
        case 7:p.owner++;break;
        case 8:p.engineBase+=4;break;
        case 9:p.requested.mins[2]++;break;
        case 10:t.At(0x540)=0;break;
        case 11:t.At(0)++;break;
        case 12:t.At(4)++;break;
        case 13:t.At(0x308)=65;break;
        case 14:t.At(0x520)=UINT32_MAX;break;
        case 15:t.At(0xf8)=0;break;
        case 16:t.At(0x310)=0;break;
        case 17:t.At(0x30c)++;break;
        case 18:t.At(0x524)++;break;
        case 19:t.At(0x100)=0;break;
        case 20:t.At(0x314)=65;break;
        case 21:std::swap(p.inserted[0],p.inserted[2]);break;
        case 22:std::swap(p.inserted[1],p.inserted[3]);break;
        case 23:p.inserted.pop_back();break;
        case 24:p.inserted[2]=p.inserted[0];t.At(0x110)=200;t.At(0x114)=600;break;
        case 25:std::get<O::Actor>(p.inserted[0].key).partition.identity.map=4;break;
        case 26:std::get<O::Actor>(p.inserted[0].key).trace.identity.handle++;break;
        case 27:std::get<O::Prop>(p.inserted[1].key).model=0;break;
        case 28:p.inserted[0].collideable=0;break;
        case 29:t.At(0x10c)++;break;
        case 30:t.At(0x324)++;break;
        case 31:t.At(0x108)++;break;
        case 32:t.At(0x328)++;break;
        case 33:t.At(0x528)=0x7fc00000;break;
        case 34:t.At(0x53c)=0x7f800000;break;
        case 35:p.inserted.resize(4097);break;
        case 36:t.live=false;break;
        case 37:t.At(0xfc)=1;break;
        case 38:t.At(0x310)=t.At(0x524)=0xfffffff8u;t.At(0x318)=0;t.At(0x314)=128;break;
        case 39:p.domain=Domain::Server;break;
        case 40:t.At(0x544)=2;break;
        }
        t.Reject();
    }
    std::puts("movement list: 41 malformed, stale and misordered inputs rejected");
    Fixture moved;
    std::memcpy(moved.external,&moved.At(0x108),16);
    moved.At(0xf8)=moved.At(0x30c)=Fixture::ptr*2;
    moved.At(0x100)=0;moved.At(0xfc)=128;
    assert(moved.Copy(result)&&result.members.size()==4);
    moved.external[1]++;moved.Reject();
    Fixture empty;
    empty.At(0x308)=empty.At(0x520)=0;empty.p.inserted.clear();
    assert(empty.Copy(result)&&result.members.empty());
    assert(!L::Copy(empty,empty.p,{},result));
    unsigned n=0;
    assert(!L::Copy(empty,empty.p,[&](const auto&){if(++n==2)throw 42;return true;},result));
    assert(empty.Copy(result));
    std::puts("movement list: external storage, missing protection, empty and recovery passed");
}
