#include "fixtures/PortalLocalSubmissionFixture.h"
#include "fixtures/PortalLocalRouteFixture.h"
#include <cstdio>
#include <thread>
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %u: %s\n",unsigned(__LINE__),#x);return 1;}}while(false)
namespace
{
    constexpr W meta=list+0x8044,records=list+0x8400;
    void Queue(Scene& s,W address,W depth)
    {
        s.Put(meta,records);s.Put(meta+4,2);s.Put(meta+12,1);
        s.Put(meta+16,records);s.Put(meta+20,depth);s.Put(records,address);
    }
    bool ObserveDelta(Trial& t)
    {
        t.host.Put(primaryState+0xc4,302);
        t.host.peer.Put(frame+8,302);
        t.key=PortalLocalSubmission::Observer::Receive(t.link,t.Start(),t,t.delivery,t.scope,
            [](PortalLocalSubmission::Receipt& out,const R::Current&){
                // Trial sends 00101 at bit offset 2. The independent reader
                // sees the same five body bits starting at offset 3.
                out=TestSubmission::Read(true);
                out.entity.bytes={5u<<3};
                return true;
            });
        return t.key.update!=0;
    }
}
int main()
{
    unsigned groups=0;
    for(unsigned k=0;k<24;++k)
    {
        Scene s;CHECK(s.Prepare());
        const W outside=0x77770000;
        Queue(s,outside,1);
        switch(k)
        {
        case 0:s.Put(meta+20,0);break;
        case 1:s.Put(records,entity(31));break;
        case 2:s.Put(records,entity(0));break;
        case 3:s.Put(records,entity(1));break;
        case 4:s.Put(records,entity(2047));break;
        case 5:s.Put(meta+20,3);break;
        case 6:s.Put(meta+12,0);break;
        case 7:s.Put(meta+12,0);s.Put(meta+20,0);break;
        case 8:s.Put(meta+12,2);s.Put(records+4,outside+4);break;
        case 9:s.Put(meta+20,UINT32_MAX);break;
        case 10:s.Put(meta+12,3);break;
        case 11:s.Put(meta+12,4097);s.Put(meta+4,4097);break;
        case 12:s.Put(meta,UINT32_MAX-3);break;
        case 13:s.unreadable=records;break;
        case 14:s.Put(records,0);break;
        case 15:s.Put(meta+12,2);s.Put(records+4,outside);break;
        case 16:s.unreadable=meta+20;break;
        case 17:s.Put(storage,0);break;
        case 18:s.Put(listMethods+4,0);break;
        case 19:s.onDescribe=[&](W,P::Links&){s.Put(meta+20,2);};break;
        case 20:s.onDescribe=[&](W,P::Links&){s.Put(records,outside+8);};break;
        case 21:s.onDescribe=[&](W,P::Links&){s.Put(entity(0)+0xd8,1);};break;
        case 22:s.onRead=[&](W a){if(a==records)s.receiver.Invalidate();};break;
        case 23:s.onRead=[&](W a){if(a==meta)throw 42;};break;
        }
        const bool expected=k>=5&&k<=8;
        auto f=s.Capture();
        if(bool(f)!=expected)std::printf("queue case=%u\n",k);
        CHECK(bool(f)==expected);
        if(!expected)CHECK(!s.Prepare(2,false));
        if(k<=4||k==22||k==23)CHECK(!s.calls);
        if(k==19)CHECK(s.calls==1);
        ++groups;
    }
    {
        // A dormant network object still owns a creation id.
        Trial t;CHECK(t.Initial());auto& s=t.host.peer;
        s.Activate(31,false);t.host.Put(sendFrame+12,3u);
        CHECK(t.Send(302,301)&&t.Begin(302,301)&&t.Stages(false));
        Queue(s,entity(31),1);
        CHECK(!t.End()&&!s.Get(entity(31)+0xd8));
        ++groups;
    }
    {
        // OnRemoveEntity itself runs with a nonempty draining queue.
        // The old handle must remain usable for witnessing this event.
        Trial t;auto f=t.Initial();CHECK(f);
        auto& s=t.host.peer;
        CHECK(t.Send(302)&&t.Begin(302)&&!f);
        Queue(s,entity(31),0);
        auto release=[&](W i){
            return t.link->BeforeRelease(s,{t.key,P::Boundary::Removing,module,list,entity(i),client(i)},s)
                &&s.Remove(*t.link,t.key,i);
        };
        CHECK(release(31));
        s.Put(meta+12,0);
        for(W i:s.live)if(i!=31)CHECK(release(i));
        CHECK(t.Stages()&&t.End());
        ++groups;
    }
    {
        Scene s;CHECK(s.Prepare());Queue(s,entity(1),0);
        bool bad=false;
        s.onRead=[&](W a){if(a==records||a==entity(1))bad=true;};
        CHECK(!s.Capture()&&!bad);++groups;
    }
    {
        // An unrelated client-only object is an equality value only.
        Scene s;CHECK(s.Prepare());Queue(s,0x7abc1234,2);
        bool touched=false;
        s.onRead=[&](W a){if(a==0x7abc1234)touched=true;};
        CHECK(s.Capture()&&!touched);++groups;
    }
    for(W slotId:{0u,30u})
    {
        Trial t(slotId);auto f=t.Initial();
        CHECK(f&&t.Send(302,301)&&ObserveDelta(t)&&!f&&!f.Revoke());
        CHECK(t.Stages(false)&&t.End());++groups;
    }
    for(bool worker:{false,true})for(bool useRoute:{false,true})
    {
        Trial t;auto f=t.Initial();auto old=f;
        CHECK(f&&t.Send(302,301));
        bool revoked=false;
        if(worker)std::thread([&]{revoked=old.Revoke();}).join();
        else revoked=f.Revoke();
        CHECK(revoked&&!f&&!old&&!old.Revoke());
        W h=99;CHECK(!f.ServerFor(client(31),h)&&h==99);
        if(useRoute)CHECK(!t.Begin(302,301));
        else
        {
            // RetirePublished can run before the independent message read.
            // Even then the old history is unusable for a delta.
            CHECK(!ObserveDelta(t));
        }
        CHECK(t.Send(303)&&t.Begin(303)&&t.Stages(true,true));
        auto fresh=t.End();CHECK(fresh&&!old.Revoke()&&fresh);
        CHECK(t.Delta(304,303)&&!fresh);++groups;
    }
    {
        Trial t;auto f=t.Initial();CHECK(f&&f.Revoke());
        CHECK(t.Send(302)&&t.Begin(302)&&t.Stages(true,true));
        auto g=t.End();CHECK(g&&!f.Revoke()&&g);
        ++groups;
    }
    for(bool worker:{false,true})
    {
        Trial t;auto f=t.Initial();CHECK(f&&t.Send(302,301)&&t.Begin(302,301));
        bool removed=false;
        if(worker)std::thread([&]{removed=f.Revoke();}).join();
        else removed=f.Revoke();
        CHECK(!removed&&t.Stages(false)&&t.End());++groups;
    }
    {
        I::Stream stream;
        const std::vector<I::Sent> sent{{server(0),serial(0),0},{server(1),serial(1),1}};
        std::vector<I::Received> received{{client(0),0,I::State::Active,1},{client(1),1,I::State::Active,1}};
        CHECK(stream.Start(5,1,server(1),sent));
        auto f=stream.Finish(5,1,client(1),received);
        CHECK(f&&f.Revoke()&&!f);
        CHECK(!stream.Finish(5,1,client(1),received));
        CHECK(stream.Start(5,2,server(1),sent)&&!stream.Finish(5,2,client(1),received));
        for(auto& r:received)r.created=3;
        CHECK(stream.Start(5,3,server(1),sent)&&stream.Finish(5,3,client(1),received));
        ++groups;
    }
    std::printf("Client removal: %u groups passed.\n",groups);
    return 0;
}
