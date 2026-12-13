#pragma once
#include "../../src/Portal/PortalStudioCache.h"
#include <Windows.h>
#include <array>
#include <cassert>
#include <cstring>
#include <string>

namespace StudioTest
{
    namespace C=PortalStudioCache;
    struct Cache
    {
        std::array<void*,28> table{};
        struct View {void** table;Cache* owner;} view{table.data(),this};
        std::array<unsigned char,0x190> bytes{},other{};
        void* header=bytes.data();int refs=3,locks=0;unsigned expected=17;
        std::string calls;char fail=0;bool wrongAdd=false,wrongRelease=false;
        std::function<void(char)> during;
        Cache()
        {
            table[7]=reinterpret_cast<void*>(&Add);table[8]=reinterpret_cast<void*>(&Release);
            table[9]=reinterpret_cast<void*>(&Ref);table[10]=reinterpret_cast<void*>(&Header);
            table[26]=reinterpret_cast<void*>(&Begin);table[27]=reinterpret_cast<void*>(&End);
            Metadata(0x80000009,0xffff);
        }
        C::Endpoints Calls(){return {&view,table.data(),table[7],table[8],table[9],table[10],table[26],table[27]};}
        void Metadata(std::uint32_t contents,std::uint16_t surface)
        {std::memcpy(bytes.data()+0x14c,&contents,4);std::memcpy(bytes.data()+0x18c,&surface,2);}
        void Step(char name){calls+=name;if(fail==name)RaiseException(0xe0425350,0,0,nullptr);if(during)during(name);}
        static Cache& Get(void* object){return *static_cast<View*>(object)->owner;}
        static int __fastcall Ref(void* object,void*,unsigned short handle)
        {auto& s=Get(object);assert(handle==s.expected);s.Step('r');return s.refs;}
        static int __fastcall Add(void* object,void*,unsigned short handle)
        {auto& s=Get(object);assert(handle==s.expected);s.Step('a');return ++s.refs+(s.wrongAdd?1:0);}
        static int __fastcall Release(void* object,void*,unsigned short handle)
        {auto& s=Get(object);assert(handle==s.expected);s.Step('d');return --s.refs+(s.wrongRelease?1:0);}
        static void* __fastcall Header(void* object,void*,unsigned short handle)
        {auto& s=Get(object);assert(handle==s.expected);s.Step('h');assert(s.refs>0&&s.locks>0);return s.header;}
        static void __fastcall Begin(void* object,void*){auto& s=Get(object);s.Step('b');++s.locks;}
        static void __fastcall End(void* object,void*){auto& s=Get(object);s.Step('e');assert(s.locks>0);--s.locks;}
    };
}
