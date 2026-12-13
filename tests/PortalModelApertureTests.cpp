#include "../src/Portal/PortalModelAperture.h"
#include "fixtures/PortalModelOutline.h"
#include <cmath>
#include <cstdio>
#include <limits>
#include <cstdlib>

namespace M=PortalModelAperture; namespace G=PortalGroupGeometry;
namespace A=PortalApertureQuery; namespace C=PortalGeometryCalibration;
#define CHECK(x) do { if(!(x)){std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);std::exit(1);} } while(0)
static M::Matrix Matrix(G::Frame f)
{
    auto r=G::Rotation(f.angles);M::Matrix m{};
    for(unsigned i=0;i<3;++i){for(unsigned j=0;j<3;++j)m[4*i+j]=float(r.row[i][j]);m[4*i+3]=float(f.center[i]);}
    return m;
}
static M::Measurement Face()
{
    M::Measurement f;f.asset={"models/blackops/portal.mdl",std::string(64,'a'),std::string(64,'b'),1};
    f.format=M::Measurement::Format::SingleBonePoseSpace;f.poseToBone=Matrix({});
    auto outline=PortalModelOutlineFixture();f.count=outline.count;
    for(unsigned i=0;i<f.count;++i) f.vertices[i]={outline.vertices[i].left,0,outline.vertices[i].up};
    return f;
}
static M::Sample Sample(const M::Measurement& f,G::Frame frame={{12,30,-20},{0,0,0}})
{
    M::Sample s;s.asset=f.asset;s.context={5,7,0,frame};s.pose.complete=true;s.pose.boneCount=1;
    s.pose.modelToWorld=Matrix(frame);
    auto r=G::Rotation(frame.angles);auto quarter=G::Rotation({0,90,0});s.pose.boneToWorld=Matrix(frame);
    for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j){double v=0;
        for(unsigned k=0;k<3;++k)v+=r.row[i][k]*quarter.row[k][j];s.pose.boneToWorld[4*i+j]=float(v);}
    return s;
}
static void SameOutline(const M::Result& r)
{
    CHECK(r.status==M::Status::Mapped);CHECK(r.observation.evidence==C::Evidence::ApertureOutline);
    auto e=PortalModelOutlineFixture();CHECK(r.observation.outline.count==e.count);
    for(unsigned i=0;i<e.count;++i){CHECK(std::fabs(e.vertices[i].left-r.observation.outline.vertices[i].left)<.0001);
        CHECK(std::fabs(e.vertices[i].up-r.observation.outline.vertices[i].up)<.0001);}
}
int main()
{
    // Actual pe-6B16E1AD samples (JSONL SHA 7aca1273...), preserved float values.
    {auto f=Face();auto s=Sample(f,{{-583.71875,-1520.46875,-65.96875},{0,90,0}});
        s.pose.modelToWorld={-4.371138828673793e-08f,-1,0,-583.71875f,1,-4.371138828673793e-08f,0,-1520.46875f,0,0,1,-65.96875f};
        s.pose.boneToWorld={-.9999999403953552f,-1.5060094256114098e-06f,0,-583.71875f,1.5060094256114098e-06f,-.9999999403953552f,0,-1520.46875f,0,0,1,-65.96875f};
        auto r=M::Map(f,s,s.context);SameOutline(r);CHECK(r.maximumPlaneError<.0002);
        CHECK(r.observation.revision==f.asset.revision);CHECK(r.observation.identity.find(f.asset.mdlSha256)!=std::string::npos);}
    {auto f=Face();f.asset.modelName="models/blackops/portal_og.mdl";auto s=Sample(f,{{-780.46875,-1344.0625,-65.96875},{0,0,0}});
        s.context.side=1;s.pose.boneToWorld={4.231929779052734e-06f,-.9999999403953552f,0,-780.46875f,.9999999403953552f,4.231929779052734e-06f,0,-1344.0625f,0,0,1,-65.96875f};
        auto r=M::Map(f,s,s.context);SameOutline(r);CHECK(r.maximumPlaneError>.0001 && r.maximumPlaneError<.0002);}
    {auto f=Face();for(G::V angles: {G::V{37,121,59},G::V{-90,72,44},G::V{90,-30,0},G::V{0,0,90}}){
        auto s=Sample(f,{{100,-200,50},angles});SameOutline(M::Map(f,s,s.context));}}
    // A non-identity bind matrix must be composed, not ignored or applied twice.
    {auto f=Face();f.poseToBone=Matrix({{0,0,0},{0,90,0}});auto s=Sample(f);s.pose.boneToWorld=s.pose.modelToWorld;
        SameOutline(M::Map(f,s,s.context));f.poseToBone=Matrix({});CHECK(M::Map(f,s,s.context).status==M::Status::Invalid);}
    {auto f=Face();auto s=Sample(f);auto active=s.context;
        active.map++;CHECK(M::Map(f,s,active).status==M::Status::Stale);active=s.context;active.pair++;
        CHECK(M::Map(f,s,active).status==M::Status::Stale);active=s.context;active.side=1;
        CHECK(M::Map(f,s,active).status==M::Status::Stale);active=s.context;active.renderFrame.center.z+=.1;
        CHECK(M::Map(f,s,active).status==M::Status::Stale);active=s.context;active.renderFrame.angles.z=1;
        CHECK(M::Map(f,s,active).status==M::Status::Stale);}
    {auto f=Face();for(unsigned field=0;field<4;++field){auto s=Sample(f);
        if(field==0)s.asset.modelName="other.mdl";if(field==1)s.asset.mdlSha256[0]='c';
        if(field==2)s.asset.vvdSha256[0]='c';if(field==3)s.asset.revision++;
        CHECK(M::Map(f,s,s.context).status==M::Status::Invalid);}
        auto s=Sample(f);f.asset.mdlSha256.clear();CHECK(M::Map(f,s,s.context).status==M::Status::Unmeasured);}
    {auto f=Face();auto s=Sample(f);s.pose.complete=false;CHECK(M::Map(f,s,s.context).status==M::Status::Unmeasured);
        s=Sample(f);s.pose.boneCount=2;CHECK(M::Map(f,s,s.context).status==M::Status::Invalid);
        s=Sample(f);f.format=M::Measurement::Format::Unknown;CHECK(M::Map(f,s,s.context).status==M::Status::Unmeasured);}
    {auto f=Face();for(unsigned which=0;which<3;++which)for(unsigned bad=0;bad<4;++bad){auto s=Sample(f);auto copy=f;
        auto& m=which==0?s.pose.modelToWorld:(which==1?s.pose.boneToWorld:copy.poseToBone);
        if(bad==0)for(unsigned i=0;i<3;++i)m[4*i]*=2;
        if(bad==1)for(unsigned i=0;i<3;++i)m[4*i]*=-1;
        if(bad==2)m[0]=std::numeric_limits<float>::quiet_NaN();if(bad==3)m[2]+=.2f;
        CHECK(M::Map(copy,s,s.context).status==M::Status::Invalid);}}
    {auto f=Face();auto s=Sample(f);s.pose.boneToWorld[3]+=.02f;CHECK(M::Map(f,s,s.context).status==M::Status::Invalid);
        s=Sample(f);f.vertices[5].y=.02;CHECK(M::Map(f,s,s.context).status==M::Status::Invalid);
        f=Face();f.vertices[5]=f.vertices[4];CHECK(M::Map(f,s,s.context).status==M::Status::Invalid);
        f=Face();f.count=33;CHECK(M::Map(f,s,s.context).status==M::Status::Invalid);}
    {auto f=Face();auto s=Sample(f);s.context.map=0;CHECK(M::Map(f,s,s.context).status==M::Status::Invalid);
        s=Sample(f);s.context.side=2;CHECK(M::Map(f,s,s.context).status==M::Status::Invalid);
        s=Sample(f);s.pose.modelToWorld[3]+=.02f;CHECK(M::Map(f,s,s.context).status==M::Status::Invalid);}
    {auto f=Face();auto s=Sample(f,{});auto r=M::Map(f,s,s.context);SameOutline(r);
        A::Sweep corner{{10,25,40},{-10,25,40},{-1,-2,-2},{1,2,2}};
        CHECK(A::Evaluate({},A::Rectangle(32,54),corner).state==A::State::Fits);
        CHECK(A::Evaluate({},r.observation.outline,corner).state==A::State::Blocked);}
    {auto f=Face();auto s=Sample(f,{{0,0,40},{0,0,90}});auto r=M::Map(f,s,s.context);SameOutline(r);
        C::Input in;in.observation=r.observation;in.surface=s.context.renderFrame;in.renderNormalOffset=.5;
        in.floor={true,{0,0,0},{0,0,1},20};auto calibrated=C::Resolve(in);
        CHECK(calibrated.status==C::Status::Ready && calibrated.snapped);
        CHECK(std::fabs(calibrated.collision.center.z-31.6611)<.0001);
        CHECK(calibrated.collision.angles.z==90 && calibrated.render.angles.z==90);
        CHECK(std::fabs(calibrated.render.center.x-calibrated.collision.center.x-.5)<.00001);}
    std::puts("PortalModelAperture: 12 captured-pose/identity/contour/calibration groups passed");
}
