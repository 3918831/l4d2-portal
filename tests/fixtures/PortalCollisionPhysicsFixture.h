#pragma once
#include "PortalCollisionBoxFixture.h"
namespace PhysicsTest
{
    namespace N=PortalDynamicNative;namespace D=N::D;namespace Q=N::Q;namespace G=D::G;
    struct Body
    {
        std::array<void*,75> slots{};
        // The vptr must be the first field, so the exposed native object is a
        // separate first-word view. These fixtures do not claim engine layout.
        struct View {void** table;Body* owner;} view{slots.data(),this};
        void* shape=reinterpret_cast<void*>(0x12345678);unsigned reads=0;bool exception=false;
        std::function<void()> during;
        Body(){slots[74]=reinterpret_cast<void*>(&Read);}
        static void* __fastcall Read(void* object,void*)
        {
            auto& self=*static_cast<View*>(object)->owner;++self.reads;
            if(self.exception)RaiseException(0xe0425051,0,0,nullptr);
            if(self.during)self.during();return self.shape;
        }
    };
    struct Collider:BoxTest::Collider
    {
        Body body;void* physics=&body.view;bool physicsException=false;unsigned physicsReads=0;
        Collider(){solid=6;angles={20,35,-15};}
        void* Physics()const override
        {
            auto& self=const_cast<Collider&>(*this);self.Touch();++self.physicsReads;
            if(physicsException)RaiseException(0xe0425050,0,0,nullptr);return physics;
        }
    };
}
