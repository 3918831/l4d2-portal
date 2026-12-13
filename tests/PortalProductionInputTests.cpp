#include "../src/Portal/PortalProductionInput.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>
#include <new>
#include <thread>
namespace L=PortalProductionInput;namespace P=PortalProductionSnapshot;
namespace S=PortalStaticQuery;namespace G=PortalGroupGeometry;
static L::Context Context()
{L::Context c;c.version={5,9};c.mapName="owned-input-fixture";c.thread=7;c.render[0]={{1,2,3},{10,20,30}};c.render[1]={{100,200,300},{-15,40,85}};return c;}
static P::Input Input(const L::Context& c)
{
    P::Input p;p.version=c.version;p.mapName=c.mapName;
    for(unsigned side=0;side<2;++side)
    {
        auto& s=p.sides[side];s.coverage={S::All,{{-1000,-1000,-1000},{1000,1000,1000}}};
        s.calibration.status=PortalGeometryCalibration::Status::Ready;s.calibration.render=c.render[side];
        s.calibration.collision=c.render[side];s.calibration.observation.evidence=PortalGeometryCalibration::Evidence::ApertureOutline;
        s.calibration.observation.outline=PortalApertureQuery::Rectangle(32,54);s.generated={true,"fixture-face",1,0,0};
        P::Prop prop;prop.index=side;prop.metadata={true,1,17,"fixture"};prop.world={G::Box({-1,-1,-1},{1,1,1})};s.props.push_back(prop);
    }
    return p;
}
static L::Lease Publish(L::Store& store,const L::Context& c)
{assert(store.Publish(store.Begin(c),Input(c)));auto lease=store.Acquire();assert(lease&&store.Current(lease,c));return lease;}
int main()
{
    const auto c=Context();
    {L::Store s;auto p=Input(c);const auto t=s.Begin(c);assert(!s.Acquire());assert(s.Publish(t,p));auto l=s.Acquire();
     p.sides[0].props[0].world[0].vertices[0].x=900;assert(l->sides[0].props[0].world[0].vertices[0].x!=900);
     s.Revoke();assert(!s.Current(l,c)&&!s.Acquire());assert(l->version.pair==9&&l->sides[0].props.size()==1);}
    {L::Store s;auto l=Publish(s,c);for(unsigned choice=0;choice<7;++choice){auto bad=c;
      if(choice==0)++bad.version.map;if(choice==1)++bad.version.pair;if(choice==2)bad.mapName="other";
      if(choice==3)++bad.thread;if(choice==4)bad.render[0].center.x+=1;if(choice==5)bad.render[1].angles.z+=1;
      if(choice==6)bad.render[1].center.z=std::numeric_limits<double>::quiet_NaN();assert(!s.Current(l,bad));}assert(s.Current(l,c));}
    {L::Store s;auto old=Publish(s,c);auto b=c;++b.version.pair;const auto pending=s.Begin(b);
     assert(!s.Current(old,c)&&!s.Acquire());const auto again=s.Begin(c);assert(!s.Publish(pending,Input(b)));
     assert(s.Publish(again,Input(c))&&!s.Current(old,c)&&s.Current(s.Acquire(),c));}
    {L::Store a,b;const auto t=a.Begin(c);b.Begin(c);assert(!b.Publish(t,Input(c))&&!b.Acquire());
     assert(a.Publish(t,Input(c)));const auto la=a.Acquire();const auto lb=Publish(b,c);assert(!b.Current(la,c)&&!a.Current(lb,c));}
    {L::Store s;const auto l=Publish(s,c);auto bad=c;bad.thread=0;auto t=s.Begin(bad);
     assert(!s.Current(l,c)&&!s.Acquire()&&!s.Publish(t,Input(c)));}
    {for(unsigned choice=0;choice<8;++choice){L::Store s;auto p=Input(c);const auto t=s.Begin(c);
      if(choice==0)++p.version.pair;if(choice==1)p.sides[1].coverage.completeKinds&=~S::Displacements;
      if(choice==2)p.sides[1].calibration.status=PortalGeometryCalibration::Status::Unmeasured;
      if(choice==3)p.sides[0].calibration.observation.evidence=PortalGeometryCalibration::Evidence::ModelBounds;
      if(choice==4)p.sides[0].calibration.render.center.x+=1;if(choice==5)p.sides[1].generated.complete=false;
      if(choice==6)p.mapName="wrong";if(choice==7)p.sides[0].calibration.observation.outline.count=0;
      assert(!s.Publish(t,p)&&!s.Acquire());}}
    {L::Store s;auto l=Publish(s,c);auto t=s.Begin(c);s.Poison();s.Revoke();assert(!s.Publish(t,Input(c))&&!s.Current(l,c));
     auto next=c;++next.version.map;assert(!s.Publish(s.Begin(next),Input(next))&&!s.Acquire());}
    {alignas(L::Store) unsigned char bytes[sizeof(L::Store)];auto* a=new(bytes)L::Store;auto old=Publish(*a,c);a->~Store();
     auto* b=new(bytes)L::Store;auto fresh=Publish(*b,c);assert(!b->Current(old,c)&&b->Current(fresh,c));b->~Store();assert(old->mapName==c.mapName);}
    {L::Store s;auto l=Publish(s,c);auto pending=s.Begin(c);std::thread worker([&]{s.Revoke();});worker.join();
     assert(!s.Publish(pending,Input(c))&&!s.Current(l,c));assert(l->sides[0].props[0].metadata.surfaceProps==17);}
    {L::Store s;const auto t=s.Begin(c);assert(s.Publish(t,Input(c)));auto l=s.Acquire();auto p=Input(c);p.sides[0].props.clear();
     assert(!s.Publish(t,p)&&s.Current(l,c)&&s.Acquire()->sides[0].props.size()==1);}
    {L::Store s;L::Ticket t;{std::string temporary(c.mapName);auto borrowed=c;borrowed.mapName=temporary;t=s.Begin(borrowed);temporary.assign(temporary.size(),'X');}
     assert(s.Publish(t,Input(c))&&s.Current(s.Acquire(),c));}
    {L::Store s;auto p=Input(c);p.sides[0].calibration.render.center.x=std::nextafter(c.render[0].center.x,0.);
     assert(s.Publish(s.Begin(c),p));p=Input(c);
     p.sides[0].calibration.render.center.x=std::nextafter(float(c.render[0].center.x),std::numeric_limits<float>::infinity());
     assert(!s.Publish(s.Begin(c),p));}
    puts("Production input publication: 12 groups passed.");
}
