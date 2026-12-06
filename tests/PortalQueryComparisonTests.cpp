#include "../src/Portal/PortalQueryComparisonPolicy.h"
#include "../src/Portal/PortalQueryComparisonCapture.h"
#include <cassert>
#include <cmath>
#include <iostream>
namespace Q=PortalQueryComparisonPolicy;
namespace B=PortalBspQuery;
int main(int argc,char** argv)
{
    // Four consecutively attempted ground quadrants must all receive samples.
    Q::Sampler groundSampling;
    unsigned groundSamples[4]{};
    const unsigned groundCallers[]={0xf5191,0xf5268,0xf533a,0xf540f};
    for(unsigned iteration=0;iteration<16;++iteration)
        for(unsigned quadrant=0;quadrant<4;++quadrant)
            if(groundSampling.Take(1,Q::ClassifySite(1,groundCallers[quadrant]))==Q::Selection::Sample)
                ++groundSamples[quadrant];
    for(auto samples:groundSamples) assert(samples>=2);
    Q::Sampler branches;
    for(unsigned i=0;i<4096;i++) branches.Take(1,Q::Site::BBoxList);
    assert(branches.Take(1,Q::Site::BBoxDirect)==Q::Selection::Sample);
    assert(branches.Take(2,Q::Site::BBoxList)==Q::Selection::Sample);
    assert(branches.sites[0][0].sampled==64 && branches.sites[0][1].sampled==1);
    Q::Sampler returning;
    assert(returning.Take(1,Q::Site::Ground0)==Q::Selection::Sample);
    for(unsigned i=0;i<99;i++) returning.Take(1,Q::Site::Ground0,Q::Eligibility::Outside);
    for(unsigned i=0;i<7;i++) assert(returning.Take(1,Q::Site::Ground0)==Q::Selection::Stride);
    assert(returning.Take(1,Q::Site::Ground0)==Q::Selection::Sample);
    returning.Take(1,Q::Site::Ground0,Q::Eligibility::Unsupported);
    returning.Take(1,Q::Site::Ground0,Q::Eligibility::Invalid);
    const auto& rc=returning.sites[0][4];
    assert(rc.seen==110 && rc.inside==9 && rc.sampled==2 && rc.outside==99 && rc.unsupported==1 && rc.invalid==1 && rc.stride==7);
    bool ready=false; unsigned initialized=0,checked=0;
    auto initialize=[&] { ++initialized; ready=true; return true; };
    auto inspect=[&] { ++checked; return ready; };
    assert(Q::PrepareSnapshot(false,true,initialize,inspect)==Q::Preparation::Ready);
    assert(ready && initialized==1 && checked==1); // cold map, no portal placement required
    assert(Q::PrepareSnapshot(false,true,initialize,inspect)==Q::Preparation::Ready);
    assert(initialized==2); // initializer verifies current map even if a cached flag was true
    assert(Q::PrepareSnapshot(true,true,initialize,inspect)==Q::Preparation::ModifiedWorld);
    assert(Q::PrepareSnapshot(false,false,initialize,inspect)==Q::Preparation::InvalidPosition);
    assert(initialized==2 && checked==2); // no capture before mutation/input guard
    assert(Q::PrepareSnapshot(false,true,[]{return false;},inspect)==Q::Preparation::InitializationFailed);
    assert(checked==2);
    assert(Q::PrepareSnapshot(false,true,[]{return true;},[]{return false;})==Q::Preparation::IncompleteSnapshot);
    B::Plane split[]={{{1,0,0},0}};
    B::Node nodes[]={{0,-1,-2}};
    B::Leaf leaves[]={{0,2},{2,1}};
    std::uint16_t refs[]={0,1,0};
    B::Brush brushes[]={{1,B::kBoxBrushSideCount,0},{2,B::kBoxBrushSideCount,1}};
    B::BoxBrush boxes[]={{{-20,-20,-20},{20,20,20}},{{-6,-6,-6},{-5,5,5}}};
    B::BspView view{{split,1,nodes,1,2,0},{split,1,nullptr,0,brushes,2,boxes,2},leaves,2,refs,3};
    Q::Region region{{0,0,0},{10,10,10}};
    auto candidates=Q::Collect(view,region,256);
    assert(candidates.ok && candidates.brushes.size()==2); // both sides and dedup
    assert(!Q::Collect(view,region,1).ok); // no silent candidate truncation
    nodes[0].frontChild=0; assert(!Q::Collect(view,region,256).ok); nodes[0].frontChild=-1;
    std::vector<B::Plane> planes;
    assert(Q::Planes(view.geometry,0,planes) && planes.size()==6);
    assert(planes[0].distance==20 && planes[1].normal.x==-1);
    Q::GeometrySnapshot snapshot;
    assert(Q::CaptureGeometry(view.geometry,0,{10,20,30},snapshot));
    assert(snapshot.brush==0 && snapshot.contents==1 && snapshot.box && snapshot.firstSide==0);
    assert(snapshot.planes.size()==6 && snapshot.nativePlanes.size()==24);
    const float shifted[]={10,30,0,40,-10,50};
    for(unsigned i=0;i<6;i++) {
        assert(snapshot.nativePlanes[i*4+3]==shifted[i]);
        assert(snapshot.planeIndices[i]==-1 && snapshot.sideIndices[i]==-1);
    }
    assert(boxes[0].maxs.x==20); // source remains immutable
    assert(!Q::CaptureGeometry(view.geometry,0,{NAN,0,0},snapshot));
    B::Plane tetraPlanes[]={{{1,0,0},20},{{0,1,0},20},{{0,0,1},20},{{-0.577350269f,-0.577350269f,-0.577350269f},20}};
    B::BrushSide tetraSides[]={{0,true},{0,true},{1,true},{2,true},{3,true}};
    B::Brush tetraBrush{1,4,1};
    B::BrushGeometryView tetra{tetraPlanes,4,tetraSides,5,&tetraBrush,1,nullptr,0};
    assert(Q::CaptureGeometry(tetra,0,{10,20,30},snapshot));
    assert(!snapshot.box && snapshot.planeIndices==std::vector<int>({0,1,2,3}) && snapshot.sideIndices==std::vector<int>({1,2,3,4}));
    assert(snapshot.nativePlanes[3]==10 && snapshot.nativePlanes[7]==0 && snapshot.nativePlanes[11]==-10);
    tetraSides[2].hasPlane=false; assert(!Q::CaptureGeometry(tetra,0,{0,0,0},snapshot));
    assert(snapshot.planes.empty());
    B::BrushSide sides[]={{0,true}}; B::Brush polygon{1,1,0};
    B::BrushGeometryView poly{split,1,sides,1,&polygon,1,nullptr,0};
    assert(Q::Planes(poly,0,planes) && planes[0].normal.x==1);
    sides[0].planeIndex=8; assert(!Q::Planes(poly,0,planes));
    Q::Ray ray{}; ray.extents[0]=1; ray.extents[1]=1; ray.extents[2]=1; ray.swept=1;
    ray.delta[0]=8; assert(Q::Inside(ray,region));
    auto inside=Q::InspectRegion(ray,region); assert(inside.validMargin && inside.margin.x==1 && inside.margin.y==9);
    ray.delta[0]=10; assert(!Q::Inside(ray,region));
    assert(Q::InspectRegion(ray,region).margin.x==-1);
    ray.delta[0]=0; ray.swept=0; assert(Q::Inside(ray,region)); // position test
    ray.axis=123; assert(!Q::Inside(ray,region)); ray.axis=0;
    ray.start[0]=NAN; assert(!Q::Inside(ray,region)); ray.start[0]=0;
    assert(Q::Classify(1,0xf56c4)==Q::Role::BBox);
    assert(Q::Classify(2,0xff507)==Q::Role::Hull);
    assert(Q::Classify(1,0xf5191)==Q::Role::Ground);
    assert(Q::Classify(2,0xff655)==Q::Role::Position);
    assert(Q::Classify(1,0xdead)==Q::Role::Other);
    Q::Sampler sampler;
    assert(sampler.Take(1,Q::Site::BBoxList)==Q::Selection::Sample);
    assert(sampler.Take(1,Q::Site::BBoxList)==Q::Selection::Stride);
    assert(sampler.Take(2,Q::Site::BBoxList)==Q::Selection::Sample); // independent domain quota
    assert(sampler.Take(1,Q::Site::Position)==Q::Selection::Sample);
    assert(sampler.Take(1,Q::Site::Position)==Q::Selection::Sample);
    for(unsigned i=0;i<5000;i++) sampler.Take(1,Q::Site::Position);
    assert(sampler.sampled[0][3]==Q::kPerRoleLimit && sampler.Take(1,Q::Site::Position)==Q::Selection::Limit);
    Q::Trace a{}; a.fraction=0; a.startsolid=1; a.allsolid=1;
    Q::Trace b{}; b.fraction=1;
    Q::Reduction reduction; reduction.Add(a,17); reduction.Add(b,18);
    assert(reduction.anyStart && reduction.anyAll && reduction.selected==17);
    assert(reduction.nearest.allsolid==1); // retain native overlap contract, never clear flags
    Q::QueryState state;
    {
        Q::QueryGuard outer(state); assert(state.ShouldCompare());
        { Q::QueryGuard fallback(state); assert(!state.ShouldCompare()); }
        assert(state.ShouldCompare());
        { Q::ShadowGuard shadow(state); assert(!state.ShouldCompare());
          { Q::ShadowGuard nested(state); assert(state.shadow); }
          assert(state.shadow); }
        assert(state.ShouldCompare());
    }
    assert(!state.ShouldCompare() && !state.shadow);
    Q::Sampler reentry;
    for(unsigned i=0;i<2000;i++) reentry.Take(1,Q::Site::Position,Q::Eligibility::Outside);
    assert(reentry.sampled[0][3]==0 && reentry.Take(1,Q::Site::Position)==Q::Selection::Sample);
    assert(Q::ActiveFault(true,true));
    assert(!Q::ActiveFault(false,true)); // stopped C02 must not stop a later baseline C03
    assert(!Q::ActiveFault(true,false));
    // Cross-language contract fixture uses the same serializers as the injected DLL.
    if(argc==2)
    {
        namespace C=PortalQueryComparisonCapture;
        Q::GeometrySnapshot geometry;
        assert(Q::CaptureGeometry(view.geometry,0,{10,20,30},geometry));
        FILE* file=nullptr; assert(fopen_s(&file,argv[1],"wb")==0 && file);
        C::Header header; header.build="cpp-fixture"; header.map="maps/test\"map.bsp";
        header.movement="movement.jsonl"; header.reason="console"; header.epoch=1; header.generation=7;
        header.models=1; header.thread=1; header.frequency=10000000; header.center={10,20,30};
        C::WriteHeader(file,header); C::WriteGeometry(file,geometry,0);
        C::Record record; record.seq=1; record.cmd=44; record.tick=50; record.domain=1;
        record.role=3; record.site=8; record.kind=9; record.callerRva=0xf5835; record.caller=0x100f5835;
        record.thread=1; record.mask=1; record.count=1;
        record.ok=record.guards=record.rayUnchanged=record.originalUnchanged=true;
        record.ray.isRay=1; record.models[0].brush=0;
        C::WriteRecord(file,record);
        Q::Sampler sampling; sampling.Take(1,Q::Site::Position);
        C::Footer footer; footer.records=1; footer.created=footer.destroyed=1;
        C::WriteFooter(file,footer,sampling);
        assert(fflush(file)==0); assert(fclose(file)==0);
    }
    std::cout << "PortalQueryComparison policy tests passed\n";
}
