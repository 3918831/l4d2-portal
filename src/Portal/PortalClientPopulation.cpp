#include "PortalClientPopulation.h"
#include "PortalNativeEntityIdentity.h"
#include "PortalClientRemoval.h"
#include <cstring>

namespace PortalClientPopulation
{
    namespace
    {
        namespace D=PortalClientDelivery;
        namespace I=PortalClientInventory;
        using Memory=PortalBsp::IMemoryReader;
        constexpr unsigned slots=I::networkSlots;
        static_assert(slots==2048);
        struct Info {Word entity,serial,links[2];};
        struct Cache {Word networkable;std::uint16_t baseIndex,dormant;};
        struct Listing {Word highest;Cache rows[slots];};
        struct Packet {Word tick,words[slots/32];};
        struct Snapshot
        {
            Packet packet;
            Word table;
            Listing cache;
            Info info[slots];
        };
        static_assert(sizeof(Info)==16&&sizeof(Cache)==8&&sizeof(Packet)==260);
        static_assert(sizeof(Listing)==4+8*slots);

        // Neither the receiver mutex nor any other observer lock is held
        // across host calls. Stop on revocation even inside the identity read.
        template<class Context,class Provider> class ReadScope final : public Memory
        {
            const Memory& memory_;
            const Context& borrow_;
            const Provider& access_;
            const D::Receiver::Current& live_;
        public:
            ReadScope(const Memory& m,const Context& b,const Provider& a,const D::Receiver::Current& live)
                :memory_(m),borrow_(b),access_(a),live_(live){}
            bool Current()const{return live_()&&access_.Current(borrow_)&&live_();}
            bool IsReadableRange(std::uintptr_t a,std::size_t n)const override
            {
                return Current()&&memory_.IsReadableRange(a,n)&&Current();
            }
            bool Read(std::uintptr_t a,void* out,std::size_t n)const override
            {
                return Current()&&memory_.Read(a,out,n)&&Current();
            }
            template<class T> bool Get(std::uintptr_t address,T& value)const
            {
                return Read(address,&value,sizeof(value));
            }
            bool Describe(Word net,Links& out)const
            {
                return Current()&&access_.Describe(net,out)&&Current();
            }
        };
        using Guard=ReadScope<Borrow,Access>;
        using EventGuard=ReadScope<Event,Witness>;

        template<class C> bool ListAddress(const C& b)
        {
            return b.client&&b.client<=UINT32_MAX-0x74a574&&b.list==b.client+0x74a574
                &&b.list<=UINT32_MAX-0x24-sizeof(Listing);
        }

        template<class M,class C> bool ListMethods(const M& m,const C& b,Word& table)
        {
            // Frozen VClientEntityList003. A copied table must still have
            // the verified network, full handle, high index and array slots.
            Word methods[10];
            return m.Get(b.list,table)&&table&&table<=UINT32_MAX-sizeof(methods)
                &&m.Get(table,methods)&&methods[0]==b.client+0xb8d20
                &&methods[2]==b.client+0xbb4c0&&methods[6]==b.client+0xb8db0
                &&methods[9]==b.client+0xb8d40;
        }

        bool Copy(const Guard& m,const Borrow& b,Snapshot& s)
        {
            return ListMethods(m,b,s.table)
                &&m.Get(b.frame+8,s.packet)&&s.packet.tick==b.key.tick
                &&m.Get(b.list+0x24,s.cache)&&s.cache.highest<slots
                &&m.Get(b.list-0x10010,s.info);
        }

        struct Registration
        {
            Word callbacks,methods,primary;
            Cache row;
        };

        bool CheckRegistration(const EventGuard& m,const Event& b,Registration& s,bool releasing=false)
        {
            // Frozen client CBaseEntityList and VClientEntityList003 share
            // storage. Inspect the original old-handle argument on removal.
            const unsigned i=I::Index(b.handle);
            Word callbacks[2],setter,getter,networkable,handle;
            Info info;
            return ListAddress(b)&&b.entity&&b.entity<=UINT32_MAX-0x17c
                &&i<slots&&(b.handle>>12)<=1023
                &&m.Get(b.list-0x10014,s.callbacks)&&s.callbacks&&s.callbacks<=UINT32_MAX-8
                &&m.Get(s.callbacks,callbacks)&&callbacks[0]==b.client+0xbb8c0
                &&callbacks[1]==b.client+0xbb9e0&&ListMethods(m,b,s.methods)
                &&m.Get(b.list-0x10010+i*sizeof(Info),info)
                &&info.entity==b.entity&&info.serial==(b.handle>>12)
                &&m.Get(b.list+0x28+i*sizeof(Cache),s.row)
                &&s.row.networkable==b.entity+8&&s.row.dormant<=1
                &&(b.boundary==Boundary::Removing||s.row.dormant==1)
                &&m.Get(b.entity,s.primary)&&PortalClientRemoval::Unmarked(m,b.client,b.entity,s.primary)
                &&m.Get(s.primary+4,setter)&&setter==b.client+0x420f0
                &&m.Get(s.primary+8,getter)&&getter==b.client+0x42110
                &&m.Get(s.primary+16,networkable)&&networkable==b.client+0x194e0
                &&m.Get(b.entity+0x178,handle)
                &&handle==(b.boundary==Boundary::Removing&&!releasing?UINT32_MAX:b.handle);
        }

        bool Inspect(const EventGuard& m,const Event& b,D::Observation& out)
        {
            Registration first;
            if(!CheckRegistration(m,b,first))return false;
            Word descriptor=0;
            // Never call a descriptor getter on an entity in destruction.
            const bool adding=b.boundary==Boundary::Added;
            for(unsigned pass=0;pass<(adding?2u:1u);++pass)
            {
                Links links;
                if(adding&&(!m.Describe(first.row.networkable,links)
                    ||links.unknown!=b.entity||!links.clientClass
                    ||links.clientClass>UINT32_MAX-24))return false;
                Registration after;
                if(!CheckRegistration(m,b,after)||first.callbacks!=after.callbacks
                    ||first.methods!=after.methods||first.primary!=after.primary
                    ||std::memcmp(&first.row,&after.row,sizeof(Cache)))return false;
                if(adding)
                {
                    Word id;
                    if(!m.Get(links.clientClass+0x14,id)||id>INT32_MAX
                        ||(pass&&(descriptor!=links.clientClass||out.classId!=id)))return false;
                    out.classId=id;
                    descriptor=links.clientClass;
                }
            }
            out.instance=D::Instance(b.entity);
            return m.Current();
        }

        bool SameSlot(const Guard& m,const Borrow& b,const Snapshot& s,unsigned i)
        {
            Info info;
            Cache cache;
            return m.Get(b.list-0x10010+i*sizeof(Info),info)
                &&info.entity==s.info[i].entity&&info.serial==s.info[i].serial
                &&m.Get(b.list+0x28+i*sizeof(Cache),cache)
                &&cache.networkable==s.cache.rows[i].networkable&&cache.dormant==s.cache.rows[i].dormant;
        }

        struct Binding {Word primary=0,descriptor=0;};

        bool Identity(const Guard& m,const Borrow& b,const Info& row,Word handle,Binding& saved)
        {
            // Only admit the verified C_BaseEntity primary -> networkable
            // getter. Different layouts require separate target evidence.
            Word table=0,getter=0;
            if(!m.Get(row.entity,table)||!PortalClientRemoval::Unmarked(m,b.client,row.entity,table)
                ||(saved.primary&&saved.primary!=table)
                ||!m.Get(table+16,getter)||getter!=b.client+0x194e0)return false;
            saved.primary=table;
            const auto result=PortalNativeEntityIdentity::Read(m,row.entity,b.client,
                PortalStaticMetadata::Domain::Client,table);
            return result.complete&&result.handle==handle;
        }

        bool Scan(const Guard& m,const Borrow& b,D::Population& out)
        {
            if(!ListAddress(b)||!b.frame
                ||b.frame>UINT32_MAX-8-sizeof(Packet))return false;
            // OnRemoveEntity may legitimately occur during a drain. Only the
            // completed population, not that event, requires a stable list.
            PortalClientRemoval::Window queue;
            if(!queue.Open(m,b.client,b.list))return false;
            auto before=std::make_unique<Snapshot>();
            const auto& s=*before;
            if(!Copy(m,b,*before))return false;
            out.key=b.key;
            out.player=b.player;
            out.cells.resize(slots);
            std::vector<unsigned> occupied;
            for(unsigned i=0;i<slots;++i)
            {
                const auto& info=s.info[i];
                const auto& cache=s.cache.rows[i];
                const bool active=(s.packet.words[i/32]&(Word(1)<<(i%32)))!=0;
                out.transmit.set(i,active);
                auto& cell=out.cells[i];
                if(!cache.networkable&&!info.entity)
                {
                    // A removed object may leave its old dormant bit behind.
                    if(active)return false;
                    cell.presence=D::Presence::Empty;
                    continue;
                }
                // Removal can recompute highest before clearing CEntInfo.
                // Treat it only as an upper bound. Never truncate the scan.
                if(i>s.cache.highest||!info.entity||info.entity>UINT32_MAX-0x17c||queue.Includes(info.entity)
                    ||info.serial>1023||cache.networkable!=info.entity+8
                    ||cache.dormant!=(active?0:1))return false;
                cell.presence=active?D::Presence::Active:D::Presence::Dormant;
                cell.handle=(info.serial<<12)|i;
                cell.instance=D::Instance(info.entity);
                occupied.push_back(i);
            }

            std::vector<Binding> bindings(slots);
            for(unsigned pass=0;pass<2;++pass)
            {
                for(unsigned i:occupied)
                {
                    auto& cell=out.cells[i];
                    Links links;
                    Word id;
                    if(!SameSlot(m,b,s,i)||!Identity(m,b,s.info[i],cell.handle,bindings[i])
                        ||!m.Describe(s.cache.rows[i].networkable,links)||!queue.Stable(m)
                        ||links.unknown!=s.info[i].entity||!links.clientClass
                        ||links.clientClass>UINT32_MAX-24||!SameSlot(m,b,s,i)
                        ||!m.Get(links.clientClass+0x14,id)||id>INT32_MAX)return false;
                    if(pass&&(bindings[i].descriptor!=links.clientClass||cell.classId!=id))return false;
                    bindings[i].descriptor=links.clientClass;
                    cell.classId=id;
                }
            }
            // The last descriptor callback could also have affected an earlier
            // object, an empty entry, the class table or the delivered frame.
            for(unsigned i:occupied)
            {
                Word id;
                if(!SameSlot(m,b,s,i)||!Identity(m,b,s.info[i],out.cells[i].handle,bindings[i])
                    ||!m.Get(bindings[i].descriptor+0x14,id)||id!=out.cells[i].classId)return false;
            }
            auto after=std::make_unique<Snapshot>();
            return Copy(m,b,*after)&&s.table==after->table
                &&!std::memcmp(&s.packet,&after->packet,sizeof(Packet))
                &&!std::memcmp(&s.cache,&after->cache,sizeof(Listing))
                &&!std::memcmp(s.info,after->info,sizeof(s.info))&&queue.Unchanged(m)&&m.Current();
        }
    }

    bool BeforeRelease(const Memory& memory,Event event,const Witness& witness,const D::Receiver::Current& live)
    {
        try
        {
            EventGuard guard(memory,event,witness,live);
            Registration a,b;
            return event.boundary==Boundary::Removing&&CheckRegistration(guard,event,a,true)
                &&CheckRegistration(guard,event,b,true)&&!std::memcmp(&a,&b,sizeof(a))&&guard.Current();
        }
        catch(...){return false;}
    }

    bool Register(D::Receiver& receiver,const Memory& memory,Event event,const Witness& witness)
    {
        try
        {
            return receiver.Observe(event.key,event.boundary,event.handle,
                [&](D::Observation& out,const D::Receiver::Current& live){
                    return Inspect(EventGuard(memory,event,witness,live),event,out);
                });
        }
        catch(...){receiver.Invalidate();return false;}
    }

    I::Frame Capture(D::Receiver& receiver,const Memory& memory,Borrow borrow,const Access& access)
    {
        try
        {
            return receiver.Collect(borrow.key,[&](D::Population& out,const D::Receiver::Current& live){
                return Scan(Guard(memory,borrow,access,live),borrow,out);
            });
        }
        catch(...){receiver.Invalidate();return {};}
    }
}
