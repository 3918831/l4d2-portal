#define NOMINMAX
#include <Windows.h>
#include "../src/Portal/PortalDisplacement.h"
#include "../src/Portal/PortalLocalEnvironment.h"
#include <cassert>
#include <cstdio>
#include <deque>
namespace D=PortalDisplacement;
namespace E=PortalLocalEnvironment;
namespace N=PortalGroupNative;
namespace S=PortalStaticQuery;
struct Soup { unsigned char prefix[26]{}; unsigned short count=0; };
struct Model { std::uintptr_t table=0x12345678; };
struct Fake
{
    unsigned creates=0,adds=0,compiles=0,frees=0,destroys=0,fail=0;
    Soup soup;Model model;
};
void* __fastcall Create(void* self,void*){auto& f=*static_cast<Fake*>(self);++f.creates;return f.fail==1?nullptr:&f.soup;}
void __fastcall Add(void* self,void*,void* soup,const S::Q::Vec&,const S::Q::Vec&,const S::Q::Vec&,int material)
{auto& f=*static_cast<Fake*>(self);assert(soup==&f.soup&&material==0);++f.adds;if(f.fail!=2)++f.soup.count;}
void* __fastcall Compile(void* self,void*,void* soup,bool mopp)
{auto& f=*static_cast<Fake*>(self);assert(!mopp&&soup==&f.soup);++f.compiles;return f.fail==3?nullptr:&f.model;}
void __fastcall Free(void* self,void*,void* soup)
{auto& f=*static_cast<Fake*>(self);assert(soup==&f.soup);++f.frees;if(f.fail==4)RaiseException(0xe0424246,0,0,nullptr);}
void __fastcall Destroy(void* self,void*,void* model)
{auto& f=*static_cast<Fake*>(self);assert(model==&f.model);++f.destroys;}
N::Adapter Adapter(Fake& f)
{N::Adapter a;a.api=&f;a.modelVtable=f.model.table;a.soupCreate=reinterpret_cast<void*>(&Create);
 a.soupAdd=reinterpret_cast<void*>(&Add);a.soupCompile=reinterpret_cast<void*>(&Compile);a.soupDestroy=reinterpret_cast<void*>(&Free);
 a.destroy=reinterpret_cast<void*>(&Destroy);a.create=a.soupCreate;a.compile=a.soupCompile;return a;}
PortalStaticGeometry::Triangle Triangle()
{PortalStaticGeometry::Triangle t;t.points={S::G::V{-100,-100,0},{0,100,0},{100,-100,0}};
 t.source=4;t.primitive=7;t.contents=1;t.surface=300;t.surfaceBack=401;t.triangleFlags=(0x13<<6)|41;return t;}
int main()
{
    auto t=Triangle();
    assert(D::TraceFlags(1513)==23);
    for(unsigned flags=0;flags<32;++flags)for(unsigned plane=0;plane<64;++plane)
        assert(D::TraceFlags((flags<<6)|plane|0xf800)==flags);
    auto grouped=D::Build({t},true,S::G::World);
    assert(grouped.ready&&grouped.batches.size()==1);
    const auto& batch=grouped.batches[0];assert(batch.item.surfaces[0].props==401&&batch.item.surfaces[0].displacement==0x13);
    assert(batch.item.contentsKnown&&batch.item.contents==1&&batch.item.sourceIndex==4&&batch.triangles[0].primitive==7);
    assert(!D::Build({t},false,S::G::World).ready&&D::Build({},true,S::G::World).ready);
    auto other=t;other.primitive=8;other.triangleFlags=3<<6;other.flags=4;
    grouped=D::Build({t,other},true,S::G::Remote);assert(grouped.ready&&grouped.batches.size()==2);
    assert(!grouped.batches[1].item.hullEnabled&&grouped.batches[1].item.rayEnabled);
    other.flags=8|2;grouped=D::Build({other},true,S::G::World);assert(grouped.ready&&!grouped.batches[0].item.rayEnabled&&grouped.batches[0].item.hullEnabled);
    other=t;other.surfaceBack=-1;assert(!D::Build({other},true,S::G::World).ready);
    other=t;other.points[2]=other.points[0];assert(!D::Build({other},true,S::G::World).ready);
    assert(!D::Build({t,t},true,S::G::World).ready); // duplicate primitive is not another source
    {Fake f;auto a=Adapter(f);void* model=nullptr;assert(a.BuildTriangles({t},model)&&model==&f.model&&f.soup.count==1&&f.frees==1);
     assert(a.Release(model)&&!model&&f.destroys==1&&!a.poisoned);}
    for(unsigned stage=1;stage<=4;++stage)
    {Fake f;f.fail=stage;auto a=Adapter(f);void* model=nullptr;assert(!a.BuildTriangles({t},model)&&a.poisoned);
     const auto failure=a.failure;assert(failure.reason!=N::FailureReason::None&&!failure.ownershipKnown);
     const unsigned calls=f.creates+f.adds+f.compiles+f.frees;assert(!a.BuildTriangles({t},model)&&calls==f.creates+f.adds+f.compiles+f.frees);
     if(stage>1)assert(failure.soup==reinterpret_cast<std::uintptr_t>(&f.soup));}
    {Fake f;auto a=Adapter(f);void* model=nullptr;auto bad=t;bad.points[2]=bad.points[0];assert(!a.BuildTriangles({bad},model)&&!a.poisoned&&!f.creates);}
    {Fake f;E::Environment env(Adapter(f));E::Snapshot s;s.version={1,1};s.mapName="synthetic-terrain";s.calibrated=true;
     s.completeKinds={E::AllStatic,E::AllStatic};s.aperture={PortalApertureQuery::Rectangle(2,3),PortalApertureQuery::Rectangle(2,3)};
     s.models[0].triangles={t};bool saved=false;
     assert(env.Prepare(s,[&](const E::Snapshot& copy){saved=true;assert(!f.creates&&copy.models[0].triangles[0].surfaceBack==401);return true;})==E::Status::Ok);
     assert(saved&&env.Publish({1,1})==E::Status::Ok&&env.Retire()==E::Status::Ok&&f.destroys==1);}
    {S::Q::Ray ray;ray.start[2]=20;ray.delta[2]=-40;ray.isRay=ray.swept=1;
     S::Q::Trace hit;hit.normal[2]=1;hit.fraction=(20-.03125f)/40;hit.distance=.03125f;
     const auto fraction=hit.fraction;assert(D::ResolveTrace({t},ray,{},hit)&&hit.distance==0&&hit.fraction==fraction);
     ray.isRay=0;ray.extents[2]=8;hit.fraction=(20-8.03125f)/40;hit.distance=8.03125f;
     assert(D::ResolveTrace({t},ray,{},hit)&&hit.distance==0);
     S::G::Pose pose;pose.origin={100,200,10};pose.angles={0,90,0};pose.rotation=S::G::Rotation(pose.angles);
     ray.start[0]=100;ray.start[1]=200;ray.start[2]=30;hit.distance=18.03125f;
     assert(D::ResolveTrace({t},ray,pose,hit)&&hit.distance==10);}
    {S::Q::Ray ray;ray.start[0]=118;ray.start[1]=-100;ray.delta[0]=-20;ray.extents[0]=ray.extents[1]=ray.extents[2]=8;ray.swept=1;
     S::Q::Trace hit;hit.normal[0]=1;hit.fraction=.5f;hit.distance=108;
     assert(D::ResolveTrace({t},ray,{},hit)&&hit.distance==100);}
    {S::Q::Ray ray;ray.start[2]=20;ray.delta[2]=-40;ray.isRay=ray.swept=1;
     S::Q::Trace hit;hit.normal[2]=1;hit.fraction=(20-.03125f)/40;hit.distance=.03125f;const auto before=hit;
     auto adjacent=t;for(auto& p:adjacent.points)p.z=.05;assert(!D::ResolveTrace({t,adjacent},ray,{},hit)&&!std::memcmp(&before,&hit,sizeof hit));
     auto distant=t;for(auto& p:distant.points)p.x+=1000;assert(!D::ResolveTrace({distant},ray,{},hit));
     auto bad=t;bad.points[1]=bad.points[0];assert(!D::ResolveTrace({bad},ray,{},hit));
     hit.startsolid=hit.allsolid=1;const auto solid=hit;
     assert(D::ResolveTrace({t},ray,{},hit)&&!std::memcmp(&solid,&hit,sizeof hit));}
    puts("Portal displacement: 15 behavior groups passed.");
}
