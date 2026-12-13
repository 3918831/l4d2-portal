#include "PortalBrushModelSnapshot.h"
#include "PortalBrushResource.h"
#include <cmath>
#include <cstring>
#include <map>
#include <set>
namespace PortalBrushModelSnapshot
{
    namespace R=PortalBrushResource;namespace Q=PortalQueryComparisonPolicy;
    namespace
    {
        struct RawPlane {float normal[3],distance;std::uint32_t meta;};
        struct RawNode {std::uint32_t plane;std::int32_t children[2];};
        // Target engine14de60: stride10h, contents+0, brush range+8/+a,
        // displacement range+c/+e. Cluster/area bytes are retained for reread.
        struct RawLeaf {std::uint32_t contents;std::uint16_t cluster,area,first,count,dispFirst,dispCount;};
        struct RawBrush {std::uint32_t contents;std::uint16_t count,first;};
        struct RawSide {std::uint32_t plane;std::uint16_t surface,bevel;};
        struct RawBox {float low[4],high[4];std::uint16_t surfaces[6],padding[2];};
        static_assert(sizeof(RawPlane)==20&&sizeof(RawNode)==12&&sizeof(RawLeaf)==16
            &&sizeof(RawBrush)==8&&sizeof(RawSide)==8&&sizeof(RawBox)==48,"Frozen PE32 BSP");
        bool Address(std::uint64_t a,std::size_t n)
        {return a&&a<=UINT32_MAX&&n&&n<=std::uint64_t(UINT32_MAX)+1-a;}
        bool Finite(double x){return std::isfinite(x)&&std::fabs(x)<1e6;}
        bool Valid(const Limits& l)
        {return l.nodes&&l.nodes<=65536&&l.leaves&&l.leaves<=65536&&l.brushes&&l.brushes<=4096
            &&l.faces&&l.faces<=65536&&l.references&&l.references<=1u<<20&&l.bytes&&l.bytes<=16u<<20;}
        // Reuse the face reader against a single coherent copy. Its local
        // rereads hit that copy; this OUTER reader finally rechecks the original
        // bytes consumed by both readers, including strings and raw tree data.
        class Observed final:public PortalBsp::IMemoryReader
        {
            const PortalBsp::IMemoryReader& memory_;const std::size_t limit_;
            mutable std::size_t bytes_=0;
            mutable std::map<std::pair<std::uintptr_t,std::size_t>,std::vector<unsigned char>> values_;
        public:
            Observed(const PortalBsp::IMemoryReader& m,std::size_t limit):memory_(m),limit_(limit){}
            bool IsReadableRange(std::uintptr_t a,std::size_t n)const override
            {return Address(a,n)&&memory_.IsReadableRange(a,n);}
            bool Read(std::uintptr_t a,void* out,std::size_t n)const override
            {
                if(!out||!Address(a,n))return false;
                const auto key=std::make_pair(a,n);const auto found=values_.find(key);
                if(found!=values_.end()){std::memcpy(out,found->second.data(),n);return true;}
                if(n>limit_-bytes_||!IsReadableRange(a,n))return false;
                std::vector<unsigned char> copy(n);if(!memory_.Read(a,copy.data(),n))return false;
                std::memcpy(out,copy.data(),n);values_.emplace(key,std::move(copy));bytes_+=n;return true;
            }
            template<class T>bool Get(std::uint64_t a,T& v)const
            {return Address(a,sizeof v)&&Read(std::uintptr_t(a),&v,sizeof v);}
            bool Unchanged()const
            {
                for(const auto& v:values_){std::vector<unsigned char> now(v.first.second);
                    if(!IsReadableRange(v.first.first,now.size())||!memory_.Read(v.first.first,now.data(),now.size())
                        ||now!=v.second)return false;}return true;
            }
            std::size_t Bytes()const{return bytes_;}
        };
        bool Plane(const Observed& m,const R::Snapshot& r,std::uint32_t address,G::Plane& out,int& index)
        {
            const auto& t=r.bspTables[2];
            if(address<t[1]||(address-t[1])%20)return false;
            const unsigned i=(address-t[1])/20;if(i>=t[0])return false;
            RawPlane p;if(!m.Get(address,p))return false;
            for(float v:p.normal)if(!Finite(v))return false;
            out.normal={p.normal[0],p.normal[1],p.normal[2]};out.distance=p.distance;
            if(!Finite(out.distance)||std::fabs(G::Dot(out.normal,out.normal)-1)>.01)return false;
            index=int(i);return true;
        }
        bool Geometry(const Observed& m,const R::Snapshot& r,unsigned index,const RawBrush& b,Q::GeometrySnapshot& g)
        {
            g.brush=index;g.contents=b.contents;g.firstSide=b.first;g.box=b.count==0xffff;
            if(g.box)
            {
                const auto& t=r.bspTables[1];RawBox box;
                if(b.first>=t[0]||!m.Get(std::uint64_t(t[1])+48ull*b.first,box))return false;
                for(unsigned a=0;a<3;++a)
                {
                    if(!Finite(box.low[a])||!Finite(box.high[a])||box.low[a]>=box.high[a])return false;
                    Q::Vec positive{},negative{};
                    if(a==0){positive.x=1;negative.x=-1;}if(a==1){positive.y=1;negative.y=-1;}if(a==2){positive.z=1;negative.z=-1;}
                    g.planes.push_back({positive,box.high[a]});g.planes.push_back({negative,-box.low[a]});
                }
                g.planeIndices.assign(6,-1);g.sideIndices.assign(6,-1);
            }
            else
            {
                const auto& t=r.bspTables[0];
                if(!b.count||b.count>64||b.first>t[0]||b.count>t[0]-b.first)return false;
                for(unsigned i=0;i<b.count;++i)
                {
                    const unsigned sideIndex=b.first+i;RawSide side;G::Plane p;int planeIndex=-1;
                    if(!m.Get(std::uint64_t(t[1])+8ull*sideIndex,side)||!Plane(m,r,side.plane,p,planeIndex))return false;
                    g.planes.push_back({{float(p.normal.x),float(p.normal.y),float(p.normal.z)},float(p.distance)});
                    g.planeIndices.push_back(planeIndex);g.sideIndices.push_back(int(sideIndex));
                }
            }
            return true;
        }
    }
    Snapshot Capture(const PortalBsp::IMemoryReader& memory,std::uintptr_t engine,int modelIndex,
        std::uint64_t map,const std::function<bool()>& current,Limits limits)
    {
        auto fail=[](const char* why){Snapshot s;s.reason=why;return s;};
        try
        {
            if(!map||!current||!Valid(limits)||!current())return fail("model-bsp-input-unavailable");
            const auto resource=R::Capture(memory,engine,modelIndex,R::Backend::Bsp);
            if(!resource.complete)return fail(resource.reason);
            Observed reader(memory,limits.bytes);Snapshot result;result.map=map;result.modelIndex=unsigned(modelIndex);result.headnode=resource.headnode;
            struct Visit {std::int32_t index;bool exit=false;};
            std::vector<Visit> stack{{resource.headnode,false}};
            std::map<unsigned,unsigned char> nodeState;std::set<unsigned> seenLeaves,seenBrushes;
            unsigned faces=0,references=0;
            while(!stack.empty())
            {
                if(!current())return fail("model-bsp-caller-changed");
                const auto visit=stack.back();stack.pop_back();
                if(visit.index>=0)
                {
                    const unsigned index=unsigned(visit.index);const auto& table=resource.bspTables[3];
                    if(index>=table[0])return fail("model-bsp-node-index");
                    if(visit.exit){nodeState[index]=2;continue;}
                    const auto found=nodeState.find(index);
                    if(found!=nodeState.end()){if(found->second==1)return fail("model-bsp-cycle");continue;}
                    if(result.nodes.size()>=limits.nodes)return fail("model-bsp-node-budget");
                    RawNode raw;Node node;int planeIndex=-1;node.index=index;
                    if(!reader.Get(std::uint64_t(table[1])+12ull*index,raw)
                        ||!Plane(reader,resource,raw.plane,node.plane,planeIndex))return fail("model-bsp-node-read");
                    node.plane.source.plane=planeIndex;node.children[0]=raw.children[0];node.children[1]=raw.children[1];
                    result.nodes.push_back(std::move(node));nodeState[index]=1;
                    stack.push_back({visit.index,true});stack.push_back({raw.children[1],false});stack.push_back({raw.children[0],false});
                    continue;
                }
                const auto leaf64=std::uint64_t(-1-std::int64_t(visit.index));const auto& lt=resource.bspTables[4];
                if(leaf64>=lt[0])return fail("model-bsp-leaf-index");
                const unsigned index=unsigned(leaf64);if(seenLeaves.count(index))continue;
                if(result.leaves.size()>=limits.leaves)return fail("model-bsp-leaf-budget");
                seenLeaves.insert(index);RawLeaf raw;
                if(!reader.Get(std::uint64_t(lt[1])+16ull*index,raw))return fail("model-bsp-leaf-read");
                if(raw.dispCount)return fail("model-bsp-displacement-unsupported");
                const auto& refs=resource.bspTables[5];
                if(raw.first>refs[0]||raw.count>refs[0]-raw.first)return fail("model-bsp-leaf-brush-range");
                if(raw.count>limits.references-references)return fail("model-bsp-reference-budget");references+=raw.count;
                Leaf leaf;leaf.index=index;leaf.contents=raw.contents;
                for(unsigned i=0;i<raw.count;++i)
                {
                    if(!current())return fail("model-bsp-caller-changed");
                    std::uint16_t bi=0;const auto& bt=resource.bspTables[6];
                    if(!reader.Get(std::uint64_t(refs[1])+2ull*(raw.first+i),bi)||bi>=bt[0])return fail("model-bsp-brush-index");
                    leaf.brushes.push_back(bi);if(seenBrushes.count(bi))continue;
                    if(result.brushes.size()>=limits.brushes)return fail("model-bsp-brush-budget");
                    seenBrushes.insert(bi);RawBrush native;
                    if(!reader.Get(std::uint64_t(bt[1])+8ull*bi,native))return fail("model-bsp-brush-read");
                    const unsigned count=native.count==0xffff?6:native.count;
                    if(count>64||count>limits.faces-faces)return fail("model-bsp-face-budget");faces+=count;
                    Brush brush;
                    if(!count)
                    {
                        brush.empty=true;brush.metadata.complete=true;brush.metadata.reason="empty-native-brush";
                        brush.metadata.map=map;brush.metadata.index=bi;brush.metadata.contents=native.contents;
                        brush.piece.brush=bi;brush.piece.contents=native.contents;
                    }
                    else
                    {
                        Q::GeometrySnapshot geometry;
                        if(!Geometry(reader,resource,bi,native,geometry))return fail("model-bsp-geometry-read");
                        brush.metadata=F::Read(reader,{engine+0x6883b0,map,true},geometry,current);
                        if(!brush.metadata.complete)return fail(brush.metadata.reason);
                        brush.piece.brush=bi;
                        // Make's legacy static-collision contract requires a
                        // nonzero tag. This is a pure temporary topology input,
                        // never a published/masked/native collision contents.
                        brush.piece.contents=native.contents?native.contents:1;
                        // VBSP AddBrushBevels adds axial/edge support planes
                        // for the ORIGINAL query axes. Keep every raw plane in
                        // metadata, but derive physical edges from real faces,
                        // as CPlaneList::BuildConvexForBrush does. Reusing old
                        // bevels as faces can create float-rounding slivers and
                        // cannot supply a rotated full-hull SAT representation.
                        for(const auto& face:brush.metadata.faces)if(!face.bevel)brush.piece.planes.push_back(face.plane);
                        if(G::Make(brush.piece)!=G::Result::Ok)return fail("model-bsp-topology-unavailable");
                        brush.piece.contents=native.contents;
                    }
                    result.brushes.push_back(std::move(brush));
                }
                result.leaves.push_back(std::move(leaf));
            }
            if(!current()||!R::Same(resource,R::Capture(memory,engine,modelIndex,R::Backend::Bsp))
                ||!reader.Unchanged()||!current())
                return fail("model-bsp-capture-changed");
            result.observedBytes=reader.Bytes();result.complete=true;result.reason="complete-model-bsp-values";return result;
        }
        catch(...){return fail("model-bsp-capture-exception");}
    }
}
