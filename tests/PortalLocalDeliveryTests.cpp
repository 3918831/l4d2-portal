#include "fixtures/PortalClientPopulationFixture.h"
#include "../src/Portal/PortalLocalDelivery.h"
#include <algorithm>
#include <cstdio>

namespace L=PortalLocalDelivery;
#define CHECK(x) do { if(!(x)){std::printf("FAIL line %u: %s\n",unsigned(__LINE__),#x);return 1;} } while(false)

namespace
{
    constexpr L::Endpoint route{5,91,0,L::Path::LocalPrimary};
    // Bits outside the observed entity body deliberately differ at each end.
    L::Image Body(W tick,int base,unsigned offset,unsigned payload=0x1953)
    {
        L::Image img;
        img.tick=tick;img.from=base;
        img.maximum=0;img.updated=base<0?5:3;img.baseline=1;img.updateBaseline=base<0;
        img.first=offset;img.bits=13;
        img.bytes.resize((offset+13+7)/8,offset%2?0xff:0);
        for(unsigned bit=0;bit<13;++bit)
        {
            auto& dst=img.bytes[(offset+bit)/8];
            const unsigned mask=1u<<((offset+bit)%8);
            dst=static_cast<unsigned char>((dst&~mask)|((payload>>bit&1)?mask:0));
        }
        return img;
    }

    struct Host
    {
        Scene clientSide;
        L::Ledger book{route};
        D::Key key{};
        L::Emission Send(W tick,int from=-1)
        {
            L::Emission value;
            value.endpoint=route;
            value.outcome=L::Outcome::Committed;
            value.image=Body(tick,from,2);
            value.pack=clientSide.sent;value.pack.key={5,0,tick,0};
            return value;
        }
        bool Start(W tick,int base=-1)
        {
            key=book.Begin(route,Body(tick,base,7));return key.update!=0;
        }
        bool Stages(bool initial)
        {
            if(!book.Returned(key,D::Stage::NetworkStart))return false;
            if(initial)for(W i:clientSide.live)if(!clientSide.Add(book,key,i))return false;
            return book.Returned(key,D::Stage::PostStart)&&book.Returned(key,D::Stage::PostEnd)
                &&book.Returned(key,D::Stage::NetworkEnd);
        }
        I::Frame Publish()
        {
            clientSide.borrow.key=key;clientSide.Put(frame+8,key.tick);
            return book.Finish(clientSide,clientSide.borrow,clientSide);
        }
        I::Frame First()
        {
            if(!book.Record(Send(301))||!Start(301)||!Stages(true))return {};
            return Publish();
        }
        I::Frame Next(W tick,int from)
        {
            if(!book.Record(Send(tick,from))||!Start(tick,from)||!Stages(false))return {};
            return Publish();
        }
    };
}

int main()
{
    unsigned groups=0;
    for(unsigned a=0;a<8;++a)for(unsigned b=0;b<8;++b)
    {
        Host t;auto msg=t.Send(301);msg.image=Body(301,-1,a);
        CHECK(t.book.Record(msg));
        msg.pack.snapshot.clear();msg.image.bytes.clear(); // no borrowed inputs
        t.key=t.book.Begin(route,Body(301,-1,b));
        CHECK(t.key.map==5&&t.key.tick==301&&t.key.slot==0&&t.key.update==1);
        CHECK(t.Stages(true)&&t.Publish().Current(5,client(1),client(0)));
        ++groups;
    }
    {
        Host t;auto original=t.First();CHECK(original);
        CHECK(t.book.Record(t.Send(302,301))&&t.book.Record(t.Send(303,301))&&original);
        // Lost 302. The server chose an older base that still exists locally.
        CHECK(t.Start(303,301)&&!original&&t.key.update==3);
        CHECK(t.Stages(false));auto third=t.Publish();CHECK(third.Update()==3);
        CHECK(t.Next(304,301)&&!third&&t.Next(305,303));
        CHECK(!t.Next(306,301)); // purged because 301 < 303
    }++groups;
    {
        Host t;CHECK(t.First());
        CHECK(t.book.Record(t.Send(302,301)));
        CHECK(!t.Next(303,302)); // sent but never accepted as a baseline
        CHECK(!t.Next(304,301)); // require a real full recovery
        CHECK(t.book.Record(t.Send(305))&&t.Start(305)&&t.Stages(true)&&t.Publish());
    }++groups;
    {
        Host t;auto f=t.First();CHECK(f);
        CHECK(!t.Start(301)&&!f); // delivery consumed exactly once
        CHECK(!t.book.Record(t.Send(301)));
    }++groups;
    {
        Host t;auto f=t.First();CHECK(f);
        CHECK(t.book.Record(t.Send(302,301)));
        auto duplicate=t.Send(302,301);
        duplicate.pack.snapshot.back().handle^=1u<<22; // indistinguishable low serial and body
        CHECK(!t.book.Record(duplicate)&&!f&&!t.Start(302,301));
    }++groups;
    {
        Host t;CHECK(t.First());auto alias=t.Send(302,301);
        alias.pack.snapshot.back().handle^=1u<<22;
        CHECK(t.book.Record(alias)&&t.Start(302,301)&&t.Stages(false)&&!t.Publish());
    }++groups;
    {
        Host t;CHECK(t.First());
        CHECK(t.book.Record(t.Send(302))&&t.Start(302));
        for(W i:t.clientSide.live)CHECK(t.clientSide.Remove(t.book,t.key,i));
        CHECK(t.Stages(true)&&t.Publish());
        CHECK(!t.Next(303,301)); // full replaced the base set
    }++groups;
    {
        Host t;CHECK(t.First());
        CHECK(t.book.Record(t.Send(303))&&t.book.Record(t.Send(304,301)));
        CHECK(!t.Start(304,301)); // cannot silently skip a reliable full frame
    }++groups;
    {
        Host t;CHECK(t.First());auto prior=t.key;
        CHECK(t.book.Record(t.Send(302,301))&&t.Start(302,301));
        CHECK(!t.book.Returned(prior,D::Stage::NetworkStart)&&!t.Stages(false));
    }++groups;
    for(unsigned bit=0;bit<13;++bit)
    {
        Host t;CHECK(t.book.Record(t.Send(301)));
        CHECK(!t.book.Begin(route,Body(301,-1,7,0x1953^(1u<<bit))).update);
        CHECK(!t.Start(301));
        ++groups;
    }
    for(unsigned mode=0;mode<14;++mode)
    {
        Host t;CHECK(t.book.Record(t.Send(301)));
        auto clientView=Body(301,-1,7);auto local=route;
        switch(mode)
        {
        case 0:++clientView.tick;break;
        case 1:clientView.from=300;break;
        case 2:clientView.maximum=1;break;
        case 3:clientView.updated=4;break;
        case 4:clientView.baseline=0;break;
        case 5:clientView.updateBaseline=false;break;
        case 6:--clientView.bits;break;
        case 7:clientView.bytes.pop_back();break;
        case 8:++local.generation;break;
        case 9:++local.map;break;
        case 10:++local.slot;break;
        case 11:local.path=L::Path::Unknown;break;
        case 12:clientView.first=8;break;
        case 13:clientView.bytes.push_back(1);break;
        }
        CHECK(!t.book.Begin(local,clientView).update&&!t.Start(301));++groups;
    }
    for(unsigned mode=0;mode<24;++mode)
    {
        Host t;auto x=t.Send(301);
        switch(mode)
        {
        case 0:++x.endpoint.map;break;
        case 1:++x.endpoint.generation;break;
        case 2:++x.endpoint.slot;break;
        case 3:x.endpoint.path=L::Path::Unknown;break;
        case 4:x.outcome=L::Outcome::Unknown;break;
        case 5:++x.pack.key.update;break;
        case 6:x.pack.source=D::Source::PreviousPack;break;
        case 7:x.pack.source=D::Source::AcknowledgedDelta;break;
        case 8:x.pack.recipient=client(0);break;
        case 9:x.pack.snapshot.back().classId=UINT32_MAX;break;
        case 10:++x.pack.snapshot.back().wireSerial;break;
        case 11:x.pack.snapshot.push_back(x.pack.snapshot.back());break;
        case 12:x.pack.transmit.set(33);break;
        case 13:x.pack.transmit.reset(0);break;
        case 14:x.pack.transmit.reset(1);break;
        case 15:x.image.tick=0;x.pack.key.tick=0;break;
        case 16:++x.image.tick;break;
        case 17:x.image.from=301;break;
        case 18:x.image.bits=1u<<20;x.image.bytes.resize((x.image.bits+9)/8);break;
        case 19:x.image.first=8;break;
        case 20:x.image.baseline=2;break;
        case 21:x.image.updated=2048;break;
        case 22:x.image.maximum=2048;break;
        case 23:x.pack.recipient^=1u<<22;break;
        }
        CHECK(!t.book.Record(x)&&!t.Start(301));++groups;
    }
    {
        Host t;auto value=t.Send(301);value.image.first=7;
        value.image.bits=(1u<<20)-1;value.image.bytes.assign((value.image.bits+14)/8,0x5a);
        CHECK(t.book.Record(value));t.key=t.book.Begin(route,value.image);
        CHECK(t.key.update&&t.Stages(true)&&t.Publish());
    }++groups;
    {
        Host t;bool stored=false;auto send=t.Send(301);
        std::thread worker([&]{stored=t.book.Record(send);});worker.join();
        CHECK(stored&&t.Start(301)&&t.Stages(true));auto f=t.Publish();CHECK(f);
        std::thread stop([&]{t.book.Invalidate();});stop.join();
        CHECK(!f&&!t.Next(302,301));
    }++groups;
    {
        Host t;auto f=t.First();CHECK(f);CHECK(t.book.Record(t.Send(302,301)));
        bool accepted=false;
        std::thread worker([&]{accepted=t.Start(302,301);});worker.join();
        CHECK(!accepted&&!f&&!t.Start(302,301));
    }++groups;
    {
        Host t;CHECK(t.book.Record(t.Send(301))&&t.Start(301)&&t.Stages(true));
        const unsigned firstScan=t.clientSide.calls+1;
        t.clientSide.onDescribe=[&](W,P::Links&){
            if(t.clientSide.calls==firstScan){std::thread cancel([&]{t.book.Invalidate();});cancel.join();}
        };
        CHECK(!t.Publish()&&t.clientSide.calls==firstScan&&!t.Next(302,301));
    }++groups;
    {
        Host t;CHECK(t.book.Record(t.Send(301))&&t.Start(301)&&t.Stages(true));
        bool nested=false;
        const unsigned firstScan=t.clientSide.calls+1;
        t.clientSide.onDescribe=[&](W,P::Links&){
            if(t.clientSide.calls==firstScan)
            {
                t.book.Invalidate();t.book.Record(t.Send(302));
                nested=t.Start(302);
            }
        };
        CHECK(!t.Publish()&&!nested&&t.clientSide.calls==firstScan);
        CHECK(t.book.Record(t.Send(303))&&t.Start(303)&&t.Stages(true)&&t.Publish());
    }++groups;
    {
        Host t;CHECK(t.book.Record(t.Send(301))&&t.Start(301)&&t.Stages(true));
        bool sent=false;
        const unsigned firstScan=t.clientSide.calls+1;
        t.clientSide.onDescribe=[&](W,P::Links&){
            if(t.clientSide.calls==firstScan)
            {
                auto delta=t.Send(302,301);
                std::thread send([&]{sent=t.book.Record(delta);});send.join();
            }
        };
        auto f=t.Publish();CHECK(f&&sent&&t.Start(302,301)&&!f&&t.Stages(false)&&t.Publish());
    }++groups;
    {
        Host t;CHECK(t.First());auto delta=t.Send(302,301);
        CHECK(t.book.Record(delta)&&t.Start(302,301)&&t.Stages(false));
        t.clientSide.Put(cache(31),0);CHECK(!t.Publish());
        CHECK(!t.Next(303,301));
    }++groups;
    {
        Host t;auto f=t.First();CHECK(f);
        for(unsigned i=0;i<L::limit;++i)CHECK(t.book.Record(t.Send(302+i,301)));
        CHECK(!t.book.Record(t.Send(302+L::limit,301))&&!f&&!t.Start(302,301));
    }++groups;
    {
        Host t;CHECK(t.First());
        for(unsigned i=1;i<L::limit;++i)CHECK(t.Next(301+i,301));
        CHECK(!t.Next(301+L::limit,301)); // no unbounded base history
    }++groups;
    {
        Host t;CHECK(t.First());
        for(unsigned i=1;i<=2*L::limit;++i)CHECK(t.Next(301+i,300+i));
    }++groups;
    {
        Host t;CHECK(!t.Start(307));
        CHECK(!t.book.Record(t.Send(307))); // a late observation cannot resurrect the same receive
    }++groups;
    {
        Host t;auto bad=t.Send(301);bad.image.bytes.clear();
        CHECK(!t.book.Record(bad)&&!t.book.Record(t.Send(301)));
    }++groups;
    for(unsigned fault=0;fault<6;++fault)
    {
        Host t;auto f=t.First();CHECK(f);auto next=t.Send(302,301);
        bool nested=false,liveAfter=false;
        CHECK(!t.book.Observe(route,next.outcome,next.image,[&](D::Pack& pack,const D::Receiver::Current& current){
            if(!current())return false;
            pack=next.pack;
            if(fault==0)t.book.Invalidate();
            if(fault==1){std::thread cancel([&]{t.book.Invalidate();});cancel.join();}
            if(fault==2)nested=t.book.Record(t.Send(303,301));
            if(fault==3)throw 1;
            if(fault==4)return false;
            if(fault==5)nested=t.Start(302,301);
            liveAfter=current();
            return true;
        }));
        CHECK(!f&&!nested&&!liveAfter&&!t.Start(302,301));
        CHECK(t.book.Record(t.Send(305))&&t.Start(305)&&t.Stages(true)&&t.Publish());
        ++groups;
    }
    {
        Host t;auto sent=t.Send(301);
        CHECK(t.book.Observe(route,sent.outcome,sent.image,[&](D::Pack& pack,const D::Receiver::Current& current){
            sent.image=Body(301,-1,4,1);
            pack=sent.pack;return current();
        }));
        CHECK(t.Start(301)&&t.Stages(true)&&t.Publish());
    }++groups;
    {
        // Disconnect/reconnect on the same map. The slot, tick and both
        // per-stream counters can be identical. Delayed callbacks cannot cross.
        Host previous;CHECK(previous.First());
        const auto stale=previous.key;previous.book.Invalidate();
        auto next=route;++next.generation;
        L::Ledger replacement(next);
        auto restarted=previous.Send(301);restarted.endpoint=next;
        CHECK(replacement.Record(restarted));
        const auto fresh=replacement.Begin(next,Body(301,-1,3));
        CHECK(fresh.update==stale.update&&fresh.tick==stale.tick);
        CHECK(!replacement.Returned(stale,D::Stage::NetworkStart));
    }++groups;
    {
        Host t;auto empty=t.Send(301);
        empty.image.first=0;empty.image.bits=0;empty.image.bytes.clear();
        CHECK(!t.book.Record(empty));
    }++groups;
    {
        Host t;CHECK(t.book.Record(t.Send(301))&&t.Start(301)&&t.Stages(true));
        auto b=t.clientSide.borrow;b.key=t.key;--b.key.generation;
        const unsigned before=t.clientSide.reads;
        CHECK(!t.book.Finish(t.clientSide,b,t.clientSide)&&t.clientSide.reads==before);
    }++groups;
    {
        Host t;auto x=t.Send(301);x.pack.key.generation=route.generation;
        CHECK(!t.book.Record(x)); // only the accepting ledger may stamp a pack
    }++groups;
    {
        Host t;CHECK(t.First());auto delta=t.Send(302,301);delta.image.updated=0;
        CHECK(t.book.Record(delta));auto clientImage=Body(302,301,5);clientImage.updated=0;
        t.key=t.book.Begin(route,clientImage);
        CHECK(t.key.update&&t.Stages(false)&&t.Publish()); // every member preserved
    }++groups;
    std::printf("PortalLocalDelivery: %u groups passed.\n",groups);
}
