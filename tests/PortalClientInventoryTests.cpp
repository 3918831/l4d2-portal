#include "../src/Portal/PortalClientInventory.h"
#include <cstdio>
#include <thread>
#include <vector>
namespace I=PortalClientInventory;
using W=I::Word;
#define CHECK(x) do { if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;} } while(false)
static constexpr W serverWorld=77840384,clientWorld=2342912,serverPlayer=85504001,clientPlayer=1617921;
static constexpr W serverBox=0xabcde002,clientBox=0xde002;
static constexpr W alias=serverBox^(1u<<22);
static constexpr auto active=I::State::Active;
struct Fixture
{
    I::Stream stream;
    std::vector<I::Sent> sent{{serverWorld,572,0},{serverPlayer,395,17},{serverBox,222,31}};
    std::vector<I::Received> received{{clientBox,31,active,1},{clientWorld,0,active,1},{clientPlayer,17,active,1}};
    void Created(unsigned id){for(auto& row:received)row.created=id;}
    bool Start(unsigned update=1){return stream.Start(5,update,serverPlayer,sent);}
    I::Frame Finish(unsigned update=1){return stream.Finish(5,update,clientPlayer,received);}
    I::Frame Publish(unsigned update=1){return Start(update)?Finish(update):I::Frame{};}
};
int main()
{
    unsigned groups=0;
    {
        Fixture f;auto t=f.Publish();
        CHECK(t.Current(5,clientPlayer,clientWorld)&&t.Update()==1);
        CHECK(!t.Current(6,clientPlayer,clientWorld)&&!t.Current(5,clientPlayer+4096,clientWorld));
        CHECK(!t.Current(5,clientPlayer,clientWorld+4096));
        CHECK(t.ServerPlayer()==serverPlayer&&t.ServerWorld()==serverWorld);
        W c=11,s=12;
        CHECK(t.ClientFor(serverBox,c)&&c==clientBox&&t.ServerFor(clientBox,s)&&s==serverBox);
        CHECK(!t.ClientFor(alias,c)&&c==clientBox);
        CHECK(!t.ServerFor(clientBox^(1<<22),s)&&s==serverBox);
        f.sent.clear();f.received.clear();CHECK(t.ClientFor(serverBox,c)&&c==clientBox);
    }++groups;
    {
        Fixture f;auto t=f.Publish();CHECK(f.Start(2)&&!t.Current(5,clientPlayer,clientWorld));
        W out=42;CHECK(!t.ClientFor(serverBox,out)&&out==42);
        f.received[0].state=I::State::Dormant;
        CHECK(!f.Finish(2));f.received[0].state=active;CHECK(!f.Finish(2));
        CHECK(!f.Start(2)&&!f.Start(1));auto next=f.Publish(3);
        CHECK(next&&!t.Current(5,clientPlayer,clientWorld));
        f.stream.Invalidate();CHECK(!next.Current(5,clientPlayer,clientWorld));
    }++groups;
    for(unsigned mode=0;mode<9;++mode)
    {
        Fixture f;
        switch(mode)
        {
        case 0:f.sent.pop_back();break;
        case 1:f.sent[2].wireSerial=1024;break;
        case 2:f.sent[2].wireSerial=223;break;
        case 3:f.sent[2].handle|=2048;break;
        case 4:f.sent[2].handle=UINT32_MAX;break;
        case 5:f.sent[2].classId=UINT32_MAX;break;
        case 6:f.sent.push_back({alias,222,31});break;
        case 7:f.sent.erase(f.sent.begin());break;
        default:f.sent.erase(f.sent.begin()+1);
        }
        CHECK(!f.Publish());++groups;
    }
    for(unsigned mode=0;mode<11;++mode)
    {
        Fixture f;CHECK(f.Start());
        auto& box=f.received[0];
        switch(mode)
        {
        case 0:box.state=I::State::Pending;break;
        case 1:box.state=I::State::Dormant;break;
        case 2:box.state=I::State::Deleted;break;
        case 3:box.state=I::State(123);break;
        case 4:box.handle=serverBox;break;
        case 5:box.classId=17;break;
        case 6:box.handle=clientBox+4096;break;
        case 7:box.handle|=2048;break;
        case 8:f.received[0]=f.received[1];break;
        case 9:f.received.pop_back();break;
        default:f.received.push_back({1,17,active,1});
        }
        CHECK(!f.Finish());++groups;
    }
    {
        Fixture f;CHECK(!f.Finish()&&!f.Start(0));
        CHECK(f.Start()&&!f.Finish(2)&&!f.Finish());
        CHECK(f.Start(3)&&!f.stream.Finish(6,3,clientPlayer,f.received));
        CHECK(f.Start(4)&&!f.stream.Finish(5,4,clientBox,f.received));
        CHECK(!f.stream.Start(0,5,serverPlayer,f.sent));
        CHECK(!f.stream.Start(5,6,serverWorld,f.sent));
        CHECK(!f.stream.Start(5,7,clientPlayer,f.sent));
        f.Created(8);CHECK(f.Publish(8));
    }++groups;
    {
        Fixture f;auto old=f.Publish();CHECK(old);
        f.sent[2].handle=alias;
        auto stale=f.Publish(2);W out=7;
        std::printf("Retained client after aliased server replacement: %d\n",int(bool(stale)));
        CHECK(!stale&&!old.ClientFor(serverBox,out)&&out==7);
        f.received[0].created=3;auto next=f.Publish(3);
        CHECK(next&&!next.ClientFor(serverBox,out)&&next.ClientFor(alias,out)&&out==clientBox);
        f.received[0].created=1;
        CHECK(!f.Publish(4)&&!next.Current(5,clientPlayer,clientWorld));
    }++groups;
    {
        Fixture f;CHECK(f.Publish());auto s=f.sent.back();auto c=f.received.front();
        f.sent.pop_back();f.received.erase(f.received.begin());
        CHECK(f.Publish(2));f.sent.push_back(s);f.received.push_back(c);
        auto resumed=f.Publish(3);W out=0;CHECK(resumed.ClientFor(serverBox,out)&&out==clientBox);
        f.stream.Invalidate();CHECK(!f.Publish(4)); // lost lifetime history
        f.Created(5);CHECK(f.Publish(5));
    }++groups;
    {
        Fixture f;f.received[0].created=0;CHECK(!f.Publish());
        f.Created(3);CHECK(!f.Publish(2));CHECK(f.Publish(3));
        f.received[0].classId=f.sent[2].classId=7;
        CHECK(!f.Publish(4));f.received[0].created=5;CHECK(f.Publish(5));
        CHECK(f.stream.Start(6,6,serverPlayer,f.sent));
        CHECK(!f.stream.Finish(6,6,clientPlayer,f.received));
    }++groups;
    {
        Fixture f;CHECK(f.Publish());f.sent[2].handle=alias;f.received[0].created=2;
        f.received[2].state=I::State::Pending;CHECK(!f.Publish(2));
        f.received[2].state=active;CHECK(!f.Publish(3)); // rejected batch did not install the creation
    }++groups;
    {
        I::Frame old;
        {Fixture f;old=f.Publish();CHECK(old);}
        W h=7;CHECK(!old.Current(5,clientPlayer,clientWorld)&&!old.ServerFor(clientBox,h)&&h==7);
    }++groups;
    {
        Fixture f;auto frame=f.Publish();bool current=true,looked=true;
        std::thread worker([&]{
            W h;current=frame.Current(5,clientPlayer,clientWorld);looked=frame.ClientFor(serverBox,h);
            f.stream.Invalidate();
        });worker.join();CHECK(!current&&!looked&&!frame.Current(5,clientPlayer,clientWorld));
        CHECK(f.Start(2));std::thread changed([&]{f.stream.Invalidate();});changed.join();
        CHECK(!f.Finish(2));f.Created(3);auto t=f.Publish(3);CHECK(t);
        bool accepted=false;std::thread wrong([&]{accepted=f.Start(4);});wrong.join();
        CHECK(!accepted&&!t.Current(5,clientPlayer,clientWorld));
    }++groups;
    {
        Fixture f;
        for(unsigned slot=3;slot<2048;++slot)
        {
            f.sent.push_back({slot,0,3});f.received.push_back({slot,3,active,1});
        }
        auto frame=f.Publish();W out=UINT32_MAX;
        CHECK(frame&&frame.ClientFor(2047,out)&&out==2047);
        f.sent.push_back({2048,0,3});CHECK(!f.Start(2)&&!frame.Current(5,clientPlayer,clientWorld));
    }++groups;
    {
        Fixture f;f.sent[0]={0,0,0};f.received[1]={0,0,active,1};
        f.sent[2]={0xffbff7ffu,1023,8};f.received[0]={0x3ff7ff,8,active,1};
        auto frame=f.Publish();W out=12;
        CHECK(frame.Current(5,clientPlayer,0)&&frame.ClientFor(0,out)&&!out);
        CHECK(frame.ServerFor(0x3ff7ff,out)&&out==0xffbff7ffu);
    }++groups;
    std::printf("PortalClientInventory: %u groups passed.\n",groups);
}
