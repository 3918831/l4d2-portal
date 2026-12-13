#include "fixtures/PortalLocalRouteFixture.h"
#include "fixtures/PortalLocalSubmissionFixture.h"
#include <stdexcept>

#define CHECK(x) do{if(!(x)){std::printf("FAIL line %u: %s\n",unsigned(__LINE__),#x);return 1;}}while(false)
namespace
{
    namespace X=PortalLocalSubmission;
    using namespace TestSubmission;
    using Result=X::Result;
    using Guard=R::Current;

    struct Sample
    {
        Trial t;
        explicit Sample(W n=0):t(n){}
        void Tick(W tick)
        {
            t.host.Put(sv+12,tick);t.host.Put(sendFrame+8,tick);t.host.Put(snap+4,tick);
        }
        void Client(W tick)
        {
            t.host.Put(primaryState+0xc4,tick);t.host.peer.Put(frame+8,tick);
        }
        Result Send(X::Sent s)
        {
            Tick(s.tick);
            return X::Observer::Send(t.link,t,t.host.input,t.scope,
                [&](X::Observation& v,const Guard& live){v={true,s};return live();});
        }
        bool Begin(X::Receipt receipt,W tick)
        {
            Client(tick);
            t.key=X::Observer::Receive(t.link,t.Start(),t,t.delivery,t.scope,
                [&](X::Receipt& v,const Guard& live){v=receipt;return live();});
            return t.key.update!=0;
        }
        I::Frame Take(bool delta=false,W tick=301,bool erase=false)
        {
            return Begin(Read(delta),tick)&&t.Stages(!delta,erase)?t.End():I::Frame{};
        }
        I::Frame Full()
        {
            return t.Bind()&&Send(Write())==Result::Pending?Take():I::Frame{};
        }
    };
    // Two independently observed reader cursors on a controlled local
    // descriptor. Fill even the cached partial word from generated values.
    struct DecodedScene
    {
        static constexpr W message=0x62000000,outer=message+0x200,storage=message+0x400;
        static constexpr W table=engine+0x3584dc,saved=message+0x6c;
        Sample s;
        W total=0,begin=0,stop=0;
        X::Decoded input{message,outer,0,true};
        DecodedScene()
        {
            auto& m=s.t.host;
            m.RegionAt(message,0x1000);m.RegionAt(table,0x40);
            m.Put(message,table);m.Put(table+0x14,engine+0x1d7390);
            m.Put(table+0xc,engine+0x53fe0);m.Put(message+0x50,primaryState+8);
        }
        void Cursor(W view,W at)
        {
            auto& m=s.t.host;
            W pad=total%4;
            W off=pad+4*((at-8*pad)/32+1);
            W valid=off>total?1u:off*8-at,value=0;
            if(off<=total)
            {
                auto data=m.Ptr(storage,total);
                for(W i=0;i<valid;++i)value|=W((data[(at+i)/8]>>((at+i)%8))&1)<<i;
            }
            m.Put(view+4,0);m.Put(view+8,total*8);m.Put(view+12,total);
            m.Put(view+16,value);m.Put(view+20,valid);
            m.Put(view+24,storage+off);m.Put(view+28,storage+total);m.Put(view+32,storage);
        }
        void Prepare(bool delta=false,W prefix=29,W count=16)
        {
            auto& m=s.t.host;
            total=count;input.header=prefix;begin=prefix+(delta?83:51);stop=begin+5;
            m.Put(message+0x54,0);m.Put(message+0x58,delta?0:5);m.Put(message+0x5c,delta?257:256);
            m.Put(message+0x60,1);m.Put(message+0x64,delta?301:UINT32_MAX);m.Put(message+0x68,5);
            m.Put(storage+begin/8,0x15u<<(begin%8),2);
            Cursor(saved,begin);Cursor(outer,stop);
            s.Client(delta?302:301);
        }
        bool ReadNow()
        {
            auto& t=s.t;
            t.key=X::Observer::Receive(t.link,t.Start(),t,t.delivery,t.scope,
                [&](X::Receipt& v,const Guard& current){
                    return X::ReadDecoded(t,t.delivery,input,current,v);
                });
            return t.key.update!=0;
        }
    };
    using M=DecodedScene;
}
int main()
{
    unsigned groups=0;
    for(W slotId:{0u,30u})
    {
        Sample s(slotId);auto f=s.Full();CHECK(f&&s.t.key.update==1);
        auto d=Write(true,302);
        CHECK(s.Send(d)==Result::Pending&&f);
        auto g=s.Take(true,302);CHECK(g&&!f&&s.t.key.update==2);
        CHECK(s.Send(Write(true,303))==Result::Pending);
        CHECK(s.Take(true,303)&&!g); // older retained base
        ++groups;
    }
    for(bool waiting:{false,true})
    {
        Sample s;CHECK(s.t.Bind()&&s.Send(Write())==Result::Pending);
        const auto skipped=[&](X::Observation& o,const Guard& live){
            o={true,X::Skip{!waiting,waiting?301:0,true}};return live();
        };
        CHECK(X::Observer::Send(s.t.link,s.t,s.t.host.input,s.t.scope,skipped)==Result::Unchanged);
        auto f=s.Take();CHECK(f&&s.t.key.update==1);
        CHECK(X::Observer::Send(s.t.link,s.t,s.t.host.input,s.t.scope,skipped)==Result::Unchanged&&f);
        CHECK(s.Send(Write(true,302))==Result::Pending&&s.Take(true,302));
        ++groups;
    }
    for(unsigned k=0;k<7;++k)
    {
        Sample s;auto f=s.Full();CHECK(f);
        CHECK(X::Observer::Send(s.t.link,s.t,s.t.host.input,s.t.scope,
            [&](X::Observation& o,const Guard&){
                o={true,X::Skip{true,0,true}};
                if(k==0)o.realLocal=false;
                if(k==1)o.content=X::Skip{};
                if(k==2)o.content=X::Skip{false,0,true};
                if(k==3)o.content=std::monostate{};
                if(k==4)o.content=X::Skip{true,0,false};
                if(k==5)throw 0;
                return k!=6;
            })==Result::Lost&&!f);
        ++groups;
    }
    for(bool delta:{false,true})for(unsigned k=0;k<29;++k)
    {
        Sample s;auto f=s.Full();CHECK(f);
        auto d=Write(delta,302);
        switch(k)
        {
        case 0:d.copied=false;break;
        case 1:d.remaining--;break; // delta equal, full one bit short
        case 2:d.after--;break;
        case 3:d.used=d.written.end-1;d.after=d.before+d.used;break;
        case 4:d.reset=true;break;
        case 5:d.overflow=true;break;
        case 6:d.placed.bytes[0]^=1u<<(d.placed.body%8);break;
        case 7:d.placed.updated^=1;break;
        case 8:d.placed.maximum^=1;break;
        case 9:d.placed.updateBaseline=false;break;
        case 10:d.placed.baseline=0;break;
        case 11:d.placed.header++;break;
        case 12:d.placed.end--;break;
        case 13:d.written.header--;break;
        case 14:d.written.body++;break;
        case 15:d.placed.bytes.pop_back();break;
        case 16:d.placed=Span(d.before+30,delta);break;
        case 17:d.remaining=UINT32_MAX;break;
        case 18:d.before=UINT32_MAX;d.after=d.before+d.used;break;
        case 19:d.written.bytes.push_back(0);break;
        case 20:d.written.delta=!delta;break;
        case 21:d.written.from=d.placed.from=delta?-1:301;break;
        case 22:if(delta)d.result=0;else d.queued=false;break;
        case 23:if(delta)d.result=-1;else d.transmitted=false;break;
        case 24:if(delta)d.queued=true;else d.result=7;break;
        case 25:d.overflow=true;d.used=0;d.after=d.before;break;
        case 26:d.written.end=UINT32_MAX;break;
        case 27:d.written.bits=0;break;
        case 28:d.placed.bits=UINT32_MAX;break;
        }
        auto outcome=s.Send(d);
        if(outcome!=Result::Lost||f){std::printf("send delta=%d case=%u\n",delta,k);CHECK(false);}
        CHECK(!s.Begin(Read(delta),302));
        CHECK(s.Send(Write(false,303))==Result::Pending&&s.Take(false,303,true));
        ++groups;
    }
    for(bool delta:{false,true})for(unsigned k=0;k<21;++k)
    {
        Sample s;auto f=s.Full();CHECK(f);
        CHECK(s.Send(Write(delta,302))==Result::Pending&&f);
        auto r=Read(delta);
        switch(k)
        {
        case 0:r.decoded=false;break;
        case 1:r.overflow=true;break;
        case 2:r.saved++;break;
        case 3:r.cursor--;break;
        case 4:r.available=r.cursor-1;break;
        case 5:r.available=UINT32_MAX;break;
        case 6:r.entity.from=delta?-1:301;break;
        case 7:r.entity.delta=!delta;break;
        case 8:r.entity.bits--;break;
        case 9:r.entity.header++;break;
        case 10:r.entity.body++;break;
        case 11:r.entity.end--;break;
        case 12:r.entity.bytes[0]^=0x80;break;
        case 13:r.entity.bytes.clear();break;
        case 14:r.entity.maximum++;break;
        case 15:r.entity.updated++;break;
        case 16:r.entity.baseline=0;break;
        case 17:r.entity.updateBaseline=false;break;
        case 18:r.entity.header=UINT32_MAX;break;
        case 19:r.entity.bits=1u<<20;break;
        case 20:r.entity.bytes.push_back(1);break;
        }
        const bool held=s.Begin(r,302);
        if(held||f){std::printf("receive delta=%d case=%u\n",delta,k);CHECK(false);}
        CHECK(!s.Begin(Read(delta),302));
        CHECK(s.Send(Write(false,303))==Result::Pending&&s.Take(false,303,true));
        ++groups;
    }
    // No old frame during the first client read, even inside Current.
    for(unsigned k=0;k<8;++k)
    {
        Sample s;auto f=s.Full();CHECK(f);
        CHECK(s.Send(Write(true,302))==Result::Pending);
        s.Client(302);
        bool stale=false,called=false,escaped=false;
        const auto key=X::Observer::Receive(s.t.link,s.t.Start(),s.t,s.t.delivery,
            [&]{stale|=bool(f);return true;},
            [&](X::Receipt& r,const Guard& current){
                called=true;stale|=bool(f);r=Read(true);
                if(k==1)s.t.link->Invalidate();
                if(k==2)std::thread([&]{s.t.link->Invalidate();}).join();
                if(k==3)s.t.owner.Stop();
                if(k==4)throw 0;
                if(k==5)escaped=s.Begin(r,302);
                if(k==6)s.Client(303);
                if(k>=1&&k<=3)escaped=current();
                return k!=7;
            });
        CHECK(called&&!stale&&!escaped&&!f&&bool(key.update)==(k==0));
        if(k==0){s.t.key=key;CHECK(s.t.Stages(false)&&s.t.End());}
        if(k==1||k==2||k==4||k==7)
            CHECK(s.Send(Write(false,303))==Result::Pending&&s.Take(false,303,true));
        ++groups;
    }
    for(unsigned k=0;k<6;++k)
    {
        Sample s;auto f=s.Full();CHECK(f);s.Tick(302);
        bool escaped=false;
        auto result=X::Observer::Send(s.t.link,s.t,s.t.host.input,s.t.scope,
            [&](X::Observation& o,const Guard& current){
                o={true,Write(true,302)};
                if(k==0)s.t.link->Invalidate();
                if(k==1)std::thread([&]{s.t.link->Invalidate();}).join();
                if(k==2)s.t.owner.Stop();
                if(k==3)throw 0;
                if(k==4)escaped=s.Send(Write(true,302))!=Result::Lost;
                if(k<3)escaped=current();
                return k!=5;
            });
        CHECK(!escaped&&result==Result::Lost&&!f&&!s.Begin(Read(true),302));
        ++groups;
    }
    {
        Sample s;auto f=s.Full();CHECK(f);
        auto old=s.t.link;s.t.Spawn();CHECK(s.t.Bind()&&!f);
        auto newOwner=s.t.link;
        CHECK(s.Send(Write())==Result::Pending);
        bool called=false;
        CHECK(X::Observer::Send(old,s.t,s.t.host.input,s.t.scope,
            [&](X::Observation&,const Guard&){called=true;return true;})==Result::Lost);
        CHECK(!X::Observer::Receive(old,old->PacketStart(),s.t,s.t.delivery,s.t.scope,
            [&](X::Receipt&,const Guard&){called=true;return true;}).update&&!called);
        CHECK(s.Take()&&newOwner==s.t.link);
        ++groups;
    }
    {
        Sample s;CHECK(s.t.Bind());
        Result answer=Result::Lost;
        std::thread([&]{answer=s.Send(Write());}).join();
        auto f=s.Take();CHECK(answer==Result::Pending&&f);
        CHECK(s.Send(Write(true,302))==Result::Pending);
        CHECK(s.Send(Write(true,303))==Result::Pending);
        CHECK(s.Take(true,303)&&!f);
        ++groups;
    }
    for(unsigned k=0;k<4;++k)
    {
        Sample s;auto f=s.Full();CHECK(f);
        bool called=false;
        auto b=s.t.host.input;
        if(k==0)b.endpoint.generation++;
        if(k==1)b.recipient++;
        if(k==2)b.endpoint.slot++;
        if(k==3)b.endpoint.map++;
        auto outcome=X::Observer::Send(s.t.link,s.t,b,s.t.scope,
            [&](X::Observation& o,const Guard&){called=true;o={true,X::Skip{true,0,true}};return true;});
        CHECK(outcome==Result::Lost&&!called&&!f);
        ++groups;
    }
    // A rejected observation must not let the same tick change owners.
    for(bool serverFailure:{true,false})
    {
        Sample s;CHECK(s.t.Bind());
        if(serverFailure)
        {
            auto w=Write();w.copied=false;
            CHECK(s.Send(w)==Result::Lost);
        }
        else
        {
            auto r=Read();r.decoded=false;
            CHECK(!s.Begin(r,301));
        }
        CHECK(s.Send(Write())==Result::Lost);
        CHECK(s.Send(Write(false,302))==Result::Pending&&s.Take(false,302));
        ++groups;
    }
    for(W tail=0;tail<4;++tail)for(W bit=0;bit<32;++bit)
    {
        M scene;
        auto& s=scene.s;
        CHECK(s.t.Bind()&&s.Send(Write())==Result::Pending);
        scene.Prepare(false,23+bit,23+tail);
        CHECK(scene.ReadNow()&&s.t.Stages()&&s.t.End());
        CHECK(s.Send(Write(true,302))==Result::Pending);
        scene.Prepare(true,23+bit,23+tail);
        CHECK(scene.ReadNow()&&s.t.Stages(false)&&s.t.End());
        ++groups;
    }
    for(W n:{12u,13u,14u,15u})
    {
        M scene;auto& s=scene.s;
        CHECK(s.t.Bind()&&s.Send(Write())==Result::Pending);
        scene.Prepare(false,n*8-56,n); // exact physical end sentinel
        CHECK(scene.ReadNow()&&s.t.Stages()&&s.t.End());
        ++groups;
    }
    for(unsigned k=0;k<34;++k)
    {
        M scene;auto& s=scene.s;auto& m=s.t.host;
        auto f=s.Full();CHECK(f&&s.Send(Write(true,302))==Result::Pending);
        scene.Prepare(true,24,19);
        const auto body=M::storage+scene.begin/8;
        bool mutate=true;
        switch(k)
        {
        case 0:m.Put(M::message,0);break;
        case 1:m.Put(M::table+0x14,1);break;
        case 2:m.Put(M::table+0xc,2);break;
        case 3:m.Put(M::message+0x50,primaryState);break;
        case 4:m.Put(M::message+0x5c,0x102);break;
        case 5:m.Put(M::message+0x5c,0x201);break;
        case 6:m.Put(M::saved+4,1);break;
        case 7:m.Put(M::outer+4,1);break;
        case 8:m.Put(M::saved+8,scene.begin+1);break;
        case 9:m.Put(M::saved+12,UINT32_MAX);break;
        case 10:m.Put(M::outer+24,M::storage+3);break;
        case 11:m.Put(M::saved+16,0);break; // engine would use stale cached bits
        case 12:m.Put(M::saved+20,0);break;
        case 13:m.Put(M::outer+20,33);break;
        case 14:m.Put(M::saved+28,0);break;
        case 15:m.Put(M::outer+32,M::storage+16);break;
        case 16:m.Put(M::saved+32,UINT32_MAX);break;
        case 17:m.Put(M::message+0x68,0);break;
        case 18:m.Put(M::message+0x68,0x100000);break;
        case 19:scene.input.header++;break;
        case 20:scene.input.decoded=false;break;
        case 21:scene.input.message=UINT32_MAX;break;
        case 22:scene.input.outer=UINT32_MAX;break;
        case 23:m.unavailable=body;break;
        case 24:m.unavailable=M::message+0x58;break;
        case 25:m.after=[&](W a){if(a==body&&mutate){mutate=false;m.Put(body,0,1);}};break;
        case 26:m.after=[&](W a){if(a==body)m.Put(M::message+0x60,0);};break;
        case 27:m.after=[&](W a){if(a==body)m.Put(M::outer+20,0);};break;
        case 28:m.after=[&](W a){if(a==body)throw 42;};break;
        case 29:m.after=[&](W a){if(a==body)s.t.link->Invalidate();};break;
        case 30:scene.Cursor(M::saved,scene.begin+1);break;
        case 31:scene.Cursor(M::outer,scene.stop+1);break;
        case 32:m.Put(M::message+0x64,UINT32_MAX);break;
        case 33:m.Put(M::saved+24,M::storage+scene.total+4);break;
        }
        if(scene.ReadNow()||f){std::printf("decoded case=%u\n",k);CHECK(false);}
        ++groups;
    }
    for(unsigned k=0;k<6;++k)
    {
        Sample s;auto f=s.Full();CHECK(f);
        s.Tick(302);
        const auto result=X::Observer::Send(s.t.link,s.t,s.t.host.input,s.t.scope,
            [&](X::Observation& o,const Guard&){
                if(k<2)
                {
                    o={true,X::Skip{true,0,true}};
                    if(k==0)s.t.host.Put(participants,0);
                    else s.t.host.Put(sv+0x108,installedCount+1);
                }
                else
                {
                    o={true,Write(true,302)};
                    if(k==2)s.t.link->Invalidate();
                    if(k==3)throw 0;
                    if(k==4)return false;
                    if(k==5)std::thread([&]{s.t.link->Invalidate();}).join();
                }
                return true;
            });
        CHECK(result==Result::Lost&&!f);
        if(k>=2)
        {
            CHECK(s.Send(Write(false,302))==Result::Lost);
            CHECK(s.Send(Write(false,303))==Result::Pending&&s.Take(false,303,true));
        }
        ++groups;
    }
    // An internally consistent width and the right payload alone cannot
    // identify full versus delta. Match the distinct flag and base value.
    for(bool delta:{false,true})for(bool onClient:{false,true})
    {
        Sample s;auto f=s.Full();CHECK(f);
        if(onClient)
        {
            CHECK(s.Send(Write(delta,302))==Result::Pending);
            auto r=Read(!delta);r.entity.from=delta?301:-1;r.entity.updated=delta?0:5;
            CHECK(!s.Begin(r,302)&&!f);
        }
        else
        {
            auto d=Write(!delta,302);
            for(auto v:{&d.written,&d.placed})
            {
                v->from=delta?301:-1;
                v->updated=delta?0:5;
            }
            CHECK(s.Send(d)==Result::Lost&&!f);
        }
        ++groups;
    }
    {
        M scene;auto& t=scene.s.t;
        scene.Prepare();
        X::Receipt out=Read(true);const auto prior=out.entity.bytes;
        auto bad=scene.input;bad.header++;
        CHECK(!X::ReadDecoded(t,t.delivery,bad,t.scope,out));
        CHECK(out.entity.delta&&out.entity.bytes==prior);
        unsigned checks=0;
        CHECK(!X::ReadDecoded(t,t.delivery,scene.input,[&]{return ++checks<15;},out));
        CHECK(checks==15&&out.entity.delta&&out.entity.bytes==prior);
        CHECK(X::ReadDecoded(t,t.delivery,scene.input,t.scope,out));
        CHECK(!out.entity.delta&&out.cursor==scene.stop&&out.saved==scene.begin);
        ++groups;
    }
    std::printf("Local submission: %u groups passed.\n",groups);
    return 0;
}
