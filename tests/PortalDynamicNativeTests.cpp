#include "../src/Portal/PortalDynamicNative.h"
#include <Windows.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <thread>
namespace N=PortalDynamicNative;namespace D=PortalDynamicQuery;namespace Q=D::Q;namespace P=D::P;
struct Enumerator{virtual bool EnumEntity(void*)=0;};
struct Fake
{
    unsigned enumerations=0,clips=0,visits=0;Q::Word mask=0;void* collideable=nullptr;Q::Ray ray;
    bool damageRay=false,damageGuard=false,damageBounds=false,nativeException=false;Q::Word surface=0;
    Q::Vec low{},high{};
};
static void __fastcall Enumerate(void* self,void*,const Q::Vec& low,const Q::Vec& high,Enumerator* visitor)
{
    auto& f=*static_cast<Fake*>(self);++f.enumerations;f.low=low;f.high=high;
    if(f.nativeException)RaiseException(0xe0424245,0,0,nullptr);
    if(f.damageBounds)const_cast<Q::Vec&>(low).x=999;
    for(unsigned i=1;i<=3;++i){++f.visits;if(!visitor->EnumEntity(reinterpret_cast<void*>(i*0x1000)))break;}
}
static void __fastcall Clip(void* self,void*,const Q::Ray& ray,Q::Word mask,void* collideable,Q::Trace* out)
{
    auto& f=*static_cast<Fake*>(self);++f.clips;f.mask=mask;f.collideable=collideable;f.ray=ray;
    if(f.nativeException)RaiseException(0xe0424246,0,0,nullptr);
    *out={};out->fraction=.25f;out->normal[0]=-1;out->entity=0x4444;out->contents=mask;
    out->surface=f.surface?f.surface:reinterpret_cast<Q::Word>("mock-material");
    for(unsigned i=0;i<3;++i){out->start[i]=ray.start[i]+ray.offset[i];out->end[i]=out->start[i]+ray.delta[i]*.25f;}
    if(f.damageRay)const_cast<Q::Ray&>(ray).delta[0]=999;
    if(f.damageGuard)reinterpret_cast<unsigned char*>(out)[84]=0;
}
static N::Endpoints Calls(Fake& f){return {&f,reinterpret_cast<void*>(&Enumerate),reinterpret_cast<void*>(&Clip)};}
static Q::Ray Ray(){Q::Ray r;r.start[0]=10;r.delta[0]=20;r.extents[0]=16;r.extents[1]=16;r.extents[2]=36;r.offset[2]=-36;r.swept=1;std::memset(r.pad,0x77,sizeof(r.pad));return r;}
struct FakeFilter
{
    void** table=nullptr;int type=0;bool allow=true,nativeException=false;
    void* entity=nullptr;Q::Word mask=0;unsigned types=0,hits=0;
    std::function<void()> during;
};
static int __fastcall FilterType(void* self,void*)
{
    auto& f=*static_cast<FakeFilter*>(self);++f.types;
    if(f.nativeException)RaiseException(0xe0424247,0,0,nullptr);
    if(f.during)f.during();return f.type;
}
static bool __fastcall ShouldHit(void* self,void*,void* entity,Q::Word mask)
{
    auto& f=*static_cast<FakeFilter*>(self);++f.hits;f.entity=entity;f.mask=mask;
    if(f.nativeException)RaiseException(0xe0424248,0,0,nullptr);
    if(f.during)f.during();return f.allow;
}
static void* filterTable[]{reinterpret_cast<void*>(&ShouldHit),reinterpret_cast<void*>(&FilterType)};
int main()
{
    unsigned groups=0;const Q::Vec low{-1,-2,-3},high{4,5,6};
    {Fake f;N::Adapter a(Calls(f));unsigned visits=0;
     assert(a.Enumerate(low,high,[&](std::uintptr_t p){assert(p==++visits*0x1000);return true;})==D::Enumeration::Complete);
     assert(visits==3&&f.low.x==-1&&f.high.z==6&&!a.Faulted());}++groups;
    {Fake f;N::Adapter a(Calls(f));assert(a.Enumerate(low,high,[](auto){return false;})==D::Enumeration::Stopped);
     assert(f.visits==1&&!a.Faulted());}++groups;
    {Fake f;N::Adapter a(Calls(f));assert(a.Enumerate(low,high,[](auto)->bool{throw std::runtime_error("visitor");})==D::Enumeration::Unavailable);
     assert(f.visits==1&&!a.Faulted());assert(a.Enumerate(low,high,[](auto){return true;})==D::Enumeration::Complete);}++groups;
    {Fake f;N::Adapter a(Calls(f));const auto ray=Ray();D::Hit hit;
     assert(a.Clip(ray,0xf004001, reinterpret_cast<void*>(0x5678),hit));
     assert(f.mask==0xf004001&&f.collideable==reinterpret_cast<void*>(0x5678)&&!std::memcmp(&f.ray,&ray,sizeof(ray)));
     assert(hit.trace.entity==0x4444&&hit.trace.surface==0&&hit.trace.fraction==.25f&&hit.surfaceName=="mock-material");}++groups;
    {Fake f;N::Adapter a(Calls(f));char name[]="owned-copy";f.surface=reinterpret_cast<Q::Word>(name);D::Hit hit;
     assert(a.Clip(Ray(),1,reinterpret_cast<void*>(1),hit));name[0]='X';assert(hit.surfaceName=="owned-copy");}++groups;
    for(unsigned mode=0;mode<3;++mode)
    {Fake f;N::Adapter a(Calls(f));f.damageRay=mode==0;f.damageGuard=mode==1;f.nativeException=mode==2;
     const auto ray=Ray();const auto copy=ray;D::Hit hit;hit.trace.entity=0x9999;
     assert(!a.Clip(ray,1,reinterpret_cast<void*>(1),hit)&&a.Faulted()&&hit.trace.entity==0x9999);
     assert(!std::memcmp(&ray,&copy,sizeof(ray)));f.damageRay=f.damageGuard=f.nativeException=false;
     assert(!a.Clip(ray,1,reinterpret_cast<void*>(1),hit)&&f.clips==1);
     assert(!a.Bind(&f,0x10000000,P::Domain::Client));}++groups;
    {Fake f;N::Adapter a(Calls(f));f.damageBounds=true;assert(a.Enumerate(low,high,[](auto){return true;})==D::Enumeration::Unavailable&&a.Faulted());
     assert(low.x==-1&&high.z==6);f.damageBounds=false;assert(a.Enumerate(low,high,[](auto){return true;})==D::Enumeration::Unavailable&&f.enumerations==1);}++groups;
    {Fake f;N::Adapter a(Calls(f));f.nativeException=true;assert(a.Enumerate(low,high,[](auto){return true;})==D::Enumeration::Unavailable&&a.Faulted());}++groups;
    {Fake f;N::Adapter a(Calls(f));char name[140];std::memset(name,'x',sizeof(name));f.surface=reinterpret_cast<Q::Word>(name);D::Hit hit;
     assert(!a.Clip(Ray(),1,reinterpret_cast<void*>(1),hit)&&!a.Faulted());
     f.surface=1;assert(!a.Clip(Ray(),1,reinterpret_cast<void*>(1),hit)&&!a.Faulted());}++groups;
    {Fake f;N::Adapter a(Calls(f));D::Hit hit;assert(!a.Clip(Ray(),1,nullptr,hit)&&!a.Faulted()&&f.clips==0);
     assert(a.Enumerate({5,0,0},{4,1,1},[](auto){return true;})==D::Enumeration::Unavailable&&f.enumerations==0);
     assert(a.Enumerate(low,high,{})==D::Enumeration::Unavailable&&f.enumerations==0);}++groups;
    {Fake f;N::Adapter a(Calls(f));bool ok=true;std::thread other([&]{D::Hit hit;ok=a.Clip(Ray(),1,reinterpret_cast<void*>(1),hit);});other.join();
     assert(!ok&&!a.Faulted()&&f.clips==0);D::Hit hit;assert(a.Clip(Ray(),1,reinterpret_cast<void*>(1),hit));}++groups;
    {Fake f;N::Adapter a(Calls(f));unsigned nested=0;
     auto result=a.Enumerate(low,high,[&](auto){D::Hit hit;assert(a.Clip(Ray(),1,reinterpret_cast<void*>(1),hit));++nested;
         assert(!a.Bind(&f,0x10000000,P::Domain::Client));return true;});
     assert(result==D::Enumeration::Complete&&nested==3&&f.clips==3&&!a.Faulted());}++groups;
    {N::Adapter a;void* table[29]{};struct Object{void** table;} object{table};
     assert(!a.Bind(nullptr,0x10000000,P::Domain::Client));
     assert(!a.Bind(&object,0x10000000,P::Domain::Client));
     assert(!a.Bind(&object,0x10000000,static_cast<P::Domain>(2))&&!a.Faulted());}++groups;
    for(auto domain:{P::Domain::Client,P::Domain::Server})
    {
        N::Adapter a;void* table[29]{};struct Object{void** table;} object{table};
        table[4]=reinterpret_cast<void*>(0x10179ff0);table[10]=reinterpret_cast<void*>(0x10177f30);
        table[12]=reinterpret_cast<void*>(domain==P::Domain::Client?0x101774f0:0x10177540);
        table[27]=reinterpret_cast<void*>(domain==P::Domain::Client?0x10177570:0x10177580);
        assert(a.Bind(&object,0x10000000,domain)); // binding only, no foreign code executed
        table[27]=reinterpret_cast<void*>(domain==P::Domain::Client?0x10177580:0x10177570);
        assert(!a.Bind(&object,0x10000000,domain));
        table[27]=reinterpret_cast<void*>(domain==P::Domain::Client?0x10177570:0x10177580);
        table[12]=reinterpret_cast<void*>(domain==P::Domain::Client?0x10177540:0x101774f0);
        assert(!a.Bind(&object,0x10000000,domain));
    }++groups;
    {Fake f;N::Adapter a(Calls(f));FakeFilter filter;filter.table=filterTable;
     D::S::TraceType type=D::S::TraceType::Everything;
     for(int i=0;i<4;++i){filter.type=i;assert(a.FilterType(&filter,type)&&int(type)==i);}
     assert(filter.types==4&&!a.Faulted());}++groups;
    {Fake f;N::Adapter a(Calls(f));FakeFilter filter;filter.table=filterTable;
     auto* entity=reinterpret_cast<void*>(0x87654321);
     assert(a.ShouldHit(&filter,entity,0xf004001)==D::S::Filter::Allow);
     assert(filter.entity==entity&&filter.mask==0xf004001&&filter.hits==1);
     filter.allow=false;assert(a.ShouldHit(&filter,entity,0x80000000)==D::S::Filter::Deny);
     assert(filter.mask==0x80000000&&!a.Faulted());}++groups;
    {Fake f;N::Adapter a(Calls(f));D::S::TraceType type=D::S::TraceType::WorldOnly;
     assert(a.FilterType(nullptr,type)&&type==D::S::TraceType::Everything);
     assert(a.ShouldHit(nullptr,reinterpret_cast<void*>(1),0)==D::S::Filter::Allow);
     assert(a.ShouldHit(nullptr,nullptr,0)==D::S::Filter::Unavailable);
     N::Adapter empty;type=D::S::TraceType::WorldOnly;assert(!empty.FilterType(nullptr,type)&&type==D::S::TraceType::WorldOnly); }++groups;
    {Fake f;N::Adapter a(Calls(f));FakeFilter filter;filter.table=filterTable;D::S::TraceType type=D::S::TraceType::EntitiesOnly;
     for(auto bad:{-1,4,INT_MAX}){filter.type=bad;assert(!a.FilterType(&filter,type)&&type==D::S::TraceType::EntitiesOnly);}
     assert(!a.Faulted());}++groups;
    {Fake f;N::Adapter a(Calls(f));D::S::TraceType type=D::S::TraceType::WorldOnly;
     assert(!a.FilterType(reinterpret_cast<void*>(1),type)&&type==D::S::TraceType::WorldOnly);
     FakeFilter filter;filter.table=reinterpret_cast<void**>(1);
     assert(a.ShouldHit(&filter,reinterpret_cast<void*>(1),1)==D::S::Filter::Unavailable);
     void* bad[2]{filterTable[0],nullptr};filter.table=bad;
     assert(!a.FilterType(&filter,type)&&!a.Faulted()&&filter.types==0&&filter.hits==0);}++groups;
    {Fake f;N::Adapter a(Calls(f));FakeFilter filter;void* table[]{filterTable[0],filterTable[1]};filter.table=table;
     filter.during=[&]{table[1]=nullptr;};D::S::TraceType type=D::S::TraceType::WorldOnly;
     assert(!a.FilterType(&filter,type)&&type==D::S::TraceType::WorldOnly&&!a.Faulted());
     table[1]=filterTable[1];filter.during=[&]{filter.table=filterTable;};
     assert(a.ShouldHit(&filter,reinterpret_cast<void*>(1),1)==D::S::Filter::Unavailable&&!a.Faulted());}++groups;
    for(bool hit:{false,true})
    {Fake f;N::Adapter a(Calls(f));FakeFilter filter;filter.table=filterTable;filter.nativeException=true;
     D::S::TraceType type=D::S::TraceType::WorldOnly;
     if(hit)assert(a.ShouldHit(&filter,reinterpret_cast<void*>(1),1)==D::S::Filter::Unavailable);
     else assert(!a.FilterType(&filter,type)&&type==D::S::TraceType::WorldOnly);
     assert(a.Faulted());filter.nativeException=false;assert(!a.FilterType(&filter,type));
     assert(a.ShouldHit(&filter,reinterpret_cast<void*>(1),1)==D::S::Filter::Unavailable);
     D::Hit out;assert(!a.Clip(Ray(),1,reinterpret_cast<void*>(1),out)&&f.clips==0);
     assert(filter.types+filter.hits==1);}++groups;
    {Fake f;N::Adapter a(Calls(f));FakeFilter filter;filter.table=filterTable;bool ok=true;
     std::thread other([&]{D::S::TraceType type=D::S::TraceType::WorldOnly;ok=a.FilterType(&filter,type);
         assert(a.ShouldHit(&filter,reinterpret_cast<void*>(1),1)==D::S::Filter::Unavailable);});other.join();
     assert(!ok&&filter.types==0&&filter.hits==0&&!a.Faulted());}++groups;
    {Fake f;N::Adapter a(Calls(f));FakeFilter filter;filter.table=filterTable;
     filter.during=[&]{assert(!a.Bind(&f,0x10000000,P::Domain::Client));};D::S::TraceType type=D::S::TraceType::WorldOnly;
     assert(a.FilterType(&filter,type)&&type==D::S::TraceType::Everything);
     assert(a.ShouldHit(&filter,reinterpret_cast<void*>(1),1)==D::S::Filter::Allow);
     D::Hit out;assert(a.Clip(Ray(),1,reinterpret_cast<void*>(1),out));}++groups;
    {Fake f;N::Adapter a(Calls(f));FakeFilter filter;filter.table=filterTable;f.damageGuard=true;
     filter.during=[&]{D::Hit out;assert(!a.Clip(Ray(),1,reinterpret_cast<void*>(1),out));};
     D::S::TraceType type=D::S::TraceType::WorldOnly;assert(!a.FilterType(&filter,type)&&a.Faulted()&&type==D::S::TraceType::WorldOnly);}++groups;
    std::printf("PortalDynamicNative: %u ABI/lifetime groups passed\n",groups);
}
