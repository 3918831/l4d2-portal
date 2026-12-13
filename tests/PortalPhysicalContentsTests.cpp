#include "../src/Portal/PortalPhysicalTraceValue.h"
#include "fixtures/PortalConvexSweepOracle.h"
#include <cstdio>
#include <cstring>
#include <cmath>
namespace V=PortalPhysicalTraceValue;namespace G=V::G;namespace Q=V::Q;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
static Q::Ray Ray(G::V start,G::V end,G::V half={})
{Q::Ray r;double d=0,e=0;for(unsigned i=0;i<3;++i){r.start[i]=float(start[i]);r.delta[i]=float(end[i]-start[i]);r.extents[i]=float(half[i]);d+=double(r.delta[i])*r.delta[i];e+=double(r.extents[i])*r.extents[i];}
 r.offset[0]=3;r.offset[1]=-4;r.offset[2]=5;r.isRay=e<1e-6;r.swept=d!=0;return r;}
int main()
{
 unsigned groups=0,independent=0;const std::vector<G::Piece> pieces{G::Box({-20,-3,-4},{-16,3,4}),G::Box({-2,-3,-4},{2,3,4}),G::Box({16,-3,-4},{20,3,4})};
 std::vector<std::vector<G::Vertex>> input;for(const auto& p:pieces)input.push_back(p.vertices);const std::vector<Q::Word> contents{1,2,0x80000000u};V::Model model;
 CHECK(V::PrepareContents(input,contents,model));const auto ray=Ray({-40,0,0},{40,0,0},{1,2,3});
 {V::Result clear;CHECK(V::QueryContents(model,{},ray,0,clear));CHECK(clear.trace.fraction==1&&!clear.trace.contents&&clear.piece==UINT32_MAX);
  CHECK(clear.piecesFiltered==3&&clear.piecesTested==0);++groups;}
 {for(unsigned i=0;i<3;++i){V::Result hit;const auto before=ray;CHECK(V::QueryContents(model,{},ray,contents[i],hit));
   CHECK(hit.trace.fraction<1&&hit.piece==i&&hit.trace.contents==contents[i]&&!hit.trace.startsolid&&hit.piecesTested==1&&hit.piecesFiltered==2);
   CHECK(!std::memcmp(&before,&ray,sizeof(ray))&&hit.trace.start[0]==-37&&hit.trace.start[1]==-4&&hit.trace.start[2]==5);}
  ++groups;}
 {V::Result near;CHECK(V::QueryContents(model,{},ray,0xffffffffu,near)&&near.piece==0);
  V::Result reverse;CHECK(V::QueryContents(model,{},Ray({40,0,0},{-40,0,0},{1,2,3}),3,reverse)&&reverse.piece==1);++groups;}
 {const auto inside=Ray({-18,0,0},{40,0,0},{.0002,.0004,.0006});V::Result excluded,included;
  CHECK(V::QueryContents(model,{},inside,2,excluded)&&excluded.piece==1&&!excluded.trace.startsolid&&excluded.trace.fraction>0);
  CHECK(V::QueryContents(model,{},inside,1,included)&&included.piece==0&&included.trace.startsolid&&included.trace.allsolid&&!included.trace.left&&included.trace.fraction==0&&included.trace.contents==1);++groups;}
 {V::Model overlap;CHECK(V::PrepareContents({input[1],input[1]},{3,0x80000002u},overlap));
  V::Result first,second;CHECK(V::QueryContents(overlap,{},ray,2,first)&&first.piece==0&&first.trace.contents==3);
  CHECK(V::QueryContents(overlap,{},ray,0x80000000u,second)&&second.piece==1&&second.trace.contents==0x80000002u);
  const auto still=Ray({0,0,0},{0,0,0});CHECK(V::QueryContents(overlap,{},still,2,first)&&first.piece==0&&first.trace.startsolid&&first.trace.contents==3);++groups;}
 {V::Model empty;CHECK(V::PrepareContents(input,{0,0,0},empty));V::Result r;CHECK(V::QueryContents(empty,{},ray,0xffffffffu,r)&&r.trace.fraction==1&&!r.trace.contents);
  CHECK(V::QueryContents(empty,{},Ray({0,0,0},{0,0,0}),0xffffffffu,r)&&!r.trace.startsolid);++groups;}
 {V::Result before,after;CHECK(V::QueryContents(model,{},ray,2,before));
  CHECK(!V::PrepareContents(input,{1,2},model)&&!V::PrepareContents(input,{1,2,3,4},model));
  CHECK(!V::PrepareContents({{}},{1},model)&&!V::PrepareContents({}, {},model));
  CHECK(V::QueryContents(model,{},ray,2,after)&&before.piece==after.piece&&before.trace.fraction==after.trace.fraction&&after.trace.contents==2);++groups;}
 {V::Result r;r.trace.fraction=.8125f;r.piece=89;auto invalid=ray;invalid.extents[0]=-1;
  CHECK(!V::QueryContents(model,{},invalid,0,r)&&r.trace.fraction==.8125f&&r.piece==89);++groups;}
 {V::Model uniform;CHECK(V::Prepare(input,uniform));V::Result regular,masked,zero;
  CHECK(V::Query(uniform,{},ray,regular)&&V::QueryContents(uniform,{},ray,1,masked)&&!std::memcmp(&regular.trace,&masked.trace,sizeof(Q::Trace))&&regular.piece==masked.piece);
  CHECK(V::QueryContents(uniform,{},ray,2,zero)&&zero.trace.fraction==1&&!zero.trace.contents);++groups;}
 {auto vertices=input;auto words=contents;V::Model copied;CHECK(V::PrepareContents(vertices,words,copied));words[1]=0;for(auto& p:vertices[1])p.x+=500;
  V::Result r;CHECK(V::QueryContents(copied,{},ray,2,r)&&r.piece==1&&r.trace.contents==2&&r.trace.fraction<.5f);++groups;}
 {for(const auto angles:std::vector<G::V>{{0,0,0},{17,31,22}})for(const auto half:std::vector<G::V>{{0,0,0},{.0002,.0004,.0006},{1,2,3}})
  for(unsigned mask:{0u,1u,2u,3u,4u,0x80000000u,0x80000002u,0xffffffffu})
  for(int x=-1;x<=1;++x)for(int y=-1;y<=1;++y)for(int z=-1;z<=1;++z)
  {
   if(!x&&!y&&!z)continue;G::Pose pose;pose.angles=angles;pose.rotation=G::Rotation(angles);pose.origin={13,-7,11};const G::V d{double(x),double(y),double(z)};
   const auto r=Ray(G::Add(pose.origin,G::Scale(d,-40)),G::Add(pose.origin,G::Scale(d,40)),half);auto still=r;for(auto& v:still.delta)v=0;still.swept=0;
   bool hit=false,initial=false;for(unsigned i=0;i<3;++i)if(mask&contents[i]){hit=hit||ConvexOracle::Query(pieces[i].planes,pose,r,1e-10).hit;initial=initial||ConvexOracle::Query(pieces[i].planes,pose,still,1e-10).hit;}
   V::Result actual;CHECK(V::QueryContents(model,pose,r,mask,actual));CHECK((actual.trace.fraction<1||actual.trace.startsolid)==hit&&bool(actual.trace.startsolid)==initial);
   CHECK(!hit||(actual.piece<3&&(contents[actual.piece]&mask)&&actual.trace.contents==contents[actual.piece]));++independent;
  }++groups;}
 std::printf("PortalPhysicalContents: %u groups; independentFiltered4D=%u passed.\n",groups,independent);
}
