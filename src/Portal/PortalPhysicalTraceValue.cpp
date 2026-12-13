#include "PortalPhysicalTraceValue.h"
#include "PortalFloatValue.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <limits>
#include <functional>
namespace PortalPhysicalTraceValue
{
    namespace F=PortalFloatValue;
    bool PrepareContents(const std::vector<std::vector<G::Vertex>>& input,const std::vector<Q::Word>& contents,Model& output)
    {
        try
        {
            if(contents.size()!=input.size())return false;
            Model pending;if(!Prepare(input,pending))return false;
            pending.contents_=contents;output=std::move(pending);return true;
        }
        catch(...){return false;}
    }
    bool Prepare(const std::vector<std::vector<G::Vertex>>& input,Model& output)
    {
        try
        {
            if(input.empty()||input.size()>512)return false;Model model;model.pieces_.reserve(input.size());
            for(const auto& vertices:input){C::Shape shape;if(!C::PreparePoints(vertices,shape))return false;model.pieces_.push_back(std::move(shape));}
            model.ready_=true;output=std::move(model);return true;
        }
        catch(...){return false;}
    }
    bool PrepareTriangles(const std::vector<std::array<G::Vertex,3>>& input,Model& output)
    {
        try
        {
            if(input.empty()||input.size()>65535)return false;Model model;model.triangles_=true;
            model.pieces_.reserve(input.size());model.order_.resize(input.size());std::iota(model.order_.begin(),model.order_.end(),0u);
            std::vector<Model::Bounds> bounds;bounds.reserve(input.size());
            for(const auto& triangle:input)
            {
                C::Shape shape;if(!C::PrepareTriangle(triangle,shape))return false;model.pieces_.push_back(std::move(shape));
                Model::Bounds b;for(unsigned i=0;i<3;++i)
                {
                    const float p0[]={triangle[0].x,triangle[0].y,triangle[0].z};
                    b.mins[i]=b.maxs[i]=F::Exact(p0[i]);
                    for(unsigned j=1;j<3;++j){const float p[]={triangle[j].x,triangle[j].y,triangle[j].z};
                        b.mins[i]=std::min(b.mins[i],F::Exact(p[i]));b.maxs[i]=std::max(b.maxs[i],F::Exact(p[i]));}
                }
                bounds.push_back(b);
            }
            model.nodes_.reserve(input.size()*2);
            std::function<unsigned(unsigned,unsigned)> build=[&](unsigned begin,unsigned count)
            {
                const unsigned index=unsigned(model.nodes_.size());Model::Node node;node.begin=begin;node.count=count;
                node.bounds=bounds[model.order_[begin]];
                for(unsigned n=begin+1;n<begin+count;++n)for(unsigned a=0;a<3;++a)
                {node.bounds.mins[a]=std::min(node.bounds.mins[a],bounds[model.order_[n]].mins[a]);node.bounds.maxs[a]=std::max(node.bounds.maxs[a],bounds[model.order_[n]].maxs[a]);}
                model.nodes_.push_back(node);if(count<=8)return index;
                unsigned axis=0;for(unsigned a=1;a<3;++a)if(node.bounds.maxs[a]-node.bounds.mins[a]>node.bounds.maxs[axis]-node.bounds.mins[axis])axis=a;
                const unsigned middle=begin+count/2;
                std::nth_element(model.order_.begin()+begin,model.order_.begin()+middle,model.order_.begin()+begin+count,[&](unsigned a,unsigned b)
                {const double x=bounds[a].mins[axis]+bounds[a].maxs[axis],y=bounds[b].mins[axis]+bounds[b].maxs[axis];return x<y||(x==y&&a<b);});
                const auto left=build(begin,middle-begin),right=build(middle,begin+count-middle);
                model.nodes_[index].count=0;model.nodes_[index].children[0]=left;model.nodes_[index].children[1]=right;return index;
            };
            build(0,unsigned(input.size()));model.ready_=true;output=std::move(model);return true;
        }
        catch(...){return false;}
    }
    bool Query(const Model& model,const G::Pose& pose,const Q::Ray& ray,Result& output)
    {return QueryContents(model,pose,ray,UINT32_MAX,output);}
    bool QueryContents(const Model& model,const G::Pose& pose,const Q::Ray& ray,Q::Word mask,Result& output)
    {
        try
        {
            if(!model.ready_||!C::ValidInput(pose,ray))return false;
            const auto mode=(!model.triangles_&&F::Exact(ray.extents[0])==0&&F::Exact(ray.extents[1])==0&&F::Exact(ray.extents[2])==0)?C::Axes::PointFaces:C::Axes::Complete;
            Result result;double selected=1;
            std::vector<unsigned> candidates;
            if(model.triangles_)
            {
                // Outward-round only BROADPHASE interval operations; the exact
                // narrowphase and its tolerances are untouched. Transform node
                // bounds to common space rather than assuming transpose(R) is
                // an exact floating-point inverse of the query pose.
                const double infinity=std::numeric_limits<double>::infinity();
                auto down=[&](double x){return std::nextafter(x,-infinity);};auto up=[&](double x){return std::nextafter(x,infinity);};
                G::V rayMin,rayMax;
                for(unsigned a=0;a<3;++a)
                {
                    const auto start=F::Exact(ray.start[a]),end=start+F::Exact(ray.delta[a]),half=F::Exact(ray.extents[a]);
                    rayMin[a]=down(std::min(start,down(end))-half);rayMax[a]=up(std::max(start,up(end))+half);
                }
                std::vector<unsigned> stack{0};
                while(!stack.empty())
                {
                    const auto index=stack.back();stack.pop_back();const auto& node=model.nodes_[index];++result.boundsTested;bool separate=false;
                    for(unsigned a=0;a<3&&!separate;++a)
                    {
                        double lo=pose.origin[a],hi=pose.origin[a];
                        for(unsigned b=0;b<3;++b){const auto c=pose.rotation.row[a][b];
                            lo=down(lo+down(c*(c<0?node.bounds.maxs[b]:node.bounds.mins[b])));
                            hi=up(hi+up(c*(c<0?node.bounds.mins[b]:node.bounds.maxs[b])));}
                        separate=hi<rayMin[a]||lo>rayMax[a];
                    }
                    if(separate)continue;
                    if(node.count)for(unsigned i=0;i<node.count;++i)candidates.push_back(model.order_[node.begin+i]);
                    else{stack.push_back(node.children[1]);stack.push_back(node.children[0]);}
                }
                std::sort(candidates.begin(),candidates.end()); // stable INPUT tie/overlap order
            }
            const unsigned count=model.triangles_?unsigned(candidates.size()):unsigned(model.pieces_.size());
            for(unsigned candidate=0;candidate<count;++candidate)
            {
                const unsigned i=model.triangles_?candidates[candidate]:candidate;
                const auto contents=model.contents_.empty()?Q::Word(1):model.contents_[i];
                if(!(contents&mask)){++result.piecesFiltered;continue;}
                ++result.piecesTested;
                C::Result geometry;if(!C::Sweep(model.pieces_[i],pose,ray,geometry,8192,mode))return false;
                if(geometry.startInside)
                {
                    result.piece=i;result.feature={};result.trace={};result.trace.fraction=0;
                    result.trace.contents=contents;result.trace.startsolid=result.trace.allsolid=1;break;
                }
                if(!geometry.intersects||!geometry.paddedIntersects||geometry.contact.kind==C::Kind::None)continue;
                // Equal times retain supplied convex order. This order is a
                // value identity only; native compiled BVH order is separate.
                const double time=std::clamp(geometry.paddedEnter,0.,1.);if(time>=selected)continue;
                selected=time;result.piece=i;result.feature=geometry.contact;
                // A real endpoint contact must remain distinguishable from a
                // clear trace when a very small backoff rounds to float1.
                result.trace.fraction=std::min(F::Rounded(time),std::nextafter(1.f,0.f));result.trace.contents=contents;
                for(unsigned axis=0;axis<3;++axis)result.trace.normal[axis]=F::Rounded(geometry.contact.normal[axis]);
            }
            for(unsigned i=0;i<3;++i)
            {
                result.trace.start[i]=F::Rounded(F::Exact(ray.start[i])+F::Exact(ray.offset[i]));
                const auto step=F::Rounded(F::Exact(ray.delta[i])*F::Exact(result.trace.fraction));
                result.trace.end[i]=F::Rounded(F::Exact(result.trace.start[i])+F::Exact(step));
            }
            if(result.trace.fraction<1||result.trace.startsolid)
                for(unsigned i=0;i<3;++i)
                {
                    const auto term=F::Rounded(F::Exact(result.trace.normal[i])*F::Exact(result.trace.end[i]));
                    result.trace.distance=F::Rounded(F::Exact(result.trace.distance)+F::Exact(term));
                }
            output=std::move(result);return true;
        }
        catch(...){return false;}
    }
}
