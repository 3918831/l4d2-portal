#pragma once
#include "../../src/Portal/PortalGroupGeometry.h"
#include "../../src/Portal/PortalQueryComparisonPolicy.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// Independent bounded 4D feasibility oracle. Variables are x,y,z,time. It
// enumerates original halfspace vertices, never SAT face/edge-cross axes.
namespace ConvexOracle
{
    namespace G=PortalGroupGeometry;namespace Q=PortalQueryComparisonPolicy;
    struct Halfspace {std::array<double,4> a{};double b=0;};
    struct Interval {bool hit=false;double enter=1,leave=0;};
    inline bool Solve(const Halfspace* planes[4],std::array<double,4>& result)
    {
        double m[4][5]{};
        for(unsigned r=0;r<4;++r){for(unsigned c=0;c<4;++c)m[r][c]=planes[r]->a[c];m[r][4]=planes[r]->b;}
        for(unsigned c=0;c<4;++c)
        {
            unsigned pivot=c;for(unsigned r=c+1;r<4;++r)if(std::fabs(m[r][c])>std::fabs(m[pivot][c]))pivot=r;
            if(std::fabs(m[pivot][c])<1e-11)return false;
            if(pivot!=c)for(unsigned j=c;j<5;++j)std::swap(m[c][j],m[pivot][j]);
            const double divisor=m[c][c];for(unsigned j=c;j<5;++j)m[c][j]/=divisor;
            for(unsigned r=0;r<4;++r)if(r!=c){const double factor=m[r][c];for(unsigned j=c;j<5;++j)m[r][j]-=factor*m[c][j];}
        }
        for(unsigned i=0;i<4;++i)result[i]=m[i][4];return true;
    }
    inline Interval Query(const std::vector<G::Plane>& source,const G::Pose& pose,const Q::Ray& ray,double feasibilityTolerance=2e-8)
    {
        std::vector<Halfspace> hs;
        for(const auto& p:source)
        {
            const auto n=G::Apply(pose.rotation,p.normal);
            hs.push_back({{n.x,n.y,n.z,0},p.distance+G::Dot(n,pose.origin)});
        }
        for(unsigned axis=0;axis<3;++axis)for(int sign:{-1,1})
        {
            Halfspace h;h.a[axis]=sign;h.a[3]=-sign*double(ray.delta[axis]);
            h.b=sign*double(ray.start[axis])+ray.extents[axis];hs.push_back(h);
        }
        hs.push_back({{0,0,0,-1},0});hs.push_back({{0,0,0,1},1});Interval answer;
        for(unsigned a=0;a<hs.size();++a)for(unsigned b=a+1;b<hs.size();++b)
        for(unsigned c=b+1;c<hs.size();++c)for(unsigned d=c+1;d<hs.size();++d)
        {
            const Halfspace* equations[]{&hs[a],&hs[b],&hs[c],&hs[d]};std::array<double,4> v;
            if(!Solve(equations,v))continue;bool feasible=true;
            for(const auto& h:hs){double dot=0;for(unsigned i=0;i<4;++i)dot+=h.a[i]*v[i];if(dot-h.b>feasibilityTolerance){feasible=false;break;}}
            if(!feasible)continue;const double t=std::max(0.,std::min(1.,v[3]));
            answer.hit=true;answer.enter=std::min(answer.enter,t);answer.leave=std::max(answer.leave,t);
        }
        return answer;
    }
    // Deliberately incomplete control: original face planes plus box axes.
    // A witness accepted here but rejected by 4D feasibility proves that the
    // edge-cross family is necessary; this is NOT the independent oracle.
    inline bool WithoutEdgeAxes(const std::vector<G::Plane>& source,const G::Pose& pose,const Q::Ray& ray)
    {
        G::Piece p;p.planes=source;if(G::Make(p)!=G::Result::Ok)return false;
        std::vector<G::Plane> planes;
        for(const auto& face:source){auto n=G::Apply(pose.rotation,face.normal);planes.push_back({n,face.distance+G::Dot(n,pose.origin)});}
        for(unsigned axis=0;axis<3;++axis)for(int sign:{-1,1})
        {
            G::V n{};n[axis]=sign;double support=-1e30;
            for(auto point:p.points)support=std::max(support,G::Dot(n,G::Add(G::Apply(pose.rotation,point),pose.origin)));
            planes.push_back({n,support});
        }
        double enter=0,leave=1;
        for(const auto& plane:planes)
        {
            double a=-plane.distance,d=0;for(unsigned i=0;i<3;++i){a+=plane.normal[i]*ray.start[i]-std::fabs(plane.normal[i])*ray.extents[i];d+=plane.normal[i]*ray.delta[i];}
            const double b=a+d;if(a>0&&b>0)return false;
            if(a>0&&b<=0)enter=std::max(enter,-a/d);
            else if(a<=0&&b>0)leave=std::min(leave,-a/d);
        }
        return enter<=leave;
    }
}
