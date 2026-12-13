#include "PortalBrushMetadata.h"
#include "PortalFloatValue.h"
#include <cmath>
#include <cstring>
namespace PortalBrushMetadata
{
    namespace
    {
        struct Table { std::uint32_t count,pointer,validated; };
        struct SurfaceTable { std::uint32_t count,names,pointer,validated; };
        struct NativeBrush { std::uint32_t contents;std::uint16_t count,first; };
        struct Side { std::uint32_t plane;std::uint16_t surface,bevel; };
        struct Box { float lo[4],hi[4];std::uint16_t surfaces[6],padding[2]; };
        struct Plane { float normal[3],distance;std::uint32_t meta; };
        struct Surface { std::uint32_t name;std::int16_t props;std::uint16_t flags; };
        static_assert(sizeof(Table)==12&&sizeof(SurfaceTable)==16&&sizeof(NativeBrush)==8
            &&sizeof(Side)==8&&sizeof(Box)==48&&sizeof(Plane)==20&&sizeof(Surface)==8,"PE32 layout");
        bool Address(std::uint64_t a,std::size_t n)
        {return a&&a<=UINT32_MAX&&n&&n<=std::uint64_t(UINT32_MAX)+1-a;}
        // Record every byte consumed, including borrowed strings, and reread
        // before committing the owned result. Duplicate fields reuse the copy.
        class Reader
        {
            struct Observation { std::uint64_t at;std::vector<unsigned char> bytes; };
            const PortalBsp::IMemoryReader& memory_;
            std::vector<Observation> observations_;
        public:
            explicit Reader(const PortalBsp::IMemoryReader& m):memory_(m){}
            template<class T>bool Read(std::uint64_t a,T& v)
            {
                if(!Address(a,sizeof v))return false;
                for(const auto& o:observations_)if(o.at==a&&o.bytes.size()==sizeof v)
                {std::memcpy(&v,o.bytes.data(),sizeof v);return true;}
                if(observations_.size()>=16384||!memory_.IsReadableRange(std::uintptr_t(a),sizeof v)
                    ||!memory_.Read(std::uintptr_t(a),&v,sizeof v))return false;
                Observation o{a,std::vector<unsigned char>(sizeof v)};
                std::memcpy(o.bytes.data(),&v,sizeof v);observations_.push_back(std::move(o));return true;
            }
            bool TableRange(const Table& t,unsigned stride)
            {return t.count&&t.count<=1u<<20&&t.count==t.validated&&Address(t.pointer,std::size_t(t.count)*stride)
                &&memory_.IsReadableRange(t.pointer,std::size_t(t.count)*stride);}
            bool Name(std::uint32_t a,std::string& s)
            {
                for(unsigned i=0;i<=128;++i){char c;if(!Read(std::uint64_t(a)+i,c))return false;
                    if(!c)return !s.empty();if(i==128)return false;s+=c;}return false;
            }
            bool Unchanged()const
            {
                for(const auto& o:observations_){std::vector<unsigned char> now(o.bytes.size());
                    if(!memory_.IsReadableRange(std::uintptr_t(o.at),now.size())
                        ||!memory_.Read(std::uintptr_t(o.at),now.data(),now.size())||now!=o.bytes)return false;}return true;
            }
        };
        bool Known(const S::Surface& s)
        {return s.complete&&!s.name.empty()&&s.name.size()<=128&&s.name.find('\0')==std::string::npos&&S::ValidBrushSurfaceBits(s.props);}
        bool Same(const S::Surface& a,const S::Surface& b)
        {return a.complete==b.complete&&a.name==b.name&&a.props==b.props&&a.flags==b.flags&&a.displacement==b.displacement;}
        bool Same(const G::Source& a,const G::Source& b)
        {return a.brush==b.brush&&a.plane==b.plane&&a.side==b.side&&a.boxFace==b.boxFace&&a.cut==b.cut;}
        bool SamePlane(const G::Plane& a,const G::Plane& b)
        {return std::fabs(a.distance-b.distance)<1e-5&&std::fabs(a.normal.x-b.normal.x)<1e-6
            &&std::fabs(a.normal.y-b.normal.y)<1e-6&&std::fabs(a.normal.z-b.normal.z)<1e-6;}
        bool Finite(double x){return std::isfinite(x)&&std::fabs(x)<1e6;}
        bool Finite(G::V v){return Finite(v.x)&&Finite(v.y)&&Finite(v.z);}
    }
    Brush Read(const PortalBsp::IMemoryReader& memory,Map map,const Q::GeometrySnapshot& expected,
        const std::function<bool()>& current,ReadDiagnostics* diagnostics)
    {
        auto fail=[](const char* reason){Brush b;b.reason=reason;return b;};
        try
        {
            if(diagnostics)*diagnostics={};
            if(!map.ready||!map.generation||!Address(map.base,0x24c)||!current||!current())return fail("map-unavailable");
            if(expected.planes.empty()||expected.planes.size()>64||expected.planeIndices.size()!=expected.planes.size()
                ||expected.sideIndices.size()!=expected.planes.size())return fail("geometry-size");
            Reader reader(memory);Table brushes{},sides{},boxes{},planes{};SurfaceTable surfaces{};
            const std::uint64_t base=map.base;
            if(!reader.Read(base+0xc0,brushes)||!reader.TableRange(brushes,8)||expected.brush>=brushes.count
                ||!reader.Read(base+0x23c,surfaces)||!surfaces.count||surfaces.count>2048
                ||surfaces.validated!=surfaces.count+1
                ||!reader.TableRange({surfaces.validated,surfaces.pointer,surfaces.validated},8))return fail("table-metadata");
            NativeBrush native{};
            if(!reader.Read(std::uint64_t(brushes.pointer)+8ull*expected.brush,native)
                ||native.contents!=expected.contents||native.first!=expected.firstSide
                ||(native.count==0xffff)!=expected.box)return fail("brush-mismatch");
            Box box{};
            if(expected.box)
            {
                if(expected.planes.size()!=6||!reader.Read(base+0x70,boxes)||!reader.TableRange(boxes,48)
                    ||native.first>=boxes.count||!reader.Read(std::uint64_t(boxes.pointer)+48ull*native.first,box))return fail("box-metadata");
                for(unsigned a=0;a<3;++a)if(!Finite(box.lo[a])||!Finite(box.hi[a])||box.lo[a]>=box.hi[a])return fail("box-bounds");
            }
            else if(native.count!=expected.planes.size()||!reader.Read(base+0x64,sides)||!reader.TableRange(sides,8)
                ||native.first>sides.count||native.count>sides.count-native.first
                ||!reader.Read(base+0x7c,planes)||!reader.TableRange(planes,20))return fail("side-metadata");
            Brush result;result.map=map.generation;result.index=expected.brush;result.contents=native.contents;
            for(unsigned i=0;i<expected.planes.size();++i)
            {
                Face face;auto& p=face.plane;
                p.source={int(expected.brush),-1,-1,-1,G::Cut::Original};
                if(expected.box)
                {
                    if(expected.planeIndices[i]!=-1||expected.sideIndices[i]!=-1)return fail("box-source-mismatch");
                    const unsigned axis=i/2;const bool positive=i%2==0;
                    p.normal[axis]=positive?1:-1;p.distance=positive?box.hi[axis]:-box.lo[axis];p.source.boxFace=int(i);
                    face.index=box.surfaces[axis+(positive?3:0)];
                }
                else
                {
                    Side side{};Plane plane{};const unsigned index=native.first+i;
                    if(expected.sideIndices[i]!=int(index)||!reader.Read(std::uint64_t(sides.pointer)+8ull*index,side)
                        ||side.plane<planes.pointer||(side.plane-planes.pointer)%20)return fail("side-source-mismatch");
                    const unsigned planeIndex=(side.plane-planes.pointer)/20;
                    if(planeIndex>=planes.count||expected.planeIndices[i]!=int(planeIndex)
                        ||!reader.Read(side.plane,plane))return fail("plane-source-mismatch");
                    p.normal={plane.normal[0],plane.normal[1],plane.normal[2]};p.distance=plane.distance;
                    p.source.plane=int(planeIndex);p.source.side=int(index);face.index=side.surface;face.bevel=side.bevel!=0;
                }
                const auto& e=expected.planes[i];
                if(!Finite(p.normal)||!Finite(p.distance)||std::fabs(G::Dot(p.normal,p.normal)-1)>.01
                    ||p.normal.x!=e.normal.x||p.normal.y!=e.normal.y||p.normal.z!=e.normal.z||p.distance!=e.distance)return fail("plane-mismatch");
                if(diagnostics){*diagnostics={};diagnostics->face=i;diagnostics->index=face.index;}
                if(face.index==0xffff)face.surface={true,"**empty**",0,0,0};
                else
                {
                    const auto address=std::uint64_t(surfaces.pointer)+8ull*face.index;
                    if(diagnostics)diagnostics->address=address;
                    Surface surface{};
                    if(face.index>=surfaces.validated)return fail("surface-index-out-of-range");
                    if(!reader.Read(address,surface))return fail("surface-unreadable");
                    if(diagnostics){diagnostics->surfaceRead=true;diagnostics->nameAddress=surface.name;
                        diagnostics->props=std::uint16_t(surface.props);diagnostics->flags=surface.flags;}
                    const bool named=reader.Name(surface.name,face.surface.name);
                    if(diagnostics){diagnostics->nameRead=named;diagnostics->name=face.surface.name;}
                    if(!named)return fail("surface-name-unavailable");
                    if(!S::ValidBrushSurfaceBits(std::uint16_t(surface.props)))return fail("surface-props-invalid");
                    face.surface.complete=true;face.surface.props=std::uint16_t(surface.props);face.surface.flags=surface.flags;
                }
                result.faces.push_back(std::move(face));
            }
            if(!current()||!reader.Unchanged()||!current())return fail("capture-changed");
            result.complete=true;result.reason="complete";return result;
        }
        catch(...){return fail("capture-exception");}
    }
    bool Bind(const Brush& brush,const std::vector<G::Piece>& pieces,const S::Surface* generated,S::Item& item)
    {
        if(!brush.complete||!brush.map||brush.index>INT32_MAX||brush.faces.empty()||brush.faces.size()>64
            ||pieces.empty()||pieces.size()>2048||item.kind!=S::Kind::Brush)return false;
        S::Item result=item;result.surfaces.clear();result.faces.clear();result.surfaceMap=brush.map;
        result.sourceIndex=brush.index;result.contents=brush.contents;result.contentsKnown=true;
        for(const auto& piece:pieces)
        {
            if(piece.brush!=int(brush.index)||piece.contents!=brush.contents||piece.planes.empty()||piece.planes.size()>64)return false;
            std::vector<S::Item::Face> faces;
            for(const auto& plane:piece.planes)
            {
                const S::Surface* surface=generated;bool bevel=false;
                if(plane.source.cut==G::Cut::Original)
                {
                    surface=nullptr;
                    for(const auto& original:brush.faces)if(Same(plane.source,original.plane.source)&&SamePlane(plane,original.plane))
                    {if(surface)return false;surface=&original.surface;bevel=original.bevel;}
                }
                if(!surface||!Known(*surface))return false;
                unsigned index=0;while(index<result.surfaces.size()&&!Same(result.surfaces[index],*surface))++index;
                if(index==result.surfaces.size()){if(index==64)return false;result.surfaces.push_back(*surface);}
                faces.push_back({index,bevel});
            }
            result.faces.push_back(std::move(faces));
        }
        item=std::move(result);return true;
    }
    bool ValidBinding(const std::vector<G::Piece>& pieces,const S::Item& item,std::uint64_t map)
    {
        if(item.faces.empty())return item.surfaceMap==0;
        if(!map||item.surfaceMap!=map||item.kind!=S::Kind::Brush||!item.contentsKnown
            ||item.sourceIndex>INT32_MAX||item.faces.size()!=pieces.size()||item.surfaces.empty()||item.surfaces.size()>64)return false;
        for(unsigned i=0;i<pieces.size();++i)
        {
            const auto& piece=pieces[i];
            if(piece.brush!=int(item.sourceIndex)||piece.contents!=item.contents||piece.planes.empty()
                ||piece.planes.size()>64||item.faces[i].size()!=piece.planes.size())return false;
            for(const auto& face:item.faces[i])if(face.surface>=item.surfaces.size()||!Known(item.surfaces[face.surface]))return false;
        }
        return true;
    }
    static unsigned ResolveFace(const std::vector<G::Piece>& pieces,const S::Item& item,const Q::Ray& ray,const G::Pose& pose,const Q::Trace& trace,G::Plane* resolved,unsigned onlyPiece=UINT32_MAX,bool fullVolume=false)
    {
        if(item.faces.empty()||!ValidBinding(pieces,item,item.surfaceMap)||trace.startsolid||trace.allsolid
            ||!std::isfinite(trace.fraction)||trace.fraction<0||trace.fraction>=1||ray.axis||ray.isRay>1||ray.swept>1)return UINT32_MAX;
        G::V center{},normal{trace.normal[0],trace.normal[1],trace.normal[2]};
        if(!Finite(normal)||std::fabs(G::Dot(normal,normal)-1)>.01||!Finite(pose.origin))return UINT32_MAX;
        for(unsigned i=0;i<3;++i)
        {
            if(!Finite(ray.start[i])||!Finite(ray.delta[i])||!Finite(ray.extents[i])||ray.extents[i]<0||!Finite(ray.offset[i]))return UINT32_MAX;
            center[i]=fullVolume?PortalFloatValue::Exact(ray.start[i])+PortalFloatValue::Exact(ray.delta[i])*PortalFloatValue::Exact(trace.fraction)
                :double(ray.start[i])+double(ray.delta[i])*trace.fraction;
            for(unsigned j=0;j<3;++j)if(!Finite(pose.rotation.row[i])
                ||std::fabs(G::Dot(pose.rotation.row[i],pose.rotation.row[j])-(i==j?1:0))>1e-5)return UINT32_MAX;
        }
        unsigned selected=UINT32_MAX;G::Plane selectedPlane;
        for(unsigned i=0;i<pieces.size();++i)
        {
            if(onlyPiece!=UINT32_MAX&&i!=onlyPiece)continue;
            std::vector<G::Plane> transformed;bool overlaps=true;
            for(auto p:pieces[i].planes)
            {
                p.normal=G::Apply(pose.rotation,p.normal);p.distance+=G::Dot(p.normal,pose.origin);
                if(!Finite(p.normal)||!Finite(p.distance))return UINT32_MAX;
                double support=0;for(unsigned a=0;a<3;++a)support+=std::fabs(p.normal[a])*(fullVolume?PortalFloatValue::Exact(ray.extents[a]):double(ray.extents[a]));
                if(G::Dot(p.normal,center)-p.distance-support>.125){overlaps=false;break;}
                transformed.push_back(p);
            }
            if(!overlaps)continue;
            for(unsigned j=0;j<transformed.size();++j)
            {
                const auto& p=transformed[j];const auto& face=item.faces[i][j];
                if(ray.isRay&&!fullVolume&&face.bevel)continue;
                double support=0;for(unsigned a=0;a<3;++a)support+=std::fabs(p.normal[a])*(fullVolume?PortalFloatValue::Exact(ray.extents[a]):double(ray.extents[a]));
                if(G::Dot(p.normal,normal)<.9999||std::fabs(G::Dot(p.normal,center)-p.distance-support)>.125)continue;
                if(selected!=UINT32_MAX&&!Same(item.surfaces[selected],item.surfaces[face.surface]))return UINT32_MAX;
                if(resolved&&selected!=UINT32_MAX&&!SamePlane(selectedPlane,p))return UINT32_MAX;
                selected=face.surface;selectedPlane=p;
            }
        }
        if(resolved&&selected!=UINT32_MAX)*resolved=selectedPlane;
        return selected;
    }
    unsigned Resolve(const std::vector<G::Piece>& pieces,const S::Item& item,const Q::Ray& ray,const G::Pose& pose,const Q::Trace& trace)
    {return ResolveFace(pieces,item,ray,pose,trace,nullptr);}
    unsigned ResolveTrace(const std::vector<G::Piece>& pieces,const S::Item& item,const Q::Ray& ray,const G::Pose& pose,Q::Trace& trace)
    {
        G::Plane plane;const unsigned surface=ResolveFace(pieces,item,ray,pose,trace,&plane);
        if(surface==UINT32_MAX)return surface;
        for(unsigned i=0;i<3;++i)trace.normal[i]=float(plane.normal[i]);
        trace.distance=float(plane.distance);
        // BSP PlaneTypeForNormal + CollisionBSPData_LoadPlanes/signbits.
        // Use the exported float normal; no epsilon snapping or hull support
        // is part of the geometric plane. High bytes are cplane_t padding.
        const float x=std::fabs(trace.normal[0]),y=std::fabs(trace.normal[1]),z=std::fabs(trace.normal[2]);
        unsigned type=x==1?0:y==1?1:z==1?2:x>=y&&x>=z?3:y>=x&&y>=z?4:5,bits=0;
        for(unsigned i=0;i<3;++i)if(trace.normal[i]<0)bits|=1u<<i;
        trace.planeMeta=type|(bits<<8);
        return surface;
    }
    unsigned ResolveValue(const std::vector<G::Piece>& pieces,const S::Item& item,const Q::Ray& ray,
        const G::Pose& pose,unsigned piece,const PortalConvexSweep::Feature& feature,Q::Trace& trace,bool& generated)
    {
        if(!ValidBinding(pieces,item,item.surfaceMap)||piece>=pieces.size()||piece>=item.faces.size()||item.faces[piece].empty()
            ||!PortalConvexSweep::ValidInput(pose,ray)||(!trace.startsolid&&!trace.allsolid&&trace.fraction>=1))return UINT32_MAX;
        Q::Trace candidate=trace;G::Plane plane;
        // Only face contacts may inherit a matching saved face. Box/edge axes
        // are generated even when nearly parallel to an original plane.
        unsigned surface=feature.kind==PortalConvexSweep::Kind::Face
            ?ResolveFace(pieces,item,ray,pose,trace,&plane,piece,true):UINT32_MAX;
        const bool derived=surface==UINT32_MAX;
        if(derived)surface=item.faces[piece].front().surface;
        if(!trace.startsolid&&!trace.allsolid)
        {
            if(feature.kind==PortalConvexSweep::Kind::None||!Finite(feature.normal)||!Finite(feature.distance)
                ||std::fabs(G::Dot(feature.normal,feature.normal)-1)>.01)return UINT32_MAX;
            // Saved planes identify material only. Their pre-vertex-rounding
            // normal must not replace the actual value hull's support plane.
            plane={feature.normal,feature.distance,{}};
        }
        if(surface>=item.surfaces.size()||!Known(item.surfaces[surface]))return UINT32_MAX;
        if(!trace.startsolid&&!trace.allsolid)
        {
            for(unsigned i=0;i<3;++i)candidate.normal[i]=PortalFloatValue::Rounded(plane.normal[i]);
            candidate.distance=PortalFloatValue::Rounded(plane.distance);
            const double x=std::fabs(PortalFloatValue::Exact(candidate.normal[0])),y=std::fabs(PortalFloatValue::Exact(candidate.normal[1])),z=std::fabs(PortalFloatValue::Exact(candidate.normal[2]));
            unsigned type=x==1?0:y==1?1:z==1?2:x>=y&&x>=z?3:y>=x&&y>=z?4:5,bits=0;
            for(unsigned i=0;i<3;++i)if(PortalFloatValue::Exact(candidate.normal[i])<0)bits|=1u<<i;
            candidate.planeMeta=type|(bits<<8);
        }
        generated=derived;trace=candidate;return surface;
    }
    bool CenterSegmentMayIntersect(const std::vector<G::Piece>& pieces,const Q::Ray& ray,const G::Pose& pose)
    {
        G::V start{ray.start[0],ray.start[1],ray.start[2]},delta{ray.delta[0],ray.delta[1],ray.delta[2]};
        if(!Finite(start)||!Finite(delta)||!Finite(pose.origin)||pieces.empty())return true;
        for(const auto& piece:pieces)
        {
            if(piece.planes.empty())return true;
            double enter=0,leave=1;bool outside=false;
            for(const auto& p:piece.planes)
            {
                const auto n=G::Apply(pose.rotation,p.normal);const double d=p.distance+G::Dot(n,pose.origin);
                if(!Finite(n)||!Finite(d))return true;
                const double a=G::Dot(n,start)-d,b=a+G::Dot(n,delta);
                if(a>0&&b>0){outside=true;break;}
                if(a>0){const double t=a/(a-b);if(t>enter)enter=t;}
                else if(b>0){const double t=a/(a-b);if(t<leave)leave=t;}
                if(enter>leave){outside=true;break;}
            }
            if(!outside)return true;
        }
        return false;
    }
}
