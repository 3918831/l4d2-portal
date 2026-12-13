#include "PortalDynamicQuery.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace PortalDynamicQuery
{
    namespace
    {
        bool Finite(double v){return std::isfinite(v)&&std::fabs(v)<1e6;}
        bool Finite(G::V v){return Finite(v.x)&&Finite(v.y)&&Finite(v.z);}
        bool Same(S::Version a,S::Version b){return a.map==b.map&&a.pair==b.pair;}
        bool Same(const Identity& a,const Identity& b)
        {return a.map==b.map&&a.handle==b.handle&&a.domain==b.domain;}
        bool Valid(const G::Pose& pose)
        {
            if(!Finite(pose.origin)||!Finite(pose.angles))return false;
            const auto rotation=G::Rotation(pose.angles);
            // This also rejects reflections, scale/shear and inconsistent Euler
            // angles before a later native API consumes those angles.
            for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j)
                if(!Finite(pose.rotation.row[i][j])||std::fabs(pose.rotation.row[i][j]-rotation.row[i][j])>1e-6)return false;
            return true;
        }
        bool HitTrace(const Q::Trace& t){return t.fraction<1||t.startsolid||t.allsolid;}
    }
    namespace Composition
    {
        bool Valid(const Q::Ray& ray)
        {
            if(ray.axis||ray.isRay>1||ray.swept>1)return false;
            double delta=0,extent=0;
            for(unsigned i=0;i<3;++i)
            {
                if(!Finite(ray.start[i])||!Finite(ray.delta[i])||!Finite(ray.offset[i])
                    ||!Finite(ray.extents[i])||ray.extents[i]<0)return false;
                delta+=double(ray.delta[i])*ray.delta[i];extent+=double(ray.extents[i])*ray.extents[i];
            }
            return bool(ray.swept)==(delta!=0)&&bool(ray.isRay)==(extent<1e-6);
        }
        bool Valid(const Hit& hit)
        {
            const auto& t=hit.trace;
            if(!std::isfinite(t.fraction)||t.fraction<0||t.fraction>1||!std::isfinite(t.left)||t.left<0||t.left>1
                ||t.startsolid>1||t.allsolid>1||!Finite(t.distance)||t.surface)return false;
            double normalLength=0;
            for(unsigned i=0;i<3;++i)
            {
                if(!Finite(t.start[i])||!Finite(t.end[i])||!Finite(t.normal[i]))return false;
                normalLength+=double(t.normal[i])*t.normal[i];
            }
            if(t.fraction<1&&!t.startsolid&&!t.allsolid&&normalLength==0)return false;
            // Do not normalize or invent impact metadata for native startsolid.
            return !HitTrace(t)||(t.entity&&!hit.surfaceName.empty()&&hit.surfaceName.size()<=128);
        }
        bool Merge(const Hit& hit,Hit& winner)
        {
            const auto& t=hit.trace;
            if(winner.trace.allsolid||!HitTrace(t)||!(t.allsolid||t.startsolid||t.fraction<winner.trace.fraction))return false;
            auto replacement=hit;
            if(winner.trace.startsolid)
            {
                replacement.trace.startsolid=1;
                if(winner.trace.left>t.left)
                {
                    replacement.trace.left=winner.trace.left;
                    std::copy(std::begin(winner.trace.start),std::end(winner.trace.start),std::begin(replacement.trace.start));
                }
            }
            winner=std::move(replacement);return true;
        }
        void Finish(const Q::Ray& ray,Q::Trace& trace)
        {
            if(ray.isRay)return;
            trace.left=0;
            for(unsigned i=0;i<3;++i)trace.start[i]=ray.start[i]+ray.offset[i];
        }
    }
    using Composition::Valid;
    bool CenterBox(const Box& input,Box& output)
    {
        if(!Valid(input.pose)||!Finite(input.bounds.mins)||!Finite(input.bounds.maxs))return false;
        G::V center,half;
        for(unsigned i=0;i<3;++i)
        {
            if(input.bounds.mins[i]>input.bounds.maxs[i])return false;
            center[i]=(input.bounds.mins[i]+input.bounds.maxs[i])*.5;
            half[i]=(input.bounds.maxs[i]-input.bounds.mins[i])*.5;
        }
        Box box;box.pose=input.pose;box.pose.origin=G::Add(input.pose.origin,G::Apply(input.pose.rotation,center));
        if(!Finite(box.pose.origin))return false;
        box.bounds={G::Scale(half,-1),half};output=box;return true;
    }
    bool TraceBoxGeometry(const Box& input,const Q::Ray& ray,Q::Trace& output)
    {
        Box box;if(!Valid(ray)||!CenterBox(input,box))return false;
        // collisionutils.cpp's full OBB SAT, with unit axes so DIST_EPSILON
        // remains a world distance. Frozen native OBB uses the fixed epsilon
        // on near-zero cross axes and can miss a centered hull at yaw90.
        const G::V world[3]{{1,0,0},{0,1,0},{0,0,1}};
        G::V local[3],axes[15];
        for(unsigned i=0;i<3;++i){local[i]=G::Apply(box.pose.rotation,world[i]);axes[i]=local[i];axes[i+3]=world[i];}
        for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j)axes[6+i*3+j]=G::Cross(local[i],world[j]);
        const G::V start{ray.start[0],ray.start[1],ray.start[2]},delta{ray.delta[0],ray.delta[1],ray.delta[2]};
        Q::Trace trace;
        for(unsigned i=0;i<3;++i){trace.start[i]=ray.start[i]+ray.offset[i];trace.end[i]=trace.start[i]+ray.delta[i];}
        double enter=0,leave=1,paddedEnter=0,paddedLeave=1,distance=0;
        G::V normal;bool outside=false,selected=false;
        for(auto axis:axes)
        {
            const double length2=G::Dot(axis,axis);if(length2==0)continue;
            axis=G::Scale(axis,1/std::sqrt(length2));
            double radius=0,padding=0;
            for(unsigned i=0;i<3;++i){radius+=std::fabs(G::Dot(axis,local[i]))*box.bounds.maxs[i];padding+=std::fabs(axis[i])*ray.extents[i];}
            const double center=G::Dot(axis,box.pose.origin),s=G::Dot(axis,start)-center,d=G::Dot(axis,delta);
            const double low=-radius-padding,high=radius+padding;
            const bool lowStart=s<low,lowEnd=s+d<low,highStart=s>high,highEnd=s+d>high;
            if((lowStart&&lowEnd)||(highStart&&highEnd)){output=trace;return true;}
            outside=outside||lowStart||highStart;
            // As in host cmodel's SIMD BBox path, only crossed planes contribute
            // intervals. First reject exact disjoint intervals; tolerance must
            // never turn a geometric miss into a false obstacle.
            if(lowStart==lowEnd&&highStart==highEnd)continue;
            if(d==0)return false;
            double a=(low-s)/d,b=(high-s)/d;
            double pa=(low-.03125-s)/d,pb=(high+.03125-s)/d;
            G::V n=G::Scale(axis,-1);
            if(a>b){std::swap(a,b);std::swap(pa,pb);n=axis;}
            enter=std::max(enter,a);leave=std::min(leave,b);
            if(!selected||pa>paddedEnter){paddedEnter=std::max(0.,pa);normal=n;distance=G::Dot(n,box.pose.origin)+radius;selected=true;}
            paddedLeave=std::min(paddedLeave,pb);
        }
        if(enter>leave){output=trace;return true;}
        trace.contents=1;
        if(!outside)
        {
            trace.startsolid=1;trace.fraction=0;trace.allsolid=paddedLeave>=1;
            for(unsigned i=0;i<3;++i)trace.end[i]=trace.start[i];
            if(!trace.allsolid)
            {
                trace.left=float(std::max(0.,paddedLeave));
                for(unsigned i=0;i<3;++i)trace.start[i]+=ray.delta[i]*trace.left;
            }
        }
        else
        {
            if(!selected||paddedEnter>1||paddedEnter>paddedLeave)return false;
            trace.fraction=float(paddedEnter);trace.distance=float(distance);
            unsigned type=3,signs=0;
            for(unsigned i=0;i<3;++i)
            {
                trace.normal[i]=float(normal[i]);trace.end[i]=trace.start[i]+ray.delta[i]*trace.fraction;
                if(normal[i]<0)signs|=1u<<i;
                if(std::fabs(normal[i])==1&&normal[(i+1)%3]==0&&normal[(i+2)%3]==0)type=i;
            }
            trace.planeMeta=type|(signs<<8);
        }
        output=trace;return true;
    }
    bool SweepBounds(const Q::Ray& ray,const G::Pose& pose,PortalStaticGeometry::Box& output)
    {
        if(!Valid(ray)||!Valid(pose))return false;
        G::V low,high;
        for(unsigned i=0;i<3;++i)
        {
            const double start=ray.start[i],end=start+ray.delta[i];
            low[i]=std::min(start,end)-ray.extents[i];high[i]=std::max(start,end)+ray.extents[i];
        }
        PortalStaticGeometry::Box bounds;
        for(unsigned bits=0;bits<8;++bits)
        {
            G::V p;for(unsigned i=0;i<3;++i)p[i]=(bits&(1u<<i))?high[i]:low[i];
            p=G::Add(G::Apply(pose.rotation,p),pose.origin);if(!Finite(p))return false;
            if(!bits)bounds.mins=bounds.maxs=p;
            else for(unsigned i=0;i<3;++i){bounds.mins[i]=std::min(bounds.mins[i],p[i]);bounds.maxs[i]=std::max(bounds.maxs[i],p[i]);}
        }
        // Broadphase padding covers float endpoint rounding and the native
        // collision tolerance. It never changes narrow-phase geometry.
        for(unsigned i=0;i<3;++i){bounds.mins[i]-=.125;bounds.maxs[i]+=.125;}
        if(!Finite(bounds.mins)||!Finite(bounds.maxs))return false;
        output=bounds;return true;
    }
    Result Query(const Context& sourceContext,const S::Request& sourceRequest,Backend& backend)
    {
        // Snapshot values before any callback, including the static provider.
        const auto context=sourceContext;const auto request=sourceRequest;
        Result result;
        auto fail=[&](Status status,const char* reason)
        {
            Result rejected;rejected.status=status;rejected.reason=reason;
            rejected.staticQueries=result.staticQueries;rejected.candidates=result.candidates;
            rejected.staticValueQueries=result.staticValueQueries;
            rejected.filters=result.filters;rejected.clips=result.clips;return rejected;
        };
        if(!context.version.map||!context.version.pair||!context.entityLimit||context.entityLimit>4096||!Valid(request.ray)
            ||request.type<S::TraceType::Everything||request.type>S::TraceType::FilterProps
            ||(request.domain!=P::Domain::Client&&request.domain!=P::Domain::Server)
            ||request.world.domain!=request.domain||request.world.map!=request.version.map||!request.world.entity)
            return fail(Status::Invalid,"invalid-request");
        if(!Same(context.version,request.version))return fail(Status::Stale,"version-mismatch");
        for(const auto& frame:context.collision)if(!Finite(frame.center)||!Finite(frame.angles))return fail(Status::Invalid,"invalid-frame");
        const std::array<G::Pose,2> modelToQuery{{{},G::Link(context.collision[0],context.collision[1])}};
        const std::array<G::Pose,2> queryToSource{{{},G::Link(context.collision[1],context.collision[0])}};
        try
        {
            if(!backend.Current(context.version))return fail(Status::Stale,"inactive-context");
            auto staticResult=backend.Static(request);result.staticQueries=staticResult.queries;
            result.staticValueQueries=staticResult.valueQueries;
            if(!backend.Current(context.version))return fail(Status::Stale,"invalidated-during-static");
            if(staticResult.status!=S::Status::CompleteStatic)
                return fail(staticResult.status==S::Status::Stale?Status::Stale:Status::Unavailable,"incomplete-static");
            Hit winner{staticResult.trace,std::move(staticResult.surfaceName)};
            winner.value=staticResult.value;
            if(!Valid(winner))return fail(Status::Unavailable,"invalid-static-result");
            result.remoteRelevant=staticResult.remoteRelevant;
            if(HitTrace(winner.trace)){result.source=Source::Static;result.staticItem=staticResult.selected;}
            Entity selected;
            for(unsigned side=0;side<2&&!winner.trace.allsolid&&request.type!=S::TraceType::WorldOnly;++side)
            {
                if(side&&!result.remoteRelevant)break;
                PortalStaticGeometry::Box bounds;
                if(!SweepBounds(request.ray,queryToSource[side],bounds))return fail(Status::Invalid,"invalid-broadphase");
                bool failed=false,allsolid=false;Status status=Status::Unavailable;const char* reason="enumeration";
                auto reject=[&](Status s,const char* why){failed=true;status=s;reason=why;return false;};
                std::vector<Entity> seen;
                const auto enumeration=backend.Enumerate(side,request.domain,bounds,[&](const Entity& entity)
                {
                    if(failed||allsolid)return false;
                    if(++result.candidates>context.entityLimit)return reject(Status::Unavailable,"entity-limit");
                    if(!entity.token||entity.identity.map!=context.version.map||entity.identity.domain!=request.domain
                        ||entity.identity.handle==UINT32_MAX)
                    {
                        if(!backend.Current(context.version))return reject(Status::Stale,"invalidated-during-enumeration");
                        return reject(Status::Invalid,"invalid-entity-identity");
                    }
                    const auto validity=backend.Check(context.version,entity);
                    if(validity==Validity::StaleContext)return reject(Status::Stale,"invalidated-during-enumeration");
                    if(validity!=Validity::Current)return reject(Status::Stale,"entity-not-current");
                    for(const auto& previous:seen)
                    {
                        if(previous.token==entity.token||Same(previous.identity,entity.identity))
                        {
                            if(previous.token==entity.token&&Same(previous.identity,entity.identity))return true;
                            return reject(Status::Stale,"entity-token-reused");
                        }
                    }
                    seen.push_back(entity);++result.filters;const auto filter=backend.Filter(entity,request.mask);
                    if(backend.Check(context.version,entity)!=Validity::Current)return reject(Status::Stale,"invalidated-during-filter");
                    if(filter==S::Filter::Deny)return true;
                    if(filter==S::Filter::Unavailable)return reject(Status::Unavailable,"entity-filter-unavailable");
                    if(filter!=S::Filter::Allow)return reject(Status::Invalid,"invalid-filter-result");
                    Hit candidate;++result.clips;
                    const bool complete=backend.Clip(entity,request.ray,request.mask,modelToQuery[side],candidate);
                    if(backend.Check(context.version,entity)!=Validity::Current)return reject(Status::Stale,"invalidated-during-clip");
                    if(!complete||!Valid(candidate))return reject(Status::Unavailable,"entity-clip-unavailable");
                    if(Composition::Merge(candidate,winner))
                    {
                        selected=entity;result.source=Source::Dynamic;result.entity=entity.identity;
                        result.staticItem=UINT32_MAX;result.side=side;
                    }
                    allsolid=winner.trace.allsolid!=0;return !allsolid;
                });
                if(failed)return fail(status,reason);
                if(!backend.Current(context.version))return fail(Status::Stale,"invalidated-after-enumeration");
                if(enumeration!=Enumeration::Complete&&!(enumeration==Enumeration::Stopped&&allsolid))
                    return fail(Status::Unavailable,"incomplete-enumeration");
            }
            const bool current=result.source==Source::Dynamic
                ?backend.Check(context.version,selected)==Validity::Current:backend.Current(context.version);
            if(!current)return fail(Status::Stale,"invalidated-before-result");
            Composition::Finish(request.ray,winner.trace);
            result.trace=winner.trace;result.surfaceName=std::move(winner.surfaceName);
            result.bsp=winner.bsp;result.rootBox=winner.rootBox;result.studio=winner.studio;
            result.value=winner.value;
            result.status=Status::CompleteValue;result.reason="complete-value";return result;
        }
        catch(...){return fail(Status::Unavailable,"backend-exception");}
    }
}
