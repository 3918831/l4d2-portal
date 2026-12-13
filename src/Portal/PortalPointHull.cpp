#include "PortalPointHull.h"
#include "PortalFloatValue.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <cstring>
#include <cfenv>
#if defined(_MSC_VER)
#include <xmmintrin.h>
#endif
namespace PortalPointHull
{
    namespace
    {
        using Expansion=std::vector<double>;
        using Triangle=std::array<unsigned,3>;
        bool Coordinate(float input,double& value)
        {
            // Decode the exact float32 value without a float-to-double SSE
            // conversion, which can discard subnormals when the caller has
            // DAZ enabled. The caller's floating-point state is never changed.
            value=PortalFloatValue::Exact(input);return std::isfinite(value)&&std::fabs(value)<1e6;
        }
        // Error-free sum/product expansions. Inputs are float32 coordinates;
        // their triple products cannot overflow/underflow a finite double.
        // The fallback decides sign exactly instead of discarding thin hulls
        // with a geometric coplanar epsilon.
        Expansion Add(const Expansion& e,double b)
        {
            Expansion out;out.reserve(e.size()+1);double q=b;
            for(double a:e){const double sum=q+a,bv=sum-q,av=sum-bv,br=a-bv,ar=q-av,error=ar+br;
                if(error!=0)out.push_back(error);q=sum;}
            if(q!=0||out.empty())out.push_back(q);return out;
        }
        Expansion Sum(Expansion a,const Expansion& b,double sign=1)
        {for(double v:b)a=Add(a,sign*v);return a;}
        Expansion Difference(double a,double b){return Add(Expansion{a},-b);}
        Expansion Product(const Expansion& a,const Expansion& b)
        {
            Expansion out;
            for(double x:a)for(double y:b){const double p=x*y,e=std::fma(x,y,-p);if(e!=0)out=Add(out,e);if(p!=0)out=Add(out,p);}
            if(out.empty())out.push_back(0);return out;
        }
        using VectorExpansion=std::array<Expansion,3>;
        VectorExpansion Difference(G::V a,G::V b)
        {return {Difference(a.x,b.x),Difference(a.y,b.y),Difference(a.z,b.z)};}
        VectorExpansion Cross(const VectorExpansion& a,const VectorExpansion& b)
        {return {Sum(Product(a[1],b[2]),Product(a[2],b[1]),-1),Sum(Product(a[2],b[0]),Product(a[0],b[2]),-1),Sum(Product(a[0],b[1]),Product(a[1],b[0]),-1)};}
        double Estimate(const Expansion& e){double value=0;for(double x:e)value+=x;return value;}
        G::V Cross(G::V a,G::V b,G::V c)
        {const auto exact=Cross(Difference(b,a),Difference(c,a));return {Estimate(exact[0]),Estimate(exact[1]),Estimate(exact[2])};}
        double Side(G::V a,G::V b,G::V c,G::V d)
        {
            const auto u=G::Add(b,G::Scale(a,-1)),v=G::Add(c,G::Scale(a,-1)),w=G::Add(d,G::Scale(a,-1));
            const double value=G::Dot(G::Cross(u,v),w);
            const double permanent=(std::fabs(u.y*v.z)+std::fabs(u.z*v.y))*std::fabs(w.x)
                +(std::fabs(u.z*v.x)+std::fabs(u.x*v.z))*std::fabs(w.y)+(std::fabs(u.x*v.y)+std::fabs(u.y*v.x))*std::fabs(w.z);
            if(std::fabs(value)>128*std::numeric_limits<double>::epsilon()*permanent)return value;
            const auto n=Cross(Difference(b,a),Difference(c,a)),delta=Difference(d,a);
            auto exact=Sum(Sum(Product(n[0],delta[0]),Product(n[1],delta[1])),Product(n[2],delta[2]));
            return exact.back(); // largest nonoverlapping component has exact sign
        }
        bool Equal(G::V a,G::V b){return a.x==b.x&&a.y==b.y&&a.z==b.z;}
        struct Edge {unsigned a=0,b=0,count=0,opposite=UINT32_MAX,other=UINT32_MAX;};
        bool Insert(std::map<std::pair<unsigned,unsigned>,Edge>& edges,unsigned a,unsigned b,unsigned opposite=UINT32_MAX)
        {
            auto& e=edges[{std::min(a,b),std::max(a,b)}];
            if(!e.count)e={a,b,1,opposite,UINT32_MAX};
            else{if(e.count!=1||e.a!=b||e.b!=a)return false;++e.count;e.other=opposite;}
            return true;
        }
    }
    bool Build(const std::vector<G::Vertex>& input,Hull& output)
    {
        try
        {
            if(input.size()<4||input.size()>256||std::fegetround()!=FE_TONEAREST)return false;
#if defined(_MSC_VER)
            if(_mm_getcsr()&0x6000u)return false;
#endif
            Hull hull;
            for(auto p:input){G::V v;if(!Coordinate(p.x,v.x)||!Coordinate(p.y,v.y)||!Coordinate(p.z,v.z))return false;
                bool duplicate=false;for(auto old:hull.vertices)if(Equal(old,v)){duplicate=true;break;}if(!duplicate)hull.vertices.push_back(v);}
            const auto& points=hull.vertices;const unsigned count=unsigned(points.size());if(count<4)return false;
            std::array<unsigned,4> seed{};double best=0;
            for(unsigned i=1;i<count;++i){const auto d=G::Add(points[i],G::Scale(points[0],-1));const double distance=std::hypot(d.x,d.y,d.z);if(distance>best){best=distance;seed[1]=i;}}
            if(!best)return false;best=0;
            for(unsigned i=0;i<count;++i){const auto cross=Cross(points[seed[0]],points[seed[1]],points[i]);const double distance=std::hypot(cross.x,cross.y,cross.z);
                if(distance>best){best=distance;seed[2]=i;}}
            if(!best)return false;best=0;
            for(unsigned i=0;i<count;++i){const double distance=std::fabs(Side(points[seed[0]],points[seed[1]],points[seed[2]],points[i]));if(distance>best){best=distance;seed[3]=i;}}
            if(!best)return false;
            auto orient=[&](Triangle& f){for(unsigned inside:seed){const double side=Side(points[f[0]],points[f[1]],points[f[2]],points[inside]);
                    if(side!=0){if(side>0)std::swap(f[1],f[2]);return true;}}return false;};
            for(unsigned omit=0;omit<4;++omit){Triangle f{};unsigned at=0;for(unsigned i=0;i<4;++i)if(i!=omit)f[at++]=seed[i];if(!orient(f))return false;hull.faces.push_back(f);}
            // Same tetrahedron/visible-face/horizon construction family as
            // source meshutils/convexhull.cpp; this is a value implementation,
            // not the missing retail VPhysics backend or its float epsilon.
            for(unsigned i=0;i<count;++i)
            {
                if(std::find(seed.begin(),seed.end(),i)!=seed.end())continue;
                std::vector<Triangle> retained;std::map<std::pair<unsigned,unsigned>,Edge> edges;bool outside=false;
                for(const auto& f:hull.faces)
                {
                    if(Side(points[f[0]],points[f[1]],points[f[2]],points[i])<=0){retained.push_back(f);continue;}
                    outside=true;for(unsigned e=0;e<3;++e)if(!Insert(edges,f[e],f[(e+1)%3]))return false;
                }
                if(!outside)continue;unsigned horizon=0;
                for(const auto& entry:edges){const auto& edge=entry.second;if(edge.count!=1)continue;++horizon;
                    Triangle f{edge.a,edge.b,i};if(!orient(f))return false;retained.push_back(f);}
                if(horizon<3||retained.size()>2*count-4)return false;hull.faces=std::move(retained);
            }
            std::map<std::pair<unsigned,unsigned>,Edge> edges;std::set<unsigned> used;
            for(const auto& f:hull.faces)
            {
                for(unsigned i=0;i<count;++i)if(Side(points[f[0]],points[f[1]],points[f[2]],points[i])>0)return false;
                auto n=Cross(points[f[0]],points[f[1]],points[f[2]]);const double length=std::hypot(n.x,n.y,n.z);if(!std::isfinite(length)||!length)return false;
                hull.normals.push_back(G::Scale(n,1/length));
                for(unsigned i=0;i<3;++i){used.insert(f[i]);if(!Insert(edges,f[i],f[(i+1)%3],f[(i+2)%3]))return false;}
            }
            if(used.size()+hull.faces.size()!=edges.size()+2)return false;
            for(const auto& entry:edges){const auto& e=entry.second;if(e.count!=2||e.opposite>=count||e.other>=count)return false;
                const G::Line edge{{static_cast<std::uint16_t>(entry.first.first),static_cast<std::uint16_t>(entry.first.second)}};
                hull.edges.push_back(edge);
                // A triangle diagonal within an EXACT plane is not a convex
                // feature edge. Keeping it creates unnecessary oblique axes
                // whose cancellation can reject a box touching a box corner.
                // Exact orientation preserves every genuinely noncoplanar edge.
                if(Side(points[e.a],points[e.b],points[e.opposite],points[e.other])!=0)hull.featureEdges.push_back(edge);}
            output=std::move(hull);return true;
        }
        catch(...){return false;}
    }
}
