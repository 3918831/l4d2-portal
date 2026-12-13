#include "fixtures/PortalPointHullFixture.h"
#include "fixtures/PortalPhysicalHullOracleFixture.h"
#include "fixtures/PortalConvexSweepOracle.h"
#include "../src/Portal/PortalConvexSweep.h"
#include <cstdio>
#include <cmath>
namespace C=PortalConvexSweep;namespace Q=C::Q;namespace G=C::G;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
int main()
{
    C::Shape shape;const auto fixtures=PointHullFixture::Cases();unsigned groups=0;
    CHECK(C::PreparePoints(fixtures[2].points,shape));
    for(G::V extent:std::array<G::V,3>{{{0,0,0},{.0004,0,0},{.0002,.0004,.0006}}}){
        Q::Ray ray;ray.start[0]=-128;ray.start[1]=3;ray.start[2]=-6;ray.delta[0]=256;
        for(unsigned i=0;i<3;++i)ray.extents[i]=float(extent[i]);ray.isRay=1;ray.swept=1;
        C::Result r;CHECK(C::Sweep(shape,{},ray,r)&&r.intersects);
        const double expected=(128+double(fixtures[2].points[1].x)-extent.x)/256;
        CHECK(std::fabs(r.enter-expected)<1e-10&&std::fabs(G::Dot(r.contact.normal,r.contact.normal)-1)<1e-12);
    }++groups;
    CHECK(C::PreparePoints(fixtures[5].points,shape));
    {Q::Ray ray;ray.start[0]=-2;ray.start[1]=1.0001f;ray.delta[0]=4;ray.extents[1]=.0002f;ray.isRay=1;ray.swept=1;
     C::Result box,point;CHECK(C::Sweep(shape,{},ray,box)&&box.intersects);ray.extents[1]=0;
     CHECK(C::Sweep(shape,{},ray,point)&&!point.intersects);++groups;}
    {const auto before=shape;CHECK(!C::PreparePoints({},shape));Q::Ray ray;ray.start[0]=-2;ray.delta[0]=4;ray.isRay=1;ray.swept=1;C::Result a,b;
     CHECK(C::Sweep(shape,{},ray,a)&&C::Sweep(before,{},ray,b)&&a.enter==b.enter&&a.leave==b.leave);++groups;}
    {CHECK(C::PreparePoints(fixtures[1].points,shape));G::Pose source,link;
     source.origin={13,7,-11};source.angles={90,0,0};source.rotation=G::Rotation(source.angles);link.origin={50,-90,120};
     Q::Ray ray;ray.start[0]=52;ray.start[1]=-208;ray.start[2]=105.5f;ray.delta[1]=256;ray.isRay=ray.swept=1;
     C::Result r;CHECK(C::Sweep(shape,G::Compose(link,source),ray,r,4096,C::Axes::PointFaces)&&r.intersects);
     CHECK(std::fabs(r.enter-.4609375)<1e-12&&std::fabs(r.leave-.5390625)<1e-12);++groups;}
    {CHECK(C::PreparePoints(fixtures[0].points,shape));G::Pose source,link;
     source.origin={13,7,-11};source.angles={90,0,0};source.rotation=G::Rotation(source.angles);
     link.origin={50,-90,120};link.angles={0,90,0};link.rotation=G::Rotation(link.angles);
     Q::Ray ray;float start[]{150.71582f,-31.5079441f,146.124542f},delta[]{-239.788483f,-89.6519928f,0},extent[]{1.99999999e-6f,3.99999999e-6f,6.00000021e-6f};
     for(unsigned i=0;i<3;++i){ray.start[i]=start[i];ray.delta[i]=delta[i];ray.extents[i]=extent[i];}ray.isRay=ray.swept=1;
     C::Result r;CHECK(C::Sweep(shape,G::Compose(link,source),ray,r)&&!r.intersects);
     const auto physicalFixture=PhysicalHullOracleFixture::Cases();
     std::vector<G::Plane> world;for(const auto& p:physicalFixture[0].planes){const auto n1=G::Apply(source.rotation,p.normal),n2=G::Apply(link.rotation,n1);
        world.push_back({n2,p.distance+G::Dot(n1,source.origin)+G::Dot(n2,link.origin)});}
     // Preserved case767: Fraction arithmetic certifies infeasibility. The old
     // 2e-8 feasibility epsilon admits two vertices with 1.7e-8+ violations.
     CHECK(ConvexOracle::Query(world,{},ray).hit&&!ConvexOracle::Query(world,{},ray,1e-10).hit);++groups;}
    std::printf("PortalPhysicalPointSweep: %u groups passed.\n",groups);
}
