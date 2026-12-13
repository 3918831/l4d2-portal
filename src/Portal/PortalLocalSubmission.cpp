#include "PortalLocalSubmission.h"

#include <cstring>
namespace PortalLocalSubmission
{
    namespace
    {
        // Observer limits, independent of the host buffer allocation.
        constexpr W limit=256u*1024*8;
        bool Image(Section& s,W tick,L::Image& out)
        {
            if(!tick||tick>INT32_MAX||!s.bits||s.bits>=(1u<<20)
                ||s.header>limit||s.body!=s.header+(s.delta?83u:51u)
                ||s.end!=s.body+s.bits||s.end>limit
                ||(s.delta?(s.from<=0||W(s.from)>=tick):s.from!=-1)
                ||s.maximum>=L::I::networkSlots||s.updated>=L::I::networkSlots||s.baseline>1
                ||s.bytes.size()!=((s.body%8)+s.bits+7)/8)return false;
            out={tick,s.from,s.maximum,s.updated,s.baseline,s.updateBaseline,
                s.body%8,s.bits,std::move(s.bytes)};
            return true;
        }
        bool Copied(Sent& s,L::Image& image)
        {
            if(!s.copied||s.reset||s.overflow||!s.used||s.used>limit
                ||s.before>limit||s.remaining>limit-s.before||s.after!=s.before+s.used
                ||s.written.end>s.used||s.written.header>limit
                ||s.placed.header!=s.before+s.written.header)return false;
            if(s.written.delta)
            {
                // Equal space omits the whole update even on a positive return.
                if(s.used>=s.remaining||s.result<=0||s.queued||s.transmitted)return false;
            }
            else if(s.used>s.remaining||!s.queued||!s.transmitted||s.result)return false;
            L::Image placed;
            return Image(s.written,s.tick,image)&&Image(s.placed,s.tick,placed)
                &&L::SameImage(image,placed);
        }
    }

    namespace
    {
        struct Cursor
        {
            W debug,flags,valid,bytes,buffered,have,next,end,base;
            bool At(W offset,bool allowEnd)const
            {
                if((flags&255u)||!base||!bytes||bytes>limit/8
                    ||base>UINT32_MAX-bytes-4||end!=base+bytes
                    ||valid>bytes*8||offset>valid||!have||have>32)return false;
                // Seek at the physical end can advance a whole word past
                // the buffer with a one-bit sentinel. Never read that word.
                if(next==end+4)
                    return allowEnd&&offset==bytes*8&&have==1&&!buffered;
                const W head=bytes%4;
                if(next<base+head+4||next>end||(next-base-head)%4)return false;
                return (next-base)*8-have==offset;
            }
        };
        struct Message
        {
            W handler,maximum,updated,flags,baseline,from,bits;
            Cursor saved;
        };
        static_assert(sizeof(Cursor)==36&&sizeof(Message)==64);
        // Only check the portion the engine can take from its cached word.
        // All further bits come from the protected backing range.
        bool Buffered(const Section& s,const Cursor& c)
        {
            for(W i=0;i<c.have&&i<s.bits;++i)
            {
                const W j=s.body%8+i;
                if(((s.bytes[j/8]>>(j%8))&1u)!=((c.buffered>>i)&1u))return false;
            }
            return true;
        }
    }

    bool ReadDecoded(const R::Memory& m,R::Delivery d,Decoded b,const Current& live,Receipt& out)
    {
        try
        {
            const auto e=d.base.engine;
            if(!b.decoded||!e||e>UINT32_MAX-0x3584f4||!b.message||b.message>UINT32_MAX-0x90
                ||!b.outer||b.outer>UINT32_MAX-sizeof(Cursor)||!d.handler||d.handler>UINT32_MAX
                ||b.header>limit)return false;
            const auto get=[&](std::uintptr_t a,void* p,std::size_t n){
                return live()&&m.Read(a,p,n)&&live();
            };
            const auto sample=[&](Message& h,Cursor& c){
                W vt,process,decode;
                return get(b.message,&vt,4)&&vt==e+0x3584dc
                    &&get(vt+0xc,&process,4)&&process==e+0x53fe0
                    &&get(vt+0x14,&decode,4)&&decode==e+0x1d7390
                    &&get(b.message+0x50,&h,sizeof(h))&&h.handler==d.handler
                    &&get(b.outer,&c,sizeof(c));
            };
            Message h,last;
            Cursor c,again;
            if(!sample(h,c)||(h.flags&0xfefeu)||h.baseline>1
                ||h.maximum>=L::I::networkSlots||h.updated>=L::I::networkSlots
                ||!h.bits||h.bits>=(1u<<20)||h.saved.base!=c.base
                ||h.saved.bytes!=c.bytes||h.saved.valid!=c.valid)return false;
            Receipt r;
            auto& s=r.entity;
            s.delta=(h.flags&1)!=0;
            if(s.delta?(!h.from||h.from>INT32_MAX):h.from!=UINT32_MAX)return false;
            s.from=s.delta?int(h.from):-1;
            s.header=b.header;s.body=b.header+(s.delta?83:51);s.end=s.body+h.bits;
            if(!h.saved.At(s.body,false)||!c.At(s.end,true))return false;
            s.maximum=h.maximum;s.updated=h.updated;s.baseline=h.baseline;
            s.updateBaseline=(h.flags&256)!=0;s.bits=h.bits;
            const W start=c.base+s.body/8;
            s.bytes.resize((s.body%8+s.bits+7)/8);
            std::vector<unsigned char> check(s.bytes.size());
            if(!get(start,s.bytes.data(),s.bytes.size())||!Buffered(s,h.saved)
                ||!get(start,check.data(),check.size())||check!=s.bytes
                ||!sample(last,again)||std::memcmp(&h,&last,sizeof(h))
                ||std::memcmp(&c,&again,sizeof(c))||!live())return false;
            r.saved=s.body;r.cursor=s.end;r.available=c.valid;r.decoded=true;
            out=std::move(r);
            return true;
        }
        catch(...){return false;}
    }

    Result Observer::Send(std::shared_ptr<R::Link> link,const R::Memory& m,
        PortalServerSnapshot::Borrow b,const Current& scope,const Issue& issue)
    {
        if(!link||!link->Live())return Result::Lost;
        const auto revision=link->revision_.load();
        if(link->sending_.exchange(true)){link->Invalidate();return Result::Lost;}
        const auto live=[&]{return link->Live()&&link->revision_.load()==revision;};
        Result outcome=Result::Lost;
        Observation v;
        try
        {
            const Current current=[&]{return live()&&scope()&&live();};
            const auto ep=link->endpoint_;
            if(b.endpoint.map!=ep.map||b.endpoint.generation!=ep.generation
                ||b.endpoint.slot!=ep.slot||b.endpoint.path!=ep.path
                ||b.engine>UINT32_MAX||link->engine_!=L::D::Instance(W(b.engine))
                ||b.recipient>UINT32_MAX||link->recipient_!=L::D::Instance(W(b.recipient)))
                link->Close();
            if(current()&&link->ConfirmRecipient(m,b,current)&&current()
                &&issue(v,current)&&current()&&v.realLocal)
            {
                if(auto skip=std::get_if<Skip>(&v.content))
                {
                    if(skip->transmitted&&(skip->repeated||skip->waiting>0)
                        &&link->ConfirmRecipient(m,b,current)&&current())
                        outcome=Result::Unchanged;
                }
                else if(auto s=std::get_if<Sent>(&v.content))
                {
                    L::Image image;
                    if(Copied(*s,image)&&live()
                        &&link->Commit(m,b,L::Outcome::Committed,image,current))
                        outcome=Result::Pending;
                }
            }
        }
        catch(...){outcome=Result::Lost;}
        // A cancellation may arrive after the host identified this tick
        // but before it returned. Never assign that tick a different pack.
        if(link->Live()&&(outcome==Result::Lost||!live()))
        {
            const auto s=std::get_if<Sent>(&v.content);
            link->InvalidateThrough(v.realLocal&&s?s->tick:0);
        }
        link->sending_.store(false);
        return live()?outcome:Result::Lost;
    }

    L::D::Key Observer::Receive(std::shared_ptr<R::Link> link,R::Packet packet,const R::Memory& m,
        R::Delivery d,const Current& scope,const Read& read)
    {
        if(!link||!link->StartMessage(packet))return {};
        const auto live=[&]{return link->Live()&&link->revision_.load()==link->borrowRevision_;};
        L::D::Key key;
        W tick=0;
        try
        {
            const Current current=[&]{return live()&&scope()&&live();};
            W stage,delta,stage2,tick2,delta2;
            Receipt r;
            L::Image image;
            // Retire even before the first scope check. A read may re-enter
            // the query code. An unchanged entity's creation history survives.
            if(link->book_->RetirePublished(link->endpoint_)
                &&link->Sample(m,d,scope,stage,tick,delta)
                &&current()&&read(r,current)&&current()&&r.decoded&&!r.overflow
                &&r.saved==r.entity.body&&r.cursor==r.entity.end
                &&r.cursor<=r.available&&r.available<=limit
                &&Image(r.entity,tick,image)&&link->Accepts(image,stage,tick,delta)
                &&link->Sample(m,d,scope,stage2,tick2,delta2)
                &&stage2==stage&&tick2==tick&&delta2==delta&&live())
                key=link->book_->Begin(link->endpoint_,image);
        }
        catch(...){key={};}
        if(link->Live()&&(!key.update||!live()))link->InvalidateThrough(tick);
        return link->CompleteBegin(key);
    }
}
