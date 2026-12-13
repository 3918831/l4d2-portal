#pragma once
#include "../../src/Portal/PortalConvexSweep.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
// Independent feasibility in barycentric u,v and time t. Constraints are the
// original three vertices and six moving box bounds, never SAT support axes.
namespace TriangleOracle
{
 namespace G=PortalGroupGeometry;namespace Q=PortalQueryComparisonPolicy;
 struct Plane {std::array<double,3> n;double d;};
 struct Interval {bool hit=false;double enter=1,leave=0;};
 inline bool Solve(const Plane& a,const Plane& b,const Plane& c,std::array<double,3>& value)
 {
  const Plane rows[]{a,b,c};double m[3][4];for(unsigned i=0;i<3;++i){for(unsigned j=0;j<3;++j)m[i][j]=rows[i].n[j];m[i][3]=rows[i].d;}
  for(unsigned i=0;i<3;++i){unsigned pivot=i;for(unsigned r=i+1;r<3;++r)if(std::fabs(m[r][i])>std::fabs(m[pivot][i]))pivot=r;
   if(std::fabs(m[pivot][i])<1e-13)return false;if(pivot!=i)for(unsigned j=i;j<4;++j)std::swap(m[i][j],m[pivot][j]);
   const auto d=m[i][i];for(unsigned j=i;j<4;++j)m[i][j]/=d;
   for(unsigned r=0;r<3;++r)if(r!=i){const auto k=m[r][i];for(unsigned j=i;j<4;++j)m[r][j]-=k*m[i][j];}}
  for(unsigned i=0;i<3;++i)value[i]=m[i][3];return true;
 }
 inline Interval Query(const std::array<G::Vertex,3>& points,const G::Pose& pose,const Q::Ray& ray)
 {
  G::V p[3];for(unsigned i=0;i<3;++i)p[i]=G::Add(G::Apply(pose.rotation,{points[i].x,points[i].y,points[i].z}),pose.origin);
  const auto a=G::Add(p[1],G::Scale(p[0],-1)),b=G::Add(p[2],G::Scale(p[0],-1));
  std::vector<Plane> hs{{{-1,0,0},0},{{0,-1,0},0},{{1,1,0},1},{{0,0,-1},0},{{0,0,1},1}};
  for(unsigned i=0;i<3;++i)for(int sign:{-1,1})hs.push_back({{sign*a[i],sign*b[i],-sign*double(ray.delta[i])},ray.extents[i]+sign*(double(ray.start[i])-p[0][i])});
  Interval result;for(unsigned i=0;i<hs.size();++i)for(unsigned j=i+1;j<hs.size();++j)for(unsigned k=j+1;k<hs.size();++k)
  {std::array<double,3> v;if(!Solve(hs[i],hs[j],hs[k],v))continue;bool valid=true;
   for(const auto& h:hs)if(h.n[0]*v[0]+h.n[1]*v[1]+h.n[2]*v[2]-h.d>1e-10){valid=false;break;}
   if(valid){result.hit=true;result.enter=std::min(result.enter,std::clamp(v[2],0.,1.));result.leave=std::max(result.leave,std::clamp(v[2],0.,1.));}}
  return result;
 }
}
