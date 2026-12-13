#define NOMINMAX
#include "fixtures/PortalCollisionPhysicsFixture.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <thread>
namespace N=PortalDynamicNative;namespace D=N::D;namespace Q=N::Q;namespace G=D::G;
struct Engine
{
    unsigned calls=0;Q::Ray ray{};Q::Word mask=0;void* shape=nullptr;void* handle=nullptr;
    Q::Vec origin{},angles{};bool consume=true,miss=false,exception=false;
    std::function<void()> during;
};
static char surface[]="physical-surface";
static void __fastcall Clip(void* object,void*,const Q::Ray& ray,Q::Word mask,BoxTest::Collider* collider,Q::Trace* out)
{
    auto& e=*static_cast<Engine*>(object);++e.calls;e.ray=ray;e.mask=mask;
    if(e.exception)RaiseException(0xe0425052,0,0,nullptr);
    assert(collider->Solid()==6&&!collider->Model()&&!(collider->Flags()&0x103));
    e.handle=collider->Handle();
    if(e.consume)
    {
        auto* physics=collider->Physics();assert(physics);auto** slots=*static_cast<void***>(physics);
        e.shape=reinterpret_cast<void*(__thiscall*)(void*)>(slots[74])(physics);
        e.angles=collider->Angles();e.origin=collider->Origin();
    }
    *out={};out->fraction=e.miss?1.0f:.25f;out->contents=1;
    out->surface=reinterpret_cast<Q::Word>(surface);out->surfaceProps=17;out->surfaceFlags=9;
    out->entity=reinterpret_cast<Q::Word>(e.handle);if(e.during)e.during();
}
static N::Adapter Adapter(Engine& e)
{return N::Adapter({&e,reinterpret_cast<void*>(&BoxTest::Enumerate),reinterpret_cast<void*>(&Clip)});}
static D::Hit Sentinel(){D::Hit h;h.trace.fraction=.875f;h.surfaceName="retained";return h;}
static void Retained(const D::Hit& h){assert(h.trace.fraction==.875f&&h.surfaceName=="retained");}
static G::V V(Q::Vec v){return {v.x,v.y,v.z};}
static void PoseMatches(const Engine& e,const PhysicsTest::Collider& source,const G::Pose& link)
{
    for(G::V point:std::array<G::V,4>{{{0,0,0},{1,0,0},{0,1,0},{0,0,1}}})
    {
        const auto local=G::Add(G::Apply(G::Rotation(V(source.angles)),point),V(source.origin));
        const auto expected=G::Add(G::Apply(link.rotation,local),link.origin);
        const auto observed=G::Add(G::Apply(G::Rotation(V(e.angles)),point),V(e.origin));
        assert(G::Dot(G::Add(expected,G::Scale(observed,-1)),G::Add(expected,G::Scale(observed,-1)))<1e-7);
    }
}
int main()
{
    unsigned groups=0;const auto ray=BoxTest::Ray();const auto pose=BoxTest::Pose({27,-35,61});
    {
        Engine e;auto n=Adapter(e);PhysicsTest::Collider c;auto out=Sentinel();
        assert(n.ClipTransformedPhysical(ray,0x8000400b,&c,pose,out));
        assert(e.calls==1&&e.mask==0x8000400b&&!std::memcmp(&e.ray,&ray,sizeof(ray)));
        assert(e.shape==c.body.shape&&e.handle==c.handle&&c.physicsReads==2&&c.body.reads==2);
        assert(out.trace.fraction==.25f&&out.trace.entity==reinterpret_cast<Q::Word>(c.handle));
        assert(out.surfaceName==surface&&!out.trace.surface&&out.trace.surfaceProps==17&&out.trace.surfaceFlags==9);
        assert(!std::strcmp(n.Reason(),"complete-transformed-physical"));PoseMatches(e,c,pose);++groups;
    }
    {Engine e;e.miss=true;auto n=Adapter(e);PhysicsTest::Collider c;auto out=Sentinel();
     assert(n.ClipTransformedPhysical(ray,1,&c,pose,out)&&out.trace.fraction==1);++groups;}
    {Engine e;e.consume=false;auto n=Adapter(e);PhysicsTest::Collider c;auto out=Sentinel();
     assert(!n.ClipTransformedPhysical(ray,1,&c,pose,out)&&!n.Faulted());Retained(out);++groups;}
    {
        for(int mode=0;mode<3;++mode){Engine e;auto n=Adapter(e);PhysicsTest::Collider c;auto out=Sentinel();
            if(mode==0)c.physics=nullptr;if(mode==1)c.body.shape=nullptr;if(mode==2)c.body.slots[74]=nullptr;
            assert(!n.ClipTransformedPhysical(ray,1,&c,pose,out)&&!n.Faulted()&&!e.calls);Retained(out);}++groups;
    }
    {Engine e;auto n=Adapter(e);PhysicsTest::Collider c;c.model=reinterpret_cast<void*>(1);auto out=Sentinel();
     assert(!n.ClipTransformedPhysical(ray,1,&c,pose,out)&&!n.Faulted()&&!e.calls&&!c.physicsReads);Retained(out);++groups;}
    {
        for(unsigned flags:{1u,2u}){Engine e;auto n=Adapter(e);PhysicsTest::Collider c;c.flags=flags;auto out=Sentinel();
            assert(!n.ClipTransformedPhysical(ray,1,&c,pose,out)&&!e.calls&&!n.Faulted());Retained(out);}++groups;
    }
    {Engine e;auto n=Adapter(e);PhysicsTest::Collider c;auto out=Sentinel();
     assert(!n.ClipTransformedPhysical(ray,0x40000000,&c,pose,out)&&!e.calls);Retained(out);++groups;}
    {
        for(int mode=0;mode<4;++mode){Engine e;auto n=Adapter(e);PhysicsTest::Collider c;auto out=Sentinel();auto r=ray;auto p=pose;
            if(mode==0)r.axis=1;if(mode==1)r.extents[0]=-1;if(mode==2)p.rotation.row[0].x=2;
            if(mode==3)c.angles.x=std::numeric_limits<float>::quiet_NaN();
            assert(!n.ClipTransformedPhysical(r,1,&c,p,out)&&!e.calls&&!n.Faulted());Retained(out);}++groups;
    }
    {
        for(int mode=0;mode<3;++mode){Engine e;auto n=Adapter(e);PhysicsTest::Collider c;auto out=Sentinel();
            if(mode==0)c.physics=reinterpret_cast<void*>(1);if(mode==1)c.body.view.table=reinterpret_cast<void**>(1);if(mode==2)c.badAnglesReference=true;
            assert(!n.ClipTransformedPhysical(ray,1,&c,pose,out)&&!e.calls&&!n.Faulted());Retained(out);}++groups;
    }
    {
        for(int mode=0;mode<3;++mode){Engine e;auto n=Adapter(e);PhysicsTest::Collider c;auto out=Sentinel();
            if(mode==0)c.physicsException=true;if(mode==1)c.body.exception=true;if(mode==2)c.angleException=true;
            assert(!n.ClipTransformedPhysical(ray,1,&c,pose,out)&&n.Faulted()&&!e.calls);Retained(out);
            assert(!n.ClipTransformedPhysical(ray,1,&c,pose,out)&&!n.Bind(&e,1,N::P::Domain::Server));}++groups;
    }
    {
        for(int mode=0;mode<6;++mode){Engine e;auto n=Adapter(e);PhysicsTest::Collider c;auto out=Sentinel();PhysicsTest::Body other;
            e.during=[&]{if(mode==0)c.physics=&other.view;if(mode==1)c.body.shape=reinterpret_cast<void*>(0x98765432);
                if(mode==2)c.angles.z+=1;if(mode==3)c.origin.x+=1;if(mode==4)c.flags=4;if(mode==5)c.solid=2;};
            assert(!n.ClipTransformedPhysical(ray,1,&c,pose,out)&&e.calls==1&&!n.Faulted());Retained(out);}++groups;
    }
    {
        Engine e;auto n=Adapter(e);PhysicsTest::Collider c;auto out=Sentinel();auto different=c.body.slots;
        e.during=[&]{c.body.view.table=different.data();};
        assert(!n.ClipTransformedPhysical(ray,1,&c,pose,out)&&!n.Faulted());Retained(out);++groups;
    }
    {Engine e;e.exception=true;auto n=Adapter(e);PhysicsTest::Collider c;auto out=Sentinel();
     assert(!n.ClipTransformedPhysical(ray,1,&c,pose,out)&&n.Faulted());Retained(out);++groups;}
    {
        Engine e;auto n=Adapter(e);PhysicsTest::Collider c;auto out=Sentinel();bool rebound=true;
        c.body.during=[&]{rebound=n.Bind(&e,1,N::P::Domain::Server);};
        assert(n.ClipTransformedPhysical(ray,1,&c,pose,out)&&!rebound);++groups;
    }
    {Engine e;auto n=Adapter(e);PhysicsTest::Collider c;auto out=Sentinel();bool result=true;
     std::thread wrong([&]{result=n.ClipTransformedPhysical(ray,1,&c,pose,out);});wrong.join();
     assert(!result&&!e.calls&&!c.getters);Retained(out);++groups;}
    {Engine e;auto n=Adapter(e);PhysicsTest::Collider c;auto out=Sentinel();
     assert(n.ClipTransformed(ray,1,&c,pose,out)&&e.calls==1);++groups;}
    {Engine e;auto n=Adapter(e);PhysicsTest::Collider c;c.solid=4;auto out=Sentinel();
     assert(!n.ClipTransformed(ray,1,&c,pose,out)&&!e.calls&&!n.Faulted());Retained(out);++groups;}
    std::printf("PortalDynamicPhysics: %u behavior groups passed.\n",groups);
}
