#include "fixtures/PortalClientPopulationFixture.h"
#define CHECK(x) do { if(!(x)){std::printf("FAIL line %u: %s\n",unsigned(__LINE__),#x);return 1;} } while(false)

int main()
{
    unsigned groups=0;
    for(bool dense:{false,true})
    {
        Scene s(dense);CHECK(s.Prepare());
        auto start=std::chrono::steady_clock::now();
        auto f=s.Capture();CHECK(f.Current(5,client(1),client(0))&&f.Update()==1);
        auto us=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count();
        W h=0;
        for(W i:s.live)CHECK(f.ClientFor(server(i),h)&&h==client(i));
        CHECK(s.calls==2*s.live.size());
        std::printf("occupied=%u reads=%u bytes=%u callbacks=%u checks=%u fixture_us=%lld\n",
            unsigned(s.live.size()),s.reads,s.traffic,s.calls,s.checks,us);
        const auto reads=s.reads;
        CHECK(!s.Capture()&&!f&&reads==s.reads);
        ++groups;
    }
    {
        Scene s;CHECK(s.Prepare());auto f=s.Capture();CHECK(f);
        s.Activate(32,false);CHECK(s.Prepare(2,false));
        W h=55;auto off=s.Capture();CHECK(off&&!f&&!off.ClientFor(server(32),h)&&h==55);
        s.Activate(32,true);CHECK(s.Prepare(3,false));
        auto on=s.Capture();CHECK(on&&!off&&on.ClientFor(server(32),h)&&h==client(32));
    }++groups;
    {
        // Highest index can still include a slot cleared AFTER OnRemoveEntity.
        Scene s;CHECK(s.Prepare());CHECK(s.Capture());
        s.Activate(2047,false);s.Put(cache(2047),0);s.Put(info(2047),0);
        s.Put(info(2047)+4,serial(2047)+1);
        s.sent.key=s.borrow.key={5,2,302,0};s.Put(frame+8,302);
        CHECK(s.receiver.Begin(s.sent,{s.sent.key,D::Packet::Delta}));
        CHECK(s.receiver.Returned(s.sent.key,D::Stage::NetworkStart));
        CHECK(s.receiver.Removed(s.sent.key,client(2047))&&s.Tail());
        auto f=s.Capture();W h=0;CHECK(f&&!f.ClientFor(server(2047),h));
    }++groups;
    for(W a:{first,info(2047)+15,cache(2),cache(2047)+7,frame+8,frame+267,
        list,table,table+8,table+24,table+36,primary+8,primary+16,entity(1)+0x178,type(2047)+20})
    {
        Scene s;CHECK(s.Prepare());s.unreadable=a;
        CHECK(!s.Capture()&&!s.Prepare(2,false));
        ++groups;
    }
    for(W a:{table,table+8,table+24,table+36,primary+8,primary+16,frame+8,
        frame+12,frame+16,frame+264,entity(31)+0x178,type(31)+20,info(31)+4,cache(31)})
    {
        Scene s;CHECK(s.Prepare());s.Put(a,s.Get(a)^1);
        CHECK(!s.Capture());++groups;
    }
    for(auto change:std::vector<std::pair<W,W>>{
        {list+36,2046},{list+36,2048},{cache(32)+4,0x20000},{cache(32)+4,0x10000},
        {cache(32),0},{info(32),0},{cache(4),network(1)},{info(4),entity(1)},
        {info(32)+4,serial(32)+1024},{type(31)+20,UINT32_MAX},{list,UINT32_MAX-4}})
    {
        Scene s;CHECK(s.Prepare());s.Put(change.first,change.second);CHECK(!s.Capture());
        ++groups;
    }
    {
        Scene s;CHECK(s.Prepare());s.borrow.key.update=99;
        CHECK(!s.Capture()&&!s.reads&&!s.checks);
    }++groups;
    {
        Scene s;CHECK(s.Prepare());s.valid=false;CHECK(!s.Capture()&&!s.reads&&!s.calls);
    }++groups;
    {
        Scene s;CHECK(s.Prepare());I::Frame bad;
        std::thread t([&]{bad=s.Capture();});t.join();
        CHECK(!bad&&!s.checks&&!s.reads&&!s.Capture());
    }++groups;
    for(int fault=0;fault<9;++fault)
    {
        Scene s;CHECK(s.Prepare());
        s.onDescribe=[&](W net,P::Links& links)
        {
            if(net!=network(0))return;
            switch(fault)
            {
            case 0:links.unknown=entity(1);break;
            case 1:links.clientClass=0;break;
            case 2:links.clientClass=UINT32_MAX-8;break;
            case 3:throw 123;
            case 4:s.valid=false;break;
            case 5:s.receiver.Invalidate();break;
            case 6:{std::thread t([&]{s.receiver.Invalidate();});t.join();break;}
            case 7:s.Capture();break;
            case 8:s.Put(info(0),0);break;
            }
        };
        CHECK(!s.Capture()&&s.calls==1);
        CHECK(!s.Prepare(2,false));s.onDescribe={};s.valid=true;s.Put(info(0),entity(0));
        CHECK(s.Prepare(3)&&s.Capture());
        ++groups;
    }
    {
        Scene s;CHECK(s.Prepare());
        s.onRead=[&](W){s.receiver.Invalidate();};
        CHECK(!s.Capture()&&s.reads==1&&!s.calls);
    }++groups;
    {
        Scene s;CHECK(s.Prepare());
        s.onCurrent=[&]{s.receiver.Invalidate();};
        CHECK(!s.Capture()&&!s.reads&&!s.calls);
    }++groups;
    for(W a:{cache(31)+4,frame+8,frame+264,info(1)+4,entity(0)+0x178,type(0)+20,table+36,info(4),cache(4)})
    {
        Scene s;CHECK(s.Prepare());
        s.onDescribe=[&](W net,P::Links&)
        {
            if(net==network(2047)&&s.calls==5)s.Put(a,s.Get(a)^1);
        };
        CHECK(!s.Capture());++groups;
    }
    {
        Scene s;CHECK(s.Prepare());
        s.Put(type(0)+52,id(0));
        s.onDescribe=[&](W net,P::Links& links)
        {
            if(net==network(0)&&s.calls>5)links.clientClass+=32;
        };
        CHECK(!s.Capture()); // replacement descriptor with unchanged class number
    }++groups;
    {
        Scene s;CHECK(s.Prepare());
        s.onDescribe=[&](W,P::Links&){if(s.calls==10)s.Put(cache(3),network(1));};
        CHECK(!s.Capture()); // formerly empty slot changed on final callback
    }++groups;
    {
        Scene s;CHECK(s.Prepare());
        s.onDescribe=[&](W,P::Links&){if(s.calls==10)s.Put(type(0)+20,9);};
        CHECK(!s.Capture());
    }++groups;
    {
        Scene s;CHECK(s.Prepare());s.unreadable=cache(2048);
        CHECK(s.Capture()); // do not inspect predicted slots
    }++groups;
    {
        Scene s;CHECK(s.Prepare());
        s.onDescribe=[&](W,P::Links&){if(s.calls==1)s.receiver.Accept({});};
        CHECK(!s.Capture()&&s.calls==1); // cannot bypass Collect using a direct publication
    }++groups;
    {
        Scene s;CHECK(s.Prepare());
        s.onDescribe=[&](W,P::Links&){if(s.calls==1)s.borrow.frame=0;};
        CHECK(s.Capture()); // use the original, immutable borrow
    }++groups;
    {
        Scene s;CHECK(s.Prepare());
        s.onRead=[&](W a){
            if(a==entity(0)+0x178)s.receiver.Invalidate();
        };
        CHECK(!s.Capture()&&!s.calls);
    }++groups;
    {
        Scene s;CHECK(s.Prepare());
        bool started=false,published=false;
        s.onDescribe=[&](W,P::Links&){
            if(s.calls==1)
            {
                s.receiver.Invalidate();
                started=s.Prepare(2);
                published=bool(s.Capture());
            }
        };
        CHECK(!s.Capture()&&!published&&!started&&s.calls==1);
        CHECK(!s.Prepare(3,false));
        CHECK(s.Prepare(4)&&s.Capture());
    }++groups;
    {
        Scene s;CHECK(s.Prepare());
        // A different primary table can inherit the same two getters.
        s.Put(primary+64+8,module+0x42110);s.Put(primary+64+16,module+0x194e0);
        s.onDescribe=[&](W,P::Links&){if(s.calls==10)s.Put(entity(0),primary+64);};
        CHECK(!s.Capture());
    }++groups;
    {
        Scene s;CHECK(s.Prepare());
        s.Put(primary+64+8,module+0x42110);
        // The handle accessor must belong to the table whose networkable
        // getter was just checked, even if both tables share slot 2.
        s.onRead=[&](W a){if(a==primary+16)s.Put(entity(0),primary+64);};
        CHECK(!s.Capture()&&!s.calls);
    }++groups;
    std::printf("PortalClientPopulation: %u groups passed.\n",groups);
}
