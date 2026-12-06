#include "PortalQueryComparisonPolicy.h"
#include <cmath>
#include <algorithm>
namespace PortalQueryComparisonPolicy
{
namespace B=PortalBspQuery;
static bool FinitePlane(const B::Plane& p)
{
    const float n=p.normal.x*p.normal.x+p.normal.y*p.normal.y+p.normal.z*p.normal.z;
    return std::isfinite(n) && n>0.99f && n<1.01f && std::isfinite(p.distance);
}
bool Planes(const B::BrushGeometryView& g,unsigned index,std::vector<B::Plane>& out)
{
    out.clear();
    if(!g.brushes || index>=g.brushCount) return false;
    const auto& b=g.brushes[index];
    if(b.sideCount==B::kBoxBrushSideCount)
    {
        if(!g.boxBrushes || b.firstSide>=g.boxBrushCount) return false;
        const auto& box=g.boxBrushes[b.firstSide];
        const float lo[]={box.mins.x,box.mins.y,box.mins.z},hi[]={box.maxs.x,box.maxs.y,box.maxs.z};
        for(unsigned i=0;i<3;i++) if(!std::isfinite(lo[i]) || !std::isfinite(hi[i]) || lo[i]>=hi[i]) return false;
        out={{{1,0,0},hi[0]},{{-1,0,0},-lo[0]},{{0,1,0},hi[1]},{{0,-1,0},-lo[1]},{{0,0,1},hi[2]},{{0,0,-1},-lo[2]}};
        return true;
    }
    if(!b.sideCount || b.sideCount>256 || !g.brushSides || !g.planes
        || b.firstSide>g.brushSideCount || b.sideCount>g.brushSideCount-b.firstSide) return false;
    for(unsigned i=0;i<b.sideCount;i++)
    {
        const auto& side=g.brushSides[b.firstSide+i];
        if(!side.hasPlane || side.planeIndex>=g.planeCount || !FinitePlane(g.planes[side.planeIndex])) return false;
        out.push_back(g.planes[side.planeIndex]);
    }
    return true;
}
static float Distance(const B::Plane& p,const Region& r)
{ return p.normal.x*r.center.x+p.normal.y*r.center.y+p.normal.z*r.center.z-p.distance; }
bool CaptureGeometry(const B::BrushGeometryView& view,unsigned brush,const Vec& center,GeometrySnapshot& out)
{
    out={};
    if(!std::isfinite(center.x) || !std::isfinite(center.y) || !std::isfinite(center.z)) return false;
    GeometrySnapshot next;
    if(!Planes(view,brush,next.planes) || next.planes.size()<4) return false;
    const auto& source=view.brushes[brush];
    next.brush=brush; next.contents=static_cast<Word>(source.contents); next.firstSide=source.firstSide;
    next.box=source.sideCount==B::kBoxBrushSideCount;
    for(unsigned i=0;i<next.planes.size();i++)
    {
        const auto& p=next.planes[i];
        const float d=p.distance-p.normal.x*center.x-p.normal.y*center.y-p.normal.z*center.z;
        if(!std::isfinite(d)) return false;
        next.nativePlanes.insert(next.nativePlanes.end(),{p.normal.x,p.normal.y,p.normal.z,d});
        next.planeIndices.push_back(next.box?-1:static_cast<int>(view.brushSides[source.firstSide+i].planeIndex));
        next.sideIndices.push_back(next.box?-1:source.firstSide+i);
    }
    out=std::move(next); return true;
}
static float Radius(const B::Plane& p,const Region& r)
{ return std::fabs(p.normal.x)*r.half.x+std::fabs(p.normal.y)*r.half.y+std::fabs(p.normal.z)*r.half.z; }
Candidates Collect(const B::BspView& b,const Region& r,unsigned limit)
{
    Candidates result;
    if(!b.tree.nodes || !b.tree.planes || !b.leaves || !b.leafBrushes || !b.geometry.brushes
        || b.tree.rootNodeIndex<0 || static_cast<std::size_t>(b.tree.rootNodeIndex)>=b.tree.nodeCount) return result;
    std::vector<int> stack{b.tree.rootNodeIndex};
    std::vector<bool> visited(b.tree.nodeCount,false),seen(b.geometry.brushCount,false);
    std::vector<B::Plane> planes;
    while(!stack.empty())
    {
        const int child=stack.back(); stack.pop_back();
        if(child>=0)
        {
            if(static_cast<std::size_t>(child)>=b.tree.nodeCount || visited[child]) return result;
            visited[child]=true; const auto& n=b.tree.nodes[child];
            if(n.planeIndex>=b.tree.planeCount) return result;
            const auto& p=b.tree.planes[n.planeIndex]; if(!FinitePlane(p)) return result;
            const float d=Distance(p,r),radius=Radius(p,r);
            if(d>=-radius) stack.push_back(n.frontChild);
            if(d<=radius) stack.push_back(n.backChild);
            continue;
        }
        const auto leafIndex=-1LL-static_cast<long long>(child);
        if(leafIndex<0 || static_cast<std::size_t>(leafIndex)>=b.leafCount) return result;
        const auto& leaf=b.leaves[static_cast<std::size_t>(leafIndex)];
        if(leaf.firstLeafBrush>b.leafBrushCount || leaf.leafBrushCount>b.leafBrushCount-leaf.firstLeafBrush) return result;
        for(unsigned i=0;i<leaf.leafBrushCount;i++)
        {
            const unsigned brush=b.leafBrushes[leaf.firstLeafBrush+i];
            if(brush>=seen.size()) return result;
            if(seen[brush]) continue;
            seen[brush]=true;
            if(!b.geometry.brushes[brush].contents) continue;
            if(!Planes(b.geometry,brush,planes)) { result.reason="invalid-brush"; return result; }
            bool outside=false;
            for(const auto& p:planes) if(Distance(p,r)>Radius(p,r)) { outside=true; break; }
            if(outside) continue;
            if(result.brushes.size()==limit) { result.reason="candidate-limit"; return result; }
            result.brushes.push_back(brush);
        }
    }
    result.ok=true; result.reason="ok"; return result;
}
bool Inside(const Ray& ray,const Region& r)
{
    return InspectRegion(ray,r).eligibility==Eligibility::Inside;
}
RegionCheck InspectRegion(const Ray& ray,const Region& r)
{
    RegionCheck result;
    if(ray.axis) { result.eligibility=Eligibility::Unsupported; return result; }
    if(ray.isRay>1 || ray.swept>1) return result;
    const float c[]={r.center.x,r.center.y,r.center.z},h[]={r.half.x,r.half.y,r.half.z};
    float margin[3]{};
    bool inside=true;
    for(unsigned i=0;i<3;i++)
    {
        if(!std::isfinite(ray.start[i]) || !std::isfinite(ray.delta[i]) || !std::isfinite(ray.extents[i])
            || !std::isfinite(ray.offset[i]) || ray.extents[i]<0 || !std::isfinite(c[i]) || !std::isfinite(h[i]) || h[i]<0) return result;
        const float a=ray.start[i]-c[i],z=a+ray.delta[i];
        if(!std::isfinite(a) || !std::isfinite(z)) return result;
        margin[i]=std::min(h[i]+(std::min(a,z)-ray.extents[i]),h[i]-(std::max(a,z)+ray.extents[i]));
        if(!std::isfinite(margin[i])) return result;
        inside=inside && margin[i]>=0;
    }
    result.margin={margin[0],margin[1],margin[2]}; result.validMargin=true;
    result.eligibility=inside?Eligibility::Inside:Eligibility::Outside; return result;
}
Role Classify(Word domain,Word rva)
{ return RoleForSite(ClassifySite(domain,rva)); }
Site ClassifySite(Word domain,Word rva)
{
    if(domain==1)
    {
        const Word callers[]={0xf56c4,0xf56e3,0xf5777,0xf579e,0xf5191,0xf5268,0xf533a,0xf540f,0xf5835,0x3d3f1,0x2a7cf9};
        for(unsigned i=0;i<sizeof(callers)/sizeof(callers[0]);i++) if(rva==callers[i]) return static_cast<Site>(i);
    }
    if(domain==2)
    {
        const Word callers[]={0xff454,0xff473,0xff507,0xff52e,0x101011,0x1010e8,0x1011ba,0x10128f,0xff655,0x64e61};
        for(unsigned i=0;i<sizeof(callers)/sizeof(callers[0]);i++) if(rva==callers[i]) return static_cast<Site>(i);
    }
    return Site::Other;
}
Role RoleForSite(Site site)
{
    const auto s=static_cast<unsigned>(site);
    if(s<2) return Role::BBox;
    if(s<4) return Role::Hull;
    if(s<8) return Role::Ground;
    return site==Site::Position?Role::Position:Role::Other;
}
const char* SiteName(Site site)
{
    const char* names[]={"bbox-list","bbox-direct","hull-list","hull-direct","ground-0","ground-1","ground-2","ground-3","position","utility-hull","server-loop","other"};
    const auto i=static_cast<unsigned>(site); return i<kSites?names[i]:"invalid";
}
unsigned SiteLimit(Site site)
{
    const unsigned limits[]={64,64,64,64,32,32,32,32,128,32,32,32};
    const auto i=static_cast<unsigned>(site); return i<kSites?limits[i]:0;
}
Selection Sampler::Take(Word domain,Site site,Eligibility eligibility)
{
    const unsigned s=static_cast<unsigned>(site),r=static_cast<unsigned>(RoleForSite(site));
    if(domain<1 || domain>2 || s>=kSites) return Selection::Invalid;
    auto& c=sites[domain-1][s]; ++c.seen; ++seen[domain-1][r];
    if(eligibility==Eligibility::Outside) { ++c.outside; return Selection::Outside; }
    if(eligibility==Eligibility::Unsupported) { ++c.unsupported; return Selection::Unsupported; }
    if(eligibility!=Eligibility::Inside) { ++c.invalid; return Selection::Invalid; }
    ++c.inside;
    if(c.sampled>=SiteLimit(site)) { ++c.limit; return Selection::Limit; }
    if(site!=Site::Position && (c.inside-1)%8) { ++c.stride; return Selection::Stride; }
    ++c.sampled; ++sampled[domain-1][r]; return Selection::Sample;
}
void Reduction::Add(const Trace& t,unsigned brush)
{
    anyStart=anyStart || t.startsolid; anyAll=anyAll || t.allsolid;
    if(t.fraction<nearest.fraction || (selected<0 && (t.startsolid || t.allsolid)))
    { nearest=t; selected=static_cast<int>(brush); }
}
}
