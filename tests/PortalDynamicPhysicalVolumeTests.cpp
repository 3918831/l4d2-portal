#define NOMINMAX
#include "fixtures/PortalCollisionPhysicsFixture.h"
#include "fixtures/PortalCollisionStudioFixture.h"
#include <cstdio>
#include <cstring>
namespace N=PortalDynamicNative;namespace D=N::D;namespace Q=N::Q;namespace G=D::G;
#define CHECK(x) do {if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
struct RootPhysical:PhysicsTest::Collider
{
    mutable unsigned roots=0;
    const BoxTest::Matrix* Root()const override{++roots;RaiseException(0xe0424264,0,0,nullptr);return nullptr;}
};
struct RootStudio:StudioTest::Collider
{
    mutable unsigned roots=0;
    const BoxTest::Matrix* Root()const override{++roots;RaiseException(0xe0424264,0,0,nullptr);return nullptr;}
};
struct Engine
{
    StudioTest::Cache* cache=nullptr;unsigned outer=0,inner=0,attributions=0,callbacks=1;Q::Ray original{},physical{};Q::Word mask=0;
    bool execute=true,exception=false,damage=false,badMask=false;std::function<void()> during;
};
static bool Hit(const Q::Trace& t){return t.fraction<1||t.startsolid||t.allsolid;}
static bool __fastcall Physical(void* self,void*,const Q::Ray& ray,Q::Word mask,BoxTest::Collider* c,void* header,Q::Trace* out)
{
    auto& e=*static_cast<Engine*>(self);++e.inner;e.physical=ray;e.mask=mask;
    if(e.exception)RaiseException(0xe0424265,0,0,nullptr);
    if(c->Model()){if(!e.cache||header!=e.cache->header)RaiseException(0xe0424266,0,0,nullptr);}
    else{auto* physics=c->Physics();auto** slots=*static_cast<void***>(physics);reinterpret_cast<void*(__thiscall*)(void*)>(slots[74])(physics);}
    c->Angles();c->Origin();*out={};out->fraction=ray.isRay?.8f:.4f;out->normal[0]=1;out->contents=1;
    out->surface=reinterpret_cast<Q::Word>("physical-volume");
    for(unsigned i=0;i<3;++i){out->start[i]=ray.start[i]+ray.offset[i];out->end[i]=out->start[i]+ray.delta[i]*out->fraction;}
    if(e.damage)const_cast<Q::Ray&>(ray).delta[0]+=1;if(e.during)e.during();return e.execute;
}
static void __fastcall Clip(void* self,void*,const Q::Ray& ray,Q::Word mask,BoxTest::Collider* c,Q::Trace* out)
{
    auto& e=*static_cast<Engine*>(self);++e.outer;e.original=ray;*out={};
    if(c->Flags()&0x100)c->Root();void* model=c->Model();Q::Word contents=1;std::uint16_t surface=0;
    if(model){std::memcpy(&contents,e.cache->bytes.data()+0x14c,4);std::memcpy(&surface,e.cache->bytes.data()+0x18c,2);}
    if(!model||(contents&mask))
    {
        if(c->Flags()&(ray.isRay?1:2))for(unsigned i=0;i<e.callbacks;++i)c->TestCollision(ray,e.badMask?mask^8:mask,*out);
        else Physical(self,nullptr,ray,mask,c,model?e.cache->header:nullptr,out);
    }
    if(Hit(*out)){++e.attributions;out->entity=reinterpret_cast<Q::Word>(c->Handle());
        if(model){out->surface=reinterpret_cast<Q::Word>("**studio**");out->contents=contents;out->surfaceProps=surface;}}
}
static N::Endpoints Calls(Engine& e){return {&e,reinterpret_cast<void*>(&BoxTest::Enumerate),reinterpret_cast<void*>(&Clip),reinterpret_cast<void*>(&Physical)};}
static Q::Ray Tiny(){auto r=BoxTest::Ray();r.isRay=1;for(unsigned i=0;i<3;++i)r.extents[i]=float(i+1)*.0002f;return r;}
static D::Hit Sentinel(){D::Hit h;h.trace.fraction=.875f;h.surfaceName="retained";return h;}
static bool Retained(const D::Hit& h){return h.trace.fraction==.875f&&h.surfaceName=="retained";}
int main()
{
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);unsigned groups=0;
    for(int flags:{0,0x100}){Engine e;N::Adapter n(Calls(e));RootPhysical c;c.flags=flags;D::Hit h;const auto ray=BoxTest::Ray();
        CHECK(n.ClipTransformedPhysical(ray,0x8000400b,&c,BoxTest::Pose(),h)&&!c.roots&&e.inner==1&&!n.Faulted());
        CHECK(!std::memcmp(&ray,&e.original,sizeof(ray))&&e.mask==0x8000400b);}++groups;
    for(int flags:{0,0x100}){StudioTest::Cache cache;Engine e;e.cache=&cache;N::Adapter n(Calls(e),cache.Calls());RootStudio c;c.flags=flags;D::Hit h;
        CHECK(n.ClipTransformedStudio(BoxTest::Ray(),0x80000009,&c,BoxTest::Pose(),h)&&!c.roots&&e.inner==1);
        CHECK(cache.refs==3&&!cache.locks&&!n.StudioReferenceHeld()&&!n.StudioLockHeld());}++groups;
    for(int flags:{0,0x100})for(unsigned rayFlag:{0u,1u}){Engine e;N::Adapter n(Calls(e));RootPhysical c;c.flags=flags;
        auto ray=Tiny();ray.isRay=static_cast<unsigned char>(rayFlag);const auto saved=ray;auto h=Sentinel();
        CHECK(!n.ClipTransformedPhysical(ray,1,&c,BoxTest::Pose(),h)&&Retained(h)&&!e.inner&&!e.outer&&!c.physicsReads&&!c.roots&&!n.Faulted());
        CHECK(!std::strcmp(n.Reason(),"remote-physical-volume-unavailable")&&!std::memcmp(&saved,&ray,sizeof(ray)));}++groups;
    for(int flags:{0,0x100})for(unsigned rayFlag:{0u,1u}){StudioTest::Cache cache;Engine e;e.cache=&cache;N::Adapter n(Calls(e),cache.Calls());RootStudio c;c.flags=flags;
        auto ray=Tiny();ray.isRay=static_cast<unsigned char>(rayFlag);auto h=Sentinel();
        CHECK(!n.ClipTransformedStudio(ray,1,&c,BoxTest::Pose(),h)&&Retained(h)&&!e.inner&&!e.outer&&!c.roots&&!n.Faulted());
        CHECK(!std::strcmp(n.Reason(),"remote-studio-volume-unavailable")&&cache.calls.empty()&&cache.refs==3&&!cache.locks);}++groups;
    {Engine e;N::Adapter n(Calls(e));RootPhysical c;auto ray=BoxTest::Ray();ray.isRay=1;auto h=Sentinel();
        CHECK(!n.ClipTransformedPhysical(ray,1,&c,BoxTest::Pose(),h)&&Retained(h)&&!e.outer&&!n.Faulted());++groups;}
    {StudioTest::Cache cache;Engine e;e.cache=&cache;N::Adapter n(Calls(e),cache.Calls());RootStudio c;auto h=Sentinel();
        CHECK(!n.ClipTransformedStudio(Tiny(),2,&c,BoxTest::Pose(),h)&&Retained(h)&&!e.outer&&cache.calls.empty());++groups;}
    for(unsigned rayFlag:{0u,1u}){Engine e;N::Adapter n(Calls(e));RootPhysical c;c.flags=0x100;auto ray=Tiny();
        for(unsigned i=0;i<3;++i)ray.extents[i]=0;ray.isRay=static_cast<unsigned char>(rayFlag);D::Hit h;
        CHECK(n.ClipTransformedPhysical(ray,1,&c,BoxTest::Pose(),h)&&e.physical.isRay==rayFlag&&h.trace.fraction==(rayFlag?.8f:.4f)&&!c.roots);}++groups;
    {Engine e;N::Adapter n(Calls(e));RootPhysical c;c.flags=0x100;auto ray=Tiny();ray.isRay=0;ray.extents[0]=.002f;D::Hit h;
        CHECK(n.ClipTransformedPhysical(ray,1,&c,BoxTest::Pose(),h)&&h.trace.fraction==.4f&&e.inner==1);++groups;}
    {Engine e;N::Adapter n(Calls(e));RootPhysical c;c.flags=0x100;c.body.exception=true;auto h=Sentinel();
        CHECK(!n.ClipTransformedPhysical(BoxTest::Ray(),1,&c,BoxTest::Pose(),h)&&n.Faulted()&&Retained(h)&&!e.outer);++groups;}
    {Engine e;e.exception=true;N::Adapter n(Calls(e));RootPhysical c;c.flags=0x100;auto h=Sentinel();
        CHECK(!n.ClipTransformedPhysical(BoxTest::Ray(),1,&c,BoxTest::Pose(),h)&&n.Faulted()&&Retained(h)&&!e.attributions);++groups;}
    {StudioTest::Cache cache;Engine e;e.cache=&cache;e.exception=true;N::Adapter n(Calls(e),cache.Calls());RootStudio c;c.flags=0x100;auto h=Sentinel();
        CHECK(!n.ClipTransformedStudio(BoxTest::Ray(),1,&c,BoxTest::Pose(),h)&&n.Faulted()&&Retained(h)&&!e.attributions
            &&n.StudioReferenceHeld()&&n.StudioLockHeld()&&n.StudioOwnershipUncertain());++groups;}
    {Engine e;N::Adapter n(Calls(e));RootPhysical c;c.flags=0x100;auto h=Sentinel();e.during=[&]{c.flags=0;};
        CHECK(!n.ClipTransformedPhysical(BoxTest::Ray(),1,&c,BoxTest::Pose(),h)&&Retained(h)&&!n.Faulted()&&e.inner==1);++groups;}
    std::printf("PortalDynamicPhysicalVolume: %u behavior groups passed.\n",groups);
}
