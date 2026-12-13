#include "../src/Portal/PortalStaticQuery.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <map>
namespace S=PortalStaticQuery; namespace G=PortalGroupGeometry; namespace Q=PortalQueryComparisonPolicy;
#define CHECK(x) do { if(!(x)){std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);std::exit(1);} } while(0)
static S::Item Item(unsigned model,G::Group group,S::Kind kind,unsigned index,Q::Word contents,unsigned surface)
{S::Item i;i.model=model;i.group=group;i.kind=kind;i.sourceIndex=index;i.contentsKnown=true;i.contents=contents;
 i.surfaces.push_back({true,"surface-"+std::to_string(surface),static_cast<std::uint16_t>(surface),0,0});return i;}
static S::Scene Scene()
{
    S::Scene s;s.version={3,5};s.calibrated=true;
    for(unsigned i=0;i<2;++i){s.aperture[i]=PortalApertureQuery::Rectangle(32,54);s.coverage[i]={S::All,{{-1000,-1000,-1000},{1000,1000,1000}}};}
    s.items={Item(0,G::Hole,S::Kind::Guide,0,1,0),Item(1,G::World,S::Kind::Brush,20,1,4),
        Item(2,G::World,S::Kind::Prop,15,2,17),Item(3,G::Remote,S::Kind::Displacement,42,1,9)};
    return s;
}
static S::Request Request()
{S::Request r;r.version={3,5};r.world={S::P::Domain::Client,3,0x12340000};r.mask=3;
 r.ray.start[0]=20;r.ray.delta[0]=-40;r.ray.extents[0]=16;r.ray.extents[1]=16;r.ray.extents[2]=36;r.ray.swept=1;return r;}
static S::Hit Hit(float f=1){S::Hit h;h.trace.fraction=f;if(f<1)h.trace.normal[2]=1;return h;}
struct Backend:S::Backend
{
    bool current=true,invalidate=false,invalidateFilter=false,allowTrace=true;S::Filter filter=S::Filter::Allow;
    std::map<unsigned,S::Hit> answers;std::vector<unsigned> calls,filters;std::vector<G::Pose> poses;
    Q::Ray lastRay{};
    Backend(){answers[0]=Hit();answers[0].trace.startsolid=1;}
    bool Current(S::Version)const override{return current;}
    bool Trace(const S::Item& i,const Q::Ray& ray,const G::Pose& p,S::Hit& out)override
    {calls.push_back(i.model);poses.push_back(p);lastRay=ray;out=answers[i.model];if(invalidate)current=false;return allowTrace;}
    S::Filter FilterProp(const S::Item& i,Q::Word)override{filters.push_back(i.sourceIndex);if(invalidateFilter)current=false;return filter;}
    bool Called(unsigned id)const{return std::find(calls.begin(),calls.end(),id)!=calls.end();}
};
int main()
{
    {auto s=Scene();auto q=Request();Backend b;b.answers[1]=Hit(.8f);b.answers[2]=Hit(.3f);b.answers[3]=Hit(.7f);
        auto r=S::Query(s,q,b);CHECK(r.status==S::Status::CompleteStatic && r.selected==2);
        CHECK(r.trace.fraction==.3f && r.trace.contents==2 && r.trace.surfaceProps==17 && r.trace.hitbox==16);
        CHECK(r.trace.entity==q.world.entity && r.surfaceName=="**studio**" && r.trace.surface==0);}
    {auto s=Scene();Backend b;b.answers[2]=Hit(.6f);b.answers[3]=Hit(.2f);auto r=S::Query(s,Request(),b);
        CHECK(r.status==S::Status::CompleteStatic && r.selected==3 && r.remoteRelevant);
        CHECK(r.trace.surfaceProps==9 && r.surfaceName=="surface-9" && r.trace.hitbox==0);}
    {auto s=Scene();s.items[3]=Item(3,G::Remote,S::Kind::Prop,27,1,21);Backend b;b.answers[3]=Hit(.2f);
        auto r=S::Query(s,Request(),b);CHECK(r.selected==3 && r.trace.hitbox==28 && r.trace.surfaceProps==21);
        b=Backend();b.answers[0]=Hit();r=S::Query(s,Request(),b);CHECK(r.status==S::Status::CompleteStatic && !r.remoteRelevant && !b.Called(3));}
    {auto s=Scene();auto q=Request();q.mask=1;Backend b;b.answers[2]=Hit(.1f);auto r=S::Query(s,q,b);
        CHECK(r.status==S::Status::CompleteStatic && !b.Called(2));
        q.type=S::TraceType::WorldOnly;q.mask=3;b=Backend();r=S::Query(s,q,b);CHECK(!b.Called(2) && b.Called(1));
        q.type=S::TraceType::EntitiesOnly;b=Backend();r=S::Query(s,q,b);CHECK(!b.Called(2) && !b.Called(1) && !b.Called(3));}
    {auto s=Scene();auto q=Request();q.type=S::TraceType::FilterProps;Backend b;b.filter=S::Filter::Deny;
        auto r=S::Query(s,q,b);CHECK(r.status==S::Status::CompleteStatic && !b.Called(2) && b.filters.size()==1);
        b=Backend();b.filter=S::Filter::Unavailable;CHECK(S::Query(s,q,b).status==S::Status::Unavailable);}
    {auto s=Scene();auto q=Request();Backend b;b.answers[1]=Hit(.2f);b.answers[2]=Hit(1);b.answers[2].trace.startsolid=1;
        auto r=S::Query(s,q,b);CHECK(r.status==S::Status::CompleteStatic && r.trace.startsolid && r.selected==2);
        CHECK(r.trace.entity && r.trace.contents==2 && r.trace.hitbox==16);}
    {auto s=Scene();s.items.push_back(Item(4,G::Tube,S::Kind::Guide,0,1,4));Backend b;b.answers[4]=Hit(0);b.answers[4].trace.startsolid=1;
        auto r=S::Query(s,Request(),b);CHECK(r.status==S::Status::CompleteStatic && !r.trace.startsolid && r.selected==UINT32_MAX);
        b=Backend();b.answers[4]=Hit(.4f);r=S::Query(s,Request(),b);CHECK(r.selected==4);}
    {auto s=Scene();Backend b;b.answers[1]=Hit(.5f);b.answers[1].trace.startsolid=1;b.answers[1].trace.left=.8f;b.answers[1].trace.start[2]=15;
        b.answers[2]=Hit(.2f);auto r=S::Query(s,Request(),b);CHECK(r.trace.startsolid && r.trace.fraction==.2f && r.trace.left==.8f && r.trace.start[2]==15);}
    {auto s=Scene();auto q=Request();q.version.pair++;Backend b;CHECK(S::Query(s,q,b).status==S::Status::Stale && b.calls.empty());
        q=Request();b.invalidate=true;CHECK(S::Query(s,q,b).status==S::Status::Stale);
        b=Backend();b.allowTrace=false;CHECK(S::Query(s,q,b).status==S::Status::Unavailable);}
    {auto s=Scene();Backend b;s.coverage[0].completeKinds=S::Brushes|S::Props;CHECK(S::Query(s,Request(),b).status==S::Status::Unavailable);
        s=Scene();s.coverage[1].completeKinds=S::Brushes|S::Props;b=Backend();CHECK(S::Query(s,Request(),b).status==S::Status::Unavailable);
        b=Backend();b.answers[0]=Hit();CHECK(S::Query(s,Request(),b).status==S::Status::CompleteStatic);}
    {auto s=Scene();s.coverage[0].bounds={{-20,-20,-20},{20,20,20}};Backend b;auto q=Request();q.ray.delta[0]=0;q.ray.start[0]=0;
        CHECK(S::Query(s,q,b).status==S::Status::Unavailable && b.calls.empty());
        s=Scene();s.collision[1].angles.z=45;s.coverage[1].bounds={{-1000,-20,-20},{1000,20,20}};b=Backend();
        CHECK(S::Query(s,Request(),b).status==S::Status::Unavailable && !b.Called(3));}
    {auto s=Scene();Backend b;s.items[1].surfaces[0].complete=false;b.answers[1]=Hit(.2f);
        CHECK(S::Query(s,Request(),b).status==S::Status::Unavailable);
        b.answers[1]=Hit();CHECK(S::Query(s,Request(),b).status==S::Status::CompleteStatic);
        s.items[2].contentsKnown=false;CHECK(S::Query(s,Request(),b).status==S::Status::Unavailable);}
    {auto s=Scene();s.items[1].surfaces.push_back({true,"other",12,3,0});Backend b;b.answers[1]=Hit(.2f);
        CHECK(S::Query(s,Request(),b).status==S::Status::Unavailable);
        b.answers[1].surface=1;auto r=S::Query(s,Request(),b);CHECK(r.status==S::Status::CompleteStatic && r.trace.surfaceProps==12 && r.trace.surfaceFlags==3);}
    {auto s=Scene();auto q=Request();q.ray.start[2]=36;q.ray.offset[2]=-36;Backend b;
        auto r=S::Query(s,q,b);CHECK(r.status==S::Status::CompleteStatic && r.trace.start[2]==0 && r.trace.end[2]==0);
        CHECK(r.trace.start[0]==20 && r.trace.end[0]==-20 && r.trace.fraction==1 && !r.trace.entity);}
    {auto s=Scene();s.collision[1]={{100,200,300},{37,63,51}};Backend b;auto q=Request();
        auto r=S::Query(s,q,b);CHECK(r.status==S::Status::CompleteStatic && b.Called(3));CHECK(!std::memcmp(&b.lastRay,&q.ray,sizeof(q.ray)));
        auto at=std::find(b.calls.begin(),b.calls.end(),3u)-b.calls.begin();auto expected=G::Link(s.collision[0],s.collision[1]);
        CHECK(std::fabs(b.poses[at].origin.x-expected.origin.x)<1e-7);}
    {auto s=Scene();auto q=Request();Backend b;q.ray.axis=1;CHECK(S::Query(s,q,b).status==S::Status::Invalid);
        q=Request();q.world.domain=S::P::Domain::Server;CHECK(S::Query(s,q,b).status==S::Status::Unavailable);
        q=Request();q.mask=0x40000000;CHECK(S::Query(s,q,b).status==S::Status::Unavailable);
        q=Request();b.answers[1]=Hit(std::numeric_limits<float>::quiet_NaN());CHECK(S::Query(s,q,b).status==S::Status::Unavailable);}
    {auto s=Scene();Backend b;b.answers[1]=Hit(.8f);b.answers[1].trace.allsolid=b.answers[1].trace.startsolid=1;
        b.answers[2]=Hit(.1f);auto r=S::Query(s,Request(),b);
        CHECK(r.status==S::Status::CompleteStatic&&r.selected==1&&r.trace.allsolid&&r.trace.surfaceProps==4);
        auto q=Request();q.type=S::TraceType::FilterProps;b=Backend();b.invalidateFilter=true;
        CHECK(S::Query(s,q,b).status==S::Status::Stale&&!b.Called(2));}
    {for(auto kind:{S::Kind::Brush,S::Kind::Guide,S::Kind::Prop,S::Kind::Displacement})
        for(unsigned props:{0xffffu,0xfffeu}){auto s=Scene();s.items[1].kind=kind;
            if(kind==S::Kind::Guide)s.items[1].group=G::Tube;
            s.items[1].surfaces[0].props=std::uint16_t(props);Backend b;b.answers[1]=Hit(.2f);
            const auto r=S::Query(s,Request(),b);
            const bool allowed=props==0xffff&&(kind==S::Kind::Brush||kind==S::Kind::Guide);
            CHECK((r.status==S::Status::CompleteStatic)==allowed);
            if(allowed)CHECK(r.selected==1&&r.trace.surfaceProps==0xffff&&r.trace.contents==1&&r.trace.entity==Request().world.entity);}}
    {auto s=Scene();s.items[1].surfaces.push_back({true,"second-face",12,3,0});
        auto q=Request();q.ray.delta[0]=0;q.ray.swept=0;q.ray.start[2]=36;q.ray.offset[0]=-3;q.ray.offset[2]=-36;
        Backend b;b.answers[1]=Hit(0);b.answers[1].trace.startsolid=b.answers[1].trace.allsolid=1;
        const auto r=S::Query(s,q,b);CHECK(r.status==S::Status::CompleteStatic&&r.selected==1);
        CHECK(r.surfaceName=="**empty**"&&r.trace.surfaceProps==0&&r.trace.surfaceFlags==0&&r.trace.disp==0);
        CHECK(r.trace.startsolid&&r.trace.allsolid&&r.trace.fraction==0&&r.trace.left==1&&r.trace.contents==1&&r.trace.entity==q.world.entity);
        CHECK(r.trace.start[0]==17&&r.trace.end[0]==17&&r.trace.start[2]==0&&r.trace.end[2]==0);
        CHECK(r.trace.normal[0]==0&&r.trace.normal[1]==0&&r.trace.normal[2]==0&&r.trace.distance==0);
        auto bad=q;bad.ray.swept=1;CHECK(S::Query(s,bad,b).status==S::Status::Unavailable);
        bad=q;bad.ray.delta[0]=1;CHECK(S::Query(s,bad,b).status==S::Status::Unavailable);
        s.items[1].surfaces[0].complete=false;CHECK(S::Query(s,q,b).status==S::Status::Unavailable);
        s.items[1].surfaces[0].complete=true;b.answers[1].trace.allsolid=0;CHECK(S::Query(s,q,b).status==S::Status::Unavailable);
        b.answers[1].trace.allsolid=1;s.items[1].kind=S::Kind::Displacement;CHECK(S::Query(s,q,b).status==S::Status::Unavailable);}
    {auto s=Scene();s.items[1].kind=S::Kind::Displacement;s.items[1].surfaces[0].displacement=23;
        auto q=Request();q.ray.delta[0]=0;q.ray.swept=0;q.ray.isRay=0;q.ray.extents[0]=q.ray.extents[1]=q.ray.extents[2]=8;
        Backend b;b.answers[1]=Hit(0);b.answers[1].trace.startsolid=b.answers[1].trace.allsolid=1;
        const auto r=S::Query(s,q,b);
        CHECK(r.status==S::Status::CompleteStatic&&r.selected==1&&r.trace.startsolid&&r.trace.allsolid&&r.trace.fraction==0);
        CHECK(r.surfaceName=="**empty**"&&r.trace.left==0&&r.trace.disp==0&&r.trace.surfaceProps==0&&r.trace.normal[2]==0);
        CHECK(r.trace.contents==1&&r.trace.entity==q.world.entity);
        s.items[1].surfaces[0].props=0xffff;CHECK(S::Query(s,q,b).status==S::Status::Unavailable);}
    // A terminal world cannot be displaced by a prop. In particular, an
    // unreachable callback must not revoke a valid world contact.
    {auto s=Scene();auto q=Request();q.type=S::TraceType::FilterProps;
        Backend b;b.answers[1]=Hit(0);b.answers[1].trace.startsolid=b.answers[1].trace.allsolid=1;
        b.invalidateFilter=true;
        const auto r=S::Query(s,q,b);
        CHECK(b.filters.empty()&&!b.Called(2)&&b.current);
        CHECK(r.status==S::Status::CompleteStatic&&r.trace.allsolid&&r.selected==1&&r.trace.contents==1);}
    // Terminal prop stops both the rest of its group and the linked group.
    // A mere startsolid at fraction zero still permits the next overlap.
    {auto s=Scene();auto q=Request();q.type=S::TraceType::FilterProps;
        s.items[3]=Item(3,G::Remote,S::Kind::Prop,27,1,21);
        s.items.push_back(Item(4,G::World,S::Kind::Prop,18,1,20));
        for(bool terminal:{false,true})
        {
            Backend b;b.answers[2]=Hit(0);b.answers[2].trace.startsolid=1;b.answers[2].trace.allsolid=terminal;
            b.answers[3]=Hit(0);b.answers[3].trace.startsolid=b.answers[3].trace.allsolid=1;
            const auto r=S::Query(s,q,b);
            CHECK(r.status==S::Status::CompleteStatic&&r.trace.allsolid);
            CHECK(b.filters==(terminal?std::vector<unsigned>{15}:std::vector<unsigned>{15,18,27}));
            CHECK(b.Called(4)==!terminal&&b.Called(3)==!terminal);
            CHECK(r.selected==(terminal?2u:3u)&&r.trace.hitbox==(terminal?16u:28u));
        }}
    std::puts("PortalStaticQuery: 22 source/filter/overlap/coverage/full-hull groups passed");
}
