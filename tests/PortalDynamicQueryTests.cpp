#include "../src/Portal/PortalDynamicQuery.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <stdexcept>
namespace D=PortalDynamicQuery; namespace S=PortalStaticQuery;
namespace Q=S::Q; namespace G=S::G; namespace P=S::P;
static bool Near(double a,double b){return std::fabs(a-b)<1e-7;}
static void Equal(G::V a,G::V b){for(unsigned i=0;i<3;++i)assert(Near(a[i],b[i]));}
static bool Hit(const Q::Trace& t){return t.fraction<1||t.startsolid||t.allsolid;}
static Q::Trace Trace(const Q::Ray& ray,float fraction=1,Q::Word entity=0)
{
    Q::Trace t;t.fraction=fraction;t.entity=entity;
    for(unsigned i=0;i<3;++i){t.start[i]=ray.start[i]+ray.offset[i];t.end[i]=t.start[i]+fraction*ray.delta[i];}
    if(fraction<1){t.normal[0]=-1;t.contents=1;}
    return t;
}
struct Fake : D::Backend
{
    struct Row{D::Entity entity;unsigned side;bool alive=true;S::Filter filter=S::Filter::Allow;D::Hit hit;};
    D::Context context;S::Request request;S::Result base;
    bool active=true,enumerationFailure=false,clipFailure=false,throwFilter=false;
    std::vector<Row> rows;std::vector<Q::Ray> rays;std::vector<G::Pose> poses;
    std::vector<PortalStaticGeometry::Box> bounds;std::vector<unsigned> sides;
    unsigned staticCalls=0,filterCalls=0,clipCalls=0;
    std::function<void(unsigned)> duringFilter,duringClip;
    std::function<void()> duringStatic,duringEnumerate;
    Fake()
    {
        context.version={8,12};context.collision[0]={{20,30,40},{17,36,23}};
        context.collision[1]={{300,500,700},{-31,77,-19}};
        request.version=context.version;request.domain=P::Domain::Client;
        request.world={P::Domain::Client,8,0x1000};request.mask=0x200400b;
        request.ray.start[0]=25;request.ray.start[1]=31;request.ray.start[2]=60;
        request.ray.delta[0]=20;request.ray.delta[1]=-7;request.ray.delta[2]=3;
        request.ray.offset[2]=-36;request.ray.extents[0]=16;request.ray.extents[1]=16;request.ray.extents[2]=36;
        request.ray.swept=1;std::memset(request.ray.pad,0x5a,sizeof(request.ray.pad));
        base.status=S::Status::CompleteStatic;base.trace=Trace(request.ray);base.remoteRelevant=true;
    }
    void Add(unsigned side,float fraction,Q::Word handle=UINT32_MAX)
    {
        const auto n=static_cast<unsigned>(rows.size()+1);Row row;
        row.entity={{8,handle==UINT32_MAX?0x55000000+n:handle,request.domain},n};row.side=side;
        row.hit.trace=Trace(request.ray,fraction,Hit(Trace(request.ray,fraction))?0x5000+n:0);
        row.hit.surfaceName="dynamic";rows.push_back(row);
    }
    bool Current(S::Version v) const override{return active&&v.map==8&&v.pair==12;}
    bool Current(const D::Entity& entity) const override
    {
        for(const auto& r:rows)if(r.entity.token==entity.token)
            return r.alive&&r.entity.identity.map==entity.identity.map&&r.entity.identity.handle==entity.identity.handle
                &&r.entity.identity.domain==entity.identity.domain;
        return false;
    }
    S::Result Static(const S::Request& r) override
    {
        ++staticCalls;assert(r.mask==request.mask);if(duringStatic)duringStatic();return base;
    }
    D::Enumeration Enumerate(unsigned side,P::Domain domain,const PortalStaticGeometry::Box& box,const D::Visitor& visit) override
    {
        assert(domain==request.domain);sides.push_back(side);bounds.push_back(box);
        const auto copy=rows;for(const auto& r:copy)if(r.side==side&&!visit(r.entity))return D::Enumeration::Stopped;
        if(duringEnumerate)duringEnumerate();
        return enumerationFailure?D::Enumeration::Unavailable:D::Enumeration::Complete;
    }
    S::Filter Filter(const D::Entity& entity,Q::Word mask) override
    {
        ++filterCalls;assert(mask==request.mask);if(throwFilter)throw std::runtime_error("filter");
        const auto index=static_cast<unsigned>(entity.token-1);if(duringFilter)duringFilter(index);return rows[index].filter;
    }
    bool Clip(const D::Entity& entity,const Q::Ray& ray,Q::Word mask,const G::Pose& pose,D::Hit& hit) override
    {
        ++clipCalls;assert(mask==request.mask);rays.push_back(ray);poses.push_back(pose);
        const auto index=static_cast<unsigned>(entity.token-1);if(duringClip)duringClip(index);
        hit=rows[index].hit;return !clipFailure;
    }
    D::Result Run(){return D::Query(context,request,*this);}
};
int main()
{
    unsigned groups=0;
    // An invalidated entrance must stop before opening an exit scan,
    // even if no winner would otherwise depend on an entrance entity.
    for(bool denied:{false,true})
    {
        Fake f;
        if(denied){f.Add(0,.5f);f.rows[0].filter=S::Filter::Deny;}
        f.duringEnumerate=[&]{f.active=false;};
        auto r=f.Run();
        assert(r.status==D::Status::Stale&&!r.trace.entity&&!f.clipCalls);
        assert(f.sides==std::vector<unsigned>({0})&&f.filterCalls==unsigned(denied));
        ++groups;
    }
    // One combined check at each boundary, no successful result carried
    // across enumeration, filtering, clipping or final selection.
    for(unsigned stop=0;stop<=4;++stop)for(auto domain:{P::Domain::Client,P::Domain::Server})
    {
        struct Combined final:Fake
        {
            unsigned stop=0;
            mutable unsigned checks=0;
            D::Validity Check(S::Version version,const D::Entity& e)const override
            {
                assert(version.map==context.version.map&&version.pair==context.version.pair&&e.token==1);
                if(++checks==stop)return stop==1?D::Validity::StaleContext:D::Validity::StaleEntity;
                return D::Backend::Check(version,e);
            }
        } f;
        f.stop=stop;f.request.domain=f.request.world.domain=domain;f.Add(0,.3f);
        const auto r=f.Run();
        assert(r.status==(stop?D::Status::Stale:D::Status::CompleteValue));
        assert(f.checks==(stop?stop:4)&&f.filterCalls==unsigned(stop!=1));
        assert(f.clipCalls==unsigned(!stop||stop>2));
        if(stop)assert(!r.trace.entity&&r.source==D::Source::None);
        ++groups;
    }
    // Both domains preserve the full request bytes and use inverse poses only for enumeration.
    for(auto domain:{P::Domain::Client,P::Domain::Server})
    {
        Fake f;f.request.domain=f.request.world.domain=domain;f.Add(0,.7f);f.Add(1,.2f,0);
        const auto raw=f.request.ray;const auto r=f.Run();assert(r.status==D::Status::CompleteValue);
        assert(r.source==D::Source::Dynamic&&r.side==1&&r.entity.handle==0&&r.entity.domain==domain);
        assert(r.trace.fraction==.2f&&r.trace.entity==0x5002&&r.surfaceName=="dynamic");
        assert(r.candidates==2&&r.clips==2&&f.sides==std::vector<unsigned>({0,1}));
        for(const auto& ray:f.rays)assert(!std::memcmp(&ray,&raw,sizeof(ray)));
        Equal(f.poses[0].origin,{});Equal(f.poses[1].origin,G::Link(f.context.collision[0],f.context.collision[1]).origin);
        PortalStaticGeometry::Box expected;
        assert(D::SweepBounds(raw,G::Link(f.context.collision[1],f.context.collision[0]),expected));
        Equal(expected.mins,f.bounds[1].mins);Equal(expected.maxs,f.bounds[1].maxs);
    }++groups;
    for(auto type:{S::TraceType::Everything,S::TraceType::WorldOnly,S::TraceType::EntitiesOnly,S::TraceType::FilterProps})
    {
        Fake f;f.request.type=type;f.Add(0,.4f);auto r=f.Run();assert(r.status==D::Status::CompleteValue);
        assert(f.filterCalls==(type==S::TraceType::WorldOnly?0u:1u));
        assert(f.clipCalls==f.filterCalls);
    }++groups;
    {Fake f;f.base.remoteRelevant=false;f.Add(1,.1f);auto r=f.Run();assert(r.status==D::Status::CompleteValue);
     assert(!r.remoteRelevant&&f.sides==std::vector<unsigned>({0})&&f.clipCalls==0);}++groups;
    {Fake f;f.Add(0,.1f);f.rows[0].filter=S::Filter::Deny;auto r=f.Run();assert(r.status==D::Status::CompleteValue&&r.trace.fraction==1&&f.clipCalls==0);
     f.rows[0].filter=S::Filter::Unavailable;assert(f.Run().status==D::Status::Unavailable);
     f.rows[0].filter=S::Filter::Allow;f.clipFailure=true;assert(f.Run().status==D::Status::Unavailable);}++groups;
    {Fake f;f.Add(0,.2f);f.throwFilter=true;auto r=f.Run();assert(r.status==D::Status::Unavailable&&!Hit(r.trace));
     f.throwFilter=false;f.duringClip=[&](unsigned){throw std::runtime_error("clip");};assert(f.Run().status==D::Status::Unavailable);}++groups;
    {Fake f;f.Add(0,.2f);f.duringFilter=[&](unsigned){f.rows[0].entity.identity.handle^=0x10000;};assert(f.Run().status==D::Status::Stale);
     f.duringFilter={};f.duringClip=[&](unsigned){f.rows[0].alive=false;};assert(f.Run().status==D::Status::Stale);}++groups;
    {Fake f;f.Add(0,.1f);f.Add(1,.8f);f.duringFilter=[&](unsigned i){if(i==1)f.rows[0].alive=false;};
     auto r=f.Run();assert(r.status==D::Status::Stale&&!Hit(r.trace)&&r.entity.map==0);}++groups;
    {Fake f;f.Add(0,.3f);f.Add(0,.4f);f.context.entityLimit=1;assert(f.Run().status==D::Status::Unavailable&&f.clipCalls==1);
     f.context.entityLimit=8;f.enumerationFailure=true;assert(f.Run().status==D::Status::Unavailable);
     f.enumerationFailure=false;f.duringEnumerate=[&]{f.active=false;};assert(f.Run().status==D::Status::Stale);}++groups;
    {Fake f;f.request.ray.axis=1;assert(f.Run().status==D::Status::Invalid&&f.staticCalls==0);
     f.request.ray.axis=0;f.request.version.pair=13;assert(f.Run().status==D::Status::Stale&&f.staticCalls==0);
     f.request.version.pair=12;f.Add(0,.3f);f.rows[0].entity.identity.domain=P::Domain::Server;
     assert(f.Run().status==D::Status::Invalid&&f.filterCalls==0);}++groups;
    {Fake f;f.base.trace=Trace(f.request.ray,.4f,0x1000);f.base.surfaceName="static";f.base.selected=7;f.Add(0,.4f);
     auto r=f.Run();assert(r.source==D::Source::Static&&r.staticItem==7&&r.surfaceName=="static");
     f.rows[0].hit.trace.startsolid=1;f.rows[0].hit.trace.left=.7f;r=f.Run();
     assert(r.source==D::Source::Dynamic&&r.trace.startsolid&&r.trace.left==0);
     for(unsigned i=0;i<3;++i)assert(r.trace.start[i]==f.request.ray.start[i]+f.request.ray.offset[i]);}++groups;
    {Fake f;f.request.ray.isRay=1;for(auto& v:f.request.ray.extents)v=0;
     f.base.trace=Trace(f.request.ray,.7f,0x1000);f.base.trace.startsolid=1;f.base.trace.left=.6f;f.base.trace.start[0]=37;
     f.base.surfaceName="static";f.Add(0,.3f);f.rows[0].hit.trace.left=.2f;
     auto r=f.Run();assert(r.status==D::Status::CompleteValue&&r.trace.fraction==.3f&&r.trace.left==.6f&&r.trace.start[0]==37&&r.trace.startsolid);}++groups;
    {Fake f;f.Add(0,.2f);f.rows[0].hit.trace.surface=0x1234;assert(f.Run().status==D::Status::Unavailable);
     f.rows[0].hit.trace.surface=0;f.rows[0].hit.surfaceName.clear();assert(f.Run().status==D::Status::Unavailable);
     f.rows[0].hit.surfaceName="ok";f.rows[0].hit.trace.fraction=std::numeric_limits<float>::quiet_NaN();
     assert(f.Run().status==D::Status::Unavailable);}++groups;
    // The remote broadphase must contain every corner at BOTH ends of the swept hull.
    for(double yaw:{0.,31.,90.,178.})for(double pitch:{-90.,0.,27.})for(double roll:{-62.,0.,90.})
    {
        Fake f;G::Pose pose;pose.angles={pitch,yaw,roll};pose.rotation=G::Rotation(pose.angles);pose.origin={55,-13,200};
        PortalStaticGeometry::Box bounds;assert(D::SweepBounds(f.request.ray,pose,bounds));
        for(unsigned end=0;end<2;++end)for(unsigned bits=0;bits<8;++bits)
        {
            G::V p;for(unsigned i=0;i<3;++i)p[i]=f.request.ray.start[i]+end*f.request.ray.delta[i]+((bits&(1u<<i))?1:-1)*f.request.ray.extents[i];
            p=G::Add(G::Apply(pose.rotation,p),pose.origin);
            for(unsigned i=0;i<3;++i)assert(p[i]>bounds.mins[i]&&p[i]<bounds.maxs[i]);
        }
    }++groups;
    for(double pitch:{-90.,0.,47.})for(double yaw:{0.,85.,180.})for(double roll:{-37.,0.,90.})
    {
        D::Box input;input.bounds={{-16,-13,0},{16,19,72}};input.pose.angles={pitch,yaw,roll};
        input.pose.rotation=G::Rotation(input.pose.angles);input.pose.origin={45,-87,15};D::Box output;
        assert(D::CenterBox(input,output));Equal(output.bounds.mins,{-16,-16,-36});Equal(output.bounds.maxs,{16,16,36});
        for(unsigned bits=0;bits<8;++bits)
        {
            G::V p,q;for(unsigned i=0;i<3;++i){p[i]=(bits&(1u<<i))?input.bounds.maxs[i]:input.bounds.mins[i];q[i]=(bits&(1u<<i))?output.bounds.maxs[i]:output.bounds.mins[i];}
            Equal(G::Add(G::Apply(input.pose.rotation,p),input.pose.origin),G::Add(G::Apply(output.pose.rotation,q),output.pose.origin));
        }
    }++groups;
    {D::Box input,output;input.bounds={{-1,-1,-1},{1,1,1}};output.pose.origin={8,9,10};input.pose.rotation.row[0].x=2;
     assert(!D::CenterBox(input,output));Equal(output.pose.origin,{8,9,10});input.pose.rotation={};input.pose.angles.y=20;
     assert(!D::CenterBox(input,output));input.pose.angles={};input.bounds.mins.x=3;assert(!D::CenterBox(input,output));}++groups;
    {Fake f;f.Add(0,.2f);f.rows.push_back(f.rows[0]);auto r=f.Run();assert(r.status==D::Status::CompleteValue&&f.clipCalls==1);
     Fake g;g.Add(0,0);g.rows[0].hit.trace.startsolid=g.rows[0].hit.trace.allsolid=1;g.Add(1,.2f);
     r=g.Run();assert(r.status==D::Status::CompleteValue&&r.trace.allsolid&&g.clipCalls==1&&g.sides.size()==1);}++groups;
    {Fake f;f.Add(0,.2f);const auto original=f.request.ray;f.duringStatic=[&]{f.request.ray.delta[0]=999;};
     auto r=f.Run();assert(r.status==D::Status::CompleteValue&&f.rays.size()==1&&!std::memcmp(&original,&f.rays[0],sizeof(original)));}++groups;
    {Fake f;f.Add(0,.2f);f.duringStatic=[&]{f.active=false;};assert(f.Run().status==D::Status::Stale&&f.filterCalls==0);
     Fake g;g.base.status=S::Status::Unavailable;assert(g.Run().status==D::Status::Unavailable&&g.sides.empty());}++groups;
    {Fake f;f.Add(0,.2f);for(auto& v:f.rows[0].hit.trace.normal)v=0;
     auto r=f.Run();assert(r.status==D::Status::Unavailable&&!Hit(r.trace));
     // A native SAT edge normal need not be unit length. Preserve it exactly;
     // only the absent impact normal is malformed (overlaps need no normal).
     f.rows[0].hit.trace.normal[0]=-.4f;r=f.Run();
     assert(r.status==D::Status::CompleteValue&&r.trace.normal[0]==-.4f);
     f.rows[0].hit.trace.normal[0]=0;f.rows[0].hit.trace.startsolid=1;
     assert(f.Run().status==D::Status::CompleteValue);}++groups;
    {D::Box box;box.bounds={{-1,-2,-3},{1,2,3}};Q::Ray ray;ray.start[0]=4;ray.delta[0]=-8;ray.isRay=ray.swept=1;
     const auto original=ray;Q::Trace t;assert(D::TraceBoxGeometry(box,ray,t));
     assert(Near(t.fraction,.37109375)&&t.normal[0]==1&&t.distance==1&&Near(t.end[0],1.03125));
     assert(t.contents==1&&!t.entity&&!t.surface&&!t.startsolid&&!std::memcmp(&original,&ray,sizeof(ray)));}++groups;
    {D::Box box;box.bounds={{-1,-2,-3},{1,2,3}};Q::Ray ray;ray.start[0]=4;ray.delta[0]=-8;ray.swept=1;
     ray.extents[0]=.5f;ray.extents[1]=.25f;ray.extents[2]=1;ray.offset[0]=-.5f;ray.offset[1]=-.25f;ray.offset[2]=-1;
     Q::Trace t;assert(D::TraceBoxGeometry(box,ray,t));assert(Near(t.fraction,.30859375)&&Near(t.end[0],1.03125)&&t.distance==1);
     assert(t.start[0]==3.5f&&t.normal[0]==1);}++groups;
    {D::Box box;box.bounds={{-1,-2,-3},{1,2,3}};Q::Ray ray;ray.delta[0]=4;ray.isRay=ray.swept=1;Q::Trace t;
     assert(D::TraceBoxGeometry(box,ray,t)&&t.startsolid&&!t.allsolid&&t.fraction==0);
     assert(Near(t.left,.2578125)&&Near(t.start[0],1.03125)&&t.end[0]==0&&t.normal[0]==0);}++groups;
    {D::Box box;box.bounds={{-1,-2,-3},{1,2,3}};Q::Ray ray;ray.isRay=1;Q::Trace t;
     assert(D::TraceBoxGeometry(box,ray,t)&&t.startsolid&&t.allsolid&&t.left==0&&t.fraction==0);
     ray.start[1]=10;assert(D::TraceBoxGeometry(box,ray,t)&&!Hit(t)&&t.contents==0&&t.end[1]==10);}++groups;
    {D::Box box;box.bounds={{-16,-16,0},{16,16,72}};box.pose.angles={0,90,0};box.pose.rotation=G::Rotation(box.pose.angles);
     Q::Ray ray;ray.start[2]=200;ray.delta[2]=-400;ray.extents[0]=16;ray.extents[1]=13;ray.extents[2]=36;ray.swept=1;
     Q::Trace t;assert(D::TraceBoxGeometry(box,ray,t)&&Near(t.fraction,.229921875)&&t.normal[2]==1&&t.distance==72);}++groups;
    {D::Box box;box.bounds={{-1,-1,-1},{1,1,1}};Q::Ray ray;ray.start[0]=2;ray.delta[0]=-1;ray.delta[1]=1.01f;ray.isRay=ray.swept=1;
     Q::Trace t;assert(D::TraceBoxGeometry(box,ray,t)&&!Hit(t));}++groups;
    {D::Box box;box.bounds={{-1,-1,-1},{1,1,1}};Q::Ray ray;Q::Trace t;t.entity=123;
     assert(!D::TraceBoxGeometry(box,ray,t)&&t.entity==123);ray.isRay=1;box.pose.rotation.row[0].x=2;
     assert(!D::TraceBoxGeometry(box,ray,t)&&t.entity==123);}++groups;
    {Fake f;f.Add(0,.7f);f.Add(1,.2f);f.rows[1].hit.bsp={true,true,12,13,3};
     auto r=f.Run();assert(r.status==D::Status::CompleteValue&&r.bsp.adapted&&r.bsp.generatedSurface
         &&r.bsp.contentsBrush==12&&r.bsp.contactBrush==13&&r.bsp.contactKind==3);
     f.rows[0].hit.trace.fraction=.1f;r=f.Run();assert(!r.bsp.adapted&&r.bsp.contactBrush==-1);}++groups;
    {Fake f;f.Add(0,.7f);f.Add(1,.2f);f.rows[1].hit.rootBox=true;
     auto r=f.Run();assert(r.status==D::Status::CompleteValue&&r.rootBox);
     f.rows[0].hit.trace.fraction=.1f;r=f.Run();assert(!r.rootBox);}++groups;
    {Fake f;f.base.trace=Trace(f.request.ray,.4f,0x1000);f.base.surfaceName="saved-static";f.base.selected=7;
     f.base.value={true,true,3,2,2};f.base.valueQueries=5;f.Add(0,.7f);
     auto r=f.Run();assert(r.status==D::Status::CompleteValue&&r.source==D::Source::Static
         &&r.value.adapted&&r.value.generatedSurface&&r.value.model==3&&r.value.piece==2
         &&r.value.featureKind==2&&r.staticValueQueries==5&&r.surfaceName=="saved-static");
     f.rows[0].hit.trace.fraction=.2f;r=f.Run();assert(r.source==D::Source::Dynamic
         &&!r.value.adapted&&!r.value.generatedSurface&&r.value.model==UINT32_MAX&&r.staticValueQueries==5);
     f.enumerationFailure=true;r=f.Run();assert(r.status==D::Status::Unavailable
         &&!r.value.adapted&&r.staticValueQueries==5);}++groups;
    {Fake f;f.base.status=S::Status::Unavailable;f.base.valueQueries=2;
     auto r=f.Run();assert(r.status==D::Status::Unavailable&&!r.value.adapted
         &&r.staticValueQueries==2&&f.filterCalls==0&&f.clipCalls==0);}++groups;
    std::printf("PortalDynamicQuery: %u groups passed\n",groups);
}
