#pragma once
#include "PortalQueryConsumers.h"
#include <cmath>
#include <set>

// Finite diagnostic requests, not a terrain collision algorithm. Each selected
// source supplies ray/hull descent, shallow/deep boxes and below-surface points.
namespace PortalTerrainOracle
{
    struct Case
    {
        std::uint64_t source=0;
        unsigned primitive=0,kind=0;
        PortalQueryComparisonPolicy::Ray ray;
    };
    inline std::vector<Case> Plan(const std::vector<PortalStaticGeometry::Triangle>& triangles,
        const PortalStaticGeometry::Box& bounds,PortalQueryComparisonPolicy::Word mask)
    {
        namespace G=PortalGroupGeometry;std::vector<Case> result;std::set<std::uint64_t> sources;
        const auto finite=[](G::V v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)
            &&std::fabs(v.x)<1e6&&std::fabs(v.y)<1e6&&std::fabs(v.z)<1e6;};
        if(!finite(bounds.mins)||!finite(bounds.maxs))return result;
        for(unsigned a=0;a<3;++a)if(bounds.mins[a]>=bounds.maxs[a])return result;
        for(const auto& t:triangles)
        {
            if(sources.size()==2)break;
            if(!(t.contents&mask)||(t.flags&(4|8))||sources.count(t.source)
                ||!finite(t.points[0])||!finite(t.points[1])||!finite(t.points[2]))continue;
            const auto normal=G::Cross(G::Add(t.points[1],G::Scale(t.points[0],-1)),G::Add(t.points[2],G::Scale(t.points[0],-1)));
            const auto length=std::sqrt(G::Dot(normal,normal));
            if(length<1e-6||std::fabs(normal.z)<.5*length)continue; // diagnostic vertical sweeps only
            const auto center=G::Scale(G::Add(G::Add(t.points[0],t.points[1]),t.points[2]),1./3.);
            std::vector<Case> sourceCases;bool inside=true;
            for(unsigned kind=0;kind<6;++kind)
            {
                PortalQueryConsumers::Sweep sweep;
                const double height=kind<2?32:kind==2?2:kind==3?-64:kind==4?-2:-16;
                sweep.start={float(center.x),float(center.y),float(center.z+height)};
                sweep.end=sweep.start;if(kind<2)sweep.end.z=float(center.z-32);
                if(kind&&kind<4){sweep.mins={-8,-8,-8};sweep.maxs={8,8,8};}
                Case c;c.source=t.source;c.primitive=t.primitive;c.kind=kind;
                if(!PortalQueryConsumers::MakeRay(sweep,c.ray)){inside=false;break;}
                for(unsigned a=0;a<3;++a)
                {
                    const double start=c.ray.start[a],end=start+c.ray.delta[a],radius=c.ray.extents[a]+.125;
                    if(start-radius<bounds.mins[a]||start+radius>bounds.maxs[a]
                        ||end-radius<bounds.mins[a]||end+radius>bounds.maxs[a])inside=false;
                }
                sourceCases.push_back(c);
            }
            if(inside){sources.insert(t.source);result.insert(result.end(),sourceCases.begin(),sourceCases.end());}
        }
        return result;
    }
}
