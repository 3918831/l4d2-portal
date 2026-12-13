#pragma once
#include "../../src/Portal/PortalProductionEnvironment.h"
#include <Windows.h>
#include <cassert>
#include <cstdio>
#include <deque>
#include <thread>
namespace V=PortalProductionEnvironment; namespace L=PortalProductionInput;
namespace P=PortalProductionSnapshot; namespace G=PortalGroupGeometry;
namespace N=PortalGroupNative; namespace S=PortalStaticQuery; namespace E=PortalLocalEnvironment;
namespace R=PortalParticipantQuery; namespace A=PortalParticipant; namespace C=PortalQueryConsumers;
struct Model {std::uint32_t table=0x12345678;bool alive=true;};
struct Native {std::deque<Model> models;unsigned built=0,destroyed=0,queries=0;bool fail=false;std::function<void()> during;std::function<void(S::Q::Trace&)> result;};
struct Poly {void* unused;const G::Vertex* v;const G::Line* l;const G::Ref* r;const G::Polygon* p;unsigned short nv,nl,nr,np;};
static void* __fastcall Create(void* self,void*,const Poly& p){assert(p.nv>=4&&p.np>=4);return self;}
static void* __fastcall Compile(void* self,void*,void**,int count)
{auto& n=*static_cast<Native*>(self);assert(count>0);n.models.push_back({});++n.built;return &n.models.back();}
static void __fastcall Destroy(void* self,void*,void* model)
{auto& n=*static_cast<Native*>(self);auto& m=*static_cast<Model*>(model);assert(m.alive);m.alive=false;++n.destroyed;}
static void __fastcall Trace(void* self,void*,const S::Q::Ray& ray,void* model,const S::Q::Vec&,const S::Q::Vec&,void* out)
{
    auto& n=*static_cast<Native*>(self);assert(static_cast<Model*>(model)->alive);++n.queries;
    if(n.fail)RaiseException(0xe0424245,0,0,nullptr);
    if(n.during)n.during();assert(static_cast<Model*>(model)->alive);
    auto& t=*static_cast<S::Q::Trace*>(out);t={};t.fraction=1;
    for(unsigned i=0;i<3;++i){t.start[i]=ray.start[i]+ray.offset[i];t.end[i]=t.start[i]+ray.delta[i];}
    if(n.result)n.result(t);
}
static N::Adapter Adapter(Native& n)
{N::Adapter a;a.api=&n;a.modelVtable=0x12345678;a.create=(void*)&Create;a.compile=(void*)&Compile;a.destroy=(void*)&Destroy;a.trace=(void*)&Trace;return a;}
struct Fixture
{
    Native native;V::Environment environment{Adapter(native)};L::Store store;L::Context context;L::Lease input;
    unsigned saves=0;V::Binding last;A::Gate gate;A::Key player{8,0x12345001,A::Domain::Client};A::Execution execution{1,55,0};
    Fixture()
    {
        context.version={8,12};context.thread=GetCurrentThreadId();context.mapName="entry-environment";context.render[1].center={400,0,0};Publish();
    }
    void Publish()
    {
        P::Input value;value.version=context.version;value.mapName=context.mapName;value.settings={.1,-.01,-.5,500,-.01,1.01,.1};
        for(unsigned side=0;side<2;++side){auto& s=value.sides[side];s.coverage={S::All,{{-1000,-1000,-1000},{1000,1000,1000}}};
            s.calibration.status=PortalGeometryCalibration::Status::Ready;s.calibration.render=s.calibration.collision=context.render[side];
            s.calibration.observation.evidence=PortalGeometryCalibration::Evidence::ApertureOutline;s.calibration.observation.outline=PortalApertureQuery::Rectangle(32,54);
            s.generated={true,"carrying-face",17,0,0};P::Prop p;p.index=side;p.metadata={true,1,17,"fixture"};
            p.world={G::Box({double(side)*400+30,-5,-5},{double(side)*400+40,5,5})};s.props.push_back(p);}
        assert(store.Publish(store.Begin(context),value));input=store.Acquire();
    }
    V::CurrentSource Live(){return [&](const L::Lease& l){return store.Current(l,context);};}
    V::Persist Save(){return [&](const V::Binding& binding,const E::Snapshot& models,const S::Scene& scene){
        ++saves;last=binding;assert(binding.source.map==context.version.map&&binding.source.pair==context.version.pair);
        assert(models.version.pair==binding.query.version.pair&&scene.version.pair==models.version.pair);
        assert(scene.collision[0].center.x==400.*binding.query.entrySide);
        for(const auto& item:scene.items)if(item.group==G::Remote)assert(item.querySpace);return true;};}
    void Select(unsigned side=0){assert(environment.Select(input,side,Live(),Save())==E::Status::Ok);assert(environment.Current(environment.Bound().query,Live()));}
    R::Call Call()
    {
        const auto b=environment.Bound().query;assert(gate.Bind(b));R::Call c;c.player=player;c.execution=execution;
        c.kind=R::Kind::PlayerBBox;c.entrySide=b.entrySide;c.request.version={b.version.map,b.version.pair};
        c.request.domain=player.domain;c.request.world={player.domain,8,1234};c.request.mask=1;
        C::Sweep sweep{{4,0,0},{-4,0,0},{-1,-1,-1},{1,1,1}};assert(C::MakeRay(sweep,c.request.ray));return c;
    }
};
