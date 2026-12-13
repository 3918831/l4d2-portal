#include "PortalMovementLeaves.h"
#include "PortalBspData.h"
#include <array>
#include <cmath>
#include <cstring>
#include <float.h>
#include <utility>

namespace PortalMovementLeaves
{
    using Word=L::Word;
    using Index=std::uint16_t;
    static_assert(sizeof(void*)==4,"Frozen PE32 movement preparation");
    namespace
    {
        constexpr Word bsp=0x6883b0,dispCount=0x688768;
        thread_local bool* pending=nullptr;
        struct Scope
        {
            bool active=true;
            Scope(){pending=&active;}
            ~Scope(){pending=nullptr;}
        };
        struct Guarded final:L::Memory
        {
            const L::Memory& memory;
            const Scope& scope;
            std::function<bool()> check;
            mutable bool live=true;
            Guarded(const L::Memory& m,const Scope& s,std::function<bool()> c):
                memory(m),scope(s),check(std::move(c)){}
            bool Current()const
            {
                if(!live||!scope.active||!check()||!scope.active)live=false;
                return live;
            }
            bool IsReadableRange(std::uintptr_t at,std::size_t n)const override
            {
                if(!at||!n||n-1>UINT32_MAX-at||!Current()||!memory.IsReadableRange(at,n))live=false;
                return Current();
            }
            bool Read(std::uintptr_t at,void* to,std::size_t n)const override
            {
                if(!at||!n||n-1>UINT32_MAX-at||!Current()||!memory.Read(at,to,n))live=false;
                return Current();
            }
            template<class T>bool Array(Word at,Word n,std::vector<T>& v)const
            {
                if(!n)return true;
                if(!at||n>PortalBsp::kMaximumTableCount||n>(std::uint64_t(UINT32_MAX)+1-at)/sizeof(T))return false;
                v.resize(n);
                return Read(at,v.data(),n*sizeof(T));
            }
        };
        // Only stable map fields. Do not read unrelated engine objects
        // between the BSP directory and the terrain bounds.
        struct Directory
        {
            Word root,arrays[(0xcc-0x64)/4];
            struct {Word nominal,pointer,validated;} links;
            struct {Word count,trees,bounds;} terrain;
            bool Read(const Guarded& g,Word engine)
            {
                // The leaf builder attaches a validated range at +d0/+d4.
                // The adjacent nominal count can remain zero on this path.
                return g.Read(engine+bsp,&root,4)&&g.Read(engine+bsp+0x64,arrays,sizeof(arrays))&&
                    g.Read(engine+bsp+0xcc,&links,sizeof(links))&&g.Read(engine+dispCount,&terrain,sizeof(terrain));
            }
        };
        struct Leaf
        {
            Word contents,clusterArea;
            Index first,count,dispFirst,dispCount;
        };
        struct Terrain
        {
            float mins[4],maxs[4];
            Word counter,contents,pad[2];
        };
        static_assert(sizeof(Directory)==132&&sizeof(Leaf)==16&&sizeof(Terrain)==48);
        bool Valid(const PortalBspQuery::Plane& p)
        {
            const auto& a=p.normal;
            return std::isfinite(p.distance)&&std::isfinite(a.x)&&std::isfinite(a.y)&&
                std::isfinite(a.z)&&(a.x||a.y||a.z);
        }
        bool Intersects(const Terrain& t,const L::O::Bounds& b)
        {
            for(int j=0;j<3;++j)if(t.mins[j]>b.maxs[j]||t.maxs[j]<b.mins[j])return false;
            return true;
        }
        template<class Real>float Radius(const PortalBspQuery::Vector3& v,const float (&extent)[3])
        {
            // The target stores the projected radius once after its x87
            // multiply/add sequence. The signed distance uses scalar floats.
            return float((std::fabs(Real(v.y)*extent[1])+std::fabs(Real(v.x)*extent[0]))+
                std::fabs(Real(v.z)*extent[2]));
        }
    }

    struct Tables
    {
        Binding binding;
        Directory dir{};
        PortalBsp::QueryStorage tree;
        std::vector<Leaf> leaves;
        std::vector<Index> links;
        std::vector<Terrain> terrain;
        bool Matches(const Guarded& g)const
        {
            Directory current{};
            return current.Read(g,binding.engine)&&!std::memcmp(&dir,&current,sizeof(dir));
        }
        bool Load(const Guarded& g)
        {
            const auto base=binding.engine;
            if(!base||base>UINT32_MAX-dispCount-11||(base&3)||!binding.map||binding.renderLeaves<=0||
                !dir.Read(g,base)||dir.terrain.count>65536||dir.links.validated>PortalBsp::kMaximumTableCount||
                (dir.links.validated&&(!dir.terrain.count||(dir.links.pointer&1)))||
                (dir.terrain.count&&(!dir.terrain.bounds||(dir.terrain.bounds&15))))return false;
            const auto map=PortalBsp::CaptureSnapshot(g,base+bsp,binding.renderLeaves);
            if(!map.ready||map.rootNode!=dir.root||map.tables[6].canonicalCount>65536)return false;
            tree=PortalBsp::CaptureQueryStorage(g,map);
            if(!tree.ready||tree.invalidNodePlanePointers||tree.nodes.empty()||
                !g.Array(map.tables[4].arrayAddress,map.tables[4].canonicalCount,leaves)||
                !g.Array(dir.links.pointer,dir.links.validated,links)||
                !g.Array(dir.terrain.bounds,dir.terrain.count,terrain))return false;
            if(tree.leaves.size()!=leaves.size())return false;
            for(std::size_t i=0;i<leaves.size();++i)
            {
                const auto& l=leaves[i];
                if(l.first!=tree.leaves[i].firstLeafBrush||l.count!=tree.leaves[i].leafBrushCount||
                    std::size_t(l.first)+l.count>tree.leafBrushes.size()||
                    (l.dispCount&&std::size_t(l.dispFirst)+l.dispCount>links.size()))return false;
            }
            for(auto id:tree.leafBrushes)if(id>=tree.brushes.size())return false;
            for(auto id:links)
            {
                if(id>=terrain.size()||terrain[id].counter>=terrain.size())return false;
                const auto& t=terrain[id];
                for(unsigned j=0;j<3;++j)if(!std::isfinite(t.mins[j])||!std::isfinite(t.maxs[j])||
                    t.mins[j]>t.maxs[j])return false;
            }
            return Matches(g);
        }
        bool Walk(const L::O::Bounds& requested,Receipt& out)const
        {
            L::O::Bounds b;
            float center[3],extent[3];
            for(int j=0;j<3;++j)
            {
                if(requested.mins[j]>requested.maxs[j])return false;
                b.mins[j]=requested.mins[j]-1.f;b.maxs[j]=requested.maxs[j]+1.f;
                center[j]=(b.mins[j]+b.maxs[j])*.5f;
                extent[j]=b.maxs[j]-center[j];
                if(!std::isfinite(center[j])||!std::isfinite(extent[j])||extent[j]<0)return false;
            }
            unsigned control=0;
            if(_controlfp_s(&control,0,0))return false;
            const auto precision=control&_MCW_PC;
            if(precision!=_PC_53&&precision!=_PC_24)return false;
            std::vector<unsigned char> nodes(tree.nodes.size()),brushes(tree.brushes.size()),disps(terrain.size());
            std::array<int,1024> queue;
            unsigned head=0,tail=0;
            int index=0;
            for(;;)
            {
                if(index<0)
                {
                    const auto leaf=Word(-1-index);
                    if(leaf>=leaves.size())return false;
                    out.leaves.push_back(leaf);
                    const auto& l=leaves[leaf];
                    if(!(l.contents&1))out.world.nonSolid=true;
                    for(unsigned i=0;i<l.count;++i)
                    {
                        const auto id=tree.leafBrushes[l.first+i];
                        if(!brushes[id]){brushes[id]=1;out.world.brushes.push_back(id);}
                    }
                    for(unsigned i=0;i<l.dispCount;++i)
                    {
                        const auto id=links[l.dispFirst+i];
                        const auto& t=terrain[id];
                        if(disps[t.counter])continue;
                        disps[t.counter]=1;
                        if(Intersects(t,b))out.world.displacements.push_back(id);
                    }
                    if(head==tail)return true;
                    index=queue[head];head=(head+1)&1023;
                    continue;
                }
                if(Word(index)>=nodes.size()||nodes[index])return false;
                nodes[index]=1;
                const auto& n=tree.nodes[index];
                if(n.planeIndex>=tree.planes.size())return false;
                const auto& p=tree.planes[n.planeIndex];
                if(!Valid(p))return false;
                const auto& v=p.normal;
                const float d=(v.y*center[1]+v.x*center[0])+v.z*center[2]-p.distance;
                const float r=precision==_PC_53?Radius<double>(v,extent):Radius<float>(v,extent);
                if(!std::isfinite(d)||!std::isfinite(r))return false;
                if(d>=r){index=n.frontChild;continue;}
                index=n.backChild;
                if(d < -r)continue;
                // A split continues down the back child, with front
                // children queued FIFO. Never wrap over pending work.
                const unsigned next=(tail+1)&1023;
                if(next==head)return false;
                queue[tail]=n.frontChild;tail=next;
            }
        }
    };

    void Map::Clear()
    {
        if(pending)*pending=false;
        data.reset();
    }
    bool Map::Capture(const L::Memory& memory,Binding binding,const std::function<bool(const Binding&)>& current)
    {
        if(pending){Clear();return false;}
        Scope scope;
        data.reset();
        if(!current)return false;
        try
        {
            const Guarded g(memory,scope,[&](){return current(binding);});
            auto next=std::make_shared<Tables>();
            next->binding=binding;
            if(!next->Load(g)||!g.Current())return false;
            data=std::move(next);
            return true;
        }
        catch(...){return false;}
    }
    bool Map::Copy(const L::Memory& memory,const L::Preparation& p,const L::Current& current,Receipt& result)const
    {
        if(pending){*pending=false;return false;}
        Scope scope;
        const auto owned=data;
        if(!owned||!current||!p.complete||p.map!=owned->binding.map||p.engineBase!=owned->binding.engine)return false;
        try
        {
            const Guarded g(memory,scope,[&](){return data==owned&&current(p)&&data==owned;});
            Receipt next;
            if(!owned->Matches(g)||!owned->Walk(p.requested,next)||
                !L::CopyChecked(g,p,[&](const auto&){return g.Current();},next.world,next.list)||
                !owned->Matches(g)||!g.Current())return false;
            result=std::move(next);
            return true;
        }
        catch(...){return false;}
    }
}
