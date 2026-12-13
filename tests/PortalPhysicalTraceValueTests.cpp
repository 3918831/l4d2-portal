#include "../src/Portal/PortalPhysicalTraceValue.h"
#include <cstdio>
#include <cmath>
#include <cstring>
#include "fixtures/PortalConvexSweepOracle.h"
#include <xmmintrin.h>
#include "../src/Portal/PortalFloatValue.h"
namespace V=PortalPhysicalTraceValue;namespace G=V::G;namespace Q=V::Q;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
static Q::Ray Ray(G::V a,G::V b,G::V e={})
{Q::Ray r;double square=0,delta=0;for(unsigned i=0;i<3;++i){r.start[i]=float(a[i]);r.delta[i]=float(b[i]-a[i]);r.extents[i]=float(e[i]);square+=double(r.extents[i])*r.extents[i];delta+=double(r.delta[i])*r.delta[i];}r.isRay=square<1e-6;r.swept=delta!=0;return r;}
static bool Near(double a,double b,double eps=1e-6){return std::fabs(a-b)<eps;}
int main()
{
    unsigned groups=0;const auto first=G::Box({-5,-7,-11},{12,13,17}).vertices;V::Model model;
    CHECK(V::Prepare({first},model));
    {auto ray=Ray({-50,3,3},{50,3,3},{1,2,3});ray.offset[0]=3;ray.offset[1]=-4;ray.offset[2]=5;const auto original=ray;V::Result r;
     CHECK(V::Query(model,{},ray,r)&&Near(r.trace.fraction,.4396875)&&r.trace.normal[0]==-1&&r.trace.contents==1);
     CHECK(Near(r.trace.start[0],-47)&&Near(r.trace.end[0],-3.03125,1e-5)&&Near(r.trace.distance,3.03125,1e-5));
     CHECK(r.piece==0&&!r.trace.allsolid&&!r.trace.startsolid&&!r.trace.left&&!r.trace.planeMeta&&!r.trace.surface);
     CHECK(!std::memcmp(&ray,&original,sizeof(ray)));++groups;}
    {for(G::V half:std::vector<G::V>{{0,0,0},{.0002,.0004,.0006},{1,2,3}})for(double end:{0.,50.}){auto ray=Ray({0,3,3},{end,3,3},half);ray.offset[0]=7;V::Result r;
     CHECK(V::Query(model,{},ray,r)&&r.trace.startsolid&&r.trace.allsolid&&r.trace.fraction==0&&r.trace.left==0);
     CHECK(r.trace.start[0]==7&&r.trace.end[0]==7&&r.trace.normal[0]==0&&r.trace.normal[1]==0&&r.trace.normal[2]==0&&r.trace.distance==0);}++groups;}
    {for(bool stationary:{false,true}){auto ray=Ray({-20,30,0},{stationary?-20.:20.,30,0},{.0002,.0004,.0006});V::Result r;
     CHECK(V::Query(model,{},ray,r)&&r.trace.fraction==1&&!r.trace.startsolid&&!r.trace.contents&&r.piece==UINT32_MAX&&r.trace.end[0]==(stationary?-20.:20.));}++groups;}
    {auto ray=Ray({-50,13.0002,3},{50,13.0002,3},{.0002,.0004,.0006});V::Result full,point;
     CHECK(V::Query(model,{},ray,full)&&full.trace.fraction<1);for(auto& e:ray.extents)e=0;
     CHECK(V::Query(model,{},ray,point)&&point.trace.fraction==1);++groups;}
    {CHECK(V::Prepare({first,G::Box({20,-7,-11},{35,13,17}).vertices},model));
     V::Result r;CHECK(V::Query(model,{},Ray({50,3,3},{-50,3,3},{1,2,3}),r)&&r.piece==1&&Near(r.trace.fraction,.1396875));
     CHECK(V::Query(model,{},Ray({15,3,3},{15,3,3}),r)&&r.trace.fraction==1);
     CHECK(V::Query(model,{},Ray({0,3,3},{50,3,3}),r)&&r.trace.startsolid&&r.trace.allsolid&&r.trace.left==0);++groups;}
    {CHECK(V::Prepare({first,first},model));V::Result r;CHECK(V::Query(model,{},Ray({-50,3,3},{50,3,3}),r)&&r.piece==0);++groups;}
    {CHECK(V::Prepare({first,G::Box({4,-7,-11},{35,13,17}).vertices},model));V::Result r;
     CHECK(V::Query(model,{},Ray({10,3,3},{100,3,3}),r)&&r.trace.startsolid&&r.trace.allsolid&&r.piece==0);++groups;}
    {V::Result original;original.trace.fraction=.875f;original.piece=77;V::Result r=original;auto bad=Ray({0,0,0},{1,1,1});bad.axis=1234;
     CHECK(!V::Query(model,{},bad,r)&&r.trace.fraction==.875f&&r.piece==77);
     bad=Ray({0,0,0},{1,1,1},{.0002,.0004,.0006});bad.isRay=0;
     CHECK(!V::Query(model,{},bad,r)&&r.trace.fraction==.875f);++groups;}
    {V::Result before,after;const auto ray=Ray({50,3,3},{-50,3,3});CHECK(V::Query(model,{},ray,before));
     CHECK(!V::Prepare({},model)&&!V::Prepare({{}},model)&&!V::Prepare(std::vector<std::vector<G::Vertex>>(513,first),model));
     CHECK(V::Query(model,{},ray,after)&&before.trace.fraction==after.trace.fraction&&before.piece==after.piece);++groups;}
    {CHECK(V::Prepare({first},model));auto ray=Ray({-50,13,3},{50,13,3});V::Result r;
     CHECK(V::Query(model,{},ray,r)&&r.trace.fraction<1&&!r.trace.startsolid);++groups;}
    {for(double end:{-50.,-6.,0.,50.}){const auto ray=Ray({-6,3,3},{end,3,3},{1,2,3});V::Result r;
     CHECK(V::Query(model,{},ray,r)&&r.trace.startsolid&&r.trace.allsolid&&r.trace.fraction==0);}
     const auto ray=Ray({double(std::nextafter(-6.f,-7.f)),3,3},{-50,3,3},{1,2,3});V::Result r;
     CHECK(V::Query(model,{},ray,r)&&r.trace.fraction==1&&!r.trace.startsolid);++groups;}
    {for(unsigned corner=0;corner<8;++corner){G::V start;const G::V low{-6,-9,-14},high{13,15,20};
      for(unsigned i=0;i<3;++i)start[i]=(corner&(1u<<i))?high[i]:low[i];V::Result r;
      CHECK(V::Query(model,{},Ray(start,start,{1,2,3}),r)&&r.trace.startsolid&&r.trace.allsolid);
     }++groups;}
    {G::Pose pose;pose.angles={46.080000000000013,-50.580000000000013,-60.245999999999995};
     pose.rotation=G::Rotation(pose.angles);pose.origin={-8.0960000000000001,1.3079999999999998,-4.5259999999999998};
     const G::V start{-4.6880002,19.7439995,-13.3999996};const auto ray=Ray(start,start,{.611999989,3.36159992,7.74720001});
     const auto planes=G::Box({-5,-7,-11},{12,13,17}).planes;
     CHECK(!ConvexOracle::Query(planes,pose,ray).hit&&ConvexOracle::WithoutEdgeAxes(planes,pose,ray));
     V::Result r;CHECK(V::Query(model,pose,ray,r)&&r.trace.fraction==1&&!r.trace.startsolid);++groups;}
    {const unsigned control=_mm_getcsr();struct Restore {unsigned value;~Restore(){_mm_setcsr(value);}} restore{control};
     _mm_setcsr(control|0x8040u); // Game-style DAZ/FTZ must not turn nonzero input into a point.
     std::uint32_t two=2,negative=0x80000001u;float tiny2,below;
     std::memcpy(&tiny2,&two,4);std::memcpy(&below,&negative,4);
     CHECK(V::Prepare({G::Box({-1,0,-1},{1,1,1}).vertices},model));
     Q::Ray point;point.start[0]=-2;std::memcpy(&point.start[1],&below,4);point.delta[0]=4;point.swept=point.isRay=1;
     auto full=point;std::memcpy(&full.extents[1],&tiny2,4);V::Result p,h;
     CHECK(V::Query(model,{},point,p)&&p.trace.fraction==1);
     CHECK(V::Query(model,{},full,h)&&h.trace.fraction<1&&!h.trace.startsolid&&h.trace.normal[0]==-1);
     CHECK(!std::memcmp(&h.trace.start[1],&below,4)&&!std::memcmp(&h.trace.end[1],&below,4));
     CHECK((_mm_getcsr()&~0x3fu)==((control|0x8040u)&~0x3fu));++groups;}
    {const unsigned control=_mm_getcsr();struct Restore {unsigned value;~Restore(){_mm_setcsr(value);}} restore{control};
     _mm_setcsr(control|0x8040u);namespace F=PortalFloatValue;
     for(std::uint32_t bits:{1u,2u,0x007fffffu,0x00800000u,0x80000001u,0x807fffffu,0x80800000u,0x80000000u})
     {float input;std::memcpy(&input,&bits,4);const float result=F::Rounded(F::Exact(input));CHECK(!std::memcmp(&input,&result,4));}
     for(auto pair:std::vector<std::pair<double,std::uint32_t>>{{.5,0},{1.5,2},{2.5,2},{8388607.5,0x00800000u}})
     {const auto got=F::Rounded(std::ldexp(pair.first,-149));std::uint32_t bits;std::memcpy(&bits,&got,4);CHECK(bits==pair.second);}
     ++groups;}
    {CHECK(V::Prepare({{{10,-10,0},{0,10,-10},{-10,0,10},{10,10,10}}},model));
     V::Result r;CHECK(V::Query(model,{},Ray({-900000,-900000,-900000},{0,0,0}),r));
     CHECK(r.trace.fraction<1&&!r.trace.startsolid&&r.trace.contents==1);++groups;}
    {const unsigned control=_mm_getcsr();struct Restore {unsigned value;~Restore(){_mm_setcsr(value);}} restore{control};
     _mm_setcsr((control&~0x6000u)|0x2000u);V::Result r;r.piece=77;r.trace.fraction=.75f;
     CHECK(!V::Query(model,{},Ray({-10,-10,-10},{0,0,0}),r)&&r.piece==77&&r.trace.fraction==.75f);
     CHECK((_mm_getcsr()&0x6000u)==0x2000u);++groups;}
    std::printf("PortalPhysicalTraceValue: %u groups passed.\n",groups);
}
