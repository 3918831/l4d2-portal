#include "PortalGroupPolicy.h"
#include <cmath>
#include <algorithm>
namespace PortalGroupPolicy
{
bool Hit(const Q::Trace& t){return t.fraction<1 || t.startsolid || t.allsolid;}
static bool Covered(const std::array<G::V,8>& corners,const G::Frame& frame,bool wall)
{
    G::V lo,hi;G::CollectionBounds(frame,wall,lo,hi);
    const auto forward=G::Apply(G::Rotation(frame.angles),{1,0,0});double distances[8];
    auto inside=[&](G::V p){for(unsigned i=0;i<3;i++)if(p[i]<lo[i]-1e-6 || p[i]>hi[i]+1e-6)return false;return true;};
    for(unsigned i=0;i<8;i++)
    {
        const double depth=G::Dot(forward,G::Add(corners[i],G::Scale(frame.center,-1)));
        distances[i]=wall?-depth-.01:depth-.1;
        if(distances[i]>=0 && !inside(corners[i]))return false;
    }
    // Clipping a convex box by one halfspace adds vertices only on its twelve edges.
    for(unsigned i=0;i<8;i++)for(unsigned axis=0;axis<3;axis++)if(!(i&(1u<<axis)))
    {
        unsigned j=i|(1u<<axis);double a=distances[i],b=distances[j];
        if((a<0)==(b<0))continue;
        auto p=G::Add(corners[i],G::Scale(G::Add(corners[j],G::Scale(corners[i],-1)),a/(a-b)));
        if(!inside(p))return false;
    }
    return true; // empty intersection is covered too
}
unsigned CoverageGaps(const Q::Ray& ray,const G::Frame& entry,const G::Frame& exit,bool remoteRelevant)
{
    G::V lo,hi;
    for(unsigned i=0;i<3;i++)
    {
        if(!std::isfinite(ray.start[i]) || !std::isfinite(ray.delta[i]) || !std::isfinite(ray.extents[i]) || ray.extents[i]<0)return 7;
        const double a=ray.start[i],b=a+ray.delta[i],r=ray.extents[i]+.125;
        lo[i]=std::min(a,b)-r;hi[i]=std::max(a,b)+r;
    }
    std::array<G::V,8> corners;
    for(unsigned i=0;i<8;i++)for(unsigned axis=0;axis<3;axis++)corners[i][axis]=(i&(1u<<axis))?hi[axis]:lo[axis];
    unsigned gaps=(Covered(corners,entry,false)?0:1)|(Covered(corners,entry,true)?0:2);
    if(remoteRelevant)
    {
        const auto pose=G::Link(exit,entry);
        for(auto& p:corners)p=G::Add(G::Apply(pose.rotation,p),pose.origin);
        if(!Covered(corners,exit,false))gaps|=4;
    }
    return gaps;
}
Attribution Locate(const std::vector<G::Piece>& pieces,const Q::Ray& ray,const Q::Trace& trace)
{
    Attribution out;
    if(!Hit(trace) || trace.startsolid || trace.allsolid || !std::isfinite(trace.fraction))return out;
    G::V center{},normal{trace.normal[0],trace.normal[1],trace.normal[2]};
    for(unsigned i=0;i<3;i++)center[i]=ray.start[i]+ray.delta[i]*trace.fraction;
    if(std::fabs(G::Dot(normal,normal)-1)>.01)return out;
    for(unsigned i=0;i<pieces.size();i++)
    {
        const auto& piece=pieces[i];bool overlaps=true;
        for(const auto& p:piece.planes)
        {
            double support=0;for(unsigned k=0;k<3;k++)support+=std::fabs(p.normal[k])*ray.extents[k];
            if(G::Dot(p.normal,center)-p.distance-support>.125){overlaps=false;break;}
        }
        if(!overlaps)continue;
        for(unsigned j=0;j<piece.planes.size();j++)
        {
            const auto& p=piece.planes[j];double support=0;for(unsigned k=0;k<3;k++)support+=std::fabs(p.normal[k])*ray.extents[k];
            if(G::Dot(p.normal,normal)<.9999 || std::fabs(G::Dot(p.normal,center)-p.distance-support)>.125)continue;
            if(out.count==out.pieces.size()){out.overflow=true;return out;}
            out.pieces[out.count]=i;out.planes[out.count++]=j;
        }
    }
    return out; // geometric candidates only; native bevel/overlap normals may have no source face
}
Selected Select(const Q::Ray& ray,const std::array<Q::Trace,G::Count>& traces,const std::array<bool,G::Count>& present,const Metadata& metadata)
{
    Selected out;out.trace.fraction=2;out.trace.startsolid=out.trace.allsolid=1;
    auto take=[&](unsigned group){out.trace=traces[group];out.group=static_cast<int>(group);};
    if(present[G::World]) take(G::World);
    if(present[G::Tube] && !traces[G::Tube].startsolid && traces[G::Tube].fraction<out.trace.fraction) take(G::Tube);
    if(present[G::Wall] && traces[G::Wall].fraction<out.trace.fraction) take(G::Wall);
    out.inHole=present[G::Hole] && Hit(traces[G::Hole]);
    if(out.inHole && present[G::Remote] && traces[G::Remote].fraction<out.trace.fraction) take(G::Remote);
    if(out.trace.fraction>1)
    {
        out.trace={};out.group=-1;
        // This fallback follows the researched Portal contract, including its offset sign.
        for(unsigned i=0;i<3;i++){out.trace.start[i]=ray.start[i]-ray.offset[i];out.trace.end[i]=out.trace.start[i]+ray.delta[i];}
    }
    else if(metadata.valid)
    {
        out.trace.contents=metadata.trace.contents;out.trace.surface=metadata.trace.surface;
        out.trace.surfaceProps=metadata.trace.surfaceProps;out.trace.surfaceFlags=metadata.trace.surfaceFlags;
        out.trace.entity=metadata.trace.entity;out.metadataAvailable=true;
    }
    return out;
}
bool Lifecycle::Prepare(){if(poisoned || stage!=Stage::Idle)return false;stage=Stage::Prepared;return true;}
bool Lifecycle::Begin(unsigned e,unsigned g,unsigned t)
{if(poisoned || stage!=Stage::Prepared || !e || !t)return false;epoch=e;generation=g;thread=t;stage=Stage::Active;return true;}
Gate Lifecycle::Query(unsigned e,unsigned g,unsigned t,bool pair)const
{
    if(poisoned)return Gate::Poisoned;if(stage!=Stage::Active)return Gate::Inactive;
    if(e!=epoch)return Gate::WrongEpoch;if(t!=thread)return Gate::WrongThread;
    if(g!=generation || !pair)return Gate::Invalidated;return Gate::Allowed;
}
bool Lifecycle::Stop(){if(stage!=Stage::Active && stage!=Stage::Prepared)return false;stage=Stage::Pending;return true;}
void Lifecycle::Saved(bool success){if(success && stage==Stage::Pending)stage=Stage::Idle;}
}
