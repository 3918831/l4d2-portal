#include "fixtures/PortalClientPopulationFixture.h"
#include "../src/Portal/PortalLocalDelivery.h"
#include <cstdio>

namespace L=PortalLocalDelivery;
#define CHECK(x) do { if(!(x)){std::printf("FAIL line %u: %s\n",unsigned(__LINE__),#x);return 1;} } while(false)
namespace
{
    constexpr L::Endpoint route{5,91,0,L::Path::LocalPrimary};
    struct Trial
    {
        Scene s;
        L::Ledger ledger{route};
        D::Key key{};
        L::Emission Send(W tick,int from=-1)
        {
            L::Emission e;
            e.endpoint=route;e.outcome=L::Outcome::Committed;
            e.image.tick=tick;e.image.from=from;e.image.updated=W(s.sent.transmit.count()&2047);
            e.image.bits=5;e.image.bytes={19};
            e.pack=s.sent;e.pack.key={5,0,tick,0};
            return e;
        }
        bool Begin(W tick=301,int from=-1)
        {
            auto e=Send(tick,from);
            if(!ledger.Record(e))return false;
            key=ledger.Begin(route,e.image);
            return key.update!=0;
        }
        bool Start(){return ledger.Returned(key,D::Stage::NetworkStart);}
        bool Populate()
        {
            for(W i:s.live)if(!s.Add(ledger,key,i))return false;
            return true;
        }
        I::Frame End()
        {
            if(!ledger.Returned(key,D::Stage::PostStart)||!ledger.Returned(key,D::Stage::PostEnd)
                ||!ledger.Returned(key,D::Stage::NetworkEnd))return {};
            s.borrow.key=key;s.Put(frame+8,key.tick);
            return ledger.Finish(s,s.borrow,s);
        }
        I::Frame First(){return Begin()&&Start()&&Populate()?End():I::Frame{};}
        P::Event Birth(W i)
        {
            s.Put(cache(i)+4,0x11234);
            return {key,P::Boundary::Added,module,list,entity(i),client(i)};
        }
        P::Event Death(W i)
        {
            s.Put(entity(i)+0x178,UINT32_MAX);
            return {key,P::Boundary::Removing,module,list,entity(i),client(i)};
        }
        bool Read(P::Event ev){return ledger.Registration(s,ev,s);}
        void Move(W i,W to)
        {
            s.Put(info(i),entity(to));s.Put(cache(i),network(to));
            s.Put(entity(to),primary);s.Put(entity(to)+0x178,client(i));s.Put(type(to)+20,id(i));
        }
    };
}

int main()
{
    unsigned groups=0;
    {
        Trial t;auto f=t.First();CHECK(f);
        t.s.Activate(31,false);
        CHECK(t.Begin(302,301)&&!f&&t.Start());
        auto asleep=t.End();W h=17;CHECK(asleep&&!asleep.ClientFor(server(31),h)&&h==17);
        t.s.Activate(31,true);
        CHECK(t.Begin(303,302)&&t.Start());
        auto wake=t.End();CHECK(wake&&wake.ClientFor(server(31),h)&&h==client(31));
        ++groups;
    }
    for(bool replace:{false,true})
    {
        Trial t;CHECK(t.First());
        t.s.sent.snapshot[2].handle^=1u<<22; // server serial alias on the wire
        CHECK(t.Begin(302,301)&&t.Start());
        if(replace)
        {
            const unsigned calls=t.s.calls;
            CHECK(t.Read(t.Death(31))&&t.s.calls==calls);
            t.s.Put(entity(31)+0x178,client(31)); // same address, new object
            CHECK(t.s.Add(t.ledger,t.key,31));
        }
        auto f=t.End();CHECK(bool(f)==replace);
        if(replace){W h=7;CHECK(f.ClientFor(server(31)^(1u<<22),h)&&h==client(31));}
        ++groups;
    }
    for(bool initial:{false,true})
    {
        Trial t;if(!initial)CHECK(t.First());
        CHECK(t.Begin(302));
        for(W i:t.s.live)CHECK(t.s.Remove(t.ledger,t.key,i));
        CHECK(!initial||!t.s.calls);
        CHECK(t.Start()&&t.Populate()&&t.End());
        ++groups;
    }
    for(bool dormant:{false,true})
    {
        Trial t;CHECK(t.First());
        if(dormant)
        {
            t.s.Activate(31,false);
            CHECK(t.Begin(302,301)&&t.Start()&&t.End());
        }
        t.s.sent.transmit.reset(31);
        CHECK(t.Begin(303,dormant?302:301)&&t.Start());
        const unsigned calls=t.s.calls;
        CHECK(t.Read(t.Death(31))&&t.s.calls==calls);
        t.s.Activate(31,false);t.s.Put(info(31),0);t.s.Put(cache(31),0);
        CHECK(t.End());
        ++groups;
    }
    {
        Trial t;CHECK(t.First()&&t.Begin(302,301)&&t.Start());
        auto e=t.Death(31);
        t.s.Put(entity(31)+0x178,client(31)); // only queued
        CHECK(!t.Read(e)&&!t.End());
        ++groups;
    }
    {
        Trial t;CHECK(t.First()&&t.Begin(302,301)&&t.Start());
        auto e=t.Death(31);
        t.s.Put(cache(31),0); // late listener
        CHECK(!t.Read(e)&&!t.End());
        ++groups;
    }
    for(int phase=0;phase<4;++phase)
    {
        Trial t;
        if(phase==0)CHECK(t.Begin()&&t.Start()&&t.Populate());
        else
        {
            CHECK(t.First());
            if(phase==2)t.s.Activate(31,false);
            CHECK(t.Begin(302,301)&&t.Start());
        }
        t.Move(31,33); // perfectly consistent serial/class, wrong object
        if(phase==3)
        {
            P::Event e=t.Death(31);e.entity=entity(33);
            t.s.Put(e.entity+0x178,UINT32_MAX);CHECK(!t.Read(e));
        }
        CHECK(!t.End());
        ++groups;
    }
    {
        Trial t;CHECK(t.Begin()&&t.Start());
        auto e=t.Birth(31);CHECK(t.Read(e));
        const auto reads=t.s.reads;
        CHECK(!t.Read(e)&&t.s.reads==reads&&!t.End());
        ++groups;
    }
    {
        Trial t;auto f=t.First();CHECK(f);
        const auto reads=t.s.reads;
        CHECK(!t.Read(t.Death(31))&&!f&&t.s.reads==reads);
        ++groups;
    }
    {
        Trial t;CHECK(t.Begin());
        CHECK(!t.Read(t.Birth(31))&&!t.s.reads);
        ++groups;
    }
    {
        Trial t;CHECK(t.First()&&t.Begin(302,301));
        const auto reads=t.s.reads;
        CHECK(!t.Read(t.Death(31))&&t.s.reads==reads);
        ++groups;
    }
    for(unsigned i=0;i<16;++i)
    {
        Trial t;CHECK(t.Begin()&&t.Start());auto e=t.Birth(31);
        switch(i)
        {
        case 0:e.boundary=P::Boundary::Unknown;break;
        case 1:++e.key.generation;break;
        case 2:++e.client;break;
        case 3:++e.list;break;
        case 4:e.entity=0;break;
        case 5:e.entity=UINT32_MAX-16;break;
        case 6:e.entity=entity(32);break;
        case 7:e.handle^=4096;break;
        case 8:e.handle|=1u<<22;break;
        case 9:e.handle=UINT32_MAX;break;
        case 10:e.handle=2047;break;
        case 11:e.handle=2048;break; // client-only, exclude before invoking Ledger
        case 12:e.handle=4095;break;
        case 13:++e.key.map;break;
        case 14:++e.key.tick;break;
        case 15:e.handle=client(33);break; // unsent
        }
        CHECK(!t.Read(e)&&!t.End());++groups;
    }
    for(bool removing:{false,true})for(W address:{first-4,list,listMethods,listMethods+4,table,
        table+8,table+24,table+36,info(31),info(31)+4,cache(31),cache(31)+4,entity(31),
        primary+4,primary+8,primary+16,entity(31)+0x178})
    {
        Trial t;CHECK(t.Begin());
        if(!removing)CHECK(t.Start());
        auto e=removing?t.Death(31):t.Birth(31);
        t.s.unreadable=address;
        CHECK(!t.Read(e));++groups;
    }
    for(bool removing:{false,true})for(W address:{first-4,list,listMethods,listMethods+4,table,
        table+8,table+24,table+36,info(31),info(31)+4,cache(31),entity(31),
        primary+4,primary+8,primary+16,entity(31)+0x178})
    {
        Trial t;CHECK(t.Begin());
        if(!removing)CHECK(t.Start());
        auto e=removing?t.Death(31):t.Birth(31);
        t.s.Put(address,t.s.Get(address)^4);
        CHECK(!t.Read(e));++groups;
    }
    for(W address:{first-4,list,listMethods,listMethods+4,table,table+8,table+24,table+36,
        info(31),info(31)+4,cache(31),cache(31)+4,entity(31),primary+4,primary+8,primary+16,
        entity(31)+0x178,type(31)+20})
    {
        Trial t;CHECK(t.Begin()&&t.Start());auto e=t.Birth(31);
        t.s.onDescribe=[&](W,P::Links&){
            if(t.s.calls==2)t.s.Put(address,t.s.Get(address)^4);
        };
        CHECK(!t.Read(e)&&t.s.calls==2);++groups;
    }
    for(unsigned i=0;i<13;++i)
    {
        Trial t;CHECK(t.Begin()&&t.Start());auto e=t.Birth(31);
        switch(i)
        {
        case 0:t.s.valid=false;break;
        case 1:t.s.Put(cache(31)+4,0x1234);break; // awake, no registration
        case 2:t.s.Put(cache(31)+4,0x21234);break;
        case 3:t.s.Put(type(31)+20,UINT32_MAX);break;
        case 4:t.s.unreadable=type(31)+20;break;
        case 5:t.s.onDescribe=[](W,P::Links& x){++x.unknown;};break;
        case 6:t.s.onDescribe=[](W,P::Links& x){x.clientClass=0;};break;
        case 7:t.s.onDescribe=[](W,P::Links& x){x.clientClass=UINT32_MAX;};break;
        case 8:t.s.onDescribe=[](W,P::Links&){throw 42;};break;
        case 9:t.s.onRead=[](W){throw 43;};break;
        case 10:t.s.onCurrent=[](){throw 44;};break;
        case 11:t.s.onDescribe=[&](W,P::Links& x){
            if(t.s.calls==2){x.clientClass=type(33);t.s.Put(type(33)+20,id(31));}
        };break;
        case 12:t.s.onRead=[&](W){t.s.valid=false;};break;
        }
        CHECK(!t.Read(e)&&!t.End());++groups;
    }
    for(unsigned i=0;i<5;++i)
    {
        Trial t;CHECK(t.Begin()&&t.Start());auto e=t.Birth(31);
        unsigned stop=0;bool nested=true;
        t.s.onDescribe=[&](W,P::Links&){
            if(t.s.calls>1)return;
            stop=t.s.reads;
            switch(i)
            {
            case 0:{std::thread cancel([&]{t.ledger.Invalidate();});cancel.join();nested=false;break;}
            case 1:nested=t.Read(e);break;
            case 2:nested=t.ledger.Returned(t.key,D::Stage::PostStart);break;
            case 3:t.ledger.Invalidate();nested=t.Begin(302);break;
            case 4:nested=bool(t.ledger.Finish(t.s,{t.key,client(1),module,list,frame},t.s));break;
            }
        };
        CHECK(!t.Read(e)&&!nested&&stop&&t.s.reads==stop&&t.s.calls==1);
        t.s.onDescribe={};
        t.s.Activate(31,true); // next full delivery restores the active cache
        CHECK(t.Begin(303)&&t.Start()&&t.Populate()&&t.End());++groups;
    }
    {
        Trial t;CHECK(t.Begin()&&t.Start());bool ok=true;
        auto e=t.Birth(31);std::thread other([&]{ok=t.Read(e);});other.join();
        CHECK(!ok&&!t.s.reads&&!t.End());++groups;
    }
    {
        Trial t;CHECK(t.Begin()&&t.Start());bool sent=false;
        t.s.onDescribe=[&](W,P::Links&){
            if(t.s.calls==1){auto e=t.Send(302,301);
                std::thread post([&]{sent=t.ledger.Record(e);});post.join();}
        };
        CHECK(t.Populate()&&sent&&t.End());
        t.key=t.ledger.Begin(route,t.Send(302,301).image);
        CHECK(t.key.update==2&&t.Start()&&t.End());++groups;
    }
    // The queue marker is independent of the list and the dormant bit.
    for(bool dormant:{false,true})
    {
        Trial t;CHECK(t.First());
        if(dormant)t.s.Activate(31,false);
        CHECK(t.Begin(302,301)&&t.Start());
        t.s.Put(entity(31)+0xd8,1);
        CHECK(!t.End());++groups;
    }
    for(bool removing:{false,true})for(unsigned mode=0;mode<4;++mode)
    {
        Trial t;CHECK(t.Begin());
        if(!removing)CHECK(t.Start());
        auto e=removing?t.Death(31):t.Birth(31);
        switch(mode)
        {
        case 0:t.s.Put(entity(31)+0xd8,1);break;
        case 1:t.s.unreadable=entity(31)+0xd8;break;
        case 2:t.s.Put(primary+28,module+0x19514);break;
        case 3:t.s.unreadable=primary+28;break;
        }
        CHECK(!t.Read(e));++groups;
    }
    {
        Trial t;t.s.Put(entity(31)+0xd8,0xfffffffe);
        CHECK(t.First());++groups; // every other flag is unrelated
    }
    {
        Trial t;CHECK(t.Begin()&&t.Start());
        t.s.onDescribe=[&](W,P::Links&){if(t.s.calls==2)t.s.Put(entity(31)+0xd8,1);};
        CHECK(!t.s.Add(t.ledger,t.key,31));++groups;
    }
    {
        Trial t;CHECK(t.Begin()&&t.Start()&&t.Populate());
        t.s.onDescribe=[&](W net,P::Links&){if(net==network(2047))t.s.Put(entity(31)+0xd8,1);};
        CHECK(!t.End());++groups;
    }
    std::printf("Client lifetime: %u groups passed.\n",groups);
    return 0;
}
