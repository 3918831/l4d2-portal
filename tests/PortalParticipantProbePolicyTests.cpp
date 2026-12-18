#include "../src/Portal/PortalParticipantProbePolicy.h"
#include <cstdio>
#include <cstdlib>
namespace P=PortalParticipantProbePolicy;
#define CHECK(v) do{if(!(v)){std::fprintf(stderr,"probe-policy:%d: %s\n",__LINE__,#v);std::exit(1);}}while(0)
int main()
{
    // Actual capture: different consumers/domains burst within one game frame.
    {P::Budget b;CHECK(b.Take(1,0,0,0));CHECK(!b.Take(2,1,0,0));}
    {P::Budget b;CHECK(!b.Take(0,0,0,0));CHECK(!b.Take(3,0,0,0));CHECK(!b.Take(1,P::kKinds,0,0));CHECK(!b.Take(1,0,4,0));CHECK(!b.total);}
    {P::Budget b;CHECK(b.Take(1,0,0,0));b.CompleteSample(20,20000);b.NextFrame();CHECK(!b.Take(2,0,0,269));CHECK(b.Take(2,0,0,270));}
    {P::Budget b;CHECK(b.Take(1,0,0,0));b.NextFrame();CHECK(!b.Take(1,1,0,250));CHECK(b.Take(2,0,0,250));b.NextFrame();CHECK(!b.Take(2,1,0,500));CHECK(b.Take(2,1,0,1250));}
    {P::Budget b;CHECK(b.Take(1,0,0,0));b.NextFrame();CHECK(b.Take(1,0,0,1000));b.NextFrame();CHECK(!b.Take(1,0,0,2000));CHECK(b.Take(1,0,1,2000));CHECK(b.cells[0][0][0].count==2);}
    {P::Budget b;CHECK(b.Take(1,0,0,0));for(unsigned i=0;i<15;++i)CHECK(!b.Take(i%2+1,i%P::kKinds,i%4,1000));CHECK(b.total==1);}
    {P::Budget b;unsigned clock=0;for(unsigned d=1;d<3;++d)for(unsigned k=0;k<P::kKinds;++k)for(unsigned p=0;p<4;++p){b.NextFrame();b.Take(d,k,p,clock);clock+=1000;}CHECK(b.total==P::kCapacity);b.NextFrame();CHECK(!b.Take(2,0,0,clock));}
    {P::Budget b;CHECK(b.Take(1,0,0,0));b.CompleteSample(49,49999);CHECK(!b.slowSample);b.NextFrame();CHECK(b.Take(2,0,0,299));b.CompleteSample(349,50000);b.NextFrame();CHECK(!b.Ready(2000));CHECK(b.completed==2&&b.maxSampleMicros==50000&&b.totalSampleMicros==99999);}
    {P::Budget b;CHECK(b.Take(1,0,0,UINT32_MAX-100));b.CompleteSample(UINT32_MAX-50,1000);b.NextFrame();CHECK(!b.Take(2,0,0,198));CHECK(b.Take(2,0,0,199));}
    {CHECK(P::Bucket(40,36)==0);CHECK(P::Bucket(20,36)==1);CHECK(P::Bucket(40,18)==2);CHECK(P::Bucket(20,18)==3);}
    {P::Mailbox mailbox;mailbox.Request(3);mailbox.Request(4);CHECK(mailbox.TakeAction()==3);CHECK(mailbox.TakeReport());CHECK(!mailbox.TakeAction());
     mailbox.Request(4);mailbox.Request(1);CHECK(mailbox.TakeAction()==1);CHECK(mailbox.TakeReport());
     mailbox.Request(2);mailbox.Request(4);mailbox.Clear();CHECK(!mailbox.TakeAction()&&!mailbox.TakeReport());}
    {P::Budget b;CHECK(b.Take(1,0,0,0));b.CompleteSample(20,20000);b.NextFrame();
     b.CompletePreparation(200);CHECK(!b.Ready(1000));CHECK(b.total==1&&b.completed==1&&b.nextDomain==2);
     b.NextFrame();CHECK(!b.Ready(449));CHECK(b.Take(2,0,0,450));}
    // A poisoned owner remains busy until restart. Frame, manual stop and
    // level shutdown must not consume its 48-model report a second time.
    {
        P::StopGate stop;
        CHECK(stop.Request(false)==P::Stop::Ignore);
        stop.open=true;
        unsigned lines=0,models=0;
        for(unsigned i=0;i<7742;++i)
            if(stop.Request(false)==P::Stop::Finish){++lines;models+=48;}
        CHECK(lines==1&&models==48&&!stop.open);
        CHECK(stop.Request(false)==P::Stop::Ignore);
        stop.open=true;
        CHECK(stop.Request(true)==P::Stop::Defer&&stop.open);
        CHECK(stop.Request(false)==P::Stop::Finish&&!stop.open);
        CHECK(stop.Request(true)==P::Stop::Ignore);
    }
    std::puts("PortalParticipantProbePolicy: frame, quota, commands, preparation and one-shot stop passed.");
}
