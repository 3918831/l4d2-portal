#include "../src/Portal/PortalStaticGeometry.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <cstring>
#include <cmath>
namespace S=PortalStaticGeometry; namespace G=PortalGroupGeometry;
static const S::Box box{{-1,-1,-1},{1,1,1}};
static S::Triangle Tri(G::V a,G::V b,G::V c){return {{a,b,c},123,7,1,9};}
int main()
{
    // No vertex is in the box: the historical native selector loses this.
    auto crossing=Tri({-5,-5,0},{5,-5,0},{0,5,0});
    assert(S::Intersects(crossing,box)==S::Intersection::Overlaps);
    {auto t=Tri({2,0,0},{0,2,0},{2,2,0});assert(S::Intersects(t,box)==S::Intersection::Overlaps);
        t=Tri({2.1,0,0},{0,2.1,0},{2.1,2.1,0});assert(S::Intersects(t,box)==S::Intersection::Disjoint);}
    {assert(S::Intersects(Tri({-5,-5,1},{5,-5,1},{0,5,1}),box)==S::Intersection::Overlaps);
        assert(S::Intersects(Tri({-5,-5,1.01},{5,-5,1.01},{0,5,1.01}),box)==S::Intersection::Disjoint);}
    {auto selected=S::Select({crossing,Tri({4,0,0},{4,1,0},{4,0,1})},box,true,1);
        assert(selected.complete&&selected.triangles.size()==1);const auto& t=selected.triangles[0];
        assert(t.source==123&&t.primitive==7&&t.contents==1&&t.surface==9);assert(t.points[0].x==-5&&t.points[2].y==5);}
    {assert(!S::Select({crossing},box,false,5).complete);assert(!S::Select({crossing},box,true,0).complete);
        auto s=S::Select({crossing,crossing},box,true,1);assert(!s.complete&&s.triangles.empty());
        s=S::Select({},box,true,0);assert(s.complete&&s.triangles.empty());}
    {auto degenerate=Tri({0,0,0},{1,0,0},{2,0,0});assert(S::Intersects(degenerate,box)==S::Intersection::Unavailable);
        auto s=S::Select({crossing,degenerate},box,true,2);assert(!s.complete&&s.triangles.empty());
        auto bad=box;bad.mins.x=2;assert(!S::Select({},bad,true,0).complete);
        auto t=crossing;t.points[0].x=std::numeric_limits<double>::quiet_NaN();assert(S::Intersects(t,box)==S::Intersection::Unavailable);}
    {auto rotation=G::Rotation({23,41,67});auto t=crossing;for(auto& p:t.points)p=G::Apply(rotation,p);
        assert(S::Intersects(t,box)==S::Intersection::Overlaps);
        for(auto& p:t.points)p=G::Add(p,{100,200,300});S::Box shifted{{99,199,299},{101,201,301}};
        assert(S::Intersects(t,shifted)==S::Intersection::Overlaps);}
    {auto p=G::Box({-2,-3,-4},{2,3,4},17);p.contents=0;auto rotation=G::Rotation({23,41,67});G::Piece out;
        assert(S::TransformConvex(p,rotation,{100,200,300},out));
        assert(p.points[0].x<10 && out.contents==0 && out.brush==17 && out.vertices.size()==p.vertices.size());
        assert(out.lines.size()==p.lines.size() && !std::memcmp(out.lines.data(),p.lines.data(),p.lines.size()*sizeof(G::Line)));
        assert(out.refs.size()==p.refs.size() && !std::memcmp(out.refs.data(),p.refs.data(),p.refs.size()*sizeof(G::Ref)));
        for(unsigned i=0;i<p.vertices.size();++i){auto v=p.vertices[i];auto expected=G::Add(G::Apply(rotation,{v.x,v.y,v.z}),{100,200,300});
            for(unsigned axis=0;axis<3;++axis)assert(std::fabs(expected[axis]-out.points[i][axis])<2e-5);}
        for(unsigned i=0;i<p.polygons.size();++i){assert(out.polygons[i].first==p.polygons[i].first && out.polygons[i].count==p.polygons[i].count);
            assert(out.planes[i].source.brush==17);for(auto v:out.points)assert(G::Dot(out.planes[i].normal,v)-out.planes[i].distance<1e-4);}}
    {auto p=G::Box({-2,-3,-4},{2,3,4});G::Piece out;out.brush=42;auto bad=G::Rotation({});bad.row[0].x=2;
        assert(!S::TransformConvex(p,bad,{},out) && out.brush==42);
        bad=G::Rotation({});bad.row[0].x=-1;assert(!S::TransformConvex(p,bad,{},out) && out.brush==42);
        assert(!S::TransformConvex(p,G::Rotation({}),{999999,0,0},out) && out.brush==42);}
    {auto p=G::Box({-2,-3,-4},{2,3,4});G::Piece out;out.brush=42;p.refs[0].line=65535;
        assert(!S::TransformConvex(p,G::Rotation({}),{},out) && out.brush==42);
        p=G::Box({-2,-3,-4},{2,3,4});p.polygons[0].first=65535;assert(!S::TransformConvex(p,G::Rotation({}),{},out));
        p=G::Box({-2,-3,-4},{2,3,4});p.vertices[0].x=std::numeric_limits<float>::quiet_NaN();assert(!S::TransformConvex(p,G::Rotation({}),{},out));}
    {
        const G::Plane plane{{1,0,0},0,{-1,-1,-1,-1,G::Cut::WorldFront}};
        auto p=G::Box({-2,-3,-4},{2,3,4},17);p.contents=0;
        G::Piece out;
        assert(S::ClipProp(p,plane,out)==G::Result::Ok);
        assert(out.vertices.size()==8&&out.polygons.size()==6&&out.lines.size()==12);
        assert(out.brush==17&&!out.contents&&out.planes.back().source.cut==G::Cut::WorldFront);
        G::V low,high;G::Bounds(out,low,high);assert(low.x==-2&&high.x==0);
        for(const auto& f:out.polygons)assert(f.count==4);
        // The cut passes through existing edges, so no new vertices are needed.
        auto cube=G::Box({-1,-1,-1},{1,1,1});
        const auto u=1/std::sqrt(2.);
        assert(S::ClipProp(cube,{{u,u,0},0,plane.source},out)==G::Result::Ok);
        assert(out.vertices.size()==6&&out.lines.size()==9&&out.polygons.size()==5);
        const auto w=1/std::sqrt(3.);
        assert(S::ClipProp(cube,{{w,w,w},-w,plane.source},out)==G::Result::Ok);
        assert(out.vertices.size()==4&&out.polygons.size()==4);
        // The inclusive stay threshold and strict discard threshold differ.
        assert(S::ClipProp(G::Box({-.01f,-1,-1},{.01f,1,1}),plane,out)==G::Result::Ok);
        G::Bounds(out,low,high);assert(high.x==.01f);
        assert(S::ClipProp(G::Box({-.01f,-1,-1},{std::nextafter(.01f,1.f),1,1}),plane,out)==G::Result::Ok);
        G::Bounds(out,low,high);assert(high.x==0);
        out.brush=42;
        assert(S::ClipProp(G::Box({std::nextafter(-.01f,0.f),-1,-1},{2,1,1}),plane,out)==G::Result::Empty&&out.brush==42);
        assert(S::ClipProp(G::Box({0,-1,-1},{2,1,1}),plane,out)==G::Result::Empty&&out.brush==42);
        auto bad=cube;bad.refs[0].end^=1;
        assert(S::ClipProp(bad,plane,out)==G::Result::Unavailable&&out.brush==42);
        bad=cube;bad.polygons[0].normal.x*=-1;
        assert(S::ClipProp(bad,plane,out)==G::Result::Unavailable&&out.brush==42);
        assert(S::ClipProp(cube,{{0,0,0},0,{}},out)==G::Result::Unavailable&&out.brush==42);
    }
    std::puts("PortalStaticGeometry: 10 triangle-selection/convex-transform and 10 indexed prop groups passed");
}
