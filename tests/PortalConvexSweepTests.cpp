#include "../src/Portal/PortalConvexSweep.h"
#include "fixtures/PortalConvexSweepOracle.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <limits>
namespace C=PortalConvexSweep;namespace G=C::G;namespace Q=C::Q;
static bool Near(double a,double b,double e=1e-7){return std::fabs(a-b)<=e;}
static G::Pose Pose(G::V angles={},G::V origin={}){G::Pose p;p.angles=angles;p.rotation=G::Rotation(angles);p.origin=origin;return p;}
static Q::Ray Ray(G::V start={-40,2,1},G::V delta={90,0,0},G::V half={2,3,4},G::V offset={})
{Q::Ray r;double volume=0,length=0;for(unsigned i=0;i<3;++i){r.start[i]=float(start[i]);r.delta[i]=float(delta[i]);
    r.extents[i]=float(half[i]);r.offset[i]=float(offset[i]);volume+=double(r.extents[i])*r.extents[i];length+=double(r.delta[i])*r.delta[i];}
    r.isRay=volume<1e-6;r.swept=length>0;return r;}
static std::vector<G::Plane> Cube(){return G::Box({-5,-7,-11},{12,13,17}).planes;}
static C::Shape Prepared(const std::vector<G::Plane>& planes){C::Shape s;assert(C::Prepare(planes,s));return s;}
int main()
{
    unsigned groups=0;
    {auto shape=Prepared(Cube());auto ray=Ray();const auto saved=ray;C::Result r;assert(C::Sweep(shape,{},ray,r));
        if(!Near(r.paddedLeave,(54.+.03125)/90))std::fprintf(stderr,"exit fraction exact=%.12g padded=%.12g expected=%.12g\n",r.leave,r.paddedLeave,(54.+.03125)/90);
        assert(r.intersects&&r.paddedIntersects&&!r.startInside&&!r.endInside&&Near(r.enter,33./90)
            &&Near(r.leave,54./90)&&Near(r.paddedEnter,(33.-.03125)/90)&&Near(r.paddedLeave,(54.+.03125)/90));
        assert(Near(r.brushLeave,(54.-.03125)/90));
        assert(r.contact.kind==C::Kind::Face&&r.contact.normal.x==-1&&r.contact.distance==5
            &&!std::memcmp(&saved,&ray,sizeof(ray)));++groups;}
    {auto shape=Prepared(Cube());C::Result r;assert(C::Sweep(shape,{},Ray({0,2,1},{20,0,0}),r));
        assert(r.intersects&&r.startInside&&!r.endInside&&r.enter==0&&Near(r.leave,.7)&&Near(r.paddedLeave,(14.+.03125)/20));++groups;}
    {auto shape=Prepared(Cube());C::Result r;assert(C::Sweep(shape,{},Ray({0,2,1},{0,0,0}),r));
        assert(r.intersects&&r.startInside&&r.endInside&&r.enter==0&&r.leave==1);++groups;}
    {auto shape=Prepared(Cube());C::Result r;assert(C::Sweep(shape,{},Ray({0,100,1},{0,0,0}),r));
        assert(!r.intersects&&!r.paddedIntersects&&!r.startInside&&!r.endInside);++groups;}
    {auto shape=Prepared(Cube());C::Result a,b;assert(C::Sweep(shape,{},Ray(),a)
        &&C::Sweep(shape,{},Ray({-40,2,1},{90,0,0},{2,3,4},{17,-9,36}),b));
        assert(a.enter==b.enter&&a.leave==b.leave&&a.paddedEnter==b.paddedEnter);++groups;}
    {auto shape=Prepared(Cube());C::Result a,b;auto p=Ray({-40,2,1},{90,0,0},{0,0,0});auto h=Ray({-40,2,1},{90,0,0},{.0001,.0001,.0001});
        assert(p.isRay&&h.isRay&&C::Sweep(shape,{},p,a)&&C::Sweep(shape,{},h,b)&&a.enter-b.enter>1e-6);++groups;}
    {auto shape=Prepared(Cube());C::Result r;assert(C::Sweep(shape,{},Ray({-40,16,1},{90,0,0}),r));
        assert(r.intersects&&!r.startInside);assert(C::Sweep(shape,{},Ray({-40,16.001,1},{90,0,0}),r));
        assert(!r.intersects&&!r.paddedIntersects);++groups;}
    {auto shape=Prepared(Cube());C::Result r;r.axes=777;auto ray=Ray();ray.axis=1;assert(!C::Sweep(shape,{},ray,r)&&r.axes==777);
        ray=Ray();ray.isRay=1;assert(!C::Sweep(shape,{},ray,r));ray=Ray();ray.swept=0;assert(!C::Sweep(shape,{},ray,r));
        ray=Ray();ray.extents[1]=-1;assert(!C::Sweep(shape,{},ray,r));ray=Ray();ray.start[0]=std::numeric_limits<float>::quiet_NaN();
        assert(!C::Sweep(shape,{},ray,r)&&r.axes==777);++groups;}
    {auto shape=Prepared(Cube());C::Result r;r.axes=777;auto p=Pose();p.rotation.row[0].x=2;assert(!C::Sweep(shape,p,Ray(),r));
        p=Pose();p.angles.x=10;assert(!C::Sweep(shape,p,Ray(),r));assert(r.axes==777);++groups;}
    {C::Shape shape;C::Result r;r.axes=777;assert(!C::Sweep(shape,{},Ray(),r)&&r.axes==777);++groups;}
    {auto shape=Prepared(Cube());C::Result r;r.axes=777;assert(!C::Sweep(shape,{},Ray(),r,1)&&r.axes==777);++groups;}
    {auto shape=Prepared(Cube());auto invalid=Cube();invalid.resize(3);assert(!C::Prepare(invalid,shape));
        C::Result r;assert(C::Sweep(shape,{},Ray(),r)&&r.intersects);++groups;}
    {auto shape=Prepared(Cube());for(unsigned mode=0;mode<3;++mode){auto invalid=Cube();
        if(mode==0)invalid[0].normal={};if(mode==1)invalid[0].distance=std::numeric_limits<double>::infinity();
        if(mode==2)for(auto& p:invalid)p=invalid[0];assert(!C::Prepare(invalid,shape));}++groups;}
    {auto shape=Prepared(Cube());C::Result r;assert(C::Sweep(shape,{},Ray({13.999,2,1},{1,0,0}),r));
        assert(r.startInside&&r.intersects&&r.leave>0&&r.brushLeave<0&&r.paddedLeave>r.leave);++groups;}
    {auto shape=Prepared(Cube());C::Result r;assert(C::Sweep(shape,{},Ray({-8,15.001,1},{2,2,0}),r));
        assert(!r.intersects&&r.paddedIntersects&&!r.startInside&&!r.endInside&&r.enter>r.leave);++groups;}
    unsigned comparisons=0,hits=0,edgeWitnesses=0;double maxEntry=0,maxExit=0;
    const float diagonal=float(1/std::sqrt(3.));
    const std::vector<G::Plane> tetra{{{-1,0,0},5},{{0,-1,0},4},{{0,0,-1},3},{{diagonal,diagonal,diagonal},float(10*diagonal)}};
    auto wedge=Cube();wedge.push_back({{float(.6),float(.8),0},8});
    const std::vector<std::vector<G::Plane>> shapes{Cube(),tetra,wedge};
    std::uint32_t random=0x18b7a54d;auto value=[&](){random^=random<<13;random^=random>>17;random^=random<<5;
        return double(random%10001)/10000.;};
    for(const auto& planes:shapes)
    {
        const auto shape=Prepared(planes);
        for(unsigned i=0;i<240;++i)
        {
            const auto pose=Pose({180*value()-90,360*value()-180,180*value()-90},{20*value()-10,20*value()-10,20*value()-10});
            G::V start{80*value()-40,80*value()-40,80*value()-40},delta{100*value()-50,100*value()-50,100*value()-50};
            G::V half{8*value(),8*value(),12*value()};if(i%9==0)delta={};if(i%13==0)half={};
            const auto ray=Ray(start,delta,half,{7,-13,21});C::Result got;assert(C::Sweep(shape,pose,ray,got));
            const auto expected=ConvexOracle::Query(planes,pose,ray);++comparisons;
            if(got.intersects!=expected.hit)std::fprintf(stderr,"oracle class mismatch case%u\n",comparisons);
            assert(got.intersects==expected.hit);
            if(!expected.hit&&ConvexOracle::WithoutEdgeAxes(planes,pose,ray))
            {
                if(!edgeWitnesses)std::printf("Edge-required miss case=%u angles=(%.17g %.17g %.17g) origin=(%.17g %.17g %.17g) start=(%.9g %.9g %.9g) delta=(%.9g %.9g %.9g) half=(%.9g %.9g %.9g)\n",
                    comparisons,pose.angles.x,pose.angles.y,pose.angles.z,pose.origin.x,pose.origin.y,pose.origin.z,
                    ray.start[0],ray.start[1],ray.start[2],ray.delta[0],ray.delta[1],ray.delta[2],ray.extents[0],ray.extents[1],ray.extents[2]);
                ++edgeWitnesses;
            }
            if(expected.hit){++hits;maxEntry=std::max(maxEntry,std::fabs(got.enter-expected.enter));
                maxExit=std::max(maxExit,std::fabs(got.leave-expected.leave));
                if(!Near(got.enter,expected.enter,2e-6)||!Near(got.leave,expected.leave,2e-6))
                    std::fprintf(stderr,"oracle interval mismatch case%u enter=%.12g/%.12g leave=%.12g/%.12g\n",comparisons,got.enter,expected.enter,got.leave,expected.leave);
                assert(Near(got.enter,expected.enter,2e-6)&&Near(got.leave,expected.leave,2e-6));
                assert(got.paddedIntersects&&got.paddedEnter<=got.enter+1e-9&&got.paddedLeave>=got.leave-1e-9);}
        }
    }
    assert(edgeWitnesses>0);++groups;
    {auto planes=Cube();const auto shape=Prepared(planes);
        for(double angle:{0.,1e-12,1e-8,89.999999,90.,90.000001,179.999999,180.})
        for(const auto& ray:std::array<Q::Ray,3>{Ray(),Ray({0,0,0},{0,0,0}),Ray({-40,2,1},{90,0,0},{.0001,.0001,.0001})})
        {
            const auto pose=Pose({angle,angle*.3,angle*.7});C::Result got;assert(C::Sweep(shape,pose,ray,got));
            const auto expected=ConvexOracle::Query(planes,pose,ray);assert(got.intersects==expected.hit);++comparisons;
            if(expected.hit){++hits;maxEntry=std::max(maxEntry,std::fabs(got.enter-expected.enter));
                maxExit=std::max(maxExit,std::fabs(got.leave-expected.leave));
                assert(Near(got.enter,expected.enter,2e-6)&&Near(got.leave,expected.leave,2e-6));}
        }++groups;}
    {auto shape=Prepared(Cube());auto p=Pose({17,31,22});const auto a=G::Apply(p.rotation,{32.001,33.0003,37}),d=G::Apply(p.rotation,{-40,-40,-40});
        const auto ray=Ray(a,d,{});C::Result full,point;
        assert(C::Sweep(shape,p,ray,full)&&C::Sweep(shape,p,ray,point,4096,C::Axes::PointFaces));
        assert(Near(full.enter,point.enter)&&full.contact.kind!=C::Kind::Face&&point.contact.kind==C::Kind::Face
            &&full.paddedEnter>point.paddedEnter&&point.axes==6);++groups;}
    {auto shape=Prepared(Cube());C::Result r;r.enter=123;
        assert(!C::Sweep(shape,{},Ray({0,0,0},{1,0,0},{.0001,.0001,.0001}),r,4096,C::Axes::PointFaces)&&r.enter==123);
        assert(!C::Sweep(shape,{},Ray(),r,4096,static_cast<C::Axes>(99))&&r.enter==123);++groups;}
    std::printf("PortalConvexSweep: %u behavior groups passed; independent4D=%u hits=%u edgeRequired=%u maxEntry=%.9g maxExit=%.9g.\n",groups,comparisons,hits,edgeWitnesses,maxEntry,maxExit);
}
