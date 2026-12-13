#include "PortalClientDelivery.h"

namespace PortalClientDelivery
{
    namespace
    {
        bool Same(Key a,Key b)
        {
            return a.map==b.map&&a.update==b.update&&a.tick==b.tick&&a.slot==b.slot
                &&a.generation==b.generation;
        }
    }

    bool Receiver::Match(Key key)const
    {
        return owner_==std::this_thread::get_id()&&step_!=Step::Idle&&Same(key_,key);
    }

    bool Receiver::Fail()
    {
        collecting_.store(0);
        stream_.Invalidate();
        known_=false;
        lives_.clear();
        step_=Step::Idle;
        return false;
    }

    bool Receiver::RetirePublished()
    {
        std::lock_guard<std::mutex> guard(mutex_);
        if(owner_!=std::this_thread::get_id()||insideCollector_||step_!=Step::Idle)return Fail();
        if(!stream_.RetirePublished())known_=false;
        return true;
    }

    void Receiver::Invalidate()
    {
        std::lock_guard<std::mutex> guard(mutex_);
        Fail();
    }

    bool Receiver::Begin(const Pack& pack,Receipt receipt)
    {
        std::lock_guard<std::mutex> guard(mutex_);
        const auto key=receipt.key;
        if(owner_!=std::this_thread::get_id()||insideCollector_||step_!=Step::Idle||!key.map
            ||key.update<=latest_||!Same(pack.key,key)||pack.source!=Source::CurrentPack
            ||key.slot>=I::networkSlots-1||I::Index(pack.recipient)!=key.slot+1
            ||pack.snapshot.size()>I::networkSlots)return Fail();
        latest_=key.update;
        // Direct Begin and the guarded reader both use this transition.
        // A revoked publication loses its bases. A full may still recover.
        if(!stream_.RetirePublished())known_=false;
        full_=receipt.packet==Packet::Full;
        if(!full_&&(receipt.packet!=Packet::Delta||!known_||key.map!=key_.map
            ||key.generation!=key_.generation||key.slot!=key_.slot||actor_!=pack.recipient))return Fail();
        try
        {
            // Previous pack and acknowledged delta both name other frames.
            // Select the complete current set, not just the changed edicts.
            Bits seen;
            std::vector<I::Sent> rows;
            rows.reserve(pack.transmit.count());
            for(const auto& item:pack.snapshot)
            {
                const unsigned slot=I::Index(item.handle);
                if(slot>=I::networkSlots||seen[slot])return Fail();
                seen.set(slot);
                if(pack.transmit[slot])rows.push_back(item);
            }
            if(rows.size()!=pack.transmit.count()||
                !stream_.Start(key.map,key.update,pack.recipient,rows))return Fail();
            if(key_.map!=key.map||key_.generation!=key.generation)known_=false;
            if(!known_)lives_.assign(I::networkSlots,Life{});
            actor_=pack.recipient;
            key_=key;
            sent_=pack.transmit;
            removed_.reset();
            step_=Step::BeforeStart;
            return true;
        }
        catch(...){return Fail();}
    }

    bool Receiver::Expected(Key key,Boundary boundary,Word handle)const
    {
        const unsigned slot=I::Index(handle);
        if(!Match(key)||slot>=I::networkSlots)return false;
        const auto& life=lives_[slot];
        if(boundary==Boundary::Added)
            return step_==Step::Reading&&sent_[slot]&&!life.created&&(handle>>12)<=1023;
        if(boundary!=Boundary::Removing||removed_[slot]
            ||(step_!=Step::Reading&&!(full_&&step_==Step::BeforeStart)))return false;
        // At initial attach the old objects being destroyed are unknown.
        if(life.created)return life.handle==handle&&life.created!=key.update;
        return full_&&step_==Step::BeforeStart&&!known_;
    }

    bool Receiver::Apply(Key key,Boundary boundary,Word handle,Observation value)
    {
        if(!Expected(key,boundary,handle))return Fail();
        const unsigned slot=I::Index(handle);
        auto& life=lives_[slot];
        if(boundary==Boundary::Added)
        {
            if(value.classId==UINT32_MAX)return Fail();
            life={handle,value.classId,key.update,value.instance};
            return true;
        }
        if(life.instance&&life.instance!=value.instance)return Fail();
        life={};
        removed_.set(slot);
        return true;
    }

    bool Receiver::MayRelease(Key key,Word handle,Instance object)
    {
        std::lock_guard<std::mutex> guard(mutex_);
        if(!object||!Expected(key,Boundary::Removing,handle))return false;
        const auto& life=lives_[I::Index(handle)];
        // Initial full teardown may precede any observed registration.
        return !life.created||life.instance==object;
    }

    bool Receiver::Removed(Key key,Word handle)
    {
        std::lock_guard<std::mutex> guard(mutex_);
        return Apply(key,Boundary::Removing,handle,{});
    }

    bool Receiver::Created(Key key,Word handle,Word classId)
    {
        std::lock_guard<std::mutex> guard(mutex_);
        return Apply(key,Boundary::Added,handle,{{},classId});
    }

    bool Receiver::Returned(Key key,Stage stage)
    {
        std::lock_guard<std::mutex> guard(mutex_);
        if(!Match(key))return Fail();
        switch(step_)
        {
        case Step::BeforeStart:
            if(stage!=Stage::NetworkStart)return Fail();
            if(full_)for(const auto& life:lives_)if(life.created)return Fail();
            step_=Step::Reading;
            return true;
        case Step::Reading:
            if(stage!=Stage::PostStart)return Fail();
            step_=Step::Posting;
            return true;
        case Step::Posting:
            if(stage!=Stage::PostEnd)return Fail();
            step_=Step::Marking;
            return true;
        case Step::Marking:
            if(stage!=Stage::NetworkEnd)return Fail();
            step_=Step::Restored;
            return true;
        default:return Fail();
        }
    }

    I::Frame Receiver::Accept(const Population& observed)
    {
        std::lock_guard<std::mutex> guard(mutex_);
        return AcceptLocked(observed);
    }

    template<class F> bool Receiver::Read(std::unique_lock<std::mutex>& guard,Key key,F&& read)
    {
        const auto resume=step_;
        step_=Step::Collecting;
        insideCollector_=true;
        collecting_.store(key.update);
        guard.unlock();
        bool ok=false;
        try
        {
            ok=read([this,key]{
                return owner_==std::this_thread::get_id()&&collecting_.load()==key.update;
            });
        }
        catch(...){ok=false;}
        guard.lock();
        insideCollector_=false;
        if(!ok||!Match(key)||step_!=Step::Collecting)return Fail();
        collecting_.store(0);
        step_=resume;
        return true;
    }

    bool Receiver::Observe(Key key,Boundary boundary,Word handle,const Inspector& inspect)
    {
        std::unique_lock<std::mutex> guard(mutex_);
        if(!Expected(key,boundary,handle))return Fail();
        Observation value;
        if(!Read(guard,key,[&](const Current& live){return inspect(value,live)&&value.instance;}))return false;
        return Apply(key,boundary,handle,value);
    }

    I::Frame Receiver::Collect(Key key,const Collector& read)
    {
        std::unique_lock<std::mutex> guard(mutex_);
        if(!Match(key)||step_!=Step::Restored){Fail();return {};}
        Population value;
        if(!Read(guard,key,[&](const Current& live){return read(value,live);}))return {};
        return AcceptLocked(value);
    }

    I::Frame Receiver::AcceptLocked(const Population& observed)
    {
        auto reject=[&]{Fail();return I::Frame{};};
        if(!Match(observed.key)||step_!=Step::Restored||observed.transmit!=sent_
            ||observed.cells.size()!=I::networkSlots)return reject();
        try
        {
            std::vector<I::Received> active;
            active.reserve(sent_.count());
            for(unsigned i=0;i<I::networkSlots;++i)
            {
                const auto& life=lives_[i];
                const auto& c=observed.cells[i];
                if(!life.created)
                {
                    if(c.presence!=Presence::Empty||c.handle!=UINT32_MAX
                        ||c.classId!=UINT32_MAX||c.instance||sent_[i])return reject();
                    continue;
                }
                // Preserve the creation id of a dormant client. Waking it
                // cannot create a new pairing with an aliased server serial.
                const auto expected=sent_[i]?Presence::Active:Presence::Dormant;
                if(c.presence!=expected||life.handle!=c.handle||life.classId!=c.classId
                    ||(life.instance&&life.instance!=c.instance))return reject();
                if(sent_[i])active.push_back({c.handle,c.classId,I::State::Active,life.created});
            }
            auto frame=stream_.Finish(key_.map,key_.update,observed.player,active);
            if(!frame)return reject();
            known_=true;
            step_=Step::Idle;
            return frame;
        }
        catch(...){return reject();}
    }
}
