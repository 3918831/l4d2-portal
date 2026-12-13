#define NOMINMAX
#include "fixtures/PortalCollisionStudioFixture.h"
#include <cstdio>
#include <thread>
namespace N=PortalDynamicNative;namespace D=N::D;namespace Q=N::Q;namespace G=D::G;
struct Engine
{
    StudioTest::Cache* cache=nullptr;unsigned calls=0,geometry=1;bool badMetadata=false,exception=false,unexpected=false;
    Q::Word mask=0;Q::Ray ray{};void* model=nullptr;std::function<void()> during;
};
static bool Hit(const Q::Trace& t){return t.fraction<1||t.startsolid||t.allsolid;}
static void __fastcall Clip(void* object,void*,const Q::Ray& ray,Q::Word mask,BoxTest::Collider* c,Q::Trace* out)
{
    auto& e=*static_cast<Engine*>(object);++e.calls;e.mask=mask;e.ray=ray;e.model=c->Model();
    assert(e.cache&&e.cache->refs==4&&e.cache->locks==1&&e.model);
    if(e.exception)RaiseException(0xe0424d42,0,0,nullptr);
    Q::Word contents=0;std::uint16_t surface=0;std::memcpy(&contents,e.cache->bytes.data()+0x14c,4);
    std::memcpy(&surface,e.cache->bytes.data()+0x18c,2);*out={};out->fraction=1;
    if(contents&mask){for(unsigned i=0;i<e.geometry;++i)c->TestCollision(ray,mask,*out);
        if(e.unexpected)c->Physics();if(Hit(*out)){out->entity=reinterpret_cast<Q::Word>(c->Handle());out->contents=contents;
            out->surface=reinterpret_cast<Q::Word>("**studio**");out->surfaceProps=surface;}}
    if(e.badMetadata)out->surfaceProps^=1;if(e.during)e.during();
}
struct RootStudio:StudioTest::Collider
{
    BoxTest::Matrix root{};bool rootFault=false;mutable unsigned roots=0;
    RootStudio(){for(unsigned i=0;i<3;++i)root.rows[i][i]=1;}
    const BoxTest::Matrix* Root()const override {++roots;if(rootFault)RaiseException(0xe0424263,0,0,nullptr);return &root;}
};
struct Test
{
    StudioTest::Cache cache;Engine engine{&cache};RootStudio collider;
    N::Adapter adapter{{&engine,reinterpret_cast<void*>(&BoxTest::Enumerate),reinterpret_cast<void*>(&Clip)},cache.Calls()};
    Q::Ray ray{};G::Pose pose=BoxTest::Pose({27,-35,61});D::Hit out;
    Test(int solid=2)
    {
        collider.solid=solid;collider.low={-5,2,-3};collider.high={9,31,12};
        G::V center{2,16.5,4.5};if(solid==3)center=G::Apply(G::Rotation({collider.angles.x,collider.angles.y,collider.angles.z}),center);
        center=G::Add(G::Apply(pose.rotation,G::Add(center,{collider.origin.x,collider.origin.y,collider.origin.z})),pose.origin);
        ray.start[0]=float(center.x-128);ray.start[1]=float(center.y);ray.start[2]=float(center.z);ray.delta[0]=256;
        ray.extents[0]=16;ray.extents[1]=13;ray.extents[2]=36;ray.swept=1;out.trace.fraction=.875f;out.surfaceName="retained";
    }
    bool Run(Q::Word mask=0x80000009){return adapter.ClipTransformedBox(ray,mask,&collider,pose,out);}
    void Retained(){assert(out.trace.fraction==.875f&&out.surfaceName=="retained");}
    void Released(){assert(cache.refs==3&&!cache.locks&&!adapter.StudioReferenceHeld()&&!adapter.StudioLockHeld());}
};
int main()
{
    unsigned groups=0;
    {for(int solid:{2,3}){Test t(solid);assert(t.Run()&&Hit(t.out.trace));t.Released();
        assert(t.out.trace.contents==0x80000009&&t.out.trace.surfaceProps==0xffff&&t.out.surfaceName=="**studio**");
        assert(!t.out.trace.surface&&!t.out.trace.surfaceFlags&&t.engine.model==t.collider.model&&t.engine.mask==0x80000009);
        assert(!std::memcmp(&t.engine.ray,&t.ray,sizeof(t.ray))&&t.collider.angleReads==unsigned(solid==3?3:0));}++groups;}
    {for(int solid:{2,3}){Test t(solid);t.ray.start[2]+=1000;assert(t.Run()&&!Hit(t.out.trace));t.Released();}++groups;}
    {Test t;assert(t.Run(2)&&!Hit(t.out.trace)&&t.engine.calls==1);t.Released();++groups;}
    {for(unsigned calls:{0u,2u}){Test t;t.engine.geometry=calls;assert(!t.Run()&&!t.adapter.Faulted());t.Retained();t.Released();}++groups;}
    {Test t;t.engine.badMetadata=true;assert(!t.Run()&&!t.adapter.Faulted());t.Retained();t.Released();++groups;}
    {Test t;t.engine.unexpected=true;assert(!t.Run()&&!t.adapter.Faulted());t.Retained();t.Released();++groups;}
    {for(char phase:std::string("hd")){Test t;t.cache.during=[&](char step){if(step==phase)t.collider.low.x+=1;};
        assert(!t.Run()&&!t.adapter.Faulted()&&t.engine.calls==unsigned(phase=='d'));t.Retained();t.Released();}++groups;}
    {for(int mode=0;mode<4;++mode){Test t(3);t.engine.during=[&]{if(mode==0)t.collider.Set(3,18);if(mode==1)t.collider.angles.x+=1;
        if(mode==2)t.collider.high.z+=1;if(mode==3)t.collider.model=nullptr;};assert(!t.Run()&&!t.adapter.Faulted());t.Retained();t.Released();}++groups;}
    {Test t;t.cache.header=nullptr;assert(!t.Run()&&!t.engine.calls&&!t.adapter.Faulted());t.Retained();t.Released();++groups;}
    {Test t;t.cache.refs=32767;assert(!t.Run()&&!t.engine.calls&&!t.adapter.Faulted()&&t.cache.refs==32767&&!t.cache.locks);t.Retained();++groups;}
    {Test t;t.collider.Set(3,0xffff);assert(!t.Run()&&!t.engine.calls&&t.cache.calls.empty());t.Retained();++groups;}
    {Test t;t.engine.exception=true;assert(!t.Run()&&t.adapter.Faulted()&&t.adapter.StudioReferenceHeld()&&t.adapter.StudioLockHeld()
        &&t.adapter.StudioOwnershipUncertain());t.Retained();assert(!t.Run()&&t.engine.calls==1);++groups;}
    {Test t;t.cache.fail='e';assert(!t.Run()&&t.adapter.Faulted()&&t.adapter.StudioReferenceHeld()&&t.adapter.StudioLockHeld());t.Retained();++groups;}
    {Test t;t.cache.during=[&](char step){if(step=='h')t.collider.angleException=true;};t.collider.solid=3;
        assert(!t.Run()&&t.adapter.Faulted()&&!t.engine.calls&&t.adapter.StudioReferenceHeld()&&t.adapter.StudioLockHeld());t.Retained();++groups;}
    {Test t;t.engine.during=[&]{t.cache.Metadata(7,3);};assert(!t.Run()&&!t.adapter.Faulted());t.Retained();t.Released();++groups;}
    {Test t;std::thread other([&]{assert(!t.Run());});other.join();assert(t.cache.calls.empty()&&!t.engine.calls);++groups;}
    {Test t;assert(!t.Run(0x40000000)&&t.cache.calls.empty()&&!t.engine.calls);t.Retained();++groups;}
    {Test t;t.collider.flags=0x100;assert(t.Run()&&t.out.rootBox&&Hit(t.out.trace)&&t.collider.roots==3);t.Released();++groups;}
    {Test t;t.collider.flags=0x100;assert(t.Run(2)&&!Hit(t.out.trace)&&t.out.rootBox);t.Released();++groups;}
    {for(char phase:std::string("hd")){Test t;t.collider.flags=0x100;t.cache.during=[&](char step){if(step==phase)t.collider.root.rows[0][3]+=1;};
        assert(!t.Run()&&!t.adapter.Faulted()&&t.engine.calls==unsigned(phase=='d'));t.Retained();t.Released();}++groups;}
    {Test t;t.collider.flags=0x100;t.cache.during=[&](char step){if(step=='h')t.collider.rootFault=true;};
        assert(!t.Run()&&t.adapter.Faulted()&&!t.engine.calls&&t.adapter.StudioReferenceHeld()&&t.adapter.StudioLockHeld());t.Retained();++groups;}
    std::printf("PortalDynamicModelBox: %u behavior groups passed.\n",groups);
}
