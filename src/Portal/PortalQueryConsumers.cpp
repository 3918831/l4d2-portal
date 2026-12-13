#include "PortalQueryConsumers.h"
#include <algorithm>
#include <cmath>
namespace PortalQueryConsumers
{
    namespace
    {
        float Get(Q::Vec v,unsigned i){return i==0?v.x:(i==1?v.y:v.z);}
        bool Finite(float v){return std::isfinite(v)&&std::fabs(v)<1e6f;}
        bool Same(Q::Vec a,Q::Vec b){return a.x==b.x&&a.y==b.y&&a.z==b.z;}
        namespace D=PortalDynamicQuery;
        bool Current(const Context& c){return c.current&&c.query&&c.current();}
        S::Result Read(const Context& c,const Q::Ray& ray,Q::Word mask){return c.query(ray,mask);}
        bool Complete(const Context&,const S::Result& q){return q.status==S::Status::CompleteStatic;}
        bool GroundCurrent(const Context&,const S::Result&){return true;}
        bool Matches(const Context&,const S::Result&,Q::Word){return true;}
        Q::Trace& ConsumerTrace(Result&,S::Result& q){return q.trace;}

        // Borrow callbacks without copying their captures. Keep the original
        // world and pair across the entire consumer, including handle lookup.
        struct Bound
        {
            const DynamicContext& input;
            const S::P::WorldBinding world=input.world;
            const std::uint64_t pair=input.pair;
            const Q::Word worldHandle=input.worldHandle;
            bool SameBinding()const
            {
                return world.map==input.world.map&&world.domain==input.world.domain
                    &&world.entity==input.world.entity&&pair==input.pair&&worldHandle==input.worldHandle;
            }
        };
        bool Current(const Bound& c)
        {
            return c.world.entity&&c.world.map&&c.pair&&c.worldHandle!=UINT32_MAX
                &&(c.world.domain==S::P::Domain::Client||c.world.domain==S::P::Domain::Server)
                &&c.input.current&&c.input.query&&c.SameBinding()&&c.input.current()&&c.SameBinding();
        }
        D::Result Read(const Bound& c,const Q::Ray& ray,Q::Word mask)
        {
            auto sample=c.input.query(ray,mask);
            const auto& r=sample.request;
            if(r.version.map!=c.world.map||r.version.pair!=c.pair||r.domain!=c.world.domain
                ||r.world.map!=c.world.map||r.world.domain!=c.world.domain||r.world.entity!=c.world.entity
                ||r.mask!=mask||r.ray.axis||r.ray.isRay!=ray.isRay||r.ray.swept!=ray.swept)return {};
            // Compare only the three active lanes. Ground and Position do
            // not define the aligned fourth lanes or trailing padding.
            for(unsigned i=0;i<3;++i)
                if(r.ray.start[i]!=ray.start[i]||r.ray.delta[i]!=ray.delta[i]
                    ||r.ray.offset[i]!=ray.offset[i]||r.ray.extents[i]!=ray.extents[i])return {};
            return std::move(sample.query);
        }
        bool Complete(const Bound& c,const D::Result& q)
        {
            if(q.status!=D::Status::CompleteValue||q.trace.surface)return false;
            const bool hit=q.trace.fraction<1||q.trace.startsolid||q.trace.allsolid;
            if(!hit)return q.source==D::Source::None&&!q.trace.entity&&q.trace.fraction==1;
            if(q.source==D::Source::Static)
                return q.trace.entity==c.world.entity&&q.staticItem!=UINT32_MAX;
            return q.source==D::Source::Dynamic&&q.trace.entity&&q.trace.entity!=c.world.entity
                &&q.entity.map==c.world.map&&q.entity.domain==c.world.domain
                &&q.entity.handle!=UINT32_MAX&&q.entity.handle!=c.worldHandle
                &&(q.side==0||(q.side==1&&q.remoteRelevant));
        }
        bool Matches(const Bound& c,const D::Result& q,Q::Word handle)
        {
            return handle==(q.source==D::Source::Dynamic?q.entity.handle:c.worldHandle);
        }
        bool GroundCurrent(const Bound& c,const D::Result& q)
        {
            if(!q.trace.entity)return true;
            Q::Word h=UINT32_MAX;
            return c.input.resolve&&c.input.resolve(q.trace.entity,h)&&Current(c)&&Matches(c,q,h);
        }
        Q::Trace& ConsumerTrace(DynamicResult& result,const D::Result& q)
        {
            result.trace=q.trace;
            return result.trace;
        }
    }
    bool MakeRay(const Sweep& sweep,Q::Ray& output)
    {
        Q::Ray ray;float deltaLength=0,extentLength=0;
        for(unsigned i=0;i<3;++i)
        {
            const float start=Get(sweep.start,i),end=Get(sweep.end,i),low=Get(sweep.mins,i),high=Get(sweep.maxs,i);
            if(!Finite(start)||!Finite(end)||!Finite(low)||!Finite(high)||low>high)return false;
            ray.delta[i]=end-start;ray.extents[i]=(high-low)*.5f;
            ray.offset[i]=(low+high)*.5f;ray.start[i]=start+ray.offset[i];ray.offset[i]*=-1;
            deltaLength+=ray.delta[i]*ray.delta[i];extentLength+=ray.extents[i]*ray.extents[i];
        }
        ray.isRay=extentLength<1e-6;ray.swept=deltaLength!=0;output=ray;return true;
    }
    template<class Output,class Input>
    static Output GroundValue(const GroundInput input,const Input& context)
    {
        Output result;
        auto fail=[&](const char* reason){result.reason=reason;return result;};
        Q::Ray valid;
        if(!MakeRay(input.sweep,valid)||!Finite(input.minNormalZ))return fail("invalid-input");
        if(input.restore&0xff)
        {
            if(!std::isfinite(input.initial.fraction)||input.initial.fraction<0||input.initial.fraction>1)
                return fail("invalid-initial-trace");
            for(auto v:input.initial.end)if(!Finite(v))return fail("invalid-initial-trace");
        }
        try
        {
            for(unsigned quadrant=0;quadrant<4;++quadrant)
            {
                if(!Current(context))return fail("stale-context");
                auto sweep=input.sweep;
                if(quadrant==0||quadrant==2)sweep.maxs.x=std::min(0.f,sweep.maxs.x);
                else sweep.mins.x=std::max(0.f,sweep.mins.x);
                if(quadrant==0||quadrant==3)sweep.maxs.y=std::min(0.f,sweep.maxs.y);
                else sweep.mins.y=std::max(0.f,sweep.mins.y);
                Q::Ray ray;if(!MakeRay(sweep,ray))return fail("invalid-quadrant");
                ++result.calls;auto query=Read(context,ray,input.mask);
                if(!Current(context))return fail("invalidated-during-query");
                if(!Complete(context,query))return fail("incomplete-query");
                // Native evidence: third threshold is double 0.7. The fourth
                // unconditionally reaches the same public restore/return tail.
                const double threshold=quadrant==2?.7:double(input.minNormalZ);
                if(quadrant==3||(query.trace.entity&&double(query.trace.normal[2])>=threshold))
                {
                    if(!GroundCurrent(context,query))return fail("ground-identity-unavailable");
                    auto& trace=ConsumerTrace(result,query);
                    if(input.restore&0xff)
                    {
                        trace.fraction=input.initial.fraction;
                        std::copy(std::begin(input.initial.end),std::end(input.initial.end),std::begin(trace.end));
                    }
                    result.query=std::move(query);result.status=Status::CompleteValue;result.reason="complete-value";
                    return result;
                }
            }
        }
        catch(...){return fail("callback-exception");}
        return fail("incomplete-query");
    }
    template<class Output,class Input>
    static Output PositionValue(const Sweep& sweep,const Input& context,const std::function<bool(Q::Word&)>& mask,
        const std::function<bool(Q::Word,Q::Word&)>& handle)
    {
        Output result;
        auto fail=[&](const char* reason){result.reason=reason;return result;};
        Q::Ray ray;
        if(!MakeRay(sweep,ray)||!Same(sweep.start,sweep.end)||!mask)return fail("invalid-input");
        try
        {
            if(!Current(context))return fail("stale-context");
            Q::Word first=0,second=0;
            if(!mask(first))return fail("first-mask-unavailable");
            if(!Current(context))return fail("invalidated-during-mask");
            ++result.calls;auto query=Read(context,ray,first);
            if(!Current(context))return fail("invalidated-during-query");
            if(!Complete(context,query))return fail("incomplete-query");
            if(!mask(second))return fail("second-mask-unavailable");
            if(!Current(context))return fail("invalidated-during-mask");
            Q::Word resolved=UINT32_MAX;
            // L4D host predicate intentionally has NO startsolid precondition.
            if((query.trace.contents&second)&&query.trace.entity)
            {
                if(!handle||!handle(query.trace.entity,resolved))return fail("handle-unavailable");
                if(!Current(context))return fail("invalidated-during-handle");
                if(!Matches(context,query,resolved))return fail("handle-changed");
            }
            ConsumerTrace(result,query);
            result.handle=resolved;result.query=std::move(query);result.status=Status::CompleteValue;result.reason="complete-value";
            return result;
        }
        catch(...){return fail("callback-exception");}
    }
    Result Ground(const GroundInput& input,const Context& context)
    {return GroundValue<Result>(input,context);}
    Result Position(const Sweep& sweep,const Context& context,const std::function<bool(Q::Word&)>& mask,
        const std::function<bool(Q::Word,Q::Word&)>& handle)
    {return PositionValue<Result>(sweep,context,mask,handle);}
    DynamicResult DynamicGround(const GroundInput& input,const DynamicContext& context)
    {return GroundValue<DynamicResult>(input,Bound{context});}
    DynamicResult DynamicPosition(const Sweep& sweep,const DynamicContext& context,const std::function<bool(Q::Word&)>& mask)
    {return PositionValue<DynamicResult>(sweep,Bound{context},mask,context.resolve);}
}
