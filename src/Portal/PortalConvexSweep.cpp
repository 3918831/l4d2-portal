#include "PortalConvexSweep.h"
#include "PortalFloatValue.h"
#include <algorithm>
#include <cmath>
#include <cfenv>
#include <limits>
#if defined(_MSC_VER)
#include <xmmintrin.h>
#endif
namespace PortalConvexSweep
{
    namespace
    {
        bool Finite(double x){return std::isfinite(x)&&std::fabs(x)<1e6;}
        bool Finite(G::V v){return Finite(v.x)&&Finite(v.y)&&Finite(v.z);}
        bool Equal(G::V a,G::V b){return a.x==b.x&&a.y==b.y&&a.z==b.z;}
        bool Unit(G::V& v)
        {
            const double length=std::hypot(v.x,v.y,v.z);
            if(!std::isfinite(length)||length==0)return false;
            // Component division preserves an exactly axial direction as +/-1.
            // Multiplying by a rounded reciprocal can make a closed touching
            // hull spuriously outside by one double ulp; no epsilon is added.
            for(unsigned i=0;i<3;++i)v[i]/=length;return Finite(v);
        }
        using Expansion=std::vector<double>;
        Expansion Add(const Expansion& e,double b)
        {
            Expansion out;out.reserve(e.size()+1);double q=b;
            for(double a:e){const double sum=q+a,bv=sum-q,av=sum-bv,br=a-bv,ar=q-av,error=ar+br;
                if(error!=0)out.push_back(error);q=sum;}
            if(q!=0||out.empty())out.push_back(q);return out;
        }
        Expansion Sum(Expansion a,const Expansion& b,double sign=1)
        {for(double x:b)a=Add(a,sign*x);return a;}
        Expansion Product(double a,double b)
        {const double p=a*b,e=std::fma(a,b,-p);return e!=0?Expansion{e,p}:Expansion{p};}
        Expansion Scale(const Expansion& a,double b)
        {Expansion r;for(double x:a)r=Sum(r,Product(x,b));return r;}
        Expansion Product(const Expansion& a,const Expansion& b)
        {Expansion r;for(double x:a)for(double y:b)r=Sum(r,Product(x,y));return r;}
        double Estimate(const Expansion& a){double r=0;for(double x:a)r+=x;return r;}
        struct Projection {Expansion start,end,distance;};
        Projection TriangleProjection(const std::vector<G::V>& points,const G::Pose& pose,G::V normal,G::V start,G::V delta,G::V half)
        {
            Expansion support;bool found=false;
            for(auto p:points)
            {
                Expansion projected;
                for(unsigned a=0;a<3;++a)for(unsigned b=0;b<3;++b)
                    projected=Sum(projected,Scale(Product(pose.rotation.row[a][b],p[b]),normal[a]));
                if(!found||Sum(projected,support,-1).back()>0){support=std::move(projected);found=true;}
            }
            Expansion base,step,origin;
            for(unsigned a=0;a<3;++a)
            {
                origin=Sum(origin,Product(normal[a],pose.origin[a]));
                base=Sum(Sum(base,Product(normal[a],start[a])),Product(std::fabs(normal[a]),half[a]),-1);
                step=Sum(step,Product(normal[a],delta[a]));
            }
            base=Sum(Sum(base,origin,-1),support,-1);return {base,Sum(base,step),Sum(support,origin)};
        }
        void TriangleSides(const std::vector<G::V>& points,const G::Pose& pose,G::V normal,
            G::V start,G::V delta,G::V half,double& d1,double& d2,double& distance)
        {const auto p=TriangleProjection(points,pose,normal,start,delta,half);d1=Estimate(p.start);d2=Estimate(p.end);distance=Estimate(p.distance);}
        struct Ratio {Expansion n{0},d{1};};
        double Compare(const Ratio& a,const Ratio& b){return Sum(Product(a.n,b.d),Product(b.n,a.d),-1).back();}
        bool TriangleInterval(const std::vector<G::V>& points,const G::Pose& pose,const std::vector<Feature>& axes,
            G::V start,G::V delta,G::V half,double& enter,double& leave)
        {
            Ratio lower,upper;upper.n={1};
            for(const auto& axis:axes)
            {
                const auto p=TriangleProjection(points,pose,axis.normal,start,delta,half);
                const bool outside=p.start.back()>0,endOutside=p.end.back()>0;if(outside&&endOutside)return false;
                if(outside){Ratio t{p.start,Sum(p.start,p.end,-1)};if(Compare(t,lower)>0)lower=std::move(t);}
                else if(endOutside){Ratio t{Scale(p.start,-1),Sum(p.end,p.start,-1)};if(Compare(t,upper)<0)upper=std::move(t);}
            }
            enter=Estimate(lower.n)/Estimate(lower.d);leave=Estimate(upper.n)/Estimate(upper.d);
            return Compare(lower,upper)<=0;
        }
    }
    bool ValidInput(const G::Pose& pose,const Q::Ray& ray)
        {
            if(std::fegetround()!=FE_TONEAREST)return false;
#if defined(_MSC_VER)
            if(_mm_getcsr()&0x6000u)return false;
#endif
            if(!Finite(pose.origin)||!Finite(pose.angles)||ray.axis||ray.isRay>1||ray.swept>1)return false;
            const auto matrix=G::Rotation(pose.angles);
            for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j)
                if(!Finite(pose.rotation.row[i][j])||std::fabs(matrix.row[i][j]-pose.rotation.row[i][j])>1e-6)return false;
            double delta=0,extents=0;
            for(unsigned i=0;i<3;++i)
            {
                const double start=PortalFloatValue::Exact(ray.start[i]),step=PortalFloatValue::Exact(ray.delta[i]),
                    offset=PortalFloatValue::Exact(ray.offset[i]),half=PortalFloatValue::Exact(ray.extents[i]);
                if(!Finite(start)||!Finite(step)||!Finite(offset)||!Finite(half)||half<0)return false;
                delta+=step*step;extents+=half*half;
            }
            return bool(ray.swept)==(delta!=0)&&bool(ray.isRay)==(extents<1e-6);
        }
    bool Prepare(const std::vector<G::Plane>& input,Shape& output)
    {
        try
        {
            G::Piece piece;piece.planes=input;piece.contents=1;
            if(G::Make(piece)!=G::Result::Ok||piece.lines.size()>4096)return false;
            Shape shape;shape.points_=piece.points;shape.faces_=piece.planes;
            for(const auto& line:piece.lines)
            {
                if(line.ends[0]>=piece.points.size()||line.ends[1]>=piece.points.size())return false;
                auto direction=G::Add(piece.points[line.ends[1]],G::Scale(piece.points[line.ends[0]],-1));
                if(!Unit(direction))return false;
                bool duplicate=false;for(auto old:shape.edges_)if(Equal(old,direction)||Equal(old,G::Scale(direction,-1))){duplicate=true;break;}
                if(!duplicate)shape.edges_.push_back(direction);
            }
            shape.ready_=true;output=std::move(shape);return true;
        }
        catch(...){return false;}
    }
    bool PrepareTriangle(const std::array<G::Vertex,3>& input,Shape& output)
    {
        try
        {
            Q::Ray point;point.isRay=1;if(!ValidInput({},point))return false;
            Shape shape;shape.pointFacesComplete_=false;
            for(const auto& p:input)
            {
                const G::V v{PortalFloatValue::Exact(p.x),PortalFloatValue::Exact(p.y),PortalFloatValue::Exact(p.z)};
                if(!Finite(v))return false;shape.points_.push_back(v);
            }
            const auto a=G::Add(shape.points_[1],G::Scale(shape.points_[0],-1)),b=G::Add(shape.points_[2],G::Scale(shape.points_[0],-1));
            auto normal=G::Cross(a,b);if(!Unit(normal))return false;
            for(int sign:{-1,1}){const auto n=G::Scale(normal,sign);double d=G::Dot(n,shape.points_[0]);
                for(auto p:shape.points_)d=std::max(d,G::Dot(n,p));shape.faces_.push_back({n,d,{}});}
            for(unsigned i=0;i<3;++i){auto edge=G::Add(shape.points_[(i+1)%3],G::Scale(shape.points_[i],-1));
                if(!Unit(edge))return false;shape.edges_.push_back(edge);}
            shape.ready_=true;output=std::move(shape);return true;
        }
        catch(...){return false;}
    }
    bool Sweep(const Shape& shape,const G::Pose& pose,const Q::Ray& ray,Result& output,unsigned axisLimit,Axes mode)
    {
        try
        {
            if(!shape.ready_||!axisLimit||axisLimit>8192||!ValidInput(pose,ray))return false;
            if(mode!=Axes::Complete&&mode!=Axes::PointFaces)return false;
            const G::V half{PortalFloatValue::Exact(ray.extents[0]),PortalFloatValue::Exact(ray.extents[1]),PortalFloatValue::Exact(ray.extents[2])};
            if(mode==Axes::PointFaces&&(!shape.pointFacesComplete_||!Equal(half,{})))return false;
            const G::V basis[3]{{1,0,0},{0,1,0},{0,0,1}};
            std::vector<Feature> axes;
            auto add=[&](G::V normal,Kind kind,unsigned index,const G::Source& source)
            {
                if(Equal(normal,{}))return true;
                if(!Unit(normal))return false;
                // Only EXACT duplicates are removed. Near-parallel axes stay
                // normalized and participate: no small-cross-axis cutoff.
                for(const auto& old:axes)if(Equal(old.normal,normal))return true;
                if(axes.size()>=axisLimit)return false;
                G::V local;
                for(unsigned i=0;i<3;++i)local[i]=normal.x*pose.rotation.row[0][i]
                    +normal.y*pose.rotation.row[1][i]+normal.z*pose.rotation.row[2][i];
                double support=G::Dot(local,shape.points_[0]);
                for(auto point:shape.points_)support=std::max(support,G::Dot(local,point));
                Feature feature;feature.kind=kind;feature.index=index;feature.source=source;
                feature.normal=normal;feature.distance=support+G::Dot(normal,pose.origin);
                if(!std::isfinite(feature.distance))return false;
                axes.push_back(feature);return true;
            };
            for(unsigned i=0;i<shape.faces_.size();++i)
                if(!add(G::Apply(pose.rotation,shape.faces_[i].normal),Kind::Face,i,shape.faces_[i].source))return false;
            if(mode==Axes::Complete)
            {
                for(unsigned i=0;i<3;++i)for(int sign:{-1,1})
                    if(!add(G::Scale(basis[i],sign),Kind::BoxAxis,i,{}))return false;
                for(unsigned i=0;i<shape.edges_.size();++i)
                {
                    const auto edge=G::Apply(pose.rotation,shape.edges_[i]);
                    for(unsigned j=0;j<3;++j)for(int sign:{-1,1})
                        if(!add(G::Scale(G::Cross(edge,basis[j]),sign),Kind::EdgeAxis,3*i+j,{}))return false;
                }
            }
            const G::V start{PortalFloatValue::Exact(ray.start[0]),PortalFloatValue::Exact(ray.start[1]),PortalFloatValue::Exact(ray.start[2])},
                delta{PortalFloatValue::Exact(ray.delta[0]),PortalFloatValue::Exact(ray.delta[1]),PortalFloatValue::Exact(ray.delta[2])};
            Result result;result.axes=unsigned(axes.size());result.startInside=result.endInside=true;
            bool separated=false,selected=false;
            G::V magnitude;
            if(!shape.pointFacesComplete_)for(auto p:shape.points_)for(unsigned a=0;a<3;++a)magnitude[a]=std::max(magnitude[a],std::fabs(p[a]));
            for(auto axis:axes)
            {
                double radius=0;for(unsigned i=0;i<3;++i)radius+=std::fabs(axis.normal[i])*half[i];
                double d1=G::Dot(axis.normal,start)-axis.distance-radius;
                double d2=d1+G::Dot(axis.normal,delta);
                if(!shape.pointFacesComplete_)
                {
                    double scale=0;for(unsigned a=0;a<3;++a)
                    {double local=0;for(unsigned b=0;b<3;++b)local+=std::fabs(pose.rotation.row[a][b])*magnitude[b];
                        scale+=std::fabs(axis.normal[a])*(std::fabs(start[a])+std::fabs(delta[a])+std::fabs(pose.origin[a])+half[a]+local);}
                    // This threshold selects an exact projection fallback; it
                    // never accepts a gap, expands a triangle or changes epsilon.
                    const double bound=128*std::numeric_limits<double>::epsilon()*scale;
                    if(std::fabs(d1)<=bound||std::fabs(d2)<=bound)
                        TriangleSides(shape.points_,pose,axis.normal,start,delta,half,d1,d2,axis.distance);
                }
                const bool startOut=d1>0,endOut=d2>0;
                result.startInside=result.startInside&&!startOut;result.endInside=result.endInside&&!endOut;
                if(startOut&&endOut){separated=true;continue;}
                if(startOut==endOut)continue;
                const double denominator=d1-d2;
                if(startOut)
                {
                    result.enter=std::max(result.enter,d1/denominator);
                    const double padded=std::max(0.,d1-.03125)/denominator;
                    if(!selected||padded>result.paddedEnter){result.contact=axis;result.paddedEnter=padded;selected=true;}
                }
                else
                {
                    result.leave=std::min(result.leave,d1/denominator);
                    result.paddedLeave=std::min(result.paddedLeave,(d1-.03125)/denominator);
                    result.brushLeave=std::min(result.brushLeave,(d1+.03125)/denominator);
                }
            }
            result.intersects=!separated&&result.enter<=result.leave;
            if(!shape.pointFacesComplete_&&!separated&&std::fabs(result.enter-result.leave)
                <=128*std::numeric_limits<double>::epsilon()*std::max({1.,std::fabs(result.enter),std::fabs(result.leave)}))
                // Closed triangle contacts can have mathematically equal
                // entry/exit ratios which round to adjacent doubles. Compare
                // exact cross-products; never widen the interval by epsilon.
                result.intersects=TriangleInterval(shape.points_,pose,axes,start,delta,half,result.enter,result.leave);
            result.paddedIntersects=!separated&&result.paddedEnter<=result.paddedLeave;
            if(!result.paddedIntersects||result.startInside)result.contact={};
            output=result;return true;
        }
        catch(...){return false;}
    }
}
