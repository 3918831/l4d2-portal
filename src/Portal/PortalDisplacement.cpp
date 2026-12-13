#include "PortalDisplacement.h"
#include "PortalFloatValue.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <tuple>
namespace PortalDisplacement
{
    bool ResolveValue(const std::vector<PortalStaticGeometry::Triangle>& triangles,unsigned triangle,
        const PortalConvexSweep::Feature& feature,PortalQueryComparisonPolicy::Trace& trace,bool& generated)
    {
        namespace F=PortalFloatValue;namespace C=PortalConvexSweep;
        if(!std::isfinite(trace.fraction)||trace.fraction<0||trace.fraction>1||trace.startsolid>1||trace.allsolid>1)return false;
        if(trace.fraction==1&&!trace.startsolid&&!trace.allsolid){generated=false;return true;}
        if(triangle>=triangles.size())return false;
        if(trace.startsolid||trace.allsolid){generated=false;return true;}
        if(feature.kind==C::Kind::None||!std::isfinite(feature.distance))return false;
        double length=0;for(unsigned i=0;i<3;++i){if(!std::isfinite(feature.normal[i]))return false;length+=feature.normal[i]*feature.normal[i];}
        if(std::fabs(length-1)>.01)return false;
        auto candidate=trace;for(unsigned i=0;i<3;++i)candidate.normal[i]=F::Rounded(feature.normal[i]);candidate.distance=F::Rounded(feature.distance);
        const double x=std::fabs(F::Exact(candidate.normal[0])),y=std::fabs(F::Exact(candidate.normal[1])),z=std::fabs(F::Exact(candidate.normal[2]));
        const unsigned type=x==1?0:y==1?1:z==1?2:x>=y&&x>=z?3:y>=x&&y>=z?4:5;unsigned bits=0;
        for(unsigned i=0;i<3;++i)if(F::Exact(candidate.normal[i])<0)bits|=1u<<i;
        candidate.planeMeta=type|(bits<<8);trace=candidate;generated=feature.kind!=C::Kind::Face;return true;
    }
    bool ResolveTrace(const std::vector<PortalStaticGeometry::Triangle>& triangles,
        const PortalQueryComparisonPolicy::Ray& ray,const PortalGroupGeometry::Pose& pose,PortalQueryComparisonPolicy::Trace& trace)
    {
        namespace G=PortalGroupGeometry;namespace T=PortalStaticGeometry;
        const auto finite=[](G::V v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)
            &&std::fabs(v.x)<1e6&&std::fabs(v.y)<1e6&&std::fabs(v.z)<1e6;};
        if(!std::isfinite(trace.fraction)||trace.fraction<0||trace.fraction>1)return false;
        if(trace.startsolid||trace.allsolid||trace.fraction==1)return true; // no impact plane
        G::V normal{trace.normal[0],trace.normal[1],trace.normal[2]},center{};
        if(triangles.empty()||ray.axis||!finite(normal)||!finite(pose.origin)
            ||std::fabs(G::Dot(normal,normal)-1)>.001)return false;
        for(unsigned a=0;a<3;++a)for(unsigned b=0;b<3;++b)
            if(!finite(pose.rotation.row[a])||std::fabs(G::Dot(pose.rotation.row[a],pose.rotation.row[b])-(a==b?1:0))>1e-5)return false;
        if(G::Dot(pose.rotation.row[0],G::Cross(pose.rotation.row[1],pose.rotation.row[2]))<.99999)return false;
        T::Box box;double hullSupport=0;
        for(unsigned a=0;a<3;++a)
        {
            if(!std::isfinite(ray.start[a])||!std::isfinite(ray.delta[a])||!std::isfinite(ray.extents[a])||ray.extents[a]<0)return false;
            center[a]=double(ray.start[a])+double(ray.delta[a])*trace.fraction;
            box.mins[a]=center[a]-ray.extents[a]-.125;box.maxs[a]=center[a]+ray.extents[a]+.125;
            hullSupport+=std::fabs(normal[a])*ray.extents[a];
        }
        bool found=false;double selected=0;
        for(auto triangle:triangles)
        {
            for(auto& point:triangle.points){if(!finite(point))return false;point=G::Add(G::Apply(pose.rotation,point),pose.origin);}
            const auto relation=T::Intersects(triangle,box);
            if(relation==T::Intersection::Unavailable)return false;
            if(relation==T::Intersection::Disjoint)continue;
            // Face, edge and vertex contacts all have a supporting plane in
            // the returned native normal. Never use the swept hull center as d.
            const double distance=std::max({G::Dot(normal,triangle.points[0]),G::Dot(normal,triangle.points[1]),G::Dot(normal,triangle.points[2])});
            if(std::fabs(G::Dot(normal,center)-distance-hullSupport)>.125)continue;
            if(found&&std::fabs(distance-selected)>1e-4)return false;
            selected=distance;found=true;
        }
        if(!found)return false;
        trace.distance=float(selected);return true;
    }
    Result Build(const std::vector<PortalStaticGeometry::Triangle>& triangles,bool complete,PortalGroupGeometry::Group group)
    {
        Result result;
        if(!complete||(group!=PortalGroupGeometry::World&&group!=PortalGroupGeometry::Remote)||triangles.size()>65535)return result;
        using Key=std::tuple<std::uint64_t,unsigned,unsigned,unsigned,int>;
        std::map<Key,unsigned> groups;std::set<std::pair<std::uint64_t,unsigned>> identities;
        for(const auto& t:triangles)
        {
            const auto traceFlags=TraceFlags(t.triangleFlags);
            const int surface=(traceFlags&0x10)?t.surfaceBack:t.surface;
            if(t.source>UINT32_MAX||surface<0||surface>INT16_MAX||t.triangleFlags>UINT16_MAX
                ||!identities.emplace(t.source,t.primitive).second
                ||PortalStaticGeometry::Intersects(t,{{-999999,-999999,-999999},{999999,999999,999999}})==PortalStaticGeometry::Intersection::Unavailable)return {};
            const Key key{t.source,t.contents,t.flags,t.triangleFlags,surface};
            auto found=groups.find(key);
            if(found==groups.end())
            {
                if(result.batches.size()>=2048)return {};
                found=groups.emplace(key,unsigned(result.batches.size())).first;
                Batch batch;auto& item=batch.item;
                item.kind=PortalStaticQuery::Kind::Displacement;item.group=group;item.sourceIndex=unsigned(t.source);
                item.contentsKnown=true;item.contents=t.contents;item.rayEnabled=!(t.flags&8);item.hullEnabled=!(t.flags&4);
                item.surfaces.push_back({true,"**displacement**",std::uint16_t(surface),0,traceFlags});
                result.batches.push_back(std::move(batch));
            }
            result.batches[found->second].triangles.push_back(t);
        }
        result.ready=true;result.reason="complete-triangle-batches";return result;
    }
}
