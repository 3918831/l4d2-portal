#pragma once
#include "PortalClientPopulationFixture.h"
#include "../../src/Portal/PortalServerSnapshot.h"
#include <chrono>
#include <cstdio>
#include <cstring>

namespace S=PortalServerSnapshot;
namespace L=PortalLocalDelivery;

namespace
{
    constexpr L::Endpoint ep{5,91,0,L::Path::LocalPrimary};
    constexpr W engine=0x20000000,host=0x30000000,sv=engine+0x645558;
    constexpr W participants=0x40000000,recipient=participants+0x1000,edicts=recipient+0x22000;
    constexpr W sendFrame=edicts+0x8000,snap=sendFrame+0x200,entries=snap+0x100;
    constexpr W indices=entries+0x6000,types=indices+0x1000,method=types+0x10000;
    constexpr W listBase=host+0x7e0760;
    constexpr W row(W i){return entries+12*i;}
    constexpr W classId(W i){return types+32*i+12;}
    constexpr W obj(W i){return method+0x100+1024*i;}
    constexpr W slot(W i){return listBase+4+16*i;}
    L::Image Observed()
    {
        L::Image v;
        v.tick=301;v.from=-1;v.maximum=0;v.updated=5;
        v.baseline=1;v.updateBaseline=true;v.bits=5;v.first=2;v.bytes={0x97};
        return v;
    }

    struct Local final:PortalBsp::IMemoryReader
    {
        struct Region {W addr;std::vector<unsigned char> bytes;};
        std::vector<Region> ranges;
        Scene peer;
        L::Ledger book{ep};
        S::Borrow input{ep,server(1),engine,host,recipient,sendFrame,snap};
        std::function<void(W)> after;
        std::function<bool()> scope=[](){return true;};
        W unavailable=0;
        mutable unsigned reads=0,total=0;
        void RegionAt(W a,W n){ranges.push_back({a,std::vector<unsigned char>(n)});}
        const unsigned char* Ptr(W a,std::size_t n)const
        {
            for(auto& block:ranges)
                if(a>=block.addr&&n<=block.bytes.size()&&a-block.addr<=block.bytes.size()-n)
                    return block.bytes.data()+(a-block.addr);
            return nullptr;
        }
        bool IsReadableRange(std::uintptr_t a,std::size_t n)const override
        {
            return Ptr(a,n)&&!(unavailable>=a&&unavailable-a<n);
        }
        bool Read(std::uintptr_t a,void* out,std::size_t n)const override
        {
            ++reads;total+=unsigned(n);
            if(!IsReadableRange(a,n))return false;
            std::memcpy(out,Ptr(a,n),n);
            if(after)after(a);
            return true;
        }
        void Put(W a,W v,unsigned n=4)
        {
            auto p=const_cast<unsigned char*>(Ptr(a,n));
            if(!p)throw 42;
            std::memcpy(p,&v,n);
        }
        explicit Local(bool dense=false):peer(dense)
        {
            RegionAt(sv,0x224);RegionAt(host+0x75e9b8,4);RegionAt(listBase,4+2048*16);
            RegionAt(participants,method+0x100-participants);RegionAt(obj(0),2048*1024);
            Put(sv+12,301);Put(sv+0x114,participants);Put(sv+0x120,18);
            Put(sv+0x214,2048);Put(sv+0x21c,edicts);Put(participants,recipient);
            Put(recipient+0x30,0);Put(recipient+0x34,1);
            Put(recipient+0x1d770,sendFrame);Put(recipient+0x1d774,edicts+16);
            Put(recipient+0x1f77c,sendFrame+12);
            Put(sendFrame+8,301);Put(sendFrame+0x118,snap);
            Put(snap+4,301);Put(snap+8,entries);Put(snap+12,2048);
            Put(snap+16,indices);Put(snap+20,W(peer.live.size()));
            Put(host+0x75e9b8,listBase);Put(listBase,host+0x5f3a78);Put(method+4,host+0x57540);Put(method+8,host+0x2c070);
            W k=0;
            for(W i=0;i<2048;++i)Put(row(i)+4,UINT32_MAX);
            for(W i:peer.live)
            {
                Put(indices+2*k++,i,2);
                Put(row(i),types+32*i);Put(row(i)+4,serial(i));Put(row(i)+8,i+1);
                Put(classId(i),id(i));
                Put(obj(i)+0x28,edicts+16*i);Put(edicts+16*i+4,serial(i));
                Put(edicts+16*i+8,obj(i)+24);Put(edicts+16*i+12,obj(i));
                Put(obj(i),method);Put(obj(i)+0x3a0,server(i));
                Put(slot(i),obj(i));Put(slot(i)+4,server(i)>>12);
            }
            for(W i=0;i<64;++i)Put(sendFrame+12+4*i,peer.Get(frame+12+4*i));
        }
        bool Record()
        {
            auto img=Observed();img.updated=W(peer.live.size()&2047u);
            return S::Commit(book,*this,input,L::Outcome::Committed,img,scope);
        }
        I::Frame Deliver(W maximum=0,W updated=5)
        {
            auto image=Observed();image.maximum=maximum;image.updated=updated;image.first=0;image.bytes={5}; // same five entity bits
            auto key=book.Begin(ep,image);
            if(!key.update||!book.Returned(key,D::Stage::NetworkStart))return {};
            for(W i:peer.live)if(!peer.Add(book,key,i))return {};
            if(!book.Returned(key,D::Stage::PostStart)||!book.Returned(key,D::Stage::PostEnd)
                ||!book.Returned(key,D::Stage::NetworkEnd))return {};
            peer.borrow.key=key;
            return book.Finish(peer,peer.borrow,peer);
        }
    };
}
