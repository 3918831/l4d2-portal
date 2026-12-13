#define NOMINMAX
#include "fixtures/PortalCollisionStudioFixture.h"
#include <cstdio>
#include <thread>
namespace N=PortalDynamicNative;namespace D=N::D;namespace Q=N::Q;namespace G=D::G;
struct Engine
{
    StudioTest::Cache* cache=nullptr;unsigned calls=0,consume=1;bool miss=false,fault=false,badMetadata=false,unexpected=false;
    Q::Ray ray{};Q::Word mask=0;void* model=nullptr;Q::Vec origin{},angles{};std::function<void()> during;
};
static void __fastcall Clip(void* object,void*,const Q::Ray& ray,Q::Word mask,BoxTest::Collider* c,Q::Trace* out)
{
    auto& e=*static_cast<Engine*>(object);++e.calls;e.ray=ray;e.mask=mask;
    assert(e.cache&&e.cache->refs==4&&e.cache->locks==1);e.model=c->Model();assert(e.model);
    if(e.fault)RaiseException(0xe0425351,0,0,nullptr);
    Q::Word contents=0;std::uint16_t surface=0;std::memcpy(&contents,e.cache->bytes.data()+0x14c,4);
    std::memcpy(&surface,e.cache->bytes.data()+0x18c,2);*out={};out->fraction=1;
    if(contents&mask)
    {
        assert(c->Solid()==6&&!(c->Flags()&0x103));
        for(unsigned i=0;i<e.consume;++i){e.angles=c->Angles();e.origin=c->Origin();}
        if(e.unexpected)c->Physics();
        if(!e.miss){out->fraction=.25f;out->entity=reinterpret_cast<Q::Word>(c->Handle());out->contents=contents;
            out->surfaceProps=surface;out->surface=reinterpret_cast<Q::Word>("**studio**");}
        if(e.badMetadata)out->contents^=1;
    }
    if(e.during)e.during();
}
static D::Hit Sentinel(){D::Hit h;h.trace.fraction=.875f;h.surfaceName="retained";return h;}
static void Retained(const D::Hit& h){assert(h.trace.fraction==.875f&&h.surfaceName=="retained");}
struct Test
{
    StudioTest::Cache cache;Engine engine{&cache};StudioTest::Collider collider;
    N::Adapter adapter{{&engine,reinterpret_cast<void*>(&BoxTest::Enumerate),reinterpret_cast<void*>(&Clip)},cache.Calls()};
    Q::Ray ray=BoxTest::Ray();G::Pose pose=BoxTest::Pose({27,-35,61});D::Hit out=Sentinel();
    bool Run(Q::Word mask=0x80000009){return adapter.ClipTransformedStudio(ray,mask,&collider,pose,out);}
};
int main()
{
    unsigned groups=0;
    for(const auto& prefix:{"r","ra","rab","rabh"})
    {
        Test t;t.ray.isRay=1;
        t.ray.extents[0]=t.ray.extents[1]=t.ray.extents[2]=.0002f;
        bool live=true,queried=false;
        t.cache.during=[&](char){if(t.cache.calls==prefix)live=false;};
        N::StudioValues guarded;
        guarded.legacyCurrent=[&]{return live;};
        guarded.query=[&](std::uint16_t,const G::Pose&,const Q::Ray&,Q::Word,PortalStudioGeometry::Hit&){queried=true;return false;};
        const bool result=t.adapter.ClipTransformedStudio(t.ray,1,&t.collider,t.pose,t.out,guarded);
        const auto count=std::strlen(prefix);
        const char* expected=count==1?"r":count==2?"rard":count==3?"raberd":"rabherd";
        assert(!result&&!live&&!queried&&!t.engine.calls&&t.cache.calls==expected);
        assert(t.cache.refs==3&&!t.cache.locks&&!t.adapter.Faulted());Retained(t.out);++groups;
    }
    {Test t;assert(t.Run()&&t.engine.calls==1&&!t.adapter.Faulted());
     assert(t.engine.model==t.collider.model&&t.engine.mask==0x80000009&&!std::memcmp(&t.engine.ray,&t.ray,sizeof(t.ray)));
     assert(t.out.surfaceName=="**studio**"&&t.out.trace.surfaceProps==0xffff&&t.out.trace.contents==0x80000009&&!t.out.trace.surface);
     assert(t.cache.refs==3&&!t.cache.locks&&t.collider.angleReads==3);
     for(G::V p:std::array<G::V,4>{{{0,0,0},{1,0,0},{0,1,0},{0,0,1}}}){
         const auto local=G::Add(G::Apply(G::Rotation({t.collider.angles.x,t.collider.angles.y,t.collider.angles.z}),p),{t.collider.origin.x,t.collider.origin.y,t.collider.origin.z});
         const auto expected=G::Add(G::Apply(t.pose.rotation,local),t.pose.origin);
         const auto actual=G::Add(G::Apply(G::Rotation({t.engine.angles.x,t.engine.angles.y,t.engine.angles.z}),p),{t.engine.origin.x,t.engine.origin.y,t.engine.origin.z});
         const auto delta=G::Add(expected,G::Scale(actual,-1));assert(G::Dot(delta,delta)<1e-7);}++groups;}
    {Test t;t.engine.miss=true;assert(t.Run()&&t.out.trace.fraction==1);++groups;}
    {Test t;assert(t.Run(2)&&t.out.trace.fraction==1&&t.engine.calls==1&&t.cache.refs==3&&!t.cache.locks);++groups;}
    {Test t;t.engine.consume=2;assert(t.Run()&&t.out.trace.fraction==.25f);++groups;}
    {for(unsigned count:{0u,3u}){Test t;t.engine.consume=count;assert(!t.Run()&&!t.adapter.Faulted()&&t.cache.refs==3&&!t.cache.locks);Retained(t.out);}++groups;}
    {Test t;t.engine.unexpected=true;assert(!t.Run()&&!t.adapter.Faulted());Retained(t.out);++groups;}
    {Test t;t.engine.badMetadata=true;assert(!t.Run()&&!t.adapter.Faulted());Retained(t.out);++groups;}
    {for(unsigned flags:{1u,2u}){Test t;t.collider.flags=flags;assert(!t.Run()&&!t.engine.calls&&t.cache.calls.empty());Retained(t.out);}++groups;}
    {Test t;t.collider.flags=0x100;assert(t.Run()&&t.engine.calls==1&&t.cache.refs==3&&!t.cache.locks);++groups;}
    {Test t;assert(!t.Run(0x40000000)&&t.cache.calls.empty()&&!t.engine.calls);++groups;}
    {for(int type:{0,1,2}){Test t;t.collider.Set(type,17);assert(!t.Run()&&t.cache.calls.empty()&&!t.engine.calls);Retained(t.out);}++groups;}
    {Test t;t.collider.Set(3,0xffff);assert(!t.Run()&&t.cache.calls.empty()&&!t.engine.calls);++groups;}
    {Test t;t.collider.model=nullptr;assert(!t.Run()&&t.cache.calls.empty()&&!t.engine.calls);++groups;}
    {for(int mode=0;mode<4;++mode){Test t;t.engine.during=[&]{if(mode==0)t.collider.origin.x+=1;if(mode==1)t.collider.Set(3,18);
        if(mode==2)t.collider.flags|=1;if(mode==3)t.collider.handle=reinterpret_cast<void*>(0x23450000);};
        assert(!t.Run()&&!t.adapter.Faulted()&&t.cache.refs==3&&!t.cache.locks);Retained(t.out);}++groups;}
    {Test t;t.engine.during=[&]{t.cache.Metadata(7,4);};assert(!t.Run()&&!t.adapter.Faulted()&&t.cache.refs==3&&!t.cache.locks);Retained(t.out);++groups;}
    {Test t;t.engine.fault=true;assert(!t.Run()&&t.adapter.Faulted()&&t.cache.refs==4&&t.cache.locks==1);Retained(t.out);
     assert(!t.Run()&&t.engine.calls==1);++groups;}
    {Test t;t.collider.angleException=true;assert(!t.Run()&&t.adapter.Faulted()&&!t.engine.calls&&t.cache.calls.empty());++groups;}
    {Test t;t.cache.fail='e';assert(!t.Run()&&t.adapter.Faulted());Retained(t.out);++groups;}
    {Test t;t.cache.header=nullptr;assert(!t.Run()&&!t.adapter.Faulted()&&!t.engine.calls&&t.cache.refs==3&&!t.cache.locks);++groups;}
    {Test t;std::thread thread([&]{assert(!t.Run());});thread.join();assert(t.cache.calls.empty()&&!t.engine.calls);++groups;}
    {Test t;assert(t.adapter.ClipTransformed(t.ray,0x80000009,&t.collider,t.pose,t.out)&&t.out.trace.fraction==.25f);++groups;}
    {Test t;t.cache.during=[&](char step){if(step=='h')t.collider.origin.x+=1;};
     assert(!t.Run()&&!t.engine.calls&&!t.adapter.Faulted()&&t.cache.refs==3&&!t.cache.locks);Retained(t.out);++groups;}
    {Test t;t.cache.during=[&](char step){if(step=='d')t.collider.origin.x+=1;};
     assert(!t.Run()&&t.engine.calls==1&&!t.adapter.Faulted()&&t.cache.refs==3&&!t.cache.locks);Retained(t.out);++groups;}
    std::printf("PortalDynamicStudio: %u behavior groups passed.\n",groups);
}
