#pragma once
#ifdef NDEBUG
#error This native fixture requires active assertions.
#endif
#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdlib>

// For a fresh, isolated Win32 test process only. The runner checks the
// module digests before load. Do not connect services in a running game.
namespace DirectTest
{
    namespace Q=PortalMovementFilter::Q;
    using Word=Q::Word;
    using Handle=std::uint16_t;
    using Factory=void*(__cdecl*)(const char*,int*);
    static_assert(sizeof(void*)==4 && sizeof(Q::Vec)==12);

    struct Partition final
    {
        Word base;
        unsigned done=0,created=0,destroyed=0;
        bool initialized=false;
        enum Phase { Idle,Locked,InQuery,AfterQuery };
        Phase phase=Idle;
        int lastMask=0;
        using During=void(*)(Partition&);
        During pre=nullptr,post=nullptr;
        static inline Partition* active=nullptr;
        struct Watch
        {
            virtual void Before(int mask)
            {
                auto& p=*active;
                assert(p.Ready()&&p.phase==Locked);
                p.lastMask=mask;p.phase=InQuery;
                if(p.pre)p.pre(p);
            }
            virtual void After(int mask)
            {
                auto& p=*active;
                assert(p.Ready()&&p.phase==InQuery&&mask==p.lastMask);
                p.phase=AfterQuery;
                if(p.post)p.post(p);
            }
        } watch;
        // Instrument only the frame-lock contract. No model resources.
        struct Cache
        {
            void** table;
            static void __fastcall Begin(Cache* self,void*)
            {
                auto& p=*active;
                assert(&p.cache==self&&p.Ready()&&p.phase==Idle);
                p.phase=Locked;
            }
            static void __fastcall End(Cache* self,void*)
            {
                auto& p=*active;
                assert(&p.cache==self&&p.Ready()&&p.phase==AfterQuery);
                p.phase=Idle;
                ++p.done;
            }
        };
        void* methods[28]{};
        Cache cache{methods};
        void* partition=nullptr;
        unsigned factories=0,requests=0;

        Word Read(Word offset)const{return *reinterpret_cast<const Word*>(base+offset);}
        static void* __cdecl Service(const char* name,int* status)
        {
            assert(active&&name&&!status);
            ++active->requests;
            if(std::strcmp(name,"MDLCache004"))return nullptr;
            ++active->factories;
            return &active->cache;
        }
        template<class Fn> Fn Slot(unsigned index,Word rva)const
        {
            assert(partition&&*static_cast<const Word*>(partition)==base+0x39688c);
            const auto actual=Read(0x39688c+4*index);
            assert(actual==base+rva);
            return reinterpret_cast<Fn>(actual);
        }
        void CheckEmpty()const
        {
            for(Word i=0x6e0be8;i<=0x6e0c30;i+=4)assert(!Read(i));
            assert(!Read(0x6b6348+0x244));
        }
        explicit Partition(HMODULE module):base(reinterpret_cast<Word>(module))
        {
            assert(!active&&module==GetModuleHandleW(L"engine.dll"));
            assert(!GetModuleHandleW(L"client.dll")&&!GetModuleHandleW(L"server.dll"));
            CheckEmpty();
            Factory factory=nullptr;
            const auto get=GetProcAddress(module,"CreateInterface");
            assert(get);
            std::memcpy(&factory,&get,sizeof(factory));
            int status=-1;
            partition=factory("SpatialPartition001",&status);
            assert(status==0&&reinterpret_cast<Word>(partition)==base+0x6b6348);
            assert(Read(0x6b6348)==base+0x39688c);
            methods[26]=reinterpret_cast<void*>(&Cache::Begin);
            methods[27]=reinterpret_cast<void*>(&Cache::End);
        }
        Partition(const Partition&)=delete;
        Partition& operator=(const Partition&)=delete;
        bool Ready()const
        {
            const Word receiver=reinterpret_cast<Word>(&cache);
            return active==this&&Read(0x6e0c14)==receiver&&Read(0x6e0c18)==receiver&&
                cache.table==methods&&Read(0x6b6348+0x244)==1&&
                Read(0x6b6348+0x238)==reinterpret_cast<Word>(&watch);
        }
        void Connect()
        {
            assert(!active&&phase==Idle&&created==destroyed);
            CheckEmpty();
            factories=requests=0;
            active=this;
            Factory factory=Service;
            using ConnectTier3=void(__cdecl*)(Factory*,int);
            reinterpret_cast<ConnectTier3>(base+0x29e7a0)(&factory,1);
            assert(factories==1&&requests==16);
            using Install=void(__thiscall*)(void*,Watch*);
            Slot<Install>(11,0x1edfa0)(partition,&watch);
            assert(Ready());
        }
        void Init()
        {
            assert(Ready()&&!initialized&&phase==Idle);
            const Q::Vec lo{-16384,-16384,-16384},hi{16384,16384,16384};
            using Initialize=void(__thiscall*)(void*,const Q::Vec&,const Q::Vec&);
            Slot<Initialize>(33,0x1f1b90)(partition,lo,hi);
            initialized=true;
        }
        void Disconnect()
        {
            assert(Ready()&&phase==Idle&&created==destroyed&&!pre&&!post);
            using Uninstall=void(__thiscall*)(void*,Watch*);
            Slot<Uninstall>(12,0x1edfd0)(partition,&watch);
            assert(!Read(0x6b6348+0x244));
            using DisconnectTier3=void(__cdecl*)();
            reinterpret_cast<DisconnectTier3>(base+0x29e9a0)();
            active=nullptr;
            CheckEmpty();
        }
        ~Partition()
        {
            assert(!active&&phase==Idle&&created==destroyed);
            CheckEmpty();
        }
        Handle Add(void* item,int mask,const Q::Vec& lo,const Q::Vec& hi)
        {
            assert(item&&Ready()&&initialized&&phase==Idle&&(mask==1||mask==4));
            using Create=Handle(__thiscall*)(void*,void*,int,const Q::Vec&,const Q::Vec&);
            const auto h=Slot<Create>(1,0x1ee020)(partition,item,mask,lo,hi);
            assert(h!=0xffff);++created;
            return h;
        }
        void Move(Handle h,const Q::Vec& lo,const Q::Vec& hi)
        {
            assert(h!=0xffff&&Ready()&&initialized&&phase==Idle);
            using Moved=void(__thiscall*)(void*,Handle,const Q::Vec&,const Q::Vec&);
            Slot<Moved>(8,0x1ef440)(partition,h,lo,hi);
        }
        void Remove(Handle h)
        {
            assert(h!=0xffff&&Ready()&&initialized&&phase==Idle&&destroyed<created);
            using Destroy=void(__thiscall*)(void*,Handle);
            Slot<Destroy>(3,0x1f34f0)(partition,h);++destroyed;
        }
        void Box(int mask,const Q::Vec& lo,const Q::Vec& hi,void* enumerator)
        {
            assert(Ready()&&initialized&&phase==Idle&&enumerator&&(mask==1||mask==4));
            using InBox=void(__thiscall*)(void*,int,const Q::Vec&,const Q::Vec&,bool,void*);
            const auto old=done;
            Slot<InBox>(13,0x1ee0b0)(partition,mask,lo,hi,false,enumerator);
            assert(done==old+1&&phase==Idle&&lastMask==mask);
        }
        void Query(int mask,const Q::Ray& ray,void* enumerator)
        {
            assert(Ready()&&initialized&&phase==Idle&&enumerator&&(mask==1||mask==4||mask==0));
            using Along=void(__thiscall*)(void*,int,const Q::Ray&,bool,void*);
            const auto old=done;
            Slot<Along>(15,0x1ee250)(partition,mask,ray,false,enumerator);
            assert(done==old+1&&phase==Idle&&lastMask==mask);
        }
    };
}
