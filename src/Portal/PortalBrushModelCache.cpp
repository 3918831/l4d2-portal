#include "PortalBrushModelCache.h"
#include "PortalBrushResource.h"

namespace PortalBrushModelCache
{
    namespace R=PortalBrushResource;
    namespace
    {
        struct Scope {bool& busy;explicit Scope(bool& b):busy(b){busy=true;}~Scope(){busy=false;}};
        std::vector<unsigned char> Identity(const R::Snapshot& r)
        {
            if(!r.complete||r.backend!=R::Backend::Bsp)return {};
            std::vector<unsigned char> result;
            auto add=[&](const auto& v){const auto* p=reinterpret_cast<const unsigned char*>(&v);result.insert(result.end(),p,p+sizeof(v));};
            add(r.engine);add(r.index);add(r.root);add(r.model);add(r.headnode);
            add(r.modelTable);add(r.brushTable);add(r.modelBytes);add(r.bspTables);add(r.surfaceTable);
            return result;
        }
    }
    void Cache::Clear()
    {
        if(thread_!=std::this_thread::get_id())return;
        entries_.clear();if(revision_==UINT64_MAX)disabled_=true;else ++revision_;
    }
    unsigned Cache::Pending()const
    {
        if(thread_!=std::this_thread::get_id())return 0;
        unsigned count=0;for(const auto& e:entries_)if(e.status==Status::Pending)++count;return count;
    }
    bool Cache::Current(std::uint64_t revision,const std::function<bool()>& current)const
    {
        if(disabled_||revision!=revision_||!current)return false;
        try{return current()&&!disabled_&&revision==revision_;}catch(...){return false;}
    }
    Report Cache::PrepareNext(const PortalBsp::IMemoryReader& memory,const std::function<bool()>& current)
    {
        if(thread_!=std::this_thread::get_id())return {Status::WrongThread,"wrong-thread"};
        if(busy_)return {Status::Busy,"busy"};Scope scope(busy_);const auto revision=revision_;
        if(!Current(revision,current))return {Status::Stale,"source-invalidated"};
        std::size_t i=0;while(i<entries_.size()&&entries_[i].status!=Status::Pending)++i;
        if(i==entries_.size())return {};
        const auto key=entries_[i];
        auto live=[&]{return Current(revision,current);};
        auto fail=[&](const char* reason)->Report{
            if(!live())return {Status::Stale,"source-invalidated",key.index};
            entries_[i].status=Status::Unavailable;return {Status::Unavailable,reason,key.index};};
        try
        {
            const auto before=R::Capture(memory,key.engine,int(key.index),R::Backend::Bsp);
            if(!before.complete)return fail(before.reason);
            const auto snapshot=B::M::Capture(memory,key.engine,int(key.index),key.map,live);
            if(!snapshot.complete)return fail(snapshot.reason);
            auto model=std::make_shared<B::Model>();
            if(!live())return {Status::Stale,"source-invalidated",key.index};
            if(!B::Prepare(snapshot,*model))return fail("bsp-model-prepare-failed");
            const auto after=R::Capture(memory,key.engine,int(key.index),R::Backend::Bsp);
            if(!R::Same(before,after))return fail("bsp-model-resource-changed");
            auto identity=Identity(after);
            if(!live())return {Status::Stale,"source-invalidated",key.index};
            entries_[i].identity=std::move(identity);entries_[i].model=std::move(model);entries_[i].status=Status::Ready;
            return {Status::Ready,"ready",key.index,snapshot.observedBytes};
        }
        catch(...){return fail("bsp-model-prepare-exception");}
    }
    Status Cache::Query(const PortalBsp::IMemoryReader& memory,std::uintptr_t engine,unsigned index,std::uint64_t map,
        const B::G::Pose& pose,const B::Q::Ray& ray,B::Q::Word mask,const std::function<bool()>& current,B::Result& output)
    {
        if(thread_!=std::this_thread::get_id())return Status::WrongThread;
        if(busy_)return Status::Busy;Scope scope(busy_);const auto revision=revision_;
        if(!Current(revision,current))return Status::Stale;
        if(!engine||engine>UINT32_MAX-0x688624||index<2||index>1u<<20||!map||!B::C::ValidInput(pose,ray))return Status::Unavailable;
        try
        {
            std::size_t i=0;while(i<entries_.size()&&(entries_[i].engine!=engine||entries_[i].index!=index||entries_[i].map!=map))++i;
            if(i==entries_.size())
            {
                if(!capacity_||capacity_>64||i>=capacity_)return Status::Unavailable;
                entries_.push_back({engine,index,map});return Status::Pending;
            }
            if(entries_[i].status!=Status::Ready)return entries_[i].status;
            const auto entry=entries_[i]; // owns values across reentrant Clear
            const auto before=R::Capture(memory,engine,int(index),R::Backend::Bsp);
            if(!Current(revision,current))return Status::Stale;
            if(!before.complete||Identity(before)!=entry.identity)
            {entries_[i].model.reset();entries_[i].status=Status::Unavailable;return Status::Unavailable;}
            B::Result candidate;
            if(!B::Query(*entry.model,pose,ray,mask,candidate))return Status::Unavailable;
            const auto after=R::Capture(memory,engine,int(index),R::Backend::Bsp);
            if(!Current(revision,current))return Status::Stale;
            if(!R::Same(before,after))
            {entries_[i].model.reset();entries_[i].status=Status::Unavailable;return Status::Unavailable;}
            output=std::move(candidate);return Status::Ready;
        }
        catch(...){return Current(revision,current)?Status::Unavailable:Status::Stale;}
    }
}
