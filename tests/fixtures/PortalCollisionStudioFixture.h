#pragma once
#include "PortalCollisionBoxFixture.h"
#include "PortalStudioCacheFixture.h"
namespace StudioTest
{
    struct Collider:BoxTest::Collider
    {
        std::array<unsigned char,0x138> bytes{};
        Collider(){solid=6;model=bytes.data();Set(3,17);}
        void Set(int type,std::uint16_t studioHandle)
        {std::memcpy(bytes.data()+0x110,&type,4);std::memcpy(bytes.data()+0x134,&studioHandle,2);}
    };
}
