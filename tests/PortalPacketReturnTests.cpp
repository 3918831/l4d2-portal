#include "fixtures/PortalLocalSubmissionFixture.h"
#include "fixtures/PortalLocalRouteFixture.h"
#include <cassert>
#include <cstdio>
namespace
{
    namespace X=PortalLocalSubmission;
    P::Event Removal(const Trial& t,W slot)
    {return {t.key,P::Boundary::Removing,module,list,entity(slot),client(slot)};}
    bool Release(Trial& t,W slot)
    {
        auto& s=t.host.peer;
        return t.link->BeforeRelease(s,Removal(t,slot),s);
    }
    void Stop(Trial& t)
    {
        const auto packet=t.packet;
        std::thread([p=t.link,packet]{assert(p->Abort(packet));}).join();
        assert(!t.link->Abort(packet));
    }
    void Prepare(Trial& t)
    {
        assert(t.Bind()&&t.Send()&&t.Begin()&&t.Stages());t.Accept();
        assert(t.Processed());
    }
    bool Advance(Trial& t)
    {return t.link->Advance(t.packet,t,t.delivery,t.Borrow(),t,t.scope);}
    // Cover full and delta updates on the same primary, including a
    // tick change between a message return and the following descriptor.
    void Send(Trial& t,W tick)
    {
        t.host.Put(sv+12,tick);t.host.Put(sendFrame+8,tick);t.host.Put(snap+4,tick);
        const auto sent=X::Observer::Send(t.link,t,t.host.input,t.scope,
            [&](X::Observation& value,const R::Current& current){
                auto s=TestSubmission::Write(tick!=301,tick);
                if(tick!=301)s.written.from=s.placed.from=int(tick-1);
                value={true,s};return current();
            });
        assert(sent==X::Result::Pending);
    }
    void Take(Trial& t,W tick)
    {
        t.host.Put(primaryState+0xc4,tick);t.host.peer.Put(frame+8,tick);
        t.key=X::Observer::Receive(t.link,t.packet,t,t.delivery,t.scope,
            [&](X::Receipt& out,const R::Current& current){
                out=TestSubmission::Read(tick!=301);
                if(tick!=301)out.entity.from=int(tick-1);
                return current();
            });
        assert(t.key.update==tick-300&&t.Stages(tick==301));
        t.Accept();assert(t.Processed());
    }
    unsigned Batch()
    {
        unsigned groups=0;
        for(bool worker:{false,true})for(W count:{1u,2u,4u})for(bool later:{false,true})
        {
            Trial t;assert(t.Bind());
            auto send=[&]{for(W i=0;i<count;++i)Send(t,301+i);};
            if(worker)std::thread(send).join();else send();
            assert(t.Start());
            for(W i=0;i<count;++i)
            {
                const auto calls=t.host.peer.calls;
                Take(t,301+i);
                assert(t.host.peer.calls==calls+(i?0u:10u)); // births only
                if(i+1<count)
                {
                    if(later)t.host.Put(primaryState+0xc4,302+i);
                    assert(Advance(t));
                    assert(t.host.peer.calls==calls+(i?10u:20u)); // one scan
                }
            }
            auto f=t.Complete();
            assert(f&&f.Update()==count&&f.Current(5,client(1),client(0)));
            assert(t.host.peer.calls==10+10*count);
            const auto old=t.packet;
            assert(!t.Complete()&&f&&!t.link->Abort(old));
            assert(t.Start()&&t.link->EmptyEnd(t.packet)&&f);
            assert(!t.link->EmptyEnd(t.packet)&&!t.link->Abort(old)&&f);
            assert(t.Delta(301+count,int(300+count))&&!f);
            ++groups;
        }
        return groups;
    }
    unsigned Interrupted()
    {
        unsigned groups=0;
        for(unsigned i=0;i<22;++i)
        {
            Trial t;Prepare(t);auto& s=t.host.peer;
            switch(i)
            {
            case 0:Stop(t);break;
            case 1:t.host.Put(primaryState+0xc4,302);break;
            case 2:t.host.Put(primaryState+0xcc,300);break;
            case 3:s.Put(frame+8,302);break;
            case 4:s.Put(frame+12,3);break;
            case 5:s.Put(info(31)+4,serial(31)+1);break;
            case 6:s.Put(entity(31)+0xd8,1);break;
            case 7:s.Put(type(31)+20,7);break;
            case 8:s.Put(cache(1)+4,0x10000);break;
            case 9:assert(!Release(t,31));break;
            case 10:assert(!t.Processed());break;
            case 11:assert(!t.link->EmptyEnd(t.packet));break;
            case 12:assert(!t.link->PacketStart());break;
            case 13:assert(!t.Begin(302,301,true));break;
            case 14:++t.key.generation;break;
            case 15:++t.key.tick;break;
            case 16:++t.key.update;break;
            case 17:t.scope=[]()->bool{throw 10;};break;
            case 18:s.onDescribe=[&](W,P::Links&){Stop(t);};break;
            case 19:s.onDescribe=[&](W,P::Links&){assert(!t.Complete());};break;
            case 20:t.host.after=[&](W){if(s.calls>10)Stop(t);};break;
            case 21:t.host.after=[&](W){t.owner.Stop();};break;
            }
            assert(!t.Complete()&&!t.link->Abort(t.packet));
            if(i==18||i==19)assert(s.calls==11);
            if(i==20)assert(s.calls==20);
            ++groups;
        }
        for(unsigned i=0;i<7;++i)
        {
            Trial t;Prepare(t);
            if(i==0)t.host.Put(primaryState+0xcc,302);
            if(i==1)t.host.Put(primaryState+0xc4,300);
            if(i==2)t.host.Put(primaryState+0xc4,UINT32_MAX);
            if(i==3)t.host.peer.Put(entity(1)+0xd8,1);
            if(i==4)t.host.after=[&](W a){if(a==primaryState+0xcc&&t.host.peer.calls>10)t.host.Put(primaryState+0xc4,302);};
            assert(Advance(t)==(i>4));
            if(i==5)assert(!t.link->EmptyEnd(t.packet));
            if(i==6)Stop(t);
            assert(!t.Complete());++groups;
        }
        {
            Trial t;Prepare(t);auto aborted=t.packet;Stop(t);
            assert(!t.Send(301)&&t.Send(302,301)&&!t.Begin(302,301));
            assert(t.Send(303)&&t.Begin(303)&&t.Stages(true,true));
            std::thread([&]{assert(!t.link->Abort(aborted));}).join();
            auto f=t.End();assert(f&&!t.link->Abort(aborted)&&f);
            auto oldLink=t.link;auto oldPacket=t.packet;
            t.Spawn();assert(t.Bind()&&t.Send()&&t.Begin()&&!f);
            assert(!t.link->Abort(oldPacket)&&!oldLink->Abort(t.packet));
            assert(t.Stages()&&t.End());++groups;
        }
        {
            Trial t;auto f=t.Initial();assert(f&&t.Start());Stop(t);assert(!f);
            assert(!t.Delta(302,301)&&t.Send(303)&&t.Begin(303)&&t.Stages(true,true)&&t.End());++groups;
        }
        {
            Trial t;auto f=t.Initial();assert(f&&t.Send(302,301));auto reads=t.host.reads;
            assert(!t.link->Begin({},t,t.delivery,t.Data(302,301),t.scope).update);
            assert(!f&&t.host.reads==reads);++groups;
        }
        {
            Trial a,b;Prepare(a);Prepare(b); // identical counters in separate owners
            assert(!b.link->Abort(a.packet)&&!a.link->Abort(b.packet));
            assert(a.Complete()&&b.Complete());++groups;
        }
        {
            Trial t;assert(t.Bind()&&t.Send()&&t.Begin()&&t.Stages());t.Accept();
            // The primary fields alone do not witness the method return.
            assert(!t.Complete()&&!t.link->Abort(t.packet));++groups;
        }
        {
            Trial t;assert(t.Bind()&&t.Send()&&t.Begin());t.Accept();
            assert(!t.Processed()&&!t.link->Abort(t.packet));++groups;
        }
        {
            Trial t;Prepare(t);
            t.host.peer.onDescribe=[&](W,P::Links&){t.host.Put(primaryState+0xc4,302);};
            assert(!Advance(t)&&!t.link->Abort(t.packet));++groups;
        }
        {
            Trial t;auto f=t.Initial();assert(f&&t.Start());
            assert(!t.link->EmptyEnd({})&&t.link->EmptyEnd(t.packet)&&f);++groups;
        }
        return groups;
    }
    unsigned ReleaseOrder()
    {
        unsigned groups=0;
        {
            Trial t;assert(t.Initial()&&t.Send(302,301)&&t.Begin(302,301));
            assert(t.link->Returned(t.key,D::Stage::NetworkStart)&&Release(t,31));
            assert(!t.link->Returned(t.key,D::Stage::PostStart)&&!t.link->Abort(t.packet));++groups;
        }
        {
            Trial t;auto f=t.Initial();assert(f);auto& s=t.host.peer;const auto reads=s.reads;
            assert(!Release(t,31)&&!f&&s.reads==reads);
            assert(!t.Delta(302,301)&&t.Send(303)&&t.Begin(303)&&t.Stages(true,true)&&t.End());
            ++groups;
        }
        {
            Trial t;assert(t.Initial()&&t.Send(302)&&t.Begin(302));auto& s=t.host.peer;
            const auto n=s.calls;
            for(W i:s.live)assert(Release(t,i));
            for(auto i=s.live.rbegin();i!=s.live.rend();++i)assert(s.Remove(*t.link,t.key,*i));
            assert(s.calls==n&&t.Stages()&&t.End());++groups;
        }
        for(unsigned i=0;i<17;++i)
        {
            Trial t;assert(t.Initial()&&t.Send(302)&&t.Begin(302));auto& s=t.host.peer;
            const auto n=s.calls;
            auto e=Removal(t,31);
            switch(i)
            {
            case 0:s.Put(entity(31)+0x178,UINT32_MAX);break;
            case 1:s.Put(entity(31)+0xd8,1);break;
            case 2:s.Put(info(31),entity(32));break;
            case 3:s.Put(cache(31),network(32));break;
            case 4:++e.key.generation;break;
            case 5:++e.key.tick;break;
            case 6:e.boundary=P::Boundary::Added;break;
            case 7:s.valid=false;break;
            case 8:s.onRead=[&](W pos){if(pos==entity(31)+0x178)s.Put(entity(31)+0x178,UINT32_MAX);};break;
            case 9:assert(Release(t,31));break;
            case 10:assert(!s.Remove(*t.link,t.key,31));break;
            case 11:assert(Release(t,31)&&!s.Remove(*t.link,t.key,32));break;
            case 12:assert(Release(t,31)&&!t.link->Returned(t.key,D::Stage::NetworkStart));break;
            case 13:s.onRead=[&](W){Stop(t);};break;
            case 14:s.onCurrent=[&]{t.owner.Stop();};break;
            case 15:Stop(t);break;
            case 16:s.onCurrent=[](){throw 1;};break;
            }
            const auto reads=s.reads;
            bool granted=t.link->BeforeRelease(s,e,s);
            if(granted||i==15)std::printf("Release event %u: granted=%d reads=%u\n",i,granted,s.reads-reads);
            std::fflush(stdout);
            assert(!granted&&n==s.calls);
            if(i==13)assert(s.reads==reads+1);
            if((i>=10&&i<=12)||i==14||i==15)assert(s.reads==reads);
            assert(!t.link->Abort(t.packet));++groups;
        }
        for(unsigned i=0;i<9;++i)
        {
            Trial t;assert(t.Initial()&&t.Send(302,301)&&t.Begin(302,301));auto& s=t.host.peer;
            if(i!=0)assert(t.link->Returned(t.key,D::Stage::NetworkStart));
            if(i==1||i==2)assert(t.link->Returned(t.key,D::Stage::PostStart));
            if(i==2)assert(t.link->Returned(t.key,D::Stage::PostEnd));
            auto e=Removal(t,31);
            if(i==3)e.entity=entity(32);
            if(i==4)e.handle=client(31)^4096u;
            if(i==5)e.handle=client(888);
            if(i==6)assert(Release(t,31)&&s.Remove(*t.link,t.key,31));
            if(i==7)assert(Release(t,31));
            if(i==8)
            {
                assert(Release(t,31)&&s.Remove(*t.link,t.key,31)&&s.Add(*t.link,t.key,31));
            }
            const auto reads=s.reads;
            const bool allowed=t.link->BeforeRelease(s,e,s);
            if(allowed||s.reads!=reads)std::printf("Ineligible release %u: granted=%d reads=%u\n",i,allowed,s.reads-reads);
            std::fflush(stdout);
            assert(!allowed&&s.reads==reads&&!t.link->Abort(t.packet));++groups;
        }
        return groups;
    }
}
int main()
{
    auto batch=Batch(),fail=Interrupted(),release=ReleaseOrder();
    std::printf("Packet return: %u batches, %u interruptions, %u release groups passed.\n",batch,fail,release);
}
