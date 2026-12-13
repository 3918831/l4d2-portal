#include "fixtures/PortalEntityRayFixture.h"
#include "../src/Portal/PortalQueryConsumers.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>

namespace H=HostEntityTest;
namespace C=PortalQueryConsumers;
namespace D=PortalDynamicQuery;
namespace S=D::S;
namespace Q=D::Q;
using Word=Q::Word;

namespace
{
    constexpr Word world=7,actor=11;
    // Vary one contact at a time with the world clear. Overlaps include
    // branch probes, not an assertion that every shape returns every tuple.
    Q::Trace Contact(const Q::Ray& ray,unsigned mode,bool prop)
    {
        Q::Trace t;
        constexpr float tie=.25f;
        switch(mode)
        {
        case 0:break;
        case 1:t.fraction=0;break;
        case 2:t.fraction=std::nextafter(tie,0.f);break;
        case 3:t.fraction=tie;break;
        case 4:t.fraction=std::nextafter(tie,1.f);break;
        case 5:t.fraction=.5f;break;
        case 6:t.startsolid=1;t.left=.5f;t.fraction=0;break;
        case 7:t.startsolid=1;t.left=.25f;break;
        case 8:t.startsolid=t.allsolid=1;t.fraction=0;break;
        default:assert(false);
        }
        if(mode)
        {
            t.entity=prop?world:actor;t.contents=1;
            t.hitbox=prop?4:0;t.surfaceProps=prop?17:21;
            if(!t.startsolid)t.normal[prop?2:0]=prop?1.f:-1.f;
        }
        for(unsigned i=0;i<3;++i)
        {
            const float origin=ray.start[i]+ray.offset[i];
            t.start[i]=origin+t.left*ray.delta[i];t.end[i]=origin+t.fraction*ray.delta[i];
        }
        return t;
    }
    struct Scene final:S::Backend,D::Backend
    {
        unsigned prop=0,dynamic=0,secondProp=0;
        S::Scene scene;
        S::Request request;
        Scene()
        {
            scene.version=request.version={9,2};scene.calibrated=true;
            for(unsigned i=0;i<2;++i)
            {
                scene.aperture[i]=PortalApertureQuery::Rectangle(32,54);
                scene.coverage[i]={S::All,{{-512,-512,-512},{512,512,512}}};
            }
            S::Item hole;hole.kind=S::Kind::Guide;hole.group=D::G::Hole;hole.model=0;
            S::Item item;item.kind=S::Kind::Prop;item.sourceIndex=3;item.model=1;
            item.contentsKnown=true;item.contents=1;item.surfaces.push_back({true,"floor",17,0,0});
            scene.items={hole,item};
            request.domain=S::P::Domain::Server;request.world={request.domain,9,world};request.mask=1;
            assert(C::MakeRay({{0,0,0},{8,0,0},{-16,-16,0},{16,16,72}},request.ray));
        }
        bool Current(S::Version v)const override{return v.map==9&&v.pair==2;}
        bool Current(const D::Entity& e)const override{return e.token==actor;}
        S::Result Static(const S::Request& r)override{return S::Query(scene,r,*this);}
        S::Filter FilterProp(const S::Item&,Word)override{assert(false);return S::Filter::Unavailable;}
        bool Trace(const S::Item& item,const Q::Ray& ray,const D::G::Pose&,S::Hit& hit)override
        {
            if(item.kind==S::Kind::Prop&&item.sourceIndex==6)
                hit.trace=Contact(ray,secondProp,false);
            else hit.trace=Contact(ray,item.kind==S::Kind::Prop?prop:0,true);
            return true;
        }
        D::Enumeration Enumerate(unsigned side,S::P::Domain d,const PortalStaticGeometry::Box&,const D::Visitor& f)override
        {
            assert(!side&&d==request.domain);
            return f({{9,0x95002,d},actor})?D::Enumeration::Complete:D::Enumeration::Stopped;
        }
        S::Filter Filter(const D::Entity&,Word mask)override{assert(mask==1);return S::Filter::Allow;}
        bool Clip(const D::Entity&,const Q::Ray& ray,Word,const D::G::Pose&,D::Hit& hit)override
        {
            hit.trace=Contact(ray,dynamic,false);if(dynamic)hit.surfaceName="wall";return true;
        }
    };
    // Branch predicates on the selected trace only. No attempt to run the
    // rest of movement, HandleCustomCollision, ground recovery or physics.
    enum Branch:unsigned
    {
        Quadrants=1,Stay=2,Raise=4,Custom=8,FullStop=16,Touch=32,ForwardSlide=64
    };
    unsigned Branches(const Q::Trace& t)
    {
        unsigned flags=0;
        constexpr float minimum=.7f;
        if(!t.entity||t.normal[2]<minimum)flags|=Quadrants;
        if(t.fraction>0&&t.fraction<1&&!t.startsolid&&t.normal[2]>=minimum)flags|=Stay;
        if(t.fraction>0&&!t.startsolid)flags|=Raise;
        if(!t.startsolid&&t.fraction<1)flags|=Custom;
        if(t.allsolid)flags|=FullStop;
        else if(t.fraction<1)flags|=Touch;
        // Horizontal delta with a unit floor or a wall perpendicular to X.
        if(!t.startsolid&&t.fraction<1)
        {
            const float remaining=8*(1-t.fraction);
            if(remaining-(t.normal[0]*remaining)*t.normal[0]>0)flags|=ForwardSlide;
        }
        return flags;
    }
    void Matrix()
    {
        Scene s;D::Context context;context.version=s.scene.version;
        unsigned different=0,effect=0,portal=0;
        for(s.prop=0;s.prop<9;++s.prop)for(s.dynamic=0;s.dynamic<9;++s.dynamic)
        {
            const auto& ray=s.request.ray;
            const auto clear=Contact(ray,0,false),p=Contact(ray,s.prop,true),d=Contact(ray,s.dynamic,false);
            auto ordered=[&](H::Route route,bool propFirst){
                auto stage=H::Begin(route,S::TraceType::Everything,ray,clear);
                assert(stage.visit&&stage.worldScale==1);
                stage.Consider(propFirst?p:d);
                stage.Consider(propFirst?d:p);
                return stage.Finish();
            };
            const auto list=ordered(H::Route::List,true),reverse=ordered(H::Route::Ray,false);
            const auto actual=D::Query(context,s.request,s);
            assert(actual.status==D::Status::CompleteValue);
            const auto& t=actual.trace;
            assert(t.entity==list.entity&&t.fraction==list.fraction&&t.contents==list.contents);
            assert(t.startsolid==list.startsolid&&t.allsolid==list.allsolid&&t.left==0);
            assert(t.hitbox==list.hitbox&&t.surfaceProps==list.surfaceProps);
            assert(!std::memcmp(t.normal,list.normal,sizeof(t.normal)));
            assert(!std::memcmp(t.start,list.start,sizeof(t.start))&&!std::memcmp(t.end,list.end,sizeof(t.end)));
            assert(actual.clips==(s.prop==8?0u:1u));
            assert(actual.source==(t.entity==actor?D::Source::Dynamic:t.entity?D::Source::Static:D::Source::None));
            // Reference Portal compares ordinary dynamic entities first,
            // then clipped props. Both passes use strict fraction only.
            auto strict=clear;
            if(d.fraction<strict.fraction)strict=d;
            if(p.fraction<strict.fraction)strict=p;
            different+=list.entity!=reverse.entity;effect+=Branches(list)!=Branches(reverse);
            portal+=list.entity!=strict.entity;
            if(s.prop==3&&s.dynamic==3)
            {
                assert(list.entity==world&&reverse.entity==actor&&strict.entity==actor);
                assert((Branches(list)&(Stay|ForwardSlide))==(Stay|ForwardSlide));
                assert((Branches(reverse)&(Stay|ForwardSlide))==0&&(Branches(reverse)&Quadrants));
            }
            if(s.prop==8&&s.dynamic==8)assert(list.entity==world&&reverse.entity==actor);
            if(s.prop==3&&s.dynamic==7)assert(t.entity==actor&&t.startsolid&&t.fraction==1);
            std::printf("order,%u,%u,%u,%u,%u,%u,%u,%u\n",s.prop,s.dynamic,
                list.entity,reverse.entity,strict.entity,Branches(list),Branches(reverse),Branches(strict));
        }
        std::printf("Movement order: 81 pairs, reverse owners=%u branches=%u strict owners=%u\n",different,effect,portal);
    }

    // Two local props can reach the first visited voxel in reverse insertion
    // order. Both report world, so compare hitbox, surface and plane too.
    void PropOrder()
    {
        for(unsigned mode:{2u,3u,6u,8u})
        {
            Scene s;D::Context context;context.version=s.scene.version;
            s.prop=mode==2?3:mode;s.secondProp=mode;
            auto wall=s.scene.items[1];wall.model=2;wall.sourceIndex=6;wall.surfaces[0].props=21;
            s.scene.items.push_back(wall);
            for(bool reversed:{false,true})
            {
                if(reversed)std::swap(s.scene.items[1],s.scene.items[2]);
                const auto r=D::Query(context,s.request,s);
                const bool pickWall=mode==2||(mode==6?!reversed:reversed);
                assert(r.status==D::Status::CompleteValue&&r.source==D::Source::Static&&r.trace.entity==world);
                assert(r.trace.hitbox==(pickWall?7u:4u)&&r.trace.surfaceProps==(pickWall?21:17));
                assert(s.scene.items.at(r.staticItem).sourceIndex+1==r.trace.hitbox);
                if(mode<6)assert(r.trace.normal[2]==(pickWall?0.f:1.f));
                assert(r.trace.startsolid==(mode>=6)&&r.trace.allsolid==(mode==8));
                std::printf("props,%u,%d,%u,%u,%u\n",mode,reversed,r.trace.hitbox,r.trace.surfaceProps,Branches(r.trace));
            }
        }
    }

    // Optional offline archive. Only normalized values are read. The original
    // surface address has been removed, and the original ray stays intact.
    template<class T> void Read(std::ifstream& in,T& value)
    {
        in.read(reinterpret_cast<char*>(&value),sizeof(value));assert(in);
    }
    void Replay(const char* file)
    {
        std::ifstream in(file,std::ios::binary);assert(in);
        Word count=0;Read(in,count);assert(count==24);
        unsigned total=0,grounds=0,positions=0,rawDifferences=0;
        for(unsigned i=0;i<count;++i)
        {
            Word entry,seq,domain,kind,map,pair;
            Read(in,entry);Read(in,seq);Read(in,domain);Read(in,kind);Read(in,map);Read(in,pair);
            assert((kind==15||kind==14)&&(domain==1||domain==2));
            C::GroundInput input;Word masks[2]{},handle=UINT32_MAX;
            if(kind==15)
            {
                static_assert(sizeof(input.sweep)==48);
                Read(in,input.sweep);Read(in,input.mask);Read(in,input.minNormalZ);
                Read(in,input.restore);Read(in,input.initial);
            }
            else
            {
                Read(in,input.sweep.start);Read(in,masks);Read(in,handle);
                input.sweep.end=input.sweep.start;
            }
            Q::Trace expected;Read(in,expected);
            C::DynamicContext c;c.pair=pair;c.worldHandle=0;
            c.world={domain==1?S::P::Domain::Server:S::P::Domain::Client,map,world};
            c.current=[](){return true;};
            C::DynamicSample samples[4];
            for(unsigned j=0;j<(kind==15?4u:1u);++j)
            {
                auto& s=samples[j];auto& r=s.request;
                r.domain=c.world.domain;r.world=c.world;r.version={map,pair};
                Read(in,r.ray);Read(in,r.mask);Read(in,s.query.trace);
                assert(!s.query.trace.entity&&!s.query.trace.surface&&s.query.trace.fraction==1);
                s.query.status=D::Status::CompleteValue;
            }
            if(kind==14)
            {
                const auto& r=samples[0].request.ray;
                input.sweep.mins={-r.offset[0]-r.extents[0],-r.offset[1]-r.extents[1],-r.offset[2]-r.extents[2]};
                input.sweep.maxs={-r.offset[0]+r.extents[0],-r.offset[1]+r.extents[1],-r.offset[2]+r.extents[2]};
            }
            unsigned calls=0,reads=0;
            c.query=[&](const Q::Ray& ray,Word mask){
                assert(calls<(kind==15?4u:1u));
                const auto& s=samples[calls++];assert(s.request.mask==mask);
                rawDifferences+=std::memcmp(&ray,&s.request.ray,sizeof(ray))!=0;
                return s;
            };
            const auto value=kind==15?C::DynamicGround(input,c):C::DynamicPosition(input.sweep,c,
                [&](Word& m){assert(reads<2);m=masks[reads++];return true;});
            assert(value.status==C::Status::CompleteValue&&value.calls==calls&&value.handle==handle);
            assert(!std::memcmp(&value.trace,&expected,sizeof(expected)));
            if(kind==15){assert(!reads&&calls==4);++grounds;}
            else {assert(reads==2&&calls==1);++positions;}
            total+=calls;
            std::printf("outer,%u,%u,%u,%u,%u\n",entry,seq,domain,kind,calls);
        }
        assert(in.peek()==std::ifstream::traits_type::eof());
        assert(grounds==10&&positions==14&&total==54);
        std::printf("Capture: %u Ground, %u Position, %u inner, raw differences=%u\n",grounds,positions,total,rawDifferences);
    }
}
int main(int argc,char** argv)
{
    assert(argc==1||argc==2);
    Matrix();
    PropOrder();
    if(argc==2)Replay(argv[1]);
    return 0;
}
