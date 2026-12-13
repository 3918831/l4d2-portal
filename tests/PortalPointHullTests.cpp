#include "fixtures/PortalPointHullFixture.h"
#include <cstdio>
#include <algorithm>
#include <map>
#include <set>
#include <limits>
#include <cstring>
#include <cmath>
#include <xmmintrin.h>
namespace H=PortalPointHull;namespace G=H::G;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
static unsigned Original(G::V v,const std::vector<G::Vertex>& input)
{for(unsigned i=0;i<input.size();++i)if(v.x==input[i].x&&v.y==input[i].y&&v.z==input[i].z)return i;return UINT32_MAX;}
static bool Certified(const H::Hull& h,const PointHullFixture::Case& f)
{
    if(h.faces.size()<4||h.vertices.size()<4)return false;const unsigned n=unsigned(f.points.size());
    std::map<std::pair<unsigned,unsigned>,std::pair<unsigned,unsigned>> edges;std::set<unsigned> used;
    std::map<std::pair<unsigned,unsigned>,std::vector<unsigned>> opposite;
    for(const auto& face:h.faces){unsigned p[3];for(unsigned i=0;i<3;++i){if(face[i]>=h.vertices.size())return false;p[i]=Original(h.vertices[face[i]],f.points);if(p[i]==UINT32_MAX)return false;used.insert(face[i]);}
        if(f.positive[(p[0]*n+p[1])*n+p[2]]||!f.positive[(p[1]*n+p[0])*n+p[2]])return false;
        for(unsigned i=0;i<3;++i){const unsigned a=face[i],b=face[(i+1)%3];const auto key=std::make_pair(std::min(a,b),std::max(a,b));
            auto& e=edges[key];++e.first;e.second|=a<b?1:2;opposite[key].push_back(face[(i+2)%3]);}}
    if(used.size()+h.faces.size()!=edges.size()+2||h.edges.size()!=edges.size())return false;
    for(const auto& e:edges)if(e.second.first!=2||e.second.second!=3)return false;
    for(const auto& e:h.edges)if(!edges.count({std::min(unsigned(e.ends[0]),unsigned(e.ends[1])),std::max(unsigned(e.ends[0]),unsigned(e.ends[1]))}))return false;
    std::set<std::pair<unsigned,unsigned>> expected,actual;
    for(const auto& e:opposite){if(e.second.size()!=2)return false;
        const auto a=Original(h.vertices[e.first.first],f.points),b=Original(h.vertices[e.first.second],f.points);
        const auto c=Original(h.vertices[e.second[0]],f.points),d=Original(h.vertices[e.second[1]],f.points);
        if((f.positive[(a*n+b)*n+c]|f.positive[(b*n+a)*n+c])&(1u<<d))expected.insert(e.first);}
    for(const auto& e:h.featureEdges)actual.insert({std::min(unsigned(e.ends[0]),unsigned(e.ends[1])),std::max(unsigned(e.ends[0]),unsigned(e.ends[1]))});
    if(actual!=expected||actual.size()!=h.featureEdges.size())return false;
    return true;
}
int main()
{
    unsigned groups=0,hulls=0;const auto fixtures=PointHullFixture::Cases();
    for(const auto& f:fixtures){auto points=f.points;
        for(unsigned shift=0;shift<f.points.size();++shift){for(unsigned reverse=0;reverse<2;++reverse){H::Hull h;CHECK(H::Build(points,h)&&Certified(h,f));++hulls;std::reverse(points.begin(),points.end());}
            std::rotate(points.begin(),points.begin()+1,points.end());}++groups;}
    {auto f=fixtures.back();f.points.push_back({0,0,0});auto points=f.points;points.push_back(points[0]);H::Hull h;
     CHECK(H::Build(points,h)&&h.faces.size()==12&&h.edges.size()==18&&h.vertices.size()==9);++groups;}
    {H::Hull h;CHECK(H::Build(fixtures[1].points,h));const auto saved=h.vertices;
     for(auto bad:std::vector<std::vector<G::Vertex>>{{},{ {0,0,0},{1,0,0},{0,1,0} },{{0,0,0},{1,0,0},{0,1,0},{1,1,0}},std::vector<G::Vertex>(257,{1,2,3})}){
        CHECK(!H::Build(bad,h)&&h.vertices.size()==saved.size()&&h.vertices[0].x==saved[0].x);}++groups;}
    {for(float bad:{std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),1000000.0f}){auto input=fixtures.back().points;input[0].x=bad;H::Hull h;CHECK(!H::Build(input,h)&&h.vertices.empty());}++groups;}
    {const std::uint32_t bits=1;float subnormal;std::memcpy(&subnormal,&bits,sizeof(bits));
     const std::vector<G::Vertex> input{{0,0,0},{subnormal,0,0},{0,subnormal,0},{0,0,subnormal}};
     const auto control=_mm_getcsr();_mm_setcsr(control|0x8040u);H::Hull h;const bool ready=H::Build(input,h);_mm_setcsr(control);
     CHECK(ready&&h.vertices.size()==4&&h.faces.size()==4&&h.vertices[1].x==std::ldexp(1.,-149));++groups;}
    {H::Hull h;CHECK(H::Build(fixtures[1].points,h));const auto saved=h.vertices;
     const auto control=_mm_getcsr();_mm_setcsr((control&~0x6000u)|0x2000u);const bool ready=H::Build(fixtures[1].points,h);
     const auto after=_mm_getcsr();_mm_setcsr(control);CHECK(!ready&&after==((control&~0x6000u)|0x2000u)&&h.vertices.size()==saved.size());++groups;}
    {std::vector<G::Vertex> points;for(int x=-8;x<8;++x)for(int y=-8;y<8;++y)points.push_back({float(x),float(y),float(x*x+y*y)});
     H::Hull h;CHECK(H::Build(points,h)&&h.vertices.size()==256);std::set<unsigned> used;
     for(const auto& face:h.faces)for(unsigned p:face)used.insert(p);
     CHECK(used.size()==256&&h.faces.size()==508&&h.edges.size()==762);++groups;}
    std::printf("PortalPointHull: %u groups, %u exact-certified permutation hulls passed.\n",groups,hulls);
}
