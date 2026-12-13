#include "PortalProductionEnvironment.h"
#include "PortalStudioCache.h"
#include "PortalStaticNative.h"
#include <Windows.h>
#include <io.h>
#include <cstring>

namespace PortalStudioCache
{
    namespace SG=PortalStudioGeometry;
    namespace SL=PortalStudioLifetime;
    namespace
    {
        static_assert(sizeof(void*)==4,"Frozen MDLCache004 x86");
        using Address=std::uintptr_t;
        template<class T>bool ReadAt(Address base,unsigned offset,T& value)
        {
            const auto p=std::uint64_t(base)+offset;
            return base&&p<=UINT32_MAX-(sizeof(T)-1)
                &&PortalGroupNative::Copy(reinterpret_cast<void*>(Address(p)),&value,sizeof(T));
        }
        bool Get(void* fn,void* self,std::uint16_t handle,void*& result)
        {
            using Call=void*(__thiscall*)(void*,std::uint16_t);
            __try{result=reinterpret_cast<Call>(fn)(self,handle);return true;}
            __except(EXCEPTION_EXECUTE_HANDLER){return false;}
        }
        bool Getters(const Endpoints& calls)
        {
            void* first=nullptr;void* extended=nullptr;
            const auto table=reinterpret_cast<Address>(calls.table);
            return calls.collide&&calls.collideEx
                &&ReadAt(table,12*4,first)&&first==calls.collide
                &&ReadAt(table,30*4,extended)&&extended==calls.collideEx;
        }
        // Read only while holding the same model reference and frame lock.
        // ea90 can load or alias a child before returning its payload + 8.
        struct Binding
        {
            Address data=0,payload=0;
            std::uint16_t flags=0;
            bool Read(void* cache,std::uint16_t handle)
            {
                return Detail::ReadEntry(cache,handle,data)&&ReadAt(data,0x24,flags)&&ReadAt(data,12,payload);
            }
            bool Warm()const{return (flags&0x82)==0x82;}
        };
        struct FirstSolid
        {
            std::uint16_t word=0;
            Address array=0;
            void* solid=nullptr;
            bool Read(const Binding& b,void* collision)
            {
                auto p=reinterpret_cast<Address>(collision);
                return b.payload&&std::uint64_t(b.payload)+8==p
                    &&ReadAt(p,0,word)&&(word&0x7fff)&&ReadAt(p,4,array)
                    &&ReadAt(array,0,solid)&&solid;
            }
        };
    }

    bool Adapter::CopyLegacy(SG::Input& output,const SL::Observer& events,PortalStaticNative::Extractor& extractor,
        const std::function<bool()>& current)
    {
        if(std::this_thread::get_id()!=thread_||active_||fault_)return false;
        if(!current||!Current()||!Getters(calls_)){reason_="studio-collision-boundary-unavailable";return false;}
        SG::Input input;
        input.key=output.key;
        const auto handle=input.key.studio;
        const char* failure=nullptr;
        Binding before;FirstSolid first;
        void* collision=nullptr;
        auto changed=[&]{
            failure="studio-first-solid-changed";
            events.Revoke();
            return false;
        };
        // This final comparison also runs after the header getter, while the
        // original reference and lock are still held. No reads after EndLock.
        auto sameSolid=[&]{
            Binding after;FirstSolid last;
            if(!Current()||!Getters(calls_)||!after.Read(calls_.object,handle)||!after.Warm()
                ||before.data!=after.data||before.payload!=after.payload||!last.Read(after,collision)
                ||first.word!=last.word||first.array!=last.array||first.solid!=last.solid)return changed();
            return true;
        };
        const bool copied=WithContentsChecked(handle,current,[&](const Header&,const PortalStudioContents::Snapshot& header)
        {
            auto unavailable=[&](const char* why){failure=why;return Use::Unavailable;};
            auto live=[&]{return current()&&Current()&&Getters(calls_);};
            if(!live()||!before.Read(calls_.object,handle))return unavailable("studio-binding-unavailable");
            if(!before.Warm())
            {
                // A cold getter may acquire a shared child without notifying
                // the parent. Invalidate BEFORE entering it, then discard the
                // result. Only a fresh request may consume the warmed binding.
                auto change=events.Begin(SL::Boundary::SharedCollisionBinding);
                if(!change)return unavailable("studio-warmup-revoked");
                if(!Get(calls_.collide,calls_.object,handle,collision))return Use::Fault;
                change.Complete();
                return unavailable("studio-warmup");
            }
            if(!Get(calls_.collide,calls_.object,handle,collision))return Use::Fault;
            if(!live()||!first.Read(before,collision))return unavailable("studio-first-solid-unavailable");
            if(!sameSolid())return Use::Unavailable;
            std::vector<PortalStaticNative::ConvexInput> convexes;
            if(!extractor.CopyInputs(first.solid,convexes))
                return extractor.poisoned||extractor.retained?Use::Fault:unavailable(extractor.reason);
            // A previously warm entry can have become cold during extraction.
            // Do not let a second getter silently trigger another lazy scan.
            if(!current()||!sameSolid())return Use::Unavailable;
            void* again=nullptr;
            if(!Get(calls_.collide,calls_.object,handle,again))return Use::Fault;
            if(!current()||!sameSolid())return Use::Unavailable;
            if(again!=collision){changed();return Use::Unavailable;}
            input.header=header;
            input.countAndFlags=first.word;
            input.vertices.reserve(convexes.size());
            input.gameData.reserve(convexes.size());
            for(auto& piece:convexes)
            {
                input.vertices.push_back(std::move(piece.geometry.vertices));
                input.gameData.push_back(piece.gameData);
            }
            return Use::Complete;
        },sameSolid);
        if(!copied)
        {
            if(failure&&!fault_)reason_=failure;
            return false;
        }
        output=std::move(input);
        return true;
    }
}

namespace PortalStudioGeometry
{
    bool SaveInput(FILE* f,const P::Binding& b,const Input& input)
    {
        if(!f||!input.resource||!input.header.Ready()||b.version.map!=input.key.entity.map||!b.version.map||!b.version.pair
            ||b.entrySide>1||input.key.studio==0xffff||input.key.entity.entityHandle==UINT32_MAX
            ||!(input.countAndFlags&0x7fff)||input.vertices.empty()
            ||input.vertices.size()>PortalStudioContents::kMaxConvexes||input.vertices.size()!=input.gameData.size())return false;
        for(const auto& piece:input.vertices)if(piece.size()<4||piece.size()>256)return false;
        const auto& h=input.header.Header();
        // Preserve all binary32 payload bits, including subnormals under DAZ.
        auto bits=[](const float& v){std::uint32_t word;std::memcpy(&word,&v,4);return word;};
        std::fprintf(f,"{\"type\":\"studio-input\",\"resource\":%llu,\"map\":%llu,\"pair\":%llu,\"entry\":%u,\"domain\":%u,\"entity\":%u,\"studio\":%u,\"word\":%u,\"count\":%d,\"offset\":%d,\"length\":%d,\"contents\":%u,\"surface\":%u,\"bones\":[",
            input.resource,b.version.map,b.version.pair,b.entrySide,unsigned(input.key.entity.domain),input.key.entity.entityHandle,
            unsigned(input.key.studio),unsigned(input.countAndFlags),h.boneCount,h.boneOffset,h.length,h.contents,unsigned(h.surface));
        for(unsigned i=0;i<input.header.Bones().size();++i)std::fprintf(f,"%s%u",i?",":"",input.header.Bones()[i]);
        std::fputs("],\"pieces\":[",f);
        for(unsigned i=0;i<input.vertices.size();++i)
        {
            std::fprintf(f,"%s{\"id\":%u,\"verticesBits\":[",i?",":"",input.gameData[i]);
            for(unsigned j=0;j<input.vertices[i].size();++j)
            {
                const auto& v=input.vertices[i][j];
                std::fprintf(f,"%s[%u,%u,%u]",j?",":"",bits(v.x),bits(v.y),bits(v.z));
            }
            std::fputs("]}",f);
        }
        std::fputs("]}\n",f);
        return !std::ferror(f)&&!std::fflush(f)&&!_commit(_fileno(f));
    }
    struct Entry
    {
        Key key;
        Status status=Status::Pending;
        PortalStudioContents::Metadata header;
        V::Model geometry;
    };
    struct Store
    {
        PortalStudioLifetime::Stamp resource;
        std::vector<Entry> entries;
    };
    namespace
    {
        bool Same(const Key& a,const Key& b)
        {
            return a.entity.map==b.entity.map&&a.entity.domain==b.entity.domain
                &&a.entity.entityHandle==b.entity.entityHandle&&a.studio==b.studio;
        }
        bool Valid(const Key& key,const P::Binding& expected)
        {
            return key.entity.map&&key.entity.map==expected.version.map&&key.entity.entityHandle!=UINT32_MAX
                &&(key.entity.domain==P::Domain::Client||key.entity.domain==P::Domain::Server)
                &&key.studio!=0xffff;
        }
        bool Live(const CurrentModel& current,const Key& key)
        {
            try{return current&&current(key);}catch(...){return false;}
        }
        struct Call
        {
            unsigned& count;
            explicit Call(unsigned& c):count(c){++count;}
            ~Call(){--count;}
        };
    }
}

namespace PortalProductionEnvironment
{
    bool Environment::HasStudioWork()const
    {
        if(!OnThread()||selecting_||calls_||!studioGeometry_)return false;
        for(const auto& e:studioGeometry_->entries)if(e.status==SG::Status::Pending)return true;
        return false;
    }
    SG::Status Environment::StudioQuery(const P::Binding& expected,const CurrentSource& source,
        const SG::Key& requested,const SG::CurrentModel& model,const S::G::Pose& pose,
        const S::Q::Ray& ray,S::Q::Word mask,SG::Hit& output)
    {
        using Status=SG::Status;
        if(!OnThread())return Status::WrongThread;
        if(selecting_||calls_)return Status::Busy;
        SG::Call call(calls_);
        const auto key=requested;
        if(!SG::Valid(key,expected)||!model||!SG::V::C::ValidInput(pose,ray))return Status::Unavailable;
        const StudioTicket ticket{expected,studio_.Observe()};
        auto live=[&]{return StudioResourcesCurrent(ticket,source)&&SG::Live(model,key)&&StudioResourcesCurrent(ticket,source);};
        if(!live())return restart_?Status::NativeFailure:Status::Stale;
        try
        {
            if(!studioGeometry_||!studio_.Current(studioGeometry_->resource))
            {
                auto store=std::make_shared<SG::Store>();
                store->resource=ticket.resource;
                studioGeometry_=std::move(store);
            }
            // The key and the values are copied. Retire may run in a validator.
            const auto store=studioGeometry_;
            for(const auto& e:store->entries)
            {
                if(!SG::Same(key,e.key))continue;
                if(e.status!=Status::Ready)return e.status;
                SG::Hit result;result.header=e.header;result.resource=ticket.resource.Sequence();
                if(!SG::V::QueryContents(e.geometry,pose,ray,mask,result.raw))return Status::Unavailable;
                if(!live())return restart_?Status::NativeFailure:Status::Stale;
                output=std::move(result);
                return Status::Ready;
            }
            if(store->entries.size()>=16)return Status::Unavailable;
            SG::Entry pending;pending.key=key;
            store->entries.push_back(std::move(pending));
            return Status::Pending;
        }
        catch(...){return Status::Unavailable;}
    }

    SG::Report Environment::PrepareStudio(const P::Binding& expected,const CurrentSource& source,
        const SG::CurrentModel& model,PortalStudioCache::Adapter* cache,PortalStaticNative::Extractor& extractor,
        const SG::Persist& persist)
    {
        using Status=SG::Status;
        if(!OnThread())return {Status::WrongThread,"wrong-thread"};
        if(selecting_||calls_)return {Status::Busy,"owner-busy"};
        SG::Call call(calls_);
        auto fault=[&]{
            ReportNativeFailure();
            return SG::Report{Status::NativeFailure,"studio-native-failure"};
        };
        auto poisoned=[&]{return restart_||studio_.Faulted()||(cache&&cache->Faulted())||extractor.poisoned||extractor.retained;};
        if(poisoned())return fault();
        const auto store=studioGeometry_;
        if(!store)return {};
        const StudioTicket ticket{expected,store->resource};
        // A persisted model generation may span many commands. A native
        // preparation needs the very same protected read from entry to
        // publication, even for callers that bypass DynamicProvider.
        const StudioTicket read{expected,studio_.ObserveRead()};
        auto drain=[&]{
            if(studioGeometry_==store&&!studio_.Current(store->resource))studioGeometry_.reset();
        };
        if(!StudioResourcesCurrent(ticket,source))
        {
            if(restart_||studio_.Faulted())return fault();
            drain();return {Status::Stale,"studio-resources-stale",{},0,ticket.resource.Sequence()};
        }
        for(auto& e:store->entries)
        {
            if(e.status!=Status::Pending)continue;
            const auto key=e.key;
            bool lost=false;
            auto live=[&]{
                if(lost)return false;
                lost=!studio_.Current(ticket.resource)||!StudioResourcesCurrent(read,source)
                    ||!SG::Live(model,key)||!StudioResourcesCurrent(read,source);
                return !lost;
            };
            auto fail=[&](const char* why,unsigned n=0){
                if(poisoned())return fault();
                e.status=Status::Unavailable;
                const bool stale=lost||!StudioResourcesCurrent(ticket,source);
                if(restart_||studio_.Faulted())return fault();
                drain();
                return SG::Report{stale?Status::Stale:Status::Unavailable,why,key,n,ticket.resource.Sequence()};
            };
            try
            {
                // Losing this binding invalidates every model in this store.
                // Record its generation once, then drain before the next frame.
                if(!cache){studio_.Revoke();return fail("studio-preparation-cache-unavailable");}
                if(!read.resource){lost=true;return fail("studio-read-unavailable");}
                if(!persist||!live())return fail("studio-input-unavailable");
                SG::Input input;input.key=key;
                if(!cache->CopyLegacy(input,studio_.Events(),extractor,live))return fail(cache->Reason());
                input.resource=ticket.resource.Sequence();
                const auto count=unsigned(input.vertices.size());
                if(!live())return fail("studio-cleanup-invalidated",count);
                // No cache lock or borrowed native pointer crosses a disk write.
                // Retain even invalid raw IDs for diagnosis before resolving.
                if(!persist(ticket.query,input))return fail("studio-input-not-saved",count);
                if(!live())return fail("studio-save-invalidated",count);
                std::vector<S::Q::Word> words;
                if(!PortalStudioContents::ResolveLegacy(input.header,input.gameData,words))
                    return fail("studio-contents-unavailable",count);
                SG::V::Model prepared;
                if(!SG::V::PrepareContents(input.vertices,words,prepared))return fail("studio-geometry-unavailable",count);
                if(!live())return fail("studio-prepare-invalidated",count);
                e.geometry=std::move(prepared);
                e.header=input.header.Header();
                e.status=Status::Ready;
                return {Status::Ready,"studio-ready",key,count,ticket.resource.Sequence()};
            }
            catch(...){return fail("studio-prepare-exception");}
        }
        return {};
    }
}
