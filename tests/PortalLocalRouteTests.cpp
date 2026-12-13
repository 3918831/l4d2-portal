#include "fixtures/PortalLocalRouteFixture.h"
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %u: %s\n",unsigned(__LINE__),#x);return 1;}}while(false)
int main()
{
    unsigned groups=0;
    {
        Trial t;CHECK(t.Bind()&&t.Send()&&t.Begin()&&t.Stages());
        t.Accept();
        CHECK(t.Processed()&&t.link->Abort(t.packet));
        auto early=t.Complete();
        std::printf("Aborted after entity processing: visible=%d\n",bool(early));
        CHECK(!early);
    }
    for(W slot:{0u,30u})
    {
        Trial t(slot);auto f=t.Initial();CHECK(f.Current(5,client(slot+1),client(0)));
        CHECK(t.key.generation&&t.key.slot==slot&&t.key.update==1);
        CHECK(f.ServerPlayer()==server(slot+1)&&t.Delta(302,301)&&!f);
        CHECK(t.Delta(303,301)); // older accepted base, current delta tick is 302
        CHECK(t.Send(304)&&t.Begin(304)&&t.Stages(true,true)&&t.End());
        ++groups;
    }
    {
        Trial t;auto old=t.Initial();CHECK(old);
        auto prior=t.link;auto stale=t.key;
        auto capture=t.host.input;
        t.Spawn();CHECK(!old&&prior->Endpoint().generation==0);
        auto next=t.Initial();CHECK(next&&t.key.update==stale.update&&t.key.tick==stale.tick
            &&t.key.slot==stale.slot&&t.key.generation!=stale.generation);
        auto reads=t.host.reads;
        CHECK(!prior->Commit(t,capture,L::Outcome::Committed,t.Data(302,301),t.scope));
        CHECK(!prior->Returned(stale,D::Stage::NetworkStart)&&!prior->Bind(t,t.base,t.scope));
        CHECK(t.host.reads==reads&&next&&t.Delta(302,301));
        ++groups;
    }
    {
        Trial a,b;CHECK(a.Initial()&&b.Initial());
        CHECK(a.key.generation!=b.key.generation);
        ++groups;
    }
    {
        Trial t;auto old=t.link;t.Spawn();
        CHECK(!old->Bind(t,t.base,t.scope)&&!t.host.reads&&t.Initial());++groups;
    }
    {
        Trial t;CHECK(t.Initial());t.owner.Stop();auto n=t.host.reads;
        CHECK(!t.Send(302)&&!t.Begin(302)&&t.host.reads==n);++groups;
    }
    {
        I::Frame prior;std::shared_ptr<R::Link> stale;
        {Trial t;prior=t.Initial();stale=t.link;CHECK(prior);}
        CHECK(!prior&&!stale->Endpoint().generation);++groups;
    }
    {
        Trial t;auto previous=t.Initial();CHECK(previous&&t.Send(302,301));
        t.host.Put(primaryState+0xcc,UINT32_MAX);
        CHECK(!t.Begin(302,301)&&!previous); // client ignores this delta
        CHECK(t.Send(303)&&t.Begin(303)&&t.Stages(true,true)&&t.End());
        ++groups;
    }
    {
        Trial t;CHECK(t.Initial()&&t.Send(302,301));t.host.Put(primaryState+0xcc,299);
        CHECK(!t.Begin(302,301));++groups;
    }
    {
        Trial t;CHECK(t.Bind()&&t.Send()&&t.Begin()&&t.Stages());
        CHECK(!t.Publish()); // NetworkEnd alone is too early
        ++groups;
    }
    for(W a:{root,backdoor,primaryState,primaryState+8,stateTable+0x3c,handlerTable+0x5c,
        primaryState+0x68,primaryState+0x78,primaryState+0xcc,primaryState+0xd8,primaryState+0xdc,
        primaryState+0x158,sv+0x104,sv+0x108,sv+0x114,sv+0x120,participants,recipient+0x30,recipient+0x34,recipient+0xec})
    {
        Trial t;t.host.unavailable=a;CHECK(!t.Bind()&&!t.link->Endpoint().generation);
        t.host.unavailable=0;CHECK(!t.Bind());++groups;
    }
    for(auto bad:std::vector<std::pair<W,W>>{
        {root,0},{root,UINT32_MAX-3},{root,object+8},{backdoor,4},{primaryState,0},{primaryState+8,0},
        {stateTable+0x3c,engine+0x93144},{handlerTable+0x5c,engine+0x1ebcb4},
        {primaryState+0x68,4},{primaryState+0x68,6},{primaryState+0x78,0},{primaryState+0x78,UINT32_MAX},
        {primaryState+0xcc,301},{primaryState+0xd8,32},{primaryState+0xd8,1},{primaryState+0xdc,1},
        {primaryState+0x158,0},{primaryState+0x158,33},{sv+0x104,18},{sv+0x108,20},
        {sv+0x114,0},{sv+0x114,UINT32_MAX-3},{sv+0x120,0},{sv+0x120,33},
        {participants,0},{participants,UINT32_MAX-4},{recipient+0x30,1},{recipient+0x34,0},{recipient+0xec,2}})
    {
        Trial t;t.host.Put(bad.first,bad.second);
        CHECK(!t.Bind()&&!t.link->Endpoint().generation);++groups;
    }
    for(unsigned i=0;i<7;++i)
    {
        Trial t;
        switch(i){
        case 0:t.base.path=L::Path::Unknown;break;
        case 1:t.base.map=0;break;
        case 2:t.base.engine=UINT32_MAX;break;
        case 3:t.base.state=UINT32_MAX;break;
        case 4:t.base.state=object;break;
        case 5:t.scope=[](){return false;};break;
        case 6:t.scope=[]()->bool{throw 16;};break;
        }
        CHECK(!t.Bind());++groups;
    }
    for(auto bad:std::vector<std::pair<W,W>>{
        {root,object+8},{primaryState+0x78,installedCount+1},{primaryState+0x68,7},{primaryState+0x158,18},
        {primaryState+0xd8,1},{primaryState+0xdc,1},{backdoor,3},{primaryState+8,0},{stateTable+0x3c,0}})
    {
        for(bool after:{false,true})
        {
            Trial t;auto f=t.Initial();CHECK(f&&t.Send(302,301));
            if(after){CHECK(t.Begin(302,301)&&t.Stages(false));t.Accept();}
            t.host.Put(bad.first,bad.second);
            if(after)CHECK(!t.Publish());else CHECK(!t.Begin(302,301));
            CHECK(!f&&!t.link->Endpoint().generation);++groups;
        }
    }
    for(bool after:{false,true})for(unsigned i=0;i<5;++i)
    {
        Trial t;auto f=t.Initial();CHECK(f&&t.Send(302,301));
        if(after){CHECK(t.Begin(302,301)&&t.Stages(false));t.Accept();}
        switch(i){
        case 0:t.delivery.handler=primaryState;break;
        case 1:t.delivery.base.state=primaryState+8;break;
        case 2:++t.delivery.base.map;break;
        case 3:t.delivery.base.path=L::Path::Unknown;break;
        case 4:++t.delivery.base.engine;break;
        }
        if(after)CHECK(!t.Publish());else CHECK(!t.Begin(302,301));
        CHECK(!f);++groups;
    }
    for(bool after:{false,true})
    {
        Trial t;CHECK(t.Initial()&&t.Send(302,301)&&t.Begin(302,301)&&t.Stages(false));
        t.Accept();t.host.Put(primaryState+(after?0xcc:0xc4),301);
        CHECK(!t.Publish());++groups;
    }
    {
        Trial t;CHECK(t.Bind()&&t.Send());t.host.Put(primaryState+0xc4,300);
        CHECK(!t.link->Begin(t.Start(),t,t.delivery,t.Data(301,-1),t.scope).update);++groups;
    }
    {
        Trial t;CHECK(t.Initial()&&t.Send(302,301)&&t.Begin(302,301)&&t.Stages(false));
        t.host.peer.onDescribe=[&](W,P::Links&){t.host.Put(primaryState+0x78,installedCount+1);};
        CHECK(!t.End()&&!t.link->Endpoint().generation);++groups;
    }
    for(W a:{sv+0x104,sv+0x108,recipient+0xec,participants})
    {
        for(bool during:{false,true})
        {
            Trial t;auto f=t.Initial();CHECK(f);
            if(during)t.host.after=[&](W pos){if(pos==entries)t.host.Put(a,0);};
            else t.host.Put(a,0);
            CHECK(!t.Send(302,301)&&!f);++groups;
        }
    }
    {
        Trial t;CHECK(t.Bind());bool ok=false;
        t.host.unavailable=primaryState+0x68; // worker must not reborrow the client
        std::thread post([&]{ok=t.Send();});post.join();CHECK(ok);
        t.host.unavailable=sv+0x108; // receive only uses local client state
        CHECK(t.Begin()&&t.Stages()&&t.End());++groups;
    }
    {
        Trial t;CHECK(t.Bind()&&t.Send());bool ok=true;
        std::thread wrong([&]{ok=t.Begin();});wrong.join();CHECK(!ok);++groups;
    }
    for(unsigned when=0;when<4;++when)
    {
        Trial t;
        if(when>0)CHECK(t.Bind());
        if(when>1)CHECK(t.Send());
        if(when>2)CHECK(t.Begin()&&t.Stages());
        const auto before=t.host.reads;
        bool interrupted=false;
        t.host.after=[&](W){
            if(interrupted)return;
            interrupted=true;std::thread stop([&]{t.owner.Stop();});stop.join();
        };
        if(when==0)CHECK(!t.Bind());
        if(when==1)CHECK(!t.Send());
        if(when==2)CHECK(!t.Begin());
        if(when==3)CHECK(!t.End());
        CHECK(interrupted&&t.host.reads==before+1&&!t.link->Endpoint().generation);++groups;
    }
    {
        Trial t;std::shared_ptr<R::Link> next;
        t.host.after=[&](W){if(!next)next=t.owner.Start();};
        CHECK(!t.Bind()&&next&&!t.link->Endpoint().generation);
        t.link=next;t.host.after={};CHECK(t.Initial());++groups;
    }
    {
        Trial t;CHECK(t.Bind()&&t.Send());
        bool nested=false;
        t.host.after=[&](W){if(!nested){nested=true;t.Begin();}};
        CHECK(!t.Begin()&&nested&&!t.link->Endpoint().generation);++groups;
    }
    {
        Trial t;CHECK(t.Bind()&&t.Send()&&t.Begin()&&t.Stages());
        t.host.peer.onDescribe=[&](W,P::Links&){t.owner.Stop();};CHECK(!t.End());++groups;
    }
    {
        Trial t;auto f=t.Initial();CHECK(f);
        t.host.Put(primaryState+0x68,5);
        CHECK(t.Send(302,301)&&!t.Begin(302,301)&&!f);++groups;
    }
    {
        // Even the first protected read may reenter an exit query.
        Trial t;auto previous=t.Initial();CHECK(previous&&t.Send(302,301));
        bool seen=false,stale=false;
        t.host.after=[&](W){seen=true;stale=stale||bool(previous);};
        CHECK(t.Begin(302,301)&&seen&&!stale&&!previous);
        ++groups;
    }
    for(bool serverSide:{false,true})
    {
        Trial t;auto previous=t.Initial();CHECK(previous);
        if(!serverSide)CHECK(t.Send(302,301));
        unsigned before=t.host.reads;
        t.host.after=[&](W){t.link->Invalidate();};
        if(serverSide)CHECK(!t.Send(302,301));
        else CHECK(!t.Begin(302,301));
        CHECK(!previous&&t.host.reads==before+1&&t.link->Endpoint().generation);
        t.host.after={};
        CHECK(t.Send(303)&&t.Begin(303)&&t.Stages(true,true)&&t.End());
        ++groups;
    }
    {
        Trial t;auto previous=t.Initial();CHECK(previous);
        t.host.Put(primaryState+0xc4,302);
        CHECK(t.Send(302,301)&&t.Begin(302,301)&&t.Stages(false));
        t.Accept();t.host.peer.onDescribe=[&](W,P::Links&){t.link->Invalidate();};
        CHECK(!t.Publish()&&!previous);
        t.host.peer.onDescribe={};
        CHECK(t.Send(303)&&t.Begin(303)&&t.Stages(true,true)&&t.End());
        ++groups;
    }
    {
        Trial t;auto previous=t.Initial();CHECK(previous);
        auto old=t.link;
        auto packet=t.host.input;
        bool posted=true;
        t.Spawn();auto now=t.Initial();CHECK(now&&!previous);
        std::thread late([&]{posted=old->Commit(t,packet,L::Outcome::Committed,t.Data(302,301),t.scope);old->Close();});
        late.join();
        CHECK(!posted&&now&&t.Delta(302,301));++groups;
    }
    {
        Trial t;t.host.Put(recipient+0xec,6);CHECK(t.Bind()&&t.Send()&&t.Begin()&&t.Stages()&&t.End());++groups;
    }
    {
        Trial t;auto prior=t.Initial();CHECK(prior);auto former=t.link;
        t.Spawn();CHECK(!prior&&t.Initial());
        // Even captured metadata from the old binding has the same map and slot.
        t.host.input.endpoint.generation=t.key.generation-1;
        CHECK(!t.Send(302,301)&&!former->Endpoint().generation);++groups;
    }
    {
        // A fully consistent new server participant using the same slot,
        // frame, world and player still needs another binding.
        Trial t;auto old=t.Initial();CHECK(old);
        constexpr W replacement=0x62000000;
        t.host.RegionAt(replacement,0x22000);
        std::memcpy(const_cast<unsigned char*>(t.host.Ptr(replacement,0x22000)),
            t.host.Ptr(recipient,0x22000),0x22000);
        t.host.Put(participants,replacement);t.host.input.recipient=replacement;
        CHECK(!t.Send(302,301)&&!old&&!t.link->Endpoint().generation);++groups;
    }
    {
        Trial t;auto old=t.Initial();CHECK(old&&t.Send(302,301));
        constexpr W replacement=0x63000000;
        t.host.RegionAt(replacement,0x200);
        t.host.Put(primaryState+0xc4,302);
        std::memcpy(const_cast<unsigned char*>(t.host.Ptr(replacement,0x200)),
            t.host.Ptr(object,0x200),0x200);
        t.host.Put(root,replacement);t.delivery.base.state=replacement+8;t.delivery.handler=replacement+16;
        CHECK(!t.Begin(302,301)&&!old&&!t.link->Endpoint().generation);++groups;
    }
    {
        Trial t;CHECK(t.Initial()&&t.Send(302,301));auto key=t.key;
        t.host.after=[&](W a){if(a==primaryState+0xcc)t.host.Put(primaryState+0x78,installedCount+1);};
        CHECK(!t.Begin(302,301)&&!t.link->Returned(key,D::Stage::NetworkStart));++groups;
    }
    {
        Trial t;CHECK(t.Initial()&&t.Send(302,301));
        t.scope=[]()->bool{throw 37;};
        CHECK(!t.Begin(302,301)&&!t.link->Endpoint().generation);++groups;
    }
    {
        Trial t;CHECK(t.Initial());auto previous=t.link;
        t.Spawn();t.host.Put(primaryState+0x78,installedCount+1);
        CHECK(!t.Bind()&&!previous->Endpoint().generation&&!t.link->Endpoint().generation);
        ++groups;
    }
    {
        Trial t;CHECK(t.Initial());
        // A non-primary split state may also become FULL. It is never
        // admitted as the owner of this listen-server delivery.
        t.host.Put(primaryState+0xdc,1);
        CHECK(t.Send(302,301)&&!t.Begin(302,301)&&!t.link->Endpoint().generation);
        ++groups;
    }
    std::printf("Local route: %u groups passed.\n",groups);
    return 0;
}
