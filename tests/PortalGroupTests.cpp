#include "../src/Portal/PortalGroupGeometry.h"
#include "../src/Portal/PortalGroupPolicy.h"
#include <cassert>
#include <cmath>
#include <cstdio>
namespace G=PortalGroupGeometry;
int main()
{
    // ssv1, drop trial 968, model 48. A stair ramp has 12 plane
    // intersections but only 8 distinct vertices in the native float hull.
    {
        auto ramp=G::Box({-241,-62,8},{-177,194,136},18);
        const G::V slope{0,.4472135901451111,-.8944271802902222};
        ramp.planes.push_back({slope,-34.882659912109375,{18,94,14}});
        ramp.planes.push_back({G::Scale(slope,-1),42.03807830810547,{18,92,15}});
        if(G::Make(ramp)!=G::Result::Ok||ramp.vertices.size()!=8||ramp.lines.size()!=12
            ||ramp.polygons.size()!=6||ramp.planes.size()!=6)
        {std::fprintf(stderr,"ssv1 ramp: %zu vertices, %zu edges, %zu faces\n",
            ramp.vertices.size(),ramp.lines.size(),ramp.polygons.size());return 1;}
        assert(ramp.planes[4].source.side==14&&ramp.planes[5].source.side==15);
        for(const auto& edge:ramp.lines)
        {
            const auto a=ramp.vertices[edge.ends[0]],b=ramp.vertices[edge.ends[1]];
            assert(a.x!=b.x||a.y!=b.y||a.z!=b.z);
        }
    }
    const G::V angles[]={{0,0,0},{-90,0,0},{90,0,0},{23,37,11}};
    for(const auto a:angles)
    {
        G::Frame f{{128,-64,80},a}; auto wall=G::Box({-16,-100,-100},{0,100,100},41);
        const auto t=G::Transform(wall,G::Rotation(a),f.center);
        auto groups=G::BuildGroups({wall},f);
        assert(groups.ready && "valid planar wall must produce official groups");
        assert(t==G::Result::Ok && groups.values[G::Wall].size()==4 && groups.values[G::Tube].size()==4);
        for(const auto& p:groups.values[G::Wall])
        {
            assert(p.brush==41 && !G::Contains(p,f.Point({-4,0,0})));
            assert(p.vertices.size()-p.lines.size()+p.polygons.size()==2);
            assert(p.refs.size()==p.lines.size()*2);
            bool source=false,cut=false;for(const auto& plane:p.planes){source|=plane.source.cut==G::Cut::Original;cut|=plane.source.cut!=G::Cut::Original;}
            assert(source && cut);
        }
        for(unsigned i=0;i<4;i++)
        {
            const G::V local[]={{-.5,0,54.15},{-.5,0,-54.15},{-.5,32.15,0},{-.5,-32.15,0}};
            assert(G::Contains(groups.values[G::Tube][i],f.Point(local[i])));
        }
        assert(groups.values[G::World].empty());
        G::Frame exit{{-96,160,48},{-31,121,17}};auto link=G::Link(f,exit);
        auto q=G::Apply(link.rotation,exit.Point({50,30,10}));q={q.x+link.origin.x,q.y+link.origin.y,q.z+link.origin.z};
        auto want=f.Point({-50,-30,10});assert(std::fabs(q.x-want.x)<.001 && std::fabs(q.y-want.y)<.001 && std::fabs(q.z-want.z)<.001);
    }
    auto invalid=G::Box({-1,-1,-1},{1,1,1});invalid.planes.pop_back();assert(G::Make(invalid)==G::Result::Unavailable);
    auto empty=G::BuildGroups({},{});assert(empty.ready && empty.values[G::World].empty() && empty.values[G::Hole].size()==1);
    namespace P=PortalGroupPolicy;P::Lifecycle life;
    // Same preparation gate as the runtime entry: every poisoned retry is refused.
    for(unsigned i=0;i<3;i++)assert(P::CheckPreparation(false,false,true,P::Stage::Idle,0)==P::PreparationBlock::Poisoned);
    assert(P::CheckPreparation(true,true,true,P::Stage::Pending,0)==P::PreparationBlock::Poisoned);
    assert(P::CheckPreparation(false,true,false,P::Stage::Pending,0)==P::PreparationBlock::Pending);
    assert(P::CheckPreparation(true,false,false,P::Stage::Active,0)==P::PreparationBlock::Active);
    assert(P::CheckPreparation(false,false,false,P::Stage::Prepared,0)==P::PreparationBlock::NonIdle);
    assert(P::CheckPreparation(false,false,false,P::Stage::Idle,2)==P::PreparationBlock::InvalidSide);
    assert(P::CheckPreparation(false,false,false,P::Stage::Idle,1)==P::PreparationBlock::None);
    assert(life.Prepare() && life.Begin(4,8,16));
    assert(life.Query(4,8,16,true)==P::Gate::Allowed);
    assert(life.Query(4,8,17,true)==P::Gate::WrongThread);
    assert(life.Query(4,9,16,true)==P::Gate::Invalidated);
    assert(life.Query(4,8,16,false)==P::Gate::Invalidated);
    assert(life.Stop() && !life.Stop() && !life.Prepare());life.Saved(false);assert(!life.Prepare());life.Saved(true);assert(life.Prepare());
    life.poisoned=true;assert(!life.Begin(5,8,16));
    P::Q::Ray ray{};std::array<P::Q::Trace,G::Count> traces{};std::array<bool,G::Count> present{};present.fill(true);
    traces[G::World].fraction=.8f;traces[G::Wall].fraction=.6f;traces[G::Tube].fraction=.2f;traces[G::Tube].startsolid=1;
    traces[G::Hole].fraction=.5f;traces[G::Remote].fraction=.1f;traces[G::Remote].allsolid=1;
    P::Metadata metadata;metadata.valid=true;metadata.trace.surface=123;metadata.trace.contents=789;metadata.trace.entity=42;
    auto selected=P::Select(ray,traces,present,metadata);assert(selected.group==G::Remote && selected.inHole && selected.trace.allsolid && selected.trace.surface==123);
    traces[G::Hole].fraction=1;selected=P::Select(ray,traces,present,metadata);assert(selected.group==G::Wall);
    traces[G::Tube].startsolid=0;selected=P::Select(ray,traces,present,metadata);assert(selected.group==G::Tube);
    auto box=G::Box({-1,-1,-1},{1,1,1},12);ray.start[0]=4;ray.delta[0]=-4;ray.extents[0]=1;
    P::Q::Trace hit;hit.fraction=.5f;hit.normal[0]=1;
    auto source=P::Locate({box},ray,hit);assert(source.count==1 && source.pieces[0]==0 && source.planes[0]==0);
    source=P::Locate({box,box},ray,hit);assert(source.count==2); // ambiguous coplanar source, never silently choose one
    hit.startsolid=1;assert(!P::Locate({box},ray,hit).count);
    P::Q::Ray boundary{};boundary.isRay=1;boundary.swept=1;boundary.start[0]=-90;boundary.start[1]=90;boundary.delta[0]=20;
    G::Frame angled{{0,0,0},{0,45,0}};
    assert(P::CoverageGaps(boundary,angled,angled,false)&1); // review: omitted front brush at (-80,90,0)
    P::Q::Ray center{};center.isRay=1;center.swept=1;center.start[0]=60;center.delta[0]=-120;
    assert(!P::CoverageGaps(center,{},{{256,0,0},{0,0,0}},true));
    center.start[0]=-90;center.delta[0]=-180;assert(P::CoverageGaps(center,{},{{256,0,0},{0,0,0}},true)&4);
    std::puts("PortalGroup geometry tests passed");
}
