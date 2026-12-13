#include "PortalLocalDelivery.h"
#include <algorithm>

namespace PortalLocalDelivery
{
    namespace
    {
        bool Same(Endpoint a,Endpoint b)
        {
            return a.path==Path::LocalPrimary&&a.map&&a.generation&&a.slot<I::networkSlots-1
                &&b.path==a.path&&b.map==a.map&&b.generation==a.generation&&b.slot==a.slot;
        }
        bool Bounded(const Image& im)
        {
            return im.tick&&im.tick<=INT32_MAX
                &&(im.from==-1||(im.from>0&&Word(im.from)<im.tick))
                &&im.maximum<I::networkSlots&&im.updated<I::networkSlots&&im.baseline<=1
                &&im.bits>0&&im.bits<(1u<<20)&&im.first<8
                &&im.bytes.size()==(im.first+im.bits+7)/8;
        }
        unsigned Octet(const Image& im,unsigned i)
        {
            unsigned pair=im.bytes[i];
            if(im.first&&i+1<im.bytes.size())pair|=unsigned(im.bytes[i+1])<<8;
            const unsigned rest=im.bits-i*8;
            return (pair>>im.first)&(rest>=8?255u:(1u<<rest)-1);
        }
        bool Equal(const Image& a,const Image& b)
        {
            if(a.tick!=b.tick||a.from!=b.from||a.maximum!=b.maximum||a.updated!=b.updated
                ||a.baseline!=b.baseline||a.updateBaseline!=b.updateBaseline||a.bits!=b.bits)return false;
            for(unsigned i=0;i<(a.bits+7)/8;++i)if(Octet(a,i)!=Octet(b,i))return false;
            return true;
        }
        bool Valid(const D::Pack& pack,Endpoint ep,Word tick)
        {
            if(pack.key.update||pack.key.generation||pack.key.map!=ep.map||pack.key.slot!=ep.slot||pack.key.tick!=tick
                ||pack.source!=D::Source::CurrentPack||I::Index(pack.recipient)!=ep.slot+1
                ||pack.snapshot.size()>I::networkSlots||!pack.transmit[0]||!pack.transmit[ep.slot+1])return false;
            D::Bits seen;
            for(const auto& entry:pack.snapshot)
            {
                const Word i=I::Index(entry.handle);
                if(i>=I::networkSlots||seen[i]||entry.classId>INT32_MAX
                    ||entry.wireSerial!=((entry.handle>>12)&1023u)
                    ||(i==ep.slot+1&&pack.recipient!=entry.handle))return false;
                seen.set(i);
            }
            return (seen&pack.transmit)==pack.transmit;
        }
    }

    bool SameImage(const Image& a,const Image& b)
    {
        return Bounded(a)&&Bounded(b)&&Equal(a,b);
    }

    bool Ledger::RetirePublished(Endpoint ep)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return (Same(endpoint_,ep)&&owner_==std::this_thread::get_id()&&!borrowing_
            &&!active_.update&&receiver_.RetirePublished())||Fail();
    }

    bool Ledger::Match(D::Key key)const
    {
        return std::this_thread::get_id()==owner_&&key.update&&key.update==active_.update
            &&key.tick==active_.tick&&key.slot==active_.slot&&key.map==active_.map
            &&key.generation==active_.generation;
    }
    bool Ledger::Fail()
    {
        permitted_.store(false);
        receiver_.Invalidate();
        pending_.clear();accepted_.clear();active_={};
        // Keep the high-water mark. Revocation must never allow reassignment
        // of a consumed tick to a newer server lifetime in this generation.
        return false;
    }
    void Ledger::Invalidate(Word through)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if(through<=INT32_MAX&&through>high_)high_=through;
        Fail();
    }
    bool Ledger::Record(const Emission& e)
    {
        try
        {
            return Observe(e.endpoint,e.outcome,e.image,[&](D::Pack& pack,const D::Receiver::Current& live){
                pack=e.pack;
                return live();
            });
        }
        catch(...){Invalidate();return false;}
    }

    bool Ledger::Observe(Endpoint endpoint,Outcome outcome,const Image& image,const Reader& read)
    {
        Item item;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if(!Same(endpoint_,endpoint)||!image.tick||image.tick>INT32_MAX||image.tick<=high_)return Fail();
            high_=image.tick;
            if(producing_||outcome!=Outcome::Committed||!Bounded(image)
                ||pending_.size()>=limit||serial_==UINT64_MAX)return Fail();
            try{item.image=image;}
            catch(...){return Fail();}
            // Do not retain the adjacent bits belonging to unrelated fields.
            if(image.bits)
            {
                item.image.bytes.front()&=static_cast<unsigned char>(255u<<image.first);
                const unsigned used=(image.first+image.bits)%8;
                if(used)item.image.bytes.back()&=static_cast<unsigned char>((1u<<used)-1);
            }
            producing_=true;
            permitted_.store(true);
        }
        bool ok=false;
        try
        {
            ok=read(item.pack,[this]{return permitted_.load();});
        }
        catch(...){ok=false;}
        std::lock_guard<std::mutex> lock(mutex_);
        producing_=false;
        if(!permitted_.exchange(false)||!ok||!Valid(item.pack,endpoint_,item.image.tick))return Fail();
        // Only full frames write an Enter header for every transmitted
        // member. Deltas may preserve entities without writing a header.
        if(item.image.from<0&&item.image.updated!=(item.pack.transmit.count()&(I::networkSlots-1)))
            return Fail();
        item.pack.key.update=++serial_;
        item.pack.key.generation=endpoint_.generation;
        try{pending_.push_back(std::move(item));}
        catch(...){return Fail();}
        return true;
    }

    D::Key Ledger::Begin(Endpoint route,const Image& img)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto reject=[&]{Fail();return D::Key{};};
        if(Same(endpoint_,route)&&img.tick<=INT32_MAX&&img.tick>high_){high_=img.tick;return reject();}
        if(owner_!=std::this_thread::get_id()||borrowing_||active_.update
            ||!Same(endpoint_,route)||!Bounded(img))return reject();
        // Unreliable deltas may have been dropped. A missing reliable full
        // update cannot be inferred from a later delta.
        while(!pending_.empty()&&pending_.front().image.tick<img.tick)
        {
            if(pending_.front().image.from<0)return reject();
            pending_.pop_front();
        }
        if(pending_.empty()||!Equal(pending_.front().image,img))return reject();
        const auto& pack=pending_.front().pack;
        if(img.from>0)
        {
            const auto base=std::find(accepted_.begin(),accepted_.end(),Word(img.from));
            if(base==accepted_.end()||accepted_.end()-base>=limit)return reject();
        }
        try{accepted_.reserve(limit);}
        catch(...){return reject();}
        if(!receiver_.Begin(pack,{pack.key,img.from<0?D::Packet::Full:D::Packet::Delta}))return reject();
        active_=pack.key;from_=img.from;
        pending_.pop_front();
        return active_;
    }

    bool Ledger::MayRelease(P::Event event)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return !borrowing_&&Match(event.key)&&event.boundary==D::Boundary::Removing
            &&receiver_.MayRelease(event.key,event.handle,D::Instance(event.entity));
    }

    bool Ledger::Registration(const PortalBsp::IMemoryReader& memory,P::Event event,const P::Witness& witness)
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if(borrowing_||!Match(event.key))return Fail();
            borrowing_=true;
        }
        const bool ok=P::Register(receiver_,memory,event,witness);
        std::lock_guard<std::mutex> lock(mutex_);
        borrowing_=false;
        return (ok&&Match(event.key))||Fail();
    }
    bool Ledger::Returned(D::Key key,D::Stage stage)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return (!borrowing_&&Match(key)&&receiver_.Returned(key,stage))||Fail();
    }
    I::Frame Ledger::Finish(const PortalBsp::IMemoryReader& memory,P::Borrow borrow,const P::Access& access)
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if(borrowing_||!Match(borrow.key)){Fail();return {};}
            borrowing_=true;
        }
        // No ledger lock across memory or descriptor callbacks. Record may
        // prepare future frames, while Invalidate must cancel this capture.
        auto result=P::Capture(receiver_,memory,borrow,access);
        std::lock_guard<std::mutex> lock(mutex_);
        borrowing_=false;
        if(!Match(borrow.key)||!result||result.Update()!=active_.update){Fail();return {};}
        // Mirror DeleteClientFrames(deltaFrom) only after client acceptance.
        if(from_<0)accepted_.clear();
        else accepted_.erase(accepted_.begin(),std::find(accepted_.begin(),accepted_.end(),Word(from_)));
        accepted_.push_back(active_.tick);
        active_={};
        return result;
    }
}
