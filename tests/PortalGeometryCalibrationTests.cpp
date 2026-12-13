#include "../src/Portal/PortalGeometryCalibration.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>
#include "fixtures/PortalModelOutline.h"
namespace C=PortalGeometryCalibration; namespace G=PortalGroupGeometry; namespace A=PortalApertureQuery;
static bool Near(double a,double b){return std::fabs(a-b)<1e-7;}
static bool Same(G::V a,G::V b){return Near(a.x,b.x)&&Near(a.y,b.y)&&Near(a.z,b.z);}
static C::Input Sample()
{
    C::Input i;i.observation={C::Evidence::ApertureOutline,"test-measured-outline",7,A::Rectangle(10,20)};
    i.surface={{0,0,25},{0,0,0}};i.renderNormalOffset=.5;i.floor={true,{0,0,0},{0,0,1},30};return i;
}
static double Lowest(const C::Result& r,G::V normal,G::V point)
{
    double value=1e9;for(unsigned n=0;n<r.observation.outline.count;++n){auto p=r.observation.outline.vertices[n];
        value=std::fmin(value,G::Dot(normal,G::Add(r.collision.Point({0,p.left,p.up}),G::Scale(point,-1))));}return value;
}
int main()
{
    {auto i=Sample();auto r=C::Resolve(i);assert(r.status==C::Status::Ready && r.snapped);assert(Near(r.collision.center.z,20));
        assert(Same(r.render.center,{.5,0,20}));assert(Near(r.gapBefore,5)&&Near(r.gapAfter,0));
        assert(r.observation.identity==i.observation.identity && r.observation.revision==7);assert(Near(i.surface.center.z,25));}
    {auto i=Sample();i.surface.angles.z=90;auto r=C::Resolve(i);assert(r.status==C::Status::Ready && r.snapped);
        assert(Near(r.collision.center.z,10));assert(Same(r.collision.angles,i.surface.angles));assert(Near(Lowest(r,{0,0,1},{}),0));}
    {auto i=Sample();i.surface.angles={30,20,35};auto r=C::Resolve(i);assert(r.snapped);
        auto normal=G::Apply(G::Rotation(i.surface.angles),{1,0,0});assert(Near(G::Dot(normal,r.translation),0));
        assert(Same(r.collision.angles,i.surface.angles));assert(Near(Lowest(r,{0,0,1},{}),0));}
    {auto i=Sample();i.surface.center.z=23;i.floor.point={.05,0,-.005};i.floor.normal={.1,.2,1};
        auto r=C::Resolve(i);assert(r.snapped && Near(r.collision.center.z,22));assert(Near(Lowest(r,i.floor.normal,i.floor.point),0));}
    {auto i=Sample();i.surface.center.z=10;auto& a=i.observation.outline;
        a.vertices[0]={-3,-8};a.vertices[1]={9,-8};a.vertices[2]={9,12};a.vertices[3]={-3,12};
        auto r=C::Resolve(i);assert(r.snapped && Near(r.collision.center.z,8));}
    {auto i=Sample();i.surface.angles={-90,0,44};auto r=C::Resolve(i);assert(r.status==C::Status::Ready&&!r.floorEligible&&!r.snapped);
        assert(Same(r.collision.center,i.surface.center)&&Same(r.collision.angles,i.surface.angles));
        i=Sample();i.floor.hit=false;r=C::Resolve(i);assert(r.status==C::Status::Ready&&!r.snapped);}
    {auto i=Sample();i.surface.center.z=80;auto r=C::Resolve(i);assert(r.status==C::Status::Ready && !r.snapped && Same(r.collision.center,i.surface.center));
        for(auto kind:{C::Evidence::Unknown,C::Evidence::ModelBounds,C::Evidence::ExpandedRenderProxy}){i.observation.evidence=kind;assert(C::Resolve(i).status==C::Status::Unmeasured);}}
    {auto i=Sample();i.observation.identity.clear();assert(C::Resolve(i).status==C::Status::Unmeasured);
        i=Sample();i.observation.revision=0;assert(C::Resolve(i).status==C::Status::Unmeasured);
        i=Sample();i.surface.angles.x=std::numeric_limits<double>::quiet_NaN();assert(C::Resolve(i).status==C::Status::Invalid);
        i=Sample();i.observation.outline.vertices[1]=i.observation.outline.vertices[0];assert(C::Resolve(i).status==C::Status::Invalid);
        i=Sample();i.floor.normal={};assert(C::Resolve(i).status==C::Status::Invalid);}
    {auto i=Sample();i.surface.center.x=999999.75;i.floor.hit=false;
        assert(C::Resolve(i).status==C::Status::Invalid);}
    {auto i=Sample();i.observation.outline=PortalModelOutlineFixture();i.surface.center.z=60;
        auto r=C::Resolve(i);assert(r.status==C::Status::Ready && r.snapped);
        assert(Near(r.collision.center.z,53.948399) && Near(Lowest(r,{0,0,1},{}),0));
        i.surface.center.z=40;i.surface.angles.z=90;r=C::Resolve(i);
        assert(r.status==C::Status::Ready && r.snapped && Near(r.collision.center.z,31.6611));
        assert(Near(Lowest(r,{0,0,1},{}),0));}
    std::puts("PortalGeometryCalibration: 10 profile/floor/frame groups passed");
}
