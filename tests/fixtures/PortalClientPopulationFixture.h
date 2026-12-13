#pragma once
#include "../../src/Portal/PortalClientPopulation.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <thread>

namespace P=PortalClientPopulation;
namespace D=PortalClientDelivery;
namespace I=PortalClientInventory;
using W=I::Word;
namespace
{
    // Controlled addresses, separate sources for transmit, births and cache.
    constexpr W module=0x10000000,list=module+0x74a574,first=list-0x10010;
    constexpr W frame=list+0x9000,table=frame+512,primary=table+128,objects=table+512;
    constexpr W storage=first-4,listMethods=table+256;
    constexpr W info(W i){return first+16*i;}
    constexpr W cache(W i){return list+40+8*i;}
    constexpr W entity(W i){return objects+512*i;}
    constexpr W network(W i){return entity(i)+8;}
    constexpr W type(W i){return entity(i)+416;}
    constexpr W serial(W i){return (i*17)&1023;}
    constexpr W server(W i){return 0xabc00000|(serial(i)<<12)|i;}
    constexpr W client(W i){return (serial(i)<<12)|i;}
    constexpr W id(W i){return i%89;}

    struct Scene final : PortalBsp::IMemoryReader,P::Access,P::Witness
    {
        D::Receiver receiver;
        D::Pack sent;
        P::Borrow borrow{};
        std::vector<unsigned char> bytes;
        std::vector<W> live;
        mutable unsigned reads=0,calls=0,checks=0,traffic=0;
        bool valid=true;
        W unreadable=0;
        std::function<void(W)> onRead;
        std::function<void(W,P::Links&)> onDescribe;
        std::function<void()> onCurrent;
        void Put(W a,W value){std::memcpy(&bytes.at(a-storage),&value,4);}
        W Get(W a)const{W v;std::memcpy(&v,&bytes.at(a-storage),4);return v;}
        bool IsReadableRange(std::uintptr_t a,std::size_t n) const override
        {
            return a>=storage&&n<=bytes.size()&&a-storage<=bytes.size()-n
                &&!(unreadable>=a&&unreadable-a<n);
        }
        bool Read(std::uintptr_t a,void* out,std::size_t n)const override
        {
            ++reads;traffic+=unsigned(n);
            if(!IsReadableRange(a,n))return false;
            std::memcpy(out,&bytes[a-storage],n);
            if(onRead)onRead(W(a));
            return true;
        }
        bool Current(const P::Event&)const override
        {
            ++checks;
            if(onCurrent)onCurrent();
            return valid;
        }
        bool Current(const P::Borrow& b) const override
        {
            ++checks;
            if(onCurrent)onCurrent();
            return valid&&b.client==module&&b.list==list&&b.frame==frame&&b.player==client(1);
        }
        bool Describe(W net,P::Links& links)const override
        {
            ++calls;
            if(net<network(0)||net>network(2047)||(net-network(0))%512)return false;
            links={net-8,type((net-network(0))/512)};
            if(onDescribe)onDescribe(net,links);
            return true;
        }
        void Activate(W i,bool active)
        {
            const W addr=frame+12+4*(i/32),mask=W(1)<<(i%32);
            Put(addr,active?(Get(addr)|mask):(Get(addr)&~mask));
            Put(cache(i)+4,0x1234|(active?0:0x10000));
            sent.transmit.set(i,active);
        }
        template<class Ledger> bool Add(Ledger& book,D::Key key,W i)
        {
            const W word=Get(cache(i)+4);
            Put(cache(i)+4,word|0x10000);
            bool ok=book.Registration(*this,{key,P::Boundary::Added,module,list,entity(i),client(i)},*this);
            Put(cache(i)+4,word);
            return ok;
        }
        template<class Ledger> bool Remove(Ledger& book,D::Key key,W i)
        {
            // Simulate the removal interval, then restore the reusable
            // fixture storage for a same-address replacement.
            Put(entity(i)+0x178,UINT32_MAX);
            bool ok=book.Registration(*this,{key,P::Boundary::Removing,module,list,entity(i),client(i)},*this);
            Put(entity(i)+0x178,client(i));
            return ok;
        }
        Scene(bool dense=false):bytes(entity(2048)-storage)
        {
            sent.recipient=server(1);
            sent.source=D::Source::CurrentPack;
            Put(list,table);
            Put(storage,listMethods);Put(listMethods,module+0xbb8c0);Put(listMethods+4,module+0xbb9e0);
            Put(primary+4,module+0x420f0);
            Put(primary+28,module+0x19510);
            Put(table,module+0xb8d20);Put(table+8,module+0xbb4c0);
            Put(table+24,module+0xb8db0);Put(table+36,module+0xb8d40);
            Put(primary+8,module+0x42110);Put(primary+16,module+0x194e0);
            Put(list+36,2047);
            borrow={{5,1,301,0},client(1),module,list,frame};
            Put(frame+8,301);
            for(W i=0;i<2048;++i)
            {
                if(!dense&&i>1&&i!=31&&i!=32&&i!=2047)
                {
                    // Removal clears the two pointers, not the dormant word.
                    Put(cache(i)+4,0x1ffff);Put(info(i)+4,0xbeef);
                    continue;
                }
                live.push_back(i);
                sent.snapshot.push_back({server(i),serial(i),id(i)});
                Put(info(i),entity(i));Put(info(i)+4,serial(i));
                Put(cache(i),network(i));Put(entity(i),primary);
                Put(entity(i)+0x178,client(i));Put(type(i)+20,id(i));
                Activate(i,true);
            }
        }
        bool Prepare(W n=1,bool full=true)
        {
            const D::Key key={5,n,300+n,0};
            sent.key=borrow.key=key;Put(frame+8,key.tick);
            if(!receiver.Begin(sent,{key,full?D::Packet::Full:D::Packet::Delta})
                ||!receiver.Returned(key,D::Stage::NetworkStart))return false;
            if(full)for(W i:live)if(!receiver.Created(key,client(i),id(i)))return false;
            return Tail();
        }
        bool Tail()
        {
            return receiver.Returned(sent.key,D::Stage::PostStart)
                &&receiver.Returned(sent.key,D::Stage::PostEnd)
                &&receiver.Returned(sent.key,D::Stage::NetworkEnd);
        }
        I::Frame Capture(){return P::Capture(receiver,*this,borrow,*this);}
    };
}
