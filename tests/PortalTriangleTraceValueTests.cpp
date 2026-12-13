#include "../src/Portal/PortalPhysicalTraceValue.h"
#include "fixtures/PortalTriangleOracle.h"
#include <cstdio>
#include <cmath>
#include <cstring>
namespace V=PortalPhysicalTraceValue;namespace G=V::G;namespace Q=V::Q;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
static Q::Ray Ray(G::V start,G::V delta,G::V half={.0002,.0004,.0006})
{Q::Ray r;double d=0,e=0;for(unsigned i=0;i<3;++i){r.start[i]=float(start[i]);r.delta[i]=float(delta[i]);r.extents[i]=float(half[i]);d+=double(r.delta[i])*r.delta[i];e+=double(r.extents[i])*r.extents[i];}r.isRay=e<1e-6;r.swept=d!=0;return r;}
static bool Hit(const V::Result& r){return r.trace.fraction<1||r.trace.startsolid||r.trace.allsolid;}
int main()
{
 unsigned groups=0;const std::array<G::Vertex,3> triangle{{{-16,-16,0},{0,16,0},{16,-16,0}}};V::Model model;CHECK(V::PrepareTriangles({triangle},model));
 {for(int sign:{-1,1}){auto ray=Ray({0,0,20.*sign},{0,0,-40.*sign});ray.offset[0]=3;ray.offset[1]=-4;ray.offset[2]=5;const auto original=ray;V::Result r;
  CHECK(V::Query(model,{},ray,r)&&Hit(r)&&!r.trace.startsolid&&r.trace.normal[2]==sign&&r.feature.distance==0);
  CHECK(r.piece==0&&r.piecesTested==1&&r.boundsTested==1&&!std::memcmp(&ray,&original,sizeof(ray)));
  CHECK(std::fabs(r.trace.fraction-(20.-double(ray.extents[2])-.03125)/40.)<1e-7&&r.trace.start[2]==20*sign+5&&r.trace.distance==sign*r.trace.end[2]);}++groups;}
 {V::Result r;CHECK(V::Query(model,{},Ray({16.0001,-16,20},{0,0,-40}),r)&&Hit(r));
  CHECK(V::Query(model,{},Ray({16.0001,-16,20},{0,0,-40},{}),r)&&!Hit(r));
  CHECK(V::Query(model,{},Ray({0,0,.0002},{0,0,40}),r)&&r.trace.startsolid&&r.trace.allsolid&&r.trace.fraction==0&&r.trace.left==0);++groups;}
 {auto reversed=triangle;std::swap(reversed[1],reversed[2]);CHECK(V::PrepareTriangles({triangle,reversed},model));V::Result r;
  CHECK(V::Query(model,{},Ray({0,0,20},{0,0,-40}),r)&&Hit(r)&&r.piece==0);
  CHECK(!V::PrepareTriangles({},model));auto bad=triangle;bad[2]=bad[0];CHECK(!V::PrepareTriangles({bad},model));
  CHECK(V::Query(model,{},Ray({0,0,20},{0,0,-40}),r)&&Hit(r)&&r.piece==0);++groups;}
 unsigned comparisons=0;
 {std::vector<std::array<G::Vertex,3>> mesh;for(unsigned i=0;i<1024;++i){auto t=triangle;for(auto& p:t)p.x+=float(i*64);mesh.push_back(t);}CHECK(V::PrepareTriangles(mesh,model));
  for(unsigned index:{0u,511u,1023u})for(G::V angle:std::vector<G::V>{{0,0,0},{17,31,22},{70,-29,-11}})
  {G::Pose pose;pose.angles=angle;pose.rotation=G::Rotation(angle);pose.origin={13,-7,11};
   const auto at=G::Add(G::Apply(pose.rotation,{index*64.,-4,0}),pose.origin),normal=G::Apply(pose.rotation,{0,0,1});
   const auto ray=Ray(G::Add(at,G::Scale(normal,20)),G::Scale(normal,-40));V::Result r;CHECK(V::Query(model,pose,ray,r)&&Hit(r)&&r.piece==index);
   CHECK(r.piecesTested<32&&r.boundsTested<64);const auto independent=TriangleOracle::Query(mesh[index],pose,ray);CHECK(independent.hit);++comparisons;}
  unsigned boundaryComparisons=0;
  for(unsigned index:{0u,511u,1023u})for(G::V angle:std::vector<G::V>{{0,0,0},{17,31,22},{70,-29,-11}})
  {
   G::Pose pose;pose.angles=angle;pose.rotation=G::Rotation(angle);pose.origin={13,-7,11};V::C::Shape shape;CHECK(V::C::PrepareTriangle(mesh[index],shape));
   for(auto p:mesh[index])for(double gap:{-.0002,0.,.0002})
   {
    const auto at=G::Add(G::Apply(pose.rotation,{double(p.x)+gap,p.y,p.z}),pose.origin),normal=G::Apply(pose.rotation,{0,0,1});
    const auto ray=Ray(G::Add(at,G::Scale(normal,20)),G::Scale(normal,-40));V::Result result;V::C::Result direct;
    CHECK(V::Query(model,pose,ray,result)&&V::C::Sweep(shape,pose,ray,direct));
    const bool contact=direct.startInside||(direct.intersects&&direct.paddedIntersects&&direct.contact.kind!=V::C::Kind::None&&direct.paddedEnter<1);
    CHECK(Hit(result)==contact);if(contact)CHECK(result.piece==index);++boundaryComparisons;
   }
  }
  CHECK(boundaryComparisons==81);
  V::Result r;CHECK(V::Query(model,{},Ray({-200,-200,20},{0,0,-40}),r)&&!Hit(r)&&!r.piecesTested&&r.boundsTested==1);++groups;}
 {CHECK(V::PrepareTriangles({triangle},model));V::Result r;r.trace.entity=123;r.piece=77;auto invalid=Ray({0,0,20},{0,0,-40});invalid.isRay=0;
  CHECK(!V::Query(model,{},invalid,r)&&r.trace.entity==123&&r.piece==77);++groups;}
 std::printf("PortalTriangleTraceValue: %u groups; independent=%u sparse1024 passed.\n",groups,comparisons);
}
