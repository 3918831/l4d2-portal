#include "PortalStudioDispatch.h"
#include "PortalGroupNative.h"
#include <Windows.h>
namespace PortalStudioDispatch
{
    namespace
    {
        static_assert(sizeof(Address)==4,"Frozen studio dispatch requires PE32");
        bool Slot(Address base,unsigned offset,Address& value)
        {
            return base&&base<=UINT32_MAX-offset-3
                &&PortalGroupNative::Copy(reinterpret_cast<const void*>(base+offset),&value,4);
        }
        bool Level(Address fn,Address object,int& result)
        {
            using Call=int(__thiscall*)(void*,int);
            __try{result=reinterpret_cast<Call>(fn)(reinterpret_cast<void*>(object),0);return true;}
            __except(EXCEPTION_EXECUTE_HANDLER){return false;}
        }
        struct Checking
        {
            bool& active;
            explicit Checking(bool& b):active(b){active=true;}
            ~Checking(){active=false;}
        };
    }
    Guard::~Guard(){Unpin();}
    bool Guard::Unpin()
    {
        active_=false;
        const Address images[]={host_.engine,host_.cache,host_.physics};
        while(held_)
        {
            if(!FreeLibrary(reinterpret_cast<HMODULE>(images[--held_])))route_=Route::Fault;
        }
        host_={};state_={};
        return !Faulted();
    }
    bool Guard::Close()
    {
        if(std::this_thread::get_id()!=thread_||checking_)return false;
        Checking in(checking_);
        if(!Unpin())return false;
        route_=Route::Unavailable;
        return true;
    }
    bool Guard::Read(State& s)const
    {
        Address cache=0,table=0,getter=0,collision=0,trace=0;
        if(!Slot(host_.engine,0x6e0c14,cache)||cache!=host_.cache+0x3df08
            ||!Slot(cache,0,table)||table!=host_.cache+0x2ad14
            ||!Slot(table,13*4,getter)||getter!=host_.cache+0xeb70
            ||!Slot(host_.engine,0x6886b4,collision)||collision!=reinterpret_cast<Address>(host_.collision)
            ||!Slot(collision,0,s.collisionTable)||!Slot(s.collisionTable,36*4,trace)||trace!=host_.physics+0x81430
            ||!Slot(host_.engine,0x6e098c,s.support)||!Slot(host_.cache,0x3f030,s.cacheSupport))return false;
        // eb70 exits before consulting the handle when the cache module has
        // no Physics2 service. A null *model* field is not sufficient: the
        // getter may load data and recursively consult a virtual child.
        return !s.support||!s.cacheSupport||(Slot(s.support,0,s.supportTable)
            &&Slot(s.supportTable,23*4,s.getLevel)&&s.getLevel);
    }
    bool Guard::Same(const State& a,const State& b)const
    {
        return a.support==b.support&&a.cacheSupport==b.cacheSupport&&a.supportTable==b.supportTable
            &&a.getLevel==b.getLevel&&a.collisionTable==b.collisionTable;
    }
    bool Guard::Check()
    {
        State before;
        if(!Read(before)||!Same(before,state_))return false;
        if(!before.getLevel)return true;
        int value=0;
        if(!Level(before.getLevel,before.support,value)){route_=Route::Fault;return false;}
        State after;
        return value==state_.level&&Read(after)&&Same(before,after);
    }
    bool Guard::Open(const Modules& modules)
    {
        if(std::this_thread::get_id()!=thread_||checking_||held_||Faulted())return false;
        Checking in(checking_);
        route_=Route::Unavailable;
        if(!modules.engine||!modules.cache||!modules.physics||!modules.collision
            ||modules.cache>UINT32_MAX-0x3f034||modules.physics>UINT32_MAX-0x81430)return false;
        host_=modules;
        for(Address p:{host_.engine,host_.cache,host_.physics})
        {
            HMODULE image=nullptr;
            if(!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCSTR>(p),&image))
            {Unpin();return false;}
            if(reinterpret_cast<Address>(image)!=p)
            {
                if(!FreeLibrary(image))route_=Route::Fault;
                Unpin();return false;
            }
            ++held_;
        }
        if(!Read(state_)){Unpin();return false;}
        if(state_.getLevel&&!Level(state_.getLevel,state_.support,state_.level))
        {route_=Route::Fault;Unpin();return false;}
        if(!Check()){Unpin();return false;}
        // Frozen engine 178d70: levels 0..2 can compare before the final
        // Legacy call. At 3+ the answer depends on actual shape availability.
        if(state_.getLevel&&state_.level>=3){route_=Route::NeedsResource;Unpin();return false;}
        route_=state_.getLevel&&state_.level>=0?Route::CompareThenLegacy:Route::Legacy;
        active_=true;return true;
    }
    bool Guard::Current()
    {
        if(std::this_thread::get_id()!=thread_||checking_||!active_)return false;
        Checking in(checking_);
        if(Check())return true;
        active_=false;if(!Faulted())route_=Route::Unavailable;
        return false;
    }
}
