#include "../src/Portal/PortalProductionJob.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>
namespace J=PortalProductionJob; namespace L=PortalProductionInput;
namespace P=PortalProductionSnapshot; namespace S=PortalStaticQuery;
static L::Context Context()
{L::Context c;c.version={7,3};c.thread=9;c.mapName="two-side-job";c.render[1].center={400,0,0};return c;}
static PortalSharedCalibration::Pair Pair(const L::Context& c)
{
    PortalSharedCalibration::Pair pair;pair.version=c.version;pair.mapName=c.mapName;
    for(unsigned side=0;side<2;++side){auto& s=pair.sides[side];s.status=PortalGeometryCalibration::Status::Ready;
        s.render=s.collision=c.render[side];s.observation.evidence=PortalGeometryCalibration::Evidence::ApertureOutline;
        s.observation.outline=PortalApertureQuery::Rectangle(32,54);}
    return pair;
}
static bool Collect(unsigned side,P::Side& value)
{
    assert(side<2);value.coverage={S::All,{{-1000,-1000,-1000},{1000,1000,1000}}};
    value.generated={true,"carrying-face",17,0,0};P::Prop p;p.index=side;
    p.metadata={true,1,17,"fixture"};p.world={PortalGroupGeometry::Box({-1,-1,-1},{1,1,1})};
    value.props.push_back(p);return true;
}
int main()
{
    const auto c=Context();const auto pair=Pair(c);auto current=[]{return true;};
    {J::Job j;unsigned calls=0;auto collect=[&](unsigned side,P::Side& v){assert(side==calls++);return Collect(side,v);};
     assert(j.Begin(c,pair));assert(!j.Acquire());assert(j.Step(collect,current)==J::State::Collecting&&calls==1&&!j.Acquire());
     assert(j.Step(collect,current)==J::State::Ready&&calls==2);const auto l=j.Acquire();assert(j.Current(l,c));
     assert(l->sides[0].props[0].index==0&&l->sides[1].props[0].index==1);
     for(unsigned i=0;i<20;++i)assert(j.Step(collect,current)==J::State::Ready);assert(calls==2);
     j.Revoke();assert(!j.Current(l,c)&&!j.Acquire()&&l->sides[1].props.size()==1);}
    {J::Job j;assert(j.Begin(c,pair));unsigned calls=0;
     auto collect=[&](unsigned side,P::Side& v){++calls;return side?false:Collect(side,v);};
     j.Step(collect,current);assert(j.Step(collect,current)==J::State::Failed&&!j.Acquire());
     j.Step(collect,current);assert(calls==2);assert(j.Begin(c,pair));j.Step(Collect,current);assert(j.Step(Collect,current)==J::State::Ready);}
    {J::Job j;assert(j.Begin(c,pair));unsigned calls=0;assert(j.Step([&](unsigned,P::Side&){++calls;return true;},[]{return false;})==J::State::Failed);
     assert(calls==0&&!j.Acquire());}
    {J::Job j;bool live=true;assert(j.Begin(c,pair));assert(j.Step([&](unsigned side,P::Side& v){live=false;return Collect(side,v);},[&]{return live;})==J::State::Failed);
     assert(!j.Acquire());}
    {J::Job j;assert(j.Begin(c,pair));j.Step(Collect,current);
     assert(j.Step([&](unsigned side,P::Side& v){j.Revoke();return Collect(side,v);},current)==J::State::Idle);assert(!j.Acquire());
     assert(j.Begin(c,pair));j.Step(Collect,current);assert(j.Step(Collect,current)==J::State::Ready);}
    {J::Job j;assert(j.Begin(c,pair));assert(j.Step([&](unsigned,P::Side&){j.Poison();return false;},current)==J::State::Poisoned);
     j.Revoke();assert(!j.Begin(c,pair)&&j.Phase()==J::State::Poisoned&&!j.Acquire());}
    {J::Job j;assert(j.Begin(c,pair));j.Step(Collect,current);assert(j.Step(Collect,current)==J::State::Ready);auto old=j.Acquire();
     auto bad=pair;bad.sides[1].status=PortalGeometryCalibration::Status::Unmeasured;assert(!j.Begin(c,bad)&&!j.Current(old,c)&&!j.Acquire());
     bad=pair;++bad.version.pair;assert(!j.Begin(c,bad));bad=pair;bad.mapName="other";assert(!j.Begin(c,bad));}
    {J::Job j;assert(j.Begin(c,pair));assert(j.Step([](unsigned,P::Side&)->bool{throw std::runtime_error("read");},current)==J::State::Failed);
     assert(!j.Acquire());assert(j.Begin(c,pair));assert(j.Step(Collect,[]()->bool{throw std::runtime_error("context");})==J::State::Failed);}
    {J::Job j;assert(j.Begin(c,pair));j.Step(Collect,current);
     assert(j.Step([](unsigned side,P::Side& v){Collect(side,v);v.coverage.completeKinds=0;return true;},current)==J::State::Failed&&!j.Acquire());}
    {J::Job j;assert(j.Begin(c,pair));unsigned nestedCalls=0;
     auto collect=[&](unsigned side,P::Side& v){assert(j.Step([&](unsigned,P::Side&){++nestedCalls;return true;},current)==J::State::Collecting);
        assert(!j.Begin(c,pair));return Collect(side,v);};
     assert(j.Step(collect,current)==J::State::Collecting&&nestedCalls==0);
     assert(j.Step(Collect,current)==J::State::Ready);}
    puts("PortalProductionJob: 10 behavior groups passed.");
}
