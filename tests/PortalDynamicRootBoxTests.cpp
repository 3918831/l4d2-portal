#define NOMINMAX
#include "fixtures/PortalCollisionBoxFixture.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
using namespace BoxTest;
#define CHECK(x) do {if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
struct RootBox:Collider
{
    Matrix root{};const Matrix* borrowed=&root;mutable unsigned roots=0;bool rootFault=false;
    RootBox(){flags=0x100;low={-7,2,-11};high={23,32,17};Set({0,90,0});}
    void Set(G::V a){const auto r=G::Rotation(a);for(unsigned i=0;i<3;++i){for(unsigned j=0;j<3;++j)root.rows[i][j]=float(r.row[i][j]);root.rows[i][3]=float(100*(i+1));}}
    const Matrix* Root()const override {++roots;if(rootFault)RaiseException(0xe0424262,0,0,nullptr);return borrowed;}
};
struct Engine {unsigned calls=0;bool call=true,twice=false;Q::Ray ray;Q::Word mask=0;Q::Vec low{},high{},origin{},angles{};std::function<void()> during;};
static void __fastcall Clip(void* self,void*,const Q::Ray& ray,Q::Word mask,Collider* c,Q::Trace* out)
{
    auto& e=*static_cast<Engine*>(self);++e.calls;e.ray=ray;e.mask=mask;
    e.low=c->Mins();e.high=c->Maxs();e.origin=c->Origin();e.angles=c->Angles();c->Model();
    if(c->Flags()&0x100){std::puts("unexpected forwarded root flag");c->Root();}
    *out={};if(e.call)c->TestCollision(ray,mask,*out);if(e.twice)c->TestCollision(ray,mask,*out);
    if(e.during)e.during();out->entity=reinterpret_cast<Q::Word>(c->Handle());out->surface=reinterpret_cast<Q::Word>("root-box");
}
static N::Endpoints Calls(Engine& e){return {&e,reinterpret_cast<void*>(&Enumerate),reinterpret_cast<void*>(&Clip)};}
static G::V V(Q::Vec v){return {v.x,v.y,v.z};}
static bool Corners(const RootBox& b,const G::Pose& link,const Engine& e,bool useRoot)
{
    const auto outRotation=G::Rotation(V(e.angles));
    for(unsigned bits=0;bits<8;++bits)
    {
        G::V v{bits&1?b.high.x:b.low.x,bits&2?b.high.y:b.low.y,bits&4?b.high.z:b.low.z};
        if(useRoot){const auto p=v;for(unsigned i=0;i<3;++i)v[i]=b.root.rows[i][0]*p.x+b.root.rows[i][1]*p.y+b.root.rows[i][2]*p.z;}
        else if(b.solid==3)v=G::Apply(G::Rotation(V(b.angles)),v);
        const auto expected=G::Add(G::Apply(link.rotation,G::Add(v,V(b.origin))),link.origin);
        const G::V local{bits&1?e.high.x:e.low.x,bits&2?e.high.y:e.low.y,bits&4?e.high.z:e.low.z};
        const auto got=G::Add(G::Apply(outRotation,local),V(e.origin));
        for(unsigned i=0;i<3;++i)if(std::fabs(expected[i]-got[i])>.0002)return false;
    }return true;
}
static Q::Ray Point(bool tiny){auto ray=Ray();ray.isRay=1;for(unsigned i=0;i<3;++i)ray.extents[i]=tiny?.0002f:0;return ray;}
int main()
{
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);unsigned groups=0;
    for(auto root:{G::V{},G::V{0,90,0},G::V{90,0,0},G::V{31,77,-23},G::V{-90,43,51}})
    for(auto link:{G::V{},G::V{27,-35,61},G::V{90,12,0}})
    {Engine e;N::Adapter n(Calls(e));RootBox c;c.Set(root);D::Hit h;const auto ray=Ray();const auto pose=Pose(link);
     CHECK(n.ClipTransformedBox(ray,0x8000400b,&c,pose,h));CHECK(c.roots==2&&c.angleReads==0&&Corners(c,pose,e,true)&&h.rootBox);
     CHECK(!std::memcmp(&ray,&e.ray,sizeof(ray))&&e.mask==0x8000400b&&h.trace.surface==0&&h.surfaceName=="root-box");}++groups;
    {Engine e;N::Adapter n(Calls(e));RootBox c;c.borrowed=nullptr;D::Hit h;CHECK(n.ClipTransformedBox(Ray(),1,&c,Pose(),h));CHECK(c.roots==2&&Corners(c,Pose(),e,false)&&!h.rootBox);}++groups;
    for(bool tiny:{false,true}){Engine e;N::Adapter n(Calls(e));RootBox c;c.rootFault=true;D::Hit h;
     CHECK(n.ClipTransformedBox(Point(tiny),1,&c,Pose(),h)&&!c.roots&&!n.Faulted()&&Corners(c,Pose(),e,false)&&!h.rootBox);}++groups;
    {Engine e;N::Adapter n(Calls(e));RootBox c;c.solid=3;c.rootFault=true;D::Hit h;
     CHECK(n.ClipTransformedBox(Ray(),1,&c,Pose(),h)&&!c.roots&&c.angleReads==2&&Corners(c,Pose(),e,false));}++groups;
    for(unsigned bad=0;bad<5;++bad){Engine e;N::Adapter n(Calls(e));RootBox c;
     if(bad==0)c.borrowed=reinterpret_cast<Matrix*>(1);if(bad==1)c.root.rows[0][0]=std::numeric_limits<float>::quiet_NaN();
     if(bad==2){c.Set({});c.root.rows[0][0]=2;}if(bad==3){c.Set({});c.root.rows[0][1]=.1f;}if(bad==4){c.Set({});c.root.rows[0][0]=-1;}
     D::Hit h;h.trace.entity=123;CHECK(!n.ClipTransformedBox(Ray(),1,&c,Pose(),h)&&!e.calls&&!n.Faulted()&&h.trace.entity==123);}++groups;
    {Engine e;N::Adapter n(Calls(e));RootBox c;c.rootFault=true;D::Hit h;h.trace.entity=123;
     CHECK(!n.ClipTransformedBox(Ray(),1,&c,Pose(),h)&&!e.calls&&n.Faulted()&&h.trace.entity==123);c.rootFault=false;
     CHECK(!n.ClipTransformedBox(Ray(),1,&c,Pose(),h)&&c.roots==1);}++groups;
    for(unsigned change=0;change<4;++change){Engine e;N::Adapter n(Calls(e));RootBox c;Matrix identical=c.root;
     e.during=[&]{if(change==0)c.root.rows[0][3]+=1;if(change==1)c.Set({0,45,0});if(change==2)c.borrowed=&identical;if(change==3)c.flags=0;};
     D::Hit h;h.trace.entity=123;CHECK(!n.ClipTransformedBox(Ray(),1,&c,Pose(),h)&&e.calls==1&&!n.Faulted()&&h.trace.entity==123);}++groups;
    for(unsigned missing=0;missing<3;++missing){Engine e;N::Adapter n(Calls(e));RootBox c;auto original=*reinterpret_cast<void***>(&c);void* table[19]{};
     std::memcpy(table,original,sizeof(table));table[17]=nullptr;*reinterpret_cast<void***>(&c)=table;D::Hit h;
     if(missing==1)c.solid=3;const auto ray=missing==2?Point(false):Ray();const bool ok=n.ClipTransformedBox(ray,1,&c,Pose(),h);
     *reinterpret_cast<void***>(&c)=original;CHECK(ok==(missing!=0)&&!n.Faulted());}++groups;
    for(bool twice:{false,true}){Engine e;N::Adapter n(Calls(e));RootBox c;e.call=twice;e.twice=twice;D::Hit h;h.trace.entity=123;
     CHECK(!n.ClipTransformedBox(Ray(),1,&c,Pose(),h)&&e.calls==1&&!n.Faulted()&&h.trace.entity==123);}++groups;
    for(int flags:{0x101,0x102}){Engine e;N::Adapter n(Calls(e));RootBox c;c.flags=flags;D::Hit h;
     CHECK(!n.ClipTransformedBox(Ray(),1,&c,Pose(),h)&&!e.calls&&!c.roots);}++groups;
    {Engine e;N::Adapter n(Calls(e));RootBox c;D::Hit h;auto original=*reinterpret_cast<void***>(&c);void* table[19]{};
     std::memcpy(table,original,sizeof(table));table[17]=nullptr;e.during=[&]{*reinterpret_cast<void***>(&c)=table;};
     const bool ok=n.ClipTransformedBox(Ray(),1,&c,Pose(),h);*reinterpret_cast<void***>(&c)=original;CHECK(!ok&&!n.Faulted());}++groups;
    std::printf("PortalDynamicRootBox: %u behavior groups passed.\n",groups);
}
