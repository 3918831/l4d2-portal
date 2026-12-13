#pragma once
#include "PortalServerSnapshotFixture.h"
#include "../../src/Portal/PortalLocalRoute.h"
#include <thread>
namespace R=PortalLocalRoute;
namespace
{
    constexpr W root=engine+0x4268ec,backdoor=engine+0x6afb68;
    constexpr W object=0x51000000,primaryState=object+8;
    constexpr W stateTable=engine+0x36a8a4,handlerTable=engine+0x36a814;
    constexpr W installedCount=21;
    struct Trial final:PortalBsp::IMemoryReader,P::Access
    {
        Local host;
        R::Owner owner;
        std::shared_ptr<R::Link> link;
        R::Client base{5,L::Path::LocalPrimary,engine,primaryState};
        R::Delivery delivery{base,primaryState+8};
        R::Packet packet;
        D::Key key;
        W slotId;
        D::Receiver::Current scope=[](){return true;};
        explicit Trial(W slot=0):slotId(slot)
        {
            auto& t=host;
            t.RegionAt(root,4);t.RegionAt(backdoor,4);t.RegionAt(object,0x200);
            t.RegionAt(handlerTable,0x100);
            t.Put(root,object);
            t.Put(primaryState,stateTable);t.Put(primaryState+8,handlerTable);
            t.Put(stateTable+0x3c,engine+0x93140);t.Put(handlerTable+0x5c,engine+0x1ebcb0);
            t.Put(primaryState+0x78,installedCount);t.Put(primaryState+0xd8,slot);
            t.Put(primaryState+0xd4,17); // camera index may differ from the player
            t.Put(primaryState+0x158,32);
            t.Put(sv+0x104,32);t.Put(sv+0x108,installedCount);t.Put(sv+0x120,32);
            if(slot)t.Put(participants,0);
            t.Put(participants+4*slot,recipient);
            t.Put(recipient+0x30,slot);t.Put(recipient+0x34,slot+1);
            t.Put(recipient+0x1d774,edicts+16*(slot+1));
            t.input.player=server(slot+1);
            Spawn();
        }
        void Spawn()
        {
            host.Put(primaryState+0x68,5);host.Put(primaryState+0xcc,UINT32_MAX);
            host.Put(recipient+0xec,5);
            link=owner.Start();
        }
        bool Bind()
        {
            if(!link||!link->Bind(*this,base,scope))return false;
            host.input.endpoint=link->Endpoint();
            host.Put(recipient+0xec,6);
            return true;
        }
        bool IsReadableRange(std::uintptr_t a,std::size_t n)const override
        {
            return host.IsReadableRange(a,n)||host.peer.IsReadableRange(a,n);
        }
        bool Read(std::uintptr_t a,void* dst,std::size_t n)const override
        {
            if(host.Ptr(W(a),n))return host.Read(a,dst,n);
            return host.peer.Read(a,dst,n);
        }
        bool Current(const P::Borrow& b)const override
        {
            return b.client==module&&b.list==list&&b.frame==frame&&b.player==client(slotId+1);
        }
        bool Describe(W n,P::Links& l)const override{return host.peer.Describe(n,l);}
        static L::Image Data(W tick,int from)
        {
            auto x=Observed();x.tick=tick;x.from=from;if(from>0)x.updated=0;
            return x;
        }
        bool Send(W tick=301,int from=-1)
        {
            host.Put(sv+12,tick);host.Put(sendFrame+8,tick);host.Put(snap+4,tick);
            return link->Commit(*this,host.input,L::Outcome::Committed,Data(tick,from),scope);
        }
        R::Packet Start()
        {
            packet=link->PacketStart();
            return packet;
        }
        bool Begin(W tick=301,int from=-1,bool another=false)
        {
            host.Put(primaryState+0xc4,tick);host.peer.Put(frame+8,tick);
            if(!another)Start();
            key=link->Begin(packet,*this,delivery,Data(tick,from),scope);
            return key.update!=0;
        }
        bool Stages(bool full=true,bool erase=false)
        {
            auto& s=host.peer;
            if(erase)for(W i:s.live)
            {
                if(!link->BeforeRelease(s,{key,P::Boundary::Removing,module,list,entity(i),client(i)},s)
                    ||!s.Remove(*link,key,i))return false;
            }
            if(!link->Returned(key,D::Stage::NetworkStart))return false;
            if(full)for(W i:s.live)if(!s.Add(*link,key,i))return false;
            return link->Returned(key,D::Stage::PostStart)&&link->Returned(key,D::Stage::PostEnd)
                &&link->Returned(key,D::Stage::NetworkEnd);
        }
        P::Borrow Borrow()const{return {key,client(slotId+1),module,list,frame};}
        bool Processed(){return link->Processed(packet,*this,delivery,key,scope);}
        I::Frame Complete(){return link->PacketEnd(packet,*this,delivery,Borrow(),*this,scope);}
        I::Frame Publish()
        {
            return Processed()?Complete():I::Frame{};
        }
        void Accept()
        {
            host.Put(primaryState+0x68,6);host.Put(primaryState+0xcc,key.tick);
        }
        I::Frame End()
        {
            Accept();return Publish();
        }
        I::Frame Initial()
        {
            return Bind()&&Send()&&Begin()&&Stages()?End():I::Frame{};
        }
        I::Frame Delta(W tick,int from)
        {
            return Send(tick,from)&&Begin(tick,from)&&Stages(false)?End():I::Frame{};
        }
    };
}
