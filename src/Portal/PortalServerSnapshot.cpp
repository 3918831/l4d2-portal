#include "PortalServerSnapshot.h"
#include "PortalNativeEntityIdentity.h"
#include <cstring>

namespace PortalServerSnapshot
{
    namespace
    {
        namespace D=PortalClientDelivery;
        namespace I=PortalClientInventory;
        namespace N=PortalNativeEntityIdentity;
        using W=I::Word;
        using Memory=PortalBsp::IMemoryReader;
        using Current=D::Receiver::Current;

        class Guard final:public Memory
        {
            const Memory& source_;
            const Current& protected_;
            const Current& live_;
        public:
            Guard(const Memory& source,const Current& scope,const Current& live)
                :source_(source),protected_(scope),live_(live){}
            bool Ready()const{return live_()&&protected_()&&live_();}
            bool IsReadableRange(std::uintptr_t a,std::size_t n)const override
            {
                return Ready()&&source_.IsReadableRange(a,n)&&Ready();
            }
            bool Read(std::uintptr_t a,void* dst,std::size_t n)const override
            {
                return a&&n&&a<=UINT32_MAX-n&&Ready()&&source_.Read(a,dst,n)&&Ready();
            }
            template<typename T>bool Get(std::uintptr_t a,T& v)const{return Read(a,&v,sizeof(v));}
        };

        struct Frame {W tick,transmit[I::networkSlots/32];};
        struct Header {W tick,entries,count,indices,valid;};
        struct Entry {W type,serial,packed;};
        struct Edict {W flags,serial,network,unknown;};
        struct State
        {
            W clients,count,edicts;
            Frame frame;
            Header snapshot;
        };
        static_assert(sizeof(Frame)==260&&sizeof(Header)==20&&sizeof(Entry)==12&&sizeof(Edict)==16);
        static_assert(sizeof(State)==292);

        bool ReadState(const Guard& m,const Borrow& b,W tick,State& s)
        {
            if(!b.engine||b.engine>UINT32_MAX-0x645778||!b.server||b.server>UINT32_MAX-0x7f0764
                ||!b.recipient||b.recipient>UINT32_MAX-0x1f8ad||!b.frame||b.frame>UINT32_MAX-0x11c
                ||!b.snapshot||b.snapshot>UINT32_MAX-24)return false;
            const W sv=W(b.engine)+0x645558;
            const W slot=b.endpoint.slot;
            W value=0,edicts=0;
            unsigned char replay=0;
            // Engine server, recipient list, recipient CGameClient, current
            // pack, actual send frame and the retained CFrameSnapshot.
            if(slot>=I::networkSlots-1||I::Index(b.player)!=slot+1
                ||!m.Get(sv+12,value)||value!=tick
                ||!m.Get(sv+0x120,s.count)||s.count<=slot||s.count>=I::networkSlots
                ||!m.Get(sv+0x114,s.clients)||!s.clients||s.clients>UINT32_MAX-s.count*4
                ||!m.Get(s.clients+slot*4,value)||value!=b.recipient
                ||!m.Get(sv+0x214,edicts)||edicts>I::networkSlots||edicts<=slot+1
                ||!m.Get(sv+0x21c,s.edicts)||!s.edicts||s.edicts>UINT32_MAX-edicts*16)return false;
            if(!m.Get(b.recipient+0x30,value)||value!=slot
                ||!m.Get(b.recipient+0x34,value)||value!=slot+1
                ||!m.Get(b.recipient+0x1f8ac,replay)||replay
                ||!m.Get(b.recipient+0x1d770,value)||value!=b.frame
                ||!m.Get(b.recipient+0x1d774,value)||value!=s.edicts+(slot+1)*16
                ||!m.Get(b.recipient+0x1f77c,value)||value!=b.frame+12
                ||!m.Get(b.recipient+0x1f780,value)||value
                ||!m.Get(b.frame+0x110,value)||value
                ||!m.Get(b.frame+0x118,value)||value!=b.snapshot
                ||!m.Get(b.frame+8,s.frame)||s.frame.tick!=tick)return false;
            auto& h=s.snapshot;
            return m.Get(b.snapshot+4,h)&&h.tick==tick&&h.count==edicts
                &&h.valid>=2&&h.valid<=h.count&&h.entries&&h.indices
                &&h.entries<=UINT32_MAX-h.count*sizeof(Entry)&&h.indices<=UINT32_MAX-h.valid*2;
        }

        struct Identity
        {
            W entity,table,handle,id;
            Edict edict;
        };
        static_assert(sizeof(Identity)==32);
        bool Resolve(const Guard& m,const Borrow& b,const State& s,unsigned i,
            const Entry& row,Identity& v)
        {
            if(!row.type||row.type>UINT32_MAX-16||row.serial>1023)return false;
            const auto current=N::ResolveServerNetworkSlot(m,b.server,i);
            if(current.status!=N::LookupStatus::Found||((current.handle>>12)&1023)!=row.serial)return false;
            v.entity=W(current.entity);v.handle=current.handle;
            const W expected=s.edicts+16*i;
            W field=0;
            // Setter writes the full primary handle, then updates the low
            // ten bits at edict+4. Reconcile the same owner in both lists.
            if(!m.Get(v.entity,v.table)||!v.table||v.table>UINT32_MAX-12
                ||!m.Get(v.table+4,field)||field!=b.server+0x57540
                ||!m.Get(v.entity+0x28,field)||field!=expected
                ||!m.Get(expected,v.edict)||!v.edict.network||v.edict.unknown!=v.entity
                ||(v.edict.flags&2)||v.edict.serial!=row.serial
                ||!m.Get(row.type+12,v.id)||v.id>INT32_MAX)return false;
            return true;
        }

        bool ReadPack(const Guard& m,const Borrow& b,W tick,W maximum,D::Pack& result)
        {
            State before{},after{};
            if(!ReadState(m,b,tick,before))return false;
            const auto& h=before.snapshot;
            // The observed header is eleven bits. Keep the full allocation
            // bound separately even when the low bits at capacity are zero.
            if(maximum!=(h.count&(I::networkSlots-1)))return false;
            std::vector<Entry> entries(h.count),last(h.count);
            std::vector<std::uint16_t> indices(h.valid),tail(h.valid);
            if(!m.Read(h.entries,entries.data(),entries.size()*sizeof(Entry))
                ||!m.Read(h.indices,indices.data(),indices.size()*sizeof(std::uint16_t)))return false;
            for(unsigned i=0;i<I::networkSlots;++i)
                result.transmit.set(i,(before.frame.transmit[i/32]&(W(1)<<(i%32)))!=0);
            // TakeTickSnapshot creates a sorted array of active indices.
            // Entries outside the array are initialized null with serial -1.
            unsigned cursor=0;
            for(unsigned i=0;i<h.count;++i)
            {
                const bool listed=cursor<h.valid&&indices[cursor]==i;
                if(listed)++cursor;
                else if(entries[i].type||entries[i].serial!=UINT32_MAX||result.transmit[i])return false;
            }
            if(cursor!=h.valid)return false;
            std::vector<Identity> saved(h.valid);
            result.snapshot.reserve(h.valid);
            for(unsigned k=0;k<h.valid;++k)
            {
                const unsigned i=indices[k];auto& slot=saved[k];
                if(!Resolve(m,b,before,i,entries[i],slot))return false;
                result.snapshot.push_back({slot.handle,entries[i].serial,slot.id});
            }
            for(unsigned k=0;k<h.valid;++k)
            {
                const unsigned i=indices[k];Identity check{};
                if(!Resolve(m,b,before,i,entries[i],check)
                    ||std::memcmp(&check,&saved[k],sizeof(check)))return false;
            }
            if(!ReadState(m,b,tick,after)||std::memcmp(&before,&after,sizeof(before))
                ||!m.Read(h.entries,last.data(),last.size()*sizeof(Entry))
                ||std::memcmp(entries.data(),last.data(),entries.size()*sizeof(Entry))
                ||!m.Read(h.indices,tail.data(),tail.size()*sizeof(std::uint16_t))
                ||indices!=tail||!m.Ready())return false;
            result.key={b.endpoint.map,0,tick,b.endpoint.slot};
            result.recipient=b.player;
            result.source=D::Source::CurrentPack;
            return true;
        }
    }

    bool Commit(L::Ledger& book,const Memory& memory,Borrow b,L::Outcome outcome,
        const L::Image& image,const Current& scope,const Check& check)
    {
        const W tick=image.tick,maximum=image.maximum;
        try
        {
            return book.Observe(b.endpoint,outcome,image,[&](D::Pack& pack,const Current& live){
                Guard reader(memory,scope,live);
                return (!check||check(reader))&&ReadPack(reader,b,tick,maximum,pack)
                    &&(!check||check(reader));
            });
        }
        catch(...){book.Invalidate();return false;}
    }
}
