#include "PortalStaticGeometry.h"
#include <algorithm>
#include <cmath>
#include <map>
namespace PortalStaticGeometry
{
    namespace
    {
        bool Finite(G::V v)
        {
            for(unsigned i=0;i<3;++i) if(!std::isfinite(v[i]) || std::fabs(v[i])>=1e6) return false;
            return true;
        }
        bool Valid(const Box& b)
        {
            if(!Finite(b.mins)||!Finite(b.maxs)) return false;
            for(unsigned i=0;i<3;++i) if(b.mins[i]>b.maxs[i]) return false;
            return true;
        }
        bool Separates(G::V axis,const std::array<G::V,3>& p,G::V half)
        {
            const double length=std::sqrt(G::Dot(axis,axis));
            if(length<1e-12) return false;
            axis=G::Scale(axis,1/length);
            const double radius=std::fabs(axis.x)*half.x+std::fabs(axis.y)*half.y+std::fabs(axis.z)*half.z;
            const double a=G::Dot(axis,p[0]),b=G::Dot(axis,p[1]),c=G::Dot(axis,p[2]);
            // Roundoff only; boundary contact remains included. Broadphase may
            // retain a nearby triangle, never discard one by shrinking the box.
            return std::min({a,b,c})>radius+1e-7 || std::max({a,b,c})< -radius-1e-7;
        }
    }
    Intersection Intersects(const Triangle& triangle,const Box& box)
    {
        if(!Valid(box)) return Intersection::Unavailable;
        for(auto p:triangle.points) if(!Finite(p)) return Intersection::Unavailable;
        std::array<G::V,3> edges;
        for(unsigned i=0;i<3;++i) edges[i]=G::Add(triangle.points[(i+1)%3],G::Scale(triangle.points[i],-1));
        const auto normal=G::Cross(edges[0],edges[1]);
        if(G::Dot(normal,normal)<1e-20) return Intersection::Unavailable;
        const auto center=G::Scale(G::Add(box.mins,box.maxs),.5);
        const auto half=G::Scale(G::Add(box.maxs,G::Scale(box.mins,-1)),.5);
        auto p=triangle.points;for(auto& v:p) v=G::Add(v,G::Scale(center,-1));
        const G::V axes[]={{1,0,0},{0,1,0},{0,0,1}};
        for(auto axis:axes) if(Separates(axis,p,half)) return Intersection::Disjoint;
        if(Separates(normal,p,half)) return Intersection::Disjoint;
        for(auto edge:edges) for(auto axis:axes)
            if(Separates(G::Cross(edge,axis),p,half)) return Intersection::Disjoint;
        return Intersection::Overlaps;
    }
    Selection Select(const std::vector<Triangle>& input,const Box& box,bool sourceComplete,std::size_t limit)
    {
        Selection result;
        if(!sourceComplete || !Valid(box)) return result;
        for(const auto& triangle:input)
        {
            const auto relation=Intersects(triangle,box);
            if(relation==Intersection::Unavailable) return {};
            if(relation==Intersection::Disjoint) continue;
            if(result.triangles.size()>=limit) return {};
            result.triangles.push_back(triangle);
        }
        result.complete=true;
        return result;
    }
    bool TransformConvex(const G::Piece& input,const G::M& rotation,G::V translation,G::Piece& output)
    {
        if(!Finite(translation))return false;
        for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j)
            if(!Finite(rotation.row[i]) || std::fabs(G::Dot(rotation.row[i],rotation.row[j])-(i==j?1:0))>1e-5)return false;
        if(G::Dot(rotation.row[0],G::Cross(rotation.row[1],rotation.row[2]))<.99999)return false;
        if(input.vertices.size()<4 || input.vertices.size()>256 || input.polygons.size()<4 || input.polygons.size()>64
            || input.planes.size()!=input.polygons.size() || input.lines.empty() || input.lines.size()>65535
            || input.refs.empty() || input.refs.size()>65535)return false;
        for(const auto& line:input.lines)if(line.ends[0]>=input.vertices.size() || line.ends[1]>=input.vertices.size())return false;
        for(const auto& ref:input.refs)if(ref.line>=input.lines.size() || ref.end>1)return false;
        // Source TransformAndClipSinglePolyhedron copies vertex/normal arrays
        // while retaining line/reference indexing. Do not call BSP Make here:
        // it reconstructs topology and requires already-known brush contents.
        G::Piece result=input;result.points.clear();
        for(auto& vertex:result.vertices)
        {
            const G::V original{vertex.x,vertex.y,vertex.z};if(!Finite(original))return false;
            const auto point=G::Add(G::Apply(rotation,original),translation);if(!Finite(point))return false;
            vertex={float(point.x),float(point.y),float(point.z)};
            result.points.push_back({vertex.x,vertex.y,vertex.z});
        }
        for(unsigned i=0;i<result.polygons.size();++i)
        {
            auto& face=result.polygons[i];
            if(face.count<3 || unsigned(face.first)+face.count>result.refs.size())return false;
            const G::V originalNormal{face.normal.x,face.normal.y,face.normal.z};
            if(!Finite(originalNormal) || std::fabs(G::Dot(originalNormal,originalNormal)-1)>1e-3)return false;
            const auto& first=result.refs[face.first];const auto vertex=result.lines[first.line].ends[first.end];
            const auto originalVertex=input.vertices[vertex];
            const double originalDistance=G::Dot(originalNormal,{originalVertex.x,originalVertex.y,originalVertex.z});
            for(const auto& point:input.vertices)
                if(G::Dot(originalNormal,{point.x,point.y,point.z})-originalDistance>1e-3)return false;
            const auto normal=G::Apply(rotation,originalNormal);
            face.normal={float(normal.x),float(normal.y),float(normal.z)};
            result.planes[i].normal={face.normal.x,face.normal.y,face.normal.z};
            result.planes[i].distance=G::Dot(result.planes[i].normal,result.points[vertex]);
        }
        output=std::move(result);return true;
    }
    namespace
    {
        using Index=std::uint16_t;
        using Loop=std::vector<Index>;
        G::V Point(G::Vertex p){return {p.x,p.y,p.z};}

        // Polygon references select the destination of a directed edge. Check
        // this even for pieces about to disappear, so corruption cannot turn
        // into evidence that the entire prop was behind the portal.
        bool Closed(const G::Piece& p)
        {
            if(p.vertices.size()<4||p.vertices.size()>256||p.polygons.size()<4||p.polygons.size()>64||
               p.polygons.size()!=p.planes.size()||p.vertices.size()+p.polygons.size()!=p.lines.size()+2||
               p.refs.size()!=2*p.lines.size())return false;
            std::vector<unsigned> used(p.lines.size()),vertices(p.vertices.size());
            std::vector<bool> visited(p.refs.size());
            for(const auto& v:p.vertices)if(!Finite(Point(v)))return false;
            for(const auto& f:p.polygons)
            {
                const auto n=Point(f.normal);
                if(f.count<3||unsigned(f.first)+f.count>p.refs.size()||!Finite(n)||std::abs(G::Dot(n,n)-1)>1e-3)return false;
                Index first=0,previous=0;
                G::V origin{},area{};
                for(unsigned i=0;i<f.count;++i)
                {
                    const unsigned at=f.first+i;
                    const auto r=p.refs[at];
                    if(visited[at]||r.line>=p.lines.size()||r.end>1||(used[r.line]&(1u<<r.end)))return false;
                    visited[at]=true;used[r.line]|=1u<<r.end;
                    const auto& line=p.lines[r.line];
                    const Index a=line.ends[1-r.end],b=line.ends[r.end];
                    if(a==b||a>=p.vertices.size()||b>=p.vertices.size()||(i&&a!=previous))return false;
                    if(!i){first=a;origin=Point(p.vertices[a]);}
                    const auto u=G::Add(Point(p.vertices[a]),G::Scale(origin,-1));
                    const auto v=G::Add(Point(p.vertices[b]),G::Scale(origin,-1));
                    if(std::abs(G::Dot(n,v))>1e-3)return false;
                    area=G::Add(area,G::Cross(u,v));++vertices[b];previous=b;
                }
                if(first!=previous||G::Dot(area,n)>=0)return false;
                const double distance=G::Dot(origin,n);
                for(const auto& v:p.vertices)if(G::Dot(Point(v),n)-distance>1e-3)return false;
            }
            return std::all_of(vertices.begin(),vertices.end(),[](unsigned count){return count>=3;})&&
                std::all_of(used.begin(),used.end(),[](unsigned mask){return mask==3;});
        }

        // Reuse a crossing point for both faces of each source edge. Building
        // from planes would discard the imported triangulation and require
        // invented contents on extractor pieces that carry geometry only.
        struct FrontMesh
        {
            G::Piece piece;
            std::map<std::pair<Index,Index>,Index> edges;
            std::vector<unsigned> used;
            bool Face(const Loop& ring,G::Vertex normal,G::Source source)
            {
                if(ring.size()<3||piece.polygons.size()>=64||piece.refs.size()+ring.size()>65535)return false;
                piece.polygons.push_back({Index(piece.refs.size()),Index(ring.size()),normal});
                const auto n=Point(normal);
                piece.planes.push_back({n,G::Dot(n,piece.points[ring.front()]),source});
                Index from=ring.back();
                for(Index to:ring)
                {
                    if(from==to)return false;
                    const auto pair=edges.emplace(std::minmax(from,to),Index(piece.lines.size()));
                    if(pair.second){piece.lines.push_back({{from,to}});used.push_back(0);}
                    const auto index=pair.first->second;
                    const std::uint8_t end=piece.lines[index].ends[1]==to?1:0;
                    if(used[index]&(1u<<end))return false;
                    used[index]|=1u<<end;piece.refs.push_back({index,end,0});from=to;
                }
                return true;
            }
            bool Close(const G::Plane& plane)
            {
                // A single convex cut leaves a single directed boundary.
                std::map<Index,Index> next;
                for(unsigned i=0;i<used.size();++i)if(used[i]!=3)
                {
                    const auto& edge=piece.lines[i];
                    if(!next.emplace(edge.ends[1],edge.ends[0]).second)return false;
                }
                if(next.size()<3)return false;
                Loop cap;
                Index v=next.begin()->first;
                do
                {
                    const auto it=next.find(v);
                    if(it==next.end())return false;
                    cap.push_back(v);v=it->second;next.erase(it);
                }while(v!=cap.front());
                const auto n=plane.normal;
                return next.empty()&&Face(cap,{float(n.x),float(n.y),float(n.z)},plane.source)&&Closed(piece);
            }
        };
    }
    G::Result ClipProp(const G::Piece& input,const G::Plane& plane,G::Piece& output)
    {
        const auto n=plane.normal;
        if(!Finite(n)||std::abs(G::Dot(n,n)-1)>1e-5||!std::isfinite(plane.distance)||
           std::abs(plane.distance)>=1e6||!Closed(input))return G::Result::Unavailable;
        constexpr float epsilon=.01f;
        std::vector<float> distances;
        bool kept=false,cut=false;
        for(const auto& p:input.vertices)
        {
            const float d=float(n.x)*p.x+float(n.y)*p.y+float(n.z)*p.z-float(plane.distance);
            distances.push_back(d);kept|=d<=-epsilon;cut|=d>epsilon;
        }
        if(!kept)return G::Result::Empty;
        if(!cut){output=input;return G::Result::Ok;}
        // The band decides whether the whole piece needs a cut. Once it
        // does, intersect the actual plane. Treating nearby vertices as
        // coplanar here would create a warped cap on triangulated props.
        FrontMesh mesh;
        auto& result=mesh.piece;
        result.brush=input.brush;result.contents=input.contents;
        std::vector<Index> indices(input.vertices.size()+input.lines.size(),UINT16_MAX);
        auto index=[&](unsigned key,G::V p){
            auto& value=indices[key];
            if(value==UINT16_MAX)
            {
                value=Index(result.vertices.size());
                result.vertices.push_back({float(p.x),float(p.y),float(p.z)});
                result.points.push_back(Point(result.vertices.back()));
            }
            return value;
        };
        for(unsigned face=0;face<input.polygons.size();++face)
        {
            const auto& f=input.polygons[face];Loop ring;
            for(unsigned i=0;i<f.count;++i)
            {
                const auto ref=input.refs[f.first+i];
                const auto& line=input.lines[ref.line];
                const auto a=line.ends[1-ref.end],b=line.ends[ref.end];
                const float da=distances[a],db=distances[b];
                const auto end=Point(input.vertices[b]);
                if((da<0&&db>0)||(db<0&&da>0))
                {
                    const auto begin=Point(input.vertices[a]);
                    const auto delta=G::Add(end,G::Scale(begin,-1));
                    ring.push_back(index(unsigned(input.vertices.size())+ref.line,
                        G::Add(begin,G::Scale(delta,double(da)/(double(da)-db)))));
                }
                if(db<=0)ring.push_back(index(b,end));
            }
            if(ring.size()>=3&&!mesh.Face(ring,f.normal,input.planes[face].source))return G::Result::Unavailable;
        }
        if(!mesh.Close(plane))return G::Result::Unavailable;
        output=std::move(result);return G::Result::Ok;
    }
}
