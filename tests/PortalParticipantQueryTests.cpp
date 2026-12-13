#define NOMINMAX
#include <Windows.h>
#include "../src/Portal/PortalParticipantQuery.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <stdexcept>
#include <thread>
#include <vector>

namespace P=PortalParticipant; namespace R=PortalParticipantQuery; namespace O=PortalStaticQueryOwner;
namespace E=PortalLocalEnvironment; namespace G=PortalGroupGeometry; namespace N=PortalGroupNative;
namespace S=PortalStaticQuery; namespace C=PortalQueryConsumers; namespace Q=PortalQueryComparisonPolicy;
#define CHECK(value) do { if (!(value)) { std::fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#value); std::exit(1); } } while(0)
struct Model { std::uintptr_t table=0x12345678; unsigned index=0; bool alive=true; };
struct Native
{
    std::deque<Model> models;
    std::vector<Q::Ray> rays;
    unsigned destroys=0;
    bool fail=false;
    std::function<void()> onQuery;
};
struct Poly { void* unused; const G::Vertex* vertices; const G::Line* lines; const G::Ref* refs;
    const G::Polygon* polygons; unsigned short nv,nl,nr,np; };
static void* __fastcall Create(void* self,void*,const Poly& p){CHECK(p.nv==8&&p.np==6);return self;}
static void* __fastcall Compile(void* self,void*,void** convexes,int count)
{
    auto& n=*static_cast<Native*>(self);CHECK(count==1&&convexes[0]==self);
    const auto index=static_cast<unsigned>(n.models.size());n.models.push_back({0x12345678,index,true});return &n.models.back();
}
static void __fastcall Destroy(void* self,void*,void* model)
{auto& n=*static_cast<Native*>(self);auto& m=*static_cast<Model*>(model);CHECK(m.alive);m.alive=false;++n.destroys;}
static void __fastcall Trace(void* self,void*,const Q::Ray& ray,void* model,const Q::Vec&,const Q::Vec&,void* output)
{
    auto& n=*static_cast<Native*>(self);auto& m=*static_cast<Model*>(model);CHECK(m.alive);n.rays.push_back(ray);
    if(n.fail)RaiseException(0xe0424245,0,0,nullptr);
    if(n.onQuery)n.onQuery();CHECK(m.alive); // retirement waits for the native call to unwind
    auto& t=*static_cast<Q::Trace*>(output);t={};t.fraction=m.index==0?.5f:(m.index==1?.75f:.25f);
    t.contents=1;t.normal[2]=1;
    if(!ray.swept){t.fraction=0;t.startsolid=t.allsolid=1;}
    for(unsigned i=0;i<3;++i){t.start[i]=ray.start[i]+ray.offset[i];t.end[i]=t.start[i]+ray.delta[i]*t.fraction;}
}
static N::Adapter Adapter(Native& n)
{
    N::Adapter a;a.api=&n;a.modelVtable=0x12345678;a.create=reinterpret_cast<void*>(&Create);
    a.compile=reinterpret_cast<void*>(&Compile);a.destroy=reinterpret_cast<void*>(&Destroy);a.trace=reinterpret_cast<void*>(&Trace);return a;
}
struct Fixture
{
    Native native;
    O::Owner owner{Adapter(native)};
    P::Gate gate;
    P::Key key{7,0x12001,S::P::Domain::Client};
    P::Execution execution{10,500,0};
    P::Binding binding{{7,3},0};
    C::Sweep sweep{{4,0,0},{-4,0,0},{-.5f,-2,0},{1,2,3}};
    R::Call call;
    explicit Fixture(bool publish=true,unsigned side=0)
    {
        E::Snapshot input;input.version={7,3};input.mapName="participant-query-fixture";input.calibrated=true;
        input.completeKinds={E::AllStatic,E::AllStatic};input.models.resize(3);
        input.aperture={PortalApertureQuery::Rectangle(100,100),PortalApertureQuery::Rectangle(100,100)};
        input.render[1].center=input.collision[1].center={100,0,0};
        for(auto& model:input.models)model.pieces={G::Box({-1,-1,-1},{1,1,1})};
        S::Scene scene;scene.version={7,3};scene.calibrated=true;scene.collision=input.collision;scene.aperture=input.aperture;
        for(auto& c:scene.coverage)c={S::All,{{-1000,-1000,-1000},{1000,1000,1000}}};
        S::Item hole;hole.model=0;hole.group=G::Hole;hole.kind=S::Kind::Guide;
        S::Item local;local.model=1;local.group=G::World;local.kind=S::Kind::Prop;local.sourceIndex=10;
        local.contentsKnown=true;local.contents=1;local.surfaces={{true,"local",17,0,0}};
        auto remote=local;remote.model=2;remote.group=G::Remote;remote.sourceIndex=21;remote.surfaces={{true,"remote",23,0,0}};
        scene.items={hole,local,remote};CHECK(owner.Prepare(input,scene,[](const E::Snapshot&,const S::Scene&){return true;})==E::Status::Ok);
        CHECK(!owner.Current({7,3}));if(publish)CHECK(owner.Publish({7,3})==E::Status::Ok);
        binding.entrySide=side;CHECK(gate.Bind(binding));call.player=key;call.execution=execution;call.kind=R::Kind::PlayerBBox;call.entrySide=side;
        call.request.version={7,3};call.request.domain=key.domain;call.request.world={key.domain,7,1234};
        call.request.type=S::TraceType::FilterProps;call.request.mask=3;CHECK(C::MakeRay(sweep,call.request.ray));
    }
    O::Callbacks Allow(){O::Callbacks c;c.prop=[](const S::Item&,Q::Word){return S::Filter::Allow;};return c;}
};
static void QualifiedSweep()
{
    for(unsigned side=0;side<2;++side)
    {
        Fixture f(true,side);P::CommandScope scope(f.gate,f.key,f.execution);std::vector<Q::Word> masks;
        O::Callbacks callbacks;callbacks.prop=[&](const S::Item&,Q::Word mask){masks.push_back(mask);return S::Filter::Allow;};
        auto r=R::Static(f.gate,scope.Get(),f.call,f.owner,callbacks);
        CHECK(r.status==S::Status::CompleteStatic&&r.remoteRelevant&&r.trace.fraction==.25f);
        CHECK(r.trace.entity==1234&&r.trace.hitbox==22&&r.trace.surfaceProps==23&&r.surfaceName=="**studio**");
        CHECK(f.native.rays.size()==3&&masks==std::vector<Q::Word>({3,3}));
        for(const auto& ray:f.native.rays)CHECK(std::memcmp(&ray,&f.call.request.ray,sizeof(ray))==0);
    }
}
static void OrdinaryUnmatched()
{
    Fixture f;P::CommandScope scope(f.gate,f.key,f.execution);
    for(unsigned fault=0;fault<12;++fault)
    {
        auto c=f.call;
        switch(fault)
        {
        case 0:++c.player.entityHandle;break;case 1:c.player.entityHandle+=0x10000;break;
        case 2:c.player.domain=S::P::Domain::Server;break;case 3:++c.execution.invocation;break;
        case 4:++c.request.version.pair;break;case 5:c.entrySide^=1;break;case 6:c.kind=R::Kind::Unknown;break;
        case 7:c.kind=R::Kind::TraceEntity;break;case 8:c.request.world.domain=S::P::Domain::Server;break;
        case 9:++c.request.world.map;break;case 10:c.request.domain=S::P::Domain::Server;break;
        case 11:c.request.world.entity=0;break;
        }
        CHECK(R::Static(f.gate,scope.Get(),c,f.owner,f.Allow()).status!=S::Status::CompleteStatic);
    }
    CHECK(f.native.rays.empty());
}
static void GroundEarlySupport()
{
    Fixture f;P::CommandScope scope(f.gate,f.key,f.execution);f.call.kind=R::Kind::Ground;
    C::GroundInput input;input.sweep=f.sweep;input.mask=3;input.restore=1;input.initial.fraction=.9f;input.initial.end[2]=123;
    auto r=R::Ground(f.gate,scope.Get(),f.call,f.owner,f.Allow(),input);
    CHECK(r.status==C::Status::CompleteValue&&r.calls==1&&f.native.rays.size()==3);
    CHECK(r.query.trace.normal[2]==1&&r.query.trace.fraction==.9f&&r.query.trace.end[2]==123&&r.query.trace.surfaceProps==23);
    auto quadrant=f.sweep;quadrant.maxs.x=0;quadrant.maxs.y=0;Q::Ray expected;CHECK(C::MakeRay(quadrant,expected));
    for(const auto& ray:f.native.rays)CHECK(std::memcmp(&ray,&expected,sizeof(ray))==0);
}
static void PositionTwoMasksZeroHandle()
{
    Fixture f;P::CommandScope scope(f.gate,f.key,f.execution);f.call.kind=R::Kind::Position;
    auto sweep=f.sweep;sweep.start=sweep.end={0,0,0};unsigned masks=0,handles=0;
    auto r=R::Position(f.gate,scope.Get(),f.call,f.owner,f.Allow(),sweep,
        [&](Q::Word& mask){mask=++masks==1?3:1;return true;},
        [&](Q::Word entity,Q::Word& handle){CHECK(entity==1234);++handles;handle=0;return true;});
    CHECK(r.status==C::Status::CompleteValue&&r.handle==0&&masks==2&&handles==1&&r.calls==1);
    CHECK(r.query.trace.startsolid&&r.query.trace.allsolid&&r.query.trace.entity==1234);
}
static void CallbackRevoke()
{
    for(unsigned mode=0;mode<5;++mode)
    {
        Fixture f;P::CommandScope scope(f.gate,f.key,f.execution);f.call.kind=R::Kind::Position;
        auto sweep=f.sweep;sweep.start=sweep.end={0,0,0};unsigned masks=0,handles=0;
        auto cb=f.Allow();cb.prop=[&](const S::Item&,Q::Word){if(mode==0)f.gate.Revoke();return S::Filter::Allow;};
        auto r=R::Position(f.gate,scope.Get(),f.call,f.owner,cb,sweep,
            [&](Q::Word& mask){mask=1;++masks;if((mode==1&&masks==2)||(mode==3&&masks==1))f.gate.Revoke();return true;},
            [&](Q::Word,Q::Word& handle){++handles;handle=0;if(mode==2)f.gate.Revoke();if(mode==4)CHECK(f.owner.Retire()==E::Status::Ok);return true;});
        CHECK(r.status==C::Status::Unavailable&&r.query.status!=S::Status::CompleteStatic&&r.handle==UINT32_MAX);
        if(mode==0)CHECK(f.native.rays.size()==1);
        if(mode==1||mode==3)CHECK(handles==0);
        if(mode==3)CHECK(f.native.rays.empty());
        if(mode==4)CHECK(!f.owner.Current({7,3})&&f.native.destroys==3);
    }
}
static void OwnerRetireDuringQuery()
{
    Fixture f;P::CommandScope scope(f.gate,f.key,f.execution);
    f.native.onQuery=[&]{CHECK(f.owner.Retire()==E::Status::Pending&&f.native.destroys==0);};
    CHECK(R::Static(f.gate,scope.Get(),f.call,f.owner,f.Allow()).status!=S::Status::CompleteStatic);
    CHECK(f.native.rays.size()==1&&f.native.destroys==3&&!f.owner.Current({7,3}));
    CHECK(f.owner.Retire()==E::Status::Ok&&f.native.destroys==3);
}
static void ExpiredTicketAndReadiness()
{
    Fixture f(false);P::Ticket expired;
    {P::CommandScope scope(f.gate,f.key,f.execution);expired=scope.Get();
     CHECK(R::Static(f.gate,expired,f.call,f.owner,f.Allow()).status!=S::Status::CompleteStatic);}
    CHECK(f.owner.Publish({7,3})==E::Status::Ok&&f.owner.Current({7,3}));
    CHECK(R::Static(f.gate,expired,f.call,f.owner,f.Allow()).status!=S::Status::CompleteStatic&&f.native.rays.empty());
    P::CommandScope scope(f.gate,f.key,f.execution);
    std::thread foreign([&]{CHECK(!f.owner.Current({7,3}));CHECK(R::Static(f.gate,scope.Get(),f.call,f.owner,f.Allow()).status!=S::Status::CompleteStatic);});
    foreign.join();CHECK(f.native.rays.empty());
}
static void RevokedInsideNativeAndFilterException()
{
    Fixture f;P::CommandScope scope(f.gate,f.key,f.execution);
    f.native.onQuery=[&]{f.gate.Revoke();};
    CHECK(R::Static(f.gate,scope.Get(),f.call,f.owner,f.Allow()).status!=S::Status::CompleteStatic&&f.native.rays.size()==1);
    CHECK(f.gate.Bind(f.binding));P::CommandScope next(f.gate,f.key,f.execution);f.native.onQuery={};
    auto callbacks=f.Allow();callbacks.prop=[](const S::Item&,Q::Word)->S::Filter{throw std::runtime_error("filter");};
    CHECK(R::Static(f.gate,next.Get(),f.call,f.owner,callbacks).status!=S::Status::CompleteStatic);
    CHECK(f.owner.Current({7,3}));
}
static void PoisonRemainsBlocked()
{
    Fixture f;P::CommandScope scope(f.gate,f.key,f.execution);f.native.fail=true;
    CHECK(R::Static(f.gate,scope.Get(),f.call,f.owner,f.Allow()).status!=S::Status::CompleteStatic);
    CHECK(!f.owner.Current({7,3})&&f.owner.CurrentPhase()==E::Phase::Poisoned);
    CHECK(R::Static(f.gate,scope.Get(),f.call,f.owner,f.Allow()).status!=S::Status::CompleteStatic);
    CHECK(f.native.rays.size()==1&&f.native.destroys==0);
}
int main()
{
    QualifiedSweep();OrdinaryUnmatched();GroundEarlySupport();PositionTwoMasksZeroHandle();CallbackRevoke();
    OwnerRetireDuringQuery();ExpiredTicketAndReadiness();RevokedInsideNativeAndFilterException();PoisonRemainsBlocked();
    std::puts("PortalParticipantQuery: 9 identity/query/consumer/lifetime groups passed.");
}
