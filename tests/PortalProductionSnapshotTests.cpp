#include "../src/Portal/PortalProductionSnapshot.h"
#include "../src/Portal/PortalSharedCalibration.h"
#include "fixtures/PortalModelOutline.h"
#include <cassert>
#include <cstdio>
namespace P=PortalProductionSnapshot;namespace C=PortalSharedCalibration;namespace G=PortalGroupGeometry;
static PortalModelAperture::Matrix Matrix(G::Frame f,G::V boneAngles={})
{
    auto rotation=G::Rotation(f.angles),bone=G::Rotation(boneAngles);PortalModelAperture::Matrix m{};
    for(unsigned i=0;i<3;++i){for(unsigned j=0;j<3;++j)for(unsigned k=0;k<3;++k)m[4*i+j]+=float(rotation.row[i][k]*bone.row[k][j]);m[4*i+3]=float(f.center[i]);}return m;
}
static C::Input Calibration()
{
    C::Input c;c.version={9,3};c.mapName="synthetic-complete";const auto outline=PortalModelOutlineFixture();
    for(unsigned side=0;side<2;++side)
    {
        auto& f=c.measured[side];f.asset={side?"models/blackops/portal_og.mdl":"models/blackops/portal.mdl",std::string(64,'a'),std::string(64,'b'),1};
        f.format=PortalModelAperture::Measurement::Format::SingleBonePoseSpace;f.count=outline.count;f.poseToBone=Matrix({});
        for(unsigned i=0;i<f.count;++i)f.vertices[i]={outline.vertices[i].left,0,outline.vertices[i].up};
        auto& s=c.observed[side];s.asset=f.asset;s.context={9,3,side,{{double(side)*400+.5,0,0},{}}};
        s.pose.complete=true;s.pose.boneCount=1;s.pose.modelToWorld=Matrix(s.context.renderFrame);s.pose.boneToWorld=Matrix(s.context.renderFrame,{0,90,0});c.mountedIdentity[side]=true;
    }
    return c;
}
int main()
{
    auto calibration=Calibration();const auto pair=C::Build(calibration);assert(pair&&pair->sides[0].collision.center.x==0);
    auto missing=calibration;missing.mountedIdentity[1]=false;assert(!C::Build(missing));missing=calibration;missing.observed[1].context.pair++;assert(!C::Build(missing));
    P::Input input;input.version=calibration.version;input.mapName=calibration.mapName;input.settings={.1,-.01,-.5,500,-.01,1.01,.1};
    for(unsigned side=0;side<2;++side)
    {
        auto& s=input.sides[side];s.calibration=pair->sides[side];s.coverage={PortalStaticQuery::All,{{-1000,-1000,-1000},{1000,1000,1000}}};
        s.generated={true,"carrying-face",3,0,0};
        P::Brush b;b.shape=G::Box({20+400.*side,-80,-80},{30+400.*side,80,80},int(side));b.metadata.complete=true;b.metadata.index=side;b.metadata.map=9;b.metadata.contents=1;
        for(const auto& plane:b.shape.planes){PortalBrushMetadata::Face face;face.plane=plane;face.surface={true,"source-face",8,0,0};b.metadata.faces.push_back(face);}s.brushes.push_back(b);
        P::Prop p;p.index=15;p.metadata={true,1,17,"fixture"};p.world={G::Box({50+400.*side,-20,-20},{60+400.*side,20,20})};s.props.push_back(p);
        PortalStaticGeometry::Triangle t;t.source=2;t.points={G::V{0,-100,-50},{0,100,-50},{100,0,-50}};t.surface=21;t.contents=1;t.triangleFlags=3<<6;s.triangles={t};
    }
    for(unsigned entry=0;entry<2;++entry)
    {auto r=P::Build(input,entry);if(!r.ready)printf("failed: %s\n",r.reason);assert(r.ready&&r.scene.calibrated&&r.models.calibrated&&r.models.models.size()==8);
     assert(r.scene.collision[0].center.x==400.*entry);unsigned terrain=0,props=0,holes=0;
     for(const auto& i:r.scene.items){terrain+=i.kind==PortalStaticQuery::Kind::Displacement;props+=i.kind==PortalStaticQuery::Kind::Prop;holes+=i.group==G::Hole;}
     assert(terrain==2&&props==2&&holes==1);}
    // The captured standing hull on c2m1_highway has feet 54 units below
    // centre. Keep the measured contour for normal snapshots and rendering.
    {
        namespace A=PortalApertureQuery;
        const auto trial=P::Build(input,0,P::Opening::StandingProbe);
        const auto measured=P::Build(input,0);
        assert(trial.ready&&measured.ready&&input.sides[0].calibration.observation.outline.count==24);
        assert(trial.models.aperture[0].count==4&&trial.scene.aperture[1].count==4&&measured.scene.aperture[0].count==24);
        auto check=[](const P::Result& r,double offset) {
            const A::Sweep sweep{{16,offset,-54},{-64,offset,-54},{-16,-16,0},{16,16,71}};
            return A::Evaluate(r.scene.collision[0],r.scene.aperture[0],sweep).state;
        };
        assert(check(measured,0)==A::State::Blocked&&check(trial,0)==A::State::Fits);
        assert(check(trial,20)==A::State::Blocked);
        auto tilted=input;tilted.sides[1].calibration.collision.angles.x=25;
        assert(!P::Build(tilted,0,P::Opening::StandingProbe).ready);
    }
    auto split=input;
    for(unsigned side=0;side<2;++side)
    {
        const double x=400.*side;
        auto& props=split.sides[side].props;
        auto& pieces=props[0].world;
        pieces={G::Box({x-10,-4,-4},{x+10,4,4}),G::Box({x-30,-6,-2},{x-20,6,2})};
        pieces[0].contents=pieces[1].contents=0; // extracted geometry has no studio contents
        P::Prop removed=props[0];removed.index=19;removed.world.erase(removed.world.begin());
        props.push_back(removed);
    }
    for(unsigned entry:{0u,1u})
    {
        auto result=P::Build(split,entry);assert(result.ready);
        for(unsigned side:{0u,1u})
        {
            const auto& records=result.scene.props[side];assert(records.size()==2);
            assert(records[0].inputPieces==2&&records[0].outputPieces==1&&records[0].sourceIndex==15);
            assert(records[0].item<result.scene.items.size()&&records[0].bounds.mins.x==400.*(side^entry)-30);
            assert(records[1].inputPieces==1&&!records[1].outputPieces&&records[1].item==UINT32_MAX&&records[1].sourceIndex==19);
        }
        unsigned count=0;
        for(const auto& item:result.scene.items)if(item.kind==PortalStaticQuery::Kind::Prop)
        {
            const auto& pieces=result.models.models[item.model].pieces;
            assert(item.sourceIndex==15&&pieces.size()==1);
            const unsigned sourceSide=entry^(item.group==G::Remote);
            G::V low,high;G::Bounds(pieces[0],low,high);
            assert(std::abs(low.x-(sourceSide*400.+split.settings.front))<.0001&&high.x==sourceSide*400.+10);
            assert(pieces[0].contents==0&&item.contents==1&&item.surfaces[0].props==17);++count;
        }
        assert(count==2);
    }
    auto bad=input;bad.sides[1].coverage.completeKinds&=~PortalStaticQuery::Displacements;assert(!P::Build(bad,0).ready);
    bad=input;bad.sides[0].props[0].metadata.complete=false;assert(!P::Build(bad,0).ready);
    bad=input;bad.sides[0].brushes[0].metadata.map++;assert(!P::Build(bad,0).ready);
    auto placed=C::Place(pair->sides[0].observation,{{0,0,30},{0,0,90}},{true,{0,0,0},{0,0,1},10},.5);
    assert(placed.status==PortalGeometryCalibration::Status::Ready&&placed.snapped&&placed.render.angles.z==90&&std::fabs(placed.gapAfter)<1e-6);
    auto broken=split;broken.sides[1].props[1].world[0].refs[0].line=UINT16_MAX;
    assert(!P::Build(broken,0).ready&&!P::Build(broken,1).ready);
    puts("Production snapshot/shared calibration passed: both directions, standing probe, prop cuts and removal records.");
}
