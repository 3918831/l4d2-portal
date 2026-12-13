#include "PortalConvexSweep.h"
#include "PortalPointHull.h"
#include <algorithm>
#include <cmath>
#include <utility>
namespace PortalConvexSweep
{
    bool PreparePoints(const std::vector<G::Vertex>& input,Shape& output)
    {
        try
        {
            PortalPointHull::Hull hull;if(!PortalPointHull::Build(input,hull))return false;
            Shape shape;shape.points_=hull.vertices;
            for(auto normal:hull.normals){double support=G::Dot(normal,hull.vertices[0]);
                for(auto point:hull.vertices)support=std::max(support,G::Dot(normal,point));
                shape.faces_.push_back({normal,support,{}});}
            for(const auto& edge:hull.featureEdges){const auto d=G::Add(hull.vertices[edge.ends[1]],G::Scale(hull.vertices[edge.ends[0]],-1));
                const double length=std::hypot(d.x,d.y,d.z);if(!std::isfinite(length)||!length)return false;
                const auto n=G::Scale(d,1/length);bool duplicate=false;
                for(auto old:shape.edges_)if((old.x==n.x&&old.y==n.y&&old.z==n.z)||(old.x==-n.x&&old.y==-n.y&&old.z==-n.z)){duplicate=true;break;}
                if(!duplicate)shape.edges_.push_back(n);}
            shape.ready_=true;output=std::move(shape);return true;
        }
        catch(...){return false;}
    }
}
