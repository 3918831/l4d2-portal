#include "fixtures/PortalServerSnapshotFixture.h"
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %u: %s\n",unsigned(__LINE__),#x);return 1;}}while(false)

int main()
{
    unsigned groups=0;
    for(bool dense:{false,true})
    {
        Local t(dense);
        const auto start=std::chrono::steady_clock::now();
        CHECK(t.Record());
        auto captured=std::chrono::steady_clock::now();
        // No pointers or class storage may be required after the server borrow.
        t.ranges.clear();
        auto f=t.Deliver(0,dense?0:5);
        CHECK(f.Current(5,client(1),client(0)));
        W h=0;
        for(W i:t.peer.live)CHECK(f.ClientFor(server(i),h)&&h==client(i)&&!f.ClientFor(server(i)^(1u<<22),h));
        std::printf("server=%u reads=%u bytes=%u fixture_us=%lld\n",unsigned(t.peer.live.size()),t.reads,t.total,
            std::chrono::duration_cast<std::chrono::microseconds>(captured-start).count());
        ++groups;
    }
    {
        Local t; // Valid but not transmitted. Do not manufacture a client.
        t.Put(indices+10,2047,2);t.Put(indices+8,34,2);t.Put(snap+20,6);
        t.Put(row(34),types+32*34);t.Put(row(34)+4,serial(34));t.Put(classId(34),id(34));
        t.Put(obj(34)+0x28,edicts+16*34);t.Put(edicts+16*34+4,serial(34));
        t.Put(edicts+16*34+8,obj(34)+24);t.Put(edicts+16*34+12,obj(34));
        t.Put(obj(34),method);t.Put(obj(34)+0x3a0,server(34));
        t.Put(slot(34),obj(34));t.Put(slot(34)+4,server(34)>>12);
        CHECK(t.Record());auto f=t.Deliver();W h=77;CHECK(f&&!f.ClientFor(server(34),h)&&h==77);
    }++groups;
    for(auto bad:std::vector<std::pair<W,W>>{
        {sv+12,300},{sv+0x114,0},{sv+0x120,0},{sv+0x214,2049},{sv+0x21c,0},
        {participants,recipient+4},{recipient+0x30,1},{recipient+0x34,2},
        {recipient+0x1d770,sendFrame+4},{recipient+0x1d774,edicts},
        {recipient+0x1f77c,sendFrame+16},{recipient+0x1f780,1},{recipient+0x1f8ac,1},
        {sendFrame+8,302},{sendFrame+12,2},{sendFrame+12,1},{sendFrame+16,3},
        {sendFrame+0x110,1},{sendFrame+0x118,snap+4},{snap+4,302},
        {snap+8,0},{snap+8,UINT32_MAX-4},{snap+12,0},{snap+12,2047},{snap+12,2049},
        {snap+16,0},{snap+16,UINT32_MAX-4},{snap+20,0},{snap+20,2049},{snap+20,4},
        {indices,0},{indices,1},{indices+4,0x00200020},{indices+6,0x08000020},
        {row(2047),0},{row(31)+4,serial(31)+1},{row(31)+4,serial(31)+1024},
        {row(0),UINT32_MAX-4},{row(7),types},{classId(31),UINT32_MAX},
        {slot(0),0},{slot(32)+4,server(32)>>13},{obj(32)+0x3a0,server(32)^(1u<<22)},
        {method+4,host+0x57541},{obj(0)+0x28,edicts+16},{edicts+16,2},
        {edicts+20,serial(1)+1},{edicts+24,0},{edicts+28,0},
        {host+0x75e9b8,0},{listBase,0},{method+8,host+0x42110}})
    {
        Local t;t.Put(bad.first,bad.second);
        if(t.Record()){std::printf("accepted unexpected %x %x\n",bad.first,bad.second);return 1;}
        CHECK(!t.Deliver());
        ++groups;
    }
    for(W address:{sv+12,participants,recipient+0x34,recipient+0x1f77c,sendFrame+264,
        snap+20,indices+9,row(2047)+11,slot(0),classId(2047),obj(31)+0x3a0})
    {
        Local t;t.unavailable=address;CHECK(!t.Record());++groups;
    }
    {
        Local t;t.input.player^=1u<<22;CHECK(!t.Record());
    }++groups;
    {
        Local t;t.input.engine=UINT32_MAX-2;CHECK(!t.Record()&&!t.reads);
    }++groups;
    {
        Local t;t.scope=[](){return false;};CHECK(!t.Record()&&!t.reads);
    }++groups;
    {
        Local t;t.after=[&](W){t.book.Invalidate();};CHECK(!t.Record()&&t.reads==1&&!t.Deliver());
    }++groups;
    {
        Local t;t.after=[&](W a){if(a==obj(31)+0x3a0)throw 1;};
        CHECK(!t.Record()&&!t.Deliver());
    }++groups;
    for(W a:{sv+12,participants,recipient+0x30,recipient+0x1d770,sendFrame+264,
        snap+8,indices,row(0),row(31)+8,classId(0),slot(31)+4,obj(0)+0x3a0,obj(1)+0x28,edicts+20})
    {
        Local t;bool changed=false;
        t.after=[&](W p){if(!changed&&p==classId(2047)){changed=true;t.Put(a,0x13572468);}};
        CHECK(!t.Record()&&changed&&!t.Deliver());++groups;
    }
    {
        Local t; // New full server lifetime despite the identical wire serial.
        const W replacement=server(31)^(1u<<22);
        t.Put(slot(31)+4,replacement>>12);t.Put(obj(31)+0x3a0,replacement);
        CHECK(t.Record());auto f=t.Deliver();W h=0;
        CHECK(f&&f.ClientFor(replacement,h)&&h==client(31)&&!f.ClientFor(server(31),h));
    }++groups;
    {
        Local t;t.Put(classId(31),id(31)+1);
        CHECK(t.Record()&&!t.Deliver()); // the receiver observed a different class
    }++groups;
    {
        Local t;t.Put(edicts+28,obj(31)); // valid non-null but different owner
        CHECK(!t.Record());
    }++groups;
    {
        Local t;auto bad=Observed();bad.maximum=72;
        CHECK(!S::Commit(t.book,t,t.input,L::Outcome::Committed,bad,t.scope));
    }++groups;
    {
        Local t;auto bad=Observed();--bad.updated;
        CHECK(!S::Commit(t.book,t,t.input,L::Outcome::Committed,bad,t.scope));
    }++groups;
    {
        Local t; // Ordinary small, sparse snapshot, including the bit-31 boundary.
        t.peer.live.pop_back();
        t.peer.Activate(2047,false);t.peer.Put(cache(2047),0);t.peer.Put(info(2047),0);
        t.Put(sv+0x214,33);t.Put(snap+12,33);t.Put(snap+20,4);t.Put(sendFrame+264,0);
        auto img=Observed();img.maximum=33;img.updated=4;
        CHECK(S::Commit(t.book,t,t.input,L::Outcome::Committed,img,t.scope));
        CHECK(t.Deliver(33,4));
    }++groups;
    std::printf("PortalServerSnapshot: %u groups passed.\n",groups);
}
