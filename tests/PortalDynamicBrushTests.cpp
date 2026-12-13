#define NOMINMAX
#include "fixtures/PortalCollisionBrushFixture.h"
#include <cassert>
#include <cstdio>
#include <thread>
namespace N=PortalDynamicNative;namespace Q=N::Q;namespace D=N::D;namespace G=D::G;
struct Engine
{
    BrushTest::Map map;void* collisionSlots[37]{};struct View{void** table;}collision{collisionSlots};
    unsigned outer=0,physical=0,attributions=0;bool execute=true,consume=true,miss=false,exception=false,lateException=false,mutateRay=false,guard=false,call=true;
    Q::Ray ray{};Q::Word mask=0;Q::Vec origin{},angles{};int index=-1;void* model=nullptr;void* handle=nullptr;
    std::function<void()> during;
    Engine(){collisionSlots[32]=collisionSlots[36]=reinterpret_cast<void*>(&BoxTest::Enumerate);
        BrushTest::Map::Put(map.base+0x6886b4,&collision);}
};
static char surface[]="brush-native";
static bool __fastcall Physical(void* object,void*,const Q::Ray& ray,Q::Word mask,BoxTest::Collider* c,void* header,Q::Trace* out)
{
    auto& e=*static_cast<Engine*>(object);++e.physical;assert(!header&&c->Solid()==6);
    e.ray=ray;e.mask=mask;e.model=c->Model();e.index=c->ModelIndex();e.handle=c->Handle();
    if(e.exception)RaiseException(0xe0424255,0,0,nullptr);
    if(e.consume){e.origin=c->Origin();e.angles=c->Angles();}
    *out={};out->fraction=e.miss?1.0f:.3f;out->contents=0x80000009;out->surfaceProps=23;out->surfaceFlags=7;
    out->surface=reinterpret_cast<Q::Word>(surface);
    if(e.lateException)RaiseException(0xe0424257,0,0,nullptr);
    if(e.mutateRay)const_cast<Q::Ray&>(ray).delta[0]+=1;
    if(e.guard)reinterpret_cast<unsigned char*>(out)[sizeof(Q::Trace)]=0;
    if(e.during)e.during();return e.execute;
}
static void __fastcall Clip(void* object,void*,const Q::Ray& ray,Q::Word mask,BoxTest::Collider* c,Q::Trace* out)
{
    auto& e=*static_cast<Engine*>(object);++e.outer;assert(c->Model()&&c->Solid()==6&&(c->Flags()&2));
    *out={};out->fraction=1;if(e.call)c->TestCollision(ray,mask,*out);
    if(out->fraction<1||out->startsolid||out->allsolid){++e.attributions;out->entity=reinterpret_cast<Q::Word>(c->Handle());}
}
static N::Adapter Adapter(Engine& e)
{return N::Adapter({&e,reinterpret_cast<void*>(&BoxTest::Enumerate),reinterpret_cast<void*>(&Clip),reinterpret_cast<void*>(&Physical)});}
static D::Hit Sentinel(){D::Hit h;h.trace.fraction=.875f;h.surfaceName="retained";return h;}
static void Retained(const D::Hit& h){assert(h.trace.fraction==.875f&&h.surfaceName=="retained");}
static bool Run(N::Adapter& a,Engine& e,BrushTest::Collider& c,D::Hit& out,Q::Ray ray=BoxTest::Ray(),Q::Word mask=0x8000400b)
{return a.ClipTransformedBrush(ray,mask,&c,BoxTest::Pose({27,-35,61}),e.map.base,e.map.memory,out);}
int main()
{
    unsigned groups=0;
    {Engine e;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();assert(Run(a,e,c,out));
        assert(e.outer==1&&e.physical==1&&e.index==2&&e.model==c.model&&e.handle==c.handle&&e.mask==0x8000400b);
        const auto ray=BoxTest::Ray();assert(!std::memcmp(&e.ray,&ray,sizeof(ray))&&out.trace.contents==0x80000009
            &&out.trace.surfaceProps==23&&out.trace.surfaceFlags==7&&out.surfaceName==surface&&!out.trace.surface);
        assert(out.trace.entity==reinterpret_cast<Q::Word>(c.handle));
        const auto pose=BoxTest::Pose({27,-35,61});
        for(G::V p:std::array<G::V,4>{{{0,0,0},{1,0,0},{0,1,0},{0,0,1}}}){
            const auto source=G::Add(G::Apply(G::Rotation({c.angles.x,c.angles.y,c.angles.z}),p),{c.origin.x,c.origin.y,c.origin.z});
            const auto expected=G::Add(G::Apply(pose.rotation,source),pose.origin);
            const auto got=G::Add(G::Apply(G::Rotation({e.angles.x,e.angles.y,e.angles.z}),p),{e.origin.x,e.origin.y,e.origin.z});
            const auto diff=G::Add(expected,G::Scale(got,-1));assert(G::Dot(diff,diff)<1e-7);}
        ++groups;}
    {Engine e;e.miss=true;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();assert(Run(a,e,c,out)&&out.trace.fraction==1);++groups;}
    {for(unsigned mode=0;mode<3;++mode){Engine e;if(mode==0)e.execute=false;if(mode==1)e.consume=false;if(mode==2)e.call=false;
        auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();assert(!Run(a,e,c,out)&&!a.Faulted());Retained(out);}++groups;}
    {for(int index:{-1,0,1,4,INT32_MAX}){Engine e;auto a=Adapter(e);BrushTest::Collider c;c.index=index;auto out=Sentinel();
        assert(!Run(a,e,c,out)&&!e.outer&&!a.Faulted());Retained(out);}++groups;}
    {for(unsigned mode=0;mode<4;++mode){Engine e;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();
        if(mode==0)BrushTest::Map::Put(e.map.Model(1)+0x28,std::uint16_t(0));if(mode==1)e.map.solids[0]=nullptr;
        if(mode==2)BrushTest::Map::Put(e.map.base+0x68846c,4u);if(mode==3)BrushTest::Map::Put(e.map.base+0x688474,0u);
        assert(!Run(a,e,c,out)&&!e.outer&&!a.Faulted());Retained(out);}++groups;}
    {for(unsigned mode=0;mode<6;++mode){Engine e;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();
        if(mode==0)c.flags=1;if(mode==1)c.flags=2;if(mode==2)c.flags=0x103;if(mode==3)c.solid=1;
        if(mode==4)c.Set(3,17);if(mode==5)c.model=nullptr;
        assert(!Run(a,e,c,out)&&!e.outer&&!a.Faulted());Retained(out);}++groups;}
    {Engine e;auto a=Adapter(e);BrushTest::Collider c;c.flags=0x100;auto out=Sentinel();
        assert(Run(a,e,c,out)&&e.physical==1&&e.attributions==1&&!a.Faulted());++groups;}
    {for(unsigned mode=0;mode<4;++mode){Engine e;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();auto ray=BoxTest::Ray();
        if(mode==0)ray.isRay=1;if(mode==1)ray.axis=1;if(mode==2)ray.extents[0]=-1;if(mode==3)ray.swept=0;
        assert(!Run(a,e,c,out,ray,1)&&!e.outer);Retained(out);}++groups;}
    {for(unsigned mode=0;mode<3;++mode){Engine e;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();
        if(mode==0)c.indexException=true;if(mode==1)c.angleException=true;if(mode==2)c.exception=true;
        assert(!Run(a,e,c,out)&&a.Faulted()&&!e.outer);Retained(out);assert(!Run(a,e,c,out));}++groups;}
    {for(unsigned mode=0;mode<3;++mode){Engine e;e.exception=mode==0;e.mutateRay=mode==1;e.guard=mode==2;
        auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();assert(!Run(a,e,c,out)&&a.Faulted());Retained(out);}++groups;}
    {for(unsigned mode=0;mode<7;++mode){Engine e;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();
        e.during=[&]{if(mode==0)c.index=3;if(mode==1)c.angles.x+=1;if(mode==2)c.origin.y+=1;if(mode==3)c.flags=4;
            if(mode==4)e.map.solids[0]=reinterpret_cast<void*>(0x98765000);
            if(mode==5)BrushTest::Map::Put(e.map.base+0x6883b0,0x12345679u);if(mode==6)e.collisionSlots[36]=nullptr;};
        assert(!Run(a,e,c,out)&&!a.Faulted()&&e.physical==1);Retained(out);}++groups;}
    {for(int level:{-1,0,3,4}){Engine e;BrushTest::Support s;s.level=level;BrushTest::Map::Put(e.map.base+0x6e098c,&s.view);
        auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();assert(Run(a,e,c,out)&&s.calls>=2&&e.physical==1);}++groups;}
    {Engine e;BrushTest::Support s;BrushTest::Map::Put(e.map.base+0x6e098c,&s.view);
        BrushTest::Map::Put(reinterpret_cast<std::uintptr_t>(e.map.modern.data())+2,std::uint16_t(0));
        auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();assert(!Run(a,e,c,out)&&!e.outer&&!a.Faulted());Retained(out);++groups;}
    {Engine e;BrushTest::Support s;s.exception=true;BrushTest::Map::Put(e.map.base+0x6e098c,&s.view);
        auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();assert(!Run(a,e,c,out)&&!e.outer&&a.Faulted());Retained(out);++groups;}
    {Engine e;BrushTest::Support s;BrushTest::Map::Put(e.map.base+0x6e098c,&s.view);auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();
        s.during=[&]{if(s.calls==1)c.index=3;};assert(!Run(a,e,c,out)&&!e.physical&&!a.Faulted());Retained(out);++groups;}
    {Engine e;BrushTest::Support s;BrushTest::Map::Put(e.map.base+0x6e098c,&s.view);auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();
        e.during=[&]{s.level=3;};assert(!Run(a,e,c,out)&&!a.Faulted()&&e.physical==1);Retained(out);++groups;}
    {Engine e;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();bool result=true;
        std::thread other([&]{result=Run(a,e,c,out);});other.join();assert(!result&&!e.outer&&!a.Faulted());Retained(out);++groups;}
    {Engine e;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();
        e.during=[&]{assert(!a.Bind(&e,e.map.base,N::P::Domain::Server));};assert(Run(a,e,c,out));++groups;}
    {Engine e;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();
        c.during=[&]{if(e.outer&&!e.physical)e.collisionSlots[36]=nullptr;};
        assert(!Run(a,e,c,out)&&!a.Faulted()&&!e.physical);Retained(out);++groups;}
    {Engine e;e.lateException=true;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();
        assert(!Run(a,e,c,out)&&a.Faulted()&&!e.attributions);Retained(out);++groups;}
    {Engine e;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();
        assert(Run(a,e,c,out,BoxTest::Ray(),0xc000400b)&&e.mask==0xc000400b);++groups;}
    std::printf("PortalDynamicBrush: %u behavior groups passed.\n",groups);
}
