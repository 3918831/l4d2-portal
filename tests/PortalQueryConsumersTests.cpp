#include "../src/Portal/PortalQueryConsumers.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
namespace C=PortalQueryConsumers;namespace S=PortalStaticQuery;namespace Q=PortalQueryComparisonPolicy;
static C::Sweep Sweep(){return {{10,20,30},{10,20,20},{-16,-16,0},{16,16,72}};}
static S::Result Hit(float normal=1,Q::Word entity=7)
{S::Result r;r.status=S::Status::CompleteStatic;r.trace.fraction=.25f;r.trace.normal[2]=normal;r.trace.entity=entity;
 r.trace.contents=1;r.trace.end[2]=22;r.trace.surfaceProps=17;r.surfaceName="**studio**";return r;}
struct Queries
{
    bool current=true;std::vector<S::Result> answers;std::vector<Q::Ray> rays;std::vector<Q::Word> masks;
    C::Context Context(){return {[&](const Q::Ray& ray,Q::Word mask){rays.push_back(ray);masks.push_back(mask);return answers.at(rays.size()-1);},[&]{return current;}};}
};
static C::DynamicSample Sample(const Q::Ray& ray,Q::Word mask,const PortalDynamicQuery::Result& result)
{
    S::Request r;r.version={51,32};r.domain=S::P::Domain::Server;
    r.world={r.domain,51,19};r.mask=mask;r.ray=ray;
    return {r,result};
}
static C::DynamicContext Dynamic(C::DynamicResult& staging,bool& active)
{
    C::DynamicContext c;
    c.world={S::P::Domain::Server,51,19};c.worldHandle=0x3000;c.pair=32;
    c.current=[&active]{return active;};
    c.query=[&staging](const Q::Ray& r,Q::Word m){return Sample(r,m,staging.query);};
    c.resolve=[](Q::Word e,Q::Word& h){h=e==19?0x3000:0x12345002;return true;};
    return c;
}
static unsigned DynamicValues()
{
    namespace D=PortalDynamicQuery;
    unsigned cases=0;
    bool active=true;
    C::DynamicResult staging;
    auto& answer=staging.query;
    answer.status=D::Status::CompleteValue;
    answer.source=D::Source::Dynamic;answer.side=1;answer.remoteRelevant=true;
    answer.entity={51,0x12345002,S::P::Domain::Server};
    answer.trace=Hit(1,7).trace;answer.surfaceName="standing";
    auto in=C::GroundInput{};in.sweep=Sweep();in.mask=0x8000400b;
    in.restore=0x101;in.initial.fraction=.875f;in.initial.end[2]=100;
    auto same=Sweep();same.end=same.start;
    auto mask=[](Q::Word& m){m=1;return true;};
    auto c=Dynamic(staging,active);
    {
        const auto result=C::DynamicGround(in,c);
        assert(result.status==C::Status::CompleteValue&&result.calls==1&&result.trace.entity==7);
        assert(result.trace.fraction==.875f&&result.trace.end[2]==100&&result.trace.surfaceProps==17);
        assert(result.query.trace.fraction==.25f&&result.query.trace.end[2]==22);
        assert(result.query.entity.handle==0x12345002&&result.query.side==1&&result.query.surfaceName=="standing");
        ++cases;
    }
    {
        // Input and restore values must remain those of the original request
        // even if a callback edits the caller's outer scratch values.
        auto copy=in;unsigned visits=0;
        auto ctx=c;
        ctx.query=[&](const Q::Ray& ray,Q::Word m){
            assert(m==in.mask&&ray.delta[2]==-10&&ray.extents[0]==8&&ray.extents[1]==8);
            ++visits;copy.restore=0;copy.initial.end[2]=-99;copy.sweep.end.z=400;copy.mask=1;
            auto hit=answer;
            hit.trace.normal[2]=visits==3?.7f:0.f;
            hit.trace.entity=7;
            return Sample(ray,m,hit);
        };
        auto r=C::DynamicGround(copy,ctx);
        assert(r.status==C::Status::CompleteValue&&visits==4&&r.calls==4);
        assert(r.trace.normal[2]==0&&r.trace.end[2]==100&&r.query.trace.end[2]==22);
        ++cases;
    }
    {
        unsigned reads=0;
        auto ctx=c;
        ctx.query=[&](const Q::Ray& ray,Q::Word m){
            assert(!ray.swept&&m==3&&reads==1);++reads;return Sample(ray,m,answer);};
        ctx.resolve=[&](Q::Word entity,Q::Word& h){
            assert(entity==7&&reads==3);++reads;h=answer.entity.handle;return true;};
        auto result=C::DynamicPosition(same,ctx,[&](Q::Word& m){m=reads==0?3:1;++reads;return true;});
        assert(result.status==C::Status::CompleteValue&&!result.trace.startsolid&&reads==4);
        assert(result.handle==0x12345002&&result.query.trace.entity==7);
        ++cases;
    }
    {
        auto ctx=c;unsigned masks=0;
        ctx.resolve=[](Q::Word,Q::Word&){assert(false);return false;};
        auto r=C::DynamicPosition(same,ctx,[&](Q::Word& m){m=++masks==1?1:2;return true;});
        assert(r.status==C::Status::CompleteValue&&r.handle==UINT32_MAX&&masks==2);
        ++cases;
    }
    for(unsigned i=0;i<15;++i)
    {
        active=true;auto ctx=c;auto original=answer;
        switch(i)
        {
        case 0:answer.status=D::Status::Stale;break;
        case 1:++answer.entity.map;break;
        case 2:answer.entity.domain=S::P::Domain::Client;break;
        case 3:answer.entity.handle^=1u<<24;break;
        case 4:answer.trace.entity=19;break;
        case 5:ctx.resolve={};break;
        case 6:answer.side=2;break;
        case 7:ctx.resolve=[&](Q::Word,Q::Word& h){active=false;h=answer.entity.handle;return true;};break;
        case 8:ctx.worldHandle=UINT32_MAX;break;
        case 9:answer.source=D::Source::None;break;
        case 10:answer.remoteRelevant=false;break;
        case 11:ctx.query=[&](const Q::Ray& r,Q::Word m){active=false;return Sample(r,m,answer);};break;
        case 12:ctx.resolve=[](Q::Word,Q::Word&)->bool{throw 12;};break;
        case 13:answer.trace.surface=99;break;
        case 14:answer.trace.entity=0;break;
        }
        auto check=[](const C::DynamicResult& r){
            assert(r.status==C::Status::Unavailable&&!r.trace.entity&&r.handle==UINT32_MAX);
            assert(r.query.status==D::Status::Unavailable&&r.query.source==D::Source::None);
        };
        check(C::DynamicPosition(same,ctx,mask));active=true;
        check(C::DynamicGround(in,ctx));
        answer=original;active=true;++cases;
    }
    {
        auto ctx=c;
        auto original=answer;
        answer.source=D::Source::Static;answer.staticItem=11;answer.side=UINT32_MAX;
        answer.entity={};answer.trace.entity=19;answer.trace.hitbox=12;
        auto pos=C::DynamicPosition(same,ctx,mask);
        assert(pos.status==C::Status::CompleteValue&&pos.handle==0x3000&&pos.trace.hitbox==12);
        ctx.worldHandle=0x1000;
        assert(C::DynamicGround(in,ctx).status==C::Status::Unavailable);
        assert(C::DynamicPosition(same,ctx,mask).status==C::Status::Unavailable);
        ctx.worldHandle=0;ctx.resolve=[](Q::Word,Q::Word& h){h=0;return true;};
        assert(C::DynamicPosition(same,ctx,mask).handle==0);
        answer=original;++cases;
    }
    {
        auto ctx=c;unsigned visits=0;
        ctx.query=[&](const Q::Ray& ray,Q::Word m){
            D::Result result;if(++visits!=3)result.status=D::Status::CompleteValue;
            return Sample(ray,m,result);
        };
        auto r=C::DynamicGround(in,ctx);
        assert(r.status==C::Status::Unavailable&&visits==3&&r.calls==3&&!r.trace.entity);
        visits=0;
        auto miss=C::DynamicPosition(same,ctx,mask);
        assert(miss.status==C::Status::CompleteValue&&miss.handle==UINT32_MAX&&visits==1);
        ++cases;
    }
    for(unsigned mode=0;mode<14;++mode)
    {
        auto ctx=c;
        ctx.query=[&](const Q::Ray& ray,Q::Word m){
            auto sample=Sample(ray,m,answer);
            auto& r=sample.request;
            switch(mode)
            {
            case 0:r.ray.start[0]+=1;break;
            case 1:r.ray.offset[1]+=1;break;
            case 2:r.ray.extents[2]+=1;break;
            case 3:r.ray.delta[2]+=1;break;
            case 4:r.ray.swept^=1;break;
            case 5:r.ray.isRay^=1;break;
            case 6:r.ray.axis=1;break;
            case 7:r.mask^=0x80000000;break;
            case 8:++r.version.map;break;
            case 9:++r.version.pair;break;
            case 10:r.domain=S::P::Domain::Client;break;
            case 11:++r.world.entity;break;
            case 12:r.world.domain=S::P::Domain::Client;break;
            case 13:r.ray.pad[5]=231;r.ray.start[3]=91;r.ray.extents[3]=-1;break;
            }
            return sample;
        };
        auto r=C::DynamicGround(in,ctx);
        assert((r.status==C::Status::CompleteValue)==(mode==13));
        unsigned masks=0;
        auto p=C::DynamicPosition(same,ctx,[&](Q::Word& m){++masks;m=1;return true;});
        assert((p.status==C::Status::CompleteValue)==(mode==13)&&masks==(mode==13?2u:1u));
        ++cases;
    }
    // A callback must not silently switch the world or pair being checked.
    for(unsigned mode=0;mode<5;++mode)
    {
        auto ctx=c;
        auto sample=Sample({},1,answer);
        sample.query.source=D::Source::Static;sample.query.staticItem=3;
        sample.query.entity={};sample.query.side=UINT32_MAX;sample.query.trace.entity=19;
        ctx.query=[&](const Q::Ray& ray,Q::Word m){
            sample.request.ray=ray;sample.request.mask=m;
            if(mode==0)sample.request.version.pair=++ctx.pair;
            if(mode==1)sample.request.version.map=sample.request.world.map=++ctx.world.map;
            if(mode==2)ctx.world.domain=sample.request.domain=sample.request.world.domain=S::P::Domain::Client;
            if(mode==3)sample.query.trace.entity=sample.request.world.entity=++ctx.world.entity;
            return sample;
        };
        ctx.resolve=[&](Q::Word,Q::Word& h){if(mode==4)ctx.worldHandle+=4096;h=ctx.worldHandle;return true;};
        auto value=C::DynamicPosition(same,ctx,mask);
        assert(value.status==C::Status::Unavailable&&!value.trace.entity&&value.handle==UINT32_MAX);
        ++cases;
    }
    // The returned sample and handle can still match the saved binding
    // exactly when a callback has already moved on to a newer one.
    for(unsigned phase=0;phase<3;++phase)
    {
        auto ctx=c;unsigned calls=0,resolves=0;
        ctx.current=[&]{if(phase==0)++ctx.pair;return true;};
        ctx.query=[&](const Q::Ray& ray,Q::Word m){
            ++calls;if(phase==1)++ctx.pair;return Sample(ray,m,answer);
        };
        ctx.resolve=[&](Q::Word,Q::Word& h){
            ++resolves;h=answer.entity.handle;if(phase==2)++ctx.pair;return true;
        };
        const auto value=C::DynamicGround(in,ctx);
        assert(value.status==C::Status::Unavailable&&!value.query.trace.entity&&!value.trace.entity);
        assert(calls==(phase==0?0u:1u)&&resolves==(phase==2?1u:0u));
        ++cases;
    }
    return cases;
}
int main()
{
    {Q::Ray ray;assert(C::MakeRay(Sweep(),ray));assert(ray.start[0]==10&&ray.start[2]==66&&ray.offset[2]==-36);
        assert(ray.extents[0]==16&&ray.extents[2]==36&&ray.delta[2]==-10&&ray.swept&&!ray.isRay);}
    {Queries q;q.answers={Hit()};C::GroundInput in;in.sweep=Sweep();in.mask=3;
        auto r=C::Ground(in,q.Context());assert(r.status==C::Status::CompleteValue&&r.calls==1&&r.query.trace.surfaceProps==17);
        assert(q.rays[0].start[0]==2&&q.rays[0].start[1]==12&&q.rays[0].extents[0]==8&&q.masks[0]==3);}
    {Queries q;q.answers={Hit(.4f),Hit(.4f),Hit(.7f),Hit()};C::GroundInput in;in.sweep=Sweep();in.minNormalZ=.8f;
        auto r=C::Ground(in,q.Context());assert(r.status==C::Status::CompleteValue&&r.calls==4); // float .7 < double .7
        assert(q.rays[1].start[0]==18&&q.rays[1].start[1]==28);
        assert(q.rays[2].start[0]==2&&q.rays[2].start[1]==28);
        assert(q.rays[3].start[0]==18&&q.rays[3].start[1]==12);}
    {Queries q;q.answers={Hit(.4f),Hit(.4f),Hit(std::nextafter(.7f,1.f))};C::GroundInput in;in.sweep=Sweep();in.minNormalZ=.9f;
        in.restore=0x102;in.initial.fraction=.87f;in.initial.end[2]=123;
        auto r=C::Ground(in,q.Context());assert(r.status==C::Status::CompleteValue&&r.calls==3);
        assert(r.query.trace.fraction==.87f&&r.query.trace.end[2]==123&&r.query.trace.entity==7&&r.query.trace.surfaceProps==17);}
    {Queries q;q.answers={Hit(.1f,0),Hit(.1f,0),Hit(.1f,0),Hit(.1f,0)};C::GroundInput in;in.sweep=Sweep();in.restore=1;
        in.initial.fraction=.9f;in.initial.end[2]=123;auto r=C::Ground(in,q.Context());
        assert(r.status==C::Status::CompleteValue&&r.calls==4&&r.query.trace.fraction==.9f&&r.query.trace.end[2]==123&&!r.query.trace.entity);
        q.rays.clear();q.masks.clear();in.restore=0x100;r=C::Ground(in,q.Context());assert(r.query.trace.fraction==.25f);}
    {Queries q;q.answers={Hit(.1f),{}};C::GroundInput in;in.sweep=Sweep();auto r=C::Ground(in,q.Context());
        assert(r.status==C::Status::Unavailable&&r.calls==2&&r.query.status==S::Status::Unavailable);
        q.current=false;r=C::Ground(in,q.Context());assert(r.status==C::Status::Unavailable&&r.calls==0);}
    {Queries q;q.answers={Hit()};auto sweep=Sweep();sweep.end=sweep.start;unsigned masks=0,handles=0;
        auto r=C::Position(sweep,q.Context(),[&](Q::Word& m){m=++masks==1?3:1;return true;},[&](Q::Word entity,Q::Word& h){++handles;assert(entity==7);h=0;return true;});
        assert(r.status==C::Status::CompleteValue&&r.handle==0&&masks==2&&handles==1&&r.calls==1);
        assert(!r.query.trace.startsolid&&!q.rays[0].swept&&q.masks[0]==3);}
    {Queries q;q.answers={Hit()};auto sweep=Sweep();sweep.end=sweep.start;unsigned masks=0;
        auto r=C::Position(sweep,q.Context(),[&](Q::Word& m){m=++masks==1?1:2;return true;},[](Q::Word,Q::Word&){assert(false);return false;});
        assert(r.status==C::Status::CompleteValue&&r.handle==UINT32_MAX&&masks==2);}
    {Queries q;q.answers={Hit()};auto sweep=Sweep();sweep.end=sweep.start;unsigned masks=0;
        auto r=C::Position(sweep,q.Context(),[&](Q::Word& m){m=1;if(++masks==2)q.current=false;return true;},[](Q::Word,Q::Word&){assert(false);return false;});
        assert(r.status==C::Status::Unavailable&&r.calls==1&&r.query.status==S::Status::Unavailable);}
    {Queries q;q.answers={Hit()};auto sweep=Sweep();auto r=C::Position(sweep,q.Context(),{},{});
        assert(r.status==C::Status::Unavailable&&q.rays.empty());sweep.end=sweep.start;
        r=C::Position(sweep,q.Context(),[](Q::Word& m){m=1;return true;},[](Q::Word,Q::Word&){return false;});
        assert(r.status==C::Status::Unavailable&&r.calls==1&&r.query.status==S::Status::Unavailable);}
    std::puts("PortalQueryConsumers: 10 full-hull/Ground/Position value-contract groups passed");
    const auto groups=DynamicValues();assert(groups==43);
    std::printf("Dynamic Ground/Position: %u groups passed.\n",groups);
}
