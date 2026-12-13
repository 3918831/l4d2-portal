#include "PortalMovementList.h"
#include <cmath>
#include <cstring>
#include <utility>

namespace PortalMovementList
{
    namespace
    {
        // The public view starts at the second vptr. Offsets below are
        // relative to the complete object, including its enumerator.
        constexpr Word bytes=0x548,actorOffset=0xf8,propOffset=0x310;
        struct Pair { Word entity,collideable; };
        struct Vector { Word data,capacity,grow,initial; };
        struct Tail { Word count,mirror; };
        struct End { O::Bounds stored;Word owner;unsigned char nonSolid,padding[3]; };
        static_assert(sizeof(Pair)==8&&sizeof(Vector)==16&&sizeof(Tail)==8&&sizeof(End)==32);
        struct IndexLane { Vector storage;Tail tail; };
        struct Header
        {
            Word tables[2];
            Vector actors,props;
            Tail actorTail,propTail;
            End end;
            IndexLane brushes,displacements;
        };
        // A nested reader cannot establish which publication it interrupted.
        thread_local bool* pending=nullptr;
        struct Scope
        {
            bool valid=true;
            Scope(){pending=&valid;}
            ~Scope(){pending=nullptr;}
        };
        struct Reader
        {
            const Memory& memory;
            const Preparation& p;
            const Current& current;
            const Scope& scope;
            Word base;
            const BspMembers* bsp;
            bool Active()const{return scope.valid&&current(p)&&scope.valid;}
            bool Read(Word address,void* dest,std::size_t n)const
            {
                return address&&!(address&3)&&n&&n-1<=UINT32_MAX-address&&Active()&&
                    memory.Read(address,dest,n)&&Active();
            }
            bool Lane(const Vector& v,const Tail& t,Word offset)const
            {
                if(!v.data||(v.data&3)||v.data!=t.mirror||t.count>v.capacity||t.count>4096||
                    v.capacity<64||v.capacity>(std::uint64_t(UINT32_MAX)+1-v.data)/sizeof(Pair))return false;
                if(v.data==base+offset+16)return v.capacity==64&&v.grow==UINT32_MAX;
                // Fixed storage becomes growable when the 65th member is added.
                // Reset can retain that allocation even when the lane is empty.
                return v.grow<=INT32_MAX&&v.capacity>64&&
                    (std::uint64_t(v.data)+v.capacity*sizeof(Pair)<=base||v.data>base+bytes-1);
            }
            bool Indices(IndexLane& lane,Word offset,Word limit,std::size_t expected)const
            {
                auto& v=lane.storage;
                auto& t=lane.tail;
                if(!Read(base+offset,&v,sizeof(v))||
                    !Read(base+offset+sizeof(v)+2*limit,&t,sizeof(t)))return false;
                if(!v.data||(v.data&3)||v.data!=t.mirror||t.count!=expected||t.count>v.capacity||
                    t.count>65536||v.capacity<limit||v.capacity>(std::uint64_t(UINT32_MAX)+1-v.data)/2)return false;
                if(v.data==base+offset+16)return v.capacity==limit&&v.grow==UINT32_MAX;
                return v.capacity>limit&&v.grow<=INT32_MAX&&
                    (std::uint64_t(v.data)+v.capacity*2ull<=base||v.data>base+bytes-1);
            }
            static bool Disjoint(const Header& h)
            {
                const Vector lanes[]={h.brushes.storage,h.displacements.storage,h.actors,h.props};
                for(unsigned i=0;i<4;++i)for(unsigned j=0;j<i;++j)
                {
                    const auto end=[](const Vector& v,unsigned k){
                        return std::uint64_t(v.data)+v.capacity*(k<2?2ull:8ull);
                    };
                    if(lanes[i].data<end(lanes[j],j)&&lanes[j].data<end(lanes[i],i))return false;
                }
                return true;
            }
            bool Capture(Header& h)const
            {
                if(!Read(base,h.tables,sizeof(h.tables))||h.tables[0]!=p.engineBase+0x38766c||
                    h.tables[1]!=p.engineBase+0x387658||
                    !Read(base+actorOffset,&h.actors,sizeof(Vector))||
                    !Read(base+actorOffset+0x210,&h.actorTail,sizeof(Tail))||
                    !Read(base+propOffset,&h.props,sizeof(Vector))||
                    !Read(base+propOffset+0x210,&h.propTail,sizeof(Tail))||
                    !Read(base+0x528,&h.end,sizeof(End))||h.end.owner!=p.owner||h.end.nonSolid>1||
                    !Lane(h.actors,h.actorTail,actorOffset)||!Lane(h.props,h.propTail,propOffset)||
                    h.actorTail.count+h.propTail.count!=p.inserted.size())return false;
                if(bsp&&((h.end.nonSolid!=0)!=bsp->nonSolid||
                    !Indices(h.brushes,8,64,bsp->brushes.size())||
                    !Indices(h.displacements,0xa0,32,bsp->displacements.size())||!Disjoint(h)))return false;
                const auto& b=h.end.stored;
                for(unsigned i=0;i<3;++i)
                {
                    const float lo=p.requested.mins[i],hi=p.requested.maxs[i];
                    if(!std::isfinite(lo)||!std::isfinite(hi)||lo>hi||
                        b.mins[i]!=lo-1.f||b.maxs[i]!=hi+1.f)return false;
                }
                return true;
            }
            template<class T>bool Check(Word address,const std::vector<T>& expected)const
            {
                if(expected.empty())return true;
                const auto n=expected.size()*sizeof(T);
                std::vector<T> observed(expected.size());
                return Read(address,observed.data(),n)&&!std::memcmp(observed.data(),expected.data(),n);
            }
        };
    }

    static bool CopyImpl(const Memory& memory,const Preparation& p,const Current& current,
                         const BspMembers* bsp,F::Prepared& result)
    {
        using Domain=F::S::P::Domain;
        if(pending){*pending=false;return false;}
        if(!current||!p.complete||!p.map||!p.invocation||!p.generation||p.player==UINT32_MAX||
            (p.domain!=Domain::Client&&p.domain!=Domain::Server)||!p.owner||!p.engineBase||
            p.engineBase>UINT32_MAX-0x38766c||p.list<=4||p.list-4>UINT32_MAX-(bytes-1)||
            p.inserted.size()>4096)return false;
        Scope scope;
        try
        {
            Reader read{memory,p,current,scope,p.list-4,bsp};
            Header first{},last{};
            if(!read.Capture(first))return false;
            F::Prepared copy{p.domain,p.map,p.invocation,p.generation,p.player,p.list,first.end.stored,false,{}};
            std::vector<Pair> actors,props;
            actors.reserve(first.actorTail.count);props.reserve(first.propTail.count);
            copy.members.reserve(p.inserted.size());
            for(const auto& i:p.inserted)
            {
                if(!i.collideable)return false;
                if(const auto* prop=std::get_if<O::Prop>(&i.key))props.push_back({prop->token,i.collideable});
                else actors.push_back({Word(std::get<O::Actor>(i.key).partition.token),i.collideable});
                copy.members.push_back(i.key);
            }
            if(actors.size()!=first.actorTail.count||props.size()!=first.propTail.count||
                !O::ValidMembers(p.domain,p.map,copy.members))return false;
            for(int pass=0;pass<2;++pass)
                if(!read.Check(first.actors.data,actors)||!read.Check(first.props.data,props)||
                    (bsp&&(!read.Check(first.brushes.storage.data,bsp->brushes)||
                           !read.Check(first.displacements.storage.data,bsp->displacements))))return false;
            if(!read.Capture(last)||first.actors.data!=last.actors.data||first.props.data!=last.props.data||
                first.actors.capacity!=last.actors.capacity||first.props.capacity!=last.props.capacity||
                first.actorTail.count!=last.actorTail.count||first.propTail.count!=last.propTail.count||
                first.end.nonSolid!=last.end.nonSolid||
                (bsp&&(std::memcmp(&first.brushes,&last.brushes,sizeof(IndexLane))||
                       std::memcmp(&first.displacements,&last.displacements,sizeof(IndexLane))))||
                !read.Active())return false;
            copy.complete=true;
            result=std::move(copy);
            return true;
        }
        catch(...){return false;}
    }

    bool Copy(const Memory& memory,const Preparation& p,const Current& current,F::Prepared& result)
    {
        return CopyImpl(memory,p,current,nullptr,result);
    }
    bool CopyChecked(const Memory& memory,const Preparation& p,const Current& current,
                     const BspMembers& bsp,F::Prepared& result)
    {
        return CopyImpl(memory,p,current,&bsp,result);
    }
}
