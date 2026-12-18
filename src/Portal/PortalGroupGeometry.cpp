#include "PortalGroupGeometry.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <limits>
namespace PortalGroupGeometry
{
namespace { constexpr double eps=1e-7,pi=3.14159265358979323846; }
V Add(V a,V b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
V Scale(V a,double k){return {a.x*k,a.y*k,a.z*k};}
double Dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
V Cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
V Apply(const M& m,V v){return {Dot(m.row[0],v),Dot(m.row[1],v),Dot(m.row[2],v)};}
static M Transpose(const M& m){M r;for(unsigned i=0;i<3;i++)for(unsigned j=0;j<3;j++)r.row[i][j]=m.row[j][i];return r;}
static M Mul(const M& a,const M& b){M r;auto t=Transpose(b);for(unsigned i=0;i<3;i++)for(unsigned j=0;j<3;j++)r.row[i][j]=Dot(a.row[i],t.row[j]);return r;}
static double Max(V v){return std::max({std::fabs(v.x),std::fabs(v.y),std::fabs(v.z)});}
static bool Finite(V v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)&&Max(v)<1e6;}
static Vertex Float(V v){return {float(v.x),float(v.y),float(v.z)};}
M Rotation(V angles)
{
    auto a=Scale(angles,pi/180);double sp=std::sin(a.x),cp=std::cos(a.x),sy=std::sin(a.y),cy=std::cos(a.y),sr=std::sin(a.z),cr=std::cos(a.z);
    return {{{cp*cy,sr*sp*cy-cr*sy,cr*sp*cy+sr*sy},{cp*sy,sr*sp*sy+cr*cy,cr*sp*sy-sr*cy},{-sp,sr*cp,cr*cp}}};
}
V Frame::Point(V p)const{return Add(Apply(Rotation(angles),p),center);}
static V Angles(const M& m)
{
    const double xy=std::hypot(m.row[0].x,m.row[1].x);
    return Scale({std::atan2(-m.row[2].x,xy),xy>1e-6?std::atan2(m.row[1].x,m.row[0].x):std::atan2(-m.row[0].y,m.row[1].y),xy>1e-6?std::atan2(m.row[2].y,m.row[2].z):0},180/pi);
}
Pose Link(const Frame& entry,const Frame& exit)
{
    Pose p;M flip{{{-1,0,0},{0,-1,0},{0,0,1}}};p.rotation=Mul(Mul(Rotation(entry.angles),flip),Transpose(Rotation(exit.angles)));
    p.origin=Add(entry.center,Scale(Apply(p.rotation,exit.center),-1));p.angles=Angles(p.rotation);return p;
}
Pose Compose(const Pose& outer,const Pose& inner)
{
    Pose p;p.rotation=Mul(outer.rotation,inner.rotation);p.origin=Add(outer.origin,Apply(outer.rotation,inner.origin));
    p.angles=Angles(p.rotation);return p;
}
bool Contains(const Piece& p,V v){for(const auto& x:p.planes)if(Dot(x.normal,v)>x.distance+eps)return false;return true;}
static bool Bounded(const Piece& p)
{
    std::vector<V> n{{1,0,0},{0,1,0},{0,0,1}};for(const auto& x:p.planes)n.push_back(x.normal);
    auto directions=n;for(unsigned i=0;i<n.size();i++)for(unsigned j=i+1;j<n.size();j++)directions.push_back(Cross(n[i],n[j]));
    for(V d:directions)
    {
        double length=std::sqrt(Dot(d,d));if(length<1e-10)continue;
        for(int s:{-1,1}){auto u=Scale(d,s/length);bool open=true;for(const auto& plane:p.planes)if(Dot(plane.normal,u)>1e-10){open=false;break;}if(open)return false;}
    }
    return true;
}
Result Make(Piece& p)
{
    p.points.clear();p.vertices.clear();p.lines.clear();p.refs.clear();p.polygons.clear();
    if(p.planes.size()<4 || p.planes.size()>64 || !p.contents)return Result::Unavailable;
    for(auto& x:p.planes)
    {
        if(!Finite(x.normal)||std::fabs(Dot(x.normal,x.normal)-1)>1e-4||!std::isfinite(x.distance)||std::fabs(x.distance)>=1e6)return Result::Unavailable;
        x.normal={float(x.normal.x),float(x.normal.y),float(x.normal.z)};x.distance=float(x.distance);
    }
    if(!Bounded(p))return Result::Unavailable;
    for(unsigned i=0;i<p.planes.size();i++)for(unsigned j=i+1;j<p.planes.size();j++)for(unsigned k=j+1;k<p.planes.size();k++)
    {
        const auto &a=p.planes[i],&b=p.planes[j],&c=p.planes[k];auto bc=Cross(b.normal,c.normal);double det=Dot(a.normal,bc);if(std::fabs(det)<1e-12)continue;
        V v=Scale(Add(Add(Scale(bc,a.distance),Scale(Cross(c.normal,a.normal),b.distance)),Scale(Cross(a.normal,b.normal),c.distance)),1/det);
        if(!Contains(p,v))continue;
        // Nearly parallel, non-adjacent planes may intersect far OUTSIDE an
        // otherwise small bounded polyhedron. Only retained vertices consume
        // the coordinate budget; do not reject a measured 24-edge contour for
        // an irrelevant exterior intersection. Interior/nonfinite stays closed.
        if(!Finite(v))return Result::Unavailable;
        bool duplicate=false;for(V old:p.points)if(Max(Add(v,Scale(old,-1)))<=eps){duplicate=true;break;}
        if(!duplicate){p.points.push_back(v);if(p.points.size()>256)return Result::Unavailable;}
    }
    if(p.points.size()<4)return Result::Empty;
    // Plane intersections are doubles, but the native polyhedron stores
    // floats. Keep the original incidences until each face has been remapped.
    // ssv1 brush 18 otherwise sends four zero-length edges to VPhysics.
    std::vector<V> intersections;
    intersections.swap(p.points);
    std::vector<Vertex> vertices;
    vertices.reserve(intersections.size());
    p.points.reserve(intersections.size());
    std::array<unsigned,256> index{};
    for(unsigned i=0;i<intersections.size();++i)
    {
        const auto v=Float(intersections[i]);
        unsigned j=0;
        for(;j<vertices.size();++j)
        {
            const auto& old=vertices[j];
            if(v.x==old.x&&v.y==old.y&&v.z==old.z)break;
        }
        index[i]=j;
        if(j==vertices.size())
        {
            vertices.push_back(v);
            p.points.push_back(intersections[i]);
        }
    }
    if(p.points.size()<4)return Result::Unavailable;
    double volume=0;
    for(unsigned i=1;i<p.points.size()&&volume<1e-8;i++)for(unsigned j=i+1;j<p.points.size()&&volume<1e-8;j++)for(unsigned k=j+1;k<p.points.size()&&volume<1e-8;k++)
        volume=std::max(volume,std::fabs(Dot(Add(p.points[i],Scale(p.points[0],-1)),Cross(Add(p.points[j],Scale(p.points[0],-1)),Add(p.points[k],Scale(p.points[0],-1))))));
    if(volume<=1e-18)return Result::Empty;if(volume<1e-8)return Result::Unavailable;
    std::vector<Plane> active;
    std::map<std::pair<unsigned,unsigned>,unsigned> edges;std::vector<unsigned> directions,uses;
    for(const auto& plane:p.planes)
    {
        std::vector<unsigned> face;V center{};
        for(unsigned i=0;i<intersections.size();++i)
        {
            if(std::fabs(Dot(plane.normal,intersections[i])-plane.distance)>eps)continue;
            const auto vertex=index[i];
            if(std::find(face.begin(),face.end(),vertex)!=face.end())continue;
            face.push_back(vertex);center=Add(center,p.points[vertex]);
        }
        if(face.size()<3)continue;
        bool duplicate=false;for(const auto& old:active)if(Max(Add(plane.normal,Scale(old.normal,-1)))<1e-8 && std::fabs(plane.distance-old.distance)<eps){duplicate=true;break;}
        if(duplicate)continue;
        active.push_back(plane);
        center=Scale(center,1.0/face.size());V u=Add(p.points[face[0]],Scale(center,-1));u=Scale(u,1/std::sqrt(Dot(u,u)));V v=Cross(plane.normal,u);
        std::sort(face.begin(),face.end(),[&](unsigned a,unsigned b){auto x=Add(p.points[a],Scale(center,-1)),y=Add(p.points[b],Scale(center,-1));return std::atan2(Dot(x,v),Dot(x,u))>std::atan2(Dot(y,v),Dot(y,u));});
        p.polygons.push_back({std::uint16_t(p.refs.size()),std::uint16_t(face.size()),Float(plane.normal)});
        for(unsigned i=0;i<face.size();i++)
        {
            unsigned a=face[i],b=face[(i+1)%face.size()];auto key=std::make_pair(std::min(a,b),std::max(a,b));
            if(!edges.count(key)){edges[key]=unsigned(p.lines.size());p.lines.push_back({{std::uint16_t(key.first),std::uint16_t(key.second)}});uses.push_back(0);directions.push_back(0);}
            unsigned edge=edges[key],end=b==key.second?1:0;p.refs.push_back({std::uint16_t(edge),std::uint8_t(end),0});++uses[edge];directions[edge]|=1u<<end;
        }
    }
    if(p.points.size()+p.polygons.size()!=p.lines.size()+2 || p.refs.size()>=65536)return Result::Unavailable;
    for(unsigned i=0;i<uses.size();i++)if(uses[i]!=2 || directions[i]!=3)return Result::Unavailable;
    p.planes=std::move(active);
    p.vertices=std::move(vertices);
    return Result::Ok;
}
Piece Box(V lo,V hi,int brush,Cut cut)
{
    Piece p;p.brush=brush;if(!Finite(lo)||!Finite(hi)||lo.x>=hi.x||lo.y>=hi.y||lo.z>=hi.z)return p;
    for(unsigned i=0;i<3;i++){V n{};n[i]=1;Source a{brush,-1,-1,int(i*2),cut},b{brush,-1,-1,int(i*2+1),cut};p.planes.push_back({n,hi[i],a});p.planes.push_back({Scale(n,-1),-lo[i],b});}
    Make(p);return p;
}
Result Transform(Piece& p,const M& m,V translation)
{
    if(!Finite(translation))return Result::Unavailable;
    for(unsigned i=0;i<3;i++)for(unsigned j=0;j<3;j++)if(!Finite(m.row[i])||std::fabs(Dot(m.row[i],m.row[j])-(i==j?1:0))>1e-5)return Result::Unavailable;
    if(Dot(m.row[0],Cross(m.row[1],m.row[2]))<.99999)return Result::Unavailable;
    for(auto& plane:p.planes){auto n=Apply(m,plane.normal);plane.distance+=Dot(n,translation);plane.normal=n;}return Make(p);
}
Result Clip(const Piece& p,const std::vector<Plane>& planes,Piece& out)
{out=p;out.planes.insert(out.planes.end(),planes.begin(),planes.end());return Make(out);}
void Bounds(const Piece& p,V& lo,V& hi)
{lo={1e30,1e30,1e30};hi=Scale(lo,-1);for(V x:p.points)for(unsigned i=0;i<3;i++){lo[i]=std::min(lo[i],x[i]);hi[i]=std::max(hi[i],x[i]);}}
static void FrameBounds(const Frame& f,V low,V high,V& lo,V& hi)
{lo={1e30,1e30,1e30};hi=Scale(lo,-1);for(unsigned bits=0;bits<8;bits++){V p;for(unsigned i=0;i<3;i++)p[i]=(bits&(1u<<i))?high[i]:low[i];p=f.Point(p);for(unsigned i=0;i<3;i++){lo[i]=std::min(lo[i],p[i]);hi[i]=std::max(hi[i],p[i]);}}}
void CandidateBounds(const Frame& f,V& lo,V& hi){FrameBounds(f,{-100,-200,-200},{200,200,200},lo,hi);}
void CollectionBounds(const Frame& f,bool wall,V& lo,V& hi)
{if(wall)FrameBounds(f,{-100,-200,-200},{0,200,200},lo,hi);else FrameBounds(f,{0,-100,-126},{200,100,126},lo,hi);}
static bool Candidate(const Piece& p,const Frame& f,V low,V high)
{V lo,hi,a,b;FrameBounds(f,low,high,lo,hi);Bounds(p,a,b);for(unsigned i=0;i<3;i++)if(a[i]>hi[i]+eps||b[i]<lo[i]-eps)return false;return true;}
static std::vector<Plane> Cuts(const Frame& f,V lo,V hi,Cut kind,bool sides)
{auto p=Box(lo,hi,-1,kind);if(Transform(p,Rotation(f.angles),f.center)!=Result::Ok)return {};auto result=p.planes;if(sides)result.erase(result.begin(),result.begin()+2);return result;}
Groups BuildGroups(const std::vector<Piece>& input,const Frame& f,bool simulateWall)
{
    Groups g;g.reason="invalid-geometry";if(!Finite(f.center)||!Finite(f.angles))return g;
    auto m=Rotation(f.angles);V forward{m.row[0].x,m.row[1].x,m.row[2].x};double d=Dot(forward,f.center);
    std::vector<Plane> front{{Scale(forward,-1),-d-.1,{-1,-1,-1,-1,Cut::WorldFront}}},back{{forward,d-.01,{-1,-1,-1,-1,Cut::WallBack}}};
    std::vector<Piece> pending;
    auto add=[&](const Piece& p,const std::vector<Plane>& cuts,std::vector<Piece>& out){Piece part;auto r=Clip(p,cuts,part);if(r==Result::Ok)out.push_back(std::move(part));return r!=Result::Unavailable && out.size()<=512;};
    for(const auto& p:input)
    {
        if(p.points.empty()||p.vertices.empty())return g;
        if((p.contents&0x3400b) && Candidate(p,f,{0,-100,-126},{200,100,126}) && !add(p,front,g.values[World]))return g;
        if(simulateWall && (p.contents&0x400b) && Candidate(p,f,{-100,-200,-200},{0,200,200}) && !add(p,back,pending))return g;
    }
    auto sides=Cuts(f,{-2000,-32.1,-54.1},{2000,32.1,54.1},Cut::HoleSides,true);if(sides.size()!=4)return g;
    for(int i=int(pending.size())-1;i>=0;i--){Piece p;auto r=Clip(pending[i],sides,p);if(r==Result::Unavailable)return g;if(r==Result::Empty){g.values[Wall].push_back(pending[i]);pending[i]=pending.back();pending.pop_back();}}
    const V lows[]={{-2000,-2000,54.2},{-2000,-2000,-2000},{-2000,32.2,-54.2},{-2000,-2000,-54.2}};
    const V highs[]={{2000,2000,2000},{2000,2000,-54.2},{2000,2000,54.2},{2000,-32.2,54.2}};
    const Cut kinds[]={Cut::Upper,Cut::Lower,Cut::Left,Cut::Right};
    for(unsigned i=0;i<4;i++){auto cuts=Cuts(f,lows[i],highs[i],kinds[i],true);if(cuts.size()!=4)return g;for(const auto& p:pending)if(!add(p,cuts,g.values[Wall]))return g;}
    const V tubeLo[]={{-1.01,-32.2,54.1},{-1.01,-32.2,-54.2},{-1.01,32.1,-54.1},{-1.01,-32.2,-54.1}};
    const V tubeHi[]={{-.01,32.2,54.2},{-.01,32.2,-54.1},{-.01,32.2,54.1},{-.01,-32.1,54.1}};
    for(unsigned i=0;i<4;i++){auto p=Box(tubeLo[i],tubeHi[i],-1,Cut::Tube);if(Transform(p,m,f.center)!=Result::Ok)return g;g.values[Tube].push_back(std::move(p));}
    auto hole=Box({-500,-31.36,-52.92},{-.5,31.36,52.92},-1,Cut::Hole);if(Transform(hole,m,f.center)!=Result::Ok)return g;g.values[Hole].push_back(std::move(hole));
    g.ready=true;g.reason="ready";return g;
}
const char* GroupName(unsigned group){static const char* names[]={"world","wall","tube","hole","remote"};return group<Count?names[group]:"unavailable";}
}
