#include "PortalClientInventory.h"
#include <array>
#include <atomic>
#include <utility>

namespace PortalClientInventory
{
    namespace
    {
        // Only the transmitted serial has ten bits. Keep both full handles
        // for every subsequent lookup, including when wire serials repeat.
        constexpr Word Serial(Word server){return (server>>12)&1023u;}
        struct Pair {Word server=UINT32_MAX,client=UINT32_MAX,classId=UINT32_MAX;};
    }
    struct Data
    {
        const std::thread::id owner=std::this_thread::get_id();
        std::uint64_t map=0,update=0;
        Word player=UINT32_MAX;
        std::array<Pair,networkSlots> pairs;
        std::size_t sent=0;
        enum class State {Building,Published,Revoked,Retired};
        mutable std::atomic<State> state{State::Building};
    };
    Frame::operator bool()const
    {return data_&&data_->owner==std::this_thread::get_id()&&data_->state.load()==Data::State::Published;}
    bool Frame::Revoke()const
    {
        auto expected=Data::State::Published;
        return data_&&data_->state.compare_exchange_strong(expected,Data::State::Revoked);
    }
    bool Frame::Current(std::uint64_t map,Word player,Word world)const
    {
        return *this&&map==data_->map&&data_->pairs[data_->player].client==player&&data_->pairs[0].client==world;
    }
    std::uint64_t Frame::Update()const{return *this?data_->update:0;}
    Word Frame::ServerPlayer()const{return *this?data_->pairs[data_->player].server:UINT32_MAX;}
    Word Frame::ServerWorld()const{return *this?data_->pairs[0].server:UINT32_MAX;}
    bool Frame::ClientFor(Word server,Word& client)const
    {
        if(!*this||Index(server)>=networkSlots)return false;
        const auto& p=data_->pairs[Index(server)];
        if(p.server!=server||p.client==UINT32_MAX)return false;
        client=p.client;return true;
    }
    bool Frame::ServerFor(Word client,Word& server)const
    {
        if(!*this||Index(client)>=networkSlots)return false;
        const auto& p=data_->pairs[Index(client)];
        if(p.client!=client||p.server==UINT32_MAX)return false;
        server=p.server;return true;
    }
    bool Stream::Retire()
    {
        if(!current_)return true;
        const auto previous=current_->state.exchange(Data::State::Retired);
        current_.reset();
        if(previous!=Data::State::Revoked)return true;
        origins_.clear();historyMap_=0;
        return false;
    }
    bool Stream::RetirePublished()
    {
        std::lock_guard<std::mutex> lock(mutex_);return Retire();
    }
    void Stream::Invalidate()
    {
        std::lock_guard<std::mutex> lock(mutex_);Retire();origins_.clear();historyMap_=0;
    }
    bool Stream::Start(std::uint64_t map,std::uint64_t update,Word player,const std::vector<Sent>& sent)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        Retire();
        if(!update||update<=latest_)return false;
        latest_=update;
        const unsigned index=Index(player);
        if(owner_!=std::this_thread::get_id()||!map||!index||index>=networkSlots||sent.size()<2||sent.size()>networkSlots)
            return false;
        if(historyMap_!=map){origins_.clear();historyMap_=map;}
        if(origins_.empty())origins_.resize(networkSlots);
        auto d=std::make_shared<Data>();d->map=map;d->update=update;d->player=index;
        for(const auto& item:sent)
        {
            const unsigned slot=Index(item.handle);
            if(slot>=networkSlots||item.classId==UINT32_MAX||item.wireSerial!=Serial(item.handle))return false;
            auto& p=d->pairs[slot];
            if(p.server!=UINT32_MAX)return false;
            p.server=item.handle;p.classId=item.classId;
        }
        if(d->pairs[0].server==UINT32_MAX||d->pairs[index].server!=player)return false;
        d->sent=sent.size();current_=std::move(d);return true;
    }
    Frame Stream::Finish(std::uint64_t map,std::uint64_t update,Word player,const std::vector<Received>& received)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto fail=[this]{Retire();return Frame{};};
        if(owner_!=std::this_thread::get_id()||!current_||current_->state.load()!=Data::State::Building
            ||current_->map!=map||current_->update!=update||current_->sent!=received.size())return fail();
        for(const auto& item:received)
        {
            const unsigned slot=Index(item.handle);
            if(slot>=networkSlots||item.state!=State::Active)return fail();
            auto& p=current_->pairs[slot];
            if(p.server==UINT32_MAX||p.client!=UINT32_MAX||p.classId!=item.classId
                ||(item.handle>>12)!=Serial(p.server))return fail();
            // The host may reuse a networkable when a different server
            // lifetime happens to have the same ten transmitted bits.
            const auto& old=origins_[slot];
            if(!item.created||item.created>update)return fail();
            if(item.created!=update&&(old.created!=item.created||old.server!=p.server
                ||old.classId!=item.classId))return fail();
            p.client=item.handle;
        }
        // Unique, present slots with equal cardinality establish set equality.
        if(current_->pairs[current_->player].client!=player)return fail();
        // Commit creation history only once the entire population matches.
        // Dormant objects may reappear with their original creation record.
        for(const auto& item:received)
        {
            const auto slot=Index(item.handle);
            origins_[slot]={item.created,current_->pairs[slot].server,item.classId};
        }
        current_->state.store(Data::State::Published);return Frame(current_);
    }
}
