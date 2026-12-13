#define NOMINMAX
#include "fixtures/PortalProductionEnvironmentFixture.h"
#include <cstring>
#include <cmath>
#include "../src/Portal/PortalBrushMetadata.h"
#include "../src/Portal/PortalFloatValue.h"
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
static E::Snapshot Input(unsigned pair=1)
{
 E::Snapshot s;s.version={1,pair};s.mapName="saved-convexes";s.calibrated=true;s.completeKinds={E::AllStatic,E::AllStatic};
 s.aperture={PortalApertureQuery::Rectangle(2,3),PortalApertureQuery::Rectangle(2,3)};
 s.models[0].pieces={G::Box({-5,-7,-11},{12,13,17})};s.models[3]=s.models[0];return s;
}
static S::Q::Ray Tiny()
{S::Q::Ray r;r.start[0]=-50;r.start[1]=13.0002f;r.start[2]=3;r.delta[0]=100;r.swept=r.isRay=1;r.extents[0]=.0002f;r.extents[1]=.0004f;r.extents[2]=.0006f;return r;}
static bool Save(const E::Snapshot&){return true;}
static bool Current(){return true;}
static bool Persist(const E::Snapshot& s,const E::ValuePreparation& p){return s.version.map==p.version.map&&s.version.pair==p.version.pair&&p.model<s.models.size();}
int main()
{
 unsigned groups=0;
 {Native n;E::Environment env(Adapter(n));auto source=Input();CHECK(env.Prepare(source,Save)==E::Status::Ok&&env.Publish({1,1})==E::Status::Ok);
  const auto ray=Tiny(),original=ray;S::Q::Trace out;out.fraction=.9f;E::ValueReceipt receipt;receipt.piece=99;
  CHECK(env.QueryModelAt({1,1},3,ray,{},{},out,&receipt)==E::Status::VolumeUnavailable&&out.fraction==.9f&&receipt.piece==99&&!n.queries);
  CHECK(env.LastReport().valuesQueued==2&&!env.LastReport().valuesPrepared);
  unsigned saves=0;bool savedIdentity=false;const auto prepared=env.PrepareValueNext({1,1},Current,[&](const E::Snapshot& saved,const E::ValuePreparation& p){
   ++saves;savedIdentity=p.model==3&&p.pieces==1&&p.vertices==8&&p.status==E::ValueStatus::Ready;source.models[3].pieces.clear();return savedIdentity&&Persist(saved,p);});
  CHECK(prepared.status==E::ValueStatus::Ready&&prepared.model==3&&saves==1&&savedIdentity&&env.LastReport().valuesPrepared==1);
  CHECK(env.QueryModelAt({1,1},3,ray,{},{},out,&receipt)==E::Status::Ok&&out.fraction<1&&receipt.used&&receipt.piece==0&&!n.queries);
  CHECK(!std::memcmp(&ray,&original,sizeof(ray))&&env.LastReport().valueQueries==1);
  CHECK(env.PrepareValueNext({1,1},Current,Persist).status==E::ValueStatus::Ready);
  CHECK(env.PrepareValueNext({1,1},Current,Persist).status==E::ValueStatus::Idle);
  auto point=ray;for(auto& e:point.extents)e=0;
  CHECK(env.QueryModelAt({1,1},3,point,{},{},out,&receipt)==E::Status::Ok&&!receipt.used&&n.queries==1);
  CHECK(env.Retire()==E::Status::Ok&&n.built==n.destroyed);
  CHECK(env.QueryModelAt({1,1},3,ray,{},{},out)==E::Status::Inactive);++groups;}
 {Native n;E::Environment env(Adapter(n));CHECK(env.Prepare(Input(),Save)==E::Status::Ok&&env.Publish({1,1})==E::Status::Ok);
  unsigned saves=0;CHECK(env.PrepareValueNext({1,1},Current,[&](const E::Snapshot&,const E::ValuePreparation&){++saves;return true;}).status==E::ValueStatus::Idle&&!saves);
  auto ray=Tiny();ray.isRay=0;S::Q::Trace out;out.fraction=.8f;
  CHECK(env.QueryModel({1,1},3,ray,out)==E::Status::InvalidQuery&&out.fraction==.8f&&!env.LastReport().valuesQueued&&!n.queries);++groups;}
 {Native n;E::Environment env(Adapter(n));CHECK(env.Prepare(Input(),Save)==E::Status::Ok&&env.Publish({1,1})==E::Status::Ok);
  S::Q::Trace out;CHECK(env.QueryModel({1,1},3,Tiny(),out)==E::Status::VolumeUnavailable);
  CHECK(env.PrepareValueNext({1,1},Current,[](const E::Snapshot&,const E::ValuePreparation&){return false;}).status==E::ValueStatus::Unavailable);
  CHECK(env.LastReport().valuesFailed==1&&env.LastReport().valuesPrepared==0);
  CHECK(env.PrepareValueNext({1,1},Current,Persist).model==0&&env.PrepareValueNext({1,1},Current,Persist).status==E::ValueStatus::Idle);
  CHECK(env.QueryModel({1,1},3,Tiny(),out)==E::Status::VolumeUnavailable&&!n.queries);
  auto point=Tiny();for(auto& e:point.extents)e=0;CHECK(env.QueryModel({1,1},3,point,out)==E::Status::Ok&&n.queries==1);++groups;}
 {Native n;E::Environment env(Adapter(n));CHECK(env.Prepare(Input(),Save)==E::Status::Ok&&env.Publish({1,1})==E::Status::Ok);
  S::Q::Trace out;CHECK(env.QueryModel({1,1},3,Tiny(),out)==E::Status::VolumeUnavailable);E::Status retired=E::Status::Ok;
  const auto result=env.PrepareValueNext({1,1},Current,[&](const E::Snapshot&,const E::ValuePreparation&){retired=env.Retire();return true;});
  CHECK(retired==E::Status::Pending&&result.status==E::ValueStatus::Stale&&env.CurrentPhase()==E::Phase::Empty&&n.built==n.destroyed&&!env.LastReport().valuesPrepared);
  CHECK(env.Prepare(Input(2),Save)==E::Status::Ok&&env.Publish({1,2})==E::Status::Ok);
  CHECK(env.QueryModel({1,1},3,Tiny(),out)==E::Status::StaleVersion&&env.QueryModel({1,2},3,Tiny(),out)==E::Status::VolumeUnavailable);++groups;}
 {Native n;E::Environment env(Adapter(n));CHECK(env.Prepare(Input(),Save)==E::Status::Ok&&env.Publish({1,1})==E::Status::Ok);
  S::Q::Trace out;CHECK(env.QueryModel({1,1},3,Tiny(),out)==E::Status::VolumeUnavailable);
  bool nested=true;unsigned currentCalls=0;
  const auto result=env.PrepareValueNext({1,1},[&]{++currentCalls;nested=nested&&env.PrepareValueNext({1,1},Current,Persist).status==E::ValueStatus::Busy;return true;},Persist);
  CHECK(result.status==E::ValueStatus::Ready&&nested&&currentCalls==3&&!n.queries);++groups;}
 {Native n;E::Environment env(Adapter(n));CHECK(env.Prepare(Input(),Save)==E::Status::Ok&&env.Publish({1,1})==E::Status::Ok);
  S::Q::Trace out;CHECK(env.QueryModel({1,1},3,Tiny(),out)==E::Status::VolumeUnavailable);
  CHECK(env.PrepareValueNext({1,1},Current,Persist).status==E::ValueStatus::Ready);
  n.fail=true;auto point=Tiny();for(auto& e:point.extents)e=0;
  CHECK(env.QueryModel({1,1},3,point,out)==E::Status::NativeFailed&&env.CurrentPhase()==E::Phase::Poisoned);
  out.fraction=.8f;CHECK(env.QueryModel({1,1},3,Tiny(),out)==E::Status::NativeFailed&&out.fraction==.8f);
  CHECK(env.PrepareValueNext({1,1},Current,Persist).status==E::ValueStatus::Unavailable&&n.queries==1);++groups;}
 {Native n;E::Environment env(Adapter(n));CHECK(env.Prepare(Input(),Save)==E::Status::Ok&&env.Publish({1,1})==E::Status::Ok);
  S::Q::Trace out;CHECK(env.QueryModel({1,1},3,Tiny(),out)==E::Status::VolumeUnavailable);
  E::ValueStatus prepared=E::ValueStatus::Ready;E::Status queried=E::Status::Ok;
  std::thread other([&]{prepared=env.PrepareValueNext({1,1},Current,Persist).status;queried=env.QueryModel({1,1},3,Tiny(),out);});other.join();
  CHECK(prepared==E::ValueStatus::WrongThread&&queried==E::Status::WrongThread&&!env.LastReport().valuesPrepared&&!n.queries);++groups;}
 {Native n;E::Environment env(Adapter(n));auto input=Input();for(auto& vertex:input.models[3].pieces[0].vertices)vertex.z=0;
  CHECK(env.Prepare(input,Save)==E::Status::Ok&&env.Publish({1,1})==E::Status::Ok);S::Q::Trace out;
  CHECK(env.QueryModel({1,1},3,Tiny(),out)==E::Status::VolumeUnavailable);bool savedFailure=false;
  const auto failed=env.PrepareValueNext({1,1},Current,[&](const E::Snapshot&,const E::ValuePreparation& p){savedFailure=p.status==E::ValueStatus::Unavailable;return true;});
  CHECK(failed.status==E::ValueStatus::Unavailable&&savedFailure&&env.LastReport().valuesFailed==1);
  CHECK(env.PrepareValueNext({1,1},Current,Persist).model==0&&env.PrepareValueNext({1,1},Current,Persist).status==E::ValueStatus::Idle);++groups;}
 {Native n;E::Environment env(Adapter(n));CHECK(env.Prepare(Input(),Save)==E::Status::Ok&&env.Publish({1,1})==E::Status::Ok);
  S::Q::Trace out;CHECK(env.QueryModel({1,1},3,Tiny(),out)==E::Status::VolumeUnavailable);unsigned saves=0,currentCalls=0;
  const auto result=env.PrepareValueNext({1,1},[&]{return ++currentCalls<2;},[&](const E::Snapshot&,const E::ValuePreparation&){++saves;return true;});
  CHECK(result.status==E::ValueStatus::Stale&&saves==0&&env.LastReport().valuesPrepared==0);
  CHECK(env.QueryModel({1,1},3,Tiny(),out)==E::Status::VolumeUnavailable);++groups;}
 {Fixture f;f.Select();auto call=f.Call();call.request.ray=Tiny();call.request.ray.start[0]=20;call.request.ray.start[1]=0;call.request.ray.start[2]=0;call.request.ray.delta[0]=40;
  auto query=[&]{A::CommandScope scope(f.gate,f.player,f.execution);return f.environment.Static(f.gate,scope.Get(),call,{},f.Live());};
  const auto cold=query();CHECK(cold.status==S::Status::Unavailable&&!f.native.queries);
  unsigned prepared=0;for(unsigned i=0;i<2048;++i){const auto result=f.environment.PrepareValues(f.environment.Bound().query,f.Live(),Persist);
   if(result.status==E::ValueStatus::Idle)break;CHECK(result.status==E::ValueStatus::Ready);++prepared;}
  CHECK(prepared&&prepared==f.environment.LastReport().valuesQueued);
  const auto hit=query();CHECK(hit.status==S::Status::CompleteStatic&&hit.trace.fraction<1&&hit.value.adapted&&!hit.value.generatedSurface);
  CHECK(hit.value.piece==0&&hit.valueQueries>=2&&hit.trace.contents==1&&hit.trace.surfaceProps==17&&hit.trace.entity==1234&&!f.native.queries);
  f.store.Revoke();CHECK(query().status!=S::Status::CompleteStatic);++groups;}
 {Fixture f;f.Select();auto call=f.Call();call.request.ray=Tiny();
  A::CommandScope scope(f.gate,f.player,f.execution);bool guarded=false;PortalStaticQueryOwner::Callbacks callbacks;
  callbacks.current=[&]{guarded=f.environment.PrepareValues(f.environment.Bound().query,f.Live(),Persist).status==E::ValueStatus::Busy;return true;};
  CHECK(f.environment.Static(f.gate,scope.Get(),call,callbacks,f.Live()).status==S::Status::Unavailable&&guarded&&!f.native.queries);++groups;}
 {namespace B=PortalBrushMetadata;namespace PV=PortalPhysicalTraceValue;
  std::vector<G::Piece> pieces{G::Box({-5,-7,-11},{12,13,17},17),G::Box({-5,-7,-11},{12.05,13,17},17)};
  S::Item item;item.kind=S::Kind::Brush;item.contentsKnown=true;item.contents=1;item.sourceIndex=17;item.surfaceMap=1;
  for(unsigned i=0;i<12;++i)item.surfaces.push_back({true,"saved-face-"+std::to_string(i),static_cast<std::uint16_t>(100+i),0,0});
  for(unsigned piece=0;piece<2;++piece){std::vector<S::Item::Face> faces;for(unsigned i=0;i<6;++i)faces.push_back({piece*6+i,false});item.faces.push_back(faces);}
  PV::Model model;CHECK(PV::Prepare({pieces[0].vertices,pieces[1].vertices},model));auto ray=Tiny();ray.start[0]=20;ray.start[1]=3;ray.delta[0]=-40;
  PV::Result hit;CHECK(PV::Query(model,{},ray,hit)&&hit.piece==1&&hit.trace.fraction<1);bool generated=true;
  CHECK(B::ResolveValue(pieces,item,ray,{},hit.piece,hit.feature,hit.trace,generated)==6&&!generated&&hit.trace.normal[0]==1);
  const auto saved=hit.trace;generated=true;CHECK(B::ResolveValue(pieces,item,ray,{},2,hit.feature,hit.trace,generated)==UINT32_MAX&&generated&&!std::memcmp(&saved,&hit.trace,sizeof(saved)));++groups;}
 {namespace B=PortalBrushMetadata;namespace PV=PortalPhysicalTraceValue;
  const auto piece=G::Box({-5,-7,-11},{12,13,17},17);S::Item item;item.kind=S::Kind::Brush;item.contentsKnown=true;item.contents=1;item.sourceIndex=17;item.surfaceMap=1;
  std::vector<S::Item::Face> faces;for(unsigned i=0;i<6;++i){item.surfaces.push_back({true,"saved-face-"+std::to_string(i),static_cast<std::uint16_t>(200+i),0,0});faces.push_back({i,false});}item.faces={faces};
  PV::Model model;CHECK(PV::Prepare({piece.vertices},model));G::Pose pose;pose.angles={17,31,22};pose.rotation=G::Rotation(pose.angles);unsigned found=0;
  for(auto vertex:piece.vertices)for(int sign:{-1,1}){const auto at=G::Apply(pose.rotation,{vertex.x,vertex.y,vertex.z});auto ray=Tiny();
   for(unsigned i=0;i<3;++i){ray.start[i]=float(at[i]);ray.delta[i]=0;}ray.start[0]+=64*sign;ray.delta[0]=float(-128*sign);PV::Result hit;
   CHECK(PV::Query(model,pose,ray,hit));if(hit.trace.fraction==1||hit.trace.startsolid||hit.feature.kind==PortalConvexSweep::Kind::Face)continue;
   bool generated=false;CHECK(B::ResolveValue({piece},item,ray,pose,hit.piece,hit.feature,hit.trace,generated)==0&&generated);
   CHECK(std::fabs(hit.trace.distance-hit.feature.distance)<1e-5);++found;}
  CHECK(found>0);++groups;}
 {namespace B=PortalBrushMetadata;namespace PV=PortalPhysicalTraceValue;namespace F=PortalFloatValue;
  auto piece=G::Box({-5,-7,-11},{12,13,17},17);CHECK(PortalStaticGeometry::TransformConvex(piece,G::Rotation({17,31,22}),{23,-19,7},piece));
  S::Item item;item.kind=S::Kind::Brush;item.contentsKnown=true;item.contents=1;item.sourceIndex=17;item.surfaceMap=1;
  std::vector<S::Item::Face> faces;for(unsigned i=0;i<6;++i){item.surfaces.push_back({true,"face-"+std::to_string(i),static_cast<std::uint16_t>(200+i),0,0});faces.push_back({i,false});}item.faces={faces};
  PV::Model model;CHECK(PV::Prepare({piece.vertices},model));const auto center=G::Add(G::Apply(G::Rotation({17,31,22}),{3.5,3,3}),{23,-19,7});unsigned contacts=0;
  for(int x=-1;x<=1;++x)for(int y=-1;y<=1;++y)for(int z=-1;z<=1;++z){if(!x&&!y&&!z)continue;auto ray=Tiny();const int direction[]{x,y,z};
   for(unsigned i=0;i<3;++i){ray.start[i]=float(center[i]+direction[i]*100.);ray.delta[i]=float(-direction[i]*200.);}PV::Result hit;
   CHECK(PV::Query(model,{},ray,hit)&&hit.trace.fraction<1&&!hit.trace.startsolid);const auto before=hit.trace;bool generated=false;
   CHECK(B::ResolveValue({piece},item,ray,{},hit.piece,hit.feature,hit.trace,generated)!=UINT32_MAX);
   CHECK(!std::memcmp(before.normal,hit.trace.normal,sizeof(before.normal))&&hit.trace.distance==F::Rounded(hit.feature.distance));
   CHECK(hit.feature.kind==PortalConvexSweep::Kind::Face||generated);++contacts;}
  CHECK(contacts==26);++groups;}
 std::printf("PortalPhysicalOwner: %u groups passed.\n",groups);
}
