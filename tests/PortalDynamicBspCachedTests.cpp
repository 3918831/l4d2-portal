#define NOMINMAX
#include "fixtures/PortalCollisionBspFixture.h"
#include "../src/Portal/PortalBrushModelCache.h"
#include <cstdio>
namespace N=PortalDynamicNative;namespace Q=N::Q;namespace D=N::D;namespace G=D::G;namespace B=PortalBrushModelCache;
struct Engine
{
    BspTest::Map map;unsigned outer=0,attributes=0;bool call=true,twice=false,changeRay=false,lateFault=false;
    std::function<void()> during;
};
static void __fastcall Clip(void* object,void*,const Q::Ray& ray,Q::Word mask,BoxTest::Collider* c,Q::Trace* out)
{
    auto& e=*static_cast<Engine*>(object);++e.outer;assert(c->Model()&&!(c->Flags()&0x100));
    assert(c->Flags()&(ray.isRay?1:2));*out={};
    if(e.changeRay)const_cast<Q::Ray&>(ray).delta[0]+=1;
    if(e.call)c->TestCollision(ray,mask,*out);if(e.twice)c->TestCollision(ray,mask,*out);
    if(e.lateFault)RaiseException(0xe0424260,0,0,nullptr);
    if(e.during)e.during();
    if(out->fraction<1||out->startsolid||out->allsolid){++e.attributes;out->entity=reinterpret_cast<Q::Word>(c->Handle());}
}
struct Fixture
{
    Engine e;BrushTest::Collider collider;B::Cache cache;bool live=true;unsigned queries=0;
    N::Adapter native{{&e,reinterpret_cast<void*>(&BoxTest::Enumerate),reinterpret_cast<void*>(&Clip)}};
    Fixture(){collider.solid=1;collider.origin={};collider.angles={};}
    Q::Ray Ray(bool tiny=false){auto r=BspTest::Ray();r.isRay=tiny?1:0;r.extents[0]=tiny?.0002f:2.f;r.extents[1]=tiny?.0003f:3.f;r.extents[2]=tiny?.0004f:4.f;return r;}
    N::BrushValues Values()
    {return {[&](unsigned index,const G::Pose& p,const Q::Ray& r,Q::Word mask,PortalBrushModelQuery::Result& out){++queries;
        return cache.Query(e.map.memory,e.map.base,index,8,p,r,mask,[&]{return live;},out)==B::Status::Ready;},[&]{return live;}};}
    void Prepare(){PortalBrushModelQuery::Result out;assert(cache.Query(e.map.memory,e.map.base,2,8,{},Ray(),~0u,[&]{return live;},out)==B::Status::Pending);
        assert(cache.PrepareNext(e.map.memory,[&]{return live;}).status==B::Status::Ready);}
    bool Run(D::Hit& out,bool tiny=false,Q::Word mask=~0u){return native.ClipTransformedBrush(Ray(tiny),mask,&collider,{},e.map.base,e.map.memory,out,Values());}
};
static D::Hit Sentinel(){D::Hit h;h.trace.fraction=.875f;h.surfaceName="retained";return h;}
static void Retained(const D::Hit& h){assert(h.trace.fraction==.875f&&h.surfaceName=="retained");}
int main()
{
    unsigned groups=0;
    {for(bool tiny:{false,true}){Fixture f;f.Prepare();D::Hit out;assert(f.Run(out,tiny)&&f.e.outer==1&&f.queries==1&&f.e.attributes==1);
        assert(out.trace.entity==reinterpret_cast<Q::Word>(f.collider.handle)&&out.trace.surface==0&&out.surfaceName=="bsp-first"&&out.trace.surfaceProps==17);
        assert(out.trace.fraction<1&&!f.native.Faulted()&&out.bsp.adapted&&out.bsp.contactBrush==0); }++groups;}
    {Fixture f;f.collider.solid=6;f.Prepare();D::Hit out;assert(f.Run(out,true)&&out.trace.fraction<1);++groups;}
    {Fixture f;auto out=Sentinel();assert(!f.Run(out)&&f.cache.Pending()==1&&!f.native.Faulted());Retained(out);
     assert(f.cache.PrepareNext(f.e.map.memory,[&]{return f.live;}).status==B::Status::Ready);assert(f.Run(out));++groups;}
    {Fixture f;f.Prepare();D::Hit out;assert(f.Run(out,false,0)&&out.trace.fraction==1&&!f.e.attributes);++groups;}
    {for(unsigned mode=0;mode<3;++mode){Fixture f;f.Prepare();if(mode==0)f.e.call=false;if(mode==1)f.e.twice=true;if(mode==2)f.live=false;
        auto out=Sentinel();assert(!f.Run(out));Retained(out);}++groups;}
    {for(unsigned mode=0;mode<3;++mode){Fixture f;f.Prepare();f.e.during=[&]{if(mode==0)f.collider.origin.x=3;if(mode==1)f.live=false;
        if(mode==2)BrushTest::Map::Put(f.e.map.Model(1)+0x24,-3);};auto out=Sentinel();assert(!f.Run(out));Retained(out);}++groups;}
    {for(int solid:{1,6})for(bool tiny:{false,true}){Fixture f;f.Prepare();f.collider.solid=solid;f.collider.flags=0x100;auto out=Sentinel();
        // This fixture has no physical endpoint. Root solid6 hull reaches that
        // missing dependency; it is no longer refused merely for its root flag.
        if(solid==6&&!tiny){assert(!f.Run(out,tiny)&&!f.e.outer&&std::strcmp(f.native.Reason(),"remote-brush-root-unsupported"));Retained(out);}
        else assert(f.Run(out,tiny)&&f.e.outer==1&&f.queries==1&&out.bsp.adapted&&!f.native.Faulted());}++groups;}
    {for(int flags:{1,2}){Fixture f;f.Prepare();f.collider.flags=flags;auto out=Sentinel();assert(!f.Run(out)&&!f.e.outer);Retained(out);}++groups;}
    {Fixture f;f.Prepare();f.e.changeRay=true;auto out=Sentinel();assert(!f.Run(out)&&f.native.Faulted());Retained(out);++groups;}
    {Fixture f;f.Prepare();f.e.lateFault=true;auto out=Sentinel();assert(!f.Run(out)&&f.native.Faulted()&&!f.e.attributes);Retained(out);++groups;}
    std::printf("PortalDynamicBspCached: %u behavior groups passed.\n",groups);
}
