#define NOMINMAX
#include <Windows.h>
#include "../src/Portal/PortalStaticQueryOwner.h"
#include "../src/Portal/PortalDisplacement.h"
#include <deque>
#include <cstdio>
#include <cstring>
namespace E=PortalLocalEnvironment;namespace O=PortalStaticQueryOwner;namespace S=PortalStaticQuery;namespace G=S::G;namespace Q=S::Q;namespace N=PortalGroupNative;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
struct Model{unsigned table=0x12345678;bool alive=true;};struct Soup{unsigned char pad[26]{};unsigned short count=0;};
struct Native{std::deque<Model> models;Soup soup;unsigned built=0,destroyed=0,queries=0,soups=0,frees=0;};
struct Poly{void* unused;const G::Vertex* v;const G::Line* l;const G::Ref* r;const G::Polygon* p;unsigned short nv,nl,nr,np;};
static void* __fastcall Create(void* self,void*,const Poly&){return self;}
static void* Allocate(Native& n){n.models.push_back({});++n.built;return &n.models.back();}
static void* __fastcall Compile(void* self,void*,void**,int){return Allocate(*static_cast<Native*>(self));}
static void __fastcall Destroy(void* self,void*,void* model){auto& n=*static_cast<Native*>(self);auto& m=*static_cast<Model*>(model);if(!m.alive)std::abort();m.alive=false;++n.destroyed;}
static void __fastcall Trace(void* self,void*,const Q::Ray& ray,void*,const Q::Vec&,const Q::Vec&,void* out)
{++static_cast<Native*>(self)->queries;auto& t=*static_cast<Q::Trace*>(out);t={};for(unsigned i=0;i<3;++i){t.start[i]=ray.start[i]+ray.offset[i];t.end[i]=t.start[i]+ray.delta[i];}}
static void* __fastcall SoupCreate(void* self,void*){auto& n=*static_cast<Native*>(self);++n.soups;n.soup={};return &n.soup;}
static void __fastcall SoupAdd(void*,void*,void* soup,const Q::Vec&,const Q::Vec&,const Q::Vec&,int){++static_cast<Soup*>(soup)->count;}
static void* __fastcall SoupCompile(void* self,void*,void*,bool){return Allocate(*static_cast<Native*>(self));}
static void __fastcall SoupDestroy(void* self,void*,void*){++static_cast<Native*>(self)->frees;}
static N::Adapter Adapter(Native& n)
{N::Adapter a;a.api=&n;a.modelVtable=0x12345678;a.create=(void*)&Create;a.compile=(void*)&Compile;a.destroy=(void*)&Destroy;a.trace=(void*)&Trace;
 a.soupCreate=(void*)&SoupCreate;a.soupAdd=(void*)&SoupAdd;a.soupCompile=(void*)&SoupCompile;a.soupDestroy=(void*)&SoupDestroy;return a;}
static Q::Ray Ray(){Q::Ray r;r.start[2]=20;r.delta[2]=-40;r.extents[0]=.0002f;r.extents[1]=.0004f;r.extents[2]=.0006f;r.isRay=r.swept=1;return r;}
struct Fixture
{
 E::Snapshot input;S::Scene scene;S::Request request;
 Fixture(unsigned flags=0)
 {
  input.version={1,1};input.mapName="tiny-terrain";input.calibrated=true;input.completeKinds={7,7};input.aperture={PortalApertureQuery::Rectangle(60,80),PortalApertureQuery::Rectangle(60,80)};
  input.models.resize(2);input.models[0].pieces={G::Box({-500,-60,-80},{-100,60,80})};PortalStaticGeometry::Triangle t;
  t.points={G::V{-16,-16,0},{0,16,0},{16,-16,0}};t.source=4;t.primitive=9;t.contents=1;t.surface=17;t.surfaceBack=300;t.triangleFlags=23<<6;t.flags=flags;input.models[1].triangles={t};
  scene.version={1,1};scene.calibrated=true;scene.aperture=input.aperture;scene.coverage[0]=scene.coverage[1]={S::All,{{-1024,-1024,-1024},{1024,1024,1024}}};
  S::Item hole;hole.model=0;hole.group=G::Hole;hole.kind=S::Kind::Guide;scene.items.push_back(hole);
  auto batches=PortalDisplacement::Build({t},true,G::World);if(!batches.ready)std::abort();batches.batches[0].item.model=1;scene.items.push_back(batches.batches[0].item);
  request.version={1,1};request.mask=1;request.world={PortalStaticMetadata::Domain::Client,1,0x1234};request.ray=Ray();
 }
};
static bool Prepare(O::Owner& owner,const Fixture& f)
{return owner.Prepare(f.input,f.scene,[](const E::Snapshot&,const S::Scene&){return true;})==E::Status::Ok&&owner.Publish({1,1})==E::Status::Ok;}
static bool Warm(O::Owner& owner,unsigned& triangles)
{for(unsigned i=0;i<3;++i){auto p=owner.PrepareValueNext({1,1},[]{return true;},[&](const E::Snapshot& saved,const E::ValuePreparation& p){
 if(p.triangles){if(p.triangles!=saved.models[p.model].triangles.size()||p.pieces||p.vertices!=3*p.triangles)return false;triangles+=p.triangles;}return true;});
 if(p.status==E::ValueStatus::Idle)return true;if(p.status!=E::ValueStatus::Ready)return false;}return false;}
int main()
{
 unsigned groups=0;
 {Fixture f;Native n;O::Owner owner(Adapter(n));CHECK(Prepare(owner,f));CHECK(owner.Query(f.request).status==S::Status::Unavailable);
  unsigned triangles=0;CHECK(Warm(owner,triangles)&&triangles==1&&owner.LastReport().valuesQueued==2&&!n.queries);
  const auto hit=owner.Query(f.request);CHECK(hit.status==S::Status::CompleteStatic&&hit.trace.fraction<1&&hit.selected==1);
  CHECK(hit.value.adapted&&hit.value.triangles&&hit.value.piece==0&&hit.valueQueries==2&&!hit.value.generatedSurface);
  CHECK(hit.trace.normal[2]==1&&hit.trace.distance==0&&hit.trace.surfaceProps==300&&hit.trace.disp==23&&hit.trace.contents==1&&hit.trace.entity==0x1234);
  f.request.ray.start[2]=.0002f;f.request.ray.delta[2]=0;f.request.ray.swept=0;const auto overlap=owner.Query(f.request);
  CHECK(overlap.status==S::Status::CompleteStatic&&overlap.trace.startsolid&&overlap.trace.allsolid&&overlap.trace.left==0&&overlap.trace.surfaceProps==0&&overlap.trace.disp==0&&overlap.surfaceName=="**empty**"&&overlap.value.triangles);
  CHECK(!n.queries&&owner.Retire()==E::Status::Ok&&n.built==2&&n.destroyed==2&&n.soups==1&&n.frees==1);++groups;}
 {for(unsigned flag:{4u,8u}){Fixture f(flag);Native n;O::Owner owner(Adapter(n));CHECK(Prepare(owner,f));owner.Query(f.request);unsigned count=0;CHECK(Warm(owner,count)&&count==1);
   const auto hit=owner.Query(f.request);CHECK(hit.status==S::Status::CompleteStatic&&(hit.trace.fraction<1)==(flag==4));
   f.request.mask=2;const auto excluded=owner.Query(f.request);CHECK(excluded.status==S::Status::CompleteStatic&&excluded.trace.fraction==1&&!excluded.value.adapted);}
  ++groups;}
 {Fixture f;Native n;O::Owner owner(Adapter(n));CHECK(Prepare(owner,f));owner.Query(f.request);unsigned count=0;CHECK(Warm(owner,count));
  CHECK(owner.Retire()==E::Status::Ok&&owner.Query(f.request).status!=S::Status::CompleteStatic&&n.built==n.destroyed);++groups;}
 std::printf("PortalTerrainOwner: %u groups passed.\n",groups);
}
