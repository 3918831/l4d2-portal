#include "../src/Portal/PortalProfileGeometry.h"
#include "../src/Portal/PortalStaticGeometry.h"
#include "fixtures/PortalModelOutline.h"
#include <cassert>
#include <cmath>
#include <cstdio>
namespace P=PortalProfileGeometry;namespace G=PortalGroupGeometry;namespace A=PortalApertureQuery;
static P::Settings Settings(){return {.1,-.01,-.5,500,-.01,1.01,.1};}
static bool Contains(const P::Result& r,G::Group group,G::V point)
{for(const auto& f:r.brushes)if(f.group==group&&G::Contains(f.piece,point))return true;return false;}
int main()
{
    const auto profile=PortalModelOutlineFixture();
    const std::vector<G::Piece> brushes={G::Box({-20,-80,-80},{0,80,80},8),G::Box({20,-5,-5},{30,5,5},9)};
    {auto r=P::Build(brushes,{},profile,Settings());if(!r.ready)std::fprintf(stderr,"profile: %s\n",r.reason);assert(r.ready);
        assert(r.hole.planes.size()==26&&r.tube.size()==24&&!G::Contains(r.hole,{-10,28,45}));
        assert(G::Contains(r.hole,{-10,0,0})&&!Contains(r,G::Wall,{-10,0,0}));
        assert(Contains(r,G::Wall,{-10,28,45})&&Contains(r,G::World,{25,0,0}));
        for(const auto& f:r.brushes){assert(f.piece.brush==8||f.piece.brush==9);
            for(const auto& plane:f.piece.planes)if(plane.source.cut==G::Cut::HoleSides)assert(plane.source.side>=0&&plane.source.side<24);}}
    {auto r=P::Build(brushes,{},profile,Settings());unsigned comparisons=0;
        for(int y=-70;y<=70;y+=7)for(int z=-70;z<=70;z+=7)
        {const G::V p{-10,double(y)+.13,double(z)+.17};auto aperturePoint=p;aperturePoint.x=0;
            auto expected=A::Evaluate({},profile,{aperturePoint,aperturePoint,{},{}});
            assert(expected.state!=A::State::Unavailable);
            assert(Contains(r,G::Wall,p)==(expected.state==A::State::Blocked));++comparisons;}
        assert(comparisons==441);}
    {G::Frame frame{{10,20,30},{29,63,47}};auto r=P::Build({},frame,profile,Settings());assert(r.ready&&r.brushes.empty());
        assert(G::Contains(r.hole,frame.Point({-10,0,0}))&&!G::Contains(r.hole,frame.Point({-10,28,45})));
        auto rotated=brushes;for(auto& piece:rotated)assert(PortalStaticGeometry::TransformConvex(piece,G::Rotation(frame.angles),frame.center,piece));
        auto wall=P::Build(rotated,frame,profile,Settings());assert(wall.ready);
        assert(!Contains(wall,G::Wall,frame.Point({-10,0,0}))&&Contains(wall,G::Wall,frame.Point({-10,28,45})));
        assert(Contains(wall,G::World,frame.Point({25,0,0})));
        for(unsigned edge=0;edge<profile.count;++edge)
        {auto a=profile.vertices[edge],b=profile.vertices[(edge+1)%profile.count];double dy=b.left-a.left,dz=b.up-a.up,length=std::hypot(dy,dz);
            auto p=frame.Point({-.5,(a.left+b.left)/2+.05*dz/length,(a.up+b.up)/2-.05*dy/length});
            bool hit=false;for(const auto& piece:r.tube)hit=hit||G::Contains(piece,p);assert(hit);}}
    {auto invalid=profile;invalid.vertices[1]=invalid.vertices[0];assert(!P::Build(brushes,{},invalid,Settings()).ready);
        auto settings=Settings();settings.tubeWidth=0;assert(!P::Build(brushes,{},profile,settings).ready);
        auto unknown=brushes;unknown[0].contents=0;assert(!P::Build(unknown,{},profile,Settings()).ready);
        auto oversized=G::Box({-900000,-900000,-1},{900000,900000,1});
        assert(G::Transform(oversized,G::Rotation({0,45,0}),{})==G::Result::Unavailable);}
    std::puts("PortalProfileGeometry: 4 measured-contour groups passed, 441 wall-section comparisons");
}
