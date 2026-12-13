#include "fixtures/PortalEntityRayFixture.h"
#include <cmath>
#include <cstdio>
#include <cstring>
namespace H=HostEntityTest;
namespace D=PortalDynamicQuery;
namespace Q=D::Q;
using Route=H::Route;
using Type=D::S::TraceType;
#define CHECK(expr) do { if(!(expr)){std::printf("FAIL %d: %s\n",__LINE__,#expr);return 1;} } while(false)

static Q::Ray Player()
{
    Q::Ray r;
    r.start[2]=4096.f;r.offset[2]=-35.5f;r.delta[2]=1.f+1.f/2048;
    r.extents[0]=r.extents[1]=16;r.extents[2]=35.5f;r.swept=1;
    std::memset(r.pad,0xa5,sizeof(r.pad));return r;
}
static Q::Trace World(float fraction)
{
    Q::Trace t;t.fraction=fraction;t.entity=11;t.contents=1;t.normal[2]=-1;
    t.start[2]=4060.5f;t.end[2]=t.start[2]+fraction*Player().delta[2];
    return t;
}
int main()
{
    unsigned groups=0;
    const auto r=Player(),original=r;
    const auto world=World(.5f);
    // Half a ULP at the hull center is a whole ULP at the foot.
    for(auto path:{Route::Ray,Route::List,Route::Fallback})
    {
        auto span=H::Begin(path,Type::Everything,r,world);
        CHECK(span.visit&&span.entity.delta[2]==.5f);
        auto expected=r;expected.delta[2]=.5f;
        CHECK(!std::memcmp(&expected,&span.entity,sizeof(expected)));
        CHECK(!std::memcmp(&r,&original,sizeof(r)));
        CHECK(span.trace.fraction==1&&span.trace.entity==11);
        auto t=span.Finish();
        CHECK(t.entity==11&&t.fraction==.5f&&t.left==0&&t.start[2]==4060.5f);
        CHECK(t.end[2]==world.end[2]);
    }++groups;
    // The same world zero can skip the list but still allow a direct overlap.
    for(auto path:{Route::Ray,Route::List,Route::Fallback})
    {
        auto w=World(0);w.left=.375f;
        const auto old=w;
        auto span=H::Begin(path,Type::Everything,r,w);
        CHECK(span.visit==(path!=Route::List));
        if(span.visit)
        {
            CHECK(span.entity.delta[2]==0&&span.entity.swept==1&&!span.entity.isRay);
            CHECK(span.trace.left==1&&span.trace.fraction==1);
            // The internal shortened ray is not a newly constructed external request.
            D::Box b;b.bounds={{-1,-1,-1},{1,1,1}};Q::Trace untouched;untouched.entity=123;
            CHECK(!D::TraceBoxGeometry(b,span.entity,untouched)&&untouched.entity==123);
            auto overlap=World(0);overlap.entity=22;overlap.startsolid=1;overlap.left=.25f;
            CHECK(span.Consider(overlap));
            auto t=span.Finish();CHECK(t.startsolid&&t.entity==22&&t.fraction==0&&t.left==0);
        }
        else
        {
            auto t=span.Finish();CHECK(!std::memcmp(&t,&old,sizeof(t)));
        }
        CHECK(!std::memcmp(&w,&old,sizeof(w)));
    }++groups;
    {
        auto start=World(.25f);start.startsolid=1;start.left=.125f;
        CHECK(!H::Begin(Route::Ray,Type::Everything,r,start).visit);
        CHECK(!H::Begin(Route::Fallback,Type::Everything,r,start).visit);
        auto span=H::Begin(Route::List,Type::Everything,r,start);
        CHECK(span.visit&&span.trace.left==.5f);
        auto t=World(.1f);t.entity=22;t.left=.25f;t.start[2]=123;
        CHECK(span.Consider(t)&&span.trace.startsolid&&span.trace.left==.5f);
        CHECK(span.trace.start[2]==start.start[2]);
        auto result=span.Finish();CHECK(result.fraction==.025f&&result.startsolid&&result.left==0);
    }++groups;
    for(auto path:{Route::Ray,Route::List,Route::Fallback})
    {
        auto span=H::Begin(path,Type::WorldOnly,r,world);
        CHECK(!span.visit&&!span.Consider(World(.25f))&&span.Finish().fraction==.5f);
        auto ignored=World(0);ignored.allsolid=ignored.startsolid=1;
        auto only=H::Begin(path,Type::EntitiesOnly,r,ignored);
        CHECK(only.visit&&!only.trace.startsolid&&!only.trace.entity&&only.worldScale==1);
        CHECK(only.entity.delta[2]==r.delta[2]&&only.Finish().fraction==1);
        CHECK(only.Finish().end[2]==r.start[2]+r.offset[2]+r.delta[2]);
    }++groups;
    {
        auto span=H::Begin(Route::Ray,Type::Everything,r,world);
        auto hit=World(.75f);hit.entity=22;hit.end[2]=17;hit.normal[0]=-1;hit.normal[2]=0;
        CHECK(span.Consider(hit)&&span.Finish().fraction==.375f);
        const auto first=span.Finish();
        CHECK(first.end[2]==17&&first.normal[0]==-1&&first.entity==22);
        hit.entity=24;CHECK(!span.Consider(hit)&&span.Finish().entity==22);
        hit.fraction=.25f;CHECK(span.Consider(hit)&&span.Finish().fraction==.125f);
        CHECK(span.entity.delta[2]==.5f); // no further shortening after a closer entity
        hit.startsolid=1;hit.allsolid=1;hit.entity=26;hit.fraction=0;
        CHECK(span.Consider(hit)&&!span.Consider(World(0))&&span.Finish().entity==26);
    }++groups;
    {
        auto point=r;point.isRay=1;point.offset[2]=0;
        for(auto& f:point.extents)f=0;
        auto w=World(0);w.left=.75f;
        auto span=H::Begin(Route::Ray,Type::Everything,point,w);
        auto hit=World(0);hit.entity=22;hit.startsolid=1;hit.left=.25f;
        CHECK(span.Consider(hit)&&span.Finish().left==.1875f);
        auto another=H::Begin(Route::List,Type::Everything,point,world);
        CHECK(another.Consider(hit)&&another.Finish().left==.125f);
    }++groups;
    {
        auto tinyStep=r;tinyStep.delta[2]=1.f/8192;
        auto span=H::Begin(Route::Ray,Type::Everything,tinyStep,World(1));
        CHECK(span.visit&&span.entity.delta[2]==0&&span.entity.swept&&tinyStep.delta[2]!=0);
        tinyStep.swept=0;tinyStep.delta[2]=0;
        CHECK(!H::Begin(Route::List,Type::Everything,tinyStep,World(1)).entity.swept);
    }++groups;
    // Same box, three distinct segment choices. Local face coordinates are
    // binary32-exact. This checks the actual value SAT, not a native hit.
    {
        D::Box box;box.pose.origin.z=4096;
        box.bounds={{-1,-1,36+1./8192},{1,1,38}};
        auto scaled=r;scaled.delta[2]*=.5f;
        auto span=H::Begin(Route::Ray,Type::Everything,r,world);
        Q::Trace a,b,c;
        CHECK(D::TraceBoxGeometry(box,r,a)&&D::TraceBoxGeometry(box,scaled,b)
            &&D::TraceBoxGeometry(box,span.entity,c));
        CHECK(a.fraction<.5f&&b.fraction<1&&c.fraction==1);
        CHECK(!span.Consider(c)&&span.Finish().entity==11);
        std::printf("full=%.9g scaled=%.9g rounded=%.9g retained-world=%.9g\n",
            double(a.fraction),double(b.fraction),double(c.fraction),double(span.Finish().fraction));
    }++groups;
    {
        // Dynamic objects always filter. Props bypass filtering only on Everything.
        using F=H::Decision;
        for(auto type:{Type::Everything,Type::FilterProps,Type::WorldOnly,Type::EntitiesOnly})
        {
            CHECK(H::Filter(type,false)==(type==Type::WorldOnly?F::Skip:F::Ask));
            const auto prop=type==Type::Everything?F::Clip:type==Type::FilterProps?F::Ask:F::Skip;
            CHECK(H::Filter(type,true)==prop);
        }
    }++groups;
    {
        // Bounds must include the original full hull, even for an early world hit.
        H::Bounds bounds{{-16,-16,4060.5f},{16,16,4132.5f+1.f/2048}};
        CHECK(H::ChooseRoute(r,nullptr)==Route::Ray);
        CHECK(H::ChooseRoute(r,&bounds)==Route::List);
        for(unsigned axis=0;axis<3;++axis)
        {
            auto less=bounds;less.maxs[axis]=std::nextafter(less.maxs[axis],0.f);
            CHECK(H::ChooseRoute(r,&less)==Route::Fallback);
            less=bounds;less.mins[axis]=std::nextafter(less.mins[axis],10000.f);
            CHECK(H::ChooseRoute(r,&less)==Route::Fallback);
        }
        auto reverse=r;reverse.start[2]=r.start[2]+r.delta[2];reverse.delta[2]=-r.delta[2];
        CHECK(H::ChooseRoute(reverse,&bounds)==Route::List);
        auto cut=bounds;cut.maxs[2]=4132;
        CHECK(H::ChooseRoute(r,&cut)==Route::Fallback);
        auto stage=H::Begin(H::ChooseRoute(r,&cut),Type::Everything,r,World(0));
        CHECK(stage.visit&&stage.entity.delta[2]==0);
    }++groups;
    std::printf("PortalEntityRay: %u groups passed, controlled world inputs only.\n",groups);
}
