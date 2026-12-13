#pragma once
#include <cstdint>
#include <thread>

// The caller verifies the frozen modules, owns the model read scope and
// observes all resource writers. Pinning an image does not protect its data.
namespace PortalStudioDispatch
{
    using Address=std::uintptr_t;
    struct Modules {Address engine=0,cache=0,physics=0;void* collision=nullptr;};
    enum class Route {Unavailable,Legacy,CompareThenLegacy,NeedsResource,Fault};
    class Guard
    {
    public:
        Guard()=default;
        ~Guard();
        Guard(const Guard&)=delete;
        Guard& operator=(const Guard&)=delete;
        bool Open(const Modules&);
        bool Current();
        bool Close();
        Route Selected()const{return route_;}
        bool Faulted()const{return route_==Route::Fault;}
        Address Engine()const{return host_.engine;}
        Address Cache()const{return host_.cache;}
        Address Physics()const{return host_.physics;}
        void* Collision()const{return host_.collision;}
    private:
        struct State
        {
            Address support=0,supportTable=0,getLevel=0,cacheSupport=0,collisionTable=0;
            int level=0;
        };
        bool Read(State&)const;
        bool Check();
        bool Same(const State&,const State&)const;
        bool Unpin();
        std::thread::id thread_=std::this_thread::get_id();
        Modules host_;
        State state_;
        Route route_=Route::Unavailable;
        unsigned held_=0;
        bool active_=false,checking_=false;
    };
}
