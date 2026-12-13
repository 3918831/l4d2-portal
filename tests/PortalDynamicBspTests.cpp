#define NOMINMAX
#include "fixtures/PortalCollisionBspFixture.h"
#include <cstdio>
#include <thread>
namespace N=PortalDynamicNative;namespace Q=N::Q;namespace D=N::D;namespace G=D::G;
struct Engine
{
    BspTest::Map map;unsigned outer=0,bsp=0,attributes=0;bool execute=true,consume=true,miss=false,call=true,lateException=false,mutateRay=false,guard=false;
    Q::Ray ray{};Q::Word mask=0;Q::Vec origin{},angles{};int index=0;std::function<void()> during;
};
static char name[]="bsp-controlled";
static bool __fastcall Bsp(void* object,void*,const Q::Ray& ray,Q::Word mask,BoxTest::Collider* c,Q::Trace* out)
{
    auto& e=*static_cast<Engine*>(object);++e.bsp;e.ray=ray;e.mask=mask;e.index=c->ModelIndex();
    if(e.consume){e.origin=c->Origin();e.angles=c->Angles();}
    *out={};out->fraction=e.miss?1.f:.3f;out->contents=0x80000009;out->surface=reinterpret_cast<Q::Word>(name);
    out->surfaceProps=17;out->surfaceFlags=0x41;
    if(e.lateException)RaiseException(0xe0424258,0,0,nullptr);
    if(e.mutateRay)const_cast<Q::Ray&>(ray).delta[0]+=1;if(e.guard)reinterpret_cast<unsigned char*>(out)[sizeof(Q::Trace)]=0;
    if(e.during)e.during();return e.execute;
}
static void __fastcall Clip(void* object,void*,const Q::Ray& ray,Q::Word mask,BoxTest::Collider* c,Q::Trace* out)
{
    auto& e=*static_cast<Engine*>(object);++e.outer;
    assert(c->Model()&&(c->Solid()==1||c->Solid()==6)&&(c->Flags()&1)&&!(c->Flags()&0x100));
    *out={};if(e.call)c->TestCollision(ray,mask,*out);
    if(out->fraction<1||out->startsolid||out->allsolid){++e.attributes;out->entity=reinterpret_cast<Q::Word>(c->Handle());}
}
static N::Adapter Adapter(Engine& e)
{return N::Adapter({&e,reinterpret_cast<void*>(&BoxTest::Enumerate),reinterpret_cast<void*>(&Clip),nullptr,reinterpret_cast<void*>(&Bsp)});}
static D::Hit Sentinel(){D::Hit h;h.trace.fraction=.875f;h.surfaceName="retained";return h;}
static void Retained(const D::Hit& h){assert(h.trace.fraction==.875f&&h.surfaceName=="retained");}
static bool Run(N::Adapter& a,Engine& e,BrushTest::Collider& c,D::Hit& out,Q::Ray ray=BspTest::Ray(),Q::Word mask=0xc000400b)
{return a.ClipTransformedBrush(ray,mask,&c,BoxTest::Pose({27,-35,61}),e.map.base,e.map.memory,out);}
int main()
{
    unsigned groups=0;
    {for(int solid:{1,6})for(int flags:{0,0x100}){Engine e;auto a=Adapter(e);BrushTest::Collider c;c.solid=solid;c.flags=flags;
        auto out=Sentinel();assert(Run(a,e,c,out)&&e.outer==1&&e.bsp==1&&e.index==2&&e.mask==0xc000400b);
        const auto ray=BspTest::Ray();assert(!std::memcmp(&e.ray,&ray,sizeof(ray))&&out.trace.contents==0x80000009
            &&out.trace.surfaceProps==17&&out.trace.surfaceFlags==0x41&&out.surfaceName==name&&out.trace.entity==reinterpret_cast<Q::Word>(c.handle));
        const auto link=BoxTest::Pose({27,-35,61});
        for(G::V p:std::array<G::V,4>{{{0,0,0},{1,0,0},{0,1,0},{0,0,1}}}){
            const auto source=G::Add(G::Apply(G::Rotation({c.angles.x,c.angles.y,c.angles.z}),p),{c.origin.x,c.origin.y,c.origin.z});
            const auto expected=G::Add(G::Apply(link.rotation,source),link.origin);
            const auto got=G::Add(G::Apply(G::Rotation({e.angles.x,e.angles.y,e.angles.z}),p),{e.origin.x,e.origin.y,e.origin.z});
            const auto d=G::Add(expected,G::Scale(got,-1));assert(G::Dot(d,d)<1e-7);}}
        ++groups;}
    {Engine e;e.miss=true;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();assert(Run(a,e,c,out)&&out.trace.fraction==1);++groups;}
    {Engine e;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();auto ray=BspTest::Ray();ray.delta[0]=0;ray.swept=0;
        assert(Run(a,e,c,out,ray)&&e.bsp==1&&!std::memcmp(&e.ray,&ray,sizeof(ray)));++groups;}
    {for(unsigned mode=0;mode<3;++mode){Engine e;if(mode==0)e.execute=false;if(mode==1)e.consume=false;if(mode==2)e.call=false;
        auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();assert(!Run(a,e,c,out)&&!a.Faulted());Retained(out);}++groups;}
    {for(int index:{-1,0,1,4,INT32_MAX}){Engine e;auto a=Adapter(e);BrushTest::Collider c;c.index=index;auto out=Sentinel();
        assert(!Run(a,e,c,out)&&!e.outer&&!a.Faulted());Retained(out);}++groups;}
    {for(unsigned mode=0;mode<4;++mode){Engine e;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();
        if(mode==0)BrushTest::Map::Put(e.map.Model(1)+0x24,1);if(mode==1)BrushTest::Map::Put(e.map.base+0x68843c,0u);
        if(mode==2)BrushTest::Map::Put(e.map.base+0x68846c,4u);if(mode==3)BrushTest::Map::Put(e.map.base+0x6885f8,0u);
        assert(!Run(a,e,c,out)&&!e.outer&&!a.Faulted());Retained(out);}++groups;}
    {for(unsigned mode=0;mode<6;++mode){Engine e;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();
        if(mode==0)c.flags=1;if(mode==1)c.flags=2;if(mode==2)c.solid=2;if(mode==3)c.solid=4;
        if(mode==4)c.Set(3,17);if(mode==5)c.model=nullptr;
        assert(!Run(a,e,c,out)&&!e.outer&&!a.Faulted());Retained(out);}++groups;}
    {for(unsigned mode=0;mode<5;++mode){Engine e;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();auto ray=BspTest::Ray();
        if(mode==0)ray.isRay=2;if(mode==1)ray.axis=1;if(mode==2)ray.extents[0]=-1;if(mode==3)ray.extents[0]=1;if(mode==4)ray.swept=0;
        assert(!Run(a,e,c,out,ray)&&!e.outer);Retained(out);}++groups;}
    {Engine e;auto a=Adapter(e);BrushTest::Collider c;c.indexException=true;auto out=Sentinel();
        assert(!Run(a,e,c,out)&&a.Faulted()&&!e.outer);Retained(out);++groups;}
    {for(unsigned mode=0;mode<3;++mode){Engine e;e.lateException=mode==0;e.mutateRay=mode==1;e.guard=mode==2;
        auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();assert(!Run(a,e,c,out)&&a.Faulted());Retained(out);
        if(mode==0)assert(!e.attributes);}++groups;}
    {for(unsigned mode=0;mode<6;++mode){Engine e;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();
        e.during=[&]{if(mode==0)c.index=3;if(mode==1)c.origin.x+=1;if(mode==2)c.flags=0x100;
            if(mode==3)BrushTest::Map::Put(e.map.Model(1)+0x24,-3);if(mode==4)BrushTest::Map::Put(e.map.base+0x6883b0,0u);
            if(mode==5)BrushTest::Map::Put(e.map.base+0x6885f0,1u);};
        assert(!Run(a,e,c,out)&&!a.Faulted()&&e.bsp==1);Retained(out);}++groups;}
    {Engine e;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();
        c.during=[&]{if(e.outer&&!e.bsp)BrushTest::Map::Put(e.map.base+0x6885f0,1u);};
        assert(!Run(a,e,c,out)&&!e.bsp&&!a.Faulted());Retained(out);++groups;}
    {Engine e;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();bool result=true;
        std::thread other([&]{result=Run(a,e,c,out);});other.join();assert(!result&&!e.outer&&!a.Faulted());Retained(out);++groups;}
    {Engine e;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();e.during=[&]{assert(!a.Bind(&e,e.map.base,N::P::Domain::Server));};
        assert(Run(a,e,c,out));++groups;}
    {Engine e;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();auto ray=BspTest::Ray();
        ray.offset[0]=3;ray.offset[1]=-2;ray.offset[2]=5;assert(Run(a,e,c,out,ray));
        assert(!std::memcmp(&ray,&e.ray,sizeof(ray)));const G::V offset{3,-2,5};
        const auto link=BoxTest::Pose({27,-35,61});const auto nativeRotation=G::Rotation({e.angles.x,e.angles.y,e.angles.z});
        for(G::V local:std::array<G::V,3>{{{0,0,0},{11,-4,7},{-3,6,12}}}){
            const auto source=G::Add(G::Apply(G::Rotation({c.angles.x,c.angles.y,c.angles.z}),local),{c.origin.x,c.origin.y,c.origin.z});
            const auto center=G::Add(G::Apply(link.rotation,source),link.origin);
            const auto nativeOrigin=G::Add(G::Add(center,offset),{-e.origin.x,-e.origin.y,-e.origin.z});G::V recovered{};
            for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j)recovered[i]+=nativeRotation.row[j][i]*nativeOrigin[j];
            const auto d=G::Add(G::Add(recovered,G::Scale(offset,-1)),G::Scale(local,-1));assert(G::Dot(d,d)<1e-7);}
        ++groups;}
    {for(bool swept:{false,true}){Engine e;auto a=Adapter(e);BrushTest::Collider c;auto out=Sentinel();auto ray=BspTest::Ray();
        ray.extents[0]=.0002f;if(!swept){ray.delta[0]=0;ray.swept=0;}
        assert(!Run(a,e,c,out,ray)&&!e.outer&&!a.Faulted());Retained(out);}++groups;}
    std::printf("PortalDynamicBsp: %u behavior groups passed.\n",groups);
}
