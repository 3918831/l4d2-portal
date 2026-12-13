#include "../src/Portal/PortalConvexSweep.h"
#include "fixtures/PortalTriangleOracle.h"
#include "../src/Portal/PortalFloatValue.h"
#include <cstdio>
#include <cmath>
#include <cstring>
#include <xmmintrin.h>
namespace C=PortalConvexSweep;namespace G=C::G;namespace Q=C::Q;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
static Q::Ray Ray(G::V start,G::V delta,G::V half)
{Q::Ray r;double d=0,e=0;for(unsigned i=0;i<3;++i){r.start[i]=float(start[i]);r.delta[i]=float(delta[i]);r.extents[i]=float(half[i]);d+=double(r.delta[i])*r.delta[i];e+=double(r.extents[i])*r.extents[i];}r.isRay=e<1e-6;r.swept=d!=0;return r;}
int main()
{
 unsigned groups=0;const std::array<G::Vertex,3> triangle{{{-16,-16,0},{0,16,0},{16,-16,0}}};C::Shape shape;
 CHECK(C::PrepareTriangle(triangle,shape));
 {for(int sign:{-1,1}){auto ray=Ray({0,0,20.*sign},{0,0,-40.*sign},{.0002,.0004,.0006});C::Result r;
  CHECK(C::Sweep(shape,{},ray,r)&&r.intersects&&!r.startInside&&std::fabs(r.enter-(20.-double(ray.extents[2]))/40.)<1e-12);
  CHECK(r.contact.normal.z==sign&&r.contact.distance==0&&r.contact.kind==C::Kind::Face);}
  ++groups;}
 {auto ray=Ray({16.0001,-16,20},{0,0,-40},{.0002,.0004,.0006});C::Result r;CHECK(C::Sweep(shape,{},ray,r)&&r.intersects);
  for(auto& e:ray.extents)e=0;CHECK(C::Sweep(shape,{},ray,r)&&!r.intersects);
  CHECK(!C::Sweep(shape,{},ray,r,4096,C::Axes::PointFaces));++groups;}
 {for(double z:{-.0002,0.,.0002}){auto ray=Ray({0,0,z},{0,0,0},{.0002,.0004,.0006});C::Result r;CHECK(C::Sweep(shape,{},ray,r)&&r.startInside&&r.intersects);}
  auto bad=triangle;bad[2]=bad[0];CHECK(!C::PrepareTriangle(bad,shape));C::Result r;CHECK(C::Sweep(shape,{},Ray({0,0,20},{0,0,-40},{1,2,3}),r)&&r.intersects);++groups;}
 unsigned cases=0;for(G::V angles:std::vector<G::V>{{0,0,0},{17,31,22},{0,45,0},{70,-29,-11}})
 {
  G::Pose pose;pose.angles=angles;pose.rotation=G::Rotation(angles);pose.origin={13,-7,11};
  const auto center=G::Add(G::Apply(pose.rotation,{0,-4,0}),pose.origin);
  for(G::V half:std::vector<G::V>{{0,0,0},{.0002,.0004,.0006},{1,2,3}})
  for(int x=-1;x<=1;++x)for(int y=-1;y<=1;++y)for(int z=-1;z<=1;++z)
  {if(!x&&!y&&!z)continue;G::V direction{double(x),double(y),double(z)};const auto ray=Ray(G::Add(center,G::Scale(direction,40)),G::Scale(direction,-80),half);
   C::Result got;CHECK(C::Sweep(shape,pose,ray,got));const auto expected=TriangleOracle::Query(triangle,pose,ray);++cases;
   CHECK(got.intersects==expected.hit);if(expected.hit)CHECK(std::fabs(got.enter-expected.enter)<1e-7&&std::fabs(got.leave-expected.leave)<1e-7);}
 }++groups;
 {C::Result r;CHECK(C::Sweep(shape,{},Ray({12,12,20},{0,0,-40},{.0002,.0004,.0006}),r)&&!r.intersects);++groups;}
 for(G::V angles:std::vector<G::V>{{0,0,0},{17,31,22},{0,45,0},{70,-29,-11}})
 {
  G::Pose pose;pose.angles=angles;pose.rotation=G::Rotation(angles);pose.origin={13,-7,11};
  for(G::V half:std::vector<G::V>{{0,0,0},{.0002,.0004,.0006},{1,2,3}})
  for(double x:{-20.,-12.,-4.,4.,12.,20.})for(double y:{-20.,-12.,-4.,4.,12.,20.})for(unsigned path=0;path<3;++path)
  {const auto at=G::Add(G::Apply(pose.rotation,{x,y,path==0?20.:0.}),pose.origin);
   const auto step=G::Apply(pose.rotation,path==0?G::V{0,0,-40}:path==1?G::V{40,0,0}:G::V{});
   const auto ray=Ray(at,step,half);C::Result got;CHECK(C::Sweep(shape,pose,ray,got));const auto expected=TriangleOracle::Query(triangle,pose,ray);++cases;
   if(got.intersects!=expected.hit)std::printf("case=%u angles=%.17g,%.17g,%.17g xy=%.17g,%.17g path=%u half=%.17g,%.17g,%.17g start=%.17g,%.17g,%.17g delta=%.17g,%.17g,%.17g got=%u oracle=%u interval=%.17g,%.17g\n",cases,angles.x,angles.y,angles.z,x,y,path,half.x,half.y,half.z,double(ray.start[0]),double(ray.start[1]),double(ray.start[2]),double(ray.delta[0]),double(ray.delta[1]),double(ray.delta[2]),unsigned(got.intersects),unsigned(expected.hit),expected.enter,expected.leave);
   CHECK(got.intersects==expected.hit);if(expected.hit)CHECK(std::fabs(got.enter-expected.enter)<1e-7&&std::fabs(got.leave-expected.leave)<1e-7);}
 }++groups;
 {const unsigned old=_mm_getcsr();_mm_setcsr(old|0x8040);Q::Ray r;r.isRay=1;std::uint32_t bit=1;std::memcpy(&r.start[2],&bit,4);C::Result got;
  const bool point=C::Sweep(shape,{},r,got)&&!got.intersects;std::memcpy(&r.extents[2],&bit,4);const bool box=C::Sweep(shape,{},r,got)&&got.intersects&&got.startInside;
  const bool unchanged=_mm_getcsr()==(old|0x8040);_mm_setcsr(old);CHECK(point&&box&&unchanged);++groups;}
 std::printf("PortalTriangleSweep: %u groups; independentBarycentric=%u passed.\n",groups,cases);
}
