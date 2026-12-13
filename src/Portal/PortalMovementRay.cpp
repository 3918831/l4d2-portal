#include "PortalMovementRay.h"
#include "PortalOrderedScene.h"
#include <Windows.h>
#include <array>
#include <cstring>
#include <utility>

namespace PortalMovementRay
{
    static_assert(sizeof(void*)==4,"Frozen x86 SpatialPartition001 boundary");
    Services Retail(Word engine,Word datacache)
    {
        if(!engine||engine>UINT32_MAX-0x6e0c1b||!datacache||datacache>UINT32_MAX-0x3df0b)return {};
        return {engine,datacache+0x3df08,datacache+0x2ad14,datacache+0x5a40,datacache+0x5a70};
    }

    namespace
    {
        // Nested calls invalidate the outer collection even if the nested
        // visitor never ran. Never take an entity lock or invoke a resolver
        // while the engine owns the partition read lock.
        thread_local bool* pending=nullptr;
        struct Scope
        {
            bool valid=true;
            Scope(){pending=&valid;}
            ~Scope(){pending=nullptr;}
        };
        constexpr Word singleton=0x6b6348,table=0x39688c,along=0x1ee250;
        struct Capture
        {
            const Scope& scope;
            const std::atomic_bool& revoked;
            std::array<Word,1024> tokens;
            unsigned count=0;
            bool stopped=false;
            Capture(const Scope& s,const std::atomic_bool& r):scope(s),revoked(r){}
            bool Live()const{return !stopped&&scope.valid&&!revoked.load(std::memory_order_acquire);}
            // IPartitionEnumerator slot 0, CONTINUE=0, STOP=1.
            virtual int Visit(void* object)
            {
                if(!Live()||!object||count==tokens.size()){stopped=true;return 1;}
                tokens[count++]=reinterpret_cast<Word>(object);
                return 0;
            }
        };
        bool Invoke(Word base,int mask,const O::Q::Ray& ray,Capture* sink)
        {
            using Along=void(__thiscall*)(void*,int,const O::Q::Ray&,bool,void*);
            __try
            {
                reinterpret_cast<Along>(base+along)(reinterpret_cast<void*>(base+singleton),mask,ray,false,sink);
                return true;
            }
            __except(EXCEPTION_EXECUTE_HANDLER){return false;}
        }
        struct Read
        {
            const PortalBsp::IMemoryReader& memory;
            const Access& access;
            const Capture& capture;
            const O::FullPath& path;
            bool Current()const
            {
                return capture.Live()&&access.current(path.call,path.parent)&&capture.Live();
            }
            bool Match(Word address,Word expected)const
            {
                Word value=0;
                return Current()&&memory.Read(address,&value,4)&&value==expected&&Current();
            }
            bool Bound(const Services& s)const
            {
                return Match(s.engine+singleton,s.engine+table)&&Match(s.engine+table+15*4,s.engine+along)&&
                    Match(s.engine+0x6e0c14,s.cache)&&Match(s.engine+0x6e0c18,s.cache)&&
                    Match(s.cache,s.table)&&Match(s.table+26*4,s.begin)&&Match(s.table+27*4,s.end);
            }
            bool Resolve(Word raw,O::Key& key)const
            {
                if(!Current()||!access.identify(raw,key)||!Current())return false;
                const auto world=path.call.request.world.entity;
                if(raw==world)return false;
                if(const auto* prop=std::get_if<O::Prop>(&key))return prop->token==raw;
                const auto& actor=std::get<O::Actor>(key);
                return actor.partition.token==raw&&actor.trace.token!=world;
            }
        };
    }

    bool Collect(const PortalBsp::IMemoryReader& memory,const O::Observed& original,
                 const Access& access,O::FullPath& output)
    {
        if(pending){*pending=false;return false;}
        const auto s=access.services;
        if(!access.revoked||!access.current||!access.identify||!access.nativeFailure||
           !s.engine||s.engine>UINT32_MAX-0x6e0c1b||!s.cache||s.cache>UINT32_MAX-3||
           !s.table||s.table>UINT32_MAX-111||!s.begin||!s.end||s.begin==s.end||
           (s.engine|s.table|s.cache)&3)return false;
        if(!original.entityRay||(original.route!=O::Route::Direct&&original.route!=O::Route::Fallback))
            return false;
        Scope scope;
        try
        {
            O::Local absent;absent.call=original.call;
            if(O::Replay(original,absent).status!=O::Status::OriginalOnly)return false;
            O::FullPath path;
            path.call=original.fallback?original.fallback->call:original.call;
            path.parent=original.fallback?original.call.query:0;
            path.source=O::Collection::AlongRay;
            const auto& req=path.call.request;
            const int mask=req.domain==O::D::P::Domain::Client?4:1;
            Capture capture(scope,*access.revoked);
            const Read read{memory,access,capture,path};
            if(!read.Bound(s))return false;
            O::Q::Ray full;
            std::memcpy(&full,&req.ray,sizeof(full));
            if(!Invoke(s.engine,mask,full,&capture)||std::memcmp(&full,&req.ray,sizeof(full)))
            {
                access.nativeFailure();
                return false;
            }
            if(!read.Bound(s))return false;
            path.collected.reserve(capture.count);
            for(unsigned i=0;i<capture.count;++i)
            {
                O::Key key;
                if(!read.Resolve(capture.tokens[i],key))return false;
                path.collected.push_back(key);
            }
            if(!O::ValidMembers(req.domain,req.version.map,path.collected))return false;
            for(unsigned i=0;i<capture.count;++i)
            {
                O::Key key;
                if(!read.Resolve(capture.tokens[i],key)||!O::Detail::SameMember(key,path.collected[i]))return false;
            }
            if(!read.Bound(s))return false;
            path.complete=true;
            output=std::move(path);return true;
        }
        catch(...){return false;}
    }
}
