#include "PortalStaticQuery.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <thread>
namespace PortalStaticQuery
{
    namespace
    {
        bool Finite(double v){return std::isfinite(v)&&std::fabs(v)<1e6;}
        bool Finite(G::V v){return Finite(v.x)&&Finite(v.y)&&Finite(v.z);}
        bool Same(Version a,Version b){return a.map==b.map&&a.pair==b.pair;}
        bool KnownBrushSurface(const Surface& s)
        {return s.complete&&!s.name.empty()&&s.name.size()<=128&&ValidBrushSurfaceBits(s.props);}
        bool StationaryStaticOverlap(const Item& item,const Q::Ray& ray,const Q::Trace& trace,bool triangleValue)
        {
            // CMod's unswept brush/terrain box tests have no impact surface. Require
            // the explicit native overlap, not merely a zero-length request.
            const bool terrain=item.kind==Kind::Displacement&&item.surfaces.size()==1&&(!ray.isRay||triangleValue)
                &&(triangleValue||ray.extents[0]>0||ray.extents[1]>0||ray.extents[2]>0)&&item.surfaces[0].props<=INT16_MAX;
            return (item.kind==Kind::Brush||terrain)&&!ray.swept&&!ray.delta[0]&&!ray.delta[1]&&!ray.delta[2]
                &&trace.startsolid&&trace.allsolid&&trace.fraction==0&&!item.surfaces.empty()
                &&std::all_of(item.surfaces.begin(),item.surfaces.end(),KnownBrushSurface);
        }
        bool HitTrace(const Q::Trace& t){return t.fraction<1||t.startsolid||t.allsolid;}
        bool Valid(const Q::Ray& r)
        {
            if(r.axis||r.isRay>1||r.swept>1)return false;
            for(unsigned i=0;i<3;++i)if(!Finite(r.start[i])||!Finite(r.delta[i])||!Finite(r.offset[i])
                ||!Finite(r.extents[i])||r.extents[i]<0)return false;
            return true;
        }
        bool Valid(const Q::Trace& t)
        {
            if(!std::isfinite(t.fraction)||t.fraction<0||t.fraction>1||t.startsolid>1||t.allsolid>1
                ||!Finite(t.distance)||!std::isfinite(t.left)||t.left<0||t.left>1)return false;
            double length=0;
            for(unsigned i=0;i<3;++i){if(!Finite(t.start[i])||!Finite(t.end[i])||!Finite(t.normal[i]))return false;
                length+=double(t.normal[i])*t.normal[i];}
            return t.fraction==1||t.startsolid||t.allsolid||std::fabs(length-1)<.01;
        }
        bool Valid(const Scene& s)
        {
            if(!s.version.map||!s.version.pair||s.items.size()>2048)return false;
            for(unsigned side=0;side<2;++side)
            {
                const auto& f=s.collision[side];
                if(!Finite(f.center)||!Finite(f.angles)||(s.coverage[side].completeKinds&~All)
                    ||PortalApertureQuery::Evaluate(f,s.aperture[side],{f.center,f.center,{},{}}).state
                        ==PortalApertureQuery::State::Unavailable)return false;
            }
            unsigned holes=0;
            for(const auto& i:s.items)
            {
                if(i.model==UINT32_MAX||i.group>=G::Count||i.kind<Kind::Brush||i.kind>Kind::Guide
                    ||i.surfaces.size()>64)return false;
                if(!i.faces.empty()&&(i.surfaceMap!=s.version.map||i.kind!=Kind::Brush))return false;
                if(i.faces.empty()&&i.surfaceMap)return false;
                if(i.querySpace&&i.group!=G::Remote)return false;
                if(i.kind!=Kind::Displacement&&(!i.rayEnabled||!i.hullEnabled))return false;
                if(i.group==G::Hole){if(i.kind!=Kind::Guide)return false;++holes;}
                else if(i.kind==Kind::Guide&&i.group!=G::Tube)return false;
                if(i.group==G::Tube&&i.kind!=Kind::Guide)return false;
                if(i.kind==Kind::Prop&&i.sourceIndex>0xfff)return false;
            }
            return holes==1;
        }
        unsigned Required(TraceType type)
        {return type==TraceType::WorldOnly?Brushes|Displacements:(type==TraceType::EntitiesOnly?0:All);}
        bool Covered(const Coverage& c,unsigned required,const Q::Ray& ray,const G::Pose& toSource)
        {
            if((c.completeKinds&required)!=required||!Finite(c.bounds.mins)||!Finite(c.bounds.maxs))return false;
            G::V low,high;
            for(unsigned i=0;i<3;++i)
            {
                if(c.bounds.mins[i]>=c.bounds.maxs[i])return false;
                const double start=ray.start[i],end=start+ray.delta[i],radius=ray.extents[i]+.125;
                low[i]=std::min(start,end)-radius;high[i]=std::max(start,end)+radius;
            }
            // Every corner of the full swept AABB must fit the collected source
            // region. Remote rotation never reduces the hull to a center ray.
            for(unsigned bits=0;bits<8;++bits)
            {
                G::V p;for(unsigned i=0;i<3;++i)p[i]=(bits&(1u<<i))?high[i]:low[i];
                p=G::Add(G::Apply(toSource.rotation,p),toSource.origin);
                if(!Finite(p))return false;
                for(unsigned i=0;i<3;++i)if(p[i]<c.bounds.mins[i]||p[i]>c.bounds.maxs[i])return false;
            }
            return true;
        }
        Q::Trace Miss(const Q::Ray& ray)
        {
            Q::Trace t;
            for(unsigned i=0;i<3;++i){t.start[i]=ray.start[i]+ray.offset[i];t.end[i]=t.start[i]+ray.delta[i];}
            return t;
        }
        bool Allowed(const Item& i,TraceType type)
        {
            // Host IEngineTrace EntitiesOnly excludes static props as well as
            // world. The older Portal utility's separate prop loop differs.
            // Hole remains a routing query; it never contributes a collision.
            if(type==TraceType::EntitiesOnly)return false;
            return i.kind!=Kind::Prop||type!=TraceType::WorldOnly;
        }
    }
    bool ValidScene(const Scene& scene){return Valid(scene);}
    static Result Attribute(const Scene& scene,const Request& request,const Hit& winner,unsigned selected,Result result)
    {
        auto fail=[&](Status status,const char* reason){result.status=status;result.reason=reason;return result;};
        if(selected!=UINT32_MAX)
        {
            const auto& item=scene.items[selected];
            if(StationaryStaticOverlap(item,request.ray,winner.trace,winner.value.adapted&&winner.value.triangles))
            {
                if(!request.world.entity)return fail(Status::Unavailable,"missing-world-entity");
                // CM_ClearTrace -> CM_TestBoxInBrush/CM_TestInDispTree -> endpoints. This
                // host-result adaptation leaves the raw VPhysics trace
                // untouched; swept overlaps and terrain point Stab keep their gates.
                result.trace=Miss(request.ray);result.trace.fraction=0;result.trace.left=item.kind==Kind::Brush?1.f:0.f;
                result.trace.startsolid=result.trace.allsolid=1;result.trace.contents=item.contents;
                result.trace.entity=request.world.entity;result.surfaceName="**empty**";
                result.value=winner.value;result.value.generatedSurface=false;
                result.selected=selected;result.status=Status::CompleteStatic;result.reason="complete-static";
                return result;
            }
            const unsigned face=item.surfaces.size()==1&&item.faces.empty()?0:winner.surface;
            if(face>=item.surfaces.size())return fail(Status::Unavailable,"unknown-hit-surface");
            const auto& surface=item.surfaces[face];
            const bool brushSurface=item.kind==Kind::Brush||item.kind==Kind::Guide;
            if(!surface.complete||surface.name.empty()||surface.name.size()>128
                ||(brushSurface?!ValidBrushSurfaceBits(surface.props):surface.props>INT16_MAX))
                return fail(Status::Unavailable,"unknown-hit-surface");
            if(!request.world.entity)return fail(Status::Unavailable,"missing-world-entity");
            if(item.kind==Kind::Prop)
            {
                const P::Properties properties{true,item.contents,surface.props,"scene"};
                const auto attributed=P::Attribute(properties,request.mask,{scene.version.map,item.sourceIndex},
                    request.domain,scene.version.map,request.world,winner.trace);
                if(attributed.status!=P::Status::Attributed)return fail(Status::Unavailable,"prop-attribution");
                result.trace=attributed.trace;result.surfaceName=attributed.surfaceName;
            }
            else
            {
                result.trace=winner.trace;result.trace.contents=item.contents;result.trace.entity=request.world.entity;
                result.trace.surface=0;result.trace.surfaceProps=surface.props;result.trace.surfaceFlags=surface.flags;
                result.trace.disp=surface.displacement;result.trace.hitbox=0;result.trace.hitgroup=0;result.trace.physicsBone=0;
                result.surfaceName=surface.name;
            }
        }
        else result.trace=Miss(request.ray);
        if(selected!=UINT32_MAX)result.value=winner.value;
        result.selected=selected;result.status=Status::CompleteStatic;result.reason="complete-static";
        return result;
    }
    static Result TraceStatic(const Scene& scene,const Request& request,Backend& backend,bool includeProps,bool linked=false)
    {
        Result result;
        auto fail=[&](Status status,const char* reason){result.status=status;result.reason=reason;return result;};
        if(!Valid(scene)||!Valid(request.ray)||!request.version.map||!request.version.pair
            ||request.type<TraceType::Everything||request.type>TraceType::FilterProps)
            return fail(Status::Invalid,"invalid-input");
        if(!Same(scene.version,request.version))return fail(Status::Stale,"stale-version");
        if(!scene.calibrated)return fail(Status::Unavailable,"uncalibrated");
        if((request.domain!=P::Domain::Client&&request.domain!=P::Domain::Server)
            ||request.domain!=request.world.domain||request.world.map!=scene.version.map)
            return fail(Status::Unavailable,"world-binding-domain-or-map");
        if(request.mask&0x40000000)return fail(Status::Unavailable,"unsupported-hitbox-mask");
        const G::Pose local;
        if(!Covered(scene.coverage[0],Required(request.type),request.ray,local))
            return fail(Status::Unavailable,"local-coverage");
        try
        {
            if(!backend.Current(scene.version))return fail(Status::Stale,"inactive-backend");
            const auto hole=std::find_if(scene.items.begin(),scene.items.end(),[](const Item& i){return i.group==G::Hole;});
            Hit holeTrace;++result.queries;
            if(!backend.Trace(*hole,request.ray,local,holeTrace)||!Valid(holeTrace.trace))
                return fail(Status::Unavailable,"hole-query");
            if(holeTrace.value.adapted)++result.valueQueries;
            if(!backend.Current(scene.version))return fail(Status::Stale,"invalidated-during-query");
            result.remoteRelevant=HitTrace(holeTrace.trace);
            if(!includeProps&&!linked&&result.remoteRelevant)return fail(Status::Unavailable,"ordered-exit-unavailable");
            if(linked&&!result.remoteRelevant)return fail(Status::Unavailable,"ordered-no-exit");
            const auto remote=G::Link(scene.collision[0],scene.collision[1]);
            if(result.remoteRelevant&&!Covered(scene.coverage[1],Required(request.type),request.ray,
                G::Link(scene.collision[1],scene.collision[0])))return fail(Status::Unavailable,"remote-coverage");

            Hit winner;winner.trace=Miss(request.ray);unsigned selected=UINT32_MAX;
            // Preserve stable source order on equal fractions. Props follow
            // world/wall geometry as in Portal, but keep their own metadata.
            for(bool props:{false,true})for(auto group:{G::World,G::Tube,G::Wall,G::Remote})
            {
                if(props&&!includeProps)continue;
                if(group==G::Remote&&!result.remoteRelevant)continue;
                // Once geometry or an earlier prop is allsolid, no later prop
                // can win. Stop before invoking a potentially stateful filter.
                // startsolid and fraction zero alone do not end this pass.
                for(unsigned index=0;index<scene.items.size()&&!(props&&winner.trace.allsolid);++index)
                {
                    const auto& item=scene.items[index];
                    if(item.group!=group||(item.kind==Kind::Prop)!=props||!Allowed(item,request.type))continue;
                    if(request.ray.isRay?!item.rayEnabled:!item.hullEnabled)continue;
                    if(!item.contentsKnown)return fail(Status::Unavailable,"unknown-contents");
                    if(!(item.contents&request.mask))continue;
                    if(!backend.Current(scene.version))return fail(Status::Stale,"inactive-backend");
                    if(props&&request.type==TraceType::FilterProps)
                    {
                        const auto filter=backend.FilterProp(item,request.mask);
                        if(!backend.Current(scene.version))return fail(Status::Stale,"invalidated-during-filter");
                        if(filter==Filter::Unavailable)return fail(Status::Unavailable,"prop-filter");
                        if(filter==Filter::Deny)continue;
                        if(filter!=Filter::Allow)return fail(Status::Invalid,"invalid-filter-answer");
                    }
                    Hit candidate;++result.queries;
                    if(!backend.Trace(item,request.ray,group==G::Remote&&!item.querySpace?remote:local,candidate)||!Valid(candidate.trace))
                        return fail(Status::Unavailable,"geometry-query");
                    if(candidate.value.adapted)++result.valueQueries;
                    if(!backend.Current(scene.version))return fail(Status::Stale,"invalidated-during-query");
                    const auto& t=candidate.trace;
                    if(!HitTrace(t)||(group==G::Tube&&(t.startsolid||t.allsolid)))continue;
                    if(!winner.trace.allsolid&&(t.allsolid||t.startsolid||t.fraction<winner.trace.fraction))
                    {
                        if(winner.trace.startsolid)
                        {
                            candidate.trace.startsolid=1;
                            if(winner.trace.left>t.left)
                            {
                                candidate.trace.left=winner.trace.left;
                                std::copy(std::begin(winner.trace.start),std::end(winner.trace.start),std::begin(candidate.trace.start));
                            }
                        }
                        winner=candidate;selected=index;
                    }
                }
            }
            if(!backend.Current(scene.version))return fail(Status::Stale,"invalidated-before-result");
            return Attribute(scene,request,winner,selected,std::move(result));
        }
        catch(...){return fail(Status::Unavailable,"backend-exception");}
    }
    Result Query(const Scene& scene,const Request& request,Backend& backend)
    {
        return TraceStatic(scene,request,backend,true);
    }
    static Result Visit(const Scene& scene,const Request& request,Backend& backend,const Parts& visit,const LinkedParts& linked)
    {
        Result result;
        auto fail=[&](Status status,const char* why){result.status=status;result.reason=why;return result;};
        try
        {
            if(bool(visit)==bool(linked)||!Valid(scene))return fail(Status::Invalid,"invalid-parts");
            std::vector<bool> bound(scene.items.size());
            const unsigned sides=linked?2u:1u;
            std::array<std::vector<bool>,2> read;
            for(unsigned side=0;side<sides;++side)
            {
                const auto& records=scene.props[side];
                if(records.size()>4096)return fail(Status::Invalid,"prop-record-limit");
                std::vector<bool> present(4096);
                for(const auto& record:records)
                {
                    const auto& box=record.bounds;
                    if(record.sourceIndex>=4096||present[record.sourceIndex]||!record.inputPieces||record.inputPieces>512||
                        record.outputPieces>record.inputPieces||!Finite(box.mins)||!Finite(box.maxs))
                        return fail(Status::Invalid,"prop-record");
                    present[record.sourceIndex]=true;
                    for(unsigned k=0;k<3;++k)if(box.mins[k]>box.maxs[k])return fail(Status::Invalid,"prop-bounds");
                    if(!record.outputPieces)
                    {
                        if(record.item!=UINT32_MAX)return fail(Status::Invalid,"removed-prop-model");
                        continue;
                    }
                    if(record.item>=scene.items.size()||bound[record.item])return fail(Status::Invalid,"prop-model");
                    const auto& item=scene.items[record.item];
                    if(item.kind!=Kind::Prop||item.group!=(side?G::Remote:G::World)||item.querySpace!=bool(side)||
                        item.sourceIndex!=record.sourceIndex||!item.contentsKnown)
                        return fail(Status::Invalid,"prop-model-binding");
                    bound[record.item]=true;
                }
                read[side].resize(records.size());
            }
            for(unsigned i=0;i<scene.items.size();++i)
                if(scene.items[i].kind==Kind::Prop&&(linked||scene.items[i].group!=G::Remote)&&!bound[i])
                    return fail(Status::Unavailable,"missing-prop-record");

            auto base=TraceStatic(scene,request,backend,false,bool(linked));
            result.queries=base.queries;result.valueQueries=base.valueQueries;
            result.remoteRelevant=base.remoteRelevant;
            if(base.status!=Status::CompleteStatic)return fail(base.status,base.reason);
            bool valid=true,reading=false;
            // A copied reader must reject late and off-thread calls before
            // touching any references to the owner's stack or scene.
            auto lifetime=std::make_shared<const bool>(true);
            const SideProp trace=[&,owner=std::this_thread::get_id(),token=std::weak_ptr<const bool>(lifetime)]
                (unsigned side,unsigned ordinal,Part& output){
                if(owner!=std::this_thread::get_id()||token.expired())return false;
                if(reading||!valid||side>=sides||ordinal>=read[side].size()||read[side][ordinal]||request.type==TraceType::EntitiesOnly||
                   request.type==TraceType::WorldOnly)return valid=false;
                reading=true;
                struct Exit { bool& value;~Exit(){value=false;} } release{reading};
                read[side][ordinal]=true;
                if(!backend.Current(scene.version)||!valid)return valid=false;
                const auto& record=scene.props[side][ordinal];
                Part next;next.trace=Miss(request.ray);
                if(record.outputPieces)
                {
                    const auto& item=scene.items[record.item];
                    if(item.contents&request.mask)
                    {
                        Hit candidate;++result.queries;
                        if(!backend.Trace(item,request.ray,{},candidate)||!Valid(candidate.trace)||!valid||
                           !backend.Current(scene.version)||!valid)return valid=false;
                        if(candidate.value.adapted)++result.valueQueries;
                        if(HitTrace(candidate.trace))
                        {
                            auto hit=Attribute(scene,request,candidate,record.item,{});
                            if(hit.status!=Status::CompleteStatic)return valid=false;
                            next={hit.trace,std::move(hit.surfaceName),hit.value,side};
                        }
                    }
                }
                output=std::move(next);return true;
            };
            const auto origin=base.selected==UINT32_MAX?UINT32_MAX:
                (scene.items[base.selected].group==G::Remote?1u:0u);
            const Part world{base.trace,std::move(base.surfaceName),base.value,origin};
            const bool completed=linked?linked(world,scene.collision,scene.props,trace):
                visit(world,scene.props[0],[trace](unsigned index,Part& out){return trace(0,index,out);});
            lifetime.reset();
            if(!backend.Current(scene.version))return fail(Status::Stale,"invalidated-during-parts");
            if(!valid||!completed)return fail(Status::Unavailable,"incomplete-parts");
            result.status=Status::PartsVisited;result.reason="parts-visited";return result;
        }
        catch(...){return fail(Status::Unavailable,"parts-exception");}
    }
    Result VisitParts(const Scene& scene,const Request& request,Backend& backend,const Parts& visit)
    {
        return Visit(scene,request,backend,visit,{});
    }
    Result VisitLinkedParts(const Scene& scene,const Request& request,Backend& backend,const LinkedParts& linked)
    {
        return Visit(scene,request,backend,{},linked);
    }
}
