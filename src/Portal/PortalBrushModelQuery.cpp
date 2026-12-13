#include "PortalBrushModelQuery.h"
#include <algorithm>
#include <cmath>
#include <deque>
#include <map>
#include <set>
namespace PortalBrushModelQuery
{
    namespace
    {
        bool Finite(double x){return std::isfinite(x)&&std::fabs(x)<1e6;}
        bool Plane(const G::Plane& p)
        {return Finite(p.normal.x)&&Finite(p.normal.y)&&Finite(p.normal.z)&&Finite(p.distance)
            &&std::fabs(G::Dot(p.normal,p.normal)-1)<.01;}
        bool Same(const G::Source& a,const G::Source& b)
        {return a.brush==b.brush&&a.plane==b.plane&&a.side==b.side&&a.boxFace==b.boxFace&&a.cut==b.cut;}
        bool Surface(const S::Surface& s)
        {return s.complete&&!s.name.empty()&&s.name.size()<=128&&s.name.find('\0')==std::string::npos
            &&S::ValidBrushSurfaceBits(s.props)&&!s.displacement;}
        G::Plane Transform(const G::Plane& p,const G::Pose& pose)
        {G::Plane q=p;q.normal=G::Apply(pose.rotation,p.normal);q.distance+=G::Dot(q.normal,pose.origin);return q;}
    }
    bool Prepare(const M::Snapshot& input,Model& output)
    {
        try
        {
            if(!input.complete||!input.map||input.modelIndex<2||input.modelIndex>INT32_MAX
                ||input.nodes.size()>65536||input.leaves.empty()||input.leaves.size()>65536||input.brushes.size()>4096)return false;
            Model model;model.map_=input.map;model.index_=input.modelIndex;
            std::map<unsigned,unsigned> nodes,leaves,brushes;unsigned references=0,faces=0;
            for(unsigned i=0;i<input.nodes.size();++i)if(!nodes.emplace(input.nodes[i].index,i).second)return false;
            for(unsigned i=0;i<input.leaves.size();++i)if(!leaves.emplace(input.leaves[i].index,i).second)return false;
            for(unsigned i=0;i<input.brushes.size();++i)if(!brushes.emplace(input.brushes[i].metadata.index,i).second)return false;
            auto resolve=[&](std::int32_t source,std::int32_t& target)
            {
                if(source>=0){auto found=nodes.find(unsigned(source));if(found==nodes.end())return false;target=std::int32_t(found->second);}
                else{auto found=leaves.find(unsigned(-1-std::int64_t(source)));if(found==leaves.end())return false;target=-1-std::int32_t(found->second);}
                return true;
            };
            if(!resolve(input.headnode,model.head_))return false;
            for(const auto& n:input.nodes)
            {
                Model::Node node;if(!Plane(n.plane)||!resolve(n.children[0],node.children[0])||!resolve(n.children[1],node.children[1]))return false;
                node.plane=n.plane;const double length=std::sqrt(G::Dot(node.plane.normal,node.plane.normal));
                node.plane.normal=G::Scale(node.plane.normal,1/length);node.plane.distance/=length;model.nodes_.push_back(node);
            }
            for(const auto& l:input.leaves)
            {
                if(l.brushes.size()>(1u<<20)-references)return false;references+=unsigned(l.brushes.size());
                M::Leaf leaf;leaf.index=l.index;leaf.contents=l.contents;
                for(auto id:l.brushes){auto found=brushes.find(id);if(found==brushes.end())return false;leaf.brushes.push_back(found->second);}
                model.leaves_.push_back(std::move(leaf));
            }
            for(const auto& b:input.brushes)
            {
                const auto& m=b.metadata;
                if(!m.complete||m.map!=input.map||m.index>INT32_MAX||b.piece.brush!=int(m.index)||b.piece.contents!=m.contents
                    ||m.faces.size()>64||m.faces.size()>65536-faces)return false;
                faces+=unsigned(m.faces.size());Model::Brush brush;brush.source=int(m.index);brush.contents=m.contents;brush.empty=b.empty;
                if(b.empty){if(!m.faces.empty())return false;model.brushes_.push_back(std::move(brush));continue;}
                if(m.faces.empty())return false;brush.box=m.faces[0].plane.source.boxFace>=0;
                std::set<int> provenance;std::vector<G::Plane> real;
                for(const auto& f:m.faces)
                {
                    const auto& p=f.plane;const auto& s=p.source;
                    if(!Plane(p)||!Surface(f.surface)||s.brush!=int(m.index)||s.cut!=G::Cut::Original)return false;
                    if(brush.box)
                    {
                        if(m.faces.size()!=6||f.bevel||s.side!=-1||s.plane!=-1||s.boxFace<0||s.boxFace>=6
                            ||!provenance.insert(s.boxFace).second)return false;
                        const unsigned axis=unsigned(s.boxFace)/2;const double sign=s.boxFace%2?-1.:1.;
                        for(unsigned a=0;a<3;++a)if(p.normal[a]!=(a==axis?sign:0))return false;
                    }
                    else if(s.boxFace!=-1||s.side<0||s.plane<0||!provenance.insert(s.side).second)return false;
                    if(!f.bevel)real.push_back(p);
                }
                if(!C::Prepare(real,brush.shape))return false;brush.faces=m.faces;model.brushes_.push_back(std::move(brush));
            }
            // A valid input is the complete selected subtree, including all
            // leaf/brush membership; reject cycles and unused/partial extras.
            struct Visit {std::int32_t index;bool exit=false;};std::vector<Visit> stack{{model.head_,false}};
            std::vector<unsigned char> nodeState(model.nodes_.size()),leafSeen(model.leaves_.size()),brushSeen(model.brushes_.size());
            while(!stack.empty())
            {
                const auto v=stack.back();stack.pop_back();
                if(v.index<0){auto i=unsigned(-1-v.index);if(leafSeen[i])continue;leafSeen[i]=1;
                    for(auto b:model.leaves_[i].brushes)brushSeen[b]=1;continue;}
                auto& state=nodeState[unsigned(v.index)];if(v.exit){state=2;continue;}if(state==1)return false;if(state==2)continue;
                state=1;const auto& n=model.nodes_[unsigned(v.index)];stack.push_back({v.index,true});
                stack.push_back({n.children[1],false});stack.push_back({n.children[0],false});
            }
            for(auto s:nodeState)if(s!=2)return false;for(auto s:leafSeen)if(!s)return false;for(auto s:brushSeen)if(!s)return false;
            output=std::move(model);return true;
        }
        catch(...){return false;}
    }
    bool Query(const Model& model,const G::Pose& pose,const Q::Ray& ray,Q::Word mask,Result& output,Limits limits)
    {
        try
        {
            if(!model.map_||!C::ValidInput(pose,ray)||!limits.work||limits.work>1u<<20||!limits.brushes||limits.brushes>4096
                ||!limits.axes||limits.axes>4u<<20)return false;
            Result result;unsigned work=0;std::vector<unsigned char> visited(model.brushes_.size());
            const G::V start{ray.start[0],ray.start[1],ray.start[2]},delta{ray.delta[0],ray.delta[1],ray.delta[2]};
            const bool point=ray.extents[0]==0&&ray.extents[1]==0&&ray.extents[2]==0;
            auto step=[&](){if(work>=limits.work)return false;++work;return true;};
            auto clearSurface=[&](){result.surface={true,"**empty**",0,0,0};result.trace.surfaceProps=result.trace.surfaceFlags=0;
                result.trace.disp=0;result.contact={};result.contactBrush=-1;result.generatedSurface=false;};
            auto contact=[&](const Model::Brush& b,const C::Feature& f)
            {
                const S::Surface* surface=nullptr;
                if(f.kind==C::Kind::Face)
                {for(const auto& face:b.faces)if(!face.bevel&&Same(face.plane.source,f.source)){if(surface)return false;surface=&face.surface;}}
                else if(f.kind==C::Kind::BoxAxis||f.kind==C::Kind::EdgeAxis)surface=&b.faces[0].surface;
                if(!surface)return false;
                result.surface=*surface;result.generatedSurface=f.kind!=C::Kind::Face;result.contact=f;result.contactBrush=b.source;
                auto& t=result.trace;t.surfaceProps=surface->props;t.surfaceFlags=surface->flags;t.disp=surface->displacement;
                t.distance=float(f.distance);unsigned type=3,signs=0;
                for(unsigned i=0;i<3;++i){t.normal[i]=float(f.normal[i]);if(t.normal[i]<0)signs|=1u<<i;
                    if(std::fabs(f.normal[i])==1&&f.normal[(i+1)%3]==0&&f.normal[(i+2)%3]==0)type=i;}
                t.planeMeta=type|(signs<<8);return true;
            };
            auto leaf=[&](unsigned index)
            {
                ++result.leafVisits;
                for(unsigned i:model.leaves_[index].brushes)
                {
                    if(!step())return false;if(visited[i])continue;visited[i]=1;const auto& b=model.brushes_[i];
                    if(b.empty||!(b.contents&mask))continue;
                    if(ray.swept&&(b.contents&mask)==0x80&&(mask&0x2000))
                    {bool nodraw=false;for(const auto& f:b.faces)nodraw=nodraw||bool(f.surface.flags&0x80);if(nodraw)continue;}
                    if(result.brushTests>=limits.brushes||result.axes>=limits.axes)return false;++result.brushTests;
                    C::Result r;if(!C::Sweep(b.shape,pose,ray,r,std::min(8192u,limits.axes-result.axes),
                        point?C::Axes::PointFaces:C::Axes::Complete))return false;result.axes+=r.axes;
                    auto& t=result.trace;
                    if(!ray.swept)
                    {
                        if(r.startInside){t.startsolid=t.allsolid=1;t.fraction=0;t.left=1;t.contents=b.contents;result.contentsBrush=b.source;}
                    }
                    else if(r.paddedIntersects&&(!b.box||r.intersects))
                    {
                        const float entry=float(r.paddedEnter),leave=float(b.box?r.paddedLeave:r.brushLeave);
                        const bool inside=r.startInside||(point&&t.left>entry);
                        if(inside)
                        {
                            t.startsolid=1;t.contents=b.contents;result.contentsBrush=b.source;
                            if(b.box?leave>=1:r.endInside){t.allsolid=1;t.fraction=0;if(!b.box)t.left=1;}
                            else if((b.box||leave!=1)&&leave>t.left)
                            {t.left=leave;if(t.fraction<=leave){t.fraction=1;clearSurface();}}
                        }
                        else if((b.box||r.paddedEnter<r.brushLeave)&&entry<t.fraction)
                        {if(!contact(b,r.contact))return false;t.fraction=entry;t.contents=b.contents;result.contentsBrush=b.source;}
                    }
                    if(!t.fraction)break;
                }
                return true;
            };
            if(!ray.swept)
            {
                std::deque<std::int32_t> pending;auto node=model.head_;bool nonSolid=false;
                while(true)
                {
                    if(!step())return false;
                    if(node>=0)
                    {
                        const auto& n=model.nodes_[unsigned(node)];const auto p=Transform(n.plane,pose);
                        const double distance=G::Dot(p.normal,start)-p.distance;double radius=0;
                        for(unsigned a=0;a<3;++a)radius+=std::fabs(p.normal[a])*(double(ray.extents[a])+1);
                        if(distance>=radius)node=n.children[0];else if(distance<-radius)node=n.children[1];
                        else{pending.push_back(n.children[0]);node=n.children[1];}continue;
                    }
                    const unsigned i=unsigned(-1-node);nonSolid=nonSolid||!(model.leaves_[i].contents&1);
                    if(!leaf(i))return false;if(result.trace.allsolid)break;
                    if(pending.empty())break;node=pending.front();pending.pop_front();
                }
                if(!nonSolid){auto& t=result.trace;t.startsolid=t.allsolid=1;t.fraction=0;t.left=1;}
            }
            else
            {
                struct Visit {std::int32_t node;double begin=0,end=1;G::V p1,p2;};
                std::vector<Visit> stack{{model.head_,0,1,start,G::Add(start,delta)}};
                while(!stack.empty())
                {
                    auto v=stack.back();stack.pop_back();if(!step())return false;
                    if(result.trace.fraction<=v.begin)continue;
                    if(v.node<0){if(!leaf(unsigned(-1-v.node)))return false;continue;}
                    const auto& n=model.nodes_[unsigned(v.node)];const auto p=Transform(n.plane,pose);
                    const double a=G::Dot(p.normal,v.p1)-p.distance,b=G::Dot(p.normal,v.p2)-p.distance;
                    double radius=0;for(unsigned i=0;i<3;++i)radius+=std::fabs(p.normal[i])*ray.extents[i];
                    if(a>radius&&b>radius){v.node=n.children[0];stack.push_back(v);continue;}
                    if(a<-radius&&b<-radius){v.node=n.children[1];stack.push_back(v);continue;}
                    unsigned side=0;double near=1,far=0;
                    if(a<b){side=1;near=(a-radius-.03125)/(a-b);far=(a+radius+.03125)/(a-b);}
                    else if(a>b){near=(a+radius+.03125)/(a-b);far=(a-radius-.03125)/(a-b);}
                    near=std::clamp(near,0.,1.);far=std::clamp(far,0.,1.);
                    const auto segment=G::Add(v.p2,G::Scale(v.p1,-1));
                    stack.push_back({n.children[side^1],v.begin+(v.end-v.begin)*far,v.end,G::Add(v.p1,G::Scale(segment,far)),v.p2});
                    stack.push_back({n.children[side],v.begin,v.begin+(v.end-v.begin)*near,v.p1,G::Add(v.p1,G::Scale(segment,near))});
                }
            }
            auto& t=result.trace;
            for(unsigned i=0;i<3;++i){const float origin=ray.start[i]+ray.offset[i];
                t.start[i]=origin+ray.delta[i]*t.left;t.end[i]=origin+ray.delta[i]*t.fraction;}
            if(t.left==1){t.allsolid=t.startsolid=1;t.fraction=0;for(unsigned i=0;i<3;++i)t.end[i]=ray.start[i]+ray.offset[i];}
            output=std::move(result);return true;
        }
        catch(...){return false;}
    }
}
