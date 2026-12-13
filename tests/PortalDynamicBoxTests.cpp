#include "fixtures/PortalCollisionBoxFixture.h"
#include "fixtures/PortalCollisionStudioFixture.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <thread>
using namespace BoxTest;
struct Engine
{
    unsigned calls=0;Q::Ray ray;Q::Word mask=0;Q::Vec low{},high{},origin{},angles{};
    int solid=0,flags=0;void* model=nullptr;void* handle=nullptr;
    bool unexpected=false,damage=false;std::function<void()> during;
};
static void __fastcall Clip(void* self,void*,const Q::Ray& ray,Q::Word mask,void* object,Q::Trace* out)
{
    auto& e=*static_cast<Engine*>(self);auto& c=*static_cast<Collider*>(object);
    ++e.calls;e.ray=ray;e.mask=mask;e.low=c.Mins();e.high=c.Maxs();e.origin=c.Origin();e.angles=c.Angles();
    e.model=c.Model();e.handle=c.Handle();e.solid=c.Solid();e.flags=c.Flags();
    if(e.unexpected)c.ModelIndex();if(e.during)e.during();
    *out={};out->fraction=.5f;out->normal[2]=1;out->entity=reinterpret_cast<Q::Word>(e.handle);
    out->contents=0x02000000;out->surface=reinterpret_cast<Q::Word>(e.model?"studio-material":"box-material");out->surfaceProps=19;
    for(unsigned i=0;i<3;++i){out->start[i]=ray.start[i]+ray.offset[i];out->end[i]=out->start[i]+ray.delta[i]*.5f;}
    if(e.damage)const_cast<Q::Ray&>(ray).delta[0]=1234;
}
static N::Endpoints Calls(Engine& e){return {&e,reinterpret_cast<void*>(&Enumerate),reinterpret_cast<void*>(&Clip)};}
static G::V V(Q::Vec v){return {v.x,v.y,v.z};}
static void Corners(const Collider& source,const G::Pose& pose,const Engine& observed)
{
    const auto rotation=G::Rotation(V(observed.angles));
    const float* a=&source.low.x;const float* b=&source.high.x;const float* low=&observed.low.x;const float* high=&observed.high.x;
    for(unsigned bits=0;bits<8;++bits)
    {
        G::V before,after;for(unsigned i=0;i<3;++i){before[i]=(bits&(1u<<i))?b[i]:a[i];after[i]=(bits&(1u<<i))?high[i]:low[i];}
        if(source.solid==3)before=G::Apply(G::Rotation(V(source.angles)),before);
        before=G::Add(G::Apply(pose.rotation,G::Add(before,V(source.origin))),pose.origin);
        after=G::Add(G::Apply(rotation,after),V(observed.origin));
        for(unsigned i=0;i<3;++i)assert(std::fabs(before[i]-after[i])<.0001);
    }
}
int main()
{
    unsigned groups=0;
    for(auto angles:{G::V{0,0,0},G::V{0,90,0},G::V{90,0,0},G::V{0,0,90},G::V{31,77,-23}})
    {Engine e;N::Adapter n(Calls(e));Collider c;D::Hit hit;const auto ray=Ray();const auto pose=Pose(angles);
     assert(n.ClipTransformedBox(ray,0x8000400b,&c,pose,hit));
     assert(e.solid==3&&e.handle==c.handle&&e.flags==(c.flags|3)&&e.calls==1&&c.angleReads==0);
     assert(e.mask==0x8000400b&&!std::memcmp(&ray,&e.ray,sizeof(ray))&&hit.trace.surface==0&&hit.surfaceName=="box-material");
     assert(e.low.z==-36&&e.high.z==36&&c.low.z==0&&c.high.z==72);Corners(c,pose,e);}++groups;
    // Model-backed boxes now require a bound cache. The former metadata-only
    // stub is superseded by ModelBoxTests plus the real engine metadata replay.
    {Engine e;N::Adapter n(Calls(e));StudioTest::Collider c;c.solid=2;c.flags=0x10;D::Hit hit;hit.trace.entity=123;
     assert(!n.ClipTransformedBox(Ray(),1,&c,Pose(),hit)&&!e.calls&&!n.Faulted()&&hit.trace.entity==123);}++groups;
    {Engine e;N::Adapter n(Calls(e));Collider c;c.low={-3,2,5};c.high={21,40,65};D::Hit hit;
     assert(n.ClipTransformedBox(Ray(),1,&c,Pose({29,18,67}),hit));Corners(c,Pose({29,18,67}),e);}++groups;
    for(int solid:{0,1,4,5,6,7})
    {Engine e;N::Adapter n(Calls(e));Collider c;c.solid=solid;D::Hit hit;hit.trace.entity=123;
     assert(!n.ClipTransformedBox(Ray(),1,&c,Pose(),hit)&&e.calls==0&&!n.Faulted()&&hit.trace.entity==123);}++groups;
    // Root matrices have their own source/ABI-backed suite.
    for(int flags:{1,2})
    {Engine e;N::Adapter n(Calls(e));Collider c;c.flags=flags;D::Hit hit;
     assert(!n.ClipTransformedBox(Ray(),1,&c,Pose(),hit)&&e.calls==0&&!n.Faulted());}++groups;
    for(Q::Word type:{0u,1u,2u,4u})
    {Engine e;N::Adapter n(Calls(e));Collider c;std::array<Q::Word,69> model{};model[68]=type;c.model=model.data();D::Hit hit;
     assert(!n.ClipTransformedBox(Ray(),1,&c,Pose(),hit)&&e.calls==0&&!n.Faulted());}++groups;
    {Engine e;N::Adapter n(Calls(e));Collider c;D::Hit hit;
     assert(!n.ClipTransformedBox(Ray(),0x40000000,&c,Pose(),hit)&&e.calls==0&&c.getters==0);}++groups;
    {Engine e;N::Adapter n(Calls(e));Collider c;c.badReference=true;D::Hit hit;
     assert(!n.ClipTransformedBox(Ray(),1,&c,Pose(),hit)&&!n.Faulted()&&e.calls==0);}++groups;
    {Engine e;N::Adapter n(Calls(e));Collider c;c.exception=true;D::Hit hit;hit.trace.entity=123;
     assert(!n.ClipTransformedBox(Ray(),1,&c,Pose(),hit)&&n.Faulted()&&hit.trace.entity==123);
     c.exception=false;assert(!n.ClipTransformedBox(Ray(),1,&c,Pose(),hit)&&e.calls==0);}++groups;
    {Engine e;N::Adapter n(Calls(e));Collider c;e.damage=true;D::Hit hit;hit.trace.entity=123;const auto ray=Ray();
     assert(!n.ClipTransformedBox(ray,1,&c,Pose(),hit)&&n.Faulted()&&hit.trace.entity==123&&ray.delta[0]==-16);}++groups;
    {Engine e;N::Adapter n(Calls(e));Collider c;e.unexpected=true;D::Hit hit;hit.trace.entity=123;
     assert(!n.ClipTransformedBox(Ray(),1,&c,Pose(),hit)&&!n.Faulted()&&hit.trace.entity==123);}++groups;
    {Engine e;N::Adapter n(Calls(e));Collider c;e.during=[&]{c.origin.x+=1;};D::Hit hit;hit.trace.entity=123;
     assert(!n.ClipTransformedBox(Ray(),1,&c,Pose(),hit)&&!n.Faulted()&&hit.trace.entity==123);}++groups;
    {Engine e;N::Adapter n(Calls(e));Collider c;void** original=*reinterpret_cast<void***>(&c);void* copied[19]{};
     std::memcpy(copied,original,sizeof(copied));bool changed=false;c.during=[&]{if(!changed){changed=true;*reinterpret_cast<void***>(&c)=copied;}};
     D::Hit hit;assert(!n.ClipTransformedBox(Ray(),1,&c,Pose(),hit)&&!n.Faulted()&&e.calls==0);*reinterpret_cast<void***>(&c)=original;}++groups;
    {Engine e;N::Adapter n(Calls(e));Collider c;bool rebound=true;c.during=[&]{rebound=n.Bind(&e,0x10000000,N::P::Domain::Server);};D::Hit hit;
     assert(n.ClipTransformedBox(Ray(),1,&c,Pose(),hit)&&!rebound);}++groups;
    {Engine e;N::Adapter n(Calls(e));Collider c;bool first=true;c.during=[&]{if(first){first=false;e.damage=true;D::Hit nested;n.Clip(Ray(),1,&c,nested);}};
     D::Hit hit;assert(!n.ClipTransformedBox(Ray(),1,&c,Pose(),hit)&&n.Faulted()&&e.calls==1);}++groups;
    {Engine e;N::Adapter n(Calls(e));Collider c;D::Hit hit;bool ok=true;std::thread other([&]{ok=n.ClipTransformedBox(Ray(),1,&c,Pose(),hit);});other.join();
     assert(!ok&&c.getters==0&&e.calls==0&&!n.Faulted());}++groups;
    for(unsigned mode=0;mode<4;++mode)
    {Engine e;N::Adapter n(Calls(e));Collider c;D::Hit hit;auto pose=Pose();auto ray=Ray();
     if(mode==0)pose.rotation.row[0].x+=.1;if(mode==1)pose.origin.x=std::numeric_limits<double>::infinity();
     if(mode==2)ray.extents[1]=-1;if(mode==3)ray.axis=1;
     assert(!n.ClipTransformedBox(ray,1,&c,pose,hit)&&c.getters==0&&e.calls==0);}++groups;
    {Engine e;N::Adapter n(Calls(e));Collider c;c.model=reinterpret_cast<void*>(1);D::Hit hit;
     assert(!n.ClipTransformedBox(Ray(),1,&c,Pose(),hit)&&e.calls==0&&!n.Faulted());}++groups;
    {Engine e;N::Adapter n(Calls(e));Collider c;c.low.x=100;c.high.x=0;D::Hit hit;
     assert(!n.ClipTransformedBox(Ray(),1,&c,Pose(),hit)&&e.calls==0&&!n.Faulted());}++groups;
    {Engine e;N::Adapter n(Calls(e));Collider c;c.handle=nullptr;D::Hit hit;
     assert(!n.ClipTransformedBox(Ray(),1,&c,Pose(),hit)&&e.calls==0&&!n.Faulted());}++groups;
    for(auto local:{Q::Vec{},Q::Vec{0,90,0},Q::Vec{90,0,0},Q::Vec{0,0,90},Q::Vec{31,77,-23},Q::Vec{-90,43,51}})
    for(auto link:{G::V{},G::V{0,180,0},G::V{90,12,0},G::V{27,-35,61},G::V{-90,0,23}})
    {Engine e;N::Adapter n(Calls(e));Collider c;c.solid=3;c.angles=local;c.low={-5,2,-3};c.high={9,31,12};D::Hit hit;
     const auto ray=Ray();assert(n.ClipTransformedBox(ray,0x8000400b,&c,Pose(link),hit));
     assert(c.angleReads==2&&e.handle==c.handle&&e.mask==0x8000400b&&e.flags==(c.flags|3)&&e.calls==1);
     assert(!std::strcmp(n.Reason(),"complete-transformed-obb")&&!std::memcmp(&e.ray,&ray,sizeof(ray)));Corners(c,Pose(link),e);}++groups;
    {Engine e;N::Adapter n(Calls(e));Collider c;c.solid=3;D::Hit hit;hit.trace.entity=123;e.during=[&]{c.angles.y+=1;};
     assert(!n.ClipTransformedBox(Ray(),1,&c,Pose(),hit)&&!n.Faulted()&&hit.trace.entity==123&&e.calls==1);}++groups;
    {Engine e;N::Adapter n(Calls(e));Collider c;c.solid=3;c.badAnglesReference=true;D::Hit hit;hit.trace.entity=123;
     assert(!n.ClipTransformedBox(Ray(),1,&c,Pose(),hit)&&!n.Faulted()&&hit.trace.entity==123&&e.calls==0);}++groups;
    {Engine e;N::Adapter n(Calls(e));Collider c;c.solid=3;c.angleException=true;D::Hit hit;hit.trace.entity=123;
     assert(!n.ClipTransformedBox(Ray(),1,&c,Pose(),hit)&&n.Faulted()&&hit.trace.entity==123&&e.calls==0);}++groups;
    for(int solid:{2,3})
    {Engine e;N::Adapter n(Calls(e));Collider c;c.solid=solid;void** original=*reinterpret_cast<void***>(&c);void* table[19]{};
     std::memcpy(table,original,sizeof(table));table[9]=nullptr;*reinterpret_cast<void***>(&c)=table;D::Hit hit;
     assert(n.ClipTransformedBox(Ray(),1,&c,Pose(),hit)==(solid==2)&&!n.Faulted()&&e.calls==unsigned(solid==2));
     *reinterpret_cast<void***>(&c)=original;}++groups;
    for(int solid:{2,3})
    {Engine e;N::Adapter n(Calls(e));Collider c;c.solid=solid;c.angles.x=std::numeric_limits<float>::quiet_NaN();D::Hit hit;
     assert(n.ClipTransformedBox(Ray(),1,&c,Pose(),hit)==(solid==2)&&!n.Faulted()&&e.calls==unsigned(solid==2));}++groups;
    std::printf("PortalDynamicBox: %u behavior groups passed.\n",groups);
}
